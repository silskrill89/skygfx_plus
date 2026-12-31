# CryEngine anti-aliasing (CE5-era fork + CE1) → our SMAA/FXAA

Read-only CE-lane extraction, 2026-12-20. No `src/` or `shaders/` edits.

Verification tags:

- **[V-CE5]** verified in the CE5-era tree on disk (`E:/SDKs/CRYENGINE-5`, the 2016 fork;
  `E:/dev(dave)/releases/GTASource/CRYENGINE-release` is the same tree).
- **[V-CE1]** verified in the Far Cry CE1 tree (`E:/SDKs/FarCry-CE1`).
- **[V-PROJ]** verified in this project.
- **[U]** unverified / not present in the available source.

**CE 3.8 caveat.** No CE 3.8.x source exists on this machine
(`docs/reports/cryengine-source-inventory.md:8-12`). The 2016 CE5 fork carries the
CE3-lineage SMAA integration and is the only usable anchor; every CE5 quote below is
tagged `[V-CE5]` and no CE 3.8 line number is claimed.

## 0. TL;DR

1. **CE5** ships a bundle: **SMAA 1x + TAA** (`SMAA 1TX/2TX`), **FXAA 3.9**, and
   **MSAA (deprecated)**. Default is `SMAA 1TX` (`Renderer.h:40`). AA is a post effect
   rendered in **HDR space before tone mapping** (`PostProcess.cpp:419`,
   `D3DRenderRE.cpp:1705`, `D3DHDRRender.cpp:1520`).
2. **CE5's SMAA is an older SMAA 2.x integration**: luma-only edge detect, the *medium*
   preset (threshold 0.1, 8 steps, no diagonal, no corner), **2-pixel sampling stride**,
   no depth/normal input, SMAA 1x only (subsample indices hard-zeroed), a gamma-2
   `sqrt` blend hack, and temporal resolve supplied by CE's TAA (`PostAA.cfx:641-657`,
   `:973`, `:1117-1124`).
3. **CE5's FXAA is 3.9 "extreme quality"**, 12 search steps, subpix 0.5, edge threshold
   0.166, threshold-min 0.0833, and it reads luma from the **alpha channel** of the
   input target (`PostAA.cfx:62-93`, `:120-130`, `:137-144`).
4. **CE1 has no post-process AA at all** [V-CE1]. It is D3D9 multisampling only:
   `r_FSAA` (default 0), `r_FSAA_samples` 4, `r_FSAA_quality` 0
   (`Renderer.cpp:726-728`); `r_FSAA=2` is a special HDR path that leaves the backbuffer
   non-MSAA and creates a multisampled FP16 HDR RT + multisampled Z instead
   (`D3DSystem.cpp:1749-1768`, `:351-368`, `D3DHDRRender.cpp:249-253`).
5. **Ours** is canonical **SMAA 2.8** (2013) at full resolution, effectively the HIGH
   preset (0.1 / 16 / diag 8 / corner 25), plus motion+depth edge packing and a custom
   temporal resolve with depth rejection. We are **ahead on spatial SMAA quality**;
   CE is **ahead on temporal history heuristics and post-AA sharpening**.
6. Ranked adoptions (SM3.0/D3D9 only): **subpixel-change history rejection**, **hi/lo
   frequency adaptive history**, **post-TAA unsharp mask**, **AABB ray clip**, **stencil
   culling**, optional **FXAA 3.9-quality search**. Do **not** adopt the 2-px stride or
   the gamma-2 blend hack.

## 1. CE5: AA architecture

### 1.1 Modes and placement

`Renderer.h:28-57` [V-CE5]:

- Modes: `eAT_NOAA`, `eAT_SMAA_1X`, `eAT_SMAA_1TX`, `eAT_SMAA_2TX`, `eAT_FXAA`,
  `eAT_MSAA_2X/4X/8X`; default `eAT_SMAA_1TX` (`:40`).
- Masks: `eAT_SMAA_MASK = 1X|1TX|2TX` (`:51`), `eAT_MSAA_MASK` (`:52`),
  `eAT_REQUIRES_PREVIOUSFRAME_MASK = 1TX|2TX` (`:54`),
  `eAT_REQUIRES_SUBPIXELSHIFT_MASK = 2TX` (`:55`).
