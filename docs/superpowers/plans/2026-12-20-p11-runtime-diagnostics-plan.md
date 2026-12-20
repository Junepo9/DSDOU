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
- IPC FIFO/SYNC use the documented homebrew send/receive and synchronization subset; unsupported peripheral behavior remains explicit.
- Test Pattern validates Android presentation only; it is not evidence of Anguna compatibility.
- Legal homebrew-only boundary remains unchanged.

## Verification

- Catch2 snapshot regression test.
- GitHub Actions host test job and Android arm64 APK job on final branch HEAD.
- Verify raw Catch2 reporter output and uploaded dsdou-debug-apk artifact.
- Physical Android 10 retest remains user-operated; copy/share files/dsdou/diag.txt after Test Pattern and Anguna runs.

## Anguna execution follow-up

The device snapshot isolated two CPU faults before display initialization:

- ARM9 MCR p15,0,r0,c7,c10,4 (opcode 0xEE070F9A) now uses the ARM946E-S Drain Write Buffer selector as a deterministic synchronization hook. The emulated memory bus commits writes synchronously; cache/write-buffer contents are not separately modeled.
- ARM7 MOVNE r3,r3,ASR #3 (opcode 0x11A031C3) was incorrectly classified as an ARM9 signed-halfword multiply because the DSP decoder mask omitted bit 23. The DSP family mask is now 0x0F900090 in both decode and execution dispatch, preserving P8 DSP opcodes while allowing ordinary ARM data-processing instructions.
- Catch2 covers the Anguna opcode with Z=0 and Z=1, additional conditional MOV/MVN immediate shifts (LSL/LSR/ASR/ROR), the CP15 drain instruction, and the common supported c7 maintenance selectors.

## Android native presentation verification

The Kotlin SurfaceHolder and ANativeWindow are both requested as RGBA_8888. The native presenter now records the actual locked buffer format, dimensions, stride, geometry result, first output pixel and hash of the bytes written before unlock/post. It respects pixel stride and supports RGBA_8888, RGBX_8888 and RGB_565 buffers, scaling the 256x384 source to the actual buffer dimensions. Test Pattern and emulator frames share this same presenter.

The physical device still needs a retest. If the diagnostic shows a correct non-black PRESENTED_BUFFER_HASH and expected PRESENTED_FIRST_PIXEL, while the screen remains black, investigate SurfaceFlinger composition/layer visibility rather than CPU framebuffer generation.
