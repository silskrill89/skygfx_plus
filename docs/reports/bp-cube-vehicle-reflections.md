# BP Cube Vehicle Reflections (lane report)

## Objective / budget
- Objective: transplant Burnout Paradise (2008, RW4/D3D9) dynamic cube-map vehicle reflections into skygfx_plus CAR_MODERN vehicle path (PBR + glass), with BP-faithful capture/projection/snapshot behavior and safe fallback.
- Budget: implementation lane, no build/commit (orchestrator owns builds). Shader check only.

## BP source evidence (local b5-decomp `E:/dev(dave)/projects/burnout_PR_recomp/BP-Decomp_Workflow/b5-decomp`, dev HEAD ee2902640)
- `src/GameSource/World/EnvironmentMap/BrnEnvironmentMap.cpp/.h`
  - 6 axis-aligned cube faces (`E_FACE_NUM=6`), look dirs `+X,-X,+Y,-Y,+Z,-Z`, up dirs `{+Y,+Y,-Z,+Z,+Y,+Y}` (BP Y-up).
  - Face camera constants recovered/inferred: near `0.1f`, far `75.0f`, horizontal FOV `pi/2` (90 deg), aspect `1.0` (square 128x128 face).
  - `Update()`: positions camera at `mCameraPosition` (camera position), looks at `pos + dir`, then applies PC projection leaf.
- `src/pc/gcm/renderengine/reflections/EnvironmentMap.h` (`SetEnvironmentMapProjectionPC`)
  - After `UpdatePerspectiveProjectionMatrix()`: mirror clip X (`mProjection.xAxis.x = -maProjectionScalars[1]`).
  - Half-texel clip shift using `1/faceSize`: `zAxis.x -= zAxis.w*inv; zAxis.y += zAxis.w*inv; wAxis.x -= wAxis.w*inv; wAxis.y += wAxis.w*inv`.
  - Purpose (source comment): match D3D9 cube lookup orientation and texel centres; without it faces are mirrored and seams appear.
- `src/pc/gcm/renderengine/reflections/CubeHistory.h`
  - Snapshot cube (`CreateCubeTexture(size, 1, D3DUSAGE_RENDERTARGET, fmt, D3DPOOL_DEFAULT)`).
  - `Prepare()`: for each face copies live->snapshot via `StretchRect` when complete; if incomplete `ColorFill` face `0xFF808080`.
  - `Begin()/Resolve()`: reflective materials sample completed previous snapshot, never a face being written (source bound at stage 13 in BP; skygfx binds snapshot on s6).
- `src/pc/gcm/renderengine/reflections/SceneSettings.h` / `ReflectionLod.h` / `SceneRender/SceneCapture/SceneParticles.cpp` (context only, not fully transplanted): reflection-only visibility/LOD, traffic cap 64, backdrops, wheel/particle/decal/glass capture, two-frame published data. Skipped as unsafe/large for this lane; existing skygfx SEH/state/cadence guards kept.

## Design
- Added a BP-style dynamic cube for vehicle reflections, active only when `config->vehiclePipe == CAR_MODERN` and not `legacyFaithful`. Other pipes/presets unchanged.
- Cube resources (D3DPOOL_DEFAULT): `g_envCubeLive` + `g_envCubeSnap` (`IDirect3DCubeTexture9`, 1 level, RT, A8R8G8B8 with X8 fallback). Size = `EnvCubeTargetSize()` (clamped 64..256 from `envMapSize`, live 256 default). Released/recreated on reset.
- Capture: 6 faces per 2D-env render cadence (reuses existing `EnvCadenceDecide`/gates; no extra cadence). For each face:
  - Orient `reflectionCam` with axis-aligned SA Z-up basis (BP Y-up basis mapped to SA Z-up: +X/-X/+Y/-Y/+Z/-Z, ups {0,0,1},{0,0,1},{0,0,1},{0,0,1},{0,-1,0},{0,1,0}).
  - Projection params: FOV 90 deg (`viewWindow 1,1`), aspect 1, near `0.1`, far `75 * envMapFarClipMult` (BP far clip, scaled by existing config).
  - Clear with existing `EnvCaptureClearColor(skyTop seed, no white blend)`; alpha-write masked off; sky polys rendered; `CarPipe::RenderReflectionScene()` renders world incl. vehicles under existing SEH/fog/state guards; `gRenderingSpheremap=true` prevents feedback binds.
  - Copy envFB RT0 -> cube live face via `StretchRect` (same size). SEH-fenced COM release on every path.
  - BP PC projection leaf applied best-effort after `BeginUpdate`: D3D9 projection matrix mirror-X + half-texel shift (`inv=1/faceSize`). Documented limitation: RW shader path uses RW-uploaded matrices; fixed-function projection is patched. If mirroring remains, shader-side direction fix is a one-line follow-up.
