# ChipCore: the two PSG profiles

These are **chip models, not machine emulators**. A bank is one chip. The driver
programs its real number of channels. MIDI note, Color, Noise Rate, velocity,
reset-to-silence, dual chips and output coupling are instrument decisions, not
reconstructed tracker software or original-board behavior.

## Profile 4 — GI AY-3-8910

Assumed external clock: **2,000,000 Hz**. One 12-bit period per channel, three
square-wave flip-flops, one 17-bit shared noise generator, one shared envelope
and three 4-bit DACs. There are no independent noise oscillators per key.

- Tone frequency is `clock / (16 × max(1, TP))`; the driver rounds to the nearest
  divisor, 1..4095, not a floating-point oscillator frequency. A4 uses TP=284,
  about 440.14 Hz. Each CLK/8 tick advances all three tone counters. Pitch writes
  do not reset phase.
- The noise register is 5-bit. It shifts a right-shifting LFSR at
  `clock / (16 × max(1, NP))`, seeded to 1; bits 0 XOR 3 feed bit 16. Noise Rate
  0..15 selects periods `1 + 2 × control` (1..31). Higher values are slower.
- Each mixer gate is `(tone_bit OR tone_disabled) AND (noise_bit OR noise_disabled)`.
  Disabling both passes a constant high to the DAC; it does **not** mute the
  channel. R8/9/10 bit 4 selects the shared envelope in place of fixed volume.
- Decimal R11/R12 form the 16-bit envelope period; R13 is shape/retrigger.
  GI's original register names are **octal**: its R13/R14/R15 mean our decimal
  11/12/13. One 16-step ramp takes `256 × EP` master clocks. Triangle shapes
  require two ramps and repeat the turning-point levels. All 16 Continue,
  Attack, Alternate, Hold combinations are implemented. TP/NP zero act as one;
  EP zero runs at half the period of one (not used by the MIDI driver).
- The DAC uses Ayumi's normalized 16-level AY table; its adjacent pairs are for
  AY, **not** the 32 distinct levels of a YM2149. Three independent ideal voltage
  outputs are averaged. There is no load-dependent, nonlinear resistor network.

**Playing it:** Tone = fixed volume and square wave; Noise = fixed volume
and shared noise alone. Color = square wave under the internal envelope, with
the shared noise gate also enabled if Noise Rate is nonzero. Its envelope ramp
tracks roughly one eighth of the played note frequency. Shape 0/1/2/3 on note-on
selects R13=8/10/12/0 (repeating fall, down/up triangle, repeating rise, fall
once and hold zero). Because writing R13 starts over, continuous updates leave a
new shape for the next trigger. When Color needs an independent performance
level, ChipCore scales the **post-DAC** signal by `AY_DAC[level]`; real AY
envelope mode ignores all four fixed-volume bits. A full-level Color voice has
unity external trim. A Color trigger restarts **all** envelope-enabled channels.
Changed per-voice noise/envelope-period settings write the shared registers;
the last change wins. Re-sending unchanged controls on a held key does not take
ownership back. Releasing a key does not restore an older register value.

## Profile 5 — discrete TI SN76489 (non-A variant)

