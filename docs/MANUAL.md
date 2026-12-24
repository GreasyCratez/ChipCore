# ChipCore manual (0.5.0)

ChipCore is an MPC instrument with eleven sound-chip models: console, handheld and home-computer chips, a 1-bit speaker, the note blocks of a block-building game, and KEYGEN, an original four-channel tracker synth. A tracker-style driver plays all eleven.

**The idea in one paragraph.** Old game music was made by chips with hard limits: three or four channels, a few fixed waveforms, volume in 16 steps, a program that changed the chip's settings ("registers") 50 or 60 times a second. ChipCore keeps those limits. Choose the chip on PLAY. The CHIP page shows that chip's registers. ARP plays chords the way the chips did. FX and BENT colour the result.

Not affiliated with or endorsed by the makers of the original hardware.

## 1. How ChipCore plays

- Each key takes one physical channel of the selected chip. When all channels are in use, a new key takes the oldest channel.
- The driver writes the chip registers once per tick. The **Clock** control sets the tick rate (50 Hz by default).
- **Lane** selects the channel type that the keys play. The number of notes depends on the chip and the lane (table below).
- **Stack: Dual** adds a second chip of the same type. This doubles the number of notes. Dual also scales the level by key velocity.
- The pitch wheel bends by up to 2 semitones up or down. The sustain pedal (CC 64) holds notes.
- The names below are the control names; the screen uses shorter ones (section 2).
- All 84 controls are saved with the project and the program. All 84 controls are automatable.

Notes per chip and lane (Stack: Single):

| Chip | Tone | Color | Noise |
|---|---|---|---|
| 2A03 NTSC, 2A07 PAL | 2 (pulse) | 1 (triangle) | 1 (noise) |
| Pocket DMG, Pocket CGB | 2 (pulse) | 1 (wave RAM) | 1 (noise) |
| 3-8910 | 3 (square) | 3 (square with the shared envelope) | 3 (shared noise) |
| 76489 | 3 (square) | 1 (periodic noise) | 1 (white noise) |
| KEYGEN | 4 (lead) | 4 (detuned unison pair) | 4 (drum kit) |
| 2612 FM | 4 (FM patch) | 4 (channel-3 metal tones) | 4 (DAC drums) |
| 6581 | 3 (triangle, saw, pulse, noise) | 3 (combined waves, ring mod) | 3 (tick-row drums) |
| Beeper | 4 (notes take turns on one pin) | 4 (pin pulses) | 4 (clicks) |
| Block 25 | 4 (harp, bass, bells, flute) | 4 (four more block instruments) | 4 (block drums) |

On KEYGEN, the Noise lane of the 6581, Beeper and Block 25, drum hits play to the end after the key is released. On Block 25 all notes ring on after release, as note blocks do.

## 2. Pages and controls

Six function keys: **PLAY, CHIP, ARP, MACRO, FX, BENT**. Push MACRO again for its second page, **MACRO 2**. On every page the four controls across a row are one Q-Link row, left to right (`RowTopDown`); the small Q1, Q2... labels show which row. The top row is Q-Links 13 to 16 on MPCs with 16 Q-Links.

- The line under the page title says what the control you are turning does.
- A strip of **tape** on a control means that it does nothing right now, and says why ("NOT THIS VOICE", "NEEDS ECHO", "SET ON MACRO 2"). You can still turn it, and its value is kept.
- On ARP and MACRO, the title of the step that is playing lights up.
- The screen uses short, plain names. The MPC's own lists (automation, Q-Link edit) use the control names of the older versions, so nothing changes in your projects.

### 2.1 PLAY

Pick a machine from the shelf of cartridges (touch one, or turn MACHINE), then a voice and a shape. The line under the shelf shows how many notes you can hold and what the voice is good for.

