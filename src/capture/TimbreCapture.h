#pragma once
// Timbre Capture: builds a user sound profile from audio files the user owns
// (sustained notes or phrases of any instrument). OFFLINE analysis of the
// reference files -- pitch estimation (YIN) is allowed here because it never
// touches the live guitar signal.
//
// Extracted: average spectral envelope of the steady-state portion (true
// envelope by iterative cepstral smoothing, averaged over all files),
// harmonic-to-noise ratio and noise colour, vibrato rate/depth, attack time,
// release character, a suggested ensemble size (amplitude-beating heuristic).
// The envelope is then fitted to the SoundData model (tilt, low cut, HF cap,
// up to 6 resonances) so the low-latency engine can play it.

#include <juce_audio_formats/juce_audio_formats.h>
#include "model/SoundData.h"

namespace mellonie
{
class TimbreCapture
{
public:
    struct Result
    {
        bool ok = false;
        juce::String message;
        SoundData sound;          // fitted profile (name/id to be set by the caller)
        std::vector<float> hz, db; // measured envelope (display), dB normalised to max 0
        float f0Median = 0.0f;    // Hz (info only)
        float hnrDb = 0.0f;
        int filesUsed = 0;
    };

    /** Analyses the given files (blocking; call from a background thread). */
    static Result analyse (const juce::Array<juce::File>& files, std::function<void (float)> progress = {});

    /** Analyses an in-memory mono signal (used by analyse() and the tests). */
    struct Accum;
    static bool analyseSignal (const float* x, int n, double sr, Accum& acc);
    static Result finish (const Accum& acc);

    /** Fits tilt / low cut / HF cap / resonances to an output envelope curve. */
    static void fitEnvelope (const std::vector<float>& hz, const std::vector<float>& db, SoundData& s);

    struct Accum
    {
        static constexpr int kGrid = 64;
        std::array<double, kGrid> envSum {};
        int envFrames = 0;
        double harm = 0, noise = 0, noiseCentroidNum = 0, noiseCentroidDen = 0;
        std::vector<float> f0s;
        std::vector<float> vibRates, vibDepths, attacks, releases;
        double beat = 0;
        int beatCount = 0;
        int files = 0;
    };
    static float gridHz (int i) noexcept { return 40.0f * std::pow (400.0f, (float) i / (Accum::kGrid - 1)); } // 40 Hz .. 16 kHz
};
} // namespace mellonie
