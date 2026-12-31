# EnvCube Capture Cost Audit (lane C, read-only)

Log audited: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (run 02:14:04.906 pid=10216,
1,011,558 B, `[SESSION]` line 3; `envMapSize=256` preset-owned, line ~36).
Code audited: `src/render/envmap.cpp`, `env_capture.cpp`, `env_probe.cpp`,
`env_mips.cpp`, `neo_render.cpp`, `vehiclePipe.cpp`, `vehicle_state.cpp`,
`shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/ps/Glass_Vehicle.hlsl`.
All findings are **code-derived**; no build/run performed.

## TL;DR

- One `[EnvCube] capture` = **7 full world renders**: 1 existing 2D env render
  plus **6 cube faces**, each face re-rendering the whole env scene
  (`CarPipe::RenderReflectionScene` = 3 CRenderer passes) into the **same**
  256x256 `envFB` and then StretchRect-copying it into the cube face.
- The log's "every ~2.0 s / 37 captures" spacing is the **2 s debug-log throttle**
  (`DBGLOG_THROTTLE_MS 2000`, `src/skygfx.h:96,129-139`), **not** the capture
  cadence. All three receipts (`[NeoRender] ... enter`, `[EnvMap] sphere.luma`,
  `[EnvCube] capture`) are independently 2 s-throttled, so their relative order
  and spacing do not represent one capture.
- Real cadence gate is `ENVMAP_UPDATE_INTERVAL = 2` **renderFrame ticks**
  (`envmap.cpp:138,831-833`). `RWSRCGLOBAL(renderFrame)` is the 16-bit RW
  sub-pass counter that advances thousands of ticks/s (log capture `frame=`
  values jump 9k-29k per ~2 s receipt window; prior reports: ~467/s in
  `docs/reports/logdiss-03-run213314.md:25` and ~3.5 kHz in
  `docs/reports/dedupe-perf-receipts.md:10-13`). `>= 2` is therefore true on
  **every invocation**, so the 2D + 6-face cube capture runs per
  `RenderSphereReflections` call (~1x per display frame, possibly 2x with the
  mirror list rebuild), not every 2nd frame.
- Two correctness bugs sit on top of the cost:
  1. Cube faces are rendered **into `envFB`** (the 2D env raster), so after a
     capture `reflectionTex` / envFB level 0 holds the **last cube face (-Z)**
     instead of the 2D sphere capture.
  2. PBR opaque path uploads `c46.z = 0` (`vehiclePipe.cpp:3868`), so the
     `VehiclePBR_Modern.hlsl:623` cube branch is never taken for PBR paint
     despite s6 being bound (`:3803-3814`). Only the glass path sets the flag
     (`:3097`). Today the cube's 6 extra world renders serve glass only.
- Also: `EnvCubeCapture` rejects no indoor/cutscene/no-consumer case; log shows
  `cube=0` in 9 of 20 `[VehRefl]` receipts (bind gated by `isIndoor`,
  `vehiclePipe.cpp:2827,3803`), i.e. capture runs while its consumer is off.

## 1. Capture implementation (anchors)

- Globals / face basis: `envmap.cpp:21-43` (`g_envCubeLive`, `g_envCubeSnap`,
  `g_envCubeSize`, `g_envCubeLastFrame`, `g_envCubeReady`,
  `g_envCubeFrameComplete`; face dirs/ups Z-up).
- Target size: `envmap.cpp:45-54` `EnvCubeTargetSize()` returns
  `config->envMapSize` clamped 64..256. `envMapSize=256` in this run, so
  **256x256 per face**, not BP's 128. Comment at `:52` says "prefer 128" but
  does not implement it.
