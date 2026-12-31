# CryEngine PostFX/HDR pipeline → our stack

Read-only CE-lane extraction, 2026-12-20. No `src/` or `shaders/` edits.

Verification tags used below:

- **[V-CE5]** verified by reading the CE5-era tree on disk (`E:/SDKs/CRYENGINE-5`), with `file:line`.
- **[PRIOR-DOC]** CE 3.8.6 line numbers quoted from the earlier parity matrix
  (`E:/dev(dave)/skygfx_plus_expIV/docs/plans/2026-10-25-cryengine-parity-matrix.md`);
  that tree is no longer on disk, so these anchors could not be re-read.
- **[V-RAGE]** verified in GTA V source, as recorded in `docs/reports/rage-source-tonemap.md`
  and `docs/reports/rage-renderer-integration.md`.
- **[V-PROJ]** verified in this project.
- **[U]** unverified / not in the available source.

## 0. TL;DR

1. **No CE 3.8.x source tree exists on this machine.** `docs/reports/cryengine-source-inventory.md:8-12`
   says so explicitly: the only renderer/shader sources are CE1 (Far Cry), a CE2 Mod SDK without
   renderer or shaders, and the CE5-era (2016 fork) snapshot - three byte-identical copies plus a
   code-only subset. All direct CE quotes below are therefore **CE5**; CE 3.8.6 line anchors are
   reused from the prior parity matrix and tagged `[PRIOR-DOC]`.
2. CE's HDR chain is **FP16 end-to-end** (`$HDRTarget` = `R16G16B16A16F`, `D3DHDRRender.cpp:178-243`),
   with log-luminance measurement, exponential eye adaptation, an **EV100 photographic exposure
   model**, scene-range/scotopic rescaling, a quarter-res dual-Gaussian bloom, and one final pass
   that fuses exposure, bloom mix, saturation/balance, filmic curve, sRGB, sun shafts, colour-chart
   grading and dithering (`HDRPostProcess.cfx:282-394`).
3. Our chain is much more **modular and configurable** (6 tonemap operators + LUT, mip-chain bloom,
   SMAA/FXAA, timecycle-driven grading), but it is **LDR between passes**: the camera raster is
   A8R8G8B8 and `pRasterFrontBuffer` is the HDR carrier, so highlights are clipped before the
   tonemap (`postfx.cpp:3986-3999`). That is the single biggest structural difference.
4. Our tonemap already ports CE's Hable curve (`TonemapPass.hlsl:72-87`) and a RAGE-verified
   filmic operator (`:108-131`), but the **exposure model is a heuristic** (`key/lum`,
   `:291-308`), grading is split across three stages, and there is **no output dither**.
5. Highest value/effort ports: **output dither** (XS), **log-luminance + NaN guards** (XS),
   **analytic height-fog integral + sun lobe** (S-M), **EV100 exposure + range adaptation** (S),
   **sun-shaft occlusion mask + two-pass blur** (S-M). DOF near/far + min-CoC and motion-blur
   reconstruction are M-L with lower payoff (both default off).

## 1. CE pipeline, stage by stage

**Naming note.** The brief names `PostProcess.cfi` and `HDRPipeline`. Neither is a CryEngine file
in the trees on disk: CE5 ships `PostEffectsLib.cfi` (the PostFX helper library, used throughout
this report), and the only `HDRPipeline` on disk is the DirectX SDK sample
(`E:/SDKs/Microsoft DirectX SDK (June 2010)/Samples/C++/Direct3D/HDRPipeline/`), which is not
CryEngine code. CE's HDR pipeline lives in `D3DHDRRender.cpp`, `GraphicsPipeline/*` and
`HDRPostProcess.cfx`.

### 1.1 HDR render targets

`D3DHDRRender.cpp:178-243` **[V-CE5]**:

- `$HDRTarget` is `eTF_R16G16B16A16F` (`:178`, `:182`); the comment on `:178` says R11G11B10
  precision/range is *not* enough for darks vs good blooming.
- Half/quarter/eighth/sixteenth scaled HDR targets (`:186-210`).
- Bloom scratch is `R11G11B10F` at quarter res: `$HDRTempBloom0/1`, `$HDRFinalBloom` (`:201-203`).
- 1x1 adapted-luminance ping-pong set, 8 entries, `R16G16F` (`:212-216`).
- 1x1..512x512 tone-map reduction chain, `R16G16F`, first target has `FT_STAGE_READBACK`
  (`:236-243`).
- Velocity buffers and 20x20 velocity tiles (`:221-224`); DOF near/far layers and min-CoC
  pyramid (`:226-233`).

### 1.2 Luminance measurement

`HDRPostProcess.cfx:173-206` **[V-CE5]** (`HDRSampleLumInitialPS`):

```hlsl
half fLum = GetLuminance(cTex.rgb);
vLumInfo.x += log(fLum + 1e-6);                      // Luminance
vLumInfo.y += log(fLum / baseColorLum * PI + 1e-6);  // Illuminance
```

