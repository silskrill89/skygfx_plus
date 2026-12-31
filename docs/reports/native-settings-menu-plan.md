# Native settings menu integration plan — SkyGFX+ inside GTA SA's own pause/options menu

Status: design / research only. **No source changed by this lane**; the only write is this file.
Snapshot: 2026-12-25 (UTC), working tree `C:\Dev\shaisse_hub\skygfx_plus`.
Binary used for all byte/VA checks: `E:\games\gtasa_skygfx_plus\gta_sa.exe`
(image base `0x00400000`, image size `0x01177000`, timestamp `0x427101CA` — same binary as
`docs/reports/hang-2026-12-24-060829.md:56`). Reference source: `E:/SDKs/gta-reversed`.
Legend: **[V]** verified from exe bytes / repo file / git blob; **[D]** decompiled-source
(gta-reversed) evidence; **[I]** inference / recommendation.

Mission: make SkyGFX+ settings editable from the game's own front-end menu (CDPR-style
integrated remaster settings), as opposed to only the standalone ImGui overlay.

---

## 0. TL;DR / output contract

| item | evidence (path:line) | implication |
|---|---|---|
| `aScreens` is an **inline array** of 43 `tMenuScreen` (stride `0xE2`) at `0x8CE008`, not a pointer; first bytes are `"FEP_STA\0"` | `[V]` exe `0x8CE008` bytes; `[D]` `/e/SDKs/gta-reversed/source/game_sa/Frontend/MenuManager_Internal.h:241` (`tMenuScreen (&aScreens)[43]`); stride verified by `imul *,*,0xE2` in exe `0x577008`, `0x5736FB` | the deleted `menu_inject.cpp` overwrote the array header with a pointer and corrupted screen 0. Never write a pointer to `0x8CE008`. |
| Memory after the table is not free: slot 43 (`0x8D05FE..0x8D06E0`, zero gap) is the `SCREEN_EMPTY=43` sentinel, and `0x8D06E0+` is live global data referenced by 4+ code sites | `[V]` exe refs `0x8D06E0/0x8D06E4/0x8D06E8/0x8D06EC` from `0x5873FC..0x587F16`; `[D]` `MenuManager_Internal.h:78`; `[V]` `DrawBackground` checks `screen==0x2B(43)` at `0x57BA53` and jumps to `DrawQuitGameScreen 0x57D860` | do **not** append a screen at 43/44. Use in-place row slots and (for a full page) the page-swap design in §3.2. |
| `CMenuManager` object base is `0xBA6748`; `m_nCurrentScreen` at `+0x15D` (`0xBA68A5`), `m_nCurrentScreenItem` at `+0x54` (`0xBA679C`), `m_bMenuActive` at `+0x5C` (`0xBA67A4`), `m_bDontDrawFrontEnd` at `+0x32` (`0xBA677A`) | `[V]` exe `0x573683`/`0x5736C8`/`0x577003`/`0x57B443`/`0x57C293`; `[D]` `MenuManager.cpp:21`, `MenuManager.h:117,147,154,222` | these are the only navigation state fields the integration needs. |
| **Existing tree bug:** `src/rw/gta.cpp:34` maps `CMenuManager__m_bMenuActive` to `0xBA67AC`, which is actually `+0x64` (`m_fMapZoom`), not `m_bMenuActive` | `[V]` exe float loads at `0x583361`, `0x585B9D` read `[0xBA67AC]` as float; byte accesses to menu-active at `0xBA67A4` at `0x53E799/0x53E81F/0x53EB7E/0x57B443/0x573CF6/0x576C34`; `[D]` `MenuManager.h:154` | fix `gta.cpp:34` to `0xBA67A4` in an owning lane before relying on the pause gate; otherwise `IsGameInMenuOrPaused()` is reading zoom bytes. |
| Unknown GXT keys render as `GxtErrorString`, not the key | `[D]` `/e/SDKs/gta-reversed/source/game_sa/Text/Text.cpp:370,389-390`; `TheText` at `0xC1B340` (`Text/Text.h:88`), `CText::Get` `0x6A0050` (exe `0x579688`) | any SkyGFX label row drawn through vanilla `DrawStandardMenus` would print an error string. We must own label/value drawing for our rows (`CFont` calls), or ship GXT keys. |
| `ProcessMenuOptions` (0x576FE0) has exactly 2 callers (`0x57B66F`, `0x57B702`); `DrawStandardMenus` (0x5794A0) has exactly 1 caller (`0x57BA58`) | `[V]` exe call scan | small, verifiable hook surface. Entry detour of `ProcessMenuOptions` + call-site wrap of `0x57BA58` + entry detour of `SwitchToNewScreen` (for ESC/back) are sufficient. |
| Stage 1 needs **no D3D9 hook**: the existing ImGui overlay is already drawn from `DrawFinalEffects` and its WndProc is already installed | `[V]` `src/render/postfx_finaleffects.cpp:87-90`; `src/core/debugmenu_ui.cpp:493-506,532-543` | avoids the stated MoonLoader D3D9 conflict (`src/core/main_hooks.cpp:582-584`). |

verdict: DONE (plan + evidence) | OPEN (implementation in a code lane; see §8 gaps)
tier: T2 for the recovered layout/hook map (exe bytes + gta-reversed), T3 for the Stage 2/3 design (codebase-integrated proposal), T1 for the deleted-file analysis (git blob + reports)

---

## 1. GTA SA front-end menu system map

### 1.1 `CMenuManager` singleton and state fields

`CMenuManager& FrontEndMenuManager = *(CMenuManager*)0xBA6748` — `[D]` `MenuManager.cpp:21`.
Callback hooks always load `mov ecx, 0xBA6748` before calling menu methods (`[V]` exe
`0x53BF3F`, `0x53E7A0`, `0x53E828`, `0x53EB87`).

Field offsets below were derived from the class layout in `MenuManager.h:102-235` and
**cross-checked against exe instructions** (the header's own comment for `m_CurrentScreenItem`
calls it `CurrentOption`):

| field | offset | VA | evidence `[V]` |
|---|---:|---:|---|
| `m_bDontDrawFrontEnd` | +0x32 | `0xBA677A` | `DrawFrontEnd 0x57C293: mov al,[esi+0x32]` |
| `m_bActivateMenuNextFrame` | +0x33 | `0xBA677B` | `0x53E790` reads `[0xBA677B]`, sets `[0xBA67A4]=1` |
| `m_bMenuAccessWidescreen` | +0x34 | `0xBA677C` | `CheckForMenuClosing 0x576BC2` |
| `m_PrefsBrightness` | +0x3C | `0xBA6784` | matches `src/rw/gta.cpp:35`, `docs/GTA SA Key Addresses.md:90` |
| `m_fDrawDistance` | +0x40 | `0xBA6788` | matches key-addresses doc `:94` |
| `m_bWidescreenOn` | +0x4B | `0xBA6793` | matches `:96` |
| `m_bPrefsFrameLimiter` | +0x4C | `0xBA6794` | matches `:95` |
| `m_nRadioStation` | +0x52 [I] | `0xBA679A` | `[D]` order `MenuManager.h:145`; offset derived from the verified +0x54 anchor (`eRadioID` must be 1 byte); not directly probed |
| `m_nCurrentScreenItem` | +0x54 (int32) | `0xBA679C` | `ProcessMenuOptions 0x577003/0x577296`; `SwitchToNewScreen 0x5736C8/0x57370E/0x573776`; `0x7462E0` zeros it |
| `m_bStreamingDisabled` | +0x5A | `0xBA67A2` | `ProcessStreaming 0x573D19` |
| `m_bAllStreamingStuffLoaded` | +0x5B | `0xBA67A3` | `Process 0x57B44C` |
| `m_bMenuActive` | +0x5C (bool) | **`0xBA67A4`** | `Process 0x57B443`; `ProcessStreaming 0x573CF6`; `CheckForMenuClosing 0x576B74/0x576C34/0x576C41`; `0x53E799`, `0x53E81F`, `0x53EB7E` |
| `m_nGameState` etc. | +0x5E.. | | not needed |
| `m_fMapZoom` | +0x64 (float) | `0xBA67AC` | `[V]` `0x583361/0x583497/0x585B9D` read it as float with `fmul`; **this is what `src/rw/gta.cpp:34` wrongly labels `m_bMenuActive`** |
| `m_bMapLoaded` | +0x78 (bool) | `0xBA67C0` | `ProcessStreaming 0x573D0E`; `DrawStandardMenus` highlight gate |
| `m_nCurrentScreen` | +0x15D (int8) | **`0xBA68A5`** | `SwitchToNewScreen 0x573683/0x57369B/0x5737F8`; `ProcessMenuOptions 0x576FFC`; `DrawFrontEnd 0x57C290` family |
| `m_nPrevScreen` | +0x15E (int8) | `0xBA68A6` | `SwitchToNewScreen 0x573689/0x573793` |

`Coordinate with the gta_state lane`: the project's direct-memory gate
`CMenuManager__m_bMenuActive` (`src/rw/gta.cpp:34`, used by `src/render/postfx_state.cpp:91`)
points at `0xBA67AC` (map zoom float) — verified wrong above. The same wrong address is
repeated in `docs/reports/hang-2026-12-24-060829.md:253` and is what the watchdog reads
(`src/core/crashhandler.cpp:715,1232`). This lane did not edit it (read-only outside this
report).

### 1.2 `eMenuScreen`, `aScreens`, and the real screen table

- `eMenuScreen` (`[D]` `MenuManager_Internal.h:31-80`): `SCREEN_GO_BACK=-2`,
  `SCREEN_NONE=-1`, `SCREEN_STATS=0`, `SCREEN_START_GAME=1`, `SCREEN_BRIEF=2`,
  `SCREEN_AUDIO_SETTINGS=3`, **`SCREEN_DISPLAY_SETTINGS=4`**, `SCREEN_MAP=5`,
  ... `SCREEN_DISPLAY_ADVANCED=27`, `SCREEN_LANGUAGE=28`, **`SCREEN_OPTIONS=33`**,
  `SCREEN_MAIN_MENU=34`, `SCREEN_QUIT_GAME_ASK=35`, ...,
  **`SCREEN_PAUSE_MENU=41`**, `SCREEN_INITIAL=42`, `SCREEN_EMPTY=43`, `SCREEN_COUNT=44`.
- `aScreens[43]` at `0x8CE008` (`[D]` `MenuManager_Internal.h:241`; `[V]` exe bytes):
  entry 0 `"FEP_STA"` (parent=42, start=3), entry 4 `"FEH_DIS"` at `0x8CE390`, entry 27
  `"FEH_DIS"` at `0x8CF7DE`, entry 33 `"FET_OPT"` at `0x8CFD2A`, entry 41 `"FET_PAU"`
  at `0x8D043A`, entry 42 all-zero at `0x8D051C`, end of table `0x8D05FE`.
- `tMenuScreen` (`0xE2`): `char m_szTitleName[8]`, `int8 m_nParentMenu`, `int8 m_nStartEntry`,
  `tMenuScreenItem m_aItems[12]` (`[D]` `MenuManager_Internal.h:192-196`, `VALIDATE_SIZE 0xE2`).