- Resource creation: `envmap.cpp:85-125` `EnvCubeEnsure()`:
  - `CreateCubeTexture(size, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT)`
    live (`:98-99`), snap (`:112-113`), X8R8G8B8 fallback (`:100-105`).
  - **Format**: 1 mip level, `D3DUSAGE_RENDERTARGET` only — **no MSAA**, no
    AUTOGENMIPMAP. Log: cube `fmt=21` (A8R8G8B8) vs envFB `fmt=22` (X8R8G8B8):
    cube copy is a cross-format X8->A8 StretchRect (`:623`), accepted here but
    not guaranteed on strict drivers; on failure cube stays unready
    (`g_envCubeReady = g_envCubeSnap != NULL`, `:782`) and snapshot is gray-filled.
  - VRAM: 2 cubes x 6 faces x 256² x 4 B = **3,145,728 B (3.0 MiB)** per
    device; at 128² it is 786,432 B (0.75 MiB).
  - On failure no latch: `EnvCubeEnsure` retries `CreateCubeTexture` on **every
    capture** (`:95-119`).
- Per capture, outside the face loop: `envmap.cpp:664-786` `EnvCubeCapture`:
  - Gates (`:667-671`): device, reflectionCam, envFB, envZB, CAR_MODERN,
    legacyFaithful. **No indoor gate, no `envConsumerSeen` gate, no camera-motion
    check.**
  - Tick dedupe (`:675-678`): skips only if `frame == g_envCubeLastFrame` (same
    renderFrame tick; effectively never true at measured tick rates).
  - Saves/sets camera: view window `(1,1)` 90deg FOV, near 0.1, far
    `75*envMapFarClipMult` (`:686-698`). Saves/restores fog 3-layer, alpha write,
    sky draw state (`:700-704`, `:764-778`), `gRenderingSpheremap=true`
    (`:707-708`), `Scene.camera` swap per face.
  - `CarPipe::RenderReflectionScene()` at `:745`; copy at `:746`;
    `RwCameraBeginUpdate/EndUpdate` per face `:721/:747`.
- Per face (`for face=0..5`, `:709-762`):
  1. `EnvCubeBuildFaceMatrix` (`:590-609`) + `RwFrameTransform` (`:717`).
  2. `RwCameraBeginUpdate(reflectionCam)` (`:721`): binds `envFB` as RT0
     (256² CAMERATEXTURE, mipmapped) + `envZB` as DS, viewport 256²,
     recomputes RW projection (RW driver work per face).
  3. `GetTransform(D3DTS_PROJECTION)` + mirror X + half-texel shift + `SetTransform`
     (`:727-738`) — 2 D3D device calls per face.
  4. `RwCameraClear(color | Z)` 256² (`:740-742`).
  5. `EnvSkyPolysChecked()` (`:744`) — sky dome polygons.
  6. **`CarPipe::RenderReflectionScene()`** (`:745`) -> `neo_render.cpp:27-89`:
     `SaveRawGeomStates`, fog save/disable, then `CRenderer__RenderRoads()`
     (`:73`) + `CRenderer__RenderEverythingBarRoads()` (`:74`) +
     `CRenderer__RenderFadingInEntities()` (`:75`, the `:76` wrapper) => full
     opaque world (roads + buildings + vehicles + peds) + fading/alpha entities.
     No per-face re-cull: it iterates the already-built 60 m sphere-culled
     visible list from the 2D capture; entities outside the face are still
     submitted (vertex/draw-call cost), only rasterization is clipped.
  7. `EnvCubeCopyFaceFromEnvFB` (`:611-635`): `GetRenderTarget(0)` (AddRef),
     `GetCubeMapSurface(face, 0)` (AddRef), `StretchRect(src, dst, TEXF_LINEAR)`
     256² -> 256², 2x `Release`.
  8. `RwCameraEndUpdate(reflectionCam)` (`:747`). SEH per face (`:711-760`).
- Snapshot publish: `envmap.cpp:637-662` `EnvCubeSnapshotPublish`: loop 6 faces,
  per face `GetCubeMapSurface(snap)` + `GetCubeMapSurface(live)` + `StretchRect
  (TEXF_NONE)` + 2x `Release`; if any face failed, 6x `ColorFill(0x808080)`.
  That's **12 surface acquisitions, 6 StretchRect, 12 releases** per capture.