- 4 taps on a rotated grid (`AutoExposure.cpp:85-93`), g-buffer albedo/reflectance used to
  estimate illuminance; emissive surfaces get a fixed 0.2 reflectance so the sky does not
  destabilize adaptation (`HDRPostProcess.cfx:187-195`).
- Iterative reduction averages 4 taps per step in **log space** and only exponentiates on the
  final 1x1 write (`HDRPostProcess.cfx:212-233`, `exp` at `:229`; `AutoExposure.cpp:98-131`).

This produces a **geometric mean** luminance, not an arithmetic mean.

### 1.3 Eye adaptation

`HDRPostProcess.cfx:239-258` **[V-CE5]** (`HDRCalculateAdaptedLumPS`):

```hlsl
half4 vNewAdaptation = max(0, vAdaptedLum + (vCurrentLum - vAdaptedLum) * ElapsedTime.yyzz);
```

- `ElapsedTime` is `(dt, 1-exp(-eyeSpeed*dt), 1-exp(-rangeSpeed*dt), 0)` computed on the CPU
  (`AutoExposure.cpp:165-171`, legacy `D3DHDRRender.cpp:743-753`). The `.yyzz` swizzle means
  RGB channels adapt at eye speed, A/range channels at range speed.
- Camera cuts / disabled temporal effects snap (`v[1]=v[2]=1`, `D3DHDRRender.cpp:749-753`).
- Defaults: `r_HDREyeAdaptationSpeed = 1.0`, `r_HDRRangeAdaptationSpeed = 4.0`
  (`RendererCVars.cpp:1319`, `:1328`).

### 1.4 Exposure model (EV100)

`HDRPostProcess.cfx:263-280` **[V-CE5]** (`ComputeExposure`):

```hlsl
half EV100 = log2(fIlluminance * LIGHT_UNIT_SCALE * 100.0 / 330.0);
EV100 -= ((clamp(log10(fIlluminance * LIGHT_UNIT_SCALE + 1), 0.1, 5.2) - 3.0) / 2.0) * HDREyeAdaptation.z;
EV100 = clamp(EV100, HDREyeAdaptation.x, HDREyeAdaptation.y);
float maxLum = 1.2 * exp2(EV100) / LIGHT_UNIT_SCALE;
return 1 / maxLum;
```

That is the saturation-based film-sensitivity model at ISO 100 with lens factor q=0.65,
plus a scene-key compensation. `HDREyeAdaptation` defaults to `(0.05, 0.8, 0.9)` and the film
curve to `(1,1,1,1)` (`3dEngine.cpp:265-269`, fed through `GetHDRSetupParams`
`3dEngine.cpp:2724-2731`).

A legacy mode (`r_HDREyeAdaptationMode == 2`) uses Krawczyk's scene-key estimator instead
(`HDRPostProcess.cfx:287-292`).

### 1.5 HDR range adaptation / scotopic boost

`D3DHDRRender.cpp:771-825` **[V-CE5]**: from the 1x1 luminance (a CPU-side value; the
readback path is stubbed to zeros in this snapshot at `:786-790`, but the rescaling below is live),

- `m_fAdaptedSceneScale = clamp(CV_r_HDRRangeAdaptMax / lum, 1, CV_r_HDRRangeAdaptMaxRange * scotopic)`
  (`:805-806`);
- scotopic scale lerps toward 2x when average luminance < 0.01 (`:799-801`);
- a separate scale for the light buffer (`:810-812`).

This keeps the HDR range bounded before bloom/tonemap and opens up the darks at night.
The readback is a CPU stall in CE5; a GPU-only version can sample the 1x1 adapted texture.

### 1.6 Bloom

`Bloom.cpp:13-99` **[V-CE5]** + `HDRPostProcess.cfx:141-165` **[V-CE5]**:

- Approximates `(1-r)^4` as a sum of two Gaussians:
  `0.0174*G(σ1=sqrt(0.008)) + 0.192*G(σ2=sqrt(0.0576-0.008))` (`Bloom.cpp:18-21`;
  same constants in `D3DHDRRender.cpp:830-834`).
- Four separable passes at **quarter resolution**: H, V for lobe 1, then H, V for lobe 2;
  the last pass composes `(0.0174*bloom0 + 0.192*bloom1)/(0.0174+0.192)`
  (`HDRPostProcess.cfx:158-162`; pass wiring `Bloom.cpp:39-98`).
- 15-tap kernel with binomial weights 153..48620 and weight sum 262106
  (`HDRPostProcess.cfx:145-146`).
- Bloom is mixed into the HDR colour by `lerp(cScene, cBloom, saturate(HDRBloomColor.rgb))`
  before the tonemap (`HDRPostProcess.cfx:294`), i.e. an energy-preserving mix, not an add.

### 1.7 Tonemap operator and grading order

`HDRPostProcess.cfx:282-311` **[V-CE5]** (`FilmMapping`) is the whole order:

