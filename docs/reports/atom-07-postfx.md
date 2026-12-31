# AT7 lane report — Atom post-processing, AA and display mapper

Date: 2026-12-21 · Lane: AT7 · Mode: read-only (only this report written)
Project: `C:\Dev\shaisse_hub\skygfx_plus`

**Atom root used:** `C:\O3DE\26.10\Gems\Atom` (the `oDerby/build/windows/External/Atom-443702a9`
directory is CMake install metadata only; `CMakeCache.txt` points the build at
`C:/O3DE/26.10`). All Atom anchors below are relative to that root.

Legend: **[A]** = verified in Atom source · **[O]** = verified in our source ·
**[CE]** = from `docs/reports/cryengine-postfx.md` (CE5 source, verified there) ·
**[R]** = from `docs/reports/rage-source-tonemap.md` (GTA V source, verified there) ·
**[K]** = summary knowledge, not file-verified in this lane · `n/e` = not extracted here.

---

## 0. TL;DR

- Atom's post stack is a **compute-shader graph** (Bloom\*, MotionBlur\*, TAA, EyeAdaptation,
    Vignette, FilmGrain, ChromaticAberration, BlendColorGradingLuts are all `MainCS` with
    `RWTexture2D`). Only DisplayMapper/OutputTransform/HDRColorGrading/DOF/SMAA are pixel
    shaders. Any port into our ps_3_0 chain is a **CS→PS rewrite**, not a copy **[A]**.
- The two cleanest SM3.0 wins are not new effects but **math we already approximate badly**:
    (1) dt-normalized, asymmetric eye adaptation from a log2 goal
    (`EyeAdaptation.azsl:37-89`) and (2) TAA variance clipping + anti-flicker weighting
    (`Taa.azsl:210-250`) inside our SMAA temporal pass.
- Atom has **no FXAA** in the Atom gem (grep over `Gems/Atom` returns nothing) **[A]**.
    AA is MSAA resolves + SMAA 1x/2x + TAA. Our FXAA3 console-lite is therefore *ahead*
    of Atom on that one axis, and our SMAA is the same canonical 3-pass family.
- Atom's display mapper is an ACEScg pipeline: `ConvertToAcescg` → per-view grading →
    `OutputTransform` (11 selectable tone mappers) → `DisplayMapper` (ACES RRT+ODT) →
    `DisplayMapperSRGB`. Ours is a single LDR-carrier `TonemapPass` with Hable/RAGE
    selectable. Feeding an ACES ODT into our 8-bit carrier is possible but is the
    lowest-value port in this report.

---

## 1. Pass inventory with anchors

Pipeline-level pass assets live in `Gems/Atom/Feature/Common/Assets/Passes/`; shader
sources in `.../Assets/Shaders/PostProcessing/`.

