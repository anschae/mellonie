#pragma once
// Pickup compensation ("whitening"). The compensation curve is
//     comp(f) = amount * (ref(f) - pickupCurve(f))
// where ref(f) is a gentle reference tilt (flat below 200 Hz, -3 dB/oct above),
// normalised to 0 dB between 300 Hz and 3 kHz and limited (+12 / -15 dB, no
// boosting of the top octave where a guitar has nothing left but hiss).
//
// LOW-LATENCY: a minimum-phase cascade of 10 peaking biquads (octave centres
// 31 Hz..16 kHz) whose gains are fitted iteratively to the curve -> 0 latency.
// HIGH-QUALITY: the exact curve is applied per STFT bin (SpectralCore asks
// curveDb()).

#include "dsp/Biquad.h"
#include "model/PickupProfile.h"
#include "model/SoundData.h"

namespace mellonie::dsp
{
class PickupComp
{
public:
    static constexpr int kBiq = 10;
    static constexpr int kPts = PickupProfile::kPoints;
    using Curve = std::array<float, kPts>;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        comp.fill (0.0f);
        fit();
        cascade.reset();
    }
    void reset() noexcept { cascade.reset(); }

    static float refDb (float hz) noexcept
    {
        return hz <= 200.0f ? 0.0f : kRefTiltDbPerOct * std::log2 (hz / 200.0f);
    }

    /** Builds the compensation curve from a (normalised) pickup curve. */
    static void computeComp (const Curve& pickupDb, float amount, Curve& out) noexcept
    {
        double mean = 0;
        int n = 0;
        for (int i = 0; i < kPts; ++i)
        {
            const float hz = PickupProfile::pointHz (i);
            out[(size_t) i] = refDb (hz) - pickupDb[(size_t) i];
            if (hz >= 300.0f && hz <= 3000.0f)
            {
                mean += out[(size_t) i];
                ++n;
            }
        }
        const float m = n > 0 ? (float) (mean / n) : 0.0f;
        for (int i = 0; i < kPts; ++i)
        {
            const float hz = PickupProfile::pointHz (i);
            float maxBoost = 12.0f;
            if (hz > 6000.0f)
                maxBoost *= clamp (1.0f - std::log2 (hz / 6000.0f), 0.0f, 1.0f);
            if (hz < 45.0f)
                maxBoost = std::min (maxBoost, 3.0f); // below the lowest strings: only hum and rumble
            out[(size_t) i] = amount * clamp (out[(size_t) i] - m, -15.0f, maxBoost);
        }
    }

    /** Sets a new compensation curve (dB per profile point) and refits the biquads. */
    void setComp (const Curve& c) noexcept
    {
        comp = c;
        fit();
    }

    float process (float x) noexcept { return cascade.process (x); }

    /** Fitted (time-domain) response in dB. */
    double responseDb (double hz) const noexcept { return cascade.magDb (hz, sr); }
    /** Exact target curve in dB (used by the HQ engine). */
    float curveDb (float hz) const noexcept
    {
        const float pos = 6.0f * std::log2 (std::max (hz, 1.0f) / PickupProfile::kLowHz);
        if (pos <= 0.0f) return comp[0];
        if (pos >= (float) (kPts - 1)) return comp[kPts - 1];
        const int i = (int) pos;
        const float t = pos - (float) i;
        return comp[(size_t) i] + t * (comp[(size_t) i + 1] - comp[(size_t) i]);
    }
    const Curve& compCurve() const noexcept { return comp; }

private:
    static float centre (int i) noexcept { return 31.25f * std::exp2 ((float) i); }

    void fit() noexcept
    {
        std::array<double, kBiq> gains {};
        std::array<double, kBiq> want {};
        for (int i = 0; i < kBiq; ++i)
            want[(size_t) i] = curveDb (centre (i));
        gains = want;
        for (int it = 0; it < 10; ++it)
        {
            for (int i = 0; i < kBiq; ++i)
                cascade.setCoefs (i, BiquadCoefs::peaking (centre (i), kQ, gains[(size_t) i], sr));
            cascade.used = kBiq;
            for (int i = 0; i < kBiq; ++i)
            {
                const double r = cascade.magDb (centre (i), sr);
                gains[(size_t) i] = std::clamp (gains[(size_t) i] + 0.8 * (want[(size_t) i] - r), -24.0, 24.0);
            }
        }
        for (int i = 0; i < kBiq; ++i)
            cascade.setCoefs (i, BiquadCoefs::peaking (centre (i), kQ, gains[(size_t) i], sr));
        cascade.used = kBiq;
    }

    static constexpr double kQ = 1.4;
    double sr = 48000.0;
    Curve comp {};
    BiquadCascade<kBiq> cascade;
};
} // namespace mellonie::dsp
