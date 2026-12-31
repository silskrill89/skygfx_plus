# RAGE MegaShader shared helper library vs our includes

RAGE redo lane RGV9. Read-only survey of the GTA V shader source on disk, compared
against `shaders/include/PBR_Common.hlsl`, `CommonMath.hlsl`, `Noise.hlsl`,
`TemporalCommon.hlsli`.

Every claim below is marked `[V]` (verified in the source I read), `[E]` (expected
visual effect, NOT built or run) or `[?]` (needs a visual check before trusting).

## Sources and anchors

RAGE root (call it `<RAGE>`): `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng`.
Anchors are written `<RAGE>/<path>:<line>`.

- Shared helper library: `<RAGE>/rage/base/src/shaderlib/` (69 `.fxh`, 13 109 lines)
  - `rage_common.fxh` (946), `rage_utility.fxh` (151), `noise.fxh` (176),
    `rage_calc_noise.fxh` (152), `rage_megashader.fxh` (1471), `rage_specular.fxh` (107),
    `rage_skylight.fxh` (30), `rage_ambient.fxh` (30), `rage_hdr.fxh` (63),
    `rage_gi.fxh` (258), `rage_parallax.fxh` (396), `rage_animatednormalmap.fxh` (202),
    `rage_heighttricks.fxh` (59), `rage_bump_sampler.fxh` (28)
- MegaShader per-material layer: `<RAGE>/game/shader_source/MegaShader/` (112 files,
  `megashader.fxh` plus one `.fx` per material combination, `Batch/`, `detail_map.fxh`,
  `Puddle.fxh`)
- Lighting library: `<RAGE>/game/shader_source/Lighting/` (`lighting.fxh` 2429,
  `lighting_common.fxh` 754, `forward_lighting.fxh` 582, `importance_sampling.fxh` 415)
- Util: `<RAGE>/game/shader_source/Util/` (`shader_utils.fxh`, `macros.fxh`,
  `alternativecolorspaces.fxh`, …)

There is no `shaderlib/rage_common.fxh` under `grcore`; the real path is
`rage/base/src/shaderlib/rage_common.fxh`.

Our side: `shaders/include/*.hlsl|hlsli` plus the consumers I checked
(`VehiclePBR_Modern.hlsl`, `SkinSSS.hlsl`, `Water_Parallax.hlsl`, `SSAO.hlsl`,
`gta5/RageLighting.hlsl`).

## Headline

- **RAGE's BRDF core is older than ours.** GTA V ships **Blinn-Phong** with a per-light
  `pow(NdotH, exponent)`, no NDF, no visibility term, no energy conservation
  `[V] lighting_common.fxh:361, lighting.fxh:751`. Our GGX + height-correlated Smith +
  Schlick is strictly better. Do not regress here.
- **RAGE's normal-mapping plumbing is better than ours.** Proper cotangent-frame TBN
  from screen-space derivatives, z-reconstruction on decode, handedness-aware binormal,
  2-channel DXT5 unpack, height-to-normal. We have none of that in our includes.
- **RAGE's ambient/reflection model is better than ours in shape** (directional
  hemispheric ambient, ray-sphere-parallax-corrected env lookup), even though its
  BRDF is cruder.
- **Our noise and temporal headers beat RAGE's** except for one thing: analytic
  filtering (anti-aliased noise).

---

## 1. RAGE helper inventory

Legend: purpose, anchor. All `[V]`.

### 1a. Normal mapping / TBN

