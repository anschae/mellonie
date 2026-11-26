#include "TestHelpers.h"
#include "dsp/AmpPath.h"

using namespace testutil;
using namespace mellonie;

namespace
{
const juce::File examples (ML_NAM_EXAMPLES);
void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (30); }

std::vector<float> runAmp (dsp::AmpPath& a, double sr, float hz, int n, const dsp::AmpPath::Settings& s)
{
    a.prepare (sr, 512);
    std::vector<float> in ((size_t) n), out ((size_t) n);
    for (int i = 0; i < n; ++i)
        in[(size_t) i] = 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
    for (int p = 0; p < n; p += 32)
        a.process (in.data() + p, out.data() + p, std::min (32, n - p), s);
    return out;
}

double rmsOf (const std::vector<float>& x, int from)
{
    double s = 0;
    for (size_t i = (size_t) from; i < x.size(); ++i)
        s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (1, x.size() - (size_t) from));
}
} // namespace

TEST_CASE ("NAM: A2-Full and A2-Lite load and play, at 48 kHz and resampled", "[amp]")
{
    const auto a2 = examples.getChildFile ("A2.nam");
    REQUIRE (a2.existsAsFile());
    dsp::AmpPath::Settings s;
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        std::vector<float> full, lite;
        for (bool isLite : { false, true })
        {
            dsp::AmpPath amp;
            REQUIRE (amp.loadModel (0, a2, isLite));
            INFO (amp.info (0).error);
            REQUIRE (amp.info (0).loaded);
            REQUIRE (amp.info (0).slimmable);
            REQUIRE (amp.info (0).hasLoudness);
            REQUIRE (amp.info (0).typeFull == "A2 Full");
            REQUIRE (amp.info (0).typeLite == "A2 Lite");
            auto out = runAmp (amp, sr, 220.0f, (int) sr, s);
            REQUIRE (amp.modelsActive());
            for (float v : out)
                REQUIRE (std::isfinite (v));
            REQUIRE (rmsOf (out, (int) (0.2 * sr)) > 1.0e-3);
            (isLite ? lite : full) = out;
        }
        double diff = 0;
        for (size_t i = (size_t) (0.2 * sr); i < full.size(); ++i)
            diff += std::abs (full[i] - lite[i]);
        INFO ("sr " << sr);
        REQUIRE (diff > 1.0); // Full and Lite are different networks
    }
}

TEST_CASE ("NAM: separate A2-Full and A2-Lite files load (A2 fast path)", "[amp]")
{
    // split the combined example file into two single-network files
    juce::var root = juce::JSON::parse (examples.getChildFile ("A2.nam"));
    auto* subs = root["config"]["submodels"].getArray();
    REQUIRE (subs != nullptr);
    REQUIRE (subs->size() == 2);
    for (int i = 0; i < 2; ++i)
    {
        juce::var model = (*subs)[i]["model"];
        if (auto* o = model.getDynamicObject())
        {
            o->setProperty ("metadata", root["metadata"]);
            o->setProperty ("sample_rate", root["sample_rate"]);
        }
        const auto f = juce::File::createTempFile (".nam");
        f.replaceWithText (juce::JSON::toString (model, true));
        dsp::AmpPath amp;
        INFO ((i == 0 ? "lite" : "full"));
        REQUIRE (amp.loadModel (0, f, false));
        REQUIRE (! amp.info (0).slimmable);
        REQUIRE (amp.info (0).typeFull == (i == 0 ? "A2 Lite" : "A2 Full"));
        auto out = runAmp (amp, 48000.0, 220.0f, 24000, dsp::AmpPath::Settings {});
        REQUIRE (rmsOf (out, 4800) > 1.0e-3);
        for (float v : out)
            REQUIRE (std::isfinite (v));
        f.deleteFile();
    }
}

TEST_CASE ("NAM: switching Full / Lite while running, A1 and LSTM models, invalid files", "[amp]")
{
    dsp::AmpPath amp;
    REQUIRE (amp.loadModel (0, examples.getChildFile ("A2.nam"), false));
    REQUIRE (amp.loadModel (1, examples.getChildFile ("wavenet_a1_standard.nam"), false));
    REQUIRE (amp.info (1).typeFull == "A1 WaveNet Standard");
    REQUIRE (amp.loadModel (2, examples.getChildFile ("lstm.nam"), false));
    dsp::AmpPath::Settings s;
    amp.prepare (48000.0, 512);
    std::vector<float> in (32, 0.1f), out (32);
    for (int b = 0; b < 400; ++b)
    {
        if (b == 100) amp.setSlotLite (0, true);
        if (b == 200) amp.setSlotLite (0, false);
        if (b == 300) amp.clearModel (1);
        for (int i = 0; i < 32; ++i)
            in[(size_t) i] = 0.2f * (float) std::sin (0.05 * (b * 32 + i));
        amp.process (in.data(), out.data(), 32, s);
        for (float v : out)
            REQUIRE (std::isfinite (v));
        amp.collectGarbage();
    }
    const auto bad = juce::File::createTempFile (".nam");
    bad.replaceWithText ("{ \"architecture\": \"Nonsense\", \"config\": {} }");
    REQUIRE (! amp.loadModel (2, bad, false));
    REQUIRE (amp.info (2).error.isNotEmpty());
    bad.deleteFile();
}

