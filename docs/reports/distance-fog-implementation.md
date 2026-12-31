# Distance + height fog — real depth path, calibration, integration

Date: 2026-12-25 (UTC) · Lane: atmosphere · Status: code complete + built, ONE out-of-scope gate pending (see §6)

## 1. What changed

| File | Change |
|---|---|
| `src/render/postfx_atmos.cpp` | Density calibration (`kFogDensityScale = 0.05`), `kFogMax = 0.35` (was 0.8), `distStart` from timecycle `fogStart` (fallback 10% of `farClip`), receipt extended with `maxFog`/`dist`. Depth-only gate (`if(!g_ssaoDepthTex) return;`) kept — no no-depth draw. |
| `shaders/ps/HeightFog.hlsl` | `tauD = 0.25*f*f` (was `3.0*f*f`), elevation fade `horizon = exp(-max(rayDir.z,0)*kSkyFalloff)` applied to **all** pixels (was only applied when `hasDepth==0`, which would have fogged the whole zenith sky once real depth was bound). Removed the dead `skyMix` term. |
| `src/render/depthPrepass.cpp` | New `QuarterDepth_ConfigOn()` = `depthPrepassEnable \|\| heightFogEnable`; `QuarterDepth_Begin` and the `[DepthSrc] enabled=` receipt use it. |
| `src/render/postfx_depth.cpp` | `RefreshSSAODepthAlias` / `DepthAliasReceipt` treat `heightFogEnable` as a prepass-mode key (early-return + `prepass`/`prepass-pending` naming) so the alias is not cleared by the inert INTZ accessors. |
| `src/render/postfx_colourfilter_switch.cpp` | No change needed — `DrawHeightFog()` already runs after IVGrade/MotionBlur, before GodRays and the final `UpdateFrontBuffer()`. |
| `shaders/ps/simpleFogPS.hlsl` | Not touched. |

Untouched (correctly): `postfx_lf()` legacyFaithful gate, `IsGameInMenuOrPaused()`, `pRasterFrontBuffer` / `Scene.camera` / `d3d9device` guards, SEH restore, PS c0–c8 save/restore, `ImmediateModeRenderStatesStore/ReStore`, `HeightFogUnbindStages`, `DepthHook_Suspend/Restore` balance, `UFB_MarkCameraDirty()`.

## 2. Exact depth path

```
PBR building mesh (buildingPipe) -> QuarterDepth_Begin()
  -> quarter-res R32F RT (DepthPrepass.cso)
  -> SSAO_PublishDepthAlias(s_depthTex, s_depthSurf)
  -> g_ssaoDepthTex / g_ssaoDepthSurf
  -> DrawHeightFog: s1 = g_ssaoDepthTex, c8.w = 1 (hasDepth)
  -> HeightFog.hlsl: lin = projInfo.z / (depthRaw - projInfo.w)
```

* Encoding: `DepthPrepass.hlsl` writes `z = A + B/d`, `A = f/(f-n)`, `B = -n*f/(f-n)` — the **same** `projInfo.w/.z` convention `DrawHeightFog` uploads, so the existing linearize is exact. The prepass RT stores raw window z `[0,1]`, far = 1.0.
* Sampling: `s1` is sampled at raw screen UV 0..1; a quarter-res texture covers the full screen, so no scale term is needed. `s0` (padded 2048² front buffer) still uses `fbParams.xy`.
* If `g_ssaoDepthTex == NULL` the pass returns immediately (receipt `[HeightFog] depth src=none` only on transition). There is **no** analytic no-depth full-frame draw.
* Per-pixel: `depthValid = hasDepth * |denom|>=1e-7 * lin>1e-6 * depthRaw<=0.999`. Pixels the prepass never drew (sky, water, terrain, vehicles) are far → analytic branch (plane intersect for downward rays / sky ray), both bounded by maxFog 0.35 and the elevation fade.

## 3. Math / calibration (shipped-ish numbers)

Inputs: `heightFogDensity = 0.0038`, `heightFogHeightFalloff = 0.8`, `heightFogStartHeight = 0`, `heightFogTimecycleScale = 1`, R/G/B = 0 (→ timecycle `skyBot`), `tc.fogStart ≈ 200`, `tc.farClip ≈ 800`.

* `H = 100 / 0.8 = 125 m` (metres, not 0.8 m).
* `tcDensity = min(1/200, 0.001) = 0.001` → `effectiveDensity = (0.0038 + 0.001) * 0.05 = 0.00024 /m`.
* `distEnd = clamp(farClip, 400, 2500) = 800 m`; `distStart = clamp(fogStart, 30, 0.6*distEnd) = 200 m` (fallback 80 m if fogStart < 30).
* Height term: `tauH = density * exp(-(camZ-h0)/H) * len * integralFactor`; camera 20 m up → `exp(-20/125) = 0.85`, level ray `integralFactor = 1`.

