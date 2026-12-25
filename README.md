# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project with a Kotlin Android shell and a portable C++17 core.

## Current milestone and status

**P28 — Android runtime performance and DSi homebrew memory/MMIO compatibility.** P27 device validation established that Anguna boots and renders its production logos and tiled backgrounds; the observed device rate was approximately 4 FPS, so P28 removes per-instruction diagnostic string/ring work from normal Android execution and runs frames continuously on a dedicated worker instead of submitting one frame per Choreographer/vsync callback. The FPS meter now uses monotonic elapsed time with first-sample initialization and non-negative clamping. Periodic diagnostic file writes are removed; opening Diagnostics explicitly enables CPU trace capture and writes the on-demand snapshot. The verified Slot-2 no-cartridge shortcut remains active but its candidate check is restricted to the two observed LDRH sites.

P28 also adds byte/halfword/word IPCSYNC access for ARM7 and ARM9 while retaining the existing 8/16/32-bit IE/IME/IF map; selectable 16 MiB DSi main RAM when the TWL unit code or high main-RAM load range identifies a DSi-style image, when high ARM9 CRT stack literals are present, or when ARM9 moves SP into the 16 MiB window during the first 4 KiB of startup; and basic ARM9 CP15 c9 TCM address aliases driven by the programmed region registers. Standard DS images continue to use the legacy 4 MiB main-RAM mirror semantics. Abort diagnostics now include the faulting address, access width, and ARM9 r0 context, and reset profiles initialize the Abort/Undefined banked stacks. The software renderer avoids geometry-engine work when the selected display path does not consume 3D and uses a raw framebuffer pixel pointer in its inner loop.

**P27 baseline:** commit `d9b598e0f8b5d5425bd5b300a6a7efcabf7503e2`, CI #742, 5,037 assertions / 289 tests, APK artifact 17857389620. P28 final code/test HEAD `18e00fcd104fc264b9aab481d5f4dc2a22a4a14f` was verified by CI #752: 5,109 assertions / 296 test cases, 296/296 CTest targets, and Android arm64 APK build passed. The `dsdou-debug-apk` artifact is ID `17862317651`; its artifact ZIP SHA-256 is `cc3438bae4f6d53213eb41551eda1fab93c41aea26b960d13a7325f298793909`. A physical Android 10 retest is still required: the code change targets the 4 FPS bottleneck but does not establish a measured 30 FPS result, and `derelict.nds` has not yet been classified from its actual header or validated on-device. DSi Modcrypt, full TWL hardware, complete ARM946 MPU protection semantics, and cycle-accurate TCM behavior remain unsupported.

P10 builds on the P9 graphics foundation and turns the existing Android shell into a basic homebrew runtime. The supported cartridge path remains limited to user-supplied, legally authorized images with valid NDS headers. Encrypted retail Key1/Secure Area access is explicitly unsupported. P0–P9 remain closed and are not reopened by this milestone. DSDOU is not a retail-game compatibility claim.

## P24 SuperCard no-cartridge polling and ARM7 SoundBias continuation

P24 recognizes only a verified six-instruction Thumb timeout loop that repeatedly reads an unpopulated GBA Slot-2 register. It confirms the real `0xFE08` open-bus value already returned by the guest LDRH, verifies the exact SUBS/CMP/BEQ/LDRH/TST/BEQ instruction sequence in guest RAM, and fast-forwards the remaining counter iterations while leaving the final timeout state (`r2=0`) and open-bus data unchanged. It covers the SuperCard SD command port `0x09800000` and the documented SuperCard CF LBA1 register `0x09060000`; it does not emulate a connected flashcart or assert a ready/present bit. The bounded `ARM9_SLOT2_NO_CART_FAST_FORWARD` diagnostic records the register, observed value, loop PC, and skipped iteration count. The shortcut skips guest time for this pure no-device timeout; it does not alter scheduler or peripheral time for any other code. Other loops, changed instructions, other read values, and real device responses are not optimized.

P24 also corrects NDS7 SoundBias SWI 0x08 delay accounting: the delay parameter uses the same units as SWI 0x03, which accounts two ARM7 cycles per unit. The HLE now charges two cycles per SoundBias step, and diagnostics record the SWI input, bias before/after, guest-cycle charge, post-SWI PC, and the first instruction executed after the delay (`ARM7_SOUND_BIAS_RESUME`). A synthetic long-delay test verifies that the next Thumb instruction (`BX LR`) executes on the following frame rather than leaving ARM7 stranded at the post-SWI PC.

P24 synthetic Catch2 tests cover both SuperCard no-cartridge probe addresses and ARM7 SoundBias continuation. The no-cartridge fast path skips only the verified countdown loop; it preserves the real open-bus value and the guest timeout result. No GBA Slot-2 device emulation is claimed.

