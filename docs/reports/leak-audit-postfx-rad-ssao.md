# Leak / backend hardening audit — radiosity, SSAO, depth path

Lane: leak-audit postfx radiosity/SSAO/depth. Write scope:
`src/render/postfx_radiosity.cpp`, `src/render/postfx_radiosity_body.cpp`,
`src/render/postfx_radiosity_vcs.cpp`, `src/render/postfx_ssao.cpp`,
`src/render/postfx_ssao_overhaul.cpp`, `src/render/postfx_depth.cpp`, this
report.

## Outcome

All six TUs audited end-to-end for RT/texture/surface ref-pair balance,
LockRect/UnlockRect, SEH cleanup, state save-restore, stale historical
surfaces, null/finite guards and legacy gates. Provable defects fixed below.
Receipts preserved verbatim: `[RadOut]` (PS/FF/VCS), `[RadAOC]`,
`[DepthAlias]`, `[PostFX]`/`[SSAO]` logs; `legacyFaithful` gates (F7/F8 and
`postfx_lf()` heads) untouched; default/valid INI values produce unchanged
output and uniforms.

## Fixes

### `postfx_depth.cpp`
1. **`GetDepthFallbackTex` — device-recreation stale MANAGED texture.**
   Static texture was never validated against the owning device. A new
   `IDirect3DDevice9` after device re-creation would bind a texture created
   on the old device. Now tracks `s_depthFallbackDev`; on device change the
   old texture is released, recreated, and the one-shot receipt re-armed.
   Same-device Reset keeps the MANAGED texture (unchanged).
2. **`PostFX_CopyDepthToTexture` — checked RT/VP capture, scissor, bind SEH,
   PS c0.**
   - `GetRenderTarget(0)` was unchecked and `oldRT == NULL` would later call
     `SetRenderTarget(0, NULL)` (invalid D3D9) on restore. Now checked; copy is
     skipped (nothing bound/changed) with a throttled `cdtt_rt_get_fail`
     receipt.
   - `GetViewport` was unchecked and `oldVP` replayed unconditionally; now
     `haveVP`-gated.
   - Scissor enable is captured, disabled for the fullscreen depth-copy quad
     (a live scissor rect clipped it and left `dstTex` partly undefined), and
     restored on both exits.
   - RT bind + `SetDepthStencilSurface(NULL)` + viewport + draw moved inside
     the existing `__try`; `SetRenderTarget` HRESULT is checked
     (`cdtt_rt_bind_fail` throttled receipt, copy skipped, restore still runs).
     Fault path keeps releasing `dstSurf`/`oldRT`/`oldDS` and resetting
     `overrideIm2dPixelShader`.
   - PS c0 (ClampShader params) saved/restored on both paths.
   - Existing stage-0 sampler capture/restore and raw-geom/ImmediateMode
     restore order unchanged.

### `postfx_radiosity.cpp`
3. **`Scene.camera` null guard** before `RwCameraGetRaster` (was unguarded; a
   null camera dereferenced before the `__try`). Throttled `rad_nocam` skip.
4. **`Radiosity_shader` — PS c0-c2 and AO-gate stage-1 state leak.**
   - PS c0-c2 (blur/composite/AO params) are now captured before `__try` and
     restored in `__finally` on normal and fault exits.
   - The AO gate raw-writes stage-1 texture + sampler states (ADDRESSU/V,
     MIN/MAG/MIP). Sampler states were never restored, and a fault after the
     raw bind skipped the unbind + RW cache resync. Added `aoS1SampSaved`
     capture/restore and `aoS1Bound` (volatile) fence: the `__finally` raws
     unbind stage 1 and `RwD3D9SetTexture(NULL, 1)` resyncs the RW cache.
   - `aoDev` hoisted out of `__try` so the fence can use it safely.

### `postfx_radiosity_body.cpp`
5. **Classic `Radiosity` camera raster null-safe fetch** (`Scene.camera ?
   RwCameraGetRaster(...) : NULL`); gate/SEH/texture-stage cleanup unchanged.

