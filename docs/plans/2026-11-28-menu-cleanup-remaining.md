# Menu Cleanup — Remaining Plan (2026-11-28)

## DONE (committed + pushed)
1. **20df50b** Phase 3: nav taxonomy — 2 categories (GENERAL/GRAPHICS), Advanced pane, dead DrawModesSection removed.
2. **28ffa7c** Phase 4: footer consolidation — Config dropdown + Save/Load, removed Copy settings as INI.

## REMAINING (execution order)

### Phase 5: Row re-homing (G() tab-ids in debugmenu_ui.cpp)
Main catch-all groups → domain sections:
- `G("Main","Lighting & ambient")` → `G("Lighting & Sky","Lighting & ambient")`
- `G("Main","Sun & lens")` → `G("Lighting & Sky","Sun & lens")`
- `G("Main","Weather & timecycle")` → `G("Lighting & Sky","Weather & timecycle")`
- `G("Main","Grass")` → `G("Vegetation","Grass")`
- `G("Main","Dual-pass detail")` → domain sections (dualPass* fields)
- `G("Main","PS2 modulate detail")` → domain sections
- `G("Main","Normal mapping detail")` + `G("Main","Normal buffer detail")` → `G("Advanced","Textures & Noise")`
- `G("Utility","Utility noise texture")` → `G("Advanced","Textures & Noise")`
- `G("Utility","Hotkeys")` + `G("Utility","Startup-only keys...")` + `G("Utility","Read by readIniFile...")` → `G("Advanced","Hotkeys & Startup")`
- `G("Diagnostics","Debug switches")` → `G("Advanced","Diagnostics")`
- `G("Profiler",...)` → `G("Advanced","Profiler")`

### Phase 6: ImGui dead-code purge
- Remove mode badges: `ModeManager_IsOwnedKey/GetOwnedValue/GetAlias/GetOwnedCount` (~:2095, :2570-2589).
- ivMode `ModeManager_SetMode` path (:584-605) → plain bool toggle.
- `CopySettingsAsIni()` function if unreachable after footer change.
- `presetNames/presetConfigs/GamePreset/PresetConfig` if preset rewrite replaces them.
- Dedup tooltip strings.

### Phase 7: Presets rewrite (src/core/presets.{h,cpp})
- Curated presets (Vanilla/PS2 Legacy/Xbox Legacy/GTA IV/Modern) writing legacy keys directly.
- Custom user presets saved to separate file.
- One UI spot (Overview section).
- skygfx.h enum trim (GamePreset :273-335).

### Phase 8: Mode-system removal
- Delete `src/core/modeManager.cpp` + `modeManager.h`.
- Remove `[Modes] active=` parse from config.cpp (:205-240).
- Remove `modeOwnsPipes()` clause from `derivePipelineFromPipes` (main.cpp:738-745).
- Remove `modeIniAlias`/`s_activeModeIni`/`s_activeModeIniSeen` from main.cpp + config.cpp.
- Remove `ModeManager_*` calls from debugmenu_ui.cpp, presets.cpp, postfx_colourfilter.cpp.
- Remove `MV_I/MV_F/MV_B` rows from modeManager.cpp (whole file deleted).

### Phase 9: Verify + commit
- Row-count parity (All Settings + INI Keys prove no row dropped).
- Section-id == rows' tab ids.
- Build green, receipt tokens byte-stable.
- Reset section works per section.
- Preset + footer save/load round-trip.
- `[Mode]`/modeManager gone from binary.

## Standing
LIVE root `E:\dev(dave)\skygfx_plus_expIV`. Deploy `E:\games\gtasa_skygfx_plus`. Build `python tools/fast_build.py --fastest`. `git add -f build/skygfx.vcxproj` required. HARD RULE named vars/no raw addresses. NEVER-REVERT wave records + effects-menu-overhaul §0. Never commit n1/qc/7z/tabshell-cloudstore/_backup/ FAILURES.md. Goal Sept-23 parity zero glitches.
