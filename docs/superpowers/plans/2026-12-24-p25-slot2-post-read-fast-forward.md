# P25 plan: Slot-2 no-cartridge fast-forward at the observed read

## Goal

Make Anguna's repeated legacy Slot-2/DLDI probes stop consuming tens of seconds on a Slot-1 homebrew launch, without emulating a connected flashcart or changing real no-cartridge bus data.

## Root-cause analysis

P24 attached the fast-forward to the backward BEQ after `TST r3,r0`. That required the interpreter to report `StepStatus::Branch` and the resulting PC to equal a hardcoded back-edge calculation. The Android trace had already established the more useful boundary: ARM9 successfully executed `LDRH r3,[r1]` at `0x02010F66`, reading `0xFE08` from `0x09800000`. The optimization did not need to wait for the subsequent branch; it could be anchored directly to the actual read result.

The new trigger is immediately after that LDRH. It still validates the exact six-instruction loop and both branch destinations before modifying the countdown. This removes dependence on the subsequent TST/BEQ branch status and the old PC relationship while retaining the strict no-cartridge signature.

## Hardware and compatibility boundaries

- GBATEK documents the GBA Slot-2 ROM window at `0x08000000–0x09FFFFFF`, and address-derived open bus when no cartridge is present. In default 10-cycle mode, the value includes `0xFE08` (or similar garbage).
- The SuperCard SD command input is `0x09800000`; its busy poll uses bit 0 and a bounded timeout.
- The SuperCard CF map identifies `0x09060000` as LBA1 and `0x099C0000` as status.
- GBA Slot SRAM (`0x0A000000–0x0AFFFFFF`) is excluded because its no-cartridge behavior is FF-filled, not the ROM-window `0xFE08` signature.
- A Slot-1 .nds homebrew launch does not imply a Slot-2 flashcart. The shortcut is based on an observed no-cartridge read and a validated guest timeout loop, not on ROM title or game identity.

References:
- GBATEK DS Memory Control: https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm
- GBATEK DS Cart DLDI Driver: https://problemkaputt.de/gbatek-ds-cart-dldi-driver.htm
- devkitPro libnds memory map: https://github.com/devkitPro/libnds/blob/master/include/nds/memory.h
- devkitPro libgba SuperCard SD driver: https://github.com/devkitPro/libgba/blob/master/src/disc_io/io_scsd.c

## Implementation

At the post-LDRH boundary, require ARM9 Thumb state, successful `0x880B`, `r0=1`, `r2>1`, `r3=0xFE08`, and an address in `[0x08000000,0x0A000000)`. Verify all six halfwords and calculate both branch targets. Set `r2=1`, allowing the guest's final TST/BEQ/SUBS/CMP/BEQ path to finish with `r2=0`. Emit a bounded diagnostic with trigger point, address, observed value, loop PC, and skipped iterations. Do not change the memory bus response, inject ready bits, or advance scheduler/peripheral time for unrelated guest instructions.

The hook is evaluated on every successful LDRH; it has no one-shot state, so repeated probes and different ROM-window addresses are handled independently.

## Tests

- Preserve P24 SD command input `0x09800000` and CF LBA1 `0x09060000` fixtures.
- Add CF status address `0x099C0000` with counter `0x000724B0`, matching the Android trace scale.
- Assert the new `trigger=post_ldrh` diagnostic, the calculated skipped count, and guest timeout marker.
- Preserve P0–P24 tests, framebuffer golden hashes, scheduler/audio determinism, startImage/start(path) semantics, Android/host CMake parity, and clean-room legal boundaries.

## Verification

Actions run #732, run ID 51619015242, commit `bcd68ee1ba7f34477bc4424d0de6c850fb78f9fa`: host tests and Android arm64 APK build passed. Raw Catch2: seed 2171650596; 4994 assertions / 286 cases. Artifact `dsdou-debug-apk`, ID 17782390722; extracted APK SHA-256 `b5f2a025c903e944dd565a4cdb6fa13a7767dfc2c27b308267c4a0b4f8f7d28a`.

Physical Android 10 Anguna validation remains pending. Do not claim display initialization or playability from host tests or APK build success.
