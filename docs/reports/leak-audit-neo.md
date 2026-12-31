# Leak / backend hardening audit — Neo vehicle backend

Date: 2026-12-24 (09:31–09:34 UTC)
Scope: `src/render/neo.cpp`, `src/render/neoCarpipe.cpp`,
`src/render/neo_env.cpp`, `src/render/neo_render.cpp`,
`src/render/neo_state.cpp`, `src/render/neoWaterdrops.cpp`
(+ this report only). Quiet-window rule respected: no headers, no config
files, no other TUs touched. `legacyFaithful` and all existing receipts/guards
preserved. Result: **shader ownership/device-recreate seam + GPU resource
lifecycle + fault/finite/null guards hardened; build green.**

## 1. Audit matrix

| Area | Verification | Verdict |
|------|--------------|---------|
| **Neo vehicle VS handles (outside `pipeline_shaders` owned table)** | `CarPipe::vertexShaderPass1/2` were created by `RwD3D9CreateVertexShader` with no `d3d9device` guard (0x7FAC60 derefs device), no COM Release on re-create/overwrite, and no reset/recreate invalidation — the residual flagged by the pipeline-shaders lane. | **N1 (fixed)** |
| **Init idempotence / `ONCE`** | `ONCE` expands to `assert(once == 0)` only; Release builds compile the assert out, so `neoInit`/`neoCarPipeInit` could re-read `neo.txd` / `RwTextureRead` into the same globals (dictionary + texture-refcount leak) and overwrite tweak settings. | **N2 (fixed)** |
| **Tweak-table non-finite** | `InterpolatedFloat/Color/Light::Read` stored whatever `%f`/`%i` parsed and did not bounds-check `line`/`field`; `curVal` was uninitialised until first `Get`; a non-finite interpolation uploaded NaN into VS constants (black in SM3.0). | **N3 (fixed)** |
| **Neo env RT/DX fault cleanup** | `RenderEnvTex` acquired AddRef'd `prevRT0`/`prevDS` and viewport BEFORE the outer `__try`; a fault after `GetRenderTarget` succeeded leaked the surface and skipped the tail. Tail `RwCameraEndUpdate(reflectionCam)` was unfenced, so a fault there skipped target release + feedback/view-window/main-camera restores. `RwMatrixCreate`/`RwFrameGetMatrix`/`RwCameraGetFrame` derefs were unguarded. `ReleaseNeoCarPipeResources` did not invalidate the env-capture cadence keys nor release Neo shaders/water-drop GPU resources. | **N4 (fixed)** |
| **Three-layer state snapshots** | `carFog*/carBlend*/carSpec*/carStage0*` are pre-seeded, restore all three layers from each layer's own capture, and preserve all `[NeoState]` receipts/guards. Only gap: public helpers had no NULL-argument guard. | **N5 (fixed)** |
| **Diffuse/Specular pass state & finite** | `DiffusePass` saved SRC/DEST/VERTEXALPHA with unseeded locals (failed Get → garbage restore). No `header`/`atomic`/`config` guard on the pass entry points. `ShaderSetup` lacked an `atomic` NULL guard. Ambient/light/spec/shininess/fresnel/power/lightmult/specularity had no finite gate (specularity clamp `>1`/`<0` both pass for NaN). Stage-0 restore, `carSpecRestore3L`, and callback tail stage 1..3 disable are intact; callback left the Neo VS/PS bound. | **N6 (fixed)** |
| **Water-drops resources** | `InitialiseRender` published `ms_vertexBuf`/`ms_indexBuf` before `RwTextureCreate`, then leaked both COM buffers if `RwTextureCreate` failed (and a retry overwrote the globals). VB/IB + borrowed front-buffer raster were never released on device Reset/re-create. `Render` ignored `Lock` HRESULT (NULL `ms_vertPtr` deref in `AddToRenderList`), and `AddToRenderList` had no VB-capacity guard. Tail never unbound stage-0 texture. | **N7 (fixed)** |
| **Water-drops lifecycle / finite / NULL** | `Clear`/`Reset` cleared drops but left `ms_dropsMoving` entries pointing at deactivated drops and `ms_numDropsMoving` stale when `ProcessMoving` was gated off; `FillScreen` reset drops without moving entries. `FillScreenMoving` converted NaN/Inf `amount` to `int` (UB) and could run a huge placement loop. Hook lambdas dereferenced `config`/`point`/`entity` unguarded; `RegisterSplash(point)` unguarded; `CPad::GetPad`/`CGame__currArea`/`CEntryExitManager__ms_exitEnterState` unguarded. `hookWaterDrops` was not idempotent. | **N7 (fixed)** |
| **Sampler / render-state restore on every exit** | Callback tail already unbinds textures 1..3 and disables stages 1..3 ops (`neoCarpipe.cpp`); DiffusePass restores stage-0 six states; SpecularPass uses `carSpecRestore3L`; `RenderReflectionScene` outer `__finally` restores fog/raw-geom/feedback flag; `RenderEnvTex` tail restores camera/fog/blend/view-window/targets. Added: Neo VS/PS unbind in callback tail, water-drops stage-0 texture unbind. Water-drops `DefinedState()` canonical tail kept legacy-faithful (blend already 3L-saved/restored). | Preserved + hardened |
| **SEH fences** | `RenderReflectionScene` outer `__finally` + inner `__except`, `CarCheckedRawGeomRestore`, `CarEnvTexRestoreDeviceTargets`, `CarEnvTexCheckedReBegin` kept. Added: RT/DS capture moved inside outer fence; `CarEnvTexCheckedEndUpdate` for the tail. All fenced bodies POD-only (C2712-safe). | Hardened |
| **`legacyFaithful` / receipts / defaults** | No config code, preset, default or header touched. Existing receipt strings (`[NeoCar]`, `[Neo]`, `[EnvTex]`, `[NeoEnv]`, `[NeoRender]`, `[NeoState]`, `[NeoDrops]`, `[WATERDROPS]`, `[NEO]`, `[RESET]`) preserved. New receipts are bounded one-shot/throttled failure/device-change notes only. | Preserved |
| **Residual (out of write scope / process lifetime)** | `neoTxd` (`RwTexDictionaryStreamRead`), `CarPipe::reflectionMask` and `WaterDrops::ms_maskTex` (`RwTextureRead`) are engine/process-lifetime references; detach policy in `main.cpp` forbids RW destroys at `DLL_PROCESS_DETACH` (same as `detailTxd` / `ShutdownEnvMap`). `RwTextureDestroy` is intentionally NOT called on `ms_tex` (would free the borrowed front-buffer raster). `main_grass.cpp` `grassPixelShader` remains outside this lane's scope. | Residual note |

