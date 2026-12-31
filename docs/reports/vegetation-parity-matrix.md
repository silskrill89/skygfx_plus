# Vegetation parity master matrix (VEG-I10)

One consolidated table of every vegetation parity row produced by the research wave.
This file adds no new research: each row is copied from its source report with the
verdict normalised to one vocabulary. Sources: `veg-V1..V8`, `veg-C1..C4`, `veg-C6`,
`veg-O2..O6` (18 reports, 90 feature rows), plus the 12 tree/grass config rows from
`docs/artifacts/parity-matrix.md`. The two base surveys
(`rage-vegetation-terrain.md`, `cryengine-vegetation-terrain.md`) carry no id'd rows;
their content is already folded into the wave rows (V1, V5, V8, C2, C3).

**Totals: 102 rows.** Subsystems: bend/wind 34 · grass/instancing 17 · alpha/cutout 12 ·
lighting/translucency 13 · terrain layers 9 · LOD/impostors 10 · performance 7.
Nothing here was re-verified against the engine sources - the anchors are the ones the
source reports cite.

## Column legend

`id | feature | subsystem | RAGE source | CE source | ours today | verdict | effort | lane/status`

- **id** - the row id exactly as in its source report. Bare ids that collide across
  reports are prefixed with the source tag (`C1-V1` vs `O4-V1` vs `O5-V1`); no row is
  renumbered. Config rows from `parity-matrix.md` keep the INI key as their id.
- **feature** - short name of the technique.
- **subsystem** - expressed by the section heading; not repeated in every row.
- **RAGE source / CE source** - anchors as cited by the source report (GTA V shader
  source, CE5 source). Not re-read for this consolidation.
- **ours today** - what skygfx_plus does now, per the source report.
- **verdict** - normalised to **PORT / ADAPT / FIX / SKIP / DEFER**. The source's own
  verdict is kept in parentheses when it differs (GAP, PARTIAL, ADOPT, CE-BETTER,
  RAGE-BETTER, PARITY, Later, Try, ...). `[best: X]` marks a row where RAGE and CE
  disagree; Section 3 gives the one-line decision.
- **effort** - S/M/L/XL from the sources. Ranges (M-L, S-M) are kept verbatim; `-`
  means the source gives no estimate (all config rows).
- **lane/status** - source report, and `dup of <id>` when the same feature appears in
  several reports. The row is kept, not deleted, so every source id survives.

**Verdict vocabulary**

| verdict | meaning |
|---|---|
| PORT | Reference feature is missing here and the source judged it portable as-is. |
| ADAPT | The idea is right but must be reshaped (SM3.0 limits, data channels, architecture). |
| FIX | An existing feature is wired but wrong, inconsistent or inert. |
| SKIP | Do not implement: architecturally impossible, too costly, or already satisfied. |
| DEFER | Real feature, blocked on content, a prerequisite, or a budget decision. |

**How to append**

1. Add the row to the matching subsystem table, at the bottom, keeping the 8 columns.
2. Never reuse an id. If your id is bare (`V1`) and another report already uses it,
   prefix with your report tag (`C5-V1`).
3. Mark a row that repeats an existing feature with `dup of <id>` in lane/status
   instead of dropping it.
4. If the row changes the top-20 ranking, update Section 4 as well.
5. Do not add a row here without a source report - this file is a consolidation, not
   a research lane.

**Known gap in the sources:** `veg-C5-*.md` does not exist in `docs/reports` (C1, C2,
C3, C4 and C6 do). Nothing in this matrix comes from a C5 lane.

---

