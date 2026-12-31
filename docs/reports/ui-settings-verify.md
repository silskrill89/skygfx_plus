# UI Settings / Accommodations — wiring & parity verification

Lane: Mini-Team B · quiet-window check (static code verification + fresh-run log/INI receipts;
no build, no game launch, no menu interaction).

Run under test: 02:14:04–02:15:39, `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`,
fresh INI `E:\games\gtasa_skygfx_plus\skygfx.ini` (8,479 B).

## Result: PASS with 3 in-scope label/comment fixes + 1 out-of-scope finding

### Section & row wiring — OK

| Check | Evidence |
|---|---|
| Section index 30 = `UISettings`, `MENUNAV_SECTION_COUNT` 31 | `menu_sections.cpp:190-193`, `menu_core.h:178` |
| Section in DISPLAY tab (native + ImGui share `kMenuNavCats`) | `menu_core.cpp:670` `{ "DISPLAY", 10, { 0, 30, … } }` |
| Rows bound to tab `UISettings`, groups `UI style` / `Accommodations` | `menu_settings.cpp:1361-1380` |
| Row keys ↔ INI keys ↔ Config fields | `ui_preset`, `customSkinning`, `ui_radar_square/overlay/compass` → `config->uiRadarSquare/Overlay/Compass` |
| Section pane (ImGui) draws rows via `DrawRowsForTab(s.id)` | `menu_sections.cpp:497` |
| Native `PT_SECTION` page filters rows by `RowTabMatches(row, sid)` | `menu_native.cpp:2262-2289` |
| No master switch (`sw = -1`) → no OFF gate on the section | `menu_sections.cpp:193` |
| No row gates (`MenuCore_RowGatesFor` has no radar/ui keys) → nothing dimmed | `menu_core.cpp:211-345` |
| Nav self-check / bounds | no `MenuNav self-check FAILED` in run; `sections=31` receipts (log 103, 110) |

### Config read / save / default / clamp — OK (`main_config.cpp`, verify-only)

- Read: `ui_radar_*` default `-1` (log 2505-2507), clamp `-1..1` (213-215), fresh-install `-1` (1145-1147).
- Save: always written on save (3697-3699); `ADD_IF_MISSING` on first run (2973-2975); documented keys present in INI (lines 312-315, values `-1`).
- Menu reset defaults: `kKeyDefaults` has `-1.0f` for all three radar keys + `0.0f` for `ui_preset` (SA) — `menu_core.cpp:36-39`. Reset → `RowStoreNumeric` → `FinishRowEdit` → `UiPresetRowEdit` (writes canonical `"SA"`/`"V"`). Default SA + `legacyFaithful` untouched by this lane.

### Visibility gates — OK (nothing hides the Accommodations rows)

- `MenuCore_RowHiddenBySkinGate()` is **permissive** (returns false for every key) — `menu_core.cpp:391-396`. Accommodations rows and `ui_preset` are visible with `customSkinning=0/1` and with either V/SA preset in both menus (shared predicate: `RowHiddenByUiSkinGate` ImGui, `NativeMenu_RowHiddenBySkinKey` native).
- No V-only / legacy gate on these rows; `legacyFaithful` only affects `radar_hooks.cpp` behaviour (other lane).
- ImGui `DISPLAY` tab lists section 30 as member 1; native DISPLAY category page = 10 sections + Back = 11 items ≤ 12-slot budget (`AddItem` cap 12, `menu_native.cpp:1736`) — no truncation.

### Native ↔ ImGui parity — OK

| Aspect | Native | ImGui |
|---|---|---|
| Rows/labels | same `SettingRow` registry via `NativeBridge_Row*` | same registry via `GetSettingRows()` |
| Enum display | `MenuCore_FormatNative` → name only (`Auto`/`Off`/`Square`) | `MenuCore_FormatImGui` → `Auto (-1)` (house style for all enums) |
| Enum edit | L/R step with wrap over `base + idx`, `base = -1` handled (`menu_native.cpp:2472-2487`) | combo `i = v - base`, writes `base + k` (`menu_rows.cpp:101-117`) |
| `ui_preset` proxy sync | `NativeBridge_RowSyncChoice` → `UiPresetSyncFromConfig` | `GetSettingRows()` calls it every build (`menu_settings.cpp:1452`) |
| Reset | `BridgeSectionWalk` → `ResetRowToDefault` | `Reset section` modal → same |
| Widget ID collision (`ui_preset` also mirrored in Main ▸ Effects) | n/a (per-section pages) | `##ini_<key>_<grp>` differs per group |
| Branding | section/rows carry no mod branding; style receipt `debrand=1` (`debugmenu_ui.cpp:1450`) | same |