- UI names: `"SMAA 1X"`, `"SMAA 1TX"`, `"SMAA 2TX"`, `"FXAA 1X"`,
  `"MSAA 2X (deprecated)"` … (`:60-70`).

The AA is one post effect among the HDR post effects, registered at
`PostProcess.cpp:419` (after color grading / water, before stereo and HUD), executed by
the generic effect loop at `D3DPostProcess.cpp:1155-1170`, then the HDR pass runs and
tone maps afterwards (`D3DRenderRE.cpp:1705` → `D3DHDRRender.cpp:1482`, `:1520`).
The AA therefore operates on pre-tonemap HDR scene color, not on the final LDR image.

The modern path lives in `CPostAAStage::Execute` (`PostAA.cpp:282-325`):
SMAA (`:303-306`) → temporal AA/FXAA (`:310`) → final composite with sharpening,
grain and lens optics (`:315`, `:209-280`). The legacy `CPostAA::Render`
(`PostProcessFilters.cpp:337-345`) forwards to the same stage.

Cvars (`RendererCVars.cpp:1505-1545`): `r_AntialiasingMode` (default `eAT_DEFAULT_AA`,
`:1514`), `r_AntialiasingModeSCull` (stencil culling, default 1, `:1521`),
`r_AntialiasingTAAPattern` (default 1 = 2x, `:1517`),
`r_AntialiasingTAASharpening` (0.2, `:1532`),
`r_AntialiasingTAAFalloffHiFreq` (6.0, `:1535`),
`r_AntialiasingTAAFalloffLowFreq` (2.0, `:1540`),
`r_AntialiasingModeDebug` (`:1524-1530`).
MSAA cvars: `r_MSAA` (0), `r_MSAA_samples` (0), `r_MSAA_quality` (0),
`r_MSAA_threshold_depth` (0.1), `r_MSAA_threshold_normal` (0.9)
(`RendererCVars.cpp:1477-1502`).

### 1.2 SMAA pass structure

`PostAA.cpp:15-101` [V-CE5]:

1. Edge detection → `s_ptexSceneNormalsMap` reused as edges RT (`:19`, `:31-52`),
   technique `LumaEdgeDetectionSMAA` (`:34`), optional stencil pre-pass
   (`:42-43`).
2. Blend weight → `s_ptexHDRTarget` reused as blend RT (`:20`, `:57-76`),
   `BlendWeightSMAA` (`:60`), stencil test (`:65-66`), area/search textures
   (`:68-70`).
3. Neighborhood blending → back into `s_ptexSceneNormalsMap`, then
   `pCurrRT = pDestRT` (`:79-100`).

No depth/normal/predication is fed to SMAA; the only inputs are scene color and the
two lookup textures. `m_pTexAreaSMAA` / `m_pTexSearchSMAA` are
`EngineAssets/ScreenSpace/AreaTex.dds` / `SearchTex.dds` (`:10-11`).

### 1.3 Edge detection

`PostAA.cfx:659-702` [V-CE5]:

- `PS_ScreenSize.zw *= SCALE_PIXELSIZE * PS_HPosScale.xy` (`:663`), with
  `SCALE_PIXELSIZE 2` (`:657`) → **all SMAA taps are spaced 2 pixels apart**
  (dynamic-resolution aware).
- Rec.709 luma weights `(0.2126, 0.7152, 0.0722)` (`:668`), threshold `SMAA_THRESHOLD`
  = 0.1 (`:641`, `:665`).
- Standard 4-neighbour delta with early `discard` (`:673-680`), then right/bottom
  deltas and the max-delta ring (`:683-696`).
- Local contrast adaptation is the old one-liner
  `edges.xy *= step(0.5 * maxDelta, delta.xy)` (`:697`), i.e. factor 2.0 without the
  canonical `finalDelta` scalar.

### 1.4 Search strategy

`PostAA.cfx:812-886` [V-CE5]:

- Horizontal/vertical searches step **2 pixels** per iteration and break when
  `e.g > 0.8281` (no active edge) and `e.r == 0` (no crossing edge) (`:815-819`,
  `:840-844`, `:857-861`, `:874-878`).
- The final length is disambiguated with the search texture:
  `SMAASearchLength(searchTex, e, bias, scale)` = `255 * tex.r` (`:806-810`), then
  coordinate corrections `+0.25`, `+1`, `+2`, `- texel * length` (`:822-830`,
  `:847-850`, `:864-867`, `:881-884`).