1. exposure (`:285`),
2. bloom mix (`:294`),
3. **saturation** around luminance (`:297-298`),
4. **colour balance** (`:299`),
5. Hable filmic curve (`:301-305`),
6. exact sRGB OETF (`:307-308`).

Then `HDRFinalScenePS` (`HDRPostProcess.cfx:356-394`) adds, after the tonemap:

7. sun shafts: `OUT.Color.rgb += sunshafts * SunShafts_SunCol * (1 - OUT.Color.rgb)` (`:382`),
8. colour-chart grading (`:383-385`),
9. triangular dithering in sRGB space (`:340-351`, applied `:387`),
10. FXAA luma into alpha (`:389-391`).

So CE grades **partly before** the curve (saturation/balance) and **partly after** sRGB
(colour chart). Vignetting is applied in linear HDR before exposure (`:294`, `:360`).

### 1.8 Colour-chart grading

`PostEffectsLib.cfi:258-283` **[V-CE5]** (`TexColorChart2D`): a 16-slice 2D-unwrapped 3D LUT,
two texture taps plus slice lerp. It runs in the final tonemap (`HDRPostProcess.cfx:383-385`)
and optionally in the sun-shaft display (`Sunshafts.cfx:244-246`).
The older parametric grading path (levels, photo filter, selective colour, matrix) survives in
`PostEffectsGame.cfx:982-1069`, but `CColorGrading::Preprocess` is deprecated
(`PostEffects.cpp:272-276`). Default `r_ColorGradingCharts = 1` (`RendererCVars.cpp:2067`).

### 1.9 Depth of field

`DepthOfField.cpp:20-259` **[V-CE5]**:

- Shirley concentric disk mapped to an **aperture polygon** (`NGon_Rad`, `ToUnitDisk`,
  `:14-46`), f/8, 8 blades.
- CoC parameters packed per view (`:54-88`); scene copy for later compositing (`:91`).
- Downscale into near/far HDR layers + CoC (`:103-128`), then a **min-CoC tile pyramid**
  (`TileMinCoC`, `:130-151`).
- 7x7 bokeh gather (`:156-194`), 3x3 refinement (`:198-235`), composite (`:238-259`).

Near and far fields are separate layers, so foreground and background blur never mix.

### 1.10 Motion blur

`MotionBlur.cpp:14-194` **[V-CE5]**:

- Motion scale from shutter speed (default `r_MotionBlurShutterSpeed = 250`, i.e. 1/250 s)
  divided by frame time (`:14-25`, `RendererCVars.cpp:1583`).
- Reprojection with previous view-proj (`:46-49`), velocity pack from depth + object velocity
  (`PackVelocities`, `:56-101`).
- Velocity tile max, then neighbourhood max (`:104-163`), classic McGuire-style reconstruction.
- Final gather with `ONE / ONE-MINUS-SRC-ALPHA` blending into the HDR target (`:165-194`).

### 1.11 Sun shafts

`Sunshafts.cpp:41-145` **[V-CE5]** + `Sunshafts.cfx:126-252` **[V-CE5]**:

- Mask pass from downscaled depth × HDR colour (`SunshaftsMaskGenPS`, `:126-143`); alpha
  stores `1-depth`, so sky is visible and geometry occludes.
- Two radial-blur passes with 8 linear-weight taps `(1-i/8)`, first with
  `PI_sunShaftsParams.x = 0.1`, then `0.025` (`SunShaftsGenPS`, `:145-196`; CPU params
  `Sunshafts.cpp:114`, `:137`).
- Sun-distance falloff `saturate(1 - length(...)*attenuation)` (`:157`).
- Display uses a soft-light blend and `screen + shafts*color*(1-screen)` (`:199-252`).
- In CE5 the default composite path is the tonemap's LDR blend (`HDRPostProcess.cfx:382`).

### 1.12 Height fog / volumetric fog

`HDRPostProcess.cfx:887-925` **[V-CE5]** dispatches `FogPassPS`, which either samples the
volumetric 3D fog texture or the analytic global fog. The analytic exponential integral is
`VolumetricFog.cfi:385-565` **[V-CE5]**; the radial sun term is `VolumetricFog.cfi:75`:

```hlsl
const half radialSize = exp2(dot(normalize(cameraToWorldPos), vfSunDir.xyz) * -radialSizeCtrl + radialSizeCtrl);
```

It integrates the exponential height density along the view ray (closed form, `exp2/log2`
only), then applies sun in-scatter and extinction. This is the one CE fog recipe the prior
docs call "the single highest-value change" for us
(`docs/reports/cryengine-prior-knowledge.md:75-77`).

### 1.13 Final composite order (CE5)

`CStandardGraphicsPipeline::ExecuteHDRPostProcessing` order
(`StandardGraphicsPipeline.cpp:480-553`, called from `:763`):

```
scene → DOF (:480) → motion blur, velocity gather (:482)
      → half/quarter downsample (:501-511) → auto exposure (:514)
      → bloom, quarter res (:516)
      → sun shafts, mask + 2 radial passes (:551)
      → tonemap composite (:553; HDRPostProcess.cfx:356-394:
        vignette, bloom mix, exposure, sat/balance, filmic, sRGB,
        sun shafts, colour chart, dither, FXAA luma)
      → AA (PostAA stage)
```

