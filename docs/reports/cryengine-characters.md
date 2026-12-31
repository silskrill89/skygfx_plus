# CryEngine Character Rendering vs Ours (Skin/SSS, Hair, Eyes, Instancing)

Lane CE12. Date 2026-12-20.

Sources:
- CE (official Crytek source on disk): `E:/SDKs/CRYENGINE-5` - `Engine/Shaders/HWScripts/CryFX/{HumanSkin.cfx, Eye.cfx, Hair.cfx, DeferredShading.cfx, Common.cfi, shadeLib.cfi, TiledShading.cfi, vertexLib.cfi, ModificatorVT.cfi, FXConstantDefs.cfi, FXSamplerDefs.cfi}`, `Engine/Shaders/{HumanSkin.ext, Hair.ext, Eye.ext}`, and `Code/CryEngine/{RenderDll/XRenderD3D9, CryAnimation, CryCommon}`.
- RAGE: `docs/reports/rage-peds-vfx.md` (RGV8) and its quoted anchors in the GTA V source tree.
- Ours: `C:\Dev\shaisse_hub\skygfx_plus` as checked out this session.

**Version caveat (must read).** The requested "CE 3.8-era tree" is **not on this machine**. The only CryEngine shader source available is CE5-era (2016): `docs/reports/cryengine-source-inventory.md:9,12,44-51` says there is no CE 3.8.x tree, the `E:/SDKs/CRYENGINE-1` folder is actually a CE5 subset, and the authoritative CE5 copy is `E:/SDKs/CRYENGINE-5`. The CE2 Mod SDK has CryCommon headers only, no shaders (`:20`), and the CE1 tree has no `.cfi/.cfx` shader scripts (verified: zero matches). There is also **no `Character.cfi`** in the CE5 tree: CE5 splits character shading into `HumanSkin.cfx`, `Eye.cfx` and `Hair.cfx` (verified by filename search). Everything labelled "CE" below is CE5 official source; none of it is community material.

---

## 1. CE model

### 1.1 Material identity: lighting model + scattering index + transmittance in the G-buffer

CE has no separate "skin pass shader"; the skin shader writes a compact material description into the deferred G-buffer and the deferred passes branch on it.

- `Common.cfi:430-448` - `LIGHTINGMODEL_STANDARD 0`, `LIGHTINGMODEL_TRANSMITTANCE 1`, `LIGHTINGMODEL_POM_SS 2`; `MaterialAttribsCommon` carries `Albedo`, `Reflectance`, `Transmittance`, `Smoothness`, `ScatteringIndex`, `LightingModel`.
- `Common.cfi:489-518` - encode: albedo is stored sqrt-encoded (`bufferB.xyz = sqrt(albedo)`, `:495`); reflectance and transmittance go through `EncodeColorYCC` (`:499, :507-509`); SSS packs **integer profile index + fractional amount** into `bufferB.w` (`:503-505`), and the lighting model into the high bits of `bufferA.w` (`:517`).
- `Common.cfi:528-553` - decode reverses it: `ScatteringIndex = bufferB.w * TWO_BITS_EXTRACTION_FACTOR` (`:538`), transmittance YCC-decoded only for `LIGHTINGMODEL_TRANSMITTANCE` (`:541-543`).
- `HumanSkin.cfx:316-323` - the skin shader always sets `LIGHTINGMODEL_TRANSMITTANCE`, and `sssIndex = floor(sssIndex) + frac(sssIndex) * diffuseAlpha` when `%SUBSURFACE_SCATTERING_MASK` is on. So **diffuse alpha is the per-pixel SSS mask**, and the integer part selects a diffusion profile.
- `HumanSkin.cfx:66-75` - `SSSIndex` slider range 1.0..1.999 (profile 1 = skin, amount 0..1). `HumanSkin.cfx:568-570` - the Z pass zeroes `ScatteringIndex` beyond a distance cutoff.

### 1.2 The SSS model: a two-Gaussian, per-channel diffusion profile applied to irradiance

