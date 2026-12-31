# Texture pattern breakup (de-tile) — CONFIG + MENU lane report

Scope: config plumbing + shared menu registry only. Shader/CPU math is a
sibling lane (no shader, `buildingPipe.cpp`, `bld_variants.cpp` or INI file
was touched).

## 1. Diff summary (exact, per file)

### `src/skygfx.h`
- Appended at the **END of `struct Config`** (after `uiRadarCompass`), so
  every pre-existing offset — including the three `static_assert`-pinned ones
  (`version==0`, `fixGrassPlacement==8`, `doglare==12`) — is unchanged:
  ```cpp
  int    textureDetile;          // 0 = off, 1 = on (default 1)
  float  textureDetileStrength;  // 0..1, default 0.65
  ```
- New shared helper immediately after the `static_assert`s (single truth for
  the CPU/shader wiring lanes):
  ```cpp
  inline float SkyDetileStrength(const Config *c);
  ```
  Returns `0.0f` when `c == NULL`, `textureDetile == 0`, or
  `legacyFaithful != 0`; returns `0.0f` on NaN; otherwise clamps the strength
  to `0..1`. Documented as defence-in-depth on top of the legacy override.

### `src/core/main_config.cpp`
- `clampDetileConfig(Config*)` (next to `clampLegacyLevers`, line ~61):
  `textureDetile` → `clampInt(0,1)`, `textureDetileStrength` →
  `clampFloat(0,1)`; null-guarded. `readfloat` already rejects NaN, so only
  the range clamp is needed.
- **Read** (`readIniFile`, right after the `noiseDetail` alias block):
  `c->textureDetile = readint(cfg.get("SkyGfx","textureDetile",""), 1);`
  `c->textureDetileStrength = readfloat(cfg.get("SkyGfx","textureDetileStrength",""), 0.65f);`
  then `clampDetileConfig(c)`. **Not** wrapped in `skipPresetOwned` → the key
  is not preset-owned; a live INI value always wins.
