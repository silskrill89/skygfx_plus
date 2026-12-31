# veg-C4 - CryENGINE 5 vegetation wind

Read-only trace of CE's wind system for vegetation in `E:/SDKs/CRYENGINE-5`.
Two parallel paths deliver the same maths: a **CPU per-object path**
(`e_VegetationBending` 1) and a **GPU wind-field path** (`e_VegetationBending` 2,
the default) that samples a 256x256 m wind grid texture in the vertex shader.
Both end in the same shader-side bending decode.

Sources:
`Code/CryEngine/Cry3DEngine/3dEngine.cpp`, `3dEngineLoad.cpp`, `Vegetation.cpp`,
`cvars.cpp/h`, `3DEngineRender.cpp`; `Code/CryEngine/CryCommon/CryRenderer/{IRenderer.h,IShader.h,RenderObject.h}`;
`Code/CryEngine/RenderDll/...` (`D3DHWShader.cpp`, `D3DRenderThread.cpp`,
`StandardGraphicsPipeline.cpp`, `ShadowMap.cpp`);
`Engine/Shaders/HWScripts/CryFX/{ModificatorVT.cfi,FXConstantDefs.cfi,FXSamplerDefs.cfi,Vegetation.cfx}`.

---

## 1. Data flow

```
wind sources
  global Vec3  m_vWindSpeed            (level EnvState WindVector / System.SetWind / physical buoyancy area)
  wind areas   SOptimizedOutdoorWindArea[]  (IPhysicalEntity areas, medium=air, waterFlow = wind, 4 corners + centre)

UpdateWindAreas()  (per frame, double-buffered list)      3dEngine.cpp:3538-3613
  |-- SampleWind(): per-object query  ->  GetWind(bbox)    3dEngine.cpp:3032-3082
  |-- StartWindGridJob(): rasterise areas into grid (job)  3dEngine.cpp:3262-3334
  v
[CPU path] SetupBending() per render node                  3dEngine.cpp:3351-3433
  vCurrentWind = GetWind(...)  -> soft clamp -> distance attenuation -> 2 sine waves
  -> SVegetationBending (m_vBending, m_Waves[2]) packed on the render object
  -> sGetBendInfo() -> SBending::GetShaderConstants() -> VS constant SI_BendInfo (c7)
                                                          D3DHWShader.cpp:1298-1329, 7246-7278

[GPU path] wind grid 256x256, 1 m cells, R16G16F         3dEngine.cpp:3272-3276; D3DRenderThread.cpp:796-812
  FinishWindGridJob() -> EF_SubmitWind() -> upload        3dEngine.cpp:3335-3347; 3DEngineRender.cpp:1849
  -> texture WindGrid (t27) + CV_WindGridOffset             FXSamplerDefs.cfi:24; FXConstantDefs.cfi:155
  -> DecodeBending() samples grid, same soft clamp/waves    ModificatorVT.cfi:94-120
  -> _VTBending() -> _DetailBending() + _MainBending()      ModificatorVT.cfi:795-804, 722-793
```

Wind also feeds the shadow pass: the WindGrid texture is bound in `ShadowMap.cpp:670`
(per-pass texture slot 27, `ShadowMap.h:16`), so swaying vegetation casts swaying shadows.

---

## 2. Wind sources and sampling

**Global wind.** `m_vWindSpeed` defaults to `(1,0,0)` (`3dEngine.cpp:239`). It is set
from the level's `EnvState WindVector` on load (`3dEngineLoad.cpp:1305-1306`,
default `"1,0,0"`), by the script binding `System.SetWind` (`ScriptBind_System.cpp:2354-2359`),
and registered as a huge physical sphere area so physics also sees it
(`SetWind`, `3dEngine.cpp:2962-2996`; sphere radius 1e7 at `:2972`, air buoyancy
`waterFlow = m_vWindSpeed` at `:2986`).

**Wind areas.** `UpdateWindAreas` walks every physical area with
`pb.iMedium == eAir`, skips the global area and fills `SOptimizedOutdoorWindArea`
with the four corner speeds and a centre speed from `pe_status_area::pb.waterFlow`
(`3dEngine.cpp:3551-3606`); indoor areas go to a second list (`:3603-3606`), then both
lists are sorted on bbox min-x (`:3609-3610`) and the grid job starts (`:3612`).
The list is double-buffered (`m_nCurrentWindAreaList`, `:3545-3549`).

**Per-object query.** `GetWind(box, indoors)` -> `SampleWind(&wind, 1, box, indoors)`
(`3dEngine.cpp:2998-3008`). `SampleWind` starts from the global wind
(`GetGlobalWind`, `:3010-3014`) and adds `windArea.windSpeed[4]` (the centre speed)
for every area whose 2D bbox contains the sample (`:3059-3078`). Corner interpolation
is a `TODO` (`:3067-3069`).

