#include "ui/Panels.h"
#include "model/SoundProfile.h"
#include "dsp/EnvelopeShape.h"
#include "dsp/PickupComp.h"

namespace mellonie
{
namespace
{
void styleDark (juce::TextButton& b) { b.getProperties().set ("dark", true); }

void drawPanelPlate (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setGradientFill (juce::ColourGradient (c.brighter (0.05f), r.getX(), r.getY(), c.darker (0.06f), r.getX(), r.getBottom(), false));
    g.fillRect (r);
    // faint horizontal brushing
    juce::Random rnd (99);
    for (int y = (int) r.getY(); y < (int) r.getBottom(); y += 2)
    {
        g.setColour (juce::Colours::black.withAlpha (0.012f + 0.012f * rnd.nextFloat()));
        g.drawHorizontalLine (y, r.getX(), r.getRight());
    }
}

void engrave (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r, juce::Colour ink, float size = 15.0f,
              juce::Justification j = juce::Justification::centred)
{
    g.setFont (theme::labelFont (size));
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawText (text, r.translated (0, 1), j);
    g.setColour (ink);
    g.drawText (text, r, j);
}

std::vector<float> gridHz (int n = 120)
{
    std::vector<float> v;
    for (int i = 0; i < n; ++i)
        v.push_back (30.0f * std::pow (16000.0f / 30.0f, (float) i / (float) (n - 1)));
    return v;
}

/** Output envelope of a sound (cascade response + reference tilt), for the displays. */
std::vector<float> soundEnvelopeDb (const SoundData& s, const std::vector<float>& hz)
{
    dsp::EnvelopeShape sh;
    sh.prepare (48000.0);
    sh.build (s, 0.0f, 0.0f);
    std::vector<float> db;
    float mx = -1.0e9f;
    for (float f : hz)
    {
        db.push_back (sh.responseDb (f) + dsp::PickupComp::refDb (f));
        mx = std::max (mx, db.back());
    }
    for (auto& d : db)
        d -= mx;
    return db;
}

void setupTweak (juce::Slider& s, double lo, double hi, double def, double step, const juce::String& suffix, const juce::String& tip)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    s.setColour (juce::Slider::textBoxTextColourId, theme::phosphor);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setRange (lo, hi, step);
    s.setValue (def, juce::dontSendNotification);
    s.setDoubleClickReturnValue (true, def);
    s.setTextValueSuffix (suffix);
    s.setTooltip (tip);
}
} // namespace

// ===========================================================================
FrontPanel::FrontPanel (MellonieProcessor& p)
    : proc (p),
      bank (p.apvts, pid::bank, "BANK", Knob::Size::big),
      station (p.apvts, pid::station, "STATION", Knob::Size::big),
      ampMix (p.apvts, pid::ampMix, "MELLO / AMP", Knob::Size::normal),
      volume (p.apvts, pid::volume, "VOLUME", Knob::Size::normal),
      speed (p.apvts, pid::speed, "SPEED / PITCH", Knob::Size::normal),
      tone (p.apvts, pid::tone, "TONE", Knob::Size::normal),
      attack (p.apvts, pid::attack, "ATTACK", Knob::Size::normal),
      decay (p.apvts, pid::decay, "DECAY", Knob::Size::normal),
      ensemble (p.apvts, pid::ensAmt, "ENSEMBLE", Knob::Size::normal),
      age (p.apvts, pid::age, "AGE / WEAR", Knob::Size::normal),
      reverb (p.apvts, pid::rvMix, "REVERB", Knob::Size::normal),
      input (p.apvts, pid::inGain, "INPUT", Knob::Size::normal),
      sustain (p.apvts, pid::sustMode, "SUSTAIN", "SUSTAIN", "NATURAL"),
      hold (p.apvts, pid::hold, "HOLD", "ON", "OFF"),
      mode (p.apvts, pid::mode, "MODE", "HIGH QUALITY", "LOW LATENCY")
{
    bank.setChickenHead();
    bank.setTickLabels ({ "1", "2", "3", "4", "5", "6", "7", "C" });
    station.setTickLabels ({ "A", "", "B", "", "C" });
    hold.setShowLamp (true);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &bank, &station, &ampMix, &volume, &speed, &tone, &attack, &decay, &ensemble, &age,
                                                                       &reverb, &input, &sustain, &hold, &mode, &inputMeter })
        addAndMakeVisible (c);
    inputMeter.setTooltip ("Input level (after the input gain). Aim for peaks around -12 dB.");
}

void FrontPanel::resized()
{
    const int w = getWidth();
    // row 1: 7 slots
    const int s1 = w / 7;
    juce::Component* row1[] = { &bank, &station, &ampMix, &volume, &speed, &tone, &attack };
    for (int i = 0; i < 7; ++i)
    {
        const bool big = i < 2;
        const int kw = big ? 150 : 124, kh = big ? 200 : 150;
        row1[i]->setBounds (s1 * i + (s1 - kw) / 2, big ? 10 : 40, kw, kh);
    }
    // row 2: 8 slots
    const int s2 = w / 8, y2 = 240;
    juce::Component* row2[] = { &sustain, &decay, &hold, &ensemble, &age, &reverb, &mode, &input };
    for (int i = 0; i < 8; ++i)
    {
        const bool sw = row2[i] == &sustain || row2[i] == &hold || row2[i] == &mode;
        const int kw = sw ? 112 : 124, kh = sw ? 132 : 150;
        row2[i]->setBounds (s2 * i + (s2 - kw) / 2, sw ? y2 + 14 : y2 + 4, kw, kh);
    }
    inputMeter.setBounds (input.getX() + 14, input.getBottom() + 4, input.getWidth() - 28, 9);
}

void FrontPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanelPlate (g, r, theme::cream);
    // top accent stripes
    g.setColour (theme::stripe);
    g.fillRect (r.withHeight (4.0f));
    g.setColour (theme::ink.withAlpha (0.6f));
    g.fillRect (r.withHeight (1.0f).translated (0.0f, 6.0f));
    // row divider
    const float yDiv = 228.0f;
    g.setColour (theme::inkSoft.withAlpha (0.45f));
    g.drawHorizontalLine ((int) yDiv, 24.0f, r.getWidth() - 24.0f);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawHorizontalLine ((int) yDiv + 1, 24.0f, r.getWidth() - 24.0f);
    // group captions (engraved)
    const int s1 = getWidth() / 7;
    engrave (g, "TAPE  SELECTION", { 0, 212, s1 * 2, 14 }, theme::inkSoft, 13.0f);
    engrave (g, "BLEND", { s1 * 2, 212, s1, 14 }, theme::inkSoft, 13.0f);
    engrave (g, "MACHINE", { s1 * 3, 212, s1 * 4, 14 }, theme::inkSoft, 13.0f);
    // latency readout under the mode switch
    engrave (g, latencyText, { mode.getX() - 20, mode.getBottom() + 2, mode.getWidth() + 40, 16 }, theme::stripe, 15.0f);
    // screws
    for (auto pt : { juce::Point<float> (12, 14), juce::Point<float> (r.getWidth() - 12, 14), juce::Point<float> (12, r.getHeight() - 12),
                     juce::Point<float> (r.getWidth() - 12, r.getHeight() - 12) })
        drawScrew (g, pt, 5.0f);
}

void FrontPanel::tick()
{
    const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
    const int lat = proc.getLatencySamples();
    const auto t = lat == 0 ? juce::String ("LATENCY 0 MS") : "LATENCY " + juce::String (lat * 1000.0 / sr, 1) + " MS";
    if (t != latencyText)
    {
        latencyText = t;
        repaint();
    }
    hold.setLampLevel (proc.getParam (pid::hold) >= 0.5f ? 1.0f : 0.0f);
}

