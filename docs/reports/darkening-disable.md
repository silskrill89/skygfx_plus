# darkening-disable — kill all scene-luminance-driven darkening/flicker in general gameplay

Date: 2027-01-01 · lane: URGENT fix · game was RUNNING (no build / deploy / taskkill)

User directive (@575@): *"lot of random flickering when driving around los santos, whatever is darkening stuff, turn it off completely and clean out that code for now cause its mega broken"*.
The earlier eye-adaptation design (@637@) is **superseded for now** — killed, not tuned. Design kept in the code behind one kill switch + documented here for a possible future re-enable.

Files touched:
- `src/render/postfx_luminance.cpp` (kill-switch definition + guards)
- `src/render/postfx_colourfilter_modern.cpp` (all call sites gated + receipts)
- `shaders/include/Tonemap.hlsli` (levels-stretch kill define)
- `src/core/menu_settings.cpp` (two note rows flipped to `[DISABLED - killed]`)

---

## 1. Live-log evidence (what was flapping while driving)

Source: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` — run `[SESSION] === skygfx run 2027-01-01 14:08:38 pid=7124`, user driving around Los Santos 14:09:24 → 14:12:41.

### 1.1 Zone detection + dwell/ease flapping shelter ↔ exterior while driving
`CCullZones::PlayerNoRain()` (tunnels / awnings / garage mouths) toggled repeatedly inside 57 s of
normal driving; every toggle started a dwell + dt-normalized ramp (`cfZoneEase`), logged as:
```
[14:10:23.252] [EyeAdapt] mode=shelter int=0 shl=1 intBlend=0.000 shlBlend=0.000 sceneExp=0.551 ext=0.551 intClamp=0.551 garage=1.000 exp=0.190 settled=1
[14:10:23.507] [EyeAdapt] mode=shelter int=0 shl=1 intBlend=0.000 shlBlend=0.018 sceneExp=0.551 ext=0.551 intClamp=0.551 garage=1.000 exp=0.190 settled=0
[14:10:24.479] [EyeAdapt] mode=exterior int=0 shl=0 intBlend=0.000 shlBlend=0.137 sceneExp=0.551 ext=0.551 intClamp=0.551 garage=1.000 exp=0.190 settled=0
[14:10:26.053] [EyeAdapt] ease exp=0.191 tgt=0.191 sm=0.191 dark=0 rate=0.0/s band=+-15% luma=0.526 int=0.00 shl=0.13 garage=1.000 base=0.388 sExp=0.551 pk=0.191 clamp=0 amt=1.00 sat=1.00 day=1.00
[14:10:36.363] [EyeAdapt] mode=shelter int=0 shl=1 intBlend=0.000 shlBlend=0.030 sceneExp=0.549 ext=0.549 intClamp=0.549 garage=1.000 exp=0.188 settled=0
[14:10:36.867] [EyeAdapt] mode=exterior int=0 shl=0 intBlend=0.000 shlBlend=0.080 sceneExp=0.549 ext=0.549 intClamp=0.549 garage=1.000 exp=0.190 settled=0
[14:11:10.230] [EyeAdapt] mode=shelter int=0 shl=1 intBlend=0.000 shlBlend=0.000 sceneExp=0.541 ext=0.541 intClamp=0.541 garage=1.000 exp=0.185 settled=1
[14:11:11.004] [EyeAdapt] mode=exterior int=0 shl=0 intBlend=0.000 shlBlend=0.089 sceneExp=0.541 ext=0.541 intClamp=0.541 garage=1.000 exp=0.186 settled=0
[14:11:11.429] [EyeAdapt] mode=shelter int=0 shl=1 intBlend=0.000 shlBlend=0.099 sceneExp=0.541 ext=0.541 intClamp=0.541 garage=1.000 exp=0.186 settled=0
[14:11:13.442] [EyeAdapt] mode=exterior int=0 shl=0 intBlend=0.000 shlBlend=0.310 sceneExp=0.541 ext=0.541 intClamp=0.541 garage=1.000 exp=0.185 settled=0
```
(12 mode changes between 14:10:23 and 14:11:20; `shlBlend` ramped 0.00 → 0.31 → 0.00 repeatedly.)
In this session the dark-zone latch (`s_eyeDark`, arms only at shlBlend ≥ 0.5) never armed
(`garage=1.000` on every line), but a longer pass under an awning/tunnel would arm it and apply the
**0.65x garageDampen = −35 % darkening** with a 2.9 s slow recovery — same mechanism, in doubt → killed.

### 1.2 Contrast levels-stretch `amt` snapping 0 → 1 (global brightness/contrast step)
At the garage exit the scene-luma-driven amplitude walked **10 buckets in 364 ms** and then stayed at 1.0:
```
[14:09:24.288] [Contrast] range amt=0.00 bp=0.000 gain=1.000 window=[0.28..0.46] lift=0.010 ct=1.15 sceneLuma=0.000 eff=0.000 day=1.00
[14:09:32.339] [Contrast] range amt=0.15 bp=0.007 gain=1.067 window=[0.28..0.46] lift=0.026 ct=1.10 sceneLuma=0.307 eff=0.307 day=1.00
[14:09:32.369] [Contrast] range amt=0.22 bp=0.011 gain=1.101 ...
[14:09:32.422] [Contrast] range amt=0.29 bp=0.014 gain=1.130 ...
[14:09:32.450] [Contrast] range amt=0.40 bp=0.020 gain=1.182 ...
[14:09:32.477] [Contrast] range amt=0.47 bp=0.023 gain=1.211 ...
[14:09:32.529] [Contrast] range amt=0.59 bp=0.030 gain=1.266 ...
[14:09:32.588] [Contrast] range amt=0.71 bp=0.036 gain=1.320 ...
[14:09:32.620] [Contrast] range amt=0.78 bp=0.039 gain=1.349 ...
[14:09:32.667] [Contrast] range amt=0.90 bp=0.045 gain=1.406 ...
[14:09:32.703] [Contrast] range amt=0.98 bp=0.049 gain=1.440 window=[0.28..0.46] lift=0.026 ct=1.10 sceneLuma=0.456 eff=0.456 day=1.00
```
The shader applies `(c − 0.05·amt)·(1 + 0.45·amt)` to every pixel (PostGrade, `Tonemap.hlsli:414/460`):
amt 0→1 subtracts 5 % sRGB from every channel (crushing all sub‑0.05 pixels to black) and multiplies
the rest by 1.45. Any zone/timecycle/weather luma crossing of the 0.28..0.46 window = a whole-frame
brightness/contrast step = the "random darkening/flicker" while driving.

### 1.3 Exposure spike at garage exit driven by sceneLuma (night floor, PROTECTED — see §2.6)
```
[14:09:24.288] [EyeAdapt] mode=interior ... sceneExp=1.000 ... exp=0.344 settled=1
[14:09:29.391] [EyeAdapt] mode=exterior ... intBlend=1.000 ... exp=0.348 settled=1
[14:09:31.583] [Tonemap] night floor clamp: exp 0.523 -> 2.000 (floor 2.000 nightF 1.00 auto=0 sceneLuma=0.013 interior=0 cutscene=0 intBlend=0.00)
[14:09:34.345] [EyeAdapt] ease exp=0.191 tgt=0.191 sm=0.191 ...
```
(interior→street: exposure 0.344 → 0.191 exterior level, with a 1-frame night-floor spike to 2.0 while
the timecycle still reported interior-zero luma.) The night floor is explicitly protected by the lane
requirements (§3) and was NOT changed — flagged in §2.6 as the only remaining scene-luma exposure
modulation.

### 1.4 Evidence addendum (later same day) — the darkening is VIEW/POSITION-dependent
User @590@: *"what happens now when you move form very few angel s thatr are cvorect"* + 23:22 screenshot
(same street/location as the 23:04 reference shot @588@/@589@ "how the scene should look with fixed
darking", but 23:22 is DRAMATICALLY darker overall). "Very few angles correct" = correct look only at a
few viewpoints/positions, whole scene dark everywhere else.

**Which killed path is camera/position dependent:** `CCullZones::PlayerNoRain()` — a **spatial**
cull-zone volume attribute evaluated at the player/camera position (tunnels, awnings, bridges, garages;
see `src/render/interior_shadows.cpp:354-361`: *"cull-zone NO_RAIN attribute (gta-reversed
CullZones.cpp:133), true under outdoor shelter (bridges, awnings, tunnels)"*). As the car moves through
Los Santos the flag toggles with **position**, exactly matching "only a few angles are correct". In the
deployed 14:04 build it fed (a) the `cfZoneEase` dwell/ease ramp, (b) the `s_eyeDark` dark-zone latch
(arms at `shelterBlend ≥ 0.5`: 150 ms dwell + ~0.4 s ramp), (c) `garageDampen = 0.65` = a **uniform
35 % exposure cut applied to the WHOLE tonemapped frame** (`exposure = baseExposure·carcols·sunDampen·
garageDampen·sceneExposure`), (d) the eye-ease slow dark rate 0.8/s (2.9 s to 90 %) that *holds* the
darkened level after leaving the volume, and (e) the 0.5/s down-slew of `sceneLuma`. Net: correct only
while the latch has never armed ("very few angles"); 35 % darker everywhere the volume was entered, with
a delayed recovery — a hysteresis-state look, not a static time-of-day one (which is why the 23:04 spot
was right and 23:22 at the same street was dark).
Live log (first session, 14:08 run): 6 `mode=shelter` entries in 57 s of driving, §1.1 lines above; a
prior session recorded the full magnitude of the same path — `[EyeAdapt] mode=shelter … shlBlend=1.000
garage=0.650 exp=0.181` vs `0.277` before/after (35 % dip for ~2.5 s; quoted in
`docs/reports/aces20-official-alignment.md:329-330`).
**Second killed candidate that is also view-dependent:** frame-adaptive exposure (`RunFrameExposure`,
measured frame luminance = whatever is in view → camera-turn dependent). The shipped INI has
`tonemapAutoExposure=0` (`[Tonemap-L1] auto=0` on every line) so it was not the deployed trigger, but it
is now hard-killed as well (§2 row 5).

### 1.5 Not flapping (checked, untouched)
- `sunDampen` constant 0.920/0.900, `carcolsAdapt` 0.965, `baseExposure` 0.388 (slider 191) — no flap.
- `sceneExposure` (timecyc reciprocal) slow drift only: 0.555 → 0.528 over 3 min.
- `tonemapAutoExposure` is 0 in config (`auto=0` on every `[Tonemap-L1]`), the measure/adapt family was
  not running in this session — killed anyway (doubt → kill).

---

## 2. Paths killed / disabled / neutralised

Single switch: **`kSceneAdaptKillSwitch`** (`src/render/postfx_luminance.cpp:58`, `extern const bool … = true;`)
declared `extern` in `postfx_colourfilter_modern.cpp:30`, plus its HLSL mirror **`kTonemapRangeKill 1`**
(`shaders/include/Tonemap.hlsli:352`). Because both are compile-time constants the disabled branches are
dead-stripped; nothing below can execute in the shipped code.

| # | Path | Location (after edit) | What it did | Why it caused random darkening/flicker |
|---|------|-----------------------|-------------|-----------------------------------------|
| 1 | Zone detection `CCullZones::PlayerNoRain()` + `cfZoneEase` dwell/ramp | `postfx_colourfilter_modern.cpp:924-939` | 150 ms dwell + 3/s exponential ramp between interior/exterior and open/sheltered | Flapped shelter↔exterior 12× in 57 s driving (§1.1); armed the dark latch and fed the 0.65× dampen |
| 2 | Dark-zone latch `s_eyeDark` + shelter dampen `garageDampen` (0.65×) | `postfx_colourfilter_modern.cpp:953-971` | 35 % exposure cut inside garages/tunnels | Direct darkening; latch armed by the flapping shelter flag |
| 3 | Asymmetric `sceneLuma` slew (8.0/s up, 0.5/s down) | `postfx_colourfilter_modern.cpp:811-829` | Slew-limited the timecycle luma feeding exposure/toe/curve/c5.z | Part of the eye-adapt design; slow-down/hard-up = asymmetric brightness response on luma steps |
| 4 | CPU eye-adapt ease state machine (deadband ±15 %, 9.0/s vs 0.8/s, peak/band/abs bounds) | `postfx_colourfilter_modern.cpp:1411-1543` | Held exposure up to 15 % off target; slow dark fade | Could hold/step exposure against the raw product; the design being killed |
| 5 | Frame-adaptive exposure (`autoExposureOn`, measure→adapt EMA) | `postfx_colourfilter_modern.cpp:680`, `postfx_luminance.cpp:460/526/562/602` (`HystereticAdaptSpeed`, `DtNormalizedAdaptSpeed`, `ComputeCEAdaptSpeeds`, `RunFrameExposure`) | 8×8 measure + 1×1 A/B EMA exposure from frame luminance | Frame-luminance-driven exposure family; off today (auto=0) but killed so it can never arm |
| 6 | Contrast levels-stretch `rangeAmt` modulation | `shaders/include/Tonemap.hlsli:399-405` (`#if kTonemapRangeKill` → `rangeAmt = 0.0`), CPU mirrors `postfx_colourfilter_modern.cpp:297, 1586, 1629` | amt 0→1: `(c−0.05)·1.45` on the whole frame | Snapped 0.00 → 0.98 in 364 ms at a garage exit (§1.2) = global brightness/contrast step |
| 7 | Menu note rows `eyeAdaptEase` / `tonemapRangeStretch` | `src/core/menu_settings.cpp:852-901` | Report-only `rN` rows describing the adapt/stretch | Flipped label to `[DISABLED - killed]` + prepended the disabled notice; original text kept for re-enable |
| 6b | `[Contrast]`/`[Sat]` amt mirrors | `postfx_colourfilter_modern.cpp:1586, 1629` | Printed effective amt | Now print `amt=0.00` (mirror of shader) + `killed=1` |
| 8 | Night-floor engagement (follow-up §2.6) | `postfx_colourfilter_modern.cpp` night-floor gate block + `allowNightFloor`/`effNight` | Floor blended exposure toward 2.0 whenever `sceneLuma < 0.30` | Fired in DAYTIME at a garage exit on a stale interior timecycle row (exp 0.523→2.000) — now gated to genuine night (hour buckets 22–05 × dark sky), pure function, deep-night anchor byte-identical |

