# P23 verification ledger: libnds IRQ trampoline and Anguna poll

- Baseline main HEAD: `e5a42bc4171234196a2d36511504eacc5433e4fe` (P22, CI #719 green, 4,928 assertions / 281 tests; prior APK artifact 17650892302).
- Test-first commit: `954df34e9d6c476aa0f7d6434326775c4f355eae` (ARM7 libnds-style IRQ return regression and ARM9 no-cartridge poll timeout regression).
- Implementation commits: `635aa249b3492bd8c8029412025b8b6fcba1a47a` and `801be118ddc020184d48788954f9936a3c7da7db`.
- Root cause: registered libnds handler returns with `MOV PC,LR` to a BIOS trampoline; the direct HLE handler entry skipped the trampoline's final SPSR-to-CPSR exception return.
- Fix: emulate that final return only when the registered handler reaches the saved IRQ continuation in IRQ mode; preserve normal direct exception-return and ordinary MOV PC,LR semantics.
- Slot-2: `0x09800000` still returns `0xFE08` in default 10-cycle no-cartridge mode. This matches the documented GBATEK open-bus pattern; no guessed bit-0 override was made.
- Diagnostics: `ARM7_LAST_IRQ_RETURN` records pre/post PC/CPSR, LR_irq/SPSR_irq, restored mode, and T bit. `ARM9_POLL_TRACE` captures PC/opcode/CPSR, r0-r3/r12, SP, and LR in the `0x02010F30–0x02010F9C` window; `EXMEMCNT` is reported.
- Research: ARM7TDMI exception return manual; GBATEK ARM exceptions and DS GBA Slot open bus; BlocksDS/libnds `source/common/interruptDispatcher.s`.
- CI status: pending final main-head push. Record exact Actions run, raw Catch2 output, APK artifact ID, and SHA-256 after verification.
- Device status: Android 10 Anguna retest pending; no visible-frame/playability claim.
