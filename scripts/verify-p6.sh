#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
HOST_BUILD_DIR="${HOST_BUILD_DIR:-build/host}"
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
grep -q 'nativeSmokeTest' "$HOST_BUILD_DIR/dsdou-strings.txt"
echo "P6 verification passed: host tests, arm64 APK, libdsdou.so, and JNI registration string."
