# Native menu — P0 (V1): Style Spec v1 tokens, helpers, clock scaffolding

Status: implemented, build green, deployed. No visible change (no draw path modified; existing receipts unchanged).
Spec: `docs/plans/gta6-look-menu-rearrangement-plan.md` §2, §3 P0; `docs/reports/gta6-menu-visual-research.md` Style Spec v1.
HEAD: `24d911a297542d35f1b62325ebcc4aa92d1cc722` (working tree; `src/core/menu_native.cpp` untracked before/after).

## Changes (`src/core/menu_native.cpp` only)

- **Font face constants** (`:79-81`): added `kFontSubtitles = 1`, `kFontPricedown = 3` next to existing `kFontGothic` / `kFontMenu`.
- **Palette tokens** (`:121-148`): `kViNight #0D0C1A`, `kViDuskTop #1F1F38`, `kViDuskBottom #0C0D1B`, `kViPanel` rgba(20,19,38,0.88)=`{20,19,38,224}`, `kViPanelBorder` 0.22=`{204,194,245,56}`, `kViDivider` 0.14=`{204,194,245,36}`, `kViSelectedBar` 0.16=`{255,249,203,41}`, `kViSelectedSolid #FFF9CB`, rail `kViRailPink #FFB2C6` / `kViRailCoral #FF8C70` / `kViRailOrange #FF914D`, text `kViTextTitle #FFF9CB`, `kViTextBody #CCC2F5`, `kViTextSecondary` 0.72=`{204,194,245,184}`, `kViTextDisabled` 0.34=`{204,194,245,87}`, `kViTextOnSolid #0D0C1A`, accents `kViPink #FFB2C6`, `kViPeach #FFD4A8`, `kViAqua #B8F0EA`, `kViLime #E6FFA3`, `kViCoral #FF8C70`, `kViFocusRing` 0.55=`{255,249,203,140}`. Stored as `RGBA` bytes (r,g,b,a) — same packing as existing `kCol*`.
- **Sunset ramp** (`:150-160`): `kStyleSunsetRamp[6]` dusk `#4C5FCA`, orchid `#813DBB`, flamingo `#CC46A0`, coral `#F76685`, tangerine `#FF885F`, amber `#FFA948`.
- **Type scale** (`:162-185`): `kStyleType[]` 12 roles (eyebrow, bundle, bundle_sub, title, crumb, group, desc, row, value, marker, armed, footer_note) with face/scaleX/scaleY/colour/edge/dropNight per research table.
- **Geometry + motion constants** (`:187-215`): pitch 30, Y0 100, 12 slots, label X 57, value X 600, bar 36..604 / Y−3..Y+21, rail X0 36 / 3 px (36/37/38), divider 1 px, footer divider Y 424, title (40,26) max W 480, crumb (40,62), centre X 320, More Y 400, Back Y 430, safe margin 24; bar 140 ms, page 120 ms, armed 90 ms, snap jump 3 rows, page slide 4 px.
- **`Style_DrawRect`** (`:436-467`) + call pointer `kStyleDrawRectAddr = 0x727B60` / `g_styleDrawRect` (`:277-282`): `__cdecl (const void* rect, const void* rgba)` — same ABI/pointer-to-CRect+RGBA convention as `shadowContract.cpp`; rect memory layout `{left, highY, right, lowY}` matching existing `DrawSelectionArrow` / vanilla `DrawBackground`. Clamp `[-8..screenW+8] x [-8..screenH+8]` (RsGlobal dims, 640x448 fallback), skips NaN/degenerate, SEH around screen-size read and the call, stack only, no render state / Config / INI writes.
- **Pure helpers** (`:335-429`): wrap-safe unsigned `Style_ClockElapsed`, `Style_EaseOutCubic`, `Style_ClockT`, `Style_ClampInt`, `Style_ClampFloat`, `Style_TextLenBounded`, `Style_EstimateTextWidth`, `Style_MeasureText` (CFont `GetStringWidth` SEH-fenced, bounded estimate fallback; no statics mutated).
- **`StyleClocks` scaffolding** (`:330-504`): POD struct `{selMs,pageMs,armedMs,prevRowY,pageSerial}`, static `g_styleClocks`; writers `StyleClocks_OnPageOpen/OnRebuild/OnInput` (not called yet), readers `StyleClocks_SelT/PageT/ArmedT` (no writes, start tick 0 = snap).
- **Receipt** (`:5022-5024`): one-shot `dbglog_first("NativeMenu.style_v1_init")` → `[NativeMenu] style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140 page_ms=120 armed_ms=90`, emitted in `NativeMenu_Install` success block after `NativeMenu.art_pass`. Key hash slot 14 is free in the 64-slot `dbglog_first` table (verified by hashing all 133 existing literal keys; no collision).
- **No visible change**: no existing draw/input/pagination/receipt path modified; helpers have no callers.

## Hardening checklist

- Rect clamp `[-8..w+8]` / `[-8..h+8]`: yes (`Style_DrawRect`), NaN/negative-extent rejected.
- SEH around DrawRect call and RsGlobal read: yes.
- No heap / no new allocations: yes (stack `float[4]` + `RGBA`).
- No render-state / Config / INI writes: yes.
- Draw never writes clocks: yes (writers uncalled; readers are const reads).
- POD statics only: yes (`StyleClocks`, no constructors).
- Wrap-safe unsigned math: yes (`Style_ClockElapsed` / `Style_ClockT`, unsigned subtraction; snap when start == 0).
- No edits to `menu_native.h`, `menu_native_bridge.cpp`, `menu_core.*`, `menu_sections.cpp`, `skygfx.vcxproj`, registry/presets/kKeyDefaults/kCats/s_menuSections, hooks, slot-4 backup, action ids.

## Validation

Pre-check 2026-12-25T17:37:32Z:
- `tasklist | grep -i gta_sa` → no `gta_sa` process running.
- `df -h /e` → `E: 112G 108G 3.4G 97% /e` (3.4G avail > 500 MB).

Build (exit 0):
```
$ python tools/fast_build.py --fastest
--- Shader Compilation ---
  Output set: 96 unique CSO(s)
  Compiling 96 shaders with 16 workers...
  0 compiled, 96 up-to-date, 0 failed
--- MSBuild ---
  MSBuild Release|Win32 (incremental)
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,047,424 bytes)
--- Deploy ---
  ASI already deployed (3,047,424 bytes - post-build)
Build Summary (4.74s total)
EXIT=0
```
No errors; no `menu_native` warnings in `premake_log.txt`.

Second `python tools/fast_build.py --fastest` (exit 0, 96 up-to-date/0 failed, same 3,047,424 bytes) was run after a comment-only typo fix so source matches the deployed build. Deployed ASI (final):
- Path: `E:/games/gtasa_skygfx_plus/skygfx.asi`
- Bytes: 3,047,424 (was 3,045,888 pre-V1)
- mtime: 2026-12-25 17:38:42.838 +0000
- sha256: `715361e281c82505534f32f9849d7ed389cae98010e909fe71a993c7cbceee5b`

Binary grep (`grep -ac` on deployed ASI):
- `style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140 page_ms=120 armed_ms=90` → 1
- `stage2b installed` → 1
- existing receipts unchanged: `NativeMenu.coreInit` 1, `NativeMenu.art_pass` 1, `NativeMenu.slot4_backup` 1, `NativeMenu.install_seh` 1, `art pass back7=1` 1.

Skips: no in-game run (runtime/visual acceptance is P5); no other validation assigned.

Fix type: native-menu | Duration: 2026-12-25T17:37:32Z-2026-12-25T17:38:44Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-v1-style.md
