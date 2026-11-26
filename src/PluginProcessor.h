#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "model/LearnController.h"
#include "model/PresetManager.h"

namespace mellonie
{
/** Thin wrapper: APVTS + Engine + state (pickup profile, custom bank) + presets. */
class MellonieProcessor : public juce::AudioProcessor,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::AsyncUpdater
{
public:
    MellonieProcessor();
    ~MellonieProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return ML_PLUGIN_NAME; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.getTailSeconds(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    // ---- state helpers (message thread)
    /** Full state. includeSession = pickup profile + UI settings (host session only, not presets). */
    juce::ValueTree captureState (bool includeSession = true) const;
    void restoreState (const juce::ValueTree& state, bool includeSession = true);
    void resetToDefaults();
    void setParam (int index, float realValue);
    float getParam (int index) const;
    static juce::ValueTree migrate (juce::ValueTree state, int fromVersion);

    juce::String getPresetName() const { return presetName; }
    void setPresetName (const juce::String& n) { presetName = n; }

    // ---- custom bank (sounds are embedded in the state so projects stay portable)
    const SoundData& getCustomSound (int track) const { return customSounds[(size_t) juce::jlimit (0, 2, track)]; }
    void setCustomSound (int track, const SoundData& s);

    // ---- pickup profile
    const PickupProfile& getPickupProfile() const { return pickup; }
    void setPickupProfile (const PickupProfile& p);
    void clearPickupProfile();

    // ---- amp path (NAM 1 -> 2 -> 3 -> IR); models and IR are embedded in the state
    bool loadNamModel (int slot, const juce::File& file);
    void clearNamModel (int slot);
    juce::String getNamPath (int slot) const { return namPaths[(size_t) juce::jlimit (0, 2, slot)]; }
    bool loadIR (const juce::File& file, juce::String& error);
    void clearIR();
    juce::String getIRPath() const { return irPath; }
    std::function<void()> onAmpChanged; // models / IR changed (message thread)

    /** Names of the sounds on tracks A/B/C of the current bank. */
    std::array<juce::String, 3> currentTrackNames() const;
    std::array<SoundData, 3> currentTrackSounds() const;

    // UI settings (not automatable; stored in the session state)
    float uiScale = 1.0f;
    bool showKeys = true;

    juce::AudioProcessorValueTreeState apvts;
    dsp::Engine engine;
    PresetManager presets;
    LearnController learn;

    std::function<void()> onSoundsChanged; // custom bank / profile changed (message thread)

private:
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;

    juce::String presetName { "Init" };
    int reportedLatency = 0;
    std::array<SoundData, 3> customSounds {};
    PickupProfile pickup;
    std::array<juce::String, 3> namPaths, namJson;
    std::array<int, 3> lastNamSize { -1, -1, -1 };
    juce::String irPath;
    void applyNamSizes();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MellonieProcessor)
};
} // namespace mellonie
