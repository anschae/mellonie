#pragma once
// Analysis of the conditioned guitar signal -- detects THAT something was
// played, never WHAT (no pitch detection):
//   * per-band onset detector (5 bands): envelope rise (fast vs. slow envelope)
//     AND a fast rise rate (> x dB within 6 ms: the pick attack; slow swells and
//     beating of ringing strings do not trigger). The pick noise reaches the top
//     band on every pick, so arpeggios on ringing strings are detected there.
//     The main STFT adds a spectral-flux confirmation per band for the sustain
//     engine (SpectralCore), where the frequency resolution is good enough.
//   * volume-swell detector (slow rise, no transient) -> soft onset
//   * choke / mute detector ("key release"): fast level drop per band
// Results are reported per chunk as an Events bitmask struct.

#include <cstdint>
#include "dsp/Biquad.h"

namespace mellonie::dsp
{
constexpr int kBands = 5;
/** Band centres (detection filters) and band edges (STFT bin mapping). */
constexpr float kBandCentre[kBands] = { 110.0f, 300.0f, 780.0f, 1900.0f, 4800.0f };
constexpr float kBandEdge[kBands - 1] = { 200.0f, 500.0f, 1200.0f, 3000.0f };

inline int bandOfHz (float hz) noexcept
{
    int b = 0;
    while (b < kBands - 1 && hz >= kBandEdge[b])
        ++b;
    return b;
}

struct Events
{
    uint8_t onsetMask = 0; // bands with a new onset (hard or swell)
    uint8_t muteMask = 0;  // bands to release
    bool onset = false;    // broadband hard onset
    bool swell = false;    // broadband soft onset
    float strength = 0.0f; // 0..1 (hard onsets)

