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

Recent Actions runs (for example #500–#503) terminate before runner allocation: GitHub job metadata reports `runner_id=0`, empty `runner_name`, zero steps and no downloadable job logs. This is an Actions runner/provisioning failure, not evidence of a source build failure or success. Do not claim P9 tests or APK pass until a run actually executes both jobs and exposes raw Catch2 output.

## TDD / debugging notes

- The 3D FIFO triangle test was added before the geometry-engine implementation and initially failed at the unmapped FIFO path.
- Several 2D regression tests exposed fixture issues (VRAM requires halfword/word accesses; palette indices must match tile data; affine matrix carrier OAM entries must be disabled). Fixes were made from the observed failures.
- The incomplete-type build issue was traced to `unique_ptr<GeometryEngine>` in `DsMemoryMap`; the destructor is now declared in the header and defined out-of-line after including the complete type.
- Because Actions runners are currently not allocated, latest red/green verification is pending. Do not infer green status from code inspection.
