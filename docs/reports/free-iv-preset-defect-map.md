# IV preset defect map — latest screenshot defects (09:55-10:01 run, build 2,950,656 bytes)

## Defect 1 – Flat gray/white ped mannequins
- Defect: Ped mannequins rendered as flat gray/white (no texture)
- Receipt(s): 
  - `src/core/main_scene.cpp:171-174` – D3D9RenderDefault_DUAL stage-0 combine left on SELECTARG2(DIFFUSE) (non-canonical)
  - `src/entities/chars_texture.cpp:515-543` – chars_PedStage0Resync, chars_pedStage0ForceCombine (repair)
- Owner: `src/core/main_scene.cpp` (D3D9RenderDefault_DUAL), `src/entities/chars_texture.cpp` (chars_PedStage0Resync)
- Confidence: high
- Fix: Enforce MODULATE(TEXTURE,DIFFUSE) for color+alpha via write-on-diff park->target L2 + raw L3 pin; add sceneStage0RestoreCanonical() after D3D9RenderDual; gated by legacyFaithful/pedTexResync.

## Defect 2 – Near-black LSPD cruiser body
- Defect: LSPD cruiser body appears near-black instead of proper color
- Receipt(s):
  - `src/render/vehiclePipe.cpp:3727` – [VehBlack] gate (near-black discriminator)
  - `src/render/vehiclePipe.cpp:2235` – [CopTrim] receipt (trim trim)
- Owner: `src/render/vehiclePipe.cpp` (vehiclePipe.cpp)
- Confidence: medium-high
- Fix: Exclude copcarla P1/P2 black sentinel from flat black substitution or force cop primary paint colour; extend [CopTrim] gate to generic/grunge/decals (vehiclegeneric256/vehiclegrunge256/vehiclepoldecals128) so trim draws are named.

## Defect 3 – Colored sparkle dots
- Defect: Colored speckle dots on vehicle surfaces (additive env/spec FX)
- Receipt(s):
  - `src/render/vehiclePipe.cpp` – [VehIVfx] additive env/spec pass (vehPs2FxPass)
  - `src/render/coronaShield.cpp` – [SpriteDepthFix] CCoronas_exit depth repair (depth drift)
- Owner: `src/render/vehiclePipe.cpp` (FX pass), `src/render/coronaShield.cpp` (CCoronas)
- Confidence: medium-low
- Fix: Ensure additive env/spec pass skips when envData/specData absent; verify corona ZTEST/ZFUNC repair holds for all sprite depth contexts.

## Defect 4 – Magenta wall
- Defect: Magenta wall on building surfaces (blended opaque TAC_OPAQUE meshes with alpha 0 bleed)
- Receipt(s):
  - `src/render/buildingPipe.cpp:948-963` – buildingPipe_setVertexAlpha L3 blend pin (device ALPHABLENDENABLE pinned to cache)
  - `[BldPbrTexRoll]`/`[BldSplatRoll]`/`[TreeRoll]` name the wall; `[BldTexKey]=0`
- Owner: `src/render/buildingPipe.cpp` (buildingPipe_setVertexAlpha)
- Confidence: high
- Fix: Pin device ALPHABLENDENABLE to the same value the cache holds (L3 blend pin); ensure L3 blend pin is applied for all opaque TAC_OPAQUE meshes; verify no raw writers leave DEVICE ALPHABLENDENABLE on while cache holds FALSE.

## Defect 5 – Tree edge speckle
- Defect: Tree edge speckle (grid/ring lattice) due to fixed alpha ref 100 vs leaf alpha mean, no mip-level compensation
- Receipt(s):
  - `src/render/treeWind.cpp:142-153` – extended [TreeRoll] receipt with fmt/lv/psBind/at/bl/zw/smp fields (texture name, mip level, PS bind, alpha test ref, blend, sampler)
- Owner: `src/render/treeWind.cpp`
- Confidence: high
- Fix: Add missing foliage draw fields to TreeRoll receipt (fmt/lv/psBind/at/bl/zw/smp) to expose fixed alpha threshold and enable mip-aware compensation.

## Defect 6 – Cyan trim (pale-cyan patches)
- Defect: Pale-cyan/cream trim patches on LSPD cruiser and taxi (unpainted trim material suppressed as car paint)
- Receipt(s):
  - `src/render/vehiclePipe.cpp:2235` – [CopTrim] receipt (trim trim)
  - `cop-cyan-trim-analysis.md` evidence (material classification, raw colour classification)
- Owner: `src/render/vehiclePipe.cpp`
- Confidence: high
- Fix: Classify material raw colour with VehShaders_ClassifyPaintMarker (vehPaintSubstitute); only BODY paint markers are paint; in opaque PBR path `SURFACE_CAR_BODY` + not BODY paint marker + near-white literal colour (`min(r,g,b) >= 224`) route to `SURFACE_CAR_MATTE` and force envEff to 0.

## Build state
- Build state: 2,950,656 bytes (ASI `skygfx.asi` after fast build)

## Report metadata
- File path: docs/reports/free-iv-preset-defect-map.md
- Line count: 66
- Fix type: docs
- Duration: 2026-12-24 00:00-2026-12-24 23:59 (UTC)
- Files: docs/reports/free-iv-preset-defect-map.md

FREE_TIER_OK