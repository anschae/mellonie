#pragma once
// Controls and displays of the vintage panel.

#include <juce_audio_processors/juce_audio_processors.h>
#include "params/Params.h"
#include "ui/Theme.h"

namespace mellonie
{
/** Draws the procedural walnut cheek / rail texture (cached by the caller). */
juce::Image makeWoodImage (int w, int h, uint32_t seed, bool vertical);
void drawScrew (juce::Graphics&, juce::Point<float> c, float r, float angle = 0.6f);

// ---------------------------------------------------------------------------
/** A Bakelite knob bound to a parameter, with engraved label, tick marks and value readout. */
class Knob : public juce::Component
{
public:
    enum class Size { big, normal, small };
    Knob (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String label, Size size, bool onDark = false);
    ~Knob() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setTickLabels (juce::StringArray labels) { tickLabels = std::move (labels); repaint(); }
    void setChickenHead() { slider.getProperties().set ("chicken", true); }
    int getIndex() const noexcept { return index; }

    juce::Slider slider;

private:
    int index;
    juce::String label;
    Size size;
    bool onDark;
    juce::StringArray tickLabels;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// ---------------------------------------------------------------------------
/** Chrome bat-handle toggle switch (bool or 2-entry choice parameter). */
class ToggleSwitch : public juce::ToggleButton
{
public:
    ToggleSwitch (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String title, juce::String upText, juce::String downText,
                  bool onDark = false);
    ~ToggleSwitch() override;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void setLampLevel (float l) { if (std::abs (l - lamp) > 0.01f) { lamp = l; repaint(); } }
    void setShowLamp (bool b) { showLamp = b; }

private:
    juce::String title, upText, downText;
    bool onDark;
    bool showLamp = false;
    float lamp = 0.0f;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

// ---------------------------------------------------------------------------
/** A small combo box bound to a choice parameter (service hatch). */
class ParamCombo : public juce::Component
{
public:
    ParamCombo (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String label, bool onDark = false);
    ~ParamCombo() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::ComboBox box;

private:
    juce::String label;
    bool onDark = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

// ---------------------------------------------------------------------------
/** Amber pilot lamp. */
class Lamp : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setLevel (float l)
    {
        if (std::abs (l - level) > 0.01f) { level = l; repaint(); }
    }
    void paint (juce::Graphics&) override;
    juce::Colour colour = theme::amber;

private:
    float level = 0.0f;
};

// ---------------------------------------------------------------------------
/** Analog VU meter with needle ballistics (0 VU = -18 dBFS RMS). */
class VuMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void push (float rmsLinear); // call at ~30 Hz
    void paint (juce::Graphics&) override;

private:
    float needle = -20.0f, vel = 0.0f;
};

// ---------------------------------------------------------------------------
/** Horizontal LED level meter (input). */
class LevelMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void push (float peakLinear);
    void paint (juce::Graphics&) override;
    bool onDark = false;

private:
    float db = -60.0f, hold = -60.0f;
    int holdTicks = 0;
};

// ---------------------------------------------------------------------------
/** Backlit tape name window: the three tracks of the bank, highlight follows the station. */
class TapeWindow : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setNames (const std::array<juce::String, 3>& n) { names = n; repaint(); }
    void setStation (float s) { if (std::abs (s - station) > 0.003f) { station = s; repaint(); } }
    void setBankName (const juce::String& b) { bank = b; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int track, juce::Point<int> screenPos)> onTrackClicked;

private:
    std::array<juce::String, 3> names;
    juce::String bank;
    float station = 0.0f;
};

// ---------------------------------------------------------------------------
/** Decorative row of keys; a random key dips on every detected onset. */
class KeysRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    KeysRow();
    void trigger();
    void tick(); // ~30 Hz
    void paint (juce::Graphics&) override;
    bool animate = true;

private:
    static constexpr int kWhite = 36;
    std::array<float, kWhite * 2> down {};
    juce::Random rnd;
};

// ---------------------------------------------------------------------------
/** Green-phosphor display for spectra (log frequency, dB). */
class Scope : public juce::Component
{
public:
    struct Curve
    {
        std::vector<float> hz, db;
        juce::Colour colour;
        bool dashed = false;
        juce::String name;
    };
    void setCurves (std::vector<Curve> c) { curves = std::move (c); repaint(); }
    void setRange (float lo, float hi) { dbLo = lo; dbHi = hi; repaint(); }
    void setMessage (const juce::String& m) { message = m; repaint(); }
    void paint (juce::Graphics&) override;

private:
    float xOf (float hz) const;
    float yOf (float db) const;
    std::vector<Curve> curves;
    float dbLo = -48.0f, dbHi = 18.0f;
    juce::String message;
};

// ---------------------------------------------------------------------------
/** Inline "enter a name" bar (no modal loops). */
class NameEntry : public juce::Component
{
public:
    NameEntry();
    void show (const juce::String& prompt, const juce::String& initial, std::function<void (const juce::String&)> onOk);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Label prompt;
    juce::TextEditor editor;
    juce::TextButton ok { "OK" }, cancel { "CANCEL" };
    std::function<void (const juce::String&)> callback;
};
} // namespace mellonie
