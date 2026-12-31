# Race R07 — Race markers module (P2)

Status: bounded, compile-clean standalone markers module implemented, build-wired.
Lane: `fixer` (R07). Snapshot: 2026-12-25T19:18:30Z (start) → 2026-12-25T19:21:10Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §5.3/§8.1/§8.2/§8.4/§9 P2 R07/§11, `docs/reports/race-R06-checkpoints.md`, `docs/reports/race-R04-core-hooks.md`, `docs/reports/race-R01-data-parser.md`, `src/race/race_checkpoints.h`, `src/race/race_data.h`, `src/race/race_internal.h` (read-only), `src/skygfx.h` (R03 race keys), `src/render/pipelinecommon.cpp`, `src/render/postfx_utils.cpp`, `src/render/postfx_atmos.cpp`, `src/render/mirrorPass.cpp`, `src/core/main_scene.cpp` (read-only).

Write scope honoured: new `src/race/race_markers.h`, `src/race/race_markers.cpp`; `build/skygfx.vcxproj` + `.filters` (only `race_markers.h/.cpp` added); this report. Not edited: `race_data.*`, `race_internal.h` (R01 lock), `race_core.*`/`race_state.*`/`race_hooks.*` (R04 lane files), `race_checkpoints.*` (R06), `main_hooks.cpp`, `main_scene.cpp`, `main_config.cpp`, `skygfx.h`, `pipeline_state.*`, menu/world files, INI/ASI files, data packs.

## 0. Outcome

