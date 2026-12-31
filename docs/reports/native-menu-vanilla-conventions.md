# Native options-menu vanilla conventions (SkyGFX+ `menu_native.cpp` parity contract)

Scope: GTA SA v1.0 US exe (`E:/games/gtasa_skygfx_plus/gta_sa.exe`) vs gta-reversed (`E:/SDKs/gta-reversed/source/game_sa`, cited as `GR:`). Read-only recon; target file `src/core/menu_native.cpp` not edited.
Evidence tags: [DECOMP] = capstone disasm of exe VA; [GR] = gta-reversed source; [RD] = bytes read from exe table. Tier: T2 (constants/flow agree between [DECOMP] and [GR]; no runtime test).

## 1. Global object, screen table and field offsets

| item | evidence | implication |
|---|---|---|
| `CMenuManager` base `0xBA6748` (`FrontEndMenuManager`) | GR:MenuManager.cpp:21; [DECOMP] 0x573680 uses `this` in ecx | menu_native `kMenuManagerBase` correct |
| `aScreens` base `0x8CE008`, stride `0xE2`, 43 screens | GR:MenuManager_Internal.h:192-198; [DECOMP] 0x579560/0x5796A7 `imul eax,0xE2` + `[..+0x8CE008]`; RD:rd.py | menu_native `kAScreensBase/kScreenStride` correct |
| `tMenuScreen`: title `+0`, parent `+8`, startEntry `+9`, items `+0xA` | GR:MenuManager_Internal.h:192-197; [DECOMP] 0x573707 `[ecx+0x8ce011]`=start, 0x573711 `[eax+0x8ce010]`=parent, 0x577014 action=`[..+0x8ce012]` | screen/item byte layout confirmed |
| `tMenuScreenItem` (0x12): action `+0`, name `+1`[8], type `+9`, target `+10`, pad `+11`, X `+12`, Y `+14`, align `+16` | GR:MenuManager_Internal.h:181-190; [DECOMP] 0x579B6D type=`+0x8ce01b`, 0x579AE1 X=`+0x8ce01e`, 0x579AEB Y=`+0x8ce020`, 0x579AAE align=`+0x8ce022` | menu_native `NativeMenuItem` matches |
| `+0x54` `m_nCurrentScreenItem` (int32) | [DECOMP] 0x5736C8/0x579A4C | selected row |
| `+0x5C` `m_bMenuActive` | GR:MenuManager.h:154; [DECOMP] 0x576B74/0x576C34 | menu open flag |
| `+0x78` `m_bMapLoaded` | [DECOMP] 0x579578, 0x579A56; GR:MenuManager.h:162 | gates selected colour + arrow |
| `+0xE9` `m_bMainMenuSwitch`, `+0xEA` `m_nPlayerNumber` | [DECOMP] 0x5797A1, 0x573843; GR:MenuManager.h:204-205 | menu context / pad index |
| `+0xF8` `m_aFrontEndSprites[0]` ("arrow") | [DECOMP] 0x57A5E6 `lea ecx,[ebp+0xf8]`; GR:MenuManager.h:218, MenuManager_Internal.cpp:8 | selection arrow sprite |
| `+0x15D` `m_nCurrentScreen`, `+0x15E` `m_nPrevScreen` | [DECOMP] 0x5794A6/0x57950D; 0x573683-0x57368F | 0x15E = previous screen, never drawn |
| `+0x32` dontDrawFrontEnd, `+0x33` activateNextFrame, `+0x35` menuAccessWidescreen | GR:MenuManager.h:117-120; [DECOMP] 0x57C293, 0x576BC7-0x576BCC | menu visibility gates |
| `+0x1AEA` `m_ControllerError`, `+0x1AE9` `m_RadioAvailable` | [DECOMP] 0x57368F, 0x57C2C6/0x57C2D6 | SwitchToNewScreen / DrawFrontEnd side effects |
| `m_nNumberOfMenuOptions` (u8) `0xBA8269`; cache key `s_PrevScreen` `0x8CDFF0` | [DECOMP] 0x573E7E-0x573ED1; GR:MenuManager.cpp:574-605 | see checklist row 31 (slot-4 cache) |

## 2. `DrawStandardMenus(bool drawTitle)` @ `0x5794A0`

Prologue (GR:MenuManager_Draw.cpp:382-387; [DECOMP] 0x5794AA-0x579501): `SetBackground(false,false)`, `SetProportional(true)`, `SetOrientation(ALIGN_LEFT)`, `SetWrapx(SCREEN_STRETCH_FROM_RIGHT(10))`, `SetRightJustifyWrap(SCREEN_SCALE_X(10))`, `SetCentreSize(SCREEN_WIDTH)`.