| Group | Pass asset(s) | Shader(s) | Kind |
|---|---|---|---|
| Bloom | `Bloom.pass`, `BloomDownsample.pass`, `BloomBlur.pass`, `BloomComposite.pass` | `BloomDownsampleCS.azsl`, `BloomBlurCS.azsl`, `BloomCompositeCS.azsl` | CS |
| Color grading | `HDRColorGrading.pass`, `BlendColorGradingLuts.pass` | `HDRColorGrading.azsl` + `HDRColorGradingCommon.azsl`, `BlendColorGradingLuts.azsl` | PS + CS |
| Display mapper | `DisplayMapper.pass`, `DisplayMapperConfiguration.azasset` | `DisplayMapper.azsl`, `OutputTransform.azsl`, `DisplayMapperSRGB.azsl`, `AcesOutputTransformLut.azsl`, `BakeAcesOutputTransformLutCS.azsl`, `ApplyShaperLookupTable.azsl` | PS + CS bake |
| DOF | `DepthOfField.pass`, `DepthOfFieldPrepare/Mask/DownSample/BlurBokeh/Composite.pass`, `NewDepthOfField*.pass` | `DepthOfField*.azsl`, `DepthOfField.azsli`, `NewDepthOfFieldCommon.azsli` | PS |
| Motion blur | `MotionBlurParent.pass`, `MotionBlurTileMaxHor/Ver.pass`, `MotionBlurTileFilter.pass`, `MotionBlur.pass` | `MotionBlur.azsl` + `.azsli`, `MotionBlurTileMaxHor/Ver.azsl`, `MotionBlurTileFilter.azsl` | CS |
| Chromatic aberration | `ChromaticAberration.pass` | `ChromaticAberration.azsl` | CS |
| Film grain | `FilmGrain.pass` | `FilmGrain.azsl` | CS |
| Vignette | `Vignette.pass` | `Vignette.azsl` | CS |
| SMAA | `SMAAEdgeDetection.pass`, `SMAABlendingWeightCalculation.pass`, `SMAANeighborhoodBlending.pass`, `SMAAConvertToPerceptualColor.pass`, `SMAA1xApply*.pass` | `SMAAEdgeDetection.azsl`, `SMAABlendingWeightCalculation.azsl`, `SMAANeighborhoodBlending.azsl` + `SMAA.azsli`, `SMAAUtils.azsli` | PS |
| TAA | `TaaParent.pass`, `Taa.pass` | `Taa.azsl` | CS |
| MSAA | `MSAAResolveColor.pass`, `MSAAResolveDepth.pass`, `MSAAResolveCustom.pass` | `MSAAResolveCustom.azsl`, `MSAAResolveDepth.azsl` | PS resolve |
| Eye adaptation / luminance | (inside PostProcessParent) | `EyeAdaptation.azsl`, `DownsampleLuminanceMinAvgMaxCS.azsl`, `DownsampleSinglePassLuminance.azsl`, `LuminanceHistogramGenerator.azsl` | CS |

Default SMAA config is off, edge mode 2 (Color), quality 3 (`SMAAConfiguration.azasset:7-10`) **[A]**.

---

## 2. Pass details and formulas

### 2.1 Bloom (`BloomDownsampleCS.azsl`, `BloomBlurCS.azsl`, `BloomCompositeCS.azsl`)

- **Threshold** (`BloomDownsampleCS.azsl:45-55`) with constants packed on the CPU
    (`:35-40`: x=threshold, y=(knee−1)·threshold, z=2·knee·threshold,
    w=1/(4·threshold·knee+1e-5)):
  ```
  L      = luminance(color, ACEScg)
  soft   = clamp(L + (knee-1)*T, 0, 2*knee*T)
  soft   = soft*soft / (4*knee*T + 1e-5)
  w      = max(soft, L - T) / max(L, 1e-5)
  out    = w * color
  ```
- **Pyramid** (`:73-145`): 16x16 thread group; mips 0..4 are produced in one dispatch
  by 2x2 averages staged through `groupshared` (`:90-143`). Uses ACEScg luminance, not Rec.709.
- **Blur** (`BloomBlurCS.azsl:38-66`): separable Gaussian, CPU-normalized kernel in
  `Buffer<float> m_offsets/m_weights` (`:16-19`), one direction per dispatch
  (`:52`, `m_direction`), iterated over `m_kernelRadius`.
- **Composite** (`BloomCompositeCS.azsl:91-108`):
  ```
  color = sample(src, uv) * intensity * tint + existing target   // additive
  ```
  with a 4-tap bicubic option (`:38-88`, cubic B-spline weights, `GetCubicWeights`).
- **Our equivalent [O]:** `DrawBloom` `postfx.cpp:4945-5024`; `shaders/ps/BloomPyramid.hlsl`
  - extract = 2x2 box, max-channel soft knee `Prefilter` (`:39-47`) + Karis weights
    (`:49-54`, `:74-82`);
  - downsample = 2x2 box with Karis on the first mip only (`:90-112`);
  - upsample = 3x3 tent, ONE/ONE accumulation in C++ (`:117-133`);
  - composite = add/lerp/screen selectable, saturation on bloom only (`:140-159`).
  We have **no per-mip blur** and no bicubic upsample; Atom has both, and Atom thresholds
  in luminance while we threshold on max channel (cheaper, but hue-dependent).

### 2.2 Tonemap and display mapper