- Diagonal search is compiled out (`SMAA_MAX_SEARCH_STEPS_DIAG 0`, `:643`), so
  `SMAACalculateDiagWeights` is dead code in this build (`:706`, `:978-986`).
- Corner detection is compiled out (`SMAA_CORNER_ROUNDING 0`, `:644`),
  `SMAADetect*CornerPattern` bodies are empty (`:907-947`).

### 1.5 Quality presets

`PostAA.cfx:640-650` [V-CE5] — **medium is active**:

| Preset | Threshold | Steps H/V | Steps diag | Corner |
|---|---|---|---|---|
| medium (active) | 0.1 | 8 | 0 | 0 |
| high (commented) | 0.1 | 16 | 8 | 25 |

There is no SMAA-quality CVar; the preset is compile-time. The runtime preset is the
shader macro set. Additionally the whole SMAA chain runs with the 2-px stride above.

### 1.6 Neighborhood blending

`PostAA.cfx:1076-1130` [V-CE5]:

- Reads four blend weights (`topLeft`, `bottom`, `right`) and early-outs to a plain
  sample when all are ~0 (`:1083-1093`).
- Picks the dominant direction, fetches the opposite texel and lerps by the weight
  (`:1096-1121`).
- Colors are squared before the lerp and `sqrt`-ed after (`:1117-1124`) — a gamma-2.0
  blend hack standing in for sRGB reads, not part of canonical SMAA.

### 1.7 FXAA

`PostAA.cfx:62-499` [V-CE5]:

- Header says **"Nvidia FXAA 3.9"** (`:62`) with `FXAA_EXTREME_QUALITY` (`:64`).
- Quality steps (`:69-81`): 12 taps, `P0..P11 = 1,1,1,1,1,1.5,2,2,2,2,4,8`
  (default-quality block `:86-91` is 5 taps `1,1.5,2,4,12`).
- Knobs (`:120-130`): `fxaaQualitySubpix = 0.5`, `fxaaQualityEdgeThreshold = 0.166`,
  `fxaaQualityEdgeThresholdMin = 0.0833`.
- Early exit on local range (`:139-164`), edge orientation from the 3x3 luma
  (`:167-226`), unrolled bidirectional search `:228-409`, final subpixel/edge offset
  `:412-432`.
- Luma is read from the **alpha channel** of `_tex0` (`rgbyM.w`, `:139`), i.e. the
  target must already carry luma in alpha.
- A separate console variant `FxaaConsoles` (`:440-499`) uses the `RcpFrameOpt` /
  `RcpFrameOpt2` constants (`PostAA.cpp:135-136`, ±0.33 / ±2.0 texels) and a fixed
  `16.0` direction clamp (`:463`).

FXAA is not a standalone final pass: `ApplyTemporalAA` runs `PostAA` with the FXAA
shader flag whenever `eAT_FXAA_MASK` is set (`PostAA.cpp:108`, `:118-119`), so FXAA
output is also fed through temporal accumulation.

### 1.8 Temporal AA (SMAA 1TX / 2TX / FXAA)

`PostAA.cpp:103-207` [V-CE5]:

- Needs previous frame; if the frame gap is ≥10 it falls back to current color as
  history (`:113`).
- Reprojection matrix is built in `f64` from `projInv * viewInv * prevView * proj`
  with scale/bias, to avoid numeric diffusion (`:148-175`).
- Inputs: current color, previous color, Z target, object velocity RT, plus sRGB
  copies (`:183-188`); native depth SRV on slot 16 (`:190-191`).
- `vParams = (max(sharpening+1,1), 0, falloffLow+1e-6, falloffHi+1e-6)` (`:143`).

`PostAA.cfx:532-635` [V-CE5]:

- Reprojection: static geometry via depth + `mReprojection` (`:554-556`), dynamic via
  `DecodeMotionVector(vObj)` (`:559-560`).
- **SMAA 1TX path** (`:562-586`): current 5-tap diagonal blur, `cM = lerp(cBlur, cM,
  sharpening)`, neighborhood min/max, history clamped to that AABB, high-frequency
  term `sqrt(|cBlur - cM|)`, history length `lerp(fMaxFramesL, fMaxFramesH, hiFreq)`,
  output `sqrt(lerp(cAcc, cM, 1/frames))`.
