# Exposure–timecycle alignment (dusk blowout + auto-darken tunnels-only)

## Verdict (root cause, proven by log)

**The blowout was a 2-frame interior→exterior transition spike captured by peak-hold and never released.** It is NOT the brightness slider, NOT baseExposure 0.52, NOT tonemap/fog math.

Evidence (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session 11:2x, in-game dusk ~20:0x, `tonemapAutoExposure=0`):

| real time | receipt | meaning |
|---|---|---|
| 11:35:56 | `ease exp=0.442 tgt=0.442 sm=0.442 dark=1 luma=0.000 int=1.00 base=0.498 sExp=1.000 pk=0.442 clamp=0` | inside interior: correct |
| 11:36:06 | `ease exp=0.442 tgt=0.475 sm=0.442 dark=1 luma=0.000 int=0.87 ... sExp=1.064 pk=0.475` | exiting, blend easing, luma still slewed to 0 |
| 11:36:32 | `ease exp=2.000 tgt=0.244 sm=2.000 dark=0 rate=0.0/s band=+-15% luma=0.525 int=0.00 shl=0.00 garage=1.000 base=0.498 sExp=0.552 pk=1.920 clamp=0` | outside, raw target is correct (0.244) but **sm/exp stuck at 2.0**, pk=1.92 |
| 11:36:58 | `exp=1.891 tgt=0.150 sm=1.891 ... base=0.000 sExp=0.554 pk=1.609 clamp=0` | slider moved to MIN (base=0, tgt floored to 0.15) — **still blown out** because sm is stuck |
| 11:39:35 | `exp=0.256 tgt=0.150 sm=0.256 ... base=0.000 pk=0.218` | crawls down over ~3 minutes |

This proves: at min brightness the target is 0.150 (floor) but the eased value remains 2.0. "Something multiplying too much somewhere" = a transient 2.0 target captured by the eye-adaptation state.

## Root cause (file:line)

File: `src/render/postfx_colourfilter_modern.cpp`.

1. **Night-floor spike during interior→exterior transition** (around the night-floor block, formerly `allowNightFloor = sceneLumaValid && !isInterior && !isCutscene;`): on exit the raw `isInterior` flips false immediately, but `interiorBlend` is still easing (150ms dwell + 3/s ramp) and `sceneLuma` is slewing up from 0 at 8/s (`s_eyeLumaSm`). For ~2-4 frames `sceneLuma` is 0.05-0.25 (transiently low) while `sceneExposureExt` is 1.5 and `interiorBlend` still exposes it: `exposure = base(0.498)*carcols(~0.89)*sun(~0.96)*1.0*sceneExposure(~1.0..1.35) = 0.43-0.57`. Then night floor fires (`nightFactor` 0.66-1.0 because luma is transiently low, `isInterior` already false) and lifts to `0.57 + (2.0-0.57)*0.96 = 1.95`. Real dusk luma is 0.525 => nightFactor is 0, so the real target is 0.244 — the 2.0 only existed during the slew transient.
2. **Peak-hold captured the spike** (eye-adaptation block): `s_eyePeak` took 1.95 instantly, held 100% for `kEyePeakHoldMs=3000`, then decayed at 0.8/s. The band was measured against the PEAK (`bandHi = 1.6 * effTgt` where `effTgt==s_eyePeak`) so the 60/160% "waterproof" bound was relative to the spurious peak (ceiling 3.07) — never engaged (`clamp=0`).
3. **Deadband stair-step made recovery minutes-long**: as peak decayed, `sm` (2.0) stayed within the ±15% deadband relative to the decaying peak until ratio hit -15%, then eased a step, then held again. Log shows 2.0→0.256 over ~3 minutes. This is the "keeps getting darker" the user reported.
4. **Dark-zone latch used scene luma** (`sceneLuma < 0.08` enter): at rainy night open road luma is ~0.05-0.15, so the latch armed on normal gameplay, selecting slow-dark rate / garage dampen on open roads ("auto-darken randomly in middle of road").

## Fix (one upstream fix set)

### A. Transition guard on night floor (kills the spike source)
`allowNightFloor` now requires `interiorBlend < 0.5f` in addition to `sceneLumaValid && !isInterior && !isCutscene` (`postfx_colourfilter_modern.cpp`, night-floor block). By the time interiorBlend drops below 0.5 the luma slew (8/s) and the sceneExposure blend have settled, so the transient low-luma window can no longer arm the 2.0 night-floor target. A real dark exterior (blend 0, luma 0.1, night) is unaffected.

