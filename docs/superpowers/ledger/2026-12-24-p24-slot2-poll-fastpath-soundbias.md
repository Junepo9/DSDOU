# P24 verification ledger: Slot-2 no-cartridge polling and SoundBias continuation

- Baseline: P23 main HEAD `768d8762faaa33dc1f6597007af4d993da9e0da9`, CI #723 green, 4,963 assertions / 283 tests, artifact 17756149167.
- Test-first commit: `f68378cdaf0bc11b9798cbdfe76e25b321d98521` (P24 poll and SoundBias regression tests).
- Test fixture correction: `8f27e814180a8342edad0cc6ce22a7d94fd27118` (isolate the SoundBias marker from the ARM9 fixture).
- Test diagnostic correction: `d46cc81fb37ed38fd734df4c67bcb006ec61162d` (match indexed fast-forward diagnostic).
- Implementation commit: `6c1c0e17e66040f28b5b5c0d135e28d8b339266c`.
- Research evidence:
  - GBATEK DS Memory Control: no-cartridge GBA Slot ROM reads return address-derived open bus; default 10-cycle mode uses `(address/2) OR 0xFE08`.
  - devkitPro libgba `src/disc_io/io_scsd.c`: SuperCard SD command input `0x09800000`, bit 0 input, busy timeout 500000.
  - SuperCard register map: `0x09060000` is CF LBA1; `0x099C0000` is CF status.
  - libnds `bios.h`: SoundBias delay uses the same units as SWI Delay; SWI 0x03 accounts two ARM7 cycles per unit.
- Final CI and APK evidence pending.
- Device acceptance remains pending: confirm ARM7 resumes after SoundBias and inspect no-cart fast-forward records, display registers, and framebuffer hash. Do not claim visible Anguna frames without device evidence.
