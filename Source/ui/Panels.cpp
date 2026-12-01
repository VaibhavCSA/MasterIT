#include "Panels.h"
#include "InfoText.h"

using namespace juce;

// ============================================================================ ChoiceButtons
ChoiceButtons::ChoiceButtons (MasterItProcessor& p, const String& paramID, StringArray labels,
                              std::vector<Colour> onColours, int columns, int offset)
    : proc (p), cols (columns), valueOffset (offset)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new TextButton (labels[i]));
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, i < (int) onColours.size() ? onColours[(size_t) i] : Theme::text);
        b->setColour (TextButton::textColourOnId, Theme::meterBg);
        b->onClick = [this, i] { attach->setValueAsCompleteGesture ((float) (i + valueOffset)); if (onPicked) onPicked (i); };
        addAndMakeVisible (b);
    }
    attach = std::make_unique<ParameterAttachment> (*proc.apvts.getParameter (paramID), [this] (float v) { sync (v); });
    attach->sendInitialUpdate();
}

void ChoiceButtons::sync (float v)
{
    const int sel = roundToInt (v) - valueOffset;
    for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == sel, dontSendNotification);
}

void ChoiceButtons::resized()
{
    const int n = buttons.size(), gap = 4;
    const int c = cols > 0 ? cols : n, rows = (n + c - 1) / c;
    const int w = (getWidth() - gap * (c - 1)) / c, h = (getHeight() - gap * (rows - 1)) / rows;
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds ((i % c) * (w + gap), (i / c) * (h + gap), w, h);
}

// ============================================================================ Knob
// ============================================================================ InfoButton
namespace
{
struct InfoContent : Component
{
    explicit InfoContent (const InfoText::Entry& e) : entry (e)
    {
        const float w = 300;
        title.append (e.title, Theme::sans (13.0f, true), Theme::text);
        body.append (e.what, Theme::sans (12.0f), Theme::textSoft);
        tips.append ("TIPS\n", Theme::sans (10.0f, true), Theme::accent);
        tips.append (e.tips, Theme::sans (11.5f), Theme::text);
        for (auto* a : { &title, &body, &tips }) a->setWordWrap (AttributedString::byWord);
        auto h = [w] (const AttributedString& a) { TextLayout l; l.createLayout (a, w); return l.getHeight(); };
        hTitle = h (title); hBody = h (body); hTips = h (tips);
        setSize ((int) w + 24, (int) (hTitle + hBody + hTips + 24 + 20));
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (12);
        title.draw (g, r.removeFromTop (hTitle)); r.removeFromTop (8);
        body.draw (g, r.removeFromTop (hBody)); r.removeFromTop (10);
        g.setColour (Theme::line); g.fillRect (r.getX(), r.getY() - 5, r.getWidth(), 1.0f);
        tips.draw (g, r);
    }
    const InfoText::Entry& entry;
    AttributedString title, body, tips;
    float hTitle = 0, hBody = 0, hTips = 0;
};
}

InfoButton::InfoButton (const String& infoID) : Button ("info"), id (infoID)
{
    setTooltip ("What does this do?");
    setWantsKeyboardFocus (false);
}

void InfoButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre (d, d);
    const bool hi = over || down || getToggleState();
    g.setColour (hi ? Theme::accent.withAlpha (0.25f) : Colour (0xff22262d));
    g.fillEllipse (c);
    g.setColour (hi ? Theme::accent : Theme::muted);
    g.drawEllipse (c, 1.0f);
    g.setFont (Theme::sans (d * 0.72f, true));
    g.drawText ("i", c.translated (0, 0.5f), Justification::centred);
}

Component* InfoButton::hostFor (Component* c)
{
    for (auto* p = c; p != nullptr; p = p->getParentComponent())
        if (p->getComponentID() == "mainView") return p;
    return c->getTopLevelComponent();
}

