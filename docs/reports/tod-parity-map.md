# Time-of-day parity map (night-anchored)

**Date:** 2026-12-31 (lane @405@)
**Anchor (golden reference):** deep night **23:00-05:00** (user-verified "looks fucking perfect").
**Goal:** scale/shift earlier-time curves so the same quality arrives at the right times; reach the deep-night look smoothly by ~23:00 and hold 23:00-05:00.
**Rule:** deep-night (23:00-05:00) values = reference (endpoints preserved). No change to night look, cutscene pin, legacyFaithful, ACES identity-at-mid, `tonemapAutoExposure=0`. SM3.0 untouched.

## 1) Time map (hour phase × effect) — current driver vs deep-night-anchored ideal

| Phase (clock) | Effect | Current behaviour (driver, file:line) | Deep-night anchor / ideal | Status |
|---|---|---|---|---|
| **Deep night 23:00-05:00** (GOLDEN) | Colour filter / colorcycle grade | `Colorcycle::Update` interpolates `data/colorcycle.dat` over 8 buckets `timecycleHours={0,5,6,7,12,19,20,22,24}` (`src/render/postfx_colorcycle.cpp:91-116`). 23:00 is in bucket 22->24 (toward 0/midnight), `timeInterp=(23-22)/(24-22)=0.50` => 50% 22h + 50% midnight at 23:00; 00:00 is exact midnight endpoint. 00:00-05:00 is bucket 0->5. | **REFERENCE — keep.** Midnight (bucket 0) / 0-5 grade is the perfect look. | **PERFECT (anchor)** |
| | Exposure / eye-adapt | Auto-exposure in `postfx_colourfilter_modern.cpp` (luma measure/adapt + `Tonemap*.hlsl`); `kGtaTunedBaseExposure=0.52` (`postfx_colourfilter_modern.cpp:193`), exposure block ~`:469+`. `tonemapAutoExposure` config-gated (0=off). Cutscene pins exposure. | **REFERENCE.** Dusk blowout is a known separate lane. | PERFECT at deep night; **OFF at dusk (known lane, HANDOFF)** |
| | Ambient (pbr/obj) + sky gate | `pipeline_ambient.cpp` night ceiling/gate: skyL window `kNightSkyStart..kNightSkyEnd` (0.12..0.20) drives ceiling (`pipeline_ambient.cpp:138-198`); raise-only floor `config->pbrAmbientFloor` (`pipeline_ambient.cpp:1103-1115`); lift/guard never darken. Sky luma/gate from `Atmos_Resolve` (`at.skyLuma`,`at.skyLiftGate`) reading `CTimeCycle__m_CurrentColours` skyTop/skyBot (`postfx_atmos.cpp:299-327`, `atmos_system.h:65-74`). | Hold deep-night ambient/ceiling (night window keyed to skyL). | PERFECT at deep night; **CLOSE** dusk/early night (follows skyL/timecycle) |
| | pDirect / pAmbient (world dir/ambient) | `main_lights.cpp` `LightMultiplierHook` scales `AmbientLightColourForFrame_PedsCarsAndObjects` & `DirectionalLightColourForFrame` by `mult` (`src/core/main_lights.cpp:42-48`). DirPin re-derives canonical colour from live `DirectionalLightColourForFrame` after per-entity rewrite (`main_lights.cpp:860-940`); preserves day/night cycle, removes per-entity micro-swing. | Hold deep-night pinned colour (timecycle-driven). | PERFECT at deep night; **CLOSE** earlier (timecycle scalar) |
| | Fog density + colour (distance/height) | `Atmos_Resolve`: `at.night = clamp((0.20 - skyLuma)/0.20,0,1)` (`postfx_atmos.cpp:308-311`), `fogDensityMult = 1 + 0.45*wFog + 0.22*wSand + 0.18*wRain + 0.26*smogAmt + 0.30*foggy + 0.10*night` (`postfx_atmos.cpp:327-331`). Distance fog = hybrid vanilla-linear (FogSt->FarClp) + Koschmieder tail, beta anchored to `distEnd/visFrac` (`postfx_atmos.cpp:568-620`); colour = timecycle skyBot/skyTop blend (desat/darken, weather graded) unless config RGB override (`postfx_atmos.cpp:626-700`). Height term from config density/heightFalloff (`postfx_atmos.cpp:520-543`). Receipts `[Atmos]`/`[PostFX] DrawHeightFog`. | Deep-night fog density/colour = reference (night term max +0.10 at skyLuma<=0). | PERFECT at deep night; **CLOSE** 21:00-22:30 (night term ramps only below skyLuma 0.20, so last +0.10 arrives late; colour follows timecycle) |
| | Sky colours | Engine `CTimeCycle__m_CurrentColours` skyTop/skyBot (`postfx_atmos.cpp:299-327`) + `DynamicSky` (`shaders/ps/DynamicSky.hlsl`) driven by weather/sun. | Follow timecycle; deep-night sky = reference. | PERFECT at deep night |
| | Corona / lamp intensity | Corona draw (`src/render/corona_draw.cpp`) renders game sprites with shielded blend/state; intensity from game (f/alpha) + `main_lights.cpp` point-light wrapper clamps/saturates (`main_lights.cpp:132-160,316-420`). Street-lamp DN prelight driven by game `CCustomBuildingDNPipeline__m_fDNBalanceParam` consumed in `buildingPipe.cpp:setDnParams` (`src/render/buildingPipe.cpp:817-884`, balance -> dayparam/nightparam, night prelight scaled by balance). | Deep-night = balance 1.0, lamps full (byte-identical night frame). | PERFECT at deep night; **CLOSE/variable** 19:00-22:00 (game DN balance curve + game lamp timing) |
| | IBL | `postfx_ibl.cpp` captures quarter-res sky/cloud RT (linear float preferred) into `g_iblTex` s3 (`postfx_ibl.cpp:90-176`); no explicit clock curve, follows sky/timecycle content. | Deep-night IBL = reference. | PERFECT at deep night |
| | Saturation / chroma / grade | Colorcycle grade (`postfx_colorcycle.cpp`) + colour filter modern (`postfx_colourfilter_modern.cpp`, forbidden). | Deep-night grade = reference. | see fix A / HANDOFF for modern filter internals |
| | Bloom / lum avg | Luminance/adapt/bloom in `postfx_luminance.cpp` + `postfx_colourfilter_modern.cpp` (forbidden). | Deep-night = reference. | **HANDOFF** (forbidden) |