- **Operator library** `ShaderLib/Atom/Features/PostProcessing/Tonemap.azsli`:
  - Reinhard `c/(1+c)` (`:15-18`); Extended Reinhard, luminance-preserving with white 6.0
    (`:23-44`): `Lout = Lin*(1+Lin/W²)/(1+Lin)`, `out = c*(Lout/Lin)`.
  - ACES fitted (Stephen Hill) (`:48-57`):
    `saturate((x*(x+0.0245786)-0.000090537)/(x*(0.983729*x+0.432951)+0.238081))`.
  - ACES filmic (Narkowicz) (`:60-69`):
    `saturate((x*(2.51x+0.03))/(x*(2.43x+0.59)+0.14))`.
  - Hable-derived `TonemapFilmic` (`:72-77`): `(c*(6.2c+0.5))/(c*(6.2c+1.7)+0.06)` with
    `c = max(0, x-0.004)`.
  - AgX (`:81-146`): inset matrix → `log2` → normalize over EV [−12.47, 4.03] → 7th-order
    sigmoid polynomial (`:120-127`) → ASC-CDL look + saturation → outset matrix → `pow(2.2)`.
  - PBR Neutral (`:176-198`): Khronos curve; startCompression 0.76, desaturation 0.15,
    `newPeak = 1 - d²/(peak+d-startCompression)`, desaturating lerp `g = 1-1/(0.15*(peak-newPeak)+1)`.
- **OutputTransform** (`OutputTransform.azsl:45-110`): the operator switch; then transfer
  function Gamma22 or PQ (`:112-130`); then optional 3D-LUT grading (`:132-135`,
  shaper `ApplyShaperLookupTable`).
- **DisplayMapper** (`DisplayMapper.azsl:56-78`): ACEScg → AP0 (`:72`) → RRT (`:74`) →
  ODT (`:75`) using `SegmentedSplineParamsC9` (10 `float4` coefficients, `Aces.azsli:112-120`)
  and an XYZ→display-primaries matrix. `DisplayMapperSRGB.azsl:35-43` is the direct
  ACEScg→sRGB alternative.
- **Our equivalent [O]:** `shaders/ps/TonemapPass.hlsl`
  - Hable with adaptive toe: `((x*(0.22x+0.03)+D*0.01)/(x*(0.22x+0.30)+D*0.30))-0.01/0.30`
    (`:72-87`), normalized by `1/0.72859135` (`:337`);
  - RAGE rational operator (`:108-131`), selected by `c8.w`;
  - soft-knee highlight pre-compression `min(x, 1+0.4505612*log2(max(x,1)))` (`:201-204`);
  - sRGB 2-term approximation `s*(1.063-0.063*s)`, `s = sqrt(saturate(c))` (`:142-146`);
  - `PostGrade` (shadow lift, smoothstep S-curve, brightness/contrast, `:158-188`),
    `FilmicGrading` (`:211-239`), black lift (`:354`), pivot curve (`:262-281`).
  - Grading matrix before tonemap: `shaders/ps/gradingPS.hlsl:11-22`
    (`o.r = dot(redGrade, c)` etc., i.e. a full 3x4 matrix per channel).

### 2.3 Color grading

- **Parametric chain** `HDRColorGradingCommon.azsl:141-166`, all in ACEScg:
  exposure `pow(2,e)` (`:31-35`) → white balance Kelvin/tint with luminance preservation
  (`:69-84`) → contrast around ACEScc mid-grey 0.4135884 (`:38-44`) → color filter swatch
  (`:47-53`) → saturation (`:63-67`) → split tone soft-light (`:92-107`) → channel mixer
  (`:109-119`) → shadows/midtones/highlights smoothstep weights (`:121-138`) → hue shift /
  post saturation (`:163-164`).
- **LUT pipeline:** `ApplyShaperLookupTable.azsl:35-48` samples a `Texture3D` through a
  shaper (linear/log2/PQ) with bias/scale. `BlendColorGradingLuts.azsl:84-132` bakes up to
  4 weighted LUTs + base into a new LUT (weights `:47-51`, shaper decode `:66-82`).
