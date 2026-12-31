# Building ↔ Sky Consistency: dark murky sky at 14:50–15:11 vs bright/flat buildings

Date: 2026-12-27. Read-only analysis lane. Scope: find why the sky at in-game 14:50–15:11 is
dark/murky while 15:45–15:53 is blue and balanced, why buildings read brighter than that sky
and why everything is flat; deliver an INI + code-ranked plan. **No source/shader/INI writes,
no build/taskkill, no `E:\games` writes** (only read of `skygfx.ini`, `skygfx_dbg.log`, `data/timecyc.dat`).

**Bottom line**

1. **The dark sky is timecycle-driven, not a render bug.** At 14:50 the game is in
   **weather slot 16 = `RAINY_COUNTRYSIDE`** (`wx=0/16@0.85 -> 16/0@0.20`, log 14:49–15:11).
   Its Midday/7PM sky is neutral grey **`skyTop=(80,80,80)`, `skyBot=(70,70,70)`**
   (`data/timecyc.dat:316,318`). At 15:45 the mix is 75% back to slot 0 `EXTRASUNNY_LA`
   (**blue `skyTop=(68,117,210)`**, `data/timecyc.dat:12`). The log's `tcSkyTop/tcSkyBot`
   matches the weighted weather mix to ±1 LSB. The sky is painted by the game's own
   `CClouds::RenderSkyPolys`; skygfx does **not** edit sky colours with `altTimecycEnable=0`.
2. **Post-processing is a secondary multiplier only.** Measured sky ROI luma is ~0.72–0.82×
   the timecycle sky luma in the dark window (warm tint, exposure/Hable, mild desat), but the
   channel collapse (B 178→83, G 107→80, R 70→79) is already in the timecycle values.
   HeightFog (≤15%, horizon-only), clouds (additive only), IVGrade (desat off) and PivotCurve
   (identity now) are **not** the cause.
3. **Buildings stay bright because the overcast timecycle keeps `Amb_Obj=186` and
   `Dir=(255,255,255)` while `skyTop` drops to 80.** The ambient chain computes a sky ceiling
   (`k≈0.55–0.75`) and then `ApplyVanillaGuard` raises ambient straight back to the game's
   object ambient (`final 0.65–0.80`). Building VS also adds full live sun + ambient, and
   live `vcsTrails=1` (preset row 14 says 0!) short-circuits AO-gated radiosity into an
   additive blurred-frame VCS composite (two draws at blend factor 127/255) that lifts mids
   and flattens contrast.
4. **Measured building/sky ratio is 1.15–1.84 in the dark window vs 0.41–0.77 in the old day
   refs** (buildings 60–88 under sky 115–148). Blue-sky 15:45/15:53 looks right because the
   sky itself is bright blue, even though the underlying ambient/sun bias is unchanged.

**Do not dim the sky** in any proposal below. The sky-side action is to lift/chroma-enrich the
overcast-day timecycle output (code, gated to grey daytime sky only); the building-side action
is to pull overcast-day ambient/sun and the VCS veil down toward the sky. GTA's own settings are
never touched; all keys are mod-side.

---

## 1. Measurements

ROI stats from the provided contact sheet (`newest_sheet.jpg`, `gta_sa_*` 00:03:46–00:04:52);
timecycle/log values are the matching live lines from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(run on ASI 2,787,328 @ 23:31:39, INI @ 22:36:20). Luma = Rec.709 on sRGB-coded values.

| Shot (local) | Log ref | `wx` (old/new@interp) | `tcSkyTop` | `tcSkyBot` | tc luma | Measured sky RGB | Measured sky luma | R−B | meas/tc | Bld mids | Bld/sky |
|---|---|---|---|---:|---:|---|---:|---:|---:|---:|---:|
| 14:50 | SysDump 14:50:51 (log:41738) | 0/16@0.85 | (78,85,99) | (64,77,89) | 84.5 | [59.7,64.2,50.2] | 62.2 | +9.5 | 0.74 | 80–106 | **1.29–1.70** |
| 14:58 | SysDump 14:58:24 (log:41958) | 0/16@0.97 | (79,80,83) | (69,71,73) | 80.0 | [56.3,58.3,52.8] | 57.5 | +3.5 | 0.72 | 80–106 | **1.39–1.84** |
| 15:04 | SysDump 15:05:55 (log:42276) | 16/0@0.10 | (78,83,92) | (66,74,82) | 83.6 | [93.6,93.8,84.1] | 93.1 | +9.5 | 1.11* | 80–106 | 0.86–1.14 |
| 15:11 | SysDump 15:11:56 (log:42516) | 16/0@0.20 | (77,87,105) | (63,79,95) | 86.2 | [68.1,70.8,59.9] | 69.4 | +8.2 | 0.81 | 80–106 | **1.15–1.53** |
| 15:45 | WxHour 15:45:16 (log:44131) | 16/0@0.75 | (70,107,178) | (44,105,165) | 104.3 | [62.6,88.2,120.5] | 85.1 | −57.9 | 0.82 | — | — |
| 15:53 | SysDump 15:52:30 (log:44500) | 16/0@0.88 | (69,112,193) | (40,111,180) | 108.7 | [52.2,77.1,85.1] | 72.4 | −32.9 | 0.67 | — | — |
| Old day refs (`tonemap-config-ref-match.md`) | — | — | sky_top mean 115–130, p95 130–148 | — | — | — | — | −98…−185 clean blue | — | facade 60–88 | **0.41–0.77** |

