# Native menu P3 (V8) — V-skin backdrop (fill + 24 bands + sunset wash + top keyline)

Status: code landed in `src/core/menu_native.cpp`, build green, ASI deployed. Runtime-visual not captured (V9/V11). Lane: V8 (`docs/plans/gta6-look-menu-rearrangement-plan.md` §2.5, §3 P3/V8, manifest row V8; authority `docs/reports/gta6-menu-visual-research.md` §7). Snapshot: 2026-12-25 UTC. Single-writer token held for `src/core/menu_native.cpp`; no other source touched.

## What changed (`src/core/menu_native.cpp` only)

| # | Item | Implementation |
|---|---|---|
| 1 | Gate | `Style_DrawBackdropV8(self)` returns immediately unless `UiSkin_IsV()` and a non-null `self`. SA-classic keeps the vanilla navy/black frame (black + back7 from `DrawBackground`) with zero backdrop rects and zero receipt change. |
| 2 | vi-night fill (full canvas) | `Style_DrawRect(cx0, cy0, cw, ch, kViNight)` where `cx0..cx1 = StretchX(0..640)`, `cy0..cy1 = StretchY(0..448)`; drawn before anything else on the page. Clamped inside `Style_DrawRect` (`[-8..w+8] x [-8..h+8]`, RsGlobal dims, 640x448 fallback). |
| 3 | 24 horizontal dusk bands | Opaque (`a=255`) bands spanning 0..448 with **integer base edges** `yb0 = 448*i/24`, `yb1 = 448*(i+1)/24` (no float seams; every band >= 18 base px), stretched via `StretchY`. Colour per band: `t = i/23`; `t <= 0.55` blends `kViDuskTop #1F1F38 -> kViNight #0D0C1A` (`u = t/0.55`), `t > 0.55` blends `kViNight #0D0C1A -> kViDuskBottom #0C0D1B` (`u = (t-0.55)/0.45`) via `Style_BlendColor`, alpha forced 255. Band 0 = `#1F1F38`, band 13 (56.5%) = near `#0D0C1A`, band 23 = `#0C0D1B`. |
| 4 | 12-band bottom-right sunset wash | 12 vertical bands inside X=360..640, Y=260..448: integer base X edges `360 + 280*j/12 .. 360 + 280*(j+1)/12` (23/24 base px each, sums to 280), stretched. Colour blends ramp coral `#F76685` (`kStyleSunsetRamp[3]`) -> orange `#FF914D` (`kViRailOrange`) by `j/11`; alpha `round(40*(j+1)/12)` = 3..40 of 255 (max 15.7%, `kStyleWashMaxAlpha = 40 <= floor(255*0.16)=40`), strongest at the bottom-right corner. |
| 5 | 6-stop top keyline | 6 opaque segments across X=0..640 with integer base edges `floor(640*s/6) .. floor(640*(s+1)/6)` (106/107 px, sum 640), Y=0..2 base px (`kStyleKeylineH = 2`), stretched; height forced to >= 1 screen px on tiny scales. Colours `kStyleSunsetRamp[0..5]` = `#4C5FCA -> #813DBB -> #CC46A0 -> #F76685 -> #FF885F -> #FFA948`. Sits on the canvas top edge above the 12 px top safe margin per research §7 / plan §2.3/§2.5 (`0..640` @ `Y=0`, 2 px, 6 DrawRect calls). |
| 6 | Receipt | `if (dbglog_first("NativeMenu.style_backdrop_landed")) dbglog("[NativeMenu] style backdrop bands=24 wash=1 keyline=6 alpha_max=16");` in the install-success block after the V7 motion receipt. Key hashes to `dbglog_first` slot 13, the only free slot against all literal keys in `src/**` at build time (verified by hashing every literal). Existing receipt keys/formats unchanged. |
| 7 | Geometry constants + asserts | Added `kStyleCanvasW=640`, `kStyleBackdropBands=24`, `kStyleWashBands=12`, `kStyleWashMaxAlpha=40`, `kStyleWashX0/X1/Y0/Y1=360/640/260/448`, `kStyleKeylineSegs=6`, `kStyleKeylineH=2`, `kStyleDuskMidT=0.55f`, with `static_assert`s for canvas width, band/wash/keyline counts, wash alpha <= 16%, wash bounds inside canvas, keyline 1-2 px below top margin. |

## Draw order

1. Vanilla `DrawBackground` has already painted black + back7 before our hook (`native-menu-art-direction.md:30-34`).
2. `DrawStandardMenus_Hook` (screen 4, `g_pageActive`) snapshots CFont and calls `NativeMenu_DrawPage` instead of the vanilla original.
3. `NativeMenu_DrawPage`: `EnsurePageFresh` / receipt -> motion reads -> `MenuBaseFontSetup` -> **`Style_DrawBackdropV8` (fill, 24 bands, 12 wash bands, 6 keyline segments)** -> `Style_DrawShellChrome` (eyebrow/bundle/title/crumb) -> selection bar prepass -> footer divider -> row loop (rects before text per row) -> vanilla `DisplayHelperText` last.
4. The backdrop is therefore the first draw op on an active page and covers only the black + back7 frame; nothing already drawn on this page is hidden, and no rect is drawn when the page is inactive (hook falls through to vanilla or screen 27 row).

