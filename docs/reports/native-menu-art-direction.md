# Native menu art direction — GTA SA v1.0 US frontend drawing rules for SkyGFX+ pages

Scope: `E:/games/gtasa_skygfx_plus/gta_sa.exe` (PE base 0x400000, unpacked) + gta-reversed (`E:/SDKs/gta-reversed/source/game_sa`, cited `GR:<file>:<line>`) + `E:/games/gtasa_skygfx_plus/models/fronten*.txd` [RD]. Read-only docs lane; no code edited.
Tags: [DECOMP] exe VA + instruction bytes; [GR] gta-reversed source; [RD] bytes read from exe/TXD. Tier: **T2** (exe disasm and GR agree; no in-game screenshot pass).
Read first: `docs/reports/native-menu-vanilla-conventions.md`, `docs/reports/native-menu-polish.md`.

## 1. Per-frame flow: DrawFrontEnd 0x57C290 → DrawBackground 0x57B750

`DrawFrontEnd` @0x57C290 [DECOMP 0x57C293-0x57C32A; GR:Frontend/MenuManager_Draw.cpp:77-98]:
- `if (m_bDontDrawFrontEnd[+0x32]) return` 0x57C293. `CFont::SetAlphaFade(255)` 0x57C29E/0x719500. `CSprite2d::InitPerFrame` 0x57C2AB/0x727350. `CFont::InitPerFrame` 0x57C2B0/0x719800. `DefinedState2d` 0x57C2B5/0x734750. `SetFrontEndRenderStates` 0x57C2BC/0x573A60.
- `m_RadioAvailable[+0x1AE9] = !0x506FF0()` 0x57C2C6-0x57C2D6.
- screen 42 (INITIAL) → `m_bMainMenuSwitch[+0xE9] ? 34 : 41` 0x57C2DD-0x57C2F7 (`sete/dec/and 0xf9/add 0x29`).
- item==0 && item0.action==TEXT(1) → item=1 0x57C2FD-0x57C31A. Tail-jmp `DrawBackground` 0x57C324.

`DrawBackground` @0x57B750 [GR:121-361; DECOMP]:
1. Gate `m_bTexturesLoaded[+0x15C]` 0x57B756. **Background sprite = table lookup per screen**: byte table 0x57C24C (44 entries, indexed by `m_nCurrentScreen[+0x15D]`, `cmp eax,0x27; ja default`) → jump table 0x57C22C → one of 8 `mov al,imm` bodies 0x57B77E-0x57B79A; stored to `m_BackgroundSprite` @0xBA8298 (=self+0x1B50) 0x57B7A7 [GR:MenuManager.h:274; GR:Frontend/MenuManager_Draw.cpp:126-153 states the same mapping via SCREEN_* aliases]. Values:

| screens | sprite id | file |
|---|---|---|
| 0 STATS, 28 LANGUAGE, 35 QUIT_ASK | 0x0F=15 BACK4 | GR:127-130 |
| 1 NEW_GAME, 26 USER_TRACKS, 33 OPTIONS | 0x0E=14 BACK3 | GR:131-134 |
| 2 BRIEF, 9 LOAD, 10 DELETE, 16 SAVE | 0x0D=13 BACK2 | GR:135-139 |
| 3 AUDIO | 0x10=16 BACK5 | GR:140-141 |
| **4 DISPLAY, 27 DISPLAY_ADV** | **0x12=18 BACK7** | table[4]=table[27]=4 → 0x57B796 |
| 5 MAP, 38 CONTROLS_DEFINITION | 0x00 = none drawn | GR:144-146 (`test al,al; je` 0x57B7CC/0x57B9C8) |
| 36 CONTROLLER_SETUP, 39 MOUSE | 0x11=17 BACK6 | GR:147-149 |
| all others (6-8,11-25,29-34,37,40-43) | 0x13=19 BACK8 | GR:150-151 |

