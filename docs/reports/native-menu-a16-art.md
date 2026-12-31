# Native menu A16 — Art / vanilla-plus pass (ch 87)

Lane: A16, single writer for `src/core/menu_native.cpp` (+ bridge/header/internal/sections/vcxproj token held, only `menu_native.cpp` edited). Read-only inputs: `docs/plans/native-menu-perfection-plan.md` ch 71/87/14/70/93–98, `docs/reports/native-menu-art-direction.md`, `docs/reports/native-menu-vanilla-conventions.md`, `E:/games/gtasa_skygfx_plus/gta_sa.exe` (PE base 0x400000), `E:/games/gtasa_skygfx_plus/data/fonts.dat`, `E:/games/gtasa_skygfx_plus/models/fonts.txd`, gta-reversed `Font.cpp`.

## Result

| # | ch 87 step | Status | Evidence |
|---|---|---|---|
| 1 | Art-direction walk (backdrop/title/rows/arrow/helper) | PASS (static, T2) | § Checklist below |
| 2 | `+` glyph in FONT_GOTHIC / FONT_MENU | **NOT a plus** → fallback applied | § Glyph proof |
| 3 | Arrow gating screens 4/27, hidden on 2/5/13/14/18 / `m_bMapLoaded==0` / sprite NULL | PASS (already implemented; pointer read now `SafeReadableSpan`-guarded) | `DrawSelectionArrow` |
| 4 | CFont state snapshot/restore | PASS (implemented) | `CFontStateSave/Restore`, `DrawStandardMenus_Hook` |
| 5 | Receipt one-shot | PASS (string present in deployed ASI) | § Receipt |
| 6 | Runtime screenshot audit 640×448 / game res | **UNVERIFIED** — no game run/screenshot in this lane (static evidence only) | § Gaps |

## Changes (only `src/core/menu_native.cpp`)

1. **Title/brand literal → `SKYGFX PLUS` (single constant).** New `const char* const kBrandTitle = "SKYGFX PLUS";`; `kAdvSkyLabel` and `kRootTitle` both alias it (lines ~44–52). Drives root/category/section/Changed titles (`SetRootTitle`, `SetCrumbTitle`, `DrawMenuTitle` fallback), the screen-27 brand row (`NativeMenu_DrawAdvRow`) and page-open crumb strings (`BuildCrumbs` — first crumb now reads `SKYGFX PLUS` instead of `SkyGFX+`; receipt field format unchanged, not exact-matched by ch 92 grep list).
2. **CFont base state snapshot/restore (ch 87 step 4).** `kCFontStateAddr = 0xC71A60`, `kCFontStateSize = 0x3D` (0xC71A60..0xC71A9C inclusive: colour, scale, slant, justify/centre/right/background/enlarge/prop/blip flags, alpha, bg colour, wrapx, centreSize, rightJustifyWrap, textureId, style, shadow, dropColor, outlineSize, outline/shadow). `CFontStateSave` copies raw bytes to a stack buffer (`SafeReadableSpan` + SEH, no heap); `CFontStateRestore` writes them back under SEH. `DrawStandardMenus_Hook` snapshots before `NativeMenu_DrawPage` and restores after it on both normal return and SEH fault (also restores after the screen-27 `NativeMenu_DrawAdvRow`), so every exit path (bail/fault) leaves CFont as vanilla left it. The 1-byte extension to 0xC71A9C is needed because `SetEdge` 0x719590 writes `0xC71A96`, `0xC71A9B` and `0xC71A9C` (chapter names 0x9B: "outline"; 0x9C is `m_nFontOutlineOrShadow`, Font.cpp:41).
3. **Arrow gating hardened.** `DrawSelectionArrow`: `SafeReadableSpan(self + 0xF8, 4)` before reading `m_aFrontEndSprites[0]`; existing gating unchanged: `self/label`, `m_bMapLoaded` (+0x78), screen != 2/5/13/14/18, sprite != NULL; rect `{int(xOff), y+StretchX(47), int(xOff)+StretchX(32), y−StretchX(5)}`, xOff `x−40` LEFT / `x+40` RIGHT / `x−40−GetStringWidth(lbl,1,0)*0.5` CENTER (int-truncated like `__ftol` at 0x57A503), white tint. Drawn on screen 4 (page) and screen 27 (`SkyGFX PLUS` row 7). Selected-colour gating unchanged (`selected && m_bMapLoaded`).
4. **Receipt (ch 87 step 7 / ch 93).** In `NativeMenu_Install`, after `stage2b installed`: `if(dbglog_first("NativeMenu.art_pass")) dbglog("[NativeMenu] art pass back7=1 arrow=1 font_restore=1 title_glyph=plus_fallback");`. Hash slot of tag `NativeMenu.art_pass` = 37; no collision with any existing `dbglog_first` tag in `src/` (132 tags checked). One-shot.
5. No other files changed; hook/action-type values, receipts, legacyFaithful untouched. No new textures/sprites/fonts/colours; no sliders/checkbox/highlight bars/fade/extra SFX.

