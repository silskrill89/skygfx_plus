# Native menu polish — vanilla-convention parity + cleanup

Date (UTC): 2026-12-25 (start 15:07:47Z, end 15:16:26Z). Scope: `src/core/menu_native.cpp`,
`src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, this report (write scope only).
Evidence base: `docs/reports/native-menu-vanilla-conventions.md` (T2) + capstone disassembly of
`E:/games/gtasa_skygfx_plus/gta_sa.exe` (this exe is unpacked on disk: `0x5794A0` DrawStandardMenus,
`0x573680` SwitchToNewScreen, `0x57CD30` ResetHelperText, `0x71A0E0` GetStringWidth, `0x728350`
CSprite2d::Draw, CFont setters) + gta-reversed `Frontend/MenuManager_Draw.cpp`.

## 1. Convention table (vanilla vs before vs fixed)

| Property | Vanilla (exe / gta-reversed) | Before (Stage 2b) | Fixed |
|---|---|---|---|
| Base CFont state | `SetBackground(false,false)`, `SetProportional(true)`, `SetOrientation(LEFT=1)`, `SetWrapx(maxWidth-10)`, `SetRightJustifyWrap(10.0f)`, `SetCentreSize(maxWidth)` (exe `0x5794AA..0x579501`; note exe pushes literal `10.0f`, not a scaled value) | page draw bypassed all of it | `MenuBaseFontSetup()` called before page title/rows (exact exe constants; `RsGlobal->MaximumWidth`) |
| Title | `FONT_GOTHIC(0)`, `StretchX(1.3)/StretchY(2.1)`, edge 1, `HUD_COLOUR_LIGHT_BLUE (172,203,241,255)`, drop `HUD_COLOUR_BLACK (0,0,0,255)`, `ALIGN_LEFT(1)`, `StretchX(40), StretchY(28)`; honours `drawTitle` | style/scale/edge/pos matched; `drawTitle` ignored | same constants via one colour table; `drawTitle` passed through from the hook |
| Row label | `FONT_MENU(2)`, `StretchX(0.7)/StretchY(1.0)`, edge 2, drop black; colour selected `(172,203,241,255)` only when `i==item && m_bMapLoaded(+0x78)`, else `(74,90,107,255)`; orientation = item align (`LEFT 1→1`, `RIGHT 2→2`, everything else → `ALIGN_CENTER 0`) | style/scale/edge/colours matched; selected colour not gated by `m_bMapLoaded`; Back and AdvRow used invalid `SetOrientation(3)` (left by accident) | one `DrawMenuRow()` helper; selection colour gated by `0x78`; align mapped `1→1, 2→2, else 0` (center) |
| Row X / Y / step | content rows `(57,127)` on DISPLAY(4)/ADVANCED(27), `(57,100)` on AUDIO(3); auto chain x=prev, y=prev+`lineHeight=30` (20 for TI_MPACK); canvas height base 448 | `X=57`, `Y=110+28*i`, step 28 | `X=57`, `Y=100+30*i` (`kRowFirstY=100`, `kRowStepY=30`). 12 slots (`10/11` rows + `More` + `Back`, 12-slot cap) need `Y<=430`; `127+11*30=457` overflows the 448 base canvas, so the vanilla AUDIO-screen origin `(57,100)` is used (same title/row style, all 12 rows 100..430 fit; last row is always centered `Back`, clear of bottom-right helper text top ≈427). Nav/Back rows centered `X=320, align=3` |
| Right column (value) | `FONT_MENU`, edge **1**, `ALIGN_RIGHT(2)`, `0.7/1.0`, `PrintString(SCREEN_STRETCH_FROM_RIGHT(40), y)`, inherits row colour; disabled colour `(14,30,47,255)` | `StretchX(600)` correct (algebraically equal); edge 2 (shared helper); read-only shown as normal-colour `" [RO"` (missing `]`) | edge 1, right align, inherits row colour; read-only value uses disabled `(14,30,47,255)` **and** keeps a bounded `" [RO]"` marker (main-task behaviour kept); fixed missing `]` |
| Selection arrow | `m_aFrontEndSprites[0]` at `self+0xF8` via `CSprite2d::Draw` `0x728350`, white; rect memory `{left=xOff, top=y+StretchX(47), right=xOff+StretchX(32), bottom=y-StretchX(5)}` (ctor args `left,bottom,right,top`); xOff = `x-40` (LEFT), `x+40` (RIGHT), `x-40-width/2` (CENTER, `GetStringWidth(text,1,0)`); xOff truncated by `__ftol`; gated `m_bMapLoaded`, screen not MAP/BRIEF and not 13/14/18 | never drawn (selected row only changed colour) | `DrawSelectionArrow()` exact geometry/gating/truncation for selected page rows, Back, nav links and the ADVANCED row |
| Back row | normal item `action=2 (BACK)`, `type=11 (TI_ENTER)`, name `FEDS_TB`, centered `X=320`, explicit Y; helper text `FEH_BPO` comes from action 2 | action 2/type 11/X=320, but font orientation 3 and wrong Y chain | `action=2`, `type=11`, centered `X=320` with `fontAlign=0`, `Y=RowY(last)`, label `"Back"` |
| Nav/submenu rows | `MENU_ACTION_MENU(5)`, `TI_ENTER(11)`, centered `X=320`, no right-column text; helper text `FEH_JMP` ("ENTER MENU") via action 5 | custom action `103` reused for More/category/section/Save (and IK_SAVE collided with More), left-aligned with fake `">"/"OPEN"/"SAVE"` right column | vanilla action 5, `TI_ENTER`, centered, no fake right text; `m_nTargetMenu=4` (DISPLAY) so even an unhooked vanilla fallback restores slot 4 cleanly; helper text is automatically correct |
| Setting rows | option rows are `TI_OPTION(12)`; `ProcessUserInput` dispatches L/R only for type 12; helper default `FET_MIG` ("ADJUST") | custom action 102 + type 12 (ok) | unchanged action 102 (unknown to vanilla → harmless fallback), type 12, left `X=57`; L/R debounce 200 ms (vanilla repeat gate) on L/R only (accept no longer swallowed by debounce) |
| Values | toggles `ON/OFF`, enums show the name only, numbers bare | `RowValueStr` ("1"/"0", `"Name (v)"`) | `NativeBridge_RowValueStr` still used for INT/FLOAT/NOISEQ/read-only; BOOL/BOOL8/MASK map to `ON/OFF`; ENUM shows `EnumNameAt` name only (falls back to `RowValueStr`) |
| ADVANCED entry | screen 27 row 7 is vanilla Back at `(320,360,center)`; row 6 auto-fills to Y=307 | inserted `SkyGFX+` at row 7 **Y=320** (13 px below row 6 → overlap) and moved Back to `(320,365)`; orientation 3; action 101 | `SkyGFX+` at row 7 `(320,360,center)` (vanilla Back slot), Back moved to row 8 `(320,390,center)`; `SkyGFX+` row uses vanilla `action=5`, `TI_ENTER`, empty GXT name, target 4; drawn through the same `DrawMenuRow()` + arrow path (selected/deselected match vanilla rows); helper text `FEH_JMP` via action 5 |
| Helper text | `DrawStandardMenus` tail calls `DisplayHelperText(nullptr)` on screens incl. 4 and 27 | page draw never called it | page draw calls `DisplayHelperText(self, nullptr)` (0x57E240) at tail |
| Option count cache | `GetNumberOfMenuOptions` caches key at `0x8CDFF0`, count byte at `0xBA8269` | never invalidated; stale after slot-4 row rewrites | invalidated (`key=-1`, count=0) in `BuildScreenFromItems`, `RestoreSlot4Backup`, ADV row edit/restore |
| Switch side effects | `SwitchToNewScreen`: prev=cur, controllerError(+0x1AEA)=0, `ResetHelperText` 0x57CD30, leaving DISPLAY copies prefs AA/video (+0xC8→0xCC, +0xD4→0xD8) | close/open wrote only +0x15E/+0x15D/+0x54 | `MenuSwitchSideEffects()` (controllerError=0 + ResetHelperText) on open/close/pop; AA/video copy on leaving screen 4; slot-4 backup restored on **every** non-GO_BACK transition and stale-state guard |
| Page stack cursor | n/a (custom) | Back/ESC pop always reset cursor to 0 | `PageState::parentItem` stored on push; pop restores cursor to the row that opened the page (More row on parent, category/section row, etc.) |
| Sounds | HIGHLIGHT/SELECT/BACK emitted by vanilla `UserInput` for move/accept/back/slider | no extra calls | unchanged — our rows use vanilla types/actions so vanilla `UserInput` emits the same sounds; no extra `0x506EA0` calls were needed |
| `m_nStartEntry` | screen 4 start=2, screen 27 start=3 quirk | page table parent=27, start=0 | page slot-4 table parent=27, start=7: if the switch hook is bypassed, vanilla GO_BACK lands on screen 27 row 7 (`SkyGFX+`) |

## 2. Cleanup summary

- **No more duplicated registry types**: deleted local `RowKind`/`SettingRow`/`MenuCategory`/`MenuSection`
  mirrors from `menu_native.cpp`. `menu_native.h` now owns `NativeRowEditKind`; `menu_native_bridge.cpp`
  owns the `menu_internal.h` layout and exposes semantic accessors (`RowEditKind`, key/label/lo/hi/base,
  enum count/name, typed get/set int/float, grey/RO via `RowIsGrey` + null-ptr live gate, section id/label).
  Rows are addressed by index (`NativeBridge_RowAt`) and verified by registry key before draw/edit, so a
  registry rebuild (config slot switch) cannot dangle a `SettingRow*`.
- **One row draw path**: `DrawMenuRow()` (label + right column + arrow) shared by page rows, Back, and the
  ADVANCED `SkyGFX+` row; `DrawSelectionArrow()`, `DrawMenuTitle()`, `MenuBaseFontSetup()` split out.
  One RGBA colour table (`kColTitle`, `kColTextSelected`, `kColTextNormal`, `kColTextDisabled`,
  `kColBlack`, `kColWhite`) replaces all scattered RGBA literals.
- **Deleted hacks/dead code**: `IK_SAVE` reusing action 103 and the 103-for-everything action mapping;
  dead `reflectionMsaaLevel` branch in the INT edit path; unused helpers `CountSectionRows`,
  `NthSectionRowIndex`, `GetRowsPtr`, `GetSectionCountSafe`/`GetSectionSafe`, `kCatNames`,
  `derivePipelineFromPipes` extern, unused install-receipt booleans, `<vector>` include.
  Step logic merged: redundant `range<=20`/`range<=200` duplicate branch removed; key overrides live in
  two compact `KeyStep` tables + one `LookupKeyStep()` helper.
- **Kept behaviour**: 7 root categories → 28 sections, 10/11-row pagination + `More >` + `Back`
  (12-slot cap), BOOL/BOOL8/ENUM/INT/FLOAT/MASK/NOISEQ edits, read-only/`[RO]` accept → ImGui overlay
  fallback, `NativeBridge_FinishRowEdit` (`onEdit` + `resetValues`) on every edit,
  persistence `IniPathForSlot(currentConfig,p)` + `saveConfigTo(p)` + `NativeBridge_MenuWriteMissingIniKeys(p)`
  (never `saveConfig()`/`SaveSettings`), Back/ESC stack pop or restore slot 4 → screen 27 item 7,
  overlay open/save actions, byte-verified hook sites, SEH fences, `[NativeMenu]` receipts, bounded caps.

## 3. Hardening / leak / refcount / fault-cleanup pass

- No allocation added inside hooks or draw: only stack PODs (`char[96]`, `float[4]`, `PageItem` copies) and
  POD statics (`g_items[12]`, `g_pageStack[16]`, `s_slot4Backup`); no STL containers/literals-with-allocation.
  The registry bridge returns existing `GetSettingRows()` storage (the registry only rebuilds on a config
  slot change, pre-existing behaviour).
- Pre-seeded SEH locals (`valBuf[0]='\0'` before `__try`; `out[0]='\0'` before `__try` in `FormatRowValue`);
  every untrusted call (`CFont`, `GetStringWidth`, sprite draw, helper text, registry, persist, detour
  originals) sits inside a `__try/__except` fence; hook wrappers fence all work.
- Null guards on `self`, `row`, `label`, `key`, `sprite` (checks `m_aFrontEndSprites[0] != NULL` before draw),
  section/row indices bounds-checked, option count clamped to 12 slots; all string copies use bounded
  `strncpy`/`memcpy` with `size-1` and explicit NUL; `AppendReadOnlyMarker` bounds-checked.
- Stale-state cleanup: any screen mismatch (`g_pageActive` but current screen != 4) in draw, input, or
  switch hooks restores the slot-4 backup, clears the stack and active flag before continuing; slot-4 backup
  restored on every non-GO_BACK `SwitchToNewScreen`; stale registry rows resolve to `?` and consume edits
  without touching memory.
- Hooks unchanged and byte-verified (`0x57BA58` E8 43 DA FF FF → 0x5794A0; `0x576FE0` 8B 44 24 0C 53;
  `0x573680` 56 8B F1 8A 86 5D 01 00 00) with 5/9-byte trampolines; receipts unchanged
  (`stage2b installed hooks=3 advRow=1 ... sections=28`).

## 4. Diff summary (by file)

- `src/core/menu_native.h`: added `NativeRowEditKind` + C bridge prototype block (`32` lines → 47).
- `src/core/menu_native_bridge.cpp`: rewritten as typed accessor bridge over `menu_internal.h`
  (`66` → `208` lines); owns row/section layout, typed get/set (mask via `IvGradeMaskSet`),
  enum/section accessors, existing persistence/noise wrappers.
- `src/core/menu_native.cpp`: rewritten/cleaned (`1,096` → `1,307` lines; net growth is the vanilla
  arrow/font-setup/title/value-formatting/step-table and comments). Key structural changes: vanilla
  drawing helpers + colour table; `PageState::parentItem`; `ResolvePageRow` key guard; page table built
  with vanilla item types/actions/geometry; `InvalidateMenuOptionCache`; `MenuSwitchSideEffects`;
  ADVANCED row moved to `(320,360)` + Back `(320,390)`; page draw honours `drawTitle` and calls
  `DisplayHelperText`; debounce 200 ms on L/R only; close copies display prefs (AA/video mode) like
  vanilla leaving DISPLAY.
- `docs/reports/native-menu-polish.md`: this report.

## 5. Validation

- Before build: `tasklist | grep -i gta_sa` → `gta_sa.exe PID 32352` running.
  Polled 18 × 10 s (~3 min, 15:12:44Z–15:15:39Z): still running; built anyway per instruction.
- `python tools/fast_build.py --fastest` → exit code **0**.
  - Shaders: `0 compiled, 96 up-to-date, 0 failed`.
  - MSBuild Release|Win32 incremental: success (`5.97s`); tool reported `Killed running gta_sa.exe`
    (fast_build's own behaviour — the user's test session was terminated by the build; flag).
  - Output/deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi`, **2,971,136 bytes**, mtime 2026-12-25 15:15 UTC.
- `tasklist | grep -i gta_sa` after build: no `gta_sa.exe`.
- Skips/limits: no in-game runtime test (screen 4 page, arrow sprite, helper text, cache invalidation,
  sounds) was performed in this lane — build only; T2 static evidence (exe disasm + gta-reversed + slotted
  table bytes) for conventions. Residual unverified items from conventions doc remain (screen-27
  `m_nStartEntry=3` quirk, `ItemSliderMove` alias, runtime appearance).

Fix type: native-menu | Duration: 2026-12-25T15:07:47Z-2026-12-25T15:16:26Z | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, docs/reports/native-menu-polish.md