## 2. Findings and fixes

### neoCarpipe.cpp — N1 (shader handle ownership / device re-create)
- Added file-static device-identity seam in `neoCarpipe.cpp`:
  `s_neoShaderDevice`, `s_neoShaderDeviceLost`, `s_neoShaderNeedsCreate`,
  `s_neoShaderInEnsure`; `NeoCarPipeReleaseVertexShaders()` COM-`Release`s both
  `IDirect3DVertexShader9` handles and NULLs them;
  `NeoCarPipeCreateVertexShaders()` checks `d3d9device` before
  `RwD3D9CreateVertexShader`, logs once (`neocar_nodev`) and retries when a
  device appears;
  `EnsureNeoCarShaderDevice()` releases + reloads on pointer change or a
  NULL-device window between equal pointers (same policy as
  `EnsureShaderDeviceCurrent`), and reloads after Reset;
  `NeoCarPipeReleaseDeviceShaders()` is the Reset seam called from
  `ReleaseNeoCarPipeResources` (same policy as `FxResetShaderLatches`).
- `CarPipe::CreateShaders()` now routes through the seam; `CarPipe::RenderCallback`
  calls `EnsureNeoCarShaderDevice()` before binding so a stale handle from a
  re-created device is never bound. Existing failure log strings kept.
