#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace Theme
{
    using C = juce::Colour;
    inline const C bg      { 0xff0e0f12 }, header { 0xff121418 }, panel { 0xff14161a }, panelDark { 0xff0a0b0e },
                   face    { 0xff191c21 }, module { 0xff1f2228 }, moduleLine { 0xff2c3038 }, line { 0xff22262d },
                   button  { 0xff1a1d23 }, buttonLine { 0xff2a2e36 }, text { 0xffe7e9ee }, textSoft { 0xffc8cdd6 },
                   muted   { 0xff9aa1ad }, streamA { 0xff4ea8ff }, streamB { 0xffff8a3d }, red { 0xffff5d5d },
                   accent  { 0xff9be564 }, inputGrey { 0xff6b7280 }, meterBg { 0xff0b0c0f };

    inline juce::Font sans (float size, bool bold = false)
    { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
    inline juce::Font mono (float size)
    { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::plain)); }
}

class MasterItLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MasterItLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};
