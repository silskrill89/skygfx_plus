# RAGE Ped Skin/SSS + VFX Particle/Corona Model vs Ours

Lane RGV8. Date 2026-12-20.

Sources: GTA V source tree at
`E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng` -
`game/shader_source/Peds` (31 files) and `game/shader_source/VFX` (26 files)
were indexed; the load-bearing files were read in full or in their relevant
sections (`ped_common.fxh`, `Lighting/Lights/dir.fxh`,
`Lighting/deferred_lighting.fx`, `Lighting/lighting.fxh`, `VFX/ptfx_sprite.fx`,
`VFX/ptfx_common.fxh`, `VFX/ptxgpu_render.fx`,
`rage/suite/src/rmptfx/rmptfx_litsprite.fx`,
`rage/base/src/shaderlib/rage_blendsets.h`, `game/vfx/misc/Coronas.cpp`).
Ours: `C:\Dev\shaisse_hub\skygfx_plus` as checked out this session.

---

## 1. RAGE model

### 1.1 Ped skin classification: the spec map is the material ID

GTA V does not have a skin shader per se. The ped shader writes a **skin mask
into the G-buffer alpha**, and a deferred skin pass blurs the lighting buffer
only where that mask is set.

- `Peds/ped_common.fxh:666-689` - the specular texture's **blue channel encodes
  a material index** (`specularValue.b*16.0`):
  - `SKIN_DETAIL_MAP_START 13.0`; `PedIsSkin()` = `step(13.0, b*16)`
  - subsurface skin is the band 13..15: `PedIsSubSurfaceSkin()` =
    `step(abs(mid - b*16), range/2)`
  - `PedIsSkin2()` is a soft ramp around index 14.
- `Lighting/lighting.fxh:790-805` - `surfaceInfo.surface_specularSkin =
  PedIsSubSurfaceSkin(specSamp.xyz)` (only `PED_CAN_BE_SKIN` shaders), and
  `surface_isSkin = PedIsSkin(...)` for the wet effect.
- `Peds/ped_common.fxh:3529-3534` - `OUT.a = surfaceStandardLightingProperties.specularSkin;`
  for non-hair, non-alpha ped shaders: the mask is handed to the deferred pass
  in the G-buffer alpha.
- `Peds/ped_common.fxh:777-814` - the same spec map also packs
  **fresnel (z)**, **falloff (y)** and **intensity (x)**:
  `surface_fresnel = specularFresnel * (1 - specSamp.z)`, default
  `specularFresnel = 0.97`.

### 1.2 RAGE SSS: two distinct mechanisms

**(a) Screen-space skin blur of the lighting buffer** -
`Lighting/deferred_lighting.fx:264-434`:

- Gate: the skin pass early-outs unless `colorM.a*alphaScale >= 0.95`
  (`:402-416`) - only pixels the ped shader marked as skin are touched.
- Kernel radius is **depth-scaled**:
  `half stepDistance = (skinParams.w * 2.0f) / surfaceInfo.depth;` (`:268`,
  `:324`).
- 12-tap kernel (`ApplySSS`, `:273-318`) with a red-dominated profile:
  centre weight (0.396, 0.817, 0.931) but the tails are strongly red
  (e.g. `float3(0.0311902, 0.00106172, 0.000313938)`) - red penetrates
  furthest. `ApplySSS_HQ` is the 22-tap variant (`:320-392`).
- Each tap is `lerp(color, colorM, color.a)` - the destination alpha of the
  lighting buffer acts as a depth/coverage guard.
- Composition: `colorM.rgb = lerp(colorM.rgb, color.rgb, skinParams.x)`
  (`:431`), i.e. an artist-controlled blend amount on top of the blurred
  result.
- `skinParams` / `skinColourTweak` are global constants (`:26-27`).

**(b) Directional-light subsurface transport** -
`Lighting/Lights/dir.fxh:17-68`:

```
const float3 shrinkedPos = surface.position - fNormalShift*surface.normal;
...
return abs( texCoords.z - dot(0.25,depth)) + fShadowOffset;      // thickness
return (fAmbientAcculation * fAmbientScale) + exp(-s*s);          // transport
const float E = max( fOverScatter - NdotL , 0.0 );
return transported * res.lightColor.rgb * res.material.diffuseColor.rgb;
```

- `s = fShadowFallOff * fShadowDistScale * thickness`: the **shadow map**
  measures how far light has to travel through the geometry. Thin parts
  (ears, nose, lips) scatter; thick parts do not.
