# Native menu perfection plan — A20 execution report (ch 91)

Lane: **A20** (P4, final). Scope: docs only — `docs/reports/native-menu-execution-report.md` (this file),
`docs/MASTER-TODO.md`, `docs/plans/next-lanes.md`. No source/INI/header/build edits.
Written: 2026-12-25 16:59–17:02 UTC. Plan: `docs/plans/native-menu-perfection-plan.md` (ch 71, 91–100);
assembled parts under `docs/plans/native-menu-perfection-plan/part-{a,b,c}-*.md`.

## 0. Verdict

**Landed (static + build evidence). Runtime in-game verification is UNRUN and owns every visual /
navigation-feel / screenshot verdict.** Agents A1–A19 all landed in phase order P0→P4; build green; deployed
`E:\games\gtasa_skygfx_plus\skygfx.asi` = **3,045,888 bytes**, mtime **2026-12-25 16:59:12 UTC**, sha256
`331448be99559fdfca52647f3e8276587bcd578711c8f67a1203c29b6d66c113` (stat + sha re-verified by A20 at
17:01 UTC). 96 CSOs up to date, 0 failed. 29 sections (28 original + Shields), 57 section pages, 10-page
Tools & Config page, all 22 feature-parity gaps closed or explicitly deferred (§7, §9).

Evidence labels follow the project mantra (`remaster-movement-mantra.md:273-275`, `native-menu-polish.md:102-105`):
**PASS (static/build)** = verified in source/tree by this lane or the agent report; **UNVERIFIED** = needs
the in-game run (§6).

## 1. Build / deploy gate (ch 98) — final state

Last build was A16's (`python tools/fast_build.py --fastest`, exit 0, `0 compiled, 96 up-to-date, 0 failed`,
MSBuild Release|Win32 incremental OK, `ASI already deployed (3,045,888 bytes - post-build)`). A20 spot checks

(run 17:00–17:01 UTC):

| Check | Result |
|---|---|
| `stat -c '%s %y' E:/games/gtasa_skygfx_plus/skygfx.asi` | `3045888 2026-12-25 16:59:12.296893100 +0000` |
| `sha256sum` deployed ASI | `331448be99559fdfca52647f3e8276587bcd578711c8f67a1203c29b6d66c113` |
| Pre-P0 baseline for comparison (`baseline-2026-12-25.txt:403-405`) | 2,971,136 bytes, 15:15:56 UTC, sha256 `da6009e4…071e` (net +74,752 bytes) |
| `grep -a -o 'stage2b installed'` in ASI | hit |
| `grep -a -o 'section check wave=%d id=%s rows=%d pages=%d'` in ASI | hit |
| `grep -a -o 'art pass back7=1 arrow=1 font_restore=1 title_glyph=plus_fallback'` in ASI | hit |
| `grep -a -o 'SKYGFX PLUS'` in ASI | hit (A16 title literal / `kBrandTitle`) |
| `grep -a -o '\[NativeMenu\]'` | hit (A12/A14/A17–A19 reports) |
| A20 did **not** rerun `--fastest`: docs-only lane; deployed binary is A16's fresh build (16:59:12 UTC, 96/0 shaders). Orchestrator may rerun ch 98 before the user test. | — |

Pre-lane backup present: `E:\games\gtasa_skygfx_plus\skygfx.ini.pre-partc.bak` (7,977 bytes, 16:16 UTC).

## 2. Agent ledger (A1–A19)

ASI bytes are the deployed value recorded at the end of each lane's report (all builds exit 0, 96 shaders
up-to-date / 0 failed, `--fastest` only, no `--check-shaders`, game not launched).