**Title** (GR:Draw.cpp:399-408; [DECOMP] 0x579557-0x57969D): only if `drawTitle && titleName[0] && !(screen==MAP && !mapLoaded)`. `FONT_GOTHIC`(0) [0x57958C push 0], `SetScale(StretchX(1.3), StretchY(2.1))` [0x3fa66666/0x40066666], `SetEdge(1)`, colour `HudColour.GetRGB(HUD_COLOUR_LIGHT_BLUE)` = **(172,203,241,255)** [0x58FEA0 idx 3, GR:HudColours.cpp:23], drop `HUD_COLOUR_BLACK` = **(0,0,0,255)** [idx 5, :25], `ALIGN_LEFT`, `PrintString(StretchX(40), StretchY(28))`.

**Leading text row** (action `MENU_ACTION_TEXT`=1, item0) (GR:Draw.cpp:412-444; [DECOMP] 0x5796B4-0x5798A6): `SetWrapx(width-40)`, `FONT_SUBTITLES`(1), `SetScaleForCurrentLanguage(StretchX(0.49f), StretchY(1.2f))` — **exe constant is 0.49** [0x579708 `0x3efae147`, 0x865390=0.49/640] (GR source says 0.5), `SetEdge(2)`, colour `MENU_TEXT_NORMAL`=(74,90,107), drop `MENU_BG`=(0,0,0), `ALIGN_LEFT`, `PrintString(StretchX(60), StretchY(97))` [0x579853 0x42700000/0x42c20000]. `SetScaleForCurrentLanguage` multiplies W by 0.8 for FR/DE/IT/ES (GR:Font.cpp:473-483).

**Rows loop** (i=0..11) (GR:Draw.cpp:454-745; [DECOMP] 0x5798A6-0x57A5F0):
- `lineHeight = (type == TI_MPACK(9)) ? 20 : 30` [0x5798F9-0x579914].
- Font `FONT_MENU`(2) [0x5799AC push 2]; normal rows `SetScale(StretchX(0.7), StretchY(1.0))`, `SetEdge(2)` [0x3f333333/0x3f800000]; save slots (type 1..8) `SetScale(StretchX(0.42), StretchY(0.95))`, `SetEdge(1)` [0x3ed70a3e/0x3f733333].
- Drop colour `HUD_COLOUR_BLACK` (0,0,0,255) [0x579A2D-0x579A4C].
- Colour: `i == m_nCurrentScreenItem && m_bMapLoaded` → `MENU_TEXT_SELECTED` **(172,203,241,255)** [0x579A56-0x579A80]; else `MENU_TEXT_NORMAL` **(74,90,107,255)** [0x579A82-0x579A9C]. (Literals equal HUD LIGHT_BLUE/NIGHT_BLUE; GR:MenuManager.h:312-313, HudColours.cpp:23,32.)
- Orientation: item align `LEFT(1)`→`ALIGN_LEFT(1)`, `RIGHT(2)`→`ALIGN_RIGHT(2)`, anything else (DEFAULT 0 / CENTER 3)→**`ALIGN_CENTER` = 0** [0x579AB6-0x579AC9]. `eFontAlignment`: CENTER=0, LEFT=1, RIGHT=2 (GR:Enums/eFontAlignment.h:3-8); `CFont::SetOrientation` only sets two booleans, so **value 3 is invalid and behaves as LEFT** (GR:Font.cpp:600-603).
- Auto-layout only when `X==0 && Y==0`: item0 (or item1 if item0 is TEXT) → `(DEFAULT_CONTENT_X=320, DEFAULT_CONTENT_Y=130)` [0x579B40 `0x140`/`0x82`], else inherit previous X and `prevY + lineHeight`. Explicit X/Y entries keep their table values (GR:Draw.cpp:483-491).
- Label: `PrintString(StretchX(X), StretchY(Y))` (GR:Draw.cpp:683-695). Empty name or TEXT rows skipped (:493).
- Right column (GR:Draw.cpp:697-709; [DECOMP] 0x57A204-0x57A405): `FONT_MENU`, `SetEdge(1)`, `ALIGN_RIGHT`, `SetScale(StretchX(0.7), StretchY(1.0))` (audio screen row 5: X 0.56 [0x57A2FB]; save slots: X 0.35, Y 0.95), `PrintString(SCREEN_STRETCH_FROM_RIGHT(40), scaledY, text)`. `SCREEN_STRETCH_FROM_RIGHT(40)=w-40*w/640` [0x858A10=40.0; GR:common.h:41-43] — algebraically identical to `StretchX(600)`, which menu_native already uses. The right column does **not** call `SetColor`: it inherits the row colour (selected/normal) unless a case overrode it with disabled `MENU_TEXT_DISABLED`=(14,30,47,255) (GR:Draw.cpp:662-672).
- Values: `FEM_ON`/`FEM_OFF` strings, radar/language/FX enum GXT keys, raw `std::format` integer strings (GR:Draw.cpp:580-678). No leading spaces; alignment is purely `ALIGN_RIGHT`.
- Selection arrow (GR:Draw.cpp:711-745; [DECOMP] 0x57A40D-0x57A5F0): for selected row with `displayText`, screen != MAP(5)/BRIEF(2), `m_bMapLoaded`, and not screen 13/14/18: `m_aFrontEndSprites[0].Draw(rect, white)` with
  - `xOffset` = LEFT: `scaledX - StretchX(40)`; RIGHT: `scaledX + StretchX(40)`; CENTER: `scaledX - StretchX(40) - GetStringWidth(text,1,0)*0.5` [0x858B8C=0.5].
  - rect = `{xOffset, scaledY - StretchX(5), xOffset + StretchX(32), scaledY + StretchX(47)}`, colour (255,255,255,255) [0x57A5B6-0x57A5E6; pushes 5.0/32.0/47.0 through StretchX 0x5733E0].
