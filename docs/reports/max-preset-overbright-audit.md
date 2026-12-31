# Max preset over-bright / milky audit (lane 4: postfx scope)

Scope: `src/render/postfx_radiosity*.cpp`, `postfx_ssao*.cpp`,
`postfx_colourfilter_modern.cpp`, `postfx_luminance.cpp`,
`postfx_ivgrade_draw.cpp`, `src/core/presets_table.cpp`.

Evidence base: run log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
23:24:35-23:27:04, build 2,735,616, pid 20320, preset
`Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`, `[IVGrade] op=2 ivTone=0
mask=0x7A`, live INI (`vcsTrails=1 trailsLimit=80 trailsIntensity=38
radiosity=Shader radiosityAO=1 radiosityRenderPasses=4
tonemapOperator=2 tonemapAutoExposure=0 tonemapMinExposure=0.054
tonemapBlackLift=0.002 tonemapCurveLows=0.029 tonemapCurveHighs=-0.186
tonemapCurveMid=0.277 ivGradeMask=127 ivExposure=1.10 ivGamma=0.70
ivDesaturation=0.03 ivVignetteIntensity=0.22 ivBloomIntensity=0.85`),
and code math (numeric transfer models, see receipts below).

> **Status: PRE-FIX evidence (verified 2026-12-26).** The run above predates the row-14 fixes:
> `vcsTrails` 1 → 0 (this lane), `doglare` 1 → 0 and `neoWaterDrops` 1 → 0 (later lanes). Current
> row 14 values are `vcsTrails=0, doglare=0, neoWaterDrops=0` — see
> `docs/reports/default-maxed-preset.md`. Verdict/action cells describing row-14 state as
> `1/1` (§1 rows 1-2, 10) are the pre-fix snapshot, not current code.

## Verdict table

| # | Effect (in scope) | State in run | Evidence | Verdict | Action |
|---|---|---|---|---|---|
| 1 | VCS radiosity/trails (`Radiosity_VCS`, 256x128 -> screen additive) | **ACTIVE every frame** because preset 14 sets `vcsTrails=1` | Log: `Radiosity: ff=1 vcs=1 doRad=1 mode=1 int=35 limit=120 passes=2`, `Radiosity_VCS_init: start`, `targets 256x128, composite screen 1920x1080`, pending init skipped once, then `Radiosity` breadcrumb repeats after the `ufb` WfStage sample every ~2 s (i.e. the pass runs **after** every WfStage receipt, so the sampled p99/mean exclude it). Code: `RadiosityBody` returns at the `vcsTrails` branch **before** `doRadiosity`/`radiosity=Shader`; `Radiosity_VCS` draws the blurred high-passed frame additively **twice**, BLENDFACTOR=127/255 each. | **CONTRIBUTING BUG (major), FIXED via preset default** | Row 14 `vcsTrails`: 1 -> 0 (see §1) |
| 2 | `Radiosity_shader` (PS path, AO-gated) | **DEAD** in this run (unreachable behind `vcsTrails=1`) | `postfx_radiosity_body.cpp:75-80` returns before `if(!config->doRadiosity) return;` and before `radiosity==1 -> Radiosity_shader`. No `[RadOut] path=PS`, no `[RadAOC]` in log. | Not contributing (never ran). With fix #1 it becomes the active radiosity. | Math audited: bounded, ≤ `intensity/255` = 35/255 = 0.137 per frame (weights normalized: sum = 1), AO multiply only darkens. Log tag un-starved (`radout_ps`) so the next run proves it. |
| 3 | `ColourFilter_Modern` tonemap (`TonemapLUT` op=2 ACES 2.0 + exposure + PostGrade) | **ACTIVE** | Log `WfStage`: 23:25:37 `cf_grade p99 .508 mean .256 -> cf_tonemap p99 .539 mean .360`; 23:25:47 `cf_grade .773/.355 -> cf_tonemap .648/.411`. `[Tonemap] VAL exp=0.509 toe=0.550 bl=0.0020 ct=1.10 br=0.070 lift=0.035 curve=0.36` (hour 7, sceneLuma .519). `ColourFilter_Modern grading: r=1.076 g=0.916 b=0.791 bright=0.949` (pass 1 is mild, slightly darkening). | **CONTRIBUTING BUG (minor/moderate), FIXED** | `gradeBrightness` no longer adds a flat +0.02..+0.07 sRGB offset in daylight (see §2) |
| 4 | `DrawIVGrade` (gamma .70 / exposure 1.10 / vig .22 / bloom .85 / desat .03) | **ACTIVE**, tone stage **neutralized** | Log once: `[IVGrade] op=2 ivTone=0 mask=0x7A`, `[IVGradeMask] mask=0x7F effective=0x7A applied=1`. `IVGradeEffectiveMask` clears `IVG_EXPOSURE|IVG_GAMMA` whenever a tonemap ran (`IVGradeTonemapOp` >= 0; here op=2 = TonemapLUT). Uploaded c0 = {exposure 1.0, desat .03, gamma 1.0}. `WfStage` ivgrade stage lowers the frame (`p99 .539->.523 mean .360->.310`). | OK (no double tonemap; net darkening) | none. (The `DrawIVGrade: gamma=0.70 exposure=1.10` log line prints the RAW config; the effective uniforms are neutral — cosmetic log ambiguity, not a bug.) |
| 5 | `DrawSSAO_Overhaul` (quarter-res temporal + blur + upsample, multiply composite) | ACTIVE | Log `DrawSSAO_Overhaul ENTER / composite raster=... aoOk=1 / completed successfully`. Composite: `SRCBLEND=ZERO, DESTBLEND=SRCCOLOR` => `dst = scene * ao`, AO in [0,1], white=no occlusion; output RT cleared white and validated (`aoOk`). | OK (multiply only darkens; cannot brighten) | none |
| 6 | `postfx_ssao.cpp` (legacy full-res SSAO) | Inactive (overhaul path chosen) | no legacy-path log lines; `DrawSSAO_Overhaul` runs | Inactive | none |
| 7 | Luminance measure / adapt / key (`postfx_luminance.cpp`) | Inactive | `tonemapAutoExposure=0` in INI; `[Tonemap-L1] ... auto=0`; `RunFrameExposure` only called when `autoExposureOn` | Not contributing | none |
| 8 | Tonemap sceneLuma=0 / cutscene / night-floor paths | Exercised (cutscene at 23:25:13) | `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000`; `VAL exp=0.898 toe=0.283 ... night=0.00 nfloor=0.00` (cutscene => `nightFactor=0`); `allowNightFloor = sceneLumaValid && !interior && !cutscene` so interiors/cutscenes cannot be lifted. | OK (hardened) | none |
| 9 | Grain filter (`grainFilter=1` in row 14) | ACTIVE | `WfStage` grain stage: `p99 .539 mean .360` identical before/after | OK | keep |
| 10 | `presets_table.cpp` row 14 extras (detailMaps/stochastic/doglare/neoWaterDrops/envMapSize=256/smaa 3/ped+stencil shadows) | ACTIVE | out of this lane's evidence; no wash receipt in log attributable to them | No change | keep; only `vcsTrails` changed |