namespace
{
// Bubble that holds the help text. Closes on: clicking the same "i", clicking anywhere else, or Esc.
struct InfoPopup : Component
{
    InfoPopup (InfoButton& src, const InfoText::Entry& e, Component& host) : source (src), hostComp (host), content (e)
    {
        setComponentID ("infoPopup");
        addAndMakeVisible (content);
        content.setInterceptsMouseClicks (false, false);
        setSize (content.getWidth(), content.getHeight() + arrow);
        hostComp.addMouseListener (this, true);
        setWantsKeyboardFocus (true);
    }
    ~InfoPopup() override { hostComp.removeMouseListener (this); }
    void place (Rectangle<int> anchor)
    {
        below = anchor.getBottom() + getHeight() + 6 < hostComp.getHeight();
        int x = jlimit (6, hostComp.getWidth() - getWidth() - 6, anchor.getCentreX() - getWidth() / 2);
        int y = below ? anchor.getBottom() + 2 : anchor.getY() - getHeight() - 2;
        setTopLeftPosition (x, y);
        arrowX = (float) (anchor.getCentreX() - x);
        content.setTopLeftPosition (0, below ? arrow : 0);
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        auto body = below ? r.withTrimmedTop ((float) arrow) : r.withTrimmedBottom ((float) arrow);
        Path p; p.addRoundedRectangle (body, 8.0f);
        const float ay = below ? body.getY() : body.getBottom(), tip = below ? r.getY() : r.getBottom();
        p.addTriangle (arrowX - 7, ay, arrowX + 7, ay, arrowX, tip);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (p, AffineTransform::translation (0, 3));
        g.setColour (Colour (0xff1b1f25)); g.fillPath (p);
        g.setColour (Theme::accent.withAlpha (0.6f)); g.strokePath (p, PathStrokeType (1.0f));
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (e.eventComponent == this || isParentOf (e.eventComponent) || e.eventComponent == &source) return;
        auto safe = Component::SafePointer<InfoButton> (&source);
        MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closePopup(); });
    }
    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::escapeKey) { auto safe = Component::SafePointer<InfoButton> (&source);
                                        MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closePopup(); }); return true; }
        return false;
    }
    static constexpr int arrow = 9;
    InfoButton& source; Component& hostComp; InfoContent content;
    bool below = true; float arrowX = 20;
};

Component::SafePointer<InfoButton> openInfo;   // only one help bubble at a time
}

InfoButton::~InfoButton() { closePopup(); }

void InfoButton::closePopup()
{
    if (popup != nullptr) { if (auto* p = popup->getParentComponent()) p->removeChildComponent (popup.get()); popup.reset(); }
    setToggleState (false, dontSendNotification);
    repaint();
}

void InfoButton::clicked()
{
    if (popup != nullptr) { closePopup(); return; }               // second click closes it
    if (openInfo != nullptr && openInfo != this) openInfo->closePopup();
    auto* e = InfoText::find (id);
    if (e == nullptr) return;
    auto* host = hostFor (this);
    auto p = std::make_unique<InfoPopup> (*this, *e, *host);
    p->place (host->getLocalArea (this, getLocalBounds()));
    host->addAndMakeVisible (*p);
    p->toFront (true);
    popup = std::move (p);
    openInfo = this;
    setToggleState (true, dontSendNotification);
}

Knob::Knob (MasterItProcessor& p, const String& paramID, const String& nm, bool bipolar)
    : info (paramID)
{
    param = p.apvts.getParameter (paramID);
    slider.setSliderStyle (Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setColour (Slider::rotarySliderFillColourId, Theme::accent);
    slider.setScrollWheelEnabled (true);
    slider.setTooltip (nm + ": drag (Shift = fine), scroll, double-click to reset, double-click the value to type");
    attach = std::make_unique<APVTS::SliderAttachment> (p.apvts, paramID, slider);
    slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
    slider.onValueChange = [this] { updateText(); };
    addAndMakeVisible (slider);

    name.setText (nm.toUpperCase(), dontSendNotification);
    name.setFont (Theme::sans (10.0f));
    name.setColour (Label::textColourId, Theme::textSoft);
    name.setJustificationType (Justification::centred);
    name.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (name);

    value.setFont (Theme::mono (10.0f));
    value.setColour (Label::textColourId, Theme::muted);
    value.setJustificationType (Justification::centred);
    value.setEditable (false, true, false);
    value.onTextChange = [this] {
        const float v = param->getValueForText (value.getText());
        param->setValueNotifyingHost (v);
        updateText(); };
    addAndMakeVisible (value);
    addAndMakeVisible (info);
    updateText();
}

void Knob::updateText() { value.setText (param->getCurrentValueAsText(), dontSendNotification); }

void Knob::resized()
{
    auto r = getLocalBounds();
    value.setBounds (r.removeFromBottom (12));
    name.setBounds (r.removeFromBottom (12));
    slider.setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())));
    const int is = jlimit (13, 16, slider.getWidth() / 5);                 // "i" sits in the knob's top-right corner
    info.setBounds (slider.getRight() - is + 2, slider.getY(), is, is);
}

// ============================================================================ ModulePanel
void ModulePanel::Title::paintButton (Graphics& g, bool over, bool)
{
    const bool on = getToggleState();
    auto r = getLocalBounds().toFloat();
    auto led = r.removeFromLeft (14).withSizeKeepingCentre (8, 8);
    if (on) { g.setColour (Theme::accent.withAlpha (0.35f)); g.fillEllipse (led.expanded (3)); }
    g.setColour (on ? Theme::accent : Colour (0xff3a3f48));
    g.fillEllipse (led);
    g.setColour (over ? Theme::text : Theme::textSoft);
    g.setFont (Theme::sans (11.0f, true));
    g.drawText (getButtonText(), r.withTrimmedLeft (4), Justification::centredLeft);
}