- Snapshot (BP CubeHistory): after 6 faces, copy live->snap per face (`StretchRect`) when complete; if incomplete `ColorFill` 0xFF808080. Main-scene vehicle draws bind snapshot only (never live face being written).
- Shader sampling:
  - `VehiclePBR_Modern.hlsl` `main()` (PBR modern vehicles): when `layerCfg.z > 0.5` sample `texCUBElod(envCubeTex, float4(R_world, 0.0))` (levels=1 => LOD 0). Fallback keeps existing `EnvReflUV`/`tex2Dlod` 2D path + mask. NaN/zero guards preserved.
  - `Glass_Vehicle.hlsl`: when `layerCfg.z > 0.5` sample `texCUBE(envCubeTex, R_world)` with NaN/empty guard; fallback to existing perspective env/IBL/sky path.
  - No changes to `main_building`, `main_ps2EnvSpecFx`, `main_rubber`, etc. (only declarations safe/global; cube flag defaults 0).
- Binding: snapshot bound to s6 (raw D3D9 `SetTexture`) with CLAMP U/V/W + LINEAR min/mag + POINT mip (1 level). s1 2D reflectionTex still bound as fallback. s6 unbound on cleanup/reset and when unavailable.

## Files changed (scope only)
- `src/render/envmap.cpp` - cube globals, ensure/release/getters, face capture+snapshot publish, capture hook after 2D render, reset/shutdown poison cleanup.
- `src/render/env_capture.cpp` - extern + cube capture call after leeds 2D capture.
- `src/render/vehiclePipe.cpp` - bind cube s6 + sampler states (PBR + glass), c46.z cube flag upload, `[VehRefl]`/`[VehGlassRefl]` cube fields.
- `src/render/vehicle_state.cpp` - cleanup unbind/reset sampler 6.
- `shaders/ps/VehiclePBR_Modern.hlsl` - `samplerCUBE s6`, `main()` cube sampling fallback.
- `shaders/ps/Glass_Vehicle.hlsl` - `samplerCUBE s6`, `layerCfg c46`, cube sampling fallback.

Not touched (owned/other): `src/skygfx.h`, `main_config.cpp`, `menu_*`, `debugmenu_ui.cpp`, `radar_hooks.cpp`, `chars_*`, `main_ped.cpp`, `main_scene.cpp`, `interior_shadows.cpp`. No new .cpp TUs.

## Register / sampler map
- PS sampler s6: `envCubeTex` (cube snapshot, BP dynamic env). s1 remains 2D `envMapTex` fallback.
- PS c46 `layerCfg`: `.x=vehPBRLayers` (existing), `.y=iblTex bound` (existing), `.z=env cube bound` (new, default 0), `.w=0`.
- No c22/c23 changes; no new constant-bank collisions. c46.z was documented dead component.

## Expected next-run receipts
- `[EnvCube] created live+snap size=256 fmt=... (BP face 128x128, 6 faces)` (once per create/reset)
- `[EnvCube] capture ok size=256 frame=... faces=6/6 fallback=2D` (throttled 2s)
- `[VehRefl] ... cube=1 cubeSize=256 ...` (bounded/change-only, main-pass only)
- `[VehGlassRefl] ... cube=1 ...` (bounded/change-only, main-pass only)
- Fallback cases: `[EnvCube] create ... failed ...` / `[EnvCube] capture partial ... faces=incomplete` then cube=0 / 2D fallback remains active.

## Fallback / safety
- Cube disabled when: not CAR_MODERN, legacyFaithful, capture active (`gRenderingSpheremap`), indoor (bind gate), cube unavailable/not created, device null. Then existing 2D reflectionTex path is used unchanged.
- All other vehicle pipes (PS2/Xbox/IV/Neo/Mobile) and non-vehicle passes untouched.
- Device reset: cube released in `ReleaseEnvMapResources()` (D3DPOOL_DEFAULT). Shutdown poison-guards null pointers only (no RW/D3D destroy).
- SEH fences around D3D9 StretchRect/GetRenderTarget/GetCubeMapSurface/capture face body; COM surfaces released on all paths.
- No per-frame allocations in steady state (cube textures created once per size/device; faces copied by StretchRect). No new INI keys.
- State restore: fog/alpha-write/sky-state/zwrite/camera/Scene.camera restored after cube capture; sampler 6 reset in vehicle cleanup.

## Validation
- `tasklist | grep -i gta_sa`: no gta_sa running.
- `python tools/fast_build.py --check-shaders`: PASS, exit 0, `113 passed, 0 failed` (3.16s). VehiclePBR_Modern all 7 entries passed, Glass_Vehicle passed.
- Full `--fastest` build/deploy: **deferred** (orchestrator owns builds per lane instructions). No ASI/INI deleted.

## Known limitation
- BP half-texel+mirror-X projection fix is applied to D3D9 device projection matrix after BeginUpdate (best-effort). RW shader world rendering uses RW-uploaded matrices, so mirroring/seam correction may be incomplete; if observed, apply a one-line direction/sign fix in shader or RW camera projection path. Fallback remains safe (no crash/
leak), and 2D path remains available.

---
Fix type: reflections | Duration: 2026-12-26 (session) | Files: src/render/envmap.cpp, src/render/env_capture.cpp, src/render/vehiclePipe.cpp, src/render/vehicle_state.cpp, shaders/ps/VehiclePBR_Modern.hlsl, shaders/ps/Glass_Vehicle.hlsl
