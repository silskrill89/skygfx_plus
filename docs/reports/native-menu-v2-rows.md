# Native menu P1 (V2) — rows, type, palette, wide selection bar + 3 px rail, hairlines, state base

Status: code landed in `src/core/menu_native.cpp`, build green, ASI deployed. Static audit only — no runtime screenshot (visual acceptance remains `[T2]/UNVERIFIED`). Lane: V2 (P1 of `docs/plans/gta6-look-menu-rearrangement-plan.md`; authority `docs/reports/gta6-menu-visual-research.md` Style Spec v1). Snapshot: 2026-12-25 UTC.

## What landed (P1)

| Item | Implementation |
|---|---|
| Row label/value typography | `DrawMenuRow` uses `kStyleType` tokens via `Style_ApplyType`/`Style_TypeToken`: row + value `FONT_MENU 0.70/1.00`, group header `FONT_MENU 0.52/0.80` uppercase + secondary, description `FONT_SUBTITLES 0.46/0.85` secondary, message row with `vi-text-disabled`. Row/value edge follows the token (`kStyleTextEdgeFallback = 0`, single switch to edge 1 + `vi-night` drop if legibility fails at runtime). |
| Palette / state base | Selected label + value `kViTextTitle`; normal `kViTextBody`; group/desc `kViTextSecondary`; message and `valueDisabled` values `kViTextDisabled`; right value inherits row colour unless disabled. `m_bMapLoaded` still gates selection colour/bar. |
| Wide selection bar + rail | `Style_DrawSelectionBar`: `kViSelectedBar` at `kStyleBarX0..kStyleBarX1` (36..604), `Y-3..Y+21` (24 base px), then 3 base-px rail at X=36/37/38 using `kViRailPink`/`kViRailCoral`/`kViRailOrange` (vi-rail). Drawn in a prepass in `NativeMenu_DrawPage` and in `NativeMenu_DrawAdvRow`, i.e. all rects before row text, through `Style_DrawRect` (clamped, SEH). Centred More/Back rows use the same wide bar. |
| Arrow retirement | Page rows no longer call `DrawSelectionArrow`; the sprite-0 arrow remains only on the screen-27 entry row (`showArrow=true` in `NativeMenu_DrawAdvRow`), which also gets the wide bar when focused. |
| Group/desc/style slots | Slot-consuming rows unchanged (`IK_GROUP`/`IK_DESC` action 20, non-selectable, no bar/rail/value). Group header hairline: 1 base-px `kViDivider` from X=40..604 at `Y+24` (page-body divider; optional per spec). |
| Geometry | 30 px pitch, Y0=100, 12 slots, label X=57, value right edge 600 unchanged. `static_assert`s tie `kStyle*` to `kRowStepY`/`kRowFirstY`/`kRowX`/`kValueX`, check slot budget 12, bar 36..604, bar height 24, rail width 3. No builder/pagination edits. |
| Truncation | `Style_TruncateToWidth` (measured via `Style_MeasureText`, SEH, estimate fallback stretched to screen px): values capped at 400 base px and right-aligned at 600; left labels end before X=520 and before value − 12 px gap (dynamic, so label/value can never overlap); centred labels capped at 520 base px; ASCII `...` tail. `Style_MeasureText` fallback now returns stretched screen px so it matches `GetStringWidth`/`StretchX` units. |
| Receipt | One-shot `[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1` in `NativeMenu_Install` (success branch, after `style init`), `dbglog_first("NativeMenu.style_geometry_rows")` — slot 0, zero literal `dbglog_first` collisions in tree at build time. Existing receipts untouched (`stage2b installed`, `style init`). |
| Hardening | Bounds clamps in `Style_DrawRect` (unchanged, reused for bar/rail/divider), SEH on measure/draw, NaN guards on bar coords, no heap/statics added (stack buffers only), no Config/INI writes, no clock writes in draw (`g_styleClocks`/`StyleClocks_*` not referenced in any draw path; writers still have no callers), NUL-terminated `upBuf`/`lblDisp`/`valDisp`. |

## Deferred to later waves (per plan manifest / caller instructions)

- Pricedown page title, eyebrow, bundle mark, breadcrumb strip, footer divider at Y=424 → **V4** (P2 shell chrome). Footer divider deliberately not drawn here to avoid double-blending the 14% alpha with V4; P2/V4 manifest owns it.
- Armed/confirm solid cream fill (`vi-selected-solid`, `vi-text-on-solid`) → **V5**; `armed` parameter reserved in `Style_DrawSelectionBar`, P1 passes false. Press-twice behaviour and `[press again]` suffix unchanged.
- Marker copy normalisation (`[LOCKED]/[RESTART]/[MODIFIED]`…) and per-marker accent split → **V5**. Existing markers (`[OVR]`, `[RO]`, `[GATED]`, `[lock]`, `(restart)`) still render; colours now come from row/disabled tokens.
- Motion clocks (140/120/90 ms) → **V7**; backdrop fill/bands/keyline → **V8**; optional icons/font → **V10** (deferred default).
- No changes to navigation gating, arrow-on-screen-4/27 logic, cursor normalisation, pagination, editing, persistence, hooks, action ids, 12-slot table, slot-4 backup/restore, `legacyFaithful`, or the ImGui lane files (`debugmenu_ui.cpp`, `menu_sections.cpp`, `menu_internal.h` untouched).

## Validation (exact commands / results)

Pre-checks:
- `tasklist | grep -i gta_sa` → no process (exit 1 both checks).
- `df -h /e` → `112G 108G 3.4G 97% /e` (>500 MB free).