- **legacyFaithful**: `applyLegacyFaithfulOverrides` now forces
  `c->textureDetile = 0;` (in-memory only, before the INI write-back, so the
  user's INI is never rewritten by the load path) → byte-identical legacy
  tiling path.
- **Fresh INI defaults** (new-INI block, after `ededWindEnable`):
  `; textureDetile: ...` comment + `textureDetile = 1`,
  `; textureDetileStrength: ...` comment + `textureDetileStrength = 0.65`.
- **ADD_IF_MISSING** (existing non-legacy INI, after `ededWindEnable`):
  `ADD_IF_MISSING("SkyGfx","textureDetile","1")` and
  `ADD_IF_MISSING("SkyGfx","textureDetileStrength","0.65")` → one-time
  `iniDirty` write; legacy INIs are untouched (branch is `else if(!legacyIni)`).
- **saveConfigTo**: `clampDetileConfig(c);` then
  `cfg.set("SkyGfx","textureDetile", ...)` and
  `cfg.set("SkyGfx","textureDetileStrength", std::to_string(...))`, placed
  after the canonical `noiseDetail` write.
- **refreshIni**: `clampDetileConfig(config)` after `clampLegacyLevers`, plus
  a **change-only** receipt (static last-value compare, never per frame):
  `[Detile] cfg on=%d strength=%.2f eff=%.2f` where `eff` is
  `SkyDetileStrength(config)`.

### `src/core/menu_core.cpp`
- `kKeyDefaults[]` (reset-default table) additions:
  `{ "textureDetile", 1 }, { "textureDetileStrength", 0.65f },` — mirrors the
  `readIniFile` literals, so right-click "Reset to default", the
  "Modified settings" filter and section reset all work.
- `kFloatKeySteps[]`: added `{ "textureDetileStrength", 0.05f }` → native
  step **0.05** (the 0..1 range fallback would otherwise be 0.01).

### `src/core/menu_core.h`
- `MENUCORE_STEP_OVERRIDE_COUNT` 14 → **15** (comment "5 float + 10 int").
  The `static_assert` in `menu_core.cpp` (table sizes == count) passes; the
  `[NativeMenu] core init` receipt prints the new count.

### `src/core/menu_settings.cpp`
- Two rows in `BuildSettingRows()`, `G("Main", "Rendering features")`,
  immediately after the `noiseDetail` row (row macros unchanged):
  - `rWn("textureDetile", "Pattern breakup (de-tile textures)", &config->textureDetile, ...)` → `RK_BOOL`
  - `rFn("textureDetileStrength", "Breakup strength", &config->textureDetileStrength, 0.0f, 1.0f, ...)` → `RK_FLOAT` 0..1
  Both carry notes; no `onEdit` hook (none needed), no gate bit, no skin
  gate, no mode owner → no pill, not greyed, not restart-required.
- `CoverageGroupIndex`: both keys added to the `CG_STATE`
  ("Alpha/Blend/State") exact-key list next to `detailMaps`/`noiseDetail`,
  so the All-Settings inventory groups them with the other texture rows.

### `src/core/menu_sections.cpp`
- `ClampMenuRanges()`: added a detile clamp block (0/1 gate + 0..1 strength,
  NaN strength → 0) matching `clampDetileConfig`, so a native/ImGui edit is
  re-asserted before persist.

### Not changed (deliberately)
- `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_rows.cpp`,
  `debugmenu_ui.cpp`: both menus already render `GetSettingRows()` generically
  (native `RowTabMatches` + dynamic 12-slot pagination; ImGui
  `DrawRowsForTab`), so no per-menu code was needed. `MENUNAV_SECTION_COUNT`
  (31) and the frozen `s_menuSections[]` order are untouched → no pagination
  or nav-bounds risk.
- Presets (`presets.cpp`, `presets_table.cpp`) untouched → not preset-owned.
- No INI file edited (write path only goes through `cfg.set`).

## 2. kKeyDefaults wiring
| key | default | consumer |
|---|---|---|
| `textureDetile` | `1` | `RowDefaultValue` → right-click reset, "Modified settings" diff, `ResetRowToDefault` |
| `textureDetileStrength` | `0.65f` | same (float, 1e-4 epsilon compare in `RowIsChanged`) |

The once-per-build `[Menu] defaults audit` will report
`all have parser defaults` (both live rows have entries).

## 3. Row section / index
- Registry: `BuildSettingRows()` → tab **`"Main"`**, group
  **`"Rendering features"`** — the same group as `detailMaps`,
  `buildingPBRWetGGX`, `noiseDetail`.
- Sequential row index (0-based) in the pushed list: `textureDetile` = **45**,
  `textureDetileStrength` = **46** (rows 43/44/45 are detailMaps /
  buildingPBRWetGGX / noiseDetail).
- Surface: section index **0** (`id "Main"`, label "Overview",
  `MC_GENERAL`) for both menus — ImGui via `DrawMainPane` →
  `DrawRowsForTab("Main")`, native via `PT_SECTION` → `RowTabMatches(row,"Main")`
  with group header "Rendering features" and dynamic pagination
  (`desc + group headers + rows` counted against the 12-slot budget).
- No duplicate rows: each key appears exactly once in the registry; the
  All-Settings view also dedupes by key.

## 4. Expected next-run receipts (bounded; none per-frame)
1. `[Detile] cfg on=1 strength=0.65 eff=0.65` — from `refreshIni`, first
   apply and on every value change only (static last-value compare).
   With `legacyFaithful=1`: `on=0 strength=0.65 eff=0.00`.
2. Existing `[Config] resolved bp=... vp=... cf=... grade=...` unchanged.
3. `[Menu] defaults audit: <N> live rows, all have parser defaults`
   (N grows by 2).
4. `[NativeMenu] core init ... step overrides=15` (count bumped 14 → 15).
5. First open of Overview: `[NativeMenu] section name=Overview ...` and
   `[NativeMenu] section check id=Main rows=<+2> pages=...` (one more page
   if the section was already at a page boundary; pagination is dynamic).
6. One-time INI write: existing non-legacy `skygfx*.ini` gains
   `textureDetile=1` / `textureDetileStrength=0.65` (ADD_IF_MISSING +
   `iniDirty`); fresh INIs get the commented defaults block. Legacy INIs are
   not rewritten. No `[Config] unknown INI key` line for these two (read via
   `cfg.get`, which registers them as consumed).

## 5. Hardening checklist
- Bounds: 0/1 gate + 0..1 strength clamped at load, `refreshIni`,
  `saveConfigTo` and `ClampMenuRanges` (4 sites, one rule).
- NaN: rejected at parse by `readfloat`; additionally treated as 0 in
  `SkyDetileStrength` and `ClampMenuRanges`.
- Null config: `clampDetileConfig`/`SkyDetileStrength`/`ClampMenuRanges` all
  null-guard (`config` global already guarded in `ClampMenuRanges`).
- `legacyFaithful`: gate forced 0 in memory, `SkyDetileStrength` returns 0
  anyway; INI value never rewritten by the load path.
- Fresh INI layout: keys appended after the Q28/Q24/Q30/Q43 block, no
  reordering of existing keys.
- No row hidden unexpectedly: no `RowGate` bit matches these keys (all 24
  bits already assigned), `MenuCore_RowHiddenBySkinGate` is permissive, no
  restart-required/mode-owned key list match.
- Reset defaults present for both rows (see §2).

Note for follow-up (out of this lane's scope): `docs/INI Configuration.md`
does not yet list the two keys.

## Validation run
```
cmd /c <temp>/detile_zs.bat      # cl /Zs /W3 /arch:SSE2 /Zc:threadSafeInit- /FS
                                 # with the skygfx.vcxproj include/define set
=== src\core\menu_core.cpp      OK
=== src\core\menu_settings.cpp  OK
=== src\core\menu_rows.cpp      OK
=== src\core\menu_sections.cpp  OK
=== src\core\menu_native.cpp    OK
=== src\core\menu_native_bridge.cpp OK
=== src\core\debugmenu_ui.cpp   OK
=== src\core\main_config.cpp    OK
ALL_OK
```
Only pre-existing warnings: `C4005 '_CRT_SECURE_NO_WARNINGS' macro
redefinition` (skygfx.h vs command line) and `C4530` in `main_config.cpp`
(no `/EHsc` in the project). Not run: `tools/fast_build.py`, taskkill, game
writes, INI edits.

Fix type: feature (config + shared menu registry) | Duration: ~14 min |
Files: src/skygfx.h, src/core/main_config.cpp, src/core/menu_core.h,
src/core/menu_core.cpp, src/core/menu_settings.cpp, src/core/menu_sections.cpp,
docs/reports/texture-detile-setting.md