- **Our equivalent [O]:** diagonal 3x3 grade (`gradingPS.hlsl`) + `PostGrade` + `FilmicGrading`
  + pivot in `TonemapPass.hlsl`. No 3D LUT (D3D9 does support `tex3D` in ps_3_0).

### 2.4 Depth of field

- **CoC** `DepthOfField.azsli:27-42`:
  ```
  z = -far*near / (far*depth - near*depth - far)      // linear eye depth
  dofFactor = (z - focusDistance) / z                 // SIGNED, near < 0, far > 0
  ```
  `ConvertBlend` (`:44-51`) maps it to a blend factor.
- **Gather** `DepthOfFieldBlurBokeh.azsl:50-55, 64-79, 81-137`: `cocRadius =
  dofFactor * cocToScreenRatio * 0.5`, clamped to `[radiusMin, radiusMax]`; 6/18/36/60
  taps from a CPU-built `float4 m_sampleTexcoordsRadius[60]`; a pencil map (bokeh sprite)
  weights each tap, colors are square-root encoded and decoded (`:73-79`).
- **Our equivalent [O]:** `DOFChain.hlsl`
  - CoC `:50-60`: `z = n*f/(f-d*(f-n))`, `excess = max(abs(z-focus)-range, 0)`,
    `coc = saturate(excess/max(range,1))` → **unsigned, window-based**;
  - bokeh `:70-98`: 16 golden-angle taps, per-tap weight `saturate((tap.a-r)*feather+1)`;
  - tent 3x3 `:103-120`; combine `:125-133` `lerp(scene, blurred, coc*maxBlur)`.
  Ours is essentially a simplified CE DOF (near/far mixed, no aperture shape, no radius clamp).

### 2.5 Motion blur

- `MotionBlur.azsl:104-201`: tile-max velocity (`MotionBlurTileMaxHor.azsl:22-58`,
  `...Ver`, then `MotionBlurTileFilter.azsl`), interleaved-gradient jitter (`:89-102`),
  6/14/24/36 samples (`:48-53, 144-158`), per-sample depth and spread weights
  (`:55-70`, `:183-191`), mirrored neighbor choice (`:186-188`), normalized accumulation
  (`:199-201`).
- **Our equivalent [O]:** `MotionBlur_Burnout.hlsl` — 8 directional taps + centre
  (`:167-195`), radial/camera velocity blend (`:91-107`), focal box mask (`:109-119`),
  lens weight (`:121-130`), depth fade (`:134-141`), velocity clamp (`:80-89`),
  hash jitter (`:53-61`).

### 2.6 Chromatic aberration

- `ChromaticAberration.azsl:36-50`:
  ```
  disp    = pixel - center
  offset  = disp * strength * 0.5
  base    = src[pixel - trunc(offset)]
  ca      = { src[pixel].r, src[pixel - trunc(2*offset)].b }
  ca      = ca*blend + base.rb*(1-blend)
  out     = { ca.x, base.g, ca.y, base.a }
  ```
  i.e. R stays, G from a centre-cropped base, B pulled twice as far inward; the crop exists
  to hide border artifacts.
- **Our equivalent [O]:** `ChromaticAberration.hlsl:38-57` — aspect-corrected radial
  direction, R sampled outward, B inward, G untouched, magnitude
  `intensity * maxOffsetUV * r^falloff` (cap 2.5 px, `postfx.cpp:5052-5057`).

### 2.7 Film grain

- `FilmGrain.azsl:45-65`: grain texture (mirror sampler) looked up at
  `tilingScale*pixel/grainSize + (0.6379,1.7358)*trunc(time*24)` (24 fps jump);
  luminance dampening `grain *= lerp(1, 4*L*(1-L*L), dampening)`; final
  `lerp(rgb, grain, intensity)`.
- **Our equivalent [O]:** `Grain.hlsl:36-74` — procedural Hash12 on the pixel grid,
  per-frame offset, optional per-channel noise, `lumWeight = lerp(1, 1-0.75*lum, z)`,
  amplitude `intensity*0.12`.

### 2.8 Vignette

- `Vignette.azsl:35-44`:
  ```
  disp = (pixel - center) / center
  vig  = dot(disp, disp) * intensity
  out  = rgb - vig*rgb        // mad(vig, -rgb, rgb)
  ```