| distance | tauD = 0.25·f² | tauH | tau | fog factor = 1-e^-tau |
|---|---|---|---|---|
| 30 m | 0 (f=0) | 0.0061 | 0.0061 | **0.6 %** |
| 200 m | 0 | 0.041 | 0.041 | 4.0 % |
| 400 m | 0.009 | 0.082 | 0.091 | 8.7 % |
| 800 m (farClip) | 0.25 | 0.163 | 0.413 | **33.9 %** (cap 35 %) |
| horizon sky, `rayDir.z=0` | 0.25 (len=2·distEnd) | ~0.2 | ~0.45 | 36 % → capped 35 % |
| zenith sky, `rayDir.z=0.5` | ×exp(-4)=0.018 | — | ~0.008 | <1 % |

Previous wash equivalent (density unscaled 0.0038, tauD = 3·f², maxFog 0.8): tau ≈ 3.3 across most of the frame → fog ≈ 0.96 → WfStage mean 0.194 → 0.480. New max fog factor is 0.35 and only at the extreme end of the range, so the expected WfStage mean delta is ~+0.01–0.04.

## 4. Expected receipts

* On fog draw (throttled, on-change): `[PostFX] DrawHeightFog: density=0.00024 (key+tc*0.05) H=125m startH=0.0 maxFog=0.35 dist=200..800m colour=skyBot (r,g,b) shader=...`
* Transition once: `[HeightFog] depth src=prepass tex=... surf=...` (only after the prepass has published; `src=none` when unavailable — the pass then bails).
* Prepass: `[DepthSrc] event=create/publish enabled=1 ... published=1 alias=...`, `[DepthAlias] src=prepass prepass=1 ...`.

## 5. INI keys

None new. `heightFogEnable=1` is sufficient on the fog side; `heightFogDensity` / falloff can stay at their shipped values. `depthPrepassEnable` no longer needs to be set by the user (the gate now honours `heightFogEnable`), **but see §6**.

## 6. BLOCKER (out of my write scope)

`QuarterDepth_Begin()` is only reachable from two call sites that still test the raw config key:

* `src/render/buildingPipe.cpp:4490` — `if(config->depthPrepassEnable && pbrVsOk && ...)`
* `src/render/vehiclePipe.cpp:2366` — `if(!config || !config->depthPrepassEnable || ...)`

With the shipped `depthPrepassEnable=0`, the prepass never runs, the alias stays NULL and `DrawHeightFog` (correctly, by design) bails. Required companion edit (one line, orchestrator's call):

```cpp
// buildingPipe.cpp:4490
if((config->depthPrepassEnable || config->heightFogEnable) && pbrVsOk && stage0Ok && !fallbackSelected && ...
```
`vehiclePipe.cpp:2366` is optional (adds vehicles to the depth source; same OR). Depth coverage remains partial (only PBR building meshes) until those two sites are widened — sky/water/terrain fall through to the bounded analytic branch.

## 7. Risks

* Prepass cost: enabling `heightFogEnable=1` now also runs the quarter-res building depth prepass — one extra draw per PBR building mesh. Cheap (quarter-res, no PS work beyond a MAD).
* Alias lifetime: unchanged (borrowed, cleared before release, `RefreshSSAODepthAlias` each frame).
* If a lane writes a stale prepass RT into `s1` after `HeightFog` draw, `HeightFogUnbindStages` + `DepthHook_Restore` order is unchanged from the shipped, tested path.
* Colour: post-tonemap pass; fog colour is timecycle `skyBot` (already 8-bit display-referred), so no over-brightening; config RGB passes through raw.
* Caution for future edits: never re-introduce a draw when `g_ssaoDepthTex == NULL` (that was the beige wash) and keep `tauD` ≤ 0.25 / `maxFog` ≤ 0.35.

## 8. Build

* `python tools/fast_build.py --check-shaders` → 113 passed, 0 failed (exit 0).
* `python tools/fast_build.py --fastest` → exit 0. First attempts hit transient `LNK1104 main_config.obj` from a concurrent MSBuild lane; retried after the other lane exited. Final ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi`, 2,733,056 bytes, mtime 2026-12-25 22:27:04 UTC. FXC warning X4122 on HeightFog.hlsl line 134 (the floor `abs(q) < 1e-4` small-step constant), benign.
