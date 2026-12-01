#include "ReferencePlayer.h"
#include "../meter/LoudnessMeter.h"
#include "../dsp/Filters.h"

namespace mi
{
void analyseTrack (RefTrack& t)
{
    LoudnessMeter meter;
    meter.prepare (t.sampleRate);
    const int n = t.audio.getNumSamples(), block = 4096;
    for (int i = 0; i < n; i += block)
    {
        const int len = std::min (block, n - i);
        meter.process (t.audio.getReadPointer (0, i), t.audio.getReadPointer (1, i), len);
    }
    t.integratedLufs = meter.integrated();
    t.truePeakDb = meter.truePeakMax();
    t.lra = meter.lra();

    const int pts = 2048;
    t.overview.assign (pts, 0.0f);
    if (n > 0)
        for (int p = 0; p < pts; ++p)
        {
            const int a = (int) ((long long) n * p / pts), b = std::max (a + 1, (int) ((long long) n * (p + 1) / pts));
            float mx = 0;
            for (int c = 0; c < 2; ++c) mx = std::max (mx, t.audio.getMagnitude (c, a, std::min (b, n) - a));
            t.overview[(size_t) p] = std::min (1.0f, mx);
        }
}

ReferencePlayer::ReferencePlayer()
{
    formats.registerBasicFormats();
    startTimer (500);
}

ReferencePlayer::~ReferencePlayer()
{
    stopTimer();
    pool.removeAllJobs (true, 10000);
    for (auto& s : slots) s.track = nullptr;
}

juce::String ReferencePlayer::slotName (int i) const
{
    const auto& s = slots[(size_t) juce::jlimit (0, Params::numRefSlots - 1, i)];
    if (s.loading.load()) return "Loading...";
    if (auto* t = s.track.load()) return t->file.getFileNameWithoutExtension();
    return {};
}

void ReferencePlayer::publish (int slotIndex, std::unique_ptr<RefTrack> t)
{
    auto& s = slot (slotIndex);
    if (auto* old = s.track.exchange (t.get()))
    {
        // keep the old track alive for 2 s: the audio thread may still be reading it this block
        const int idx = owned.indexOf (old);
        if (idx >= 0) graveyard.push_back ({ std::unique_ptr<RefTrack> (owned.removeAndReturn (idx)), juce::Time::getMillisecondCounter() });
    }
    owned.add (t.release());
    s.loading = false;
    s.position = 0.0;
    if (onTrackLoaded) onTrackLoaded();
}

void ReferencePlayer::loadFile (int slotIndex, const juce::File& file, std::function<void()> onDone)
{
    auto& s = slot (slotIndex);
    s.loading = true;
    std::weak_ptr<int> token = alive;
    pool.addJob ([this, slotIndex, file, onDone, token]
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        std::unique_ptr<RefTrack> t;
        if (reader != nullptr && reader->lengthInSamples > 0)
        {
            const auto maxLen = (juce::int64) (reader->sampleRate * 60.0 * 20.0); // 20 minute cap
            const int len = (int) std::min (reader->lengthInSamples, maxLen);
            t = std::make_unique<RefTrack>();
            t->audio.setSize (2, len);
            reader->read (&t->audio, 0, len, 0, true, true);
            if (reader->numChannels == 1) t->audio.copyFrom (1, 0, t->audio, 0, 0, len);
            t->sampleRate = reader->sampleRate;
            t->file = file;
            analyseTrack (*t);
        }
        auto* raw = t.release();
        juce::MessageManager::callAsync ([this, slotIndex, raw, onDone, token]
        {
            if (token.expired()) { delete raw; return; }
            if (raw != nullptr) publish (slotIndex, std::unique_ptr<RefTrack> (raw));
            else slot (slotIndex).loading = false;
            if (onDone) onDone();
        });
    });
}

void ReferencePlayer::loadBuffer (int slotIndex, juce::AudioBuffer<float> audio, double sampleRate, const juce::String& name)
{
    auto t = std::make_unique<RefTrack>();
    t->audio = std::move (audio);
    if (t->audio.getNumChannels() == 1) { t->audio.setSize (2, t->audio.getNumSamples(), true); t->audio.copyFrom (1, 0, t->audio, 0, 0, t->audio.getNumSamples()); }
    t->sampleRate = sampleRate;
    t->file = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    analyseTrack (*t);
    publish (slotIndex, std::move (t));
}

void ReferencePlayer::clearSlot (int slotIndex)
{
    auto& s = slot (slotIndex);
    if (auto* old = s.track.exchange (nullptr))
    {
        const int idx = owned.indexOf (old);
        if (idx >= 0) graveyard.push_back ({ std::unique_ptr<RefTrack> (owned.removeAndReturn (idx)), juce::Time::getMillisecondCounter() });
    }
    for (auto& c : s.cue) c = -1.0;
    s.loopStart = 0.0; s.loopEnd = 0.0; s.matchGainDb = 0.0f; s.position = 0.0;
    if (onTrackLoaded) onTrackLoaded();
}

void ReferencePlayer::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [now] (const Dead& d) { return now - d.when > 2000; }), graveyard.end());
}