## 2.1 Bend / wind (34)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| VEG-01 | Per-vertex tree branch bend with painted stiffness | Pivot bend + 3 smoothed triangle basis waves + stiffness from vcol.a, length-preserving (`trees_windfuncs.fxh:127-180, 205-223, 381-440`) | `_DetailBending` vcol R/G/B, 4 tri waves; `_MainBending` renormalises length (`ModificatorVT.cfi:722-804`) | Rigid CPU object lean + height mask only (`motion_fx.cpp:157-205`; `treeWind.h:47-56`) | **PORT** | M-L | O6 · canonical tree-bend row (O2-W1, O4-V2, O5-V2 dup) |
| V2-B1 | Per-vertex painted stiffness | vcol A through `1-exp(-s)` (`trees_windfuncs.fxh:205-223`) | vcol B inverted at `:799` (`ModificatorVT.cfi:798-799`) | None; global height mask `c23.x` (`motion_fx.cpp:406`) | **PORT** (GAP) | M | V2 · C6-02, O2-W2 dup |
| V2-B2 | Wind basis / gust field | 4-vector bilinear over 2 smoothed triangle waves (`trees_windfuncs.fxh:294-306`) | Per-object `GetWind(bbox)` (`3dEngine.cpp:3386`) | Single scalar `k` from a 16-entry table (`motion_fx.cpp:181-193`) | **PORT** (GAP) | M | V2 · V6-W4 (gust-rose half) dup |
| V2-B3 | Phase source | vcol G + global `c218.w` + normal fallback (`trees_common.fxh:202-204`; `trees_windfuncs.fxh:158, 184-189`) | vcol G + `dot(worldPos,2)` (`ModificatorVT.cfi:774-776`) | Per-atomic pointer seed (`motion_fx.cpp:179`) | **PORT** (GAP) | S | V2 · C6-03, O2-W3 dup |
| V2-B4 | Length-preserving pivot bend | Sphere re-normalise about `PivotHeight=3.15` (`trees_windfuncs.fxh:392-401`) | `normalize()*fLength` about the origin (`ModificatorVT.cfi:733-738`) | Rigid orthonormal tilt, no pivot/bend (`motion_fx.cpp:303-332`) | **PORT** (GAP) `[best: RAGE]` | M | V2 · C2-5 dup |
| V2-B5 | Soft clamp / wind-speed spring | `ApplySoftClamp` exponential spring (`trees_windfuncs.fxh:346-360`) | `max/(max+len)` + view attenuation (`3dEngine.cpp:3366, 3394-3395`) | None | **PORT** `[best: CE]` | S | V2 · VEG-03, VW-03, O2-W4 dup |
| VEG-10 | 3D SFX wind field with phase modulation | `tex3Dlod` of a 4^3 noise field over the AABB, phase-modulated (`trees_windfuncs.fxh:309-338, 55-68`) | Per-object `GetWind(bbox)` (`3dEngine.cpp:3386`) | Single global wind scalar + per-atomic seed | **ADAPT** (PARTIAL) `[best: CE]` | M | V1 · vs_3_0 3D VTF not dependable; `WindHash.hlsl` noise is the substitute |
| V6-W1 | Timecycle wind-speed multiplier | `m_windSpeed = m_wind*12*TCVAR_WIND_SPEED_MULT` (`weather.cpp:1145`) | No timecycle layer; wind from EnvState/script (`3dEngine.cpp:239`) | Reads SA `CWeather::Wind` only (`buildingPipe.cpp:624`) | **PORT** (GAP) | S | V6 |
| V6-W2 | Wind direction + gust evolution | Random-walk direction + triangle gusts + 64-entry variation tables (`wind.cpp:267-291, 244-289, 54-76`) | One global Vec3 + wind areas, no gust model (`3dEngine.cpp:239, 2962-3014`) | Fixed `WindDir` + `windPos` noise scroll (`motion_fx.cpp:203-204`; `main.cpp:2118-2121`) | **PORT** (GAP) `[best: RAGE]` | M | V6 |
| V6-W3 | Spatial wind field / gust variation | 32x32x8 grid + 4^3 SFX texture in VS on SM4+ (`windfield.h:25-38`; `CustomShaderEffectTree.cpp:2106-2137`) | 256x256 1 m 2D grid, R16G16F, sampled in VS (`3dEngine.cpp:3272-3276`; `D3DRenderThread.cpp:796-812`) | None - one scalar; only VS value noise (`WindHash.hlsl:35-45`) | **PORT** (CE-BETTER) `[best: CE]` | L | V6 · VW-01 dup |
| V6-W4 | Temporal smoothing / gust rose | 3 control points every 0.5 s, Bezier; 4 wind vectors (`CustomShaderEffectTree.h:298-336`; `trees_windfuncs.fxh:294-306`) | 10-frame throttle + temporal lerp, 2 sine waves (`3dEngine.cpp:3362, 3399-3420`) | 16-entry SA gust table + pointer seed, no smoothing (`motion_fx.cpp:97-108, 170-205`) | **PORT** (GAP) `[best: RAGE rose / CE smoothing]` | M | V6 · dup of V2-B2 |
| C1-V3 | Vertex-colour detail bending | Wind-bent foliage (ref.) | `ModificatorVT.cfi:749-804` | None; grass wind CPU-side (`PC_GrassRenderer.cpp:504`); ALU noise only in the building VS | **ADAPT** | L | C1 · dup of C2-4 |
| C1-V4 | Main wind bending | Wind sway (ref.) | `ModificatorVT.cfi:94-120, 722-742` | CPU tree lean (`motion_fx.cpp:157-224`); `treeWind` hook | **ADAPT** | M | C1 · dup of C2-1 |
| C2-1 | Height-weighted main bend along wind dir | Pivot bend, length-preserving (`trees_windfuncs.fxh:381-404`) | `fBF=(z·strength)²; p.xy += windDir·fBF` (`ModificatorVT.cfi:727-731`) | None per-vertex; whole-object lean (`motion_fx.cpp:170-205`) | **PORT** `[best: CE first, RAGE target]` | S | C2 |
| C2-2 | Multi-frequency triangle stack | 3 smoothed bipolar waves + low/high blend (`trees_shared.h:16`; `trees_windfuncs.fxh:127-180`) | 4 raw abs triangles at 1.975/0.793/0.375/0.193 (`ModificatorVT.cfi:783-784, 656-659`) | One 2D smoothstep value-noise lattice (`WindHash.hlsl:35-45`) | **PORT** `[best: RAGE waveform]` | S-M | C2 · VW-05, O2-W5 dup |
| C2-3 | Edge/leaf motion along horizontal normal | `normalToUse.xy` with `sign(n.z)` fix (`trees_windfuncs.fxh:154-180`) | `p.xy += edgeSum·R·leafAmp·n.xy` (`ModificatorVT.cfi:790`) | Fixed diagonal `(1,1,0.3)` translate (`ps2BuildingWindVS.hlsl:47-49`) | **PORT** | S-M | C2 · xbox VS has NORMAL; ps2 VS input does not |
| C2-4 | Painted branch stiffness + vertical branch motion | Vertex alpha stiffness; foliage `k=min(r,b)`; pivot bend (`trees_windfuncs.fxh:205-223, 407-440`) | `p.z += branchSum·(1-B)·branchAmp` (`ModificatorVT.cfi:790, 799`) | No branch term, no painted channels; only day-alpha mask (`ps2BuildingWindVS.hlsl:37`) | **PORT** | M | C2 · needs a colour-channel decision (SA COLOR0/1 are prelit) |
| C2-5 | Length-preserving displacement | `bentOffset·(originalLen/bentLen)` around pivot (`trees_windfuncs.fxh:381-404`) | `p = normalize(p')·\|p\|` (`ModificatorVT.cfi:733-738`) | None (additive translate; rigid CPU rotation) | **PORT** | S | C2 · dup of V2-B4 |
| VW-01 | Spatial gust field | 3D SFX wind texture over AABB (`trees_windfuncs.fxh:309-322`) | 256x256 m 2D grid from wind areas, R16G16F (`3dEngine.cpp:3272-3276`) | None - global scalar + pointer seed (`motion_fx.cpp:167-188`) | **PORT** (CE-BETTER) `[best: CE]` | M | C4 · dup of V6-W3 |
| VW-02 | Per-object wind query | Implicit via per-vertex constants | `GetWind(bbox)` each 10 frames (`3dEngine.cpp:3362-3386`) | Per-object lean only, no query (`motion_fx.cpp:252-293`) | **PORT** (CE-BETTER) | S | C4 |
| VW-03 | Soft clamp of wind amplitude | Exponential saturating spring (`trees_windfuncs.fxh:346-360`) | `x*2/(2+abs x)` per object and grid cell (`3dEngine.cpp:3159-3161, 3247-3249, 3393-3394`) | Hard ±0.25 sanity band (`motion_fx.cpp:149`) | **ADAPT** (PARITY) `[best: CE]` | S | C4 · dup of V2-B5 |
| VW-04 | Distance attenuation | Not in the wind function | Linear to `maxViewDist*e_WindBendingDistRatio` (`3dEngine.cpp:3366`) | None | **PORT** (CE-BETTER) | S | C4 |
| VW-05 | Two-wave animation | 3 smoothed triangle basis waves, per-vertex phase (`trees_windfuncs.fxh:127-180`) | 2 sine waves at f and 1.125f + 4 detail tri waves (`D3DHWShader.cpp:7246-7278`) | Single noise translate / static tilt (`ps2BuildingWindVS.hlsl:44-49`) | **PORT** (RAGE-BETTER) `[best: RAGE]` | M | C4 · dup of C2-2 |
| O2-W1 | Per-vertex bend (trunk planted, canopy curves, length preserved) | Pivot branch bend, offset re-normalised (`trees_windfuncs.fxh:381-404`) | `_MainBending` z² then `normalize(v)*length` (`ModificatorVT.cfi:722-742`) | Rigid local tilt of WVP or `at.x/.y` overwrite (`motion_fx.cpp:278-393`); old pipes rigidly translate | **PORT** (GAP) `[best: RAGE]` | M | O2 · dup of VEG-01 |
| O2-W2 | Painted stiffness / height mask | vcol alpha -> `1-exp(...)` (`trees_windfuncs.fxh:205-223`) | vcol B stiffness, inverted (`ModificatorVT.cfi:749-752, 795-804`) | `c23.x` documented but never uploaded/read (`treeWind.h:50-56`; `motion_fx.cpp:398-414`); VS mask is `1-DayColor.a` | **FIX** (GAP) | S-M | O2 · dead contract; painted mask dup of V2-B1 |
| O2-W3 | Per-vertex / per-instance phase | vcol G + `c218.w` (`trees_common.fxh:202-204`) | `dot(vPos, fBranchPhase)` + `dot(worldPos, 2)` (`ModificatorVT.cfi:774-776`) | Pointer seed in CPU lean (`motion_fx.cpp:179`); VS uses `windPos + LTM pos` | **ADAPT** (PARTIAL) | S | O2 · dup of V2-B3 |
| O2-W4 | Gust field + soft clamp + distance attenuation | SFX texture + `ApplySoftClamp` (`trees_windfuncs.fxh:309-360`) | `GetWind(bbox)` + `max/(max+\|v\|)` + view fade + smoothing (`3dEngine.cpp:3366-3422`) | Single `CWeather::Wind` scalar, hard ±0.25 cap | **PORT** (GAP) `[best: CE]` | S | O2 · dup of V2-B5/V6-W3 |
| O2-W5 | Multi-wave / direction-consistent sway | 3 smoothed waves, low/high blend (`trees_windfuncs.fxh:127-180`) | 4 tri waves, 2 phase streams, edge along normal.xy (`ModificatorVT.cfi:780-790`) | 1 table-lerp wave or 1 value-noise; VS ignores `WindDir`, x==y displacement | **PORT** (PARTIAL) `[best: CE direction]` | S-M | O2 · dup of C2-2 |
| O4-V2 | Tree branch-bend wind in PBR VS | Branch bend around pivot, stiffness vcol alpha, soft clamp (`trees_windfuncs.fxh:381-440`) | Detail + main bending, edge along normal xy (`Vegetation.cfx`) | PBR VS has no wind; CPU tilt is the substitute; `treeWind.cpp` is alpha-profile only | **PORT** (ADOPT) | M | O4 · dup of VEG-01 |
| O5-V2 | Tree branch bend with painted stiffness | Branch bend + 3 waves, vcol alpha stiffness (`trees_windfuncs.fxh:127-151, 205-223, 381-440`) | `_MainBending` + `_DetailBending`, ~30 ALU (`ModificatorVT.cfi:722-804`) | Rigid object tilt or 2D noise translate (`motion_fx.cpp:166-205`; `ps2BuildingWindVS.hlsl:40-49`) | **PORT** (GAP) | M (CE) / M-L (RAGE) | O5 · dup of VEG-01 |
| treeWind | Config toggle for the tree-sway hook | n/a | n/a | Default 0; parity matrix says menu/plumbing only (`debugmenu_ui.cpp:2161`), while O2/O6 note the 0x534E90 hook installs at startup when 1 (`main.cpp:5658-5661`) | **FIX** | - | parity-matrix §46 · sources disagree on wiring status |
| C6-02 | Vertex-colour bend masks | vcol R/G/B/A = hAmp/phase/vAmp/stiffness (`trees_windfuncs.fxh:154-180`) | vcol R edge / G phase / B stiffness / A branch amp (`ModificatorVT.cfi:749-752, 798-799`) | Prelit RGBA only; day alpha is the wind mask (`ps2BuildingWindVS.hlsl:36-38`) | **ADAPT** (PARTIAL) | S | C6 · dup of V2-B1 |
| C6-03 | Per-object / per-vertex wind split | Global `c218.w` + per-vertex phase (`trees_common.fxh:202-204`) | `DecodeBending` hoists freq/scale to CB; per-vertex phase + one sin (`ModificatorVT.cfi:94-120`) | Pointer seed + one global scalar (`motion_fx.cpp:179`) | **PORT** (GAP) | M | C6 · dup of V2-B3 |
| VEG-03 | Wind soft clamp + distance attenuation | `ApplySoftClamp` (`trees_windfuncs.fxh:346-360`) | `max/(max+len)` + attenuation + smoothing (`3dEngine.cpp:3366, 3394-3395, 3410-3411`) | None - raw lean | **PORT** | S | O6 · dup of V2-B5 |

