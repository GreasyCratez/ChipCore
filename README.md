# ChipCore (CHIP//CORE)

ChipCore is a chiptune instrument for standalone MPCs. It plays eleven sound-chip models through one tracker-style driver.

**In plain words:** pick a chip on MAIN (a games console, a home computer, a 1-bit speaker...). Your keys play that chip's real channels, with its limits: few notes at once, its own waveforms, its own way of making chords and drums. The CHIP page then shows that chip's own registers (the settings the chip really had), and they change when you change the chip. ARP makes chords the way old games did, by switching notes on one channel very fast. FX adds grit, a filter and an echo after any chip.

![ChipCore MAIN page](docs/screenshots/chipcore.png)

The chips:

- **2A03 NTSC** and **2A07 PAL**: NES-style pulse, triangle and noise channels.
- **Pocket DMG** and **Pocket CGB**: Game Boy-style pulse, wave RAM and noise channels.
- **3-8910**: AY-3-8910-style three-channel PSG with its shared noise and envelope.
- **76489**: SN76489-style three-channel PSG with its noise channel.
- **KEYGEN**: an original four-channel tracker synth in the style of 1990s keygen music.
- **2612 FM**: YM2612-style 4-operator FM of 16-bit consoles, with the 9-bit DAC, channel-3 metal tones and DAC drums.
- **6581**: a three-voice home-computer synth in the style of the 6581: combined waveforms, ring mod, ADSR and one resonant filter.
- **Beeper**: a 1-bit speaker. Chords are notes taking turns; drums are clicks.
- **Block 25**: the note-block sound of a block-building game: plucked FM tones in a 25-key range, started on a 20 Hz game tick.

Each key takes one real channel of the chip. A 50 Hz replay (or another clock) writes the chip registers. A 4-step tracker table, a chord arpeggiator, vibrato, glide, mono, an effects bus, DIP switches and a circuit-bent page work on every chip. Three 8-step macro lanes (volume, pitch, shape) play per note, like tracker instrument macros. There are 64 programs. ChipCore uses no ROMs, samples or game music.

Not affiliated with or endorsed by the makers of the original hardware.

## Requirements

- MPC OS 3.10.1 or later.
- On the MPC, set **Preferences > Enhancements (Beta) > Enable Enhancements** and **External Plugin Support** to on.
- ChipCore is an instrument. It does not run on the MPC Sample.

## Install

