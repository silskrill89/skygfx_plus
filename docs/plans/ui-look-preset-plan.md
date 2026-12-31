# UI look preset ("San Andreas look" / "GTA V look") — implementation plan

Status: docs-only plan. Lane: `doc-writer` (this lane). Write scope: this file only; no source, INI, build, or resource edits.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).
Companion (pending, do not block): `docs/reports/gta5-pause-menu-radar-research.md` (P1 GTA V frontend/minimap/radar study). This plan cites it as the evidence source for the GTA V radar shape and pause-navigation details; phase P3/P4 must consume its verified findings before code lands. If it contradicts an assumption here, the companion wins on GTA V behaviour facts; this plan wins on SkyGFX+ integration/compat constraints.

## User request (verbatim, outranks caller interpretation)

> inside of graphics settings add an item that when clicked lets you pick from presets: "San Andreas look" or "GTA V look" for all the UI — e.g. square map (GTA V-style radar) while rest stays SA, and on pause the menus copy how GTA V functions but themed like San Andreas for people more familiar with that or using a controller — that option built in.

Follow-up (verbatim, also binding):

> for testing make a setting in config ini to enable custom skinning and when enabled that menu option becomes apparent and then have another option that gives the preset name after = aka
> ui_preset = "V"

Follow-up 2 (verbatim, boot-test directive):

> have thats sad so when we wtest next tiem we boot to the gta v style mensu for the aprts we asked to repalce

Operational consequence (already applied by operator, not by this lane): live `E:\games\gtasa_skygfx_plus\skygfx.ini` was backed up and preseeded with `customSkinning = 1` and `ui_preset = "V"` inside `[SkyGfx]`. A config lane is adding those fields now (`int customSkinning; char/string uiPreset` in `skygfx.h` / `main_config.cpp`). This plan assumes those fields exist (or land in P0/U0).

## Framing / non-goals

- Default shipping behaviour is **`ui_preset = "SA"` (San Andreas, classic)** = today's behaviour. Existing users/configs unaffected (missing keys default to SA/classic; `customSkinning` defaults to 0).
- **Test boot directive:** the live test INI is preseeded to `customSkinning=1`, `ui_preset="V"` so the next boot shows the GTA V-style menu for the replaced parts. The code must honour `ui_preset` from INI at boot **even when `customSkinning==0` hides the row** (boot preset works independently of row visibility). `customSkinning` gates *visibility of the menu row*, not application of the preset.
- `V` / "GTA V look" is a **UI presentation preset**, not a gameplay/content port and not a Rockstar-asset import. It re-skins/re-layouts the SkyGFX+ settings surfaces and (opt-in) the in-game radar shape; it does not rename registry rows/keys, does not change effect semantics.
- Naming note (explicit): the in-tree V-wave currently landing is the GTA VI-bundle "Style Spec v1" (`vi-*` tokens, `docs/plans/gta6-look-menu-rearrangement-plan.md` / `docs/reports/gta6-menu-visual-research.md`). The user named the preset "GTA V look" / `"V"`. **Canonical mapping:** `ui_preset="V"` selects the V-style skin (the Style Spec v1 / vi-* GTA-V-flavoured skin being landed by the V-wave, themed with SA colours per D2). `ui_preset="SA"` selects the classic San Andreas skin. The plan uses "V look / GTA V look" for the user-facing name and "Style Spec v1 vi-* (V skin)" for the implementation token set; do not conflate with unrelated GTA VI product claims.
- "Themed like San Andreas..." = **GTA V-style navigation/function model + SA palette/typography/copy tone** (D2). The preset selects navigation/layout model; SA theme colours/fonts remain.
- No new D3D9 hook, no new texture/font atlas, no new screen index, no heap in draw paths, no per-frame alloc/log (project rules: `AGENTS.md`).

## Current-state anchors (read)

- Menu host/contract: `src/core/menu_native.cpp` (slot-4 page swap, 12-slot screen, 30 px pitch, hooks `0x57BA58` draw / `0x576FE0` process / `0x573680` switch; `kBrandTitle="SKYGFX PLUS"` `:53`, screen-27 row `ADVANCED SETTINGS` `:54`, stage2b receipt `:2546-2557`, `art pass` receipt `:3800-3803`).
- Native bridge ABI (ImGui-free): `src/core/menu_native.h` (`MenuRowEditKind`/`MERK_*`; `NativeBridge_*` incl. `RowEditKind/RowFormatNative/FinishRowEdit/MenuWriteMissingIniKeys/RowSyncChoice`).
- Section/row registry: `src/core/menu_sections.cpp` (29 `MenuSection`s `s_menuSections[]` `:79-182`, `kSectionCount` `:184`, 7-tab ImGui map `kImGuiTabMap` `:193-221`, 7 tool panes `kImGuiTools` `:222-243`; `DrawMainPane` in `debugmenu_ui.cpp`).
- Row kinds/steps/format: `src/core/menu_core.h` (`RowKind` incl. `RK_ENUM` `:36-50`, `MenuRowEditKind` `:96-107`, counts `:110-114`), `src/core/menu_core.cpp`.
- Settings rows: `src/core/menu_settings.cpp` (row macros `:56-98`, `G("Main","Effects")` `:130+`, `G("General","PC Quality-of-Life")` `:1210-1255`; `vanillaMode` onEdit shim `:1226-1235`).
- Config/persist: `src/skygfx.h` (`Config` ends with `shadowBiasModel/Lift/Slope` `:1045-1053`; `legacyFaithful` `:1037`; `extern Config *config, configs[10]` `:1057-1061`).
- Config parse/save invariants: `src/core/main_config.cpp` (`legacyFaithful` parse+clamp `:2336-2340`, fresh-INI `:2674-2675`, ADD_IF_MISSING `:2748`, save `:3456`; clamp discipline `:185-289`).
- ImGui overlay: `src/core/debugmenu_ui.cpp` (Main pane `:922+`, `DebugMenu_ApplyTheme`, style receipt `[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1` `:1347-1350`).
- Radar/minimap hook surface: no existing `DrawRadar*` hook in `src/`; `src/rw/gta.cpp` WRAPPER/EAXJMP style `:76-92`. gta-reversed anchors (SA v1.0 US, **byte-verify before hook**): `CRadar::DrawRadarMask` `0x585700` (`Radar.cpp:1168`, circular quarter-circle triangle fans, 7 segments/corner, `rwPRIMTYPETRIFAN`) — primary square-map hook; `DrawRadarMap` `0x586880` (`:1543`); `DrawRadarSection` `0x586110` (`:1437`, rotates/clips to radar disc via `TransformRealWorldToTexCoordSpace`/`TransformRadarPointToScreenSpace`/`ClipRadarPoly`); `DrawRadarSectionMap` `0x586520` (`:1479`, **already rectangular**, menu-map path); `DrawRadarSprite` `0x585FF0`; `DrawRadarGangOverlay` `0x586650`; `TransformRadarPointToScreenSpace` `0x583480` (noted); `Limit`/`ClipRadarPoly` as needed; `CHud::DrawRadar` `0x58A330` (`Hud.cpp:1102`, orchestrator).
- V-wave / prior art: `docs/plans/gta6-look-menu-rearrangement-plan.md` (Style Spec v1, 8 cats/29 sections/361 rows/316 keys, 12-slot grid), `docs/reports/gta6-menu-visual-research.md` (vi-* tokens/geometry), `docs/reports/imgui-menu-gta6-align.md` (ImGui 7-tab view; V1/V2/V4 landed per follow-up), `docs/reports/native-menu-execution-report.md` (§3 inventory 29/361/316/57; §4 discrepancies), `docs/reports/settings-qol-parity-gaps.md` (§3 row-add contract).
- **Companion (landed):** `docs/reports/gta5-pause-menu-radar-research.md` — GTA V pause nav (L1/R1 `TriggerSwitchPane`, Cross accept / Circle back, `PM_COLUMNS` left/middle/right, instructional-buttons footer, Scaleform depth shift), GTA V rectangular minimap (mask/`MiniMapDesc`/`RenderPauseMap`), SA circular radar construction, hook-risk/cost table. (Its date-stamp bug is irrelevant.)

