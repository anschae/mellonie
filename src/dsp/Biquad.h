#pragma once
// RBJ-cookbook biquads (transposed direct form II) plus an analytic magnitude
// response, so that the time-domain filter cascades and the STFT-domain
// envelope tables are derived from exactly the same definition.
// All biquads here are minimum-phase (no latency).

#include <array>
#include <cmath>
#include <complex>
#include "dsp/Common.h"

namespace mellonie::dsp
{
struct BiquadCoefs
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    /** |H(e^jw)| in dB at frequency hz. */
    double magDb (double hz, double sr) const noexcept
    {
        const double w = 2.0 * 3.14159265358979 * hz / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = (double) b0 + (double) b1 * z1 + (double) b2 * z2;
        const auto den = 1.0 + (double) a1 * z1 + (double) a2 * z2;
        return 20.0 * std::log10 (std::max (1.0e-12, std::abs (num) / std::max (1.0e-12, std::abs (den))));
    }

    static BiquadCoefs identity() noexcept { return {}; }

    static BiquadCoefs make (double b0, double b1, double b2, double a0, double a1, double a2) noexcept
    {
        BiquadCoefs c;
        c.b0 = (float) (b0 / a0);
        c.b1 = (float) (b1 / a0);
        c.b2 = (float) (b2 / a0);
        c.a1 = (float) (a1 / a0);
        c.a2 = (float) (a2 / a0);
        return c;
    }

    static double clampF (double f, double sr) noexcept { return std::min (std::max (f, 5.0), sr * 0.47); }

    static BiquadCoefs peaking (double f, double q, double gainDb, double sr) noexcept
    {
        if (std::abs (gainDb) < 1.0e-4)
            return identity();
        f = clampF (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const double al = std::sin (w) / (2.0 * std::max (q, 0.05));
        const double c = std::cos (w);
        return make (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    static BiquadCoefs lowShelf (double f, double q, double gainDb, double sr) noexcept
    {
        if (std::abs (gainDb) < 1.0e-4)
            return identity();
        f = clampF (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sa = 2.0 * std::sqrt (A) * al;
        return make (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
                     (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    static BiquadCoefs highShelf (double f, double q, double gainDb, double sr) noexcept
    {
        if (std::abs (gainDb) < 1.0e-4)
            return identity();
        f = clampF (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.14159265358979 * f / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), sa = 2.0 * std::sqrt (A) * al;
        return make (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
                     (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
    static BiquadCoefs lowPass (double f, double q, double sr) noexcept
    {
        if (f >= sr * 0.47)
            return identity();
        f = clampF (f, sr);
        const double w = 2.0 * 3.14159265358979 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static BiquadCoefs highPass (double f, double q, double sr) noexcept
    {
        f = clampF (f, sr);
        const double w = 2.0 * 3.14159265358979 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static BiquadCoefs notch (double f, double q, double sr) noexcept
    {
        f = clampF (f, sr);
        const double w = 2.0 * 3.14159265358979 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make (1, -2 * c, 1, 1 + al, -2 * c, 1 - al);
    }
    /** Constant 0 dB peak gain band-pass. */
    static BiquadCoefs bandPass (double f, double q, double sr) noexcept
    {
        f = clampF (f, sr);
        const double w = 2.0 * 3.14159265358979 * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
};

struct Biquad
{
    BiquadCoefs c;
    float s1 = 0, s2 = 0;
    void reset() noexcept { s1 = s2 = 0; }
    float process (float x) noexcept
    {
        const float y = c.b0 * x + s1;
        s1 = c.b1 * x - c.a1 * y + s2;
        s2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

/** Fixed-size cascade of biquads. */
template <int N>
struct BiquadCascade
{
    std::array<Biquad, N> st;
    int used = 0;
    void reset() noexcept
    {
        for (auto& b : st)
            b.reset();
    }
    void setCoefs (int i, const BiquadCoefs& c) noexcept { st[(size_t) i].c = c; }
    float process (float x) noexcept
    {
        for (int i = 0; i < used; ++i)
            x = st[(size_t) i].process (x);
        return x;
    }
    double magDb (double hz, double sr) const noexcept
    {
        double d = 0;
        for (int i = 0; i < used; ++i)
            d += st[(size_t) i].c.magDb (hz, sr);
        return d;
    }
};
} // namespace mellonie::dsp