## Glyph proof (`+` in FONT_GOTHIC) — decoded, not guessed

- Exe path: `ProcessCurrentString` 0x71A220 → text renderer 0x7199B3 `sub al, 0x20` → `PrintChar` 0x718A10: `0x718B33 mov cl,bl; shr cl,4; 0x718B3A and al,0xf` → cell col = id & 0xF, row = id >> 4, cell 1/16 wide (0x858620) over the 512×512 font2 texture (`CFont::Sprite[0] "font2"` set in `CFont::Initialise`, GR:Font.cpp:154-164). FONT_GOTHIC=0 → texture/index 0, style 0; FONT_MENU=2 → same texture, style 2 (`SetFontStyle` 0x719490) and `FindSubFontCharacter` returns letter id 11 unchanged for `'+'`.
- `data/fonts.dat` font 0 (GOTHIC): `[PROP]` line "8 ( ) * + , - . /" → values 17 17 30 28 28 12 9 21; index 11 (`+`) width 28 (nonzero, so it renders `?` is not triggered).
- `models/fonts.txd`: first texture = `font2`, DXT3 512×512 at file offset 0x100 (header 0x80..0x100: DXT3, 0x0200×0x0200). DXT3 alpha decode of cell col 11 row 0 (x 352..383, y 0..39) = small hook/comma-shaped mark (~6 px ink), **not** a plus; the clean 4-arm cross glyph is cell col 10 row 0 (glyph id 10 = `'*'` 0x2A). Other cells verified against ASCII: id 1 `!`, id 2 `"`, id 33 `A`, id 34 `B`, id 38 `F`, id 42 `J`.
- Conclusion: `+` in either font draws glyph id 11 (hook/mark), so `SkyGFX+` would show a wrong glyph in the title and on the screen-27 row. Chapter 87 step 2 fallback applied: `SKYGFX PLUS`.

## MiMo art checklist (static evidence only; runtime = UNVERIFIED)

| # | Item | Expected (art-direction §7 / ch 14) | Static evidence in `menu_native.cpp` | Status |
|---|---|---|---|---|
| 1 | Backdrop screen 4/27 | vanilla `DrawBackground` 0x57B750 draws sprite 18 (back7) `{w−StretchX(256),0,w,StretchY(256)}` + black fill; `m_BackgroundSprite` (0xBA8298) untouched | No writes to 0xBA8298 / +0x1B50 / sprites array anywhere in `menu_native.cpp`; our hook sits at 0x57BA58 (DrawStandardMenus call inside DrawBackground) after the backdrop; page path never calls `DrawRect`/sprite 13–19 | PASS (static) |
| 2 | Title | FONT_GOTHIC, StretchX(1.3)/StretchY(2.1), edge 1, (172,203,241), drop (0,0,0), LEFT, (StretchX 40, StretchY 28), glyph fallback | `DrawMenuTitle` + `kColTitle`/`kColBlack`/`kTitleScaleX/Y`/`kTitleX/Y`; kBrandTitle `SKYGFX PLUS` | PASS (static) |
| 3 | Row font/scale/edge | FONT_MENU, 0.7/1.0, edge 2, drop black, alignment 1→LEFT 2→RIGHT else CENTER | `DrawMenuRow` (`kFontMenu`, `kRowScaleX/Y`, `g_fontSetEdge(2)`, `kColBlack`), `fontAlign` map | PASS (static) |
| 4 | Row colours | selected (172,203,241) iff selected && `m_bMapLoaded`; else (74,90,107); disabled (14,30,47); drop (0,0,0) | `DrawMenuRow` `color = (selected && mapLoaded) ? kColTextSelected : (rowDisabled ? kColTextDisabled : kColTextNormal)`; non-selectable A12 kinds use disabled colour | PASS (static) |
| 5 | Row grid | X=57 (left rows), Y=100+30·i, ≤12 slots, Back centred, no right column on centred rows | `kRowX=57`, `kRowFirstY=100`, `kRowStepY=30`, `kCenterX=320`; right column gated `it.m_X < kCenterX` | PASS (static) |
| 6 | Right column | FONT_MENU, edge 1, RIGHT, 0.7/1.0, x=StretchX(600), inherits colour / disabled (14,30,47) | `DrawMenuRow` right column block (`kValueX=600`, `g_fontSetEdge(1)`, `kFontRight`, `valueDisabled ? kColTextDisabled : color`) | PASS (static) |
| 7 | Selection arrow | sprite 0 white, rect `{xOff, y−StretchX(5), xOff+StretchX(32), y+StretchX(47)}`, xOff formula + int truncation, gated map loaded / sprite NULL / screens 2,5,13,14,18, drawn on 4/27 | `DrawSelectionArrow`, `kArrowLeftPad/Width/Up/Down`; called from `DrawMenuRow` when `selected && mapLoaded && lbl[0] && !rowDisabled`; screen 27 via `NativeMenu_DrawAdvRow` | PASS (static) |
| 8 | Nav rows | More/Back centred X=320 align 3 type 11 action 5/2, no right text | `ApplyAdvancedRowEdit`/page items: Back action 2 type 11, More action 5 type 11, X=320 align 3 | PASS (static) |
| 9 | Helper footer | vanilla `DisplayHelperText(self,NULL)` last | `NativeMenu_DrawPage` tail `__try { g_displayHelperText(self, NULL); } ...` — inside CFont snapshot window | PASS (static) |
| 10 | Forbidden art | no checkboxes/sliders/`<`/`>`/highlight bars/panels/new textures/fades/extra SFX | none added; no `DrawRect`, no new sprites/textures | PASS (static) |
| 11 | CFont restore | vanilla state outside our page | `CFontStateSave/Restore` in `DrawStandardMenus_Hook` for page path (return + SEH fault) and screen-27 row | PASS (static), runtime UNVERIFIED |
| 12 | Screenshots 640×448 + game res (root/category/section/More/Back/presets/reset/info/diag) | no clipping, `+` correct, margins, footer collision | not rendered in this lane | UNVERIFIED |

