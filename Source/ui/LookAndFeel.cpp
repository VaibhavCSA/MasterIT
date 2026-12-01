#include "LookAndFeel.h"

using namespace juce;

MasterItLookAndFeel::MasterItLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, Theme::bg);
    setColour (TextButton::buttonColourId, Theme::button);
    setColour (TextButton::buttonOnColourId, Theme::text);
    setColour (TextButton::textColourOffId, Theme::text);
    setColour (TextButton::textColourOnId, Theme::meterBg);
    setColour (Label::textColourId, Theme::text);
    setColour (PopupMenu::backgroundColourId, Theme::button);
    setColour (PopupMenu::textColourId, Theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Theme::streamA.withAlpha (0.35f));
    setColour (TooltipWindow::backgroundColourId, Theme::button);
    setColour (TooltipWindow::textColourId, Theme::text);
    setColour (TooltipWindow::outlineColourId, Theme::buttonLine);
    setColour (TextEditor::backgroundColourId, Theme::meterBg);
    setColour (TextEditor::textColourId, Theme::text);
    setColour (TextEditor::highlightColourId, Theme::streamA.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, Theme::text);
}

static Path arcPath (Point<float> c, float r, float a0, float a1)
{
    Path p;
    p.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    return p;
}

void MasterItLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
{
    const float size = (float) jmin (w, h);
    const auto c = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
    const float rArc = size * 0.42f, rCap = size * 0.315f;   // chunkier cap
    const float angle = start + pos * (end - start);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const bool fromEnd = (bool) s.getProperties().getWithDefault ("fromEnd", false);
    const float from = bipolar ? (start + end) * 0.5f : fromEnd ? end : start;
    const Colour accent = s.findColour (Slider::rotarySliderFillColourId);
    const bool isMain = (bool) s.getProperties().getWithDefault ("main", false);
    const float stroke = jmax (2.5f, size * (isMain ? 0.07f : 0.062f));

    g.setColour (Colour (0xff2d323b));
    g.strokePath (arcPath (c, rArc, start, end), PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));
    if (std::abs (angle - from) > 0.01f)
    {
        g.setColour (s.isEnabled() ? accent : Theme::muted);
        g.strokePath (arcPath (c, rArc, jmin (from, angle), jmax (from, angle)), PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));
    }
    // ---- chunky knurled cap ------------------------------------------------
    const auto capBox = [&c] (float r) { return Rectangle<float> (c.x - r, c.y - r, r * 2, r * 2); };
    g.setColour (Colours::black.withAlpha (0.55f));                                     // drop shadow
    g.fillEllipse (capBox (rCap + 1.5f).translated (0, size * 0.035f));
    ColourGradient skirt (Colour (0xff3c424c), c.x, c.y - rCap, Colour (0xff15171b), c.x, c.y + rCap, false);
    g.setGradientFill (skirt);                                                          // knurled skirt
    g.fillEllipse (capBox (rCap));
    const int grooves = isMain ? 36 : 28;
    const float gIn = rCap * 0.80f, gOut = rCap * 0.985f;
    Path dark, lite;
    for (int i = 0; i < grooves; ++i)
    {   // grooves rotate with the knob, like a real knurled edge
        const float a = angle + MathConstants<float>::twoPi * (float) i / (float) grooves;
        const float b = a + MathConstants<float>::pi / (float) grooves;
        dark.startNewSubPath (c.getPointOnCircumference (gIn, a)); dark.lineTo (c.getPointOnCircumference (gOut, a));
        lite.startNewSubPath (c.getPointOnCircumference (gIn, b)); lite.lineTo (c.getPointOnCircumference (gOut, b));
    }
    g.setColour (Colour (0xff0b0c0e).withAlpha (0.9f));
    g.strokePath (dark, PathStrokeType (jmax (1.2f, size * 0.022f)));
    g.setColour (Colour (0xff6a717d).withAlpha (0.55f));
    g.strokePath (lite, PathStrokeType (jmax (0.7f, size * 0.010f)));
    g.setColour (Colour (0xff08090b));
    g.drawEllipse (capBox (rCap), 1.2f);
    const float rTop = rCap * 0.76f;                                                    // raised top face
    ColourGradient face (Colour (isMain ? 0xff5a616d : 0xff4c525d), c.x - rTop * 0.35f, c.y - rTop * 0.6f,
                         Colour (0xff1c1f24), c.x + rTop * 0.55f, c.y + rTop, true);
    g.setGradientFill (face);
    g.fillEllipse (capBox (rTop));
    g.setColour (Colour (0xff0e1013));
    g.drawEllipse (capBox (rTop), 1.4f);
    {   Path rim; rim.addCentredArc (c.x, c.y, rTop - 1.2f, rTop - 1.2f, 0, -MathConstants<float>::pi * 0.55f, MathConstants<float>::pi * 0.05f, true);
        g.setColour (Colours::white.withAlpha (0.10f));
        g.strokePath (rim, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded)); }
    // pointer: engraved line into the skirt; main knobs also get an accent dot
    const auto p1 = c.getPointOnCircumference (rTop * 0.30f, angle), p2 = c.getPointOnCircumference (rCap * 0.95f, angle);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawLine ({ p1.translated (0, 1), p2.translated (0, 1) }, isMain ? 3.6f : 3.0f);
    g.setColour (Colour (0xfff2f4f7));
    g.drawLine ({ p1, p2 }, isMain ? 3.0f : 2.5f);
    if (isMain)
    {
        const auto d = c.getPointOnCircumference (rTop * 0.62f, angle);
        g.setColour (s.isEnabled() ? accent : Theme::muted);
        g.fillEllipse (d.x - 2.6f, d.y - 2.6f, 5.2f, 5.2f);
    }
    if (s.hasKeyboardFocus (false))
    {
        g.setColour (Theme::streamA);
        g.drawEllipse (c.x - rArc - 4, c.y - rArc - 4, (rArc + 4) * 2, (rArc + 4) * 2, 1.5f);
    }
}

void MasterItLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& bgCol, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = (float) b.getProperties().getWithDefault ("radius", 7.0);
    const bool on = b.getToggleState();
    Colour fill = on ? b.findColour (TextButton::buttonOnColourId) : bgCol;
    if (over && ! on) fill = fill.brighter (0.08f);
    if (down) fill = fill.darker (0.1f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    if (! (bool) b.getProperties().getWithDefault ("noBorder", false))
    {
        g.setColour (Colour ((uint32) (int64) b.getProperties().getWithDefault ("border", (int64) 0xff2a2e36)));
        g.drawRoundedRectangle (r, radius, 1.0f);
    }
}

Font MasterItLookAndFeel::getTextButtonFont (TextButton& b, int h)
{
    const float size = (float) b.getProperties().getWithDefault ("fontSize", jmin (13.0f, h * 0.48f));
    return Theme::sans (size, (bool) b.getProperties().getWithDefault ("bold", false));
}

void MasterItLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? TextButton::textColourOnId : TextButton::textColourOffId)
                  .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    const auto just = (int) b.getProperties().getWithDefault ("left", false) ? Justification::centredLeft : Justification::centred;
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (jmin (8, b.getWidth() / 10), 2), just, 1, 0.75f);
}

void MasterItLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                            Slider::SliderStyle, Slider& s)
{
    const float cy = y + h * 0.5f;
    g.setColour (Theme::meterBg);
    g.fillRoundedRectangle ((float) x, cy - 3, (float) w, 6, 3);
    const float zero = x + w * 0.5f;
    g.setColour (s.findColour (Slider::trackColourId));
    g.fillRoundedRectangle (jmin (zero, pos), cy - 3, std::abs (pos - zero), 6, 3);
    g.setColour (Theme::text);
    g.fillEllipse (pos - 6, cy - 6, 12, 12);
}

Label* MasterItLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (Label::textColourId, Theme::text);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    l->setFont (Theme::mono (11.0f));
    return l;
}
