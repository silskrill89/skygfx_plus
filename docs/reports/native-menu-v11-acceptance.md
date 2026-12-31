# Native menu V11 (P5) — acceptance checklist: GTA VI-look restyle (Style Spec v1)

Status: docs-only acceptance report. Lane V11 (`docs/plans/gta6-look-menu-rearrangement-plan.md` P5/V11; authority `docs/reports/gta6-menu-visual-research.md` Style Spec v1). Snapshot: 2026-12-25 UTC. Write scope: this file only; no source, INI, build or resource edits. No agent launched the game or captured a screenshot.

Evidence labels: **PASS (static/build)** = verified in source, reports or deployed ASI by this lane; **UNVERIFIED** = requires the next in-game user run/screenshots (§3, §4). User/orchestrator owns the final visual and usability verdict (plan:378-382).

## 0. Verdict

**PASS (static/build).** V1–V9 landed and built green; V9-fix is the deployed artifact. **UNVERIFIED (runtime).** No screenshot, live log, motion feel, SA/V toggle or in-game receipt grep has been observed yet.

Current artifact:

| Check | Result |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\skygfx.asi` |
| Bytes | **3,193,344** (matches V9-fix report; `stat -c '%s'`) |
| mtime UTC | **2026-12-25 19:17:33.784475800 +0000** |
| sha256 | `2d6a5b29a604ab4ba080411ca0a886d6dd890c75be30d4870459a2d754e41e0d` |
| Source freshness | `src/core/menu_native.cpp` mtime 2026-12-25 19:17:28.985 UTC < ASI mtime; deployed binary contains the current source snapshot |
| Game process | `tasklist /FI "IMAGENAME eq gta_sa.exe"` → no `gta_sa.exe` running (cached check 19:18 UTC) |
| 96 CSO note | Last explicit shader line in the V-wave reports (V8 build, `native-menu-v8-backdrop.md:38`) is `0 compiled, 96 up-to-date, 0 failed`; V9-fix's final build exited 0 and redeployed (`native-menu-v9-fix.md:51`) but did not repeat the shader-count line. `resources/cso/` currently contains 117 `.cso` files (folder includes files outside the 96-CSO output set). |
| Git | HEAD `24d911a297542d35f1b62325ebcc4aa92d1cc722`; `src/core/menu_native.cpp` and `docs/reports/` untracked (`??`) |
| Live INI | `customSkinning = 1`, `ui_preset = "V"` in `E:\games\gtasa_skygfx_plus\skygfx.ini:354-355`; backups present (`skygfx.ini.bak_uilook_20261225`, `skygfx.ini.pre-partc.bak`, both 7,977 bytes at 17:51 UTC) |

### 1. Receipt strings verified in the deployed ASI (string-presence pre-check)

Exact literal checks on `skygfx.asi` (Python `bytes.count`, 19:18 UTC) — **PASS**: each of the seven install/style literals is present once, the install-success format string is present once, and the skin/UISkin format strings are present once. Final runtime line formatting is still **UNVERIFIED** (§2).

| Grep literal in ASI | Count |
|---|---:|
| `[NativeMenu] stage2b installed hooks=3 advRow=1` (inside the longer format string) | 1 |
| `[NativeMenu] style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140 page_ms=120 armed_ms=90` | 1 |
| `[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1` | 1 |
| `[NativeMenu] style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1` | 1 |
| `[NativeMenu] style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1` | 1 |
| `[NativeMenu] style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild` | 1 |
| `[NativeMenu] style backdrop bands=24 wash=1 keyline=6 alpha_max=16` | 1 |
| `[NativeMenu] skin ui_preset=%s customSkinning=%d` (format string) | 1 |
| `[UISkin] customSkinning=%d ui_preset="%s"` (load format string) | 1 |
| `[UISkin] applied customSkinning=%d ui_preset="%s"` (row-edit format string) | 1 |
| `stage2b installed hooks=3 advRow=1 (draw=0x%08X proc=0x%08X switch=0x%08X screen=%d item=%d action=%d) sections=%d` | 1 |
| `art pass back7=1 arrow=1 font_restore=1 title_glyph=none` | 1 |

Notes:

- The checklist shorthand `[NativeMenu] stage2b installed hooks=3 advRow=1 sections=29` is a subsequence of the actual runtime line, which includes the hook addresses and screen/item/action values: `[NativeMenu] stage2b installed hooks=3 advRow=1 (draw=0x0057BA58 proc=0x00576FE0 switch=0x00573680 screen=27 item=7 action=5) sections=29` (`src/core/menu_native.cpp:24,43,65,6392-6394`).
- The skin receipt is a formatted line, so the literal `ui_preset=V customSkinning=1` cannot appear in binary grep alone; grep the live log for the formatted output (§2).
- `plus_fallback` is **0** in the current ASI; `art pass` now logs `title_glyph=none`. Earlier execution-report §5/§11 references to `SKYGFX PLUS` / `title_glyph=plus_fallback` are superseded by the debrand/V4 work (`kBrandTitle = "Graphics"` at `src/core/menu_native.cpp:53`; root title rendered `GRAPHICS` on V by `Style_TitleCopy`).
- V9-fix removed the three colliding `dbglog_first` keys (`NativeMenu.style_state_markers`, `NativeMenu.wiring_motion_clocks_style`, `NativeMenu.style_measure_fail_once`) and now uses a file-local one-shot guard for markers, motion and measure fallback (`native-menu-v9-fix.md:29-35`). Those old key strings are expected to be absent from the ASI.

## 2. Receipt checklist for the next user run

Prepare: close the game; rename or clear `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`; keep the live INI at `customSkinning = 1` / `ui_preset = "V"` for the V-skin pass; launch `gta_sa.exe` normally. The seven install/style lines in §1 are **one-shot** on install success (`NativeMenu_Install`, `src/core/menu_native.cpp:6406-6437`). A failure path logs `[NativeMenu] stage2b FAILED: ...` and no style lines — capture that verbatim if seen.

| Grep in `skygfx_dbg.log` | Expected runtime line | Source / note |
|---|---|---|
| `stage2b installed` | `[NativeMenu] stage2b installed hooks=3 advRow=1 (draw=0x0057BA58 proc=0x00576FE0 switch=0x00573680 screen=27 item=7 action=5) sections=29` | `menu_native.cpp:6392-6394`; `sections=29` = 28 original + Shields |
| `style init` | `[NativeMenu] style init version=1 spec=style-v1 palette=vi-night row_pitch=30 bar_ms=140 page_ms=120 armed_ms=90` | `menu_native.cpp:6406`; `dbglog_first` slot 14 |
| `style layout` | `[NativeMenu] style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1` | `menu_native.cpp:6411`; `dbglog_first` slot 0 |
| `style chrome` | `[NativeMenu] style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1` | `menu_native.cpp:6418`; `dbglog_first` slot 55 |
| `style markers` | `[NativeMenu] style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1` | `menu_native.cpp:6425`; local one-shot after V9-fix, not shared `dbglog_first` |
| `style motion` | `[NativeMenu] style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild` | `menu_native.cpp:6431`; local one-shot after V9-fix |
| `style backdrop` | `[NativeMenu] style backdrop bands=24 wash=1 keyline=6 alpha_max=16` | `menu_native.cpp:6436`; `dbglog_first` slot 13 |
| `NativeMenu] skin` | `[NativeMenu] skin ui_preset=V customSkinning=1` | `menu_native.cpp:255-268`; change-only + `dbglog_throttle("NativeMenu.skin")`, emitted on page open/draw when skin state changes |
| `[UISkin]` load | `[UISkin] customSkinning=1 ui_preset="V"` | `main_config.cpp:586-590`; one-shot `dbglog_first("UISkin")` on config load/refresh |
| `[UISkin] applied` | `[UISkin] applied customSkinning=1 ui_preset="V"` (or `"SA"` after toggling) | `menu_settings.cpp:73-78`; emitted by the `UI look` row edit (`UiPresetRowEdit`, throttled) |
| `page open name=ROOT` | `[NativeMenu] page open name=ROOT sections=29 rows=registry crumbs=Graphics ui_preset=V` | `menu_native.cpp:4936-4938`; supporting check for skin/page state |
| `style fallback reason=` | must stay **absent** in a clean run (`reason=measure` is failure-only) | `menu_native.cpp` fallback path; local one-shot after V9-fix |
| `section check` | `[NativeMenu] section check wave=1\|2\|3 id=<id> rows=<n> pages=<n>` once per section | Existing receipt; `sections=29`, total 57 section pages (execution report §3) |

No-flood check: any single `[NativeMenu]` tag >8 lines in 2 s is a defect (execution report §5). The skin line is change-only/throttled; style lines are one-shot. If `style motion` or `style markers` is missing, check that the build is the V9-fix ASI (3,193,344 bytes, sha256 above) before suspecting the log.

### SA vs V switch expectations (runtime, UNVERIFIED)

The live INI is preseeded `customSkinning = 1`, `ui_preset = "V"`; the row `UI look` is therefore visible under `Main` → `Effects`. `customSkinning=0` hides the row only; `ui_preset` is still honoured at boot (`main_config.cpp`, `ui-look-u5-native-skin.md:12,32-35`; `ui-skin-ini-keys.md:7-18`).

- **V (GTA VI-bundle Style Spec v1 skin):** selector row shows `GTA V (V)` (`menu_settings.cpp:52`). Current palette `kPalV`, eyebrow/bundle/crumb/sunset underline/footer divider, `vi-night` 24-band backdrop + wash + keyline, V motion clocks, page-row arrow retired except screen 27 (`menu_native.cpp:196-240,4038-4105,4521-4563,4607-4632`).
- **Switch to SA:** select `UI look`, change to `San Andreas (SA)`; expected next redraw is the classic SA look: `kPalSA` (light-blue selected/title, normal body, subtle navy bar + light-blue rail), plain pre-V1 `FONT_GOTHIC` title only (root title stays `Graphics`, Title Case), **no** eyebrow/bundle/crumbs/sunset underline/footer divider, **no** 24-band backdrop/wash/keyline, vanilla sprite-0 arrow restored on selected page rows alongside the subtle bar, and motion snapped (no page slide/fade/bar slide) (`menu_native.cpp:221-240,4042-4051,4089-4093,4360-4365,4521-4524`; `ui-look-u5-native-skin.md:16-30`).
- **Receipts on switch:** expect `[UISkin] applied customSkinning=1 ui_preset="SA"`, `[NativeMenu] skin ui_preset=SA customSkinning=1`, and ROOT page-open `... ui_preset=SA`. `UiPresetRowEdit` sets `config->uiPreset`; draw reads it live, but if the screen does not change immediately, close and reopen the native page (or restart) to verify boot-time application. There is no separate `UiSkin_ApplyFromConfig()` call in `menu_settings.cpp` (comment at `menu_settings.cpp:73-75`).
- **Defaults/fallback:** missing or unknown `ui_preset` falls back to SA; canonical aliases include `GTAV`/`GTA5`/`GTAVI` → `V` and `SA`/`CLASSIC`/`GTASA` → `SA` (`main_config.cpp:106-164`; `ui-skin-ini-keys.md:12-18`). `legacyFaithful` forces `customSkinning=0`, `uiPreset="SA"` in memory without rewriting the INI (`main_config.cpp:1123-1125`; `ui-skin-ini-keys.md:24`).

## 3. Screenshot checklist for the user

Capture full-screen screenshots; note base 640×448 and, if available, 1920×1080. Every item below is **UNVERIFIED until the user run**; expected content comes from the Style Spec v1 / V-wave source, not from a capture.

| # | Screen / action | What to check |
|---:|---|---|
| 1 | Pause → Options → Display Setup (4) → **Advanced** (screen 27) | Row 7 is `ADVANCED SETTINGS` at row index 7 (`kAdvSkyRowIndex=7`, `menu_native.cpp:43,54`); native sprite-0 arrow remains on this row; when focused, wide cream bar + 3 px rail appear (arrow stays only here on V). Row 8 is `Back`. |
| 2 | ROOT page (Accept on row 7) | Page title `GRAPHICS` in Pricedown at (40,26), uppercase at format boundary (`Style_TitleCopy`); 8 categories + centred `Back`; selected rows use the wide cream bar + rail; read-only breadcrumb `GRAPHICS` under the title. |
| 3 | Eyebrow (top-left of every V page) | `GRAND THEFT AUTO · SAN ANDREAS REMASTERED` in `FONT_MENU 0.36/0.55`, secondary lavender; middle dot `0xB7` renders as a single dot, not a box; does not collide with the bundle mark. |
| 4 | Bundle mark (top-right) | `VI` in Pricedown `0.70/1.10` pink (`#FFB2C6`), edge + night drop, right edge X=604 Y=18; `LAUNCH SERIES` in `FONT_MENU 0.30/0.45` secondary beneath it; text only, no logo bitmap/palm/noise. |
| 5 | Sunset underline + crumb strip | Up to 3 read-only segments starting X=40 Y=62 (`GRAPHICS / <CATEGORY> / <SECTION>`); active segment cream, inactive secondary, `/` muted; 2 px sunset underline at Y=74 under the active segment in three bands flamingo `#CC46A0` / coral `#F76685` / tangerine `#FF885F`. L1/R1 must not move tabs. Check overflow/ellipsis on deep stacks. |
| 6 | Wide cream bar + 3 px rail | On a normal selected row: translucent cream bar `rgba(255,249,203,0.16)` X=36..604, Y−3..Y+21 (24 base px), square corners, no pill; 3 px left rail at X=36/37/38 in pink `#FFB2C6` / coral `#FF8C70` / orange `#FF914D`; label X=57, value right X=600; selected text cream `#FFF9CB`, normal text lavender `#CCC2F5`. Applies to centred `More >` / `Back` when focused (wide bar, centred text, no value). |
| 7 | State markers (find examples in registry pages) | `[LOCKED]` pink `#FFB2C6` (e.g. `colorFilter` under PBR, water/vehicle lock rows), `[RESTART]` peach `#FFD4A8`, `[GATED]` aqua `#B8F0EA`, `[MODIFIED]` lime `#E6FFA3`, `[RO]` secondary lavender, `[OFF]` peach in section description/title `(OFF)`, `[ERROR]` coral where an error message is drawn. No legacy `[OVR]` / `[lock]` / `(restart)` in drawn rows; markers never split when truncated. Confirm markers are readable, not colour-only. |
| 8 | Armed press-twice confirm | Example: Tools → `Presets` → preset details → `Apply <preset>` (or `Reset defaults` confirm / named-config confirm). First Accept: row flips to **solid cream `#FFF9CB`** bar with night text `#0D0C1A` and ` [press again]` suffix; no blink/timer bar; 2 s window; second Accept applies; Back/row change/timeout disarms back to translucent bar. |
| 9 | Backdrop bands | V skin ground is `#0D0C1A` (`vi-night`), replacing the black + back7 frame: 24 horizontal dusk bands from `#1F1F38` at top through `#0D0C1A` around 55% to `#0C0D1B` at bottom; optional 12-band bottom-right sunset wash (X=360..640, Y=260..448) with max alpha 16% (≈15.7%, subtly visible, never overpowering text); 6-segment 2 px top keyline `#4C5FCA → #813DBB → #CC46A0 → #F76685 → #FF885F → #FFA948`. No old top-right back7 panel; no grain/palm/logo. |
| 10 | Footer divider + helper | 1 px `vi-divider` (`rgba(204,194,245,0.14)`) from X=40..604 at Y=424; vanilla `DisplayHelperText` remains last at bottom-right (e.g. `FET_MIG`/`FEH_JMP`/`FEH_BPO`) with its fade; no custom left footer note yet (residual, §5). Back at Y=430 is canvas-clamped: bar is 427..448 (≈21 base px on the Back row) by design; label stays 430..448. |
| 11 | All 29 sections / pagination | Walk all 29 sections (28 original + Shields); confirm `More >` at Y=400 when >11 entries remain, `Back` at Y=430 or next slot, no value on More/Back, `Back` never clips; section pages fit 12 slots (e.g. `Water`: description + 2 group headers + 7 settings + More + Back = 12; never 10 settings + desc + header + More + Back). Root Back/ESC returns to screen 27 row 7. |
| 12 | SA vs V toggle (`UI look`) | From V, toggle `UI look` to `San Andreas (SA)` and capture the same page: classic SA palette/title/arrow, no eyebrow/bundle/crumbs/underline/footer divider/backdrop; then toggle back to V and confirm the Style Spec v1 look returns. Check `ui_preset` receipts (§2) and that no `?`/stale text appears. |
| 13 | Usability | Back/ESC is clear at every depth (page → category → root → screen 27 row 7; ESC at root closes; ESC during a press-twice confirm cancels without applying). Pagination is readable (`More >` / `Back`). `[RO]` rows are obviously read-only (dim value + marker) while selection remains visible; Accept opens row options/info/overlay as appropriate. Footer helper/tooltip text is readable and does not overlap Back or values; row-options Note/Reason text still shows on info rows. |
| 14 | Extra samples recommended by plan §5.2 | Category page with `More >` and Back; `Water` section (desc + 2 group headers + 7 settings + More + Back); row-options page; preset details + armed confirm; Tools & Config page; Modified/Settings keys/Info/Diag; Shields; pause-after-close vanilla Display Setup; 640×448 and 1920×1080; a mid-motion clip (bar slide / page-in) if easy to capture. |

