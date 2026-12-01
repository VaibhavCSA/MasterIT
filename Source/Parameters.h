#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// All automatable parameters. IDs are stable: never rename (sessions store them).
namespace PID
{
    // INPUT
    inline constexpr auto in = "in", dc = "dc";
    // TONE
    inline constexpr auto low = "low", mid = "mid", midFreq = "mfq", high = "high", tape = "tape";
    // COLOUR
    inline constexpr auto drive = "drive", flavour = "flav", glow = "glow", body = "body";
    // DYNAMICS
    inline constexpr auto glue = "glue", calm = "calm", lowComp = "lc", midComp = "mc", highComp = "hc";
    // LOUDNESS
    inline constexpr auto loud = "loud", character = "char", wide = "wide", air = "air";
    // OUTPUT
    inline constexpr auto out = "out", ceiling = "ceil", unity = "unity", truePeak = "tp";
    // module enables
    inline constexpr auto onInput = "on_input", onTone = "on_tone", onColour = "on_color",
                          onDyn = "on_dyn", onLoud = "on_loud", onOut = "on_out";
    // global / reference
    inline constexpr auto bypass = "bypass", ab = "ab", monitor = "monitor", bGain = "bgain",
                          snapshot = "snapshot", refSlot = "refslot", playMode = "playmode", loopOn = "loopon";
}

namespace Params
{
    inline constexpr int numRefSlots = 8;

    // Parameters that belong to a snapshot (the faceplate), i.e. "the sound".
    inline const juce::StringArray& snapshotIDs()
    {
        static const juce::StringArray ids {
            PID::in, PID::dc, PID::low, PID::mid, PID::midFreq, PID::high, PID::tape,
            PID::drive, PID::flavour, PID::glow, PID::body,
            PID::glue, PID::calm, PID::lowComp, PID::midComp, PID::highComp,
            PID::loud, PID::character, PID::wide, PID::air,
            PID::out, PID::ceiling, PID::unity, PID::truePeak,
            PID::onInput, PID::onTone, PID::onColour, PID::onDyn, PID::onLoud, PID::onOut };
        return ids;
    }

    inline float midFreqHz (float norm) { return 200.0f * std::pow (25.0f, norm); }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;
        int v = 1; // parameter version hint for hosts

        auto dB = [] (float x, int) { return (x > 0.0f ? "+" : "") + String (x, 1) + " dB"; };
        auto pct = [] (float x, int) { return String (roundToInt (x)) + "%"; };
        auto addF = [&] (const char* id, const char* name, float lo, float hi, float def, float step,
                         std::function<String (float, int)> txt, float skewCentre = 0.0f)
        {
            NormalisableRange<float> r (lo, hi, step);
            if (skewCentre != 0.0f) r.setSkewForCentre (skewCentre);
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, v }, name, r, def,
                AudioParameterFloatAttributes().withStringFromValueFunction (std::move (txt))));
        };
        auto addB = [&] (const char* id, const char* name, bool def)
        { layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, v }, name, def)); };
        auto addC = [&] (const char* id, const char* name, StringArray items, int def)
        { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, v }, name, items, def)); };

        addF (PID::in, "Input", -12.f, 12.f, 0.f, 0.01f, dB);
        addB (PID::dc, "DC Block", false);

        addF (PID::low, "Low", -6.f, 6.f, 0.f, 0.01f, dB);
        addF (PID::mid, "Mid", -6.f, 6.f, 0.f, 0.01f, dB);
        addF (PID::midFreq, "Mid Freq", 0.f, 1.f, 0.5f, 0.001f, [] (float x, int)
        { auto f = midFreqHz (x); return f >= 1000.f ? String (f / 1000.f, 1) + "k" : String (roundToInt (f)) + " Hz"; });
        addF (PID::high, "High", -6.f, 6.f, 0.f, 0.01f, dB);
        addF (PID::tape, "Tape", 0.f, 100.f, 0.f, 0.1f, pct);

        addF (PID::drive, "Drive", 0.f, 100.f, 20.f, 0.1f, pct);
        addC (PID::flavour, "Flavour", { "Warm", "Bright", "Grit", "Clean" }, 0);
        addF (PID::glow, "Glow", 0.f, 100.f, 30.f, 0.1f, pct);
        addF (PID::body, "Body", 0.f, 100.f, 25.f, 0.1f, pct);

        addF (PID::glue, "Glue", 0.f, 100.f, 30.f, 0.1f, pct);
        addF (PID::calm, "Calm", 0.f, 100.f, 0.f, 0.1f, pct);
        addF (PID::lowComp, "Low Comp", -30.f, 0.f, 0.f, 0.1f, dB);
        addF (PID::midComp, "Mid Comp", -30.f, 0.f, 0.f, 0.1f, dB);
        addF (PID::highComp, "High Comp", -30.f, 0.f, 0.f, 0.1f, dB);

        addF (PID::loud, "Loud", 0.f, 100.f, 40.f, 0.1f, pct);
        addF (PID::character, "Character", -1.f, 1.f, 0.f, 0.01f, [] (float x, int)
        { return String (x < -0.33f ? "Soft " : x > 0.33f ? "Clip " : "Classic ") + String (roundToInt (x * 100)); });
        addF (PID::wide, "Wide", 0.f, 200.f, 100.f, 0.1f, pct);
        addC (PID::air, "Air", { "Off", "1x", "2x", "3x" }, 0);

        addF (PID::out, "Output", -12.f, 0.f, 0.f, 0.01f, dB);
        addF (PID::ceiling, "Ceiling", -3.f, 0.f, -1.f, 0.01f, dB);
        addB (PID::unity, "Unity", false);
        addB (PID::truePeak, "True Peak", true);

        addB (PID::onInput, "Input On", true);
        addB (PID::onTone, "Tone On", true);
        addB (PID::onColour, "Colour On", true);
        addB (PID::onDyn, "Dynamics On", true);
        addB (PID::onLoud, "Loudness On", true);
        addB (PID::onOut, "Output On", true);

        addB (PID::bypass, "Bypass", false);
        addC (PID::ab, "A/B", { "A Mix", "B Reference" }, 0);
        addC (PID::monitor, "Monitor", { "Stereo", "Mono", "Sides", "Left", "Right" }, 0);
        addF (PID::bGain, "B Gain", -18.f, 18.f, 0.f, 0.1f, dB);
        addC (PID::snapshot, "Snapshot", { "A", "B", "C" }, 0);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { PID::refSlot, v }, "Reference Slot", 1, numRefSlots, 1));
        addC (PID::playMode, "Playback Mode", { "Latch", "Cue", "Sync", "Manual" }, 0);
        addB (PID::loopOn, "Loop", false);
        return layout;
    }
}
