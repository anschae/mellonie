#include "ui/Widgets.h"
#include "ui/LookAndFeel.h"

namespace mellonie
{
// ---------------------------------------------------------------------------
juce::Image makeWoodImage (int w, int h, uint32_t seed, bool vertical)
{
    w = std::max (1, w);
    h = std::max (1, h);
    juce::Image img (juce::Image::RGB, w, h, false);
    juce::Random rnd ((juce::int64) seed);
    // grain: sum of a few sinusoids along the grain direction + fine noise
    const int along = vertical ? h : w, across = vertical ? w : h;
    std::vector<float> phase (8), freq (8), amp (8);
    for (int k = 0; k < 8; ++k)
    {
        phase[(size_t) k] = rnd.nextFloat() * 6.28f;
        freq[(size_t) k] = (0.5f + rnd.nextFloat() * 3.0f) / (float) along * 6.28f;
        amp[(size_t) k] = (2.0f + rnd.nextFloat() * 8.0f);
    }
    std::vector<float> rowNoise ((size_t) across);
    for (auto& v : rowNoise)
        v = rnd.nextFloat();
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int a = 0; a < along; ++a)
    {
        float warp = 0.0f;
        for (int k = 0; k < 8; ++k)
            warp += amp[(size_t) k] * std::sin (freq[(size_t) k] * (float) a + phase[(size_t) k]);
        for (int c = 0; c < across; ++c)
        {
            const float x = (float) c + warp;
            float ring = 0.5f + 0.5f * std::sin (x * 0.55f + 0.8f * std::sin (x * 0.07f + (float) a * 0.004f));
            ring = std::pow (ring, 3.0f);
            const float fine = rowNoise[(size_t) ((c + (int) (warp * 3.0f) + across * 8) % across)];
            const float t = juce::jlimit (0.0f, 1.0f, 0.35f + 0.45f * ring + 0.2f * fine);
            auto col = theme::woodDark.interpolatedWith (theme::woodLight, t);
            const int px = vertical ? c : a, py = vertical ? a : c;
            bd.setPixelColour (px, py, col);
        }
    }
    return img;
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    g.setGradientFill (juce::ColourGradient (theme::chrome, c.x - r, c.y - r, theme::chromeDark, c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.8f);
    const float dx = std::cos (angle) * r * 0.75f, dy = std::sin (angle) * r * 0.75f;
    g.drawLine (c.x - dx, c.y - dy, c.x + dx, c.y + dy, std::max (1.0f, r * 0.25f));
}

// ---------------------------------------------------------------------------
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String lbl, Size sz, bool dark)
    : index (paramIndex), label (std::move (lbl)), size (sz), onDark (dark)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.setTooltip (juce::String (spec (index).name) + ": " + spec (index).tooltip);
    slider.onValueChange = [this] { repaint(); };
    slider.onDragStart = [this] { repaint(); };
    slider.onDragEnd = [this] { repaint(); };
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId (index), slider);
    if (auto* p = apvts.getParameter (paramId (index)))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
}

Knob::~Knob() { att.reset(); }

void Knob::resized()
{
    const int labelH = size == Size::small ? 14 : 20;
    const int valueH = size == Size::small ? 13 : 16;
    const int margin = size == Size::small ? 6 : (size == Size::big ? 48 : 30);
    const int top = labelH + (size == Size::big ? 16 : 6);
    const int d = std::min (getWidth() - margin, getHeight() - top - valueH - 10);
    slider.setBounds ((getWidth() - d) / 2, top, d, d);
}