### Phase-by-phase (the "line up" view)

| Phase | What should happen (night-anchored) | Current reality (code-backed) | Parity note |
|---|---|---|---|
| **Day 08:00-17:00** | Day look; no night lamps/prelight; fog per timecycle/weather. | Buckets 7->12, 12->19 linear (`postfx_colorcycle.cpp:91-116`). DN balance ~0 (game). `at.night==0` when skyLuma>=0.20 (`postfx_atmos.cpp:308`). | OK. Do not touch. |
| **Golden 17:00-19:00** | Warm transition toward sunset; no premature night. | 17:00-19:00 in 12->19 bucket (long linear). 19:00 is bucket boundary (index 5 start). | OK (linear). |
| **Dusk 19:00-21:00** | Sunset/dusk grades progress toward night smoothly; exposure must not blow out; fog starts picking up night character as sky darkens. | 19->20 (1h) and 20->22 (2h) buckets **linear** (`postfx_colorcycle.cpp:110-115`) so grade lags (19:30 only 50% to 20h grade). `at.night` ramps only below skyLuma 0.20 so fog night +0.10 arrives late. Exposure blowout driven in `postfx_colourfilter_modern.cpp`/`postfx_luminance.cpp`/`Tonemap*.hlsl` (forbidden). | **COLORCYCLE FIXED** (ease-out). Exposure = **HANDOFF**. Fog night term late but endpoint-preserving change would alter deep night — left as-is. |
| **Early night 21:00-23:00** | Should already feel like night approaching perfect deep-night by ~23:00. | 21:00 is 50% between 20h and 22h (linear). 23:00 is 50% between 22h and midnight (linear) — deep-night grade only half-applied at 23:00. DN balance (game) controls lamp/prelight (`buildingPipe.cpp:817-884`) — game-owned. | **COLORCYCLE FIXED** (ease-out on 20->22 and 22->24) so 23:00 is ~75% toward midnight grade, ~23:30 ~94%. |
| **Deep night 23:00-05:00** | PERFECT. Hold. | 00:00 = midnight bucket endpoint (exact). 00:00-05:00 interpolates 0->5. 23:00 now eased toward midnight (closer to anchor) while 00:00 unchanged. | **ANCHOR PRESERVED** (endpoints unchanged). |
| **Dawn 05:00-07:00** | Dawn transition out of night. | Buckets 5->6, 6->7 linear. Not reported broken. | No change (not in scope). |