| Helper | Purpose | Anchor |
|---|---|---|
| `rageComputeBinormal(normal, tangent)` | `cross(tangent.xyz, normal) * tangent.w`; UV-mirror handedness from tangent.w | `<RAGE>/rage/base/src/shaderlib/rage_common.fxh:486` |
| `rageComputeTangentFrame(N, position, uv)` | Cotangent frame from `ddx/ddy(position)` and `ddx/ddy(uv)`; `T = normalize(dpdx*du.x + dpdy*du.y)`, `B` likewise with `.y` | `…/rage_common.fxh:548` |
| `rageComputeHighQualityTangentFrame(N, position, uv)` | Same inputs, exact 3x3 inverse (`invert_3x3`, `:504`) instead of the explicit solve; shared `rsqrt(max(|T|²,|B|²))` | `…/rage_common.fxh:526` |
| `invert_3x3(M)` / `invert_3x3_nodet(M)` | Cramer inverse of a 3x3 (determinant / cofactor) | `…/rage_common.fxh:504,516` |
| `rageReconstructNormal(xy, T, B, N, intensity)` | Decode `xy*2-1`, scale, `z = sqrt(1 - |xy|²)`, full TBN transform, normalize | `…/rage_common.fxh:759` |
| `rageReconstructPartialDerivativeNormal(pd, T, B, N, intensity)` | Partial-derivative encoding: `bump = 1-2*pd`, `N' = normalize(bump.x*T + bump.y*B + N)` (whiteout) | `…/rage_common.fxh:770` |
| `rageGenerateNormalFromHeightMap(sampler, uv, texel, bump)` | 4-tap height gradient → `(L-R, B-T, 1, …)` packed | `…/rage_common.fxh:777` |
| `HeightGetNeighbours` / `HeightGenerateNormalFromHeights` | 4-tap neighbour fetch; `pos = pos*pos*Bump`, `N = (pos.z-pos.x, pos.w-pos.y, 1)` (GPG3 fast height normal) | `…/rage_heighttricks.fxh:14,22` |
| `HeightCalculateEffects(h)` | Height → `{0.5+0.5h, h, sat(1-1.5h), 0.75+0.25h}` (self-shadow inputs) | `…/rage_heighttricks.fxh:27` |
| `HeightCalculateApproxSelfShadowing(VNdotL, surfVal)` | `sat(sat(1.5*VNdotL - surfVal.z)*4) * sat(2*surfVal.y)` | `…/rage_heighttricks.fxh:48` |
| `GenerateNormalFromHeightMap` (utility) | Sober 4-tap, `h*h*Bump`, cross-product normal | `…/rage_utility.fxh:63` |
| `GenerateNormalFromHeightMapFast` | GPG3 variant: 4 taps, `(pos.zw - pos.xy, 1)` | `…/rage_utility.fxh:92` |
| `GenerateNormalFromColorMap` | Same via luminance of a colour map | `…/rage_utility.fxh:126` |
| `UncompressNormalMapShaderX2(sampler, uv)` | DXT5 2-channel: `xy = 2*(w,y)-1`, `z = sqrt(1-x²-y²)` | `…/rage_utility.fxh:37` |
| `rageAnimateNormal(baseN, uv, T, B, N)` | Wrinkle-map blending with weighted / lerp / nlerp / slerp modes | `…/rage_animatednormalmap.fxh:105` |
| `rageNlerp(a,b,t)` / `rageSlerp(a,b,t)` | Normal blend: `normalize(lerp)` / `acos` slerp | `…/rage_common.fxh:916,906` |
| `rageShiftNormal(N, view, shift)` | `normalize(N + shift*view)`; fake detail/refraction shift | `…/rage_common.fxh:852` |
| `CalcPOMTexOffset` / `…Optimized` / `…Optimized4` | 8-tap linear search + exact ray/height intersection | `…/rage_parallax.fxh:140,184,253` |
| `CalcPOMShadowVal` | POM self-shadow march | `…/rage_parallax.fxh:299` |
| `CalcViewTS(T, B, N, worldPos)` | View vector into tangent space | `…/rage_parallax.fxh:61` |
| `CalculatePackedNormal` / `CalculateWrinkleNormal` | Material-level normal assembly / wrinkle dispatch | `…/lighting.fxh:678,711` |
| MegaShader bump blend | `bumpN = (tex - 0.5)*bumpiness; N = normalize(worldN + bumpN.x*T + bumpN.y*B)` | `…/MegaShader/megashader.fxh:483,749` |

### 1b. BRDF / specular

| Helper | Purpose | Anchor |
|---|---|---|
| `calculateBlinnPhong(N, H, exp)` | `pow(saturate(NdotH + 1e-8), exp + 1e-8)`; **no** normalization, no G | `…/Lighting/lighting_common.fxh:361` |
| `calculateDiffuse(N, L)` | `saturate(NdotL)`, optional wrap term | `…/Lighting/lighting_common.fxh:368` |
| `fresnelSlick(VdotN, rollOff)` | `(1-rollOff) + rollOff*(1-VdotN)^5` = Schlick with F0 = rollOff | `…/rage_specular.fxh:87` |
| `rageCalcFresnelTerm(N, E, exp, low, hi)` | `lerp(low, hi, (1-sat(|NdotE|))^exp)` | `…/rage_common.fxh:835` |
| `rageCalcFresnelTermVdotN(VdotN, exp, low, hi)` | Same from VdotN | `…/rage_common.fxh:844` |
| `specSlickApproxPhong(t)` | `t / ((1-32)t + 32)` = `t/(32-31t)`; rational pow32 approximation, no `pow` | `…/rage_specular.fxh:12` |
| `specSpecularBlinSlick4(t, N, V, ldirX/Y/Z)` | 4-light Blinn-Phong: `H = V+L`, `NdotH = dot(N,H)*rsqrt(|H|²)`, then the slick approximation | `…/rage_specular.fxh:64` |
| `specSpecularBlin4` / `specSpecularBlinn` / `specSpecularPow` | 4-light vectorized `pow(NdotH, t)` variants | `…/rage_specular.fxh:48,91,19` |
| `rageGetLitFactors(NdotL, NdotH, power)` | `lit()` emulation (branchy) | `…/rage_common.fxh:466` |
| `ApplyLightToBRDF` / `ApplyLightToSurface(Fast)` | Diffuse/specular combine | `…/lighting.fxh:1637,1668,1689` |
| `CalculateSpecularContribution` | Specular intensity/exponent/fresnel from maps | `…/lighting.fxh:751` |
| `calculateReflection(N, material, V, Kr, useBackLighting)` | Env reflection with roughness blend and `1/PI` normalization | `…/Lighting/lighting_common.fxh:470` |
| `FISPreComputeLODFactor(samples, mapW, specExp)` | Env mip level from sample count and lobe width | `…/Lighting/importance_sampling.fxh:139` |
| `ImportanceSampleBlinnPhong(...)` | Hammersley → half-vector, PDF-cancelling weight `D*G*F/(4 NoV NoL) * NoL / PDF` | `…/Lighting/importance_sampling.fxh:229` |
| `ImportanceSampleDiffuse` / `…Lambertion` / `…Phong` | Cosine / Phong lobe sampling | `…/Lighting/importance_sampling.fxh:149,171,190` |
| `rageGetLuminance(c)` | `dot(c, (0.30, 0.59, 0.11))` (NTSC) | `…/rage_common.fxh:823` |
| `utilLuminance(c)` | Same NTSC weights | `…/rage_utility.fxh:104` |
| `rageDesaturateColor(c, amt)` | `lerp(c, luma, amt)` | `…/rage_common.fxh:829` |
| `rageAddSmooth(c1,c2)` | `c1 + c2 - saturate(c1*c2)`; energy-capped additive blend | `…/rage_common.fxh:858,863` |

