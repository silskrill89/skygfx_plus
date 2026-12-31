# Tonemap / Config vs Old-Reference Match (read-only analysis)

Date: 2026-12-26. Scope: read-only quantitative comparison of the live `skygfx.ini`
against the old reference screenshots, plus an exact mod-side INI recommendation table and
code/preset proposals. **No source, shader, INI, or `E:\games` writes; no build / taskkill.**

Live snapshot used: `E:\games\gtasa_skygfx_plus\skygfx.ini` = 8,152 B, read at 21:33:07
(byte-identical to `configs\LA 1992.ini` via `cmp`). Note: the live INI changed during
analysis (21:12 -> 21:33:07: `tonemapMinExposure 0.500000 -> 0.150000`; `vehEnvFallback`,
`vehEnvMask`, `vehEnvStrengthMode` `0 -> 1`). The table in section 2 uses the **21:33:07**
values; the task-context values for tonemap match them.

Deployed ASI: 2,779,136 B @ 21:07 UTC. `gamePreset=14` (Maximum (Default)) is active:
`buildingPipe=PBR(3)`, `vehiclePipe=Modern(10)`, `colorFilter=Modern(8)`, `ivGradeEnable=1`
(log receipt `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`).

---

## 1. Measured image statistics: old refs vs current shots

Method: Python 3 + Pillow 12.2.0 + NumPy 2.2.6, images downsampled to <=960x540 for
ROI stability. Luma = Rec.709 on sRGB-coded RGB (`0.2126R+0.7152G+0.0722B`), saturation =
HSV `(max-min)/max` per pixel, `R-B` = mean `R - B` (positive = warm, negative = cool).
Stats are luma mean / p5 / p50 / p95 / std in 0..255, saturation 0..1, R-B in -255..+255.

Commands used:
```bash
# image inventory / sizes
ls "C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-06" "2026-09" "2026-12"
# measurement (inline heredoc; temp sheets only under %TEMP%/opencode/tm)
python - <<'PY' ... PIL/numpy ROI stats ...
PY
# INI / reference / log checks
cmp "E:/games/gtasa_skygfx_plus/configs/LA 1992.ini" "E:/games/gtasa_skygfx_plus/skygfx.ini"
diff "E:/games/gtasa_skygfx_plus/reference_build_20260630_2159/skygfx.ini" "E:/games/gtasa_skygfx_plus/skygfx.ini"
grep -a "Tonemap|IVGrade|Preset|PBR-Ambient|BldSplatRoll|DrawHeightFog" skygfx_dbg.log
```

Old reference config context (read-only): `E:\games\gtasa_skygfx_plus\reference_build_20260630_2159\skygfx.ini`
(ASI 665,088 B @ Jun 30 21:38) has **no `tonemapOperator` key** (=> operator 0 = Hable/Uncharted2),
`buildingPipe=Xbox`, `vehiclePipe=Modern`, `colorFilter=VCS`, `envMapSize=512`,
`envMapFarClipMult=2.0`, `ivVignetteIntensity=0.20`, `ivVignetteRadius=0.75`,
`ivVignetteContrast=1.8`, `ivBloomIntensity=0.08`, `ivExposure=1.3`, `ivDesaturation=1.0`,
`YCbCrCorrection=1`, `usePCTimecyc=0`. `weathers2.dat` is dated Jul 1, i.e. **after** the
Jun-30 refs, so `altTimecycEnable=0` is the reference-compatible state.

### 1a. Global (whole-image) statistics

| Group | n | luma mean (range) | p5 | p50 | p95 | std | sat | R-B |
|---|---|---|---|---|---|---|---|---|
| Old refs - day/desert (`desert1,2`, `day1,2`) | 4 | **83.8** (67.1-94.3) | 23.9 | 83.3 | 133.1 | 35.7 | 0.40 | -14.2 |
| Old refs - dusk (`dusk1,2,3,5,6,7`) | 6 | **58.5** (54.4-64.7) | 15.3 | 56.0 | 122.7 | 31.3 | 0.20 | +13.1 |
| Current day (`cur_bok, gcv, 8ud, xee, dzw`) | 5 | **110.6** (100.3-137.6) | 42.2 | 114.6 | 146.9 | 31.9 | 0.25 | +11.4 |
| Current dusk pair (`cur_1rr`, `cur_wal`, same scene) | 2 | **103.8** (103.4-104.2) | 7.2 | 132.7 | 171.2 | 58.4 | 0.40 | +31.2 |

Result: current day scenes are **+26.8 luma mean (+32%)** brighter than old day refs with the
black floor lifted (p5 42.2 vs 23.9), mids lifted (p50 114.6 vs 83.3), highlights barely higher
(p95 146.9 vs 133.1), **lower global contrast** (std 31.9 vs 35.7), **~38% lower saturation**
(0.25 vs 0.40) and a **warm cast** (+11.4 vs -14.2 R-B, which for old refs is driven by deep-blue
sky). Current dusk (sepia/oscillation pair) is **+45 luma** brighter than old dusk with p5 crushed
to 7.2 and p95 blown to 171.2 (std 58.4 vs 31.3), and a global sepia cast (+31.2 vs +13.1).

### 1b. Region statistics (representative ROIs, 0..255)

