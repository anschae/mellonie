#include "TestHelpers.h"
#include "dsp/SpectralCore.h"
#include "model/FactoryPresets.h"
#include "model/PickupProfile.h"
#include "model/SoundProfile.h"
#include "model/TestSignals.h"

using namespace testutil;
using namespace mellonie;

namespace
{
/** Pumps the message loop so AsyncUpdaters (latency reporting) run. */
void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (30); }

juce::AudioBuffer<float> noise (double sr, double seconds, float amp = 0.3f)
{
    juce::Random r (42);
    juce::AudioBuffer<float> b (1, (int) (seconds * sr));
    for (int i = 0; i < b.getNumSamples(); ++i)
        b.setSample (0, i, amp * (r.nextFloat() * 2.0f - 1.0f));
    return b;
}

bool hasDenormals (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (ch, i);
            if (v != 0.0f && std::abs (v) < std::numeric_limits<float>::min())
                return true;
        }
    return false;
}
} // namespace

TEST_CASE ("Parameter table is consistent", "[params]")
{
    REQUIRE (pid::count == (int) kSpecs.size());
    for (int i = 0; i < pid::count; ++i)
    {
        const auto& s = spec (i);
        REQUIRE (indexOf (s.id) == i);
        if (s.kind == Kind::F || s.kind == Kind::I)
        {
            REQUIRE (s.def >= s.min);
            REQUIRE (s.def <= s.max);
            REQUIRE (s.fromNorm (s.toNorm (s.def)) == Catch::Approx (s.def).margin (1.0e-3));
        }
        if (s.kind == Kind::C)
            REQUIRE (choicesFor (s.choices).size() > juce::roundToInt (s.def));
        REQUIRE (juce::String (s.tooltip).isNotEmpty());
    }
    REQUIRE (choicesFor (ChoiceList::bank)[kCustomBank] == "Custom");
}

TEST_CASE ("STFT perfect reconstruction (identity settings)", "[stft]")
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        dsp::SpectralCore core;
        core.prepare (sr);
        const int N = core.size();
        std::vector<float> ones ((size_t) core.numBins(), 1.0f);
        core.settings.hq = true;
        core.settings.gate = 0.0f;
        auto& ts = core.trackSettings[0];
        ts.active = true;
        ts.env = ones.data();
        ts.sharpen = 0.0f;
        ts.level = 0.0f; // no sustain fill
        const auto in = noise (sr, 1.0);
        std::vector<float> out ((size_t) in.getNumSamples(), 0.0f);
        float* outs[3] = { out.data(), nullptr, nullptr };
        for (int pos = 0; pos < in.getNumSamples(); pos += 32)
        {
            const int n = std::min (32, in.getNumSamples() - pos);
            float* o[3] = { outs[0] + pos, nullptr, nullptr };
            core.process (in.getReadPointer (0) + pos, n, o);
        }
        double err = 0.0;
        for (int i = 2 * N; i < in.getNumSamples(); ++i)
            err = std::max (err, (double) std::abs (out[(size_t) i] - in.getSample (0, i - N)));
        INFO ("sr " << sr << " N " << N << " max error " << err);
        REQUIRE (err < 2.0e-4);
    }
}

TEST_CASE ("Latency is reported correctly in both modes", "[latency]")
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Rig r (sr, 256, 1);
        REQUIRE (r.proc.getLatencySamples() == 0);
        r.set (pid::mode, 1.0f);
        pump();
        REQUIRE (r.proc.getLatencySamples() == dsp::SpectralCore::sizeFor (sr));
        r.set (pid::mode, 0.0f);
        pump();
        REQUIRE (r.proc.getLatencySamples() == 0);
    }
}