## 2.2 Grass / instancing (17)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| V3-1 | Terrain-normal orientation | Per-instance 2-byte normal, z-up slerp by `gOrientToTerrain` (`grass_batch.fx:910-918`) | Not covered by the CE lane | Identity basis, no orientation (`PC_GrassRenderer.cpp:469-479`) | **PORT** | S | V3 |
| V3-2 | Wind bend quality (phase, length) | Per-instance seed/phase, matrix-row shear (`grass_batch.fx:984-995`; `PlantsGrassRenderer.cpp:2967-2973`) | `_MainBending` renormalises length (`ModificatorVT.cfi:722-742`) | `at.xy` shear, no phase, row not renormalised (`PC_GrassRenderer.cpp:498-513`) | **ADAPT** (PARTIAL) `[best: CE]` | S | V3 · hash phase + normalise row |
| V3-3 | Per-vertex micro-movement | Vcol-weighted sine, painted amp/phase (`grass.fx:682-697`) | Per-vertex detail bending, 4 tri waves, painted masks (`ModificatorVT.cfi:754-793`) | Rigid matrix shear only | **PORT** | M | V3 · needs a grass VS; VEG-C3-03 dup |
| V3-4 | Player/vehicle collision deformation | Sphere + 4 vehicle capsules in VS (`grass.fx:583-635, 704-741`) | None (physics foliage separate) | None | **PORT** (CPU first) | S | V3 · O5-V3 dup |
| V3-5 | Instanced batch draw | SM4+: 256-instance CB buckets + CS cull (`BatchCS.fxh:241-360`); D3D9: per-plant draw (`PlantsGrassRenderer.cpp:4205-4222`) | Instancing not covered by the CE lane | Per-plant `RpAtomicRender` (`PC_GrassRenderer.cpp:412-520`) | **DEFER** | L | V3 · parity with RAGE-D3D9 already |
| VEG-08 | Fur-shell grass (8 shell layers, per-layer height clip) | 8-pass shells, height-map clip, stipple dither, feet collision, normal map (`grass_fur.fx:153-234, 401-529`; `grass_fur_lod.fx:144-349`) | None documented | None - grass is one quad layer | **PORT** (multi-pass only) | M-L | V1 · GS variant is SM5; gate behind a quality setting |
| V6-W5 | Grass per-vertex painted wind phase | `sin(timer*freq + vcolG*2pi)`, amps from vcol R/B + per-instance `c87` (`grass.fx:682-697`; `grass_regs.h:33-40`) | Generic bending; vcol only for detail edge/phase/stiffness (`ModificatorVT.cfi:749-752, 798-799`) | Rigid per-plant matrix bend, no per-vertex phase | **PORT** (RAGE-BETTER) `[best: CE wave / RAGE art]` | M | V6 · O4-V1 dup |
| VEG-C3-03 | Per-vertex grass sway | Vcol r/b amp, g phase, per-instance params, `sin` (`grass.fx:682-697`) + collision (`:704-741`) | 4 triangle waves, height-scaled speed, painted stiffness (`ModificatorVT.cfi:749-790`) | Rigid per-plant matrix bend, no phase/frequency | **PORT** | M | C3 · dup of V3-3 |
| C6-04 | Per-vertex grass lighting + packed normal | Per-plant sin + collisions in VS (`grass.fx:682-741`) | `frontLight=saturate(dot(sun,N))` in VS; `normal.z*0.25+0.75` in Color0.z (`Vegetation.cfx:447-455, 743`) | No grass VS; lighting left to the standard pipes | **PORT** (GAP) | M | C6 |
| O4-V1 | Per-instance grass wind in VS | Painted wind params (color0 rgba), 3 basis waves + SFX field, soft clamp | Painted masks, 4 tri waves, quadratic main bend, length-preserving | CPU matrix bend per plant; tree CPU tilt; WIND VS only on PS2/Xbox | **PORT** (ADOPT) | M | O4 · dup of V6-W5 |
| O5-V1 | Per-vertex grass sway + per-plant phase | Per-plant `sin`, phase/amp from vcol (`grass.fx:682-697`) | Per-vertex waves, speed × height (`ModificatorVT.cfi:761-763`) | Rigid CPU matrix bend per plant (`PC_GrassRenderer.cpp:498-513`) | **PORT** (GAP) | M | O5 · VEG-02 dup |
| O5-V3 | Grass collision (player + vehicles) | Player sphere + 4 vehicle capsules in VS (`grass.fx:704-741`) | None | None | **PORT** (GAP) | M | O5 · dup of V3-4 |
| VEG-02 | Per-vertex grass sway with per-plant phase | `sin(timer*freq+phase)`, amp vcol r/b, phase vcol.g (`grass.fx:682-697`) | Detail bend, speed scaled by vertex height (`ModificatorVT.cfi:761-763`) | CPU matrix bend, one rigid bend per plant | **PORT** | M | O6 · dup of O5-V1 |
| grassFixPlacement | `fixGrassPlacement` config | n/a | n/a | Default 0; menu/plumbing only (`debugmenu_ui.cpp:294`) | **FIX** | - | parity-matrix §3 · not wired |
| ps2ModulateGrass | Grass colour modulation config | n/a | n/a | Wired in both pipes (`custom_mode.cpp:76`; `iv_mode.cpp:75`) | **SKIP** | - | parity-matrix §3 · already wired |
| grassAddAmbient | Grass ambient config | n/a | n/a | Default 0; menu/plumbing only (`debugmenu_ui.cpp:249`) | **FIX** | - | parity-matrix §3 · not wired |
| grassBackfaceCull | Grass backface cull config | n/a | n/a | Default 1; menu/plumbing only (`debugmenu_ui.cpp:250`) | **FIX** | - | parity-matrix §3 · not wired |

