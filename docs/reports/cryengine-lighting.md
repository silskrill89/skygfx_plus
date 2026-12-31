# CryEngine lighting model → RAGE → skygfx_plus

Lane: CE5 (read-only). Sources inspected: `E:/SDKs/CRYENGINE-5` (CE5 checkout,
2016 fork), `E:/SDKs/CRYENGINE-1` (Code-only checkout, no `Engine/Shaders`), and
this project's lighting stack. No code was edited; this report is the only
deliverable.

**Tree caveat.** There is no standalone CE 3.8 checkout on this machine.
`E:/SDKs/CRYENGINE-1` contains only `Code/` (no shaders) and both checkouts
identify as 2016 CE5-era source (`Code/CryEngine/CryCommon/CryCore/Project/Version.h`).
The CE 3.8-era shader material survives inside the CE5 checkout as the legacy
`.ext` shader-extension set from the CE1-CE3 lineage
(`Engine/Shaders/Illum.ext:1-166`, `Engine/Shaders/SkyHDR.ext:1-23`) plus the
CryFX `.cfi/.cfx` shader library (copyright 2001-2015). The lighting maths below
is cited from that shared CryFX library and the CE5 renderer, and the CE3-era
D3D9 path (`Code/CryEngine/RenderDll/XRenderD3D9`) is the same lineage.

---

## 1. What CryEngine does

### 1.1 Light types and light volumes

Light type is a flag word on `SRenderLight`, not an enum
(`Code/CryEngine/CryCommon/CryRenderer/IShader.h`):

| Type | Flag | Evidence |
|---|---|---|
| Directional / sun | `DLF_DIRECTIONAL`, `DLF_SUN` | `IShader.h:2258`, `:2275` |
| Point / omni | `DLF_POINT` | `IShader.h:2263` |
| Projected (spot, projector texture, box-projected cubemap) | `DLF_PROJECT`, `DLF_BOX_PROJECTED_CM` | `IShader.h:2259`, `:2264` |
| Area light (sphere / rectangle) | `DLF_AREA_LIGHT` (`DLAT_SPHERE/RECTANGLE`) | `IShader.h:2271`, `:2296-2299` |
| Ambient / darkening | `DLF_AMBIENT` | `IShader.h:2278` |
| Deferred cubemap probe | `DLF_DEFERRED_CUBEMAPS` | `IShader.h:2268` |

The tiled shader has a matching runtime type list
(`Engine/Shaders/HWScripts/CryFX/TiledShading.cfi:63-71`): probe,
ambient point / projector / area, regular point / projector / point-face
(cubemap), regular area, sun. Cull volumes are sphere, cone, OBB or the sun
(`TiledShading.cfi:58-61`).

**Capsule light?** No. There is no capsule light type in CE5. "Capsule" appears
only as geometry / SVO occluder (`Code/CryEngine/Cry3DEngine/SVO/SceneTree.cpp:2525-2537`)
and as a comment about occlusion capsules in `Total_Illumination.cfx:129`.
A capsule emitter would be an OBB/area-light approximation today.

Deferred light classes are `eDLT_DeferredLight`, `eDLT_DeferredCubemap`,
`eDLT_DeferredAmbientLight`, `eDLT_DynamicLight`
(`CryCommon/CryRenderer/IRenderer.h:1531-1542`); light units are scaled by
`RENDERER_LIGHT_UNIT_SCALE = 10000` (`IRenderer.h:1545`).

### 1.2 Attenuation model

All in `Engine/Shaders/HWScripts/CryFX/shadeLib.cfi`:

- **Window / legacy** (`:240-249`):
  `d = L * invRadius; atten = saturate(1 - dot(d,d))`, optionally smoothstepped
  by a user falloff. This is the CE3-era shape.
- **Physical** (`:251-265`): last 20 % of the radius fades to zero
  (`fadeoutFactor = saturate((radius - dist) * invRadius / 0.2)`), then
  `atten = fade² / (1 + d/bulbSize)²` with `d = max(dist - bulbSize, 0)`.
  This is an inverse-square law with a finite bulb radius and a windowed
  radius cut-off.
- **Spot** (`:267-276`):
  `spotFalloff = cosAngle / (PdotL + 1e-6); atten = 1 - pow(saturate(spotFalloff), radius)`.