ModulePanel::ModulePanel (MasterItProcessor& p, const String& t, const String& enableID, int columns)
    : proc (p), title (t), cols (columns)
{
    title.setClickingTogglesState (true);
    title.setTooltip ("Click to switch the " + t + " circuit on or off");
    titleAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, enableID, title);
    title.onStateChange = [this] {
        const float a = title.getToggleState() ? 1.0f : 0.42f;
        for (auto* k : knobs) k->setAlpha (a);
        for (auto* e : extras) e->setAlpha (a); };
    addAndMakeVisible (title);
}

void ModulePanel::addKnob (const String& id, const String& nm, bool bipolar, bool fromEnd, bool main)
{
    auto* k = knobs.add (new Knob (proc, id, nm, bipolar));
    k->isMain = main;
    k->slider.getProperties().set ("fromEnd", fromEnd);
    k->slider.getProperties().set ("main", main);
    k->setAlpha (title.getToggleState() ? 1.0f : 0.42f);
    addAndMakeVisible (k);
}

TextButton& ModulePanel::addToggle (const String& id, const String& label)
{
    auto* b = extras.add (new TextButton (label));
    b->setClickingTogglesState (true);
    b->getProperties().set ("fontSize", 10.0f);
    b->getProperties().set ("radius", 6.0f);
    b->setColour (TextButton::buttonOnColourId, Theme::textSoft);
    extraAttach.add (new APVTS::ButtonAttachment (proc.apvts, id, *b));
    addAndMakeVisible (b);
    return *b;
}

TextButton& ModulePanel::addAction (const String& label, std::function<void()> fn)
{
    auto* b = extras.add (new TextButton (label));
    b->getProperties().set ("fontSize", 10.0f);
    b->getProperties().set ("radius", 6.0f);
    b->onClick = std::move (fn);
    addAndMakeVisible (b);
    return *b;
}

void ModulePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Theme::module); g.fillRoundedRectangle (r, 12.0f);
    g.setColour (Theme::moduleLine); g.drawRoundedRectangle (r, 12.0f, 1.0f);
}

int ModulePanel::preferredWidth() const
{
    int nMain = 0, nReg = 0;
    for (auto* k : knobs) (k->isMain ? nMain : nReg) += 1;
    const int regRow = nReg * regCell + (extras.isEmpty() ? 0 : (nReg > 0 ? extrasW : 64));
    return jmax (nMain * mainCell, regRow) + 2 * pad;
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (pad);
    title.setBounds (r.removeFromTop (18));
    r.removeFromTop (6);

    Array<Knob*> mains, regs;
    for (auto* k : knobs) (k->isMain ? mains : regs).add (k);

    auto mainRow = r.removeFromTop (mainKnob + labelH);
    if (! mains.isEmpty())
    {
        const int cw = mainRow.getWidth() / mains.size();
        for (int i = 0; i < mains.size(); ++i)
            mains[i]->setBounds (Rectangle<int> (mainRow.getX() + i * cw, mainRow.getY(), cw, mainRow.getHeight())
                                     .withSizeKeepingCentre (jmin (cw, mainCell), mainRow.getHeight()));
    }
    r.removeFromTop (4);
    auto row = r.removeFromTop (regKnob + labelH);

    if (! extras.isEmpty())
    {   // vertical stack of buttons, centred on the knob area of the bottom row
        auto col = regs.isEmpty() ? row.withSizeKeepingCentre (64, row.getHeight()) : row.removeFromRight (extrasW);
        const int bh = 24, gapY = 6, stackH = extras.size() * bh + (extras.size() - 1) * gapY;
        int y = col.getY() + (regKnob - stackH) / 2 + 4;
        for (auto* e : extras) { e->setBounds (col.getX(), y, col.getWidth(), bh); y += bh + gapY; }
    }
    if (! regs.isEmpty())
    {
        const int cw = row.getWidth() / regs.size();
        for (int i = 0; i < regs.size(); ++i)
            regs[i]->setBounds (Rectangle<int> (row.getX() + i * cw, row.getY(), cw, row.getHeight())
                                    .withSizeKeepingCentre (jmin (cw, regCell + 6), row.getHeight()));
    }
}

