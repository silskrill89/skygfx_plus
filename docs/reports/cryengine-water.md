# CryEngine water: CE 3.8-era + CE5 vs RAGE vs our water stack

Read-only source study. CE 3.8-era and CE5 water shaders/C++ were read from local
archives/mirrors; nothing in this repo was modified except this report.

## Sources

| Side | Tree | Notes |
|------|------|-------|
| CE 3.8-era | `CRYENGINE-release/` (local `CRYENGINE-release` zip, extracted read-only to temp) | Shader headers copyright 2001-2015; `WaterUtils.cpp` 2001-2016. Full engine tree with `Engine/Shaders/HWScripts/CryFX/`. |
| CE5 | `ValtoGameEngines/CryEngine` GitHub mirror, branch `release` (raw file fetch) | Copyright 2001-2019. Same shader family, refactored to cbuffers + PBR path. |
| RAGE | `docs/reports/rage-source-water.md` (GTAV Source water shader set) | RAGE column below quotes that report's anchors; RAGE sources are not present in this environment. |
| Ours | `shaders/ps/Water_Parallax.hlsl` (`W`), `shaders/vs/Water_VS.hlsl` (`VSH`), `src/render/waterPipe.h` (`WH`), `src/render/waterPipe.cpp` (`WC`) | Four PS entries: `main_xbox`, `main_iv`, `main_v`, `main_gta5` (`W:1785-1791`). |

Key CE files read in full or in the cited ranges: `Water.cfx` (1290 lines, CE 3.8;
1229 lines, CE5), `WaterVolume.cfx` (1276 / 1410), `WaterCausticsPass.cfi`,
`WaterReflectionsPass.cfi`, `DeferredCaustics.cfx`, `WaterFogVolume.cfx`,
`WaterOceanBottom.cfx`, `shadeLib.cfi`, `WaterUtils.cpp`,
`WaterVolumeRenderNode.cpp`, `CREWaterOcean.cpp`, `PostProcessWater.cpp`.

Verdict legend (same as `rage-source-water.md`): **MATCH** = same formula,
**EQUIVALENT** = same intent, different algebra, **ADAPTED** = ported with a
documented compromise, **DIVERGENT** = materially different, **MISSING** = we
have nothing, **DEAD** = present in source but unused by the shipped build,
**N/A** = no equivalent concept in that pipe.

## How the CE water path is put together

### Ocean surface: `Water.cfx` (CE 3.8) / `Water.cfx` + `WaterCommon.cfi` (CE5)

1. **Geometry**: a projected grid rebuilt in the VS. High spec tessellates a
   camera-oriented grid and displaces it; low spec projects a screen-space grid
   onto the ocean plane (`Water.cfx:462-573`; CE5 `Water.cfx:402-514`). DX11
   hull/domain shaders add displacement and per-patch LOD (`:735-918`; CE5
   `:673-863`).
2. **Ocean parameters** come in as `OceanParams0/1` from the render element:
   wind direction/speed, waves speed/amount, waves size, water level
   (`Water.cfx:41-42`; CE5 `WaterCommon.cfi:7-8`, filled at
   `3dEngine.cpp:2733-2754` from defaults `3dEngine.cpp:290-302`).
3. **FFT displacement**: a 64x64 displacement map is sampled for vertex
   displacement and a normal is reconstructed from neighbouring height taps
   (`Water.cfx:596-630`; CE5 `Water.cfx:520-545`; domain-shader version
   `Water.cfx:816-889`).
4. **Detail normals**: four taps of `$WaterVolumeDDN` at two scales plus a
   high-frequency detail layer, with an iterative 2-tap parallax offset
   (`Water.cfx:946-1038`; CE5 `Water.cfx:867-967`).
5. **Reflection** is a planar RT (`ReflectionSampler`, `Water.cfx:260-283`) or
   an env cubemap (`:1095-1105`). **Refraction** is the scene colour copy,
   offset by the normal and masked against the scene depth (`:1113-1149`).
6. **Composite**: `lerp(refractColor, cSpecularAcc, fFresnel * fA)` plus SSS
   and foam (`:1186-1244`). `fA` is soft-intersection x near-camera fade.

### Water volume: `WaterVolume.cfx`

Dedicated shader for `WaterVolume` objects (rivers, pools, lakes). It shares the
bump/parallax/refraction spine but adds:

