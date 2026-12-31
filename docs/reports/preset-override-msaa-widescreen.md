# Preset-override / MSAA / widescreen lane report

Scope: mod-side config/preset/menu semantics only (`src/core/main_config.cpp`,
`src/core/presets.cpp` + report). No render/shader/entity files, no INI/game-dir
writes, no build, no process control. **GTA SA's own display/options/settings
(user's in-game settings at maximum) are never read, written, reset or hooked by
any change in this lane — skygfx_plus layers its own settings on top of them.**

## Root cause

`readIniFile()` (main_config.cpp) seeds the load with the selected `gamePreset`
(=14 "Maximum (Default)" on the live INI), then calls `skipPresetOwned(key)` for
every preset-table column. The old lambda returned `true` — *skip the INI read* —
whenever `gamePreset` named a real preset, **regardless of whether the key was
present in the INI**, and logged `[PresetOwn] key=... raw=... ignored` (receipt
keys `presetown_<preset>_<key>`, once per process). Consequences:

1. Every explicit `skygfx.ini` value for a preset-owned key
   (`smaaEnable`, `ssaoEnable`, `dualPass*`, `ps2Modulate*`, `buildingPipe`,
   `vehiclePipe`, `colorFilter`, `detailMaps`, `stochasticTexturing`,
   `envMapSize`, `envMapFarClipMult`, `sunGlare`, `pedShadows`,
   `stencilShadows`, `radiosity`, `doRadiosity`, `vcsTrails`, `grainFilter`,
   `infraredVision`, `nightVision`, `neoWaterDrops`, `ivGradeEnable`, `ivMode`,
   `tagsBuildingPipe`, …) was silently discarded → user's perception
   *"settings are set to don't change"*. A menu **reload** re-ran the same
   discard, so even live menu edits that had been written to the INI appeared
   to revert while `gamePreset=14` remained in the file.
2. `ivGradeEnable`/`ivMode` were worse: the preset branch discarded the return
   value outright (receipt-only), so no code path could ever apply them under a
   real preset.
3. There was **no mod-side D3D MSAA at all**: the only "MSAA" keys are
   `smaaEnable` (SMAA postFX, preset-owned → the reported "msaa disabled" path)
   and `reflectionMsaaLevel` (mod-side reflection *supersample* 0/2/4/8, never
   preset-owned, default 0).
4. Widescreen: **no widescreen/aspect setting or hook exists in this tree**
   (`skygfx.h:286`, `presets_table.cpp:159`, `presets_vanilla.cpp:27-28` all
   document "HUD/widescreen have no Config fields"; the only `*_Rotate_Aspect`
   symbols are the mod's corona/point-light *sprite* fix
   `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` 0x70E780, gated by
   `pointLightSpriteFix` — unrelated to screen aspect). Whatever widescreen fix
   the user runs (game option / separate ASI) is outside this mod and was not
   touched.

## Key ownership table — before / after

| Key (preset-owned column) | Before (gamePreset=14) | After |
|---|---|---|
| absent from INI (fresh INI) | preset value | preset value (unchanged) |
| present in a **modern** INI | **ignored** `[PresetOwn]` | **applied** `[PresetOverride]` |
| present in a **legacy** INI (no `gamePreset`/markers) | ignored `[PresetOwn]` | ignored `[PresetOwn]` (stale-key protection kept) |
| `gamePreset=-1` (CUSTOM) | all INI keys apply | unchanged |
| sentinel columns (`detailMaps`/`stochastic`/`sunGlare`/`neoWaterDrops`/`envMapSize`/`envMapFarClipMult`/`smaaEnable` when row = -1) | INI applies (never owned) | unchanged |
| `ivGradeEnable` / `ivMode` (modern INI, explicit) | ignored (return discarded) | applied `[PresetOverride]` |
| `[GTAIV] ivBuilding/ivVehicle/ivColorFilter/ivTone` | ignored under preset | **still ignored** (legacy migration aliases, bounded receipt kept — documented divergence) |
| non-column keys (`fxaaEnable`, `reflectionMsaaLevel`, `ssaoRadius`, …) | apply | unchanged |
| menu row edit → save | `PresetDivergentField` → `gamePreset=CUSTOM` | unchanged (verified; now also covers values applied from a hand-edited INI on their next save) |

Menu rows: audited — there is **no preset-ownership gate that hides or disables
rows**. Row dimming is effect-off gating (`RowInactiveReason`, `RowGate` bits)
and the UI-skin gate; SMAA (`Main>Effects`, `SMAA` tab, legacy debug menu) and
`reflectionMsaaLevel` (3 tabs, snap 0/2/4/8 via `MsaaLevelRowEdit`) are editable
in both ImGui and the native menu from the shared `BuildSettingRows()` table, so
native + ImGui parity already holds — nothing to unlock. `qualityPreset` is
`RK_NONE` "LOAD-TIME ONLY" by design (no live Config field), not preset-gated.

## Exact edits

`src/core/main_config.cpp`:
1. **:1484-1500** — PRESET OWNERSHIP CONTRACT comment rewritten: preset *seeds*,
   explicit modern-INI keys *layer on top*, legacy INI keeps old ignore
   behaviour, save self-resolves to CUSTOM; states GTA's own settings are never
   touched here.
2. **:1531-1557** — `skipPresetOwned` lambda rewritten:
   absent key → `true` (preset stands, no receipt, same as before);
   present + `legacyIni` → `true` + `[PresetOwn] … (legacy INI)`;
   present + modern → `false` + bounded
   `[PresetOverride] key=… raw=… applied over gamePreset=…(next save records CUSTOM)`
   (tag `presetovr_<preset>_<key>`, once per process) and the read runs.
3. **:2066-2108** — `ivGradeEnable`/`ivMode` block restructured:
   legacy INI → receipts-only (as before); absent keys under a preset → preset
   value stands (no family-default clobber); modern INI with an explicit key →
   falls through to the ordinary apply path with a `[PresetOverride]` receipt.
4. **:2723-2734** — new bounded effective-AA receipt after the `fxaaEnable` read:
   `[AA] effective: smaaEnable=%d fxaaEnable=%d reflectionMsaaLevel=%d gamePreset=…`
   (tag `aa_effective_state`, once per process).
5. **:3329-3335** — `saveConfigTo` round-trip comment updated to the new
   semantics.

`src/core/presets.cpp`:
6. **:94-104** — `PresetDivergentField` companion comment updated (explicit
   INI values applied over the preset also flip the next save to CUSTOM).

No menu files required changes (audit above); no `skygfx.h` change needed; no
config toggle added for widescreen (no existing hook to gate).

## Expected next-run receipts (bounded, once per process)

- `[PresetOverride] key=smaaEnable raw=1 applied over gamePreset=Maximum (Default)(14) (explicit INI wins; next save records CUSTOM)` — and the same for every other explicitly present owned key (replaces their old `… ignored` lines).
- `[PresetOwn] key=… ignored: … (legacy INI)` only for legacy files.
- `[AA] effective: smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0 gamePreset=Maximum (Default)(14)` (values per live INI).
- Unchanged: `[Preset] applied=Maximum (Default)(14) …`, `[Preset] default max preset applied …` on a fresh INI, `[Preset] save: … diverged at … -> gamePreset=CUSTOM` on the first save after a divergent load.
- No `[PresetOwn] … ignored` lines remain for modern INIs.

## Behaviour guarantees

- **Fresh INI (no `gamePreset`, no keys)**: resolves to preset 14, all owned reads skipped (absent keys) → identical maxed boot as before.
- **legacyFaithful**: `applyLegacyFaithfulOverrides()` runs after all reads (main_config.cpp:3175) and forces its values in memory — unaffected.
- **legacy INI**: byte-identical to before (preset owns; explicit keys receipt-only).
- **GTA SA's own settings**: no code path in this lane reads/writes game options, display mode, anti-aliasing or widescreen state; no hooks added or modified.

## Risks

1. A modern INI whose owned keys were written by an *older* skygfx version now applies them instead of the preset (intended: explicit user data wins; the first save normalises `gamePreset=CUSTOM`).
2. Unparseable explicit values take the normal CUSTOM-mode parse (e.g. `readint` garbage → 0) — pre-existing behaviour, now reachable under a real preset.
3. `[GTAIV]` alias keys remain preset-owned (still ignored under a real preset) — deliberate scope bound; documented above.
4. First boot after the fix emits one `[PresetOverride]` line per explicitly present owned key (~30 bounded lines).
5. `reflectionMsaaLevel` default deliberately left at 0 (cost: 2×/4×/8× reflection-buffer supersample in `env_mips.cpp`/`envmap.cpp`; raising the default would change fresh-install GPU cost without helping the user's explicit `=0`). The menu/INI now reliably applies it (never preset-owned).

## Validation

- `cl /Zs /nologo /EHsc /MD /DNDEBUG … src\core\main_config.cpp src\core\presets.cpp` (VS2022 x86 dev prompt, vcxproj include set) → **ZSEXIT=0**, only pre-existing C4005 `_CRT_SECURE_NO_WARNINGS` redefinition warning.
- Skipped by instruction: `tools/fast_build.py`, game launch, any write to `E:\games`, `taskkill`, INI edits, render/shader/entity files.

Fix type: preset-ownership override semantics (config lane) | Duration: ~50 min | Files: src/core/main_config.cpp, src/core/presets.cpp, docs/reports/preset-override-msaa-widescreen.md