| Agent | Ch | Landed | Files touched | Deployed ASI bytes (mtime UTC) | Report |
|---|---|---|---|---|---|
| A1 | 72 | Shared core `menu_core.h/.cpp` (12 kinds, 24 gates, 14 step overrides, defaults, format, hard override, step tables); golden harness 62,364 cases / 0 fail; ImGui output byte-identical | `menu_core.h` (new, 138 L), `menu_core.cpp` (new, 637 L), `menu_internal.h`, `menu_settings.cpp`, `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp`, `build/skygfx.vcxproj(.filters)` | 2,971,648 (16:23:25) | `native-menu-a1-core.md` |
| A2 | 73 | Native consumes core; `NREK_*`/`NativeRowEditKind`/native format switch/step forwarders deleted; `core adopt` receipt | `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | 2,972,672 (16:24:35) | `native-menu-a2-adopt.md` |
| A3 | 74 | 8th category **Tools & Config**; bounded breadcrumbs (`SkyGFX+ - <x>`); cursor memory/clamp; 12-slot geometry; empty states; `crumbs=` on page-open receipts | `menu_native.cpp` | 2,973,696 (16:26:03) | `native-menu-a3-nav.md` |
| A9 | 80 | `[OVR]`/`[GATED]`/`(restart)` markers + disabled colour; hard-override input guard (+ re-check before write); 9 bridge accessors (note/warn/inactive/restart/mode/water/refl); `row flags` receipt (64 keys/session max) | `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | 2,975,744 (16:27:25) | `native-menu-a9-gates.md` |
| A10 | 81 | `NativeBridge_RowSyncChoice` (4 PresetChoice rows) before page build + before enum edit; MASK RMW + `IvGradeMaskRowEdit`; NOISEQ display/cycle parity (0..3); 19 onEdit shims audited; `sync` (change-only) + `edit` receipts | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h` (`menu_presets.cpp` untouched) | 2,979,328 (16:28:57) | `native-menu-a10-sync.md` |
| A11 | 82 | Real `MenuSection` **Shields** appended (index 28, 7 rows); removed duplicate Shields block from ImGui Advanced pane; `kCat_Advanced={27,28}`; `section check` receipt; `sections=29` | `menu_sections.cpp`, `menu_native.cpp` | 2,979,840 (16:30:20) | `native-menu-a11-shields.md` |
| A4 | 75 | Tools **Presets** → 17-row browser (10+More/7, `(current)`), details/confirm page (pipes/filter/grade/SSAO/trails, restart warning data-driven), press-twice within 2 s, `ApplyPreset`+`resetValues`+`derivePipelineFromPipes`, persist only after confirm | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h` | 2,988,032 (16:32:10) | `native-menu-a4-presets.md` |
| A5 | 76 | Row options on every setting-row Accept (Key/Current/Default/Status/Restart/Range/Reason/Note; reset default/mode/water/refl; precise-editor overlay); Tools **Reset defaults** (29 sections → confirm page, press-twice, ImGui-identical walk); `reset row`/`reset section` receipts; 12 bridge accessors | `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | 3,002,880 (16:35:50) | `native-menu-a5-reset.md` |
| A6 | 77 | Tools **Changed only** (virtual list over `GetCoverageRows()`, `<Section>: <label>`, edit/reset inline, empty state + no-default note) and **Search (overlay)**; `NativeBridge_ChangedRows` (cap 512); `changed page`/`search open` receipts | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h` | 3,005,952 (16:37:00) | `native-menu-a6-search.md` |
| A7 | 78 | Tools **Info** hub: Effective summary (pure `MenuBuildEffectiveSummary` in `menu_sections.cpp`), INI Keys (318 keys, 32 pages), All Settings (318, 32 pages); read-only, Accept → overlay; `info page` receipts | `menu_sections.cpp`, `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | 3,014,656 (16:39:06) | `native-menu-a7-info.md` |
| A8 | 79 | Tools **Diagnostics** hub: Effective summary, Subsystem state, Forward+ stats, Profiler, Noise & preview (tile/quality/preview, **Regenerate noise** with q 0..3 → 32/128/512/1024, overlay preview); `diag page`/`diag noise` receipts; 5 bridge accessors | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`, `menu_sections.cpp` | 3,026,944 (16:41:20) | `native-menu-a8-diag.md` |
| A13 | 84 | Shared `MenuCore_IsValidCfgName` (ImGui forwarder); Tools **Named configs** (list `configs\*.ini` cap 32 sorted, confirm page Load/Overwrite press-twice, New → overlay), **Reload INI** (`reloadAllInis`+rebuild); hex `0x%X` display + step 1 for `keySwitch`/`keyReload`, Accept → overlay | `menu_core.h/.cpp`, `debugmenu_ui.cpp`, `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | 3,035,136 (16:44:02) | `native-menu-a13-configs.md` |
| A14 | 85 | Repeat acceleration (first 6 repeats ×1, repeat 7+ ×4 for INT/FLOAT only, 500 ms idle reset, same page/item/key/dir), input-state reset on all transitions, cancel-pending delegation, accept-wins-over-LR, `input repeat` receipts (first engage + first fast) | `menu_native.cpp` | 3,037,696 (16:46:01) | `native-menu-a14-input.md` |
| A15 | 86 | Page staleness token (`config`/rows/sections/slot) + in-place rebuild in draw/input/switch; stack validation; slot-4 `Slot4ScreenLooksSane` (`FEH_DIS`), backup-once, fail-closed open, restore+verify+cache-invalidate on every exit, stale reset, `page rebuild`/`slot4 backup`/`slot4 restore`/`stale reset` receipts | `menu_native.cpp`, `menu_native_bridge.cpp` | 3,041,280 (16:47:37) | `native-menu-a15-staleness.md` |
| A12 | 83 | Section desc row + group headers (`IK_DESC`/`IK_GROUP`, action-20 SKIP, disabled colour, cursor skips), `(OFF)` title/category suffix + `off: settings remain editable` hint, `section name` receipt, `pages=` counts desc/groups | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`, `menu_internal.h` (decl), `menu_sections.cpp` (wrapper) | 3,043,328 (16:49:50) | `native-menu-a12-groups.md` |
| A17 | 88 | Wave-1 wiring: 10 ids in `SectionWaveForId`; `CountSectionPages` fix (General 4→3); `section check wave=1` receipt; static audit of rows/pages/kinds/markers/steps | `menu_native.cpp` | 3,043,840 (16:52:10) | `native-menu-a17-wave1.md` |
| A18 | 89 | Wave-2 wiring: 10 ids; `ClampMenuRanges` before persist (Tonemap min/max defect); IV mask via `IvGradeMaskSet`; Film grain duplicate label → `Grain FX pass`; Water `[lock]` marker; `NativeBridge_ClampMenuRanges` | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h` | 3,044,864 (16:53:46) | `native-menu-a18-wave2.md` |
| A19 | 90 | Wave-3 wiring: 9 ids incl. Shields; Vehicle reflection `[lock]` marker (`NativeBridge_RowReflectionOverride`); `section check wave=3` for all 29 | `menu_native.cpp` | 3,044,864 (16:55:21; same size as A18 — new table entries in alignment padding; `menu_native.obj` recompiled 16:55:19) | `native-menu-a19-wave3.md` |
| A16 | 87 | Art/vanilla-plus pass: `kBrandTitle = "SKYGFX PLUS"` (title/crumbs/screen-27 row 7; `+` is not a plus in FONT_GOTHIC/FONT_MENU → fallback per ch 87 step 2); CFont base state snapshot/restore (`0xC71A60..0xC71A9C`) on every page/screen-27 exit incl. SEH; arrow gating `SafeReadableSpan`; `art pass` one-shot receipt | `menu_native.cpp` | **3,045,888** (16:59:12) | `native-menu-a16-art.md` |
| A20 | 91 | This report; MASTER-TODO + next-lanes fold | docs only | n/a | this file |

Phase order actually observed in timestamps: P0 A1 → P1 A2/A3/A9/A10 → P3 A11 → P2 A4/A5/A6/A7/A8/A13 →
P1 A14/A15/A12 → P3 A17/A18/A19 → P4 A16/A20. All chapter `Depends on` chains were satisfied on substance
(e.g. A12 needed A11; A17–A19 needed A12); A11 landed before A12 (dependency) and A12 before wave 1/2/3.
No concurrent writes to the five serialized files are visible in the mtime trail (each lane edited after the
previous deploy timestamp). A17/A18/A19 reports carry the handoff bundles.

## 3. Section / page inventory — all 29 sections

Source: A17/A18/A19 per-section tables (registry `GetSettingRows()` filtered by tab == section id; pages =
`CountSectionPages(1 desc + distinct consecutive group headers + rows)` under the A12 12-slot budget: 10 +
`More >` while >11 entries remain, final ≤11 + `Back`). A20 re-parsed `BuildSettingRows()` in
`src/core/menu_settings.cpp` (lines 51–1358) and reproduced every per-tab row count below exactly.

| # | Section (tab id) | Wave | Rows | Entries (desc+groups+rows) | Pages | Kinds / notes |
|---|---|---|---:|---:|---:|---|
| 1 | Main | 1 | 49 | 56 | 6 | BOOL 36, ENUM 8, INT 3, STATIC 1, NONE 1; `colorFilter` `[OVR]` under PBR |
| 2 | General | 1 | 24 | 31 | 3 | BOOL 11, BOOL8 1, INT 2, FLOAT 5, ENUM 3, NONE 2 |
| 3 | SMAA | 1 | 1 | 3 | 1 | BOOL 1 |
| 4 | SSAO | 1 | 10 | 12 | 2 | BOOL 2, INT 1, FLOAT 5, STATIC 1, STATICF 1 |
| 5 | DOF | 1 | 5 | 7 | 1 | BOOL 1, FLOAT 4; `dofBokehRadius` step 0.1 (gap, §9) |
| 6 | Bloom | 1 | 4 | 6 | 1 | BOOL 1, ENUM 1, FLOAT 2 |
| 7 | Motion blur | 1 | 6 | 9 | 1 | BOOL 3, FLOAT 3 |
| 8 | God rays | 1 | 6 | 8 | 1 | BOOL 1, INT 1, FLOAT 4 |
| 9 | Sun shafts | 1 | 3 | 5 | 1 | BOOL 1, FLOAT 2 |
| 10 | Height fog | 1 | 8 | 10 | 1 | BOOL 1, FLOAT 7; `heightFogStartHeight` step 1.0 (gap, §9) |
| 11 | Tonemap | 2 | 10 | — | 2 | BOOL 1, FLOAT 8, ENUM 1; min/max clamp fixed (A18) |
| 12 | Film grain | 2 | 3 | — | 1 | `Grain FX pass` native label for `grainEnable` (A18) |
| 13 | Colour filter | 2 | 16 | — | 2 | BOOL 1, BOOL8 1, INT 4, FLOAT 10 |
| 14 | **GTA IV** | 2 | **22** | — | 3 | BOOL 1, MASK 5, NONE 2 (RO), ENUM 1, FLOAT 7 (`rFg`), STATICF 2 (RO), STATIC 4 (RO); **not 24** (§5) |
| 15 | SSS | 2 | 15 | — | 2 | BOOL 3, FLOAT 12 |
| 16 | Radiosity | 2 | 10 | — | 2 | BOOL 3, INT 3, FLOAT 1, ENUM 2, NONE 1 (RO) |
| 17 | Pipe chain | 2 | 3 | — | 1 | BOOL 2, FLOAT 1 |
| 18 | VCS trails | 2 | 4 | — | 1 | BOOL 1, INT 3 |
| 19 | Water | 2 | 35 | — | 4 | BOOL 11 (incl. `waterParallaxEnable` ×2), INT 1, FLOAT 20, ENUM 3; `[lock]` marker |
| 20 | Clouds | 2 | 6 | — | 1 | BOOL 6 |
| 21 | Buildings | 3 | 3 | 6 | 1 | ENUM 1, BOOL 1, FLOAT 1 |
| 22 | Vehicle | 3 | 30 | 37 | **4** | ENUM 2, FLOAT 19, BOOL 6, INT 3; `[lock]` reflection marker (A19) |
| 23 | Vegetation | 3 | 12 | 17 | 2 | BOOL 9, ENUM 1, NONE 1 (RO), INT 1; desc says "instancing" (gap, §9) |
| 24 | Lighting | 3 | 2 | 4 | 1 | BOOL 1, INT 1 |
| 25 | Lighting & Sky | 3 | 13 | 17 | 2 | FLOAT 8, BOOL 3, ENUM 2 |
| 26 | Peds | 3 | 5 | 8 | 1 | BOOL 4, ENUM 1 |
| 27 | Shadows | 3 | 17 | 23 | **3** | ENUM 8, INT 4, BOOL 3, NONE 2 (RO) |
| 28 | Advanced | 3 | 32 | 43 | **5** | BOOL 13, BOOL8 2, INT 6, FLOAT 1, NOISEQ 1, STATIC 4, STATICB 3, NONE 1, INIINT 1 |
| 29 | Shields | 3 | 7 | 9 | 1 | BOOL 7; native-reachable via Advanced category (`kCat_Advanced={27,28}`); once in ImGui |
| | **Totals** | | **361** | | **57** | 116 + 124 + 121 rows (waves 1/2/3) |

Static pages: ROOT (9 items: 8 categories + Back) + 8 category pages + 57 section pages. Tools & Config
final content (11 rows + Back = 12 slots, Back Y=430): `Presets`, `Named configs`, `Reset defaults`,
`Changed only`, `Info`, `Diagnostics`, `Search (overlay)`, `Save INI`, `Reload INI`, `Open overlay (full)`,
`Back`. Module pages (from reports): Presets list 2 pages + details page; Reset defaults list 3 pages (29
sections) + confirm page; Changed only paginated; Info hub + Effective summary + INI Keys 32 pages + All
Settings 32 pages (318 keys: 31×10 + 8); Diagnostics hub + 5 sub-pages; Named configs list (10/page) +
confirm page; Row options (≤12 slots).

## 4. Discrepancies found while collating (A20)

1. **Row/key totals.** Plan & `native-menu-feature-parity.md:9` say **363 rows / 318 unique keys**; A20's
   static parse of `BuildSettingRows()` (`menu_settings.cpp:51-1358`) counts **361 rows / 316 unique keys**
   (40 duplicated keys, 45 extra rows) — and the A17/A18/A19 per-section row counts match that parse exactly
   (49+24+1+10+5+4+6+6+3+8=116; 10+3+16+22+15+10+3+4+35+6=124; 3+30+12+2+13+5+17+32+7=121). No rows are
   dropped natively (every registry row is on some page); the 363/318 figure is 2 higher than the current
   tree and should be confirmed against `NativeBridge_RowCount()`/Diagnostics at first game run. A11's
   "rows still 363 / 318" line was quoted, not recounted.
2. **A19 arithmetic.** `native-menu-a19-wave3.md:21-22` states wave-3 = "129 rows / 393 entries"; the same
   report's per-section table sums to **121 rows** and **164 entries** (6+37+17+4+17+8+23+43+9). The table
   is authoritative; the summary line is wrong.
3. **GTA IV rows.** feature-parity said 24, page map said 15 (with an inline "wait — let us count carefully"
   note at `native-menu-page-map.md:176`), runtime registry is **22** (A18 §"runtime-count conflict
   resolved": 15 non-rFg rows + 7 `rFg` grade floats; 14 editable / 8 RO). A20's parse reproduces 22.
4. **Page counts vs chapters.** Page counts differ from chapter flat-row estimates wherever A12
   desc/group slots push entries past a page boundary (General 4→3 by the `CountSectionPages` fix; Main
   5→6; Vehicle 3→4; Shadows 2→3; Advanced 4→5; Colour filter/GTA IV/SSS/Water/Vegetation/Lighting &
   Sky per A18/A19 tables). `native-menu-page-map.md:507` still lists the pre-A12 "49 pages / 45 section
   pages" estimate; the page map has **not** been rewritten to the 29-section / 57-page reality (see §9).
5. **Brand title.** A16 changed the visible title and screen-27 row 7 from `SkyGFX+` to **`SKYGFX PLUS`**
   (ch 87 step 2 fallback; `+` glyph in `fonts.dat`/`fonts.txd` is a hook mark, proven in
   `native-menu-a16-art.md`). Chapter 100 script text saying "`SkyGFX+` at row 7" now reads `SKYGFX PLUS`;
   ch 92/93 receipt greps are unaffected (page names/crumbs are not exact-matched). The `+` in `Forward+`
   strings elsewhere is still drawn with the same glyph (residual §9).
6. **Tools page size.** The Tools page is now 11 content rows + Back = 12 slots (Back at Y=430, no `More`).
   Adding any further Tools entry needs pagination (currently unused).
7. **`a1_golden` location.** The golden harness (`golden_result.txt`, 62,364/0 fail) and A1's byte-exact
   `before/` snapshot live **outside the repo** at `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\a1_golden\`
   (A1 also kept build logs there). They are not in `docs/plans/native-menu-perfection-plan/baseline/`.
   Copy the folder into the repo or keep the temp path alive if a rollback to A1 is ever needed.
8. **A16 title constant.** `kBrandTitle` drives title, crumbs and the screen-27 label, so screen-27 row 7
   reads `SKYGFX PLUS` (row index/action/Y unchanged: row 7 at (320,360), Back row 8 at (320,390)).

## 5. Receipt grep checklist (ch 92/93) — expected values for the user run

Grep `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (rename/clear before launching). Install lines are one-shot
(`dbglog_first`); page lines are 2 s-throttled; edit/sync lines are change-only. No per-frame/per-row lines
by design (ch 93).

