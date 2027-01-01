# Smog restore — vanilla GTA SA LA smog (weather 2/3 + altitude blend) wired into the fog/atmos pass

Date: 2026-12-31 (UTC) · Lane: smog restore · Status: code complete, `cl /Zs` 3/3 exit 0, `--check-shaders` 113/0, runtime capture pending

User request (@276@, verbatim): *"we need to make sure the smog system is properly restore analy this codebase one more time to see if ther eis anythign we can itngrete to restore features"* — top priority: **smog properly restored**.

## 0. TL;DR

* Vanilla GTA SA smog is **not** a separate pass — it is a **weather + altitude blend** in the engine's timecycle resolver: weathers **2 `EXTRASUNNY_SMOG_LA`** and **3 `SUNNY_SMOG_LA`** use their smog timecycle row only **at/below 20 m camera height** and fade to the clean twin row (**2→0, 3→1**) at **220 m** (`gta-reversed-master …/TimeCycle.cpp:307-343`). The pre-release dev source's `CPointLights::RenderSmogEffect()` / `CWeather::AddSmog()` sprite smog is **commented out** in both trees — it does not exist in shipped SA.
* Our build already gets the smogged colour set from the **game exe** (`CTimeCycle__m_CurrentColours`; live `[WxHour]` rows prove it: `wx 2/2` → tcSkyBot (127,147,182)). What was **missing / mis-keyed** was every mod-side consumer of smog:
  1. fog resolver treated `2/3/4` as smog (4 = `CLOUDY_LA`, not smog) and added a flat **+8 %** density with **no altitude fade** (`postfx_atmos.cpp`),
  2. fog colour mixed 35 % of the clean-blue skyTop into the smogged grey skyBot,
  3. `postfx_colorcycle.cpp` literally said `// Skipping smog weather handling` (graded smog rows at altitude),
  4. `postfx_ibl.cpp` computed `smogBoost` from **weather 4** (wrong) with no altitude gate,
  5. `DynamicSky.hlsl` painted a synthetic **yellow-brown** cloud coverage/tint on that wrong boost.
* Restored all five to the vanilla formula. Edited: `src/render/postfx_atmos.cpp`, `src/render/postfx_colorcycle.cpp`, `src/render/postfx_ibl.cpp`, `shaders/ps/DynamicSky.hlsl`. One exact patch proposal for the clouds-owned `src/core/weather.cpp` (§7).

## 1. Vanilla smog data flow (file:line, both trees cross-checked)

### 1.1 What the trees contain