The deferred light pass keeps both models behind `%_RT_SAMPLE5`
(`DeferredShading.cfx:381-405`): spot cone × `step(0, PdotL)`, physical
attenuation when the bulb size is non-zero, otherwise the window model squared
for point lights.

### 1.3 Shading / BRDF

`shadeLib.cfi`:

| Term | Function | Anchor |
|---|---|---|
| Phong (normalized) | `Phong` | `:429-441` |
| Blinn-Phong (normalized, gloss→exp2(10g+1)) | `BlinnBRDF` | `:449-458` |
| **GGX + correlated Smith + Schlick** | `SpecularBRDF` | `:460-488` |
| Anisotropic Kajiya-Kay | `KajiyaKayAnisotropic` | `:493-499` |
| **Analytic area light GGX** (sphere/rect representative point + energy normalization) | `AreaLightGGX` | `:507-565` |
| Oren-Nayar | `OrenNayarBRDF` | `:582-594` |
| **Burley diffuse** (energy-renormalized) | `BurleyBRDF` / `DiffuseBRDF` | `:596-619` |
| Thin translucency | `ThinTranslucencyBRDF` | `:621-630` |
| Specular occlusion from AO | `DeriveSpecularOcclusion` | `:636-642` |

GGX details worth noting: `m` is roughness, the NDF is the standard
`m² / ((NdotH²(m²-1)+1)²)` with a normalization factor, the visibility term is
the correlated-Smith form including the Cook-Torrance denominator
(`:470-475`), and Fresnel is Schlick with a micro-occlusion f90 clamp
(`:477-479`). Area lights use a representative point and a sphere
normalization `(m/(m+0.5·lightSize/dist))²` (`:507-514`, `:540-565`).

The forward/deferred light passes call `DiffuseBRDF` + `SpecularBRDF`
(`DeferredShading.cfx:520-543`; `TiledShading.cfi:885-896`), with the sun
optionally promoted to a spherical area light (`DeferredShading.cfx:1671-1676`).

### 1.4 Ambient, probes and indirect

- **Ambient pass** (`DeferredShading.cfx:789-881`): reads the G-buffer, adds a
  global cubemap probe (diffuse + specular) with SSAO, box-projected parallax
  correction, the EnvBRDF LUT and specular occlusion (`:606-650`). Flat
  `g_cDeferredAmbient` and height-based ambient are deliberately disabled for
  PBR (`:831-837`, `:860-872`).
- **Probe lights** (`TiledShading.cfi:133-200`): up to 255 lights per 8×8 tile,
  each probe a box-projected cubemap; diffuse and specular cube arrays
  (`t17/t18`), weighted by `(1 - weightSum) * attenuation` so probes blend.
- **Darkening / ambient lights** (`TiledShading.cfi:707-776`): ambient point,
  projector, area and probe types modulate the accumulated diffuse/specular
  with `lerp(1, lightColor, attenuation * filter * dirFactor)`.
- **GI**: LPV is SH-spectral with RSM injection, occlusion injection and
  propagation (`LightPropagationVolumes.cfx:97-108`;
  `LightPropagationVolumes.cfi:500-610`). Tiled shading has three integration
  modes: AO-only, GI replaces probe diffuse, full GI
  (`TiledShading.cfi:108-127`). SVO GI is the other path (`FEATURE_SVO_GI`).
- **Sky light**: the CPU builds a 64×32 Mie/Rayleigh sky-dome texture with
  Nishita scattering, integrates hemisphere colours (top, N/E/S/W) and hands
  partial in-scattering constants to the shader
  (`Code/CryEngine/Cry3DEngine/SkyLightManager.cpp:230-246`, `:270-302`;
  `SSkyLightRenderParams` in `I3DEngine.h:1069-1110`).

### 1.5 Sun and sky lighting

`SkyHDR.cfx` evaluates the Mie and Rayleigh phase functions per pixel from the
precomputed dome textures (`:161-181`), adds the night-sky gradient and moon
corona (`:183-199`), range-adapts the result (`:201-204`) and writes HDR
(`:218`). Sun direction and partial scattering constants come from
`SSkyLightRenderParams` (`SkyHDR.cfx:68-82`). The sun itself is shaded in the
deferred pass with cascade shadows, cloud shadows and screen-space contact
shadows (`DeferredShading.cfx:1632-1754`).