### 1c. Environment / IBL

| Helper | Purpose | Anchor |
|---|---|---|
| `rageReflectBetter(worldPos, envCenter, N, radius²)` | Ray/sphere parallax-corrected reflection: quadratic intersection with the env sphere, returns the **hit point** (not a direction) | `…/rage_common.fxh:803` |
| MegaShader spherical env | `R = normalize(reflect(-E,N)); R = (R + 1.0) * -0.5; sample(R.xy)` | `…/MegaShader/megashader.fxh:503-517` |
| `specGetReflectedView(pos, N)` | `reflect(normalize(pos - camPos), N)` | `…/rage_specular.fxh:5` |
| `CalcAmbient(normal)` | 3-axis trilinear blend of 6 directional ambient colours | `…/rage_ambient.fxh:11` |
| `SkyLightCalculateFillLights(N, AO, bounce)` | 4-term hemispheric fill: `+X`, `-Y`, `-Z`, horizon bounce | `…/rage_skylight.fxh:13` |
| `calculateAmbient(...)` | Natural/artificial/interior/directional ambient via `downMult` | `…/Lighting/lighting_common.fxh:406` |
| `ApplyReflectionTweaks` | Emissive/directional reflection distance fade | `…/Lighting/lighting_common.fxh:509` |
| `giGetCubeMapTexFace` / `giConvertFromSampleToCube` / `giConvertFromPosToSHTex` | Direction → cube face / SH-tex mapping | `…/rage_gi.fxh:178,147,234` |
| `giConvertFromPositionToSample(N)` | Direction → SH sample coordinate | `…/rage_gi.fxh:70` |
| `intersectRaySphere(origin, dir, sphere, maxT)` | Generic ray/sphere (commented out in `lighting_common.fxh:538`) | `…/Lighting/lighting_common.fxh:538` |
| `ComputeLight(position, normal)` | Legacy per-vertex GI light | `…/rage_gi.fxh:53` |

### 1d. Hash / noise

| Helper | Purpose | Anchor |
|---|---|---|
| `noise2D` / `noise3D` / `snoise2D` / `snoise3D` | Texture noise fetch (2D/3D), signed variant `2t - 1` | `…/noise.fxh:17-42` |
| `filteredsnoise2D(p, width)` | `snoise2D(p) * (1 - smoothstep(0.2, 0.75, width))`; fades octaves by footprint | `…/noise.fxh:42` |
| `fBm2D` / `fBm3D` | Octave loop with per-octave filter width (anti-aliased fBm) | `…/noise.fxh:60,78` |
| `filteredabsintegral(t)` / `filteredabs(x, dx)` | Band-limited `|x|`: `F(t)=sin(t)*0.5t²`, `(F(x1)-F(x0))/dx` | `…/noise.fxh:101,106` |
| `turbulence2D` | Sum of `filteredabs` over octaves | `…/noise.fxh:117` |
| `filteredpulsetrainintegral` / `filteredpulsetrain` | Analytic box-filtered pulse train | `…/noise.fxh:143,148` |
| `smoothpulse` / `smoothpulsetrain` | Smoothstep window pulse train | `…/noise.fxh:160,169` |
| `fade(t)` | Perlin quintic `t³(t(6t-15)+10)` | `…/rage_calc_noise.fxh:110` |
| `grad(x, p)` | Dot with one of 16 gradient vectors (constant array `g[16]`) | `…/rage_calc_noise.fxh:115` |
| `noise(pnt)` | Classic Perlin gradient noise, 8 corners, permutation texture `perm()` | `…/rage_calc_noise.fxh:122` |
| `perm(x)` / `GeneratePermTexture` | Permutation lookup from a 256-texel texture | `…/rage_calc_noise.fxh:25,86` |