- **Ours [O]:** no dedicated vignette pass in the core chain; vignette lives in the
  IV-grade shader parameters (`vignetteIntensity/Radius/Contrast`, uploaded at
  `postfx.cpp:4142-4146`, consumed in the grade shader around `postfx.cpp:3836-4075`).

### 2.9 Anti-aliasing

- **MSAA [A]:** `MSAAResolveColor.pass`, `MSAAResolveDepth.pass`, `MSAAResolveCustom.pass`
  (`MSAAResolveCustom.azsl`, `MSAAResolveDepth.azsl`). Sample count is a pipeline
  (`ForwardPass`/`DeferredPass`) configuration, not a shader constant.
- **SMAA [A]:** `SMAA.azsli` is the canonical Jimenez implementation.
  Config macros `:304-309`; quality presets `:326-344` (Low 0.15/4,
  Medium 0.1/8, High 0.1/16 diag 8, Ultra 0.05/32 diag 16).
  Luma edge detection `:637-686`:
  ```
  delta  = |L - {Lleft, Ltop}|
  edges  = step(threshold, delta)
  maxDelta = max(neighbor deltas)
  edges  *= step(finalDelta, LOCAL_CONTRAST_FACTOR * delta)
  ```
  Color edge detection `:692-...`; blending weights `:1110-...`; neighborhood blending
  `:1230-1283` (bilinear exploitation, `:1265-1270`), and Atom optionally blends in
  perceptual space by applying a provisional tonemap and its inverse afterwards
  (`SMAANeighborhoodBlending.azsl:91-95`).
- **TAA [A]:** `Taa.azsl` — 3x3 YCoCg neighborhood (`:76-96, 189-208`), variance clipping
  (`:210-242`, mean ± gamma·stddev), nearest-depth motion vector (`:201-222`),
  5-tap Catmull-Rom history fetch (`:102-157, 230-232`), anti-flicker weight
  (`:244-250`), blend in perceptually tonemapped space (`:262-271`), NaN guard (`:273-274`).
- **FXAA [A]:** absent from the Atom gem.
- **Ours [O]:** SMAA 3-pass (`SMAA_Edge.hlsl`, `SMAA_BlendWeight.hlsl`,
  `SMAA_BlendNeighbor.hlsl`) + `SMAA_Temporal.hlsl` history resolve, and FXAA3
  console-lite (`FXAA3.hlsl`). No MSAA, no jittered TAA.

### 2.10 Luminance and eye adaptation

- `DownsampleLuminanceMinAvgMaxCS.azsl:62-87`: 2x2 box per mip, outputs
  `(min, avg, max)` luminance (ACEScg weights) in RGB channels.
- `EyeAdaptation.azsl:37-89`:
  ```
  goalLog2   = clamp(log2(avgLum / 0.18), expMin, expMax)
  prevLog2   = -log2(max(1e-8, prevExposure))
  diff       = goalLog2 - prevLog2
  speed      = diff > 0 ? speedUp : speedDown
  dt         = clamp(time - prevTime, 0, 1)
  newLog2    = prevLog2 + diff * dt * speed
  exposure   = 2^-newLog2
  ```
- **Our equivalent [O]:** `LuminanceReduce.hlsl:22-44` (8x8 target, 4x4 taps per tile),
  `LuminanceAdapt.hlsl:34-42` (`prev + s*(measured-prev)`, symmetric speed, no dt),
  `TonemapPass.hlsl:291-308` (`key = 1.03 - 2/(2+log2(lum+1))`,
  `autoExp = clamp(key/lum, min, max)`), driven by `RunFrameExposure` (`postfx.cpp:1341`)
  with the hysteretic speed workaround (`postfx.cpp:1310-1338`).

---

## 3. Term table

