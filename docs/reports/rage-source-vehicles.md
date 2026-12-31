# RAGE vehicle shading model (GTA V source) vs VehiclePBR_Modern

Scope: reconstruct the GTA V vehicle shading model from the real RAGE shader source, then
map every term to `shaders/ps/VehiclePBR_Modern.hlsl` and the `ReflectionProfile`
(`src/render/vehiclePipe.cpp:2619`). Read-only lane; this file is the only write.

## 0. Sources and method

| Source | What | Lines |
|---|---|---|
| `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/game/shader_source/Vehicles/` | 57 files: `vehicle_common.fxh`, `vehicle_damage.fxh`, `vehicle_common_values.h`, `vehicle_paint1..9(.enveff/_lvr/_emissive)` | common 5281, damage 593 |
| `.../game/shader_source/Lighting/lighting.fxh` | `GetSurfaceProperties`, `CalculateSpecularContribution`, `CalculateReflection`, `ApplyLightToSurface` | 2429 |
| `.../game/shader_source/Lighting/lighting_common.fxh` | `StandardLightingProperties`, `materialProperties`, duplicate-path reflect math | — |
| `.../game/shader_source/Lighting/forward_lighting.fxh` | forward PS light integration | 582 |
| `.../game/shader_source/Lighting/Lights/dir.fxh` | directional light + shadow | — |
| `.../game/shader_source/common.fxh` | `fresnelSlick`, dual-paraboloid UV, reflection mip, `calcReflection` | 3664 |
| `C:/Users/aaaaaaaaa/Downloads/P1/gta5/src/dev_ng/.../Vehicles` | second copy | `diff -rq` = **identical** to the above |

Verification tags (same convention as `docs/reports/rage-parity-matrix.md`):

