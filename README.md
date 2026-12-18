# DSDOU

DSDOU is a clean-room Nintendo DS emulator research project targeting Android 10 (API 29) and newer. The Android application uses a Kotlin lifecycle/UI shell and a native C++17 core through JNI.

## Current status: P0 platform skeleton

The initial commit establishes the Android project structure, native shared library, explicit JNI registration, and lifecycle boundary. It is **not an emulator**: ROM loading, CPU execution, memory mapping, GPU, audio, input, and AOT translation are not implemented.

## Targets

- Minimum Android version: Android 10 / API 29
- Target SDK: 29
- Primary ABI: `arm64-v8a`
- Native library: `libdsdou.so`
- Kotlin package: `com.dsdou`
- JNI bridge class: `com.dsdou.EmulatorController`
- App-private data root: `files/dsdou/`

## Build

Open this repository in Android Studio with Android SDK Platform 35, Android NDK 26, and CMake 3.22.1 installed. Sync Gradle and build the `app` configuration for `arm64-v8a`. The host test project is independent of Android and is documented with P1.

## Legal and implementation policy

No Nintendo BIOS/firmware/commercial ROMs included or distributed; not affiliated with Nintendo. No encryption keys or copyrighted assets/code are bundled. Testing uses hand-crafted instructions and self-built or freely licensed test material only. Users are responsible for ensuring they have rights to any data they supply.

The MIT license applies only to DSDOU's own original source and documentation, not Nintendo IP or third-party works. Executable memory must follow W^X; simultaneous writable-and-executable mappings are not part of the production design.