| Image | Region | luma mean | p5 | p50 | p95 | std | sat | R-B |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| desert1 (old) | sky_top | 128.9 | 126.9 | 128.9 | 131.9 | 2.3 | 0.81 | -184.6 |
| desert1 (old) | horizon | 126.8 | 87.7 | 131.9 | 134.9 | 18.4 | 0.78 | -172.6 |
| desert1 (old) | terrain | 89.8 | 31.7 | 96.9 | 128.7 | 30.0 | 0.45 | +49.0 |
| desert1 (old) | brush | 52.8 | 16.8 | 41.0 | 114.9 | 33.7 | 0.50 | +31.8 |
| desert1 (old) | CJ | 72.7 | 16.2 | 71.9 | 127.4 | 39.0 | 0.44 | +31.0 |
| desert2 (old) | sky_top | 115.6 | 97.6 | 126.5 | 130.9 | 14.8 | 0.68 | -128.9 |
| desert2 (old) | terrain | 97.9 | 46.9 | 105.9 | 122.7 | 23.6 | 0.44 | +54.7 |
| desert2 (old) | facade | 60.3 | 26.0 | 53.4 | 108.3 | 25.6 | 0.24 | -9.2 |
| day2 (old) | sky_top | 125.3 | 123.0 | 128.0 | 132.8 | 16.6 | 0.57 | -97.7 |
| day2 (old) | horizon | 130.2 | 94.9 | 134.3 | 139.8 | 16.4 | 0.35 | -52.5 |
| day2 (old) | road | 57.2 | 45.9 | 55.9 | 76.0 | 9.8 | 0.12 | +8.0 |
| day2 (old) | taxi | 74.9 | 21.0 | 64.4 | 144.1 | 38.5 | 0.52 | +67.4 |
| day2 (old) | shadowroad | 54.6 | 45.9 | 55.1 | 63.3 | 7.5 | 0.09 | +4.9 |
| day1 (old) | sky_top | 87.7 | 25.2 | 93.6 | 132.4 | 38.2 | 0.16 | -7.2 |
| day1 (old) | road | 60.2 | 15.8 | 62.1 | 82.1 | 16.7 | 0.21 | +10.9 |
| day1 (old) | facade | 74.2 | 43.9 | 71.4 | 125.9 | 23.4 | 0.16 | +13.4 |
| dusk1 (old) | sky_top | 89.0 | 20.9 | 83.7 | 147.8 | 46.7 | 0.42 | +43.5 |
| dusk1 (old) | road | 34.4 | 11.7 | 35.9 | 50.3 | 12.5 | 0.23 | +3.4 |
| dusk1 (old) | taxi | 55.0 | 14.3 | 52.9 | 108.0 | 29.1 | 0.65 | +53.8 |
| dusk2 (old) | sky_top | 86.4 | 23.9 | 82.4 | 147.4 | 47.8 | 0.45 | +52.0 |
| dusk2 (old) | road | 44.5 | 14.9 | 43.2 | 77.5 | 18.7 | 0.16 | +6.7 |
| dusk2 (old) | darkcar | 31.5 | 13.0 | 27.8 | 63.0 | 16.5 | 0.22 | +7.0 |
| dusk2 (old) | facade | 61.0 | 21.6 | 62.0 | 100.5 | 20.3 | 0.15 | +8.9 |
| dusk5 (old) | facade/store | 37.5 | 6.9 | 33.1 | 75.2 | 25.7 | 0.15 | +5.2 |
| dusk5 (old) | redcar | 61.2 | 26.5 | 62.4 | 91.0 | 20.6 | 0.33 | +23.8 |
| dusk6 (old) | redcar | 63.9 | 33.2 | 63.9 | 93.2 | 18.7 | 0.33 | +22.8 |
| dusk7 (old) | redcar | 55.0 | 16.6 | 45.4 | 125.7 | 34.3 | 0.30 | +9.7 |
| paint1 (old) | carpaint | 104.8 | 44.2 | 97.8 | 179.4 | 44.3 | 0.17 | +13.9 |
| **cur_bok** | sky_top | 109.0 | 100.9 | 107.9 | 116.1 | 9.2 | 0.39 | -50.6 |
| **cur_bok** | road | 100.9 | 2.0 | 90.7 | 234.3 | 57.5 | 0.24 | +19.2 |
| **cur_bok** | redcar | 49.8 | 2.0 | 46.3 | 94.3 | 31.6 | 0.35 | +19.0 |
| **cur_bok** | facade | 116.6 | 73.1 | 116.3 | 153.2 | 25.0 | 0.19 | +22.3 |
| **cur_bok** | facade_r | 115.1 | 79.7 | 117.1 | 142.1 | 22.9 | 0.18 | +16.0 |
| **cur_gcv** | sky_top | 91.4 | 63.7 | 96.9 | 103.0 | 14.1 | 0.49 | -34.5 |
| **cur_gcv** | road | 94.9 | 65.5 | 89.7 | 161.6 | 36.4 | 0.20 | +17.8 |
| **cur_gcv** | taxi | 59.9 | 11.4 | 62.5 | 92.4 | 23.2 | 0.56 | +44.4 |
| **cur_gcv** | facade_l/r | 108.0 / 104.4 | 59.3 / 50.3 | 116.1 / 113.4 | 150.8 / 144.8 | 31.1 / 31.7 | 0.25 / 0.17 | +23.7 / +14.9 |
| **cur_8ud** | sky_top | 96.5 | 50.2 | 99.0 | 105.3 | 23.1 | 0.49 | -58.9 |
| **cur_8ud** | road | 119.0 | 53.1 | 121.3 | 162.0 | 34.5 | 0.09 | +6.8 |
| **cur_8ud** | taxi | 73.9 | 30.8 | 69.0 | 123.0 | 35.9 | 0.62 | +50.5 |
| **cur_xee** | road | 108.5 | 31.9 | 116.1 | 130.8 | 27.7 | 0.16 | +18.0 |
| **cur_xee** | taxi | 85.9 | 34.4 | 90.5 | 115.8 | 22.6 | 0.35 | +36.5 |
| **cur_dzw** | water | 132.8 | 2.9 | 149.1 | 174.0 | 50.9 | 0.18 | +23.7 |
| **cur_dzw** | sand | 140.1 | 19.3 | 148.3 | 159.7 | 35.9 | 0.22 | +29.0 |
| **cur_dzw** | blackcar | 44.3 | 2.0 | 18.5 | 165.5 | 54.1 | 0.22 | +11.6 |
| **cur_1rr** | sky_top | 147.1 | 132.0 | 145.6 | 163.1 | 10.1 | 0.28 | +43.8 |
| **cur_1rr** | terrain | 69.3 | 5.9 | 42.2 | 152.9 | 56.8 | 0.48 | +33.8 |
| **cur_1rr** | carpaint | 39.6 | 5.1 | 18.4 | 155.9 | 48.7 | 0.46 | +20.1 |
| **cur_1rr** | dome | 83.4 | 9.0 | 61.3 | 174.5 | 66.5 | 0.60 | +48.1 |
| **cur_1rr** | road | 136.1 | 125.1 | 139.7 | 147.2 | 24.0 | 0.25 | +33.7 |
| **cur_wal** | sky_top | 148.0 | 136.2 | 147.7 | 161.6 | 8.2 | 0.06 | -0.7 |
| **cur_wal** | terrain | 69.8 | 5.9 | 43.3 | 152.2 | 56.5 | 0.47 | +32.8 |
| **cur_wal** | carpaint | 39.6 | 5.1 | 18.8 | 154.3 | 48.4 | 0.41 | +13.3 |
| **cur_wal** | road | 136.7 | 125.7 | 140.2 | 147.7 | 24.1 | 0.25 | +34.0 |