DOF/MB/bloom/sun shafts all run in HDR before the tonemap; only the sun-shaft blend and the
colour chart are post-tonemap.

## 2. Our pipeline (for the mapping)

Order in `CPostEffects::ColourFilter_switch` (`postfx.cpp`) **[V-PROJ]**:

1. pre-tonemap FX group: SunShafts → DOF → Bloom (`:5119-5139`),
2. colour filter / Modern path (`:5216-5264`; Modern at `:5240-5245`):
   timecycle tint pass (`ColourFilter_Modern`, `:2320-2424`) →
   luminance measure + eye adapt (`:2426-2442`, `:1075-1164`) →
   tonemap (`:2444-2810`, shader `shaders/ps/TonemapPass.hlsl`),
3. lens group: chromatic aberration → film grain (`:5272-5293`),
4. IV grade (`:5299-5306`, `:3642-3795`),
5. motion blur (`:5308-5312`, `postfx_temporal.cpp:574-...`),
6. height fog (`:5314-5318`, `:9163`), god rays (`:5319-5322`, `:9402`),
7. front-buffer sync + SSS blur (`:5324-5328`),
8. SMAA / FXAA in `DrawFinalEffects` (`:5380-5395`).

Key resources: camera raster is the LDR carrier; float scratch only for DOF/bloom/luma
(`postfx.cpp:3986-3999`, `FxCreateRT` `:4035`). Defaults from `debugmenu_ui.cpp:2659-2680`:
`tonemapAutoExposure=1`, `tonemapAdaptSpeed=0.12`, `bloomEnable=0`, `dofEnable=0`,
`sunShaftsEnable=0`, `godRaysEnable=0`, `heightFogEnable=0`, `motionBlurEnable=0`.

Our tonemap pass (`TonemapPass.hlsl`):

- Hable base with adaptive toe (`:72-87`), RAGE operator (`:108-131`), sRGB approx
  (`:142-146`), `PostGrade` (`:158-188`), `SoftKnee` (`:201-204`), `FilmicGrading`
  (`:211-239`), pivot curve (`:262-281`), main (`:283-361`).
- Exposure is `key = 1.03 - 2/(2 + log2(lum+1))`, `autoExp = clamp(key/lum, c7.y, c7.z)`
  (`:291-308`) - the Krawczyk key formula, not EV100.
- Measured 124 ps_3_0 slots (`:325`).

## 3. Term table