Assumed external clock: **3,579,545 Hz**, with the input prescaler present.
The [TI data sheet](https://retrocdn.net/images/e/e0/SN76489_Application_Manual.pdf)
describes the closely related **AN** interface. For the selected non-A part,
we use the tested configuration in [MAME's SN76496 family source](https://github.com/mamedev/mame/blob/caca3844d9a9a1a7c24b5df2d6eb5933e91c2c44/src/devices/sound/sn76496.cpp):
inverted output, 15-bit ring, right shift, XOR of bits 0 and 1 into bit 14 in
white mode, bit 0 recirculated in periodic mode. Output uses bit 0. This is
**not** the SMS/Mega Drive 16-bit 0/3-tap integrated PSG, an NCR variant, or
the low-clock SN94624. TI's manual does not specify the feedback taps.

- Three 10-bit tone registers give `clock / (32 × N)`, with zero interpreted as
  1024 on TI silicon. Notes are rounded and clamped to divisors 1..1024; A4
  uses 254 (~440.40 Hz). Requested notes below ~109.24 Hz hit the low limit.
  Changing the reload value does not discard the current down-count.
- Channel 4 is **one** noise shift register. The four physical shift rates are
  `clock/512`, `clock/1024`, `clock/2048`, or tone channel 3's frequency.
  Noise Rate ranges 0..3, 4..7, 8..11, 12..15 select these respectively.
  Periodic mode produces a 1-in-15 pulse train (fundamental = shift rate / 15).
  White mode traverses 32,767 nonzero states before repeating.
- Four attenuators implement nominal 0..28 dB attenuation in 2 dB steps;
  nibble 15 is off. Instrument level 15 means attenuation 0; level 0 means off.
  The eight registers support the TI latch/continuation encoding in the
  low-level core. Raw noise-register writes always reseed to `0x4000`.
- Tone uses slots 0..2. Both Color (periodic) and Noise (white) use slot 3.
  Shape does not change SN duty cycle. In the first three rate ranges the noise
  key's pitch has no effect, as there is no pitch register for that channel.
  With the linked rate selected, slot 3 may program an **unclaimed** tone-3
  register: target shift rate = 15 × note frequency for periodic, or the note
  frequency for white. A claimed tone-3 note wins and the same divider sets both
  voices' rates; releasing it returns control to the still-active noise note.
  The noise divider follows twice the tone period as in MAME; exact sub-cycle
  phase at a rate change is not modeled as an electrical tap on a pin.
- A new noise note strobes the LFSR reset. To honor the bank's
  `voice(..., trigger=false)` contract, a live rate/mode change alters the
  configuration without the raw bus write's reseed. Tone timers and noise
  divider countdown continue even on retrigger.

## Host conversion and scope

`core/psg.h` is a header-only portable C++ interface. `sample()` integrates
each piecewise constant DAC level over the host sample aperture, including both
fractional end ticks. At 44.1 kHz there are about 5.67 AY or 5.07 TI internal
ticks per output sample. This is a box-average reconstruction, **not** a
brick-wall anti-alias filter or an emulation of a particular speaker or board.
An 8 Hz nominal one-pole DC blocker makes the single-ended chips usable as
audio sources. The inputs are bounded in [0,1] or [-1,0]; subtracting their
bounded running mean limits output magnitude to 1 without clipping. A fully
muted bank outputs zero. Reset initializes deterministic phases and mutes all
attenuators; it does not emulate analog power-on transients. The driver can
skip an entirely idle bank rather than advancing its phase through silence.

No sample-loop allocations, locks, I/O, transcendental functions or host calls.
No CPU, bus wait/READY timing, GPIO, external audio input, analog tolerances,
stereo wiring, ROMs, samples, or system software. No claim of bench-level
analog accuracy or hardware listening tests.

## Primary sources and implementation audit

1. General Instrument, [AY-3-8910/8912 Programmable Sound Generator Data Manual](https://www.rbrobotics.com/Downloads/voice_man_01-10.pdf),
   February 1979, §§3.1–3.5 (periods, enables, amplitude, envelope diagrams);
   [register transcription](https://silicon-heaven.com/howel/parts/ay3891x_datasheet.htm).
2. Texas Instruments Engineering Staff, [SN76489AN data sheet](https://retrocdn.net/images/e/e0/SN76489_Application_Manual.pdf),
   “Tone Generators”, “Noise Generator”, tables 1–3 and data formats; [TI applications report](https://prof-80.fr/images/ChromaTrs/ChromaTrs/SN76489A_ApplicationsReport.pdf)
   also distinguishes the SN76489 and SN76489A output drive. These family
   documents cover dividers and registers; they are not a complete silicon netlist.
3. [Maxim / SMS Power: hardware variant and noise research](https://www.smspower.org/Development/SN76489),
   with measurements credited to John Kortink, Charles MacDonald and Daniel
   Bienvenu. Aligns discrete vs Sega tap/duty choices. For zero-divider and
   polarity differences use the *specific* MAME device, not a generic Sega rule.
4. [Ayumi](https://github.com/true-grue/ayumi/tree/07c08b4874c359169e4a028edf73f046d8b763e2),
   Peter Sovietov, MIT. `third_party/psg/ay8910.h` adapts `ayumi.c`'s digital
   counters, taps, mixer and AY DAC data; collapses duplicate AY levels;
   replaces its stereo, interpolation, FIR and DC stages. The EP=0 behavior
   follows the silicon note in [MAME's AY reference](https://github.com/mamedev/mame/blob/caca3844d9a9a1a7c24b5df2d6eb5933e91c2c44/src/devices/sound/ay8910.cpp)
   rather than Ayumi's clamp. No MAME AY source is included.
5. `third_party/psg/sn76489.h` adapts **only** MAME's individually
   BSD-3-Clause `src/devices/sound/sn76496.cpp` at the revision linked above.
   The original per-file copyright identifies Nicola Salmoria, with
   contributions by others. No MAME framework, general GPL material, or other
   MAME file is built. [floooh/chips at the reviewed revision](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791/chips)
   has an AY device, but no TI SN76489; no source from it was used.

The complete upstream notices for both adaptations are in
[`third_party/psg/NOTICES.txt`](../third_party/psg/NOTICES.txt). Include them
in **every source and binary distribution**. ChipCore's bank and tests are
MIT; that does not relicense the TI port. The two adapted headers are the frozen
implementation; a normal build requires no network access.

## Reproduce the checks

From the plugin project root in WSL or Linux:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror tests/psg_test.cpp -o /tmp/psg-test && /tmp/psg-test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined tests/psg_test.cpp -o /tmp/psg-sanitize && /tmp/psg-sanitize
```

These check register masks/latch bytes; tone divisors; all mixer gate states;
all 16 AY shapes, turning points and DAC steps; full 131,071/32,767-state white
periods; periodic-noise duty and note pitch; TI attenuation; shared register
behavior; trigger-free rewrites; reset determinism; signal bounds and output
frequency at 22.05, 44.1, 48, 96 and 192 kHz. A cross-rate test checks that one
host aperture equals four adjacent higher-rate apertures before DC coupling.

`python third_party/psg/verify_upstream.py` is an optional additional developer
test (GitHub CLI + g++; on Windows it uses the SDK's Zig or WSL g++). It downloads only the named
reference sources/licenses into temporary storage or memory, checks their
immutable **Git blob IDs** and the complete notice texts, then compares
131,072 AY internal ticks against unmodified upstream `ayumi.c`. No ROM,
recording, or third-party binary is used; none of those downloads are packaged.