`DeferredShading.cfx:1492-1590` (`SSSSS_Blur_PS`) is the heart of it:

- `:1503-1509` - **three-channel variance** per profile: marble `(3.3, 2.8, 1.4)`, skin `(3.3, 1.4, 1.1)`. Red has the widest variance, blue the tightest - the physical red-penetrates-most ordering.
- `:1511-1517` - **spike radius** per profile: skin `(0.015, 0.020, 0.025)` with a scalar weight of `1.0`; marble `(0.03, 0.03, 0.08)` with `8.0`.
- `:1520` - kernel offsets `{0.352, 0.719, 1.117, 1.579, 2.177, 3.213}` chosen so the CDF is uniform for 7 taps at variance 3.3.
- `:1526-1534` - `ScatteringIndex == 0` discards; `profileIndex = floor`, `sssAmount = frac`; `spikeStrength = saturate(profileSpikeRadArr * (1-sssAmount) * 10)`; `blurFalloff = -1/(2*variance)`; and the key scale line `radius = 0.0055 * profileSpikeRadArr.w * (profileIndex != SSS_PROFILE_SKIN ? sssAmount : 1)` - **skin is always a 5.5 mm radius**, other materials scale by amount.
- `:1536-1546` - reconstructs view-space position from depth, derives a view-space normal from `ddy/ddx`, computes a **perspective scale** (`dot(normalize(vsNormal.xz), normalize(vsView.xz))`, clamped to 0.3), and converts the mm radius to a projected radius: `projRadius = SSSBlurDir.xy * perspectiveScale * radius / (centerDepth * nearFar)`.
- `:1551-1570` - 6 taps in each of two directions (the second pass re-runs with the negated radius), **depth difference measured in millimetres** (`:1562`), weight `exp((offset^2 + depthDiff^2) * blurFalloff)` (`:1563`) - i.e. a Gaussian cross-bilateral in (kernel distance, millimetres).
- `:1574-1586` - final vertical pass only: combines the blurred result with the **original irradiance** by `spikeStrength` (spike + broad-base reconstruction, `:1576-1577`), applies post-scatter albedo and a `1 - luminance(reflectance)` energy split (`:1580-1586`).
- `ScreenSpaceSSS.cpp:13-80` - horizontal pass to a temp RT, vertical pass additively back into the HDR target (`GS_BLSRC_ONE | GS_BLDST_ONE`, `:62`); `D3DDeferredShading.cpp:2612-2675` is the same sequence for the legacy path, including the `ViewSpaceParams` upload from the projection matrix (`:2634`).

So CE's SSS is: **blur the lighting buffer, three-channel diffusion, physically scaled in millimetres, depth-aware, then recombine with a specular spike and albedo**. It runs after lighting, before tone mapping.

### 1.3 Thin translucency (the directional transmission term)

- `shadeLib.cfi:621-630` - `ThinTranslucencyBRDF(N, L, transmittanceColor)`: `w = lerp(0, 0.5, luminance(T))`, `wn = 1/(1+w)^2`, `transmittance = saturate((-NdotL + w) * wn)`, `diffuse = saturate((NdotL + w) * wn)`, result `T * transmittance + diffuse`. It is an energy-conserving wrap around the **back-lit** side, coloured by the material transmittance.
- `HumanSkin.cfx:326-328` - `fTranslucency = opacityTex * TranslucencyMultiplier`; `Transmittance = exp((1-saturate(fTranslucency)) * half3(-8, -40, -64))` - a per-channel Beer-Lambert-style falloff (red survives, blue dies fastest).
- Consumed by the deferred light pass instead of the diffuse BRDF: `DeferredShading.cfx:520-524` (punctual) and `:1729-1733` (sun), and by tiled shading `TiledShading.cfi:886-887`.

### 1.4 Skin shading

