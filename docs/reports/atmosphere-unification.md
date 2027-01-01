# Atmosphere unification — alt-timecyc removal + ONE atmosphere system

Date: 2026-12-31 (UTC) · Lane: atmosphere unification · Status: code complete, `cl /Zs` 8/8 exit 0 (pre-existing warnings only), `--check-shaders` not needed (no HLSL touched), runtime capture pending.

User request (@288@, verbatim): *"the whole alt time cycle shit and weathrers2.dat was only for testign try to clean u up that code so we correctly load wahtever timecyc is in game direcotry and proeprly load vanila one and skip all that extra code bloat and clean up so that smog and all teh othjer amotehrpseic efefcts are reocniled proeprly in one system and live naturally with other systems semalelsly"*

## 0. TL;DR

1. **Alt-timecyc test machinery deleted.** `g_altTimecyc[184]`, `weathers2.dat` load, `WEATHER_SET_2` / `Weather_SelectSet` / `Weather_GetBlendFactor` / `g_altLoaded` / `g_currentBlend` / `g_targetBlend` / `InterpTimecycEntry` / `TimecycF`, the whole in-place `m_CurrentColours` set-2 blend block (~180 lines) and every alt branch in `weather.cpp` are gone. `weather.cpp` is now a two-step bridge: Dir-column restore + A1 sky lift, on top of the engine's own colour set.
2. **Load path = engine SoT.** `CTimeCycle::CalcColoursForPoint → CTimeCycle__m_CurrentColours` (already fed from whatever `data\timecyc.dat` is in the game dir, vanilla smog altitude blend included) is the only timecycle colour source. The mod-side parse of `data\timecyc.dat` survives **only** for the timecyc "Dir" column, which `CColourSet` has no slot for (`Weather_ApplyDirColumn` — unchanged, I1 pin dependency preserved).
3. **ONE atmosphere system.** New seam `src/render/atmos_system.h` + `Atmos_Resolve()` in `postfx_atmos.cpp` (the free smog/fog file): one weather-id classification table, one altitude gate, one smog amount, one fog density multiplier, one `[Atmos]` correlation receipt. `DrawHeightFog` now consumes only the resolver (no local weather/sky/altitude reads). `[Fog]` + `[Smog]` correlation lines are folded into the single `[Atmos]` line (all legacy tokens preserved).
4. **INI key `altTimecycEnable`**: deprecated. Field kept in `skygfx.h` marked DEPRECATED with no consumer; parser read/save + menu row removal deferred to the owning lanes (`main_config.cpp`, `menu_settings.cpp`, `menu_core.cpp` are uncommitted / menu-lane owned). Behaviour now = accepted-and-ignored (readini never errors on unknown keys — verified: the parser is a plain key-value lookup, `altTimecycEnable=1` in an old INI now lands in a field nobody reads → vanilla path).
5. **legacyFaithful**: default path (`altTimecycEnable=0`) code is preserved verbatim (Dir restore → A1 lift gated off under legacyFaithful → `[WxHour] vanilla`), so legacyFaithful output is byte-identical; the removed alt branch was never reachable under `legacyFaithful` presets (`presets_vanilla.cpp` set 0).

## 1. Bloat inventory (every alt-path site + disposition)