    void clear() noexcept { *this = Events {}; }
    bool any() const noexcept { return onsetMask != 0 || muteMask != 0 || onset || swell; }
    void merge (const Events& e) noexcept
    {
        onsetMask |= e.onsetMask;
        muteMask = (uint8_t) ((muteMask | e.muteMask) & ~e.onsetMask);
        onset = onset || e.onset;
        swell = swell || e.swell;
        strength = std::max (strength, e.strength);
    }
};

class Analysis
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (int b = 0; b < kBands; ++b)
            bp[(size_t) b].setup (kBandCentre[b], 1.1f, sr);
        fAtk = onePoleCoef (0.5f, sr);
        fRel = onePoleCoef (15.0f, sr);
        sAtk = onePoleCoef (25.0f, sr);
        sRel = onePoleCoef (80.0f, sr);
        bbRel = onePoleCoef (250.0f, sr);
        reset();
    }

    void reset() noexcept
    {
        for (int b = 0; b < kBands; ++b)
        {
            auto& s = band[(size_t) b];
            s = BandState {};
            bp[(size_t) b].reset();
        }
        bbHist.fill (-120.0f);
        bbPos = 0;
        sinceHardOnset = 1.0e6f;
        sinceSwell = 1.0e6f;
        sinceBroadband = 1.0e6f;
        bbSlow = 0.0f;
    }

    struct Settings
    {
        float onsetSens = 0.5f;
        float muteSens = 0.5f;
        bool swell = true;
        bool mute = true;
        float floorDb = -80.0f; // learned noise floor (dBFS) or -120 when unknown
    };

    /** Processes one chunk of the conditioned input and returns its events. */
    Events process (const float* x, int n, const Settings& st) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = x[i];
            for (int b = 0; b < kBands; ++b)
            {
                auto& s = band[(size_t) b];
                const float a = std::abs (bp[(size_t) b].bp (v));
                s.fast = a > s.fast ? a + (s.fast - a) * fAtk : a + (s.fast - a) * fRel;
                s.slow = a > s.slow ? a + (s.slow - a) * sAtk : a + (s.slow - a) * sRel;
            }
            const float av = std::abs (v);
            bbSlow = av > bbSlow ? av + (bbSlow - av) * sAtk : av + (bbSlow - av) * bbRel;
        }

        const float dt = (float) n / (float) sr;
        const float dtMs = dt * 1000.0f;
        Events ev;
        const float onsetThr = 14.0f - 10.0f * st.onsetSens; // dB of rise above the slow envelope
        const float dropThr = 24.0f - 15.0f * st.muteSens;    // dB drop within the window
        const float riseThr = 9.0f - 6.0f * st.onsetSens;     // dB within 6 ms (pick attack)
        constexpr float kHistMs = 2.0f; // history resolution (independent of chunk size / sample rate)
        histTimer += dtMs;
        const bool push = histTimer >= kHistMs;
        if (push)
            histTimer = std::fmod (histTimer, kHistMs);
        const int window = 30; // 60 ms
        int active = 0, muted = 0;

        for (int b = 0; b < kBands; ++b)
        {
            auto& s = band[(size_t) b];
            const float fdb = gainToDb (s.fast + 1.0e-9f);
            const float sdb = gainToDb (s.slow + 1.0e-9f);
            s.accMax = std::max (s.accMax, fdb);
            if (push)
            {
                s.hist[(size_t) s.pos] = s.accMax;
                s.pos = (s.pos + 1) % kHist;
                s.accMax = -200.0f;
            }

            // adaptive floor: follows minima immediately, rises 1 dB/s
            if (sdb < s.floor) s.floor = sdb;
            else s.floor = std::min (-30.0f, s.floor + 1.0f * dt);
            const float floorDb = std::max (s.floor, st.floorDb);

            s.since += dtMs;
            s.sinceMuteCand += dtMs;

            // ---- onset: envelope rise with a fast rise rate (pick attack)
            const float rise6ms = fdb - s.hist[(size_t) ((s.pos - 3 + kHist * 2) % kHist)];
            const bool envOnset = fdb - sdb > onsetThr && rise6ms > riseThr;
            if (s.since > 50.0f && fdb > floorDb + 12.0f && envOnset)
            {
                ev.onsetMask |= (uint8_t) (1u << b);
                ev.strength = std::max (ev.strength, std::clamp ((fdb - sdb - onsetThr) / 12.0f + 0.5f, 0.0f, 1.0f));
                s.since = 0.0f;
                s.candidate = false;
                s.muted = false;
            }

            // ---- mute (fast drop)
            float peak = -200.0f;
            for (int k = 1; k <= window; ++k)
                peak = std::max (peak, s.hist[(size_t) ((s.pos - 1 - k + kHist * 2) % kHist)]);
            if (peak > floorDb + 18.0f)
                ++active;
            if (st.mute)
            {
                if (! s.candidate && ! s.muted && s.since > 120.0f && peak > floorDb + 18.0f && peak - fdb > dropThr)
                {
                    s.candidate = true;
                    s.candPeak = peak;
                    s.sinceMuteCand = 0.0f;
                }
                if (s.candidate && s.sinceMuteCand >= 20.0f)
                {
                    s.candidate = false;
                    if (s.candPeak - fdb > dropThr * 0.8f && s.since > 120.0f)
                    {
                        ev.muteMask |= (uint8_t) (1u << b);
                        s.mutedAgo = 0.0f;
                        s.muted = true;
                    }
                }
            }
            s.mutedAgo += dtMs;
            if (s.mutedAgo < 100.0f)
                ++muted;
        }
        // broadband choke: most of the sounding bands dropped together -> release everything
        if (st.mute && ev.muteMask != 0 && active > 0 && muted * 10 >= active * 6)
        {
            for (int b = 0; b < kBands; ++b)
                if (! band[(size_t) b].muted)
                {
                    ev.muteMask |= (uint8_t) (1u << b);
                    band[(size_t) b].muted = true;
                }
        }
        ev.muteMask = (uint8_t) (ev.muteMask & ~ev.onsetMask);

        // broadband onset: coalesce the band onsets of one strum/pick (40 ms)
        sinceBroadband += dtMs;
        if (ev.onsetMask != 0)
        {
            sinceHardOnset = 0.0f;
            if (sinceBroadband > 40.0f && sinceSwell > 150.0f)
            {
                ev.onset = true;
                sinceBroadband = 0.0f;
            }
        }
        else
            sinceHardOnset += dtMs;

        // ---- volume swell (slow rise without transient)
        const float bdb = gainToDb (bbSlow + 1.0e-9f);
        if (push)
        {
            bbHist[(size_t) bbPos] = bdb;
            bbPos = (bbPos + 1) % kHist;
        }
        if (bdb < bbFloor) bbFloor = bdb;
        else bbFloor = std::min (-30.0f, bbFloor + 1.0f * dt);
        sinceSwell += dtMs;
        if (st.swell && sinceHardOnset > 250.0f && sinceSwell > 500.0f)
        {
            const int back250 = 125, back100 = 50;
            const float d250 = bdb - bbHist[(size_t) ((bbPos - 1 - back250 + kHist * 2) % kHist)];
            const float d100 = bdb - bbHist[(size_t) ((bbPos - 1 - back100 + kHist * 2) % kHist)];
            const float swellThr = 14.0f - 8.0f * st.onsetSens;
            if (d250 > swellThr && d100 > 2.5f && bdb > std::max (bbFloor, st.floorDb) + 12.0f)
            {
                ev.swell = true;
                ev.onset = false;
                ev.onsetMask = (uint8_t) ((1u << kBands) - 1u);
                ev.muteMask = 0;
                sinceSwell = 0.0f;
            }
        }
        return ev;
    }

    /** Broadband slow envelope (linear) -- used by the dynamic stages. */
    float broadbandEnv() const noexcept { return bbSlow; }

private:
    static constexpr int kHist = 256; // 2 ms per entry -> 512 ms

    struct BandState
    {
        float fast = 0, slow = 0;
        float floor = -80.0f;
        float since = 1.0e6f;        // ms since last onset
        float sinceMuteCand = 0.0f;
        float mutedAgo = 1.0e6f;
        bool candidate = false, muted = false;
        float candPeak = 0.0f;
        float accMax = -200.0f;
        std::array<float, kHist> hist {};
        int pos = 0;
        BandState() { hist.fill (-120.0f); }
    };

    double sr = 48000.0;
    std::array<Svf, kBands> bp;
    std::array<BandState, kBands> band;
    float fAtk = 0, fRel = 0, sAtk = 0, sRel = 0, bbRel = 0;
    std::array<float, kHist> bbHist {};
    int bbPos = 0;
    float bbSlow = 0.0f, bbFloor = -80.0f, histTimer = 0.0f;
    float sinceHardOnset = 1.0e6f, sinceSwell = 1.0e6f, sinceBroadband = 1.0e6f;

};
} // namespace mellonie::dsp