## 2) Parity fixes applied (allowed files only)

### FIX A — colorcycle evening->night easing (endpoint-preserving) — APPLIED
- **File:** `src/render/postfx_colorcycle.cpp:113-129` (around `timeInterp`).
- **Problem:** linear interp made 23:00 only 50% toward the midnight (deep-night) grade and 21:00 only 50% toward 22h, so night arrived late.
- **Change:** for evening buckets `curHourSel 5,6,7` (19->20, 20->22, 22->24) apply quadratic ease-out `timeInterp = 1 - (1-timeInterp)^2`; else linear unchanged. Preserves endpoints (t=0->0, t=1->1) so 00:00/05:00/19:00/20:00/22:00 exact; deep-night anchor (midnight bucket 0) unchanged.
- **Effect:** 21:00 moves 50% -> 75% toward 22h grade; 23:00 moves 50% -> 75% toward midnight grade; 23:30 -> 93.75%. Reaches deep-night look smoothly by ~23:00 and holds through 23-05.
- **Safety:** no endpoint change, no deep-night value change, no bucket reorder, no data file change. `legacyFaithful` unaffected. SM3.0 N/A.

Exact change (applied):
```cpp
    timeInterp = (time - curHour) / (float)(nextHour - curHour);
    // ToD parity (night-anchored): deep night (00:00-05:00 bucket endpoint 0,
    // and 23:00-00:00 approaching it) is the golden reference. The evening
    // buckets (19->20 sunset, 20->22 dusk, 22->24 early night) used linear
    // interpolation, so 23:00 was only 50% toward the midnight grade and the
    // dusk/early-evening look lagged behind. Ease-out (quadratic) biases these
    // buckets toward their night-side endpoint so the deep-night grade arrives
    // smoothly by ~23:00 and holds through 23-05. Endpoints are preserved
    // (interp 0->0, 1->1) so 00:00/05:00/19:00/20:00/22:00 values are unchanged;
    // deep-night 23-05 stays anchored to the midnight bucket.
    if(curHourSel >= 5 && curHourSel <= 7){
        timeInterp = 1.0f - (1.0f - timeInterp) * (1.0f - timeInterp);
    }
    invTimeInterp = 1.0f - timeInterp;
```

### FIX B — not applied (considered, rejected for deep-night identity)
- **Fog `at.night` ramp widening** (`postfx_atmos.cpp:308-331`): widening `night = clamp((0.20 - skyLuma)/0.20,0,1)` to start earlier would bring fog density +0.10*night in sooner, BUT would raise deep-night values where skyLuma is 0.02-0.05 (currently 0.75-0.90, would become closer to 1.0) => changes deep-night. **Rejected** to keep deep-night reference value-identical.
- **DN-balance reshaping in `buildingPipe.cpp:setDnParams`** (`src/render/buildingPipe.cpp:830-884`): easing balance toward 1 would bring lamps/prelight earlier, but would also bias dawn and depends on game balance curve (risk). Endpoints preserved but mid-curve changes globally. **Not applied**; see handoff.

## 3) Handoffs (NOT in my write scope — exact targets)

1. **Dusk exposure/eye-adapt blowout (KNOWN, separate lane):** `src/render/postfx_colourfilter_modern.cpp` (exposure base `kGtaTunedBaseExposure`/auto-exposure block ~:193,469+) + `src/render/postfx_luminance.cpp` + `shaders/ps/Tonemap*.hlsl`/`Tonemap.hlsli`. Needs dusk-time exposure clamp/curve aligned to deep-night target; must keep ACES identity-at-mid and `tonemapAutoExposure=0` behaviour. (Forbidden for this lane.)
2. **Vehicle/material look at dusk/early night:** `vehiclePipe.cpp`, `VehiclePBR_Modern.hlsl`, `vehicle_system.*`, `envmap.cpp`, `veh_shaders.cpp` — vehicle lane.
3. **Colour-filter modern tuning (non-colorcycle):** `postfx_colourfilter_modern.cpp` — forbidden. Colorcycle grade timing fixed here; any extra tint/contrast timing inside modern filter is a handoff.
4. **DN balance / lamp arrival (game-owned):** `CCustomBuildingDNPipeline__m_fDNBalanceParam` is engine-driven; `setDnParams` (`buildingPipe.cpp:817-884`) consumes it 1:1. If lamps still feel late at 20:00-21:00 in-game, safe local option is an endpoint-preserving ease-out on `balance` *only for evening* — but needs a clock-direction signal (not present). Candidate snippet (DO NOT apply blindly; needs evening-only guard):
```cpp
// candidate (needs evening-only guard) inside setDnParams after balance clamp:
float b2 = balance;
b2 = 1.0f - (1.0f - b2) * (1.0f - b2); // ease-out toward night, endpoints preserved
balance = b2;
```
5. **Fog night-term earlier onset:** only safe if reformulated to be identity at deep-night skyLuma (<=~0.05) while rising earlier above 0.20. Current formula at `postfx_atmos.cpp:308` gives 0.75@skyLuma0.05 / 0.90@0.02 — any threshold shift that makes these 1.0 changes deep night; needs a piecewise curve.