| Term | CryEngine | RAGE | Ours | Verdict |
|---|---|---|---|---|
| HDR scene target | `R16G16B16A16F` `$HDRTarget` + scaled chain; R11G11B10F bloom (`D3DHDRRender.cpp:178-243`) **[V-CE5]** | HDR target into composite/tonemap (`PostProcessFX.cpp:10327`) **[V-RAGE]** | `pRasterFrontBuffer` A8R8G8B8 is the HDR carrier; float only in scratch (`postfx.cpp:3986-3999`) **[V-PROJ]** | **CE-BETTER** - we clip highlights between passes |
| Luminance measure | Log-lum + illuminance, emissive compensation, 4-tap rotated grid, log-space pyramid (`HDRPostProcess.cfx:173-233`; `AutoExposure.cpp:35-131`) | Linear mean, Rec.709, NaN/Inf→0, 5x5/4x5/4x3/3x3/2x2 + compute reduction; no log average (`rage-source-tonemap.md` §3; `avgLuminanceCompute.fx:31-90`) | 8x8, 16 linear taps/tile, Rec.709; no log, no per-tap NaN guard (`LuminanceReduce.hlsl:17-44`; guard later at `TonemapPass.hlsl:300`) | **DIVERGENT** - CE more stable, RAGE proves linear is viable |
| Eye adaptation | `adapted += (cur-adapted)*(1-exp(-speed*dt))`, separate eye/range speeds, snap on cut (`HDRPostProcess.cfx:239-258`; `AutoExposure.cpp:165-171`) | 30-frame history mean + min/max step clamp + threshold (`rage-source-tonemap.md` §2.2-2.3; `exposureGPU.fx:132-182`) | One EMA `prev + s*(meas-prev)` with 2% deadband and half-speed dark adaptation (`LuminanceAdapt.hlsl:19-44`; `postfx.cpp:1039-1071`) | **DIVERGENT** - ours has hysteresis CE lacks; CE's dt-correct exp is cleaner |
| Exposure model | EV100 (ISO100, q=0.65) + scene-key term + clamp → `1/maxLum` (`HDRPostProcess.cfx:263-280`) | `A*lum^B+Offset+tweak`, clamp `[-2.3,2]`, `2^target` (`rage-source-tonemap.md` §2.1; `postfx.fx:1910-1924`) | `key = 1.03-2/(2+log2(lum+1))`, `autoExp = clamp(key/lum, c7.y, c7.z)` (`TonemapPass.hlsl:291-308`) | **CE-BETTER** - physical calibration vs heuristic |
| Range adaptation / scotopic | `sceneScale = clamp(max/lum, 1, maxRange*scotopic)`, 2x below 0.01 lum (`D3DHDRRender.cpp:771-825`) | Auto colour compression `2^-exposure*W` (`rage-source-tonemap.md` §2.4; `PostProcessFX.cpp:7916-7920`) | None; only the exposure clamp (`TonemapPass.hlsl:303`) | **CE-BETTER / missing** |
| Bloom | Quarter-res, 4 separable 15-tap passes, two Gaussian lobes summed as `0.0174/0.192` approx of `(1-r)^4` (`Bloom.cpp:18-98`; `HDRPostProcess.cfx:141-165`) | 3x3 box, pre-exposed threshold with soft knee, NaN/Inf guard, additive composite (`postfx.fx:1618-1648`, `:1718`) | Extract (soft knee + Karis) → 2-6 mip down/up pyramid → additive composite (`postfx.cpp:4532-4618`) | **OURS-BETTER** flexibility; CE cheaper, RAGE simplest |
| Tonemap operator | Hable with `HDRFilmCurve` (default 1,1,1,1) (`HDRPostProcess.cfx:282-311`) | Filmic `A..F,W`, normalized by `1/f(W)` (`rage-source-tonemap.md` §1; `postfx.fx:2881-2913`) | Hable default + optional RAGE operator + 6-operator LUT family (`TonemapPass.hlsl:72-131`, `:330-337`; `postfx.cpp:2787-2808`) | **OURS-BETTER** menu; Hable path still lacks RAGE's `1/f(W)` |
| Grading order | Exposure → bloom mix → saturation → balance → filmic → sRGB → sun shafts → chart → dither (`HDRPostProcess.cfx:282-311`, `:356-394`) | Tonemap → colour correction (linear) → gamma → saturate (`rage-source-tonemap.md` §1.4; `postfx.fx:1651-1667`, `:3169-3228`) | Tint pre-tonemap → exposure → SoftKnee → filmic → sRGB → PostGrade → FilmicGrading → black lift → pivot (`postfx.cpp:2320-2424`; `TonemapPass.hlsl:283-361`) | **DIVERGENT** - ours has 3 grade stages; RAGE grades before gamma, CE/ours after |
| Colour LUT | 16-slice 2D-unwrapped chart, 2 taps + slice lerp (`PostEffectsLib.cfi:258-283`; `HDRPostProcess.cfx:383-385`) | Timecycle `ColorShiftLowLum/HighLum` + `Desaturate` (`postfx.fx:1651-1667`) | Diagonal timecycle tint (`postfx.cpp:2358-2398`) + parametric `PostGrade`/`FilmicGrading` (`TonemapPass.hlsl:158-239`); LUT only for tonemap operators | **CE-BETTER** concept (data-driven LUT), but needs an asset pipeline |
| Vignette | Vignetting map applied in linear HDR (`HDRPostProcess.cfx:294`, `:360`) | Vignette in the lens tail (`rage-renderer-integration.md:142`) | Only in IV grade (`postfx.cpp:3760-3773`) | **CE-BETTER** - ours is gated to IV mode |
| Depth of field | Aperture-shaped bokeh, near/far layers, min-CoC pyramid, 7x7 + 3x3 gather, composite (`DepthOfField.cpp:20-259`) | `adaptiveDof.fx`, `dofCompute.fx`, `dofDiffusion.fx` | CoC prefilter → half-res bokeh → tent → full-res combine; no near/far split, no min-CoC tiles (`postfx.cpp:4459-4530`) | **CE-BETTER**; M effort |
| Motion blur | Velocity pack with prev VP, tile max + neighbourhood max, reconstruction gather (`MotionBlur.cpp:14-194`) | Directional MB in composite, FPV MB after AA (`postfx.fx:2099-2150`, `:3103-3105`, `:4235-4329`) | Camera-speed radial/velocity blend, 8 taps + CA jitter, optional velocity buffer (`MotionBlur_Burnout.hlsl:63-199`; `postfx_temporal.cpp:574`) | **CE-BETTER** reconstruction; ours is cheaper |
| Sun shafts / god rays | Depth×HDR mask → two radial passes (0.1 then 0.025), 8 linear weights, soft-light display, LDR composite (`Sunshafts.cfx:126-252`; `Sunshafts.cpp:55-143`; `HDRPostProcess.cfx:382`) | Light shafts/SSLR before composite (`rage-renderer-integration.md:140-142`) | Single 20-tap radial additive pass, no depth mask, post-tonemap (`GodRays.hlsl:20-125`; `postfx.cpp:9402`); separate pre-tonemap `DrawSunShafts` (`:4396-4453`) | **CE-BETTER** mask; ours cheaper |
| Height fog | Analytic exponential integral + sun in-scatter, HDR before tonemap (`VolumetricFog.cfi:385-565`; `HDRPostProcess.cfx:887-925`) | Fog in the depth stage (`rage-renderer-integration.md:186`) | Endpoint height factor × distance extinction, post-tonemap LDR (`HeightFog.hlsl:21-70`; `postfx.cpp:9163`) | **CE-BETTER** - analytic integral and HDR order |
| Final composite | One pass fuses vignette, bloom, exposure, grade, filmic, sRGB, sun shafts, chart, dither, FXAA luma (`HDRFinalScenePS:356-394`) | Composite = tonemap + bloom + DOF + noise + MB (`rage-renderer-integration.md:55-56`, `:140-142`) | Two mandatory fullscreen passes (grade, tonemap) + optional IV grade/MB/fog/god rays/SSS (`postfx.cpp:5198-5328`) | **CE-BETTER** fusion; ours more modular |
| Output dithering | Triangular noise `/255` in sRGB before output (`HDRPostProcess.cfx:340-351`, `:387`) | Noise in composite (`rage-renderer-integration.md:55-56`) | Film grain only; no dither in `TonemapPass.hlsl` | **CE-BETTER**, trivial to port |
| Anti-aliasing | `PostAA.cfx` (SMAA/TAA/FXAA) `[PRIOR-DOC]` | AA after composite; exact FXAA/TAA/MSAA mix **[U]** (`rage-parity-matrix.md:266`) | SMAA 1x + temporal, FXAA3 (`postfx.cpp:5380-5395`) | **PARITY-ish** |

