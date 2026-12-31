# UI radar square accommodations (V4)

## Objective
- When the left-side minimap is square, do not draw the vanilla circle/oval ring overlay (or N compass) on top; keep the square map + blips/icons with regular SA radar coverage/range and marker alignment.
- Expose as user-adjustable UI settings under Display settings (UI Settings + Accommodations), with INI config read/save/fresh defaults, native menu + ImGui parity, and bounded receipts.

## Files changed (scope only)
- `src/core/radar_hooks.cpp`
- `src/core/menu_core.h`
- `src/core/menu_core.cpp`
- `src/core/menu_sections.cpp`
- `src/core/menu_rows.cpp` (no functional row changes needed; skin-gate kept as shared predicate)
- `src/core/menu_settings.cpp`
- `src/core/debugmenu_ui.cpp` (no code change required; ImGui picks up nav/sections automatically)
- `src/skygfx.h`
- `src/core/main_config.cpp`
- `docs/reports/ui-radar-square-accommodations.md` (this report)

## Radar behavior / hook changes (`src/core/radar_hooks.cpp`)

### Existing hooks (kept, behavior generalized)
- `CRadar::DrawRadarMask` @ `0x585700` (6-byte detour, prologue `55 8B EC 83 E4 F8`, verified fail-closed). Skips vanilla circular depth mask when square mode is active (was V-preset-only gate; now config-driven). Trampoline: stolen 6 bytes + rel jump back to `0x585706`.
- `CRadar::DrawMap` @ `0x586B00` (8-byte detour, prologue `83 EC 34 E8 68 CB FF FF`, verified fail-closed). Re-issues `CRadar::DrawRadarMap` (`0x586880`) for interiors when square mode is active. Relocated call in trampoline (rebased rel32).

### New hooks (overlay/compass suppression, independent, fail-closed)
- `CRadar::DrawRadarSprite` @ `0x585FF0` (5-byte detour). Prologue verified: `A0 A1 67 BA 00` (`mov al,[0xBA67A1]`). Resume `0x585FF5`. Hook suppresses `spriteId==RADAR_SPRITE_NORTH (4)` only when square mode is active + compass is disabled + HUD context is safe (`m_bDrawingMap==0`). Original trampoline called otherwise.
- `CSprite2d::Draw(const CRect&, CRGBA const&, CRGBA const&, CRGBA const&, CRGBA const&)` @ `0x728350` (5-byte detour, thiscall). Prologue verified: `8B 44 24 08 56` (`mov eax,[esp+8]; push esi`). Resume `0x728355`. Suppresses only when `this == CHud::Sprites[SPRITE_RADAR_DISC]` (`0xBAB1FC + 3*4 = 0xBAB208`) or `this == CHud::Sprites[SPRITE_RADAR_RING_PLANE]` (`0xBAB20C`) and square mode active + oval overlay disabled + HUD context safe. All other sprites pass through unchanged.
- `CRadar::DrawRotatingRadarSprite` @ `0x581770` (8-byte detour). Prologue verified: `51 6A 00 8D 54 24 3C 52` (`push ecx; push 0; lea edx,[esp+0x3C]; push edx`). Resume `0x581778`. Suppresses only plane ring sprite (`0xBAB20C`) when square mode active + overlay disabled + HUD context safe.

### Fail-closed / safety
- Every hook verifies prologue bytes with `VerifySiteBytes` before patching; mismatch => skip install, vanilla untouched, receipt logged (`reason=prologue_mismatch`).
- Trampoline alloc/write failures skip that hook only (independent installs).
- Hook handlers are SEH-guarded; on exception they fall back to original trampoline where safe.
- No per-frame heap/log spam: change-only receipts (`g_radarSquareModeLast`, `g_radarOverlayLast`, `g_radarCompassLast`).
- No radar range/coverage logic altered; blips still use vanilla radar transform/draw path (markers remain aligned to square/crop).

### Runtime decision logic
- `RadarSquareWanted()`: `ui_radar_square==1` => square; `==0` => vanilla; auto (`-1`) => `ui_preset=="V" && !legacyFaithful`.
- `RadarOverlayWanted(square)`: vanilla (not square) => on. Square => `ui_radar_overlay` (1 on / 0 off / auto off = clear map).
- `RadarCompassWanted(square, overlayWanted)`: vanilla => on. Square => `ui_radar_compass` (1 on / 0 off / auto follows overlay).
- Default for V square preset (auto): square ON, overlay OFF, compass OFF (clear square map). Default SA unchanged.

## Config (`src/skygfx.h`, `src/core/main_config.cpp`)

### New fields (appended at end of `Config`, offsets preserved)
- `int uiRadarSquare;`  default `-1` (auto)
- `int uiRadarOverlay;` default `-1` (auto)
- `int uiRadarCompass;` default `-1` (auto)

### INI keys (`[SkyGfx]`)
- `ui_radar_square`  = `-1` auto / `0` off (vanilla circle) / `1` square
- `ui_radar_overlay` = `-1` auto / `0` off / `1` on (oval/ring overlay)
- `ui_radar_compass` = `-1` auto / `0` off / `1` on (north marker)

### Read/save/defaults/clamps
- Read: `readint(..., -1)` + `clampUiRadarConfig()` (clamps each to `[-1,1]`).
- Save: written to `[SkyGfx]` as ints.
- Fresh-INI defaults: written as `-1` with comments.
- `ADD_IF_MISSING`: adds all three keys as `-1`.
- Legacy-faithful override: forces all three to `-1` (auto resolves to vanilla when not V/legacy).
- Refresh receipt (once): `[UISkin] radar cfg square=%d overlay=%d compass=%d`.