- Total COM/surface churn per capture: 6x (`GetRenderTarget` + `GetCubeMapSurface`
  + 2 Release) in the face loop + 12x surface + 12x Release in publish =
  **30 surface AddRef/Release pairs, 12 StretchRect** (6 face copies + 6 snap
  copies), plus per-face Begin/EndUpdate and per-capture state save/restore
  (17 `SkyDrawStateSave` gets + 17 restore sets, `env_capture.cpp:152-252`;
  fog 3-layer saves/sets/restores; alpha-write save/2 writes/restore; 8 camera
  field save/restores; plus `SaveRawGeomStates`/restore and 3-layer fog
  save/disable/restore inside `CarPipe::RenderReflectionScene`, `neo_render.cpp:46-88`).
- Call sites:
  - Live CAR_MODERN path: `envmap.cpp:1477` (inside `if(doRender)` right after
    the 2D sphere span, `:1471`), invoked through
    `RenderSphereReflections` hooked at `0x53E9F9` (`envmap.cpp:1576`).
  - `env_capture.cpp:483-487` in `RenderReflectionMap_leeds` is only called for
    CAR_LCS/CAR_VCS (`main_scene.cpp:1510-1511`), so it is currently **not** a
    second cost for CAR_MODERN, but the call is still in that path.
- Cube consumers:
  - Glass: bind s6 `vehiclePipe.cpp:3044-3059`, `c46.z = envCube != NULL`
    `:3097`; shader `Glass_Vehicle.hlsl:53-54`.
  - PBR paint: bind s6 `vehiclePipe.cpp:3797-3814`, but `c46.z` is **0**
    (`:3868`), shader `VehiclePBR_Modern.hlsl:623` tests `layerCfg.z > 0.5` =>
    cube branch dead for paint. `[VehRefl] ... cube=1` receipts only prove the
    snapshot is bound, not that the shader samples it (`cubeBound = envCube != NULL`,
    `:4125`).
  - Cleanup: `vehicle_state.cpp:452-454` unbinds stage 6.
  - `Rubber`: `c46.z = 0` (`vehiclePipe.cpp:3383-3385`), no cube consumer.

## 2. Cost model per capture (and per frame)

Per capture (2D + cube in the same `doRender`):
- World scene renders: **1 (2D) + 6 (cube) = 7**. Each render is one sky draw +
  3 CRenderer list passes (`RenderRoads`, `RenderEverythingBarRoads`,
  `RenderFadingInEntities`) => **21 CRenderer list walks** per capture.
- Same list (60 m sphere-culled around camera) is walked 7x; the 6 cube faces
  add **6x** the per-render draw submission of the 2D env render.
- Clear/fill: 6 x (256² color + 256² Z clear) = 393,216 px color+Z plus 6 sky
  domes and rasterized scene into 256² (main frame 1920x1080 ≈ 2.07 M px, so
  fill is moderate; CPU draw submission (RW3.6 per-atomic D3D9 calls) and 3
  list walks dominate for this codebase).
- Copies: 12 StretchRect x 256² x 4 B = **3.15 MiB GPU copy** per capture
  (6 envFB->face + 6 live->snap).
- State/COM: 6 BeginUpdate/EndUpdate pairs, 6x Get/SetTransform(projection),
  24 `Get*Surface`/`GetRenderTarget` + 24 Release, full sky/fog/alpha/rawGeom
  save+restore per render (×7).
- Luma probe: `EnvProbeCaptureLuma` (`env_probe.cpp:131-148`) is called per
  capture at `envmap.cpp:1259` (sphere) / `env_capture.cpp:482` (leeds),
  arms on `dbglog_throttle(site)` (**once per 2 s**, `env_probe.cpp:134`).
  Each arm: `CreateOffscreenPlainSurface(256x256, SYSTEMMEM)` (`:86-88`) +
  `GetRenderTargetData` (`:93`, full 262,144 B synchronous GPU->CPU readback)
  + `LockRect` (`:99`) + 64 samples + release (`:144-147`). ≈0.5/s, each arm
  a pipeline flush/hitch; surface is created+freed every arm (no cache).
