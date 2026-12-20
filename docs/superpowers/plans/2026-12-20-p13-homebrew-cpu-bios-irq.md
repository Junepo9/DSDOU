# P13 plan: homebrew startup stacks and BIOS IRQ execution

Date: 2026-12-20
Base: main at 0751d0361ef5062a3a330eaa984e2ed69f0e4b85 (P12 merge, CI #628).
Branch: p13-homebrew-execution
Scope: Continue after P12. Do not reopen P0–P12.

## Goals

1. Ensure ARM9/ARM7 Supervisor, System/User, and IRQ stacks are mapped and deterministic for direct-entry homebrew.
2. Preserve faulting CPSR/mode/Thumb/SP before Data Abort entry.
3. Route Thumb and ARM SWIs through the same BIOS HLE dispatch.
4. Implement BIOS IRQ dispatch for installed guest handlers and a no-handler HLE acknowledge/return path.
5. Model BIOS IntrWait/VBlankIntrWait separately from Halt.
6. Preserve P0–P12 regression behavior, golden framebuffer hashes, deterministic scheduler/audio, startImage()/start(path), host/Android CMake parity, and legal boundaries.

## Design decisions

- Keep Supervisor stack tops at ARM9 0x02400000 and ARM7 0x03810000; these are valid full-descending stack boundaries. Do not replace them with arbitrary lower addresses.
- Initialize System/User and IRQ banked SPs at ARM9 0x023FF000/0x023FE000 and ARM7 0x0380F000/0x0380E000.
- Snapshot the pre-exception CPSR and SP in StepResult; expose mode and T bit in diagnostics.
- BIOS IRQ check flags live at ARM7 0x0380FFF8 and ARM9 DTCM+0x3FF8; handler pointers live at ARM7 0x0380FFFC and ARM9 DTCM+0x3FFC.
- The reset profile's ARM9 DTCM base is 0x027C0000; map the 16 KiB DTCM overlay at that base. Dynamic DTCM relocation is explicitly deferred.
- IntrWait/VBlankIntrWait use BIOS flags, force IME, and are serviced by a guest IRQ handler or the HLE fallback. Halt wakes on IE & IF independent of IME and does not reuse IntrWait's mask state.
- A handled BIOS HLE SWI is not a fault. Unsupported SWIs remain fail-stop and retain a useful fault diagnostic.
- ARM7 IRQ handlers execute in ARM state; ARM9 handler-pointer bit 0 selects ARM/Thumb state.
- No Nintendo BIOS/firmware, commercial ROM, proprietary key, logo, or copyrighted implementation is added. Tests use synthetic homebrew fixtures only.

## TDD and implementation sequence

### RED

- Add P13 Catch2 coverage for valid Thumb PUSH on reset stacks, origin-state capture for a faulting Thumb PUSH, and ARM7 Thumb VBlankIntrWait integration.
- Register the new test source in host CMake.
- Verify the new origin-state assertions fail before the implementation adds originCpsr/originSp.

### GREEN

- Initialize System/User and IRQ banked stack pointers in ARM9/ARM7 homebrew reset profiles.
- Add pre-exception CPSR/SP capture to Data Abort StepResult and export mode/Thumb/SP diagnostics.
- Add the default ARM9 DTCM overlay and BIOS IRQ bookkeeping addresses.
- Update BIOS HLE IntrWait/VBlankIntrWait to use BIOS check flags; preserve partial-bus compatibility for existing direct HLE tests.
- Route pending IRQs through an installed handler when present; otherwise W1C-ack enabled pending IF bits, update BIOS flags, and return from IRQ without executing the self-branch vector.
- Keep a waiting guest IRQ handler running in IRQ mode until it returns; then resume the HLE wait from BIOS flags.
- Model Halt wake separately using IE & IF, without forcing IME.
- Dispatch Thumb 0xDF04, 0xDF05, and 0xDF06 through the same HLE path as ARM SWIs.
- Update P5/P6 smoke expectations to verify the corrected IRQ return rather than the old vector trap; retain the test cases and framebuffer assertions.

### REFACTOR / review

- Keep the IRQ entry/acknowledge logic shared between the HLE wait path and normal IRQ delivery.
- Keep Halt state explicit rather than using a magic wait-mask value (mask zero and all-bits IntrWait masks remain valid).
- Adversarially check no-handler and installed-handler IRQs, IRQ stack use, BIOS flags, W1C, ARM7/ARM9 handler state, Thumb/ARM SWI origin, and Halt IME semantics.
- Ponytail review: remove only genuinely redundant state/branches; retain explicit state where it prevents conflating Halt and IntrWait.

## Verification

- CI #638: RNG seed 4235638640; All tests passed (4463 assertions in 250 test cases); Android arm64 debug APK uploaded.
- APK artifact ID: 17369225579.
- Extracted app-debug.apk SHA-256: 7dcd85dd4d83a7dcbf3d5c875b1d6b7d9f9df4f8187a267f8c65e0d2d8a4b1e7.
- Physical Android 10 validation is not claimed. Next device sequence: Test Pattern, then Anguna, then export files/dsdou/diag.txt.

## References

- [GBATEK DS memory maps](https://problemkaputt.de/gbatek-ds-memory-maps.htm)
- [GBATEK DS interrupts](https://problemkaputt.de/gbatek-ds-interrupts.htm)
- [GBATEK BIOS Halt/IntrWait functions](https://problemkaputt.de/gbatek-bios-halt-functions.htm)
- [ARM7TDMI exception entry](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/entering-an-exception)
- [ARM7TDMI exception return summary](https://support.arm.com/documentation/ddi0029/g/programmer-s-model/exceptions/exception-entry-and-exit-summary)
- [ARM7TDMI Thumb instruction summary](https://support.arm.com/documentation/ddi0029/g/introduction/instruction-set-summary/thumb-instruction-summary)
