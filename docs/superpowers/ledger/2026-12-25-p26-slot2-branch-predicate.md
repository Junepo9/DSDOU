# P26 verification ledger: Anguna Slot-2 branch predicate

- Baseline P25 HEAD: `42881247a137d45ca0e8119f4e0655327a813e60`, CI #733 green, 4,994 assertions / 286 cases.
- Test-first commit: `4ff7b2006dc418ec4238e92661e22d502b13879b` (new Anguna D017/odd-LR and predicate-rejection tests; initial CI #734 correctly red).
- Implementation commit: `5e8f186d4b927bad291b70b135d1250f5f482c7e` (branch-target validation and rejection diagnostics; CI #735 exposed the fixture's loaded-section size and a diagnostic expectation mismatch).
- Fixture/expectation correction: `8018c29a7afe41d1f691c4d55c3782e749427e27` (load the D017 target in ARM9 section and assert raw/aligned LR).
- Root cause: P25 required the forward BEQ target to be exactly loopStart+12; Anguna's D017 targets loopStart+0x36.
- Final predicate: ARM9 Thumb post-LDRH; Slot-2 ROM window; r0=1; r2>1; r3=0xFE08; exact six-instruction loop; forward conditional exit within +0x1000; exact backward D0F9 to loopStart. Sets r2=1 for guest final timeout. Every entry eligible.
- Rejection diagnostics: bounded ring with reason, PC/opcode/next PC, r0-r3, raw LR, LR&~1, and six opcodes when available. LR is not a match condition.
- SoundBias: no timing code change. GBATEK documents r1 delay count; libnds defines same units as SWI 03; ARM7 BIOS disassembly repeats the delay loop for each one-unit bias change. `distance*r1*2` remains the correct scheduler-cycle approximation. P15/P24 expected values were restored after the test-first experiment demonstrated that the proposed 2048-cycle change would be wrong.
- Hardware references: GBATEK DS memory maps/open bus and DLDI driver; devkitPro libgba `io_scsd.c`; libnds `bios.h`; ARM7 BIOS SoundBias routine disassembly. URLs are in README and architecture docs.
- CI #736: https://github.com/Junepo9/DSDOU/actions/runs/51630925517 — host and Android arm64 jobs passed.
- Raw Catch2: `RNG seed: 43180655`; `All tests passed (5007 assertions in 288 test cases)`.
- Artifact `dsdou-debug-apk`, ID `17786177664`, ZIP 2,881,044 bytes, ZIP SHA-256 `143c1dd0dd2dda9cc59d15697f50188d9efa835a9e4b9edee76a586df2ed1f17`, expires 2027-01-07. Extracted `app-debug.apk` 9,261,091 bytes, SHA-256 `5ad1f4f9857ddc5b15ad0cd44b04289b6d502b021031ac5bb6a35d3a87ff857c`.
- Physical Android 10 Anguna validation remains pending: fast-forward count, ARM9 exit, ARM7 progress, display registers, VRAMCNT, nonblack/framebuffer hash.
- Legal boundary unchanged: no Nintendo BIOS, firmware, commercial ROMs, logo assets, or copyrighted implementation code bundled.
