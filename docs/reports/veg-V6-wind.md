# veg-V6 - RAGE vegetation wind, end to end

Read-only lane. Traces the full wind chain for vegetation in the GTA V source on
disk: **weather/timecycle inputs -> `phWind` simulation -> per-tree query and
smoothing -> constant-buffer/global upload -> tree VS**, plus the parallel
**grass** wind paths.

Sources read (real source, on disk):

- `GT = E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng`
  - `game/game/weather.cpp` / `weather.h` - wind speed from weather types + timecycle
  - `game/timecycle/TimeCycle.cpp` / `TimeCycle.h` - the one wind timecycle var
  - `game/game/wind.cpp` - GTA-level wind bridge (`CWind`) into RAGE
  - `rage/base/src/pheffects/wind.cpp` / `wind.h` / `windfield.h` - `phWind`
  - `game/shaders/CustomShaderEffectTree.cpp` / `.h` - tree CSE, per-tree wind
  - `game/shader_source/Vegetation/Trees/{trees_common.fxh,trees_windfuncs.fxh,trees_shared.h}`
  - `game/shader_source/Vegetation/Grass/{grass.fx,grass_regs.h,grass_globals.fxh}`
  - `game/renderer/PlantsMgr.cpp`, `game/renderer/PlantsGrassRenderer.cpp`
  - `rage/suite/src/grass/{wind.cpp,wind.h,manager.cpp,field.cpp}` - RAGE grass sample
  - `game/shaders/ShaderLib.cpp`, `game/renderer/renderThread.cpp` - global clock

Ours (compared against, `P = C:\Dev\shaisse_hub\skygfx_plus`):

- `P:src/render/motion_fx.cpp` / `.h` - tilt/lean math, gust table, `c23` upload
- `P:src/render/treeWind.cpp` / `.h` - tree alpha/lighting half + register contract
- `P:src/render/buildingPipe.cpp` - `setWindParams` (`c21`/`c22`)
- `P:src/core/main.cpp` - `windPos` accumulator
- `P:src/render/PC_GrassRenderer.cpp`, `P:src/render/PC_PlantsMgr.cpp` - grass bend
- `P:shaders/vs/ps2BuildingWindVS.hlsl`, `xboxBuildingWindVS.hlsl`, `P:shaders/include/WindHash.hlsl`

Verification tags:

- **[V-RAGE]** verified in the GTA V source above.
- **[V-PROJ]** verified in this project.
- **CE** column is quoted from the in-project CE trace
  `docs/reports/veg-C4-ce-wind.md` (source `E:/SDKs/CRYENGINE-5`), marked
  "(per veg-C4)"; not re-read in this lane.

Companion reports: `rage-vegetation-terrain.md` (broad survey),
`veg-V2-bend.md` (bend model), `veg-C4-ce-wind.md` (CE side).

---

## 1. Data flow

### 1.1 Trees (weather -> vertex)

