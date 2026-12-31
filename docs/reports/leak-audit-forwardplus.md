# Leak / backend hardening audit — Forward+ cluster pipeline

Scope: `src/render/forwardplus.cpp`, `fp_upload.cpp`, `fp_collect.cpp`,
`fp_cull.cpp`, `fp_debug.cpp`, `fp_internal.h`. Focus: tile atlas
texture/surface/RT creation-release, stage-5 hand-back refcounts, constant
cache / publish pairing (`g_fpConstValid` / `s_fpConstantsPublished`), device
reset/teardown invalidation, lock/unlock cleanup, SEH, NaN/finite guards, tile
bounds, null paths.

## Verdict

The steady-state path was already structurally sound (double-buffer flip only
after a successful upload, cache invalidated on reset and after `CollectLights`,
bounded lifecycle receipts, device-teardown poison path). Seven hardening gaps
were fixed: a reset that did not drop the atlas/constant pairing state,
un-zeroed atlas halves left live on a failed init lock, NaN-permissive
projection/camera guards, unguarded per-frame SEH reads of the game light
globals, non-finite light positions accepted by `CollectLights`, an
unchecked `RwMatrixInvert` failure in scene-camera matrix build, and missing
half/null guards on the atlas pair. No default behavior, receipt text, cap or
`legacyFaithful` path changed.

## Verified clean (no change)

- **Atlas pair lifecycle**: `EnsureFPResources` creates A then B; a B failure
  releases A and retries next frame. `ForwardPlus_ReleaseResources` releases
  both textures, the saved stage-5 reference and the debug VBs; the
  `FpDeviceTeardown` path (device pointer cleared or `RtlDllShutdownInProgress`)
  intentionally poisons pointers without COM `Release` and still clears the
  debug VBs via `FpDbgForgetVBs`.
- **Stage-5 hand-back**: `FpSaveStage5` stores an AddRef'd previous texture
  once per frame; `FpRestoreStage5` restores only if stage 5 still holds the
  atlas (never clobbers a later rebind), then releases the saved reference on
  every path (restored, skipped, or dev == NULL). Disabled/non-oversize branches
  of `ForwardPlus_SetConstants` and the frame boundary in
  `ForwardPlus_CullAndUpload` all call it.
- **Upload/flip pairing**: `UploadTileTexture` unlocks on its single success
  path (no early return between `LockRect` and `UnlockRect`) and
  `FpOnTileUploadFailed` keeps the previously published block frame-stamped
  (or forces c45.w = 0 when nothing was ever published), so stale atlas halves
  are never paired with this frame's light counts.
- **Constant bounds/sanitization**: `UploadLightConstants` clamps against
  `g_fpGpuLightCount`, `g_fpNumLights`, `FP_MAX_LIGHTS_GPU` and
  `FP_MAX_LIGHTS`, replaces non-finite position/colour fields with 0, and
  publishes the clamped count in c45.w. `FP_MAX_LIGHTS_GPU` (32) matches the
  game's `MAX_GAME_LIGHTS`, so the 1-byte tile indices cannot wrap.
- **Debug overlay state**: `ForwardPlus_DrawClusterDebug` saves and restores
  every render state, texture-stage state, shader, declaration, FVF, stream
  source and stage-0 texture it touches, and releases every `Get*` AddRef on
  the draw path; VB creation failure releases the partial pair; `Unlock` always
  follows a successful `Lock`. Disabled / out-of-band tile sizes bail before
  any mutation.
- **Tile bounds**: `CullAndUpload` gates screens above 2048 px
  (`g_fpGridOversize` closes c45), `CullLightsToTiles` clamps `tilesX/Y` to
  128x128 and `tileIdx = (ty*128 + tx)*4` stays inside `g_fpTileData`; the
  debug overlay rejects tile sizes outside 0.85–1.15 x `FP_TILE_SIZE` and grids
  wider than the atlas.
- **Gates/receipts preserved**: `[FpAudit]`, `[FpUpload]`, `[FpCollect]`,
  `[FpCull]`, `[ForwardPlus]` throttled receipts, diag scopes, quality tier and
  oversize gates are unchanged in text and cadence.

## Fixes

1. **`fp_upload.cpp` + `fp_internal.h` — reset pairing state**: new
   `FpUploadOnRelease()` clears `s_fpConstantsPublished` and
   `s_fpForceZeroLights`; called from `ForwardPlus_ReleaseResources`. Without
   it a reset with a published block left `s_fpConstantsPublished = true`, so
   a later `LockRect` failure on the recreated atlas stamped `g_fpConstValid`
   over constants the reset had already wiped. `g_fpGridOversize` is also reset
   to false in `ForwardPlus_ReleaseResources`.
2. **`fp_upload.cpp` — un-zeroed atlas halves**: in `EnsureFPResources`, if the
   zero-init `LockRect` fails on either half the pair is released and retried
   next frame instead of publishing an atlas with random light indices.
   (`EnsureFPResources` also null-guards `dev`.)
3. **`fp_upload.cpp` — cache reuse vs force-zero**: `UploadLightConstants`
   cache hit now also requires `!s_fpForceZeroLights`.
4. **`fp_upload.cpp` — stage-5 save overwrite**: `FpSaveStage5` releases any
   stale `g_fpSavedTex5` before overwriting (defensive against a lost ref).
5. **`fp_collect.cpp` — per-frame SEH**: the `*NumLights` re-read and the
   per-light walk are now inside `__try/__except` (the probe only validated the
   addresses once); a faulting count logs `probe=seh`, a faulting walk resets
   counts and logs `probe=seh-loop`.
6. **`fp_collect.cpp` — non-finite positions**: lights with NaN/±Inf or
   out-of-range (`±1e9f`) `posX/Y/Z` are rejected up front (positive predicates,
   same pattern as radius/brightness).
7. **`fp_cull.cpp` — NaN guards and dim guard**: `screenW/screenH < 1` and
   `tilesX/Y < 1` return after clearing; `camNear/camFar` derivation requires
   finite `n/f < 1e9f`; the `proj00/proj11` gate uses positive predicates
   (`>= 1e-7f`, `< 1e9f`) so a NaN projection term is rejected instead of
   poisoning every tile AABB.
8. **`forwardplus.cpp` — camera matrix hardening**: `RwMatrixInvert` failure
   now returns false; the built view matrix is checked finite (rejects a
   garbage/singular frame LTM before the culler sees it). `FpGetTrustedScreenSize`
   null-guards its out pointers.
9. **`forwardplus.cpp` — atlas pair guard**: `CullAndUpload` bails when either
   half of the atlas is missing (`!g_fpIndexTex || !g_fpIndexTexB`).

## Validation

- Command: `python tools/fast_build.py --fastest`
- Exit code: `0`
- Output: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,895,872 bytes)`
  (`ASI already deployed (2,895,872 bytes - post-build)`), 96 shaders
  up-to-date, 0 failed, 0 errors/warnings emitted by MSBuild.
- Skips: none (build only; no runtime game session run).