## Receipt

`skygfx.asi` (3,045,888 bytes) contains: `"[NativeMenu] art pass back7=1 arrow=1 font_restore=1 title_glyph=plus_fallback"` at file offset 0x254B48, `"NativeMenu.art_pass"` at 0x254B30, `"SKYGFX PLUS"` at 0x2535DC (kAdvSkyLabel/kRootTitle alias one literal constant).

## Validation (exact commands, results)

- `tasklist | grep -i gta_sa` → no output, `gta_check_rc=1` (not running; no wait needed).
- `df -h /e` → `E: 112G 108G 3.4G 98% /e` (3.4 GB avail > 500 MB).
- `python tools/fast_build.py --fastest` → exit 0, `0 compiled, 96 up-to-date, 0 failed`; MSBuild Release|Win32 ok; `ASI already deployed (3,045,888 bytes - post-build)`.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,045,888 bytes, mtime `2026-12-25 16:59:12.296893100 +0000` (+1,024 bytes vs previous 3,044,864).
- Skips: no in-game launch/screenshot pass (ch 87 step 6/8 remains for orchestrator/MiMo runtime sign-off); shader compile skipped as up-to-date by `--fastest` (expected, 96/96).

## Residual findings (reported, not fixed in scope)

1. `+` also appears in other native strings drawn through the same FONT_MENU font: `menu_native.cpp` `"Diag Forward+"` (crumb label, receipts only), `"Forward+ stats"` row, `"Forward+ stats unavailable"`; registry labels/desc in `menu_settings.cpp` (`"Forward+ cluster lighting"`, `"Forward+ debug view"`, `"Forward+ empty-tile fallback"`, desc strings) and `menu_sections.cpp` descriptions. Those use glyph id 11 (hook) too. Fixing them means rewording frozen/shared strings (`menu_settings.cpp`/`menu_sections.cpp`, ImGui parity) — outside A16 scope; recommend a follow-up wording pass ("Forward PLUS" / "Fwd+") or accept as vanilla-font artifact.
2. Screen-27 row 7 label is now `SKYGFX PLUS` (was `SkyGFX+`) — deliberate ch 87 step 2 fallback; row index, action type, target and Y unchanged (row 7 at 320,360; Back row 8 at 320,390).
3. `BuildCrumbs` first segment now `SKYGFX PLUS` (same constant).

Fix type: native-menu | Duration: 2026-12-25T16:55:49Z-2026-12-25T16:59:22Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-a16-art.md
verdict: DONE (static art pass; title_glyph=plus_fallback; CFont snapshot/restore; runtime screenshots deferred)