- `HumanSkin.cfx:168-173` - `SkinSynthesis`: melanin remaps albedo toward `albedo * luminance` (`lerp(1, melaninMax, m)`), i.e. a hue-preserving darkening.
- `HumanSkin.cfx:287-311` - smoothness from `MatSpecColor.w * smoothnessTex`; albedo = diffuseTex * MatDifColor, melanin-synthesised, decal-blended; reflectance = `MatSpecColor.rgb * specularTex`.
- `HumanSkin.cfx:334-352` - pass setup: renormalise normals, deferred specular shading, hemisphere lighting, **fresnel bias 1 / scale 0** (skin does not use the generic fresnel), detail-bump mapping.
- `HumanSkin.cfx:374-391` - per light: `DiffuseBRDF(...)` and `SpecularBRDF(...)`, scaled by occlusion/shadow/falloff/filter.
- BRDFs: `shadeLib.cfi:596-619` Burley diffuse with an energy renormalisation; `:460-488` GGX NDF + correlated Smith visibility + Schlick Fresnel with a micro-occlusion f90 clamp.
- Advanced masks: `HumanSkin.cfx:57-64` melanin; `:136-152, 181-237` wrinkle blending (three 75-gradient masks packed in one texture, decoded by `DecodeBlendMask`, per-instance wrinkle masks); `:262-275` detail normal map (pores); `:298-301` decal map; `HumanSkin.ext:46-86` exposes normal map, specular map, wrinkle blending, decal, detail mapping, and **Subsurface Scattering Mask (diffuse alpha)**.

### 1.5 Hair

`Hair.cfx`:

- `:46-61` - per-pass custom data: hair direction, two shifted tangents, hair colour, scatter, screen/world sun shadow.
- `:95-99` - a dedicated **direction map** (`TM_Detail`) gives tangent-space hair flow; `:309-314` converts it to world space and derives a shift amount from the reconstructed z.
- `:316-318` - primary and secondary tangents via `ShiftVector(hairDir, normal * tangent.w, shift)`; `shadeLib.cfi:284-291` is the shift.
- `:361-402` - per light: wrapped diffuse averaged between pixel and vertex NdotL (`:367-369`), primary `KajiyaKayAnisotropic` lobe with exponent `exp2(10*gloss+1)` (`:378`), secondary lobe with a wider exponent, secondary colour and hair albedo (`:381`), specular clamp `min(specMap*MatSpecColor, 0.045)` (`:375`), sun-shadow-mask combination (`:390-391`), and SSDO direction occlusion (`:393-398`).
- `shadeLib.cfi:493-499` - `KajiyaKayAnisotropic`: `pow(sqrt(max(1 - (T.H)^2, 0.01)), Exp)`.
- `:592-629` - three passes: opaque (ZWrite on, cull none), front (cull front, ZWrite off, Less), back (cull back, ZWrite off, Less). `:631-644` - thin-hair depth prepass with `ThinHairDepthPS` (`:569-577`), which packs depth into alpha for later sorting.
- `:330-335` - soft intersection against the scene depth; `:346-354` - screen-space sun shadow mask or shadow-map depth test.
- `Hair.ext:22-109` - material switches: normal map, vertex colours, anisotropic specular, direction map, view-aligned strands, thin hair, ambient cubemap, tiled shading, wind bending.

### 1.6 Eyes

`Eye.cfx` is a first-class shader, not a generic material:

- `:57-61` cornea bump map; `:77-152` iris depth, sclera SSS, iris SSS, iris shadowing, iris colour, cornea refraction, cornea smoothness.
- `:223-284` - height-map parallax for the iris: 8-step linear search plus 10-step secant refinement.
- `:312-370` - samples the scene colour behind the eye for occlusion (`:337-341`), computes parallax offset (`:344-346`), samples diffuse twice (before/after refraction), applies iris colour (`:357`), builds cornea and concavity normals (`:348-365`), and reflection vectors.
- `:375-431` - per light: **separate sclera and iris wrap-lighting models** (`:394, :401-403`), blended by diffuse alpha (`:406`), iris scattering from the concavity normal (`:397-399`), cornea Blinn specular (`:410-411`), and **iris self-shadowing** by marching the height map toward the light (`:413-424`).
- `:506-521` - the pixel shader also implements AO-overlay and additive specular-overlay variants; `:546-552` sets `ONE/ONE` for the specular overlay.