- Sliders (GR:Draw.cpp:774-798; GR:Draw.cpp:1322-1362; [DECOMP] 0x576860): `DisplaySlider(StretchX(500), StretchY(125) (radio vol Y-30), StretchY(4), StretchY(20), StretchX(100), value, (int)StretchX(3))`. 16 bars, `BAR_WIDTH_FACTOR=0.0625` [0x858620], threshold offset 0.03125 [0x864E10]; active bar colour `MENU_TEXT_SELECTED`, inactive `MENU_TEXT_NORMAL`; shadow offset `+StretchX(2)/+StretchY(2)` colour `MENU_SHADOW`=(0,0,0,200); bar height interpolates 4→20. **No arrow glyphs**: the only arrow is sprite 0 above. Values: brightness `/384`, radio/sfx `/64`, drawdist `(d-0.925)/0.875`, sens `/0.005`.

**Back row**: not special-cased in drawing. It is a normal table item `{ MENU_ACTION_BACK(2), "FEDS_TB", TI_ENTER(11), parent, X, Y, align }`; usual placement X=320, align 3 (center), Y explicit (e.g. screen 27: 320,360; screen 4: Y=0,0 → auto 395) — RD:rd.py / GR:FrontendScreensPC.h:367,76; action 2 sets `cancelPressed=true` in ProcessMenuOptions (GR:MenuManager_Process.cpp:193-195).

## 3. Interaction contract

