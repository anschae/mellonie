#pragma once
// Input conditioning: gain -> 24 dB/oct HPF -> optional mains-hum notches
// (fundamental + 3 harmonics) -> gentle downward expander ("gate") whose
// threshold follows the learned (or tracked) noise floor.

#include "dsp/Biquad.h"

namespace mellonie::dsp
{
class InputStage
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        lastHpf = -1.0f;
        lastHum = -1.0f;
        reset();
        envAtk = onePoleCoef (0.5f, sr);
        envRel = onePoleCoef (40.0f, sr);
        gAtk = onePoleCoef (1.0f, sr);
        gRel = onePoleCoef (60.0f, sr);
    }

    void reset() noexcept
    {
        hp1.reset();
        hp2.reset();
        for (auto& n : notches)
            n.reset();
        env = 0.0f;
        gateGain = 1.0f;
    }

    /** Called once per chunk. humHz = 0 disables the notches. floorDb = noise floor (dBFS RMS). */
    void setup (float hpfHz, float humHz, float gateAmount, float floorDb) noexcept
    {
        if (hpfHz != lastHpf)
        {
            lastHpf = hpfHz;
            hp1.c = BiquadCoefs::highPass (hpfHz, 0.5412, sr);
            hp2.c = BiquadCoefs::highPass (hpfHz, 1.3066, sr);
        }
        if (humHz != lastHum)
        {
            lastHum = humHz;
            numNotches = 0;
            if (humHz > 1.0f)
                for (int h = 1; h <= 4; ++h)
                    if (humHz * h < sr * 0.45)
                        notches[(size_t) numNotches++].c = BiquadCoefs::notch (humHz * h, h <= 2 ? 30.0 : 20.0, sr);
        }
        amount = gateAmount;
        // Open a little above the noise floor; peak envelope of noise ~ RMS + 6 dB.
        thresh = dbToGain (floorDb + 9.0f);
        rangeGain = dbToGain (-36.0f * gateAmount);
    }

    float process (float x) noexcept
    {
        x = hp2.process (hp1.process (x));
        for (int i = 0; i < numNotches; ++i)
            x = notches[(size_t) i].process (x);
        const float a = std::abs (x);
        env = a > env ? a + (env - a) * envAtk : a + (env - a) * envRel;
        if (amount > 0.001f)
        {
            // 1:3 downward expansion below the threshold, limited to the range.
            float target = 1.0f;
            if (env < thresh)
            {
                const float r = env / thresh;
                target = std::max (rangeGain, r * r);
            }
            gateGain = target > gateGain ? target + (gateGain - target) * gAtk : target + (gateGain - target) * gRel;
            x *= gateGain;
        }
        return x;
    }

    float envelope() const noexcept { return env; }

private:
    double sr = 48000.0;
    Biquad hp1, hp2;
    std::array<Biquad, 4> notches;
    int numNotches = 0;
    float lastHpf = -1.0f, lastHum = -1.0f;
    float amount = 0.0f, thresh = 0.0f, rangeGain = 1.0f;
    float env = 0.0f, envAtk = 0, envRel = 0, gateGain = 1.0f, gAtk = 0, gRel = 0;
};
} // namespace mellonie::dsp
