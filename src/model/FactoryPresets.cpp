#include "model/FactoryPresets.h"
#include "PluginProcessor.h"
#include "model/SoundProfile.h"

#include <array>
#include <initializer_list>

namespace mellonie
{
// Values are real parameter values (choice = index, bool = 0/1). Parameters not
// listed keep their defaults. Banks: 0 Flute/Violins/Cello, 1 Mixed/Boys/Female Choir,
// 2 Trombone/Horn/Trumpet, 3 Oboe/Clarinet/Alto Sax, 4 3 Violins/Cello/Flute,
// 5 Male/Mixed/Female Choir, 6 Flute/3 Violins/Mixed Choir, 7 Custom.
// Station: 0 = A, 1 = B, 2 = C (fractions blend). No song or band names!
// clang-format off
namespace
{
// One call per preset instead of one huge brace-initialised vector: the
// MSVC of the GitHub runner (VS 18) crashes on the big aggregate initialiser.
void add (std::vector<FactoryPreset>& p, const char* name, const char* category,
          std::initializer_list<PresetValue> values, std::array<const char*, 3> custom = { nullptr, nullptr, nullptr })
{
    FactoryPreset f;
    f.name = name;
    f.category = category;
    f.values.assign (values.begin(), values.end());
    for (size_t i = 0; i < 3; ++i)
        f.custom[i] = custom[i];
    p.push_back (std::move (f));
}

std::vector<FactoryPreset> makePresets()
{
    std::vector<FactoryPreset> p;
    p.reserve (64);
    add (p, "Init", "Basic", {});

    // ------------------------------------------------------------ flutes
    add (p, "Psychedelic Flutes", "Flutes", { { "bank", 0 }, { "station", 0 }, { "vibDepth", 1.2f }, { "chiffAmt", 1.3f }, { "wowDepth", 0.4f }, { "age", 0.25f }, { "rvMix", 0.22f } });
    add (p, "Breathy Lullaby Flute", "Flutes", { { "bank", 0 }, { "station", 0 }, { "noiseAmt", 1.6f }, { "attack", 1.6f }, { "tone", 8000 }, { "decay", 5 }, { "rvMix", 0.3f } });
    add (p, "Garden Flute", "Flutes", { { "bank", 6 }, { "station", 0 }, { "speed", -20 }, { "wowDepth", 0.5f }, { "flutter", 0.25f }, { "age", 0.35f }, { "rvMix", 0.2f } });
    add (p, "Hollow Flute Octaves", "Flutes", { { "bank", 0 }, { "station", 0 }, { "octUp", 0.35f }, { "sharpen", 1.4f }, { "rvMix", 0.25f } });
    add (p, "Flute Over Strings", "Flutes", { { "bank", 0 }, { "station", 0.5f }, { "ensAmt", 0.8f }, { "rvMix", 0.25f } });

    // ------------------------------------------------------------ strings
    add (p, "Prog Strings", "Strings", { { "bank", 0 }, { "station", 1 }, { "ensAmt", 0.85f }, { "decay", 6 }, { "rvMix", 0.25f } });
    add (p, "Chamber Trio", "Strings", { { "bank", 4 }, { "station", 0 }, { "ensAmt", 0.7f }, { "rvType", 0 }, { "rvMix", 0.18f } });
    add (p, "Cello Lament", "Strings", { { "bank", 0 }, { "station", 2 }, { "octDown", 0.2f }, { "attack", 1.5f }, { "decay", 8 }, { "rvMix", 0.25f } });
    add (p, "Velvet Section", "Strings", { { "bank", 0 }, { "station", 1 }, { "tilt", -0.3f }, { "tone", 7000 }, { "attack", 2.0f }, { "sustLevel", 1.1f }, { "rvMix", 0.22f } });
    add (p, "Strings And Cello", "Strings", { { "bank", 0 }, { "station", 1.5f }, { "decay", 5 }, { "rvMix", 0.22f } });
    add (p, "Frozen String Pad", "Strings", { { "bank", 0 }, { "station", 1 }, { "hold", 1 }, { "decay", 30 }, { "attack", 3.0f }, { "rvMix", 0.35f }, { "rvDecay", 3.0f } });

    // ------------------------------------------------------------ choirs
    add (p, "Gothic Choir", "Choirs", { { "bank", 5 }, { "station", 1 }, { "octDown", 0.25f }, { "rvMix", 0.4f }, { "rvDecay", 4 }, { "rvSize", 0.8f } });
    add (p, "Ethereal Aah", "Choirs", { { "bank", 1 }, { "station", 0 }, { "ensAmt", 0.9f }, { "attack", 2.0f }, { "rvMix", 0.35f } });
    add (p, "Angelic Boys", "Choirs", { { "bank", 1 }, { "station", 1 }, { "octUp", 0.25f }, { "rvMix", 0.35f }, { "rvDecay", 3 } });
    add (p, "Monks At Dusk", "Choirs", { { "bank", 5 }, { "station", 0 }, { "octDown", 0.3f }, { "tilt", -0.2f }, { "rvMix", 0.35f }, { "rvDecay", 3.5f } });
    add (p, "Female Choir Air", "Choirs", { { "bank", 1 }, { "station", 2 }, { "noiseAmt", 1.4f }, { "rvMix", 0.3f } });
    add (p, "Choir Octave Shimmer", "Choirs", { { "bank", 1 }, { "station", 0 }, { "octUp", 0.4f }, { "octFifth", 0.15f }, { "rvMix", 0.45f }, { "rvDecay", 5 }, { "rvSize", 0.9f } });

    // ------------------------------------------------------------ brass
    add (p, "Funeral Brass", "Brass", { { "bank", 2 }, { "station", 0.5f }, { "tilt", -0.2f }, { "attack", 1.4f }, { "speed", -15 }, { "rvMix", 0.3f }, { "rvDecay", 2.5f } });
    add (p, "Bright Trumpet Line", "Brass", { { "bank", 2 }, { "station", 2 }, { "dynBright", 1.3f }, { "rvMix", 0.15f } });
    add (p, "Distant Horns", "Brass", { { "bank", 2 }, { "station", 1 }, { "tone", 5000 }, { "rvMix", 0.4f }, { "rvSize", 0.8f } });
    add (p, "Brass Fanfare", "Brass", { { "bank", 2 }, { "station", 1.5f }, { "ensVoices", 3 }, { "ensAmt", 0.6f }, { "rvMix", 0.2f } });

    // ------------------------------------------------------------ reeds
    add (p, "Nasal Oboe", "Reeds", { { "bank", 3 }, { "station", 0 }, { "rvMix", 0.15f } });
    add (p, "Woody Clarinet", "Reeds", { { "bank", 3 }, { "station", 1 }, { "rvType", 0 }, { "rvMix", 0.18f } });
    add (p, "Smoky Alto", "Reeds", { { "bank", 3 }, { "station", 2 }, { "noiseAmt", 1.3f }, { "saturation", 0.4f }, { "rvMix", 0.25f } });
    add (p, "Reed Section", "Reeds", { { "bank", 3 }, { "station", 1.5f }, { "ensVoices", 3 }, { "ensAmt", 0.7f }, { "rvMix", 0.2f } });

    // ------------------------------------------------------------ pads & combinations
    add (p, "Flute And Choir", "Pads & Combos", { { "bank", 7 }, { "station", 0.5f }, { "rvMix", 0.3f } }, { "flute", "choir_mixed", "violins" });
    add (p, "Symphonic Wash", "Pads & Combos", { { "bank", 7 }, { "station", 0.8f }, { "ensAmt", 0.9f }, { "decay", 10 }, { "rvMix", 0.4f }, { "rvDecay", 3.5f } }, { "violins", "choir_mixed", "french_horn" });
    add (p, "Endless Pad", "Pads & Combos", { { "bank", 1 }, { "station", 0 }, { "hold", 1 }, { "decay", 30 }, { "attack", 4 }, { "rvMix", 0.45f }, { "rvDecay", 4 } });
    add (p, "Low Octave Drone", "Pads & Combos", { { "bank", 0 }, { "station", 2 }, { "octDown", 0.6f }, { "decay", 30 }, { "rvMix", 0.3f } });

    // ------------------------------------------------------------ worn & creative
    add (p, "Worn Out Tapes", "Worn & Creative", { { "bank", 0 }, { "station", 0 }, { "age", 0.85f }, { "hiss", 0.3f }, { "motor", 0.2f }, { "wowDepth", 0.6f }, { "flutter", 0.45f }, { "rvMix", 0.2f } });
    add (p, "Melting Tape", "Worn & Creative", { { "bank", 0 }, { "station", 1 }, { "wowDepth", 0.9f }, { "wowRate", 0.4f }, { "drift", 0.8f }, { "speed", -40 }, { "age", 0.5f }, { "rvMix", 0.25f } });
    add (p, "Haunted Nursery", "Worn & Creative", { { "bank", 1 }, { "station", 1 }, { "age", 0.6f }, { "hiss", 0.25f }, { "clunk", 0.3f }, { "speed", 25 }, { "rvMix", 0.4f } });
    add (p, "Clunky Old Machine", "Worn & Creative", { { "bank", 0 }, { "station", 0 }, { "clunk", 0.6f }, { "motor", 0.3f }, { "hiss", 0.2f }, { "humLevel", 0.1f }, { "padSoft", 0.6f } });
    add (p, "Spectral Freeze Choir", "Worn & Creative", { { "bank", 5 }, { "station", 2 }, { "hold", 1 }, { "octUp", 0.3f }, { "sharpen", 1.8f }, { "rvMix", 0.5f }, { "rvDecay", 5 } });

    // ------------------------------------------------------------ vintage effects (v0.2.0)
    add (p, "Phased Strings", "Vintage FX", { { "bank", 0 }, { "station", 1 }, { "phOn", 1 }, { "phRate", 0.15f }, { "phDepth", 0.8f }, { "phFeedback", 0.45f }, { "rvMix", 0.25f } });
    add (p, "Echo Flutes", "Vintage FX", { { "bank", 0 }, { "station", 0 }, { "echoOn", 1 }, { "echoHeads", 3 }, { "echoSync", 4 }, { "echoRepeat", 0.45f }, { "echoMix", 0.3f }, { "rvMix", 0.2f } });
    add (p, "Rotary Choir", "Vintage FX", { { "bank", 1 }, { "station", 0 }, { "rotOn", 1 }, { "rotSpeed", 0 }, { "rotDrive", 0.3f }, { "rvMix", 0.2f } });
    add (p, "Warm Tube Cello", "Vintage FX", { { "bank", 0 }, { "station", 2 }, { "tubeOn", 1 }, { "tubeDrive", 0.55f }, { "tubeWarmth", 0.7f }, { "eqOn", 1 }, { "eqLowBoost", 3 }, { "eqLowAtten", 2 }, { "rvMix", 0.2f } });
    add (p, "Ping-Pong Brass", "Vintage FX", { { "bank", 2 }, { "station", 2 }, { "echoOn", 1 }, { "echoPing", 1 }, { "echoSync", 6 }, { "echoRepeat", 0.5f }, { "echoMix", 0.3f }, { "rvMix", 0.15f } });
    add (p, "Tremolo Lullaby", "Vintage FX", { { "bank", 0 }, { "station", 0 }, { "trOn", 1 }, { "trRate", 4 }, { "trDepth", 0.55f }, { "rvType", 2 }, { "rvMix", 0.3f } });
    add (p, "Spring Tank Sax", "Vintage FX", { { "bank", 3 }, { "station", 2 }, { "tubeOn", 1 }, { "tubeDrive", 0.4f }, { "rvType", 2 }, { "rvMix", 0.35f }, { "rvDecay", 2.2f } });
    add (p, "Console Strings", "Vintage FX", { { "bank", 0 }, { "station", 1 }, { "eqOn", 1 }, { "eqLowBoost", 4 }, { "eqLowAtten", 3 }, { "eqHigh", 2 }, { "eqAir", 3 }, { "compOn", 1 }, { "compPeak", 0.5f }, { "compGain", 4 }, { "rvMix", 0.2f } });
    add (p, "Dub Echo Choir", "Vintage FX", { { "bank", 5 }, { "station", 1 }, { "echoOn", 1 }, { "echoHeads", 6 }, { "echoRepeat", 0.85f }, { "echoMix", 0.35f }, { "echoTone", -0.5f }, { "echoWow", 0.5f }, { "rvMix", 0.25f } });
    add (p, "Fast Rotary Brass", "Vintage FX", { { "bank", 2 }, { "station", 0 }, { "rotOn", 1 }, { "rotSpeed", 1 }, { "rotDrive", 0.5f }, { "rvMix", 0.15f } });
    add (p, "Kaleidoscope Wash", "Vintage FX", { { "bank", 7 }, { "station", 0.7f }, { "phOn", 1 }, { "phRate", 0.1f }, { "echoOn", 1 }, { "echoPing", 1 }, { "echoSync", 5 }, { "echoRepeat", 0.55f }, { "tubeOn", 1 }, { "tubeDrive", 0.25f }, { "rvMix", 0.4f }, { "rvDecay", 3.5f } }, { "flute", "choir_mixed", "violins" });
    return p;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = makePresets();
    return presets;
}
// clang-format on

void applyFactoryPreset (MellonieProcessor& proc, const FactoryPreset& preset)
{
    proc.resetToDefaults();
    for (const auto& v : preset.values)
    {
        const int idx = indexOf (v.id);
        jassert (idx >= 0); // typo in a preset
        if (idx >= 0)
            proc.setParam (idx, v.value);
    }
    for (int t = 0; t < 3; ++t)
        if (preset.custom[t] != nullptr)
        {
            const int fi = sounds::factoryIndexOf (preset.custom[t]);
            jassert (fi >= 0);
            if (fi >= 0)
                proc.setCustomSound (t, sounds::factory()[(size_t) fi]);
        }
}
} // namespace mellonie
