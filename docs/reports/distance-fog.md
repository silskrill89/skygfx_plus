# Distance fog — Silent-Hill grade, correlated with timecycle / weather / sky / night

Date: 2026-12-31 (UTC) · Lane: distance fog · Status: code complete, `cl /Zs` + `--check-shaders` green, runtime capture pending

User request (@269@): distance fog is missing; it must match Silent Hill (dense aerial-perspective haze that swallows the distance but keeps the near field readable) and correlate with every other atmospheric system (timecycle fog range/colour, weather, sky horizon, sun/lighting, night/day, interior/cutscene) and blend without hard seams.

## 1. Root cause — why distance fog reads as "missing"

The only distance fog that reaches the PBR draws is the `DrawHeightFog` post pass
(`src/render/postfx_atmos.cpp`, `shaders/ps/HeightFog.hlsl`). It runs, but was
calibrated into invisibility by the 2026-12-25 mosaic fix:

| finding | file:line (before) | evidence |
|---|---|---|
| Opacity hard-capped at **15 %** | `src/render/postfx_atmos.cpp:307` `const float kFogMax = 0.15f;` | live log `skygfx_dbg.log:2505` `density=0.00014 … maxFog=0.15 … fogFracFar=0.150` |
| Distance ramp `tauD = 0.10·f²` + density ×0.05 | `shaders/ps/HeightFog.hlsl:96` (`tauD = 0.10 * f * f`), `postfx_atmos.cpp:303` `kFogDensityScale = 0.05f` | shipped values → 0.6 % @30 m, 4 % @200 m, 15 % (capped) beyond farClip |
| No weather / night / foggyness input at all | `postfx_atmos.cpp:273-345` (only `tc.fogStart`, `tc.farClip`, `skyBot/skyTop`) | a foggy-weather frame and a clear-noon frame produced the identical fog |
| Receipt burned its 64-line budget in 3 s | `postfx_atmos.cpp:96-104` exact-float compare of the live-interpolated fog colour | log `18:45:56.759–18:45:59.667` `n=35…64/64` — after that the pass is silent, looks disabled |
| PBR draws never write `oFog` | `grep -rn oFog shaders/` → **0 hits** | D3D9 programmable VS/PS take the fog factor from `oFog`; the game's RW distance fog cannot reach PBR buildings / vehicles / peds. Nothing but this post pass can fog them |

So: the game's own fog does not apply to PBR geometry, and the replacement pass
was capped to a 15 % tint → the user sees no distance fog. A second, structural
problem: the pass had **no correlation inputs** (weather, night, sandstorm,
foggyness), so even at higher opacity it would have fought sky/weather.

## 2. Inventory — fog behaviour per pipe

| Pipe | What it draws | Distance fog today (before) | After this lane |
|---|---|---|---|
| PBR buildings (`buildingPipe.cpp`, `buildingPipePS.hlsl`) | ps_3_0, no `oFog` | none (D3D fog ignored) | **post pass** (final frame, uniform) |
| PBR vehicles (`VehiclePBR_Modern.hlsl`) | ps_3_0, no `oFog` | none | post pass |
| Peds (`chars_render.cpp`) | PBR, `FOGENABLE` forced FALSE only for its blur pass | none | post pass |
| World terrain / props | game fixed-function or PBR | partial (game fog on FF draws only) | post pass (uniform, replaces the FF divergence visually) |
| Water (`Water_Parallax.hlsl`) | own far fade to `skyBot` (`water_upload.cpp:455-486`) | own fade, no post fog | post pass on top; same `skyBot` anchor → consistent |
| Sky + clouds (`DynamicSky.hlsl` is IBL capture only; game sky in the frame) | sky gradient drawn by the game; cloud draw forces `FOGENABLE=0` | post pass washed the *whole* sky by ≤15 % | post pass: horizon band swallowed toward fog colour, elevation falloff keeps the zenith sky |
| Reflection / env capture (`envmap.cpp`, `env_*`) | `EnvFogSet(false)` during capture | fog off | unchanged (fog off in captures) |
| PS2 / Xbox legacy building (`simpleFogPS.hlsl`) | legacy PS with own `clamp((fogdist.x-len)/fogdist.y)` | legacy fog works | untouched; `postfx_lf()` (legacyFaithful) still returns early → byte-identical |
| Menu / HUD / race HUD | `FOGENABLE` FALSE | none | unchanged |

