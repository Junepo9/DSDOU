#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
HOST_BUILD_DIR="${HOST_BUILD_DIR:-build/host}"
ANDROID_BUILD_DIR="${ANDROID_BUILD_DIR:-build/android-arm64}"

cmake -S tests/host -B "$HOST_BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$HOST_BUILD_DIR" --parallel
ctest --test-dir "$HOST_BUILD_DIR" --output-on-failure

if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
  : "${ANDROID_HOME:?Set ANDROID_HOME or ANDROID_NDK_HOME first}"
  ANDROID_NDK_HOME="$ANDROID_HOME/ndk/26.3.11579264"
fi
: "${ANDROID_NDK_HOME:?NDK 26 path is required}"
test -f "$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
cmake -S app/src/main/cpp -B "$ANDROID_BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build "$ANDROID_BUILD_DIR" --parallel

LIB="$ANDROID_BUILD_DIR/libdsdou.so"
test -f "$LIB"
nm -D "$LIB" | grep -q JNI_OnLoad
strings "$LIB" | grep -q nativeSmokeTest
echo "P1 verification completed."
