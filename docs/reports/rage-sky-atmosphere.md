# RAGE sky / atmosphere - port notes and comparison

Lane: RGV6 (RAGE redo). Deliverable: this report only. No `src/` edits.
Scope: GTA V sky/cloud shaders vs our dynamic-sky IBL capture.

---

## 1. RAGE model summary

### 1.1 Source files (all present on disk)

| Source | Role |
|--------|------|
| `.../shader_source/Sky/sky_system.fx` (1632 lines) | Sky dome PS/VS, sun, moon, stars, clouds, perlin noise, sky plane |
| `.../shader_source/Sky/Clouds/Clouds.fxh` + 9 `.fx` | Volumetric cloud meshes (density/normal maps, scattering, env-map capture) |
| `.../shader_source/PostFX/postfx.fx` | **No sky pass.** Only `#define FOG_SKY` (:8) and sky-tile depth skips (:1308-1330, :1589-1593) |
| `.../game/vfx/sky/Sky.cpp` (975), `SkySettings.cpp` (618), `Sky.h`, `SkySettings.h` | CPU side: shader constants, render modes, cube-reflection capture, cloud-shadow API |
| `.../game/timecycle/TimeCycle.cpp` `GetSkySettings` (:4379-4475) | ~60 `TCVAR_SKY_*` artist knobs per keyframe |
| `.../rage/base/src/shaderlib/rage_skylight.fxh` (30) | Hemisphere sky fill for world shading |

**Key truth: RAGE's sky is not an analytic Rayleigh/Mie atmosphere.** There is no
Rayleigh integral and no Rayleigh/Beta coefficients anywhere in these files - the
only "Rayleigh" mention is a comment in `Clouds.fxh:531`. The sky is a
5-colour parametric gradient driven by timecycle keyframes, plus one Mie
(Cornette-Shanks-shaped) sun lobe, plus texture-based cloud layers. The physics
look is authored into the timecycle colours.

### 1.2 Dome and sky gradient - `calcAtmosphereColor` (sky_system.fx:556-583)

- View direction is 3D: `viewDir = normalize(worldPos - half3(camPos.xy, horizonLevel))`
  (:770-773) - camera pinned to the horizon so the sun does not slide up/down the dome.
- `azimuthBlend = sqrt(-viewDir.x*0.5 + 0.5)` (:560) - east/west axis, 0..1.
- `zenithBlend = abs(viewDir.z)` (:561) - vertical, 0 at horizon, 1 at zenith.
- Azimuth colour is a piecewise lerp east -> transition -> west around
  `azimuthTransitionPosition` (:564-566).
- Zenith transition colour is blended east/west, then the azimuth colour is
  blended toward it (:569-570).
- Two-stage vertical blend: below `zenithTransitionPosition` lerp azimuth ->
  transition, above it lerp transition -> zenith; `oneMinusZenithBlendStart`
  rescales the top band (:573-580).
- Result is multiplied by `hdrIntensity` (:777), default **7.0** (SkySettings.cpp:79).

So: 5 authored colours (`azimuthEast`, `azimuthWest`, `azimuthTransition`,
`zenithTransition`, `zenith`) + 4 shape constants. Everything (sunset orange,
blue zenith, grey overcast) is timecycle data.

### 1.3 Sun - Mie phase and non-additive composition

`calcSunData` (sky_system.fx:537-551):

```
cosTheta = dot(viewDir, -sunDirection)
phase    = (1 + cosTheta^2) / (miePhaseSqrPlusOne - miePhaseTimesTwo*cosTheta)^1.5
           * mieConstantTimesScatter
sunCol   = sunColorHdr * saturate(phase) * mieIntensityMult
invAlpha = saturate(1 - phase)          // sky darkening, not alpha
```

The constants are packed on the CPU (SkySettings.cpp:406-412):

```
g      = -0.49 - miePhase/2
sunConstants = { 2g,  g^2+1,  (mieScatter/1000) * 1.5*(1-g^2)/(2+g^2),  mieIntensityMult }
```

i.e. the Cornette-Shanks phase `(1+cos^2)/(1+g^2-2g*cos)^1.5` times the
Henyey-Greenstein normalisation `phaseK = 3(1-g^2)/(2(2+g^2))` (same formula
documented in `Clouds.fxh:524-546`). `g` is negative (forward-scatter toward
the sun), magnitude driven by `TCVAR_SKY_SUN_MIEPHASE`.

