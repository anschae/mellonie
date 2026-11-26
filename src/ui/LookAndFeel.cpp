#include "ui/LookAndFeel.h"
#include "MellonieBinary.h"

namespace mellonie
{
namespace theme
{
namespace
{
juce::Typeface::Ptr load (const char* file)
{
    for (int i = 0; i < MellonieBinary::namedResourceListSize; ++i)
        if (juce::String (file) == MellonieBinary::originalFilenames[i])
        {
            int size = 0;
            if (auto* data = MellonieBinary::getNamedResource (MellonieBinary::namedResourceList[i], size))
                return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
        }
    return nullptr;
}
juce::Font make (const juce::Typeface::Ptr& tf, float h)
{
    if (tf != nullptr)
        return juce::Font (juce::FontOptions (tf).withHeight (h));
    return juce::Font (juce::FontOptions (h));
}
} // namespace

juce::Font scriptFont (float h)
{
    static auto tf = load ("Lobster-Regular.ttf");
    return make (tf, h);
}
juce::Font labelFont (float h)
{
    static auto tf = load ("BebasNeue-Regular.ttf");
    return make (tf, h);
}
juce::Font monoFont (float h)
{
    static auto tf = load ("CutiveMono-Regular.ttf");
    return make (tf, h);
}
} // namespace theme

MellonieLookAndFeel::MellonieLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, theme::cream);
    setColour (juce::PopupMenu::textColourId, theme::ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::stripe);
    setColour (juce::PopupMenu::highlightedTextColourId, theme::cream);
    setColour (juce::PopupMenu::headerTextColourId, theme::inkSoft);
    setColour (juce::ComboBox::textColourId, theme::headerText);
    setColour (juce::ComboBox::backgroundColourId, theme::header);
    setColour (juce::ComboBox::arrowColourId, theme::amber);
    setColour (juce::ComboBox::outlineColourId, theme::bakelite);
    setColour (juce::TextButton::textColourOffId, theme::ink);
    setColour (juce::TextButton::textColourOnId, theme::ink);
    setColour (juce::TextButton::buttonColourId, theme::cream);
    setColour (juce::TextButton::buttonOnColourId, theme::amber);
    setColour (juce::TextEditor::backgroundColourId, theme::scopeBg);
    setColour (juce::TextEditor::textColourId, theme::phosphor);
    setColour (juce::TextEditor::highlightColourId, theme::phosphorDim);
    setColour (juce::TextEditor::outlineColourId, theme::phosphorDim);
    setColour (juce::TextEditor::focusedOutlineColourId, theme::phosphor);
    setColour (juce::CaretComponent::caretColourId, theme::phosphor);
    setColour (juce::Label::textColourId, theme::ink);
    setColour (juce::TooltipWindow::textColourId, theme::ink);
    setColour (juce::Slider::textBoxTextColourId, theme::ink);
}