| File:line (before) | Site | Disposition |
|---|---|---|
| `src/core/weather.cpp:12` | `static bool g_altLoaded` | **deleted** |
| `src/core/weather.cpp:17-18` | `g_currentBlend`, `g_targetBlend` | **deleted** |
| `src/core/weather.cpp:24-39` | `Weather_SelectSet()` (always `WEATHER_SET_2`) + `Weather_GetBlendFactor()` | **deleted** |
| `src/core/weather.cpp:45-65` | `Weather_Init`: `weathers2.dat` parse into `g_altTimecyc`; second parse of `timecyc.dat` | **rewritten**: single parse of `data\timecyc.dat` into `g_baseTimecyc` (Dir-column restore only); receipt `Weather_Init: timecyc=OK/FAIL (engine m_CurrentColours is SoT; Dir-column restore only, weathers2.dat not read)` |
| `src/core/weather.cpp:246-253` | `!g_altLoaded && !g_baseLoaded` early return + `[wx_skip] no timecyc loaded (weathers2=FAIL timecyc=FAIL)` | **deleted** (no longer needed; missing base file logs `[wx_skip] timecyc.dat unavailable - vanilla Dir-column restore skipped` once and the A1 lift still works from `m_CurrentColours`, which is the SoT) |
| `src/core/weather.cpp:303-324` | `if(!config \|\| !config->altTimecycEnable)` gate, `[wx_amb] alt timecyc DISABLED`, base Dir restore, A1 lift, `[WxHour] vanilla` | **single path now** (gate + `[wx_amb]` log deleted; body kept) |
| `src/core/weather.cpp:325-332` | `if(!g_altLoaded)` `[wx_skip] altTimecycEnable=1 but weathers2.dat failed…` | **deleted** |
| `src/core/weather.cpp:334-350` | `g_targetBlend = Weather_GetBlendFactor(...)`, `g_currentBlend = g_targetBlend`, negligible-blend skip | **deleted** |
| `src/core/weather.cpp:352-528` | alt set-2 blend of skyTop/skyBot/ambient/Dir/sunCore/sunCorona/fogStart/lowClouds into `m_CurrentColours` (+ `CColourSet orig` cache, `Weather_SyncDirectionalLight` call inside alt block, `[WxHour] alt`) | **deleted** (the `weathers2.dat` overwrite — the bloat the user asked to skip) |
| `src/core/weather.cpp:106, 322-329, 452-456, 530` | comments mentioning `altTimecycEnable=1`, weathers2 set-2, set-2 sanity floor | **rewritten** |
| `src/core/weather.h:7-12` | `enum WeatherSet { WEATHER_SET_DEFAULT, WEATHER_SET_2, NUM_WEATHER_SETS }` | **deleted** |
| `src/core/weather.h:21-25` | `Weather_SelectSet` / `Weather_GetBlendFactor` declarations | **deleted** |
| `src/core/weather_internal.h:12-13, 45-46` | "alternate timecyc" / "altTimecycEnable picks the timecyc file" comments | **rewritten** |
| `src/core/weather_internal.h:56-68` | `struct TimecycF` (float view for the alt blend) | **deleted** |
| `src/core/weather_internal.h:69-71` | `extern TimecycEntry g_altTimecyc[184]` | **deleted** (kept `g_baseTimecyc`) |
| `src/core/weather_internal.h:75` | `InterpTimecycEntry` declaration | **deleted** |
| `src/core/weather_timecyc.cpp:10,13-14` | `TimecycEntry g_altTimecyc[184]` + "reads weathers2.dat into g_altTimecyc" | **deleted** / header comment rewritten |
| `src/core/weather_timecyc.cpp:229-259` | `InterpTimecycEntry()` (read `g_altTimecyc`, only used by the alt blend) | **deleted** |
| `src/core/weather_sun.cpp:12` | comment "no weather blend or alt-timecyc checks" | **comment fixed** |
| `src/core/presets_vanilla.cpp:219` | `c->altTimecycEnable = 0;` | **deleted** (comment points to this report) |
| `src/core/main_scene.cpp:547-550` | "Blend custom weathers2.dat timecyc into m_CurrentColours." | **comment rewritten** (`Weather_Update()` call unchanged) |
| `src/render/pipeline_ambient.cpp:218` | comment "in altTimecyc mode and on every early return" | **comment fixed** |
| `src/skygfx.h:828-830` | `int altTimecycEnable` field | **kept, marked DEPRECATED / no consumer** — cannot be removed before the deferred `main_config.cpp` + menu patches land (they still reference the field; removing it would break the build). Co-patch in §5. |
| `src/core/main_config.cpp:2545` | `c->altTimecycEnable = readint(...)` | **deferred patch** (§5, file has another lane's uncommitted hunks) |
| `src/core/main_config.cpp:3971` | `cfg.set("SkyGfx", "altTimecycEnable", ...)` | **deferred patch** (§5) |
| `src/core/menu_settings.cpp:541-543` | `rWn("altTimecycEnable", "Alternative timecyc (set 2)", …)` menu row | **deferred patch** (§5, menu lane) |
| `src/core/menu_settings.cpp:2033` | `!strcmp(k, "altTimecycEnable")` in category classifier | **deferred patch** (§5) |
| `src/core/menu_core.cpp:135` | `{ "altTimecycEnable", 0 }` known-key table | **deferred patch** (§5) |
| `src/core/weather_dir.cpp:85-90` | comment "Dir-column restore for the vanilla (altTimecycEnable=0) path … The alt (weathers2.dat) path…" | **deferred patch** (§5, DO-NOT-EDIT file; logic untouched — Dir restore is preserved) |
| `src/render/postfx_colourfilter_modern.cpp:111` | comment "…and in altTimecyc mode…" | **deferred patch** (§5, comments only, DO-NOT-EDIT file) |

Post-edit grep: `altTimecyc|weathers2|g_altTimecyc|WEATHER_SET_2|Weather_SelectSet|g_altLoaded|TimecycF|InterpTimecycEntry` in `src/` → only deprecation comments, the deprecated header field, and the deferred sites above. Zero code references to the removed symbols.

## 2. Load path design — `m_CurrentColours` is the single source of truth

```
game dir data\timecyc.dat (vanilla OR installed mod — whatever is there)
        │
        ▼
engine CTimeCycle::Initialise + CalcColoursForPoint  (untouched, in the exe)
        │  = weather rows, hour/weather interpolation, vanilla smog blend
        │    (2->0 / 3->1 over camZ 20..220 m), farClip/fogStart/sky/ambient
        ▼
CTimeCycle__m_CurrentColours  ──────────────► ALL mod-side colour consumers
        ▲                                     (fog, IBL, colourcycle, water,
        │                                      ambient, sky, CF, WxHour)
        │ read-only; never overwritten by weather.cpp
weather.cpp (RenderScene_before, after CTimeCycle::Update):
  1. Weather_ApplyDirColumn(game-dir timecyc.dat) → Weather__DirRed/Green/Blue
     (the "Dir" column has no CColourSet slot — the ONLY reason a mod-side
      parse of the SAME game-dir file still exists; weather_dir.cpp unchanged)
  2. Weather_OvercastSkyLift()  (A1 if(!config || config->legacyFaithful)) 
  3. [WxHour] receipt
```

- `weathers2.dat` / any alternate timecyc file is **never** read. `Weather_Init` parses one file: `<gameDir>\data\timecyc.dat` → `g_baseTimecyc`, Dir column only.
- `usePCTimecyc` inspected: it is **not** a loader — it is a PS2→PC colour-space flag consumed only in `postfx_colourfilter_switch.cpp:230`; untouched and still valid.
- Special-colour-state guards (underwater / tunnel / extra-colour interior) and weather-id range validation are kept verbatim.
- Fallback when `data\timecyc.dat` is missing/unparseable: one `[wx_skip]` line, Dir restore skipped, engine colour set and A1 lift still run (they never depended on the mod parse).

## 3. ONE atmosphere system

### 3.1 Resolver API — `src/render/atmos_system.h` (new), defined in `src/render/postfx_atmos.cpp`

```cpp
struct AtmosFrame {
    // raw weather blend (validated, NaN-folded)
    int oldW, newW; float wInterp; bool wxValid;
    // ONE classification table (vanilla eWeatherType ids 0..22)
    float wFog;   // 9
    float wRain;  // 8, 16
    float wSand;  // 19
    float wSmog;  // 2, 3   (un-gated)
    float wCloudy;// 4       (NOT smog)
    float foggy;  // CWeather::Foggyness
    float cloudCoverage; // CWeather::CloudCoverage (DynamicSky input)
    // ONE altitude gate (vanilla CalcColoursForPoint TimeCycle.cpp:308)
    float camZ, altF /* 0 @<=20m .. 1 @>=220m */, smogAlt /* 1-altF */;
    // ONE smog amount
    float smogAmt;        // wSmog * smogAlt
    float iblSmogBoost;   // == smogAmt (IBL c8.w / DynamicSky)
    // sky / day-night
    float skyLuma, night;
    // overcast A1 gate (correlation with A2 ambient cap + A4 CF tint)
    float skyLiftGate;    // g_bldSkyGate
    float skyRefL;        // g_bldSkyRefL
    // ONE fog density multiplier
    float fogDensityMult; // wxMult 1..1.80
    // colourcycle smog blend
    float ccSmogCleanW;   // == altF (weight of clean twin row)
    bool  ccSmogActive;   // old or new is 2/3
    // timecycle snapshot
    short tcSkyTop[3], tcSkyBot[3]; float tcFogStart, tcFarClip;
};
void Atmos_Resolve(AtmosFrame &out);           // pure read of live state; idempotent per frame
bool Atmos_IsSmogWeather(int id);              // 2, 3
bool Atmos_IsFogWeather(int id);               // 9
bool Atmos_IsRainWeather(int id);              // 8, 16
bool Atmos_IsSandWeather(int id);              // 19
bool Atmos_IsCloudyWeather(int id);            // 4
int  Atmos_SmogCleanTwin(int id);              // 2->0, 3->1, else -1
```

`Atmos_Resolve` reads only: `CTimeCycle__m_CurrentColours`, `CWeather__OldWeatherType/NewWeatherType/InterpolationValue/Foggyness/CloudCoverage`, camera LTM `pos.z`, `g_bldSkyGate/g_bldSkyRefL`. No consumer inside the resolver reads the config except none — the fog pass applies config on top. Same inputs ⇒ identical output for every caller in the frame (no hidden state, no ordering dependency).

### 3.2 Correlation matrix (one input table → every effect)

| Input (single read in `Atmos_Resolve`) | fog (`DrawHeightFog`) | smog | IBL (`postfx_ibl` c8.w) | colourcycle grade | sky (A1 lift) | ambient (A2 cap) / CF (A4 tint) | clouds / DynamicSky |
|---|---|---|---|---|---|---|---|
| `m_CurrentColours` skyTop/skyBot/fogStart/farClip | range + colour (`at.tc*`) | — | horizon, fog (own tc reads unchanged) | — | pre-lift luma `skyLuma` | `skyRefL` (pre-lift) | cloudAlpha/coverage |
| weather ids + interp (`oldW,newW,wInterp`) | classes `wFog/wRain/wSand/wSmog` | `wSmog` | ids + `wInterp` (proposal) | `ccSmogActive` + clean twin (proposal) | — | — | coverage |
| `CWeather::Foggyness` | `wFoggy`, +0.30 mult | — | — | — | — | — | — |
| `altF` (camZ 20..220 m) | `smogAlt` | `smogAmt = wSmog*smogAlt` → +0.26 mult, topMix 0.35→0.07, desat +0.15 | `iblSmogBoost == smogAmt` | `ccSmogCleanW == altF` | — | — | smog sky tint |
| skyLuma / night | `night` → +0.10 mult | — | — | — | gate input | — | — |
| `g_bldSkyGate` / `g_bldSkyRefL` | — | — | — | — | `skyLiftGate`, `skyRefL` | A2/A4 gates (unchanged readers, now cross-listed in `[Atmos]`) | — |
| combined | `fogDensityMult = 1 + .45 fog + .22 sand + .18 rain + .26 smogAmt + .30 foggy + .10 night` (cap 1.8) | | | | | | |

- `DrawHeightFog` no longer computes sky luma, camera Z, class weights, `smogAmt` or `wxMult` itself: it fills `FogParams` from `AtmosFrame` only (`fp.wx*`, `fp.camZ`, `fp.smogAlt/smogAmt`, `fp.skyLuma/night`, `fp.wxMult`) and uses `at.tcFogStart/at.tcFarClip/at.tcSky*`.
- **Deferred consumer migrations** (files the smog lane just landed are uncommitted + DO-NOT-EDIT-preferred; exact old/new in §5): `postfx_ibl.cpp` and `postfx_colorcycle.cpp` still do their own (correct) reads today; both read the same ids/altitude with the same formula, so they are value-identical to `at.iblSmogBoost` / `at.ccSmogCleanW`. Swapping them to `Atmos_Resolve` is a mechanical 2-line change each.
- Values are **bit-identical** to the smog lane's formulas (same constants, same clamp order, same NaN folding):
  - `FogAddWeather` → `AtmosAddWeather` (same id sets, same weights).
  - `wSmog` sum/clamp → `at.wSmog`; `smogAlt = 1 − clamp((camZ−20)/200,0,1)` → `at.smogAlt`; `smogAmt = clamp(wSmog·smogAlt,0,1)` → `at.smogAmt`.
  - `wxMult` formula/cap unchanged; skyLuma/night formula unchanged.

### 3.3 One receipt — `[Atmos]`

Emitted by `AtmosResolve()` (change-gated on quantized fields, throttled `atmos` 2 s, capped 96 lines/session, one line per change):

```
[Atmos] wx=%d->%d@%.2f class=(fog=%.2f rain=%.2f sand=%.2f smog=%.2f cloudy=%.2f) foggy=%.2f cloudCov=%.2f camZ=%.0fm alt=(f=%.2f smogAlt=%.2f) smog=(wx=%.2f amt=%.2f) sky=(luma=%.2f night=%.2f liftGate=%.2f refL=%.2f) tc=(skyTop=%d,%d,%d skyBot=%d,%d,%d fogStart=%.0f farClip=%.0f) fx=(fogMult=%.2f iblSmogBoost=%.2f ccCleanW=%.2f ambCapGate=%.2f) pipes=all(postfx:building+vehicle+ped+world+water+sky) consumers=fog,smog,ibl,colorcycle,sky,ambient,weather,clouds interior=0 legacy=0 n=%d/%d
```

- Supersedes the two separate correlation lines that the fog/smog lanes emitted (`[Fog] src=…` and `[Smog] wx=…`) — every legacy grep token is preserved inside `[Atmos]` (`wx=`, `w=(fog=… rain=… sand=… smog=…)`→`class=(…)`, `foggy=`, `skyLuma=`, `night=`, `smogAlt=`, `smogAmt=`, `camZ=`, `pipes=`, `legacy=0`; `mult=`/`topMix=` are derivable from `fx=(fogMult=…, …)` and the documented constants).
- Kept: `[PostFX] DrawHeightFog: …` (per-draw pass proof, legacy grep contract, own 96-line cap) and `[WxHour]` / `[wx_dir]` / `[Overcast]` (weather.cpp receipts).
- `[Atmos]` is emitted from the fog pass today (`Atmos_Resolve` is called there); once the IBL/colourcycle proposals land, their calls hit the same change-gate → still **one** line per state change.
- Doc note: `docs/reports/distance-fog.md` ([Fog]) and `docs/reports/smog-restore.md` ([Smog]) reference the superseded line names — field mapping above; `docs/reports/receipt-catalog.md` did not list `[Fog]`/`[Smog]`; `[Atmos]` should be added there by the docs sweep.

## 4. legacyFaithful proof

- `Weather_OvercastSkyLift` still `if(!config || config->legacyFaithful) break;` → gate 0, `m_CurrentColours` untouched.
- `Weather_ApplyDirColumn` / `Weather_SyncDirectionalLight` / `weather_dir.cpp` logic untouched (only a comment is deferred). The cutscene gate and gameplay Dir pin inside it are unchanged.
- After removal, `Weather_Update` is literally the old `altTimecycEnable=0` branch body, plus the old `s_loggedDisabled` `[wx_amb]` line dropped (log only, not behaviour). With `legacyFaithful=1` and any vanilla/legacy INI (which sets/implies `altTimecycEnable=0`), the executed statements are the same in the same order: reset gates → special-state check → weather range check → slot math → `Weather_ApplyDirColumn(g_baseTimecyc, …)` → `Weather_OvercastSkyLift()` (early-out) → `Weather_LogHour("vanilla", …, 0.0f)`.
- `presets_vanilla.cpp` still yields `altTimecycEnable = 0` (field zeroed via `main_config`; the explicit assignment was removed, comment records it).
- `postfx_atmos` is gated by `postfx_lf()` at the very top of `DrawHeightFog` (unchanged) → height fog is off under legacyFaithful exactly as before; the `[Atmos]` receipt is a pure log and writes no state.
- No HLSL/resource changes → shader binaries and `--check-shaders` surface untouched.

## 5. Deferred patches (owned files)

### 5.1 `src/core/main_config.cpp` (uncommitted hunks from another lane — not edited)

Line 2545 (read):
```cpp
// OLD
	c->altTimecycEnable = readint(cfg.get("SkyGfx", "altTimecycEnable", ""), 0);
// NEW
	// altTimecycEnable: deprecated, accepted-and-ignored for one release
	// (exp-19 weathers2.dat test toggle removed - docs/reports/atmosphere-unification.md).
	c->altTimecycEnable = 0;
```
Line 3971 (save):
```cpp
// OLD
	cfg.set("SkyGfx", "altTimecycEnable", std::to_string(c->altTimecycEnable));
// NEW  (deleted - key no longer written; old INIs still parse, value ignored)
```
Co-patch `src/skygfx.h` (after the above two land): delete the `int altTimecycEnable;` field + its deprecation comment (lines 828-833).

### 5.2 `src/core/menu_settings.cpp` (menu lane)

Lines 541-543 — delete the row:
```cpp
// OLD
	rWn("altTimecycEnable", "Alternative timecyc (set 2)", &config->altTimecycEnable,
		"0 = vanilla CColourSet ambient/direct flow (default).\n"
		"1 = legacy exp-19 behaviour: apply weathers2.dat set-2 at t=1.0.");
// NEW  (removed - exp-19 test toggle deleted)
```
Line 2033:
```cpp
// OLD
	if(!strcmp(k, "usePCTimecyc") || !strcmp(k, "altTimecycEnable") ||
	   !strcmp(k, "lightningIlluminatesWorld"))
// NEW
	if(!strcmp(k, "usePCTimecyc") ||
	   !strcmp(k, "lightningIlluminatesWorld"))
```

### 5.3 `src/core/menu_core.cpp` (menu lane)

Line 135:
```cpp
// OLD
	{ "altTimecycEnable", 0 }, { "lightningIlluminatesWorld", 0 },
// NEW
	{ "lightningIlluminatesWorld", 0 },
```

### 5.4 `src/core/weather_dir.cpp` (DO-NOT-EDIT — comments only, lines 85-93)

```cpp
// OLD
// Dir-column restore for the vanilla (altTimecycEnable=0) path.
// SA's CTimeCycle::Initialise never stores the timecyc "Dir" column into
// m_CurrentColours (that slot holds ambient-before-brightness instead), so
// every directional consumer reads the ambient colour. The alt
// (weathers2.dat) path re-applies Dir in Weather_Update's directional block;
// this helper does the same from data\timecyc.dat. It writes ONLY
// Weather__DirRed/Green/Blue, every CColourSet field keeps the game's value.
// NEW
// Dir-column restore — the only timecyc path (exp-19 weathers2.dat alt path
// removed, docs/reports/atmosphere-unification.md).
// SA's CTimeCycle::Initialise never stores the timecyc "Dir" column into
// m_CurrentColours (that slot holds ambient-before-brightness instead), so
// every directional consumer reads the ambient colour. This helper restores
// it from the game dir data\timecyc.dat. It writes ONLY
// Weather__DirRed/Green/Blue, every CColourSet field keeps the game's value.
```

### 5.5 `src/render/postfx_colourfilter_modern.cpp` (DO-NOT-EDIT — comment only, lines 108-111)

```cpp
// OLD
// 0 at night, on blue weather 0, in cutscenes, under legacyFaithful and in
// altTimecyc mode - every consumer below is bit-identical when it reads 0.
// NEW
// 0 at night, on blue weather 0, in cutscenes and under legacyFaithful -
// every consumer below is bit-identical when it reads 0.
```

### 5.6 `src/render/postfx_ibl.cpp` (smog-lane uncommitted; extend only by proposal) — consume the resolver

Add after `#include "postfx_internal.h"`: `#include "atmos_system.h"`.

Replace lines 368-401 (the inline weather/smog read at `weatherP`):
```cpp
// OLD  (lines 368-401: the whole "Weather type for smog support - vanilla smog restore"
//        comment + extern CWeather__* block + smogW/smogAlt/smogBoost computation)
// NEW
	// Weather classes + vanilla smog altitude gate from the ONE atmosphere
	// resolver (atmos_system.h) - no local weather-id/altitude re-read here.
	AtmosFrame at;
	Atmos_Resolve(at);
	float weatherP[4] = {
		(float)(at.newW >= 0 ? at.newW : 0),
		(float)(at.oldW >= 0 ? at.oldW : 0),
		at.wInterp,
		at.iblSmogBoost
	};
	RwD3D9SetPixelShaderConstant(8, weatherP, 1);
```
Value-identical to today's code (`iblSmogBoost == smogW*smogAlt`, same clamps).

### 5.7 `src/render/postfx_colorcycle.cpp` (smog-lane uncommitted; extend only by proposal) — consume the resolver

Add `#include "atmos_system.h"`. Replace lines 105-140 (the inline `oldW/newW/camZ/smogF` block):
```cpp
// NEW
	// Vanilla smog restore (gta-reversed TimeCycle.cpp:308,317-343): weathers
	// 2/3 blend their row toward the clean twin (2->0, 3->1) by
	// f = clamp((camZ - 20) / 200, 0, 1). Membership, altitude factor and the
	// clean-twin map come from the ONE atmosphere resolver (atmos_system.h).
	{
		AtmosFrame at;
		Atmos_Resolve(at);
		const float smogF = at.ccSmogCleanW;	// 0 at <=20 m .. 1 at >=220 m
		const float invF = 1.0f - smogF;
		if(Atmos_IsSmogWeather(at.oldW)){
			const int clean = Atmos_SmogCleanTwin(at.oldW);
			GradeColorset cset(curHourSel, clean), nset(nextHourSel, clean);
			curold.Interpolate(&curold, &cset, invF, smogF);
			nextold.Interpolate(&nextold, &nset, invF, smogF);
		}
		if(Atmos_IsSmogWeather(at.newW)){
			const int clean = Atmos_SmogCleanTwin(at.newW);
			GradeColorset cset(curHourSel, clean), nset(nextHourSel, clean);
			curnew.Interpolate(&curnew, &cset, invF, smogF);
			nextnew.Interpolate(&nextnew, &nset, invF, smogF);
		}
	}
```
Value-identical to today's inline block (NaN-camera → camZ 0 → altF 0 → full smog row, same as the smog lane's clamp).

