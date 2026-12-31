# Dedupe / Cleanup — environment / IBL / reflection pipelines

Date: 2026-12-26 (UTC)
Write scope honoured: `src/render/env_capture.cpp`, `src/render/env_mips.cpp`,
`src/render/env_probe.cpp`, `src/render/envmap.cpp`, `src/render/pipeline_ibl.cpp`,
`src/render/postfx_ibl.cpp`, `src/render/vehicle_env.cpp`, `src/render/neo_env.cpp`,
`docs/reports/dedupe-env-ibl.md` only. No header/out-of-scope file was edited.

## 1. Owner map (before -> after)

| File | Owns (after) | Change in this pass |
|---|---|---|
| `envmap.cpp` | env globals (`reflectionCam/envFB/envZB/reflectionTex`), shared cadence (`EnvCadenceDecide/Commit` + keys), consumer scan, `MakeEnvmapRasters/MakeEnvmapCam`, `ReleaseEnvMapResources`, `RenderReflectionScene`, `SphereReflectionGuard` + sphere span, `RenderSphereReflections`, `ShutdownEnvMap`, `envmaphooks` | Removed dead INTZ generation guard; removed dead `DEBUGENVTEX` quad block, 4 unused `CRenderer::Render*` wrappers, 2 unused `CAtomicModelInfo` getters, unreachable `return false`; cadence unchanged (now also consumed by `neo_env.cpp`) |
| `env_capture.cpp` | alpha-write policy, `EnvCaptureClearColor`, `EnvSkyPolysChecked`, `SkyDrawState` save/restore, checked restore/end/begin helpers, `RenderReflectionMap_leeds` | Unchanged (already uses shared cadence; reviewed — no provable duplicate inside) |
| `env_mips.cpp` | `EnvMapRasterSize`, probe mip chain (`EnvMipBlitLevel/EnvGenerateMips*`), sampler filter authority | Unchanged (single generator; no duplicate mip path exists in scope) |
| `env_probe.cpp` | three-layer fog helpers, capture luma probe, `SkyRTProbe` | Hardened luma probe: COM refs + sysmem lock now owned by the SEH-fenced wrapper and released/unlocked on every fault path |
| `pipeline_ibl.cpp` | once-per-frame `pipeEnsureIBLBuffer` stamp + `[PipeIbl]` receipts | One file-scope `extern g_iblTex` (was 2 function-local); receipts now sampled at the same 2 s probe window instead of every frame; fixed stale header comment |
| `postfx_ibl.cpp` | `g_iblTex`/`g_iblSurf`, `iblAssertIntendedSampler3`, `GetIBLTexture`, `RenderIBLBuffer` | Removed duplicate `extern void *DynamicSky` (already in `skygfx.h`); guarded viewport save/restore on `GetViewport` success |
| `vehicle_env.cpp` | atomic env data alloc, dtor guards, Env1/Env2 xform (PC + native), `SetupEnv/SetupSpec`, `PreRenderUpdate`, ReflectionProfile, `ReleaseVehiclePipeCaches` | Env1Xform/_PC and Env2Xform/_PC each collapsed onto one shared core; cache statics grouped in `VehEnv2Cache` (two instances, same reset contract); removed dead `white4f` |
| `neo_env.cpp` | `CarPipe::MakeScreenQuad/MakeQuadTexCoords`, `CarPipe::RenderEnvTex` + its SEH fence helpers, `ReleaseNeoCarPipeResources` | Local cadence mirror (`CarEnvTexShouldRender` + `carenv*` statics) replaced by shared `EnvCadenceDecide/Commit`; removed dead `#ifdef DEBUGTEX` block; dropped duplicate local `extern` declarations (now from `env_shared.h`) |

Cross-TU contracts untouched: `env_shared.h`, `pipeline_ibl.h`, `vehicle_env.h`,
`neo.h`, `skygfx.h`, `postfx_internal.h` were **not** edited.

## 2. Duplicates removed / consolidated

