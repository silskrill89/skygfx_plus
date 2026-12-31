# Brightness / Balance Final Tuning (live INI)

**Lane objective:** Tame over-bright washed gameplay look (2026-12 screenshots 20:18-20:22) toward old-ref traits (warmer/richer, deeper contrast) by tuning effective live INI keys only; no source/build/taskkill.  
**Budget:** single-pass INI tuning + report; no code edits.  
**Date:** 2026-12-26

## Scope / safety
- Wrote ONLY: `E:\games\gtasa_skygfx_plus\skygfx.ini`, `E:\games\gtasa_skygfx_plus\configs\LA 1992.ini` (mirrored same values).
- Backup (confirmed before edit): `E:\games\gtasa_skygfx_plus\skygfx.ini.bak_final_20261226` (8479 B, 2026-12-26 20:26).
- Did NOT touch: source, shaders, build, game process, preset-owned columns (`detailMaps`, `stochasticTexturing`), `[PresetOwn]` (none present), pipeline/mode switches, intro-flash code paths.

## Evidence (before)
- Live log `skygfx_dbg.log` 20:21:31-20:22:34 (pid 10320, preset=14 bp=3 vp=10 cf=8 grade=1): `tcSkyTop=(77-81,154-169,228-236) tcSkyBot=(57-68,149-166,220-232)` (flat saturated blue, top≈bot), `pbrAmbientFloor=0.150 ambFloor=0.102 iblAmbW=0.35`, `ColourFilter_Modern grading r=1.048-1.054 g=0.957-0.963 b=0.799-0.806 tint=0.3`, `IVGrade desat=0.02 gamma=0.78 exposure=1.04 vig=(0.16,0.72,1.25) bloom=0.55`. Tonemap (from live INI): operator=2 ACES2.0, autoExposure=0, keyStrength=1.0, blackLift=0.002, curveHighs=-0.186 curveLows=0.029 curveMid=0.277, min/maxExposure 0.054/0.269.
- Current screenshots (2026-12, 20:18-20:22) vs old target refs (2026-06) pixel stats (PIL/numpy, thumbnail 640x360, luma=Rec709):

| Set | mean | p05 | p50 | p95 | contrast(p95-p05) | sat | skyLum | groundLum | sky RGB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Old refs (6: Lk5sCHMrSI/b5xfjDMOvq/4F0k7BLjWv/qZl5IrXeic/csHSSqpDwy/xCjDBiQF9g) | 0.280 | 0.104 | 0.280 | 0.501 | 0.397 | 0.311 | 0.348 | 0.257 | (0.301,0.358,0.388) |
| Current (8: TjoqxUhNxd/gpY8dENDlB/ltQwUmlkUD/VAL2n9QDVf/VsrY2ZIcF5/Z2iObtZuQC/xRohJcNA86/gbkIdWQfef) | 0.320 | 0.122 | 0.317 | 0.493 | 0.371 | 0.282 | 0.380 | 0.262 | (0.310,0.398,0.399) |
| Delta (current-old) | +0.040 | +0.018 | +0.038 | -0.008 | -0.026 | -0.028 | +0.031 | +0.006 | (+0.009,+0.040,+0.011) |

Read: current is brighter (mean/p50 +0.04), shadows lifted (p05 +0.018), lower contrast (-0.026), less saturated (-0.028), sky brighter and greener/cyan-biased (sky_g +0.040). Matches "bit too bright / washed flat pale / flat cyan sky / lime".

## Changes (effective keys only)

| Section | Key | Before | After | Rationale |
|---|---|---:|---:|---|
| SkyGfx | ambientMult | 0.985000 | 0.965000 | Slight global ambient pull-down (conservative). |
| SkyGfx | ambientFloor | 0.102000 | 0.092000 | Lower ambient floor -> deeper shadows. |
| Ped | ambientFloor | 0.102000 | 0.092000 | Keep ped ambient floor in step with SkyGfx floor (consistency; conservative). |
| SkyGfx | bloomIntensity | 0.500000 | 0.420000 | Less bloom haze/wash. |
| SkyGfx | ivBloomIntensity | 0.550000 | 0.450000 | Less IV bloom contribution. |
| SkyGfx | ivCurves | 1.530000 | 1.580000 | Slightly stronger contrast curve. |
| SkyGfx | ivDesaturation | 0.020000 | 0.000000 | Remove explicit desaturation (richer color). |
| SkyGfx | ivExposure | 1.040000 | 1.000000 | Remove IV over-exposure push. |
| SkyGfx | ivGamma | 0.780000 | 0.840000 | Darken mids (gamma<1 was brightening); conservative, not crushing. |
| SkyGfx | ivSaturation | -0.116000 | 0.020000 | Main color recovery (was actively desaturating). |
| SkyGfx | pbrAmbientFloor | 0.150000 | 0.135000 | Lower PBR ambient floor for deeper shadow base (kept >=0.13 for safety). |
| SkyGfx | tonemapBlackLift | 0.002000 | 0.000000 | Remove black lift for deeper blacks. |
| SkyGfx | tonemapCurveHighs | -0.186000 | -0.220000 | Pull highs down a bit more (tame bright wash). |
| SkyGfx | tonemapCurveLows | 0.029000 | -0.010000 | Stop lifting lows; slight deepen. |
| SkyGfx | tonemapCurveMid | 0.277000 | 0.180000 | Reduce mid lift (main washed-look lever). |

