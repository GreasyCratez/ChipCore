# ChipCore manual (0.2.0)

ChipCore is an MPC instrument with seven sound-chip models. Six models are register-driven models of console and computer chips. The seventh, KEYGEN, is an original four-channel tracker synth. A tracker-style driver plays all seven chips.

Not affiliated with or endorsed by the makers of the original hardware.

## 1. How ChipCore plays

- Each key takes one physical channel of the selected chip. When all channels are in use, a new key takes the oldest channel.
- The driver writes the chip registers once per tick. The **Clock** control sets the tick rate (50 Hz by default).
- **Lane** selects the channel type that the keys play. The number of notes depends on the chip and the lane (table below).
- **Stack: Dual** adds a second chip of the same type. This doubles the number of notes. Dual also scales the level by key velocity.
- The pitch wheel bends by up to 2 semitones up or down. The sustain pedal (CC 64) holds notes.
- All 40 controls are saved with the project and the program. All 40 controls are automatable.

Notes per chip and lane (Stack: Single):

| Chip | Tone | Color | Noise |
|---|---|---|---|
| 2A03 NTSC, 2A07 PAL | 2 (pulse) | 1 (triangle) | 1 (noise) |
| Pocket DMG, Pocket CGB | 2 (pulse) | 1 (wave RAM) | 1 (noise) |
| 3-8910 | 3 (square) | 3 (square with the shared envelope) | 3 (shared noise) |
| 76489 | 3 (square) | 1 (periodic noise) | 1 (white noise) |
| KEYGEN | 4 (lead) | 4 (detuned unison pair) | 4 (drum kit) |

## 2. Pages and controls

Each page has two Q-Link banks. Bank 1 is the top row and bank 2 is the bottom row, left to right (`RowTopDown`).

### 2.1 MAIN

The console page. The screen on the left is the chip menu. Touch a line to select the chip.

