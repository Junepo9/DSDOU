# DSDOU architecture (P28)

## Current milestone: P28 Android performance and DSi compatibility

### Normal-run instrumentation and frame pacing

CPU instruction, pre-vector, SP-change, ARM9 polling, and related string/ring diagnostics are disabled by default in the Android build. The existing diagnostic histories remain available: the user explicitly opens Diagnostics, the JNI snapshot enables capture, and subsequent frames populate the rings for copy/share/export. The host Catch2 target defines `DSDOU_ENABLE_DIAGNOSTICS_DEFAULT=1` so historical tests that inspect diagnostic output preserve their original behavior. The fixed-pattern Slot-2 no-cartridge optimization is not diagnostic-dependent; its candidate gate is narrowed to the two known ARM9 Thumb LDRH sites (`0x02010F66` and `0x0200FC62`) and actual Slot-2 window addresses.

Android executes successive DS frames on a dedicated frame worker. The command worker remains responsible for import/start/pause/resume/stop and lifecycle operations; Choreographer is no longer in the emulation submission loop. FPS is a presentation-independent monotonic elapsed-time estimate, initialized on the first sample and clamped non-negative. The periodic frame-60 diagnostic snapshot and file write have been removed; a diagnostic file is generated on explicit user action.

### IPCSYNC, interrupt registers, and DSi RAM

Each CPU has an IPCSYNC byte-lane and word/halfword access path at `0x04000180`; the upper IPCSYNC byte is separately addressable at `0x04000181`. The existing ARM7 and ARM9 IE/IME/IF registers at `0x04000208`, `0x04000210`, and `0x04000214` retain 8-, 16-, and 32-bit accesses. The upper 16 bits of a 32-bit IPCSYNC transaction are ignored, as the register itself is 16 bits.

The main RAM region allocates 4 MiB for ordinary DS images and expands the same shared backing object to 16 MiB for DSi-compatible homebrew. Selection is based on DSi/TWL unit-code headers, high ARM9/ARM7 main-RAM load ranges, known ARM9 CRT stack-literal slots, or a runtime ARM9 SP transition into `0x02400000–0x02FFFFFF` during the first 4 KiB of startup. DSi-compatible images use direct 16 MiB addressing over `0x02000000–0x02FFFFFF`; ordinary DS images continue to mirror the first 4 MiB throughout the legacy 16 MiB address window. The detection is a compatibility heuristic for homebrew images, not a general TWL boot implementation. DSi-only services, extra processors, NAND, DSi Modcrypt decryption, and the full TWL memory controller remain outside the supported subset.

### ARM9 CP15 c9 TCM aliases and abort diagnostics

MCR writes to CP15 c9,c1,0 (DTCM region) and c9,c1,1 (ITCM region) update the memory map's aliases. The DTCM region base and decoded size are applied to the ARM9 main-memory view; the DTCM backing store remains the implemented 16 KiB and larger programmed windows alias that backing. ITCM low and high windows use the programmed region size and the existing 32 KiB backing. The default reset-profile DTCM mapping at `0x027C0000` and the existing low ITCM/vector aliases remain available.

This is a basic TCM address-translation subset, not a cycle-accurate ARM946 TCM implementation. CP15 c6 MPU region registers are retained as register state; permission checks, cache timing, and MPU fault generation are not modeled. Data-abort diagnostics now report original fault address/width and the faulting ARM9 r0 value alongside PC/opcode/CPSR/SP. Abort and Undefined banked SPs are initialized in the direct-entry homebrew reset profile.

### Software renderer

The software renderer does not build a 3D geometry framebuffer for display configurations that do not select the 3D output path, and 2D output loops use a direct pixel pointer after framebuffer allocation. Framebuffer composition, deterministic scheduling/audio, and the existing software 3D renderer remain in place. No dirty-region skipping is claimed because the current renderer does not have a reliable guest-display dirty tracker.

### P28 validation and device retest

P27 device validation showed Anguna's own logos/backgrounds and established a starting rate around 4 FPS. P28 CI #752 verified the full host suite: 5,109 assertions across 296 Catch2 test cases and 296/296 CTest targets; the Android arm64 debug APK build also passed. The `dsdou-debug-apk` artifact is ID `17862317651`, with artifact ZIP SHA-256 `cc3438bae4f6d53213eb41551eda1fab93c41aea26b960d13a7325f298793909`. Host tests cover IPCSYNC access widths, ARM7 IE/IME/IF widths, DSi 16 MiB main RAM versus DS 4 MiB mirror semantics, CP15 c9 DTCM relocation, diagnostic-disable behavior, and a synthetic ARM9 CRT stack move that writes and reads a marker at `0x02FFF000`.

Physical Android 10 retesting is still required: measure Anguna's sustained average/p50/p95 FPS, transitions, audio, and input; P28 CI does not prove the 30 FPS target. For `derelict.nds`, capture the actual unit code, ARM9/ARM7 load ranges, and stack transitions, then check ARM7 `IPCSYNC` and `IE/IME/IF` progress and ARM9 abort origin address/width/r0. The current result does not classify Derelict as DSi-only or prove it now boots. A changed framebuffer hash is not alone proof of correct 3D; the existing synthetic geometry integration tests remain, but a physical DS-mode 3D homebrew test (for example a simple 3D cube or NeHe/Ascaris) remains outstanding. This project remains a clean-room research emulator, not a retail compatibility or device-playability claim.

## Prior architecture milestones

## Current milestone: P24 SuperCard no-cartridge polling and ARM7 SoundBias continuation

P24 recognizes one specific, verified Thumb countdown loop used by no-cartridge SuperCard probes. The optimization requires the taken backward BEQ, the exact six halfwords `SUBS r2,#1; CMP r2,#0; BEQ exit; LDRH r3,[r1]; TST r3,r0; BEQ loop`, r0=1, an allowed register address, and the actual observed read value `0xFE08`. It sets r2 to one after the first failed iteration so the guest executes its final decrement/compare and reaches the original timeout exit with r2=0. No Slot-2 register value is changed and no flashcart-ready bit is fabricated. It supports `0x09800000` (SuperCard SD command input) and `0x09060000` (SuperCard CF LBA1); the CF status register is `0x099C0000`, not `0x09060000`. The fast path intentionally skips the no-device software timeout's guest time; all other scheduler/peripheral timing remains unchanged. A bounded diagnostic ring records each optimized probe.

P24 also corrects ARM7 SoundBias SWI 0x08 accounting. libnds documents its delay argument in the same units as SWI 0x03, and the HLE charges two ARM7 cycles per unit. Diagnostics record the SWI arguments, bias transition, guest-cycle charge, post-SWI PC, and first resumed instruction. This remains a deterministic HLE approximation: the analog bias ramp waveform is not modeled.

Synthetic tests cover both no-cartridge register probes and prove that ARM7 resumes at Thumb `BX LR` after a long SoundBias delay. CI #726 passed the full host Catch2 suite (4,987 assertions / 285 test cases) and Android arm64 APK build. Artifact `dsdou-debug-apk` ID `17776180290`, SHA-256 `8e33a93df3c9b401dd0a97ce9a6783ae9204d2223887bf85acf71b3716b858cf`. P0–P23 remain closed. Physical Android 10 Anguna rendering still requires device verification.