## 2.3 Alpha / cutout (12)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| V4-05 | Soft cutout (SSA dither band / alpha-to-coverage) | `treeAlphaRange (0.1,0.75)` band + SSTAA (`trees_common.fxh:2321-2335, 1804-1896`); billboard stipple (`billboard_nobump.fx:161-181`) | Cutout via alpha test (no leaf-specific anchor) | Binary `discard` (`TreeAlpha.hlsl:135-136`) + FFP test | **PORT** (Try) `[best: RAGE]` | S | V4 · pure PS change: VPOS + 4x4 stipple |
| T0 | Per-material cutout threshold | `AlphaScale*alpha*tex.a` vs `AlphaTest` slider, default ref 0 (`trees_common.fxh:478-494, 1916-1925`) | `clip(diffuse.a - alphaTest)` (`Vegetation.cfx:807-818`) | TAC_CUTOUT forces `GREATER @ 0x60` (`vehiclePipe.cpp:4343-4352`); tree CPU ref/alphamul (`TreeAlpha.hlsl:128-136`) | **PORT** | S-M | V7 · can over-cut fronds |
| T1 | MSAA alpha-to-coverage for leaf cards | SSTAA 4-tap mask via SV_Coverage (`trees_common.fxh:1802-1899, 2988`); grass `AlphaToCoverageEnable` (`PlantsMgr.cpp:1277-1278`) | None - plain clip | None (ps_3_0, no MSAA) | **ADAPT** (SKIP real A2C; PORT dither) `[best: RAGE]` | S (dither) / L (A2C) | V7 · no SV_Coverage in ps_3_0 |
| T2 | Soft LOD fade for foliage | `treeAlphaRange` + checkerboard discard + 2x2 fade (`trees_common.fxh:609-613, 2220-2241`; `common.fxh:3307-3343`) | None | No stipple fade; FFP ref only | **PORT** | S | V7 · 2x2 VPOS dither is cheap; VEG-05 dup |
| T3 | Blend policy for foliage / effect cards | No blend, no alpha write for trees (`trees_common.fxh:561-575`); grass pass1 blend off (`PlantsMgr.cpp:1257-1262`) | Standard alpha blend + clip | `pipeEnterAlphaMode` pins SRCALPHA/INVSRCALPHA + atest TRUE for every draw (`pipelinecommon.cpp:1937-1994`) | **FIX** | M | V7 |
| T4 | Foliage pass assignment and sorting | Dedicated `RPASS_TREE` ascending; fading/alpha descending; trees excluded elsewhere (`renderListGroup.cpp:48-55`; `PostScan.cpp:1633-1647`) | Object-manager LOD, material batching (`Vegetation.cpp:777-789`) | Submission order, no foliage pass; dual-pass gate (`vehiclePipe.cpp:1469`) | **ADAPT** (PARTIAL) | M | V7 |
| C1-V2 | Cap / parallel-view opacity falloff | n/a (ref.) | `Vegetation.cfx:502-509`; `shadeLib.cfi:682-700` | None | **PORT** | S | C1 · ALU-only; needs world pos + normal interpolants |
| O3-VEG-07 | Coverage-based cutout (anti-aliased silhouette) | SSTAA 4 taps along ddx/ddy (`trees_common.fxh:1806-1853`) | Plain `clip()` (`Vegetation.cfx:807-818`) | Single `discard` (`TreeAlpha.hlsl:135-136`) | **PORT** | M | O3 · average 4 taps into alpha or dither |
| O3-VEG-09 | Mip- and distance-stable cutout | Material AlphaTest + SSTAA coverage | `alphaTest` with mipmapped clip | Fixed ref, no mip compensation -> frond speckle (`alpha-defects.md`) | **PORT** | S | O3 · `tex2Dlod`/ddx alpha rescale is ps_3_0-legal |
| O3-VEG-10 | One alpha-test / ambient authority | One material AlphaTest, one ambient source | One `alphaTest`, one ambient | Ref pushed then overwritten by `D3D9RenderDual` (`main.cpp:237-244`) and the PBR classifier (`buildingPipe.cpp:2964-2984`); ambient floor duplicated in 2 TUs | **FIX** | S | O3 |
| VEG-05 | Tree cutout supersampling + leaf translucency | SSTAA 4x + `translucency = saturate(a*2-1)` (`trees_common.fxh:1806-1929`) | Plain clip + back-diffuse/transmittance (`Vegetation.cfx:654-718, 807-818`) | CPU ALPHAREF scale + optional Console PS clip (`treeWind.cpp:227-276`; `TreeAlpha.hlsl:111-139`) | **ADAPT** (PARTIAL/PORT) `[best: RAGE]` | M | O6 · dup of T2 and V4-01 |
| treeFx | Tree alpha/lighting profile config | n/a | n/a | Default 0; wired in `pipelinecommon.cpp:19` (PC/PC+/Console profile) | **SKIP** | - | parity-matrix §46 · already wired |