TEST_CASE ("Amp path: empty slots pass the guitar through, aligned in both modes", "[amp][latency]")
{
    for (int mode : { 0, 1 })
    {
        Rig r (48000.0, 128, 1);
        r.set (pid::mode, (float) mode);
        r.set (pid::ampMix, 1.0f); // only the amp path
        r.set (pid::rvMix, 0.0f);
        r.set (pid::gate, 0.0f);
        r.prepare();
        pump();
        const int lat = r.proc.getLatencySamples();
        juce::AudioBuffer<float> in (1, 24000);
        in.clear();
        in.setSample (0, 1000, 0.5f);
        auto out = r.run (in);
        int at = -1;
        for (int i = 0; i < out.getNumSamples(); ++i)
            if (std::abs (out.getSample (0, i)) > 0.2f) { at = i; break; }
        INFO ("mode " << mode << " latency " << lat);
        REQUIRE (at == 1000 + lat);
    }
}

TEST_CASE ("Cabinet IR: loads, convolves, clears; models + IR survive a state round-trip", "[amp][state]")
{
    const double sr = 48000.0;
    // a short decaying-noise "cabinet"
    const auto irFile = juce::File::createTempFile (".wav");
    {
        juce::AudioBuffer<float> ir (1, 4800);
        juce::Random rnd (2);
        for (int i = 0; i < ir.getNumSamples(); ++i)
            ir.setSample (0, i, (rnd.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / 600.0f));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (irFile.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 24, {}, 0));
        REQUIRE (w != nullptr);
        os.release();
        w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    }
    const auto namCopy = juce::File::createTempFile (".nam");
    REQUIRE (examples.getChildFile ("A2.nam").copyFileTo (namCopy));

    Rig a (sr, 128, 1);
    juce::String err;
    REQUIRE (a.proc.loadIR (irFile, err));
    REQUIRE (a.proc.loadNamModel (1, namCopy));
    a.set (pid::ampMix, 1.0f);
    a.set (pid::namSize2, 1.0f); // Lite
    a.prepare();
    auto out = a.run (plucks (sr, 110.0f, 1.0, 0.5, 0.3f));
    REQUIRE (allFinite (out));
    REQUIRE (peak (out) > 1.0e-3f);

    juce::MemoryBlock mb;
    a.proc.getStateInformation (mb);
    namCopy.deleteFile(); // the project must not depend on the file any more
    irFile.deleteFile();

    Rig b (sr, 128, 1);
    b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
    REQUIRE (b.proc.engine.amp.info (1).loaded);
    REQUIRE (b.proc.engine.amp.info (1).slimmable);
    REQUIRE (b.proc.engine.amp.hasIR());
    REQUIRE (b.proc.getParam (pid::namSize2) == 1.0f);
    b.prepare();
    auto out2 = b.run (plucks (sr, 110.0f, 1.0, 0.5, 0.3f));
    REQUIRE (allFinite (out2));
    REQUIRE (peak (out2) > 1.0e-3f);

    b.proc.clearIR();
    b.proc.clearNamModel (1);
    REQUIRE (! b.proc.engine.amp.hasIR());
    REQUIRE (! b.proc.engine.amp.info (1).loaded);
}

TEST_CASE ("Effects routing: master, Mello only, amp only", "[amp][effects]")
{
    auto echoEnergy = [] (int route)
    {
        Rig r (48000.0, 128, 1);
        r.set (pid::ampMix, 1.0f); // only the (empty = clean) amp path is audible
        r.set (pid::fxRoute, (float) route);
        r.set (pid::rvMix, 0.0f);
        r.set (pid::gate, 0.0f);
        r.set (pid::echoOn, 1.0f);
        r.set (pid::echoTime, 100.0f);
        r.set (pid::echoMix, 1.0f);
        r.set (pid::echoRepeat, 0.0f);
        r.set (pid::echoWow, 0.0f);
        r.prepare();
        juce::AudioBuffer<float> in (1, 24000);
        in.clear();
        for (int i = 0; i < 48; ++i)
            in.setSample (0, 1000 + i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 48000.0));
        auto out = r.run (in);
        return rms (out, 0, 1000 + 4700, 500);
    };
    const double master = echoEnergy (0), mello = echoEnergy (1), ampOnly = echoEnergy (2);
    INFO ("master " << master << " mello " << mello << " amp " << ampOnly);
    REQUIRE (master > 1.0e-3);
    REQUIRE (ampOnly > 1.0e-3);
    REQUIRE (mello < master * 0.05);
}