1. **`neo_env.cpp` — duplicate env cadence implementation (removed ~50 lines + 9 statics).**
   `CarEnvTexShouldRender()` re-implemented `envmap.cpp`'s
   `EnvCadenceDecide/EnvCadenceCommit` (same 2-frame interval, 30 m jump key,
   raster/size/pipe keys) and the comment claimed the shared helper was
   file-static (it is exported in `env_shared.h`). `RenderEnvTex` now calls the
   shared helper with its own `forceRender` keys and `gateConsumer=false`.
   *Delta:* phase resets cleanly to the frame of a forced render and the shared
   frozen-world skip now applies to CAR_NEO too (when paused with the exact same
   camera LTM it reuses the previous identical image instead of re-rendering).
   Frame interval in steady state is identical (every 2nd `renderFrame`).
   `ReleaseNeoCarPipeResources` no longer resets private keys; the shared keys
   are cleared by `ReleaseEnvMapResources()` which `OnDeviceReset` calls first
   (`postfx_reset.cpp:375` before `:378`).

2. **`vehicle_env.cpp` — duplicate Env2 xform bodies (4 functions -> 2 cores + wrappers).**
   `CCustomCarEnvMapPipeline__Env2Xform` and `__Env2Xform_PC` were byte-for-byte
   the same ~85-line computation over two sets of cache statics; both now call
   `vehEnv2XformCore(..., VehEnv2Cache&, negateX, tag)`. `Env1Xform` and
   `Env1Xform_PC` likewise collapse onto `vehEnv1XformCore` (differ only in
   envmat source, `betaEnvmaptest` tweak and x sign). Cache fields/types and the
   per-variant object identity key (`atomic`) are preserved, as are the
   `[VehEnv] env1/env2/env1pc/env2pc` receipts, `renderFrameCounter` writes and
   all finite/normalize guards. `ReleaseVehiclePipeCaches` still clears both
   cache instances.

3. **`envmap.cpp` — stale INTZ generation guard (removed).**
   `DepthHook_IntzGeneration()` is a constant-0 stub (`depthhook.cpp:42-45`,
   INTZ hook removed), so `genStale` could never be true: `envRasterGenValid` is
   set true at create and set false only where `envFB` is also NULLed. Removed
   `envRasterGen`/`envRasterGenValid`, the extern and the `genStale` term;
   reset invalidation remains `ReleaseEnvMapResources()` (unchanged). Comments
   updated to state the real contract (matches `verify-env-mirror.md` S2).

4. **`pipeline_ibl.cpp` — duplicate `extern IDirect3DTexture9 *g_iblTex`** was
   declared inside both receipt functions; now one file-scope declaration.
   `postfx_ibl.cpp` had a redundant `extern void *DynamicSky;` (already
   `skygfx.h`); removed.

5. **Dead code removed (all provably unreferenced / compiled out):**
   - `envmap.cpp`: `#ifdef DEBUGENVTEX` quad builder block (dead, duplicate of
     `CarPipe::MakeScreenQuad`), `#ifdef DEBUG` stub; `CRenderer::RenderRoads`,
     `RenderEverythingBarRoads`, `RenderFadingInEntities`,
     `RenderFadingInUnderwaterEntities` member wrappers (0 callers; live
     wrappers are `CRenderer__*` in `neo_render.cpp`); unused inline
     `CAtomicModelInfo::GetIsPlantFriendly` / `GetDontCollideWithFlyer`;
     unreachable `return false;` after `return` in `CEntity::GetIsOnScreen`.
   - `neo_env.cpp`: dead `#ifdef DEBUGTEX` draw block at the end of
     `RenderEnvTex`; duplicate `extern` decls for `RenderReflectionScene` /
     `SkyRTProbe`.
   - `vehicle_env.cpp`: `white4f` (0 references).

## 3. Per-frame device / state / refcount redundancy