2. **Background rect is switched on sprite id (13..19)**, not screen: `add eax,-0xd; cmp eax,6; ja default; jmp [eax*4+0x57C274]` 0x57B7D5-0x57B7E1 [DECOMP]. Mapping (constants 256=0x43800000, 128=0x43000000, 300=0x43960000, 200=0x43480000):
   - 13 BACK2, 14 BACK3, 15 BACK4, 17 BACK6, **18 BACK7** → `{w−StretchX(256), 0, w, StretchY(256)}` (bodies 0x57B7E8 / 0x57B84B / 0x57B8B6; GR:159-165 wrote the same set under mislabelled `SCREEN_*` aliases).
   - 16 BACK5 → centered `{w/2−StretchX(128), 0, w/2+StretchX(128), StretchY(256)}` 0x57B86B.
   - 19 BACK8 → `{w−StretchX(300), 0, w, StretchY(200)}` 0x57B910.
   So **screens 4 and 27 both show back7 (512×512 tex [RD]) squashed into a 256×256 panel anchored top-right, over black** — that is the entire backdrop; there are no wainscot/tile layers, no animated background, no logo sprite on options screens.
3. Full-frame fill: `CSprite2d::DrawRect({−5,−5,w+5,h+5}, MENU_BG(0,0,0,255))` 0x57B96E-0x57B9B0 (call 0x727B60); then `m_aFrontEndSprites[id].Draw(rect, CRGBA(255,255,255,255))` only if id≠0, element address `esi + id*4 + 0xF8` 0x57B9C0-0x57B9FD (call 0x728350) [GR:193-199].
4. Only screen 5 (MAP) calls PrintMap() here (saves/restores `m_vMapOrigin`/`m_fMapZoom`) 0x57BA02-0x57BA3F.
5. Branch @0x57BA42: screen 0x26(38) → `DrawControllerSetupScreen` 0x57F300 (0x57BA66); screen 0x2B(43) → `DrawQuitGameScreen` 0x57D860 (0x57BA5F); **else `push 1; call 0x5794A0` at 0x57BA57-0x57BA58 → `DrawStandardMenus(true)`** [GR:216-223]. (menu_native hooks this call site.)
6. After DrawStandardMenus: (a) `m_ControllerError[+0x1AEA] != 0` → MessageScreen(FEC_ER3/ER2/ERI) + `CFont::RenderFontBuffer`; auto-clears after 7000 ms or ESC>1000 ms 0x57BA6B+ [GR:227-260]; (b) `m_bScanningUserTracks` → "SCANNING USER TRACKS" bar: bg rect (50,50,50,255), 5-px marker (225,225,225) bouncing ±5 px every 4th frame (`CTimer::m_FrameCounter & 4`) in x∈[w/2−50,w/2+50] at y=w/2−h/6 [GR:261-297]; (c) else `m_DisplayTheMouse[+0xB8]` → cursor: shadow rect at mouse+`StretchX(6)/StretchY(3)` size `SCREEN_STRETCH_X(24)/SCREEN_SCALE_Y(21)` colour (100,100,100,50); main rect at mouse size `SCREEN_STRETCH_X(18)/SCREEN_SCALE_Y(18)` white; sprite 23 `mouse` (ptr esi+0x154), sprite 24 `crosshair` (esi+0x158) only when screen==5 && LMB && mouse inside `{60,60,w−60,h−60}` [DECOMP 0x57BF62-0x57C22A; GR:340-361].
- **No fade/animation layers anywhere in this path**: screen switches hard-cut (SwitchToNewScreen has no timer, GR:MenuManager.cpp:409-478); text scroll/fade only on STATS (40 ms step, GR:Frontend/MenuManager_Pages.cpp:420-459), BRIEF (700 ms arrow blink, Pages.cpp:542-567) and helper alpha (§5). Font buffer is flushed by callers/error branch (`RenderFontBuffer`/`DrawFonts` GR:MenuManager_Draw.cpp:252,301,341).
- **Music/SFX hooks** (no dedicated menu music; radio is the bed): entering AUDIO(3) `AudioEngine.StartRadio(station, NORMAL)`, leaving it `StopRadio` + `AE_FRONTEND_RADIO_RETUNE_STOP` [GR:MenuManager.cpp:458-464]; menu open/close `AE_FRONTEND_START(0)` + `m_bMenuActive` toggle [GR:Frontend/MenuManager_Input.cpp:608,719]; all SFX via `CAudioEngine::ReportFrontendAudioEvent` @0x506EA0, ids [GR:Enums/eAudioEvents.h:13-18]: START 0, SELECT 1, BACK 2, HIGHLIGHT 3, ERROR 4, NOISE_TEST 5 — move→HIGHLIGHT (Input.cpp:93,250,266), accept→SELECT (179,303), reject→ERROR (305,322), back→BACK (319), SFX-volume→NOISE_TEST (181), slider change on special screens→SELECT (472).

