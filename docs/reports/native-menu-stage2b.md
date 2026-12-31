# Native menu Stage 2b implementation

Date (UTC): 2026-12-25
Scope: full registry-driven native page tree (ROOT -> category -> section pages) using the same settings registry/onEdit/persist contract as ImGui. No D3D9 hook.

## What changed

- `src/core/menu_native.cpp`: replaced bounded 2-page subset with registry-driven page model.
- `src/core/menu_native_bridge.cpp` (new): tiny C-linkage bridge over `menu_internal.h` registry helpers (avoids pulling ImGui/menu_internal headers into `menu_native.cpp` while keeping one source of truth).
- `build/skygfx.vcxproj`: added `menu_native_bridge.cpp` compile item.
- `src/core/menu_native.h`: unchanged.

## Page/section structure wired

- Entry: ADVANCED display screen 27 row 7 (`SkyGFX+`, action 101) opens native root via existing slot-4 page-swap host (`0x8CE390`, 0xE2 backup/restore).
- ROOT page: category index + Save INI + Open overlay (full) + Back.
- Categories (all 28 `s_menuSections[]` covered):
  - Main (1): Main
  - General (1): General
  - PostFX (16): SMAA, SSAO, DOF, Bloom, Motion blur, God rays, Sun shafts, Height fog, Tonemap, Film grain, Colour filter, GTA IV, SSS, Radiosity, Pipe chain, VCS trails
  - Water & World (4): Water, Clouds, Buildings, Vegetation
  - Vehicle & Peds (2): Vehicle, Peds
  - Lighting & Shadows (3): Lighting, Lighting & Sky, Shadows
  - Advanced (1): Advanced
- Category pages list section pages (paginated with More > when needed).
- Section pages are built at runtime from `GetSettingRows()` filtered by section tab id (`s_menuSections[i].id`), preserving registry order. Pagination: 10/11 rows per page + `More >` + `Back` (12-slot limit respected, trailing zero terminators preserved by builder).
- Back/ESC semantics unchanged: SwitchToNewScreen(-2) hook pops stacked page or restores slot 4 and returns to ADV screen 27 row 7.

## Row types wired natively

- `RK_BOOL` (int bool): L/R or Accept toggles.
- `RK_BOOL8`: L/R or Accept toggles.
- `RK_ENUM`: L/R cycles prev/next with wrap; Accept cycles next.
- `RK_INT`: L/R steps (heuristic/key-specific step), clamped to row lo/hi.
- `RK_FLOAT`: L/R steps (heuristic/key-specific step), clamped to row lo/hi.
- `RK_MASK`: L/R or Accept toggles bit via `IvGradeMaskSet()` bridge (same mask helper as ImGui).
- `RK_NOISEQ`: L/R or Accept cycles via `menuGet/SetNoiseQuality()` bridge.

Read-only/grey rows (`RK_STATIC`, `RK_STATICB`, `RK_STATICF`, `RK_NONE`, `RK_INIINT`, or `RowIsGrey()`): displayed with `[RO]` value marker; Accept opens ImGui overlay fallback (no unsafe edit).

## Source-of-truth / seam contract

- Registry source: `GetSettingRows()` + `s_menuSections[]/kSectionCount` (read-only via bridge). No parallel field table.
- Value display: `RowValueStr()` bridge (same formatter as ImGui).
- Edit apply: mutate live config field pointed by row, then `FinishRowEdit(row,true)` bridge (runs row `onEdit` and `resetValues()` as ImGui does).
- Special row hooks therefore flow through existing row onEdit callbacks where present (e.g. pipeline/menu preset hooks, GTA5 mode, reflection/radiosity/IV/water preset sync, env map size/MSAA snap, treeFx, vanilla mode, profiler/diag level, colour-filter intent, etc.) because they are attached to registry rows.
- Persistence per edit/save action: `IniPathForSlot(currentConfig,p) + saveConfigTo(p) + MenuWriteMissingIniKeys(p)` (never `saveConfig()`, never `CMenuManager::SaveSettings()`).
- Live config pointer resolved per access (`GetSettingRows()`/row ptrs).

## Hooks (unchanged, still byte-verified)

| Hook | Site VA | Bytes verified | Method |
|---|---:|---|---|
| DrawStandardMenus call-site wrap | `0x57BA58` | `E8 43 DA FF FF` -> target `0x5794A0` | rel32 call-site wrap; original called when not on active page |
| ProcessMenuOptions intercept | `0x576FE0` | `8B 44 24 0C 53` | 5-byte trampoline + `E9` detour |
| SwitchToNewScreen intercept | `0x573680` | `56 8B F1 8A 86 5D 01 00 00` | 9-byte trampoline + `E9` detour, GO_BACK pop/restore |

## Overlay fallbacks / residual limits

- Accept on numeric (`RK_INT`/`RK_FLOAT`) opens ImGui overlay for precise entry (L/R still edits natively). This keeps values reachable/editable without adding a native text/slider capture UI.
- Read-only/grey rows open overlay on Accept (display is native).
- ImGui-only custom panes are not reproduced natively: INI Keys reference list, All Settings coverage inventory, live diagnostics/profiler/frame history/bind snapshots, noise preview/regenerate button, section reset-confirm modal, filter/search UI. Rows for those sections remain natively browsable where they exist in registry; full inventory/diagnostics remain available via overlay.
- KeySwitch/KeyReload are editable as int rows natively (step) and formatted by `RowValueStr`; no dedicated hex-capture widget.
- Preset action buttons/combos from ImGui top panes are not separately duplicated as custom native actions except through registry rows that carry those controls/onEdits; full preset UX remains available in overlay.
- No runtime/game test performed in this environment.

## Validation

- `tasklist | findstr /i gta_sa`: no `gta_sa.exe` running before edits/builds.
- `python tools/fast_build.py --fastest`: PASS.
  - Shaders: `0 compiled, 96 up-to-date, 0 failed`.
  - MSBuild Release|Win32 incremental: success.
  - Output/Deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,970,112 bytes).

## Files

- `src/core/menu_native.cpp` (updated)
- `src/core/menu_native_bridge.cpp` (new)
- `build/skygfx.vcxproj` (added bridge compile item)
- `src/core/menu_native.h` (unchanged)
- `docs/reports/native-menu-stage2b.md` (this report)

Fix type: ui-native | Duration: 2026-12-25T14:48:29Z-2026-12-25T14:55:06Z | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, build/skygfx.vcxproj, src/core/menu_native.h, docs/reports/native-menu-stage2b.md
