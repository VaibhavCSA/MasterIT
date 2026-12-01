#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Parameters.h"
#include <atomic>
#include <array>

// The B stream: up to 8 reference tracks, Metric AB-style playback.
//
// Threads:
//  - decoding + analysis runs on a background ThreadPool, never on the audio thread
//  - a loaded Track is published to the audio thread through an atomic raw pointer; the
//    message thread owns every Track (current + a graveyard), so the audio thread never frees memory
//  - per-slot cue / loop / gain values are atomics written by the UI and read by the audio thread
namespace mi
{
struct RefTrack
{
    juce::AudioBuffer<float> audio;     // stereo, file sample rate
    double sampleRate = 44100;
    juce::File file;
    float integratedLufs = -120.0f, truePeakDb = -120.0f, lra = 0.0f;
    std::vector<float> overview;        // 2048 peak values 0..1 for the UI
    double lengthSeconds() const { return audio.getNumSamples() / sampleRate; }
};

enum class PlayMode { Latch = 0, Cue, Sync, Manual };

struct RefSlot
{
    std::atomic<RefTrack*> track { nullptr };
    std::array<std::atomic<double>, 4> cue { -1.0, -1.0, -1.0, -1.0 }; // seconds, -1 = unset
    std::atomic<int> selectedCue { 0 };
    std::atomic<double> loopStart { 0.0 }, loopEnd { 0.0 };            // seconds; end <= start = no loop region
    std::atomic<float> matchGainDb { 0.0f };
    std::atomic<double> position { 0.0 };                               // seconds (audio thread writes)
    std::atomic<bool> loading { false };
};

class ReferencePlayer : private juce::Timer
{
public:
    ReferencePlayer();
    ~ReferencePlayer() override;

    // message thread --------------------------------------------------------
    void loadFile (int slot, const juce::File& file, std::function<void()> onDone = {});
    void loadBuffer (int slot, juce::AudioBuffer<float> audio, double sampleRate, const juce::String& name); // tests
    void clearSlot (int slot);
    RefSlot& slot (int i) { return slots[(size_t) juce::jlimit (0, Params::numRefSlots - 1, i)]; }
    const RefTrack* track (int i) const { return slots[(size_t) juce::jlimit (0, Params::numRefSlots - 1, i)].track.load(); }
    juce::String slotName (int i) const;

    void requestSeek (int slotIndex, double seconds) { pendingSeekSlot = slotIndex; pendingSeek = seconds; }
    void setManualPlaying (bool p) { manualPlaying = p; }
    bool isManualPlaying() const { return manualPlaying.load(); }
    bool isPlaying() const { return playingNow.load(); }
    void notifyBSelected() { bSelectedEvent = true; }          // A->B toggle or slot click (Cue mode)

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);
    std::function<void()> onTrackLoaded;                        // called on the message thread

    // audio thread ----------------------------------------------------------
    void prepare (double hostSampleRate) { hostSr = hostSampleRate; }
    // Renders the reference into l/r (replaces content). gainDb = global B fader.
    void render (float* l, float* r, int num, int slotIndex, PlayMode mode, bool loopOn,
                 const juce::Optional<juce::AudioPlayHead::PositionInfo>& host, float gainDb);

private:
    void timerCallback() override;
    void publish (int slot, std::unique_ptr<RefTrack> t);

    std::array<RefSlot, Params::numRefSlots> slots;
    juce::OwnedArray<RefTrack> owned;
    struct Dead { std::unique_ptr<RefTrack> t; juce::uint32 when; };
    std::vector<Dead> graveyard;
    juce::ThreadPool pool { 1 };
    juce::AudioFormatManager formats;

    double hostSr = 48000;
    std::atomic<bool> manualPlaying { false }, playingNow { false }, bSelectedEvent { false };
    std::atomic<int> pendingSeekSlot { -1 };
    std::atomic<double> pendingSeek { -1.0 };
    int lastSlot = -1;
    float smoothGain = 1.0f;
    bool wasPlaying = false;
    float fade = 0.0f; // short fade-in after jumps to avoid clicks
    std::shared_ptr<int> alive = std::make_shared<int> (0);
};

// Offline analysis used for every loaded reference (and the tests).
void analyseTrack (RefTrack& t);
}
