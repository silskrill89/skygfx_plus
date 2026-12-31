# GTA V Pause Menu + Radar — Research for "GTA V look" UI option (skygfx_plus)

Status: docs-only research. Lane: doc-writer/research. Write scope: this file only.  
Snapshot: 2026-12-25 (UTC). No source edited, no build run, no runtime screenshot captured.

Reference studied (proprietary; **study/reimplement only, never copy code**):  
`C:\Users\aaaaaaaaa\Downloads\P1\gta5\src\dev_ng\game\frontend\` — `PauseMenu.cpp/.h`, `CMenuBase.h/.cpp/.psc`, `MinimapMenuComponent.cpp/.h`, `CSettingsMenu.cpp/.h`, `ProfileSettings.cpp/.h`, `DisplayCalibration.cpp/.h`, `ScaleformMenuHelper.h`, `MiniMap.h/.cpp`, `PauseMenuData.psc`.  
Grep targets: minimap/radar shape (square/rectangular), pause menu graphics (Scaleform frontend/pausemenu movies). No code pasted; short quoted identifiers only.

SA side (for hook feasibility): `E:\SDKs\gta-reversed\source\game_sa\Radar.cpp/.h`, `Hud.cpp/.h` (public reverse-engineering reference; addresses noted where visible in that codebase).

Related in-repo spec: `docs/reports/gta6-menu-visual-research.md` (GTA VI-flavoured visual spec for the native SA menu shell). This report notes GTA V differences/extras vs that spec (section 3).

Tags: `[verified]` = directly observed in cited P1/gta-reversed/skygfx source; `[inferred]` = design/engineering conclusion from that evidence.

---

## 1. GTA V pause menu navigation model

### 1.1 Top-level structure (tabs/sections, columns)

- The pause menu is a Scaleform-driven frontend with a fixed movie stack: instructional buttons, header, shared components, extra shared components, and content (`PauseMenu.h`, `eNUM_PAUSE_MENU_MOVIES`, ~`MAX_PAUSE_MENU_MOVIES`/`MAX_PAUSE_MENU_CHILD_MOVIES`). `[verified]`
- Layout is columnar: `PM_COLUMNS` defines `PM_COLUMN_LEFT`, `PM_COLUMN_MIDDLE`, `PM_COLUMN_RIGHT`, plus extra columns and combined spans (`PM_COLUMN_LEFT_MIDDLE`, `PM_COLUMN_MIDDLE_RIGHT`) (`ScaleformMenuHelper.h`, `enum PM_COLUMNS`). This maps to GTA V's familiar left list + middle/right detail panes. `[verified]`
- `CScaleformMenuHelper` exposes the column primitives used by screens: `SET_COLUMN_TITLE`, `SET_COLUMN_FOCUS`, `SHOW_COLUMN`, `SET_COLUMN_HIGHLIGHT`, `SET_DATA_SLOT*`, `DISPLAY_DATA_SLOT`, `CLEAR_DATA_SLOT`, `SET_COLUMN_SCROLL`, `HIDE_COLUMN_SCROLL`, `SHOW_WARNING_MESSAGE` (`ScaleformMenuHelper.h`). `[verified]`
- Menu screens are identified by `MenuScreenId` (wrapping `eMenuScreen`/hash) with invalid sentinel `MENU_UNIQUE_ID_INVALID`; the pause menu tracks current screen/pane/highlighted tab and requests (`PauseMenu.h`: `SetCurrentScreen`, `GetCurrentScreen`; `PauseMenu.cpp`: `SetCurrentScreen`/`SetCurrentPane` reset to invalid around transitions, e.g. ~`3019-3020`, `3379`, `9541+`). `[verified]`
- Menu versions gate behavior/flags (`FE_MENU_VERSION_SP_PAUSE`, `FE_MENU_VERSION_MP_PAUSE`, `FE_MENU_VERSION_*` hashes in `PauseMenu.h`; `GetCurrentMenuVersionHasFlag(...)` checks in `PauseMenu.cpp`). `[verified]`

### 1.2 Tab switching (L1/R1 / shoulder buttons)

- Input is processed in `CPauseMenu::UpdateInput` (`PauseMenu.cpp`, ~`9830+`; invoked from update paths around ~`4333/4375`). Pressed input is translated (incl. keyboard/mouse scroll handling) then switched. `[verified]`
- While menucepting (depth transition in progress), input is ignored except tab shoulders: `if(CPauseMenu::IsMenucepting() && pressed != PAD_LEFTSHOULDER1 && pressed != PAD_RIGHTSHOULDER1) return;` (`PauseMenu.cpp`, ~`10320-10327`). `[verified]`
- `PAD_LEFTSHOULDER1` / `PAD_RIGHTSHOULDER1` call `TriggerSwitchPane(-1/+1)` when tab change is allowed (`!AnyLayerHasFlag(Input_NoTabChange) && !GetCurrentMenuVersionHasFlag(kNoTabChange)`), with a tab-change warning path (`ShowTabChangeWarning`) when configured, and dirty-graphics guards on PC (`DirtyGfxSettings`/`DirtyAdvGfxSettings` handling) (`PauseMenu.cpp`, ~`10400-10460`, `9862-9897`). `[verified]`
- `TriggerSwitchPane` (`PauseMenu.cpp`, ~`9480-9565`): gates on `PreparePaneSwitch()` (rate-limited by `sm_iMenuSelectTimer` / `MENU_PANE_MOVEMENT_INTERVAL_SHORT`), computes max visible tab, increments/decrements `sm_iCurrentHighlightedTabIndex` with wrap, skips `sm_TabLocked[...]` tabs, then calls `KickoffSwitchPane`. `TriggerSwitchPaneWithTabIndex` validates index/not-locked and jumps directly. `[verified]`
- `KickoffSwitchPane` drops focus by invalidating current screen/pane, clears busy spinners, then streams/kicks off the new pane; content is rendered/hidden according to state (see `Render*` paths). `[verified]`
- Script/Scaleform can also trigger tab switch via callback (`TriggerSwitchPaneWithTabIndex` from args, ~`14998`). `[verified]`

### 1.3 Accept / back / depth navigation

- Accept = `PAD_CROSS`: if menu focused, not blocked (`Input_NoAdvance`, `HIDE_ACCEPTBUTTON` context), and not locked/waiting, calls `MENU_SHIFT_DEPTH(kMENUCEPT_DEEPER)` (`PauseMenu.cpp`, ~`10338-10375`). Special cases: gallery override; delayed export-savegame entry when locked on `MENU_UNIQUE_ID_PROCESS_SAVEGAME`. `[verified]`
- Back = `PAD_CIRCLE`: blocked by `Input_NoBack` / `Input_NoBackIfNavigating` or while menu not rendered; otherwise stores pref, calls `MENU_SHIFT_DEPTH(kMENUCEPT_SHALLOWER, !bAllowClose)` (respecting `kAllowBackingOut`), backs out of savegame list / closes where appropriate, and plays context sound (`"BACK"` when navigating content; `"RESUME"` / MP soundset when exiting) (`PauseMenu.cpp`, ~`10376-10420`). Also disables main-player control inputs briefly on back (`DisableInputsOnBackButton`). `[verified]`
- Depth shift is Scaleform-mediated: `MENU_SHIFT_DEPTH` calls content movie method `"MENU_SHIFT_DEPTH"` and sets `sm_bAwaitingMenuShiftDepthResponse` (`PauseMenu.cpp`, ~`10584-10587`). Completion is observed via `"MENU_SHIFT_DEPTH_PROCESSED"` handler (~`14653`). `[verified]`
- `CMenuBase` declares the extensibility surface: `Init/LoseFocus/Update/Render/LayoutChanged`, `UpdateInput`, `TriggerEvent`, `Populate`, `IsDoneLoading`, `CheckIncomingFunctions`, `ShouldBlockEntrance/ShouldBlockCloseAttempt`, context/instructional hooks (`CMenuBase.h`). `[verified]`

### 1.4 List rows, selection, scroll/pagination

- Row/list rendering is data-driven through Scaleform column slots: `SET_DATA_SLOT` / `SET_DATA_SLOT_EMPTY` / `DISPLAY_DATA_SLOT` / `SET_COLUMN_SCROLL` / `HIDE_COLUMN_SCROLL` / `SET_COLUMN_HIGHLIGHT` (`ScaleformMenuHelper.h`). Selection/highlight is column+index based (`SET_COLUMN_HIGHLIGHT(column, iMenuIndex, bSetUniqueId)`). `[verified]`
- Scroll is explicit per column (`SET_COLUMN_SCROLL` position/max/maxVisible or caption form), implying paged/scrollable vertical lists rather than free camera scrolling. `[verified]`
- Concrete settings-row behavior example: `CSettingsMenu` manages pref selection (`CPauseMenu::SetMenuPrefSelected`), tab/state (`SS_*`), column navigation flags (`m_bInSettingsColumn`), and handles PC-specific apply/warn flows; it also maps layout ids such as `PREF_SAFEZONE_SIZE` to selected pref (`CSettingsMenu.cpp`, ctor/dtor + ~`424/767-769`). Full per-row semantics are screen-specific and live in C++ + Scaleform data. `[verified] [inferred for full row taxonomy]`

### 1.5 Controller button prompts / footer hints

- Instructional buttons are a dedicated Scaleform movie layer (`PAUSE_MENU_MOVIE_INSTRUCTIONAL_BUTTONS`) registered with busy spinner (`RegisterInstructionalButtonMovie`, `PauseMenu.cpp` ~`4565`). `[verified]`
- Buttons are modeled as `CMenuButton` / `CMenuButtonList` (`CMenuBase.h`): button input enum/group, raw icon (`eInstructionButtons`), context hashes, clickable flag, priority sort; `Draw(CScaleformMovieWrapper* override)` renders to the instructional-buttons movie. `CMenuScreen` holds button lists and draws defaults (`PauseMenu.cpp` ~`1483-1490`). `[verified]`
- Footer/helper prompts are therefore context-driven (screen/button-list/context hashes) rather than hardcoded strings in the pause-menu C++ draw path; actual glyph/text layout is owned by the Scaleform instructional-buttons movie. `[verified] [inferred for exact visual layout]`

### 1.6 Animation / slide / timing

- Tab-switch pacing uses `sm_iMenuSelectTimer` with `MENU_PANE_MOVEMENT_INTERVAL_SHORT` (`PauseMenu.cpp`, `PreparePaneSwitch` ~`9465-9475`). `[verified]`
- Depth transitions are asynchronous with Scaleform (`MENU_SHIFT_DEPTH` request/`MENU_SHIFT_DEPTH_PROCESSED` response; `sm_bAwaitingMenuShiftDepthResponse`). `[verified]`
- Visual slide/fade choreography (column slide distances, easing curves, header/tab motion) is primarily in Scaleform assets/methods invoked (`MENU_SHIFT_DEPTH`, `SET_*`), not in the cited C++ except state/timers/gates. The C++ does control black/gradient background rendering (`sm_MenuSprite[MENU_SPRITE_BACKGROUND_GRADIENT]` draw path ~`10878`) and menu render gating. `[inferred]`

### 1.7 GTA V pause-menu cues relevant to "look" port

- Dark/full-screen pause treatment with background gradient sprite support and script-controlled background flags (`Render`/`RenderBackgroundContent`, `PauseMenu.cpp` ~`4838-4935`). `[verified]`
- Header + content + instructional-buttons are separate layered movies (clean separation of tabs/content/footer). `[verified]`
- No SA-native CFont page-paint loop here; GTA V frontend is Scaleform/AS-driven. Any SA "GTA V look" must be a visual/behavioral approximation on SA's native menu/render path. `[inferred]`

---

## 2. GTA V minimap/radar shape (and SA implications)

### 2.1 GTA V: rectangular/rounded-rect HUD minimap, not circular

- `CMiniMap` defines distinct minimap modes/values: `MINIMAP_VALUE_MINIMAP` (HUD), `_MASK`, `_BLUR`, `BIGMAP*`, `PAUSEMAP*`, `CUSTOM*`, `GOLF_COURSE` (`MiniMap.h`, `eMINIMAP_VALUES`). `[verified]`
- `GetCurrentMiniMap()` selects mode by state (`MINIMAP_MODE_STATE_SETUP_FOR_MINIMAP/BIGMAP/PAUSEMAP/CUSTOMMAP/GOLFMAP`) and flags (`IsInPauseMap/BigMap/CustomMap/GolfMap`, `ms_bBigMapFullScreen`) (`MiniMap.cpp`, ~`6994-7110+`). `[verified]`
- Each mode has a `MiniMapDesc` with `m_fileName`, `m_position`, `m_size`, alignment (`MiniMap.h`, `struct MiniMapDesc`; stored in `sm_miniMaps[MAX_MINIMAP_VALUES]`). HUD/big/pause share the standard minimap file but use different mask/size/state (`MiniMap.cpp`, `GetCurrentMiniMapFilename`/mask mapping around ~`7110-7165`). `[verified]`
- Shape is mask-driven: there are explicit mask/blur variants (`MINIMAP_VALUE_*_MASK/_BLUR`) and `GetMaskValue/GetBlurValue` map mode->mask/blur (`MiniMap.cpp`, ~`7144-7175`). The HUD minimap is therefore a textured quad masked by a mode-specific mask asset/RT (rectangular/rounded-rectangle in GTA V), not a circular SA-style pie mask. `[inferred from verified mode/mask structure]`
- `CMiniMapMenuComponent::RenderMap` renders the pause/custom map as a positioned/scaled rect: reads `CoronaMapBG` movie settings (`vPos`, `vSize`), adjusts for widescreen/multi-monitor, then calls `CMiniMap_RenderThread::RenderPauseMap(vPos, vSize, renderData.fAlphaFader, renderData.fBlipAlphaFader, renderData.fSizeScalar)` (`MinimapMenuComponent.cpp`, `RenderMap`). Placement/size/aspect are data-driven (movie settings) plus runtime aspect adjustment. `[verified]`
- `CMiniMapMenuComponent` itself manages gallery/custom-map blips and mode switching (`SetActive` toggles `MINIMAP_MODE_STATE_SETUP_FOR_CUSTOMMAP` / `_FOR_MINIMAP`, snap/create/remove blip helpers). It does **not** define HUD minimap geometry; it configures pause/custom map component behavior. `[verified]`

**Answer (GTA V):** GTA V uses a **rectangular (rounded-rect masked) HUD minimap** and rectangular pause/big/custom map panels. Size/aspect/placement are configured by per-mode `MiniMapDesc` (position/size/align/file) and, for pause-menu custom map rendering, by `CoronaMapBG` data (`vPos`/`vSize`) passed to `RenderPauseMap`, with widescreen/aspect correction. `[verified]`

### 2.2 SA current radar (why "square map" is non-trivial)

SA radar is circular by construction (`gta-reversed`, `source/game_sa/Radar.cpp`): `[verified]`

- `CRadar::DrawRadarMask` (0x585700 in that codebase) builds the mask as four quarter-circle triangle fans (7 segments per corner, `cos/sin` quarter arc), transformed through `TransformRadarPointToScreenSpace` and rendered via `RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, ...)`. This punches a circular radar shape. `[verified]`
- `CRadar::DrawRadarSection` (0x586110) computes radar texture corners, rotates/clips them (`CachedRotateClockwise/Counterclockwise`, `ClipRadarPoly`), maps to texture coords (`TransformRealWorldToTexCoordSpace`) and screen coords (`TransformRadarPointToScreenSpace`), then draws map sections; non-land/blank cases draw colored fans. `[verified]`
- `CRadar::DrawRadarSectionMap` (0x586520) draws rectangular map sections for menu/map contexts (already rect-friendly for map pages). `[verified]`
- `CRadar::DrawRadarMap` (0x586880), `DrawRadarSprite` (0x585FF0), `DrawRadarGangOverlay` (0x586650), `TransformRadarPointToScreenSpace` (inline/0x583480 per notes) are the main draw/transform helpers. `CHud::DrawRadar` (0x58A330, `Hud.cpp`) orchestrates radar drawing. `[verified]`

### 2.3 What "square map" would mean for SA

To make SA's in-game radar square/rectangular (GTA V-like) while keeping everything else SA: `[inferred from verified SA/GTA V code]`

- **Mask:** replace `CRadar::DrawRadarMask` circle-fan generation with an axis-aligned rounded/rect mask (or simple rect) in radar screen space. Keep render states/z/alpha behavior compatible.
- **Radar geometry/clip:** replace/adjust `ClipRadarPoly` usage and radar-space assumptions so map sections are clipped to a rectangle, not a circular radar disc. `TransformRadarPointToScreenSpace` may need aspect/shape-aware mapping for a non-square-1:1 circle assumption.
- **Rotation/zoom:** SA rotates radar sections around player (`CachedRotate*` in `DrawRadarSection`). A GTA V-like rectangular HUD can keep rotation (GTA V can rotate minimap) but clipping bounds become rectangular; or optionally support fixed-north rectangular mode. Decision affects `DrawRadarSection` and blip placement.
- **Blips/sprites:** `DrawRadarSprite`/`Limit`/blip coordinate transforms must clip to the new rect bounds; gang overlay/mission traces/range markers also depend on radar transform.
- **Menu map:** `DrawRadarSectionMap` is already rectangular for menu map screens; likely lower risk than HUD radar.
- **Hook points (byte-verified before use):** `CHud::DrawRadar` (0x58A330), `CRadar::DrawRadarMap` (0x586880), `CRadar::DrawRadarMask` (0x585700), `CRadar::DrawRadarSection` (0x586110), `CRadar::DrawRadarSprite` (0x585FF0), `CRadar::TransformRadarPointToScreenSpace` (0x583480 noted), `CRadar::Limit/ClipRadarPoly` as needed. Addresses are from gta-reversed/gta_sa.exe 1.0 US context and must be re-verified against the target exe before hooking. `[verified addresses in gta-reversed; hook safety inferred]`

---

## 3. GTA V visual language (brief; differences/extras vs GTA VI spec)

`docs/reports/gta6-menu-visual-research.md` defines a GTA VI-inspired neon/sunset/cream-on-night spec for the *native* SA menu. GTA V differs/extras: `[inferred, grounded by P1 structure]`

| Aspect | GTA V (P1) | Difference / extra vs GTA VI spec (`gta6-menu-visual-research.md`) |
|---|---|---|
| Overall palette | Monochrome/dark gray UI, black backgrounds, white/gray text, restrained accenting (contextual). | GTA VI spec uses `#0D0C1A` night + pastel sunset ramp (blue→purple→magenta→pink→coral→orange) and aqua/lime/peach accents. GTA V look should drop the sunset ramp and use neutral grayscale + white highlight. `[inferred]` |
| Typography feel | Scaleform-driven GTA V UI fonts/styles; clean sans, strong hierarchy, all-caps tab/header treatment. | GTA VI spec maps to SA `FONT_PRICEDOWN` title + `FONT_MENU` body. For GTA V look on SA, keep Pricedown sparingly (or plain menu font) and prefer neutral menu/body typography; avoid neon display treatment. `[inferred]` |
| Rows/selection | Wide list rows with clear focus highlight, left-column navigation, right detail panes; selection is a solid/high-contrast bar/row highlight in Scaleform. | GTA VI spec proposes cream translucent bar + 3 px sunset rail. GTA V look should use a simpler white/gray translucent bar (or solid light bar) with no colored rail/ramp. `[inferred]` |
| Backdrop | Darkened/black pause background, gradient sprite (`MENU_SPRITE_BACKGROUND_GRADIENT`) and map/content panes. | GTA VI spec allows dusk gradient + subtle keyline. GTA V look should be flatter/darker (black/charcoal), optional subtle gray divider only. `[inferred]` |
| Motion | Tab/page depth shifts handled by Scaleform (`MENU_SHIFT_DEPTH`), timer-gated tab switching; functional, quick. | Similar restraint fits both; GTA V look should avoid GTA VI-style accent animation and keep only opacity/position-like row focus changes. `[inferred]` |
| Footer prompts | Instructional-buttons movie layer; controller glyphs + action labels, context-sensitive. | Same structural idea. GTA V look can reuse SA helper text / existing prompt conventions but styled neutral (white/gray), not pastel-accented. `[inferred]` |
| Map integration | Dedicated pause/custom map component (`MinimapMenuComponent` + `RenderPauseMap`), big rectangular map panel. | GTA VI spec is mainly for native settings shell; GTA V look option may also target radar shape/map panel treatment. `[inferred]` |