## 4. Static vs runtime split

### PASS (static/build) — done in this lane or verified from V-wave reports

- **Tokens/type/geometry:** palette RGBA values, 6-stop sunset ramp, 12 type roles, 30 px pitch, 12 slots, X=57/600, bar 36..604 / Y−3..Y+21, rail 3 px, footer divider Y=424, title/crumb coordinates, static asserts (`src/core/menu_native.cpp:121-215,297-396`; `native-menu-v1-style.md:9-16`; `native-menu-v3-check.md:11-14`).
- **Rows/selection:** wide cream bar + 3 px rail, page-row arrow retired (kept only screen 27), centred More/Back same bar, 26 px hover band/30 px grid untouched, truncation with `...`, group/desc slot-consuming style, no value on centred rows, Back bar D1 canvas clamp (`native-menu-v2-rows.md:9-17`; `native-menu-v3-check.md:15-19`; `native-menu-v4-chrome.md:9,36`; V3 D1 fixed in V4, verified in V6 `:26,39`).
- **Shell chrome/copy:** eyebrow literal with single `0xB7`, text-only `VI` / `LAUNCH SERIES`, Pricedown title at (40,26) max 480 px, root `GRAPHICS` on V via `Style_TitleCopy`, 3-segment read-only crumb strip at (40,62) with 3-stop 2 px underline at Y=74, footer divider, no mod name or raw `+` in drawn copy (`native-menu-v4-chrome.md:10-23`; `native-menu-v6-check.md:13-19`).
- **Markers/armed:** `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]/[RO]/[OFF]/[ERROR]` normalised, exact accent tokens, markers kept whole under truncation, no legacy `[OVR]/[lock]/(restart)` in rows, armed solid bar + `vi-text-on-solid` + `[press again]` with no blink, `[MODIFIED]` only on editable changed rows, V3 R1 ruling (bar on selectable read-only rows) implemented (`native-menu-v5-markers.md:9-16`; `native-menu-v6-check.md:20-28,39`).
- **Motion:** clocks written only on input/page-open/rebuild, draw read-only (with accepted stale-page state-repair caveat), 140/120/90 ms ease-out, 4 base px page slide, snap on >3 rows/page change/rebuild/zero clock/NaN, SA-classic snap path; page-in slide clamped so Back row does not clip below 448 (`native-menu-v7-motion.md:9-20`; `native-menu-v9-check.md:13-19,43`; `native-menu-v9-fix.md:43`).
- **Backdrop:** V-only gate; full `vi-night` fill, 24 integer-edge bands, 12-band sunset wash max alpha 40/255 = 15.69% ≤16%, 6-segment 2 px keyline; only `Style_DrawRect`; no writes to `m_BackgroundSprite`/`0xBA8298`/`m_aFrontEndSprites`; sprites 13–19 never drawn (`native-menu-v8-backdrop.md:9-32`; `native-menu-v9-check.md:20-26`).
- **Skin selector:** `UiSkin_IsV()` reads `config->uiPreset` live; `kPalV` byte-identical to Style Spec v1 tokens; `kPalSA` classic SA palette; SA hides V chrome/backdrop/footer divider, restores page-row arrow and snaps motion; `ui_preset` row visible only when `customSkinning=1`, hidden from native page build otherwise; receipts `[NativeMenu] skin ...`, ROOT `ui_preset=`, `[UISkin] ...` present (`src/core/menu_native.cpp:162-270,4042-4051,4089-4093,4360-4365,4521-4524,4607-4632`; `ui-look-u5-native-skin.md:11-40`; `ui-skin-ini-keys.md:7-35`).
- **V9 fixes/notes:** D1 `dbglog_first` collisions fixed via file-local `StyleReceiptFirst` for markers/motion/measure; D2 slide clamp fixed; D5 wash assert tightened to `<= 40`; D3 documented accepted (stale-page repair only); D4 skipped (no rect/clock fallback receipt, no reduced-motion toggle; see §5). Old colliding key strings removed (`native-menu-v9-fix.md:29-46,53-54`; `src/core/menu_native.cpp:3694-3717,396,804-813`).
- **Frozen contracts:** hooks `0x57BA58`/`0x576FE0`/`0x573680`, slot-4 backup/restore, 12-slot table/action ids, screen-27 row injection, pagination 10/11, 29 sections / 361 rows / 316 keys static parse, 57 section pages, `legacyFaithful`, persistence (`native-menu-execution-report.md:76-122`; `native-menu-v9-check.md:29-31,34-35`).
- **Artifact:** ASI bytes/mtime/sha256 match V9-fix; source mtime < ASI; all seven style receipts + `stage2b installed` + skin/UISkin format strings present once; game not running (§0–§1).

