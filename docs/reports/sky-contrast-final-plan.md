# Sky contrast / flat-cyan + brightness wash — final analysis & minimal-fix plan

**Date:** 2026-12-26 (read-only analysis)  
**Scope:** sky gradient/haze/saturation/brightness balance toward old ShareX refs. No source/shader/INI edits, no build, no game writes.  
**Inputs:** live `[SysDump]` 20:22:24, live `[HeightFog]`/`[WxHour]` receipts, INI values from task, `docs/reports/intro-flash-exec-postfx.md`, `heightfog-mosaic-fix.md`, `visual-issues-02h14.md`, `burnout-paradise-rw4-lift.md`, `rage-sky-atmosphere.md`, `live-capture.md`, code inspection.

## 1) Live evidence (ground truth)

- `[WxHour] vanilla ... slot=3->4` (`src/core/weather.cpp:87-105` logs; path is the vanilla branch).  
- `[SysDump] tcAmb=(0.03,0.00,0.00) tcSkyTop=(77,154,229) tcSkyBot=(59,152,222) dir=(1.00,1.0...)` (task).  
- Live INI: `altTimecycEnable=0`, `heightFogEnable=1 heightFogDensity=.0025`, `sunShaftsEnable=0 sunGlare=0`, `bloomIntensity=.50 threshold=1.25`, `ivGamma=.78 ivExposure=1.04`, `tonemapOperator=2` (ACES2.0), `tonemapAutoExposure=0`.  
- `[HeightFog] ... density=0.00018 maxFog=0.15 colour=timecycle (0.52,0.52,0.50)` (task).  
- Cloud receipts: `[SpriteQuad] maxWin=cloud maxSize=2730px texSize=64x64` (task); `disableClouds=0`, `cloud*Fix=1`.

## 2) Root cause (why "flat saturated cyan")

### A. Primary: sky gradient is authored/selected almost flat (and skygfx does not touch it in this mode)
- **Vanilla path does not override sky colours.** `Weather_Update()` returns after Dir-column restore when `!config->altTimecycEnable` (`src/core/weather.cpp:175-205`), logging `[wx_amb] alt timecyc DISABLED...` and `[WxHour]` with current `tc.*` values. It never writes `tc.skyTop*/skyBot*/ambient*` on this path (the only writers are the alt-timecyc block at `src/core/weather.cpp:247-275`, guarded by `altTimecycEnable && g_altLoaded`).  
- Therefore `tcSkyTop=(77,154,229)` / `tcSkyBot=(59,152,222)` come from **game CTimeCycle interpolation of `data/timecyc.dat`** for the active weather + slot 3->4 (7AM→12PM).  
- Gradient delta is only **(+18, +2, +7)** over the whole dome, both highly blue-saturated (B dominates, R low) => visually flat cyan/blue. This matches the symptom and is consistent with SA vanilla for some weather/slot blends, but fails target "blue→pale horizon gradient/readable distance".
- Sky is rendered by vanilla `CClouds::RenderSkyPolys` (`src/render/env_capture.cpp:120-150` wraps it for env capture; `src/render/env_shared.h:58` notes its state block). **skygfx has no procedural sky/gradient shader**; sky colour comes from those two timecycle colours.

### B. Secondary: no atmospheric haze lifts the horizon into a gradient
- `DrawHeightFog()` (`src/render/postfx_atmos.cpp:166-520`) is depth-independent analytic horizon fog (intentional post-mosaic fix; `docs/reports/heightfog-mosaic-fix.md`). It blends toward `fogColor` by `min(1-exp(-tau), maxFog)`, with `maxFog` hard-capped at **0.15** (`postfx_atmos.cpp:215,271,317`) and `effectiveDensity *= 0.05` (`:212`).  
- Live effective density **0.00018** (`density 0.00018 (key+tc*0.05)`; with `heightFogDensity=.0025` and tcDensity capped at 0.001 this is in-family). At far clip this yields a small tau (see heightfog report math: ~0.15 cap max, horizon-only).  
- Fog colour is **neutral timecycle** `(0.52,0.52,0.50)` (config RGB is 0 => calibrated `mix(skyBot,skyTop,0.35)` then desat/darken; `postfx_atmos.cpp:231-265`). Neutral grey at <=15% cannot create a warm/pale horizon gradient; it only slightly veils.  
- Sky elevation falloff `exp(-max(rayDir.z,0)*8)` (`postfx_atmos.cpp:406-407` sets c8.z = 8, shader applies per report) means upper sky is almost unfogged — so fog cannot fix a flat upper-sky colour.