### 1c. Key quantitative gaps

1. **Environment is too bright and flat, especially road/sand/facades.** Old day road 57-60
   (p95 76-82), old sand 90-98; current road 95-119 (p95 162-234 in `cur_bok`), current sand
   140, `cur_dzw` global 137.5. Old facades 60-88 mean (p5 15-59, p95 100-150, std 18-37);
   current facades 104-117 mean (p5 50-80, p95 142-153, only 0-3% pixels < 0.12). Old
   storefront/dusk facades have 48-54% dark pixels; current facades have ~0-3%: that is the
   "building sign contrast is off" measurement.
2. **Cars are darker and more crushed than old refs, especially relative to the environment.**
   Old car paint luma 55-75 (dark car 31.5), p5 14-33, p50 45-64, p95 90-180, shadow fraction
   4-56%. Current `cur_bok` red car luma 49.8 (p5 2.0, 33.9% <0.12); `cur_1rr`/`cur_wal` car
   p50 18.4/18.8, 66% <0.12, p95 155 (orange highlight on black); `cur_dzw` black car p50 18.5,
   59.6% <0.12. Car-to-global luma ratio: old day ~0.65-0.90 (day2 taxi 74.9/86.6, paint1
   104.8/69.6); current `cur_bok` 49.8/103.3 = 0.48; `cur_1rr` 39.6/103.3 = 0.38.
3. **Sky is cycled from deep-blue to flat pale cyan.** Old clear sky top: R-B -98 (day2) to
   -185 (desert1), sat 0.57-0.81; old horizon pale-cyan (day2 R-B -52.5, sat 0.35). Current
   `cur_bok` R-B -50.6, sat 0.39, std 9.2; `cur_gcv` -34.5/.49; `cur_8ud` -58.9/.49. Luma is
   not dramatically above old sky itself (109 vs 125), but it is flat/pale and sits against a
   much brighter road/facade, and the horizon is warmed by the beige height fog.
4. **Dusk/sepia is over-warm and too bright.** Old dusk global R-B +13.1, sky_top R-B +43..+52
   but road +3..+7, facade +5..+9, luma global 54-65. Current `cur_1rr` global R-B +38.9,
   sky +43.8, terrain +33.8, road +33.7, dome +48.1, luma 103-104, sky luma 147-148 (old 86-89),
   std 58.8. Warmth should be concentrated in sky/haze, not a global sepia veil.
5. **Highlights clipped / low highlight headroom.** `cur_bok` road p95 234.3 with 6.6% pixels
   >0.85 (old day2/day1 road p95 76-82, 0% >0.85). Old sky p95 130-148; current `cur_1rr`
   p95 163-175.
6. **Saturation of car paint is mixed:** current `cur_gcv`/`cur_8ud` taxi sat 0.56/0.62 close
   to old 0.52-0.65; `cur_xee` taxi sat 0.35 is low; `cur_bok` red car sat 0.35 matches old
   red 0.30-0.33. So paint saturation is mostly okay when not crushed; global saturation is low
   because sky/environment (majority of pixels) is desaturated/pale.

### 1d. Bugs vs genuine tuning (separated)

**Known bugs in current shots (do not tune palette to reproduce / compensate):**
- **Ambient oscillation / PedVehAmbient**: `cur_1rr` and `cur_wal` are the same scene at the
  same timestamp (21:17:23) yet sky_top R-B is +43.8 (sat 0.28) vs -0.7 (sat 0.06), global
  R-B +38.9 vs +23.4. Log confirms fast swings: `[PBR-Ambient] raw=(0.033,0.007,0.003)
  final=(0.885,0.837,0.725)` -> `final=(0.356,0.383,0.398)` -> `raw=(0.069,0.069,0.069)
  final=(0.468,0.442,0.387)` within ~5 s; `[VehAmbient] final=(0.454,0.419,0.393)`.
  This produces the bronze-vs-blue flip and some of the global sepia in dusk shots.
- **terrainSplat applied to foliage**: log `[BldSplatRoll]` shows `Detail_Grass` on
  `newtreeleaves128`, `GRASSLOD`, `Gen_Log`, `bark04S64`; current terrain/brush regions have
  41% pixels <0.12 and std 56.8 vs old desert 1-5% and std 23-30. (`bldSplatTerrainOnly=0`.)
- **Partial water depth**: `cur_dzw` water stats luma 132.8, std 50.9, p5 2.9, 11.3% pixels
  <0.12 -> dark depth patches inside the water ROI. Do not "fix" with fog/tonemap.
