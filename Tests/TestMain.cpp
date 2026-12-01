// Master It test runner: objective pass/fail checks for the DSP, meters, reference engine and state.
// Usage: MasterItTests [--ui out.png]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <random>
#include <cstdio>

using namespace juce;
using namespace mi;

static int failures = 0, passes = 0;
static void check (bool ok, const String& name, const String& detail = {})
{
    std::printf ("%s  %s%s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : ("   [" + detail + "]").toRawUTF8());
    (ok ? passes : failures)++;
}

static AudioBuffer<float> sine (double sr, double hz, float dbfs, double secs, double phase = 0.0)
{
    AudioBuffer<float> b (2, (int) (sr * secs));
    const float a = std::pow (10.0f, dbfs / 20.0f);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = a * (float) std::sin (2.0 * MathConstants<double>::pi * hz * i / sr + phase);
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
    return b;
}
static AudioBuffer<float> concat (std::initializer_list<AudioBuffer<float>> parts)
{
    int n = 0; for (auto& p : parts) n += p.getNumSamples();
    AudioBuffer<float> b (2, n); int o = 0;
    for (auto& p : parts) { for (int c = 0; c < 2; ++c) b.copyFrom (c, o, p, c, 0, p.getNumSamples()); o += p.getNumSamples(); }
    return b;
}
static AudioBuffer<float> noise (double sr, float dbfsRms, double secs, unsigned seed = 1)
{
    std::mt19937 rng (seed); std::normal_distribution<float> nd (0.0f, 1.0f);
    AudioBuffer<float> b (2, (int) (sr * secs));
    const float a = std::pow (10.0f, dbfsRms / 20.0f);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, a * nd (rng));
    return b;
}
static void meterBuffer (LoudnessMeter& m, const AudioBuffer<float>& b, int block = 512)
{
    for (int i = 0; i < b.getNumSamples(); i += block)
        m.process (b.getReadPointer (0, i), b.getReadPointer (1, i), std::min (block, b.getNumSamples() - i));
}

// ---------------------------------------------------------------- loudness (EBU Tech 3341 / 3342 style cases)
static void testLoudness()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const String tag = " @" + String ((int) sr);
        { LoudnessMeter m; m.prepare (sr); meterBuffer (m, sine (sr, 1000, -23, 20));
          check (std::abs (m.integrated() + 23.0f) <= 0.1f, "3341-1 sine -23 dBFS -> I -23.0" + tag, String (m.integrated(), 2));
          check (std::abs (m.momentary() + 23.0f) <= 0.1f && std::abs (m.shortTerm() + 23.0f) <= 0.1f, "3341-1 M and S = -23.0" + tag,
                 String (m.momentary(), 2) + " / " + String (m.shortTerm(), 2)); }
        { LoudnessMeter m; m.prepare (sr); meterBuffer (m, sine (sr, 1000, -33, 20));
          check (std::abs (m.integrated() + 33.0f) <= 0.1f, "3341-2 sine -33 dBFS -> I -33.0" + tag, String (m.integrated(), 2)); }
        { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -36, 10), sine (sr, 1000, -23, 60), sine (sr, 1000, -36, 10) }));
          check (std::abs (m.integrated() + 23.0f) <= 0.1f, "3341-3 relative gate -36/-23/-36 -> I -23.0" + tag, String (m.integrated(), 2)); }
        { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -72, 10), sine (sr, 1000, -36, 10), sine (sr, 1000, -23, 60), sine (sr, 1000, -36, 10), sine (sr, 1000, -72, 10) }));
          check (std::abs (m.integrated() + 23.0f) <= 0.1f, "3341-4 absolute + relative gate -> I -23.0" + tag, String (m.integrated(), 2)); }
        { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -26, 20), sine (sr, 1000, -20, 20.1), sine (sr, 1000, -26, 20) }));
          check (std::abs (m.integrated() + 23.0f) <= 0.1f, "3341-5 -26/-20/-26 -> I -23.0" + tag, String (m.integrated(), 2)); }
    }
    const double sr = 48000;
    { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -20, 20), sine (sr, 1000, -30, 20) }));
      check (std::abs (m.lra() - 10.0f) <= 1.0f, "3342-1 LRA -20/-30 -> 10 LU", String (m.lra(), 2)); }
    { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -20, 20), sine (sr, 1000, -15, 20) }));
      check (std::abs (m.lra() - 5.0f) <= 1.0f, "3342-2 LRA -20/-15 -> 5 LU", String (m.lra(), 2)); }
    { LoudnessMeter m; m.prepare (sr); meterBuffer (m, concat ({ sine (sr, 1000, -40, 20), sine (sr, 1000, -20, 20) }));
      check (std::abs (m.lra() - 20.0f) <= 1.0f, "3342-3 LRA -40/-20 -> 20 LU", String (m.lra(), 2)); }
    // true peak: fs/4 sine, 45 deg phase, amplitude 1.0 => samples at 0.707 (-3.01 dBFS), true peak 0 dBTP
    { LoudnessMeter m; m.prepare (sr); auto b = sine (sr, sr / 4, 0.0f, 2, MathConstants<double>::pi / 4); meterBuffer (m, b);
      check (std::abs (m.truePeakMax()) <= 0.3f, "TP fs/4 @45deg: sample peak -3.0 but true peak ~0 dBTP", String (m.truePeakMax(), 2) + " dBTP");
      check (std::abs (gainToDb (b.getMagnitude (0, b.getNumSamples())) + 3.01f) < 0.05f, "TP test signal sample peak is -3.01 dBFS"); }
    { LoudnessMeter m; m.prepare (sr); meterBuffer (m, sine (sr, 997, -6, 3));
      check (std::abs (m.truePeakMax() + 6.0f) <= 0.2f, "TP of a -6 dBFS 997 Hz sine = -6 dBTP", String (m.truePeakMax(), 2));
      check (m.correlation() > 0.99f, "correlation of identical L/R = +1", String (m.correlation(), 3)); }
}

