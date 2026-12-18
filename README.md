# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project targeting Android 10 (API 29) and newer. The Android application uses a Kotlin lifecycle/UI shell and a native C++17 core through JNI.

## Current status: P0 platform skeleton

This first commit establishes the Android project structure, native shared library, explicit JNI registration, and lifecycle boundary. It is **not yet an emulator**: ROM loading, CPU execution, memory mapping, GPU, audio, input, and AOT translation are not implemented.

## Targets

- Minimum Android version: Android 10 / API 29
- Primary ABI: `arm64-v8a`
- Native library: `libdsdou.so`
- Kotlin package: `com.dsdou`
- JNI bridge class: `com.dsdou.EmulatorController`
- App-private data root (reserved): `files/dsdou/`
- AOT cache root (reserved): `files/dsdou/aot/<rom-hash>/`

## Build

Open this repository in Android Studio with Android SDK Platform 35 and Android NDK/CMake installed. Sync Gradle, then build the `app` configuration for `arm64-v8a`.

The project uses Android Gradle Plugin 8.7.3, Kotlin 2.0.21, CMake 3.22.1, and C++17. Android Studio can generate the Gradle wrapper for the installed Gradle distribution if one is not present.

## Planned milestones

1. **P0 — Platform skeleton:** Android app, CMake native library, JNI lifecycle.
2. **P1 — Core foundation:** ARM9/ARM7 CPU state structures, memory bus, host-testable unit tests.
3. **P2 — Interpreter:** ARM/Thumb decoding and correctness-first execution.
4. **P3 — DS hardware:** timers, interrupts, DMA, input, and memory-mapped I/O.
5. **P4 — Video/audio:** 2D rendering, staged 3D implementation, audio pipeline.
6. **P5 — AOT:** optional persistent translation with strict W^X and interpreter fallback.

## Legal and implementation policy

No Nintendo BIOS, firmware, commercial ROMs, encryption keys, or copyrighted assets/code are bundled. Testing should use self-built homebrew or freely licensed test ROMs, and users must supply dumps they are legally entitled to use.

AOT is a later optimization, not a prerequisite for correctness. The interpreter remains the reference implementation and fallback. Executable memory must follow W^X; simultaneous writable-and-executable mappings are not part of the production design.
