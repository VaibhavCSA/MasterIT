#include "Views.h"

using namespace juce;

// ============================================================================ WaveView
void WaveView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::panelDark);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (Theme::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    auto inner = r.reduced (2.0f);
    g.saveState();
    g.reduceClipRegion (inner.toNearestInt());
    if (isB()) paintB (g, inner); else paintA (g, inner);
    g.restoreState();
}

void WaveView::paintA (Graphics& g, Rectangle<float> r)
{
    const float mid = r.getCentreY(), half = r.getHeight() * 0.45f;
    g.setColour (Theme::line);
    g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());

    const bool onOut = proc.getParam (PID::onOut) > 0.5f;
    if (onOut)
    {
        const float ceil = std::pow (10.0f, proc.getParam (PID::ceiling) / 20.0f);
        g.setColour (Theme::red.withAlpha (0.55f));
        const float dash[] = { 4.0f, 4.0f };
        g.drawDashedLine ({ r.getX(), mid - ceil * half, r.getRight(), mid - ceil * half }, dash, 2);
        g.drawDashedLine ({ r.getX(), mid + ceil * half, r.getRight(), mid + ceil * half }, dash, 2);
    }

    auto& w = proc.wave;
    const int W = (int) r.getWidth(), write = w.write.load();
    Path grPath;
    for (int px = W - 1; px >= 0; --px)
    {
        const float back = (float) (W - 1 - px) * zoom;
        const int span = jmax (1, (int) std::ceil (zoom));
        float mi = 0, ma = 0, grv = 0;
        for (int k = 0; k < span; ++k)
        {
            const int idx = ((write - 1 - (int) back - k) % WaveHistory::size + WaveHistory::size) % WaveHistory::size;
            mi = jmax (mi, w.in[idx].load()); ma = jmax (ma, w.a[idx].load()); grv = jmax (grv, w.gr[idx].load());
        }
        const float x = r.getX() + (float) px + 0.5f;
        g.setColour (Theme::inputGrey.withAlpha (0.6f));
        g.drawVerticalLine ((int) x, mid - jmin (1.0f, mi) * half, mid + jmin (1.0f, mi) * half);
        g.setColour (Theme::streamA);
        g.drawVerticalLine ((int) x, mid - jmin (1.0f, ma) * half, mid + jmin (1.0f, ma) * half);
        const float gy = r.getY() + 4.0f + jmin (12.0f, grv) / 12.0f * r.getHeight() * 0.25f;
        if (px == W - 1) grPath.startNewSubPath (x, gy); else grPath.lineTo (x, gy);
    }
    g.setColour (Theme::red);
    g.strokePath (grPath, PathStrokeType (1.6f));

    // legend
    g.setFont (Theme::sans (11.0f));
    auto lg = r.reduced (10, 6).removeFromTop (16);
    auto item = [&] (Colour c, const String& t) {
        g.setColour (c); g.fillRect (lg.removeFromLeft (8).withSizeKeepingCentre (8, 8));
        g.setColour (Theme::muted); g.drawText (t, lg.removeFromLeft ((int) GlyphArrangement::getStringWidth (Theme::sans (11.0f), t) + 16).withTrimmedLeft (5), Justification::centredLeft); };
    item (Theme::inputGrey, "Input"); item (Theme::streamA, "Output (A)"); item (Theme::red, "Gain reduction");
    g.setColour (Theme::muted);
    g.drawText ("zoom " + String (zoom, 2) + "x  - scroll to zoom", lg, Justification::centredRight);
}