- **Standalone module** with no game-address hook installed (plan §8.4/§11 discipline): `RaceMarkers_Prepare(...)` snapshots the current + next checkpoint from the R06 `RaceCheckpoints` API; `RaceMarkers_Render(view)` draws bounded world-space markers through the in-tree Im2D path with full 3-layer state save/restore and an SEH fence; `RaceMarkers_RenderScene()` is the one-call convenience for the future verified render hook (R10). No edit to `main_hooks.cpp` / `race_hooks.cpp`.
- **Render mechanism (provable in-ASI path):** screen-space triangle list (`RwIm2DVertex` + `RwImVertexIndex` static arrays, untextured vertex-coloured) drawn via the existing SEH choke-point `guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ...)` (same FFP Im2D dispatch used in-tree by postfx/mirror/neo passes), with state entered/restored through existing helpers only:
  - `SaveRawGeomStates` / `RestoreRawGeomStates` (9 raw D3D9 states: alpha test/cull/Z/blend/blendop/blendfactor),
  - `pipeEnterCullMode` / `pipeForceCullMode(rwCULLMODECULLNONE)` / `pipeExitCullMode` (3-layer cull),
  - `CPostEffects::ImmediateModeRenderStatesStore` / `ImmediateModeRenderStatesSet` / `ImmediateModeRenderStatesReStore` (game's Im2D rw-state block),
  - `_rwD3D9RenderStateFlushCache` after the texture-raster NULL transition (tree idiom).
  No new textures, shaders, render targets, COM objects/AddRefs, or heap; no pipeline-state edit.
- **Projection:** pure math on a `RaceMarkerView` snapshot (camera right/up/at/pos, view window, near plane, screen size). `RaceMarkers_FillViewFromCamera` fills it read-only from `Scene.camera` (`RwCameraGetFrame` + `RwFrameGetLTM`, `viewWindow`, `nearPlane`, `frameBuffer` W/H with `RsGlobal` fallback), finite/null/SEH guarded; behind-camera, >2000 m, non-finite, and off-screen (380 px margin) markers are culled.
- **Marker visuals (neutral, no branding/text):**
  - `0 ring` — amber ring (16-segment band)
  - `1 arrow` — cyan chevron with bounded ±2 px bob (current only)
  - `2 gate` — pale-blue two pillars + top bar (half-width from checkpoint radius, clamped)
  - `3 finish` — 16-segment checkered white/dark ring
  - current target: bright alpha pulse (`sin(time*4)`, 0.70..1.00), full size; next preview (next index or circuit wrap when `lap+1 < lapCount`): 0.62× size, 0.45 alpha, no pulse.
- **Config gate:** `config != NULL && raceEnable != 0 && legacyFaithful == 0 && raceHudEnable != 0` (`raceHudEnable` gates the in-race visual overlay; `raceRouteLineEnable` belongs to R08 route-line work). Disabled path returns before any checkpoint query, geometry build or draw call and emits at most one one-shot skip line per reason; `legacyFaithful=1` forces all marker activity off.
- **Build:** `python tools/fast_build.py --fastest` exit 0 first attempt; `race_markers.obj` built (126,470 B); ASI 3,205,120 B, mtime 2026-12-25T19:20:47Z; ASI contains `[Race] markers` / `[Race] marker skip` receipt templates.

## 1. API (`src/race/race_markers.h`)

Constants: `RACE_MARKERS_API_VERSION=1`, `RACE_MARKER_MAX_MARKERS=2` (current + next preview), `RACE_MARKER_MAX_VERTS=256`, `RACE_MARKER_MAX_INDICES=384`, `RACE_MARKER_MAX_QUADS=64`, radius clamp `RACE_MARKER_MIN_PX=12`..`RACE_MARKER_MAX_PX=200`, gate half-width cap 360 px, fallback radius 24 px, max distance 2000 m, time wrap 3600 s, receipt caps 256 ready / 128 render.

Types (all POD):
- `RaceMarkerSkipReason` — `NONE, NO_CONFIG, DISABLED, HUD_DISABLED, INACTIVE, FINISHED, ABORTED, NO_ROUTE, NO_TARGET, INVALID_POINT, NO_VIEW, BAD_VIEW, NO_CAMERA, NO_DEVICE`.
- `RaceMarkerEntry` — `index, kind, x, y, z, radius, isCurrent`.
- `RaceMarkerView` — `parallel, right[3], up[3], at[3], pos[3], viewWinX, viewWinY, nearZ, screenW, screenH`.
- `RaceMarkersState` — prepared/count/routeCount/currentIndex/nextIndex/lap/lapCount/routeId/timeSec, `markers[2]`, skip/fault/ready/render counters and change-only receipt signatures.

Functions:
- `int RaceMarkers_Prepare(float timeSeconds)` — config gate, then snapshot current (`RaceCheckpoints_GetIndex/GetPoint`) + next preview from the R06 API (`GetCount`, `GetLap/GetLapCount`, `GetRouteId`); time sanitised (NaN/negative → 0, wrapped mod 3600 s); SEH-fenced; returns marker count 0..2.
- `int RaceMarkers_FillViewFromCamera(RaceMarkerView* out)` — reads `Scene.camera` view snapshot; returns 1/0.
- `int RaceMarkers_Render(const RaceMarkerView* view)` — builds + draws prepared markers, returns drawn marker count 0..2; SEH-fenced build + draw; restores state in `__finally` on both success and fault.
- `int RaceMarkers_RenderScene(void)` — config gate + FillViewFromCamera + Render convenience for the verified hook (R10).
- Queries: `RaceMarkers_GetState()`, `RaceMarkers_IsPrepared()`, `RaceMarkers_GetVersion()`, `RaceMarkers_SkipReasonName(reason)`.

## 2. Geometry / budgets

- Per-marker quad counts: ring 16, arrow 2 strokes, gate 3, finish 16; worst case 2 × finish = 32 quads = 128 verts / 192 indices, inside the 256/384 static caps.
- Every quad emitter checks finite corners, clamps coordinates to ±8192 px, and drops emission when vertex/index caps are reached; `M_AddQuad` also guards the 16-bit index range.
- Radius: `checkpoint.radius × pixels-per-metre(depth)`; non-finite/≤0 falls back to 24 px; clamped 12..200 px; next preview 0.62× (min 6 px). Gate half-width clamped 18..360 px, height 20..140 px, thickness 2.5..8 px.
- Off-screen cull: center outside ±380 px margin of `screenW/H`; behind-camera: `viewZ <= 1e-4` for perspective; distance cull `viewZ > 2000 m`; non-finite world/radius/view inputs skipped.
- Animation time: stored sanitised in Prepare, wrap 3600 s, pulse/bob derived with `sinf` and finite-fallback.

## 3. Receipts (`[Race]` only, one-shot / change-only / bounded)

Emitted by code:
```
[Race] markers ready count=<n> current=<1-based> total=<n> next=<1-based|0> kind=<ring|arrow|gate|finish> route=<id>   (change-only, cap 256)
[Race] markers render count=<n> kind=<ring|arrow|gate|finish|mixed>                                                      (change-only, cap 128)
[Race] marker skip reason=<no_config|disabled|hud_disabled|inactive|finished|aborted|no_route|no_target|invalid_point|no_view|bad_view|no_camera|no_device> (one-shot per reason)
[Race] markers fault where=<prepare|view|build|draw>                                                                    (one-shot per site)
```
No per-frame logging; disabled path emits at most one skip line per reason for the process lifetime.

## 4. Validation

### 4.1 Game process
- Before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0). No wait needed.
- After build/deploy: same command → same result (exit 0).

