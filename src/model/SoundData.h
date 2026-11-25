#pragma once
// A sound profile ("tape"): the complete, data-driven description of one
// target instrument. Factory sounds (resources/sounds/*.json) and sounds made
// with Timbre Capture use exactly the same schema (see CLAUDE.md "Profile schema").
//
// SoundData is trivially copyable so the audio thread can take a copy through a
// SeqLock without allocating. Parsing / writing JSON lives in SoundProfile.cpp.
//
// The envelope describes the desired OUTPUT spectral envelope of the instrument
// (tilt in dB/octave, low cut, high-frequency cap, resonances). The engine
// subtracts the reference tilt of the compensated guitar (kRefTiltDbPerOct).

#include <array>
#include <cstring>
#include <type_traits>

namespace mellonie
{
/** Average spectral tilt the pickup compensation leaves the guitar with (dB/oct above ~200 Hz). */
constexpr float kRefTiltDbPerOct = -3.0f;

struct Formant
{
    float f = 1000.0f, g = 0.0f, q = 1.0f; // centre Hz, gain dB, Q
};

enum class NoiseType : int { breath = 0, rosin, air, buzz };

struct SoundData
{
    static constexpr int kMaxFormants = 8;
    static constexpr int kMaxCurve = 64;
    static constexpr int kSchema = 1;

    char id[40] {};
    char name[48] {};
    char family[24] {};
    bool user = false; // made with Timbre Capture

    // ---- spectral envelope (output shape)
    float tilt = -6.0f;     // dB per octave
    float lowCut = 80.0f;   // Hz (12 dB/oct)
    float hfCap = 8000.0f;  // Hz (24 dB/oct)
    int numFormants = 0;
    std::array<Formant, kMaxFormants> formants {};

    // ---- partial shaping / dynamics
    float sharpen = 0.4f;   // 0..1 spectral peak sharpening
    float dynBright = 0.2f; // 0..1 level-dependent brightness
    float drive = 0.0f;     // 0..1 gentle waveshaping (level dependent)

    // ---- noise layer
    NoiseType noiseType = NoiseType::breath;
    float noisePartial = 0.05f; // noise "around the partials" level (0..1)
    float noiseBw = 200.0f;     // bandwidth of that noise (Hz)
    float noiseColour = 0.02f;  // coloured noise level (0..1)
    float colourHz = 2500.0f;
    float colourQ = 0.8f;
    float chiff = 0.0f;         // onset chiff level (0..1)
    float chiffHz = 3000.0f;

    // ---- envelope / articulation
    float attackMs = 25.0f;
    float releaseMul = 1.0f;

    // ---- ensemble
    int ensVoices = 1;
    float detune = 6.0f;      // cents
    float vibRate = 5.0f;     // Hz
    float vibDepth = 8.0f;    // cents
    float vibRandom = 0.3f;   // 0..1
    float vibDelayMs = 250.0f;

    // ---- intrinsic octave layers (added to the global knobs)
    float octDown = 0.0f, octUp = 0.0f, octFifth = 0.0f;

    // ---- tape character tweaks
    float tapeHfMul = 1.0f;  // multiplies the tape Tone cutoff
    float tapeWowMul = 1.0f; // multiplies wow/flutter depth

    // ---- level
    float levelTrim = 0.0f; // dB, set by the loudness-matching pass

    // ---- captured envelope curve (display only; the engine uses the fitted formants)
    int numCurve = 0;
    std::array<float, kMaxCurve> curveHz {}, curveDb {};

    void setId (const char* s) noexcept { copyStr (id, sizeof (id), s); }
    void setName (const char* s) noexcept { copyStr (name, sizeof (name), s); }
    void setFamily (const char* s) noexcept { copyStr (family, sizeof (family), s); }

    static void copyStr (char* dst, size_t n, const char* s) noexcept
    {
        std::strncpy (dst, s != nullptr ? s : "", n - 1);
        dst[n - 1] = 0;
    }
};

static_assert (std::is_trivially_copyable_v<SoundData>);
} // namespace mellonie