- **ProcessMenuOptions @ `0x576FE0`**: thiscall, `ret 0xc` → args `(int8 pressedLR, bool& cancelPressed, bool acceptPressed)`; first calls `ProcessPCMenuOptions(bl, accept)` @ `0x57CD50` and returns if true (GR:MenuManager_Process.cpp:183-187; [DECOMP] 0x576FE0-0x576FF6: accept=[esp+0xc], cancel ptr=[esp+8]).
- **L/R detection**: `CheckFrontEndLeftInput` 0x573920 = `CPad::IsLeftPressed()` (edge: `NewKeyState && !OldKeyState`, GR:Pad.h:39,256) || `GetAnaloguePadLeft` || `IsDPadLeftPressed`; Right 0x573990 symmetric (GR:MenuManager_Input.cpp:553-563; [DECOMP] 0x573920/0x573990). Held keys repeat only for slider actions via `IsLeftDown()`/ped-walk, gated **200 ms** with `m_SlideLeftMoveTime/m_SlideRightMoveTime` (GR:Input.cpp:198-208; [DECOMP] 0x57FD70 region). Mouse wheel also maps to ±1 (GR:Input.cpp:212-218).
- **Dispatch**: `ProcessUserInput` @ 0x57B480 only calls `ProcessMenuOptions(LR,...)` and `CheckSliderMovement(LR)` when the item type is `TI_OPTION(12)` (GR:Input.cpp:311-314). Accept passes `pressedLR=0`. `CheckSliderMovement` @ **0x573440** handles only 5 slider actions: brightness ±24.2 clamp 0..384 (`363/15` [0x865258=24.19]), radio/sfx ±4 clamp 0..64, drawdist ±7/128 clamp 0.925..1.8, mouse sens ±(1/200)/15 clamp 1/3200..0.005 (GR:Input.cpp:493-538; [DECOMP] constants 0x865250=0.0546875, 0x8651A8=0.005, 0x863E0C=0.0666667). All other options step inside ProcessMenuOptions by `pressedLR` (or toggle on accept). No symbol named `ItemSliderMove` exists in GR; treat it as an alias of `CheckSliderMovement 0x573440` (unknown/legacy).
- **Navigation wrap** (GR:Input.cpp:248-285; [DECOMP] 0x57B4B0-0x57B62F): down = `item++`, skip `MENU_ACTION_SKIP(20)`, wrap to `(item0 is TEXT) ? 1 : 0` when `index >= 12` or action==0; up = wrap to last non-zero item when `index <= (TEXT?1:0)`, skipping SKIP; both require `GetNumberOfMenuOptions() > 1`. Sounds: down/up `AE_FRONTEND_HIGHLIGHT`(3) unless MAP screen.
- **Sounds** (`ReportFrontendAudioEvent` @ 0x506EA0, ids GR:Enums/eAudioEvents.h:13-18): move = HIGHLIGHT(3); accept = SELECT(1), ERROR(4) if not pre-initialised/slot unfilled; cancel/back = BACK(2), ERROR(4) if `!m_RadioAvailable`; slider adjust in special screens = SELECT(1), SFX volume = NOISE_TEST(5); menu open/close = START(0). No `PlayMenuSound` symbol in GR. [DECOMP] 0x57B4C5-0x57B4D3 pushes 3; 0x57B566 pushes 3.
- **ESC**: `CheckForMenuClosing` @ 0x576B70: when `m_bMenuActive(0x5C)` true, ESC may close only on screens 41/16/22 (pause/save/warning); otherwise ignored. Rejects playback, widescreen unless `0x35`, radio retune in progress; toggles `0x5C`, plays START(0), stops radio on close (GR:Input.cpp:565-749; [DECOMP] 0x576B74-0x576C45). In-menu ESC = `IsEscJustPressed` (edge, GR:Pad.h:265) outside main-menu screens {34,41,1,16,22,14,18,43} → `bExit` → `AE_FRONTEND_BACK` + `SwitchToNewScreen(-2)` (GR:Input.cpp:186-191,317-323). ProcessMenuOptions action BACK also sets cancelPressed.

## 4. Screen switching and per-frame flow

- **SwitchToNewScreen @ `0x573680`** (`ret 4`, arg `eMenuScreen`): `m_nPrevScreen(0x15E)=m_nCurrentScreen(0x15D)`; `m_ControllerError(0x1AEA)=0`; `ResetHelperText` (call 0x57CD30); if leaving DISPLAY(4): copy prefs→display AA/video mode (`+0xC8→+0xCC`, `+0xD4→+0xD8`); if screen==SCREEN_GO_BACK(-2 / 0xFE): `m_nCurrentScreenItem = aScreens[current].m_nStartEntry` (main-menu override: screen1→0, 33→1, 35→2), then `m_nCurrentScreen = aScreens[current].m_nParentMenu`; else item=0 and screen=arg or item target; save screen(16)→item=9; radio stop/start around AUDIO(3); main-menu side effects (GR:MenuManager.cpp:409-470; [DECOMP] 0x573680-0x573831).
- **`m_nStartEntry`**: per-screen return-cursor value consumed only by GO_BACK (GR:MenuManager.cpp:434,438). Vanilla PC table examples [RD]: screen4 start=2 (returns to Options row 2 = Display), screen33 start=5 (returns to Pause row 5 = Options), screen27 start=3, screen16=0, screen41=0.
- **DrawFrontEnd @ `0x57C290`** (GR:Draw.cpp:77-98; [DECOMP] 0x57C290-0x57C329): if `0x32` return; `CFont::SetAlphaFade(255)`, `CSprite2d::InitPerFrame`, `CFont::InitPerFrame`, `DefinedState2d`, `SetFrontEndRenderStates`; `m_RadioAvailable(0x1AE9)=!IsRadioRetuneInProgress()`; `SCREEN_INITIAL(42)`→MAIN_MENU(34) if `0xE9` else PAUSE(41); if item==0 && item0 action==TEXT → item=1; tail-calls `DrawBackground` @ 0x57B750. Inside DrawBackground at **0x57BA42**: screen 38→DrawControllerSetupScreen, 43→DrawQuitGameScreen, else `push 1; call 0x5794A0` (**site 0x57BA58**, bytes `E8 43 DA FF FF`, GR:Draw.cpp:216-223). Then controller-error message, user-track scan, mouse cursor, `CFont::DrawFonts()` (GR:Draw.cpp:301) and `RenderFontBuffer` for cursor (GR:Draw.cpp:341). menu_native hooks the 0x57BA58 call (menu_native.cpp:994-1008).

