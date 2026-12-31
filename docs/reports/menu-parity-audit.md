# Menu Parity Audit (native + ImGui)

Date (UTC): 2026-12-25
Lane scope (only): `src/core/menu_native.cpp`, `src/core/menu_native.h`, `src/core/menu_native_bridge.cpp`, `src/core/menu_core.h`, `src/core/menu_core.cpp`, `src/core/menu_sections.cpp`, `src/core/menu_settings.cpp`, `src/core/menu_rows.cpp`, `src/core/menu_internal.h`, `src/core/debugmenu_ui.cpp`, `src/core/menu_presets.cpp` (+ this report). No render/vehicle/postfx/radar/preset/main_config edits.

## Objective / budget
- Objective: static audit + fix parity between native in-game menu (end-user, Display → Advanced → ADVANCED SETTINGS row on screen 27) and ImGui overlay (dev/test, Ctrl+4) so all sections/rows are represented/reachable and no ImGui regression.
- Budget: read-only audit first, minimal in-scope fixes, one build (retries <=3 allowed for concurrent-lane transient locks), report.

## Live model (source of truth)
- Registry/rows: `BuildSettingRows()` in `src/core/menu_settings.cpp` (166 row macro registrations; 166 keys, 152 unique, 14 intentionally duplicated keys appearing in >1 context; duplicates are deduped by key in changed/coverage paths).
- Sections: `s_menuSections[]` in `src/core/menu_sections.cpp` — **30 sections**, no duplicate ids.
- Shared nav: `MenuNav` in `src/core/menu_core.cpp` — **7 categories / 30 sections**, every section in exactly one category, round-trip self-check enforced (`MenuNav_SelfCheck()`).

## Coverage table

| Area | Count / value | Evidence |
|---|---:|---|
| Sections (`s_menuSections`) | 30 (indices 0..29, incl. `RaceWorld` idx 29) | `menu_sections.cpp` static assert/count; duplicate-id scan = 0 |
| MenuNav categories | 7: DISPLAY(9), GRAPHICS(7), LIGHTING(3), WORLD(4), VEHICLES(1), CHARACTERS(2), SYSTEM(4) | `menu_core.cpp` `kMenuNavCats` |
| MenuNav section coverage | 30/30, missing none, dupes none | static parse; `MenuNav_SelfCheck()` at ImGui tab ensure |
| SYSTEM members | General(1), Advanced(27), Shields(28), RaceWorld(29) | `kMenuNavCats[SYSTEM]` |
| Registry row registrations | 166 macro calls; 166 keys (152 unique, 14 intentional dup keys) | `menu_settings.cpp` scan |
| ImGui tabs | 7 (mirror MenuNav categories 1:1) | `kImGuiTabCount == MENUNAV_CATEGORY_COUNT` assert |
| ImGui SYSTEM tools | 7: Presets, Custom configs, Reset defaults, Modified settings, Info, Diagnostics, System tools | `kImGuiTools[]` (`menu_sections.cpp`) |
| Native root categories | 7 (from MenuNav) + Back | `BuildRootItems()` uses `MenuNav_CategoryCount/Name` |
| Native SYSTEM tools | 7: Presets, Custom configs, Modified settings, Reset all settings, Save settings, Reload settings, Advanced editor | `AddSystemToolRows()` (`menu_native.cpp`) |
| Native page model | 12-slot budget (`kStyleSlotBudget==12`), 10 rows + More + Back pagination for sections/changed; category page = sections then tools (SYSTEM: 4 sections + 7 tools + Back = 12) | `menu_native.cpp` pagination/build |
| Native ADVANCED SETTINGS entry | screen 27 item 7 action opens native root (`stage2b` hooks=3 advRow=1) | `NativeMenu_Install()` / stage2b receipt |
| ImGui toggle hotkey | Ctrl+4 (`VK_CONTROL` + `'4'`) toggles `config->debugMenuOpen` | `src/core/main_scene.cpp:RenderScene_hook` (audited, not in scope) |
| Overlay fallback (dev/test) | Native tool "Advanced editor" (`IK_OPEN_OVERLAY`) sets `config->debugMenuOpen=1` | `menu_native.cpp` `IK_OPEN_OVERLAY` handler |

## Parity findings
- Sections: all 30 reachable in both menus (native category pages built from MenuNav; ImGui tabs/members from MenuNav). `RaceWorld` (idx 29) present in SYSTEM in both.
- Rows: both render from shared registry/bridge; section row builders skip out-of-bounds indices; changed list is key-deduped and bounded (512 cap).
- Skin gate (`ui_preset` hidden when `customSkinning==0`): enforced in ImGui row draw (`RowHiddenByUiSkinGate`, `menu_rows.cpp`) and in native section builders (`NativeMenu_RowHiddenBySkinKey`). Default INI `customSkinning=1 ui_preset="V"` means row visible by default.
- Ragdoll/Bullet removal: no `ragdoll`/`dismember`/`pedRagdoll` references in scoped menu files.
- Destructive actions: native Reset all/Reset section use press-twice confirm; ImGui reset uses modal confirm.
- No duplicate section ids; no dead tool IDs (all native IK_* tool cases handled; all ImGui tool panes have draw fns).

