# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project targeting Android 10 (API 29) and newer, with a Kotlin shell and native C++17 core.

## Current milestone and status

**P2 — verified homebrew boot foundation. Not a playable emulator.**

P2 parses and validates the standard 0x200-byte NDS header, loads ARM9/ARM7 sections into synthetic RAM placeholders, establishes deterministic direct-entry CPU state, and runs a ten-instruction hand-encoded ARM9 smoke program. The program stores a known value in guest RAM and branches to a stable loop. ARM7 section loading and its entry state are checked too.

This is not a Nintendo DS hardware boot. No BIOS or firmware is emulated. The loader is not connected to `nativeStart()` or `runFrame()`; `runFrame()` remains a frame-counter placeholder. No retail DS game boots or runs.

**P2 CI evidence:** [GitHub Actions run #33](https://github.com/Junepo9/DSDOU/actions/runs/50354594914) — conclusion: **success** (host tests and Android arm64 APK build).

Raw Catch2 output:
```
RNG seed: 3573981624
All tests passed (205 assertions in 31 test cases)
```

P2 implementation commit: `5defb2c10288a8fd0adaf38f8ced5524892fb299`.

## Targets

- Android 10 / API 29 minimum; target SDK 29
- Primary ABI: arm64-v8a
- Native library: `libdsdou.so`
- Kotlin package: `com.dsdou`
- JNI class: `com.dsdou.EmulatorController`
- App-private storage: `files/dsdou/`
- C++17

## Build and test

Host tests:
```sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
```

Android debug APK (Android SDK, NDK, and Gradle installed):
```sh
gradle --no-daemon :app:assembleDebug
```

Combined P2 verification (Android SDK, NDK 26.3.11579264, and Gradle installed):
```sh
./scripts/verify-p2.sh
```

The standalone host project uses Catch2 v3 (Boost Software License 1.0) and does not require Android. The app calls `nativeSmokeTest()` at startup; it executes the same synthetic homebrew smoke path as the host test, not a full emulation test.

## P2 boundaries

P2 accepts standard DS unit code 0 only. The parser validates the logo checksum sentinel and header CRC-16; the NDS header has no conventional ASCII magic string. The loader uses a 4 MiB main-RAM placeholder at 0x02000000 and a separate 4 MiB synthetic ARM7-WRAM-range placeholder at 0x037F8000. The latter is not the real DS 64 KiB ARM7 WRAM map or alias behavior.

The direct-entry profile uses Supervisor mode, ARM state, CPSR 0xD3, header entry PC, LR zero, and stack pointers at the tops of the placeholders. Other registers and banked state are cleared for deterministic tests. These are emulator policies, not retail BIOS initialization. ARM9 CP15 is present in hardware but unimplemented; ARM7 has no CP15. Exception entry is unimplemented.

## Deferred beyond P2

- Accurate ARM9 ITCM/DTCM and real ARM7/shared WRAM mapping and aliases
- Hardware MMIO registry and register behavior
- Thumb instruction decoding/execution
- Actual cartridge protocol and Android ROM-file integration
- BIOS HLE and exception entry; CP15 emulation
- Timers, DMA, GPU, and audio
- AOT backend, execution cache, and save states

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are included or distributed. Use only user-supplied legally obtained dumps where lawful and homebrew that you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. The synthetic fixture contains hand-encoded instructions and generated checksum bytes, not Nintendo logo bytes or a ROM dump. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.

## Repository

https://github.com/Junepo9/DSDOU

Latest P2 implementation commit: `5defb2c10288a8fd0adaf38f8ced5524892fb299`.