| Term | Atom | RAGE | CE | Ours | Verdict |
|---|---|---|---|---|---|
| Working HDR space | ACEScg end-to-end (`ConvertToAcescg.pass`; ACES ODT) | Linear, gamma 1/2.2 at end (`T15-T16`) | Linear HDR, exact sRGB OETF | LDR camera raster + float scratch; sRGB 2-term approx | Atom's ACEScg pipeline is out of scope for us; keep ours |
| Exposure / eye adaptation | `goal=log2(avg/0.18)`, clamp, asymmetric speed, dt (`EyeAdaptation.azsl:63-87`) | Target exposure + range lerp (`postfx.fx:1910-1924`; `T9-T11`) | EV100 saturation model (`HDRPostProcess.cfx:263-280`) | EMA `prev+s*(meas-prev)`, symmetric, no dt (`LuminanceAdapt.hlsl:34-42`) | **Atom better** → port dt + asymmetric speed |
| Luminance measure | min/avg/max mip chain (`DownsampleLuminanceMinAvgMaxCS:62-87`) | min/avg/max downsample chain (`rage-source-tonemap.md §3`) | adapted 1x1 | 8x8 tile average of 16 taps | Atom/RAGE min/max is useful for keys; ours is fine |
| Tonemap operator | 11 operators (`Tonemap.azsli:15-198`) | Rational filmic A..F, W=4, `1/f(W)` norm (`T1-T14`) | Hable filmic | Hable adaptive + RAGE op selectable (`TonemapPass.hlsl:72-131`) | ours has 2 of Atom's 11; PBR Neutral is the cheap add |
| White point / normalization | per operator | `fp0.z = 1/f(W)` (`T6`) | curve white | Hable × 1.372511 (`:337`) | parity |
| Pre-tonemap grading | ACEScg parametric chain (`HDRColorGradingCommon:141-166`) | `ApplyColorCorrection` in linear (`T15`) | Saturation + color balance (`HDRPostProcess.cfx:297-299`) | Diagonal 3x3 matrix (`gradingPS.hlsl`) + PostGrade | **Atom richer**; matrix is the floor, white balance is the next step |
| 3D LUT grading | `Texture3D` + shaper (`ApplyShaperLookupTable.azsl:35-48`), bake (`BlendColorGradingLuts.azsl:84-132`) | timecycle CC (no LUT extracted here) | 16-slice unwrapped 3D LUT (`PostEffectsLib.cfi:258-283`) | none | D3D9 supports `tex3D` in ps_3_0 → feasible |
| Bloom shape | Threshold + mip pyramid + separable blur + bicubic composite (CS) | n/e | 2-lobe Gaussian, quarter res, 15-tap binomial, `lerp` mix | Extract/down/up/composite (`BloomPyramid.hlsl`) | ours is structurally closest to Atom; add blur + bicubic |
| Bloom threshold metric | ACEScg luminance soft knee (`BloomDownsampleCS:45-55`) | n/e | n/a | max-channel soft knee + Karis (`BloomPyramid.hlsl:39-47`) | different; ours cheaper, hue-dependent |
| DOF CoC | signed `(z-L)/z`, radius clamp (`DepthOfField.azsli:27-42, 50-55`) | n/e | aperture polygon, near/far layers, min-CoC pyramid | unsigned focus-window (`DOFChain.hlsl:50-60`) | **Atom/CE better**; signed CoC + clamp is cheap |
| Bokeh gather | 6–60 taps via pencil map, near/far separate | n/e | 7x7 + 3x3 refine | 16 golden-angle taps (`DOFChain.hlsl:70-98`) | ours is a reasonable SM3.0 budget |
| Motion blur | McGuire reconstruction, tile max, 6–36 taps, depth+spread weights (CS) | n/e | McGuire-style, shutter speed, velocity tile max | Burnout 8-tap directional/radial, jitter, velocity clamp | ours camera-centric; tile max costs 3 passes |
| Chromatic aberration | Per-channel pixel offsets, crop + blend (`ChromaticAberration.azsl:36-50`) | n/e | n/e | Radial aspect-corrected, R out / B in (`ChromaticAberration.hlsl:38-57`) | ours more principled; port only the crop trick |
| Film grain | Grain texture, 24 fps UV jump, `4L(1-L²)` damp (`FilmGrain.azsl:45-65`) | n/e | n/e | Procedural hash, `1-0.75L` coupling (`Grain.hlsl:46-73`) | comparable; dampening shape is a 2-slot tweak |
| Vignette | Squared centre distance × intensity (`Vignette.azsl:35-44`) | n/e | Linear HDR, before exposure | IV-grade params only (`postfx.cpp:4142-4146`) | trivial if wanted |
| SMAA | Canonical 3-pass + predication + perceptual blend (`SMAA.azsli:637-1283`) | n/e | FXAA (CE5 default path) | 3-pass + temporal (`SMAA_*.hlsl`) | parity; predication/perceptual blend are small wins |
| TAA | Reprojection + variance clip + Catmull-Rom + YCoCg (`Taa.azsl`) | n/e | n/e | SMAA temporal resolve only (`SMAA_Temporal.hlsl`) | variance clipping is portable; full TAA needs jitter |
| MSAA | Resolve passes (`MSAAResolve*.pass`) | n/e | pipeline MSAA | none (single-sample camera raster) | not portable in our hook path |
| FXAA | none in Atom gem | n/e | FXAA luma into alpha (`HDRPostProcess.cfx:389-391`) | FXAA3 console-lite (`FXAA3.hlsl`) | ours only; nothing to port |
| Display transform | ACES RRT+ODT spline (`DisplayMapper.azsl:56-78`) or `OutputTransform` operators | filmic + gamma | Hable + sRGB OETF | Hable/RAGE + sRGB approx (`TonemapPass.hlsl`) | Atom's ODT is heavy; not a priority |