Uniformity argument: the pass composites onto the **final** frame after colour
filter / tonemap / IV grade / motion blur and before god rays
(`postfx_colourfilter_switch.cpp:543-550`), so buildings, vehicles, peds, world,
water, sky and clouds are fogged by one field by construction — no per-pipe
parameter set exists that could diverge or seam.

## 3. Silent-Hill curve design — constants and formula

Single source of truth: `FogParams` + resolver in `postfx_atmos.cpp:102-467`;
shader `HeightFog.hlsl:58-125`. No new INI keys (existing `heightFog*` keys are
re-used, game INI `heightFogEnable=1`, `heightFogDensity=0.0018`,
`heightFogTimecycleScale=0.5` already ships on).

**Range (timecycle, unchanged calibration):** `distEnd = clamp(tc.farClip, 400, 2500)`,
`distStart = clamp(tc.fogStart, 30, 0.6·distEnd)` (10 % farClip fallback).

**Visibility anchor (new):**
```
opacityBase = clamp(0.62 + 0.20·(heightFogDensity/0.002), 0.45, 0.93)   // 0.80 at shipped 0.0018
visFrac     = clamp(0.75 − 0.20·heightFogTimecycleScale, 0.30, 0.75)    // 0.65 at shipped 0.5
visDist     = distStart + visFrac·(distEnd − distStart)                 // 1233 m for 180..1800
betaBase    = −ln(1 − opacityBase) / visDist                            // 0.001305 /m (Koschmieder)
beta        = clamp(betaBase · wxMult, 0, 0.05)                         // weather multiplies extinction
```

**Shader field** (`HeightFog.hlsl`, ps_3_0, depth-independent, no depth sampler —
preserves the 2026-12-25 anti-mosaic contract):
```
t      = min(ray end (plane z=0 hit or dEnd), dEnd)
tauD   = beta · max(t − distStart, 0)                   // 0 below distStart: clean near field
tauH   = heightDensity · exp(−(y0−h0)/H) · t · ∫factor  // existing Crytek height term, H = 100/falloff
horizon= exp(−max(rayDir.z,0)·skyFalloff)               // skyFalloff 8
tau    = (tauD + tauH) · horizon ;  fog = min(1 − e^−tau, maxFog)
maxFog = 0.94                                           // was 0.15
```
All divides/exp/log guarded with `1e-5`..`FogFinite/FogClamp`, NaN lands on no fog.

**Resulting curve, shipped values, clear weather, camera 20 m up:**

| t (m) | tauD | tauH | fog % |
|---|---|---|---|
| 40 | 0 | 0.005 | **0.5 %** (near field clean) |
| 180 (fogStart) | 0 | 0.021 | 2.1 % |
| 200 | 0.026 | 0.024 | 4.9 % |
| 400 | 0.287 | 0.048 | **28.5 %** |
| 600 | 0.548 | 0.072 | 46.2 % |
| 800 | 0.809 | 0.095 | **59.5 %** |
| 1200 | 1.331 | 0.143 | 77.1 % |
| 1800 (farClip, horizon) | 2.115 | 0.215 | **90.3 %** (cap 94 %) |

Sky elevation (clear, t = dEnd): 0° 90.3 %, 5.7° 65.1 %, 14° 28.6 %, 30° 4.2 %, 60° 0.2 % —
horizon merges into the fog, upper sky keeps its timecycle gradient (no sky wash).
Foggy weather (×1.75): 42 % @400 m, 78 % @800 m, 94 % saturated.

