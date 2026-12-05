# ChipCore listening room

These are original two-bar etudes by GreasyCratez, licensed under the project's MIT license. No ROMs, samples, ripped music, backing instruments, mastering, or recordings from original hardware. Each basename has a playable MIDI clip (`.mid`), its exact ChipCore settings and frame-timed performance (`.events`), and a stereo PCM render from the same `core/instrument.h` used by the plugin (`.wav`).

Start with **05 → 06, Six Resistors**. The identical six-note rolled chords feed a single 3-8910 in 05; in 06 they feed two chips. Listen to the bottom notes near the end of each roll: Authentic steals its oldest tones; expanded has six slots and responds to velocity. The only patch difference is `stack` (Single → Dual). The WAVs are not loudness-matched: Dual averages its banks and scales level by velocity, so the expanded voicing is quieter here. Doubling is an instrument feature, not a feature of the historical chip.

- **01 Rivet Skip** — 2A03 NTSC, narrow pulse; little clipped pickups into bent, held melody notes.
- **02 Counterwalk** — 2A07 PAL, triangle bass; octave jabs against long low notes. This is a different part, not a controlled regions comparison.
- **03 Paper Ferry** — DMG wave lane, an original built-in wavetable carries the longer notes.
- **04 Staple Rattle** — CGB noise lane, a syncopated two-bar percussion break.
- **05 / 06 Six Resistors** — 3-8910 tone-channel Authentic / expanded comparison.
- **07 Three Terminals** — 76489 tone plus four-step pitch macro, locked to the clip's 150 BPM tempo.
- **08 Loose Contact** — the notes from 01 rerouted through a four-step macro with BENT row and tick faults. Compare the pitch path and timing; this is a musical variation, not a hardware test.

To play the MIDI on a track, load ChipCore's **Boot Pulse** program, then apply the `0 param` edits at the top of the matching `.events` file. Use 150 BPM, no quantize, transpose, groove, FX or velocity editing. MIDI carries the note, velocity, pitch-wheel and tempo data. The patch edits are also embedded as descriptive MIDI text, not SysEx or automatic plugin parameter changes. Each clip includes a half-beat of tail. The WAV is stereo by file format; physical mono lanes are not artificially widened.

## Reproduce the audio

From `plugins/ChipCore`, on a machine with a native C++17 compiler and Python 3 (WSL example):

```sh
g++ -std=c++17 -O2 tools/offline_renderer.cpp -o /tmp/chipcore-render
python3 tools/demos.py --render /tmp/chipcore-render
python3 tools/demos.py --check /tmp/chipcore-render
```

`--render` regenerates all three formats from the compositions in `tools/demos.py`; `--sources` writes only the MIDI and scores. The renderer does not need the MPC SDK, a DAW, a MIDI driver, or audio hardware. The generator independently decodes the MIDI track and checks every note, bend, patch tag, tempo and end-of-track time against the renderer score. `--check` rebuilds in a temporary directory, compares shipped bytes, checks audibility/channel format/duration, distinguishes the A/B pair, and exercises parser failures, sample offsets and overwrite protection. Deterministic means repeatable on the same core, compiler, flags and platform; floating-point builds on other platforms need not reproduce identical PCM bytes. The distributed WAVs were last regenerated with native x86-64 Windows Clang 22.1.8 (SDK Zig, CMake/Ninja Release `-O3 -DNDEBUG`); use `--render` then `--check` to verify local repeatability with a different compiler.

## Render your own score

`offline_renderer INPUT.events NEW_OUTPUT.wav`. The output path must not already exist. On failure it returns nonzero and does not publish an incomplete WAV.

```text
# absolute offsets in stereo frames, counted from zero
chipcore 1 44100 44100
0 tempo 150
0 program 0
0 param chip 4
0 param stack 1
101 on 60 108
10003 bend 10240
20000 cc 64 127
22050 off 60
25000 bend 8192
32001 cc 64 0
```

The first non-comment line is `chipcore 1 RATE FRAMES`. `RATE` is an integer 22050–192000 Hz and `FRAMES` is the exact positive output length, including any desired silence/tail. No automatic tail detection or sample-rate conversion. Subsequent lines begin with an **absolute integer frame** in `[0, FRAMES)`. Lines must be in non-decreasing order. Events at the same frame are applied in file order before rendering that sample, even in the middle of a render block.

- `on NOTE VELOCITY` / `off NOTE`: MIDI values 0–127; note-on with velocity zero is note-off.
- `bend VALUE`: raw 14-bit pitch wheel 0–16383, 8192 centered, converted exactly like the MPC wrapper.
- `cc NUMBER VALUE`: CC64 sustain (64–127 down); CC120/123 reset sounding/held notes as in the MPC wrapper. Other controllers are rejected. To change gain use `param vol ...`.
- `param ID VALUE`: stable id from `core/patch.h`, value in **plain units** and within the published range. Stepped controls require integer positions (e.g. `stack 0` Authentic, `stack 1` expanded).
- `program N`: zero-based factory program; sets its full patch at that offset.
- `tempo BPM`: 1–1000. Drives the host-sync tracker clock; does not rescale frame offsets. Initial tempo is 120; initial patch is the parameter defaults.

Blank lines are ignored, `#` starts a comment, and a final newline is optional. Limits: 4 MiB regular input file, 512 bytes per line before LF, 65,536 events, 600 seconds. Unsigned integers are decimal. Invalid numbers, non-finite floats, unknown ids/opcodes, trailing tokens, bad ordering and out-of-bounds offsets are errors. Classic RIFF permits at most `floor((UINT32_MAX - 36) / 4)` stereo PCM16 frames; the renderer checks this before the tighter duration limit. The PCM payload is streamed in blocks of at most 128 frames, written little-endian without dither, normalisation or other processing. Non-finite core output is an error; finite samples outside full scale are saturated and counted.
