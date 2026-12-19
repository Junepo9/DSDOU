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