- Callback tail now unbinds `RwD3D9SetVertexShader(NULL)` /
  `RwD3D9SetPixelShader(NULL)` (legacy `vehiclePipe_cleanup()` parity); stage
  1..3 texture unbinds/disables and `carSpecRestore3L`/cull restore kept.

### neo.cpp / neoCarpipe.cpp — N2 (init idempotence, texture refs)
- `neoInit` and `neoCarPipeInit` now have explicit `static bool` done-latches in
  front of `ONCE` (Release-safe). `neoTxd` is only read when NULL; `dropmask`
  and `CarReflectionMask` are `RwTextureRead` only when NULL (repeat calls no
  longer leak a texture reference), with one warning when absent.

### neo.cpp — N3 (non-finite tweak table)
- `InterpolatedFloat/Color/Light::Read`: NULL + `[0,24)/[0,NUMWEATHERS)`
  bounds guard; only finite parses accepted; Color/Light require all four
  `%i` fields. Constructors initialise `curVal = init`; `Get()` only commits a
  finite interpolation (keeps last finite/initial value otherwise).

### neo_env.cpp — N4 (RT/DS capture + tail fault cleanup)
- Moved `GetRenderTarget(0)` / `GetDepthStencilSurface` / `GetViewport` inside
  the outer `__try` before `RwCameraEndUpdate(Scene.camera)`: a fault after RT0
  was acquired now reaches the tail, which releases both AddRef'd surfaces.
- Added POD-only `CarEnvTexCheckedEndUpdate` (SEH-fenced) for the tail's
  `RwCameraEndUpdate(reflectionCam)`, so a fault cannot skip the
  `prevRT0`/`prevDS` release, `gRenderingSpheremap` restore, view-window
  restore, main-camera re-begin or `CarEnvTexRestoreDeviceTargets`.
- NULL guards: `RwMatrixCreate` failure → throttled log + `__leave`;
  `RwFrameGetMatrix(camFrame)` NULL → `__leave`;
  `RwCameraGetFrame(reflectionCam)` NULL → `__leave` (never passes NULL to
  `RwFrameTransform`).
- `ReleaseNeoCarPipeResources`: clears cadence keys (`carenvHasFrame`,
  `carenvLastFrame`, `carenvLastFB`, `carenvLastSize`, `carenvLastPipe`,
  `carenvHasPos`) so a recreated raster reusing an address forces a fresh
  capture; calls `NeoCarPipeReleaseDeviceShaders()` and
  `NeoWaterDropsReleaseDeviceResources()`.

### neo_state.cpp — N5 (NULL guards)
- Added NULL-argument early returns to `carFogSave3L`, `carFogRestore3L`,
  `carBlendSave3L`, `carBlendRestore3L`, `CarCheckedRawGeomRestore`,
  `carStage0Save`, `carStage0Restore`, `carSpecSave3L`, `carSpecRestore3L`.
  No snapshot/restore/receipt logic changed.

### neo_render.cpp — N6 (pass guards, finite, state)
- `DiffusePass`: entry guard `header/atomic/config`; saved
  `savedSrc/savedDst/savedVtxAlpha` pre-seeded to canonical
  `rwBLENDSRCALPHA/rwBLENDINVSRCALPHA/FALSE`; shininess/fresnel/power finite
  fallbacks (0 / 0.4 / 18) before c31 upload.
- `SpecularPass`: entry guard `header/atomic/config`; `lightmult` non-finite or
  negative → 0; specularity clamp is now NaN-safe (`!isfinite || <0` → 0,
  `>1` → 1) before c32 upload.
- `ShaderSetup`: `atomic` NULL guard; finite gates on timecycle ambient channels,
  light-colour product, and direct specular before upload.
- Existing stage-0 restore, `carSpecSave3L/3L restore`, `legacyLighting` logic,
  `D3D9RenderDual`/`D3D9Render` NULL-handle skips and `[NeoRender]`/`[NEO]`
  receipts preserved.