### 1.7 Character instancing / skinning path

- `CharacterInstance_Render.cpp:189-316` (`CCharInstance::RenderCHR`) - builds a `CRenderObject` per character, sets `FOB_SKINNED` (`:253`), attaches `SSkinningData` (`:252`), the material chain instance -> skeleton (`:285-290`), and calls `IRenderMesh::Render` (`:302`).
- `:330-348` - `GetSkinningData`: a **triple-buffered** skinning pool (`arrSkinningRendererData[nList]`, frame `% 3`) so motion blur can read last frame's bones.
- `D3DRendPipeline.cpp:5659-5686` - `FX_AllocateCharInstCB`: a per-character-instance constant buffer of `768 * sizeof(DualQuat)` (12 KB), recycled through a free list and a `frameId % 3` active list.
- `FXConstantDefs.cfi:4,193` - `MAX_BONES 768`, `float2x4 _g_SkinQuat_Cur[MAX_BONES]`.
- `ModificatorVT.cfi:1085-1155` - GPU dual-quaternion skinning: weighted quat accumulation with antipodality flips, normalisation, and `transform_quat_vec`; `:1156-1186` is the linear-blend-matrix variant.
- `D3DFXPipeline.cpp:2595-2644` - `FX_DrawBatchSkinned` sets `HWSR_SKELETON_SSD` / `SSD_LINEAR` per skinning data and draws the whole batch with one shader bind.
- Attribute instancing (`_RT_INSTANCING_ATTR`) is the general per-instance stream mechanism (`vertexLib.cfi:15,198,274,312`; `HumanSkin.cfx:18,514`).

---

## 2. Our stack (current tree)

- `src/entities/chars.cpp:11-20` - `g_partSSSParams[]` per part: `{roughness, reflectance, subsurface, specIntensity, blurStrength, blurRadius}`, e.g. SKIN `{0.55,0.04,0.80,0.6,0.35,4.0}`, HAIR `{0.40,0.05,0.30,0.8,0.15,2.0}`, EYES `{0.10,0.08,0.00,1.0,0.00,0.0}`. Only exposed by `chars_getPartParams` (`:1758-1763`); the live SSS draw does not read it.
- `chars.cpp:54-109` frame-name classification, `:115-146` texture classification, `:152-185` bounding-sphere position fallback, `:190-225` master classify.
- `chars.cpp:227-233` - the per-pixel classification buffer was **removed as dead**; `:1765-1769` is the placeholder. The SSS mask is depth-only.
- `chars.cpp:460-783` - `chars_drawSSSBlur`: bail on no ped / no depth (`:474-523`), clamp radius/strength (`:557-567`), c17..c21 uploads (`:623-649`), horizontal pass (`:651-670`), vertical pass (`:672-684`), copy + bounded lerp composite (`:691-761`), three-layer state restore (`:763-782`).
- `shaders/ps/SSS_Blur.hlsl` - `:58-61` depth-edge weight `exp(-|d|*100) * saturate(1-|d|*20)`; `:64-73` `CharacterMask` from linear depth only (near*2..far*0.75); `:120-123` 9-weight truncated SeparableSSS kernel; `:131-145` unrolled 17-tap loop with depth fetches; `:147-151` fixed profile `(1.0, 0.7, 0.5)` and `lerp(center, blurred, modStrength*profile)`; `:155-167` warm tint + Schlick Fresnel from a depth-reconstructed screen normal; `:169-172` depth-edge rim; `:174-189` timecycle ambient boost.
- `shaders/ps/SkinSSS.hlsl` - GGX/Smith/Schlick (`:32-51`), single light (`:18-24`), wrap + blood-tinted SSS + back translucency (`:94-101`), Reinhard-ish `Lo/(Lo+1)` (`:110`). Embedded as `IDR_SKINPBR` (`resources/Resource.rc:80`, `resources/resource.h:60`) but not created: `src/render/pipelinecommon.cpp:1057` says "Unused: shader never referenced in any render callback".
- `shaders/ps/HairEnhance.hlsl:35-67` - Kajiya-Kay approximation with a tangent from depth derivatives, two lobes; `:69-83` brighten-and-warm hair SSS. `shaders/ps/SkinEnhance.hlsl:33-60` - wrap + blood tint over scene colour. Neither is referenced by `src/`.
- `shaders/vs/pedPBRVS.hlsl:34-37,62-75` - a 64-bone palette `c64-c191` is declared, but `getBoneMatrix` returns identity because SM3.0 cannot dynamically index constants; `:84-99` explicitly says the game's skin pipeline already transforms vertices.
- `chars.cpp:1258-1351` entry contract and `:1363+` exit contract - ZWRITE/depth/alpha/cull hand-back. Render-state hygiene, not shading.