### 1.6 Shadows

- 4-cascade sun shadow atlas with per-cascade noise rotation and irregular
  Poisson PCF (`ShadowCommon.cfi:256-328`, `:376-448`).
- PCSS-style contact hardening: the kernel is scaled by the average blocker
  depth (`ShadowCommon.cfi:264-299`).
- Screen-space ray-marched contact shadows against scene depth
  (`ShadowCommon.cfi:452-493`).
- Cloud shadows: 2D map and 3D volumetric cloud shadow
  (`ShadowCommon.cfi:330-374`).
- Per-light shadow mask pool with per-light channel indices
  (`TiledShading.cfi:869-877`); point lights use cube faces
  (`TiledShading.cfi:856-864`).

### 1.7 HDR pipeline and exposure

- HDR scene target is `R16G16B16A16F`; a R11G11B10F copy, scaled bloom mips and
  1×1 adapted-luminance targets are allocated in
  `Code/CryEngine/RenderDll/XRenderD3D9/D3DHDRRender.cpp:178-252`.
- Luminance measurement uses the G-buffer albedo/reflectance to estimate
  *illuminance*, not just final colour: `log(lum)` and `log(lum/baseColor·π)`
  are accumulated (`HDRPostProcess.cfx:173-206`).
- Eye adaptation: `adapted = prev + (current - prev) * elapsedTime`
  (`HDRPostProcess.cfx:239-258`; dispatch in `D3DHDRRender.cpp:715-760`).
- Physical exposure: `EV100 = log2(illuminance·units·100/330)`, scene-key
  compensation, clamp, then `maxLum = 1.2·2^EV100 / units`, exposure = 1/maxLum
  (`HDRPostProcess.cfx:263-280`).
- Tone mapping: Hable filmic with `HDRFilmCurve` controls, then the exact sRGB
  OETF (`HDRPostProcess.cfx:282-311`); dispatch at `D3DHDRRender.cpp:939`.
- Bloom: separate mip chain (`D3DHDRRender.cpp:1238-1250`).

### 1.8 Deferred vs forward

CE5 is hybrid:

- Opaque geometry → G-buffer; lights → **tiled deferred** compute
  (`TiledShading.cfi:368`, technique `:933-941`).
- **Tiled forward** exists for passes that cannot go deferred (transparent,
  vegetation, hair, skin), with the same light list
  (`TiledShading.cfi:130-330`).
- Legacy per-light deferred passes still exist
  (`DeferredShading.cfx:411-557`), and the sun is a separate deferred pass
  (`:1632-1754`).
- The tiled list is 8×8 pixels, up to 255 lights, with full `STiledLightShadeInfo`
  structs in a structured buffer (`TiledShading.cfi:19-51`).

---

## 2. Our stack in one page

### 2.1 RAGE port (`shaders/include/gta5/RageLighting.hlsl`)

- Header documents provenance and SM3.0 safety (`:1-52`).
- Punctual: window falloff `pow(saturate(1-d²/r²), exp)` (`:114-122`), spot cone
  ramp (`:124-134`), cull plane (`:136-141`), point/spot composites
  (`:143-178`), legacy IV volume attenuation (`:180-190`).
- BRDF: Lambert (`:196-200`), Blinn-Phong (`:202-208`), exponent remap
  (`:216-224`).
- Fresnel: RAGE slick (`:230-240`), RAGE term (`:242-257`), Schlick (`:259-265`).
- Ambient: hemisphere ramp, natural/artificial interior/exterior bundles,
  directional ambient, full `calculateAmbient` (`:271-349`), IV hemisphere
  (`:351-359`).
- IBL: dual-paraboloid mip, rough-lobe lerp, specular/diffuse (`:365-414`).
- Shadow: cascade × cloud term, material modulation (`:420-453`).
- Back-lighting (`:462-477`) and composites (`:481-523`).
- **Status:** no shader includes it yet (grep finds only self-references), so it
  is a validated library awaiting integration.

### 2.2 Ambient chain (`src/render/pipelinecommon.cpp`)