- **Flow maps**: a painted flow texture over the volume bounding box drives the
  bump UVs, with two bump sets cross-faded by the flow phase
  (`WaterVolume.cfx:844-887`; CE5 `:794-835`).
- **Gloss/smoothness map** and optional **decal map** (albedo + normal)
  (`:890-934`; CE5 `:840-890`).
- **Screen-space reflections** (`SSREFL`) or box-projected env cubemap
  (`:1118-1155`; CE5 `:1171-1253`).
- **Fresnel + foam + underwater volume fog** (`:1176-1234`; CE5 `:1245-1349`).
- **Caustics generation/application** is included at the end of the file
  (`:1271-1273`; CE5 `:1407`).

### Caustics

- **Ocean caustics** (`DeferredCaustics.cfx:85-179`, CE 3.8): reconstruct world
  position from depth, project into light space, animate 4 normal-map taps at
  two scales, refract the sun vector through the resulting normal, sample a
  caustic texture with RGB dispersion, sharpen with
  `c = saturate(5.65*c - 4.66); c *= c`, then attenuate by height below the
  water level and camera distance.
- **Water-volume caustics** (`WaterCausticsPass.cfi:54-104`): render the water
  surface into a caustic map, packing `1/z` (integer + fractional) in RG and
  `sqrt(height*0.25)` in B, intensity in A.
- **Caustic generation from the height map**
  (`DeferredCaustics.cfx:231-312`): displace a grid by the refracted light ray
  through the water normal, then the PS writes the area ratio
  `saturate(fOldArea/fNewArea * 0.2) * mask` (triangle gets brighter as it
  shrinks - a real caustic focus).
- **Apply pass** (`:345-423`): reconstruct water height from the packed map,
  attenuate by depth below the surface and distance, offset the caustic lookup
  by the sun direction, sample 3 dispersed taps, square, multiply by sun colour.

### Reflections

`WaterReflectionsPass.cfi` (CE 3.8 `:45-324`; CE5 `:6-170`):
- A reflection pass renders the scene mirrored at the water plane into
  `$WaterVolumeRefl`, with a previous frame for temporal blending
  (`:307-317`).
- `ReflectionPassPS` does an SSR ray march against a downscaled depth buffer
  (`:45-263`), then `WaterReflPS` combines cubemap + SSR and temporally
  filters (`:265-324`).

### Underwater fog / post FX

- `WaterFogVolume.cfx` draws water volumes as fog: exp2 density over the
  volume depth, in-scattering colour, volumetric-shadow taps, and separate
  "into water" / "out of water" passes (`:192-238`, `:294-319`).
- `PostProcessWater.cpp` has underwater god rays (`:22-96`), droplets and
  full-screen water flow (`:101-143`), and the physics-driven water-ripple
  simulation (`:148-220`).

### Ocean simulation

`WaterUtils.cpp` (`:47-628` CE 3.8, `:47-620` CE5) is a CPU FFT ocean:
- 64x64 complex grid (`g_nGridSize 64`, `:21-22`), double-buffered displacement
  grid (`:598`).
- Phillips spectrum (`:364-383`, Tessendorf reference) with wind direction and
  gravity `g = 9.81` (`:29`).
- H0 amplitudes from Gaussian noise (`:404-431`), time evolution using the
  conjugate half (`:437-527`), inverse 2D FFT (`:200-331`), then
  `m_fMaxWaveSize = 200` and `m_fChoppyWaveScale = 400` (`:65-66`) scaling.
- Result packed as `Vec4(dx, dy, -height, 0)` (`:520-525`) and uploaded as an
  `R32G32B32A32F` 64x64 texture (CE5 `CREWaterOcean.cpp:313-370`).

## Term table

Abbreviations in the "ours" column: `W` = `shaders/ps/Water_Parallax.hlsl`,
`VSH` = `shaders/vs/Water_VS.hlsl`, `WH` = `src/render/waterPipe.h`,
`WC` = `src/render/waterPipe.cpp`. RAGE anchors are from
`docs/reports/rage-source-water.md`.