### UNVERIFIED until the next user run

- Every screenshot in §3: actual V-skin appearance, Pricedown/glyph coverage at 640×448 and 1920×1080, `0xB7` rendering, band subtlety/wash strength/keyline, bar/rail/marker contrast and placement, title/crumb truncation, Back-row clamp, footer helper/non-overlap.
- Motion feel: 140 ms bar/underline slide, 120 ms page-in fade + 4 px slide (no Back clip), 90 ms armed fill/no blink, snap rules, alt-tab/device behaviour; no frame/pacing anomalies.
- Runtime receipt grep: all lines in §2 present in one `skygfx_dbg.log` session, V9 collision fix confirmed live, no flood counts, `style fallback reason=measure` absent in a clean run, section check counts.
- SA vs V toggle: immediate flip/reopen/boot behaviour, receipts with `ui_preset=SA`, classic SA palette/title/arrow/no V chrome confirmed, toggle back to V.
- Usability: Back/ESC depth behaviour, More/Back pagination, read-only `[RO]` clarity, tooltip/helper footer readability, slot-4 restore `ok=1 diff=0`, pause-after-close vanilla Display Setup.
- Runtime registry counts: `NativeBridge_RowCount()` / Diagnostics confirm 361 rows / 316 keys (vs 363/318 in plan/parity/A11) and GTA IV 22 rows / 3 pages.
- No agent-signed visual verdict; user/orchestrator signs screenshots (plan:381-382).