\* 15:04 ROI is brighter than the timecycle top (likely includes horizon/cloud texels); the
trend still tracks the weather blend, not a post pass.

Timecycle weather values (parsed from `E:\games\gtasa_skygfx_plus\data\timecyc.dat`, identical
to `timecycp.dat` for these rows):

| Weather | Midday row | `Amb` | `Amb_Obj` | `Dir` | `Sky top` | `Sky bot` | `LowClouds` | `FogSt`/`FarClp` |
|---|---|---|---|---|---|---|---|---|
| 16 `RAINY_COUNTRYSIDE` | :316 | 21,21,21 | **186,186,186** | **255,255,255** | **(80,80,80)** | **(70,70,70)** | 141,141,140 | 5 / 650 |
| 16 `RAINY_COUNTRYSIDE` 7PM | :318 | 21,21,21 | 135,173,193 | 255,255,255 | **(80,80,80)** | **(70,70,70)** | 116,135,144 | 5 / 650 |
| 0 `EXTRASUNNY_LA` Midday | :12 | 11,0,0 | 210,194,182 | 255,255,255 | **(68,117,210)** | **(36,117,199)** | 145,164,183 | 10 / 800 |

`data/weathers2.dat` has the same weather-16 sky values (80/80/80, 70/70/70), so
`altTimecycEnable=1` would not fix the sky.

---

## 2. Q1 — Why is the sky dark/murky at 14:50–15:11 but fine at 15:45+?

### Root cause: weather-slot timecycle interpolation (100% of the gross channel change)

- Sky colours come from the game's current timecycle. With `altTimecycEnable=0` the mod's
  weather update only restores the Dir column and logs the live colours
  (`src/core/weather.cpp:175-199`, `Weather_LogHour` at `:82-95`); it does **not** write
  `tc.skyTop*/skyBot*` on the vanilla path (`weather.cpp:183-199`; the only writers are the
  alt-timecyc block at `src/core/weather.cpp:247-275`, guarded by `altTimecycEnable`).
- The sky dome itself is drawn by the game's `CClouds::RenderSkyPolys`
  (`src/render/env_capture.cpp:121`, wrapped for env capture at `:140-150`); skygfx only wraps
  `CClouds::Render` for render-state hygiene (`src/core/main_scene.cpp:1144+`) and binds
  `CloudsPS` over cloud sprite batches (`src/core/main_scene.cpp:1384`).
- At 14:49:20 the log says `w=0->16 wi=0.822` and `tcSkyTop=(77,86,103)` (log:41693).
  The weighted mix of slot 0 (68,117,210) and slot 16 (80,80,80) is
  `0.178*68+0.822*80=77.9`, `0.178*117+0.822*80=86.6`, `0.178*210+0.822*80=103.1` — exact match.
  By 14:59:53 `wi=1.00`, pure slot 16 → `(79,80,80)` (log:42103). At 15:45:16 `w=16->0 wi=0.75`
  → `0.25*80+0.75*68=71`, `0.25*80+0.75*117=107.8`, `0.25*80+0.75*210=177.5` → log
  `(70,107,178)` (log:44131). The sky is literally transitioning out of the grey
  `RAINY_COUNTRYSIDE` sky back toward `EXTRASUNNY_LA` blue.
- Quantified effect: from 15:45 to 14:58 the timecycle sky top loses **−60% blue (178→83),
  −25% green (107→80), −21% red (70→79)** and luma falls 104.3→80.0 (−23%). The measured blue
  collapse (120.5→52.8, −56%) and green drop (88.2→58.3, −34%) follow it; the measured red is
  slightly lower only because of the postfx multiplier below.

### Secondary multiplier: postfx chain (~0.72–0.82× luma, mild warm/desat)

