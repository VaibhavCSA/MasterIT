#pragma once
#include "PluginProcessor.h"
#include "ui/Panels.h"
#include "ui/Views.h"

// The whole 1280 x 780 design, drawn at 1:1 and scaled by the editor.
class MainView : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MainView (MasterItProcessor&);
    ~MainView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    static constexpr int W = 1280, H = 780;
    // Two pages: 0 = MASTER (Master Plan-style faceplate + gain view), 1 = REFERENCE (Metric AB-style).
    void setPage (int p);
    int page() const { return pageIdx; }
    void setTab (int t);
    RefStrip& refStrip() { return refs; }
private:
    void timerCallback() override;
    MasterItProcessor& proc;
    MasterItLookAndFeel lnf;
    Header header;
    juce::OwnedArray<juce::TextButton> tabs, pageTabs;
    juce::TextButton play;
    WaveView wave;
    SpectrumView spectrum;
    EarsView ears;
    RefStrip refs;
    MeterPanel meters;
    juce::OwnedArray<ModulePanel> modules;
    juce::TooltipWindow tips { this, 700 };
    int pageIdx = 0, tab = 0, frame = 0, lastAb = -1, lastSlot = -1;
};

class MasterItEditor : public juce::AudioProcessorEditor
{
public:
    explicit MasterItEditor (MasterItProcessor&);
    void resized() override;
    MainView& view() { return main; }
private:
    MainView main;
};