### neoWaterdrops.cpp — N7 (resource lifecycle, fault/finite/NULL)
- `InitialiseRender`: releases any stale `ms_vertexBuf`/`ms_indexBuf` before
  re-creating; releases freshly created VB/IB on create/lock failure AND on
  `RwTextureCreate` failure; publishes `ms_vertexBuf`/`ms_indexBuf`/
  `ms_initialised` only after every allocation succeeds.
- Added `NeoWaterDropsReleaseDeviceResources()` (external linkage, declared in
  `neo_env.cpp`): COM-`Release`s VB and IB, NULLs them, detaches the borrowed
  `pRasterFrontBuffer` from `ms_tex->raster` (no `RwTextureDestroy`: `ms_tex`
  does not own that raster), clears `ms_vertPtr`/`ms_numBatchedDrops`, sets
  `ms_initialised = 0`.
- Added device-identity seam `NeoDropsEnsureDeviceCurrent()` (called at entry of
  `Process` and `Render`, pointer change or NULL-device window triggers the
  release; `Render` also bails when `d3d9device == NULL`).
- `Render`: checks `vbuf->Lock` HRESULT / NULL pointer (logs throttled
  `neodrops_lock` and returns before any state write), clears `ms_vertPtr`
  after `Unlock`, unbinds texture stage 0 alongside stage 1 at tail.
- `AddToRenderList`: NULL drop/pointer + `ms_numBatchedDrops >= MAXDROPS`
  capacity guard before writing 4 vertices.
- Moving-list lifecycle: `Clear()` now clears `ms_dropsMoving` entries and sets
  `ms_numDropsMoving = 0`; `FillScreen` uses `Clear()`; `Reset()` calls
  `Clear()` (stale raw drop pointers / count drift fixed).
- `FillScreenMoving`: NULL `config` guard; NaN/<=0 `amount` returns; clamps to
  the existing caller ceiling (50) and to `MAXDROPS` before the float→int
  conversion.
- NULL guards: `RegisterSplash(point)`, `NewDropMoving(drop)`,
  `NewTrace(moving)`, `CalculateMovement` `CPad::GetPad`, `NoDrops`
  `CEntryExitManager__ms_exitEnterState`, `NoRain` `CGame__currArea`; hook
  lambdas guard `config`, `point`, `position`, `entity` (original game function
  still called with original args); `hookWaterDrops` has an idempotent latch.
- State restore: blend SRC/DEST 3L save/restore and all `DefinedState()`
  canonical tail remain intact (legacy-faithful); only stage-0 texture unbind
  added.

## 3. Leak / refcount / fault-cleanup pass (explicit)