## 2.4 Lighting / translucency (13)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| V4-01 | Two-sided back-lighting (normal flip + back-face tint) | `dir.fxh:96-103, 158-172`; diffuse `lighting.fxh:1505` | ThinTranslucencyBRDF, leaves `shadeLib.cfi:621-630, 649-677` | None; flatten/lift only (`TreeAlpha.hlsl:140-146`) | **DEFER** (Later) `[best: CE for SM3]` | M | V4 · needs normal + sun dir in the tree PS |
| V4-02 | Leaf SSS transport from shadow thickness | `dir.fxh:29-67, 338-341`; control packed `trees_common.fxh:2032` -> `lighting.fxh:2306` | ThinTranslucencyBRDF `shadeLib.cfi:621-630` | None | **DEFER** (Later) `[best: CE]` | L faithful / M fake | V4 · no shadow-map sample in our forward tree path |
| V4-03 | Wrap (half-lambert) diffuse | `lighting_common.fxh:370-373, 664-670` - sprites only (`ptfx_sprite.fx:15`) | Burley/ThinTranslucency (`cryengine-lighting.md` §1.3) | `Rubber_Vehicle.hlsl:103-104`, `SkinEnhance.hlsl:42-43` only | **SKIP** | S (after V4-01) | V4 · RAGE itself does not wrap leaves |
| V4-04 | Canopy depthness AO + hemisphere ambient | `trees_common.fxh:1415, 2032-2033`; `lighting.fxh:2298-2302`; `lighting_common.fxh:406-466` | Hemisphere sky-light `SkyLightManager.cpp:230-302` | Flat ambient floor (`TreeAlpha.hlsl:147-152`) | **DEFER** (Later) | M | V4 · needs a new channel or texture-luma proxy |
| C1-V1 | Leaf translucency / back-lighting | Foliage uses translucency/SSS (ref.) | `Vegetation.cfx:707-710`; `shadeLib.cfi:649-677`; `CommonZPass.cfi:596-604` | `TreeAlpha.hlsl` exists; `vegetationEnhanceEnable`/`vegetationSSSStrength` have no shader consumer | **PORT** | M | C1 · dup of V4-01 |
| VEG-C3-04 | Grass lighting + translucency | Deferred GBuffer pack with grass bit + ground-colour blend (`grass.fx:1360-1374`) | Per-vertex sun, 0.5 diffuse floor, no specular, back-diffuse transmittance (`Vegetation.cfx:449`; `shadeLib.cfi:664-677`) | Vanilla SA atomic shading; no translucency, no grass-specific PS | **PORT** | S-M | C3 |
| O3-VEG-06 | Leaf translucency / back-light | `translucency = saturate(a*2-1)` into lighting (`trees_common.fxh:1911-1967`) | Back diffuse + transmittance (`Vegetation.cfx:654-718`) | None - opaque card shading (`TreeAlpha.hlsl:139-152`) | **PORT** | S-M | O3 · dup of V4-01; V4 says the per-texture-alpha block is compiled out |
| O3-VEG-08 | View-facing normal flip for foliage | Folded into lighting normals | Flips N toward viewer (`Vegetation.cfx:437-440`) | None - uses VS-lit COLOR0 only | **PORT** | S-M | O3 · needs a normal in PS input |
| O4-V3 | Vegetation translucency / backlight | Subsurface + backlight terms in tree shading | Leaf translucency, normal-view dependency, back shading (`Vegetation.cfx:118-151, 654-718`) | `TreeAlpha` profile + one grass PS; no backlight term | **PORT** (ADOPT) | S | O4 · dup of V4-01 |
| O5-V4 | Leaf translucency + tree cutout quality | SSTAA 4x + translucency from alpha (`trees_common.fxh:1806-1967`) | Plain clip + back-diffuse/transmittance (`Vegetation.cfx:654-818`) | ALPHAREF scale + PS clip (`TreeAlpha.hlsl:111-139`) | **PORT** (PARTIAL) | S-M | O5 · dup of V4-01/T2 |
| vegetationEnhanceEnable | SSS/vegetation enhance toggle | n/a | n/a | `legacy ? 0 : c->...`; wired modern-only (`custom_mode.cpp:124`) | **ADAPT** | - | parity-matrix §14 · no legacy consumer |
| vegetationSSSStrength | SSS strength | n/a | n/a | Wired modern-only (`custom_mode.cpp:125`) | **ADAPT** | - | parity-matrix §14 |
| vegetationAmbientBoost | Ambient boost | n/a | n/a | Wired modern-only (`custom_mode.cpp:126`) | **ADAPT** | - | parity-matrix §14 |