// ===========================================================================
ServiceHatch::ServiceHatch (MellonieProcessor& p)
{
    enum K { knob, sw, combo };
    struct Item { int index; K kind; const char* label; };
    struct Def { const char* title; int row; std::vector<Item> items; };
    const std::vector<Def> defs = {
        { "INPUT & DETECTION", 0, { { pid::inputCh, combo, "CHANNELS" }, { pid::hpf, knob, "HPF" }, { pid::gate, knob, "GATE/DENOISE" },
                                    { pid::humFilter, combo, "HUM FILTER" }, { pid::onsetSens, knob, "ONSET SENS" }, { pid::swellDetect, sw, "SWELLS" },
                                    { pid::muteRelease, sw, "MUTE REL." }, { pid::muteSens, knob, "MUTE SENS" } } },
        { "PICKUP", 0, { { pid::compAmt, knob, "COMPENS." } } },
        { "SUSTAIN", 0, { { pid::release, knob, "RELEASE" }, { pid::legato, knob, "LEGATO" }, { pid::sustLevel, knob, "SUST. LEVEL" } } },
        { "OCTAVE LAYERS", 0, { { pid::octDown, knob, "-1 OCT" }, { pid::octUp, knob, "+1 OCT" }, { pid::octFifth, knob, "+5TH" } } },
        { "TONE SHAPING", 1, { { pid::attackDepth, knob, "DE-PLUCK" }, { pid::transient, knob, "TRANSIENT" }, { pid::sharpen, knob, "PARTIALS" },
                               { pid::dynBright, knob, "DYN. BRIGHT" }, { pid::tilt, knob, "TILT" }, { pid::formant, knob, "FORMANT" },
                               { pid::noiseAmt, knob, "BREATH" }, { pid::chiffAmt, knob, "CHIFF" } } },
        { "ENSEMBLE", 1, { { pid::ensVoices, knob, "VOICES" }, { pid::ensDetune, knob, "DETUNE" }, { pid::vibDepth, knob, "VIB DEPTH" },
                           { pid::vibRate, knob, "VIB RATE" }, { pid::vibDelay, knob, "VIB DELAY" }, { pid::ensRandom, knob, "RANDOM" },
                           { pid::ensSpread, knob, "SPREAD" } } },
        { "TAPE MACHINE", 2, { { pid::wowDepth, knob, "WOW" }, { pid::wowRate, knob, "WOW RATE" }, { pid::flutter, knob, "FLUTTER" },
                               { pid::flutterRate, knob, "FLUT. RATE" }, { pid::scrape, knob, "SCRAPE" }, { pid::drift, knob, "DRIFT" },
                               { pid::tapeBands, knob, "POLYPHONY" }, { pid::bandOffset, knob, "OFFSETS" }, { pid::saturation, knob, "SATURATE" },
                               { pid::headBump, knob, "HEAD BUMP" }, { pid::tapeComp, knob, "COMPRESS" } } },
        { "TAPE NOISES", 2, { { pid::hiss, knob, "HISS" }, { pid::humLevel, knob, "HUM" }, { pid::humFreq, combo, "MAINS" }, { pid::motor, knob, "MOTOR" },
                              { pid::clunk, knob, "KEY CLUNK" }, { pid::padSoft, knob, "PRESS. PAD" } } },
        { "OUTPUT & REVERB", 3, { { pid::rvType, combo, "TYPE" }, { pid::rvSize, knob, "SIZE" }, { pid::rvDecay, knob, "DECAY" },
                                  { pid::rvDamp, knob, "DAMPING" }, { pid::width, knob, "WIDTH" }, { pid::mix, knob, "DRY/WET" } } },
    };
    for (const auto& d : defs)
    {
        Group gr { d.title, d.row, {}, {} };
        for (const auto& it : d.items)
        {
            std::unique_ptr<juce::Component> c;
            if (it.kind == knob)
                c = std::make_unique<Knob> (p.apvts, it.index, it.label, Knob::Size::small);
            else if (it.kind == sw)
                c = std::make_unique<ToggleSwitch> (p.apvts, it.index, it.label, "ON", "OFF");
            else
                c = std::make_unique<ParamCombo> (p.apvts, it.index, it.label);
            addAndMakeVisible (*c);
            gr.items.push_back (c.get());
            owned.push_back (std::move (c));
        }
        groups.push_back (gr);
    }
}

void ServiceHatch::resized()
{
    const int slot = 58, gap = 18, rowH = 104, top = 34;
    std::array<int, 4> x {};
    x.fill (16);
    for (auto& gr : groups)
    {
        const int y = top + gr.row * rowH;
        int cx = x[(size_t) gr.row];
        const int startX = cx;
        for (auto* c : gr.items)
        {
            const bool isSwitch = dynamic_cast<ToggleSwitch*> (c) != nullptr;
            const bool isCombo = dynamic_cast<ParamCombo*> (c) != nullptr;
            const int w = isCombo ? 84 : slot;
            if (isSwitch)
                c->setBounds (cx, y + 14, w, 84);
            else if (isCombo)
                c->setBounds (cx, y + 30, w, 48);
            else
                c->setBounds (cx, y + 14, w, 84);
            cx += w;
        }
        gr.bounds = { startX - 6, y - 2, cx - startX + 12, rowH - 6 };
        x[(size_t) gr.row] = cx + gap;
    }
}

void ServiceHatch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanelPlate (g, r, theme::creamDark);
    // the lid
    g.setColour (theme::ink.withAlpha (0.75f));
    g.fillRect (r.withHeight (26.0f));
    g.setFont (theme::labelFont (19.0f));
    g.setColour (theme::headerText);
    g.drawText ("SERVICE HATCH  -  ALL ADJUSTMENTS", r.withHeight (26.0f).toNearestInt(), juce::Justification::centred);
    for (auto& gr : groups)
    {
        auto b = gr.bounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.06f));
        g.fillRoundedRectangle (b, 4.0f);
        g.setColour (theme::inkSoft.withAlpha (0.5f));
        g.drawRoundedRectangle (b, 4.0f, 1.0f);
        engrave (g, gr.title, gr.bounds.withHeight (16).translated (0, 1), theme::stripe, 14.0f);
    }
    for (auto pt : { juce::Point<float> (10, 40), juce::Point<float> (r.getWidth() - 10, 40), juce::Point<float> (10, r.getHeight() - 10),
                     juce::Point<float> (r.getWidth() - 10, r.getHeight() - 10) })
        drawScrew (g, pt, 4.5f, 1.2f);
}