Documented as five stages (`:68-88`): timecycle read × lightsMult × 0.85,
zero guard against the game's ambient (`:260-269`), night ceiling
`ambient <= sky luminance` with a 0.35 night floor and a day release
(`:148-206`, call `:271-272`), base floor (`:274-278`), then the PBR floor and a
second ceiling (`:297-315`). Rec.709 luminance is the single weighting
(`:92-103`). Buildings consume it at `buildingPipe.cpp:273-314`, `:353`, and
upload VS c4 / PS c24 at `:2600-2613` / `:2417-2426`. Vehicles upload the same
value in `vehiclePipe.cpp:872-906`.

### 2.3 Vehicle PBR (`shaders/ps/VehiclePBR_Modern.hlsl`)

- Sky helpers: elevation-only sky sample, perspective env UV, hemisphere tint
  (`:150-207`).
- Cluster attenuation is a linear window squared:
  `a = saturate(1 - dist/radius); atten = a*a` (`:223-231`).
- Forward+ resolver: 4 candidate indices per 16 px tile, top-2 by distance,
  light data from c48-c111 (`:233-322`).
- Burley diffuse (`:325-333`), GGX/Smith/Schlick lobes (`:349-364`).
- Main: VS-baked game diffuse + GGX sun/6-directional/cluster specular +
  perspective env reflection + sky lift (`:376-684`).
- Building: Burley + GGX sun/6 lights + cluster diffuse + env probe (`:826-1010`).
- Shared BRDF library `shaders/include/PBR_Common.hlsl`: Schlick (`:14-26`),
  GGX (`:28-36`), correlated Smith (`:38-49`), and already-ported CryEngine
  helpers - `F_SchlickLH` (`:121-125`), `GetEnvmapFresnel` (`:130-133`),
  `SmoothnessToRoughness` (`:136-140`), energy conservation (`:144-147`).

### 2.4 Forward+ and HDR/exposure

- CPU tile culling: 16 px tiles, 4 lights per tile, sphere-vs-tile-frustum test,
  `FP_LIGHTS_PER_TILE = 4` (`src/render/forwardplus.cpp:14`, `:286-430`);
  constants uploaded at `:480-560`, tile atlas at `:845-1037`.
- HDR: the scene target is the game's 8-bit back buffer; only FX/luma targets are
  `A16B16G16R16F` (`src/render/postfx.cpp:3983-4068`, `:872-930`).
- Tonemap: Hable (`TonemapPass.hlsl:65-87`), optional RAGE operator
  (`:89-131`), exact-ish sRGB (`:133-146`), main (`:283-359`).
- Auto exposure: 8×8 luminance reduce (`shaders/ps/LuminanceReduce.hlsl`),
  1×1 temporal adaptation (`shaders/ps/LuminanceAdapt.hlsl`), hysteretic speed
  (`postfx.cpp:1053-1072`), exposure assembly (`postfx.cpp:2506-2564`).

---

## 3. Term-by-term table

Confidence: CE anchors are source-verified. RAGE entries are from
`docs/reports/rage-lighting-model.md` (V = GTA V source, IV = GTA IV asm).
"Ours" anchors are verified in this tree.