// ---------------------------------------------------------------- chain
static ChainSettings neutral()
{
    ChainSettings s;
    s.drive = s.glow = s.body = s.glue = s.calm = 0; s.loud = 0; s.character = 0; s.wide = 1; s.air = 0;
    s.ceilingDb = 0.0f; s.truePeak = false; s.tape = 0;
    return s;
}
static AudioBuffer<float> runChain (MasterChain& ch, AudioBuffer<float> b, const ChainSettings& s, float* grMax = nullptr, int block = 512)
{
    for (int i = 0; i < b.getNumSamples(); i += block)
    {
        ChainStats st;
        ch.process (b.getWritePointer (0, i), b.getWritePointer (1, i), std::min (block, b.getNumSamples() - i), s, st);
        if (grMax) *grMax = std::max (*grMax, st.limiterGrDb);
    }
    return b;
}
static float maxDiffDelayed (const AudioBuffer<float>& in, const AudioBuffer<float>& out, int delay)
{
    float d = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = delay; i < out.getNumSamples(); ++i) d = std::max (d, std::abs (out.getSample (c, i) - in.getSample (c, i - delay)));
    return d;
}

static void testChain()
{
    const double sr = 48000;
    {
        MasterChain ch; ch.prepare (sr, 512);
        auto in = noise (sr, -20, 5);
        auto out = runChain (ch, in, neutral());
        const float d = maxDiffDelayed (in, out, ch.getLatency());
        check (d < 1.0e-6f, "Null test: neutral chain == input delayed by latency", "max diff " + String (gainToDb (d), 1) + " dB, latency " + String (ch.getLatency()));
    }
    for (bool tp : { false, true })
    {
        MasterChain ch; ch.prepare (sr, 512);
        auto s = neutral(); s.loud = 1.0f; s.ceilingDb = -1.0f; s.truePeak = tp; s.drive = 0.3f; s.glue = 0.4f;
        auto in = concat ({ noise (sr, -12, 4, 7), sine (sr, 3000, -2, 2), sine (sr, sr / 4.1, 0, 2, 0.7) });
        float gr = 0;
        auto out = runChain (ch, in, s, &gr);
        LoudnessMeter m; m.prepare (sr); meterBuffer (m, out);
        const float spk = gainToDb (std::max (out.getMagnitude (0, 0, out.getNumSamples()), out.getMagnitude (1, 0, out.getNumSamples())));
        check (spk <= -1.0f + 1e-4f, String ("Limiter: sample peak <= ceiling (-1 dB), TP ") + (tp ? "on" : "off"), String (spk, 3) + " dBFS");
        if (tp) check (m.truePeakMax() <= -1.0f + 0.15f, "Limiter TP on: true peak <= -1 dBTP (+0.15 tolerance)", String (m.truePeakMax(), 2) + " dBTP");
        else    check (m.truePeakMax() > -1.0f + 0.15f, "Limiter TP off lets inter-sample peaks through (proves TP mode matters)", String (m.truePeakMax(), 2) + " dBTP");
        check (gr > 3.0f, "Limiter is actually working (gain reduction > 3 dB)", String (gr, 1) + " dB");
    }
    {   // loudness macro raises loudness
        MasterChain a, b; a.prepare (sr, 512); b.prepare (sr, 512);
        auto in = noise (sr, -24, 6, 3);
        auto s0 = neutral(); s0.ceilingDb = -1; auto s1 = s0; s1.loud = 0.6f;
        LoudnessMeter ma, mb; ma.prepare (sr); mb.prepare (sr);
        meterBuffer (ma, runChain (a, in, s0)); meterBuffer (mb, runChain (b, in, s1));
        check (mb.integrated() - ma.integrated() > 5.0f, "LOUD 60% raises integrated loudness by > 5 LU", String (mb.integrated() - ma.integrated(), 1) + " LU");
    }
    {   // every module on at extreme settings stays finite and below ceiling
        MasterChain ch; ch.prepare (96000, 333);
        ChainSettings s; s.inDb = 12; s.dc = true; s.lowDb = 6; s.midDb = -6; s.highDb = 6; s.tape = 1; s.drive = 1; s.flavour = Flavour::Grit;
        s.glow = 1; s.body = 1; s.glue = 1; s.calm = 1; s.lowCompDb = -30; s.midCompDb = -30; s.highCompDb = -30;
        s.loud = 1; s.character = 1; s.wide = 2; s.air = 3; s.ceilingDb = -0.3f; s.truePeak = true;
        auto out = runChain (ch, noise (96000, -6, 3, 11), s, nullptr, 333);
        bool finite = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < out.getNumSamples(); ++i) finite &= std::isfinite (out.getSample (c, i));
        check (finite, "Extreme settings at 96 kHz / odd block size: output finite");
        check (out.getMagnitude (0, out.getNumSamples()) <= dbToGain (-0.3f) + 1e-4f, "Extreme settings: still under ceiling");
    }
    for (int f = 0; f < 4; ++f)
    {   // ADAA saturation aliasing: 5 kHz tone, drive 100% -> energy at the 7 kHz alias of the 5th harmonic (25k -> 48k-25k = 23k)...
        // simpler objective check: no NaN and harmonic output differs from input
        MasterChain ch; ch.prepare (sr, 512);
        auto s = neutral(); s.drive = 1.0f; s.flavour = (Flavour) f;
        auto in = sine (sr, 100, -6, 1);
        auto out = runChain (ch, in, s);
        const float d = maxDiffDelayed (in, out, ch.getLatency());
        check (d > 0.01f && std::isfinite (d), "Drive 100% flavour " + String (f) + " adds distortion", String (d, 3));
    }
}

