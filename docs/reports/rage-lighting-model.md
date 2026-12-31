# RAGE lighting model - port notes and integration map

Lane: RAGE-4. Deliverable: `shaders/include/gta5/RageLighting.hlsl` (reusable
include) plus this report. No existing files were edited.

---

## 1. Source material and confidence

The model was ported from real GTA V shader source recovered from a local
shader source tree, cross-checked against GTA IV shader asm. Confidence tags
used in the include and below:

| Tag | Meaning |
|-----|---------|
| `[V]` | GTA V shader source (RAGE 8/9), ported 1:1 |
| `[IV]` | GTA IV shader asm (RAGE 6/7), maths recovered from instructions |
| `[D]` | Documented behaviour, not checked against a shader |

GTA V sources (preprocessed `.fx` with `#line` markers pointing back at the
original `rage_common.fxh`, `common.fxh`, `Lighting/lighting_common.fxh`,
`Lighting/Lights/{point,spot,dir}.fxh`):

- `<GTA5>/build/dev_ng/common/shaders/fx_max/tiled_lighting.fx`
  - ambient/hemisphere: `naturalAmbient`, `artificial*Ambient`, `calcAmbient`
  - IBL: `calcReflection`, `calcReflectionDiffuse`, `CalculateDualParabMapMIP`
  - BRDF: `calculateDiffuse`, `calculateBlinnPhong`
  - punctual: `distanceFalloff`, `angularFalloff`
- `.../fx_max/albedo_alpha.fx` (a normal forward-lit surface)
  - `Lighting/Lights/spot.fxh`: `spotCMCalcAttenuation`
  - `Lighting/Lights/point.fxh`: `pointCMCalcAttenuation`
  - `Lighting/Lights/dir.fxh`: `directionalCalculateLighting`
  - `Lighting/lighting.fxh`: `GetLightValues`, `ApplyLightToSurface`
  - `rage_common.fxh`: `rageCalcFresnelTerm(VdotN)`
  - `common.fxh`: `fresnelSlick`, `CalculateDualParabMapMIP`
- Global ambient registers: `gLightNaturalAmbient0/1` (c37/c38),
  `gLightArtificialIntAmbient0/1` (c39/c40), `gLightArtificialExtAmbient0/1`
  (c41/c42), `gDirectionalAmbientColour` (c43).

GTA IV asm (`GTAIV.EFLC.FusionShaders/snippets/reference_shaders.7z`,
`win32_30_nv8/`):

- `deferred_lighting/deferred_lightingPS1.asm` - directional light + shadow,
  hemisphere ambient (`gLightAmbient0/1`), `saturate(0.5 - 0.5*N.z)` ramp.
- `deferred_lighting/deferred_lightingPS30.asm` - volume light:
  `radius/(radius+d)`, `saturate(1 - d/radius)` window, squared `N.L`.
- `gta_default/gta_defaultPS8.asm` - forward path: hemisphere ambient +
  wrapped diffuse `saturate((N.L - 0.25) * 1.3333)`.

---

## 2. What RAGE actually does (the model in one page)

### 2.1 Punctual lights (point / spot) - `[V]`

RAGE does **not** use inverse-square falloff. A light has a radius and the
falloff is a smooth window that reaches exactly zero at the radius:

```
distanceFalloff(d², 1/r², exponent) = pow(saturate(1 - d²/r²), exponent)
```

`invSqrFalloffDist = 1/r²`, `falloffExponent` is authored per light (2 is a
common value). The spot cone is a linear ramp on the cosine:

```
angularFalloff(cos, scale, offset) = saturate(cos * scale + offset)
```

with `cos = dot(surfaceToLightDir, -lightForward)`. The CPU derives
`scale = 1/(cosInner - cosOuter)`, `offset = -cosOuter * scale`, so the term is
1 inside the inner cone and 0 outside the outer cone. A culling plane masks the
light volume (`dot(float4(pos,1), plane) >= 0`). The final light is
`brdf * lightColor * attenuation * shadowAmount` (`ApplyLightToSurface`).

