# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a native C++17 core.

## Current milestone and status

**P5 — CI-verified homebrew execution lifecycle, deterministic frame loop, display timing, Engine A Mode 0 BG0 renderer, and Android SurfaceView presentation. Not a playable emulator.**

P5 connects `Emulator::start(path)` to user-supplied image loading. The selected file is read into a byte buffer, checked by the P2 NDS header parser, and loaded through the P3 transactional homebrew loader. A candidate machine and scheduler replace an existing running machine only after successful validation and loading. Failed starts leave the previous machine intact.

`Emulator::runFrame()` executes the ARM9 and ARM7 through the P4 deterministic scheduler until one display frame completes. The fixed instruction order is ARM9 then ARM7. Timer banks, DMA VBlank triggers, display timing, IRQ delivery, exceptions, and clean-room SWI HLE are connected at instruction/event boundaries. Guest-time advancement uses no host wall clock. `runFrame()` returns the completed frame counter; Android schedules these frame calls on a worker thread.

### Display timing model

The timing model follows the DS values documented by GBATEK:

- 355 dots per scanline; 256 visible dots.
- 263 scanlines per frame; 192 visible scanlines.
- VBlank begins at scanline 192 and is active through scanline 261.
- Dot clock: 5.585664 MHz.
- Project scheduler mapping: 12 ARM9 scheduler ticks per display dot; 4,260 ticks per scanline and 1,120,380 ticks per frame.
- ARM9 scheduler ticks represent one ARM9 core cycle in this deterministic model; ARM7 core cycles normalize to two scheduler ticks.

The scanline-192 event updates DISPSTAT/VCOUNT, raises CPU-local VBlank IF bit 0 when that CPU's DISPSTAT VBlank IRQ enable is set, and triggers P4 VBlank DMA. DISPSTAT/VCOUNT are mapped for ARM9 and ARM7. HBlank status and 9-bit VCOUNT compare are readable; HBlank and VCOUNT-match IRQ generation are not implemented.

This is a deterministic coarse-grained model, not cycle-accurate hardware timing. CPU instruction cycle costs remain simplified. Memory wait states, sequential/non-sequential bus timing, bus arbitration, cache effects, DMA stalls, and instruction overlap are not modeled.

### 2D graphics subset

The P5 software renderer produces a 256×192 ARGB8888 top-screen framebuffer. It supports Engine A graphics display mode 1, BG mode 0, BG0 tiled text, 4bpp and 8bpp tiles, 256×256 through 512×512 text maps, character/screen base offsets, tile H/V flip, 4bpp palette banks, BGR555 palette lookup, and 9-bit horizontal/vertical scroll. Force blank and display-off produce white output. Unsupported modes/layers remain blank rather than returning fabricated pixels.

ARM9 display MMIO maps Engine A at `0x04000000` and a minimal Engine B control window at `0x04001000`. BG0–BG3 control and scroll registers are exposed for both engines. Engine A DISPSTAT/VCOUNT are shared with the display timing source; ARM7 DISPSTAT/VCOUNT are also mapped. Engine B has no separate DISPSTAT/VCOUNT mirror in this subset.

Palette RAM and OAM have backing at `0x05000000` and `0x07000000`. Engine A and Engine B BG/OBJ VRAM windows have backing at `0x06000000`, `0x06200000`, `0x06400000`, and `0x06600000`. The P5 VRAM model is linear and mirrored: VRAMCNT A–I values are latched for readback but do not yet route physical banks using their full MST/OFS rules. Palette, VRAM, and OAM byte writes are rejected; halfword/word accesses are supported. Engine B/bottom-screen composition is still blank.

### Android presentation

The Kotlin `MainActivity` provides a SurfaceView, Storage Access Framework file picker, and start/stop controls. Selected user-supplied images are copied into app-private cache before native validation. The JNI bridge owns the emulator and framebuffer and presents one completed frame per coarse-grained JNI call through Android NDK `ANativeWindow` APIs. Surface references are released on lifecycle changes. There are no per-instruction or per-pixel JNI calls. Choreographer schedules presentation; guest timing remains independent of host wall-clock time.

A successful Android arm64 APK build is not a physical-device runtime test. No physical Android device or performance testing is claimed.

P5's synthetic end-to-end homebrew fixture is hand-built test data. Its ARM program configures BG0, copies palette/tile data through clean-room CpuSet SWI HLE, enables VBlank IRQ, calls VBlankIntrWait, and produces a deterministic red framebuffer. The native smoke path checks frame progression, CPU advancement, IRQ mode/flag, and framebuffer output. No Nintendo BIOS code or commercial ROM data is included.

## CI evidence

**P5 verification:** [GitHub Actions run #181](https://github.com/Junepo9/DSDOU/actions/runs/50372924237) — conclusion: **success** on code commit `82b809580d2e2ac0ad70e37eccb5df4eb4240267`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output:
~~~text
RNG seed: 164146625
All tests passed (757 assertions in 97 test cases)
~~~

## Key implementation commits

- P5 loader, machine lifecycle, and scheduler-driven `runFrame()`: `a84f259e8dfa75091b8d7a7f8a747659ef2da7db`
- Display timing and initial Mode 0 software renderer: `4c9a9f1af4625e1f7f6c770fb8e7e65247f481e4`
- Android SurfaceView / ANativeWindow presentation: `7ca9f09435cc6aa4016902663116d3389b5a5d8c`
- ARM7 DISPSTAT/VCOUNT and VBlank IRQ routing: `dff2dc402c248fd72f94a1376b9d3441eb2c7762`
- Absolute BG VRAM address correction: `0136ffaf92f867815463a22aac4f36f59b96bcf1`
- Synthetic ARM VBlank/render homebrew fixture: `d511ac035464fe3a8634bf768e7c643c888db27b`
- P5 architecture and verification script: `5c10bbf55acd840202f7a99a68c846746d6fb37c`
- Latest P5 test coverage commit: `82b809580d2e2ac0ad70e37eccb5df4eb4240267`

The README update is committed separately from the P5 implementation.

## Platform targets

- Android 10 / API 29 minimum; target SDK 29
- Primary ABI: arm64-v8a
- Kotlin package: `com.dsdou`
- Native library: `libdsdou.so`
- App-private storage: `files/dsdou/`
- C++17, Android NDK 27.0.12077973, and CMake 3.22.1
- Gradle 8.9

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

Combined P5 verification:
~~~sh
bash scripts/verify-p5.sh
~~~

The standalone host suite uses Catch2 v3.7.1 (Boost Software License 1.0) and does not require Android. The Android APK build is CI-verified; physical-device runtime behavior is not yet validated.

## Deferred beyond P5

- Full VRAMCNT MST/OFS bank routing and all physical bank allocation combinations.
- Engine B/bottom-screen composition; BG1–BG3 layering and priority; OBJ sprites; affine/extended backgrounds; windows; blending; mosaic; extended palettes; 3D engine.
- HBlank and VCOUNT-match IRQ generation, display capture, master brightness, exact IRQ timing, and precise display/DMA timing.
- Accurate CPU instruction timing, memory wait states, bus arbitration, cache behavior, DMA stalls, and per-master bus timing.
- Full Nintendo DS cartridge protocol, card DMA, retail ROM loading/boot support, audio, and remaining peripherals.
- Full CP15/cache/MPU/TCM relocation, complete ARM/Thumb instruction set, AOT backend, save states, and performance optimization.
- Physical Android device/runtime and performance testing.

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. P5 BIOS behavior remains clean-room HLE and does not contain Nintendo BIOS code. Use only homebrew images and other material you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.

## Repository

https://github.com/Junepo9/DSDOU