Composition is **non-additive** (sky_system.fx:874-877):

```
skyColor  = sky * invAlpha      // sky desaturates/darkens where the Mie lobe is bright
skyColor += sunCol
```

The sun **disc** is separate geometry: billboard VS (:1273-1292), fog-blended
`sunDiscColorHdr` PS (:1338-1343), drawn with `DESTALPHA/INVDESTALPHA` (:1385-1387).

### 1.4 Moon - fake sphere, phase, lunar dimming

- Billboard geometry (:1114-1134), moon texture.
- PS (:1187-1209): texcoords are re-mapped to a fake sphere normal
  (`normal = (x, sqrt(1 - x^2 - y^2), y)`), lit with `dot(normal, normalize(lunarCycle))`
  (:1200-1201), colour = `moonTex * moonColor * light * moonIntensity`, then
  `* moonTex.a * IN.worldPos.w` (:1206) where `worldPos.w = (1-fog) * zenithBlend`
  (:1165-1171).
- Scatter halo around the moon dims with phase: `moonScatterIntensity * (lunarCycle.y*0.5 + 0.5)`
  (:658, :677).
- Stars are hidden inside the moon disc: `moonDisk = step(0.00054475, 1 - moonAngle)` (:919).

### 1.5 Clouds - two layers + detail overlays (sky_system.fx:587-633, 688-730)

- Textures: procedural perlin RT (3 channels), high-detail noise, small-cloud
  noise, dither, starfield, moon (:207-277).
- Perlin RT is a 3-octave noise (`calculateCloudNoise`, :709-730): each octave
  uses a different channel of the same sample, `p *= noiseFrequency`, `amp *= 0.5`,
  result `/1.75`; `ps_perlin_main` (:1452-1465) outputs thresholded and raw
  versions.
- Base: `cloudBase = (offsetPerlin.x + detailOverall*const) * cloudBaseStrength * perlin.x` (:592-594).
- Density is **two channels** - x = large clouds, y = small clouds (:600-608):
  `cloud = (perlin.x,0) + detailAmt`; `density = saturate(mult*cloud - bias)`;
  `amount = density^2`.
- Horizon fade: `saturate(viewDir.z*5 - cloudFadeOut)` (:611).
- Colour: squared base/mid/shadow colours (pre-squared on CPU,
  SkySettings.cpp:125-126), `color = cloudBase*(shadowAmount*shadowDelta + baseMinusMid) + midColour` (:626-627).
- `dimming = amount.x + amount.y*0.3*(1-amount.x)` (:628) - the cloud occlusion
  term that later dims the sun/moon scatter.
- Composite: small clouds first, then large (`lerp` :883-884), both HDR-tinted.
- Clouds are offset away from the sun with a spherical warp in the VS (:786-789).
- Cloud **hats** (high layer) are animated separately (`m_cloudHatSpeed`,
  Sky.cpp:298-300, sky_system.fx:176-179).

### 1.6 Sun/moon scatter through clouds (sky_system.fx:637-683)

```
influenceRange = 1 - saturate((1 - cosTheta) / radius * 100)
dimming = influenceRange * cloud.dimming * saturate(1 - cloud.noise)
dimming *= dimming; dimming *= dimming;        // ^4 falloff
dimming *= scatterIntensity (moon: * (lunarCycle.y*0.5+0.5))
color = sunColor*dimming + moonColor*dimming
```

A tight, cloud-gated halo around the sun/moon - not a physical in-scatter integral,
but it is coupled to cloud coverage (the missing link in ours).

### 1.7 Stars, fog, sky plane

- Stars: `saturate(starTex*2 - 0.1) * starfieldIntensity * moonDisk * (1 - cloud.dimming)` (:916-922).
- Fog: `fogData = CalcFogDataNoHaze(worldPos - camPos)` (:766); final
  `sky = lerp(sky, fog, fog.a)` (:932).
- Sky plane technique (:1538-1596): a below-horizon plane coloured
  `skyPlaneColor^2 * alpha`, fogged by camera height, blended to fog.
- Dithering: `sky += dither * kDitherScale` (:935), `kDitherScale = 0.0001`
  (0.0002 on Xenon) (:42-46) - explicit banding control.