CE 3.8.6 equivalents of the CE5 functions (from the prior matrix) **[PRIOR-DOC]**:
`HDRPostProcess.cfx:973` lum initial, `:982` lum iterative, `:991` adapted lum, `:1000`
bloom Gaussian, `:1009` final pass, `:1043` fog; `DepthOfField.cfx:893/937`;
`MotionBlur.cfx:502/626/755/805/834`; `Sunshafts.cfx:256/266/276`.

## 4. What CE does better

Ranked by impact on us:

1. **HDR range discipline.** CE keeps every post pass in FP16 and actively rescales the range
   before bloom. We clip to 8-bit at the camera raster, so `TonemapPass` never sees the
   highlights it is supposed to compress. This undermines every tonemap operator we ship.
2. **Exposure is calibrated, not guessed.** EV100 + ISO/q gives a predictable response to
   luminance; our `key/lum` is ~2x brighter than RAGE at equal luminance and ~1.43 stops/decade
   vs RAGE's 1.03 (`rage-source-tonemap.md` §5, item 11/13 and the table at `:345-356`).
3. **Adaptation is dt-correct and two-speed.** CE's `1-exp(-speed*dt)` cannot overshoot at any
   frame rate, and the separate range speed lets the scene range breathe independently of
   luminance. Our single EMA + hysteresis is clever but conflates the two.
4. **Grading has one owner and a known order.** CE: saturation/balance pre-curve, chart after
   sRGB. RAGE: one linear-space correction before gamma. Ours applies timecycle tint, then
   `PostGrade`, then `FilmicGrading`, then an optional IV grade - four places that can each
   crush or double-apply contrast.
5. **The final composite is fused.** CE reads the HDR target once and writes the LDR frame
   once. Our chain does at least two full-screen round trips plus one copy per optional pass.
6. **Sun shafts are occlusion-aware.** CE masks by depth and blurs at two scales with an
   edge-faded, soft-light display. Ours marches the colour buffer radially, so a sun behind a
   building still paints streaks over it.
7. **DOF and motion blur are reconstruction problems for CE**, not blur filters: aperture
   shape, near/far separation and min-CoC tiles; velocity tiles and neighbourhood max.
8. **Small hygiene items CE gets right:** output dithering, NaN/Inf guards inside every
   reduction step, log-space luminance, emissive compensation.

What CE does *not* do better: bloom flexibility (our mip pyramid adapts to quality and
intensity; CE is fixed quarter-res), tonemap choice (we have 6 operators + LUT), AA (our SMAA
1x + temporal is at least CE3.8 parity), and cost control (CE's range adaptation is driven from
CPU-side luminance, while our exposure path stays on the GPU).

## 5. Ranked port list

Effort: XS < 1 day, S = 1-3 days, M = 1-2 weeks, L = > 2 weeks.
"SM3.0" is the feasibility verdict for a ps_3_0/vs_3_0 port in this tree.

