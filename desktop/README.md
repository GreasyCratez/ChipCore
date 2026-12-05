# ChipCore desktop VST3
GreasyCratez ChipCore uses the same `../core/instrument.h` as the MPC instrument. The desktop module has one stereo output, one omni note input, 40 automatable controls, and a standard VST3 program list with all 30 named factory patches. It uses the DAW's generic parameter editor; it does not display the MPC skin. See [verified platforms and exact binaries](VALIDATION.md).

## Build and test
From the ChipCore project root:

```
python desktop/build.py
python desktop/validate.py --level 10
```

The first command builds the native bundle and a separate test host, then loads and plays the actual bundle. It needs Python 3.9+ and a C++17 compiler. Windows x64 defaults to Zig (`ZIG`, `zig` on PATH, or this MPC SDK's existing Zig). Linux x64 defaults to `c++`; macOS uses the Xcode command line tools. `CXX` can select an alternative GCC/Clang-style compiler. No CMake, JUCE, DPF UI, local plug-in installation, or DAW is required.

The optional second command runs Tracktion's GPL-3.0 **pluginval 1.0.4** as a separate test application. On Windows/Linux it uses `gh` to acquire the pinned release binary and verifies its SHA-256; it never becomes a plugin dependency. Linux pluginval may need desktop runtime libraries or a display server. To use an already installed validator, pass `--exe PATH`. On macOS, supply the executable inside `pluginval.app`. Reports are in `desktop/build/<platform>/validation/`. The official Steinberg validator is not needed or invoked.

Native outputs: `desktop/build/windows/ChipCore.vst3`, `desktop/build/linux/ChipCore.vst3`, `desktop/build/macos/ChipCore.vst3`. For transfer, each folder also contains `ChipCore-<version>-<platform>-vst3.zip` with Unix execute permissions preserved. Install the **entire bundle**, not its inner binary. User-level VST3 locations include `%LOCALAPPDATA%\Programs\Common\VST3` (Windows hosts that support it), `~/.vst3` (Linux), and `~/Library/Audio/Plug-Ins/VST3` (macOS); rescan your DAW. macOS native builds are universal Intel/Apple Silicon, locally ad-hoc signed, not Developer ID signed or notarized.

`python desktop/build.py --mac-cross` uses Zig to build and inspect both Mach-O slices without running them. `--linux-cross` produces `desktop/build/linux-cross/ChipCore.vst3` and a matching `host-smoke` targeting Linux x86_64/glibc 2.31+. Run `./host-smoke ./ChipCore.vst3/Contents/x86_64-linux/ChipCore.so` from that directory on Linux. Native Linux builds use the build machine's libc baseline and a separate `desktop/build/linux/` folder. These scripts never publish, install, or deploy.

## Host behavior
- Notes, wheel, controllers, program recalls and automation points are applied at their sample offsets, not just at block start. On the same sample the patch is selected first, parameter/controller edits run next, then notes fire. Zero-frame parameter flushes are supported.
- CC64 sustains, CC121 releases the pedal and centers pitch, and CC120/123 silence all notes immediately. The wheel is bipolar and the tracker can follow valid host BPM. This is a single omni instrument, not 16 multitimbral parts.
- Plain parameter values, labels, ranges, and step counts are read from `../core/patch.h`. Project state saves the current program **plus all edits**, not live notes or oscillator phase. The append-only parameter order and class IDs are permanent. Versioned little-endian state tolerates older parameter counts and rejects truncated states without a partial restore.
- The processor and controller are separate VST3 objects. A lock-free mailbox transfers state to the rendering thread; the processing loop uses bounded stack storage and does not allocate. Audio output is stereo float32 at the shared core's 22.05–192 kHz range. The signal is centered by design.

## Dependencies and licenses
The only VST3 interface dependency is **Travesty** from [DISTRHO/DPF](https://github.com/DISTRHO/DPF/tree/4238e1c7f0351bbe488d79f0899c540543ac7583/distrho/src/travesty), ISC. `dependency.py` verifies the pinned archive (`00124d998e7ee034768c830ecfe16423ceb618d98410d13fef1be137b7076002`) before extracting those headers to `.deps/`. Cached builds work offline. `plugin.cpp`, `controller.hpp`, and `processor.hpp` are original MIT wrapper code, not DPF's plugin backend or Steinberg SDK source. No official SDK, proprietary instrument files or ROMs are downloaded. Each bundle contains the original instrument license, Travesty notice, NES and PSG code notices in `Contents/Resources`.

The binary smoke host checks lifecycle, buses and parameter metadata, every named program, playable output, note and CC offsets against split-block renders at three rates, zero-frame automation, sustain, pitch bend, panic, saved edited-state restoration into a fresh instance, and rejection of truncated state. Passing it is not a claim that every DAW, macOS Gatekeeper, or physical audio device has been tested.
