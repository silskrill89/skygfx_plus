# HeightFog mosaic + whole-frame wash fix (depth-independent analytic fog)

Date: 2026-12-25 (UTC) · Fix type: atmosphere · Status: code complete, built + validated

## 1. Symptom (build 2,735,616, Red County, 23:26:55–23:27:03 screenshots)

* 4 px stair-step blocky pale-cyan/white mosaic patches over road/car/hills/horizon,
  re-arranged every frame with camera motion.
* Milky pale-cyan wash over the whole frame (WfStage: grade 0.773/0.355 →
  tonemap 0.648/0.411 in wash frames); the `heightfog` stage sample itself
  changed the mean only little on the sample frame (0.310 → 0.310), so the wash
  is a per-frame/per-scene condition, not a constant additive tint.

### Root cause

`DrawHeightFog` ran with `g_ssaoDepthTex` = quarter-res 480×270 R32F prepass
depth (only PBR building/vehicle meshes draw into it). Every other pixel
(sky, water, terrain, foliage, chars) keeps depthRaw = 1.0 (uncleared far) and
took the shader's **analytic branch** (`tSky = 2·distEnd` for upward rays,
`z = 0` sea-plane hit for downward). The two branches had completely different
magnitudes:

| pixel class | old tau | old fog (maxFog .35) |
|---|---|---|
| prepass-valid near geometry | ~0.006 (tauH only) | ~0.6 % |
| invalid far / horizon sky (analytic `2·distEnd`, tauD `.25`) | ~0.58 | 35 % (clamped) |

Hard 0.6 % ↔ 35 % boundaries along quarter-res geometry silhouettes = the
4 px stair-step mosaic. `maxFog .35` with bright timecycle `skyBot` (cyan)
fogColor = pale wash. `tauD = 0.25·f²` saturated the whole far field.

The partial-coverage quarter-res depth is **not** a valid full-screen fog depth
source (no full-coverage depth exists in the project), so the fix makes the
fog field depth-INDEPENDENT and smooth for every pixel.

## 2. Changes by file

| File | Change |
|---|---|
| `shaders/ps/HeightFog.hlsl` | Rewritten: no depth sampler (`s1`/`depthTex` removed), no `depthValid`/branch select. Fog is an analytic function of the per-pixel unit world view ray (camera right/up/at + NDC), camera position and timecycle range: `t = min(camPos.z/max(-rayDir.z,1e-4), distEnd)` for downward rays (plane z=0 hit), `t = distEnd` for upward rays; height-fog integral `tauH` + `tauD = 0.10·f²`; elevation fade `horizon = exp(-max(rayDir.z,0)·skyFalloff)`; `tau = (tauH+tauD)·horizon`; `fog = min(1-e^-tau, maxFog)`. All divides/exp guarded, NaN lands on no-fog. `fogDist.w` unused (0). |
| `src/render/postfx_atmos.cpp` | `DrawHeightFog`: removed the `if(!g_ssaoDepthTex) return;` depth gate and the s1 depth bind/sampler save/restore and `DepthHook_Suspend/Restore` window (pass no longer touches depth → no INTZ-on-DS feedback hazard). Keeps `postfx_lf()`, `heightFogEnable`, `HeightFog`, `pRasterFrontBuffer`, `IsGameInMenuOrPaused`, `d3d9device`, `Scene.camera`, camera raster guards, interior skip (`CGame__currArea != 0`), `UpdateFrontBuffer`, full SEH restore (PS c0–c8, raw geom, Im2D store/restore, stage unbind). `kFogMax = 0.15` (was 0.35). `fogColor` from timecycle is now calibrated: `mix(skyBot, skyTop, 0.35)` → desaturate 25 % toward luma → ×0.85 (raw `skyBot` was bright cyan). Receipt is on-change + session cap 64 (`[PostFX] DrawHeightFog: ... maxFog=... depth=none n=…`). `[HeightFog] depth src=none (analytic ray/horizon distance fog; prepass depth not sampled; alias=…)` emitted once per transition. Fixed stack overflow: `savedPSConsts[4*8]` was filled with 9 registers (36 floats) → now `float savedPSConsts[4*9]`. |
| `src/render/depthPrepass.cpp` | `[DepthSrc]` spam fix: `QuarterDepth_PublishToSSAO` only emits `event=publish` when the published alias actually changed; `event=ready` emitted once per target/device (`s_publishedNoted`/`s_readyNoted`, reset on create/fail/release). Removes the per-mesh `publish`/`ready` ping-pong (was 28 lines in 2 ms until the 32-line cap). Prepass target/DS creation, `QuarterDepth_ConfigOn()` (`depthPrepassEnable \|\| heightFogEnable`) and the publish contract are unchanged. |
| `src/render/postfx_depth.cpp` | No change. `PostFX_CopyDepthToTexture` prepass fallback and `RefreshSSAODepthAlias` prepass-mode handling untouched → `[Water] depthValid` unaffected. |
| `src/render/postfx_colourfilter_switch.cpp` | No change (`DrawHeightFog` call site unchanged). |
| `src/render/postfx_internal.h` | No change (seams unchanged). |
| `shaders/ps/simpleFogPS.hlsl` | No change (legacy PS2/Xbox building distance fog; not part of the post pass). |

