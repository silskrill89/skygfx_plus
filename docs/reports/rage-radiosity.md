# RAGE / GTA V radiosity vs SkyGFX+ (SA radiosity)

Scope: how indirect light ("radiosity") actually works in RAGE / GTA V as shipped in
`E:/dev(dave)/releases/GTASource/rage/GTAV Source`, then a term-by-term comparison with our
`src/render/postfx.cpp` radiosity paths (`Radiosity_VCS`, classic `Radiosity`, `Radiosity_shader`,
`radiosityPS`/`blurPS`).

## 0. Executive summary

- **GTA V has no runtime "radiosity" pass.** A case-insensitive grep for `radiosity` over the whole
  source tree hits only the *deprecated offline PRT bake tools* and their bake-settings XML
  (`src/dev_ng/rage/base/tools/deprecated/prttools/*`, `tools_ng/etc/config/generic/sceneBakeSettings.xml`).
  Nothing in `shader_source/PostFX`, `shader_source/Lighting`, `shader_source/Deferred`,
  `renderer/PostProcessFX.cpp` or `renderer/SSAO.cpp` is named radiosity.
- **RAGE's radiosity is an offline progressive-radiosity lightmap bake** (per-texel hemisphere render +
  solid-angle weighted average, iterated for multi-bounce). It is a content pipeline, not a frame effect.
- **Runtime indirect in GTA V is approximated by SSAO/HBAO + hemispheric/directional ambient +
  reflection probes**, not by radiosity. The AO terms are the only runtime "indirect" math worth comparing.
- **Our implementation is not GI at all**: it is a PS2-style *highlight-extract + blur + composite*
  screen effect (classic texture-stage path, shader box-blur path) plus a VCS trails variant. It is
  closer to the PS2 GTA radiosity than to RAGE's bake.
- The honest port direction is therefore: keep our screen effect, but borrow RAGE's *weighting,
  iteration and parameter model* (solid-angle weighted filtering, multi-bounce accumulation, bake-style
  knobs) and optionally modulate it with our SSAO buffer. True RAGE radiosity is a bake, not a D3D9
  runtime effect.
- **Runtime analogue check (this revision, §7):** the closest thing to SA radiosity in GTA V is the
  multi-scale **bloom pyramid** (`postfx.fx` + `renderer/PostProcessFX.cpp`), not radiosity: 4 mip
  levels at 1/2, 1/4, 1/8, 1/16, separable 9x9 Gaussian per level (1/1/2/2 passes), then weighted
  upsample-composite. GTA IV's shader repo has **no radiosity at all**; its bloom is a single-level
  7-tap cross kernel (`snippets/Bloom.asm`). The only genuine runtime indirect code in the GTA V
  source set is the **RAGE GI SH sample** (`rage/base/src/shaders/rage_gi_*.fx`), which is demo
  content, not a shipping GTA V pass. CE5 has an `SHPF_RADIOSITY` shader flag and cubemap-average
  "RT radiosity", but its real GI is SVO/LPV.
- We already ship a GTA V-shaped bloom pyramid (`shaders/ps/BloomPyramid.hlsl`, IDs 270-273), so most
  runtime radiosity variants below need **zero new shader slots**.

---

## 1. Where "radiosity" exists in the RAGE source

Full-tree grep (`.h .cpp .hlsli .hlsl .fx .frag .vert .xml .meta`, case-insensitive) yields:

| File | What it is |
|------|------------|
| `src/dev_ng/rage/base/tools/deprecated/prttools/progressrad.cpp` | progressive radiosity bake implementation |
| `src/dev_ng/rage/base/tools/deprecated/prttools/progressrad.h` | bake class decl + constants |
| `src/dev_ng/rage/base/tools/deprecated/prttools/computeprt.cpp` | CLI driver (`-radiosity`, 16 iterations) |
| `src/dev_ng/rage/base/tools/deprecated/prttools/geom.cpp` | per-geometry lightmap iterate/save/load |
| `src/dev_ng/rage/base/tools/deprecated/prttools/geom.h` | declarations |
| `src/dev_ng/rage/base/tools/deprecated/prttools/ambientocclusion.h` | PRT AO mode next to radiosity |
| `tools_ng/etc/config/generic/sceneBakeSettings.xml` | bake constants (quality/brightness/contrast/midTones/physicalScale/filter, skylight sampling) |
| `tools_ng/wildwest/etc/config/general/sceneBakeSettings.xml` | same schema, project-specific values |

No hits in any runtime shader, renderer or postfx file. `indirect` in the shaders is unrelated
(FXAA license text, grass `IndirectArgBuffer` draw args, `gIndirectCountPerLod`); `irradiance` has
zero hits in the shader source.

---

## 2. RAGE radiosity algorithm (offline bake)

### 2.1 Structure

Entry: `computeprt.cpp:248-253`

```cpp
// do radiosity computation;
if (PARAM_radiosity.Get())
{
    prtProgressiveRadiosity radiosity(direct);
    radiosity.Iterate(16);
}
```

`-radiosity` and `-ambientocclusion` are CLI switches (`computeprt.cpp:56-57`). The radiosity shader
is registered/loaded as `"radiosity"` in `progressrad.cpp:36-38`.

`Iterate(16)` (`progressrad.cpp:458-476`):

```cpp
for (int i=0;i<numIterations;i++)
{
    if (i!=0) { /* reload lightmap_01 for every geometry */ }
    for (each geometry) geometries[j]->ComputeProgressiveRadiosityLightMaps(geometries, m_ModulationMask);
    for (each geometry) geometries[j]->SaveProgressiveRadiosityLightMaps("lightmap_01");
}
```