- **SMAA 2TX path** (`:587-632`): history clamp by ray/AABB intersection
  (`ClipHistory`, `:518-530`, `:607`); **subpixel-change early-out**:
  if the four reprojected history neighbours are within the current AABB
  (`neighborDiff < 0.02`) the history is fully discarded (`:610-618`);
  `blendAmount = saturate(length(cHistory - cM) * 10)` (`:621`); EMA with
  `MaxFramesL = 2.5`, `MaxFramesH = 5` (`:627`); sRGB re-encode (`:631`).
- No velocity weighting in the blend; motion only drives reprojection.

### 1.9 MSAA

- The MSAA modes are labelled deprecated (`Renderer.h:60-70`) and default off
  (`r_MSAA 0`, `r_MSAA_samples 0`).
- The machinery is still present: `FX_MSAACustomResolve` (`D3DRendPipeline.cpp:1253-1340`)
  resolves using depth/normal thresholds (`r_MSAA_threshold_depth` 0.1,
  `r_MSAA_threshold_normal` 0.9 → `:1312`), and MSAA is resolved before the HDR/PostAA
  chain (`D3DHDRRender.cpp:1424-1428`).

## 2. CE1 context (Far Cry, 2004)

[V-CE1]

- AA is **only** D3D9 multisampling on the swap chain / depth-stencil:
  `r_FSAA` (0), `r_FSAA_samples` (4), `r_FSAA_quality` (0) at `Renderer.cpp:726-728`;
  fields `m_FSAA*` at `Renderer.h:108-110`.
- Present params take `MultiSampleType`/`MultiSampleQuality` from the selected format
  (`D3DSystem.cpp:1692-1697`), validated with `CheckDeviceMultiSampleType`
  (`:1745-1749`).
- Runtime toggling and the editor fallback (`D3DRS_MULTISAMPLEANTIALIAS`) are in
  `DriverD3D9.cpp:618-663` (editor branch `:623-626`).
- **HDR mode is special** (`r_FSAA=2`): the backbuffer is created *without* MSAA and
  the AA is applied to a multisampled `A16B16G16R16F` HDR render target
  (`D3DHDRRender.cpp:249-253`) plus a multisampled Z buffer
  (`D3DSystem.cpp:351-368`, mode branch `:1749-1768`). If the multisampled Z cannot be
  created, CE1 silently falls back to `r_FSAA 0` (`:362-365`).
- There is **no post-process AA shader** in the tree: no FXAA, SMAA, MLAA or edge-blur
  technique exists in `RenderDll` or the shader folders (grep over the whole CE1 tree).
  This is the pre-FXAA (2004) baseline.

## 3. Our stack

### 3.1 SMAA spatial [V-PROJ]

- `shaders/ps/SMAA.hlsli` is canonical SMAA 2.8 (2013): presets `:304-324`,
  threshold 0.1 `:341-343`, steps 16 `:364-366`, diag 8 `:380-382`, corner 25
  `:391-393`, local contrast factor 2.0 `:403-405`, reprojection defines `:465-482`,
  area/search constants `:517-523`.
- Edge detection: `SMAALumaEdgeDetectionPS` `:689-740` (Rec.709 luma `:704`,
  predication hook `:698`), color `:748-810`, depth `:815-826`.
- Search: diagonal `:862-894`; H/V `:1019-1085` with the canonical
  `255/127` length decode and `3.25` correction (`:1035`, `:1059`, `:1071`, `:1083`).
- Blend weight `:1145-1247`; corner patterns `:1108-1140`;
  neighborhood blending `:1252+`.
- Entry shaders: `SMAA_Edge.hlsl:19` (runtime threshold from `c0.x`),
  `SMAA_BlendWeight.hlsl:25` (`SMAA_MAX_SEARCH_STEPS` from `c0.y`), `:41-42`
  (missing area/search texture → no-blend passthrough guard, our own hardening),
  `SMAA_BlendNeighbor.hlsl:33-35`.
- Active preset is an internal constant: `postfx.cpp:8433-8437` and `:8657-8661`
  (`kSmaaPreset = 2` HIGH → threshold 0.1, search steps 16). Diagonal/corner are not
  disabled, so the SMAA 2.8 defaults (8 / 25) apply. `smaaPreset` config is now
  padding (`src/skygfx.h:440`).
