# P23 plan: libnds IRQ trampoline and Anguna Slot-2 poll

## Goal

Resolve the ARM7 System/Thumb return failure from the Android 10 Anguna trace, and add enough evidence to identify the caller of the ARM9 `0x09800000` poll without falsifying no-cartridge hardware behavior.

## Root-cause findings

- GBATEK/ARM7TDMI requires an exception return to restore CPSR from SPSR. `MOV PC,LR` without S does not do that.
- libnds `interruptDispatcher.s` intentionally uses `MSR SPSR_fc,r0; MOV PC,LR` as its return to the BIOS IRQ trampoline. The BIOS trampoline, not the libnds dispatcher, performs the final exception return.
- DSDOU entered the registered IRQ handler directly and supplied the interrupted `LR_irq`, but did not emulate the BIOS trampoline continuation. The guest handler therefore returned to the interrupted code address in IRQ/ARM state.
- GBATEK describes no-cartridge 10-cycle GBA Slot ROM reads as `(address / 2) OR 0xFE08` (or similar garbage). The observed `0xFE08` at `0x09800000` is consistent with this documented behavior; the data alone does not justify forcing bit 0 high.

## Implementation

- Preserve the original IRQ return address and SPSR_irq when entering an installed handler.
- Emit `ARM7_LAST_IRQ_RETURN` with pre/post PC/CPSR, LR_irq/SPSR_irq, restored mode, and T bit for device verification.
- When the handler returns to that saved continuation with `MOV PC,LR` while still in IRQ mode, emulate the BIOS trampoline's final IRQ return via `returnFromIrq()`. Do not alter global MOV-to-PC instruction semantics.
- Preserve pending trampoline state while libnds temporarily switches into System mode for its callback. Clear it on the normal direct exception-return path.
- Capture a bounded ARM9 trace for `0x02010F30–0x02010F9C`: PC/opcode/CPSR, r0-r3/r12, SP, LR. Report EXMEMCNT.
- Leave P21 Slot-2 open-bus values unchanged until the new caller trace proves the current response is wrong.

## Tests

- Test-first Catch2 regression reproduces the libnds-style IRQ epilogue, including the System-mode callback transition, SPSR restore, and final `MOV PC,LR`. Verify the post-SWI Thumb continuation marker is written and no low-vector SWI exception occurs.
- Synthetic ARM9 Thumb polling loop reads `0x09800000`, observes `0xFE08`, decrements its counter, and reaches the timeout/exit path without Data Abort.
- Preserve all P0–P22 tests, framebuffer golden hashes, deterministic scheduler/audio, startImage/start(path), and Android/host CMake parity.

## Acceptance and device retest

- CI #722: host Catch2 and Android arm64 APK jobs green; 4,963 assertions / 283 tests. Debug APK artifact 17757177584, SHA-256 `8a9074b0f0a0bf2e3af5654be114965afc0172326d86409ec6d1ebdf3376c812`.
- Final documentation-head CI is run after recording the verification evidence.
- Upload `dsdou-debug-apk`; report artifact ID and SHA-256.
- Install on Android 10, run Anguna, and export diagnostics. Inspect `ARM7_LAST_IRQ_ENTRY`, ARM7 trace around `MOV PC,LR`, ARM7 CPSR/mode/Thumb/PC, `ARM9_POLL_TRACE`, `EXMEMCNT`, `ARM9_WAIT_LOOP_REGS`, `ARM9_WAIT_LOOP_READ`, ARM9/ARM7 IRQ IE/IME/IF, CARD_CMD errors, DISPCNT_A/B, MASTER_BRIGHT_A/B, BG0CNT_A, VRAMCNT_A–I, top/bottom nonblack counts, and framebuffer hash.
- Visible non-default game frames on the physical device remain the playability acceptance criterion. A green CI build is not device proof.

## Out of scope

No Nintendo BIOS/firmware, keys, commercial ROMs, Nintendo assets, or copyrighted code. No guessed Slot-2 response, renderer rewrite, CPU-wide MOV-to-PC semantic change, scheduler/audio change, or retail KEY1/KEY2 / DSi Modcrypt support.