- `ColourFilter_Modern` pass-1 tint at 14:55: `r=0.944 g=0.962 b=0.906` (log:42049; formula
  `postfx_colourfilter_modern.cpp:213-235`, `TINT_STRENGTH=0.35` at `:218`, brightness
  `:226`). This slightly warms/desaturates the grey sky (B/R ratio ~0.96) and contributes to
  the olive cast vs `tcSkyTop`'s B>R.
- Tonemap is live **Hable operator 0** (`tonemapOperator=0`), `tonemapCurveLows/Highs=0`
  (identity `PivotCurve`), `blackLift=0.02`. Nearest logged values (15:52, same hour/cloud
  state): `exp=0.423 toe=0.550 bl=0.0200 ct=1.10 br=0.000 lift=0.035 curve=0.36`
  (log:44506), `tint=(1.02,0.96,0.84)` (log:44507). That produces the ~0.72–0.82 measured/tc
  luma ratio. Note: `docs/reports/tonemap-config-ref-match.md` was captured at 21:33 with
  `tonemapOperator=2` (ACES 2.0) and `curveLows=-0.01/highs=-0.22`; those values are **stale**
  relative to the 22:36 INI / 23:32 run and are not the flatness cause now.
- `DrawIVGrade` log at 14:50–15:10: `desat=0.00 gamma=1.00 exposure=1.00 vig=(0.08,0.72,1.25)
  bloom=0.04` (log:42052). `ivGradeMask=122 (0x7A)`; with a Modern tonemap the tone bits are
  stripped (`src/render/postfx_ivgrade_draw.cpp:69,114-121`), desat is 0
  (`postfx_ivgrade_draw.cpp:361`), `ivSaturation/ivCurves` are dead fields (`:40-43`). IV grade
  is not darkening or desaturating the sky.
- `PivotCurve` is currently identity: live `tonemapCurveLows=0`, `tonemapCurveHighs=0`
  (`shaders/include/Tonemap.hlsli:447-471`; `gain=1`), so the old highlight-compression
  finding does not apply to this run.

### Rule-outs

- **HeightFog is not darkening the sky.** Live INI `heightFogDensity=0.0018`,
  `heightFogTimecycleScale=0.5`, `heightFogR/G/B=0`, `heightFogHeightFalloff=0.8`. With
  weather-16 `fogStart=5`, `tcDensity=min(0.5/5,0.001)=0.001`, effective density
  `(0.0018+0.001)*0.05=0.00014/m` (`src/render/postfx_atmos.cpp:187-215`). At farClip 650 m
  `fogFracFar = 1-exp(-(0.00014*650+0.10)) = 0.174`, clamped to `kFogMax=0.15`
  (`:215,253-260`). Fog colour (config RGB 0) is the calibrated timecycle horizon mix,
  `~0.24–0.25` grey (`:233-250`), and the shader fades fog with elevation
  `exp(-max(rayDir.z,0)*8)` (`postfx_atmos.cpp:227`, `shaders/ps/HeightFog.hlsl:106-110`), so
  the upper sky is untouched and the horizon differs by only a few levels. Receipt note: the
  `DrawHeightFog` line is change-only and capped at 64 lines (`postfx_atmos.cpp:80-111`), all
  64 consumed at 23:34:47–48 startup (log:3089-3157), so there is no live fog line in the
  14:50 window — the values above are computed from the code.
- **Clouds cannot darken the sky.** Cloud sprites are drawn additive ONE/ONE
  (`src/core/main_scene.cpp:1318`); `CloudsPS` only scales the premultiplied sprite contribution
  by `cov` (`shaders/ps/CloudsPS.hlsl:259,279-280,305-312`), never subtracts. The procedural
  full-screen `main_cloudsSky` entry is not bound anywhere — `GetCloudsPS()` is `CloudsPS`
  built with `/E main` = `main_clouds` alias (`CloudsPS.hlsl:374-377`), bound at
  `main_scene.cpp:1384`. Cloud colour comes from the timecycle `lowClouds` values (weather 16
  Midday = 141,141,140), i.e. neutral grey cloud sprites, which add to flatness but not
  darkness.
- **Grade is not the cause of the dark sky.** Pass-1 `r=.944 g=.962 b=.906` changes channels
  by <10%; the timecycle change is ~2× larger on blue and 2–3× on luma. The tonemap exposure
  is not compensating downward either (next section).

**Answer Q1:** timecycle/weather-slot driven. Slot 16 `RAINY_COUNTRYSIDE` is a neutral-grey
day sky that fully takes over at 14:50–15:00 and only decays by 15:45. Postfx adds a ~20–28%
luma reduction and a mild warm/olive cast; fog, cloud layer, IVGrade and PivotCurve are ruled
out as primary causes.

---

## 3. Q2 — Why are buildings bright vs that dark sky?

### 3a. Ambient is raised straight back to the bright object-ambient column