TEST_CASE ("Dry path and bypass are delayed by exactly the reported latency", "[latency]")
{
    for (int mode : { 0, 1 })
    {
        Rig r (48000.0, 128, 1);
        r.set (pid::mode, (float) mode);
        r.set (pid::mix, 0.0f); // dry only
        r.prepare();
        pump();
        const int lat = r.proc.getLatencySamples();
        juce::AudioBuffer<float> in (1, 24000);
        in.clear();
        in.setSample (0, 1000, 0.5f);
        auto out = r.run (in);
        int at = -1;
        for (int i = 0; i < out.getNumSamples(); ++i)
            if (std::abs (out.getSample (0, i)) > 0.25f) { at = i; break; }
        REQUIRE (at == 1000 + lat);

        // bypass: same latency
        Rig b (48000.0, 128, 1);
        b.set (pid::mode, (float) mode);
        b.set (pid::bypass, 1.0f);
        b.prepare();
        auto outB = b.run (in);
        at = -1;
        for (int i = 0; i < outB.getNumSamples(); ++i)
            if (std::abs (outB.getSample (0, i)) > 0.25f) { at = i; break; }
        REQUIRE (at == 1000 + lat);
    }
}

TEST_CASE ("HQ output is time-aligned with the dry signal", "[latency]")
{
    // The wet HQ path must not come out before the (delayed) dry signal: compare onsets.
    Rig r (48000.0, 256, 1);
    r.set (pid::mode, 1.0f);
    r.set (pid::rvMix, 0.0f);
    r.set (pid::ensAmt, 0.0f);
    r.set (pid::attackDepth, 0.0f);
    r.set (pid::hiss, 0.0f);
    r.prepare();
    pump();
    const int lat = r.proc.getLatencySamples();
    std::vector<testsig::Pluck> pl { { 0.5, 220.0, 0.4f } };
    juce::AudioBuffer<float> in (1, 48000 * 2);
    testsig::render (in, 48000.0, pl);
    auto out = r.run (in);
    int wetAt = -1;
    const float pk = peak (out);
    for (int i = 0; i < out.getNumSamples(); ++i)
        if (std::abs (out.getSample (0, i)) > pk * 0.1f) { wetAt = i; break; }
    INFO ("wet onset at " << wetAt << ", dry onset at " << 24000 + lat);
    REQUIRE (wetAt >= 24000 + lat - 256);
    REQUIRE (wetAt <= 24000 + lat + 2400);
}

TEST_CASE ("No NaN / Inf / denormals: silence, extreme parameters, sample-rate changes", "[robust]")
{
    juce::Random rnd (7);
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int mode : { 0, 1 })
        {
            Rig r (sr, 512, 2);
            r.set (pid::mode, (float) mode);
            r.prepare();
            auto sil = r.run (silence (sr, 0.5, 2), 512);
            REQUIRE (allFinite (sil));
            REQUIRE (! hasDenormals (sil));
            // random extreme parameter sets with loud noise and plucks
            for (int k = 0; k < 3; ++k)
            {
                for (int i = 0; i < pid::count; ++i)
                {
                    if (i == pid::bypass || i == pid::mode)
                        continue;
                    const auto& s = spec (i);
                    float v;
                    if (s.kind == Kind::C)
                        v = (float) rnd.nextInt (choicesFor (s.choices).size());
                    else if (s.kind == Kind::B)
                        v = (float) rnd.nextInt (2);
                    else
                        v = rnd.nextBool() ? s.max : (rnd.nextBool() ? s.min : s.fromNorm (rnd.nextFloat()));
                    r.set (i, v);
                }
                auto in = concat (noise (sr, 0.3, 0.9f), plucks (sr, 82.4f, 0.6, 0.2, 0.9f));
                for (int bs : { 17, 64, 333 })
                {
                    auto out = r.run (in, bs);
                    REQUIRE (allFinite (out));
                    REQUIRE (peak (out) < 1.0e4f); // all gain stages at their extremes stack up to > +70 dB
                }
            }
            auto tail = r.run (silence (sr, 1.0, 2), 256);
            REQUIRE (allFinite (tail));
            REQUIRE (! hasDenormals (tail));
        }
}