---

## 4. Concrete "GTA V look for SA" definition

### 4.1 Switchable (when "GTA V look" is enabled)

- **Pause menu shell skin (native SkyGFX menu):** neutral GTA V palette (charcoal/black bg, white/light-gray selected text/bar, muted gray secondary text), no sunset ramp / no neon accent rails. Selection = wide light bar; focus readable at 640x448. `[inferred]`
- **Pause menu behavior/layout cues (native approximation):** keep SA page model but present GTA V-like header/tab strip semantics (top-level categories as tabs/breadcrumb-like row), left-list/right-detail feel where existing layout allows, clear footer prompt line. Do not clone Scaleform architecture. `[inferred]`
- **Radar shape option:** optional rectangular/rounded-rect radar mask + rectangular clip bounds (HUD radar) to mimic GTA V minimap silhouette; configurable size/aspect/placement (safezone-relative) similar in spirit to GTA V `MiniMapDesc`/pause map vPos-vSize data-driving. `[inferred]`
- **Pause-map/menu map presentation:** prefer rectangular map panel styling consistent with GTA V where existing SA menu map code already draws rect sections (`DrawRadarSectionMap` path is rectangular). `[verified SA capability + inferred]`

### 4.2 Stays SA (must not change)

- **Game content/mechanics:** missions, scripts, vehicles, handling, physics, AI, wanted, camera gameplay, save format semantics. `[inferred scope guard]`
- **HUD systems except explicitly styled radar shape:** health/armor/breath/weapon icons/fonts/positioning remain SA unless separately scoped; do not replace with GTA V HUD assets. `[inferred]`
- **Fonts where unavailable:** keep existing SA/GTA fonts/atlas (`FONT_MENU`/`FONT_PRICEDOWN`/`FONT_GOTHIC`/`FONT_SUBTITLES`) and GXT flow; no external GTA V font import. `[verified capability boundary]`
- **Input contract:** existing SA menu actions/sounds/helper-text mechanism remain authoritative; no Scaleform, no new script VM. `[verified]`
- **Menu data model:** slot-4/page swap/12-slot table/More-Back pagination/press-twice confirm constraints remain (per `menu_native.cpp` / existing docs). `[verified]`