### 1e. Packing / encoding

| Helper | Purpose | Anchor |
|---|---|---|
| `decompressHDR(value, Semantic)` | `value * Semantic##Exp + Semantic##Ofs`; range-expand an 8-bit target | `…/rage_hdr.fxh:9` |
| `Pack2ZeroOneValuesToU8(a,b)` | 1 bit (a) + 7 bit (b) into one UNORM8 | `…/lighting.fxh:1708` |
| `UnPack2ZeroOneValuesToU8(v, out a, out b)` | Inverse | `…/lighting.fxh:1715` |
| `Pack2ZeroToOneValuesToU8(a,b)` | 4+4 bits | `…/lighting.fxh:1726` |
| `Pack2ZeroToOneValuesToU8_5_3(a,b)` | 5+3 bits | `…/lighting.fxh:1739` |
| `rageUnpack4UByte(v)` | 4 UNORM bytes from one float (PS3 only, integer ops) | `…/rage_common.fxh:734` |
| `rageDepthUnpack(depthSample)` | 24-bit depth from RGBA8 (PS3 only) | `…/rage_common.fxh:750` |
| `rageTex2DBicubic(tex, uv, texelAndTextureSize)` / `rageCubicFilter(w, c0..c3)` | Bicubic filtering in ALU | `…/rage_common.fxh:706,701` |

### 1f. Temporal / misc math

| Helper | Purpose | Anchor |
|---|---|---|
| `rageComputeVelocityBufferVs(prevPosProj, localPos)` | Previous-frame clip position via `gPrevWorldViewProj` | `…/rage_common.fxh:583` |
| `rageComputeVelocityBufferPs(packedVel, currPosProj, prevPosProj, blurScalar)` | `velocity = (curr.xy/w - prev.xy/w) * 0.5 * blurScalar`; PC writes `float4(v, 0, 1)`, PS3 packs 2 halves | `…/rage_common.fxh:588` |
| `rageCalcScreenSpacePosition(P)` | Clip → screen with y flip (`y = w/2 - y/2`) | `…/rage_common.fxh:868` |
| `rageComputeDepth(p)` | `p.z/p.w` | `…/rage_common.fxh:497` |
| `rageSlerp` / `rageNlerp` | Vector slerp / nlerp | `…/rage_common.fxh:906,916` |
| `PI` / `INV_PI` | Constants | `…/rage_common.fxh:939-940` |

---

## 2. One-by-one comparison

Verdict vocabulary: **identical**, **ours better**, **RAGE better**, **ours missing**.

### 2a. `shaders/include/PBR_Common.hlsl`

| RAGE helper | Ours | Verdict | Why |
|---|---|---|---|
| `fresnelSlick(VdotN, rollOff)` (`rage_specular.fxh:87`) | `PBR_ReflectionFresnel` (`:208`), `F_Schlick` (`:15`), `SchlickFresnelScalar` (`:23`) | **identical** (ours better guarded) | Same Schlick curve with F0 = rollOff. Ours saturates the base and F0; RAGE does not (`pow` of a negative base is undefined on SM3.0). |
| `calculateBlinnPhong` + `CalculateSpecularContribution` | `D_GGX` (`:29`) + `V_SmithCorrelated` (`:39`) + `F_SchlickLH` (`:121`) | **ours better** | RAGE has no NDF, no geometry/visibility term, no `(n+2)/8` or `1/(4 NdotL NdotV)` normalization, no energy split. Ours is Filament-style GGX/Smith. |
| `CalculateSpecularContribution` (specular from map, exponent from map) | `SmoothnessToRoughness` (`:136`), `EnergyConservation` (`:144`), `GetEnvmapFresnel` (`:130`) | **ours better** | Ours has a glossiness→alpha mapping and a diffuse energy term; RAGE leans on art-authored Blinn-Phong exponent maps. |
| `rageGetLitFactors` | - | ours missing (deliberately) | `lit()` emulation is pointless with a real BRDF. |
| `specSlickApproxPhong(t)` (`rage_specular.fxh:12`) | - | **RAGE better (cost only)** | `t/(32-31t)` replaces `pow(t,32)`: 1 div vs a `pow` in every light iteration. Accuracy is far worse at the tail (see §4.6), so only use where the lobe is broad. |
| `rageCalcFresnelTermVdotN(VdotN, exp, low, hi)` (`rage_common.fxh:844`) | `SchlickFresnelScalar` (`:23`) | **RAGE better** | Exponent and F0 range are parameters; ours is fixed `^5`. Useful for art-directed rim/glass terms. |
| `rageReconstructNormal` (`rage_common.fxh:759`) | `UnpackNormal` (`CommonMath.hlsl:62`) | **RAGE better** | Ours only does `rgb*2-1`: no z-reconstruction, no intensity, no TBN transform. See §4.1. |
| `rageReconstructPartialDerivativeNormal` (`:770`) | - | **ours missing** | Needed for PD-encoded normal maps (DXT5 two-channel). |
| `rageComputeBinormal` (`:486`) | `SSAO.hlsl:81 BuildTBN` does `bitangent = cross(normal, tangent)` with no `w` | **RAGE better** | Handedness (`tangent.w`) is what keeps mirrored UV shells from inverting the normal map. Our SSAO basis is left-handed relative to the standard convention. |
| `rageComputeTangentFrame` (`:548`) | `SkinSSS.hlsl:66-69`, `SSAO` BuildTBN | **RAGE better** | See §4.2 for the algebra. Ours derives T from `dpdx*uv.y - dpdy*uv.x`, which mixes u and v roles. |
| `rageGenerateNormalFromHeightMapFast` (`rage_utility.fxh:92`) | - | **ours missing** | We have no height→normal helper in the shared includes (Water_Parallax carries its own, unshared). |
| `UncompressNormalMapShaderX2` (`rage_utility.fxh:37`) | - | **RAGE better** (needs a guard) | Standard 2-channel DXT5 unpack; unguarded `sqrt` can go NaN. |
| `POM` (`rage_parallax.fxh:140-347`) | Water_Parallax "Parallax" (`GetParallaxIntensity` returns 0 in the shipped build) | **RAGE better** | Full POM with exact intersection and self-shadow vs our disabled path. |

