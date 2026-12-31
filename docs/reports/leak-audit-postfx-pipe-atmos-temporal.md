# Leak / backend hardening audit — postfx pipechain / atmos / temporal

Scope (write): `src/render/postfx_pipechain.cpp`,
`src/render/postfx_pipechain_pass.cpp`, `src/render/postfx_atmos.cpp`,
`src/render/postfx_temporal.cpp` only.

All existing `[PipeChain]`, `[MBOut]`, `[GodRaysOut]`, `[SMAAHist]` receipt
strings/caps/throttles and pass behavior are unchanged in the healthy path;
changes only trigger on capture/bind/create failures, SEH paths, NaN/Inf
inputs, or device-reset/change invalidation.

## Findings and fixes

### 1. `postfx_pipechain.cpp`
- **Managed 1x1 no-pack dummy was process-lifetime-only** (`GetPipeChainNoPackTex`,
  function-static): moved to file-scope `s_pipeChainNoPackTex` + released in
  `ReleasePipeChainClassifyResources()` (counted in `s_resetRel.pipe`), so a
  device-reset/recreate arm cannot strand a previous-device handle. Also
  hardened `CreateTexture` failure handling (release any non-NULL handle
  before returning NULL).
- **Classify pass PS constants were not saved/restored** (`PipeChain_ClassifyBegin`
  overwrote c0 (pack mode) and c1 (pack floats) and `PipeChain_ClassifyEnd`
  only restored render states/RT): now captures PS c0-c1 in Begin and replays
  them through the rw writer in End (cache-coherent); cleared on the no-device
  bail path.
- `PipeChain_ClassifyEnd` RT restore is now checked and logs a throttled
  `pc_cls_rt_restore_fail` receipt on failure (behavior unchanged on success).
- Audited no-change: `GetPipeChainTexture` res-aware self-heal (releases surf
  then tex on mis-size/missing-surface, releases tex if `GetSurfaceLevel`
  fails), `GetPipeChainClassifySurf` res-aware recreate + guarded clear,
  `PipeChain_ConsumerReady` legacyFaithful/config/shader/depth gates,
  `pcClampRange` NaN-safe pack clamp.

### 2. `postfx_pipechain_pass.cpp` (`DrawPipeChain`)
- **Viewport capture was unchecked and replayed unconditionally**:
  `D3DVIEWPORT9 oldVP` was seeded with the trusted screen rect and replayed
  even when `GetViewport` failed (previously an uninitialised stack slot on
  capture failure); now tracked with `haveVP` + throttled `pc_vp_get_fail`
  receipt, deterministic screen-size fallback used for the pass-1 half-res
  viewport restore.
- **DS capture unchecked**: `GetDepthStencilSurface` result is now tracked
  (`haveDS`); failed capture releases any temp and skips `SetDepthStencilSurface`
  restore instead of unbinding the live depth-stencil (`pc_ds_get_fail`).
- **Scissor enable capture unchecked**: tracked with `haveScissorEnable`
  (`pc_scissor_get_fail`); enable is replayed only when captured (rect already
  had `haveScissorRect`). Entry disable unchanged.
- **`depthSuspended` was not volatile** (read in `__except` after a fault,
  MSVC SEH rule): now `volatile bool`.
- **Cleanup phase had no SEH fence**: classify wipe, RT/DS/scissor/viewport
  restore, PS-constant replay, ImmediateMode ReStore/raw-geom/sampler/texture
  cleanup are now wrapped in `__try/__except` blocks with throttled fault
  receipts (`pc_cls_wipe_fault`, `pc_restore_fault`, `pc_cleanup_fault`), so a
  cleanup fault cannot skip the `SetRenderTarget(oldRT)` restore or the
  `oldRT`/`oldDS` releases. Healthy call order unchanged.

### 3. `postfx_atmos.cpp` (`DrawHeightFog`, `DrawGodRays`)
- **Null-config deref**: `DrawHeightFog` called `config->heightFogEnable` after
  `postfx_lf()` (which returns false for NULL config) — added `!config` guard.
- **PS constants restored raw, desyncing the rw writer**: HeightFog/GodRays
  restored c0-c7 with `dev->SetPixelShaderConstantF` after uploading with
  `RwD3D9SetPixelShaderConstant`, leaving the rw cache holding the pass
  constants. Both now replay through `atmosRestorePSConsts()` (rw writer loop,
  same pattern as DrawPipeChain). Each pass clears its restore flag once
  replayed so the SEH path never double-restores.
- **SEH flags**: `savedPSConstsValid`, `rawGeomSaved`, `imStored` are now
  `volatile` in HeightFog; stage-1 sampler restore split into independent
  `savedAddrUOk` / `savedAddrVOk` flags (a partial capture failure no longer
  skips the other slot restore).