| Object / seam | Creation / AddRef | Release / hand-back | Fault path | Verdict |
|---|---|---|---|---|
| Neo vehicle `vertexShaderPass1/2` (COM VS) | `NeoCarPipeCreateVertexShaders` only with `d3d9device != NULL` | `NeoCarPipeReleaseVertexShaders` COM `Release` + NULL on overwrite/reload/Reset | Device-recreate/Reset seam; NULL-device deferral retry | Balanced |
| Water-drops VB (`IDirect3DVertexBuffer9`) | `InitialiseRender` `CreateVertexBuffer` (ref=1) | `NeoWaterDropsReleaseDeviceResources` `Release` + NULL; local release on failure | create failure, IB lock failure, texture-create failure, Reset, device-recreate | Balanced |
| Water-drops IB (`IDirect3DIndexBuffer9`) | `InitialiseRender` `CreateIndexBuffer` (ref=1) | same release path; local release on failure | same | Balanced |
| Water-drops BC (backup/lock) | `vbuf->Lock` in `Render` | `Unlock` after loop; `ms_vertPtr` NULLed | Lock failure checked, early return before state writes | Balanced |
| `ms_tex` (RwTexture, nil raster) | `RwTextureCreate(nil)` once | kept engine-lifetime; borrowed `raster` detached on release (not destroyed — owns no raster) | NULL create releases VB/IB | Balanced (no ownership leak) |
| `prevRT0` / `prevDS` (AddRef surfaces) | `GetRenderTarget` / `GetDepthStencilSurface` inside outer `__try` | `CarEnvTexRestoreDeviceTargets` `Release` on every path; also local release on FAILED capture | capture now inside fence; tail EndUpdate fenced; outer `__except` → tail | Balanced |
| `reflectionMatrix` (RwMatrix) | lazy `RwMatrixCreate` | `RwMatrixDestroy` in `ReleaseNeoCarPipeResources` (+NULL) | NULL create guarded with `__leave` | Balanced |
| `neoTxd`, `reflectionMask`, `ms_maskTex` (`RwTextureRead`/dict) | `neoInit` / `CarPipe::Init` once | intentionally NOT destroyed at detach (engine teardown / detach policy); repeat reads guarded | init idempotence prevents double read | Residual (policy) |
| Camera update pairing | `RwCameraEndUpdate(Scene.camera)` inside fence; `RwCameraBeginUpdate(reflectionCam)` | tail checked EndUpdate + checked ReBegin + `curCamera` rescue; `Scene.camera` restored; `gRenderingSpheremap` restored | outer `__except` + fenced EndUpdate/ReBegin | Balanced |
| State snapshots | `carFog/Blend/Spec/Stage0` pre-seeded 3L/device saves | restored on normal path; `RenderReflectionScene` `__finally`; pass tails restore; callback tail stage1..3 + VS/PS unbind | `CarCheckedRawGeomRestore` SEH-fenced; Pre-seed prevents failed-Get garbage | Balanced |
| Render-state / sampler leaks | DiffusePass stage0 saved/restored; SpecularPass 3L; waterdrops blend 3L | callback stage 3 tail + VS/PS unbind; waterdrops stage0/1 texture unbind; waterdrops legacy `DefinedState()` tail kept | no extra exits introduced | Balanced |

## 4. Validation

Command run (from `C:\Dev\shaisse_hub\skygfx_plus`):

```
python tools/fast_build.py --fastest
```

- **First run (after first edit pass): EXIT=1** — compile errors from initial
  edit (verbatim):
  ```
  ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\neoCarpipe.cpp(117,43): error C2065: 'vertexShaderPass1': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
  ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\neoCarpipe.cpp(120,5): error C2065: 'vertexShaderPass1': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
  ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\neoCarpipe.cpp(136,41): error C2065: 'vertexShaderPass2': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
  ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\neoCarpipe.cpp(139,3): error C2065: 'vertexShaderPass2': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
  ```
  (Fixed by qualifying `CarPipe::vertexShaderPass1/2` in the file-static
  create helper.)
- **Final run (after follow-up water-drops device-seam edit): EXIT=0**
  - Shaders: `0 compiled, 96 up-to-date, 0 failed`
  - MSBuild: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,934,784 bytes)`
  - Deploy: `ASI already deployed (2,934,784 bytes - post-build)`
  - Deployed file stat: `2934784` bytes (`E:\games\gtasa_skygfx_plus\skygfx.asi`)
  - Errors in final run: **none**; no warnings mentioning the six scoped TUs
    in the final build output. No transient concurrent-lock failures occurred
    in the final run.

Files changed: `src/render/neo.cpp`, `src/render/neoCarpipe.cpp`,
`src/render/neo_env.cpp`, `src/render/neo_render.cpp`,
`src/render/neo_state.cpp`, `src/render/neoWaterdrops.cpp`,
`docs/reports/leak-audit-neo.md`.

Fix type: leak-hardening | Duration: 2026-12-24T09:31:36Z-2026-12-24T09:34:02Z | Files: src/render/neo.cpp, src/render/neoCarpipe.cpp, src/render/neo_env.cpp, src/render/neo_render.cpp, src/render/neo_state.cpp, src/render/neoWaterdrops.cpp, docs/reports/leak-audit-neo.md