| Term | CryEngine (CE5 / CE3-era library) | RAGE (GTA V / IV) | Ours | Verdict |
|---|---|---|---|---|
| Light types | Sun, point, projected, area sphere/rect, ambient, probe (`IShader.h:2255-2293`, `TiledShading.cfi:63-71`) | Point, spot, directional; cull plane (`RageLighting.hlsl:114-190`) | Sun + 6 directionals + point clusters (`VehiclePBR_Modern.hlsl:614-658`); no spot/area/probe | **CE wins**; ours is the narrowest |
| Point attenuation | Physical `1/(1+d/bulb)²` × radius fade, or window (`shadeLib.cfi:240-265`) | Window `pow(1-d²/r², exp)` (`RageLighting.hlsl:114-122`) | Linear window squared `(1-d/r)²` (`VehiclePBR_Modern.hlsl:226-231`) | **CE wins**; ours is the crudest |
| Spot / projector | Cone `1-cos^r` + projector texture (`shadeLib.cfi:267-276`, `TiledShading.cfi:846-855`) | Linear cone ramp + cull plane (`RageLighting.hlsl:159-178`) | None in the live cluster path | **CE wins** |
| Area lights | Analytic GGX sphere/rect + energy normalization (`shadeLib.cfi:507-565`) | None | None | **CE only** |
| Capsule light | Not a light type (geometry only) | None | None | None of the three |
| Sun / directional | Area-light sun option, shadows, cloud/contact shadows (`DeferredShading.cfx:1632-1754`) | Directional term + CSM + cloud (`RageLighting.hlsl:506-523`) | GGX sun + 6 directionals, no shadow term (`VehiclePBR_Modern.hlsl:602-630`) | **CE wins**; RAGE second |
| Diffuse BRDF | Burley (energy-renormalized), Oren-Nayar (`shadeLib.cfi:582-619`) | Lambert `saturate(N·L)` (`RageLighting.hlsl:196-200`) | Burley for clusters/buildings (`VehiclePBR_Modern.hlsl:325-333`) | **CE ≈ ours**; RAGE simplest |
| Specular BRDF | GGX + correlated Smith + Schlick f90 (`shadeLib.cfi:460-488`) | Blinn-Phong; PC deferred spec often via IBL (`RageLighting.hlsl:202-208`) | GGX + correlated Smith + Schlick (`PBR_Common.hlsl:28-49`) | **CE ≈ ours**; CE adds area lights |
| Fresnel | Schlick with micro-occlusion f90 (`shadeLib.cfi:477-479`); envmap damped (`:223-229`) | Custom slick/calcFresnel curves (`RageLighting.hlsl:230-257`) | Schlick (`PBR_Common.hlsl:14-26`) | CE ≈ ours; RAGE is art-directed, not physical |
| Roughness mapping | `(1-gloss)²` (`shadeLib.cfi:411-414`) | Empirical exponent 563/1500 remaps (`RageLighting.hlsl:373-392`) | `roughness = 1-gloss`; D_GGX squares internally (`VehiclePBR_Modern.hlsl:419-420`) | Parity in spirit; CE's mapping is explicit |
| Specular occlusion | `DeriveSpecularOcclusion(NdotV, ao, smoothness)` (`shadeLib.cfi:636-642`; used `DeferredShading.cfx:644`) | No - shadow modulates material instead (`RageLighting.hlsl:441-453`) | None | **CE wins** |
| Energy conservation | Albedo × `(1-lum(F))` (`DeferredShading.cfx:1664-1666`) | `Kd` from Fresnel (`RageLighting.hlsl:326-348`) | `kD` for cluster diffuse only; base is VS-lit (`VehiclePBR_Modern.hlsl:455-465`) | CE wins; ours is partial |
| Env / IBL | Probe lights, box projection, parallax, envBRDF LUT (`DeferredShading.cfx:606-650`; `TiledShading.cfi:133-200`) | Dual-paraboloid mip + rough-lobe lerp (`RageLighting.hlsl:365-414`) | Perspective env render + elevation-only sky sample; Schlick lerp (`VehiclePBR_Modern.hlsl:497-587`) | **CE wins** |
| Ambient | Cubemap probes + darkening lights + sky-light hemisphere (`DeferredShading.cfx:789-881`; `SkyLightManager.cpp:230-302`) | Three ambient bundles + directional ambient (`RageLighting.hlsl:271-349`) | Timecycle ambient with guards/floors + multiplicative sky tint (`pipelinecommon.cpp:68-88`, `VehiclePBR_Modern.hlsl:186-207`) | CE wins; RAGE is the most authored |
| Indirect GI | LPV SH propagation + SVO GI + SSGI modes (`LightPropagationVolumes.cfi:500-610`; `TiledShading.cfi:108-127`) | Baked probes / timecycle ambient | None beyond SSAO | **CE wins** |
| Shadow maps | 4 cascades, rotated Poisson, PCSS, SS contact, cloud, point cubes, atlas (`ShadowCommon.cfi:256-448`, `:452-493`) | CSM atlas + PCF/PCSS (GTA IV verified); per-light params (V) | Game stencil shadows only; no shadow-map sampling in PBR (`buildingPipe.cpp:914`, `pipelinecommon.cpp:2052-2066`) | **CE wins**; RAGE second |
| Cloud shadows | 2D + 3D volumetric (`ShadowCommon.cfi:330-374`) | Cascade × cloud shadow (`RageLighting.hlsl:424-439`) | c4 uploaded (`vehiclePipe.cpp:3623-3636`) but not applied in the PBR entries | CE wins; ours is a stub |
| Light culling | 8×8 tiles, 255 lights/tile, full light structs, volume types (`TiledShading.cfi:19-71`) | Tiled lighting (V, `tiled_lighting.fx`); deferred opaque pipeline [U] | 16 px screen tiles, 4 lights/tile, 2 resolved/pixel, point only (`forwardplus.cpp:286-430`; `VehiclePBR_Modern.hlsl:251-322`) | **CE wins**; ours is a minimal 2D forward+ |
| HDR range | `R16G16B16A16F` scene target, bloom mips (`D3DHDRRender.cpp:178-252`) | HDR colour pipeline [U - not verified in local RAGE source] | 8-bit back buffer; float only for FX/luma (`postfx.cpp:3983-4068`) | **CE wins**; ours is LDR-constrained |
| Exposure | Physical EV100 from estimated illuminance + eye adaptation (`HDRPostProcess.cfx:173-280`) | Timecycle / artist-driven [D] | Timecycle sceneLuma + arithmetic-mean frame luminance + temporal adaptation (`postfx.cpp:2506-2564`) | **CE wins**; ours is heuristic |
| Tonemap | Hable filmic + exact sRGB (`HDRPostProcess.cfx:282-311`) | RAGE filmic (`TonemapPass.hlsl:89-131`) | Hable and RAGE operators + sRGB (`TonemapPass.hlsl:65-146`, `:283-359`) | **Parity / ours wins** on flexibility |
| Sky model | Nishita scattering, Mie/Rayleigh phase, hemisphere irradiance (`SkyHDR.cfx:161-218`; `SkyLightManager.cpp:230-302`) | Timecycle sky [D]; env probes [U] | Timecycle gradient + procedural clouds + sun glow (`IBL_SkyCloud.hlsl:1-120`) | **CE wins** |
| Translucency / SSS | Thin translucency BRDF, leaves (`shadeLib.cfi:621-630`, `:649-677`) | Back-lighting tint (`RageLighting.hlsl:462-477`) | Rubber wrap diffuse (`VehiclePBR_Modern.hlsl:1057-1060`); SSS blur post pass | CE wins |
| Material shadow coupling | Per-light shadow mask, material modulated by shadow (RAGE shares this) | `reflectionIntensity/spec/specExp *= shadow` (`RageLighting.hlsl:441-453`) | None in PBR | CE ≈ RAGE; ours none |