- Raw timecycle ambient in the window is tiny: `raw=(0.06,0.06,0.06)` (log:41840, 41980,
  42205, 42353, 42568) — weather 16 `Amb=21,21,21`.
- The PBR ambient chain computes final `(0.647–0.788, 0.710–0.804, 0.725–0.737)` (log:41604,
  41840, 41980, 42205, 42353, 42568, 42940, 43449). Source: object ambient `Amb_Obj=186` →
  0.729 (`data/timecyc.dat:316`), frozen by `GameAmbientThisFrame`
  (`src/render/pipeline_ambient.cpp:616-804`).
- `ClampAmbientToSky` (`pipeline_ambient.cpp:155-194`, called at `:962` and `:1028`) tries to
  enforce `ambient <= sky`: the log shows `night ceiling k=0.547–0.747 skyL=0.294–0.356
  ambL=0.698–0.779` (log:41602, 41978, 42351, 42711, 43145) — i.e. it wants to cut ambient by
  25–45%. But `ApplyVanillaGuard` (`pipeline_ambient.cpp:852-856`, called at `:976` and
  `:1030`) is an unconditional raise-only channel-max against `GameAmbientThisFrame`, so the
  cut is undone and final ambient sits at the object-ambient value. The mod's own
  "ambient never out-shines the sky" law (`pipeline_ambient.cpp:120-135`) is therefore
  defeated in overcast daylight by the vanilla guard.
- Effect: ambient ≈ 0.67–0.80 vs visible sky luma ≈ 0.29–0.36 — buildings are lit as if the
  sky were 2× brighter than it is.

### 3b. Building shaders add full ambient + live sun; sky hue tie does not dim

- `buildingPBRVS.hlsl:108-118`:
  `OUT.Color = prelight*surfDiff; OUT.Color += ambient*surfAmb;
   OUT.Color += sum_i(saturate(dot(N,-directDir[i])) * directCol[i] * surfLightScale);
   OUT.Color = saturate(OUT.Color)*matCol;`
  With `ambient≈0.7` and `Dir=(1,1,1)` (weather 16 `Dir=255,255,255`, `timecyc.dat:316`),
  sun-facing facades get up to +1.0 direct on top of ~0.7 ambient, then `saturate`.
- `main_building` (`shaders/ps/VehiclePBR_Modern.hlsl:1078-1230`) computes
  `baseColor = diff.rgb * IN.color.rgb` (ambient/prelight already baked in VS),
  computes `BurleyDiffuse` at **:1164 and never uses it** (known RC1 gap from
  `dawn-yellow-glow-audit.md`), adds sun GGX spec at `:1169` and multi-light spec at `:1181`,
  then composites `color = baseColor * ibl; color += specTotal; color += clusterDiffuse;`
  (`:1214-1220`). For materials with `surfLightScale>0` the VS already supplied a live-sun
  diffuse-like term; the dead PS Burley is a structural gap for baked-lighting materials
  (`diffuse=0` → `surfLightScale≈0`, `buildingPipe.cpp:4140-4154`) and for correct kD energy,
  but it is **not** what makes midday buildings too bright — the VS sun + ambient already do.
- `SkyHemisphereTint` (`VehiclePBR_Modern.hlsl:246-269`, used at `:1214`) is a **unit-luma
  hue-only** ratio bounded to `[0.5,2.0]`, blended by `iblAmbient.x*0.15` (=0.5*0.15=0.075).
  It cannot change brightness; under grey overcast sky it only pulls building hue ~7.5%
  toward neutral grey. Raising `pbrIblAmbientWeight` is not a brightness fix.

### 3c. VCS radiosity additive veil is active and lifts mids/buildings

- Live INI `vcsTrails=1`, `trailsIntensity=38`, `trailsLimit=80` (`skygfx.ini:306,307,319`).
  Source preset row 14 ("Maximum (Default)") deliberately ships **`vcsTrails=0`** with the
  comment: "VCS trails=1 short-circuits RadiosityBody into Radiosity_VCS and RETURNS before
  the doRadiosity/radiosity=Shader path … draws the 256x128 high-passed (limit/2) blur-twice
  frame additively twice at BLENDFACTOR 127/255 -> ~0.90x additive veil … washing mids/highs
  to near white" (`src/core/presets_table.cpp:106-115`). Explicit modern INI values override
  preset columns (`src/core/main_config.cpp:1537-1556`), so the live `1` wins.
- Runtime proof: `[PostFX] Radiosity: ff=1 vcs=1 doRad=1 mode=1 int=35 limit=130 passes=2`
  and `[RadOut] path=VCS lim=80 int=38 res=1 bf_lim=40 bf_comp=127 fb=0514F0C8 clamp=0`
  every ~10 s through the window (log:41689-41690, 42059-42060, 42428-42429, 42789-42790,
  43212-43213, 43702-43703).
