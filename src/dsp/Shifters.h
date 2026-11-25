#pragma once
// Delay-line pitch shifters (time domain, polyphonic, no pitch detection).
//   GrainShifter: two crossfaded read taps sweeping through a short window.
//   Used for the low-latency octave layers (window 25-50 ms, i.e. an inherent
//   lag of about half the window -- they are layered under the direct sound)
//   and for the tape Speed / Pitch control (pitch and formants move together,
//   like changing the speed of a tape).

#include "dsp/Common.h"

namespace mellonie::dsp
{
class GrainShifter
{
public:
    void prepare (double sampleRate, float windowMs)
    {
        sr = sampleRate;
        win = std::max (64.0f, windowMs * 0.001f * (float) sr);
        line.prepare ((int) win + 16);
        reset();
    }
    void reset() noexcept
    {
        line.clear();
        ph = 0.0f;
    }
    /** ratio = output/input frequency (0.5 = octave down). */
    float process (float x, float ratio) noexcept
    {
        line.push (x);
        ph += (1.0f - ratio) / win;
        ph -= std::floor (ph);
        const float p2 = ph + 0.5f - std::floor (ph + 0.5f);
        const float d1 = 2.0f + ph * win, d2 = 2.0f + p2 * win;
        const float g1 = 0.5f - 0.5f * std::cos (kTwoPi * ph);
        const float g2 = 1.0f - g1;
        return line.readLinear (d1) * g1 + line.readLinear (d2) * g2;
    }

private:
    double sr = 48000.0;
    float win = 2400.0f, ph = 0.0f;
    DelayLine line;
};
} // namespace mellonie::dsp
