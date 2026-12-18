# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a native C++17 core.

## Current milestone and status

**P4 — CI-verified deterministic scheduling, IRQ, timer, DMA, exception, and clean-room BIOS HLE foundation. Not a playable emulator.**

P4 adds a deterministic guest-time scheduler with a fixed ARM9-then-ARM7 instruction interleave, stable timestamped event ordering, and no host wall-clock timing. The scheduler drives timer advancement through guest-tick listeners. Timing remains approximate because CPU instruction costs do not yet include memory wait states, bus arbitration, or cache effects.

Each CPU has independent IME/IE/IF interrupt state mapped at 0x04000208, 0x04000210, and 0x04000214. IF uses write-one-to-acknowledge semantics. Timer overflow and DMA completion raise CPU-local interrupt flags; IRQ delivery checks IME, IE, IF, and the CPSR.I mask at the exception boundary.

Four timers per CPU are mapped through TMxCNT_L/H. The implemented subset includes reload, prescalers, enable, overflow IRQs, and cascade counting. Four DMA channels per CPU expose SAD/DAD/CNT registers. The implemented DMA subset includes immediate transfers on both CPUs, VBlank-triggered transfers on both CPUs, and ARM9 HBlank-triggered transfers, with 16/32-bit transfers and DMA access-kind propagation through main RAM and shared-WRAM windows.

ARM and Thumb SWI instructions are surfaced by the interpreter as exception traps; clean-room HLE dispatch is kept separate from the interpreter. IRQ and SWI exception entry save banked LR/SPSR state and vector to 0x18/0x08. IRQ return models SUBS PC, LR, #4; SWI return restores SPSR_svc and resumes at LR. The minimal BIOS HLE subset implements WaitByLoop, IntrWait, VBlankIntrWait, Halt, Div, CpuSet, CpuFastSet, and Sqrt. Unsupported SWIs and exception classes return explicit statuses. Divide-by-zero returns a deterministic HLE error rather than hanging.

The synthetic native smoke path exercises ARM and Thumb SWI traps, exception entry/return, scheduler events, timer overflow, IRQ flags/delivery, immediate and VBlank DMA, and supported HLE operations. These fixtures are hand-authored synthetic test programs; they contain no Nintendo BIOS code or commercial ROM data.

P4 is not a Nintendo DS hardware boot and is not a playable emulator. No Nintendo BIOS or firmware is included. No DS cartridge protocol or retail ROM loading exists. `Emulator::start()` is not connected to the loader/execution path and `runFrame()` remains a frame-counter placeholder. GPU rendering, audio, and many hardware subsystems are deferred. A successful APK build does not establish runtime behavior on a physical device.

**P4 CI evidence:** [GitHub Actions run #145](https://github.com/Junepo9/DSDOU/actions/runs/50366509941) — conclusion: **success** on commit `803c56b8ae8fbd04afef24079483074c6b08d0c1`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output from that run:
~~~text
RNG seed: 1576963856
All tests passed (580 assertions in 81 test cases)
~~~

Key P4 implementation commits:
- Scheduler and IRQ foundation: `765d0993635e16304badb4a30390a8e1e2022da0`
- IRQ/timer/DMA MMIO integration: `e600b118cf006cfae3d0512a5b7848fbe41d367d`
- Exception entry: `caf8aca344be9413c6ed8935e490e3787e9bee7b`
- BIOS SWI HLE: `67701bb139014ebd29de4e5e62606848237726a4`
- Native P4 integration smoke: `8685086d7135c8c9f2b04994321c82a879df34c8`
- IRQ delivery mask gate: `5521ca951fc216748bbe9fcf1120b37cb5f189f5`
- CPU-specific DMA timing fields: `c224427d0241dc175447b883743b2fbe26541165`

Latest P4 architecture and verification documentation commit before this README-only update: `803c56b8ae8fbd04afef24079483074c6b08d0c1`. This README update is committed separately.

## Platform targets

- Android 10 / API 29 minimum; target SDK 29
- Primary ABI: arm64-v8a
- Kotlin package: `com.dsdou`
- Native library: `libdsdou.so`
- App-private storage: `files/dsdou/`
- C++17, Android NDK 27.0.12077973, and CMake 3.22.1

## Build and test

Host tests:
~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
~~~

Android arm64 debug APK (Android SDK, NDK 27.0.12077973, and Gradle 8.9 installed):
~~~sh
gradle --no-daemon :app:assembleDebug
~~~

Combined P4 verification:
~~~sh
bash scripts/verify-p4.sh
~~~

The standalone host suite uses Catch2 v3.7.1 (Boost Software License 1.0) and does not require Android. The Android arm64 APK build is CI-verified, but no physical Android device/runtime test is claimed.

## Deferred beyond P4

- Wiring continuous CPU execution, scheduler advancement, and IRQ polling into the normal emulator run loop; `runFrame()` remains a placeholder
- Full DS interrupt handling, software interrupt-check RAM semantics, and exact wait/idle timing
- Full DMA trigger matrix, cartridge/FIFO modes, DMA fill mode, bus arbitration, CPU stalls, and complete region-specific access restrictions
- Accurate timer/DMA timing, memory wait states, and sequential/non-sequential bus timing
- Nintendo DS cartridge protocol, secure area, and real DS ROM loading
- GPU engines, 2D/3D rendering, VBlank/HBlank display timing, and VRAM bank control
- Audio, IPC, Wi-Fi, SPI, keypad, touch, and remaining hardware MMIO
- Full CP15, cache, MPU, configurable TCM behavior, and abort/undefined/FIQ exception entry
- Complete ARM/Thumb ISA, AOT backend, execution cache, save states, and performance optimization
- Physical Android device/emulator runtime validation

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. P4 BIOS behavior is clean-room HLE and does not contain Nintendo BIOS code. Use only user-supplied material that you are authorized to use where lawful; do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.

## Repository

https://github.com/Junepo9/DSDOU