- Mips: `EnvGenerateMips` (`env_mips.cpp`) regenerates the mip chain via
  StretchRect after every 2D capture (sphere path `envmap.cpp:1315`; leeds path
  `env_capture.cpp:532` runs AFTER cube capture — see bug below).

Per display frame (cadence gate effectively always due, see TL;DR):
- Env capture adds **6 full world renders/frame** (plus 1 2D env render that
  already existed) => ~3x total world draw work vs baseline (main scene 1 +
  2D env 1) if counting main + env, i.e. cube alone ≈ 6 full env-list renders
  per frame. If the intended every-2-frame cadence actually held, cube would
  still add **3 renders/frame**. Log `frame=` values (16-bit, wrap) confirm
  ticks >> 2/display frame in this run (e.g. `frame=6032 -> 33418` between
  two 2 s-throttled receipts).

## 3. Where the 2D capture is clobbered / dual-capture interaction

- `EnvCubeEnsure` requires `envFB` (`envmap.cpp:91`); cube faces render through
  `reflectionCam` whose color raster IS `envFB` (`MakeEnvmapRasters`
  `envmap.cpp:270-275`, `MakeEnvmapCam` `:350`), copy `RT0 -> cube face`
  (`:619-623`), then restore `Scene.camera`.
- Result: after `EnvCubeCapture`, `envFB` level 0 contains the **last face
  rendered (-Z / up = +Y)**, not the 2D perspective capture. So the 2D render
  is thrown away visually for anything sampling `reflectionTex` after capture
  (`s1` fallback for vehicles, building/wet env consumers, `EnvReflUV` path);
  cube capture and 2D capture cannot be seen together at the output.
- Sphere path order: 2D render -> luma probe -> mips (`envmap.cpp:1315`, in
  span finally) -> cube capture (`:1477`) => mip levels hold 2D content while
  level 0 holds -Z cube face.
- Leeds path order: 2D render (`env_capture.cpp:479`) -> luma probe (`:482`) ->
  cube capture (`:486`) -> mips in finally (`:532`) => mips regenerated from the
  clobbered -Z face.
- Device state after cube: `EnvCubeCapture` does not restore RT0/DS/viewport
  after its last `RwCameraEndUpdate` (only Scene.camera/fog/sky/alpha/camera
  fields, `envmap.cpp:764-782`). In the sphere path it runs after the span tail
  restored RT0/DS/viewport (`:1295-1303`), and the next `CRenderer__ConstructRenderList`
  (`:1501`) does no drawing, so the 256² envFB/envZB/viewport stay bound until
  the main camera's next `RwCameraBeginUpdate`. In leeds the finally re-begins
  the main camera (`env_capture.cpp:519-520`) after cube. Worth restoring
  RT0/DS/viewport at the end of `EnvCubeCapture` symmetric to
  `EnvSwapRestoreRT0/DS/Viewport`.

## 4. Recommended optimizations (with estimated savings)

Ordered by impact per risk. All anchors are current lines.