Build (retried after one persistent external link failure; final run):
- `python tools/fast_build.py --fastest` → exit **0**; shaders `0 compiled, 96 up-to-date, 0 failed`; MSBuild `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,056,128 bytes)`; deploy `ASI already deployed (3,056,128 bytes - post-build)`; total 4.97 s.

Errors seen verbatim during the pass (all resolved):
1. First build: `menu_native.cpp(234,45): error C2338: static_assert failed: 'style bar height must stay 24'` — my initial assert used `Down - Up` instead of `Up + Down`; corrected to `kStyleBarYUp + kStyleBarYDown == 24`.
2. Second build: `menu_sections.obj : error LNK2001: unresolved external symbol "void __cdecl ImGuiTool_DrawPresets(void)"` (+ CustomConfigs, ResetDefaults, ModifiedSettings, SystemTools; `LNK1120`) — transient, from the concurrent ImGui lane saving `debugmenu_ui.cpp` mid-build; retry succeeded with no code change from me.

ASI after deploy:
- bytes **3,056,128**, mtime **2026-12-25 17:43:12 UTC**, sha256 `120d805beb721501f783d46bfa051362d34dd6f0e90538c6eefdd01d961abacb`.
- Baseline before V2: 3,047,424 bytes, 2026-12-25 17:38:42 UTC, sha256 `715361e281c82505534f32f9849d7ed389cae98010e909fe71a993c7cbceee5b` (delta also includes concurrent ImGui-lane objects).
- `grep -a -c -F "<literal>" skygfx.asi`: `[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1` = 1; `NativeMenu.style_geometry_rows` = 1; `stage2b installed` = 1; `style init version=1` = 1.

Static audit (scripted + read-through):
- 29 sections still present in `menu_sections.cpp`; `AddItem` caps at 12, `RowY` clamps 0..11 (Y=100..430); builder/pagination untouched; `static_assert(kStyleSlotBudget == 12)`; bar height 24 / rail 3 asserted.
- Zero-terminators: `Style_UppercaseCopy` and `Style_TruncateToWidth` always NUL-terminate within bounds; buffers `upBuf[96]`, `lblDisp[128]`, `valDisp[96]`, `tmp[128]` on stack.
- No new heap/statics in the new helpers or row draw region (`new`/`malloc`/`calloc`/`realloc`/`HeapAlloc` absent); no Config/INI writes.
- Draw calls in the edited row region: `Style_DrawRect` (via bar/rail/divider), `g_fontPrintString`, `DrawSelectionArrow` (screen-27 only, guarded by `showArrow`), existing `g_displayHelperText` tail. `g_spriteDraw` only inside `DrawSelectionArrow`.
- SEH fences intact: hook `__try/__except`, `CFontStateSave/Restore`, `Style_DrawRect`, `Style_MeasureText`; new CFont setters run inside the existing DrawPage `__try` region.
- No clock writes in draw: `g_styleClocks` / `StyleClocks_*` not referenced in `DrawMenuRow`/`NativeMenu_DrawPage`/`NativeMenu_DrawAdvRow`.
- Receipt key slot check: `dbglog_first` slot 0 has zero other literal keys in the tree (variable `iniovr_*`/`presetown_*` tags can theoretically collide in the shared 64-slot table, same accepted risk as V1's `style_v1_init`).
- Drawn copy: no new drawn strings and no mod name added; only added literal is the log receipt. Group headers are uppercased at the format boundary from existing neutral labels.

## Acceptance — user friendliness first

Per the follow-up ("user friendliness is our main goal"), readability and at-a-glance clarity were treated as the top criterion wherever the spec allowed a choice:

- **Focus is always visible and predictable:** the wide cream bar + rail is drawn on every selectable row (including read-only/info rows that the cursor can land on), and not on non-selectable group/desc/message rows — so a player never has a row where the cursor is invisible, and non-actionable headings never pretend to be selectable.
- **No misaligned / overlapping text:** label and value budgets are measured (not guessed), values stay right-aligned on one column at X=600, labels end before X=520 and before the value with a 12 px minimum gap; overflow truncates with `...` instead of colliding or clipping. Screen-px unit handling fixes truncation at 1920×1080 (not only 640×448).
- **Readable at a glance:** selected row text flips to high-contrast cream (`vi-text-title`), normal rows use lavender body (`vi-text-body`), secondary alpha only for group headers/descriptions (≈6.9:1 per spec), disabled values dimmed to `vi-text-disabled`; state markers remain textual (`[OVR]`, `[RO]`, `[GATED]`, `[lock]`, `(restart)`), never colour-only.
- **Hierarchy from spacing/weight, not clutter:** group headers are smaller uppercase secondary with a 1 px lavender hairline under them, descriptions use the subtitles face at secondary, so settings vs. headings vs. explanations read differently at a glance; centred More/Back use the same wide bar with no value.
- **Safe destructive actions and wording:** press-twice confirm flows, 2 s windows, `[press again]` suffix, navigation/editing/persistence are untouched; no copy was rewritten in V2 and no internal jargon/mod names were introduced (full marker-copy normalisation and player-facing description audit remain V5/V6 scope).
- **Tradeoff chosen for readability:** spec's "no filled highlight on read-only info rows" vs. §6 "normal bar if focused" — chose the bar when focused so cursor position stays visible; row/value edge kept at token 0 with a single source-level fallback switch to edge 1 + `vi-night` drop if runtime screenshots show legibility issues.
- **Not verified at runtime:** visual result (Bar alpha over the still-vanilla black/back7 backdrop until V8, edge 0 legibility, Pricedown title later in V4) requires in-game capture; orchestrator/user owns the final visual verdict.

Fix type: native-menu | Duration: 2026-12-25T17:39:04Z-2026-12-25T17:43:40Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-v2-rows.md