- `exp(-s*s)` plus ambient accumulation is the diffusion profile; `E` is a
  back-scatter term for normals facing away from the light.
- Params come from `deferredLightParams[9..10]` (`:21-27`).

### 1.3 Ped surface extras

- **Rim light** (`ped_common.fxh:4209-4251`): `PED_RIM_LIGHT` is on for every
  non-LOD specular ped (`:739`). Rim = `smoothstep(0.5, 0.9, 1 - NdotV)`
  modulated by a downward mask and the vertex colour.
  For skin it **bends the normal toward the eye** using the vertex bend term
  (`:4233-4249`) - explicitly "to make lower eyelids and lips less bright".
  Reflection intensity is also replaced by a rim-derived value there.
- **Hair** (`ped_common.fxh:1359-1376`, `:4253-4308`, `:4416-4435`):
  - tint ramp: `newDiffuse = palette(detail.g, paletteSelector)`, with a
    second selector blending roots/stubble by `detail.r`;
  - anisotropic specular: two lobes from `(L·B, V·B)` per lobe, exponents
    `+8` / `+16`, weights from `anisotropicSpecular*`, binormal perturbed by a
    noise normal map;
  - alpha: `coverage * saturate(detailAlpha*2 + AnisotropicAlphaBias)`.
- **Hair cutout shader** (`ped_hair_cutout_alpha.fx:13-29`): `USE_SPECULAR`,
  `USE_NORMAL_MAP`, `PEDSHADER_HAIR_ANISOTROPIC`, `USE_SSTAA`, `CUTOUT_SHADER`.
- **Eyes**: there is no eye shader in `Peds/`. Eyes are ordinary ped geometry
  with a high-spec material; the eyelid/lip handling is the normal-bend rim
  hack above. Search for `eyeball`/eye shader names across `shader_source`
  returned nothing.
- **Wetness** (`ped_common.fxh:833-840`, `:4180-4191`): only cloth darkens;
  skin gets a specular-exponent/intensity bump instead.
- **Damage/decals** (`:2220-2330`): skin vs cloth decides tattoo multiply,
  blood soak and scar height.

### 1.4 VFX sprites (ptfx)

`VFX/ptfx_sprite.fxh:9-40` enumerates the technique families: RGBA and RGB
variants of `none`, `lit`, `soft`, `screen`, `refract`, `normalspec`,
`lit_soft`, `soft_refract`, plus water-refraction and thermal variants. Blend
mode is a **separate pass** (`ptfx_common.fxh:98-114`,
`ptfx_sprite.fx:1914-1975`): NORMAL and ADD each get their own pixel shader.

- **Additive semantics** (`ptfx_sprite.fx:1577-1612`):

```
const half opacity = IN.col.w*(1 - IN.fogParam.w);
...
else if (... == BLEND_MODE_ADD_V)   // transparent when texColor = {0,0,0,-}
{
    color.xyz = opacity*color.xyz;
    color.w   = 1;
}
...
float luminance = dot(color.rgb, float3(0.299, 0.587, 0.114));
color.a = luminance;   // when composited from a downsampled buffer
```

  Additive is **opacity-premultiplied** and never leaves source alpha in the
  destination. The blend itself is `ONE/ONE ADD`.
- **Soft particles** (`ptfx_sprite.fx:463-483`):

```
float depthDiff = (currenDepth - spriteDepth);
depthDiff *= depthDiff;
depthDiff -= distToCenterTimeSoftnessCurve;      // round edge
col.a *= saturate( depthDiff * softness );       // soft fade on alpha
const float softFadeRGB = saturate( (depthDiff - gSoftnessShadowOffset) * softness );
col.rgb *= (softFadeRGB + (darkenDiff * (1.0f - gSoftnessShadowMult)));  // faux shadow
```

  Depth comes from the scene depth map (`ptfx_common.fxh:87-88`, `:591-613`).
- **Distortion/refraction** (`ptfx_sprite.fx:437-459`, `:1683-1713`): the
  normal-map XY is scaled by `gNormalMapMult*100` and the sprite alpha,
  the frame map is sampled at the perturbed UV (5-tap blur when enabled), and
  the result is `lerp(refractedCol, color, color.a)` with distortion strength
  in output alpha.
- **Lighting** (`ptfx_sprite.fx:496-650`): lit sprites run the real forward
  lighting path (directional + ambient + local lights) per vertex/pixel; an
  emissive term is driven by material luminance (`:826-829`).

### 1.5 GPU particles

