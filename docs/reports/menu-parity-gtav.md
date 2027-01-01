# Menu parity sweep + GTA V-style full-screen settings menu

Date: 2026-12-31 · Lane: ImGui settings-menu parity + GTA V-style full-screen experience
Files touched (all edits inside these; no INI/GTA writes, no build):

| File | Role |
|---|---|
| `src/core/menu_settings.cpp` | parity rows, label/dup cleanup, coverage-group fixes, reflectionMode proxy |
| `src/core/menu_sections.cpp` | `s_moreOpen` state flag, "More >" button, full-screen overlay draw |
| `src/core/menu_core.cpp` | `kKeyDefaults` reset targets for the new rows |
| `src/core/menu_internal.h` | allowed but **not** changed (all new symbols are TU-local to `menu_sections.cpp`) |
| `docs/reports/menu-parity-gtav.md` | this report |

Sources used for the gap list: `docs/reports/menu-row-gaps.md` (14 no-row keys, 5 true
orphans, 9 orphan rows), `docs/reports/source-coverage-map.md` §4/§7.9, `docs/ini_map.md`
(363 keys), `docs/reports/menu-parity-audit.md` (live model: 31 sections / 7 MenuNav
categories / 166+ registry rows).

---

## 1. Parity gap table (key → status → fix)

### A. Parsed keys with NO menu row (the 14 from menu-row-gaps §A)

| # | Key | Status before | Fix |
|---|---|---|---|
| 1 | `grassInstancing` | user-facing lever, row was removed 2026-12-20 as inert; stale `kKeyDefaults` entry remained | **ROW added** — `Vegetation > Vegetation features`, `rWn` live bool, honest note ("parsed+saved, zero render readers today, stored preference only"). `menu_settings.cpp:1169`. Reset default already existed (`menu_core.cpp:125`). |
| 2 | `legacyFaithful` | user-facing master vanilla-parity mode, INI-only | **ROW added** — `General > PC Quality-of-Life`, directly under its session cousin `Vanilla mode (master)`, `rWn` live bool. `menu_settings.cpp:1466`. Reset default added (`menu_core.cpp:210`). |
| 3 | `reflectionMode` | user-facing lever, state lives in `vehicle_env.cpp` (no Config field) | **ROW added** — `Vehicle > Reflections`, `rEo` enum over a proxy int (`s_reflectionModeProxy`, `menu_settings.cpp:92`) synced from `vehiclePipe_getReflectionMode()` on every `GetSettingRows()` rebuild (`:1673-1683`); `onEdit` → `vehiclePipe_setReflectionMode` (`:98`). Reset default `3` (Full = parser default for `""`). `menu_settings.cpp:1263`. |
| 4 | `tagsBuildingPipe` | deprecated mirror of buildingPipe, INI-invisible | **ROW added** — `Buildings > Building pipe`, `rSn` read-only (grey) showing the round-trip. `menu_settings.cpp:1221`. Coverage-matrix "INTENTIONALLY HIDDEN" comment updated (`:1731`). Coverage group → `Pipelines & Presets` (`:2066`). |
| 5 | `normalMapPlayerOnly` | **correction to menu-row-gaps**: it has NO row either (the earlier audit only found the key in the gate lists `menu_core.cpp:250/253`, not in a row) | **ROW added** — `Advanced > Normal mapping detail`, `rWn` live bool; automatically dimmed by the existing `RG_NORMMAP_PLG`/`RG_NORMMAP_ON` gates. `menu_settings.cpp:592`. |
| 6 | `ivGradeMask` | internal single key | **documented as covered** — the key is edited through the 7 bit rows (`ivGradeMaskExposure…Curves` RK_MASK/rN pseudo-keys, `menu_settings.cpp` GTA IV > Grade components). No raw row needed. |
| 7 | `ivMode` | read-only migration alias | **rN row added** — `Advanced > INI-only keys (documented)`. `menu_settings.cpp` group at `:1418`. |
| 8 | `normalBufferOffset` | retired (reads commented out) | **no row (by design)** — not an INI key at all (absent from `docs/ini_map.md` 363); dead key. |
| 9 | `normalBufferScale` | retired | same as #8. |
| 10 | `raceDataDir` | `[Race]` path string | **rN row added** — same INI-only group (precedent: `worldDataDir` already has an rN row). |
| 11 | `reflectionOverrides` | config hex blob | **rN row added** — same group; coverage group → `PipeChain & Reflections` (`:2090`). |
| 12 | `stochastic` | legacy alias of `noiseDetail` | **rN row added** — same group; coverage group → `Alpha/Blend/State` next to `noiseDetail` (`:2134`). |
| 13 | `uiPreset` | internal UI-state key | **rN row added** — same group (points at the real `ui_preset` "UI look" row). |
| 14 | `waterOverrides` | CSV/hex blob | **rN row added** — same group; the Water rows' `[lock]` markers already expose its effect. |

