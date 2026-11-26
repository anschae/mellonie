#pragma once
// Colours, fonts and the design size of the vintage tape-replay keyboard look.
// Everything is drawn in code (vector + a procedural wood texture).
// Fonts (SIL OFL, licences in resources/fonts): Lobster (logo script),
// Bebas Neue (panel lettering), Cutive Mono (tape name window, displays).

#include <juce_gui_basics/juce_gui_basics.h>

namespace mellonie::theme
{
constexpr int kDesignW = 1180;
constexpr int kDesignH = 700;
constexpr int kCheekW = 52;
constexpr int kHeaderH = 150;
constexpr int kPanelTop = 150;
constexpr int kPanelBottom = 596;

// panel
const juce::Colour cream { 0xffeee3c8 };
const juce::Colour creamDark { 0xffd9caa6 };
const juce::Colour ink { 0xff2a211a };      // lettering on cream
const juce::Colour inkSoft { 0xff6b5b4a };
const juce::Colour stripe { 0xff8c2f1f };   // oxblood accent line
const juce::Colour header { 0xff2b2a28 };   // dark grey header
const juce::Colour headerHi { 0xff3a3936 };
const juce::Colour headerText { 0xffe9dcc0 };
// wood
const juce::Colour woodDark { 0xff3b2214 };
const juce::Colour woodMid { 0xff5e3720 };
const juce::Colour woodLight { 0xff7d4c2c };
// bakelite / chrome / lamps
const juce::Colour bakelite { 0xff1e1714 };
const juce::Colour bakeliteHi { 0xff4a3a30 };
const juce::Colour chrome { 0xffd8d8d4 };
const juce::Colour chromeDark { 0xff6f706c };
const juce::Colour amber { 0xffffa53a };
const juce::Colour amberDim { 0xff5a3410 };
const juce::Colour tapeGlass { 0xfff6d79a };
const juce::Colour tapeGlassDim { 0xffc9a66b };
// test equipment (Learn / Timbre Lab)
const juce::Colour scopeBg { 0xff07160d };
const juce::Colour phosphor { 0xff5cff9a };
const juce::Colour phosphorDim { 0xff1d6a3e };
const juce::Colour phosphorAlt { 0xffffd26a };
const juce::Colour equipment { 0xff4b4f4a };
const juce::Colour equipmentDark { 0xff2f322e };

/** Embedded fonts (loaded once). */
juce::Font scriptFont (float height);
juce::Font labelFont (float height);
juce::Font monoFont (float height);
} // namespace mellonie::theme