## 2.5 Terrain layers (9)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| V8-1 | Height-based layer blend | `b_i=w_i*pow(w_i*h_i,10); normalize` (`terrain_cb_common.fxh:2280-2289`); diffuse-luma fallback (`Terrain.fxh:737-739`) | Height map shifts midpoint, `pow(blendFac, blendFalloff)` (`shadeLib.cfi:729-733`) | None - scalar mask only (`buildingPipePS.hlsl:251`) | **PORT** (first) `[best: RAGE rule]` | S-M | V8 · VEG-C3-01, VEG-04 dup |
| V8-2 | Weight-map + CPV override | Lookup xyz + implicit 4th, `lerp(map, cpv, cpv.a)` (`terrain_cb_common.fxh:2257-2268`); megatexture normalize (`Terrain.fxh:726-728`) | vcol G layer id + slope projection + distance (`CommonZPass.cfi:197-210`) | `s2.a * vtx luma * maskGain` heuristic (`buildingPipePS.hlsl:233-235`) | **PORT** (partial) | M | V8 · keep s2.a as one channel |
| V8-3 | Blended detail normals | `Σ normal_i*w_i` then world TBN (`terrain_cb_common.fxh:2303-2315`) | Per-layer `NORMAL_MAP` + TBN from layer info (`Terrain.ext:22-31`; `CommonZPass.cfi:184-214`) | None - world normal only for slope (`buildingPipePS.hlsl:239-242`) | **PORT** | S-M | V8 · derivative-based, no new samplers |
| V8-4 | Parallax height + self-shadow | POM march + refine (`terrain_cb_common.fxh:2122-2207`); shadow trace (`:2102-2119`) | OBM/POM material properties (`Terrain.ext:46-69`) | None | **SKIP** `[best: RAGE but fill-rate]` | L | V8 · config flag only if profiling justifies |
| V8-5 | Vegetation-ground coupling | Grass consumes terrain normal `c102` and ground colour `c69` (`grass.fx:247-249, 571-580, 788-790, 1324, 1361`) | Vegetation samples terrain base/normal in the veg PS (`Vegetation.cfx:489-498, 722-725`) | None | **PORT** (ground-colour tint first) | S | V8 |
| VEG-C3-01 | Height-offset terrain blend | Normal alpha as height: `bw *= pow(bw*n.a,10)` then `normalize` (`terrain_cb_common.fxh:2280-2289`) | Height shifts midpoint then pow falloff (`shadeLib.cfi:729-733`) | No height term (`buildingPipePS.hlsl:235, 251-253`) | **PORT** | S | C3 · dup of V8-1 |
| VEG-C3-02 | Detail-layer selection (layer id + slope + distance fade) | Blend-map xyz + w, CPV override, normalised (`terrain_cb_common.fxh:2263-2268`) | Signed vcol G = layer id, dominant-axis weight, `dist^4` fade (`CommonZPass.cfi:194-210`) | Slope/elevation heuristic on the same mask (`buildingPipePS.hlsl:242-251`) | **ADAPT** (PARTIAL) | M | C3 |
| VEG-C3-05 | Terrain layer budget / multi-pass | 4-8 layers in one uber-shader (`terrain_cb_common.fxh:2263-2268`) | 16-slot sector palette (14 layers + hole + undefined), 129 global types, one material per layer, up to 2 alpha passes (`terrain_sector.h:205-214`; `terrain_sector_render.cpp:437-532`) | 1 base + 1 detail at 2 frequencies (`buildingPipePS.hlsl:197-255`) | **SKIP** `[best: CE architecture, RAGE draw cost]` | L | C3 · architectural, not shader-limited |
| VEG-04 | Terrain height-blended splat weights | `bw *= pow(bw*n.a,10); normalize` (`terrain_cb_common.fxh:2280-2289`) | Height map shifts midpoint + pow falloff (`shadeLib.cfi:729-733`) | Heuristic `mask*slope*elevation` (`buildingPipePS.hlsl:208-227`) | **PORT** | S-M | O6 · dup of V8-1; blocked on the missing `terrainSplatPS` consumer (`backlog-100.md:160`) |

