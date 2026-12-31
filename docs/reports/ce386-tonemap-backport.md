# CE 3.8.6-style HDR tonemap backport (RW D3D9 postfx)

Date: 2026-12-26
Lane: implementation (shader/cpp/report only). No INI/menu/preset/config edits, no build/deploy/taskkill.

## Objective
Backport CryEngine 3.8.6 `HDRPostProcess.cfx` tone-mapping behaviors onto the existing RenderWare 3.6 / D3D9 LDR postfx path (Modern colour filter), preserving the current default look (`tonemapOperator=0` Hable, `tonemapAutoExposure=0`) and cutscene determinism.

## CE reference (source of truth)
- CE5 on-disk: `E:/SDKs/CRYENGINE-5/Engine/Shaders/HWScripts/CryFX/HDRPostProcess.cfx` (CE 3.8.6 tree not on disk; formulas/anchors match prior-doc CE3.8.6 notes).
- Key CE functions/lines (CE5): `HDRSampleLumInitialPS` :173, `HDRSampleLumIterativePS` :212, `HDRCalculateAdaptedLumPS` :239, `ComputeExposure` :265, `FilmMapping` :282, `HDRFinalScenePS` :356.
- Constants verified: Filmic `ShoStren=0.22`, `LinStren=0.30`, `LinAngle=0.10`, `ToeStren=0.2`, `ToeNum=0.01*HDRFilmCurve.z`, `ToeDenom=0.30`; sRGB exact OETF (`<0.0031308 ? 12.92*c : 1.055*pow(c,1/2.4)-0.055`); eye/range adaptation `1-exp(-speed*dt)` defaults `eyeSpeed=1.0`, `rangeSpeed=4.0`; EV100 `log2(illum*LIGHT_UNIT_SCALE*100/330)` with scene-key compensation and clamp.

## What changed (file:line)

### 1) Log-luminance geometric mean (CE sample+reduce)
- `shaders/ps/LuminanceReduce.hlsl:1-67` — replaced arithmetic luminance average with CE-style log-average: per tap `accLog += log(max(Lum(c),0.0) + 1e-6)` (CE `log(fLum + 1e-6)`), output `logAvg` in `.r/.a`. Added finite guard (bad log -> `log(1e-4)`). RGBA written so range channel plumbing exists (no g-buffer illuminance in RW/D3D9, range mirrors luminance).
- `shaders/ps/LuminanceAdapt.hlsl:1-91` — averages 8x8 log values (log domain = geometric mean, CE iterative reduce), then `exp()` to linear (CE final 1x1 step). Finite/positive guards on measured/prev/adapted (`NaN/Inf/<=0` -> safe fallback). Result: adapted luminance is geometric-mean (less dominated by tiny highlight pixels) and NaN-safe.

### 2) CE exponential eye adaptation (dt-normalized, eye+range channels)
- `shaders/ps/LuminanceAdapt.hlsl:38-91` — CE adaptation form: `max(0, prev + (cur-prev)*speed)` with separate speeds: `.rgb/.r` uses eye speed (`c0.x`), `.a` uses range speed (`c0.y`, default falls back to eye). Stores linear adapted luminance in `.r` (tonemap input) and adapted range in `.a`.
- `src/render/postfx_luminance.cpp:503-533` — new `ComputeCEAdaptSpeeds()` computes CE factors: `eye = 1-exp(-eyeRate*dt)`, `range = 1-exp(-rangeRate*dt)`; defaults map `tonemapAdaptSpeed` (config default 0.12) -> CE eyeRate 1.0/s, rangeRate 4.0/s (CE ratio 4:1). Dark-adaptation half-rate stabilizer retained on eyeRate (stability; does not affect auto=0). dt unavailable -> legacy per-frame hysteretic speed. Throttled receipt `[Tonemap] dt-adapt CE ...`.
- `src/render/postfx_luminance.cpp:589-666` — `RunFrameExposure(float eyeSpeed, float rangeSpeed)` packs `c0={eye,range,0,0}`; clamps [0,1]; range defaults to eye. LumAudit receipt now logs `eye/range`.
- `src/render/postfx_colourfilter_modern.cpp:437-468` — caller uses `ComputeCEAdaptSpeeds()` when dt-normalized active; legacy `HystereticAdaptSpeed()` fallback when dt unavailable. Passes both speeds to `RunFrameExposure(eyeFrame, rangeFrame)`.
- `src/render/postfx_internal.h:251-272` — updated seam declaration (`RunFrameExposure` 2-arg + `ComputeCEAdaptSpeeds`).