Result: **0 user-facing parsed keys without some form of menu row.** Remaining row-less
keys are the 3 documented-as-dead/internal cases (#6 covered by bit rows, #8/#9 not INI
keys).

### B. Menu rows with no parsed key (the 9 from source-coverage §4)

| Row | Verdict | Action |
|---|---|---|
| `ivGradePreset` | true orphan — derived enum UI state (PresetChoice #4) | kept: menu-session affordance, persists nothing |
| `radiosityType` | true orphan — derived enum UI state | kept |
| `vanillaMode` | true orphan — derived master toggle (edits many keys) | kept; now paired with the real `legacyFaithful` row |
| `waterPreset` | true orphan — derived preset chooser | kept |
| `reflectionStyle` | true orphan — menu-local fallback, explicitly "no INI key" | kept (two mirrors: Vehicle > Reflections + General > QoL, both intentional) |
| `ambientClampEnable` | NOT an orphan — parsed under `[Ped]` (map error) | no change (row already correct) |
| `transparencyEnable` | NOT an orphan — parsed under `[Ped]` (map error) | no change |
| `debugOverlay` | external reader (documented whitelist) | no change — has a live row bound to `s_ovEnabled` |
| `forwardPlusFallback` | external reader (documented) | no change — has an `RK_INIINT` row |

Orphan "fix" = these are UI affordances, not INI settings; adding parse/save sites would
change INI semantics (out of lane scope). Documented here as the closure.

### C. Mislabelled / duplicated rows cleaned

| Row | Problem | Fix |
|---|---|---|
| `grainEnable` label **"Grain filter"** (Film grain > FX pass) | collided with `grainFilter` "Grain filter" (the kernel combo) — wrong label on a master switch | relabelled **"Film grain on"** (`menu_settings.cpp:1148`), matching the `SSAO on` / `Motion blur on` convention |
| `ui_preset` **duplicated** in `Main > Effects` + `UISettings > UI style` | UI look is not an effect; the Main copy was one of the 14 intentional duplicates but read wrong in the switchboard | **Main copy removed** (`menu_settings.cpp:185`); the documented home `UISettings > UI style` (`:1580`) is now the single row. Native menu keeps it via the shared registry (UI Settings section). |
| coverage grouping | `reflectionMode`, `reflectionOverrides`, `tagsBuildingPipe`, `stochastic` fell into `Other` in "All Settings" | added to `PipeChain & Reflections` / `Pipelines & Presets` / `Alpha-Blend-State` (`:2066`, `:2089-2090`, `:2134`) |

Intentionally untouched duplicates (documented mirrors, same variable, one write path):
`buildingPipe`, `ssaoEnable`, `sunGlare`, `grassFixPlacement`, `grainEnable` (Main
mirror), `dualPassGrass`, `reflectionStyle` (two mirrors), etc.

### D. Display / Graphics / Advanced mirroring (GTA SA's own categories)

The unification is structural, not cosmetic: **one shared nav model (`kMenuNavCats`,
`menu_core.cpp:696`) feeds all three surfaces** — GTA SA's in-game settings root (native
menu, opened from Display → Advanced → ADVANCED SETTINGS), the ImGui tab strip, and the
new full-screen menu's left column. The mapping:

| GTA SA / our in-game screen | MenuNav category | Where rows live |
|---|---|---|
| Display | `DISPLAY` | Overview, UI Settings, SMAA/SSAO/DOF/Bloom/Motion blur/God rays/Tonemap/Film grain/Colour filter |
| Graphics | `GRAPHICS` (+ LIGHTING/WORLD/VEHICLES/CHARACTERS) | effects + pipes + world sections |
| Advanced | `SYSTEM` → section **Advanced** (+ General/Shields/RaceWorld) | textures, hotkeys, startup keys, **new INI-only group**, and the **More >** button |

All new rows were placed in the category that mirrors their in-game/semantic home
(§1.A "Fix" column).

---

## 2. Web research → layout decisions

| Source | What it showed | Decision it informed |
|---|---|---|
| **Rockstar official settings taxonomy** (support article via `metaforge.app/gta-6-gta-6-best-settings…`, `viceneon.com/guides/gta-vi-settings-overview`) | Settings = left/paged categories (Display, UI, Camera, Audio, Gameplay, Controller…); **"Restore All / Restore Default" row at the bottom of the screen** | persistent **footer button row** (Save bar + Back); category-first structure |
| **gta-vcs-recomp settings menu** (DeepWiki: `deepwiki.com/gothamor/gta-vcs-recomp/5.3-platform-layer-and-in-game-ui` → `src/ui/settings_menu.cpp`) | fixed full-screen window, **page tabs, scrolling child panels per category, persistent footer with contextual help + restart warnings** | scrolling right-hand child per category; restart/warning badges keep coming from the shared row path; footer never scrolls away (negative-height children) |
| **Flycast** `core/ui/settings.cpp` (`github.com/flyinghead/flycast`) | `fullScreenWindow()` + `WindowRounding=0` + `Begin("Settings", NoResize\|NoMove\|NoCollapse)` + top action button + category tab bar + `header()` group bands | exact full-screen window flags; square corners (`PushStyleVar(WindowRounding,0)`); "Back/Done"-style footer button; glass group bands per section |
| **PCSX2 FullscreenUI** (`raw.githubusercontent.com/PCSX2/pcsx2/master/pcsx2/ImGui/FullscreenUI.cpp`) | console-style full-screen ImGui UI, `SetFullscreenFooterText(GetStandardSelectionFooterText(...))` — a standard "Back/Select" prompt footer | footer wording ("Back … ESC does the same") and one-line affordance hints |
| **ScaleformUI** (`github.com/manups4e/ScaleformUI`) — Rockstar-like menu API (pause menus, item descriptions, instructional buttons, badges) | per-item **description text** + instructional button row | section description lines under each band (same text as the master-detail pane) + ON/OFF pills (badge vocabulary) |
| **FiveM `f5_pausemenu`** (`github.com/F5-Studio-FiveM/f5_pausemenu`) | configurable `layout = 'tabs' or 'sidebar'`, real-GTA-settings hand-off | chose the **sidebar** (left list) layout — GTA V's own settings shape — over a tab strip |
| **Dear ImGui issue #2656 / muhosekerci/imgui-ui-ux-engineering design playbook** | label-left / control-right rows; left hierarchy + right detail + bottom status | reuse the existing wide row (`DrawSettingRow`: label · control · INI key · pill) unchanged in the right pane |

No GTA V settings menu exists for ImGui out of the box; the closest production patterns
are Flycast/PCSX2 full-screen settings and the Rockstar-like ScaleformUI — all three are
reflected above.

---

## 3. New-menu architecture (state flag, draw flow)

**State** (`src/core/menu_sections.cpp`, session-only like `s_imGuiTab`):

```
menu_sections.cpp:363  static bool s_moreOpen = false;   // overlay open flag
menu_sections.cpp:364  static int  s_moreCat  = 0;       // left-column MenuNav category
```