> Quirk worth knowing: `GetWind` passes a zero-initialised `Vec3` as the sample
> position and the AABB `volume` argument is never read in `SampleWind`
> (`3dEngine.cpp:3005-3006`, `3032-3082`). So the per-object area lookup effectively
> tests the world origin, not the object's bbox: in practice objects get the global
> wind plus any area covering (0,0). The GPU grid path does use the real positions.

`CVegetation::AddBending(Vec3)` can add an extra wind impulse into
`userData.vCurrentWind` (`Vegetation.cpp:805-809`).

---

## 3. CPU per-object bending (`SetupBending`)

`C3DEngine::SetupBending` (`3dEngine.cpp:3351-3433`) runs per render node when
`e_VegetationBending != 0` (`:3354`):

- **Throttle**: recompute only if more than 10 main frames since the last bend
  (`needsUpdate`, `:3362`, `:3375-3377`).
- **Distance attenuation**: `fBendingAttenuation = 1 - dist / (maxViewDist * e_WindBendingDistRatio)`
  (`:3366`); bending is enabled only when this is `> 0` and
  `m_fMainBendingScale > 0` (`:3370-3373`, sets `FOB_BENDED`).
- **Wind query**: `userData.vCurrentWind = GetWind(node bbox, indoor)` (`:3386`).
- **Soft clamp**: `vBending = wind * 0.25; vBending *= 2 / (2 + |vBending|)`
  (`fBEND_RESPONSE = 0.25`, `fMAX_BENDING = 2`, `:3379-3380`, `:3393-3394`), then
  `*= fBendingAttenuation` (`:3395`).
- **The two CPU waves** (`:3399`, `:3414-3420`):
  `fWaveFreq = 0.4 / (radiusVert + 1) + 0.2`;
  wave 0: freq `fWaveFreq`, amp `bend.x*0.008 + bend.y*0.002`;
  wave 1: freq `fWaveFreq*1.125`, amp `bend.y*0.008 - bend.x*0.002`
  (`fWAVE_PARALLEL = 0.008`, `fWAVE_TRANSVERSE = 0.002`, `:3381-3382`).
  Phases are purely positional and added later: `objPos.x*0.125` for wave 0,
  `objPos.y*0.125` for wave 1 (`D3DHWShader.cpp:1316`, `:1321`).
- **Temporal smoothing**: fade toward the target with
  `fInterp = min(frameTime * fWaveFreq * 0.5, 1)` (`:3410-3411`); first visibility
  snaps (`:3401-3406`).
- **Pack**: `SVegetationBending` into `pOD->m_bending` (`:3432`), struct at
  `RenderObject.h:106-121` (`m_vBending`, `m_fMainBendingScale`, `m_Waves[2]`,
  `m_fRadiusVert`). `m_fMainBendingScale = 0.1 * vegetGroup.fBending`
  (`Vegetation.cpp:792-803`).

**Evaluation to a shader constant.** `sGetBendInfo` (`D3DHWShader.cpp:1298-1329`)
copies the packed values into an `SBending` (`IShader.h:670-683`) with phase from the
object position and `eWF_Sin` for both waves, then calls
`SBending::GetShaderConstants(realTime)` (`:7246-7278`): two sine-table lookups
(`:7261-7267`), `xy = addBend*50 + vBending`, `z = |vBending|*2`,
`xyz *= m_fMainBendingScale`, `w = |addBend + vBending|*0.3`. Result goes to
`SI_BendInfo` (`FXConstantDefs.cfi:107`, `vsregister = c7`).

---

## 4. GPU wind field (the grid)

`StartWindGridJob` only runs when `e_VegetationBending == 2` (`3dEngine.cpp:3264-3268`).
Grid: **256x256 cells, cell size 1.0 m** (a 256 m box centred on the camera, z=0),
halves as `CryHalf2` (`:3272-3287`), double-buffered by `m_nCurWind`.

**Job body** `UpdateWindGridJobEntry` (`:3086-3163`):
1. For each wind area, rasterise **four sub-quads** (`:3117-3143`) by halving opposite
   edges - a cheap piecewise-linear approximation of the corner-to-corner field.
2. Remaining cells get the global wind `* e_WindBendingStrength` (`:3147`),
   temporally interpolated by `min(frameTime*0.8, 1)` (`:3113`, `:3155-3157`).
3. Soft clamp and half-float pack (`:3159-3161`).

