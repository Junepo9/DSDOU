# P27 plan: accept both Anguna Slot-2 timeout loop shapes

## Evidence and root cause

P26 diagnostics show the first countdown loop at `0x02010F60` fast-forwarding with the real `0xFE08` open-bus read. A second loop at `0x0200FC5C` is rejected as `r0_mask`: it increments r2 toward a limit in r0 and tests r3 against r4, rather than requiring r0=1 and testing against r0. The P26 hook is post-LDRH and already runs per candidate read; the missing behavior is the count-up predicate, not a one-shot latch.

## Implementation

- Keep the hook after successful Thumb `LDRH r3,[r1]` in ARM9.
- Retain the Slot-2 ROM address range and exact observed `0xFE08` open-bus value.
- Recognize the existing countdown instruction sequence and the new count-up sequence.
- Decode `TST r3,Rm` and check the actual mask register value; fast-forward only when the observed open-bus value leaves the loop's TST result zero.
- Require a positive count-up limit and `r2 < r0`; set `r2=r0-1`. For countdown set `r2=1`.
- Retain bounded forward conditional exit and exact backward branch-to-loop-start checks.
- Preserve old diagnostic substrings and add pattern/mask detail; evaluate each matching LDRH without a one-shot latch.
- Do not synthesize a cartridge-present signature, change SoundBias, modify CPU/GPU/SPU/scheduler/AOT behavior, or switch the software renderer.

## Tests

- Count-up loop at `0x0200FC5C`, r0=0x4E20, r2=0x22D9, r1=0x09800000, r4=0x40, odd LR=0x0200FCC7.
- Both countdown and count-up loop forms across SuperCard SD command `0x09800000`, CF LBA1 `0x09060000`, and CF status `0x099C0000`.
- Preserve P0–P26 regressions, renderer golden hashes, scheduler/audio determinism, startImage semantics, and Android CMake parity.

## Verification

- Test-first commit: `ef6500dd2c9f920e8cb75009a8797f8ee87f5f6d`.
- Implementation commit: `b473858cd4db2924fabcd4bf8404ebeeb3147806`.
- Syntax guard correction: `6a42090a109b209ad88c041870d31afd08df1873`.
- Diagnostic compatibility and fixture literal-pool correction: `11516e8bac5e09662a220b2ece8c8ff18d328dc8`.
- CI #741, run ID 51810200763: host and Android arm64 jobs passed. Raw Catch2: seed 4202625802; 5037 assertions / 289 cases.
- APK artifact `dsdou-debug-apk`, ID 17858541198; ZIP SHA-256 `9c34b15d555fee6955c398fda4766e43f8ffd01744027eb5f6450127f396de1b`; extracted APK SHA-256 `7469c0a871f3fe32d5af1d5ec8b6540547a38c347bd6da8b505419078fad91c4`.

Physical Android 10 Anguna validation remains pending. CI proves the synthetic loop behavior and arm64 build only; it does not prove that the guest reached display initialization or rendered visible frames.
