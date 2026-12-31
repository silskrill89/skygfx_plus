# Merge Matrix — `shaders/`, `resources/`, other asset dirs

Lane **I2** (merge program, wave 0) · report-only · generated 2026-12-20

- **C** = `C:\Dev\shaisse_hub\skygfx_plus` (our lineage)
- **E** = `E:\dev(dave)\skygfx_plus_expIV` (other lineage)
- `external/` is out of scope here (lane I3).
- Method: full recursive file walk on both sides; content compare byte-wise,
  then `tr -d '\r'` re-compare to separate real edits from CRLF/LF-only churn;
  line counts via `wc -l`; diff volumes via
  `git diff --no-index --numstat` (exit code ignored); CSO freshness by mtime
  against the matching HLSL source. No files were modified, no build was run.

Legend: **ONLY-C** / **ONLY-E** = path exists on one side only ·
**BOTH-DIFF** = same path, different content · **IDENTICAL** = same content
(byte-identical unless marked *CRLF*).

---

## 1. Totals

| Tree | C files | E files | common | ONLY-C | ONLY-E | BOTH-DIFF | IDENTICAL |
|---|---|---|---|---|---|---|---|
| `shaders/` | 115 | 115 | 86 | 29 | 29 | 37 | 49 (44 byte + 5 CRLF) |
| `resources/` | 117 | 145 | 113 | 4 | 32 | 45 | 68 (66 byte + 2 CRLF) |

`resources/` BOTH-DIFF = 43 CSO binaries + `Resource.rc` + `resource.h`.

---

## 2. `shaders/`

### 2.1 Family summary

