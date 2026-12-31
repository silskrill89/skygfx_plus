# Native menu P2 (V4) — shell chrome + V3 defect D1 fix

Status: code landed in `src/core/menu_native.cpp`, build green, ASI deployed. Static audit only — no runtime screenshot (visual acceptance stays `[T2]/UNVERIFIED`, owned by V6/V11). Lane: V4 (`docs/plans/gta6-look-menu-rearrangement-plan.md` §2 lines 100-234, P2 line 342-355, V-wave manifest line 471; authority `docs/reports/gta6-menu-visual-research.md` Style Spec v1 §2/§3/§9). Snapshot: 2026-12-25 UTC. HEAD `24d911a297542d35f1b62325ebcc4aa92d1cc722` (`src/core/menu_native.cpp` and `docs/reports/` untracked before/after).

## 1. What landed (`src/core/menu_native.cpp` only)

| # | Item | Implementation (file:line) |
|---|---|---|
| 0 | **V3 defect D1 fixed** — Back-row bar clipped at 448 | `Style_DrawSelectionBar` (:640-668): base bottom `rowY + kStyleBarYDown` clamped to `kStyleCanvasH = 448` before stretching (`:652-655`); rail bands use the same clamped `bh`. `kStyleBarYDown = 21` unchanged (`static_assert(kStyleBarYUp + kStyleBarYDown == 24)` still present, :252). At `rowY=430`: base bar 427..448 instead of 427..451. |
| 1 | Brand eyebrow | `kStyleEyebrowText = "GRAND THEFT AUTO \xB7 SAN ANDREAS REMASTERED"` (:3428), `Style_DrawEyebrowAndBundle` (:3705-3753): `FONT_MENU` 0.36/0.55, `kViTextSecondary`, X=40 Y=14, left-aligned, measured truncation inside `[40 .. bundle left − 16]` capped at 480 base px (`:3730-3744`). |
| 2 | Text-only bundle mark (open decision #1 = include, text-only) | `VI` `FONT_PRICEDOWN` 0.70/1.10 `kViPink`, edge 1 + `kViNight` drop; right-aligned at X=604 Y=18; `LAUNCH SERIES` `FONT_MENU` 0.30/0.45 `kViTextSecondary` right-aligned X=604 Y=38 (:3746-3752). Static literals only; no logo bitmap/palm/noise. |
| 3 | Pricedown page title | `DrawMenuTitle` (:3757-3785): `ST_TITLE` (`FONT_PRICEDOWN` 0.95/1.65 `kViTextTitle`, edge 1 + `kViNight` drop) at (40,26), max 480 px (`Style_StretchSpanX(kStyleTitleMaxW)`), `Style_TruncateToWidth` measured ellipsis. `Style_TitleCopy` (:3468-3483): root → `GRAPHICS`; other pages → page label only, legacy `Graphics > ` / `Graphics - ` prefix stripped (plan §2.1 line 95: page title = registry category/section label); ASCII uppercase at the format boundary for the Pricedown atlas (plan/wireframes show `POST-PROCESSING`, `WATER`, `SETTING OPTIONS`). |
| 4 | Read-only 3-segment breadcrumb strip | `Style_BuildCrumbSegs` (:3535-3573) + `Style_CrumbSegForState` (:3487-3527) + `Style_DrawCrumbStrip` (:3580-3698): up to 3 segments from the page stack (root / category / current page), More-page duplicates collapsed like `BuildCrumbs`; stacks deeper than 3 collapse earlier segments into `...` and keep the last 2 (research: truncate earlier segments, never wrap). `ST_CRUMB` (`FONT_MENU` 0.42/0.62) at (40,62); active = last segment `kViTextTitle`, inactive `kViTextSecondary`, `/` separator `kViTextDisabled`; **2 px sunset underline at Y=74** under the active segment, 3 equal rects `kStyleSunsetRamp[2,3,4]` = flamingo `#CC46A0` / coral `#F76685` (centre per spec) / tangerine `#FF885F`, drawn before the text. Measured truncation inside 40..604; overflow hides earlier segments rather than overlapping. |
| 5 | Footer divider | `Style_DrawDivider(self, kStyleFooterDividerY)` in `NativeMenu_DrawPage` (:4036) — 1 px `kViDivider` at Y=424, X=40..604 (safe width), drawn in the rect prepass before row text. |
| 6 | Draw wiring | `NativeMenu_DrawPage` (:4006-4009): `if(drawTitle) Style_DrawShellChrome(self, g_pageTitle);` (replaces the single `DrawMenuTitle` call; same `drawTitle` gate). `Style_DrawShellChrome` (:3790-3796): eyebrow+bundle → title → crumb strip. |
| 7 | Constants + invariants | Shell geometry constants (:226-241) and `static_assert`s (:242-270): canvas 448, safe margins 24/12/0 (RESOLVES V3 R2: `kStyleSafeTop=12`, `kStyleSafeBottom=0` added and used), title 40+480=520 ≤ 604, bundle/crumb right ≤ 604, underline 74+2 ≤ 76, footer divider between row grid and Back, 3 crumb segments / 3 underline segments. |
| 8 | Receipts | (a) one-shot `[NativeMenu] style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1`, key `NativeMenu.style_shell_p2`, emitted in `NativeMenu_Install` success block after `style layout` (:5718-5724) like the existing style lines. **Slot check:** hashes to `dbglog_first` slot **55**, free against all 136 literal keys in `src/**` (script scan; nearest existing style keys are slot 0 `style_geometry_rows` and slot 14 `style_v1_init`; other free slots at build time were 13, 27, 59). (b) failure-only `style fallback reason=measure` (`Style_ReportFallback`, :3436-3441), key `NativeMenu.style_measure_fail_once` → slot **27**, free against the same literal set; one-shot, never on the normal path. Only the `measure` branch is wired (no `draw` failure signal exists in this wave). |
| 9 | CFont / state / no-write contracts | Shell draw runs inside the existing hook CFont snapshot/restore (`0xC71A60..0xC71C9C`, :5473-5489 unchanged, hook at :5454), inside the hook `__try`; `Style_MeasureText` and `Style_DrawRect` keep their SEH fences; no clock access, no writes to `m_BackgroundSprite`/`m_aFrontEndSprites`, no heap, no statics mutated, no Config/INI writes in draw. |

### Copy rules honoured
- Drawn shell strings are static literals or bounded stack copies; `'+'` → `" PLUS"` in `Style_ShellCopy` (title/crumbs), so the hook glyph can never render (the old `BuildCrumbs` `"Diag Forward+"` receipt string is untouched; the shell crumb name for that sub-page is `"Lighting stats"`, matching its page crumb).
- No mod branding / no third-party term in any drawn string: eyebrow, `VI`, `LAUNCH SERIES`, registry category/section labels, neutral page names (`System info`, `Custom configs`, `Setting options`, …) — all pre-existing neutral wording.
- No `+` in the 4 new literals; `'\xB7'` single byte stored for the separator dot (verified in deployed ASI bytes, §4).

## 2. Geometry table (base 640×448 units; every coordinate stretched via `g_stretchX/Y`)

| Element | X | Y | Face | Scale X/Y | Colour token | Extent / clearance |
|---|---|---|---|---|---|---|
| Brand eyebrow | 40 (left) | 14 | `FONT_MENU` | 0.36 / 0.55 | `kViTextSecondary` (`vi-text-secondary`) | top 14 ≥ 12 safe top; glyph box ≈14..23.9; right capped at bundle-left −16 and ≤480 base px |
| Bundle mark `VI` | right 604 | 18 | `FONT_PRICEDOWN` | 0.70 / 1.10 | `kViPink` (`vi-pink`), edge 1, drop `kViNight` | ≈18..37.8; left edge = 604 − measured width (≈570-580) |
| Bundle sub `LAUNCH SERIES` | right 604 | 38 | `FONT_MENU` | 0.30 / 0.45 | `kViTextSecondary` | ≈38..46.1; width ≈53 base px → left ≈551, right of title max edge 520 by ≈31 px |
| Page title | 40 (left) | 26 | `FONT_PRICEDOWN` | 0.95 / 1.65 | `kViTextTitle` (`vi-text-title`), edge 1, drop `kViNight` | ≈26..55.7; width capped 480 px → right edge ≤ 520 (measured truncation `...`) |
| Breadcrumb strip | 40..604 | 62 | `FONT_MENU` | 0.42 / 0.62 | active `kViTextTitle`, inactive `kViTextSecondary`, `/` `kViTextDisabled` | ≈62..73.2; max 3 segments |
| Crumb active underline | under active segment | 74..76 (2 px) | rect (3× `Style_DrawRect`) | — | ramp[2] `#CC46A0` / ramp[3] `#F76685` centre / ramp[4] `#FF885F` | 0.8 px below crumb glyph box |
| Row grid (unchanged) | label 57, value 600 | 100..430 (`100+30·i`, i=0..11) | `FONT_MENU` etc. | V2 tokens | V2 tokens | row 0 bar top 97; underline ends 76 → 21 px clear of row 0 bar |
| Selection bar (Back at slot 11) | 36..604 | 427..448 (clamped; was 451) | rect + 3 px rail | — | `kViSelectedBar` + rail, armed `kViSelectedSolid` (V5) | 24 base px on rows 0..10; 21 base px on Back (canvas-clamped, D1) |
| Back row text | centred 320 | 430 | `FONT_MENU` | 0.70 / 1.00 | row/selected tokens | glyph box 430..448 |
| Footer divider | 40..604 | 424..425 (1 px) | rect (`Style_DrawDivider`) | — | `kViDivider` | 2 px above Back bar top (427), 3 px above Back glyph box (430) |
| Footer helper | right 610 | vanilla bottom `H−10` | vanilla `DisplayHelperText` | — | vanilla | unchanged, last call |

Overlap audit: eyebrow→title 2.1 px; title→crumb 6.3 px; crumb→underline 0.8 px; underline→row-0 bar top 21 px; footer divider→Back bar 2 px; title max right edge 520 vs bundle sub left ≈551. No element crosses the 24 px side margin (min X = 36 bar; text min X = 40) or the 12 px top margin (eyebrow 14).

**640×448 vs 1080p:** all placement uses `g_stretchX/g_stretchY`; widths are compared in stretched screen px (`Style_MeasureText` already returns `GetStringWidth` screen px; `Style_StretchSpanX` returns screen-px spans of base budgets), so truncation/clearance ratios are identical at 640×448 (≈identity) and 1920×1080 (StretchX≈3.0, StretchY≈2.411). `Style_DrawRect` clamps rects to `RsGlobal->MaximumWidth/Height ± 8`; the D1 clamp is in base units (448) so the bar bottom lands exactly on the canvas bottom at any resolution. Underline height is `StretchY(76) − StretchY(74)` (≈4.8 px at 1080p) with a 1 px floor. No absolute pixel constant is used in screen space.

## 3. Hardening checklist

- SEH fences: `Style_MeasureText` (GetStringWidth) and `Style_DrawRect` (CSprite2d::DrawRect) unchanged, SEH-fenced; all shell drawing runs inside `DrawStandardMenus_Hook`'s `__try` (:5473-5479); per-print CFont calls follow the existing `DrawMenuRow` pattern (hook-level SEH). No new `__try` needed inside pure string/branch code.
- Measured text clamps: title ≤ 480 base px; eyebrow ≤ min(bundle-left − 16, 480); crumb strip ≤ 40..604 with per-segment measured budgets; all via `Style_TruncateToWidth` (binary search, ASCII `...`, always NUL).
- Bounds: stack buffers only (`segs[3][48]`, `disp[3][64]`, `up[64]`, `eDisp[64]`, `names[16]`); `Style_ShellCopy` always NUL-terminates and bounds `o < dstSize-1`; segment count capped at 16 from `g_pageStackTop`/16 and output capped at 3; `g_pageStackTop` bounds re-checked in `Style_BuildCrumbSegs`.
- No heap: no `new/malloc/calloc/realloc/HeapAlloc` in the new block (grep clean).
- Static asserts: 11 new asserts (:242-270), including D1 canvas height and safe margins (closes V3 R2).
- CFont restore: unchanged hook snapshot/restore on every exit path (normal + SEH); shell draw adds no early return that escapes the hook.
- No clock writes in draw: new block references neither `g_styleClocks` nor `StyleClocks_*` (grep exit 1).
- No writes to `m_BackgroundSprite`/`m_aFrontEndSprites`/Config/INI in the new block (grep exit 1); `Style_ReportFallback` only touches the `dbglog_first` table on the failure path.

## 4. Validation (exact commands / results)

Pre-checks (2026-12-25T17:45-17:46 UTC):
- `tasklist | grep -i gta_sa` → no process (`tasklist_exit=1`).
- `df -h /e` → `E: 112G 108G 3.4G 97% /e` (>500 MB free).

Build (first run):
```
$ python tools/fast_build.py --fastest
--- Shader Compilation ---
  Output set: 96 unique CSO(s)
  Compiling 96 shaders with 16 workers...
  0 compiled, 96 up-to-date, 0 failed
--- MSBuild ---
  MSBuild Release|Win32 (incremental)
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,061,248 bytes)
--- Deploy ---
  ASI already deployed (3,061,248 bytes - post-build)
Build Summary (9.63s total)
EXIT=0
```
- Exit **0**, 96 shaders up-to-date / 0 failed, 0 MSBuild warnings (`grep -ci "warning C" premake_log.txt` → 0), no `menu_native.cpp(` diagnostics.
- No build errors (no retries needed).

Deployed ASI:
- Path `E:\games\gtasa_skygfx_plus\skygfx.asi`; bytes **3,061,248** (was 3,056,128); mtime **2026-12-25 17:47:19 UTC**; sha256 `6f74823d82f5bb5e9604f5a18f3b88c563981058e8e210e2f5cf46e0e93b414f`.
- `src/core/menu_native.cpp` mtime 17:47:01 UTC (< ASI) → deployed binary contains every edit.
- Binary greps (`grep -a -c -F` on deployed ASI):
  - `style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1` → 1
  - `style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1` → 1
  - `style init version=1` → 1
  - `NativeMenu.style_shell_p2` → 1; `NativeMenu.style_measure_fail_once` → 1
  - `GRAND THEFT AUTO` → 1; `LAUNCH SERIES` → 1; `style fallback reason=%s` → 1
  - existing receipts intact: `stage2b installed` 1, `[NativeMenu] section check` 1, `[NativeMenu] page open` 1, `[NativeMenu] core init` 1, `[NativeMenu] art pass` 1, `slot4 restore ok=1` 1, `[NativeMenu] row flags` 1.
- Byte check of the eyebrow literal: `b'GRAND THEFT AUTO \xb7 SAN ANDREAS REMASTERED\x00'` (single 0xB7 middle dot, NUL-terminated), followed by `VI`, `LAUNCH SERIES`, `/`.

Static audit:
- `sed -n '3417,3796p' src/core/menu_native.cpp | grep -n "g_styleClocks\|StyleClocks_\|malloc\|new \|HeapAlloc\|m_BackgroundSprite\|kOffBackground\|kOffFrontEndSprites\|saveConfigTo\|WritePrivateProfile"` → no matches (exit 1).
- `sed -n '3417,3796p' | grep g_fontPrintString` → 6 calls, all on `disp[i]`/`eDisp`/`kStyleCrumbSepText`/`kStyleBundleMark`/`kStyleBundleSubText`/`disp` bounded buffers or static literals.
- `git status --porcelain -- src/core/menu_native.cpp docs/reports` → `?? docs/reports/`, `?? src/core/menu_native.cpp` only (no other source touched by this lane).
- Text checks: file valid UTF-8, LF-only, no stray markup (` ``` `, replacement char, draft text) after the edit.

Errors seen verbatim: none from the compiler/linker. Process note: one tool edit call was malformed and transiently pasted draft notes into `src/core/menu_native.cpp`; it was cut out and replaced by the clean block, the file was re-validated (UTF-8, no stray text, 5719 lines) and only then built; the build above is from the clean source (source mtime 17:47:01 < ASI 17:47:19).

Skips:
- No in-game run / screenshots (runtime visual acceptance is V6/V11; Pricedown lowercase atlas coverage, the `0xB7` glyph mapping in the FONT_MENU atlas, and bar alpha over the still-vanilla backdrop until V8 remain runtime items).
- No runtime `dbglog_first` collision test (V11 greps `skygfx_dbg.log` in one session).
- `style fallback reason=draw` not wired (failure-only; no draw-failure signal introduced in V4 — only `reason=measure`).
- Note for V5/V6: the `style chrome` receipt carries the P2 contract fields `markers=locked,restart,gated,modified armed=1`; marker copy normalisation and the armed solid fill are V5 scope and are not implemented in this wave (V4 draws the normal bar only, `armed=false` callers unchanged).

## 5. Frozen contracts untouched
Hooks `0x57BA58`/`0x576FE0`/`0x573680` and install prechecks; slot-4 backup/restore; 12-slot table; action ids `102/12`, `5/11`, `2/11`, `20` skip; screen-27 row 7/8 injection + native arrow; pagination 10/11 and More@400/Back@430; 8 categories/29 sections/361 rows; builder/pagination code; receipts tags/formats except the two new `[NativeMenu] style ...` lines; `legacyFaithful`; persistence (`IniPathForSlot`/`saveConfigTo`/`MenuWriteMissingIniKeys`); `menu_native_bridge.cpp/.h`, `menu_internal.h`, `menu_core.*`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_sections.cpp`, `debugmenu_ui.cpp`, `vcxproj` — none touched. No L1/R1, no `IK_TAB_BAR`, no registry label change.

Fix type: native-menu | Duration: 2026-12-25T17:45:07Z-2026-12-25T17:49:45Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-v4-chrome.md