- **NaN/division guards in HeightFog**: `atmosFinite()` helper; `heightFogStartHeight`
  sanitized; `c2` near/far finite-checked and the `f - n` denominator floored
  at `1e-7f` (division safety); `RwFrameGetLTM` result null-checked before
  deref (previously only `camFrame` was checked).
- **DrawGodRays had no SEH around state setup/draw/restore**: entire setup +
  Constant upload + blend guard + `guardedIm2DRender` is now inside
  `__try/__except` (saving/restoring `g_inGuardedIm2DPass`, `overrideIm2dPixelShader`
  clear on fault, throttled `godrays_crash` receipt); the existing cleanup
  (blend OFF through rw cache + chokepoint, state resets, ReStore, raw geom
  restore) moved after the handler and gated on `imStored` / `rawGeomSaved`
  so a fault before Store cannot pop a snapshot that was never pushed. All
  `[GodRaysOut]` draw/skip receipts and the additive-gain cap are verbatim.

### 4. `postfx_temporal.cpp`
- **Neutral velocity texture LockRect failure published uninitialised texels**
  (`GetNeutralVelocityTex`): `LockRect` failure was ignored (the 1x1 managed
  texture was still returned/logged as created; uninitialised white decodes to
  motion magnitude 1 and the legacy path does not sanitize it). Now creates
  into a local, releases and returns NULL on `LockRect` failure with a bounded
  log (mirrors `GetPipeChainNoPackTex`); also handles a non-NULL handle from a
  failed `CreateTexture`.
- **Managed neutral texture never released**: `ReleaseVelocityBufferResources`
  now releases `s_neutralVelTex` and clears `g_velocityFrameValid` (reset/
  device-change invalidation; `g_prevDepthValid`/staging already handled).
- **`CreatePrevDepthTexture` / `CopyDepthToPrev` stale-size history**:
  `CopyDepthToPrev` now rejects a kept old-size pair when `CreatePrevDepthTexture`
  failed to recreate at the current camera size (`s_prevDepthW/H != camRas`),
  instead of copying/publishing a mis-sized history; also rejects w/h < 1.
- **`CopyDepthToPrev` state leaks**:
  - `oldVP` was uninitialised and replayed unconditionally: seeded with the
    camera rect + `haveVP` capture receipt (`prevDepth_vp_get_fail`).
  - `GetDepthStencilSurface` unchecked: `haveDS` capture + release temp on
    failure; restore skipped with receipt (`prevDepth_ds_get_fail`).
  - s0 sampler state was forced to `CLAMP/POINT` and cleanup only restored
    MAG/MIN to `LINEAR`, **never restoring ADDRESSU/V (CLAMP leaked onto s0)**
    and clobbering incoming filters: now per-slot snapshot + restore
    (`s0AddrUOk/VOk/MagOk/MinOk`).
  - PS c0-c7 snapshot + rw-writer replay (previously c0 overwrite was leaked).
  - `DepthHook_Suspend/Restore` now guarded by `volatile bool depthSuspended`
    (handler no longer Restores if Suspend never ran).
- **`DrawVelocityBuffer`**:
  - Null `config` guard before `config->velocityBufferEnable`; `VelocityBufferHasConsumer`
    also null-config-guarded.
  - `depthSuspended` volatile flag for balanced Suspend/Restore.
  - **Bind-failed path clobbered caller state**: cleanup previously unbound
    s0/s1 and replayed pre-seeded sampler defaults even when `SetRenderTarget`
    failed and the pass never touched them. Cleanup is now gated on
    `velocityBound` and per-slot sampler capture flags (`velS0MagOk` ...).
  - PS c0-c9 (`invCurVP`, `g_prevVPMatrix`, screen params, prev-depth) were
    uploaded and never restored: saved before the draw and replayed through
    the rw writer on exit (including the SEH path).
  - `farPlane` in c9 finite-clamped (`ClampFiniteFloat`, NaN-safe).
  - `velocityRendered` made `volatile` (written in try/handler, read after).
- **`DrawMotionBlur`**:
  - Null `config` guard before `config->motionBlurEnable` (legacyFaithful gate
    itself unchanged and still head-of-body).
  - PS c0-c5 uploads were **never saved/restored**: now captures c0-c7 before
    the guarded block and replays through the rw writer on every exit.
  - Sampler s1/s2 capture now per-slot flags (previously `GetSamplerState`
    results ignored and pre-seeded WRAP/LINEAR replayed unconditionally).
  - `depthSuspended` volatile flag; `mbDrawOk` volatile.
  - All `[MBOut]` receipt lines/throttles verbatim.

## Audited, no change required
- `CopyNormalToPrev`: `srcSurf` released on every exit including failed
  `StretchRect`; history validity fail-closed when consumer/tex absent.