GTA IV's volume lights used a different flavour (`[IV]`,
`deferred_lightingPS30.asm`): `radius/(radius+d)` multiplied by the same
`saturate(1 - d/r)` window. Kept as `RAGE_LegacyVolumeAttenuation` for
completeness.

### 2.2 Ambient - hemisphere / timecycle - `[V]` + `[IV]`

GTA V ambient is three independent bundles (natural, artificial interior,
artificial exterior), each `A0.rgb * downMult + A1.rgb`, where

```
downMult = max(0, (N.z + A0.w) * A1.w)     // lighting_common.fxh
         = max(0, (N.z + A0.w) * IntAmb0.w) // common.fxh variant
```

`N.z` is the **world** normal Z. `A0.w` shifts the horizon and `A1.w` scales
the ramp. Interior/exterior are blended by `globalScalars2.z` (inInterior).
A directional ambient term adds
`gDirectionalAmbientColour.rgb * saturate(dot((IntAmb1.w, ExtAmb0.w, ExtAmb1.w), N))`.
Everything is scaled by `Kd` and the diffuse colour.

GTA IV (`[IV]`) used the simpler two-term ramp
`gLightAmbient0 + gLightAmbient1 * saturate(0.5 - 0.5*N.z)`.

### 2.3 IBL - specular / diffuse split - `[V]`

- Specular: a dual-paraboloid reflection sample, mip selected from the
  specular exponent (`CalculateDualParabMapMIP`), then

  ```
  reflected *= max(naturalAmbientScale, artificialAmbientScale)
  reflected  = lerp(reflected/PI, reflected, saturate(specExp/563))
  reflected *= reflectionIntensity²         // skipped for back-lighting
  ```

  The `lerp(1/PI ...)` is the roughness-driven move from a diffuse-like lobe to
  a mirror lobe; `563` is RAGE's empirical exponent scale.
- Diffuse: the same parab map sampled along the normal at max mip, `* 0.5`.
- Fresnel: RAGE has its own curves, not textbook Schlick:
  - `fresnelSlick(F0, angle) = (1-F0) + F0 * pow5(1-angle)` - note the
    polarity (returns `1-F0` at `angle=1`, `1` at `angle=0`).
  - `rageCalcFresnelTerm = lerp(low, hi, pow(|1 - saturate(|E.N|)|, exponent))`.

### 2.4 Shadow term inputs - `[V]`

`shadowAmount` = cascade shadow (0..1), optionally multiplied by the cloud
shadow, and it multiplies the whole light. On top of that, tiled lighting
modulates the **material** by the shadow:

```
reflectionIntensity *= shadow; specularIntensity *= shadow; specularExponent *= shadow;
```

### 2.5 What RAGE does *not* do (worth knowing before porting)

- No inverse-square falloff (window instead).
- In the shipped PC deferred build, punctual specular is not evaluated:
  `GetLightValues` sets `Ks = 0` and specular comes from the reflection/IBL
  path. Blinn-Phong exists but is secondary.
- No energy-conserving GGX in the punctual path - Blinn-Phong plus the IBL
  split is the model. Our GGX/Smith functions stay in `PBR_Common.hlsl`.

---

## 3. The include: space, switches, SM3.0

`shaders/include/gta5/RageLighting.hlsl`

- **Space:** all inputs are **world space**, explicitly suffixed `WS`
  (`positionWS`, `NWS`, `LWS`, `VWS`, `lightPosWS`, `lightDirWS`). IBL helpers
  take a world-space reflection vector. Nothing assumes view space; callers in
  view space must transform first. This matches RAGE, which works in world
  space (`surface.normal = normalWorld`).
- **Quality switches** (compile-time, each overridable):
  `RAGE_LIGHTING_QUALITY` 0/1/2 (fast/standard/high, default 2) drives
  `RAGE_LIGHT_SPECULAR`, `RAGE_LIGHT_SPOT`, `RAGE_LIGHT_CULL_PLANE`,
  `RAGE_LIGHT_CLOUD_SHADOW`, `RAGE_LIGHT_BACKLIGHTING`.