- `tMenuScreenItem` (`0x12` bytes, MSVC natural alignment): `int8 m_nActionType` @0, `char
  m_szName[8]` @1, `int8 m_nType` @9, `int8 m_nTargetMenu` @10, 1 pad byte @11,
  `uint16 m_X` @12, `uint16 m_Y` @14, `int8 m_nAlign` @16, 1 pad @17.
  `[V]` exe item decode: e.g. screen 0 item 0 bytes = `15 "FES_PLA\0" 0C 00 00 39 00 78 00 01 00`
  → X=57 at byte 12, Y=120 at byte 14. (Do not read X at offset 11; the old helper's
  `tMenuScreenItemLocal` had the same natural layout so MSVC padded it correctly.)
- Navigation/entry enums: `TI_STRING=0`, `TI_ENTER=11`, `TI_OPTION=12`
  (`MenuManager_Internal.h:6-29`); `MENU_ACTION_BACK=2`, `MENU_ACTION_MENU=5`,
  ... `MENU_ACTION_QUIT=53`, `MENU_ACTION_MENU_CLOSE=54`, ... `MENU_ACTION_COUNT=66`
  (`MenuManager_Internal.h:84-171`). `eMenuAlign`: DEFAULT 0, LEFT 1, RIGHT 2, CENTER 3
  (`:174-179`).
- Table access is direct address arithmetic, so any out-of-range index reads unrelated
  memory: `ProcessMenuOptions 0x577000-0x577014` computes
  `ecx = screen*0xE2; edi = item*18; action = byte [ecx+edi+0x8CE012]`; `DrawStandardMenus`
  computes `0x8CE008 + screen*0xE2` at `0x57966F..0x57967E`; `SwitchToNewScreen` uses
  `imul *,*,0xE2` at `0x5736FB..0x573743` and jumps through
  `aScreens[screen].m_aItems[item].m_nTargetMenu` (`0x57377D`).

#### Why slot 43/44 cannot host a new screen
- Slot 42 (`SCREEN_INITIAL`) is remapped every frame in `DrawFrontEnd`:
  `if (m_nCurrentScreen == SCREEN_INITIAL) m_nCurrentScreen = m_bMainMenuSwitch ? SCREEN_MAIN_MENU : SCREEN_PAUSE_MENU`
  (`[D]` `MenuManager_Draw.cpp:90-92`). So slot 42 is a sentinel, never rendered.
- Slot 43 (`SCREEN_EMPTY`, bytes `0x8D05FE..0x8D06E0`) is special-cased everywhere:
  - `DrawBackground` at `0x57BA53`: `cmp al,0x2B; je 0x57BA5F` → calls
    `DrawQuitGameScreen 0x57D860` instead of `DrawStandardMenus 0x5794A0` (normal call at
    `0x57BA58`).
  - `ProcessUserInput` early-returns: `if (m_nCurrentScreen == SCREEN_EMPTY || ...) return;`
    (`[D]` `MenuManager_Input.cpp:243`).
  - `mainMenu` list (blocks ESC back path) includes `SCREEN_EMPTY`
    (`MenuManager_Input.cpp:19,187`).
  - `MENU_ACTION_QUIT` navigates to `SCREEN_EMPTY`.
- The next address `0x8D06E0` is referenced by unrelated code at `0x5873FC, 0x587405,
  0x587410, 0x587418, 0x58744B, 0x5874BC, 0x587509, 0x5875A8, 0x5879C4, 0x587D84, 0x587F0E`
  (`[V]` exe scan). Overwriting it to make room for entry 44 would corrupt a live subsystem.

**Conclusion:** no free screen slot exists. Add rows in place inside existing screens and,
for a multi-row native page, use the page-swap (§3.2) rather than extending the array.

### 1.3 Per-screen item layouts that matter (exact, from exe bytes)

Screen 4 `FEH_DIS` @ `0x8CE390` (parent 33, start 2):

| idx | act | name | type | target | X | Y | align |
|---:|---:|---|---:|---:|---:|---:|---:|
|0|27|FED_BRI|12|4|57|127|1|
|1|33|MAP_LEG|12|4|0(auto)|0|1|
|2|34|FED_RDR|12|4|0|0|1|
|3|35|FED_HUD|12|4|0|0|1|
|4|25|FED_SUB|12|4|0|0|1|
|5|65|FED_GLS|12|4|0|0|1|
|6|5|FED_ADV|11|27|320|320|3|
|7|5|FET_DEF|11|23|320|365|3|
|8|2|FEDS_TB|11|33|0|0|3|
|9-11|0|(empty)|0|0|0|0|0|

Screen 27 `FEH_DIS` @ `0x8CF7DE` (parent 4, start 3): items 0..7, free 8..11.
Screen 33 `FET_OPT` @ `0x8CFD2A` (parent 42, start 5): items 0..4, free 5..11
(0 `FEO_CON`→36 (210,152), 1 `FEO_AUD`→3, 2 `FEO_DIS`→4, 3 `FEH_LAN`→28, 4 `FEDS_TB` BACK (490,380 align1)).
Screen 41 `FET_PAU` @ `0x8D043A` (parent -1, start 0): items 0..6, free 7..11
(0 `FEP_RES` act 54 at 320,140; 1 `FEH_SGA`→1; 2 `FEH_MAP`→5; 3 `FEP_STA`→0;
4 `FEH_BRI`→2; 5 `FEP_OPT`→33; 6 `FEP_QUI`→35).
`[V]` exe bytes + `[D]` `FrontendScreensPC.h` (same table compiled by gta-reversed,
e.g. Pause at `FrontendScreensPC.h:574-591`).

Auto-layout note: `DrawStandardMenus` writes the computed `m_X`/`m_Y` **into the table**
when both are 0 (`[D]` `MenuManager_Draw.cpp:485-510`), so the table is mutable state, not
read-only data. Any row we insert should set explicit `X/Y` and we should preserve/avoid
zero-zero on shifted vanilla entries where layout matters.

### 1.4 Execution / render path

| stage | function | exe VA / callers | evidence |
|---|---|---|---|
| frame menu tick | `CMenuManager::Process()` | `0x57B440`; callers `0x53BF44` (inside `CGame::Process`, `[D]` `Game.cpp:78,713` = `0x53BEE0`) and `0x53E7A5` (frame path that also checks `[0xBA677B]` and sets `[0xBA67A4]=1`) | `[D]` `MenuManager_Process.cpp:18-19`; `[V]` exe |
| inside Process | `ProcessStreaming` `0x573CF0`, `UserInput` `0x57FD70`, `ProcessFileActions` `0x578D60`, tail-jump `CheckForMenuClosing 0x576B70` | `[V]` `0x57B450/0x57B457/0x57B45E/0x57B477`; `[D]` `MenuManager_Process.cpp:19-30` |
| input | `UserInput 0x57FD70` → `ProcessUserInput 0x57B480` → `ProcessMenuOptions 0x576FE0` (calls at `0x57B66F` enter, `0x57B702` left/right for `TI_OPTION`) → `CheckSliderMovement 0x573440` | `[V]` `0x57B63B-0x57B70A`; `[D]` `MenuManager_Input.cpp:17,242,494-540` |
| back/cancel | `ProcessUserInput` → `SwitchToNewScreen(SCREEN_GO_BACK=-2)` `0x573680` (also called from `0x57B73A` and elsewhere) | `[V]` `0x57B73A`; `[D]` `MenuManager_Input.cpp:316-324`, `MenuManager.cpp:408-470` |
| ESC toggle | `CheckForMenuClosing 0x576B70` uses `CanActivateMenu`; while active it only allows closing on `SCREEN_PAUSE_MENU`, `SCREEN_GAME_SAVE`, `SCREEN_GAME_WARNING_DONT_SAVE`; other screens return false | `[D]` `MenuManager_Input.cpp:565-600`; `[V]` `CheckForMenuClosing` pattern `0x576B74..0x576C45` |
| draw | `DrawFrontEnd 0x57C290` (callers `0x53E82D` and `0x53EB8C` inside the render path; both gated by `[0xBA67A4] != 0`) → `DrawBackground 0x57B750` → `DrawStandardMenus 0x5794A0` called at `0x57BA58` | `[V]` `0x53E81F/0x53E82D`, `0x53EB7E/0x53EB8C`, `0x57BA42-0x57BA5D`; `[D]` `MenuManager_Draw.cpp:76-92,120-230` |
| DrawBackground branches | `screen==0x26` → `DrawControllerSetupScreen 0x57F300`; `screen==0x2B` → `DrawQuitGameScreen 0x57D860`; else `DrawStandardMenus(true)` | `[V]` `0x57BA48..0x57BA66`; `[D]` `MenuManager_Draw.cpp:216-224` |

Input/navigation facts needed for custom rows:
- `GetNumberOfMenuOptions 0x573E70` (`[D]` `MenuManager.cpp:573-601`) counts items until
  the first `actionType == 0`, skips `MENU_ACTION_TEXT` and `MENU_ACTION_SKIP`, and caches by
  screen in a static at `0x8CDFF0` (`[V]` exe `0x573E84/0x573EC7`). If we inject at startup
  before the menu is first opened the cache is naturally fresh; changing the table after a
  screen was opened requires invalidating the cache.
- Down/up wrap (`[D]` `MenuManager_Input.cpp:245-286`): stops on `actionType == 0`
  (terminator) and skips `MENU_ACTION_SKIP`; therefore trailing slots must stay zero and
  our inserted row must be in the contiguous non-zero prefix.
- Left/right reach a row only if `item.m_nType == TI_OPTION (12)` and
  `LeftRight != 0` (`MenuManager_Input.cpp:311-313`). `CheckFrontEndLeft/RightInput` set
  `sliderMove = ±1` for any item type (`Input.cpp:212-225`); held-key repeat is time-limited
  to 200 ms only for the five `SLIDER_ACTIONS` / `MENU_ACTION_STAT` (`Input.cpp:20,199-209`).
  Our custom action types are not in `SLIDER_ACTIONS`, so `CheckSliderMovement` falls to
  `default: return` (`Input.cpp:494-540`) and won't touch our values — implement our own
  debounce/repeat inside our hook.
- Enter path: `EnterMenuOption` calls `ProcessMenuOptions(0, GoBackOneMenu, true)`
  (`Input.cpp:291-309`). Back semantics are driven by `cancelPressed` reference; the
  subsequent `if (GoBackOneMenu)` block calls `SwitchToNewScreen(SCREEN_GO_BACK)`
  (`Input.cpp:316-324`).
- ESC: `bExit` is set when ESC/Triangle pressed and screen is **not** in `mainMenu`
  (`Input.cpp:19,185-189`). Screen 4 is not in `mainMenu`, so ESC on screen 4 sets
  `GoBackOneMenu=true` → `SwitchToNewScreen(GO_BACK)`. Screen 41 **is** in `mainMenu`, so
  ESC does not take the back path there (it is handled by `CheckForMenuClosing`).

### 1.5 Value text rendering with the game's fonts (`CFont`)

All calls in `DrawStandardMenus` (decompiled) map to verified `gta_sa.exe` addresses
(`[D]` `/e/SDKs/gta-reversed/source/game_sa/Font.cpp` comment lines; `[V]` prologue bytes
checked in exe — these are the **correct** addresses; the deleted `menu_inject.cpp` used a
different, wrong set, see §2):

