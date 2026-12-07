# ChipCore (CHIP//CORE)

ChipCore is a chiptune instrument for standalone MPCs. It plays seven register-driven sound-chip models through one tracker-style driver.

![ChipCore MAIN page](docs/screenshots/chipcore.png)

The chips:

- **2A03 NTSC** and **2A07 PAL**: NES-style pulse, triangle and noise channels.
- **Pocket DMG** and **Pocket CGB**: Game Boy-style pulse, wave RAM and noise channels.
- **3-8910**: AY-3-8910-style three-channel PSG with its shared noise and envelope.
- **76489**: SN76489-style three-channel PSG with its noise channel.
- **KEYGEN**: an original four-channel tracker synth in the style of 1990s keygen music.

Each key takes one real channel of the chip. A 50 Hz replay (or another clock) writes the chip registers. A 4-step tracker table, vibrato, glide, mono, DIP switches and a circuit-bent page work on every chip. There are 30 programs. ChipCore uses no ROMs, samples or game music.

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

ChipCore has five pages. Each page has two Q-Link banks of four controls. The banks are rows (`RowTopDown`): bank 1 is the top row and bank 2 is the bottom row, left to right. The full description of each control is in the [manual](docs/MANUAL.md).

| Page | Bank 1 (top row) | Bank 2 (bottom row) |
|---|---|---|
| MAIN | Volume, Level, Shape, Decay | Noise Rate, Chip, Lane, Stack |
| TRACKER | Step 1, Step 2, Step 3, Step 4 | Length, Ticks, Clock, Run |
| KEYGEN | Serial, PWM Depth, Filter Sweep, Sweep Time | Vibrato, Vib Speed, Echo, Echo Ticks |
| DIPS | Velocity, Mono, Glide, Bounce (DSW1) | Key Sync, LED Filter, Wide, Echo Pong (DSW2) |
| BENT | Clock Lift, Data Line, Row Short, Tick Drag | Gate Tear, Bus Bleed, Pins, Bend |

On MAIN, you can also touch a line of the chip menu to select the chip.

Program Mode Q-Links 1 to 16: Volume, Chip, Lane, Shape, Stack, Level, Noise Rate, Decay, Step 1, Step 2, Step 3, Step 4, Length, Ticks, Clock, Run.

| | | |
|---|---|---|
| ![MAIN](docs/skin-preview/ChipCore%20-%20MAIN.png) | ![TRACKER](docs/skin-preview/ChipCore%20-%20TRACKER.png) | ![KEYGEN](docs/skin-preview/ChipCore%20-%20KEYGEN.png) |
| ![DIPS](docs/skin-preview/ChipCore%20-%20DIPS.png) | ![BENT](docs/skin-preview/ChipCore%20-%20BENT.png) | |

## Tested on

From [tested.json](tested.json):

| Version | Device | MPC OS | Date |
|---|---|---|---|
| 0.2.0 | MPC Key 61 | 3.10.1.12 | 2026-12-05 |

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

- **0.2.0** (2026-12-05): New KEYGEN chip. Vibrato, glide, mono, bounce and velocity for every chip. New DIPS page. New console and keygen skin on five pages. 16 parameters (24 to 39) and 13 programs (17 to 29) added at the end.
- **0.1.0**: Six register-driven chips, tracker table, BENT page, 24 parameters, 17 programs. Not released.
