#pragma once
#include "LookAndFeel.h"
#include "../PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>

// Scrolling waveform + gain reduction (A), or the reference track overview with loop/cues (B).
class WaveView : public juce::Component
{
public:
    explicit WaveView (MasterItProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool isB() const { return proc.getParam (PID::ab) > 0.5f; }
private:
    void paintA (juce::Graphics&, juce::Rectangle<float>);
    void paintB (juce::Graphics&, juce::Rectangle<float>);
    double xToSeconds (float x) const;
    MasterItProcessor& proc;
    float zoom = 1.0f;
    float dragStartX = -1, dragNowX = -1;
};

class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (MasterItProcessor& p);
    void update();      // pull samples + FFT (message thread timer)
    void paint (juce::Graphics&) override;
private:
    static constexpr int order = 12, fftSize = 1 << order, bands = 96;
    void analyse (std::vector<float>& ring, int& ringPos, SpectrumFifo& fifo, std::array<float, bands>& out);
    MasterItProcessor& proc;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> ringA = std::vector<float> (fftSize), ringB = std::vector<float> (fftSize), scratch;
    int posA = 0, posB = 0;
    std::array<float, bands> specA {}, specB {};
};

class EarsView : public juce::Component
{
public:
    explicit EarsView (MasterItProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    MasterItProcessor& proc;
};

// Tall level meter: IN L/R, OUT L/R (peak + RMS + hold + clip LED), GR bar from the top.
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (MasterItProcessor& p);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Chan { float peak = -120, rms = -120, hold = -120; int holdAge = 0; bool clip = false; };
    float toY (float db, juce::Rectangle<float> r) const;
    MasterItProcessor& proc;
    std::array<Chan, 4> ch;
    float gr = 0, grHold = 0; int grAge = 0;
    bool zoomed = false;
    juce::TextButton rangeBtn { "-48" }, resetBtn;
    juce::Rectangle<float> barsArea;
};