- Output is packed HDR (`PackHdr`) with alpha = `saturate(zenithBlend - cloudAmount)`
  (:938).

### 1.7b HDR, resolution, geometry

- Full-resolution dome geometry, HDR output, `hdrIntensity` 7.0.
- Separate techniques for normal / water reflection / mirror / cube reflection
  (Sky.cpp:244-259); cube reflection uses `hdrMult = m_reflectionHdrIntensityMult`
  (SkySettings.cpp:257).

### 1.8 How sky feeds IBL / ambient in the RAGE renderer

- **IBL / env probes**: `CSky::Render(RM_CUBE_REFLECTION)` draws the sky into the
  cubemap with the reflection HDR multiplier (Sky.cpp:249-251, :384-720;
  SkySettings.cpp:257). Water/mirror modes are separate reflected variants.
- **Ambient**: `rage_skylight.fxh:13-28` - `SkyLightCalculateFillLights` is a
  hemisphere fill from three colour basis vectors `skyLight_LightRed/Green/Blue`,
  weighted by `saturate(normal.y * scale + bias)` (sky up, ground down) times
  `AO` and `bounceIntensity`. It is a first-order representation of the sky+ground
  radiance, not a sample of the sky texture.
- **Cloud shadows**: `CSky::GetCloudShaderConstants` (Sky.cpp:890-899) and
  `GetHighDetailNoiseTexture` (:861) hand the world shaders the cloud detail
  constants and the large/small cloud amounts for cloud shadows.
- **Lighting**: `GetSunColor` (Sky.h:94), `GetSunDirection/Position` (:83-90),
  `GetMoonPhaseIntensity` (:91).
- Ambient/light colours themselves come from timecycle + the lighting globals
  (`gDirectionalAmbientColour`, `gLightNaturalAmbient*`), not from the sky PS.

---

## 2. Our implementation today

- **Visible sky is still vanilla GTA SA** (`CClouds::RenderSkyPolys`, envmap.cpp:1008, :1442).
  `DynamicSky` is an off-screen **IBL capture only**.
- `shaders/ps/DynamicSky.hlsl` (211 lines) - fullscreen PS into `g_iblTex`:
  - screen-space vertical gradient `lerp(horizon, zenith, saturate(uv.y^2*1.5))` (:122-127);
  - sun glow/disc from **projected 2D** `sunDir.xy` with `exp(-d*6)` and a smoothstep disc (:133-141);
  - moon disc from `moonDir.xy`, brightness `* abs(phase-0.5)` (:143-148);
  - hash-cell stars, dimmed only by `1 - sunBright` (:150-158);
  - clouds: 8 procedural clumps + 2-octave FBM (:160-175), lit by a noise normal (:181-198);
  - output `float4(skyColor, cloudShadow)` (:200-210).
- `src/render/postfx.cpp:7086-7255` `RenderIBLBuffer`: quarter-res `w/4 x h/4`
  (:7052-7054, :7125-7128), **A8R8G8B8 LDR** target (:7074), constants
  c1-c8 uploaded from timecycle (:7144-7219), fullscreen draw (:7237-7241).
- `src/render/pipelinecommon.cpp:1283-1302` `pipeEnsureIBLBuffer` - once-per-frame gate.
- Consumers bind `g_iblTex` raw on s3: `vehiclePipe.cpp:3887-3888` (c3) and
  `buildingPipe.cpp:2435-2438`; `VehiclePBR_Modern.hlsl:25` samples it,
  by **elevation only** (`SkyElevation = N.z*0.5+0.5`, :155-164), as specular
  fallback (:528-540) and as a multiplicative hemisphere tint
  (`SkyHemisphereTint`, :194-207, used :484-485, :557, :935).
- Ambient chain: `pipelinecommon.cpp:241-315` - timecycle ambient * lightsMult *
  0.85, zero guard, `ClampAmbientToSky` (:157-206) using skyTop/skyBot luminance,
  optional floors.
- `shaders/ps/IBL_SkyCloud.hlsl` is **dead**: it has no resource ID and is not
  embedded (only `IDR_DYNAMICSKY` exists, resource.h:59). It is superseded by
  `DynamicSky.hlsl`.

---

## 3. Term-by-term comparison

