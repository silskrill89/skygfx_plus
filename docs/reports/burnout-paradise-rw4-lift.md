# Burnout Paradise (2008) RW4/DX9 post-FX lift — sync + gap analysis

Reference source: local Burnout Paradise decompilation workspace
`E:/dev(dave)/projects/burnout_PR_recomp/` (`BP-Decomp_Workflow` + nested `b5-decomp`).

## 1. Sync status

- `BP-Decomp_Workflow` (main): fetched + fast-forwarded `d4f43186a..aa8dc403f`
  (2026-12-25 19:56 UTC, "reconcile source status + audits + b5-decomp pointer
  to ee29026407de").
- `b5-decomp`: local detached `ee2902640` (= `origin/dev`, the commit workflow
  pins) is the richer PC-bring-up/DWARF/ARTIST-commented line and is used here.
  `origin/x360` is a parallel byte-match line 3,025 commits ahead (last
  2026-12-25 `61f0f63c6`); diff vs dev is 11,013 files (+922,972/−748,517),
  mostly X360 asm-match shuffling; PostFx file list is the same. No checkout
  switch made (dev has the readable reconstructions).
- `vendor/renderware` in b5-decomp only carries RW audio/core/math/physics —
  no RW graphics module. The RenderWare-4-era graphics/post-fx code lives in
  `src/GameSource/Graphics/**` and `src/SDKs/RenderEngineClub/MAIN/components`
  (RW Club post-fx components), so that is the lifting source.
- No HLSL/FX source in the tree; shaders are precompiled blobs
  (`src/pc/gcm/renderengine/PostFxProgramsPC.cpp`,
  `PostFxBloomProgramsPC.cpp`). Formulas below were recovered from the C++
  constant packing, the SW-to-X360 ARTIST comments, and the RW Club
  component comments.

## 2. What Burnout Paradise's post-fx pipeline actually is

Sources: `src/GameSource/Graphics/PostFx/BrnPostFx.cpp/.h`,
`BrnPostFxShader.cpp/.h`, `BrnPostFxBloom.cpp/.h`, `BrnPostFxBloomData.h`,
and `src/SDKs/RenderEngineClub/MAIN/components/src/postfx/src/`
(`rwgpfxdof.cpp`, `rwgpfxb4blur.cpp`, `rwgpfxvignette.cpp`, `rwgpfxtint.cpp`,
`rwgpfxcolourcube.cpp`, `rwgpfxhelper.cpp`, `rwgpfxrendertarget.cpp`).

### 2.1 Driver (`BrnPostFx`)

Owns: DOF, Vignette, two Tints (2D + 3D), B4Blur, Bloom, render targets
(main/bloom/intermediate/DOF/depth), 5 colour cubes + 5 blend factors
(an `EA::Jobs` `TintBlend` kernel mixes them into a 32³ 3D LUT every frame),
`MotionBlurState`. Enabled mask `E_FX_DEPTH_OF_FIELD=0x01, E_FX_BLOOM=0x02,
E_FX_VIGNETTE=0x10, E_FX_TINT=0x20, E_FX_B4BLUR=0x40`.

`Render(...)` order per frame:
1. drain tint-blend job (`EndTintBlend`)
2. pre-pass downsample buffers: bloom chain + DOF `DownSampleAndGaussianBlur`
3. ONE full-screen uber-composite shader (`BrnPostFxShader::Render`) taking
   source, bloom, DOF-low, 3D tint tap, depth, and packed constants:
   white level, bloom colour (already thresholded/white-scaled), DOF focal
   planes, vignette inner/outer + gradient, 2D tint + brightness/contrast,
   motion-blur reprojection matrices, half-pixel offset, aspect letterbox,
   bilinear-vs-point source select.

It is 12 precompiled permutations:
`EShader = (mbOn ? 4*(quality+1) : 0) | (dof ? 2 : 0) | (tint3d ? 1 : 0)`
where `quality` is `MotionBlurState::EQuality` CHEAP=0 / EXPENSIVE=1
(256-ALU high-quality blur). Grammar: permutation 0 = bloom+vignette+tint2d;
`+1` TINT3D, `+2` DOF, `+4` BLUR, `+8` BLURHQ.

### 2.2 Exact formulas

**White-level normalization** — `GlobalParams.x = 1/whiteLevel`; every
composite texture is multiplied by it (calibration override forces
`whiteLevel=1` and all effects off).

**Bloom** — `BrnPostFxBloom::Render(bloomRT, intermediateRT, sourceRT,
threshold, whiteLevel)`.
- Pre-pass: 4-tap box downsample, tap scale `0.33333299f`
  (`0x3EAAAA9F`), threshold scale numerator `0.25f`, `Dot` (luma-vector)
  + `ThresholdScale` constants combine threshold and white-level scale;
  half-pixel UV offset; opaque modulate, Z off/always/no write, scissor
  cull none.
- Blur: 1-pass or 2-pass ping-pong (`bloomRt -> workRt -> bloomRt`).
  New path uses a hardware-gaussian program; old path is a 9-tap Gaussian
  folded into 5 bilinear taps — weights
  `{0.15075992, 0.2732667, 0.29776809, 0.224264, 0.053941276}` (sum 1.0),
  offsets `{-3.357796, -1.4663771, 0.48971456, 2.4317174, 4.0}` in source
  texels.
- Composite input `BloomColour.xyz = bloomData.colour *
  (bloomData.luminance / whiteLevel)` (0 when off); `BloomData =
  {colour vec4, threshold, luminance}` written per frame by
  `BrnRendererModule::Render` with global threshold/luminance scales.

**DOF** — `rwgpfxdof.cpp`.
- State: 4 focal planes `{nearBlur, focalNear, focalFar, farBlur}`,
  projection near/far, `dofAmount`, `blurRadius` (default 4.5). Defaults
  planes `{0.1, 10, 100, 1000}`, near 0.1, far 1000.
- CPU projection: `zProjScale = far/(far-near)`,
  `wProjOffset = -(near*zProjScale)`,
  `planeNdc = clamp01((plane*zProjScale + wProjOffset)/plane)`.
  `DofParamsA = {A0,A1,A2,A3}`; `DofParamsB = {amount,
  A1-A0 ? 1/(A1-A0) : 0, A3-A2 ? 1/(A3-A2) : 0, 0}`.
- Pixel math (from X360 microcode comment):
  `near = saturate((A.y - depth) * B.y)`,
  `far  = saturate((depth - A.z) * B.z)`,
  `t = max(near, far) * B.x`,
  `out.rgb = lerp(screen, lowTex, t)`.
  Only inner focal planes drive the blend; outer planes shape the inverse
  slopes. Depth on PC is a raw-depth texture (INTZ/DF24/DF16 `.r`).
  Low texture comes from `DownSampleAndGaussianBlur` (H then V blur).

**Vignette** — `BrnPostFxVignette::State` + `BrnPostFxShader::Render`.
- State: control vec4 (`.x` gradient sharpness, `.y` angle),
  inner colour, outer colour, centre.xy + scale.xy.
- CPU: `contrastScale = {contrast,contrast,contrast,1}` multiplies inner and
  outer RGB. `sharpParam = sharpness*0.5 + 0.5`;
  `g = pow(sharpParam, KF_VIGNETTE_GRADIENT_POWER)`;
  `gradientMul = g*500 + 1`; `gradientAdd = -(g*500)` (limit 500).
  VS: `angle.x = angle`, `centreScale = {cx, cy, sx*mul, sy*mul}`.
  PS: `innerRGBPlusMul = inner*contrastScale` (`.w = mul`),
  `outerRGBPlusAdd = outer*contrastScale` (`.w = add`).
  Vignette off: angle 0, centre/scale 1, inner = outer = contrastScale.

**Brightness / contrast / 2D tint** —
`lfTintBias = -((contrast*0.5) - (brightness + 0.5))`;
`Tint2dColour.rgb = tint.rgb*tint.a + lfTintBias` (`.w = 0`), i.e.
`out = in*contrast + (brightness + 0.5 - contrast*0.5) + tint.rgb*tint.a`
(pivot-0.5 contrast + additive 2D tint).

**3D tint / colour cube** — `rwgpfxtint.*`, `rwgpfxcolourcube.*`.
- N×N×N RGB volume, 3 bytes/cell, 16-byte header; shipped N=32
  (98,320 bytes = 3*32³ + 16), pixels at `this+16`.
- `TintBlendParameters {size, numSources<=6, dstStride, dst, const u8*
  src[6], f32 factor[6]}`; per-frame jobs kernel blends up to 5 cubes +
  factors into the live 3D texture; `colourLookupOffset[4]` added to lookup;
  bound as composite s3 3D sampler.

**Motion blur** — `MotionBlurState` + `rwgpfxb4blur.h`.
- `Construct()` seeds identity WVP; `Update(view, proj, timeStep,
  quality)` keeps a 3-entry view cache; `timeStep != 0`: shift cache, prevWVP
  = curWVP, curWVP = view*proj; `timeStep == 0` synthesises previous view
  from the cache so paused/duplicate frames still carry motion.
- Reprojection matrix (double-precision inverse/mul + refine) columns
  0,1,3 packed to `BlurMatrixX = {m00,m10,m20,m30}`,
  `BlurMatrixY = {m01,m11,m21,m31}`, `BlurMatrixW = {m03,m13,m23,m33}`
  (no `.w` column); cheap/expensive quality.
- Composite adds `halfPixelOffset` to UVs, `lfLetterboxY = 1 -
  aspectCorrection`, and selects point vs bilinear source sampler.

**B4Blur (Burnout-4 blur — crash/boost screen blur)** —
`rwgpfxb4blur.h` State: blendAmount vec2 {1,1}, blurAmount vec2 {1,1},
blendCenter {.5,.5}, blurCenter {.5,.5}, blurOpacity 1, blurVelocity 1,
blendSharpMUL 0, blendSharpADD 0, blendNoise 0.005, blendAngle 0.
`SetBlendSharpness(s in [-1,1])` maps to [0,1], raises to 16th power,
scales by 500 → same gradient mul/add convention as vignette. Programs:
blur / downsample / texture; scatter blend state
`TRANSPARENT_MODULATE_NO_ALPHA_TEST_DEST_RGBA`.

## 3. What skygfx_plus already has (gap check before lifting)

| BP feature | skygfx_plus equivalent | Status |
|---|---|---|
| Bloom threshold + downsample + blur + composite | `shaders/ps/BloomPyramid.hlsl` (`main_extract`/`main_downsample` Karis + `main_upsample` tent + `main_composite`, `Bloom_Extract/Downsample/Upsample/Composite.cso`, DrawBloom) | Present, modern (Karis + pyramid) — BP 5-tap Gaussian is an alternative, not an upgrade |
| Motion blur (camera + radial + focal clear zone + velocity) | `shaders/ps/MotionBlur_Burnout.hlsl` (8 taps, depth-aware, focal box mask default .20, `DrawMotionBlur`, c0-c5) + `vectorMotionBlur.hlsl` for velocity extraction | Present already "Burnout Paradise-Style" |
| DOF | `shaders/ps/DOFChain.hlsl` (`DOF_CoC` window model, `DOF_Bokeh`, `DOF_Tent`, `DOF_Combine`, DrawDOF; keys dofFocusDistance/dofFocusRange/dofMaxBlur/dofBokehRadius; dofEnable=0 in live INI) | Present, different model (window CoC vs BP 4-plane) |
| Colour grade | `postfx_colourfilter_modern.cpp` + `TonemapLUT.hlsl`/`TonemapPass.hlsl` + `Tonemap.hlsli` (ACES 2.0 / Hable / AgX / etc., exposure/grade), IVGrade (`postfx_ivgrade*`), `ModernColorFilterPS.hlsl` legacy | Present, different architecture |
| Vignette | IVGrade vignette (intensity/radius/contrast) | Present, simpler (no inner/outer RGB gradient or angle) |
| Brightness/contrast/tint2d | ColourFilter_Modern grading (gradeBrightness/contrast/lift/curve) + IVGrade desat | Present, different parameterization |
| 3D colour cube LUT (5 cubes blended/frame, 32³) | none (TonemapLUT is procedural; no 3D LUT texture) | **Missing — lift candidate** |
| Single fused uber-composite (bloom+DOF+blur+vignette+tint in 1 pass, white-level norm) | separate passes: SunShafts→DOF→Bloom (pre-tonemap), Tonemap, CA, Grain, IVGrade, MotionBlur, HeightFog, GodRays, UFB | **Missing — architectural; big change, not needed for quality** |
| B4Blur crash/boost screen blur | none (radial speed blur folded into MotionBlur_Burnout) | **Missing — lift candidate** |
| DOF 4-plane focal model (inner planes drive lerp, outer shape slopes) | DOFChain CoC window model | Optional refinement if DOF re-enabled |
| BP whiteLevel normalization before grade | Tonemap exposure + clamp handles this | Equivalent-ish; no need |

## 4. Prioritized backport plan (RenderWare 3.6 skygfx_plus, SM3.0 DX9)

Clean-room reimplementation from the measured formulas above (no copied code).

1. **BP 3D colour-cube LUT grade (`colorFilter=Modern` optional/custom LUT)** —
   highest quality-per-risk. Add a 32³ RGB 3D LUT texture (D3D9 `D3DPTEXTURETYPE`
   3D volume, `D3DFMT_A8R8G8B8` or `A16B16G16R16F` not needed on SM3.0), load
   from a `.cube`/raw file or generate a neutral identity LUT, blend up to 5
   cubes with factors (simplified CPU blend once per change, not a job
   kernel), and sample in the colour-filter shader after tonemap/grade with a
   small trilinear-safe manual lookup (SM3.0 supports `tex3D`? No — SM3.0 has
   `tex2D`/`texCUBE`, no 3D texture sampling in ps_3_0; use two 2D atlas
   slices with manual interpolation between two layers via `lerp` of two
   `tex2D` reads — standard DX9 2D-slice LUT trick). Gate behind a new INI
   key (default off), leave legacyFaithful and existing presets untouched.
   Preset 14 can then enable a BP-style neutral/film LUT only once it looks
   right vs the 2026-06/2026-09 target refs.
2. **Vignette inner/outer RGB gradient + angle** — upgrade IVGrade vignette
   or add optional BP model (`innerColour`, `outerColour`, `sharpness`,
   `angle`, centre/scale) in postfx_ivgrade shader: 20 lines of PS; easy win
   for dusk/desert shots.
3. **B4Blur crash/boost screen blur** — optional radial screen blur with
   centre, blendSharpness^16×500 mask, noise 0.005, angle; wire to speed/
   damage events later; default off. Reuse MotionBlur_Burnout machinery.
4. **MotionBlur_Burnout parity tweaks from BP** — add 3-view cache
   extrapolation for zero time-step frames and cheap/expensive quality
   selection to current camera-only path (velocity buffer path already
   exists). Small, keeps current look.
5. **DOF focal-plane model** — only if DOF gets re-enabled in default look:
   add 4-plane mode (planes 0.1/10/100/1000, amount, blurRadius 4.5) to
   DOFChain as an alternative CoC encoding; default off.
6. **Skip** the single uber-composite fusion (would rewrite the whole ~34-TU
   postfx chain and break existing gates/receipts for marginal gain) and
   skip the 5-tap Gaussian bloom swap (Karis pyramid is already equal or
   better and is wired into receipts).

## 5. Constraints / hardening

- ps_3_0 only; no tex3D in ps_3_0 (2D-slice LUT), no MRT/FP16 assumptions.
- New keys default off; existing presets/legacyFaithful unchanged; receipts
  preserved and new bounded receipts added for LUT load/blend and B4Blur.
- No heap/COM leaks: LUT texture created/released through existing texture
  helpers; validate volume sizes and finite constants.
- Do not copy decompiled code; implement from documented math.

Fix type: research | Duration: 2026-12-26 01:50-02:10 UTC | Files: docs/reports/burnout-paradise-rw4-lift.md