**With the OpenMPC Plugin Manager:** find ChipCore (id `chipcore`) in the [OpenMPC catalog](https://open-mpc.github.io/). Select it, push **Apply**, then let the MPC restart.

**By hand:**

1. Download `ChipCore-<version>-mpc-sdk.zip` from the [Releases](../../releases) page.
2. Unzip it.
3. Copy the folder `GreasyCratez - VST - ChipCore` into the folder `VST2 Plugins` at the root of an MPC drive.
4. Restart the MPC.
5. Add ChipCore to a plugin track: **External VST Plugins > GreasyCratez > ChipCore**.

One folder works on all models (32-bit and 64-bit). To remove ChipCore, delete the folder.

## Pages and Q-Links

ChipCore has eight pages. The Q-Link banks are rows (`RowTopDown`): bank 1 is the top row, bank 2 the next row, left to right. ARP and CHIP have a third bank. The full description of each control is in the [manual](docs/MANUAL.md).

| Page | Bank 1 | Bank 2 | Bank 3 |
|---|---|---|---|
| MAIN | Volume, Level, Shape, Decay | Noise Rate, Chip, Lane, Stack | |
| ARP | Step 1, Step 2, Step 3, Step 4 | Length, Ticks, Clock, Run | Arp Mode, Arp Order, Vibrato, Vib Speed |
| CHIP | Chip A, Chip B, Chip C, Chip D | Chip E, Chip F, Chip G, Chip H | Serial, PWM Depth, Filter Sweep, Sweep Time (KEYGEN) |
| FX | Echo, Echo Ticks, Echo Fdbk, Echo Damp | Crush, Downsample, Cutoff, Resonance | |
| DIPS | Velocity, Mono, Glide, Bounce (DSW1) | Key Sync, LED Filter, Wide, Echo Pong (DSW2) | |
| BENT | Clock Lift, Data Line, Row Short, Tick Drag | Gate Tear, Bus Bleed, Pins, Bend | |
| MACRO | Vol Step 1 to 4 | Vol Step 5 to 8 | Pitch Step 1 to 4; bank 4: Pitch Step 5 to 8 |
| MACRO 2 | Shape Step 1 to 4 | Shape Step 5 to 8 | Vol Macro, Pitch Macro, Shape Macro, Macro Speed |

On MAIN, you can also touch a line of the chip menu to select the chip.

**CHIP follows the chip.** Chip A to Chip H are eight register slots. Their names, values and screens change with the selected chip (for example DUTY SEQ, HW ENVELOPE and SWEEP on the 2A03; ALGORITHM, FEEDBACK and the envelope rates on the 2612 FM; the ADSR and the filter on the 6581). A slot that a chip does not have shows NO REGISTER and does nothing. On KEYGEN, the top row of the screen shows Serial, PWM Depth, Filter Sweep and Sweep Time, which are on Q-Link bank 3. Each chip keeps the same eight values: they are not saved per chip.

Program Mode Q-Links 1 to 16: Volume, Chip, Lane, Shape, Stack, Level, Noise Rate, Decay, Step 1, Step 2, Step 3, Step 4, Length, Ticks, Clock, Run.

| | | |
|---|---|---|
| ![MAIN](docs/skin-preview/ChipCore%20-%20MAIN.png) | ![ARP](docs/skin-preview/ChipCore%20-%20ARP.png) | ![CHIP](docs/skin-preview/ChipCore%20-%20CHIP.png) |
| ![FX](docs/skin-preview/ChipCore%20-%20FX.png) | ![DIPS](docs/skin-preview/ChipCore%20-%20DIPS.png) | ![BENT](docs/skin-preview/ChipCore%20-%20BENT.png) |

## Tested on

From [tested.json](tested.json):

| Version | Device | MPC OS | Date |
|---|---|---|---|
| 0.2.0 | MPC Key 61 | 3.10.1.12 | 2026-12-05 |
| 0.3.0 | MPC Key 61 | 3.10.1.12 | 2026-12-06 |
| 0.3.2 | MPC Key 61 | 3.10.1.12 | 2026-12-14 |
| 0.4.0 | MPC Key 61 | 3.11.0.12 | 2026-12-17 |

0.4.1 only adds the Sounds mode tile and Track Edit icon to 0.4.0, which was tested on the MPC Key 61; 0.4.1 itself has not been on an MPC.

The 64-bit library was tested on a computer only (SDK validator and host simulator). CPU use on the MPC was not measured.

## Build from source

Put this folder in `plugins/ChipCore` of the [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk), or set `MPC_SDK` to the SDK folder. Then run `python tools/build_all.py` from this folder.

The output is `build/GreasyCratez - VST - ChipCore`. A desktop VST3 build of the same engine is in [desktop/](desktop/README.md).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, Copyright (c) 2026 GreasyCratez ([LICENSE](LICENSE)). Some chip units adapt MIT and BSD-3-Clause code. The credits and full notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The fonts are SIL OFL 1.1 (`tools/fonts/`).

## Changes

- **0.4.1** (2026-12-21): Sounds mode tile and Track Edit icon added. Sound, parameters and Q-Links unchanged. Tested as 0.4.0 on the MPC Key 61 (2026-12-17).
- **0.4.0** (2026-12-14): Macro lanes. Two new pages, MACRO and MACRO 2: three 8-step lanes (volume, pitch, shape) that every note plays by itself, one step every Macro Speed ticks, each with Off, Once or Loop 1 to 8. Off by default, so older programs sound the same. 28 parameters (56 to 83) and 8 programs (57 to 64) added at the end. Tested on the MPC Key 61 (2026-12-17).
- **0.3.3** (2026-12-14): Hitting the same note again hard no longer pops: a key that is still sounding keeps its phase, envelope and chip state (and the output is bridged over about half a millisecond), where before it restarted from zero in one sample. The KEYGEN programs 17 to 29 (Serial Valid to Bad Checksum, including Copper Bars) sat about 4.5 dB to the left because the Wide matrix puts the first channel's note left; each is now tilted to the centre (measured per program, kept spread). Parameters, order and sound design unchanged.
- **0.3.2** (2026-12-12): picking a preset in the MPC's PRESET menu now moves the knobs on the screen to the preset's values. Before, the sound changed but the knobs kept showing the old settings. Sound and parameters unchanged.
- **0.3.0** (2026-12-05): Four new chips: 2612 FM, 6581, Beeper and Block 25. The KEYGEN page is now the CHIP page: eight register slots (Chip A to H) that change with the chip. Chord arpeggiator (Arp Mode, Arp Order) that plays held notes in turn on one channel, as chips did. New FX page: echo feedback and damping, bit crush, downsample, resonant low-pass. Echo and LED Filter now work on every chip, not only KEYGEN. Clock adds Game 20 and Redstone 10. 16 parameters (40 to 55) and 26 programs (31 to 56) added at the end.
- **0.2.0** (2026-12-05): New KEYGEN chip. Vibrato, glide, mono, bounce and velocity for every chip. New DIPS page. New console and keygen skin on five pages. 16 parameters (24 to 39) and 13 programs (17 to 29) added at the end.
- **0.1.0**: Six register-driven chips, tracker table, BENT page, 24 parameters, 17 programs. Not released.