---

## 4. What CryEngine does better than both

1. **A physical light model.** CE carries light units (`IRenderer.h:1545`),
   bulb-size-aware inverse-square attenuation with a smooth radius fade
   (`shadeLib.cfi:251-265`), analytic area emitters
   (`shadeLib.cfi:507-565`) and energy normalization. RAGE has an artist window
   (`RageLighting.hlsl:114-122`); ours squares a linear window
   (`VehiclePBR_Modern.hlsl:226-231`). Neither has area lights.
2. **Every light type in one tiled list.** CE keeps full light structs for
   point, projector, cubemap-face, area, sun, ambient and probe in the same
   per-tile buffer (`TiledShading.cfi:19-71`), with volume-aware culling.
   RAGE is per-light constant slots; ours is a 4-byte tile index list capped at
   4 lights per tile and 2 per pixel (`forwardplus.cpp:14`,
   `VehiclePBR_Modern.hlsl:233-322`).
3. **Env probes as first-class lights.** Box-projected parallax-corrected
   cubemaps, diffuse/specular arrays, weighted blending, envBRDF LUT and
   specular occlusion (`DeferredShading.cfx:606-650`; `TiledShading.cfi:133-200`).
   RAGE has a dual-paraboloid sample; we have a perspective env render plus an
   elevation sky sample.
4. **Real indirect lighting.** LPV with SH spectral propagation and occlusion
   injection, plus SVO GI and SSGI integration modes
   (`LightPropagationVolumes.cfi:500-610`; `TiledShading.cfi:108-127`).
   Neither the RAGE port nor our stack has dynamic GI beyond SSAO (RAGE relies on baked probes/lightmaps).