### 2b. `shaders/include/CommonMath.hlsl`

| RAGE helper | Ours | Verdict | Why |
|---|---|---|---|
| `rageNlerp` / `rageSlerp` (`rage_common.fxh:916,906`) | - | **ours missing** | Normal-map / direction blending. RAGE's slerp is unguarded (`acos` of >1, `normalize` of 0). |
| `rageTex2DBicubic` / `rageCubicFilter` (`:706,701`) | - | **ours missing** | Sharper upscale than bilinear for detail maps and post passes. |
| `Pack2ZeroOneValuesToU8` and friends (`lighting.fxh:1708-1748`) | - | **ours missing** | We have `UnpackRG`/`UnpackNormal` only, no packers. |
| `decompressHDR` (`rage_hdr.fxh:9`) | - | **ours missing** | Range-expanded LDR storage. |
| `rageGetLuminance` (`rage_common.fxh:823`), `utilLuminance` (`rage_utility.fxh:104`) | `LumaRec709` (`:48`), `LumaSMPTE` (`:55`) | **ours better** | RAGE uses the NTSC 0.30/0.59/0.11 weights everywhere; Rec.709 is the correct one for sRGB primaries. Ours also offers both. |
| `PI` / `INV_PI` (`rage_common.fxh:939`) | - | **ours missing** | We hardcode `3.14159265` in PBR_Common. |
| `SafeDivide`/`SafeNormalize` equivalents | `SafeDivide` (`:19`), `SafeNormalize` (`:30,38`) | **ours better** | RAGE routinely calls raw `normalize`, `sqrt` and `acos` (e.g. `rageReconstructNormal`, `rageSlerp`, `rageComputeTangentFrame`). |
| `rageAddSmooth` (`:858`) | - | **ours missing** | Soft additive (`a+b-sat(a*b)`), handy for env+spec accumulation. |

### 2c. `shaders/include/Noise.hlsl`

| RAGE helper | Ours | Verdict | Why |
|---|---|---|---|
| `noise2D`/`noise3D` (`noise.fxh:17`) | `NoiseUniversal` (`:55`) | **identical** (ours better for 2D) | Both are a texture fetch. RAGE supports 3D; we have 4 packed channels in one 2D tile. |
| `filteredsnoise2D(p, width)` (`:42`) | - | **RAGE better** | Fades an octave out once its footprint exceeds ~0.2 px. Ours has no footprint awareness. |
| `fBm2D(p, filtwidth, octaves, …)` (`:60`) | `NoiseFbm3` (`:116`) | **RAGE better for AA / ours better for cost** | RAGE is an anti-aliased octave loop; ours is the 3-tap infinite trick (no aliasing control, but ~3 fetches vs N).|
| `filteredabs` + `turbulence2D` (`:106,117`) | - | **ours missing** | Analytic band-limited `|noise|`: the only way to make turbulence not shimmer.|
| `filteredpulsetrain` / `smoothpulsetrain` (`:148,169`) | - | **ours missing** | Anti-aliased stripes/waves.|
| `noise()` Perlin (`rage_calc_noise.fxh:122`) | `NoiseValueNoise` (`:101`) | **RAGE better (quality)** | Gradient noise has no axis-aligned bias; our value noise does. RAGE pays 8 permutation fetches; the same gradient noise can be built on our ALU hash.|
| `perm()` (`rage_calc_noise.fxh:25`) | `NoiseHash12` (`:71`) | **ours better** | Our IGN hash is ALU-only (no fetch), bounded, NaN-free. RAGE's is a 256-texel lookup.|
| - | `NoiseTileOK` / `NoiseTileLive` (`:234,221`) | **ours better** | RAGE assumes the noise texture is bound; we degrade gracefully.|
| - | `NoiseDither` zero-mean (`:144`) | **ours better** | RAGE has no unbiased dither contract.|
| - | `NoiseGrain` / `NoiseLegacyGrain` (`:206,187`) | **ours better** | No RAGE equivalent (ALU-only fallback).|