- **Sky seam** (reported known bug): keep separate from sky palette tuning.
- **Dead / masked grade keys**: `ivGamma=0.84`, `ivExposure=1.0` are neutralised by effective
  IV mask `0x7A` when the tonemap runs (log `[IVGrade] op=2 ivTone=0 mask=0x7A`,
  `[IVGradeMask] mask=0x7F effective=0x7A applied=1`); `ivSaturation` and `ivCurves` have no
  shader consumer at all (parser calls them dead, `postfx_ivgrade_draw.cpp:40-43`). Changing
  these four keys cannot move current pixels as long as tonemapOperator > 0 or 0 is active.
- **GTA-side settings / MSAA / widescreen**: `smaaEnable=1` is preset row 14-owned and active
  (log `[SMAA-DIAG] Pass0..Pass3`, `smaa=1`); GTA's own MSAA/widescreen settings are not
  touched by this mod's INI (`@748@`). Any disabled MSAA is a GTA setting/menu issue, out of
  this read-only scope.

**Genuine palette/contrast tuning mismatches (targets for the INI table):**
1. Tonemap operator mismatch: live `tonemapOperator=2` (ACES 2.0) vs old refs pre-LUT
   operator 0 (Hable/Uncharted 2). Computed operator transfer at the live midday exposure
   bias 0.44 (`SoftKnee` included, output sRGB/255):

   | scene-linear x | x*0.44 | Hable (op 0) | ACES1.3 | **ACES2.0 (live)** | Frostbite | GT7 |
   |---:|---:|---:|---:|---:|---:|---:|
   | 0.002 | 0.0009 | 0.5 | 0.0 | 0.0 | 0.0 | 0.2 |
   | 0.01 | 0.0044 | 2.5 | 0.5 | **1.0** | 10.9 | 1.5 |
   | 0.02 | 0.0088 | 5.2 | 2.8 | **4.1** | 54.3 | 3.7 |
   | 0.05 | 0.0220 | 13.9 | 12.3 | **19.8** | 96.7 | 11.8 |
   | 0.10 | 0.0440 | 25.3 | 27.5 | **40.4** | 128.3 | 23.6 |
   | 0.18 | 0.0792 | 39.8 | 47.7 | **63.8** | 154.6 | 37.9 |
   | 0.50 | 0.2200 | 81.6 | 104.9 | **120.0** | 196.4 | 77.7 |
   | 1.00 | 0.4400 | 124.1 | 155.5 | **172.7** | 218.6 | 116.2 |
   | 2.00 | 0.8800 | 172.9 | 199.8 | **240.6** | 234.1 | 160.1 |

   ACES 2.0's quadratic toe (`h ~ f^2/t1`) crushes dark inputs and its shoulder lifts
   mid/high inputs by **+24 to +38 sRGB levels** versus Hable at fixed exposure. That is the
   direct cause of "bright flat road/facade/sky + dark cars" at the same scene exposure
   (log midday: `sceneLuma=0.510`, `exp=0.439`, `baseExp=0.80`, `sceneExp=0.564`).
2. Pivot curve over-compression: live `lows=-0.01, highs=-0.22, mid=0.18` gives gain
   0.993 @ sRGB 0.05, 1.000 @ 0.18, 0.954 @ 0.35, 0.914 @ 0.50, 0.834 @ 0.80, 0.780 @ 1.00:
   up to **22% highlight compression starting above sRGB 0.18**, flattening sky/facade/sign
   whites instead of preserving a proper white point. Old refs show bright sky p95 ~125-148
   and crisp speculars (paint1 p95 179), not compressed flat highlights.
3. Bloom/fog/grade veiling: `heightFog` logs
   `density=0.00021 ... fogFracFar=0.150` (saturated at hard `kFogMax=0.15`) with fixed
   beige colour `(0.78,0.76,0.70)`; `ivBloomIntensity=0.45` (old ref 0.08); pre-tonemap
   `bloomIntensity=0.42`, `threshold=1.25`; `grainIntensity=0.015`, `caIntensity=0.02`.
   These wash/flatten sky/facade and clip road speculars; `cur_bok` road p95 234 vs old 76-82.
4. Warm cast / sky saturation: live effective ColorFilter pass 1 tint at 21:25 log was
   `r=1.040 g=0.960 b=0.809` (warm) vs `r=0.886 g=1.019 b=0.878`; fixed beige fog plus
   `FilmicGrading` warm shadow/highlight tints redden the blue sky and flatten saturation.

---

## 2. Exact mod-side INI recommendation table

All keys below are `[SkyGfx]` unless noted. Values are mod-side only; no key here writes
GTA's saved options (`@748@`). `preset-owned` means `gamePreset=14` ignores the INI value
(`[PresetOwn]` receipts) — such rows must be changed in preset row 14 or by setting
`gamePreset=-1` (CUSTOM), not just in the INI.

### 2a. Tonemap

