# P22 plan: BIOS wait-SWI IRQ return state

## Goal

Remove the SVC-vector IRQ entry observed when Anguna waits for VBlank, while preserving normal ARM7/ARM9 exception semantics. Add evidence for the next ARM9 hardware-poll blocker without guessing which MMIO register is involved.

## Root cause

The HLE path for IntrWait/VBlankIntrWait/Halt/CustomHalt entered SVC exception mode and then yielded without restoring the saved caller context. IRQ dispatch consequently ran while PC/mode still represented the SVC vector. The P21 device trace showed ARM7 IRQ entry with SPSR_irq=0x93 and LR_irq=0x0C even though the SWI caller was running in System/Thumb state.

## Design

- Treat BIOS wait SWIs as HLE calls, not guest code executing at the SVC vector.
- Preserve the saved caller CPSR and SWI return PC; clear the IRQ mask in the saved CPSR as required for wait completion; return from SVC before yielding.
- Deliver VBlank/IRQ from the restored caller state.
- On Halt/CustomHalt wake, clear wait state without a second return from SVC.
- Leave immediate Sleep SWI and non-HLE SWI exception behavior unchanged.
- Capture IRQ interrupted PC/CPSR and banked LR_irq/SPSR_irq for both CPUs.
- Capture ARM9 r0-r3 at 0x02010F60 and the actual LDRH result at 0x02010F66 without an additional MMIO read.

## Tests and acceptance

- ARM7 and ARM9 System-mode Thumb VBlankIntrWait synthetic programs enter a registered IRQ handler with the caller CPSR in SPSR_irq and a caller-relative LR_irq, then resume after the SWI.
- Existing Halt, CustomHalt, Sleep, IRQ epilogue, deterministic scheduler/audio, framebuffer, loader, and P21 tests remain green.
- CI host Catch2 and Android arm64 APK jobs pass.
- Actual Anguna Android 10 rendering remains an explicit device-validation requirement, not a CI claim.

## Out of scope

No changes to general CPU IRQ entry arithmetic, renderer, scheduler, audio, GPU, IPC, SPI, KEYINPUT, DISPSTAT, retail KEY1/KEY2, DSi Modcrypt, or legal ROM/BIOS boundaries without new diagnostic evidence.
