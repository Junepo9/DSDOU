# P10 Android Runtime Implementation Plan

> **For agentic workers:** execute task-by-task with test-first changes and scoped commits.

**Goal:** Deliver an Android 10+ homebrew runtime with SAF import, non-blocking lifecycle controls, dual-screen presentation/input/audio, and app-private SRAM/Flash/EEPROM persistence.

**Architecture:** SAF copies the selected document to an app-private ROM file. A single executor serializes native lifecycle and frame calls; JNI exposes pause/resume/errors/audio status; the existing SurfaceView and native window path presents a vertically stacked 256×384 frame. The native core owns backup persistence keyed by its existing 64-bit FNV-1a ROM hash.

**Tech Stack:** Kotlin, AndroidX Activity Result API, Android SAF, C++17, JNI, ANativeWindow, AAudio, Catch2 3.7.1, Gradle 8.9, NDK 27.0.12077973.

**Spec:** docs/superpowers/specs/2026-12-19-p10-android-runtime-design.md

## Global Constraints
- Preserve Android minSdk/targetSdk 29, arm64-v8a, C++17, NDK 27.0.12077973, CMake 3.22.1.
- Preserve package com.dsdou, library libdsdou.so, and all P0–P9 functionality.
- Keep host and Android native source lists in parity.
- Keep CI concurrency; do not add paths-ignore.
- No copyrighted ROMs, Nintendo BIOS/firmware, keys, logos or proprietary assets.
- Do not claim physical-device validation without user-supplied observations.

## Review Focus
1. Surface destruction while a frame is executing must not leave ANativeWindow in use after callback return.
2. Repeated Start/Pause/Resume/Stop and activity background/foreground transitions must not queue duplicate frame callbacks or close AAudio concurrently.
3. Failed ROM import/start must leave core stopped, preserve actionable error text, and not overwrite the previously selected valid ROM.
4. Save directory creation, ROM identity, save metadata, and atomic flush must survive path errors and repeated stop/pause.
5. Oversized, empty, truncated, malformed and unsupported encrypted images must fail without crashing or partially replacing the active machine.

---

### Task 1: Native emulator lifecycle and error contract
**Files:** app/src/main/cpp/core/emulator.h, app/src/main/cpp/core/emulator.cpp, tests/host/p10_tests.cpp (new), tests/host/CMakeLists.txt.
**Interfaces:** Add bool pause(), bool resume(), and std::string lastError() const. Failed start(path)/startImage(...) leaves the core stopped and records a clear message. Successful start clears prior error. Pause flushes backup and preserves loaded machine; resume continues it. Stop prevents resume. Flush backup every 300 completed frames and on pause/stop/shutdown/replacement.
- [ ] Write Catch2 tests for pause/resume frame progression, failed replacement stopping the core with an error, and stop preventing resume.
- [ ] Run the new test first and capture expected compile/behavior failure.
- [ ] Implement the minimal lifecycle/error contract and periodic save policy.
- [ ] Run focused P10 tests and complete host suite.
- [ ] Commit: P10: native pause resume and error contract.

### Task 2: JNI and AAudio lifecycle boundary
**Files:** app/src/main/java/com/dsdou/EmulatorController.kt, app/src/main/cpp/jni/jni_bridge.cpp, audio backend only if evidence requires it.
**Interfaces:** Register nativePause()Z, nativeResume()Z, nativeLastError()Ljava/lang/String;, nativeAudioAvailable()Z. nativeInit initializes core but does not open audio; successful start opens AAudio, pause/stop closes it, resume reopens it. Input JNI writes an atomic input snapshot; emulation thread applies latest snapshot before each frame. Add Android log tag DSDOU for lifecycle/frame/audio errors.
- [ ] Add/update static checks for Kotlin declarations and JNI descriptors; verify a missing registration fails.
- [ ] Implement JNI registrations and lifecycle serialization.
- [ ] Run Android APK build and host suite.
- [ ] Commit: P10: JNI lifecycle and AAudio status wiring.

### Task 3: SAF ROM import and Android runtime controls
**Files:** app/src/main/java/com/dsdou/MainActivity.kt and EmulatorController.kt if needed.
**Behavior:** Use ACTION_OPEN_DOCUMENT / Activity Result API. Copy with a bounded stream into files/dsdou/roms/<sha256>.nds.tmp, then atomically rename. Persistent URI grant is unnecessary because the copy is app-private. Run ROM copy, native start, frame, pause/resume, stop and shutdown on the existing single-thread executor; UI updates return to main. Add Start, Pause/Resume, Stop and status/error UI. Add on-screen D-pad, A/B/X/Y/L/R/Start/Select controls and preserve touch input on the bottom screen. Activity backgrounding pauses the core/audio; foregrounding resumes only if it was running before backgrounding. Surface remains 256×384.
- [ ] Implement SAF import and UI lifecycle.
- [ ] Run Android APK build and verify JNI methods resolve.
- [ ] Commit: P10: Android SAF ROM picker and emulator controls.

