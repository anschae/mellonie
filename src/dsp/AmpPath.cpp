#include "dsp/AmpPath.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"
#include "json.hpp"

namespace mellonie::dsp
{
AmpPath::Model AmpPath::clearMarker;

namespace
{
/** Human-readable type of a (sub)model config: "A2 Full", "A2 Lite", "A1 WaveNet", "LSTM", ... */
juce::String describe (const nlohmann::json& m)
{
    const auto arch = m.value ("architecture", std::string ("?"));
    if (arch == "WaveNet")
    {
        try
        {
            const auto& layers = m.at ("config").at ("layers");
            const auto& l0 = layers.at (0);
            const int ch = l0.value ("channels", 0);
            const auto dil = l0.value ("dilations", std::vector<int> {});
            // A2 signature: dilations 1, 3, 7, 17, 41, 101, 239 ... with 3 (Lite) or 8 (Full) channels
            const bool a2 = dil.size() >= 7 && dil[0] == 1 && dil[1] == 3 && dil[2] == 7 && dil[3] == 17 && dil[6] == 239;
            if (a2 && ch == 8) return "A2 Full";
            if (a2 && ch == 3) return "A2 Lite";
            if (a2) return "A2 (" + juce::String (ch) + " ch)";
            if (ch == 16) return "A1 WaveNet Standard";
            if (ch == 12) return "A1 WaveNet Lite";
            if (ch == 8) return "A1 WaveNet Feather";
            if (ch == 4) return "A1 WaveNet Nano";
            return "WaveNet (" + juce::String (ch) + " ch)";
        }
        catch (...)
        {
            return "WaveNet";
        }
    }
    return juce::String (arch);
}
} // namespace

AmpPath::AmpPath()
{
    for (auto& p : pending)
        p.store (nullptr);
    for (auto& r : retired)
        r.store (nullptr);
}

AmpPath::~AmpPath()
{
    for (int s = 0; s < kSlots; ++s)
    {
        Model* p = pending[(size_t) s].exchange (nullptr);
        if (p != nullptr && p != &clearMarker && p != active[(size_t) s])
            delete p;
        Model* r = retired[(size_t) s].exchange (nullptr);
        if (r != nullptr && r != active[(size_t) s])
            delete r;
        delete active[(size_t) s];
        active[(size_t) s] = nullptr;
        current[(size_t) s] = nullptr;
    }
}

// ---------------------------------------------------------------------------
void AmpPath::collectGarbage()
{
    for (auto& r : retired)
        delete r.exchange (nullptr);
}

void AmpPath::publish (int slot, Model* m)
{
    collectGarbage();
    Model* old = pending[(size_t) slot].exchange (m);
    if (old != nullptr && old != &clearMarker)
        delete old; // never seen by the audio thread
    current[(size_t) slot] = m == &clearMarker ? nullptr : m;
}

bool AmpPath::finishLoad (int slot, std::unique_ptr<nam::DSP> dsp, const juce::String& json, const juce::String& name, bool lite)
{
    auto& inf = infos[(size_t) slot];
    if (dsp == nullptr)
    {
        inf.error = "Could not create the model.";
        return false;
    }
    auto m = std::make_unique<Model>();
    inf = NamModelInfo {};
    inf.name = name;
    inf.sampleRate = dsp->GetExpectedSampleRate() > 0.0 ? dsp->GetExpectedSampleRate() : kModelRate;
    inf.slimmable = dynamic_cast<nam::SlimmableModel*> (dsp.get()) != nullptr;
    inf.hasLoudness = dsp->HasLoudness();
    if (inf.hasLoudness)
    {
        inf.loudness = (float) dsp->GetLoudness();
        // normalise like the NAM plugin, but to -26 dB instead of -18 dB so that the amp
        // sits at about the level of the tape sound (measured with the render harness)
        m->normDb = juce::jlimit (-24.0f, 24.0f, -26.0f - inf.loudness);
    }
    try
    {
        const auto cfg = nlohmann::json::parse (json.toStdString());
        inf.architecture = juce::String (cfg.value ("architecture", std::string ("?")));
        inf.typeFull = describe (cfg);
        if (inf.architecture == "SlimmableContainer")
        {
            // submodels are ordered small -> large: first = Lite, last = Full
            const auto& subs = cfg.at ("config").at ("submodels");
            if (subs.size() >= 2)
            {
                inf.typeLite = describe (subs.front().at ("model"));
                inf.typeFull = describe (subs.back().at ("model"));
            }
        }
    }
    catch (...)
    {
        if (inf.typeFull.isEmpty())
            inf.typeFull = inf.architecture.isNotEmpty() ? inf.architecture : juce::String ("?");
    }
    if (inf.slimmable)
        if (auto* sl = dynamic_cast<nam::SlimmableModel*> (dsp.get()))
            sl->SetSlimmableSize (lite ? 0.0 : 1.0);
    dsp->Reset (kModelRate, kMaxModelFrames);
    m->dsp = std::move (dsp);
    m->json = json;
    inf.loaded = true;
    publish (slot, m.release());
    return true;
}

bool AmpPath::loadModel (int slot, const juce::File& file, bool lite)
{
    slot = juce::jlimit (0, kSlots - 1, slot);
    const auto text = file.loadFileAsString();
    return loadModelFromJson (slot, text, file.getFileNameWithoutExtension(), lite);
}

bool AmpPath::loadModelFromJson (int slot, const juce::String& json, const juce::String& name, bool lite)
{
    slot = juce::jlimit (0, kSlots - 1, slot);
    try
    {
        const auto cfg = nlohmann::json::parse (json.toStdString());
        nam::DspLoadOptions opt;
        opt.prewarm = true;
        auto dsp = nam::get_dsp (cfg, opt);
        return finishLoad (slot, std::move (dsp), json, name, lite);
    }
    catch (const std::exception& e)
    {
        infos[(size_t) slot] = NamModelInfo {};
        infos[(size_t) slot].error = juce::String ("Not a valid NAM model: ") + e.what();
    }
    catch (...)
    {
        infos[(size_t) slot] = NamModelInfo {};
        infos[(size_t) slot].error = "Not a valid NAM model.";
    }
    return false;
}

void AmpPath::clearModel (int slot)
{
    slot = juce::jlimit (0, kSlots - 1, slot);
    infos[(size_t) slot] = NamModelInfo {};
    publish (slot, &clearMarker);
}

void AmpPath::setSlotLite (int slot, bool lite)
{
    slot = juce::jlimit (0, kSlots - 1, slot);
    if (auto* m = current[(size_t) slot])
        if (auto* sl = dynamic_cast<nam::SlimmableModel*> (m->dsp.get()))
            sl->SetSlimmableSize (lite ? 0.0 : 1.0); // thread-safe, not real-time: message thread
}

// ---------------------------------------------------------------------------
bool AmpPath::loadIRFromData (const juce::MemoryBlock& data, const juce::String& name, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, false)));
    if (reader == nullptr)
    {
        error = "Not a readable audio file (WAV / AIFF / FLAC).";
        return false;
    }
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 3.0));
    if (len < 8)
    {
        error = "The IR is empty.";
        return false;
    }
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, reader->numChannels), len);
    reader->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    juce::AudioBuffer<float> mono (1, len);
    mono.copyFrom (0, 0, b, 0, 0, len);
    if (b.getNumChannels() > 1)
    {
        mono.addFrom (0, 0, b, 1, 0, len);
        mono.applyGain (0.5f);
    }
    conv.loadImpulseResponse (std::move (mono), reader->sampleRate, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes,
                              juce::dsp::Convolution::Normalise::yes);
    irFileData = data;
    irFileName = name;
    irLoaded.store (true);
    return true;
}