void Knob::paint (juce::Graphics& g)
{
    const auto ink = onDark ? theme::headerText : theme::ink;
    const auto inkSoft = onDark ? theme::headerText.withAlpha (0.6f) : theme::inkSoft;
    const int labelH = size == Size::small ? 14 : 20;
    g.setColour (ink);
    g.setFont (theme::labelFont (size == Size::small ? 14.0f : (size == Size::big ? 21.0f : 19.0f)));
    g.drawFittedText (label, 0, 0, getWidth(), labelH, juce::Justification::centred, 1, 0.7f);

    // ticks around the knob
    const auto b = slider.getBounds().toFloat();
    const auto c = b.getCentre();
    const float r = b.getWidth() * 0.5f;
    const auto rp = slider.getRotaryParameters();
    const int ticks = tickLabels.isEmpty() ? (size == Size::small ? 0 : 11) : tickLabels.size();
    for (int i = 0; i < ticks; ++i)
    {
        const float t = ticks > 1 ? (float) i / (float) (ticks - 1) : 0.0f;
        const float a = rp.startAngleRadians + t * (rp.endAngleRadians - rp.startAngleRadians);
        const float s = std::sin (a), co = -std::cos (a);
        g.setColour (inkSoft);
        g.drawLine (c.x + s * (r + 3.0f), c.y + co * (r + 3.0f), c.x + s * (r + 8.0f), c.y + co * (r + 8.0f), (i == 0 || i == ticks - 1) ? 1.6f : 1.0f);
        if (tickLabels.size() > i)
        {
            g.setFont (theme::labelFont (15.0f));
            g.setColour (ink);
            const float lr = r + 17.0f;
            g.drawText (tickLabels[i], juce::Rectangle<float> (c.x + s * lr - 14.0f, c.y + co * lr - 8.0f, 28.0f, 16.0f), juce::Justification::centred);
        }
    }

    // value readout
    const float v = (float) slider.getValue();
    const auto txt = formatValue (index, v, 40);
    g.setColour (slider.isMouseOverOrDragging() ? (onDark ? theme::amber : theme::stripe) : inkSoft);
    g.setFont (size == Size::small ? theme::monoFont (11.0f) : theme::monoFont (13.0f));
    g.drawFittedText (txt, 0, getHeight() - (size == Size::small ? 13 : 16), getWidth(), size == Size::small ? 13 : 16,
                      juce::Justification::centred, 1, 0.6f);
    juce::ignoreUnused (labelH);
}

// ---------------------------------------------------------------------------
ToggleSwitch::ToggleSwitch (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String t, juce::String up, juce::String dn, bool dark)
    : title (std::move (t)), upText (std::move (up)), downText (std::move (dn)), onDark (dark)
{
    setTooltip (juce::String (spec (paramIndex).name) + ": " + spec (paramIndex).tooltip);
    setClickingTogglesState (true);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, paramId (paramIndex), *this);
}

ToggleSwitch::~ToggleSwitch() { att.reset(); }