### Normals and waves

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Surface normal stack | 4 taps of `WaterNormalTex` at 2 scales + detail tap, clamped normal (`Water.cfx:946-989`; CE5 `Water.cfx:867-914`) | `GetOceanBump`, 2 main taps x3.7 + 2 crossed low-freq layers + cell mask (`water_common.fxh:586-622`) | `WaterSampleNormals:926-947`, per-style stacks (`W:1451-1476`, `W:1634-1671`, `W:1314-1336`) | ADAPTED - we have the layering, not the height/parallax channels |
| Parallax | Iterative 2-tap offset from normal-map height, applied to bump UVs (`Water.cfx:993-1038`; CE5 `WaterVolume.cfx:912-949`) | DEAD - `GetParallaxIntensity` returns 0 (`water_common.fxh:363-367`) | none - `Water_Parallax` is historical | MISSING vs CE, DEAD in RAGE |
| Ocean vertex displacement | FFT map sampled in VS/DS, attenuation with camera distance (`Water.cfx:596-630`, `:816-889`; CE5 `:520-545`) | Deep-water sum-of-sines wave + derivative (`water_river_wave.fxh:110-136`) | 2-wave Gerstner in `VSH:84-126`, analytic normal into `W` via TEXCOORD6 | DIVERGENT - CE is a spectral sim, we are 2 sines |
| Tessellation / projected grid | HS/DS grid with distance LOD (`Water.cfx:462-573`, `:735-918`; CE5 `:402-514`, `:673-863`) | none | fixed SA `water.dat` quads | N/A - SM3.0 has no HS/DS |

### Flow maps

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Flow vector source | Painted flow texture over volume bbox (`WaterVolume.cfx:844-859`; CE5 `:794-809`) | Flow map sampled in VS (`water_river_common.fxh:1-5,22-38`; `water_river.fx:122,151,187`) | constant per-layer scroll (`W:999-1003`; `WH:81-82`) | DIVERGENT - no painted flow field |
| Two-phase bump cross-fade | `lerp(bumpNormal, bumpNormal2, fLerpFlow)` with `fLerpFlow = abs(0.5 - phase)*2` (`WaterVolume.cfx:886-887`; CE5 `:834-835`) | `lerp` by `saturate(length(FlowVector))` (`water_common.fxh:556-584`) | none | MISSING |
| Flow-animation noise offset | `FlowOffsSampler` perlin offset (`WaterVolume.cfx:853`; CE5 `:803`) | none | none | MISSING |

### Refraction and depth

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Refraction offset | `N.xy * RefractionBumpScale * softIntersect * screenProj.z` (`Water.cfx:1118`; `WaterVolume.cfx:1114`) | `refract(V,N,IOR)` projected to screen (`water_common.fxh:737-746`) | `WaterRefractUV:1107-1116` | EQUIVALENT - we use the normal offset, no IOR ray |
| Refraction depth validity | `fRefractionMask = screenProj.w < depthRefr` (`Water.cfx:1137`; `WaterVolume.cfx:1132`) | keep refracted pos only if `refractionDepth > screenDepth` (`:748-754`) | `WaterRefractValid:678-691` (off-screen fade + depth test) | EQUIVALENT - ours is smooth |
| Chromatic refraction | 3 taps at `*1.025 / *1.0 / *0.985`, per-channel mask (`Water.cfx:1144-1148`; CE5 `WaterVolume.cfx:1140-1146`) | `tap1*(1,.5,0) + tap2*(0,.5,1)` (`:757-758`) | single tap `WaterSampleBehind:1121-1128` | MISSING |
| Soft intersection | `saturate(k * (sceneDepth - screenProj.w))` (`Water.cfx:1086`; `WaterVolume.cfx:1105`) | refraction alpha / `cannotRefract` (`:897-900`) | `SampleWaterColumn:397-421`, `RefractGate:427-430`, `WaterSplitLobes:380-389` | EQUIVALENT |
| Depth absorption / water fog | `exp2(-density * volumeDepth / dot(V, front))` (`Water.cfx:1167-1169`; CE 3.8 `WaterVolume.cfx:1160-1162`; CE5 `:1284-1286`) | `exp(float2(-20,-60*abs(V.z)) * WaterColor.a * depth * e)` (`:939-941`) | `W:1559-1562`, `W:1763-1766`, `WaterBodyOpacity:363-374` | EQUIVALENT family, different constants |

