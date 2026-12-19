# P10 Android Runtime Design

**Status:** Approved by the user's explicit P10 implementation brief; implementation proceeds inline on main as explicitly requested.

## Intent
Turn the existing Android shell into a usable homebrew runtime: import a user-selected NDS image through SAF, launch/pause/resume/stop it without blocking the UI thread, present both DS screens, accept touch and physical/on-screen controls, surface native errors, and persist cartridge backup data under app-private storage.

## Goals
- SAF selection of .nds documents and safe copy to files/dsdou/roms/; persistent URI permission is unnecessary because the app owns its copied file.
- A serialized single-thread executor owns native start/frame/pause/resume/stop/shutdown operations. UI and SurfaceHolder callbacks remain on the main thread.
- Top and bottom 256×192 screens are presented vertically as a 256×384 buffer; touchscreen coordinates map to the bottom screen.
- Expose core state and actionable native error text to Kotlin.
- Preserve existing SRAM/Flash/EEPROM profile detection and FNV-1a ROM-keyed files/dsdou/saves/<rom-hash>.sav; flush on pause, stop, shutdown, ROM replacement, and every 300 completed frames (approximately five seconds at 60 fps).
- Provide touch/gamepad controls, AAudio lifecycle handling, device install/logcat script and honest manual test instructions.

## Non-goals
No retail ROM/BIOS/firmware/key support, no copyrighted assets, no full DS hardware-parity work, no save states, and no claim of physical-device validation until the user runs the checklist.

## Approaches
1. Chosen: SAF import to app-private ROM file + serialized native lifecycle executor. This avoids keeping provider URI grants alive, gives native code a stable seekable path, and prevents UI-thread file reads or frame execution. All native lifecycle calls are serialized with frame execution.
2. Keep a persisted SAF URI and read through a file descriptor. This saves a copy but requires descriptor lifetime and provider behavior handling in JNI; it complicates restart and error recovery.
3. Stream ROM data through repeated JNI calls. Rejected because it adds cross-language overhead and makes large-image loading fragile.

The existing Kotlin single-thread executor and native mutex are retained. No new Android dependency is needed. Native Emulator gains explicit pause/resume and a last-error string. JNI exposes those methods plus audio availability. AAudio remains a callback-driven ring-buffer backend; audio absence is a non-fatal user-visible warning.

## Constraints
- Android minSdk 29, targetSdk 29, arm64-v8a, C++17, NDK 27.0.12077973, CMake 3.22.1.
- Preserve libdsdou.so, package com.dsdou, existing P0–P9 behavior and CI concurrency.
- Synthetic homebrew fixtures only in tests; user supplies lawful images.
- No per-frame JNI input calls; input updates are event-driven snapshots.
- Surface is valid only between SurfaceHolder created/destroyed callbacks; detach under the native presentation lock before destruction returns.

## Acceptance
Host Catch2 and Android arm64 APK jobs green with raw Catch2 output; JNI registration and Kotlin/native method parity checked; device instructions published. Physical-device checks remain unverified until the user reports results.

## References
- Android SAF: https://developer.android.com/training/data-storage/shared/documents-files
- SurfaceView lifecycle: https://developer.android.com/reference/android/view/SurfaceView
- SurfaceHolder callback lifetime: https://developer.android.com/reference/android/view/SurfaceHolder.Callback
- AAudio lifecycle and error handling: https://developer.android.com/ndk/guides/audio/aaudio/aaudio