## 4. Correlation matrix

| System | Input (single source of truth) | Fog response | Source |
|---|---|---|---|
| Timecycle range | `CTimeCycle__m_CurrentColours.farClip`, `.fogStart` | `distEnd`, `distStart`; visibility anchor `visDist` | `postfx_atmos.cpp:346-354` |
| Timecycle colour (FogCol) | `skyBot` (the game's horizon/FogCol colour — `water_upload.cpp:476`), 35 % toward `skyTop`, desat 25 %, ×0.85 | fog colour latches to the horizon the sky draws | `postfx_atmos.cpp:406-430` |
| Timecycle influence key | `heightFogTimecycleScale` | compresses visibility (`visFrac` 0.75 → 0.30 for 0 → 5) | `:395-399` |
| Weather type (old→new + interp) | ids 9 FOGGY_SF, 8/16 RAINY, 19 SANDSTORM, 2/3/4 LA smog (`FogWeatherWeights`) | extinction ×`1 + 0.45·fog + 0.22·sand + 0.18·rain + 0.08·smog`; rain: desat 20 % + darken 7 %; sand: warm dust shift toward `(l·1.15+0.06, l·0.98, l·0.72)`; fog: extra desat | `:139-156`, `:374-385`, `:431-447` |
| `CWeather::Foggyness` (0..1) | game global `0xC81300` | ×`1 + 0.30·G`; +10 % desaturation | `:376-379` |
| Sky / lighting → night | sky luminance 0.5·(topL+botL) (ambient is pinned to 0 by the custom timecycle — same signal as `pipeline_ambient.cpp:143`, `water_upload.cpp`) | `night = clamp((0.20−luma)/0.20)`; extinction ×`1 + 0.10·night`; colour stays the dark timecycle `skyBot` | `:357-372` |
| Sun / dusk | through timecycle `skyBot/skyTop` (warmer at dusk → warm fog) | inherited | — |
| Interior | `CGame__currArea != 0` | skip (unchanged) | `postfx_atmos.cpp:279-285` |
| Underwater / tunnel / extra-colour interior | `CWeather__UnderWaterness`, `CWeather__InTunnelness` (`0xC81334`), `CTimeCycle__m_ExtraColourInter` (`0xB79E3C`) — same gate as `weather.cpp:261` | skip + throttled `[Fog] SKIP …` | `:290-303` |
| Cutscene | `PostFxCutsceneActive()` sticky latch (unchanged) | skip — cutscene pin preserved | `:245-252` |
| legacyFaithful | `postfx_lf()` (unchanged) | no pass → byte-identical vanilla frame | `:229` |
| Clouds | cloud draw sets `FOGENABLE=0`; not modified | post pass fogs clouds by their view-ray distance (horizon band only) | — |
| Water | `skyBot` far fade | same colour anchor; post fog adds the same distance law | — |

## 5. Receipts

* `[Fog] src=timecycle|config dist=180..1800m vis=1233m beta=0.00131 op=0.82 (base=0.80 mult=1.02) wx=1->1@0.00 w=(fog=0.00 rain=0.00 sand=0.00 smog=0.00) foggy=0.00 skyLuma=0.31 night=0.00 col=(0.54,0.43,0.29) maxFog=0.94 H=125m hd=0.00014 pipes=all(postfx:building+vehicle+ped+world+water+sky) interior=0 legacy=0`
  — new, on quantized change (colour 0.01, beta/density 1e-5), capped 96/session. Proves the params **and** the receiving pipes.
* `[PostFX] DrawHeightFog: density=… H=… startH=… maxFog=… dist=… fogFracFar=… interior=… colour=… shader=… depth=none n=…/96 beta=… vis=…` — legacy grep contract kept, capped 96 (was 64), jitter fixed.
* `[Fog] SKIP special colour state uw=.. tunnel=.. extraColour=..` — throttled (`hfog_skip_special`).
* Existing unchanged: `[HeightFog] depth src=none …`, `[HeightFog] SKIP interior=..`, `[PostFX] DrawHeightFog skip: cutscene-sticky …`.

## 6. Files changed (this lane)

| File | Change |
|---|---|
| `shaders/ps/HeightFog.hlsl` | distance term replaced `tauD = 0.10·f²` by Koschmieder `tauD = beta·max(t−distStart,0)`; `t` clamped to `dEnd`; c8 = `(distStart, beta, skyFalloff, distEnd)`; maxFog 0.94; all guards kept |
| `src/render/postfx_atmos.cpp` | `FogParams` + `FogClamp/FogFinite`, `FogWeatherWeights/FogAddWeather`, resolver in `DrawHeightFog` (weather/night/foggyness/sandstorm/rain colour grading), special-state skip, 96-cap quantized receipts + `[Fog]` receipt, c0/c1/c8 uploads from `fp` |

## 7. Patch proposals for files owned by other lanes

None required for the fog to work. Optional / informational:

1. **Menu lane (`src/core/menu_settings.cpp:655-665`, `menu_settings.cpp:169`)** — the row label is `"Height fog"` / `heightFogEnable`; semantics are now "distance + height fog (aerial perspective)". Optional label rename to `"Distance fog"` with no key change. Not edited here.
2. **ACES/tonemap lane (`postfx_colourfilter_modern.cpp`)** — fog colour is authored from the raw timecycle `skyBot/skyTop` and applied **after** the tonemap, so the fogged horizon matches the sky only up to the tonemap's own shift of `skyBot`. If a future capture shows the fogged horizon brighter/darker than the sky just above it, the clean fix is to expose the tonemap's horizon response (a 3-float post-tonemap gain/offset) and pre-transform `fp.r/g/b` with it. No change requested now.
3. **INI/docs (`docs/INI Configuration.md:154-161`)** — key semantics changed, no keys added: `heightFogDensity` = visibility opacity scale (0.0018 → 80 % at `visDist`); `heightFogTimecycleScale` = timecycle visibility compression (0.5 → `visFrac` 0.65); `heightFogR/G/B` nonzero = exact override (weather tint skipped). Skipped: `docs/` is shared with a docs lane.

No forbidden file was edited (no `menu_*`, cloud/weather-cloud, `buildingPipe.cpp`/tree/foliage, `main_lights.cpp`/`pipeline_lights.cpp`, `vehicle_glass.cpp`/`vehiclePipe.cpp`, `postfx_colourfilter_modern.cpp`/`Tonemap.*`, `weather_dir.cpp`, `main_config.cpp`, `skygfx.h`).

## 8. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, edited `.cpp` | `cl /nologo /Zs /std:c++17 /EHsc /DNDEBUG … ..\src\render\postfx_atmos.cpp` (VS2022 x86, project include set, `%TEMP%\opencode\zs_fog.bat`) | **FOG_EXIT=0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` + `C4805` in `DrawGodRays`) |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (`All shaders valid`, 2.59 s) |

Not done (out of lane / concurrency): build, deploy, taskkill, any `E:\games` write. Runtime capture of the new `[Fog]` receipt + WfStage/DoD grading frame check is pending the next build session.

**Risks to watch on first capture:** (a) clear-day fog at 400–800 m is now 28–60 % — intended Silent-Hill density, but if the WfStage grade gate (`p99>0.98||mean>0.25`) flips on horizon-heavy frames, the knob is `heightFogDensity` (lower → smaller `opacityBase`); (b) fog colour is pre-tonemap timecycle applied post-tonemap (see §7.2).

**Fix type:** feature (distance fog system) | **Duration:** ~35 min | **Files:** `shaders/ps/HeightFog.hlsl`, `src/render/postfx_atmos.cpp`, `docs/reports/distance-fog.md` | **Validated:** `cl /Zs` exit 0; `--check-shaders` 113/0
