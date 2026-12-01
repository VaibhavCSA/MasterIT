#pragma once
#include "TruePeak.h"
#include "Filters.h"
#include <vector>

namespace mi
{
// Look-ahead brickwall limiter with optional true-peak detection.
//
// Guarantee (proof sketch, see Tests): for an output sample built from input sample m,
// the applied gain s is the mean of L sliding-window minima h[k], k = m+1..m+L, each taken
// over a window of L+1 required gains that contains g_req[m]. So every h[k] <= g_req[m],
// hence s <= g_req[m] and |out| <= ceiling (sample peak). With TP on, g_req is computed
// from the interpolated peak, so inter-sample peaks are held at the ceiling too.
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        L = std::max (1, (int) std::ceil (0.0015 * fs));
        latency = TruePeakInterpolator::delay + L;
        delayLen = latency;   // read-before-write ring of N slots = N samples of delay
        for (auto& d : delayBuf) d.assign ((size_t) delayLen, 0.0f);
        avgBuf.assign ((size_t) L, 1.0f);
        qCap = L + 4; qIdx.assign ((size_t) qCap, 0); qVal.assign ((size_t) qCap, 1.0f);
        reset();
    }
    void reset()
    {
        for (auto& d : delayBuf) std::fill (d.begin(), d.end(), 0.0f);
        tp[0].reset(); tp[1].reset();
        raw[0].assign (TruePeakInterpolator::delay + 1, 0.0f); raw[1].assign (TruePeakInterpolator::delay + 1, 0.0f);
        std::fill (avgBuf.begin(), avgBuf.end(), 1.0f);
        qHead = 0; qCount = 0; n = 0; dPos = 0; aPos = 0; rawPos = 0; avgSum = L; g = 1.0f; recount = 0;
    }
    int getLatency() const { return latency; }

    // ceiling linear, releaseSec, truePeak detection, enabled=false -> pure delay
    void process (float* l, float* r, int num, float ceiling, float releaseSec, bool truePeak, bool enabled, float& maxGrDb)
    {
        const float rc = onePoleCoef (fs, releaseSec);
        const int W = L + 1;
        for (int i = 0; i < num; ++i)
        {
            const float xl = l[i], xr = r[i];
            // detector (fixed 6-sample delay either way so latency never changes)
            const float pl = tp[0].push (xl), pr = tp[1].push (xr);
            const int rp = rawPos; rawPos = (rawPos + 1) % (int) raw[0].size();
            const float sl = raw[0][(size_t) rawPos], sr = raw[1][(size_t) rawPos]; // x[n-6]
            raw[0][(size_t) rp] = xl; raw[1][(size_t) rp] = xr;
            const float peak = truePeak ? std::max (pl, pr) : std::max (std::abs (sl), std::abs (sr));
            const float req = (enabled && peak > ceiling) ? ceiling / peak : 1.0f;

            // sliding window minimum over W samples (monotonic deque)
            while (qCount > 0 && qVal[(size_t) ((qHead + qCount - 1) % qCap)] >= req) --qCount;
            { const int t = (qHead + qCount) % qCap; qIdx[(size_t) t] = n; qVal[(size_t) t] = req; ++qCount; }
            while (qIdx[(size_t) qHead] <= n - W) { qHead = (qHead + 1) % qCap; --qCount; }
            const float h = qVal[(size_t) qHead];

            // moving average over L samples
            avgSum += h - avgBuf[(size_t) aPos];
            avgBuf[(size_t) aPos] = h; aPos = (aPos + 1) % L;
            if (++recount >= 8192) { recount = 0; double s = 0; for (auto v : avgBuf) s += v; avgSum = s; }
            const float s = (float) (avgSum / L);

            g = s < g ? s : g + (s - g) * (1.0f - rc);
            if (g > s) g = s;

            // delay line: audio delayed by 6 + L
            const float dl = delayBuf[0][(size_t) dPos], dr = delayBuf[1][(size_t) dPos];
            delayBuf[0][(size_t) dPos] = xl; delayBuf[1][(size_t) dPos] = xr;
            dPos = (dPos + 1) % delayLen;

            float ol = dl * g, orr = dr * g;
            if (enabled) { ol = std::clamp (ol, -ceiling, ceiling); orr = std::clamp (orr, -ceiling, ceiling); }
            l[i] = ol; r[i] = orr;
            maxGrDb = std::max (maxGrDb, -gainToDb (g));
            ++n;
        }
    }

private:
    double fs = 48000;
    int L = 72, latency = 78, delayLen = 79, dPos = 0, aPos = 0, rawPos = 0, recount = 0;
    long long n = 0;
    std::vector<float> delayBuf[2], raw[2], avgBuf;
    std::vector<long long> qIdx; std::vector<float> qVal; int qCap = 76, qHead = 0, qCount = 0;
    double avgSum = 0;
    float g = 1.0f;
    TruePeakInterpolator tp[2];
};
}