- Code: `RadiosityBody` dispatches VCS first and returns (`src/render/postfx_radiosity_body.cpp:88-92`);
  `Radiosity_VCS` does a 4-pass ping-pong blur of a 256×128 copy and composites it **twice**
  with `BLENDFACTOR = intensity*4` clamped to 127 (`src/render/postfx_radiosity_vcs.cpp:340,403-407`).
  With `trailsIntensity=38`, `38*4=152 → 127` for both draws, i.e. the clamp is saturated —
  lowering intensity below 32 is the only way to weaken it without disabling VCS.
  The AO-gated shader radiosity intended by preset 14 (`doRadiosity=1`, `radiosity=Shader`,
  `radiosityIntensity=35`) never runs while VCS is on.

### 3d. Exposure is not dimmed by the dark sky

- Timecycle `sceneLuma = tcAmbientLuma + 0.5*tcDirLuma`
  (`src/render/postfx_colourfilter_modern.cpp:368`). At 14:50–15:10 `Dir=(1,1,1)` and
  `tcAmb≈0.06`, so `sceneLuma≈0.56` (log 15:52: `sceneLuma=0.521`, `exp=0.423`,
  `baseExp=0.80 sceneExp=0.555`, log:44505-44507). The tonemap thinks it is bright full
  midday because the weather's Dir column stays white even though the sky is grey; exposure
  stays at ~0.42, not lower. This is a second structural reason overcast-day buildings and
  ground stay bright while the sky is dark.

### 3e. Quantified building-vs-sky ratio

- Dark window: building mids **80–106** against sky luma **57.5–93.1** → **1.15–1.84**
  (0.86–1.14 at the 15:04 bright-ROI outlier). At 14:58 (pure slot 16) it is **1.39–1.84**.
- Old day refs: facade **60–88** under sky top mean **115–130** / p95 **130–148** →
  **0.41–0.77**.
- Relative to old refs, the current dark-window building/sky ratio is **~2–4× higher**:
  buildings are 25–35% brighter in absolute mean while the sky is 30–45% darker.
- At 15:45/15:53 the sky is blue with R−B −58/−33; even though building ambient/sun are still
  the same, the visual balance reads as "right" because the bright blue sky anchors the frame.

---

## 4. Q3 — "Everything flat": what kills micro-contrast at midday?

Ranked by measured/structural weight:

1. **The source sky is intrinsically flat.** Weather 16 sky is `(80,80,80)→(70,70,70)` —
   10-level gradient, zero saturation; clouds are neutral `141,141,140`. No post pass can
   recover contrast that is not in the source. This is the primary flatness driver in the
   dark-sky window.
2. **VCS radiosity additive veil** (3c). Two additive composites at saturated blend factor
   127/255 add a blurred copy of the whole frame post-tonemap, raising mids/black floor and
   merging building-sky separation. It is the biggest mod-side contrast killer and is
   accidentally enabled by `vcsTrails=1` vs preset default 0.
3. **Tonemap / grade lifts:**
   - `tonemapBlackLift=0.02` (`postfx_colourfilter_modern.cpp:629`; applied
     `shaders/ps/TonemapPass.hlsl:131` `c = c*(1-bl)+bl`) lifts the black floor to ~5/255.
   - `PostGrade` lift: `gradeLift = clouds*0.020 + (1-fogFactor)*0.015` = **0.035** at
     `clouds=1.00` (log:44505), `fogFactor=fogStart/500≈0.01` (`:583,604`); applied as
     `c = c + lf*(1-c)` (`Tonemap.hlsli:342-344`), e.g. sRGB 0.10→0.131 (≈+8 levels).
   - Contrast floor is low for weather 16: `gradeContrast = 1.10 + shadowNorm*0.30*fogFactor`
     (`:583`) with `shadowStrength=80` → `shadowNorm=0.314` and `fogFactor≈0.01` →
     **1.101** (weather 0's 236 shadow strength would only give 1.106 because fogFactor is
     tiny; contrast is effectively pinned at 1.10 regardless of weather).
   - S-curve `gradeCurve=0.36` (`:607`) + Hable `toeStrength=0.55` (`:578`) + adaptive
     `PostGrade` (`Tonemap.hlsli:310-357`) gives moderate snap but cannot offset the lift/veil.
   - `FilmicGrading` warm shadow/highlight tints and highlight desaturation
     (`Tonemap.hlsli:393-401,411-413`) pull saturation/purity out of bright sky/facade;
     at weather-16 grey it contributes to the olive cast; at 15:45 the strong blue sky
     overcomes it.