## Menu / UI integration

### New section (Display category, index 30; existing indices stable)
- `src/core/menu_sections.cpp`: added `UISettings` / "UI Settings" (MC_GRAPHICS section record; appended index 30).
- `src/core/menu_core.h`: `MENUNAV_SECTION_COUNT` 30 -> 31.
- `src/core/menu_core.cpp`: nav model updated (DISPLAY count 9->10, includes section 30). Comment updated.

### Rows (`src/core/menu_settings.cpp`, tab `UISettings`)
- Group "UI style":
  - `ui_preset` ("UI look") — existing SA/V preset selector (existing handler `UiPresetRowEdit`).
  - `customSkinning` ("Show UI look option") — existing config bit.
- Group "Accommodations":
  - `ui_radar_square` ("Square map") — Auto/Off/Square.
  - `ui_radar_overlay` ("Oval overlay") — Auto/Off/On.
  - `ui_radar_compass` ("North marker") — Auto/Off/On.

### Accessibility / parity
- Native menu: section is in MenuNav DISPLAY category, so it appears in the native Display/UI navigation flow (slot-4 page system renders registered sections by nav model).
- ImGui: tab/view is derived from MenuNav (`ImGuiTab_*` uses `MenuNav_Category*`), so "UI Settings" appears under DISPLAY automatically.
- `MenuCore_RowHiddenBySkinGate` made permissive (returns false) so `ui_preset` is accessible in UI Settings regardless of `customSkinning` (fixes hidden-when-off gate that would block the requested UI Settings access). Native gate uses same core predicate.
- No mod-branding strings added to drawn UI labels.

### Reset/default metadata
- `menu_core.cpp` defaults table includes `ui_radar_square/overlay/compass = -1`.

## Receipts expected on next run
- Existing: `[UISkin] radar hook installed addr=0x585700 ...`, `[UISkin] drawmap hook installed addr=0x586B00 ...`
- New hook install: `[UISkin] radar overlay hook installed addr=0x728350 len=5 ...`
- New hook install: `[UISkin] radar ring-plane hook installed addr=0x581770 len=8 ...`
- New hook install: `[UISkin] radar compass hook installed addr=0x585FF0 len=5 ...`
- Config (once): `[UISkin] radar cfg square=%d overlay=%d compass=%d`
- Mode change (bounded): `[UISkin] radar draw mode=square|vanilla src=mask ...` and `[UISkin] radar accom overlay=off|on compass=off|on`
- Overlay/compass suppression change-only: `[UISkin] radar overlay=off|on src=radardisc|ring_plane|ring_plane_rot`, `[UISkin] radar compass=off|on src=north`
- Fail-closed skips: `[UISkin] radar overlay/compass/ring-plane hook skipped reason=prologue_mismatch|...`

## Build / validation
- `tasklist` showed no `gta_sa.exe` running before build.
- `python tools/fast_build.py --fastest` (run after confirming game not running): **SUCCESS**.
  - Shaders: 0 compiled, 96 up-to-date, 0 failed (0.48s)
  - MSBuild Release|Win32 incremental: success (136.70s)
  - Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,729,984 bytes)
  - Deploy: post-build copy completed (0.15s)
- Static prologue verification against `E:\games\gtasa_skygfx_plus\gta_sa.exe` (14,383,616 bytes, SA 1.0 US, PE VA->file offset converted):
  - `0x585700` DrawRadarMask: `55 8B EC 83 E4 F8 ...` (matches)
  - `0x586B00` DrawMap: `83 EC 34 E8 68 CB FF FF ...` (matches)
  - `0x585FF0` DrawRadarSprite: `A0 A1 67 BA 00 ...` (matches hook prologue)
  - `0x728350` CSprite2d::Draw(4-color): `8B 44 24 08 56 ...` (matches hook prologue)
  - `0x581770` DrawRotatingRadarSprite: `51 6A 00 8D 54 24 3C 52 ...` (matches hook prologue)

## Hardening notes
- All new detours are prologue-verified and fail-closed; no blind patching.
- No heap allocations in per-frame hook paths; trampolines allocated once at install.
- SEH guards around hook decision logic and game-state reads.
- Suppression is narrowly scoped to exact HUD sprite object addresses (`CHud::Sprites[3]` disc, `[4]` ring plane) and NORTH sprite id; no broad texture draw suppression.
- Vanilla SA path unchanged when square mode not active (auto resolves to vanilla unless V preset selected).
- Legacy-faithful forces accommodations to auto (which resolves to vanilla for SA preset).
- Config keys clamped `[-1,1]`; invalid/missing values fall back to auto.

## Out of scope / not changed
- No ped/chars files, no `src/core/diagnostics.*`, no `src/render/*`, no shaders, no INI files, no tools.
- No radar range/coverage/transform changes (markers align via existing vanilla transform).
- No build/deploy performed while game was running (game was not running at build time).

Fix type: feature | Duration: 2026-12-26 01:42:35Z - 2026-12-26 01:58:30Z | Files: src/core/radar_hooks.cpp, src/core/menu_core.h, src/core/menu_core.cpp, src/core/menu_sections.cpp, src/core/menu_rows.cpp, src/core/menu_settings.cpp, src/core/debugmenu_ui.cpp, src/skygfx.h, src/core/main_config.cpp, docs/reports/ui-radar-square-accommodations.md
