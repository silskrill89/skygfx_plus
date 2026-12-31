# Leak / Backend Hardening Audit — postfx SMAA / luminance / IBL / normal

Date: 2026-12-24 (UTC)
Scope: `src/render/postfx_smaa.cpp`, `src/render/postfx_smaa_init.cpp`,
`src/render/postfx_smaa_pass.cpp`, `src/render/postfx_luminance.cpp`,
`src/render/postfx_ibl.cpp`, `src/render/postfx_normal.cpp`.

## Findings (in scope)

### FIXED

1. **postfx_smaa_init.cpp — unchecked `RwFrameCreate` for scratch camera**
   `SMAATryInitRasters` created `s_smaaInitCam` then called
   `RwCameraSetFrame(cam, RwFrameCreate())` with no NULL check. A failed frame
   create left the camera frameless (subsequent `RwCameraBeginUpdate` faults)
   and stranded the camera on the retry path. Fix: create frame first, check
   it; on failure log, `RwCameraDestroy` + NULL the camera, count the failure
   through `SmaaInitNoteFailure("RwFrameCreate")` and return (mirrors
   envmap `MakeEnvmapCam`).

2. **postfx_smaa_pass.cpp — SearchTex never retried after AreaTex existed**
   Area/Search generation was guarded by `if(!g_smaaAreaTex)`. If
   `GenerateSMAASearchTex` failed once while Area succeeded, every later frame
   skipped the block and SearchTex stayed NULL until device reset. Fix: gate
   each generator on its own pointer (`if(!g_smaaAreaTex || !g_smaaSearchTex)`,
   then per-texture check); each generator no-ops when its out pointer is set.
   Receipt `[SMAA-DIAG] Generated areaTex=... searchTex=...` preserved.

3. **postfx_smaa_pass.cpp + postfx_smaa.cpp — SMAA raw scissor + sampler
   state not restored**
   `DrawSMAA` assumed the scissor test was off (stale enabled scissor clips the
   scene copy and every SMAA fullscreen draw) and raw-wrote sampler stages
   1..4 (area/search/velocity/depth/history) with no rw twin. No path restored
   either. Fix: added POD RAII `SmaaStateGuard` in DrawSMAA (constructed before
   the scene copy, so it covers every later return / `smaaGuardBail` / FATAL
   path): captures + disables `D3DRS_SCISSORTESTENABLE` (anomaly receipt
   `smaa_scissor`), captures/restores the stage 1..4 sampler tuple
   (ADDRESSU/V, MIN/MAG/MIP) and the scissor rect+enable on destruction.
   `smaaGuardBail` also unbinds stage 4 (`prevDepth`) defensively.
   No rw/device state written on the normal success path where the entry
   state already matched (restore replays the entry values).

4. **postfx_luminance.cpp — `LumAuditReadback` surface leak + lock leak**
   - `CreateOffscreenPlainSurface` failure checked with `FAILED(...) || !cap`
     and `__leave` before `sys = cap`: a driver that returns a non-NULL pointer
     with a failed HRESULT stranded the AddRef. Now assigns `cap` local,
     releases it on failure.
   - `LockRect` success with `pBits == NULL` `__leave`d before `locked = true`,
     so `UnlockRect` was skipped on a locked system surface (and release while
     locked can fail the next DEFAULT-pool Reset). Now `locked = true` is set
     immediately after a successful `LockRect`, before the `pBits` check.

5. **postfx_luminance.cpp — unrestored scissor/viewport/sampler/constant state**
   - `RenderLumaPass`: scissor enable/rect read success is tracked (no
     unconditional restore of a default when `GetRenderState` failed);
     viewport restore is guarded by a successful `GetViewport`; the tex0 path's
     raw stage-0 sampler tuple (U/V/MAG/MIN) is saved before the write and
     restored at the end.
   - `RunFrameExposure`: the adapt step raw-wrote stage-1 sampler U/V and PS
     c0 (`adaptP`) and cleared stage 1 only; now saves/restores the stage-1
     sampler U/V and PS c0 through `RwD3D9SetPixelShaderConstant` after the
     adapt pass, so the tonemap pass sees the entry state.
   `[LumAudit]` and `[Tonemap]` receipts unchanged.

6. **postfx_ibl.cpp — partial surface leak + scissor restore guard**
   - `GetIBLTexture`: `GetSurfaceLevel` failure only checked `FAILED`, not a
     non-NULL `g_iblSurf`; now releases any returned surface and the texture
     on failure, so the next call retries cleanly.
   - `RenderIBLBuffer`: scissor enable capture success is tracked
     (`haveScissorEnable`) so the restore only replays a value actually read
     (still restores through `RwD3D9SetRenderState` after RT/DS restore).
   `[GridProbe] ibl_capture` receipt and PS c0-c9 save/replay unchanged.