### Fresnel and reflection

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Fresnel | Ocean: `GetEnvmapFresnel(0.02, gloss, NdotE)` = `lerp(0.02, 1, (1-N)^5/(40-39*gloss))` (`shadeLib.cfi:223-229`; used `Water.cfx:1186-1187`). Volume: `GetFresnel(N, 0.05, 5)` (`WaterVolume.cfx:1176-1177`; CE5 `shadeLib.cfi:168-180`) | Dielectric LUT, IOR 1.33 (`waterTex.fx:799-820`) | `WaterSchlick:309-312` + style curves (`W:1222`, `W:1357-1362`, `W:1494`) | EQUIVALENT - three different approximations |
| Reflection source | Planar RT (`Water.cfx:260-283`, `:1103-1104`) or env cube (`:1095-1099`); SSR in volume (`WaterVolume.cfx:1118-1155`; CE5 `:1171-1238`) | Planar + paraboloid cube, blended (`:974-991`) | procedural timecycle sky `SkyReflection:498-509` | MISSING - no real reflection RT |
| Reflection normal damping | `ReflectionBumpScale` 0.1 ocean, 0.3 volume (`Water.cfx:1096`; `WaterVolume.cfx:1120`, `:1164`) | `lerp(N, (0,0,1), 5/6)` (`:965`) | `WaterReflection:639-659`; `WATER_REFL_DAMP_V:628` (profile field not packed) | EQUIVALENT |
| Gloss map breakup | `water_gloss.dds * 0.7 + 0.3` (`Water.cfx:1179-1181`); smoothness map (`WaterVolume.cfx:890-905`; CE5 `:840-858`) | none explicit | none | MISSING |
| Sun specular | 2 lobes from `GlossinessK` (`Water.cfx:1042-1060`; `WaterVolume.cfx:997-1013`; CE5 `Water.cfx:971-991`) | Blinn `pow(NdotH, 1118) * intensity` (`:469-475`) | `WaterSunSpec:990-996` - tight + wide base lobe | EQUIVALENT |

### Foam, shore, SSS

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Foam band | `softIntersect`-driven foam texture, gloss threshold, `fFoam*saturate(-isec*(1+thr)+fFoam)` (`Water.cfx:1217-1244`; `WaterVolume.cfx:1188-1206`) | slope-driven `FoamMask*(len(flatN.xy)*0.27+0.44)` then `smoothstep(0.5,0.7)` LUT (`:953-956`) | `WaterFoamBand:1024-1032`, `WaterShoreFoam:1036-1044` - shore window on depth | DIVERGENT - three different drivers |
| Crest / height foam | `fFoamOrig * vPosWS.w` cohesion + `smoothstep` crest terms (`Water.cfx:1234-1237`) | none separate - slope already in the band | `WaterFoamWave:594-605`; GTA5 crest `W:1706-1719` | EQUIVALENT |
| Foam overlay / decals | decal map in volume (`WaterVolume.cfx:907-934`); `Waterfall.cfx` | `water_foam.fx:175-183`, river/terrain foam decals | none | MISSING |
| Subsurface scattering | `refractColor += SSS * EdotL^2 * fog*sun * waveHeight * fA` (`Water.cfx:1200-1210`; CE5 `:1145-1155`) | none in the water report | `WaterSSS:716-722`, `WaterSSSTerm:1072-1077` | CE and ours only; EQUIVALENT to CE |

### Caustics and underwater

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Caustic map generation | Refract sun through wave normals, area ratio focus (`DeferredCaustics.cfx:231-312`; `WaterCausticsPass.cfi:54-104`) | caustics in fog composite (`waterTex.fx` `PS_FogCompositeHelper`) | `WaterCaustics:701-708` - procedural s4 tile, Cry sharpen `5.65*c-4.66` then square | ADAPTED - we kept the sharpen, not the projection |
| Caustic application | Deferred, on submerged geometry, height + distance attenuation (`DeferredCaustics.cfx:345-423`) | water fog composite | surface highlight, shallow band x rGate x day (`WaterCausticsTerm:1059-1069`) | DIVERGENT |
| Underwater fog / volume | `WaterFogVolume.cfx:192-238`, `:294-319`; interior blend `WaterVolume.cfx:1214-1234` | `UnderwaterCommon` (`water_common.fxh`) | `WaterApplyInterior:733-746` - exp2 density + bias-Schlick, no volume/in-scatter | ADAPTED |
| Underwater god rays / droplets | `PostProcessWater.cpp:22-143` | not in the report | none | MISSING |
| Dynamic ripples | Physics hits -> ripple sim (`PostProcessWater.cpp:148-220`; sampled `Water.cfx:964-968`) | none | none | MISSING |
| Rain ripples | Rain normal map, tiling 300/Tilling (`Water.cfx:983-986`) | none | none | MISSING |

