# Grass / terrain color root-cause (procedural grass lane)

## Scope
- Inspected (in-scope): `src/render/PC_GrassRenderer.cpp`, `src/core/main_grass.cpp`, `shaders/ps/grassPS.hlsl`, `shaders/vs/grassSwayVS.hlsl`, `src/render/PC_GrassRenderer.h`, `src/skygfx.h` (grass config fields), `src/core/presets.cpp`/`presets_table.cpp` (grass preset wiring), `docs/reports/veg-V3-grass.md`, `docs/reports/vegetation-parity-matrix.md`.
- Not edited (other lanes / out of write scope): `shaders/ps/terrainSplatPS.*`, `PBR_Common.hlsl`, `src/render/bld_variants.cpp`, `src/render/buildingPipe.cpp`, `shaders/ps/VehiclePBR_Modern.hlsl`, tree-alpha/building texture bind paths.
- Evidence used: user screenshots (`VsrY2ZIcF5.jpg`, `Z2iObtZuQC.jpg`, `VAL2n9QDVf.jpg`, `gbkIdWQfef.jpg`, `xRohJcNA86.jpg`, old refs `Lk5sCHMrSI.jpg`, `N6fLXOGWeU.jpg`) described in task; log markers `[TreeAlphaBind]`, `[TreeAlphaCfg]`, `[TreeRoll]`, `[BldPbrTexRoll] ps=terrainSplatPS`, `[SysDump] tcSkyTop=(77,154,229) tcSkyBot=(59,152,222) tcAmb=(0.03,0,0)` (20:21-20:22). Game was NOT running during this pass; no build/taskkill/INI write.

## Symptom
- Over-saturated lime/yellow-green grass + embankment + palm/trees; harsh speckled / salt-and-pepper grass; noisy road/palm trunks in Red County / grassy-lot shots. Old refs show natural greens/browns (desert warm orange-tan sand, dark red-brown dry brush; crisp natural greens).

## Root cause (grass / vegetation lane)

### 1) Procedural grass per-plant intensity variance is additive-only (bright bias + speckle) — CONFIRMED in-scope cause
- Location: `src/render/PC_GrassRenderer.cpp`, `CGrassRenderer::DrawTriPlants()` (W8-1 block).
- Current (uncommitted VEG-I6 work) computes per-plant intensity as:
  - `variedIntensity = min(baseIntensity + intensityVar * rand01(), 255)` (additive only).
- Effect:
  - Mean brightness shifts upward by ~`intensityVar/2` vs the authored/base intensity (the pre-W8-1 path used `baseIntensity` once per TriPlant).
  - Per-plant random lift creates visible plant-to-plant brightness speckle ("salt-and-pepper"). Because the bias is upward, already-saturated green texels/material colors clip toward lime/yellow instead of varying around the authored tone.
  - This directly matches "yellow-green salt-and-pepper grass" for the procedural grass blade layer.
- RNG safety: one RNG draw per rendered plant is preserved; the existing skip paths still consume the same draw to keep the global sequence balanced.

### 2) `ps2ModulateGrass` PS2-modulate path is a 2x overbright multiplier when enabled — CONDITIONAL cause / risk
- Locations: `shaders/ps/grassPS.hlsl` (`c*color*255.0/128.0` = 1.992x), `src/core/main_grass.cpp` (`grassRenderCallback` uploads material color as c0 and selects `grassPixelShader` only when `config->ps2ModulateGrass` is on).
- Preset wiring: `ps2ModulateGrass` cascades from `ps2ModulateGlobal` (`presets.cpp`), default Maximum/Best PC presets set `ps2ModulateGlobal=0`, SA PS2/LCS/VCS/III PS2 set it to 1.
- Effect when enabled: doubles modulated grass brightness and clips channels, which produces lime/yellow on green vegetation. This is by-design for PS2-accuracy presets but is a blowout source if enabled on a modern/PBR-tuned setup.
- Not changed in this lane (legacy/preset behavior); reported as a preset/config risk.

### 3) `grassAddAmbient` / `fixGrassPlacement` / intensity hooks are dead (not wired) — NOT the active cause
- `src/core/main_grass.cpp` defines `setTextureAndColor` (can add `CTimeCycle_GetAmbient*255` when `grassAddAmbient` is on), `saveIntensity`, `fixSeed`; grep shows no hook/install sites. `grassAddAmbient` / `fixGrassPlacement` exist in config/menu but the render-time hooks are not installed.
- `setTextureAndColor` would be catastrophic if ever wired as-is (adds ambient*255 then clamps) — same class of lime blowout. It is currently inert, so not the active screenshot cause.