## 2. Front-end sprite array `m_aFrontEndSprites` (self+0xF8, 25 × 4-byte RwTexture*)

Layout: `self+0xF8+4*i`; 25 entries (0..24) = 0xF8..0x15B, then `m_bTexturesLoaded` +0x15C [GR:MenuManager.h:212-218, MenuManager_Internal.h:203-205; DECOMP lea `esi+edx*4+0xf8` 0x57B9F6]. Names [GR:MenuManager_Internal.cpp:6-37], sizes [RD fronten1/2/3_pc.txd]. Loaded in one batch by `LoadAllTextures` (0x572EC0) from fronten1 (0-12), fronten2 (13-20), fronten3 (21-22), fronten_pc (23-24) [GR:MenuManager.cpp:248-251].

| idx | name | tex px | used by | drawing |
|---|---|---|---|---|
| 0 | arrow (+mask arrowA) | 64×128 | selection marker (`DrawStandardMenus`) | white tint; rect §3; art is a right-pointing blue-grey (139,165,197) arrow with black shade [RD], no flip for right-aligned rows |
| 1-12 | radio_playback, radio_krose..radio_TPLAYER | 128×128 (1) | `PrintRadioStationList` AUDIO only | non-current: 35×35 at `StretchX(47*(i−1)+44), StretchY(300)`, colour (255,255,255,30); current: 60×60 at `StretchX(47*i−15), StretchY(290)`, white [GR:Pages.cpp:573-598] |
| 13-19 | back2..back8 | 512×512 (13-18), 512×256 (19) | background (§1) | rect above, white |
| 20 | map | 512×512 | `PrintMap` only: `m_apBackgroundTextures[7]` at `StretchX(origin.x±zoom), StretchY(origin.y±zoom)`, white [GR:Pages.cpp:235-241] | — |
| 21,22 | back8_top (512×32), back8_right (32×64) | fronten3 | **no reference in PC code** (GR grep) | spare, PS2-widescreen leftovers |
| 23,24 | mouse (mousea), crosshair (crosshaira) | 32×32 | cursor (§1.6) | white / shadow |

**Widget verdict: vanilla has no checkbox, slider-arrow, scrollbar or highlight-bar sprite.** The only reusable arrow art is sprite 0; toggles are the right-column strings `FEM_ON`/`FEM_OFF` [GR:Draw.cpp:583-585]; numbers are plain strings [GR:Draw.cpp:648-660]; sliders are 16 rect bars (§3); the only filled highlight bar in the whole frontend is the controls-setup row (`MENU_TEXT_SELECTED` rect + white text, GR:Draw.cpp:1248-1257; border rect (49,101,148,100) 1238-1244) — do not reuse it on option pages.

## 3. Exact drawing conventions (inside DrawStandardMenus 0x5794A0)

Prologue [GR:382-387; DECOMP 0x5794AA-0x579501]: `SetBackground(false,false)`, `SetProportional(true)`, `SetOrientation(LEFT=1)`, `SetWrapx(w−10)`, `SetRightJustifyWrap(10)`, `SetCentreSize(w)`.