void WaveView::paintB (Graphics& g, Rectangle<float> r)
{
    const int slot = proc.selectedSlot();
    auto* t = proc.refs.track (slot);
    auto& s = proc.refs.slot (slot);
    g.setFont (Theme::sans (11.0f));
    if (t == nullptr)
    {
        g.setColour (Theme::muted);
        g.setFont (Theme::sans (15.0f));
        g.drawText (s.loading.load() ? "Loading reference..." : "Drop reference tracks here  (WAV, AIFF, FLAC, MP3)",
                    r, Justification::centred);
        return;
    }
    const float mid = r.getCentreY(), half = r.getHeight() * 0.42f;
    const double len = t->lengthSeconds();
    auto secToX = [&] (double sec) { return r.getX() + (float) (sec / len) * r.getWidth(); };
    const double ls = s.loopStart.load(), le = s.loopEnd.load();
    const bool loopOn = proc.getParam (PID::loopOn) > 0.5f && le > ls;

    if (le > ls)
    {
        g.setColour (Theme::streamB.withAlpha (loopOn ? 0.10f : 0.04f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (secToX (ls), r.getY(), secToX (le), r.getBottom()));
    }
    const int W = (int) r.getWidth();
    const auto& ov = t->overview;
    for (int px = 0; px < W; ++px)
    {
        const int i = jlimit (0, (int) ov.size() - 1, (int) ((float) px / (float) W * (float) ov.size()));
        const double sec = (double) px / W * len;
        const bool inLoop = ! loopOn || (sec >= ls && sec <= le);
        g.setColour (Theme::streamB.withAlpha (inLoop ? 0.95f : 0.35f));
        g.drawVerticalLine ((int) r.getX() + px, mid - ov[(size_t) i] * half, mid + ov[(size_t) i] * half);
    }
    if (le > ls)
    {
        g.setColour (Theme::streamB);
        g.fillRect (secToX (ls) - 1, r.getY(), 2.0f, r.getHeight());
        g.fillRect (secToX (le) - 1, r.getY(), 2.0f, r.getHeight());
    }
    for (int c = 0; c < 4; ++c)
    {
        const double cs = s.cue[(size_t) c].load();
        if (cs < 0) continue;
        const float x = secToX (cs);
        g.setColour (Theme::text.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, r.getY() + 14, r.getBottom());
        g.setColour (c == s.selectedCue.load() ? Theme::streamB : Theme::button);
        g.fillRoundedRectangle (x - 7, r.getY() + 2, 14, 14, 3);
        g.setColour (c == s.selectedCue.load() ? Theme::meterBg : Theme::text);
        g.drawText (String (c + 1), Rectangle<float> (x - 7, r.getY() + 2, 14, 14), Justification::centred);
    }
    if (dragStartX >= 0 && dragNowX >= 0 && std::abs (dragNowX - dragStartX) > 4)
    {
        g.setColour (Theme::streamB.withAlpha (0.2f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (dragStartX, dragNowX), r.getY(), jmax (dragStartX, dragNowX), r.getBottom()));
    }
    const float px = secToX (s.position.load());
    g.setColour (Theme::text);
    g.fillRect (px - 0.5f, r.getY(), 1.5f, r.getHeight());

    g.setColour (Theme::muted);
    auto info = r.reduced (10, 6).removeFromBottom (14);
    auto fmt = [] (double sec) { return String ((int) sec / 60) + ":" + String ((int) sec % 60).paddedLeft ('0', 2); };
    g.drawText (t->file.getFileName() + "   " + String (t->integratedLufs, 1) + " LUFS   TP " + String (t->truePeakDb, 1)
                + " dB   LRA " + String (t->lra, 1), info, Justification::centredLeft);
    g.drawText (fmt (s.position.load()) + " / " + fmt (len) + "   click: seek   drag: set loop   double-click: clear loop",
                info, Justification::centredRight);
}

double WaveView::xToSeconds (float x) const
{
    auto* t = proc.refs.track (proc.selectedSlot());
    if (t == nullptr) return 0;
    const auto r = getLocalBounds().toFloat().reduced (2.0f);
    return jlimit (0.0, t->lengthSeconds(), (double) ((x - r.getX()) / r.getWidth()) * t->lengthSeconds());
}

void WaveView::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& wd)
{
    if (isB()) return;
    zoom = jlimit (0.25f, 8.0f, zoom * (wd.deltaY > 0 ? 0.8f : 1.25f));
    repaint();
}
void WaveView::mouseDown (const MouseEvent& e) { if (isB()) { dragStartX = e.position.x; dragNowX = e.position.x; } }
void WaveView::mouseDrag (const MouseEvent& e) { if (isB()) { dragNowX = e.position.x; repaint(); } }
void WaveView::mouseUp (const MouseEvent& e)
{
    if (! isB() || dragStartX < 0) return;
    const int slot = proc.selectedSlot();
    if (std::abs (e.position.x - dragStartX) > 4)
    {
        auto& s = proc.refs.slot (slot);
        s.loopStart = xToSeconds (jmin (dragStartX, e.position.x));
        s.loopEnd = xToSeconds (jmax (dragStartX, e.position.x));
        proc.setParam (PID::loopOn, 1.0f);
    }
    else proc.refs.requestSeek (slot, xToSeconds (e.position.x));
    dragStartX = dragNowX = -1;
    repaint();
}
void WaveView::mouseDoubleClick (const MouseEvent&)
{
    if (! isB()) { zoom = 1.0f; repaint(); return; }
    auto& s = proc.refs.slot (proc.selectedSlot());
    s.loopStart = 0.0; s.loopEnd = 0.0;
    proc.setParam (PID::loopOn, 0.0f);
}