### 4) Procedural grass is only one layer of the reported symptom
- The procedural grass renderer (`PC_GrassRenderer` / `grassPS`) affects grass blades/plant atomics, not terrain ground textures, road asphalt, or tree/building materials. The screenshots also name embankment/road/palm trunks; log shows `BldPbrTexRoll ps=terrainSplatPS` and `TreeAlpha*`, which are outside grass-renderer scope.

## Edits made (grass lane only)
- `src/render/PC_GrassRenderer.cpp`
  - Centered W8-1 per-plant intensity jitter around `baseIntensity`: `I + round(intensityVar * (rand01() - 0.5))`, clamped to `[0,255]`.
  - Preserves mean brightness (matches old per-TriPlant base intensity on average), keeps one RNG draw per plant (skip-path balance unchanged), and removes the additive +`var/2` bright bias that pushed saturated greens to lime/salt-and-pepper.

## Not changed / explicit notes for other lanes (recommendations)

### terrainSplatPS / noise / detail lane (owned by other lane; DO NOT apply here)
- `BldPbrTexRoll ps=terrainSplatPS` is active in the log; "embankment", "noisy road", and ground "yellow-green salt-and-pepper" point at terrain splat / stochastic / detail-noise modulation, not procedural grass blades.
- Recommend checking `terrainSplatPS.*` for: saturation/green-channel gain, noise/detail blend strength, stochastic texturing mix, albedo tint multiplication, and any double-application of timecycle/ambient tint. Also verify `detailMaps` / `stochasticTexturing` / splat noise scale + strength against the old-ref natural greens.
- `tcAmb=(0.03,0,0)` is near-black red-only ambient in the dump; not a lime source by itself, but worth confirming terrain shader does not derive a bad tint from abnormal ambient.

### tree alpha / foliage texture lane (owned by other lane)
- `TreeAlphaBind/TreeAlphaCfg/TreeRoll` active; "palm/trees" and speckled foliage can come from alpha/cutout/mip-boost/detail modulation in tree/building paths. `treeAlphaMipBoost` is a known risk for harsh cutout/speckle (see parity matrix / foliage reports). Recommend reviewing tree alpha cutout ref, mip-boost, and foliage color modulation separately from procedural grass.

### grass PS2 modulation (config/preset)
- If a modern/PBR profile shows lime grass, confirm `ps2ModulateGrass=0` (and `ps2ModulateGlobal` not forcing it). The PS2 modulate shader intentionally applies a 1.992x multiplier.

## Before/after metrics / expected receipts
- Build/runtime validation: **not run** (game not running; build not run per instruction). Shader compile check not required for this C++-only edit.
- Syntax check: `cl /Zs` (VS2022 19.44.35228, x86) on `src/render/PC_GrassRenderer.cpp` with project include paths completed through headers; no syntax/compile error reported (only existing `_CRT_SECURE_NO_WARNINGS` macro redefinition warning from included headers).
- Expected visual delta (procedural grass blades only):
  - Mean grass blade brightness: ~unchanged vs authored base intensity (before: +`intensityVar/2` average bias; after: centered around base).
  - Per-plant intensity spread: same width (`intensityVar`) but centered, so dark/bright outliers are symmetric instead of bright-only.
  - Salt-and-pepper/lime clipping: reduced where procedural grass material/texture values were near saturation.
- Expected no-change receipts:
  - RNG consumption per plant remains 1 draw in the render path and 1 draw in each skip path (no sequence drift).
  - No change to `grassRenderCallback`, shader constants, PS2 modulate path, dual-pass/zwrite path, or non-grass files.
  - `legacyFaithful` behavior unaffected (change is inside the procedural grass renderer math; no config key semantics changed).

## Validation
- `cl /Zs` (syntax-only) for `src/render/PC_GrassRenderer.cpp`: PASS (no errors; macro-redefinition warning from existing headers).
- `python tools/fast_build.py --check-shaders`: NOT RUN (no shader files edited).
- Build / game runtime / log capture: NOT RUN (per task constraints).

Fix type: runtime bugfix (procedural grass color variance bias)
Duration: ~20m
Files: src/render/PC_GrassRenderer.cpp, docs/reports/grass-terrain-color.md