```
 weather type (weather.xml)              timecycle keyframe
   m_windMin / m_windMax                   TCVAR_WIND_SPEED_MULT (default 1.0)
   + m_windInterpCurr                        weather.cpp:1145 ; TimeCycle.cpp:730
        |                                          |
        v                                          v
 CWeather::UpdateWind()  ................. weather.cpp:1097-1147
   m_wind = lerp(min,max,interp)             (CalcWind, :1054-1059)
   m_wind *= height mult (2x above 200 m)    (:84-86, :1128-1140)
   m_wind  = min(m_wind, 1.0)                (:1143)
   m_windSpeed = m_wind * 12.0 * tcMult      (:87, :1145)   m_windSpeed weather.h:476
        |
        v
 CWind::Update(windSpeed, waterSpeed) ..... game/game/wind.cpp:298-430
   UpdateWindDir()  random walk             (:267-291)
   WIND.SetMaxSpeed/SetSpeed/SetAngle(AIR)   (:350-352)
   gust + variation params                  (:386-418)
   WIND.Update(dt, ms, frame)                (:425)
        |
        v
 phWind::Update .......................... rage/base/src/pheffects/wind.cpp:200-229
   CalcBaseVelocity()    speed*(sin a, cos a, 0)      (:231-238)
   CalcGustVelocity()    triangle gust, maxSpeed clamp(:244-289)
   CalcGlobalVariation() 64-entry dir/mult tables      (:296-339)
   UpdateDisturbances()  32x32x8 grid, 8 batches       (:405-562 ; windfield.h:25-38)
        |
        v  query
 phWind::GetGlobalVelocity = base + gust + globalVar    (:567-575)
 phWind::GetLocalVelocity  += positional hash + disturbance groups + grid field (:580-695)
        |
        v  per tree, per frame
 CCustomShaderEffectTree::Update ......... game/shaders/CustomShaderEffectTree.cpp:642-908
   EvaluateWind() -> WIND.GetLocalVelocity(tree top, true,false,false,true) (:1091-1107)
   WindSmoother: 3 control points, 0.5 s, Bezier  (h:298-336 ; cpp:1671-1687)
   SetWindVector(): 4 wind vectors + w packing        (:1690-1751)
   avg wind strength -> c231                         (:889)
        |
        v  per drawable
 SetBranchBendAndTriWaveMicromovementParams() ....... :1840-1891 (call :1316)
   c185-c188 branchBendEtc_WindVector[4]   (w = blend, freq1, freq2, phase)
   c189 soft clamp / alpha-card stiffness
   c190 under-water plane     c191-192 AABB + 1/diag + hasSfxWind
   c193-194 SFX modulation
   c218 worldPlayerPos + per-tree phase                (:1235-1243)
        |
        v
 tree VS ................................ trees_common.fxh:1351-1439
   c17.x global timer = 2*pi*seconds   common.fxh:864-865 ; renderThread.cpp:607
   vcol -> GetWindMovementColour()     trees_common.fxh:1086-1093
   painted amp / phase / stiffness    trees_windfuncs.fxh:154-180
   3 smoothed triangle basis waves     (:127-151, :165-177)
   low/high wind blend                (:175)
   4-vector gust rose                 (:294-306)
   SFX 3D wind texture (SM4+)          (:309-338)
   soft clamp                         (:346-360)
   pivot bend (length preserving)      (:381-404, foliage :407-440)
   under-water blend old/new          trees_common.fxh:1185-1213
```

### 1.2 Grass (two independent paths)

```
 [A] per-vertex shader "uMovement" (wobble, not wind direction)
   c84.z umTimer = 2*pi*seconds          PlantsGrassRenderer.cpp:2259 ; grass_regs.h:33-34
   c87 uMovementParams (scaleH,scaleV,freqH,freqV) default 0.05/0.05/0.2125/0.2125
                                        grass.fx:216-227 ; grass_regs.h:39-40
   per-instance um_param overrides c87   PlantsGrassRenderer.cpp:3717-3726
   vcol: r = amp H, g = phase (0..1 -> 2*pi), b = 1-amp V
   pos += sin(timer*freq + phase) * (ampH, ampH, ampV)     grass.fx:682-697

 [B] whole-plant bend (the actual wind direction response)
   RAGE: WIND.GetGlobalVelocity(AIR) -> |v.xy| -> response 1.5..22 m/s
         -> strength 0.75 -> smoothed 0.97/frame
                                        PlantsMgr.cpp:132-140, 4475-4516
   ours: CWeather::Wind + 16-entry SA table -> bending
                                        PC_PlantsMgr.cpp:335-365
   -> CGrassRenderer::SetGlobalWindBending   PC_GrassRenderer.cpp:206-209
   -> matrix at.x/at.y = (1+var*rand)*bend*scale ; *= CWeather::WindDir
                                        PC_GrassRenderer.cpp:498-513

 [C] RAGE grass sample velocity field (not wired into GTA V's CGrassRenderer here)
   grassWind: phVelocityField -> A32B32G32R32F texture pair
                                        rage/suite/src/grass/wind.h:16-68 ; wind.cpp:47-64, 134-242
```

---

## 2. Layer by layer

### 2.1 Weather and timecycle - the only timecycle input

- `CWeather::m_wind` is a **0..1 scalar** built by `CalcWind`: `min + (max-min)*m_windInterpCurr`
  from the weather type's `m_windMin/m_windMax` (`weather.cpp:1054-1059`).
- Height boost: below 50 m nothing, 50..200 m linear, **2x above 200 m**
  (`WEATHER_WIND_MULT_Z_MIN/MAX/VAL = 50/200/2.0`, `weather.cpp:84-86, 1128-1140`).
- Hard cap `m_wind = min(m_wind, 1.0)` (`:1143`).
- `m_windSpeed = m_wind * WEATHER_WIND_SPEED_MAX(12.0) * TCVAR_WIND_SPEED_MULT`
  (`:1145`). `TCVAR_WIND_SPEED_MULT` is **the only timecycle variable that
  touches wind** (`TimeCycle.h:615`, default `1.0`, bank range 0..1,
  `TimeCycle.cpp:730`). There is no timecycle wind *direction* or *gust* var.