- **Screen title** [DECOMP 0x579557-0x579698; GR:399-408]: `SetOrientation(ALIGN_LEFT=1)` (push 1 @0x579583); `SetFontStyle(FONT_GOTHIC=0)` (push 0 @0x57958C); `SetScale(StretchX(1.3)=0x3fa66666, StretchY(2.1)=0x40066666)` @0x57959D/0x5795BF; `SetEdge(1)` @0x5795E8/0x719590; `SetColor(HudColour.GetRGB(3))` = HUD_COLOUR_LIGHT_BLUE **(172,203,241,255)** @0x5795F2/0x58FEA0 [GR:HudColours.cpp:23]; `SetDropColor(HudColour.GetRGB(5))` = HUD_COLOUR_BLACK **(0,0,0,255)** @0x57960E; `PrintString(StretchX(40)=0x42200000, StretchY(28)=0x41e00000, TheText.Get(titleKey))` @0x579698/0x71A700. No panel/bar behind it. Text height = 18×scaleY = 37.8 px (y 28..66) [GR:Font.cpp:783-787 GetHeight]. Shown only if `drawTitle && titleKey[0] && !(screen==5 && !m_bMapLoaded)`. Title key of both our screens is `FEH_DIS`.
- **Leading description row** (optional, item0 action TEXT=1) [GR:412-444; DECOMP 0x5796B4-0x5798A6]: wrap `w−40`; `FONT_SUBTITLES(1)`; `SetScaleForCurrentLanguage(StretchX(0.49), StretchY(1.2))` (exe 0.49 = 0x3efae147); `SetEdge(2)`; colour NORMAL, drop MENU_BG; LEFT; `PrintString(StretchX(60), StretchY(97))`.
- **Row labels** [GR:454-495; DECOMP 0x5798A6-0x579B6D]: `FONT_MENU(2)`; normal rows `SetScale(StretchX(0.7), StretchY(1.0))`, `SetEdge(2)`; save slots only: 0.42/0.95 edge 1. `SetDropColor(HUD BLACK)`. Colour: `i==m_nCurrentScreenItem && m_bMapLoaded[+0x78]` → **MENU_TEXT_SELECTED (172,203,241,255)** @0x579A56; else **MENU_TEXT_NORMAL (74,90,107,255)** @0x579A82; drop (0,0,0,255) @0x579A3D-0x579A47. Orientation: align 1 LEFT→1, 2 RIGHT→2, **anything else (0/3)→ALIGN_CENTER 0** @0x579AB6-0x579AC9. Position `PrintString(StretchX(X), StretchY(Y))`; auto-layout only for X==Y==0 (origin (320,130), step lineHeight=30, mpack 20). Glyph box 18 px tall.
- **Row table of our two screens** [RD exe 0x8CE008+0xE2*n; GR:FrontendScreensPC.h:63-78,354-369]: screen 4 = FEH_DIS, parent 33, start 2; rows at (57,127) then step 30 → 127,157,187,217,247,277; row6 "Advanced" (320,320,center), row7 "Restore Defaults" (320,365), row8 Back auto → (320,395,center). Screen 27 = FEH_DIS, parent 4, start 3; rows 0-6 (57,127..307); row7 Back (320,360,center).
- **Right column / option values** [GR:697-709; DECOMP 0x57A204-0x57A405]: `FONT_MENU`, `SetEdge(1)`, `ALIGN_RIGHT(2)`, scale 0.7/1.0 (audio row5 0.56; slots 0.35/0.95), `PrintString(SCREEN_STRETCH_FROM_RIGHT(40)=w−40w/640 ≡ StretchX(600), y, value)`; **no SetColor → inherits selected/normal**; disabled overrides with **MENU_TEXT_DISABLED (14,30,47,255)** [GR:662-672]. Values: ON/OFF, GXT names, `std::format` numbers. **No arrow glyphs and no per-row sliders on option rows.**
- **Sliders** (only brightness/vol/drawdist/sens actions) [GR:774-798,1322-1362; DECOMP 0x576860]: `DisplaySlider(StretchX(500), StretchY(125), StretchY(4), StretchY(20), StretchX(100), value01, (int)StretchX(3))`; 16 bars, factor 0.0625 [0x858620], threshold 0.03125 [0x864E10]; active bar SELECTED, inactive NORMAL; shadow rect offset `+StretchX(2)/+StretchY(2)` colour **MENU_SHADOW (0,0,0,200)**.
- **Selection arrow** [GR:711-744; DECOMP 0x57A40D-0x57A5F0]: for selected row with text, screen not MAP/BRIEF, `m_bMapLoaded`, screen not 13/14/18: sprite 0 white, rect `{xOff, y−StretchX(5), xOff+StretchX(32), y+StretchX(47)}` where xOff = `x−StretchX(40)` (align LEFT), `x+StretchX(40)` (RIGHT), else `x−StretchX(40)−GetStringWidth(text,1,0)*0.5`; xOff truncated by `__ftol` @0x57A503 (menu_native `(int)` matches). CRect ctor arg order is (left, y1, right, y2); struct fields are left, top=y2, right, bottom=y1 [GR:Core/Rect.h:46-61].
- **Back / nav rows**: just table items — `action=2 BACK, type=11 TI_ENTER, "FEDS_TB", X=320, align 3, explicit Y` or auto; nav = `action=5 MENU, TI_ENTER, X=320, align 3`, no right column [GR:FrontendScreensPC.h:74-76,367]. No styling special-case in draw code.
- **Keyboard-binding rows** (controls screen only, GR:Draw.cpp:1169-1305): action name FONT_MENU 0.4/0.6 at X=40, Y=i*spacing+69; bindings FONT_SUBTITLES 0.3/0.6 white at X=270+75*k; active row = filled SELECTED rect; unbound = MENU_ERROR (200,50,50,255) `FEC_UNB`; blinking prompt `FEC_QUE` drawn in MENU_BG colour every 150 ms (`m_InputWaitBlink`, GR:1136-1144). Not used by SkyGFX+ pages.
- **Helper text footer** `DisplayHelperText` @0x57E240 [DECOMP 0x57E240-0x57E3B8; GR:MenuManager.cpp:949-1006]: `SetScale(StretchX(0.4)=0x3ecccccd, screen==MAP ? StretchY(0.5) : StretchY(0.6)=0x3f19999a)`; `FONT_MENU` (push 2 @0x57E27F); `ALIGN_RIGHT(2)` @0x57E286; `SetEdge(0)` @0x57E28D; `x=StretchX(610)=0x44188000`, `y=SCREEN_STRETCH_FROM_BOTTOM(10)=H−StretchY(10.0=0x41200000)`; `PrintStringFromBottom` 0x71A820 (y is text bottom; glyph height 18×0.6=10.8 → occupies y≈H−21..H−10, right edge 610 = 30 px right margin). Colour `CRGBA(255,255,255,alpha)`; alpha state: `m_HelperText` +0x1B18, `m_nHelperTextFadingAlpha` +0x1AEC (set 300=0x12C by SetHelperText 0x57CD1A / ResetHelperText), `m_HelperTextUpdatedTime` 0xBA82A0 (+0x1B58). Fade: if helper set and ≠FET_APP, every >10 ms `alpha−=2`; <1 → reset to none/300; displayed alpha=min(alpha,255) [DECOMP 0x57E2E4-0x57E334]. **No string cache** — key resolved each frame from `TheText.Get` (0xC1B340, call 0x6A0050). Key selection [GR:MenuManager.cpp:978-1001]: helper id (FET_APP/HRD/RSO/SCF/SCS/STS) else selected item's action: BACK(2)→`FEH_BPO`; MENU(5)/CTRLS_JOYPAD/FOOT/CAR→`FEH_JMP`; USER_TRACKS_SCAN→`FEH_SNC`; RESOLUTION→`FET_MIG`; default (screen≠0)→`FET_MIG` ("LEFT / RIGHT / MOUSEWHEEL - ADJUST"). Tail-called only on screens {0,3,4,26,27,36,39,40} [GR:803-820].

