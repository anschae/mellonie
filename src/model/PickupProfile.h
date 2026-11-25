#pragma once
// Pickup Profile: the measured colouration of guitar + pickup + cable, captured
// by Pickup Learn (long-term average spectrum while strumming, plus the noise
// floor and mains hum while silent). Stored per instance in the plugin state
// and in a global library (JSON). Trivially copyable for the audio thread.

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace mellonie
{
struct PickupProfile
{
    static constexpr int kPoints = 55;      // 30 Hz .. 16 kHz in 1/6 octaves
    static constexpr float kLowHz = 30.0f;
    static constexpr int kSchema = 1;

    static float pointHz (int i) noexcept { return kLowHz * std::exp2 ((float) i / 6.0f); }

    char name[48] {};
    bool valid = false;           // false = no profile (adaptive whitening)
    std::array<float, kPoints> curveDb {};    // long-term average spectrum, normalised (0 dB mean 300 Hz-3 kHz)
    std::array<float, kPoints> noisePsdDb {}; // noise floor PSD in dB re 1/Hz (full scale = 0 dB); -200 = unknown
    float noiseRmsDb = -90.0f;    // broadband noise RMS (dBFS)
    float humHz = 0.0f;           // 0 = none detected, else 50 / 60
    float peakDb = -12.0f;        // input peak while strumming (dBFS)
    float rmsDb = -30.0f;         // input RMS while strumming (dBFS)
    bool hasNoise = false;

    void setName (const juce::String& n) noexcept
    {
        std::strncpy (name, n.toRawUTF8(), sizeof (name) - 1);
        name[sizeof (name) - 1] = 0;
    }
    /** Interpolated curve value at hz (dB). */
    float curveAt (float hz) const noexcept { return interp (curveDb, hz); }
    float noiseAt (float hz) const noexcept { return interp (noisePsdDb, hz); }

    /** Suggested input gain (dB) so strumming peaks reach about -12 dBFS. */
    float suggestedGainDb() const noexcept { return std::fmax (-24.0f, std::fmin (24.0f, -12.0f - peakDb)); }

private:
    static float interp (const std::array<float, kPoints>& a, float hz) noexcept
    {
        const float pos = 6.0f * std::log2 (std::fmax (hz, 1.0f) / kLowHz);
        if (pos <= 0.0f) return a[0];
        if (pos >= (float) (kPoints - 1)) return a[kPoints - 1];
        const int i = (int) pos;
        const float t = pos - (float) i;
        return a[(size_t) i] + t * (a[(size_t) i + 1] - a[(size_t) i]);
    }
};

namespace pickups
{
juce::String toJson (const PickupProfile& p);
bool fromJson (const juce::String& json, PickupProfile& out, juce::String* error = nullptr);

/** Built-in generic profiles ("Generic", "Neck Humbucker", ...). */
const std::vector<PickupProfile>& builtIns();

juce::File libraryFolder();
std::vector<PickupProfile> loadLibrary();
juce::File saveToLibrary (const PickupProfile& p);
bool deleteFromLibrary (const juce::String& name);

/** Normalises a raw dB curve to 0 dB mean between 300 Hz and 3 kHz. */
void normalise (std::array<float, PickupProfile::kPoints>& db);
} // namespace pickups
} // namespace mellonie