| API | VA | gta-reversed evidence | notes |
|---|---:|---|---|
| `CFont::SetScale(float,float)` | `0x719380` | `Font.cpp:466` | `mov [0xc71a64/68], args` |
| `CFont::SetColor(CRGBA)` | `0x719430` | `Font.cpp:499` | takes colour by value/packed |
| `CFont::SetFontStyle(eFontStyle)` | `0x719490` | `Font.cpp:509` | `FONT_GOTHIC=0, FONT_SUBTITLES=1, FONT_MENU=2, FONT_PRICEDOWN=3` (`Font.h:78-83`) |
| `CFont::SetDropColor(CRGBA)` | `0x719510` | `Font.cpp:550` | |
| `CFont::SetEdge(int8)` | `0x719590` | `Font.cpp:568` | vanilla uses 1 or 2 |
| `CFont::SetOrientation(eFontAlignment)` | `0x719610` | `Font.cpp:599` | ALIGN_LEFT/RIGHT/CENTER symbols used in `MenuManager_Draw.cpp:401-418,700-712` |
| `CFont::PrintString(float,float,const GxtChar*)` | `0x71A700` | `Font.cpp:722` | `GxtChar = uint8_t` (`GxtChar.h:3`) so ASCII literals work directly |
| `CFont::GetStringWidth` | `0x71A0E0` | `Font.cpp:627` | used for selected highlight box |
| `CFont::GetNumberLines` | `0x71A5E0` | `Font.cpp:693` | |
| `CFont::SetWrapx` / `SetCentreSize` / `SetRightJustifyWrap` | `0x7194D0` / `0x7194E0` / `0x7194F0` | `Font.cpp:527/533/538` | used by DrawStandardMenus header |
| `CFont::SetBackground` / `SetProportional` | `0x7195C0` / `0x7195B0` | `Font.cpp:582/576` | |
| `CText::Get(const char*)` | `0x6A0050` | `Text.cpp:370` | object `TheText` `0xC1B340` (`Text.h:88`); verified exe `0x579683-0x579688` |
| `CMenuManager::StretchX/Y` | `0x5733E0` / `0x573410` | `MenuManager.cpp:40-41,398-406` | StretchX at `0x5733E0` is a 5-byte `nop; jmp 0x4016C4` thunk in this exe; call `0x5733E0` or replicate `(SCREEN_WIDTH==640)?x:SCREEN_STRETCH_X(x)` |

Layout values used by vanilla `DrawStandardMenus` (for visual parity):
- Title: `FONT_GOTHIC`, scale `StretchX(1.3)/StretchY(2.1)`, edge 1, orientation left,
  position `StretchX(40), StretchY(28)`, colour `HudColour` light blue, drop colour black
  (`[D]` `MenuManager_Draw.cpp:399-408`). If we don't want to depend on the HudColour object,
  the observed constants used elsewhere are `MENU_TEXT_NORMAL = CRGBA(74,90,107,255)`,
  `MENU_TEXT_SELECTED = CRGBA(172,203,241,255)` (`MenuManager.h:216-219`); the deleted
  menu_inject's HudColour pointers `0xBAB22C/0xBAB230` were **not verified** by this lane.
- Rows: `FONT_MENU`, scale `StretchX(0.7)/StretchY(1.0)`, edge 2, drop colour black,
  orientation from `m_nAlign` (`LEFT/RIGHT/CENTER`), selected colour `MENU_TEXT_SELECTED`,
  normal `MENU_TEXT_NORMAL` (`MenuManager_Draw.cpp:460-530`).
- Value column: same font, edge 1, `ALIGN_RIGHT`, `StretchX(0.7)/StretchY(1.0)`,
  `PrintString(SCREEN_STRETCH_FROM_RIGHT(40.0f), StretchY(item.m_Y), text)`
  (`MenuManager_Draw.cpp:700-716`). Vanilla only fills `rightColumnText` via a switch on
  known `MENU_ACTION_*` (`:590-695`); a custom action gets no value column from vanilla —
  our draw hook supplies it.

---

## 2. The deleted `menu_inject.cpp` — what it did, and why it was abandoned

### Provenance

- Added 2026-08-27 in commit `52645ad` as `src/core/menu_inject.cpp` (420 lines) +
  `src/core/menu_inject.h` (21 lines) (`[V]` `git show 52645ad --stat`; content shown below
  from `git show 52645ad:src/core/menu_inject.cpp`).
- Later a ~21.9 KB working-tree revision existed (symbols/line numbers cited by docs:
  `menu_inject_init:514`, `draw_skygfx_options:373`, `handle_skygfx_input:452`,
  `build_skygfx_screen:191`, `patch_screens_table:227`, `font_ready:361`) — `[V]`
  `docs/reports/dead-source-inventory.md:80`. That revision is **not** in git; only the
  420-line blob and docs citing it survive.
- Its only install call was commented out at `src/core/main_hooks.cpp:582-584`:
  `// DISABLED: conflicts with MoonLoader's D3D9 hook (d3dhook::originalD3DDevice9 assertion)`
  `// menu_inject_init();` `[V]`.
- It was excluded from the vcxproj working tree (`docs/reports/dead-source-inventory.md:80`;
  `docs/reports/deep-audit-core.md:30-31`) and deleted in Q56
  (`docs/reports/dead-source-inventory.md:80`; `docs/reports/overnight-run-report.md:141`).
  `src/core/menu_inject.cpp` does not exist at HEAD any more (`[V]` `ls src/core/menu_inject*`
  → absent).

### What the committed implementation did

| part | committed line refs (`52645ad:src/core/menu_inject.cpp`) | what it does |
|---|---|---|
| local struct/enum copies | `:22-78` | re-declares `tMenuScreenLocal`/`tMenuScreenItemLocal`, actions, screen indices; `TI_OPTION=12, TI_ENTER=11` are correct |
| screens "pointer" | `:135-142` | `static tMenuScreenLocal *s_originalScreens = (tMenuScreenLocal *)0x8CE008;` and `s_aScreensPtr = (tMenuScreenLocal**)0x8CE008` — **treats the inline array address as a pointer variable** |
| copy + pointer patch | `:183-198` | `memcpy(s_extendedScreens, s_originalScreens, 44*sizeof(...))`; `VirtualProtect(0x8CE008,4,...); *s_aScreensPtr = s_extendedScreens;` → overwrites `"FEP_STA"` with a pointer |
| injected Display row | `:200-225` | searches Back from slot 11 down, shifts Back (and Restore Defaults if `MENU_ACTION_MENU`) by one and writes a `MENU_ACTION_MENU`/`TI_ENTER` row targeting `SCREEN_SKYGFX=44`; screen table array is `s_extendedScreens[45]` with `SCREEN_SKYGFX=44` (`menu_inject.h`:14-19 in the blob) |
| option table | `:104-129` | 10 options: `smaaEnable`, `ssaoEnable`, `motionBlurEnable`, `heightFogEnable`, `godRaysEnable`, `ivMode`, `buildingPipe`, `colorFilter`, `doRadiosity`, `pedShadows`; function-local `SkyGfxOption` stores `&config->field` |
| drawing (never installed) | `:243-343` | typedefs of CFont functions; addresses `0x719620, 0x719670, 0x7196B0, 0x7196D0, 0x71A700, 0x719690, 0x7196F0`; `StretchX/Y = 0x576860/0x576880`; `g_currentScreen=0xBA67A5`, `g_currentItem=0xBA679C`; `draw_skygfx_options` reads `*(bool*)opt.valuePtr` and prints labels with `CFont_PrintString` |
| input handler (never installed) | `:350-386` | `handle_skygfx_input(int8 pressedLR, bool acceptPressed)` toggles `*(bool*)valuePtr` and cycles ints; calls `saveConfig()` after each edit; `OPT_BACK` branch is empty |
| `menu_inject_init` | `:399-420` | only calls `patch_screens_table()`; comments say "For now, we use …" and no `InjectHook`/`InjectCall` is performed; no hook wiring at all |

### Why it was abandoned / what it got wrong (lessons)

| # | failure | evidence | lesson for this design |
|---:|---|---|---|
| 1 | `0x8CE008` is the **array**, not a pointer. Writing `s_extendedScreens` there replaces the first 4 bytes of `tMenuScreen[0].m_szTitleName` (`"FEP"`), and all game code still indexes the inline array at `0x8CE008+idx*0xE2`; the new table is never read. | `[V]` exe bytes at `0x8CE008` = `46 45 50 5F 53 54 41 00` (`FEP_STA\0`); `[D]` `MenuManager_Internal.h:241`; `[V]` exe refs `0x576B38/0x579568/0x57967E` use `+0x8CE008` offsets and `imul 0xE2` | never rewrite the table base. Modify entries in place. |
| 2 | Wrong table size: copied **44** entries from a **43-entry** table (`0x8CE008 + 43*0xE2 = 0x8D05FE`), and appended a screen at index 44 where the game only has 0..42 plus sentinel 43. | `[D]` `[43]`; `[V]` entry 42 at `0x8D051C` is zero, end `0x8D05FE`, slot 43 is the `SCREEN_EMPTY` gap, `0x8D06E0+` live (`§1.2`) | no new screen index exists. Use existing slots + page-swap (§3.2) or in-place rows. |
| 3 | No hooks installed: `draw_skygfx_options`, `handle_skygfx_input`, `original_DrawStandardMenus`, `original_SwitchToNewScreen` are dead code; only the table patch ran (and the call was disabled anyway). | `[V]` blob `:399-419` shows no `InjectHook`/`InjectCall`; `dead-source-inventory.md:80` says its `menu_inject_init` was commented (`main_hooks.cpp:558` at that time) | a native page must be wired at both draw and input paths; plan exact sites in §4. |
| 4 | Wrong CFont addresses: `0x719620`, `0x719670`, `0x719690`, `0x7196B0`, `0x7196D0`, `0x7196F0`, `StretchX=0x576860`, `StretchY=0x576880` do not match the real functions (`SetFontStyle 0x719490`, `SetScale 0x719380`, `SetEdge 0x719590`, `SetColor 0x719430`, `SetOrientation 0x719610`, `SetDropColor 0x719510`; `StretchX 0x5733E0`, `StretchY 0x573410`). | `[V]` exe prologues in §1.5; blob `:243-258`; `[D]` `Font.cpp` addresses and `MenuManager.cpp:40-41` | use the verified addresses in §1.5, not the old set. |
| 5 | Wrong current-screen state address: `g_currentScreen = 0xBA67A5` (base `0xBA6748 + 0x5D`) is `m_bStartGameLoading`, not `m_nCurrentScreen` (`+0x15D` = `0xBA68A5`). `g_currentItem=0xBA679C` is correct (`m_nCurrentScreenItem`). | `[V]` exe `0x573683`/`0x576FFC`; blob `:269-270` | use `0xBA68A5` / `0xBA679C`; prefer reading/writing through `CMenuManager` offsets, not guessed addresses. |
| 6 | `RwBool` vs `bool`: all toggled fields are 4-byte `RwBool` in `Config` (`skygfx.h:330,368,393,429,447,497,662,670...`), but the option/shape code casts `valuePtr` to `bool*` (`blob :313,361,362`), reading/writing only 1 byte and leaving the upper 3 bytes stale (with non-0/1 values or `-1` semantics it misreads). | `[V]` `skygfx.h` field types; `blob :313,361-362` | match the *actual* field type (`RwBool` is `int32`; `int`, `bool8` etc.) and never cast by hand. |
| 7 | Static option table binds `&config->...` once. If `setConfig()` switches `config = &configs[currentConfig]` (`main_config.cpp:2953-2959`), the old table still points at `configs[0]`. | `[V]` `blob :117-129`; `main_config.cpp:2953-2959` | resolve field addresses per-call from the live `config` pointer (or copy values through a helper `ResolveRowField(row, config)`). |
| 8 | Persistence used `saveConfig()`, which always rewrites `<module>\skygfx.ini` (no slot awareness) and was called on every key press inside the input handler without clamp/refresh hooks. | `[V]` `main_config.cpp:3516-3536`; `debugmenu_ui.cpp:1150` comment; `[D]` `MenuManager` `SaveSettings` 0x57C660 is a different file (`gta_sa.set`) | use `IniPathForSlot(currentConfig,path)` + `saveConfigTo(path)` like the ImGui "Save INI" button (`debugmenu_ui.cpp:1146-1158`); call `refreshIni()`/`resetValues()`/clamps as needed. |
| 9 | Labels were plain English strings put into GXT-key fields (`scr.m_szTitleName="SKYGFX"`, `m_aItems[0].m_szName="SKYGFX"`), while `DrawStandardMenus` resolves every name via `TheText.Get()`. Unknown key → `GxtErrorString`. Also item names were left empty (`{0}`), and vanilla skips empty names; no custom hooks existed to draw them. | `[D]` `Text.cpp:370-390`; `[V]` `blob :152-176,283-343` | draw our labels/values ourselves with `CFont` (or inject real GXT keys; see risks §6). |
|10 | Back / layout handling was unsafe: it mutated a revised screen layout at runtime by scanning `m_aItems[11..0]` for `MENU_ACTION_BACK` and shifting only if the previous item was `MENU_ACTION_MENU`; layout depends on cached auto `m_X/m_Y` and the `m_aItems[12]` terminator; the later revision's citation trail shows it still wrote toggles straight to disk (`menu_inject.cpp:470,485` cited in `docs/reports/shadow-contract-ab-runsheet.md:63`) and toggled `ivMode` directly (`iv-rework-audit.md:112-113,165`). | `[V]` blob `:200-225`; `[D]` `MenuManager_Draw.cpp:485-510`; docs citations | insert rows with explicit coordinates, keep trailing zero slots, restore/verify the table; don't shift conditional on an action-type guess; don't bind raw `ivMode` as a mode switch. |
|11 | Disabled due to MoonLoader/D3D9 conflict, and the whole feature was replaced by the ImGui overlay. | `[V]` `main_hooks.cpp:582-584`; `[V]` `dead-source-inventory.md:80` "Native CMenuManager page injection replaced by the ImGui menu" | Stage 1 below reuses the existing ImGui WndProc/DrawFinalEffects path — **no new D3D9 hook**; native page needs no D3D hook at all. |