// ===========================================================================
EffectsPage::EffectsPage (MellonieProcessor& p) : proc (p)
{
    enum K { knob, sw, combo };
    struct Item { int index; K kind; const char* label; const char* up = "ON"; const char* down = "OFF"; };
    struct Def { const char* title; const char* sub; int row; juce::Colour plate; bool dark; int onParam; std::vector<Item> items; };
    const std::vector<Def> defs = {
        { "TUBE DRIVE", "TRIODE STAGE", 0, juce::Colour (0xff3d4236), true, pid::tubeOn,
          { { pid::tubeOn, sw, "POWER" }, { pid::tubeDrive, knob, "DRIVE" }, { pid::tubeWarmth, knob, "WARMTH" }, { pid::tubeOut, knob, "OUTPUT" } } },
        { "CONSOLE EQ", "PROGRAM EQUALISER", 0, juce::Colour (0xff4f5b66), true, pid::eqOn,
          { { pid::eqOn, sw, "POWER" }, { pid::eqLowFreq, combo, "LOW FREQ" }, { pid::eqLowBoost, knob, "BOOST" }, { pid::eqLowAtten, knob, "ATTEN" },
            { pid::eqHigh, knob, "HIGH" }, { pid::eqAir, knob, "AIR" } } },
        { "OPTO COMP", "LEVELLING AMPLIFIER", 0, juce::Colour (0xffb9bcb8), false, pid::compOn,
          { { pid::compOn, sw, "POWER" }, { pid::compPeak, knob, "PEAK RED." }, { pid::compGain, knob, "GAIN" } } },
        { "PHASER", "PHASE SHIFTER", 1, juce::Colour (0xffc0642a), true, pid::phOn,
          { { pid::phOn, sw, "POWER" }, { pid::phRate, knob, "RATE" }, { pid::phDepth, knob, "DEPTH" }, { pid::phFeedback, knob, "COLOR" },
            { pid::phStages, combo, "STAGES" }, { pid::phSpread, knob, "STEREO" } } },
        { "TREMOLO", "OPTICAL", 1, juce::Colour (0xff2f6f6a), true, pid::trOn,
          { { pid::trOn, sw, "POWER" }, { pid::trSync, combo, "SYNC" }, { pid::trRate, knob, "SPEED" }, { pid::trDepth, knob, "INTENSITY" } } },
        { "ROTARY", "SPEAKER CABINET", 1, theme::woodMid, true, pid::rotOn,
          { { pid::rotOn, sw, "POWER" }, { pid::rotSpeed, sw, "SPEED", "FAST", "SLOW" }, { pid::rotDrive, knob, "DRIVE" },
            { pid::rotSpread, knob, "MIC SPREAD" }, { pid::rotMix, knob, "MIX" } } },
        { "TAPE ECHO", "THREE-HEAD ECHO", 2, juce::Colour (0xff27382c), true, pid::echoOn,
          { { pid::echoOn, sw, "POWER" }, { pid::echoHeads, combo, "HEADS" }, { pid::echoTime, knob, "TIME" }, { pid::echoSync, combo, "SYNC" },
            { pid::echoRepeat, knob, "REPEAT" }, { pid::echoMix, knob, "INTENSITY" }, { pid::echoTone, knob, "TONE" }, { pid::echoWow, knob, "WOBBLE" },
            { pid::echoPing, sw, "PING-PONG" } } },
        { "REVERB", "ROOM / PLATE / SPRING", 2, juce::Colour (0xff1f1d1b), true, -1,
          { { pid::rvType, combo, "TYPE" }, { pid::rvMix, knob, "MIX" }, { pid::rvSize, knob, "SIZE" }, { pid::rvDecay, knob, "DECAY" },
            { pid::rvDamp, knob, "DAMPING" } } },
    };
    for (const auto& d : defs)
    {
        Unit u { d.title, d.sub, d.row, d.plate, d.dark, d.onParam, {}, {}, false };
        for (const auto& it : d.items)
        {
            std::unique_ptr<juce::Component> c;
            if (it.kind == knob)
                c = std::make_unique<Knob> (p.apvts, it.index, it.label, Knob::Size::small, d.dark);
            else if (it.kind == sw)
                c = std::make_unique<ToggleSwitch> (p.apvts, it.index, it.label, it.up, it.down, d.dark);
            else
                c = std::make_unique<ParamCombo> (p.apvts, it.index, it.label, d.dark);
            addAndMakeVisible (*c);
            u.items.push_back (c.get());
            owned.push_back (std::move (c));
        }
        units.push_back (u);
    }
    route = std::make_unique<ParamCombo> (p.apvts, pid::fxRoute, "", true);
    addAndMakeVisible (*route);
}

void EffectsPage::resized()
{
    if (route != nullptr)
        route->setBounds (getWidth() - 160, -20, 150, 46); // combo sits in the title bar
    const int slot = 58, gap = 14, rowH = 138, top = 32;
    std::array<int, 3> rowW {};
    // first pass: widths (to centre each row)
    std::vector<int> widths;
    for (auto& u : units)
    {
        int w = 16;
        for (auto* c : u.items)
            w += dynamic_cast<ParamCombo*> (c) != nullptr ? 84 : slot;
        widths.push_back (w);
        rowW[(size_t) u.row] += w + gap;
    }
    std::array<int, 3> x {};
    for (int r = 0; r < 3; ++r)
        x[(size_t) r] = (getWidth() - (rowW[(size_t) r] - gap)) / 2;
    for (size_t i = 0; i < units.size(); ++i)
    {
        auto& u = units[i];
        const int y = top + u.row * rowH;
        u.bounds = { x[(size_t) u.row], y, widths[i], rowH - 8 };
        int cx = u.bounds.getX() + 8;
        for (auto* c : u.items)
        {
            const bool isCombo = dynamic_cast<ParamCombo*> (c) != nullptr;
            const int w = isCombo ? 84 : slot;
            if (isCombo)
                c->setBounds (cx, y + 52, w, 48);
            else
                c->setBounds (cx, y + 36, w, 88);
            cx += w;
        }
        x[(size_t) u.row] += widths[i] + gap;
    }
}

void EffectsPage::tick()
{
    bool changed = false;
    for (auto& u : units)
    {
        const bool lit = u.onParam >= 0 ? proc.getParam (u.onParam) >= 0.5f : proc.getParam (pid::rvMix) > 0.001f;
        if (lit != u.lit)
        {
            u.lit = lit;
            changed = true;
        }
    }
    if (changed)
        repaint();
}