void MellonieLookAndFeel::drawBakelite (juce::Graphics& g, juce::Rectangle<float> r, float angle, bool chickenHead, bool hover)
{
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;
    // drop shadow
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (r.translated (rad * 0.06f, rad * 0.10f));

    if (chickenHead)
    {
        // round base + pointed "chicken head" bar
        g.setGradientFill (juce::ColourGradient (theme::bakeliteHi, c.x - rad * 0.5f, c.y - rad * 0.6f, theme::bakelite, c.x + rad * 0.4f, c.y + rad, true));
        g.fillEllipse (r.reduced (rad * 0.18f));
        juce::Path bar;
        bar.startNewSubPath (0.0f, -rad * 0.98f);
        bar.lineTo (rad * 0.24f, -rad * 0.2f);
        bar.quadraticTo (rad * 0.34f, rad * 0.55f, 0.0f, rad * 0.62f);
        bar.quadraticTo (-rad * 0.34f, rad * 0.55f, -rad * 0.24f, -rad * 0.2f);
        bar.closeSubPath();
        bar.applyTransform (juce::AffineTransform::rotation (angle).translated (c));
        g.setGradientFill (juce::ColourGradient (theme::bakeliteHi.brighter (0.1f), c.x - rad * 0.4f, c.y - rad, theme::bakelite, c.x + rad, c.y + rad, false));
        g.fillPath (bar);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.strokePath (bar, juce::PathStrokeType (1.0f));
        // white line on the pointer
        juce::Path line;
        line.startNewSubPath (0.0f, -rad * 0.9f);
        line.lineTo (0.0f, -rad * 0.35f);
        line.applyTransform (juce::AffineTransform::rotation (angle).translated (c));
        g.setColour (theme::cream);
        g.strokePath (line, juce::PathStrokeType (std::max (1.5f, rad * 0.06f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // skirt
    g.setColour (theme::bakelite.darker (0.4f));
    g.fillEllipse (r);
    // knurled edge
    const int teeth = 36;
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (int i = 0; i < teeth; ++i)
    {
        const float a = (float) i / (float) teeth * juce::MathConstants<float>::twoPi + angle;
        g.drawLine (c.x + std::sin (a) * rad * 0.80f, c.y - std::cos (a) * rad * 0.80f, c.x + std::sin (a) * rad * 0.97f, c.y - std::cos (a) * rad * 0.97f, 1.0f);
    }
    // cap
    auto cap = r.reduced (rad * 0.16f);
    g.setGradientFill (juce::ColourGradient (hover ? theme::bakeliteHi.brighter (0.15f) : theme::bakeliteHi, cap.getX() + cap.getWidth() * 0.3f, cap.getY(),
                                             theme::bakelite, cap.getRight(), cap.getBottom(), true));
    g.fillEllipse (cap);
    // gloss
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), c.x, cap.getY(), juce::Colours::transparentWhite, c.x, c.y, false));
    g.fillEllipse (cap.reduced (cap.getWidth() * 0.12f, cap.getHeight() * 0.12f).withHeight (cap.getHeight() * 0.42f));
    // metal centre
    auto m = cap.reduced (cap.getWidth() * 0.36f);
    g.setGradientFill (juce::ColourGradient (theme::chrome, m.getX(), m.getY(), theme::chromeDark, m.getRight(), m.getBottom(), false));
    g.fillEllipse (m);
    // pointer
    juce::Path p;
    p.startNewSubPath (0.0f, -rad * 0.78f);
    p.lineTo (0.0f, -rad * 0.32f);
    p.applyTransform (juce::AffineTransform::rotation (angle).translated (c));
    g.setColour (theme::cream);
    g.strokePath (p, juce::PathStrokeType (std::max (1.6f, rad * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void MellonieLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const float d = (float) std::min (w, h);
    auto r = juce::Rectangle<float> ((float) x + ((float) w - d) * 0.5f, (float) y + ((float) h - d) * 0.5f, d, d).reduced (d * 0.07f);
    const float angle = start + pos * (end - start);
    drawBakelite (g, r, angle, s.getProperties().contains ("chicken"), s.isMouseOverOrDragging());
}

void MellonieLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool dark = b.getProperties().contains ("dark");
    const bool on = b.getToggleState();
    juce::Colour base = dark ? theme::headerHi : theme::cream;
    if (on)
        base = dark ? theme::amberDim.brighter (0.3f) : theme::amber;
    if (over)
        base = base.brighter (0.08f);
    if (down)
        base = base.darker (0.15f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
    g.setGradientFill (juce::ColourGradient (base.brighter (0.12f), r.getX(), r.getY(), base.darker (0.12f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (dark ? juce::Colours::black.withAlpha (0.6f) : theme::inkSoft.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    if (on && dark)
    {
        g.setColour (theme::amber.withAlpha (0.25f));
        g.drawRoundedRectangle (r.reduced (1.0f), 3.0f, 1.5f);
    }
}

juce::Font MellonieLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return theme::labelFont (std::min (20.0f, (float) h * 0.62f)); }

void MellonieLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool dark = b.getProperties().contains ("dark");
    g.setFont (getTextButtonFont (b, b.getHeight()));
    auto col = dark ? (b.getToggleState() ? theme::amber : theme::headerText) : theme::ink;
    if (! b.isEnabled())
        col = col.withAlpha (0.4f);
    g.setColour (col);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void MellonieLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (c.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (c.findColour (juce::ComboBox::arrowColourId));
    g.fillPath (arrow);
}

juce::Font MellonieLookAndFeel::getComboBoxFont (juce::ComboBox& c) { return theme::labelFont (std::min (18.0f, (float) c.getHeight() * 0.75f)); }

void MellonieLookAndFeel::positionComboBoxText (juce::ComboBox& c, juce::Label& l)
{
    l.setBounds (4, 0, c.getWidth() - 22, c.getHeight());
    l.setFont (getComboBoxFont (c));
}

juce::Font MellonieLookAndFeel::getPopupMenuFont() { return theme::labelFont (19.0f); }

void MellonieLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (theme::cream);
    g.setColour (theme::inkSoft);
    g.drawRect (0, 0, w, h);
}

juce::Rectangle<int> MellonieLookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, juce::Font (juce::FontOptions (14.0f)), theme::ink);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    const int w = (int) tl.getWidth() + 16, h = (int) tl.getHeight() + 12;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

void MellonieLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (juce::Colour (0xfff7f0dc));
    g.setColour (theme::inkSoft);
    g.drawRect (0, 0, w, h);
    juce::AttributedString s;
    s.append (text, juce::Font (juce::FontOptions (14.0f)), theme::ink);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 280.0f);
    tl.draw (g, juce::Rectangle<float> (8.0f, 6.0f, (float) w - 16.0f, (float) h - 12.0f));
}

} // namespace mellonie
