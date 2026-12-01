# Master It (by FEN!X)

Master It is a mastering plugin with two halves:

- **A · MIX.** A macro mastering chain in the style of Master Plan. The modules are INPUT, TONE, COLOUR, DYNAMICS, LOUDNESS and OUTPUT.
- **B · REF.** An A|B reference player in the style of Metric AB. It has 8 reference slots, Latch/Cue/Sync/Manual playback, cues, loops and loudness matching.

Formats: VST3 and Standalone on Windows and macOS, plus AU on macOS. Built with JUCE 8.0.15.

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release        # fetches JUCE 8.0.15 automatically
cmake --build build --config Release
./build/MasterItTests_artefacts/Release/MasterItTests   # 54 checks
```

To use a local JUCE checkout, pass `-DMASTERIT_JUCE_PATH=/path/to/JUCE`.

GitHub Actions (`.github/workflows/build.yml`) builds Windows and macOS on every push. Each run also executes the unit tests and pluginval at strictness 10, then uploads the plugin as an artifact.

## Install (Windows / FL Studio)

1. Copy `Master It.vst3` to `C:\Program Files\Common Files\VST3\`.
2. In FL Studio, open Options → Manage plugins → Find installed plugins.
3. Load Master It on the master channel as the **last** insert.

## Pages

- **MASTER:** the full faceplate in two rows (INPUT · TONE · COLOUR / DYNAMICS · LOUDNESS · OUTPUT), a gain view and the meters.
- **REFERENCE:** a large waveform / spectrum / ears display, 8 reference slots, playback modes, cues, loops and Match B > A.

## One-button streaming target

1. Pick a target in the header: Spotify, Apple Music, YouTube, Tidal, Amazon, Deezer, Club / DJ or Broadcast R128.
2. Press **MASTER** and play the loudest section (the drop).
3. Master It sets the true-peak ceiling, measures your output and adjusts LOUD (and OUTPUT if needed) in passes until it is within 0.3 LU of the target. Your tone and dynamics settings are not changed.

Tests prove it on a music-like signal for Spotify, Apple Music, Club and Broadcast: each lands within 0.3 LU, with TP at or below the ceiling.

## Help

Every knob has a small **i**. Click it to see what the knob does plus tips. Click it again, click anywhere else, or press Esc to close.

## Sound-match tools

```bash
MasterItTests --render mix.wav out.wav loud=60 drive=30   # any parameter id=value
MasterItTests --compare masterplan.wav masterit.wav       # loudness, TP, PSR, crest, width, octave-band tone
```

## Signal flow

```
in → INPUT (gain, DC) → TONE (shelves, mid bell, tape) → COLOUR (ADAA drive ×4 flavours, glow, body)
   → DYNAMICS (glue, calm, 3-band) → LOUDNESS (loud, character, wide, air)
   → look-ahead limiter (true-peak aware, ceiling) → OUTPUT (gain, UNITY) → meters A
reference file → resample (Lanczos-4) → match gain → meters B
A/B 10 ms equal-power crossfade → monitor (Stereo/Mono/Sides/L/R) → out
```

## Metering

- ITU-R BS.1770-4 / EBU R128 loudness: momentary, short-term and gated integrated LUFS.
- LRA per EBU Tech 3342.
- 4× oversampled true peak.
- PSR, PLR, correlation and GR.

The meters are verified against EBU Tech 3341 cases 1–5 and Tech 3342 LRA cases at 44.1, 48 and 96 kHz.

## Controls tips

- Shift-drag a knob for fine control.
- Double-click a knob to reset it.
- Double-click a knob's value to type a new one.
- On the B waveform: click to seek, drag to set a loop, and double-click to clear the loop.
- Drop audio files (wav/aiff/flac/mp3) onto the reference slots. Right-click a slot for more options.