`VFX/ptxgpu_render.fx`:

- `:495-518` - per-particle forward lighting: directional light (`dirIntensity`,
  optional shadow) + ambient + local-light diffuse contribution, all scaled by
  `gLightIntensityMult` / `gLocalLightsMultiplier`.
- `:311-333` - optional background distortion: sample a distortion texture,
  remap `xy*2-1`, offset screen UV by `gInvScreenSize * depthFactor * amount`
  with `depthFactor = 1 - z*z`.
- `:639-685` - output: `color.a = rainColor.a * particleTexture.a`,
  `color.rgb = rainColor.rgb * gParticleColorPercentage`, optional distortion
  add, `PackHdr`, and an optional DOF depth/alpha target.

### 1.6 Lit sprites

`rage/suite/src/rmptfx/rmptfx_litsprite.fx:133-148` (`PS_Draw`):
normal-mapped particle lighting `intensity = saturate(dot(normal, lightDir))`,
`color.xyz += lightCol*texColor.xyz`, with the light direction computed in
camera space and un-rotated for billboard rotation (`:260-273`).
`:150-200` (`PS_DrawWaterDrop`) is the refraction variant that warps the frame
map with the normal.

### 1.7 Coronas

`game/vfx/misc/Coronas.cpp`:

- `:307-456` `ComputeFinalProperties` - per-corona intensity is modulated by a
  **direction cone** (inner/outer angle, `:383-411`), underwater distance fade
  (`:414-426`), global size/intensity scales, and a **dynamic z-bias**
  (`ZBiasClamp + ComputeAdditionalZBias)/z`, `:436-442`) so the sprite sits in
  front of its fixture instead of being occluded by it.
- `:354-361` - coronas whose source point is off-screen are skipped entirely.
- `:705` - the corona pass: `grcStateBlock::SetStates(RS_NoBackfaceCull,
  DSS_TestOnly_LessEqual, BS_Add)`.
- `:758`, `:994` - flare / reflection passes: `DSS_IgnoreDepth, BS_Add`
  (depth test off, additive).
- `rage/base/src/shaderlib/rage_blendsets.h:1` -
  `BS_Add = AlphaBlendEnable true; SrcBlend ONE; DestBlend ONE; BlendOp ADD;`

So RAGE additive coronas use exactly the ONE/ONE pair our `SP_AdditiveGlow`
pins - but the corona shader (`CSprite2d::CS_CORONA_DEFAULT`) applies its own
falloff and per-corona params, and the CPU side shapes size/intensity before
the draw.

---

## 2. Ours (current tree)

### 2.1 Ped path

- `src/entities/chars.cpp:11-20` - `g_partSSSParams[NUM_PARTTYPES]` per-part
  BRDF constants (roughness, reflectance, subsurface, specIntensity,
  blurStrength, blurRadius), e.g. `HAIR {0.40,0.05,0.30,0.8,0.15,2.0}`,
  `EYES {0.10,0.08,0.00,1.0,0.00,0.0}`.
- `chars.cpp:54-109` / `:115-146` / `:152-185` - classification by frame name,
  texture name, then bounding-sphere height. `:227-233` records that the
  per-pixel classification buffer was **removed as dead**: the SSS blur uses a
  depth-based character mask instead.
- `chars.cpp:1225-1302` / `:1309-1356` - ped entry/exit **state contract**
  (cull, ZWRITE 3-layer guard, depth trio, alpha block, opaque enforce). This
  is render-state hygiene, not shading.
- `shaders/ps/SSS_Blur.hlsl` - the live skin post pass:
  - `:64-73` `CharacterMask()` from linear depth only (near*2 .. far*0.75);
  - `:120-151` 9-weight symmetric kernel (truncated SeparableSSS), depth-edge
    weight `exp(-|d|*100) * saturate(1-|d|*20)`, fixed profile
    `float3(1.0, 0.7, 0.5)`, `lerp(center, blurred, modStrength*profile)`;
  - `:155-172` warm multiplicative tint, Schlick fresnel from a
    depth-reconstructed screen-space normal, depth-edge rim;
  - `:174-189` timecycle ambient boost (`ambLuma*0.45*charMask` plus a
    dark-pixel extra boost).
- `shaders/ps/SkinSSS.hlsl` - GGX/Smith/Schlick skin shader with wrap lighting
  and a translucency term (`:32-51`, `:94-108`). Embedded as `IDR_SKINPBR`
  (`resources/Resource.rc:80`) but **not wired**: `pipelinecommon.cpp:1057`
  says "Unused: shader never referenced in any render callback".