- The legacy 2011 demo class `src/render/SMAA.cpp`/`SMAA.h` is **not compiled**
  (`build/skygfx.vcxproj:204` is commented out); its defaults (0.1 / 16 / 8 / 0.25)
  are at `SMAA.cpp:102-105`.
- Runs at full camera resolution (`postfx.cpp:503-517` camera-sized pool), on the
  LDR front buffer after grading.

### 3.2 Edge detection inputs

- Default: `SMAA_Edge` (luma only) (`postfx.cpp:8258-8261`).
- Optional `SMAA_EdgeMotionDepth` (`shaders/ps/SMAA_EdgeMotionDepth.hlsl`):
  RG = luma edges from SMAA.hlsli (`:61`), B = motion edge from luma diff + velocity
  magnitude normalized by a camera-movement-widened threshold (`:65`, `:70-95`),
  A = packed depth (`:102-103`). Bound inputs are front buffer, previous frame, depth
  (s2) and velocity (s3) (`postfx.cpp:8234-8247`).
- Other compiled-but-unused variants: `SMAA_EdgeCombined.hlsl` (luma+motion+normal),
  `SMAA_EdgeNormal.hlsl`, `SMAA_EdgeDepth.hlsl` (commented out in
  `resources/resource.rc:34-38`).
- Edge constants: `{threshold 0.1, motionThresh 0.5, motionScale 2.0,
  cameraMovement}` (`postfx.cpp:8250-8252`).

### 3.3 Temporal

`shaders/ps/SMAA_Temporal.hlsl` [V-PROJ]:

- Motion signal = max(luma diff, velocity magnitude) × motionScale, averaged over the
  center + 4 neighbours (`:70-115`).
- Blend factor `Temporal_BlendFactor(minWeight, maxWeight, avgMotion, 1.5)`
  (`:122`, `shaders/include/TemporalCommon.hlsli:148-158`), then velocity/radial
  scaling (`:130-136`), clamped to `[minWeight, maxHistClamp]`.
- Reprojection from packed velocity (`:143-144`, `TemporalCommon.hlsli:75`),
  neighborhood RGB clamp (`:150-159`, `TemporalCommon.hlsli:134-139`), depth
  confidence and disocclusion rejection (`:161-193`, `TemporalCommon.hlsli:113-128`),
  final lerp (`:196`).
- Wiring (`postfx.cpp`): blendStrength 0.4 (current-frame weight at rest) / 1.0 on the
  first frame (`:8989`), motionScale 3.0 (`:8990`), velocity+rotation weights
  (`:9004-9007`), `maxHistClamp 1.0`, `velToPx` (`:9028`), disocclusion threshold 0.05
  (`:9043`). Temporal is gated on velocity availability and not paused/menu
  (`:8906-8908`).

### 3.4 FXAA3

`shaders/ps/FXAA3.hlsl` [V-PROJ] is the **FXAA 3.11 console-lite** variant (9 taps:
4 corners + center + two blend rings), ported from GTA IV FusionFix (`:1-15`), not the
quality version. Knobs: edge sharpness 8.0, edge threshold 0.125, threshold min 0.0312
(`:28-32`), Rec.709 luma computed in-shader (`:34-38`), guarded normalize (`:41-45`),
`tex2Dlod` ring taps for ps_3_0 (`:47-53`), early-out `[branch]` (`:101-106`),
second ring clamp to ±2 texels (`:122-127`), overshoot fallback to ring 1 (`:130-137`).
SMAA wins when both are enabled (`postfx.cpp:4717-4723`), and both occupy the same
late slot in `DrawFinalEffects` (`postfx.cpp:5405-5411`).

### 3.5 MSAA

None in our AA path. `reflectionMsaaLevel` is reflection supersampling, not real MSAA
(`src/render/envmap.cpp:288`), and the depth prepass deliberately uses a non-MSAA
depth-stencil (`src/render/depthPrepass.cpp:167-168`).

## 4. Term table