## 2.6 LOD / impostors (10)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| VEG-06 | Camera-facing / camera-aligned foliage quads | `ApplyCameraAlignment(pos, normal, centre)`; centre in TANGENT1; facing and Z-up variants (`trees_common.fxh:84-95, 1358-1360`; `grass.fx:67-79, 674-677`) | None documented at shader level (CE vegetation is object-space) | Static authored quads; no billboard VS; grass only bends its matrix | **PORT** | S | V1 · pure vs_3_0 ALU; needs a per-vertex centre channel |
| VEG-07 | Grass LOD0/1/2 chain + VS distance fades + LOD2 billboard | 3 tiers, linear near/far coefficients c84-c89, split-texture billboard (`grass.fx:743-763, 841-861, 902-1006`) | Object-manager LOD only (`Vegetation.cpp:777-789`) | No LOD chain, no billboard; one model per plant | **PORT** | M | V1 · O4-V4, O5-V5 dup; content work |
| VEG-09 | Baked tree imposter with normal atlas | 8 octagon normals -> 16-slice atlas, imposter shadow, blit-average (`billboard_nobump.fx:367-435, 538-595, 635-716`; `trees_common.fxh:2399-2621`) | None documented | None; distant trees are full or LOD models | **PORT** | M-L | V1 · V5-05 dup; needs an offline baker |
| V5-01 | Per-level / per-category LOD distance scale stack | `g_LodScale` product; `WithinVisibleRange` (`LodScale.cpp:156-194`; `LodMgr.cpp:137-151`) | Per-entity `1/(lodRatio*targetSize)`; `lodDistance*(i+1)` (`Vegetation.cpp:945-960`) | Global `ms_lodDistScale`/`ms_lowLodDistScale` + timecycle `lodDistMult`; env-map capture forces 0.1/0.12 | **ADAPT** (PARTIAL) | M | V5 · needs engine-side address verification |
| V5-02 | Screen-size-driven LOD / impostor switch | `texRes = screenW*width/(dist*2*tanHFOV)` (`forest.h:442-453`); imposter `size=radius/dist` (`TreeImposters.cpp:508-543`) | Sprite switch by 2D distance (`Vegetation.cpp:174-175, 461-466`); mesh LOD by AABB distance | No projected-size metric; grass uses Euclidean thresholds; SA LOD uses fixed draw distance | **PORT** (GAP) `[best: RAGE]` | S-M | V5 · metric is CPU math (S); a real switch needs models (M) |
| V5-03 | Dithered / stochastic LOD cross-fade | 2x2 Bayer discard from a 16-bit LUT (`common.fxh:3324-3341`; `ShaderLib.cpp:844-891`); alpha steps 32/16 per 33 ms (`LodMgr.h:136-171`); grass stochastic dissolve (`BatchCS.fxh:77-158`) | 8-bit dissolve band between old/new LOD (`ObjectsTree_Jobs.cpp:1172-1245`) | Alpha-sorted fading list with plain blending (`envmap.cpp:520-552`); cutout is a threshold; no dither | **PORT** `[best: CE dissolve simplicity]` | M | V5 |
| V5-04 | Multi-level LOD hierarchy (HD -> LOD -> SLOD containers) | 7 LOD types, child-depth table, 16-bit distances, parent fade-down (`LodTypes.h:36-45, 168-169`; `LodMgr.h:127-190`) | Object-manager LOD chain + sprite tier; no SLOD containers in `Vegetation.cpp` | Single HD/LOD parent link (`gta.h:122-124`), related model, 299/3000 split | **ADAPT** (PARTIAL) `[best: RAGE]` | L | V5 · architectural |
| V5-05 | Baked billboard / impostor for distant trees | `grmImposter` targets; 8-view bake; 16-entry 64x64 cache; 8-normal/16-slice atlas (`treedata.h:156-160`; `RenderPhaseTreeImposters.cpp:197-255`) | Sprite info per vegetation instance (`Vegetation.cpp:183-236, 461-466`) | None | **DEFER** | M-L | V5 · dup of VEG-09 |
| O4-V4 | Grass LOD tiers | LOD0/1/2 + compute batch cull (`grass.fx:647-1006`) | Engine-side vegetation LOD | Single mesh; near/far alpha fade only (`PC_GrassRenderer.cpp:318-324, 362-372`) | **DEFER** | L | O4 · dup of VEG-07 |
| O5-V5 | Grass LOD / billboard chain | 3 LODs + billboards + VS distance fades (`grass.fx:805-1006`) | Object-manager LOD (`Vegetation.cpp:777-789`) | None; CPU near/far alpha fade (`PC_GrassRenderer.cpp:299-371, 422-460`) | **PORT** (GAP) | M-L | O5 · dup of VEG-07 |

## 2.7 Performance (7)

| id | feature | RAGE source | CE source | ours today | verdict | effort | lane/status |
|---|---|---|---|---|---|---|---|
| C6-01 | Sin-free sway evaluation | 3 smoothed triangle waves (`trees_windfuncs.fxh:381-440`) | `frac`+`abs` triangle wave, 4 waves per half4 (`ModificatorVT.cfi:656-659, 783-784`) | 4× `sin` per vertex in `WindHash.hlsl:29` | **PORT** (GAP) `[best: CE]` | S | C6 · biggest per-vertex win for grass |
| C6-05 | Branchless masks + term reuse | n/a (deferred pipeline) | `min`-flip `:437`, shared `cK` `:697-712`, squared blend `:496` | Per-vertex wind translate; no shared-term factoring | **ADAPT** (PARTIAL) | S | C6 |
| O4-V5 | GPU batching / instancing | Compute batch + indirect args (`BatchCS.fxh:77-242`) | Per-instance buffers / instanced draws | Per-plant `RpAtomicRender`; `grassInstancing` inert | **SKIP** | XL | O4 · D3D9/SM3 callback chain is per-atomic |
| C1-V5 | Instanced vegetation attributes | Instanced vegetation (ref.) | `ModificatorVT.cfi:13-41, 493-512`; `Vegetation.cpp:268-285` | `grassInstancing` is inert (`main.cpp:1473-1474`) | **SKIP** | XL | C1 · vs_3_0 has no instancing streams |
| dualPassGrass | Dual-pass grass config | n/a | n/a | Wired both (`custom_mode.cpp:81`; `iv_mode.cpp:80`); default 1 (ULTRA) per O6 | **SKIP** | - | parity-matrix §3 · already wired; doubles transparent draws (`Performance Tuning.md:36`) |
| grassInstancing | Grass instancing toggle | n/a | n/a | Default 0; no readers, even 1 only logs "inert" (`parity-off-evidence.md:252`) | **FIX** | - | parity-matrix §45 · wire or delete |
| zwriteThresholdGrass | Grass z-write threshold | n/a | n/a | Default 128; menu/plumbing only (`debugmenu_ui.cpp:306`) | **FIX** | - | parity-matrix §3 · not wired |

**Performance evidence (from O5, not parity rows):** no vegetation-specific measurement
exists. The only numbers are whole-scene HUD FPS readings, 36 SSS blur fetches,
338 `SSS_Blur` ps_3_0 slots, and the `~7.7 vs 23.8 fps` unattributed regression pair.
`+3-5%` SSS and `+5-15%` dual-pass are documented *estimates*, not measurements.
Before any perf row is worked, O5 asks for a controlled baseline (fixed INI/camera/time,
`profilerGpuTimers=1`, repeated runs).

---

## 3. Best-of-both decisions (where RAGE and CE disagree)

One line each; `[best: X]` in the tables points here.

