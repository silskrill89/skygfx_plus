# Default Maxed Preset (gamePreset default)

## Fix type
preset-default

## Objective
Make default-on-load use a maxed modern preset that folds IV-grade as a component (not the whole IV preset). Keep IV PC as an ordinary optional preset.

## Changes

### 1) Preset table (`src/core/presets_table.cpp`)
- Index 14 (`PRESET_SKYGFXPLUSULTRAMAXDELUXE` enum id kept stable) renamed:
  - `presetNames[14]`: `"skygfxplusultramaxdeluxe"` -> `"Maximum (Default)"`
  - `presetConfigs[14].name`: `"skygfxplusultramaxdeluxe"` -> `"Maximum (Default)"`
- Index 14 row values (maxed modern + IV component, all explicit/owned, no `-1` sentinels):
  - `buildingPipe=BUILDING_PBR` (modern PBR building)
  - `vehiclePipe=CAR_MODERN` (modern PBR vehicle)
  - `colorFilter=COLORFILTER_MODERN`
  - `ps2ModulateGlobal=0, dualPassGlobal=1, radiosity=1, doRadiosity=1, vcsTrails=0` (drift-fix: row 14 has `vcsTrails=0`; `vcsTrails=1` short-circuits `RadiosityBody` into `Radiosity_VCS` — see the row comment in `src/core/presets_table.cpp:106-116`)
  - `pedShadows=1, stencilShadows=1, grainFilter=1(PC), infraredVision=0, nightVision=0`
  - `ssaoEnable=1, smaaEnable=1, smaaPreset=3(ULTRA)` (`smaaPreset` column is written to padding `_reserved_smaaPreset` — live SMAA preset is an internal constant)
  - `ivGradeEnable=1` (IV grade component folded in)
  - `detailMaps=1, stochastic=1, doglare=0, neoWaterDrops=0, envMapSize=256, envMapFarClipMult=1.0f` (drift-fix: row 14 has sun glare OFF and neo water drops OFF — `src/core/presets_table.cpp:127-128`)
- Index 12 `"IV PC"` left intact (separate optional preset).
- Index 13 `"Best PC (Default)"` left intact.

### 2) Default resolution (`src/core/main_config.cpp`, `readIniFile` gamePreset block)
- Absent `gamePreset` key (fresh/missing INI) now resolves to `PRESET_SKYGFXPLUSULTRAMAXDELUXE` (index 14) and applies it.
  - Emits bounded one-shot receipt: `[Preset] default max preset applied name=%s idx=%d (gamePreset key absent)` (`dbglog_first("preset_default_max")`).
  - `ApplyPreset` then emits existing receipt: `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`.
- Explicit `gamePreset=-1` (CUSTOM) is preserved (key present branch) -> no preset apply, explicit INI keys win (legacy behavior).
- Explicit valid preset id `0..NUM_PRESETS-1` preserved/applied as before.
- Preset ownership contract (updated by the later preset-override lane, `docs/reports/preset-override-msaa-widescreen.md`): `gamePreset` seeds the load; an **absent** owned key keeps the preset value; an **explicit key in a modern INI WINS** (bounded `[PresetOverride]` receipt, next save records CUSTOM); a legacy INI (no `gamePreset`/markers) still ignores explicit owned keys (`[PresetOwn]` receipts). Non-owned look keys (tonemap/ivGrade params/mask/water/bloom/dof/godrays/heightfog/ambient/etc.) still read from INI. Code: `src/core/main_config.cpp:1485-1557`.

### 3) `src/skygfx.h`
- Comment on `PRESET_SKYGFXPLUSULTRAMAXDELUXE` updated to neutral wording; enum identifier kept stable.