## 4. Palette, colour fields, fonts

| role | RGBA | source / storage |
|---|---|---|
| title + selected text | (172,203,241,255) | HUD_COLOUR_LIGHT_BLUE idx 3 @0xBAB22C [GR:HudColours.cpp:23]; DECOMP 0x5795F2, 0x579A5D-0x579A6C (push 241,203,172,255) |
| normal text | (74,90,107,255) | MENU_TEXT_NORMAL literal [GR:MenuManager.h:312]; DECOMP 0x579A82-0x579A9B (107,90,74,255) |
| disabled text | (14,30,47,255) | MENU_TEXT_DISABLED [GR:MenuManager.h:309]; GR:Draw.cpp:662-672 |
| black / drop / bg | (0,0,0,255) | MENU_BG = HUD_COLOUR_BLACK idx 5 [GR:MenuManager.h:299; HudColours.cpp:25] |
| helper text | (255,255,255,alpha) | MENU_TEXT_WHITE [GR:MenuManager.h:314]; DECOMP 0x57E2AA/0x57E339 |
| light gray hdr | (225,225,225,255) | MENU_TEXT_LIGHT_GRAY [GR:MenuManager.h:311] (DrawWindow, scanning bar, briefs arrows, SmallMessageScreen, DrawWindowedText) |
| shadow | (0,0,0,200) | MENU_SHADOW [GR:MenuManager.h:308] (slider shadows) |
| controller border | (49,101,148,100) | MENU_CONTROLLER_BG [GR:MenuManager.h:301]; Draw.cpp:1243 |
| error | (200,50,50,255) | MENU_ERROR [GR:MenuManager.h:303]; unbound controls only |
| progress bg / map bg | (50,50,50,255) / (111,137,170,255) | MENU_PROGRESS_BG / MENU_MAP_BACKGROUND [GR:MenuManager.h:307,304] |
| cursor shadow | (100,100,100,50) | DECOMP 0x57C18F (push 0x32,0x64×3); GR:353 |

