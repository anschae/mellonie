#pragma once
// The target spectral envelope of a sound as a minimum-phase biquad cascade:
//   tilt (4 high shelves, two octaves apart, relative to the reference tilt
//   of the compensated guitar), low cut (12 dB/oct), HF cap (24 dB/oct),
//   up to 8 resonances (peaking EQs).
// The same cascade is evaluated analytically to build the per-bin envelope
// table used by the STFT engine, so the low-latency direct path and the
// spectral sustain tail have exactly the same timbre.
// Overall gain is normalised (power average over 100 Hz..8 kHz of a
// reference-tilted spectrum) so all sounds start roughly loudness-matched;
// SoundData::levelTrim fine-tunes that.

#include "dsp/Biquad.h"
#include "model/SoundData.h"

namespace mellonie::dsp
{
class EnvelopeShape
{
public:
    static constexpr int kMaxBiquads = 16;
    static constexpr int kGrid = 160;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cascade.reset();
    }
    void reset() noexcept { cascade.reset(); }

    /** Rebuilds the cascade. formantSt shifts all frequencies, tiltAdj in dB/oct. */
    void build (const SoundData& s, float formantSt, float tiltAdjDbPerOct) noexcept
    {
        const double fs = std::exp2 (formantSt / 12.0);
        int n = 0;
        const double T = (double) s.tilt - kRefTiltDbPerOct + tiltAdjDbPerOct;
        for (int i = 0; i < 4; ++i)
            cascade.setCoefs (n++, BiquadCoefs::highShelf (160.0 * std::exp2 (2.0 * i) * fs, 0.5, 2.0 * T, sr));
        cascade.setCoefs (n++, BiquadCoefs::highPass (s.lowCut * fs, 0.707, sr));
        cascade.setCoefs (n++, BiquadCoefs::lowPass (s.hfCap * fs, 0.5412, sr));
        cascade.setCoefs (n++, BiquadCoefs::lowPass (s.hfCap * fs, 1.3066, sr));
        for (int i = 0; i < std::min (s.numFormants, SoundData::kMaxFormants); ++i)
        {
            const auto& f = s.formants[(size_t) i];
            cascade.setCoefs (n++, BiquadCoefs::peaking (f.f * fs, f.q, f.g, sr));
        }
        cascade.used = n;

        // grid response + normalisation
        double pw = 0.0, wsum = 0.0;
        for (int g = 0; g < kGrid; ++g)
        {
            const double hz = gridHz (g);
            const double db = hz < sr * 0.499 ? cascade.magDb (hz, sr) : -120.0;
            gridDb[(size_t) g] = (float) db;
            if (hz >= 100.0 && hz <= 8000.0)
            {
                const double ref = std::pow (10.0, (hz <= 200.0 ? 0.0 : kRefTiltDbPerOct * std::log2 (hz / 200.0)) / 10.0);
                pw += ref * std::pow (10.0, db / 10.0);
                wsum += ref;
            }
        }
        normDb = wsum > 0.0 ? (float) (-10.0 * std::log10 (std::max (1.0e-12, pw / wsum))) : 0.0f;
        normGain = dbToGain (normDb);
    }

    /** Fills a per-bin linear gain table (incl. normalisation). */
    void fillTable (float* table, int bins, double binHz) const noexcept
    {
        const double lo = std::log (20.0), hi = std::log (24000.0);
        for (int k = 0; k < bins; ++k)
        {
            const double hz = std::max (20.0, (double) k * binHz);
            const double pos = (std::log (std::min (hz, 24000.0)) - lo) / (hi - lo) * (kGrid - 1);
            const int i = std::min (kGrid - 2, (int) pos);
            const float t = (float) (pos - i);
            const float db = gridDb[(size_t) i] + t * (gridDb[(size_t) i + 1] - gridDb[(size_t) i]);
            table[k] = k == 0 ? 0.0f : dbToGain (db + normDb);
        }
    }

    float process (float x) noexcept { return cascade.process (x) * normGain; }

    /** Response in dB incl. normalisation (for displays). */
    float responseDb (float hz) const noexcept { return (float) cascade.magDb (hz, sr) + normDb; }

    static double gridHz (int g) noexcept { return 20.0 * std::pow (24000.0 / 20.0, (double) g / (kGrid - 1)); }

private:
    double sr = 48000.0;
    BiquadCascade<kMaxBiquads> cascade;
    std::array<float, kGrid> gridDb {};
    float normDb = 0.0f, normGain = 1.0f;
};
} // namespace mellonie::dsp