### 4) Live INI (game dir, not repo)
- Backup: `E:\games\gtasa_skygfx_plus\skygfx.ini.bak_maxpreset_20261225`
- Backup: `E:\games\gtasa_skygfx_plus\configs\LA 1992.ini.bak_maxpreset_20261225`
- `E:\games\gtasa_skygfx_plus\skygfx.ini`: `gamePreset = 12` -> `gamePreset = 14`; LA 1992 look keys left intact.
- Copied updated `skygfx.ini` to `E:\games\gtasa_skygfx_plus\configs\LA 1992.ini` (per request).
- Previous owned keys in INI (buildingPipe/vehiclePipe/colorFilter/ivGradeEnable/ssao/smaa/radiosity/dualPass/detail/stochastic/sunGlare/neoWaterDrops/envMap*/vcsTrails/pedShadows/stencilShadows/grain/ps2Modulate etc.) remain in file; under the current contract (modern INI) an explicit key **wins over the preset** with a bounded `[PresetOverride]` receipt and the next save normalizes `gamePreset=CUSTOM` on divergence. Only legacy INIs ignore them (`[PresetOwn]` receipts).

## Menu/native name
- Preset names come from `presetNames[]` (`src/core/presets_table.cpp`); no hardcoded "skygfxplusultramaxdeluxe" string remains in `src/`. ImGui/Style combo uses curated labels (not `presetNames`) and was not changed; native/menu preset lists that consume `presetNames` will show `Maximum (Default)`.

## Hardening / leak / refcount / fault-cleanup pass (touched code)
- No heap, no new alloc/free, no refcounted objects touched.
- Default-resolution reads key presence via `std::string` from existing `mINI` copy (already used throughout); no pointer ownership change.
- Bounds preserved: explicit value parsed then gated by `>=0 && < NUM_PRESETS`; out-of-range/garbage falls back to CUSTOM (existing behavior).
- `presetOwned`/skipPresetOwned logic unchanged; no null deref risk added (`c` null-guard exists at top of read path / ApplyPreset already guards).
- `ApplyPreset` still sets `c->preset` and cascades; `PresetDivergentField` covers all owned columns including new explicit extras (no `-1` sentinels in row 14) so a matching live config will not spuriously flip to CUSTOM.
- No D3D/render-state/device lifetime changes.

## Validation
- `python tools/fast_build.py --fastest` (no gta_sa.exe running; tasklist checked): **exit 0**
  - Shaders: 0 compiled, 96 up-to-date, 0 failed (0.39s)
  - MSBuild Release|Win32 (incremental): success (167.24s)
  - Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,733,056 bytes, 2026-12-25 22:26 local)
  - Deploy: ASI already deployed (post-build)
  - No errors.

## Expected runtime receipts (next run)
- On fresh/absent `gamePreset`: `[Preset] default max preset applied name=Maximum (Default) idx=14 (gamePreset key absent)` (once) then `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`
- On this live INI (now `gamePreset=14`, modern INI): `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1` and bounded `[PresetOverride]` receipts for explicit owned keys (e.g. buildingPipe/vehiclePipe/colorFilter/dualPass/ssaoEnable/radiosity/doRadiosity/vcsTrails/grainFilter/neoWaterDrops/detailMaps/stochasticTexturing/sunGlare/envMapSize/envMapFarClipMult/pedShadows/stencilShadows/ps2Modulate...) — those explicit values apply on top of the preset (e.g. live `vcsTrails=1` overrides the row's 0). `[PresetOwn] ... (legacy INI)` only for legacy INIs.
- IV grade active: `[IVGrade] enable=1 mask=0x7F` (from existing config-resolution receipt path).

## Risks / notes
- Absent `gamePreset` key now applies max preset (owns preset columns). Old INIs without `gamePreset` key but with custom owned-column values will have those owned columns overridden by the max preset; non-owned look/tuning keys still apply. This matches the requested default.
- `envMapSize=256` / `envMapFarClipMult=1.0f` are explicit per user spec (lower than ULTRA case-3 defaults 512/2.0) but are now owned by the default preset.
- Pre-existing dirty/untracked worktree changes were present (not touched by this lane): `src/core/presets.cpp`, `src/skygfx.h` had pre-existing modifications; `src/core/presets_vanilla.cpp`, `src/core/menu_presets.cpp` were pre-existing untracked files; many other unrelated dirty files exist. Only scoped files above were intentionally edited for this task.