| Tag | Expected value | Emitted by |
|---|---|---|
| `[NativeMenu] stage2b installed` | `[NativeMenu] stage2b installed hooks=3 advRow=1 ... sections=29` | install (A11) |
| `[NativeMenu] core init` | `[NativeMenu] core init kinds=12 gates=24 step_overrides=14` | install (A1) |
| `[NativeMenu] core adopt` | `[NativeMenu] core adopt edit_kinds=8 steps=14` | install (A2) |
| `[NativeMenu] art pass` | `[NativeMenu] art pass back7=1 arrow=1 font_restore=1 title_glyph=plus_fallback` | install (A16) |
| `[NativeMenu] section check` | `wave=1\|2\|3 id=<id> rows=<n> pages=<n>` — once per section per session on first open; values from §3 (e.g. `wave=1 id=Main rows=49 pages=6`, `wave=2 id=GTA IV rows=22 pages=3`, `wave=3 id=Shields rows=7 pages=1`) | page build (A11/A17–A19) |
| `[NativeMenu] section name=` | `name=<label> sw=<n> on=0\|1 desc=0\|1 groups=<n>` | page 1 of a section (A12) |
| `[NativeMenu] page open` | `name=ROOT sections=29 rows=registry crumbs=SKYGFX PLUS`; `category=<Cat> crumbs=...`; `section=<label> crumbs=...`; `name=<title> (more) crumbs=...`; Tools pages `name=Presets` / `name=Row options` / `name=Reset defaults` / `name=Changed` / `name=Named configs` / … plus `crumbs=...` | open/More/pop (A3+) |
| `[NativeMenu] page pop` | `name=<page name>` | Back/ESC pop |
| `[NativeMenu] page close` | `page close -> screen=27 item=7` | root Back/ESC/close |
| `[NativeMenu] set` | `key=<key> value=<formatted>` (e.g. `key=preset value=<name>(<idx>)`) | every native edit/confirm |
| `[NativeMenu] reset row` | `key=<key> mode=default\|mode\|water\|refl ok=1` | row options reset (A5) |
| `[NativeMenu] reset section` | `name=<section label> changed=<n> ok=1` | reset defaults confirm (A5) |
| `[NativeMenu] preset details` | `name=<name> idx=<n> current=<n>` | Preset details open (A4) |
| `[Preset] applied` | `[Preset] applied=<name>(<idx>) bp=<n> vp=<n> cf=<n> grade=<n>` | second Accept on `Apply <name>` (existing `presets.cpp:90-91`) |
| `[NativeMenu] changed page` | `rows=<n>` | Changed only page build (A6) |
| `[NativeMenu] search open` | `overlay` | `Search (overlay)` action (A6) |
| `[NativeMenu] info page` | `page=effective\|ini_keys\|all_settings count=<n>` (`count=318` for both lists if the registry is unchanged) | Info pages (A7) |
| `[NativeMenu] diag page` | `page=hub\|effective\|subsystem\|forward\|profiler\|noise` | Diagnostics pages (A8) |
| `[NativeMenu] diag noise` | `q=<0..3> size=<32\|128\|512\|1024> ok=0\|1` | `Regenerate noise` (A8) |
| `[NativeMenu] row flags` | `key=<key> ro=<0\|1> ovr=<0\|1> gate=<0\|1> restart=<0\|1>` (max 64 keys/session; e.g. `key=colorFilter ro=0 ovr=1 gate=0 restart=0`) | first flagged row seen (A9) |
| `[NativeMenu] sync` | `key=<key> active=<n> custom=0\|1` (change-only; `reflectionStyle`, `radiosityType`, `waterPreset`, `ivGradePreset`) | page build/edit sync (A10) |
| `[NativeMenu] edit` | `key=<key> kind=mask\|noise\|enum shim=<name\|none>` (`shim=none` for `NoiseQuality`) | edit receipt (A10, throttled) |
| `[NativeMenu] config list` | `count=<n>` | Named configs page (A13) |
| `[NativeMenu] config load` / `config save` | `name=<name> ok=0\|1` | confirm actions (A13) |
| `[NativeMenu] reload ok` | `[NativeMenu] reload ok` | `Reload INI` (A13) |
| `[NativeMenu] input repeat` | `key=<key> step=<eff> rep=<n>` (first engage `rep=1`, and first acceleration) | hold L/R on INT/FLOAT (A14) |
| `[NativeMenu] page rebuild` | `reason=config\|rows\|sections\|slot` | token mismatch rebuild (A15) |
| `[NativeMenu] slot4 backup` | `valid=1 title=FEH_DIS` (failure: `valid=0 reason=layout\|copy`) | first root open (A15) |
| `[NativeMenu] slot4 restore` | `ok=1 diff=0` (failure `ok=0` never throttled) | every close/switch/stale (A15) |
| `[NativeMenu] stale reset` | `screen=<n>` | leftover screen cleanup (A15) |
| `[NativeMenu] open ImGui from native page` | existing | overlay actions |
| `[NativeMenu] preset_seh` | `preset=<n>` — failure only, must stay ABSENT in a clean run | apply fault (A4) |
| `skygfx: loadConfig` | existing | config load (A13/A15) |
| `save INI requested` / `[Menu] reset section` / `[Menu] reset ` | existing ImGui receipts | ImGui regression checks |

