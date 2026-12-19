#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
HOST_BUILD_DIR="${HOST_BUILD_DIR:-build/host}"

static_checks() {
  bash -n scripts/verify-p10.sh scripts/verify-rom-compat.sh scripts/install-device.sh
  bash scripts/verify-rom-compat.sh --static-only
  local controller="app/src/main/java/com/dsdou/EmulatorController.kt"
  local activity="app/src/main/java/com/dsdou/MainActivity.kt"
  local jni="app/src/main/cpp/jni/jni_bridge.cpp"
  local smoke="app/src/main/cpp/core/smoke_test.cpp"

  grep -Fq 'Intent.ACTION_OPEN_DOCUMENT' "$activity"
  grep -Fq 'File(filesDir, "dsdou/roms")' "$activity"
  grep -Fq 'MessageDigest.getInstance("SHA-256")' "$activity"
  grep -Fq 'File(filesDir, "dsdou/saves")' "$activity"
  grep -Fq 'SurfaceHolder.Callback' "$activity"
  grep -Fq 'surfaceDestroyed' "$activity"
  grep -Fq 'nativePause' "$controller"
  grep -Fq 'nativeResume' "$controller"
  grep -Fq 'nativeLastError' "$controller"
  grep -Fq 'nativeAudioAvailable' "$controller"
  grep -Fq 'nativePause' "$jni"
  grep -Fq 'nativeResume' "$jni"
  grep -Fq 'nativeLastError' "$jni"
  grep -Fq 'nativeAudioAvailable' "$jni"
  grep -Fq 'resumeAfterLifecyclePause = false' "$activity"
  grep -Fq 'Paused (save warning)' "$activity"
  grep -Fq 'Stopped (save warning)' "$activity"
  grep -Fq 'const_cast<char*>("nativePause"),const_cast<char*>("()Z")' "$jni"
  grep -Fq 'const_cast<char*>("nativeResume"),const_cast<char*>("()Z")' "$jni"
  grep -Fq 'const_cast<char*>("nativeLastError"),const_cast<char*>("()Ljava/lang/String;")' "$jni"
  grep -Fq 'const_cast<char*>("nativeAudioAvailable"),const_cast<char*>("()Z")' "$jni"
  grep -Fq 'runP10LifecycleSmoke()' "$smoke"
  grep -Fq '&&runP10LifecycleSmoke()' "$smoke"
  grep -Fq 'frameCount_-lastBackupFlushFrame_>=300u' app/src/main/cpp/core/emulator.cpp
  grep -Fq 'encrypted retail Secure Area/Key1 access is unsupported' app/src/main/cpp/core/p7/p7_components.h
  grep -Fq 'P10 native JNI smoke covers pause and resume lifecycle' tests/host/p10_tests.cpp
  grep -Fq 'P10 emulator pause flushes ROM-hash keyed SRAM save' tests/host/p10_tests.cpp
  grep -Fq 'P10 pause exposes an unwritable backup directory' tests/host/p10_tests.cpp
  grep -Fq 'concurrency:' .github/workflows/ci.yml
  grep -Fq 'cancel-in-progress: true' .github/workflows/ci.yml
  if grep -q 'paths-ignore' .github/workflows/ci.yml; then
    echo "CI must not skip documentation/README verification with paths-ignore" >&2
    exit 1
  fi

  for source in \
    'emulator.cpp' \
    'smoke_test.cpp' \
    'audio/audio_backend.cpp' \
    'memory/ds_memory_map.cpp' \
    'gpu/software_renderer.cpp' \
    'gpu/geometry_engine.cpp'; do
    grep -Fq "$source" app/src/main/cpp/CMakeLists.txt
    grep -Fq "$source" tests/host/CMakeLists.txt
  done
  test -x scripts/install-device.sh
}

static_checks
if [[ "${1:-}" == "--static-only" ]]; then
  echo "P10 static contract checks passed."
  exit 0
fi
if [[ $# -gt 0 ]]; then
  echo "Usage: $0 [--static-only]" >&2
  exit 2
fi

cmake -S tests/host -B "$HOST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HOST_BUILD_DIR" --parallel
ctest --test-dir "$HOST_BUILD_DIR" --output-on-failure
"$HOST_BUILD_DIR/dsdou_host_tests" --reporter compact

if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
  : "${ANDROID_HOME:?Set ANDROID_HOME or ANDROID_NDK_HOME to build Android}"
  ANDROID_NDK_HOME="$ANDROID_HOME/ndk/27.0.12077973"
fi
test -f "$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
: "${ANDROID_HOME:?ANDROID_HOME is required by the Android Gradle build}"
gradle --no-daemon :app:assembleDebug
APK="app/build/outputs/apk/debug/app-debug.apk"
test -f "$APK"
LIB="$(find app/.cxx app/build -type f -name libdsdou.so -path '*arm64-v8a*' -print -quit 2>/dev/null || true)"
test -n "$LIB"
test -f "$LIB"
case "$(uname -s)" in
  Linux) NDK_HOST_TAG="linux-x86_64" ;;
  Darwin) NDK_HOST_TAG="darwin-x86_64" ;;
  *) echo "Unsupported host OS for NDK llvm-nm" >&2; exit 1 ;;
esac
NM="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$NDK_HOST_TAG/bin/llvm-nm"
if [[ ! -x "$NM" ]]; then NM="$(command -v llvm-nm || command -v nm)"; fi
if ! "$NM" -D "$LIB" > "$HOST_BUILD_DIR/dsdou-symbols.txt" 2>/dev/null; then
  "$NM" "$LIB" > "$HOST_BUILD_DIR/dsdou-symbols.txt"
fi
grep -q 'JNI_OnLoad' "$HOST_BUILD_DIR/dsdou-symbols.txt"
strings "$LIB" > "$HOST_BUILD_DIR/dsdou-strings.txt"
for symbol in nativeSmokeTest nativePause nativeResume nativeLastError nativeAudioAvailable; do
  grep -q "$symbol" "$HOST_BUILD_DIR/dsdou-strings.txt"
done

echo "P10 verification passed: host Catch2, Android arm64 APK, SAF/JNI contracts, lifecycle smoke, save path, and source parity."
