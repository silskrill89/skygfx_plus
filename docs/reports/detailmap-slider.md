# Detail-map intensity multiplier — config + ImGui slider

## 1. Parameter found (pre-change, file:line, value)

No INI key existed for detail-map intensity (`E:\games\gtasa_skygfx_plus\skygfx.ini` read-only check: only `detailMaps = 1` (:112) and `noiseDetail = 1` (:211); `detailtile` lives in `models/texdb.txt`). Both detail blend strengths were hard-coded shader constants:

| Path | Site (pre-change) | Value |
|------|-------------------|-------|
| PBR terrain splat `main_terrainSplat` (roads/terrain) | `shaders/buildingPipePS.hlsl:369` `detailGain = saturate(splatParams.w) * 0.45 * detailAA` — CPU upload `src/render/bld_variants.cpp:314` `splatParams[4] = { tile, tile*4, 1.0f, 1.0f }` (so `splatParams.w` was a fixed 1.0) | base **0.45** (tamed from 0.55 in terrain-material-blend-fix) |
| PS2/Xbox detail buildings `simpleDetailPS` | `shaders/ps/simpleDetailPS.hlsl:33` `strength = 0.55 * detailAA` | **0.55** |
| PS2/Xbox stochastic detail `simpleDetailStochasticPS` | `shaders/ps/simpleDetailStochasticPS.hlsl:63` `strength = 0.55 * detailAA` | **0.55** |

## 2. Plumbing added

New config key **`detailMapIntensity`** (float, range 0..3, default **1.15**, not preset-owned):

- `src/skygfx.h:1108` — `float detailMapIntensity;` appended at END of `struct Config` (pinned offsets version/fixGrassPlacement/doglare unchanged).
- `src/skygfx.h:1135-1151` — `SkyDetailMapIntensity(const Config*)` helper: NULL config / NaN / `legacyFaithful` -> 1.0 baseline; clamps 0..3.
- `src/core/main_config.cpp:69-79` — `clampDetailMapIntensity()` (0..3).
- `src/core/main_config.cpp:2526-2529` — read `detailMapIntensity` (default 1.15) + clamp in `readIniFile` (next to `textureDetile`; not wrapped in `skipPresetOwned`).
- `src/core/main_config.cpp:681` — clamp in `refreshIni` (reload/setConfig).
- `src/core/main_config.cpp:3029-3031` — fresh-INI defaults block.
- `src/core/main_config.cpp:3125` — `ADD_IF_MISSING("SkyGfx", "detailMapIntensity", "1.15")`.
- `src/core/main_config.cpp:4004-4005` — clamp + persist in `saveConfigTo`.
- `src/core/menu_core.cpp:132` — `kKeyDefaults` `{ "detailMapIntensity", 1.15f }`.
- `src/core/menu_core.cpp:812` — `kFloatKeySteps` `{ "detailMapIntensity", 0.05f }`.
- `src/core/menu_core.h:89` — `MENUCORE_STEP_OVERRIDE_COUNT 15 -> 16` (6 float + 10 int; matches the new step entry, static_assert satisfied).
- `src/core/menu_sections.cpp:983-995` — `ClampMenuRanges()` 0..3 clamp + NaN -> 1.0 (mirrors `clampDetailMapIntensity`, tagged `detailmap_clamp`).
- `src/render/bld_variants.cpp:245` — `simpleDetail*` c3 (`detileParams`) `.z = SkyDetailMapIntensity(config)` (was reserved 0; `.x/.y` detile untouched).
- `src/render/bld_variants.cpp:318` — terrain splat `splatParams.w = SkyDetailMapIntensity(config)` (was hard-coded 1.0).
- `shaders/buildingPipePS.hlsl:191,374-375` — `detailInt = (splatParams.w >= 0.0) ? min(splatParams.w, 3.0) : 1.0; detailGain = detailInt * 0.45 * detailAA;` (old `saturate(splatParams.w)` would clamp >1 multipliers to 1, so it was replaced).
- `shaders/ps/simpleDetailPS.hlsl:36-37` & `shaders/ps/simpleDetailStochasticPS.hlsl:65-66` — `detailInt = (detileParams.z >= 0.0) ? min(detileParams.z, 3.0) : 1.0; strength = 0.55 * detailInt * detailAA;`.
- `shaders/include/Detile.hlsli` — contract comment updated (`.z` = detail intensity).

## 3. Slider row (ImGui, shared registry)

- `src/core/menu_settings.cpp:259-265` — `rFn("detailMapIntensity", "Detail map intensity", &config->detailMapIntensity, 0.0f, 3.0f, ...)` right after `textureDetileStrength`, in the **Main > Rendering features** group (with `detailMaps`/`noiseDetail`/`textureDetile`). ImGui draws RK_FLOAT as `SliderFloat(0..3)` (`menu_rows.cpp:84-91`); native bridge step 0.05.
- `src/core/menu_settings.cpp:1994` — coverage-group classification: `detailMapIntensity` -> `CG_STATE` (same family as `detailMaps`/`textureDetile`).

## 4. Default value bump ("just a lil bit")

- Code default: **1.0 -> 1.15** (+15%).
  - terrain splat effective gain: `0.45 * 1.15 = 0.5175` (was 0.45)
  - simpleDetail* effective gain: `0.55 * 1.15 = 0.6325` (was 0.55)
- INI: no `detailMapIntensity` key currently exists in `E:\games\gtasa_skygfx_plus\skygfx.ini` (NOT edited by this lane). With the key absent the code default 1.15 applies. Suggested line for the orchestrator to insert in `[SkyGfx]` (alphabetical, after `detailMaps = 1` at line 112):
  ```
  detailMapIntensity = 1.15
  ```
  Range 0..3; 1.0 restores the old tamed look; 1.3 is the next obvious step if still tame.

## 5. Validation

- `cl /Zs` (VS2022 Enterprise x86, `vcvars32`, project include set, `/Zs /W3 /FS /Zc:threadSafeInit-`; bat `%TEMP%\opencode\zs_detailmap.bat`): exit 0 for all 5 edited .cpp — `src/core/main_config.cpp`, `src/core/menu_core.cpp`, `src/core/menu_settings.cpp`, `src/core/menu_sections.cpp`, `src/render/bld_variants.cpp`. Only pre-existing warnings (`C4005 _CRT_SECURE_NO_WARNINGS` redefinition, `C4530` in main_config.cpp).
- Negative control (`%TEMP%\opencode\zs_negctl.cpp`, missing `}`): exit 2, `fatal error C1075: '{': no matching token found`.
- `python tools/fast_build.py --check-shaders`: **113 passed, 0 failed** — "All shaders valid".
- Skipped: no build / no deploy / no taskkill / no INI or `E:\games` writes (game may be running).

Fix type: detail-map intensity slider | Duration: ~15m | Files: src/skygfx.h, src/core/main_config.cpp, src/core/menu_core.cpp, src/core/menu_core.h, src/core/menu_settings.cpp, src/core/menu_sections.cpp, src/render/bld_variants.cpp, shaders/buildingPipePS.hlsl, shaders/ps/simpleDetailPS.hlsl, shaders/ps/simpleDetailStochasticPS.hlsl, shaders/include/Detile.hlsli, docs/reports/detailmap-slider.md