5. **A physical HDR/exposure pipeline.** Float scene target, illuminance
   estimation from material properties, EV100 exposure, eye adaptation,
   Hable + sRGB (`HDRPostProcess.cfx:173-311`; `D3DHDRRender.cpp:178-252`).
   Ours is 8-bit LDR with a heuristic exposure; RAGE's exposure is timecycle/artist-driven.
6. **A complete shadow stack.** Cascades, rotated Poisson PCF, PCSS contact
   hardening, screen-space contact shadows, cloud shadows, pooled per-light
   shadow masks (`ShadowCommon.cfi:256-493`; `TiledShading.cfi:869-877`).
   Ours relies on the game's stencil shadows.
7. **Sky and sun from one atmosphere.** Nishita dome + phase functions in the
   shader + hemisphere irradiance (`SkyHDR.cfx:161-218`;
   `SkyLightManager.cpp:230-302`). Ours is a timecycle gradient with clouds.
8. **Specular occlusion and material-aware energy conservation.** CE derives
   specular AO and folds albedo energy at the composite
   (`shadeLib.cfi:636-642`; `DeferredShading.cfx:1664-1666`); ours does neither
   for the base layer.

What CE does *worse* / what not to copy: the tiled-deferred machinery is heavy
for a 2004 D3D9 game, LPV leaks and costs bandwidth, and the physical
attenuation with an unbounded radius can waste fill. RAGE's window falloff is
cheaper and easier to art-direct.

---

## 5. Ranked port list

Effort: S ≤ 1 day, M ≈ 2-4 days, L ≈ 1-2 weeks, XL > 2 weeks.
SM3.0 feasibility assumes the limits in `docs/SM3.0 D3D9 Limits and Restrictions.md`
(512 guaranteed slots, 224 PS constants, 16 samplers, no compute/structured buffers).

| # | Port | From | Target | Effort | SM3.0? | Why |
|---|---|---|---|---|---|---|
| 1 | Physical point attenuation + spot cone | `shadeLib.cfi:251-276` | `RageLighting.hlsl` + `ClusterDir` (`VehiclePBR_Modern.hlsl:226-231`) | S | **Yes** (~15 ALU, radius already in c48.w; cone needs direction + scale/offset constants) | Biggest visual win for street lamps; current `(1-d/r)²` is the crudest of the three models |
| 2 | Specular occlusion | `shadeLib.cfi:636-642` | `VehiclePBR_Modern.hlsl` env/spec block (`:497-587`, `:933-1002`) | S-M | **Yes** (needs an AO source; SSAO already exists in `postfx.cpp`) | Kills grazing env highlights in creases; CE uses it on every PBR pixel |
| 3 | EnvBRDF LUT | `shadeLib.cfi:231-238` | `PBR_Common.hlsl` + env path | M | **Yes** (one `tex2D`, one new sampler; LUT generated offline) | Replaces `Schlick`-only env with the split-sum BRDF; correct rough dielectric response |
| 4 | Area-light sun (sphere representative point) | `shadeLib.cfi:507-565` | sun lobe `VehiclePBR_Modern.hlsl:602-613` | M | **Yes** (~30 ALU, one new size constant) | Softens the sun highlight and fixes energy at grazing |
| 5 | Box-projected parallax env probe | `DeferredShading.cfx:615-650` | `main_building` env block (`VehiclePBR_Modern.hlsl:967-1003`) | M | **Yes** (`PBR_ReflectParallax` already exists at `PBR_Common.hlsl:362-377`; needs probe centre/extents constants) | Removes the "reflection slides across the wall" artifact; no new sampler if the existing env map is reused |
| 6 | Oren-Nayar diffuse option | `shadeLib.cfi:582-594` | `VehiclePBR_Modern.hlsl:325-333` | S | **Yes** (~15 ALU) | Cheap alternative for rough asphalt/rubber where Burley is too bright |
| 7 | Atmospheric sky phase (single-scatter) | `SkyHDR.cfx:161-181` | `IBL_SkyCloud.hlsl` | M | **Partial** (phase maths is cheap; full Nishita precompute needs CPU tables + constants) | Makes sunrise/sunset sky colour physically coherent with the sun |
| 8 | HDR scene target + EV100 exposure | `HDRPostProcess.cfx:173-311` | `postfx.cpp` + `TonemapPass.hlsl` | L | **Partial** (luma RT is already float; the scene path is 8-bit) | Correct auto-exposure and highlight rolloff; limited by the game's LDR back buffer |
| 9 | Screen-space contact shadows | `ShadowCommon.cfi:452-493` | `postfx.cpp` (depth + normal already available) | L | **Partial** (16-tap ray march at half res is feasible but expensive on ps_3_0) | Only real shadow-map substitute available without touching the SA renderer |
| 10 | Cascaded sun shadow maps | `ShadowCommon.cfi:376-448` | new shadow pass + PBR sampler | XL | **No** in the current architecture (needs depth textures, extra passes, 224-constant budget) | High payoff but outside a D3D9 SA mod's scope |
| 11 | LPV / SVO GI | `LightPropagationVolumes.cfi:500-610`; `TiledShading.cfi:108-127` | - | XL | **No** (compute, structured buffers, 3D MRT bandwidth) | Not viable on SM3.0 at playable cost |
| 12 | Full per-light tiled list (255 lights, all types) | `TiledShading.cfi:19-71` | `forwardplus.cpp` + PBR resolver | XL | **No** as-is (no structured buffers; 224 PS constants cap the light array) | The 2D tile + constant-array design is the SM3.0 ceiling; incremental wins come from better culling, not a struct port |