`geom.cpp:391-397` fans out to `pltLightMapProgressiveRadiosity::IterateLightmap`, and
`geom.cpp:399-416` saves/loads DXT5 lightmaps each iteration. Each iteration adds one more
indirect bounce to the lightmap (progressive radiosity).

### 2.2 Per-texel hemisphere render (`progressrad.cpp:54-300`)

For every lightmap texel ("lexel", 128x128 view, `progressrad.h:46`):

1. **Set up a 160-degree perspective view** from the texel position:
   `m_Viewport.Perspective(HORIZONTAL_FIELD_OF_VIEW, 0, NEAR_CLIP_PLANE, FAR_CLIP_PLANE)`
   (`progressrad.cpp:62`), with
   `NEAR_CLIP_PLANE=0.01f`, `FAR_CLIP_PLANE=1000.0f`, `HORIZONTAL_FIELD_OF_VIEW=160.0f`
   (`progressrad.cpp:23-25`).
2. **Get texel position/normal** from the lightmap index map
   (`progressrad.cpp:187`, `GetPosAndNormalFromIndexMap`).
3. **Render the whole geometry set** into a 128x128 colour RT + depth RT from that point of view
   (`progressrad.cpp:79-90` targets, `191-213` render). Lighting is disabled
   (`grcLightState::SetEnabled(false)`, `:202`); a forced `"radiosity"` shader is used for the
   luminance pass (`progressrad.cpp:330-344`) with additive `grcboAdd`,
   `srcFactor=Zero`, `destFactor=SrcAlpha` (`:331-333`).
4. **Resolve and average the 128x128 image**, weighting each pixel by the modulation mask
   (`progressrad.cpp:224-247`):

   ```cpp
   averageColor.x += weight*color.GetRed()/255.0f;   // same for g,b
   average += weight;
   ...
   average = 1.0f/average;
   averageColor.Multiply(Vector4(average,average,average,1.0f));
   ```

5. **Accumulate** into the direct lightmap and store (`progressrad.cpp:258-279`):

   ```cpp
   Color32 color = GetTexel(pixelsDirect,x,y);
   int red   = Clamp(color.GetRed()   + (int)(averageColor.x*255), 0, 255);
   ...
   SetTexel(pixelsRadiosity,x,y,color);
   ```

   (identical texels inside flat blocks are copied from the block origin, `:119-183`; chart borders
   get `AddSmearedBorder(...,2.0f)` at `:292`.)

### 2.3 Solid-angle modulation mask (`progressrad.cpp:392-456`)

The weight is the projected solid angle of a texel, not a uniform average:

```cpp
float halfWidthTexel   = nearClip*tanf(fov*0.5f);                       // :396
float texelSizeInMeters= halfWidthTexel/(lightmapWidth*0.5f);           // :398
float distInMeters     = Vector2(x-halfWidth,y-halfHeight).Dist(origin)*texelSizeInMeters; // :412
float angle1           = atanf(distInMeters/nearClip);                   // :414
float angle2           = atanf((distInMeters+texelSizeInMeters)/nearClip) - angle1; // :415
float weight           = angle2*cos(angle1);                            // :416
...
newWeight = (weight-minWeight)/(maxWeight-minWeight);                  // :445 (normalize)
```

So `w(x,y) = Δθ · cos θ`, normalized to [0,1] over the 128x128 view. This is the classic
Nusselt-analogue / hemicube form factor weight.

### 2.4 Runtime side: what replaced radiosity

GTA V's runtime indirect is split into:

- **SSAO / HBAO** (`shader_source/Lighting/AO/SSAO.fx`, `HDAO.fx`, `HDAO2.fx`, `renderer/SSAO.cpp`).
- **Ambient lighting** (natural + artificial + directional ambient) in
  `shader_source/Lighting/lighting_common.fxh:406-466`.
- **Reflection probes / IBL** (`lighting_common.fxh:470-505`).

#### SSAO core (`SSAO.fx:478-590`)

```hlsl
// 64 poisson taps path (:528-548)
float3 dir0 = float3(off0*g_projParams.xy*tdepth, tdepth - depth);
float3 norm = normalize(cross(nPos1, nPos0));
len  = length(dir0);
ndot = dot(dir0, norm);
ao += saturate(max(len/depth*5, (len-ndot)/len));     // :544
ao /= 64;                                             // :548

// 4-tap fallback (:557-583)
ao = dot(saturate(max(len/depth*5, (len-ndot)/len)), 0.25);  // :583

float outAO = pow(ao, g_SSAOStrength);                 // :586
```

Parameters (`SSAO.fx:169-179`): `g_projParams` = (sx, sy, dscale, doffset), `gNormalOffset`,
`gOffsetScale0/1`, `g_SSAOStrength` (default `3.0`), `g_CPQSMix_QSFadeIn` (fade in, denominator,
CP normal offset, CP radius), `FallOffAndKernelParam` = (fall-off distance, max half kernel,
normal-weight power, depth-weight power).

#### HBAO (`SSAO.fx:1448-1500`, `1571-1685`)

```hlsl
float falloff = 1.0 - d2 * rcp(R2);            // :1484
falloff = pow(falloff, g_HBAOFalloffExponent); // :1485
ao += falloff * (sinS - sinH);                 // :1486
tanH = tanS; sinH = sinS;                      // horizon update :1489-1490
...
float R = lerp(g_HBAORadius0, g_HBAORadius1, saturate(P.z * g_HBAOInvBlendDistance)); // :1613
float2 ray_radius_uv  = 0.5 * R * g_projParams.xy / P.z;   // :1623
float  ray_radius_pix = ray_radius_uv.x * gScreenSize.x;   // :1624
return pow(ao, cp_strength_mix);                            // :1545
```

