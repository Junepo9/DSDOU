# DSDOU architecture (P2)

## Platform boundary

The Android shell remains Kotlin (com.dsdou) and calls libdsdou.so through JNI. The app targets Android 10 / API 29, arm64-v8a, and C++17. Portable core code has no Android/JNI dependency. The P2 loader and smoke test are not wired into Emulator::start() or Emulator::runFrame(); runFrame() remains a frame-counter placeholder. The app invokes nativeSmokeTest() at startup.

## P2 file layout

- core/rom/nds_header.h/.cpp: NDS header parsing, field extraction, CRC and bounds validation.
- core/loader/homebrew_loader.h/.cpp: transactional ARM9/ARM7 section loading and placeholder RAM.
- core/cpu/arm9/ and core/cpu/arm7/: separate state, banking, reset profiles, CP15/exception stubs.
- core/cpu/interpreter/: limited ARM decoder and family handlers; Thumb is unimplemented.
- core/memory/: mappings, physical Region identity, RAM, callback MMIO and access kinds.
- core/smoke_test.*: platform-neutral smoke path called by JNI.
- tests/fixtures/synthetic_homebrew.*: synthetic header and hand-encoded ARM words; no copyrighted data.
- tests/host/: standalone Catch2 v3 host project.
- scripts/verify-p2.sh: host tests, arm64 APK, DSO and JNI checks.

## NDS header fields

The parser consumes at least 0x200 bytes. Header field 0x084 is the ROM header-size value 0x4000, not the parser's byte count.

| Offset | Size | Field |
|---:|---:|---|
| 0x000 | 12 | Title |
| 0x00C | 4 | Game code |
| 0x010 | 2 | Maker code |
| 0x012 | 1 | Unit code (P2 accepts 0 only) |
| 0x020 | 16 | ARM9 ROM offset, entry, load address, size |
| 0x030 | 16 | ARM7 ROM offset, entry, load address, size |
| 0x040 / 0x048 | 8 each | FNT / FAT offset and size |
| 0x050 / 0x058 | 8 each | ARM9 / ARM7 overlay table offset and size |
| 0x068 | 4 | Banner offset |
| 0x080 | 4 | Total ROM size |
| 0x084 | 4 | ROM header-size field (0x4000) |
| 0x15C | 2 | Fixed logo CRC (0xCF56) |
| 0x15E | 2 | Header CRC-16 over 0x000..0x15D |
| 0x160 / 0x164 / 0x168 | 4 each | Debug ROM offset, debug size, debug RAM address |

There is no conventional ASCII magic signature. Validation checks logo CRC-16 over 156 bytes against 0xCF56, then header CRC-16. CRC uses initial 0xFFFF and reflected polynomial 0xA001. DSi unit codes, invalid alignment/ranges, out-of-image sections, unsupported load windows and entries outside their binary are rejected with explicit errors. Bounds checks avoid 32-bit addition overflow.

The fixture generates arbitrary bytes matching the fixed logo checksum; they are not Nintendo logo bytes and do not prove retail firmware acceptance.

## Loader and memory boundary

HomebrewMachine maps shared Region objects into both CPU buses:

- 0x02000000..0x023FFFFF: 4 MiB flat main-RAM placeholder shared by ARM9 and ARM7.
- 0x037F8000..0x03BF7FFF: separate 4 MiB synthetic ARM7-WRAM-range placeholder.

The second range is not the real 64 KiB DS ARM7 WRAM or its aliases. P2 does not model ITCM/DTCM, VRAM, cartridge windows, or hardware MMIO. The loader validates before replacing the destination machine, rejects overlapping ARM9/ARM7 load ranges, copies both sections through MemoryBus with CPU-specific access kinds, and sets both entry PCs. Failed loads leave the existing machine unchanged.

## CPU reset and unsupported paths

The P2 direct-entry profile sets Supervisor mode, ARM state, CPSR 0xD3 (I/F set, T clear), header entry PC, LR zero, and a deterministic stack pointer at each placeholder's top. General and banked registers/SPSRs are cleared for repeatable tests. Stack values and cleared registers are emulator policy, not hardware-guaranteed reset values or retail BIOS setup.

ARM946E-S hardware has CP15, but P2 reads/writes return NotImplemented. ARM7TDMI has no CP15 and returns NotPresent. Undefined, SWI, prefetch/data abort, IRQ and FIQ exception entry return NotImplemented without state mutation. P2 direct-entry PC is distinct from the physical reset vector; no DS firmware boot sequence is emulated.

## Synthetic homebrew smoke test

Ten ARM9 instructions initialize registers, compute an address, store/reload a word, compare, set a marker, then branch to a self-loop. Expected state: r0=7, r1=5, r2=12, r3=0x02000100, r4=12, r5=0x42, word at 0x02000100 equals 12, and final PC is entry+0x24. The ARM7 section is copied and its entry PC installed.

Catch2 and nativeSmokeTestCore() call the same runHomebrewBootSmokeTest() routine; JNI nativeSmokeTest() forwards its result. This validates the portable loader/interpreter path, not a full DS boot or game compatibility.

## Host validation

~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
~~~

Catch2 v3 uses the Boost Software License 1.0. Android CI builds the arm64 APK with the NDK CMake toolchain and needs no device.

## Deferred beyond P2

Actual cartridge/file protocol and Android ROM-file integration, BIOS/firmware and BIOS HLE, CP15, exception entry, accurate ITCM/DTCM/ARM7 WRAM/VRAM/MMIO, timers, DMA, GPU, audio, AOT, execution caching and save states.

## References consulted

- [GBATEK — DS Cartridge Header](https://problemkaputt.de/gbatek-ds-cartridge-header.htm)
- [libnds — NDS header structure](https://libnds.devkitpro.org/structsNDSHeader.html)
- [NDS header CRC reference](https://fileformats.org/code/firmware/nds/header/)
- [ARM7TDMI Technical Reference Manual](https://support.arm.com/documentation/ddi0210/c/Programmer-s-Model/Reset)
- [ARM946E-S Technical Reference Manual](https://documentation-service.arm.com/static/5e8e3ee588295d1e18d3aa82)
- [ARM Architecture Reference Manual](https://documentation-service.arm.com/static/5f8dacc8f86e16515cdb865a)
- [Android NDK CMake guide](https://developer.android.com/ndk/guides/cmake)
- [CMake 3.22.1 CTest reference](https://github.com/kitware/cmake/blob/v3.22.1/Help/command/enable_testing.rst)
- [Catch2 CMake integration (v3.8.1, nearest indexed to pinned v3.7.1)](https://github.com/catchorg/Catch2/blob/v3.8.1/docs/cmake-integration.md)
