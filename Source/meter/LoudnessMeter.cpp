#include "LoudnessMeter.h"
#include <cmath>
#include <algorithm>

namespace mi
{
static inline float powerToLufs (double p) { return p > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (p)) : LoudnessMeter::silence; }
static inline int lufsToBin (double lufs) { return (int) std::floor ((lufs + 70.0) * 100.0); }
static inline double binToLufs (int b) { return -70.0 + (b + 0.5) / 100.0; }

void LoudnessMeter::prepare (double sampleRate)
{
    fs = sampleRate;
    // Stage 1: high shelf (head effects)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        k1 = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
               2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    // Stage 2: RLB high-pass
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
        k2 = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    subLen = std::max (1, (int) std::lround (fs * 0.1));
    corrC = onePoleCoef (fs, 0.3); rmsC = onePoleCoef (fs, 0.3);
    histI.assign (bins, 0u); histS.assign (bins, 0u); powI.assign (bins, 0.0);
    reset();
}

void LoudnessMeter::reset()
{
    for (int c = 0; c < 2; ++c) { s1z1[c] = s1z2[c] = s2z1[c] = s2z2[c] = 0; ms[c] = 0; tpi[c].reset(); }
    subCount = 0; subSum = 0; subWrite = 0; subFilled = 0; tpSubNow = 0;
    std::fill (std::begin (subPow), std::end (subPow), 0.0);
    std::fill (std::begin (tpSub), std::end (tpSub), 0.0f);
    std::fill (histI.begin(), histI.end(), 0u); std::fill (histS.begin(), histS.end(), 0u); std::fill (powI.begin(), powI.end(), 0.0);
    subsSinceI = subsSinceLra = 0; tpMaxLin = 0; cLR = cLL = cRR = 0;
    m = silence; st = silence; integ = silence; lraV = 0; tpMax = silence; tp3s = silence; psrV = 0; plrV = 0; corr = 1;
    for (int c = 0; c < 2; ++c) { pk[c] = silence; rmsV[c] = silence; }
}

void LoudnessMeter::process (const float* l, const float* r, int num)
{
    const float* in[2] = { l, r };
    float blockPk[2] = { 0, 0 };
    for (int i = 0; i < num; ++i)
    {
        double sumSq = 0;
        float x[2];
        for (int c = 0; c < 2; ++c)
        {
            x[c] = in[c][i];
            // K-weighting: two cascaded biquads (TDF-II)
            double y = k1.b0 * x[c] + s1z1[c];
            s1z1[c] = k1.b1 * x[c] - k1.a1 * y + s1z2[c];
            s1z2[c] = k1.b2 * x[c] - k1.a2 * y;
            const double z = k2.b0 * y + s2z1[c];
            s2z1[c] = k2.b1 * y - k2.a1 * z + s2z2[c];
            s2z2[c] = k2.b2 * y - k2.a2 * z;
            sumSq += z * z;

            tpSubNow = std::max (tpSubNow, tpi[c].push (x[c]));
            blockPk[c] = std::max (blockPk[c], std::abs (x[c]));
            ms[c] = rmsC * ms[c] + (1.0 - rmsC) * (double) x[c] * x[c];
        }
        cLR = corrC * cLR + (1.0 - corrC) * (double) x[0] * x[1];
        cLL = corrC * cLL + (1.0 - corrC) * (double) x[0] * x[0];
        cRR = corrC * cRR + (1.0 - corrC) * (double) x[1] * x[1];

        subSum += sumSq;
        if (++subCount >= subLen) finishSubBlock();
    }
    for (int c = 0; c < 2; ++c)
    {
        const float pdb = gainToDb (blockPk[c], silence);
        float prev = pk[c].load();
        while (pdb > prev && ! pk[c].compare_exchange_weak (prev, pdb)) {}
        rmsV[c] = (float) (ms[c] > 1e-12 ? 10.0 * std::log10 (ms[c]) : silence);
    }
    const double den = std::sqrt (cLL * cRR);
    corr = den > 1.0e-10 ? (float) std::clamp (cLR / den, -1.0, 1.0) : 1.0f;
}