4. **HeightFog horizon grey** — capped at 15%, elevation-faded (`postfx_atmos.cpp:215,227`),
   so it only veils the horizon by a few levels; minor flatness, not the main cause.
5. **Not culprits:** IVGrade (`desat=0`, only vignette 0.08 + bloom 0.04); `ivSaturation` /
   `ivCurves` (dead); `PivotCurve` (identity: lows/highs=0); bloom (`bloomIntensity=0.12`,
   `bloomThreshold=1.8`, `ivBloomIntensity=0.04` — all already low); heightFog density
   (0.0018 → 0.00014 effective).

---

## 5. Q4 — Ranked fix plan

Constraints: sky is the reference quality target, **never dim the sky**; GTA settings untouched;
only mod-side INI/code; code fixes batch for the next build; INI keys can be live-edited between
tests (re-check the startup/reload receipt after each edit — explicit INI wins over preset row 14
via `skipPresetOwned`, `main_config.cpp:1537-1556`).

### 5a. Mod-side INI keys (immediate, live-editable)

| Rank | Key (all `[SkyGfx]`) | Current → Recommended | Why / effect | Expected receipt | Night baseline |
|---|---|---|---|---|---|
| 1 | `vcsTrails` (`skygfx.ini:319`) | **1 → 0** | Removes the ~0.9× additive blurred-frame veil (3c), restores AO-gated shader radiosity (`doRadiosity=1`, `radiosity=Shader`, `radiosityIntensity=35` → ≤13.7% AO-gated). Matches preset row 14's intended value. Biggest building-brightness/flatness lever. | `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 ...`; `[RadOut] path=PS int=35 ...`; no `RadOut path=VCS bf_comp=127`. | **Touches night** (trail glow). Preset/old refs use 0; verify accepted night batch. If night regresses, fallback: keep 1 and set `trailsIntensity 38→18` (compF 152→72, halves the additive draws). |
| 2 | `trailsIntensity` (`:306`) | only if keeping VCS: **38 → 18** | With 38, `intensity*4=152` is clamped to 127; 18 gives compF=72 (≈57% of current additive). Leaves VCS path but weakens veil. | `[RadOut] path=VCS ... bf_comp=72`. | **Touches night** (slightly less trail glow). |
| 3 | `tonemapBlackLift` (`:298`) | **0.020 → 0.012–0.015** | Lowers the Hable output black floor by ~1.3–2 levels; improves micro-contrast/sign depth without touching bright sky (sky pixels ~0.3–0.7, lift term `c*(1-bl)+bl` shifts them by <1 level). | `[Tonemap] VAL ... bl=0.0120/0.0150`. | **Marginal night impact** (black floor lower ~1–2 levels); verify night p5. |
| — | `heightFogDensity`/`TimecycleScale`/`R/G/B` | **keep 0.0018 / 0.5 / 0 / 0 / 0** | Not the dark-sky cause; raising density would veil horizon/buildings, setting fixed RGB would affect night. | — | safe. |
| — | `altTimecycEnable` | **keep 0** | `weathers2.dat` weather16 sky is identical (80/70) and it rewrites all lighting; no benefit. | — | risky. |
| — | `pbrAmbientFloor` / `pbrIblAmbientWeight` | **keep 0.135 / 0.5** | Floor is night anti-black and daylight-inert (`final == game ambient`); IBL weight is hue-only ±7.5%, not brightness. | — | safe. |
| — | `tonemapOperator`, `tonemapCurveLows/Highs` | **keep 0 / 0 / 0** | Already Hable + identity pivot; stale report's ACES2.0/compression findings no longer apply. | — | — |
| — | `ivGradeMask`, `ivBloomIntensity`, `bloomIntensity`, `bloomThreshold` | **keep 122, 0.04, 0.12, 1.8** | IVGrade desat is off; bloom thresholds are already conservative. | — | safe. |
| — | `radiosityEnable` | **keep 1** | Would disable VCS + shader radiosity; `vcsTrails=0` is the targeted lever. | — | touches night. |

**Sky-side INI note:** there is no INI key that changes the sky's timecycle top/bottom colours
or the sky-only tint. The only sky-colour route is the gated code fix A1 below (or editing GTA
data `timecyc.dat`, which is out of the mod-side INI/code rule and not proposed).

### 5b. Code fixes (batch for next build), ranked