No-flood check: any single `[NativeMenu]` tag >8 lines in 2 s is a defect (ch 93). Section/page/row-flags
lines are bounded per session; `set`/`sync`/`edit` fire only on change.

## 6. User test script (ch 100, adapted to the landed UI)

**Before launching:** close the game; orchestrator has deployed the ASI (3,045,888 bytes, 16:59:12 UTC),
`skygfx.ini` is backed up at `skygfx.ini.pre-partc.bak` (+ `configs\` if present; see §10); rename
`skygfx_dbg.log`. Launch `E:\games\gtasa_skygfx_plus\gta_sa.exe` normally.

1. **Reach the menu:** `ESC` → `Options` → `Display Setup` (4) → `Advanced` (27). Look for **`SKYGFX PLUS`**
   at row 7 (320,360) and `Back` at row 8 (320,390). Accept opens ROOT.
2. **ROOT (`SKYGFX PLUS`):** title `SKYGFX PLUS`, 8 categories (Main, General, PostFX, Water & World,
   Vehicle & Peds, Lighting & Shadows, Advanced, Tools & Config) + Back; vanilla look (light-blue title,
   blue selected row, arrow only on the selected row, back7 backdrop top-right, vanilla helper line
   bottom-right). Note whether the title's `PLUS` renders cleanly (it replaces the ch 100 `+` check because
   `+` is not a plus glyph in the game fonts).
3. **Walk every section once** (29): each opens `SkyGFX+ - <label>` (breadcrumb), page 1 starts with the
   section description row and group headers (dim, cursor skips them), master switch first on switched
   sections (`(OFF)` in title + `off: settings remain editable` when off), `More >` when >11 entries, `Back`
   last at ≤Y=430, no clipping/overlap. Back/ESC deep page returns to the opening row; root Back returns to
   screen 27 row 7. Sections: Main, General, SMAA, SSAO, DOF, Bloom, Motion blur, God rays, Sun shafts,
   Height fog, Tonemap, Film grain, Colour filter, GTA IV, SSS, Radiosity, Pipe chain, VCS trails, Water,
   Clouds, Buildings, Vehicle, Vegetation, Lighting, Lighting & Sky, Peds, Shadows, Advanced, Shields.
4. **Edits (note originals):** toggle SSAO (`L/R`), cycle `Tonemap operator`, hold Right on `SSAO radius`
   (6 steps at ×1, then faster ×4 after ~200 ms; `input repeat` receipt), toggle a GTA IV mask bit (combo
   flips to `Custom`), step `Radiosity`/`Water`/`Reflection style` combos (→ `Custom`), try `colorFilter`
   under PBR (shows `Modern (8) [OVR]` in dim colour, refuses edit), check `[RO]`/`[GATED]`/`[lock]`/
   `(restart)` markers. **Accept on any row → Row options** (Key/Current/Default/Status/Restart/Range/
   Reason/Note; `Reset to default` press-twice; `Open precise editor (overlay)` for numeric/RO). Close and
   reopen: values persist; `set key=` receipt present. Note: Accept is Row options on every setting row
   (ch 76 supersedes the Stage 2b accept-edit shortcut).
5. **Tools & Config** (row 7): `Presets` (17, 10 + `More >`; `(current)`; select → details with
   pipes/filter/grade/SSAO/trails and restart row; first Accept arms `[press again]`, second within 2 s
   applies → `[Preset] applied=`, `set key=preset`; cancel/back/row-change clears), `Named configs`
   (list `configs\*.ini`, select → Load/Overwrite press-twice, `New named config...` → overlay),
   `Reset defaults` (29 sections → `Reset N changed rows` confirm, press-twice; 0 changed shows message),
   `Changed only` (edit a row, reappears in list with `<Section>: <label>`; reset removes it; empty state
   text), `Info` (Effective summary, `INI Keys (N)`, `All Settings (N)` — read-only, Accept opens overlay),
   `Diagnostics` (Effective summary, Subsystem state, Forward+ stats, Profiler, Noise & preview with
   `Regenerate noise` + overlay preview), `Search (overlay)` (opens ImGui search), `Save INI` (active slot),
   `Reload INI` (`reload ok`), `Open overlay (full)`.
6. **ESC / slot:** section → category → root → screen 27 row 7; ESC at root; ESC during a press-twice
   confirm cancels without applying; change Config slot in the overlay (or F11 / `Reload INI`), close,
   reopen native page → selected-slot values, no `?`, no leftover table; if the page is open during a slot
   switch expect `page rebuild reason=slot` (or `config`) + `slot4 restore ok=1`. Open/close pause 5×:
   Display Setup is vanilla again, no SkyGFX residue, no crash/hang.
7. **Shields:** native section under Advanced = 7 rows, edit/persist/reopen; ImGui sidebar shows Shields
   after Advanced; Advanced pane has no duplicate shield rows; section reset works.
8. **Overlay fallback paths:** `New named config...`, hex hotkey Accept (`keySwitch`/`keyReload`), read-only
   rows, Info/All Settings rows, `Search (overlay)` and `Open overlay (full)` all open the ImGui overlay; no
   fake native text field exists (policy A13).

**Look at:** title/`SKYGFX PLUS` glyphs, row/column alignment, right values not clipped into the helper
band, arrow only on screens 4/27, contrast, Back/More centred, helper text (`ENTER MENU`/`BACK`/`ADJUST`),
missing/duplicate rows, crash/hang/black screen, stale SkyGFX page in pause/display, `Forward+` glyphs
(known artifact, §9).

**Report back:** exact path/screen + reopen repro; full-screen screenshots (expected vs actual) for: root,
each category page, one sample per wave (e.g. SSAO, GTA IV, Vehicle), every Tools sub-page, Shields, Row
options, screen 27, pause-after-close; tail of `skygfx_dbg.log` lines with `[NativeMenu]`/`[Preset]`/
`[Menu]`; before/after INI values and persistence after restart; input oddities (key/button, repeat speed,
double action); whether `gta_sa.exe` was running during any build/deploy; pass/fail per screen.

## 7. Feature-parity gap closure (gaps 1–22, `native-menu-feature-parity.md:188-261`)

| # | Gap | Status | Where / receipt |
|---|---|---|---|
| 1 | Presets pane | **Closed** (A4) | Tools `Presets`; `preset details`, `[Preset] applied=` |
| 2 | Per-row reset-to-default | **Closed** (A5) | Row options; `reset row ... mode=default` |
| 3 | Search / filter / changed-only | **Closed** (A6) | Tools `Changed only` + `Search (overlay)`; `changed page`, `search open` |
| 4 | INI Keys / All Settings panes | **Closed** (A7) | Tools `Info`; `info page=ini_keys\|all_settings count=` |
| 5 | Live diagnostics / effective summary / Forward+ stats | **Closed** (A8) | Tools `Diagnostics`; `diag page=` |
| 6 | Tooltips/help/notes/gate reasons | **Closed** (A5/A9) | Row options Key/Status/Range/Reason/Note; bridge accessors; `row flags` |
| 7 | Inactive/hard-override gating | **Closed** (A9) | `[OVR]`/`[GATED]` + disabled colour + input guard |
| 8 | PresetChoice combos un-synced | **Closed** (A10) | `NativeBridge_RowSyncChoice`; `sync key=` |
| 9 | Shields tab unreachable natively | **Closed** (A11/A19) | Section 29; `section check wave=3 id=Shields rows=7 pages=1` |
| 10 | Group headers / desc / OFF hints | **Closed** (A12) | `IK_DESC`/`IK_GROUP`, `(OFF)`, `section name=` |
| 11 | NOISEQ preview/regenerate | **Closed** (A8) | Diagnostics → Noise & preview; `diag noise` |
| 12 | Section reset confirmation modal | **Closed** (A5) | Tools `Reset defaults`; `reset section` |
| 13 | Apply-to-engine / Reload INI | **Closed** (A13) | Tools `Reload INI`; `reload ok` (`save INI` kept) |
| 14 | Named configs | **Closed** (A13) | Tools `Named configs`; `config list/load/save`; New → overlay |
| 15 | Continuous numeric adjustment | **Partially closed / deferred** (A14 + core) | Repeat acceleration ×4 after 6 repeats; coarse auto steps for wide ranges (`vehPBRLayers`, `zwriteThreshold*`, `waterSpecularPower`) left on shared `MenuCore_StepFor` (override count frozen at 14) |
| 16 | Hotkey hex input/display | **Closed (display/policy)** (A13) | `0x%X` + step 1 + Accept → overlay editor; no native key capture (policy) |
| 17 | Config slot switch stale guard | **Closed** (A15) | Token + rebuild + `stale reset` + `slot4 restore` |
| 18 | Menu-side clamps not run by native | **Closed** (A18) | `NativeBridge_ClampMenuRanges()` before persist |
| 19 | Section-switch ON/OFF invisible | **Closed** (A12) | `(OFF)` title/category + desc hint; `section name=... on=` |
| 20 | "Custom" semantics explained nowhere | **Closed** (A5/A10) | Row options Reason/Note + `sync ... custom=1` |
| 21 | RO diagnostics rows lack live counters | **Closed** (A8/A5) | Diagnostics text pages + Row options Current/Note |
| 22 | Auto-save vs explicit Save INI | **Kept intentionally** (behaviour parity) | Native auto-persists per edit (`PersistConfigAndExtras`); Tools `Save INI` remains; documented, not a defect |

## 8. Definition of Done (ch 97)

- [x] **PASS (static/build)** A1–A19 landed in order with handoff evidence; A20 docs fold this file. No lane reported out-of-scope edits (§2).
- [x] **PASS (static)** P0–P4 exit gates met on substance; single-writer mtime trail shows serialized edits; phase order deviated only where dependencies allowed (A11 before A12; A11 landed before wave lanes).
- [x] **PASS (build)** Build green (`--fastest` exit 0, 96 CSO up-to-date, 0 failed, no new warnings reported in touched TUs); deployed ASI **3,045,888 bytes @ 16:59:12 UTC**; install receipt strings `sections=29` (format string present; runtime value is UNVERIFIED).
- [x] **PASS (docs)** All 22 gaps closed or explicitly deferred with reason/owner (§7, §9).
- [~] **PARTIAL (static)** Registry intact: 361 rows / 316 unique keys / 40 dup keys by A20 parse (plan said 363/318 — §4 #1, pending runtime `RowCount`); Shields 7 rows native-reachable and once in ImGui; 29 sections. All rows reachable once (A17–A19 tables).
- [ ] **UNVERIFIED** Every section opens/pops/edits/persists/reopens; ESC/Back returns opening row; slot 4 restored; slot switch shows current values no `?` (static code + receipts exist; needs §6 run).
- [ ] **UNVERIFIED** Row options / reset / presets / changed / info / diagnostics / configs / hex / input / group / desc receipts captured from a live log (§5 list).
- [ ] **UNVERIFIED** ImGui regression (overlay, search, changed-only, presets, reset modal, named configs, Shields nav, no missing/dup rows).
- [ ] **UNVERIFIED** Receipts bounded in a live log (no flood).
- [ ] **UNVERIFIED** Screenshots (root, categories, sections, Tools, Shields, row options, screen 27, pause) reviewed/signed by orchestrator + MiMo; CFont restore / arrow gating seen in-game.
- [x] **PASS (docs)** Rollback point recorded (§10); execution report landed; MASTER-TODO + next-lanes folded; ch 100 script handed off in §6; static vs runtime labelled.
- [ ] **UNVERIFIED** Commit status: working tree is **uncommitted** (branch `expIV-work`); orchestrator authorises commit / records hash (ch 91 step 9).

## 9. Known gaps & residuals (not fixed by this plan; owners listed)

1. **Steps vs chapter prose** (owned by shared `MenuCore_StepFor`, `menu_core.cpp`): `dofBokehRadius` 0.1 vs ch 36 prose 0.05; `heightFogStartHeight` FLOAT gets auto step 1.0 (dead 5.0 int-table entry can never apply to FLOAT; ch 41 expects 600 steps); `tonemapMaxExposure` 0.05 (ch says 0.01), `tonemapCurveLows/Highs` 0.01 (ch says 0.05), `ivGamma` 0.05 (ch says 0.01); `waterSpecularPower` 1..1024 step 1 (native table not in plan; A14 ×4 repeat mitigates); `vehPBRLayers`/`zwriteThreshold*` step 5 (parity gap 15 `[S]` step 1 not applied). Fixing any needs a core override + `step_overrides` bump (would change the `core init` receipt counts).
2. **`kKeyDefaults` gaps** (`menu_core.cpp`, moved verbatim): missing `gta5Mode`, `cutsceneGlareFix`, `pointLightSpriteFix`, `interiorAmbientFix` → no reset default for those keys and Changed-only treats them as always changed (no-default rule). `vanillaMode` intentionally default-less (ch 33).
3. **`RowNeedsRestart` list** (`menu_rows.cpp` frozen; mirrored in `BridgeRowNeedsRestart`): ch 10 design additions `shadowMode` (only when Off), `shadowContractEnable`, `legacyFaithful` are not marked `(restart)` and do not appear in the preset restart warning.
4. **`Forward+` `+` glyph** in shared/frozen strings (`menu_settings.cpp` labels/desc, `menu_sections.cpp` desc, `menu_native.cpp` `Forward+ stats`/`Diag Forward+`): drawn with glyph id 11 (hook mark). Needs a wording pass ("Forward PLUS") with ImGui parity or accepted as a vanilla-font artifact.
5. **Vegetation section desc** still mentions "instancing" although the instancing row was removed from the registry (cosmetic shared text; left to avoid ImGui drift).
6. **A19 summary arithmetic** (129 rows / 393 entries) wrong vs its own table (121 / 164) — corrected here; no code impact.
7. **Row/key totals** 361/316 static vs 363/318 in plan/parity/A11 — confirm with runtime `NativeBridge_RowCount()` / Diagnostics at first run.
8. **Docs not yet rewritten to final state** (outside A20's write scope — ch 99 items 4–6): `native-menu-page-map.md` still describes 28 sections / 35-row-under-counted tables / pre-A12 page estimates / Shields inside Advanced; `native-menu-history-map.md` has no A1–A20 entries or final module sizes; `native-menu-feature-parity.md` lacks the closure addendum; `native-menu-polish.md`/`vanilla-conventions.md`/`art-direction.md` lack cross-ref addenda (CFont restore, group/desc, Tools tree, `SKYGFX PLUS` title). Plan ch 92/97 text still says "SkyGFX+ row 7" and 28-section-era counts (A11 flagged this); assembled `part-c-ch71-100.md` not edited by A20.
9. **Runtime verification** (all screens, receipts, screenshots, ImGui regression, slot-4 restore in-game, CFont restore in-game) is unrun — §6.
10. **`a1_golden` lives in temp** outside the repo (§4 #7).
11. **Water duplicate rows** (`waterParallaxEnable` P1/P2, `waterUnderwaterFog` P2/P3) show the same Config field from two registry rows (distinct rows, reachable once each; visual check pending).
12. **7,977-byte `skygfx.ini.pre-partc.bak`** and `configs\` backup rely on the orchestrator's pre-lane copy (ch 95); A20 did not create/alter them.
13. **ImGui ParityChoice/hex/Named-config text entry** stays overlay-only by policy (no native text widget; ch 84).

## 10. Rollback pointers (ch 95)

| What | Where |
|---|---|
| Pre-P0 baseline record (git status, file hashes, ASI 2,971,136 @ 15:15:56 UTC sha256 `da6009e4…071e`) | `docs/plans/native-menu-perfection-plan/baseline/baseline-2026-12-25.txt` |
| Uncommitted menu-family archive (17 files: `menu_*.cpp/.h`, presets, `debugmenu_ui.cpp`, `main_config.cpp`, `main_hooks.cpp`, `main_internal.h`, `build/skygfx.vcxproj`, `src/rw/gta.cpp`) | `docs/plans/native-menu-perfection-plan/baseline/menu-family-2026-12-25.tar.gz` |
| A1 golden harness + byte-exact pre-A1 snapshot (`before/`, `sha256.txt`, `golden_result.txt`, build logs) | `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\a1_golden\` (**outside repo**, §4 #7) |
| INI backup before Part C | `E:\games\gtasa_skygfx_plus\skygfx.ini.pre-partc.bak` (7,977 bytes, 16:16 UTC) |
| Per-lane rollback recipes | Each report's `## Rollback` section (§2), incl. file SHA-256 prefixes where recorded (A2, A3) |
| Full code rollback | Stop game; restore `menu-family-2026-12-25.tar.gz` over the repo (delete `src/core/menu_core.h/.cpp` and revert the `build/skygfx.vcxproj(.filters)` entries if going pre-A1), copy `skygfx.ini.pre-partc.bak` over `skygfx.ini`, rebuild `python tools/fast_build.py --fastest`, verify `stage2b installed` |
| ASI-only fallback | Last resort; any ASI restore must be followed by a clean rebuild from restored source (ch 95) |

## 11. Screenshots checklist (ch 92 item 1–9) — all UNVERIFIED

No screenshot was captured by any agent (game not launched in any lane). Orchestrator/MiMo must capture and
sign: screen 27 (row 7 `SKYGFX PLUS`, row 8 Back), ROOT, 8 category pages, one sample per wave (suggested
SMAA/SSAO, GTA IV/Tonemap, Vehicle/Advanced/Shields), each Tools sub-page (Presets list + details, Named
configs + confirm, Reset defaults list + confirm, Changed only, Info hub/INI Keys/All Settings, Diagnostics
hub/Noise), Row options, a press-twice armed state, a section `(OFF)` state, and pause-after-close (vanilla
Display Setup). Acceptance criteria are in §6 and `native-menu-art-direction.md` §7.

---

Fix type: docs | Duration: 2026-12-25 16:59:45–17:02:00 UTC | Files: docs/reports/native-menu-execution-report.md, docs/MASTER-TODO.md, docs/plans/next-lanes.md