### 5.8 Optional follow-ups (not required, same resolver)

- `DynamicSky.hlsl` / `postfx_ibl.cpp` c8 already receive `iblSmogBoost == smogAmt`; no shader change needed.
- `pipeline_ambient.cpp` A2 cap and `postfx_colourfilter_modern.cpp` A4 tint already read `g_bldSkyGate/g_bldSkyRefL` — the resolver copies both into `AtmosFrame::skyLiftGate/skyRefL` for the correlation receipt; no consumer edit needed.
- `docs/reports/receipt-catalog.md`: add `[Atmos]` row; note `[Fog]`/`[Smog]` superseded.

## 6. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, `src/render/postfx_atmos.cpp` | `%TEMP%\opencode\zs_atmos_unify.bat` (VS2022 x86 `vcvars32`, `cl /nologo /Zs /std:c++17 /EHsc /DNDEBUG`, include set identical to `zs_smog.bat`) | **ATMOS_EXIT=0** (warnings: pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` in skygfx.h:2, pre-existing `C4805` `postfx_atmos.cpp:1103` in `DrawGodRays`, untouched) |
| Syntax, `src/core/weather.cpp` | same | **WEATHER_EXIT=0** (pre-existing C4005 only) |
| Syntax, `src/core/weather_timecyc.cpp` | same | **WTIMECYC_EXIT=0** (C4005 only) |
| Syntax, `src/core/weather_sun.cpp` | `zs_unify_wsun.bat` | **WSUN_EXIT=0** |
| Syntax, `src/core/presets_vanilla.cpp` | same | **PRESETS_EXIT=0** |
| Syntax, `src/core/main_scene.cpp` | same | **MAINSCENE_EXIT=0** |
| Syntax, `src/render/pipeline_ambient.cpp` | same | **PIPEAMB_EXIT=0** |
| Syntax, `src/core/weather_dir.cpp` (untouched, link sanity for removed decls) | same | **WDIR_EXIT=0** |
| HLSL / `--check-shaders` | not run — no `.hlsl`/`.cso`/resource touched; shader surface unchanged (113/0 baseline unaffected) | N/A |

