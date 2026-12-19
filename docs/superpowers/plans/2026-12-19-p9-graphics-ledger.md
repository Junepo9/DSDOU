# P9 Execution Ledger

**Base:** P8 final commit `26fbfa729ac35d3dbd8ad91c7076e7c91e6688c7` (Actions #431 / run 50474019386).  
**Working branch:** `main` — Ruling: remain on main because the user explicitly directed scoped commits to main; this overrides the generic branch-isolation default.  
**Plan:** [2026-12-19-p9-graphics.md](2026-12-19-p9-graphics.md)

## Verified baseline

- P8 host: RNG seed 3896450290; 1,842 assertions in 167 test cases.
- P8 Android: arm64 APK build passed.
- P8 final Actions URL: https://github.com/Junepo9/DSDOU/actions/runs/50474019386

## P9 work recorded

- [x] GBATEK research: affine BG/OBJ, 3D geometry commands, matrix stack, I/O map, polygon attributes, texture formats/attributes and VRAM slot allocation.
- [x] Engine A/B affine register banks and affine BG transforms.
- [x] Extended affine bitmap and 16-bit tile-map/palette sampling.
- [x] Affine OBJ inverse transforms and double-size bounds.
- [x] WIN0/WIN1/outside and normal OBJ-window masks.
- [x] BG blending, brightness, mosaic and semi-transparent OBJ target gating.
- [x] Engine B BG mode parity subset.
- [x] Dedicated 3D FIFO parser, matrix modes/stacks, 4x4/4x3/3x3 operations, primitive assembly, culling, Z-buffer and viewport subset.
- [x] ARM9 3D MMIO, clear plane and Engine A BG0 composition.
- [x] A3I5/A5I3/direct texture sampler and texture/palette VRAM slots.
- [x] Tests added for affine BG/OBJ, windows, blend/mosaic, Engine B, FIFO, matrix, triangle/quad, Z-buffer and texture paths.
- [x] Synthetic P9 homebrew fixture and native P9 graphics smoke path added.
- [ ] Full host/Android verification on latest P9 commit.
- [x] Correct coordinate-matrix stack capacity to 31 entries and add explicit FIFO invalid-padding / recognized-unsupported command tests (commits `41e43dd6529b74d442685fdaea56483259e1ba46`, `be67d8a8c694827471073ff471830f8639f19165`).
- [ ] Adversarial whole-branch audit and one fix pass.
- [ ] docs/architecture.md coverage matrix and scripts/verify-p9.sh.
- [ ] Dedicated README P9 commit and its own green CI run.

## Rulings / explicit limitations

- Ruling: only documented graphics subsets are implemented; unsupported registers, commands and modes are reported or left transparent rather than silently claimed as complete.
- Ruling: 3D clipping is limited to positive W, normalized depth and viewport-bounded rasterization; full polygon clipping/perspective-correct texture interpolation are deferred.
- Ruling: supported 3D texture formats are A3I5, A5I3 and direct color; compressed 4x4 and other indexed formats are deferred.
- Ruling: normal OBJ-window masks are implemented; affine OBJ-window sprites remain unsupported.
- Ruling: affine extended bitmap and 16-bit tile-map modes are implemented for the documented subset; other extended BG variants are deferred.
- Ruling: full 3D fog, toon shading, edge marking, shadow polygons, alpha test, W-buffer, full polygon modes and all vertex/normal/light commands remain unsupported.
- Ruling: Engine A mode 6 BG2 large bitmap and Engine B mode 6 remain unsupported.
- Ruling: no Nintendo firmware, BIOS, commercial ROM, logo, key or proprietary source is bundled.

## Verification blocker

Run #516 (run ID `50484426326`, attempt 2) and subsequent #517/#518 runs terminate before any workflow step: job summaries contain `steps=null`, step-list calls return `[]`, `logs_url=null`, and job-log downloads return 404. The workflow itself is active, has `push`, `pull_request`, and `workflow_dispatch` triggers, and both jobs specify `ubuntu-latest`. The repository is private. These fields prove no source build/test command ran; they do not expose a definitive billing-limit or `startup_failure` reason. Check Actions run banners and repository/owner Billing → Actions minutes/spending limit before treating this as a runner outage. Do not claim P9 tests or APK pass until both jobs execute and raw Catch2 output is available.

## TDD / debugging notes

- The 3D FIFO triangle test was added before the geometry-engine implementation and initially failed at the unmapped FIFO path.
- Several 2D regression tests exposed fixture issues (VRAM requires halfword/word accesses; palette indices must match tile data; affine matrix carrier OAM entries must be disabled). Fixes were made from the observed failures.
- The incomplete-type build issue was traced to `unique_ptr<GeometryEngine>` in `DsMemoryMap`; the destructor is now declared in the header and defined out-of-line after including the complete type.
- Because Actions runners are currently not allocated, latest red/green verification is pending. Do not infer green status from code inspection.


## Additional P9 audit finding (2026-12-19)

- GBATEK's coordinate/directional matrix stack has 31 valid stored entries (0–30). The implementation guard previously capped pushes at 30; updated to allow 31, with a regression test that asserts no GXSTAT stack error for pushes 1–31 and an error on push 32. A separate FIFO test asserts invalid packed command IDs are NOP padding while the recognized-but-unimplemented NORMAL command sets the explicit unsupported flag.
- These tests were committed, but Actions could not execute them due the no-step runner failure. The expected red/green behavior has therefore not been observed in CI; this remains an unverified source change.
- Architecture document current milestone label reconciled to P9 while retaining P6 as historical context (commit `67cee7a0f48547c3bbf97ef37de812d488c4f854`).