// ---------------------------------------------------------------- processor
static void processAll (MasterItProcessor& p, AudioBuffer<float>& b, int block = 512)
{
    MidiBuffer midi;
    for (int i = 0; i < b.getNumSamples(); i += block)
    {
        const int n = std::min (block, b.getNumSamples() - i);
        AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, i, n);
        p.processBlock (view, midi);
    }
}

static void testProcessor()
{
    const double sr = 48000;
    {
        MasterItProcessor p; p.prepareToPlay (sr, 512);
        p.setParam (PID::bypass, 1.0f);
        auto in = noise (sr, -18, 3, 5); auto out = in;
        processAll (p, out);
        check (maxDiffDelayed (in, out, p.getLatencySamples()) < 1e-6f, "Bypass is latency-compensated and bit-exact",
               "latency " + String (p.getLatencySamples()) + " samples");
    }
    {
        MasterItProcessor p; p.prepareToPlay (sr, 480);
        auto in = noise (sr, -18, 4, 9); auto out = in;
        processAll (p, out, 480);
        LoudnessMeter mi, mo; mi.prepare (sr); mo.prepare (sr); meterBuffer (mi, in); meterBuffer (mo, out);
        check (mo.integrated() > mi.integrated() + 2.0f && mo.truePeakMax() <= -1.0f + 0.15f,
               "Default sound: louder than input and true peak <= -1 dBTP",
               "in " + String (mi.integrated(), 1) + " -> out " + String (mo.integrated(), 1) + " LUFS, TP " + String (mo.truePeakMax(), 2));
    }
    {   // UNITY: output loudness follows input loudness
        MasterItProcessor p; p.prepareToPlay (sr, 512);
        p.setParam (PID::unity, 1.0f); p.setParam (PID::loud, 80.0f);
        auto in = noise (sr, -20, 12, 4); auto out = in;
        processAll (p, out);
        LoudnessMeter mi, mo; mi.prepare (sr); mo.prepare (sr);
        AudioBuffer<float> inTail (2, (int) (sr * 6)), outTail (2, (int) (sr * 6));
        for (int c = 0; c < 2; ++c) { inTail.copyFrom (c, 0, in, c, in.getNumSamples() - inTail.getNumSamples(), inTail.getNumSamples());
                                       outTail.copyFrom (c, 0, out, c, out.getNumSamples() - outTail.getNumSamples(), outTail.getNumSamples()); }
        meterBuffer (mi, inTail); meterBuffer (mo, outTail);
        check (std::abs (mo.integrated() - mi.integrated()) < 1.0f, "UNITY: output loudness within 1 LU of input (LOUD 80%)",
               String (mi.integrated(), 2) + " vs " + String (mo.integrated(), 2));
    }
    {   // A/B with a reference: B audible, click-free switch, loudness match
        MasterItProcessor p; p.prepareToPlay (sr, 512);
        p.setParam (PID::playMode, 3.0f); // Manual
        p.refs.setManualPlaying (true);
        auto ref = noise (44100, -14, 30, 21); // reference at 44.1 kHz (resampled on playback)
        p.refs.loadBuffer (0, ref, 44100, "ref.wav");
        auto* t = p.refs.track (0);
        check (t != nullptr && t->integratedLufs > -20.0f && t->integratedLufs < -5.0f, "Reference analysed on load (integrated LUFS)",
               t ? String (t->integratedLufs, 2) + " LUFS" : "null");

        auto mix = noise (sr, -22, 8, 22); auto out = mix;
        processAll (p, out); // A selected, B running in the background
        const auto matched = p.matchSelectedReference();
        check (matched.has_value(), "Match B > A available after playing the mix", matched ? String (*matched, 2) + " dB" : "none");

        p.resetMeters();
        p.setParam (PID::ab, 1.0f);
        auto mix2 = noise (sr, -22, 10, 23); auto out2 = mix2;
        processAll (p, out2);
        check (std::abs (p.meterB.integrated() - p.meterA.integrated()) < 0.5f, "After Match: B integrated within 0.5 LU of A",
               "A " + String (p.meterA.integrated(), 2) + "  B " + String (p.meterB.integrated(), 2));
        LoudnessMeter mo; mo.prepare (sr); meterBuffer (mo, out2);
        check (std::abs (mo.integrated() - p.meterB.integrated()) < 0.5f, "With B selected the output is the reference stream",
               String (mo.integrated(), 2) + " vs B " + String (p.meterB.integrated(), 2));

        // click test: switch A->B mid-signal on two sines; max step must stay near the sine's own max step
        MasterItProcessor q; q.prepareToPlay (sr, 256);
        q.setParam (PID::playMode, 3.0f); q.refs.setManualPlaying (true);
        q.setParam (PID::bypass, 1.0f);
        q.refs.loadBuffer (0, sine (sr, 300, -6, 5), sr, "s.wav");
        auto a1 = sine (sr, 200, -6, 1, 1.3); processAll (q, a1, 256);
        q.setParam (PID::ab, 1.0f);
        auto a2 = sine (sr, 200, -6, 1, 1.3); processAll (q, a2, 256);
        float maxStep = 0; for (int i = 1; i < a2.getNumSamples(); ++i) maxStep = std::max (maxStep, std::abs (a2.getSample (0, i) - a2.getSample (0, i - 1)));
        const float natural = 2.0f * dbToGain (-6) * (float) std::sin (MathConstants<double>::pi * 300 / sr) * 1.5f;
        check (maxStep <= natural, "A/B switch is click-free (10 ms equal-power crossfade)", "max step " + String (maxStep, 4) + " <= " + String (natural, 4));
    }
    {   // monitoring
        MasterItProcessor p; p.prepareToPlay (sr, 512);
        p.setParam (PID::bypass, 1.0f); p.setParam (PID::monitor, 2.0f); // sides
        auto mono = sine (sr, 440, -10, 1); processAll (p, mono);
        check (mono.getMagnitude (0, 2000, mono.getNumSamples() - 2000) < 1e-6f, "Monitor SIDES cancels a mono signal");
    }
}