Coordination re-check (`git status --porcelain` immediately before edits): `weather.cpp`, `weather_timecyc.cpp`, `weather_internal.h`, `weather.h`, `presets_vanilla.cpp`, `weather_sun.cpp`, `pipeline_ambient.cpp` clean → edited. `main_config.cpp` (other lane's hunks), `menu_settings.cpp` (menu lane), `menu_core.cpp` (menu lane), `weather_dir.cpp` / `postfx_colourfilter_modern.cpp` / `postfx_ibl.cpp` / `postfx_colorcycle.cpp` (DO-NOT-EDIT / smog-lane uncommitted) → patch proposals in §5 only. `skygfx.h`: other lane's hunks are at ≥870; the edited block (828-833, comment only) is untouched → safe. `postfx_atmos.cpp` is the FREE smog/fog file → extended in place.

## 7. Files

Edited: `src/core/weather.cpp`, `src/core/weather_timecyc.cpp`, `src/core/weather_internal.h`, `src/core/weather.h`, `src/core/weather_sun.cpp` (comment), `src/core/presets_vanilla.cpp`, `src/core/main_scene.cpp` (comment), `src/render/pipeline_ambient.cpp` (comment), `src/skygfx.h` (comment only, field kept deprecated), `src/render/postfx_atmos.cpp`, new `src/render/atmos_system.h`, this report.

---

**Fix type:** refactor (alt-timecyc removal + atmosphere unification) | **Duration:** ~40 min | **Files:** `src/core/weather.cpp`, `src/core/weather_timecyc.cpp`, `src/core/weather_internal.h`, `src/core/weather.h`, `src/core/weather_sun.cpp`, `src/core/presets_vanilla.cpp`, `src/core/main_scene.cpp`, `src/render/pipeline_ambient.cpp`, `src/skygfx.h`, `src/render/postfx_atmos.cpp`, `src/render/atmos_system.h` (new), `docs/reports/atmosphere-unification.md` | **Validated:** `cl /Zs` 8/8 exit 0 (pre-existing warnings only); `--check-shaders` N/A (no HLSL touched)