- Wind direction is not from timecycle or weather types: `CWind::UpdateWindDir`
  random-walks a target angle (`0.3%` re-target chance per update, `0.05 rad/s`
  step) (`game/game/wind.cpp:45-46, 267-291`). Interiors damp wind by
  `CPortal::GetInteriorFxLevel()` (`wind.cpp:347`).

### 2.2 `phWind` - what "the wind" actually is per frame [V-RAGE]

`phWind` (singleton `WIND`, `wind.h:257-258`) keeps two wind types
(`WIND_TYPE_AIR`, `WIND_TYPE_WATER`, `wind.h:37-42`) and per type:

| Piece | Math | Where |
|---|---|---|
| Base velocity | `speed * (sin(angle), cos(angle), 0)` | `wind.cpp:231-238` |
| Gust velocity | random chance when idle, random full-circle dir, speed `rand(min,max)*speed`, triangular envelope over gust time, then clamped so base+gust <= `maxSpeed` | `wind.cpp:244-289` |
| Global variation | 64-entry direction + magnitude tables indexed by elapsed ms (10/11-bit windows, cosine interpolation), scaled by `speed * globalVariationMult * tableMult` | `wind.cpp:54-76, 296-339` |
| Positional variation | position-seeded random direction, normalized, `* speed * positionalVariationMult`; "fluid" mode seeds from the float product, grid mode from integer coords | `wind.cpp:346-396` |
| Disturbance field | 32x32x8 grid, 1 m cells, s16 fixed point (1/256), 8 batches/frame; fed by ped sphere, vehicle spheres, downwash, explosions, hemispheres, thermals | `windfield.h:25-38, 64 ; wind.cpp:405-562` |

`GetLocalVelocity` sums **base + gust + global variation (position-modulated)
+ positional variation + disturbance groups + grid field** (`wind.cpp:580-695`).
The grid is centred on the focal point (player shifted 10 m away from the
camera horizontally, +1 m Z) (`wind.cpp:329-340`, `windfield.h:204-209`). `GetGlobalVelocity` is just
`base + gust + global variation` (`:567-575`).

### 2.3 Tree C++ - query, smooth, gust rose, upload [V-RAGE]

Per tree instance, `CCustomShaderEffectTree::Update`:

1. **Per-tree phase** `m_umPhaseShift` from world position:
   `((u32(|x*10|)&0x7f) + (u32(|y*10|)&0x7f))/255 - 1` in `[-1,1]`
   (`CustomShaderEffectTree.cpp:334-343`). 10 cm quantisation, 12.8 m wrap.
   Sent to the shader as `c218.w` (`:1235-1243`).
2. **Wind query** at the tree top (`entityPos + bbox.max.z * Z`):
   `WIND.GetLocalVelocity(pos, wind, true, false, false, true)` - wind-field
   disturbance on, global disturbances off, grid field on (`:1091-1107`).
   Far trees fall back to distance-gated queries or `GetGlobalVelocity`
   (distance tiers 50/40/40/60 m, `:48-67, 838-860`).
3. **Response** to `c231` (`umGlobalOverrideParams`): `|wind|` mapped 2..30 m/s
   to 0..1, `amount = 5`, temporally smoothed with 0.9 (`:48-53, 863-889`).
4. **Smoother**: three control points pushed every **0.5 s** (global update
   counter), evaluated as a quadratic Bezier at the normalized time
   (`CustomShaderEffectTree.h:298-336`, `.cpp:1671-1687`). Missed updates are
   back-filled with randomized synthetic points (`:1113-1132, 686-708`).
5. **Gust rose** (`SetWindVector`, `:1690-1751`): vector 0 is the smoothed
   wind; vectors 1..3 are the same wind with random direction offsets
   (`range 0.268`) scaled `1.0/0.862/0.754`. `.w` lanes carry:
   `windVectors[0].w = umBlend` (wind speed 0..3.5 m/s), `[1].w/[2].w = 0.123/0.074`
   blend frequencies, `[3].w = m_umPhaseShift`.
6. **Upload** (`:1840-1891`): `c185-c188` wind vectors, `c189` soft clamp
   (`20 m/s`, 99% unrestricted, alpha-card stiffness 0.7), `c190` under-water
   plane, `c191-c192` AABB min / 1/diagonal / has-SFX-wind, `c193-c194` SFX
   modulation. These are `grcEffect::SetGlobalVar` writes into the shared `b11`
   buffer - i.e. real shader *globals* re-written per tree drawable.

