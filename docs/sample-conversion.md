# Convert your own WAV to chip sample bytes

`tools/sample_converter.py` is an offline Python 3.10+ tool. It takes PCM audio you recorded, synthesized, or have rights to use and emits a **raw payload**, not a preset, ROM, tracker module, or MPC file. There are no downloads or third-party packages. These instructions do not assume a ChipCore wrapper can load the results. The converter does not install anything.

## Try it

From the ChipCore project folder, run:

```powershell
python tools/sample_converter.py nes my-kick.wav kick.dmc --region ntsc --rate-index 10 --initial-level 64 --audition kick-preview.wav
python tools/sample_converter.py gb my-single-cycle.wav cycle.bin
python tools/sample_converter.py amiga my-snare.wav snare.s8 --sample-rate 16000
python -B -m unittest discover -s tests -p test_converter.py -v
```

Use new output filenames. An existing output or preview is never overwritten. Invalid input or a target that cannot hold the full sound exits with status 2; no partial conversion or implicit trimming. Trim intentionally in an audio editor, lower the NES rate index, or lower the requested PCM8 rate. No output file includes playback settings: keep the successful command alongside the data.

To hear the converted bytes through the instrument's actual register model, build the CMake target `console-audition`. Example: `console-audition ntsc kick.dmc 10 64 through-nes.wav` (the same rate index and starting DAC used in conversion), or `console-audition dmg cycle.bin 60 500 through-pocket.wav` (MIDI C4, 500 ms). `pal` and `cgb` select the other profiles. The output is a new mono 44.1 kHz PCM16 WAV, ready for an ordinary MPC sampler track. The Python `--audition` decoder below and this C++ hardware-path audition are intentionally different. There is no Paula engine or raw-payload loader on the 0.1.0 touch panel.

For a reproducible example without any recordings, run this in an empty scratch directory to make a one-cycle triangle. Feeding it to `gb` produces `01 23 45 67 89 ab cd ef fe dc ba 98 76 54 32 10`:

```powershell
python -c "import wave; w=wave.open('my-single-cycle.wav','wb'); w.setparams((1,1,8000,0,'NONE','not compressed')); w.writeframes(bytes(8+16*x for x in (*range(16),*reversed(range(16))))); w.close()"
```

## What goes in

- One regular little-endian `RIFF/WAVE` file, at most **16 MiB**, **10 seconds**, **256 top-level chunks** including `fmt ` and `data`. Mono or stereo; 1,000–192,000 Hz; format tag 1; unsigned 8-bit or signed little-endian 16/24/32-bit PCM. Stereo is averaged at full precision before quantizing. Opposite-polarity channels cancel. No gain adjustment, dithering, or normalization.
- Exactly one `fmt ` chunk (16 bytes, or 18 with zero extension length) and one **nonempty**, whole-frame `data` chunk, in either order. The declared byte rate and block alignment must agree with the channel count, rate and width. Metadata chunks are skipped, not interpreted.
- RIFF size must match the physical file. Every chunk header, body and required odd-length pad byte must fit, including at the end of the file. Some writers omit the pad on a final odd-size `data` chunk; re-export if rejected. No float, extensible PCM, ADPCM, RF64, big-endian RIFX, or nested audio streams. Export plain integer PCM to convert those formats.
- The scanner skips metadata by offset and checks the **target-specific** sample budget before reading or allocating a PCM buffer. The buffer holds at most 1,920,000 signed 32-bit mono frames (7,680,000 bytes); decoding reads at most 4,096 frames / 32 KiB at a time. An advertised chunk size never directly sets a read or allocation size.

## NES: one DMC sample

**Output:** 1, 17, 33, …, 4,081 raw bytes for one `$4013` transfer; no address-alignment bytes or header. The length register is `(bytes - 1) / 16`. A caller must separately place the payload at a legal address, set `$4010`'s rate index and set `$4011`'s starting DAC level (0–127, default 64). A raw `.dmc` cannot specify these. No looping, IRQ timing, memory fetch, or initialization sequence is encoded.

`--region ntsc|pal` and `--rate-index 0..15` determine the bit clock. Defaults are `ntsc`, `15`. Each period below is in CPU cycles, in ascending register-index order:

```text
NTSC: 428 380 340 320 286 254 226 214 190 160 142 128 106 84 72 54
PAL:  398 354 316 298 276 236 210 198 176 148 132 118 98 78 66 50
```

Bit rate = nominal CPU clock / period; the tool uses the exact rational clocks `236250000/(11*12)` Hz NTSC and `53203425/(2*16)` Hz PAL. Maximum input duration = **32,648 bits / bit rate** (also subject to the WAV limits). At indices 0 and 15 that is 7.8073 s and 0.9850 s NTSC, or 7.8154 s and 0.9818 s PAL. A higher index affords finer time resolution but a shorter hit.

Each resampled value maps into one of 128 unsigned target bins. Starting from the requested DAC level, the encoder chooses the legal next level nearest the target (ties choose bit 1). The hardware consumes bit 0 first; 1 raises by 2 only if currently ≤125, and 0 lowers by 2 only if currently ≥2. An out-of-range step **holds**, preserving the initial level's parity. There is no wrap, clamp-to-opposite-parity, or exact “stay” bit in midrange.