## V-wave state (integration constraint)

Current V-wave (GTA VI-bundle Style Spec v1) status as reported: **V1 tokens landed, V2 rows/bar/rail landed, V4 chrome landed; V5 in flight; V6–V12 pending**. The V skin is the vi-* Style Spec v1 look.

Integration rules:
- **Single-writer `menu_native.cpp` is serial** across V-wave and U-wave. No parallel edits to `menu_native.cpp`.
- Boot-to-V switch (P1-boot) must be placed **after V5 lands** (or after V4 if V5 is limited to non-conflicting areas) and **before/at V8 backdrop** so the switch selects between SA-classic and V-skin palettes while V6-V12 continue to land against tokenised draws. Exact ordering: land V5 -> land P1-boot (token switch) in `menu_native.cpp` serially -> continue V6/V7/V8... consuming the active skin tokens. If V8 (backdrop) lands first, P1-boot patches it to read tokens; either is acceptable but one writer at a time.
- `debugmenu_ui.cpp` is a separate writer from `menu_native.cpp` (can parallel with V-wave native work) but must coordinate with any V-wave ImGui pass.
- Do not fork V-wave token names; extend them with an SA-classic token set and a `UiSkin_Get()` selector.

## 1. Config — `customSkinning` + `ui_preset` (test-gate + preset)

### 1.1 Fields / keys (reference config-lane work)

A config layer lane is adding these now. The plan references these canonical names:

| Item | Value |
|---|---|
| Config field | `int customSkinning;` (append at END of `struct Config`, after `shadowBiasSlope` or after `uiLook` if present — append-only) |
| Config field | `char uiPreset[8];` (or project-equivalent small fixed string; append at END of struct). **Canonical stored values:** `"SA"` or `"V"` (NUL-terminated). |
| INI section/key | `[SkyGfx] customSkinning` = `0`/`1` |
| INI section/key | `[SkyGfx] ui_preset` = `"SA"` / `"V"` (quoted or unquoted; accept both) |
| Default (field/init) | `customSkinning = 0;` `uiPreset = "SA";` |
| Fresh-INI default | `customSkinning = 0` / `ui_preset = "SA"` |

Rationale: two-key design matches the follow-up exactly. `customSkinning` is the test visibility gate; `ui_preset` is the bootable preset name. Fixed char buffer avoids heap and matches the project style (no `std::string` in Config).

### 1.2 Accepted aliases / canonicalization

Canonicalize on read (case-insensitive, trim spaces/quotes):

| Input (aliases) | Canonical stored | Meaning |
|---|---|---|
| `"SA"`, `"sa"`, `"San Andreas"`, `"sanandreas"`, `"classic"`, `"0"`, empty/missing | `"SA"` | San Andreas classic/default look |
| `"V"`, `"v"`, `"GTA V"`, `"GTAV"`, `"gta5"`, `"gtav"`, `"1"` | `"V"` | GTA V look (V skin / Style Spec v1 vi-* tokens, SA-themed) |

Unknown value -> canonicalize to `"SA"` and emit one-shot `dbglog("[UISkin] bad ui_preset='%s' -> SA", raw)`.

Persist always as canonical `"SA"` or `"V"` (quoted in INI: `ui_preset = "V"`).

### 1.3 Parse / clamp / fresh-INI / save (anchors)

Follow `legacyFaithful` pattern for `customSkinning` and a bounded string read for `uiPreset`:

- **Parse** (`main_config.cpp` near `:2336-2340`): read `customSkinning` as int, clamp 0..1. Read `ui_preset` as string (`cfg.get("SkyGfx","ui_preset","SA")`), canonicalize into `c->uiPreset` (bounded copy, NUL). One-shot receipt: `dbglog("[UISkin] customSkinning=%d ui_preset=\"%s\"", c->customSkinning, c->uiPreset);` (one-shot per load via `dbglog_first("UISkin")` or log once; must be visible for boot test).
- **Fresh-INI default block** (`:2674-2675` area): `cfg.set("SkyGfx","; customSkinning: 0=hide UI look row (default), 1=show UI look row (testing)","");` `cfg.set("SkyGfx","customSkinning","0");` `cfg.set("SkyGfx","; ui_preset: SA=San Andreas (default), V=GTA V look","");` `cfg.set("SkyGfx","ui_preset","SA");`
- **ADD_IF_MISSING** (`:2748` area): add both keys (default `"0"` / `"SA"`).
- **saveConfigTo** (`:3456` area): `cfg.set("SkyGfx","customSkinning", std::to_string(c->customSkinning));` and `cfg.set("SkyGfx","ui_preset", std::string(c->uiPreset));` (canonical).
- **No migration** beyond ADD_IF_MISSING; missing => default SA / hidden row.

### 1.4 Legacy-faithful / vanilla / preset interaction

- `customSkinning` and `uiPreset` are **UI-only**. NOT in `applyLegacyFaithfulOverrides()` (`main_config.cpp:898-965`). NOT touched by Vanilla/Vanilla+QoL/ApplyPreset columns. `legacyFaithful` does not block the UI look.
- Row note must state: "UI presentation only; does not affect rendering, gameplay, or legacyFaithful."

### 1.5 Runtime apply / receipt

- Helper `UiSkin_ApplyFromConfig()` (or `UiLook_ApplyPreset(const char* preset)`): canonicalizes `config->uiPreset`, computes active skin (`SA` or `V`), applies skin tokens for native menu + ImGui theme, applies radar-square mode (§3c), emits change-only receipt `[UISkin] applied customSkinning=%d ui_preset="%s" skin=%s` (or keep the compact form `[UISkin] customSkinning=%d ui_preset="%s"` plus `[UILook] ...` — see §5; prefer one stable receipt line containing both keys).
- Called at: config load/refresh end (so boot honours INI even with row hidden), row onEdit, and live toggle. Not called by ApplyPreset.
- Idempotent, null-safe, no-op before menu/font ready except storing canonical value.