void EffectsPage::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    // rack: dark backboard with rails
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1816), 0, 0, juce::Colour (0xff0e0d0c), 0, r.getHeight(), false));
    g.fillRect (r);
    g.setColour (theme::ink.withAlpha (0.75f));
    g.fillRect (r.withHeight (26.0f));
    g.setFont (theme::labelFont (19.0f));
    g.setColour (theme::headerText);
    g.drawText ("EFFECTS  -  TUBE > EQ > COMP > PHASER > TREMOLO > ROTARY > ECHO > REVERB", r.withHeight (26.0f).toNearestInt(),
                juce::Justification::centred);
    g.setFont (theme::labelFont (15.0f));
    g.drawText ("WORKS ON:", juce::Rectangle<int> (getWidth() - 240, 0, 76, 26), juce::Justification::centredRight);
    for (auto& u : units)
    {
        auto b = u.bounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (b.translated (2.0f, 3.0f), 6.0f);
        g.setGradientFill (juce::ColourGradient (u.plate.brighter (0.12f), b.getX(), b.getY(), u.plate.darker (0.25f), b.getX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f);
        if (u.plate == theme::woodMid)
        {
            // rotary: walnut cabinet with a louvre grille
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            for (float yy = b.getY() + 30.0f; yy < b.getBottom() - 6.0f; yy += 7.0f)
                g.drawHorizontalLine ((int) yy, b.getX() + 6.0f, b.getRight() - 6.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (b, 6.0f, 1.2f);
        // name plate
        auto plate = b.reduced (8.0f, 0.0f).withHeight (28.0f).translated (0.0f, 5.0f);
        const auto text = u.dark ? theme::headerText : theme::ink;
        g.setColour (text);
        g.setFont (theme::labelFont (20.0f));
        g.drawText (u.title, plate.withTrimmedLeft (22.0f), juce::Justification::centredLeft);
        g.setFont (theme::labelFont (12.0f));
        g.setColour (text.withAlpha (0.6f));
        g.drawText (u.subtitle, plate.withTrimmedRight (6.0f), juce::Justification::centredRight);
        // pilot lamp
        const juce::Point<float> lc (plate.getX() + 9.0f, plate.getCentreY());
        const auto lampCol = u.plate == juce::Colour (0xff3d4236) ? juce::Colour (0xffff7a2a) : theme::amber;
        g.setColour (u.lit ? lampCol : theme::amberDim.darker (0.3f));
        g.fillEllipse (lc.x - 5.0f, lc.y - 5.0f, 10.0f, 10.0f);
        if (u.lit)
        {
            g.setGradientFill (juce::ColourGradient (lampCol.withAlpha (0.5f), lc.x, lc.y, juce::Colours::transparentBlack, lc.x + 16.0f, lc.y, true));
            g.fillEllipse (lc.x - 16.0f, lc.y - 16.0f, 32.0f, 32.0f);
        }
        drawScrew (g, { b.getX() + 6.0f, b.getBottom() - 6.0f }, 3.0f);
        drawScrew (g, { b.getRight() - 6.0f, b.getBottom() - 6.0f }, 3.0f, 1.3f);
    }
}

// ===========================================================================
AmpPage::AmpPage (MellonieProcessor& p) : proc (p)
{
    static constexpr int onIds[3] = { pid::namOn1, pid::namOn2, pid::namOn3 };
    static constexpr int inIds[3] = { pid::namIn1, pid::namIn2, pid::namIn3 };
    static constexpr int outIds[3] = { pid::namOut1, pid::namOut2, pid::namOut3 };
    static constexpr int sizeIds[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
    for (int k = 0; k < 4; ++k)
    {
        auto& s = slots[(size_t) k];
        s.title = k < 3 ? "NAM " + juce::String (k + 1) : juce::String ("CABINET IR");
        for (auto* b : { &s.load, &s.clear })
        {
            b->getProperties().set ("dark", true);
            addAndMakeVisible (*b);
        }
        s.load.setTooltip (k < 3 ? "Load a NAM capture (.nam). A2 files contain A2-Full and A2-Lite. Or drag & drop it onto the slot."
                                 : "Load a cabinet impulse response (WAV / AIFF / FLAC). Or drag & drop it onto the slot.");
        s.clear.setTooltip ("Empty the slot: the signal passes through.");
        s.load.onClick = [this, k] { chooseFile (k); };
        s.clear.onClick = [this, k]
        {
            if (k < 3) proc.clearNamModel (k);
            else proc.clearIR();
            refresh();
        };
        if (k < 3)
        {
            s.on = std::make_unique<ToggleSwitch> (p.apvts, onIds[k], "POWER", "ON", "OFF", true);
            s.size = std::make_unique<ToggleSwitch> (p.apvts, sizeIds[k], "VERSION", "LITE", "FULL", true);
            s.in = std::make_unique<Knob> (p.apvts, inIds[k], "INPUT", Knob::Size::small, true);
            s.out = std::make_unique<Knob> (p.apvts, outIds[k], "OUTPUT", Knob::Size::small, true);
            addAndMakeVisible (*s.size);
            addAndMakeVisible (*s.in);
            addAndMakeVisible (*s.out);
        }
        else
            s.on = std::make_unique<ToggleSwitch> (p.apvts, pid::irOn, "POWER", "ON", "OFF", true);
        addAndMakeVisible (*s.on);
    }
    irLow = std::make_unique<Knob> (p.apvts, pid::irLowCut, "LOW CUT", Knob::Size::small, true);
    irHigh = std::make_unique<Knob> (p.apvts, pid::irHighCut, "HIGH CUT", Knob::Size::small, true);
    ampIn = std::make_unique<Knob> (p.apvts, pid::ampIn, "AMP IN", Knob::Size::small, true);
    ampOut = std::make_unique<Knob> (p.apvts, pid::ampOut, "AMP OUT", Knob::Size::small, true);
    mix = std::make_unique<Knob> (p.apvts, pid::ampMix, "MELLO / AMP", Knob::Size::normal, true);
    route = std::make_unique<ParamCombo> (p.apvts, pid::fxRoute, "EFFECTS WORK ON", true);
    for (juce::Component* c : std::initializer_list<juce::Component*> { irLow.get(), irHigh.get(), ampIn.get(), ampOut.get(), mix.get(), route.get() })
        addAndMakeVisible (c);
    juce::Component::SafePointer<AmpPage> safe (this);
    proc.onAmpChanged = [safe]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->refresh();
        });
    };
    refresh();
}

AmpPage::~AmpPage() { proc.onAmpChanged = nullptr; }

void AmpPage::tick()
{
    static constexpr int sizeIds[3] = { pid::namSize1, pid::namSize2, pid::namSize3 };
    bool changed = false;
    for (int k = 0; k < 3; ++k)
    {
        const int v = juce::roundToInt (proc.getParam (sizeIds[k]));
        changed = changed || v != lastSize[(size_t) k];
        lastSize[(size_t) k] = v;
    }
    if (changed)
        refresh();
}

void AmpPage::refresh()
{
    for (int k = 0; k < 3; ++k)
    {
        auto& s = slots[(size_t) k];
        const auto& inf = proc.engine.amp.info (k);
        s.error = inf.error.isNotEmpty();
        s.title = "NAM " + juce::String (k + 1);
        if (inf.loaded)
        {
            const bool lite = juce::roundToInt (proc.getParam (k == 0 ? pid::namSize1 : (k == 1 ? pid::namSize2 : pid::namSize3))) == 1;
            const juce::String type = (inf.slimmable && lite && inf.typeLite.isNotEmpty()) ? inf.typeLite : inf.typeFull;
            s.line1 = type + (inf.slimmable ? "  (file: Full + Lite)" : "");
            s.line2 = inf.name.toUpperCase() + "  |  " + juce::String (inf.sampleRate / 1000.0, 1) + " KHZ";
            if (std::abs (inf.sampleRate - 48000.0) > 1.0)
                s.line2 << "  |  TRAINED AT " << juce::String (inf.sampleRate / 1000.0, 1) << " KHZ, PLAYED AT 48";
        }
        else
        {
            s.line1 = s.error ? inf.error : juce::String ("- EMPTY: SIGNAL PASSES THROUGH -");
            s.line2 = s.error ? juce::String() : juce::String ("DROP A .NAM FILE HERE");
        }
        s.clear.setEnabled (inf.loaded);
        // Full / Lite only does something for combined A2 files (one file with both networks)
        s.size->setVisible (inf.loaded && inf.slimmable);
    }
    auto& ir = slots[3];
    if (proc.engine.amp.hasIR())
    {
        ir.line1 = proc.engine.amp.irName();
        ir.line2 = "MONO, NORMALISED, ZERO LATENCY";
        ir.error = false;
    }
    else
    {
        ir.line1 = irError.isNotEmpty() ? irError : juce::String ("- EMPTY: SIGNAL PASSES THROUGH -");
        ir.line2 = irError.isNotEmpty() ? juce::String() : juce::String ("DROP A WAV / AIFF / FLAC HERE");
        ir.error = irError.isNotEmpty();
    }
    ir.clear.setEnabled (proc.engine.amp.hasIR());
    repaint();
}

void AmpPage::chooseFile (int k)
{
    chooser = std::make_unique<juce::FileChooser> (k < 3 ? "Load NAM capture" : "Load cabinet IR",
                                                   juce::File (k < 3 ? proc.getNamPath (k) : proc.getIRPath()).getParentDirectory(),
                                                   k < 3 ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac");
    juce::Component::SafePointer<AmpPage> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, k] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResults().isEmpty())
            return;
        const auto f = fc.getResult();
        if (k < 3)
            safe->proc.loadNamModel (k, f);
        else
        {
            safe->irError.clear();
            if (! safe->proc.loadIR (f, safe->irError))
                safe->irError = safe->irError.toUpperCase();
        }
        safe->refresh();
    });
}

int AmpPage::slotAt (juce::Point<int> p) const
{
    for (int k = 0; k < 4; ++k)
        if (slots[(size_t) k].bounds.contains (p))
            return k;
    return -1;
}