bool AmpPath::loadIR (const juce::File& file, juce::String& error)
{
    juce::MemoryBlock mb;
    if (! file.loadFileAsData (mb))
    {
        error = "Cannot read " + file.getFileName();
        return false;
    }
    return loadIRFromData (mb, file.getFileNameWithoutExtension(), error);
}

void AmpPath::clearIR()
{
    irLoaded.store (false);
    irFileData.reset();
    irFileName.clear();
    conv.loadImpulseResponse (juce::AudioBuffer<float> (1, 1), sr, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no,
                              juce::dsp::Convolution::Normalise::no);
}

// ---------------------------------------------------------------------------
void AmpPath::prepare (double sampleRate, int)
{
    sr = sampleRate;
    resampling = std::abs (sr - kModelRate) > 1.0;
    const int maxIn = kChunk * 4 + 64;
    up.prepare (sr / kModelRate, 4096);
    down.prepare (kModelRate / sr, 4096);
    resamplerLatency = resampling ? (int) std::lround (up.prefill + 2 + (down.prefill + 2) * sr / kModelRate) : 0;
    modelA.assign ((size_t) kMaxModelFrames, 0.0f);
    modelB.assign ((size_t) kMaxModelFrames, 0.0f);
    work.assign ((size_t) maxIn, 0.0f);
    // models (not concurrent with process): take pending ones over and reset all
    for (int s = 0; s < kSlots; ++s)
    {
        Model* p = pending[(size_t) s].exchange (nullptr);
        if (p != nullptr)
        {
            Model* old = active[(size_t) s];
            active[(size_t) s] = p == &clearMarker ? nullptr : p;
            if (old != nullptr)
            {
                Model* expected = nullptr;
                if (! retired[(size_t) s].compare_exchange_strong (expected, old))
                    delete old; // not running: safe
            }
        }
        if (active[(size_t) s] != nullptr)
            active[(size_t) s]->dsp->Reset (kModelRate, kMaxModelFrames);
    }
    conv.prepare ({ sr, (juce::uint32) kChunk, 1 });
    convPrepared = true;
    lastLow = lastHigh = -1.0f;
    reset();
}

