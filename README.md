# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a portable C++17 core.

## Current milestone and status

**P7 — CI-verified homebrew cartridge, NitroROM, backup-memory, ARM7 PCM sound, and Android AAudio foundation. Not a playable retail-game emulator.**

P7 extends the P6 homebrew loader and dual-screen 2D/interrupt/input core. The supported path is a user-supplied, unencrypted homebrew image with a valid NDS header. Encrypted retail Key1/Secure Area access is explicitly rejected. Card DMA, retail boot, full BIOS behavior, and complete game compatibility are not implemented.

## P7 implementation

### Cartridge and NitroROM

- The loaded image backs the cartridge ROM window and is accessible through the ARM9/ARM7 memory maps.
- The implemented card command subset supports header reads and B7 main-data reads through ROMCTRL, CARD_CMD, and CARD_DATA. Invalid commands and out-of-range reads fail.
- AUXSPI control/data registers route the implemented backup-memory SPI subset.
- NitroROM reads the header's FNT, FAT, and ARM9 overlay descriptors. It resolves case-sensitive root-relative file paths, validates FAT ranges, and loads ARM9 overlays to their declared RAM allocation, including zero-filled BSS.
- KEY1/KEY2, encrypted retail Secure Area handling, card DMA, ARM7 overlays, and retail boot remain unsupported.

### Backup memory and persistence

- SPI command subset: WREN, WRDI, RDSR, WRSR, RD, and WR.
- Write-enable state, status-register protection bits, and the write-protect pin are modeled separately.
- Save images are keyed by a 64-bit FNV-1a hash of the ROM and stored as `<rom-hash>.sav` below `files/dsdou/saves/`.
- Android passes its app-private directory through JNI, so the effective Android path is `${filesDir}/dsdou/saves/<rom-hash>.sav`. Host builds default to the relative `files/dsdou/saves/` directory.
- Save replacement writes a temporary file and renames it into place. Saves flush on stop, shutdown, and successful image replacement.
- The default machine profile uses 8 KiB EEPROM. Cartridge save-device autodetection and complete SRAM/Flash/EEPROM variants are deferred.

### ARM7 sound and Android audio

- ARM7 MMIO exposes the 16 channel register blocks and SOUNDCNT.
- PCM8 and PCM16 support source address, timer-derived sample stepping, loop/one-shot state, channel volume, panning, and master volume.
- The deterministic mixer emits stereo signed 16-bit PCM at 32,768 frames per second.
- ADPCM is explicitly reported as unimplemented; PSG/noise and capture units are deferred.
- Android uses AAudio with a fixed-capacity single-producer/single-consumer ring buffer. The realtime data callback copies available PCM and fills underruns with silence; it does not allocate, lock, access files, or stop/close the stream. The error callback only sets an atomic shutdown request, which JNI services away from the callback thread.

### Synthetic integration

The P7 fixture is hand-built synthetic data: an NDS header, one FNT file, one FAT payload, and one ARM9 overlay. It contains no Nintendo BIOS, firmware, commercial ROM, logo asset, encryption key, or copied proprietary code.

The integration smoke combines cartridge data reads, NitroROM path lookup, overlay loading, AUXSPI save round-trip, scheduler-driven deterministic PCM output, and the existing P6 rendering/IRQ/input smoke. It is exercised by Catch2 and `nativeSmokeTestCore()`, which is exposed through JNI.

## P6 foundation

P6 provides independent VRAM bank backing/routing, dual-screen 2D rendering, the implemented normal OBJ subset, VBlank/HBlank/VCOUNT interrupts, and keypad/touch input. The renderer outputs separate 256×192 top and bottom ARGB8888 framebuffers presented as a vertically stacked 256×384 Android surface.

Unsupported affine BG/OBJ, 2D OBJ mapping, semi-transparent OBJ, OBJ-window, bitmap OBJ, Engine B BG1–BG3, windows/blending, 3D graphics, and display capture are not represented as implemented. See [docs/architecture.md](docs/architecture.md) for the P6 and P7 boundaries.

## CI evidence