**Draw flow** (one ImGui frame, menu open):

```
DrawUnifiedDebugMenu (debugmenu_ui.cpp — not edited)
  ├─ ClampMenuRanges()                          (unchanged)
  ├─ ImGuiMenu_DrawTabs()                       menu_sections.cpp:1447
  │    ├─ if (s_moreOpen) DrawMoreSettingsMenu()   ← :1454-1455
  │    │     frame-gap guard (:1685) → MoreMenuClose()
  │    │     Begin("SkyGfxSettingsOverlay") full-screen (:1708)
  │    │       header band "SETTINGS" (:1725)
  │    │       LEFT  MoreCats child: 7 MenuNav Selectables + accent rail (:1741)
  │    │       RIGHT MoreDetail child: per-section glass band + ON/OFF pill
  │    │             + desc + DrawRowsForTab(id, s_settingFilter)
  │    │             + DrawBackfillForTab(id, …)        (:1787-1800)
  │    │       footer: ImGuiMenu_DrawSaveButton() + Back (:1805+)
  │    └─ tab strip (built behind the overlay; unchanged)
  ├─ DrawSectionNav() / ImGuiMenu_DrawActivePane()   (unchanged; keeps
  │     ConfigIniWatch_Tick, footer Save bar, pane logic running behind)
  └─ derivePipelineFromPipes(config)            (unchanged)
```

**Open path:** `DrawAdvancedPane()` (`menu_sections.cpp:774-797`) — full-width
`More >` button at the very end of the Advanced section (after the noise-regen line, so
it is visible whether or not the collapsing group is open). Click → `s_moreOpen = true`,
`s_moreCat = s_imGuiTab` (land on the category the user is reading; Advanced is in
SYSTEM).

**Close paths** (`MoreMenuClose()`, `:1661`): Back button, ESC (only when no popup is
open), and the frame-gap guard (`fc - s_moreLastFrame > 15` with `-1` first-call
sentinel — menu closed+reopened while another ImGui frame source advanced the counter).
Close hands focus back with `SetWindowFocus("Graphics")` so the main window renders on
top the same frame (no flicker).

**Why this placement is safe (verified against the bundled ImGui 1.92.9, `E:/SDKs/imgui-master`):**

- `imgui.cpp Begin()` latches `ParentWindow` only for `ChildWindow|Popup|Tooltip` flags
  ("further append-calls can be done from a different window stack") → a root `Begin()`
  inside the main window's `Begin()/End()` is legal.
- Draw order = `g.Windows` order (`ImGui::Render()` iterates it); new windows are
  `push_back`ed = display-front, focus keeps them there → overlay paints over the menu.
- Focus is taken only on `IsWindowAppearing()` (once) — a per-frame steal would close
  combo popups opened inside the overlay.
- IDs are per-window: the rows drawn behind and in front share no ID stack; the two
  `ImGuiMenu_DrawSaveButton()` copies (main footer + overlay footer) cannot double-fire.

**Kept intact:** bottom Save bar behaviour (main window), `[CfgSave]` path, `[IniWatch]`
probe (still runs via `ImGuiMenu_DrawActivePane` every frame), SM3.0/32-bit/x86 (ImGui
draw-list only, no new files, no premake change), all row semantics (labels may change).

---

## 4. Row additions / removals (registry delta)

Added to `BuildSettingRows()` (`menu_settings.cpp`):

| # | Key | Section > group | Kind | Edit |
|---|---|---|---|---|
| 1 | `grassInstancing` | Vegetation > Vegetation features | `rWn` (bool) | live (inert noted) |
| 2 | `legacyFaithful` | General > PC Quality-of-Life | `rWn` (bool) | live (reload applies full effect) |
| 3 | `reflectionMode` | Vehicle > Reflections | `rEo` (enum Off/Specular/Balanced/Full) | proxy + setter |
| 4 | `tagsBuildingPipe` | Buildings > Building pipe | `rSn` (static) | read-only |
| 5 | `normalMapPlayerOnly` | Advanced > Normal mapping detail | `rWn` (bool) | live, auto-gated |
| 6-11 | `reflectionOverrides`, `waterOverrides`, `ivMode`, `stochastic`, `raceDataDir`, `uiPreset` | Advanced > **INI-only keys (documented)** (new group) | `rN` | informational (edit skygfx.ini) |

