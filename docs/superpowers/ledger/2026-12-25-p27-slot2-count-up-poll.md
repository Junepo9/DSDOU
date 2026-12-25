# P27 verification ledger: both Slot-2 timeout loop patterns

- Baseline P26 HEAD: `844992cbf41900b5093e5ef2e7843441cce89fbb`, CI #737 green, 5007 assertions / 288 cases.
- Test-first commit: `ef6500dd2c9f920e8cb75009a8797f8ee87f5f6d` (high-RAM count-up fixture and test).
- Implementation commit: `b473858cd4db2924fabcd4bf8404ebeeb3147806` (count-up/countdown recognition and decoded TST mask register).
- Syntax correction: `6a42090a109b209ad88c041870d31afd08df1873` (closed the candidate guard; CI #739 was superseded by the next push before full verification).
- CI #740 initially failed four tests. Three existing failures were diagnostic string-order compatibility only; the new count-up fixture's literal loads were offset by one word and branched outside its intended loop. No production predicate change was needed for these fixture/format failures.
- Correction commit: `11516e8bac5e09662a220b2ece8c8ff18d328dc8` (restored P24/P25 diagnostic substrings and corrected ARM literal-pool offsets; expanded count-up test across SD command, CF LBA1, and CF status addresses).
- Final predicate: countdown pattern `3A01/2A00/Dxxx/880B/42xx/D0F9` with r0=1 and r2>1; count-up pattern `3201/4282/Dxxx/880B/TST r3,Rm/D0F9` with r0>1, r2<r0. Both require actual r3=0xFE08, `(r3 & Rm)==0`, a bounded forward conditional exit, and exact backward branch to loop start. Countdown sets r2=1; count-up sets r2=r0-1. Hook is evaluated on every matching LDRH; no cartridge-present value is synthesized.
- Hardware evidence: GBATEK documents the DS GBA Slot ROM window and no-cartridge open-bus behavior. devkitPro libgba `io_scsd.c` documents SuperCard SD command at `0x09800000`, data write/read at `0x09000000` / `0x09100000`; community SuperCard CF register notes identify LBA1 `0x09060000` and status `0x099C0000`. Links: https://problemkaputt.de/gbatek-ds-memory-control-cartridges-and-main-ram.htm ; https://github.com/devkitPro/libgba/blob/master/src/disc_io/io_scsd.c ; https://w.atwiki.jp/hikipuro/pages/63.html .
- CI #741: https://github.com/Junepo9/DSDOU/actions/runs/51810200763 — host and Android arm64 jobs passed.
- Raw Catch2: `RNG seed: 4202625802`; `All tests passed (5037 assertions in 289 test cases)`.
- Artifact `dsdou-debug-apk`, ID `17858541198`, ZIP 2,881,938 bytes, ZIP SHA-256 `9c34b15d555fee6955c398fda4766e43f8ffd01744027eb5f6450127f396de1b`, expires 2027-01-08. Extracted `app-debug.apk` 9,263,123 bytes, SHA-256 `7469c0a871f3fe32d5af1d5ec8b6540547a38c347bd6da8b505419078fad91c4`.
- Physical Android 10 display initialization remains unverified. The next device capture must confirm repeat fast-forward counts, ARM9 exit from both loops, ARM7 progress beyond SoundBias, display registers, VRAMCNT_A..I, and a framebuffer hash different from `0x9E57FE5E80DA7C1B`.
- Legal boundary unchanged: no Nintendo BIOS, firmware, commercial ROMs, logo assets, or copyrighted implementation code bundled.