## Hardening / leak / fault-cleanup pass

- **Only `Style_DrawRect`** (`CSprite2d::DrawRect 0x727B60` wrapper, SEH, clamp `[-8..w+8]/[-8..h+8]`) is used; `m_BackgroundSprite`, `0xBA8298` and `m_aFrontEndSprites` are never written (grep: no writes; only comments). Sprites 13-19 never drawn.
- **SEH**: `Style_DrawBackdropV8` body is wrapped in `__try/__except`; each `Style_DrawRect` also has its own SEH + RsGlobal read SEH.
- **No heap / no allocations**: stack floats only; no new statics (only `const` geometry + two pure colour helpers); no COM.
- **No clock writes in draw**: backdrop is pure geometry/colour; `GetTickCount` untouched by V8; V7 draw-read-only contract intact.
- **Palette / clocks zero safe**: colour helpers use compile-time `const` tokens and clamped interpolation; `Style_BlendColor` guards NaN -> 1 and clamps 0..255; `Style_DrawRect` rejects NaN/<=0 extents. No dependency on `config` beyond `UiSkin_IsV()` (null config -> SA, no backdrop).
- **Bounds / tiny or odd screens**: base X/Y are integer-clamped to the 640x448 canvas before stretching; stretched origin/extent checked finite and `> 0` (skip band on degenerate); `Style_DrawRect` clamps to the live screen + 8 px (640x448 fallback); keyline height floor 1 screen px; wash/keyline segments skipped if degenerate. Works at 640x448 (identity) and 1920x1080 (`StretchX/Y` coordinates, static lookup tables — no per-frame math beyond 42 linear blends).
- **CFont snapshot/restore intact**: backdrop does not touch CFont; hook save/restore unchanged.
- **Frozen contracts unchanged**: 12-slot budget, Y<=430 rows, D1 bar bottom clamp, truncation, markers/armed, pagination, hook sites, slot-4 backup, action ids, existing receipts. No Config/INI/render-state writes.

## Validation

- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` -> `INFO: No tasks are running which match the specified criteria.` (no wait).
- Build attempt 1 (`python tools/fast_build.py --fastest`): exit 0. Shaders 0 compiled / 96 up-to-date / 0 failed; MSBuild Release|Win32 incremental OK (10.46s); deploy OK; 11.04s total. No `menu_native` warnings/errors in `premake_log.txt`.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,188,736 bytes, mtime 2026-12-25 19:14:01 UTC, sha256 `2d523d39fa66ec88a21bf3c4c6eac4219ae9f45732b31a7c0123974e901c3d70`. A concurrent lane redeployed the same byte size at 19:14:04 UTC (sha256 `a42d15d3cf1a841dc2dc2b7c6c5cb33cf5f75bdd43f220ba5863dbc49c975573`); the V8 receipt is present in that deploy too.
- ASI string check (grep -ac): `style backdrop bands=24 wash=1 keyline=6 alpha_max=16` = 1; `NativeMenu.style_backdrop_landed` = 1; existing receipts unchanged: `style motion ...` = 1, `style markers ...` = 1, `style chrome ...` = 1, `style layout ...` = 1, `style init ...` = 1.
- ASI/INI not deleted or modified manually; deploy performed by `fast_build.py`.

## Frozen / unchanged

`menu_native.h`, `menu_native_bridge.cpp`, `menu_core.*`, `menu_sections.*`, `menu_internal.h`, `build/skygfx.vcxproj`, hook sites, slot-4 page swap, 12-slot table, input timing, confirm windows, action/type ids, categories, existing receipts/formats, SA-classic (`UiSkin_IsV()==false`) vanilla navy path untouched.

## Risks / follow-up (V9/V11)

- Runtime visual acceptance (band subtlety, wash strength, keyline at 640x448 / 1920x1080, SA vs V toggle, alt-tab) not captured here — V9/V11.
- Non-collision of `dbglog_first` slot 13 is static against `src/**` literal keys; V11 log grep confirms at runtime.
- Keyline spans full canvas width (X=0..640) at Y=0..2 per research §7/plan §2.3 (`Top keyline 0..640 @ Y=0`, 2 px, 6 DrawRect calls); if an inset 24 px side margin variant is preferred later, it is a constants-only change.

Fix type: native-menu | Duration: 2026-12-25T19:13:48Z-2026-12-25T19:14:03Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-v8-backdrop.md
