# Noise/detail taming (roads/terrain/buildings/trees)

## User complaint
> "the noise detailgin is not scalign properly and is too harsh neesd tamign a bit so it work s properly with the nromals nad stuf"

Receipts (user): `[BldPbrTexRoll] ... tex='Gen_Log' ... detail='Detail_WoodVert' ps=terrainSplatPS ...`, `[BldPbrTexOvf] name='cos_hiwaymid_256' ... ps=terrainSplatPS`, `[TreeAlphaBind] ...`, `[TreeAlphaCfg] summary ... last=c1(1.000,0.392)`. Screens show road/grass/wall/tree speckle and harsh detail contrast.

## Root cause (code)

### 1) `shaders/buildingPipePS.hlsl` — `main_terrainSplat` (terrainSplatPS, used by roads/terrain/building-splat path per logs)
- **Bad scaling / harsh darken:** detail modulation was `base.rgb *= w.x + detailC * splatParams.w;` which is `lerp(1, detailC*gain, detailMix)`. With default `splatParams.w=1` (CPU `bld_variants.cpp:203`) and a typical 0.5-gray detail texel this became `lerp(1,0.5,detailMix)` = up to 50% darken (harsh, not neutral). Not centered on 0.5-gray.
- **No distance/mip scaling:** macro/micro detail sampled at fixed UV tiles (`splatParams.x/y = tile, tile*4`) with no screen-space footprint fade; micro (4x) aliases into speckle at distance.
- **Normal/detail speckle:** fake normal perturbation (`Ndetail` from `ddx/ddy` of detail luminance projected onto world surface) used full-strength derivative and `microShade = 1 + (nlBump-nlFlat)*0.5` multiplied by `detailMix` only. High-frequency detail derivatives alias at distance/mips => noisy normal speckle on roads/flat surfaces; no magnitude clamp.

### 2) `shaders/ps/simpleDetailStochasticPS.hlsl` (PS2/Xbox stochastic detail buildings)
- **Constant UV jitter (noise):** `jitter = hash2D2D_stoch(UV*100.0) * 0.01` — fixed 0.01 UV, not centered, not mip/distance-aware. At distance this is many texels / unstable => shimmer/speckle on base and detail.
- **Harsh detail:** `final.rgb *= tex2DStochastic(tex2_detail, uv*detailtile).rgb * 2.0;` raw 2x multiply, no centering blend, no distance fade.

### 3) `shaders/ps/simpleDetailPS.hlsl` (non-stochastic detail buildings)
- **Harsh detail:** same `* detail.rgb * 2.0` hard multiply, no distance fade/centering blend.

### 4) `shaders/ps/xbox/xboxBuildingStochasticPS.hlsl` (Xbox env-building stochastic)
- **Constant UV jitter:** same fixed 0.01 UV jitter (noise/shimmer), not mip-aware. (No detail-multiply path here; env map path left structurally unchanged.)

### Not the cause (inspected, unchanged)
- `shaders/include/Noise.hlsl`, `noise_cloud.hlsli`, `src/render/utilitynoise.cpp`: s9 blue-noise/utility noise system; not sampled by these detail/terrain detail paths.
- `PBR_Common.hlsl` edge-normal helpers: identity when `edgeStrength==0` (live INI edgeSmooth=0); not used by these shaders.
- CPU bind `src/render/bld_variants.cpp`: sets `splatParams={tile, tile*4, 1.0, 1.0}` (c1) and selects `terrainSplatPS`; no code change needed for this symptom (shader now interprets gain safely). Config/preset tuning out of scope.

## Fix (shader math)

### `buildingPipePS.hlsl` main_terrainSplat
- Added screen-space UV footprint fade (macro/micro): `fp = max(length(ddx(uv)),length(ddy(uv)))`, `detailAA = 1-saturate((fp-0.35)/1.65)`; `detailAA = min(macro,micro)`.
- Centered detail around 0.5-gray neutral with legacy 2x convention but tamed: `detailGain = saturate(splatParams.w) * 0.55 * detailAA; detailMod = lerp(1, detailC*2.0, detailGain); base.rgb *= lerp(1, detailMod, detailMix);`
  - Before (full detail, gray 0.5, gain 1): `lerp(1,0.5,1)=0.5` (50% dark, harsh).
  - After (full detail, gray 0.5): `lerp(1, lerp(1,1.0,0.55*AA), 1)=1.0` (neutral). Variation around 0.5 now modulates +/- subtly.
- Normal perturbation tamed and distance-aware: `dh *= detailAA^2`; gradient clamped to `maxGrad=0.35` (`surfGrad` scaled by `maxGrad/max(maxGrad,gradLen)`); shade factor `1 + (nlBump-nlFlat)*0.35` (was 0.5); final apply `lerp(1,microShade, detailMix*detailAA*0.65)`. NaN/zero guards preserved (`abs(det)>1e-7`, length guards, NaN comparison guard).

### `simpleDetailStochasticPS.hlsl` / `xboxBuildingStochasticPS.hlsl`
- Stochastic jitter made mip/distance-aware and centered:
  - Before: `jitter = hash2D2D_stoch(UV*100.0) * 0.01` (constant, biased 0..+0.01 UV).
  - After: `fp=max(length(ddx(UV)),length(ddy(UV))); fade=1-saturate((fp-0.25)/1.25); jitter=(hash(...)-0.5) * (maxFp * 0.35 * fade);`
  - Near: sub-texel jitter proportional to footprint (breaks tiling). Far/aliased (large fp): fades to 0 (no shimmer/speckle).

### `simpleDetailStochasticPS.hlsl` / `simpleDetailPS.hlsl`
- Detail multiply tamed/fade:
  - Before: `final.rgb *= detail.rgb * 2.0;`
  - After: `detailAA=1-saturate((fp-0.35)/1.65); strength=0.55*detailAA; final.rgb *= lerp(1, detail.rgb*2.0, strength);`
  - Neutral 0.5 gray => 1.0; contrast scaled down; fades with distance.

## Expected receipts / validation
- Visual: roads/terrain (`terrainSplatPS`, e.g. `cos_hiwaymid_256`) lose high-frequency dark speckle and harsh blotching; grass/building detail less contrasty; far distance no longer shimmers (stochastic/detail fade by footprint).
- Normals/detail interaction: terrain microShade no longer injects aliased normal speckle at distance (gradient damp + clamp + AA fade); still gives subtle close-range relief.
- No register/sampler layout changes. ps_3_0 preserved. Legacy detail convention (0.5-gray neutral, *2.0) preserved but tempered.
- Config knobs (out of scope, not changed): `detailMaps`, `stochasticTexturing`, `noiseDetail`, terrain splat params in `bld_variants.cpp` (`splatParams` c1).

## Checks
- `python tools/fast_build.py --check-shaders` (required): see command result below in task report.

Fix type: shader-math (detail centering + mip/distance fade + stochastic jitter taming) | Duration: ~session | Files: shaders/buildingPipePS.hlsl, shaders/ps/simpleDetailStochasticPS.hlsl, shaders/ps/simpleDetailPS.hlsl, shaders/ps/xbox/xboxBuildingStochasticPS.hlsl, docs/reports/noise-detail-taming.md