| Rank | Fix | Anchor (file:line) | Proposed change | Night baseline safety |
|---|---|---|---|---|
| A1 (sky first) | **Overcast-day sky lift + chroma** | `src/core/weather.cpp:183-199` (vanilla branch, before `Weather_LogHour`/return) | Add a gated config key (e.g. `overcastSkyLift`, default 0 until accepted). When daylight (clock 08–17 and `skyL > 0.25`) **and** sky is low-chroma overcast (`max-min` of skyTop/Bot < ~24), lift/chroma-expand `tc.skyTop/skyBot` toward a brighter blue-grey gradient, e.g. weather-16 Midday `(80,80,80)/(70,70,70)` → `~(90,130,185)/(105,125,145)` (≈+50% luma, B−R +95). Recompute from the game's values each frame (idempotent). Blue weather 0 (chroma high) and night (skyL<0.25/clock gate) untouched. | **Safe for night** (gated to daytime low-chroma sky). Risk: changes RAINY_COUNTRYSIDE daytime mood (intended: sky brighter/richer). Weather 0 15:45 unchanged. |
| A2 (buildings) | **Overcast-day ambient cap toward sky** | `src/render/pipeline_ambient.cpp:999-1042` (`GetTimecycleAmbientPBR`), `:852-856` (`ApplyVanillaGuard`), `ClampAmbientToSky` `:155-194` | In daylight low-chroma overcast, let the sky ceiling survive instead of being maxed back to object ambient: cap `final` luminance to ~1.2–1.3× `skyL` (weather-16: ≈0.38–0.42 instead of 0.65–0.80), optionally tint fill by skyTop/skyBot hue. Gate on daylight + low-chroma sky so blue weather 0 (skyL .38, chroma high) and night (skyL < .25) are bit-identical. | **Safe for night** (gate). Risk: rainy-day buildings/ground visibly darker (~40%) — this is the intended pull toward the sky. Verify blue-sky 15:45 unchanged. |
| A3 (buildings) | **Attenuate overcast live-sun diffuse** | `shaders/vs/buildingPBRVS.hlsl:116` (or the directCol upload in `src/render/pipeline_lights.cpp` / `buildingPipe.cpp` PBR cb) | Weather 16 keeps `Dir=(255,255,255)` while sky is grey. Under the same overcast-day gate, scale building `directCol` (or the VS sun term) by ~0.3–0.4 so facades don't get +1.0 sun under an 80/255 sky. Keep GGX spec and blue-sky/night paths unchanged. | **Safe for night** (gate). Risk: medium; facade shading in rain weather changes. Pair with A2 for consistent overcast look. |
| A4 (colour/flatness) | **Overcast-neutral CF tint** | `src/render/postfx_colourfilter_modern.cpp:213-235` (`TINT_STRENGTH=0.35` at `:218`) | When sky is low-chroma overcast, reduce `TINT_STRENGTH` (e.g. 0.35→0.15) or bypass the warm timer tint, so grey-lifted sky stays neutral/blue instead of olive. Keep current strength for blue sky/dusk/night. | **Safe for night** if gated on low-chroma sky (night sky desat could match gate — include skyL/daylight condition). |
| A5 (contrast) | **Halve PostGrade shadow lift** | `src/render/postfx_colourfilter_modern.cpp:604` | `gradeLift = clouds*0.020 + (1-fogFactor)*0.015` → ~half (`clouds*0.010 + (1-fogFactor)*0.008`). At `clouds=1` this is 0.035→0.017; dark pixels +8 levels → +4 levels. Night `adaptive≈0` so mostly inert; dusk mildly affected. | **Minor night/dusk impact** — verify night and dusk. |
| A6 (deferred) | **Dead `BurleyDiffuse` in `main_building`** | `shaders/ps/VehiclePBR_Modern.hlsl:1164` | `diffuse` is computed but unused; sun direct only enters via VS (`buildingPBRVS.hlsl:116`) and GGX spec (`:1169`). Do **not** wire it now: adding PS sun diffuse would **brighten** day/dusk buildings, opposite of the current need. Document as structural debt; if ever wired, pair with A3 and re-tune. | **Touches night/day** — leave untouched. |
| A7 (optional colour) | **Reduce FilmicGrading warmth/highlight desat** | `shaders/include/Tonemap.hlsli:393-401,411-413` | Milder warmHighlight (`1.1,1.02,0.9` → ~`1.04,1.01,0.97`) and highlight desat `0.2 → 0.10` would keep sky/facade saturation; global. | **Affects dusk/night** warmth — flag; lower priority than A1–A4. |
| A8 (not proposed) | Edit `data/timecyc.dat:316,318` sky values | GTA data | Would fix source directly but is GTA data, outside mod-side INI/code rule; keep A1 in code instead. | — |

### 5c. Night-baseline safety summary

- **Night-safe (gated to daylight low-chroma overcast):** A1 sky lift, A2 ambient cap,
  A3 overcast sun attenuation, A4 overcast-neutral tint.