Research: [GBATEK DS Slot-2 open bus](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), [devkitPro libgba SuperCard SD driver](https://github.com/devkitPro/libgba/blob/master/src/disc_io/io_scsd.c), [SuperCard SD/CF register map](https://w.atwiki.jp/hikipuro/pages/63.html), and [libnds SoundBias SWI declaration](https://github.com/devkitPro/libnds/blob/master/include/nds/bios.h).

**Verification:** [CI #726](https://github.com/Junepo9/DSDOU/actions/runs/51603719644) passed both host Catch2 and Android arm64 APK jobs. Raw host summary: `All tests passed (4987 assertions in 285 test cases)`. APK artifact: `dsdou-debug-apk`, ID `17776180290`, 2,878,780 bytes, SHA-256 `8e33a93df3c9b401dd0a97ce9a6783ae9204d2223887bf85acf71b3716b858cf`, expires 2027-01-07. This debug APK is for physical-device validation; CI does not prove Anguna renders visible frames on the Android 10 phone.

**Next Android 10 retest:** export `ARM7_SOUND_BIAS` and `ARM7_SOUND_BIAS_RESUME` (expect the resume record to show the Thumb `BX LR` opcode and its next PC), ARM7 PC/CPSR/mode/Thumb/halted, `ARM9_SLOT2_NO_CART_FAST_FORWARD` records (address, open-bus value, loop PC, skipped iterations), `ARM9_POLL_TRACE` with LR/SP, `EXMEMCNT`, ARM9/ARM7 IE/IME/IF, CARD_CMD/CARD_DATA errors, DISPCNT_A/B, MASTER_BRIGHT_A/B, BG0CNT_A, VRAMCNT_A–I, nonblack counts, and framebuffer hash. A changed framebuffer hash and non-default display registers are required before claiming visible game frames.

## P23 libnds IRQ trampoline and Anguna Slot-2 poll diagnostics

P23 fixes the ARM7 IRQ return path used by the libnds dispatcher. The dispatcher restores SPSR_irq and ends with `MOV PC,LR` without the S bit because that returns to the BIOS IRQ trampoline; the BIOS trampoline performs the final exception return. DSDOU previously entered the registered handler directly but omitted that final BIOS step. The HLE dispatch boundary now recognizes the handler's return to its saved IRQ continuation and completes the architectural IRQ return (restore CPSR from SPSR_irq and apply the IRQ LR adjustment). Ordinary `MOV PC,LR` instructions are unchanged. Handlers that perform their own exception return remain supported.

A new ARM7 synthetic integration test boots in System/Thumb mode, runs the libnds-style epilogue (including its temporary switch to System mode), and proves that execution resumes in the original Thumb caller after VBlankIntrWait. A continuation marker after the SWI catches a return that remains in ARM/IRQ state. The test also checks the handler marker and confirms that the guest did not enter the low SWI vector.

The ARM9 poll at `0x02010F60–0x02010F9C` now records a bounded instruction/register trace including PC, opcode, CPSR, r0-r3, r12, SP, and LR. Diagnostics also report EXMEMCNT. The IRQ return path records `ARM7_LAST_IRQ_RETURN` (pre-return PC/CPSR, LR_irq/SPSR_irq, restored PC/CPSR, mode, and T bit) so a device capture can prove that the BIOS trampoline restored System/Thumb state. A synthetic Thumb loop test confirms that the documented no-cartridge value at `0x09800000` (`0xFE08` in the default 10-cycle mode) does not abort and that the countdown timeout branch exits. The poll's caller and return address must be examined before changing its hardware response.

The Slot-2 open-bus implementation is intentionally unchanged: GBATEK describes the 10-cycle no-cartridge value as `(address / 2) OR 0xFE08` (or similar garbage). Forcing bit 0 high would invent a device response. The P23 device trace is intended to distinguish an expected flashcart probe/timeout from an incorrect pointer or repeated caller invocation.

P23 research: [ARM7TDMI exception return](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/leaving-an-exception), [GBATEK ARM CPU exceptions](https://problemkaputt.de/gbatek-arm-cpu-exceptions.htm), [GBATEK DS GBA Slot open bus](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), and [BlocksDS/libnds interruptDispatcher.s](https://github.com/blocksds/libnds/blob/master/source/common/interruptDispatcher.s).

**Verification:** [CI #722](https://github.com/Junepo9/DSDOU/actions/runs/51560128604) passed both host Catch2 and Android arm64 APK jobs. Raw host summary: `All tests passed (4963 assertions in 283 test cases)`. APK artifact: `dsdou-debug-apk`, ID `17757177584`, archive SHA-256 `8a9074b0f0a0bf2e3af5654be114965afc0172326d86409ec6d1ebdf3376c812`, expires 2027-01-07. This is a debug APK for physical-device validation; CI does not prove Anguna renders visible frames on the Android 10 phone.

**Next Android 10 retest:** install the artifact, import the same Anguna homebrew ROM, run through the first VBlank/IRQ sequence, then export diagnostics. Check `ARM7_LAST_IRQ_ENTRY`, `ARM7_LAST_IRQ_RETURN` (expect `mode_after=0x1F thumb_after=1`), ARM7 PC/CPSR/mode/Thumb/halted, `ARM9_POLL_TRACE` including LR/SP, `EXMEMCNT`, `ARM9_WAIT_LOOP_REGS`, `ARM9_WAIT_LOOP_READ`, both CPUs' IE/IME/IF, CARD_CMD/CARD_DATA errors, DISPCNT_A/B, MASTER_BRIGHT_A/B, BG0CNT_A, VRAMCNT_A–I, nonblack counts, and framebuffer hash. If the IRQ return is correct but the Slot-2 routine times out repeatedly, include the full poll trace so its LR and stack can identify the caller. The game is not yet declared playable.

## P22 BIOS wait-SWI IRQ return and Anguna polling diagnostics

P22 fixes the HLE wait-SWI exception-state bug found in the Android 10 Anguna trace. For BIOS wait operations (IntrWait 0x04, VBlankIntrWait 0x05, Halt 0x06, and the waiting CustomHalt 0x1F mode), the emulator now restores the SWI caller's saved CPSR and post-SWI PC before yielding. A VBlank/IRQ is therefore entered from the caller's actual mode (System/Thumb for the Anguna path), not from the SVC vector at 0x08. The wait wake path no longer attempts a second SVC return. Sleep 0x07 remains an immediate HLE return; normal SWI exception entry/return semantics are unchanged.

IRQ diagnostics now record the interrupted PC/CPSR and the newly banked LR_irq/SPSR_irq separately for ARM9 and ARM7. ARM9 diagnostics additionally capture r0-r3 at the reported wait-loop entry (0x02010F60) and the actual halfword returned by the LDRH at 0x02010F66, without issuing an extra potentially side-effectful MMIO read. The address and value are evidence for identifying the polled device register; no DISPSTAT, KEYINPUT, SPI, or IPC behavior is guessed or changed without that evidence.

Synthetic Catch2 integration tests execute Thumb VBlankIntrWait on both ARM7 and ARM9 from System mode, install an IRQ handler, verify the saved IRQ state/return address, and confirm execution resumes after the SWI. Existing Halt, CustomHalt, Sleep, IRQ, scheduler, framebuffer, and audio determinism tests remain in the suite.

P22 references: [GBATEK ARM CPU exceptions](https://problemkaputt.de/gbatek-arm-cpu-exceptions.htm) and [libnds interruptDispatcher.s](https://github.com/blocksds/libnds/blob/master/source/common/interruptDispatcher.s).

P22 verification:
- Test-first commits: `3669233ea3087e0f32ec8742d27c571da8440f32`, `e8e67686ec72b2409b72dda9b12e280f63d519be`, and `a9b848e6c139cbd2a95e6c87304a7a308a657f4b`.
- Implementation commit: `eff7fec232305c45dc3b723fc9a30efcb66eef2a`.
- GitHub Actions [run #718](https://github.com/Junepo9/DSDOU/actions/runs/51306396029): host core tests and Android arm64 APK build passed.
- Raw Catch2 summary: `All tests passed (4928 assertions in 281 test cases)`.
- Android artifact: `dsdou-debug-apk`, ID `17650817175`, archive SHA-256 `712e69f8a064d5f675c492fdefb9a9e9b08d923cbdf9ed83f35dc5535d51fe1a` (expires 2027-01-06).
- Physical Android 10 Anguna retest is still pending. The CI APK and synthetic integration tests do not establish actual title-screen rendering or playability.

## P21 Slot-2 open bus and homebrew secure reads

P21 models the unpopulated GBA Slot-2 bus without aborting CPU accesses. EXMEMCNT bit 7 selects the CPU that sees the slot. The selected CPU receives the documented ROM/SRAM open-bus pattern and the deselected CPU reads zero; byte, halfword and word writes are accepted and ignored. This covers common Slot-2 probes, including the SuperCard CF 16-bit LBA1 access at 0x09060000, without pretending a CompactFlash device is connected.

P21 also allows CARD_CMD 0x20 SECURE_READ on homebrew images whose Secure Area is not potentially KEY1-protected and which do not advertise DSi Modcrypt. The command returns raw bytes from the normalized ROM at the requested 4 KiB block, respects ROMCTRL transfer length and returns erased FFh bytes beyond EOF. Command bytes may precede ROMCTRL: even a one-byte 0x20 command is zero-padded and dispatched when ROMCTRL starts. For ROMCTRL-first transfers, the start request is latched once and the full eight-byte CARD_CMD is staged before dispatch; the previous transfer's start state is never reused by a later command. Successful reads clear the protocol error and keep emulation running. Potentially encrypted retail KEY1/KEY2 and DSi Modcrypt remain unsupported.

References: GBATEK [DS memory control / GBA Slot](https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm), GBATEK [DS cartridge protocol](https://problemkaputt.de/gbatek-ds-cartridge-protocol.htm), [libnds card.h](https://github.com/devkitPro/libnds/blob/master/include/nds/card.h), and [SuperCard CF Slot-2 LBA1 register map](https://git.godzil.net/dspico/pico-loader/commit/6a97b677a7b21c92612537e910ed3eb69031dc13?files=arm9%2Fsource).

P21 verification:
- Implementation commit: `1e19328ba91a3c6339f6875a4f51631be0290792`.
- GitHub Actions [run #713](https://github.com/Junepo9/DSDOU/actions/runs/51277272792): host and Android arm64 jobs green.
- Raw Catch2 summary: `All tests passed (4910 assertions in 279 test cases)`.
- Android artifact: `dsdou-debug-apk`, ID `17638478287`, archive SHA-256 `bb329bebfdb996c42d39f0ee378323f20b86acf3674b87ce4ce7dfc09427ae13` (expires 2027-01-06).
- CI builds the Android APK; physical Android 10 Anguna behavior and visible SurfaceView frames remain unverified pending device retest.

No Slot-2 physical hardware, Nintendo BIOS, firmware, keys, or commercial ROM data is bundled. Android CI builds the arm64 APK; physical Android 10 Anguna execution and visible SurfaceView frames still require device retesting.

## P10 Android runtime

### ROM import and user interface

- Pick ROM uses Android Storage Access Framework `ACTION_OPEN_DOCUMENT` for user-supplied `.nds` files.
- The app copies the selected document to app-private `files/dsdou/roms/<sha256>.nds` using a bounded stream (maximum 512 MiB), a temporary file, and a final rename. Native code reads the app-owned copy; no persistent provider URI grant is retained.
- The main screen provides Pick ROM, Start, Pause/Resume, Stop, and visible status/error text. Invalid headers, missing required sections, unsupported cartridge access, and file I/O errors are surfaced to the user. A failed file-based start leaves the core stopped.
- A successful ROM selection leaves the previous machine paused until Start is pressed. Cancelling the picker resumes a machine that was previously running.

### Rendering, input and audio

- The Android SurfaceView presents a 256×384 RGBA8888 buffer: the top 256×192 screen first, followed vertically by the bottom 256×192 screen.
- Touch input maps to the bottom screen. On-screen controls cover D-pad, A/B/X/Y/L/R/Start/Select; hardware keyboard/gamepad mappings are also supported.
- A single worker executor serializes ROM import, native start/frame/pause/resume/stop/shutdown. Only one frame is in flight at a time. JNI input updates are atomic snapshots applied by the emulation thread; input is not sent through JNI every frame.
- SurfaceHolder callbacks attach/detach ANativeWindow under the native presentation mutex. Pause stops frame scheduling and flushes saves; Resume continues the loaded machine; Stop flushes and prevents resume. Backgrounding pauses the core, and returning resumes only if it had been running.
- AAudio opens after a successful ROM start, closes on pause/stop/shutdown and failed start/frame execution, and restarts on resume. Ring underruns output silence and sustained underruns are logged. AAudio errors are serviced away from the realtime callback. If audio is unavailable, emulation continues silently with a visible warning.

### SRAM/Flash/EEPROM persistence

- Kotlin configures the native app-private save directory: `files/dsdou/saves/`.
- Existing P7 save-profile detection and metadata are retained. Save files are keyed by the native 64-bit FNV-1a hash of the ROM bytes and stored as `files/dsdou/saves/<16-lowercase-hex-rom-hash>.sav`, with a companion metadata file.
- Saves flush on pause, stop, shutdown, ROM replacement, and every 300 completed frames (approximately five seconds at 60 Hz). Replacement uses a temporary file and rename. A periodic flush is synchronous on the emulation worker and can cause a brief frame-time spike.
- Synthetic Catch2 coverage verifies valid file-based homebrew start, invalid file-start failure, pause/resume, ROM-hash-keyed SRAM save creation, save-flush error reporting, and the P10 lifecycle smoke. `nativeSmokeTestCore()` includes the same lifecycle smoke and is reachable through JNI.

### Physical-device validation

<badge color="warning">Not yet performed</badge>

The host suite and Android arm64 APK build are CI-verified. No physical Android 10 phone has been operated by ChatGPT, so ROM picker behavior, SurfaceView presentation, real touch feel, AAudio playback, pause/resume under device lifecycle, and real app-private save persistence remain **unverified** until the user runs the checklist below.

**Install from the CI artifact (phone-only path):**

1. Open [P10 CI run #554](https://github.com/Junepo9/DSDOU/actions/runs/50504431289).
2. In the Artifacts section, download `dsdou-debug-apk` (ZIP; 14-day retention) and extract `app-debug.apk`.
3. Install the APK on the Android 10+ arm64 phone and open DSDOU. Android may ask you to allow installation from the browser or file manager you used.
4. Alternatively, from a host with Android SDK/NDK, Gradle 8.9, ADB, and USB debugging enabled, run:

~~~bash
bash scripts/install-device.sh
~~~

The script builds the debug APK, runs `adb install -r`, launches `com.dsdou`, and captures `DSDOU` / `AndroidRuntime` logcat output under `build/device/`. Set `ANDROID_SERIAL` if more than one device is attached.

**Manual test checklist:**

1. Open DSDOU and use Pick ROM to select a lawful, user-supplied homebrew `.nds` image. Confirm the selected filename/status appears.
2. Press Start. Confirm the top and bottom screens appear vertically and the app remains responsive.
3. Touch the lower screen. Test D-pad, A/B/X/Y/L/R/Start/Select. If available, test a physical gamepad.
4. Confirm audio opens, or that the app reports silent operation without crashing if AAudio is unavailable.
5. Press Pause and verify the image stops advancing. Press Resume and verify it continues. Press Stop and verify the stopped status.
6. Background/foreground the app and, if practical, recreate the Surface. Check that no stale-surface or JNI/native crashes occur.
7. Use a homebrew ROM that actually writes a supported save type. Pause or stop, then inspect the app-private save directory from an authorized ADB host:

~~~bash
adb shell run-as com.dsdou ls -la files/dsdou/saves
~~~

Confirm a matching `.sav` file appears. A ROM that never writes save data is not a valid persistence test.
8. Review the captured log for DSDOU errors and AndroidRuntime exceptions. Send the observations and log excerpt for follow-up fixes.

The repository's synthetic Catch2/JNI smoke fixture is test data, not a downloadable ROM and not a substitute for a user-supplied homebrew image.

## P16 ARM9 literal pool and ARM7 BIOS wait continuation

P16 addresses two device-trace findings without changing the CPU interpreter's PC-relative LDR implementation, ROM section-copy path, scheduler, audio timing, rendering, or save behavior.

- ARM9 diagnostics now compare the words at 0x02000274, 0x02000278, and 0x0200027C against the cartridge backing at the source file offsets computed from the parsed ARM9 romOffset and loadAddress. Each ARM9_STACK_LITERAL[n] line includes the loaded address, source file offset, source ROM word, RAM word, and match flag. For an ARM9 section at file offset 0x200 loaded at 0x02000000, those source offsets are 0x474, 0x478, and 0x47C.
- Synthetic ARM9 coverage loads 0x023FE000, 0x023FF000, and 0x023FD000 through the same PC-relative ARM LDR SP encodings seen in the device trace, switches the corresponding banked modes, enters Thumb code, and verifies PUSH {r4,r5,r6,lr} writes the expected words to mapped main RAM without Abort.
- The ARM7 BIOS wait path still enables IME for IntrWait/VBlankIntrWait, polls the BIOS IRQ check word, and acknowledges selected IF flags. After a guest IRQ handler has acknowledged its flags, updated the BIOS check word, and switched directly to System/User mode with CPSR, the wait path now resumes at that handler's current continuation PC rather than attempting an invalid Supervisor-mode SWI return. Normal Supervisor-mode SWI returns retain the existing return path.
- Halt semantics are unchanged: it wakes from enabled IE & IF independently of IME and does not clear IF itself. Existing P0–P15 tests remain in the host suite.

## P17 ARM9 homebrew stack compatibility and ARM7 SoundBias

Anguna's source ROM and loaded RAM both contain 0x0B003E00/0x0B003F00/0x0B003D00. The DS hardware map does not define 0x0B000000 as ordinary RAM; P17 therefore adds a non-hardware compatibility window only when one of the CRT stack-bank literal slots at ARM9 section offsets 0x274, 0x278, or 0x27C contains an aligned 0x0B00xxxx pointer. The window has a separate 1 MiB backing and does not alias Main RAM or alter the standard GBA Slot ROM/RAM mapping. Android logs and diagnostics identify when this mapping is active.

The diagnostic snapshot also includes SOUNDBIAS readback, ARM9 compatibility-stack enablement, Engine A/B BG0–BG3 control words, and VRAMCNT A–I so the retest can show whether execution proceeds from the main ARM9 PUSH into display/VRAM initialization. The register reads follow the DS I/O map: VRAMCNT_A–G at 0x04000240–0x04000246, WRAMCNT at 0x04000247, then VRAMCNT_H/I at 0x04000248/0x04000249.

### P17 BIOS compatibility details

- DS7 SWI 08 is SoundBias: r0 selects 0x000 or 0x200, r1 supplies the deterministic delay count per bias step, and the HLE updates ARM7-visible SOUNDBIAS at 0x04000504 while preserving its upper six bits. The compatibility model applies the final value immediately and accounts for `abs(old_bias-new_bias) * r1` guest scheduler cycles; it does not emulate per-step hardware writes or host sleeps.
- SWI 0D remains Sqrt on DS7 and DS9. DS9 SWI 08 is explicitly Unimplemented; unsupported CPU/SWI combinations remain fail-closed.
- The synthetic P17 stack test verifies Thumb PUSH/POP to separate 0x0B000000 compatibility RAM. Scheduler event order, audio generation, framebuffer golden hashes, and `startImage`/`start(path)` semantics remain unchanged.

## P11 runtime diagnostics and presentation test

P11 adds a phone-accessible diagnostic snapshot for Android 10 devices where ADB is unavailable. The Diagnostics panel and Copy / Share action expose the latest snapshot; the app refreshes it approximately every 60 completed frames and stores it at `files/dsdou/diag.txt`. Native logs use `DSDOU` and `DSDOU/ROM`.

The snapshot reports emulated frame/scheduler progress, top and bottom framebuffer non-black pixel counts, corner pixels and a deterministic framebuffer hash; Surface attachment and dimensions; ANativeWindow lock/post counters; ARM9/ARM7 PC, CPSR, mode, Thumb state, instruction count, halt/wait state; persistent last fault PC/opcode; DISPCNT, force-blank and MASTER_BRIGHT; per-CPU IRQ IE/IME/IF/pending masks; canonical ROM SHA-256 and executable entry/load/ROM offsets. IPC FIFO/SYNC are explicitly marked not modeled by this core.

After 120 completed frames with black framebuffer planes, the snapshot emits a stall summary covering force blank, halted/waiting CPUs, last fault, or a generic all-black framebuffer condition. Presentation summaries distinguish a missing Surface, failed lock, failed post, and successful lock/post.

The **Test Pattern** control draws colored top-screen bars and a checkerboard bottom screen through the same ANativeWindow lock/copy/unlock-and-post helper used by normal frame presentation. It tests Android Surface presentation independently of ROM execution; it does not alter emulated CPU, GPU, scheduler, audio or AOT state.

The diagnostic UI is observational. It does not add IPC emulation or alter the guest execution model. A visible Test Pattern confirms the Android presentation path, not that Anguna's CPU/BIOS/graphics initialization is complete.

## P9 implementation

P9 extends the P6 dual-engine display foundation with affine BG composition, windows, OBJ transforms/windows, color effects, and a clean-room 3D geometry/rendering subset. It remains a research emulator, not a retail-game compatibility claim.

### 2D composition

- Engine A and Engine B implement affine BG2/BG3 matrix/reference handling, extended affine tile/bitmap subsets, independent palettes/VRAM routing, and identity affine power-on defaults.
- WIN0/WIN1, outside-window masks, normal OBJ-window masks, window effect masks, BG mosaic, affine OBJ inverse transforms, double-size bounds, and normal 1D OBJ mapping are covered by synthetic tests.
- BG-to-BG alpha blending and brightness effects are implemented. Normal OBJ can be a BLDCNT first target for alpha/brightness when its underlying BG/backdrop is the selected second target. Semi-transparent OBJ retains forced first-target alpha behavior.
- A known parity gap remains: a BG first target cannot yet blend against an OBJ as its next-lower second target. A unified BG/OBJ priority compositor is deferred. Affine OBJ-window, 2D OBJ tile mapping, bitmap OBJ, and display capture are not implemented.

### 3D geometry and rendering

- ARM9 geometry FIFO supports packed command bytes, command parameter counts, a bounded queue, matrix modes/operations/stacks, vertex/primitive assembly, viewport mapping, culling, and a depth-tested software rasterizer.
- Supported texture formats: A3I5, A5I3, and direct-color 16-bit texels with alpha handling. Synthetic tests cover palette index zero, texture alpha, direct-color transparency, and unmapped texture-palette slots.
- Engine A BG0 can composite the 3D framebuffer with the 2D display path. The 3D engine is a subset, not a complete Nitro rendering engine.

### Synthetic integration and framebuffer fixtures

The synthetic P9 homebrew smoke loads a hand-built NDS image, configures Engine A affine BGs/mosaic/WIN0, configures Engine B BG0 independently, submits a 3D triangle through the ARM9 FIFO, and verifies both 256×192 screens. The same function is exercised by Catch2 and `nativeSmokeTestCore()` through JNI.

Fixed FNV-1a framebuffer fixtures cover:

| Path | Expected hash |
|---|---:|
| Affine BG | `0x965073faa3688383` |
| WIN0 | `0x7feeef8720240383` |
| BG alpha blend | `0xc677a3fb67d6c383` |
| A3I5 textured quad | `0x3453941dfc50a3ca` |
| Synthetic integration top screen | `0x21b3461340d95458` |
| Synthetic integration bottom screen | `0xab2bfd62024d8383` |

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

P6 provides independent VRAM bank backing/routing, the dual-engine 2D renderer foundation, VBlank/HBlank/VCOUNT interrupts, and keypad/touch input. P9 adds the affine BG, window, OBJ, blending, and 3D subsets described above. The renderer outputs separate 256×192 top and bottom ARGB8888 framebuffers presented as a vertically stacked 256×384 Android surface. See [docs/architecture.md](docs/architecture.md) for the exact implemented coverage and known limitations.

## CI evidence

**P10 verification:** [GitHub Actions run #554](https://github.com/Junepo9/DSDOU/actions/runs/50504431289) — **success** on documentation/plan commit `482d3ce6a8e3033dd3b8d0ba22c409a75d5eecaa`. Both host core tests and Android arm64 APK build passed; the run uploaded the `dsdou-debug-apk` artifact.

Raw Catch2 output:

~~~text
RNG seed: 4207540540
All tests passed (3780 assertions in 209 test cases)
~~~

The audited implementation itself passed in [run #552](https://github.com/Junepo9/DSDOU/actions/runs/50503895545) on commit `69430851ffe365cb28098013a6e6ad93cd9bcb46`, with the same 3,780 assertions / 209 test cases and Android arm64 APK success.

**P9 verification:** [GitHub Actions run #533](https://github.com/Junepo9/DSDOU/actions/runs/50495571739) — **success** on implementation commit `02797fc663cac6bc7e22278d51723b5c39f06f17`. Both host core tests and the Android arm64 APK build passed.

Raw Catch2 output:

~~~text
RNG seed: 1405355023
All tests passed (3737 assertions in 202 test cases)
~~~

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

## P10 implementation commit anchors

- **Native lifecycle/error contract:** [pause/resume, failed-start stop/error, periodic save flush](https://github.com/Junepo9/DSDOU/commit/a751031d6c32f09a1eadb3168f39dde0de13a93d).
- **JNI/AAudio lifecycle:** [pause/resume/error/audio status and atomic input snapshot](https://github.com/Junepo9/DSDOU/commit/231b3597b8bc55f39126f7d2c9a421e52724cabe).
- **Android SAF/runtime UI:** [ROM picker, private ROM copy, controls and SurfaceView](https://github.com/Junepo9/DSDOU/commit/dd76305411bffc5b2968c7359c4802e640d33d78).
- **P10 lifecycle/save integration:** [nativeSmokeTestCore lifecycle wiring](https://github.com/Junepo9/DSDOU/commit/64ca4f3c1dfdc979d526f0681d3b48e6d2df3735); tests include [valid file start](https://github.com/Junepo9/DSDOU/commit/8c611894a6be66c839252b3c03be13304054c44c) and [save flush failure](https://github.com/Junepo9/DSDOU/commit/9d2c225574c88a342e95fc5e8b413fb556502425).
- **AAudio diagnostics:** [stream errors and ring underruns](https://github.com/Junepo9/DSDOU/commit/171b50e5b73d3f8bcd7dcf258296435e8b5bbf1c).
- **Device scripts/docs:** [verification script, install script, device checklist and artifact upload](https://github.com/Junepo9/DSDOU/commit/a90e71d06138e7de0cb60f00e5cad78b114086a4).
- **Manual audit fixes:** [ROM replacement lifecycle, save warnings and audio shutdown](https://github.com/Junepo9/DSDOU/commit/69430851ffe365cb28098013a6e6ad93cd9bcb46).
- **Architecture and audit plan:** [P10 architecture checkpoint](https://github.com/Junepo9/DSDOU/commit/31118d364731e564eabb1713fdc9a494ced96c9d), [final pre-README plan update](https://github.com/Junepo9/DSDOU/commit/482d3ce6a8e3033dd3b8d0ba22c409a75d5eecaa).

P10 implementation SHA: `69430851ffe365cb28098013a6e6ad93cd9bcb46`.
P10 architecture SHA: `31118d364731e564eabb1713fdc9a494ced96c9d`.
P10 verification-script SHA: `69430851ffe365cb28098013a6e6ad93cd9bcb46`.
P10 install-device script SHA: `a90e71d06138e7de0cb60f00e5cad78b114086a4`.

## P9 implementation commit anchors

- **CI recovery/efficiency:** [per-ref concurrency and cancellation](https://github.com/Junepo9/DSDOU/commit/55145732ce5be6a5ca9eda11cc4c19bcc3524005).
- **Framebuffer fixtures and architecture reconciliation:** [fixed affine/window/blend/A3I5/integration hashes](https://github.com/Junepo9/DSDOU/commit/bfbd44a2203d321b11a9b6f24ffd08c3ed8aaa0e).
- **OBJ composition and window priority:** [normal OBJ first-target alpha/brightness and WIN0 priority tests](https://github.com/Junepo9/DSDOU/commit/6b8b6afa1bd0beaea19ce230d9810c0f075a8990).
- **Texture and FIFO edge coverage:** [A5I3/direct-color/palette edges](https://github.com/Junepo9/DSDOU/commit/3a80153b0953ee1cb3678ea960a9c0dd1fa12d35), [incomplete FIFO/padding drain](https://github.com/Junepo9/DSDOU/commit/02797fc663cac6bc7e22278d51723b5c39f06f17).

P9 implementation, architecture documentation, and verification-script SHA: `02797fc663cac6bc7e22278d51723b5c39f06f17`.

## P8 implementation commit anchors

- **ARM/Thumb ISA and exceptions:** [user-bank LDM/STM and SPSR return](https://github.com/Junepo9/DSDOU/commit/2bdc22660d41545c676d1ea659dc082594142f27), [ARMv5TE DSP multiply](https://github.com/Junepo9/DSDOU/commit/e371d72e4c87ce3cd2faf5c7501ba7133380e5b5), [abort/SWI routing](https://github.com/Junepo9/DSDOU/commit/83db77ba29010b1832ed3aada713c2a1126b1e36), [LDR-PC interworking](https://github.com/Junepo9/DSDOU/commit/d5c8d0d31fce2b628d5180c691f23cda593afeff).
- **BIOS and cartridge runtime:** [LZ77 HLE](https://github.com/Junepo9/DSDOU/commit/868e44d147b09a0b91f6cc036eebd9fc385dfa01), [ARM7 overlays](https://github.com/Junepo9/DSDOU/commit/c4fbe6329f1f74d1f9c61f172d9bf88fea191570), [card DMA](https://github.com/Junepo9/DSDOU/commit/1c16a21d81c8b8780c27044fbda142f5b2b1bb9e), [save-profile detection](https://github.com/Junepo9/DSDOU/commit/c41d0e3dca8a07ec2a29d4207d2820684788a319), [integration smoke](https://github.com/Junepo9/DSDOU/commit/8ef962e28e957996fdab47d857698c3127f34fb6).
- **CP15 correctness:** [unsupported selectors trap as Undefined](https://github.com/Junepo9/DSDOU/commit/977a778f03056edd4bd1038f801b0b3f709b2803), [ARM946 cache-maintenance whitelist](https://github.com/Junepo9/DSDOU/commit/91ed3555042b8120542409ff5d0872b02a24f75d).

P8 implementation SHA: `91ed3555042b8120542409ff5d0872b02a24f75d`; architecture documentation SHA: `e55941fd324ef3ec63ce6c3ff2018c69334a139a`.

## Architecture and verification

- [Architecture notes](docs/architecture.md)
- [P10 verification script](scripts/verify-p10.sh)
- [Physical-device install/logcat script](scripts/install-device.sh)
- [P10 implementation plan](docs/superpowers/plans/2026-12-19-p10-android-runtime-plan.md)
- [P10 design spec](docs/superpowers/specs/2026-12-19-p10-android-runtime-design.md)
- [P9 verification script](scripts/verify-p9.sh)
- [P8 verification script](scripts/verify-p8.sh)
- [P7 verification script](scripts/verify-p7.sh)
- [P6 verification script](scripts/verify-p6.sh)
- [Repository](https://github.com/Junepo9/DSDOU)

Run the current combined P10 verification script with Android SDK, NDK 27.0.12077973, CMake 3.22.1, and Gradle 8.9 installed:

~~~sh
bash scripts/verify-p10.sh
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

## Deferred beyond P10

- Unified BG/OBJ priority compositor for BG-first-target blending against an OBJ second target; affine OBJ windows; remaining 2D OBJ tile mapping, bitmap OBJ and display capture.
- Remaining 3D effects (fog, toon shading, shadows, edge marking), complete polygon clipping, perspective-correct textures, remaining texture/palette formats, and FIFO backpressure/timing.
- Remaining CPU/CP15/BIOS/cartridge/audio subsets, including full ARM946E-S/ARM7TDMI conformance, complete BIOS HLE, retail card sequencing, ADPCM/PSG/noise/capture.
- AOT backend, save states, performance/thermal optimization, wireless, and retail KEY1/KEY2.
- Physical Android device runtime/performance validation remains pending until the checklist above is run and results are reported.

## Legal policy

No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, encryption keys, or copied Nintendo/emulator code are bundled or distributed. BIOS behavior is clean-room HLE and contains no Nintendo BIOS code. Use only homebrew images and other material you are authorized to use. Do not share or distribute copyrighted dumps. DSDOU is not affiliated with Nintendo. Test fixtures are synthetic hand-encoded programs and data. The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works.


## ROM compatibility hotfix — implemented with explicit retail limits

The compatibility layer is implemented in core/rom, core/loader, core/p7 and the Android SAF importer. It does not add branches to the CPU interpreter, GPU renderer, SPU/audio mixer, deterministic scheduler or AOT infrastructure.

### Supported import and normalization

- Raw NDS, ZIP and GZIP are detected by magic bytes, independent of filename extension. Native Emulator::start(path) and Android SAF import both accept ZIP/GZIP inputs.
- ZIP import chooses the largest structurally valid .nds entry, supports Stored and Deflate compression, verifies extracted size and CRC-32, and enforces a 512 MiB extraction limit. ZIP64, encrypted ZIP entries and other compression methods are not supported.
- GZIP is decompressed with bounded zlib streaming. XZ, BZIP2, 7z and RAR are detected and produce explicit messages; no archive decoder with incompatible licensing is bundled.
- Normalized NDS bytes are named files/dsdou/roms/<64-lowercase-hex-sha256>.nds. Raw, ZIP and GZIP representations of the same NDS bytes have the same tested SHA-256 identity.
- Native saves use the same SHA-256 under files/dsdou/saves/<sha256>.sav. Existing P10 FNV-1a save and metadata files are copied forward to the SHA-256 path on first load; legacy files are retained. Future P11 AOT identity should use files/dsdou/aot/<sha256>/.

### Header, optional sections and cartridge reads

- Cartridge backing scales to the supplied ROM length up to a 512 MiB cap; the old 16 MiB limit is removed.
- Bad/zeroed logo data, header CRC-16 mismatches, unusual header-size values and DSi unit codes are tolerated with diagnostics. Supplied bytes—not a larger declared ROM size—are authoritative for bounds.
- Required ARM9/ARM7 executable offsets, sizes, load ranges and entry points remain enforced. Missing executable payload bytes are not synthesized.
- Malformed optional FNT/FAT, overlay, banner and debug metadata is disabled or left unavailable with warnings. A malformed NitroROM filesystem table does not block direct ARM9/ARM7 entry.
- Reads beyond a trimmed image tail return erased 0xFF bytes after a valid seek. Seeking to or beyond EOF remains invalid. Overdumped trailing bytes are accepted when required executable bounds remain valid.

### Secure Area and encryption boundary

- Secure Area presence and the first-eight-byte ID are classified as plaintext encryObj, BIOS-processed E7FFDEFF, zero-filled homebrew bypass, or unknown/potentially KEY1-protected.
- The zero-filled BIOS-safe bypass is recognized only when the first 0x800 bytes are zero and the ARM9 entry is beyond that prefix. The loader does not claim to decrypt it.
- KEY2 is a per-session cartridge transport stream; a static ROM file cannot prove successful KEY2 negotiation. The loader reports when that transport may be relevant.
- DSi Modcrypt flags and region bounds are detected. AES-CTR Modcrypt decryption is not implemented. Retail KEY1/KEY2 and DSi encrypted execution are not claimed as supported.
- No Nintendo BIOS, firmware, proprietary key tables, commercial ROMs, or Nintendo assets are bundled. The legal route for protected content is to use an image the user is authorized to use and has already lawfully decrypted/normalized with authorized tools and keys.

### Verification evidence

The implementation commit was verified by [GitHub Actions run #579](https://github.com/Junepo9/DSDOU/actions/runs/50515101388) on commit d0f30a1e36811acef0bd5b3f93ddee4ef24c14a6.

Raw Catch2 reporter output:

```
RNG seed: 1767180172
All tests passed (3858 assertions in 217 test cases)
```

The same run passed the Android arm64 debug APK build and uploaded artifact [dsdou-debug-apk (artifact 17320159656)](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17320159656/zip). Artifact SHA-256: 0f84d22f20e91f705665137b60f91d6a027cb1c04a93851e316b28c3475af75a.

Key hotfix commits:
- Native archive and SHA-256 implementation: [67df67e](https://github.com/Junepo9/DSDOU/commit/67df67ed04f1ccd255dbdda2b9160a3bd0f3e38b)
- Save-directory lifecycle preservation and Secure Area bypass classification: [d0f30a1](https://github.com/Junepo9/DSDOU/commit/d0f30a1e36811acef0bd5b3f93ddee4ef24c14a6)
- Regression-first archive/identity/encryption fixtures: [5e43899](https://github.com/Junepo9/DSDOU/commit/5e43899cea12d5628153ee079000aabd3d4d9d9d)

### Android 10 retest

1. Download the dsdou-debug-apk artifact ZIP from the Actions run above and extract app-debug.apk.
2. Install it on an Android 10+ arm64 device with USB debugging enabled: adb install -r app-debug.apk.
3. Launch DSDOU and select a lawful homebrew .nds, .zip or .gz with Pick ROM. Confirm the import succeeds and the app starts.
4. Test an archive whose filename ends in .nds to verify magic-byte detection is independent of extension.
5. Verify both DS screens, input, run/pause/resume/stop, and a supported SRAM/Flash/EEPROM save. Restart and confirm the save persists under the SHA-256 filename.
6. Capture native diagnostics with adb logcat -s DSDOU/ROM DSDOU AndroidRuntime. Report any device-only failure; CI is not a substitute for physical-device validation.

Run the host compatibility checks with bash scripts/verify-rom-compat.sh --static-only, or run its host build and tests without arguments. The combined project verification remains bash scripts/verify-p10.sh.


## P11 CPU, IPC, and diagnostics slice

- Complete Thumb Format 4 register ALU coverage (AND/EOR/LSL/LSR/ASR/ADC/SBC/ROR/TST/NEG/CMP/CMN/ORR/MUL/BIC/MVN), including arithmetic carry/overflow edge tests and the Anguna `0x425B` NEG regression.
- Model ARM9/ARM7 IPCSYNC, IPCFIFOCNT, IPCFIFOSEND, and IPCFIFORECV: 16-word directional FIFOs, flags, W1C error state, sync nibble exchange, and IF.16/17/18 edge-triggered IRQs.
- Unhandled Undefined/Abort/unsupported SWI conditions now fail-stop the affected CPU at its exception vector instead of spinning silently; diagnostics preserve separate ARM9/ARM7 last-fault text and vector addresses.
- MASTER_BRIGHT and DB_MASTER_BRIGHT are readable/writable and applied independently to each output plane. Diagnostics read the documented 16-bit registers.
- These changes do not add retail BIOS, encryption, IPC beyond the documented subset, or retail compatibility claims.


## P11 completion and verification

P11 is implemented on commit [288158a](https://github.com/Junepo9/DSDOU/commit/288158ae43bec913bb165069b22db61b869d458a). It adds the Android SurfaceView composition adjustment, ARM9 CP15 c6 region-register storage/readback, and per-CPU bus-abort origin diagnostics. Abort records and last-fault strings are reset when a new ROM image is successfully installed. The implementation remains fail-stop on unhandled CPU exceptions and does not add MPU permission enforcement.

Final implementation verification: [GitHub Actions run #612](https://github.com/Junepo9/DSDOU/actions/runs/50621731153), on commit `288158ae43bec913bb165069b22db61b869d458a`.

Raw Catch2 output:

```
RNG seed: 3904444239
All tests passed (4273 assertions in 239 test cases)
```

The same run passed the Android arm64 debug APK build and uploaded [dsdou-debug-apk (artifact 17363793190)](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17363793190/zip). Artifact SHA-256: `2cf53d2ce143f6bc4d4aa1254f290ed2265c6d30d7c165b365b8c7d8f4499676`.

P11 diagnostics include `ARM9_ABORT_ORIGIN_PC`, `ARM9_ABORT_ORIGIN_OPCODE`, `ARM9_ABORT_ACCESS_TYPE`, `ARM9_ABORT_ADDRESS`, `ARM9_ABORT_EXCEPTION_VECTOR`, and the matching ARM7 fields. The Android app persists the diagnostic snapshot to `files/dsdou/diag.txt` and exposes copy/share diagnostics. Physical Android 10 visual verification remains a device-side check; successful ANativeWindow lock/post counters alone do not prove that the frame is visible.

P0-P10 regression coverage remains in the host suite. Existing framebuffer golden hashes, deterministic scheduler/audio tests, and `startImage()` versus `start(path)` behavior were preserved. No Nintendo BIOS, firmware, proprietary keys, commercial ROMs, or Nintendo assets are bundled.

## P12 implementation: ARM946E-S startup and Android 10 presentation

P12 addresses three Android 10 Anguna blockers without reopening P0–P11:

- ARM9 CP15 startup: c2 cacheability bits, c3 data write-buffer control, c5 standard/extended access-permission register storage, c9 cache-lockdown storage, and the existing c1/c6/c9 TCM selectors. c7 supports the documented ARM946E-S cache maintenance, instruction prefetch, and drain-write-buffer encodings as deterministic no-op/synchronous hooks. Cache contents and MPU permission enforcement remain unmodeled.
- ARM7 interrupt MMIO: IME (0x04000208), IE (0x04000210), and IF (0x04000214) accept byte, halfword, and word accesses on each CPU's own register view. Partial IE writes preserve untouched bits; IF remains write-one-to-acknowledge. The regression suite executes the observed Thumb STRH opcode 0x801A against ARM7 IME and checks that no Data Abort occurs.
- Android SurfaceView: the surface remains behind the Activity window with normal hole-punch composition so controls can remain above it. SurfaceView and root backgrounds are transparent; RGBA_8888 is set before the callback/surface lifecycle. Test Pattern pauses active emulation before posting so the next guest frame cannot immediately overwrite the pattern. The diagnostics panel and exported snapshot include Android view visibility, attachment, alpha, dimensions, z-order, surface validity, parent/decor backgrounds, and composition mode.

ARM946E-S reference selectors: [CP15 register map](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary), [c2 cache configuration](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-2--cache-configuration-registers), [c3 write-buffer control](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-3--write-buffer-control-register), [c5 access permissions](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-5--access-permission-registers), [c6 protection regions](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-6--protection-region-base-and-size-registers), [c7 cache operations](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-7--cache-operations-register), [c9 cache lockdown](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-9--cache-lockdown-registers), and [c9 TCM regions](https://support.arm.com/documentation/ddi0201/d/programmer-s-model/cp15-register-map-summary/register-9--tightly-coupled-memory-region-registers).

NDS interrupt semantics: [GBATEK DS Interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm). Android composition and buffer references: [SurfaceView](https://developer.android.com/reference/android/view/SurfaceView) and [ANativeWindow](https://developer.android.com/ndk/reference/group/a-native-window#anativewindow_setbuffersgeometry).

P12 merged-code verification: [main Actions run #627](https://github.com/Junepo9/DSDOU/actions/runs/50627636096) on commit 268af155397cd77d03574aaaa74540666224153c completed successfully (host core tests and Android arm64 APK build/upload). Raw Catch2 output: `RNG seed: 2128975241`; `All tests passed (4366 assertions in 243 test cases)`. Host command: `ctest --test-dir build/host --output-on-failure`. Code-verification APK artifact: `17366721587`; extracted `app-debug.apk` SHA-256: `ad4519d240d0a31ee64bead3f0f4f0042d76e34ea54faa4ee391f86840c360f7`. A final main-head CI run verifies this evidence update as well.


## P13 homebrew startup, Thumb BIOS SWIs, and IRQ handling

P13 fixes the next Android 10 Anguna startup blockers without reopening P0–P12:

- ARM9 reset profile: Supervisor SP remains at the valid descending-stack boundary 0x02400000; System/User SP is initialized to 0x023FF000; IRQ SP is initialized to 0x023FE000.
- ARM7 reset profile: Supervisor SP remains at 0x03810000; System/User SP is initialized to 0x0380F000; IRQ SP is initialized to 0x0380E000. All three stack banks are inside mapped ARM9 main RAM or ARM7 private WRAM.
- Thumb PUSH {r4,r5,r6,lr} (0xB570) is covered for both CPUs in Supervisor and System mode. Abort provenance now records the pre-exception CPSR, processor mode, Thumb bit, and SP, in addition to PC/opcode/access/address/vector. The observed 0x0B003CF0 write address is not treated as proof that the loader's Supervisor SP is wrong; the exported origin SP identifies which bank the guest was actually using.
- Thumb SWI 0xDF04 (IntrWait), 0xDF05 (VBlankIntrWait), and 0xDF06 (Halt) use the same BIOS HLE dispatcher as ARM SWIs. A handled HLE SWI is no longer recorded as an unhandled SWI/Exception fault.
- BIOS IntrWait/VBlankIntrWait use BIOS IRQ check flags, set IME as required, and resume after an interrupt handler updates those flags. Halt is separate: it wakes on IE & IF without requiring IME. IF is acknowledged with write-one-to-clear semantics.
- IRQ dispatch uses the ARM7 handler pointer at 0x0380FFFC and the ARM9 DTCM handler pointer at DTCM+0x3FFC; BIOS IRQ check flags are at 0x0380FFF8 and DTCM+0x3FF8. If a guest handler is installed, DSDOU enters IRQ mode and executes it (ARM7 handlers in ARM state; ARM9 handler pointer bit 0 selects Thumb). If no handler is installed, the HLE stub acknowledges enabled pending IF bits, updates BIOS check flags, and returns instead of executing the unmapped branch-to-self vector at 0x18.
- The reset profile's default ARM9 DTCM base is 0x027C0000; the DTCM overlay is mapped over the main-RAM window for BIOS IRQ metadata. Dynamic guest relocation of DTCM through later CP15 writes remains outside this P13 change.
- P5/P6 smoke expectations were corrected to assert that a no-handler IRQ is acknowledged and the CPU resumes in its original mode, rather than treating the former IRQ-vector trap as success. The P5/P6 test cases and framebuffer assertions remain in place.

### P13 verification

Implementation commit: [61c9372103cabab8b80f691be68b89edc58d0cd2](https://github.com/Junepo9/DSDOU/commit/61c9372103cabab8b80f691be68b89edc58d0cd2).

CI verification: [GitHub Actions run #638](https://github.com/Junepo9/DSDOU/actions/runs/50632637670), host and Android arm64 jobs passed.

Raw Catch2 output:

    RNG seed: 4235638640
    All tests passed (4463 assertions in 250 test cases)

APK artifact: [dsdou-debug-apk (artifact 17369225579)](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17369225579/zip). Extracted app-debug.apk SHA-256: 7dcd85dd4d83a7dcbf3d5c875b1d6b7d9f9df4f8187a267f8c65e0d2d8a4b1e7.

Physical Android 10 validation remains pending. Install the P13 APK, verify Test Pattern first, then load the lawful Anguna homebrew image and export files/dsdou/diag.txt. Do not infer physical-screen success from host tests or APK build success.

Hardware references: [GBATEK DS memory maps](https://problemkaputt.de/gbatek-ds-memory-maps.htm), [GBATEK DS interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm), [GBATEK BIOS Halt/IntrWait functions](https://problemkaputt.de/gbatek-bios-halt-functions.htm), [ARM7TDMI exception entry](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/entering-an-exception), [ARM7TDMI exception return summary](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/exception-entry-and-exit-summary), and [ARM7TDMI Thumb instruction summary](https://support.arm.com/documentation/ddi0029/g/introduction/instruction-set-summary/thumb-instruction-summary).


## P14 Android 10 compatibility diagnostics and glass UI

P14 retains the behind-window-hole-punch SurfaceView composition and 256×384 RGBA_8888 native presentation path. The Android shell now uses a dark ambient-gradient layout with translucent rounded panels, a compact ROM/status header, frame/FPS telemetry, an aspect-fit dual-screen viewport, floating touch-control deck, and a compact transport area. Portrait and landscape use different panel arrangements; the viewport keeps the combined-screen 2:3 aspect ratio rather than stretching the SurfaceView. Button styling leaves the existing D-pad and game-button touch handlers installed.

The diagnostics panel is a scrollable bottom-aligned modal with Copy and Share actions. Its exported text remains at `files/dsdou/diag.txt` and includes ARM9/ARM7 PC, CPSR, mode, Thumb state, instruction/wait state, `ARM9_LAST_BAD_SP_CHANGE`, `ARM7_LAST_BAD_SP_CHANGE`, `ARM9_ABORT_ORIGIN_*`, `ARM7_ABORT_ORIGIN_*`, IRQ IE/IME/IF, display registers, nonblack pixel counts, and framebuffer hash.

BIOS IntrWait/VBlankIntrWait dispatches an enabled interrupt handler before considering a direct IE&IF wake. This avoids bypassing an installed guest IRQ handler, while still allowing pending enabled IF bits to wake a wait when IME is clear. Regression coverage is provided by the existing P10 diagnostics snapshot assertion and P13 installed-handler/VBlank wait fixtures.

The visual treatment uses platform-native translucent surfaces and gradients; it does not depend on Android 12+ RenderEffect blur, preserving the Android 10/API 29 minimum. Surface composition, input, AAudio, SAF import, and save lifecycle remain intact.


### P14 Android 10 retest

1. Install the `dsdou-debug-apk` artifact from the final P14 Actions run on the Android 10 arm64 phone.
2. Launch DSDOU, use Pick ROM to import the lawful Anguna homebrew image, and verify the ROM name and READY status in the header.
3. Tap Start. Confirm the vertically stacked screens preserve their aspect ratio and that the frame/FPS indicator advances.
4. Tap DIAG and use Copy or Share. Include `ARM9_LAST_BAD_SP_CHANGE`, `ARM7_LAST_BAD_SP_CHANGE`, all `ARM9_ABORT_ORIGIN_*` fields, `ARM7 waiting` / `wait_mask`, ARM7 IRQ `IE` / `IME` / `IF`, `DISPCNT_A`, `MASTER_BRIGHT_A`, `top_nonblack`, and `framebuffer_hash` in the report.
5. Verify the D-pad, A/B/X/Y, L/R, Select/Start, and bottom-screen touch input; then test Pause, Resume, Stop, Test Pattern, and Copy/Share diagnostics.
6. Report whether both emulated screens are visibly rendered. A green CI build and successful Surface lock/post counters do not establish physical display visibility.


### P15 CPU/BIOS diagnostics

- The loader's ARM9 homebrew reset SP is recorded separately from guest SP writes.
- Each CPU retains the last 16 guest-visible SP changes and the last 64 executed instructions (PC, opcode, pre-instruction mode, SP, and Thumb state). Both rings are included in the diagnostics text and exported `diag.txt`.
- Exception-entry banked-SP changes are excluded from the guest SP-change ring. A bad guest SP event remains visible as `ARM9_LAST_BAD_SP_CHANGE` / `ARM7_LAST_BAD_SP_CHANGE` and is not overwritten by Abort-mode stack selection.
- ARM7 Halt wakes on `IE & IF` regardless of IME; Halt does not acknowledge IF. IntrWait sets IME and acknowledges the selected interrupt through the BIOS wait flags and IF W1C path.
- Synthetic Catch2 cases cover an ARM9 LDR-to-SP followed by an aborting PUSH, ARM7 Halt with IE=5/IF=5/IME=0, and ARM7 IntrWait with the same enabled interrupt mask.

**Important:** The synthetic SP test verifies that the diagnostic identifies the guest instruction which loads an invalid SP. It does not establish which instruction in the user's Anguna image loads `0x0B003D00`; the next device trace is required before changing loader, CPU, or memory-map behavior.


## P18 MMIO width compatibility

P18 adds lane-aware 8/16/32-bit access to the ARM9 VRAMCNT_A–I / WRAMCNT window. Aligned halfword and word accesses are decomposed into little-endian byte lanes, so a word at 0x04000240 updates VRAMCNT_A–D and a word at 0x04000244 updates VRAMCNT_E–G plus WRAMCNT. Reads merge the addressed lanes; reserved lanes read as zero and ignore writes. Each VRAMCNT lane still passes through the existing bank-routing validation and state update.

ARM7 SPICNT/SPIDATA now accept byte, halfword, and aligned word accesses. SPICNT Busy always reads zero (ready); writable configuration bits are preserved and reserved bits are masked. A SPIDATA halfword transfer consumes only its low byte, completes immediately in the deterministic touchscreen stub, clears Busy, and reads back the received byte in the low lane. The upper data lane reads zero.

The common ARM9 display registry also accepts halfword access to DISPCNT and word access spanning adjacent BGxCNT registers. EXMEMCNT is modeled as a 16-bit value with byte/halfword/word access at its aligned base; a word write affects its low halfword and reserved upper lanes are ignored. These are width-compatibility shims, not claims of full hardware timing or complete I/O coverage.

Synthetic Catch2 regressions execute the observed ARM9 Thumb STR r2,[r3] at 0x04000240 and ARM7 Thumb SPICNT poll / SPIDATA STRH sequence at 0x037FA7C4, then verify lane readback and no Data Abort. Existing P0–P17 behavior, deterministic scheduler/audio behavior, framebuffer fixtures, and legal boundaries remain regression requirements.


## P19 ARM7 Sleep SWI and ARM9 POP-PC interworking

P19 corrects two device-trace blockers while preserving P0–P18. GBATEK's Nintendo DS numbering is distinct from GBA numbering: NDS7 SWI 07 is Sleep (ARM7 only), not CustomHalt; NDS7 CustomHalt is SWI 1F, while NDS9 SWI 1F is CustomPost. SWI 07 now returns through the saved SVC state on ARM7 in ARM and Thumb callers. The current deterministic Sleep compatibility behavior is an immediate return because the emulator does not yet model DS lid/power-state transitions or sleep wake sources. ARM9 rejects this ARM7-only SWI explicitly. SWI 08 remains ARM7-only SoundBias; SWI 09 is Div; SWI 0B CpuSet; SWI 0C CpuFastSet; SWI 0D Sqrt; SWI 10 BitUnPack; SWI 11 LZ77 normal 8-bit decompression. NDS7 SWI 1F CustomHalt is also modeled: r2 low byte 0x80 waits on IE & IF (IME is irrelevant), 0xC0 uses the same immediate-return Sleep compatibility stub, and reserved modes remain unsupported. NDS9 SWI 1F is CustomPost and remains unsupported. Other documented but unimplemented NDS SWIs remain explicit Unimplemented results.

The ARM9 interpreter now applies ARMv5TE interworking semantics when Thumb POP {PC} loads the return address: bit 0 selects the new T state before the PC is aligned. ARMv5TE Thumb POP can therefore return from Thumb code to an ARM caller when the saved LR is even. ARM7 is ARMv4T; its Thumb POP {PC} intentionally remains in Thumb state and ignores bit 0 for state selection. ARM BLX register already writes LR=PC+4 for an ARM caller and branches according to target bit 0; P19 synthetic tests verify BLX r3 at 0x0200013C -> Thumb PUSH {LR}/POP {PC} on the separate 0x0B000000 compatibility stack -> exact ARM return at 0x02000140. The test also executes the ARM caller instruction to catch accidental Thumb decoding.

P19 tests cover ARM and Thumb SWI 07 dispatch, DS7/DS9 availability, ARM9 full-width compatibility-stack LR storage, ARMv5TE POP-PC interworking, and ARMv4T POP-PC state retention. No Nintendo BIOS, firmware, commercial ROM, or copyrighted code is included.

## P20 cartridge MMIO access-width compatibility

P20 fixes the Anguna ARM9 Thumb byte-store Data Abort at CARD_CMD 0x040001A8. Both ARM9 and ARM7 cartridge MMIO registries now accept aligned 8-, 16-, and 32-bit accesses across AUXSPI (0x040001A0–0x040001A3), ROMCTRL (0x040001A4–0x040001A7), and the eight-byte CARD_CMD buffer (0x040001A8–0x040001AF). Partial writes merge into staged byte lanes. The complete eight-byte CARD_CMD is retained until both it and the ROMCTRL start bit are present, supporting either order—including libnds's command-bytes-first, ROMCTRL-start-second sequence. Unsupported command payloads no longer turn a valid register write into a CPU Data Abort; they remain unsupported protocol commands and do not trigger cartridge DMA.

CARD_DATA at 0x04100010 accepts byte, halfword, and word reads. Partial reads consume selected byte lanes from a latched 32-bit transfer word; an inactive or exhausted transfer returns 0xFFFFFFFF rather than faulting. Writes to this read-oriented port are accepted as deterministic no-ops. The existing 32-bit command/data path and per-CPU IPC FIFO routing are preserved.

Synthetic Catch2 coverage executes Thumb STRB/STRH/STR to CARD_CMD and checks byte/halfword/word access to ROMCTRL, AUXSPI, CARD_CMD, and CARD_DATA. CI run #706 verified 4,799 assertions in 274 test cases, including command-before-ROMCTRL dispatch, unsupported-command handling without Data Abort, both CPU cartridge buses, the ARM7 IRQ epilogue and pre-vector diagnostic regression, and built the Android arm64 debug APK. This is build verification, not a physical Android 10 Anguna retest. The ARM7 IRQ-mode loop at PC 0x0000000C remains open; P20 preserves the exact instruction/LR/SPSR and pre-vector trace when a CPU branches into a low exception vector. Diagnostics also report staged CARD_CMD bytes, ROMCTRL start state, dispatch state, and the last command/data protocol error, so the next device capture can distinguish an unsupported command from an IRQ return defect. No Nintendo BIOS, firmware, commercial ROM, or copyrighted code is included.


## P25 Slot-2 no-cartridge probe fast-forward at the read boundary

P25 moves the no-cartridge timeout shortcut to the instruction boundary immediately after ARM9 executes the real Thumb `LDRH r3,[r1]`. The prior P24 hook waited until the following backward `BEQ` and required a particular interpreter branch status and post-branch PC. That dependency made the optimization fragile against the actual guest control-flow path. The new hook instead observes the value already returned to the guest and only considers the verified loop when `r3=0xFE08`, `r0=1`, `r2>1`, and `r1` lies in the GBA Slot-2 ROM window (`0x08000000–0x09FFFFFF`).

Before changing the counter, the implementation rereads and verifies all six Thumb halfwords: `SUBS r2,#1`, `CMP r2,#0`, `BEQ exit`, `LDRH r3,[r1]`, `TST r3,r0`, and the backward `BEQ loop`. Both branch targets are checked. It then sets `r2=1`; the guest executes the final TST/back-edge/decrement/compare/exit sequence and observes the original timeout completion with `r2=0`. Every later entry is eligible independently; there is no one-shot latch. The optimization does not modify the read value, fabricate a present/ready bit, or alter scheduler/peripheral timing for unrelated guest code. GBA Slot SRAM at `0x0A000000–0x0AFFFFFF` is intentionally excluded because its no-cartridge open-bus behavior differs from the ROM-window `0xFE08` pattern.

The supported address range includes the SuperCard SD input `0x09800000`, CF LBA1 `0x09060000`, and CF status `0x099C0000`. Synthetic Catch2 coverage retains the P24 SD/CF probes and adds a P25 CF-status-window probe using the Anguna-like counter `r2=0x000724B0`; it checks the post-LDRH diagnostic, `468142` skipped iterations, and the guest timeout marker.

P25 implementation: [c89df0330e90efd5e38e8b561b33ed5ee35b9a3d](https://github.com/Junepo9/DSDOU/commit/c89df0330e90efd5e38e8b561b33ed5ee35b9a3d), with the Thumb back-edge target correction in [8c9c7cfdf79e54a2357cdf1fdde813b8b4e19989](https://github.com/Junepo9/DSDOU/commit/8c9c7cfdf79e54a2357cdf1fdde813b8b4e19989). Regression-test commits: [dff29d1e5bcdf80b635e775aa1eb716635c93551](https://github.com/Junepo9/DSDOU/commit/dff29d1e5bcdf80b635e775aa1eb716635c93551) and [bcd68ee1ba7f34477bc4424d0de6c850fb78f9fa](https://github.com/Junepo9/DSDOU/commit/bcd68ee1ba7f34477bc4424d0de6c850fb78f9fa).

CI verification: [main Actions run #732](https://github.com/Junepo9/DSDOU/actions/runs/51619015242), commit `bcd68ee1ba7f34477bc4424d0de6c850fb78f9fa`, host and Android arm64 jobs passed. Raw Catch2 output: `RNG seed: 2171650596`; `All tests passed (4994 assertions in 286 test cases)`. Host command: `ctest --test-dir build/host --output-on-failure`. Debug APK artifact: [dsdou-debug-apk (artifact 17782390722)](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17782390722/zip), 2,878,858-byte ZIP; ZIP SHA-256 `4bb4fdb40aa2e3974dcc65c156d87a72231b5eef520f9601beab54dbc6d1a686`. Extracted `app-debug.apk` size: 9,254,883 bytes; SHA-256 `b5f2a025c903e944dd565a4cdb6fa13a7767dfc2c27b308267c4a0b4f8f7d28a`. Artifact expires 2027-01-07.

Physical Android 10 Anguna validation is still required. P25 CI proves the synthetic polling regression and builds the APK; it does not prove that Anguna has exited all flashcart probes, initialized display registers, or produced visible game frames. On-device acceptance requires nonzero/appropriate `DISPCNT_A/B`, `MASTER_BRIGHT_A/B`, `BG0CNT_A`, VRAMCNT mappings, a changed framebuffer hash, and ARM7 progress beyond the SoundBias return target. The P24 trace already recorded the ARM7 Thumb `BX LR` at `0x037FB2C6` with `next_pc=0x037F82E4`; the next retest should confirm execution at that continuation.


**P26 — Anguna's real Slot-2 DLDI timeout branch is now accepted by the no-cartridge fast-forward. CI #736 passed: 5,007 assertions / 288 test cases (RNG seed 43180655); Android arm64 debug APK artifact 17786177664. The predicate accepts a validated forward BEQ exit such as Anguna's `D017`, records register/opcode rejection reasons, and reports both raw and Thumb-bit-cleared LR. SoundBias timing was retained after checking the ARM7 BIOS routine: the `r1` delay loop runs once per bias step, so the existing `distance * r1 * 2` cycle accounting is correct. Physical Android 10 Anguna retesting is still required; visible frames/playability are not claimed.**

## P26 Anguna Slot-2 poll predicate diagnostics

The P25 hook's remaining rejection was its fixed exit-target check. Anguna uses `BEQ D017`, whose target is 0x36 bytes after the six-instruction loop start; P25 accepted only a branch target at loop start + 0x0C. P26 accepts a conditional forward exit from the first instruction after the loop through a bounded +0x1000-byte window, while still validating the exact `SUBS r2,#1`, `CMP r2,#0`, conditional `BEQ`, `LDRH r3,[r1]`, `TST r3,r0`, and backward `BEQ` to the loop start. The successful read must be ARM9 Thumb, from the GBA Slot-2 ROM window `0x08000000–0x09FFFFFF`, with `r0=1`, `r2>1`, and the actual open-bus halfword `r3=0xFE08`. It sets `r2=1` so the guest performs its final TST/back-edge/decrement/compare/exit sequence. Each probe is independently eligible.

Diagnostics now retain a bounded rejection ring with the failed condition, PC/opcode, next PC, r0-r3, LR, LR with Thumb bit cleared, and the six candidate halfwords when available. LR is diagnostic only, not a predicate: the test uses odd LR `0x02010F55` and proves that the Thumb bit does not cause rejection. A malformed non-forward exit branch is separately tested.

The SoundBias request to reduce `0x400` delay to 2,048 cycles was not applied: GBATEK documents the delay count per bias step, libnds says the delay uses SWI 03 units, and the ARM7 BIOS implementation repeats the `r1` delay loop for each one-unit bias change. A transition of 512 steps with `r1=1024` therefore costs `512 * 1024 * 2 = 1,048,576` guest cycles. Reducing it to 2,048 would undercharge the documented ramp by 512x.

P26 code/test verification: [CI run #736](https://github.com/Junepo9/DSDOU/actions/runs/51630925517), HEAD `8018c29a7afe41d1f691c4d55c3782e749427e27`; raw Catch2 `RNG seed: 43180655`; `All tests passed (5007 assertions in 288 test cases)`. Artifact `dsdou-debug-apk`, ID `17786177664`; ZIP size 2,881,044 bytes; ZIP SHA-256 `143c1dd0dd2dda9cc59d15697f50188d9efa835a9e4b9edee76a586df2ed1f17`; extracted `app-debug.apk` size 9,261,091 bytes; SHA-256 `5ad1f4f9857ddc5b15ad0cd44b04289b6d502b021031ac5bb6a35d3a87ff857c`. Artifact expires 2027-01-07.

Hardware references: [GBATEK DS memory maps and GBA Slot open bus](https://problemkaputt.de/gbatek-ds-memory-maps.htm), [GBATEK DLDI driver](https://problemkaputt.de/gbatek-ds-cart-dldi-driver.htm), [devkitPro libgba SuperCard SD registers](https://github.com/devkitPro/libgba/blob/master/src/disc_io/io_scsd.c), [libnds SoundBias/WaitByLoop API](https://libnds.devkitpro.org/bios_8h.html), and [ARM7 BIOS SoundBias routine disassembly](https://github.com/PikalaxALT/ndsbios/blob/master/bios7.s).

Physical Android 10 validation remains outstanding. The next Anguna capture must show a nonzero Slot-2 fast-forward count for each detected probe, ARM9 leaving `0x02010F60`, ARM7 progressing beyond the SoundBias return, display/VRAM initialization, and a framebuffer hash different from the white test-pattern baseline `0x9E57FE5E80DA7C1B`. Do not infer visible game frames from synthetic tests or APK build success.


## P27 — SuperCard Slot-2 count-up timeout loops

P27 extends the post-LDRH no-cartridge fast-forward to the second Anguna loop shape. The existing countdown form remains supported: `SUBS r2,#1`, `CMP r2,#0`, forward conditional exit, `LDRH r3,[r1]`, `TST r3,r0`, and the exact backward `BEQ`. The new count-up form validates `ADD r2,#1`, `CMP r2,r0`, forward conditional exit, `LDRH r3,[r1]`, `TST r3,Rm`, and the exact backward `BEQ`. For count-up, r0 is the positive limit, r2 must be below it, and the decoded low-register TST mask must still produce zero for the observed `0xFE08` read. The code moves r2 to r0-1 so the guest's next increment/compare takes its original timeout exit. Countdown still sets r2=1. Both forms retain the real open-bus response and are evaluated on every matching LDRH; no cartridge-present signature, one-shot latch, renderer change, or scheduler-time substitution is introduced.

The shared validator requires ARM9 Thumb, the GBA Slot-2 ROM range `0x08000000–0x09FFFFFF`, successful LDRH to r3, the observed `0xFE08` value, a bounded forward conditional exit, and an exact backward branch to the loop start. Rejection diagnostics include the predicate reason, r0-r4, raw/aligned LR, and candidate halfwords. Fast-forward records include loop pattern, probe address, open-bus value, loop PC, mask register/value, LR forms, and skipped iterations.

Synthetic tests exercise both loop forms at high RAM PCs and all three Anguna-observed SuperCard addresses: SD command `0x09800000`, CF LBA1 `0x09060000`, and CF status `0x099C0000`. P27 code verification: [CI run #741](https://github.com/Junepo9/DSDOU/actions/runs/51810200763), HEAD `11516e8bac5e09662a220b2ece8c8ff18d328dc8`; raw Catch2 `RNG seed: 4202625802`; `All tests passed (5037 assertions in 289 test cases)`. Android arm64 debug APK artifact `dsdou-debug-apk`, ID `17858541198`, ZIP size 2,881,938 bytes, ZIP SHA-256 `9c34b15d555fee6955c398fda4766e43f8ffd01744027eb5f6450127f396de1b`; extracted APK size 9,263,123 bytes, SHA-256 `7469c0a871f3fe32d5af1d5ec8b6540547a38c347bd6da8b505419078fad91c4`. Artifact expires 2027-01-08.

Physical Android 10 Anguna validation is still outstanding. The supplied P26 capture showed the original countdown loop fast-forwarding once, then a second count-up loop rejected by the r0==1 assumption. The P27 APK must now confirm repeated fast-forward records for every probe, ARM9 leaving both polling loops, ARM7 continuing beyond SoundBias, nonzero/valid DISPCNT and MASTER_BRIGHT/BG0CNT/VRAMCNT state, and a framebuffer hash different from `0x9E57FE5E80DA7C1B`. CI and synthetic fixtures do not establish display initialization or visible game frames.