| # | Optimization | Anchors | Est. saving |
|---|---|---|---|
| 1 | **Round-robin faces, 1 face per update (or 2)**: render one cube face per capture into live, copy only that face into snap; keep previously published other faces. Cube scene renders 6 -> 1 (or 2) per update. | face loop `envmap.cpp:709-762`; publish `:637-662` | **-83% cube cost (-71% total capture: 7 -> 2 world renders)**. Full-cube refresh every 6 updates (100 ms at 60 Hz, less if update every 2 frames). |
| 2 | **Fix capture cadence**: `ENVMAP_UPDATE_INTERVAL=2` renderFrame ticks is always due at measured tick rates. Gate cube on a wall-clock/host frame counter (e.g. 100-150 ms, or every 4-6 display frames) independent of the 2D cadence; keep the 2D `doRender` as is. Use `GetTickCount` like `vehiclePipe.cpp:4090-4099` receipts. | `envmap.cpp:138,831-842,675-678` | **-75..-90%** vs per-frame capture; combined with #1 cube ≈ 1 render per 0.6-0.9 s. |
| 3 | **Lower cube face size to 128** (BP default; comment already says so). | `EnvCubeTargetSize` `envmap.cpp:45-54`; `CubeVw`/`inv=1/g_envCubeSize` `:730` scale automatically; cube creators `:98-113` | VRAM 3.0 MiB -> 0.75 MiB; clear/pixel/StretchRect work -75%; CPU draw-call count unchanged (dominant), so realistic **-10..25%** cube total, more if fill-bound. |
| 4 | **Render cube faces directly into cube RT surfaces** (`GetCubeMapSurface` + `SetRenderTarget(0, face)` with existing `envZB` as DS) instead of rendering into `envFB` + StretchRect. Removes 6 face-copy StretchRects, removes the envFB clobber bug (section 3), lets the 2D render be dropped/decoupled when cube is the only consumer. | `EnvCubeCopyFaceFromEnvFB` `envmap.cpp:611-635`; face body `:719-747` | 6 StretchRect + 12 surface pairs per capture removed; if 2D env not needed (cube-only consumer): **7 -> 6 renders (-14%)** on top of #1/#2, and fixes level-0/mip corruption. |
| 5 | **Drop the snapshot cube, or render into snap**: capture is synchronous and completes before the main draw (bind gated `!gRenderingSpheremap`); snapshot exists only for BP's concurrent-write case. Either bind the live cube (unbind s6 before capture) or make the snapshot cube the render target. Removes publish 6 StretchRects + 12 surface pairs + 6 releases per capture and halves cube VRAM. | `EnvCubeSnapshotPublish` `envmap.cpp:637-662`; bind `vehiclePipe.cpp:3048,3803`; getter `:73-77` | **-50% cube VRAM** (3.0->1.5 MiB at 256, 0.75->0.39 at 128); removes 6 of 12 copies (~1.57 MiB/capture at 256). |
| 6 | **Skip cube when no consumer**: gate `EnvCubeCapture` on `!isIndoor` (`CGame__currArea`, `vehiclePipe.cpp:2827`) and on `envConsumerSeen` (same flag as PERF6 cadence, `envmap.cpp:161-164,827-828`) or "modern vehicle in/near view". Log shows `cube=0` in 9/20 `[VehRefl]` receipts (interior/cutscene). | `EnvCubeCapture` gates `envmap.cpp:667-671` | **100%** of cube cost during interiors/car-free scenes; 0 risk to fallback. |
| 7 | **Static-camera cache**: extend `EnvCadenceDecide`'s frozen-world skip (currently only `CTimer__ms_fTimeStep <= 0 && !cutscene`, `envmap.cpp:813-824`) to a threshold for the cube only (camera moved <0.5 m and rotated <2deg since last cube publish). Hold the published cube. | `envmap.cpp:798-852`; `EnvCubeCapture` `:664-679` | **100%** of cube cost while parked/idle/menu; typical open-world driving saves a fraction (near-stationary frames). |
| 8 | **Remove cube from the 2D fallback path / when fallback used**: if `EnvCubeEnsure` fails, latch the failure (retry every ~5 s) instead of calling `CreateCubeTexture` twice per capture; when cube unavailable keep 2D path unchanged (already the case) and do not rerun ensure each capture. | `EnvCubeEnsure` `envmap.cpp:85-125`; `EnvCubeCapture` `:671` | Eliminates repeated failed device creations on OOM/format failures (per-frame failure storm risk); no steady-state saving when cube succeeds. |
| 9 | **Drop luma readback for cube / gate to debug**: `EnvProbeCaptureLuma` is a 256² SYSTEMMEM alloc + full 256 KiB `GetRenderTargetData` + lock ~0.5/s. Remove or `dbglog_first`-only for cube runs; if kept, cache the sysmem surface instead of create/release per arm. | `env_probe.cpp:43-148`; calls `envmap.cpp:1259`, `env_capture.cpp:482` | Removes periodic GPU sync readback + alloc hitch (~0.1-1 ms stall per arm; <1% average frame time but eliminates a stall spike). |
| 10 | **Single env capture instead of dual**: once cube is the live reflection consumer (PBR c46.z wired), skip or deprioritize the 2D `CarPipe::RenderReflectionScene` render for CAR_MODERN cube-only frames (keep it at a lower cadence for fallback/building consumers). | `envmap.cpp:1253-1259`; `env_capture.cpp:479-482` | **-14%** capture cost (1 of 7 renders) if 2D capture can be thinned; larger if it removes the luma/mip pass too. |
| 11 | **Fix PBR c46.z wiring (functional, lane-owned)**: `c46` z is forced 0 at `vehiclePipe.cpp:3868`, so `VehiclePBR_Modern.hlsl:623` never takes the cube branch. Until fixed, decide whether cube is needed for PBR paint at all; if only glass uses it, gate cube cadence on glass presence, or disable cube entirely to recover 100% of its cost. | `vehiclePipe.cpp:3803-3814,3864-3870,3096-3098`; `VehiclePBR_Modern.hlsl:623-625` | If cube stays PBR-only: fixing it restores intended visuals (no perf change). If cube is dropped to 2D-only: **-100%** of cube cost (6 of 7 env renders). |