---

## 3. Clean integration design (staged)

Design constraints carried from §1/§2:
1. Never write to `0x8CE008` as a pointer; no code writes past the 43-entry table; no new screen index.
2. Every insert is into existing zero item slots of existing screens, with explicit coordinates and trailing zeros.
3. All menu state is read/written through known offsets (`0xBA68A5`, `0xBA679C`, etc.) or better via a small `CMenuManager` partial class; verify the `m_bMenuActive` address fix.
4. Labels/values for non-GXT rows are drawn with `CFont` at the verified addresses; vanilla `DrawStandardMenus` is allowed to handle untouched vanilla screens.
5. Persist via `IniPathForSlot` + `saveConfigTo` (never `saveConfig()`), and re-apply live shims (`resetValues()`, `derivePipelineFromPipes(config)`, `ApplyPreset`).
6. Byte-verify every hook site before patching (`VerifySiteBytes`/`CallSiteOwnedByGameExe` pattern, `main_hooks.cpp:324-356`) and log a single skipped line on mismatch.
7. New code in its own TU (proposed `src/core/native_settings.cpp` + `.h`) and added to `build/skygfx.vcxproj`; initialized from `InjectDelayedPatches` (`src/core/main_hooks.cpp:381-619`, after `readIni` has run and after `installMenu()` at `:617`, or immediately before `installMenu()`), so no DllMain-order surprise.

### 3.1 Stage 1 (MVP): visible `SkyGFX+` row in the pause menu → opens existing ImGui overlay

Placement: **Pause Menu screen 41** (`FET_PAU` @ `0x8D043A`), which is the screen shown on ESC
in-game. Insert at item index 6 (before `Quit Game`), using the spare slots 7..11.

Steps:
1. **Startup table edit (in place, guarded):**
   - Read/verify: `m_szTitleName` starts with `FET_PAU`; items 0..6 non-zero, slots 7..11
     zero (`[V]` §1.3). If not, log and abort (`[native_menu] table drift`).
   - Save item[6] (`FEP_QUI` → 35, TI_ENTER) to item[7] (copy 18 bytes; set explicit
     `X=320, Y=350` so auto-layout is deterministic).
   - Write item[6]: `m_nActionType = SKYGFX_ACT_OPEN (e.g. 100)`, `m_szName` empty
     (vanilla skips empty names; our draw hook prints the label), `m_nType = TI_ENTER (11)`,
     `m_nTargetMenu = 0`, `X=320, Y=320`, `m_nAlign = CENTER (3)`.
   - Keep slots 8..11 zeroed (term verification).
   - Evidence for layout: screen 41 bytes at `0x8D043A..0x8D051C`; auto-layout rule
     `MenuManager_Draw.cpp:485-510`; navigation continuity relies on non-zero prefix
     (`MenuManager_Input.cpp:245-286`).
   - This never touches the table base or any other screen; the existing cache
     `s_PrevScreen@0x8CDFF0` is cold at startup.
2. **Draw hook** — wrap the single `DrawStandardMenus` call site:
   - Site `0x57BA58`: bytes `E8 43 DA FF FF`, target `0x5794A0` (`[V]` exe).
     Verify via `CallSiteOwnedByGameExe(0x57BA58,...)`/`VerifySiteBytes` and change the
     rel32 to our `__fastcall` wrapper `(CMenuManager* self, void* edx, int drawTitle)`.
     (Because this is a call site, the original `0x5794A0` stays intact and we can call it:
     `((void (__thiscall*)(void*, int))0x5794A0)(self, drawTitle)` — no entry trampoline
     needed; `DrawStandardMenus` has exactly one caller `[V]`.)
   - After the original returns, if `self->m_nCurrentScreen == 41` and the row is still ours
     (`item[6].m_nActionType == 100`), draw label `"SkyGFX+"` at
     `(StretchX(320), StretchY(320))` with:
     `CFont::SetFontStyle(2)` (FONT_MENU), `SetScale(StretchX(0.7f), StretchY(1.0f))`,
     `SetEdge(2)`, drop colour black, `SetOrientation(center)`; colour
     `CRGBA(172,203,241,255)` when `self->m_nCurrentScreenItem == 6`, else
     `CRGBA(74,90,107,255)`; `PrintString`.
     (Optionally also draw a right-side `>` or value `OPEN` at the value column using the
     §1.5 layout; not required for MVP.)
   - Why not let vanilla draw the label: GXT miss prints `GxtErrorString` (`Text.cpp:389-390`).
3. **Input hook** — intercept `ProcessMenuOptions` at `0x576FE0`:
   - Entry bytes `8B 44 24 0C 53 8B 5C 24 08 56 57 50 53 8B F1 E8 ...` (`[V]`);
     first 5 bytes = `mov eax,[esp+0xC]; push ebx` (4+1) → 5-byte `E9` detour is
     instruction-boundary safe; build a trampoline copying those 5 bytes and jumping back
     to `0x576FE5`.
   - Wrapper signature `__fastcall hook(void* self, void* edx, int pressedLR, bool* cancelPressed, int acceptPressed)`
     — `ecx=self`, `edx` ignored, stack args at `[esp+4/8/0xC]` as in the original
     (`[V]` `0x576FE0..0x576FFC`; `[D]` `MenuManager_Process.cpp:183`).
   - Behavior: if `self` screen==41, item==6, action==100, `acceptPressed != 0`, and
     `!config->debugMenuOpen`: set `config->debugMenuOpen = 1`, log a receipt, return.
     If `config->debugMenuOpen` is true, swallow menu confirm/left-right processing while
     the overlay is open (avoid double input); otherwise call trampoline.
   - Optional for completeness: also treat `pressedLR` on this row as a no-op (don't open on
     L/R).
   - After activation, the existing overlay path handles everything:
     `DrawUnifiedDebugMenu` is called from `DrawFinalEffects` when `config->debugMenuOpen
     && dev` (`postfx_finaleffects.cpp:87-90`); `EnsureImGuiInit`/WndProc subclass already
     exist (`debugmenu_ui.cpp:493-506,532-576,1006-1060`); no new D3D9 hook is added, so
     the MoonLoader D3D9 conflict at `main_hooks.cpp:583` is not reintroduced.
4. **Close behavior:** the ImGui window's own close (`&open` / X) sets
   `config->debugMenuOpen = 0` (`debugmenu_ui.cpp:1315-1316`); the native pause menu is
   still underneath and ESC closes it normally. If the user presses ESC while the overlay
   is open, the WndProc consumes messages while `debugMenuOpen` so the native menu does not
   advance.
5. **Do not** add a row to screen 4/Display in Stage 1; the pause menu entry is enough and
   minimizes shifted vanilla rows.

### 3.2 Stage 2: native rendered sub-screen with game fonts, editable with L/R, persisted to INI

The key constraint is §1.2: there is no free screen index. Solution: **borrow screen slot 4
(`SCREEN_DISPLAY_SETTINGS`)** in place while the page is open ("page swap"), backup/restore
its `0xE2` bytes, and keep `m_nCurrentScreen == 4` throughout. That gives us:
- Background/behaviour of screen 4: `DrawBackground` sprite `FRONTEND_SPRITE_BACK7` for
  screen 4 (`[D]` `MenuManager_Draw.cpp:132-158`); ESC on screen 4 is "back", not
  "close game menu" (`CheckForMenuClosing` default returns false, `MenuManager_Input.cpp:565-600`);
  screen 4 is in `specialScreens` (`Input.cpp:21`); it is **not** in `mainMenu`
  (`Input.cpp:19`) so ESC takes the `GoBackOneMenu` path.
- Vanilla navigator/`GetNumberOfMenuOptions` work on slot 4 items because the page uses
  standard `TI_OPTION`/`TI_ENTER` + non-zero action prefix + zero terminator.

Flow:
1. **Entry row**: insert `"SkyGFX+"` into screen 4 (`FEH_DIS` @ `0x8CE390`) at item index 7
   (before `Restore Defaults`/`Back`) with `action=SKYGFX_ACT_PAGE (101)`, empty name,
   `TI_ENTER`, explicit coords, and shift:
   - original item7 `FET_DEF` (Restore Defaults, act 5 → target 23, x=320,y=365) → item8
     with `Y=380`;
   - original item8 `FEDS_TB` (Back act 2, target 33) → item9 with `X=320, Y=410` (explicit;
     original was 0,0 auto);
   - item7 = our row `action=101`, `name=""`, `type=TI_ENTER`, `X=320`, `Y=350`, align=3;
   - leave 10,11 zero. Existing items 0..6 unchanged; item6 `FED_ADV` stays at (320,320).
   - Evidence: §1.3 table; auto-position code only rewrites zero X/Y
     (`MenuManager_Draw.cpp:485-510`), so explicit coords for 7/8/9 are honored.
   - Fallback simpler placement: put our row at index 9 (after original Back, y=425) — no
     shifts; slightly lower visual polish. Choose shift for a real remaster feel.