void ToggleSwitch::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto ink = onDark ? theme::headerText : theme::ink;
    const bool on = getToggleState();
    auto r = getLocalBounds().toFloat();
    const bool compact = getHeight() < 110;
    g.setColour (ink);
    g.setFont (theme::labelFont (compact ? 14.0f : 19.0f));
    g.drawFittedText (title, getLocalBounds().removeFromTop (compact ? 14 : 20), juce::Justification::centred, 1);
    g.setFont (theme::labelFont (compact ? 11.0f : 14.0f));
    const float midX = r.getCentreX();
    const float top = compact ? 16.0f : 24.0f, bottom = r.getHeight() - (compact ? 13.0f : 18.0f);
    g.setColour (on ? (onDark ? theme::amber : theme::stripe) : ink.withAlpha (0.55f));
    g.drawFittedText (upText, juce::Rectangle<int> (0, (int) top, getWidth(), 14), juce::Justification::centred, 1);
    g.setColour (! on ? (onDark ? theme::amber : theme::stripe) : ink.withAlpha (0.55f));
    g.drawFittedText (downText, juce::Rectangle<int> (0, (int) bottom, getWidth(), 14), juce::Justification::centred, 1);

    // escutcheon plate + nut
    const float cy = (top + 16.0f + bottom) * 0.5f - (compact ? 2.0f : 0.0f);
    const float sc = compact ? 0.72f : 1.0f;
    g.addTransform (juce::AffineTransform::scale (sc, sc, midX, cy));
    auto plate = juce::Rectangle<float> (midX - 15.0f, cy - 22.0f, 30.0f, 44.0f);
    g.setGradientFill (juce::ColourGradient (theme::chrome, plate.getX(), plate.getY(), theme::chromeDark, plate.getRight(), plate.getBottom(), false));
    g.fillRoundedRectangle (plate, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawRoundedRectangle (plate, 4.0f, 0.8f);
    g.setColour (theme::chromeDark.darker (0.4f));
    g.fillEllipse (midX - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    // bat handle
    const float dir = on ? -1.0f : 1.0f;
    juce::Path bat;
    bat.startNewSubPath (midX - 3.0f, cy);
    bat.lineTo (midX - 5.0f, cy + dir * 26.0f);
    bat.quadraticTo (midX, cy + dir * 32.0f, midX + 5.0f, cy + dir * 26.0f);
    bat.lineTo (midX + 3.0f, cy);
    bat.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, midX - 5.0f, cy, theme::chromeDark, midX + 6.0f, cy, false));
    g.fillPath (bat);
    g.setColour (juce::Colours::black.withAlpha (over ? 0.7f : 0.5f));
    g.strokePath (bat, juce::PathStrokeType (0.8f));
    if (showLamp)
    {
        const float lr = 6.0f;
        const juce::Point<float> lc (midX + 24.0f, cy);
        const float l = std::max (lamp, on ? 1.0f : 0.0f);
        g.setColour (theme::amberDim.interpolatedWith (theme::amber, l));
        g.fillEllipse (lc.x - lr, lc.y - lr, 2 * lr, 2 * lr);
        if (l > 0.05f)
        {
            g.setGradientFill (juce::ColourGradient (theme::amber.withAlpha (0.5f * l), lc.x, lc.y, juce::Colours::transparentBlack, lc.x + 3 * lr, lc.y, true));
            g.fillEllipse (lc.x - 3 * lr, lc.y - 3 * lr, 6 * lr, 6 * lr);
        }
    }
}

// ---------------------------------------------------------------------------
ParamCombo::ParamCombo (juce::AudioProcessorValueTreeState& apvts, int paramIndex, juce::String lbl, bool dark) : label (std::move (lbl)), onDark (dark)
{
    box.addItemList (choicesFor (spec (paramIndex).choices), 1);
    box.setTooltip (juce::String (spec (paramIndex).name) + ": " + spec (paramIndex).tooltip);
    addAndMakeVisible (box);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, paramId (paramIndex), box);
}
ParamCombo::~ParamCombo() { att.reset(); }
void ParamCombo::paint (juce::Graphics& g)
{
    g.setColour (onDark ? theme::headerText : theme::ink);
    g.setFont (theme::labelFont (14.0f));
    g.drawFittedText (label, 0, 0, getWidth(), 14, juce::Justification::centred, 1, 0.7f);
}
void ParamCombo::resized() { box.setBounds (2, 22, getWidth() - 4, 22); }

// ---------------------------------------------------------------------------
void Lamp::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float d = std::min (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    // chrome bezel
    g.setGradientFill (juce::ColourGradient (theme::chrome, c.x - d, c.y - d, theme::chromeDark, c.x + d, c.y + d, false));
    g.fillEllipse (c.x - d * 0.62f, c.y - d * 0.62f, d * 1.24f, d * 1.24f);
    // jewel
    const float jr = d * 0.46f;
    g.setGradientFill (juce::ColourGradient (colour.withMultipliedBrightness (0.35f + 0.65f * level).brighter (0.4f * level), c.x - jr * 0.4f, c.y - jr * 0.5f,
                                             colour.withMultipliedBrightness (0.25f + 0.6f * level).darker (0.3f), c.x + jr, c.y + jr, true));
    g.fillEllipse (c.x - jr, c.y - jr, 2 * jr, 2 * jr);
    if (level > 0.02f)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.55f * level), c.x, c.y, juce::Colours::transparentBlack, c.x + d, c.y, true));
        g.fillEllipse (c.x - d, c.y - d, 2 * d, 2 * d);
    }
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (c.x - jr * 0.5f, c.y - jr * 0.7f, jr * 0.6f, jr * 0.45f);
}