### `postfx_radiosity_vcs.cpp`
6. **`Radiosity_VCS` — failed init latched NULL targets forever.**
   The size trackers / `s_vcsRadPendingInit` were latched even when
   `Radiosity_VCS_init` failed to create the pair (and that failure path
   destroys the previous pair), so the pass never retried and later bound
   NULL targets. Now the trackers are latched only on a successful pair;
   failure keeps them reset and retries next frame with a throttled
   `vcs_rad_init_retry` receipt. Added a defensive post-pending NULL-target
   guard that reschedules init (`vcs_rad_notarget`). Init failure log is
   throttled (`vcs_rad_init_fail`).
7. **`Radiosity_VCS` — SEH fence.** The unguarded `RwRasterPushContext` /
   `RwRasterRenderScaled` / `RwRasterPopContext`, camera bind, ping-pong loop
   and composite shared no fault fence: a fault leaked the raster context,
   left the camera suspended, and skipped `ReStore`/`RestoreRawGeomStates`.
   Added `__try/__except` with volatile `ctxPushed` cleanup (pop), idempotent
   `cameraScopeEnd`, fault receipt `[Radiosity_VCS] FAULT`, and the existing
   `RwD3D9SetRenderState(ALPHATESTENABLE, TRUE)` + `ReStore` +
   `RestoreRawGeomStates` now always execute.
8. **`Blur_VCS` — null camera deref + SEH fence.**
   - `RwCameraGetRaster(Scene.camera)->width/height` and both copy calls
     dereferenced `Scene.camera` unchecked. Added a null/invalid camera-raster
     guard (`blur_vcs_nocam`) and front-buffer dims guard (`blur_vcs_badfb`);
     both copies reuse the captured `camRas`.
   - Wrapped both raster copies, the blur draws and both camera bind/suspend
     pairs in `__try/__except` with `ctxPushed` pop, `cameraScopeEnd`, fault
     receipt `[Blur_VCS] FAULT`, and unconditional `ReStore` +
     `RestoreRawGeomStates` after.

### `postfx_ssao.cpp`
9. **`InitSSAOResources` — noise LockRect/UnlockRect + fault leak.**
   - `CreateTexture` output is now a local transferred only on success.
   - Noise fill tracks `noiseLocked`/`noiseReady` (volatile). The `__except`
     now unlocks and releases a partial noise texture and clears the latch, so
     a fault during the fill cannot leave a locked/non-NULL `g_ssaoNoiseTex`
     that blocks retries forever. Existing LockRect-failure release unchanged.
10. **`InitSSAOOverhaulResources` — null camera, 0x0 quarter guard, SEH.**
    - `Scene.camera` null-checked before `RwCameraGetRaster`; `qw`/`qh`
      clamped `>= 1`.
    - Creation section wrapped in `__try/__except` (mid-frame
      `RwRasterCreate`/`RwTextureCreate` fault class); the handler logs
      `[SSAO] InitSSAOOverhaulResources FAULT` and calls
      `ReleaseSSAOOverhaulResources()` so no half-created pair survives.
11. **`ValidateSSAOOutput` — validation window after reset.**
    Moved the `s_validatedRas`/`s_validateCount` statics to file scope and
    reset them in `ReleaseSSAOOverhaulResources`, so a recreated output raster
    at the same heap address still gets its bounded 3-composite fail-open
    validation window.