| Term | CE | Ours | Verdict |
|---|---|---|---|
| Spatial AA family | SMAA 1x + TAA; FXAA 3.9; MSAA deprecated (`Renderer.h:28-57`) | SMAA 1x + custom temporal; FXAA 3.11 console | **CE broader**, ours simpler |
| AA placement | Post effect in HDR space, before tone map (`PostProcess.cpp:419`, `D3DRenderRE.cpp:1705`) | `DrawFinalEffects`, LDR front buffer after grading (`postfx.cpp:5397-5411`) | **CE** (HDR has more edge range) but not portable to our LDR chain |
| SMAA generation | SMAA 2.x-era integration, no API macros, 2-px stride (`PostAA.cfx:657`) | Canonical SMAA 2.8 (2013) (`SMAA.hlsli`) | **Ours** |
| Edge input | Luma only, HDR color (`PostAA.cfx:668-696`) | Luma; optional motion+depth packed, depth+velocity available (`SMAA_EdgeMotionDepth.hlsl`) | **Ours** |
| Luma weights | Rec.709 (`:668`) | Rec.709 (`SMAA.hlsli:704`) | **Parity** |
| Edge threshold | 0.1 (`:641`) | 0.1 (`postfx.cpp:8657`) | **Parity** |
| Search steps H/V | 8 (`:642`) | 16 (`:8658`) | **Ours** |
| Diagonal search | Off (`:643`) | 8 (`SMAA.hlsli:381`) | **Ours** |
| Corner rounding | Off (`:644`) | 25 (`SMAA.hlsli:392`) | **Ours** |
| Sampling stride | 2 px (`SCALE_PIXELSIZE 2`, `:657`, `:663`) | 1 px | **Ours** |
| Search decode | `255 * tex.r` + manual corrections (`:806-810`, `:822-830`) | Canonical `255/127`, `3.25` (`SMAA.hlsli:1035-1048`) | **Ours** |
| Local contrast | `step(0.5*maxDelta, delta)` (`:697`) | Canonical factor 2.0 + finalDelta (`SMAA.hlsli:737`) | **Parity/detail: ours** |
| Predication | None | Hook exists, off (`SMAA.hlsli:698`; `SMAA_PREDICATION 0`) | **Parity** |
| Blend gamma | Square/sqrt gamma-2 hack (`:1117-1124`) | Straight sample in gamma space (`SMAA.hlsli:1252+`) | **Mixed**; CE hack not worth porting |
| Temporal AA | TAA for SMAA 1TX/2TX **and FXAA** (`PostAA.cpp:108`) | Custom resolve for SMAA only; FXAA excluded (`postfx.cpp:4717-4723`) | **CE** in coverage |
| Reprojection | f64 matrix or object velocity (`PostAA.cfx:548-561`) | Velocity UV + optional prev-depth (`SMAA_Temporal.hlsl:143-144`) | **CE** precision, ours simpler |
| History clamp | AABB clamp / ray-box clip (`:518-530`, `:577-608`) | Neighborhood RGB clamp (`TemporalCommon.hlsli:134-139`) | **CE** |
| Ghost rejection | AABB clip + subpixel-change early-out (`:610-618`) | Clamp + depth confidence + disocclusion (`SMAA_Temporal.hlsl:161-193`) | **Mixed**; CE cheaper, ours depth-aware |
| History length | Hi/lo-frequency adaptive, 2.5/5 frames + falloff cvars (`PostAA.cfx:583-585`, `:627`; `RendererCVars.cpp:1535-1540`) | Motion-adaptive 0.4→1.0 current weight, response 1.5 (`postfx.cpp:8989-8990`; `TemporalCommon.hlsli:148`) | **CE** more principled |
| Post-AA sharpen | Unsharp mask in final composite, 0.2 default, ×2 with jitter (`PostAA.cpp:237-247`, `PostAA.cfx:1232-1240`) | None | **CE** |
| Jitter / subsample indices | SMAA 2TX with jitter; TAA pattern CVar 0-8 (`RendererCVars.cpp:1517`; `PostAA.cfx:116-117`) | Indices hard-zero; no jitter (`postfx.cpp:8807`) | **CE**, but risky for us |
| Stencil culling | `r_AntialiasingModeSCull` default 1 (`PostAA.cpp:42-43`, `:65-66`, `:84-85`) | None | **CE** |
| MSAA | Deprecated in CE5; core in CE1 (`Renderer.h:60-70`; `D3DSystem.cpp:351-368`) | None (post-process AA only) | **N/A** (our AA is post) |
| FXAA variant | 3.9 extreme, 12 steps (`PostAA.cfx:62-93`) | 3.11 console-lite, 9 taps (`FXAA3.hlsl:1-15`) | **CE quality**, ours cheaper |
| FXAA tuning | subpix 0.5, edge 0.166, min 0.0833 (`:120-130`) | sharpness 8, edge 0.125, min 0.0312 (`FXAA3.hlsl:28-32`) | **Different variants**; ours catches more edges |
| FXAA luma source | Alpha channel of input (`PostAA.cfx:139`) | Computed in-shader (`FXAA3.hlsl:34-38`) | **Ours** (self-contained) |
| Missing lookup textures | Assumed present (`PostAA.cpp:10-11`) | Guarded no-blend fallback (`SMAA_BlendWeight.hlsl:41-42`) | **Ours** |
| Debug views | Edge/zoom debug (`PostAA.cfx:1272-1297`; `r_AntialiasingModeDebug` `:1524-1530`) | Diag logging only (`[SMAA-DIAG]`) | **CE** (adoption candidate) |
| Preset control | Compile-time SMAA preset, FXAA extreme; TAA cvars | Compile-time HIGH constant; no SMAA CVar (`postfx.cpp:8436`, `:8659`) | **Parity**; both are compile-time |

