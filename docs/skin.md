# ChipCore touch panel (0.5.0)

Pixel art on one grid: 426 x 209 cells of 3 x 3 px (`tools/pixels.py`), drawn in code. Six function keys, seven pages:
**PLAY, CHIP, ARP, MACRO (+ MACRO 2), FX, BENT**.

**Locked by the owner (2026-12-22): MACRO 2 keeps its structure, its order and the placement of its sliders.** It is the
model for the other pages: eight sliders in two groups of four, four wide knob cells below. For that reason ChipCore's
Q-Links are rows (`RowTopDown`), not the house's columns.

| Key | Page | Row 1 | Row 2 | Row 3 | Row 4 |
|---|---|---|---|---|---|
| 1 | PLAY | Chip, Lane, Shape, Volume | Level, Decay, Noise Rate, Stack | Velocity, Mono, Glide, Bounce | |
| 2 | CHIP | Chip A-D | Chip E-H | Serial, PWM Depth, Filter Sweep, Sweep Time | |
| 3 | ARP | Step 1-4 | Length, Ticks, Clock, Run | Arp Mode, Arp Order, Vibrato, Vib Speed | |
| 4 | MACRO | Vol Step 1-4 | Vol Step 5-8 | Pitch Step 1-4 | Pitch Step 5-8 |
| 4, second page | MACRO 2 | Shape Step 1-4 | Shape Step 5-8 | Vol, Pitch, Shape Macro, Macro Speed | |
| 5 | FX | Echo, Echo Ticks, Echo Fdbk, Echo Damp | Crush, Downsample, Cutoff, Resonance | Key Sync, LED Filter, Wide, Echo Pong | |
| 6 | BENT | Clock Lift, Data Line, Row Short, Tick Drag | Gate Tear, Bus Bleed, Pins, Bend | | |

## How a page is built

- **Background:** one 1280 x 628 picture with everything that never changes (plates, rulers, empty read-outs).
- **under:** pictures that follow a value (read-outs, waves, platforms, critters). They take no touches.
- **cells:** the 84 controls, transparent, each with its own slider, knob or switch and a focus frame; also the shelf of
  machines, the voice list and the lane switches above a lane.
- **over:** tape on a control that does nothing right now, and the lit step titles. Touches go through.

A picture that depends on more than one value (machine, voice, a switch) lists each condition in
`additionalInvalidatingHandles`; all of them must hold. `IndexedEnabling` is one value, `RangedEnabling` a range.

Five values after the 84 controls exist only for the screen (`src/ChipCore.cpp`): `ui_arp`, `ui_vol`, `ui_pitch`,
`ui_shape` (the playing step, 0 = none) and `ui_help` (which control was turned last). They are not automatable, are
reported at most 20 times a second and only when they change, and never touch the sound.

Unpacked pictures: about 106 MB for all pages (0.4.1: 142 MB). `make_skin.py` prints the figure.

Previews (the tab area, drawn by the SDK's `preview_ui.py` from the finished skin files) are in `docs/skin-preview/`.

**Not checked on an MPC yet:** the look on the real screen, the speed of the moving lights and the help line, loading
time, and touch on the small lane labels.

## Rebuild
```shell
python tools/make_skin.py          # uses build/params.json from a native build; also draws the previews
python tools/make_skin.py --check  # SDK validator + touch/Q-Link binding check
```
`ui.json` is the page / row source and must match `PAGES` in `make_skin.py` (checked). `skins/` is generated. The CHIP
page reads `build/chip_controls.json`, which `tools/build_all.py` writes from `core/chip_controls.h`, so the register
names and values on screen always match the engine. Which registers do nothing on which voice is the `OFF` table in
`make_skin.py`, measured on the 0.4.1 engine.

## Artwork and licences
All artwork and the pixel font are original and drawn in code: no photos, no bitmaps from elsewhere, no console maker's
logos or names. The Greasy.wtf mark is drawn by `tools/gc_mark.py`. `tools/bent_board.py`,
`tools/bent_spec.py` and `tools/fonts/` belong to the 0.4.1 skin and are no longer used.