- **`pipeline_ibl.cpp` receipts were probing the device every frame.**
  `pipeIblCaptureReceipt` (`GetLevelDesc`+`GetLevelCount`) and `pipeIblS3Receipt`
  (`GetTexture(3)` AddRef/Release + 5 `GetSamplerState`) ran every frame even
  though their log lines are `dbglog_throttle`-limited to one per tag per 2 s.
  Both now run behind `pipeIblProbeDue()` sampled at the same
  `DBGLOG_THROTTLE_MS` window: per-frame COM refcount churn and ~7 device
  queries/frame removed. Log contract preserved (same lines/tags, at most one
  per 2 s); an anomaly on a frame between probe ticks is reported at the next
  tick (max delay 2 s).
- **`vehicle_env.cpp`**: no per-frame device churn found beyond the intended
  `[VehEnv]` receipt (once/frame max, throttled).

## 4. Hardening pass

- **`env_probe.cpp` `EnvProbeCaptureLuma`**: previously the whole body ran
  under an outer `__try/__except`, so a fault after `GetRenderTarget` (AddRef)
  or `CreateOffscreenPlainSurface` (AddRef) / `LockRect` stranded the COM
  surface(s) (or left the system surface locked) because the locals were inside
  the unwound frame. Body is now a POD helper filling out-pointers
  (`rt`, `sys`, `locked`) and the single SEH-fenced wrapper releases both
  surfaces and unlocks a held lock after the fence on every path (mirrors
  `PostFX_ProbeCameraRaster`). Log strings/math unchanged; throttle check moved
  to the wrapper (same order, before any device call).
- **`postfx_ibl.cpp` `RenderIBLBuffer`**: `GetViewport(&oldVP)` success is now
  tracked (`vpSaved`); the viewport is only restored/replayed when the entry
  read succeeded (previously an uninitialized `oldVP` could be written back).

## 5. Checked and deliberately NOT changed (live / not duplicates)

- **`env_mips.cpp`**: one generator (`EnvGenerateMips`) called by both capture
  tails; no duplicate StretchRect/mip loop exists in scope. Other
  `StretchRect`/`GenerateMipSubLevels` sites in the tree (water history,
  postfx temporal, mirror) are different targets/owners.
- **`env_probe.cpp` fog trio** (`EnvFogSave/Set/Restore`) is the single
  three-layer helper in the env pipe; `neo_env.cpp` uses its own car
  `carFog*3L` (out of scope, `neo_state.h`).
- **Three-layer render-state writes** (`RwRenderStateSet` + `RwD3D9SetRenderState`
  + raw `dev->SetRenderState`) in `env_capture.cpp`/`envmap.cpp`/`postfx_ibl.cpp`
  are intentional layer-sync doctrine, not duplicates.
- **Luma probes**: `EnvProbeCaptureLuma` (env, live, throttled) and
  `PostFX_ProbeCameraRaster` (`postfx_receipts.cpp:176`, `postfxDumpDebug`-gated)
  share an idiom but are distinct consumers; not merged (out of scope too).
- **`neo_env.cpp` SEH helpers** (`CarEnvTexCheckedReBegin/EndUpdate`) are
  near-identical to `EnvSwapCheckedReBegin`/`EnvCheckedEndUpdate`
  (`env_capture.cpp`) but carry distinct receipts (`[EnvTex]` vs `[EnvSwap]`)
  and `EnvSwapCheckedReBegin` is declared in out-of-scope `env_shared.h`; kept.
- **`neo_env.cpp` target restore after re-begin**: `CarEnvTexRestoreDeviceTargets`
  re-sets RT0/DS/viewport after `CarEnvTexCheckedReBegin` even when the re-begin
  already bound them; intentional belt-and-braces fallback for a faulted
  re-begin, kept.
- **`vehicle_env.cpp`**: `Env1Xform`/`Env2Xform` native and `_PC` variants are
  all live (PS2/Spec/Xbox callbacks vs `defaultFuncs.cpp` PC callback);
  `CCustomCarEnvMapPipeline__Init`'s initial `rwFILTERLINEAR` on `reflectionTex`
  is kept because it is the fallback when `MakeEnvmapRasters` fails to create
  rasters.
