#pragma once
#include "Filters.h"
#include "Saturation.h"
#include "Limiter.h"
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace mi
{
// Snapshot of every control the chain needs, read once per block.
struct ChainSettings
{
    bool onInput = true, onTone = true, onColour = true, onDyn = true, onLoud = true, onOut = true;
    float inDb = 0; bool dc = false;
    float lowDb = 0, midDb = 0, midHz = 1000, highDb = 0, tape = 0;           // tape 0..1
    float drive = 0; Flavour flavour = Flavour::Warm; float glow = 0, body = 0; // 0..1
    float glue = 0, calm = 0, lowCompDb = 0, midCompDb = 0, highCompDb = 0;     // glue/calm 0..1
    float loud = 0, character = 0, wide = 1, air = 0;                          // loud 0..1, wide 0..2, air steps 0..3
    float ceilingDb = -1; bool truePeak = true;
};

// Per-block readouts for the UI.
struct ChainStats { float limiterGrDb = 0, compGrDb = 0; };

// Master It's processing chain. Stereo only, zero latency except the limiter's look-ahead.
// Signal flow: IN -> DC -> TONE -> COLOUR -> DYNAMICS -> LOUDNESS (gain, width, air, clip) -> LIMITER
class MasterChain
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    int getLatency() const { return limiter.getLatency(); }
    void process (float* l, float* r, int num, const ChainSettings& s, ChainStats& stats);

private:
    void updateFilters (const ChainSettings& s);

    double fs = 48000;
    // smoothed gains
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain, loudGain;
    juce::SmoothedValue<float> driveAmt, glowAmt, bodyAmt, tapeAmt, clipAmt, wideAmt;

    Biquad dcHp, lowShelf, midPeak, highShelf, tapeBump, tapeRoll, airShelf, sideHp, bodyBp, colourDc, glowLp;
    struct Cached { float low = 1e9, mid = 1e9, midHz = 0, high = 1e9, tape = -1, air = -1; } cache;
    AdaaShaper shaper;

    // glow diffuser: 3 allpasses per channel
    struct Allpass { std::vector<float> buf; int pos = 0; float g = 0.6f;
        inline float process (float x) { const float d = buf[(size_t) pos]; const float y = -g * x + d; buf[(size_t) pos] = x + g * y; pos = (pos + 1) % (int) buf.size(); return y; } };
    Allpass ap[2][3];

    // dynamics state
    float glueEnv = 0, glueGr = 0, calmPk = 0, calmRms = 0, calmGr = 0, bodyEnv[2] {};
    juce::dsp::LinkwitzRileyFilter<float> xoLow, xoHigh, apLow;
    float bandEnv[3] {}, bandGr[3] {};
    bool mbActive = false;
    // coefficients
    float glueAtt = 0, glueRel = 0, rms30 = 0, calmRel = 0, calmRmsC = 0, calmGrAtt = 0, calmGrRel = 0,
          bandRms = 0, bandAtt = 0, bandRel = 0, bodyAtt = 0, bodyRel = 0;

    Limiter limiter;
};
}