| Term | RAGE | Ours | Verdict |
|------|------|------|---------|
| Gradient basis | 3D view dir, camera at horizon (sky_system.fx:770-783) | screen-space `uv.y` (DynamicSky.hlsl:123-127) | **worse** - no camera-relative consistency; a rotated view changes nothing but the sun smear |
| Azimuth variation | east/west/transition colours (:564-570) | none | **missing** |
| Zenith band model | transition position + east/west blends + top-band rescale (:569-580) | 2-colour lerp | **worse** |
| Parameter surface | ~60 timecycle `TCVAR_SKY_*` knobs (TimeCycle.cpp:4379-4475) | skyTop/skyBot, cloudAlpha, lowClouds, fogStart, spriteBrightness + sun dir | **worse** (SA timecycle is the ceiling) |
| Sun phase | analytic CS/HG Mie, `g` from timecycle (sky_system.fx:537-551; SkySettings.cpp:406-412) | screen-space `exp(-d*6)` glow + smoothstep disc (:133-141) | **worse** - no physical angular lobe, no sun-colour dependence |
| Non-additive sun | sky `*= saturate(1-phase)` (:874-877) | additive | **missing** |
| Sun disc | separate HDR billboard, fog-blended (:1273-1343) | analytic 2D disc | **different** - ours is cheaper, no fog on disc |
| Moon | textured fake sphere, phase-lit, lunar dimming (:1187-1209, :658) | 2D disc, `abs(phase-0.5)` dim (:143-148) | **worse** |
| Stars | starfield texture, occluded by clouds and moon (:916-922) | hash cells, night factor only (:150-158) | **worse** |
| Cloud layers | large + small + hats, perlin + detail overlays (:587-633) | clump field + FBM, one tint (:160-179) | **worse** (less art control; ours cheaper) |
| Cloud shadow colour | base/mid/shadow squared colours (:626-627) | none | **missing** |
| Cloud -> sun/moon scatter | `dimming^4` halo, cloud-gated (:637-683) | none | **missing** |
| Cloud horizon fade | `viewDir.z*5 - fadeOut` (:611) | none (haze only) | **missing** |
| Cloud sun-offset warp | spherical warp (:786-789) | none | **missing** |
| Dithering | yes (:935, :42-46) | none | **missing** |
| HDR | HDR pack, `hdrIntensity` 7.0 (:777) | LDR A8R8G8B8 (postfx.cpp:7074) | **worse** - banding/clipping |
| Resolution | full-res dome | quarter-res capture | **worse** |
| Fog / sky plane | fog blend + separate sky plane (:932, :1538-1596) | horizon fog lerp (:130-131) | **worse** |
| Alpha output | dome coverage (:938) | cloudShadow alpha - no consumer reads it (all sample `.rgb`) | **dead term** |
| IBL feed | HDR cube-reflection capture + env probes (Sky.cpp:249-251) | single perspective quarter-res capture, sampled by elevation only | **worse** |
| Ambient feed | hemisphere skylight + cloud shadows (rage_skylight.fxh:13-28; Sky.cpp:890-899) | timecycle ambient clamped to skyTop/skyBot luminance (pipelinecommon.cpp:157-206) | **simpler, coherent** |
| Cost | full dome + cloud meshes + perlin RT | one quarter-res PS | **ours better** |

---

## 4. Ranked ports (impact per effort)

1. **Mie sun lobe + non-additive sky** - Effort **S** - `shaders/ps/DynamicSky.hlsl`.
   Compute `cosTheta = dot(viewDir, -sunDir)` (sunDir is already c3), phase
   `(1+cos^2)/(1+g^2-2g cos)^1.5 * phaseK`, `sky *= saturate(1-phase)`, add
   `sunColorHdr * saturate(phase)`. Kills the flat radial glow and gives the
   bright halo / dark rim GTA V has. `g` can be a constant (-0.75) or a new c9 knob.
2. **View-direction based gradient** - Effort **M** - `shaders/ps/DynamicSky.hlsl`.
   Reconstruct a normalized world direction per pixel (camera basis in spare
   constants c9+, or a VS passing the view ray) and use `zenithBlend = abs(dir.z)`,
   `azimuthBlend = sqrt(-dir.x*0.5+0.5)` exactly as sky_system.fx:556-583. Fixes
   the screen-space capture being view-dependent and the sun disc smearing.
