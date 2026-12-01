#pragma once
#include <cmath>

// First-order antiderivative anti-aliasing (ADAA) waveshapers.
// y[n] = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]), F = antiderivative of f.
// Gives much lower aliasing than a naive shaper with zero added latency (no oversampling filters).
namespace mi
{
enum class Flavour { Warm = 0, Bright, Grit, Clean };

inline double logCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994531; }

inline double shape (Flavour f, double x)
{
    switch (f)
    {
        case Flavour::Warm:   return std::tanh (x) + 0.08 * x * x;                 // 2nd harmonic added
        case Flavour::Bright: return x / (1.0 + std::abs (x));                     // gentle, odd, airy
        case Flavour::Grit:   return std::tanh (x + 0.25) - std::tanh (0.25);       // asymmetric
        case Flavour::Clean:  return std::abs (x) <= 1.0 ? x - x * x * x / 3.0 : (x > 0 ? 2.0 / 3.0 : -2.0 / 3.0);
    }
    return x;
}
inline double antiderivative (Flavour f, double x)
{
    switch (f)
    {
        case Flavour::Warm:   return logCosh (x) + 0.08 * x * x * x / 3.0;
        case Flavour::Bright: { const double a = std::abs (x); return a - std::log1p (a); }
        case Flavour::Grit:   return logCosh (x + 0.25) - std::tanh (0.25) * x;
        case Flavour::Clean:  { const double a = std::abs (x); return a <= 1.0 ? x * x / 2.0 - x * x * x * x / 12.0 : 2.0 / 3.0 * a - 0.25; }
    }
    return 0.5 * x * x;
}

struct AdaaShaper
{
    double xPrev[2] {}, fPrev[2] {};
    void reset() { xPrev[0] = xPrev[1] = fPrev[0] = fPrev[1] = 0; }
    inline float process (Flavour fl, float xin, int ch) noexcept
    {
        const double x = xin, xp = xPrev[ch], d = x - xp;
        const double Fx = antiderivative (fl, x);
        double y;
        if (std::abs (d) < 1.0e-6) y = shape (fl, 0.5 * (x + xp));
        else                       y = (Fx - fPrev[ch]) / d;
        xPrev[ch] = x; fPrev[ch] = Fx;
        return (float) y;
    }
};
}