- **Safe/neutral INI keeps:** heightFog set, `altTimecycEnable=0`, `pbrAmbientFloor`,
  `pbrIblAmbientWeight`, tonemap operator/curves, IVGrade/bloom keys.
- **Touches night (must re-verify accepted night batch):** `vcsTrails 1→0` /
  `trailsIntensity 38→18`, `tonemapBlackLift 0.02→0.012–0.015`, A5 gradeLift, A7 FilmicGrading.
  If night regresses, revert these first; A1–A4 remain gated off at night.
- **Explicitly never:** dim the sky, reduce exposure globally to darken buildings (that would
  dim the already-dark sky further), change weather 0's blue sky, or touch GTA settings.

### 5d. Expected receipts / screenshots to verify

**Run/capture plan:** same route and clock as the failed batch: 14:50–15:11 (weather 0→16→0
transition; expect `wx` in `SysDump` still `0/16@~0.85`, `16/0@~0.10–0.20`), 15:45–15:53
(blue window), plus the accepted night route. Capture after each single INI edit (no restart
needed if live reload triggers; confirm the effective receipt) and after the next build.

**Log receipts to grep:**

- `[WxHour] vanilla ... w=... tcSkyTop=(...) tcSkyBot=(...)` and `[SysDump] ... tcSkyTop/tcSkyBot`
  — A1 effect (expect weather-16 Midday `tcSkyTop/SkyBot` raised from `(78,85,99)/(64,77,89)`
  to ~`(90,130,185)/(105,125,145)`; weather-0 window unchanged `(70,107,178)/(44,105,165)`).
- `[PBR-Ambient] raw=... final=... game=...` and `night ceiling k=... skyL=... ambL=...`
  — A2 effect: `final` should stop tracking `game` (weather-16 expected ~0.38–0.42 vs
  current 0.65–0.80); blue-sky 15:45 `final` unchanged.
- `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 ...` and `[RadOut] path=PS int=...`
  — `vcsTrails=0` effect; VCS line `bf_comp=127` must disappear.
- `[PostFX] ColourFilter_Modern grading: r= g= b= luma=` and `[Tonemap] VAL exp= toe= bl= ct= br= lift= curve=`
  — A4/A5/blackLift effect (grade neutral on overcast; `lift≈0.017`, `bl=0.012–0.015`).
- `[BldDraw] pbr_cb ... amb=(...)` / `[BldBlack]` c4/c24 — building ambient actually received.
- **HeightFog caveat:** the `DrawHeightFog` receipt is change-only with a 64-line session cap
  (`postfx_atmos.cpp:80-111`) consumed at startup (23:34:47–48). It will not print in the test
  window; compute its effect from `Tonemap` `fog=`/`SysDump` or raise the cap if a live receipt
  is required.

**Screenshot targets (same ROI method as §1):**

| Window | Current | Target |
|---|---|---|
| 14:50–15:11 overcast sky ROI | luma 57–69 (15:04 outlier 93), R−B +3…+10 (olive/grey) | luma **≥ 75–85**, R−B **negative** (blue-grey), B channel ≥ ~90; gradient visible top→horizon |
| 14:50–15:11 building mids | 80–106 (bld/sky 1.15–1.84) | **~55–78** or bld/sky **≤ ~1.1**, with building/sky separation restored (dark signs read against lit walls) |
| 15:45–15:53 blue window | sky luma 85/72, R−B −58/−33, balance "looks right" | **unchanged** (±5 luma, same R−B) — proves gates don't touch weather 0 |
| Night accepted batch | baseline | **unchanged** (or explicitly re-accepted with note if VCS/blackLift changed) |

**Acceptance order:** first verify A1 sky lift at 14:50 (sky brighter/richer, 15:45 unchanged) →
then `vcsTrails=0` A/B (compare same frame: building mids and flatness; check sky luma did not
drop — VCS also adds to sky, so if sky luma falls, A1 lift must precede/compensate) →
then A2/A3 overcast ambient/sun attenuation (building/sky ratio falls toward sky) →
then A4/A5 colour/contrast polish, each with night verification.

---

*Note on stale evidence:* `docs/reports/tonemap-config-ref-match.md` (21:33) describes
`tonemapOperator=2` ACES 2.0, `curveLows=-0.01/curveHighs=-0.22`, `ivBloomIntensity=0.45`,
`heightFogDensity=0.0032`, beige fog RGB; the live 22:36 INI / 23:32 run has operator 0,
curveLows/Highs 0, ivBloom 0.04, heightFogDensity 0.0018, fog RGB 0. Treat those old-cause
items as already changed; the remaining findings here are from the live run.

Fix type: analysis | Duration: ~1 read-only analysis session | Files: docs/reports/building-sky-consistency.md
