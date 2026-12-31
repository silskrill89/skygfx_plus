# BP Cube Perf/Quality Fix (lane A edit lane)

## Objective / budget
- Objective: make the BP dynamic env cube actually sampled by the vehicle PBR paint and glass paths (c46.z was dead on the PBR opaque path), and cut the cube capture cost (was 6 extra full world renders per capture, effectively per display frame due to a tick-keyed cadence that never fired).
- Budget: scoped edit lane only (see Files changed); no build/commit (orchestrator owns builds). Shader check only (113 passed, 0 failed).

## Evidence (fresh run 02:14 log + envcube-cost-audit)
- `[EnvCube] capture ok size=256 ... faces=6/6` every ~2 s is the dbglog 2 s throttle, not cadence: `RWSRCGLOBAL(renderFrame)` advances thousands/s, so the old `frame == g_envCubeLastFrame` dedupe never gated; one capture = 1 2D env render + 6 cube-face world renders + 12 StretchRect + 24 surface AddRef/Release; FPS degraded progressively (46.46 avg, slide to ~5-8 fps), mem grew ~80 MB/min → per-capture cost explosion.
- `[VehRefl] cube=1` was bind-only: opaque path hardcoded `c46.z = 0` (`vehiclePipe.cpp:3868`), so `VehiclePBR_Modern.hlsl` `layerCfg.z > 0.5` cube branch was DEAD for paint (only glass set c46.z=1). `cube=0` lines were interior/cutscene frames (area set), not a bug.
- F3: `envWeight=0.00` receipts are matte/unpainted-trim meshes (intentional demotion preserved); body paint carries `envEff=1.0` (envWeight=1.00) and now actually samples the cube once c46.z is wired.
- F4: indoor/cutscene (area=14 int=1) → cube stays off (bind gate + new capture gate); 2D/IBL fallback intact.

## Changes
### src/render/envmap.cpp (rewritten cube core)
- Single cube `g_envCube` (live == bind target); snapshot cube and `EnvCubeSnapshotPublish` (live->snap StretchRect x6) REMOVED (drops 6 of 12 copies, halves VRAM).
- Face size capped at 128 (`EnvCubeTargetSize`: min(envMapSize,128), clamp 64..128) instead of 256.
- Real cadence gate: wall-clock `GetTickCount` (window 120 ms) replaces the renderFrame-tick dedupe; round-robin: 1 face per window (6 faces over 6 windows, then full refresh restarts).
- New gates in `EnvCubeCapture`: indoor (`CGame__currArea`) and no-consumer (`envConsumerSeen`) skip.
- `EnvCubeEnsure` failure is latched (`g_envCubeEnsureFailed`).
- Per-capture device RT0/DS/viewport + D3DTS_PROJECTION save/restore added (C-2 + RT leak fix: face renders bind envFB as RT0 via BeginUpdate; restored after).
- Cube faces still render into envFB via the reflection camera, then a single StretchRect envFB->cube face per published face (unchanged copy path, now 1/copy per window instead of 6/6).
- Receipt: `[EnvCube] capture frame=%u faces=%d/6 pending=%d size=%d` (dbglog_throttle-bounded, 2 s).
- Shutdown poison block updated for the single cube.

### src/render/env_probe.cpp (+ src/render/env_shared.h decl)
- Luma probe SYSTEMMEM surface is now cached (one per width/height/format) instead of create/release per probe; released via new `EnvProbeReleaseCachedSys()`, called from `ReleaseEnvMapResources()` (envmap.cpp).

### src/render/env_capture.cpp
- Comment updated (cube capture is round-robin, not "6 faces same cadence").

### src/render/vehiclePipe.cpp (cube-specific sections only)
- Opaque PBR s6 bind block (was 3797-3814): bind + sampler states only when `envCube != NULL` (skip the bind entirely when no cube).
- Glass s6 bind block (was 3048-3059): same skip.
- Opaque c46 layerCfg: `c46.z = (envCube != NULL) ? 1.0f : 0.0f` (was hardcoded 0) → PBR paint now samples the cube (VehiclePBR_Modern `layerCfg.z > 0.5` branch at main()).
- Glass c46.z already set from `envCube != NULL` (unchanged).
- `[VehGlassRefl]` cube= now the true shader-visible flag (`envCube != NULL`).
- Rubber path c46.z stays 0 (no cube consumer).

### shaders/ps/VehiclePBR_Modern.hlsl, shaders/ps/Glass_Vehicle.hlsl
- envCube sampling code verified present and gated on layerCfg.z (VehiclePBR_Modern main(): `texCUBElod(envCubeTex, float4(R_world,0.0))`; Glass_Vehicle `SampleVehicleReflection`: `texCUBE(envCubeTex, R_world)` with NaN/empty guard, falling back to the 2D s1 path). c46 comment updated to document z.

### Not changed (out of scope)
- src/core/diagnostics.cpp (C-3), src/core/radar_hooks.cpp (C-6) — owned by diagnostics/radar lanes per correction.
- Static-camera cache (audit #7) not implemented in this pass (wall-clock 120 ms + round-robin already removes ~6 renders/frame -> ~1 render per 120 ms window).

## Expected receipts (after fix)
- `[EnvCube] created size=128 fmt=... (BP face 128x128, 6 faces, single cube)` (once per create/reset)
- `[EnvCube] capture frame=... faces=1/6 pending=5 size=128` then `faces=2/6 ...` ... over 6 windows, then `faces=6/6 pending=0`, repeat.
- `[VehRefl] ... cube=1 cubeSize=128` on body-paint PBR draws (cube bound + c46.z=1).
- `[VehGlassRefl] ... cube=1` on glass draws.
- Cutscene/interior: `cube=0` with 2D/IBL fallback (unchanged).

## Known limitations
- Cube faces render into envFB (reflection camera target) and are copied into the cube face; envFB level 0 therefore holds the last published cube face until the next 2D env capture refreshes it (mips regenerate then). RT0/DS/viewport leakage after the capture is fixed.
- Direct render-to-cube-face (SetRenderTarget on cube face surfaces) was not done (risk/benefit not met within scope); it remains the follow-up.

## Validation
- `python tools/fast_build.py --check-shaders`: PASS, `113 passed, 0 failed`.
- No fast_build (orchestrator owns builds); no gta_sa running at edit time.

---
Fix type: perf+shading | Duration: 2026-12-26T03:18:06Z | Files: src/render/envmap.cpp, src/render/env_capture.cpp, src/render/env_probe.cpp, src/render/env_shared.h, src/render/vehiclePipe.cpp, shaders/ps/VehiclePBR_Modern.hlsl, docs/reports/bp-cube-perf-fix.md