RAGE/CE cells marked `n/e` were outside this lane's source set; see
`docs/reports/rage-source-tonemap.md` and `docs/reports/cryengine-postfx.md` for what is verified there.

---

## 4. Ranked SM3.0-feasible ports

Budget note: ps_3_0 = 512 slots, no compute, no groupshared, no UAV, no gather.
Every Atom CS pass has to become a fullscreen PS with CPU-precomputed constants.

| # | Port | Atom anchor | Our target | SM3.0 cost | Why |
|---|---|---|---|---|---|
| 1 | **dt-normalized asymmetric eye adaptation** (`goal=log2(avg/0.18)`, clamp, speedUp/Down) | `EyeAdaptation.azsl:63-87` | `LuminanceAdapt.hlsl:34-42` + `RunFrameExposure` (`postfx.cpp:1341`), replaces `HystereticAdaptSpeed` (`:1310-1338`) | ~10 slots, no new RT | Removes frame-rate dependence and the wobble workaround; both RAGE and CE agree on log2-domain adaptation |
| 2 | **TAA variance clipping + anti-flicker weight** in the history resolve | `Taa.azsl:210-250` | `SMAA_Temporal.hlsl:150-196` (neighborhood clamp at `:158-159`) | 9 neighborhood taps + ~20 slots | Our clamp is a min/max box; variance clipping is strictly better and uses data we already sample |
| 3 | **Bloom per-mip separable blur + bicubic upsample** | `BloomBlurCS.azsl:38-66`; `BloomCompositeCS.azsl:38-88` | `BloomPyramid.hlsl:117-133` (tent) | 2 draws/mip (5-tap) or just the 4-tap bicubic upsample | Our pyramid has no blur between mips; Atom's is the reference. Bicubic upsample alone removes the blocky mip edges |
| 4 | **PBR Neutral tonemapper** as a third operator | `Tonemap.azsli:176-198` | `TonemapPass.hlsl` operator select (`c8.w` family) | ~10 slots/channel, no pow | Modern Khronos curve, hue-preserving, cheap; good complement to Hable/RAGE |
| 5 | **3D LUT grading apply** (`tex3D` + shaper) with an offline-baked LUT | `ApplyShaperLookupTable.azsl:35-48`; bake `BlendColorGradingLuts.azsl:84-132` | replace/extend `gradingPS.hlsl` | 1 `tex3D` fetch + shaper math | D3D9/ps_3_0 supports 3D textures; moves Atom's whole parametric chain to bake time |
| 6 | **White balance (Kelvin/tint) + shadows/midtones/highlights** in the grade | `HDRColorGradingCommon.azsl:69-84, 121-138` | grading constants in `postfx.cpp:2753-2754` / `gradingPS.hlsl` | ~8 slots + small Kelvin polynomial or 1D LUT | Highest visual value of the grading chain; no ACEScg needed if done in linear sRGB |
| 7 | **Signed DOF CoC + min/max radius clamp** | `DepthOfField.azsli:27-42, 50-55` | `DOFChain.hlsl:50-60` | ~6 slots | Near/far sign lets the bokeh weight taps by their own CoC; clamp prevents halo rings |
| 8 | **SMAA perceptual-space blending** (provisional tonemap before blend, inverse after) | `SMAANeighborhoodBlending.azsl:91-95`; `Taa.azsl:262-271` | `SMAA_BlendNeighbor.hlsl:29-35` | ~4 slots | Cheap, reduces dark-edge over-blur; no extra taps |
| 9 | **AgX tonemapper** | `Tonemap.azsli:81-146` | same slot as #4 | ~40 slots/channel | Good highlight roll-off but expensive on ps_3_0; a "cinematic" mode only |
| 10 | **Motion blur depth/spread weighting + tile max** | `MotionBlur.azsl:55-70, 183-191`; `MotionBlurTileMaxHor.azsl:22-58` | `MotionBlur_Burnout.hlsl:134-195` | 3 extra RT passes + ~15 slots | Correct object motion needs tile max; costly in our single-pass chain |
| 11 | **ACES ODT display mapper** | `DisplayMapper.azsl:56-78`; `Aces.azsli:101-120` | `TonemapPass.hlsl` tail | 10 `float4` uniforms + log2 spline, ~60 slots | Heavy for an 8-bit LDR carrier; only as an optional "filmic display" mode |
| 12 | **Vignette / grain dampening / CA crop** cosmetics | `Vignette.azsl:35-44`; `FilmGrain.azsl:56-63`; `ChromaticAberration.azsl:40-44` | IV grade / `Grain.hlsl:67-72` / `ChromaticAberration.hlsl:55-57` | 2-5 slots each | Trivial, low impact; take only if a pass is being touched anyway |

