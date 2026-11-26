#pragma once
// The pages of the instrument: front panel, service hatch, Pickup Learn and
// Timbre Lab (styled like vintage test equipment).

#include "PluginProcessor.h"
#include "capture/TimbreCapture.h"
#include "ui/Widgets.h"

namespace mellonie
{
// ---------------------------------------------------------------------------
class FrontPanel : public juce::Component
{
public:
    explicit FrontPanel (MellonieProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

    LevelMeter inputMeter;

private:
    MellonieProcessor& proc;
    Knob bank, station, ampMix, volume, speed, tone, attack, decay, ensemble, age, reverb, input;
    ToggleSwitch sustain, hold, mode;
    juce::String latencyText;
};

// ---------------------------------------------------------------------------
class ServiceHatch : public juce::Component
{
public:
    explicit ServiceHatch (MellonieProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Group
    {
        juce::String title;
        int row;
        std::vector<juce::Component*> items;
        juce::Rectangle<int> bounds;
    };
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Group> groups;
};

// ---------------------------------------------------------------------------
/** The effects rack: each effect is drawn as its own small vintage unit. */
class EffectsPage : public juce::Component
{
public:
    explicit EffectsPage (MellonieProcessor& p);
    std::unique_ptr<ParamCombo> route;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

private:
    struct Unit
    {
        juce::String title, subtitle;
        int row;
        juce::Colour plate;
        bool dark;
        int onParam; // -1 = always on (reverb: lit when mix > 0)
        std::vector<juce::Component*> items;
        juce::Rectangle<int> bounds;
        bool lit = false;
    };
    MellonieProcessor& proc;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Unit> units;
};

// ---------------------------------------------------------------------------
/** Amp path: NAM 1 -> NAM 2 -> NAM 3 -> IR, the Mello/Amp blend and the effects routing. */
class AmpPage : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit AmpPage (MellonieProcessor& p);
    ~AmpPage() override;
    void tick(); // refreshes the displays when a Full / Lite switch moves
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

    bool isInterestedInFileDrag (const juce::StringArray& files) override { return ! files.isEmpty(); }
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct SlotUi
    {
        juce::TextButton load { "LOAD..." }, clear { "CLEAR" };
        std::unique_ptr<ToggleSwitch> on, size;
        std::unique_ptr<Knob> in, out;
        juce::Rectangle<int> bounds, screen;
        juce::String title, line1, line2;
        bool error = false;
    };
    void chooseFile (int slot); // 0..2 NAM, 3 IR
    int slotAt (juce::Point<int> p) const;

    MellonieProcessor& proc;
    std::array<SlotUi, 4> slots;
    std::unique_ptr<Knob> irLow, irHigh, ampIn, ampOut, mix;
    std::unique_ptr<ParamCombo> route;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String irError;
    std::array<int, 3> lastSize { -1, -1, -1 };
};

// ---------------------------------------------------------------------------
class PickupLearnPanel : public juce::Component, private juce::Timer
{
public:
    explicit PickupLearnPanel (MellonieProcessor& p);
    ~PickupLearnPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void refresh();

private:
    void timerCallback() override;
    void updateScope();
    void rebuildProfileList();

    MellonieProcessor& proc;
    Scope scope;
    juce::TextButton startBtn { "START LEARN" }, cancelBtn { "CANCEL" }, saveBtn { "SAVE & APPLY" }, gainBtn { "USE SUGGESTED GAIN" },
        deleteBtn { "DELETE" }, adaptiveBtn { "NO PROFILE (ADAPTIVE)" };
    juce::TextEditor nameEditor;
    juce::ComboBox profiles;
    Knob comp, gain;
    LevelMeter meter;
    std::vector<PickupProfile> library;
    float progress = 0.0f;
};

// ---------------------------------------------------------------------------
class TimbreLabPanel : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit TimbreLabPanel (MellonieProcessor& p);
    ~TimbreLabPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override { return ! files.isEmpty(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

    void rebuildLibrary();

private:
    void analyse (const juce::Array<juce::File>& files);
    void applyTweaks();
    void updateScope();
    void setWorking (const SoundData& s, bool captured);

    MellonieProcessor& proc;
    Scope scope;
    juce::TextButton loadBtn { "LOAD FILES..." }, saveBtn { "SAVE SOUND" }, deleteBtn { "DELETE" };
    juce::TextButton assignBtn[3] { juce::TextButton ("TO TRACK A"), juce::TextButton ("TO TRACK B"), juce::TextButton ("TO TRACK C") };
    juce::TextEditor nameEditor;
    juce::ComboBox library;
    juce::Slider tiltS, attackS, voicesS, noiseS, vibS;
    juce::Label status;
    std::vector<SoundData> userSounds;
    SoundData working, base; // base = as analysed / loaded; working = base + tweaks
    bool haveWorking = false;
    std::vector<float> capHz, capDb;
    bool dragOver = false, busy = false;
    float busyProgress = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace mellonie