---

## 5. Risks and cost

### 5.1 Engine hooks needed (byte-verify before patching)

| Target | SA function (gta-reversed) | Why | Risk |
|---|---|---:|---|
| HUD radar orchestration | `CHud::DrawRadar` (0x58A330) | entry point for radar draw order/state | Medium: central HUD path. `[verified addr]` |
| Radar map draw | `CRadar::DrawRadarMap` (0x586880) | draws map sections/blips composition | High: clipping/rotation assumptions. `[verified addr]` |
| Radar mask | `CRadar::DrawRadarMask` (0x585700) | circular quarter-fan mask; must become rect/rounded-rect | High: render-state/shape primitive change. `[verified]` |
| Radar section draw | `CRadar::DrawRadarSection` (0x586110) | rotates/clips map texture sections to radar disc | High: math/clip correctness. `[verified]` |
| Coord transform / limits | `CRadar::TransformRadarPointToScreenSpace` (0x583480 noted), `Limit`, `ClipRadarPoly` | maps radar coords to screen and clamps | High: affects blips, sprites, gang overlay. `[verified]` |
| Radar sprites/blips | `CRadar::DrawRadarSprite` (0x585FF0) | icon placement/clipping | Medium. `[verified addr]` |
| Menu map | `CRadar::DrawRadarSectionMap` (0x586520) | already rectangular; maybe reuse/tweak only | Low/Medium. `[verified]` |