### 4.2 Build wiring check (temp Python XML/path check)
- `build/skygfx.vcxproj`: XML OK; 68 ClInclude, 286 ClCompile; no duplicate Include entries (the two `None` entries are the pre-existing shared `<ClCompile>` settings blocks at lines 59/96); `race_markers.h/.cpp` present, paths exist.
- `build/skygfx.vcxproj.filters`: XML OK; no duplicates; `race_markers.h/.cpp` present under `src`.
- `git diff` for the build files shows only the two `race_markers` additions from this lane (other working-tree changes predate this lane).

### 4.3 Build — `python tools/fast_build.py --fastest`
- Exit code: **0** (first attempt, no transient locks, no retries).
- Shaders: `0 compiled, 96 up-to-date, 0 failed`.
- MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,205,120 bytes)`; deploy already deployed; `Build Summary (8.05s total)`.
- Object: `build/obj/Release/race_markers.obj` — 126,470 bytes, mtime 2026-12-25T19:20:43Z.
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,205,120 bytes**, mtime **2026-12-25T19:20:47Z** (previous R06 3,193,344 B; delta +11,776 B).
- ASI binary grep `[Race] marker`: present templates:
  - `[Race] markers ready count=%d`
  - `[Race] markers render count=%d`
  - `[Race] marker skip reason=%s`
  - `[Race] markers fault where=%s`

### 4.4 Skips / unverified
- No game boot / no `skygfx_dbg.log` runtime receipt: not requested; `raceEnable=0` default and no frame/render hook is installed by this lane.
- No in-game visual/drive test yet: `RaceMarkers_Prepare/RenderScene` have no caller until R10 wires a verified render context.
- No byte-verify of SA pickup / `CCheckpoint` / `CRadar` addresses was performed; the plan's preferred native path remains [OPEN]. This lane implements only the own-draw fallback. Radar blips are not implemented (no verified `CRadar` site and no own blip list in scope); the prepared marker state is available for a future blip/route-line lane.
- `raceRouteLineEnable` is not consumed here (R08 route line / arrows).

## 5. Hardening / leak / refcount / fault-cleanup pass

- **No heap / no per-frame allocation:** state is one static POD struct (`RaceMarkersState`, .bss) + two static Im2D arrays (`RwIm2DVertex[256]`, `RwImVertexIndex[384]`); no `new`/`malloc`; no C++ objects with destructors in SEH functions (`/Zc:threadSafeInit-` safe); no `std::` usage.
- **Bounds:** markers ≤ 2, quads ≤ 64, verts ≤ 256, indices ≤ 384 (checked per quad and per draw); screen coords clamped ±8192; receipt caps 256 ready / 128 render; skip reasons ≤ 14 one-shot; routeId copied with bounded NUL-terminated copy.
- **Disabled path zero work:** `M_ConfigGate` returns before any `RaceCheckpoints_*` call, geometry build or draw; `M_ClearPrepared` early-outs when already empty; only one one-shot skip receipt per reason.
- **legacyFaithful:** `config->legacyFaithful != 0` is treated exactly as disabled in both Prepare and Render/RenderScene; no marker state is prepared or drawn.
- **SEH fences:** Prepare core, camera view fill, geometry build (incl. `RwIm2DGetNearScreenZ`), and the draw enter/draw/restore block (nested `__try/__except` inside `__try/__finally` so restoration runs on normal exit, swallowed render fault, and partial setup); faults increment `faultCount`, emit one-shot `markers fault where=...`, and fail closed (return 0).
- **State save/restore (all exits):** `SaveRawGeomStates`/`RestoreRawGeomStates` (raw snapshot pre-seeded by helper), `pipeEnterCullMode`/`pipeExitCullMode` paired with `cullSaved` flag, `CPostEffects::ImmediateModeRenderStatesReStore` paired with `imStored` flag in `__finally`; `guardedIm2DRender` clears `overrideIm2dPixelShader` on both success and fault; raw device writes matched by the captured restore.
- **No resource leaks / refcounts:** zero texture creations, zero shader/COM calls that AddRef, no file handles, no game-memory writes, no hook installs. `d3d9device` null-guarded; `Scene.camera`/frame/LTM null-guarded.
- **NaN / division safety:** finite checks on camera axes/pos, view window, near plane, screen size, view fields, world coords, radius, projection intermediates, sin/cos outputs and quad corners; divisors (`viewWin`, `vz`, `denom`, length) epsilon-guarded; degenerate/zero/overflow radius falls back to 24 px; degenerate stroke length skips.
- **Culling / viewport:** behind-camera (perspective `vz <= 1e-4`), >2000 m distance, off-screen ±380 px margin, non-finite inputs; screen size bounded [1, 16384].
- **Idempotency / stale state:** Render drops a prepared snapshot if `RaceCheckpoints` is no longer active/finished/aborted; Prepare re-clears cleanly on inactive/finished/aborted/no-route/invalid-point; generation bumped on each prepared snapshot; ready receipt re-fires after a cleared state.
- **Neutral style:** drawn markers are geometric primitives with neutral colours; no text, logos or mod/product names anywhere; receipts use only the internal `[Race]` tag.

## 6. Hand-off for R10 (exact hook site needed)

No hook was installed here (no unverified game-address hook; `main_hooks.cpp`/`race_hooks.cpp` out of scope). R10 should:

1. Call `RaceMarkers_Prepare(timeSec)` from the verified per-frame tick (alongside `RaceCore_Tick` / `RaceCheckpoints_Update`); pass accumulated race/session seconds (monotonic, wrapped internally).
2. Call `RaceMarkers_RenderScene()` from a verified render context **while the main scene camera is begun and `Scene.camera` is the main camera** — the in-tree candidate is the existing `RenderEffects` intercept (`InterceptCall(&RenderEffects_orig, RenderEffects_hook, 0x53EAD3)` in `src/core/main.cpp`; `RenderEffects_hook` in `src/core/main_scene.cpp` wraps `RenderEffects` + `CPostEffects::Render` inside `RenderScene`), i.e. right after `RenderEffects_orig()` returns / after the postfx pass and before HUD/radar sprites (that site is owned by other lanes; R10 must route the call through the file owner). The draw is gate-checked against `Scene.camera` and the begun-camera global `*(void**)0xC9BCC0` by `guardedIm2DRender`; it fails closed (no draw) if called outside a begun camera.
3. For an explicit camera snapshot (tests/alternative site), call `RaceMarkers_FillViewFromCamera(&view)` then `RaceMarkers_Render(&view)`.
4. Remove the never-called `RaceMarkers_LinkAnchor` (`/INCLUDE:_RaceMarkers_LinkAnchor` in `race_markers.cpp`) once a real caller references `RaceMarkers_Prepare`/`RaceMarkers_RenderScene` (same linker-retention note as R04/R06).

Fix type: race | Duration: 2026-12-25T19:18:30Z-2026-12-25T19:21:10Z | Files: src/race/race_markers.h, src/race/race_markers.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R07-markers.md
