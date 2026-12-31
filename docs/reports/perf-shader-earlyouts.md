# Perf — shader early-outs (plan #10)

## Objective
Reduce avoidable pixel work in the building PBR edge-smooth path and the SSAO temporal pass when features are off (accepted baseline), without changing output.

## Edits

| File | Line(s) | Change |
|---|---:|---|
| `shaders/include/PBR_Common.hlsl` | 66-68 | `PBR_EdgeSmoothNormal`: early-out `if (edgeStrength <= 0.0) return Nv;` before `ddx/ddy` cross + normalize + lerp. Param name confirmed (`edgeStrength`). |
| `shaders/ps/VehiclePBR_Modern.hlsl` | 1114-1135 (`main_building`) | Guard the whole rounded-edge block on `edgeStrength > 0.0` (`edgeParams.x`, PS c112.x). Skips `PBR_EdgeSmoothNormal`, edgeF, `PBR_EdgeParaOffset` (extra `diffuseTex` sample), edgeUV math, and `PBR_ApplyNormalMapEdge` when off. Vehicle `main()` dark-paint lift / vehicle logic untouched. |
| `shaders/ps/SSAO_Temporal.hlsl` | 194-202 | When `ssaoParams.w <= 0.0` (history blend weight), return `float4(occlusion, 1.0, 0.0, 1.0)` immediately after current-frame AO is computed. Skips velocity decode/sample, history sample, prev-depth sample/linearization/rejection, and prev-normal sample/rejection. |
| `src/render/postfx_ssao_overhaul.cpp` | 272-327 | Gate s3-s6 texture binds + sampler states on `config->ssaoTemporalEnable != 0`. When disabled: unbind s3-s6 (`NULL`/`RwD3D9SetTexture(NULL,4)`) to avoid stale texture state leaks; skip s3-s6 sampler-state setup. When enabled: behavior unchanged (binds valid, including history fallback path). End-of-pass still unbinds/resyncs s0-s6 as before. |

## Scope / reality note
- Dispatch named `shaders/ps/buildingPipePS.hlsl:227-320 main_building` for edge-smooth skip. Actual file is `shaders/buildingPipePS.hlsl` (root) and lines 227-320 are `main_terrainSplat` (no edge-smooth code). `grep` confirms `PBR_EdgeSmoothNormal/edgeParams` are not used in `buildingPipePS.hlsl` or `normMapBuildingPS.hlsl`; the only building edge-smooth site is `VehiclePBR_Modern.hlsl:main_building` (handled).
- `Detile.hlsli` (optional task 3) already early-outs before expensive warp: `DetileUV`/`DetilePair`/`DetileTex` return/legacy-sample when `DetileStrength(p) <= 0.001`, and `DetileField` (ddx/ddy + 2 noise evals) is only called after that check. Terrain caller also zeros strength on N.z gate (`detile.x *= saturate((N.z - 0.25) / 0.5)`). No code change needed; bit-identical.

## Why bit-identical when features off

- **Edge smoothing off** (`edgeSmoothEnable=0`, accepted baseline): `buildingPipe.cpp` uploads `edgeP = { edgeSmoothEnable ? edgeSmoothStrength : 0.0f, ... }` to PS c112.x, so `edgeStrength==0`. New `PBR_EdgeSmoothNormal` returns `Nv` directly (same as old result: edgeF=0 => lerp(Nv,Nf,0)=Nv, and `PBR_SafeUnit` of an already-normalized `Nv` is identity). In `main_building`, skipping the block leaves `N` unchanged (old block also produced unchanged normalized `N`); no extra `diffuseTex` sample / no UV shift.
- **SSAO temporal off** (`ssaoTemporalEnable=0`, accepted baseline): C++ already uploaded `c0.w=0` (`temporalBlend` history weight) so old shader blended `lerp(occlusion, history, 0*confidence)=occlusion`. New early-out returns the same current-frame `occlusion`; confidence is returned as 1.0 (history not consumed while w==0). Rendered AO value is identical.
- **Temporal enabled but history invalid**: C++ still sets `c0.w=0`; shader early-out takes the same no-history path (bit-identical occlusion). C++ still binds s3-s6 in this case (`temporalUseHistory` follows config enable, not history validity).

## Expected savings
- Plan estimate (item #10): **~0.3-0.8 ms** on building/heavy scenes.
- Building PBR (`main_building`, PBR pipe): removes per-pixel `ddx/ddy` cross + normalize + edge-factor math and, importantly, one extra `diffuseTex` sample + parallax UV offset when edge smoothing is off.
- SSAO temporal (`ssaoTemporalEnable=0`): removes 1 velocity sample + 1 history sample + up to 1 prev-depth sample + 1 prev-normal sample and associated reprojection/confidence math per AO pixel (quarter-res pass), plus 4 texture binds / 8+ sampler-state sets on CPU side.

## Risks
- **Low (edge):** if any future path passes a non-normalized `Nv` with `edgeStrength<=0`, new early-out skips the old `PBR_SafeUnit` renormalization; current callers normalize (`SafeNormalize`) before the call. Behavior when `edgeStrength>0` unchanged.
- **Low (SSAO):** confidence channel stored in history differs (`1.0`) on no-history early-out; only affects history.g which is unused while `c0.w==0`. First frame after temporal becomes active will start from confidence=1.0 (same as no-history bootstrap) rather than a stale computed value. No state leaks (s3-s6 unbound when disabled; end-of-pass unbinds/resyncs s0-s6).
- **SM3.0:** no new dynamic-branch complexity beyond a uniform/constant compare; no NaN-guard regressions (existing guards preserved).

## Validation
- `python tools/fast_build.py --check-shaders` (required): **113 passed, 0 failed** (2.84s). Includes `VehiclePBR_Modern.hlsl [main_building]`, `buildingPipePS.hlsl [main_terrainSplat]`, `SSAO.hlsl`.
- No full build/deploy/game/INI writes performed.

Fix type: perf/shader-earlyout | Duration: ~session | Files: 4 code + 1 report