- **SM3.0 safety:** no samplers, no loops, no dynamic indexing; `pow` bases are
  saturated and exponents floored (`RAGE_SafePow`); every `normalize` is
  guarded (`RAGE_SafeNormalize`); `rsqrt` used instead of `1/sqrt`.
- No constant registers are declared - the consumer keeps ownership of its
  cbuffer layout. A suggested layout is in the file header.

### Function-to-concept map

| Include function | RAGE concept | RAGE source | Tag |
|---|---|---|---|
| `RAGE_DistanceFalloff` | light distance window | `distanceFalloff`, lighting_common.fxh | `[V]` |
| `RAGE_AngularFalloff` | spot cone ramp | `angularFalloff`, lighting_common.fxh | `[V]` |
| `RAGE_CullPlaneMask` | light volume cull | point.fxh / spot.fxh | `[V]` |
| `RAGE_PointAttenuation` | point attenuation | `pointCMCalcAttenuation` | `[V]` |
| `RAGE_SpotAttenuation` | spot attenuation | `spotCMCalcAttenuation` | `[V]` |
| `RAGE_LegacyVolumeAttenuation` | IV volume light | deferred_lightingPS30.asm | `[IV]` |
| `RAGE_Diffuse` | Lambert | `calculateDiffuse` | `[V]` |
| `RAGE_BlinnPhong` | specular lobe | `calculateBlinnPhong` | `[V]` |
| `RAGE_HalfVector` | H | `populateSurfaceProperties` | `[V]` |
| `RAGE_ExpandSpecularExponent` | exponent remap >500 | `populateMaterialProperties*` | `[V]` |
| `RAGE_FresnelSlick` | RAGE slick Fresnel | `fresnelSlick`, common.fxh | `[V]` |
| `RAGE_CalcFresnelTerm` | RAGE Fresnel | `rageCalcFresnelTerm`, rage_common.fxh | `[V]` |
| `RAGE_CalcFresnelTermVdotN` | same, precomputed | `rageCalcFresnelTermVdotN` | `[V]` |
| `RAGE_FresnelSchlick` | standard Schlick | - | `[D]` |
| `RAGE_AmbientDownMult` | hemisphere ramp | `downMult` | `[V]` |
| `RAGE_NaturalAmbient` | natural ambient | `naturalAmbient` | `[V]` |
| `RAGE_ArtificialInteriorAmbient` | interior ambient | `artificialInteriorAmbient` | `[V]` |
| `RAGE_ArtificialExteriorAmbient` | exterior ambient | `artificialExteriorAmbient` | `[V]` |
| `RAGE_DirectionalAmbient` | directional ambient | `calculateAmbient` | `[V]` |
| `RAGE_AmbientParams` / `RAGE_CalculateAmbient` | full ambient bundle | `calculateAmbient` | `[V]` |
| `RAGE_HemisphereAmbient` | sky/ground ramp | gta_defaultPS8.asm | `[IV]` |
| `RAGE_EnvMipLevel` | env mip from exponent | `CalculateDualParabMapMIP` | `[V]` |
| `RAGE_ReflectionWeight` | IBL roughness weight | `calculateReflection` tail | `[V]` |
| `RAGE_IBLSpecular` | specular IBL | `calculateReflection` | `[V]` |
| `RAGE_IBLDiffuse` | diffuse IBL | `calcReflectionDiffuse` | `[V]` |
| `RAGE_ShadowTerm` | cascade + cloud shadow | `directionalCalculateLighting` | `[V]` |
| `RAGE_ApplyShadowToMaterial` | shadow → material modulation | tiled_lighting.fx | `[V]` |
| `RAGE_ApplyLight` | final light composite | `ApplyLightToSurface` | `[V]` |
| `RAGE_BackLightingSign` / `Tint` | thin-surface back light | dir.fxh | `[V]` |
| `RAGE_ShadePointLight` | point composite | `[V]` |
| `RAGE_ShadeDirectionalLight` | sun composite | dir.fxh | `[V]` |

---

## 4. Where our existing code could consume it