### Ocean simulation and parameters

| Term | CE | RAGE | Ours | Verdict |
|------|----|------|------|---------|
| Wave spectrum | Phillips spectrum + conjugate-symmetric FFT, 64x64 (`WaterUtils.cpp:21-22`, `:364-383`, `:437-527`) | sum-of-sines deep-water wave (`water_river_wave.fxh:110-136`) | 2 directional sines (`VSH:84-126`) | DIVERGENT - CE is the only spectral one |
| Choppy displacement | `m_fChoppyWaveScale = 400`, `m_fMaxWaveSize = 200` (`WaterUtils.cpp:65-66`, `:513-517`) | horizontal displacement only from wave slope | height-only displacement (`VSH:118-121`) | MISSING horizontal choppy term |
| Ocean tuning params | `OceanParams0/1` from 3dEngine: wind dir/speed, waves speed/amount/size, water level (`3dEngine.cpp:2733-2754`) | `gOceanParams0/1/2` (`water_common.fxh:189-194`) | `WaterProfile` (`WH:71-107`) + INI `waterWave*` (`main.cpp:4171-4178`) | PARTIAL |

## What CE does better

1. **Flow maps.** CE's water volume warps the bump UVs with a painted flow
   field and cross-fades two bump sets by the flow phase
   (`WaterVolume.cfx:844-887`; CE5 `:794-835`). We have a constant scroll
   (`W:999-1003`), which cannot make water turn around a bend or a pier.
2. **Ocean simulation.** CE runs a real spectral ocean (Phillips + FFT,
   conjugate symmetry, choppy displacement) on a 64x64 grid
   (`WaterUtils.cpp:47-628`) and feeds it to the surface (`Water.cfx:596-630`).
   Our two sines (`VSH:84-126`) never produce wave groups, changing
   wavelengths, or choppy crests.
3. **Parallax-corrected normals.** CE walks the normal-map height field twice
   and offsets every bump UV by the result (`Water.cfx:993-1038`). Our detail
   map already has height in A (`W:130`), so this is portable.
4. **Real reflections.** CE renders a mirrored scene into a planar RT and, in
   CE5, ray-marches SSR with reprojection and mip-based gloss
   (`WaterReflectionsPass.cfi:45-324`; CE5 `:6-170`). We tint a procedural
   timecycle sky (`W:498-509`), so nothing in the world is ever reflected.
5. **Caustics as a projected light effect.** CE generates a caustic map from
   refracted sun light through wave normals and applies it to submerged
   geometry (deferred). Ours is a surface highlight from a baked tile
   (`W:701-708`, `W:1059-1069`) - it cannot land on a seabed or a swimmer.
6. **Chromatic refraction.** CE samples R/G/B at slightly different offsets and
   validates each against depth (`Water.cfx:1113-1149`). We take one tap.
7. **Underwater volume.** CE has in/out-of-water fog volumes with in-scatter
   and shadowing (`WaterFogVolume.cfx:192-238`, `:294-319`) plus underwater
   god rays and droplets (`PostProcessWater.cpp:22-143`). Our interior term is
   a per-pixel exp2 tint on the water surface itself (`W:733-746`).
8. **Foam shaping.** CE combines soft intersection, a gloss threshold, mip-bias
   cohesion, and tessellated-height crest foam (`Water.cfx:1217-1244`). Our
   band is a 1D window on shore depth (`W:1024-1032`).
9. **Gloss breakup.** CE jitters specular/reflection with a gloss map to kill
   tiling (`Water.cfx:1179-1181`). We have no gloss map; the Blinn lobe is
   uniform.
10. **Interaction and rain ripples.** CE simulates ripples from physics hits and
    samples rain ripples (`PostProcessWater.cpp:148-220`; `Water.cfx:983-986`).

## Ranked port list

