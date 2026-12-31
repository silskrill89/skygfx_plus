# Leak / Backend Hardening Audit — env / IBL path

Date: 2026-12-24 (UTC)
Scope: `src/render/env_capture.cpp`, `src/render/env_mips.cpp`,
`src/render/envmap.cpp`, `src/render/pipeline_ibl.cpp`
(`postfx_ibl.cpp` NOT touched per lane scope.)

## Findings (in scope)

### FIXED

1. **env_mips.cpp — SEH leak of GetSurfaceLevel surfaces in mip generation**
   `EnvGenerateMipsImpl` acquired `src` (level l-1) and `dst` (level l) via
   `GetSurfaceLevel` and released them only after `StretchRect` returned. The
   whole impl sits under the outer `__try` in `EnvGenerateMips`; a fault in
   `GetSurfaceLevel` (2nd call) or `StretchRect` jumped straight to `__except`
   and stranded both AddRef'd `IDirect3DSurface9` references (D3DPOOL_DEFAULT,
   permanently leaked every capture that faulted; also blocks Reset).
   Fix: per-level blit extracted into `EnvMipBlitLevel`, SEH-fenced, with
   `src`/`dst` declared outside the fence and released unconditionally after
   it (success, HRESULT failure, swallowed fault). Logging on fault is
   throttled (`envmip_blit_fault`). Outer fence kept as safety net.

2. **env_capture.cpp — leeds path entry EndUpdate outside the SEH fence**
   `RenderReflectionMap_leeds` called `EnvCheckedEndUpdate(cam)` before
   `SkyDrawStateSave` and before the nested `__try/__finally`. A fault in the
   pre-fence state snapshot (or anything between) exited with the main camera
   past its `EndUpdate` and the `__finally` re-begin never ran (unpaired
   update, same class as CAR_NEO F4). Fix: moved the checked entry
   `EndUpdate` to the first statement inside the inner `__try`; the tail's
   `curCamera != cam` re-pair still handles every exit and the normal path is
   identical.

3. **envmap.cpp — sphere span AddRef'd RT0/DS acquisition before the fence**
   `RenderSphereReflectionsSwappedSpan` acquired `prevRT0`/`prevDS`
   (`GetRenderTarget(0)` / `GetDepthStencilSurface`, both AddRef) and read the
   viewport BEFORE entering `__try`. A fault in `GetDepthStencilSurface`,
   `GetViewport` or `SkyDrawStateSave` after `prevRT0` succeeded skipped the
   `__finally` (no `/EHa`, no unwind) and leaked the AddRef'd surface.
   Fix: device-target/viewport capture moved inside the inner `__try`;
   `SkyDrawStateSave` runs before the fence (nothing held yet). Tail's
   `EnvSwapRestoreRT0`/`EnvSwapRestoreDS` release on every path, including a
   caught fault during acquisition.

4. **env_capture.cpp — leeds clear-receipt RT0 release on fault**
   `EnvCapLeedsClearReceipt` did `GetRenderTarget(0)` and `rt->Release()` with
   no fence; a fault in `GetDesc` leaked the one-shot RT0 AddRef. Wrapped
   acquisition/desc in a POD `__try/__except` and release `rt` once after the
   fence on every path.

5. **pipeline_ibl.cpp — s3 receipt AddRef release on fault**
   `pipeIblS3Receipt` calls `dev->GetTexture(3, &s3)` (AddRef) then five
   `GetSamplerState` calls before `s3->Release()` with no fence; a driver
   fault in a query leaked the s3 texture reference. Fenced acquisition +
   queries, `s3` released after the fence on every path (including
   `GetTexture` success followed by a fault); fault logged throttled
   (`PipeIblS3Fault`). `gotOk && s3` gates the receipt log.

6. **envmap.cpp — MakeEnvmapCam idempotence**
   Unconditional `reflectionCam = RwCameraCreate()` + `RwFrameCreate()` would
   leak both on a second call. Added `if(reflectionCam) return;` guard
   (callers currently init once; retry now safe).

### Reviewed, no provable leak / already balanced (kept unchanged)

- `env_mips.cpp` normal-path `GetSurfaceLevel` pairs (now via `EnvMipBlitLevel`).
- `env_capture.cpp` `RenderReflectionMap_leeds`: `Scene.camera` /
  `gRenderingSpheremap` / view-window / far-plane / alpha-write / sky-state /
  camera-update pairing on all normal, `__leave` and swallowed-fault paths.
- `envmap.cpp` `RenderSphereReflectionsSwappedSpan`: `prevRT0`/`prevDS`
  release in tail (now only reached with valid or NULL values), viewport
  restore, `Disarm` idempotence, mip generation after RT/DS restore.
- `envmap.cpp` `MakeEnvmapRasters`: create-new-before-destroy, half-created
  pair cleanup, old pair kept on failure, old pair destroyed only after
  reattach to camera + texture; mipmap MIPMAP fallback path balanced.
- `envmap.cpp` `ReleaseEnvMapResources`: detaches both holders, destroys
  `envFB`/`envZB` once, nulls all cached keys; `ShutdownEnvMap` is
  intentionally poison-guard-only (process-exit OS reclaim, no RW/D3D call).
- `envmap.cpp` `RenderSphereReflections` early bails all build the render
  list; `SphereReflectionGuard` restores globals on every unwind.
- `pipeline_ibl.cpp` `pipeIblCaptureReceipt` (no AddRef, read-only),
  `pipeEnsureIBLBuffer` gate stamp unchanged.
- `postfx_ibl.cpp` `RenderIBLBuffer` (out of scope, read-only audit):
  `oldRT`/`oldDS` released on both early-bail paths and the normal tail;
  `GetIBLTexture` releases old surf/tex on mis-size recreate. No change made.

## Validation

Command: `python tools/fast_build.py --fastest`
Exit code: 0
Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,889,728 bytes)

Transient failures during retries (not code errors):
- `error C1083: Cannot open compiler generated file: '...\build\obj\Release\main_config.obj': Permission denied`
- `error MSB6003 ... '...\skygfx.tlog\CL.read.1.tlog' because it is being used by another process`
- one intermediate run failed on out-of-scope `src/extras/texdb_detail.cpp(111..116):
  error C2065: 'stochasticViews': undeclared identifier` (concurrent lane edit);
  later run built clean.