| Tree | engine render/weather code? | smog hits |
|---|---|---|
| `E:\dev(dave)\releases\GTASource\UndefinifiedGrove-pc_1.00` | **no** — `main/` is missions/scripts only (`main\misc`, `main\story_missions`, …), no `TimeCycle.cpp`/`Weather.cpp` | **0** (grep `smog` case-insensitive over `main\`) |
| `E:\dev(dave)\releases\GTASource\gtasa_src-main` (pre-release dev source) | partial (some renderer TUs, no `Weather.cpp`) | 5 hits, **all disabled**: `PointLights.cpp:623-624` `RenderSmogEffect()` body fully commented out; `PointLights.cpp:345` `#define EFFECTSTEPSMOG (6)` (inside the dead block); `Game.cpp:1814` `// CWeather::AddSmog();`; `Main.cpp:3705-3715` the `RenderSmogEffect` timer block is `/* … */` and `Main.cpp:3722-3724` reuses `VIFMARK_SMOGEFFECT_START/END` around `CPostEffects::Render()` — i.e. the sprite smog pass was **replaced by the PostEffects/timecycle path before ship** |

Both trees agree: **no active sprite smog in shipped SA**. The shipped-game RE tree `E:\dev(dave)\releases\GTASource\gta-reversed-master\source\game_sa\` (matched to the 1.0 US exe by address) holds the real implementation:

### 1.2 Where smog is computed (vanilla)

| Step | Source (gta-reversed-master) | Detail |
|---|---|---|
| Smog weather ids | `Enums/eWeatherType.h:8-9` | `WEATHER_EXTRASUNNY_SMOG_LA = 2`, `WEATHER_SUNNY_SMOG_LA = 3`; `:11` `WEATHER_CLOUDY_LA = 4` (**not** smog) |
| Altitude factor | `TimeCycle.cpp:256-308` (`CTimeCycle::CalcColoursForPoint`, 0x5603D0) | `f = clamp((camPos.z - 20.0f) / 200.0f, 0.0f, 1.0f)` — 0 at/below 20 m, 1 at/above 220 m. Smog is an **LA-basin ground layer** |
| Smog row blend | `TimeCycle.cpp:317-329` (old weather), `:331-343` (new weather) | `Old == 2` → `currentOld/nextOld.Interpolate(smogRow, EXTRASUNNY_LA row, 1-f, f)`; `Old == 3` → toward `SUNNY_LA`. Same for `New`. **Only 2 and 3** are special-cased |
| What the blend covers | `Collision/ColourSet.cpp:90-157` (`CColourSet::Interpolate`) | sky top/bottom, sun core/corona, `m_fFarClip`, `m_fFogStart`, ambient + ambient-obj, clouds, water, postFx1/2, cloud alpha, illumination, lod mult — the **entire** colour set |
| Then merged with hour/weather | `TimeCycle.cpp:345-350` | hour interp (old/new rows) then `1-t / t` weather interpolation |
| Altitude extras | `TimeCycle.cpp:493-502` | `camPos.z > 200` → `farClip` clamped toward 1000 m (200→500 m ramp). `:366-368` `FogReduction` raises `farClip` when the camera looks down / cutscene / no-rain zones |
| Result | `CTimeCycle::m_CurrentColours` | consumed by sky, fog colour, postfx colour filter constants (`postFx1/2`), ambient/dir lighting |

### 1.3 Smog look authored in data (`E:\games\gtasa_skygfx_plus\data\timecyc.dat`)

Smog row = **lightened, desaturated grey horizon** (not brown/yellow):

| weather | Midday skyTop | Midday skyBot | fogStart | clouds (`cloudAlpha`) |
|---|---|---|---|---|
| 0 EXTRASUNNY_LA | 68,117,210 | 36,117,199 | 10 | 0 |
| **2 EXTRASUNNY_SMOG_LA** | **90,147,255** | **129,148,182** | 10 | **0** |
| 1 SUNNY_LA | 30,117,210 | 53,162,227 | 100 | 0 |
| **3 SUNNY_SMOG_LA** | **79,140,243** | **143,175,175** | 80 | **0** |
| 4 CLOUDY_LA | 125,145,151 | 125,145,151 | -22 | 0 |

Smog raises skyBot luma ~+90 and drops its saturation (grey-blue haze), while the zenith stays blue — hence the SA LS look: blue sky over a pale grey horizon with distance haze, cloudless. Night smog rows are dark-neutral (`19,14,19 / 6,6,17`).

### 1.4 Other (non-shown) smog references

* `PointLights.cpp:790` `if (CWeather::Foggyness == 0.0f) return;` — `RenderFogEffect` is the **point-light fog sprite** pass (`PLTYPE_ONLYFOGEFFECT`), gated by `Foggyness`, unrelated to LA smog (fog sprite leave; not to be confused).
* `Weather.def` weather lists: LA region lists contain **2/3 smog** for Los Santos only (`WeatherTypesListLA`), confirming the weather-type trigger is regional + procedural, not a separate smog controller.

## 2. Our gap analysis (before this lane)

| # | File:line (before) | What was there | Verdict |
|---|---|---|---|
| 1 | `postfx_atmos.cpp:134` `FogAddWeather` | `else if(id == 2 || id == 3 || id == 4) wSmog += w;` | **mis-keyed**: 4 is `CLOUDY_LA`; smog is 2/3 only |
| 2 | `postfx_atmos.cpp:379-380` | `fp.wxMult = … + 0.08f * wSmog + …` | flat +8 % even at 500 m; **no vanilla altitude fade** |
| 3 | `postfx_atmos.cpp:424-430` | `fog = skyBot + 0.35·(skyTop − skyBot)` then desat 25 % / ×0.85 | in smog weather the clean-blue skyTop (e.g. 90,147,255) is mixed into the smogged grey skyBot → bluer, diluted smog |
| 4 | `postfx_colorcycle.cpp:104-109` | `// Skipping smog weather handling` (verbatim upstream SkyGFX) | vanilla smog altitude blend **never ported** into the colourcycle grade: at altitude the grade stays on smog rows while timecycle colours are clean. Inherited from upstream SkyGFX (`memory-bank/.cache/external-repos/aap-skygfx/src/postfx.cpp:1482`), not a local regression |
| 5 | `postfx_ibl.cpp:368-381` | `if(… == 4) smogBoost = …` | **wrong weather** (4 = CLOUDY_LA), **no altitude gate**; real smog weather 2/3 got no smog sky in the IBL capture (ambient + reflections) |
| 6 | `DynamicSky.hlsl:251-299` | `cov + smogBoost*0.4`, yellow-brown `(0.85,0.75,0.55)` cloud tint, `(0.7,0.65,0.5)` sky tint | synthetic yellow-brown haze keyed on the wrong id; vanilla smog rows are cloudless and grey |
| 7 | `src/core/weather.cpp:388-391, 512-514` (`altTimecycEnable=1` path) | alt row used raw for every field | vanilla 2→0 / 3→1 altitude blend missing in the *alternate* timecyc override. Default `altTimecycEnable=0` → engine `m_CurrentColours` already blended → **only affects opt-in alt timecyc**; patch proposal §7 (clouds-owned) |

Not broken (verified): the base smogged colour set (`m_CurrentColours`) — the shipped exe's `CalcColoursForPoint` runs untouched under `altTimecycEnable=0` (live `[WxHour]` 12:14 `wx 2/2` tcSkyBot (127,147,182) → 13:15 `wx 0/0` (36,117,198), `docs/reports/decisive-batch-look.md:273-274`). Also `[SysDump]`/`[WxHour]` receipts already print `wx` so smog weather is observable.

## 3. Restore design

Single source of truth is still the fog resolver in `postfx_atmos.cpp`; smog is expressed **exactly like vanilla** (weather 2/3 weight × `smogAlt`) and rides the existing timecycle/weather/night correlation.

```
wSmog  = blend(old → new, 1-interp → interp) over ids 2, 3 ONLY      (FogAddWeather)
altF   = clamp((camZ - 20) / 200, 0, 1)      // vanilla TimeCycle.cpp:308
smogAlt = 1 - altF                            // 1 ≤20 m, 0 ≥220 m
smogAmt = clamp(wSmog * smogAlt, 0, 1)
wxMult += 0.26 * smogAmt                      // was 0.08 * wSmog (incl. id 4)
topMix  = 0.35 * (1 - 0.80 * smogAmt)         // 0.35 clear → 0.07 full smog
desat  += 0.15 * smogAmt                      // flat grey veil (cap 0.45 unchanged)
```

* `postfx_atmos.cpp` (edited)
  * `FogAddWeather` (:137-146): smog class = **ids 2, 3 only**; 4 is no longer smog.
  * `FogParams` (:112-120): `smogAlt`, `smogAmt`, `camZ` fields; resolver (:412-455) computes `camZ` from `RwCameraGetFrame(Scene.camera)` LTM (same accessor as the c4 upload), runs the vanilla ramp, and applies `0.26·smogAmt` to `wxMult`.
  * Colour (:476-520): `topMix` fades the skyTop contribution under smog (fog colour latches to the smogged `skyBot` the engine already blended toward clean with altitude); `+0.15·smogAmt` desaturation.
  * Plain `Fog` pass, shader registers unchanged (no new HLSL pass needed).
* `postfx_colorcycle.cpp` (edited, :105-141): restored the vanilla altitude blend on the colourcycle grade rows (`2→0`, `3→1`, `(1-f, f)` per old/new weather, before the hour/weather interpolation) — the exact structure of `CalcColoursForPoint:317-343`.
* `postfx_ibl.cpp` (edited, :368-401): `smogBoost` = (weights of 2/3) × `smogAlt`; `c8 = (new, old, interp, smogBoost)`. NaN camera → 0 (no smog), NaN interp → 0, clamped 0..1.
* `shaders/ps/DynamicSky.hlsl` (edited, :15-19, :254-256, :295-300): removed the non-vanilla cloud-coverage boost (+0.4) and yellow-brown tints; smog is now a horizon-weighted lerp toward the **c4 horizon colour** (= tc skyBot, the smogged grey) scaled by `smogBoost` (already altitude-gated). `smogBoost = 0` is bit-identical to the pre-lane clear-weather path (all removed lines were multiplied by smogBoost).

### 3.1 Correlation matrix (smog ↔ everything else)

| System | Input | Smog response | Source |
|---|---|---|---|
| Weather type (old→new+interp) | ids 2/3 only | `wSmog` weight, `[Fog] w=(… smog=…)`, `[Smog] smogWx=` | `postfx_atmos.cpp:137-161`, `postfx_ibl.cpp:383-387`, `postfx_colorcycle.cpp:116-138` |
| Camera altitude (vanilla) | `camZ` (LTM pos.z) | `smogAlt`: full ≤20 m → 0 ≥220 m (fog, colour, grade, IBL) | `postfx_atmos.cpp:412-442`, `postfx_colorcycle.cpp:120-125`, `postfx_ibl.cpp:388-398` |
| Timecycle hour | `tc.skyBot/skyTop/farClip/fogStart` already smog-blended by the engine per hour | fog colour/range latches to the smogged horizon; night smog rows are dark grey (no separate night term added) | `postfx_atmos.cpp:476-520` |
| Weather → density | `wxMult` | `+0.26·smogAmt` (fog weather 0.45 > sand 0.22 > **smog 0.26 at ground** > rain 0.18 > foggyness 0.30 > night 0.10) | `:444-453` |
| Timecycle range | `farClip/fogStart` (already smog-blended at altitude) | `distStart/distEnd/visDist` | unchanged `:388-398, 460-473` |
| Sky / IBL | `tc.skyTop/skyBot`, `CWeather` types | `smogBoost` → horizon haze toward horizon colour, no synthetic clouds/tint | `postfx_ibl.cpp:368-401`, `DynamicSky.hlsl:295-300` |
| PostFX grade | colourcycle.dat rows | grade rows 2→0 / 3→1 by the same `f` | `postfx_colorcycle.cpp:105-141` |
| Interiors / underwater / tunnel / extra colour | `CGame__currArea`, `UnderWaterness`, `InTunnelness`, `ExtraColourInter` | pass skipped (unchanged) → no smog haze in enclosed rooms | `postfx_atmos.cpp:321-346` |
| Cutscene | `PostFxCutsceneActive()` sticky latch + `IsGameInMenuOrPaused()` | **cutscene pin preserved** — fog/atmos pass skipped; the engine's own smog blend in `m_CurrentColours` is untouched (vanilla behaviour: vanilla smog has no cutscene skip) | `:275-295` |
| legacyFaithful | `postfx_lf()` | `DrawHeightFog` returns before anything → no fog, no smog; `Fog`/`Smog` receipts never fire (`legacy=0`) | `:271` |
| Night / day | sky luma via `tc` (already smog-blended) | no extra night term for smog; smog row's own hour gradient drives it | `:400-410` |
| Water / clouds / pipes | single post pass on the final frame | same field; clouds draw `FOGENABLE=0` (unchanged) | unchanged |

### 3.2 Mapping vs vanilla pipeline point

Vanilla applies smog **inside `CTimeCycle::CalcColoursForPoint`** — i.e. at colour-set derivation, before any draw (sky, fog colour, postfx grade, ambient). Our mod does not hook that function; under default settings the exe still computes it (so the base is vanilla-identical), and this lane restores the same formula in the **three mod-side consumers** that overrode/derived their own smog inputs: the post-frame fog resolver (`DrawHeightFog`), the SkyGFX colourcycle grade, and the PBR IBL sky capture. Nothing is applied at a different pipeline point than vanilla's intent, and the altitude ramp `f` is evaluated from the same camera LTM the exe uses (`TheCamera.GetPosition()`).

## 4. Receipts

* **NEW** `[Smog] wx=%d->%d@%.2f smogWx=%.2f altGate=%.2f camZ=%.0fm amt=%.2f mult=+%.2f topMix=%.2f col=(%.2f,%.2f,%.2f) tcSkyBot=(%d,%d,%d) tcSkyTop=(%d,%d,%d) legacy=0 n=%d/%d` — `postfx_atmos.cpp:237-265`, change-gated on `(old,new,smogAmt@0.02)`, `dbglog_throttle("smog")` (2 s), capped **64**/session. A smog ground frame: `wx=2->2@0.00 smogWx=1.00 altGate=1.00 camZ=12m amt=1.00 mult=+0.26 topMix=0.07`; a climb frame: `camZ=230m altGate=0.00 amt=0.00`. `wx 4->4` → `smogWx=0.00`.
* `[Fog] … legacy=0 smogAlt=%.2f smogAmt=%.2f camZ=%.0fm` — new fields appended to the existing `[Fog]` correlation line (legacy field order preserved) — `:227-234`.
* Existing `[PostFX] DrawHeightFog: …`, `[HeightFog] depth src=none …`, `[WxHour]` (`wx=2/3` proves engine smog colours) unchanged.

## 5. Files changed

| File | Change | Scope |
|---|---|---|
| `src/render/postfx_atmos.cpp` | smog = ids 2/3 only; `smogAlt/smogAmt/camZ`; `+0.26·smogAmt`; `topMix`/`+0.15·smogAmt` desat; `[Smog]` receipt; `[Fog]` new fields | free (fog/atmos) |
| `src/render/postfx_colorcycle.cpp` | restored vanilla smog altitude blend in `Colorcycle::Update` (`// Skipping smog weather handling` replaced) | smog-specific edit, non-owned, clean in git |
| `src/render/postfx_ibl.cpp` | `smogBoost` = ids 2/3 weight × altitude gate (was id 4, no gate) | smog-specific edit, non-owned, clean in git |
| `shaders/ps/DynamicSky.hlsl` | smog path made vanilla-faithful: no cloud boost, no yellow-brown tint, horizon-colour haze × `smogBoost`; comments | smog HLSL |
| `docs/reports/smog-restore.md` | this report | — |

No forbidden file edited (no `menu_*`, `src/core/weather*.cpp`, `*cloud*`, `buildingPipe.cpp`/tree/foliage, `main_lights.cpp`/`pipeline_lights.cpp`, `vehicle_glass.cpp`/`vehiclePipe.cpp`, `postfx_colourfilter_modern.cpp`/`Tonemap.*`, `weather_dir.cpp`, `skygfx.h`, `main_config.cpp`). No INI/GTA write, no build, no taskkill.

## 6. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, 3 edited `.cpp` | `%TEMP%\opencode\zs_smog.bat` (VS2022 x86 `vcvars32`, `cl /nologo /Zs /std:c++17 /EHsc /DNDEBUG …`, same include set as `zs_fog.bat`) | **ATMOS_EXIT=0, COLORCYCLE_EXIT=0, IBL_EXIT=0**; 0 errors; warnings: 3× pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` + 1× pre-existing `C4805` in `DrawGodRays` (`postfx_atmos.cpp:1017`, untouched) |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (`All shaders valid`, 2.89 s) |

Not done (out of lane): build/deploy/taskkill, any `E:\games` write, runtime capture.

**Risks to watch on first capture:** (a) IBL smog is now keyed correctly (2/3) — weather `CLOUDY_LA` (4) no longer gets the old smog sky; a `[SysDump]`/reflection check at weather 4 is advisable; (b) ground-level smog days will fog ~+26 % denser than the distance-fog lane's clear calibration (vis ≈ 1233 m → opacity 0.87 at horizon, grey colour) — intended LA smog, knob is the `0.26` constant in `postfx_atmos.cpp`; (c) `Colorcycle::Update` now touches `GradeColorset` rows 2/3 only within 20–220 m — clear weather is untouched.

## 7. Patch proposals for owned files

### 7.1 `src/core/weather.cpp` (clouds lane) — restore vanishing smog in the alt-timecyc override

Only matters with `altTimecycEnable=1` (default 0: the engine's `m_CurrentColours` already applies the vanilla smog altitude blend). In the alt path the `weathers2.dat` row is applied raw, so weather 2/3 stay smoggy above 220 m. Exact patch — insert **after** `InterpTimecycEntry(newW, curSlot, nextSlot, timeInterp, altNew);` (`weather.cpp:391`):

```cpp
	// Vanilla smog (gta-reversed TimeCycle.cpp:308,317-343, CalcColoursForPoint):
	// weathers 2 EXTRASUNNY_SMOG_LA / 3 SUNNY_SMOG_LA blend their row toward the
	// clean twin (2->0, 3->1) by f = clamp((camZ - 20) / 200, 0, 1) - full smog
	// at/below 20 m, clean row at/above 220 m. The set-2 override below applies
	// the smog row raw otherwise, so the smog never lifts when climbing.
	{
		float camZ = 0.0f;
		RwFrame *camF = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
		RwMatrix *camM = camF ? RwFrameGetLTM(camF) : NULL;
		if(camM && camM->pos.z > -1e30f && camM->pos.z < 1e30f) camZ = camM->pos.z;
		float smogF = (camZ - 20.0f) / 200.0f;
		if(!(smogF >= 0.0f)) smogF = 0.0f;
		if(smogF > 1.0f) smogF = 1.0f;
		const float invF = 1.0f - smogF;
		TimecycF clean;
		#define SMOG_BLEND(field) do { if(oldW == 2 || oldW == 3){ \
			InterpTimecycEntry(oldW == 2 ? 0 : 1, curSlot, nextSlot, timeInterp, clean); \
			altOld.field = altOld.field * invF + clean.field * smogF; } \
			if(newW == 2 || newW == 3){ \
			InterpTimecycEntry(newW == 2 ? 0 : 1, curSlot, nextSlot, timeInterp, clean); \
			altNew.field = altNew.field * invF + clean.field * smogF; } } while(0)
		SMOG_BLEND(ambR); SMOG_BLEND(ambG); SMOG_BLEND(ambB);
		SMOG_BLEND(dirR); SMOG_BLEND(dirG); SMOG_BLEND(dirB);
		SMOG_BLEND(skyTopR); SMOG_BLEND(skyTopG); SMOG_BLEND(skyTopB);
		SMOG_BLEND(skyBotR); SMOG_BLEND(skyBotG); SMOG_BLEND(skyBotB);
		SMOG_BLEND(sunCoreR); SMOG_BLEND(sunCoreG); SMOG_BLEND(sunCoreB);
		SMOG_BLEND(sunCoronaR); SMOG_BLEND(sunCoronaG); SMOG_BLEND(sunCoronaB);
		SMOG_BLEND(fogSt);
		SMOG_BLEND(lowCloudsR); SMOG_BLEND(lowCloudsG); SMOG_BLEND(lowCloudsB);
		#undef SMOG_BLEND
	}
```

(If the clouds lane prefers to avoid the per-field macro, expose `Weather_SmogBlend(TimecycF &row, int weather, int curSlot, int nextSlot, float timeInterp, float smogF)` in `weather_internal.h` and call it from `InterpTimecycEntry`'s callers.)

### 7.2 Informational (no edit requested)

* `src/core/menu_*.cpp` / INI: no new key — smog is data-driven (timecyc weather 2/3) exactly like vanilla; no menu row needed.
* `docs/reports/distance-fog.md:101` still lists "2/3/4 LA smog" — the live code is now `2/3` only (4 = `CLOUDY_LA`). Docs lane should update.

---

**Fix type:** feature (vanilla smog restore) | **Duration:** ~55 min | **Files:** `src/render/postfx_atmos.cpp`, `src/render/postfx_colorcycle.cpp`, `src/render/postfx_ibl.cpp`, `shaders/ps/DynamicSky.hlsl`, `docs/reports/smog-restore.md` | **Validated:** `cl /Zs` 3/3 exit 0; `--check-shaders` 113/0