Macro names/parameters: `SSAO.fx:200-215` (`g_HBAORadius0/1`, `g_HBAOCPRadius`,
`g_HBAOInvBlendDistance`, `g_HBAOStrength`, `g_HBAOCPStrength`, `g_HBAOMaxPixels`,
`g_HBAOHybridCutoff`, `g_HBAOTangentBias`, `g_HBAOFalloffExponent`, ...).

#### AO application (`postfx.fx:2571-2572`, `3542-3555`)

```hlsl
result.g = skipAO ? 1.0f : saturate((h1tex2D(GBufferTextureSamplerSSAODepth,IN.tex.xy).x + 0.05f));
...
half  SSAOFiltered = seeThroughDataRaw.g;
half3 hiLight = lerp(1.0f - SSAOblured,0.0f,baseNoise*seeThroughHiLightNoise).xxx * seeThroughHiLightIntensity;
```

#### Ambient term (`lighting_common.fxh:406-466`)

```hlsl
const float downMult = max(0.0, (surface.normal.z + ambientDownWrap) * ooOnePlusAmbientDownWrap); // :420
environmentalAmbient += artificialExteriorAmbient(downMult) * (1.0 - material.inInterior);        // :436-438
environmentalAmbient += artificialInteriorAmbient(downMult) * material.inInterior;                // :440-442
naturalDirAmbient   += naturalAmbient(downMult);                                                   // :452
naturalDirAmbient   += gDirectionalAmbientColour.rgb * saturate(dot(directionalAmbientDirection, surface.normal)); // :457-459
return (naturalDirAmbient + environmentalAmbient) * Kd * material.diffuseColor.rgb;               // :465
```

Ambient scales come from the material channels in `lighting.fxh:1382-1416`
(`naturalAmbientScale`/`artificialAmbientScale` from base color r/g, multiplied by dynamic bake).

#### Reflection term (`lighting_common.fxh:470-505`)

```hlsl
reflectedLight = calcReflection(ReflectionSampler, eyeToSurfaceDir, surfaceNormal, material.specularExponent); // :486
reflectedLight *= material.reflectionIntensity*material.reflectionIntensity;   // :489
reflectedLight *= max(material.naturalAmbientScale, material.artificialAmbientScale); // :495
reflectedLight  = lerp(reflectedLight/PI, reflectedLight, saturate(material.specularExponent/563.0f)); // :497-500
return reflectedLight * Kr;                                                   // :504
```

Deferred ambient pass plumbing: `renderer/Deferred/DeferredLighting.cpp:535-540`
(`ambientScaleVolume`, `tiled_ambient`, `ambientLight`), `:729-754` directional-ambient depth/stencil
state, `:1715-1716` `SetAmbientLightingGlobals()`.

---

## 3. RAGE configuration / constants a menu could mirror

### 3.1 Bake-time (offline radiosity)

From `tools_ng/etc/config/generic/sceneBakeSettings.xml`:

| Constant | exterior day | exterior night | interior | Anchor |
|----------|--------------|----------------|----------|--------|
| `quality` | 90.0 | 90.0 | 90.0 | `:4-6` |
| `refine` | 0 | 0 | 0 | `:4-6` |
| `brightness` | 95 | 120 | 100.0 | `:4-6` |
| `contrast` | 100.0 | 100.0 | 100.0 | `:4-6` |
| `midTones` | 0.2 | 0.5 | 0.6 | `:4-6` |
| `physicalScale` | 1500 | 1500 | 1500 | `:4-6` |
| `directFilter` | 0 | 3 | 3 | `:4-6` |
| `filter` | 3 | 5 | 3 | `:4-6` |

Skylight sampling (`sceneBakeSettings.xml:156`): `multiplier="1.0"`, `skyColour="[255, 247, 235]"`,
`coverage="1.0"`, `shadows="true"`, `raysPerSample="20"`, `rayBias="0.005"`, plus an
`skyXform` matrix.

Preset-level knobs (`sceneBakeSettings.xml:9-130`): `useSkyLight`, `useSceneLights`, `useEmissive`,
`indirectOnly`, `vertexColorChannel`, `vertexIllumChannel`, `vertexAlphaChannel`,
`collapseStackSetting`, `blackenColour`, `blackenIllum`, `desaturate`, `qualityDefault`,
`refineDefault`, `directFilterDefault`, `filterDefault`, `brightnessDefault`, `contrastDefault`,
`midTonesDefault`, `physicalScaleDefault`, `exposureType` (`Linear` / `Logarithmic`).

Algorithm constants: `Iterate(16)` (`computeprt.cpp:253`), lexel view `128x128`
(`progressrad.h:46`), horizontal FOV `160` (`progressrad.h:48` / `progressrad.cpp:25`), near
`0.01` / far `1000` (`progressrad.cpp:23-24`).

### 3.2 Runtime AO (what a live menu can mirror today)

| Constant | Value / range | Anchor |
|----------|---------------|--------|
| `SSAOStrength` | default 3.0; slider 0..20 | `SSAO.fx:173`, `SSAO.cpp:1524` |
| MR `m_FallOffRadius` | 0.5 default; slider 0..500 | `SSAO.h:258`, `SSAO.cpp:2293` |
| MR `m_KernelSizePercentage` | 0.8593 default; slider 0..3 (%) | `SSAO.h:260`, `SSAO.cpp:2295` |
| MR `m_NormalWeightPower` | 4 (uploaded as `2*power`) | `SSAO.h:269`, `SSAO.cpp:1976` |
| MR `m_DepthWeightPower` | 2.0 | `SSAO.h:271`, `SSAO.cpp:1976` |
| MR `m_Strength` | 3.0 default; slider 0..20 | `SSAO.h:272`, `SSAO.cpp:2309` |
| CP / QS relative strength | slider 0..5 | `SSAO.cpp:1548-1549` |
| QS radius / CP radius | slider 0..50 | `SSAO.cpp:1552-1553` |
| HBAO angle bias | 32 degrees | `SSAO.cpp:95` |
| HDAO strength / reject / accept radius | sliders 0.01..5 / 0..2 / 0..1 | `SSAO.cpp:3121-3123` |

