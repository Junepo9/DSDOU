# P25 verification ledger: Slot-2 post-read fast-forward

- Baseline: P24 main HEAD `9ceb10de30a6a487896dc380c899b23162471070`, CI #727 green, 4,987 assertions / 285 tests, APK artifact 17775782662.
- Regression test commit: `dff29d1e5bcdf80b635e775aa1eb716635c93551`.
- Implementation commit: `c89df0330e90efd5e38e8b561b33ed5ee35b9a3d`.
- Thumb back-edge target correction: `8c9c7cfdf79e54a2357cdf1fdde813b8b4e19989`.
- P24 SD diagnostic expectation update: `c3e78af1837d532b7b20befd5cdb67173cfd2c88`.
- P24 CF diagnostic expectation update / tested main head: `bcd68ee1ba7f34477bc4424d0de6c850fb78f9fa`.
- Root cause: P24's fast-forward was attached to the backward BEQ and depended on `StepStatus::Branch` plus an exact post-branch PC. The device trace confirmed the actual successful LDRH and `0xFE08` open-bus value; the hook was moved to immediately after that read.
- Scope: validated six-halfword countdown loop, both branch targets, ARM9 Thumb, `r0=1`, `r2>1`, `r3=0xFE08`, and the GBA Slot-2 ROM window. Includes `0x09800000`, `0x09060000`, `0x099C0000`; excludes GBA SRAM window. Every entry is eligible; no one-shot latch.
- Hardware research: GBATEK DS memory control documents no-cartridge Slot-2 ROM open bus and FF-filled SRAM; GBATEK DLDI notes GBA/NDS slot features; libnds defines GBA bus/SRAM addresses and ownership; libgba SuperCard SD driver documents `0x09800000` and bit-0 polling.
- CI run #732 (run ID 51619015242): https://github.com/Junepo9/DSDOU/actions/runs/51619015242 — host and Android arm64 jobs passed.
- Raw Catch2: `RNG seed: 2171650596`; `All tests passed (4994 assertions in 286 test cases)`.
- APK artifact `dsdou-debug-apk`, ID `17782390722`, ZIP size 2,878,858 bytes, ZIP SHA-256 `4bb4fdb40aa2e3974dcc65c156d87a72231b5eef520f9601beab54dbc6d1a686`, expires 2027-01-07. Extracted `app-debug.apk`: 9,254,883 bytes, SHA-256 `b5f2a025c903e944dd565a4cdb6fa13a7767dfc2c27b308267c4a0b4f8f7d28a`.
- P25 physical-device validation is pending. P24 ARM7 trace recorded Thumb `BX LR` at `0x037FB2C6` with `next_pc=0x037F82E4`; next capture should verify execution at that target, Slot-2 fast-forward records for every probe, display/VRAM registers, nonblack counts, and a changed framebuffer hash.
- No Nintendo BIOS, firmware, commercial ROMs, Nintendo logo assets, or copyrighted implementation code are bundled.
