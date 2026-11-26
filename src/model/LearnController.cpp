#include "model/LearnController.h"

namespace mellonie
{
double LearnController::now() const
{
    return clock ? clock() : juce::Time::getMillisecondCounterHiRes() * 0.001;
}

void LearnController::start()
{
    res = PickupProfile {};
    res.noisePsdDb.fill (-200.0f);
    error.clear();
    silenceFrameEnergy = 0.0;
    cap.excludeBelowEnergy.store (0.0f);
    cap.requested.store (dsp::LearnCapture::silence, std::memory_order_release);
    phaseStart = now();
    setState (State::silence);
    startTimerHz (20);
}

void LearnController::cancel()
{
    cap.requested.store (dsp::LearnCapture::idle, std::memory_order_release);
    stopTimer();
    setState (State::idle);
}

float LearnController::progress() const noexcept
{
    const double t = now() - phaseStart;
    switch (state)
    {
        case State::silence: return (float) juce::jlimit (0.0, 1.0, t / silenceSeconds);
        case State::strum: return (float) juce::jlimit (0.0, 1.0, t / strumSeconds);
        case State::silenceStop:
        case State::strumStop:
        case State::done: return 1.0f;
        case State::idle:
        case State::failed: break;
    }
    return 0.0f;
}

juce::String LearnController::statusText() const
{
    switch (state)
    {
        case State::idle: return "Press START. Step 1 measures the noise of your rig, step 2 the sound of your guitar.";
        case State::silence:
        case State::silenceStop: return "1/2  SILENCE - hands off the strings, guitar volume up.";
        case State::strum:
        case State::strumStop: return "2/2  STRUM - let all open strings ring, then play chords up the neck and some high notes.";
        case State::done:
        {
            juce::String s = "Done. Suggested input gain " + juce::String (res.suggestedGainDb(), 1) + " dB";
            if (res.humHz > 0.0f)
                s << ", mains hum detected at " << juce::String ((int) res.humHz) << " Hz";
            return s + ". Name the profile and save it.";
        }
        case State::failed: return error;
    }
    return {};
}

float LearnController::liveLevelDb() const noexcept
{
    return 20.0f * std::log10 (std::max (1.0e-6f, cap.peak.load (std::memory_order_relaxed)));
}

void LearnController::setState (State s)
{
    state = s;
    if (onStateChange)
        onStateChange();
}

void LearnController::timerCallback()
{
    const double t = now();
    const bool acked = cap.running.load (std::memory_order_acquire) == dsp::LearnCapture::idle;
    switch (state)
    {
        case State::silence:
            if (t - phaseStart >= silenceSeconds)
            {
                cap.requested.store (dsp::LearnCapture::idle, std::memory_order_release);
                stopStart = t;
                setState (State::silenceStop);
            }
            break;
        case State::silenceStop:
            if (acked || t - stopStart > 0.5) // no audio running: nobody writes any more
            {
                if (! computeSilence())
                {
                    stopTimer();
                    setState (State::failed);
                    return;
                }
                cap.requested.store (dsp::LearnCapture::strum, std::memory_order_release);
                phaseStart = now();
                setState (State::strum);
            }
            break;
        case State::strum:
            if (t - phaseStart >= strumSeconds)
            {
                cap.requested.store (dsp::LearnCapture::idle, std::memory_order_release);
                stopStart = t;
                setState (State::strumStop);
            }
            break;
        case State::strumStop:
            if (acked || t - stopStart > 0.5)
            {
                stopTimer();
                setState (computeStrum() ? State::done : State::failed);
            }
            break;
        case State::idle:
        case State::done:
        case State::failed:
            stopTimer();
            break;
    }
    if (onStateChange && (state == State::silence || state == State::strum))
        onStateChange(); // progress
}

void LearnController::spectrumToPoints (std::array<float, PickupProfile::kPoints>& outDb, bool psd) const
{
    const int frames = std::max (1, cap.frames.load());
    const int bins = (int) cap.accum.size();
    const double binHz = cap.sampleRate / cap.fftSize;
    for (int i = 0; i < PickupProfile::kPoints; ++i)
    {
        const double f = PickupProfile::pointHz (i);
        int k0 = (int) std::floor (f * std::exp2 (-1.0 / 12.0) / binHz);
        int k1 = (int) std::ceil (f * std::exp2 (1.0 / 12.0) / binHz);
        k0 = juce::jlimit (1, std::max (1, bins - 1), k0);
        k1 = juce::jlimit (k0, std::max (1, bins - 1), k1);
        double p = 0.0;
        for (int k = k0; k <= k1 && k < bins; ++k)
            p += cap.accum[(size_t) k];
        p /= (double) (k1 - k0 + 1) * frames; // mean |X|^2
        if (psd)
            p = 2.0 * p / (cap.sampleRate * cap.windowSumSq); // one-sided PSD (1/Hz)
        outDb[(size_t) i] = (float) (10.0 * std::log10 (std::max (1.0e-30, p)));
    }
}

bool LearnController::computeSilence()
{
    const int frames = cap.frames.load();
    if (frames < 20 || cap.accum.empty())
    {
        error = "No audio is running. Start playback / enable the input (Standalone: check the audio settings) and try again.";
        return false;
    }
    spectrumToPoints (res.noisePsdDb, true);
    res.hasNoise = true;
    const double rms = cap.samples > 0 ? std::sqrt (cap.sumSq / (double) cap.samples) : 0.0;
    res.noiseRmsDb = (float) (20.0 * std::log10 (std::max (1.0e-7, rms)));
    silenceFrameEnergy = cap.frameEnergySum / std::max (1, frames);
    // strum: ignore frames less than 15 dB above the noise floor
    cap.excludeBelowEnergy.store ((float) (silenceFrameEnergy * 31.6));

    // mains hum: harmonics stand out against their neighbours
    // score = strongest harmonic above its two neighbour references (dB)
    double s50 = -100.0, s60 = -100.0;
    for (int h = 0; h < 4; ++h)
    {
        s50 = std::max (s50, 10.0 * std::log10 ((cap.humAcc[(size_t) h] + 1.0e-30) / (cap.humRef[(size_t) h] + 1.0e-30)));
        s60 = std::max (s60, 10.0 * std::log10 ((cap.humAcc[(size_t) h + 4] + 1.0e-30) / (cap.humRef[(size_t) h + 4] + 1.0e-30)));
    }
    lastHumScore50 = (float) s50;
    lastHumScore60 = (float) s60;
    res.humHz = 0.0f;
    if (std::max (s50, s60) > 15.0 && rms > 1.0e-6)
        res.humHz = s50 > s60 ? 50.0f : 60.0f;
    return true;
}

bool LearnController::computeStrum()
{
    const int frames = cap.frames.load();
    if (frames < 40)
    {
        error = "Not enough signal: play louder (or raise the input gain) and try again.";
        return false;
    }
    spectrumToPoints (res.curveDb, false);
    pickups::normalise (res.curveDb);
    // light 3-point smoothing (the points are already 1/6-octave averages)
    auto c = res.curveDb;
    for (int i = 1; i < PickupProfile::kPoints - 1; ++i)
        res.curveDb[(size_t) i] = 0.25f * c[(size_t) i - 1] + 0.5f * c[(size_t) i] + 0.25f * c[(size_t) i + 1];
    res.peakDb = 20.0f * std::log10 (std::max (1.0e-6f, cap.peak.load()));
    const double rms = cap.samples > 0 ? std::sqrt (cap.sumSq / (double) cap.samples) : 0.0;
    res.rmsDb = (float) (20.0 * std::log10 (std::max (1.0e-7, rms)));
    res.valid = true;
    res.setName ("My Guitar");
    return true;
}
} // namespace mellonie
