#pragma once
// SpectralCore -- the STFT part of the tone engine (Hann, hop N/4, overlap-add,
// complex FFT with preallocated buffers, latency exactly N).
//
// Shared per frame (once, for all tracks):
//   analysis FFT -> magnitude / phase / true frequency (phase vocoder)
//   [HQ] pickup compensation per bin (exact curve)
//   spectral denoise (learned noise floor or minimum tracking)
//   per-band spectral flux (confirms onsets for the sustain engine)
//   the HELD spectrum (sustain): follows rising energy, decays slowly,
//     per band: legato refresh on onsets, release on mutes, Hold = freeze
//   fill = max(0, held - current)  (the energy that has decayed away), with
//     continued phase (synced to the analysis phase while the bin is live)
//   adaptive long-term spectrum (whitening without a profile) + Pickup Learn capture
// Per active track:
//   LOW-LATENCY: output = fill only (the time-domain direct path plays the attack)
//   HIGH-QUALITY: output = current + fill (full engine)
//   + spectral octave layers (bin remapping with phase-vocoder phases)
//   + partial focus (peak sharpening) + the sound's target envelope (per bin)
//   -> inverse FFT -> overlap-add (one output ring per track)

#include <juce_dsp/juce_dsp.h>
#include <complex>
#include "dsp/Analysis.h"
#include "dsp/Common.h"

namespace mellonie::dsp
{
/** Shared between the message thread (Pickup Learn panel) and the audio thread. */
struct LearnCapture
{
    enum Phase : int { idle = 0, silence = 1, strum = 2 };
    std::atomic<int> requested { idle }; // written by the message thread
    std::atomic<int> running { idle };   // acknowledged by the audio thread
    std::atomic<int> frames { 0 };
    std::atomic<float> excludeBelowEnergy { 0.0f }; // strum: skip frames with less energy (noise floor)
    std::vector<double> accum;                        // power per bin (only touched by the audio thread while running)
    double frameEnergySum = 0.0;
    // time domain (filled by the Engine)
    std::atomic<float> peak { 0.0f };
    double sumSq = 0.0;
    int64_t samples = 0;
    std::array<double, 12> humAcc {}; // hum detector: 50/60 Hz harmonics (6 each), power
    std::array<double, 12> humRef {}; // mean power of the reference frequencies next to them
    int fftSize = 2048;
    double sampleRate = 48000.0;
    double windowSumSq = 768.0;
};

class SpectralCore
{
public:
    static constexpr int kMaxOrder = 13; // 8192
    static constexpr int kTracks = 3;
    static constexpr int kLayers = 3;    // octave down, octave up, fifth up

    struct TrackSettings
    {
        bool active = false;
        const float* env = nullptr; // per-bin target envelope (linear gain)
        float sharpen = 0.0f;       // effective partial focus 0..2
        std::array<float, kLayers> oct {};
        float level = 1.0f;         // sustain level (fill)
    };

    struct Settings
    {
        bool hq = false;
        bool hold = false;
        bool natural = false;
        bool infinite = false;
        float decaySec = 3.0f;
        float releaseSec = 0.25f;
        float legatoSec = 0.06f;
        float fillRampSec = 0.06f;
        float gate = 0.3f;
        float onsetSens = 0.5f;
        bool useLearnedNoise = false;
    };