| Row | On screen | Control name | Range | Default | Function |
|---|---|---|---|---|---|
| 1 | MACHINE | Chip | 2A03 NTSC, 2A07 PAL, Pocket DMG, Pocket CGB, 3-8910, 76489, KEYGEN, 2612 FM, 6581, Beeper, Block 25 | 2A03 NTSC | Selects the chip. A change stops all notes. |
| 1 | VOICE | Lane | Tone, Color, Noise | Tone | Selects the channel type that the keys play (table in section 1). A change stops all notes. |
| 1 | SHAPE | Shape | 0 to 3 (#1 to #4 on the screen) | 1 (#2) | Selects one of four chip settings: pulse duty (Tone), wave RAM image (Pocket Color), envelope shape (3-8910 Color), long or short noise (Noise). On KEYGEN: triangle, saw, pulse, metal; drums: kick, snare, hat, zap. On 2612 FM: bass, lead, e.piano, brass. On 6581: triangle, saw, pulse, noise (Color: tri+saw, pulse+saw, pulse+tri, ring). On Block 25: harp, bass, bells, flute. On every drum lane: kick, snare, hat, and a fourth drum. |
| 1 | VOLUME | Volume | 0 to 100 % | 75 % | Output level of the instrument. It does not change the chip registers. |
| 2 | LEVEL | Level | 0 to 15 | 13 | The chip volume register for each note. |
| 2 | FADE | Decay | Off, 1 to 8 | Off | Off holds the level. 1 to 8: the level drops by 1 every 1 to 8 ticks. The note stops at level 0. |
| 2 | NOISE PITCH | Noise Rate | 0 to 15 | 5 | The noise divider of the chip. Higher values give a lower noise pitch. On KEYGEN drums, it makes the tail longer. |
| 2 | CHIPS | Stack | Single, Dual | Single | Dual adds a second chip of the same type. A change stops all notes. |
| 3 | VELOCITY | Velocity | Off, On | Off | On: key velocity scales the level. All chips. |
| 3 | MONO | Mono | Off, On | Off | On: the instrument uses one channel only. All chips. |
| 3 | GLIDE | Glide | Off, On | Off | On: each note slides from the last note at 0.5 semitone for each tick. With Mono on, notes play legato. All chips. |
| 3 | BOUNCE | Bounce | Off, On | Off | On: the table plays 0 1 2 3 2 1 and repeats, not 0 1 2 3. All chips. |

The screen shows the voice and the shape by name for the selected machine (PULSE, TRIANGLE, NOISE; 12%, 25%...). FADE shows HOLD for Off, then FAST (1) to SLOW (8).

### 2.2 CHIP

The registers of the selected machine. Chip A to Chip H (rows 1 and 2) are eight sliders with 16 steps each. Their names and values change with the machine. EMPTY SOCKET means that the chip has no such register. At 0 every register leaves the chip as it was in 0.2.0. The values are shared by all chips: they are not stored per chip. Below, touch one of the three voices to play it.

| Chip | A | B | C | D | E | F | G | H |
|---|---|---|---|---|---|---|---|---|
| 2A03, 2A07 | Duty Seq (duty pattern per tick) | HW Envelope (hold, fade 1-7, loop 1-7) | Sweep (off, up 1-7, down 1-7) | Sweep Rate | Length (auto note cut) | Linear (triangle staccato) | Pitch Drop (attack blip) | Tremolo |
| Pocket DMG, CGB | Duty Seq | HW Envelope (hold, fade, swell) | Sweep (channel 1) | Sweep Rate | Length | Wave RAM (16 waves) | Pitch Drop | Tremolo |
| 3-8910 | Env Shape (R13) | Env Rate (KEY = buzzer follows the key) | Noise Mix (noise on the tone) | Buzz Tune (envelope / tone ratio) | - | - | Pitch Drop | Tremolo |
| 76489 | Attack (volume ramp) | - | - | - | - | - | Pitch Drop | Tremolo |
| KEYGEN | - | - | - | - | Unison (Color detune) | Wave Bits | List Speed | Drum Tune |
| 2612 FM | Algorithm | Feedback | Mod Level | Mod Ratio | Attack | Decay | Release | LFO |
| 6581 | Pulse Width | PWM | Cutoff (0 = filter off) | Resonance | Attack | Decay | Sustain | Release |
| Beeper | Mux Rate (ticks per note) | Pin Width | Key Click | Speaker (cone size) | - | - | Pitch Drop | - |
| Block 25 | Range (25 keys or free) | Tick Lock (20 Hz or off) | Ring | Tone | - | - | - | - |

On 2612 FM, 0 (PATCH) keeps the value of the Shape patch.

On KEYGEN, the lower part of the screen shows its four extra controls instead of the voices (row 3):

| Row | On screen | Control name | Range | Default | Function |
|---|---|---|---|---|---|
| 3 | SERIAL | Serial | 0 to 255 | 0 | 0: no performance list. 1 to 255: a performance list for the first ticks of each note (noise attacks, octave blips, fifth flutters). Each number gives a different list. The same number always gives the same list. |
| 3 | PWM DEPTH | PWM Depth | 0 to 100 % | 40 % | The depth of the pulse-width sweep. |
| 3 | FILTER SWEEP | Filter Sweep | 0 to 100 % | 30 % | The depth of the low-pass sweep on the wave table. |
| 3 | SWEEP TIME | Sweep Time | 1 to 32 ticks | 8 | The time of one half sweep. The filter sweep is 1.5 times slower than the PWM sweep. |

### 2.3 ARP

A 4-step pitch table (row 1), its length, speed and clock (row 2), and the chord arpeggiator with vibrato (row 3). The picture shows the four steps as platforms; the chip jumps to the one that plays.

| Row | On screen | Control name | Range | Default | Function |
|---|---|---|---|---|---|
| 1 | STEP 1 to 4 | Step 1 to Step 4 | -24 to +24 semitones | 0, +3, +7, +12 | The pitch offset of each row (Table mode). |
| 2 | LENGTH | Length | 1 to 4 rows | 4 | The number of rows that the table plays. |
| 2 | SPEED | Ticks | 1 to 24 | 3 | The number of ticks for each row or chord note. |
| 2 | CLOCK | Clock | PAL 50, NTSC 60, Host x24, Fast 100, Game 20, Redstone 10 | PAL 50 | The tick rate: 50 Hz, 60 Hz, 24 ticks for each beat of the MPC tempo, 100 Hz, 20 Hz (a game tick) or 10 Hz. All tick-based controls use it. |
| 2 | RUN | Run | Off, On | Off | On: the arpeggiator plays (Table or Chord). Off: each note plays its own pitch. |
| 3 | PLAYS | Arp Mode | Table, Chord, Chord 2 Oct, Chord 3 Oct | Table | Table: each note plays the pitch table. Chord: the held keys take turns on one channel, one per row, as chips did it when they had too few channels for a chord. 2 Oct and 3 Oct add the chord one and two octaves up. |
| 3 | ORDER | Arp Order | Up, Down, Up/Down, Played, Random | Up | The order of the rows or chord notes. Played: the order of the keys. In Table mode, Up/Down is the same as the Bounce switch. |
| 3 | VIBRATO | Vibrato | 0 to 15 | 0 | Vibrato depth in steps of 1/8 semitone. 0 is off. The vibrato fades in over 8 ticks. |
| 3 | VIB SPEED | Vib Speed | 1 to 15 | 6 | Vibrato speed, as in a tracker. |

In Chord mode, a change of Arp Mode, or of Run while a chord plays, stops the chord.

### 2.4 MACRO and MACRO 2

Macro lanes are the instrument macros of tracker sound drivers. A lane is a list of 8 steps. Every note walks along each lane by itself, one step every **Macro Speed** ticks (the tick rate is the Clock on ARP). A lane that is **Off** does nothing: every program from before 0.4.0 sounds as it did.

MACRO has the **volume** lane (rows 1 and 2) and the **pitch** lane (rows 3 and 4). MACRO 2 has the **shape** lane (rows 1 and 2) and the lane switches (row 3). Touch the label above a lane to wake it (Loop 1) or to put it to sleep (Off).

| Page | Row | Control | Range | Default | Function |
|---|---|---|---|---|---|
| MACRO | 1, 2 | Vol Step 1 to 8 | 0 to 15 | 15 | The level of the note on that step: 15 is the Level on PLAY, 0 is silent. A step in between scales the Level. |
| MACRO | 3, 4 | Pitch Step 1 to 8 | -24 to 24 st | 0 | Semitones added to the note on that step. It adds to the ARP table and the vibrato. |
| MACRO 2 | 1, 2 | Shape Step 1 to 8 | 0 to 3 | 1 (#2) | The Shape on that step: the pulse duty on the console and PSG chips, the wave on the Pocket chips, the patch on 2612 FM, and so on. Overrides the Shape on PLAY and the DUTY SEQ register while the lane is on. |
| MACRO 2 | 3 | Vol Macro, Pitch Macro, Shape Macro | Off, Once, Loop 1 to Loop 8 | Off | Off: the lane does nothing. Once: play steps 1 to 8, then hold step 8. Loop n: after step 8, go back to step n and repeat. |
| MACRO 2 | 3 | Macro Speed | 1 to 12 ticks | 2 | Ticks for each step. All three lanes use it. |

Every note starts its lanes at step 1. A note struck again restarts them. In Chord mode the chord is one note, so the lanes run once for the chord. The lanes keep running after you let go of a key on the chips that have a release tail.

Programs 57 to 64 use the lanes.

### 2.5 FX

The effects bus, after every chip: downsample, bit crush, a resonant low-pass filter, then the echo. With all FX at their defaults the bus is off.

| Row | On screen | Control name | Range | Default | Function |
|---|---|---|---|---|---|
| 1 | ECHO | Echo | 0 to 100 % | 0 % | The level of the echo. |
| 1 | TIME | Echo Ticks | 1 to 16 ticks | 3 | The echo time, in ticks of the Clock. |
| 1 | REPEATS | Echo Fdbk | 0 to 100 % | 0 (auto) | The echo repeats. 0: the repeats follow Echo, as in 0.2.0. |
| 1 | DARKEN | Echo Damp | 0 to 100 % | 0 % | Each repeat is darker. |
| 2 | CRUSH | Crush | 0 to 15 | 0 (off) | Removes DAC bits. 15 leaves 1 bit. |
| 2 | SLOW | Downsample | 0 to 15 | 0 (off) | Holds each sample for more samples: a slower DAC clock. |
| 2 | CUTOFF | Cutoff | 0 to 100 % | 100 % (open) | A 12 dB low-pass filter, 40 Hz to 18 kHz. |
| 2 | RESO | Resonance | 0 to 100 % | 0 % | The filter peak. |
| 3 | KEY SYNC | Key Sync | Off, On | On | On: the KEYGEN sweeps start again on each note. Off: the sweeps run free. |
| 3 | LED FILTER | LED Filter | Off, On | Off | On: a 2-pole 3.3 kHz low-pass filter on the FX bus (all chips). |
| 3 | WIDE | Wide | Off, On | On | On: the KEYGEN channels pan left, right, right, left at 100 / 60. Off: centre (mono). |
| 3 | ECHO PONG | Echo Pong | Off, On | On | On: the echo moves from left to right (all chips). Off: the echo repeats on each side. |

### 2.6 BENT

A circuit-bend board. The faults work only when **BEND** is up (on). When it is down, the output is the same as the stock instrument, bit for bit. A wire lights up when its fault is above 0.

| Row | On screen | Control name | Range | Default | Function |
|---|---|---|---|---|---|
| 1 | CLOCK | Clock Lift | 0 to 100 % | 0 % | Slows the chip clock. The pitch goes down (up to 2 octaves at 100 %). |
| 1 | DATA | Data Line | 0 to 100 % | 0 % | The chance that a level bit is grounded on each tick. On KEYGEN it also flips bits in the wave RAM. |
| 1 | ROW | Row Short | 0 to 100 % | 0 % | The chance that the table jumps to a different row. |
| 1 | TICK | Tick Drag | 0 to 100 % | 0 % | Slows the tick rate (up to 75 % slower). |
| 2 | GATE | Gate Tear | 0 to 100 % | 0 % | The chance that a tick is muted. |
| 2 | BLEED | Bus Bleed | 0 to 100 % | 0 % | Mixes an inverted, delayed copy of the output back into the output. |
| 2 | PINS | Pins | Low, Mid, High | Low | Selects the data bit for Data Line and the delay of Bus Bleed (1, 3 or 7 samples). |
| 2 | BEND | Bend | Off (down), On (up) | Off | Turns the BENT faults on. |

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
| 31 | Blast Bass | 2612 FM | FM bass, mono glide. |
| 32 | Zone Lead | 2612 FM | FM lead with vibrato and a damped echo. |
| 33 | Tine Piano | 2612 FM | Electric piano, long release. |
| 34 | Spin Brass | 2612 FM | Brass with the LFO. |
| 35 | Channel 3 Bells | 2612 FM | Color lane metal tones with echo. |
| 36 | DAC Kick | 2612 FM | Drum: DAC kick. |
| 37 | DAC Snare | 2612 FM | Drum: DAC snare. |
| 38 | Breadbin Bass | 6581 | Filtered pulse bass, mono glide. |
| 39 | Ninety Lead | 6581 | Saw lead through the filter. |
| 40 | Chord Machine | 6581 | Chord arpeggio on one voice. |
| 41 | Combo Organ | 6581 | Combined waves. |
| 42 | Home Kit Kick | 6581 | Drum: kick. |
| 43 | Home Kit Snare | 6581 | Drum: snare. |
| 44 | Speaker Chords | Beeper | Chords by multiplexing. |
| 45 | Pin Pulse Poly | Beeper | Pin pulses with key click. |
| 46 | Speaker Ticks | Beeper | 1-bit drum ticks. |
| 47 | Block Harp | Block 25 | Harp with echo. |
| 48 | Block Bells | Block 25 | Bells. |
| 49 | Redstone Loop | Block 25 | Table on the 10 Hz clock. |
| 50 | Block Kit | Block 25 | Drum: block kick. |
| 51 | Laser Sweep | 2A03 NTSC | Pitch sweep and note cut. |
| 52 | Duty Wah Lead | 2A03 NTSC | Duty sequence with vibrato. |
| 53 | Cart Chords | 2A03 NTSC | Chord arpeggio at 60 Hz. |
| 54 | Buzzer Bass | 3-8910 | Buzzer bass, mono. |
| 55 | Pocket Swell | Pocket DMG | Hardware envelope swell. |
| 56 | Crushed Cart | 2A03 NTSC | Crush, downsample, filter and echo. |
| 57 | Pluck Macro | 2A03 NTSC | Volume lane steps down to silence: a pluck. |
| 58 | Laser Drop | 2A03 NTSC | Pitch lane falls 18 semitones, volume lane fades. |
| 59 | Duty Sweep | 2A03 NTSC | Shape lane loops 12.5 % to 75 % and back. |
| 60 | Wah Bass | Pocket DMG | Shape lane loop, mono. |
| 61 | Chip Arp Macro | 3-8910 | A one-key arpeggio from the pitch lane (0, 4, 7, 12). |
| 62 | Siren Loop | 76489 | Pitch lane loops up and down. |
| 63 | Gated Pulse | 2A03 NTSC | Volume lane gates the note on and off. |
| 64 | Tremolo Lead | Pocket DMG | Volume lane tremolo with vibrato. |

## 4. Procedures

### 4.1 Play a minor arpeggio from one key

1. Go to the ARP page.
2. Set STEP 1 to STEP 4 to 0, +3, +7 and +12.
3. Set LENGTH to 4 and SPEED (Ticks) to 3.
4. Set Run to On.
5. Hold one key.

### 4.2 Lock the arpeggio to the MPC tempo

1. Go to the ARP page.
2. Set Clock to Host x24.
3. Set Ticks to 6 for 16th notes (24 ticks for each beat).

### 4.3 Play a sliding mono lead

1. Go to the PLAY page.
2. Set Mono and Glide to on.
3. Go to the ARP page.
4. Set Vibrato to 3 and Vib Speed to 5.
5. Play overlapping notes.

### 4.4 Play KEYGEN drums

1. Go to the PLAY page.
2. Set Chip to KEYGEN and Lane to Noise.
3. Turn Shape to select kick, snare, hat or zap.
4. Turn Noise Rate to set the tail length.

### 4.5 Play chords the way old games did

1. Go to the ARP page.
2. Set Arp Mode to Chord and Run to On.
3. Set Ticks to 1 and Clock to NTSC 60 for a fast shimmer, or Ticks to 3 for a slower one.
4. Hold a chord. The notes take turns on one channel.

### 4.6 Shape a 6581 bass

1. On PLAY, set Chip to 6581 and Shape to 2 (pulse).
2. On CHIP, set Pulse Width to 4, Cutoff to 6 and Resonance to 9.
3. Set Attack to 0, Decay to 6 and Sustain to 4 for a pluck.

### 4.7 Draw a pluck with a volume lane

1. On PLAY, set Chip to 2A03 NTSC.
2. On MACRO 2, set Vol Macro to Once and Macro Speed to 2.
3. On MACRO, set Vol Step 1 to 15, then lower each step to the right down to 0.
4. Play a key. The note falls away over 16 ticks. Set Vol Macro to Loop 1 for a repeating tremolo instead.

### 4.8 Add BENT faults

1. Go to the BENT page.
2. Set Bend to up (on).
3. Turn one fault control (for example Row Short) to 30 %.
4. Set Bend to down to compare with the stock sound.

## 5. Limits

- The console, PSG, FM, 6581 and beeper models are register-driven musical models. They are not cycle-accurate emulators of the full machines. The 6581 filter is a clean digital filter, not a model of the analogue chip.
- KEYGEN is an original engine. It does not load or play tracker modules. Block 25 is an original model of the note-block sound; it uses no game sounds.
- Macro lanes have 8 steps, one speed for all three lanes and no release step: a lane keeps going until the note ends. The shape lane has 4 values.
- The 2A03 sample channel (DMC), sound expansion chips and multitimbral parts are not in this version. 2612 FM has 4 patches (Shape) to edit with the CHIP registers; it does not load FM patch files.
- The CHIP registers are shared by all chips. When you change the chip, the eight values stay and mean something else.
- The wave RAM images are fixed. You cannot edit them on the MPC.
- Only one chip type plays at a time. Use more tracks for more chip types.

## 6. CPU

On a desktop computer (x86-64, 44.1 kHz, 128 frames), one instance uses about 0.1 % to 0.7 % of one core, from one note to a full Tone lane, on the 0.2.0 chips. The host simulator measures 0.09 % for its test pass on 0.3.0. The new chips were not benchmarked separately. CPU use on the MPC was not measured. Check the CPU meter of the MPC before you add many instances.
