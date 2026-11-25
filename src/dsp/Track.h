#pragma once
// One tape track (A, B or C of the current bank): everything that is specific
// to a sound. Shared analysis (input, onsets, compensation, STFT) lives in the
// Engine / SpectralCore; a track only adds its own shaping:
//
//   LL:  direct = envelope cascade (input + time-domain octave layers)
//        tone   = direct + spectral sustain fill-in (from SpectralCore)
//   HQ:  tone   = full spectral output (from SpectralCore)
//   -> dynamic brightness (level-driven low-pass + gentle drive)
//   -> noise layer (noise around the partials + coloured breath/rosin/air/buzz + chiff)
//   -> attack swell ("de-pluck": onset-triggered dip and swell)
//   -> ensemble (mono -> stereo)

#include "dsp/Analysis.h"
#include "dsp/Ensemble.h"
#include "dsp/EnvelopeShape.h"
#include "model/SoundData.h"

namespace mellonie::dsp
{
class Track
{
public:
    void prepare (double sampleRate, int maxBins)
    {
        sr = sampleRate;
        shape.prepare (sr);
        ensemble.prepare (sr);
        env.assign ((size_t) maxBins, 1.0f);
        rng.seed (0x7A3Cu + (uint32_t) (sr));
        tone.assign ((size_t) kChunk, 0.0f);
        dirty = true;
        reset();
    }

    void reset() noexcept
    {
        shape.reset();
        ensemble.reset();
        bright.reset();
        noiseLp1.reset();
        noiseLp2.reset();
        colourBp.reset();
        chiffBp.reset();
        lvl = 0.0f;
        noiseEnv = 0.0f;
        chiffEnv = 0.0f;
        swell = 1.0f;
        rosinMod = 0.0f;
    }

    void setSound (const SoundData& s) noexcept
    {
        sound = s;
        dirty = true;
        colourSet = false;
    }
    const SoundData& getSound() const noexcept { return sound; }

    /** Rebuilds the envelope if the sound or the shaping parameters changed. */
    void updateShape (float formantSt, float tiltAdj, int bins, double binHz) noexcept
    {
        if (! dirty && std::abs (formantSt - lastFormant) < 1.0e-3f && std::abs (tiltAdj - lastTilt) < 1.0e-3f && bins == lastBins)
            return;
        dirty = false;
        lastFormant = formantSt;
        lastTilt = tiltAdj;
        lastBins = bins;
        shape.build (sound, formantSt, tiltAdj);
        shape.fillTable (env.data(), bins, binHz);
        const float fs = std::exp2 (formantSt / 12.0f);
        colourBp.setup (sound.colourHz * fs, sound.colourQ, sr);
        chiffBp.setup (sound.chiffHz * fs, 1.4f, sr);
        const float bw = std::max (20.0f, sound.noiseBw);
        noiseLp1.setup (bw, 0.6f, sr);
        noiseLp2.setup (bw, 0.6f, sr);
        // unit-RMS normalisation of uniform noise low-passed to bw (4th order ~ brickwall)
        noiseNorm = std::sqrt (3.0f * (float) sr / (2.0f * bw)) * 0.9f;
        colourNorm = std::sqrt (3.0f * (float) sr / (2.0f * std::max (50.0f, sound.colourHz * fs / std::max (0.3f, sound.colourQ)))) * 0.7f;
        colourSet = true;
    }

    const float* envTable() const noexcept { return env.data(); }
    const EnvelopeShape& envelopeShape() const noexcept { return shape; }

    struct Settings
    {
        bool hq = false;
        float attackScale = 1.0f, attackDepth = 0.6f;
        float dynBright = 1.0f, noise = 1.0f, chiff = 1.0f;
        std::array<float, 3> oct {}; // effective octave layer levels (LL direct path)
        Ensemble::Settings ens;
    };