The SFX gust texture is a **4x4x4 `A32B32G32R32F` 3D texture**, multi-buffered
(`CSE_TREE_MAX_TEXTURES` = `MAX_GPUS+1` on PC, 2 elsewhere), 8-entry
per-entity cache, filled
with `WIND.GetLocalVelocity_DownwashOnly` over the tree AABB, temporally
eased with a max acceleration (`:2106-2137, 2159-2211`; `trees_shared.h:19-20`).

### 2.4 Tree shader - registers, phase fields, waves [V-RAGE]

Constant buffer `b11` (`tri_uMovment_and_branch_bend_shared`,
`trees_windfuncs.fxh:36-114`):

| reg | content | alias |
|---|---|---|
| c185 | `branchBendEtc_WindVector[0]` xyz main wind, w = low/high blend | `triuMovement_umHighLowBlend` |
| c186 | wind vector 1, w = blend wave freq 1 | `branchBend_Freq1` |
| c187 | wind vector 2, w = blend wave freq 2 | `branchBend_Freq2` |
| c188 | wind vector 3, w = per-tree global phase shift | `triuMovement_GlobalPhaseShift` |
| c189 | soft clamp x/y, alpha-card global stiffness z | `branchBend_WindSpeedUnrestricted`, `...SoftClampZone` |
| c190 | under-water plane xyz, offset w | `branchBendEtc_UnderWaterTransition_*` |
| c191-c192 | AABB min + has SFX wind, 1/AABB diag | `branchBend_AABBMin`, `...HasSfxWind`, `...OneOverAABBDiagonal` |
| c193 | SFX eval modulation freq xyz, displacement amp w | |
| c194 | SFX value modulation proportion x | |

Separately `b9` carries `c218` = player pos + per-tree phase
(`trees_common.fxh:201-204`) and `c231` = um override (`:265-269`).
The global timer is `c17.x` from `globalScalars2` (`common.fxh:864-865`), set
once per frame as `2*pi*seconds` (`renderThread.cpp:607`).

**Per-vertex fields** (`GetWindMovementColour`, `trees_common.fxh:1086-1093`,
with `USE_ERIKS_TEMP_UMOVEMENT_COLOURS = 1`, `trees_windfuncs.fxh:11`):
`return IN.Diffuse.bgbr` - so the *effective* channels are
**blue = amplitude H and V, green = phase, red = stiffness** (the naive
"r/g/b/a = H/phase/V/stiffness" mapping is not what the PC path reads).
`ComputeMicromovement` (`:154-180`): `phase = abs(green + c188.w)`, three
smoothed triangle waves summed (freq/amp low vs high per wave), blended by
`c185.w`, then applied along the sign-corrected model normal (horizontal xy,
vertical z). Stiffness `1-exp(-s*adjust)` (`:205-223`). Branch bend rotates the
vertex about `PivotHeight` and renormalizes to the original radius (`:381-404`).

**SFX gust field**: `CalculateSfxWindVector` samples the 3D texture at
`(pos - AABBMin) * 1/diag` (`:309-322`); `CalculatePhaseBasedSfxWind` offsets
the sample by phase-driven triangle waves and scales the value (`:325-338`).
Both are inside `__SHADERMODEL>=40` guards (`:22, 311`) - **not available on
SM3.0/vs_3_0**, which matters for us.

**Soft clamp** `ApplySoftClamp` (`:346-360`): below `unrestricted*stiffness`
linear; above it `zone*(1-exp(-k)) + unrestricted` - a saturating spring.

### 2.5 Grass - two real paths plus one unwired sample path [V-RAGE]

- **Per-vertex wobble** `grass.fx:682-697`: `sin(umTimer*freq + vcol.g*2*pi)`
  with `amp = vcol.r * scaleH` (H), `(1-vcol.b)*scaleV` (V). Timer `c84.z =
  2*pi*seconds` (`PlantsGrassRenderer.cpp:2243-2262`), params `c87` (default
  `0.05, 0.05, 0.2125, 0.2125`, `grass.fx:216-227`), per-instance override
  (`PlantsGrassRenderer.cpp:3717-3726`). Collisions: player sphere + up to 4
  vehicle capsules (`grass.fx:704-741`).