## 3. Calibration math (shipped-ish defaults)

Inputs: `heightFogDensity = 0.0038`, `heightFogHeightFalloff = 0.8` → `H = 100/0.8 = 125 m`,
`heightFogStartHeight = 0`, `heightFogTimecycleScale = 1`, R/G/B = 0 (→ timecycle),
`tc.fogStart ≈ 200`, `tc.farClip ≈ 800`.

* `tcDensity = min(1/200, 0.001) = 0.001` → `effectiveDensity = (0.0038+0.001)·0.05 = 0.00024 /m`
* `distEnd = clamp(800, 400, 2500) = 800 m`; `distStart = clamp(200, 30, 0.6·800) = 200 m`
* `kFogMax = 0.15`; `tauD = 0.10·f²`; `skyFalloff = 8`
* Level ray from `y0 = 20 m`: `expHeight = exp(-20/125) = 0.852`, `q = 0`, `integralFactor = 1`

| ray | t (m) | tauH | tauD | horizon | tau | fog % = 1-e^-tau (cap 15 %) |
|---|---|---|---|---|---|---|
| level, 30 m | 30 | 0.0061 | 0 | 1 | 0.0061 | **0.6 %** (≤1 % target met) |
| level, 200 m (distStart) | 200 | 0.0409 | 0 | 1 | 0.0409 | **4.0 %** |
| level, 400 m | 400 | 0.0818 | 0.0111 | 1 | 0.0929 | 8.9 % |
| level, 800 m (farClip) | 800 | 0.1636 | 0.1000 | 1 | 0.2636 | 23.2 % → capped **15.0 %** |
| horizon sky, elev 0° | 800 | 0.1636 | 0.1000 | 1 | 0.2636 | capped **15.0 %** |
| sky elev 5.7° (z=0.10) | 800 | 0.1208 | 0.1000 | 0.449 | 0.0991 | 9.4 % |
| sky elev 14° (z=0.25) | 800 | 0.0816 | 0.1000 | 0.135 | 0.0246 | 2.4 % |
| sky elev 30° (z=0.50) | 800 | 0.0490 | 0.1000 | 0.018 | 0.0027 | **0.3 %** (upper sky ≈ unfogged) |
| steep down, plane hit 20 m | 20 | 0.0044 | 0 | 1 | 0.0044 | 0.4 % |

Previous broken calibration for comparison: `tauD = 0.25·f²`, `maxFog = 0.35`
gave 33.9 % (capped 35 %) at farClip and 35 % for the analytic sky branch, while
prepass-valid pixels near the camera got ~0.6 % — the 0.6 % ↔ 35 % step.

Worst case at any timecycle: total fog is hard-capped at `maxFog = 0.15`
(0.15·fogColor blend max); config RGB is clamped to [0,1] and finite-guarded.
Expected `WfStage` mean delta from `heightfog` in normal daytime: **~+0.005–0.03**
(fog applies mostly near the horizon at ≤15 %, upper sky <1 %); whole-frame wash
is bounded at ≤15 % toward a muted, darkened fog colour (previously 35 % toward
bright cyan).

## 4. Receipts to grep

* `[HeightFog] depth src=none (analytic ray/horizon distance fog; prepass depth not sampled; alias=…)` — once per session transition. No `src=prepass` anymore.
* `[PostFX] DrawHeightFog: density=0.00024 (key+tc*0.05) H=125m startH=0.0 maxFog=0.15 dist=200..800m fogFracFar=0.150 interior=0 colour=timecycle (r,g,b) shader=… depth=none n=1/64` — on parameter change only, max 64/session.
* `[DepthSrc] event=publish …` / `event=ready …` — at most once per created target (was per-mesh ping-pong: `n=2..32` in 2 ms). `event=create` / `create_fail` / `release` / `bind_fail` / `disabled` remain.
* Prepass keeps running through `QuarterDepth_ConfigOn() = depthPrepassEnable || heightFogEnable`, so the alias stays published for water (`PostFX_CopyDepthToTexture`), SSAO and sun shadow: `[DepthAlias] src=prepass prepass=1 …`, `[Water] depthValid` unchanged.

## 5. Validation

* `python tools/fast_build.py --check-shaders` → exit **0**, **113 passed, 0 failed**.
* `python tools/fast_build.py --fastest` → exit **0**. ASI `E:\games\gtasa_skygfx_plus\skygfx.asi`,
  **2,737,664 bytes**, mtime **2026-12-25 23:35:00 UTC**; no errors/warnings in
  compile output; `HeightFog.cso` 1,868 bytes compiled from the new shader.
  Verified new strings present in the ASI (`depth=none n=`, `prepass depth not sampled`).
