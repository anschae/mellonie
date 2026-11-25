#pragma once
// Ensemble: 1-8 voices from one modulated delay line (time domain, low latency).
// Voice 0 sits at ~1 ms (keeps the attack immediate); the others spread over
// 6-20 ms. Each voice has
//   * a slow detune LFO (sinusoidal delay modulation whose peak pitch
//     deviation equals the voice's detune in cents),
//   * its own vibrato (rate/depth randomised around the sound's values),
//     faded in after each onset (delayed vibrato),
//   * slight timbre (one-pole tilt) and level variation, stereo position.

#include "dsp/Common.h"

namespace mellonie::dsp
{
class Ensemble
{
public:
    static constexpr int kMaxVoices = 8;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.prepare ((int) (0.05 * sr) + 64);
        rng.seed (0xE55E);
        for (int v = 0; v < kMaxVoices; ++v)
        {
            auto& vc = voices[(size_t) v];
            vc.detPh = rng.uni();
            vc.vibPh = rng.uni();
            vc.detRate = 0.12f + 0.3f * rng.uni();
            vc.rateVar = rng.bi();
            vc.depthVar = rng.bi();
            vc.tiltVar = rng.bi();
            vc.lvlPh = rng.uni();
            vc.lvlRate = 0.05f + 0.2f * rng.uni();
            vc.lp.reset();
            vc.detSign = (v % 2 == 0) ? 1.0f : -1.0f;
        }
        reset();
    }

    void reset() noexcept
    {
        line.clear();
        vibEnv = 0.0f;
        sinceOnset = 1.0e6f;
        for (auto& vc : voices)
            vc.lp.reset();
    }

    struct Settings
    {
        int voices = 1;
        float amount = 0.7f;     // 0..1: level of the extra voices / detune / spread
        float detuneCents = 6.0f;
        float vibRate = 5.0f, vibCents = 8.0f, vibDelayMs = 250.0f;
        float random = 0.5f, spread = 0.7f;
    };

    void onset() noexcept { sinceOnset = 0.0f; }

    void process (const float* in, float* outL, float* outR, int n, const Settings& s) noexcept
    {
        const int nv = std::clamp (s.voices, 1, kMaxVoices);
        const float dt = 1.0f / (float) sr;
        const float cToRatio = 0.000577623f; // ln2 / 1200
        // per-chunk voice setup
        std::array<float, kMaxVoices> base {}, detAmp {}, vibAmp {}, vibInc {}, detInc {}, gl {}, gr {}, lvlAmp {};
        float norm = 0.0f;
        for (int v = 0; v < nv; ++v)
        {
            auto& vc = voices[(size_t) v];
            const float extra = v == 0 ? 1.0f : s.amount;
            base[(size_t) v] = v == 0 ? 0.001f * (float) sr : (0.006f + 0.014f * (float) v / (float) std::max (1, nv - 1)) * (float) sr;
            const float det = v == 0 ? (nv > 1 ? 0.25f : 0.0f) : (0.5f + 0.5f * (float) v / (float) std::max (1, nv - 1));
            const float detC = s.detuneCents * det * s.amount * (1.0f + 0.3f * s.random * vc.depthVar);
            detAmp[(size_t) v] = detC * cToRatio / (kTwoPi * vc.detRate) * (float) sr;
            detInc[(size_t) v] = vc.detRate * dt;
            const float vr = s.vibRate * (1.0f + 0.15f * s.random * vc.rateVar);
            const float vcents = s.vibCents * (1.0f + 0.35f * s.random * vc.depthVar);
            vibAmp[(size_t) v] = vcents * cToRatio / (kTwoPi * vr) * (float) sr;
            vibInc[(size_t) v] = vr * dt;
            lvlAmp[(size_t) v] = 0.18f * s.random * extra;
            float pan = 0.0f;
            if (nv > 1)
                pan = s.spread * s.amount * (v == 0 ? 0.0f : ((v % 2 == 1) ? 1.0f : -1.0f) * (0.4f + 0.6f * (float) ((v + 1) / 2) / (float) ((nv) / 2 + 1)));
            panGains (pan, gl[(size_t) v], gr[(size_t) v]);
            gl[(size_t) v] *= extra;
            gr[(size_t) v] *= extra;
            norm += extra * extra;
            vc.lp.setup (6000.0f + 6000.0f * (1.0f + vc.tiltVar * s.random), sr);
        }
        norm = 1.0f / std::sqrt (std::max (1.0f, norm));

        const float delaySamp = s.vibDelayMs * 0.001f * (float) sr;
        const float vibFadeInc = 1.0f / (0.3f * (float) sr);
        for (int i = 0; i < n; ++i)
        {
            line.push (in[i]);
            sinceOnset += 1.0f;
            if (sinceOnset < delaySamp)
                vibEnv = std::max (0.0f, vibEnv - 4.0f * vibFadeInc);
            else
                vibEnv = std::min (1.0f, vibEnv + vibFadeInc);
            float l = 0.0f, r = 0.0f;
            for (int v = 0; v < nv; ++v)
            {
                auto& vc = voices[(size_t) v];
                vc.detPh += detInc[(size_t) v];
                vc.detPh -= std::floor (vc.detPh);
                vc.vibPh += vibInc[(size_t) v];
                vc.vibPh -= std::floor (vc.vibPh);
                vc.lvlPh += vc.lvlRate * dt;
                vc.lvlPh -= std::floor (vc.lvlPh);
                const float d = base[(size_t) v] + detAmp[(size_t) v] * (1.0f + sinCycle (vc.detPh))
                              + vibAmp[(size_t) v] * vibEnv * (1.0f + sinCycle (vc.vibPh));
                float y = line.read (d);
                if (v > 0)
                    y = y + 0.35f * s.random * (vc.lp.lp (y) - y);
                y *= 1.0f + lvlAmp[(size_t) v] * sinCycle (vc.lvlPh);
                l += y * gl[(size_t) v];
                r += y * gr[(size_t) v];
            }
            outL[i] = l * norm;
            outR[i] = r * norm;
        }
    }

private:
    struct Voice
    {
        float detPh = 0, vibPh = 0, detRate = 0.2f, rateVar = 0, depthVar = 0, tiltVar = 0, lvlPh = 0, lvlRate = 0.1f, detSign = 1.0f;
        OnePole lp;
    };
    double sr = 48000.0;
    DelayLine line;
    std::array<Voice, kMaxVoices> voices;
    Rng rng;
    float vibEnv = 0.0f, sinceOnset = 1.0e6f;
};
} // namespace mellonie::dsp