### 3) CE EV100 exposure model (LDR-calibrated, optional) + CE legacy key mode retained
- `shaders/include/Tonemap.hlsli:105-192` — `Tonemap_UnifiedExposure` documents/maps CE exposure modes. Default (`CE_EV100_EXPOSURE=0`): CE legacy mode 2 (Krawczyk scene key), formula-identical to previous code: `key = 1.03 - 2.0/(2.0 + log2(lum+1.0)); autoExp = clamp(key/lum, minE, maxE)` (matches CE `HDRPostProcess.cfx:287-292`). Optional (`CE_EV100_EXPOSURE=1`, compile-time, off by default): CE EV100-shaped formula calibrated for 0..1 LDR luminance proxy (`LIGHT_UNIT_SCALE_LDR=12.0`), with CE scene-key compensation term and clamp to configured min/max exposure window. Auto=0 path unchanged (no auto branch runs); grading `sceneLuma` still follows measured adapted lum when auto is on.

### 4) HDR range adaptation / scotopic boost
- `shaders/ps/LuminanceAdapt.hlsl` stores adapted range in `.a` (plumbing). Full CE CPU-side range rescale (`m_fAdaptedSceneScale = clamp(rangeAdaptMax/lum, 1, rangeAdaptMaxRange*scotopic)`) is **not force-applied** in LDR path because we have no FP16 HDR scene/bloom targets to rescale before tonemap; applying it as a blind exposure multiply risks brightening/clipping. Implemented as safe plumbing + documented formula/constants for a future HDR-target pass. Default output unchanged.

### 5) Hable / FilmicTonemap verification (operator 0)
- `shaders/include/Tonemap.hlsli:261-298` (`FilmicTonemap`) matches CE `FilmMapping` constants: `A=0.22 (ShoStren)`, `B=0.30 (LinStren)`, `C*B=0.10*0.30=0.03 (LinAngle*LinStren)`, `D=ToeStren` (adaptive, CE default 0.2; we clamp [0.18,0.55] by timecycle), `E=0.01 (ToeNum)`, `F=0.30 (ToeDenom)`, form `((x*(A*x+C*B)+D*E)/(x*(A*x+B)+D*F)) - E/F`. 
- **Delta (intentional, preserved):** white-point normalization uses RAGE-style `W=4.0` (`*1.372511 = 1/FilmicTonemap(4.0,0.20)`) instead of CE's `HDRFilmCurve.w`-relative normalization (`/compressedCol.w`, default w=1.0). Changing this would shift brightness/contrast; kept to avoid regression.
- **Delta (existing):** toe `D` is timecycle-adaptive (stability/scene intent) vs CE fixed 0.2.
- Operator 0 remains CE Hable path; operator 2 ACES2.0 untouched.

## Formula mapping (CE -> ours)

| CE 3.8.6 (HDRPostProcess.cfx) | Our implementation | Notes |
|---|---|---|
| `log(fLum+1e-6)` accumulated, avg in log, `exp()` on final | `LuminanceReduce`: log-avg per tile; `LuminanceAdapt`: avg log, `exp()` to linear | 2-pass (8x8 -> 1x1) instead of CE 4x4 iterative chain; same geometric-mean result |
| `vNewAdaptation = max(0, vAdapted + (vCurrent-vAdapted)*ElapsedTime.yyzz)` | `adaptedLum = max(0, prev + (meas-prev)*eyeS)`, range uses `rangeS` | Linear EMA; same fixed point as CE |
| `ElapsedTime.y = 1-exp(-eyeSpeed*dt)`, `.z = 1-exp(-rangeSpeed*dt)` | `ComputeCEAdaptSpeeds`: `1-exp(-eyeRate*dt)`, `1-exp(-rangeRate*dt)` | dt-normalized CPU-side; defaults 1.0/4.0 s^-1 at config 0.12 |
| eye=RGB, range=A | lum=R (and RGB), range=A | No g-buffer illuminance; range mirrors lum (plumbing) |
| EV100 + scene-key compensation, clamp EV100 0.05..0.8 | `CE_EV100_EXPOSURE` (off) LDR-calibrated EV100 path; default CE legacy Krawczyk key | LDR/no-illuminance limit; legacy key is CE mode 2 (identical) |
| Hable filmic curve constants + sRGB OETF | `FilmicTonemap` constants identical; `LinearToSRGB` exact IEC sRGB | White-point norm differs (RAGE W=4 vs CE W=1) — documented |
| HDR range adapt / scotopic | range channel stored; formula documented; not force-applied in LDR | No FP16 scene target to rescale |