- **Whole-plant bend** (this one follows wind direction):
  `CPlantMgr::CalculateWindBending` reads `WIND.GetGlobalVelocity(AIR)`, takes
  the XY magnitude, maps `1.5..22 m/s` to a response, scales by `0.75`,
  normalizes, and exponentially smooths at `0.97` per frame
  (`PlantsMgr.cpp:132-140, 4475-4516` in the GTA V original).
  `CGrassRenderer::SetGlobalWindBending` stores it (`PC_GrassRenderer.cpp:206-209`
  in ours; GTA V `PlantsGrassRenderer.cpp:1375-1395`) and the draw multiplies
  the plant matrix by it plus per-plant scale/variation and `WindDir`
  (`PC_GrassRenderer.cpp:498-513`).
- **`grassWind` velocity field** (`rage/suite/src/grass/wind.*`): a
  `phVelocityField` (resolution set by caller) copied into two
  `A32B32G32R32F` textures (`wind.cpp:47-64`), fed by constant wind on the
  borders plus random cone gusts (`:134-242`), consumed by the RAGE grass
  sample (`grassManager::SetWind/GetWind`, `manager.cpp:326-335`, per-patch
  upload `manager.cpp:413-418`; `field.cpp:1559-1563`). GTA V's
  `CGrassRenderer` does **not** use it in this source drop.

### 2.6 The global clock

Both tree and grass `uMovement` timers are `2*pi*seconds`:
`CShaderLib::SetGlobalTimer` (`ShaderLib.cpp:1164-1172`) is called once per
frame in `renderThread.cpp:607`, while grass gets the same value independently
through `c84.z` (`PlantsGrassRenderer.cpp:2259`). Frequencies are tuned around
this (tree waves ~0.01..0.11 -> 9..100 s periods; grass 0.2125 -> ~4.7 s).

---

## 3. Constants list (file:line)

Paths relative to `GT`; `P:` = project root. Shader files under
`game/shader_source/Vegetation/{Trees,Grass}` (and `game/shader_source/common.fxh`)
are cited by basename.

### 3.1 Weather + timecycle

| Constant | Value | Where |
|---|---|---|
| `WEATHER_WIND_SPEED_MAX` | 12.0 | `game/game/weather.cpp:87` |
| `WEATHER_WATER_SPEED_MAX` | 5.0 | `game/game/weather.cpp:88` |
| height wind boost | 50 m start, 200 m full, 2x | `game/game/weather.cpp:84-86, 1128-1140` |
| wind cap | 1.0 | `game/game/weather.cpp:1143` |
| `m_windSpeed` | `m_wind*12*wind_speed_mult` | `game/game/weather.cpp:1145` |
| `TCVAR_WIND_SPEED_MULT` | default 1.0, UI 0..1 | `game/timecycle/TimeCycle.h:615`, `TimeCycle.cpp:730` |
| weather-type wind | `lerp(m_windMin,m_windMax,m_windInterpCurr)` | `game/game/weather.cpp:1054-1059` |
| state fields | `m_wind`, `m_windSpeed`, `m_waterSpeed` | `game/game/weather.h:473-476` |

### 3.2 `CWind` -> `phWind`

| Constant | Value | Where |
|---|---|---|
| direction re-target chance | 0.3% per update | `game/game/wind.cpp:45, 280` |
| direction step | 0.05 rad/s | `game/game/wind.cpp:46, 287-289` |
| gust low band | chance 2%, speed 0.5..1.0x, time 2..3 s | `game/game/wind.cpp:50-54` |
| gust high band | chance 50%, speed 0.8..1.2x, time 1..2 s | `game/game/wind.cpp:56-58` |
| gust high fade threshold | 0.5 | `game/game/wind.cpp:62, 399-409` |
| global variation | mult 0.25, sin/cos pos 0.5, time 12 | `game/game/wind.cpp:65-69` |
| positional variation | mult 0.1, fluid true | `game/game/wind.cpp:72-73` |
| base velocity | `speed*(sin angle, cos angle, 0)` | `rage/base/src/pheffects/wind.cpp:235-236` |
| gust clamp | base+gust <= `maxSpeed` | `rage/base/src/pheffects/wind.cpp:276-284` |
| variation tables | 64 entries dir + mult | `rage/base/src/pheffects/wind.cpp:54-76` |
| variation indexing | ms>>11 / ms>>10, cosine interp | `rage/base/src/pheffects/wind.cpp:296-339` |
| positional hash | position-seeded random dir | `rage/base/src/pheffects/wind.cpp:346-396` |
| global velocity | base+gust+variation | `rage/base/src/pheffects/wind.cpp:567-575` |
| local velocity | + variation + disturbances + grid | `rage/base/src/pheffects/wind.cpp:580-695` |
| wind grid | 32x32x8, 1 m cells, 8 batches | `rage/base/src/pheffects/windfield.h:25-38` |
| grid fixed point | s16, scale 1/256 | `rage/base/src/pheffects/windfield.h:64` |
| grid origin | focal point minus half extents | `rage/base/src/pheffects/windfield.h:204-209` |
| `WindSettings` fields | angle/speed/maxSpeed/variations/gusts | `rage/base/src/pheffects/wind.h:50-70` |
| `WIND` singleton | `g_wind::InstanceRef()` | `rage/base/src/pheffects/wind.h:257-258` |