- `shaders/ps/HairEnhance.hlsl` - Kajiya-Kay approximation with tangent from
  depth derivatives (`:35-67`) and a brighten-and-warm hair SSS (`:69-83`).
  Not referenced by `src/`.
- `shaders/ps/SkinEnhance.hlsl` - wrap + blood tint on top of the scene colour
  (`:33-60`). Not referenced by `src/`.

### 2.2 Corona / sprite path

- `src/render/statecontract.cpp:141-152` - `SP_Faded` = SRCALPHA/INVSRCALPHA,
  `SP_AdditiveGlow` = **blend on, ONE/ONE, ZWRITE off, ZTEST on, LESS-EQUAL,
  alpha test off, ADD, cull CCW**.
- `src/render/coronaShield.cpp:157-253` `coronaDrawRawShield` - per draw forces
  `SP_AdditiveGlow` over the CPointLights/CCoronas batch, parks/sets the blend
  pair on all three cache layers, normalises alpha test to `GREATEREQUAL@0`
  and clears separate-alpha/colour-write. `:312-320` opens the window;
  `:331+` closes it with a canonical-blend restore, not a replay of the
  capture.
- `src/render/spriteFlushShield.cpp:1-40` - eleven-state capture/close around
  the `0x70CF20` sprite flush and the post-fx draw, with a "never re-publish a
  split" rule.
- `src/core/main.cpp:1579-1638` - the `0x700B6B` CSprite wrapper: saturating
  float->byte conversion (`pointLightSat`), `+16` bias scaled by sprite alpha,
  and `f` passed through (only negatives fall back to opaque).

### 2.3 Particles

- `src/render/particles_gpu.cpp:1-26` - phase 1 backport; the file lists its own
  BACKPORT-TODOs (no shader, no hooks, no draw).
- `:299-351` `GPUParticles_FrameFlush` - age/expire and integrate only; no
  quad batch, no lighting, no distortion.

---

## 3. Comparison

| # | Aspect | RAGE (anchor) | Ours (anchor) | Gap |
|---|---|---|---|---|
| 1 | Ped material ID | Spec map blue = material index, 13..15 = skin (ped_common.fxh:666-689, lighting.fxh:801-805) | Frame/texture/position name classification (chars.cpp:54-225); per-pixel classify buffer deleted (chars.cpp:227-233) | No per-pixel material mask; SSS gated by depth only |
| 2 | SSS composition | Blur the **lighting buffer**, lerp by artist amount (deferred_lighting.fx:264-434) | Blur the **scene colour**, fixed profile (1,0.7,0.5) (SSS_Blur.hlsl:120-151) | Blurs already-composited colour, so albedo/texture detail bleeds |
| 3 | SSS radius | `stepDistance = skinParams.w*2/depth` (deferred_lighting.fx:268) | `dir*kernO*sssWidth` texels, constant in screen space (SSS_Blur.hlsl:133) | No depth normalisation, no HDR alpha gate |
| 4 | SSS light transport | Shadow-map thickness, `E=max(fOverScatter-NdotL,0)`, `exp(-s²)+ambient` (dir.fxh:29-67) | None; ambient boost added after blur (SSS_Blur.hlsl:174-189) | No back-scatter or thin-geometry transmission |
| 5 | Fresnel / specular | Fresnel packed in spec map z, rim-normal bend for eyelids/lips (ped_common.fxh:777-814, 4233-4249) | Depth-derived screen-space normal fresnel (SSS_Blur.hlsl:158-167); GGX skin shader unwired (SkinSSS.hlsl:32-51) | No material fresnel, no thin-part normal bend |
| 6 | Hair | Two-lobe anisotropic + noise spec + palette ramp + alpha bias (ped_common.fxh:4253-4308, 1359-1376, 4416-4435) | Kajiya-Kay approx from depth gradient, not loaded (HairEnhance.hlsl:35-83) | No tangent stream, no ramp tint, no coverage alpha |
| 7 | Eyes | Ordinary geometry + high-spec material; eyelid handled by rim bend | `EYES {rough 0.10, refl 0.08, spec 1.0}` (chars.cpp:18) | Constants only; no eye-specific shader either side |
| 8 | Corona blend | `BS_Add` ONE/ONE ADD + TestOnly_LessEqual + NoBackfaceCull (Coronas.cpp:705, rage_blendsets.h:1) | `SP_AdditiveGlow` ONE/ONE, ZWRITE off, LESS-EQUAL, cull CCW (statecontract.cpp:147-152, coronaShield.cpp:177-192) | Pair matches; we keep cull and a per-draw force over an unknown authored state |
| 9 | Corona shaping | Direction cone fade, off-screen skip, underwater fade, dynamic z-bias, global size/intensity (Coronas.cpp:307-456) | Fixed-function sprite size/z from the game; colour wrapper only (main.cpp:1592-1638) | No cone/screen-edge/z-bias shaping |
| 10 | Additive opacity | ADD pass: `color.xyz = opacity*color.xyz; color.w=1` (ptfx_sprite.fx:1583-1587) | ONE/ONE with vertex RGB as-is; texture alpha ignored for RGB | Bright-alpha sprites add full RGB -> oversize/blowout |
| 11 | Soft particles | Squared depth diff, roundness offset, alpha fade + faux shadow (ptfx_sprite.fx:463-483) | None in the sprite/corona path | Hard card edges where a quad meets geometry |
| 12 | Particle lighting | Forward lighting per sprite (ptfx_sprite.fx:496-650; ptxgpu_render.fx:495-518) | Fixed-function; no lighting in particles_gpu.cpp | Particles are not lit |
| 13 | Distortion | Normal-map-warped frame map, blurred, lerped by alpha (ptfx_sprite.fx:437-459, 1683-1713; ptxgpu_render.fx:311-333) | None | No refraction/heat-haze particles |
| 14 | GPU particles | Lit, distorted, HDR-packed, DOF output (ptxgpu_render.fx:639-685) | Phase 1 pool + kinematics only (particles_gpu.cpp:299-351) | No render path |
| 15 | Lit sprite | Normal-mapped sprite lighting + water-drop refraction (rmptfx_litsprite.fx:133-200) | No equivalent | Missing effect class |