---

## 4. Our implementation (SkyGFX+ / SA)

Three separate paths, all in `src/render/postfx.cpp`.

### 4.1 Classic `Radiosity` (`postfx.cpp:2558-2814`)

1. **Downsample chain** `filterPasses` times, ping-pong between a full-screen work buffer and the
   front buffer (`:2702-2725`). UVs use `m_RadiosityFilterUCorrection/VCorrection` (`:2703-2706`),
   quad XY shrinks by half each pass (`:2708-2712`).
2. **Highlight extraction / limit** via fixed-function texture stages (`:2737-2748`):
   `D = 2*D - limit` implemented as `D = 2*(D - limit/2)` with
   `limit = intensityLimit*128/255` (`:2739`), `D3DTOP_SUBTRACT` then `D3DTOP_ADD` with CURRENT.
3. **Composite** with `SRCALPHA/INVSRCALPHA`, alpha `intensity/4` (`:2771-2786`).

### 4.2 `Radiosity_shader` (`postfx.cpp:2380-2556`) + `radiosityPS`/`blurPS`

- Full-resolution work buffer (`:2391-2408`).
- **Blur radius**: `params[2] = (1<<filterPasses) * drawW/640.0f` (`:2461-2463`).
- Vertical then horizontal 10-tap box blur via `blurPS` (`:2465-2480`), each followed by
  `RadiosityFlushToFrontBuffer()` (`:2354-2378`) because the camera is swapped.
- **`blurPS`** (`shaders/ps/blurPS.hlsl:18-36`): 5 bilinear taps at `(k-2)*2/9` texel offsets,
  weight `0.2` each, clamped to half-texel (`:26-33`).
- **Composite `radiosityPS`** (`shaders/ps/radiosityPS.hlsl:14-27`):

  ```hlsl
  uv = uv*xform.zw + xform.xy;                          // :19
  float4 c = tex2D(tex, uv);                            // :21
  c = saturate(c*2.0 - float4(1,1,1,1)*limit) * intensity*passes;  // :23
  c.a = 1.0;                                           // :24
  ```

  uploaded as `params = {intensityLimit/255, intensity/255, renderPasses}` (`postfx.cpp:2499-2502`),
  UV rectangle from `filterPasses` and the U/V corrections (`:2504-2525`), drawn with additive
  `ONE/ONE` (`:2528-2531`).

### 4.3 `Radiosity_VCS` trails (`postfx.cpp:1989-2149`)

- Targets `256*trailsResolution x 128*trailsResolution` (`:1899-1900`, rect `:2046-2047`).
- Scaled copy of the camera raster into target2 (`:2061-2063`).
- **Limit pass**: `BLENDOP_REVSUBTRACT`, `SRC=BLENDFACTOR`, `DST=ONE`,
  `BLENDFACTOR = limit/2` (`:2076-2080`) → effectively `D = D - S*(limit/2)`.
- **4 ping-pong iterations** (`:2084-2126`): black-fill target, then 4x4-tap cross blur
  (`uOffsets/vOffsets = {-1,1,0,0,...}` at `:1883-1884`) with additive blending.
- **Composite**: `SRC=BLENDFACTOR`, `DST=ONE`, factor `intensity*4`, drawn twice (`:2130-2141`).

### 4.4 Configuration (ours)

`src/core/main.cpp:4176-4183` (defaults): `vcsTrails=0`, `trailsLimit=80`, `trailsIntensity=38`,
`trailsResolution=1`, `radiosityFilterPasses=2`, `radiosityRenderPasses=1`,
`radiosityIntensity=0x23`; `radiosity` string maps `PS2`/`Shader` at `:4174`; `doRadiosity`
defaults to the game's stream.ini value (`:4166-4167`); `radiosityEnable` defaults to 1 only for
legacy INIs (`:4278`). Menu ranges: `debugmenu_ui.cpp:2195-2197`, `2373-2375`. Preset defaults:
`presets.cpp:216-218`.

Earlier notes: `docs/obsidian/PostEffects/Radiosity.md:7-12` (downsample, `tmp = in*2 - highlightLimit`,
`out += tmp*intensity/2`, PS2 blend not replicable), `:14-36` (INI keys / stream.ini settings).

---

## 5. Term-by-term comparison

Verdicts: **match** = same math/purpose; **partial** = same idea, different math;
**different** = same name, unrelated algorithm; **missing** = RAGE term absent in ours;
**ours-only** = no RAGE counterpart.