void LoudnessMeter::finishSubBlock()
{
    subPow[subWrite] = subSum / subCount; // mean square summed over channels (G = 1 for L/R)
    tpSub[subWrite] = tpSubNow;
    subWrite = (subWrite + 1) % ring; subFilled = std::min (ring, subFilled + 1);
    subSum = 0; subCount = 0;
    tpMaxLin = std::max (tpMaxLin, tpSubNow); tpSubNow = 0;

    auto meanLast = [this] (int k) { k = std::min (k, subFilled); double s = 0;
        for (int j = 1; j <= k; ++j) s += subPow[(subWrite - j + ring) % ring]; return k > 0 ? s / k : 0.0; };

    const double p400 = meanLast (4), p3s = meanLast (30);
    m = powerToLufs (p400);
    st = powerToLufs (p3s);

    float tp3 = 0; for (int j = 0; j < subFilled; ++j) tp3 = std::max (tp3, tpSub[j]);
    tp3s = gainToDb (tp3, silence);
    tpMax = gainToDb (tpMaxLin, silence);
    psrV = st.load() > -69.0f ? tp3s.load() - st.load() : 0.0f;

    // gating blocks: 400 ms, 75 % overlap => one per 100 ms once 4 sub-blocks exist
    if (subFilled >= 4)
    {
        const float lb = powerToLufs (p400);
        if (lb > -70.0f) { const int b = std::clamp (lufsToBin (lb), 0, bins - 1); histI[(size_t) b]++; powI[(size_t) b] += p400; }
        if (++subsSinceI >= 1) { computeIntegrated(); subsSinceI = 0; }
    }
    if (subFilled >= 30)
    {
        const float ls = powerToLufs (p3s);
        if (ls > -70.0f) histS[(size_t) std::clamp (lufsToBin (ls), 0, bins - 1)]++;
        if (++subsSinceLra >= 10) { computeLra(); subsSinceLra = 0; }
    }
    plrV = integ.load() > -69.0f ? tpMax.load() - integ.load() : 0.0f;
}

void LoudnessMeter::computeIntegrated()
{
    double sum = 0; unsigned long long n = 0;
    for (int b = 0; b < bins; ++b) { sum += powI[(size_t) b]; n += histI[(size_t) b]; }
    if (n == 0) { integ = silence; return; }
    const double rel = -0.691 + 10.0 * std::log10 (sum / (double) n) - 10.0;
    const int start = std::clamp (lufsToBin (rel) + 1, 0, bins); // bins strictly above the relative gate
    sum = 0; n = 0;
    for (int b = start; b < bins; ++b) { sum += powI[(size_t) b]; n += histI[(size_t) b]; }
    integ = n > 0 ? powerToLufs (sum / (double) n) : silence;
}

void LoudnessMeter::computeLra()
{
    double sum = 0; unsigned long long n = 0;
    for (int b = 0; b < bins; ++b) if (histS[(size_t) b]) { sum += histS[(size_t) b] * std::pow (10.0, (binToLufs (b) + 0.691) / 10.0); n += histS[(size_t) b]; }
    if (n == 0) { lraV = 0; return; }
    const double rel = -0.691 + 10.0 * std::log10 (sum / (double) n) - 20.0;
    const int start = std::clamp (lufsToBin (rel) + 1, 0, bins);
    unsigned long long cnt = 0; for (int b = start; b < bins; ++b) cnt += histS[(size_t) b];
    if (cnt == 0) { lraV = 0; return; }
    auto percentile = [&] (double p) {
        const unsigned long long target = (unsigned long long) std::floor (p * (double) (cnt - 1));
        unsigned long long acc = 0;
        for (int b = start; b < bins; ++b) { acc += histS[(size_t) b]; if (acc > target) return binToLufs (b); }
        return binToLufs (bins - 1); };
    lraV = (float) (percentile (0.95) - percentile (0.10));
}
}