`UpdateWindGridArea` (`:3166-3258`) does the bilinear corner lerp per scanline
(`:3204-3207`, `:3226-3228`), scales area wind by `e_WindBendingAreaStrength`
(`:3209`, `:3240`), adds global wind, interpolates, then applies the **same soft clamp**
`: vBend = wind*0.25; vBend *= 2/(2+|vBend|)` (`:3247-3249`).

**Upload.** `FinishWindGridJob` waits for the job, calls
`GetRenderer()->EF_SubmitWind(&grid)` and swaps buffers (`:3335-3347`);
it is invoked from `C3DEngine::RenderWorld`'s tail before `EF_EndEf3D`
(`3DEngineRender.cpp:1849`). `RT_SubmitWind` creates/updates an
`R16G16F` texture (`D3DRenderThread.cpp:796-812`).

**Shader delivery.**
- Texture: `Texture2D windGridTex : register(t27) = TS_WindGrid`
  (`FXSamplerDefs.cfi:24`), bound per pass in `SceneGBuffer.cpp:314` /
  `ShadowMap.cpp:670`.
- Offset/scale: `CV_WindGridOffset = (centre - halfSize.xy, 1/width, 1/height)`
  (`StandardGraphicsPipeline.cpp:340-345`), aliased as `g_VS_WindGridOffs`
  (`FXConstantDefs.cfi:170`).
- Time: `CV_AnimGenParams = (t*2, t*0.5, t*1, t*0.125)` from real time
  (`StandardGraphicsPipeline.cpp:246`, `:268`), used as `g_VS_AnimGenParams.z`
  for wave timing (`ModificatorVT.cfi:96`, `:758`).

**Vertex shader** `DecodeBending` (`ModificatorVT.cfi:94-120`) mirrors the CPU maths:
`tc = (vPos.xy - offset.xy) * offset.zw` (`:104`), bilinear-clamped grid sample
(`:105`), same `0.008/0.002` parallel/transverse split (`:107-109`), two sines at
`freq` and `freq*1.125` with phase `vPos.xy*0.125` (`:97`, `:100-102`, `:111`),
then `xy = addBend*50 + wind`, `z = |wind|*2`, `w = |addBend + wind|*0.3`,
`xyz *= BendInfo.w` (`:113-117`). `BendInfo` per instance is
`[VertRadius, 0, 0, BendScale]` (`:29`, `:122-131`).

---

## 5. Constants

| Constant | Value | Where |
|---|---|---|
| wind grid size | 256 x 256, cell 1.0 m | `3dEngine.cpp:3272-3276` |
| wind grid format | `R16G16F`, upload staging | `D3DRenderThread.cpp:801-803` |
| bending response | `0.25` | `3dEngine.cpp:3096`, `:3183`, `:3379` |
| max bending (soft clamp) | `2.0` | `3dEngine.cpp:3097`, `:3184`, `:3380` |
| wave parallel / transverse | `0.008` / `0.002` | `3dEngine.cpp:3381-3382`; `ModificatorVT.cfi:107-108` |
| wave freq | `0.4/(radius+1)+0.2`, second wave `x1.125` | `3dEngine.cpp:3399`, `:3418`; `ModificatorVT.cfi:100-102` |
| temporal lerp | `min(dt*0.8, 1)` grid; `min(dt*freq*0.5, 1)` object | `3dEngine.cpp:3113`, `:3410` |
| bend update period | 10 main frames | `3dEngine.cpp:3362` |
| distance attenuation | `1 - d/(maxViewDist * e_WindBendingDistRatio)` | `3dEngine.cpp:3366` |
| `e_WindBendingDistRatio` default | `0.5` | `cvars.h:75`; `cvars.cpp:337-338` |
| `e_VegetationBending` default | `2` (0 off, 1 CPU, 2 CPU+grid) | `cvars.cpp:291-292`; `3dEngine.cpp:3264`, `:3354` |
| `e_Wind` / `e_WindAreas` default | `1` / `1` | `cvars.cpp:333-336` |
| `e_WindBendingStrength` / `e_WindBendingAreaStrength` | `1.0` / `1.0` | `cvars.cpp:325-328` |
| main bending scale | `0.1 * fBending` | `Vegetation.cpp:801` |
| detail wave multipliers | `1.975, 0.793, 0.375, 0.193` | `ModificatorVT.cfi:783` |
| detail defaults (freq, leaf, branch) | `1.0, 0.2, -0.5` | `ModificatorVT.cfi:691`, `:703`, `:715` |
| shader time factors | `t*2, t*0.5, t*1, t*0.125` | `StandardGraphicsPipeline.cpp:268` |

---

## 6. Comparison with RAGE wind

`docs/reports/veg-V6-wind.md` does not exist (`docs/**/*V6*` is empty). The RAGE side
below is taken from `docs/reports/rage-vegetation-terrain.md` section 1.1
(`trees_windfuncs.fxh`, `trees_shared.h`, `trees_common.fxh`).