Effort: **S** = one helper/few constants, **M** = new helper path + profile
plumbing, **L** = new render pass or data source. SM3.0 feasibility assumes
`ps_3_0`/`vs_3_0` on the existing water draw (no HS/DS, no compute, no MRT
changes).

| Rank | Port | Effort | Target | SM3.0 feasibility | Payoff |
|------|------|--------|--------|-------------------|--------|
| 1 | Foam cohesion + crest terms for every style (CE `Water.cfx:1234-1237`) | S | `WaterFoamModulate:1007-1012`, `WaterFoamBand:1024-1032`; reuses `waveNormal` and `shoreFade` | **Yes** - pure ALU, no new fetch; flat-water identity via slope 0 | Breaks the clean shoreline band into foam; the GTA5 entry already does it (`W:1706-1719`) |
| 2 | Gloss-map breakup from an existing channel (CE `Water.cfx:1179-1181`) | S | `WaterReflection:639-659`, `WaterSunSpec:990-996`; use `t1.w` height or `s4` foam as gloss noise | **Yes** - ALU only; no new texture | Removes the uniform specular sheet and normal-map tiling at distance |
| 3 | Dielectric Fresnel (IOR 1.33) as a fourth `WaterFresnelModel` (CE `GetFresnel` / RAGE LUT) | S | `WaterSchlick:309-312`, `WaterReflection:639-659`; `WH:65-69` enum, `WC:2005-2014` | **Yes** - `pow` + guarded `sqrt`; saturate the `1-(n1/n2*sin)^2` radicand | Physically correct grazing response instead of style curves |
| 4 | Chromatic refraction at tier 3 (CE `Water.cfx:1144-1148`; RAGE `:757-758`) | S-M | `WaterSampleBehind:1121-1128`, V/GTA5 refraction blocks (`W:1548-1562`, `W:1747-1766`) | **Yes** - one extra `sceneTex` tap + one depth tap, uniform tier branch; keep `tex2Dlod`-safe pattern | Colour fringing at wave edges; RAGE and CE both do it |
| 5 | Parallax-corrected detail normals (CE `Water.cfx:993-1038`) | M | `WaterSampleNormals:926-947`; 2 extra `detailTex` taps; tier 3 only | **Yes** - dependent `tex2D` reads are legal in ps_3_0; the cost is 2 fetches + ~10 ALU | Depth in the wave detail, especially at grazing angles |
| 6 | Flow-map UV warp with two-phase bump blend (CE `WaterVolume.cfx:844-887`) | M | `WaterLayerUVs:999-1003`; new `WaterProfile` fields or reuse `s4`/detail height as the flow source | **Partial** - shader side yes; a real painted flow field needs a texture/data source we do not have (`water.dat` has no flow) | Rivers and shore water stop looking like a scrolling wallpaper |
| 7 | Underwater fog in-scatter (CE `WaterFogVolume.cfx:192-238`) | S-M | `WaterApplyInterior:733-746`; wire the already-parsed but unused `waterUnderwaterFog` (`main.cpp:4138`, `skygfx.h:581`) into `c18.z` | **Yes** - ALU + existing depth; no volume geometry needed for an approximation | Underwater camera currently gets a flat tint, not depth fog |
| 8 | Caustics applied through the refracted scene sample (CE `DeferredCaustics.cfx:345-423`) | M | `WaterCausticsTerm:1059-1069` + the V/GTA5 refraction blocks; modulate `refr` by the caustic tile | **Yes** - reuses the existing `s4` fetch and `rGate`; no new pass | Caustics start landing on the bottom instead of on the surface |
| 9 | SSR-lite ray march against the scene copy (CE5 `WaterReflectionsPass.cfi:6-95`) | L | `WaterReflection:639-659` / `SkyReflection:498-509`; needs `s0` + `s2` (already bound at tier 2) | **Partial** - fixed 6-step `tex2Dlod` march + depth compare is legal but expensive and register-hungry; tier 3 only | First real reflection of world geometry |
10 | FFT ocean normals as a PS texture (CE `WaterUtils.cpp:47-628`) | L | CPU-side 64x64 FFT -> a small normal texture, sampled in `WaterSampleNormals`; not vertex displacement | **Partial** - PS sampling yes; VS displacement on SA's coarse `water.dat` quads is pointless, and the CPU FFT competes with SA's render thread | Wave groups and spectrum-driven detail instead of 2 sines |
| 11 | Rain / interaction ripples (CE `Water.cfx:983-986`, `PostProcessWater.cpp:148-220`) | M | `WaterFoamWave:594-605` / a ripple normal tap; needs game state (rain, ped/vehicle hits) | **Yes** for the rain variant (one extra detail tap gated by a uniform); interaction sim needs engine events | Weather-reactive water |
| 12 | Planar reflection RT (CE `Water.cfx:260-283`) | L | Engine/render pass, not the PS alone; would feed `SkyReflection` or replace it | **Yes** in principle (a mirrored camera + RT is SM3.0), but it is a whole render-pipeline change | Highest visual ceiling, lowest SM3.0 risk; do after 1-9 |