- **`envmap.cpp` `MakeEnvmapRasters`** only writes the texture filter when
  creating rasters (not a duplicate of `EnvMipFilterApply`, which is the
  post-generation authority).

## 6. External notes (out of scope — not edited)

| Location | Note |
|---|---|
| `src/render/pipeline_ibl.h:6` | Stale comment: says `RenderIBLBuffer()` is owned by `envmap.cpp`; it lives in `postfx_ibl.cpp` (fixed in `pipeline_ibl.cpp` only). |
| `src/skygfx.h:1512` | `RenderIBLBuffer` declared; `g_iblTex` has no `skygfx.h` declaration, forcing per-TU `extern IDirect3DTexture9 *g_iblTex;` in `pipeline_ibl.cpp`, `buildingPipe.cpp`, `vehiclePipe.cpp`, `vehicle_glass.cpp`, `menu_internal.h`, `debugmenu_ui.cpp`. Central declaration in `skygfx.h` would remove these aliases (header out of lane scope). |
| `src/core/menu_internal.h:307`, `src/core/debugmenu_ui.cpp:53` | Duplicate `extern IDirect3DTexture9 *g_iblTex;` declarations (same symbol as `postfx_internal.h:444`). |
| `src/render/postfx_reset.cpp:375` / `:378` | `ReleaseEnvMapResources()` must stay before `ReleaseNeoCarPipeResources()` — CAR_NEO now shares `envUpdate*` cadence keys, which only `ReleaseEnvMapResources` clears. Current order is correct; do not reorder. |
| `src/core/main_scene.cpp:1508-1511` | CAR_NEO calls `CarPipe::RenderEnvTex()`; CAR_LCS/VCS call `RenderReflectionMap_leeds()`; other pipes rely on `RenderSphereReflections` via the `CRenderer__ConstructRenderList` hook. All three entry points were verified reachable (INI `vehiclePipe=Neo/Leeds/LCS/VCS/Env/Modern/Mobile`, `main_config.cpp:1517-1524`, presets table) — none removed. |
| `src/render/depthhook.cpp:42-45` | `DepthHook_IntzGeneration()` constant-0 stub; other consumers (`main_scene.cpp:610`, `postfx_depth.cpp`) still call it — out of lane scope. |
| `docs/reports/verify-env-mirror.md` S3/S4 | Open items on leeds tail (mip ordering vs RT0 restore; unguarded entry `RwCameraEndUpdate` was already moved inside the fence by the prior leak-audit pass). Not a dedupe item; not changed here. |

## 7. Validation

- Pre-build: `tasklist | grep -i gta_sa` -> no `gta_sa.exe` running (initial
  check at lane start saw it running; re-checked before building, quiet).
- Build: `python tools/fast_build.py --fastest`
  - Run 1 (~141 s): MSBuild OK; output `E:\games\gtasa_skygfx_plus\skygfx.asi`
    2,714,624 bytes, mtime 2026-12-26 00:29:05 UTC. `env_probe.obj`,
    `envmap.obj`, `neo_env.obj`, `pipeline_ibl.obj` (00:27) and
    `postfx_ibl.obj`, `vehicle_env.obj` (00:28) all recompiled.
  - Run 2 (verification, exit code captured): **exit 0**; ASI 2,715,136 bytes,
    mtime 2026-12-26 00:29:47 UTC (size delta is a concurrent out-of-lane edit
    landing between runs; no errors/warnings in build output, no lock retries
    needed).
  - Errors/warnings: 0 in build output.
- No runtime/game launch performed (not requested).

Fix type: dedupe | Duration: 2026-12-26T00:20:41Z - 2026-12-26T00:31:11Z (build verification to 00:29:47Z) | Files: src/render/envmap.cpp, src/render/env_probe.cpp, src/render/pipeline_ibl.cpp, src/render/postfx_ibl.cpp, src/render/vehicle_env.cpp, src/render/neo_env.cpp, docs/reports/dedupe-env-ibl.md