---

## 4. Ranked port list

Ranked by (visual payoff x confidence) / effort. Effort: S <= half a day,
M = 1-3 days, L = needs new render targets/hooks.

| Rank | Port | RAGE anchor | Effort | Target files |
|---|---|---|---|---|
| 1 | **Opacity-premultiply the additive sprite colour.** In the CSprite wrapper (or the shield), when the additive pair is active, scale r,g,b by `f/255` (the RAGE `opacity`). This alone restores glow falloff for lamps, cones and headlights. | ptfx_sprite.fx:1583-1587 | S | `src/core/main.cpp:1592-1639`, `src/render/coronaShield.cpp:177-192` |
| 2 | **Soft-particle depth fade for the sprite/corona batches.** Sample the depth map in a sprite PS, square the depth difference, offset by a roundness term, fade alpha and darken RGB. Needs a dedicated PS + depth texture bound during the flush. | ptfx_sprite.fx:463-483; ptfx_common.fxh:591-613 | L | `src/render/spriteFlushShield.cpp`, `src/render/coronaShield.cpp`, new `shaders/ps/PtfxSoft.hlsl` + `resources/Resource.rc` |
| 3 | **Corona shaping: direction-cone fade, off-screen skip, dynamic z-bias.** The z-bias keeps the glow attached to the lamp head; the cone fade kills the blob behind the fixture. Needs access to the CPointLights entry (already parsed in the wrapper). | Coronas.cpp:354-411, 436-442 | M | `src/core/main.cpp:1592-1639`, `src/render/coronaShield.cpp` |
| 4 | **Skin-only SSS via a material mask.** Reinstate a 1-channel classification target (or tag atomics in the ped span) and gate `SSS_Blur` by it instead of the depth mask. | ped_common.fxh:666-689; deferred_lighting.fx:402-416 | M | `src/entities/chars.cpp:11-20, 227-267`, `shaders/ps/SSS_Blur.hlsl:64-73` |
| 5 | **Hair anisotropic two-lobe + palette ramp.** The Kajiya-Kay skeleton exists but is unloaded; it needs the tangent stream (or a better tangent estimate) and a palette ramp texture. | ped_common.fxh:4253-4308, 1359-1376 | M | `shaders/ps/HairEnhance.hlsl`, `src/entities/chars.cpp` (wire-up) |
| 6 | **Depth-scaled SSS kernel + HDR alpha gate.** Divide the kernel radius by linear depth and skip the pass below an alpha threshold, as RAGE does. | deferred_lighting.fx:268, 402-416 | S | `shaders/ps/SSS_Blur.hlsl:94-151` |
| 7 | **Directional SSS transport.** Use the sun direction and a depth-difference proxy for thickness: `E=max(fOverScatter-NdotL,0)`, `exp(-s²)` plus ambient. Cheap without a shadow map, exact with one. | dir.fxh:29-67 | M | `shaders/ps/SSS_Blur.hlsl`, `shaders/ps/SkinSSS.hlsl` |
| 8 | **Lit particle sprites.** Reuse the project's light upload path in a particle PS: directional + ambient per sprite. | ptfx_sprite.fx:496-650; ptxgpu_render.fx:495-518 | M | `src/render/particles_gpu.cpp` (phase 2), new PS |
| 9 | **Distortion sprite pass.** Normal-map-warped frame copy with a small blur; output `lerp(refracted, color, alpha)`. | ptfx_sprite.fx:437-459, 1683-1713 | L | `src/render/particles_gpu.cpp`, new PS |
| 10 | **GPU particle render path.** Quad batch + HDR pack + optional DOF depth, lighting and background distortion. | ptxgpu_render.fx:639-685 | L | `src/render/particles_gpu.cpp:299-351` |
| 11 | **Ped rim-light normal bend.** Bend the shading normal toward the eye on skin so eyelids/lips go dark. | ped_common.fxh:4233-4249 | S | `shaders/ps/SkinEnhance.hlsl`, `shaders/ps/SSS_Blur.hlsl:158-172` |
| 12 | **Hair coverage alpha.** Multiply cutout alpha by `saturate(detailAlpha*2 + bias)`. | ped_common.fxh:4416-4435 | S | `shaders/ps/HairEnhance.hlsl` |

