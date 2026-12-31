# Leak / backend hardening audit — water pipe

Scope: `src/render/waterPipe.cpp`, `water_body.cpp`, `water_profile.cpp`,
`water_upload.cpp`, `water_resources.cpp` (+ `water_shared.h`/`waterPipe.h`
read-only contracts). Focus: D3D textures/surfaces, device swap / lost /
reset, Ensure/Sync paths, sampler + render-state restore, vertex buffer /
geometry allocations, per-frame arrays, SEH cleanup, null paths.

## Verdict

The water backend was already hardened by earlier lanes; no unbounded
per-frame leak or unbalanced COM ref was found on the steady-state path.
Six genuinely unguarded failure paths (all out-pointer writes on failed
`CreateTexture`/`GetRenderTarget`) and one reset-cache gap were fixed.

## Verified clean (no change)

- **Scene colour RT** (`g_sceneTexture`) and **R32F depth RT**
  (`g_depthTexture`): every `Ensure*Texture` replacement releases the old
  texture first; `Ensure*` resize path and device-lost path both release.
  `CopySceneToTexture` releases `backBuf`, `ds` and `sceneSurf` on every exit
  (success, StretchRect failure, missing source).
- **Copy cadence keys** (`s_sceneCopy*`, `s_depthCopy*`): raw pointers are
  compare-only (no `AddRef`), invalidated on any frame/RT/DS/viewport/texture
  change, on resize, on device loss and on release, so they cannot become
  stale trusted surfaces and cannot leak a reference.
- **`ScreenSizedTarget`**: `rt0` released on both the probe and the fallback
  path (see fix 4 for the failed-Get case).
- **`waterPipe_shutdown`** (DLL detach): intentional no-`Release` — the game
  device is already gone and COM `Release` would write into freed memory
  (same documented UAF rule as the env-map rasters). Pointers are poisoned.
- **`SyncDevice`**: device swap drops DEFAULT-pool RTs and MANAGED
  detail/foam pointers without `Release` on the dead device (documented);
  device lost releases both DEFAULT RTs so the game's `Reset` can succeed;
  MANAGED detail/foam correctly survive a `Reset`.
- **Sampler/render-state restore**: `WaterSetDrawState` binds only stages in
  the `stages` mask (s0/s1/s2/s4, stage 3 never touched) and
  `RestoreWaterDrawState` unbinds + resets exactly that mask, clears the RW
  stage-0 raster cache after the raw bind, and replays the
  alpha/blend/depth block through `pipeDeviceStateSet` (L1+L2+L3).
- **SEH / unbalanced cleanup**: `waterPipe_setRenderState` captures the
  snapshot on the stack before the first mutation and restores it in a
  `__finally` when `committed` is false; the pending snapshot is published
  last and healed on re-entry. `D3D9ActiveTransform` save/restore is fenced;
  both camera deref chains are guarded and `g_guardDepth` is balanced on the
  handled-exception path.
- **Geometry / per-frame arrays**: no heap allocation in the water backend.
  Detail heightfield (256 KB), foam feature points, body poly table, CSR grid
  and classify scratch are file-scope BSS or bounded stack arrays.
  `WbBufferCountsSane` rejects implausible Im3D counts (<=4096 verts /
  <=4096 idx / <=6 idx per vert / triangle-aligned) before the buffer is
  touched.
- **Null paths**: `!config`, missing style CSO fallback, `!g_d3dDevice`,
  `TestCooperativeLevel` failure, missing GetViewport, non-screen target,
  failed refraction/depth RT creation, empty TempBuffer and legacyFaithful
  all bail before shader/render-state mutation; null texture binds
  (`g_detailTex`, missing scene/depth) are allowed and still unbound by the
  stage mask.
- **Gates preserved**: all `[Water*]`/`[WaterBody]`/`[WaterRes]` receipts,
  `waterM5CausticsGate`, `waterLegacyFaithful` head/defence-in-depth gates and
  the null/wild-pointer guards are unchanged.

## Fixes (all in `water_resources.cpp`)

1. `waterPipe_ReleaseDefaultPoolResources` now calls
   `InvalidateWaterConstCache()` — a device `Reset` wipes shader constants and
   the upload cache is keyed only on `renderFrame`; same doctrine as the
   device-swap branch of `SyncDevice`.
2. `EnsureSceneTexture`: `rt0` is now released even when
   `GetRenderTarget(0, ...)` fails (defensive), and a texture pointer written
   by a **failed** `CreateTexture` is released instead of being nulled.
3. `EnsureDepthTexture`: same failed-create release (previously the out
   pointer was nulled without `Release`).
4. `ScreenSizedTarget`: releases `rt0` on the failed-`GetRenderTarget`
   fallback branch.
5. `EnsureDetailNormalTex`: a non-null out pointer from a **failed**
   AUTOGENMIPMAP create is released before the single-level fallback (this
   path could otherwise overwrite the handle — leak — or use an invalid
   object); failed fallback create also releases.
6. `EnsureFoamTex`: identical AUTOGENMIPMAP/fallback failed-create releases.

## Residual observation (not a leak — left unchanged)

`WaterConstReuse` compares/copies `count` **floats** while callers pass a
**register** count (1 or 4) and `RwD3D9Set*ShaderConstant` uploads `count`
float4 registers. The cache therefore under-compares multi-register blocks
(e.g. the WVP block compares 4 of 16 floats). It cannot leak; fixing it
changes upload cadence/behaviour and is outside this lane. Flagged for the
water-upload owner.

## Validation

Command (run from `C:\Dev\shaisse_hub\skygfx_plus`):

```
python tools/fast_build.py --fastest
```

Exit code: **0** (final clean run, 2026-12-24 06:52:53 UTC) —
`Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,889,728 bytes)`.
ASI bytes: **2,889,728**.

Earlier attempts in the same window exited 1 only because sibling lanes were
building/editing the shared tree concurrently (transient tlog/obj locks plus
an unrelated `texdb_detail.cpp` in-flight error); after retrying when the
tree quieted, the build went green. Verbatim errors seen on those retries
(none in a water TU):

```
ERROR: ...\Microsoft.CppCommon.targets(787,5): error MSB6003: The specified task executable "CL.exe" could not be run. System.IO.IOException: The process cannot access the file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\skygfx.tlog\CL.read.1.tlog' because it is being used by another process.
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_config.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\main_config.obj': Permission denied
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(112,4): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(113,4): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(114,4): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(115,4): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(116,4): error C2065: 'stochasticViews': undeclared identifier
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\menu_settings.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\menu_settings.obj': Permission denied
ERROR: E:\SDKs\imgui-master\imgui_widgets.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\imgui_widgets.obj': Permission denied
```

TU-level evidence: `build/obj/Release/water_resources.obj` recompiled
(2026-12-24 06:50:59 UTC) with **zero diagnostics** from the edited file.

Skips: no shader compile was triggered (`98 up-to-date`); the 15 shaders
without IDR entries are a pre-existing build-script skip.