### 3.2b Disturbance sources (feeding the grid)

| Source | Where |
|---|---|
| player sphere (radius from ped bbox, force 0.2, velocity x0.1) | `game/game/wind.cpp:437-465` |
| vehicle spheres / heli downwash / explosions / hemispheres / thermals | same file, `:529-598` (disturbance adders) |
| constants for each (multipliers, falloff 1e6) | `game/game/wind.cpp:98-106` |

### 3.3 Tree C++ (CSE) constants

| Constant | Value | Where |
|---|---|---|
| per-tree phase | `((|x*10|&0x7f)+(|y*10|&0x7f))/255-1` | `game/shaders/CustomShaderEffectTree.cpp:334-343` |
| phase upload | `c218.w` | `game/shaders/CustomShaderEffectTree.cpp:1235-1243` |
| wind query | `GetLocalVelocity(pos, &w, true,false,false,true)` | `game/shaders/CustomShaderEffectTree.cpp:1091-1107` |
| distance tiers | 50 local dist, 40 global dist, 40 ignore, 60 local vel, 20 SFX | `game/shaders/CustomShaderEffectTree.cpp:55-67` |
| wind response | amount 5, vel 2..30, exp 0, influence 0.9 | `game/shaders/CustomShaderEffectTree.cpp:48-53, 863-885` |
| smoother | 3 control points, quadratic Bezier | `game/shaders/CustomShaderEffectTree.h:298-336` |
| smoother interval | 0.5 s | `game/shaders/CustomShaderEffectTree.h:391`; `.cpp:1671-1687` |
| um low/high wind | 0.0 / 3.5 | `game/shaders/CustomShaderEffectTree.h:381-382` |
| gust rose | range 0.268, scales 1.0/0.862/0.754, freqs 0.123/0.074 | `game/shaders/CustomShaderEffectTree.h:384-389` |
| soft clamp | 20.0, unrestricted 0.99 | `game/shaders/CustomShaderEffectTree.h:396-397` |
| under-water range | 1.0 | `game/shaders/CustomShaderEffectTree.h:399` |
| alpha-card stiffness | 0.7 | `game/shaders/CustomShaderEffectTree.h:401` |
| SFX modulation | freq 0.1/0.2/0.3, disp amp 2.0, value mod 0.5, max accel 10 | `game/shaders/CustomShaderEffectTree.h:438-443` |
| basis wave defaults | w1 0.053/0.020/0.043/0.110, w2 0.046/0.019/0.028/0.048, w3 0.079/0.012/0.010/0.029 | `game/shaders/CustomShaderEffectTree.h:493-499`; shader defaults `trees_common.fxh:341-366` |
| pivot / stiffness defaults | pivot 3.15, trunk 2.0..9.06, phase 3.0..15.0 | `game/shaders/CustomShaderEffectTree.h:480-484` |
| wind vector pack | 4 vectors, w = blend/freq1/freq2/phase | `game/shaders/CustomShaderEffectTree.cpp:1690-1751` |
| upload | `c185-c194` | `game/shaders/CustomShaderEffectTree.cpp:1840-1891` |
| SFX texture | 4x4x4 `A32B32G32R32F`, `MAX_GPUS+1` buffers on PC (2 elsewhere), 8-entry cache | `game/shaders/CustomShaderEffectTree.cpp:2106-2137`; `trees_shared.h:19-20` |
| `windGlobalParams` | default `(1,5,5,1)` - collision radii read at type init | `trees_common.fxh:418-431`; `CustomShaderEffectTree.cpp:266-301` |

### 3.4 Tree shader registers

