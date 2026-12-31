# menu-simplify M1 — ONE shared navigation model (MenuNav)

Date: 2026-12-25 (UTC) | Lane: fixer | Scope: src/core/menu_core.h, src/core/menu_core.cpp, src/core/menu_sections.cpp

## Quiet-window check
- mtimes before edit: menu_core.h 16:42:59Z, menu_core.cpp 18:05:34Z, menu_sections.cpp 18:06:32Z, menu_internal.h 17:40:29Z; now 19:21Z — no concurrent edits.
- No changes to menu_native.*, debugmenu_ui.cpp, menu_internal.h, or vcxproj.

## Changes

### src/core/menu_core.h
- Added `MENUNAV_CATEGORY_COUNT=7`, `MENUNAV_SECTION_COUNT=29`, `MENUNAV_MAX_MEMBERS=16`.
- Declared pure, bounds-checked, ImGui/log/SEH/heap-free `MenuNav_*` API:
  `MenuNav_CategoryCount`, `MenuNav_CategoryName`, `MenuNav_CategorySectionCount`,
  `MenuNav_CategorySectionIndex`, `MenuNav_FindCategoryOfSection`, `MenuNav_SelfCheck`.

### src/core/menu_core.cpp
- Added `kMenuNavCats[7]` — the single source of truth for the 7 canonical categories over `s_menuSections[]` indices:
  - DISPLAY {0,2,3,4,5,6,10,11,12} (9)
  - GRAPHICS {7,8,9,15,16,17,13} (7)
  - LIGHTING {23,24,26} (3)
  - WORLD {18,19,20,22} (4)
  - VEHICLES {21} (1)
  - CHARACTERS {25,14} (2)
  - SYSTEM {1,27,28} (3)
- Implemented all six API functions; every function clamps/validates indices (invalid -> NULL / 0 / -1).
- `MenuNav_SelfCheck`: verifies non-empty category names, count in 1..16, every section 0..28 present in range, covered exactly once (no dup/gap), and FindCategoryOfSection round-trip.

### src/core/menu_sections.cpp
- Removed duplicate `kTabMembersDisplay/Graphics/Lighting/World/Vehicles/Characters/System` and `kImGuiTabMap`.
- `kImGuiTabCount = MENUNAV_CATEGORY_COUNT` (7); `kImGuiTabMaxMembers = MENUNAV_MAX_MEMBERS` (16), with static_asserts.
- `ImGuiMenu_TabCount` returns 7; `ImGuiMenu_TabName(tab)` returns `MenuNav_CategoryName(tab)` (same uppercase names, "" on invalid).
- `ImGuiTab_MemberCount` / `ImGuiTab_MemberAt` derive section members via `MenuNav_CategorySectionCount/Index` -> `s_menuSections[si].id` (bounds-checked against `kSectionCount`). The SYSTEM tab appends `kImGuiTools[]` ids in the existing order (Presets, Custom configs, Reset defaults, Modified settings, Info, Diagnostics, System tools), total 3+7=10 <= 16. `ImGuiTab_ApplyMember`/`FindSection`/`IsToolId` behavior unchanged.
- Hardening: one-time `MenuNav_SelfCheck()` in `ImGuiTab_EnsureState`, throttled `dbglog` on failure. All returns from `MenuNav` validated before array indexing.

## Validation
- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` -> `INFO: No tasks are running which match the specified criteria.` (game not running; no lock).
- `python tools/fast_build.py --fastest` -> exit 0, 15.42s (shaders 96 up-to-date; MSBuild incremental 14.97s; deployed).
  - ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi`, 3,206,656 bytes, mtime 2026-12-25 19:22:08 UTC.
- `grep -a MenuNav E:/games/gtasa_skygfx_plus/skygfx.asi` -> present (1 matching line); 22 `MenuNav_` references across the 3 edited files.
- Skips: none.

## Behavior
- No ImGui navigation behavior change: same 7 tabs, same names (uppercase), same member order per tab, SYSTEM tools appended after its 3 sections. One source of truth (`MenuNav`) now drives tab names and section membership.

Fix type: menu-refactor | Duration: 2026-12-25 19:21-19:22 UTC | Files: src/core/menu_core.h, src/core/menu_core.cpp, src/core/menu_sections.cpp, docs/reports/menu-simplify-M1-nav.md
