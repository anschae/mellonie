#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "model/SoundProfile.h"

namespace mellonie
{
MellonieProcessor::MellonieProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout()),
      presets (*this),
      learn (engine.learn)
{
    for (int i = 0; i < pid::count; ++i)
        engine.attachParameter (i, apvts.getRawParameterValue (paramId (i)));
    // Latency depends only on the Mode parameter. No polling timer in the processor
    // (on Linux hosts a permanently running timer made pluginval crash, see Synthia).
    apvts.addParameterListener (paramId (pid::mode), this);
    for (int id : { (int) pid::namSize1, (int) pid::namSize2, (int) pid::namSize3 })
        apvts.addParameterListener (paramId (id), this);

    const auto b = sounds::bankSounds (0);
    for (int t = 0; t < 3; ++t)
    {
        customSounds[(size_t) t] = sounds::factory()[(size_t) b[(size_t) t]];
        engine.setCustomSound (t, customSounds[(size_t) t]);
    }
    pickup.valid = false;
    engine.setPickupProfile (pickup);
}

MellonieProcessor::~MellonieProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener (paramId (pid::mode), this);
    for (int id : { (int) pid::namSize1, (int) pid::namSize2, (int) pid::namSize3 })
        apvts.removeParameterListener (paramId (id), this);
}

void MellonieProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    reportedLatency = dsp::Engine::latencyFor (juce::roundToInt (getParam (pid::mode)), sampleRate);
    setLatencySamples (reportedLatency);
}

bool MellonieProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo())
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void MellonieProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    for (int ch = numIn; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            if (const auto bpm = pos->getBpm())
                engine.setTempo (*bpm);
    engine.process (buffer, juce::jmax (1, numIn));
}

juce::AudioProcessorParameter* MellonieProcessor::getBypassParameter() const
{
    return apvts.getParameter (paramId (pid::bypass));
}

