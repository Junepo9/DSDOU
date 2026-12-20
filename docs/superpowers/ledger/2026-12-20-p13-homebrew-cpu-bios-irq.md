# P13 ledger — homebrew startup stacks and BIOS IRQ execution

- Base P12 main HEAD: 0751d0361ef5062a3a330eaa984e2ed69f0e4b85 (CI #628).
- P13 implementation HEAD: 61c9372103cabab8b80f691be68b89edc58d0cd2.
- Pull request: #4, p13-homebrew-execution.
- Final verified PR run: [#638](https://github.com/Junepo9/DSDOU/actions/runs/50632637670), success.
- Raw Catch2: RNG seed 4235638640; All tests passed (4463 assertions in 250 test cases).
- Android arm64 APK artifact: [17369225579](https://api.github.com/repos/Junepo9/DSDOU/actions/artifacts/17369225579/zip).
- Extracted APK SHA-256: 7dcd85dd4d83a7dcbf3d5c875b1d6b7d9f9df4f8187a267f8c65e0d2d8a4b1e7.
- Physical Android 10/Anguna retest: pending user-run validation; no device success claimed.

## Completed

- Preserved Supervisor stack tops and initialized mapped System/User and IRQ banked stacks for ARM9/ARM7.
- Captured abort origin CPSR/mode/Thumb/SP before exception entry.
- Implemented BIOS HLE IRQ handler dispatch and no-handler W1C acknowledge/return.
- Routed Thumb SWI 4/5/6 through BIOS HLE and separated Halt from IntrWait.
- Added synthetic tests for valid/invalid Thumb PUSH, DTCM IRQ words, Thumb IntrWait/VBlankIntrWait/Halt, and installed/no-handler ARM7 IRQ handling.
- Updated P5/P6 smoke assertions to expect normal return instead of the previous IRQ vector trap.
- Preserved P0–P12 suites, framebuffer hashes, deterministic scheduler/audio, and file/image start contracts.

## Review

- GrillMe adversarial pass: caught the Halt-vs-IntrWait IME distinction and the need to execute a guest IRQ handler while an HLE wait remains pending, rather than re-entering IRQ mode every scheduler step.
- Ponytail pass: explicit waitForHalt state is necessary because mask zero and all-bits IntrWait masks are valid; shared IRQ dispatch helper has two real call sites; no new dependencies or unrelated subsystem changes.
- Superpowers: TDD RED reproduced missing origin state; GREEN verified by CI #638; systematic debugging used Actions logs and synthetic guest fixtures.
- Context7 not used: no Android/NDK/CMake/Catch2 API detail required.
- Exa sources are linked in the plan and architecture docs.