    static int sizeFor (double sampleRate) noexcept
    {
        const int mul = sampleRate > 150000.0 ? 4 : (sampleRate > 70000.0 ? 2 : 1);
        return 2048 * mul;
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        N = sizeFor (sr);
        order = 0;
        while ((1 << order) < N)
            ++order;
        hop = N / 4;
        fft = std::make_unique<juce::dsp::FFT> (order);
        bins = N / 2 + 1;
        inRing.assign ((size_t) N, 0.0f);
        window.assign ((size_t) N, 0.0f);
        winSumSq = 0.0;
        for (int i = 0; i < N; ++i)
        {
            window[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * (float) i / (float) N);
            winSumSq += (double) window[(size_t) i] * window[(size_t) i];
        }
        cA.assign ((size_t) N, {});
        cB.assign ((size_t) N, {});
        for (auto* v : { &mag, &phase, &prevPhase, &omega, &omegaHold, &held, &curH, &curO, &fill, &psi,
                         &prevCurH, &prev2CurH, &noiseTrack, &noiseLearned, &compHQ, &whitenLL, &ltas, &tmpMag, &lmax })
            v->assign ((size_t) bins, 0.0f);
        whitenLL.assign ((size_t) bins, 1.0f);
        compHQ.assign ((size_t) bins, 1.0f);
        bandOfBin.assign ((size_t) bins, 0);
        for (int k = 0; k < bins; ++k)
            bandOfBin[(size_t) k] = (uint8_t) bandOfHz ((float) k * (float) sr / (float) N);
        for (auto& tr : tracks)
        {
            tr.outRing.assign ((size_t) N * 2, 0.0f);
            for (auto& th : tr.theta)
                th.assign ((size_t) bins, 0.0f);
        }
        if (learn != nullptr)
        {
            learn->accum.assign ((size_t) bins, 0.0);
            learn->fftSize = N;
            learn->sampleRate = sr;
            learn->windowSumSq = winSumSq;
        }
        reset();
    }

    void setLearnCapture (LearnCapture* l) noexcept { learn = l; }

    void reset() noexcept
    {
        std::fill (inRing.begin(), inRing.end(), 0.0f);
        for (auto* v : { &mag, &phase, &prevPhase, &omega, &omegaHold, &held, &curH, &curO, &fill, &psi, &prevCurH, &prev2CurH })
            std::fill (v->begin(), v->end(), 0.0f);
        for (auto& tr : tracks)
        {
            std::fill (tr.outRing.begin(), tr.outRing.end(), 0.0f);
            for (auto& th : tr.theta)
                std::fill (th.begin(), th.end(), 0.0f);
            tr.wasActive = false;
        }
        for (auto& b : band)
            b = BandState {};
        pending.clear();
        t = 0;
        // start the noise tracker at a typical guitar noise floor (-80 dBFS white noise)
        std::fill (noiseTrack.begin(), noiseTrack.end(), (float) (1.0e-4 * std::sqrt (winSumSq)));
    }

    /** Forgets the held spectrum (e.g. after a bank switch or mode change). */
    void clearHeld() noexcept { std::fill (held.begin(), held.end(), 0.0f); }

    int size() const noexcept { return N; }
    int hopSize() const noexcept { return hop; }
    int numBins() const noexcept { return bins; }
    double binHz() const noexcept { return sr / N; }
    double windowSumSquares() const noexcept { return winSumSq; }

    // ---- tables owned by the engine (written on the audio thread)
    float* whitenTable() noexcept { return whitenLL.data(); } // LL: linear gain of the time-domain compensation (for un-whitening measurements)
    float* compTable() noexcept { return compHQ.data(); }     // HQ: exact compensation gain per bin
    float* learnedNoiseTable() noexcept { return noiseLearned.data(); } // expected |X| of the learned noise floor (raw input)

    /** Long-term average spectrum (raw input power per bin), used for adaptive whitening. */
    const std::vector<float>& longTermSpectrum() const noexcept { return ltas; }
    bool hasLongTermSpectrum() const noexcept { return ltasFrames > 40; }

    Settings settings;
    std::array<TrackSettings, kTracks> trackSettings;

    void addEvents (const Events& e) noexcept { pending.merge (e); }

    /** Pushes n samples; writes the per-track outputs (out[t] may be nullptr for inactive tracks). */
    void process (const float* in, int n, float* const* out) noexcept
    {
        const int ringMask = N - 1;
        const int outMask = 2 * N - 1;
        for (int s = 0; s < n; ++s)
        {
            inRing[(size_t) (t & ringMask)] = in[s];
            const size_t oi = (size_t) (t & outMask);
            for (int k = 0; k < kTracks; ++k)
            {
                auto& r = tracks[(size_t) k].outRing;
                if (out[k] != nullptr)
                    out[k][s] = sanitize (r[oi]);
                r[oi] = 0.0f;
            }
            ++t;
            if ((t % hop) == 0)
                processFrame();
        }
    }