CMenuManager holds **no colour fields** — only literals/HudColour. State fields touched by drawing: `m_aFrontEndSprites` +0xF8, `m_bTexturesLoaded` +0x15C, `m_BackgroundSprite` +0x1B50 (0xBA8298), `m_HelperText` +0x1B18, `m_nHelperTextFadingAlpha` +0x1AEC, `m_HelperTextUpdatedTime` +0x1B58 (0xBA82A0), `m_bMapLoaded` +0x78, `m_nCurrentScreen` +0x15D, `m_nCurrentScreenItem` +0x54, `m_bDontDrawFrontEnd` +0x32, `m_bMainMenuSwitch` +0xE9, `m_DisplayTheMouse` +0xB8, `m_nMousePosX` +0xBC, `m_nMousePosY` +0xC0, `m_ControllerError` +0x1AEA, `m_RadioAvailable` +0x1AE9 [DECOMP refs above; GR:MenuManager.h:117-277].

Fonts: `eFontStyle { FONT_GOTHIC=0, FONT_SUBTITLES=1, FONT_MENU=2, FONT_PRICEDOWN=3 }` [GR:Font.h:78-83]. `SetFontStyle` @0x719490 maps: PRICEDOWN→(tex1,style1); MENU→(tex0,style2); else (tex=style, style0) [GR:Font.cpp:510-526]. `SetEdge(n)` @0x719590 sets outline size n and clears shadow (outline ≠ shadow) [GR:Font.cpp:569-575]; `SetOrientation` only sets two bools → value 3 behaves as LEFT [GR:Font.cpp:600-603]; `SetScaleForCurrentLanguage` scales width ×0.8 for FR/DE/IT/ES [GR:Font.cpp:473-483]; `GetHeight()=18×scale.y` [GR:Font.cpp:783-787]; `PrintStringFromBottom` subtracts height from y [GR:Font.cpp:750-757].

## 5. Animation / timing summary

- Selection: instant (colour + arrow), no transition, no cursor blink on option pages.
- Helper fade: −2 alpha per >10 ms tick, 300→reset at <1; FET_APP never fades (§3).
- Controls redefine prompt blink 150 ms (Draw.cpp:916-922,1136-1144); briefs arrows 700 ms (Pages.cpp:542-567); stats scroll 40 ms (Pages.cpp:420-426); scanning marker 4 frames (Draw.cpp:284-295).
- Repeat/held keys: navigation is edge-triggered (`IsDown/JustPressed`); only sliders repeat, gated 200 ms via `m_SlideLeftMoveTime/m_SlideRightMoveTime` (GR:Input.cpp:201-206); mouse-wheel ±1 (GR:Input.cpp:229-235); controls screen key-repeat 200 ms (Input.cpp:361-364).
- Mouse hover selects row when `StretchY(Y) ≤ mouseY ≤ StretchY(Y+26)` (row Y band, no X test) and plays HIGHLIGHT (GR:Input.cpp:48-71,90-94) — row Y grid must stay ≤30 px apart for hover to match the 26-px band.
- Screen switch: no fade; SwitchToNewScreen only resets helper/controllerError/prev (+ audio/display side effects) (GR:MenuManager.cpp:409-478).