static void testStateAndSnapshots()
{
    MasterItProcessor p; p.prepareToPlay (48000, 512);
    p.setParam (PID::drive, 80.0f);
    p.setParam (PID::snapshot, 1.0f);                 // -> B (first visit keeps the current sound)
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    p.setParam (PID::drive, 10.0f);
    p.setParam (PID::snapshot, 0.0f);                 // -> A
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (std::abs (p.getParam (PID::drive) - 80.0f) < 0.2f, "Snapshot A restores DRIVE 80%", String (p.getParam (PID::drive), 1));
    p.setParam (PID::snapshot, 1.0f);
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (std::abs (p.getParam (PID::drive) - 10.0f) < 0.2f, "Snapshot B restores DRIVE 10%", String (p.getParam (PID::drive), 1));

    p.setParam (PID::ceiling, -2.0f); p.setParam (PID::loopOn, 1.0f); p.setParam (PID::bGain, 3.5f);
    MemoryBlock mb; p.getStateInformation (mb);
    MasterItProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    bool same = true;
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            same &= std::abs (r->getValue() - q.apvts.getParameter (r->getParameterID())->getValue()) < 1e-5f;
    check (same, "State save/restore: every parameter identical");
    q.setParam (PID::snapshot, 0.0f);
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    check (std::abs (q.getParam (PID::drive) - 80.0f) < 0.2f, "State restore keeps the other snapshots", String (q.getParam (PID::drive), 1));
}