## 5. Ranked adoption list (SM3.0 / D3D9 feasible)

Ranking is value ÷ effort for *our* ps_3_0 SMAA path. All items are pure shader or
fixed-function D3D9 work; none require SM4+ or MSAA.

1. **Subpixel-change history rejection** (XS, high value)
   CE: `PostAA.cfx:609-618` samples the four reprojected history neighbours, clamps
   them to the current AABB, sums the clamp error, and sets `clipLength = 0` when
   `neighborDiff < 0.02`. Ours already computes the current 4-neighbour min/max
   (`TemporalCommon.hlsli:134-139`) but never tests history neighbours.
   Change: in `SMAA_Temporal.hlsl` after `Temporal_NeighborhoodClamp`, fetch the 4
   reprojected history taps (only when `hasVel`), accumulate the same error and drive
   `hist = lerp(hist, current, 1 - clipLength)` before the depth rejection.
   Cost: 4 dependent taps + ~6 ALU; ps_3_0 fine. Cuts ghost tails on moving edges.

2. **Hi/lo-frequency adaptive history length** (S, med-high value)
   CE: `PostAA.cfx:583-585` derives a high-frequency term from the blur/center
   difference and lerps the history length between low- and high-frequency values;
   `MaxFramesL 2.5` / `MaxFramesH 5` at `:627`, exposed as falloff cvars
   (`RendererCVars.cpp:1535-1540`). Ours is a fixed rest weight with motion response
   (`TemporalCommon.hlsli:148-158`).
   Change: add a `hiFreq` term to `Temporal_BlendFactor` (or pass it as `response`) so
   flat regions keep more history and detailed regions converge faster.
   Cost: 1 sqrt/abs + 1 lerp.

3. **Post-TAA unsharp mask** (XS, med value)
   CE: `PostAA.cpp:237-247` and `PostAA.cfx:1232-1240` apply a 4-tap unsharp mask after
   the temporal resolve, with strength doubled when the frame is jittered
   (`PostAA.cpp:239-243`). Ours at 0.4 rest weight visibly softens
   (`postfx.cpp:8976-8989` comments track exactly that tradeoff) and has no sharpen.
   Change: in `SMAA_Temporal.hlsl` after `result`, add the 4 diagonal taps in linear
   space and `result = lerp(result, 5*result - 4*blur, strength)` with a small
   strength (~0.15-0.25), clamped to avoid halos.
   Cost: 4 taps + ~5 ALU.

4. **Ray/AABB color clipping instead of pure clamp** (M, med-high value)
   CE: `ClipHistory` (`PostAA.cfx:518-530`) intersects the history→current color ray
   with the neighborhood box and uses the intersection parameter; `:603-608` applies
   it. Ours clamps the history point to the box (`TemporalCommon.hlsli:134-139`),
   which biases toward the box surface and can smear along edges.
   Change: port `IntersectAABB` into `TemporalCommon.hlsli` and use it when `hasVel`.
   Cost: ~15 ALU, no extra taps.