### 2.6 NOT killed (protected by lane requirements) — night floor residual → FIXED in follow-up
- `sunDampen` (±8 % from `spriteBrightness`), `carcolsAdapt` (±5 % from env mult) and the timecycle
  reciprocal `sceneExposure` were checked against the live log: constant/slow, no flap (§1.5). Kept so
  the tuned noon exposure contract (`0.52 × 0.965 × 0.920 × 0.55 ≈ 0.19` at slider 191) is unchanged.

#### 2.6 addendum (follow-up, same day) — night floor gated to genuine night only

**Root cause of the 14:09:31.583 daytime spike** (`nightFactor` was keyed on `sceneLuma` ALONE):
```
[14:09:24.288] [SkyCheck] tcSky=(255,255,255) ...                      <- interior timecycle row: WHITE sky, amb=0 dir=0
[14:09:24.288] [Tonemap] TC sceneLuma=0.000 amb=(0.000,0.000,0.000) dir=(0.000,0.000,0.000) ... hour=19 ... interior=1
[14:09:29.391] [EyeAdapt] mode=exterior ... intBlend=1.000 ... exp=0.348
[14:09:31.583] [Tonemap] night floor clamp: exp 0.523 -> 2.000 (floor 2.000 nightF 1.00 auto=0 sceneLuma=0.013 interior=0 cutscene=0 intBlend=0.00)
[14:09:34.163] [Atmos] ... sky=(luma=0.54 night=0.00 ...) tc=(skyTop=180,150,83 ...)   <- bright DAY/dusk sky right after
```
On the interior→street exit the timecycle still reported the **interior row** (amb=0, dir=0 →
`sceneLuma = 0.013`) for ~2 s while outside was bright (sky luma 0.54, `night=0.00`, hour 19).
`nightFactor = 1 − saturate((sceneLuma−0.04)/0.26)` therefore hit **1.00**, `sceneLumaValid`
(>0.001) passed and the killed zone ease left `interiorBlend=0.00` → the floor blended exposure
0.523 → 2.000 for a frame (then the killed eye-ease's replacement, the raw product, dropped it to
0.191). Same class of random brightness jump while driving → fixed.