## 2. Settings row — location, visibility gating, wiring

### 2.1 Where it lives ("inside of graphics settings")

Canonical location: **Main section, `Effects` group**, top of the Main switchboard (`src/core/menu_settings.cpp` `G("Main","Effects")` around `:130-170`) so it appears in native **Main** category (graphics settings home) and ImGui **DISPLAY > Overview**. This satisfies "inside of graphics settings".

Row spec (registry row exists unconditionally; visibility is gated):

```cpp
static const char *kUiPreset[] = { "San Andreas (SA)", "GTA V (V)" };
// RK_ENUM (2 values). Bound to an int view of uiPreset OR to a small
// accessor pair; implementation chooses the cleanest binding that preserves
// the string ui_preset INI key. (See P1 note.)
rEn("ui_preset", "UI look", /*bound value*/, 0, 2, kUiPreset, uiPresetRowEdit,
    "UI presentation preset (testing gate: customSkinning). "
    "San Andreas = classic/current look (default). "
    "GTA V = GTA V-style navigation/layout cues (square radar, controller-friendly page tabs) "
    "skinned with San Andreas colours/fonts. UI only; does not affect rendering, gameplay, or legacyFaithful. "
    "Default SA keeps today's behaviour.");
```

### 2.2 Visibility gating (`customSkinning`)

**Requirement:** when `customSkinning==0` the row is hidden/absent from BOTH native and ImGui menus; when `1` it appears. `ui_preset` is still honoured from INI even when hidden.

Implementation (both surfaces):
- **ImGui** (`debugmenu_ui.cpp`/`menu_rows.cpp` draw path): skip drawing the row when `config && config->customSkinning == 0` AND row key is `ui_preset` (or a small `RowIsHiddenByTestGate(row)` predicate). The row remains in registry/counts; it is just not rendered.
- **Native menu** (`menu_native.cpp` page builder / row-skip logic): when building a section's visible rows, skip rows whose key is `ui_preset` and `customSkinning==0`. Cursor/selection must skip hidden rows (same as non-selectable handling). This affects *visible* row count per page but not the registry row count.
- **Pagination/row-count contract:** the registry remains the source of truth (361+1 row / 316+1 key after landing). Native `section check` receipts currently report `rows=<n>` for the section's registry rows; keep that meaning stable OR report `rows=<registry> visible=<n>` (prefer stable existing field; document). Hidden-row filtering happens at page-build time (same layer as group/desc handling), so 12-slot pagination is recomputed over visible entries only — **must be verified** (P1-boot acceptance). No crash/empty-page when the only change is the hidden row.
- **Row still applies at boot when hidden:** `UiSkin_ApplyFromConfig()` runs from config load regardless of `customSkinning`. The gate hides only the UI control.

### 2.3 Binding / onEdit

- Kind: `RK_ENUM` / `MERK_ENUM` (2 values, base 0). Display values `San Andreas (SA)` / `GTA V (V)`.
- Binding detail (implementation choice, pick one; document in landing report):
  - **A (preferred):** bind the enum to a transient int proxy (`s_uiPresetIdx`) synced from/to `config->uiPreset` string via `RowSyncChoice`/onEdit (same pattern family as `PresetChoice` sync rows: `NativeBridge_RowSyncChoice` handles named keys `menu_native.h:166-178`). Store canonical string in config; UI edits the proxy.
  - **B:** add a tiny `RK_ENUMSTR`-like handling — rejected (would change core kind counts). Do not do B.
- OnEdit `uiPresetRowEdit()`: clamp/sync index -> canonical string (`"SA"`/`"V"`), write `config->uiPreset`, call `UiSkin_ApplyFromConfig()`, persist via existing SaveSettings/saveConfig path used by row edits (confirm existing pattern; do not invent), emit `[UISkin] customSkinning=%d ui_preset="%s"`. SEH-safe, no heap.
- Also expose `customSkinning` as a hidden INI-only test key (no menu row required by user; the user asked for the INI key). Optional dev-only row may be added later but is not required.

### 2.4 Inventory / contract updates

Adds 1 registry row / 1 key (`ui_preset`). (`customSkinning` is INI/config-only, no row unless explicitly added — **do not add a row**; it is the gate key.)
- `menu_core.cpp` `kKeyDefaults`: add `{"ui_preset", 0.0f}` mapping to SA/default (or handle string default in reset path; prefer the existing default mechanism — for an enum proxy, default index 0 = SA).
- `RowNeedsRestart`: no.
- Step override count: unchanged.
- `MenuBuildEffectiveSummary` / diagnostics: include `customSkinning=` and `ui_preset=`.
- Update docs in P5: execution report inventory counts, settings-qol-parity-gaps, MASTER-TODO, imgui-menu-gta6-align.

## 3. What the setting drives (named sub-components)

### 3a. SkyGFX native menu skin (SA classic vs V skin)

Single `UiSkinTokens`/palette selector indexed by canonical preset (`SA`=0, `V`=1). No duplicated draw code paths.

| Aspect | `SA` San Andreas (default) | `V` GTA V look |
|---|---|---|
| Palette/tokens | **Classic SA** skin: the pre-V-wave / classic palette values (documented concrete values in P1-boot: e.g. classic blue/grey SA menu feel used before Style Spec v1, or the current baseline token snapshot). If "classic" equals the current shipped look before V-wave divergence, snapshot those values as `Skin_SA_Classic`. | **V skin**: Style Spec v1 vi-* tokens already landing in V-wave (`gta6-menu-visual-research.md`): `vi-night` ground, cream/lavender text, sunset rail, Pricedown title, 3 px sunset rail, wide bar — but SA-themed per D2. |
| Selection/focus | SA-classic selection (current arrow/bar behaviour as per classic skin). | V-skin wide cream bar + 3 px sunset rail (A16/V2 spec), no page-row arrow. |
| Typography | Current FONT_MENU/Pricedown scheme; classic scales. | Same faces (SA-themed), V-skin scales per spec. |
| Backdrop | SA-classic backdrop. | V-skin dusk/night backdrop (V8) tokenised. |
| Header/chrome | Breadcrumb/read-only strip. | V-style prominent tab/category strip (V4/V6) tokenised. |
| Branding/copy | `SKYGFX PLUS` / `ADVANCED SETTINGS` unchanged. | Unchanged. No GTA V/VI/Rockstar logos. |

Implementation anchor: `menu_native.cpp` draws read tokens from selector `UiSkin_IsV()` (`ui_preset=="V"`). Keep 12-slot geometry, action ids, sound contract, hook set, slot-4 swap untouched.

### 3b. ImGui overlay theme follows same look

- `DebugMenu_ApplyTheme` (`debugmenu_ui.cpp`) selects palette by `UiSkin_IsV()` / `config->uiPreset`: SA => classic palette, V => style-v1 vi-* palette (current V-wave look).
- Receipt keeps `style spec=style-v1` grep-stable and adds `ui_preset=%s customSkinning=%d` fields.

