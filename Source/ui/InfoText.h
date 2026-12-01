#pragma once
#include <juce_core/juce_core.h>
#include "../Parameters.h"

// Help text for the "i" buttons. Each entry describes what the control actually does in
// Master It's DSP (see dsp/MasterChain.cpp), plus practical mastering tips.
namespace InfoText
{
struct Entry { const char* title; const char* what; const char* tips; };

inline const Entry* find (const juce::String& id)
{
    static const std::pair<const char*, Entry> table[] = {
        { PID::in, { "Input",
            "Gain into the whole chain (-12 to +12 dB). The saturation, compressors and limiter respond to level, so this sets how hard everything works.",
            "- Click AUTO while the loudest part plays: it sets the signal to about -18 dB RMS, the sweet spot for the chain.\n"
            "- Set Input first, then shape tone. Changing it later changes the character of every stage after it." } },
        { PID::low, { "Low",
            "Low shelf at 120 Hz, +/-6 dB. Adds warmth and weight, or thins out a heavy low end.",
            "- Small moves: +1 to +2 dB is a lot on a full mix.\n"
            "- If the kick and bass get muddy, try -1 dB here before reaching for Lo Comp." } },
        { PID::mid, { "Mid",
            "Broad bell (Q 0.7) at the Mid Hz frequency, +/-6 dB. Brings the heart of the mix forward or makes room.",
            "- Around 2-4 kHz: presence and vocal clarity. Around 300-500 Hz: boxiness (usually cut).\n"
            "- Sweep Mid Hz with a +3 dB boost to find the spot, then set the amount to taste." } },
        { PID::midFreq, { "Mid Hz",
            "Chooses the centre frequency of the Mid bell, from 200 Hz to 5 kHz.",
            "- It only matters when Mid is not at 0 dB.\n"
            "- Techno leads and hats often sit well with a small lift at 3-4 kHz." } },
        { PID::high, { "High",
            "High shelf at 6 kHz, +/-6 dB. Adds shine and air, or softens a harsh top end.",
            "- Boosting High also makes the mix measure louder (LUFS weights the highs), so A/B with UNITY on.\n"
            "- For harsh hats, cut 1 dB here or use Hi Comp instead." } },
        { PID::tape, { "Tape",
            "Tape-style EQ: a gentle bump at 60 Hz plus a soft roll-off above 12 kHz and light tape saturation. 0-100%.",
            "- 20-40% rounds off digital edges without obvious colour.\n"
            "- Pair it with a little High if the top gets too dark." } },
        { PID::drive, { "Drive",
            "Amount of saturation (Master Plan calls this Thick). Anti-aliased waveshaping adds harmonics for density and loudness without more limiting.",
            "- 10-30% is usually enough for a finished mix.\n"
            "- Watch the GR readout: more Drive often means the limiter can work less for the same loudness." } },
        { PID::flavour, { "Flavour",
            "Saturation colour: Warm (even harmonics, round), Bright (forward and open), Grit (asymmetric, edgy) or Clean (gentle, transparent).",
            "- Warm suits most house and techno masters.\n"
            "- Grit adds bite to minimal or industrial tracks. Use less Drive with it." } },
        { PID::glow, { "Glow",
            "Glues the mix together without compression: a short diffusion network blends a filtered, saturated halo back into the signal.",
            "- 20-40% makes elements feel like one record.\n"
            "- Too much smears transients. Back off if the kick loses its snap." } },
        { PID::body, { "Body",
            "Dynamic enhancer around 220 Hz that adds weight and detail. It backs off automatically when that band is already loud.",
            "- Great for thin mixes or mixes made on headphones.\n"
            "- If the low mids get boxy, reduce Body before cutting Low." } },
        { PID::glue, { "Glue",
            "Gentle stereo bus compression (2:1, soft knee, RMS detection, 10 ms attack, 150 ms release) with automatic makeup gain. Master Plan's Smooth.",
            "- 20-40% gives the classic bus-glue feel, about 1-2 dB of gain reduction.\n"
            "- More Glue means more density: compare at matched loudness (UNITY) before deciding." } },
        { PID::calm, { "Calm",
            "Reactive peak control. It only reduces sharp peaks when the peak-to-RMS (crest) is high, up to 6 dB, so the limiter gets an easier signal.",
            "- Use it when the limiter pumps or distorts on loud drums.\n"
            "- Leave it at 0% on already well-controlled mixes." } },
        { PID::lowComp, { "Lo Comp",
            "Threshold of gentle compression for the low band (below 120 Hz). 0 dB = off; lower values compress more.",
            "- Steadies uneven bass notes and kick/bass build-ups.\n"
            "- Start around -6 dB and listen for the low end to sit still, not shrink." } },
        { PID::midComp, { "Mid Comp",
            "Threshold of gentle compression for the mid band (120 Hz to 4 kHz). 0 dB = off.",
            "- Tames vocals or leads that jump out in the loud parts.\n"
            "- Small amounts only: too much makes the mix sound flat." } },
        { PID::highComp, { "Hi Comp",
            "Threshold of gentle compression for the high band (above 4 kHz). 0 dB = off.",
            "- A de-harsher for hats, claps and sibilance.\n"
            "- Lets you boost High without the top getting spiky." } },
        { PID::loud, { "Loud",
            "Pushes the mix into the true-peak limiter (0 to +14 dB). This is the main loudness control.",
            "- Use the TARGET button to set it automatically for Spotify, Apple Music, etc.\n"
            "- Watch the GR meter: 2-4 dB is clean, 6 dB or more starts to squash transients." } },
        { PID::character, { "Character",
            "Limiter character (Master Plan's Presence). Left = Soft: slower, more dynamic release. Centre = Classic. Right = Clip: blends in clipping and a faster release for punch.",
            "- Techno drums often like a little Clip (+20 to +40) for punchy kicks.\n"
            "- If it starts to crackle, move towards Soft or lower Loud." } },
        { PID::wide, { "Wide",
            "Stereo width above 150 Hz (0-200%). The low end stays mono, so the bass stays solid on club systems.",
            "- 100% = unchanged. 110-130% opens up pads and FX.\n"
            "- Check Mono in the meter panel. If the track loses energy in mono, pull Wide back." } },
        { PID::air, { "Air",
            "High-frequency 'silk' shelf at 12 kHz: Off, 1x, 2x or 3x (+1.5 dB per step).",
            "- 1x is usually enough for sheen.\n"
            "- Turn it off if the mix already has bright hats or a noisy top end." } },
        { PID::out, { "Output",
            "Output level after the limiter, 0 to -12 dB. When UNITY is on, it follows the input loudness automatically.",
            "- Leave it at 0 dB for final exports. The ceiling already protects you.\n"
            "- The TARGET button lowers it only if a quieter target cannot be reached with Loud alone." } },
        { PID::ceiling, { "Ceiling",
            "Maximum output level of the limiter (-3 to 0 dB). With TP on, it is a true-peak ceiling (dBTP), measured 4x oversampled.",
            "- -1.0 dBTP is the streaming standard (Spotify, Apple, YouTube, EBU R128).\n"
            "- Very loud masters (louder than -10 LUFS) can use -2 dBTP to survive MP3/AAC encoding." } },
        { "target", { "Streaming target (one-button mastering)",
            "Pick a platform and press MASTER. Master It sets the true-peak ceiling, then listens to your output and moves Loud (and Output) in a few passes until the integrated loudness lands within 0.3 LU of the target.",
            "- Play the loudest section (the drop) on loop while it measures: 6 s, then 4 s per pass.\n"
            "- It only sets loudness and ceiling. Your tone, colour and dynamics settings are not touched.\n"
            "- If it says max reached, add Glue, Drive or Input, or choose a quieter target." } },
    };
    for (auto& [key, e] : table)
        if (id == key) return &e;
    return nullptr;
}
} // namespace InfoText