    int debugFluxCount = 0; // number of flux-only band onsets (tests / tuning)

    /** Energy of the current held spectrum relative to the input (for the UI "sustain" meter). */
    float heldLevel() const noexcept { return heldMeter; }

private:
    struct BandState
    {
        float refresh = 0.0f;  // seconds of legato refresh left
        bool releasing = false;
        float fillW = 1.0f;
        float fillWRate = 0.0f;
    };

    struct TrackState
    {
        std::vector<float> outRing;
        std::array<std::vector<float>, kLayers> theta;
        bool wasActive = false;
    };

    static float wrapPi (float x) noexcept
    {
        x = std::fmod (x + kPi, kTwoPi);
        if (x < 0) x += kTwoPi;
        return x - kPi;
    }

    void processFrame() noexcept
    {
        const int ringMask = N - 1;
        const float hopSec = (float) hop / (float) sr;
        for (int i = 0; i < N; ++i)
        {
            const int64_t idx = t - N + i;
            cA[(size_t) i] = { inRing[(size_t) (idx & ringMask)] * window[(size_t) i], 0.0f };
        }
        fft->perform (cA.data(), cB.data(), false);

        const auto& st = settings;
        const float expectStep = kTwoPi * (float) hop / (float) N;

        // ---- events gathered since the last frame
        Events ev = pending;
        pending.clear();

        // ---- analysis
        const float riseTr = std::exp2 (hopSec * (2.0f / 6.0f)); // noise tracker rises 2 dB/s
        const float strongFloor = 0.05f, outFloor = 1.0f - 0.8f * st.gate;
        const float beta = 1.0f + 3.0f * st.gate;
        double frameEnergyRaw = 0.0;
        std::array<float, kBands> fluxSum {}, fluxCnt {};
        float heldE = 0.0f, curE = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            const auto z = cB[(size_t) k];
            float m = std::abs (z);
            if (! std::isfinite (m))
                m = 0.0f;
            const float ph = std::isfinite (z.real()) && std::isfinite (z.imag()) ? std::arg (z) : 0.0f;
            const float dphi = wrapPi (ph - prevPhase[(size_t) k] - expectStep * (float) k);
            prevPhase[(size_t) k] = ph;
            phase[(size_t) k] = ph;
            omega[(size_t) k] = expectStep * (float) k + dphi;

            // raw (un-whitened) magnitude for measurements
            const float raw = st.hq ? m : m / std::max (1.0e-4f, whitenLL[(size_t) k]);
            frameEnergyRaw += (double) raw * raw;
            if (learn != nullptr && learnActive)
                learn->accum[(size_t) k] += (double) raw * raw;

            // noise reference (raw domain)
            float& nt = noiseTrack[(size_t) k];
            nt = std::max (1.0e-9f, raw < nt ? raw : std::min (nt * riseTr, raw));
            const float noiseRaw = st.useLearnedNoise ? noiseLearned[(size_t) k] : nt;

            if (st.hq)
                m *= compHQ[(size_t) k];
            const float noise = noiseRaw * (st.hq ? compHQ[(size_t) k] : whitenLL[(size_t) k]);
            mag[(size_t) k] = m;

            // spectral denoise: strong for the held spectrum, gentle for the HQ output
            float gH = 1.0f, gO = 1.0f;
            if (m > 1.0e-12f)
            {
                const float r = noise / m;
                const float w = 1.0f - beta * r * r;
                gH = w > strongFloor * strongFloor ? std::sqrt (w) : strongFloor;
                gO = std::max (outFloor, gH);
            }
            else
                gH = gO = 0.0f;
            curH[(size_t) k] = m * gH;
            curO[(size_t) k] = m * gO;

        }