| Aspect | RAGE (GTA V trees) | CE 5 |
|---|---|---|
| Global wind | 4 wind vectors blended by two smoothed triangle waves (`CalculateWindVector`, `trees_windfuncs.fxh:294-306`) | one `Vec3 m_vWindSpeed` + per-area vectors (`3dEngine.cpp:2962-3014`) |
| Spatial variation | 3D SFX wind texture over the tree AABB (`:309-322`) | 2D 256 m grid rebuilt from wind areas (`3dEngine.cpp:3086-3258`) |
| Per-vertex data | colour RGBA = h-amp, phase, v-amp, stiffness (`trees_windfuncs.fxh:154-180`) | colour RGB = edge, phase, stiffness for detail only (`ModificatorVT.cfi:749-752`, `:798-799`) |
| Waves | 3 smoothed triangle basis waves + branch pivot renormalisation (`:127-151`, `:381-404`) | 2 sine waves (CPU) plus 4 triangle detail waves (`D3DHWShader.cpp:7246-7278`; `ModificatorVT.cfi:783`) |
| Soft clamp | exponential saturation into `WindSpeedSoftClampZone` (`:346-360`) | rational `x*2/(2+abs x)`, applied per object and when building the grid (`3dEngine.cpp:3159-3161`, `:3247-3249`, `:3393-3394`) |
| Distance attenuation | not part of the wind function | linear to `maxViewDist * 0.5` (`3dEngine.cpp:3366`) |
| Update cost | fully GPU per vertex, constants only | CPU per-object every 10 frames + one 256x256 job |

Net: RAGE invests in per-vertex artistic control; CE invests in a cheap spatial
gust field and CPU-side throttling. CE's grid + attenuation is the more portable
idea for our forward renderer; RAGE's painted channels remain the visual target.

---

## 7. Ours (skygfx_plus) in one line

Global scalar wind (`CWeather::Wind`/`WindDir`) with a 16-entry gust table and a
+/-0.25 lean sanity band (`src/render/motion_fx.cpp:97-201`); per-object tilt for
PBR/GTAIV buildings and the PS2/Xbox wind VS (`src/render/treeWind.h:8-24`,
`shaders/vs/ps2BuildingWindVS.hlsl:44-49`); VS constants c21 `windPos`,
c22 `windIntensity = 2 + 1.5*CWeather::Wind`, c23 `windExt`
`{heightScale, gustPhase, gustAmp, enable}` (`treeWind.h:48-56`). No spatial wind
field, no painted per-vertex wind channels, no bending soft-clamp/attenuation.

---

## 8. Candidate matrix rows

Verdict vocabulary follows `rage-parity-matrix.md`; effort S/M/L.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VW-01 | Spatial gust field | 3D SFX wind texture over AABB (`trees_windfuncs.fxh:309-322`) | 256x256 m, 1 m-cell 2D grid from wind areas, R16G16F (`3dEngine.cpp:3272-3276`, `D3DRenderThread.cpp:796-812`) | none - global scalar + per-atomic seed (`motion_fx.cpp:167-188`) | CE-BETTER | M |
| VW-02 | Per-object wind query | implicit via per-vertex constants | `GetWind(bbox)` each 10 frames (`3dEngine.cpp:3362-3386`) | per-object lean only, no wind query (`motion_fx.cpp:252-293`) | CE-BETTER | S |
| VW-03 | Soft clamp of wind amplitude | exponential saturating spring (`trees_windfuncs.fxh:346-360`) | `x*2/(2+abs x)` per object and per grid cell (`3dEngine.cpp:3159-3161`, `:3247-3249`, `:3393-3394`) | hard +/-0.25 sanity band (`motion_fx.cpp:149`, `motionFx_clampLean`) | PARITY | S |
| VW-04 | Distance attenuation | not in the wind function | linear to `maxViewDist*e_WindBendingDistRatio` (`3dEngine.cpp:3366`) | none | CE-BETTER | S |
| VW-05 | Two-wave animation | 3 smoothed triangle basis waves, per-vertex phase (`trees_windfuncs.fxh:127-180`) | 2 sine waves at `f` and `1.125f` + 4 detail triangle waves (`D3DHWShader.cpp:7246-7278`, `ModificatorVT.cfi:754-793`) | single noise translate in the PS2/Xbox wind VS (`ps2BuildingWindVS.hlsl:44-49`), static tilt elsewhere | RAGE-BETTER | M |

Rows VW-01/VW-02/VW-04 are cheap CE wins for our mass-tree path; VW-05 and the
painted-channel work behind it are the expensive visual-parity items.