// ---------------------------------------------------------------------------
void VuMeter::push (float rms)
{
    const float db = 20.0f * std::log10 (std::max (rms, 1.0e-6f)) + 18.0f; // 0 VU = -18 dBFS
    const float target = juce::jlimit (-22.0f, 4.0f, db);
    // second-order needle (VU-like overshoot)
    const float k = 0.35f, damp = 0.55f;
    vel = vel * damp + (target - needle) * k;
    needle = juce::jlimit (-23.0f, 5.0f, needle + vel);
    repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    // bezel
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 5.0f);
    auto face = r.reduced (4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6dfa6), face.getCentreX(), face.getY(), juce::Colour (0xffd6b26c), face.getCentreX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);
    const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.35f);
    const float rad = face.getHeight() * 1.05f;
    auto angOf = [] (float vu)
    {
        // non-linear VU scale (-20..+3) across -50..+50 degrees
        const float t = (std::pow (10.0f, vu / 20.0f) - 0.1f) / (1.4125f - 0.1f);
        return juce::degreesToRadians (-50.0f + 100.0f * juce::jlimit (-0.05f, 1.08f, t));
    };
    g.setFont (theme::labelFont (11.0f));
    const float marks[] = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
    for (float m : marks)
    {
        const float a = angOf (m);
        const auto p1 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (rad * 0.86f);
        const auto p2 = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (rad * 0.95f);
        g.setColour (m > 0.0f ? juce::Colour (0xffb3261e) : theme::ink);
        g.drawLine ({ p1, p2 }, m == 0.0f ? 2.0f : 1.2f);
        if (m == -20 || m == -10 || m == -5 || m == -3 || m == 0 || m == 3)
        {
            const auto pt = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (rad * 1.04f);
            g.drawText (juce::String ((int) std::abs (m)), juce::Rectangle<float> (pt.x - 9.0f, pt.y - 6.0f, 18.0f, 11.0f), juce::Justification::centred);
        }
    }
    // red arc
    juce::Path arc;
    arc.addCentredArc (pivot.x, pivot.y, rad * 0.9f, rad * 0.9f, 0.0f, angOf (0.0f), angOf (3.0f), true);
    g.setColour (juce::Colour (0xffb3261e));
    g.strokePath (arc, juce::PathStrokeType (3.0f));
    g.setColour (theme::ink);
    g.setFont (theme::labelFont (16.0f));
    g.drawText ("VU", face.withTrimmedTop (face.getHeight() * 0.52f), juce::Justification::centredTop);
    // needle
    const float a = angOf (needle);
    const auto tip = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (rad * 0.97f);
    const auto base = pivot + juce::Point<float> (std::sin (a), -std::cos (a)) * (rad * 0.42f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawLine ({ base.translated (1.5f, 1.5f), tip.translated (1.5f, 1.5f) }, 1.4f);
    g.setColour (juce::Colour (0xff1a1a1a));
    g.drawLine ({ base, tip }, 1.4f);
    // glass reflection
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.18f), face.getX(), face.getY(), juce::Colours::transparentWhite, face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.45f), 3.0f);
}

