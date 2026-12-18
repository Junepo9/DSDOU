# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a native C++17 core.

## Current milestone and status

**P3 — CI-verified DS memory-map, MMIO-boundary, and Thumb-execution foundation. Not a playable emulator.**

P3 replaces the P2 synthetic RAM placeholders with separate ARM9 and ARM7 bus views over the documented DS memory layout. The implementation includes ARM9 ITCM and DTCM windows, shared 4 MiB Main RAM, WRAMCNT-controlled shared-WRAM banks and mirrors, the ARM7's private 64 KiB WRAM, separate CPU I/O boundaries, VRAM placeholder windows, and GBA Slot ROM/RAM boundaries. Main RAM and shared WRAM use shared physical backing where appropriate.

Each CPU has an MMIO registry with register-width, CPU-identity, and CPU-vs-DMA access checks. WRAMCNT and a simplified ARM7 WRAMSTAT placeholder support the WRAM mapping tests. Unmodeled MMIO and invalid bus accesses have explicit diagnostic paths.

The interpreter now has a tested Thumb subset for common ALU, shift, load/store, branch, and BX operations. Thumb BLX-register is supported on ARM9 and explicitly unimplemented on ARM7. ARM/Thumb PC semantics, BX state changes, and banked-register preservation are tested. The synthetic startup smoke path runs hand-encoded ARM and Thumb programs. CP15 and exception entry remain explicit unimplemented boundaries.

P3 is not a Nintendo DS hardware boot. There is no BIOS HLE, firmware, DS cartridge protocol, GPU, audio, timers, or DMA behavior. Emulator::start() is not connected to the loader, and runFrame() remains a frame-counter placeholder. No retail DS game boots or runs.

**P3 CI evidence:** [GitHub Actions run #108](https://github.com/Junepo9/DSDOU/actions/runs/50361250138) — conclusion: **success** on commit `2695e8738d18e5b07d78ad19898993ad25081652`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output from that run:
~~~text
RNG seed: 1513856371
All tests passed (444 assertions in 52 test cases)
~~~

Latest P3 implementation commit: `a4b7e75f200ca7086181b03856dabc339a970d52`. Latest pre-README follow-up commit on `main`: `2695e8738d18e5b07d78ad19898993ad25081652`. This README update is committed separately as a documentation-only commit.

## Platform targets

- Android 10 / API 29 minimum; target SDK 29
- Primary ABI: arm64-v8a
- Kotlin package: `com.dsdou`
- Native library: `libdsdou.so`
- App-private storage: `files/dsdou/`
- C++17, Android NDK, and CMake

## Build and test

Host tests:
~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
~~~

Android debug APK (Android SDK, NDK 26.3.11579264, and Gradle installed):
~~~sh
gradle --no-daemon :app:assembleDebug
~~~

Combined P3 verification:
~~~sh
bash scripts/verify-p3.sh
~~~

The standalone host suite uses Catch2 v3.7.1 (Boost Software License 1.0) and does not require Android. The Android APK build is CI-verified, but no physical Android device/runtime test is claimed.

## Deferred beyond P3

- BIOS HLE, Nintendo BIOS/firmware, and the physical reset/firmware boot sequence
- Nintendo DS cartridge protocol, card command/control registers, secure area, card DMA, and Android ROM-file integration
- Full CP15, configurable TCM relocation/enable, MPU, and cache behavior
- Full exception entry/vectoring and interrupt controller
- Timers and DMA behavior
- GPU engines, 2D/3D rendering, VRAM bank control, and display timing
- Audio, IPC, Wi-Fi, SPI, keypad, touch, and remaining hardware MMIO
- Complete ARM/Thumb ISA, Thumb PUSH/POP, and ARMv5TE edge cases
- AOT backend, execution cache, save states, and performance optimization
- Physical Android device/emulator runtime validation

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. Use only user-supplied legally obtained dumps where lawful and homebrew that you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. P3's fixtures are synthetic hand-encoded test data; they contain no Nintendo code, logo bytes, firmware, or commercial ROM content. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.

## Repository

https://github.com/Junepo9/DSDOU