## 6. SkyGFX+ art-direction proposal (no new art, vanilla primitives only)

Composition (screen 4 pages; screen 27 adv row already sits inside vanilla back7):
1. **Backdrop**: leave vanilla — black frame + back7 256×256 top-right panel auto-drawn by DrawBackground §1 (never change `m_BackgroundSprite`, never draw over the panel except text/values at the vanilla right-column X).
2. **Title**: render `SKYGFX+` (root/category/section name on sub-pages, e.g. `SKYGFX+ - VEHICLES`) with the exact title style (FONT_GOTHIC 1.3/2.1, edge 1, (172,203,241), drop black, LEFT, (40,28)). This is the brand accent: same blue as vanilla titles, no new colour. Risk: '+' glyph in FONT_GOTHIC is unverified on screen (GXT uses '+' in control strings; check in-game; fallback title "SKYGFX PLUS").
3. **Optional description line**: one TEXT-style subtitle at (60,97), FONT_SUBTITLES 0.49/1.2, edge 2, (74,90,107) — only if a page needs a sentence (vanilla New-Game-Ask style). Otherwise skip; it consumes the Y 97-120 band.
4. **Rows**: use DrawStandardMenus conventions verbatim (§3): FONT_MENU, 0.7/1.0, edge 2, X=57, Y=100+30·i, selected colour gated on +0x78, drop black. Values right-aligned at StretchX(600), edge 1, inherit row colour; disabled/read-only in (14,30,47).
5. **Toggles/checkboxes**: right column `ON` / `OFF` (literal FEM_ON/FEM_OFF strings); never `[X]`/`[✓]`.
6. **Numbers/sliders**: right column bare value (like AA "N" / resolution string). Optional slider: reuse DisplaySlider bars (16 bars, SELECTED/NORMAL, MENU_SHADOW) only if placed clear of the top-right panel/labels; recommended default = no slider on our pages.
7. **Selection arrow**: sprite 0, exact rect/gating/xOff formula §3 (it is the only selection affordance).
8. **Nav rows**: "More" and "Back" as centered rows X=320, align 3, TI_ENTER(11), action MENU(5)/BACK(2) → automatic selection colour, arrow, HIGHLIGHT/SELECT/BACK sounds and helper footer (`FEH_JMP` / `FEH_BPO`) with zero extra code.
9. **Footer**: DisplayHelperText only (already called on screen 4/27); do not add a custom help bar or text box — vanilla has none on options pages.

**12-slot geometry** (title 40/28; row glyph box 18 px tall):

| slot | X | Y | align | type/action | notes |
|---|---|---|---|---|---|
| 0-9 | 57 | 100,130,…,370 | LEFT(1) | 12 TI_OPTION / setting | label + right value at 600 |
| 10 | 320 | 400 | CENTER(3) | 11 TI_ENTER / 5 MENU | "More" (if >10 rows) or 11th setting |
| 11 | 320 | 430 | CENTER(3) | 11 TI_ENTER / 2 BACK | centered → no right column |

Last row must be centered Back: a right-column value at Y=430 would collide with the helper footer (top ≈ H−21 = 427, right 30 px). With ≤11 rows: settings 100..(100+30·(n−1)) then Back at 400 (n=11) or 430 (n=12); Do not exceed Y=430 (430+18=448 = canvas bottom, outline clips 1 px).

**Must be avoided**: any new texture/sprite/font; colours outside the table in §4 (gold/cream/red/cream HUD colours are HUD money colours, not menu); filled highlight bars on option rows; checkboxes; `<`/`>` arrow glyphs or per-row sliders on option rows; custom title bars/panels/dividers (no line primitive exists except DrawRect); changing `m_BackgroundSprite`; overlapping the footer band (y>427, x>520); fades, slides, bounce or typing animations; extra SFX calls (vanilla UserInput emits them from action types); `ALIGN=3` expecting left (it maps to CENTER); right-column text on centered rows; item types outside 11/12 for rows (breaks hover/input dispatch).

## 7. Implementer checklist

