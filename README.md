# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project targeting Android 10 (API 29) and newer. The Android application uses a Kotlin lifecycle/UI shell and a native C++17 core through JNI.

## Current status: P1 — CPU state, memory bus, and a small interpreter subset. Still not functional as an emulator.

P1 adds separate ARM9/ARM7 architectural state, a mapped little-endian memory bus with RAM/MMIO region abstractions, an intentionally small ARM interpreter subset, a host-side Catch2 test target, and a JNI smoke-test entry point. Thumb instruction execution remains unimplemented. The interpreter is not connected to the app's frame loop. **DS games do not boot or run.**

## Targets

- Minimum Android version: Android 10 / API 29
- Target SDK: 29
- Primary ABI: `arm64-v8a`
- Native library: `libdsdou.so`
- Kotlin package: `com.dsdou`
- JNI bridge class: `com.dsdou.EmulatorController`
- App-private data root: `files/dsdou/`
- C++ standard: C++17

## Build and test

Host tests (desktop Linux; macOS should also work with a C++17 toolchain and network access for Catch2 FetchContent):

```sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
```

Android build: open the project in Android Studio with Android SDK Platform 35, Android NDK 26, and CMake 3.22.1 installed. Build the `app` configuration for `arm64-v8a`. The P1 native smoke check is exposed as `EmulatorController.nativeSmokeTest()`; it is not an emulation test.

## P1 boundaries

Implemented: CPU register/CPSR/mode state foundations, banked register storage, basic PC pipeline accessors, memory mapping and mirroring, RAM and callback-driven MMIO test regions, and a limited ARM instruction subset.

Deliberately deferred to P2+: cartridge loading; BIOS HLE; real hardware MMIO addresses; timers; DMA engines; GPU; audio; AOT backend; execution caching; save states. The current bus carries DMA access-kind metadata, but no DMA engine exists.

## Legal and implementation policy

No Nintendo BIOS/firmware/commercial ROMs included or distributed; not affiliated with Nintendo. No encryption keys or copyrighted assets/code are bundled. Tests use hand-crafted instruction words and synthetic memory only. Users are responsible for ensuring they have rights to any data they supply.

The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works. Executable memory must follow W^X; simultaneous writable-and-executable mappings are not part of the production design.
