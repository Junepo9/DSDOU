# DSDOU architecture (P4)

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
| 0x08000000–0x09FFFFFF | GBA Slot ROM boundary | Same GBA Slot read-only placeholder backing |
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

## MMIO dispatch framework (P3 baseline)

Each CPU has its own MmioRegistry and MmioRegion. A register descriptor declares offset, supported 8/16/32-bit widths, permitted CPU identity, CPU-vs-DMA access, and read/write callbacks. Width alignment and registry bounds are checked. Access to a known register with an unsupported width, CPU, access kind, or missing handler fails explicitly. Unregistered offsets invoke the diagnostic callback; unmodeled reads return zero and unmodeled writes are ignored. At P3 only WRAMCNT/WRAMSTAT placeholders were modeled. P4 adds per-CPU IRQ, timer, and DMA registers described below; other offsets remain unmodeled. DMA identity is represented by CPU-specific DMA access kinds.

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

## CP15 and exceptions (P3 baseline)

ARM9 hardware has CP15, but CP15 reads/writes still return NotImplemented without modifying the caller's output or CPU state. ARM7 has no CP15 and returns NotPresent. At the end of P3, all exception entry was deferred; P4 implements only SWI and IRQ entry/return as described below. Undefined-instruction, abort, and FIQ entry remain explicit unimplemented boundaries.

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

## Historical P3 deferred items

The following list records the P3 exit state. P4 implements a subset of these areas; consult the P4 sections and the current P4 deferred list below for the actual status.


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


## P4 deterministic scheduling and hardware events

P4 adds a deterministic guest-time scheduler. One scheduler tick is modeled as one nominal ARM9 core cycle (approximately 67.027964 MHz); an ARM7 core cycle and a DS peripheral timer cycle are normalized to two scheduler ticks. Each instruction pair runs ARM9 first and ARM7 second, using the interpreter's reported `StepResult::cycles`. Tick listeners receive elapsed guest ticks before timestamped events at the resulting time are dispatched. Events are ordered by timestamp and then insertion sequence, including events scheduled for the same timestamp. No host wall clock is consulted.

This is deterministic scheduling, not cycle-accurate hardware timing. P3 instruction costs are simplified and do not include DS memory wait states, bus arbitration, cache effects, or per-region sequential/non-sequential timing. Timer clock normalization follows the documented 33.513982 MHz DS peripheral clock; the scheduler's CPU cycle costs remain an approximation until the CPU timing model is improved.

## P4 IRQ controller and MMIO

Each CPU view maps these 32-bit registers:

| Address | Register | Behavior |
|---|---|---|
| 0x04000208 | IME | Bit 0 is the master enable |
| 0x04000210 | IE | Per-source enable mask |
| 0x04000214 | IF | Pending flags; write-one-to-acknowledge |

The IRQ controller stores independent ARM9 and ARM7 register sets. Timer overflow raises IF bits 3–6; DMA channel completion raises bits 8–11. The VBlank source can be raised by the synthetic display-event placeholder (bit 0). `irqAsserted(cpu)` is true only when IME bit 0 and at least one IE/IF bit overlap. `dispatchIfUnmasked` additionally gates delivery on CPSR.I and invokes the supplied CPU exception-entry callback. DS exposes an IRQ line rather than a hardware priority encoder; all enabled pending bits remain visible in `pendingEnabled`, and handler software chooses service order. The emulator's normal run loop does not yet continuously poll this line.

## P4 timers

Each CPU has four timer channels at 0x04000100–0x0400010F. Each channel exposes a 16-bit TMxCNT_L reload/current-counter register and a 16-bit TMxCNT_H control register. Implemented control fields are prescaler selection (1, 64, 256, 1024), cascade/count-up, IRQ enable, and timer enable. Disabled-to-enabled transition loads the reload value. Timer 0–3 overflow callbacks raise the corresponding CPU-local IF bit.

Timers are advanced in guest time by registering a `TimerBank::advanceMasterTicks` listener with `DeterministicScheduler`; they never read host time. Cascade behavior is implemented for overflow chaining. The timing model is still limited by the simplified CPU cycle costs and does not model hardware bus contention.

## P4 DMA