| # | Term | RAGE (file:line) | Ours (file:line) | Verdict |
|---|------|------------------|------------------|---------|
| 1 | "Radiosity" itself | offline progressive bake `progressrad.cpp:54-476`, `computeprt.cpp:248-253` | screen-space highlight blur `postfx.cpp:2558-2814`, `2380-2556` | **different** (bake GI vs post blur) |
| 2 | Per-texel form factor / solid-angle weight | `w = Δθ·cosθ`, normalized `progressrad.cpp:392-456` | uniform UV, optional U/V correction `postfx.cpp:2703-2706`, `2504-2525` | **missing** |
| 3 | Hemisphere sampling resolution | 128x128 render per lexel `progressrad.h:46`, FOV 160 `:48` | none (screen-space blur only) | **missing** |
| 4 | Multi-bounce accumulation | 16 progressive iterations `computeprt.cpp:253`, `progressrad.cpp:458-476` | single blur + composite (`:2473-2531`) | **missing** |
| 5 | Indirect accumulation into lightmap | `color += average` `progressrad.cpp:258-279` | additive screen composite `postfx.cpp:2528-2531` | **different** (lightmap vs screen) |
| 6 | Highlight/threshold extraction | none (accumulates full radiance) | `saturate(2c - limit)` `radiosityPS.hlsl:23`, texture-stage `2D-limit` `postfx.cpp:2737-2748` | **ours-only** |
| 7 | Blur kernel | hemisphere average weighted by mask `progressrad.cpp:224-247` | 10-tap box (5 bilinear) `blurPS.hlsl:26-33`; 4-tap cross VCS `postfx.cpp:1883-1884`, `2111-2114` | **partial** (low-pass, no solid angle) |
| 8 | Downsample | none at runtime; bake at lexel res | `filterPasses` halving ping-pong `postfx.cpp:2702-2725` | **ours-only** |
| 9 | Intensity limit | `brightness`/`contrast`/`midTones` tone mapping `sceneBakeSettings.xml:4-6` | `intensityLimit` (timecycle-driven) `postfx.cpp:2499`, `2739` | **partial** (exposure control exists in both) |
| 10 | Intensity | `brightness` + `physicalScale` `sceneBakeSettings.xml:4-6` | `intensity`, `intensity/4` alpha `postfx.cpp:2781-2786`, `radiosityPS.hlsl:23` | **partial** |
| 11 | Composite | baked into lightmap, consumed by megashader ambient `lighting_common.fxh:406-466` | additive `ONE/ONE` `postfx.cpp:2528-2531`; alpha blend `:2772-2773` | **different** |
| 12 | Ambient occlusion | SSAO/HBAO runtime `SSAO.fx:478-590`, `1448-1685` | separate SSAO overhaul (`DrawSSAO_Overhaul`, `postfx.cpp:1113-1114`, `5954-5965`) | **partial** (both have AO, not coupled to radiosity) |
| 13 | Ambient / indirect diffuse | natural+artificial+directional ambient `lighting_common.fxh:406-466` | PBR ambient/IBL in pipeline (outside postfx) | **different pipelines** |
| 14 | Reflection / indirect specular | probe sample + intensity² `lighting_common.fxh:470-505` | PBR env map (outside postfx) | **different pipelines** |
| 15 | VCS trails | none | `postfx.cpp:1989-2149` | **ours-only** |
| 16 | Exposed knobs | bake XML + AO sliders (`§3`) | 3 INI ints + menu (`§4.4`) | **partial** |

Key reading: rows 1-5 are the real radiosity terms, and all of them are **missing or different** in
ours. Rows 6-10 are the parts ours implements (a bloom-like approximation). Row 12 is the only
runtime RAGE term we also have (AO), but the two are not connected.

---

## 6. Ranked port plan (SM3.0 / D3D9 feasibility)

D3D9/SM3.0 constraints: ps_3_0 = 512 arithmetic instruction slots, 16 texture reads, no compute,
no MRT-with-logic, limited loops. All ranks below stay inside that.

