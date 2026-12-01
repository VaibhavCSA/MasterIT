#pragma once
#include "../dsp/Filters.h"
#include "../dsp/TruePeak.h"
#include <atomic>
#include <vector>

namespace mi
{
// ITU-R BS.1770-4 / EBU R128 loudness meter for a stereo stream.
//  - K-weighting (libebur128 coefficient formulas, any sample rate)
//  - Momentary (400 ms), Short-term (3 s), Integrated (gated: -70 LUFS abs, -10 LU rel)
//  - LRA (EBU Tech 3342: short-term values, -70 abs / -20 rel gate, 10th..95th percentile)
//  - True peak (4x interpolation), PSR (= max TP over last 3 s - short-term), PLR
//  - per-channel peak / RMS for level meters, stereo correlation (300 ms)
// process() is real-time safe (no allocation after prepare). Readings are atomics, safe to read from any thread.
class LoudnessMeter
{
public:
    static constexpr float silence = -120.0f;

    void prepare (double sampleRate);
    void reset();
    void process (const float* l, const float* r, int num);

    // readings (LUFS / dB)
    float momentary() const  { return m.load(); }
    float shortTerm() const  { return st.load(); }
    float integrated() const { return integ.load(); }
    float lra() const        { return lraV.load(); }
    float truePeakMax() const { return tpMax.load(); }
    float truePeak3s() const { return tp3s.load(); }
    float psr() const        { return psrV.load(); }
    float plr() const        { return plrV.load(); }
    float correlation() const { return corr.load(); }
    float peak (int ch) const { return pk[ch].load(); }   // max |x| since last takePeak (dBFS)
    float rms (int ch) const  { return rmsV[ch].load(); }  // 300 ms RMS (dBFS)
    float takePeak (int ch)   { return pk[ch].exchange (silence); }
    bool hasIntegrated() const { return integ.load() > -69.0f; }

private:
    void finishSubBlock();
    void computeIntegrated();
    void computeLra();

    double fs = 48000;
    BiquadCoeffs k1, k2;
    double s1z1[2] {}, s1z2[2] {}, s2z1[2] {}, s2z2[2] {};
    int subLen = 4800, subCount = 0;
    double subSum = 0;
    static constexpr int ring = 30;
    double subPow[ring] {}; int subWrite = 0, subFilled = 0;
    float tpSub[ring] {}; float tpSubNow = 0.0f;

    // integrated / LRA histograms, 0.01 LU bins from -70 to +10 LUFS
    static constexpr int bins = 8000;
    std::vector<unsigned> histI, histS;
    std::vector<double> powI; // sum of block powers per bin
    int subsSinceI = 0, subsSinceLra = 0;

    TruePeakInterpolator tpi[2];
    float tpMaxLin = 0.0f;
    double cLR = 0, cLL = 0, cRR = 0, ms[2] {};
    float corrC = 0.999f, rmsC = 0.999f;

    std::atomic<float> m { silence }, st { silence }, integ { silence }, lraV { 0 }, tpMax { silence }, tp3s { silence },
                       psrV { 0 }, plrV { 0 }, corr { 1 }, pk[2] { silence, silence }, rmsV[2] { silence, silence };
};
}