| Key | Live @21:33 | Recommended | Rationale |
|---|---|---|---|
| `tonemapOperator` | `2` (ACES 2.0) | **`0`** (Hable/Uncharted2) | Old refs predate `TonemapLUT` (Jun-30 reference INI has no key -> 0). ACES2.0 at fixed exposure lifts mids/highs +24..+38 sRGB and quadratically crushes darks (table 1c), matching bright env + dark cars. Operator 0 is the code default and the old-ref curve. |
| `tonemapCurveLows` | `-0.010000` | **`0.000000`** | Remove extra shadow darkening below the pivot; Hable + blackLift handles low end. |
| `tonemapCurveHighs` | `-0.220000` | **`0.000000`** | Removes the 22% highlight gain compression spanning sRGB >0.18 (gain 0.78-0.91) that flattens sky/facade/sign whites; identity is default and restores white-point headroom. |
| `tonemapCurveMid` | `0.180000` | **`0.500000`** | Default pivot; 0.18 pushes highlight compression across almost the entire tonal range. |
| `tonemapBlackLift` | `0.000000` | **`0.020000`** | Only lifts near-black in sRGB (`c*(1-bl)+bl`): 0 -> 5/255, 5% -> ~7%; recovers crushed car shadows (cur p5 2 -> ~7-12) without a grey veil. Code fallback uses 0.015; keep <=0.03. |
| `tonemapAutoExposure` | `0` | **`0` (keep)** | Preserves deterministic exposure and the intro cutscene pinned-exposure/flash fix (`if(isCutscene) autoExposureOn=false; exposure=baseExposure`). Do not enable. |
| `tonemapAdaptSpeed` | `0.120000` | **`0.120000` (keep)** | Inert with autoExposure=0; valid [0.01..1.0]. |
| `tonemapKeyStrength` | `1.000000` | **`1.000000` (keep)** | Inert with autoExposure=0 (`c7.w` uploaded 0); default. |
| `tonemapMinExposure` | `0.150000` | **`0.150000` (keep)** | Active exposure floor (`minExpFloor=max(0.15,min(cfg,1.0))`); prevents night crush. Runtime floor is 0.15 anyway; keep <=0.5. |
| `tonemapMaxExposure` | `1.000000` | **`1.000000` (keep)** | Auto-path neutral-inclusive upper bound (must include 1.0); inert with auto=0. |

### 2b. Colour filter / IV grade / FX

| Key | Live @21:33 | Recommended | Rationale |
|---|---|---|---|
| `ivGradeEnable` | `1` | **`1` (keep, preset-owned)** | Preset row 14 component; live receipt `grade=1`. |
| `ivGradeMask` | `127` (`0x7F`) | **`122`** (`0x7A`) | Make the log-proven effective mask explicit (drops exposure+gamma tone bits while tonemap draws); same live stages (desat/vignette/bloom) but prevents `ivGamma`/`ivExposure` from applying if the tonemap is ever bypassed. |
| `ivGamma` | `0.840000` | **`1.000000`** | Neutralised today by effective mask `0x7A`; 0.84 is stale and would darken if tonemap is off. Set neutral. |
| `ivExposure` | `1.000000` | **`1.000000` (keep)** | Neutralised by mask; neutral value. |
| `ivDesaturation` | `0.000000` | **`0.000000` (keep)** | Bit 1 active but 0 = no-op; old refs have saturated car paint (sat 0.52-0.65 taxi); do not raise. |
| `ivSaturation` | `0.020000` | **`0.300000`** (cleanup; no visual effect) | Dead key, no shader consumer (`postfx_ivgrade_draw.cpp`); setting default avoids false tuning. |
| `ivCurves` | `1.580000` | **`1.000000`** (cleanup; no visual effect) | Dead key; no shader consumer. |
| `ivVignetteIntensity` | `0.160000` | **`0.080000`** | Halve corner darkening; old refs clean edges/corners; heavy vignette is in the broken-ref category. Keep subtle lens falloff. |
| `ivVignetteRadius` | `0.720000` | **`0.720000` (keep)** | Old ref value 0.75; keep with reduced intensity. |
| `ivVignetteContrast` | `1.250000` | **`1.250000` (keep)** | Keep mild; broken-ref vignette used 1.8. |
| `ivBloomIntensity` | `0.450000` | **`0.080000`** | Old reference INI used 0.08 (default 0.05); 0.45 adds a broad post-tonemap veil to sky/facade and lowers building-sign contrast. |
| `bloomEnable` | `1` | **`1` (keep)** | Localized taillight/sun glow is visible in old dusk refs; keep pass on. |
| `bloomIntensity` | `0.420000` | **`0.220000`** | Pre-tonemap linear-HDR additive bloom feeds the tonemapper; lower intensity to restore sign/facade contrast. |
| `bloomThreshold` | `1.250000` | **`1.500000`** | Restrict glow to true speculars/sun/taillights; stops broad bright sky/road wash (cur road p95 234). |
| `bloomQuality` | `2` | **`2` (keep)** | Fine. |
| `colorFilterEnable` | `1` | **`1` (keep)** | Required route for Modern tonemap/grade. |
| `colorFilter` | `Modern` | **`Modern` (keep, PBR-locked)** | PBR forces `COLORFILTER_MODERN`; old refs used VCS filter and cannot be reproduced by switching filter under PBR. |
| `YCbCrCorrection` | `0` | **`0` (keep)** | Optional chroma boost lever, but current defaults (`lumaScale=0.858824`, `lumaOffset=0.062745`) would compress luma to 16-235 and flatten contrast. Do not enable as a primary saturation fix; if ever tested, set `lumaScale=1.0`, `lumaOffset=0.0` and `CbScale/CrScale` ~1.15-1.25. |
| `usePCTimecyc` | `0` | **`0` (keep)** | PBR branch already uses PC timecycle (`usePCTimecyc || pipeline==PBR`); key is inert. |
| `rgb1Mult` / `rgb2Mult` | `1.0` / `1.0` | **keep** | Old-ref values 0.90/0.95 belonged to the old VCS filter; Modern pass uses timecycle tint. |

### 2c. Atmosphere / sky / fog