Anchors below were re-verified on 2026-12-20. Other lanes are editing this tree
concurrently (line numbers drifted during this task), so if an anchor misses,
re-grep the quoted symbol - it is stable.

### 4.1 Vehicle PBR

File: `shaders/ps/VehiclePBR_Modern.hlsl` (includes `PBR_Common.hlsl` at :20)

| Anchor | Current code | RAGE replacement / addition |
|---|---|---|
| `:372` `float4 main(` | vehicle PBR entry | - |
| `:387-391` N/V/L | uses `SafeNormalize` | RAGE space is already world - direct fit |
| `:449`, `:460` F0 / `F_Schlick` | Schlick Fresnel | add `RAGE_FresnelSlick` / `RAGE_CalcFresnelTerm` as an alternative curve |
| `:490` `sunContrib = directCol.rgb` | sun colour | `RAGE_ShadeDirectionalLight` shadow-aware term |
| `:518`, `:528` IBL block | sky/env sample | `RAGE_ReflectionWeight` + `RAGE_EnvMipLevel` for the mip/roughness weight |
| `:606` sun GGX | `SpecGGX_LH` | keep GGX; RAGE's `RAGE_ExpandSpecularExponent` is a cheap exponent remap |
| `:673-675` `color += specTotal / clusterDiffuse` | final sum | `RAGE_ApplyLight` for the shadow multiply |
| `src/render/vehiclePipe.cpp:14` `REG_ambient = 4` | VS ambient slot | `RAGE_CalculateAmbient` inputs |
| `src/render/vehiclePipe.cpp:895` | VS ambient upload | natural/artificial ambient split could be fed here |
| `src/render/vehiclePipe.cpp:3649`, `:3967` | PS c24 ambient upload | `RAGE_AmbientParams` bundle |
| `src/render/vehiclePipe.cpp:1204`, `src/render/pipelinecommon.cpp:1163` | `pipeUploadPBR` c22/c23 | unchanged - RAGE does not replace this path |

### 4.2 Building PBR

File: `shaders/ps/VehiclePBR_Modern.hlsl` (`main_building`)

| Anchor | Current code | RAGE replacement / addition |
|---|---|---|
| `:822` `float4 main_building(` | building PBR entry | - |
| `:854-856` N/V/L | world-space normals | direct fit |
| `:867`, `:870` F0 / `F_Schlick` | Schlick | `RAGE_CalcFresnelTerm` |
| `:882` `sunContrib = directCol.rgb` | sun | `RAGE_ShadeDirectionalLight` |
| `:887` `BurleyDiffuse` | Burley | RAGE uses plain `saturate(N.L)` - keep Burley, compare via `RAGE_Diffuse` |
| `:892` sun spec | GGX | `RAGE_BlinnPhong` as the cheap variant |
| `:896-907` multi-light loop | 6 directionals, `max(NdotL,0)` | `RAGE_SpotAttenuation`/`RAGE_PointAttenuation` for real falloff |
| `:908-925` clustered lights | `ClusterResolve2` + `atten` | RAGE's window falloff is a drop-in shape for `atten` |
| `:936-937` final sum | - | `RAGE_ApplyShadowToMaterial` before spec |
| `src/render/buildingPipe.cpp:53` `REG_ambient = 4` | ambient slot | ambient bundle |
| `src/render/buildingPipe.cpp:2422` | PS c24 ambient upload | `RAGE_AmbientParams` |
| `src/render/buildingPipe.cpp:2743` | `pipeUploadPBR` | unchanged |

### 4.3 Peds