| Rank | Port | Why | How (SM3.0/D3D9) | Feasibility |
|------|------|-----|------------------|-------------|
| 1 | **Solid-angle modulation mask** (RAGE `progressrad.cpp:392-456`) applied to our downsample/blur | Cheapest real RAGE math; removes radial over-weighting of our uniform box blur | CPU builds a small 1D weight LUT (e.g. 32x1 texture) once per resize; `blurPS` multiplies each tap by `tex2D(weightLUT, dist)` — one extra texture read, no branch | **High** (pure PS arithmetic) |
| 2 | **Multi-iteration accumulation** (RAGE `Iterate(16)`, `progressrad.cpp:458-476`) | Turns our single blur into a multi-scale glow with configurable falloff like progressive bounces | Loop the existing ping-pong N times (`Radiosity_VCS` already does 4 at `:2084-2126`); scale each iteration by `1/N` or a geometric falloff; read back between passes (already done via `RadiosityFlushToFrontBuffer`) | **High** (mechanism exists) |
| 3 | **RAGE-style bake parameter model** (`sceneBakeSettings.xml:4-6`: brightness/contrast/midTones/physicalScale/filter/quality) | Gives users a familiar tuning surface instead of 3 opaque ints | Map: `brightness→intensity`, `contrast→threshold slope` (currently hard-coded `2.0` in `radiosityPS.hlsl:23`), `midTones→gamma` before threshold, `physicalScale→blur radius`, `filter/quality→filterPasses`. All are c0/c1 uniforms | **High** (uniform plumbing only) |
| 4 | **SSAO-modulated radiosity composite** (RAGE runtime coupling, `postfx.fx:2571-2572`, `SSAO.fx:586`) | Suppresses indirect glow in occluded crevices, the main visual weakness of a pure bloom radiosity | Bind our SSAO result as an extra sampler while compositing (`radiosityPS` s1); `c *= lerp(1, ao, strength)`. Our SSAO runs before `ColourFilter_switch` (`postfx.cpp:5954-5965`), radiosity after → ordering already correct | **High** (both buffers exist) |
| 5 | **Hemispheric / normal-directed radiosity** (RAGE ambient model `lighting_common.fxh:406-466`) | Makes the glow directional (sky vs ground) instead of omni-directional | Sample the blurred radiosity buffer with a normal-derived UV offset (normal buffer available, `s4` in AGENTS.md layout); tint top/bottom with `naturalAmbient`/`artificialAmbient` colours | **Medium** (needs normal buffer in postfx + extra taps) |
| 6 | **One-bounce screen-space GI** (approximates RAGE bake's average) | Real indirect light instead of bloom | Quarter-res ray march in depth/normal space, 8-16 steps, temporal reprojection; reuse the existing SSAO temporal ping-pong rasters (`SSAO_Temporal`, `postfx.cpp:5963`) | **Medium-low** (SM3.0 can do it; noisy, needs temporal, costs fill) |
| 7 | **True per-texel hemisphere bake** (RAGE `progressrad.cpp:54-300`) | Exact parity | Render 128x128 cubemap-ish views per texel on CPU/GPU offline; not a frame effect | **None for runtime**; only as an offline tool |

Not portable at all: RAGE's lexel-view render target (32-bit float + depth per texel, 16 iterations)
and its DXT5 lightmap reload/save cycle (`geom.cpp:399-416`). That is a bake pipeline; D3D9/SM3.0
has neither the precision nor the persistence for it.

### Recommended minimal patch set

1. Add weight LUT + `blurPS` weighting (rank 1).
2. Add `radiosityIterations` reusing the VCS ping-pong loop (rank 2).
3. Expose brightness/contrast/midTones/physicalScale uniforms (rank 3).
4. Modulate `radiosityPS` by the SSAO buffer (rank 4).

That keeps our three existing paths intact while importing the parts of RAGE's radiosity model that
actually transfer: *solid-angle weighting, iterative accumulation, and a bake-style control model*.

---

## 7. Runtime analogues: what plays radiosity's role in GTA V / IV / CE5

The bake above is offline. For a framebuffer effect, the relevant references are the bloom/indirect
chains below. All anchors are in the source sets named in the task.

### 7.1 GTA V bloom pyramid (the real SA-radiosity analogue)

Same effect family as SA radiosity: highlight extract -> multi-scale low-pass -> additive composite.

**Threshold / bright pass** - `game/shader_source/PostFX/postfx.fx:1618-1649` `CalculateBloom()`:

```hlsl
// 3x3 box prefilter, 9 taps at 1/9
bloomSample += tex2DOffset(texSampler, tc, float2(i, j)).rgb * (1.0f/9.0f);   // :1622-1628
const half3 linearColour = unpackedColor * pow2Exposure * ooWhitePoint;      // :1634
half intensity = max(1e-9, dot(linearColour, float3(1/3,1/3,1/3)));          // :1636
half mult = saturate((intensity - BloomThreshold) * BloomThresholdOOMaxMinusMin); // :1639
half bloom = intensity * mult;                                               // :1640
return max(unpackedColor, 0.0f) * (bloom / intensity);                       // :1648
```

So it is an exposure-adaptive soft threshold on luma, with a NaN/Inf guard (`:1643-1648`).

**Buffer sizes** - `game/renderer/PostProcessFX.cpp:909-920` (declarations), `:2419-2467`
(`CreateRenderTarget` calls):

| Target | Size | Anchor |
|--------|------|--------|
| `BloomBuffer`, `BloomBufferUnfiltered` | `iWidth/2 x iHeight/2` | `:2419`, `:2425` |
| `BloomBufferHalf0/1` | `iWidth/2 x iHeight/2` | `:2431-2440` |
| `BloomBufferQuarterX`/`Quarter0/1` | `iWidth/4 x iHeight/4` | `:2444-2458` |
| `BloomBufferEighth0/1` | `iWidth/8 x iHeight/8` | `:2459-2466` |
| `BloomBufferSixteenth0/1` | `iWidth/16 x iHeight/16` | `:2460-2467` |

Ten HDR targets (5 levels x ping-pong) plus the composite target - vs one full-size work buffer in
our shader radiosity.

**Blur passes** - `BlurBloomBuffer`, `PostProcessFX.cpp:6056-6114`:

1. downsample scene -> 1/2 (`PS_DownSampleBloom` is a plain bilinear fetch, `postfx.fx:3653-3656`);
2. `RunGaussianBlur9x9` at 1/2, `numBlurPasses2x = 1`;
3. downsample -> 1/4, blur `numBlurPasses4x = 1`;
4. downsample -> 1/8, blur `numBlurPasses8x = 2`;
5. downsample -> 1/16, blur `numBlurPasses16x = 2`;
6. upsample-composite 1/16 -> 1/8 (x0.5), 1/8 -> 1/4 (x0.5), 1/4 -> 1/2 (x1.0)
   (`g_bloomLargeBlurBlendMult=0.5`, `g_bloomMedBlurBlendMult=0.5`, `g_bloomSmallBlurBlendMult=1.0`,
   `:434-436`, applied `:6090-6104`);
7. blur 1/2 again (`:6106-6107`);
8. composite 1/2 -> destination (`:6109-6110`).

`RunGaussianBlur9x9` (`:5967-5981`) is 2 draws per pass (H then V) with `BloomTexelSize` set from the
target size (`:5972-5973`).

**Kernel** - `postfx.fx:3955-3985` `PS_GaussBlur9x9_H/V`:

```hlsl
const float offsets[3] = { 0.0f, 1.38462f, 3.23077f };
const half  weights[3] = { 0.22703f, 0.31622f, 0.07027f };   // sums to 1.0
col  = tex2D(HDRSampler, uv) * weights[0];
col += tex2D(HDRSampler, uv + offsets[i] * BloomTexelSize.xy) * weights[i];  // + mirrored
```

7 taps/axis (9x9 Gaussian collapsed with bilinear taps). A **depth-aware bilateral** variant exists at
`postfx.fx:3819-3891` (`exp(-10*|d-d0|/d0)`), and a cheap 5-tap blur at `:3514-3528`.

**Composite** - `postfx.fx:3987-3993`: `col = h3tex2D(HDRSampler, uv) * BloomCompositeMultiplier`,
added to the HDR frame. Min/max pyramid taps for lens artefacts are separate (`:1704-1746`).

### 7.2 RAGE GI SH sample (`rage_gi_*`)

These live in `rage/base/src/shaders/` with sample projects `rage/base/samples/sample_rmcore/sample_gi_2010.vcxproj`
and `sample_gi_2012.vcxproj` - demo content, not a shipping GTA V pass, but the only true
irradiance/radiosity-style runtime code in the source set.

Volume and layout defaults - `rage/base/src/shaderlib/rage_gi.fxh:22-33`:

```hlsl
float samplesWidth = 2;  float samplesHeight = 2;  float samplesDepth = 2;  // probes
float cubeSize = 64;  float cubesWide = 3;  float cubesHigh = 4;  float numCubeFaces = 6;
float texWidth = 1152;  float texHeight = 256;                              // flattened cube atlas
float3 bbMin = {-100.000000, -50.500000, 0.000000};
float3 bbMax = {0.500000, 50.500000, 101.000000};
```

World position -> probe index: `giConvertFromPositionToSample()` `:98-119`; SH coefficient texture
coordinate: `giConvertFromPosToSHTex()` `:234-244` (2D atlas, z slices stacked in v - no 3D texture).

Indirect irradiance - `rage/base/src/shaders/rage_gi_sphere.fx:160-222`:

```hlsl
float3 sPos = giConvertFromPositionToSample(pos);          // :166
// z trilinear: fetch SH at floor/ceil z and lerp by frac(sPos.z)   :168-207
float4 sh = texCUBE(SH_Cube_Sampler, normalize(-norm));     // :211-212 SH transfer
indirect.r += dot(cr, sh);  indirect.g += dot(cg, sh);  indirect.b += dot(cb, sh);  // :216-218
```

How it feeds lighting - `rage_gi_diffuse.fx`:

```hlsl
float3 indirect = GetLightingIndirect(N, IN.position) * giFactor;            // :278
float3 direct   = NdotL * atten * lightColor.rgb + headlight;                 // :288-294
lighting.rgb = ((indirect + direct + emissive) * tex1.xyz + specular) * IN.diffuse.xyz;  // :314
```

SH projection of each probe cubemap - `rage_gi_sh_conversion.fx:117-151`: for 6 faces x 8x8 taps,
`c0 += l.r * ya; c1 += l.g * ya; c2 += l.b * ya;` then `* (1/(cubeSize*cubeSize)))` at `:146-151`
(`ya` = 4 SH basis coefficients per channel from the SH atlas).

This is the "full" GI answer and it is a forward-shading irradiance volume, not a post blur.

### 7.3 What GTA V actually does at runtime (ambient, no bounce)

- Deferred ambient - `Lighting/deferred_ambient.fx:76-112`:
  `ambient = (intEnvironmentalAmbient) * Kd * diffuseColor * artificialAmbientScale` (`:93-94`),
  with portal distance/normal attenuation (`:97-110`). No inter-surface light transport.
- Baked per-instance AO modulates ambient in the megashader:
  `Megashader/megashader.fxh:2053` (`float batchAo : COLOR3`), `:2670`
  (`OUT.batchAo = inst.inst.ao_pad3.x`), `:4378`
  (`surfaceStandardLightingProperties.naturalAmbientScale = IN.batchAo`).
- So GTA V's "indirect" = timecycle ambient x baked AO + probes. Nothing accumulates light from
  bright surfaces (that is the part SA's PS2 radiosity fakes with a blur).

### 7.4 GTA IV (`E:/SDKs/GTAIV.EFLC.FusionShaders`)

- **No radiosity**: `rg -i radiosity` over the whole repo = 0 hits. The `rad` hits in
  `deferred_lightingPS*.asm` are `gDeferredLightRadius` / `gDeferredLightInvSqrRadius`
  (e.g. `deferred_lightingPS15.asm:17,36`), i.e. a point-light radius, not radiosity.
- **Bloom** is the only SA-radiosity-like effect: `snippets/Bloom.asm:18-62` is a ps_3_0 single-pass
  7-tap cross:

  ```hlsl
  def c0, 0.9, 0.8, 0.7, 0.172413796        // 1/5.8
  texld r0, v0, s0                          // center
  // for each of 6 neighbours: r3 = texld; r3 = max(r3 - r0, 0); r4 += r3 * {0.9,0.8,0.7}
  mad oC0.xyz, r4, c0.w, r0                 // center + (1/5.8) * sum
  ```

  So it is a bright-edge extract (`max(neighbour - center, 0)`) with a 3x3 cross kernel, not a
  threshold + pyramid. `rage_postfxPS*` passes (`PS11-18`, `PS23-26`, `PS28`) apply the
  `BloomSampler` in the final composite - single-level, full-res.
- Our own IV mode already records this: `src/render/iv_mode.cpp:10,19` -
  "No radiosity (GTA IV doesn't use it)", `radiosity = None`.

### 7.5 CRYENGINE 5 (`E:/SDKs/CRYENGINE-5`)

- `Code/CryEngine/RenderDll/Common/Shaders/Shader.h:968`:
  `#define SHPF_RADIOSITY 0x800` - a shader flag, i.e. CE treats radiosity as a shader/material
  feature, not a post pass.
- `Code/CryEngine/RenderDll/Common/Textures/Texture.h:974-976`:
  `// Cube maps average colors (used for RT radiosity)` followed by `int m_nFrameCreated[6];`
  `ColorF m_EnvColors[6];` - real-time radiosity from the average colour of each cubemap face
  (an ambient/IBL term, not a blur pyramid). `m_EnvColors` has no other reference in this source
  drop, so the consumer lives outside the shipped RenderDll source.
- CE's actual dynamic GI is SVO GI and LPV SH propagation, both compute/SM5-class - see
  `docs/reports/cryengine-lighting.md:99-116` (GI modes), `:266` (comparison), `:343`
  ("Not viable on SM3.0 at playable cost").

### 7.6 GTA V vs IV vs SA at a glance

| Aspect | GTA SA (PS2 radiosity, ours) | GTA IV (FusionShaders) | GTA V |
|--------|-----------------------------|------------------------|-------|
| Named radiosity | Yes - screen effect (`Radiosity_shader`, `postfx.cpp:2381-2556`) | No | No runtime pass; offline PRT bake only (`§1-2`) |
| Runtime analogue | Downsample + `2c-limit` + blur + additive | 7-tap cross bright-edge bloom (`Bloom.asm:18-62`) | 4-level bloom pyramid + 9x9 Gaussian (`PostProcessFX.cpp:6056-6114`) |
| Levels | `filterPasses` halvings (default 2) | 1 | 4 (1/2 .. 1/16) |
| Threshold | `saturate(c*2 - limit)` from timecycle (`radiosityPS.hlsl:23`) | `max(nb - center, 0)` per tap | exposure-adaptive luma soft knee (`postfx.fx:1634-1640`) |
| Blur | 10-tap box, separable (5 bilinear taps, `blurPS.hlsl:18-36`) | 7-tap cross | 9x9 Gaussian separable per level, optional bilateral (`postfx.fx:3819-3891`, `3955-3985`) |
| Composite | ONE/ONE additive (`postfx.cpp:2528-2531`) | additive in postfx asm | additive `HDR * BloomCompositeMultiplier` (`postfx.fx:3987-3993`) |
| Feeds lighting | No - final-frame effect | No | Bloom no; GI SH sample yes (`rage_gi_diffuse.fx:278,314`) |
| True GI in source | No | No | Only the `rage_gi_*` sample |

---

## 8. Final ranked variants (cheap / medium / full) with slot estimates

This is the runtime-screen-effect ranking that complements the bake-math ranking in §6. Slot counts
are IDR shader IDs from `resources/resource.h`; 275/276 are reserved by the W7 lineage, 277 is the
mirror composite, so new IDs should start at **278**.

| Rank | Variant | Class | What it does | Reuses | New IDR slots | RTs / samplers | Draws (passes) | ps_3_0 estimate |
|------|---------|-------|--------------|--------|---------------|----------------|----------------|-----------------|
| 1 | **Half-res SA radiosity** | cheap | Move the existing `Radiosity_shader` work buffer to 1/2 res, 2-pass 5-tap blur, same `2c-limit` composite | `IDR_RADIOSITYPS` 163, `IDR_BLURPS` 162 | **0** | 1 x 1/2 RT (960x540x4 ~ 2 MB; today 1 full 2048^2 ~ 16 MB), 1 sampler | 4 (extract, blur H, blur V, composite) | extract ~8, blur ~12 each, composite ~8 |
| 2 | **Two-level V-style pyramid** | medium | `main_extract_sa` = SA `2c-limit` + 2x2 box, downsample+9x9 Gaussian at 1/2 and 1/4, tent upsample, additive composite | existing `BloomPyramid.hlsl` entries + `g_fxBloomTex` | **1** (278, new `main_extract_sa`) | 2 mip RTs (reuse the bloom allocation), 1 sampler | 7 | extract ~14, reuse down/up/composite (~8-16) |
| 3 | **IV-authentic cross bloom** | cheap-medium | Faithful 7-tap cross bright-edge bloom, single level, full or half res | new PS only | **1** (278) | 1 RT, 1 sampler | 1-2 | ~26 ALU + 7 tex |
| 4 | **Four-level V-style pyramid + bilateral** | medium-full | Full GTA V shape: 1/2..1/16, 9x9 Gaussian (1/1/2/2), weighted upsample (0.5/0.5/1.0), depth-aware bilateral on the 1/2 level | `BloomPyramid.hlsl` + `SSAO_BilateralBlur.hlsl` pattern | **2** (278 bilateral H/V, or 278-279) | 8 mip RTs + depth (INTZ already exists), 3 samplers | 13-14 | Gaussian ~15/axis; bilateral ~40-50 with depth fetch |
| 5 | **SH irradiance-volume GI** | full | RAGE-sample style: probe cubemap -> SH atlas -> per-pixel SH lookup in megashader/postfx | `rage_gi_sh_conversion.fx` math | **3** (SH conversion, SH lookup, composite/debug) | SH atlas 1152x256 RGBA8 (~1.1 MB) + probe cube + capture RTs | bake + 1 full-screen lookup | lookup ~30 (3 SH tex + cube tex + 3 dots); conversion 6x64 taps - bake only |

Recommendation: **1 -> 2 -> 4** (cheap half-res first, then the two-level pyramid, then the four-level
bilateral), with **3** only if IV-authentic bloom is wanted and **5** not recommended - it is a forward
irradiance volume that needs probe capture and 3D-ish lookup; it buys little over the existing
ambient/IBL path for a post-FX stack and is the least ps_3_0-friendly.

Hard constraint for all of them: keep the existing camera-swap fence, raw geometry state save/restore
and `UpdateFrontBuffer`/`RadiosityFlushToFrontBuffer` ordering (`postfx.cpp:2429-2555`); the 2048^2
padded front buffer means all UV rectangles must be derived from the trusted `GetScreenSize()` cache,
not from live camera-raster reads.