void AmpPath::reset()
{
    up.reset();
    down.reset();
    acc = 0.0;
    lowCut.reset();
    highCut.reset();
    if (convPrepared)
        conv.reset();
    gIn = gOut = 1.0f;
    slotIn.fill (1.0f);
    slotOut.fill (1.0f);
}

void AmpPath::runChain (float* x, int m, const Settings& s) noexcept
{
    for (int k = 0; k < kSlots; ++k)
    {
        Model* md = active[(size_t) k];
        if (md == nullptr || ! s.slots[(size_t) k].on)
            continue;
        const float gi = dbToGain (s.slots[(size_t) k].inDb);
        const float go = dbToGain (s.slots[(size_t) k].outDb + md->normDb);
        float* a = modelA.data();
        float* b = modelB.data();
        const float gi0 = slotIn[(size_t) k], go0 = slotOut[(size_t) k];
        for (int i = 0; i < m; ++i)
            a[i] = x[i] * (gi0 + (gi - gi0) * (float) (i + 1) / (float) m);
        md->dsp->process (&a, &b, m);
        for (int i = 0; i < m; ++i)
            x[i] = sanitize (b[i] * (go0 + (go - go0) * (float) (i + 1) / (float) m));
        slotIn[(size_t) k] = gi;
        slotOut[(size_t) k] = go;
    }
}

void AmpPath::process (const float* in, float* out, int n, const Settings& s) noexcept
{
    // take over newly published models
    for (int k = 0; k < kSlots; ++k)
    {
        if (pending[(size_t) k].load (std::memory_order_acquire) == nullptr)
            continue;
        if (retired[(size_t) k].load (std::memory_order_acquire) != nullptr)
            continue; // the message thread has not collected the last one yet: try later
        Model* p = pending[(size_t) k].exchange (nullptr, std::memory_order_acq_rel);
        if (p == nullptr)
            continue;
        Model* old = active[(size_t) k];
        active[(size_t) k] = p == &clearMarker ? nullptr : p;
        if (old != nullptr)
            retired[(size_t) k].store (old, std::memory_order_release);
    }
    anyActive = false;
    for (int k = 0; k < kSlots; ++k)
        anyActive = anyActive || (active[(size_t) k] != nullptr && s.slots[(size_t) k].on);
    if (anyActive != lastAnyActive)
    {
        lastAnyActive = anyActive;
        up.reset();
        down.reset();
        acc = 0.0;
    }

    const float gi = dbToGain (s.inDb);
    for (int i = 0; i < n; ++i)
        out[i] = in[i] * (gIn + (gi - gIn) * (float) (i + 1) / (float) n);
    gIn = gi;

    if (anyActive)
    {
        if (resampling)
        {
            up.push (out, n);
            acc += n * kModelRate / sr;
            const int m = std::min (kMaxModelFrames, (int) acc);
            acc -= m;
            if (m > 0)
            {
                up.pull (work.data(), m);
                runChain (work.data(), m, s);
                down.push (work.data(), m);
            }
            down.pull (out, n);
        }
        else
            runChain (out, n, s);
    }

    if (s.irOn && irLoaded.load (std::memory_order_relaxed))
    {
        float* chans[1] = { out };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    if (std::abs (s.lowCut - lastLow) > 0.5f)
    {
        lastLow = s.lowCut;
        lowCut.c = BiquadCoefs::highPass (s.lowCut, 0.7071, sr);
    }
    if (std::abs (s.highCut - lastHigh) > 5.0f)
    {
        lastHigh = s.highCut;
        highCut.c = s.highCut >= 19900.0f ? BiquadCoefs::identity() : BiquadCoefs::lowPass (s.highCut, 0.7071, sr);
    }
    const bool useLow = s.lowCut > 20.5f;
    const float go = dbToGain (s.outDb);
    for (int i = 0; i < n; ++i)
    {
        float v = out[i];
        if (useLow)
            v = lowCut.process (v);
        v = highCut.process (v);
        out[i] = sanitize (v * (gOut + (go - gOut) * (float) (i + 1) / (float) n));
    }
    gOut = go;
}
} // namespace mellonie::dsp
