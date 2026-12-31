# Terrain material blend / foliage splat fix

## Root cause

1. **Foliage/veg got terrainSplatPS** when `TreeAlpha_ActiveMaterial()` was false (profile < 2 / TAC not FADED). `buildingPipe.cpp` only skipped splat inside `if(!TreeAlpha_ActiveMaterial(atomic,material))` and then selected splat for any detail-mapped PBR mesh (`bldSplatTerrainOnly=0` by default, and the old terrain range still included vegetation proc surfaces). Result: leaves/bark/ivy/grass-LOD cards rendered with `Detail_Grass/Bark` *2 modulation in `main_terrainSplat`, producing bright yellow/green foliage and wrong detail on tree cards.
   - Evidence: `[BldPbrTexRoll]` / `[BldSplatRoll]` showed `newtreeleaves128 detail='Detail_Grass' tile=40 ps=terrainSplatPS`, `sm_redwood_bark Detail_Bark2`, `kbtree3_test Detail_Bark`, `bark04S64 Detail_Bark`, `kb_ivy2_256`, `Newtreed256`, `grassdry_lod` on terrainSplatPS.

2. **Harsh cross-material polygon patches / yellow push** in `main_terrainSplat` (`shaders/buildingPipePS.hlsl`):
   - `mask = maskTex.a * vtx * splatParams.z` with `maskTex` bound to diffuse (`s2`) and alpha usually 1, so mask followed per-vertex colour luminance directly -> hard triangle/polygon patches at vertex-colour boundaries.
   - `detailMod = detailC * 2.0` multiplied coloured detail RGB, pushing hue (yellow/green) instead of only value.
   - Height blend sharpening `k=4` (two squarings) made similar-material transitions harder.

## Changes

### C++ (splat selection gate)
- `src/render/bld_variants.cpp`
  - Added `bldSplatRejectFoliageVeg(texinfo,diffuse,atomic,material)`: rejects when `TreeAlpha_ActiveMaterial()` is active, when `TreeWind_IsTreeAtomic()` is true, when texture/texinfo/detail names contain foliage/veg keywords (`leaf/leaves/tree/palm/fern/ivy/bush/shrub/hedge/bark/trunk/twig/branch/veg/plant/flower/petal/reed/cane/kelp/seaweed/foliage/pine/cedar/redwood/willow/maple/oak/fir/conifer/spruce/grasslod/newtree/kbtree/sm_des_bush/agave`), or when surface type is `HEDGE` / procedural vegetation range `P_GRASSSMALLTREES..P_ROADSIDEDES`.
  - `buildingPipe_terrainSplatPS` signature now takes `(TexInfo*, RwTexture*, RpAtomic*, RpMaterial*)`; rejects foliage/veg before terrain splat bind (always, even when `bldSplatTerrainOnly=0`).
- `src/render/bld_variants.h` updated signature.
- `src/render/buildingPipe.cpp` passes `atomic, material` into `buildingPipe_terrainSplatPS`; keeps existing `TreeAlpha_ActiveMaterial()` gate and treeAlphaPS bind path unchanged.

### Shader (cross-material smoothness)
- `shaders/buildingPipePS.hlsl` (`main_terrainSplat`):
  - `TerrainHeightPow`: `k=4 -> k=2` (`x*x`) for wider/softer similar-material transitions.
  - Mask: vertex colour influence reduced (`lerp(0.85, vtxRaw, 0.25)`) and smoothed (`smoothstep(0.08,0.92,mask)`) to remove per-vertex polygon patches.
  - `detailMix`: added soft knee `smoothstep`-like cubic (`x*x*(3-2*x)`) after slope/elevation gate.
  - Detail modulation: luminance-dominant (`80%` grayscale, `20%` color) instead of raw `detailC*2` RGB multiply; gain lowered `0.55 -> 0.45`; removes yellow/green hue push while keeping mild value breakup.
  - Kept detile gate (`detile.x *= saturate((N.z - .25)/.5)`), detailAA distance fade, normal-perturbation clamp/maxGrad 0.35, microShade subtlety, and slope/ground gate.

## Expected receipts / visual

- `[BldPbrTexRoll]` / `[BldSplatRoll]` should no longer show `newtreeleaves128`, `sm_redwood_bark`, `kbtree3_test`, `bark04S64`, `kb_ivy2_256`, `Newtreed256` as `ps=terrainSplatPS`; they should fall to treeAlpha/regular PBR path.
- Ground textures (grass/dirt/sand/rock/roads/pavement where detail atlas is appropriate) can still use `terrainSplatPS`.
- No bright-yellow conifer/leaf patches from grass detail multiplication.
- Terrain material transitions smoother (less jagged yellow/green polygon patches), detail breakup still present but luminance-neutral.
- Detile remains active on allowed natural ground (unchanged allowlist/gate).

## Validation

- `python tools/fast_build.py --check-shaders` => `113 passed, 0 failed` (includes `buildingPipePS.hlsl [main_terrainSplat]`).
- `cl /Zs` not runnable in this shell (PATH has ancient VS6 cl 12.00.8168 and slash mangling; VS2022 cl not on PATH/env not bootstrapped). C++ changes are signature-plumbing + one new static helper + one call-site arg addition; no other files touched.
- No build, no deploy, no game process touched.

Fix type: targeted shader+C++ gating/smoothing (no build) | Duration: ~session | Files: src/render/buildingPipe.cpp, src/render/bld_variants.cpp, src/render/bld_variants.h, shaders/buildingPipePS.hlsl, docs/reports/terrain-material-blend-fix.md