// ============================================================================ Header
Header::Header (MasterItProcessor& p)
    : proc (p),
      snaps (p, PID::snapshot, { "A", "B", "C" }),
      ab (p, PID::ab, { "A - MIX", "B - REF" }, { Theme::streamA, Theme::streamB })
{
    preset.setTooltip ("Sound menu");
    preset.onClick = [this] {
        PopupMenu m;
        m.addItem (1, "Reset sound to defaults (this snapshot)");
        m.addItem (2, "Reset loudness meters");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (preset), [this] (int r) {
            if (r == 1)
                for (auto& id : Params::snapshotIDs())
                    if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
            if (r == 2) proc.resetMeters(); });
    };
    addAndMakeVisible (preset);

    // one-button streaming target
    target.getProperties().set ("fontSize", 12.0f);
    target.setTooltip ("Choose the loudness target (platform)");
    target.onClick = [this] {
        PopupMenu m;
        const auto& ts = mi::streamTargets();
        for (int i = 0; i < (int) ts.size(); ++i)
            m.addItem (i + 1, String (ts[(size_t) i].name) + "   " + String (ts[(size_t) i].lufs, 0) + " LUFS / " + String (ts[(size_t) i].tpDb, 1) + " dBTP",
                       true, i == proc.targetIndex());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [this] (int r) {
            if (r > 0) { proc.setTargetIndex (r - 1); refreshTarget(); } });
    };
    addAndMakeVisible (target);
    masterBtn.getProperties().set ("fontSize", 12.0f);
    masterBtn.getProperties().set ("bold", true);
    masterBtn.setColour (TextButton::buttonColourId, Theme::accent);
    masterBtn.setColour (TextButton::textColourOffId, Theme::bg);
    masterBtn.setTooltip ("Master to the selected target: play the loudest part, Master It sets Loud and the ceiling");
    masterBtn.onClick = [this] {
        if (proc.targetState() == MasterItProcessor::TargetState::listening) proc.stopTarget();
        else proc.startTarget (proc.targetIndex());
        refreshTarget(); };
    addAndMakeVisible (masterBtn);
    addAndMakeVisible (targetInfo);
    refreshTarget();
    for (int i = 0; i < 3; ++i)
    {
        snaps.button (i).getProperties().set ("bold", true);
        snaps.button (i).setTooltip ("Snapshot " + String::charToString ((juce_wchar) ('A' + i)) + ": every change is stored in the selected snapshot");
    }
    addAndMakeVisible (snaps);
    bypass.setClickingTogglesState (true);
    bypass.setColour (TextButton::buttonOnColourId, Theme::red);
    bypass.getProperties().set ("fontSize", 12.0f);
    bypassAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, PID::bypass, bypass);
    addAndMakeVisible (bypass);
    for (int i = 0; i < 2; ++i)
    {
        ab.button (i).getProperties().set ("bold", true);
        ab.button (i).getProperties().set ("fontSize", 15.0f);
        ab.button (i).getProperties().set ("noBorder", true);
        ab.button (i).getProperties().set ("radius", 9.0f);
        ab.button (i).setColour (TextButton::buttonColourId, Colours::transparentBlack);
        ab.button (i).setColour (TextButton::textColourOffId, Theme::muted);
    }
    ab.button (0).setTooltip ("A: hear your master");
    ab.button (1).setTooltip ("B: hear the selected reference (loudness-matched)");
    addAndMakeVisible (ab);
}