### C. Tertiary: postfx lifts/softens, making the flat blue read brighter/washed
- `ColourFilter_Modern` pass 1 (`src/render/postfx_colourfilter_modern.cpp:141-236`) extracts a gentle timecycle tint (`TINT_STRENGTH=0.35`) and brightness `max(0.85,min(1.15,0.90+luma*0.20))` — roughly neutral at day luma, not the main wash source. It skips only on identity-grade/cutscene-specific logic as coded (and cutscene has pinned grade; see §4).  
- Pass 2 tonemap (`:240+`): `baseExposure = max(0.3, brightnessSlider/256)`; scene exposure computed from `sceneLuma` (`tcAmbientLuma + tcDirLuma*0.5`, `:309-355`) then floored/adjusted (`:420-520`). With `ivExposure=1.04` (config) and `ivGamma=.78`, midtones lift (gamma < 1 => `x^0.78 > x`, e.g. 0.5→~0.58, +16%) producing the "too bright/washed" feel; ACES2.0 then compresses highlights but the pre-lift remains.  
- Grade params: `gradeContrast = 1.10 + shadowNorm*0.30*fogFactor` (`:462`), `gradeBrightness` is dark-share weighted (daytime ~0, `:479-491`), lift small/cloud-dependent (`:494`), `gradeCurve = 0.20 + sceneLuma*0.30` (`:497`). For a bright day this gives modest contrast but not enough to overcome a flat cyan source + gamma lift.

### D. Clouds: present but not a gradient fix (and may not read as horizon structure)
- Vanilla cloud sprites render (`disableClouds=0`). `[SpriteQuad] maxWin=cloud maxSize=2730px texSize=64x64` means a very large quad sampled from a 64x64 texture — typical of a soft low cloud/sprite billboard scaled screen-huge; this is not by itself proof of "missing clouds", but such a sprite does not create a sky-top/sky-bottom colour gradient and can look like uniform haze if alpha/coverage is wrong. `cloud*Fix=1` only affects fixups, not authored cloud colour/coverage. No skygfx code changes `CClouds::RenderSkyPolys` sky colours.

### E. Not the cause (ruled out)
- **Not a regression from intro-flash postfx fix:** intro-flash changes pin *cutscene* exposure/grade/tint and gate passes via `PostFxCutsceneActive()` (`src/render/postfx_state.cpp:42-83`, `src/render/postfx_colourfilter_modern.cpp:300-367,520-560`, `src/render/postfx_atmos.cpp:182-194`). Gameplay path unchanged; reported scene is normal gameplay/day.  
- **Not HeightFog mosaic bug:** current analytic fog is the fixed depth-independent path (`heightfog-mosaic-fix.md`; no prepass depth sample).  
- **Not alt timecyc override:** it is explicitly off (`weather.cpp:175-205`).

## 3) Concrete minimal fixes (ranked, config-first)

> Goal: recover blue-top → pale/warm horizon gradient, add readable aerial haze, reduce milky wash, keep day brightness believable. Apply in small steps; verify after each.