| Key | Live @21:33 | Recommended | Rationale |
|---|---|---|---|
| `heightFogEnable` | `1` | **`1` (keep)** | Aerial haze needed for distant LV readability / golden distance haze in old refs. |
| `heightFogDensity` | `0.003200` | **`0.001800`** | Runtime effective density `(cfg + tcScale/fogStart capped 0.001)*0.05`; current hits `fogFracFar=0.150` (= hard `kFogMax`) at 1250 m (log). Lowering to ~0.000115/m keeps far fog ~8-11% instead of a saturated pale veil. |
| `heightFogTimecycleScale` | `1.000000` | **`0.500000`** | Halves the `1/fogStart` timecycle term so clear midday weather stays low-haze; dusk heavy-fog weather still adds haze. |
| `heightFogR` / `G` / `B` | `0.78` / `0.76` / `0.70` | **`0.0` / `0.0` / `0.0`** | Zeros switch the fog to the calibrated timecycle-horizon colour (`skyBot` blended toward `skyTop`, desat 25%, darkened 15%): warm golden haze at dusk, muted blue/cyan horizon by day. Removes the fixed beige wash that desaturates the day sky (cur sky R-B -34..-59 vs old -98..-185). |
| `heightFogHeightFalloff` | `0.800000` | **`0.800000` (keep)** | `H=100/0.8=125 m`, the documented aerial-haze scale. |
| `heightFogStartHeight` | `0.000000` | **`0.000000` (keep)** | Fine. |
| `altTimecycEnable` | `0` | **`0` (keep)** | `weathers2.dat` (Jul 1) postdates the Jun-30 refs; enabling it swaps ambient/sky to an unvalidated set and can worsen sepia/oscillation. Test `=1` only as an explicit A/B, not default. |
| `[Ped] ambientFloor` | `0.092000` | **`0.092000` (keep)** | `readfloat2` prefers `[Ped]`; floor keeps dark geometry readable; old refs p5 15-24. |
| `[SkyGfx] ambientFloor` | `0.092000` | **`0.092000` (keep)** | Duplicate shadowed by `[Ped]`; harmless. |
| `[Ped] ambientMult` | `1.000000` | **`1.000000` (keep)** | Effective value (`readfloat2` reads `[Ped]` first). `[SkyGfx] ambientMult=0.965` is shadowed; align it to 1.0 for hygiene only (no visual change). |
| `ambientNightClamp` | `1` | **`1` (keep)** | Prevents ambient exceeding sky luminance at night. |
| `ambientClampEnable` | `1` | **`1` (keep)** | Keep. |
| `bldSplatTerrainOnly` | `0` | **`1` (bug mitigation, optional)** | Bounds PBR terrain splat detail to terrain-class surfaces; log shows `Detail_Grass` on tree leaves/bark with 0. Test after ambient fix; addresses terrainSplat-on-foliage bug independent of palette. |

### 2d. Vehicle paint / reflection balance (cars dark)

| Key | Live @21:33 | Recommended | Rationale |
|---|---|---|---|
| `vehEnvFallback` | `1` | **`1` (keep)** | Restored default (was 0 until 21:33). 0 lets an empty/cube-miss env replace paint with black and darken cars. |
| `vehEnvStrengthMode` | `1` | **`1` (keep)** | Energy-consistent mode: intensity scales Fresnel coverage, not env content; 0 legacy darkens paint at low `vehEnvIntensity`. |
| `vehEnvMask` | `1` | **`1` (keep)** | Applies authored CarReflectionMask; old refs paint reflections are visible (`paint1` p95 179). |
| `vehEnvIntensity` | `0.400000` | **`0.400000` (keep)** | Clamped max [0..0.4] default; with mode 1 keeps body intact while adding reflection. |
| `vehEnvGlint` | `0.380000` | **`0.150000`** | Standalone sun glint adds hard sparkle; old refs have soft speculars/reflections, not sparkles. Lower to subtle; default 0. |
| `vehPrelightFallback` | `0.150000` | **`0.150000` (keep)** | Non-prelit body VS lit-colour floor; 0 = black silhouette bug. If cars still lag after operator/blackLift fix, 0.18-0.20 is the bounded next test. |
| `vehAutoChrome` | `1` | **`1` (keep)** | Chrome trim classification default. |
| `envMapSize` | `256` (preset-owned) | **`512` via preset row 14** (or `gamePreset=-1`) | Old-ref INI used 512; sharper hood/roof palm/cloud reflections (old `paint1` high p95 179). Live INI is ignored while row 14 owns it. |
| `envMapFarClipMult` | `1.0` (preset-owned) | **`2.0` via preset row 14** | Old-ref INI used 2.0; captures distant skyline/palms in paint reflections. |
| `vehPBRLayers` | `255` | **`255` (keep)** | All car layers on. |
| `vehWetEnv` | `1` | **`1` (keep)** | Keep wet-road reflection boost. |

### 2e. Building / road contrast, grain / CA / DOF / god rays

