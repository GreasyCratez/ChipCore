# ChipCore touch panel (0.4.0)

Eight function keys: **MAIN, ARP, CHIP, FX, DIPS, BENT, MACRO, MACRO 2**. On every page the four controls across a row are one Q-Link bank, left to right (`RowTopDown`; two banks per page, three on ARP and CHIP). The look is an early home console running a cracktro: grey console plastic, a green-phosphor CRT, a cartridge, a bevelled pattern editor, a keygen window over copper bars, a rack-unit effects bus, a cartridge board with DIP switches, and the family BENT board.

| Page | Bank 1 | Bank 2 | Look |
|---|---|---|---|
| MAIN | Volume, Level, Shape, Decay | Noise Rate, Chip, Lane, Stack | console deck; the CRT menu picks the chip (11 radio lines bound to Chip); the cartridge in the Chip cell is an 11-frame film strip; Lane / Stack are rubber pill buttons |
| ARP | Step 1–4 | Length, Ticks, Clock, Run; bank 3: Arp Mode, Arp Order, Vibrato, Vib Speed | bevelled tracker in three rows; vertical 49-position faders with a centre detent; readouts show the offset and its interval name; Clock, Arp Mode and Arp Order are button grids |
| CHIP | Chip A–D | Chip E–H; bank 3: Serial, PWM Depth, Filter Sweep, Sweep Time | the keygen window over copper bars. Dynamic: the chip name, the info line, each slot's title / hint and the "Q-Link bank" label of row 1 are radio images bound to Chip (off image transparent, so only the selected chip's image shows; a tap re-selects the same chip). Each register family has its own knob + 16-frame readout per slot, shown with `IndexedEnabling` / `RangedEnabling` on Chip. On KEYGEN the top row shows the 0.2.0 controls (bank 3) |
| FX | Echo, Echo Ticks, Echo Fdbk, Echo Damp | Crush, Downsample, Cutoff, Resonance | dark rack unit with screws, console knobs, amber readouts |
| DIPS | Velocity, Mono, Glide, Bounce (DSW1) | Key Sync, LED Filter, Wide, Echo Pong (DSW2) | green cartridge board, two blue DIP blocks (slider up = ON), gold edge connector, an operator's settings sheet |
| MACRO | Vol Step 1–4 | Vol Step 5–8; bank 3 and 4: Pitch Step 1–4, 5–8 | teal tracker panel; eight 16-position volume faders over a readout (value and percent), eight 49-position pitch faders with a centre detent (value and interval) |
| MACRO 2 | Shape Step 1–4 | Shape Step 5–8; bank 3: Vol Macro, Pitch Macro, Shape Macro, Macro Speed | the shape lane as 4-position faders, then four tracker knobs with LCD readouts (OFF / ONCE / LOOP 1–8, ticks per step) |
| BENT | Clock Lift, Data Line, Row Short, Tick Drag | Gate Tear, Bus Bleed, Pins, Bend | `bent_board.py` (MoodRing master, unchanged), REV GC-18, umber, pixel moth, cracktro marker notes and a `keygen` EPROM |

Every number on MAIN, ARP, CHIP and FX is a film strip in the 5×7 pixel font drawn by `make_skin.py` (frame k = normalised k/(n−1), one frame per value), so readouts look like the hardware rather than the MPC's system font. Widgets used: `Knob` film strips, `Button`, `Focus`, `KnobOverlay` (double-tap a knob). No `MenuOverlay` (it is blank for third-party plugins).

Previews (1280 × 628, the tab area only): [MAIN](skin-preview/ChipCore%20-%20MAIN.png), [ARP](skin-preview/ChipCore%20-%20ARP.png), [CHIP](skin-preview/ChipCore%20-%20CHIP.png) (2A03 shown), [FX](skin-preview/ChipCore%20-%20FX.png), [DIPS](skin-preview/ChipCore%20-%20DIPS.png), [BENT](skin-preview/ChipCore%20-%20BENT.png).

Not checked on the MPC: the CHIP page's conditional components and Chip-bound title images (0.3.0); whether the Q-Link popup shows the chip-specific value text (formatValue) or the neutral 0–15 replacement strings; image memory (about 130 MB decoded for all pages, 0.2.0 was about 106 MB). Also not checked separately: the CRT menu is a second component bound to Chip outside the Q-Link frames (the cartridge cell is the Q-Link target); readout film strips are also draggable.

## Rebuild
```shell
python tools/make_skin.py          # uses build/params.json from a native build when present
python tools/make_skin.py --check  # SDK validator + touch/Q-Link binding check
```
`ui.json` is the page / row source and must match `PAGES` in `make_skin.py` (checked). `skins/` is generated. The CHIP page reads `build/chip_controls.json`, which `tools/build_all.py` writes from `core/chip_controls.h` (`tools/dump_controls.cpp`), so the register names and values on screen always match the engine.

## Artwork and licences
All artwork is drawn in code (`tools/make_skin.py`): no photos, no external bitmaps, no console maker's logos or names. `tools/bent_board.py` is the unchanged family master; `tools/bent_spec.py` registers GC-18 and the 0.2.0 marker notes. Fonts: Barlow Semi Condensed and Sedgwick Ave (SIL OFL, in `tools/fonts/`); the pixel font is original.