Each CPU has four 12-byte DMA channel register blocks beginning at 0x040000B0. SAD, DAD, and CNT are mapped through the corresponding CPU's MMIO registry. The implemented subset supports immediate transfers on both CPUs, VBlank-triggered transfers on both CPUs, and HBlank-triggered transfers on ARM9. ARM9 start timing is decoded from CNT bits 27–29; ARM7 uses bits 28–29 (bit 27 is not part of its timing field). Transfers support 16/32-bit width, increment/decrement/fixed source modes, destination increment/decrement/fixed/increment-reload encodings, CPU-specific transfer-count widths, and completion IRQ flags. Main RAM and shared-WRAM windows preserve the DMA access kind through the memory bus.

The following are not implemented: ARM7 wireless/GBA-slot trigger modes, DS cartridge-slot DMA, display FIFO and geometry FIFO modes, ARM9 fill registers, DMA bus arbitration/CPU stalls, exact timing, and complete region-specific DMA access restrictions. Invalid source/destination accesses terminate the channel and are counted as failed transfers; they do not raise a completion IRQ.

## P4 exceptions and BIOS HLE boundary

IRQ entry uses vector 0x18 and IRQ mode; SWI entry uses vector 0x08 and Supervisor mode. Entry saves CPSR into the selected banked SPSR, saves a banked LR, forces ARM state, and sets CPSR.I. IRQ return is modeled by `returnFromIrq()`, equivalent to `SUBS PC, LR, #4` with SPSR restoration. SWI return is modeled by `returnFromSwi()`, restoring SPSR_svc and branching to LR (the ARM/Thumb next-instruction address). ARM and Thumb SWI instructions are surfaced by the interpreter as `StepStatus::Exception`; the interpreter does not call BIOS HLE directly. Undefined-instruction and abort entry remain NotImplemented. FIQ entry is also not implemented.

The clean-room BIOS HLE dispatcher implements these Nintendo DS SWI numbers without bundling or copying Nintendo BIOS code:

- 03h WaitByLoop: deterministic estimated guest cycles; not BIOS-instruction timing.
- 04h IntrWait and 05h VBlankIntrWait: IME setup and IF-based wait/poll result. The BIOS-maintained RAM interrupt-check flags are not modeled; this is a documented approximation.
- 06h Halt: reports whether enabled pending IF/IE state permits immediate wake or requires scheduler waiting.
- 09h Div: signed 32-bit quotient/remainder and absolute quotient. Divide-by-zero returns an explicit HLE error instead of reproducing a BIOS hang; INT32_MIN / -1 is handled deterministically.
- 0Bh CpuSet: copy/fill in halfword or word units, with fixed-source fill and alignment validation.
- 0Ch CpuFastSet: copy/fill in word units; NDS word counts need not be rounded to eight words.
- 0Dh Sqrt: unsigned 32-bit integer square root.

Other SWIs return Unimplemented. The current HLE API returns Handled, Waiting, or an explicit error; it does not block a host thread. The synthetic native smoke path demonstrates ARM and Thumb SWI trap -> exception entry -> HLE dispatch, along with scheduler, timer, IRQ, and DMA interaction. This is an integration test, not a retail BIOS boot or playable game.

## P4 verification

Host tests and Android arm64 APK build:

~~~sh
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
gradle --no-daemon :app:assembleDebug
~~~

Combined milestone verification:

~~~sh
bash scripts/verify-p4.sh
~~~

No physical Android device/runtime test is claimed. A successful APK build establishes compilation and packaging only.

## P4 deferred beyond this milestone

- Automatic CPU IRQ polling in the normal emulator execution loop and integration with the placeholder `runFrame()` loop (the IRQ line/CPSR mask gate itself is implemented); no hardware priority encoder exists
- Full BIOS interrupt-check RAM semantics and exact WaitByLoop timing
- Full ARM7/ARM9 DMA trigger matrices, bus arbitration, CPU stalls, fill mode, cartridge/FIFO modes, and complete access restrictions
- Accurate timer/DMA cycle timing, bus wait states, sequential/non-sequential memory timing
- GPU engines, 2D/3D rendering, VBlank/HBlank display timing, VRAM bank control
- Audio, cartridge protocol and real DS ROM loading
- Full CP15, cache, MPU, TCM configuration and exception/abort handling
- Complete ARM/Thumb ISA, AOT, save states, and physical device testing

## P4 hardware references

