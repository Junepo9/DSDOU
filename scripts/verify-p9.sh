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
grep -q 'runP9IntegrationSmoke' "$HOST_BUILD_DIR/dsdou-strings.txt"

grep -q 'p9_tests.cpp' tests/host/CMakeLists.txt
if grep -q 'FAIL("P9' tests/host/p9_tests.cpp; then
  echo "P9 placeholder failure remains in Catch2 tests" >&2
  exit 1
fi
grep -q 'runP9IntegrationSmoke' app/src/main/cpp/core/smoke_test.cpp
grep -q '&&runP9IntegrationSmoke()' app/src/main/cpp/core/smoke_test.cpp
grep -q 'TEST_CASE("P9' tests/host/p9_tests.cpp
grep -q 'TEST_CASE("P9 synthetic 2D/3D integration smoke' tests/host/p9_tests.cpp
grep -q '0x965073faa3688383ull' tests/host/p9_tests.cpp
grep -q '0x7feeef8720240383ull' tests/host/p9_tests.cpp
grep -q '0xc677a3fb67d6c383ull' tests/host/p9_tests.cpp
grep -q '0x3453941dfc50a3caull' tests/host/p9_tests.cpp
grep -q '0x21b3461340d95458ull' tests/host/p9_tests.cpp
grep -q '0xab2bfd62024d8383ull' tests/host/p9_tests.cpp
grep -q 'P9 A5I3 texture uses the low three palette bits' tests/host/p9_tests.cpp
grep -q 'P9 direct-color texture honors the texel alpha flag' tests/host/p9_tests.cpp
grep -q 'P9 A5I3 reports an unallocated texture palette slot' tests/host/p9_tests.cpp
grep -q 'P9 FIFO retains an incomplete command across packed invalid padding' tests/host/p9_tests.cpp
grep -q 'bool runP9IntegrationSmoke(uint64_t\* topHash=nullptr,uint64_t\* bottomHash=nullptr);' app/src/main/cpp/core/smoke_test.h

# The same production graphics/memory/smoke units must compile in both targets.
for source in \
  'core/gpu/software_renderer.cpp' \
  'core/gpu/geometry_engine.cpp' \
  'core/memory/ds_memory_map.cpp' \
  'core/smoke_test.cpp'; do
  grep -q "$source" app/src/main/cpp/CMakeLists.txt
  grep -q "$source" tests/host/CMakeLists.txt
done

echo "P9 verification passed: host Catch2 suite, arm64 APK, JNI registration, 2D/3D integration smoke, texture slots, and host/Android source parity."