Removed: 1 duplicate (`ui_preset` in `Main > Effects`; the UISettings row remains).
Relabelled: 1 (`grainEnable` → "Film grain on"). Added `kKeyDefaults` entries:
`legacyFaithful=0`, `reflectionMode=3`, plus `legacyCompat=0` (pre-existing live row
that was missing from the defaults table — closes a defaults-audit log gap).

Native menu parity: rows are shared registry data, so the native pages (root → category
→ section) pick all of them up automatically; pagination is dynamic (12-slot budget
paginates), so no native change was needed.

---

## 5. Validation

- **`cl /Zs` syntax check** (VS2022 x86, vcvars32, project include set, temp-bat
  `%TEMP%\opencode\zs_menu3.bat`), run 3× after successive edit passes — final run:
  - `src\core\menu_core.cpp` → `EXIT_MENU_CORE=0`
  - `src\core\menu_settings.cpp` → `EXIT_MENU_SETTINGS=0`
  - `src\core\menu_sections.cpp` → `EXIT_MENU_SECTIONS=0`
  - Only diagnostic: pre-existing `skygfx.h(2) warning C4005` macro redefinition (same on
    every lane's bat).
- **No build, no deploy, no taskkill, no INI/GTA writes** (per lane rules); game left
  running.
- Manual test list for the next in-game pass:
  1. Advanced → `More >` opens the full-screen settings; left column = 7 categories;
     right = sections+rows; Back/ESC returns; rows edit live; Save works from the
     overlay footer; `[IniWatch]` reload still applies.
  2. `reflectionMode` combo: change → vehicle reflections change next draw; Save →
     INI gets `reflectionMode=Off|Specular|Balanced|Full`; reset-to-default → `Full (3)`.
  3. `legacyFaithful`/`grassInstancing`/`normalMapPlayerOnly` toggle, right-click reset,
     "Changed only" filter, and Modified-settings list all behave like other rows;
     `tagsBuildingPipe` shows greyed read-only.
  4. Advanced > INI-only keys group lists the 6 documented keys with tooltips; no
     "missing kKeyDefaults" line for the new live rows in `skygfx_dbg.log`
     (`[Menu] defaults audit:` should no longer name `legacyFaithful`/`reflectionMode`/
     `legacyCompat`).
  5. Main > Effects no longer shows "UI look"; UI Settings still does.

## 6. Known edges (documented, not bugs)

- Q/E + L1/R1 tab cycling (`ImGuiMenu_PollTabInput`, debugmenu_ui — out of lane scope)
  still advances the main tab strip behind the overlay; the overlay's left column keeps
  its own `s_moreCat`, so nothing visible moves until Back.
- If the debug overlay is disabled (no ImGui frames while the menu is closed), the
  overlay flag survives a menu close/reopen (gapless reopen) — Back is one press away;
  with any other frame source running the gap guard resets to the main menu.
- Custom pane extras (Radiosity "GTA V (RAGE)" button, Lighting stats, noise regen, the
  More button itself) remain main-menu-only; the overlay renders the row registry, which
  contains every SETTING.
- `▸` cannot be used in the button label: the menu runs on ImGui's default ASCII font
  (project convention: "Font-safe ASCII" — see `menu_rows.cpp`), so the label is
  `More >`.

Footer: `Fix type: feature (GTA V-style settings menu + parity sweep) | Duration: ~50 min | Files: src/core/menu_settings.cpp, src/core/menu_sections.cpp, src/core/menu_core.cpp, docs/reports/menu-parity-gtav.md`