### Task 4: Save persistence integration and verification
**Files:** tests/host/p10_tests.cpp; smoke test files only if a JNI smoke is needed; scripts/verify-p10.sh (new).
**Behavior:** Existing SRAM/Flash/EEPROM detection, metadata and FNV-1a save identity; app path files/dsdou/saves/<16-hex-rom-hash>.sav. Verify synthetic SRAM-profile image creates and reloads save under a configured temporary directory.
- [ ] Add failing save-path and lifecycle persistence tests first.
- [ ] Verify failure, implement only missing persistence behavior, run focused and full host tests.
- [ ] Commit: P10: verify app-private SRAM persistence.

### Task 5: Device script, architecture docs and final audit
**Files:** scripts/install-device.sh (new), scripts/verify-p10.sh (new), docs/architecture.md, this plan with results.
**Behavior:** Device script builds debug APK, adb install -r, launches com.dsdou/.MainActivity, and captures logcat filtered for DSDOU. Document lawful homebrew-only test policy and manual checklist; mark physical validation unverified. Verification script runs host tests, APK build, JNI registration/declaration parity, and host/Android source parity.
- [ ] Add static verification assertions before implementation.
- [ ] Run scripts and manual adversarial audit.
- [ ] Commit: P10: device validation scripts and architecture docs.

### Task 6: README P10 closeout
**Files:** README.md only.
- [ ] Require green host + Android arm64 jobs and raw Catch2 summary on exact implementation SHA.
- [ ] Record CI URL, raw summary, implementation/docs/script SHAs, device validation status, legal notice and deferred items.
- [ ] Commit separately: docs: P10 README closeout.
- [ ] Verify README-only commit CI remains green.


## P10 execution ledger (2026-12-19)

### Completed implementation slices

- **Task 1 — native lifecycle/error contract:** tests were added first in commit `0d868300468faf979428cd9e7e3d80e4ebaf2f17`; CI #537 showed the expected missing pause/resume/lastError API compile errors. Implementation commits `6b832bb117e51fdd15fecf7f47ea1b06934ad3d2` and `a751031d6c32f09a1eadb3168f39dde0de13a93d` added pause/resume, file-based failed-start stop/error behavior, 300-frame periodic save flush, and preserved legacy startImage candidate semantics. Green CI #539: 3,760 assertions / 205 test cases; Android arm64 passed.
- **Task 2 — JNI/AAudio lifecycle:** commit `231b3597b8bc55f39126f7d2c9a421e52724cabe` added JNI pause/resume/error/audio-status methods and atomic input snapshots. Green CI #540: 3,760 assertions / 205 test cases; Android arm64 passed.
- **Task 3 — Android SAF/runtime UI:** commit `dd76305411bffc5b2968c7359c4802e640d33d78` added ACTION_OPEN_DOCUMENT import, app-private SHA-256 ROM copies, async worker lifecycle, status controls, dual-screen SurfaceView touch, and on-screen/gamepad controls. Green CI #541: 3,760 assertions / 205 test cases; Android arm64 passed.
- **Task 4 — lifecycle JNI smoke and save-path integration:** test-first commits `f940dda464a4f65b39fd8e931b22b6b7da8eefc5`, `36e97a82d2d605c728e28c4088b9e19705068112`, and `a178e26486ee57abc376dcbf9f667cc26c4fb0f1` added JNI smoke and ROM-hash SRAM path coverage. The first fixture attempt altered the checksummed NDS header; moving the synthetic marker to offset 0x300 fixed the fixture. Smoke implementation commit `64ca4f3c1dfdc979d526f0681d3b48e6d2df3735` wired P10 lifecycle into nativeSmokeTestCore. Green CI #545: 3,768 assertions / 207 test cases (RNG seed 2049930948); Android arm64 passed.
- **AAudio diagnostics:** commit `171b50e5b73d3f8bcd7dcf258296435e8b5bbf1c` adds stream-error and sustained ring-underrun logging. Green CI #546: 3,768 assertions / 207 test cases; Android arm64 passed.
- **Device scripts/docs:** commit `a90e71d06138e7de0cb60f00e5cad78b114086a4` adds `verify-p10.sh`, `install-device.sh`, static contract checks, architecture/device checklist, and a 14-day APK artifact. CMake suffix parity corrections are in `e084ec8a5864ae64f5eeee9bfb819a41206ec64c` and `631c8346d694625b61ceaf1b684dc2ad7b06f08c`. Green CI #549: 3,768 assertions / 207 test cases; Android arm64 passed.
- **Manual audit fixes:** commit `69430851ffe365cb28098013a6e6ad93cd9bcb46` prevents accidental auto-resume of the previous ROM after a successful picker selection, surfaces save-flush warnings, and stops AAudio on failed start/frame execution. Green CI #552: 3,780 assertions / 209 test cases (RNG seed 2465715912); Android arm64 passed.

### Current status

