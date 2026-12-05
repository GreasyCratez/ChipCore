# Desktop validation - ChipCore 0.1.0, 2026-12-05

**Windows x64 and Linux x86_64:** the shipped modules passed the binary smoke host and [pluginval 1.0.4](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4) at strictness **10/10**. Both independent scans found one GreasyCratez ChipCore VST3 with 17 programs and stereo output. The tests included cold/warm opens, state, automation, concurrent parameter checks, and parameter fuzzing.

The separate ChipCore host loaded each actual binary by its factory export. It checked the 24 controls against the core metadata, selected and rendered all 17 patches, compared note/CC events at exact sample offsets against split-block renders at 44.1/48/96 kHz, and checked a saved edited patch in a fresh instance. Pedal, wheel, panic, no-audio parameter flushes, and rejecting a truncated state were exercised.

- **Windows:** native execution on Windows 11 x64, Zig 0.17.1. Pluginval's Windows report is under `build/windows/validation/`.
- **Linux:** an initial Ubuntu 24.04 WSL/GCC 13.3 build passed the smoke test. The delivered later build targets glibc 2.31 via Zig 0.17.1. Its binary passed both the smoke host and Linux pluginval level 10 inside a local diskless x86_64 Linux VM with Ubuntu 24.04 user-space libraries. The VM powered off after testing. No installation on a remote Linux host was performed.
- **macOS:** cross-built using Zig 0.17.1. The universal Mach-O was checked for Intel x86_64 and Apple Silicon arm64 slices, `_GetPluginFactory`, `_bundleEntry`, `_bundleExit`, and system-only library dependencies. The bundle contains an `Info.plist` and `PkgInfo`. **No macOS execution, Gatekeeper validation, notarization, or DAW playback test was performed.**

SHA-256 of the module **inside** each verified bundle (not the ZIP):

```
windows  1ca6288d85f70302ecf3dd09e50d825168002b211fcedb8df9e794fe240ac9cd
linux    5090c73949bfe7aebb551c6668533aeea9dd699a223eabd21f152b6486c26959
macos    9d7ede5c0bbed571f5648dc73a867d2b801d518d72510c7722e082db30c36ef5
```

The transfer ZIPs were read back: each contained the matching binary and all four license/notice files, and the executable mode was preserved. Pluginval was an external test executable, not linked to the plugin or included in the ZIP. Its optional Steinberg validator was not supplied. No commercial DAW, hardware audio path, or MPC is implied by these desktop tests.