### Do not port

- **MSAA resolve** (`MSAAResolveCustom.azsl`): our camera raster is single-sample in this
  hook path; there is no multisampled source to resolve. SMAA/FXAA stay our AA.
- **Atom's compute pyramid / groupshared bloom** (`BloomDownsampleCS.azsl:84-143`): a
  literal port is impossible on ps_3_0; only the math is portable (see #3).
- **Full jittered TAA** (`Taa.azsl` as a pass): requires projection jitter applied to every
  draw of the frame; SA's fixed pipeline and our hooks make that a project-wide change,
  not a postfx change. Take the variance-clip math only (#2).
- **ACEScg end-to-end color management**: our carrier is LDR and the game pipeline is
  fixed; converting the whole chain would cost passes with no output headroom.

---

## 5. Open items

1. Atom's `m_thresholdConstants` packing is built in `BloomPass.cpp`; not read in this
   lane (shader-side semantics are complete at `BloomDownsampleCS.azsl:35-40`).
2. RAGE AA/bloom specifics were not in the verified RAGE source set for this lane; the
   RAGE column is limited to tonemap/exposure/grading (`rage-source-tonemap.md`).
3. CE FXAA/TAA details: `cryengine-postfx.md:160-161, 226-243` covers FXAA luma into
   alpha; CE's TAA variant was not extracted.
4. Whether our front buffer accepts a ps_3_0 `tex3D` fetch (port #5) is a format question
   for the device, not the shader; verify before committing.

## 6. Sources

- Atom (this lane): `C:/O3DE/26.10/Gems/Atom/Feature/Common/Assets/{Shaders,ShaderLib,Passes}`
  and `Code/Include/Atom/Feature/{PostProcess,PostProcessing,DisplayMapper}`.
- Our chain: `src/render/postfx.cpp`, `shaders/ps/*.hlsl` (files cited inline).
- Prior verified context: `docs/reports/cryengine-postfx.md`,
  `docs/reports/rage-source-tonemap.md`, `docs/reports/deep-audit-postfx-passes.md`.