        // spectral flux per band (SuperFlux style: new energy vs. the max-filtered spectrum two
        // frames ago, as a fraction of the band energy; robust against beating and vibrato)
        for (int k = 2; k < bins - 1; ++k)
        {
            const float m = curH[(size_t) k];
            if (m < 1.0e-7f)
                continue;
            const float ref = std::max ({ prev2CurH[(size_t) k - 1], prev2CurH[(size_t) k], prev2CurH[(size_t) k + 1] });
            const int b = bandOfBin[(size_t) k];
            fluxSum[(size_t) b] += std::max (0.0f, m - 1.25f * ref);
            fluxCnt[(size_t) b] += m;
        }
        std::swap (prev2CurH, prevCurH);
        std::copy (curH.begin(), curH.end(), prevCurH.begin());
        std::array<float, kBands> bandTot = fluxCnt;

        // ---- adaptive long-term spectrum (frames well above the noise)
        if (frameEnergyRaw > 1.0e-10 * N)
        {
            const float a = std::exp (-hopSec / 8.0f);
            for (int k = 0; k < bins; ++k)
            {
                const float raw = st.hq ? mag[(size_t) k] / std::max (1.0e-4f, compHQ[(size_t) k])
                                        : mag[(size_t) k] / std::max (1.0e-4f, whitenLL[(size_t) k]);
                ltas[(size_t) k] = raw * raw + (ltas[(size_t) k] - raw * raw) * a;
            }
            ++ltasFrames;
        }

        // ---- Pickup Learn capture
        updateLearn (frameEnergyRaw);

        // ---- spectral flux confirmation -> refresh (sustain engine only)
        const float fluxThr = 0.6f - 0.35f * st.onsetSens; // fraction of the band energy that is new
        for (int b = 0; b < kBands; ++b)
            // ... and the band as a whole must have grown by > 3 dB (beating only redistributes energy)
            if (fluxCnt[(size_t) b] > 1.0e-6f && fluxSum[(size_t) b] / fluxCnt[(size_t) b] > fluxThr
                && bandTot[(size_t) b] > 1.41f * prev2BandTot[(size_t) b])
            {
                if ((ev.onsetMask & (1u << b)) == 0)
                    ++debugFluxCount;
                ev.onsetMask |= (uint8_t) (1u << b);
            }

        prev2BandTot = prevBandTot;
        prevBandTot = bandTot;

        // ---- per-band sustain state
        for (int b = 0; b < kBands; ++b)
        {
            auto& bs = band[(size_t) b];
            const uint8_t bit = (uint8_t) (1u << b);
            if ((ev.onsetMask & bit) != 0)
            {
                bs.releasing = false;
                bs.refresh = 2.0f * st.legatoSec + 0.03f;
                bs.fillW = 0.0f;
                bs.fillWRate = hopSec / std::max (0.01f, st.fillRampSec);
            }
            else if ((ev.muteMask & bit) != 0 && ! st.hold)
                bs.releasing = true;
            bs.refresh = std::max (0.0f, bs.refresh - hopSec);
            bs.fillW = std::min (1.0f, bs.fillW + bs.fillWRate);
        }

