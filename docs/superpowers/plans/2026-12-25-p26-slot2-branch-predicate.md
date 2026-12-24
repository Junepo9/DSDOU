# P26 plan: accept Anguna's real Slot-2 timeout branch

## Root cause

P25's post-LDRH hook correctly observed the real `0xFE08` open-bus halfword and validated the six Thumb instructions, but it required the forward timeout BEQ to target exactly `loopStart+12`. Anguna uses `D017`, which targets `loopStart+0x36`. The actual predicate therefore rejected a valid polling loop. LR was not part of the predicate; the new test makes the caller's odd Thumb LR explicit to ensure it stays irrelevant.

## Implementation

- Keep the hook after the real Thumb `LDRH r3,[r1]`.
- Require ARM9 Thumb, Slot-2 ROM address range `0x08000000–0x09FFFFFF`, `r0=1`, `r2>1`, and observed `r3=0xFE08`.
- Validate all six halfwords, accept a conditional forward exit from `loopStart+0x0C` through `loopStart+0x1000`, and require the `D0F9` back-edge to target loopStart exactly.
- Set `r2=1`; preserve the bus read and guest's final timeout path.
- Log bounded predicate rejection reasons, PC/opcode/next PC, r0-r3, LR and LR with Thumb bit 0 masked, plus candidate halfwords.
- Do not use LR as a predicate; no LR restriction is necessary for this validated loop.
- Preserve SoundBias timing. BIOS disassembly shows one `r1` delay loop for every one-unit bias step. `distance*r1*2` is correct; `r1*2` would undercharge by the number of bias steps.

## Tests

- P26 positive: `D017` forward exit, loop PC `0x02010F60`, odd LR `0x02010F55`, Slot-2 SD address `0x09800000`, high counter `0x80000`, final marker proves the guest reaches the branch destination.
- P26 negative: malformed `D0FC` exit branch records `reason=exit_branch_not_forward`.
- Preserve P24/P25 SD, CF LBA1 and CF status probes and SoundBias expected cycles.
- Preserve P0–P25 goldens, scheduler/audio determinism, startImage semantics, CMake parity, and software renderer.

## Verification

CI #736, run ID 51630925517, commit `8018c29a7afe41d1f691c4d55c3782e749427e27`: host and Android arm64 jobs passed. Raw Catch2: seed 43180655; 5007 assertions / 288 test cases. APK artifact `dsdou-debug-apk`, ID 17786177664, ZIP SHA-256 `143c1dd0dd2dda9cc59d15697f50188d9efa835a9e4b9edee76a586df2ed1f17`; extracted APK SHA-256 `5ad1f4f9857ddc5b15ad0cd44b04289b6d502b021031ac5bb6a35d3a87ff857c`.

Physical Android 10 Anguna validation remains pending. The phone must confirm fast-forward records, ARM9 exit, ARM7 progress, display/VRAM initialization, and a changed framebuffer hash before visible frames or playability are claimed.