## 5. Residuals / known gaps

1. **V10 (P4) deferred:** optional v1.5 six pixel-grid pictograms / Latin custom display font was decision-gated and **not executed**; v1 has zero per-row icons. Tier B items remain out of v1: rounded 9-slice pills, per-row 32×32 icon atlas, full custom UI font, gradient title fill, blurred live scene, interactive L1/R1 tabs (plan:284-300,370-376,449-462; manifest row V10 "records deferred"). Revisit only after first screenshots/user decision.
2. **Tooltip / footer left note omitted:** V5 deliberately omitted the optional footer left note to avoid the centred Back at Y=430 and the vanilla right helper (`native-menu-v5-markers.md:13`). The footer is currently divider + vanilla `DisplayHelperText` only. Plan open decision #2 recommends implementing it **after P2** if bridge note lookup is stable (X<520, or X<260 / ≤24 chars when Back is at Y=430; plan:156,186,454). Row-options `Note`/`Reason` info rows still exist, so only the selected-row footer note is missing.
3. **GTA IV / row-key counts:** A20's static parse of `BuildSettingRows()` gives **361 rows / 316 unique keys** and **GTA IV 22 rows / 3 pages** (14 editable / 8 RO), not 24 or 15; plan/parity/A11 still quote 363/318. No rows dropped; confirm at runtime via `NativeBridge_RowCount()` / Diagnostics (execution report §4 #1/#3, §9 #7; `native-menu-execution-report.md:126-138,314`). 29 sections / 57 section pages is the current page reality.
4. **V9 notes resolved/standing:** D1 fixed (menu-local receipts), D2 fixed (slide clamp), D5 fixed (assert ≤40); **D3** accepted/documented (stale-page `EnsurePageFresh → RebuildPage` can transitively write clocks on state repair, not per frame); **D4** skipped — no `style fallback reason=<rect|clock>` receipt and no reduced-motion toggle (SA-classic is the only zero-motion path). Confirm `style fallback reason=measure` stays absent in a clean run (`native-menu-v9-check.md:39-45`; `native-menu-v9-fix.md:39-46`).
5. **Carry-over minor:** `[ERROR]` is colour-mapped but no native error-row producer was invented (V6 D2, `native-menu-v6-check.md:40`); Back-row bar at Y=430 is canvas-clamped to ~21 base px (427..448), intentional after V3 D1/V4/V9; `style chrome` receipt includes `markers=... armed=1` contract fields although marker/armed implementation landed in V5 (both present in final binary); header/section wording residuals (`Forward+` hook glyph in non-drawn/shared strings, "instancing" desc) are pre-existing execution-report §9 items, not V-wave regressions.
6. **Docs drift:** execution report §5/§11 still names `SKYGFX PLUS`, `title_glyph=plus_fallback`, and the A16-era ASI (3,045,888 bytes); current source/ASI use `Graphics`/`GRAPHICS` and `title_glyph=none`. Use this report and the current artifact for the P5 run. `menu_native.cpp` remains untracked, so "untouched" claims are by symbol/call-site audit, not git diff (`native-menu-v9-check.md:3,51`).

---

Fix type: docs | Duration: 2026-12-25T19:18:00Z-2026-12-25T19:19:45Z | Files: docs/reports/native-menu-v11-acceptance.md
