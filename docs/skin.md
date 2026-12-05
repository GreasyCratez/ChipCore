# ChipCore touch panel (0.2.0)

Five function keys: **MAIN, TRACKER, KEYGEN, DIPS, BENT**. On every page the four controls across a row are one Q-Link bank, left to right (`RowTopDown`, two banks per page). The look is an early home console running a cracktro: grey console plastic, a green-phosphor CRT, a cartridge, a bevelled pattern editor, a keygen window over copper bars, a cartridge board with DIP switches, and the family BENT board.

| Page | Bank 1 | Bank 2 | Look |
|---|---|---|---|
| MAIN | Volume, Level, Shape, Decay | Noise Rate, Chip, Lane, Stack | console deck; the CRT menu picks the chip (7 radio lines bound to Chip); the cartridge in the Chip cell is a 7-frame film strip; Lane / Stack are rubber pill buttons |
| TRACKER | Step 1–4 | Length, Ticks, Clock, Run | bevelled tracker; vertical 49-position faders with a centre detent; readouts show the offset and its interval name |
| KEYGEN | Serial, PWM Depth, Filter Sweep, Sweep Time | Vibrato, Vib Speed, Echo, Echo Ticks | black window, copper bars, starfield, rainbow-arc knobs; the Serial readout shows the number and a generated key |
| DIPS | Velocity, Mono, Glide, Bounce (DSW1) | Key Sync, LED Filter, Wide, Echo Pong (DSW2) | green cartridge board, two blue DIP blocks (slider up = ON), gold edge connector, an operator's settings sheet |
| BENT | Clock Lift, Data Line, Row Short, Tick Drag | Gate Tear, Bus Bleed, Pins, Bend | `bent_board.py` (MoodRing master, unchanged), REV GC-18, umber, pixel moth, cracktro marker notes and a `keygen` EPROM |

Every number on MAIN, TRACKER and KEYGEN is a film strip in the 5×7 pixel font drawn by `make_skin.py` (frame k = normalised k/(n−1), one frame per value), so readouts look like the hardware rather than the MPC's system font. Widgets used: `Knob` film strips, `Button`, `Focus`, `KnobOverlay` (double-tap a knob). No `MenuOverlay` (it is blank for third-party plugins).

Previews (1280 × 628, the tab area only): [MAIN](skin-preview/ChipCore%20-%20MAIN.png), [TRACKER](skin-preview/ChipCore%20-%20TRACKER.png), [KEYGEN](skin-preview/ChipCore%20-%20KEYGEN.png), [DIPS](skin-preview/ChipCore%20-%20DIPS.png), [BENT](skin-preview/ChipCore%20-%20BENT.png).

Not checked separately on the MPC: the CRT menu is a second component bound to Chip outside the Q-Link frames (the cartridge cell is the Q-Link target); readout film strips are also draggable.

## Rebuild
```shell
python tools/make_skin.py          # uses build/params.json from a native build when present
python tools/make_skin.py --check  # SDK validator + touch/Q-Link binding check
```
`ui.json` is the page / row source and must match `PAGES` in `make_skin.py` (checked). `skins/` is generated.

## Artwork and licences
All artwork is drawn in code (`tools/make_skin.py`): no photos, no external bitmaps, no console maker's logos or names. `tools/bent_board.py` is the unchanged family master; `tools/bent_spec.py` registers GC-18 and the 0.2.0 marker notes. Fonts: Barlow Semi Condensed and Sedgwick Ave (SIL OFL, in `tools/fonts/`); the pixel font is original.