- **Bend shape** - RAGE bends around a pivot at `PivotHeight` (3.15); CE re-normalises about the model origin. **RAGE wins** (the pivot sits at the trunk base, so the canopy curves instead of the whole model swinging); CE's origin form is the cheaper first step.
- **Waveform** - RAGE sums smoothed triangle waves in [-1,1]; CE sums raw `abs` triangles in [0,1]. **RAGE wins** (CE's unipolar sum gives a positive DC bias: leaves always push +normal, branches always rise).
- **Wind field** - RAGE samples a 3D SFX texture but gates it to SM4+ (`__SHADERMODEL>=40`); CE builds a 256 m 2D grid and reads it with a VS `texldl`. **CE wins for us** (2D VTF is the only dependable SM3.0 shape).
- **Soft clamp** - RAGE uses an exponential spring; CE uses `x*2/(2+|x|)`. **CE wins** (same saturating shape in ~2 ALU).
- **Per-object vs per-vertex split** - CE hoists frequency/scale/wind to a constant buffer; RAGE recomputes the rose per vertex. **CE wins** on instruction budget, RAGE keeps more per-vertex variation.
- **Stiffness curve** - RAGE maps painted alpha through `1-exp(-s)`; CE inverts painted B. **CE wins on cost** (no `exp`), RAGE wins if the falloff shape matters artistically.
- **Alpha coverage** - RAGE supersamples 4× along ddx/ddy into a coverage mask; CE plain-clips. **RAGE wins** on silhouette quality, but ps_3_0 can only average the 4 taps into alpha or dither (no `SV_Coverage` without MSAA).
- **Leaf translucency** - RAGE estimates thickness from the shadow map and scatters through it; CE uses back-diffuse/transmittance with a view-facing normal flip. **CE wins for us** (no shadow map exists in our forward tree path).
- **Grass sway** - RAGE uses painted per-vertex sine params; CE uses four triangle waves with speed scaled by height. **CE wins on ALU cost**, RAGE wins on art control; the best port is CE's wave stack fed by RAGE's painted channels.
- **Distance attenuation** - RAGE has none in the wind function; CE fades by view distance. **CE wins** (free on CPU).
- **Tree LOD** - RAGE has a per-tree full/LOD/LOD2/imposter ladder; CE uses object-manager LOD with an 8-bit dissolve. **RAGE wins** for tree quality, **CE wins** for transition cost.
- **Terrain blending** - RAGE normalises an N-layer height-weighted distribution; CE alpha-blends one layer at a time with a height offset. **RAGE wins** on blend quality (energy-preserving), **CE wins** on layer count and per-layer material cost. Our first port should take RAGE's height rule into CE's one-layer form.

---

## 4. Top-20 priority list

Ranked by payoff × SM3.0 feasibility. There is no pre-existing implementation-lane
registry for vegetation in this tree (`VEG-I10` is this docs lane), so the **Lane**
column uses workstream labels assigned here for orchestration:
**L1** bend-VS (tree/grass) · **L2** wind-system (CPU + constants) · **L3** alpha-PS ·
**L4** foliage-light · **L5** terrain-PS · **L6** lod-impostor · **L7** perf.

| # | row id | what ships | effort | lane | why now |
|---|---|---|---|---|---|
| 1 | V2-B5 | Soft clamp + distance attenuation on the existing CPU lean | S | L2 | Pure CPU, ~10 lines, both references agree it is right. |
| 2 | V6-W1 | Timecycle wind multiplier feeding the existing scalar | S | L2 | One timecycle read; makes vegetation follow the same weather wind as the rest of the game. |
| 3 | C2-1 | CE `z²` height-weighted main bend in the existing wind VS | S | L1 | Smallest real per-vertex bend; RAGE pivot is the follow-up. |
| 4 | V3-1 | Terrain-normal orientation for grass plants | S | L1 | Basis from the TriPlant triangle; epsilon guard only. |
| 5 | T0 | Per-material cutout ref instead of the TAC `GREATER @ 96` override | S-M | L3 | Fixes over-cut fronds/palms without new states. |
| 6 | V4-05 / T2 | Soft cutout: VPOS 2x2/4x4 stipple + alpha remap band | S | L3 | Pure PS, no MSAA needed, matches RAGE's `treeAlphaRange`. |
| 7 | C6-01 | `frac`+`abs` triangle waves instead of 4× `sin` | S | L7 | Biggest per-vertex ALU win, grass especially. |
| 8 | V8-1 | Height-based terrain layer blend (RAGE `^10` + normalize) | S-M | L5 | Sharp non-mushy transitions; needs the dead `terrainSplatPS` consumer wired first. |
| 9 | V8-3 | Detail normal from `ddx/ddy` of the detail texel | S-M | L5 | No new samplers; feeds the existing 7-light loop. |
| 10 | V3-2 | Renormalise the sheared grass wind row + hash phase | S | L1 | One-line stretch fix plus cheap de-sync. |
| 11 | V3-4 | Player/vehicle collision on the grass CPU path | S | L1 | Pure dot/saturate per plant. |
| 12 | O3-VEG-08 | View-facing normal flip for foliage | S-M | L4 | Needs a normal in the PS input, then it is one `min`. |
| 13 | V4-01 | Two-sided back-lighting (normal flip + back tint) | M | L4 | The prerequisite for every translucency row. |
| 14 | C1-V2 | Cap / parallel-view opacity falloff | S | L3 | ALU-only with world pos + normal interpolants. |
| 15 | O4-V3 | Vegetation translucency/backlight PS term | S | L4 | Cheap PS term that fits the existing H3/H4 hook points. |
| 16 | VEG-06 | Camera-facing / camera-aligned quads | S | L6 | Pure vs_3_0 ALU; needs a per-vertex centre channel. |
| 17 | C2-2 | Multi-frequency triangle stack (RAGE bipolar or CE unipolar) | S-M | L1 | One wave becomes four; document the `.xxyy` pairing if CE's is used. |
| 18 | V2-B1 | Painted stiffness into the bend | M | L1 | Turns a global mask into per-vertex control. |
| 19 | V2-B4 | Pivot bend with radial length preservation | M | L1 | Stops canopy stretching once bend offsets grow. |
| 20 | V8-5 | Ground-colour tint coupling grass to terrain | S | L5 | Cheap colour match; ground colour has no source in our `CPlantLocTri` yet. |

Honourable mentions just outside: `VEG-07` grass LOD chain (M, content-heavy),
`V6-W3` spatial wind field (L), `VEG-09` imposter (M-L, needs a baker),
`O3-VEG-09` mip-stable cutout (S).

---

## 5. Not covered by any row (listed, not padded)

The wave produced 102 rows, so nothing had to be padded - but these surveyed features
have no candidate row in any report and would need one before implementation:

- **Underwater wind blend** - RAGE lerps the modern and legacy displacement by a
  water plane (`trees_windfuncs.fxh:284-288`; `trees_common.fxh:1185-1213`), noted in
  `veg-V1-inventory.md`. No row.
- **Grass shadow-pass replay** - RAGE replays wind + collisions in the grass shadow VS
  (`grass.fx:1055-1252`) but gates casting to SM4+ (`grass.fx:37`). No row (moot for us).
- **Skinned trees, PN-triangle tessellation, fur geometry shader** - inventoried as
  not SM3.0-portable (`veg-V1-inventory.md` §3.5, §3.7); no row.
- **Entity-select / debug overlay, SpeedTree spines/touch bending** - non-visual or
  needs a skeletal path (`veg-C1` notes); no row.

Fix type: docs | Files: docs/reports/vegetation-parity-matrix.md
