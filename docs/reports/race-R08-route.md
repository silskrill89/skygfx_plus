# Race R08 — Route-line renderer (P2)

Status: bounded, compile-clean standalone route-line module implemented, build-wired.
Lane: `fixer` (R08). Snapshot: 2026-12-25T19:21:45Z (start) → 2026-12-25T19:22:25Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §8/§9 P2 R08, `docs/reports/race-R06-checkpoints.md`, `docs/reports/race-R07-markers.md`, `src/race/race_checkpoints.h`, `src/race/race_markers.h/.cpp`, `src/race/race_internal.h` (read-only), `src/skygfx.h` (R03 race keys).

Write scope honoured: new `src/race/race_route.h`, `src/race/race_route.cpp`; `build/skygfx.vcxproj` + `.filters` (only `race_route.h/.cpp` added); this report. Not edited: menu files, `main_hooks.cpp`, `race_core/state/checkpoints/markers`, `skygfx.h`, `main_config.cpp`, `race_data.*`, `race_internal.h`.

## 0. Outcome

- **Standalone module** in the R07 style, no game-address hook installed: `RaceRoute_Prepare(timeSeconds)` snapshots the active route from the R06 `RaceCheckpoints` API; `RaceRoute_Render(view)` builds + draws bounded screen-space route segments through the in-tree Im2D path with full 3-layer state save/restore and an SEH fence; `RaceRoute_RenderScene()` is the one-call convenience for R10. Link anchor keeps the TU + receipt templates in the ASI until R10 wires a caller.
- **Render mechanism:** screen-space triangle list (`RwIm2DVertex` + `RwImVertexIndex` static arrays, untextured vertex-coloured) via `guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ..., "race_route")`, with state entered/restored only through existing helpers:
  - `SaveRawGeomStates` / `RestoreRawGeomStates` (RAW_GEOM_STATE_COUNT raw D3D9 states),
  - `pipeEnterCullMode` / `pipeForceCullMode(rwCULLMODECULLNONE)` / `pipeExitCullMode`,
  - `CPostEffects::ImmediateModeRenderStatesStore` / `ImmediateModeRenderStatesSet` / `ImmediateModeRenderStatesReStore`,
  - `_rwD3D9RenderStateFlushCache`.
  Restore runs in `__finally` on success and fault. No new textures, shaders, render targets, COM objects/AddRefs, or heap.
- **Route line:** points copied (≤64) from `RaceCheckpoints_GetPoint`; segments connect successive checkpoints plus the last→first lap loop when `lapCount > 1` (circuit). Drawn at checkpoint `z + RACE_ROUTE_LIFT_M (0.60 m)` in world space projected to screen. Current leg (segment ending at current target index; wrap leg when target==0 on a circuit) = bright pulsing cyan-white core + halo; legs ahead = medium cyan; trail behind = dim amber.
- **Config gate:** `config != NULL && raceEnable != 0 && legacyFaithful == 0 && raceRouteLineEnable != 0`. Disabled path returns before any checkpoint query, geometry build or draw and emits at most one one-shot skip line per reason; `legacyFaithful=1` forces all route-line activity off.
- **Build:** `python tools/fast_build.py --fastest` exit 0 first attempt; `race_route.obj` 115,972 B; ASI 3,216,384 B, mtime 2026-12-25T19:22:18Z; receipt templates present in ASI.

## 1. API (`src/race/race_route.h`)

Constants: `RACE_ROUTE_API_VERSION=1`, `RACE_ROUTE_MAX_POINTS=64`, `RACE_ROUTE_MAX_SEGMENTS=64`, `RACE_ROUTE_MAX_VERTS=256`, `RACE_ROUTE_MAX_INDICES=384`, `RACE_ROUTE_LIFT_M=0.60f`, `RACE_ROUTE_MAX_DIST_M=2000.0f`, `RACE_ROUTE_SCREEN_MARGIN_PX=380.0f`, `RACE_ROUTE_TIME_WRAP_S=3600.0f`, receipt caps 256 ready / 128 render.

Types (POD):
- `RaceRouteSkipReason` — `NONE, NO_CONFIG, DISABLED, ROUTE_LINE_DISABLED, INACTIVE, FINISHED, ABORTED, NO_ROUTE, INVALID_POINT, NO_VIEW, BAD_VIEW, NO_CAMERA, NO_DEVICE`.
- `RaceRoutePoint` — `x, y, z, kind`.
- `RaceRouteView` — `parallel, right[3], up[3], at[3], pos[3], viewWinX, viewWinY, nearZ, screenW, screenH`.
- `RaceRouteState` — generation/prepared/pointCount/segCount/currentIndex/currentSeg/lap/lapCount/isLoop/routeId/timeSec, `points[64]`, skip/fault/ready/render counters and change-only receipt signatures.

