// mellonie-render: offline render harness.
//
//   mellonie-render --suite [--out renders] [--mode ll|hq|both] [--calibrate resources/sounds]
//       Synthesises the test guitar signals (Karplus-Strong: notes across a 7-string range
//       incl. low B, open chords, arpeggio, palm-muted stops, volume swells), renders them
//       through every factory sound in both modes to WAV files and prints peak / RMS levels.
//       --calibrate rewrites "levelTrim" in the sound JSON files so all sounds are
//       loudness-matched (chords signal, LL mode).
//   mellonie-render --presets [--out renders/presets]
//       Renders the chords signal through every factory preset and reports the levels.
//   mellonie-render input.wav preset.mellonie|factory:<Name>|init output.wav [--mode ll|hq] [--block 256] [--tail 4]
//       [--nam model.nam] [--nam2 ..] [--nam3 ..] [--ir cab.wav] [--amp-mix 0..1] [--lite]   (amp path)
//   mellonie-render --list

#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "model/FactoryPresets.h"
#include "model/SoundProfile.h"
#include "model/TestSignals.h"

using namespace mellonie;

namespace
{
struct Levels
{
    float peakDb = -200, rmsDb = -200;
};

Levels measure (const juce::AudioBuffer<float>& b, int start = 0)
{
    double s = 0;
    float pk = 0;
    const int n = b.getNumSamples() - start;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = start; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (ch, i);
            s += (double) v * v;
            pk = std::max (pk, std::abs (v));
        }
    Levels l;
    l.peakDb = 20.0f * std::log10 (std::max (1.0e-9f, pk));
    l.rmsDb = (float) (10.0 * std::log10 (std::max (1.0e-18, s / std::max (1, n * b.getNumChannels()))));
    return l;
}

juce::AudioBuffer<float> run (MellonieProcessor& proc, const juce::AudioBuffer<float>& in, double sr, int block, double tail, double& rtFactor)
{
    const int total = in.getNumSamples() + (int) (tail * sr);
    juce::AudioBuffer<float> out (2, total);
    juce::MidiBuffer midi;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        if (pos < in.getNumSamples())
            b.copyFrom (0, 0, in, 0, pos, std::min (n, in.getNumSamples() - pos));
        proc.processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, b, ch, 0, n);
    }
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    rtFactor = (total / sr * 1000.0) / std::max (0.001, ms);
    return out;
}

bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr)
        return false;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), 24, {}, 0));
    if (w == nullptr)
        return false;
    os.release();
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

/** Selects factory sound `fi` (bank + station). */
void selectSound (MellonieProcessor& proc, int fi)
{
    for (int b = 0; b < kNumFactoryBanks; ++b)
    {
        const auto ids = sounds::bankSounds (b);
        for (int t = 0; t < 3; ++t)
            if (ids[(size_t) t] == fi)
            {
                proc.setParam (pid::bank, (float) b);
                proc.setParam (pid::station, (float) t);
                return;
            }
    }
}