void AmpPage::filesDropped (const juce::StringArray& files, int x, int y)
{
    const juce::File f (files[0]);
    int k = slotAt ({ x, y });
    const bool isNam = f.hasFileExtension ("nam");
    if (k < 0 || (k == 3 && isNam))
        k = isNam ? 0 : 3;
    if (k < 3 && ! isNam)
        k = 3;
    if (k < 3)
        proc.loadNamModel (k, f);
    else
    {
        irError.clear();
        if (! proc.loadIR (f, irError))
            irError = irError.toUpperCase();
    }
    refresh();
}

void AmpPage::resized()
{
    // four units in a row: NAM 1 -> NAM 2 -> NAM 3 -> IR, then the master row
    const int top = 34, unitH = 268, gap = 22;
    const int unitW = (getWidth() - 32 - 3 * gap) / 4;
    for (int k = 0; k < 4; ++k)
    {
        auto& s = slots[(size_t) k];
        s.bounds = { 16 + k * (unitW + gap), top, unitW, unitH };
        auto r = s.bounds.reduced (10);
        r.removeFromTop (30);
        s.screen = r.removeFromTop (64);
        r.removeFromTop (8);
        auto btn = r.removeFromTop (26);
        s.load.setBounds (btn.removeFromLeft (btn.getWidth() / 2).reduced (2, 0));
        s.clear.setBounds (btn.reduced (2, 0));
        r.removeFromTop (8);
        auto ctl = r;
        const int cw = ctl.getWidth() / 4;
        s.on->setBounds (ctl.removeFromLeft (cw).withHeight (96));
        if (k < 3)
        {
            s.size->setBounds (ctl.removeFromLeft (cw).withHeight (96));
            s.in->setBounds (ctl.removeFromLeft (cw).withHeight (96));
            s.out->setBounds (ctl.removeFromLeft (cw).withHeight (96));
        }
        else
        {
            irLow->setBounds (ctl.removeFromLeft (cw).withHeight (96));
            irHigh->setBounds (ctl.removeFromLeft (cw).withHeight (96));
        }
    }
    const int y = top + unitH + 12;
    auto row = juce::Rectangle<int> (16, y, getWidth() - 32, getHeight() - y - 8);
    mix->setBounds (row.getCentreX() - 70, row.getY(), 140, row.getHeight());
    ampIn->setBounds (row.getX() + 40, row.getY() + 18, 70, 100);
    ampOut->setBounds (row.getX() + 120, row.getY() + 18, 70, 100);
    route->setBounds (row.getRight() - 230, row.getY() + 10, 200, 48);
}

void AmpPage::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1a18), 0, 0, juce::Colour (0xff0e0d0c), 0, r.getHeight(), false));
    g.fillRect (r);
    g.setColour (theme::ink.withAlpha (0.75f));
    g.fillRect (r.withHeight (26.0f));
    g.setFont (theme::labelFont (19.0f));
    g.setColour (theme::headerText);
    g.drawText ("AMP PATH  -  GUITAR > NAM 1 > NAM 2 > NAM 3 > CABINET IR   (PARALLEL TO THE TAPE SOUND)", r.withHeight (26.0f).toNearestInt(),
                juce::Justification::centred);
    for (int k = 0; k < 4; ++k)
    {
        const auto& s = slots[(size_t) k];
        auto b = s.bounds.toFloat();
        // amp-head style unit: tolex body, gold-ish name strip
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (b.translated (2.0f, 3.0f), 6.0f);
        const auto body = k < 3 ? juce::Colour (0xff2a2622) : juce::Colour (0xff3a2a1c);
        g.setGradientFill (juce::ColourGradient (body.brighter (0.12f), b.getX(), b.getY(), body.darker (0.3f), b.getX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 6.0f);
        juce::Random rnd (k + 7);
        for (int i = 0; i < 900; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.025f * rnd.nextFloat()));
            g.fillRect (b.getX() + rnd.nextFloat() * b.getWidth(), b.getY() + rnd.nextFloat() * b.getHeight(), 1.5f, 1.5f);
        }
        g.setColour (juce::Colour (0xffb89a5a));
        g.drawRoundedRectangle (b.reduced (3.0f), 5.0f, 1.0f);
        g.setFont (theme::labelFont (21.0f));
        g.setColour (juce::Colour (0xffe3c98a));
        g.drawText (s.title, b.withHeight (34.0f).reduced (12.0f, 0.0f), juce::Justification::centredLeft);
        // pilot lamp (lit if a model / IR is loaded and switched on)
        const bool loaded = k < 3 ? proc.engine.amp.info (k).loaded : proc.engine.amp.hasIR();
        const juce::Point<float> lc (b.getRight() - 20.0f, b.getY() + 17.0f);
        g.setColour (loaded ? juce::Colour (0xffff5a2a) : juce::Colour (0xff40150c));
        g.fillEllipse (lc.x - 5.0f, lc.y - 5.0f, 10.0f, 10.0f);
        if (loaded)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0x88ff5a2a), lc.x, lc.y, juce::Colours::transparentBlack, lc.x + 16.0f, lc.y, true));
            g.fillEllipse (lc.x - 16.0f, lc.y - 16.0f, 32.0f, 32.0f);
        }
        // display window
        auto sc = s.screen.toFloat();
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (sc, 4.0f);
        g.setColour (s.error ? juce::Colour (0xffff7a5a) : theme::phosphor);
        g.setFont (theme::monoFont (15.0f));
        g.drawFittedText (s.line1, sc.reduced (8.0f, 6.0f).withHeight (28.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.7f);
        g.setColour (theme::phosphorDim.brighter (0.5f));
        g.setFont (theme::monoFont (11.0f));
        g.drawFittedText (s.line2, sc.reduced (8.0f, 6.0f).withTrimmedTop (32.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.6f);
        // signal-flow arrow to the next unit
        if (k < 3)
        {
            const float ax = b.getRight() + 3.0f, ay = b.getCentreY();
            juce::Path arrow;
            arrow.addArrow ({ ax, ay, ax + 16.0f, ay }, 3.0f, 10.0f, 8.0f);
            g.setColour (juce::Colour (0xffb89a5a));
            g.fillPath (arrow);
        }
    }
    g.setFont (theme::labelFont (14.0f));
    g.setColour (theme::headerText.withAlpha (0.6f));
    g.drawFittedText ("Empty or switched-off slots pass the signal through.\nModels and IR are stored in the project.",
                      juce::Rectangle<int> (getWidth() - 330, getHeight() - 44, 314, 36), juce::Justification::right, 2);
}