2. **Draw hook** (same `0x57BA58` wrapper as Stage 1): if `g_skyPageActive` (our flag)
   **do not call original `0x5794A0`**; call `DrawSkyPage(self)` instead:
   - Title: `"SkyGFX+"` at `(StretchX(40), StretchY(28))` using `FONT_GOTHIC`, scale
     `(StretchX(1.3f), StretchY(2.1f))`, edge 1, drop black, colour light blue
     (menu palette `MenuManager.h:216-219`).
   - For each item i=1..N (item0 is reserved TEXT header; start entry 1):
     label from our static row table (English; §5) at `(StretchX(m_X), StretchY(m_Y))`
     using `FONT_MENU`, scale `(StretchX(0.7f), StretchY(1.0f))`, edge 2, drop black,
     orientation from item align (or fixed left for labels); selected = `(i ==
     self->m_nCurrentScreenItem)` → selected colour.
     Right value: `FONT_MENU`, edge 1, `ALIGN_RIGHT`, scale 0.7/1.0,
     `PrintString(SCREEN_STRETCH_FROM_RIGHT(40.0f), StretchY(m_Y), valueText)` with a
     per-row formatter (ON/OFF, enum name, number).
   - Optionally draw the vanilla white selection highlight only if it can be done via the
     documented sprite at `CMenuManager::m_aFrontEndSprites[0]` (gta-reversed
     `MenuManager_Draw.cpp:754-780`; offset of that sprite array must be computed from the
     class layout; treat as a polish item, not required for MVP).
   - Do not call `TheText.Get` for our names.
3. **Page activation** (inside the same `ProcessMenuOptions` entry hook as Stage 1):
   - Condition: `self->m_nCurrentScreen == 4 && self->m_nCurrentScreenItem == 7 &&
     item.action == 101 && acceptPressed`.
   - `memcpy(s_displayBackup, (void*)0x8CE390, 0xE2)` (backup Display).
   - Build/copy `s_skyPage` into slot 4 (`0x8CE390`):
     - title `"SKYGFX+\0"` (8 bytes), `m_nParentMenu = 4` (not used by our back hook, but
       safe), `m_nStartEntry = 1`;
     - all 12 slots are available: items 0..K = `{SKYGFX_ACT_ROW (102), "", TI_OPTION(12) for
       value rows / TI_ENTER(11) for submenu rows, target 0, X=57, Y= (110 + 30*i), align
       LEFT(1)}` — our renderer draws labels; row→setting mapping is by table index into
       `s_stage2Rows[]`;
     - last item = `{MENU_ACTION_BACK(2), "", TI_ENTER(11), 0, X=320, Y=... , align CENTER(3)}`.
       With no TEXT header row, a page holds up to **11 setting rows + Back = 12 slots**
       (set `m_nCurrentScreenItem = 0` on entry; our draw hook uses the table directly).
     - copy via guarded write to `.data` slot 4 (page is writable; still use a
       `WriteMemory`-style helper to keep the pattern).
   - `self->m_nCurrentScreenItem = 1; self->m_nCurrentScreen = 4;` (already 4)
   - `g_skyPageActive = 1; g_skyPageNo = 0; g_skyReturnItem = 7;`
   - return (do not call original).
4. **Page input** (same `ProcessMenuOptions` hook):
   - If `g_skyPageActive && self->m_nCurrentScreen == 4`:
     - resolve row = `s_pageRows[g_skyPageNo][self->m_nCurrentScreenItem]` (item index maps to our row table; Back is the last index);
     - if item action == `102` and `pressedLR != 0`: adjust row value by ±1 step
       (toggle: flip on any L/R; enum: wrap; int: clamp; float: clamp/step like the ImGui
       rows `menu_settings.cpp` `lo/hi`); on success call the row's apply hook
       (`resetValues()` for legacy postfx mirrors, `derivePipelineFromPipes(config)` after
       pipe/preset changes, `ApplyPreset(config, preset)` + `resetValues()` for preset row);
       mark `g_skyDirty = 1`;
     - if item action == `102` and `acceptPressed != 0` and row kind is toggle: flip value
       (same as L/R); if row is submenu (`TI_ENTER`): enter page 2 / preset submenu,
       rebuilding slot 4 with that page and resetting item index to 1;
     - if item action == `2` (Back) or `pressedLR == 0 && acceptPressed`: let the trampoline
       original run (original sets `cancelPressed` for Back); for page 2 Back semantics we
       restore page 1 instead (see below) — easiest: give page 2's Back `action=2` and set
       `m_nParentMenu` not used because we intercept GO_BACK in SwitchToNewScreen: when
       page 2 active, GO_BACK → rebuild page 1 and set cursor to the "More" row instead of
       restoring Display;
     - persist: after a successful change call `PersistNative()` = `IniPathForSlot(currentConfig, p); saveConfigTo(p);`
       (throttle? see §6) — mirrors Save INI button (`debugmenu_ui.cpp:1152-1155`);
   - if `!g_skyPageActive`: pass through to trampoline (after Stage 1 handling).
   - Debounce L/R: because `CheckFrontEndLeft/RightInput` uses `CPad::IsLeftPressed/RightPressed`
     (`[D]` `Input.cpp:212-225`) and vanilla's 200 ms repeat gate is only applied to
     `SLIDER_ACTIONS`, we add our own: if the same row changed within 180 ms, ignore
     (use QPC `perfNow()` already in project, or `CTimer::GetTimeInMSPauseMode`); also
     easiest: only act on edge and test held-key behaviour in game.
