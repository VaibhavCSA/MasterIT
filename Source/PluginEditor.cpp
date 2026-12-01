#include "PluginEditor.h"

using namespace juce;

MainView::MainView (MasterItProcessor& p)
    : proc (p), header (p), wave (p), spectrum (p), ears (p), refs (p), meters (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (header);

    const char* tabNames[] = { "Waveform - Gain", "Spectrum", "Ears only" };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = tabs.add (new TextButton (tabNames[i]));
        b->getProperties().set ("fontSize", 12.0f);
        b->onClick = [this, i] { setTab (i); };
        addAndMakeVisible (b);
    }
    play.setButtonText ("Play");
    play.getProperties().set ("fontSize", 11.0f);
    play.setTooltip ("Play / pause the reference (Manual mode, or when the host has no transport)");
    play.onClick = [this] { proc.refs.setManualPlaying (! proc.refs.isManualPlaying()); };
    addAndMakeVisible (play);

    addAndMakeVisible (wave);
    addChildComponent (spectrum);
    addChildComponent (ears);
    addAndMakeVisible (refs);
    addAndMakeVisible (meters);

    // Main (hero) knobs are drawn bigger on the top row of each module; regular knobs sit below.
    auto* in = modules.add (new ModulePanel (p, "INPUT", PID::onInput, 1));
    in->addKnob (PID::in, "Input", true, false, true);
    in->addAction ("AUTO", [this] {
        const float rmsDb = proc.inputRmsDb3s.load();
        if (rmsDb > -80.0f) proc.setParam (PID::in, jlimit (-12.0f, 12.0f, -18.0f - rmsDb)); }).setTooltip ("Set INPUT so the signal sits at about -18 dB RMS (play audio first)");
    in->addToggle (PID::dc, "DC").setTooltip ("Remove DC offset (5 Hz high-pass)");

    auto* tone = modules.add (new ModulePanel (p, "TONE", PID::onTone, 3));
    tone->addKnob (PID::low, "Low", true, false, true); tone->addKnob (PID::high, "High", true, false, true);
    tone->addKnob (PID::mid, "Mid", true); tone->addKnob (PID::midFreq, "Mid Hz"); tone->addKnob (PID::tape, "Tape");

    auto* col = modules.add (new ModulePanel (p, "COLOUR", PID::onColour, 3));
    col->addKnob (PID::drive, "Drive", false, false, true);
    col->addKnob (PID::flavour, "Flavour"); col->addKnob (PID::glow, "Glow"); col->addKnob (PID::body, "Body");

    auto* dyn = modules.add (new ModulePanel (p, "DYNAMICS", PID::onDyn, 3));
    dyn->addKnob (PID::glue, "Glue", false, false, true); dyn->addKnob (PID::calm, "Calm", false, false, true);
    dyn->addKnob (PID::lowComp, "Lo Comp", false, true); dyn->addKnob (PID::midComp, "Mid Comp", false, true); dyn->addKnob (PID::highComp, "Hi Comp", false, true);

    auto* loud = modules.add (new ModulePanel (p, "LOUDNESS", PID::onLoud, 3));
    loud->addKnob (PID::loud, "Loud", false, false, true);
    loud->addKnob (PID::character, "Character", true); loud->addKnob (PID::wide, "Wide"); loud->addKnob (PID::air, "Air");

    auto* out = modules.add (new ModulePanel (p, "OUTPUT", PID::onOut, 1));
    out->addKnob (PID::ceiling, "Ceiling", false, true, true);
    out->addKnob (PID::out, "Output", false, true);
    out->addToggle (PID::unity, "UNITY").setTooltip ("Unity: output follows input loudness, for fair A/B of your processing");
    out->addToggle (PID::truePeak, "TP").setTooltip ("True-peak limiting (4x interpolated detection)");

    for (auto* m : modules) addAndMakeVisible (m);

    refs.onSlotChosen = [this] { wave.repaint(); };
    setSize (W, H);
    setTab (0);
    refs.refresh();
    startTimerHz (30);
}