### 3c. Radar/map shape — V look = square/rectangular radar

High-risk, default-off in effect unless `ui_preset=="V"`. Hook install gated by byte-verify; runtime behaviour gated by active preset. (Source: companion `docs/reports/gta5-pause-menu-radar-research.md` §2, §5.)

**SA current (verified, gta-reversed):** `DrawRadarMask` (0x585700) builds the circular mask as 4 quarter-circle triangle fans (7 segments/corner, `cos/sin` arc) transformed via `TransformRadarPointToScreenSpace` and drawn with `RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, ...)`. `DrawRadarSection` (0x586110) rotates/clips map sections to the radar disc (`CachedRotate*`, `ClipRadarPoly`, `TransformRealWorldToTexCoordSpace` -> screen coords). `DrawRadarSectionMap` (0x586520) is already rectangular (menu-map path). `CHud::DrawRadar` (0x58A330) orchestrates. Sprites/blips use `DrawRadarSprite` (0x585FF0) + `Limit`/transform.

**GTA V target (companion §2.1):** rectangular/rounded-rect HUD minimap, mask-driven (`MINIMAP_VALUE_*_MASK/_BLUR`, per-mode `MiniMapDesc` position/size/align); pause/custom map is a positioned/scaled rect (`RenderPauseMap(vPos,vSize,...)`).

**What "square map" means for SA (concrete):**
1. **Mask (primary, cheapest real hook):** replace `DrawRadarMask` circle-fan with an axis-aligned rect (or rounded-rect approximation via fewer verts) in radar screen space. Keep render states/z/alpha compatible.
2. **Clip/geometry:** adjust `ClipRadarPoly` / radar-disc assumptions so map sections clip to a rectangle, not a circle. `TransformRadarPointToScreenSpace` may need aspect/shape-aware mapping for a non-1:1 circle assumption.
3. **Blips/sprites:** `DrawRadarSprite`/`Limit`/blip/range/gang-overlay transforms must clip to the new rect bounds.
4. **Rotation decision:** keep SA rotation but clip to rectangular bounds (v1), or fixed-north rectangular (defer). v1 = keep rotation.
5. **Menu map:** leave `DrawRadarSectionMap` path alone (already rectangular).

**Hook candidates (ranked, byte-verify each):**
1. `CRadar::DrawRadarMask` `0x585700` — **primary** (smallest blast radius; mask shape only). Risk: High (render-state/shape primitive change) but isolated.
2. `CRadar::DrawRadarSection` `0x586110` — needed if clipping artifacts remain after (1). Risk: High (math/clip correctness).
3. `TransformRadarPointToScreenSpace` `0x583480` / `Limit` / `ClipRadarPoly` — only if rect bounds wrong. Risk: High (affects blips/sprites/gang overlay).
4. `CHud::DrawRadar` `0x58A330` — orchestration fallback / wrapper. Risk: Medium (central HUD path).
5. `CRadar::DrawRadarMap` `0x586880` — composition hook (last resort). Risk: High.
6. `CRadar::DrawRadarSprite` `0x585FF0` — blip placement/clip fixup only. Risk: Medium.

**v1 implementation scope (cheap->medium):** do (1) mask rect replacement + minimal (2) clip guard if needed. Do NOT rewrite section math/rotation in v1 unless mask-only shows obvious clipping artifacts; document artifact. Cosmetic-only rect frame overlay is the cheap fallback if hook proves unstable.

**Safety:** byte-verify prologue on local `E:\games\gtasa_skygfx_plus\gta_sa.exe` before enabling (P0/U1). Mismatch => fail closed, receipt `[UISkin] radar hook skipped reason=prologue_mismatch`. HUD-only guard: not in menu map / fullscreen map / pause-map unless verified safe. SEH-fenced, no heap, no per-frame log; one-shot install receipt. Live toggle by reading config preset (cheap branch).

### 3d. Pause/menu behaviour — V-style function, SA-themed

Owned scope = SkyGFX native settings menu (pause > Options > Display Setup > Advanced). SA global pause menu not rewritten. (Source: companion §1, §3, §4.)

**GTA V model (companion, verified in P1):** Scaleform frontend; columnar `PM_COLUMNS` (left/middle/right); tab switching via `PAD_LEFTSHOULDER1/RIGHTSHOULDER1` -> `TriggerSwitchPane(±1)` with wrap, locked-tab skip, `MENU_PANE_MOVEMENT_INTERVAL_SHORT` pacing; while menucepting only shoulders accepted. Accept = `PAD_CROSS` -> `MENU_SHIFT_DEPTH(kMENUCEPT_DEEPER)`; Back = `PAD_CIRCLE` -> `MENU_SHIFT_DEPTH(kMENUCEPT_SHALLOWER)` (context sound BACK/RESUME). Depth shift is Scaleform-mediated (`MENU_SHIFT_DEPTH` / `MENU_SHIFT_DEPTH_PROCESSED`). Rows are data-slot/column based with explicit scroll/highlight (`SET_COLUMN_HIGHLIGHT`, `SET_COLUMN_SCROLL`). Instructional buttons are a dedicated movie layer (context-driven). Visual slide/fade is mostly Scaleform-side.

**SA constraint:** our menu is native CFont/DrawRect, 12-slot table, slot-4 page swap, action ids 102/5/2/20, no Scaleform. We approximate behaviour/layout cues only.