// ---------------------------------------------------------------------------
void LevelMeter::push (float pk)
{
    const float d = 20.0f * std::log10 (std::max (pk, 1.0e-6f));
    db = d > db ? d : std::max (d, db - 1.5f);
    if (d >= hold) { hold = d; holdTicks = 30; }
    else if (--holdTicks <= 0) hold = std::max (-60.0f, hold - 1.0f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 2.0f);
    const int n = 16;
    const float w = (r.getWidth() - 4.0f) / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float segDb = -48.0f + 51.0f * (float) i / (float) (n - 1);
        juce::Colour c = segDb > -1.0f ? juce::Colour (0xffe0402a) : (segDb > -12.0f ? theme::amber : theme::phosphor);
        const bool lit = db >= segDb || std::abs (hold - segDb) < 1.6f;
        g.setColour (lit ? c : c.withAlpha (0.12f));
        g.fillRect (r.getX() + 2.0f + w * (float) i + 0.5f, r.getY() + 2.0f, w - 1.0f, r.getHeight() - 4.0f);
    }
}

// ---------------------------------------------------------------------------
void TapeWindow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 6.0f);
    auto glass = r.reduced (5.0f);
    g.setGradientFill (juce::ColourGradient (theme::tapeGlass.brighter (0.1f), glass.getCentreX(), glass.getY(), theme::tapeGlassDim, glass.getCentreX(), glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 4.0f);
    // backlight glow centred on the station position
    const float w3 = glass.getWidth() / 3.0f;
    const float px = glass.getX() + w3 * (0.5f + station);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.55f), px, glass.getCentreY(), juce::Colours::transparentWhite, px + w3 * 0.9f, glass.getCentreY(), true));
    g.fillRoundedRectangle (glass, 4.0f);
    // bank name
    g.setColour (theme::ink.withAlpha (0.65f));
    g.setFont (theme::labelFont (14.0f));
    g.drawText ("TAPE BANK  -  " + bank.toUpperCase(), glass.withHeight (18.0f).translated (0.0f, 2.0f), juce::Justification::centred);
    // track names
    for (int t = 0; t < 3; ++t)
    {
        auto cell = juce::Rectangle<float> (glass.getX() + w3 * (float) t, glass.getY() + 18.0f, w3, glass.getHeight() - 32.0f);
        const float dist = std::abs (station - (float) t);
        const float act = juce::jlimit (0.0f, 1.0f, 1.0f - dist);
        g.setColour (theme::ink.withAlpha (0.35f + 0.65f * act));
        g.setFont (theme::monoFont (std::min (22.0f, cell.getHeight() * 0.55f)));
        g.drawFittedText (names[(size_t) t], cell.toNearestInt().reduced (4, 0), juce::Justification::centred, 2, 0.6f);
        g.setFont (theme::labelFont (13.0f));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + t)), cell.withTrimmedTop (cell.getHeight() - 2.0f).withHeight (14.0f), juce::Justification::centred);
        if (t > 0)
        {
            g.setColour (theme::ink.withAlpha (0.25f));
            g.drawVerticalLine ((int) cell.getX(), cell.getY() + 4.0f, cell.getBottom() - 2.0f);
        }
    }
    // pointer (moving "head")
    juce::Path tri;
    const float ty = glass.getBottom() - 1.0f;
    tri.addTriangle (px - 7.0f, ty, px + 7.0f, ty, px, ty - 9.0f);
    g.setColour (theme::stripe);
    g.fillPath (tri);
    // glass reflection
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.25f), glass.getX(), glass.getY(), juce::Colours::transparentWhite, glass.getX(), glass.getY() + glass.getHeight() * 0.4f, false));
    g.fillRoundedRectangle (glass.withHeight (glass.getHeight() * 0.4f), 4.0f);
}

void TapeWindow::mouseUp (const juce::MouseEvent& e)
{
    const int t = juce::jlimit (0, 2, (int) (e.position.x / ((float) getWidth() / 3.0f)));
    if (onTrackClicked)
        onTrackClicked (t, e.getScreenPosition());
}

// ---------------------------------------------------------------------------
KeysRow::KeysRow() : rnd (4711) {}