### 2d. `shaders/include/TemporalCommon.hlsli`

| RAGE helper | Ours | Verdict | Why |
|---|---|---|---|
| `rageComputeVelocityBufferPs` (`rage_common.fxh:588`) | `Temporal_DecodeVelocity` (`:34`) | **identical** (math) | RAGE stores `(currNDC - prevNDC)*0.5*blur`, i.e. UV delta, in RG. Ours decodes `rg*2-1`. Same units. |
| `rageComputeVelocityBufferVs` (`:583`) | - | **ours better** (architecture) | RAGE reprojects with the exact previous WVP in the VS; ours derives velocity in the PS. Exactness is nice but needs a previous-frame matrix per draw.|
| - | `Temporal_SanitizeVelocity` (`:43`), `ClampVelocity` (`:51`) | **ours better** | RAGE writes the velocity raw; nothing rejects an unbound/stale buffer.|
| - | `Temporal_LinearizeViewZ` (`:96`), `NeighborhoodClamp` (`:134`), `DisocclusionWeight` (`:122`), `BlendFactor` (`:148`) | **ours better** | RAGE has no temporal resolve helpers at all in shaderlib (the resolve lives in compute shaders outside this scope).|
| `blurScalar` per-material motion scale | - | **RAGE better (minor)** | Per-material velocity scaling (e.g. skinned vs static) is a useful knob.|

### 2e. Cross-file notes (not in the four includes)

| Item | Ours | Verdict |
|---|---|---|
| Spherical env lookup | RAGE `R = (R+1)*-0.5; sample(R.xy)` (`megashader.fxh:509-511`) vs our `SphereEnvMapUV` (`PBR_Common.hlsl:57`) and `EnvReflUV` (`VehiclePBR_Modern.hlsl:174`) | **ours better**: proper sphere-map divide `m = 2 sqrt(x²+y²+(z+1)²)` with no pole pinch, plus hemisphere fold and perspective projection with per-axis FOV. |
| Parallax-corrected env | `rageReflectBetter` (`rage_common.fxh:803`) vs our raw projection | **RAGE better** (we have no local-env correction). |
| Ambient | `CalcAmbient` (`rage_ambient.fxh:11`), `SkyLightCalculateFillLights` (`rage_skylight.fxh:13`) vs `SkyHemisphereTint` (`VehiclePBR_Modern.hlsl:198`) | **RAGE better for directionality**, ours better for preserving shadows (multiplicative, never lifts blacks). |
| Normal blend | MegaShader `N = normalize(N + x*T + y*B)` (`:483`) vs `SkinSSS.hlsl:71` `N + normalMap.x*T + normalMap.y*B` | **identical** (both drop z / whiteout). Both lose to `rageReconstructNormal`. |
| Tangent frame | `rageComputeTangentFrame` vs `SkinSSS.hlsl:66-69` | **RAGE better** (see §4.2). |
| POM | `rage_parallax.fxh` vs `Water_Parallax.hlsl` (parallax intensity 0 in shipped build) | **RAGE better**, but ours is intentionally disabled. |

---

## 3. Ranked list of helpers to adopt or fix

Ranked by visual gain × effort. Every effect is `[E]` (expected, not tested).

