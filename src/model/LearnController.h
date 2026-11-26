#pragma once
// Pickup Learn procedure (message thread):
//   1. Silence (2 s): noise floor spectrum + RMS, mains hum (50/60 Hz)
//   2. Strum (10 s): long-term average spectrum (frames near the noise floor
//      are excluded), peak / RMS level -> suggested input gain
//   3. Result: a PickupProfile the user can name, save and apply.
// The audio thread does the accumulation (dsp::LearnCapture); this class only
// drives the phases with a timer that runs while learning.

#include <functional>
#include <juce_events/juce_events.h>
#include "dsp/SpectralCore.h"
#include "model/PickupProfile.h"

namespace mellonie
{
class LearnController : private juce::Timer
{
public:
    enum class State { idle, silence, silenceStop, strum, strumStop, done, failed };

    explicit LearnController (dsp::LearnCapture& c) : cap (c) {}
    ~LearnController() override { stopTimer(); }

    void start();
    void cancel();

    State getState() const noexcept { return state; }
    /** Progress of the current phase 0..1. */
    float progress() const noexcept;
    juce::String statusText() const;
    const PickupProfile& result() const noexcept { return res; }
    /** Live level of the current capture (dBFS peak), for the panel meter. */
    float liveLevelDb() const noexcept;

    double silenceSeconds = 2.0; // phase lengths (shortened by the tests)
    double strumSeconds = 10.0;
    /** Clock for the phase lengths in seconds. Default: wall clock. The tests
        use the amount of audio fed in, so they don't depend on CI speed. */
    std::function<double()> clock;

    std::function<void()> onStateChange;
    float lastHumScore50 = 0, lastHumScore60 = 0; // diagnostics

private:
    void timerCallback() override;
    void setState (State s);
    bool computeSilence();
    bool computeStrum();
    double now() const;
    void spectrumToPoints (std::array<float, PickupProfile::kPoints>& outDb, bool psd) const;

    dsp::LearnCapture& cap;
    State state = State::idle;
    double phaseStart = 0.0, stopStart = 0.0;
    PickupProfile res;
    juce::String error;
    double silenceFrameEnergy = 0.0;
};
} // namespace mellonie
