# P24 plan: Slot-2 no-cartridge poll fast path and SoundBias continuation

## Goal

Reduce host instruction work in known SuperCard no-cartridge timeout loops without inventing a cartridge response, and prove ARM7 resumes after NDS7 SoundBias SWI 0x08's deterministic delay.

## Root-cause findings

- GBATEK specifies the default 10-cycle no-cartridge GBA Slot ROM value as `(address / 2) OR 0xFE08` (or similar garbage). Both `0x09800000` and `0x09060000` are in the GBA Slot ROM window.
- devkitPro libgba maps `0x09800000` to the SuperCard SD command input; bit 0 is the input line and the driver uses a 500,000-iteration busy timeout.
- The SuperCard CF map identifies `0x09060000` as LBA1 and `0x099C0000` as status.
- libnds documents SoundBias delay in the same units as SWI 0x03. SWI 0x03 accounts two ARM7 cycles per unit; P23 SoundBias HLE charged only one.
- The Anguna loop is a six-instruction Thumb countdown poll. With no cartridge, the open-bus value remains `0xFE08`, bit 0 stays clear, and the loop deterministically reaches its timeout branch.

## Implementation

- Match only the exact six-halfword Thumb poll sequence, its taken backward BEQ, mask 1, a supported Slot-2 address, and the already-observed `0xFE08` value.
- Set r2 to one after the first complete failed iteration. The guest then executes the final decrement/compare/timeout branch with r2=0.
- Do not modify open-bus data, synthesize a ready/present bit, or optimize different code/read values.
- The optimization skips guest time for this no-device timeout; it does not change the scheduler or peripheral clocks for other guest code.
- Record each optimized probe in a bounded diagnostic ring.
- Charge two ARM7 cycles per SoundBias delay unit. Record inputs, bias before/after, guest-cycle charge, post-SWI PC, and first resumed instruction.

## Tests

- Synthetic Thumb loop at `0x09800000`: verify `0xFE08`, timeout marker, and skipped-iteration diagnostic.
- Same loop at `0x09060000`: verify no-cartridge behavior without claiming a CF device.
- Synthetic ARM7 System/Thumb caller with a long SoundBias delay: verify the expected guest-cycle charge and that Thumb `BX LR` executes and reaches a continuation marker.
- Preserve all P0–P23 tests, framebuffer golden hashes, scheduler/audio determinism, startImage/start(path), and Android/host CMake parity.

## Acceptance

- CI #726 passed both host Catch2 and Android arm64 debug APK jobs: 4,987 assertions / 285 test cases. Artifact ID 17776180290, SHA-256 `8e33a93df3c9b401dd0a97ce9a6783ae9204d2223887bf85acf71b3716b858cf`.
- Physical Android 10 Anguna retest checks ARM7 SoundBias resume, ARM9 fast-forward events, display registers, and framebuffer hash. CI does not establish playability.
- Physical Android 10 Anguna retest checks ARM7 SoundBias resume, ARM9 fast-forward events, display registers, and framebuffer hash. CI does not establish playability.