| Rank | Port | CE reference | Target | Effort | SM3.0 | Gain | Risk |
|---|---|---|---|---|---|---|---|
| 1 | Triangular output dither | `HDRPostProcess.cfx:340-351`, applied `:387` | `TonemapPass.hlsl` final return | XS | **Yes** - 3-4 slots, no new regs | Kills banding in sky/gradients | None |
| 2 | Log-luminance measure + NaN/Inf guards | `HDRPostProcess.cfx:173-233`, guards `:246-251` | `LuminanceReduce.hlsl`, `LuminanceAdapt.hlsl` | XS | **Yes** - `log2`/`exp2` native | Stable adaptation on sun/specular frames | Look shift; compare against RAGE linear |
| 3 | Analytic height-fog integral + sun lobe | `VolumetricFog.cfi:385-565`, radial `:75` | `HeightFog.hlsl`, `DrawHeightFog` | S-M | **Yes** - ~25-40 ALU, no new samplers | Fog no longer flat with distance; sun in-scatter | Needs sun colour source decision |
| 4 | EV100 exposure + scene-range adaptation | `HDRPostProcess.cfx:263-280`; range `D3DHDRRender.cpp:771-825` | `TonemapPass.hlsl` c5 path, `LuminanceAdapt` | S | **Yes** - `log2`/`exp2`, ~10-15 slots | Predictable day/night exposure, night visibility | Big look change; needs timecycle tuning |
| 5 | Sun-shaft mask + two-pass blur | `Sunshafts.cfx:126-196`; `Sunshafts.cpp:55-143` | `GodRays.hlsl`, `DrawGodRays` | S-M | **Yes** - 8 taps x2, one half-res RT, depth s1, c3 proj params | Removes streaks through geometry | Depth binding while hook suspended |
| 6 | One-owner grading stage (chart or parametric) | `HDRPostProcess.cfx:297-299`, `:383-385`; `PostEffectsLib.cfi:258-283` | `TonemapPass.hlsl`, `postfx.cpp:2320-2424` | M | **Yes** - 2 chart taps + lerp | Removes double grading, one look knob | Large look change; asset pipeline for a chart |
| 7 | DOF near/far layers + min-CoC tiles | `DepthOfField.cpp:20-259` | `DrawDOF` (`postfx.cpp:4459-4530`) + new shaders | M | **Yes, with care** - MRT 4 RTs ok, but float RT blend must be queried | Less banding, cheaper wide blur | DOF is default off; payoff only when enabled |
| 8 | Motion-blur velocity tiles + neighbourhood max | `MotionBlur.cpp:104-194` | `postfx_temporal.cpp:574`, `MotionBlur_Burnout.hlsl` | L | **Partial** - tile max yes; reconstruction loop needs constant bound | Correct blur on rotation/vehicles | Cost, disocclusion, default off |
| 9 | Bloom dual-Gaussian energy mix | `Bloom.cpp:18-98`; `HDRPostProcess.cfx:141-165` | `DrawBloom` composite | XS | **Yes** | Slightly more energy-preserving bloom | Marginal - our pyramid is already good |
| 10 | CE exposure-speed model (dt-correct, two-speed) | `AutoExposure.cpp:165-171` | `LuminanceAdapt.hlsl`, `postfx.cpp:1039-1071` | XS | **Yes** | No frame-rate dependence, no overshoot | Very small; fold into #4 |

Notes on the top ports:

- **#1 dither** is nearly free and helps every other tonemap change. Use a triangular
  distribution (`NRand3(uv) + NRand3(uv + 0.5789) - 0.5`) exactly as CE does, and add it after
  all grading, immediately before the final write.
- **#2 log-luminance**: keep the 8x8 target and 16 taps, but accumulate `log2(max(lum,1e-6))`
  and `exp2` the adapted result. Add the CE `isfinite` guard at every reduce step, not only in
  the tonemap consumer. RAGE deliberately uses a linear mean, so make this a config switch and
  compare on night scenes.
- **#3 fog**: `HeightFog` currently multiplies an endpoint height factor by a distance
  extinction (`HeightFog.hlsl:61-65`); CE integrates `density(z(t))` along the ray. The
  closed form needs `exp2/log2` and no extra texture. The sun lobe can reuse `c6/c7` per the
  prior register ledger (`cryengine-prior-knowledge.md:90-95`).
- **#4 exposure**: CE's `maxLum` is the luminance that maps to white after exposure; this is
  the missing half of our Hable path (see `rage-source-tonemap.md` §6: we lack `1/f(W)` too).
  Implement EV100 first with `HDREyeAdaptation = (0.05, 0.8, 0.9)` and a config clamp, then
  add range adaptation as a GPU multiplier sampled from the 1x1 adapted texture.
- **#5 sun shafts**: add a mask pass (depth + HDR colour at half res), then reuse
  `GodRays.hlsl` twice at 0.1 and 0.025 step scale, and composite with the CE
  `shafts*color*(1-screen)` form rather than pure add. Keep the additive path as a fallback.

## 6. Register and slot budgets

Constraints from `docs/reports/cryengine-prior-knowledge.md:97-113` and
`docs/SM3.0 D3D9 Limits and Restrictions.md`: 224 PS float constants, 16 PS samplers,
512 static slots guaranteed, no gradient ops in varying flow control, `half == float`.

