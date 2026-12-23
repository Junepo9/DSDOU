# P22 verification ledger: BIOS wait-SWI IRQ return

- Baseline: P21 main HEAD `07ea7d6fdbbaae7eab0035d715285119a581594d`, CI #714 green, 4,910 assertions / 279 test cases.
- Red tests: P22 ARM7 and ARM9 System-mode Thumb VBlankIntrWait integration cases failed before the IRQ-entry diagnostics and HLE fix; the trace showed the fixtures reached System/Thumb and ran the installed handler.
- Implementation: `eff7fec232305c45dc3b723fc9a30efcb66eef2a`.
- Final verification: [GitHub Actions run #718](https://github.com/Junepo9/DSDOU/actions/runs/51306396029), host and Android arm64 jobs green.
- Raw Catch2 output: `All tests passed (4928 assertions in 281 test cases)`.
- APK artifact: `dsdou-debug-apk`, ID `17650817175`, archive SHA-256 `712e69f8a064d5f675c492fdefb9a9e9b08d923cbdf9ed83f35dc5535d51fe1a`, expires 2027-01-06.
- Research: GBATEK ARM exceptions; BlocksDS/libnds `source/common/interruptDispatcher.s`.
- Remaining validation: install the CI APK on Android 10 and run the Anguna homebrew image. Record ARM7 `*_LAST_IRQ_ENTRY`, ARM9 `*_LAST_IRQ_ENTRY`, `ARM9_WAIT_LOOP_REGS`, `ARM9_WAIT_LOOP_READ`, display registers, and framebuffer hashes. Do not claim playability until visible non-default game frames are observed.