**Not touched (intentional):** `tonemapOperator=2`, `tonemapAutoExposure=0`, `tonemapKeyStrength=1.0`, `tonemapMin/MaxExposure`, `colorFilter=Modern/Enable=1`, `bldSkyReflect`, `ivVignette*`, `godRays*` (except none), `heightFog*`, `grainIntensity`, `caIntensity`, `motionBlur*`, `edgeSmooth`, `ssao*`, `smaaEnable`, `radiosity*`, `detailMaps/stochasticTexturing`, pipeline/preset/vehicle/building/water/shadow keys, all intro-flash-related code-owned behavior.

## Expected next-run receipts (verify after next launch)
- `[SysDump] ... floor=0.135 ambFloor=0.092 ...` (was 0.150 / 0.102).
- `[PostFX] DrawIVGrade: desat=0.00 gamma=0.84 exposure=1.00 vig=(0.16,0.72,1.25) bloom=0.45` (was desat=0.02 gamma=0.78 exposure=1.04 bloom=0.55).
- `[PostFX] ColourFilter_Modern grading: ...` still present; tint values may shift slightly with scene but CF pipeline unchanged.
- No change expected to: `bp=3 vp=10 cf=8 grade=1`, tonemap operator/autoExposure lines, intro cutscene gate receipts (`[CutsceneGate]`), shadow/smaa/ssao state.

## Visual expectation (conservative)
- Lower mean/p50/p05 luminance and deeper shadows (target direction: -0.02..-0.04 mean vs current), slightly higher contrast, higher saturation (recovering the -0.028 sat deficit), less haze.
- Should reduce "washed flat pale / lime grass" feel by removing IV desat/negative saturation and mid lift.
- **Will NOT fully fix** flat cyan sky gradient (see below) — sky hue/gradient is timecycle-driven.

## Code/data proposal (NOT applied; needs code or timecycle data)
1. **Flat cyan sky (tcSkyTop≈tcSkyBot, both blue):** SysDump shows near-identical top/bottom sky channels (e.g. top 77,154,229 vs bot 59,152,222). INI cannot create a horizon gradient. Proposal (code lane): in sky/atmosphere pass, blend a horizon tint toward `tcSkyBot`/sunset warmth based on view angle and time-of-day, or expose/boost sky gradient curve; alternatively audit timecycle sky-bottom values for morning presets (data). Verify by SysDump `tcSkyTop/tcSkyBot` delta and screenshot sky RGB gradient.
2. **If still washed after this pass:** next safe INI step is `tonemapCurveMid` 0.180 -> 0.120 and/or `ivGamma` 0.840 -> 0.860, but do only after next-run screenshot/log confirmation to avoid over-darkening interiors/night.
3. **Lime grass / cyan ambient tint:** partly timecycle sky/ambient color (tcAmb has near-zero G/B channels at morning). Code-side: vegetation albedo/ambient tint balance or timecycle ambient green bias audit; not an INI-only fix.

## Rollback
```bat
copy /Y "E:\games\gtasa_skygfx_plus\skygfx.ini.bak_final_20261226" "E:\games\gtasa_skygfx_plus\skygfx.ini"
```
(Then also restore `configs\LA 1992.ini` from git if desired: `git -C C:\Dev\shaisse_hub\skygfx_plus restore --source=HEAD -- "configs/LA 1992.ini"` — but only if orchestrator approves; I did not run git.)

## Fix type: tuning | Duration: ~25 min | Files: E:\games\gtasa_skygfx_plus\skygfx.ini, E:\games\gtasa_skygfx_plus\configs\LA 1992.ini

