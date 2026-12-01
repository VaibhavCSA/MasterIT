#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mi;

MasterItProcessor::MasterItProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MasterIt", Params::createLayout())
{
    apvts.addParameterListener (PID::snapshot, this);
    apvts.addParameterListener (PID::ab, this);
    apvts.addParameterListener (PID::refSlot, this);
}

MasterItProcessor::~MasterItProcessor()
{
    apvts.removeParameterListener (PID::snapshot, this);
    apvts.removeParameterListener (PID::ab, this);
    apvts.removeParameterListener (PID::refSlot, this);
    cancelPendingUpdate();
}

bool MasterItProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
}

void MasterItProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    chain.prepare (sr, samplesPerBlock);
    latency = chain.getLatency();
    setLatencySamples (latency);
    for (auto* m : { &meterIn, &meterA, &meterB, &unityIn, &unityOut }) m->prepare (sr);
    refs.prepare (sr);
    dry.setSize (2, samplesPerBlock);
    bufB.setSize (2, samplesPerBlock);
    for (auto& d : bypassDelay) d.assign ((size_t) std::max (1, latency), 0.0f);
    bypassPos = 0;
    abMix = getParam (PID::ab) > 0.5f ? 1.0f : 0.0f;
    lastAb = (int) getParam (PID::ab);
    rmsCoef = onePoleCoef (sr, 3.0);
}

mi::ChainSettings MasterItProcessor::readSettings() const
{
    ChainSettings s;
    auto b = [this] (const char* id) { return getParam (id) > 0.5f; };
    s.onInput = b (PID::onInput); s.onTone = b (PID::onTone); s.onColour = b (PID::onColour);
    s.onDyn = b (PID::onDyn); s.onLoud = b (PID::onLoud); s.onOut = b (PID::onOut);
    s.inDb = getParam (PID::in); s.dc = b (PID::dc);
    s.lowDb = getParam (PID::low); s.midDb = getParam (PID::mid); s.midHz = Params::midFreqHz (getParam (PID::midFreq));
    s.highDb = getParam (PID::high); s.tape = getParam (PID::tape) * 0.01f;
    s.drive = getParam (PID::drive) * 0.01f; s.flavour = (Flavour) juce::jlimit (0, 3, (int) getParam (PID::flavour));
    s.glow = getParam (PID::glow) * 0.01f; s.body = getParam (PID::body) * 0.01f;
    s.glue = getParam (PID::glue) * 0.01f; s.calm = getParam (PID::calm) * 0.01f;
    s.lowCompDb = getParam (PID::lowComp); s.midCompDb = getParam (PID::midComp); s.highCompDb = getParam (PID::highComp);
    s.loud = getParam (PID::loud) * 0.01f; s.character = getParam (PID::character);
    s.wide = getParam (PID::wide) * 0.01f; s.air = (float) (int) getParam (PID::air);
    s.ceilingDb = getParam (PID::ceiling); s.truePeak = b (PID::truePeak);
    return s;
}

void MasterItProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;
    if (dry.getNumSamples() < n) { dry.setSize (2, n, false, false, true); bufB.setSize (2, n, false, false, true); }

    if (meterResetRequested.exchange (false))
        for (auto* m : { &meterIn, &meterA, &meterB }) m->reset();

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // raw input: meter + 3 s RMS for AUTO -18
    meterIn.process (L, R, n);
    for (int i = 0; i < n; ++i) rmsAcc = rmsCoef * rmsAcc + (1.0 - rmsCoef) * 0.5 * (L[i] * L[i] + R[i] * R[i]);
    inputRmsDb3s = (float) (rmsAcc > 1e-12 ? 10.0 * std::log10 (rmsAcc) : -120.0);
    unityIn.process (L, R, n);

    // latency-compensated dry copy (used for bypass)
    for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buffer, c, 0, n);
    {
        int p = bypassPos;
        const int len = (int) bypassDelay[0].size();
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto& d = bypassDelay[c];
                const float x = dry.getSample (c, i);
                dry.setSample (c, i, d[(size_t) p]);
                d[(size_t) p] = x;
            }
            p = (p + 1) % len;
        }
        bypassPos = p;
    }

    // ---- A stream: master chain
    ChainStats stats;
    chain.process (L, R, n, readSettings(), stats);
    unityOut.process (L, R, n);

    const bool onOut = getParam (PID::onOut) > 0.5f;
    float postGainDb = onOut ? getParam (PID::out) : 0.0f;
    if (onOut && getParam (PID::unity) > 0.5f)
    {
        const float li = unityIn.shortTerm(), lo = unityOut.shortTerm();
        if (li > -60.0f && lo > -60.0f)
        {
            const float target = juce::jlimit (-24.0f, 0.0f, li - lo);
            const float k = 1.0f - std::exp (-(float) n / (float) (sr * 0.7));
            unityGainDb += (target - unityGainDb) * k;
        }
        postGainDb = unityGainDb;
    }
    else unityGainDb = 0.0f;
    if (postGainDb != 0.0f) buffer.applyGain (0, 0, n, dbToGain (postGainDb)), buffer.applyGain (1, 0, n, dbToGain (postGainDb));

    if (getParam (PID::bypass) > 0.5f)
        for (int c = 0; c < 2; ++c) buffer.copyFrom (c, 0, dry, c, 0, n);

    grLimiter = stats.limiterGrDb;
    grComp = stats.compGrDb;
    meterA.process (L, R, n);

    // ---- B stream: reference player (always rendered so both streams are measured)
    std::optional<juce::AudioPlayHead::PositionInfo> pos;
    juce::Optional<juce::AudioPlayHead::PositionInfo> hostPos;
    if (auto* ph = getPlayHead()) hostPos = ph->getPosition();
    refs.render (bufB.getWritePointer (0), bufB.getWritePointer (1), n, selectedSlot(),
                 (PlayMode) juce::jlimit (0, 3, (int) getParam (PID::playMode)), getParam (PID::loopOn) > 0.5f,
                 hostPos, getParam (PID::bGain));
    meterB.process (bufB.getReadPointer (0), bufB.getReadPointer (1), n);

    // ---- analysis feeds
    specA.push (L, R, n);
    specB.push (bufB.getReadPointer (0), bufB.getReadPointer (1), n);
    for (int i = 0; i < n; ++i)
    {
        chunkIn = std::max (chunkIn, std::max (std::abs (dry.getSample (0, i)), std::abs (dry.getSample (1, i))));
        chunkA = std::max (chunkA, std::max (std::abs (L[i]), std::abs (R[i])));
        chunkB = std::max (chunkB, std::max (std::abs (bufB.getSample (0, i)), std::abs (bufB.getSample (1, i))));
        if (++chunkFill >= WaveHistory::chunk)
        {
            const int w = wave.write.load();
            wave.in[w] = chunkIn; wave.a[w] = chunkA; wave.b[w] = chunkB;
            wave.gr[w] = stats.limiterGrDb + stats.compGrDb;
            wave.write = (w + 1) % WaveHistory::size;
            chunkIn = chunkA = chunkB = 0; chunkFill = 0;
        }
    }

    // ---- A/B switch: 10 ms equal-power crossfade, then monitoring
    const int ab = (int) getParam (PID::ab);
    if (ab != lastAb) { if (ab == 1) refs.notifyBSelected(); lastAb = ab; }
    const float target = ab == 1 ? 1.0f : 0.0f;
    const float step = 1.0f / (float) std::max (1.0, sr * 0.010);
    const int mon = (int) getParam (PID::monitor);
    const float* bL = bufB.getReadPointer (0);
    const float* bR = bufB.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        abMix = abMix < target ? std::min (target, abMix + step) : std::max (target, abMix - step);
        const float ga = std::cos (abMix * 1.5707963f), gb = std::sin (abMix * 1.5707963f);
        float l = L[i] * ga + bL[i] * gb, r = R[i] * ga + bR[i] * gb;
        switch (mon)
        {
            case 1: { const float m = 0.5f * (l + r); l = r = m; break; }
            case 2: { const float s = 0.5f * (l - r); l = s; r = -s; break; }
            case 3: r = l; break;
            case 4: l = r; break;
            default: break;
        }
        L[i] = l; R[i] = r;
    }
}