### Port notes

- Ranks 1-4 are pure shader/constant work and are the best payoff/effort; all
  stay inside the existing `Water_Parallax.hlsl` register contract (c0-c22).
- Rank 5 is the same trick the file is named after but never had; the detail
  texture already carries height in A (`W:130`), so no new asset is needed.
- Rank 6 is the only port blocked on data, not on shader capability. A
  shader-side pseudo-flow (curl of the detail height, or `s4` web direction)
  is a cheap first step; a painted flow map would need a new per-water-body
  asset or generation from `water.dat` edges.
- Rank 9 and 12 overlap: SSR-lite is the shader-only version, the planar RT is
  the correct one. Do not do both at once.
- Rank 10 is deliberately last of the "real" ports: CE's FFT only pays off with
  a tessellated, displaced surface, which SM3.0 + SA fixed geometry cannot
  provide.

### Not worth porting

- **Tessellation / projected grid / hull-domain shaders** (`Water.cfx:462-573`,
  `:735-918`): SM3.0 has no HS/DS and SA water is fixed geometry. N/A.
- **Ocean bottom cap** (`WaterOceanBottom.cfx:49-119`): fills missing terrain to
  the horizon in CE's screen-space ocean; `water.dat` already defines every SA
  water plane.
- **Water decal overlay** (`WaterVolume.cfx:907-934`): needs a decal asset and
  a volume system we do not have; low payoff on SA's flat quads.

## CE water anchor index

Normals / waves / parallax:
`Water.cfx:698-715` bump UVs; `:946-989` BumpGen; `:993-1038` parallax;
`:816-889` DS displacement + normal. CE5: `Water.cfx:520-545`, `:867-914`,
`:918-967`; `WaterVolume.cfx:912-949`.

Refraction / depth:
`Water.cfx:1085-1149`; `WaterVolume.cfx:1065-1102`, `:1131-1136`.
CE5: `Water.cfx:1036-1095`; `WaterVolume.cfx:1104-1146`.

Reflection / fresnel / specular:
`Water.cfx:1093-1105`, `:1186-1187`, `:1042-1060`;
`WaterVolume.cfx:1118-1155`, `:1176-1177`, `:997-1013`;
`WaterReflectionsPass.cfi:45-324`; `shadeLib.cfi:217-229`.
CE5: `Water.cfx:1042-1054`, `:1131-1132`, `:971-991`;
`WaterVolume.cfx:1171-1253`; `WaterReflectionsPass.cfi:6-170`;
`shadeLib.cfi:168-180`.

Foam / SSS:
`Water.cfx:1200-1244`; `WaterVolume.cfx:1188-1206`.
CE5: `Water.cfx:1145-1155` (SSS), `:1162-1189` (foam); `WaterVolume.cfx:1301-1322`.

Caustics:
`WaterCausticsPass.cfi:54-104`; `DeferredCaustics.cfx:85-179` (ocean),
`:231-312` (volume generation), `:345-423` (apply).
CE5: `WaterCausticsPass.cfi:54-106`; `DeferredCaustics.cfx:42-140`.

Underwater fog / post FX:
`WaterFogVolume.cfx:192-238`, `:294-319`; `PostProcessWater.cpp:22-220`.

Ocean simulation:
`WaterUtils.cpp:21-22`, `:47-121`, `:200-331`, `:354-383`, `:404-527`,
`:598-628`; `3dEngine.cpp:290-302`, `:2733-2754`.
CE5: `WaterUtils.cpp:47-620`; `CREWaterOcean.cpp:313-370`.