The last partial byte and length padding alternate steps about the last encoded level. The first step goes toward 64 (up when already at 64); each pair returns to that level, including at a rail. This avoids the sustained downward ramp that zero bytes would produce. It is not a fade, a guarantee of absolute silence, or a seamless-loop correction.

`--audition` decodes the **actual padded payload**, including the initial-level convention, to mono PCM16 at the nearest integer bit rate. It renders `(DAC - 64) * 512` after each bit; it does not simulate the nonlinear console mixer or output filters. Original check: byte `93` hex, initial 63 → `65, 67, 65, 63, 65, 63, 61, 63`.

## Game Boy: one CH3 wave

**Output:** exactly 16 bytes for 32 unsigned 4-bit digital codes; the even-indexed code occupies the upper nibble, the next occupies the lower. Prepare a single cycle first. The tool maps the **entire** nonempty input (at most **100 ms**) onto one 32-step period. It does not detect pitch, pick a cycle, or discard a suffix. There is no sample rate in wave RAM.

Each code is the top four bits of the unsigned-offset sample. Increasing WAV amplitude means increasing **digital code**. On a DMG/CGB the physical DAC has negative slope, so the analog output is inverted relative to this digital convention. No volume shift, trigger behavior (including the initial buffered sample), or in-flight wave RAM access is modeled by this file.

## Amiga: signed PCM8

**Output:** raw two's-complement bytes in playback order, `80` = −128, `00` = 0, `7f` = +127. The requested `--sample-rate` is a conversion target, **4,000–28,000 Hz**, default **16,000 Hz**. The limit is a converter choice, not a universal maximum for Paula. Set the appropriate clock/period separately in a player. The file is not an 8SVX or MOD.

The encoder takes the high signed byte of each resampled value. An odd sample count gets one trailing signed-zero byte so the length is a whole number of DMA words. Maximum **131,070 bytes** (65,535 words; excludes the zero register encoding). At 16,000 Hz this is 8.191875 s. Placement in aligned chip RAM, period selection and playback control are outside this tool.

## Resampling and integration

Timed targets use `ceil(input_frames * target_rate / input_rate)` output ticks; even a sub-tick sound gets one. When reducing rate, each output bin averages all source-frame spans it overlaps, weighted by overlap. The final shortened bin is averaged over its actual span. This box filter reduces aliasing but is not a steep band-limited filter; prefilter demanding source material in an editor. When raising rate, the tool uses linear interpolation, holding the final frame for a timed sound or interpolating back to frame zero for a GB cycle. Timing and sample arithmetic use integers / exact fractions, with divisions rounded down.

Import from `tools.sample_converter` when running Python from the ChipCore root:

- `encode_nes(path, *, region="ntsc", rate_index=15, initial_level=64)`, `encode_gb(path)`, `encode_amiga(path, *, sample_rate=16000)` → immutable `Encoded(payload: bytes, active_samples: int, sample_rate: Fraction | None)`. `active_samples` counts DMC bits, GB steps, or PCM8 samples **before padding**. `sample_rate` is the DMC bit rate or requested Amiga PCM rate; it is `None` for a GB wave.
- `dmc_rate(region="ntsc", rate_index=15)` → nominal bit rate as `fractions.Fraction`.
- `decode_dpcm(payload: bytes, initial_level=64)` → one unsigned DAC-level byte per bit of a legal payload, padding included.
- `dpcm_audition_wav(payload, *, region="ntsc", rate_index=15, initial_level=64)` → complete mono PCM16 RIFF/WAVE bytes. The encoding/decoding functions do not write files. Invalid input/settings raise `ValueError`; filesystem errors raise `OSError`.

## References and evidence

- [Blargg's original NES APU hardware investigation](https://www.nesdev.org/apu_ref.txt), “DMC”: NTSC transfer length, shifter, and gated ±2 updates. Those tests did **not** establish PAL periods. [NESdev: APU DMC](https://www.nesdev.org/wiki/APU_DMC) supplies both period tables; [NESdev: clock rates](https://www.nesdev.org/wiki/Cycle_reference_chart) supplies nominal region clocks.
- [Pan Docs: wave pattern RAM](https://gbdev.io/pandocs/Audio_Registers.html#ff30ff3f--wave-pattern-ram) documents packing and the distinction between RAM order and the first newly read sample on trigger. [Pan Docs: DACs](https://gbdev.io/pandocs/Audio_details.html#dacs) documents analog polarity.
- [Commodore Amiga Hardware Reference Manual, chapter 5](https://www.theflatnet.de/pub/cbm/amiga/AmigaDevDocs/hard_5.html), “Forming and Playing a Sound”: signed 8-bit samples, byte order, and word DMA lengths. [Microsoft: RIFF](https://learn.microsoft.com/en-us/windows/win32/xaudio2/resource-interchange-file-format--riff-) documents chunk sizes and word padding.

The quantizer, filtering, limits, and padding policy are original converter choices; the references describe the hardware and file formats. Tests generate all their own audio and verify raw bytes, not a listening comparison or a hardware test.
