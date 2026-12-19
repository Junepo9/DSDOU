# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a portable C++17 core.

## Current milestone and status

**P8 — CI-verified ARM9/ARM7 interpreter subset, CP15/TCM/cache hooks, architectural exceptions, clean-room BIOS HLE additions, ARM7 overlays, card DMA, and save-profile detection. Research-stage; not a playable retail-game emulator.**

P8 extends the P7 homebrew path while retaining the clean-room constraint: the supported cartridge path uses a user-supplied, unencrypted homebrew image with a valid NDS header. Encrypted retail Key1/Secure Area access remains explicitly rejected. The new CPU, BIOS, overlay, DMA, and save features are bounded subsets; retail boot, full BIOS behavior, and complete game compatibility are not implemented.

## P8 implementation

### CPU, CP15 and exceptions

- ARM9 implements a documented ARMv5TE/ARM946E-S subset; ARM7 implements a documented ARMv4T/ARM7TDMI subset. Coverage includes data-processing shifts, transfers, multiple transfers, multiply/DSP families, PSR operations, SWP, Thumb subsets, BLX and interworking. Unsupported or version-incompatible encodings are explicit.
- ARM9 CP15 supports identification, the masked control register, a narrow ARM946 cache-maintenance command subset, and retained ITCM/DTCM region settings. Cache commands are no-op hooks because cache contents are not modeled; WFI and unsupported selectors are rejected. ARM7 has no CP15.
- Undefined, SWI, Prefetch Abort, Data Abort, IRQ and FIQ entry/return model banked registers, SPSRs, LR offsets, masks and vector selection. Clean-room low/high vector pages use trap stubs rather than bundled BIOS code.

### BIOS HLE and cartridge runtime

- P8 adds clean-room BitUnPack and LZ77-to-WRAM decompression. Existing P4 division, square-root, CpuSet/CpuFastSet and interrupt-wait HLE remain available. Unsupported SWIs are explicit; reset/register-reset behavior remains limited, and RL/RLE, Huffman, LZSS, Diff and LZ77-to-VRAM are deferred.
- NitroROM ARM7 overlay descriptors are parsed and overlays can be explicitly copied to validated main RAM or ARM7 private WRAM with BSS clearing. Automatic runtime overlay scheduling/unloading is not implemented.
- ARM9 cartridge-slot DMA timing 5 and ARM7 timing 2 can transfer CARD_DATA to memory after a supported card command signals ready. Retail command/encryption sequencing and exact DRQ timing remain unsupported.
- Save-device autodetection uses aligned ROM library-marker strings to choose bounded EEPROM/SRAM/Flash profiles and persists the profile by ROM hash. This is a heuristic, not hardware-response probing; the existing SPI command subset remains bounded.

### Integration

The P8 synthetic smoke combines ARM9 ISA/CP15 setup, exception handling, LZ77, ARM7 overlay loading, card DMA, save-profile detection and EEPROM persistence. The P6/P7 rendering, IRQ, input, cartridge, NitroROM, save and sound paths remain in the integration suite. See [docs/architecture.md](docs/architecture.md) for the coverage matrix and explicit limitations.

## P7 implementation (historical baseline)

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

Unsupported affine BG/OBJ, 2D OBJ mapping, semi-transparent OBJ, OBJ-window, bitmap OBJ, Engine B BG1–BG3, windows/blending, 3D graphics, and display capture are not represented as implemented. See [docs/architecture.md](docs/architecture.md) for the P6/P7 history and P8 coverage boundaries.

## CI evidence