void Header::paint (Graphics& g)
{
    g.setColour (Theme::header); g.fillRect (getLocalBounds());
    g.setColour (Theme::line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.setColour (Theme::text); g.setFont (Theme::sans (22.0f, true));
    g.drawText ("MASTER IT", 20, 0, 140, getHeight(), Justification::centredLeft);
    g.setColour (Theme::muted); g.setFont (Theme::sans (11.0f));
    g.drawText ("by FEN!X", 158, 2, 60, getHeight(), Justification::centredLeft);
    g.drawText ("SNAPSHOT", snaps.getX() - 70, 0, 66, getHeight(), Justification::centredRight);
    g.drawText (proc.getParam (PID::truePeak) > 0.5f ? "TP 4x" : "TP off", ab.getX() - 56, 0, 46, getHeight(), Justification::centredRight);
    auto abBg = ab.getBounds().toFloat().expanded (4);
    g.setColour (Theme::meterBg); g.fillRoundedRectangle (abBg, 12);
    g.setColour (Theme::buttonLine); g.drawRoundedRectangle (abBg, 12, 1);
}

void Header::refreshTarget()
{
    const auto& t = mi::streamTargets()[(size_t) proc.targetIndex()];
    target.setButtonText ("TARGET: " + String (t.name) + "  v");
    const bool busy = proc.targetState() == MasterItProcessor::TargetState::listening;
    masterBtn.setButtonText (busy ? "STOP" : "MASTER");
    masterBtn.setColour (TextButton::buttonColourId, busy ? Theme::streamB : Theme::accent);
}

void Header::resized()
{
    auto r = getLocalBounds().reduced (20, 0);
    r.removeFromLeft (210);
    preset.setBounds (r.removeFromLeft (110).withSizeKeepingCentre (110, 34));
    r.removeFromLeft (90);
    snaps.setBounds (r.removeFromLeft (110).withSizeKeepingCentre (110, 34));
    r.removeFromLeft (16);
    bypass.setBounds (r.removeFromLeft (84).withSizeKeepingCentre (84, 34));
    r.removeFromLeft (16);
    target.setBounds (r.removeFromLeft (170).withSizeKeepingCentre (170, 34));
    r.removeFromLeft (6);
    masterBtn.setBounds (r.removeFromLeft (92).withSizeKeepingCentre (92, 34));
    r.removeFromLeft (6);
    targetInfo.setBounds (r.removeFromLeft (16).withSizeKeepingCentre (16, 16));
    ab.setBounds (r.removeFromRight (232).withSizeKeepingCentre (224, 40));
}

// ============================================================================ RefStrip
RefStrip::RefStrip (MasterItProcessor& p)
    : proc (p), modes (p, PID::playMode, { "Latch", "Cue", "Sync", "Manual" }, { Theme::streamB, Theme::streamB, Theme::streamB, Theme::streamB })
{
    for (int i = 0; i < Params::numRefSlots; ++i)
    {
        auto* b = slotBtns.add (new TextButton());
        b->getProperties().set ("left", true);
        b->getProperties().set ("fontSize", 12.0f);
        b->setColour (TextButton::buttonOnColourId, Colour (0xff2a1e15));
        b->setColour (TextButton::textColourOnId, Colour (0xffffd9c2));
        b->setTooltip ("Click: select and listen (B). Right-click: load / remove. Drop audio files here.");
        b->onClick = [this, i] {
            if (ModifierKeys::currentModifiers.isPopupMenu()) return;
            proc.setParam (PID::refSlot, (float) (i + 1));
            if (! ModifierKeys::currentModifiers.isShiftDown()) proc.setParam (PID::ab, 1.0f);
            if (proc.refs.track (i) == nullptr) slotMenu (i);
            if (onSlotChosen) onSlotChosen(); };
        b->addMouseListener (this, false);
        addAndMakeVisible (b);
    }
    for (int c = 0; c < 4; ++c)
    {
        auto* b = cueBtns.add (new TextButton (String (c + 1)));
        b->getProperties().set ("fontSize", 11.0f);
        b->getProperties().set ("radius", 6.0f);
        b->setColour (TextButton::buttonOnColourId, Theme::streamB);
        b->setTooltip ("Cue " + String (c + 1) + ": click to set at the playhead, then click to jump. Shift-click: move here. Right-click: clear.");
        b->onClick = [this, c] { if (! ModifierKeys::currentModifiers.isPopupMenu()) cueClicked (c, ModifierKeys::currentModifiers); };
        b->addMouseListener (this, false);
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 4; ++i) { modes.button (i).getProperties().set ("fontSize", 11.0f); modes.button (i).getProperties().set ("radius", 5.0f); }
    modes.button (0).setTooltip ("Latch: the reference plays while the DAW plays");
    modes.button (1).setTooltip ("Cue: like Latch, and pressing B restarts from the selected cue");
    modes.button (2).setTooltip ("Sync: the reference follows the DAW timeline position");
    modes.button (3).setTooltip ("Manual: use the play button above the display");
    addAndMakeVisible (modes);

    loopBtn.setClickingTogglesState (true);
    loopBtn.setColour (TextButton::buttonOnColourId, Theme::streamB);
    loopAttach = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, PID::loopOn, loopBtn);
    loopBtn.onClick = [this] {
        auto& s = proc.refs.slot (proc.selectedSlot());
        auto* t = proc.refs.track (proc.selectedSlot());
        if (loopBtn.getToggleState() && t != nullptr && s.loopEnd.load() <= s.loopStart.load())
        { const double st = s.position.load(); s.loopStart = st; s.loopEnd = jmin (t->lengthSeconds(), st + 8.0); } };
    half.onClick = [this] { scaleLoop (0.5); };
    dbl.onClick = [this] { scaleLoop (2.0); };
    back.onClick = [this] { moveLoop (-1); };
    fwd.onClick = [this] { moveLoop (1); };
    half.setTooltip ("Halve the loop"); dbl.setTooltip ("Double the loop");
    back.setTooltip ("Move the loop back by its length"); fwd.setTooltip ("Move the loop forward by its length");
    for (auto* b : { &loopBtn, &half, &dbl, &back, &fwd }) { b->getProperties().set ("fontSize", 11.0f); b->getProperties().set ("radius", 6.0f); addAndMakeVisible (b); }

    bGain.setSliderStyle (Slider::LinearHorizontal);
    bGain.setTextBoxStyle (Slider::TextBoxRight, false, 52, 20);
    bGain.setColour (Slider::trackColourId, Theme::streamB);
    bGain.setTooltip ("B stream trim (+/-18 dB). Double-click to reset.");
    bGainAttach = std::make_unique<APVTS::SliderAttachment> (proc.apvts, PID::bGain, bGain);
    bGain.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (bGain);
    bGainLabel.setText ("B gain", dontSendNotification);
    bGainLabel.setFont (Theme::sans (11.0f));
    bGainLabel.setColour (Label::textColourId, Theme::muted);
    addAndMakeVisible (bGainLabel);

    match.getProperties().set ("fontSize", 12.0f);
    match.getProperties().set ("bold", true);
    match.getProperties().set ("border", (int64) 0xffff8a3d);
    match.setColour (TextButton::textColourOffId, Colour (0xffffd9c2));
    match.setTooltip ("Loudness-match the selected reference to your master (integrated LUFS). Play your mix for a few seconds first.");
    match.onClick = [this] {
        if (auto g = proc.matchSelectedReference()) matchStatus = "Matched " + String (*g > 0 ? "+" : "") + String (*g, 1) + " dB";
        else matchStatus = proc.refs.track (proc.selectedSlot()) == nullptr ? "Load a reference" : "Play your mix first";
        refresh(); };
    addAndMakeVisible (match);
}