// ===========================================================================
PickupLearnPanel::PickupLearnPanel (MellonieProcessor& p)
    : proc (p), comp (p.apvts, pid::compAmt, "COMPENSATION", Knob::Size::normal, true), gain (p.apvts, pid::inGain, "INPUT GAIN", Knob::Size::normal, true)
{
    for (auto* b : { &startBtn, &cancelBtn, &saveBtn, &gainBtn, &deleteBtn, &adaptiveBtn })
    {
        styleDark (*b);
        addAndMakeVisible (*b);
    }
    startBtn.setTooltip ("Starts the guided measurement: 2 s of silence, then about 10 s of strumming.");
    saveBtn.setTooltip ("Saves the measured profile to the library (with this name) and uses it in this instance.");
    gainBtn.setTooltip ("Sets the input gain so that your strumming peaks around -12 dB.");
    deleteBtn.setTooltip ("Deletes the selected profile from the library (built-in profiles cannot be deleted).");
    adaptiveBtn.setTooltip ("Use no profile: Mellonie slowly adapts to your guitar by itself.");
    profiles.setTooltip ("Pickup profiles: built-in generic ones and the ones you saved. Selecting one applies it.");
    nameEditor.setFont (theme::monoFont (15.0f));
    nameEditor.setText ("My Guitar");
    nameEditor.setTooltip ("Name of the profile (e.g. the guitar and pickup position).");
    addAndMakeVisible (nameEditor);
    addAndMakeVisible (profiles);
    addAndMakeVisible (scope);
    addAndMakeVisible (comp);
    addAndMakeVisible (gain);
    addAndMakeVisible (meter);
    meter.onDark = true;
    scope.setRange (-60.0f, 24.0f);

    startBtn.onClick = [this] { proc.learn.start(); refresh(); };
    cancelBtn.onClick = [this] { proc.learn.cancel(); refresh(); };
    saveBtn.onClick = [this]
    {
        auto r = proc.learn.result();
        if (! r.valid)
            return;
        r.setName (nameEditor.getText().trim().isEmpty() ? "My Guitar" : nameEditor.getText().trim());
        pickups::saveToLibrary (r);
        proc.setPickupProfile (r);
        rebuildProfileList();
        refresh();
    };
    gainBtn.onClick = [this]
    {
        const auto& r = proc.learn.result().valid ? proc.learn.result() : proc.getPickupProfile();
        if (r.valid)
            proc.setParam (pid::inGain, juce::jlimit (-24.0f, 24.0f, proc.getParam (pid::inGain) + r.suggestedGainDb()));
    };
    adaptiveBtn.onClick = [this] { proc.clearPickupProfile(); rebuildProfileList(); refresh(); };
    deleteBtn.onClick = [this]
    {
        const int id = profiles.getSelectedId();
        const int nb = (int) pickups::builtIns().size();
        if (id > 100 + nb && id - 101 - nb < (int) library.size())
        {
            pickups::deleteFromLibrary (juce::String::fromUTF8 (library[(size_t) (id - 101 - nb)].name));
            rebuildProfileList();
        }
    };
    profiles.onChange = [this]
    {
        const int id = profiles.getSelectedId();
        const auto& b = pickups::builtIns();
        if (id == 1)
            proc.clearPickupProfile();
        else if (id >= 101 && id < 101 + (int) b.size())
            proc.setPickupProfile (b[(size_t) (id - 101)]);
        else if (id >= 101 + (int) b.size() && id - 101 - (int) b.size() < (int) library.size())
            proc.setPickupProfile (library[(size_t) (id - 101 - (int) b.size())]);
        refresh();
    };
    proc.learn.onStateChange = [this] { refresh(); };
    rebuildProfileList();
}

PickupLearnPanel::~PickupLearnPanel()
{
    proc.learn.onStateChange = nullptr;
    stopTimer();
}

void PickupLearnPanel::visibilityChanged()
{
    if (isVisible())
    {
        rebuildProfileList();
        refresh();
        startTimerHz (20);
    }
    else
        stopTimer();
}

void PickupLearnPanel::timerCallback()
{
    meter.push (proc.engine.inPeak.load());
    updateScope();
}

void PickupLearnPanel::rebuildProfileList()
{
    library = pickups::loadLibrary();
    profiles.clear (juce::dontSendNotification);
    profiles.addItem ("No profile (adaptive)", 1);
    profiles.addSectionHeading ("Built-in");
    const auto& b = pickups::builtIns();
    for (int i = 0; i < (int) b.size(); ++i)
        profiles.addItem (juce::String::fromUTF8 (b[(size_t) i].name), 101 + i);
    if (! library.empty())
        profiles.addSectionHeading ("My profiles");
    for (int i = 0; i < (int) library.size(); ++i)
        profiles.addItem (juce::String::fromUTF8 (library[(size_t) i].name), 101 + (int) b.size() + i);
    // select the current one by name
    const auto& cur = proc.getPickupProfile();
    int sel = 1;
    if (cur.valid)
        for (int i = 0; i < profiles.getNumItems(); ++i)
            if (profiles.getItemText (i) == juce::String::fromUTF8 (cur.name))
                sel = profiles.getItemId (i);
    profiles.setSelectedId (sel, juce::dontSendNotification);
}

void PickupLearnPanel::refresh()
{
    using S = LearnController::State;
    const auto st = proc.learn.getState();
    const bool running = st == S::silence || st == S::silenceStop || st == S::strum || st == S::strumStop;
    startBtn.setEnabled (! running);
    cancelBtn.setEnabled (running);
    saveBtn.setEnabled (st == S::done);
    progress = proc.learn.progress();
    if (st == S::done && nameEditor.getText().isEmpty())
        nameEditor.setText ("My Guitar");
    updateScope();
    repaint();
}

void PickupLearnPanel::updateScope()
{
    std::vector<Scope::Curve> curves;
    std::vector<float> hz;
    for (int i = 0; i < PickupProfile::kPoints; ++i)
        hz.push_back (PickupProfile::pointHz (i));
    // curve in use
    {
        Scope::Curve c;
        c.hz = hz;
        for (int i = 0; i < PickupProfile::kPoints; ++i)
            c.db.push_back (proc.engine.currentCurve[(size_t) i].load());
        c.colour = theme::phosphorAlt;
        c.name = proc.getPickupProfile().valid ? "IN USE: " + juce::String::fromUTF8 (proc.getPickupProfile().name).toUpperCase()
                                               : juce::String ("IN USE: ADAPTIVE");
        // compensation (what Mellonie applies)
        {
            dsp::PickupComp::Curve pc {}, cc {};
            for (int i = 0; i < PickupProfile::kPoints; ++i)
                pc[(size_t) i] = c.db[(size_t) i];
            dsp::PickupComp::computeComp (pc, proc.getParam (pid::compAmt), cc);
            Scope::Curve k;
            k.hz = hz;
            k.db.assign (cc.begin(), cc.end());
            k.colour = theme::phosphorAlt.withAlpha (0.7f);
            k.dashed = true;
            k.name = "COMPENSATION";
            curves.push_back (c);
            curves.push_back (k);
        }
    }
    const auto& r = proc.learn.result();
    if (r.valid)
    {
        Scope::Curve c;
        c.hz = hz;
        c.db.assign (r.curveDb.begin(), r.curveDb.end());
        c.colour = theme::phosphor;
        c.name = "MEASURED";
        curves.push_back (c);
    }
    const auto& noiseSrc = r.hasNoise ? r : proc.getPickupProfile();
    if (noiseSrc.hasNoise)
    {
        // noise floor relative to the strum level (approx.: PSD in dB, shifted for display)
        Scope::Curve c;
        c.hz = hz;
        float mx = -1.0e9f;
        for (float v : noiseSrc.noisePsdDb)
            mx = std::max (mx, v);
        for (int i = 0; i < PickupProfile::kPoints; ++i)
            c.db.push_back (noiseSrc.noisePsdDb[(size_t) i] - mx - 30.0f);
        c.colour = theme::phosphorDim.brighter (0.6f);
        c.dashed = true;
        c.name = "NOISE FLOOR";
        curves.push_back (c);
    }
    scope.setCurves (std::move (curves));
    using S = LearnController::State;
    const auto st = proc.learn.getState();
    scope.setMessage (st == S::silence || st == S::strum ? proc.learn.statusText() : juce::String());
}

void PickupLearnPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    r.removeFromTop (22);
    auto left = r.removeFromLeft (650);
    scope.setBounds (left.removeFromTop (300));
    left.removeFromTop (34); // status text + progress (painted)
    auto row = left.removeFromTop (30);
    startBtn.setBounds (row.removeFromLeft (150).reduced (2));
    cancelBtn.setBounds (row.removeFromLeft (110).reduced (2));
    row.removeFromLeft (10);
    nameEditor.setBounds (row.removeFromLeft (220).reduced (2));
    saveBtn.setBounds (row.removeFromLeft (150).reduced (2));
    left.removeFromTop (8);
    auto row2 = left.removeFromTop (28);
    profiles.setBounds (row2.removeFromLeft (300).reduced (2));
    deleteBtn.setBounds (row2.removeFromLeft (90).reduced (2));
    adaptiveBtn.setBounds (row2.removeFromLeft (200).reduced (2));

    auto right = r.withTrimmedLeft (24);
    auto knobs = right.removeFromTop (170);
    comp.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2).withSizeKeepingCentre (130, 160));
    gain.setBounds (knobs.withSizeKeepingCentre (130, 160));
    meter.setBounds (right.removeFromTop (14).reduced (40, 0));
    right.removeFromTop (12);
    gainBtn.setBounds (right.removeFromTop (30).reduced (40, 2));
}

void PickupLearnPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (theme::equipment, 0, 0, theme::equipmentDark, 0, r.getHeight(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawRect (r.reduced (6.0f), 2.0f);
    g.setFont (theme::labelFont (20.0f));
    g.setColour (theme::headerText);
    g.drawText ("PICKUP LEARN  -  GUITAR & PICKUP ANALYSER", juce::Rectangle<int> (16, 8, 650, 22), juce::Justification::left);
    // status + progress
    auto sb = juce::Rectangle<int> (16, scope.getBottom() + 4, 650, 30);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (sb.toFloat(), 3.0f);
    g.setColour (theme::phosphorDim);
    g.fillRoundedRectangle (sb.toFloat().withWidth ((float) sb.getWidth() * progress), 3.0f);
    g.setColour (theme::phosphor);
    g.setFont (theme::monoFont (13.0f));
    g.drawFittedText (proc.learn.statusText(), sb.reduced (8, 1), juce::Justification::centredLeft, 2);
    // help text on the right
    auto help = juce::Rectangle<int> (scope.getRight() + 30, gainBtn.getBottom() + 14, getWidth() - scope.getRight() - 50, 150);
    g.setColour (theme::headerText.withAlpha (0.75f));
    g.setFont (juce::Font (juce::FontOptions (13.5f)));
    g.drawFittedText ("Measure your guitar once: Mellonie removes the colouration of guitar, pickup and cable, "
                      "learns the noise floor (gate / denoise, sustain does not hold hiss) and detects mains hum.\n"
                      "Tip: neck pickup, tone slightly rolled off.",
                      help, juce::Justification::topLeft, 9);
    for (auto pt : { juce::Point<float> (14, 14), juce::Point<float> (r.getWidth() - 14, 14), juce::Point<float> (14, r.getHeight() - 14),
                     juce::Point<float> (r.getWidth() - 14, r.getHeight() - 14) })
        drawScrew (g, pt, 4.5f);
}

// ===========================================================================
TimbreLabPanel::TimbreLabPanel (MellonieProcessor& p) : proc (p)
{
    for (auto* b : { &loadBtn, &saveBtn, &deleteBtn, &assignBtn[0], &assignBtn[1], &assignBtn[2] })
    {
        styleDark (*b);
        addAndMakeVisible (*b);
    }
    loadBtn.setTooltip ("Choose WAV / AIFF / FLAC files of sustained notes or phrases (or drag & drop them here).");
    saveBtn.setTooltip ("Saves the sound to your library (Sounds folder).");
    deleteBtn.setTooltip ("Deletes the selected sound from your library.");
    for (int t = 0; t < 3; ++t)
        assignBtn[t].setTooltip ("Puts this sound on track " + juce::String::charToString ((juce::juce_wchar) ('A' + t))
                                 + " of the Custom bank (and switches to the Custom bank).");
    nameEditor.setFont (theme::monoFont (15.0f));
    nameEditor.setTooltip ("Name of the sound.");
    addAndMakeVisible (nameEditor);
    library.setTooltip ("Your sounds. Select one to edit or assign it.");
    addAndMakeVisible (library);
    addAndMakeVisible (scope);
    scope.setRange (-60.0f, 6.0f);
    status.setFont (theme::monoFont (13.0f));
    status.setColour (juce::Label::textColourId, theme::phosphor);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (status);

    setupTweak (tiltS, -12, 12, 0, 0.1, " dB/oct", "Tilt correction: darker / brighter.");
    setupTweak (attackS, 5, 150, 25, 1, " ms", "Attack time of the sound.");
    setupTweak (voicesS, 1, 8, 1, 1, "", "Ensemble voices of the sound.");
    setupTweak (noiseS, 0, 200, 100, 1, " %", "Noise / breath amount relative to the analysis.");
    setupTweak (vibS, 0, 40, 4, 0.5, " ct", "Vibrato depth of the sound.");
    for (auto* s : { &tiltS, &attackS, &voicesS, &noiseS, &vibS })
    {
        s->onValueChange = [this] { applyTweaks(); };
        addAndMakeVisible (*s);
    }

    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Reference audio files", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResults().size() > 0)
                                      analyse (fc.getResults());
                              });
    };
    saveBtn.onClick = [this]
    {
        if (! haveWorking)
            return;
        auto name = nameEditor.getText().trim();
        if (name.isEmpty())
            name = "My Sound";
        working.setName (name.toRawUTF8());
        if (! working.user || juce::String (working.id).isEmpty())
            working.setId (sounds::makeUserId (name).toRawUTF8());
        working.user = true;
        sounds::saveUserSound (working);
        base = working;
        rebuildLibrary();
        status.setText ("Saved \"" + name + "\" to " + sounds::userFolder().getFullPathName(), juce::dontSendNotification);
    };
    deleteBtn.onClick = [this]
    {
        const int i = library.getSelectedItemIndex();
        if (i >= 0 && i < (int) userSounds.size())
        {
            sounds::deleteUserSound (userSounds[(size_t) i].id);
            rebuildLibrary();
        }
    };
    for (int t = 0; t < 3; ++t)
        assignBtn[t].onClick = [this, t]
        {
            if (! haveWorking)
                return;
            auto s = working;
            auto name = nameEditor.getText().trim();
            if (name.isNotEmpty())
                s.setName (name.toRawUTF8());
            if (juce::String (s.id).isEmpty())
                s.setId (sounds::makeUserId (name.isEmpty() ? "sound" : name).toRawUTF8());
            if (proc.getParam (pid::bank) < (float) kCustomBank - 0.5f)
            {
                // first copy the current bank into the Custom bank
                const auto cur = proc.currentTrackSounds();
                for (int k = 0; k < 3; ++k)
                    proc.setCustomSound (k, cur[(size_t) k]);
            }
            proc.setCustomSound (t, s);
            proc.setParam (pid::bank, (float) kCustomBank);
            proc.setParam (pid::station, (float) t);
            status.setText ("\"" + juce::String::fromUTF8 (s.name) + "\" is now on track " + juce::String::charToString ((juce::juce_wchar) ('A' + t))
                                + " of the Custom bank.",
                            juce::dontSendNotification);
        };
    library.onChange = [this]
    {
        const int i = library.getSelectedItemIndex();
        if (i >= 0 && i < (int) userSounds.size())
            setWorking (userSounds[(size_t) i], false);
    };
    rebuildLibrary();
    status.setText ("Drop audio files (WAV / AIFF / FLAC) of sustained notes here, or press LOAD FILES.", juce::dontSendNotification);
    updateScope();
}

TimbreLabPanel::~TimbreLabPanel() { *alive = false; }

void TimbreLabPanel::rebuildLibrary()
{
    userSounds = sounds::loadUserSounds();
    library.clear (juce::dontSendNotification);
    for (int i = 0; i < (int) userSounds.size(); ++i)
        library.addItem (juce::String::fromUTF8 (userSounds[(size_t) i].name), i + 1);
    library.setTextWhenNothingSelected (userSounds.empty() ? "(no sounds saved yet)" : "My sounds...");
}

void TimbreLabPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    juce::Array<juce::File> f;
    for (auto& s : files)
        f.add (juce::File (s));
    analyse (f);
}