void KeysRow::trigger()
{
    if (! animate)
        return;
    const int k = rnd.nextInt ((int) down.size());
    down[(size_t) k] = 1.0f;
    repaint();
}

void KeysRow::tick()
{
    bool any = false;
    for (auto& d : down)
        if (d > 0.0f)
        {
            d = std::max (0.0f, d - 0.12f);
            any = true;
        }
    if (any)
        repaint();
}

void KeysRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    // key bed
    g.setColour (juce::Colour (0xff161210));
    g.fillRect (r);
    auto keys = r.reduced (10.0f, 0.0f).withTrimmedTop (12.0f).withTrimmedBottom (6.0f);
    const float ww = keys.getWidth() / (float) kWhite;
    // white keys
    for (int i = 0; i < kWhite; ++i)
    {
        const float dd = down[(size_t) i];
        auto k = juce::Rectangle<float> (keys.getX() + ww * (float) i + 1.0f, keys.getY() + dd * 3.0f, ww - 2.0f, keys.getHeight() - dd * 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbf6ea).darker (0.1f * dd), k.getX(), k.getY(), juce::Colour (0xffe2d8c2).darker (0.12f * dd), k.getX(), k.getBottom(), false));
        g.fillRoundedRectangle (k, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawRoundedRectangle (k, 2.0f, 0.8f);
    }
    // black keys (pattern 2-3)
    static const bool hasBlack[7] = { true, true, false, true, true, true, false };
    for (int i = 0; i < kWhite - 1; ++i)
    {
        if (! hasBlack[i % 7])
            continue;
        const float dd = down[(size_t) (kWhite + i)];
        auto k = juce::Rectangle<float> (keys.getX() + ww * ((float) i + 0.68f), keys.getY() + dd * 2.0f, ww * 0.64f, keys.getHeight() * 0.6f - dd * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a332e).darker (0.3f * dd), k.getX(), k.getY(), juce::Colour (0xff0c0a09), k.getX(), k.getBottom(), false));
        g.fillRoundedRectangle (k, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRect (k.withHeight (3.0f).reduced (2.0f, 0.0f).translated (0.0f, k.getHeight() - 6.0f));
    }
    // felt strip
    g.setColour (juce::Colour (0xff7b1d16));
    g.fillRect (r.withHeight (12.0f));
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRect (r.withHeight (12.0f).withTrimmedTop (10.0f));
}

// ---------------------------------------------------------------------------
float Scope::xOf (float hz) const
{
    const float lo = std::log (30.0f), hi = std::log (16000.0f);
    return 6.0f + (std::log (std::max (hz, 1.0f)) - lo) / (hi - lo) * ((float) getWidth() - 12.0f);
}
float Scope::yOf (float db) const
{
    return 6.0f + (dbHi - db) / (dbHi - dbLo) * ((float) getHeight() - 22.0f);
}