5. **Leaving the page / restore** — hook `SwitchToNewScreen` entry `0x573680`:
   - Entry bytes: `56 8B F1 8A 86 5D 01 00 00 88 86 5E 01 00 00 C6 ...`
     (`push esi; mov esi,ecx; mov al,[esi+0x15d]; mov [esi+0x15e],al; ...`)
     `[V]`. First 5 bytes split the 6-byte `mov al,[esi+0x15d]`; copy **9 bytes** into the
     trampoline then jump back to `0x573689` (instruction-boundary rule; same policy as
     `AuditCustomPipeSetupPrologue` at `main_hooks.cpp:375-383`).
   - Wrapper `__fastcall hook(void* self, void* edx, int screen)`:
     - if `g_skyPageActive && screen == -2 (SCREEN_GO_BACK)`:
       if page>0 → rebuild page 0, cursor = submenu parent row, return (stay in page);
       else → `memcpy(slot4, s_displayBackup, 0xE2)`, set
       `*(int32*)0xBA679C = g_skyReturnItem` (7), clear flags, flush pending save, return
       (do not call trampoline; this implements "Back returns to Display with cursor on
       our row").
     - else if `g_skyPageActive`: restore Display first (`memcpy`), clear flags, then call
       trampoline (handles any other programmatic switch).
     - else call trampoline.
   - ESC on screen 4 goes through `UserInput` bExit → `ProcessUserInput` GoBackOneMenu →
     `SwitchToNewScreen(GO_BACK)` (`MenuManager_Input.cpp:185-189,316-324`) → caught here.
   - Selecting our Back row with Enter: original `ProcessMenuOptions` reads current screen 4
     item = Back (we let trampoline run) → sets `cancelPressed=true` → same
     `SwitchToNewScreen(GO_BACK)` path → caught here.
   - Also restore if the game menu deactivates while our page is open: we can restore lazily
     when `g_skyPageActive && !m_bMenuActive(0xBA67A4)` in our Process hook or on next
     DrawStandardMenus call; simplest is a guard in the draw hook: if not active menu, don't
     draw and restore on next switch; test in-game.
6. **Persistence**: `saveConfigTo` merges into the existing INI, preserves comments/unknown
   keys, runs the parser-parity clamps (`clampEnvSliderRanges`, `clampTonemapExposureRanges`,
   `clampSsaoPower`, `clampChromeParams`, etc.; `main_config.cpp:2984-2995`). Do **not**
   call `saveConfig()` (`main_config.cpp:3516-3536`). If the native page is changed while a
   multi-INI setup is active, the path is `skygfx{currentConfig+1}.ini`
   (`IniPathForSlot` in `debugmenu_ui.cpp:1896-1903`).
7. **Page content**: §5 maps 20 concrete settings. Each page has 12 item slots (no TEXT
   header needed): up to 11 settings + Back. Stage 2 ships two pages:
   - **Page 0 "SkyGFX+"**: 10 settings = rows 1-10 of §5 (preset, pipeline, building pipe,
     vehicle pipe, colour filter, SMAA, SSAO, motion blur, bloom, tonemap operator), then
     `More >` (submenu action), then `Back` = 12 slots (indices 0..11, no TEXT header).
   - **Page 1 "SkyGFX+ More"**: the remaining 10 settings = rows 11-20 of §5 (GTA IV grade,
     radiosity, ped shadows, stencil shadows, shadow mode, detail maps, env map size,
     god rays, height fog, legacy faithful `(restart)`), then `Back` (and optionally an
     "Open overlay" action if one setting is moved to Stage 3) = 11-12 slots.
   - Because we render our own page, item0 need not be a `MENU_ACTION_TEXT` header: set
     `m_nStartEntry = 0`, `m_nCurrentScreenItem = 0` on entry, make item0 a normal
     `SKYGFX_ACT_ROW`, and keep `Back` as the last item. Vanilla's `m_aItems[0]==TEXT`
     start-skip logic never runs because we intercept the page rendering ourselves.
   - **"Open SkyGFX+ settings"** row (action opens ImGui): `config->debugMenuOpen = 1` and
     optionally leave the native page; satisfies "all settings" until Stage 3 parity.

### 3.3 Stage 3: full parity + presets submenu + restart flags

- **Data-driven rows**: build a native row registry mirroring `SettingRow`
  (`menu_internal.h:51-80`; `BuildSettingRows` `menu_settings.cpp:221+`) (key, label, kind, field ptr resolved against live `config`,
  lo/hi, enum names/base, onEdit). Rather than duplicating 235 rows by hand, generate the
  native pages from the same table (`GetSettingRows()` is currently menu-local in
  `menu_settings.cpp`; plan an owning lane to export a read-only accessor from
  `menu_internal.h` or replicate the subset). Pages of ≤11 rows per page with a page stack
  (`g_skyPageNo`, `g_skyParentRows[]`); a page indicator in the title (e.g. `SkyGFX+ 1/4`).
- **Presets submenu**: dedicated page listing `presetNames` (`presets_table.cpp:4-21`,
  `NUM_PRESETS+1` entries incl. `PRESET_IV_PC`, `PRESET_IV_XBOX360`,
  `PRESET_SA_PS2`, `PRESET_SA_XBOX`, `PRESET_SA_PC`, `PRESET_VANILLA`, etc.;
  enum `skygfx.h:245-289`). Selecting a preset calls `ApplyPreset(config, preset)` then
  `resetValues()` and `derivePipelineFromPipes(config)` (the same call sequence as the
  ImGui Style buttons, `debugmenu_ui.cpp:961-967`), and marks `g_skyDirty`. Preset apply
  sets `config->preset`, pipes, colorFilter, etc. (`presets.cpp:42-85`) and logs
  `[Preset] applied=...` (`presets.cpp:90-91`). Include a "Current: <presetName>" readout
  from `config->preset` (`skygfx.h:328`) with `presetNames` (`presets_table.cpp:4`).
- **Restart-required flags**: mark rows whose keys are in `RowNeedsRestart`
  (`menu_rows.cpp:268-283`: `disableClouds`, `disableGamma`, `fixPcCarLight`,
  `privateHooks`, `forceWindShader`, `transparentLockon`, `fixShadows`,
  `fixShadowDecalBias`, `fixShadowNearPlane`, `explicitBuildingPipe`,
  `forwardPlusFallback`, `qualityPreset`, `treeWind`) with `(restart)` in the label and make
  them display-only or "saved for next launch" (still persist via saveConfigTo). Add
  `legacyFaithful` and `shadowContractEnable/shadowMode` (install-time latch; notes at
  `menu_settings.cpp:514-515,588`) to the restart-flagged set; `legacyFaithful` is consumed
  at startup hook install (`main.cpp:628,696`, `main_hooks.cpp:594`, `main_lights.cpp:282`)
  and is not in the current `kRestartKeys` list — flag it in the native page.
- **Full parity target**: every live row in `GetSettingRows()` reachable through native
  pages, plus an "Open full SkyGFX+ overlay (ImGui)" entry for the 200+ rows that do not
  fit; keep the overlay as the power-user surface. Also add the existing "Save INI",
  "Reload INI", "Apply to engine" semantics via a small native actions page (or auto-save
  on change as in §3.2).
- **Config slot switching** (optional): expose `currentConfig` selector like the ImGui
  Config row (`debugmenu_ui.cpp:219-222`) by calling `setConfig()` (`main_config.cpp:2953-2959`)
  and refreshing the row field pointers (they must resolve from live `config` each call;
  §2 lesson 7).

---

## 4. Hook / address reference (what implementation lanes need)

### 4.1 Sites to hook (verify bytes first)

| purpose | site | bytes / expectation | method | evidence |
|---|---|---|---|---|
| wrap `DrawStandardMenus` (only caller) | `0x57BA58` (call inside `DrawBackground`) | `E8 43 DA FF FF` → target `0x5794A0` | `CallSiteOwnedByGameExe` + `VerifySiteBytes` then rewrite rel32 (InjectHook PATCH_CALL/rel32) to our `__fastcall(self,edx,drawTitle)` wrapper; call original `0x5794A0` directly via `__thiscall` typedef | `[V]` exe `0x57BA57 push edi; 0x57BA58 call 0x5794A0`; `[V]` scan found exactly 1 caller; `[V]` helper `main_hooks.cpp:324-356`; `[D]` `MenuManager_Draw.cpp:372-373` |
| intercept menu options | entry `0x576FE0` | `8B 44 24 0C 53 8B 5C 24 08 56 57 50 53 8B F1 E8` | 5-byte `E9` entry detour + trampoline of first 5 bytes (`mov eax,[esp+0xC]; push ebx`) jumping to `0x576FE5`; wrapper `__fastcall(self,edx,int pressedLR,bool* cancel,int accept)`; alternatively hook the two call sites `0x57B66F` (`E8 6C B9 FF FF`) and `0x57B702` (`E8 D9 B8 FF FF`) | `[V]` exe; `[D]` `MenuManager_Process.cpp:179-183`; `[V]` call-site scan |
| restore page on back/ESC | entry `0x573680` (`SwitchToNewScreen`) | `56 8B F1 8A 86 5D 01 00 00 88 86 5E 01 00 00 C6` | 5-byte jump would split `mov al,[esi+0x15d]` (6 bytes at +3); copy **9 bytes** (`push esi; mov esi,ecx; mov al,[esi+0x15d]`) into trampoline → `0x573689`; wrapper `__fastcall(self,edx,int8 screen)` | `[V]` exe; `[D]` `MenuManager.cpp:408-470`; boundary policy `main_hooks.cpp:375-383` |
| optional: open overlay from frame hook? | not needed: `DrawUnifiedDebugMenu` already called in `DrawFinalEffects` | `src/render/postfx_finaleffects.cpp:87-90` | reuse | `[V]` |
| optional: hotkey parity | Ctrl+4 in `RenderScene_hook` toggles `debugMenuOpen`; F9 overlay toggle | `src/core/main_scene.cpp:1390-1409`; `debugmenu_ui.cpp:1400-1414` | keep as-is | `[V]` |

### 4.2 `CMenuManager` state VAs (implementation constants)

| symbol | VA | evidence |
|---|---:|---|
| `FrontEndMenuManager` base | `0xBA6748` | `[D]` `MenuManager.cpp:21`; `[V]` exe `mov ecx,0xBA6748` at `0x53BF3F`, `0x53E7A0`, `0x53E828`, `0x53EB87` |
| `m_nCurrentScreen` (+0x15D) | `0xBA68A5` | `[V]` `0x573683`, `0x5736CF`, `0x57377D`, `0x576FFC`, `0x57BA42` |
| `m_nPrevScreen` (+0x15E) | `0xBA68A6` | `[V]` `0x573689`, `0x573793` |
| `m_nCurrentScreenItem` (+0x54) | `0xBA679C` | `[V]` `0x5736C8`, `0x577003`, `0x7462E0` |
| `m_bMenuActive` (+0x5C) | **`0xBA67A4`** (not `0xBA67AC`) | `[V]` `0x57B443`, `0x573CF6`, `0x576C34`, `0x576C41`, `0x53E799`, `0x53E81F`, `0x53EB7E` |
| `m_bDontDrawFrontEnd` (+0x32) | `0xBA677A` | `[V]` `0x57C293` |
| `m_bActivateMenuNextFrame` (+0x33) | `0xBA677B` | `[V]` `0x53E790` |
| `m_bMenuAccessWidescreen` (+0x34) | `0xBA677C` | `[V]` `0x576BC2` |
| `m_bMapLoaded` (+0x78) | `0xBA67C0` | `[V]` `0x573D0E`, `DrawStandardMenus` |
| `m_fMapZoom` (+0x64) | `0xBA67AC` | `[V]` float at `0x583361/0x585B9D` — **do not use as pause gate** |
| `m_PrefsBrightness` (+0x3C) | `0xBA6784` | `[V]` matches `src/rw/gta.cpp:35` |
| `m_fDrawDistance` (+0x40) | `0xBA6788` | `[V]` `docs/GTA SA Key Addresses.md:94` |
| `m_bWidescreenOn` (+0x4B) | `0xBA6793` | `[V]` `:96` |
| `m_bPrefsFrameLimiter` (+0x4C) | `0xBA6794` | `[V]` `:95` |
| `aScreens` base (array, not pointer) | `0x8CE008` | `[V]` exe bytes; `[D]` `MenuManager_Internal.h:241` |
| screen 4 `FEH_DIS` | `0x8CE390` (= base+4*0xE2) | `[V]` |
| screen 27 `FEH_DIS` (advanced) | `0x8CF7DE` (= base+27*0xE2) | `[V]` |
| screen 33 `FET_OPT` | `0x8CFD2A` (= base+33*0xE2) | `[V]` |
| screen 41 `FET_PAU` | `0x8D043A` (= base+41*0xE2) | `[V]` |
| last table entry 42 (zero) | `0x8D051C` | `[V]` |
| end of table (base+43*0xE2) | `0x8D05FE` | `[V]` |
| next live global after gap | `0x8D06E0` | `[V]` refs from `0x5873FC..` |
| `GetNumberOfMenuOptions` cache `s_PrevScreen` | `0x8CDFF0` | `[V]` `0x573E84/0x573EC7`; `[D]` `MenuManager.cpp:575` |

### 4.3 Function VA list (verified callable targets)

| function | VA | evidence |
|---|---:|---|
| `CMenuManager::Process` | `0x57B440` | `[V]` exe; `[D]` `MenuManager_Process.cpp:18-19` |
| `CMenuManager::ProcessMenuOptions` | `0x576FE0` | `[V]`; `[D]` `:179-183` |
| `CMenuManager::UserInput` | `0x57FD70` | `[V]`; `[D]` `MenuManager_Input.cpp:14-17` |
| `CMenuManager::ProcessUserInput` | `0x57B480` | `[V]`; `[D]` `MenuManager_Input.cpp:240-242` |
| `CMenuManager::CheckForMenuClosing` | `0x576B70` | `[V]`; `[D]` `MenuManager_Input.cpp:564-565` |
| `CMenuManager::DrawFrontEnd` | `0x57C290` | `[V]`; `[D]` `MenuManager_Draw.cpp:76-77` |
| `CMenuManager::DrawBackground` | `0x57B750` | `[V]`; `[D]` `MenuManager_Draw.cpp:120-121` |
| `CMenuManager::DrawStandardMenus` | `0x5794A0` | `[V]`; `[D]` `MenuManager_Draw.cpp:372-373` |
| `CMenuManager::DrawQuitGameScreen` | `0x57D860` | `[V]` `0x57BA5F`; `[D]` `MenuManager_Draw.cpp:891` |
| `CMenuManager::SwitchToNewScreen` | `0x573680` | `[V]`; `[D]` `MenuManager.cpp:408-409` |
| `CMenuManager::StretchX` / `StretchY` | `0x5733E0` / `0x573410` | `[V]` (thunk at 0x5733E0); `[D]` `MenuManager.cpp:40-41,398-406` |
| `CMenuManager::GetNumberOfMenuOptions` | `0x573E70` | `[V]`; `[D]` `MenuManager.cpp:573-574` |
| `CMenuManager::SaveSettings` / `LoadSettings` | `0x57C660` / `0x57C8F0` | `[V]`; `[D]` `MenuManager.cpp:60-61,642-643,760-761` — vanilla `gta_sa.set`, **not** our INI |
| `CMenuManager::SetDefaultPreferences` | `0x573AE0` | `[D]` `MenuManager.cpp:45,514-515` |
| `CFont::*` | §1.5 | `[V]` / `[D]` `Font.cpp` |
| `CText::Get` (`TheText` `0xC1B340`) | `0x6A0050` | `[V]`; `[D]` `Text.cpp:369-370`, `Text.h:88` |

### 4.4 Relevant project symbols (for the code lane)

| item | location |
|---|---|
| init call site | `InjectDelayedPatches()` body ends with `installMenu()` at `src/core/main_hooks.cpp:617`; call native init here (after INI read at `:385-391`) |
| byte-verify helpers | `SafeReadableSpan` `src/core/main_hooks.cpp:268`; `AddressInGameExe` `:304`; `CallSiteOwnedByGameExe` `:324-336`; `VerifySiteBytes` `:339-356` |
| hook macros | `Patch/Nop/InjectHook/InterceptCall` in `src/rw/MemoryMgr.h:172-283`; `InjectHook(addr, hook, PATCH_JUMP)` overwrites 5 bytes after `HookVerifySite` |
| existing ImGui overlay open state | `config->debugMenuOpen` (`src/skygfx.h:624`); draw at `src/render/postfx_finaleffects.cpp:87-90`; WndProc `src/core/debugmenu_ui.cpp:493-519`; init `:574-647`; install `installMenu()` `src/core/debugmenu_ui.cpp:208-355`; hotkey toggle `src/core/main_scene.cpp:1390-1409` |
| save/load plumbing | `saveConfigTo` `src/core/main_config.cpp:2974`; `saveConfig` `:3516-3536`; `loadConfigFile` `:3539-3550`; `readInis/readIniFile` `:2941-2949`, `:975`; `refreshIni` `:440-480`; `setConfig` `:2953-2959`; `resetValues` `:43-...`; `IniPathForSlot` `src/core/debugmenu_ui.cpp:1896-1903`; Save INI usage `src/core/debugmenu_ui.cpp:1146-1158` |
| presets | `ApplyPreset` `src/core/presets.cpp:19-92`; names `src/core/presets_table.cpp:4-21`; preset buttons `src/core/debugmenu_ui.cpp:961-967`; preset enum `src/skygfx.h:245-289` |
| ImGui row registry | `SettingRow` `menu_internal.h:51-80`; `BuildSettingRows/GetSettingRows` `menu_settings.cpp:221,1536`; enum label tables `:193-220`; `RowNeedsRestart` `menu_rows.cpp:268-283`; sections `menu_sections.cpp:75-177` |

---

## 5. Stage 2 candidate settings (20 rows, concrete)

Format: label → `Config` field (`src/skygfx.h:line`) → INI key read/save
(`src/core/main_config.cpp` lines) → control/range → live/restart → consumer evidence →
page. Current values are read from live `config` at draw; no cached pointer tables.

| # | UI label | Config field (skygfx.h) | INI key (read / write) | control & values | apply | consumer / gate evidence |
|---:|---|---|---|---|---|---|
| 1 | Preset | command (`config->preset`, `:328`) | `gamePreset` (`:1277-1280` / `:3420`), APPLY via `ApplyPreset` (`presets.cpp:19`) | cycle over 17 `presetNames` (`presets_table.cpp:4-21`) e.g. SA PS2, Xbox, PC, IV PC (`skygfx.h:259-272`), Vanilla; plus `Custom(-1)` | **live**; call `ApplyPreset(config,p)` + `resetValues()` + `derivePipelineFromPipes(config)`; sets pipes/filter/grade etc. (`presets.cpp:42-85`) | `presets.cpp:90-91` receipt; buttons `debugmenu_ui.cpp:961-967` |
| 2 | Pipeline | `int pipeline` (`:333`) | `pipeline` (`:985` / `:3021`, names `:2568,2720`) | enum 0..5: PBR, PS2, Xbox, Mobile, GTAIV, GTA5 (`s_pipeNames` `menu_settings.cpp:193`) | **live**; onEdit `ApplyPipelineFromMenu` maps key onto pipes+filter (`menu_settings.cpp:272`), then derive | row `menu_settings.cpp:272-276`; parse `main_config.cpp:985-1060` |
| 3 | Building pipe | `int buildingPipe` (`:335`) | `buildingPipe` (`:1326` / `:3031`) | enum PS2/Xbox/GTAIV/PBR/Vanilla (`s_buildNames` `menu_settings.cpp:194`) | **live** (building callback per draw; PBR lock/derive may override; note `derivePipelineFromPipes` `main_config.cpp:342`) | row `menu_settings.cpp:282-283`; name table `:194` |
| 4 | Vehicle pipe | `int vehiclePipe` (`:364`) | `vehiclePipe` (`:1349` / `:3035`) | enum 12 `s_vehNames` (`menu_settings.cpp:195`): PS2..Modern/Vanilla | **live** (vehicle callback); `vehiclePipe` read in `main_scene.cpp:1384-1386` and pipes | row `menu_settings.cpp:284-285` (onEdit NULL) |
| 5 | Colour filter | `int colorFilter` (`:366`) | `colorFilter` (`:1598` / `:3039`) | enum 9 `s_cfNames` (`menu_settings.cpp:196`): None, PS2, PC, Mobile, III, VC, VCS, GTAIV, Modern | **live**; note PBR pipes force Modern (help `menu_sections.cpp:117-119`) | row `menu_settings.cpp:287`; logging/gates `postfx_colourfilter_switch.cpp:67-73` |
| 6 | SMAA | `RwBool smaaEnable` (`:447`) | `smaaEnable` (`:1766`, `:2611`, `:2733` / `:3191`) | toggle 0/1 | **live** | gate `src/render/postfx_finaleffects.cpp:57` |
| 7 | SSAO | `RwBool ssaoEnable` (`:429`) | `ssaoEnable` (`:1748-1749`, `:2611` / `:3176`) | toggle 0/1 | **live** | `chars_render.cpp:226`; row `menu_settings.cpp:300` |
| 8 | Motion blur | `RwBool motionBlurEnable` (`:453`) | `motionBlurEnable` (`:1769`, `:2612` / `:3194`) | toggle 0/1 | **live** | `postfx_temporal.cpp:538,897`; row `menu_settings.cpp:305` |
| 9 | Bloom | `int bloomEnable` (`:931`) | `bloomEnable` (`:2439` / `:3482`) | toggle 0/1 | **live** | gate `postfx_fx_post.cpp:77`; slider `bloomIntensity` (`:2445` / `:3485`, skygfx.h:934, range 0..3 `menu_settings.cpp:1129`) can be a Stage 3 detail |
|10 | Tonemap operator | `int tonemapOperator` (`:930`) | `tonemapOperator` (`:2436` / `:3481`) | enum 0..5: Filmic, ACES 1.3, ACES 2.0, AgX, Frostbite, GT7 (`s_tonemapOps` `menu_settings.cpp:207`) | **live**; 0..>0 swaps LUT only when >0 | `postfx_colourfilter_modern.cpp:647-654`; `postfx_ivgrade_draw.cpp:103`; row `menu_settings.cpp:877-880` |
|11 | GTA IV grade | `RwBool ivGradeEnable` (`:497`; legacy `ivMode`) | `ivGradeEnable` (`:1834-1835`, legacy `ivMode` alias; `:2624`, `:2757` / `:3228`) | toggle 0/1 | **live** | gate `postfx_ivgrade_draw.cpp:191,220-227`; row `menu_settings.cpp:314-318,893-894` |
|12 | Radiosity | `RwBool doRadiosity` (`:368`) | `doRadiosity` (`:1652-1653` / `:3095`) | toggle 0/1 | **live**; onEdit `resetValues()`/`RadiosityFieldRowEdited` pushes mirror state (`menu_settings.cpp:807-809`; `main_config.cpp:47-50`) | gate `postfx_radiosity_body.cpp:94` (also `:58` receipt) |
|13 | Ped shadows | `int pedShadows` (`:374`) | `pedShadows` (`:1559` / `:3078`) | enum 3: Default(-1), 0/PS2, 1/PC (`s_shadow` `menu_settings.cpp:200`) | **live** | `FX::GetFxQuality_ped` wrapper `src/core/main_misc.cpp:85-86`; row `menu_settings.cpp:517-521` |
|14 | Stencil shadows | `int stencilShadows` (`:374`) | `stencilShadows` (`:1561` / `:3079`) | enum 3: Default(-1), 0/PS2, 1/PC | **live** | `src/core/main_misc.cpp:107-108`; row `menu_settings.cpp:522-526` |
|15 | Shadow mode | `int shadowMode` (`:976`) | `[Shadows] shadowMode` (`:2468`, `:2691`, `:2859` / `:3082`) | enum 0..3 Off, Legacy, Contract, Map (`s_shadowMode` `menu_settings.cpp:215`) | **partial-live** (Legacy<->Contract toggle live via `shadowContractEnable` hooks latch; full Off needs restart — row note `menu_settings.cpp:508-515`) | `bld_shadow.cpp:185`, `shadowContract.cpp:3141`, `shadows.cpp:741`; `shadowContractEnable` note `menu_settings.cpp:583-588` |
|16 | Detail maps | `RwBool detailMaps` (`:393`) | `detailMaps` (`:1364-1365` / `:3057`) | toggle 0/1 | **live** (building pipe only) | `bld_variants.cpp:126,175`; row `menu_settings.cpp:371` |
|17 | Vehicle env map size | `int envMapSize` (`:396`) | `envMapSize` (`:1474` / `:3145`) | power-of-two 4..2048 (rounding helper `changeEnvMapSize` `debugmenu_ui.cpp:188-205`; default 512, legacy 256 `:1681,112`) | **live** (env FB recreated on change; `envmap.cpp:34,225-227`) | `envmap.cpp:34,546,781`; row `menu_settings.cpp:1292-1297` (`EnvMapSizeRowEdit`) |
|18 | God rays | `RwBool godRaysEnable` (`:670`) | `godRaysEnable` (`:2024` / `:3263`) | toggle 0/1 | **live** | gate `postfx_atmos.cpp:349`; row `menu_settings.cpp:303` |
|19 | Height fog | `RwBool heightFogEnable` (`:662`) | `heightFogEnable` (`:2014` / `:3253`) | toggle 0/1 | **live** | gate `postfx_atmos.cpp:62`; row `menu_settings.cpp:304` |
|20 | Legacy faithful | `int legacyFaithful` (`:1037`) | `legacyFaithful` (`:2336`, `:2675`, `:2748` / `:3456`) | toggle 0/1 | **restart required** (startup hook gates `main.cpp:628,696`, `main_hooks.cpp:594`, `main_lights.cpp:282`; also runtime checks `main_scene.cpp:167`) — label `(restart)`, persist only | not in `RowNeedsRestart` (`menu_rows.cpp:272-277`) — add to native restart set; not exposed in ImGui rows (grep `menu_settings.cpp` found none) |

Notes/extras:
- `sunGlare` (`doglare`, `skygfx.h:330`; read `main_config.cpp:1507-1513`, write `:3074`):
  `iCanHasSunGlare` becomes false when key is <0 (`:1509-1512`) and the hook installs only
  if `iCanHasSunGlare` (`main_hooks.cpp:544`), so it is a candidate restart/conditional
  row, not required for Stage 2.
- `fxaaEnable` (`skygfx.h:938`; `:2454` / `:3489`) gate `postfx_finaleffects.cpp:79` is a
  good alternate Stage 2 row if one of the 20 is dropped.
- `ivGradeMask` stage bits live at `skygfx.h:1017`; Stage 3 can expose them as toggles
  (same helpers `IvGradeMaskRowEdit` / `IvGradeMaskSet`, `menu_settings.cpp:262`).
- Every row must respect the `PresetOwned` semantics on reload (`main_config.cpp:1264-1280`):
  if `gamePreset` names a real preset, the INI load re-applies the preset and ignores
  preset-column keys; `saveConfigTo` writes `gamePreset=CUSTOM` when a live edit diverges
  (`main_config.cpp:1275-1276`, `:3003-3013`). The native preset row must therefore use
  `ApplyPreset` (not direct field writes) or set `config->preset = PRESET_CUSTOM` on manual
  edits; copying the ImGui behavior is the safe path.

---

## 6. Risks and mitigations

| risk | evidence | mitigation |
|---|---|---|
| **Wrong pause-active address in tree**: `src/rw/gta.cpp:34` `0xBA67AC` is `m_fMapZoom`; any pause gate or native page condition using it is wrong | `[V]` §1.1/§4.2; `[V]` exe float at `0x583361/0x585B9D`; `[D]` `MenuManager.h:154` | owning lane fixes `gta.cpp:34` and `crashhandler.cpp:715` to `0xBA67A4`; the native menu code must use `0xBA67A4` (or `CMenuManager` offsets). |
| **aScreens corruption / OOB**: pointer write at `0x8CE008`, copying 44 entries, index 43/44 use | §1.2, §2 rows 1-2; `[D]` `MenuManager_Internal.h:241` | in-place row edits only; no base pointer writes; no index >42; keep zero terminator slots; save/restore slot 4 around the page. |
| **Input conflict with the ImGui overlay / MoonLoader**: native menu and ImGui both consuming keys; existing WndProc returns 0 while `debugMenuOpen` | `[V]` `debugmenu_ui.cpp:493-506`; `main_hooks.cpp:582-584` | while `config->debugMenuOpen`, swallow `ProcessMenuOptions` in our hook and don't open another overlay; Stage 1 adds no D3D9 hook; if MoonLoader's D3D9 hook assertion concern was really about the old design's overlay path, document that Stage 1 uses the already-working ImGui WndProc path (`UI_InstallWndProcGuardEarly`, `debugmenu_ui.cpp:532-545`). |
| **Native menu input while page is open**: Up/Down and ESC must not close the game menu or desync `m_nCurrentScreenItem`; Back row and ESC both end at `SwitchToNewScreen(GO_BACK)`; `CheckForMenuClosing` only allows close on screens 41/16/22 | `[D]` `MenuManager_Input.cpp:185-189,243,316-324,565-600`; `[V]` exe `0x573680` | keep page host = screen 4; intercept `SwitchToNewScreen` at entry (9-byte trampoline) to restore slot 4 and write `m_nCurrentScreenItem`; debounce L/R; test ESC, Triangle, wheel, D-pad (UserInput sets `sliderMove` from `CheckFrontEndLeft/RightInput` at `Input.cpp:212-225`). |
| **Menu save writes**: `CMenuManager::SaveSettings` writes `gta_sa.set`, unrelated to SkyGFX.ini; `saveConfig()` always writes module-path INI, losing multi-INI slot choice | `[V]` `main_config.cpp:3516-3536`; `debugmenu_ui.cpp:1150-1158`; `[D]` `MenuManager.cpp:760-761` | never call `saveConfig()`/`SaveSettings()` for SkyGFX; use `IniPathForSlot(currentConfig,...)` + `saveConfigTo`, and `MenuWriteMissingIniKeys` if needed; save on change or on Back; `saveConfigTo` clamps (`main_config.cpp:2984-2995`) and merges (`:2980-2982`). |
| **RwBool/bool and stale field types**: `RwBool` is 32-bit; `Config` has mixed bool/RwBool/int fields; old code cast to `bool*` | `[V]` `skygfx.h:330,368,422,429,447,453,497,662,670`; `§2 row 6` | use a typed descriptor/enum (`bool*`, `RwBool*`, `int*`, `float*`) or `offsetof` + field type table; never cast blindly. Note pinned offsets (`skygfx.h:329-330` fixGrassPlacement +8, doglare +12; append-only comment `:814-820`). |
| **Static pointers broken by `setConfig`** (`config` switches to another `configs[]` slot) | `[V]` `main_config.cpp:2953-2959`; old `:117-129` | resolve field pointer from live `config` on each use; if exposing slot switching, reload rows. |
| **Localization**: GXT miss prints `GxtErrorString`; our labels/values are English ASCII through `CFont::PrintString` (`GxtChar=uint8_t`); other languages / font glyphs may differ | `[D]` `Text.cpp:370-390`; `GxtChar.h:3`; `Font.h:78-83` | English-only labels for Stage 1/2 (documented); provide GXT keys later or localized label table; avoid non-ASCII bytes in `PrintString` (GxtChar is 8-bit, the game's fonts are GXT-encoded per language, `MenuManager.cpp:474`). |
| **Restart/startup-only settings**: `legacyFaithful`, `shadowContractEnable`, `fixShadows`, `fixShadowDecalBias`, `fixShadowNearPlane`, `privateHooks`, `explicitBuildingPipe`, `qualityPreset`, etc. are read at install/init; changing live can be misleading or partial | `[V]` `RowNeedsRestart` `menu_rows.cpp:268-283`; `main_hooks.cpp:594`; `main.cpp:628,696`; `menu_settings.cpp:533-555,583-588` | mark `(restart)` in the label and persist-only; do not promise live effect; do not include startup-only keys in Stage 2's live rows (`legacyFaithful` row is the only restart-flagged row in §5). |
| **Hook-site drift / third-party hooks** (SilentPatch, MoonLoader, etc.) | `[V]` project already uses `VerifySiteBytes`/`CallSiteOwnedByGameExe` (`main_hooks.cpp:258-356`); `InjectHook` refuses unverified sites (`MemoryMgr.h:128-186`) | verify expected bytes for `0x57BA58`, `0x576FE0`, `0x573680` (and any call-site hooks) before patch; log a once-only skip; never patch a site whose opcode differs. Prefix bytes: `0x57BA58` `E8 43 DA FF FF`; `0x576FE0` `8B 44 24 0C 53 ...`; `0x573680` `56 8B F1 8A 86 5D 01 00 00 ...`. |
| **`legacyFaithful` / preset interactions**: a preset apply may change many fields; `gamePreset` ownership contract overrides explicit keys on reload; native edits may be undone if preset remains selected | `[V]` `main_config.cpp:1264-1280`; `presets.cpp:94-150`; `menu_settings.cpp:272-279` | preset row uses `ApplyPreset`; any manual row edit after a preset must either call `ApplyPreset`-compatible path and set `config->preset=PRESET_CUSTOM` or follow the ImGui "gate combo to Custom" pattern (`menu_internal.h:81-110` `PresetChoice`); persist via saveConfigTo which writes `gamePreset=CUSTOM` on divergence (`main_config.cpp:3000-3013`). |
| **Menu table mutations during menu-open**: `DrawStandardMenus` writes auto positions into `aScreens`; our page swap must happen before draw and restore on back; cached `GetNumberOfMenuOptions` per screen index | `[D]` `MenuManager_Draw.cpp:485-510`; `MenuManager.cpp:574-601`; `[V]` `0x8CDFF0` | restore the Display backup before leaving; never swap while the game is mid-frame; if changing the table after a screen was opened, invalidate cache (set `s_PrevScreen=-1`? not verified—prefer only swapping on input frames before next draw). Test entering/leaving repeatedly. |
| **`VirtualProtect` / writable pages**: `aScreens` is in `.data` (RVA 0x4CE008, writable at runtime); old code called `VirtualProtect` on the "pointer" but the array itself is already writable | `[V]` PE section map `_TEXT_HA`/`.data`; exe `0x8CE008` in `.data` BSS; old code `:193-196` | use a small `WriteMemory` helper with `VirtualProtect` (already `Patch` in `MemoryMgr.h:185-200`) and restore page protection; don't assume read-only. |
| **Hook-install timing**: `InjectDelayedPatches` runs in `DllMain` (`main.cpp:531-610`); config is only valid after `readIni(1)` at `main_hooks.cpp:385-391`; MoonLoader path skips InitialiseGame | `[V]` `main.cpp:610`, `main_hooks.cpp:381-391,617`; `[D]` audit `deep-audit-core.md:461` | install the native hooks at the end of `InjectDelayedPatches` after `readIni`, exactly like `installMenu()` (`main_hooks.cpp:617`); guard with `if(config)`; table edit doesn't need config. |
| **Cutscene / non-menu states**: menu table edits only affect menu; `m_bMenuActive` used by render gates; pause menu doesn't draw when `m_bDontDrawFrontEnd` or cutscene state | `[V]` `main_lights.cpp:66` shows `doglare` cutscene gate; `[D]` `MenuManager_Draw.cpp:78`; `src/render/postfx_state.cpp:91` | do not open overlay/row when `CCutsceneMgr__ms_running`/cutscene or menu inactive; Stage 1 row only exists in screen 41 so only visible when pause menu active; verify save writes not triggered on cutscene. |

---

## 7. Verification plan (for the implementation lane)

1. Static: grep current working tree for `0x8CE008` writes / `menu_inject` references — none
   besides docs; new TU has zero `*0x8CE008=...` patterns.
2. Byte-level: startup log lines for each hook install (`[native_menu] hook site 0x57BA58 ok`,
   `0x576FE0 ok`, `0x573680 ok`) and table validation lines (`FET_PAU` items prefix,
   slots 7..11 zero).
3. Manual game checks: pause menu shows `SkyGFX+` before Quit Game; selecting opens ImGui
   (Stage 1) and the game stays paused; ImGui close returns to pause; ESC closes pause;
   Options→Display shows inserted row (Stage 2); L/R changes a toggle and value text; Back
   returns to Display with cursor on row; ESC from page returns to Display; INI on disk
   matches changed key and preserves comments; reload (F11/Reload INI) keeps state; switching
   config slots (`Config` row) doesn't edit the wrong slot (resolve live config).
4. A/B safety: `legacyFaithful=1` still launches and menu hooks don't gate it; no change
   when the row is untouched (table bytes restored exactly after Back: compare 0xE2 bytes in
   a debug log).

---

## 8. Open questions / gaps (no implementation in this lane)

- The later ~21.9 KB `menu_inject.cpp` revision is not in git (only doc citations:
  `dead-source-inventory.md:80`, `iv-rework-audit.md:112-113,165`,
  `shadow-contract-ab-runsheet.md:63`); its exact Back-clobber mechanism could not be
  diffed — the 420-line committed blob is the primary analyzed artifact. `[V]`
- HudColour addresses used by the old blob (`0xBAB22C/0xBAB230`) were not validated in this
  pass; use the gta-reversed CRGBA palette constants or locate HudColour before adopting
  them (the corrected `m_bMenuActive` address issue suggests audit all old constants). `[I]`
- Whether `CFont::SetOrientation` expects the same integer mapping as `eMenuAlign`
  (LEFT=1/RIGHT=2/CENTER=3) vs `eFontAlignment` enum should be confirmed from `Font.h`
  before coding (gta-reversed uses `eFontAlignment::ALIGN_LEFT/RIGHT/CENTER`, old blob
  passes `0/2/3`; the two enums may differ in value). Not verified in this lane. `[I]`
- `CheckFrontEndLeft/RightInput` edge-vs-held semantics (`CPad::IsLeftPressed` vs
  `IsLeftDown`) determine whether our L/R handler needs a debounce; add one regardless. `[I]`
- Stage 3 work needs an owning lane to export/duplicate the `menu_settings.cpp` row
  registry and clamp helpers; this report only maps the 20 Stage 2 rows. `[I]`
- Fix for `src/rw/gta.cpp:34` (`0xBA67AC` → `0xBA67A4`) and the matching comments in
  `docs/reports/hang-2026-12-24-060829.md:253` belong to the state/crash lanes; flagged as a
  handoff, not edited here.

---

Fix type: docs | Duration: 2026-12-25 (UTC) | Files: docs/reports/native-settings-menu-plan.md