### Combined estimate (typical driving, 60 Hz)

Current (per capture, effectively per frame): 7 world renders + 12 copies + 2x
screen-state save/restore sets.
With #1 (1 face/update) + #2 (cube ~every 6 frames) + #3 (128) + #4/#5
(direct-to-cube, no snap): cube world renders drop from **6/frame to ~0.17/frame
(-97%)**; cube copies drop from 12 to **0** (direct RT); VRAM drops from 3.0 MiB
to ~0.39 MiB (single 128 cube). Residual env cost: 2D capture (1 render) as
today, and the cube becomes a ~1-face-per-6-frames update into the cube itself.

## 5. Notes for the envmap/env_capture/vehiclePipe editors (not edited here)

1. **Bug: `envFB` overwritten by cube faces** (`envmap.cpp:667,720-721,745-746`) —
   after capture `reflectionTex`/envFB level 0 is the -Z face; leeds path
   regenerates mips from that face (`env_capture.cpp:486,532`); sphere path
   has stale mips vs level 0 (`envmap.cpp:1315` before `:1477`). Render faces
   into cube surfaces or restore the 2D capture.
2. **Bug: RT0/DS/viewport not restored after `EnvCubeCapture`** in sphere path
   (no re-begin between `:1477` and main scene) — add `EnvSwapRestoreRT0/DS/Viewport`
   equivalent at end of `EnvCubeCapture`.
3. **Format mismatch**: cube A8R8G8B8 (fmt=21) vs envFB X8R8G8B8 (fmt=22);
   StretchRect X8->A8 works in this run but is driver-dependent; rendering
   directly into cube RTs removes the dependency.
4. **PBR cube branch dead**: `c46.z = 0` at `vehiclePipe.cpp:3868`; only glass
   sets it (`:3097`). `[VehRefl] cube=1` is bind-only proof.
5. **Cadence**: `ENVMAP_UPDATE_INTERVAL=2` in renderFrame ticks is effectively
   "every call" (16-bit RW renderFrame advances thousands/s; see
   `docs/reports/dedupe-perf-receipts.md:10-13`, `logdiss-03-run213314.md:25`);
   the 2 s log spacing is `DBGLOG_THROTTLE_MS` (`skygfx.h:96`).
6. **No indoor/cutscene/no-consumer gate on cube capture**; log receipts show
   `cube=0` (bind gated) while capture still runs (`[VehRefl]` 02:14:35.026-41.874,
   9 lines cube=0; `[EnvCube] capture ok` continues).
7. `EnvCubeTargetSize` (`envmap.cpp:45-54`) clamps only to 64..256 and defaults
   to 256 despite the "prefer 128" comment; BP face was 128x128.

---
Fix type: audit | Duration: 2026-12-26T02:20:26Z | Files: docs/reports/envcube-cost-audit.md