- **[V-V]** verified in real GTA V RAGE shader source (this report's source).
- **[V-PROJ]** verified in this project's source.
- **[U]** unverified.

> This file supersedes the **[U]** tags on vehicles in `docs/reports/rage-parity-matrix.md` §2:
> the GTA V shader source is available locally and the behaviour below is read from it.
> The HLSL here is the shader-authoring layer (RAGE compiles it per platform); it is the
> authoritative description of the lighting terms even where a platform strips a branch.

## 1. The model, reconstructed

### 1.1 One paint shader, many feature bits

There is no single "paint" shader. `vehicle_paint1..9` are nine feature combinations over one
body, `VehicleTextured()` / `DeferredVehicleTexturedCommon()` in `vehicle_common.fxh:3628` /
`:4356`:

| Shader | Layers enabled (paint file) |
|---|---|
| paint1 | spec, dirt (2nd UV), spec2, damage, paint ramp (`vehicle_paint1.fx:15-38`) |
| paint2 | spec, dirt, spec2, damage |
| paint3 | spec on UV1, dirt, decal (2nd UV), spec2, damage |
| paint4 | tiled diffuse, decal, dirt, spec2, damage |
| paint5_enveff | + snow/enveff + dirt normal map |
| paint6 | + normal map on the decal layer |
| paint7 | decal on UV1, specular UV1 |
| paint8 | diffuse UV1, spec UV1, normal UV0, snow UV0, dirt UV2 |
| paint9 | diffuse UV2, spec UV2, decal UV1, snow UV0, dirt UV2 |

Every paint is opaque and writes the G-buffer on PC (`__SHADERMODEL >= 40`); the forward
`VehicleTextured()` path exists for alpha shaders and older platforms.

### 1.2 Surface assembly (`GetSurfaceProperties`, `lighting.fxh:949`)

Per pixel, in order:

1. `surface_baseColor = CPV.rrra` (`vehicle_common.fxh:1290` `PS_GetBaseColorFromCPV`).
2. diffuse texture (tiled by `DiffuseTexTileUV`), `calculateDiffuseColor` applies the
   emissive-additive pre-multiply (`lighting.fxh:646`).
3. `Diffuse2`/`Diffuse3` overlays fetched into `surface_overlayColor`.
4. normal map through tangent/binormal, optional dirt normal-map blend
   (`CalculatePackedNormal`, `lighting.fxh:678`).
5. specular map (below).
6. reflection (`CalculateReflection`, `lighting.fxh:886`).

### 1.3 Specular map → intensity and exponent

`lighting.fxh:793-822`:

```
specSamp  = tex2D(specTex, uv * specTexTileUV);
specSamp.xy *= specSamp.xy;                      // linearise mix and falloff
specIntensity = dot(specSamp.xyz, specMapIntMask) * specularIntensityMult;  // default mask (1,0,0)
specExponent  = specSamp.w * specularFalloffMult;                          // falloff default 180
```

`specularIntensityMult` default 0.15, `specularFalloffMult` default 180
(`vehicle_common.fxh:815-835`). The exponent is then remapped in `populateMaterialProperties*`
(`lighting_common.fxh:197-198`):

```
expand   = max(0, exp - 500);
exp'     = (exp - expand) * 3       + expand * 558;   // 0..500 -> 0..1500, 501..512 -> 1500..8192
```

### 1.4 Fresnel and the Kd/Ks split

`FRESNEL` is 1 for vehicles (`vehicle_common.fxh:793`), `specularFresnel` default 0.97
(`:799-806`). Note the encoding: `fresnelSlick(F0, angle) = (1-F0) + F0*(1-angle)^5`
(`common.fxh:2452`), so 0.97 means **F0 = 0.03** — a dielectric.

`lighting.fxh:1565-1613`:

```
reflectFresnel = fresnelSlick(fresnel, EdotN);
Kd = 1 - specularIntensity * reflectFresnel;        // energy left for diffuse
Ks = specularIntensity;
specNormalisation = (2 + exp) / 8;                  // normalised Blinn-Phong
lightSpecular = pow(saturate(NdotH), exp) * fresnelSlick2(fresnel.xx, (EdotN, HdotL)).y
                * specNormalisation * Ks * NdotL;
```

The diffuse gets `* Kd`, the specular `* Ks`, and the reflection `* Kr` with
`Kr = 1 - Kd` (`forward_lighting.fxh:246`, `:181`, `lighting_common.fxh:486`).

### 1.5 Reflection and environment sampling

`CalculateReflection` (`lighting.fxh:886`) fills `surface_reflectionColor`:

- **Cubemap / spherical** (`!REFLECT_DYNAMIC`): `R = normalize(reflect(-eyeDir, N))`,
  cube lookup with `R.xzy`, or the sphere-map `(R+1)*-0.5` and `R.xz`; the sample is
  multiplied by the material `reflectivePower` (default **0.45**,
  `vehicle_common.fxh:939-947`) and gated by `gEmissiveScale` (`lighting.fxh:919-920`).
- **Dynamic (the vehicle default)**: `surface_reflectionColor = 0` in the surface pass;
  the reflection is computed in the lighting pass by
  `calculateReflection` → `calcReflection(ReflectionSampler, eyeToSurfaceDir, N, specularExponent)`
  (`lighting_common.fxh:474-508`, `common.fxh:2532`).

`calcReflection` is the key routine (`common.fxh:2492-2550`):

```
R          = reflect(eyeWorldDir, N);
mip        = CalculateDualParabMapMIP(specularExponent, maxRefMip);   // common.fxh:2516
UV         = DualParaboloidTexCoord(R, 1.0);                          // common.fxh:2492
color      = tex2Dlod(parabTex, float4(UV, 0, mip)).rgb;
```

with `refMip = 1 - saturate(exp/1500)`, `offset = fNumMips - 5` and
`mip = (refMip*fNumMips < offset) ? refMip*fNumMips - 5 : offset + refMip*refMip*5`
(`common.fxh:2516-2527`). So **the reflection
sharpness is driven by the specular exponent**: glossy paint gets a blurred probe sample,
chrome a sharp one.

The result is then shaded (`lighting_common.fxh:474-508`):

```
refl  = reflectionColor (or calcReflection);
refl *= reflectionIntensity^2;                       // = 1.0 in the forward vehicle path
refl *= max(naturalAmbientScale, artificialAmbientScale);   // ambient-scaled reflection
refl  = lerp(refl / PI, refl, saturate(exp / 563));    // very low exponents are softened
return refl * Kr;
```

### 1.6 Second specular layer ("wide spec")

`vehicle_common.fxh:3587-3618`, `:3826-3869` (forward) and `:4470-4514` (deferred):

```
spec2Factor    = 15.0 (paint1/2/3/7) ; spec2Intensity = 0.75
_spec2Intensity = spec2Intensity * secondSpecIntScale * baseColor.r * specMap.xyz
_spec2Factor   *= specMap.w
spec2LightDir   = lerp(gDirectionalLight, float3(0,0,-1), specular2Color_DirLerp.a)
spec2Color      = GetSpecular2Color(N, spec2LightDir)        // specular2Color or specular ramp
secondSpecular  = spec2Color * _spec2Intensity * pow(NdotH, _spec2Factor)
diffuseColor   += secondSpecular                             // NOTE: no NdotL, no fresnel
```

This is the closest thing GTA V has to a clearcoat: a second, broad, strong highlight
added straight to the diffuse colour.

### 1.7 Dirt, burnout, wetness, snow

`CalculateDirtLayer` (`vehicle_common.fxh:3276-3310`) is the full overlay math:

```
dirtTex      = tex2D(DirtSampler, uv * dirtTileUV);          // tile 1.0 dirt / 2.0 burnout
dirtTex.r    = lerp(r, b, gWetnessBlend * nonDirtSpecIntScale);  // wet dirt: r -> b
dirtAlpha    = dirtTex.rg * dirtLevel * lerp(1, secondBurnoutLayerScale, burnout2ndLayerScale);
secondBurn   = dirtTex.bbb;
outColor.rgb = lerp(outColor.rgb, dirtColor * dirtModulator, dirtAlpha.r);
outColor.rgb = lerp(outColor.rgb, secondBurn, secondBurnoutLayerScale * dirtLevel);
specularMult *= (1 - dirtAlpha.g);                            // green channel kills specular
```

Inputs come from `dirtLevelMod` (`vehicle_common.fxh:765`):
x = dirt level, y = modulator, z = dirt(1)/burnout(0), w = 2nd spec scale. The same
`dirtLevel` drives burnout tint to white (`ProcessMatDiffuseColor`, `:3318`). Snow is a
separate two-texture overlay (`PS_ApplySnow`, `:1259`) blended by vertex alpha.

### 1.8 Damage

`vehicle_damage.fxh` projects a 128×128 damage texture radially around the vehicle
(`GetTexCoordFromRadialPos`, `:106`), bilinearly filters 4 taps (`:163`), and returns a
deformation + a **specular damage scale**:

- VS: `specDmgScale = ApplyVehicleDamage(...)` writes `worldNormal.w` (`vehicle_common.fxh:2029`, `:1579`).
- PS: `specularIntensity *= worldNormal.w` (`vehicle_common.fxh:3807`, `:4444`).
- normals are perturbed from the damage-map gradient (`vehicle_damage.fxh:392-429`).

### 1.9 Light integration

Forward path (`calculateForwardLighting`, `forward_lighting.fxh:246`):

```
directional: normalised Blinn-Phong + cascade shadow + cloud shadow
local:       numLights point/spot/capsule lights
ambient:     (naturalAmbient(downMult) + directionalAmbient * NdotL)
             * Kd * diffuse.rgb   (lighting_common.fxh:406-466)
reflection:  calculateReflection(...) * Kr
emissive:    diffuse.rgb * emissiveIntensity * EdotN
```

`naturalAmbientScale`/`artificialAmbientScale` are squared before use
(`lighting_common.fxh:192-193`). On PC the paint writes a G-buffer
(`PackGBuffer`, `lighting.fxh:1754-2069`, overload at `:2071`): albedo/SSA, normal/twiddle,
`col2 = (specIntensity, exp/512, fresnel)`, `col3 = (naturalAmb, artificialAmb, emissive,
reflectionIntensity)` and the deferred lighting pass runs the same `calculateReflection`.

## 2. Term table

Verdicts: MATCH, PARTIAL (we approximate it), MISSING (we have nothing), BETTER (ours is
stronger), WEAKER (ours is weaker), DIFFERENT (other model, no clear winner), N/A.

### 2.1 Paint layers and material

| Term | Formula (RAGE) | Source | Our equivalent | Verdict |
|---|---|---|---|---|
| Paint colour modulation | `diffuseColor.rgb *= matColD` in PS | `vehicle_common.fxh:3446` | paint colour arrives pre-baked in `IN.color.rgb` (VS), PS only tints F0/env (`VehiclePBR_Modern.hlsl:398,449,542`) | PARTIAL |
| CPV → base colour | `float4(CPV.rrr, CPV.a)` | `:1290-1297` | `IN.color` from VS (no PS decode) | DIFFERENT |
| Diffuse2 decal overlay | `lerp(diff, overlay, overlay.a)`, `overlay *= matDiffuseColor2` | `:3456-3468` | none (no 2nd diffuse layer) | MISSING |
| Diffuse3 / livery (`paint3_lvr`) | same overlay + `lerp(c, c*matColD, step(a,1))` | `:3465-3468` | none | MISSING |
| Specular map | `samp.xy²`, `int=dot(xyz,mask)*mult`, `exp=w*falloff` | `lighting.fxh:793-822` | `maskTex` (s2) is a **reflection mask**, not spec (`VehiclePBR_Modern.hlsl:518-519`) | MISSING |
| Normal map + tangents | `CalculateWorldNormal(packed, bumpiness, T, B, N)` | `lighting.fxh:1130` | none in `main()` (`N = WorldNormal` only, `:387`); `main_normMapVehicle` has an env-only path | MISSING |
| Paint ramp (diffuse) | `tex2D(DiffuseRamp, float2(NdotV,0))` when `matDiffuseSpecularRampEnabled > 0` | `vehicle_common.fxh:3413-3421` | none | MISSING |
| Paint ramp (spec2) | `tex2D(SpecularRamp, float2(NdotL,0))` when `abs(...) > 1.5` | `:3610-3615` | none | MISSING |
| Snow / enveff layer | 2 textures blended by snow amount, before/after diffuse2 | `:1259-1283` | none (weather is PostFX only) | MISSING |
| Glass crack overlay | crack texture → tint + normal + tint scale | `:3733-3767` | none (`Glass_Vehicle` is a separate shader) | MISSING |
| Paint output clamp | `min(diffuseColor.rgb, 240)` for paint | `:3873-3875`, `:4535-4537` | none (HDR to tonemap) | WEAKER |

### 2.2 Specular, Fresnel, BRDF

| Term | Formula (RAGE) | Source | Our equivalent | Verdict |
|---|---|---|---|---|
| Fresnel F0 | `fresnelSlick(0.97, EdotN)` = Schlick with **F0 = 0.03** | `common.fxh:2452`, `lighting.fxh:1569` | `F_Schlick(NdotV, F0)`, `F0 = pbrParams.y` (0.04) (`:449-460`) | MATCH |
| Diffuse/spec split | `Kd = 1 - specIntensity*F`, `Ks = specIntensity` | `lighting.fxh:1574-1606` | `kDv = 1 - F(NdotV)` for cluster diffuse only (`:461`); direct spec not scaled by spec intensity (except `c44.y`, `:666`) | PARTIAL |
| Specular BRDF | normalised Blinn-Phong `pow(NdotH, exp) * (2+exp)/8` | `lighting.fxh:1597-1613` | GGX `D*F*V` (`PBR_Common.hlsl:29-49`, `:349-355`) | BETTER |
| Exponent remap | `0..500 → ×3`, `501..512 → 1500..8192` | `lighting_common.fxh:197-198` | none (glossiness → `sigma = 1-gloss`) | MISSING |
| Specular normalisation | `(2+exp)/8` | `lighting.fxh:1597` | GGX is already normalised | BETTER |
| Specular NdotL | `* NdotL` | `lighting.fxh:1613` | `* NdotL` (`:606`, `:622`) | MATCH |
| Second specular layer | broad lobe `exp=15, int=0.75`, `lerp(lightDir, (0,0,-1), a)` | `vehicle_common.fxh:3826-3869` | clearcoat GGX `F0=0.04`, `sigma 0.25/0.05` (`:358-360`, `:608`, `:624`, `:647`) | PARTIAL (intent) |
| Spec2 without NdotL/Fresnel | no `NdotL`, `fresnel=1` | `:3836-3841`, `:3596` | our clearcoat has `NdotL` and Fresnel | DIFFERENT |
| Spec2 colour | `specular2Color` or ramp; lock-to-white option | `:901-909`, `:3601-3618` | white `0.04` fixed | PARTIAL |
| Specular damage scale | `specularIntensity *= worldNormal.w` | `:3807` | none (VS has no damage output) | MISSING |

### 2.3 Reflection / environment

| Term | Formula (RAGE) | Source | Our equivalent | Verdict |
|---|---|---|---|---|
| Reflection vector | `reflect(-eyeDir, N)` | `common.fxh:2532` | `R = reflect(-V, N)` (`:495`) | MATCH |
| Env map type | **dual paraboloid** 2D probe (dynamic) / cube / sphere | `common.fxh:2492-2550`, `vehicle_common.fxh:471-493` | perspective window render from the camera, sampled as perspective projection (`EnvReflUV`, `:174-180`) | DIFFERENT |
| Env UV | `DualParaboloidTexCoord(R,1.0)` (front/back hemisphere select) | `common.fxh:2492` | `0.5 ± 0.5 * R_view/(rz * tanHalfFov)` with back-face fold (`:174-180`) | DIFFERENT (ours is a fold hack, no back hemisphere) |
| Glossy env blur | `mip = f(specularExponent)` via `tex2Dlod` | `common.fxh:2516`, `:2548` | none: always mip 0 `tex2D` (`:510`) | MISSING |
| Reflective power | material `reflectivePower` (0.45) × env sample | `vehicle_common.fxh:939-947`, `lighting.fxh:919` | `iblParams.x` (c3.x) on coverage/content (`:498`, `:575`) | PARTIAL |
| Emissive gate | `colorReflect *= (gEmissiveScale==0) ? 0 : 1` | `lighting.fxh:920` | none | N/A |
| Reflection ambient scale | `refl *= max(naturalAmb, artificialAmb)` | `lighting_common.fxh:494` | none (env not scaled by ambient) | MISSING |
| Reflection exp softening | `lerp(refl/PI, refl, saturate(exp/563))` | `lighting_common.fxh:498-501` | none | MISSING |
| Reflection intensity | `refl *= reflectionIntensity²` (1.0 forward) | `lighting_common.fxh:489` | `chromeParams.y` (`envSpecularityMult`, `:666`) | PARTIAL |
| Reflection energy | `Kr = 1 - Kd = specIntensity * F` | `lighting_common.fxh:486` | `kr = F_cc*shineK + 0.03`, `max(kr, metal*0.5)`, `* envW * lB1` (`:569-579`) | DIFFERENT (ours adds floor, metal, layer gate) |
| Env composite | additive `refl*Kr` on lit colour | `forward_lighting.fxh:246` | `EnvComposite` = `body + clamped_delta*k` (`:120-128`, `:583`) | DIFFERENT (ours energy-split, RAGE additive) |
| Reflection mask | none (material decides) | — | `maskTex` s2 when `iblAmbient.w` (`:518-519`) | OURS EXTRA |
| IBL / sky capture | none (probe only) | — | `SkyElevationSample` on s3 (`:155-160`, `:524`) | OURS EXTRA |
| Env fallback chain | none | — | env → ibl → sky (`:528-536`) | OURS EXTRA |
| Sky hemisphere tint | none | — | `SkyHemisphereTint` (`:190-203`, `:553`) | OURS EXTRA |

### 2.4 Dirt / burnout / wetness / damage

| Term | Formula (RAGE) | Source | Our equivalent | Verdict |
|---|---|---|---|---|
| Dirt colour blend | `lerp(c, dirtColor*dirtModulator, dirtAlpha.r)` | `vehicle_common.fxh:3301` | none (rubber has fixed mud/dust lerp, `:1029-1033`) | MISSING |
| Dirt specular kill | `specMult *= 1 - dirtAlpha.g` | `:3307`, `:3818` | none | MISSING |
| Burnout 2nd layer | `lerp(c, dirtTex.bbb, secondBurnoutLayerScale*dirtLevel)` | `:3302` | none | MISSING |
| Burnout tint to white | `lerp(body, white, dirtLevel*cpv.b*burnoutScale)` | `:3318-3325` | none | MISSING |
| Wet dirt | `dirtTex.r = lerp(r, b, gWetnessBlend)` | `:3289` | `baseColor *= 0.85`, gloss ↑ on wet (`:434-438`) | PARTIAL |
| Dirt normal map | dirt bump blended by `min(dirtLevel, 0.5)` | `lighting.fxh:699` | none | MISSING |
| Damage deformation | radial damage texture, 4-tap bilinear, VS displacement | `vehicle_damage.fxh:163-238` | none (SA deforms geometry on the CPU) | N/A (different system) |
| Damage normal perturbation | gradient of damage map | `vehicle_damage.fxh:360-429` | none | MISSING |
| Damage spec scale | `worldNormal.w` from VS | `vehicle_common.fxh:2029`, `:3807` | none | MISSING |

### 2.5 Light integration

| Term | Formula (RAGE) | Source | Our equivalent | Verdict |
|---|---|---|---|---|
| Directional light | Blinn-Phong + cascade shadow + cloud shadow | `dir.fxh:70-200`, `forward_lighting.fxh:246` | GGX sun + `directCol` (`:602-609`), cloud shadow not in this shader | PARTIAL |
| Local lights | `numLights` point/spot/capsule in forward PS | `forward_lighting.fxh:50-110` | 6 directional slots + 2 clustered (`:610-654`) | PARTIAL |
| Ambient | `(naturalAmbient(down) + dirAmb*NdotL) * Kd * diff` | `lighting_common.fxh:406-466` | baked in VS `IN.color` + `SkyHemisphereTint` (`:481`, `:553`) | DIFFERENT |
| Ambient scale | `baseColor.r * gNaturalAmbientScale` then squared | `vehicle_common.fxh:3492-3493`, `lighting_common.fxh:192-193` | none (VS-baked) | MISSING |
| Diffuse BRDF | Lambert `NdotL * Kd` | `lighting.fxh:1627` | Burley diffuse (`:321-329`, clusters only) | BETTER |
| G-buffer spec packing | `col2 = (spec, exp/512, fresnel)` | `lighting.fxh:1939-1948` | n/a (forward, no G-buffer) | N/A |
| Tonemap / emissive | `PackHdr`, `globalAlpha*gInvColorExpBias` | `forward_lighting.fxh:238` | linear HDR out, PostFX tonemap (`:677-679`) | MATCH |
| Vertex fog / fog ray | `calcDepthFxBasic`, fogRay | `vehicle_common.fxh:3934-3962` | not in this shader (PostFX) | N/A |

Verdict tally over 53 terms: MATCH 4, PARTIAL 9, MISSING 21, DIFFERENT 7,
BETTER 3, WEAKER 1, OURS EXTRA 4, N/A 4.

## 3. Top 10 most impactful adoptions

Impact (1-5) = visual payoff on SA vehicles; Effort (1-5) = shader + CPU + data cost.
Order is by impact, then effort.

| # | Adoption | RAGE anchor | What to add to us | Impact | Effort |
|---|---|---|---|---|---|
| 1 | **Gloss-driven env mip (blurry reflections)** | `common.fxh:2516-2550` | `tex2Dlod(envMapTex, float4(uv, 0, mip))` in `main()` at `:510`, `mip = (1 - glossiness) * maxMip` (RAGE's `refMip = 1 - saturate(exp/1500)`); needs a mip chain on the env raster. Removes the "plastic mirror" look on matte paint; ties s1 to c22.x, which today only drives the GGX lobe. | 5 | 2 |
| 2 | **Specular map from the 2nd vehicle texture** | `lighting.fxh:793-822` | `samp.xy *= samp.xy; int = samp.r * mult; exp = samp.w * falloff` then the `×3 / ×558` remap. The 2nd SA vehicle texture is the natural spec-map source (verify per TXD); `s2` is currently the reflection mask, so this needs a binding policy split (mask vs spec) in `vehiclePipe.cpp`. Unlocks per-part gloss (tyres vs chrome vs paint) that `pbrParams` can only fake globally. | 5 | 4 |
| 3 | **Dirt layer with specular kill** | `vehicle_common.fxh:3276-3310` | a dirt texture (r = dirt alpha, g = spec mult, b = burnout colour), `dirtLevel` + `dirtModulator` in a free register, `specTotal *= 1 - dirtAlpha.g`, plus the wet-dirt `r → b` blend using `c20.z`. Biggest realism gap: every SA car is spotless. | 4 | 3 |
| 4 | **View-dependent paint ramp** | `vehicle_common.fxh:3413-3421`, `:3610-3615` | sample a 1D ramp by `NdotV` (diffuse) and `NdotL` (spec2), multiply the paint colour. Can be procedural (2-colour lerp + power) instead of a texture: `paint = lerp(c0, c1, pow(1-NdotV, k))`. Pearl/metallic paint, and it is the only term that makes the paint change with the viewing angle. | 4 | 3 |
| 5 | **Dual-paraboloid reflection capture** | `common.fxh:2492-2550` | replace the perspective env window with a dual-paraboloid probe (front/back). Fixes the back-face fold in `EnvReflUV` (`:174-180`) and gives a full-sphere reflection. Capture-side work in `envmap.cpp` (`RenderReflectionScene`, `:535`) is the cost. | 4 | 5 |
| 6 | **Diffuse2 decal / livery layer** | `vehicle_common.fxh:3456-3468` | second diffuse sample blended by its alpha, scaled by `matDiffuseColor2`, optional normal-map blend. Enables liveries, taxis, badges; needs a 2nd UV set or a UV1 source like RAGE paint3/8/9. | 3 | 3 |
| 7 | **Wide second specular lobe** | `:3826-3869` | one extra Blinn-Phong lobe, `exp = 15`, `intensity = 0.75`, light dir `lerp(sun, (0,0,-1), a)`, added to colour. ~10 instructions in `ps_3_0`; gives the broad "clearcoat sheen" that our single GGX lobe does not cover. Keep our clearcoat too (they are different lobes). | 3 | 1 |
| 8 | **Ambient-scaled reflection + exponent softening** | `lighting_common.fxh:494-501` | `envCol *= max(Luma(ambientColor.rgb), Luma(skyFill))` and `envCol = lerp(envCol/PI, envCol, saturate(exp/563))`. One line each; stops reflections glowing in shadow and softens the low-gloss case, which pairs with #1. | 3 | 1 |
| 9 | **Kd/Ks energy split on the direct specular** | `lighting.fxh:1574-1613` | `specTotal *= Ks` and `baseColor *= Kd` on the sun + 6-light loops (`:602-626`), using `F_atNdotV` we already compute (`:460`). Currently a shiny car adds spec on top of the full diffuse = energy gain; this is the cheapest physical fix after #1. | 3 | 2 |
| 10 | **Wetness → dirt/paint response** | `vehicle_common.fxh:3289` | extend the existing `wetRoadsVeh` block (`:434-438`): darken via the dirt channel, widen the env band (already done, `:578`), add a water F0 (0.02) blend. Low risk, builds on #3. | 3 | 2 |

Honourable mentions (do them when the above are in):

- **Paint output clamp** `min(rgb, 240)` (`vehicle_common.fxh:3873`): one `min`, stops white cars blooming. Impact 2, effort 1.
- **Specular damage scale** `worldNormal.w` (`:3807`): needs a VS damage output we do not have. Impact 2, effort 4.
- **Snow/enveff layer** (`:1259`): 2-texture blend by weather amount. Impact 2 (weather-dependent), effort 3.
- **Specular exponent remap** (`lighting_common.fxh:197`): only meaningful once #2 lands.
- **`diffuse2SpecMod` / `diffuse2SpecClamp`** spec masking by the overlay alpha (`vehicle_common.fxh:3532-3554`): follows #2 + #6.

## 4. What NOT to port

- **Normalised Blinn-Phong** (`lighting.fxh:1597-1613`): our GGX + Smith is strictly better and
  already normalised. Adopt only the exponent→mip link (#1), not the BRDF.
- **Damage texture projection** (`vehicle_damage.fxh`): SA deforms vehicle geometry on the CPU
  and our hook sees the already-deformed mesh; a radial damage map would duplicate it.
- **The `gEmissiveScale == 0` reflection gate** (`lighting.fxh:920`): a console-era
  emissive trick with no SA counterpart.
- **`reflectionIntensity²`** (`lighting_common.fxh:489`): always 1.0 on the forward vehicle path.

## 5. Structural notes for the port lanes

1. **Paint colour is applied in the PS in RAGE, in the VS for us.** `matColD` at
   `vehicle_common.fxh:3446` is what makes the paint ramp (#4) and burnout tint possible.
   We multiply by `IN.color.rgb` (`VehiclePBR_Modern.hlsl:398`) and use `matCol` only for F0
   (`:449`) and env tint (`:542`). A ramp can be multiplied on top without moving the
   multiply, but a burnout tint would need the paint colour in the PS.
2. **Our env map is a perspective window, RAGE's is a dual-paraboloid probe.** Until #5,
   every env term is geometrically approximate: the fold in `EnvReflUV` (`:174-180`) is a
   hemisphere hack, and any reflection behind the camera samples the front hemisphere.
3. **The glossiness knob is split across two lanes.** `c22.x` drives the GGX lobe only; the
   env sample is mip 0. #1 is the one change that makes a single knob govern both.
4. **`ps_3_0` supports `tex2Dlod`** (`docs/SM3.0 D3D9 Limits and Restrictions.md:58`,
   `texldl` with explicit LOD), so #1 is SM3-safe and needs no new sampler - only a mip
   chain on the env raster.

## 6. Appendix: ReflectionProfile field → register → reader

`ReflectionProfile` is `src/render/vehiclePipe.cpp:2619`; values are resolved once per draw
(`ResolveReflectionProfile`, `:2861`) and uploaded in the Env PBR callback
(`:3171-3198`, `:3978-3981`, `:3881-3887`). "Reader" is the `main()` line in
`VehiclePBR_Modern.hlsl` (file-local lines are prefixed `H`).

| Profile field | Register / sink | Reader | RAGE counterpart | Verdict |
|---|---|---|---|---|
| `envIntensityRaw` × `envIntensityScale` | PS c3.x `iblParams.x` (`:3881-3887`) | H:498, H:575 | `reflectivePower` / spec intensity | PARTIAL |
| `chromeEnvBoost` | multiplies c3.x for chrome (`:3886`) | H:498 | `reflectivePower` | PARTIAL |
| `envFresnel` | PS c1.x `fxParams.x` (`:3171`), glass VS c21.x (`:3424`) | **none**: c1.x is unread (`VehiclePBR_Modern.hlsl:31`) | `specularFresnel` (0.97) | MISSING (uploaded, dead) |
| `envPower` | PS c1.y `fxParams.y` (`:3172`) | H:546-547 | exponent → reflection sharpening | PARTIAL |
| `envShininessMult` | CPU shaping of legacy `shininess` (`:3705`, `:3762`, `:4389`) | not `main()` | `reflectivePower`/exponent | MISSING in PBR |
| `envSpecularityMult` | PS c44.y (`:3189`) | H:666 | `reflectionIntensity` | PARTIAL |
| `iblAmbientWeight` | PS c20.x (`:3978`) | H:202 (SkyHemisphereTint) | ambient scale on reflection | PARTIAL |
| `skyReflect` | PS c28.w (`:3459`, `:4034`) | H:553 | ambient scale on reflection | PARTIAL |
| `envGlint` | PS c44.w (`:3191`) | H:593-596 | spec2 broad highlight | PARTIAL |
| `chromeClearcoat` | PS c44.x (`:3188`) | H:564, H:608, H:624 | 2nd specular layer | PARTIAL |
| `strengthMode` | PS c44.z (`:3190`) | H:575 | n/a | OURS EXTRA |
| `envFallback` | PS c20.y (`:3979`) | H:528 | n/a | OURS EXTRA |
| `envMask` | PS c20.w (`:3981`) + s2 binding (`:3198`) | H:518-519 | n/a | OURS EXTRA |
| `wetEnv` | PS c20.z (`:3980`, `CWeather__WetRoads`) | H:434, H:578 | `gWetnessBlend` in dirt | PARTIAL |
| `chromeThreshold` | CPU material promotion (`:3819-3820`) | not `main()` | material defines | OURS EXTRA |
| `chromeF0` | PS c22.y (`:3840`) | H:449 | `specularIntensityMult` | PARTIAL |
| `chromeGloss` | PS c22.x (`:3841`) | H:415, H:606 | `specularFalloffMult` | PARTIAL |
| `chromeMetallic` | PS c22.w (`:3833`) | H:422, H:542, H:564, H:570, H:582 | none (no metalness in RAGE paint) | OURS EXTRA |

Result: 3 of the 19 profile fields have no reader in `main()` - `envFresnel` (uploaded to
c1.x but unread by this shader), `envShininessMult` (legacy env paths only) and
`chromeThreshold` (CPU material promotion only, `:3819`). 5 fields (`strengthMode`,
`envFallback`, `envMask`, `chromeThreshold`, `chromeMetallic`) have no RAGE counterpart at
all: they are our own reflection model.


## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`). There is **no vehicle or paint shader**. The nearest material is `EnhancedPBR` (clear coat, dual specular, parallax) on the StandardPBR GGX core, lit by reflection probes (`Shaders/Materials/EnhancedPBR/EnhancedPBR_SurfaceData.azsli:42`).

Verdict: **worse than RAGE for this topic by a wide margin** - RAGE's paint ramp, dirt/burnout/wetness, second spec lobe and dual-paraboloid probe have no Atom counterpart. Port: nothing new. Atom's clear-coat layering is the same idea as adoption #7 already ranked, and its reflection-probe capture is not a model for the dual-paraboloid plan.
