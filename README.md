# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a portable C++17 core.

## Current milestone and status

**P6 — CI-verified VRAM routing, dual-screen 2D rendering, normal OBJ subset, display interrupts, and keypad/touch input. Not a playable retail-game emulator.**

P6 builds on the P5 homebrew image loader, deterministic frame scheduler, display timing, and Android SurfaceView presentation. The project accepts user-supplied homebrew images only. It does not contain Nintendo BIOS or firmware, and it does not boot commercial retail games.

## P6 implementation

### VRAM bank routing

VRAM banks A–I have independent backing stores and are routed through their VRAMCNT registers. The implemented subset includes LCDC, Engine A BG/OBJ, Engine B BG/OBJ, and ARM7 VRAM windows. Supported MST/OFS combinations are validated; enabled mappings outside the implemented subset are rejected rather than aliased silently. See [docs/architecture.md](docs/architecture.md) for the bank-by-bank routing table and limits.

### 2D graphics

- **Engine A:** Mode 0 BG0–BG3 text layers, 4bpp and 8bpp tiles, palette banks, per-layer scroll, priority/tie-breaking, and BG mosaic.
- **Extended bitmap BGs:** supported bitmap layer positions in Modes 3–5, with 8-bit indexed pixels (palette index zero transparent) or 16-bit direct-color pixels (bit 15 alpha/visibility), using the implemented bitmap size encodings.
- **Engine B:** Mode 0 BG0 text rendering, independent BG/OBJ VRAM, palette and OAM windows, and force blank.
- **Dual-screen output:** separate 256×192 ARGB8888 top and bottom framebuffers, presented as a vertically stacked 256×384 surface.
- **Normal OBJ subset:** non-affine 1D tiled sprites, 4bpp/8bpp, palette-bank selection, transparency, priority, H/V flips, and mosaic. Engine A and Engine B use separate OBJ resources.

Unsupported affine BG/OBJ, 2D OBJ mapping, semi-transparent OBJ, OBJ-window, and bitmap OBJ paths are reported or skipped explicitly; they are not represented as implemented.

### Display timing and interrupts

The deterministic display model generates HBlank and VCOUNT-match events alongside VBlank. Enabled HBlank, VCOUNT-match, and VBlank IRQs route independently to ARM9 and ARM7 through the existing IRQ controller. HBlank also triggers the P4 DMA event. The timing model is deterministic but not cycle-accurate.

### Input

- KEYINPUT at `0x04000130` is active-low; KEYCNT at `0x04000132` supports the implemented OR/AND keypad IRQ conditions.
- ARM7 EXTKEYIN exposes X/Y and pen state.
- ARM7 SPI touchscreen-controller subset returns X/Y ADC samples and raises the modeled SPI IRQ.
- Android keyboard and touch events update native input state through JNI on input changes, not once per rendered frame. Touch is mapped approximately to the lower-screen ADC range.

### Synthetic end-to-end verification

The P6 homebrew fixture is synthetic, hand-encoded test data. It configures both display engines, BG layers and palette/VRAM data, enables VBlank IRQ, and reads KEYINPUT back into main RAM. Catch2 checks deterministic top/bottom framebuffer hashes and input state. `nativeSmokeTestCore()` includes the same P6 path in the native smoke suite.

Expected fixture framebuffer hashes (FNV-1a over ARGB8888 pixels):

- Top screen: `15735726055021216643`
- Bottom screen: `12123984889228346243`

## CI evidence

**P6 verification:** [GitHub Actions run #227](https://github.com/Junepo9/DSDOU/actions/runs/50442773196) — conclusion: **success** on commit `1e58d274a5e722fde24f9d61c89dcb76680b9c1c`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output:

~~~text
RNG seed: 3850345952
All tests passed (1254 assertions in 127 test cases)
~~~

The Android CI result verifies APK compilation for arm64; it is not a physical-device runtime or performance test.

## Architecture and verification

- [P6 architecture notes](docs/architecture.md)
- [P6 verification script](scripts/verify-p6.sh)
- [Repository](https://github.com/Junepo9/DSDOU)

Run the combined local verification script with Android SDK, NDK 27.0.12077973, and Gradle 8.9 installed:

~~~sh
bash scripts/verify-p6.sh
~~~

The script configures/builds/runs the host Catch2 suite, builds the Android debug APK, checks for the arm64 `libdsdou.so`, and verifies JNI/smoke-test symbols are present.

Equivalent individual build commands:

~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
gradle --no-daemon :app:assembleDebug
~~~

## Platform targets

- Android 10 / API 29 minimum; target SDK 29
- Primary ABI: arm64-v8a
- Kotlin package: `com.dsdou`
- Native library: `libdsdou.so`
- App-private storage: `files/dsdou/`
- C++17, Android NDK 27.0.12077973, CMake 3.22.1, Gradle 8.9

## Deferred beyond P6

- Full VRAMCNT MST/OFS allocation combinations, extended palettes, texture/3D mappings, and every VRAM destination.
- Engine B BG1–BG3, Engine B bitmap/affine layers, affine BG transforms, windows, blending, extended palettes, 3D graphics, display capture, and master brightness.
- Full OBJ feature set: 2D mapping, affine transforms, semi-transparency, OBJ windows, bitmap OBJ, and complete priority/blending accuracy.
- Cycle-accurate CPU/display timing, memory wait states, bus arbitration, cache effects, DMA stalls, and exact sub-dot interrupt latency.
- Nintendo DS card protocol, card DMA, retail ROM loading/boot support, audio, wireless, and remaining peripherals.
- Full CP15/cache/MPU/TCM behavior, complete ARM/Thumb instruction sets, AOT backend, save states, and performance optimization.
- Physical Android device/runtime validation and performance testing.

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. BIOS behavior is clean-room HLE and contains no Nintendo BIOS code. Use only homebrew images and other material you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.
