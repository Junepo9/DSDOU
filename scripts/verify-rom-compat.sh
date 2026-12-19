#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
static_checks() {
  grep -Fq 'core/rom/rom_image.cpp' app/src/main/cpp/CMakeLists.txt
  grep -Fq 'rom/rom_image.cpp' tests/host/CMakeLists.txt
  grep -Fq 'find_library(z-lib z)' app/src/main/cpp/CMakeLists.txt
  grep -Fq 'ZLIB::ZLIB' tests/host/CMakeLists.txt
  grep -Fq 'sha256Hex(copy.data(),copy.size())' app/src/main/cpp/core/memory/ds_memory_map.cpp
  grep -Fq 'loadRomFile(path,romDirectory,imported,error)' app/src/main/cpp/core/emulator.cpp
  grep -Fq 'inspectEncryption(image,size)' app/src/main/cpp/core/loader/homebrew_loader.cpp
  grep -Fq 'secureAreaBypassEntrySafe' app/src/main/cpp/core/rom/rom_image.cpp
  grep -Fq 'KEY2 is a per-session cartridge transfer stream' app/src/main/cpp/core/rom/rom_image.cpp
  grep -Fq 'Native ROM import canonicalizes raw ZIP and GZIP inputs' tests/host/p10_tests.cpp
  grep -Fq 'Native Emulator file path starts ZIP and GZIP' tests/host/p10_tests.cpp
  grep -Fq 'ROM diagnostics distinguish plaintext Secure Area ID' tests/host/p10_tests.cpp
  grep -Fq 'P10 legacy FNV save is migrated' tests/host/p10_tests.cpp
  grep -Fq 'ROM compatibility hotfix (2026-12-20)' docs/architecture.md
  grep -Fq 'retail KEY1/KEY2' docs/architecture.md
}
static_checks
if [[ "${1:-}" == "--static-only" ]]; then echo "ROM compatibility static checks passed."; exit 0; fi
if [[ $# -gt 0 ]]; then echo "Usage: $0 [--static-only]" >&2; exit 2; fi
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --parallel
ctest --test-dir build/host --output-on-failure
./build/host/dsdou_host_tests --reporter compact
