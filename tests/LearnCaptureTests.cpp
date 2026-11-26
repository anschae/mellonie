#include "TestHelpers.h"
#include "capture/TimbreCapture.h"
#include "model/SoundProfile.h"
#include "model/TestSignals.h"

using namespace testutil;
using namespace mellonie;

TEST_CASE ("Pickup Learn end-to-end: noise floor, hum, curve, suggested gain", "[learn]")
{
    const double sr = 48000.0;
    Rig r (sr, 256, 1);
    auto& lc = r.proc.learn;
    lc.silenceSeconds = 0.6;
    lc.strumSeconds = 1.5;
    // phases are timed by the audio fed in, not by the wall clock: a slow CI
    // runner (macOS) otherwise ends the silence phase before enough frames arrived
    int64_t t = 0;
    lc.clock = [&t, sr] { return (double) t / sr; };
    lc.start();
    REQUIRE (lc.getState() == LearnController::State::silence);

    juce::Random rnd (3);
    std::vector<testsig::Pluck> pl;
    for (int i = 0; i < 6; ++i)
        testsig::strum (pl, 0.05 + i * 0.35, { 40, 45, 50, 55, 59, 64 }, 0.3f);
    juce::AudioBuffer<float> strum (1, (int) (3.0 * sr));
    testsig::render (strum, sr, pl);
    int strumPos = 0;
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 20000.0;
    while (lc.getState() != LearnController::State::done && lc.getState() != LearnController::State::failed
           && juce::Time::getMillisecondCounterHiRes() < deadline)
    {
        // ~real time: 10 ms of audio, then let the timer run
        juce::AudioBuffer<float> in (1, 480);
        for (int i = 0; i < 480; ++i, ++t)
        {
            // noise floor (-70 dBFS) + 50 Hz hum (-60 dBFS) always present
            float v = 0.0003f * (rnd.nextFloat() * 2.0f - 1.0f) + 0.001f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 50.0 * t / sr);
            if (lc.getState() == LearnController::State::strum && strumPos < strum.getNumSamples())
                v += strum.getSample (0, strumPos++);
            in.setSample (0, i, v);
        }
        r.run (in, 240);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
    INFO (lc.statusText() << " hum scores " << lc.lastHumScore50 << " / " << lc.lastHumScore60);
    REQUIRE (lc.getState() == LearnController::State::done);
    const auto& p = lc.result();
    REQUIRE (p.valid);
    REQUIRE (p.hasNoise);
    REQUIRE (p.humHz == 50.0f);
    REQUIRE (p.noiseRmsDb < -55.0f);
    REQUIRE (p.noiseRmsDb > -80.0f);
    REQUIRE (p.peakDb > -20.0f);
    REQUIRE (p.suggestedGainDb() == Catch::Approx (juce::jlimit (-24.0f, 24.0f, -12.0f - p.peakDb)));
    // normalised curve: guitar-like (more energy at 200 Hz than at 8 kHz)
    REQUIRE (p.curveAt (200.0f) > p.curveAt (8000.0f) + 10.0f);
    // applying it must not break anything
    r.proc.setPickupProfile (p);
    auto out = r.run (plucks (sr, 110.0f, 1.0, 0.5, 0.3f));
    REQUIRE (allFinite (out));
}

TEST_CASE ("Timbre Capture: vibrato, attack, envelope and resonance of a synthetic instrument", "[capture]")
{
    const double sr = 48000.0;
    // A 220 Hz sawtooth with 5.5 Hz / 25 cents vibrato, 60 ms attack, through a resonance at 1.2 kHz.
    const int n = (int) (3.0 * sr);
    std::vector<float> x ((size_t) n);
    double ph = 0.0;
    dsp::Biquad res;
    res.c = dsp::BiquadCoefs::peaking (1200.0, 3.0, 12.0, sr);
    dsp::Biquad lp;
    lp.c = dsp::BiquadCoefs::lowPass (5000.0, 0.7, sr);
    for (int i = 0; i < n; ++i)
    {
        const double tt = i / sr;
        const double f = 220.0 * std::pow (2.0, 25.0 / 1200.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * tt));
        ph += f / sr;
        ph -= std::floor (ph);
        const double env = std::min (1.0, tt / 0.06) * (tt > 2.6 ? std::max (0.0, 1.0 - (tt - 2.6) / 0.2) : 1.0);
        x[(size_t) i] = (float) (0.3 * env * (2.0 * ph - 1.0));
        x[(size_t) i] = lp.process (res.process (x[(size_t) i]));
    }
    TimbreCapture::Accum acc;
    REQUIRE (TimbreCapture::analyseSignal (x.data(), n, sr, acc));
    auto r = TimbreCapture::finish (acc);
    INFO (r.message);
    REQUIRE (r.ok);
    REQUIRE (r.f0Median == Catch::Approx (220.0f).margin (6.0f));
    REQUIRE (r.sound.vibRate == Catch::Approx (5.5f).margin (1.0f));
    REQUIRE (r.sound.vibDepth > 8.0f);
    REQUIRE (r.sound.attackMs == Catch::Approx (50.0f).margin (35.0f));
    REQUIRE (r.hnrDb > 10.0f);
    // a sawtooth falls ~6 dB/oct; the fitted tilt must be clearly negative
    REQUIRE (r.sound.tilt < -2.0f);
    bool found = false;
    for (int k = 0; k < r.sound.numFormants; ++k)
        if (r.sound.formants[(size_t) k].f > 900.0f && r.sound.formants[(size_t) k].f < 1600.0f && r.sound.formants[(size_t) k].g > 3.0f)
            found = true;
    REQUIRE (found);
    // the result is a valid profile that renders
    SoundData back;
    r.sound.setId ("user_test");
    r.sound.setName ("Test");
    REQUIRE (sounds::fromJson (sounds::toJson (r.sound), back));
    Rig rig;
    rig.proc.setCustomSound (0, back);
    rig.set (pid::bank, (float) kCustomBank);
    rig.prepare();
    auto out = rig.run (plucks (sr, 110.0f, 1.0, 0.5, 0.3f));
    REQUIRE (allFinite (out));
    REQUIRE (peak (out) > 1.0e-3f);
}
