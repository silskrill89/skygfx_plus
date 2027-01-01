# Vegetation Cleanup Plan — yellow zero-tolerance P1 (F-Y1 / F-Y2 / Y-D)

> Execution report for the GO-approved yellow P1 (`docs/reports/final-fixes-approval.md`
> §3b + §5c). No file of this name existed at spawn, so this report is created here.
> Principle: **NO caps to hit — clipping impossible by construction via the
> harmonic headroom law.**

## 1. What landed (file:line)

| Fix | File:line | Change |
|---|---|---|
| **F-Y1** prelight ceiling 0.90 | `shaders/vs/buildingPBRVS.hlsl:142` (comment `:131`) | `pre = min(saturate(prelight.xyz * surfDiff), 0.90)` — guarantees `head = 1 - pre >= 0.10` on every channel, so the harmonic compression always has room and the degenerate `pre == 1.0 → addUsed == 0 → flat white plate` case is impossible. `min(s, 0.90)` returns `s` unchanged for `s <= 0.90` → fit-regime (sub-ceiling prelight, all nSrc=1 assets) bit-identical. |
| **F-Y1 mirror** (env capture) | `shaders/vs/sphereBuildingVS.hlsl:83` (comment `:76`) | `pre = min(saturate(prelight.xyz), 0.90)` — same ceiling for the sphere/RT pipe (no `surfDiff` scale there), env-capture parity. |
| **Y-D** shared helper | `shaders/include/SpecCommon.hlsl:124` (doc `:100-123`, header note `:19-22`) | `float3 HeadroomAdd(float3 base, float3 add)` — ONE register-free pure function holding the law `head = 1 - saturate(base); addUsed = min(add, head*head/max(add, 1e-7)); return base + addUsed`. Included by **both** `BuildingPBRPS.hlsl:30` and `VehiclePBR_Modern.hlsl:41` (confirmed), so the vehicle twin (`VehiclePBR_Modern.hlsl:818-821` composite) and future glass/effect additions inherit the law by calling it — the "never again" mechanism. `Glass_Vehicle.hlsl` body untouched (it includes only `PBR_Common.hlsl`). Pure function → FXC drops it when unused → vehicle entries byte-identical. |
| **F-Y2** PS composite headroom | `shaders/ps/BuildingPBRPS.hlsl:267,273,333,362` | `base = baseColor * ibl`; `add = specTotal + clusterDiffuse` (+ env add folded at `:333`); ONE `color = HeadroomAdd(base, add)` at `:362` — exactly the spec formula `add = spec + cluster + envAdd; head = 1 - base; color = base + min(add, head*head/max(add,1e-7))`. Non-clipped surfaces: `min` selects `add` itself → the exact plain sum. Clipped: gradient kept, `color <= 1` by construction (no cap). |
| F-Y2 ibl bound | folded into the law | `HeadroomAdd` saturates `base` (SkyHemisphereTint can reach ≈1.15 on a white texel), so `head >= 0` always; only already-clipped (`base > 1`) inputs change, every `base <= 1` untouched. No new registers/samplers, SM3.0 ops only. |
| F-Y2 sky-capture arm | `shaders/ps/BuildingPBRPS.hlsl:303-351, 364-372` | The `bldEnv.z` arm is a replacement lerp (not an addition), so it records `skyBlendCol/skyBlendW` and applies to the **already-bounded** composite at `:371` after `HeadroomAdd`; `skyBlendW == 0` → exact identity, non-sky draws untouched. The `bldEnv.y` additive arm now feeds `add` (`:333`) — it was the one additive term that could still clip. |
| **Receipt plumbing** | `src/render/bld_receipts.cpp:964-981` (model in `bldVSColorFloor`, function `:911`), doc `:895-911`, pre-filter note `:994`, call-site note `:1301-1305` (`:1273` region) | `bldVSColorFloor` now mirrors **both** the 0.90 ceiling and the harmonic `min(add, head*head/max(add, 1e-7))` (lights dropped as before) → `[BldBlack] vsLum` no longer over-reports the old flat `1.0000` max for full-prelight meshes the shader now renders at ≤ ~0.95. Black verdict (`maxLum < 1e-3`) is unchanged: the mirror is exact for every near-black input (the whole sub-1e-3 regime lies in the law's fit branch). |

## 2. Deliberately NOT done (per §5c invariants / lane scope)

- **`[VegClip]` diagnostic: SKIPPED (allowed by the task).** The firing condition
  `add > head` pre-clamp lives entirely in the PS (spec + cluster + env evaluated
  per-pixel from runtime lights); surfacing it needs a shader-side write-back into
  a constant the CPU reads each frame — not "trivially available", and forbidden
  register plumbing. Per the task's escape clause: visual + `vsLum` suffice.
  Re-add only if an A/B later demands proof.
- Day-cap stays OFF: `buildingPipe.cpp:944-945` `kBldDayCap*` = 0/0 untouched.
- Untouched: TreeAlpha / HeightFog / postfx files, `Glass_Vehicle.hlsl` /
  `VehiclePBR_Modern.hlsl` bodies, INI, `Resource.rc`, all resource/CSO names,
  night/legacyFaithful paths (no new binds — F-Y1/F-Y2 are arithmetic-only, so
  the night/fit regimes keep their values; `min(s, 0.90)` and `min` picking `add`
  are exact identities there).
- `bldVSFloorNeeded` pre-filter formula unchanged — rejustified in place
  (`bld_receipts.cpp:991-998`): for every realistic ambient the filter's
  conclusion ("cannot be black") still holds under the law.

## 3. Validation

| Gate | Command | Result |
|---|---|---|
| Shader recompile | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — `buildingPBRVS.hlsl` PASS, `sphereBuildingVS.hlsl` PASS, `BuildingPBRPS.hlsl [main_building]` PASS, all `VehiclePBR_Modern.hlsl` entries PASS (main, main_normMapVehicle, main_specCarFx, main_mobileVehicle, main_ps2EnvSpecFx, main_rubber) |
| C++ syntax | `cl /Zs /W3 … src/render/bld_receipts.cpp` (VS2022 x86 vcvars32, vcxproj include set, `%TEMP%\opencode\clz_bldrec_veg.bat`) | **exit 0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` cmdline-macro warning) |
| Game / build / INI | — | not touched (game CLOSED, implementation lane) |

## 4. Receipts to expect on next relaunch

- `[BldBlack] … vsLum=a..b` — **b < 1.0000** on full-prelight LOD/bush/pole
  meshes (was a flat `1.0000` max); `why=`/verdict taxonomy unchanged
  (black-detection path is exact).
- Visual: no `R≈G, B<0.4·G` yellow cluster on bark/bush/LOD vegetation at ANY
  hour (noon/dusk/night/dawn clock-sweep); no flat white-prelight plates on
  prelight-less LOD/bush/grass; no spec/cluster/env yellow flicker.
- Night: byte-identical regime preserved — ceiling and law are exact identities
  for `pre <= 0.90` / non-clipped inputs; no new registers, binds, or resources.
- No `[VegClip]` line exists by design (see §2).

## 5. Notes for reviewers

- Addend grouping: `HeadroomAdd` forms `base + (spec+cluster+env)` in one call per
  the §5c formula; the old code chained `((base+spec)+cluster)+env`. In the
  non-clipped regime both are the same mathematical plain sum (the `min` returns
  `add` unmodified); only fp rounding order can differ (≤1 ULP), no behavioural
  difference in the bounded output. The single call keeps ONE head (`1 - base`),
  matching `buildingPBRVS.hlsl:140-146` exactly.
- Vehicle twin untouched today: `VehiclePBR_Modern.hlsl:818-821` still adds
  unbounded, but now includes `SpecCommon.hlsl` — switching its composite to
  `HeadroomAdd` is a one-line future edit that cannot regress (unused-helper
  contract already protects the other 6 entries' CSOs).

---
*Fix type: yellow zero-tolerance P1 | Duration: session (~45 min) | Files: shaders/vs/buildingPBRVS.hlsl, shaders/vs/sphereBuildingVS.hlsl, shaders/include/SpecCommon.hlsl, shaders/ps/BuildingPBRPS.hlsl, src/render/bld_receipts.cpp, docs/reports/vegetation-cleanup-plan.md*