void MasterItProcessor::setParam (const juce::String& id, float plainValue)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

std::optional<float> MasterItProcessor::matchSelectedReference()
{
    auto* t = refs.track (selectedSlot());
    if (t == nullptr || ! meterA.hasIntegrated() || t->integratedLufs < -69.0f) return std::nullopt;
    auto& s = refs.slot (selectedSlot());
    // Prefer the live B measurement (exactly what you hear, after resampling); its gain is applied
    // before the meter, so remove the current match + B fader to get the raw reference loudness.
    float refLufs = t->integratedLufs;
    if (meterB.hasIntegrated()) refLufs = meterB.integrated() - s.matchGainDb.load() - getParam (PID::bGain);
    const float g = juce::jlimit (-18.0f, 18.0f, meterA.integrated() - refLufs - getParam (PID::bGain));
    s.matchGainDb = g;
    return g;
}

// Snapshots: switching stores the current faceplate into the old snapshot and loads the new one.
void MasterItProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (id == PID::snapshot && ! applyingSnapshot) { pendingSnapshot = (int) newValue; triggerAsyncUpdate(); }
    if (id == PID::refSlot) refs.notifyBSelected();
}

void MasterItProcessor::handleAsyncUpdate()
{
    const int next = pendingSnapshot.exchange (-1);
    if (next < 0 || next == currentSnapshot) return;
    juce::ValueTree cur ("Snap");
    for (auto& id : Params::snapshotIDs()) cur.setProperty (id, getParam (id), nullptr);
    snapshots[(size_t) currentSnapshot] = cur;
    currentSnapshot = next;
    if (snapshots[(size_t) next].isValid())
    {
        applyingSnapshot = true;
        for (auto& id : Params::snapshotIDs())
            if (snapshots[(size_t) next].hasProperty (id)) setParam (id, (float) snapshots[(size_t) next].getProperty (id));
        applyingSnapshot = false;
    }
}

void MasterItProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("Refs"), nullptr);
    state.removeChild (state.getChildWithName ("Snapshots"), nullptr);
    state.appendChild (refs.toValueTree(), nullptr);
    juce::ValueTree snaps ("Snapshots");
    snaps.setProperty ("current", currentSnapshot, nullptr);
    for (int i = 0; i < 3; ++i)
        if (snapshots[(size_t) i].isValid()) { auto c = snapshots[(size_t) i].createCopy(); c.setProperty ("slot", i, nullptr); snaps.appendChild (c, nullptr); }
    state.appendChild (snaps, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void MasterItProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto refsTree = state.getChildWithName ("Refs").createCopy();
    auto snaps = state.getChildWithName ("Snapshots").createCopy();
    state.removeChild (state.getChildWithName ("Refs"), nullptr);
    state.removeChild (state.getChildWithName ("Snapshots"), nullptr);
    applyingSnapshot = true;
    apvts.replaceState (state);
    applyingSnapshot = false;
    for (auto& s : snapshots) s = {};
    currentSnapshot = (int) snaps.getProperty ("current", (int) getParam (PID::snapshot));
    for (auto c : snaps) { const int i = c.getProperty ("slot", -1); if (i >= 0 && i < 3) snapshots[(size_t) i] = c.createCopy(); }
    if (refsTree.isValid())
    {
        auto doLoad = [this, refsTree] { refs.fromValueTree (refsTree); };
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) doLoad();
        else juce::MessageManager::callAsync (doLoad);
    }
}

juce::AudioProcessorEditor* MasterItProcessor::createEditor() { return new MasterItEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasterItProcessor(); }
