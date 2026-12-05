# Computer validation record

This file records the computer tests of the shared C++ engine, the SDK host simulator and the desktop VST3 hosts. The section "What ran" gives the 0.1.0 results. The section "0.2.0" gives the results for this version. These tests do not prove a complete emulation of any chip. The device tests are in [tested.json](../tested.json).

## 0.2.0

- `python tools/build_all.py`: 935 console checks, the AY/SN vectors and 1935 instrument assertions (all 7 chips) pass. The realtime test runs 18,000 variable blocks with 0 allocations.
- SDK validator: 0 errors, 0 warnings. `host_sim`: 19 passed, 0 warnings, 0 failures. `mpc_parity`: all 30 programs match the portable DSP.
- The 24 demo files of 0.1.0 render byte for byte the same (the 0.2.0 driver features are off at their defaults).
- Windows desktop VST3: smoke host and pluginval 1.0.4 at strictness 10 pass. The macOS and Linux desktop bundles were not rebuilt for 0.2.0.
- 0.2.0 was played on an MPC Key 61 (MPC OS 3.10.1.12) on 2026-12-05. CPU use on the MPC was not measured.

## What ran (0.1.0)

- **SDK baseline:** unmodified `examples/SimpleSynth` from official SDK 1.1 at `c2a720c87dd68cec2d95fe0382099f9b279c3707`: both ARM targets built, SDK validator clean, native host simulator 19 passes.
- **ChipCore MPC:** native DLL plus armhf ELF32 and AArch64 ELF64. SDK validator: **0 errors, 0 warnings**. Highest referenced libc symbol versions reported for those ARM builds: GLIBC 2.27 and 2.29 respectively. The SDK simulator loaded the actual DLL, played notes, exercised transport and state, produced stereo WAV and finished **19 passes, 0 warnings, 0 failures**. Separately, `mpc_parity` overwrote and restored chunks and compared offset-MIDI output from all **17 programs** against the portable DSP. Neither test runs the ARM binary on a Key 61.
- **Core:** 935 console assertions, 998 instrument assertions, AY/SN register/divider/envelope/LFSR and multirate vectors. Realtime stress: 18,000 variable blocks over all six profiles, finite bounded stereo, zero intercepted C++ allocations or frees. BENT bypass is bit-identical when its other controls move, including across block partitions. These tests are not proof that every host makes realtime guarantees.
- **Offline tools:** CMake/CTest ran all six targets, including the two converters feeding both NES regions and both Pocket models through the real DAC backend. Malformed samples, offsets, truncations, over-budget data and attempts to overwrite are checked. Python converter and patch exchange suite: **23 tests**, including the actual native MPC wrapper and independent Pedalboard 0.9.26 on Windows. The destination host's exported preset is a template; only control values transfer. The `.xpl` outer XML fixture follows the SDK; it did not come from a physical MPC.
- **Demo check:** eight original scores, eight MIDI clips and eight audible WAVs. Re-rendered on the same Windows release build, compared all **24 files byte-for-byte** and checked boundaries/clip counts and Single vs Dual. Cross-compiler floating point need not give identical PCM16 bytes: a previous CGB noise render differed by one quantization unit in two of 299,880 channel samples.
- **Desktop:** Windows x64 and Linux x86_64/glibc 2.31 both ran the binary smoke host and Tracktion pluginval 1.0.4 at strictness **10** (`SUCCESS`). Linux ran the cross-built release binary in an isolated local Linux VM with Ubuntu user-space libraries. Host tests cover a stereo output, offset note/parameter handling, pedal and pitch wheel at 44.1/48/96 kHz, all factory programs, oversized event/automation queues, edited state and truncated state. Pedalboard's Windows scanner takes the inner PE module of the exact bundle. macOS universal: checked both Mach-O architectures, entry points and system-library dependencies; no macOS load, listening or notarization test. [Exact tested payload hashes](../desktop/VALIDATION.md).
- **Distribution:** the local OpenMPC catalog checker returned `OK` with zero warnings for both architecture ZIPs. Desktop ZIPs contain the entire bundle and the relevant MIT, BSD and ISC notices. Archive/container success is not installation, publication or admission to a catalog.

## How close does the synthesis get?

**Whole-profile rating: Level 1** for the playable NES, Game Boy, AY and TI models (verified basic synthesis). Some subsystems have stronger evidence; do not extend it to an entire chip. BENT is Level 0 by design. Unimplemented architectures have **no rating**, not a Level 0 emulator.

Ten comparisons for RP2A03/07 pulse duties and triangle and eight for DMG pulse duties and TI tones used independently rendered music-file fixtures. The tests generate minimal NSF/GBS/VGM register programs from scratch and render them with a separate FFmpeg 9.0.2/libgme process. No recordings, third-party songs or ROMs ship. Hysteretic crossings measure pitch; Hann-windowed sine/cosine projections measure harmonics in steady state, not the trigger transient. Across 18 cases, the largest ChipCore deviation from register-derived pitch was **0.00370%** or less; the largest absolute difference from the reference in either `H2/H1` or `H3/H1` was **0.05275** or less. Acceptance: each source within 0.2% of expected pitch, both harmonic-ratio differences below 0.08. See the [NES measurements](testing/nes-reference.json), [DMG/TI measurements](testing/psg-reference.json) and original fixtures in `tests/reference_*.py`.

These are **not** tests of whole-song playback, phase identity, every alias, full bus-write timing, console output voltage, every DAC code or the complete filter transfer function. The [console](console-engine.md) and [PSG](psg-engine.md) tests separately cover individual digital units. All 131,072 tested AY ticks matched the unmodified pinned Ayumi source; this tests adaptation fidelity, not independent silicon measurements. No full Level 2/3 register compatibility, Level 4 hardware calibration or Level 5 cycle accuracy is claimed.

## Performance and repeatability

See the [42-workload benchmark](testing/benchmark.md) for machine, compiler, DSP source hashes, process CPU, callback timing including outliers, memory and workloads. `sizeof(Instrument)` is 40,752 bytes on the measured x86-64 builds. Do not infer Key 61 track count from a Ryzen desktop. No sample-streaming or Hybrid CPU budget exists.

The build and test commands are in [RELEASING.md](RELEASING.md) and the [README](../README.md). Generated evidence lives in `build/{validate,host_sim,mpc_parity,console_test,psg_test,instrument_test,realtime_test}.log`, `build/core-native/Testing/Temporary/LastTest.log`, `desktop/build/windows/validation/` and `release/chipcore/catalog_check.txt`. The JSON spectrum measurements and benchmarks live in the source tree so they survive a clean build.