**Fix (permanent, `postfx_colourfilter_modern.cpp`, NOT under the kill switch — 2.6 gate is a
correctness fix; `kSceneAdaptKillSwitch` semantics unchanged):** the floor now requires a **genuine-
night engagement gate** `nightGate = hourGate × skyGate`, a **pure function of the game clock + the
timecycle sky** (no latch, no state; continuous smoothstep ramps) — `effNight = nightFactor × nightGate`
and `nightFloor = nightTarget × nightGate`:

| signal | source | value |
|---|---|---|
| `hourGate` | `CClock__ms_nGameClockHours/Minutes` (same bucket table as `postfx_colorcycle.cpp`: 0,5,6,7,12,19,20,22,24) | `[22..24) ∪ [0..5)` → **1.0**; 20:00–22:00 smoothstep 0→1 (dusk bucket); 05:00–06:00 smoothstep 1→0 (dawn bucket); 06:00–20:00 → **0** |
| `skyGate` | timecycle sky luma `skyL` (the atmos "sky the player sees" signal, same formula as the gradeLuma block / `postfx_atmos.cpp` skyLuma) | `skyL ≤ 0.20` (= atmos night-ramp end) → **1.0** (every night weather row); `skyL ≥ 0.40` (logged day exterior 0.54, white interior row 1.0) → **0**; smoothstep between |