12. **`DrawSSAO` — state save-restore + finite guards.**
    - PS c0-c2 saved before `__try`, restored on both exits.
    - Stage 0-2 sampler ADDRESSU/V captured/restored (post-composite, so the
      composite keeps the pass's CLAMP addressing).
    - Scissor enable saved, disabled after the last early-return gate, and
      restored on both exits.
    - Raw texture stage binds now followed by `RwD3D9SetTexture(NULL, s)` for
      s0-2 on both exits (RW cache resync; mirrors Overhaul).
    - Camera raster dims `< 1` guarded; `ssaoRadius`/`ssaoPower`
      finite/clamped (radius 0..100, power 0.5..4.0, same domains as
      `main_config`); `noiseScale` divides by `max(w, 1)`; near/far and
      `recipViewWindow` finite-guarded with `f > n` fallback (`SsaoFiniteFloat`).

### `postfx_ssao_overhaul.cpp`
13. **`DrawSSAO_Overhaul` — state save-restore + finite/caps.**
    - PS c0-c4 saved before `__try`, restored on both exits.
    - Raw sampler writes (stage 0-6 ADDRESSU/V, stage 5/6 MIN/MAG POINT)
      captured before `__try` and restored on both exits.
    - Scissor enable saved/disabled after the early-return gates/restored on
      both exits.
    - `ssaoRadius`/`ssaoPower` finite/clamped as above; `ssaoBlurRadius`
      finite/clamped 0..16, `ssaoDepthThreshold` finite/`>= 0`,
      `ssaoTemporalBlend` finite/clamped 0..1; local `blurPasses` clamp 0..3
      (defence in depth on top of `main_config`); near/far/`recipViewWindow`
      finite-guarded with `f > n` fallback; camera dims `< 1` guarded.
    - Fault path now restores the same sampler/PS-constant/scissor state as
      the success path in addition to the existing unbind/RW-cache resync,
      cameraScopeEnd, DepthHook_Restore, ReStore and raw-geom restore.

## Audited — no change required
- **Ref pairs / ownership**: `s_radiosityWorkBuffer` /
  `s_radiosityShaderWorkBuffer` size-change destroy + NULL, VCS
  `vcs_radiosity_target1/2` (new pair created before old destroyed, both
  destroyed on failure, `UntrackRaster` before destroy), `lastFrameBuffer`,
  `g_ssaoOutputRaster`, SSAO quarter/blur-temp `ReleaseTexOwnedRaster`
  (texture owns raster; no double free), `g_ssaoDepthTex/Surf` owned vs
  borrowed alias (`s_ssaoDepthAliased`), `ValidateSSAOOutput`
  sysSurf release on every return, `PostFX_CopyDepthToTexture`
  dstSurf/oldRT/oldDS releases on every return.
- **`RadiosityFlushBlit`** camera scope + `__finally` context pop already
  balanced; `RadiosityBody` classic `__finally` already restores camera,
  scissor, texture stage 1/2 COLOROP and raw geom on every exit.
- **`RefreshSSAODepthAlias` / `SSAO_PublishDepthAlias`** alias generation
  checks and owned-release-before-borrow rules balanced; prepass publish
  clears alias before its own release.
- **`DrawSSAO`/`DrawSSAO_Overhaul`** `aoRT` volatile surface hoisted and
  released on success + fault; history index/validity swapped only on `aoOk`;
  `g_ssaoInitedBlurRas/OutRas` caches cleared on destroy/recreate.
- **Legacy gates / receipts**: `postfx_lf()` heads (Radiosity_shader,
  Radiosity_VCS, Blur_VCS, DrawSSAO, DrawSSAO_Overhaul) and F7/F8
  `legacyFaithful` dispatch in `RadiosityBody` unchanged; `[RadOut]`,
  `[RadAOC]`, `[DepthAlias]` call sites and formats unchanged.
- **Observed not changed**: `InitSSAOResources` INTZ fallback after
  `DepthHook_IsDepthUnavailable()` is dead code under the inert depthhook
  stub (stub always reports unavailable and returns before any `IDirect3D9`
  acquisition), so its theoretical SEH COM leak is unreachable; left as-is.
  No VB/IB/vertex-declaration objects exist in these TUs.

## Validation
Command: `python tools/fast_build.py --fastest` (repo root, Windows/MSVC)
- Run 1 (09:31:52Z): exit code 1 — unrelated concurrent-lane error in
  `src/render/vehiclePipe.cpp` (outside write scope, fixed by that lane
  before retry):
  `C:\Dev\shaisse_hub\skygfx_plus\src\render\vehiclePipe.cpp(3779,5): error C3861: 'vehWetClamp': identifier not found [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Run 2 (09:32:30Z, after 25 s settle): exit code 0; 96 shaders up-to-date,
  0 failed; MSBuild Release|Win32 incremental OK (5.91 s); deployed
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,927,616 bytes** (verified on
  disk/stat). All six in-scope TUs compiled and linked with no errors.
- Skipped: runtime/game launch test (not assigned).

Fix type: hardening | Duration: 2026-12-24T07:37:15Z-2026-12-24T09:32:41Z | Files: src/render/postfx_radiosity.cpp, src/render/postfx_radiosity_body.cpp, src/render/postfx_radiosity_vcs.cpp, src/render/postfx_ssao.cpp, src/render/postfx_ssao_overhaul.cpp, src/render/postfx_depth.cpp, docs/reports/leak-audit-postfx-rad-ssao.md