| Register | Content | Where |
|---|---|---|
| `b11 c185-c188` | 4 wind vectors + w packing | `trees_windfuncs.fxh:37, 42-46` |
| `b11 c189` | soft clamp x/y, alpha-card stiffness z | `trees_windfuncs.fxh:38, 48-50` |
| `b11 c190` | under-water plane | `trees_windfuncs.fxh:39, 52-53` |
| `b11 c191-c192` | AABB min/has SFX, 1/diag | `trees_windfuncs.fxh:56-60` |
| `b11 c193-c194` | SFX eval/value modulation | `trees_windfuncs.fxh:61-67` |
| `b9 c218` | world player pos + global phase shift | `trees_common.fxh:201-204` |
| `b9 c231` | um override params | `trees_common.fxh:265-269` |
| `c17.x` | `globalScalars2.x` = um global timer | `common.fxh:864-865`; `game/renderer/renderThread.cpp:607` |
| wave count | 3 basis waves | `trees_shared.h:16` |
| feature switches | branch bend PC/console, alpha-card only, SFX wind | `trees_shared.h:8, 11, 18` |

### 3.5 Grass

| Constant | Value | Where |
|---|---|---|
| `c84` | fade xy, z = `2*pi*seconds` | `grass.fx:196`; `grass_regs.h:33-34`; `game/renderer/PlantsGrassRenderer.cpp:2259` |
| `c87` | `uMovementParams` default 0.05/0.05/0.2125/0.2125 | `grass.fx:216-227`; `grass_regs.h:39-40` |
| per-instance um | `plantInfo um_param` Float16Vec4 | `game/renderer/PlantsGrassRenderer.cpp:3717-3726` |
| vertex channels | r = amp H, g = phase*2pi, b = 1-amp V | `grass.fx:682-697` |
| collision regs | player sphere c81/c83, vehicles c90-c100 + b10/b11/b13/b14 | `grass_regs.h:22-31, 48-100` |
| bend response (RAGE) | 1.5..22 m/s, amount 0.75, smooth 0.97 | `game/renderer/PlantsMgr.cpp:132-140, 4475-4516` |
| bend response (ours) | SA gust table, 0.005/0.008/0.015 bands | `P:src/render/PC_PlantsMgr.cpp:335-365` |
| matrix bend | `(1+var*rand)*bend*scale`, then `* WindDir` | `P:src/render/PC_GrassRenderer.cpp:498-513` |
| velocity field | 2x `A32B32G32R32F` textures, phVelocityField | `rage/suite/src/grass/wind.cpp:47-64, 134-242` |
| grass sample wind | `grassManager::SetWind/GetWind` | `rage/suite/src/grass/manager.cpp:326-335` |
| grass field upload | `GrassWindDirection/Strength` | `rage/suite/src/grass/field.cpp:1559-1563` |

---

## 4. Comparison and candidate matrix rows

### 4.1 Ours today [V-PROJ]

- One global wind scalar + direction from SA weather: `CWeather::Wind`,
  `CWeather::WindDir` (`P:src/render/motion_fx.cpp:181-204`;
  `P:src/render/buildingPipe.cpp:624`).
- `windPos` is a 2D accumulator advanced by `0.01*(1+WindDir)` per ms
  (`P:src/core/main.cpp:94, 2118-2121`) - it is a noise scroll, not a wind
  velocity.
- PS2/Xbox building wind VS: 2D smoothstep value noise on
  `windPos + position.xy`, displacing x/y by the same amount and z by 0.3x
  (`P:shaders/vs/ps2BuildingWindVS.hlsl:44-49`; hash/lattice
  `P:shaders/include/WindHash.hlsl:27-45`). No per-vertex phase, no painted
  amplitude/stiffness.
- CPU tree tilt: 16-entry SA gust table + per-atomic seed, rigid object-space
  tilt of the whole atomic (`P:src/render/motion_fx.cpp:97-107, 170-205,
  279-332`).
- VS constants: `c21` windPos + object pos, `c22 = 2.0 + 1.5*Wind`,
  `c23 = {0.12 height scale, gust phase, 0.35*Wind gust amp, enable}`
  (`P:src/render/buildingPipe.cpp:615-628`;
  `P:src/render/motion_fx.cpp:399-414`; contract `P:src/render/treeWind.h:45-56`).
- Grass: rigid per-plant matrix bend from `CalculateWindBending`, which itself
  reimplements SA's `CEntity::ModifyMatrixForTreeInWind` table
  (`P:src/render/PC_PlantsMgr.cpp:335-365`; `P:src/render/PC_GrassRenderer.cpp:498-513`).
- **No timecycle wind multiplier, no wind field, no gust rose, no per-vertex
  painted wind data, no smoothing.**

### 4.2 Candidate rows

