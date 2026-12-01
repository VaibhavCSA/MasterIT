#include "MasterChain.h"

namespace mi
{
void MasterChain::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    for (auto* sv : { &inGain, &loudGain }) sv->reset (fs, 0.02);
    for (auto* sv : { &driveAmt, &glowAmt, &bodyAmt, &tapeAmt, &clipAmt, &wideAmt }) sv->reset (fs, 0.02);
    inGain.setCurrentAndTargetValue (1.0f); loudGain.setCurrentAndTargetValue (1.0f);
    wideAmt.setCurrentAndTargetValue (1.0f);

    dcHp.k = makeHighPass (fs, 5.0, 0.7071);
    sideHp.k = makeHighPass (fs, 150.0, 0.7071);
    bodyBp.k = makeBandPass (fs, 220.0, 0.9);
    colourDc.k = makeHighPass (fs, 10.0, 0.7071);
    glowLp.k = makeLowPass (fs, 6000.0, 0.7071);
    cache = {};

    const double apMs[2][3] = { { 7.3, 11.1, 17.9 }, { 7.9, 12.3, 16.7 } };
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < 3; ++k)
        {
            ap[c][k].buf.assign ((size_t) std::max (1, (int) (apMs[c][k] * 0.001 * fs)), 0.0f);
            ap[c][k].pos = 0;
        }

    juce::dsp::ProcessSpec spec { fs, (juce::uint32) std::max (1, maxBlock), 2 };
    for (auto* f : { &xoLow, &xoHigh, &apLow }) f->prepare (spec);
    xoLow.setCutoffFrequency (120.0f);
    xoHigh.setCutoffFrequency (4000.0f);
    apLow.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    apLow.setCutoffFrequency (4000.0f);

    glueAtt = onePoleCoef (fs, 0.010); glueRel = onePoleCoef (fs, 0.150); rms30 = onePoleCoef (fs, 0.030);
    calmRel = onePoleCoef (fs, 0.005); calmRmsC = onePoleCoef (fs, 0.050);
    calmGrAtt = onePoleCoef (fs, 0.0003); calmGrRel = onePoleCoef (fs, 0.040);
    bandRms = onePoleCoef (fs, 0.020); bandAtt = onePoleCoef (fs, 0.020); bandRel = onePoleCoef (fs, 0.200);
    bodyAtt = onePoleCoef (fs, 0.010); bodyRel = onePoleCoef (fs, 0.120);

    limiter.prepare (fs);
    reset();
}

