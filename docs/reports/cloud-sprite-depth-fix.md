# Cloud/Corona Sprite Depth Leak Fix

## Symptom
- Flashing light / 2D corona planes showing through buildings.
- Log evidence: `[SfFlushAdd] caller=0071422A win(clouds=1) pre(5/6) post(one/one)` (cloud/corona flush during cloud window) and `[SfFlushCorona]` forcing at `0x70CF20`.

## Root cause (provable, in-scope)
- `CClouds__Render_hygiene` no-fix path (`!cloudRenderFix || !CClouds__Render_orig`) called `CClouds::Render` but restored nothing.
- `CClouds::Render` (vanilla) leaves ZTEST disabled, ZWRITE disabled, additive ONE/ONE blend, and its cloud/sprite raster bound on stage 0. The hygiene comment incorrectly claimed "Nothing forced on this path — no restore to protect".
- Result: when master cloud fix was off, depth/blend/stage-0 state leaked past the cloud pass, so 2D cloud/corona billboards could draw over walls / flicker.
- Secondary defect: fix path saved stage-0 texture unconditionally but restored it only under `cloudStage0FixOn` (while still always releasing the AddRef'd device texture). That leaked the cloud atlas onto stage 0 when `cloudRenderFix=1` but `cloudStage0FixOn=0`.

## Change (src/core/main_scene.cpp only)
- No-fix path: save stage-0 raster/dev tex, ZTEST/ZENABLE/ZFUNC, ZWRITE/vertex-alpha/src/dst blend; run original under existing SEH + cloud producer window; restore all three layers; restore stage-0 tex; release AddRef'd dev tex.
- Fix path: make stage-0 texture restore unconditional (matches unconditional save/AddRef+Release). Shader/stage neutralization remains gated by `cloudStage0FixOn`.

## Not changed
- Race wiring untouched (`RaceModes_Tick` remains in `RenderScene_before`; race render remains in `RenderEffects_hook`).
- `legacyFaithful` behavior untouched.
- No manual c22/c23 uploads; no render-state changes outside cloud hygiene.

## Validation
- `python tools/fast_build.py --fastest` (see command output in task log).

## Build result
- `python tools/fast_build.py --fastest` failed before link due to unrelated dirty-worktree compile errors in `src/render/spriteFlushShield.cpp` (`spriteFlushCoronaAtlasReceipt` arg-count mismatch). No errors in `src/core/main_scene.cpp`.
- ASI not produced by this run (link not reached). Existing deployed ASI (if any) unchanged by this failed build.