| Bank | Control | Range | Default | Function |
|---|---|---|---|---|
| 1 | Volume | 0 to 100 % | 75 % | Output level of the instrument. It does not change the chip registers. |
| 1 | Level | 0 to 15 | 13 | The chip volume register for each note. |
| 1 | Shape | 0 to 3 (#1 to #4 on the screen) | 1 (#2) | Selects one of four chip settings: pulse duty (Tone), wave RAM image (Pocket Color), envelope shape (3-8910 Color), long or short noise (Noise). On KEYGEN: triangle, saw, pulse, metal. On KEYGEN drums: kick, snare, hat, zap. |
| 1 | Decay | Off, 1 to 8 | Off | Off holds the level. 1 to 8: the level drops by 1 every 1 to 8 ticks. The note stops at level 0. |
| 2 | Noise Rate | 0 to 15 | 5 | The noise divider of the chip. Higher values give a lower noise pitch. On KEYGEN drums, it makes the tail longer. |
| 2 | Chip | 2A03 NTSC, 2A07 PAL, Pocket DMG, Pocket CGB, 3-8910, 76489, KEYGEN | 2A03 NTSC | Selects the chip. A change stops all notes. |
| 2 | Lane | Tone, Color, Noise | Tone | Selects the channel type that the keys play (table in section 1). A change stops all notes. |
| 2 | Stack | Single, Dual | Single | Dual adds a second chip of the same type. A change stops all notes. |

### 2.2 TRACKER

A 4-step pitch table. When **Run** is on, each note plays the table.

| Bank | Control | Range | Default | Function |
|---|---|---|---|---|
| 1 | Step 1 to Step 4 | -24 to +24 semitones | 0, +3, +7, +12 | The pitch offset of each row. |
| 2 | Length | 1 to 4 rows | 4 | The number of rows that the table plays. |
| 2 | Ticks | 1 to 24 | 3 | The number of ticks for each row. |
| 2 | Clock | PAL 50, NTSC 60, Host x24, Fast 100 | PAL 50 | The tick rate: 50 Hz, 60 Hz, 24 ticks for each beat of the MPC tempo, or 100 Hz. All tick-based controls use it. |
| 2 | Run | Off, On | Off | On: each note plays the table from row 1. Off: each note plays its own pitch. |

### 2.3 KEYGEN

Serial, PWM Depth, Filter Sweep, Sweep Time and Echo work on the KEYGEN chip only. Vibrato and Vib Speed work on all chips.

| Bank | Control | Range | Default | Function |
|---|---|---|---|---|
| 1 | Serial | 0 to 255 | 0 | 0: no performance list. 1 to 255: a performance list for the first ticks of each note (noise attacks, octave blips, fifth flutters). Each number gives a different list. The same number always gives the same list. |
| 1 | PWM Depth | 0 to 100 % | 40 % | The depth of the pulse-width sweep. |
| 1 | Filter Sweep | 0 to 100 % | 30 % | The depth of the low-pass sweep on the wave table. |
| 1 | Sweep Time | 1 to 32 ticks | 8 | The time of one half sweep. The filter sweep is 1.5 times slower than the PWM sweep. |
| 2 | Vibrato | 0 to 15 | 0 | Vibrato depth in steps of 1/8 semitone. 0 is off. The vibrato fades in over 8 ticks. |
| 2 | Vib Speed | 1 to 15 | 6 | Vibrato speed, as in a tracker. |
| 2 | Echo | 0 to 100 % | 0 % | The level of the echo. |
| 2 | Echo Ticks | 1 to 16 ticks | 3 | The echo time, in ticks. |

### 2.4 DIPS

Two DIP switch blocks. Up is on. The operator sheet on the right gives the off and on settings.

| Bank | Control | Default | Function when on |
|---|---|---|---|
| 1 (DSW1) | Velocity | Off | Key velocity scales the level. All chips. |
| 1 (DSW1) | Mono | Off | The instrument uses one channel only. All chips. |
| 1 (DSW1) | Glide | Off | Each note slides from the last note at 0.5 semitone for each tick. With Mono on, notes play legato. All chips. |
| 1 (DSW1) | Bounce | Off | The table plays 0 1 2 3 2 1 and repeats, not 0 1 2 3. All chips. |
| 2 (DSW2) | Key Sync | On | The KEYGEN sweeps start again on each note. Off: the sweeps run free. |
| 2 (DSW2) | LED Filter | Off | A 2-pole 3.3 kHz low-pass filter on the KEYGEN output. |
| 2 (DSW2) | Wide | On | The KEYGEN channels pan left, right, right, left at 100 / 60. Off: centre (mono). |
| 2 (DSW2) | Echo Pong | On | The KEYGEN echo moves from left to right. Off: the echo repeats on each side. |

### 2.5 BENT

A circuit-bend board. The faults work only when **Bend** is up (on). When Bend is down, the output is the same as the stock instrument, bit for bit.

| Bank | Control | Range | Default | Function |
|---|---|---|---|---|
| 1 | Clock Lift | 0 to 100 % | 0 % | Slows the chip clock. The pitch goes down (up to 2 octaves at 100 %). |
| 1 | Data Line | 0 to 100 % | 0 % | The chance that a level bit is grounded on each tick. On KEYGEN it also flips bits in the wave RAM. |
| 1 | Row Short | 0 to 100 % | 0 % | The chance that the table jumps to a different row. |
| 1 | Tick Drag | 0 to 100 % | 0 % | Slows the tick rate (up to 75 % slower). |
| 2 | Gate Tear | 0 to 100 % | 0 % | The chance that a tick is muted. |
| 2 | Bus Bleed | 0 to 100 % | 0 % | Mixes an inverted, delayed copy of the output back into the output. |
| 2 | Pins | Low, Mid, High | Low | Selects the data bit for Data Line and the delay of Bus Bleed (1, 3 or 7 samples). |
| 2 | Bend | Off (down), On (up) | Off | Turns the BENT faults on. |

## 3. Programs

| No. | Name | Chip | Notes |
|---|---|---|---|
| 1 | Boot Pulse | 2A03 NTSC | Default settings. |
| 2 | Paper Crown | 2A03 NTSC | Tracker arpeggio with decay. |
| 3 | Underpass | 2A07 PAL | Triangle. |
| 4 | Cart Ticks | 2A03 NTSC | Short noise ticks. |
| 5 | Long Division | Pocket DMG | Tracker table on the MPC tempo. |
| 6 | Phosphor Ink | Pocket DMG | Wave RAM. |
| 7 | Glass Cable | Pocket CGB | Wave RAM with a tracker table. |
| 8 | Pocket Static | Pocket CGB | Noise. |
| 9 | Telex Stab | 3-8910 | Short square stab. |
| 10 | Counterweight | 3-8910 | Envelope with an octave table. |
| 11 | Foil Brush | 3-8910 | Noise. |
| 12 | Three Contacts | 76489 | Square with a tracker table. |
| 13 | Wire Spring | 76489 | Periodic noise. |
| 14 | Double Socket | 3-8910 | Dual stack, six notes. |
| 15 | Bent: Bad Address | 2A03 NTSC | Row Short and Tick Drag. |
| 16 | Bent: Lifted Rail | Pocket DMG | Clock Lift, Bus Bleed and Gate Tear. |
| 17 | Bent: One Bit Left | 76489 | Data Line and Tick Drag. |
| 18 | Serial Valid | KEYGEN | Serial, tracker table and echo. |
| 19 | Copper Bars | KEYGEN | Deep PWM lead, mono glide. |
| 20 | NFO Scroller | KEYGEN | Unison pair with filter sweep and echo. |
| 21 | Trainer Plus Five | KEYGEN | Metal wave, serial and tracker table. |
| 22 | Loader Kick | KEYGEN | Drum: kick. |
| 23 | Loader Snare | KEYGEN | Drum: snare. |
| 24 | Loader Hat | KEYGEN | Drum: hat. |
| 25 | Greetz Zap | KEYGEN | Drum: zap with echo. |
| 26 | Install Bass | KEYGEN | Mono glide bass. |
| 27 | Slide Cart | 2A03 NTSC | Mono glide, vibrato, velocity. |
| 28 | Bouncing Pocket | Pocket DMG | Bounce table with vibrato. |
| 29 | Bent: Cracked NFO | KEYGEN | Serial with Data Line and Row Short. |
| 30 | Bent: Bad Checksum | KEYGEN | Unison pair with Clock Lift, Gate Tear and Bus Bleed. |

## 4. Procedures

### 4.1 Play a minor arpeggio from one key

1. Go to the TRACKER page.
2. Set Step 1 to Step 4 to 0, +3, +7 and +12.
3. Set Length to 4 and Ticks to 3.
4. Set Run to On.
5. Hold one key.

### 4.2 Lock the arpeggio to the MPC tempo

1. Go to the TRACKER page.
2. Set Clock to Host x24.
3. Set Ticks to 6 for 16th notes (24 ticks for each beat).

### 4.3 Play a sliding mono lead

1. Go to the DIPS page.
2. Set Mono and Glide to on.
3. Go to the KEYGEN page.
4. Set Vibrato to 3 and Vib Speed to 5.
5. Play overlapping notes.

### 4.4 Play KEYGEN drums

1. Go to the MAIN page.
2. Set Chip to KEYGEN and Lane to Noise.
3. Turn Shape to select kick, snare, hat or zap.
4. Turn Noise Rate to set the tail length.

### 4.5 Add BENT faults

1. Go to the BENT page.
2. Set Bend to up (on).
3. Turn one fault control (for example Row Short) to 30 %.
4. Set Bend to down to compare with the stock sound.

## 5. Limits

- The six console and PSG models are register-driven musical models. They are not cycle-accurate emulators of the full machines.
- KEYGEN is an original engine. It does not load or play tracker modules.
- The 2A03 sample channel (DMC), sound expansion chips, SID, FM chips and multitimbral parts are not in this version.
- The wave RAM images are fixed. You cannot edit them on the MPC.
- Only one chip type plays at a time. Use more tracks for more chip types.

## 6. CPU

On a desktop computer (x86-64, 44.1 kHz, 128 frames), one instance uses about 0.1 % to 0.7 % of one core, from one note to a full Tone lane. The 3-8910 model uses the most CPU. CPU use on the MPC was not measured. Check the CPU meter of the MPC before you add many instances.