Functions:
- `int RaceRoute_Prepare(float timeSeconds)` — config gate, SEH-fenced copy of active route points + metadata; time sanitised (NaN/negative → 0, wrapped mod 3600 s); returns segment count (0..64).
- `int RaceRoute_FillViewFromCamera(RaceRouteView* out)` — reads `Scene.camera` (`RwCameraGetFrame` + `RwFrameGetLTM`, `viewWindow`, `nearPlane`, `frameBuffer` W/H with `RsGlobal` fallback), all null/finite/SEH guarded; returns 1/0.
- `int RaceRoute_Render(const RaceRouteView* view)` — projects, builds and draws prepared segments; returns drawn segment count 0..64; SEH-fenced build + draw; restores state in `__finally`.
- `int RaceRoute_RenderScene(void)` — config gate + FillViewFromCamera + Render convenience for R10.
- Queries: `RaceRoute_GetState()`, `RaceRoute_IsPrepared()`, `RaceRoute_GetVersion()`, `RaceRoute_SkipReasonName(reason)`.

## 2. Geometry / budgets

- Segments: `count - 1 + isLoop` (≤64). Per segment 1 quad (4 verts / 6 indices); current leg emits glow + core (2 quads). Caps 64 segs / 256 verts / 384 indices; `R_AddQuad` checks caps + 16-bit index range every quad.
- Ordering: current leg emitted first (pass 0) so the budget never crowds out the highlight; remaining legs in route order (pass 1).
- Projection: pure math on the view snapshot; perspective requires `vz > 1e-4` and `vz <= 2000 m`; parallel path divides by `viewWin`; finite checks on every intermediate; screen size bounded [1, 16384].
- Culling: point invalid if non-finite, behind camera, >2000 m or projection overflow; segment skipped if either endpoint invalid or its bbox lies completely outside `screen ± 380 px`; zero-length/degenerate strokes skip.
- Stroke thickness: trail 2.2 px, ahead 3.0 px, current core 5.0 px + halo 12.0 px; alpha/screen coords clamped; pulse `0.5+0.5*sin(time*4)`, finite-fallback.
- Animation time stored sanitised in Prepare, wrap 3600 s.

## 3. Receipts (`[Race]` only, one-shot / change-only / bounded)

```
[Race] route ready segs=<n>                                   (change-only, cap 256)
[Race] route render segs=<n>                                  (change-only, cap 128)
[Race] route skip reason=<no_config|disabled|route_line_disabled|inactive|finished|aborted|no_route|invalid_point|no_view|bad_view|no_camera|no_device> (one-shot per reason)
[Race] route fault where=<prepare|view|build|draw>            (one-shot per site)
```
No per-frame logging; disabled path emits at most one skip line per reason for process lifetime.

## 4. Validation

### 4.1 Game process
- Before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0).
- After build/deploy: same result (exit 0).

### 4.2 Build wiring check (temp Python XML/path check, `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\r08_check_xml.py`)
- `build/skygfx.vcxproj`: XML OK; 69 ClInclude, 287 ClCompile; 0 duplicate Include entries; 0 missing paths; `race_route.h/.cpp` present.
- `build/skygfx.vcxproj.filters`: XML OK; 15 ClInclude, 12 ClCompile; 0 duplicates; 0 missing paths; `race_route.h/.cpp` present under `src`.
- `git diff` for the build files includes pre-existing working-tree changes from other lanes plus only the two `race_route` additions from this lane.