| Key | Live @21:33 | Recommended | Rationale |
|---|---|---|---|
| `pbrAmbientFloor` | `0.135000` | **`0.135000` (keep)** | Log proves it is inactive in daylight (`final=(0.885,0.837,0.725)` equals game ambient, floor 0.135); changing it does not fix bright facades, and keeping it guards night visibility. |
| `pbrIblAmbientWeight` | `0.350000` | **`0.500000`** | Restore code default; stronger sky-hue tie in PBR ambient/reflections (bounded hue-only tint, `weight*0.15`); supports blue sky/car reflections without a brightness lift. |
| `radiosity` / `doRadiosity` | `Shader` / `1` | **keep** | Preset row 14 owned; shader radiosity with AO is intended (vcsTrails=0 avoids VCS veil). |
| `radiosityAO` / `radiosityAOStrength` | `1` / `0.500000` | **keep** | AO-gated radiosity; current issue is tonemap/bloom brightness not radiosity strength. |
| `ssaoEnable` / `ssaoRadius` / `ssaoPower` | `1` / `1.0` / `2.0` | **keep** (enable preset-owned) | SSAO on; do not raise power (2.0 clamped safe range [0.5..4.0]); contrast fix comes from tonemap/grade. |
| `shadowMode` / `shadowContractEnable` | `1` / `0` | **keep** | Existing shadow contract state; no evidence it causes palette mismatch. |
| `sunShadowEnable` | `0` | **`0` (keep)** | Default off; out of scope for palette match. |
| `grainEnable` | `1` | **`1` (keep)** | Subtle film grain only. |
| `grainIntensity` | `0.015000` | **`0.008000`** | Old desert sky is very clean (std 2.3 on `desert1`); halving grain stops a noise veil over sky/facade while keeping texture. |
| `caIntensity` | `0.020000` | **`0.010000`** | Old refs are crisp (palms/CJ/signs); halve chromatic fringing to keep building signs readable. |
| `dofEnable` | `0` | **`0` (keep)** | Old refs are deep-focus (readable distant LV, crisp palms); DOF would blur targets. |
| `dofFocusDistance/Range/BokehRadius/MaxBlur` | `10 / 45 / 2.2 / 0.04` | **keep** (inert while off) | — |
| `godRaysEnable` | `1` | **`1` (keep)** | Subtle sun glow supports dusk refs; no visible shaft streaks in old refs. |
| `godRaysExposure` | `0.002500` | **`0.001500`** | Reduces additive sky/sun wash (cur sky brighter/flatter than old); keep glow subtle. |
| `sunShaftsEnable` | `0` | **`0` (keep)** | Old refs show no volumetric shafts. |
| `sunGlare` | `0` | **`0` (keep, preset-owned)** | Preset row 14 deliberately disables the additive flare that caused pink/yellow chroma speckles; old refs' taillight/sun glow is covered by bloom/god rays. |
| `motionBlurEnable` / `motionBlurStrength` | `1` / `0.001500` | **keep** | Negligible strength; old refs are static/crisp. |
| `smaaEnable` / `fxaaEnable` | `1` / `0` | **keep** | SMAA active per log (`SMAA-DIAG`), FXAA suppressed; mod AA is separate from GTA MSAA and not changed. |

---

## 3. Code-level defaults / preset row 14 proposals (proposals only, no edits)

1. **Preset row 14 ("Maximum (Default)"), `src/core/presets_table.cpp`**: change
   `envMapSize` 256 -> **512** and `envMapFarClipMult` 1.0 -> **2.0**. This restores the old
   reference build's reflection resolution/range (old-ref INI: 512 / 2.0) and removes the
   `[PresetOwn] key=envMapSize raw=256 ignored` behaviour where INI edits have no effect.
   Keep `colorFilter=Modern` (PBR lock), `sunGlare=0` (speckle fix), `smaaEnable=1`,
   `ivGradeEnable=1`, `vcsTrails=0`, `neoWaterDrops=0` unless separately changed.
2. **Fresh-boot defaults matching the old refs** (`src/core/main_config.cpp` read/ADD_IF_MISSING):
   - `tonemapAutoExposure` default currently `legacyIni ? 0 : 1`; for a fresh maxed INI this
     yields auto=1 and contradicts the cutscene/old-ref deterministic exposure. Propose
     default **0** (or persist `0` explicitly in generated INI) and keep the cutscene guard.
   - `tonemapBlackLift` default 0.0 -> **0.015-0.02** in fresh/missing-key path if the old-ref
     dark-shadow target is to be matched without hand editing (live INI key already explicit).
   - `tonemapOperator` default is already 0; `tonemapCurve*` already 0/0/0.5 — keep those.
   - `ivGamma` ADD_IF_MISSING is 1.0 (good); live 0.84 is a stale hand value, fixed by INI row.
   - `heightFogDensity` default in `menu_core.cpp` is 0.002 and `heightFogR/G/B` default 0
     (calibrated); the live 0.0032 / beige is the outlier, fixed by INI rows above.
   - `pbrIblAmbientWeight` default 0.5; live 0.35 is the outlier, fixed by INI row.
3. **PostGrade / FilmicGrading / Modern CF tint** (`Tonemap.hlsli`, `postfx_colourfilter_modern.cpp`):
   - Midday log shows `gradeLift=0.035` (`clouds*0.020 + (1-fogFactor)*0.015`), which lifts
     blacks by ~9/255 and contributes to lack of facade/sign depth. Propose lowering the lift
     coefficients (~half: `clouds*0.010 + (1-fogFactor)*0.008`), keeping the adaptive weight.
   - `FilmicGrading` highlight desaturation (`0.2 * smoothstep(0.7,1,luma)`) and warm
     shadow/highlight multipliers (`warmShadow 1.15/0.95/0.85`, `warmHighlight 1.1/1.02/0.9`)
     contribute to the current global warmth (+11.4 R-B day vs -14.2 old) and pale sky sat
     (0.39-0.49 vs 0.57-0.81). Propose reducing highlight desat to ~0.10 and warm tints
     ~50% (or gating warmth to low-sun timecycle only) so day sky stays saturated blue and
     dusk warmth stays in the sky/haze rather than a global sepia cast.
   - `ColourFilter_Modern` pass-1 `TINT_STRENGTH=0.35` multiplies the whole frame by the
     timecycle CF hue; logged warm tint `r=1.040 g=0.960 b=0.809` reddens blue sky. Propose
     lowering to ~0.20-0.22 (or normalising against sky blue) for the old-ref blue sky.
   - `TonemapLUT.hlsl` `OpAces20` has optional `ACES20_TOE_FLOOR` (ships 0, quadratic dark
     toe). Even if operator 2 is kept for A/B, enabling the toe floor (or not using ACES2)
     would stop dark-car crush; the primary recommendation remains `tonemapOperator=0`.
4. **`ivSaturation` / `ivCurves`**: either remove from INI/save or wire a real stage; today
   they are dead fields parsed/clamped/saved with no shader consumer. Do not use them as
   tuning knobs.
5. **Preset ownership UX**: `gamePreset=14` silently ignores INI keys for preset columns
   (`[PresetOwn]` receipts for `smaaEnable`, `ssaoEnable`, `ivGradeEnable`, `sunGlare`,
   `neoWaterDrops`, `envMapSize`, etc.). For "settings should actually apply", either propose
   `gamePreset=-1` (CUSTOM) when hand-editing the INI or keep row 14 as the single source of
   truth. This is likely what @731@ experienced as "settings set to don't change".