3. **HDR IBL target + dithering** - Effort **S** - `src/render/postfx.cpp:7074`
   (`A16B16G16R16F` with A8R8G8B8 fallback, the file already has
   `s_fxFloatRT`/fallback code at :3983-4068) and a dither add in
   `DynamicSky.hlsl` before output. Removes the 8-bit banding that any smooth
   gradient port will expose.
4. **Cloud shadow colour + cloud dimming -> sun/moon scatter** - Effort **M** -
   `shaders/ps/DynamicSky.hlsl`. Two-layer density (large/small), squared
   base/mid/shadow colours, `dimming` term feeding the sun halo, horizon fade by
   `dir.z`. This is the single biggest visual gap after the sun.
5. **Moon phase + star occlusion** - Effort **S** - `shaders/ps/DynamicSky.hlsl`.
   Modulate moon by a phase term and lunar dimming; gate stars by cloud dimming
   and by the moon disc, not by sun brightness alone.
6. **Sky-driven ambient** - Effort **M** - `src/render/pipelinecommon.cpp`
   (`ClampAmbientToSky` :157-206). Use the captured sky's mean luminance (or a
   small mip of `g_iblTex`) as the ceiling instead of only skyTop/skyBot; keeps
   the night law but derives it from what is actually drawn.
7. **Sky plane / horizon fog fade** - Effort **S** - `shaders/ps/DynamicSky.hlsl`.
   Fade the gradient into fog below the horizon line (currently a single lerp).
8. **Azimuth east/west transition colours** - Effort **M** -
   `shaders/ps/DynamicSky.hlsl` + upload in `src/render/postfx.cpp:7144-7219`.
   SA has no such timecycle fields, so this needs new INI colours; only worth it
   after 1-3.

---

## 5. What NOT to port (SM3.0 / D3D9 / platform constraints)

- **Instanced-cubemap GS path** (`sky_cubemap`, sky_system.fx:1034-1110):
  geometry shaders and texture arrays do not exist in D3D9 SM3.0.
- **Per-cloud tangent-space normal maps + 4 dynamic lights per cloud**
  (`Clouds.fxh:355-420`, :1097-1177): ps_3_0 instruction/slot and sampler budget;
  and SA clouds are 2D sprites, not RAGE cloud meshes.
- **Soft-particle cloud depth testing** (`ComputeSoftParticle`, Clouds.fxh:614-653):
  needs a depth texture of the scene and per-cloud mesh geometry.
- **Separate sun/moon geometry passes with `DESTALPHA/INVDESTALPHA`** (:1385-1423):
  one fullscreen pass can compute the same discs analytically for less state churn.
- **Perlin RT generation pass** (`draw_perlin_noise`, :1526-1533): an extra pass
  and a noise texture for what our procedural noise already gives in-shader;
  port the 3-octave shape, not the pipeline.
- **Cloud hats / volumetric cloud layers** (`clouds_altitude.fx`, `clouds_anim.fx`,
  ...): require RAGE cloud geometry and a cloud draw list SA does not have.
- **Stencil-masked mirror/water sky reflections** (Sky.cpp:210-219, :988-1032):
  separate reflection pipelines, outside the IBL-sky scope.
- **Console HDR encoding** (`PackHdr`/`PackReflection`): use a D3D9 float RT
  instead; the RAGE packing is tied to console render targets.

---

## Appendix - anchor quick list

RAGE: sky gradient :556-583; sun phase :537-551; sun constants SkySettings.cpp:406-412;
non-additive :874-877; clouds :587-633; cloud noise :709-730; scatter halo :637-683;
stars :916-922; moon :1187-1209; sky plane :1538-1596; dither :935; HDR :777;
timecycle knobs TimeCycle.cpp:4379-4475; cube reflection Sky.cpp:249-251;
cloud-shadow API Sky.cpp:861-899; skylight hemisphere rage_skylight.fxh:13-28.

Ours: DynamicSky.hlsl:100-211 (main); IBL capture postfx.cpp:7086-7255;
target format :7074; ambient chain pipelinecommon.cpp:157-206, :241-315;
IBL gate :1283-1302; s3 consumers vehiclePipe.cpp:3887-3888,
buildingPipe.cpp:2435-2438, VehiclePBR_Modern.hlsl:25, :155-164, :194-207,
:528-540; dead IBL_SkyCloud.hlsl (no resource ID).

Fix type: rage-sky | Duration: 20:45-20:54 UTC | Files: docs/reports/rage-sky-atmosphere.md