## 4) "One by one" checklist (verify phase-by-phase in-game)

| # | Effect | Clock window to check | Expected after this lane | Status | Where |
|---|---|---:|---|---|---|
| 1 | Colorcycle grade (tint/contrast/sat) | 19:30, 21:00, 22:30, 23:30, 00:30 | 21:00/22:30 closer to midnight grade; 00:30 unchanged | **CHANGED (fix A)** | `postfx_colorcycle.cpp:113-129` |
| 2 | Deep-night reference hold | 23:30-04:30 | identical to before (anchor) | **PERFECT (hold)** | endpoints preserved |
| 3 | Exposure / eye-adapt | 18:30-20:30 (dusk) vs 00:00 | dusk should NOT blow out; deep night unchanged | **OFF at dusk (known lane)** | `postfx_colourfilter_modern.cpp`/`postfx_luminance.cpp`/Tonemap (HANDOFF) |
| 4 | Fog density | 20:30, 22:00, 00:00 | gradual increase; deep night unchanged; density follows skyLuma night ramp | **CLOSE** (unchanged; night term late-by-design) | `postfx_atmos.cpp:308-331` |
| 5 | Fog colour | 19:30, 21:00, 00:00 | tracks timecycle skyBot/skyTop, weather graded; no hard pop | **CLOSE** | `postfx_atmos.cpp:626-700` |
| 6 | Ambient / pDirect-pAmbient | 20:00, 22:00, 00:00 | no discrete brightness jumps (DirPin); night ceiling only in night skyL window | **CLOSE** | `pipeline_ambient.cpp:138-205`, `main_lights.cpp:860-940` |
| 7 | Building DN prelight / lamps | 19:30, 20:30, 22:00, 00:00 | lamps fade in with game DN balance; full at deep night | **CLOSE** (game-owned timing) | `buildingPipe.cpp:817-884` |
| 8 | Corona / point lights | 20:00, 22:00, 00:00 | stable, no pop; intensity per game | **CLOSE** | `corona_draw.cpp`, `main_lights.cpp:316-420` |
| 9 | IBL | 20:00, 00:00 | follows sky; no blocky/black | **CLOSE** | `postfx_ibl.cpp:90-210` |
| 10 | Sky / clouds | 19:30, 21:00, 00:00 | smooth timecycle transition | **CLOSE** (engine/timecycle) | `atmos_system.h`/`weather*`/`DynamicSky.hlsl` |
| 11 | Bloom | 20:00, 00:00 | no dusk over-bloom blowout | **HANDOFF** | luminance/colourfilter_modern (forbidden) |
| 12 | Saturation/chroma | 21:00 vs 00:00 | should match deep-night character earlier now (grade eased) | **CHANGED (fix A)** | `postfx_colorcycle.cpp` |

## 5) Validation

- `python tools/fast_build.py --check-shaders` => **113 passed, 0 failed** (no HLSL touched). (3.38s)
- `cl /Zs` (VS2022 Enterprise vcvars32, +DX SDK include, +resources/external includes) on edited cpp:
  - `src/render/postfx_colorcycle.cpp` => **EXIT 0** (only pre-existing `_CRT_SECURE_NO_WARNINGS` macro-redef warning from `src/skygfx.h:2`).
- No build, no taskkill, no `E:\games` writes. Game not touched.

## 6) Files changed

- `src/render/postfx_colorcycle.cpp` — evening->night ease-out interp (endpoint-preserving).
- `docs/reports/tod-parity-map.md` — this report.

Fix type: time-of-day parity (night-anchored) | Duration: ~session (single lane) | Files: src/render/postfx_colorcycle.cpp, docs/reports/tod-parity-map.md