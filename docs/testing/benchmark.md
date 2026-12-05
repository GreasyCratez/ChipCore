# ChipCore native render benchmark

This tests the header-only core that runs inside the plugin, without a plugin host. It is not a measurement from an MPC and is not an estimate of how many tracks a Key 61 can run.

## Measured on 2026-12-05

AMD Ryzen 7 5800X3D, x86-64, 44.1 kHz / 128 frames. The native Windows build used Zig's Clang 22.1.8, `-std=c++17 -O2 -Wall -Wextra -pedantic`, user + kernel process CPU time from `GetProcessTimes`. Measured headers (SHA-256 prefixes, LF): `instrument.h` `22bf8eb9fe36`, `console.h` `8425ba02b8c3`, `psg.h` `409483117ee0`. All 42 workloads produced signal and retained the requested number of voices. Across the six profiles:

- One held note: **0.075–0.325%** of one core. Full Authentic tone lane: **0.08–0.29%**. Full expanded tone lane: **0.15–0.69%**.
- Full expanded tone plus macros and all six BENT faults: **0.15–0.61%** with all faults at maximum; **0.16–0.64%** at near-maximum tick rate. The expanded noise stress case was **0.20–0.61%**.
- Four independent expanded instruments with fast macros and BENT: **0.58–2.72% total**. Per profile, NTSC 0.79%, PAL 0.83%, DMG 0.67%, CGB 0.58%, AY 2.72%, SN 1.10%. The AY row held **24 tones** in total. Its p99 callback was 133 µs; its maximum was 276 µs.
- Scheduling matters: the largest observed callback in the selected trials was **5.42 ms** (NTSC full Authentic), over a 2.90 ms block, even though its p99 was only 4.6 µs. This was an ordinary desktop process, not a real-time thread or a glitch-free guarantee.
- `sizeof(Instrument)` = **40,752 bytes** (about 39.8 KiB) on both native compilers; four state objects total 163,008 bytes before external buffers. Windows executable sizes: 1,039,360 bytes for the benchmark and 1,008,128 for the renderer (unstripped).

A separate Ubuntu/WSL x86-64 run used **g++ 13.3.0** (`Ubuntu 13.3.0-6ubuntu2~24.04`, `-O2`). The original 1,024-block-per-trial version exercised all 42 rows. In that run the heavy four-instance AY row took **3.00% wall time** and approximately **3.15% CPU**; several short single-instance rows rounded to *zero* on the process clock. Do not treat those zeros as idle cost. The longer adaptive trials above were introduced for this reason. The WSL renderer was 88,800 bytes on disk; GNU `size` reported 57,900 bytes text, 4,816 data, 568 BSS. Binaries from the two platforms have different runtimes and debug/linker settings and should not be compared as code-quality scores.

The separately built 0.1.0 MPC plugin artifacts present during this run measured 216,208 bytes for ARM32 and 268,104 bytes for ARM64; these are on-disk files, **not** per-instance RAM measurements or ARM CPU results.

## Reproduce

From `plugins/ChipCore`, in a native Linux or WSL shell:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -pedantic tests/bench.cpp -o /tmp/chipcore-bench
/tmp/chipcore-bench
g++ -std=c++17 -O2 -Wall -Wextra -pedantic tools/offline_renderer.cpp -o /tmp/chipcore-render
size /tmp/chipcore-bench /tmp/chipcore-render
```

The benchmark fails if the expected number of physical channels isn't active both before and after timing, or if the sampled stereo output is non-finite or silent over a trial. It prints one CSV row per workload so changed builds can be compared on the same machine.

## What the numbers mean

- 44,100 Hz, 128 frames per call, 2.902 ms per audio callback. Each trial warms up for 128 blocks and then times batches of 2,048 blocks until it accumulates at least 320 ms of process CPU time. Shorter trials returned zeros on this WSL CPU clock. Three independent trials; the reported row is the trial with the median **process CPU / simulated duration** ratio. No disk I/O, host, skins, audio-driver buffering, resampling, or effect chain is timed.
- CPU% = process CPU seconds / simulated audio seconds × 100, using POSIX `std::clock` on WSL or `GetProcessTimes` on Windows. Wall% measures elapsed time instead; pauses by the scheduler can increase it. `p99_us` and `max_us` are per-callback wall durations, including all instances in that case, for that trial. Timing and sparse stereo output reads are included. A finite observed maximum is not a real-time guarantee.
- One held tone; all authentic tone channels (2 on either console family, 3 on either PSG); all expanded tone channels (two physical chips, 4 or 6 tones). This is maximum *playable polyphony on the selected lane*, not every register of every channel sounding simultaneously. Decay is disabled throughout so these are sustained loads, not a few active blocks followed by silence.
- Stress workloads run all four macro steps at one tick per row, maximum-length pitch excursions, and all six BENT faults with high pins. The synthetic host tempo is the core's 1000 BPM ceiling. One case sets every fault to 100%; a second leaves tick drag at 1% because maximum drag actually **reduces** the number of row updates. Four independent expanded instruments run in series in the fast case. The noise lane is also measured at its full channel count. These stress settings are not musical presets or a proof of the worst possible execution time.
- `sizeof(Instrument)` is per-instance C++ state, including preallocated banks for other chip families. Executable sizes describe native benchmark/renderer tools, not per-instance memory, MPC binary size, host overhead, or peak resident memory.
