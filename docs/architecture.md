# DSDOU architecture (P1)

## Platform boundary

The Android shell remains Kotlin (com.dsdou) and calls libdsdou.so through explicit JNI registration. The app targets Android 10 / API 29, with arm64-v8a as its primary ABI. Native code is C++17 and has no Android dependency except the Android-facing emulator lifecycle/logging and JNI translation units.

The P1 interpreter is deliberately not connected to Emulator::runFrame(). The app's frame counter is still a lifecycle placeholder; it does not execute a guest program.

## P1 native layout

- core/cpu/arm9/: ARM946E-S-specific CPU state and banked registers.
- core/cpu/arm7/: ARM7TDMI-specific CPU state and banked registers.
- core/cpu/interpreter/: ARM decode and instruction-family execution. Thumb decode explicitly returns not implemented.
- core/memory/: guest-address mappings, shared physical region objects, flat RAM, and callback-based MMIO.
- core/smoke_test.*: platform-neutral native sanity test used by JNI and host test target.
- tests/host/: independent CMake project; it compiles the portable core sources without Android or JNI.

## CPU-state boundary

ARM9 and ARM7 have distinct state classes and feature declarations. Both expose architectural r0-r15, CPSR, mode switching, and ARM/Thumb PC operand offsets. The mode-switch operation saves and restores banked registers. Exception SPSRs are stored separately for each privileged exception mode; ordinary mode switching must not overwrite an SPSR because saving CPSR into SPSR belongs to exception-entry semantics. The ARM9 FIQ mode banks r8-r14; other exception modes bank r13-r14. User and System share the user register bank.

The P1 instruction executor is an interpreter subset, not a complete ARMv4T/ARMv5TE implementation. Unsupported encodings return an explicit unimplemented status and preserve the raw opcode for diagnostics. Thumb execution is deferred.

## Memory-bus boundary

MemoryBus owns guest-address mappings, not physical memory. Multiple non-overlapping guest ranges may map the same Region object to represent aliases. The Region's physical identity token is stable across those mappings and is intended for future translation invalidation. Regions own or dispatch backing storage and enforce R/W/X permissions. RAM uses little-endian byte storage; MMIO delegates each operation to a handler receiving width, region-relative offset, and access kind (ARM9, ARM7, or DMA).

Alignment is an explicit bus policy: strict alignment, permissive access, or ARM9-style rotated unaligned word reads. This is a foundation only; exact per-instruction ARM7/ARM9 unaligned semantics and real DS memory map behavior remain future work. Invalid accesses report through a callback and return failure.

## Host validation

Run:

    cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
    cmake --build build/host --parallel
    ctest --test-dir build/host --output-on-failure

Catch2 v3 is fetched by CMake FetchContent under its Boost Software License 1.0. Host tests use synthetic RAM and hand-encoded test instructions only.

## Deferred beyond P1

Cartridge loading, BIOS HLE, hardware MMIO addresses, timers, DMA engine, GPU, audio, AOT backend, execution caching, and save states are not implemented.
