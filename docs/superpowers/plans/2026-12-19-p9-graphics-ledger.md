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


## CI recovery and compile blockers (2026-12-19)

- Repository metadata now reports `private=false`. Run #521 (`50493119028`) allocated both standard GitHub-hosted runners, executed checkout/toolchain/SDK steps, and exposed compile failures rather than failing before job steps. This confirms the earlier runner-startup problem is resolved; the exact billing cause remains an inference, not a proven API diagnosis.
- Run #521 found a pre-existing P7 smoke scope error (`arm7` used without a local binding), plus P9 renderer compilation errors: texture/palette VRAM accessors were private despite being called by the graphics implementation, and the blend-register array argument had the wrong C++ type. Corrections were committed as `51eff9bcefdd6e5a0d2693d6aed1875482d08f34`, `8fb66f1e2e7f0170358134f0baa3404562128184`, and `7433947f666b707681193a21252b8162c0090764`.
- Run #524 (`50493294344`) confirmed host and Android jobs execute, but host compilation still rejected the texture VRAM accessors because only the extended BG palette accessor had been made public. The follow-up makes all four GPU read accessors public, removes an unused P9 ARM7 binding, and wires `runP9IntegrationSmoke()` into Catch2 as a dedicated host test. Verification remains pending on the next run.


## Run #526 findings and next corrections (2026-12-19)

- Run #526 (`50493679759`) completed the Android arm64 APK build successfully and compiled the host test binary. Host CTest ran all 196 tests; 190 passed and 6 failed. The new P9 synthetic 2D/3D integration smoke test passed.
- Four failures were P6 regression/expectation issues: the BG affine matrix power-on state was zero instead of the documented identity (`PA=PD=0x0100`); the old VRAMCNT test still rejected A-MST3 texture mapping, which P9 now implements. The code now initializes Engine A/B BG2/BG3 affine matrices to the hardware identity values and updates the VRAM test to accept A-MST3 while continuing to reject unsupported H/I routes.
- One P9 3D FIFO test incorrectly used a 16-bit VRAMCNT write; VRAMCNT is 8-bit, so the fixture now uses `write8`. The affine OBJ failure now checks the four OAM matrix carrier halfwords before evaluating output, to distinguish OAM fixture/mapping from renderer transform behavior. These changes await CI.
- Source basis for affine defaults: Nintendo NITRO Programming Manual v1.62, BG Rotation/Scaling register table (PA/PD initial value 0x0100); GBATEK DS Video BG Modes/Control and DS Memory Control - VRAM confirm extended bitmap BG modes and A/B/C/D MST3 texture mapping. See https://problemkaputt.de/gbatek-ds-video-bg-modes-control.htm and https://problemkaputt.de/gbatek-ds-memory-control-vram.htm.


## Run #527 findings and audit notes (2026-12-19)

- Run #527 (`50494020869`) host build succeeded and CTest ran all 196 tests; 194 passed and two fixtures failed. Android arm64 job completed successfully. The remaining VRAMCNT test was stale: GBATEK lists VRAM H MST2 as Engine B BG extended palette, which this implementation supports. The test now expects H MST2 to be accepted while I MST3 remains rejected.
- The affine OBJ matrix carrier halfwords were all read back correctly. The actual failure came from OAM entries 4-127 remaining zero-initialized and therefore active as ordinary sprites, overlaying the affine sprite. The fixture now explicitly disables all unused entries.
- Manual adversarial audit against GBATEK color effects found an architectural gap: current 2D composition resolves/blends BGs before OBJ composition. Consequently a BG cannot use an OBJ as its next-lower BLDCNT second target, and normal OBJ first-target brightness/alpha effects are not fully integrated. Semi-transparent OBJ forced-alpha behavior is handled separately. This requires a unified top-most/next-lower layer compositor and targeted priority/BLDCNT tests; it remains open, not claimed complete. Reference: https://problemkaputt.de/gbatek-lcd-i-o-color-special-effects.htm.


## Run #528 — first fully green P9 CI revision

- Commit `bd5787a2fb14444e132603d543d9678a2d057b2b` passed both CI jobs in run #528 (`50494214275`): host core tests and Android arm64 APK build. Raw Catch2 output: `RNG seed: 3376771594`; `All tests passed (3216 assertions in 196 test cases)`.
- This is a green checkpoint, not P9 closeout. Remaining tasks include fixed golden framebuffer hashes (current checks only compare repeat renders), full 2D BG/OBJ target ordering for BLDCNT, additional OBJ/window and malformed texture/palette edge cases, final docs audit and README P9 closeout.
- Current commit adds diagnostic hash output for representative affine BG, WIN0, BG alpha blend, A3I5 quad, and the full P9 integration top/bottom framebuffers. The next green run will supply values to convert into fixed `REQUIRE(hash == literal)` fixtures.


## Run #529 — diagnostic hashes captured

- Commit `172948740cdecf09a2a007b0a7b28a5f9897557a` passed host and Android jobs in run #529 (`50494532484`). Host raw Catch2: `RNG seed: 630755780`; `All tests passed (3216 assertions in 196 test cases)`.
- Diagnostic FNV-1a framebuffer values captured from that run: affine BG `0x965073faa3688383`, WIN0 `0x7feeef8720240383`, BG alpha blend `0xc677a3fb67d6c383`, A3I5 quad `0x3453941dfc50a3ca`, integration top `0x21b3461340d95458`, integration bottom `0xab2bfd62024d8383`.
- This commit replaces diagnostic printing with fixed `REQUIRE` assertions, updates `docs/architecture.md` with the exact coverage/limitations and hashes, and extends `scripts/verify-p9.sh` to check the fixtures and smoke signature. It still does not close P9: mixed BG/OBJ BLDCNT target ordering and more texture/window edge cases remain.


## Mixed OBJ effect completion and priority edge tests (2026-12-19)

- Renderer now applies BLDCNT first-target alpha and brightness effects to normal OBJ pixels. Semi-transparent OBJ remains a forced alpha first target independent of BLDCNT effect mode, and tests now verify it renders normally when no second target is selected.
- Added tests for normal OBJ alpha/brightness first-target paths and WIN0 precedence over an overlapping normal OBJ-window region. The known inverse case—BG first target blending against an OBJ as the next-lower second target—still requires unified BG/OBJ layer ordering and remains deferred pending a broader compositor change.
- These changes are based on GBATEK LCD I/O Color Special Effects (OBJ first-target bit, second-target priority rule, and forced semi-transparent OBJ behavior): https://problemkaputt.de/gbatek-lcd-i-o-color-special-effects.htm.


## Texture palette and alpha edge coverage (2026-12-19)

- Added A5I3 palette-index-zero/5-bit-alpha coverage, direct-color texture alpha-bit clear/set coverage, and an unallocated texture-palette slot test that requires explicit unsupported-texture state and verifies the clear plane remains visible.
- Updated architecture and `verify-p9.sh` to record and assert these texture edge cases. These are clean-room synthetic VRAM fixtures; no retail assets are used.


## Run #532 — texture edge suite green

- Commit `3a80153b0953ee1cb3678ea960a9c0dd1fa12d35` passed both jobs in run #532 (`50495358725`). Raw Catch2: `RNG seed: 186974715`; `All tests passed (3732 assertions in 201 test cases)`.
- A5I3 palette index zero and alpha, direct-color alpha clear/set, and unallocated texture-palette slot handling now have synthetic tests. This follow-up adds a malformed FIFO case: an incomplete COLOR command is followed by invalid padding bytes, retains pending/busy state until the parameter arrives, then drains NOP padding without flagging an unsupported command.