---

## 3. Term table

| Term | CE (anchor) | RAGE (anchor, via rage-peds-vfx.md) | Ours (anchor) | Verdict |
|---|---|---|---|---|
| Skin material ID | Lighting model + SSS profile/amount packed in G-buffer B.w (Common.cfi:501-510, 538); diffuse alpha is the SSS mask (HumanSkin.cfx:319-323) | Spec-map blue = material index, 13..15 = skin; mask written to G-buffer alpha (ped_common.fxh:666-689, 3529-3534; lighting.fxh:801-805) | Frame/texture/position name classification only (chars.cpp:54-225); per-pixel buffer deleted (chars.cpp:227-233) | **CE and RAGE both better** - we have no per-pixel material ID |
| SSS profile | 3-channel variance + spike radius, two-Gaussian reconstruction (DeferredShading.cfx:1503-1517, 1574-1586) | 12/22-tap red-dominated kernel (deferred_lighting.fx:273-392) | 9-weight truncated SeparableSSS, fixed `(1,0.7,0.5)` profile (SSS_Blur.hlsl:120-123, 150) | **CE best** - ours is a single fixed profile |
| SSS blur domain | Irradiance/HDR lighting buffer, post-lighting (ScreenSpaceSSS.cpp:40, D3DDeferredShading.cpp:2650) | Lighting buffer (deferred_lighting.fx:264-434) | Composited scene colour (chars.cpp:661-704, SSS_Blur.hlsl:105) | **CE and RAGE better** - blurring albedo-laden colour bleeds texture detail |
| SSS radius | Physical 5.5 mm for skin, projected with perspective scale and depth (DeferredShading.cfx:1534, 1540-1546) | `stepDistance = skinParams.w*2/depth` (deferred_lighting.fx:268) | `dir * kernO * sssWidth` texels, screen-constant (SSS_Blur.hlsl:133) | **CE best** - ours is not depth-normalised |
| SSS depth weighting | Bilateral Gaussian in mm, `exp((offset²+depthDiff²)*falloff)` (DeferredShading.cfx:1562-1563) | Destination-alpha coverage guard, `lerp(color,colorM,color.a)` (deferred_lighting.fx:273-318) | `exp(-|d|*100)*saturate(1-|d|*20)` on linear depth (SSS_Blur.hlsl:58-61, 137-144) | **CE best**, ours/RAGE both heuristic |
| Thin transmission | `ThinTranslucencyBRDF` + per-material transmittance `exp((1-t)*{-8,-40,-64})` (shadeLib.cfi:621-630; HumanSkin.cfx:326-328) | Shadow-map thickness, `E=max(overScatter-NdotL,0)`, `exp(-s²)` (dir.fxh:29-67) | Back-translucency term in unwired SkinSSS (SkinSSS.hlsl:98-101); nothing in SSS_Blur | **CE and RAGE better** - ours is not live |
| Skin diffuse BRDF | Burley, energy-renormalised (shadeLib.cfi:596-619; HumanSkin.cfx:377) | Standard deferred diffuse (ped_common.fxh) | Wrap lighting (SkinSSS.hlsl:94-95) | **CE best** |
| Skin specular BRDF | GGX + correlated Smith + Schlick with micro-occlusion (shadeLib.cfi:460-488) | Fresnel packed in spec map z (ped_common.fxh:777-814) | GGX/Smith/Schlick in unwired SkinSSS (SkinSSS.hlsl:32-51); depth-normal Fresnel in SSS_Blur (:158-167) | **CE best** in model; ours not live |
| Per-material masks | Diffuse alpha = SSS mask; spec map; melanin; wrinkle masks; detail normal; decal (HumanSkin.cfx:57-64, 136-237, 262-301) | Spec map = material/fresnel/falloff/intensity (ped_common.fxh:777-814) | Part table constants only (chars.cpp:11-20), unused by the draw | **CE and RAGE better** |
| Hair shading | Direction map, two shifted Kajiya-Kay lobes, secondary colour, wrapped diffuse, sorted passes, soft intersection, SSDO (Hair.cfx:309-318, 361-402, 592-644) | Two-lobe anisotropic, palette ramp, noise spec, coverage alpha (ped_common.fxh:4253-4308, 1359-1376, 4416-4435) | Kajiya-Kay approx from depth tangent, two lobes; not loaded (HairEnhance.hlsl:35-67) | **CE best**, RAGE second |
| Eye shading | Dedicated shader: parallax iris, cornea refraction/spec, sclera/iris SSS split, iris self-shadow, AO/spec overlays (Eye.cfx:223-284, 375-431) | No eye shader; normal-bend rim hack (ped_common.fxh:4233-4249) | Constants only (chars.cpp:18) | **CE best** |
| Skinning / instancing | GPU dual-quat, 768-bone per-instance CB, triple-buffered (D3DRendPipeline.cpp:5659-5686; ModificatorVT.cfi:1085-1155) | Deferred ped batching | Game-side CPU skinning; pedPBRVS palette is a no-op (pedPBRVS.hlsl:62-75, 84-99) | **CE best**; ours is constrained by RW 3.6 |
| Pass sorting | Hair opaque/front/back + thin-hair depth prepass (Hair.cfx:592-644) | Standard opaque/alpha split | Ped span state contract only (chars.cpp:1258-1351) | **CE better** for hair |