All addresses must be byte-verified against the target SA exe version before any hook; gta-reversed addresses are reference evidence, not runtime-proof for every binary. `[inferred safety requirement]`

### 5.2 Controller/input handling in SA menus

- GTA V tab switching is L1/R1 shoulder-driven in pause input (`PAD_LEFTSHOULDER1/RIGHTSHOULDER1` -> `TriggerSwitchPane`) while menucepting blocks other inputs. SA native menu has different input handling conventions (`MenuProcess`/input hook path in skygfx). Mapping L1/R1 tabs into SA menu would require careful input-hook changes and conflict checks (page swap/back keys, pad mappings). `[verified P1 + inferred SA risk]`
- Accept/back semantics differ in edge cases (savegame/export/menucept lock). Recreating GTA V feel should reuse SA's existing action semantics, only changing visuals/prompts. `[inferred]`
- Footer instructional buttons in GTA V are Scaleform/context-driven; SA uses `DisplayHelperText`/GXT helpers. A GTA V-look footer must stay within GXT/helper capabilities or add a minimal custom draw, not a Scaleform system. `[verified]`

### 5.3 Cheap vs costly

**Cheap (preferred first):** `[inferred]`
- Palette/typography/selection-bar restyle in native SkyGFX menu draw (colors, rect bars, 1px lines, text scales/colors).
- GTA V-neutral theme tokens (no ramp, no neon).
- Footer/helper text wording/layout within existing helper mechanism.
- Optional read-only tab/breadcrumb text drawn in existing title area.
- Rectangular radar *overlay frame* cosmetic (draw rect border) without changing radar math (visual-only, limited).