Verdict vocabulary: PARITY / DIFFERENT-APPROACH / RAGE-BETTER / CE-BETTER /
GAP. Effort S/M/L. Rows V2-B1..B5 in `veg-V2-bend.md` cover the bend math; the
rows below are the wind *system* around it (source, field, smoothing, grass) so
they do not duplicate. In the `ours` column, unprefixed files are under `P:`.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V6-W1 | Timecycle wind-speed multiplier | `m_windSpeed = m_wind*12*TCVAR_WIND_SPEED_MULT` (`weather.cpp:1145`); var declared `TimeCycle.h:615`, default 1.0 `TimeCycle.cpp:730` | no timecycle layer; wind vector from EnvState/script (`3dEngine.cpp:239`; `3dEngineLoad.cpp:1305-1306`) (per veg-C4) | reads SA `CWeather::Wind` only (`buildingPipe.cpp:624`; `motion_fx.cpp:181-204`); no multiplier | GAP | S |
| V6-W2 | Wind direction + gust evolution | random-walk direction 0.3% chance/frame, 0.05 rad/s (`wind.cpp:267-291`); triangle gusts (`wind.cpp:244-289`, constants `:45-73`); 64-entry variation tables (`wind.cpp:54-76, 296-339`) | one global Vec3 + wind areas, no gust model (`3dEngine.cpp:239, 2962-3014`) (per veg-C4) | fixed `CWeather::WindDir` into lean/bend (`motion_fx.cpp:203-204`; `PC_GrassRenderer.cpp:510-511`) plus `windPos` noise scroll (`main.cpp:2118-2121`) | GAP | M |
| V6-W3 | Spatial wind field / gust variation | 32x32x8, 1 m grid around player, 8 batches, s16 1/256 (`windfield.h:25-38, 64`; `wind.cpp:580-695`) + 4^3 RGBA32F SFX texture per tree AABB in VS on SM4+ (`CustomShaderEffectTree.cpp:2106-2137`; `trees_windfuncs.fxh:309-338`) | 256x256, 1 m 2D grid, R16G16F from wind areas, sampled in VS (`3dEngine.cpp:3272-3276`; `D3DRenderThread.cpp:796-812`; `ModificatorVT.cfi:94-120`) (per veg-C4) | none - one scalar; only per-position VS value noise (`WindHash.hlsl:35-45`; `ps2BuildingWindVS.hlsl:44-49`) | CE-BETTER | L |
| V6-W4 | Temporal smoothing / gust rose | 3 control points every 0.5 s, Bezier (`CustomShaderEffectTree.h:298-336`; `.cpp:1671-1687`); 4 wind vectors bilinear over 2 smoothed triangle waves (`SetWindVector .cpp:1690-1751`; `trees_windfuncs.fxh:294-306`) | per-object 10-frame throttle + temporal lerp, 2 sine waves (`3dEngine.cpp:3362, 3399-3420, 3410-3411`; `D3DHWShader.cpp:7246-7278`) (per veg-C4) | 16-entry SA gust table + per-atomic seed, no smoothing (`motion_fx.cpp:97-107, 170-205`) | GAP | M |
| V6-W5 | Grass per-vertex painted wind phase | `sin(timer*freq + vcolG*2pi)`, amps from vcol R/B and per-instance `c87` (`grass.fx:682-697`; `grass_regs.h:33-40`) | generic vegetation bending; per-vertex colour only for detail edge/phase/stiffness (`ModificatorVT.cfi:749-752, 798-799`) (per veg-C4) | rigid per-plant matrix bend, no per-vertex phase (`PC_GrassRenderer.cpp:498-513`; `PC_PlantsMgr.cpp:335-365`) | RAGE-BETTER | M |

### 4.3 Reading of the rows

- W1 is the cheapest win: one timecycle read multiplies the existing scalar, and
  it makes vegetation follow the same weather-driven wind as the rest of the
  game (`TimeCycle.h:615`).
- W3 is the expensive one. RAGE's tree SFX field is SM4+ only, so an SM3.0 port
  must either bake per-vertex gust data or use a 2D wind texture sampled in the
  VS (CE's shape). The `phWind` CPU grid is portable as data (32x32x8 s16), but
  the full disturbance system is overkill.
- W4 is mostly data plumbing (4 vectors + 2 blend frequencies) on top of the
  existing `c23` upload; the smoother is ~30 lines.
- W5 is a shader-only change for grass (phase/amp from vertex colour, timer in a
  constant) and can reuse the existing `c84`-style timer slot.
