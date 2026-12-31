# UI skin INI keys (IV-layer baseline, config lane)

Status: config wiring landed in `src/skygfx.h` + `src/core/main_config.cpp` (2026-12-25). No menu changes in this lane.

## Keys (`[SkyGfx]`)

| Key | Type | Default | Meaning |
|---|---|---:|---|
| `customSkinning` | int (0/1) | `0` | Gates visibility of the UI look/skin option. `0` = hidden/off (today). `1` = UI look/skin option becomes visible (menu lane consumes this). |
| `ui_preset` | string | `"SA"` | Selected UI look preset name. Written quoted (`ui_preset = "SA"`). |

## `ui_preset` normalization (read)

- Strips surrounding ASCII whitespace and surrounding quotes (`"` or `'`).
- Case-insensitive; internal spaces/`_`/`-` ignored for matching.
- Maps to canonical `"V"`: `V`, `GTAV`, `GTA V`, `GTA5`, `GTA5V`, `GTAVI`.
- Maps to canonical `"SA"`: empty, `SA`, `SAN ANDREAS`, `SANANDREAS`, `CLASSIC`, `GTASA`.
- Unknown non-empty value: fallback to `"SA"` with a one-shot receipt (`[UISkin] unknown ui_preset value '...' -> fallback SA`). Safe default; no UB.

## Lifecycle

- **Read**: `readIniFile` reads `customSkinning` + `ui_preset` (fallback key `uiPreset`) from `[SkyGfx]`; clamps/normalizes.
- **refreshIni**: re-clamps `customSkinning` to 0/1 and normalizes `uiPreset` after every reload/setConfig.
- **legacyFaithful**: forces `customSkinning=0`, `uiPreset="SA"` in memory (INI not rewritten).
- **Fresh INI**: writes both keys with defaults.
- **ADD_IF_MISSING**: adds defaults only when absent (never overwrites existing keys).
- **saveConfigTo**: persists normalized values (`ui_preset` quoted).

## Receipt

One-shot at load (refreshIni, `dbglog_first("UISkin")`):

```
[UISkin] customSkinning=%d ui_preset="%s"
```

Expected for the preseeded live test INI (`E:\games\gtasa_skygfx_plus\skygfx.ini`, backed up as `skygfx.ini.bak_uilook_20261225`, appended `customSkinning = 1` / `ui_preset = "V"`): `customSkinning=1 ui_preset="V"`.

## Notes

- No heap; bounded copies (`strncpy` + explicit NUL, `snprintf` bounded).
- Fields appended at end of `Config` (`customSkinning`, `uiPreset[16]`) so existing offsets/static asserts unchanged.
- Menu consumption (show option only when `customSkinning==1`, apply preset by `uiPreset`) is owned by the menu_native lane.