    /**
     * direct: compensated, transient-suppressed input (LL) ; oct[3]: time-domain octave layers (LL)
     * spec:   SpectralCore output for this track ; ev: (delayed) events
     */
    void process (const float* direct, const float* const* oct, const float* spec, int n, const Events& ev,
                  const Settings& st, float* outL, float* outR) noexcept
    {
        // ---- events
        if (ev.onset)
        {
            swell = std::min (swell, 1.0f - st.attackDepth * (0.35f + 0.65f * ev.strength));
            chiffEnv = std::max (chiffEnv, 0.4f + 0.6f * ev.strength);
            ensemble.onset();
        }
        else if (ev.swell)
            ensemble.onset();

        const float atkMs = std::max (2.0f, sound.attackMs * st.attackScale);
        const float swellC = 1.0f - std::exp (-3.0f / (atkMs * 0.001f * (float) sr));
        const float lvlA = onePoleCoef (5.0f, sr), lvlR = onePoleCoef (120.0f, sr);
        const float nA = onePoleCoef (8.0f, sr), nR = onePoleCoef (80.0f, sr);
        const float chiffDecay = std::exp (-1.0f / (0.035f * (float) sr));

        // dynamic brightness: cutoff from the level at the end of the last chunk
        const float d = sound.dynBright * st.dynBright;
        const float l01 = clamp ((gainToDb (lvl + 1.0e-9f) + 42.0f) / 36.0f, 0.0f, 1.0f);
        const bool useBright = d > 0.01f;
        if (useBright)
            bright.setup (16000.0f * std::exp2 (-d * 3.2f * (1.0f - l01)), 0.6f, sr);
        const float drive = sound.drive;
        const float driveK = 1.0f + 4.0f * drive;
        const float driveMix = drive * l01;

        const float partial = sound.noisePartial * st.noise;
        const float colour = sound.noiseColour * st.noise;
        const float chiffLev = sound.chiff * st.chiff;

        for (int i = 0; i < n; ++i)
        {
            float x = spec[i];
            if (! st.hq && direct != nullptr)
            {
                float in = direct[i];
                for (int l = 0; l < 3; ++l)
                    if (st.oct[(size_t) l] > 1.0e-4f && oct[l] != nullptr)
                        in += st.oct[(size_t) l] * oct[l][i];
                x += shape.process (in);
            }
            const float a = std::abs (x);
            lvl = a > lvl ? a + (lvl - a) * lvlA : a + (lvl - a) * lvlR;

            if (useBright)
                x = bright.lp (x);
            if (driveMix > 0.001f)
                x += driveMix * (fastTanh (driveK * x) / driveK - x);

            // ---- noise layer
            float nz = 0.0f;
            if (partial > 1.0e-4f || colour > 1.0e-4f || chiffLev > 1.0e-4f)
            {
                noiseEnv = a > noiseEnv ? a + (noiseEnv - a) * nA : a + (noiseEnv - a) * nR;
                if (partial > 1.0e-4f)
                {
                    const float w = noiseLp2.lp (noiseLp1.lp (rng.bi())) * noiseNorm;
                    nz += partial * x * w; // noise sidebands around every partial
                }
                if (colour > 1.0e-4f)
                {
                    const float cn = colourBp.bp (rng.bi()) * colourNorm;
                    switch (sound.noiseType)
                    {
                        case NoiseType::buzz:
                            nz += colour * cn * std::abs (x) * 2.5f; // synchronous with the waveform
                            break;
                        case NoiseType::rosin:
                            rosinMod += 0.002f * (rng.bi() - rosinMod);
                            nz += colour * cn * noiseEnv * (1.0f + 6.0f * rosinMod);
                            break;
                        case NoiseType::air:
                        case NoiseType::breath:
                        default:
                            nz += colour * cn * noiseEnv;
                            break;
                    }
                }
                if (chiffLev > 1.0e-4f && chiffEnv > 1.0e-4f)
                {
                    nz += chiffLev * chiffEnv * chiffBp.bp (rng.bi()) * colourNorm * std::max (noiseEnv, 0.02f) * 1.5f;
                    chiffEnv *= chiffDecay;
                }
            }
            x += nz;

            // ---- attack swell
            swell += (1.0f - swell) * swellC;
            tone[(size_t) i] = x * swell;
        }
        ensemble.process (tone.data(), outL, outR, n, st.ens);
    }

private:
    double sr = 48000.0;
    SoundData sound;
    EnvelopeShape shape;
    Ensemble ensemble;
    std::vector<float> env, tone;
    Svf bright, noiseLp1, noiseLp2, colourBp, chiffBp;
    Rng rng;
    float lvl = 0, noiseEnv = 0, chiffEnv = 0, swell = 1, rosinMod = 0;
    float noiseNorm = 1, colourNorm = 1;
    bool dirty = true, colourSet = false;
    float lastFormant = 0, lastTilt = 0;
    int lastBins = 0;
};
} // namespace mellonie::dsp
