#pragma once
// Synthetic clean-guitar test signals (Karplus-Strong plucked strings) for the
// offline render harness and the unit tests: single notes across a 7-string
// range (incl. low B), open chords, arpeggios, palm-muted stops, volume swells.
// Note frequencies are used only to SYNTHESISE the test guitar.

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

namespace mellonie::testsig
{
struct Pluck
{
    double start = 0.0;    // s
    double hz = 110.0;
    float amp = 0.3f;
    double muteAt = -1.0;  // s (absolute), < 0 = rings out
    double swellMs = 0.0;  // > 0: volume swell (no pick attack audible)
    double decay = 0.996;  // loop gain per period (lower = shorter)
};

/** Renders plucks into a mono buffer. Deterministic (fixed seed). */
inline void render (juce::AudioBuffer<float>& out, double sr, const std::vector<Pluck>& plucks)
{
    out.clear();
    uint32_t seed = 0x1234567u;
    auto rnd = [&seed]
    {
        seed = seed * 1664525u + 1013904223u;
        return (float) ((seed >> 8) & 0xFFFF) / 32768.0f - 1.0f;
    };
    for (const auto& p : plucks)
    {
        const int start = (int) (p.start * sr);
        const double period = sr / p.hz;
        const int len = std::max (2, (int) period);
        std::vector<float> line ((size_t) len + 2, 0.0f);
        // excitation: filtered noise burst (pick) -> brighter for higher amplitude
        float lp = 0.0f;
        for (int i = 0; i < len; ++i)
        {
            lp += 0.5f * (rnd() - lp);
            line[(size_t) i] = lp * p.amp * 2.0f;
        }
        int pos = 0;
        const int muteSample = p.muteAt > 0.0 ? (int) (p.muteAt * sr) : -1;
        double loopGain = std::pow (p.decay, 1.0);
        float hp = 0.0f, hpx = 0.0f;
        for (int n = start; n < out.getNumSamples(); ++n)
        {
            if (muteSample > 0 && n >= muteSample)
                loopGain = 0.60; // palm mute: dies within a few periods
            const int i0 = pos, i1 = (pos + 1) % len;
            const float a = line[(size_t) i0], b = line[(size_t) i1];
            float y = (float) (loopGain * 0.5 * (a + b));
            line[(size_t) i0] = y;
            pos = i1;
            // pickup: a little high-pass (DC) and the plucked value
            hp = 0.995f * (hp + a - hpx);
            hpx = a;
            float s = hp;
            if (p.swellMs > 0.0)
            {
                const double t = (n - start) / sr * 1000.0;
                s *= (float) std::min (1.0, std::pow (t / p.swellMs, 2.0));
            }
            out.addSample (0, n, s);
            if (muteSample > 0 && n > muteSample + (int) (0.2 * sr))
                break;
            if (n - start > (int) (12.0 * sr))
                break;
        }
    }
}

inline double noteHz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

/** Strum (low to high, `spreadMs` between strings). */
inline void strum (std::vector<Pluck>& v, double t, std::initializer_list<int> midiNotes, float amp, double muteAt = -1.0,
                   double spreadMs = 15.0, double swellMs = 0.0)
{
    int k = 0;
    for (int m : midiNotes)
    {
        Pluck p;
        p.start = t + k++ * spreadMs * 0.001;
        p.hz = noteHz (m);
        p.amp = amp;
        p.muteAt = muteAt;
        p.swellMs = swellMs;
        v.push_back (p);
    }
}

struct Signal
{
    const char* name;
    double seconds;
    std::vector<Pluck> plucks;
};

/** The standard test set. */
inline std::vector<Signal> standardSet()
{
    std::vector<Signal> s;
    {
        Signal x { "notes", 13.0, {} };
        const int notes[] = { 35, 40, 45, 50, 55, 59, 64, 76 }; // B1 E2 A2 D3 G3 B3 E4 E5
        for (int i = 0; i < 8; ++i)
            x.plucks.push_back ({ 0.2 + i * 1.5, noteHz (notes[i]), 0.35f });
        s.push_back (x);
    }
    {
        Signal x { "chords", 10.0, {} };
        strum (x.plucks, 0.2, { 40, 47, 52, 56, 59, 64 }, 0.25f);      // E
        strum (x.plucks, 3.4, { 45, 52, 57, 60, 64 }, 0.25f);          // Am
        strum (x.plucks, 6.6, { 43, 47, 50, 55, 59, 67 }, 0.25f);      // G
        s.push_back (x);
    }
    {
        Signal x { "arpeggio", 6.0, {} };
        const int notes[] = { 48, 52, 55, 60, 64, 60, 55, 52, 45, 52, 57, 60, 64, 60, 57, 52 };
        for (int i = 0; i < 16; ++i)
            x.plucks.push_back ({ 0.2 + i * 0.25, noteHz (notes[i]), 0.3f });
        s.push_back (x);
    }
    {
        Signal x { "palm_mute_stops", 8.0, {} };
        for (int i = 0; i < 3; ++i)
        {
            const double t = 0.2 + i * 2.5;
            strum (x.plucks, t, { 40, 47, 52, 56, 59, 64 }, 0.25f, t + 0.9);
        }
        s.push_back (x);
    }
    {
        Signal x { "swells", 9.0, {} };
        strum (x.plucks, 0.3, { 45, 52, 57, 60, 64 }, 0.3f, -1.0, 2.0, 700.0);
        strum (x.plucks, 4.5, { 43, 50, 55, 59, 62 }, 0.3f, -1.0, 2.0, 700.0);
        s.push_back (x);
    }
    return s;
}

inline juce::AudioBuffer<float> make (const Signal& s, double sr)
{
    juce::AudioBuffer<float> b (1, (int) (s.seconds * sr));
    render (b, sr, s.plucks);
    return b;
}
} // namespace mellonie::testsig