- `CreatePrevDepthTexture`: builds the full replacement pair before releasing
  the old ping-pong halves; all four handles released on any partial-create
  failure; old pair kept + history invalidated on failure.
- `PublishPrevDepthHistory` / `FailPrevDepthHistory` / `ReleasePrevDepthStaging`:
  pointer swaps balanced, staging released on reset, pending flags cleared.
- `PipeChain_ClassifyBegin` failure paths: `s_classifyOldRT` released and
  NULLed on `SetRenderTarget` failure; `RwRenderStateGet` pre-seeded so a
  failed read can't replay a previous mesh's value.
- legacyFaithful gates: `DrawPipeChain` (head gate), `DrawHeightFog` /
  `DrawGodRays` (`postfx_lf()`), `DrawMotionBlur` (head gate) all intact.
- `DrawHeightFog`/`DrawGodRays` NaN-safe parameter sanitizers + additive gain
  cap (`kGrGainMax`) unchanged.

## Second-pass audit (retry after connection restore, 09:31Z)

Re-inspected the on-disk tree (prior edits intact) and added the remaining
defects found in the refcount/null/partial-capture sweep:

- **`postfx_pipechain.cpp`**:
  - `GetPipeChainTexture`: `GetSurfaceLevel` failure (or NULL surf) now
    releases any handle left in `*surf` before nulling (defensive against a
    non-conforming failure leaving a AddRef'd handle).
  - `GetPipeChainClassifySurf`: a stale `g_pipeChainClassifySurf` without its
    owning texture (half-released pair) would have been overwritten by
    `GetSurfaceLevel` and leaked; released before create. Same defensive
    release on failed/NULL `GetSurfaceLevel`.
  - `PipeChain_ClassifyBegin`: a stale `s_classifyOldRT` from a prior
    begun-not-ended classify (caller fault between Begin/End) would be leaked
    by the `= NULL` overwrite; released before capture. The saved-PS flag is
    also reset at Begin so a failed Begin can never leave a stale restore
    armed.
- **`postfx_pipechain_pass.cpp`**:
  - **Null `Scene.camera` deref in `DrawPipeChain`**: `RwCameraGetRaster(Scene.camera)`
    and the later `cam->recipViewWindow` deref ran without a camera check
    (`RwCameraGetRaster` can fault on NULL). Added a throttled `pc_g7`
    `Scene.camera NULL` skip before the raster fetch (normal path unchanged).
  - Stage s3/s4 raw sampler snapshot split from one combined
    `s3SampSaved`/`s4SampSaved` into per-slot `Ok` flags (address U/V, min, mag,
    mip), so a partial `GetSamplerState` failure restores only the captured
    slots instead of skipping the whole stage restore (leaking CLAMP/POINT).
- **`postfx_temporal.cpp`**:
  - `DrawVelocityBuffer`: failed/NULL `GetSurfaceLevel` now releases any
    non-NULL `g_velocitySurf` handle before zeroing the size key (same
    defensive release pattern as the lifecycle audit's `FxCreateRT` fix).

Out of scope / untouched: `[GridProbe]` lives in `postfx_ibl.cpp` (not in
this lane's write scope and not modified); all receipts/gates in the four
in-scope TUs (`[PipeChain]`, `[MBOut]`, `[GodRaysOut]`, `[SMAAHist]`) are
preserved.

## Validation
Command: `python tools/fast_build.py --fastest`
- Run 3 (09:32:05Z, after second-pass fixes): exit code 0; 96 shaders
  up-to-date, 0 failed; MSBuild incremental 7.14 s; deployed
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,927,616 bytes** (verified on
  disk with `stat`, timestamp 2026-12-24 09:32:17 UTC).
- Run 1 (07:40:40Z): exit code 1 — concurrent-lane deploy lock, no compile
  errors:
  - `ERROR: LINK : fatal error LNK1104: cannot open file 'E:\games\gtasa_skygfx_plus\skygfx.dll' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
  - `BUILD FAILED`
  - Shader phase: `0 compiled, 96 up-to-date, 0 failed`.
- Run 2 (07:41:10Z, retry after 25 s settle): exit code 0;
  96 shaders up-to-date, 0 failed; MSBuild incremental 5.06 s (compiled the
  four modified files); deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` =
  **2,924,032 bytes** (verified on disk with `stat`).

Fix type: hardening | Duration: 2026-12-24T07:37:00Z-2026-12-24T09:32:30Z | Files: src/render/postfx_pipechain.cpp, src/render/postfx_pipechain_pass.cpp, src/render/postfx_atmos.cpp, src/render/postfx_temporal.cpp, docs/reports/leak-audit-postfx-pipe-atmos-temporal.md