// ============================================================================ SpectrumView
SpectrumView::SpectrumView (MasterItProcessor& p) : proc (p)
{
    scratch.assign (2 * fftSize, 0.0f);
    specA.fill (-120.0f); specB.fill (-120.0f);
}

void SpectrumView::analyse (std::vector<float>& ring, int& ringPos, SpectrumFifo& fifo, std::array<float, bands>& out)
{
    float tmp[2048];
    int got, total = 0;
    while ((got = fifo.pull (tmp, 2048)) > 0)
    {
        total += got;
        for (int i = 0; i < got; ++i) { ring[(size_t) ringPos] = tmp[i]; ringPos = (ringPos + 1) % fftSize; }
    }
    if (total == 0) return;
    for (int i = 0; i < fftSize; ++i) scratch[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
    std::fill (scratch.begin() + fftSize, scratch.end(), 0.0f);
    window.multiplyWithWindowingTable (scratch.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (scratch.data());

    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    const double binHz = sr / fftSize;
    for (int b = 0; b < bands; ++b)
    {
        const double fc = 20.0 * std::pow (1000.0, (double) b / (bands - 1));
        const int lo = jmax (1, (int) (fc * std::pow (2.0, -1.0 / 6.0) / binHz)), hi = jmax (lo, (int) (fc * std::pow (2.0, 1.0 / 6.0) / binHz));
        double pw = 0; int cnt = 0;
        for (int k = lo; k <= hi && k < fftSize / 2; ++k) { const double m = scratch[(size_t) k] / (fftSize * 0.25); pw += m * m; ++cnt; }
        float db = cnt > 0 ? (float) (10.0 * std::log10 (pw / cnt + 1e-14)) : -120.0f;
        db += 4.5f * (float) std::log2 (fc / 1000.0);             // -4.5 dB/oct tilt compensation
        out[(size_t) b] = db > out[(size_t) b] ? 0.5f * db + 0.5f * out[(size_t) b] : 0.88f * out[(size_t) b] + 0.12f * db;
    }
}

void SpectrumView::update()
{
    analyse (ringA, posA, proc.specA, specA);
    analyse (ringB, posB, proc.specB, specB);
}

void SpectrumView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::panelDark); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (Theme::line); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    auto plot = r.reduced (2.0f).withTrimmedBottom (16);
    auto fx = [&] (double f) { return plot.getX() + (float) (std::log10 (f / 20.0) / 3.0) * plot.getWidth(); };
    const float top = -12.0f, bottom = -90.0f;
    auto dy = [&] (float db) { return plot.getY() + (top - jlimit (bottom, top, db)) / (top - bottom) * plot.getHeight(); };
    g.setColour (Colour (0xff1c1f25));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) fx (f), plot.getY(), plot.getBottom());
    for (float db = -24; db > bottom; db -= 12) g.drawHorizontalLine ((int) dy (db), plot.getX(), plot.getRight());

    const bool b = proc.getParam (PID::ab) > 0.5f;
    auto draw = [&] (const std::array<float, bands>& s, Colour c, bool selected)
    {
        Path p; p.startNewSubPath (plot.getX(), plot.getBottom());
        for (int i = 0; i < bands; ++i) p.lineTo (plot.getX() + plot.getWidth() * (float) i / (bands - 1), dy (s[(size_t) i]));
        p.lineTo (plot.getRight(), plot.getBottom()); p.closeSubPath();
        g.setColour (c.withAlpha (selected ? 0.25f : 0.08f)); g.fillPath (p);
        g.setColour (c.withAlpha (selected ? 1.0f : 0.6f)); g.strokePath (p, PathStrokeType (selected ? 2.2f : 1.0f));
    };
    draw (specB, Theme::streamB, b);
    draw (specA, Theme::streamA, ! b);

    g.setFont (Theme::mono (10.0f)); g.setColour (Theme::muted);
    for (auto [f, t] : { std::pair<double, const char*> { 20.0, "20" }, { 100.0, "100" }, { 500.0, "500" }, { 1000.0, "1k" }, { 5000.0, "5k" }, { 19000.0, "20k Hz" } })
        g.drawText (t, Rectangle<float> (fx (f) - 20, plot.getBottom() + 2, 40, 12), Justification::centred);
    g.setFont (Theme::sans (11.0f));
    auto lg = r.reduced (10, 6).removeFromTop (16);
    g.setColour (Theme::streamA); g.fillRect (lg.removeFromLeft (8).withSizeKeepingCentre (8, 8));
    g.setColour (Theme::muted); g.drawText ("A - your master", lg.removeFromLeft (110).withTrimmedLeft (5), Justification::centredLeft);
    g.setColour (Theme::streamB); g.fillRect (lg.removeFromLeft (8).withSizeKeepingCentre (8, 8));
    g.setColour (Theme::muted); g.drawText ("B - reference", lg.removeFromLeft (100).withTrimmedLeft (5), Justification::centredLeft);
    g.drawText ("layered - 1/3 octave - 4.5 dB/oct tilt", lg, Justification::centredRight);
}

