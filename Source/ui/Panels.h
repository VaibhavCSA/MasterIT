#pragma once
#include "LookAndFeel.h"
#include "../PluginProcessor.h"
#include "Views.h"

using APVTS = juce::AudioProcessorValueTreeState;

// A row of buttons bound to a choice / int parameter (radio behaviour).
class ChoiceButtons : public juce::Component
{
public:
    ChoiceButtons (MasterItProcessor&, const juce::String& paramID, juce::StringArray labels,
                   std::vector<juce::Colour> onColours = {}, int columns = 0, int offset = 0);
    void resized() override;
    juce::TextButton& button (int i) { return *buttons[i]; }
    std::function<void (int)> onPicked;
private:
    void sync (float v);
    MasterItProcessor& proc;
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attach;
    int cols, valueOffset;
};

// Rotary knob + name + value readout, attached to one parameter.
// Small "i" button. Click to open a callout with what the control does plus tips (never on hover).
class InfoButton : public juce::Button
{
public:
    explicit InfoButton (const juce::String& infoID);
    ~InfoButton() override;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked() override;
    void closePopup();
    bool isPopupOpen() const { return popup != nullptr; }
    static juce::Component* hostFor (juce::Component*);   // the MainView (componentID "mainView")
    const juce::String& infoID() const { return id; }
private:
    juce::String id;
    std::unique_ptr<juce::Component> popup;   // non-modal: lives inside the plugin window, works in every host
};

class Knob : public juce::Component
{
public:
    Knob (MasterItProcessor&, const juce::String& paramID, const juce::String& name, bool bipolar);
    void resized() override;
    struct FineSlider : juce::Slider
    {   // Shift = fine (1/5 speed). Double-click / Alt-click = default (JUCE).
        void mouseDown (const juce::MouseEvent& e) override { setMouseDragSensitivity (e.mods.isShiftDown() ? 1100 : 220); juce::Slider::mouseDown (e); }
    } slider;
    bool isMain = false;
private:
    void updateText();
    juce::Label name, value;
    InfoButton info;
    juce::RangedAudioParameter* param;
    std::unique_ptr<APVTS::SliderAttachment> attach;
};

// One faceplate module: LED title (click = enable/disable circuit), knob grid, optional extra buttons.
class ModulePanel : public juce::Component
{
public:
    ModulePanel (MasterItProcessor&, const juce::String& title, const juce::String& enableID, int columns);
    void addKnob (const juce::String& id, const juce::String& name, bool bipolar = false, bool fromEnd = false, bool main = false);
    // Layout: main knobs on a top row (big), regular knobs below; extra buttons stack in a column on the right.
    void setKnobSizes (int mainPx, int regularPx) { mainKnob = mainPx; mainCell = mainPx + 4; regKnob = regCell = regularPx; resized(); }
    int preferredHeight() const { return pad + 24 + mainKnob + labelH + 4 + regKnob + labelH + pad; }
    static constexpr int labelH = 24, pad = 8, extrasW = 46;
    int preferredWidth() const;
    juce::TextButton& addToggle (const juce::String& id, const juce::String& label);   // parameter toggle
    juce::TextButton& addAction (const juce::String& label, std::function<void()>);   // momentary action
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Title : juce::Button { explicit Title (const juce::String& t) : juce::Button (t) {} void paintButton (juce::Graphics&, bool, bool) override; };
    MasterItProcessor& proc;
    Title title;
    std::unique_ptr<APVTS::ButtonAttachment> titleAttach;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::TextButton> extras;
    juce::OwnedArray<APVTS::ButtonAttachment> extraAttach;
    int cols;
    int mainKnob = 88, mainCell = 92, regKnob = 73, regCell = 73;
};

class Header : public juce::Component
{
public:
    explicit Header (MasterItProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshTarget();
private:
    MasterItProcessor& proc;
    juce::TextButton preset { "Init  v" }, bypass { "BYPASS" };
    juce::TextButton target, masterBtn { "MASTER" };
    InfoButton targetInfo { "target" };
    ChoiceButtons snaps, ab;
    std::unique_ptr<APVTS::ButtonAttachment> bypassAttach;
};

class RefStrip : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit RefStrip (MasterItProcessor&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void loadFiles (const juce::StringArray& files, int firstSlot);
    std::function<void()> onSlotChosen;
private:
    void slotMenu (int i);
    void cueClicked (int c, const juce::ModifierKeys&);
    void moveLoop (int dir);
    void scaleLoop (double factor);
    MasterItProcessor& proc;
    juce::OwnedArray<juce::TextButton> slotBtns, cueBtns;
    ChoiceButtons modes;
    juce::TextButton loopBtn { "LOOP" }, half { "1/2" }, dbl { "x2" }, back { "<" }, fwd { ">" }, match { "Match B > A" };
    std::unique_ptr<APVTS::ButtonAttachment> loopAttach;
    juce::Slider bGain;
    std::unique_ptr<APVTS::SliderAttachment> bGainAttach;
    juce::Label bGainLabel;
    juce::String matchStatus;
    std::unique_ptr<juce::FileChooser> chooser;
};

class MeterPanel : public juce::Component
{
public:
    explicit MeterPanel (MasterItProcessor&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    MasterItProcessor& proc;
    ChoiceButtons mon;
    LevelMeter level;
    juce::Rectangle<int> leftCol;
};
