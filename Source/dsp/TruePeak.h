#pragma once
#include <array>
#include <cmath>
#include <algorithm>

namespace mi
{
// 4x polyphase interpolator for inter-sample ("true") peak estimation, in the spirit of
// ITU-R BS.1770-4 Annex 2: 12 taps per phase, Kaiser-windowed sinc.
// Feed one sample per call; returns the max |value| of the 4 interpolated points that lie
// between input samples (n-6) and (n-5), i.e. a fixed delay of 6 samples.
class TruePeakInterpolator
{
public:
    static constexpr int taps = 12, phases = 4, delay = 6;

    TruePeakInterpolator()
    {
        for (int p = 0; p < phases; ++p)
        {
            const double c = 5.0 + p / (double) phases;
            double sum = 0;
            for (int j = 0; j < taps; ++j)
            {
                const double t = j - c;
                const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (3.14159265358979323846 * t) / (3.14159265358979323846 * t);
                const double r = t / 6.0;
                const double win = std::abs (r) >= 1.0 ? 0.0 : bessel0 (beta * std::sqrt (1.0 - r * r)) / bessel0 (beta);
                coef[p][j] = sinc * win;
                sum += coef[p][j];
            }
            for (int j = 0; j < taps; ++j) coef[p][j] /= sum; // unity DC gain per phase
        }
        reset();
    }

    void reset() { hist.fill (0.0f); pos = 0; }

    // Push x[n]; returns true-peak estimate (linear) around x[n-6].
    inline float push (float x) noexcept
    {
        hist[(size_t) pos] = x;
        pos = (pos + 1) % taps;
        float best = 0.0f;
        for (int p = 0; p < phases; ++p)
        {
            double acc = 0;
            for (int j = 0; j < taps; ++j)
                acc += coef[p][j] * hist[(size_t) ((pos + j) % taps)]; // hist[pos] is oldest = x[n-11]
            best = std::max (best, (float) std::abs (acc));
        }
        return best;
    }

private:
    static double bessel0 (double x)
    {
        double s = 1, t = 1;
        for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    }
    static constexpr double beta = 6.0;
    double coef[phases][taps] {};
    std::array<float, taps> hist {};
    int pos = 0;
};
}