TEST_CASE ("State save / restore round-trip", "[state]")
{
    Rig a;
    a.set (pid::bank, 3.0f);
    a.set (pid::station, 1.5f);
    a.set (pid::decay, 7.5f);
    a.set (pid::hold, 1.0f);
    a.set (pid::mode, 1.0f);
    a.set (pid::speed, -33.0f);
    auto snd = sounds::factory()[5];
    snd.setName ("My Custom Choir");
    snd.levelTrim = 1.5f;
    a.proc.setCustomSound (2, snd);
    PickupProfile pp = pickups::builtIns()[1];
    pp.setName ("Test Guitar");
    pp.humHz = 50.0f;
    a.proc.setPickupProfile (pp);
    a.proc.setPresetName ("User / Test");

    juce::MemoryBlock mb;
    a.proc.getStateInformation (mb);

    Rig b;
    b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
    for (int i = 0; i < pid::count; ++i)
        REQUIRE (b.proc.getParam (i) == Catch::Approx (a.proc.getParam (i)).margin (1.0e-4));
    REQUIRE (juce::String (b.proc.getCustomSound (2).name) == "My Custom Choir");
    REQUIRE (b.proc.getCustomSound (2).levelTrim == Catch::Approx (1.5f));
    REQUIRE (b.proc.getPickupProfile().valid);
    REQUIRE (juce::String (b.proc.getPickupProfile().name) == "Test Guitar");
    REQUIRE (b.proc.getPickupProfile().humHz == 50.0f);
    REQUIRE (b.proc.getPickupProfile().curveDb[20] == Catch::Approx (pp.curveDb[20]).margin (0.01));
    REQUIRE (b.proc.getPresetName() == "User / Test");
}

TEST_CASE ("Sound profile JSON: all factory sounds parse and round-trip", "[profiles]")
{
    const auto& fs = sounds::factory();
    REQUIRE (fs.size() == 14);
    for (const auto& s : fs)
    {
        INFO (s.id);
        REQUIRE (juce::String (s.name).isNotEmpty());
        REQUIRE (s.numFormants > 0);
        SoundData back;
        REQUIRE (sounds::fromJson (sounds::toJson (s), back));
        REQUIRE (juce::String (back.id) == juce::String (s.id));
        REQUIRE (back.numFormants == s.numFormants);
        REQUIRE (back.formants[0].f == Catch::Approx (s.formants[0].f));
        REQUIRE (back.tilt == Catch::Approx (s.tilt));
        REQUIRE (back.ensVoices == s.ensVoices);
        REQUIRE (back.noiseType == s.noiseType);
        REQUIRE (! juce::String (s.name).containsIgnoreCase (juce::String ("mello") + "tron"));
    }
    for (int b = 0; b < kNumFactoryBanks; ++b)
        for (int id : sounds::bankSounds (b))
            REQUIRE ((id >= 0 && id < (int) fs.size()));

    SoundData x;
    juce::String err;
    REQUIRE (! sounds::fromJson ("{ not json", x, &err));
    REQUIRE (! sounds::fromJson ("{\"schema\": 99, \"id\": \"a\", \"envelope\": {}}", x, &err));
    REQUIRE (! sounds::fromJson ("{\"schema\": 1, \"envelope\": {}}", x, &err)); // missing id
    REQUIRE (sounds::fromJson ("{\"schema\": 1, \"id\": \"min\", \"envelope\": {\"formants\": [{\"f\": 99999, \"g\": 100}]}}", x, &err));
    REQUIRE (x.formants[0].f <= 18000.0f); // clamped
    REQUIRE (x.formants[0].g <= 30.0f);
}

TEST_CASE ("Pickup profile JSON round-trip and built-ins", "[profiles]")
{
    const auto& b = pickups::builtIns();
    REQUIRE (b.size() == 4);
    REQUIRE (juce::String (b[0].name) == "Generic");
    PickupProfile p = b[2];
    p.hasNoise = true;
    for (int i = 0; i < PickupProfile::kPoints; ++i)
        p.noisePsdDb[(size_t) i] = -120.0f - (float) i * 0.1f;
    p.noiseRmsDb = -72.0f;
    p.humHz = 60.0f;
    PickupProfile q;
    REQUIRE (pickups::fromJson (pickups::toJson (p), q));
    REQUIRE (q.valid);
    REQUIRE (q.hasNoise);
    REQUIRE (q.humHz == 60.0f);
    REQUIRE (q.noiseRmsDb == Catch::Approx (-72.0f));
    for (int i = 0; i < PickupProfile::kPoints; ++i)
    {
        REQUIRE (q.curveDb[(size_t) i] == Catch::Approx (p.curveDb[(size_t) i]).margin (0.02));
        REQUIRE (q.noisePsdDb[(size_t) i] == Catch::Approx (p.noisePsdDb[(size_t) i]).margin (0.02));
    }
    REQUIRE (! pickups::fromJson ("[]", q));
    REQUIRE (! pickups::fromJson ("{\"schema\":1}", q));
}

