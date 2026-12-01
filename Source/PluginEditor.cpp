#include "PluginEditor.h"

using namespace juce;

MainView::MainView (MasterItProcessor& p)
    : proc (p), header (p), wave (p), spectrum (p), ears (p), refs (p), meters (p)
{
    setLookAndFeel (&lnf);
    setComponentID ("mainView");          // host for the "i" callouts
    addAndMakeVisible (header);

    const char* pageNames[] = { "MASTER", "REFERENCE" };
    for (int i = 0; i < 2; ++i)
    {
        auto* b = pageTabs.add (new TextButton (pageNames[i]));
        b->getProperties().set ("fontSize", 12.0f);
        b->getProperties().set ("bold", true);
        b->setColour (TextButton::buttonOnColourId, i == 0 ? Theme::accent : Theme::streamB);
        b->setColour (TextButton::textColourOnId, Theme::bg);
        b->setTooltip (i == 0 ? "Mastering page: the full faceplate" : "Reference page: load tracks and compare A|B");
        b->onClick = [this, i] { setPage (i); };
        addAndMakeVisible (b);
    }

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
    setPage ((int) proc.apvts.state.getProperty ("page", 0));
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

void MainView::setPage (int p)
{
    pageIdx = jlimit (0, 1, p);
    proc.apvts.state.setProperty ("page", pageIdx, nullptr);
    for (int i = 0; i < pageTabs.size(); ++i) pageTabs[i]->setToggleState (i == pageIdx, dontSendNotification);
    const bool master = pageIdx == 0;
    for (auto* m : modules) m->setVisible (master);
    for (auto* b : tabs) b->setVisible (! master);
    play.setVisible (! master);
    refs.setVisible (! master);
    if (master) setTab (0);                                   // gain view on the master page
    else        setTab (tab);
    resized();
    repaint();
}

void MainView::paint (Graphics& g)
{
    g.fillAll (Theme::bg);
    if (pageIdx == 0 && ! modules.isEmpty())
    {   // faceplate backdrop behind the modules
        const int top = modules[0]->getY() - 10;
        g.setColour (Theme::face);
        g.fillRoundedRectangle (Rectangle<int> (8, top, modules[2]->getRight() + 8 - 8, H - top - 4).toFloat(), 14.0f);
        g.setColour (Theme::buttonLine);
        g.drawRoundedRectangle (Rectangle<int> (8, top, modules[2]->getRight() + 8 - 8, H - top - 4).toFloat().reduced (0.5f), 14.0f, 1.0f);
    }
}

void MainView::resized()
{
    header.setBounds (0, 0, W, 58);
    const int x0 = 16, y0 = 70, metersW = 322, gap = 12, bottom = H - 12;
    const int leftW = W - 32 - metersW - gap;
    meters.setBounds (x0 + leftW + gap, y0, metersW, bottom - y0);       // full-height meters on both pages

    int x = x0;
    for (auto* b : pageTabs) { b->setBounds (x, y0, 112, 28); x += 118; }
    x += 18;
    for (auto* b : tabs) { const int w = b == tabs[0] ? 120 : 84; b->setBounds (x, y0, w, 28); x += w + 6; }
    play.setBounds (x0 + leftW - 64, y0, 64, 28);

    if (pageIdx == 1)
    {   // REFERENCE: tall display + reference strip
        const int refsH = 104;
        const Rectangle<int> display (x0, y0 + 36, leftW, bottom - refsH - 8 - (y0 + 36));
        wave.setBounds (display); spectrum.setBounds (display); ears.setBounds (display);
        refs.setBounds (x0, display.getBottom() + 8, leftW, refsH);
        return;
    }

    // MASTER: big faceplate in two rows of three modules, gain view above it
    for (auto* m : modules) m->setKnobSizes (96, 80);
    const int rowH = modules[0]->preferredHeight(), rowGap = 10;
    const int faceTop = bottom - 2 * rowH - rowGap;
    const Rectangle<int> display (x0, y0 + 36, leftW, faceTop - 20 - (y0 + 36));
    wave.setBounds (display); spectrum.setBounds (display); ears.setBounds (display);

    for (int row = 0; row < 2; ++row)
    {
        auto r = Rectangle<int> (x0, faceTop + row * (rowH + rowGap), leftW, rowH);
        int need = 2 * 10;
        for (int i = 0; i < 3; ++i) need += modules[row * 3 + i]->preferredWidth();
        jassert (need <= r.getWidth());
        const int extra = jmax (0, r.getWidth() - need) / 3;
        for (int i = 0; i < 3; ++i)
        {
            auto* m = modules[row * 3 + i];
            m->setBounds (i == 2 ? r : r.removeFromLeft (m->preferredWidth() + extra));
            r.removeFromLeft (10);
        }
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
    if (frame % 6 == 0 || ab != lastAb || slot != lastSlot) { refs.refresh(); header.refreshTarget(); header.repaint(); }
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