static void testEditor (const String& pngPath)
{
    MasterItProcessor p; p.prepareToPlay (48000, 512);
    p.refs.loadBuffer (0, noise (48000, -14, 20, 3), 48000, "Demo Reference.wav");
    auto buf = noise (48000, -18, 3, 4); processAll (p, buf);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (MainView::W, MainView::H);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    check (img.getWidth() == MainView::W && img.getHeight() == MainView::H, "Editor renders at full design size");
    if (pngPath.isNotEmpty())
    {
        File f (pngPath); f.deleteFile();
        FileOutputStream os (f); PNGImageFormat png; png.writeImageToStream (img, os);
        // B view + spectrum tab too
        p.setParam (PID::ab, 1.0f);
        if (auto* e = dynamic_cast<MasterItEditor*> (ed.get())) e->view().refStrip().refresh();
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        auto img2 = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        File f2 (pngPath.replace (".png", "_B.png")); f2.deleteFile();
        FileOutputStream os2 (f2); png.writeImageToStream (img2, os2);
    }
    ed->setSize (960, 615);
    check (ed->getWidth() == 960, "Editor resizes (scaled UI)");
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    String png; bool ui = false;
    for (int i = 1; i < argc; ++i) if (String (argv[i]) == "--ui") { ui = true; if (i + 1 < argc) png = argv[i + 1]; }
    testLoudness();
    testChain();
    testProcessor();
    testStateAndSnapshots();
    if (ui) testEditor (png);
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