| # | property | exact value / address | call / site |
|---|---|---|---|
| 1 | backdrop sprite for screens 4 & 27 | 18 (back7), rect {w−StretchX(256),0,w,StretchY(256)} | automatic in DrawBackground 0x57B750; table 0x57C24C[4]=0x57C24C[27]=4 → 0x57B796 |
| 2 | black frame | DrawRect({−5,−5,w+5,h+5}, (0,0,0,255)) | 0x57B96E-0x57B9B0, 0x727B60 |
| 3 | title style | FONT_GOTHIC(0), 1.3/2.1, edge 1, (172,203,241), drop (0,0,0), LEFT, (StretchX 40, StretchY 28) | 0x579583-0x579698; menu_native DrawMenuTitle |
| 4 | row font/scale/edge | FONT_MENU(2), StretchX(0.7)/StretchY(1.0), edge 2 | 0x5799AC, 0x579A23-0x579A25 |
| 5 | row colours | selected (172,203,241) iff i==item && +0x78; else (74,90,107); drop (0,0,0) | 0x579A3D-0x579A9C |
| 6 | row grid | X=57, Y=100+30·i; glyph height 18 px; hover band [Y,Y+26] | GR:Input.cpp:48-55; GR:Font.cpp:783 |
| 7 | right column | FONT_MENU, edge 1, RIGHT, 0.7/1.0, x=StretchX(600), inherits colour, disabled (14,30,47) | 0x57A204-0x57A405; GR:Draw.cpp:697-709 |
| 8 | selection arrow | sprite 0 white, xOff per align (x∓40 / x−40−w/2, int-truncated), rect {xOff, y−StretchX(5), xOff+StretchX(32), y+StretchX(47)}; gated +0x78 and not screens 5,2,13,14,18 | 0x57A40D-0x57A5F0; GR:Draw.cpp:711-744 |
| 9 | More / Back rows | X=320, align 3, type 11, action 5 / 2, centered, no right text, explicit Y 400 / 430 | GR:FrontendScreensPC.h:74-76,367 |
| 10 | helper footer | FONT_MENU 0.4/0.6, RIGHT, edge 0, (255,255,255,alpha), x=StretchX(610), y=H−StretchY(10), PrintStringFromBottom | DisplayHelperText 0x57E240; 0x57E2AA-0x57E3AE |
| 11 | helper key source | selected row action: 2→FEH_BPO, 5→FEH_JMP, else FET_MIG | GR:MenuManager.cpp:978-1001 |
| 12 | helper fade state | m_HelperText +0x1B18, alpha +0x1AEC (300→−2/10 ms, reset <1), time 0xBA82A0 | 0x57E2DA-0x57E334; 0x57CD1A |
| 13 | slider look (if used) | 16 bars, 0.0625, threshold 0.03125, SELECTED/NORMAL, shadow (0,0,0,200) +2,+2 | DisplaySlider 0x576860; GR:Draw.cpp:1322-1362 |
| 14 | In-menu input/sfx | action types drive vanilla sounds (HIGHLIGHT 3, SELECT 1, BACK 2, ERROR 4, START 0, NOISE_TEST 5) | ReportFrontendAudioEvent 0x506EA0; GR:Input.cpp:93,179-181,319 |
| 15 | call-site hook | 0x57BA58 `E8 43 DA FF FF` → DrawStandardMenus(1) | menu_native.cpp hook (verified) |
| 16 | title text for our page | literal "SKYGFX+" (not a GXT key) via PrintString; GXT only for vanilla keys | 0x71A700 |

## Gaps

- No in-game screenshot comparison: all geometry is static disasm/GR/TXD agreement (T2).
- '+' glyph availability in FONT_GOTHIC not verified; back7/back sprite visual content only sampled (arrow art colours + shape inspected, backgrounds only sized).
- TXD dimensions for radio sprites 2-12 assumed 128×128 from sprite 1; not individually parsed.
- menu_native.cpp not re-read end-to-end for this lane; geometry claims about it taken from `native-menu-polish.md` + the draw helpers read here.

Fix type: docs | Duration: 2026-12-25T16:06:34Z-2026-12-25T16:09:30Z | Files: docs/reports/native-menu-art-direction.md
verdict: DONE (sprite slots documented: 25; colours documented: 12; checklist rows: 16)
tier: T2 | gaps: no runtime screenshot, FONT_GOTHIC '+' glyph, radio sprite sizes 2-12, background artwork content