| Behaviour | SA (default) | V look (v1, native approximation) |
|---|---|---|
| Top navigation | Read-only breadcrumb/tab strip (current). | Active visual tab strip for categories (GTA V-like tabs). Q/E (+ mouse tab click) cycles categories on root/category pages. Gamepad shoulder (L1/R1) **only after** D4 confirms no conflict with SA menu input; while tab-cycling input is handled, do not swallow unrelated inputs (GTA V menucepting-only-shoulders rule is NOT directly portable). No row-action contract change. |
| Page layout | 12-slot list, 30 px pitch, centred More/Back. | Same 12-slot/pitch/budget. V-style focus block (§3a). No PM_COLUMNS/Scaleform panes. |
| List/selection/scroll | Up/Down wrap skipping SKIP(20), 200ms L/R repeat, More/Back pagination. | Same. Keep wrap + explicit More/Back (maps to GTA V scroll/highlight feel without free-scroll). |
| Controller friendliness | Existing Up/Down/Accept/Back. | Focus skips non-selectable rows (already true); repeat-accel (A14) kept; tab-cycle keys guarded. |
| Back/confirm flow | Unchanged press-twice, Back stack, vanilla sounds. | Unchanged (do NOT import GTA V savegame/export/menucept edge-case semantics). |
| Footer prompts | `DisplayHelperText` / GXT. | Same mechanism; neutral/V-style text colour only. No Scaleform instructional-buttons movie. |
| "Themed like San Andreas" | n/a | SA colours/fonts/copy/`GRAPHICS`/`SKYGFX PLUS` preserved (D2 overrides companion's neutral GTA V palette suggestion). |
| SA global pause menu outside SkyGFX | Untouched. | Untouched in v1. Radar square is the only global HUD change (HUD-only). |

v2 (deferred): deeper GTA V-style horizontal pane model, only after companion confirms and input risk accepted. No Scaleform clone, no new render targets, no external fonts.

## 4. Phases (P0..P5) — includes boot-to-V minimal first lane

### P0 — Spec lock / config-field reference / companion consumption

- **Files:** this plan; companion `docs/reports/gta5-pause-menu-radar-research.md` (read); reference config-lane patch (skygfx.h/main_config.cpp) as U0.
- **Work:** confirm config field names/types landed (`int customSkinning; char uiPreset[8]` or equivalent). Byte-verify radar prologue `0x585700`. Resolve D1-D6. Freeze SA-classic token snapshot (current pre-switch values).
- **Acceptance:** D1-D6 resolved; field names confirmed; hook address verified or explicitly deferred.

### P1-boot — "Boot-to-V minimal" (FIRST CODE LANE, next-boot critical)

**Goal:** with the live preseeded INI (`customSkinning=1`, `ui_preset="V"`) the next boot shows the V-style menu for the replaced UI parts that are already implemented, without waiting for P3/P4. Game does not crash.

- **Depends on:** V5 landed (or coordinated insertion point), U0 config fields present. Single-writer `menu_native.cpp` serial.
- **Files:** `src/core/main_config.cpp` (apply UiSkin_ApplyFromConfig at load/refresh; ensure ui_preset honoured even when customSkinning==0), `src/core/debugmenu_ui.cpp` (theme selects SA-classic vs V-skin by `uiPreset`; row-visibility gate for `ui_preset` row by `customSkinning`), `src/core/menu_settings.cpp` (row + onEdit + sync, visible only when customSkinning==1), `src/core/menu_rows.cpp` or ImGui draw filter (hide row when customSkinning==0), `src/core/menu_core.cpp` (default), `src/core/menu_sections.cpp` (summary), `src/core/menu_native.cpp` (skin token selector: SA-classic vs V-skin; row hide in page build; page-open receipt includes ui_preset). No radar hook in this phase.
- **Behaviour:**
  - `customSkinning==0` => UI look row hidden in native + ImGui; `ui_preset` still applied from INI (boot preset honoured).
  - `customSkinning==1` => row visible; user can switch SA/V live.
  - `ui_preset=="V"` => V skin (Style Spec v1 vi-* tokens / V-wave landed visuals) active.
  - `ui_preset=="SA"` => SA-classic skin active (documented classic values; byte-identical to intended classic baseline).
- **V-wave integration:** P1-boot inserts a skin selector under the token layer V1/V2/V4 already use. V6-V12 continue landing by writing to/reading from the active token set. Ordering: **after V5, before V8 backdrop** (preferred) so backdrop is tokenised once. If V8 already landed, P1-boot converts its constants to tokens in the same serial window.
- **Receipts:** `[UISkin] customSkinning=1 ui_preset="V"` on boot (one-shot). `[UISkin] applied customSkinning=%d ui_preset="%s"`. ImGui receipt includes `ui_preset=%s customSkinning=%d`.
- **Build gate:** `python tools/fast_build.py --fastest` (retry transient locks).
- **Acceptance (next boot):** with preseeded INI (`customSkinning=1`, `ui_preset="V"`), game boots, log shows `[UISkin] customSkinning=1 ui_preset="V"`, SkyGFX native menu and ImGui show V skin, no crash, screenshots captured. With `customSkinning=0` row is hidden but preset still applied. With `ui_preset="SA"` classic skin shows.

### P2 — Native/ImGui skin polish + SA-classic token completeness

- **Files:** `menu_native.cpp` (serial), `debugmenu_ui.cpp`, shared token header only if ImGui-free/native-safe.
- **Work:** complete SA-classic token set (all draw paths tokenised: backdrop/title/bar/tab/footer/status), ensure V-wave V6-V12 draw sites use selector. No geometry/contract changes.
- **Build gate:** `--fastest`.

### P3 — Radar square hook (V look) — after P0 byte-verify

- **Files:** `src/core/radar_hooks.cpp` (new) + hook install in `main.cpp`/`main_hooks.cpp` + vcxproj/filters. Add WRAPPER/EAXJMP in `src/rw/gta.cpp` only if needed.
- **Work (per companion §2.3/§5):** v1 = hook `CRadar::DrawRadarMask` `0x585700` (primary) to draw rectangular mask in radar screen space when active preset is V and HUD radar context; keep SA rotation, skip original circle fan. If clipping artifacts: add guarded rect clip in `ClipRadarPoly`/section path (v1.1, same phase gate) — do not start with DrawRadarSection rewrite. Fallback cosmetic-only rect frame (no math change) if unstable.
- **Byte-verify:** confirm prologue bytes on `E:\games\gtasa_skygfx_plus\gta_sa.exe` (SA 1.0 US) before install; record bytes in report. Mismatch => fail closed.
- **Safety:** HUD-only (not pause/menu/fullscreen map); SEH; no per-frame log; one-shot install receipt; cheap preset branch per call.
- **Build gate:** `--fastest`.
- **Note:** visible on next boot only after this phase lands (radar is not part of V1-V5 menu skin).

### P4 — GTA V-style navigation/tabs (menu function) — serial menu_native.cpp

- **Files:** `menu_native.cpp` only (serial; after P2/V-wave slot available).
- **Work (per companion §1):** active category tab strip (maps GTA V top-tab mental model onto existing `kCats`); Q/E + mouse tab click cycles categories on root/category pages (wrap, skip locked/invalid — mirrors `TriggerSwitchPane` intent but native). Keep SA semantics: existing Accept/Back/ESC, no Scaleform depth-shift, no menucepting gate. Gamepad L1/R1 shoulder only after D4 byte/input-conflict check (GTA V uses L1/R1 but SA menu bindings may conflict). Footer remains `DisplayHelperText`.
- **No-go:** no PM_COLUMNS panes, no Scaleform, no new action ids, no slot/pagination change.
- **Build gate:** `--fastest`.

### P5 — Docs / inventory / verification

- **Files:** `docs/reports/native-menu-execution-report.md`, `docs/reports/settings-qol-parity-gaps.md`, `docs/reports/imgui-menu-gta6-align.md`, `docs/MASTER-TODO.md`, this plan.
- **Work:** reconcile counts (row+1 key+1; `customSkinning` key-only), receipts, boot-test evidence.

## 5. "Parts we asked to replace" — mapping & boot visibility

| Part (user asked to replace) | Phase | Implemented by | Visible on next boot (with preseeded `customSkinning=1 ui_preset="V"`) after... |
|---|---|---|---|
| GTA V look for SkyGFX pages (native + ImGui skin: colours/bar/rail/chrome/typography) | P1-boot (+ V-wave V1/V2/V4/V5/V6-V8/...) | V-wave landed tokens + P1-boot selector | **P1-boot lands** (uses already-landed V1/V2/V4/V5 visuals). Further polish appears as V6-V12 land. |
| Pause-menu GTA V-style navigation/tabs (active tab strip, category cycling, controller-friendly) | P4 (visual tab prominence partly in V4/V6) | P4 `menu_native.cpp` serial | **P4 lands**. P1-boot gives V skin but tab *cycling/function* comes in P4; V4/V6 may already make tabs look prominent. |
| Square/rectangular radar (GTA V-style minimap) while rest stays SA | P3 | radar hook | **P3 lands** (byte-verified). Not visible from menu-skin-only work. |
| UI row gating (`customSkinning` shows row; `ui_preset` bootable) | P1-boot | config+menu rows | **P1-boot lands**. |
| SA-classic fallback (`ui_preset="SA"` / missing keys) | P1-boot | selector + defaults | **P1-boot lands**. |

**Next-boot minimum for the stated test:** land P0/U0 (config fields) + P1-boot. That gives V-skin menus and the gated row behaviour. Radar square and tab-cycling function follow in P3/P4.

## 6. Receipts

- `[UISkin] customSkinning=%d ui_preset="%s"` (one-shot on load; boot-test critical).
- `[UISkin] applied customSkinning=%d ui_preset="%s"` (change-only apply).
- `[UISkin] bad ui_preset='%s' -> SA` (one-shot on bad value).
- `[UISkin] radar hook installed ok=%d addr=0x585700` / `... skipped reason=prologue_mismatch|not_v` (one-shot).
- `[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1 ui_preset=%s customSkinning=%d` (extend existing; keep grep-stable prefix).
- `[NativeMenu] art pass ... ui_preset=%s` (optional extension) and/or `[NativeMenu] nav gta5_tabs=%d`.
- Existing receipts remain (`stage2b installed ... sections=29`, `section check`).

## 7. Acceptance checklist

- [ ] Default/missing keys: `customSkinning=0`, `ui_preset="SA"`, classic/SA look, no radar hook, row hidden.
- [ ] Live test INI (`customSkinning=1`, `ui_preset="V"`) boots to V skin; log contains `[UISkin] customSkinning=1 ui_preset="V"`.
- [ ] `ui_preset` honoured at boot even when `customSkinning==0` (row hidden but preset applied).
- [ ] `customSkinning=1` makes the `UI look` row apparent in native Main and ImGui DISPLAY>Main/Overview; `customSkinning=0` hides it in both.
- [ ] `ui_preset="V"` / `"SA"` round-trips (canonicalized, persisted) and applies live.
- [ ] SA look: no regression / classic baseline.
- [ ] V look: V-style skin (vi-* Style Spec v1) themed with SA colours/fonts; no Rockstar/GTA logos; no mod branding.
- [ ] V look radar (P3): rectangular/square, HUD-only, no crash; SA restores circle.
- [ ] V look tabs (P4): active tab strip, Q/E/mouse category cycle, no row-action contract change.
- [ ] 12-slot grid / 30 px pitch / hover band / action ids / slot-4 swap / hooks unchanged.
- [ ] No per-frame heap/log; SEH around hook body; CFont state restored.
- [ ] `kKeyDefaults`/reset path yields SA default.
- [ ] Build: `python tools/fast_build.py --fastest` green.

## 8. Rollback

- Immediate: set `ui_preset="SA"` (and/or `customSkinning=0`) in INI. All V behaviours gated by active preset.
- Code rollback: P4 -> P3 -> P2 -> P1-boot -> P0. P3 hook is the only global HUD change; keep behind preset gate.
- Struct rollback: keep appended fields; default to SA/0.

## 9. Risks

- **V-wave / menu_native.cpp contention** (high): single writer. Mitigation: serialise P1-boot/P2/P4 around V5-V12 slots.
- **Naming confusion (GTA V vs GTA VI V-wave)** (medium): preset is user-named "V"/GTA V look but implemented on Style Spec v1 vi-* tokens. Mitigation: this plan's mapping table (§framing) is authoritative; receipts print the canonical preset.
- **Row-hiding vs row-count contract** (medium): hidden row changes visible count but registry count. Mitigation: hide at page-build/render filter; recompute pagination over visible entries; keep registry count stable; verify no empty page.
- **Radar hook prologue drift / address correctness** (high): gta-reversed addresses are SA 1.0 US reference, not runtime-proof for every binary. Mitigation: byte-verify prologue on local `gta_sa.exe` before install (U1/P0); fail closed + SEH.
- **Radar mask/clip artifacts** (high): SA radar is circular by construction (quarter-fan mask + `ClipRadarPoly` disc assumptions). Rect mask alone may clip/leave artifacts at edges, blips, gang overlay, rotated sections. Mitigation: v1 = mask-only (`0x585700`) first; add guarded rect-clip fixup only if needed; keep HUD-only; cosmetic rect-frame fallback if unstable (companion §2.3/§5).
- **Radar scope bleed** (medium): must not break menu map/pause map/fullscreen map. Mitigation: guard by HUD-radar context; `DrawRadarSectionMap` (menu map, already rectangular) untouched.
- **Input conflict for tab cycling** (medium/high): GTA V uses L1/R1 shoulders (`TriggerSwitchPane`); SA menu has different bindings. Mitigation: Q/E/mouse first; L1/R1 only after input-hook conflict check on Advanced screen (D4). Do not import GTA V menucepting gate.
- **Scope creep into SA global pause menu / Scaleform clone** (high): v1 limited to SkyGFX menu surface + HUD radar. No Scaleform, no PM_COLUMNS panes, no new render targets/fonts.
- **Preset interactions** (low): ui_preset not in ApplyPreset columns.

**Cost split (companion §5.3, governs scope):** Cheap=P1-boot/P2 skin tokens, row gating, tab text styling, footer colour, optional cosmetic rect frame. Medium=P3 mask+clip hook, P4 tab cycling input. Costly/avoid=Scaleform clone, blurred live-scene backdrop, new font atlas, pixel-perfect GTA V submenu content.

## 10. Open decisions (recommendations)

- **D1 — Scope of "pause menu functions like GTA V".** *Rec:* v1 = V-style nav/function inside SkyGFX native settings menu + SA theme, plus square radar HUD; do NOT rewrite SA global pause menu.
- **D2 — "Themed like San Andreas" for V look.** *Rec:* V layout/navigation model + SA colour/font/copy skin.
- **D3 — Radar sub-toggle.** *Rec:* no separate row in v1; radar square implied by `ui_preset=="V"`. Internal guard `UiSkin_WantsSquareRadar()`.
- **D4 — Controller tab cycling.** *Rec:* Q/E + mouse tab click in v1; gamepad shoulder after confirming no SA-menu conflict. Companion confirms GTA V uses `PAD_LEFTSHOULDER1/RIGHTSHOULDER1 -> TriggerSwitchPane(±1)` (wrap, locked-tab skip) but also has menucepting gates not portable to SA; SA input-hook must be checked for binding conflicts before enabling L1/R1.
- **D5 — ImGui 7-tab structural change.** *Rec:* none; palette follows ui_preset only.
- **D6 — Row label / binding.** *Rec:* row label `UI look`, enum `San Andreas (SA)` / `GTA V (V)`, bound via int proxy synced to `config->uiPreset` string (PresetChoice-sync pattern), key `ui_preset`.

## 11. Agent dispatch manifest (U0..U10)

Single-writer rule: **`src/core/menu_native.cpp` serial** (one agent at a time; also serialised against V-wave).

| ID | Phase | Scope / task | Files (write) | Depends on | Validation (assigned only) |
|---|---|---|---|---|---|
| U0 (config lane, parallel/done) | P0 | Add `int customSkinning; char uiPreset[8];` to Config; parse/clamp/canonicalize; fresh-INI/ADD_IF_MISSING/save; boot receipt `[UISkin] customSkinning=%d ui_preset="%s"`. | `src/skygfx.h`, `src/core/main_config.cpp` | none | `--fastest` |
| U1 | P0 | Byte-verify `CRadar::DrawRadarMask 0x585700` primary (+ `DrawRadarSection 0x586110`, `TransformRadarPointToScreenSpace 0x583480`, `CHud::DrawRadar 0x58A330` fallback) prologue/bytes on local `gta_sa.exe`; record in plan/report; confirm HUD-only guard point. Resolve D1-D6. | this plan (append P0 lock only) | companion (landed) | read bytes; no build |
| U2 | P1-boot | Wire `UiSkin_ApplyFromConfig()` at load/refresh (honour ui_preset even when customSkinning==0); add canonicalizer helper; no row hide here. | `src/core/main_config.cpp` (+ small header if needed) | U0 | `--fastest` |
| U3 | P1-boot | Registry row (enum proxy) + onEdit sync to string + key default + effective-summary lines (`customSkinning`, `ui_preset`); row visible only when customSkinning==1. | `src/core/menu_settings.cpp`, `src/core/menu_core.cpp`, `src/core/menu_sections.cpp`, `src/core/menu_rows.cpp` | U0/U2 | `--fastest` |
| U4 | P1-boot | ImGui palette selector SA-classic vs V-skin; hide row when customSkinning==0; receipt extension. | `src/core/debugmenu_ui.cpp` | U3 | `--fastest`; grep receipt |
| U5 | P1-boot | Native skin token selector (SA-classic vs V-skin) + row-hide filter in page build + receipt field. **Serial owner menu_native.cpp.** | `src/core/menu_native.cpp` | U2; V5 landed | `--fastest`; boot with preseeded INI |
| U6 | P4 | Native active tab strip + Q/E/mouse category cycling (wrap, skip locked/invalid) for V look; L1/R1 only after D4 conflict check. **Serial owner menu_native.cpp.** | `src/core/menu_native.cpp` | U5, D4 | `--fastest`; manual nav |
| U7 | P3 | Radar square hook: `DrawRadarMask 0x585700` rect mask (primary), optional clip fixup if artifacts; SEH + HUD-only guard + receipts. | `src/core/radar_hooks.cpp` (new), `src/core/main.cpp` or hook install site, `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters` | U1, U0 | `--fastest`; manual HUD |
| U8 | P2 | Token-completeness polish for both skins after V6-V12. **Serial owner menu_native.cpp.** | `src/core/menu_native.cpp` | U5, V6-V12 slots | `--fastest` |
| U9 | P5 | Docs/counts/receipts/boot-test evidence. | docs listed in P5 | U3-U7 | doc check |
| U10 | P5 (Orchestrator-gated) | Next-boot verification with preseeded live INI. | none (report only) | U4/U5 (+U7/U6 as landed) | manual run; log grep |

Parallelism: U0 done/parallel. U2->U3->U4 can be partly parallel (different files) but U3 defines row key used by U4/U5. U7 parallel with U4/U5 (no menu_native.cpp). U5/U6/U8 serial against each other and against V-wave.

## 12. Companion report (`docs/reports/gta5-pause-menu-radar-research.md`) — LANDED

Landed 2026-12-25 (doc). Provides: (1) GTA V pause nav model (L1/R1 `TriggerSwitchPane`, Cross accept/Circle back, `PM_COLUMNS` L/M/R, instructional-buttons movie, Scaleform depth-shift, menucepting rules) with verified P1 identifiers; (2) GTA V rectangular minimap (mask-driven `MiniMapDesc`/`RenderPauseMap`) vs SA circular radar (`DrawRadarMask` quarter-fan, `DrawRadarSection` disc clip, `DrawRadarSectionMap` already rect) with hook addresses; (3) cheap/medium/costly split; (4) SA-must-not-change scope. Findings folded into §3c/§3d/§4/§9/§10. Date-stamp bug in companion is irrelevant. Remaining provisional item: P0 byte-verify on local exe (U1).

## Suggested landing order (boot-test first)

**U0 (config fields) -> P1-boot (U2/U3/U4/U5 serialised around V5) -> P2 token polish / V6-V12 continue -> P4 nav tabs -> P3 radar hook -> P5 docs/verify.** This lands the preseeded-INI boot-to-V test as early as possible.

## P0 lock addendum

- 2026-12-25: Plan updated for `customSkinning` (visibility gate, default 0) + `ui_preset` (`"SA"`/`"V"`, default `"SA"`, canonicalized) per user follow-ups. Live test INI preseeded (`customSkinning=1`, `ui_preset="V"`). Config lane U0 adding fields. P1-boot defined as first code lane after V5 to honour boot preset for next test. Radar prologue byte-verify still required before P3 (U1).
- 2026-12-25: Companion `docs/reports/gta5-pause-menu-radar-research.md` landed; folded concrete hook candidates (`DrawRadarMask 0x585700` primary, `DrawRadarSection/ClipRadarPoly` fixup, `CHud::DrawRadar 0x58A330` orchestrator; `DrawRadarSectionMap 0x586520` already rectangular), GTA V nav model (L1/R1 TriggerSwitchPane, Cross/Circle, PM_COLUMNS, instructional-buttons), cost split, and SA-must-not-change constraints into §3c/§3d/§4/§9/§10. Date-stamp bug irrelevant. U1 byte-verify on local exe remains the P0 gate for P3.

## P0 lock addendum (U1) — 2026-12-25

**Status:** byte-verify complete (docs-only). See full evidence: `docs/reports/ui-look-u1-radar-byteverify.md`.

### Exe / mapping (verified)

- Target: `E:\games\gtasa_skygfx_plus\gta_sa.exe` (14,383,616 B, PE timestamp `0x427101ca`, ImageBase `0x400000`, entry RVA `0x424570`).
- **Not clean vanilla:** `.HOODLUM` section present + duplicate `.text`/`.data` + packed/protected layout. However, the radar/HUD VAs map into the first `.text` (`VAddr 0x1000 RawPtr 0x400`) and on-disk bytes decode as plausible SA 1.0 US code.
- VA→fileoff (RVA = VA-0x400000; off = 0x400 + (RVA-0x1000)): DrawRadarMask 0x585700→0x184B00, DrawRadarSection 0x586110→0x185510, TransformRadarPointToScreenSpace 0x583480→0x182880, CHud::DrawRadar 0x58A330→0x189730, DrawRadarSectionMap 0x586520→0x185920, DrawRadarSprite 0x585FF0→0x1853F0 (all `.text`).

### On-disk bytes / prologue plausibility (verified)

- `CRadar::DrawRadarMask` 0x585700 (32B): `55 8B EC 83 E4 F8 83 EC 6C A1 24 7B C9 00 53 56 57 6A 00 6A 01 C7 44 24 20 00 00 80 BF C7 44 24` -> `push ebp; mov ebp,esp; and esp,-8; sub esp,0x6C; mov eax,[0xC97B24]; push ebx/esi/edi; push 0; push 1; mov [esp+0x20],0xBF800000`. **Plausible/matches expected MSVC aligned prologue.** Cross-confirmed: `CRadar::DrawRadarMap` 0x586880 contains `E8 74 EE FF FF` = `call 0x585700`.
- `CRadar::DrawRadarSection` 0x586110: `81 EC 30 01 00 00 53 55 ...` (`sub esp,0x130; push ebx; push ebp; ...`) — plausible large-frame prologue.
- `CRadar::TransformRadarPointToScreenSpace` 0x583480: `A0 A1 67 BA 00 ... test al,al ... je` — reads `FrontEndMenuManager.m_bDrawingMap` (0xBA67A1), semantic match.
- `CHud::DrawRadar` 0x58A330: `A1 CC A7 96 00 83 EC 34 83 F8 01 ... 83 F8 02 ...` — reads `CGame::currArea` (0x96A7CC), guards area 1/2, semantic match.
- `CRadar::DrawRadarSectionMap` 0x586520: bounds-checks section index 0..11 — plausible.
- `CRadar::DrawRadarSprite` 0x585FF0: reads `m_bDrawingMap` (0xBA67A1) then branches — semantic match.

### 5-byte JMP safety @ 0x585700 — **NOT SAFE** (instruction boundary)

Decoded boundaries: `+0 55 push ebp (1)` | `+1 8B EC mov ebp,esp (3)` | `+3 83 E4 F8 and esp,-8 (6)` | `+6 83 EC 6C sub esp,0x6C (9)`. A 5-byte `E9 rel32` overwrites `55 8B EC 83 E4` and **splits** the 3-byte `and esp,-8` (orphan `F8`). **Minimum safe detour = 6 bytes** (`E9 rel32 90`, covers first 3 instructions exactly) with trampoline replaying stolen 6 bytes + `JMP 0x585706`. 9-byte also possible. Do not use a blind 5-byte patch.

### Hook strategy (locked recommendation)

- Primary hook: `CRadar::DrawRadarMask` 0x585700 (only caller = `CRadar::DrawRadarMap` 0x586880 HUD path; DrawRadarSectionMap/menu map does not call it).
- Runtime gate (fail-closed): `VerifySiteBytes(0x585700, {55 8B EC 83 E4 F8 83}, 6/7, "UISkin.DrawRadarMask.prologue")` before install. On mismatch/unreadable: skip hook, one-shot receipt `[UISkin] radar hook skipped reason=prologue_mismatch`, leave vanilla mask.
- Install 6-byte detour (`E9 rel32 90`); trampoline = stolen 6 bytes + `JMP 0x585706`. (If using plugin-sdk `InjectHook(PATCH_JUMP)`, ensure trampoline is instruction-aware for >=6 bytes; do not rely on 5-byte steal.)
- Hook body: if `!UiSkin_WantsSquareRadar()` OR `FrontEndMenuManager.m_bDrawingMap` is true (0xBA67A1) -> trampoline/original. Else draw axis-aligned rect mask in radar screen space (replicate render-state setup; rect primitive instead of 4 quarter-circle TRIANGLEFANs), restore `ALPHATESTFUNCTIONGREATER`, `ret`. SEH-fenced, no heap, no per-frame log. v1.1 only if artifacts: guarded rect clip fixup after byte-verify.
- Because the exe is Hoodlum-repacked (not proven-vanilla), **runtime in-memory VerifySiteBytes is the real gate**; on-disk bytes are supporting evidence only.

### HUD-only guard point (verified)

- Chain: `CHud::DrawRadar (0x58A330) -> CRadar::DrawMap -> (mapShouldDrawn) CRadar::DrawRadarMap (0x586880) -> CRadar::DrawRadarMask (0x585700)`. `DrawRadarMask` has no other callers (gta-reversed xref). Menu map uses `DrawRadarSectionMap` (0x586520), not DrawRadarMask.
- `mapShouldDrawn` (gta-reversed): `!CGame::currArea && player->GetAreaCode() == AREA_CODE_NORMAL_WORLD && FrontEndMenuManager.m_nRadarMode != 1`.
- **Primary defensive guard:** `FrontEndMenuManager.m_bDrawingMap == false` (byte at 0xBA67A1, base 0xBA6748; confirmed by on-disk reads in TransformRadarPointToScreenSpace/DrawRadarSprite and gta-reversed). Menu map sets it true.
- Secondary/informational: `m_bMenuActive` 0xBA67A4 (menu active), `m_bMapLoaded` 0xBA67C0, `CGame::currArea` 0x96A7CC. Prefer `m_bDrawingMap` for HUD-vs-menu-map distinction.

### D1–D6 disposition (U1 recommendation)

- **D1 (scope): lock to plan rec.** v1 = V-style nav/function inside SkyGFX native settings menu + SA theme, plus square HUD radar; do NOT rewrite SA global pause menu. (GTA V pause is Scaleform/menucept depth model — not portable.)
- **D2 (SA-themed): lock to plan rec.** V layout/navigation model + SA colour/font/copy skin (matches user follow-up).
- **D3 (radar sub-toggle): lock to plan rec.** No separate row in v1; radar square implied by `ui_preset=="V"` (`UiSkin_WantsSquareRadar()`).
- **D4 (controller tab cycling): KEEP OPEN (input-conflict check).** Q/E + mouse tab click in v1; L1/R1 shoulder only after confirming no SA-menu input/action conflict. GTA V uses L1/R1 (`TriggerSwitchPane`) but also menucepting gates not portable to SA.
- **D5 (ImGui 7-tab structure): lock to plan rec.** No structural change; palette follows ui_preset only.
- **D6 (row label/binding): lock to plan rec.** Label `UI look`, enum `San Andreas (SA)` / `GTA V (V)`, int proxy synced to `config->uiPreset` string, key `ui_preset`.

Only D4 remains open for P4 input-binding conflict inspection.