6. **Height fog hard cap** (`postfx_atmos.cpp` `kFogMax=0.15`): no change required if density
   is lowered per table; optionally make `maxFog` a config key (0..0.15) if finer dusk haze
   matching is needed.

---

## 4. Compatibility checks

**Cutscene pinned exposure / intro flash fix (must not break):**
- `tonemapAutoExposure=0` stays 0: in gameplay `autoExposureOn` is false; inside cutscenes the
  code already forces `autoExposureOn=false` and pins `sceneExposure=1.0`,
  `exposure=baseExposure` (GTA brightness slider only), pins `toeStrength=0.28`,
  `gradeContrast=1.15`, `gradeBrightness=0.070`, `gradeLift=0.012`, `gradeCurve=0.20`, holds
  the sticky cutscene latch, slew-limits CF tint, and skips height fog / IV grade / bloom /
  god rays on cutscene frames. None of the recommended keys re-enable auto exposure or add a
  per-frame timecycle dependency inside cutscenes.
- Changing `tonemapBlackLift` 0 -> 0.02 adds a constant `0.02*(1-c)` near-black lift (<=5/255)
  that is frame-constant and identical across cutscene subscenes; no boundary pop. It is the
  same order as the existing fallback default 0.015. If strict zero-change on cutscenes is
  wanted, clamp blackLift to 0 when `PostFxCutsceneActive()` in a code proposal, but not
  required for flash safety.
- Operator 0 / curves 0/0/0.5 are static per-frame functions; no temporal adaptation, no
  timecycle-driven swing. IV vignette/bloom (if changed) are skipped in cutscenes anyway.
- `tonemapMinExposure=0.15` remains within the loader clamp [-0.5..0.5] and runtime floor
  [0.15..1.0]; `tonemapMaxExposure=1.0` keeps the auto window neutral-inclusive.

**@748@ game-settings-untouched rule:**
- Every recommended change is in `E:\games\gtasa_skygfx_plus\skygfx.ini` `[SkyGfx]`/`[Ped]`
  (mod-side) or in code/preset defaults (mod-side). No recommendation alters GTA's saved
  `gta_sa.set` options (brightness, draw distance, MSAA, widescreen, resolution, frame
  limiter) or locks/overrides them.
- `baseExposure = max(0.3, CMenuManager__m_PrefsBrightness/256)` continues to read GTA's
  brightness slider as the user set it; we do not rescale or lock it. `usePCTimecyc` /
  `altTimecycEnable` are mod-internal timecycle flags, not GTA options. `smaaEnable` is the
  mod's SMAA pass, independent of GTA's MSAA; GTA MSAA stays user-controlled.

---

## Validation / checks performed

- `python` PIL/numpy ROI stats on 13 old refs + 7 current 2026-12 shots (global + ROI table
  above). Old refs measured: desert `Lk5sCHMrSI`, `b5xfjDMOvq`, `48nxwJm2Vz`; dusk
  `4F0k7BLjWv`, `qZl5IrXeic`, `csHSSqpDwy`, `8zItK5JKh1` (not used as dusk palette anchor:
  blue-stripe/neon case), `oFReA1SQTz`, `u9FF89Mze6`, `6CBFqp8vle`; day `N6fLXOGWeU`,
  `SmPSLkLdwt`; paint `xCjDBiQF9g`. Current: `Bokvx0a1b8`, `1RrGEbOdFs`, `Wal1mMMH1L`,
  `dZwXLmiHU9`, `xEEiYDpJ0Y`, `gcVRoENTJ7`, `8UDSs70QWa`.
- `cmp` live INI vs `configs\LA 1992.ini`: identical (8,152 B @ 21:33:07).
- `diff` live INI vs `skygfx.ini.bak_tonemap2_20261226`: only `tonemapMinExposure` and
  `vehEnvFallback/Mask/StrengthMode` differ (changed at 21:33 by another process).
- Code inspected read-only: `src/core/main_config.cpp`, `src/core/presets_table.cpp`,
  `src/render/postfx_colourfilter_modern.cpp`, `src/render/postfx_ivgrade_draw.cpp`,
  `src/render/postfx_atmos.cpp`, `src/render/postfx_finaleffects.cpp`,
  `src/render/postfx_fx_post.cpp`, `src/render/pipeline_ambient.cpp`,
  `src/render/vehiclePipe.cpp`, `src/render/vehicle_env.cpp`, `shaders/include/Tonemap.hlsli`,
  `shaders/ps/TonemapLUT.hlsl`, `shaders/ps/TonemapPass.hlsl`,
  `shaders/ps/VehiclePBR_Modern.hlsl`.
- Log receipts read from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`: `[Preset] applied=...14`,
  `[PresetOwn]`, `[IVGrade] op=2 ivTone=0 mask=0x7A`, `[Tonemap] TC/VAL/L1`,
  `[PostFX] DrawHeightFog density=0.00021 ... fogFracFar=0.150 ... colour=config (0.78,0.76,0.70)`,
  `[PostFX] ColourFilter_Modern grading r=1.040 g=0.960 b=0.809`, `[PBR-Ambient]` oscillation,
  `[BldSplatRoll]` foliage detail, `[SMAA-DIAG]`.
- Skipped: no source/shader/INI edits, no build, no taskkill, no game launches, no E:\games
  writes (read-only constraint). No in-game A/B screenshots could be captured in this lane;
  the INI table is the proposed validation set for the build/play lane.

Fix type: analysis | Duration: ~45m (read-only PIL/numpy measurement + config/log/code inspection) | Files: docs/reports/tonemap-config-ref-match.md
