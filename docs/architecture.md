# DSDOU architecture (P3)

## Platform boundary

The Android shell remains Kotlin (package com.dsdou) and calls libdsdou.so through JNI. The app targets Android 10 / API 29, arm64-v8a, and C++17. Portable core code has no Android/JNI dependency. P3 memory-map, MMIO dispatch, and Thumb execution foundations are host-testable. The app startup nativeSmokeTest() exercises synthetic ARM and Thumb programs. This is not a complete DS boot. Emulator::start() and runFrame() remain outside the loader/execution path; runFrame() is still a frame-counter placeholder.

## CPU-visible memory maps

These are architectural address windows. Backing stores are zero-initialized placeholders where hardware behavior is not implemented. ARM9 and ARM7 use separate MemoryBus views; physical RAM/WRAM backing is shared only where specified.

### ARM9 (ARM946E-S)

| Address range | Region | P3 backing / behavior |
|---|---|---|
| 0x00000000–0x00007FFF | ITCM | 32 KiB private ARM9 RAM |
| 0x00800000–0x00803FFF | DTCM | 16 KiB private ARM9 RAM; fixed test base for P3 |
| 0x01000000–0x01FFFFFF | ITCM mirror window | Repeats 32 KiB ITCM every 32 KiB |
| 0x02000000–0x02FFFFFF | Main RAM window | 4 MiB physical RAM repeated across 16 MiB |
| 0x03000000–0x03FFFFFF | Shared WRAM window | 0/16/32 KiB allocation controlled by WRAMCNT |
| 0x04000000–0x04000FFF | ARM9 I/O | 4 KiB MMIO registry boundary |
| 0x05000000–0x05001FFF | Palette boundary | 2 KiB zeroed placeholder mirrored in 8 KiB |
| 0x06000000–0x061FFFFF | Engine A BG VRAM | 512 KiB zeroed placeholder mirrored in 2 MiB |
| 0x06200000–0x063FFFFF | Engine B BG VRAM | 128 KiB zeroed placeholder mirrored in 2 MiB |
| 0x06400000–0x065FFFFF | Engine A OBJ VRAM | 256 KiB zeroed placeholder mirrored in 2 MiB |
| 0x06600000–0x067FFFFF | Engine B OBJ VRAM | 128 KiB zeroed placeholder mirrored in 2 MiB |
| 0x06800000–0x06FFFFFF | LCDC VRAM | 656 KiB zeroed placeholder mirrored in 8 MiB |
| 0x07000000–0x07001FFF | OAM boundary | 2 KiB zeroed placeholder mirrored in 8 KiB |
| 0x08000000–0x09FFFFFF | GBA Slot ROM boundary | 16 MiB zeroed read-only backing mirrored in 32 MiB; no protocol |
| 0x0A000000–0x0A00FFFF | GBA Slot RAM boundary | 64 KiB zeroed read/write placeholder |

### ARM7 (ARM7TDMI)

| Address range | Region | P3 backing / behavior |
|---|---|---|
| 0x02000000–0x02FFFFFF | Main RAM window | Same 4 MiB physical backing as ARM9, mirrored |
| 0x03000000–0x037FFFFF | Shared-WRAM window | Allocated banks mirrored; mode 0 mirrors ARM7 private WRAM |
| 0x03800000–0x0380FFFF | ARM7 private WRAM | 64 KiB private to ARM7 |
| 0x04000000–0x04000FFF | ARM7 I/O | Separate 4 KiB MMIO registry |
| 0x06000000–0x06FFFFFF | VRAM-as-WRAM boundary | 256 KiB zeroed placeholder mirrored in 16 MiB |
| 0x08000000–0x09FFFFFF | Cartridge ROM boundary | Same GBA Slot read-only placeholder backing |
| 0x0A000000–0x0A00FFFF | GBA Slot RAM boundary | 64 KiB GBA Slot RAM placeholder |

These cartridge address windows are the GBA Slot ROM/RAM region, not a Nintendo DS card-ROM command/data interface. The actual DS cartridge protocol is deferred. The ARM7 BIOS region at 0x00000000 is deliberately unmapped: P3 includes no BIOS or firmware. Wireless windows and other unlisted hardware remain unmapped and report invalid access. The 4 KiB MMIO boundary is a framework scope, not a claim that all DS I/O is modeled.

### Main RAM and TCM

Both CPU buses map the same 4 MiB Main RAM Region. The ARM9 ITCM mirror window repeats the 32 KiB backing. DTCM is a 16 KiB region at 0x00800000 for this milestone; CP15-configurable TCM relocation/enable behavior is not implemented. Bus accesses are bounds-checked; ARM instruction fetch requires word alignment and Thumb fetch requires halfword alignment, with execute-permission checks. The CPU memory-map buses currently use a permissive data-access alignment policy; ARM9/ARM7 unaligned data rotation or alignment-abort semantics are not modeled in P3. Invalid/unmapped accesses return failure and invoke the diagnostic handler; they do not silently become successful zero reads.

## Shared WRAM and WRAMCNT

The two physical shared-WRAM banks are each 16 KiB. The ARM9 window is 16 MiB (0x03000000–0x03FFFFFF); the ARM7 window is 8 MiB (0x03000000–0x037FFFFF). Each CPU window mirrors its allocated bank(s).

| WRAMCNT bits 0–1 | ARM9 view | ARM7 view |
|---:|---|---|
| 0 | Both banks, 32 KiB at 0x03000000 | Shared window mirrors ARM7 private 64 KiB WRAM |
| 1 | Second bank, 16 KiB mirrored from 0x03000000 | First bank, 16 KiB mirrored throughout ARM7 shared window |
| 2 | First bank, 16 KiB mirrored from 0x03000000 | Second bank, 16 KiB mirrored throughout ARM7 shared window |
| 3 | No shared WRAM | Both banks, 32 KiB mirrored throughout ARM7 shared window |