---

## 4. What CE does better

1. **SSS is a physical diffusion, not a blur heuristic.** Three-channel variance (red widest), a 5.5 mm skin radius, perspective-correct projection, millimetre depth bilateral, and a spike+base recombination. Ours is one fixed `(1,0.7,0.5)` profile with a screen-constant radius.
2. **It blurs irradiance, not colour.** CE runs after lighting (`D3DDeferredShading.cpp:2650`, `ScreenSpaceSSS.cpp:40`), recombines with original irradiance and only then applies albedo (`DeferredShading.cfx:1574-1586`). Ours blurs the already-textured scene colour, so skin texture bleeds across the kernel.
3. **The mask is material truth.** CE gets it from the shader's own albedo alpha and stores profile+amount in the G-buffer. RAGE gets it from the spec map. Ours is depth-only, and the per-part table is dead.
4. **Thin translucency is a real BSDF** (`shadeLib.cfi:621-630`) with per-material transmittance, energy-conserving wrap and a back-scatter lobe. Ours is an additive blood tint in a shader that never runs.
5. **Eyes are a first-class shading problem** - parallax, cornea refraction, separate sclera/iris SSS, iris self-shadow. Neither ours nor RAGE has an eye shader.
6. **Hair is sorted and shaded with a real direction field**, two shifted lobes and soft intersection. Ours estimates a tangent from the depth buffer in an unloaded shader.
7. **Character instancing is GPU-resident**: dual-quaternion skinning from a per-instance 768-bone CB, triple-buffered for motion blur. Our PBR ped VS cannot skin at all under SM3.0 constant-addressing limits.

CE does *not* have RAGE's shadow-map-thickness transmission (`dir.fxh:29-67`) or RAGE's rim normal-bend trick (`ped_common.fxh:4233-4249`); RAGE's thin-shell transmission is arguably better than CE's opacity-driven approximation.