TEST_CASE ("Onsets are detected, muting the strings releases the sustain", "[analysis]")
{
    const double sr = 48000.0;
    // 3 chord strums, each muted after 0.9 s
    std::vector<testsig::Pluck> pl;
    for (int i = 0; i < 3; ++i)
        testsig::strum (pl, 0.2 + i * 2.5, { 40, 47, 52, 56, 59, 64 }, 0.25f, 0.2 + i * 2.5 + 0.9);
    juce::AudioBuffer<float> in (1, (int) (8.0 * sr));
    testsig::render (in, sr, pl);

    auto render = [&] (bool muteRelease)
    {
        Rig r (sr, 256, 1);
        r.set (pid::muteRelease, muteRelease ? 1.0f : 0.0f);
        r.set (pid::rvMix, 0.0f);
        r.set (pid::hiss, 0.0f);
        r.set (pid::decay, 20.0f);
        r.prepare();
        auto out = r.run (in);
        REQUIRE (r.proc.engine.onsetCount.load() == 3);
        return out;
    };
    auto withRelease = render (true);
    auto without = render (false);
    // 0.5 s after the first mute (1.1 s): released sound must be much quieter
    const int s0 = (int) (1.6 * sr), len = (int) (0.4 * sr);
    const double a = rms (withRelease, 0, s0, len), b = rms (without, 0, s0, len);
    INFO ("with release " << 20 * std::log10 (a + 1e-12) << " dB, without " << 20 * std::log10 (b + 1e-12) << " dB");
    REQUIRE (a < b * 0.25);
}

TEST_CASE ("Sustain holds the sound longer than the guitar, Hold freezes it", "[sustain]")
{
    const double sr = 48000.0;
    std::vector<testsig::Pluck> pl;
    testsig::strum (pl, 0.2, { 45, 52, 57, 60, 64 }, 0.25f);
    juce::AudioBuffer<float> in (1, (int) (6.0 * sr));
    testsig::render (in, sr, pl);
    auto level = [&] (int sustMode, bool hold, double t)
    {
        Rig r (sr, 256, 1);
        r.set (pid::sustMode, (float) sustMode);
        r.set (pid::hold, hold ? 1.0f : 0.0f);
        r.set (pid::rvMix, 0.0f);
        r.set (pid::hiss, 0.0f);
        r.set (pid::decay, 30.0f); // infinite
        r.prepare();
        auto out = r.run (in);
        UNSCOPED_INFO ("mode " << sustMode << " hold " << hold << ": flux onsets " << r.proc.engine.getCore().debugFluxCount
                               << ", onsets " << r.proc.engine.onsetCount.load());
        return rms (out, 0, (int) (t * sr), (int) (0.3 * sr));
    };
    const double natural = level (0, false, 4.5), sustain = level (1, false, 4.5), hold = level (1, true, 4.5);
    INFO ("natural " << natural << " sustain " << sustain << " hold " << hold);
    REQUIRE (sustain > natural * 1.5);
    REQUIRE (hold >= sustain * 0.9);
}

TEST_CASE ("Factory presets: at least 30, all load and render cleanly", "[presets]")
{
    const auto& fp = factoryPresets();
    REQUIRE (fp.size() >= 31); // Init + 30
    juce::StringArray cats;
    for (auto& p : fp)
    {
        cats.addIfNotAlreadyThere (p.category);
        REQUIRE (! juce::String (p.name).containsIgnoreCase (juce::String ("mello") + "tron"));
    }
    REQUIRE (cats.size() >= 5);
    const auto in = plucks (48000.0, 110.0f, 1.0, 0.5, 0.4f);
    for (auto& p : fp)
    {
        INFO (p.name);
        Rig r (48000.0, 256, 1);
        applyFactoryPreset (r.proc, p);
        r.prepare();
        auto out = r.run (in);
        REQUIRE (allFinite (out));
        REQUIRE (peak (out) < 4.0f);
        REQUIRE (peak (out) > 1.0e-3f);
    }
}