## 1. VCS radiosity trails: the dominant additive veil

Dispatch (`postfx_radiosity_body.cpp:73-80`):

```cpp
if (config->vcsTrails && !legacyFaithful) {
    CPostEffects::Radiosity_VCS(config->trailsLimit, config->trailsIntensity);
    if (config->colorFilter == COLORFILTER_VCS) CPostEffects::Blur_VCS();
    return;                       // <- doRadiosity / radiosity==Shader NEVER reached
}
```

So with `vcsTrails=1` (Maximum row 14) the preset's own "Shader radiosity"
(`radiosity=Shader`, `doRadiosity=1`) and the AO gate (`radiosityAO=1`,
`radiosityAOStrength=0.5`) are dead code: the modern normalized radiosity is
replaced by the legacy VCS trail composite, even though the colour filter is
MODERN (`Blur_VCS` pairing is not applied).

Composite math (`postfx_radiosity_vcs.cpp:391-407`):
`[copy: target2 = 256x128 copy of frame, then D3DBLENDOP_REVSUBTRACT with
SRCBLEND=BLENDFACTOR(limit/2 = 80/2 = 40/255 = 0.157), i.e. target2 = max(0, frame - 0.157)]`
-> 4 ping-pong blur passes (each pass: fill target black, add 14 offset
triangles of the source with vertex colour 36/255 = 0.1412, ONE/ONE)
-> composite: `SRCBLEND=BLENDFACTOR, DESTBLEND=ONE, ADD`, BLENDFACTOR =
`min(intensity*4, 127)` = 127/255 = 0.498, drawn **twice** -> total
additive factor 0.996.

Measured blur-chain coverage (exact point-in-triangle test of the 14
`vcsIndices1` triangles at 256x128, mean coverage 6.9 layers = 6.9*36/255):

| pass | per-pass gain g | fb2 / high-passed frame |
|---|---|---|
| 1 | 0.974 | - |
| 2 | 0.974^2 | 0.948 |
| 4 (shipped) | 0.974^4 | **0.899** |

Resulting contribution per pixel (L = frame value, highpass = max(0, L-0.157)):

| L | highpass | additive (0.996*0.899*hp) | output |
|---|---|---|---|
| 0.30 | 0.143 | +0.128 | 0.43 |
| 0.50 | 0.343 | +0.307 | 0.81 |
| 0.70 | 0.543 | +0.486 | 1.00 (clipped) |
| 0.90 | 0.743 | +0.665 | 1.00 (clipped) |