### B. Eye adaptation bounded to RAW timecycle target (kills overshoot/slow drift)
`postfx_colourfilter_modern.cpp`, eye-adaptation block:
- `effTgt = tgtExp` (chase the raw timecycle-derived target directly). Removed the peak-hold-above-raw behavior that captured spikes.
- `rawCeil/rawFloor = tgtExp * 1.6 / 0.6` (clamped to abs [0.15,8.0]) — the band is measured against the **raw** target (the comment's original promise), not the peak. This is the "bound effTgt to timecycle-derived ceiling" guard.
- `kEyePeakHoldMs = 250` (was 3000) kept only as a field/compat value; peak is synced to bounded tgt for receipt. No 3s hold.
- Deadband bypass when `sm` is already outside the raw band (`outsideBand`) so an overshoot recovers immediately instead of stair-stepping for minutes.
- Rate: brightening/overshoot recovery/bright-scene darkening = 9.0/s instant; darkening = 0.8/s ONLY in dark latch (tunnels/interiors). Settles to correct value in ~2-3s (0.8/s, 90% in 2.9s) in dark zones, instantly on open road.

### C. Auto-darken: tunnels-only gate
Dark latch (`s_eyeDark`) enter/exit is now explicit zone detection only:
- enter: `interiorBlend >= 0.5f || shelterBlend >= 0.5f`
- exit:  `interiorBlend < 0.2f  && shelterBlend < 0.2f`
- **no `sceneLuma` trigger** (removed `< 0.08 / > 0.14` luma hysteresis). Rationale: rainy night open road luma 0.05-0.15 would arm the latch for the whole night. Open road is not interior and not sheltered, so it never qualifies. Tunnels/garages are `CCullZones::PlayerNoRain()` (shelter) or interiors.
- `garageDampen` remains gated by `s_eyeDark ? shelterBlend : 0` (dwelled/eased shelter), so real tunnels/garages darken; 1-frame PlayerNoRain flicker cannot arm (dwell 150ms on the blend).

## Exposure target vs timecycle (alignment math)

Dusk sample (log 11:36:32, real dusk luma 0.525): `sceneExposureExt = clamp(1/(sceneExpMin + sceneLuma*2.5), 0.5, 1.5) = clamp(1/(0.5+1.3125),...) = 0.552`. `tgt = kGtaTunedBaseExposure(0.52) * brightnessFactor(0.958 mid) * carcolsAdapt(~0.89) * sunDampen(~0.96) * garageDampen(1.0) * sceneExposure(0.552) = ~0.244`. Night floor does NOT apply (nightFactor=0 because luma 0.525 >= 0.30). So the timecycle-aligned target is **0.244** at mid, **0.150** at min (floor) — both correct, not blown out.

`kGtaTunedBaseExposure 0.52` (vs old 0.30) is **not** the blowout cause: 0.52*... = 0.244 (correct) vs 0.30*... = 0.141 (would floor-pin noon, the §12 bug it fixed). Identity-at-mid contract preserved (`0.52 * prefs/256`). Min-brightness floor still resolves to 0.15 as before.

No double-application found: `baseExposure` enters the product once; `sceneExposure` multiplies once (and is dropped when `autoExposureOn`); night floor is additive-toward-2.0 gated (now also by `interiorBlend < 0.5`). Fog/atmos/grade are separate stages (no exposure multiply).

## Receipts to expect

- Normal open road (day/night/rain): `[EyeAdapt] ease ... dark=0 rate=0.0/s ... clamp=0` with `exp == tgt == sm` (or within 15% deadband), `pk == tgt`. No slow-dark, no drift.
- Interior/tunnel entry: `dark=1`, rate goes to 0.8/s on darkening, `exp` eases to `tgt` in ~2-3s. On exit/brightening `rate=9.0/s` (instant return).
- Exit interior to dusk (the repro): `tgt` stays ~0.24 (mid) / 0.15 (min), `sm` follows within 1.6x band, `clamp=0` (or 1 briefly then clears), `pk` == tgt. **No 2.0 spike, no minutes-long crawl.**
- `[Tonemap] VAL` / `[Contrast]` / `[Sat]` receipts unchanged in format.

## [Sat]/contrast non-regression

No HLSL changed; no PostGrade/tonemap constants changed. The hue-preserving PostGrade branch, `kChromaSaturation`/c9.z upload, `[Sat]` receipt, and the contrast `amt`/range path are untouched (only the CPU-side exposure target/ease in `postfx_colourfilter_modern.cpp` changed). `tonemapOperator=2` (ACES 2.0), identity-at-mid, cutscene pin, legacyFaithful, `tonemapAutoExposure=0` unchanged.

## Validation

- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (`All shaders valid`).
- `cl /Zs` (VS2022 Enterprise x86, project include set, `/std:c++17 /EHsc`) on `src/render/postfx_colourfilter_modern.cpp` → **EXIT=0**, only pre-existing `skygfx.h(2) C4005 _CRT_SECURE_NO_WARNINGS` macro redefinition.
- No build, no taskkill, no INI/GTA writes. Game may be run
ning (read-only log).

Fix type: exposure-timecycle alignment | Auto-darken: tunnels-only gate | Duration: ~1 session | Files: src/render/postfx_colourfilter_modern.cpp, docs/reports/exposure-timecycle-align.md

---

## 5am over-dark + contrast/saturation invariance

New evidence @422@ (05:48 / 05:52 dawn street): *"5 in morning is so close to perfect if it
wasnt so dark and when it over darkens it looks really fucked up, white peaks, dark tones and
contrast of scene should never be lost with the eyeadaptation it loses all contrast and
saturation when it does it"*.

### Log evidence — what is (and is NOT) darkening at 05:00-06:00

Session `skygfx_dbg.log` = **run 2027-01-01 11:33:21 pid=6196**, i.e. the ASI built **11:22**,
which PREDATES every edit in this lane (source mtime 11:50) — so this log is the **pre-fix**
build and is a clean measurement of the defect.

`[EyeAdapt] ease` at game-hour 4-5 (real 11:49:32-11:56:49), every sample:

```
exp=0.185 tgt=0.183..0.185 sm=0.185 dark=0 rate=0.0/s luma=0.548..0.553
int=0.00 shl=0.00 garage=1.000 base=0.388 sExp=0.531..0.537 pk=0.184..0.187 clamp=0
```

`[Tonemap] VAL` at hour 5: `exp=0.185 toe=0.550 ct=1.13 br=0.000 lift=0.024 curve=0.37 night=0.00 nfloor=0.00`
`[Tonemap] TC` at hour 5: `sceneLuma=0.553 amb=(0.062,0.053,0.028) dir=(1.000,1.000,1.000) hour=5`

Candidate elimination (all four the directive listed):

| candidate | verdict | proof |
|---|---|---|
| nightFloor still allowed at dawn | **NO — it never runs** | `night=0.00 nfloor=0.00` in `[Tonemap] VAL`; `nightFactor=0` because `sceneLuma 0.553 >= 0.30`. The `interiorBlend < 0.5` gate (`:1236`) is a superset guard, not the cause. |
| eye-adapt sm / night terms engaging | **NO — eye is idle** | `dark=0 rate=0.0/s exp==sm==tgt pk==tgt clamp=0`, `garage=1.000` on every 5am sample. The ease contributes exactly 0. |
| dark-latch holding past dawn | **NO** | `dark=0` at hours 4/5/6/7 (open road, latch never arms — see tunnels-only gate `:883`). |
| colorcycle bucket 7 (22->24) easing | **NO** | `postfx_colorcycle.cpp:77` `timecycleHours[]={0,5,6,7,12,19,20,22,24}`; the ease-out `curHourSel>=5 && <=7` (`:108`) covers buckets **19->20 / 20->22 / 22->24** (evening), NOT 5am. The 5am endpoint is parity-pinned (05:00 unchanged) and it is a pre-tonemap **tint**, not an exposure term. |

So at 05:00-06:00 the applied exposure **equals** the timecycle target and no adaptation layer
is active. The over-darkening is therefore **not** an exposure/adaptation event — it is the
**grade** (below), and that is also what destroys contrast/saturation/white points.

### Root cause (file:line)

`src/render/postfx_colourfilter_modern.cpp`

**1. `sceneLuma` is a near-constant outdoors, so every darkness gate reads "full midday".**
`sceneLuma = tcAmbientLuma + tcDirLuma * 0.5` (`:744`, Dir read at `:727-731`), and the timecyc
**`Dir` column is `255 255 255` in every hour slot** of `data/timecyc.dat` (Midnight / 5AM / 6AM /
7AM / Midday all `255 255 255`), so `tcDirLuma = 1.0` and the term is a constant `+0.5`.
Log proof across the whole day:

| hour | 3 | 4 | 5 | 6 | 7 | 9 | 10 | 12 | 13 | 14 | 20 | 21 | 22 | 23 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| sceneLuma | .596 | .548 | .553 | .551 | .515 | .507 | .524 | .526 | .512 | .541 | .553 | .509 | .515 | .524 |

Only interiors (game zeroes amb+dir) read `0.000`. Consequences, all at `:766`+ / `:900+`:
`sceneExposureExt = clamp(1/(0.5+luma*2.5),0.5,1.5)` stays pinned at its **day** value 0.531
(its intended dark-scene lift to 1.5 never fires), `nightFactor = 0` (night floor dead outdoors),
`toeStrength` clamps at 0.550, `gradeCurve = 0.37`.

**2. The day-only range stretch therefore runs at `amt = 1.0` on a dim dawn frame — this is the
crush that produces all four reported symptoms.** `shaders/include/Tonemap.hlsli:383-385,399`:
`rangeAmt = saturate((sceneLuma-0.28)/0.18)` then `l = (l - 0.05*amt) * (1 + 0.45*amt)`.

Working an actual 5am pixel through the shipped chain (exposure 0.185, `OpAces20` Bright fit,
`LinearToSRGB`, then the stretch):

| display before stretch | after `(l-0.05)*1.45` | symptom |
|---|---|---|
| 0.000-0.049 | **0.000** (clamped) | **dark tones lost** — the whole shadow cluster collapses to one value |
| 0.05 | 0.000 | shadow end crushed to black |
| 0.12 | 0.102 | midtones flattened downward |
| 0.20 / 0.40 | 0.218 / 0.508 | lifted, but with the bottom removed => less separation |
| >= 0.72 | **1.000** (clipped) | **white peaks** — speculars/emissives clip |
| saturated dark pixel | `c * (l/lin)` with `l -> 0` | **saturation lost** (hue-preserving rescale drives chroma to 0) |

That is the whole @422@ symptom list from one term, and its gate is broken by cause 1.

**3. The grade is not exposure-invariant (the directive's stated defect).** Exposure is applied
**before** the curve — `TonemapLUT.hlsl:397 c *= exposure` then `ApplyOperator` then
`PostGrade(...)` at `:406`. So when the frame gets dimmer the display values fall, while the
grade's intensity (`adaptive`) and its fixed black point (`0.05`) are computed from `sceneLuma`,
which does not move with exposure. A fixed 0.05 subtracted from a darker image removes a
proportionally larger slice => contrast/saturation/white points are lost exactly when exposure
drops. The gate was *supposed* to express this ("day-only", window 0.28..0.46, `amt = 0` at
night — `saturation-parity.md` "amt = 0 below sceneLuma 0.28") but cause 1 pins it at 1.0.

### The fix — grade-domain luma (one upstream change)

`postfx_colourfilter_modern.cpp:766-823` (new block), consumed at `:1459`, `:1482`, `:1523`,
`:1616`, `:1443`.

`gradeLuma` = the raw `sceneLuma` scaled by a **real daylight signal** — the timecycle **sky**
luma, using the same law the atmos lane already runs (`postfx_atmos.cpp:307-308`:
`skyLuma = 0.5*(topL+botL)`, `night = (0.20 - skyLuma)/0.20`):

```cpp
skyDaylight = saturate( skyLuma / 0.20f );                    // 1.0 for any sky >= 0.20
if(skyDaylight < 1.0f && sceneLuma > 0.28f)                   // kTonemapRangeLo
    gradeLuma = 0.28f + (sceneLuma - 0.28f) * skyDaylight;    // pull to the window floor
```

* **Bright day** (`skyLuma >= 0.20`, e.g. EXTRASUNNY midday skyTop 68,117,210 + skyBot
  36,117,199 -> 0.422): `skyDaylight == 1.0` -> the branch is **not taken** -> `gradeLuma`
  is **bit-identical** to `sceneLuma`. Noon, identity-at-mid, and every existing receipt value
  are unchanged.
* **Dark sky** (5am `skyTop 0 20 20` + `skyBot 0 31 32` -> 0.056 -> `day = 0.28`; midnight
  -> `day = 0.29`): `gradeLuma` falls to the window floor `0.28` -> shader
  `rangeAmt = saturate((0.28-0.28)/0.18) = 0` -> the stretch collapses to `l * 1.0`, the
  documented night/dawn baseline. **No crush, no white-peak clip, no chroma-to-zero.**
* **Partial sky** (dawn/dusk between): `gradeLuma` interpolates inside the window, so `amt`
  ramps 0 -> 1 smoothly instead of snapping.
* `adaptive = saturate((0.28-0.04)/0.26) = 0.92` at full dark (was 1.00) — an 8 % change to the
  gentle lift/contrast/curve terms only; the crusher (`rangeAmt`) is the one that goes to 0.

**What deliberately does NOT move** (invariance contract, `:766-805` comment): `exposure`,
`nightFactor`, `toeStrength`, `gradeContrast/Brightness/Lift/Curve`, `sceneExposure`,
`garageDampen` and the dark-zone latch all keep the **raw** `sceneLuma`. Only `c5.z`
(`:1616`) and the two amt mirrors move. Therefore:

* brightness contract / identity-at-mid (`kGtaTunedBaseExposure 0.52`) — unchanged;
* night look — unchanged in exposure; only the *documented* `amt = 0` night baseline is
  restored (night currently runs `amt = 1.0`, which is the defect);
* cutscene pin (`:1459` also zeroes `gradeLuma` with `sceneLuma`) — unchanged;
* `legacyFaithful` (`postfx_lf()` returns above every edit) — untouched;
* `tonemapAutoExposure=0` — untouched; no HLSL edited.

**Ruled out / not changed:** `kGtaTunedBaseExposure 0.52` (5am exposure is 0.185 at *any* base
because `sceneExposure` is the constant 0.531 — the base only scales it, and §12's noon floor-pin
fix depends on 0.52); a dawn-only *brightness* lift is **not derivable** from this timecycle —
5am (`skyTop 0 20 20`, amb luma 0.053) and midnight (`skyTop 0 23 24`, amb luma 0.024) are
near-identical, so any sky-luma lift would also fire at night and wash out the rain-night sky the
user explicitly wants to keep. Flagged as a follow-up knob, not guessed here.

### Receipts to expect (formats preserved, fields appended)

* `[EyeAdapt] ease exp=... tgt=... sm=... dark=... rate=.../s band=+-X% luma=... int=... shl=... garage=... base=... sExp=... pk=... clamp=... **amt=... sat=... day=...**` (throttled 2 s, `:1434-1444`)
  - `exp` vs `tgt` = applied vs target exposure (both already present, now read alongside amt);
  - `amt` = the effective contrast amplitude the shader runs this frame;
  - `sat` = `kChromaSaturation` (c9.z, 1.00 neutral);
  - `day` = the daylight gate (1.00 at noon, ~0.28 at 5am).
  - **Proof shape:** as `exp` eases, `amt`/`sat` must stay put — at 5am expect
    `exp=0.185 ... amt=0.00 sat=1.00 day=0.28`; at noon `exp=0.185 ... amt=1.00 sat=1.00 day=1.00`.
* `[Contrast] range amt=... bp=... gain=... window=[0.28..0.46] lift=... ct=... sceneLuma=... **eff=... day=...**`
  (`:1477-1487`) — `amt/bp/gain` now mirror the shader exactly; `sceneLuma=` keeps the raw
  timecycle signal, `eff=` is the uploaded grade-domain value. At 5am: `amt=0.00 bp=0.000
  gain=1.000 ... sceneLuma=0.553 eff=0.280 day=0.28`.
* `[Sat] hue=1 sat=1.00 ct=... dither=1 amt=... sceneLuma=... op=2 **eff=... day=...**` (`:1517-1527`) —
  non-regression proof: `sat` stays `1.00` and `amt` drops to 0.00 on a dark sky instead of
  crushing chroma.
* Unchanged: `[Tonemap] VAL`, `[Tonemap] TC`, `[EyeAdapt] mode=...`, `[Sat]`/`[Contrast]` tag
  text and field order (append-only).

### [Sat]/contrast non-regression

No HLSL touched (`--check-shaders` **113 passed, 0 failed**, `All shaders valid`). The
hue-preserving `PostGrade` branch, `kChromaSaturation`/c9.z upload, `FilmicGrading`,
`PivotCurve`, `TONEMAP_OUTPUT_DITHER`, `tonemapOperator=2`, cutscene grade pins
(`:1457-1465`) and `legacyFaithful` are all untouched. The only behavioural delta is
`rangeAmt` on a **dark sky**, which is the documented (`amt = 0` at night) baseline being
restored — day values are bit-identical.

### Validation

| Check | Command | Result |
|---|---|---|
| Syntax, edited `.cpp` | `%TEMP%\opencode\zs_cf.bat` (VS2022 Enterprise x86 `vcvars32`, `cl /nologo /Zs /std:c++17 /EHsc /DNDEBUG`, vcxproj include set) | **EXIT=0**, only pre-existing `src\skygfx.h(2) C4005 _CRT_SECURE_NO_WARNINGS` |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — `All shaders valid` |

No build, no taskkill, no INI/GTA write. `postfx_luminance.cpp` and the Tonemap HLSL were read
but not modified (no delta needed: CE auto rates are `tonemapAutoExposure=1`-only and the crush
lives entirely in the CPU-side gate).

Fix type: exposure contrast/sat invariance + dawn gate | Duration: ~1 session | Files: src/render/postfx_colourfilter_modern.cpp, docs/reports/exposure-timecycle-align.md