| Anchor | Current code | RAGE replacement / addition |
|---|---|---|
| `shaders/ps/SkinSSS.hlsl:49` | local `F_Schlick` | replace with `RAGE_FresnelSchlick` or `RAGE_CalcFresnelTerm` |
| `shaders/ps/SkinSSS.hlsl:89` | `F = F_Schlick(HdotV, F0)` | same |
| `shaders/ps/SkinSSS.hlsl:92` | `(D*G*F)/(4*NdotV*NdotL)` spec | keep; add `RAGE_ExpandSpecularExponent` |
| `shaders/ps/SkinSSS.hlsl:104` | `ambient = ambientCol.rgb * albedo * 0.3` | `RAGE_CalculateAmbient` (natural + artificial, interior-aware) |
| `shaders/ps/SkinSSS.hlsl:107-108` | `Lo += ... * lightCol.rgb * lightDir.w; Lo += ambient` | `RAGE_ApplyLight` + `RAGE_ShadowTerm` |
| `shaders/vs/pedPBRVS.hlsl:25-28` | c4 ambient, c5 directCol, c12 directDir, c19 matCol | RAGE ambient bundle could be split here |
| `shaders/vs/pedPBRVS.hlsl:115-120` | per-vertex ambient + 7 directionals | hemisphere ramp `RAGE_HemisphereAmbient` |
| `src/core/main.cpp:908` `bool isPedPipe = (pipe == skinPipe);` | ped pipe group | - |
| `src/core/main.cpp:955`, `:1107` | ped branch / dual pass | - |

### 4.4 Shared

| Anchor | Note |
|---|---|
| `shaders/include/PBR_Common.hlsl:15` `F_Schlick` | keep; `RageLighting.hlsl` is additive and does not include it |
| `shaders/include/PBR_Common.hlsl:29` `D_GGX`, `:39` `V_SmithCorrelated` | keep - RAGE's punctual path has no GGX |
| `shaders/include/PBR_Common.hlsl:121` `F_SchlickLH`, `:130` `GetEnvmapFresnel` | CryEngine-derived; RAGE has its own curves, compare side by side |
| `src/render/treeWind.cpp:241` | PS c24 ambient for trees - another consumer of the ambient bundle |

---

## 5. Validation

Scratch test shader (temp, not in the repo):
`C:/Users/aaaaaaaaa/AppData/Local/Temp/opencode/rage_lighting_test.hlsl`
calls every public function.

```
fxc /T ps_3_0 /E main /D RAGE_LIGHTING_QUALITY=2 ...  -> succeeded (0 warnings)
fxc /T ps_3_0 /E main /D RAGE_LIGHTING_QUALITY=1 ...  -> succeeded (0 warnings)
fxc /T ps_3_0 /E main /D RAGE_LIGHTING_QUALITY=0 ...  -> succeeded (0 warnings)
fxc /T ps_3_0 /E main /D RAGE_LIGHTING_QUALITY=0 /D RAGE_LIGHT_SPECULAR=1
        /D RAGE_LIGHT_SPOT=1 /D RAGE_LIGHT_CULL_PLANE=1
        /D RAGE_LIGHT_CLOUD_SHADOW=1 /D RAGE_LIGHT_BACKLIGHTING=1
                                                     -> succeeded (0 warnings)
fxc /T vs_3_0 /E main ...                             -> succeeded (0 warnings)
```

Instruction count of the full-feature test PS: **104 slots** (ps_3_0 budget is
comfortably larger), so the include is cheap enough for the vehicle/building
PS paths.

An earlier warning (`X3206` implicit truncation) was a real bug caught by fxc:
`RAGE_HemisphereAmbient` was declared `float` while returning a colour; fixed
to `float3` before the final validation run.

---

## 6. Deviations and unverified items

- `RAGE_EnvMipLevel` clamps the mip to `[0, numMips]`. GTA V can return a
  negative mip and relies on the sampler clamp; a negative `tex2Dlod` LOD is
  undefined in D3D9, so clamping is deliberate.
- `__powapprox` (console approximation used by GTA V's `distanceFalloff`) is
  replaced by `pow` on PC.
- `[D]`: `RAGE_FresnelSchlick` is the textbook form, not a RAGE symbol.
- `[D]`: the CPU-side derivation of spot `coneScale/coneOffset` from
  inner/outer cosines is standard but was not read from RAGE CPU source.
- Not ported (out of scope): dual-paraboloid UV mapping, capsule lights,
  vehicle-specific light twins, per-material specular skin blending.
- Line anchors in section 4 drift while other lanes edit the tree.