- [x] Native pause/resume and error path.
- [x] JNI lifecycle methods and event-driven atomic input.
- [x] SAF copy to app-private ROM storage and Android controls.
- [x] Synthetic lifecycle smoke through Catch2 and nativeSmokeTestCore/JNI.
- [x] ROM-hash keyed SRAM path test; existing P7 Flash/EEPROM backup tests remain in suite.
- [x] Device install/verification scripts, architecture documentation, static checks, and APK artifact upload (CI #549).
- [x] Manual adversarial audit and corrective fixes (CI #552).
- [ ] Dedicated README P10 closeout after latest implementation/docs CI green.

Physical Android device validation remains **unverified**. Do not claim that the picker, screen, touch, audio, lifecycle, or save persistence has been exercised on a physical phone until the user reports observations.


## Manual adversarial audit (2026-12-19)

The audit was performed manually against the P10 review-focus list. GrillMe is reserved for design interviews; no automated code-review result is claimed.

Findings and dispositions:
1. **ROM picker lifecycle:** a successful picker return could auto-resume the previous ROM, leaving the Start button unable to launch the newly selected image while the old core was running. Fixed: successful selection now clears the lifecycle auto-resume flag; cancelling the picker still resumes the previous running image.
2. **Save-flush visibility:** native pause intentionally remains paused even if save flushing fails, so its boolean can be true while lastError contains a save warning. The UI previously queried lastError only on a false return. Fixed: pause, stop and activity-lifecycle transitions now query and surface save warnings.
3. **Audio after core failure:** failed file-based start and frame execution stopped the core but could leave the AAudio stream open. Fixed: JNI stops AAudio on either failure path.
4. **Surface lifetime:** SurfaceHolder attach/detach and frame presentation share the native mutex; surfaceDestroyed waits for the active frame before releasing ANativeWindow. No change required.
5. **Concurrency/input:** a single executor and frameInFlight guard prevent overlapping frames; event-driven atomic input snapshots avoid per-frame JNI input calls. No change required.
6. **ROM import/storage:** imports are size-bounded, copied to a temporary app-private file, SHA-256 named, and renamed only after a complete copy. No provider URI grant is retained. Save-path errors are now covered by Catch2.
7. **Residual risks:** real ANativeWindow/AAudio callback behavior, device-specific audio availability, touchscreen feel, performance/thermal behavior, and physical save persistence cannot be established by host tests or APK compilation. Physical-device validation remains unverified. Periodic save flushes are synchronous and may cause brief frame-time spikes.

### Latest verification checkpoint

- CI #551, run ID `50503562356`: [success](https://github.com/Junepo9/DSDOU/actions/runs/50503562356), RNG seed `1112033244`, 3,780 assertions in 209 test cases, Android arm64 APK passed.
- The latest audit-fix implementation is green in CI #552. The architecture/plan documentation commit `31118d364731e564eabb1713fdc9a494ced96c9d` is green in CI #553: RNG seed `648710779`, 3,780 assertions in 209 test cases, Android arm64 APK passed, and `dsdou-debug-apk` artifact uploaded (14-day retention).
- The Actions workflow uploads `dsdou-debug-apk` with 14-day retention for device testing.

### Task status

- [x] Task 1 native lifecycle/error contract.
- [x] Task 2 JNI/AAudio lifecycle boundary.
- [x] Task 3 SAF import and Android runtime controls.
- [x] Task 4 save path and JNI lifecycle smoke coverage.
- [x] Task 5 device scripts, architecture docs, static checks, and manual audit.
- [ ] Task 6 dedicated README P10 closeout after the final audit-fix CI is green.

Physical Android device validation remains **unverified** pending the user's manual test report.


### Exact latest P10 SHAs

- Runtime UI: `dd76305411bffc5b2968c7359c4802e640d33d78`.
- JNI lifecycle: `231b3597b8bc55f39126f7d2c9a421e52724cabe`.
- Native lifecycle/error contract: `a751031d6c32f09a1eadb3168f39dde0de13a93d`.
- Save-path + lifecycle smoke: `64ca4f3c1dfdc979d526f0681d3b48e6d2df3735`, with tests in `f940dda464a4f65b39fd8e931b22b6b7da8eefc5`, `36e97a82d2d605c728e28c4088b9e19705068112`, `a178e26486ee57abc376dcbf9f667cc26c4fb0f1`, `8c611894a6be66c839252b3c03be13304054c44c`, and `9d2c225574c88a342e95fc5e8b413fb556502425`.
- AAudio diagnostics: `171b50e5b73d3f8bcd7dcf258296435e8b5bbf1c`.
- Device scripts/docs: `a90e71d06138e7de0cb60f00e5cad78b114086a4`.
- Latest audited implementation HEAD: `69430851ffe365cb28098013a6e6ad93cd9bcb46`.
- P10 closeout README is intentionally not yet committed.


### Final pre-README verification

- [GitHub Actions run #553](https://github.com/Junepo9/DSDOU/actions/runs/50504197848) passed both host and Android arm64 jobs on documentation SHA `31118d364731e564eabb1713fdc9a494ced96c9d`.
- Raw Catch2: `RNG seed: 648710779`; `All tests passed (3780 assertions in 209 test cases)`.
- Artifact: `dsdou-debug-apk`, uploaded successfully with 14-day retention.
- The only remaining repository closeout step is the dedicated README-only P10 commit and its own CI run. Physical-device validation remains unverified.