// ============================================================================ EarsView
void EarsView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Theme::panelDark); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (Theme::line); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    const bool b = proc.getParam (PID::ab) > 0.5f;
    auto& outM = b ? proc.meterB : proc.meterA;
    auto txt = [] (const mi::LoudnessMeter& m) { return m.hasIntegrated() ? String (m.integrated(), 1) : String ("--.-"); };
    auto left = r.removeFromLeft (r.getWidth() * 0.5f), right = r;
    for (auto [area, label, value, col] : { std::tuple<Rectangle<float>, String, String, Colour> { left, "LUFS IN", txt (proc.meterIn), Theme::text },
                                            { right, b ? "LUFS B (REFERENCE)" : "LUFS OUT (A)", txt (outM), b ? Theme::streamB : Theme::streamA } })
    {
        auto a = area.withSizeKeepingCentre (area.getWidth(), 110);
        g.setColour (Theme::muted); g.setFont (Theme::sans (12.0f));
        g.drawText (label, a.removeFromTop (20), Justification::centred);
        g.setColour (col); g.setFont (Theme::mono (68.0f));
        g.drawText (value, a, Justification::centred);
    }
}

// ============================================================================ LevelMeter
LevelMeter::LevelMeter (MasterItProcessor& p) : proc (p)
{
    rangeBtn.getProperties().set ("fontSize", 10.0f);
    rangeBtn.getProperties().set ("radius", 5.0f);
    rangeBtn.setTooltip ("Meter range: full (-48 dB) or zoomed (-18 dB)");
    rangeBtn.onClick = [this] { zoomed = ! zoomed; rangeBtn.setButtonText (zoomed ? "-18" : "-48"); repaint(); };
    addAndMakeVisible (rangeBtn);
    resetBtn.setColour (TextButton::buttonColourId, Colours::transparentBlack);
    resetBtn.getProperties().set ("noBorder", true);
    resetBtn.setTooltip ("Click to reset peak holds and clip lights");
    resetBtn.onClick = [this] { for (auto& c : ch) { c.hold = -120; c.clip = false; } grHold = 0; proc.resetMeters(); repaint(); };
    addAndMakeVisible (resetBtn);
}

void LevelMeter::resized()
{
    auto r = getLocalBounds();
    rangeBtn.setBounds (r.removeFromTop (20).removeFromRight (34));
    resetBtn.setBounds (r.removeFromBottom (34));
    barsArea = r.withTrimmedTop (6).withTrimmedBottom (18).toFloat();
}

float LevelMeter::toY (float db, Rectangle<float> r) const
{
    const float lo = zoomed ? -18.0f : -48.0f;
    return r.getBottom() - jlimit (0.0f, 1.0f, (db - lo) / -lo) * r.getHeight();
}

