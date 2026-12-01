#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/MasterChain.h"
#include "meter/LoudnessMeter.h"
#include "ref/ReferencePlayer.h"
#include "target/Targets.h"

// Lock-free history for the scrolling waveform / gain view (written by audio, read by UI).
struct WaveHistory
{
    static constexpr int size = 8192, chunk = 128;
    std::atomic<float> in[size], a[size], b[size], gr[size];
    std::atomic<int> write { 0 };
    WaveHistory() { for (int i = 0; i < size; ++i) { in[i] = 0; a[i] = 0; b[i] = 0; gr[i] = 0; } }
};

// Single-writer / single-reader sample FIFO for the spectrum analyser.
struct SpectrumFifo
{
    juce::AbstractFifo fifo { 1 << 15 };
    std::vector<float> data = std::vector<float> (1 << 15);
    void push (const float* l, const float* r, int n)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) data[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
        for (int i = 0; i < n2; ++i) data[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
        fifo.finishedWrite (n1 + n2);
    }
    int pull (float* dest, int max)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (max, s1, n1, s2, n2);
        std::copy (data.begin() + s1, data.begin() + s1 + n1, dest);
        std::copy (data.begin() + s2, data.begin() + s2 + n2, dest + n1);
        fifo.finishedRead (n1 + n2);
        return n1 + n2;
    }
};

class MasterItProcessor : public juce::AudioProcessor,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::AsyncUpdater,
                          private juce::Timer
{
public:
    MasterItProcessor();
    ~MasterItProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Master It"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- shared with the editor ---------------------------------------------
    juce::AudioProcessorValueTreeState apvts;
    mi::ReferencePlayer refs;
    mi::LoudnessMeter meterIn, meterA, meterB;
    WaveHistory wave;
    SpectrumFifo specA, specB;
    std::atomic<float> grLimiter { 0 }, grComp { 0 };
    std::atomic<float> inputRmsDb3s { -120.0f };   // raw input, for "AUTO -18"

    void setParam (const juce::String& id, float plainValue);
    float getParam (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    // Loudness-match the selected reference to the A stream (Metric AB "Match B to A"). Returns gain or nullopt.
    std::optional<float> matchSelectedReference();
    void resetMeters() { meterResetRequested = true; }
    // --- one-button streaming target --------------------------------------------
    // Closed loop: measure the A output's integrated loudness over a few seconds of playback,
    // move LOUD (and OUTPUT if needed) by the error, re-measure, repeat until within 0.3 LU.
    enum class TargetState { idle, listening, done, limit };
    void startTarget (int index);
    void stopTarget();
    void targetTick();                                  // message thread (timer); public for tests
    int targetIndex() const;                            // stored in plugin state
    void setTargetIndex (int index);
    TargetState targetState() const { return tState; }
    juce::String targetStatus() const { return tStatus; }
    int targetPass() const { return tPass; }
    mi::LoudnessMeter meterTarget;                      // A output, reset at every pass

    int selectedSlot() const { return juce::jlimit (0, Params::numRefSlots - 1, (int) getParam (PID::refSlot) - 1); }

private:
    void parameterChanged (const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void timerCallback() override { targetTick(); }
    void requestTargetReset() { ++tResetReq; }
    mi::ChainSettings readSettings() const;

    mi::MasterChain chain;
    mi::LoudnessMeter unityIn, unityOut;
    juce::AudioBuffer<float> dry, bufB;
    std::vector<float> bypassDelay[2]; int bypassPos = 0, latency = 0;
    float abMix = 0.0f, unityGainDb = 0.0f;
    double sr = 48000;
    float chunkIn = 0, chunkA = 0, chunkB = 0, chunkGr = 0; int chunkFill = 0;
    double rmsAcc = 0; float rmsCoef = 0.9999f;
    int lastAb = 0;
    std::atomic<bool> meterResetRequested { false };
    std::atomic<int> tResetReq { 0 }, tResetDone { 0 };
    std::atomic<juce::int64> tSamples { 0 };            // samples with programme since last reset
    TargetState tState = TargetState::idle;
    juce::String tStatus;
    int tPass = 0;

    // snapshots A/B/C
    std::array<juce::ValueTree, 3> snapshots;
    int currentSnapshot = 0;
    std::atomic<int> pendingSnapshot { -1 };
    bool applyingSnapshot = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterItProcessor)
};