| # | Helper | Target file | Change | Expected visual effect |
|---|---|---|---|---|
| 1 | `rageComputeTangentFrame` + `rageComputeBinormal` | `shaders/include/PBR_Common.hlsl` | Add `PBR_TangentFrame(N, positionVS, uv)` (cotangent frame) and `PBR_Binormal(N, T, w)`; migrate `SkinSSS.hlsl` and `Water_Parallax.hlsl` first. | Normal-mapped skin and water detail tilts along the true U/V axes at every view angle; no stretching on oblique faces; mirrored UV shells stop inverting. |
| 2 | `rageReconstructNormal` | `shaders/include/PBR_Common.hlsl` | Add `PBR_ReconstructNormal(xy, T, B, N, intensity)` with `sqrt(saturate(1 - dot(xy,xy)))`. | Full-amplitude normal detail survives 2-channel DXT5 maps; removes the whiteout brightening at steep normal angles; no NaN black texels on over-driven intensity. |
| 3 | `rageReflectBetter` | `shaders/include/PBR_Common.hlsl` | Add `PBR_ParallaxCorrectedReflection(worldPos, envCenter, N, radiusSq)` returning a normalized lookup direction (RAGE returns a hit point, see §4.3). | Reflections stay glued to the environment as the camera moves instead of swimming/sliding across the car; correct horizon placement in the env map. |
| 4 | Roughness-aware env weight | `shaders/include/PBR_Common.hlsl` | Port the shape of `calculateReflection` (`lerp(refl/PI, refl, gloss-ish)`) or better, a split-sum-ish `env * (F0*A + B)`, and use `FISPreComputeLODFactor`'s `mip = 0.5*log2(Ω/N)` idea for lobe width. | Rough paint stops mirroring the sky at full strength; kills the "matte looks chrome" look and the over-bright env on wet roads. |
| 5 | `SkyLightCalculateFillLights` (+ the `n²` branch of `CalcAmbient`) | `shaders/include/PBR_Common.hlsl` (or `gta5/RageLighting.hlsl`) | Add `PBR_HemisphereFill(N, AO, bounce)` as an *additive* fill gated by `iblAmbient.x`, on top of the existing multiplicative tint. | Directional ambient: cool sky from above, warm bounce from the horizon/below, AO-aware; shadows stay (additive term is small). |
| 6 | `filteredabs` + octave-fade `fBm` | `shaders/include/Noise.hlsl` | Add `NoiseFilteredAbs(x, dx)` and an optional footprint argument to `NoiseFbm3` (fade the 3.17x/9.41x taps by `smoothstep(0.2, 0.75, width)`). | Distant procedural cloud/sky noise stops shimmering and crawling; no change up close. |
| 7 | Packing helpers | `shaders/include/CommonMath.hlsl` | Add `Pack2ZeroOneToU8` / `Unpack2ZeroOneFromU8`, `Pack2ZeroToOneToU8_5_3`, `DecompressHDR(value, exp, ofs)`. | No direct look change; lets us store two masks or an HDR sky capture in one 8-bit channel instead of dropping data. |
| 8 | `rageNlerp` | `shaders/include/CommonMath.hlsl` | Add guarded `NlerpDir(a,b,t)` (fallback when `a ≈ -b`). | Smoother blending between two normal/direction sources (water layer blend, wrinkle maps). |
| 9 | `rageTex2DBicubic` | `shaders/include/CommonMath.hlsl` | Port the 4-tap bicubic weights. | Sharper detail-map upscale; less blur when a 256px detail tile is stretched. |
| 10 | `GenerateNormalFromHeightMapFast` | `shaders/include/PBR_Common.hlsl` | Add the GPG3 4-tap height→normal. | Cheap surface detail where only a height channel exists (building/road grunge). |

Top 5: **1-5**.

---

## 4. Where RAGE is numerically better (with formulas)

### 4.1 Normal decode / reconstruction

RAGE (`rage_common.fxh:759`):

```
bump.xy = (2*tex.xy - 1) * intensity
bump.z  = sqrt(1 - dot(bump.xy, bump.xy))          // UNGUARDED
N       = normalize(bump.x*T + bump.y*B + bump.z*N0)
```

Ours (`CommonMath.hlsl:62`, and the consumer at `SkinSSS.hlsl:64-71`):

```
nm = 2*tex.rgb - 1
N  = normalize(N0 + nm.x*T + nm.y*B)               // z discarded
```

The z term is what makes the TBN transform an orthonormal rotation. Dropping it and
adding to `N0` ("whiteout") keeps `|N|` at 1 for any tilt, so the normal is biased
toward the geometric normal's magnitude and the diffuse/specular lobes are
over-brightened at high tilt. RAGE's form is the correct one. Adopt with a guard,
because `sqrt` of a negative is NaN (black on SM3.0):

```
float2 xy = (2*tex.xy - 1) * intensity;
float  z  = sqrt(saturate(1.0 - dot(xy, xy)));
N = normalize(xy.x*T + xy.y*B + z*N0);
```

### 4.2 Tangent frame

RAGE (`rage_common.fxh:548`):

```
T = normalize(dpdx * dudx.x + dpdy * dudy.x)
B = normalize(dpdx * dudx.y + dpdy * dudy.y)
```

Ours (`SkinSSS.hlsl:66-69`):

```
tRaw = dpdx * uv.y - dpdy * uv.x
T = normalize(tRaw);  B = normalize(cross(N, T))
```

The tangent must satisfy `dot(T, dpdx) = du/dx` and `dot(T, dpdy) = du/dy`. RAGE's
T is exactly that (it is the row of the inverse Jacobian). Ours pairs `dpdx` with
`v` and `dpdy` with `u`, i.e. it solves for the *bitangent* direction and calls it
the tangent; it is only correct when `du/dx ≈ dv/dy` (isotropic, axis-aligned UVs).
RAGE's frame also omits the `cross(N, ·)` orthogonalization that the original
Schüler derivation uses, so it is accurate for near-flat pixel triangles only;
`rageComputeHighQualityTangentFrame` (`:526`) is the exact variant.

### 4.3 Parallax-corrected reflection

RAGE (`rage_common.fxh:803`):

```
I  = -normalize(P - C)                 // C = camera
R  = 2*(N·I)*N - I
pos = P - E                           // E = env sphere center
b  = 2*(R·pos)
c  = dot(pos,pos) - r*r
t  = (-b + sqrt(b*b - 4*c)) * 0.5
R' = pos + t*R                        // HIT POINT, not a direction
```

