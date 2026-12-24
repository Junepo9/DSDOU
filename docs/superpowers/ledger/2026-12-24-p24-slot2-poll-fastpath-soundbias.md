# P24 verification ledger: Slot-2 no-cartridge polling and SoundBias continuation

- Baseline: P23 main HEAD `768d8762faaa33dc1f6597007af4d993da9e0da9`, CI #723 green, 4,963 assertions / 283 tests, artifact 17756149167.
- Test-first commit: `f68378cdaf0bc11b9798cbdfe76e25b321d98521` (P24 poll and SoundBias regression tests).
- Test fixture correction: `8f27e814180a8342edad0cc6ce22a7d94fd27118` (isolate the SoundBias marker from the ARM9 fixture).
- Test diagnostic correction: `d46cc81fb37ed38fd734df4c67bcb006ec61162d` (match indexed fast-forward diagnostic).
- Initial P24 implementation: `6c1c0e17e66040f28b5b5c0d135e28d8b339266c`.
- Poll fixture/SoundBias expectation correction: `fb57d567c69c382970c4e37022340a346af8173c`.
- Final EQ back-edge fix: `09c0db6c78d20c8c8ee182214c0ab0cf7a0c4561` (`0xD0F9` is BEQ; `0xD1F9` is BNE).
- Research evidence:
  - GBATEK DS Memory Control: no-cartridge GBA Slot ROM reads return address-derived open bus; default 10-cycle mode uses `(address/2) OR 0xFE08`.
  - devkitPro libgba `src/disc_io/io_scsd.c`: SuperCard SD command input `0x09800000`, bit 0 input, busy timeout 500000.
  - SuperCard register map: `0x09060000` is CF LBA1; `0x099C0000` is CF status.
  - libnds `bios.h`: SoundBias delay uses the same units as SWI Delay; SWI 0x03 accounts two ARM7 cycles per unit.
- CI #724 (run ID 51602711803): Android arm64 APK job passed; host tests exposed stale SoundBias cycle assertions and an incorrect BNE opcode in the synthetic loop.
- CI #725 (run ID 51603320706): host tests passed after updating SoundBias expectations; poll test showed `0xFE08` and exposed that the fixture used BNE rather than the required BEQ.
- CI #726 (run ID 51603719644, https://github.com/Junepo9/DSDOU/actions/runs/51603719644): green host + Android arm64. Raw Catch2: `All tests passed (4987 assertions in 285 test cases)`.
- APK artifact `dsdou-debug-apk`, ID `17776180290`, 2,878,780 bytes, SHA-256 `8e33a93df3c9b401dd0a97ce9a6783ae9204d2223887bf85acf71b3716b858cf`, expires 2027-01-07.
- Physical Android 10 retest remains pending; do not claim Anguna playability without visible-frame evidence.
- Device acceptance remains pending: confirm ARM7 resumes after SoundBias and inspect no-cart fast-forward records, display registers, and framebuffer hash. Do not claim visible Anguna frames without device evidence.