### 4.3 Build — `python tools/fast_build.py --fastest`
- Exit code: **0** (first attempt, no transient locks, no retries).
- Shaders: `0 compiled, 96 up-to-date, 0 failed`.
- MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,216,384 bytes)`; deploy already deployed; `Build Summary (4.80s total)`.
- Object: `build/obj/Release/race_route.obj` — 115,972 bytes, mtime 2026-12-25T19:22:16Z.
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,216,384 bytes**, mtime **2026-12-25T19:22:18Z** (previous R07 3,205,120 B; delta +11,264 B).
- ASI binary grep: present templates (each count 1):
  - `[Race] route ready segs=%d`
  - `[Race] route render segs=%d`
  - `[Race] route skip reason=%s`
  - `[Race] route fault where=%s`
  - phase tag `race_route`; fault tags `RaceRouteFaultPrepare/Build/Draw/View`.

### 4.4 Skips / unverified
- No game boot / no `skygfx_dbg.log` runtime receipt: not requested; `raceEnable=0` default and no frame/render hook is installed by this lane.
- No in-game visual test: `RaceRoute_Prepare/RenderScene` have no caller until R10 wires a verified render context.
- No standalone harness was run for R08 (not requested); projection/segment logic mirrors the build-verified R07 math.

## 5. Hardening / leak / refcount / fault-cleanup pass

- **No heap / no per-frame allocation:** one static POD struct (`RaceRouteState`, .bss) + two static Im2D arrays (`RwIm2DVertex[256]`, `RwImVertexIndex[384]`); no `new`/`malloc`; no C++ objects with destructors in SEH functions (`/Zc:threadSafeInit-` safe); no `std::`.
- **Bounds:** points ≤64, segs ≤64, verts ≤256, indices ≤384 (checked per quad and per draw); screen coords clamped ±8192; receipt caps 256 ready / 128 render; 13 one-shot skip reasons; routeId bounded NUL-terminated copy.
- **Disabled path zero work:** `R_ConfigGate` returns before any `RaceCheckpoints_*` call, geometry build or draw; `R_ClearPrepared` early-outs when already empty; one-shot skip receipt per reason.
- **legacyFaithful:** treated exactly as disabled in Prepare/Render/RenderScene; no route state prepared or drawn.
- **SEH fences:** Prepare core, camera view fill, geometry build (incl. `RwIm2DGetNearScreenZ`), and draw block (`__try/__except` inside `__try/__finally` so restoration runs on normal exit, swallowed render fault and partial setup); faults increment `faultCount`, emit one-shot `route fault where=...`, fail closed (return 0).
- **State save/restore (all exits):** raw snapshot via `SaveRawGeomStates`/`RestoreRawGeomStates`, cull via `pipeEnterCullMode`/`pipeExitCullMode` with `cullSaved` flag, Im2D via `ImmediateModeRenderStatesReStore` with `imStored` flag in `__finally`; `guardedIm2DRender` clears `overrideIm2dPixelShader` on success and fault.
- **No resource leaks / refcounts:** zero texture/shader creation, zero COM calls that AddRef, no file handles, no game-memory writes, no hook installs; `d3d9device`, `Scene.camera`/frame/LTM null-guarded.
- **NaN / division safety:** finite checks on camera axes/pos, view window, near plane, screen size, view fields, world coords, projection intermediates, sin/pulse outputs, stroke deltas/normals; divisors (`viewWin`, `vz`, `denom`, length) epsilon-guarded; zero-length segments skip.
- **Culling / viewport:** behind-camera (perspective `vz <= 1e-4`), >2000 m distance, off-screen ±380 px bbox margin, non-finite inputs; behind-camera endpoints cull the segment (no near-plane clip; a leg fully behind camera is simply not drawn).
- **Idempotency / stale state:** Render drops a prepared snapshot if `RaceCheckpoints` is no longer active/finished/aborted; Prepare re-clears cleanly on inactive/finished/aborted/no-route/invalid-point; generation bumped on each prepared snapshot; ready receipt re-fires after a cleared state.
- **Single point of truth:** route data owned by R06 (copied points); R08 copies bounded points again so R06 reset cannot dangle mid-render.

## 6. Hand-off for R10

1. Call `RaceRoute_Prepare(timeSec)` from the verified per-frame tick (alongside `RaceMarkers_Prepare`/`RaceCore_Tick`), same accumulated monotonic seconds.
2. Call `RaceRoute_RenderScene()` from the verified render context where the main scene camera is begun and `Scene.camera` is the main camera (same site recommended for R07; fails closed via `guardedIm2DRender`'s begun-camera gate if called outside).
3. Remove `RaceRoute_LinkAnchor` (`/INCLUDE:_RaceRoute_LinkAnchor` in `race_route.cpp`) once a real caller references `RaceRoute_Prepare`/`RaceRoute_RenderScene`.

Fix type: race | Duration: 2026-12-25T19:21:45Z-2026-12-25T19:22:25Z | Files: src/race/race_route.h, src/race/race_route.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R08-route.md