**P8 verification:** [GitHub Actions run #430](https://github.com/Junepo9/DSDOU/actions/runs/50473781057) — **success** on commit `e55941fd324ef3ec63ce6c3ff2018c69334a139a`. Both the host core test job and Android arm64 APK build job passed.

Raw Catch2 output:

~~~text
RNG seed: 2715658309
All tests passed (1842 assertions in 167 test cases)
~~~

**P7 verification:** [GitHub Actions run #304](https://github.com/Junepo9/DSDOU/actions/runs/50450427682) — **success** on README commit `fec9f857a6745b0c2161c68f4c1f51b9bdaaa3f7`. Host output: RNG seed `2613497134`; 1,431 assertions in 138 test cases. The Android arm64 APK build passed.

The P6 authoritative baseline was [Actions run 50443041708](https://github.com/Junepo9/DSDOU/actions/runs/50443041708): 1,254 assertions in 127 test cases.

Android CI verifies arm64 APK compilation. It is not a physical-device runtime, audio-latency, or performance test.

## P7 implementation commit anchors

These are the principal implementation/test commits for each slice; related fixes and tests were committed separately through the GitHub file-update path.

- **P7-A — behavioral tests:** [`a6251984c976`](https://github.com/Junepo9/DSDOU/commit/a6251984c976922527c90163a7361a97867bd5de); later test expansion: [`a81a2d9c71a1`](https://github.com/Junepo9/DSDOU/commit/a81a2d9c71a191d38fcaee61923e247392bda411).
- **P7-B — cartridge/NitroROM:** [`b7100f250083`](https://github.com/Junepo9/DSDOU/commit/b7100f250083e5e7fabac88ca4977f26277311b8), [`d5bed84a5146`](https://github.com/Junepo9/DSDOU/commit/d5bed84a51467cbb4bce2cff0c8e5910bab828fe), [`50c8215e4ca7`](https://github.com/Junepo9/DSDOU/commit/50c8215e4ca7a8080c8668ef15b215313bf3fada).
- **P7-C — backup/persistence:** [`1df3a6a8d01b`](https://github.com/Junepo9/DSDOU/commit/1df3a6a8d01ba7c0877bfb87e56f1a8d2c169ba0), [`355f8edddf88`](https://github.com/Junepo9/DSDOU/commit/355f8edddf8871ac6b856d3c28290764c5896118), [`2558fc94cb15`](https://github.com/Junepo9/DSDOU/commit/2558fc94cb155496f1f82e94e754bb4d891a7df3).
- **P7-D — ARM7 SPU:** [`3e135a41832f`](https://github.com/Junepo9/DSDOU/commit/3e135a41832f182a0f656e006a66dff6d751e5ac), [`174efef0552c`](https://github.com/Junepo9/DSDOU/commit/174efef0552c90b0847ecdd5a5371d49b0fef33c), [`dbda61d38763`](https://github.com/Junepo9/DSDOU/commit/dbda61d38763176171d9b74a7f89c09fd0ffaeb5).
- **P7-E — AAudio/JNI:** [`90736e7248de`](https://github.com/Junepo9/DSDOU/commit/90736e7248de95961ce00da9f04ec4f3031a6618), [`099158399c24`](https://github.com/Junepo9/DSDOU/commit/099158399c24e6c4089caab0b30f5b761a7a5042).
- **P7-F — integration/docs:** [`bbb0dcf5d975`](https://github.com/Junepo9/DSDOU/commit/bbb0dcf5d9755625487ee28c7b9bf03fe1d0c23a), [`7b70c8532194`](https://github.com/Junepo9/DSDOU/commit/7b70c853219438fd67e2518b38d263f4a88c13c3), [`cdb60d7b5004`](https://github.com/Junepo9/DSDOU/commit/cdb60d7b5004b1c76ea34c2827dee3674b8215e1).

P7 implementation SHA: `2558fc94cb155496f1f82e94e754bb4d891a7df3`.

## P8 implementation commit anchors

- **ARM/Thumb ISA and exceptions:** [user-bank LDM/STM and SPSR return](https://github.com/Junepo9/DSDOU/commit/2bdc22660d41545c676d1ea659dc082594142f27), [ARMv5TE DSP multiply](https://github.com/Junepo9/DSDOU/commit/e371d72e4c87ce3cd2faf5c7501ba7133380e5b5), [abort/SWI routing](https://github.com/Junepo9/DSDOU/commit/83db77ba29010b1832ed3aada713c2a1126b1e36), [LDR-PC interworking](https://github.com/Junepo9/DSDOU/commit/d5c8d0d31fce2b628d5180c691f23cda593afeff).
- **BIOS and cartridge runtime:** [LZ77 HLE](https://github.com/Junepo9/DSDOU/commit/868e44d147b09a0b91f6cc036eebd9fc385dfa01), [ARM7 overlays](https://github.com/Junepo9/DSDOU/commit/c4fbe6329f1f74d1f9c61f172d9bf88fea191570), [card DMA](https://github.com/Junepo9/DSDOU/commit/1c16a21d81c8b8780c27044fbda142f5b2b1bb9e), [save-profile detection](https://github.com/Junepo9/DSDOU/commit/c41d0e3dca8a07ec2a29d4207d2820684788a319), [integration smoke](https://github.com/Junepo9/DSDOU/commit/8ef962e28e957996fdab47d857698c3127f34fb6).
- **CP15 correctness:** [unsupported selectors trap as Undefined](https://github.com/Junepo9/DSDOU/commit/977a778f03056edd4bd1038f801b0b3f709b2803), [ARM946 cache-maintenance whitelist](https://github.com/Junepo9/DSDOU/commit/91ed3555042b8120542409ff5d0872b02a24f75d).

P8 implementation SHA: `91ed3555042b8120542409ff5d0872b02a24f75d`; architecture documentation SHA: `e55941fd324ef3ec63ce6c3ff2018c69334a139a`.

## Architecture and verification

- [Architecture notes](docs/architecture.md)
- [P8 verification script](scripts/verify-p8.sh)
- [P7 verification script](scripts/verify-p7.sh)
- [P6 verification script](scripts/verify-p6.sh)
- [Repository](https://github.com/Junepo9/DSDOU)

Run the combined local verification script with Android SDK, NDK 27.0.12077973, CMake 3.22.1, and Gradle 8.9 installed:

~~~sh
bash scripts/verify-p8.sh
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

## Deferred beyond P8

- Full ARM946E-S/ARM7TDMI conformance, remaining optional ARMv5TE extensions, privileged/unpredictable corner cases, and precise pipeline timing.
- Dynamic CP15 TCM remapping, MPU permissions, cache data/tag behavior, cache lockdown/replacement and full cache-maintenance semantics.
- Complete BIOS HLE: full reset/register-reset behavior, LZ77-to-VRAM, RL/RLE, Huffman, LZSS, Diff and other unimplemented SWIs.
- Automatic overlay scheduling/unloading, relocation and static initializers.
- KEY1/KEY2, encrypted Secure Area, retail card commands/boot and exact card DRQ timing.
- Hardware-response save probing, complete EEPROM widths/sizes, Flash erase/page programming, SRAM/FRAM and special cartridges.
- 3D GPU, affine BG/OBJ, windows/blending/mosaic completeness, full ADPCM/PSG/noise/capture, AOT, save states, cycle-accurate bus timing/arbitration and wireless.
- Physical Android device runtime/performance validation.

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. BIOS behavior is clean-room HLE and contains no Nintendo BIOS code. Use only homebrew images and other material you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.