- [GBATEK — DS Interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm)
- [GBATEK — DS Timers](https://problemkaputt.de/gbatek-ds-timers.htm)
- [GBATEK — DS DMA Transfers](https://problemkaputt.de/gbatek-ds-dma-transfers.htm)
- [GBATEK — ARM CPU Exceptions](https://problemkaputt.de/gbatek-arm-cpu-exceptions.htm)
- [GBATEK — BIOS Function Summary](https://problemkaputt.de/gbatek-bios-function-summary.htm)
- [GBATEK — BIOS Memory Copy](https://problemkaputt.de/gbatek-bios-memory-copy.htm)
- [GBATEK — BIOS Arithmetic Functions](https://problemkaputt.de/gbatek-bios-arithmetic-functions.htm)
- [GBATEK — BIOS Halt Functions](https://problemkaputt.de/gbatek-bios-halt-functions.htm)
- [GBATEK — BIOS Misc Functions](https://problemkaputt.de/gbatek-bios-misc-functions.htm)


## P5 — Emulator execution loop, display timing, 2D BG0 renderer, and Android presentation

### Emulator lifecycle and execution

`Emulator::start(path)` reads the selected user-supplied image into a byte buffer, then calls the P2 NDS header parser and transactional P3 homebrew loader. A candidate `HomebrewMachine` and scheduler are created separately; the running machine is replaced only after the complete load and memory-map initialization succeeds. A failed start therefore leaves an existing running machine and its frame state intact. The loader copies ARM9/ARM7 program sections and applies the deterministic homebrew reset profile; this is not a BIOS boot sequence.

`Emulator::runFrame()` advances guest execution until the display timing source completes one 263-line frame. The persistent P4 scheduler executes one ARM9 instruction, then one ARM7 instruction, in that defined order. Each interpreter `StepResult` contributes its cycle count to scheduler time. Timer banks and display timing receive scheduler ticks through the scheduler's tick listeners. No host clock is consulted for guest time. SWI traps are entered through the CPU exception boundary and dispatched to the isolated clean-room BIOS HLE. IRQ delivery is sampled at instruction boundaries, gated by IME/IE/IF and CPSR.I. IntrWait/VBlankIntrWait/Halt wait state survives between `runFrame()` calls and wakes when its requested pending flag becomes visible.

This is a deterministic coarse-grained execution model, not cycle-accurate DS execution. P3/P4 instruction cycle costs remain simplified; memory wait states, sequential/non-sequential access timing, bus arbitration, cache effects, DMA CPU stalls, and instruction overlap are not modeled. The ARM9 scheduler tick is treated as one ARM9 core cycle; ARM7 core cycles normalize to two scheduler ticks. The DS display dot clock is 5.585664 MHz, so the display model uses 12 ARM9 scheduler ticks per dot (67.027968 MHz / 5.585664 MHz). This normalization is a deterministic project model; it does not claim measured oscillator accuracy.

### Display timing and VBlank

The P5 display timing model uses the GBATEK DS dimensions: 355 dots per scanline, 263 scanlines per frame, 256 visible dots, and 192 visible scanlines. At 12 scheduler ticks per dot, one scanline is 4,260 scheduler ticks and one frame is 1,120,380 scheduler ticks. VBlank begins at scanline 192. The DISPSTAT VBlank status flag is active on scanlines 192 through 261, and not on line 262. At the scanline-192 boundary the display source raises ARM9 or ARM7 IF bit 0 when that CPU’s DISPSTAT VBlank IRQ enable bit 3 is set, and triggers the P4 VBlank DMA event. DISPSTAT/VCOUNT are mapped for both CPUs; Engine B has no separate status mirror. DISPSTAT/VCOUNT expose the current VBlank/HBlank/compare status and current 9-bit scanline; DISPSTAT compare uses bits 8–15 plus bit 7 for scanline bit 8. HBlank and VCount-match IRQ generation are not implemented.

### 2D display registers and memory subset

The ARM9 I/O registry covers Engine A at `0x04000000` and a minimal Engine B register window at `0x04001000`. DISPCNT is exposed for both engines; BG0–BG3 control and H/V scroll registers are mapped for both. Engine A DISPSTAT/VCOUNT are mapped to the shared display timing. Engine B has no separate DISPSTAT/VCOUNT mirror in this subset. DISPCNT display-mode 0 (off), force blank, and graphics display mode 1 are recognized. Engine A Mode 0 BG0 text is rendered; other BG modes and BG1–BG3 render as blank/unsupported rather than approximated with incorrect pixels.

Palette RAM is backed at `0x05000000` (Engine A BG/OBJ and Engine B BG/OBJ 1 KiB total); OAM backing is at `0x07000000` (1 KiB per engine). BG VRAM windows are backed at `0x06000000` (Engine A, 512 KiB) and `0x06200000` (Engine B, 128 KiB); OBJ windows have backing at `0x06400000` and `0x06600000`. The P5 VRAM model is a linear contiguous backing window with mirroring. VRAMCNT A–I values are latched for register readback but do not yet route individual physical banks according to MST/OFS; this is an explicit simplification, not full VRAM banking. Palette, VRAM, and OAM byte writes are rejected; halfword/word accesses are supported.

### Software renderer

The software renderer produces a 256×192 ARGB8888 framebuffer for the top display. Its supported subset is Engine A, graphics display mode 1, BG mode 0, BG0 text, 256×256 through 512×512 text maps, 4bpp and 8bpp tiles, screen/character base offsets, tile H/V flip, 4bpp palette banks, standard BG palette lookup in BGR555, and 9-bit horizontal/vertical scroll. Force blank and display-off produce white output. Unsupported modes/layers are returned as UnsupportedMode and remain blank. Engine B/bottom-screen composition, OBJ sprites, affine backgrounds, windows, blending, mosaic, extended palettes, 3D, and master brightness are deferred.

### Android presentation

The Kotlin `MainActivity` provides a SurfaceView, Storage Access Framework document picker, and start/stop lifecycle. Selected user-provided image bytes are copied into app-private cache before native validation. The native JNI bridge owns the emulator and the framebuffer; each `nativeRunFrame()` call advances one complete deterministic guest frame and presents the finished framebuffer to the attached Android Surface using `ANativeWindow_fromSurface`, `ANativeWindow_setBuffersGeometry`, `ANativeWindow_lock`, and `ANativeWindow_unlockAndPost`. Surface references acquired from Java are released with `ANativeWindow_release`. JNI transfers one completed frame at a time; there are no per-instruction or per-pixel JNI calls. Choreographer schedules presentation callbacks on the UI refresh cadence, while the emulated guest-time model remains independent of host wall-clock timing. The frame computation runs on a single worker thread to avoid running the CPU loop on the UI thread.

### P5 specification references

- GBATEK [DS Video Stuff](https://problemkaputt.de/gbatek-ds-video-stuff.htm) — dimensions, dot clock, VBlank/VCOUNT behavior, Engine A/B regions.
- GBATEK [DS Video BG Modes / Control](https://problemkaputt.de/gbatek-ds-video-bg-modes-control.htm) — DISPCNT, BG modes, BGxCNT base/size fields, text/bitmap selection.
- GBATEK [DS Memory Control — VRAM](https://problemkaputt.de/gbatek-ds-memory-control-vram.htm) — VRAMCNT A–I, MST/OFS bank mapping, palette/OAM windows and access widths.
- GBATEK [DS I/O Maps](https://problemkaputt.de/gbatek-ds-i-o-maps.htm) — Engine A/B display register offsets and IRQ/display status locations.
- Android NDK [ANativeWindow reference](https://developer.android.com/ndk/reference/group/a-native-window) and [native activity reference](https://developer.android.com/ndk/reference/group/native-activity) — native Surface acquisition, buffer geometry, lock/post and release semantics.

### Deferred beyond P5

- Full CPU exception/IRQ integration with the production application lifecycle, IRQ handler execution policy and exact IRQ timing.
- Accurate instruction timing, wait states, bus arbitration, cache behavior, DMA stalls, and per-master timing.
- Full VRAMCNT MST/OFS bank routing and all VRAM bank allocation combinations.
- Engine B/bottom-screen rendering, BG1–BG3 composition, OBJ sprites, affine/extended BGs, windows, blending, mosaic, extended palettes, and 3D engine.
- HBlank and VCount-match IRQs, exact display capture, master brightness, and display DMA timing.
- Full Nintendo DS cartridge protocol, card DMA, retail ROM boot support, audio, and other peripherals.
- Full CP15/cache/MPU/TCM relocation, complete ARM/Thumb ISA, AOT, save states, and physical-device performance/runtime validation.