### Receipts (bounded) — observed / not observed

Observed (run 02:14:04–02:15:39):
- `[NativeMenu] stage2b installed … sections=31` (log 103), `[NativeMenu] simplified categories=7 sections=31` (110) — init, one-shot.
- `[UISkin] radar cfg square=-1 overlay=-1 compass=-1` (766); `radar draw / accom overlay=off compass=off` (2809-2812) — throttled/one-shot, stable over ~95 s.

Not observed: the menus were never opened in this run (no `[NativeMenu] page open`, no `[ImGuiMenu] style …` line), so section-page receipts (`[NativeMenu] section name=UI Settings …`), the one-shot `[ImGuiMenu] style … sections=31` and the `[Menu] defaults audit` line are unverified at runtime — they are code-verified only (throttled/one-shot: `dbglog_throttle("NativeMenu.section")` + `s_sectionChecked[64]`, `dbglog_first("ImGuiMenu_style_once")`).

### Performance/UI heavy-postfx toggles (verify-existing only)

All master switches present as rows: SSAO, SMAA, FXAA3, god rays, height fog, motion blur, radiosity (2), colour filter, IV grade, film grain, SSS + post-blur, VCS trails, pipe chain/SSR, water parallax, bloom (`menu_settings.cpp:979`), DOF (`:991`), frame-adaptive exposure (`:717`), chromatic aberration (`:699`). No missing toggle found among existing config keys.

## Fixes applied (in scope)

1. `src/core/menu_settings.cpp` — `customSkinning` row note claimed "Show or hide the UI look option in menus", but the shared gate is permissive, so the toggle has no visibility effect. Note now states the actual behaviour (stored/clamped/saved for INI parity + receipts). Label kept short.
2. `src/core/menu_rows.cpp` — stale comment above `RowHiddenByUiSkinGate` said the row is hidden when `customSkinning==0`; updated to document the permissive gate and the single-predicate contract.
3. `src/core/debugmenu_ui.cpp` — same stale "hidden unless customSkinning" comment on the Modified-settings skip; updated.

## Findings outside write scope (for orchestrator)

- **`customSkinning` has no `kKeyDefaults` entry** (`menu_core.cpp` table — not in this lane's write scope). Consequences: (a) first `[Menu] defaults audit` will report `missing kKeyDefaults: customSkinning`; (b) the row always counts as "changed" in Modified settings (`RowIsChanged` returns true when no default, `menu_rows.cpp:568`); (c) Reset section / reset-all silently skip it (`debugmenu_ui.cpp:1096`, `menu_native_bridge.cpp:605`); (d) right-click shows "No parser default for this key". Fix = add `{ "customSkinning", 0.0f }` to `kKeyDefaults` in `menu_core.cpp` (single source of truth; a fallback in `RowDefaultValue` would mask the audit).
- **Stale header comments** claiming the gate hides `ui_preset`: `menu_core.h:143`, `menu_internal.h:215` (behaviour is permissive). Out of scope here.
- Duplicate `ui_preset` row in `Main ▸ Effects` (`menu_settings.cpp:155`) is a pre-existing mirror of the same key; harmless (same ptr, per-section pages) but it is not an effect — candidate for removal by the owner of that block.
- Row label `North marker` (compass) matches the `[UISkin] radar compass` hook; section description mentions "compass options". Kept as-is (crisp, unambiguous).

## Skips

- No build: `fast_build.py` forbidden by lane spec — edits are comments + one string literal, compile unverified.
- No in-game/menu visual check: quiet window; minimap absence at 02:15:31 belongs to the radar-hook lane.
- `radar_hooks.cpp`, `skygfx.h`, `main_config.cpp`, `menu_core.*` untouched.

Fix type: UI+verify | Duration: 2026-12-26 02:24–02:34 UTC | Files: src/core/menu_settings.cpp, src/core/menu_rows.cpp, src/core/debugmenu_ui.cpp, docs/reports/ui-settings-verify.md