**Why the 14:09 spike is impossible by construction:** at that frame `hour=19` → `hourGate = 0`
(19:00 is inside the day/sunset window, not a night bucket) AND the stale interior row is white
(`skyTop=255` → `skyL=1.0`) → `skyGate = 0`. Either one alone is 0; `nightGate = 0` → `allowNightFloor`
false, `effNight = 0`, `exposure` untouched (identity). The same holds for any daytime/dusk garage
exit (hour 06–20) and for a stale bright-sky row at any hour. A step at a real night boundary is
impossible too: 22:00 and 05:00 are smoothstep ramps of a pure function — no latch that can flip.

**Deep-night 00:00–05:00 byte-identity proof:**
1. In `[0..5)` `hourGate` is the literal `1.0f`; `skyGate` is the literal `1.0f` for any night sky
   row (`skyL ≤ 0.20`, and even the bright-interior guard only matters when `nightFactor > 0`).
2. `effNight = nightFactor × 1.0 = nightFactor` and `nightFloor = nightTarget × 1.0 = nightTarget`
   → the blend `exposure + (nightTarget − exposure)·nightFactor` is **the previous expression
   bit-for-bit**; `[Tonemap] VAL … night=%.2f nfloor=%.2f` prints the same values as today at deep
   night.
3. In practice deep-night exteriors never engaged the floor anyway: every exterior timecyc row has
   `dir=255` → `sceneLuma ≥ 0.50` → `nightFactor = 0` (prev log 18:47/18:48 hour 21/22:
   `sceneLuma=0.541/0.572`, `VAL night=0.00 nfloor=0.00`), and interiors/cutscenes are excluded by
   the existing guards — so the gate can only ever *remove* the stale-luma transients it exists to
   kill and never alters a genuine night steady state. (`nightGate` is a hard gate, not a re-tune; the
   night look — night ramp / adaptive scale / deep-night floor value — is unchanged.)