void ReferencePlayer::render (float* l, float* r, int num, int slotIndex, PlayMode mode, bool loopOn,
                              const juce::Optional<juce::AudioPlayHead::PositionInfo>& host, float gainDb)
{
    auto& s = slot (slotIndex);
    auto* t = s.track.load();
    std::fill (l, l + num, 0.0f); std::fill (r, r + num, 0.0f);
    if (t == nullptr || t->audio.getNumSamples() < 4) { playingNow = false; return; }

    const bool hostKnown = host.hasValue();
    const bool hostPlaying = hostKnown && host->getIsPlaying();
    bool playing = mode == PlayMode::Manual || ! hostKnown ? manualPlaying.load() : hostPlaying;

    double pos = s.position.load() * t->sampleRate; // in file samples
    const double len = t->audio.getNumSamples();
    bool jumped = false;

    if (slotIndex != lastSlot) { lastSlot = slotIndex; jumped = true; }
    if (bSelectedEvent.exchange (false) && mode == PlayMode::Cue)
    {
        const double c = s.cue[(size_t) juce::jlimit (0, 3, s.selectedCue.load())].load();
        pos = (c >= 0 ? c : 0.0) * t->sampleRate; jumped = true;
    }
    if (pendingSeekSlot.load() == slotIndex)
    {
        const double sk = pendingSeek.exchange (-1.0);
        pendingSeekSlot = -1;
        if (sk >= 0) { pos = sk * t->sampleRate; jumped = true; }
    }
    if (mode == PlayMode::Sync && hostKnown)
    {
        if (auto secs = host->getTimeInSeconds())
        {
            const double target = std::max (0.0, *secs) * t->sampleRate;
            if (std::abs (target - pos) > t->sampleRate * 0.02) { pos = target; jumped = true; } // re-sync on locate
        }
    }
    if (jumped) fade = 0.0f;

    const double ls = s.loopStart.load() * t->sampleRate, le = s.loopEnd.load() * t->sampleRate;
    const bool loop = loopOn && le > ls + 64;
    const double step = t->sampleRate / hostSr;
    const float targetGain = dbToGain (gainDb + s.matchGainDb.load());
    const float fadeStep = 1.0f / (float) std::max (1.0, hostSr * 0.005);
    const float* src[2] = { t->audio.getReadPointer (0), t->audio.getReadPointer (1) };

    if (playing)
    {
        if (loop && (pos < ls || pos >= le)) pos = ls;
        for (int i = 0; i < num; ++i)
        {
            if (pos >= len - 2) { if (loop) pos = ls; else { playing = false; break; } }
            const int i0 = (int) pos; const float f = (float) (pos - i0);
            float lanczos[8]; float wsum = 0.0f;
            for (int k = -3; k <= 4; ++k)
            {
                const float t = (float) k - f;
                const float w = std::abs (t) < 1.0e-6f ? 1.0f : 4.0f * std::sin (juce::MathConstants<float>::pi * t) * std::sin (juce::MathConstants<float>::pi * t / 4.0f)
                                                               / (juce::MathConstants<float>::pi * juce::MathConstants<float>::pi * t * t);
                lanczos[k + 3] = w; wsum += w;
            }
            for (auto& w : lanczos) w /= wsum;
            for (int c = 0; c < 2; ++c)
            {
                // Lanczos (a = 4) windowed-sinc interpolation: flat to ~20 kHz for 44.1 -> 48 kHz
                const float* d = src[c];
                float y = 0.0f;
                if (f < 1.0e-6f) y = d[i0];
                else
                    for (int k = -3; k <= 4; ++k)
                    {
                        const int idx = juce::jlimit (0, (int) len - 1, i0 + k);
                        y += d[idx] * lanczos[k + 3];
                    }
                (c == 0 ? l : r)[i] = y;
            }
            smoothGain += (targetGain - smoothGain) * 0.002f;
            fade = std::min (1.0f, fade + fadeStep);
            l[i] *= smoothGain * fade; r[i] *= smoothGain * fade;
            pos += step;
            if (loop && pos >= le) { pos = ls; fade = 0.0f; }
        }
    }
    playingNow = playing;
    s.position = std::clamp (pos, 0.0, len) / t->sampleRate;
}

juce::ValueTree ReferencePlayer::toValueTree() const
{
    juce::ValueTree v ("Refs");
    for (int i = 0; i < Params::numRefSlots; ++i)
    {
        const auto& s = slots[(size_t) i];
        auto* t = s.track.load();
        if (t == nullptr) continue;
        juce::ValueTree e ("Slot");
        e.setProperty ("index", i, nullptr);
        e.setProperty ("path", t->file.getFullPathName(), nullptr);
        e.setProperty ("loopStart", s.loopStart.load(), nullptr);
        e.setProperty ("loopEnd", s.loopEnd.load(), nullptr);
        e.setProperty ("match", s.matchGainDb.load(), nullptr);
        e.setProperty ("selCue", s.selectedCue.load(), nullptr);
        for (int c = 0; c < 4; ++c) e.setProperty ("cue" + juce::String (c), s.cue[(size_t) c].load(), nullptr);
        v.appendChild (e, nullptr);
    }
    return v;
}

void ReferencePlayer::fromValueTree (const juce::ValueTree& v)
{
    for (auto e : v)
    {
        const int i = e.getProperty ("index", -1);
        if (i < 0 || i >= Params::numRefSlots) continue;
        const juce::File f (e.getProperty ("path").toString());
        auto& s = slot (i);
        s.loopStart = (double) e.getProperty ("loopStart", 0.0);
        s.loopEnd = (double) e.getProperty ("loopEnd", 0.0);
        s.matchGainDb = (float) e.getProperty ("match", 0.0f);
        s.selectedCue = (int) e.getProperty ("selCue", 0);
        for (int c = 0; c < 4; ++c) s.cue[(size_t) c] = (double) e.getProperty ("cue" + juce::String (c), -1.0);
        if (f.existsAsFile()) loadFile (i, f);
    }
}
}