## HDR/LDR limits (explicit)
- Scene is LDR A8R8G8B8 (`pRasterFrontBuffer`) before tonemap; highlights already clipped before measurement/tonemap (structural, see `docs/reports/cryengine-postfx.md`).
- No g-buffer illuminance/reflectance -> CE illuminance path approximated/unavailable; range channel mirrors luminance.
- No FP16 HDR bloom/scene rescale -> CE range adaptation/scotopic not applied as scene-scale multiply.
- EV100 physical units not native; EV100 path is LDR-calibrated and off by default.

## Safety / invariants preserved
- `autoExposureOn=false` default path unchanged; cutscene forces `autoExposureOn=false` and pins exposure (existing `postfx_colourfilter_modern.cpp` cutscene policy preserved).
- `legacyFaithful` untouched.
- NaN/Inf/neg guards in Reduce/Adapt/Exposure (SM3.0-safe comparisons, `max` NaN pattern retained).
- No new per-frame log floods: new logs are `dbglog_throttle` gated (`adapt_dt_ce`, existing `lum_audit`).
- No state leaks: sampler/RT restore paths unchanged; adapt pass still clears/restores as before.
- No INI/menu/preset/game-settings changes.

## Validation
- `python tools/fast_build.py --check-shaders` => **113 passed, 0 failed** (3.24s, all shaders valid). Includes `LuminanceReduce.hlsl`, `LuminanceAdapt.hlsl`, `TonemapPass.hlsl`, `TonemapLUT.hlsl` and dependents.
- `cl /Zs` (requested): not executed with project toolchain in this shell (PATH has VC98 `E:\tools\VC98\Bin\CL.EXE`; VS2022 vcvars invocation from bash mangled flags). No C++ syntax issues observed by inspection; changes are limited to scoped functions/signatures.
- No build/deploy/taskkill performed.

## Recommended INI / boot values (for CE 3.8.6 spec; do not apply here)
- Keep default stable look: `tonemapOperator=0`, `tonemapAutoExposure=0` (current ref-tuned).
- For CE-style auto exposure experiment (opt-in): `tonemapAutoExposure=1`, `tonemapAdaptSpeed=0.12` (maps to CE eye 1.0/s, range 4.0/s), `tonemapKeyStrength=1.0`, `tonemapMinExposure=0.15` (matches shader/CPU floor), `tonemapMaxExposure=1.0`, `tonemapBlackLift=0.02`.
- Do not enable auto exposure in cutscenes (code already forces off).
- Optional future compile toggles (code, not INI): `CE_EV100_EXPOSURE=1` for LDR-calibrated EV100; scotopic/range-scale only after FP16 HDR target exists.

## Residual / follow-ups
- Add real CE EV100 with physical illuminance when/if an HDR luminance/illuminance source exists.
- Add CPU readback-free range adaptation once HDR scene target exists (CE `m_fAdaptedSceneScale`).
- White-point normalization delta (W=4 RAGE vs CE W=1) can be made configurable if a CE-exact look is desired (would change brightness).

Fix type: feature-port | Duration: ~1 session | Files: shaders/include/Tonemap.hlsli, shaders/ps/LuminanceReduce.hlsl, shaders/ps/LuminanceAdapt.hlsl, src/render/postfx_luminance.cpp, src/render/postfx_colourfilter_modern.cpp, src/render/postfx_internal.h, docs/reports/ce386-tonemap-backport.md
