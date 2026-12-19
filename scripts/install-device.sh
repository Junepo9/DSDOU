#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
ADB="${ADB:-adb}"
APK="app/build/outputs/apk/debug/app-debug.apk"
LOG_DIR="${LOG_DIR:-build/device}"
mkdir -p "$LOG_DIR"

if ! command -v "$ADB" >/dev/null 2>&1; then
  echo "adb was not found. Install Android platform-tools and ensure adb is on PATH." >&2
  exit 1
fi
if ! command -v gradle >/dev/null 2>&1; then
  echo "gradle was not found. Install Gradle 8.9 and ensure gradle is on PATH." >&2
  exit 1
fi

gradle --no-daemon :app:assembleDebug
test -f "$APK"

ADB_ARGS=()
if [[ -n "${ANDROID_SERIAL:-}" ]]; then
  ADB_ARGS=(-s "$ANDROID_SERIAL")
fi
adb_cmd() { "$ADB" "${ADB_ARGS[@]}" "$@"; }

echo "Connected Android devices:"
adb_cmd devices -l
adb_cmd get-state >/dev/null

LOG_FILE="$LOG_DIR/dsdou-$(date +%Y%m%d-%H%M%S).log"
adb_cmd logcat -c || true
adb_cmd logcat -v time -s DSDOU:I AndroidRuntime:E > "$LOG_FILE" &
LOGCAT_PID=$!
cleanup() {
  kill "$LOGCAT_PID" 2>/dev/null || true
  wait "$LOGCAT_PID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

adb_cmd install -r "$APK"
adb_cmd shell am force-stop com.dsdou || true
adb_cmd shell monkey -p com.dsdou 1

echo "DSDOU launched. Logcat is being saved to: $LOG_FILE"
echo "Use the app to pick your lawful homebrew .nds file and test start/pause/resume/stop."
echo "Press Ctrl+C to stop log capture."
wait "$LOGCAT_PID"