That is a +0.13..+0.49 flat lift of everything above 0.157, full-screen, at
1/7.5 resolution, applied **after** the last `WfStage` sample (`ufb`
23:25:37.770, radiosity 23:25:37.770-783; same order every 10 s in the log
23:25:47/57, 23:26:07 ... 23:26:57). The logged final frame after tonemap/
ivgrade/heightfog was p99 0.508 mean 0.310 (good contrast); the VCS veil is
added on top of that and is invisible to the receipts. This matches the
screenshots: pale, low-contrast, "milky" midtones/highlights.

Fix: **preset default** - row 14 `vcsTrails` 1 -> 0. With `vcsTrails=0`
`Radiosity_shader` runs: iteration weights normalized to sum 1, composite
multiplier = `(intensity/255)*weight` with sum(weight)=1, so the frame total
is provably <= `intensity/255` = 35/255 = 0.137 of a blurred
`saturate(2c - limit)` buffer, further multiplied by
`lerp(1, max(ao, floor), 0.5)` (AO gate). Bounded ≤ 0.137 vs ≤ 0.90.

Not changed on purpose: the VCS composite gain itself stays as the previous
lane tuned it (two draws at 127/255). It is the authored VCS trail look and
is still used by `VCS PS2` (row 10); changing it would alter that legacy
preset's look. Note `compF = min(intensity*4, 127)` saturates for any
`trailsIntensity >= 32`, so the slider is a no-op above 32 (documented, not
changed - it only affects VCS trails users).

Logging side-fix: `dbglog_throttle("radout")` hashes to FNV-1a bucket 172,
the same bucket as `BldBlack` (every building frame) and `ufb_copy`, so the
`[RadOut] path=VCS` receipt was starved and never printed in any log today
(hence the pass looked "silent"). Tags split: `vcs_radout` (VCS),
`radout_ps` (shader), `radout_ff` (FF) - all three collide with no other
throttle tag. The next run with `vcsTrails=1` (e.g. VCS PS2) will print the
composite receipt (`bf_lim=40 bf_comp=127`), and the Maximum row will print
`[RadOut] path=PS int=35 lim=.. iter=4 wsum=1.875 addMax=0.137`.

## 2. `ColourFilter_Modern` PostGrade: daylight additive brightness (fixed)

`postfx_colourfilter_modern.cpp` (tonemap params, hour 7 sample):
`sceneLuma 0.519 -> adaptive = saturate((0.519-0.04)/0.26) = 1.0`,
`streetLights = 1.00`, `clouds = 1.00`, `fogFactor = 0.01`, `shadowNorm .388`:
`gradeContrast = 1.10`, `gradeLift = 0.035`, `gradeCurve = 0.36`,
`gradeBrightness = 0.02 + streetLights*0.05 = 0.070`.

