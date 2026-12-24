# Redistribution inventory

The original instrument, musical driver, presets, demo compositions, panel design and tools are Copyright (c) 2026 GreasyCratez, MIT (`LICENSE`). MIT does not replace the following notices on incorporated files:

- **MPC ABI:** inMusic MPC Plugin Builder SDK 1.1 at `c2a720c87dd68cec2d95fe0382099f9b279c3707`, MIT. SDK headers are compiled into the MPC binaries. The SDK's `LICENSE` accompanies them in `Licenses/mpc-sdk/`.
- **Console digital units:** `core/console/nes_units.h` adapts parts of Michael Fogleman's Go NES implementation at `3880f3400500b1ff2e89af4e12e90be46c73ae07`, MIT. Full original notice: `third_party/console/fogleman-nes-LICENSE.txt`. The Game Boy backend does not contain SameBoy or Nintendo software.
- **Discrete PSG:** the AY model adapts Peter Sovietov's Ayumi (MIT); the TI model adapts the individually BSD-3-Clause-licensed MAME `sn76496.cpp` (Nicola Salmoria and contributors), not the overall MAME executable. Full notices are in `third_party/psg/NOTICES.txt`. See `docs/psg-engine.md` and the provenance under `third_party/psg/`.
- **MPC art:** original GreasyCratez pixel art and pixel font, drawn in code (`tools/make_skin.py`, `tools/pixels.py`). The source tree still holds the Barlow Semi Condensed and Sedgwick Ave font files of the older skin, SIL OFL 1.1; see `tools/fonts/OFL*.txt`. No proprietary font or Akai stock bitmap is included.
- **Desktop ABI only:** DPF Travesty headers, ISC, DPF pin `4238e1c7f0351bbe488d79f0899c540543ac7583`. See `desktop/THIRD-PARTY.txt`. Desktop bundles include their own notices. No JUCE or Steinberg SDK in the MPC DSP or either shipped wrapper.
- **Development-only:** Pillow and NumPy generate artwork; Zig/C++17 compile; CMake/CTest and Python run tools. The independent NSF check launches an already installed FFmpeg with libgme and passes it **our own** generated test register programs. None of FFmpeg, libgme, test NSF files, console firmware, system ROMs, commercial patches or tracker songs are plugin runtime dependencies.

The binary distribution copies the applicable full texts; these short descriptions are not substitutes for them. Chip and platform names identify compatibility and technical references, not endorsement.