Research: [GBATEK Slot-2 open bus](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), [libgba SuperCard SD driver](https://github.com/devkitPro/libgba/blob/master/src/disc_io/io_scsd.c), [SuperCard CF/SD register map](https://w.atwiki.jp/hikipuro/pages/63.html), [libnds SoundBias](https://github.com/devkitPro/libnds/blob/master/include/nds/bios.h).

## P23 BIOS IRQ trampoline and Anguna Slot-2 poll diagnostics

P0–P22 remain complete and closed. P23 completes the BIOS-side half of the libnds IRQ return contract: after a registered handler returns to the BIOS continuation with `MOV PC,LR`, DSDOU performs the final IRQ exception return from SPSR_irq. The implementation is scoped to the BIOS IRQ dispatch boundary; ARM instruction semantics are not broadened. It preserves direct guest exception returns and temporary System-mode callback execution.

P23 also records the ARM9 code window `0x02010F30–0x02010F9C` with PC/opcode/CPSR, r0-r3/r12, SP, and LR, and reports EXMEMCNT. `ARM7_LAST_IRQ_RETURN` records the BIOS trampoline's pre/post PC and CPSR, LR_irq/SPSR_irq, restored processor mode, and Thumb bit. The Slot-2 no-cartridge read model remains unchanged because the observed `0xFE08` is consistent with GBATEK's default 10-cycle open-bus pattern. The synthetic polling test proves the countdown loop exits; device caller diagnostics are still needed to determine why the Anguna poll is invoked again.

Synthetic Catch2 coverage exercises the libnds-style ARM7 dispatcher epilogue (including System-mode callback state), verifies the Thumb caller continuation after VBlankIntrWait, and checks the ARM9 Slot-2 poll timeout path. CI #722 passed both host Catch2 and Android arm64 APK jobs: 4,963 assertions in 283 test cases. Artifact `dsdou-debug-apk` ID `17757177584`, SHA-256 `8a9074b0f0a0bf2e3af5654be114965afc0172326d86409ec6d1ebdf3376c812`. Physical Android 10 retesting remains required before claiming visible frames or playability.

P23 research references: [ARM7TDMI exception return](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/leaving-an-exception), [GBATEK ARM CPU exceptions](https://problemkaputt.de/gbatek-arm-cpu-exceptions.htm), [GBATEK DS GBA Slot open bus](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), and [BlocksDS/libnds interruptDispatcher.s](https://github.com/blocksds/libnds/blob/master/source/common/interruptDispatcher.s).

## P23 IRQ return state transition

At IRQ entry, DSDOU records the interrupted LR, CPSR, and PC. The registered handler is entered in IRQ mode as before. If it returns with `MOV PC,LR` while still in IRQ mode, the emulator recognizes the saved continuation and executes the BIOS trampoline's final `SUBS PC,LR,#4` effect through the existing `returnFromIrq()` state operation. This restores SPSR_irq into CPSR (including System mode and the Thumb bit) and resumes at the interrupted instruction boundary. It does not reinterpret all MOV-to-PC operations. A handler that performs `SUBS PC,LR,#4` or an SPSR-restoring load itself returns normally; the pending HLE continuation is cleared once the saved CPSR/PC are restored.

The poll trace is bounded to the observed ARM9 function window. It records the live register state before each instruction, including LR and SP, so the next device capture can identify the caller and timeout return path. EXMEMCNT is captured separately. The trace does not change Slot-2 values or add extra reads to the actual poll instruction.

P22 wait-SWI behavior and earlier scheduler, audio, graphics, memory, loader, and determinism contracts remain unchanged.

## P22 wait-SWI and IRQ state transition

A guest SWI instruction first enters SVC mode and banks the caller CPSR in SPSR_svc. The previous HLE wait implementation remained at the SVC vector while polling; a VBlank IRQ was consequently taken from SVC mode, giving libnds an SVC-mode SPSR_irq and an LR_irq derived from the vector address. The P22 path treats wait SWIs as HLE operations: it enables IRQ delivery in the saved caller CPSR, performs the normal SWI exception return immediately, then marks the CPU as waiting. The IRQ is then entered from the restored caller mode. On wake, the wait loop clears its wait state without a second SVC return. If the guest itself called SWI while already in SVC mode, the saved caller mode is still restored as SVC.

Sleep SWI 0x07 remains an immediate HLE operation and follows the existing single SWI return path. Non-HLE SWIs still enter and return through the normal SVC exception mechanism. IRQ entry/return implementation is not modified.

The ARM9 poll diagnostic captures the register file at 0x02010F60 and captures the value produced by the guest LDRH at 0x02010F66. It does not perform a second MMIO read, which avoids changing behavior for side-effectful registers. The next device trace can identify the register from r1 and its returned halfword; only then should a hardware behavior change be selected.



## Historical P10–P12 architecture


P9's dual-engine 2D composition and ARM9 3D geometry/rendering foundation is complete within its documented subset and was verified by [CI run #534](https://github.com/Junepo9/DSDOU/actions/runs/50495823133): 3,737 assertions in 202 test cases, plus the Android arm64 APK build. P10 builds on that baseline with SAF ROM import, asynchronous Android runtime controls, lifecycle-safe SurfaceView/AAudio wiring, and app-private backup persistence. The P10 runtime is implemented in slices and CI-verified. Latest checkpoint: [CI run #552](https://github.com/Junepo9/DSDOU/actions/runs/50503895545), commit `69430851ffe365cb28098013a6e6ad93cd9bcb46`, 3,780 assertions in 209 test cases (RNG seed 2465715912), Android arm64 APK passed. Physical Android 10 device validation remains pending user observation.

## Historical P6 implementation: VRAM, dual-screen 2D, OBJ, timing, and input

This section records the P6 baseline for historical context. P9 supersedes its feature-coverage statements where the later P7–P9 sections document expanded behavior. It remains a deterministic research-stage subset, not a cycle-accurate or playable retail-game emulator.

### VRAMCNT routing

VRAM banks A-I have independent backing stores. The VRAMCNT registers are A-G at `0x04000240-0x04000246`, followed by WRAMCNT at `0x04000247`, then VRAMCNT_H at `0x04000248` and VRAMCNT_I at `0x04000249`. Bank sizes are A-D 128 KiB, E 64 KiB, F/G 16 KiB, H 32 KiB, and I 16 KiB.

Supported enabled mappings:

| VRAMCNT mode | Supported destination |
|---|---|
| MST 0 | LCDC window; banks are concatenated in A-to-I order |
| MST 1, A-D | Engine A BG window, OFS selects 128 KiB slots |
| MST 1, E | Engine A BG window at offset 0 |
| MST 1, F/G | Engine A BG window; OFS selects 16 KiB / 64 KiB offset combinations |
| MST 1, H | Engine B BG window at offset 0 |
| MST 1, I | Engine B BG window at offset 32 KiB |
| MST 2, A/B | Engine A OBJ window; OFS selects 128 KiB slots |
| MST 2, C/D | ARM7 VRAM window; OFS selects 128 KiB slots |
| MST 2, E | Engine A OBJ window at offset 0 |
| MST 2, F/G | Engine A OBJ window; OFS selects 16 KiB / 64 KiB offset combinations |
| MST 2, I | Engine B OBJ window |
| MST 4, C | Engine B BG window |
| MST 4, D | Engine B OBJ window |

An enabled MST/OFS combination outside this routing subset is rejected and logged instead of being silently treated as mapped memory. Disabled banks may retain an MST value without activating a mapping. Extended-palette, texture, and other unsupported destinations are not mapped. ARM9 VRAM byte writes are rejected; halfword and word writes are supported.

### 2D composition and framebuffer handoff

The renderer produces two independent 256×192 ARGB8888 buffers: `Framebuffer::pixels` is the top screen and `Framebuffer::bottomPixels` is the bottom screen. Android presents them as one vertically stacked 256×384 image through the existing native-window path. The frame loop remains scheduler-driven; Android presentation timing does not advance guest time.

Engine A supports Mode 0 BG0-BG3 text/tile layers, 4bpp and 8bpp tiles, per-layer scroll, palette banks, BG priority, and BG mosaic. BG0 wins equal-priority BG ties, followed by BG1, BG2, then BG3. Engine A supports the extended bitmap BG positions selected by Modes 3–5, for the implemented bitmap-size encodings. BGxCNT selects either 8-bit indexed pixels (palette index zero is transparent) or 16-bit direct-color pixels (bit 15 is the visible/alpha flag). Indexed and direct-color paths are both bounds-checked; unsupported affine BG paths are reported as `UnsupportedMode`.

Engine B currently supports Mode 0 BG0 text rendering, its own BG VRAM/palette/OAM windows, and force blank. Other Engine B BG layers and bitmap/affine paths are not implemented.

### Normal OBJ subset

Normal non-affine tiled sprites are supported with 1D OBJ tile mapping, 4bpp/8bpp tiles, 4bpp palette-bank selection, transparency, normal size/shape combinations, H/V flips, mosaic, and OBJ priority. Lower OAM index wins between sprites at equal OBJ priority; OBJ wins a tie against a BG layer of the same priority. Engine A and Engine B use separate OBJ VRAM, palette, and OAM windows.

2D OBJ tile mapping, affine OBJ transforms, semi-transparent OBJ, OBJ-window mode, and bitmap OBJ mode are explicitly unsupported. The renderer does not claim full OBJ blending or window accuracy.

### Display timing and interrupts

The deterministic display model uses 355 dots per scanline and 263 scanlines per frame, with 256×192 visible pixels. HBlank begins at dot 256; VBlank begins at scanline 192. The scheduler mapping is 12 ARM9 scheduler ticks per dot, 4,260 ticks per scanline, and 1,120,380 ticks per frame. This mapping is deterministic, not cycle-accurate: instruction timing, wait states, arbitration, cache effects, and DMA stalls remain simplified.

DISPSTAT exposes VBlank/HBlank/VCOUNT-match status. Enabled VBlank, HBlank, and 9-bit VCOUNT-match IRQs route independently to ARM9 and ARM7 using IF bits 0, 1, and 2. HBlank also triggers the existing DMA HBlank event. Exact sub-dot interrupt latency and all display capture/brightness features are not modeled.

### Keypad and touchscreen input

- KEYINPUT at `0x04000130` is active-low for the ten standard keys. The low byte is readable by byte access.
- KEYCNT at `0x04000132` supports the IRQ-enable bit and OR/AND key-condition subset; keypad IRQ is IF bit 12 and is evaluated on key-state changes.
- ARM7 EXTKEYIN at `0x04000136` exposes active-low X/Y and pen-down state.
- ARM7 SPICNT/SPIDATA at `0x040001C0/0x040001C2` expose an immediate-transfer subset for the touchscreen controller. TSC channel 5 returns X and channel 1 returns Y as 12-bit samples. SPI IRQ uses IF bit 23.

The native input API receives state changes from Android key and touch events; it is not called once per rendered frame. Keyboard mappings include Z/X for A/B, Tab/Enter for Select/Start, arrow keys for the D-pad, and Q/W for L/R. C/V map X/Y. Touch coordinates in the lower half of the stacked screen are linearly mapped to an approximate 12-bit ADC range. Firmware calibration, pressure sensing, exact SPI transfer timing, and other SPI devices are not implemented.

### P6 synthetic verification

`makeSyntheticP6HomebrewImage()` is a hand-built homebrew fixture. Its ARM9 program configures Engine A BG0/BG1, Engine B BG0, palette/tile/map data, VBlank IRQ, and reads KEYINPUT into main RAM. Host Catch2 tests verify both screen hashes, the key-state readback, VRAM routing, rendering, IRQ timing, and SPI input. `nativeSmokeTestCore()` runs the same P6 fixture through the native emulator path.

Run `bash scripts/verify-p6.sh` to execute host tests and build the Android arm64 debug APK.

### P6 research references

- GBATEK, [DS Video and display timing](https://problemkaputt.de/gbatek-ds-video-stuff.htm)
- GBATEK, [DS BG modes and control](https://problemkaputt.de/gbatek-ds-video-bg-modes-control.htm)
- GBATEK, [LCD VRAM bitmap BG modes](https://problemkaputt.de/gbatek-lcd-vram-bitmap-bg-modes.htm)
- GBATEK, [DS VRAM memory control](https://problemkaputt.de/gbatek-ds-memory-control-vram.htm)
- GBATEK, [DS OBJ/OAM attributes](https://problemkaputt.de/gbatek-ds-video-objs.htm)
- GBATEK, [DS I/O register map](https://problemkaputt.de/gbatek-ds-i-o-maps.htm)
- Android NDK, [ANativeWindow reference](https://developer.android.com/ndk/reference/group/a-native-window)

## Platform boundary

The Android shell remains Kotlin (package com.dsdou) and calls libdsdou.so through JNI. The app targets Android 10 / API 29, arm64-v8a, and C++17. Portable core code has no Android/JNI dependency. Host tests cover the memory map, MMIO, CPU subsets, scheduler, renderer, timing, and input. The Android native smoke path exercises synthetic ARM/Thumb and P4–P6 hardware fixtures. `Emulator::startImage()` validates and loads a supplied homebrew image; `runFrame()` advances the deterministic scheduler and updates both software framebuffers. This is not a complete DS boot or playable retail-game emulator.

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
| 0x08000000–0x09FFFFFF | GBA Slot ROM | Slot-2 open bus; selected CPU receives address-derived 16-bit value, deselected CPU reads zero; writes accepted and ignored |
| 0x0A000000–0x0AFFFFFF | GBA Slot SRAM / expansion | 64 KiB mirror pattern; selected CPU reads FF, deselected CPU reads zero; writes accepted and ignored |

These address windows are the 32-pin GBA Slot / Slot-2 bus, not the 17-pin Nintendo DS card-ROM interface. In DS mode EXMEMCNT bit 7 selects the slot owner. With no Slot-2 cartridge, the selected CPU sees ROM open bus: the default 10-cycle mode returns the low 16 bits of (address / 2) OR 0xFE08, 8/6-cycle modes return address / 2, and the 18-cycle mode returns FFFFh. The deselected CPU reads 00h. The 0x0A000000–0x0AFFFFFF expansion/SRAM window returns FFh for the selected CPU and 00h for the deselected CPU, mirrored every 64 KiB. Writes to both absent-device windows are accepted and ignored. These deterministic no-device values are not emulated Slot-2 storage. The separate 17-pin DS card protocol is mapped through ROMCTRL/CARD_CMD/CARD_DATA. The ARM7 BIOS region at 0x00000000 is deliberately unmapped: no Nintendo BIOS or firmware is bundled. Wireless and other unlisted windows remain unmapped and report invalid access.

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


## P7 — cartridge, NitroROM, backup memory, and sound

P7 adds a deliberately bounded homebrew cartridge path. It is not a claim of retail-game compatibility.

### P21 no-cartridge Slot-2 bus and homebrew secure reads

The 32-pin GBA Slot map is separate from the DS Slot-1 card protocol. EXMEMCNT bit 7 selects whether ARM9 or ARM7 owns the GBA Slot bus. With no Slot-2 device, the selected CPU reads the documented ROM open bus (default 10-cycle access: (address / 2) OR 0xFE08; 8/6-cycle modes: address / 2; 18-cycle mode: FFFFh); the deselected CPU reads 00h. The DS-mode expansion/SRAM window at 0x0A000000–0x0AFFFFFF returns FFh for the selected CPU and 00h for the deselected CPU, with 64 KiB mirroring across the 16 MiB window. Writes of 8, 16 or 32 bits are accepted and ignored when no Slot-2 device is modeled. This prevents the SuperCard CF 16-bit LBA1 access at 0x09060000 from becoming a CPU Data Abort.

For a ROM classified as unencrypted/homebrew (no potential KEY1 requirement and no DSi Modcrypt metadata), DS card command 0x20 (CARD_CMD_SECURE_READ) is accepted as a raw secure-area read from the 4 KiB block number encoded in the command. Transfer length still comes from ROMCTRL; if no length is supplied the model defaults to one 4 KiB block. Bytes inside the normalized image are returned verbatim, and reads beyond its end return FFh. The command buffer is zero-padded, so a one-byte CARD_CMD write of 0x20 before ROMCTRL dispatches as 20 00 00 00 00 00 00 00 when ROMCTRL starts. If ROMCTRL is written first, the start token is latched once and the implementation waits for all eight command bytes before dispatch; that token is consumed by one command and cannot leak into the next transfer. Potentially KEY1-protected retail content and DSi Modcrypt remain unsupported; no BIOS, decryption key, copyrighted code or proprietary ROM content is supplied. Successful raw reads clear the prior cartridge protocol error and continue through the normal CARD_DATA/DMA path.

Hardware references: [GBATEK DS memory control / GBA Slot open bus](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), [GBATEK DS cartridge protocol](https://problemkaputt.de/gbatek-ds-cartridge-protocol.htm), [devkitPro/libnds card.h](https://github.com/devkitPro/libnds/blob/master/include/nds/card.h), and [SuperCard CF register map / LBA1 probe](https://git.godzil.net/dspico/pico-loader/commit/6a97b677a7b21c92612537e910ed3eb69031dc13?files=arm9%2Fsource).

P21 synthetic Catch2 coverage reproduces the Anguna Thumb LDRH/BICS/STRH probe at 0x09060000, checks selected/deselected open-bus values and all write widths on both CPUs, exercises one-byte 0x20 staging and raw CARD_DATA, verifies the emulator remains running after a homebrew secure read, and keeps potentially KEY1-protected Secure Area reads rejected.

P21 implementation verification: GitHub Actions [run #713](https://github.com/Junepo9/DSDOU/actions/runs/51277272792) passed host core tests and the Android arm64 APK build at commit `1e19328ba91a3c6339f6875a4f51631be0290792`. Raw Catch2 output: `All tests passed (4910 assertions in 279 test cases)`. Artifact `dsdou-debug-apk` ID `17638478287`, archive SHA-256 `bb329bebfdb996c42d39f0ee378323f20b86acf3674b87ce4ce7dfc09427ae13`. This is CI/build evidence, not a physical Android 10 Anguna retest; no real-device rendering claim is made.

### Cartridge bus and ROM image

The memory map retains the loaded image as cartridge backing and exposes the implemented ROMCTRL, CARD_CMD, and CARD_DATA path to ARM9 and ARM7. The implemented command subset is the unencrypted header read and B7 main-data read. Unsupported command payloads are retained as protocol errors without turning the register write into a CPU Data Abort; no cartridge DMA is triggered for an unsupported command. Out-of-range reads and attempts to enter the encrypted Secure Area remain unsupported. KEY1/KEY2 setup, encrypted retail Secure Area handling, card DMA, and retail boot are not implemented.

Protocol ordering is grounded in [GBATEK's DS cartridge I/O register reference](https://problemkaputt.de/gbatek-ds-cart-cartridge-i-o-ports.htm), [GBATEK's DS cartridge protocol reference](https://problemkaputt.de/gbatek-ds-cart-cartridge-protocol.htm), and [BlocksDS libnds card.c](https://github.com/blocksds/libnds/blob/e4f5c8e0/source/common/card.c), where cardWriteCommand writes all eight command bytes before REG_ROMCTRL starts the transfer. P20 register-width compatibility: AUXSPICNT/AUXSPIDATA, ROMCTRL and CARD_CMD accept aligned byte, halfword and word accesses on both CPU buses. Writes merge into staged byte lanes; the eight-byte CARD_CMD is retained until all command bytes and the ROMCTRL start bit are present, supporting both ROMCTRL-first and libnds's command-first order. CARD_DATA at 0x04100010 supports byte/halfword/word reads through a latched 32-bit transfer word; inactive/exhausted reads return 0xFFFFFFFF. CARD_DATA writes are accepted as no-ops because the implemented DS cartridge path is read-oriented. These width shims do not claim exact bus timing or writable cartridge hardware. P20 also preserves a snapshot of the last instructions before a CPU branches into a low exception vector, including the source opcode, LR before/after, CPSR modes, SP and SPSR_irq. Cartridge diagnostics report the staged eight-byte CARD_CMD, ROMCTRL start/dispatch state, the last command error, and the current cartridge protocol error. The synthetic 0x20 command test confirms an unsupported KEY1 command is reported as a protocol error without causing a CPU Data Abort. A synthetic ARM7 MSR/LDMIA/SUBS PC epilogue test verifies a valid IRQ return restores the interrupted System mode and PC; the Anguna PC 0x0C cause still requires its captured device trace.

AUXSPI routes the backup-memory command subset through the slot control/data registers. Save files are keyed by canonical SHA-256 of extracted NDS bytes and stored under `files/dsdou/saves/<sha256>.sav`. Existing P10 FNV-1a save files are copied to the matching SHA-256 path on first load; the legacy file is retained. Save replacement writes a temporary file and renames it into place. The current default machine profile uses 8 KiB EEPROM; this is not automatic detection of every cartridge's save hardware.

### NitroROM

The parser reads the header's FNT, FAT, and ARM9 overlay descriptors. It builds case-sensitive root-relative file paths from the FNT directory and subtable records, validates FAT ranges against the image, and resolves ARM9 overlay IDs to FAT file IDs. Overlay loading copies the file bytes to its declared RAM address and clears its BSS range. Malformed tables and out-of-range payloads fail instead of being silently aliased. ARM7 overlay loading is deferred.

### ARM7 sound and Android output

The ARM7 MMIO map exposes the 16 channel register blocks and SOUNDCNT. PCM8 and PCM16 channels support source address, timer-derived sample stepping, loop/one-shot state, channel volume, panning, and master volume. The deterministic mixer emits stereo signed 16-bit PCM at 32,768 frames per second. ADPCM and PSG/noise formats are explicitly reported as unimplemented.

Android uses AAudio with a fixed-capacity single-producer/single-consumer ring buffer. The data callback only copies available PCM and fills underruns with silence; it does not allocate, lock, access files, or call stream stop/close. The error callback only sets an atomic shutdown request. The JNI/UI thread services that request and owns stream shutdown. Host builds compile the portable backend's no-device stub so host and Android source lists remain aligned.

### P7 verification

The P7 Catch2 fixture is hand-built synthetic data: a synthetic NDS header, one FNT file, one FAT payload, and one ARM9 overlay. It contains no Nintendo BIOS, firmware, commercial ROM, logo asset, or proprietary code. The integration smoke combines cartridge data reads, NitroROM path lookup, overlay copy, AUXSPI save round-trip, deterministic PCM generation, and the existing P6 rendering/IRQ/input smoke.

Hardware behavior references:

- GBATEK [DS Cartridge Protocol](http://problemkaputt.de/gbatek-ds-cartridge-protocol.htm) — eight-byte commands, unencrypted header access, B7 main-data command, and encrypted Secure Area phases.
- GBATEK [DS Cartridge I/O Ports](http://problemkaputt.de/gbatek-ds-cart-cartridge-i-o-ports.htm) — AUXSPICNT/AUXSPIDATA, ROMCTRL, CARD_CMD, and CARD_DATA register behavior.
- GBATEK [NitroROM and NitroARC File Systems](http://problemkaputt.de/gbatek-ds-cart-cartridge-nitrorom-and-nitroarc-file-systems.htm) — FNT directory tables, FAT file ranges, and overlay records.
- GBATEK [Cartridge Backup](https://problemkaputt.de/gbatek-ds-cart-cartridge-backup.htm) — WREN, WRDI, RDSR, WRSR, RD, WR, WEL, and write-protect status.
- GBATEK [Sound Channels 0–15](https://problemkaputt.de/gbatek-ds-sound-channels-0-15.htm) and [Sound Control Registers](https://problemkaputt.de/gbatek-ds-sound-control-registers.htm) — channel register layout, PCM formats, timer, loop, volume, pan, and SOUNDCNT.
- Android NDK [AAudio reference](https://developer.android.com/ndk/reference/group/audio) — realtime data callback and error callback restrictions.
- Catch2 [CMake integration](https://github.com/catchorg/Catch2/blob/devel/docs/cmake-integration.md) — FetchContent, Catch2WithMain, and catch_discover_tests.

### Deferred beyond P7

- KEY1/KEY2 encryption, Secure Area decryption, card DMA, retail boot, and encrypted retail image compatibility.
- ARM7 overlay loading and NitroROM archive variants beyond the implemented FNT/FAT path subset.
- Cartridge-specific save-device detection, complete EEPROM/Flash/SRAM command variants, page wrapping, wear behavior, and full status-register write-protect semantics.
- ADPCM decoding, PSG/noise, capture units, hardware-accurate channel resampling/mixing, and physical-device audio latency measurements.
- 3D GPU, affine/BG windows/blending, full BIOS HLE, complete ARM/Thumb ISA, full CP15/cache/MPU, AOT backend, save states, and cycle-accurate bus wait states/arbitration.
- Physical Android device runtime/performance validation. Android CI verifies arm64 APK compilation only.


## P8 - CPU ISA, CP15, exceptions, BIOS HLE, overlays, DMA and save profiles

P8 expands the interpreter and homebrew runtime without claiming full ARM946E-S or ARM7TDMI silicon equivalence. ARM9 and ARM7 share common ARM/Thumb paths; version-specific instructions are gated by CPU type. Unsupported forms return an explicit Unimplemented status rather than succeeding silently.

### ISA coverage matrix

| Family | ARM9 (ARMv5TE / ARM946E-S subset) | ARM7 (ARMv4T / ARM7TDMI subset) |
|---|---|---|
| Data processing | Logical/arithmetic opcodes, immediate and register-shifted operands, shifter carry, ADC/SBC/RSC, test/compare forms | Shared ARMv4T forms |
| Single transfers | LDR/STR/LDRB/STRB with immediate or shifted-register offsets | Shared ARMv4T forms |
| Extra transfers | LDRH/STRH/LDRSB/LDRSH; LDRD/STRD subset | LDRH/STRH/LDRSB/LDRSH; LDRD/STRD Unimplemented |
| Multiple transfers | LDM/STM IA/IB/DA/DB with base writeback | Basic and user-bank ^ forms |
| Multiply | MUL/MLA, UMULL/UMLAL/SMULL/SMLAL, SMLAxy/SMLAWy/SMULWy/SMLALxy/SMULxy; CLZ and Q arithmetic | MUL/MLA and long multiply; CLZ/Q arithmetic Unimplemented |
| Status/swap | MRS/MSR CPSR/SPSR field masks; SWP/SWPB | Shared ARMv4T MRS/MSR/SWP subset |
| Branch/interworking | B/BL, BX, BLX register and immediate | B/BL and BX; BLX Unimplemented |
| Thumb | Shifts, add/sub, ALU, high registers, memory offsets, SP-relative/address generation, PUSH/POP, LDMIA/STMIA, conditional/unconditional branches, BL/BLX | Common Thumb-1 forms; BLX unsupported |

This is an implemented subset, not a complete instruction-set certification. ARMv5TE DSP halfword multiply families (SMLAxy/SMLAWy/SMLALxy/SMULxy/SMULWy), ARM9 optional extensions, privileged corner cases, and several unpredictable encodings remain deferred or explicitly unsupported. Unaligned access, pipeline refill and PC-relative corner cases are not cycle-accurate.

### CP15, TCM and cache model

ARM9 CP15 MRC/MCR supports the implemented subset: ARM946 identification/cache-type/TCM-type reads (c0), masked control register (c1), and ITCM/DTCM region configuration registers (c9,c1). The control register V bit selects high vectors (0xFFFF0000) or low vectors (0x00000000). The default homebrew profile starts with low vectors for the no-BIOS boot path; software can set V to select high vectors. ARM7 has no CP15; CP15 access on ARM7 returns Unimplemented.

CP15 c7 accepts only the ARM946 cache-maintenance subset: whole/VA instruction-cache invalidation, whole/VA data-cache invalidation, data-cache clean by VA or set/index, instruction prefetch by VA, and data-cache clean+invalidate by VA or set/index. These are deterministic no-op hooks because cache contents are not modeled. WFI and all other c7 selectors return Unimplemented; CP15 c9 retains TCM region values but does not dynamically remap complete TCM windows. TCM region register values are retained with masks, but changing TCM enable/size/base does not dynamically remap complete TCM windows; the existing memory map provides fixed ITCM/DTCM backing. MPU region registers (c5/c6), cache lockdown/replacement, full TCM remapping and other CP15 encodings remain unimplemented. Unsupported selectors return Unimplemented rather than fabricated values.

### Exception entry and return

Both CPU states implement banked exception entry and SPSR restoration for Undefined Instruction, SWI, Prefetch Abort, Data Abort, IRQ and FIQ. Entry saves CPSR to the target SPSR, banks registers/LR, clears Thumb state, sets IRQ masking, and sets FIQ masking only for FIQ. ARM7 uses low vectors. ARM9 uses the CP15 V-bit-selected vector page.

| Exception | Vector | ARM LR | Thumb LR | Return adjustment |
|---|---:|---:|---:|---:|
| Undefined | 0x04 | fault + 4 | fault + 2 | 0 |
| SWI | 0x08 | SWI + 4 | SWI + 2 | 0 |
| Prefetch Abort | 0x0C | fault + 4 | fault + 4 | -4 |
| Data Abort | 0x10 | instruction + 8 | instruction + 8 | -8 |
| IRQ | 0x18 | next instruction + 4 | next instruction + 4 | -4 |
| FIQ | 0x1C | next instruction + 4 | next instruction + 4 | -4 |

Failed instruction fetches enter Prefetch Abort; failed ARM/Thumb data accesses enter Data Abort. The clean-room BIOS vector pages contain self-branch trap stubs by default so an unhandled exception cannot run through empty memory; homebrew can replace the writable ARM9 ITCM/ARM7 HLE vector entries. Precise abort timing, protection-unit fault status, imprecise aborts and complete debug-handler conventions are not implemented.

### Clean-room BIOS HLE additions

- BitUnPack (SWI 0x10): validates source/destination unit widths, applies optional offset, and packs 32-bit output.
- LZ77UnCompWram (SWI 0x11): validates compression header and back-reference bounds; supports literal blocks and overlapping history copies.

These are clean-room implementations exercised with synthetic data. Existing P4 HLE routines remain. SoftReset and RegisterRamReset remain limited/stubbed. LZ77-to-VRAM, RL/RLE, Huffman, LZSS, Diff and extended division variants are not claimed as implemented. Unsupported SWIs remain explicit Unimplemented results.

### ARM7 overlays, card DMA and save profiles

NitroROM parses both ARM9 and ARM7 overlay descriptors at NDS header offsets 0x50/0x54 and 0x58/0x5C. Each overlay record is 32 bytes and contains overlay ID, RAM address, RAM size, BSS size and FAT file ID. HomebrewMachine::loadArm7Overlay validates shared main RAM or ARM7 private WRAM, copies file bytes and clears BSS. Overlay loading is explicit; runtime scheduling/unloading is not automatic.

DMA recognizes DS cartridge-slot timing: ARM9 value 5 and ARM7 value 2. An accepted card command signals cartridge-ready; tests use fixed-source 32-bit transfers from CARD_DATA at 0x04100010. This does not add KEY1/KEY2, retail command sequencing or exact per-word DRQ timing.

Save-device selection scans word-aligned library markers (EEPROM_V, SRAM_V, FLASH_V, FLASH512_V, FLASH1M_V and supported size variants). The selected type/capacity is persisted in a hash-keyed .sav.meta file beside the .sav payload. If no marker is found, fallback is 8 KiB EEPROM. This is a ROM-marker heuristic, not hardware-response probing: stripped markers, unusual layouts, 24-bit EEPROM variants and all flash capacities cannot be reliably detected. The SPI data path remains the bounded WREN/WRDI/RDSR/WRSR/RD/WR subset. Full Flash erase/program/page semantics, JEDEC probing, EEPROM address-width detection, SRAM parallel routing, FRAM and per-transfer re-detection remain deferred.

### P8 synthetic integration

The synthetic integration smoke combines ARM9 STM/LDM, MUL, MRS, CP15 MRC/control/TCM initialization, Data Abort entry/return, clean-room LZ77, ARM7 overlay copy/BSS clear, card DMA, save-profile detection and EEPROM SPI round-trip. The native smoke path also retains P6 rendering/IRQ/input and P7 cartridge/NitroROM/save/SPU paths. All fixtures are hand-built; no Nintendo BIOS, firmware, commercial ROM, logo, encryption key or proprietary code is bundled.

### P8 hardware and architecture references

- GBATEK [ARM Instruction Summary](https://problemkaputt.de/gbatek-arm-instruction-summary.htm) - ARM families and ARMv5TE DSP extensions.
- GBATEK [CLZ and QADD/QSUB](https://problemkaputt.de/gbatek-arm-opcodes-special-arm9-instructions-clz-qadd-qsub.htm) - ARMv5 special instructions.
- GBATEK [Halfword, Doubleword and Signed Transfers](https://problemkaputt.de/gbatek-arm-opcodes-memory-halfword-doubleword-and-signed-data-transfer.htm) - LDRH/STRH/LDRSB/LDRSH and LDRD/STRD.
- GBATEK [Multiply and Multiply-Accumulate](https://problemkaputt.de/gbatek-arm-opcodes-multiply-and-multiply-accumulate-mul-mla.htm) - MUL/MLA, long and DSP multiply.
- GBATEK [CP15 Overview](https://problemkaputt.de/gbatek-arm-cp15-overview.htm), [CP15 ID Codes](https://problemkaputt.de/gbatek-arm-cp15-id-codes.htm) and [DS Cache/TCM](https://problemkaputt.de/gbatek-ds-memory-control-cache-and-tcm.htm).
- GBATEK [DS Memory Maps](https://problemkaputt.de/gbatek-ds-memory-maps.htm) - ARM9 high and ARM7 low vectors.
- ARM [ARM7TDMI Exception Entry/Exit](https://support.arm.com/documentation/ddi0234/b/programmer-s-model/exceptions/exception-entry-exit-summary) and [ARM Architecture Reference Manual](https://documentation-service.arm.com/static/5f8dacc8f86e16515cdb865a) - banked LR/SPSR and exception return offsets.
- GBATEK [NDS Cartridge Header](https://problemkaputt.de/gbatek-ds-cartridge-header.htm) and [NitroROM Filesystems](http://problemkaputt.de/gbatek-ds-cartridge-nitrorom-and-nitroarc-file-systems.htm) - ARM9/ARM7 OVT descriptors and records.
- GBATEK [DS DMA Transfers](http://problemkaputt.de/gbatek-ds-dma-transfers.htm) - ARM9 timing 5 and ARM7 timing 2 card DMA.
- GBATEK [Cartridge I/O Ports](http://problemkaputt.de/gbatek-ds-cart-cartridge-i-o-ports.htm) - ROMCTRL, command layout, CARD_DATA and DMA source.
- GBATEK [Cartridge Backup](https://problemkaputt.de/gbatek-ds-cartridge-backup.htm) and [GBATEK main reference](https://problemkaputt.de/gbatek.htm) - SPI commands, status, capacity and library marker strings.

### Deferred beyond P8

- Other optional ARMv5TE/ARM946E-S extensions, complete ARM946E-S/ARM7TDMI conformance, privileged/unpredictable corner cases, exact pipeline timing and full coprocessor space.
- Dynamic CP15 TCM remapping, MPU permissions, cache data/tag model, cache lockdown/replacement and precise maintenance.
- Complete BIOS HLE (LZ77 VRAM, RLE/RL, Huffman, LZSS, Diff, extended math and reset/register-reset variants).
- Automatic overlay scheduling/unloading, relocation/static initializers and full ARM7 overlay runtime management.
- KEY1/KEY2, Secure Area, full card commands, exact DRQ timing and retail boot.
- Hardware-response save probing, all EEPROM widths/sizes, Flash erase/page program/sector operations, SRAM/FRAM and special cartridges.
- 3D GPU, affine/window/blending/mosaic completeness, full ADPCM/PSG/noise/capture, AOT, save states, cycle-accurate bus timing/arbitration and physical Android runtime/performance testing.


## P9 — 2D composition parity and 3D geometry/rendering foundation

P9 adds a bounded software graphics implementation. It is not a complete Nintendo DS GPU implementation. The implementation and synthetic tests are in the repository. Standard GitHub-hosted runners are executing both jobs again; the last fully green checkpoint is run #529 (host suite and Android arm64 APK). P9 remains research-stage and is not a complete Nintendo DS GPU.

### 2D BG and OBJ coverage

| Feature | Engine A | Engine B | Notes |
|---|---|---|---|
| Text BG | BG0–BG3 | BG0–BG3 | Existing text tile/map path retained |
| Affine tiled BG | Modes 1/2: BG3 and BG2/BG3 | Modes 1/2: BG3 and BG2/BG3 | Signed 8.8 PA/PB/PC/PD, signed 28-bit references, per-pixel equivalent line stepping |
| Extended affine tile map | Modes 3/4/5 eligible BG2/BG3 | Same eligible BG2/BG3 subset | 16-bit map entries: 10-bit tile, H/V flip, 4-bit extended palette number; 8bpp tile data |
| Extended bitmap | Modes 3/4/5 eligible BG2/BG3 | Same eligible BG2/BG3 subset | Indexed 8bpp and direct-color 16bpp subset; affine transform, dimensions and overflow wrap |
| Affine OBJ | Normal and double-size bounding boxes | Same OAM path | Inverse 8.8 transform using PA/PB/PC/PD in matrix carrier entries |
| Windows | WIN0/WIN1/outside/normal OBJ window | Independent register bank | Priority is WIN0, WIN1, OBJ window, outside; WININ/WINOUT control BG/OBJ/effects |
| Blending | BG-to-BG alpha/brightness, normal OBJ first-target alpha/brightness, and semi-transparent OBJ forced alpha | Independent register bank | BLDALPHA/BLDY; mixed BG/OBJ target ordering remains incomplete |
| Mosaic | BG and OBJ | BG and OBJ | MOSAIC BG/OBJ H/V sizes and BGxCNT/OBJ enable bits |

Affine coordinates use signed fixed-point reference points and matrix coefficients. BG2/BG3 PA and PD power on to 0x0100 (identity) while PB/PC and reference points power on to zero for both engines, matching the Nitro Programming Manual. The source coordinate is derived from the screen-space point and the BG affine matrix; the reference registers are sign-extended before the transform. The overflow bit wraps source coordinates to the configured affine dimensions; without overflow, out-of-range pixels are transparent. Extended affine tile maps use 16-bit map entries and 8bpp tile data; palette-number selection is read from Engine A E/F/G or Engine B H extended-palette slots when the corresponding DISPCNT extended-palette enable is set.

Normal affine OBJ supports inverse-matrix sampling, horizontal/vertical flips for non-affine sprites, double-size bounds, 1D tiled OBJ mapping, and mosaic. Semi-transparent OBJ is forced as the first target regardless of BLDCNT OBJ-first-target and effect-mode bits; it uses BLDALPHA when the underlying BG/backdrop is selected as a second target and the window effects bit is enabled. The current composition order still has a known gap: BG pixels cannot select an OBJ as their next-lower BLDCNT second target. Normal OBJ first-target alpha and brightness paths are implemented when the underlying BG/backdrop is the selected second target. Normal OBJ-window sprites generate a mask; affine OBJ-window sprites remain unsupported. 2D OBJ tile mapping and bitmap OBJ remain unsupported.

The Engine A and Engine B display-control, BGxCNT, affine, window, blend and mosaic register banks remain isolated. Engine B supports the implemented BG0–BG3 mode subset and its own VRAM/palette bases; it does not alias Engine A state.

### ARM9 3D MMIO and FIFO

The ARM9 register subset includes:

| Register | Address | Implemented behavior |
|---|---:|---|
| DISP3DCNT | 0x04000060 | Stores display control; alpha blend enable is honored; unsupported effects are flagged |
| CLEAR_COLOR | 0x04000350 | RGB555 clear-plane color and 5-bit alpha |
| CLEAR_DEPTH | 0x04000354 | 15-bit Z clear value |
| GXFIFO | 0x04000400 | Packed command bytes followed by parameter words |
| Geometry command ports | 0x04000440 + command × 4 | Supported command-specific parameter writes |
| GXSTAT | 0x04000600 | FIFO pending/busy and matrix stack error subset |

The FIFO parser preserves command-byte order, parameter counts and queued commands while parameter words are consumed. Invalid command IDs are NOP padding; recognized but unsupported commands set explicit unsupported state. FIFO DMA, full FIFO backpressure/IRQ semantics, and complete hardware busy timing are not modeled.

### Matrix, vertex and primitive subset

- Matrix modes: projection, position, position/vector, and texture.
- Matrix operations: identity, load/multiply 4x4, load/multiply 4x3, multiply 3x3, scale, translate, push and pop. Matrix multiply follows the documented pre-multiply order. Position/vector mode updates both matrices; scale affects the position matrix only.
- Vertex/state commands: COLOR, TEXCOORD, VTX_16, POLYGON_ATTR, TEXIMAGE_PARAM, PLTT_BASE, BEGIN_VTXS, END_VTXS, SWAP_BUFFERS and VIEWPORT.
- Primitive assembly: triangles, quads, triangle strips and quad strips.
- Polygon subset: front/back culling, 5-bit alpha, Z compare, translucent depth-write flag and polygon ordering by submission. Unsupported polygon modes and fog flags are flagged rather than claimed as rendered.

VTX_10, VTX_XY/XZ/YZ, normals, lighting/material commands, matrix store/restore, full polygon modes, toon shading, fog, edge marking, shadow polygons, alpha test, W-buffer, and all obscure command corner cases remain unimplemented.

### Software rasterizer and 2D composition

Vertices are transformed by the position and projection matrices and divided by positive W. The renderer maps normalized coordinates through the configured viewport, rasterizes triangle coverage with barycentric interpolation, applies face culling and a 15-bit clear-depth/Z-buffer comparison, and writes a 256×192 Engine A 3D layer. Quads and strips are triangulated before rasterization.

Clipping is intentionally bounded: triangles with non-positive W or out-of-range normalized Z are rejected; XY coverage is clipped by the framebuffer bounding box rather than a complete homogeneous polygon clipper. Texture coordinates use linear interpolation (not perspective-correct interpolation). These limitations can cause edge differences from hardware.

The 3D clear plane uses CLEAR_COLOR alpha. Opaque 3D pixels replace the 3D layer; translucent polygons use the documented 3D alpha blend only when DISP3DCNT enables it and the destination is non-transparent. Translucent 3D BG0 pixels then alpha-compose over the next eligible 2D layer/backdrop. BG0 can select the 3D layer in Engine A; Engine B remains 2D-only in this implementation. Full polygon sorting and exact hardware translucent ordering are not modeled.

### 3D texture and palette subset

The renderer samples:
- A3I5 (3-bit texel alpha plus 5-bit palette index), with palette-slot lookup.
- A5I3 (5-bit texel alpha plus 3-bit palette index), including palette index zero.
- Direct-color 16-bit texels with the direct-color alpha bit; alpha-clear texels are transparent.

Catch2 coverage verifies A3I5, A5I3, direct-color alpha behavior, and an unallocated texture-palette slot.

TEXIMAGE_PARAM base/size/format, TEXCOORD, PLTT_BASE, clamp/repeat/flip and texture/palette VRAM slots are implemented for these formats. Texture data uses VRAM A–D texture slots; texture palettes use E–G texture-palette slots. BG extended palettes use Engine A E/F/G or Engine B H extended-palette slots. Unallocated slots produce an explicit unsupported-texture status.

Compressed 4x4, 2/4/16/256-color indexed textures, full palette compression behavior, texture coordinate generation modes other than direct TEXCOORD, mipmaps, perspective-correct texture interpolation and full texture filtering are deferred.

### P9 synthetic integration

`runP9IntegrationSmoke()` loads a clean-room synthetic homebrew fixture, configures Engine A affine BG2/BG3 with mosaic and WIN0 layer masks, configures Engine B BG0 independently, submits a 3D triangle through the ARM9 FIFO, composites the transparent 3D clear plane over the 2D layers, and checks repeat-render determinism. The same function is called by `nativeSmokeTestCore()` and a dedicated Catch2 integration case. Fixed FNV-1a framebuffer fixtures cover affine BG (`0x965073faa3688383`), WIN0 (`0x7feeef8720240383`), BG alpha blend (`0xc677a3fb67d6c383`), A3I5 textured quad (`0x3453941dfc50a3ca`), and integration top/bottom (`0x21b3461340d95458`, `0xab2bfd62024d8383`).

### P9 graphics references

- GBATEK [DS Video BG Modes / Control](https://problemkaputt.de/gbatek-ds-video-bg-modes-control.htm) — Engine A/B mode matrix, affine/extended BG selection and display control.
- GBATEK [DS Video OBJs](https://problemkaputt.de/gbatek-ds-video-objs.htm) — OAM attributes, affine matrices, OBJ mapping, windows and priorities.
- GBATEK [LCD I/O Color Special Effects](https://problemkaputt.de/gbatek-lcd-i-o-color-special-effects.htm) — BLDCNT first/second target priority rules and forced semi-transparent OBJ behavior.
- GBATEK [DS 3D Geometry Commands](https://problemkaputt.de/gbatek-ds-3d-geometry-commands.htm) — GXFIFO command IDs, packed command words and parameter counts.
- GBATEK [DS 3D Matrix Stack](https://problemkaputt.de/gbatek-ds-3d-matrix-stack.htm) — projection/position/vector/texture matrices, stack limits and multiply order.
- GBATEK [DS 3D I/O Map](https://problemkaputt.de/gbatek-ds-3d-i-o-map.htm) — DISP3DCNT, clear plane, FIFO and GXSTAT.
- GBATEK [DS 3D Polygon Attributes](https://problemkaputt.de/gbatek-ds-3d-polygon-attributes.htm) — culling, alpha, depth and polygon flags.
- GBATEK [DS 3D Texture Formats](https://problemkaputt.de/gbatek-ds-3d-texture-formats.htm) and [Texture Attributes](https://problemkaputt.de/gbatek-ds-3d-texture-attributes.htm) — A3I5/A5I3/direct formats, TEXIMAGE_PARAM, TEXCOORD and PLTT_BASE.
- GBATEK [DS Memory Control — VRAM](https://problemkaputt.de/gbatek-ds-memory-control-vram.htm) — texture and extended-palette VRAM allocation.

### Deferred beyond P9

- Complete 3D clipping, perspective-correct texture interpolation, full texture filtering/mipmaps, compressed 4x4 and remaining indexed texture formats.
- Fog, toon shading, edge marking, shadow polygons, full polygon modes, alpha test, W-buffer, lighting/material/normal commands, matrix store/restore and all vertex command variants.
- Full GXFIFO capacity/backpressure, FIFO DMA/IRQ, exact busy timing, polygon sorting and hardware-accurate translucent ordering.
- Affine OBJ-window sprites, 2D OBJ mapping, bitmap OBJ, extended BG variants outside the implemented affine modes, Engine A mode 6 BG2 large bitmap and Engine B mode 6.
- Audio ADPCM/PSG/noise/capture completion, retail KEY1/KEY2/Secure Area, full CP15/cache/MPU, cycle-accurate bus, AOT, save states and physical Android runtime/performance validation.


P9 FIFO edge coverage includes packed command-byte ordering, invalid command IDs as NOP padding, known unsupported commands, and incomplete-command pending state with subsequent drain.


## P10 Android runtime

### SAF ROM import and launch

- MainActivity launches Android's `Intent.ACTION_OPEN_DOCUMENT` picker for openable documents and accepts user-supplied `.nds` files only. A successful selection keeps the previous machine paused until the user explicitly starts the newly imported image; cancelling the picker resumes a previously running machine.
- The selected URI is copied immediately to app-private `files/dsdou/roms/<sha256>.nds` using a bounded 64 KiB stream (512 MiB maximum). A temporary file is renamed into place only after the complete copy succeeds. A persistable URI grant is deliberately not retained: native code reads the app-owned copy, not a provider URI.
- Empty/truncated files, unsupported extensions, I/O failures, invalid NDS headers, and missing required sections are reported in the status line. The file-based `Emulator::start(path)` path leaves the core stopped on failure and retains an actionable error string. The lower-level `startImage()` helper preserves its pre-existing candidate-load semantics for host tests and smoke fixtures.
- Cartridge command failures are surfaced as runtime errors. In particular, the clean-room cartridge model reports that encrypted retail Secure Area/Key1 access and unsupported KEY1/KEY2 commands are not implemented; no decryption or proprietary keys are supplied.

### Threading and presentation

- The Android main thread owns view construction, SurfaceHolder callbacks, touch/key event capture, and Choreographer scheduling.
- A single-thread executor serializes ROM import, native start, one-frame-at-a-time execution, pause/resume, stop, and shutdown. UI state updates return to the main thread. The executor prevents overlapping frame calls and stale queued lifecycle operations.
- JNI input calls update an atomic key/touch snapshot; the emulation thread applies the latest snapshot before advancing a frame. Input is event-driven rather than one JNI call per frame.
- SurfaceHolder callbacks attach/detach the native window. JNI uses the same presentation mutex as frame execution, so `surfaceDestroyed()` waits for any in-flight frame before releasing the ANativeWindow reference.
- The ANativeWindow buffer is configured as 256×384 RGBA8888. The two 256×192 DS screens are stacked vertically: top screen first, bottom screen second. Touch coordinates are mapped to the bottom screen.
- On-screen controls cover D-pad, A/B/X/Y/L/R/Start/Select. Hardware keyboard/gamepad mappings are also retained.

### Pause, resume, audio and errors

- Pause stops frame scheduling, pauses the core and flushes the backup save. Resume reactivates the loaded machine without resetting its state. Stop flushes and prevents resume. Save-flush warnings are queried after pause/stop and surfaced in the UI/logcat. Activity backgrounding pauses the core; returning to the activity resumes only if it had been running before backgrounding.
- AAudio opens only after a ROM starts, stops on pause/stop/shutdown or failed ROM/frame execution, and restarts on resume. If the device cannot open the stream, emulation continues silently and the UI reports the audio warning. The callback emits silence on ring underrun, records underrun samples, and logs sustained underruns; AAudio stream errors request shutdown on the emulation thread and are logged under tag `DSDOU`.
- Native errors are exposed through `nativeLastError()`. Native lifecycle and audio events use Android log tag `DSDOU`.

### Backup persistence

- Kotlin configures the native save directory at startup: `files/dsdou/saves/`.
- Existing P7 SRAM/Flash/EEPROM detection and metadata are retained. Save identity is canonical SHA-256 over extracted NDS bytes; the path is `files/dsdou/saves/<64-lowercase-hex-sha256>.sav`, with companion metadata. Existing FNV-1a saves are copied to the SHA-256 path before opening; legacy files are retained.
- Saves are atomically written through a temporary file and rename. The core flushes on pause, stop, shutdown, ROM replacement, and every 300 completed frames (approximately five seconds at 60 Hz). Periodic flushing is synchronous on the emulation worker and can cause a brief frame-time spike for larger Flash saves.
- Catch2 verifies that a synthetic SRAM-profile homebrew image creates the expected ROM-hash-keyed 32 KiB save in a configured private-style directory on pause. The P10 lifecycle smoke is also part of `nativeSmokeTestCore()`, and therefore reachable through the JNI smoke entry point.

### Device validation (not yet performed)

The physical-device test is deliberately marked **unverified** until the user runs it on an Android 10+ arm64 phone. Build/install and live log capture:

~~~bash
bash scripts/install-device.sh
~~~

The script builds `app-debug.apk`, installs it with `adb install -r`, launches `com.dsdou`, and captures `DSDOU` / `AndroidRuntime` logcat output to `build/device/`. Set `ANDROID_SERIAL` if more than one device is attached. Successful Android CI runs also upload the `dsdou-debug-apk` artifact for 14 days; a phone-only workflow can download that ZIP from the Actions run page, extract the APK, and install it manually. The host must have Android SDK/NDK, Gradle 8.9, and ADB installed; USB debugging must be enabled and authorized.

Manual checklist:
1. Open DSDOU and choose a lawful, user-supplied `.nds` homebrew image using Pick ROM.
2. Confirm the selected filename/status appears, then Start. Confirm both screens appear vertically and the app remains responsive.
3. Confirm touch input reaches the lower screen and the on-screen D-pad/A/B/X/Y/L/R/Start/Select controls respond. If available, also try a physical gamepad.
4. Confirm audio opens, or that the app reports silent operation without crashing when AAudio is unavailable.
5. Pause and verify the image stops advancing; Resume and verify it continues; Stop and verify the status changes to Stopped.
6. Background and foreground the app, rotate/recreate the Surface if practical, and verify there are no JNI/native crashes or stale Surface writes.
7. Use a homebrew ROM that actually writes a supported save type. Pause or stop, then inspect app-private saves with `adb shell run-as com.dsdou ls -la files/dsdou/saves`. Confirm a matching `.sav` file exists.
8. Review the captured log for DSDOU errors and AndroidRuntime exceptions. Report the log and observations before any physical-device pass is claimed.

The synthetic Catch2/JNI smoke fixture is repository test data, not a downloadable ROM and not a substitute for the user's own homebrew test image.

### Legal and deferred scope

Only user-supplied lawful homebrew or dumps are runtime inputs. The repository includes synthetic test fixtures only; it does not include Nintendo BIOS/firmware, commercial ROMs, logos, encryption keys, or proprietary code.

Deferred beyond P10:
- Unified BG/OBJ priority compositor for BG-first-target blending against OBJ second targets; affine OBJ windows; remaining 2D OBJ mapping/bitmap OBJ and display capture.
- Remaining 3D effects (fog, toon, shadows, edge marking), complete polygon clipping, perspective-correct textures, remaining texture/palette formats, FIFO backpressure/timing.
- Remaining CPU/CP15/BIOS/cartridge/audio subsets, AOT backend, save states, performance/thermal optimization, and retail KEY1/KEY2.
- Physical-device validation and performance/thermal measurements until the manual checklist is completed.


## ROM compatibility hotfix (2026-12-20)

Compatibility normalization is confined to core/rom, core/loader, core/p7 and the Android SAF importer. CPU interpreter, GPU, SPU/audio, deterministic scheduler and AOT infrastructure are unchanged.

### Canonical identity and import

- Raw NDS, ZIP entries and GZIP streams normalize to the same NDS byte sequence. Canonical identity is lowercase SHA-256 of those bytes.
- Native Emulator::start(path) sniffs magic bytes, accepts raw NDS, ZIP and GZIP irrespective of extension, validates required header and ARM9/ARM7 bounds, then atomically writes files/dsdou/roms/<sha256>.nds.
- ZIP selection checks .nds central-directory entries largest-first, supports Stored and Deflate entries, verifies size and CRC-32, and bounds extraction to 512 MiB. ZIP64, encrypted entries and other compression methods are explicitly unsupported.
- GZIP uses streaming zlib inflate with a 512 MiB output ceiling. XZ, BZIP2, 7z and RAR are detected and rejected with actionable messages; no incompatible archive library is bundled.
- Android SAF writes the same canonical SHA-256 naming. Native saves use the same 64-character identity under files/dsdou/saves/; future P11 AOT caches should use files/dsdou/aot/<sha256>/.
- Existing P10 FNV-1a saves are copied to the SHA-256 path on first load. Legacy files are retained; subsequent flushes write to the canonical path.

### Header and optional-section policy

- Header/logo CRC mismatches, zeroed logos, unusual header-size values, DSi unit codes and declared ROM sizes larger than supplied bytes are diagnostic warnings, not automatic rejection.
- Required ARM9/ARM7 executable offsets, sizes, load ranges and entry points remain strictly bounded. Missing executable bytes are never synthesized.
- Invalid optional FNT/FAT, overlay, banner and debug metadata is disabled or left unavailable with warnings. Malformed NitroROM filesystem tables do not block direct ARM9/ARM7 entry; file and overlay operations remain unavailable for that image.
- Cartridge reads beyond a trimmed image tail return erased 0xFF bytes after a valid in-range seek. Seeking to or beyond EOF remains invalid. Cartridge backing is dynamically sized and capped at 512 MiB.

### Secure Area, KEY1, KEY2 and DSi Modcrypt

- The loader identifies a Secure Area candidate from the ARM9 source range and checks the first eight bytes for the plaintext encryObj ID or BIOS-processed E7FFDEFF marker. An all-zero 0x800-byte Secure Area is recognized as the documented homebrew BIOS-safe bypass only when ARM9 entry is beyond the prefix BIOS overwrites. Other IDs are reported as potentially KEY1-protected, not conclusively encrypted or decrypted automatically.
- KEY2 is a per-session cartridge transfer stream, not a static ciphertext marker in a ROM file. The loader reports that KEY2 transport may be relevant but cannot infer successful negotiation from static bytes.
- DSi unit-code and Modcrypt flag/region metadata are detected and region bounds checked. AES-CTR Modcrypt decryption is not implemented.
- There is no retail KEY1/KEY2 or DSi Modcrypt decryption, no BIOS/key-table bundling, and no bypass that pretends encrypted instructions are plaintext. The supported legal route is to use homebrew or a user-owned image already lawfully decrypted/normalized with tools and keys the user is authorized to use. DSDOU validates structure; it does not provide keys or decrypt retail content.

### Verification and boundaries

- Host tests cover >16 MiB cartridge backing, CRC/logo tolerance, DSi legacy-field fallback, optional metadata fallback, trimmed-tail bus fill, raw/ZIP/GZIP SHA-256 identity, native ZIP/GZIP launch, Secure Area marker classification, DSi Modcrypt metadata, FNV save migration and runFrame instruction progress.
- Android CI builds the arm64 debug APK. It is not a physical Android 10 runtime test or proof of commercial retail compatibility.
- No changes are made to CPU interpreter, GPU renderer, SPU/audio mixer, deterministic scheduler or AOT. P0-P10 framebuffer golden constants and deterministic audio fixtures are unchanged.

## P11 Thumb execution, IPC, and exception diagnostics

The Thumb Format 4 ALU class at `0x4000-0x43FF` implements all sixteen operations, with arithmetic flags and shift edge cases covered by Catch2. The Anguna fault opcode `0x425B` decodes as `NEG r3,r3`. Existing supported Thumb load/store, stack, branch, and high-register forms remain in place.

`interrupts::IpcController` models the two directional 16-word IPC FIFOs and IPCSYNC nibble/IRQ handshake. ARM9 and ARM7 MMIO expose IPCSYNC (`0x04000180`), IPCFIFOCNT (`0x04000184`), IPCFIFOSEND (`0x04000188`), and IPCFIFORECV (`0x04100000`). FIFO status, full/empty error behavior, clear, enable, and IF.16/17/18 edge IRQs are independently tested. This is the homebrew IPC subset, not a claim of complete DS IPC/peripheral emulation.

Unhandled undefined instructions, data/prefetch aborts, invalid accesses, and unsupported SWIs are recorded per CPU and fail-stop at the corresponding exception vector. This prevents the previous branch-to-self vector stub from consuming millions of guest instructions without a visible fault. Handled BIOS HLE SWIs retain their existing behavior.

The display MMIO map now includes MASTER_BRIGHT (`0x0400006C`) and DB_MASTER_BRIGHT (`0x0400106C`), with documented 6-bit channel brightness up/down applied independently after each engine renders. Default mode remains disabled, preserving prior framebuffer hashes.

References: [GBATEK DS IPC](https://mgba-emu.github.io/gbatek/#ds-inter-process-communication-ipc), [GBATEK DS video](https://www.problemkaputt.de/gbatek-ds-video-stuff.htm).


### P11 Anguna CPU startup compatibility follow-up

ARM946E-S CP15 c7,c10,4 (MCR p15,0,Rd,c7,c10,4) is accepted as the documented Drain Write Buffer operation. DSDOU's memory bus commits each guest write synchronously, so this operation is a deterministic synchronization hook; no cache or asynchronous write-buffer state is fabricated.

The ARM9 DSP multiply decode mask is 0x0F900090, which checks the fixed DSP family bits while excluding ordinary ARM data-processing instructions such as conditional MOV with immediate ASR. Catch2 retains the P8 signed-halfword multiply regression family and adds ARM7 conditional MOV/MVN shift coverage.


## P11 completion: ARM abort provenance and Android presentation

The P11 implementation records MemoryBus fault address, access kind (fetch/read/write), error, and the pre-exception instruction PC/opcode before the CPU enters its exception vector. The emulator retains independent ARM9/ARM7 abort-origin snapshots and exposes the origin PC, opcode, access type, fault address, and exception vector in runtime diagnostics. Unhandled faults remain fail-stop; this is diagnostic provenance, not a recovery mechanism.

ARM9 CP15 c6 c0-c7 region base/size registers are implemented as deterministic storage with MCR/MRC readback and reset-to-zero behavior. Writes are masked to bits 31:12, 5:1 and 0 (`0xFFFFF03F`). MPU permission enforcement is intentionally not implemented.

The Android SurfaceView no longer paints an opaque black view background and is configured as a media overlay; the existing RGBA_8888 stride-aware ANativeWindow presentation path is retained. Test Pattern diagnostics report posting evidence, but physical device visibility still requires Android 10 visual validation.

New ROM installation clears per-CPU abort-origin records, last-fault strings and exception-vector snapshots so a restarted session cannot inherit stale diagnostics. Catch2 covers read/write/fetch abort provenance and the ROM-restart diagnostic reset.

P11 implementation commit: [288158ae43bec913bb165069b22db61b869d458a](https://github.com/Junepo9/DSDOU/commit/288158ae43bec913bb165069b22db61b869d458a). Verification: [Actions run #612](https://github.com/Junepo9/DSDOU/actions/runs/50621731153), 4,273 assertions in 239 test cases; Android arm64 APK upload passed. Artifact [17363793190](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17363793190/zip), SHA-256 `2cf53d2ce143f6bc4d4aa1254f290ed2265c6d30d7c165b365b8c7d8f4499676`.

P0-P10 regression suites and framebuffer golden hashes, deterministic scheduler/audio behavior, and the distinct `startImage()` / `start(path)` contracts remain preserved.

## P12 startup compatibility and Android presentation

ARM9 CP15 state now stores the ARM946E-S c2 data/instruction cacheability masks (8 bits each), c3 data write-buffer mask (8 bits), c5 standard and extended data/instruction access-permission registers, and c9 data/instruction cache-lockdown controls. Existing c1 control, c6 protection-region, and c9 TCM-region behavior remains in place. c7 cache operations are accepted only for the documented ARM946E-S selector set; because cache contents are not modeled, maintenance operations are deterministic no-op hooks and the drain-write-buffer operation is synchronous. MPU enforcement and WFI scheduling are not claimed.

The ARM7 and ARM9 MMIO registries both expose IME, IE, and IF at offsets 0x208, 0x210, and 0x214. Byte/halfword/word transfers are accepted at each register base. IE partial writes merge only the addressed low-width bits into the CPU-local value; IF retains write-one-to-clear behavior. The ARM7 regression test executes Thumb opcode 0x801A (STRH r2,[r3]) to IME and verifies that the operation completes without a data abort.

Android keeps the SurfaceView behind its Activity window and uses the platform's normal transparent-region/hole-punch composition. The SurfaceView and parent root backgrounds are transparent; the view does not use on-top or media-overlay z-order, preserving sibling control overlays. SurfaceHolder RGBA_8888 configuration precedes surface callbacks; JNI sets ANativeWindow buffers to 256x384 RGBA_8888 and retains stride-aware copying. Test Pattern pauses guest frame presentation before posting. Diagnostics add the Android view/window properties needed to distinguish a valid native buffer post from a visible composed Surface.

References: [ARM946E-S CP15 register map](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary), [GBATEK NDS interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm), [Android SurfaceView composition](https://developer.android.com/reference/android/view/SurfaceView), [Android NDK ANativeWindow](https://developer.android.com/ndk/reference/group/a-native-window#anativewindow_setbuffersgeometry).


## P13 homebrew CPU startup and BIOS interrupt execution

### Banked stack initialization

The direct-entry homebrew profile starts in Supervisor mode and keeps the existing valid descending-stack top values:

| CPU | Mode | Reset SP | Mapped region |
|---|---|---:|---|
| ARM9 | Supervisor | 0x02400000 | Main RAM end boundary |
| ARM9 | System/User | 0x023FF000 | Main RAM |
| ARM9 | IRQ | 0x023FE000 | Main RAM |
| ARM7 | Supervisor | 0x03810000 | Private WRAM end boundary |
| ARM7 | System/User | 0x0380F000 | Private WRAM |
| ARM7 | IRQ | 0x0380E000 | Private WRAM |

Supervisor SP remains one-past-the-end as expected for a full-descending stack: Thumb PUSH decrements SP before storing. The separate System/User and IRQ banked SPs prevent a mode switch or IRQ handler from inheriting an unmapped/zero stack. P13 tests execute PUSH {r4,r5,r6,lr} in both Supervisor and System modes on ARM9 and ARM7; the synthetic IRQ-handler test pushes/pops on the IRQ bank.

### Abort provenance

Before Data Abort exception entry changes the processor mode and T bit, the interpreter snapshots the origin CPSR and SP alongside the faulting PC/opcode and MemoryBus fault metadata. Diagnostics expose *_ABORT_ORIGIN_CPSR, *_ABORT_ORIGIN_MODE, *_ABORT_ORIGIN_THUMB, and *_ABORT_ORIGIN_SP. This distinguishes the guest's faulting execution state from the post-abort Abort-mode CPSR.

### BIOS SWI and IRQ state machine

Thumb SWI 8bit_Imm and ARM SWI 24bit_Imm enter the same BIOS HLE dispatch path. Implemented wait functions:

- IntrWait (SWI 4) and VBlankIntrWait (SWI 5) use CPU-local BIOS IRQ check flags, clear stale flags/IF when discard is requested, set IME, and wait for the selected BIOS flags.
- Halt (SWI 6) wakes when IE & IF is nonzero; it does not force IME and does not use the IntrWait flag mask.
- A handled HLE SWI returns through the saved SVC state without being classified as an unhandled exception.

IRQ dispatch checks the BIOS handler pointer before fetching the IRQ vector. ARM7's pointer is at 0x0380FFFC; ARM9's pointer is at DTCM+0x3FFC. ARM7 handlers enter ARM state; ARM9 handler pointer bit 0 selects ARM/Thumb. If no handler exists, the HLE stub acknowledges enabled pending IF bits using W1C, ORs those bits into BIOS IRQ check flags, and returns from IRQ. If a handler exists, the CPU executes it on its initialized IRQ stack; IntrWait resumes only after the handler has updated the BIOS check flags. While the guest handler is active in IRQ mode, the wait-state scheduler does not re-enter the same IRQ on every dispatch step.

ARM9 reset DTCM is 0x027C0000 (CP15 reset region value 0x027C001A). The 16 KiB DTCM overlay is routed over the ARM9 main-RAM window at this default base so the BIOS check flags at DTCM+0x3FF8 and handler pointer at DTCM+0x3FFC resolve to DTCM backing storage. Dynamic relocation after guest CP15 DTCM reprogramming is not yet modeled.

### P13 regression coverage and review

P13 adds synthetic Catch2 coverage for:
- ARM9/ARM7 Supervisor and System Thumb PUSH on reset-provided stacks.
- A Thumb PUSH Data Abort at the unmapped address used by the Android report, asserting the original Thumb CPSR and SP.
- ARM9 DTCM BIOS IRQ check/handler pointer backing.
- Thumb SWI 4, 5, and 6 wake semantics.
- ARM7 VBlankIntrWait with no handler (HLE acknowledge/return).
- ARM7 VBlankIntrWait with a guest IRQ handler that uses the IRQ stack, acknowledges IF, sets BIOS check flags, and returns.
- No-handler IRQ no longer traps at the branch-to-self vector.

Adversarial review checked the distinction between IntrWait and Halt, guest-handler re-entry while a wait is pending, mask-zero IntrWait behavior, write-one-to-clear IF, ARM7 versus ARM9 handler instruction state, Thumb/ARM SWI origin, and all stack banks used by these paths. The P5/P6 test cases retain their coverage but now assert correct IRQ acknowledgement/return rather than the former vector trap.

Hardware references: [GBATEK DS memory maps](https://problemkaputt.de/gbatek-ds-memory-maps.htm), [GBATEK DS interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm), [GBATEK BIOS Halt functions](https://problemkaputt.de/gbatek-bios-halt-functions.htm), [ARM7TDMI exception entry](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/entering-an-exception), [ARM7TDMI exception return summary](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/exception-entry-and-exit-summary), and [ARM7TDMI Thumb instruction summary](https://support.arm.com/documentation/ddi0029/g/introduction/instruction-set-summary/thumb-instruction-summary).


## P14 Android UI and guest wait diagnostics

The Android presentation shell arranges the 256×384 dual-screen SurfaceView inside an aspect-fit viewport. Portrait uses a stacked header/viewport/control deck; landscape places the viewport and header beside the transport/input deck. The root uses a dark ambient gradient, translucent rounded panels, subtle borders/elevation, compact ROM and status text, and frame/FPS telemetry. The SurfaceView remains behind the Activity window with normal hole-punch composition and RGBA_8888 buffers; it is not promoted to on-top/media-overlay z-order. Gamepad buttons retain their original touch listeners when visual styling is applied.

The diagnostics modal is scrollable, bottom-aligned, and exposes Copy/Share. Native snapshots include both CPU state lines plus `ARM9_LAST_BAD_SP_CHANGE` and `ARM7_LAST_BAD_SP_CHANGE`, preserving abort-origin, IRQ, display, framebuffer and Surface presentation fields.

BIOS IntrWait/VBlankIntrWait gives the enabled IRQ dispatcher first opportunity to enter an installed guest handler. Only after dispatch has had that opportunity does the wait path evaluate BIOS check flags or enabled pending IF bits. This ordering prevents direct IF wake from skipping an installed handler, while still permitting a wait to resume when IME is clear. The P13 installed ARM7 handler fixture guards this ordering.


## P15 CPU diagnostic history and BIOS wait semantics

Each CPU keeps a 16-entry ring of guest-visible SP changes and a 64-entry ring of executed instructions. The instruction records contain the pre-instruction PC, opcode, mode, SP, and Thumb state. Diagnostics print entries in chronological order, plus the ARM9/ARM7 reset SP and the most recent invalid SP change. Abort/SWI exception-entry bank switching is intentionally excluded from the SP-write ring so the Abort-mode banked SP cannot replace the guest instruction that loaded an invalid stack pointer.

The ARM7 BIOS Halt path uses the documented `IE & IF` wake condition independent of IME and preserves IF on return. IntrWait force-enables IME, waits for its selected BIOS interrupt flags, and acknowledges the selected IF bits using write-one-to-clear semantics. These are distinct BIOS contracts; a synthetic Halt test verifies IE=5, IF=5, IME=0, while a separate IntrWait test verifies IME is enabled and ARM7 resumes.

The trace ring is intentionally bounded and records the most recent 64 instructions, not a complete execution log. The SP-change ring preserves the most recent 16 guest SP writes; `ARM9_LAST_BAD_SP_CHANGE` / `ARM7_LAST_BAD_SP_CHANGE` latch the first invalid guest SP write for the current ROM, and exception-entry SP banking is never recorded as a guest write. The actual Anguna SP origin remains undetermined until the device diagnostic is collected.

## P17 homebrew stack compatibility and DS BIOS SWI behavior

ARM9 images whose CRT stack-literal slot at ARM9 section offset 0x274, 0x278, or 0x27C contains an aligned 0x0B00xxxx pointer receive a narrowly scoped compatibility mapping at 0x0B000000–0x0B0FFFFF. It is backed by a separate 1 MiB RAM region, enabled by the loader before section execution, and does not alias Main RAM or change the defined GBA Slot ROM/RAM windows. The loader emits a compatibility warning; normal images leave this address range unmapped.

The BIOS HLE dispatch remains CPU-aware. DS7 SWI 07 is Sleep (ARM7 only) and currently uses an immediate-return compatibility stub because DS power/lid wake sources are not modeled; DS9 SWI 07 remains unsupported. DS7 SWI 08 is SoundBias (r0 selects bias 0x000 or 0x200; r1 is the delay count per bias step) and writes the ARM7-visible 16-bit SOUNDBIAS register at 0x04000504, preserving its upper six bits. The deterministic HLE applies the final bias immediately and returns `abs(old_bias-new_bias) * r1 * 2` guest scheduler cycles (two Thumb instructions per delay unit, repeated once per bias step) rather than sleeping or modeling each intermediate hardware write. DS9 does not expose SWI 08 and returns Unimplemented. SWI 0D remains Sqrt on both DS7 and DS9. Other unsupported CPU/SWI pairs remain explicit Unimplemented faults.

Implemented common DS7/DS9 entries in this subset are 03 WaitByLoop, 04 IntrWait, 05 VBlankIntrWait, 06 Halt, 09 Div, 0B CpuSet, 0C CpuFastSet, 0D Sqrt, 10 BitUnPack, and 11 LZ77 normal 8-bit decompression. DS7-only SWI 07 Sleep (immediate-return power-state stub) and SWI 08 SoundBias are handled separately. This is an implemented-subset table, not a claim that all BIOS functions are available.


## P18 MMIO width compatibility

The MMIO registry remains strict about alignment, CPU ownership, and registered offsets. Device-specific handlers now split only documented adjacent-register windows into little-endian lanes:

- ARM9 0x04000240–0x04000249: VRAMCNT_A–G, WRAMCNT, VRAMCNT_H/I. 8-bit register state and existing VRAM routing validation are preserved for each lane; word/halfword reads merge bytes.
- ARM7 0x040001C0–0x040001C3: SPICNT and SPIDATA. Busy is read-only and always clear in this immediate-completion model; SPIDATA consumes the low byte of a halfword transfer, with the high byte reserved/zero.
- ARM9 DISPCNT supports halfword and word access; BGxCNT accepts a word spanning adjacent 16-bit BG control registers. EXMEMCNT supports byte/halfword access and an aligned word at 0x04000204, with reserved upper lanes ignored.

These are targeted device handlers, not a global relaxation of MMIO validation. Unregistered registers, invalid alignment, wrong-CPU access, and unsupported access kinds continue to fail or follow their existing explicit unmodeled-access policy. The P18 Catch2 CPU tests reproduce the Anguna faulting instruction forms without Nintendo BIOS, firmware, or commercial ROM data.


## P19 DS BIOS SWI numbering and ARM interworking correction

### NDS BIOS SWI table audit

NDS numbering is not GBA numbering. GBATEK's DS7/DS9 summary distinguishes CPU availability; the currently implemented subset is marked below. Valid entries not yet modeled continue to return explicit `Unimplemented` results.

| NDS SWI | DS7 function | DS9 function | DSDOU status |
|---|---|---|---|
| 00 | SoftReset | SoftReset | Limited / unimplemented |
| 03 | WaitByLoop | WaitByLoop | Implemented |
| 04 | IntrWait | IntrWait | Implemented subset |
| 05 | VBlankIntrWait | VBlankIntrWait | Implemented subset |
| 06 | Halt | Halt | Implemented subset |
| 07 | Sleep | Not available | DS7 immediate-return compatibility stub |
| 08 | SoundBias | Not available | DS7 implemented |
| 09 | Div | Div | Implemented |
| 0B | CpuSet | CpuSet | Implemented |
| 0C | CpuFastSet | CpuFastSet | Implemented |
| 0D | Sqrt | Sqrt | Implemented |
| 0E | GetCRC16 | GetCRC16 | Unimplemented |
| 0F | IsDebugger | IsDebugger | Unimplemented |
| 10 | BitUnPack | BitUnPack | Implemented |
| 11 | LZ77 normal 8-bit output | LZ77 normal 8-bit output | Implemented |
| 12 | LZ77 callback 16-bit output | LZ77 callback 16-bit output | Unimplemented |
| 13 | Huffman callback output | Huffman callback output | Unimplemented |
| 14 | RL normal 8-bit output | RL normal 8-bit output | Unimplemented |
| 15 | RL callback 16-bit output | RL callback 16-bit output | Unimplemented |
| 16 | Invalid | Diff8bitUnFilter | DS9 unimplemented |
| 18 | Invalid | Diff16bitUnFilter | DS9 unimplemented |
| 1A–1D | DS7 sine/pitch/volume/boot-proc helpers | Not available | Unimplemented |
| 1F | CustomHalt | CustomPost | DS7 subset: r2=80h IE/IF Halt; C0h Sleep stub |

SWI 07 must not be called CustomHalt: it is NDS7 Sleep. NDS7 CustomHalt is 1F; NDS9 1F is CustomPost. The P19 SWI 07 stub returns deterministically instead of pausing host/emulated CPUs because lid, power-button, and full DS sleep/wake state are outside the current hardware model. This is a deliberate compatibility ceiling, not a claim of accurate sleep emulation. SWI 06 Halt remains a separate IE & IF wait path. DS7 CustomHalt (SWI 1F) uses the low byte of r2: 80h enters the same IE & IF wait/wake path independent of IME; C0h is the Sleep mode and currently returns immediately because sleep wake sources are not modeled. Reserved modes fail closed. NDS9 SWI 1F is CustomPost and remains unsupported. GBATEK lists DS7 SWIs 01, 02, 0A, 16–19, and 1E as invalid; DS9 lists 01, 02, 07, 08, 0A, 17, and 19–1E as invalid. DS7/DS9 invalid-number behavior is not generalized into fake success; unsupported functions remain explicit faults.

### ARMv5TE / ARMv4T interworking

ARM9 is ARM946E-S / ARMv5TE. ARM-state `BLX Rm` sets LR to the caller's next ARM instruction address (`PC+4`) with bit 0 clear, and branches according to target bit 0. A Thumb `PUSH {LR}` stores that full 32-bit LR. Thumb `POP {PC}` on ARMv5TE performs an interworking branch: the loaded value's bit 0 becomes CPSR.T, then the target is aligned for the selected instruction set. The interpreter now sets the ARM9 T bit from the popped value before aligning/writing PC. This makes an even saved LR return to ARM state rather than continuing to decode ARM caller bytes as Thumb.

ARM7 is ARM7TDMI / ARMv4T. Thumb `POP {PC}` on ARMv4T does not perform interworking; bit 0 is ignored and execution remains Thumb. The interpreter therefore applies the T-bit update only to ARM9. `BX` and ARM9 `BLX` continue to use their existing target-bit interworking behavior.

The synthetic regression starts at ARM PC 0x0200013C with `BLX r3`, targets Thumb code at 0x0201C1B0, pushes LR to compatibility RAM 0x0B003CFC, then pops PC. It asserts the saved word is exactly 0x02000140, the return PC is exactly 0x02000140 with CPSR.T clear, and the ARM caller instruction at that address executes. A separate ARM7 test verifies ARMv4T POP-PC leaves T set.


## Current milestone: P25 Slot-2 no-cartridge polling fast-forward

P25 moves the compatibility shortcut from the backward Thumb BEQ to the immediately preceding successful LDRH. The ARM9 hook now runs after the guest has actually read the no-cartridge value, and no longer depends on the BEQ's StepStatus or a post-branch PC comparison. It requires ARM9 Thumb state, a successful `0x880B` LDRH, `r0=1`, `r2>1`, `r3=0xFE08`, and an address in the GBA Slot-2 ROM window `0x08000000–0x09FFFFFF`.

The complete six-halfword loop is re-read and validated, including the forward timeout BEQ target and backward polling BEQ target. After the observed failed read, setting `r2=1` allows the guest to perform the final TST, return to the loop, decrement to zero, compare, and take the original timeout exit. Each subsequent entry is independently optimized. The bus response remains unchanged, no flashcart-ready state is fabricated, and no scheduler/peripheral time is changed for unrelated code. The GBA Slot SRAM window is not included because its open-bus behavior is not the `0xFE08` ROM signature.

Synthetic coverage includes the SuperCard SD input (`0x09800000`), CF LBA1 (`0x09060000`), and CF status (`0x099C0000`) with a counter matching the device trace. P25 host verification: 4994 Catch2 assertions in 286 cases, seed 2171650596; Android arm64 debug APK build passed in Actions run #732. Physical Anguna display initialization remains unverified until the Android 10 retest.


## P26: Anguna Slot-2 poll branch validation and diagnostics

P26 corrects the final P25 predicate mismatch. Anguna's loop uses a conditional forward exit `BEQ D017` (target = loop start + 0x36), whereas P25 required the branch target to equal loop start + 0x0C. The post-LDRH hook now validates the full six-halfword loop and accepts a forward conditional exit in the bounded range `[loopStart+0x0C, loopStart+0x1000]`, while requiring the backward `BEQ D0F9` to target the exact loop start. It still requires ARM9 Thumb, a real `LDRH r3,[r1]` from `0x08000000–0x09FFFFFF`, `r0=1`, `r2>1`, and the observed `0xFE08` open-bus value. It sets `r2=1` and lets the guest execute its final timeout iteration. No cartridge-ready value is synthesized and no peripheral/scheduler time is advanced for unrelated code.

The bounded rejection diagnostic identifies the first failed predicate (step status, Thumb state, PC advance, r0 mask, timeout counter, open-bus value, unreadable loop, each opcode, exit target, or back-edge target), plus PC/opcode/next-PC, r0-r3, raw LR and LR with bit 0 cleared, and candidate opcodes. LR is not a match condition; it is logged in both forms to make Thumb interworking explicit. The fast-forward record also includes raw/aligned LR. The path is evaluated on every matching LDRH, not just the first probe.

The regression suite covers the SuperCard SD address `0x09800000`, CF LBA1 `0x09060000`, CF status `0x099C0000`, Anguna's `D017` exit branch, high-RAM loop PC `0x02010F60`, odd LR `0x02010F55`, and a malformed non-forward exit branch that must produce `reason=exit_branch_not_forward`. The forward-branch fixture explicitly extends the ARM9 loaded section through its branch destination.

SoundBias HLE timing remains unchanged. The `r1` delay loop is repeated for each one-unit SOUNDBIAS increment/decrement; each delay unit consists of the BIOS Thumb decrement/branch loop. Thus `abs(oldBias-target) * r1 * 2` guest scheduler cycles is the correct deterministic approximation. For `r1=0x400` and a 512-step ramp, this is 1,048,576 cycles, not 2,048. Reducing the count to one delay loop would not model the BIOS routine.

CI #736: host suite passed with seed 43180655 and 5007 assertions in 288 cases; Android arm64 APK build/upload passed. APK artifact 17786177664; ZIP SHA-256 `143c1dd0dd2dda9cc59d15697f50188d9efa835a9e4b9edee76a586df2ed1f17`; extracted APK SHA-256 `5ad1f4f9857ddc5b15ad0cd44b04289b6d502b021031ac5bb6a35d3a87ff857c`. Physical Anguna display initialization is not yet verified.


## P27: SuperCard Slot-2 count-up timeout validation

The P26 countdown-only fast-forward rejected Anguna's second polling loop because r0 contains a count limit rather than the value 1. P27 recognizes two validated loop shapes at the post-LDRH point. Countdown uses `SUBS r2,#1` / `CMP r2,#0` / conditional forward exit / `LDRH r3,[r1]` / `TST r3,r0` / exact backward BEQ. Count-up uses `ADD r2,#1` / `CMP r2,r0` / conditional forward exit / `LDRH r3,[r1]` / `TST r3,Rm` / exact backward BEQ. The TST encoding is decoded to identify any low-register mask source; fast-forward occurs only when the real `0xFE08` value AND that register is zero, meaning the loop would continue polling. The count-up limit must be >1 and current r2 below r0. The hook sets r2=r0-1, allowing the guest's next ADD/CMP to take the original timeout exit. Countdown still sets r2=1.

Both patterns retain the common forward-branch range and exact back-edge checks, preserve the actual open-bus read, and run for every matching LDRH with no one-shot latch. Diagnostics retain rejection reasons and register context, while successful records include pattern, address, open-bus value, loop PC, mask register/value, raw/aligned LR, and skipped iteration count. Synthetic coverage checks SD command `0x09800000`, CF LBA1 `0x09060000`, and CF status `0x099C0000` for both loop shapes.

CI #741: host and Android arm64 jobs passed; raw Catch2 seed 4202625802, 5037 assertions in 289 cases. APK artifact 17858541198; ZIP SHA-256 `9c34b15d555fee6955c398fda4766e43f8ffd01744027eb5f6450127f396de1b`; extracted APK SHA-256 `7469c0a871f3fe32d5af1d5ec8b6540547a38c347bd6da8b505419078fad91c4`. Physical Anguna display initialization remains unverified; no visible-frame or playability claim is made.
