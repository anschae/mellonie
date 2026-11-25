#pragma once
// JSON <-> SoundData, the factory sound list (embedded BinaryData), the user
// sound library on disk and the factory bank table.

#include <juce_core/juce_core.h>
#include <vector>
#include "model/SoundData.h"

namespace mellonie
{
namespace sounds
{
/** Parses a sound profile JSON (factory or user). Returns false on errors (message in `error`). */
bool fromJson (const juce::String& json, SoundData& out, juce::String* error = nullptr);
bool fromVar (const juce::var& v, SoundData& out, juce::String* error = nullptr);
juce::var toVar (const SoundData& s);
juce::String toJson (const SoundData& s);

/** Factory sounds in fixed order (index = factory sound index). Parsed once. */
const std::vector<SoundData>& factory();
int factoryIndexOf (const juce::String& id); // -1 if unknown

/** Factory bank table: bank index -> factory sound indices for tracks A, B, C. */
std::array<int, 3> bankSounds (int bank);

/** User sound library folder (~/Library/Application Support/anschae/Mellonie/Sounds or %APPDATA%). */
juce::File userFolder();
/** All user sounds on disk (sorted by name). */
std::vector<SoundData> loadUserSounds();
/** Writes a user sound to the library; returns the file. */
juce::File saveUserSound (const SoundData& s);
bool deleteUserSound (const juce::String& id);

/** A fresh, unique id for a user sound named `name`. */
juce::String makeUserId (const juce::String& name);
} // namespace sounds
} // namespace mellonie