## 5. Colours / fonts storage

CMenuManager holds **no** text-colour or font fields; colours are literals / `HudColour` table at `0xBAB22C` (`GetRGB` 0x58FEA0; GR:HudColours.cpp:5,14,19-35). Menu colour constants: GR:MenuManager.h:299-314 (BG 0,0,0,255; SHADOW 0,0,0,200; DISABLED 14,30,47,255; NORMAL 74,90,107,255; SELECTED 172,203,241,255). CFont state globals (GR:Font.cpp:21-43): colour `0xC71A60`, scale `0xC71A64`, centreAlign `0xC71A79`, rightAlign `0xC71A7A`, alpha `0xC71A80`, wrapx `0xC71A88`, centreSize `0xC71A8C`, rightJustifyWrap `0xC71A90`, fontTextureId `0xC71A94`, fontStyle `0xC71A95`, dropColor `0xC71A97`, outlineSize `0xC71A9B`.

## 6. Match checklist (menu_native.cpp → vanilla)

| # | Property | Vanilla value / address | menu_native.cpp should produce |
|---|---|---|---|
| 1 | Title font | FONT_GOTHIC=0, 0x57958C | already `CFont_SetFontStyle(0)` (menu_native.cpp:670) — OK |
| 2 | Title scale | StretchX(1.3), StretchY(2.1), 0x57959D.. | already 1.3/2.1 (:671) — OK |
| 3 | Title edge/colour/drop | edge 1; (172,203,241,255); (0,0,0,255) | already edge1/lightblue/black (:668-675) — OK |
| 4 | Title pos/orient | StretchX(40), StretchY(28), ALIGN_LEFT=1 | already (:674,676) — OK; honour `drawTitle` arg (currently ignored, :891-898) |
| 5 | Row font/scale/edge | FONT_MENU=2, 0.7/1.0, edge 2 | `DrawNativeMenuRowText` (:655-663) — OK |
| 6 | Row colours | selected (172,203,241); normal (74,90,107); gated by `0x78` | values OK; also gate selection colour on `m_bMapLoaded` (0x78) |
| 7 | Row drop | (0,0,0,255) HUD BLACK | already (:656,660) — OK |
| 8 | Row orientation | item align 1/2/3 → font 1/2/**0** | rightAlign?2:1 OK; **fix Back (:732) and AdvRow (:696) from 3 → 0** |
| 9 | Row coordinates / step | StretchX(X),StretchY(Y); auto (320,130) step 30 (mpack 20) | `RowY=110+28*i` (:256) ≠ vanilla; use display/advanced-like 127+30*i (or auto chain) |
| 10 | Right-column X | `SCREEN_STRETCH_FROM_RIGHT(40)` = w−40w/640 | `StretchX(600)` (:765) is algebraically equal — OK (document) |
| 11 | Right-column style | FONT_MENU, edge **1**, ALIGN_RIGHT, 0.7/1.0 | edge currently 2 via shared helper (:659); use edge 1 + scale 0.7/1.0 |
| 12 | Right-column colour | inherits row colour; disabled (14,30,47,255) | pass selected colour; use disabled colour for `RowIsReadOnly` instead of "[RO]" marker (:748-752) |
| 13 | Base CFont state | SetBackground(false,false), Proportional(true), Wrapx(w−10), RightJustifyWrap, CentreSize(w) | NativeMenu_DrawPage bypasses DrawStandardMenus and never restores these; set them |
| 14 | Selection arrow | sprite `m_aFrontEndSprites[0]` @self+0xF8, rect per §2, white | not drawn by menu_native; add (CSprite2d::Draw 0x728350, rect uses StretchX for 5/32/47) |
| 15 | Arrow xOffset | LEFT x−40; RIGHT x+40; CENTER x−40−w/2 | implement exact formula (no current arrow) |
| 16 | Leading text row (TEXT) | FONT_SUBTITLES, 0.49/1.2 lang-scale, edge2, (74,90,107), (60,97) | N/A for current pages; use if a prompt row is added |
| 17 | Back row | normal item action 2, FEDS_TB, type 11, x=320, center, explicit Y | menu_native Back uses x=320/align3 (:725-735) but center orientation 3 is wrong (row 8) |
| 18 | Slider visual | 16 bars, 500/125(95)/4/20/100/3, colors selected/normal, shadow (0,0,0,200) | not implemented; implement if numeric rows get slider rendering |
| 19 | L/R input | edge via 0x573920/0x573990; held repeat 200 ms; wheel/analog ±1 | menu_native debounce 180 ms via GetTickCount (:845) vs vanilla 200 ms timer; align |
| 20 | L/R dispatch scope | only `TI_OPTION(12)` gets ProcessMenuOptions(LR)+CheckSliderMovement | menu_native uses its own kinds, fine; keep type=12 for setting rows (:660) |
| 21 | Sounds | move HIGHLIGHT(3); accept SELECT(1)/ERROR(4); back BACK(2); open START(0); SFX NOISE_TEST(5) | menu_native plays none (relies on vanilla UserInput paths only); emit via 0x506EA0 |
| 22 | Navigation wrap | skip action 20; wrap 0/1; count>1 via 0x573E70 | menu_native relies on vanilla ProcessUserInput; keep table action 0 terminator |
| 23 | ESC close | 0x576B70 screens 41/16/22 only while active; in-menu ESC→BACK outside main set | native page (screen 4) ESC goes GoBack → hook pops stack; OK |
| 24 | Switch side effects | prev=cur, controllerError=0, ResetHelperText, display temp reset, audio, main-menu cases | OpenNativeRoot/ClosePageToAdvanced write only 0x15E/0x15D/0x54 (:790-810); call ResetHelperText 0x57CD30 + zero 0x1AEA |
| 25 | Screen 4 slot | vanilla title FEH_DIS, parent 33, start 2, 9 items | menu_native overwrites slot 4 (parent 27, start 0); intentional page swap — document |
| 26 | startEntry on return | used only by vanilla GO_BACK path (screen4→2 etc.) | native hook intercepts GO_BACK; if fallback matters set slot4 startEntry=7 (SkyGFX+ row on 27) |
| 27 | Number-of-options cache | key 0x8CDFF0, count 0xBA8269 | after rewriting slot 4 rows, invalidate `*(int*)0x8CDFF0=-1` or recount (stale count breaks wrap/up/down) |
| 28 | Draw call site | 0x57BA58 `E8 43 DA FF FF` → 0x5794A0, arg=1 | verified in menu_native (:996) — OK |
| 29 | ProcessMenuOptions hook | 0x576FE0 prologue bytes `8B 44 24 0C 53`, ret 0xc | verified (:961) — OK |
| 30 | SwitchToNewScreen hook | 0x573680 prologue `56 8B F1 8A 86 5D 01 00 00`, ret 4 | verified (:979) — OK |
| 31 | Highlight row exclusion | arrow hidden screens 13/14/18; selection colour needs 0x78 | honour 0x78 and avoid arrow on those screens if reused |
| 32 | AdvRow placement | vanilla screen 27 row7 is Back at (320,360,center); menu_native moves Back to row8 (320,365) and inserts SkyGFX+ row7 (320,320) | matches page-opener hack; fix center orientation (row 8) |

## Unknowns / gaps

- `ItemSliderMove` has no symbol or address in gta-reversed; assumed alias of `CheckSliderMovement 0x573440` (unverified).
- `PlayMenuSound` not found; sound contract taken from `CAudioEngine::ReportFrontendAudioEvent` @ 0x506EA0.
- Vanilla screen-27 `m_nStartEntry=3` is a data quirk (returns cursor to Display row 3, not Advanced row 6); not explained by code.
- menu_native's interaction with the `GetNumberOfMenuOptions` cache (0x8CDFF0/0xBA8269) and with `m_bMapLoaded` at texture-reload time not runtime-tested.
- No runtime screenshots captured; all constants are static disasm/source agreement (T2), not oracle-verified gameplay.

Fix type: docs | Duration: 2026-12-25T15:09:23Z-2026-12-25T15:09:52Z | Files: docs/reports/native-menu-vanilla-conventions.md
verdict: DONE (checklist rows: 32; unknowns listed above)
tier: T2 | gaps: ItemSliderMove alias, PlayMenuSound, startEntry quirk, cache/runtime validation