---

## 5. Ranked port list

Ranked by (visual payoff x confidence) / effort. Effort: S <= half a day, M = 1-3 days, L = needs new draw paths/targets. SM3.0 feasibility is about `ps_3_0` limits (512 float constants, 16 samplers, no texture arrays, no compute, no MRT in the current RW draw path).

| # | Port | CE anchor | Effort | Target | SM3.0 feasibility |
|---|---|---|---|---|---|
| 1 | **Three-channel two-Gaussian SSS profile.** Replace the single profile with per-channel variance (skin 3.3/1.4/1.1), a spike radius, and a spike+base recombination in the final pass. Pure ALU change to the existing 17-tap loop. | DeferredShading.cfx:1503-1517, 1574-1586 | S | `shaders/ps/SSS_Blur.hlsl:120-151` | **High** - a few extra registers, `exp` per channel; no new samplers |
| 2 | **Depth-scaled, perspective-correct SSS radius.** Convert a physical mm radius to projected texels: `radius / (centerDepth * nearFar)` times a perspective scale from the reconstructed normal. Upload `ViewSpaceParams`/projection terms from `chars.cpp`. | DeferredShading.cfx:1534-1546; D3DDeferredShading.cpp:2634 | S-M | `SSS_Blur.hlsl:94-151`, `chars.cpp:548-567, 623-649` | **High** - `ddx/ddy` already used, one extra constant; no new texture |
| 3 | **Per-pixel skin mask.** The classification exists on the CPU (chars.cpp:54-225) but has no per-pixel channel. Cheapest SM3.0 route is a per-atomic constant or a stencil tag during the ped span; a full-screen classify RT was already tried and deleted as dead (chars.cpp:227-233). Gate `modStrength` and the profile by it instead of `CharacterMask(depth)`. | HumanSkin.cfx:319-323; Common.cfi:501-510; RAGE ped_common.fxh:666-689 | M | `chars.cpp:54-225, 460-783`; `SSS_Blur.hlsl:64-73, 118` | **Medium** - no MRT in the RW path; stencil or per-draw constant is the realistic carrier |
| 4 | **Thin translucency BRDF with per-material transmittance.** Add `ThinTranslucencyBRDF` to `SkinSSS` and wire the shader into a ped draw path (CreateShaders entry + draw). Transmittance from a texture/constant `exp((1-t)*{-8,-40,-64})`. | shadeLib.cfi:621-630; HumanSkin.cfx:326-328 | M | `shaders/ps/SkinSSS.hlsl:94-108`; `pipelinecommon.cpp:1057`; new ped draw | **High** in-shader (one light constant already exists); **Medium** to wire (needs its own draw path) |
| 5 | **Skin masks: melanin, diffuse-alpha SSS amount, specular map, wrinkle/detail normal.** At minimum sample diffuse alpha as the SSS amount and a spec map for reflectance in the skin path. Wrinkle blending needs two more samplers and a mask decode. | HumanSkin.cfx:57-64, 136-237, 262-301; HumanSkin.ext:46-86 | M | `shaders/ps/SkinSSS.hlsl`, `chars.cpp` material walk, `resources/Resource.rc` | **Medium-High** - SM3.0 has 16 samplers; the limitation is RW ped material texture slots, not the shader |
6 | **Hair: direction-map-driven two-lobe Kajiya-Kay.** Load `HairEnhance` as a real hair pass. The direction map can be approximated from depth derivatives (already done) if no tangent stream exists; add tangent shift, secondary colour and the 0.045 spec clamp. | Hair.cfx:309-318, 361-402; shadeLib.cfi:284-291, 493-499 | M | `HairEnhance.hlsl:35-67`; `chars.cpp` hair part path; `Resource.rc` | **High** in-shader; **Medium** to get a hair-only draw (classification already returns PARTTYPE_HAIR) |
| 7 | **Hair soft intersection + coverage alpha.** Fade alpha against scene depth, `saturate(detailAlpha*2 + bias)`. Depth texture already exists for SSS. | Hair.cfx:330-335; 4416-4435 (RAGE) | S | `HairEnhance.hlsl` | **High** - one depth fetch |
| 8 | **Eye shader: parallax iris + cornea refraction + sclera/iris SSS split.** The shader is portable; the hard part is routing eye atomics to it and supplying height/diffuse/cornea maps. Iris self-shadow is the same height map, a few extra taps. | Eye.cfx:223-284, 344-357, 375-431 | L | New `shaders/ps/Eye.hlsl`; `chars.cpp` PARTTYPE_EYES path; `Resource.rc` | **Medium** - SM3 can do the loop and `refract`; the cost is draw/material routing and 3-4 textures per eye |
| 9 | **Sorted hair passes (opaque / front / back, thin-hair depth prepass).** Real transparency order instead of one blended pass. | Hair.cfx:592-644 | L | `chars.cpp` ped span, `HairEnhance.hlsl` | **Medium** - SM3.0 shader is trivial; the RW 3.6 fixed-function state machine and sorting are the work |
| 10 | **Hair SSDO direction occlusion.** Requires a bent-normal buffer and a screen-space occlusion target - CE already runs SSDO in its deferred pipeline. | Hair.cfx:294-304, 393-398 | L | New pass + `HairEnhance.hlsl` | **Low-Medium** - no bent-normal target in our pipeline; would need a new full-screen pass |
| 11 | **GPU dual-quaternion skinning with a per-instance bone CB.** CE uses 768 bones in a 12 KB per-character CB. Our ped PBR VS palette is a no-op (pedPBRVS.hlsl:62-75). | D3DRendPipeline.cpp:5659-5686; ModificatorVT.cfi:1085-1155 | L | `pedPBRVS.hlsl:34-75` | **Low** - SM3.0 cannot dynamically index constants the way CE5's D3D11 CB does; the game already skins on CPU, so the payoff is small |