void RefStrip::slotMenu (int i)
{
    PopupMenu m;
    m.addItem (1, "Load audio file...");
    m.addItem (2, "Remove", proc.refs.track (i) != nullptr);
    m.addItem (3, "Reset loudness match", proc.refs.track (i) != nullptr);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (slotBtns[i]), [this, i] (int r) {
        if (r == 1)
        {
            chooser = std::make_unique<FileChooser> ("Load reference track", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                [this, i] (const FileChooser& fc) {
                    StringArray paths; for (auto& f : fc.getResults()) paths.add (f.getFullPathName());
                    if (! paths.isEmpty()) loadFiles (paths, i); });
        }
        if (r == 2) proc.refs.clearSlot (i);
        if (r == 3) proc.refs.slot (i).matchGainDb = 0.0f;
        refresh(); });
}

void RefStrip::loadFiles (const StringArray& files, int firstSlot)
{
    int slot = firstSlot;
    for (auto& f : files)
    {
        if (slot >= Params::numRefSlots) break;
        proc.refs.loadFile (slot++, File (f), [this] { refresh(); });
    }
    proc.setParam (PID::refSlot, (float) (firstSlot + 1));
    proc.setParam (PID::ab, 1.0f);
    refresh();
}

void RefStrip::filesDropped (const StringArray& files, int x, int y)
{
    int target = proc.selectedSlot();
    for (int i = 0; i < slotBtns.size(); ++i)
        if (slotBtns[i]->getBounds().contains (x, y)) target = i;
    loadFiles (files, target);
}

void RefStrip::mouseDown (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    for (int i = 0; i < slotBtns.size(); ++i) if (e.eventComponent == slotBtns[i]) slotMenu (i);
    for (int c = 0; c < cueBtns.size(); ++c) if (e.eventComponent == cueBtns[c]) cueClicked (c, e.mods);
}

void RefStrip::cueClicked (int c, const ModifierKeys& mods)
{
    const int si = proc.selectedSlot();
    auto& s = proc.refs.slot (si);
    if (proc.refs.track (si) == nullptr) return;
    if (mods.isPopupMenu()) { s.cue[(size_t) c] = -1.0; refresh(); return; }
    if (s.cue[(size_t) c].load() < 0 || mods.isShiftDown()) s.cue[(size_t) c] = s.position.load();
    else proc.refs.requestSeek (si, s.cue[(size_t) c].load());
    s.selectedCue = c;
    refresh();
}

void RefStrip::scaleLoop (double factor)
{
    auto* t = proc.refs.track (proc.selectedSlot());
    auto& s = proc.refs.slot (proc.selectedSlot());
    if (t == nullptr || s.loopEnd.load() <= s.loopStart.load()) return;
    s.loopEnd = jmin (t->lengthSeconds(), s.loopStart.load() + (s.loopEnd.load() - s.loopStart.load()) * factor);
}

void RefStrip::moveLoop (int dir)
{
    auto* t = proc.refs.track (proc.selectedSlot());
    auto& s = proc.refs.slot (proc.selectedSlot());
    if (t == nullptr || s.loopEnd.load() <= s.loopStart.load()) return;
    const double len = s.loopEnd.load() - s.loopStart.load();
    const double st = jlimit (0.0, jmax (0.0, t->lengthSeconds() - len), s.loopStart.load() + dir * len);
    s.loopStart = st; s.loopEnd = st + len;
    proc.refs.requestSeek (proc.selectedSlot(), st);
}

void RefStrip::refresh()
{
    const int sel = proc.selectedSlot();
    for (int i = 0; i < slotBtns.size(); ++i)
    {
        auto name = proc.refs.slotName (i);
        const bool has = name.isNotEmpty();
        auto* b = slotBtns[i];
        b->setButtonText (has ? name : "Ref " + String (i + 1) + " - drop file");
        b->setToggleState (i == sel, dontSendNotification);
        b->setColour (TextButton::textColourOffId, has ? Theme::text : Theme::muted);
        b->getProperties().set ("border", (int64) (i == sel ? 0xffff8a3d : 0xff2a2e36));
    }
    auto& s = proc.refs.slot (sel);
    for (int c = 0; c < 4; ++c)
    {
        cueBtns[c]->setToggleState (s.cue[(size_t) c].load() >= 0 && s.selectedCue.load() == c, dontSendNotification);
        cueBtns[c]->setColour (TextButton::textColourOffId, s.cue[(size_t) c].load() >= 0 ? Theme::text : Theme::muted);
    }
    const float mg = s.matchGainDb.load();
    match.setButtonText (matchStatus.isNotEmpty() ? matchStatus : (std::abs (mg) > 0.05f ? "Matched " + String (mg, 1) + " dB" : "Match B > A"));
    repaint();
}