---

## 5. What this explains in `docs/artifacts/intro-lights-analysis.md`

| Defect class (files, sev) | Explained? | Why |
|---|---|---|
| **Oversized / undefined glow blob, no fixture, no falloff** (6 files, 2-3) | **High** | Additive ONE/ONE ignores the sprite's alpha falloff and we have no opacity premultiply (port 1), no soft depth fade (port 2) and no cone/screen-edge shaping (port 3). RAGE's ADD pass multiplies RGB by opacity and its coronas fade by direction and screen edge. |
| **Cone hard-edged / opaque / wrong colour** (5 files, 2-3) | **High** | Same additive semantics: the cone gradient lives in vertex alpha, which ONE/ONE discards for RGB. RAGE would multiply rgb by opacity; soft particles would round the quad edge against the wall. |
| **Detached / dark lamp head** (6 files, 2-4) | **Medium** | RAGE applies a dynamic z-bias so the corona tracks its fixture (Coronas.cpp:436-442) and skips off-screen sources. Ours keeps the game's fixed sprite z and adds no bias; the glow is visible exactly where the geometry is not. |
| **Vehicle light sprite missing or flat** (11 files, 1-3) | **Low-Medium** | The additive pair can flatten a lens gradient to a flat dot, but the primary suspect remains lens classification/routing in `veh_shaders`, outside this lane. |
| **Night geometry near-black while sprites still draw** (14 files, 3-5) | **No** | Not a shading-model gap: RAGE particles also self-illuminate. Root cause is scene ambient (`pipelinecommon.cpp` `ClampAmbientToSky`), as the analysis says. The VFX model only explains why the sprites remain visible in a black scene. |

**Stale suspect in that artifact:** it attributes the blowouts to
`mult*color+16` wrapping in the `RwUInt8` conversion. The current tree already
saturates (`main.cpp:1579-1589` `pointLightSat`) and scales the `+16` bias by
sprite alpha (`:1612-1616`). That mechanism is gone; the remaining blowout is
consistent with additive-without-opacity plus unbounded sprite size. The line
references in the artifact (`coronaShield.cpp:405-422`, `:540-551`) also no
longer point at the code they describe - those ranges are now the exit restore
and the CCoronas capture.

---

## 6. Notes and limits

- RAGE is a deferred renderer; SA is a forward fixed-function RW 3.6 pipeline.
  Ports 1-3 and 8-10 are about *sprite/particle semantics* and transfer; ports
  4-7 and 11 are approximations, since we have no G-buffer, no skin mask and
  no sun shadow map.
- `SkinSSS.hlsl`, `HairEnhance.hlsl` and `SkinEnhance.hlsl` are compiled
  artifacts with no live call site; any port touching them must also add the
  `CreateShaders` entry and the draw path (see `pipelinecommon.cpp:1028`
  for the pattern used by `SSS_Blur`).
- The RAGE source tree is reference-only; nothing was copied into the project
  in this lane.