Not ported: CE's tessellation path (`HumanSkinTess.cfi:1-184`) - SM3.0 has no hull/domain stages; CE's G-buffer packing (`Common.cfi:489-553`) - we have no MRT in the RW ped path.

---

## 6. Notes and limits

- All CE anchors are from official CE5 source. The requested CE 3.8 content cannot be verified on this machine; conclusions about "CE 3.8-era" behaviour are inherited from the CE5 lineage only.
- The RAGE column is quoted from `docs/reports/rage-peds-vfx.md`, not re-read here; line anchors are RAGE's.
- `SkinSSS.hlsl`, `HairEnhance.hlsl` and `SkinEnhance.hlsl` are compiled artifacts with no live call site. Any port touching them must also add the `CreateShaders` entry and the draw path (pattern: `pipelinecommon.cpp:1028` for `SSS_Blur`).
- Nothing was copied into the project from the CryEngine tree; this lane is read-only on code.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`, plus `Gems/AtomTressFX`). Characters get dedicated materials: `Skin` (Disney diffuse + dual-spec GGX + transmission + `scatterDistance`), `Eye` (iris/sclera sigmoid mask, cornea refraction with an inner IOR - `Eye_SurfaceEval.azsli:45-117`), a compute screen-space SSS pass (`ScreenSpaceSubsurfaceScatteringCS.azsl`, diffusion from a scatter-distance texture), and `AtomTressFX` hair with a **modified Marschner** R/TT/TRT mod
el and PPLL sorting (`HairLightingEquations.azsli:13-58`, `HairRenderingResolvePPLL.azsl`).

Verdict: **better than CE on hair (Marschner + sorted PPLL vs dual-lobe Kajiya) and eyes (dedicated material), worse on SSS physics (screen-space diffusion vs CE's per-channel diffusion profile).** Port: keep the CE SSS profile plan. For hair, adopt the Marschner lobe structure only if we get a hair-only draw - PPLL needs compute, which SM3.0 cannot do - so the two-lobe Kajiya in the CE list stays the realistic target.