**Receipts extended (trailing fields only, existing formats kept):**
- `[DarkKill] … garage=%.3f nightFloor=engaged|inert nf=%.2f gate=%.2f hourGate=%.2f skyGate=%.2f killed=1` — throttled; proves the floor is `inert` in every daytime/garage frame (`hourGate=0.00` and/or `skyGate=0.00`, `nf` raw nightFactor shown for context).
- `[Tonemap] night floor SKIP: … intBlend=%.2f gate=%.2f hour=%.2f sky=%.2f (… or night gate inert (daytime/garage/bright sky))` and `[Tonemap] night floor clamp: … gate=%.2f hour=%.2f sky=%.2f` — appended fields; `nfloor=` in `[Tonemap] VAL` is now the **gated** floor (prints `0.00` = inert instead of the old always-2.00 target, e.g. interior rows).

### 2.7 View/angle-dependent darkening — code verification (follow-up)

Every factor that still enters the exposure / tonemap in the current code (post-kill), inspected for
camera/view/position dependence:

| factor in chain | source | view/angle/pos dependent? |
|---|---|---|
| `baseExposure` | `CMenuManager__m_PrefsBrightness` (in-game slider, read-only) | no |
| `carcolsAdapt` (0.95..1.05) | `CCustomCarEnvMapPipeline__m_EnvMapLightingMult` (0x8D12D0, timecycle-driven game global) | no camera term |
| `sunDampen` (1.00..0.92) | `tc.spriteBrightness` (timecycle row) | no — `pDirect` is read only for its **colour** (`postfx_colourfilter_modern.cpp:762-773`), no sun-direction-vs-camera dot anywhere in the exposure chain (grep `Scene.camera` in the file = raster lookups only; `pDirect` LTM/sunDir is used in `vehiclePipe.cpp` lighting, not exposure) |
| `garageDampen` | was `CCullZones::PlayerNoRain()` (spatial) → **now constant `1.0f`**, latch/ease dead | **killed** — `isSheltered=false`, `shelterBlend=0`, `s_eyeDark` unreachable (`:924-972`) |
| `sceneExposure` | timecycle `sceneLuma = amb + dir·0.5` reciprocal | no — timecycle row only (time/weather), not camera |
| `nightFactor` / `nightFloor` | `sceneLuma` × `nightGate` (game clock + timecycle sky) | no — clock/sky only (no camera, no view-direction luma) |
| eye-adapt ease state machine | dead (`kSceneAdaptKillSwitch`) | dead |
| frame-adaptive auto exposure | dead; `RunFrameExposure` returns NULL | dead (was view-content dependent by construction) |
| PostGrade `adaptive` / `ct`/`b`/`lf`/`cb` | `c5.z = gradeLuma` (timecycle sky/amb) | no |
| PostGrade levels stretch | `rangeAmt = 0.0` (killed, HLSL + CPU mirrors) | dead |
| PivotCurve (`c8`), chroma (`c9.z`) | config constants / constant 1.0 | no |
| cutscene tint slew / A4 tint / Fix-B tint gate | timecycle sky (`tc`) | no |