**Medium:** `[inferred]`
- Real rectangular HUD radar mask/clip hook (small but sensitive math/render-state patch set).
- Configurable radar rect size/pos/aspect tied to safezone/settings.
- L1/R1 tab navigation in native SA menu (input hook + state machine adjustments).

**Costly / avoid for "look" option:** `[inferred]`
- Full GTA V Scaleform-like frontend clone (movies, column animation system, dynamic components).
- Blurred live-scene backdrop or new render targets.
- New font atlas / external GTA V fonts.
- Pixel-perfect reproduction of GTA V submenu content (Social Club, Crew, Replay, Store, etc.).

---

## 6. Sources

- `[verified]` P1 `src/dev_ng/game/frontend/PauseMenu.h` — pause movie stack (`eNUM_PAUSE_MENU_MOVIES`), menu versions (`FE_MENU_VERSION_*`), pref enum (`eMenuPref`), pause menu class surface (`CPauseMenu`), zoom/size defines.
- `[verified]` P1 `src/dev_ng/game/frontend/PauseMenu.cpp` — tab switch (`PreparePaneSwitch` ~9465, `TriggerSwitchPane` ~9480, `TriggerSwitchPaneWithTabIndex` ~9523, `KickoffSwitchPane` ~9541), input handling (`UpdateInput` ~9830; menucept gate/L1-R1/Cross/Circle handling ~10320-10460), depth shift (`MENU_SHIFT_DEPTH` ~10584; processed ~14653), render/background/instructional-button registration (~4565, ~4838-4935).
- `[verified]` P1 `src/dev_ng/game/frontend/CMenuBase.h` — `MenuScreenId`, `CMenuButton`/`CMenuButtonList` (context/input/icon/clickable/priority), `CMenuBase` lifecycle/input/render hooks, column warning helpers.
- `[verified]` P1 `src/dev_ng/game/frontend/ScaleformMenuHelper.h` — `PM_COLUMNS` (left/middle/right/extra/spans), column slot/scroll/focus/highlight/warning API.
- `[verified]` P1 `src/dev_ng/game/frontend/CSettingsMenu.cpp` — settings menu state/pref wiring; safezone pref mapping (`PREF_SAFEZONE_SIZE` ~424, ~767-769).
- `[verified]` P1 `src/dev_ng/game/frontend/MinimapMenuComponent.h/.cpp` — custom/pause map component; `RenderMap` reads `CoronaMapBG` `vPos/vSize`, widescreen adjust, calls `CMiniMap_RenderThread::RenderPauseMap`; `SetActive` toggles minimap mode custom/minimap; blip snap/create/remove helpers.
- `[verified]` P1 `src/dev_ng/game/frontend/MiniMap.h` — `eMINIMAP_VALUES` (minimap/mask/blur/big/pause/custom/golf), `MiniMapDesc` (`m_fileName`, `m_position`, `m_size`, align), minimap mode/state surface.
- `[verified]` P1 `src/dev_ng/game/frontend/MiniMap.cpp` — `GetCurrentMiniMap` mode selection (~6994+), filename/mask/blur mapping (~7110-7175), minimap mode states for minimap/big/pause/custom/golf.
- `[verified]` P1 `src/dev_ng/game/frontend/DisplayCalibration.h` — inspected for radar/safezone-specific calibration surface (no direct radar-size symbol found in header grep).
- `[verified]` gta-reversed `source/game_sa/Radar.cpp` — `DrawRadarMask` (0x585700, circular quarter-fan mask), `DrawRadarSection` (0x586110, rotate/clip/texture fan), `DrawRadarSectionMap` (0x586520, rectangular map section), `DrawRadarSprite` (0x585FF0), `DrawRadarMap` (0x586880), `DrawRadarGangOverlay` (0x586650).
- `[verified]` gta-reversed `source/game_sa/Radar.h`, `source/game_sa/Hud.cpp` — `CHud::DrawRadar` (0x58A330) and radar API declarations.
- `[verified]` In-repo `docs/reports/gta6-menu-visual-research.md` — baseline visual spec used for difference notes (GTA VI neon/sunset/native-SA constraints).
- `[inferred]` "GTA V look for SA" mapping, hook-risk assessment, and cheap/medium/costly classification — derived from the verified P1/gta-reversed/skygfx evidence above; no runtime validation.

Hardening/leak note: docs-only lane, no code edits, no build. Proprietary P1 source was inspected locally for behavior/identifiers only; no code copied into this report.

Fix type: docs | Duration: 2026-12-25T00:00:00Z - 2026-12-25T00:00:00Z | Files: docs/reports/gta5-pause-menu-radar-research.md
