#include "params/Params.h"
#include <unordered_map>

namespace mellonie
{
const std::array<ParamSpec, pid::count> kSpecs = { {
#define ML_X(id, name, kind, mn, mx, def, curve, unit, section, choices, tip) \
    ParamSpec { #id, name, Kind::kind, mn, mx, def, Curve::curve, unit, Section::section, ChoiceList::choices, tip },
    MELLONIE_PARAMS (ML_X)
#undef ML_X
} };

double noteSyncBeats (int index) noexcept
{
    static const double beats[] = { 0.0, 0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0 };
    return (index > 0 && index < (int) std::size (beats)) ? beats[index] : 0.0;
}

int indexOf (const juce::String& id)
{
    static const auto map = []
    {
        std::unordered_map<juce::String, int> m;
        for (int i = 0; i < pid::count; ++i)
            m[kSpecs[(size_t) i].id] = i;
        return m;
    }();
    auto it = map.find (id);
    return it == map.end() ? -1 : it->second;
}

const juce::StringArray& choicesFor (ChoiceList list)
{
    // Append-only lists (stored by index in projects and presets).
    static const juce::StringArray empty;
    static const juce::StringArray mode { "Low Latency", "High Quality" };
    static const juce::StringArray bank { "Flute / Violins / Cello",
                                          "Mixed / Boys / Female Choir",
                                          "Trombone / Horn / Trumpet",
                                          "Oboe / Clarinet / Alto Sax",
                                          "3 Violins / Cello / Flute",
                                          "Male / Mixed / Female Choir",
                                          "Flute / 3 Violins / Choir",
                                          "Custom" }; // index kCustomBank; new factory banks go AFTER this entry
    static const juce::StringArray inputCh { "Sum L+R", "Left", "Right" };
    static const juce::StringArray humFilter { "Off", "Auto", "50 Hz", "60 Hz" };
    static const juce::StringArray sustMode { "Natural", "Sustain" };
    static const juce::StringArray humFreq { "50 Hz", "60 Hz" };
    static const juce::StringArray rvType { "Room", "Plate", "Spring" };
    static const juce::StringArray eqLowFreq { "30 Hz", "60 Hz", "100 Hz" };
    static const juce::StringArray phStages { "4 Stages", "6 Stages" };
    static const juce::StringArray noteSync { "Free", "1/16", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2" };
    static const juce::StringArray rotSpeed { "Slow", "Fast" };
    static const juce::StringArray echoHeads { "1", "2", "3", "1+2", "2+3", "1+3", "1+2+3" };
    static const juce::StringArray fxRoute { "Master", "Mello only", "Amp only" };
    static const juce::StringArray namSize { "Full", "Lite" };
    switch (list)
    {
        case ChoiceList::mode: return mode;
        case ChoiceList::bank: return bank;
        case ChoiceList::inputCh: return inputCh;
        case ChoiceList::humFilter: return humFilter;
        case ChoiceList::sustMode: return sustMode;
        case ChoiceList::humFreq: return humFreq;
        case ChoiceList::rvType: return rvType;
        case ChoiceList::eqLowFreq: return eqLowFreq;
        case ChoiceList::phStages: return phStages;
        case ChoiceList::noteSync: return noteSync;
        case ChoiceList::rotSpeed: return rotSpeed;
        case ChoiceList::echoHeads: return echoHeads;
        case ChoiceList::fxRoute: return fxRoute;
        case ChoiceList::namSize: return namSize;
        case ChoiceList::none: break;
    }
    return empty;
}

const char* sectionName (Section s)
{
    switch (s)
    {
        case Section::global:   return "Main";
        case Section::input:    return "Input & Detection";
        case Section::pickup:   return "Pickup";
        case Section::tone:     return "Tone Shaping";
        case Section::sustain:  return "Sustain";
        case Section::octave:   return "Octave Layers";
        case Section::ensemble: return "Ensemble";
        case Section::tape:     return "Tape Machine";
        case Section::noises:   return "Tape Noises";
        case Section::output:   return "Output & Reverb";
        case Section::tube:     return "Tube Drive";
        case Section::console:  return "Console";
        case Section::phaser:   return "Phaser";
        case Section::tremolo:  return "Tremolo";
        case Section::rotary:   return "Rotary";
        case Section::echo:     return "Tape Echo";
        case Section::amp:      return "Amp Path";
        case Section::count:    break;
    }
    return "";
}

// ---------------------------------------------------------------------------
juce::String formatValue (int index, float v, int maxLen)
{
    const auto& s = spec (index);
    const juce::String unit (s.unit);
    juce::String t;
    if (s.kind == Kind::B)
        return v >= 0.5f ? "On" : "Off";
    if (s.kind == Kind::C)
        return choicesFor (s.choices)[juce::roundToInt (v)].substring (0, juce::jmax (maxLen, 4));

    if (index == pid::station)
    {
        static const char* names[] = { "A", "B", "C" };
        const int k = juce::jlimit (0, 1, (int) std::floor (v));
        const float f = v - (float) k;
        if (v >= 1.995f) return "C";
        if (f < 0.02f) return names[k];
        if (f > 0.98f) return names[k + 1];
        if (std::abs (f - 0.5f) < 0.02f)
            return juce::String (names[k]) + "/" + names[k + 1];
        return juce::String (names[k]) + "/" + names[k + 1] + " " + juce::String (juce::roundToInt (f * 100.0f)) + "%";
    }
    if (index == pid::ampMix)
    {
        const int a = juce::roundToInt (v * 100.0f);
        if (a == 0) return "Mello";
        if (a == 100) return "Amp";
        return "M " + juce::String (100 - a) + " / A " + juce::String (a);
    }
    if (index == pid::decay && decayIsInfinite (v))
        return juce::CharPointer_UTF8 ("\xe2\x88\x9e");
    if (index == pid::ensVoices && v < 0.5f)
        return "Sound";
    if (index == pid::tilt || index == pid::formant || index == pid::speed || index == pid::echoTone)
    {
        if (std::abs (v) < 0.005f)
            return (index == pid::tilt || index == pid::echoTone) ? "0" : "0 " + unit;
    }

    if (unit == "%")
        t = juce::String (juce::roundToInt (v * 100.0f)) + " %";
    else if (unit == "x")
        t = juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) + juce::String (v, 2);
    else if (unit == "Hz")
        t = v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                         : juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
    else if (unit == "ms")
        t = v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10.0f ? 1 : 0) + " ms";
    else if (unit == "s")
        t = juce::String (v, v < 10.0f ? 2 : 1) + " s";
    else if (unit == "dB" || unit == "st" || unit == "ct")
        t = (v > 0.0f ? "+" : "") + juce::String (v, 1) + " " + unit;
    else if (s.kind == Kind::I)
        t = juce::String (juce::roundToInt (v));
    else if (unit.isNotEmpty())
        t = juce::String (v, 2) + " " + unit;
    else
        t = (v > 0.0f ? "+" : "") + juce::String (v, 2);
    return t.substring (0, maxLen);
}

static float parseValue (int index, const juce::String& text)
{
    const auto& s = spec (index);
    auto tx = text.trim();
    if (index == pid::decay && (tx.startsWith (juce::CharPointer_UTF8 ("\xe2\x88\x9e")) || tx.startsWithIgnoreCase ("inf")))
        return s.max;
    if (index == pid::ampMix)
    {
        if (tx.startsWithIgnoreCase ("mello")) return 0.0f;
        if (tx.startsWithIgnoreCase ("amp")) return 1.0f;
        if (tx.containsChar ('A'))
            return juce::jlimit (0.0f, 1.0f, tx.fromLastOccurrenceOf ("A", false, false).retainCharacters ("0123456789.").getFloatValue() * 0.01f);
    }
    if (index == pid::ensVoices && tx.startsWithIgnoreCase ("sound"))
        return 0.0f;
    if (index == pid::station)
    {
        if (tx.equalsIgnoreCase ("A")) return 0.0f;
        if (tx.equalsIgnoreCase ("B")) return 1.0f;
        if (tx.equalsIgnoreCase ("C")) return 2.0f;
    }
    if (tx.startsWith (juce::CharPointer_UTF8 ("\xc3\x97")))
        tx = tx.substring (1);
    float v = tx.retainCharacters ("0123456789.-+").getFloatValue();
    const juce::String unit (s.unit);
    if (unit == "%")
        v *= 0.01f;
    else if (unit == "Hz" && tx.containsIgnoreCase ("k"))
        v *= 1000.0f;
    else if (unit == "ms" && tx.endsWithIgnoreCase (" s"))
        v *= 1000.0f;
    return juce::jlimit (s.min, s.max, v);
}

// ---------------------------------------------------------------------------
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < pid::count; ++i)
    {
        const auto& s = kSpecs[(size_t) i];
        const juce::ParameterID id { s.id, 1 };
        switch (s.kind)
        {
            case Kind::F:
            case Kind::I:
            {
                const ParamSpec* sp = &s;
                juce::NormalisableRange<float> range (
                    s.min, s.max,
                    [sp] (float, float, float n) { return sp->fromNorm (n); },
                    [sp] (float, float, float v) { return sp->toNorm (v); },
                    [sp] (float, float, float v)
                    {
                        v = juce::jlimit (sp->min, sp->max, v);
                        return sp->kind == Kind::I ? std::round (v) : v;
                    });
                if (s.kind == Kind::I)
                    range.interval = 1.0f;
                auto attrs = juce::AudioParameterFloatAttributes()
                                 .withStringFromValueFunction ([i] (float v, int len) { return formatValue (i, v, len > 0 ? len : 16); })
                                 .withValueFromStringFunction ([i] (const juce::String& t) { return parseValue (i, t); });
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, s.name, range, s.def, attrs));
                break;
            }
            case Kind::B:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, s.name, s.def >= 0.5f));
                break;
            case Kind::C:
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, s.name, choicesFor (s.choices), juce::roundToInt (s.def)));
                break;
        }
    }
    return layout;
}
} // namespace mellonie