        // ---- held spectrum
        const float atkC = 1.0f - std::exp (-hopSec / 0.02f);
        const float legC = 1.0f - std::exp (-hopSec / std::max (0.005f, st.legatoSec));
        const float decSec = st.natural ? 0.6f : st.decaySec;
        // Decay = time to fade by 20 dB
        const float decC = (st.hold || (st.infinite && ! st.natural)) ? 1.0f : std::exp (std::log (0.1f) * hopSec / std::max (0.05f, decSec));
        const float relC = std::exp (std::log (0.001f) * hopSec / std::max (0.01f, st.releaseSec));
        for (int k = 0; k < bins; ++k)
        {
            const auto& bs = band[(size_t) bandOfBin[(size_t) k]];
            const float c = curH[(size_t) k];
            float h = held[(size_t) k];
            if (st.hold)
                h = c > h ? h + (c - h) * atkC : h;
            else if (bs.releasing)
                h *= relC;
            else if (bs.refresh > 0.0f)
                h += (c - h) * legC;
            else
                h = c > h ? h + (c - h) * atkC : h * decC;
            if (h < 1.0e-9f)
                h = 0.0f;
            held[(size_t) k] = h;
            const float f = std::max (0.0f, h - c) * bs.fillW;
            fill[(size_t) k] = f;
            // phase continuation: synced to the analysis while the bin is live
            if (c >= 0.5f * h)
            {
                psi[(size_t) k] = phase[(size_t) k];
                omegaHold[(size_t) k] = omega[(size_t) k];
            }
            else
                psi[(size_t) k] = wrapPi (psi[(size_t) k] + omegaHold[(size_t) k]);
            heldE += h * h;
            curE += c * c;
        }
        heldMeter = curE > 1.0e-12f ? std::sqrt (heldE / curE) : (heldE > 1.0e-12f ? 10.0f : 0.0f);

        // ---- tracks
        for (int tr = 0; tr < kTracks; ++tr)
            if (trackSettings[(size_t) tr].active)
                synthTrack (tr);
            else
                tracks[(size_t) tr].wasActive = false;
    }

    void synthTrack (int tr) noexcept
    {
        auto& ts = trackSettings[(size_t) tr];
        auto& state = tracks[(size_t) tr];
        const auto& st = settings;
        if (! state.wasActive)
        {
            for (auto& th : state.theta)
                std::copy (psi.begin(), psi.end(), th.begin());
            state.wasActive = true;
        }

        // base spectrum
        for (int k = 0; k < bins; ++k)
        {
            std::complex<float> z = std::polar (fill[(size_t) k] * ts.level, psi[(size_t) k]);
            if (st.hq)
                z += std::polar (curO[(size_t) k], phase[(size_t) k]);
            cA[(size_t) k] = z;
        }

        // octave layers: remap bins (source j = k / ratio), phase vocoder phases
        static constexpr float ratios[kLayers] = { 0.5f, 2.0f, 1.5f };
        for (int l = 0; l < kLayers; ++l)
        {
            const float lev = ts.oct[(size_t) l];
            auto& th = state.theta[(size_t) l];
            const float r = ratios[l];
            if (lev < 1.0e-4f)
                continue;
            for (int k = 1; k < bins - 1; ++k)
            {
                const float j = (float) k / r;
                const int j0 = (int) j;
                if (j0 >= bins - 1)
                {
                    th[(size_t) k] = 0.0f;
                    continue;
                }
                const float fr = j - (float) j0;
                auto srcMag = [&] (int i)
                {
                    return fill[(size_t) i] * ts.level + (st.hq ? curO[(size_t) i] : 0.0f);
                };
                const float m = srcMag (j0) + fr * (srcMag (j0 + 1) - srcMag (j0));
                const int jn = fr < 0.5f ? j0 : j0 + 1;
                const float w = curH[(size_t) jn] >= 0.5f * held[(size_t) jn] ? omega[(size_t) jn] : omegaHold[(size_t) jn];
                th[(size_t) k] = wrapPi (th[(size_t) k] + r * w);
                if (m > 1.0e-9f)
                    cA[(size_t) k] += std::polar (m * lev, th[(size_t) k]);
            }
        }

        // partial focus (peak sharpening) + target envelope
        const float p = 4.0f * ts.sharpen;
        if (p > 0.01f)
        {
            const int W = std::max (2, N / 1024);
            for (int k = 0; k < bins; ++k)
                tmpMag[(size_t) k] = std::abs (cA[(size_t) k]);
            for (int k = 0; k < bins; ++k)
            {
                float mx = 0.0f;
                for (int d = -W; d <= W; ++d)
                {
                    const int i = k + d;
                    if (i >= 0 && i < bins)
                        mx = std::max (mx, tmpMag[(size_t) i]);
                }
                lmax[(size_t) k] = mx;
            }
            for (int k = 0; k < bins; ++k)
            {
                const float m = tmpMag[(size_t) k], mx = lmax[(size_t) k];
                float g = 1.0f;
                if (m < mx && mx > 1.0e-12f)
                    g = std::pow (m / mx, p);
                cA[(size_t) k] *= g * ts.env[(size_t) k];
            }
        }
        else
            for (int k = 0; k < bins; ++k)
                cA[(size_t) k] *= ts.env[(size_t) k];

        cA[0] = { cA[0].real(), 0.0f };
        cA[(size_t) (N / 2)] = { cA[(size_t) (N / 2)].real(), 0.0f };
        for (int k = N / 2 + 1; k < N; ++k)
            cA[(size_t) k] = std::conj (cA[(size_t) (N - k)]);
        fft->perform (cA.data(), cB.data(), true);

        const float scale = 1.0f / 1.5f; // sum of Hann^2 at hop N/4
        const int outMask = 2 * N - 1;
        auto& ring = state.outRing;
        for (int i = 0; i < N; ++i)
        {
            const int64_t outTime = t + i; // = input time (t - N + i) + latency N
            ring[(size_t) (outTime & outMask)] += cB[(size_t) i].real() * window[(size_t) i] * scale;
        }
    }