### Fix 1 (config-only, safest, immediate) — restore contrast/stop wash
**Keys (effective):**
- `ivGamma`: **0.78 → 0.95..1.00** (main wash lever; 0.78 lifts mids ~+16%). Start 0.95.
- `ivExposure`: **1.04 → 1.00** (remove small global overexposure). If too dark after gamma change, step to 1.02 max.
- `tonemapAutoExposure`: keep **0** (already off; avoids exposure hunting/flicker).
- `bloomIntensity`: **0.50 → 0.35** (optional; reduces milky veil on bright sky; keep threshold 1.25).
- `heightFogDensity`: **0.0025 → 0.0030..0.0035** (more horizon presence; still capped by `kFogMax=0.15` in `postfx_atmos.cpp:215` and density scaling `*0.05` at `:212`, so safe from old wash regression). 
- `heightFogR/G/B`: set an explicit warm-pale haze instead of neutral timecycle, e.g. **R=0.72 G=0.74 B=0.78** (cool-pale) or **R=0.78 G=0.76 B=0.70** (warm desert haze) to match target refs. (Used when `R+G+B > 0.001`, `postfx_atmos.cpp:231-236`.)
- `heightFogHeightFalloff`: prefer **0.8** (H≈125m, report's calibrated value) for low-lying haze rather than a huge H that flattens; code default/fallback is 0.1 when invalid (`postfx_atmos.cpp:203-210`).

**Expected receipts:**
- `[HeightFog] ... density=0.00020..0.00023 (key+tc*0.05) ... colour=config (0.78,0.76,0.70) ... maxFog=0.15 depth=none` (change-only line, `postfx_atmos.cpp:84-121`).
- `[Tonemap] VAL exp=... toe=...` changes only by slider/sceneLuma-driven path (no cutscene), `brightness=` reflects slider. No new `[Tonemap] cutscene ...` lines in gameplay.
- `[WfStage] cf_grade/cf_tonemap` mean should drop slightly (less lifted mids) while p99/clip remain 0% in normal day.

**Risk/rollback:** very low; INI-only, instant rollback by restoring values. No flicker mechanism touched (autoExposure stays 0).

### Fix 2 (config/data, medium, fixes the actual sky colours) — enable/tune a real sky gradient source
Because vanilla path cannot change sky (`weather.cpp:175-205`), pick one:

- **2a. `altTimecycEnable=1` (uses `data/weathers2.dat`)** if a tuned weathers2 exists on the game install. This routes through the blend/override block (`weather.cpp:210-275`) which *does* write `tc.skyTop/skyBot/amb` (and sun/fog/low clouds).  
  - **Verify:** `ParseTimecycFile` fails closed (`weather_timecyc.cpp:79-235`) — on mismatch it refuses to enable and logs "refusing to enable", falling back safely. Confirm log shows `Weather_Init: weathers2=OK` and `[WxHour]` path is not the vanilla early-return.
  - **Risk:** changes whole lighting/ambient/water/fogStart, not just sky (see block `:277-370`). Can alter night/garage mood. Rollback: `altTimecycEnable=0`.
  - **Receipt:** `[WxHour]` no longer "vanilla" early path; `tcSkyTop/tcSkyBot` delta becomes the weathers2-authored delta. `[wx_amb] alt timecyc DISABLED` not emitted.

- **2b. (code change, minimal, but requires build) Add a "sky-gradient-only" nudge in vanilla path**: after `Weather_LogHour("vanilla"...)`/before return, or in a dedicated block, lerp `tc.skyTop` toward a deeper blue and `tc.skyBot` toward a paler/desaturated horizon based on `sceneLuma`/time-of-day, *only when altTimecycEnable==0*. Must NOT touch amb/dir/fog/water and must be idempotent per-frame (recompute from orig each frame like alt block does).  
  - **File/line:** `src/core/weather.cpp:175-205` (vanilla early-return branch) — insert before `return` but after Dir restore; or add a small helper. Also clamp 0-255 as existing code does.
  - **Risk:** medium (touches live colour set every frame). Guard with the same special-state gates already above (underwater/tunnel/extra-colour) — keep inside that guarded scope. No interaction with intro-flash.
  - **Rollback:** remove block / guard behind a new config `skyGradientFixEnable` default 0.

- **2c. (data, cleanest if acceptable) Author the actual sky values** in `data/timecyc.dat` (vanilla) for affected weather/slots: increase top/bot separation (raise top blue depth, lift bot toward pale cyan/white with slight warmth) for slots 3/4. Game data only; zero runtime risk.

**Recommendation:** try **2a** first on the install if a known-good `weathers2.dat` exists (fastest). If not available / too invasive, do **2b** behind a config key (minimal, scoped to skyTop/skyBot only).

### Fix 3 (config, small) — horizon haze shaping (not a sky-gradient substitute)
- `heightFogDensity=0.0032`, `heightFogHeightFalloff=0.8`, `heightFogStartHeight=0`, `heightFogR/G/B` warm-pale as above.  
- Keep `heightFogTimecycleScale=1` (default-like) but note it adds `min(1/fogStart,0.001)` capped (`postfx_atmos.cpp:207-211`) — small.  
- **Do not** raise `kFogMax` or remove density scaling: that reintroduces the documented pale wash (heightfog report §3).

**Expected:** fogFracFar moves up modestly but capped at 0.15; horizon reads hazier, upper sky unchanged.

### Fix 4 (code, optional/minimal) — separate sky-horizon colour from ground fog
Current fog color blends skyBot/skyTop and desaturates/darkens (`postfx_atmos.cpp:239-259`), which makes horizon grey. For "blue→pale horizon gradient" feel, allow a warmer/brighter horizon tint path:
- **File:** `src/render/postfx_atmos.cpp:231-265`. Minimal: when using timecycle colour, bias toward `tc.skyBot` (horizon) with less darkening, or expose a `heightFogHorizonWarmth` config.  
- **Risk:** low/visual only; bounded by maxFog 0.15. Rollback: revert to current mix.  
- **Receipt:** `[HeightFog] ... colour=timecycle (...)` values shift warmer/brighter.

### Fix 5 (investigate, not a blind change) — clouds
- The 2730px/64x64 sprite is likely a normal large soft billboard (cloud puff/low cloud). Confirm by toggling `disableClouds=1` (visual A/B) and by checking `cloudAlpha`/cloud colour in timecycle for the active weather (vanilla path leaves these to game; alt path currently overrides sky/amb/dir/sun/fog/lowCloud RGB but **does not override** `cloudAlpha/fluffyCloud*` in `weather.cpp:247-360`).  
- If clouds are "absent" visually, likely low alpha/coverage for this weather/hour (vanilla data) or over-bright sky washing them out (Fix 1 helps).  
- **Do not** scale cloud sprites in code without evidence; risk of popping/misalignment.

## 4) Interaction with intro-flash fix (must not regress)

- **Do not touch** cutscene gate or pinned values: `PostFxCutsceneActive()` / `PostFxCutsceneGateUpdate()` (`src/render/postfx_state.cpp:42-97`), the cutscene early-return/hold in `DrawHeightFog` (`postfx_atmos.cpp:182-195`), the cutscene exposure pin / grade pin / CF tint slew (`postfx_colourfilter_modern.cpp:300-367, 440-461, 520-561`), `IsGameInMenuOrPaused()` semantics (`postfx_state.cpp:107-124`), or radiosity/SSAO cutscene gating.  
- Proposed Fix 1/2a/3 are INI/data only — they affect global config values but the cutscene-pinned branches still override/pin where designed (exposure forced to `baseExposure` in cutscene, grade pinned constants in cutscene, fog skipped in cutscene). **Caveat:** `ivGamma`/`ivExposure` are global config reads; verify on an intro run that cutscene brightness does not jump/flicker. If gamma affects it, accept only if stable (no per-frame flicker) and matches intro-flash acceptance.
- **No per-frame histogram trim / no sceneLuma heuristic reintroduction** (explicitly removed per intro-flash report §3). Keep `tonemapAutoExposure=0`.
- **Acceptance greps (gameplay, post-change):** `[WxHour]` shows larger skyTop/skyBot delta (if Fix 2 applied); `[HeightFog]` shows new density/colour; `[Tonemap] VAL exp=` stable frame-to-frame (no oscillation, `dbglog_throttle`), no `cutscene clip trim` lines exist. Intro greps from intro-flash report remain valid (`[CutsceneGate]`, pinned exp, no DrawHeightFog during hold).

## 5) Minimal validation plan (when build/run allowed)

1. Apply Fix 1 INI only; capture same day/weather/time window; compare sky gradient and ground brightness vs refs.  
2. If sky still flat: apply Fix 2a (or 2b behind key); confirm `[WxHour]` top/bot delta > ~30 on blue channel and visible horizon separation.  
3. Check night/dusk/rain/weather transitions (slot 5/6/7, weather change) for over-blue or blown horizons.  
4. Run intro cutscene once: confirm intro-flash greps still pass and no exposure/grade flicker returns.  
5. Rollback order: 2b → 2a → Fix 1 values.

## 6) Files/lines referenced

- `src/core/weather.cpp:87-105, 175-275, 277-370` — vanilla early-return (no sky override) vs alt-timecyc skyTop/skyBot/amb/dir/sun writes; `Weather_LogHour`.
- `src/core/weather_timecyc.cpp:79-235` — `ParseTimecycFile` fail-closed; `InterpTimecycEntry` clamps.
- `src/core/weather_internal.h:47-97` — `TimecycEntry` skyTop/skyBot fields, data tables.
- `src/core/weather_dir.cpp:70-148` — Dir-column restore on vanilla path (does not touch sky).
- `src/render/postfx_atmos.cpp:166-275, 300-407, 520` — HeightFog: analytic, maxFog 0.15, density*0.05, timecycle-neutral fog colour, sky falloff, receipt.
- `src/render/postfx_colourfilter_modern.cpp:141-236, 300-367, 420-560` — pass1 tint/brightness, cutscene exposure/grade pins (intro-flash), tonemap exposure/grade derivation.
- `src/render/env_capture.cpp:1112-1153` / `src/render/env_shared.h:58` — sky rendered by `CClouds::RenderSkyPolys` (vanilla).
- `docs/reports/heightfog-mosaic-fix.md` — why fog is capped/analytic (do not reintroduce depth wash).
- `docs/reports/intro-flash-exec-postfx.md` — cutscene-sticky gate / pinned policy (must preserve).

**Conclusion:** the flat saturated cyan sky is primarily **vanilla timecycle skyTop≈skyBot (77,154,229 vs 59,152,222, slot 3→4) passing through untouched because `altTimecycEnable=0`**, with **too-weak/neutral analytic HeightFog (0.00018, max 0.15, grey 0.52/0.52/0.50)** unable to add horizon gradient, and **gamma-lift (ivGamma=0.78) + slight exposure (1.04)** washing the result. Minimal safe path is Fix 1 (gamma/exposure/fog colour+density) + Fix 2a/2b for actual sky separation; none require touching intro-flash cutscene gates.

---
Fix type: analysis | Duration: ~25m (read-only) | Files: docs/reports/sky-contrast-final-plan.md