void LevelMeter::refresh()
{
    const bool b = proc.getParam (PID::ab) > 0.5f;
    auto& outM = b ? proc.meterB : proc.meterA;
    mi::LoudnessMeter* src[4] = { &proc.meterIn, &proc.meterIn, &outM, &outM };
    for (int i = 0; i < 4; ++i)
    {
        auto& c = ch[(size_t) i];
        const float pk = src[i]->takePeak (i % 2);
        c.peak = jmax (pk, c.peak - 1.5f);
        c.rms = src[i]->rms (i % 2);
        if (pk >= c.hold) { c.hold = pk; c.holdAge = 0; } else if (++c.holdAge > 45) c.hold = jmax (-120.0f, c.hold - 1.0f);
        if (pk > -0.1f) c.clip = true;
    }
    gr = b ? 0.0f : proc.grLimiter.load() + proc.grComp.load();
    if (gr >= grHold) { grHold = gr; grAge = 0; } else if (++grAge > 45) grHold = jmax (0.0f, grHold - 0.3f);
    repaint();
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setFont (Theme::sans (10.0f)); g.setColour (Theme::muted);
    g.drawText ("LEVEL", r.removeFromTop (20), Justification::centredLeft);

    auto bars = barsArea;
    auto scale = bars.removeFromLeft (24);
    const float lo = zoomed ? -18.0f : -48.0f;
    const std::vector<float> ticks = zoomed ? std::vector<float> { 0, -3, -6, -9, -12, -15, -18 } : std::vector<float> { 0, -3, -6, -12, -18, -24, -36, -48 };
    g.setFont (Theme::mono (9.0f));
    for (float t : ticks)
        g.drawText (String ((int) t), Rectangle<float> (scale.getX(), toY (t, bars.withTrimmedTop (12)) - 6, 20, 12), Justification::centredRight);
    ignoreUnused (lo);

    const bool b = proc.getParam (PID::ab) > 0.5f;
    const Colour outCol = b ? Theme::streamB : Theme::streamA;
    const float gap = 4.0f, groupGap = 6.0f;
    const float bw = (bars.getWidth() - 4 * gap - 2 * groupGap) / 5.0f;
    float x = bars.getX() + gap;
    const char* labels[5] = { "L", "R", "L", "R", "GR" };
    for (int i = 0; i < 5; ++i)
    {
        if (i == 2 || i == 4) x += groupGap;
        auto led = Rectangle<float> (x, bars.getY(), bw, 8);
        auto bar = Rectangle<float> (x, bars.getY() + 12, bw, bars.getHeight() - 12);
        g.setColour (Theme::meterBg); g.fillRoundedRectangle (bar, 3);
        g.setColour (Colour (0xff1e2128));
        for (float t : ticks) g.drawHorizontalLine ((int) toY (t, bar), bar.getX(), bar.getRight());
        if (i < 4)
        {
            const auto& c = ch[(size_t) i];
            const Colour col = i < 2 ? Colour (0xff8a93a3) : outCol;
            g.setColour (c.clip ? Theme::red : Theme::line); g.fillRoundedRectangle (led, 2);
            g.setColour (col.withAlpha (0.4f));
            g.fillRect (Rectangle<float>::leftTopRightBottom (bar.getX(), toY (c.peak, bar), bar.getRight(), bar.getBottom()));
            g.setColour (col);
            g.fillRect (Rectangle<float>::leftTopRightBottom (bar.getX(), toY (c.rms, bar), bar.getRight(), bar.getBottom()));
            if (c.hold > lo) { g.setColour (Colour (0xfff2f4f7)); g.fillRect (bar.getX(), toY (c.hold, bar) - 1, bar.getWidth(), 2.0f); }
        }
        else
        {
            g.setColour (Theme::line); g.fillRoundedRectangle (led, 2);
            const float h = jmin (12.0f, gr) / 12.0f * bar.getHeight(), hh = jmin (12.0f, grHold) / 12.0f * bar.getHeight();
            g.setColour (Theme::red); g.fillRect (bar.withHeight (h));
            if (grHold > 0.05f) { g.setColour (Colour (0xfff2f4f7)); g.fillRect (bar.getX(), bar.getY() + hh - 1, bar.getWidth(), 2.0f); }
        }
        g.setColour (Theme::muted); g.setFont (Theme::sans (9.0f));
        g.drawText (labels[i], Rectangle<float> (x - 4, bar.getBottom() + 3, bw + 8, 12), Justification::centred);
        x += bw + gap;
    }

    // readouts (click to reset)
    auto ro = getLocalBounds().toFloat().removeFromBottom (34);
    g.setColour (Theme::bg); g.fillRoundedRectangle (ro, 6);
    auto third = ro.getWidth() / 3.0f;
    const float pin = jmax (ch[0].hold, ch[1].hold), pout = jmax (ch[2].hold, ch[3].hold);
    const String vals[3] = { pin > -119 ? String (pin, 1) : "-inf", pout > -119 ? String (pout, 1) : "-inf", "-" + String (grHold, 1) };
    const Colour cols[3] = { Theme::textSoft, outCol, Theme::red };
    const char* caps[3] = { "IN", "OUT", "GR" };
    for (int i = 0; i < 3; ++i)
    {
        auto cell = Rectangle<float> (ro.getX() + third * i, ro.getY() + 3, third, ro.getHeight() - 6);
        g.setColour (Theme::muted); g.setFont (Theme::sans (8.0f)); g.drawText (caps[i], cell.removeFromTop (11), Justification::centred);
        g.setColour (cols[i]); g.setFont (Theme::mono (10.5f)); g.drawText (vals[i], cell, Justification::centred);
    }
}
