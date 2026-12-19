# ROM compatibility hotfix plan

Date: 2026-12-20  
Repository: Junepo9/DSDOU  
Baseline: P10 user-reported CI run #555, commit `1b2855d676ad68b0968b4c26a95dda10d65e79c2`.

## Scope and invariants

Keep all compatibility logic in ROM format/import, loader normalization, and cartridge-device layers. Do not change the ARM interpreter, AOT, GPU, audio, or deterministic scheduler. Preserve the `startImage()` candidate transaction contract and file-based `start(path)` stopped-on-failure behavior. Preserve P0–P10 golden framebuffer/audio tests and current save-path behavior until a tested identity migration exists.

## Landed slices

| Slice | Commit | State |
|---|---|---|
| Dynamic cartridge backing, 512 MiB safety cap | `68de6b4bb65fd8a6a0932a585828625176edeeb0` | Implemented |
| >16 MiB cartridge regression | `5ea8e1318b9261adac4257db96941bf63e8701a4` | Added; CI pending |
| Patched CRC/logo and DSi unit-code tolerance | `6a981551ad0b0c6c2d329b1866ef985303fa2b1f` | Implemented |
| Header compatibility regression expectations | `ea8f59f1dd4e10fda022beda0dcb1461066c092f` | Added; CI pending |
| SAF ZIP/GZIP magic sniff and extraction | `4ab4eda0d8c24e1ad556004288977efa81d6f564` | Implemented; Android CI pending |
| Cartridge init sub-reason field | `e2dba41eddf962da5bfc94b70b8850e5057d05bc` | Implemented |
| Cartridge backing rejection reasons | `e061287f627d3627a90fb2258a5c3cf2fbd8c73d` | Implemented |
| Loader logcat diagnostics and reason propagation | `0648095593ae7a01532883a59c77f6ac58052826` | Implemented |
| Architecture policy and gap record | `27d44b30397f66c4a03dac4db532e2166d2181f2` | Implemented |

## Remaining required work

1. Add a native ROM format layer for raw, ZIP and GZIP files used by `Emulator::start(path)`; keep bounded streaming, magic detection, largest valid NDS selection, temp files and atomic rename.
2. Add XZ/BZIP2 decoder support only after confirming portable Android/host dependencies and licenses. Detect 7z/RAR and give explicit unsupported-decoder diagnostics until a permissive dependency is integrated.
3. Implement a non-destructive normalized image representation: clamp virtual cartridge reads, preserve the supplied source image, and handle trimmed/overdumped payloads only where safe. Do not synthesize executable bytes or redirect unsafe load addresses silently.
4. Make missing/short FNT/FAT/overlay metadata non-fatal with empty safe defaults. Keep actual executable-section bounds fatal when required bytes are absent.
5. Detect Secure Area/KEY1 and DSi KEY2 encryption and report exact status. Do not claim decryption or retail compatibility without independent known-answer tests and user-provided legally obtained key material. Do not bundle Nintendo BIOS, proprietary key tables, or commercial ROMs.
6. Introduce canonical normalized SHA-256 as an explicit ROM identity used by saves and future AOT cache paths. Provide a migration plan for existing P10 FNV-named save files before changing paths.
7. Add synthetic tests for ZIP/GZIP (including renamed archives), zeroed logo/CRC, DSi unit code, trimmed/overdumped sizes, >16 MiB, encrypted-header diagnostics, failed-load transaction safety, and runFrame instruction progress after initialization.
8. Run host Catch2 and Android arm64 APK CI after each scoped commit. Verify both CMake source lists remain equivalent. Add `scripts/verify-rom-compat.sh` and call it from CI.
9. Update README only after the final implementation commit and successful CI; include exact run URL, raw Catch2 summary, artifact, tested fixtures and explicit encryption limitations.

## Current verification status

No post-hotfix CI success has been established yet. The first Actions run observed for intermediate commit `4ab4eda0d8c24e1ad556004288977efa81d6f564` (run ID `50511094438`) was cancelled by later pushes. Do not treat this as a passing run. P0–P10 baseline is unchanged in intent, but regression preservation remains unverified until a complete CI run passes.
