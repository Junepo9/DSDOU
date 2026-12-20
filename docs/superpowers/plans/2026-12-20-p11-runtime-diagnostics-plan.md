# P11 Android runtime diagnostics — implementation plan

Baseline: ab0697db01bd1fa3d27795755b1a245691b47340 (P10 and ROM compatibility hotfixes closed).

## Goal

Make the Anguna black-screen failure observable on an Android 10 phone without requiring ADB, while independently testing the native Surface presentation path.

## Scope

- Native read-only diagnostics for frame/scheduler state, framebuffer statistics/hash, CPU state, IRQ registers, display registers, ROM identity and executable header addresses.
- Persistent last-fault PC/opcode for SWI, unimplemented instruction, abort and invalid-access events.
- JNI ANativeWindow attachment/dimensions and lock/post counters, logged under DSDOU and DSDOU/ROM.
- Kotlin Diagnostics panel, copy/share actions, and periodic app-private files/dsdou/diag.txt update.
- Test Pattern through the same ANativeWindow pixel-copy and unlock/post helper as normal frame presentation.
- Catch2 coverage for the native snapshot contract.

## Approaches

1. Add a diagnostic overlay that reads native state and uses Android's built-in clipboard/share APIs. Chosen: no dependency and no changes to deterministic guest execution.
2. Build a separate diagnostics service/process. Rejected: unnecessary lifecycle and IPC complexity for a single screen.
3. Add guest-side debug instructions or alter the CPU/GPU path. Rejected: would contaminate P0–P10 deterministic behavior and obscure the root cause.

## Constraints and non-goals

- Preserve P0–P10 tests, framebuffer golden hashes, deterministic audio, startImage()/start(path) semantics, CMake source parity and SHA-256 ROM/save/AOT identity.
- No speculative CPU/GPU/SPU/scheduler/AOT behavior changes.
- IPC FIFO/SYNC are reported as not modeled rather than fabricated.
- Test Pattern validates Android presentation only; it is not evidence of Anguna compatibility.
- Legal homebrew-only boundary remains unchanged.

## Verification

- Catch2 snapshot regression test.
- GitHub Actions host test job and Android arm64 APK job on final branch HEAD.
- Verify raw Catch2 reporter output and uploaded dsdou-debug-apk artifact.
- Physical Android 10 retest remains user-operated; copy/share files/dsdou/diag.txt after Test Pattern and Anguna runs.