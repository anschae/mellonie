#pragma once
// Simple vintage room / plate reverb: pre-delay -> 4 series allpass
// diffusers (plate) -> 8-line FDN (Householder feedback, per-line damping,
// gentle line modulation) -> stereo taps -> 150 Hz high-pass.

#include "dsp/Common.h"

namespace mellonie::dsp
{
class Reverb
{
public:
    static constexpr int kLines = 8;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& l : lines)
            l.prepare ((int) (0.12 * sr) + 64);
        for (auto& a : diff)
            a.line.prepare ((int) (0.02 * sr) + 8);
        pre.prepare ((int) (0.05 * sr) + 8);
        rng.seed (0x8E7Bu);
        for (int i = 0; i < kLines; ++i)
        {
            modPh[(size_t) i] = rng.uni();
            modRate[(size_t) i] = 0.4f + 0.5f * rng.uni();
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& l : lines)
            l.clear();
        for (auto& a : diff)
            a.line.clear();
        pre.clear();
        for (auto& d : damp)
            d.reset();
        hp[0].reset();
        hp[1].reset();
        state.fill (0.0f);
    }

    struct Settings
    {
        bool plate = true;
        float size = 0.5f, decay = 1.6f, damping = 0.5f;
    };

    /** Adds nothing to the input: writes the wet signal into wl/wr. */
    void process (const float* inL, const float* inR, float* wl, float* wr, int n, const Settings& s) noexcept
    {
        static const float roomMs[kLines] = { 11.3f, 13.9f, 17.1f, 19.7f, 23.3f, 27.1f, 29.9f, 33.7f };
        static const float plateMs[kLines] = { 29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.1f, 61.7f };
        static const float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        const float sizeMul = 0.5f + s.size;
        std::array<float, kLines> len {}, g {};
        for (int i = 0; i < kLines; ++i)
        {
            len[(size_t) i] = (s.plate ? plateMs[i] : roomMs[i] * 1.6f) * sizeMul * 0.001f * (float) sr;
            g[(size_t) i] = std::pow (10.0f, -3.0f * len[(size_t) i] / (std::max (0.1f, s.decay) * (float) sr));
        }
        const float dampHz = 16000.0f * std::exp2 (-3.2f * s.damping);
        for (auto& d : damp)
            d.setup (dampHz, sr);
        hp[0].setup (150.0f, sr);
        hp[1].setup (150.0f, sr);
        const float preD = (s.plate ? 0.015f : 0.008f) * (float) sr;
        const float modDepth = 0.0003f * (float) sr;
        const float dt = 1.0f / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            pre.push (0.5f * (inL[i] + inR[i]));
            float x = pre.read (preD);
            if (s.plate)
                for (int d = 0; d < 4; ++d)
                    x = diff[(size_t) d].process (x, diffMs[d] * 0.001f * (float) sr, 0.65f);
            // read lines
            std::array<float, kLines> y {};
            float sum = 0.0f;
            for (int l = 0; l < kLines; ++l)
            {
                modPh[(size_t) l] += modRate[(size_t) l] * dt;
                modPh[(size_t) l] -= std::floor (modPh[(size_t) l]);
                const float d = len[(size_t) l] + modDepth * (1.0f + sinCycle (modPh[(size_t) l]));
                y[(size_t) l] = damp[(size_t) l].lp (lines[(size_t) l].read (d)) * g[(size_t) l];
                sum += y[(size_t) l];
            }
            const float h = 2.0f / (float) kLines * sum;
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < kLines; ++k)
            {
                const float fb = y[(size_t) k] - h;
                lines[(size_t) k].push (safeLimit (fb + x * ((k & 1) ? 0.6f : 0.6f), 2.0f, 4.0f));
                if (k & 1) r += y[(size_t) k];
                else l += y[(size_t) k];
            }
            wl[i] = hp[0].hp (l * 0.5f);
            wr[i] = hp[1].hp (r * 0.5f);
        }
    }

private:
    struct Allpass
    {
        DelayLine line;
        float process (float x, float d, float gain) noexcept
        {
            const float v = line.readLinear (d);
            const float w = x + gain * v;
            line.push (w);
            return v - gain * w;
        }
    };
    double sr = 48000.0;
    std::array<DelayLine, kLines> lines;
    std::array<Allpass, 4> diff;
    DelayLine pre;
    std::array<OnePole, kLines> damp;
    OnePole hp[2];
    std::array<float, kLines> modPh {}, modRate {}, state {};
    Rng rng;
};
} // namespace mellonie::dsp