void TimbreLabPanel::analyse (const juce::Array<juce::File>& files)
{
    if (busy)
        return;
    busy = true;
    busyProgress = 0.0f;
    status.setText ("Analysing " + juce::String (files.size()) + " file(s)...", juce::dontSendNotification);
    repaint();
    auto flag = alive;
    juce::Component::SafePointer<TimbreLabPanel> safe (this);
    juce::Thread::launch ([files, flag, safe]
    {
        auto res = TimbreCapture::analyse (files, [safe, flag] (float p)
        {
            juce::MessageManager::callAsync ([safe, flag, p]
            {
                if (*flag && safe != nullptr)
                {
                    safe->busyProgress = p;
                    safe->repaint();
                }
            });
        });
        juce::MessageManager::callAsync ([safe, flag, res, files]
        {
            if (! *flag || safe == nullptr)
                return;
            auto* self = safe.getComponent();
            self->busy = false;
            self->status.setText (res.message, juce::dontSendNotification);
            if (res.ok)
            {
                self->capHz = res.hz;
                self->capDb = res.db;
                auto s = res.sound;
                const auto name = files[0].getFileNameWithoutExtension().substring (0, 30);
                s.setName (name.toRawUTF8());
                s.setId (sounds::makeUserId (name).toRawUTF8());
                self->nameEditor.setText (name);
                self->setWorking (s, true);
            }
            self->repaint();
        });
    });
}

void TimbreLabPanel::setWorking (const SoundData& s, bool captured)
{
    base = s;
    working = s;
    haveWorking = true;
    if (! captured)
    {
        capHz.clear();
        capDb.clear();
        for (int i = 0; i < s.numCurve; ++i)
        {
            capHz.push_back (s.curveHz[(size_t) i]);
            capDb.push_back (s.curveDb[(size_t) i]);
        }
        nameEditor.setText (juce::String::fromUTF8 (s.name));
    }
    tiltS.setValue (0.0, juce::dontSendNotification);
    attackS.setValue (s.attackMs, juce::dontSendNotification);
    voicesS.setValue (s.ensVoices, juce::dontSendNotification);
    noiseS.setValue (100.0, juce::dontSendNotification);
    vibS.setValue (s.vibDepth, juce::dontSendNotification);
    applyTweaks();
}

void TimbreLabPanel::applyTweaks()
{
    if (! haveWorking)
        return;
    working = base;
    working.tilt = juce::jlimit (-24.0f, 12.0f, base.tilt + (float) tiltS.getValue());
    working.attackMs = (float) attackS.getValue();
    working.ensVoices = (int) voicesS.getValue();
    working.noisePartial = base.noisePartial * (float) noiseS.getValue() * 0.01f;
    working.noiseColour = base.noiseColour * (float) noiseS.getValue() * 0.01f;
    working.vibDepth = (float) vibS.getValue();
    updateScope();
}

void TimbreLabPanel::updateScope()
{
    std::vector<Scope::Curve> curves;
    const auto hz = gridHz();
    // current track sound of the instrument (reference)
    const auto cur = proc.currentTrackSounds();
    const int st = juce::jlimit (0, 2, juce::roundToInt (proc.getParam (pid::station)));
    {
        Scope::Curve c;
        c.hz = hz;
        c.db = soundEnvelopeDb (cur[(size_t) st], hz);
        c.colour = theme::phosphorAlt.withAlpha (0.8f);
        c.dashed = true;
        c.name = "CURRENT: " + juce::String::fromUTF8 (cur[(size_t) st].name).toUpperCase();
        curves.push_back (c);
    }
    if (! capHz.empty())
    {
        Scope::Curve c;
        c.hz = capHz;
        c.db = capDb;
        c.colour = theme::phosphor;
        c.name = "CAPTURED";
        curves.push_back (c);
    }
    if (haveWorking)
    {
        Scope::Curve c;
        c.hz = hz;
        c.db = soundEnvelopeDb (working, hz);
        c.colour = juce::Colour (0xff8fd7ff);
        c.name = "MODEL";
        curves.push_back (c);
    }
    scope.setCurves (std::move (curves));
    scope.setMessage (haveWorking ? juce::String() : juce::String ("DROP AUDIO FILES HERE"));
}

void TimbreLabPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    r.removeFromTop (22);
    auto left = r.removeFromLeft (650);
    scope.setBounds (left.removeFromTop (300));
    left.removeFromTop (4);
    status.setBounds (left.removeFromTop (28));
    left.removeFromTop (4);
    auto row = left.removeFromTop (30);
    loadBtn.setBounds (row.removeFromLeft (150).reduced (2));
    row.removeFromLeft (10);
    nameEditor.setBounds (row.removeFromLeft (230).reduced (2));
    saveBtn.setBounds (row.removeFromLeft (130).reduced (2));
    left.removeFromTop (8);
    auto row2 = left.removeFromTop (28);
    library.setBounds (row2.removeFromLeft (300).reduced (2));
    deleteBtn.setBounds (row2.removeFromLeft (90).reduced (2));

    auto right = r.withTrimmedLeft (24);
    right.removeFromTop (20);
    auto k1 = right.removeFromTop (110);
    const int kw = k1.getWidth() / 3;
    tiltS.setBounds (k1.removeFromLeft (kw).reduced (6));
    attackS.setBounds (k1.removeFromLeft (kw).reduced (6));
    voicesS.setBounds (k1.reduced (6));
    right.removeFromTop (20);
    auto k2 = right.removeFromTop (110);
    noiseS.setBounds (k2.removeFromLeft (kw).reduced (6));
    vibS.setBounds (k2.removeFromLeft (kw).reduced (6));
    right.removeFromTop (16);
    auto ab = right.removeFromTop (30);
    const int bw = ab.getWidth() / 3;
    for (int t = 0; t < 3; ++t)
        assignBtn[t].setBounds (ab.removeFromLeft (bw).reduced (2));
}

void TimbreLabPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (theme::equipment, 0, 0, theme::equipmentDark, 0, r.getHeight(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawRect (r.reduced (6.0f), 2.0f);
    g.setFont (theme::labelFont (20.0f));
    g.setColour (theme::headerText);
    g.drawText ("TIMBRE LAB  -  CAPTURE A SOUND FROM YOUR OWN RECORDINGS", juce::Rectangle<int> (16, 8, 700, 22), juce::Justification::left);
    // knob captions
    g.setFont (theme::labelFont (15.0f));
    auto cap = [&] (juce::Slider& s, const char* t)
    { g.drawText (t, s.getBounds().translated (0, -18).withHeight (16), juce::Justification::centred); };
    cap (tiltS, "TILT");
    cap (attackS, "ATTACK");
    cap (voicesS, "VOICES");
    cap (noiseS, "BREATH / NOISE");
    cap (vibS, "VIBRATO");
    g.setFont (theme::labelFont (15.0f));
    g.drawText ("ASSIGN TO THE CUSTOM BANK", juce::Rectangle<int> (assignBtn[0].getX(), assignBtn[0].getY() - 18, 400, 16), juce::Justification::left);
    if (busy)
    {
        auto b = scope.getBounds().toFloat().withTrimmedTop ((float) scope.getHeight() - 6.0f);
        g.setColour (theme::phosphor);
        g.fillRect (b.withWidth (b.getWidth() * busyProgress));
    }
    if (dragOver)
    {
        g.setColour (theme::phosphor.withAlpha (0.8f));
        g.drawRoundedRectangle (scope.getBounds().toFloat().expanded (3.0f), 8.0f, 3.0f);
    }
    for (auto pt : { juce::Point<float> (14, 14), juce::Point<float> (r.getWidth() - 14, 14), juce::Point<float> (14, r.getHeight() - 14),
                     juce::Point<float> (r.getWidth() - 14, r.getHeight() - 14) })
        drawScrew (g, pt, 4.5f);
}
} // namespace mellonie