Already done: `GetEnvmapFresnel`, `SmoothnessToRoughness`, energy conservation
and the Burley form are already in `PBR_Common.hlsl:121-147` /
`VehiclePBR_Modern.hlsl:325-333` - do not re-port them.

---

## 6. Source inventory (for re-checking anchors)

CE5 / CE3-era library:
`Engine/Shaders/HWScripts/CryFX/{shadeLib.cfi, TiledShading.cfi, DeferredShading.cfx, ShadowCommon.cfi, DeferredShadows.cfi, HDRPostProcess.cfx, SkyHDR.cfx, LightPropagationVolumes.cfi, LightPropagationVolumes.cfx, Common.cfi}`,
`Engine/Shaders/{Illum.ext, SkyHDR.ext}`,
`Code/CryEngine/CryCommon/CryRenderer/{IShader.h, IRenderer.h}`,
`Code/CryEngine/CryCommon/Cry3DEngine/I3DEngine.h`,
`Code/CryEngine/Cry3DEngine/{SkyLightManager.cpp, LightEntity.cpp}`,
`Code/CryEngine/RenderDll/XRenderD3D9/{D3DHDRRender.cpp, D3DDeferredShading.cpp, D3DTiledShading.cpp}`.

Ours:
`shaders/include/gta5/RageLighting.hlsl`, `shaders/include/PBR_Common.hlsl`,
`shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/ps/TonemapPass.hlsl`,
`shaders/ps/LuminanceReduce.hlsl`, `shaders/ps/LuminanceAdapt.hlsl`,
`shaders/ps/IBL_SkyCloud.hlsl`,
`src/render/{pipelinecommon.cpp, buildingPipe.cpp, vehiclePipe.cpp, forwardplus.cpp, postfx.cpp}`.

RAGE context:
`docs/reports/rage-lighting-model.md`, `docs/reports/rage-shadow-model.md`,
`docs/reports/rage-source-tonemap.md`.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`). Atom sits between CE and RAGE: clustered Forward+ tiling like CE's tiled list, photometric light units and disk/capsule area lights (`CoreLights/PhotometricValue.h`), GGX/Smith/Disney-diffuse options (`PBR/Microfacet/Brdf.azsli`), a BRDF LUT for IBL (`SampleBrdfMap.azsli`), reflection probes, a diffuse-GI fullscreen pass and a DiffuseProbeGrid (DDGI). It has no LPV/SVO GI, no propagation volumes, and a simpler sky than CE's Nishita dome.

Verdict: **worse than CE on the light model and GI, equal to RAGE on the BRDF, better than both only in code organisation.** Port: confirms the existing ranking (tiled list + env probes first); nothing from Atom changes the CE port list.