**Result: no view/angle/position-dependent exposure or tonemap term remains reachable.** The only
camera-dependent exposure inputs (measured frame luminance; PlayerNoRain shelter volume) are dead.
(`s_eyeLumaSm` slew, `cfZoneEase`, auto-exposure are all dead-stripped by the const kill switch;
`CCullZones::PlayerNoRain` is called only inside the dead branch at `:934`.)

**Out-of-scope residuals found (same bug class, NOT edited — outside this lane's write scope):**
1. `src/render/vehiclePipe.cpp:1428` + `:1458-1461` — `isSheltered = CCullZones::PlayerNoRain() && !isInterior` → PBR vehicle ambient `× 0.55` inside NO_RAIN volumes (tunnels/awnings/garages): cars dim as you drive under cover.
2. `src/render/neo_render.cpp:164` + `:166-169` — same predicate, CAR_NEO vehicle ambient `× 0.55`.
3. `src/render/vehicle_specular.cpp:356-363, 387, 538-542` — `[GarageSun]` gate: inside the same volume vehicle **direct sunlight is gated to 0** (dwell 120 ms, ease 4/s; 7 `[GarageSun] vol=1` receipts in the live log). Note the same file already removed its shelter ambient dampen (`:474`: *"CCullZones::PlayerNoRain() toggled between frames … flashing the whole car body bright/dark"*).
4. `src/render/interior_shadows.cpp:359-361` — `PlayerNoRain` only labels the skipped receipt (`sheltered-not-interior`); no darkening. `CCullZones::CamNoRain()` is used by `neoWaterdrops.cpp` only.

Items 1–3 affect **vehicles only** (not the whole-scene exposure, which is the killed path); if the user
still sees cars dimming under awnings/tunnels/garages after the next build, a separate lane should
neutralise those three vehicle-side shelter dampens the same way (`isSheltered → false`).

---

## 3. What was preserved (proof)

- **Brightness-slider contract**: unchanged — `baseExposure = kGtaTunedBaseExposure (0.52) × (prefs/256)`,
  `[GtaPrefs] slider=%d factor=%.3f baseExp=%.3f (mid 256 -> 0.520 identity)` untouched
  (`postfx_colourfilter_modern.cpp` ~736-746); exposure product `baseExposure·carcolsAdapt·sunDampen·
  garageDampen(now 1.0)·sceneExposure` still uses the same terms.
- **Gamma ramp pin**: `cfModernAssertGtaGamma` untouched (only edit in the file near it is the extern
  declaration at line 30). `[GtaPrefs] gamma …` receipts unchanged.
- **Night look**: night floor / `nightFactor` / night ramp *values* untouched (the floor's engagement
  is now gated to genuine night — deep-night 00:00–05:00 steady state byte-identical, proof in §2.6
  addendum); the levels stretch was
  already `amt = 0` at night (`sceneLuma ≤ 0.28`), so the killed shader stage is bit-identical there
  (`rangeAmt = 0.0` is the same value the night branch computed); `adaptive` scale untouched.
- **Cutscene pin**: cutscene exposure pin (`exposure = baseExposure`), cutscene grade pins and cutscene
  tint slew untouched; `[Tonemap] cutscene exposure pinned` receipt untouched. The ease block still
  syncs state on cutscene; `[DarkKill]` line is suppressed in cutscenes.
- **`legacyFaithful`**: `postfx_lf()` early return at function entry untouched → byte-identical.
- **Operators 0-6**: no operator code touched; `PostGrade` only has `rangeAmt` forced to 0 (identity
  `(c-0)*1 == c`), which is what amt=0 already did at night/cutscene/identity bypass.
- **Receipt formats frozen**: `[Tonemap] VAL`, `[Tonemap] TC`, `[Tonemap-L1]`, `[SkyCheck]`, `[GtaPrefs]`
  unchanged; `[Contrast] range`, `[Sat]`, `[EyeAdapt] mode` keep every existing field and only **append**
  a `killed=1` trailing field.
- `cl /Zs` exit 0 for all three edited `.cpp`; `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (Tonemap.hlsli touched).

---

## 4. Kill switch + how to re-enable later

Flip two constants together (they are mirrors, one contract in two languages):

1. `src/render/postfx_luminance.cpp:58` → `extern const bool kSceneAdaptKillSwitch = false;`
2. `shaders/include/Tonemap.hlsli:352` → `#define kTonemapRangeKill 0`

That restores, bit-for-bit: zone ease (`cfZoneEase` states are still in `postfx_colourfilter_modern.cpp`
lines 63-106), dark-zone latch + 0.65× shelter dampen, asymmetric sceneLuma slew, the CPU eye-adapt ease
state machine, the frame-adaptive auto-exposure path (`autoExposureOn` + `RunFrameExposure`) and the
scene-luma-driven levels stretch (shader + CPU mirrors). No other edits are needed; the state syncs
(`s_eyeExpSm = exposure`, `s_eyeDark` re-derived, `s_eyeLumaSm` seeded) on the first frame after the flip.

Design intent kept for the future re-enable (from the code comments):
- dark-zone latch armed only by explicit interior/shelter flags, never by scene luma;
- deadband ±15 %; dark fade 0.8/s only while latched, bright 9.0/s always; dt cap 100 ms; eye band
  0.60×..1.60× of the raw target; absolute [0.15, 8.0];
- sceneLuma slew 8.0/s up / 0.5/s down; levels stretch `amt = saturate((gradeLuma−0.28)/0.18)`,
  `(c − 0.05·amt)·(1 + 0.45·amt)` gated by sky-daylight `gradeLuma`.

If it is ever re-enabled it must be re-validated against a driving log (the §1.1/§1.2 flap signatures
are the acceptance criteria: no `mode=shelter` flap while driving, no amt bucket walk).

---

## 5. Receipts to expect after the next build (log proof while driving)

- `[DarkKill] adapt=off stretch=off zone=off auto=off exp=<raw> luma=<raw> base=<baseExp> sExp=<sceneExp> int=<0|1> shl=0.00 garage=1.000 nightFloor=engaged|inert nf=<nightFactor> gate=<nightGate> hourGate=<hourGate> skyGate=<skyGate> killed=1` — throttled (~2 s), gameplay only. Proves no ease/zone/auto path fires and the night floor is `inert` in daytime/garages (`hourGate=0.00` / `skyGate=0.00`).
- `[Tonemap] night floor SKIP/clamp … gate=… hour=… sky=…` — trailing gate fields; `[Tonemap] VAL nfloor=` is the gated floor (`0.00` = inert).
- `[EyeAdapt] mode=interior|exterior int=<0|1> shl=0 intBlend=<0.000|1.000> shlBlend=0.000 sceneExp=… ext=… intClamp=… garage=1.000 exp=… settled=1 killed=1` — only on interior↔exterior change; **`shl=0` / `shlBlend=0.000` always** (no shelter flap), `garage=1.000` always (never the 0.65 dampen).
- `[Contrast] range amt=0.00 bp=0.000 gain=1.000 window=[0.28..0.46] lift=… ct=… sceneLuma=… eff=… day=… killed=1` — printed once (bucket 0) and never again: no amt walk.
- `[Sat] … amt=0.00 … killed=1` — same mirror.
- `[EyeAdapt] ease` line is **absent** (the ease state machine is dead-stripped); `[LumAudit]` and `[Tonemap] dt-adapt CE` lines are absent (auto-exposure path dead).
- Unchanged: `[GtaPrefs]` slider/gamma, `[Tonemap] VAL/TC/L1`, `[SkyCheck]` (post estimate now models amt=0), cutscene pin line.

---

Fix type: kill scene-darkening/flicker paths + night-floor genuine-night gate + view/position-dependent verification | Duration: 2027-01-01 14:12–14:14 (lane 1, ~4 min) + 14:15–14:25 (lane 2 addendum §2.6) + 14:17–14:22 (lane 3 evidence addendum §1.4/§2.7, code-inspection only, no .cpp edits) | Files: src/render/postfx_luminance.cpp, src/render/postfx_colourfilter_modern.cpp, shaders/include/Tonemap.hlsli, src/core/menu_settings.cpp, docs/reports/darkening-disable.md
