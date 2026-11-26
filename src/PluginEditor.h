#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/LookAndFeel.h"
#include "ui/Panels.h"

namespace mellonie
{
/** The complete instrument at its design size (1180 x 700); the editor scales it. */
class MainView : public juce::Component
{
public:
    explicit MainView (MellonieProcessor& p);
    ~MainView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    enum class Page { front, amp, effects, service, learn, timbre };
    void showPage (Page p);
    Page currentPage() const noexcept { return page; }
    void tick();          // ~30 Hz from the editor
    void refreshSounds(); // bank / custom sounds changed

    std::function<void (float)> onScale;

    FrontPanel front;
    ServiceHatch hatch;
    EffectsPage effects;
    AmpPage ampPage;
    PickupLearnPanel learnPanel;
    TimbreLabPanel timbrePanel;

private:
    void showPresetMenu();
    void showTrackMenu (int track);
    void showLogoMenu();
    void refreshPresetName();

    MellonieProcessor& proc;
    Page page = Page::front;
    TapeWindow tape;
    Lamp keyLamp;
    VuMeter vu;
    KeysRow keys;
    NameEntry nameEntry;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetBtn { "Init" }, saveBtn { "SAVE" };
    juce::TextButton ampBtn { "AMP" }, effectsBtn { "EFFECTS" }, serviceBtn { "SERVICE" }, learnBtn { "PICKUP LEARN" }, timbreBtn { "TIMBRE LAB" };
    juce::Image woodLeft, woodRight, keyRail;
    int lastOnsets = 0;
    float lampLevel = 0.0f;
    int lastBank = -1;
    juce::Rectangle<int> logoArea;
};

class MellonieEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MellonieEditor (MellonieProcessor& p);
    ~MellonieEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    MainView& getView() noexcept { return view; }

private:
    void timerCallback() override;
    void setScale (float s);

    MellonieProcessor& proc;
    MellonieLookAndFeel lnf;
    MainView view;
    juce::TooltipWindow tooltips { this, 600 };
    juce::ComponentBoundsConstrainer constrainer;
};
} // namespace mellonie