void Scope::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 8.0f);
    auto screen = r.reduced (3.0f);
    g.setGradientFill (juce::ColourGradient (theme::scopeBg.brighter (0.15f), screen.getCentreX(), screen.getCentreY(), theme::scopeBg, screen.getX(), screen.getY(), true));
    g.fillRoundedRectangle (screen, 7.0f);
    g.saveState();
    g.reduceClipRegion (screen.toNearestInt());
    // graticule
    g.setFont (theme::monoFont (10.0f));
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOf (hz);
        g.setColour (theme::phosphorDim.withAlpha (0.45f));
        g.drawVerticalLine ((int) x, screen.getY(), screen.getBottom() - 14.0f);
        g.setColour (theme::phosphorDim);
        g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz), juce::Rectangle<float> (x - 16.0f, screen.getBottom() - 14.0f, 32.0f, 12.0f), juce::Justification::centred);
    }
    for (float db = std::ceil (dbLo / 12.0f) * 12.0f; db <= dbHi; db += 12.0f)
    {
        const float y = yOf (db);
        g.setColour (theme::phosphorDim.withAlpha (db == 0.0f ? 0.8f : 0.35f));
        g.drawHorizontalLine ((int) y, screen.getX(), screen.getRight());
        g.setColour (theme::phosphorDim);
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (screen.getX() + 2.0f, y - 11.0f, 30.0f, 10.0f), juce::Justification::left);
    }
    // curves (with a soft glow)
    int legendY = 8;
    for (const auto& c : curves)
    {
        if (c.hz.size() < 2)
            continue;
        juce::Path p;
        for (size_t i = 0; i < c.hz.size(); ++i)
        {
            const float x = xOf (c.hz[i]), y = yOf (juce::jlimit (dbLo - 6.0f, dbHi + 6.0f, c.db[i]));
            if (i == 0) p.startNewSubPath (x, y);
            else p.lineTo (x, y);
        }
        g.setColour (c.colour.withAlpha (0.18f));
        g.strokePath (p, juce::PathStrokeType (5.0f));
        g.setColour (c.colour);
        if (c.dashed)
        {
            juce::Path d;
            const float dashes[] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.4f).createDashedStroke (d, p, dashes, 2);
            g.fillPath (d);
        }
        else
            g.strokePath (p, juce::PathStrokeType (1.6f));
        if (c.name.isNotEmpty())
        {
            g.setFont (theme::monoFont (12.0f));
            g.drawText (c.name, juce::Rectangle<int> ((int) screen.getRight() - 230, legendY, 222, 14), juce::Justification::right);
            legendY += 14;
        }
    }
    if (message.isNotEmpty())
    {
        g.setColour (theme::phosphor);
        g.setFont (theme::monoFont (15.0f));
        g.drawFittedText (message, screen.reduced (30.0f).toNearestInt(), juce::Justification::centred, 4);
    }
    // scanlines + curvature vignette
    g.setColour (juce::Colours::black.withAlpha (0.12f));
    for (int y = (int) screen.getY(); y < (int) screen.getBottom(); y += 3)
        g.drawHorizontalLine (y, screen.getX(), screen.getRight());
    g.restoreState();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (screen, 7.0f, 2.0f);
}

// ---------------------------------------------------------------------------
NameEntry::NameEntry()
{
    prompt.setFont (theme::labelFont (18.0f));
    prompt.setColour (juce::Label::textColourId, theme::headerText);
    addAndMakeVisible (prompt);
    editor.setFont (theme::monoFont (16.0f));
    editor.setSelectAllWhenFocused (true);
    editor.onReturnKey = [this] { ok.triggerClick(); };
    editor.onEscapeKey = [this] { cancel.triggerClick(); };
    addAndMakeVisible (editor);
    ok.getProperties().set ("dark", true);
    cancel.getProperties().set ("dark", true);
    ok.onClick = [this]
    {
        const auto text = editor.getText().trim();
        setVisible (false);
        if (text.isNotEmpty() && callback)
            callback (text);
    };
    cancel.onClick = [this] { setVisible (false); };
    addAndMakeVisible (ok);
    addAndMakeVisible (cancel);
    setVisible (false);
}

void NameEntry::show (const juce::String& p, const juce::String& initial, std::function<void (const juce::String&)> cb)
{
    prompt.setText (p, juce::dontSendNotification);
    editor.setText (initial, false);
    callback = std::move (cb);
    setVisible (true);
    toFront (true);
    editor.grabKeyboardFocus();
    editor.selectAll();
}

void NameEntry::paint (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    g.setColour (theme::amber.withAlpha (0.6f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f, 1.2f);
}

void NameEntry::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    prompt.setBounds (r.removeFromLeft (200));
    cancel.setBounds (r.removeFromRight (90).reduced (2, 2));
    ok.setBounds (r.removeFromRight (70).reduced (2, 2));
    editor.setBounds (r.reduced (6, 2));
}
} // namespace mellonie