void RefStrip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Theme::panel); g.fillRoundedRectangle (r, 10);
    g.setColour (Theme::line); g.drawRoundedRectangle (r, 10, 1);
    g.setFont (Theme::sans (10.0f));
    g.setColour (Theme::streamB); g.drawText ("REFS", 12, 10, 44, 30, Justification::centredLeft);
    g.setColour (Theme::muted); g.drawText ("PLAY", 12, 48, 44, 28, Justification::centredLeft);
}

void RefStrip::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto row1 = r.removeFromTop (30); row1.removeFromLeft (44);
    const int sw = (row1.getWidth() - 4 * (Params::numRefSlots - 1)) / Params::numRefSlots;
    for (auto* b : slotBtns) { b->setBounds (row1.removeFromLeft (sw)); row1.removeFromLeft (4); }
    r.removeFromTop (8);
    auto row2 = r.removeFromTop (28); row2.removeFromLeft (44);
    modes.setBounds (row2.removeFromLeft (220)); row2.removeFromLeft (8);
    for (auto* b : cueBtns) { b->setBounds (row2.removeFromLeft (26)); row2.removeFromLeft (3); }
    row2.removeFromLeft (6);
    loopBtn.setBounds (row2.removeFromLeft (48)); row2.removeFromLeft (3);
    half.setBounds (row2.removeFromLeft (34)); row2.removeFromLeft (3);
    dbl.setBounds (row2.removeFromLeft (30)); row2.removeFromLeft (3);
    back.setBounds (row2.removeFromLeft (26)); row2.removeFromLeft (3);
    fwd.setBounds (row2.removeFromLeft (26));
    match.setBounds (row2.removeFromRight (132));
    row2.removeFromRight (8);
    bGain.setBounds (row2.removeFromRight (140));
    bGainLabel.setBounds (row2.removeFromRight (50));
}

// ============================================================================ MeterPanel
MeterPanel::MeterPanel (MasterItProcessor& p)
    : proc (p), mon (p, PID::monitor, { "Stereo", "Mono", "Sides", "Left", "Right" }, {}, 3), level (p)
{
    for (int i = 0; i < 5; ++i) { mon.button (i).getProperties().set ("fontSize", 11.0f); mon.button (i).getProperties().set ("radius", 6.0f); }
    mon.button (1).setTooltip ("Mono: check mono compatibility");
    mon.button (2).setTooltip ("Sides: hear only the stereo difference signal");
    addAndMakeVisible (mon);
    addAndMakeVisible (level);
}

void MeterPanel::refresh() { level.refresh(); repaint(); }

void MeterPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Theme::panel); g.fillRoundedRectangle (r, 10);
    g.setColour (Theme::line); g.drawRoundedRectangle (r, 10, 1);

    const bool b = proc.getParam (PID::ab) > 0.5f;
    auto& m = b ? proc.meterB : proc.meterA;
    const Colour sc = b ? Theme::streamB : Theme::streamA;
    auto col = leftCol.toFloat();
    auto fmt = [] (float v, bool valid) { return valid ? String (v, 1) : String ("--.-"); };

    g.setFont (Theme::sans (10.0f)); g.setColour (Theme::muted);
    g.drawText ("INTEGRATED", col.removeFromTop (13), Justification::centredLeft);
    g.setColour (sc);
    g.drawText (b ? "B - REFERENCE" : "A - YOUR MASTER", col.removeFromTop (13), Justification::centredLeft);
    col.removeFromTop (4);
    auto big = col.removeFromTop (40);
    g.setColour (Theme::text); g.setFont (Theme::mono (34.0f));
    g.drawText (fmt (m.integrated(), m.hasIntegrated()), big.removeFromLeft (big.getWidth() - 36), Justification::centredLeft);
    g.setColour (Theme::muted); g.setFont (Theme::sans (12.0f));
    g.drawText ("LUFS", big, Justification::bottomLeft);
    col.removeFromTop (8);

    const float st = m.shortTerm(), mo = m.momentary(), tp = m.truePeakMax();
    const String stats[6][2] = {
        { "SHORT", fmt (st, st > -69) }, { "MOMENT", fmt (mo, mo > -69) },
        { "TRUE PEAK", fmt (tp, tp > -119) }, { "PSR", fmt (m.psr(), st > -69) },
        { "LRA", fmt (m.lra(), m.hasIntegrated()) }, { b ? "PLR" : "GR", b ? fmt (m.plr(), m.hasIntegrated()) : "-" + String (proc.grLimiter.load() + proc.grComp.load(), 1) } };
    const float cw = (col.getWidth() - 8) / 2.0f, ch = 40.0f;
    for (int i = 0; i < 6; ++i)
    {
        Rectangle<float> cell (col.getX() + (i % 2) * (cw + 8), col.getY() + (i / 2) * (ch + 8), cw, ch);
        g.setColour (Theme::bg); g.fillRoundedRectangle (cell, 7);
        auto in = cell.reduced (8, 5);
        g.setColour (Theme::muted); g.setFont (Theme::sans (9.5f)); g.drawText (stats[i][0], in.removeFromTop (12), Justification::centredLeft);
        const bool hot = i == 2 && tp > -0.2f;
        g.setColour (hot ? Theme::red : Theme::text); g.setFont (Theme::mono (15.0f)); g.drawText (stats[i][1], in, Justification::centredLeft);
    }
    col.removeFromTop (3 * (ch + 8) + 4);

    // correlation
    auto corr = col.removeFromTop (30);
    g.setColour (Theme::muted); g.setFont (Theme::sans (9.5f));
    auto lab = corr.removeFromTop (13);
    g.drawText ("-1", lab, Justification::centredLeft); g.drawText ("CORRELATION", lab, Justification::centred); g.drawText ("+1", lab, Justification::centredRight);
    auto bar = corr.removeFromTop (8).translated (0, 4);
    g.setColour (Theme::bg); g.fillRoundedRectangle (bar, 4);
    g.setColour (Theme::line); g.fillRect (bar.getCentreX() - 0.5f, bar.getY(), 1.0f, bar.getHeight());
    const float cx = bar.getX() + (m.correlation() + 1.0f) * 0.5f * bar.getWidth();
    g.setColour (m.correlation() < 0 ? Theme::red : sc); g.fillRoundedRectangle (cx - 2, bar.getY() - 2, 4, 12, 2);

    // streaming target: where the A output sits against the chosen platform
    col.removeFromTop (14);
    if (col.getHeight() < 90) return;
    const auto& t = mi::streamTargets()[(size_t) proc.targetIndex()];
    auto box = col.removeFromTop (jmin (150.0f, col.getHeight())).reduced (0, 2);
    g.setColour (Theme::bg); g.fillRoundedRectangle (box, 8);
    auto in = box.reduced (10, 8);
    g.setColour (Theme::muted); g.setFont (Theme::sans (9.5f));
    g.drawText ("TARGET", in.removeFromTop (12), Justification::centredLeft);
    g.setColour (Theme::text); g.setFont (Theme::sans (13.0f, true));
    g.drawText (String (t.name), in.removeFromTop (18), Justification::centredLeft);
    g.setColour (Theme::textSoft); g.setFont (Theme::mono (11.0f));
    g.drawText (String (t.lufs, 1) + " LUFS   " + String (t.tpDb, 1) + " dBTP", in.removeFromTop (15), Justification::centredLeft);
    in.removeFromTop (6);
    const bool haveA = proc.meterA.hasIntegrated();
    const float d = proc.meterA.integrated() - t.lufs, tpA = proc.meterA.truePeakMax();
    const bool okL = haveA && std::abs (d) <= 1.0f, okTp = tpA <= t.tpDb + 0.05f;
    g.setFont (Theme::mono (12.0f));
    g.setColour (! haveA ? Theme::muted : okL ? Theme::accent : Theme::streamB);
    auto tpRow = in.removeFromTop (16);
    const auto luCell = tpRow.removeFromLeft (tpRow.getWidth() * 0.5f);
    g.drawText (haveA ? "A: " + String (d >= 0 ? "+" : "") + String (d, 1) + " LU" : "A: --.- LU", luCell, Justification::centredLeft);
    g.setColour (tpA < -119 ? Theme::muted : okTp ? Theme::accent : Theme::red);
    g.drawText ("TP " + (tpA < -119 ? String ("--.-") : String (tpA, 1)), tpRow, Justification::centredLeft);
    in.removeFromTop (4);
    g.setColour (proc.targetState() == MasterItProcessor::TargetState::limit ? Theme::streamB : Theme::textSoft);
    g.setFont (Theme::sans (11.0f));
    const auto status = proc.targetStatus().isNotEmpty() ? proc.targetStatus() : String ("Press MASTER in the header, then play the drop.");
    g.drawFittedText (status, in.toNearestInt(), Justification::topLeft, 4, 1.0f);
}

void MeterPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    level.setBounds (r.removeFromRight (128));
    r.removeFromRight (12);
    mon.setBounds (r.removeFromBottom (52));
    leftCol = r;
}