void MellonieProcessor::applyNamSizes()
{
    static constexpr int ids[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
    for (int k = 0; k < 3; ++k)
    {
        const int sz = juce::roundToInt (getParam (ids[k]));
        if (sz != lastNamSize[(size_t) k])
        {
            lastNamSize[(size_t) k] = sz;
            engine.amp.setSlotLite (k, sz == 1);
        }
    }
}

bool MellonieProcessor::loadNamModel (int slot, const juce::File& file)
{
    static constexpr int ids[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
    slot = juce::jlimit (0, 2, slot);
    const auto text = file.loadFileAsString();
    const bool ok = engine.amp.loadModelFromJson (slot, text, file.getFileNameWithoutExtension(), juce::roundToInt (getParam (ids[slot])) == 1);
    if (ok)
    {
        namPaths[(size_t) slot] = file.getFullPathName();
        namJson[(size_t) slot] = text;
    }
    if (onAmpChanged)
        onAmpChanged();
    return ok;
}

void MellonieProcessor::clearNamModel (int slot)
{
    slot = juce::jlimit (0, 2, slot);
    engine.amp.clearModel (slot);
    namPaths[(size_t) slot].clear();
    namJson[(size_t) slot].clear();
    if (onAmpChanged)
        onAmpChanged();
}

bool MellonieProcessor::loadIR (const juce::File& file, juce::String& error)
{
    const bool ok = engine.amp.loadIR (file, error);
    if (ok)
        irPath = file.getFullPathName();
    if (onAmpChanged)
        onAmpChanged();
    return ok;
}

void MellonieProcessor::clearIR()
{
    engine.amp.clearIR();
    irPath.clear();
    if (onAmpChanged)
        onAmpChanged();
}

void MellonieProcessor::handleAsyncUpdate()
{
    applyNamSizes();
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const int want = dsp::Engine::latencyFor (juce::roundToInt (getParam (pid::mode)), sr);
    if (want != reportedLatency)
    {
        reportedLatency = want;
        setLatencySamples (want);
    }
}

// ---------------------------------------------------------------------------
float MellonieProcessor::getParam (int index) const
{
    return apvts.getRawParameterValue (paramId (index))->load();
}

void MellonieProcessor::setParam (int index, float v)
{
    if (auto* prm = apvts.getParameter (paramId (index)))
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void MellonieProcessor::resetToDefaults()
{
    for (int i = 0; i < pid::count; ++i)
        if (auto* prm = apvts.getParameter (paramId (i)))
            prm->setValueNotifyingHost (prm->getDefaultValue());
}

void MellonieProcessor::setCustomSound (int track, const SoundData& s)
{
    track = juce::jlimit (0, 2, track);
    customSounds[(size_t) track] = s;
    engine.setCustomSound (track, s);
    if (onSoundsChanged)
        onSoundsChanged();
}

void MellonieProcessor::setPickupProfile (const PickupProfile& p)
{
    pickup = p;
    pickup.valid = true;
    engine.setPickupProfile (pickup);
    if (onSoundsChanged)
        onSoundsChanged();
}

void MellonieProcessor::clearPickupProfile()
{
    pickup = PickupProfile {};
    pickup.valid = false;
    engine.setPickupProfile (pickup);
    if (onSoundsChanged)
        onSoundsChanged();
}

std::array<SoundData, 3> MellonieProcessor::currentTrackSounds() const
{
    const int bank = juce::roundToInt (getParam (pid::bank));
    if (bank == kCustomBank)
        return customSounds;
    const auto ids = sounds::bankSounds (bank);
    const auto& f = sounds::factory();
    return { f[(size_t) ids[0]], f[(size_t) ids[1]], f[(size_t) ids[2]] };
}

std::array<juce::String, 3> MellonieProcessor::currentTrackNames() const
{
    const auto s = currentTrackSounds();
    return { juce::String::fromUTF8 (s[0].name), juce::String::fromUTF8 (s[1].name), juce::String::fromUTF8 (s[2].name) };
}

// ---------------------------------------------------------------------------
juce::ValueTree MellonieProcessor::captureState (bool includeSession) const
{
    juce::ValueTree root ("MellonieState");
    root.setProperty ("stateVersion", kStateVersion, nullptr);
    root.setProperty ("pluginVersion", ML_VERSION_STRING, nullptr);
    root.setProperty ("presetName", presetName, nullptr);
    if (includeSession)
    {
        root.setProperty ("uiScale", uiScale, nullptr);
        root.setProperty ("showKeys", showKeys, nullptr);
    }
    root.addChild (const_cast<juce::AudioProcessorValueTreeState&> (apvts).copyState(), -1, nullptr);

    // custom bank: the complete sound profiles are embedded (portable projects)
    juce::ValueTree bank ("CustomBank");
    for (int t = 0; t < 3; ++t)
    {
        juce::ValueTree slot ("Slot");
        slot.setProperty ("index", t, nullptr);
        slot.setProperty ("id", juce::String (customSounds[(size_t) t].id), nullptr);
        slot.setProperty ("json", sounds::toJson (customSounds[(size_t) t]), nullptr);
        bank.addChild (slot, -1, nullptr);
    }
    root.addChild (bank, -1, nullptr);

    // amp path: models and IR are embedded (portable projects / presets)
    {
        juce::ValueTree ampTree ("AmpPath");
        for (int k = 0; k < 3; ++k)
            if (namJson[(size_t) k].isNotEmpty())
            {
                juce::ValueTree m ("Nam");
                m.setProperty ("slot", k, nullptr);
                m.setProperty ("path", namPaths[(size_t) k], nullptr);
                m.setProperty ("name", engine.amp.info (k).name, nullptr);
                m.setProperty ("json", namJson[(size_t) k], nullptr);
                ampTree.addChild (m, -1, nullptr);
            }
        if (engine.amp.hasIR())
        {
            juce::ValueTree ir ("IR");
            ir.setProperty ("path", irPath, nullptr);
            ir.setProperty ("name", engine.amp.irName(), nullptr);
            ir.setProperty ("data", engine.amp.irData().toBase64Encoding(), nullptr);
            ampTree.addChild (ir, -1, nullptr);
        }
        root.addChild (ampTree, -1, nullptr);
    }

    if (includeSession && pickup.valid)
    {
        juce::ValueTree pk ("Pickup");
        pk.setProperty ("json", pickups::toJson (pickup), nullptr);
        root.addChild (pk, -1, nullptr);
    }
    return root;
}

juce::ValueTree MellonieProcessor::migrate (juce::ValueTree state, int fromVersion)
{
    // Migration hook: when the state layout changes, bump kStateVersion and
    // convert older trees here (fromVersion < kStateVersion).
    juce::ignoreUnused (fromVersion);
    return state;
}

void MellonieProcessor::restoreState (const juce::ValueTree& stateIn, bool includeSession)
{
    if (! stateIn.hasType ("MellonieState"))
        return;
    const int version = stateIn.getProperty ("stateVersion", 1);
    auto state = migrate (stateIn.createCopy(), version);
    auto params = state.getChildWithName ("PARAMS");
    if (params.isValid())
    {
        // Parameters missing from the stored tree (older versions) fall back to their defaults.
        resetToDefaults();
        for (int i = 0; i < params.getNumChildren(); ++i)
        {
            auto c = params.getChild (i);
            const auto id = c.getProperty ("id").toString();
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) c.getProperty ("value")));
        }
    }
    auto bank = state.getChildWithName ("CustomBank");
    if (bank.isValid())
    {
        for (int i = 0; i < bank.getNumChildren(); ++i)
        {
            auto slot = bank.getChild (i);
            const int t = (int) slot.getProperty ("index", -1);
            if (t < 0 || t > 2)
                continue;
            SoundData s;
            if (sounds::fromJson (slot.getProperty ("json").toString(), s))
            {
                customSounds[(size_t) t] = s;
                engine.setCustomSound (t, s);
            }
            else
            {
                const int fi = sounds::factoryIndexOf (slot.getProperty ("id").toString());
                if (fi >= 0)
                {
                    customSounds[(size_t) t] = sounds::factory()[(size_t) fi];
                    engine.setCustomSound (t, customSounds[(size_t) t]);
                }
            }
        }
    }
    {
        // amp path: prefer the file on disk (may have been updated), else the embedded copy
        static constexpr int sizeIds[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
        auto ampTree = state.getChildWithName ("AmpPath");
        std::array<bool, 3> loaded {};
        for (int i = 0; ampTree.isValid() && i < ampTree.getNumChildren(); ++i)
        {
            auto c = ampTree.getChild (i);
            if (c.hasType ("Nam"))
            {
                const int k = (int) c.getProperty ("slot", -1);
                if (k < 0 || k > 2)
                    continue;
                const juce::File f (c.getProperty ("path").toString());
                const bool lite = juce::roundToInt (getParam (sizeIds[k])) == 1;
                bool ok = false;
                if (f.existsAsFile())
                    ok = loadNamModel (k, f);
                if (! ok)
                {
                    const auto json = c.getProperty ("json").toString();
                    ok = engine.amp.loadModelFromJson (k, json, c.getProperty ("name").toString(), lite);
                    if (ok)
                    {
                        namPaths[(size_t) k] = c.getProperty ("path").toString();
                        namJson[(size_t) k] = json;
                    }
                }
                loaded[(size_t) k] = ok;
            }
        }
        for (int k = 0; k < 3; ++k)
            if (! loaded[(size_t) k] && namJson[(size_t) k].isNotEmpty())
                clearNamModel (k);
        auto ir = ampTree.isValid() ? ampTree.getChildWithName ("IR") : juce::ValueTree();
        if (ir.isValid())
        {
            juce::MemoryBlock mb;
            juce::String err;
            if (mb.fromBase64Encoding (ir.getProperty ("data").toString()) && engine.amp.loadIRFromData (mb, ir.getProperty ("name").toString(), err))
                irPath = ir.getProperty ("path").toString();
        }
        else if (engine.amp.hasIR())
            clearIR();
        lastNamSize.fill (-1);
        applyNamSizes();
        if (onAmpChanged)
            onAmpChanged();
    }
    if (includeSession)
    {
        auto pk = state.getChildWithName ("Pickup");
        PickupProfile p;
        if (pk.isValid() && pickups::fromJson (pk.getProperty ("json").toString(), p))
            setPickupProfile (p);
        else
            clearPickupProfile();
        uiScale = juce::jlimit (0.75f, 2.0f, (float) state.getProperty ("uiScale", uiScale));
        showKeys = (bool) state.getProperty ("showKeys", showKeys);
    }
    presetName = state.getProperty ("presetName", "Init").toString();
    if (onSoundsChanged)
        onSoundsChanged();
}

void MellonieProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = captureState (true).createXml())
        copyXmlToBinary (*xml, dest);
}

void MellonieProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        restoreState (juce::ValueTree::fromXml (*xml), true);
}

juce::AudioProcessorEditor* MellonieProcessor::createEditor()
{
    return new MellonieEditor (*this);
}
} // namespace mellonie