5. **Stencil culling for the blend-weight pass** (M, med value)
   CE: `PostAA.cpp:42-43` marks edge pixels during the edge pass, `:65-66` runs the
   expensive search only where the stencil passes, `:84-85` clears it for the final
   pass; `r_AntialiasingModeSCull` (`RendererCVars.cpp:1521`). Ours pays the search for
   every pixel (`SMAA_BlendWeight.hlsl:34-59`).
   Change: attach a stencil-capable depth surface to the edge RT, write stencil in
   `SMAA_Edge.hlsl`, and set `D3DRS_STENCILENABLE`/ref around the blend pass in
   `postfx.cpp`. D3D9 stencil is fixed function; SM3.0 ps can't write stencil, so the
   edge shader writes it via alpha-to-stencil or a color-keyed stencil state. Verify
   the RW 3.6 RT path allows a DS on the edge raster first.

6. **Optional FXAA 3.9-quality search path** (M, low-med value)
   CE: `PostAA.cfx:62-93` (12 quality steps) and the unrolled search `:228-409`
   versus our 9-tap console-lite (`FXAA3.hlsl:1-15`). ps_3_0 can express it with
   `tex2Dlod`, but the 12-step version is a dependent-fetch chain with `[branch]`s;
   the instruction count and ps_3_0 texture-dependency cost are the reason our header
   chose the console variant (`:7-10`).
   Change: add a second compiled variant behind a config flag rather than replacing
   the cheap one; keep the early-out (`:139-157`) and the 0.166/0.0833 defaults.

7. **Debug zoom view** (XS, low-med value)
   CE: `PostAA.cfx:1272-1297` shows a zoomed region with a border and edge view,
   driven by `r_AntialiasingModeDebug` (`RendererCVars.cpp:1524-1530`). Ours only logs
   `[SMAA-DIAG]`. Change: a small ps_3_0 debug shader sampling the edge/blend rasters
   with a zoom rect, gated by an internal constant. Useful for tuning items 1-4.

8. **SMAA 2TX jitter + subsample indices** (L, low value / high risk)
   CE: 2TX modes jitter the projection and pass per-sample `subsampleIndices`
   (`Renderer.h:54-55`; `PostAA.cfx:116-117`; SMAA.hlsli table `:216-224`).
   Ours hard-codes index 0 (`postfx.cpp:8807`). Feasible in SM3.0, but jittering GTA SA's
   camera projection touches the game's matrices every frame and can break culling,
   pickups and the depth hook. Not recommended unless the temporal path is reworked.

## 6. Not adoptable / do not port

- **2-pixel SMAA stride** (`PostAA.cfx:657`, `:663`, `:960`, `:1080`) — halves edge
  precision; ours is full-res. This is CE trading quality for fill rate.
- **Gamma-2 square/sqrt neighborhood blend** (`:1117-1124`) — a workaround for
  non-sRGB HDR targets; our SMAA already samples gamma-space front-buffer color.
- **CE5 medium preset with diag/corner off** (`:641-650`) — strictly below ours.
- **FXAA as temporal input** (`PostAA.cpp:108`, `:118-119`) — couples FXAA quality to
  the temporal accumulator; our FXAA is a standalone fallback.
- **CE5 MSAA custom resolve** (`D3DRendPipeline.cpp:1253-1340`) — needs an MSAA
  G-buffer/RT architecture; CE5 itself labels the modes deprecated.
- **CE1 HDR-FSAA** (`D3DSystem.cpp:351-368`, `D3DHDRRender.cpp:249-253`) — swap-chain
  and game HDR RT ownership; unreachable from an ASI post-process hook.
- **HDR-space AA placement** (`D3DRenderRE.cpp:1705`) — our chain is LDR between
  passes (`docs/reports/cryengine-postfx.md:28-31`); moving AA before the tonemap is an
  architecture change, not a shader port.

## 7. One-line verdict

CE5 gives us the temporal heuristics and the sharpen/clip polish; it has nothing to
teach our spatial SMAA, which is a newer SMAA revision running a higher preset at
full resolution with richer edge inputs. CE1 is context only: AA there is pure D3D9
multisampling, with a HDR-specific multisampled-Z workaround and no shader AA at all.