void MasterChain::reset()
{
    for (auto* b : { &dcHp, &lowShelf, &midPeak, &highShelf, &tapeBump, &tapeRoll, &airShelf, &sideHp, &bodyBp, &colourDc, &glowLp })
        b->reset();
    shaper.reset();
    for (auto& c : ap) for (auto& a : c) { std::fill (a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    for (auto* f : { &xoLow, &xoHigh, &apLow }) f->reset();
    glueEnv = glueGr = calmPk = calmRms = calmGr = 0; bodyEnv[0] = bodyEnv[1] = 0;
    for (int b = 0; b < 3; ++b) bandEnv[b] = bandGr[b] = 0;
    mbActive = false;
    limiter.reset();
}

void MasterChain::updateFilters (const ChainSettings& s)
{
    if (s.lowDb != cache.low)   { lowShelf.k = makeLowShelf (fs, 120.0, s.lowDb); cache.low = s.lowDb; }
    if (s.midDb != cache.mid || s.midHz != cache.midHz) { midPeak.k = makePeak (fs, s.midHz, 0.7, s.midDb); cache.mid = s.midDb; cache.midHz = s.midHz; }
    if (s.highDb != cache.high) { highShelf.k = makeHighShelf (fs, 6000.0, s.highDb); cache.high = s.highDb; }
    if (s.tape != cache.tape)   { tapeBump.k = makePeak (fs, 60.0, 1.0, 2.5 * s.tape); tapeRoll.k = makeHighShelf (fs, 12000.0, -3.0 * s.tape); cache.tape = s.tape; }
    if (s.air != cache.air)     { airShelf.k = makeHighShelf (fs, std::min (12000.0, fs * 0.4), 1.5 * s.air); cache.air = s.air; }
}

static inline float kneeGr (float levelDb, float thr, float ratio, float knee)
{
    const float over = levelDb - thr, slope = 1.0f / ratio - 1.0f;
    if (over <= -knee * 0.5f) return 0.0f;
    if (over < knee * 0.5f)   return slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
    return slope * over;
}

void MasterChain::process (float* l, float* r, int num, const ChainSettings& s, ChainStats& stats)
{
    updateFilters (s);
    inGain.setTargetValue (dbToGain (s.inDb));
    loudGain.setTargetValue (dbToGain (s.loud * 14.0f));
    driveAmt.setTargetValue (s.drive); glowAmt.setTargetValue (s.glow); bodyAmt.setTargetValue (s.body);
    tapeAmt.setTargetValue (s.tape); wideAmt.setTargetValue (s.wide); clipAmt.setTargetValue (std::max (0.0f, s.character));

    const bool lowOn = s.lowDb != 0, midOn = s.midDb != 0, highOn = s.highDb != 0;
    const float ceil = dbToGain (s.ceilingDb), clipT = ceil * dbToGain (1.0f);
    const float glueThr = -8.0f - 16.0f * s.glue, glueMakeup = 2.5f * s.glue;
    const float bandThr[3] = { s.lowCompDb, s.midCompDb, s.highCompDb };
    const bool wantMb = s.onDyn && (s.lowCompDb < -0.05f || s.midCompDb < -0.05f || s.highCompDb < -0.05f);
    if (wantMb && ! mbActive) { xoLow.reset(); xoHigh.reset(); apLow.reset(); for (int b = 0; b < 3; ++b) bandEnv[b] = bandGr[b] = 0; }
    mbActive = wantMb;
    float maxComp = 0.0f;

    for (int i = 0; i < num; ++i)
    {
        float x[2] = { l[i], r[i] };

        // ---- INPUT
        if (s.onInput)
        {
            const float g = inGain.getNextValue();
            for (int c = 0; c < 2; ++c) { x[c] *= g; if (s.dc) x[c] = dcHp.process (x[c], c); }
        }
        // ---- TONE
        if (s.onTone)
        {
            const float t = tapeAmt.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                if (lowOn)  x[c] = lowShelf.process (x[c], c);
                if (midOn)  x[c] = midPeak.process (x[c], c);
                if (highOn) x[c] = highShelf.process (x[c], c);
                if (t > 1.0e-4f)
                {
                    x[c] = tapeRoll.process (tapeBump.process (x[c], c), c);
                    x[c] += t * 0.35f * (std::tanh (1.4f * x[c]) / 1.4f - x[c]);
                }
            }
        }
        // ---- COLOUR
        if (s.onColour)
        {
            const float d = driveAmt.getNextValue(), gl = glowAmt.getNextValue(), b = bodyAmt.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                if (d > 1.0e-4f)
                {
                    const float k = dbToGain (d * 18.0f);
                    const float sat = shaper.process (s.flavour, x[c] * k, c) / k;
                    x[c] += std::min (1.0f, d * 3.0f) * colourDc.process (sat - x[c], c);
                }
                if (gl > 1.0e-4f)
                {
                    float a = x[c];
                    for (auto& stage : ap[c]) a = stage.process (a);
                    a = glowLp.process (a, c);
                    x[c] += gl * 0.18f * std::tanh (a * 1.5f) / 1.5f;
                }
                if (b > 1.0e-4f)
                {
                    const float bp = bodyBp.process (x[c], c), a = std::abs (bp);
                    bodyEnv[c] = a > bodyEnv[c] ? bodyAtt * bodyEnv[c] + (1 - bodyAtt) * a : bodyRel * bodyEnv[c] + (1 - bodyRel) * a;
                    x[c] += b * 0.8f * bp / (1.0f + 6.0f * bodyEnv[c]);
                }
            }
        }
        // ---- DYNAMICS (stereo-linked)
        if (s.onDyn)
        {
            float grNow = 0.0f;
            if (s.glue > 1.0e-4f)
            {
                const float p = 0.5f * (x[0] * x[0] + x[1] * x[1]);
                glueEnv = rms30 * glueEnv + (1 - rms30) * p;
                const float target = kneeGr (10.0f * std::log10 (glueEnv + 1.0e-12f), glueThr, 2.0f, 6.0f);
                glueGr = target < glueGr ? glueAtt * glueGr + (1 - glueAtt) * target : glueRel * glueGr + (1 - glueRel) * target;
                const float g = dbToGain (glueGr + glueMakeup);
                x[0] *= g; x[1] *= g; grNow -= glueGr;
            }
            if (s.calm > 1.0e-4f)
            {
                const float a = std::max (std::abs (x[0]), std::abs (x[1]));
                calmPk = a > calmPk ? a : calmPk * calmRel;
                calmRms = calmRmsC * calmRms + (1 - calmRmsC) * a * a;
                const float crest = gainToDb (calmPk) - 10.0f * std::log10 (calmRms + 1.0e-12f);
                const float target = -std::min (6.0f, std::max (0.0f, crest - 8.0f) * s.calm * 0.6f);
                calmGr = target < calmGr ? calmGrAtt * calmGr + (1 - calmGrAtt) * target : calmGrRel * calmGr + (1 - calmGrRel) * target;
                const float g = dbToGain (calmGr);
                x[0] *= g; x[1] *= g; grNow -= calmGr;
            }
            if (mbActive)
            {
                float band[3][2];
                for (int c = 0; c < 2; ++c)
                {
                    float lo, rest, mid, hi;
                    xoLow.processSample (c, x[c], lo, rest);
                    xoHigh.processSample (c, rest, mid, hi);
                    band[0][c] = apLow.processSample (c, lo); band[1][c] = mid; band[2][c] = hi;
                }
                float bandMax = 0.0f;
                for (int b = 0; b < 3; ++b)
                {
                    const float p = std::max (band[b][0] * band[b][0], band[b][1] * band[b][1]);
                    bandEnv[b] = bandRms * bandEnv[b] + (1 - bandRms) * p;
                    float target = 0.0f;
                    if (bandThr[b] < -0.05f)
                        target = kneeGr (10.0f * std::log10 (bandEnv[b] + 1.0e-12f), bandThr[b], 1.5f, 4.0f);
                    bandGr[b] = target < bandGr[b] ? bandAtt * bandGr[b] + (1 - bandAtt) * target : bandRel * bandGr[b] + (1 - bandRel) * target;
                    bandMax = std::max (bandMax, -bandGr[b]);
                }
                for (int c = 0; c < 2; ++c)
                    x[c] = band[0][c] * dbToGain (bandGr[0]) + band[1][c] * dbToGain (bandGr[1]) + band[2][c] * dbToGain (bandGr[2]);
                grNow += bandMax;
            }
            maxComp = std::max (maxComp, grNow);
        }
        // ---- LOUDNESS
        if (s.onLoud)
        {
            const float w = wideAmt.getNextValue();
            if (std::abs (w - 1.0f) > 1.0e-4f)
            {
                const float m = 0.5f * (x[0] + x[1]);
                float sd = 0.5f * (x[0] - x[1]);
                sd += (w - 1.0f) * sideHp.process (sd, 0);
                x[0] = m + sd; x[1] = m - sd;
            }
            if (s.air > 0.0f) for (int c = 0; c < 2; ++c) x[c] = airShelf.process (x[c], c);
            const float g = loudGain.getNextValue();
            const float ca = clipAmt.getNextValue();
            for (int c = 0; c < 2; ++c)
            {
                x[c] *= g;
                if (ca > 1.0e-4f) x[c] += ca * (std::clamp (x[c], -clipT, clipT) - x[c]);
            }
        }
        l[i] = x[0]; r[i] = x[1];
    }

    // ---- OUTPUT: look-ahead limiter (pure delay when the module is off)
    const float release = s.character < 0 ? 0.08f + (0.30f - 0.08f) * -s.character
                                           : 0.08f + (0.03f - 0.08f) * s.character;
    float limGr = 0.0f;
    limiter.process (l, r, num, ceil, release, s.truePeak, s.onOut, limGr);
    stats.limiterGrDb = limGr;
    stats.compGrDb = maxComp;
}
}