int usage()
{
    std::puts ("usage: mellonie-render --suite [--out renders] [--mode ll|hq|both] [--calibrate resources/sounds]\n"
               "       mellonie-render --presets [--out renders/presets]\n"
               "       mellonie-render input.wav preset.mellonie|factory:<Name>|init output.wav [--mode ll|hq] [--block 256] [--tail 4]\n"
               "       mellonie-render --list");
    return 1;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (argv[i]);

    juce::StringArray positional;
    juce::String outDir = "renders", modeArg = "both", calibrate, irArg;
    std::array<juce::String, 3> namArgs;
    float ampMixArg = -1.0f;
    bool lite = false;
    int block = 256;
    double tail = 3.0;
    bool suite = false, presetsMode = false, list = false, verbose = false;
    for (int i = 0; i < args.size(); ++i)
    {
        if (args[i] == "--out" && i + 1 < args.size()) outDir = args[++i];
        else if (args[i] == "--mode" && i + 1 < args.size()) modeArg = args[++i];
        else if (args[i] == "--calibrate" && i + 1 < args.size()) calibrate = args[++i];
        else if (args[i] == "--block" && i + 1 < args.size()) block = juce::jmax (1, args[++i].getIntValue());
        else if (args[i] == "--tail" && i + 1 < args.size()) tail = args[++i].getDoubleValue();
        else if (args[i] == "--suite") suite = true;
        else if (args[i] == "--presets") presetsMode = true;
        else if (args[i] == "--list") list = true;
        else if (args[i] == "-v") verbose = true;
        else if (args[i] == "--nam" && i + 1 < args.size()) namArgs[0] = args[++i];
        else if (args[i] == "--nam2" && i + 1 < args.size()) namArgs[1] = args[++i];
        else if (args[i] == "--nam3" && i + 1 < args.size()) namArgs[2] = args[++i];
        else if (args[i] == "--ir" && i + 1 < args.size()) irArg = args[++i];
        else if (args[i] == "--amp-mix" && i + 1 < args.size()) ampMixArg = args[++i].getFloatValue();
        else if (args[i] == "--lite") lite = true;
        else positional.add (args[i]);
    }
    const auto cwd = juce::File::getCurrentWorkingDirectory();

    if (list)
    {
        for (auto& p : factoryPresets())
            std::printf ("%-28s [%s]\n", p.name, p.category);
        return 0;
    }

    const double sr = 48000.0;
    if (suite)
    {
        const auto set = testsig::standardSet();
        const auto& fs = sounds::factory();
        std::vector<int> modes;
        if (modeArg != "hq") modes.push_back (0);
        if (modeArg != "ll") modes.push_back (1);
        std::vector<float> chordRms ((size_t) fs.size(), 0.0f);
        std::printf ("%-14s %-4s", "sound", "mode");
        for (auto& s : set)
            std::printf (" %18s", s.name);
        std::printf ("   (peak / rms dBFS)   rt x\n%-19s", "input");
        for (auto& s : set)
        {
            const auto in = testsig::make (s, sr);
            const auto lv = measure (in);
            std::printf (" %8.1f / %7.1f", lv.peakDb, lv.rmsDb);
            writeWav (cwd.getChildFile (outDir).getChildFile ("input").getChildFile (juce::String (s.name) + ".wav"), in, sr);
        }
        std::printf ("\n");
        for (int fi = 0; fi < (int) fs.size(); ++fi)
            for (int m : modes)
            {
                std::printf ("%-14s %-4s", fs[(size_t) fi].id, m == 0 ? "LL" : "HQ");
                double rtMin = 1.0e9;
                for (auto& s : set)
                {
                    MellonieProcessor proc;
                    proc.setPlayConfigDetails (1, 2, sr, block);
                    proc.resetToDefaults();
                    proc.setParam (pid::mode, (float) m);
                    selectSound (proc, fi);
                    proc.prepareToPlay (sr, block);
                    const auto in = testsig::make (s, sr);
                    double rt = 0;
                    auto out = run (proc, in, sr, block, tail, rt);
                    rtMin = std::min (rtMin, rt);
                    const auto lv = measure (out);
                    std::printf (" %8.1f / %7.1f", lv.peakDb, lv.rmsDb);
                    if (verbose)
                        std::printf (" [%d on]", proc.engine.onsetCount.load());
                    if (juce::String (s.name) == "chords" && m == 0)
                        chordRms[(size_t) fi] = lv.rmsDb;
                    const auto f = cwd.getChildFile (outDir).getChildFile (m == 0 ? "ll" : "hq")
                                       .getChildFile (juce::String (fs[(size_t) fi].id) + "_" + s.name + ".wav");
                    writeWav (f, out, sr);
                }
                std::printf ("   %6.1f\n", rtMin);
            }
        // loudness matching report (chords, LL)
        if (modeArg != "hq")
        {
            auto sorted = chordRms;
            std::sort (sorted.begin(), sorted.end());
            const float median = sorted[sorted.size() / 2];
            float worst = 0.0f;
            std::printf ("\nloudness (chords, LL) relative to the median %.1f dB:\n", median);
            for (int fi = 0; fi < (int) fs.size(); ++fi)
            {
                const float d = chordRms[(size_t) fi] - median;
                worst = std::max (worst, std::abs (d));
                std::printf ("  %-14s %+5.1f dB\n", fs[(size_t) fi].id, d);
            }
            std::printf ("max deviation %.1f dB (%s)\n", worst, worst <= 2.0f ? "OK, within +-2 dB" : "NOT matched");
            if (calibrate.isNotEmpty())
            {
                const auto dir = cwd.getChildFile (calibrate);
                for (int fi = 0; fi < (int) fs.size(); ++fi)
                {
                    auto f = dir.getChildFile (juce::String (fs[(size_t) fi].id) + ".json");
                    juce::var v = juce::JSON::parse (f.loadFileAsString());
                    if (auto* o = v.getDynamicObject())
                    {
                        const float old = (float) (double) o->getProperty ("levelTrim");
                        const float trim = std::round ((old + median - chordRms[(size_t) fi]) * 10.0f) / 10.0f;
                        o->setProperty ("levelTrim", trim);
                        f.replaceWithText (juce::JSON::toString (v, false, 4));
                        std::printf ("  calibrated %-14s levelTrim %+5.1f -> %+5.1f\n", fs[(size_t) fi].id, old, trim);
                    }
                }
            }
        }
        return 0;
    }

    if (presetsMode)
    {
        const auto set = testsig::standardSet();
        const auto& chords = set[1];
        const auto in = testsig::make (chords, sr);
        for (auto& p : factoryPresets())
        {
            MellonieProcessor proc;
            proc.setPlayConfigDetails (1, 2, sr, block);
            applyFactoryPreset (proc, p);
            proc.prepareToPlay (sr, block);
            double rt = 0;
            auto out = run (proc, in, sr, block, tail, rt);
            const auto lv = measure (out);
            std::printf ("%-28s %-12s peak %6.1f  rms %6.1f dBFS   rt x%.0f\n", p.name, p.category, lv.peakDb, lv.rmsDb, rt);
            writeWav (cwd.getChildFile (outDir == "renders" ? "renders/presets" : outDir)
                          .getChildFile (juce::File::createLegalFileName (p.name) + ".wav"),
                      out, sr);
        }
        return 0;
    }

    if (positional.size() < 3)
        return usage();
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (cwd.getChildFile (positional[0])));
    if (reader == nullptr)
    {
        std::fprintf (stderr, "cannot read %s\n", positional[0].toRawUTF8());
        return 2;
    }
    const double fsr = reader->sampleRate;
    juce::AudioBuffer<float> in (1, (int) reader->lengthInSamples);
    {
        juce::AudioBuffer<float> tmp ((int) juce::jlimit (1u, 2u, reader->numChannels), (int) reader->lengthInSamples);
        reader->read (&tmp, 0, tmp.getNumSamples(), 0, true, tmp.getNumChannels() > 1);
        in.copyFrom (0, 0, tmp, 0, 0, tmp.getNumSamples());
        if (tmp.getNumChannels() > 1)
        {
            in.addFrom (0, 0, tmp, 1, 0, tmp.getNumSamples());
            in.applyGain (0.5f);
        }
    }
    MellonieProcessor proc;
    proc.setPlayConfigDetails (1, 2, fsr, block);
    const auto preset = positional[1];
    if (preset.startsWith ("factory:"))
    {
        if (! proc.presets.loadFactory (preset.fromFirstOccurrenceOf ("factory:", false, false)))
        {
            std::fprintf (stderr, "unknown factory preset\n");
            return 3;
        }
    }
    else if (preset != "init")
    {
        auto st = PresetManager::readStateFile (cwd.getChildFile (preset));
        if (! st.isValid())
        {
            std::fprintf (stderr, "cannot read preset %s\n", preset.toRawUTF8());
            return 3;
        }
        proc.restoreState (st, false);
    }
    for (int k = 0; k < 3; ++k)
        if (namArgs[(size_t) k].isNotEmpty())
        {
            static constexpr int sizeIds[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
            proc.setParam (sizeIds[k], lite ? 1.0f : 0.0f);
            if (! proc.loadNamModel (k, cwd.getChildFile (namArgs[(size_t) k])))
            {
                std::fprintf (stderr, "cannot load NAM model: %s\n", proc.engine.amp.info (k).error.toRawUTF8());
                return 5;
            }
        }
    if (irArg.isNotEmpty())
    {
        juce::String err;
        if (! proc.loadIR (cwd.getChildFile (irArg), err))
        {
            std::fprintf (stderr, "cannot load IR: %s\n", err.toRawUTF8());
            return 5;
        }
    }
    if (ampMixArg >= 0.0f)
        proc.setParam (pid::ampMix, juce::jlimit (0.0f, 1.0f, ampMixArg));
    if (modeArg == "hq") proc.setParam (pid::mode, 1.0f);
    if (modeArg == "ll") proc.setParam (pid::mode, 0.0f);
    proc.prepareToPlay (fsr, block);
    double rt = 0;
    auto out = run (proc, in, fsr, block, tail, rt);
    const auto lv = measure (out);
    if (! writeWav (cwd.getChildFile (positional[2]), out, fsr))
    {
        std::fprintf (stderr, "cannot write output\n");
        return 4;
    }
    std::printf ("peak %.1f dBFS, rms %.1f dBFS, latency %d samples, realtime x%.1f\n", lv.peakDb, lv.rmsDb, proc.getLatencySamples(), rt);
    return 0;
}
