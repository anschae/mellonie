#pragma once
// Built-in presets, defined in code as differences to the parameter defaults.

#include <vector>

namespace mellonie
{
class MellonieProcessor;

struct PresetValue
{
    const char* id;
    float value; // real value (choice = index, bool = 0/1)
};

struct FactoryPreset
{
    const char* name;
    const char* category;
    std::vector<PresetValue> values;
    const char* custom[3] = { nullptr, nullptr, nullptr }; // optional: factory sound ids for the Custom bank
};

const std::vector<FactoryPreset>& factoryPresets();

/** Resets to defaults and applies the preset (message thread). */
void applyFactoryPreset (MellonieProcessor& proc, const FactoryPreset& preset);
} // namespace mellonie