Ours (`PBR_ReflectionUV`, `PBR_Common.hlsl:177`) just projects `R` with a hemisphere
fold. The quadratic gives the correct texel for a local env capture of finite
radius: as the camera moves, the reflection stays attached to the world. Caveat:
RAGE returns a position relative to the env center, so the caller must normalize
(`normalize(R')`) before sampling a direction-indexed map; the function name is
misleading.

### 4.4 Roughness-aware env normalization

RAGE (`lighting_common.fxh:470`):

```
reflectedLight = lerp(reflectedLight/PI, reflectedLight, saturate(specExp/563))
```

At high gloss (specExp → 563) the env is treated as radiance (no divide); at low
gloss it is treated as irradiance (`/PI`). Ours adds env with a Fresnel weight and
no roughness-dependent normalization, so a rough surface gets the same env
radiance as a mirror. The RAGE version is crude but has the right limits. A
better replacement for us is a split-sum style weight `env * (F0*A + B)`; the RAGE
`563` constant is Blinn-Phong-specific and must be remapped to `roughness`.

### 4.5 Hemispheric ambient

RAGE (`rage_skylight.fxh:13`):

```
n4      = (nx, ny, nz, |ny|)
weights = saturate( n4 * (1, -1, -1, -0.5714) + (0, 1, 0, 0.75) ) * (AO, AO, AO, bounce)
L       = ( dot(weights, skyR), dot(weights, skyG), dot(weights, skyB) )
```

Expanded: `w.x = sat(nx)*AO`, `w.y = sat(1-ny)*AO`, `w.z = sat(-nz)*AO`,
`w.w = sat(0.75 - 0.571|ny|)*bounce`. This is a 4-term directional basis with an
explicit horizon bounce, evaluated per RGB channel. Ours (`SkyHemisphereTint`) is a
single hue ratio applied multiplicatively; it carries no directionality at all.

`CalcAmbient` (`rage_ambient.fxh:11`):

```
amb = lerp(Xneg, Xpos, nx*0.5+0.5)
    + lerp(Yneg, Ypos, ny*0.5+0.5)
    + lerp(Zneg, Zpos, nz*0.5+0.5)
```

Its `#else` branch (disabled) uses the proper ambient-cube weights `n²`. If we adopt,
use the `n²` branch: the linear branch sums all three axes at full weight and is
~2-3x too bright at the corners.

### 4.6 Cheap pow approximation

RAGE (`rage_specular.fxh:12`), for `n = 32`:

```
approx(x, n) = x / ((1-n)x + n) = x/(32 - 31x)
```

| x | `x^32` | approx |
|---|---|---|
| 0.50 | 2.33e-10 | 0.0303 |
| 0.90 | 0.0343 | 0.0150 |
| 0.99 | 0.725 | 0.0310 |

The approximation has a much heavier tail and never reaches the true peak shape.
It is a cost win (one divide) but not a numerical one; do not swap it into the
sunspot (`pow(NdotH,128)`), where the tight lobe is the whole point.

### 4.7 Analytic noise filtering

RAGE (`noise.fxh:101-117`):

```
F(t) = sin(t) * 0.5*t*t
boxAvg(|x|) ≈ (F(x+dx/2) - F(x-dx/2)) / dx
```

This is a band-limited heuristic, not the exact integral of `|t|` (which is
`sign(t)*t²/2`); the `sin` factor is a deliberate high-frequency fade. It is still
far better than our unfiltered point sample when the noise footprint is large.
Validate visually before trusting the exact shape.

---

## 5. Do not adopt

- **Blinn-Phong core** (`calculateBlinnPhong`, `specSpecularBlinn*`): regresses our GGX/Smith. Only the vectorized 4-light structure is interesting if we ever need a 4-light loop.
- **`rageGetLitFactors`**: branchy `lit()` emulation.
- **`rageSlerp`** as written: unguarded `acos` and `normalize`; use a guarded nlerp instead.
- **`rageUnpack4UByte` / `rageDepthUnpack`**: PS3 integer ops, not SM3.0-safe on PC.
- **`rageGetLuminance`**: NTSC weights; use `LumaRec709`.
- **`rageComputeHighQualityTangentFrame`'s shared `rsqrt(max(|T|²,|B|²))`**: normalizes T and B by the same factor, which skews anisotropic UVs. If we want the exact frame, normalize each separately.

## 6. Method and limits

- Read-only survey. No build, no game run: every visual claim above is `[E]`.
- I read the shared shaderlib helpers, the MegaShader normal/lighting path, the Lighting library's BRDF/ambient/importance-sampling functions, and the four of our includes plus their main consumers. I did not exhaustively read all 112 MegaShader material `.fx` files (they are per-material permutations of `megashader.fxh`) nor the deferred/compute resolve path.
- Our `CommonMath.hlsl` is currently included by nothing (its own header says so), so adoptions there are zero-risk until a consumer migrates.
- Register/constant-buffer conflicts: none of the proposed helpers declares a register, so they can be dropped into the existing includes without touching the c-register layout.
