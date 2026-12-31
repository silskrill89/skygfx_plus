# Interior/Daytime Washout Fix (postfx exposure floor)

## Root cause
`postfx_colourfilter_modern.cpp` night-exposure floor (around old L469-480) treated `sceneLuma==0.000` as "very dark night" and forced exposure up:

- `nightFactor = 1 - saturate((sceneLuma - 0.04) / 0.26)` => `sceneLuma=0.0` gives `nightFactor=1.0`.
- `autoExposureOn==false` (`tonemapAutoExposure=0`, static path) selected `nightTarget = 1/sceneExpMin = 1/0.5 = 2.0`.
- Condition `exposure < nightFloor` then clamped `1.182 -> 2.000`.

This fired on invalid/zero timecycle luma (`amb=(0,0,0) dir=(0,0,0) sceneLuma=0.000`), including interior (`interior=1`) and the reported daytime case (hour 10, Grove) where game/timecycle reported `interior=1` but luma was still zeroed. Result: 2x overexposure washout before IVGrade (and IVGrade gamma 0.70/exposure 1.10 amplified brightness further).

## Math / fix
In `src/render/postfx_colourfilter_modern.cpp`:
- Added validity gate: `sceneLumaValid = (sceneLuma > 0.001f)`.
- Night floor allowed only when `sceneLumaValid && !isInterior && !isCutscene` (real exterior night evidence). This blocks invalid/zero luma (measurement missing/shadow/zeroed timecyc) and blocks auto=0 interior/cutscene forcing.
- When blocked, exposure is left as computed (no forced 2.0). Existing clamp receipt kept; added throttled skip receipt with inputs.

Why safe for real night: real night exteriors have non-zero ambient (`sceneLuma` typically ~0.02-0.15), not 0.000, so floor still applies. Daytime/exterior with valid luma has `nightFactor` near 0 anyway.

## Fog audit (scope)
`src/render/postfx_atmos.cpp` (`DrawHeightFog`):
- Added interior skip (`CGame__currArea != 0`) before any state touch: enclosed rooms must not get outdoor distance/height fog haze.
- Added throttled skip receipt: `[HeightFog] SKIP interior=...`
- Added `fogFracFar` estimate + `interior` to draw receipt for next-run proof:
  `fogFracFar = clamp(1-exp(-effectiveDensity*max(0,distEnd-distStart)), 0, kFogMax)` (NaN/inf guarded).

Fog was not the primary washout source in the reported frame (tonemap mean jumped 0.318 -> 0.678); but interior skip prevents enclosed haze.

## Expected receipts next run
- Bad case (sceneLuma=0, auto=0, interior/day): no `night floor clamp`; instead
  `[Tonemap] night floor SKIP: exp=... floor=2.000 nightF=1.00 auto=0 sceneLuma=0.000 interior=1 cutscene=0 (invalid/zero luma or no exterior night evidence)`
- Real night exterior (valid luma, low): clamp may still log with `interior=0 cutscene=0`.
- Interior fog: `[HeightFog] SKIP interior=1 ...` (no DrawHeightFog draw).
- Exterior fog: `[PostFX] DrawHeightFog: ... fogFracFar=... interior=0 ...`

## Validation
- `tasklist | grep gta_sa`: no running gta_sa.
- `python tools/fast_build.py --fastest`: exit 0 (3.20s). 0 compiled, 96 up-to-date, 0 failed. MSBuild Release|Win32 incremental.
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,734,080 bytes (was 2,732,544), mtime 2026-12-25 23:09:24 UTC (Dec 25 23:09 local).

## Files changed (scope only)
- `src/render/postfx_colourfilter_modern.cpp` (night floor validity/evidence gate + skip receipt)
- `src/render/postfx_atmos.cpp` (interior fog skip + fogFracFar/interior receipt)
- `docs/reports/interior-washout-fix.md` (this report)