**P7 verification:** [GitHub Actions run #303](https://github.com/Junepo9/DSDOU/actions/runs/50450102282) — **success** on commit `2558fc94cb155496f1f82e94e754bb4d891a7df3`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output:

~~~text
RNG seed: 2262479006
All tests passed (1431 assertions in 138 test cases)
~~~

The P6 authoritative baseline was [Actions run 50443041708](https://github.com/Junepo9/DSDOU/actions/runs/50443041708): 1,254 assertions in 127 test cases, RNG seed `533459753`.

Android CI verifies arm64 APK compilation. It is not a physical-device runtime, audio-latency, or performance test.

## P7 implementation commit anchors

These are the principal implementation/test commits for each slice; related fixes and tests were committed separately through the GitHub file-update path.

- **P7-A — behavioral tests:** [`a6251984c976`](https://github.com/Junepo9/DSDOU/commit/a6251984c976922527c90163a7361a97867bd5de); later test expansion: [`a81a2d9c71a1`](https://github.com/Junepo9/DSDOU/commit/a81a2d9c71a191d38fcaee61923e247392bda411).
- **P7-B — cartridge/NitroROM:** [`b7100f250083`](https://github.com/Junepo9/DSDOU/commit/b7100f250083e5e7fabac88ca4977f26277311b8), [`d5bed84a5146`](https://github.com/Junepo9/DSDOU/commit/d5bed84a51467cbb4bce2cff0c8e5910bab828fe), [`50c8215e4ca7`](https://github.com/Junepo9/DSDOU/commit/50c8215e4ca7a8080c8668ef15b215313bf3fada).
- **P7-C — backup/persistence:** [`1df3a6a8d01b`](https://github.com/Junepo9/DSDOU/commit/1df3a6a8d01ba7c0877bfb87e56f1a8d2c169ba0), [`355f8edddf88`](https://github.com/Junepo9/DSDOU/commit/355f8edddf8871ac6b856d3c28290764c5896118), [`2558fc94cb15`](https://github.com/Junepo9/DSDOU/commit/2558fc94cb155496f1f82e94e754bb4d891a7df3).
- **P7-D — ARM7 SPU:** [`3e135a41832f`](https://github.com/Junepo9/DSDOU/commit/3e135a41832f182a0f656e006a66dff6d751e5ac), [`174efef0552c`](https://github.com/Junepo9/DSDOU/commit/174efef0552c90b0847ecdd5a5371d49b0fef33c), [`dbda61d38763`](https://github.com/Junepo9/DSDOU/commit/dbda61d38763176171d9b74a7f89c09fd0ffaeb5).
- **P7-E — AAudio/JNI:** [`90736e7248de`](https://github.com/Junepo9/DSDOU/commit/90736e7248de95961ce00da9f04ec4f3031a6618), [`099158399c24`](https://github.com/Junepo9/DSDOU/commit/099158399c24e6c4089caab0b30f5b761a7a5042).
- **P7-F — integration/docs:** [`bbb0dcf5d975`](https://github.com/Junepo9/DSDOU/commit/bbb0dcf5d9755625487ee28c7b9bf03fe1d0c23a), [`7b70c8532194`](https://github.com/Junepo9/DSDOU/commit/7b70c853219438fd67e2518b38d263f4a88c13c3), [`cdb60d7b5004`](https://github.com/Junepo9/DSDOU/commit/cdb60d7b5004b1c76ea34c2827dee3674b8215e1).

Latest verified implementation SHA: `2558fc94cb155496f1f82e94e754bb4d891a7df3`.

## Architecture and verification

- [Architecture notes](docs/architecture.md)
- [P7 verification script](scripts/verify-p7.sh)
- [P6 verification script](scripts/verify-p6.sh)
- [Repository](https://github.com/Junepo9/DSDOU)

Run the combined local verification script with Android SDK, NDK 27.0.12077973, CMake 3.22.1, and Gradle 8.9 installed:

~~~sh
bash scripts/verify-p7.sh
~~~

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

## Deferred beyond P7

- KEY1/KEY2 encryption, encrypted Secure Area, retail boot, card DMA, and retail ROM compatibility.
- ARM7 overlays and NitroROM archive variants beyond the implemented FNT/FAT path subset.
- Cartridge save-device autodetection, complete EEPROM/Flash/SRAM command variants, address-length/page-wrap behavior, wear behavior, and complete status-register protection semantics.
- ADPCM decoding, PSG/noise, capture units, full sound routing, and physical-device audio latency measurements.
- 3D GPU, affine/BG windows/blending, extended palettes, display capture, and the remaining graphics pipeline.
- Full BIOS HLE, complete ARM/Thumb ISA, full CP15/cache/MPU/TCM, AOT backend, save states, cycle-accurate bus wait states/arbitration, wireless, and remaining peripherals.
- Physical Android device runtime/performance validation.

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. BIOS behavior is clean-room HLE and contains no Nintendo BIOS code. Use only homebrew images and other material you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.
