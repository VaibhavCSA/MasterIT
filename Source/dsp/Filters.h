#pragma once
#include <cmath>
#include <algorithm>

namespace mi
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -120.0f) { return g > 0.0f ? std::max (floorDb, 20.0f * std::log10 (g)) : floorDb; }

struct BiquadCoeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

// RBJ "Audio EQ Cookbook" designs.
inline BiquadCoeffs norm (double b0, double b1, double b2, double a0, double a1, double a2)
{ return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }

inline BiquadCoeffs makePeak (double fs, double f, double q, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
    return norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
inline BiquadCoeffs makeLowShelf (double fs, double f, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
    return norm (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
                 (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
}
inline BiquadCoeffs makeHighShelf (double fs, double f, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
    return norm (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
                 (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
}
inline BiquadCoeffs makeHighPass (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
inline BiquadCoeffs makeLowPass (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}
inline BiquadCoeffs makeBandPass (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
    return norm (al, 0, -al, 1 + al, -2 * c, 1 - al);
}

// Transposed direct form II, stereo, double state.
struct Biquad
{
    BiquadCoeffs k;
    double z1[2] {}, z2[2] {};
    inline float process (float x, int ch) noexcept
    {
        const double y = k.b0 * x + z1[ch];
        z1[ch] = k.b1 * x - k.a1 * y + z2[ch];
        z2[ch] = k.b2 * x - k.a2 * y;
        return (float) y;
    }
    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

// One-pole smoothing coefficient for a time constant in seconds.
inline float onePoleCoef (double fs, double seconds) { return seconds <= 0 ? 0.0f : (float) std::exp (-1.0 / (seconds * fs)); }
}