| Family | ONLY-C | ONLY-E | BOTH-DIFF | IDENTICAL | Newer-looking side |
|---|---|---|---|---|---|
| PBR / skin | 0 | 0 | 7 | 1 | **mixed** — E is a structural superset, C has today's fixes |
| Include | 5 | 6 | 2 | 0 | **union** (E for `colorSpace`, C for `PBR_Common`) |
| SMAA | 0 | 0 | 4 | 5 | **C** (all 4 diffs modified today; E's `SMAA.hlsli` has conflict markers) |
| SSAO | 1 | 0 | 6 | 2 | **C** (all 6 diffs modified today) |
| Water | 0 | 1 | 2 | 0 | **E** (clearly more developed) |
| PostFX / tonemap | 1 | 17 | 7 | 10 | **E** (superset) except `TonemapPass` (C) |
| Legacy / vehicle / VS | 20 | 0 | 5 | 17 | **C** (E has none of the legacy sub-tree) |
| Building / root | 1 | 1 | 2 | 2 | **mixed** (rename divergence) |
| Misc | 1 | 4 | 2 | 9 | **C** for the 2 diffs |

Context: on the C side **23 shader sources are modified and uncommitted right
now** (today's fix batch: PBR/SSAO/SMAA/Tonemap/vehicle/glass/envCar/…).
On the E side only `Glass_Vehicle.hlsl`, `VehiclePBR_Modern.hlsl`,
`buildingPBRVS.hlsl` are uncommitted plus the untracked
`include/ReflectionComposite.hlsl`. Overlap of *uncommitted* work:
`ps/Glass_Vehicle.hlsl` and `ps/VehiclePBR_Modern.hlsl` are dirty on **both**
sides → those two need a manual three-way merge, not a pick-a-side.

### 2.2 PBR / skin

| File | C lines / regs | E lines / regs | Note |
|---|---|---|---|
| `ps/VehiclePBR_Modern.hlsl` | 981 / 31 | 1616 / 44 | E adds `#include "../include/ReflectionComposite.hlsl"`; same 7 entry points on both sides; **both sides uncommitted** |
| `ps/Glass_Vehicle.hlsl` | 160 | 183 | both sides uncommitted |
| `ps/CarPaint_Reflections.hlsl` | 169 | 167 | C modified today |
| `ps/PBR_Lighting.hlsl` | 158 | 158 | C has `saturate()` on `pow()` bases + zero-length `normalize()` guard; E lacks both → **C is the safer base** |
| `ps/Rubber_Vehicle.hlsl` | — | — | C modified today |
| `ps/SkinSSS.hlsl` | 113 | 107 | C modified today |
| `vs/buildingPBRVS.hlsl` | 128 | 179 | **E uncommitted**; E has extra content |
| `ps/SkinEnhance.hlsl` | — | — | IDENTICAL |

Recommendation: **base C** (it is the lineage that builds and carries today's
NaN-safety fixes), then hand-merge from E: the `ReflectionComposite` include +
register block in `VehiclePBR_Modern`, and E's `buildingPBRVS` additions.
Treat `VehiclePBR_Modern` and `Glass_Vehicle` as full manual merges.

### 2.3 Includes

ONLY-C: `CarPaintNoise`, `CommonMath`, `PerlinNoise`, `StochasticSamplerPS`,
`SubsurfaceScattering`.
ONLY-E: `BloomCommon`, `LUTOps`, `Noise`, `ReflectionComposite`, `SSAOCommon`,
`TonemapCommon`.

BOTH-DIFF:
- `include/PBR_Common.hlsl` (C 131 / E 129, numstat `0 2`): **comment-only**
  difference (E dropped the saturate/NaN rationale comment). Keep **C**.
- `include/colorSpace.hlsl` (C 315 / E 338): E adds explicit
  `register(c28..c43)` declarations and fxc-9.29-compatible
  `float3(x,x,x)` splats; C has the shorter form + `AVG_CAR_COLOUR` scalar use.
  **E is the newer-looking base** here, but it changes the constant-declaration
  model used by `unifiedPipe.hlsl` — hand-check against C's uploader.

Recommendation: **union**. Keep C's 5 includes, add E's 6 (`SSAOCommon`,
`TonemapCommon`, `BloomCommon`, `LUTOps`, `Noise`, `ReflectionComposite`).
Include-graph divergence to resolve: C refactored SSAO into `ps/SSAO.hlsli`;
E refactored SSAO into `include/SSAOCommon.hlsl` (same idea, two designs).

### 2.4 SMAA

BOTH-DIFF: `SMAA.hlsli` (C 1361 / E 1369), `SMAA_BlendWeight` (59/51),
`SMAA_EdgeMotionDepth` (107/208), `SMAA_Temporal` (223/177, regs 11 vs 9).
All four are **modified today on C**.
IDENTICAL: `SMAA_BlendNeighbor`, `SMAA_Edge`, `SMAA_EdgeCombined`,
`SMAA_EdgeDepth`, `SMAA_EdgeNormal`.

⚠ **E's `shaders/ps/SMAA.hlsli` contains unresolved merge markers**
(`<<<<<<< HEAD` / `>>>>>>> master`) in the header comment. C's copy is clean.
C also has `resources/cso/SMAA.cso` older than its `SMAA.hlsli` (stale CSO).

Recommendation: **base C**; hand-merge only E's extra `SMAA_EdgeMotionDepth`
content (208 vs 107 lines) after reviewing whether it is feature work or the
conflict-marked branch. Do not import E's `SMAA.hlsli` as-is.

### 2.5 SSAO

ONLY-C: `ps/SSAO.hlsli`.
BOTH-DIFF (all C-modified today): `SSAO.hlsl` (190/172), `SSAO_BilateralBlur`,
`SSAO_Temporal` (300/278), `SSAO_Upsample`, `SSAO_VertexDepth`, `SSAO_ps20`.
IDENTICAL: `SSAO_ps20_depthonly`, `SSAO_ps20_simple`.

Recommendation: **base C**; hand-merge nothing from E unless `SSAOCommon.hlsl`
is adopted (then E's 6 files must be reconciled with C's `SSAO.hlsli` design).

### 2.6 Water

ONLY-E: `ps/Water_Underwater.hlsl`.
BOTH-DIFF: `ps/Water_Parallax.hlsl` (C 915 → E 1917; regs 17 → 25; E adds
`s3/s4` and `c14..c19`), `vs/Water_VS.hlsl` (C 68 → E 297; regs 4 → 13; E adds
`s0/s1`, `c6`, `c10..c13`).
E's water work is documented in its commits ("water W2", "swell deform",
"seam-fix"). C has no water changes pending.

Recommendation: **base E** for the water family. Hand-merge list from C: only
the C++-side register contract check (C's `c14..c19`/`s3/s4` are not uploaded by
C's pipeline code) and the C waterline seam comment. This is the highest-risk
group for silent register mismatch with our C++ upload path.

### 2.7 PostFX / tonemap

ONLY-E (17): Bloom ×4, `CloudsPS`, DOF ×4 (`Bokeh/CoC/Combine/Tent`), `FXAA3`,
`Grain`, `Mirror_Composite`, `SunShafts`, `TonemapLUT`, `TreeAlpha`, `Vignette`,
`WakeParticlePS`.
ONLY-C: `ps/IBL_SkyCloud.hlsl`.
BOTH-DIFF: `TonemapPass` (C 263 / E 154, regs 6 vs 8), `MotionBlur_Burnout`
(159/232), `LuminanceReduce` (45/66), `LuminanceAdapt` (44/49), `PipeChain`
(207/253), `DynamicSky` (203/209), `NormalBuffer` (91/92).
IDENTICAL: `ColorFilter_CrossMix`, `GodRays`*, `HeightFog`*, `ModernColorFilterPS`,
`VelocityReconstruct`*, `blurPS`, `contrastPS`, `gradingPS`, `radiosityPS`,
`vectorMotionBlur` (*CRLF-only).

Recommendation: **base E** for the 17 E-only effects, **base C** for
`TonemapPass` (bigger, modified today), mixed for the rest. Hand-merge: E's
`TonemapCommon` include into C's `TonemapPass`; keep C's `IBL_SkyCloud`.

### 2.8 Legacy / vehicle / VS

ONLY-C (20) = the whole legacy sub-tree: `ps/xbox/*`, `ps/mobile/*`,
`vs/xbox/*`, `vs/ps2/*`, `vs/mobile/*`, plus flat `ps/simpleDetailPS`,
`simpleDetailStochasticPS`, `simpleFogPS`, `simplePS`, `mobileVehiclePS`,
`vs/neoVehiclePass1VS`, `vs/neoVehiclePass2VS`.
ONLY-E: none.
BOTH-DIFF: `xboxBuildingVS` (C 49 / E 92), `xboxBuildingWindVS` (82/140),
`ps2BuildingWindVS` (74/90), `envCarPS` (72/66), `envCarVS` (70/67).
IDENTICAL: 17 files (GTAIV CSOs + HLSL, `GTAIV_ps20`, `VehiclePaint_GTAIV`,
`grassPS`, `iiiTrailsPS`, `vcTrailsPS`, mobile VS, ps2 VS, `sphereBuildingVS`).

Recommendation: **base C** (E has no legacy sub-tree to offer). Hand-merge:
E's larger `xboxBuildingVS` / `xboxBuildingWindVS` / `ps2BuildingWindVS`
(roughly +43/+58/+16 lines) if they are feature work, plus review C's
`envCarPS/VS` (modified today) against E's.

### 2.9 Building / root

ONLY-C: `stochasticBuildingPS.hlsl` · ONLY-E: `noiseDetailBuildingPS.hlsl`
(rename/lineage divergence, same role).
BOTH-DIFF: `buildingPipePS.hlsl` (149/163), `ps/normMapBuildingPS.hlsl` (63/60).
IDENTICAL: `unifiedPipe.hlsl`, `ps/normMapBuildingPS.cso`.
Note: `buildingPipePS.cso` is **stale vs its HLSL on both sides**
(C cso 2026-07-15 vs src 2026-12-20; E cso 2026-08-30 vs src 2026-10-30).

Recommendation: **base C**; adopt E's `noiseDetailBuildingPS` as an alias or
rename, hand-merge E's `buildingPipePS` delta.

### 2.10 Misc

ONLY-C: `ps/normMapVehiclePS.hlsl` · ONLY-E: `ps/CA.hlsl`,
`ps/GrassInstanced.hlsl`, `ps/IVGrade.hlsl`, `graphify-out/graph.json`
(generated output, not an asset).
BOTH-DIFF: `ps/HairEnhance.hlsl`, `vehiclePipeVS.hlsl` (both C-modified today).
IDENTICAL: `Clamp`, `GTA_SA_ModernColor`, `SSS_Blur`, `compile_smaa.bat`,
`shaders.bat`, `postfxVS`, `vehicleVS`, `pc/.gitkeep` ×2.

Recommendation: **base C**; import E's 3 new effect shaders.

### 2.11 Full shader classification

**ONLY-C (29):**
`include/CarPaintNoise.hlsl`, `include/CommonMath.hlsl`,
`include/PerlinNoise.hlsl`, `include/StochasticSamplerPS.hlsl`,
`include/SubsurfaceScattering.hlsl`, `ps/IBL_SkyCloud.hlsl`, `ps/SSAO.hlsli`,
`ps/mobile/mobileVehiclePS.hlsl`, `ps/mobileVehiclePS.hlsl`,
`ps/normMapVehiclePS.hlsl`, `ps/simpleDetailPS.hlsl`,
`ps/simpleDetailStochasticPS.hlsl`, `ps/simpleFogPS.hlsl`, `ps/simplePS.hlsl`,
`ps/xbox/xboxBuildingPS.hlsl`, `ps/xbox/xboxBuildingStochasticPS.hlsl`,
`stochasticBuildingPS.hlsl`, `vs/mobile/mobileBuildingVS.hlsl`,
`vs/mobile/mobileVehicleVS.hlsl`, `vs/neoVehiclePass1VS.hlsl`,
`vs/neoVehiclePass2VS.hlsl`, `vs/ps2/neoVehiclePass1VS.hlsl`,
`vs/ps2/neoVehiclePass2VS.hlsl`, `vs/ps2/ps2BuildingFxVS.hlsl`,
`vs/ps2/ps2BuildingSSSVS.hlsl`, `vs/ps2/ps2BuildingVS.hlsl`,
`vs/ps2/ps2BuildingWindVS.hlsl`, `vs/xbox/xboxBuildingVS.hlsl`,
`vs/xbox/xboxBuildingWindVS.hlsl`

**ONLY-E (29):**
`graphify-out/graph.json`, `include/BloomCommon.hlsl`, `include/LUTOps.hlsl`,
`include/Noise.hlsl`, `include/ReflectionComposite.hlsl`,
`include/SSAOCommon.hlsl`, `include/TonemapCommon.hlsl`,
`noiseDetailBuildingPS.hlsl`, `ps/Bloom_Composite.hlsl`,
`ps/Bloom_Downsample.hlsl`, `ps/Bloom_Extract.hlsl`, `ps/Bloom_Upsample.hlsl`,
`ps/CA.hlsl`, `ps/CloudsPS.hlsl`, `ps/DOF_Bokeh.hlsl`, `ps/DOF_CoC.hlsl`,
`ps/DOF_Combine.hlsl`, `ps/DOF_Tent.hlsl`, `ps/FXAA3.hlsl`, `ps/Grain.hlsl`,
`ps/GrassInstanced.hlsl`, `ps/IVGrade.hlsl`, `ps/Mirror_Composite.hlsl`,
`ps/SunShafts.hlsl`, `ps/TonemapLUT.hlsl`, `ps/TreeAlpha.hlsl`,
`ps/Vignette.hlsl`, `ps/WakeParticlePS.hlsl`, `ps/Water_Underwater.hlsl`

**BOTH-DIFF (37 real; `+adds/-dels` = C→E):**

| File | +/− |
|---|---|
| `ps/VehiclePBR_Modern.hlsl` | +909 / −274 |
| `ps/Water_Parallax.hlsl` | +1067 / −65 |
| `vs/Water_VS.hlsl` | +239 / −10 |
| `ps/SMAA_Temporal.hlsl` | +72 / −118 |
| `ps/TonemapPass.hlsl` | +37 / −146 |
| `ps/MotionBlur_Burnout.hlsl` | +115 / −42 |
| `ps/SMAA_EdgeMotionDepth.hlsl` | +114 / −13 |
| `ps/SSAO_Temporal.hlsl` | +41 / −63 |
| `vs/buildingPBRVS.hlsl` | +60 / −9 |
| `ps/PipeChain.hlsl` | +55 / −9 |
| `vs/xboxBuildingWindVS.hlsl` | +61 / −3 |
| `vs/xboxBuildingVS.hlsl` | +45 / −2 |
| `ps/LuminanceReduce.hlsl` | +34 / −13 |
| `include/colorSpace.hlsl` | +26 / −3 |
| `buildingPipePS.hlsl` | +21 / −7 |
| `vs/ps2BuildingWindVS.hlsl` | +16 / −0 |
| `vs/vehiclePipeVS.hlsl` → `vehiclePipeVS.hlsl` | +12 / −5 |
| `ps/DynamicSky.hlsl` | +11 / −5 |
| `ps/SkinSSS.hlsl` | +9 / −15 |
| `ps/SSAO_Upsample.hlsl` | +9 / −26 |
| `ps/SMAA.hlsli` | +8 / −0 |
| `ps/NormalBuffer.hlsl` | +7 / −6 |
| `ps/SSAO.hlsl` | +6 / −24 |
| `ps/SSAO_ps20.hlsl` | +6 / −17 |
| `ps/LuminanceAdapt.hlsl` | +5 / −0 |
| `ps/SSAO_BilateralBlur.hlsl` | +4 / −9 |
| `ps/SSAO_VertexDepth.hlsl` | +4 / −10 |
| `ps/PBR_Lighting.hlsl` | +3 / −3 |
| `ps/envCarPS.hlsl` | +3 / −9 |
| `ps/Rubber_Vehicle.hlsl` | +3 / −1 |
| `ps/CarPaint_Reflections.hlsl` | +2 / −4 |
| `vs/envCarVS.hlsl` | +2 / −5 |
| `ps/HairEnhance.hlsl` | +1 / −3 |
| `ps/normMapBuildingPS.hlsl` | +1 / −4 |
| `include/PBR_Common.hlsl` | +0 / −2 (comment only) |
| `ps/SMAA_BlendWeight.hlsl` | +0 / −8 |

**IDENTICAL (49 = 44 byte + 5 CRLF-only):**
byte-identical: `unifiedPipe.hlsl`, `ps/normMapBuildingPS.cso`,
`ps/normMapVehiclePS.cso`, `ps/GTAIVBuilding_ps.cso`,
`ps/GTAIVForwardPlus_ps.cso`, `ps/GTAIVVehicle_ps.cso`, `ps/GTAIV_ps20.hlsl`,
`ps/VehiclePaint_GTAIV.hlsl`, `ps/grassPS.hlsl`, `ps/iiiTrailsPS.hlsl`,
`ps/vcTrailsPS.hlsl`, `vs/GTAIVBuilding_vs.cso`, `vs/GTAIVForwardPlus_vs.cso`,
`vs/GTAIVVehicle_vs.cso`, `vs/mobileBuildingVS.hlsl`,
`vs/mobileVehicleVS.hlsl`, `vs/ps2BuildingFxVS.hlsl`,
`vs/ps2BuildingSSSVS.hlsl`, `vs/ps2BuildingVS.hlsl`,
`vs/sphereBuildingVS.hlsl`, `ps/SkinEnhance.hlsl`,
`ps/ColorFilter_CrossMix.hlsl`, `ps/ModernColorFilterPS.hlsl`,
`ps/blurPS.hlsl`, `ps/contrastPS.hlsl`, `ps/gradingPS.hlsl`,
`ps/radiosityPS.hlsl`, `ps/vectorMotionBlur.hlsl`, `ps/SMAA_BlendNeighbor.hlsl`,
`ps/SMAA_Edge.hlsl`, `ps/SMAA_EdgeCombined.hlsl`, `ps/SMAA_EdgeDepth.hlsl`,
`ps/SMAA_EdgeNormal.hlsl`, `ps/SSAO_ps20_depthonly.hlsl`,
`ps/SSAO_ps20_simple.hlsl`, `ps/Clamp.hlsl`, `ps/GTA_SA_ModernColor.hlsl`,
`ps/SSS_Blur.hlsl`, `ps/compile_smaa.bat`, `ps/pc/.gitkeep`, `shaders.bat`,
`vs/pc/.gitkeep`, `vs/postfxVS.hlsl`, `vs/vehicleVS.hlsl`.
CRLF-only: `ps/GodRays.hlsl`, `ps/HeightFog.hlsl`,
`ps/VelocityReconstruct.hlsl`, `vs/GTAIVBuilding_vs.hlsl`, `vs/pedPBRVS.hlsl`.

---

## 3. `resources/`

### 3.1 CSO inventory

- common CSOs: 95 → **52 identical, 43 differ**
- ONLY-C: 4 · ONLY-E: 32

**ONLY-C (4):** `IBL_SkyCloud.cso`, `simpleDetailStochasticPS.cso`,
`simpleStochasticPS.cso`, `xboxBuildingStochasticPS.cso`
(`IBL_SkyCloud` and `simpleStochasticPS` are orphaned: not referenced by C's `Resource.rc`).

**ONLY-E (32):** Bloom ×4, `CA`, `CloudsPS`, DOF ×4, `FXAA3`,
`GTAIVForwardPlus_ps`, `GTAIVForwardPlus_vs`, `Grain`, `GrassInstanced`,
`IVGrade`, `Mirror_Composite`, `SunShafts`, `TonemapLUT`, `TreeAlpha`,
`Vignette`, `WakeParticlePS`, `Water_Underwater`, `cloudsSkyPS`,
`simpleDetailNoiseDetailPS`, `simpleNoiseDetailPS`, `unifiedPipe` + 4
`unifiedPipe*` variants, `xboxBuildingNoiseDetailPS`.

### 3.2 Differing CSOs (43) — sizes and mtimes

C's CSOs were rebuilt **today** (2026-12-19/20, mostly 01:13) after the shader
fix batch; E's are from 2026-12-17/18 (plus two 2026-10-30 files).

| CSO | C size | E size | C mtime | E mtime |
|---|---|---|---|---|
| BuildingPBRPS | 19672 | 13180 | 12-20 01:13 | 12-18 05:02 |
| CarPaint_Reflections | 7752 | 7760 | 12-20 01:13 | 12-17 18:06 |
| DynamicSky | 10180 | 10436 | 12-17 17:03 | 12-17 18:06 |
| Glass_Vehicle | 2332 | 3228 | 12-19 21:26 | 12-18 02:10 |
| HairEnhance | 1004 | 912 | 12-20 01:13 | 12-17 18:06 |
| LuminanceAdapt | 932 | 1028 | 12-17 17:03 | 12-17 18:06 |
| LuminanceReduce | 1308 | 1332 | 12-17 17:03 | 12-17 18:06 |
| MotionBlur_Burnout | 1912 | 2940 | 12-17 17:03 | 12-17 18:06 |
| PBR_Lighting | 2444 | 2528 | 12-20 01:13 | 12-17 18:06 |
| PipeChain | 3228 | 3476 | 12-17 17:03 | 12-17 18:06 |
| Rubber_Vehicle | 5256 | 5340 | 12-17 17:03 | 12-17 18:06 |
| Rubber_Vehicle_Modern | 12216 | 4916 | 12-20 01:13 | 12-18 05:02 |
| SMAA_BlendWeight | 6080 | 6020 | 12-20 00:39 | 12-17 18:06 |
| SMAA_EdgeMotionDepth | 1684 | 2396 | 12-20 00:39 | 12-17 18:06 |
| SMAA_Temporal | 3684 | 2948 | 12-20 00:39 | 12-17 18:06 |
| SSAO | 21564 | 18980 | 12-19 22:46 | 12-17 18:06 |
| SSAO_BilateralBlur | 952 | 912 | 12-19 22:45 | 12-17 18:06 |
| SSAO_Temporal | 24260 | 21868 | 12-20 00:39 | 12-17 18:06 |
| SSAO_Upsample | 1116 | 1016 | 12-19 22:45 | 12-17 18:06 |
| SSAO_VertexDepth | 7348 | 5876 | 12-20 01:13 | 12-17 18:06 |
| SSAO_ps20 | 16808 | 12560 | 12-20 01:13 | 12-17 18:06 |
| SkinSSS | 2592 | 2108 | 12-20 01:13 | 12-17 18:06 |
| TonemapPass | 2740 | 3228 | 12-20 00:39 | 12-17 20:22 |
| VehiclePBR_Modern | 21304 | 24644 | 12-20 01:13 | 12-18 05:02 |
| Water_IV | 7368 | 12312 | 12-17 17:03 | 12-17 18:06 |
| Water_Parallax | 7192 | 11512 | 12-17 17:03 | 12-17 18:06 |
| Water_V | 7632 | 13200 | 12-17 17:03 | 12-17 18:06 |
| Water_VS | 704 | 2664 | 12-17 17:03 | 12-17 18:06 |
| buildingPBRVS | 2096 | 2292 | 12-17 17:03 | 12-17 22:44 |
| envCarPS | 1804 | 1456 | 12-19 21:26 | 12-17 18:06 |
| envCarVS | 1700 | 1556 | 12-19 21:26 | 12-17 18:06 |
| mobileVehiclePS | 640 | 4176 | 12-20 01:13 | 12-18 05:02 |
| normMapBuildingPS | 1636 | 1556 | 12-20 01:13 | 12-17 16:58 |
| normMapVehiclePS | 872 | 4136 | 12-20 01:13 | 12-18 05:02 |
| ps2BuildingWindVS | 1424 | 1644 | 12-17 17:03 | 12-17 18:06 |
| ps2CarFxVS | 980 | 996 | 12-20 01:13 | 12-17 18:06 |
| ps2EnvSpecFxPS | 444 | 332 | 12-20 01:13 | 12-18 05:02 |
| simplePS | 272 | 288 | 12-17 17:03 | 10-30 05:48 |
| specCarFxVS | 1044 | 1144 | 12-20 01:13 | 12-17 18:06 |
| vehiclePBRVS | 1812 | 1852 | 12-20 01:13 | 12-17 18:06 |
| xboxBuildingPS | 408 | 336 | 12-17 17:03 | 10-30 05:48 |
| xboxBuildingVS | 980 | 1068 | 12-17 17:03 | 12-17 18:06 |
| xboxBuildingWindVS | 1720 | 2004 | 12-17 17:03 | 12-17 18:06 |

Freshness vs matching HLSL source (best-effort name match):
- **C stale:** `SMAA.cso` (src 12-19 21:16 > cso 12-06 17:09),
  `buildingPipePS.cso` (src 12-20 00:47 > cso 07-15),
  `vehiclePipeVS.cso` (src 12-20 00:56 > cso 07-15).
- **E stale:** `buildingPipePS.cso` (src 10-30 > cso 08-30),
  `vehiclePipeVS.cso` (src 12-10 > cso 08-30), `SMAA.cso` (equal mtimes).
- `Water_*` on C: CSOs are older than E's and E's sources are 2× larger →
  C's water CSOs almost certainly predate E's water work.

Recommendation: **never merge CSOs**; recompile from the merged HLSL with
`python tools/fast_build.py --shaders`. Keep C's CSOs as the base until the
shader merge lands (they match today's fixed sources). Import E-only CSOs only
after their HLSL is merged.

### 3.2 `Resource.rc` / `resource.h`

ID ranges:

| | C | E |
|---|---|---|
| entries in `resource.h` | 82 | 108 |
| min / max ID | 100 / 254 | 100 / 290 |

**Conflicts (same name, two values / same value, two names):**

1. **`IDR_ENVCARVS / IDR_ENVCARPS / IDR_NEOVEHICLEONEVS / IDR_NEOVEHICLETWOVS`**
   — C: **243–246**, E: **287–290**. Same logical resources, different IDs on
   each side. Highest-priority resolution: pick one range project-wide
   (E's 287–290 leaves 243–246 free; C's 243–246 collides with nothing on E).
2. **227 / 231 renamed** — C: `IDR_XBOXBUILDINGSTOCHASTICPS` (227),
   `IDR_SIMPLEDETAILSTOCHASTICPS` (231); E: `IDR_XBOXBUILDINGNOISEDETAILPS`
   (227), `IDR_SIMPLEDETAILNOISEDETAILPS` (231). Same numbers, different names
   *and* different CSOs (`…StochasticPS.cso` on C vs `…NoiseDetailPS.cso` on E).
3. **111 / 112** — E defines `IDR_GTAIVFPVS` / `IDR_GTAIVFPPS`; unused on C
   (C jumps 110 → 120). Safe to adopt on C.
4. E-only block **260–290** (Bloom/DOF/FXAA/vignette/tonemap-LUT/clouds/
   IVGrade/WakeParticle/Water_Underwater/Mirror/TreeAlpha/PedPBR/simple-noise)
   is entirely free on C (C stops at 254). No numeric collision, only the
   name-range duplication in item 1.

`Resource.rc` cross-references:
- ONLY-C referenced CSOs: `simpleDetailStochasticPS.cso`,
  `xboxBuildingStochasticPS.cso`.
- ONLY-E referenced CSOs: 26 files (Bloom/DOF/CA/vignette/FXAA3/Grain/
  GTAIVForwardPlus/TonemapLUT/SunShafts/Mirror/TreeAlpha/WakeParticle/
  Water_Underwater/CloudsPS/cloudsSkyPS/IVGrade/simpleNoiseDetailPS/
  simpleDetailNoiseDetailPS/xboxBuildingNoiseDetailPS).
- Orphan CSOs (present, not referenced in `Resource.rc`):
  C: `GTA_SA_ModernColor`, `HairEnhance`, `IBL_SkyCloud`, `SSAO_ps20_depthonly`,
  `SSAO_ps20_simple`, `SkinEnhance`, `buildingPipePS`, `iiiTrailsPS`,
  `mobileBuildingVS`, `pedPBRVS`, `postfxVS`, `ps2BuildingSSSVS`,
  `simpleStochasticPS`, `vectorMotionBlur`, `vehiclePipeVS`.
  E: same minus `IBL_SkyCloud`/`pedPBRVS`/`simpleStochasticPS`, plus
  `GrassInstanced` and the 5 `unifiedPipe*` CSOs.

Recommendation: **base E's `resource.h`/`Resource.rc` numbering** (it is a
strict superset: 260–290 block + 111/112) and re-point C's 243–246 names to
287–290. Keep C's `Resource.rc` entries for the Stochastic CSOs until the
Stochastic→NoiseDetail rename is decided. Regenerate `Resource.aps` (binary
designer cache) rather than merging it.

### 3.3 Other resource assets

IDENTICAL: `Resource.aps`, `VersionInfo.h`, `VersionInfo.rc`, `textures.txd`,
`textures/Magic.TxdBuilder.ini`, all 8 `textures/env_*.png/.raw`,
`textures/vehicles_effects.txd`, `cso/.gitkeep`.
CRLF-only: `dxvk.conf`, `ragdoll.ini`.

No action needed on textures/dxvk/ragdoll.

---

## 4. Other asset dirs

Top-level dirs differ (`C` has `bin build data fonts installer research screenshots skygfx_fix third_party tools docs external memory-bank resources shaders src SMAA_reference backup_original backups`;
`E` adds `_backup _memes archive assets logs release temp_bullet`).
Only `shaders/` and `resources/` were in this lane's scope; `external/` belongs
to I3. The remaining dirs are build/output/log/backup dirs, not shared assets,
and were not compared. `shaders/graphify-out/graph.json` on E is generated
output and should not be merged.

---

## 5. Recommendation summary

| Group | Base side | Hand-merge list |
|---|---|---|
| PBR/skin | C | E's `ReflectionComposite` include + regs in `VehiclePBR_Modern`; E's `buildingPBRVS`; manual 3-way for `VehiclePBR_Modern`, `Glass_Vehicle` |
| Includes | union | E: `SSAOCommon`, `TonemapCommon`, `BloomCommon`, `LUTOps`, `Noise`, `ReflectionComposite`; keep C `PBR_Common`; E base for `colorSpace` |
| SMAA | C | E's `SMAA_EdgeMotionDepth` extra content (review markers) |
| SSAO | C | none unless `SSAOCommon` refactor is adopted |
| Water | **E** | C register-contract check against C++ upload; C seam comment |
| PostFX/tonemap | E (17 new) + C (`TonemapPass`) | E `TonemapCommon` into C `TonemapPass`; keep C `IBL_SkyCloud` |
| Legacy/vehicle/VS | C | E's `xboxBuildingVS`, `xboxBuildingWindVS`, `ps2BuildingWindVS` |
| Building/root | C | E `noiseDetailBuildingPS` alias; E `buildingPipePS` delta |
| Misc | C | E `CA.hlsl`, `GrassInstanced.hlsl`, `IVGrade.hlsl` |
| CSOs | C (recompile) | import E-only CSOs only after HLSL merge |
| `resource.h`/`Resource.rc` | **E** | renumber C 243–246 → 287–290; keep C Stochastic entries pending rename decision |
| textures / dxvk / ragdoll | identical | none |

---

## 6. Ten most conflicting files (C↔E, by Σ added+deleted lines)

| # | File | +/− | Σ |
|---|---|---|---|
| 1 | `shaders/ps/VehiclePBR_Modern.hlsl` | +909/−274 | 1183 |
| 2 | `shaders/ps/Water_Parallax.hlsl` | +1067/−65 | 1132 |
| 3 | `shaders/vs/Water_VS.hlsl` | +239/−10 | 249 |
| 4 | `shaders/ps/SMAA_Temporal.hlsl` | +72/−118 | 190 |
| 5 | `shaders/ps/TonemapPass.hlsl` | +37/−146 | 183 |
| 6 | `shaders/ps/MotionBlur_Burnout.hlsl` | +115/−42 | 157 |
| 7 | `shaders/ps/SMAA_EdgeMotionDepth.hlsl` | +114/−13 | 127 |
| 8 | `shaders/ps/SSAO_Temporal.hlsl` | +41/−63 | 104 |
| 9 | `shaders/vs/buildingPBRVS.hlsl` | +60/−9 | 69 |
| 10 | `shaders/ps/PipeChain.hlsl` | +55/−9 | 64 |

(`vs/xboxBuildingWindVS.hlsl` ties #10 at 64; `LuminanceReduce` 47,
`Glass_Vehicle` 49.)
On the binary side, the biggest CSO divergences by size are
`Rubber_Vehicle_Modern` (12216 vs 4916), `Water_V` (7632 vs 13200),
`Water_Parallax` (7192 vs 11512), `mobileVehiclePS` (640 vs 4176),
`normMapVehiclePS` (872 vs 4136).

---

## 7. Flags / risks

- **E's `shaders/ps/SMAA.hlsli` contains unresolved conflict markers**;
  it must be cleaned before any merge.
- Both `VehiclePBR_Modern.hlsl` and `Glass_Vehicle.hlsl` are **dirty on both
  sides** → manual three-way merge required.
- `buildingPipePS.cso` and `vehiclePipeVS.cso` are **stale vs their sources on
  both sides**; C's `SMAA.cso` is stale too.
- Water merge will change the shader register contract (`c14..c19`, `s3/s4`)
  that the C++ upload path must match.
- `resource.h` name-range duplication (243–246 vs 287–290) will silently
  break `Resource.rc` if both sides are concatenated.