WRAMCNT is modeled at ARM9 MMIO offset 0x247 (absolute 0x04000247); writes immediately update bank routing. P3 exposes a simplified readback of its low two bits. ARM7 WRAMSTAT is exposed at offset 0x241 (absolute 0x04000241) as a placeholder returning the selected two-bit mode; this is a test aid, not a verified implementation of all electrical/status semantics. Upper bits are ignored. No timing, arbitration, or DMA behavior is modeled.

## MMIO dispatch framework

Each CPU has its own MmioRegistry and MmioRegion. A register descriptor declares offset, supported 8/16/32-bit widths, permitted CPU identity, CPU-vs-DMA access, and read/write callbacks. Width alignment and registry bounds are checked. Access to a known register with an unsupported width, CPU, access kind, or missing handler fails explicitly. Unregistered offsets invoke the diagnostic callback; unmodeled reads return zero and unmodeled writes are ignored. Only WRAMCNT/WRAMSTAT placeholders are modeled. DMA identity is represented by CPU-specific DMA access kinds, but no DMA engine exists in P3.

## Thumb execution foundation

The interpreter dispatches to a 16-bit Thumb decoder when CPSR.T is set. Implemented subset:

- MOV, CMP, ADD and SUB immediate forms.
- ADD/SUB register and 3-bit immediate forms.
- Immediate LSL, LSR and ASR.
- Selected register ALU forms: AND, EOR, register shifts, TST, CMP, ORR, MUL, BIC and MVN.
- High-register ADD/CMP/MOV and BX.
- Register-offset word/byte/halfword/signed-byte/signed-halfword loads and stores.
- Immediate word/byte and halfword loads/stores.
- SP-relative and PC-relative word loads.
- Conditional and unconditional branches.
- Thumb BLX-register is implemented on ARM9 (ARMv5TE) and explicitly returns Unimplemented on ARM7 (ARMv4T). BX is available on both.

For an instruction at address A, Thumb's visible PC operand is A+4; ARM's is A+8. PC-relative Thumb LDR aligns the A+4 base to a word boundary. BX uses target bit 0 to select ARM/Thumb state and aligns PC for the selected state. PUSH/POP, Thumb long-branch sequences, exceptions, and complete ARMv5TE corner cases are not implemented. Unsupported instructions return Unimplemented without advancing or mutating architectural state. Memory faults return InvalidAccess.

The synthetic Thumb smoke program is hand-encoded test data: MOV 7/5, ADD, SUB, CMP, STR/LDR, MOV marker, then branch-to-self. It verifies registers, flags, stored RAM, and PC through runHomebrewBootSmokeTest(), shared by the host suite and JNI nativeSmokeTestCore(). It contains no Nintendo code or copyrighted assets.

## CP15 and exceptions

ARM9 hardware has CP15, but P3 CP15 reads/writes return NotImplemented without modifying the caller's output or CPU state. ARM7 has no CP15 and returns NotPresent. Undefined instruction, SWI, prefetch abort, data abort, IRQ and FIQ entry all return NotImplemented; no bank switching, vectoring, LR update, or CPSR mutation is attempted. These are explicit boundaries, not implemented exception semantics.

## Validation and build

Host tests (Catch2 v3.7.1):
~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
~~~

Android arm64 debug APK:
~~~sh
gradle --no-daemon :app:assembleDebug
~~~

Combined milestone verification:
~~~sh
bash scripts/verify-p3.sh
~~~

CI builds the host suite and Android arm64 APK. No physical Android device test is claimed. Passing the APK build does not establish runtime behavior on a device.

## Deferred beyond P3

- BIOS HLE, Nintendo BIOS/firmware, physical reset/firmware boot sequence
- Nintendo DS cartridge protocol, ROM command/control registers, secure area, card DMA and Android ROM-file integration
- Full CP15, TCM relocation/enable, MPU and cache behavior
- Full exception entry/vectoring and interrupt controller
- Timers and DMA behavior
- GPU engines, 2D/3D rendering, VRAM bank control and display timing
- Audio, IPC, Wi-Fi, SPI, keypad, touch and remaining hardware MMIO
- Complete ARM/Thumb ISA, Thumb PUSH/POP and ARMv5TE edge cases
- AOT backend, execution cache, save states and performance optimization
- Device/emulator runtime validation

## References

- [GBATEK — DS Memory Maps](https://problemkaputt.de/gbatek-ds-memory-maps.htm)
- [GBATEK — DS Memory Control: WRAM](https://problemkaputt.de/gbatek-ds-memory-control-wram.htm)
- [GBATEK — DS Memory Control: Cache and TCM](https://problemkaputt.de/gbatek-ds-memory-control-cache-and-tcm.htm)
- [ARM7TDMI Technical Reference Manual](https://support.arm.com/documentation/ddi0210/c/Programmer-s-Model/Reset)
- [ARM946E-S Technical Reference Manual](https://documentation-service.arm.com/static/5e8e3ee588295d1e18d3aa82)
- [ARM Architecture Reference Manual](https://documentation-service.arm.com/static/5f8dacc8f86e16515cdb865a)
- [Android NDK CMake guide](https://developer.android.com/ndk/guides/cmake)
- [CMake 3.22.1 CTest reference](https://github.com/kitware/cmake/blob/v3.22.1/Help/command/enable_testing.rst)
- [Catch2 v3 CMake integration](https://github.com/catchorg/Catch2/blob/v3.8.1/docs/cmake-integration.md)