The shader (`TonemapLUT.hlsl` / `TonemapPass.hlsl` `PostGrade`, not in this
lane's write scope) does:

```
c = c + lf*(1-c);  c = lerp(c, smoothstep-curve, 0.36);
c = (c-0.5)*ct + 0.5;  c += b;          // b = gradeBrightness * adaptive
```

so `b` is a flat **+0.07 sRGB additive offset applied after contrast**, active
exactly when `adaptive = 1` (daytime, sceneLuma >= 0.30) and 0 at night.
i.e. the term named "street lights provide fill in dark scenes" never acts in
a dark scene and adds 18/255 to every daylight pixel. Numeric transfer of the
full op=2 chain at exp = 0.509 (ACES2.0 -> sRGB -> PostGrade -> FilmicGrading
-> blackLift 0.002 -> PivotCurve lows .029/highs -.186/mid .277):

| graded linear in | before (b=0.07) | after (b=0 daylight) | pure tonemap (no PostGrade) |
|---|---|---|---|
| 0.00 | 0.051 | **0.002** | 0.002 |
| 0.10 | 0.219 | 0.148 | 0.187 |
| 0.20 | 0.350 | 0.281 | 0.305 |
| 0.50 | 0.576 | 0.519 | 0.498 |
| 0.80 | 0.693 | 0.650 | 0.611 |
| 1.00 | 0.746 | 0.704 | 0.662 |

Floors and low midtones were lifted 0.03..0.07 sRGB (8..18/255) on top of the
filmic curve -> grey-client. Matches the `WfStage` mean lift (`.256 -> .360`).

Fix: weight the fill by the dark-scene share `1 - adaptive`
(`darkShare`); daylight `b = 0`, dusk transition keeps a small fill, night is
unchanged (`b = gradeBrightness * adaptive` was already 0 there). Keeps the
user look keys untouched (tonemapCurveLows/Highs/Mid, blackLift, exposure
path, night floor, cutscene clamp). Expected effect: `WfStage cf_tonemap`
mean drops ~0.05 in daylight (0.360 -> ~0.31 on the 23:25:37 frame) and the
black floor returns to ~0.002.

Other tonemap pieces audited, no bug found:
- exposure: `base 1.0 * carcols 0.975 * sunDamp 0.938 * garage 1.0 *
  sceneExp 0.556 = 0.509`; floor `max(exp, 0.15)`; `auto=0` path no
  double-apply; neat/auto clamp widening and cutscene `<= 1.0` clamp present.
- sceneLuma=0 / interior / cutscene: `adaptive -> 0`, `nightFactor -> 0`,
  `allowNightFloor=false` for interior/cutscene; log confirms `nfloor=0.00`.
- pass 1 grading: `r=1.05..1.08 g=0.92 b=0.79 bright=0.945..0.949` (warm tint,
  slightly darkening, not a wash). `TINT_STRENGTH=0.35` fixed.
- PivotCurve / blackLift: user keys (LA1992), left untouched.

## 3. Defaults recommendation (row 14 `Maximum (Default)`)

| column | old | new | why |
|---|---|---|---|
| `vcsTrails` | 1 | **0** | hijacks the radiosity dispatch; ~0.90x high-pass additive veil; dead "Shader radiosity" + AO gate. Best PC (row 13) also has 0; VCS PS2 (row 10) keeps 1. |
| `radiosity`/`doRadiosity` | 1/1 | unchanged | with vcsTrails=0 this is the real normalized radiosity. |
| `ssaoEnable` | 1 | unchanged | multiply composite, only darkens. |
| `smaaEnable`/`smaaPreset` | 1/3 | unchanged | AA only. |
| `grainFilter` | 1 | unchanged | WfStage shows no luma change. |
| `ivGradeEnable` | 1 | unchanged | tone stage neutralized by precedence rule; net darkening. |
| `detailMaps`/`stochastic`/`doglare`/`neoWaterDrops`/`envMapSize` | 1/1/1/1/256 | unchanged | not evidenced as wash contributors in this lane's scope. |
| row 12 (`IV PC`), legacy/vanilla rows | - | untouched | as required. |

If the VCS trail afterimage look is ever wanted on the modern pipeline it must
be requested explicitly; it is not compatible with "Shader radiosity + AO"
because the dispatch returns before them. Doc drift note: `docs/reports/default-maxed-preset.md`
line 19 has since been drift-fixed to `vcsTrails=0` (it listed `1` when this audit
was written; out of this lane's write scope). Verified 2026-12-26.

## 4. Changes by file

- `src/core/presets_table.cpp` - row 14 `Maximum (Default)`: `vcsTrails`
  1 -> 0 with rationale comment. All other rows unchanged (IV PC row 12,
  Vanilla, Vanilla+QoL, Best PC, VCS PS2 untouched).
- `src/render/postfx_colourfilter_modern.cpp` - `gradeBrightness` weighted by
  `darkShare = 1 - saturate((sceneLuma - 0.04) / 0.26)` so the additive
  street-light fill is 0 in daylight; night unchanged.
- `src/render/postfx_radiosity_vcs.cpp` - throttle tag `radout` ->
  `vcs_radout` (collision with `BldBlack`/`ufb_copy` starved the receipt);
  composite math / gain untouched.
- `src/render/postfx_radiosity.cpp` - throttle tag `radout` -> `radout_ps`.
- `src/render/postfx_radiosity_body.cpp` - throttle tag `radout` -> `radout_ff`.
- `src/render/postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`,
  `postfx_luminance.cpp`, `postfx_ivgrade_draw.cpp` - audited, no edits.
- `docs/reports/max-preset-overbright-audit.md` - this report.

## 5. Validation

- `tasklist | grep -i gta_sa` -> no game process running (checked before build).
- `python tools/fast_build.py --fastest` -> attempt 1, **exit 0**,
  no errors/warnings in output; MSBuild Release|Win32 6.56 s;
  deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,739,712 bytes**,
  mtime 2026-12-25 23:37:32 UTC. Binary checked to contain the new tags
  (`radout_ps`, `radout_ff`, `vcs_radout` each 1 hit) -> edited TUs compiled
  in. No transient lock retries needed.
- `--check-shaders`: skipped (no shader files touched; shader compile step in
  the build reported 96 up-to-date, 0 failed).
- Not run: in-game verification (no game launch in this lane). Next run
  expectations: `[RadOut] path=PS ... iter=4 wsum=1.875 addMax=0.137`, no
  `[RadOut] path=VCS` line, `[WfStage] cf_tonemap` mean ~0.05 lower than
  before at the same hour, no radiosity-after-ufb veil.