7. **postfx_normal.cpp — AddRef leak, restore ordering, unrestored state**
   - `GetNormalBufferTexture`: partial `g_normalBufferSurf` released if
     `GetSurfaceLevel` failed/returned NULL.
   - `DrawNormalBufferToTexture`: moved camera-raster lookup/null check BEFORE
     `GetRenderTarget`/`GetDepthStencilSurface`; the old order returned on a
     NULL camera raster after capturing `oldRT`/`oldDS` and leaked both
     AddRef'd surface refs.
   - Checked `GetRenderTarget` save (same doctrine as `RenderLumaPass` /
     `RenderIBLBuffer`): failed/NULL save skips the pass and releases `oldDS`
     instead of later calling `SetRenderTarget(0, NULL)`.
   - Restore order fixed: `SetRenderTarget(0, oldRT)` FIRST (it resets
     viewport/scissor), then depth-stencil, scissor rect/enable, viewport. The
     old order restored the viewport before `SetRenderTarget`, which reset it
     back to the full target size and lost the saved viewport. Restore is
     checked + throttled receipt `nb_restore_fail`.
   - Scissor: save enable+rect and disable before the draw (a stale enabled
     rect clips the half-res normal quad), restore rect then enable after the
     RT restore.
   - Raw stage-0 sampler tuple saved/restored.
   - PS constants c0-c2 (depth, screen/texel, projection) saved before upload
     and replayed through `RwD3D9SetPixelShaderConstant` after the draw.

### Reviewed, no provable leak / already balanced (kept unchanged)

- `postfx_smaa.cpp`: `ReleaseTexOwnedRaster` texture-owns-raster release pairs
  on resolution change and device reset; scratch camera/Z-raster reattach-
  before-destroy; bounded retry (`kSmaaInitMaxAttempts` / `SmaaInitNoteFailure`)
  and broken latch reset; `GenerateSMAAAreaTex`/`GenerateSMAASearchTex`
  CreateTexture/LockRect failure releases; `smaaTexCreate` SEH containment
  (`g_inGuardedIm2DPass`/`g_guardDepth` restored); `ReleaseSMAAStaticResources`
  resets init/pending/broken/streak/history state; area/search textures owned
  and released by `ReleaseDefaultPoolResources`.
- `postfx_smaa_pass.cpp`: all post-Store early exits pair
  `ImmediateModeRenderStatesReStore` + `smaaRestoreRawGeom` or `smaaGuardBail`;
  history-save temporal validity gating; temporal depth stage 3/4 unbind before
  `DepthHook_Restore`; `guardedSetRT` checked binds; camera-scope brackets.
- `postfx_smaa_init.cpp`: per-raster BeginUpdate/EndUpdate pairing and
  TrackRaster only on success; partial raster failures counted with bounded
  latch; `0xC9BCC0` camera pointer save/restore; scratch camera detach +
  backbuffer restore.
- `postfx_luminance.cpp`: `CreateLumaTarget` drops half-created pair on
  GetSurfaceLevel failure and clears through guarded clear;
  `EnsureLuminanceTargets` requires tex+surface for all three;
  `ReleaseLuminanceTargets` drops surface then texture and resets flip,
  hysteresis (`s_adaptRef`/`s_adaptDir`) and `s_lumaReadyLogged`; render pass
  checked RT bind/restore, SEH-guarded draw, adapt ping-pong only advances on a
  confirmed write.
- `postfx_ibl.cpp`: `GetIBLTexture` mis-size teardown releases surface then
  texture; creation clears through guarded clear and asserts s3 contract
  sampler (intentional persistent contract, not restored); `RenderIBLBuffer`
  checked RT save/bind/restore, scissor disabled before Clear, PS c0-c9
  save/replay, raw geom save/restore, `Guard` SEH choke-point; reset teardown
  via `ReleaseDefaultPoolResources`.
- `postfx_normal.cpp`: prev-normal res-aware recreate + history invalidation,
  `ColorFill` invalid-normal marker, SEH flag balance (`depthSuspended`,
  `imStored`, `nbDrawDispatched`), `rawGeomSaved` restore, reset teardown in
  `ReleaseDefaultPoolResources`.
- legacyFaithful gates preserved: `postfx_lf()` at DrawSMAA head and
  DrawNormalBufferToTexture head; IBL/RunFrameExposure are gated at their
  call sites (buildingPipe B16, vehiclePipe V13/V14, ColourFilter_Modern).
- Receipts preserved: `[GridProbe] ibl_capture`, `[LumAudit]`, `[SMAA-DIAG]`,
  `[SMAAHist]` (untouched), caps and thresholds unchanged.

## Validation

Command: `python tools/fast_build.py --fastest`
Exit code: 0
Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,918,912 bytes at
2026-12-24T07:40:22Z; all six in-scope TUs recompiled clean, no errors or
warnings emitted, no lock retry needed on this run).