## Defects fixed (in scope)
1. **Stale simplified receipt count (native)** — `menu_native.cpp`: `[NativeMenu] simplified categories=7 sections=29 tools=7` was hardcoded stale after RaceWorld (30 sections). Changed to dynamic counts from live model: `categories=%d sections=%d tools=7` via `MenuNav_CategoryCount(), NativeBridge_SectionCount()` (keeps key tokens for grep).
2. **Stale SYSTEM-tools comment (native)** — `menu_native.cpp`: comment said "3 sections + 7 tools + Back = 11 <= 12"; updated to "4 sections + 7 tools + Back = 12 = 12-slot budget" to match actual SYSTEM membership (4 sections incl. RaceWorld).
3. **Skin-gate parity gap in native Modified list** — `menu_native.cpp` `BuildChangedItems`: added `NativeMenu_RowHiddenBySkinKey(key)` skip so `ui_preset` is hidden when `customSkinning==0`, matching ImGui/section behavior.
4. **Skin-gate parity gap in ImGui INI keys inventory** — `menu_sections.cpp` `DrawReferenceTab`: added same `ui_preset` hide when `customSkinning==0` (All Settings already gated via `DrawRowsFrom`; INI keys pane was not).

## Not changed / verified only
- Ctrl+4 toggle lives in `src/core/main_scene.cpp` (out of scope) and is intact (`GetAsyncKeyState(VK_CONTROL)+'4'` toggles `debugMenuOpen`).
- ADVANCED SETTINGS row on SA Display screen 27 is installed by stage2b and opens native root; "Advanced editor" tool opens ImGui overlay (fallback) — matches requested separation.
- `stage2b installed ... sections=%d` already dynamic (`NativeBridge_SectionCount()`); no change needed.
- No ragdoll rows/keys in scoped menu files.
- Preset table `Maximum (Default)` is in `src/core/presets_table.cpp` (out of scope) — not modified; menu-side preset lists/rows not desynced by this lane.

## Validation
- `tasklist | grep gta_sa`: `gta_sa.exe` running (PID 9384, ~350 MB) before build.
- Build (retries <=3; concurrent lanes active): attempts 1-2 failed with unrelated out-of-scope compile error `src/render/shadowContract.cpp(2744,16): error C2086: 'LegacySyncLeg post[16]': redefinition` (not in menu scope; other lane). Attempt 3 succeeded.
- Build 3 (final): exit 0. `python tools/fast_build.py --fastest` summary: Shader Compilation 0.32s, MSBuild 2.54s, Deploy 0.11s (total 3.01s). Output/ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,735,104 bytes, mtime 2026-12-25 23:14 local).
- ASI string grep (requested): found `[NativeMenu] stage2b installed hooks=3 advRow=1 ... sections=%d` (dynamic), `[NativeMenu] simplified categories=%d sections=%d tools=7` (fixed), `[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1 ui_preset=%s customSkinning=%d`; `Advanced editor` present; literal `Ctrl+4`/`Open overlay` strings not embedded (Ctrl+4 is code-level hotkey in main_scene.cpp, verified).

## What to test next (manual)
1. In-game Display → Advanced → ADVANCED SETTINGS (screen 27, item 7): opens **native** SkyGFX+ root (7 categories), not ImGui overlay.
2. Native SYSTEM category: shows 4 sections (PC Quality-of-Life, Advanced, Shields, Race & World) + 7 tools (Presets, Custom configs, Modified settings, Reset all settings, Save settings, Reload settings, Advanced editor) + Back; no missing/blank page.
3. Native "Advanced editor" tool opens ImGui overlay (dev fallback). Ctrl+4 toggles ImGui overlay open/close.
4. ImGui overlay: 7 tabs render (DISPLAY/GRAPHICS/LIGHTING/WORLD/VEHICLES/CHARACTERS/SYSTEM); SYSTEM shows Race & World section and 7 tool panes; all sections/rows selectable.
5. `ui_preset` row visible when `customSkinning=1`; hidden in both menus (and ImGui INI keys inventory) when `customSkinning=0`.
6. Confirm no ragdoll rows; Modified settings/reset/save/reload flows work; destructive actions keep press-twice/modal confirm.
7. Check `skygfx_dbg.log` for `[NativeMenu] stage2b installed ... sections=30`, `[NativeMenu] simplified categories=7 sections=30 tools=7`, `[ImGuiMenu] style spec=style-v1 ...`.