MainView::~MainView() { stopTimer(); setLookAndFeel (nullptr); }

void MainView::setTab (int t)
{
    tab = t;
    for (int i = 0; i < tabs.size(); ++i)
    {
        tabs[i]->setToggleState (i == t, dontSendNotification);
    }
    wave.setVisible (t == 0); spectrum.setVisible (t == 1); ears.setVisible (t == 2);
}

void MainView::paint (Graphics& g)
{
    g.fillAll (Theme::bg);
    g.setColour (Theme::face);
    g.fillRect (0, 500, W, H - 500);
    g.setColour (Theme::buttonLine);
    g.fillRect (0, 500, W, 1);
}

void MainView::resized()
{
    header.setBounds (0, 0, W, 58);
    // HUD: x 16..(W-16), y 70..488
    const int hudX = 16, hudY = 70, metersW = 322, gap = 12;
    const int leftW = W - 32 - metersW - gap;
    int x = hudX;
    for (auto* b : tabs) { const int w = b == tabs[0] ? 120 : 84; b->setBounds (x, hudY, w, 28); x += w + 6; }
    play.setBounds (hudX + leftW - 64, hudY, 64, 28);
    const Rectangle<int> display (hudX, hudY + 36, leftW, 262);
    wave.setBounds (display); spectrum.setBounds (display); ears.setBounds (display);
    refs.setBounds (hudX, display.getBottom() + 8, leftW, 488 - display.getBottom() - 8);
    meters.setBounds (hudX + leftW + gap, hudY, metersW, 418);

    // FACEPLATE: sized to its content (no dead space). Each module gets its preferred width plus an even share of slack.
    auto face = Rectangle<int> (16, faceY, W - 32, ModulePanel::preferredHeight());
    int need = 10 * (modules.size() - 1);
    for (auto* m : modules) need += m->preferredWidth();
    const int extra = jmax (0, face.getWidth() - need) / modules.size();
    jassert (need <= face.getWidth());
    for (int i = 0; i < modules.size(); ++i)
    {
        const int w = i == modules.size() - 1 ? face.getWidth() : modules[i]->preferredWidth() + extra;
        modules[i]->setBounds (face.removeFromLeft (w));
        face.removeFromLeft (10);
    }
}

void MainView::filesDropped (const StringArray& files, int x, int y)
{
    const auto local = Point<int> (x, y);
    if (refs.getBounds().contains (local)) { refs.filesDropped (files, x - refs.getX(), y - refs.getY()); return; }
    refs.loadFiles (files, proc.selectedSlot());
}

void MainView::timerCallback()
{
    ++frame;
    const int ab = (int) proc.getParam (PID::ab), slot = proc.selectedSlot();
    if (tab == 0) wave.repaint();
    if (tab == 1) { spectrum.update(); spectrum.repaint(); } else spectrum.update();
    if (tab == 2 && frame % 3 == 0) ears.repaint();
    meters.refresh();
    play.setButtonText (proc.refs.isPlaying() ? "Pause" : "Play");
    if (frame % 6 == 0 || ab != lastAb || slot != lastSlot) { refs.refresh(); header.repaint(); }
    lastAb = ab; lastSlot = slot;
}

// ============================================================================ editor
MasterItEditor::MasterItEditor (MasterItProcessor& p) : AudioProcessorEditor (p), main (p)
{
    addAndMakeVisible (main);
    setResizable (true, true);
    setResizeLimits (MainView::W * 6 / 10, MainView::H * 6 / 10, MainView::W * 3 / 2, MainView::H * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) MainView::W / MainView::H);
    setSize (MainView::W, MainView::H);
}

void MasterItEditor::resized()
{
    const float s = (float) getWidth() / (float) MainView::W;
    main.setTransform (AffineTransform::scale (s));
}