| Pass | Current usage | Port needs | Fits? |
|---|---|---|---|
| `TonemapPass` | s0 (scene), s1 (lum); c5-c8 (`TonemapPass.hlsl:53-58`); 124 slots (`:325`) | dither 0 consts; EV100/range ~c9 or reuse c5.z/c7.w; ~20 slots | Yes |
| `LuminanceReduce` | s0 only (`LuminanceReduce.hlsl:10`) | log2 per tap, NaN guard; ~2-3 slots | Yes |
| `LuminanceAdapt` | s0, s1; c0 (`LuminanceAdapt.hlsl:10-12`) | two-speed params c0.yz; ~4 slots | Yes |
| `GodRays` | s0; c0-c2 (`GodRays.hlsl:9-13`) | mask pass: +s1 depth, +c3 proj; second pass reuses c0-c2 | Yes (one extra half-res RT) |
| `HeightFog` | s0, s1; c0-c5 (`HeightFog.hlsl:6-14`) | analytic integral uses c0-c2 only; sun lobe c6/c7 | Yes |
| `DrawDOF` | c0-c3, s0-s1 (`postfx.cpp:4494-4528`) | min-CoC pyramid: 2-3 small RTs, c4 dims | Yes, with float-blend query |
| `MotionBlur` | c0-c5, s0-s2 (`MotionBlur_Burnout.hlsl:36-45`) | velocity tiles: one 20x20-ish RT, c6 | Partial |

## 7. Do not port

- **MSAA sample-frequency tone mapping** (`HDRPostProcess.cfx:316-326`, `:364-374`):
  `Texture2DMS` / `Load(sample)` is D3D11-only; D3D9 has no sample-frequency shading.
- **Compute luminance reduction** (RAGE `avgLuminanceCompute.fx:31-90`): no compute/UAV.
- **3D-texture volumetric fog** (`HDRPostProcess.cfx:859-885`, `VolumetricFog.cfi`): needs a
  3D render target, which SM3.0/D3D9 does not have.
- **SVO GI fog** (`HDRPostProcess.cfx:809-857`): voxel cone tracing.
- **CE's MSAA resolve/composite path** generally (`Texture2DMS` everywhere in
  `HDRPostProcess.cfx`).
- A **colour-chart LUT** only if the chart asset cannot be legally/procedurally produced;
  the lookup itself is SM3.0-trivial.

## 8. Open questions

1. Can the front buffer ever be FP16 on the target hardware, or can we add a camera-sized
   FP16 post carrier and convert to 8-bit only at the very end? That is the only way to make
   the tonemap see real HDR, and it dwarfs every other port.
2. Which exposure model should be the default: CE photographic (EV100) or RAGE game-tuned
   curve? They disagree by ~2x at equal luminance (`rage-source-tonemap.md:345-356`).
3. Should sun shafts stay pre-tonemap additive (current `DrawSunShafts`) or move to CE's
   post-tonemap masked composite?
4. Do we consolidate grading into one stage (CE chart or RAGE linear correction) or keep the
   parametric `PostGrade`/`FilmicGrading` and only remove the duplicates?
5. Is `r_ColorGradingCharts`-style LUT grading worth an asset pipeline, or is the parametric
   grade enough for SA's timecycle?
6. The CE 3.8.6 reference tree is gone; if more 3.8 anchors are needed, the prior matrix's
   line numbers must be re-validated against a re-obtained tree.

## 9. Sources

- CE5 tree: `E:/SDKs/CRYENGINE-5` (canonical; `Engine/Shaders/HWScripts/CryFX/`,
  `Code/CryEngine/RenderDll/XRenderD3D9/`). The copies at
  `E:/dev(dave)/releases/GTASource/CRYENGINE-release` and `E:/SDKs/CRYENGINE-1` are the same
  snapshot (inventory report `cryengine-source-inventory.md:16-24`).
- CE 3.8.6 anchors: `E:/dev(dave)/skygfx_plus_expIV/docs/plans/2026-10-25-cryengine-parity-matrix.md`
  (tree no longer on disk).
- RAGE: `docs/reports/rage-source-tonemap.md`, `docs/reports/rage-renderer-integration.md`,
  `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/game/shader_source/PostFX/`.
- Ours: `src/render/postfx.cpp`, `src/render/postfx_temporal.cpp`,
  `shaders/ps/{TonemapPass,LuminanceReduce,LuminanceAdapt,GodRays,HeightFog,MotionBlur_Burnout}.hlsl`,
  `resources/resource.h`.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`), `Feature/Common/Assets/Shaders/PostProcessing/`. The HDR chain is float end-to-end like CE's: ACES RRT+ODT via LUT (`DisplayMapper.azsl`), shaper/look LUT grading, histogram EV100 auto-exposure with asymmetric adaptation speeds (`EyeAdaptation.azsl:43-78`), compute bloom (down/up-sample + composite), chromatic aberration, CAS, motion blur, several DOF implementations, SMAA and TAA passes, film grain, and a simple screen-space `DeferredFog`. It has no sun shafts, no analytic height/volumetric fog, and no output dither.

Verdict: **equal to CE on HDR and exposure, better on tonemap colour science (ACES vs Hable), worse on atmospheric post (sun shafts/fog).** Port: the EV100 log-space exposure with separate up/down speeds is the one idea worth folding into our exposure pass alongside CE's; ACES stays out (LUT cost on D3D9).
