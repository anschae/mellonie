#pragma once
// Simple vintage room / plate reverb: pre-delay -> 4 series allpass
// diffusers (plate) -> 8-line FDN (Householder feedback, per-line damping,
// gentle line modulation) -> stereo taps -> 150 Hz high-pass.
// Spring: two springs (L/R, different lengths); each a feedback loop with a
// cascade of stretched allpasses (dispersion -> the chirpy "drip"), a low-pass
// and a slow wobble.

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
        for (auto& sp : springs)
            sp.loop.prepare ((int) (0.12 * sr) + 64);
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
        for (auto& sp : springs)
        {
            sp.loop.clear();
            sp.ap.fill ({});
            sp.lp.reset();
            sp.inHp.reset();
            sp.fb = 0.0f;
        }
    }

    struct Settings
    {
        int type = 1; // 0 room, 1 plate, 2 spring
        float size = 0.5f, decay = 1.6f, damping = 0.5f;
    };

    /** Adds nothing to the input: writes the wet signal into wl/wr. */
    void process (const float* inL, const float* inR, float* wl, float* wr, int n, const Settings& s) noexcept
    {
        if (s.type == 2)
        {
            processSpring (inL, inR, wl, wr, n, s);
            return;
        }
        const bool plate = s.type == 1;
        static const float roomMs[kLines] = { 11.3f, 13.9f, 17.1f, 19.7f, 23.3f, 27.1f, 29.9f, 33.7f };
        static const float plateMs[kLines] = { 29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.1f, 61.7f };
        static const float diffMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        const float sizeMul = 0.5f + s.size;
        std::array<float, kLines> len {}, g {};
        for (int i = 0; i < kLines; ++i)
        {
            len[(size_t) i] = (plate ? plateMs[i] : roomMs[i] * 1.6f) * sizeMul * 0.001f * (float) sr;
            g[(size_t) i] = std::pow (10.0f, -3.0f * len[(size_t) i] / (std::max (0.1f, s.decay) * (float) sr));
        }
        const float dampHz = 16000.0f * std::exp2 (-3.2f * s.damping);
        for (auto& d : damp)
            d.setup (dampHz, sr);
        hp[0].setup (150.0f, sr);
        hp[1].setup (150.0f, sr);
        const float preD = (plate ? 0.015f : 0.008f) * (float) sr;
        const float modDepth = 0.0003f * (float) sr;
        const float dt = 1.0f / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            pre.push (0.5f * (inL[i] + inR[i]));
            float x = pre.read (preD);
            if (plate)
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
    static constexpr int kStages = 24;
    struct Spring
    {
        DelayLine loop;
        std::array<std::array<float, 2>, kStages> ap {}; // stretched (z^-2) allpass states
        OnePole lp, inHp;
        float fb = 0.0f, ph = 0.0f;
    };

    void processSpring (const float* inL, const float* inR, float* wl, float* wr, int n, const Settings& s) noexcept
    {
        const float lens[2] = { 0.034f, 0.041f };
        const float a = 0.62f; // dispersion
        for (int c = 0; c < 2; ++c)
        {
            auto& sp = springs[(size_t) c];
            sp.lp.setup (5200.0f * std::exp2 (-1.5f * s.damping), sr);
            sp.inHp.setup (220.0f, sr);
        }
        hp[0].setup (150.0f, sr);
        hp[1].setup (150.0f, sr);
        const float dt = 1.0f / (float) sr;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (inL[i] + inR[i]);
            float out[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& sp = springs[(size_t) c];
                const float len = lens[c] * (0.6f + 0.8f * s.size) * (float) sr;
                const float g = std::pow (10.0f, -3.0f * len / (std::max (0.1f, s.decay) * (float) sr));
                sp.ph += (0.7f + 0.3f * (float) c) * dt;
                sp.ph -= std::floor (sp.ph);
                float v = sp.inHp.hp (x) + sp.fb;
                // dispersion: y = a*x + s1'; stretched by one extra sample of state (z^-2)
                for (int k = 0; k < kStages; ++k)
                {
                    auto& st = sp.ap[(size_t) k];
                    const float y = a * v + st[1];
                    st[1] = st[0];
                    st[0] = v - a * y;
                    v = y;
                }
                sp.loop.push (sanitize (v));
                const float d = len + 0.0004f * (float) sr * (1.0f + sinCycle (sp.ph));
                const float back = sp.lp.lp (sp.loop.readLinear (d));
                sp.fb = safeLimit (back * g, 2.0f, 4.0f);
                out[c] = back;
            }
            wl[i] = hp[0].hp (out[0] * 0.8f);
            wr[i] = hp[1].hp (out[1] * 0.8f);
        }
    }

    std::array<Spring, 2> springs;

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