    void updateLearn (double frameEnergyRaw) noexcept
    {
        if (learn == nullptr)
            return;
        const int req = learn->requested.load (std::memory_order_acquire);
        if (req != learn->running.load (std::memory_order_relaxed))
        {
            // phase change: (re)start accumulation for the new phase
            if (req != LearnCapture::idle)
            {
                std::fill (learn->accum.begin(), learn->accum.end(), 0.0);
                learn->frames.store (0, std::memory_order_relaxed);
                learn->frameEnergySum = 0.0;
            }
            learn->running.store (req, std::memory_order_release);
            learnActive = req != LearnCapture::idle;
            learnCountThis = false;
            return;
        }
        if (! learnActive)
            return;
        // the accumulation of this frame happened above; drop it again if the frame is excluded
        const float excl = learn->excludeBelowEnergy.load (std::memory_order_relaxed);
        if (req == LearnCapture::strum && frameEnergyRaw < (double) excl)
        {
            // undo: recompute raw power and subtract (rare; cheap enough)
            for (int k = 0; k < bins; ++k)
            {
                const float raw = settings.hq ? mag[(size_t) k] / std::max (1.0e-4f, compHQ[(size_t) k])
                                              : mag[(size_t) k] / std::max (1.0e-4f, whitenLL[(size_t) k]);
                learn->accum[(size_t) k] = std::max (0.0, learn->accum[(size_t) k] - (double) raw * raw);
            }
            return;
        }
        learn->frameEnergySum += frameEnergyRaw;
        learn->frames.fetch_add (1, std::memory_order_release);
        juce::ignoreUnused (learnCountThis);
    }

    double sr = 48000.0;
    int N = 2048, order = 11, hop = 512, bins = 1025;
    double winSumSq = 768.0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> inRing, window;
    std::vector<std::complex<float>> cA, cB;
    std::vector<float> mag, phase, prevPhase, omega, omegaHold, held, curH, curO, fill, psi, prevCurH, prev2CurH,
        noiseTrack, noiseLearned, compHQ, whitenLL, ltas, tmpMag, lmax;
    std::vector<uint8_t> bandOfBin;
    std::array<TrackState, kTracks> tracks;
    std::array<BandState, kBands> band;
    Events pending;
    std::array<float, kBands> prevBandTot {}, prev2BandTot {};
    int64_t t = 0;
    int64_t ltasFrames = 0;
    float heldMeter = 0.0f;
    LearnCapture* learn = nullptr;
    bool learnActive = false, learnCountThis = false;
};
} // namespace mellonie::dsp
