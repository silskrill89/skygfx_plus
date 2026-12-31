# SkyGFX+ Native Menu Perfection Plan — 100 Chapters

Date: 2026-12-25 (snapshot 2026-12-25 UTC)
Status: engineering + execution plan, docs only (no source touched, no build). Assembled master copy of Part A (ch 1–30), Part B (ch 31–70) and Part C (ch 71–100): 100 chapters, 20 agent lanes (A1–A20).

**Mission.** Make the SkyGFX+ settings surface inside GTA SA's own front-end "perfected": every option the ImGui overlay exposes is reachable, editable, visible and honest in native SA pages that feel like vanilla options screens ("feel at home", "vanilla-plus"), with one shared row model between ImGui and the native menu, every one of the 22 parity gaps closed (or explicitly deferred), and execution split into 20
receipted lanes (A1–A20) across five phases (P0–P4) with build/deploy gates, hardening, rollback and documented handoff. The ImGui overlay stays intact and byte-identical on its strings; native pages carry the polish, layout and human-verified acceptance.

**Sources** (baseline, not re-derived):
- Four research reports: `docs/reports/native-menu-history-map.md` (timeline, module map, duplication/ownership debt), `docs/reports/native-menu-feature-parity.md` (28 sections, 363 rows, 318 unique keys, 22 gaps), `docs/reports/native-menu-art-direction.md` (palette, fonts, row geometry, 12-slot geometry, avoid-list), `docs/reports/native-menu-vanilla-conventions.md` (DrawStandardMenus, input, switching, 32-row checklist).
- Conventions / polish / page-map / supporting reports: `docs/reports/native-menu-polish.md` (landed polish, hardening, sizes), `docs/reports/native-menu-page-map.md` (page tree, per-section rows, seam design), `docs/reports/native-settings-menu-plan.md` (slot-4 page swap, hooks, Stage 3, risks/tests), `docs/reports/menu-benchmark-research.md` (24 principles, mapping, anti-patterns), `docs/plans/remaster-movement-mantra.md` (roles, single-writer/lane rules).
- Source anchors cited throughout: `src/core/menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`, `menu_internal.h`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_sections.cpp`, `menu_presets.cpp`, `debugmenu_ui.cpp`, `build/skygfx.vcxproj`.

**How to use this plan**
- Chapter briefs must reference plan chapters by number (e.g. "see ch 16, 76, 94"); do not fork the contracts fixed in Part A (ch 9–19) — Part B (ch 31–70) and Part C (ch 71–100) consume them.
- One writer per file: single-writer lock on `menu_native.cpp`, `menu_internal.h`, `menu_native_bridge.cpp`, `menu_native.h`, `build/skygfx.vcxproj`; hand off with `git diff --stat`, file list, build exit code, ASI bytes/mtime, receipt grep, rollback point (ch 71, 29, 95).
- Quiet window: close the game before building; record `tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` output before and after deploy (ch 98).
- Build gate: `python tools/fast_build.py --fastest` (retry up to 3× on transient lock; never run `premake`, never delete ASI/INI to force a pass); pass requires fresh ASI bytes/mtime plus install receipt `[NativeMenu] stage2b installed .*sections=29` (ch 98).
- Hardening/leak pass is mandatory in every lane (ch 18, 94): no allocs in hooks/draw, SEH fences, null guards, bounded `snprintf` buffers, no writes in draw, no COM/texture ownership taken, no release of game sprites.
- Receipts verification: grep `skygfx_dbg.log` against the ch 92/93 checklist; bounded one-shot/throttled/change-only lines only — no per-frame/per-row flood; `file:line` evidence in every handoff.
- Verification is runtime, not static: ch 92 build gates + manual per-screen script, ch 97 DoD, screenshots signed by orchestrator + MiMo; static evidence alone never closes a risk (ch 96).
- Docs updates after landing (ch 91, 99): page map, history map, parity/polish addenda, per-agent reports, `docs/reports/native-menu-execution-report.md`, `MASTER-TODO.md`/`docs/plans/next-lanes.md`.

**Table of contents**

1. Mission, scope and non-goals
2. UX goals: the 14 user requirements R1–R14 + derived acceptance wording
3. Benchmark synthesis: 24 ranked principles (adopt list) + Fusion Fix/RTX Remix/SkyGfxDE grammar notes
4. Borrowed-pattern → SkyGFX+ mapping table + 15 anti-patterns to avoid
5. Vanilla SA art contract (colours, fonts, grid, sprites, helper footer, backdrop, sounds, no fade)
6. Current native menu architecture and its polish pass
7. Current parity baseline: the problem statement
8. History lessons to keep and safe-refactor consequences
9. Architecture target: single source of truth (shared menu core module(s))
10. Row-kind, gate and read-only contract
11. Value formatting and stepping contract
12. Shared onEdit shim contract
13. Page model, navigation and title contract
14. Visual contract v1.1: per-row drawing contract
15. Input contract
16. Persistence and config lifecycle contract
17. Engine safety contract
18. Hardening, leak, refcount, fault-cleanup checklist (every future lane)
19. Testing and receipts plan
20. Gap spec 1 — Presets page
21. Gap spec 2 — Per-row reset-to-default
22. Gap spec 3 — Search / changed-only
23. Gap spec 4 — Info pages: INI Keys reference and All Settings coverage
24. Gap spec 5 — Live diagnostics page
25. Gap spec 6 — Tooltips/notes/gate reasons in helper footer
26. Gaps 7–10: dimming, PresetChoice sync, Shields section, headers/desc/pills/hints
27. Gaps 11–16: confirm modal, named configs text entry, discrete steps/hex, ClampMenuRanges, stale rebuild, auto-save
28. Gaps 17–22: remaining parity gaps + complete 22-gap closure list
29. Refactor waves W0–W6 + dependency graph + file collision map
30. Risk register + rollback protocol + non-regression rules
31. Navigation & page-tree spec
32. Section — Overview (Main)
33. Section — PC Quality-of-Life (General)
34. Section — SMAA
35. Section — SSAO
36. Section — Depth of field (DOF)
37. Section — Bloom
38. Section — Motion blur
39. Section — God rays
40. Section — Sun shafts
41. Section — Height fog
42. Section — Tonemap
43. Section — Film grain
44. Section — Colour filter
45. Section — GTA IV
46. Section — Screen-space SSS
47. Section — Radiosity
48. Section — Pipe chain / SSR
49. Section — VCS trails
50. Section — Water
51. Section — Clouds
52. Section — Buildings
53. Section — Vehicle
54. Section — Vegetation
55. Section — Lighting
56. Section — Lighting & Sky
57. Section — Peds
58. Section — Shadows
59. Section — Advanced
60. Shields tab — native section design
61. Presets page (native preset browser)
62. Search / Changed-only page (native UX decision)
63. Info pages — INI Keys reference
64. Info pages — All Settings coverage + Effective summary
65. Diagnostics page (read-only live readouts)
66. Confirmation & unlock flows
67. Helper footer text catalogue
68. Input polish catalogue
69. Page staleness & rebuild triggers
70. Per-page visual acceptance script
71. Execution sequencing: 5 phases (P0 shared core, P1 native core adoption, P2 gap features, P3 per-section pages + Shields + presets/search/info, P4 polish + docs/verification); which chapters map to which phase; file-conflict/serialization rules (single writer for menu_native.cpp, menu_internal.h, menu_native_bridge.cpp, menu_native.h, build/skygfx.vcxproj; disjoint per-section row-table edits)
72. Agent A1 — Shared menu core extraction (new src/core/menu_core.h/.cpp: row kind enum, grey/gate, value format, step tables, defaults; ImGui+ native consume it; ImGui output byte-identical)
73. Agent A2 — Native adopts shared core (menu_native.cpp/bridge slim; delete duplicate enums/format/step code; keep behaviour)
74. Agent A3 — Navigation polish (category labels, breadcrumbs/titles, cursor memory, More/Back geometry per art-dir proposal, empty states)
75. Agent A4 — Presets page (native preset browser + apply + details + restart warning)
76. Agent A5 — Per-row & section reset (RowDefaultStr/Value, confirm modal, mode/locks)
77. Agent A6 — Search / Changed-only page
78. Agent A7 — Info pages (INI Keys, All Settings coverage, effective summary)
79. Agent A8 — Diagnostics page + noise preview strategy
80. Agent A9 — Tooltips/gate reasons/helper footer catalogue + dimming/hard-override visuals
81. Agent A10 — PresetChoice sync + MASK/noise ENUM shims + generic edit-shim parity
82. Agent A11 — Shields section fix + section-table coverage (new MenuSection + ImGui tab compatibility)
83. Agent A12 — Group headers, section descriptions, ON/OFF pills/hints, disabled styling
84. Agent A13 — Named custom configs & text entry policy (native name entry or overlay fallback) + hex/hotkey policy
85. Agent A14 — Input polish (repeat/debounce/acceleration/sounds/controller/ESC consistency)
86. Agent A15 — Page staleness/rebuild + slot-4 integrity guards (cache invalidation, switch screen leftovers, stale pointer checks)
87. Agent A16 — Art/vanilla-plus pass (title/rows/arrow/helper/backdrop, CFont restore, arrow gating for pages 4/27, polish against native-menu-art-direction.md)
88. Agent A17 — Per-section page wiring wave 1 (Main/General/SMAA/SSAO/DOF/Bloom/Motion blur/God rays/Sun shafts/Height fog)
89. Agent A18 — Per-section page wiring wave 2 (Tonemap/Film grain/Colour filter/GTA IV/SSS/Radiosity/Pipe chain/VCS trails/Water/Clouds)
90. Agent A19 — Per-section page wiring wave 3 (Buildings/Vehicle/Vegetation/Lighting/Lighting & Sky/Peds/Shadows/Advanced)
91. Agent A20 — Verification, receipts, docs & final report (build green, receipt grep checklist, screenshots checklist, docs updates, morning/user test script)
92. Test matrix: build gates, receipt verification list ([NativeMenu] extended receipts, page open/pop/set, cache invalidation, CFont restore), manual test script per screen (ADVANCED 27 → SkyGFX+ → ROOT → section → edit → persist → reopen; ESC paths; config slot switch; preset apply; pause menu)
93. Receipt schema: every new receipt line design (tag, fields, cap/throttle; no flood — bounded first-N + change/summary), one-shot vs throttled policy
94. Cross-cutting hardening checklist per lane (allocs, SEH, COM, device loss, bounded buffers, null guards, no writes in draw if avoidable)
95. Rollback & backup protocol (INI backup, slot-4 backup/restore invariants, feature flags if any default-off, preserve legacyFaithful & default behaviour)
96. Risk register & mitigations (slot-4 corruption, aScreens size, hook byte drift on other exe versions, cache staleness, double free of sprites, ImGui/native divergence, user test kills)
97. Definition of Done for the 100-chapter plan (all 20 agents landed, build green, deployed ASI bytes, every gap closed or explicitly deferred, no regression to ImGui, receipts present, screenshots verified by orchestrator)
98. Build/deploy gate procedure (tasklist check gta_sa.exe, fast_build --fastest, transient lock retries, E: free space >500MB, ASI stat/mtime, key string grep)
99. Documentation deliverables (plan parts, per-agent reports, MASTER-TODO/next-lanes fold, native-menu page map update, conventions/art-dir cross-refs)
100. Final user test script & handoff: exact steps to reproduce/verify in-game and what to look at, and what the user should report back.

# Part A — Chapters 1–30

Status: engineering plan, docs only (no source touched, no build). Snapshot: 2026-12-25 UTC.
Basis: `docs/reports/native-menu-history-map.md`, `native-menu-feature-parity.md`,
`native-menu-art-direction.md`, `native-menu-vanilla-conventions.md`, `native-menu-polish.md`,
`native-menu-page-map.md`, `native-settings-menu-plan.md`, `menu-benchmark-research.md`, plus
`src/core/menu_internal.h`, `menu_native.{h,cpp}`, `menu_native_bridge.cpp`.
Legend: `[V]` verified in named file:line; `[D]` design decision (listed in the open-decisions
table at the end of this part). Every chapter is executor-ready: Goal, Current state, Design,
Edge cases/failure behaviour, Acceptance tests + receipts, Hardening.

Part B (chapters 31–100) consumes the contracts fixed here; do not fork them.

---

## Chapter 1 — Mission, scope and non-goals

**Goal.** Make the SkyGFX+ settings surface inside GTA SA's own front-end "perfected": every
option the ImGui overlay exposes is reachable, editable, visible and honest in native SA pages
that feel like vanilla options screens ("feel at home", "vanilla-plus"). The ImGui overlay is the
legacy scaffold and MUST remain as the full-editor fallback. "Perfected" = the 14 user
requirements (ch. 2), 24 benchmark principles (ch. 3), zero of the 22 parity gaps open (ch. 28)
and all contracts in ch. 9–19 enforced.

**Current state.** Native menu is a 3-TU feature: `src/core/menu_native.cpp` (1,307 lines),
`menu_native_bridge.cpp` (208), `menu_native.h` (47); wired once from
`src/core/main_hooks.cpp:617-618` inside `InjectDelayedPatches`; ImGui family is five TUs sharing
`src/core/menu_internal.h:1-17` (`native-menu-history-map.md:11-18,54-100`). Whole menu family is
uncommitted/untracked (`git status --short`: `menu_*.cpp/h`, `presets_*.cpp/h` untracked;
`debugmenu_ui.cpp`, `presets.cpp`, `src/rw/gta.cpp` modified).

**Design.** Scope IN: the native SA page host (slot-4 page swap), shared row/preset/section model,
gap features 1–22, receipts, tests, docs. Scope OUT (non-goals): replacing ImGui; new GXT keys or
localization (English ASCII via `CFont`, `GXT` miss prints `GxtErrorString`,
`native-settings-menu-plan.md:22`); new screen indices (43-entry table is full,
`native-settings-menu-plan.md:20`); native text input v1 (overlay fallback, ch. 27); colour
pickers (none exist, `native-menu-page-map.md:481-482`); a native benchmark; shader/render
changes; new INI keys for menu plumbing (session-only state like `PresetChoice`).

**Edge cases / failure behaviour.** If hooks fail byte-verification the feature installs nothing,
logs one `stage2b FAILED` line and vanilla menus run untouched (`menu_native.cpp:1283-1305`).
Overlay must still open with the native menu absent or broken.

**Acceptance tests + receipts.** T1.1: `skygfx_dbg.log` contains exactly one
`[NativeMenu] stage2b installed hooks=3 advRow=1 ... sections=29` (29 after ch. 26 Shields) on a
clean boot. T1.2: with hooks verified-fail, Options → Display and pause menu behave
byte-identically to vanilla.

**Hardening.** No new TU may take ownership of ImGui init, WndProc, or any `Config` field type
definition; shared types move only under W0 (ch. 29).

---

## Chapter 2 — UX goals: the 14 user requirements R1–R14 + derived acceptance wording

**Goal.** Turn the recorded user requirements into testable acceptance lines.

**Current state.** R1–R14 and their sources are recorded in `native-menu-history-map.md:117-132`.
R14 ("like the rest of the program") is `[?]` not found verbatim in any doc; closest are R1/R2.

**Design / acceptance wording.**

| # | Requirement (source) | Derived acceptance wording (testable) |
|---|---|---|
| R1 | Game menu is home (`remaster-movement-mantra.md:30-32,70,204-207`) | From Options → Display → Advanced row 7 "SkyGFX+", Enter opens the native root page on screen 4; ImGui does not open. |
| R2 | Editable like a remaster; same INI keys, same `readIni`/`refreshIni` path, no second store (`:209`) | After a native edit, `skygfxN.ini` on disk holds the key with the new value and preserves comments; no other file is written. |
| R3 | Same access, not a curated subset (`:210`) | All 363 registry rows reachable natively (356/363 → 363/363 after Shields); 186 parsed-but-undocumented keys remain completion debt, not hidden. |
| R4 | Quality presets first (`:212`) | Root lists "Presets & Config" before categories; Presets page lists all 17 shipped names `III PS2 … Vanilla+QoL` (`presets_table.cpp:4-21`). |
| R5 | Every effect toggleable (`:213`) | Each `EF_*` section has a master toggle row inside its first page. |
| R6 | Vanilla-plus: `legacyFaithful` default OFF; overrides memory-only, never rewrites INI (`:214`; `legacy-faithful-plan.md:3-6`) | Toggling `legacyFaithful` changes nothing on disk until the user saves/edits; default remains 0. |
| R7 | GTA IV is a preset, not a mode (`iv-mode-rework-plan.md:8-16`) | Preset apply of `IV PC` / `IV Xbox 360` uses `ApplyPreset`, not mode state; `ivGradePreset` bucket rows still show `IV Full`/`IV Grade-only`/`IV Off`/`Custom`. |
| R8 | IV preset carries old mode side-effects via columns (`iv-mode-rework-plan.md:44`) | Apply → `detailMaps/stochastic/doglare/neoWaterDrops/envMapSize/envMapFarClipMult` reflect preset columns. |
| R9 | Preset names/order are the shipped set; Vanilla reachable (`presets_table.cpp:4-21`) | Presets page order equals `presetNames[]`; Vanilla and Vanilla+QoL are reachable without scrolling past 12 slots (pagination). |
| R10 | Recognised section names (`native-menu-page-map.md:54`) | 28+1 section labels equal `s_menuSections[].label` verbatim (no native rename). |
| R11 | IV grade buckets familiar (`menu_internal.h:100-115`) | `ivGradePreset` ENUM cycles the 4 names incl. `Custom`; mask edits flip to `Custom`. |
| R12 | Native pages feel vanilla (`native-menu-polish.md:10-30`) | Title, rows, values, arrow, helper footer, 12-slot geometry, Back placement match ch. 5/14 pixel constants; Display restored exactly on exit. |
| R13 | No `menu_inject`-style table corruption (`native-settings-menu-plan.md:20,280-281`) | Never write `0x8CE008` as pointer; only in-place item writes; backing up/restoring slot 4 (`0x8CE390`) leaves 0 bytes diff vs pre-open backup. |
| R14 | "Like the rest of the program" (quote unverified) | Treat as R1+R2+R6 combined; do not claim a verbatim quote (ch. 30 open decision D0). |

**Edge cases / failure behaviour.** R14 is "feeling not literal": acceptance = same InI store,
same vanilla UI idiom, same defaults.

**Receipts.** Each R maps to a T-row in ch. 19; native page pending test logs `[NativeMenu] R<n>=ok|fail`.

**Hardening.** Do not add INI keys to satisfy R6; overrides stay memory-only.

---

## Chapter 3 — Benchmark synthesis: 24 ranked principles (adopt list) + Fusion Fix/RTX Remix/SkyGfxDE grammar notes

**Goal.** Keep the principles to adopt and the grammar notes that constrain native design.

**Current state.** `menu-benchmark-research.md:142-167` ranks 24 principles; §2.3 records Fusion Fix
plugin-page grammar (`:77-81`); §2.2 RTX Remix (`:57-61`); §2.5 SkyGfxDE (`:123-127`).

**Design — adopt list (condensed, 18 of 24; the 6 dropped/deferred are noted).**
1 Native home, overlay full editor · 2 Quick page / curated root first · 3 Preset row leads, edit
flips to Custom · 4 Preset apply deliberate (press-twice) · 5 Every row has default+reset ·
6 Restart-required rows say so at the row and page · 8 Show effective state (overridden/inactive/
grey + reason) · 9 Selected row's description at the bottom · 10 Changed values marked ·
11 Scoped reset + Reset All, confirmed · 13 Save/Reload header actions · 15 Masters before
children; disabled children explain · 16 Search in overlay, Quick + category index natively ·
17 Fixed row grammar: short labels, right-aligned values, ON/OFF, enum name, `%.2f`/`%d` ·
19 Vanilla visuals and sounds, 12-slot cap respected · 21 Conflict banner with one-click fix
(root banner for `vanillaMode`/`legacyFaithful`/`gta5Mode`/pipeline-vs-pipes) · 20 Info/Diag
separate from controls · 24 Receipt callsheet per test.
Deferred/dropped: 7 deferred apply (empirically Expensive rows are restart-only anyway — see ch. 6),
12 diff-only/atomic writes (kept as rule but `saveConfigTo` owns write semantics, no rewrite),
14 key rebinding capture (overlay only, ch. 27), 18 PgUp/Home/End (vanilla nav has none; keep
Up/Down/wheel), 22 accessibility page (HUD colour table fixed in ch. 5; motion reduction group
flagged ch. 26), 23 INI invalid values default+log (already `readIniFile` behaviour;
`native-settings-menu-plan.md:166`), and "A/B look toggle" (no new hotkey key in v1; overlay has
it).

**Grammar notes.** Fusion Fix: `Options > Advanced > SkyGFX+` plugin page; Preset row with
press-twice apply (`Vanilla/Recommended/Enhanced` analogue = Presets page + Quick S0); Restore
defaults per page; selected setting description bottom; Back returns to originating row; page
notice "applies at next start". RTX Remix: layered/blocked reporting → `RowHardOverride`/
`RowInactiveReason`; writer marks changed "(overridden)" → `*` value suffix; reset per page + all
with confirmation. SkyGfxDE: header Save/Reload + conflict banner; Info/Diag separate tab;
typed-value fallback for out-of-range numbers (overlay); Ctrl+Shift chord defaults (not native).

**Edge cases / failure behaviour.** Any borrowed pattern that needs a modal window, text field or
free animation is NOT adopted natively (ch. 5 art contract bars modals/fades).

**Acceptance + receipts.** Ch. 29 waves map every adopted principle to a chapter; a principle
without a chapter is a plan defect (`[NativeMenu] plan=principles-ok adopt=18`).

**Hardening.** Never fake a hover/tooltip; only footer text the game draws.

---

## Chapter 4 — Borrowed-pattern → SkyGFX+ mapping table + 15 anti-patterns to avoid

**Goal.** Fix the pattern→surface mapping and the anti-pattern ban list.

**Current state.** `menu-benchmark-research.md:169-217` (mapping `:171-197`, anti-patterns
`:199-216`).

**Design — mapping (bind to Part A chapters).**

| Pattern | Source | Native surface (This plan) |
|---|---|---|
| Persistent preset/dropdown + explicit Custom | ReShade/Cyberpunk/SleekConfig | Root `Presets & Config` → ch. 20; Quick S0 Preset |
| Press-twice preset apply | Fusion Fix | ch. 20 arm/disarm state, 1.5 s window (`kConfirmArmMs=1500`) |
| Quick settings (20 keys) | Progressive disclosure | Root "Quick (20 key settings)" → `P:QUICK`/`P:QUICK2` |
| Master toggle before params | Community Shaders | Section page first row master (`EffectSwitchOn`) |
| Per-row default + reset | SkyUI `OnOptionDefault` | ch. 21 reset page + arm-confirm |
| Per-page Restore Defaults + Reset All | RTX Remix/sa_modern | ch. 21 section reset page; root "Reset all..." |
| "(overridden)" / changed marker | RTX Remix | value suffix `*` when `RowIsChanged` (ch. 11) |
| Restart badge + page notice | Fusion Fix | label `(restart)` + footer note (ch. 25) |
| Conflict banner + one-click fix | SkyGfxDE | root note row when pipeline/pipes disagree (ch. 25) |
| Save / Reload header | SkyGfxDE/ReShade | root `P:CONFIG` page: Save INI / Reload INI / Apply to engine (ch. 27) |
| Selected-row description footer | Fusion Fix/SkyUI | left footer note line + helper footer (ch. 25) |
| Back returns to originating row | Fusion Fix | `PageState::parentItem` (`menu_native.cpp:181,1122-1124`) |
| Info vs controls separation | SkyGfxDE | `P:INFO*` / `P:DIAG` read-only pages (ch. 23/24) |
| Typed value beyond range | SkyGfxDE | Accept on numeric → overlay precise edit (existing, `menu_native.cpp:1042-1044`) |
| Search across all rows | ReShade/CS | Overlay only + changed-only/filters page (ch. 22) |
| Diff-only/comment-preserving persistence | RTX Remix/sa_modern | `IniPathForSlot`+`saveConfigTo`+`MenuWriteMissingIniKeys` (ch. 16) |
| Per-plugin settings page | Fusion Fix | Adv row 7 → root category index (existing) |

**15 anti-patterns (banned in every wave):** 1 raw INI-tree UI; 2 overlay-only settings; 3 silent
restart changes; 4 live rebuild in drag; 5 preset apply without confirm; 6 reset without
confirm / Reset All reaching hidden tables; 7 duplicate rows with divergent state; 8 hidden
disabled rows; 9 colour-only state; 10 truncated labels/values or mixed formats; 11 unverified
tooltips; 12 fake native text input/search; 13 a second settings store; 14 unbounded confirm
timers/stacked modals; 15 developer diagnostics inside the player flow.

**Edge cases / failure behaviour.** If a row is both changed and overridden, suffix order:
`value* ` (changed) then disabled colour (override); footer carries the reason.

**Acceptance + receipts.** Grep gate in W6: no `saveConfig(` call in native TUs, no `GxtErrorString`
path, no new sprite ids; receipt `[NativeMenu] plan=antipatterns-clean`.

**Hardening.** Anti-patterns 7/13 are enforced by the single-source-of-truth core (ch. 9).

---

## Chapter 5 — Vanilla SA art contract (colours, fonts, grid, sprites, helper footer, backdrop, sounds, no fade)

**Goal.** Freeze the exact vanilla values every native surface must use; no new art.

**Current state.** `native-menu-art-direction.md:56-144` and `native-menu-vanilla-conventions.md:66-103`;
implemented in `menu_native.cpp:18-94,136-153,652-812`.

**Design — exact constants (`src/core/menu_core.h`, namespace-free `k*` consts).**

| Item | Value | Source |
|---|---|---|
| Colours | title/selected `(172,203,241,255)`; normal `(74,90,107,255)`; disabled `(14,30,47,255)`; black/drop/bg `(0,0,0,255)`; white arrow/helper `(255,255,255,255)`; shadow `(0,0,0,200)`; error `(200,50,50,255)` | `art-direction.md:73-85`; `menu_native.cpp:89-94` |
| Backdrop | sprite 18 (`back7`), rect `{w−StretchX(256),0,w,StretchY(256)}`, screen 4 & 27 auto via `DrawBackground`; black frame `DrawRect({−5,−5,w+5,h+5},(0,0,0,255))`; never touch `m_BackgroundSprite` | `art-direction.md:16-33,129-130` |
| Title | FONT_GOTHIC(0), scale 1.3/2.1, edge 1, LEFT(1), `(StretchX(40), StretchY(28))`, drop black; literal `"SKYGFX+"` | `art-direction.md:60,104,131` |
| Row label | FONT_MENU(2), 0.7/1.0, edge 2, LEFT, X=57, Y=100+30·i, drop black; colour selected iff `i==item && m_bMapLoaded(+0x78)` | `art-direction.md:62,106,132-134` |
| Right column | FONT_MENU, edge 1, RIGHT(2), 0.7/1.0, `x=StretchX(600)` (≡ `w−40w/640`), inherits row colour; disabled `(14,30,47)` | `art-direction.md:64,135`; `conventions.md:81` |
| Selection arrow | sprite 0 (`self+0xF8`), white, xOff = x−40 (LEFT), x+40 (RIGHT), x−40−`GetStringWidth(text,1,0)*0.5` (CENTER), int-truncated; rect `{xOff, y−StretchX(5), xOff+StretchX(32), y+StretchX(47)}` (memory layout left,top,right,bottom); gated `+0x78`, not screens 5/2/13/14/18 | `art-direction.md:66,136`; `menu_native.cpp:677-710` |
| Nav rows | More `(320,400,action 5)`, Back `(320,430,action 2)`, type 11, centered, no right column, helper `FEH_JMP`/`FEH_BPO` | `art-direction.md:110,115-121,137` |
| Helper footer | `DisplayHelperText(self,NULL)` `0x57E240`; FONT_MENU 0.4/0.6, RIGHT, edge 0, `(255,255,255,alpha)`, x=`StretchX(610)`, y=`H−StretchY(10)`; fade ±: −2 alpha per >10 ms tick from 300, `<1` reset; FET_APP never fades | `art-direction.md:69,138-140` |
| Base CFont state | `SetBackground(false,false)`, `SetProportional(true)`, `SetOrientation(LEFT)`, `SetWrapx(w−10)`, `SetRightJustifyWrap(10.0)`, `SetCentreSize(w)` before page draw | `conventions.md:84,14`; `menu_native.cpp:652-664` |
| Sounds | `ReportFrontendAudioEvent 0x506EA0`: START 0, SELECT 1, BACK 2, HIGHLIGHT 3, ERROR 4, NOISE_TEST 5; vanilla `UserInput` emits HIGHLIGHT/SELECT/BACK for our action types; extra calls only for custom confirm/error | `art-direction.md:39,142`; `conventions.md:55` |
| Animation | none: no fade/slide/blink/toolbars; selection instant (colour+arrow); last row centered Back so nothing sits in footer band (y>427, x>520) | `art-direction.md:93,121,123` |
| Sliders | DisplaySlider 16 bars only if ever used; default: none on pages | `art-direction.md:65,108` |

**Edge cases / failure behaviour.** `+` glyph in FONT_GOTHIC unverified (`art-direction.md:104,149`);
fallback title `"SKYGFX PLUS"` behind a single const flip after runtime check. Value column wider
than 280 px: truncate with `...` before drawing (no per-row clip available).

**Acceptance + receipts.** T5.1 screenshot of root page vs vanilla Display: title blue, row
normal colour, right value aligned at 600, centered Back, helper text bottom-right.
T5.2 arrow visible on selected row only when map loaded; hidden on screens 5/2/13/14/18.

**Hardening.** Never call `SetColor` in right-column path except disabled colour; never add
sprites/fonts; keep all colours in `menu_core.h`.

---

## Chapter 6 — Current native menu architecture and its polish pass

**Goal.** Record the existing mechanism and polish deltas so refactors preserve them.

**Current state.**
- Install: `NativeMenu_Install()` `menu_native.cpp:1279-1307`, invoked `main_hooks.cpp:617-618`;
  precheck `AdvancedScreenLooksSane` `:1220-1232` (title `FEH_DIS`, items 0..7 non-zero, 8..11
  zero, item7 action BACK); one-shot receipt `s_installReceiptDone` `:1282`.
- Hooks (byte-verified, trampolines): draw call-site `0x57BA58` `E8 43 DA FF FF` → `0x5794A0`
  (`:1188-1202`); `ProcessMenuOptions` `0x576FE0` 5-byte `8B 44 24 0C 53`, `ret 0xc`
  (`:1154-1169,1204-1210`); `SwitchToNewScreen` `0x573680` 9-byte `56 8B F1 8A 86 5D 01 00 00`,
  `ret 4` (`:1171-1186,1212-1218`).
- Adv row injection: `ApplyAdvancedRowEdit` `:1245-1275` (inserts `SkyGFX+` action 5/TI_ENTER/
  empty name/target 4/centered at `(320,360)`, moves Back to `(320,390,center)`; backups
  `s_advBackup7/8` `:165-167`).
- Page model: `PageType` `:175`, `PageState` `:176-182` (`type,cat,section,rowOffset,parentItem`),
  stack `:183-184` (16), `ItemKind` `:186-194`, `PageItem` `:195-203`, `g_items[12]` `:205`;
  category index arrays `kCat_*`/`kCats` `:305-322` (7 categories, positional against
  `s_menuSections`); row resolve by index+key guard `ResolvePageRow` `:350-361`;
  `BuildCurrentPageItems` `:372-448` (10 content + `More >` + Back, else 11 + Back).
- Edits: `FormatRowValue` `:451-485`, `AppendReadOnlyMarker` `:487-493`, step tables `:495-545`,
  `PersistConfigAndExtras` `:547-555`, `ApplySettingEdit` `:557-649` (write → `FinishRowEdit(row,1)`
  → catch SEH `resetValues()` → persist → throttled `[NativeMenu] set`).
- Drawing: `MenuBaseFontSetup` `:652-664`, `DrawMenuTitle` `:666-675`, `DrawSelectionArrow`
  `:677-710`, `DrawMenuRow` `:715-750`, `NativeMenu_DrawPage` `:761-812` (ends with
  `DisplayHelperText(self,NULL)`), `NativeMenu_DrawAdvRow` `:814-824`.
- Transitions: `MenuSwitchSideEffects` `:827-833`, `OpenNativeRoot` `:835-858`,
  `ClosePageToAdvanced` `:860-878`, `BuildScreenFromItems` `:880-922` (slot 4 backup 0xE2 bytes
  via `SaveSlot4Backup/RestoreSlot4Backup` `:258-273`), `RebuildPage` `:924-935`,
  `HandleAcceptOnItem` `:938-1000`, `NativeMenu_HandleProcessMenuOptions` `:1002-1070`.
- Engine caches: `InvalidateMenuOptionCache` `:248-256` (`0x8CDFF0=-1`, `0xBA8269=0`).

**Polish pass (native-menu-polish.md:10-30,77-90):** vanilla font setup/title/rows/arrow/right
column, ON/OFF + enum-name values, `DisplayHelperText`, option-count cache invalidation, switch
side effects, 200 ms L/R debounce, `parentItem` cursor restore, action 5/2 for nav/Back, drove
`menu_native.cpp` 1,096→1,307, bridge 66→208, header 32→47. Build was green (2,971,136 bytes);
no runtime test was performed (`polish.md:92-105`) → all runtime items still T2.

**Edge cases / failure behaviour.** Adv table not sane → install fails cleanly (no hooks).
Registry rebuild during page → rows resolve to `?`, edits consumed. Draw SEH → returns without
drawing page (vanilla rows already replaced).

**Acceptance tests + receipts.** T6.1 clean boot log: `[NativeMenu] stage2b installed hooks=3
advRow=1 ... screen=27 item=7 action=5 sections=28`; T6.2 Adv row visible; T6.3 Back restores
Display 0xE2 bytes (compare backup via a debug `[NativeMenu] slot4 restore diff=0` receipt added
in ch. 17). T6.4 polish page renders 12 rows max, More at 400, Back at 430.

**Hardening.** Keep hook order/exclusions (proc/switch hooks only installed if draw hook ok,
`:1290-1293`); on partial failure `RestoreAdvancedTable()` `:1234-1243`.

---

## Chapter 7 — Current parity baseline: the problem statement

**Goal.** State the measurable baseline the plan closes.

**Current state (native-menu-feature-parity.md:9-14,330-345; page-map.md:54-59,496-506).**
- 28 sections (2 `MC_GENERAL`, 26 `MC_GRAPHICS`, `s_menuSections[]` `menu_sections.cpp:75-177`);
  363 setting rows, 318 unique INI keys; 40 duplicated keys across 85 rows; 5 mask rows (+2
  reserved none); 27 grey/read-only rows; 336 live rows.
- Native reach: 356/363 = 98.1%; editable 329/363 = 90.6%; **7 `Shields` rows unreachable**
  (`menu_settings.cpp:436-464`; no `"Shields"` section; native filters `tab == section.id`,
  `menu_native.cpp:342-348,420-425`). 27 read-only rows reachable but rendered as `value [RO]`
  and opening overlay on Accept.
- 22 feature gaps (ch. 20–28), top 10: presets, per-row reset, search/changed-only, INI Keys/
  coverage, live diagnostics, tooltips/notes/gates, hard-override/inactive dimming, PresetChoice
  sync, Shields, headers/desc/pills.
- Mismatch anchors: dual `RowKind`/`NativeRowEditKind` (`menu_internal.h:37-50`,
  `menu_native.h:9-18`); duplicated grey/format/step logic (`menu_native_bridge.cpp:33-36`,
  `menu_native.cpp:451-545` vs `menu_rows.cpp:405-413`, `menu_settings.cpp:2256`); positional
  category map (`menu_native.cpp:305-322`); `RK_MASK` hard-wired to `IvGradeMaskSet`
  (`menu_native_bridge.cpp:133`); auto-save every edit (`menu_native.cpp:640`) vs ImGui explicit
  Save; `ClampMenuRanges` not called (`menu_native.cpp` vs `debugmenu_ui.cpp:1069-1071`).

**Design.** Target = 363/363 reachable, 336/336 live editable (read-only kinds stay read-only
but explain themselves, hard-overridden rows dim/block like ImGui), 0 open gaps, 0 duplicated
semantics. Counts are asserted by a receipts audit (`[NativeMenu] coverage sections=29 rows=363
reachable=363 editable=336`).

**Edge cases / failure behaviour.** Any new row added to `menu_settings.cpp` must become visible
natively without code edits (registry-driven build); otherwise the baseline regresses.

**Acceptance + receipts.** T7.1 audit line equals above once ch. 26 lands; T7.2 Shields 7 rows
editable; T7.3 each of the 22 gaps has a T-row in ch. 19 matrix.

**Hardening.** Never "fix" gaps by deleting rows; duplicates stay, dedupe only in coverage view.

---

## Chapter 8 — History lessons to keep and safe-refactor consequences

**Goal.** Carry the recorded failure/pivot lessons into rules.

**Current state.** `native-menu-history-map.md:22-50` timeline, `:215-245` risks;
`native-settings-menu-plan.md:233-290` deleted `menu_inject.cpp` postmortem; `native-menu-polish.md:32-55`.

**Design — rules derived.**
1. `menu_inject` (2026-08-27, deleted Q56): wrote a pointer to `0x8CE008` (array header),
   copied 44 entries from a 43-entry table, used wrong CFont/state addresses, cast `RwBool` to
   `bool*`, static pointers broken by `setConfig`, `saveConfig()` instead of slot path, GXT-miss
   labels, no hooks wired. Rule: in-place writes only, verified VAs only, typed accessors,
   live-config resolution, slot persist, own label drawing, both draw+input hooks.
2. Split (2026-12-23/24): monolith → role TUs; the ImGui family has no git baseline (untracked
   or modified). Rule: W0 must snapshot/commit before touching any shared file (ch. 30).
3. IV preset rework (2026-12-24): `ivMode` → `ivGradeEnable`, `IVMode_ApplyDefaults` deleted,
   preset columns extended, `smaaEnable=-1` sentinel; preset tables are user-visible contract.
   Rule: never edit `presetConfigs[]`/`presetNames[]`/`kKeyDefaults` to fit menu features.
4. Menu split cleanup left dead shims (`IK_SAVE` action 103, local mirrors) which polish
   deleted; do not reintroduce local struct copies (`polish.md:34-49`).
5. Native stages: Stage 1 pause row was removed for Stage 2 ADV row (`history-map.md:44-46`);
   do not add pause-menu rows back.
6. Unverified runtime: arrow, helper text, cache invalidation, sounds, `m_bStartEntry=3` quirk,
   `ItemSliderMove` alias (`conventions.md:105-111`) remain T2 → first W2/W5 lane must capture
   screenshots + log lines, not assume.

**Edge cases / failure behaviour.** If an owning lane discovers a shared type move forces
ImGui behaviour change → stop, move to W0 with golden check (ch. 29), never bundle.

**Acceptance + receipts.** T8.1 pre-W0 `git rev-parse HEAD` + `sha256sum` snapshot of the
untracked/modified menu family recorded in the lane report; T8.2 post-W0 ImGui overlay opens and
defaults audit log identical.

**Hardening.** Keep `// menu_inject_init();` comments only as history (stale-bit cleanup is
optional in W0, non-functional).

---

## Chapter 9 — Architecture target: single source of truth (shared menu core module(s))

**Goal.** One model/format/step/default/gate/persist implementation consumed by both ImGui and
native; ownership table with no duplicated semantics.

**Current state.** Shared types + flat extern list in `menu_internal.h:36-161,178-360` (includes
`imgui.h`, so native cannot include it); native mirrors erased by polish but semantic logic
still split (ch. 7 anchors).

**Design — new files.**
- `src/core/menu_core.h` (ImGui-free; includes `skygfx.h` + `<string.h>` only; no `<string>`/
  `<vector>` in public surface): owns canonical model types moved from `menu_internal.h`:
  `enum RowKind` (`menu_internal.h:37-50`, unchanged values), `struct SettingRow` (:51-66,
  unchanged layout), `PresetChoice` (:81-88), `ReflectionField` (:90-98), `IvGradeMaskBit`
  (:121-130), `MenuCategory`/`MenuSection` (:149-161), `enum RowGate` bits (24 bits),
  `enum MenuRowEditKind { MERK_READ_ONLY, MERK_BOOL, MERK_BOOL8, MERK_INT, MERK_FLOAT, MERK_ENUM,
  MERK_MASK, MERK_NOISEQ, MERK_COUNT }`, `enum RowGreyReason { RGR_NONE=0, RGR_NULL_PTR,
  RGR_STATIC_KIND, RGR_NO_ACCESSOR, RGR_HARD_OVERRIDE }`, `enum RowInactiveKind` passthrough,
  `struct MenuStep { float step; unsigned char hex; unsigned char decimals; }`, step-table
  statics, `k*` art/input constants from ch. 5/15, and C-linkage prototypes:
  `Menu_RowEditKind(const SettingRow&)`, `Menu_RowGreyReason(const SettingRow&)`,
  `bool Menu_RowIsChanged(const SettingRow&)`, `void Menu_FormatValue(const SettingRow&, char*,
  int)` (canonical display: ON/OFF, enum name, `%d`, hex `0x%X`, `%.2f`/`%.3f`),
  `void Menu_FormatDefault(const SettingRow&, float, char*, int)`,
  `MenuStep Menu_StepForRow(const SettingRow&)`, `bool Menu_RowNeedsRestart(const char*)`,
  `bool Menu_RowIsHexKey(const char*)`, `const KeyDefault* Menu_KeyDefaults(int* count)`,
  `bool Menu_DefaultValue(const SettingRow&, float*)`, `void Menu_PersistCurrentSlot()`,
  `void Menu_ResetSection(int sectionIndex)`, `bool Menu_RowResetFull(const SettingRow&)`.
- `src/core/menu_core.cpp`: moves the bodies of `RowIsGrey`, `RowDefaultValue`, `RowDefaultStr`,
  `RowValueStr`, `RowHardOverride`, `RowInactiveReason`, `RowWarnReason`, `ResetRowToDefault`,
  `KeyDefaults` table, `Spec`/step tables, restart-key list (`menu_rows.cpp:268-283`), hex-key
  list (`keySwitch`,`keyReload`) from `menu_settings.cpp`/`menu_rows.cpp`; adds
  `Menu_PersistCurrentSlot()` wrapping `IniPathForSlot(currentConfig,..)+saveConfigTo(..)+
  MenuWriteMissingIniKeys(..)` (`menu_native.cpp:547-555`, `debugmenu_ui.cpp:1153-1154`),
  `IniPathForSlot` moved to `main_config.cpp` and declared in `main_internal.h`
  (`history-map.md:175-178`).
- `src/core/menu_actions.h/.cpp`: side-effect shims shared by both: `MenuApplyPresetConfirmed
  (int preset)`, `MenuReloadIni()`, `MenuApplyToEngine()`, `MenuResetRow(const SettingRow&)`,
  `MenuResetSection(int)`, `MenuCheckConflicts(char*, int)`, `MenuPlaySound(int)` (0x506EA0),
  custom-config helpers (`MenuSaveNamedConfig`, `MenuLoadNamedConfig` over existing
  `debugmenu_ui.cpp:749-784,1258-1313` helpers).
- `menu_internal.h` keeps ImGui family externs only and includes `menu_core.h`;
  `menu_native.cpp` includes only `menu_native.h`; `menu_native_bridge.cpp` includes
  `menu_core.h` + `menu_internal.h` (still the only TU that touches ImGui-family headers for
  native) and forwards to `menu_core`/`menu_actions`.
- `menu_native.h`: `NativeRowEditKind` becomes `typedef MenuRowEditKind NativeRowEditKind;` (or
  delete; ch. 9 decision: keep alias so bridge callers compile unchanged) plus new bridge calls
  listed per chapter.

**Ownership table (one owner per concern).**

| Concern | Owner file | Consumers |
|---|---|---|
| `SettingRow` table & macros | `menu_settings.cpp` | ImGui rows, bridge, core |
| Sections registry `s_menuSections` | `menu_sections.cpp` | ImGui nav, bridge, core |
| Preset definitions (`presetConfigs`, names, vanilla baseline) | `presets_table.cpp`, `presets_vanilla.cpp`, `presets.cpp` | actions, pages |
| `PresetChoice` sync + row onEdit shims | `menu_presets.cpp` | both (via core/actions/bridge) |
| Row kind/grey/format/steps/defaults/restart/hex/persist | **`menu_core.*`** | both |
| Side-effect actions (preset, reset, reload, sound, configs) | **`menu_actions.*`** | both |
| INI I/O, clamps, slot path | `main_config.cpp` (+`main_internal.h` decls) | core/actions |
| ImGui host/draw | `debugmenu_ui.cpp`, `menu_rows.cpp` | overlay |
| Native page UI/draw/input/hooks | `menu_native.cpp` | player menu |
| C bridge (layout firewall) | `menu_native_bridge.cpp` | native |

**Edge cases / failure behaviour.** `Menu_*` functions must tolerate NULL row/ptr/out and must
never throw; `Menu_PersistCurrentSlot` returns early if `IniPathForSlot` yields empty path
(`menu_native.cpp:552`). Core must not call ImGui. If an ImGui-only helper (e.g.
`DrawEffectiveSummary`) stays ImGui-coupled, the pure string builder moves to `menu_core` and
ImGui wraps it.

**Acceptance tests + receipts.** T9.1 `grep -n "imgui" src/core/menu_core.h src/core/menu_core.cpp
src/core/menu_actions.*` → none. T9.2 W0 ImGui diff: `RowValueStr` output identical for 363
rows (dump via `[Menu] value-dump` debug line in W0 test build only, not shipped). T9.3 native
build shows zero local `KeyStep`/`FormatRowValue` duplication.

**Hardening.** No allocation in core hot paths; format functions use caller buffers only; step
tables POD static; new row kinds default to `MERK_READ_ONLY` in `Menu_RowEditKind` (never silent
edit).

---

## Chapter 10 — Row-kind, gate and read-only contract

**Goal.** One enum, explicit grey reasons, hard-override dimming, restart flags, warn reasons
shown in footer.

**Current state.** `RowKind` 12 kinds (`menu_internal.h:37-50`); `RowGate` 24 bits
(`menu_settings.cpp:13-39`, key lists `RowGatesFor` `:54-190`); `RowIsGrey` (`menu_settings.cpp:2243-2247`);
`RowHardOverride` (`:1816`; only `colorFilter` under PBR→Modern per parity `:78-79`);
`RowInactiveReason` (`:1841-1916`, 24 gate classes); `RowWarnReason` (`:1923-1927`, always NULL
today); `RowNeedsRestart` (13 keys `menu_rows.cpp:268-283`; `legacyFaithful` and
`shadowContractEnable`/`shadowMode Off` flagged in `native-settings-menu-plan.md:670-678`
but not in the list); `RowModeOwned` stubbed false (`debugmenu_ui.cpp:1868-1877`); bridge
computes `NREK_READ_ONLY` from `RowIsGrey`+`ptr` (`menu_native_bridge.cpp:30-47`).

**Design.**
```c
// menu_core.h (canonical; RowKind values unchanged)
enum MenuRowEditKind { MERK_READ_ONLY=0, MERK_BOOL, MERK_BOOL8, MERK_INT, MERK_FLOAT,
                       MERK_ENUM, MERK_MASK, MERK_NOISEQ, MERK_COUNT };
enum RowGreyReason : unsigned char { RGR_NONE=0, RGR_STATIC_KIND, RGR_NULL_PTR,
                       RGR_NO_ACCESSOR, RGR_HARD_OVERRIDE };
enum RowRestartReason : unsigned char { RRR_NONE=0, RRR_VALUE_RESTART, RRR_STARTUP_LATCH };
```
- `Menu_RowEditKind`: `RowIsGrey` or (`ptr==NULL && kind!=RK_NOISEQ`) → `MERK_READ_ONLY`;
  switch over all 12 kinds (default `MERK_READ_ONLY`).
- Grey semantics: `RK_STATIC/STATICB/STATICF/NONE/INIINT` are grey (read-only) with
  `RGR_STATIC_KIND`; NULL ptr live kinds → `RGR_NULL_PTR`; `RK_NOISEQ` always live via accessors.
- Hard override: `Menu_RowHardOverride(row, effBuf, n, &why)` delegates to `RowHardOverride`;
  native behaviour mirrors ImGui: control disabled, row still selectable, value drawn disabled
  colour with `*`? no — value shows `eff` in `(14,30,47)`, footer left note `why`; edits consumed
  without write; Accept routes to overlay (same as read-only, so power users can still reach it).
- Inactive (`RowInactiveReason != NULL`): row stays editable (ImGui rule `menu_rows.cpp:427-430`),
  label drawn normal, value normal but footer note shows reason (ch. 25); no dim on label.
- Restart: extend shared list with `legacyFaithful`, `shadowContractEnable`, `shadowMode` (only
  when value becomes Off — implement as `Menu_RowNeedsRestart` returning restart for the key and
  a `RRR_STARTUP_LATCH` for startup-latched keys) and keep the 13 existing keys. Native: label
  suffix `" (restart)"` fitted by truncation (label budget 28 chars before suffix), footer note
  "Applies at next start", page-level notice if any row on the page is restart.
- `RowWarnReason` non-NULL → footer note in warning position (same note slot, prefix "! ").
- `RowModeOwned` stays false until ModeManager ships; native treats owned rows as normal.

**Edge cases / failure behaviour.** Unknown/new `RowKind` added later → `MERK_READ_ONLY` +
`RGR_NO_ACCESSOR`, logged once at W6 coverage audit; never editable by default. Hard-overridden
row Accept opens overlay only if `config` non-NULL (`menu_native.cpp:1027-1028`). Grey rows with
a default (e.g. STATICF saved values) do not offer reset.

**Acceptance + receipts.** T10.1 `colorFilter` under PBR→Modern: natively dimmed value, edit
swallowed, footer shows `why`; T10.2 `legacyFaithful` shows `(restart)` and footer note;
T10.3 all 5 mask rows map to `MERK_MASK`; unknown kind test compiles via `MERK_READ_ONLY`.
Receipt: `[NativeMenu] gate key=colorFilter kind=RO reason=hard_override` (first time per key,
throttled tag `NativeMenu.gate`).

**Hardening.** `Menu_RowEditKind` table-driven, no per-TU switches; hard-override check inside
`ApplySettingEdit` guard too (defence in depth: bridge `MenuActions_RowCanEdit`).

---

## Chapter 11 — Value formatting and stepping contract

**Goal.** One formatter + one step table + quantisation rules; remove native/ImGui format drift.

**Current state.** `RowValueStr` (`menu_settings.cpp:2256`) returns `"1"/"0"` and
`"Name (v)"`; native post-processes in `FormatRowValue` (`menu_native.cpp:451-485`): BOOL/BOOL8/
MASK→`ON/OFF`, ENUM→`NativeBridge_RowEnumName` only with `RowValueStr` fallback, rest via
`RowValueStr`. Steps: `kFloatKeySteps` 4 keys / `kIntKeySteps` 10 keys + `FloatStepForRow`/
`IntStepForRow` range heuristics (`:495-545`); float quantisation `floorf(nv/step+0.5f)*step`
(`:612`); ENUM wrap incl. Custom (`:573-585`); NOISEQ cycles 0..3 (`:619-627`); clamp lo/hi
(`:592-596,607-611`). Known coarseness: `vehPBRLayers` 0..255, `keySwitch`/`keyReload` 0..512
get step 5 (parity gaps 15/16). Hex keys are written `0x%X` by `MenuWriteMissingIniKeys`
(`menu_sections.cpp:639-643`) but displayed decimal.

**Design.**
- `Menu_FormatValue(const SettingRow&, char* buf, int n)`: BOOL/BOOL8/MASK → `"ON"`/`"OFF"`;
  ENUM → `EnumNameAt(names, v-base)` else `RowValueStr`; INT → `Menu_RowIsHexKey(key)` ?
  `snprintf(buf,n,"0x%X",v)` : `"%d"`; FLOAT → per-key decimals (`2` default, `3` for
  `heightFogDensity` and range ≤0.1 keys, derived from step: decimals = step>=0.01?2:(step>=0.001?3:4));
  NOISEQ → `s_noise[q]` (existing `NativeBridge_MenuGetNoiseQuality`); static kinds → `RowValueStr`.
  Append `*` when `Menu_RowIsChanged(row)` (ch. 4). ImGui keeps its own visual chrome but uses
  this string for BOOL/ENUM display parity where it already expects `RowValueStr` (W0 must keep
  ImGui output unchanged: the adapters choose which formatter to call; `Menu_FormatValue` is the
  canonical one native uses and W1 switches ImGui `RowValueStr` callers only if output matches —
  otherwise keep `RowValueStr` as ImGui adapter over the same primitives).
- `MenuStep` table (float): `heightFogDensity 0.0005`, `godRaysExposure 0.001`,
  `ssaoDepthThreshold 0.001`, `tonemapBlackLift 0.005`, plus derived default by range:
  ≤0.1→0.001, ≤1→0.01, ≤5→0.05, ≤20→0.1, else 1.0.
- `MenuStep` table (int): `envMapSize 128` (power-of-two snap via `EnvMapSizeRowEdit`),
  `reflectionMsaaLevel 2`, `fireFxMaxPuffs 16`, `heightFogStartHeight 5`, `blurLeft/Top/Right/Bottom 10`,
  `trailsLimit 5`, `trailsIntensity 5`, `fireFxMaxPuffs 16`, `vehPBRLayers 1`, `keySwitch 1`,
  `keyReload 1`, `transparentLockon 1`, `pedCullMode 1`, `diagLevel 1`; default: range≤200→1,
  else 5 (unchanged for unknown keys).
- Quantisation: `nv = v + dir*step; clamp(lo,hi); q = lo + floorf((nv-lo)/step + 0.5f)*step;
  clamp(lo,hi)` — grid anchored at `lo` (fixes absolute-grid drift); guard `step > 1e-7f`,
  guard `hi<lo` swap, NaN guard (`!(nv==nv)` → keep `v`).
- BOOL/BOOL8/MASK Accept/L/R all flip; ENUM wraps `base + ((v-base)+dir+count)%count`;
  NOISEQ wraps 4 choices; INT/FLOAT L/R step; Accept on INT/FLOAT opens overlay precise entry
  (existing) and footer note "ENTER: precise entry (overlay)".
- `Menu_RowIsChanged`: use `RowIsChanged` (`menu_rows.cpp:583-616`) — BOOL compare to
  `RowDefaultValue`, enum/static exclusions as today.

**Edge cases / failure behaviour.** `names==NULL` for ENUM → read-only? No: fallback displays
`RowValueStr`, stepping still allowed only if `count>0` (else consumed no-op). lo/hi unset
(0/0) → lo=hi clamp means value sticks at 0 for INT/FLOAT: detect `lo==hi && lo==0` → treat as
range unknown → no step (read-only dispatch) + log once. Buffer bounds: every write `n-1` + NUL
before returning (SEH pre-seed `buf[0]='\0'`).

**Acceptance + receipts.** T11.1 363-row format dump matches expectations (ON/OFF, names,
2/3-dec floats, hex for keySwitch/keyReload); T11.2 `reflectionMsaaLevel` steps 0→2→4→8;
`envMapSize` stays power of two; T11.3 `vehPBRLayers`/`keySwitch` step 1; T11.4 repeated L/R on
float never drifts off-step. Receipt: `[NativeMenu] set key=... value=...` unchanged.

**Hardening.** Format/step functions no allocation, no static mutable buffers; hex parse only
display (AToT not needed); `snprintf` bounded.

---

## Chapter 12 — Shared onEdit shim contract

**Goal.** Exact semantics of edit commit, reset, preset helpers, mask set, pipeline re-derive,
auto-save after edit.

**Current state.** `FinishRowEdit(row, changed)` (`menu_rows.cpp:171-188`): if changed → (a)
`reflField>=0` → `ReflectionFieldRowEdited`, (b) `onEdit()` if set, (c) `resetValues()`; returns
changed. Native calls `NativeBridge_FinishRowEdit(row,1)` then SEH `resetValues()` fallback
(`menu_native.cpp:634-638`); mask writes through `IvGradeMaskSet` in bridge (`:133`); writes go
through `NativeBridge_RowSetInt/Float`; persist after every edit (`:640`). Shims list and their
dependencies (parity `:104-128,279-303`): pipeline→`ApplyPipelineFromMenu`; pipelineOverride→
`ApplyPipelineOverrideFromMenu`; gta5Mode→`Gta5ModeRowEdit`; vanillaMode→`vanillaModeRowEdit`
(menu-local `s_vanillaMode`/`s_preVanillaConfig`); treeFx; envMapSize; reflectionMsaaLevel;
reflectionStyle (needs `ReflectionStyleSyncChoice`); radiosityType/fields (needs
`RadiositySyncChoice` init); waterPreset/fields (needs `WaterPresetSyncChoice`);
ivGradePreset/grade floats (needs `IvGradePresetSyncChoice` + `IvGradeMaskRowEdit`); mask rows
(`IvGradeMaskRowEdit` via onEdit); colorFilterEnable→`cfEnableRowIntent`; diagLevel; profiler
enable/gpu.

**Design — `menu_actions` contract.**
- `Menu_EditRow(row, dir)`: 1) resolve live config (`if(!config) return`); 2) re-check
  `MenuActions_RowCanEdit(row)` (grey/hard-override/stale guard); 3) write raw field via the
  one kind switch (BOOL/BOOL8/MASK generic bit ops — **replace** `NativeBridge_RowSetInt`'s
  hard-coded `IvGradeMaskSet` with `*(int*)ptr |= base` / `&= ~base`; onEdit
  `IvGradeMaskRowEdit` + `FinishRowEdit` then syncs the preset as ImGui does); 4) call
  `FinishRowEdit(row, true)` inside SEH (fallback `resetValues()`); 5) `ClampMenuRanges()`
  (ch. 27 gap 18); 6) `MenuPersist_MarkDirty()` (ch. 16/27); 7) receipt.
- PresetChoice sync before page build/draw (gap 8): `Menu_SyncChoicesForTab(const char* tab)` in
  `menu_actions` calling `ReflectionStyleSyncChoice`, `RadiositySyncChoice`,
  `WaterPresetSyncChoice`, `IvGradePresetSyncChoice` inside SEH (each is idempotent, cheap,
  called per frame in ImGui `menu_rows.cpp:88-95`); native calls once in `BuildCurrentPageItems`
  for tabs of the page and before each `FormatRowValue` for ENUM rows whose onEdit is one of the
  preset shims (simple: sync all four on page build + before Accept on a `PresetChoice` row).
- Preset apply helpers: `MenuApplyPresetConfirmed(int preset)` = `ApplyPreset(config,preset)` +
  `resetValues()` + `derivePipelineFromPipes(config)` + `MenuPersist_MarkDirty()` + receipt
  `[Preset] applied=` already emitted by `presets.cpp`; used by ch. 20.
- Reset: `Menu_RowResetFull(row)` = `ResetRowToDefault(row)` + refl/water override reset core
  extracted from `RowResetPopup` (`menu_settings.cpp:1995-2070`) + `FinishRowEdit(row,true)`.
- `IvGradeMaskSet`: keep exported for ImGui; native stops calling it directly.
- `Menu_RowCommitNoEdit` for rows whose onEdit needs ordering (pipeline/pipes): write then
  `FinishRowEdit`; `ApplyPipelineFromMenu` calls `derivePipelineFromPipes` internally — do not
  duplicate (`menu_presets.cpp:8-50`).

**Edge cases / failure behaviour.** onEdit throws → SEH catches, runs `resetValues()` fallback,
logs `[NativeMenu] edit_seh key=...` once; value stays written raw (ImGui same). Preset row with
invalid preset index → clamp to 0 via `presetNames` length. `vanillaModeRowEdit` static snapshot
survives across pages (menu-local, session-only; never persisted). Editing a bound row of a
PresetChoice flips selection to Custom via existing sync (same as ImGui).

**Acceptance + receipts.** T12.1 each of the 4 PresetChoice rows: open page, value shows honest
active name (not stale); edit diverges → shows `Custom`; select preset → staged values written.
T12.2 mask row edit flips `ivGradePreset` to `Custom`; T12.3 pipeline edit re-derives
buildingPipe/vehiclePipe/colorFilter; T12.4 every edit produces exactly one `[NativeMenu] set`
and one `[Preset] applied=` where applicable.

**Hardening.** No allocation; shim calls inside SEH; `resetValues()` fallback never double-called
(if FinishRowEdit succeeded it already called it); log once per failure tag.

---

## Chapter 13 — Page model, navigation and title contract

**Goal.** Registry-driven pages: ROOT → categories → sections (+ Shields) → pagination 10/11 +
More + Back; cursor memory; title/breadcrumbs; empty sections; stack 16.

**Current state.** `PageType`/`PageState` with `parentItem` (`menu_native.cpp:175-184`);
`kCats` 7 categories by positional indices (`:305-322`); `BuildCurrentPageItems` (`:372-448`);
`ResolvePageRow` (`:350-361`); `AddItem` cap 12 (`:324-335`); `RowY` (`:337-340`);
`PushPageState`/`PopPageState` (`:286-303`); `HandleAcceptOnItem` (`:938-1000`);
`SwitchToNewScreen_Hook` pop path (`:1114-1131`); `BuildScreenFromItems` writes 12 items, title
`"SKYGFX"`, parent 27, start 7 (`:880-922`).

**Design.**
- `enum PageType { PT_ROOT, PT_CATEGORY, PT_SECTION, PT_SPECIAL, PT_ROW_RESET, PT_PRESET, PT_CONFIG, PT_INFO, PT_DIAG, PT_CHANGED }` (SPECIAL pages ch. 20–28 keyed by `PageItem.cat` = special id).
- `struct PageState { unsigned char type, cat; short section, rowOffset, parentItem, filter; }` (keep POD, size ≤12 bytes).
- Category composition: keep the 7 presentation categories but resolve them by **section id
  string** at install (`static const char* kCatIds[7][16]` + counts) into `unsigned char
  s_catSections[7][32]` with validation: every `s_menuSections[i].id` must appear once; missing
  ids logged (`[NativeMenu] cat missing id=...`) and appended to the last category; Shields
  appended to `Advanced` category. Bridge adds `NativeBridge_SectionCat(idx)`,
  `NativeBridge_SectionDesc(idx)`, `NativeBridge_SectionSw(idx)`, `NativeBridge_SectionCount()`
  (29). Version receipt `[NativeMenu] cats=7 sections=29`.
- Layout per page: `n = content rows`; if `n <= 11`: items 0..n-1 content, item n = Back at
  `(320, RowY(n))`; if `n > 11`: 10 content, item10 `More >` at `(320, 400)`, item11 Back at
  `(320, 430)` (ch. 5). `RowY(i) = kRowFirstY + i*kRowStepY` (`100..430`).
- Cursor memory: `parentItem` set on push for More/category/section/special; pop restores
  `m_nCurrentScreenItem = clamp(parentItem, 0, g_itemCount-1)` (existing `:1122-1124`); on
  `More` push `parentItem = 10` (the More row index stays selectable on return).
- Titles: `g_pageTitle` = `"SKYGFX+"` root; category name; section label; special pages
  `"SkyGFX+ - <name>"`; breadcrumb depth ≤ title width (no GOTHIC 1.3 wrap): keep section
  labels as-is (vanilla labels short); overflow truncation not available in title → labels
  are registry strings only (never concatenate).
- Empty section: zero rows → `Open overlay (full)` + Back (existing `:445-446`); receipt
  `[NativeMenu] empty section=<id>`.
- Stack: depth 16 (`kMenuStackDepth=16`); `PushPageState` refuses at 16 (drops push; stays on
  page; logs once). Root cannot be popped (`PopPageState` returns false when top≤1, `:294-296`).
- Filter/state fields reserved for ch. 22 (`filter`).
- `BuildScreenFromItems`: unchanged geometry/actions; title stays `"SKYGFX"`, parent 27, start 7
  (`:884-887`).

**Edge cases / failure behaviour.** Registry rebuild mid-page → `ResolvePageRow` key guard
returns NULL → row draws `?`, consumed; `offset >= total` wraps to 0 (`:428`); section index out
of range → 0 (`:415`); `RebuildPage` SEH fallback draws only Back (`:924-935`); item count >12
impossible (`AddItem` drops extras silently — log once if `g_itemCount` hits 12 and another
add is attempted).

**Acceptance + receipts.** T13.1 every section and page reachable from root in ≤3 presses
(root→cat→section→More); T13.2 Back from section returns cursor to the section row; Back from
More returns cursor to `More >`; T13.3 root has 10 items (7 cats + Presets + Save + Overlay +
Back = 11 → see ch. 20 root layout; use 10+Back rule); T13.4 Shields section lists 7 rows;
T13.5 reordering `s_menuSections` compiles and opens the correct panes without index edits.
Receipts: `[NativeMenu] page open name=<...>` (throttled), `page pop`, `page close`.

**Hardening.** No heap in page build; all arrays bounded (`g_items[12]`, `g_pageStack[16]`,
`s_catSections[7][32]`); id comparisons bounded via `strncmp(...,16)`.

---

## Chapter 14 — Visual contract v1.1: per-row drawing contract

**Goal.** Freeze the exact draw sequence and constants; enumerate what may change in v1.1
(footer note line, dimming, restart suffix, header/desc rows) without breaking vanilla look.

**Current state.** `MenuBaseFontSetup` (`menu_native.cpp:652-664`), `DrawMenuTitle` (`:666-675`),
`DrawSelectionArrow` (`:677-710`), `DrawMenuRow` (`:715-750`), `NativeMenu_DrawPage` (`:761-812`),
`NativeMenu_DrawAdvRow` (`:814-824`), colour table (`:89-94`); geometry constants
(`:64-78`); `art-direction.md:113-123` 12-slot table and avoid-list.

**Design (per row i, item from `scr->m_aItems[i]`).**
1. If `it.m_nActionType==0` stop.
2. `label` = `pi.label` (truncated to 56 bytes), `value` = formatted (ch. 11), `valueDisabled` =
   read-only/hard-override/inactive-as-section-off, `selected = (currentItem==i)`.
3. Label: FONT_MENU, `StretchX(0.7)/StretchY(1.0)`, edge 2, drop black, orientation from align
   (`1→1, 2→2, else 0`), colour `(selected&&mapLoaded)? kColTitle : kColTextNormal`; draw at
   `(StretchX(X), StretchY(Y))`.
4. Right column: only if `value[0]` and `m_nX < 320` (never on centered rows); FONT_MENU,
   edge 1, RIGHT, scale same, colour `valueDisabled ? kColTextDisabled : color`, at
   `(StretchX(600), y)`.
5. Arrow: `selected && mapLoaded && label[0]` → `DrawSelectionArrow(self, x, y, it.m_nAlign,
   label)` exact formula of ch. 5 (int truncation, rect order, gating screens 5/2/13/14/18,
   `*(void**)(self+0xF8)!=NULL`).
6. Title: if `drawTitle` → `DrawMenuTitle(self, g_pageTitle)` (honours hook arg `:767-768`).
7. Base: `MenuBaseFontSetup()` before title/rows each frame.
8. Footer: `DisplayHelperText(self,NULL)` last (`:811`); custom left note line (ch. 25) drawn
   before it: FONT_MENU 0.4/0.6, LEFT, edge 0, colour `(255,255,255,255)`, `StretchX(40)`,
   `y = H − StretchY(10)` via `PrintStringFromBottom` (0x71A820), clipped to ≤48 chars and
   `x+width ≤ StretchX(520)`.
9. Row-kinds additions (v1.1): `IK_GROUP_HEADER` draws label only in `kColTextNormal`, no value,
   no arrow, non-editable (HIGHLIGHT sound on move only); restart suffix appended before
   right-column (label buffer `char[128]`); section-off dims value only.
10. Backdrop unchanged; never call sprite 13–19, never modify `m_BackgroundSprite`; CFont base
    state re-established every frame because vanilla screens may leave state behind.

**Edge cases / failure behaviour.** `!self` → return; screen≠4 → return (`:764`); unreadable
screen table (`SafeReadableSpan`) → return; row resolve NULL → value `"?"` disabled (`:798-803`);
format SEH → empty value; label empty → draw nothing for label but still draw value? (our rows
always have label; nav rows label static) → skip label print; value length >48 chars in right
column → truncate with `...`; arrow `GetStringWidth` SEH → width 0.

**Acceptance + receipts.** T14.1 screenshot diff checklist vs vanilla Display/Advanced; T14.2
12 rows maxima: Y values 100..430 step 30; T14.3 title blue, selected row blue + arrow, normal
rows (74,90,107), disabled (14,30,47); T14.4 helper text bottom-right `FET_MIG` on setting row,
`FEH_BPO` on Back, `FEH_JMP` on More/category/section; T14.5 no draw when `drawTitle==0` (set
via console? covered by code path). Receipt (optional draw debug tag, throttled):
`[NativeMenu] draw page=<name> items=<n> cur=<i>`.

**Hardening.** No D3D calls; only CFont/sprite/helper statics inside SEH; no allocation; stack
buffers pre-seeded (`char valBuf[96]; valBuf[0]='\0';`); after drawing page CFont state is
re-set next vanilla frame by `DrawStandardMenus`/`DrawBackground` (no restore needed beyond
base setup; do not cache CFont globals across frames).

---

## Chapter 15 — Input contract

**Goal.** Exact accept/L/R/ESC/controller behaviour, repeat debounce, sounds, slider mapping.

**Current state.** `NativeMenu_HandleProcessMenuOptions` (`menu_native.cpp:1002-1070`):
accept on BOOL/BOOL8/MASK/ENUM/NOISEQ → `ApplySettingEdit(row,1)`; accept on INT/FLOAT or
read-only → `config->debugMenuOpen=1`; L/R on setting row debounced 200 ms (`:1031-1037`);
accept on nav → `HandleAcceptOnItem`; L/R swallowed on nav; Adv screen row 7 accept opens root;
Back returns false → vanilla GO_BACK → `SwitchToNewScreen` hook. Hook signature
`(void* self, int pressedLR, unsigned char* cancelPressed, int acceptPressed)` (`:1094`).
Vanilla: `ProcessMenuOptions 0x576FE0` thiscall `ret 0xc`; args `(int8 pressedLR, bool& cancel,
bool accept)`; L/R edge from `0x573920/0x573990`; repeat gate 200 ms
`m_SlideLeftMoveTime/m_SlideRightMoveTime`; wheel ±1; dispatch `ProcessUserInput` only for
`TI_OPTION(12)`; ESC in-menu → BACK outside main set; sounds `ReportFrontendAudioEvent 0x506EA0`
ids 0..5 (`conventions.md:49-57`; `art-direction.md:39,96`).

**Design.**
- Keep hook untouched signature; add `Menu_InputReset()` on page open/close (clears
  `g_lastEditTick` and arm-confirm state).
- L/R on setting row: `dir = pressedLR>0?1:-1`; debounce `now - g_lastEditTick < 200` → consume;
  else update tick and `Menu_EditRow(row, dir)`; never debounce accept.
- Accept on setting row: BOOL/BOOL8/MASK toggles; ENUM `+1` wrap; NOISEQ `+1` wrap; INT/FLOAT →
  overlay precise entry (per decision D2; footer hint); read-only/hard-override → overlay.
- ESC/Back: Back rows are vanilla action 2 → `cancelPressed=true` → caller routes to
  `SwitchToNewScreen(-2)`; hook pops stack or closes to Advanced; ESC on screen 4 arrives as
  same GO_BACK path (`conventions.md:56,94`). Never intercept `CheckForMenuClosing`.
- Sounds: rely on vanilla for move/accept/back on standard items; add `Menu_PlaySound(int)` only
  for custom confirm flows (preset apply arm → HIGHLIGHT 3; commit → SELECT 1; disarmed/expired
  → ERROR 4; reset commit → SELECT 1; reset refused → ERROR 4). One call per event, SEH fenced.
- Controller: D-pad maps to same L/R/up/down via vanilla; analogue triggers edges only (edge
  in `CheckFrontEndLeftInput`); no custom pad reads.
- Slider edit mapping: none native (no sliders); if a DisplaySlider ever added it uses
  `0x573440 CheckSliderMovement` semantics (`conventions.md:53`).
- "Left/right on values": Left = −, Right = + for INT/FLOAT/ENUM/NOISEQ; Left/Right on
  BOOL/BOOL8/MASK both toggle (dir ignored, same as Accept); nav rows swallow L/R.
- Overlay open guard: if `config->debugMenuOpen` already 1, ProcessMenuOptions hook consumes
  navigation (do not let vanilla act under the overlay) — add check at hook entry (`D3`).

**Edge cases / failure behaviour.** `g_itemCount<=0` or item out of range → delegate to vanilla
(`:1017-1018`). Stale page on other screen → restore slot 4, clear stack, continue to vanilla.
`Cap` unknown action (102) with `TI_OPTION` means vanilla ignores it in dispatch; our hook
handles it first. `pressedLR` and `accept` both set → handle LR then accept in same call? Vanilla
calls separately; spec: if accept set, accept wins and LR ignored.
Wall-clock `GetTickCount` wrap-around: unsigned subtraction handles wrap.

**Acceptance + receipts.** T15.1 holding Right on float steps every ≥200 ms, single tap steps
once; T15.2 accept on toggle flips once (not twice); T15.3 Back and ESC both return to Advanced
with cursor on SkyGFX+ row, Display table restored; T15.4 mouse hover selects rows and plays
HIGHLIGHT; T15.5 wheel acts as L/R on setting rows (vanilla maps wheel to pressedLR on type 12).
Receipts: throttled `[NativeMenu] set key=.. value=..`, page open/pop/close.

**Hardening.** No allocation in hook; all reads via `SafeReadableSpan`/offset helpers already
present (`:211-232`); SEH fence around handler and original; never call original twice; never
return without either handling or delegating.

---

## Chapter 16 — Persistence and config lifecycle contract

**Goal.** One write path, live-config resolution, clamps, stale-cache invalidation, never-write
list.

**Current state.** Native `PersistConfigAndExtras` (`menu_native.cpp:547-555`):
`IniPathForSlot(currentConfig,p,sizeof p)` → `saveConfigTo(p)` → `NativeBridge_MenuWriteMissingIniKeys(p)`;
called after every edit (`:640`), on `IK_SAVE` (`:990`). ImGui Save INI (`debugmenu_ui.cpp:1146-1157`);
Reload INI (`:1160`); Apply to engine (`:1170`, `resetValues()`). `IniPathForSlot` lives in
`debugmenu_ui.cpp:1896-1903`; `saveConfigTo` `main_config.cpp:2974`, clamps `:2984-2995`;
`refreshIni` `:440`; `setConfig` `:2953-2959`; `MenuWriteMissingIniKeys` `menu_sections.cpp:612-659`
(writes menu-only keys incl. hex hotkeys `:639-643`); `GetSettingRows` rebuilds on config move
(`menu_settings.cpp:1536-1545`). Never-call: `saveConfig()` (`main_config.cpp:3535`, writes
module-path INI) and `CMenuManager::SaveSettings 0x57C660` (`gta_sa.set`).

**Design.**
- `Menu_PersistCurrentSlot()` in `menu_core`/`main_config`: `if(!config) return false; char
  p[MAX_PATH]; IniPathForSlot(currentConfig,p,sizeof p); if(!p[0]) return false; saveConfigTo(p);
  MenuWriteMissingIniKeys(p); return true;` wrapped in SEH by callers; logs throttled
  `[NativeMenu] save slot=<n>`.
- Live config: every read/write resolves `config` (extern, `main_internal.h:61-64`) at call time;
  never cache `SettingRow*` or `ptr`; native page model stores only `(rowIndex,key)` (already,
  `:199-203`) and re-resolves through bridge (`ResolvePageRow`).
- Slot switch: ImGui `Config` combo calls `setConfig` (`debugmenu_ui.cpp:219-222`) → registry
  rebuild; native detects via `NativeBridge_Generation()` (new counter in bridge incremented
  when `GetSettingRows()` size or first key changes) and rebuilds/clears page stack on mismatch
  (ch. 27 gap 17).
- Auto-save policy (gap 22; decision D1): mark dirty on edit; flush on (a) explicit Save INI,
  (b) closing page (`ClosePageToAdvanced`/leaving DISPLAY/GO_BACK close), (c) idle 5 s after
  last edit (`kAutoSaveIdleMs=5000`), (d) backstop every 30 s while dirty (`kAutoSaveMaxMs=30000`).
  Dirty flag POD static `g_configDirty` + `g_lastEditTick`; never write inside draw hook (input
  hook only; `Persist` currently in input path is acceptable but debounced).
- Clamps: `ClampMenuRanges()` after every edit commit into `Config` (ch. 27 gap 18) and on page
  open; `saveConfigTo` clamps remain backstop.
- Environment cache invalidation: after `readIni`/slot switch/Reload INI, invalidate
  `InvalidateMenuOptionCache` not needed (not screen table), but page build must refetch labels
  from registry (it does) and ENUM tables (static). Rebuild page on `MenuReloadIni()`.
- What is never written: menu-local state (`PresetChoice` actives/customs, `s_vanillaMode`,
  filter state, page stack, arm-confirm state); no new INI keys; never touch vanilla INI /
  `gta_sa.set`; `legacyFaithful` overrides memory-only (R6).

**Edge cases / failure behaviour.** `IniPathForSlot` empty (invalid slot clamp inside it) →
skip persist, log once `[NativeMenu] save skipped reason=no_path`. Disk write fails → `saveConfigTo`
logs its own error (`main_config.cpp`); native logs `[NativeMenu] save failed` throttled and
keeps dirty=1 for retry. `config==NULL` (pre-readIni) → all edits/persists no-op.

**Acceptance + receipts.** T16.1 edit → within 5 s idle the INI on a copy slot contains key;
comments preserved; T16.2 slot switch (overlay if native selector absent) → page shows new slot
values; edits go to new slot path; T16.3 never `saveConfig()` in logs; `skygfx.ini` mtime
unchanged when editing slot 2; T16.4 dirty flush on Back/close. Receipts: `[NativeMenu] save
slot=<n> dirty=0`, `[NativeMenu] save skipped ...`.

**Hardening.** Stack `MAX_PATH` buffer; bounded copies; no allocation; persist wrapped in SEH
at every caller; do not persist in draw hook.

---

## Chapter 17 — Engine safety contract

**Goal.** Make every engine interaction safe, verified and reversible.

**Current state.** Hook verification/trampolines (`menu_native.cpp:1154-1218`), receipt/skip on
mismatch (`:1283-1305`); SEH fences on every hook and draw/edit (`:457-483,634-640,1075-1150`);
cache invalidation `0x8CDFF0`/`0xBA8269` (`:248-256`, called in `BuildScreenFromItems :921`,
`RestoreSlot4Backup :271`, adv edit/restore `:1242,1273`); slot-4 backup/restore (`:258-273`,
`SaveSlot4Backup` on `OpenNativeRoot :837`, restore on non-GO_BACK transition `:1134`, stale
state `:1009-1014,1082-1085,1137-1142`); SwitchToNewScreen side effects (`MenuSwitchSideEffects
:827-833`: controllerError=0 + `ResetHelperText 0x57CD30`; leaving DISPLAY copies prefs AA
`+0xC8→+0xCC` and video `+0xD4→+0xD8` `:868-871`); CFONT base via `MenuBaseFontSetup`;
`gta.cpp` `m_bMenuActive` addr now `0xBA67A4` (`history-map.md:49`); `SaveSlot4Backup` writes
`0x8CE390 = 0x8CE008 + 4*0xE2`; table base `0x8CE008` never written.

**Design — rules every lane obeys.**
1. Byte-verify before patch; expected bytes: `0x57BA58` `E8 43 DA FF FF` with call target
   `0x5794A0`; `0x576FE0` `8B 44 24 0C 53` (`ret 0xc`); `0x573680` `56 8B F1 8A 86 5D 01 00 00`
   (`ret 4`); mismatch → skip + one `FAILED` receipt; never patch unverified.
2. Only in-place item writes to `0x8CE390..0x8CE390+0xE1`; trailing zero slots preserved
   (`BuildScreenFromItems` zero-fills `NativeMenuScreen scr`, `:882-883`); invalidate option
   cache after any write to slot 4 or screen 27.
3. Slot-4 backup must exist before first rewrite; `RestoreSlot4Backup` on every exit path
   (GO_BACK outer pop, non-GO_BACK transition, stale screen, draw safety) and in a new
   `NativeMenu_Shutdown`/DLL detach hook? (optional W5: restore on `DLL_PROCESS_DETACH` if
   page active; additive, SEH).
4. SwitchToNewScreen side effects applied in `OpenNativeRoot`, `ClosePageToAdvanced`, and pop
   (`:1118`); add `prev=cur` writes consistently (done `:852-853,872-873,1120-1121`).
5. Screen-4 vs 41 ESC: closing game menu allowed only on screens 41/16/22 (vanilla
   `CheckForMenuClosing`); page never tries to close game — ESC from page = GO_BACK.
6. CFont: base state each page frame; never rely on vanilla having set it; all CFont/
   GetStringWidth/sprite/helper calls inside SEH.
7. Addressed state reads use offset helpers + `SafeReadableSpan` (`:211-232`); never direct
   deref of a raw `self` without null check.
8. New v1.1 safety items: `SaveSlot4Backup` also verifies slot 4 title `"FEH_DIS"` before first
   backup and logs `[NativeMenu] slot4 backup ok title=FEH_DIS`; restore verifies byte equality
   and logs `[NativeMenu] slot4 restore diff=<n>` (throttled, expected 0).
9. `m_bMapLoaded` (+0x78) gates selected colour and arrow; never write it.
10. Never write `0xBA67AC` (`m_fMapZoom`) thinking it is menu-active; any external lane fixing
    gta.cpp keeps `0xBA67A4`.

**Edge cases / failure behaviour.** Save-slot-4 during active page? no (only on open). Backup
overwritten only when opening from non-page state (if `g_pageActive` already true, keep original
backup; assert `!g_pageActive`). Stale backup restore while vanilla already restored slot 4 →
restoring identical bytes (diff 0) harmless.

**Acceptance + receipts.** T17.1 install receipt; T17.2 open→close 10× loop: slot 4 diff 0,
cache invalidated each time, no crash; T17.3 ESC at section page → back to root → back to
Advanced → back to Display; T17.4 leaving via Options Back while page open restores slot 4
(non-GO_BACK transition); T17.5 game menu close works only on pause (screen 41). Receipts:
`slot4 backup ok`, `slot4 restore diff=0`, `stage2b installed ...`.

**Hardening.** No heap in hooks; trampolines allocated once (VirtualAlloc 16/32 bytes) never
freed while installed (process lifetime); `FlushInstructionCache` after patch/restore; detours
fenced; original called at most once.

---

## Chapter 18 — Hardening, leak, refcount, fault-cleanup checklist (every future lane)

**Goal.** A repeatable checklist each lane runs before reporting done.

**Current state.** Polish pass already satisfies baseline: no allocation inside hooks/draw,
stack PODs (`char[96]`, `float[4]`, `PageItem` copies), POD statics (`g_items[12]`,
`g_pageStack[16]`, `s_slot4Backup`), pre-seeded SEH locals (`valBuf[0]='\0'`, `out[0]='\0'`),
null guards on `self/row/label/key/sprite`, bounded `strncpy/memcpy` with `size-1` + NUL,
stale-state cleanup (`native-menu-polish.md:57-75`). No COM usage in native TUs
(`g_iblTex` raw pointer is render-owned).

**Design — mandatory checklist (tick each in the lane report).**
1. No heap allocation in hooks, draw, Format/Step/row-kind helpers; only fixed arrays; any
   new static buffer is POD and documented.
2. Pre-seed every output buffer before `__try`; fence every untrusted call (CFont, sprite,
   helper, registry, persist, onEdit, resetValues, original detours, file I/O).
3. Bounded string ops only (`strncpy(...,n-1)` + explicit NUL, `memcpy` with `size-1` check
   like `AppendReadOnlyMarker` `:487-493`); new buffers `valBuf[96]`, `labelBuf[128]`,
   `noteBuf[96]`, `pathBuf[MAX_PATH]`.
4. Null guards on every engine pointer (`self`, screen table via `SafeReadableSpan`, sprite
   slot, row, label, key).
5. Bounds-check every index (`rowIndex`, `section`, `cat`, `item`, `g_itemCount`, stack top).
6. Re-entrancy: hooks may call `processMenuOptionsOrig`/`drawStandardMenusOrig` — guard flags
   (`s_inHook`) if any path can recurse; no state mutation in draw except none.
7. Real COM release rules: menu code never AddRef/Release D3D9 objects; `config->debugMenuOpen=1`
   only sets a flag consumed by the ImGui render lane. If any future feature creates a D3D
   resource (not planned), it must follow render-lane ownership and device-loss (Reset) rules —
   not menu lane.
8. Device-loss safety: native pages use CFont/sprite statics only (game re-inits per frame);
   ImGui overlay path untouched and keeps its own DX9 DeviceLost handling in the host TU.
9. Fault cleanup: on any SEH in page build → fallback page = Back only (`RebuildPage
   :924-935`); on SEH in edit → `resetValues()` fallback; on install failure → restore Adv
   table (`:1299`) and log single FAILED line.
10. No new globals with non-trivial constructors; all statics POD or pre-existing externs.
11. Stale bits: don't reintroduce local `SettingRow`/`RowKind` mirrors, don't hold `SettingRow*`.
12. Receipts: one-shot (`dbglog_first`) for failures/install, throttled (`dbglog_throttle`) for
    per-action logs; no per-frame unthrottled logging.

**Edge cases / failure behaviour.** SEH inside SEH: keep fallback blocks tiny and non-throwing
(`__try { resetValues(); } __except(EXCEPTION_EXECUTE_HANDLER) {}` as existing `:637`).

**Acceptance + receipts.** Lane report includes the checklist; W6 scans: `grep -n "new \|malloc(
\|std::vector\|std::string" src/core/menu_native.cpp src/core/menu_core.cpp src/core/menu_actions.cpp`
→ none outside setup; `dbglog(` calls inside draw/input hooks are throttled/once.

**Hardening.** Checklist is part of the W6 gate; a lane that fails a box cannot merge.

---

## Chapter 19 — Testing and receipts plan

**Goal.** Define receipts schema, verification run checklist, screenshot correlation, done
criteria.

**Current state.** Receipts in tree: install success/fail (`menu_native.cpp:1284,1295-1301,1305`),
page open/close/pop/more/category/section (`dbglog_throttle("NativeMenu.page")` `:856,876,950,
965,980,1126`), set (`NativeMenu.set` `:642-648`), save (`:991`), overlay (`:986`). Log file
`skygfx_dbg.log` (`AGENTS.md` build section). Throttle interval 2 s global (`AGENTS.md` rules).

**Design — `[NativeMenu]` schema v2 (stable key=value, one line per event).**
- `[NativeMenu] stage2b installed hooks=3 advRow=1 (draw=0x.. proc=0x.. switch=0x.. screen=27
  item=7 action=5) sections=<n> cats=<n>` (once).
- `[NativeMenu] stage2b FAILED: <reason fields>` (once).
- `[NativeMenu] page open type=<root|cat|section|special> name=<label> items=<n> offset=<k>`
  (throttled tag `NativeMenu.page`); `page pop name=..`; `page close -> screen=27 item=7`;
  `more offset=<k>`.
- `[NativeMenu] set key=<key> value=<display> dir=<±1|accept>` (throttled `NativeMenu.set`).
- `[NativeMenu] gate key=<key> reason=<hard_override|inactive|grey|restart>` (first per key).
- `[NativeMenu] save slot=<n> dirty=<0|1>` / `save skipped reason=..` / `save failed`.
- `[NativeMenu] slot4 backup ok title=FEH_DIS`; `slot4 restore diff=<n>` (throttled).
- `[NativeMenu] registry rebuild rows=<n> old=<n>` (once per rebuild).
- `[NativeMenu] confirm key=<action> armed=1|0 result=commit|cancel|timeout` (first per action
  per session or throttled).
- `[NativeMenu] coverage sections=<n> rows=<n> reachable=<n> editable=<n> grey=<n>` (once at
  first page open, from bridge; W2/W6).
- `[NativeMenu] diag page=<name> rows=<n>` (first per page open).
All strings ASCII, no floats (`%d`/`%s` only), bounded line length.

**Test run checklist (each runtime lane):**
1. `date -u` start; backup INI(s) under `E:\games\gtasa_skygfx_plus\` (`skygfx.ini`,
   `skygfx1..N.ini` for slots in use) to a temp dir with timestamp; record E: free space.
2. Build `python tools/fast_build.py --fastest`; require exit 0 + deploy size/mtime.
3. Launch game, note launch time; enter pause → Options → Display → Advanced.
4. Route: row 7 `SkyGFX+` present at (320,360), Back at (320,390); Enter opens root; screenshot
   root (title, 10 items, Back); navigate one category, one section, More page; screenshot each.
5. Edit one BOOL, one ENUM, one INT, one FLOAT, one MASK, one NOISEQ; capture `[NativeMenu] set`
   lines + INI diff before/after.
6. Back/ESC chain to Advanced and to Display; verify Display restored (Options screen looks
   vanilla; log `slot4 restore diff=0`).
7. Re-enter page; verify persisted values shown.
8. Grep `skygfx_dbg.log` for `FAILED`, `SEH`, `slot4 restore diff=` >0, `[NativeMenu]` lines.
9. `tasklist | grep -i gta_sa` after build note (build kills game — `polish.md:97-101`).
10. Report: receipts excerpt, screenshots paths, checklist, Fix line.

**Screenshot correlation.** File name `native-menu-<yyyymmdd-hhmmssZ>-<page>.png`; log excerpt
same timestamp ±2 s; record `screen`, `item`, `page name` from log; compare against art table
(width 640 base scaled, row Y grid, title position) using the `art-direction.md:113-123`
geometry; note resolution if not 4:3 (StretchX/Y scaling applies).

**Done criteria per run.** Build green; T-checks of chapters touched pass; zero new log errors;
zero crash in 10-minute session with repeated enter/exit loops (≥10 opens); ImGui overlay still
opens from "Open overlay (full)" and F9/existing key; no INI keys outside the intended diff.

**Receipts.** This chapter defines the schema; every chapter's receipts use it verbatim.

**Hardening.** Never log pointers as prose? log hex only in install line; never log paths with
user names beyond INI file path; throttle tags reused (`NativeMenu.page`, `.set`, `.save`,
`.gate`, `.confirm`, `.diag`).

---

## Chapter 20 — Gap spec 1 — Presets page

**Goal.** Native equivalent of `debugmenu_ui.cpp:932-980`: browse 17 presets with name/desc,
apply with confirm, custom named configs, preset-owned warnings, restart flags.

**Current state.** ImGui `DrawMainPane` Style combo + Apply buttons PS2/Xbox/PC/IV → `ApplyPreset`
+ `resetValues()` (`debugmenu_ui.cpp:941-980`); Reload INI next (`:977`); preset table
`presets_table.cpp:4-21` (17 names), `ApplyPreset(Config*,int)` `presets.cpp:19`, vanilla family
calls `ApplyVanillaBaseline` `presets_vanilla.cpp:31`; native root has only Save INI / Open
overlay / Back (`menu_native.cpp:363-370`); native never calls `ApplyPreset` (gap 1). Preset
apply logs `[Preset] applied=` (`presets.cpp:90-91`). `gamePreset` ownership override on reload:
`saveConfigTo` writes `gamePreset=CUSTOM` on divergence (`native-settings-menu-plan.md:670-678`;
`main_config.cpp:3000-3013`).

**Design.**
- Root gets `Presets & Config` action (first or second row; see root layout below); page
  `PT_PRESET` (`P:PRESETS`): rows are 17 presets (paginated 10/11 + More + Back) plus trailing
  actions `Save named config...`, `Load named config...`, `Reload INI`, `Save INI`,
  `Open overlay (named configs)` (overlay fallback for text entry, ch. 27).
- Each preset row: label = `presetNames[i]`; right value = `Current` on `config->preset` match
  else empty; description = one-line per preset from a new static table
  `kPresetDesc[]` in `menu_actions.cpp` matching `presetNames[]` (write accurate descriptions
  only; per principle 9/11 no invented claims — e.g. `IV PC` = "GTA IV preset (grade, lighting,
  water, vehicle columns)").
- Apply flow (deliberate, press-twice): Accept on a preset row arms `g_confirmPreset=i`,
  `g_confirmUntil=GetTickCount()+1500`, changes right value to `Apply?` (drawn in selected
  colour), plays HIGHLIGHT 3; second Accept within window → `MenuApplyPresetConfirmed(i)`:
  `ApplyPreset(config,i)` → `resetValues()` → `derivePipelineFromPipes(config)` → mark dirty →
  persist (ch. 16) → `g_presetAppliedTick`; arm expiry or selection change → disarm (play
  ERROR 4 on expiry only if row still selected); receipt `[Preset] applied=<name>` (existing)
  + `[NativeMenu] confirm key=preset arm=1 result=commit`.
- Restart-flagged fields: after apply, if any newly-written key is in restart set, show footer
  note "Some settings apply at next start (see * rows)" for that page visit; preset rows whose
  preset writes restart keys (`qualityPreset`, `fixPcCarLight`, `treeWind`, `legacyFaithful`,
  `shadowMode Off`, etc.) get a `(restart)` suffix computed by a helper
  `MenuPresetNeedsRestart(i)`.
- Preset-owned key warnings: selecting a preset row shows note: "Overrides keys owned by the
  preset; manual edits flip gamePreset to Custom" — plus if `s_vanillaMode`/`legacyFaithful`
  disagree (conflict banner ch. 25) prefix it.
- Custom named configs: in W2 list names via `RefreshCfgList` (`debugmenu_ui.cpp:750-771`)
  read-only; applying a named config = load its INI into current slot via existing
  `loadConfigFile` path (`main_config.cpp:2949-2970`) then rebuild page — "Load named config"
  row shows selected name as value and applies with press-twice confirm. Creating a config
  (text entry) is overlay fallback in W3 (ch. 27).
- Root layout (adjust ch. 13 expectation): S0 `Presets & Config`, S1 `Quick (20 key settings)`,
  S2..S8 7 categories, S9 `Open overlay (full)`, S10 `Back`? Vanilla root differs from page
  rule (no More): use 10 content + Back at 400? Rule: `n<=11` → Back at RowY(n): 9 content →
  Back at RowY(9)=370? Wait: content rows = 10 (S0..S9) → Back at RowY(10)=400. So root: 10
  content rows (Presets, Quick, 7 cats = 9, Open overlay = 10) + Back at `(320,400)`.
  Save INI/Reload/Apply move to `P:CONFIG` reached from Presets page action row, so root stays
  ≤11 slots. Decision D4.

**Edge cases / failure behaviour.** `config==NULL` → apply no-op + ERROR sound. Preset index
out of range → clamp 0. Apply SEH → log `[NativeMenu] preset_seh preset=<i>`, keep prior config
(no rollback of partially written Config: `ApplyPreset` overwrites fields deterministically;
fallback `resetValues()` then persist skipped). `Current` value uses `config->preset`; after
manual edit `preset` becomes CUSTOM via `saveConfigTo`/shim; page next build shows none current.

**Acceptance + receipts.** T20.1 all 17 names in shipped order; T20.2 Accept twice applies,
single Accept arms and expires in 1.5 s; T20.3 applying `Vanilla` yields `ApplyVanillaBaseline`
reset (32/32, `q03` evidence); T20.4 IV apply reflects R8 columns; T20.5 restart note shows for
presets touching restart keys. Receipts: `[Preset] applied=<name>`, `[NativeMenu] confirm`.

**Hardening.** No allocation (fixed `s_confirmPreset`, tick); preset names read from existing
`presetNames[]`; no new preset entries; descriptions table size `static_assert` against
`NUM_PRESETS`.

---

## Chapter 21 — Gap spec 2 — Per-row reset-to-default

**Goal.** Native per-row default display + reset, section reset with confirm, mode/locks
semantics matching `RowResetPopup`.

**Current state.** `RowDefaultValue` (`menu_settings.cpp:1763-1774`), `RowDefaultStr`
(`:1794-1809`), `ResetRowToDefault` (`:1978-1990`), `RowResetPopup` (`:1995-2070`) incl. mode
default and water/reflection override resets (`ReflectionFieldReset`/`WaterOverrides` probe,
parity `:316-321`); `RowModeOwned` stubbed false (`debugmenu_ui.cpp:1868-1877`);
`kKeyDefaults` (`menu_settings.cpp:1620-1760`); ImGui reset section + confirm modal
(`debugmenu_ui.cpp:1185-1254`); native has no reset path (gap 2), no `RowDefaultStr` bridge.

**Design.**
- Row detail display: no new slots on the normal page (12-slot cap); instead each value cell
  shows `*` suffix when changed from default (ch. 11); footer note for selected row includes
  `Default: <RowDefaultStr>` when a default exists (ch. 25).
- Reset page per section: after the last row page of a section (`offset+added == total`), the
  page's trailing content adds one action row `Reset defaults...` (costs 1 content slot →
  final page shows `maxRows-1` rows; `BuildCurrentPageItems` handles) pushing `PT_ROW_RESET`.
  `P:RESET` lists: row0 `Reset whole section` then each resettable row in the section as
  `label = "<row label>"`, `value = "<current> -> <default>"` (truncated to 44 chars).
  Accept on a row arms press-twice (`kConfirmArmMs=1500`, state `g_confirmKind/g_confirmRow`),
  commit → `Menu_RowResetFull(row)` (extract non-popup core of `RowResetPopup`: for
  mode-owned rows reset mode default (currently never); for water/refl fields call
  `ReflectionFieldReset` / water override clear where popup does; then `ResetRowToDefault`,
  `FinishRowEdit(row,true)`, mark dirty, persist per ch. 16). Accept on section row arms twice
  with value `Reset <n> rows?` → commit loops all rows in section (`tab == id`), calls
  `Menu_RowResetFull` each (skip grey/hard-overridden), `resetValues()` once at end, persist,
  receipt `[NativeMenu] reset section=<id> rows=<n>`.
- Root/Advanced "Reset all SkyGFX+ settings" (principle 11): on `P:CONFIG` page as action row,
  press-twice + extra hold? Keep press-twice only; commit = loop all 363 rows via reset path
  (excluding `legacyFaithful`? resetting to default OFF is its default; allowed) then persist.
  Footer warning "Resets every row to parser default".
- Mode/locks semantics: if `RowModeOwned` becomes live later, `Menu_RowResetFull` must honour it
  by resetting the mode default first (copy popup logic verbatim). Water `[lock]`/reflection
  `[lock]` markers (`menu_rows.cpp:332-392`) are ImGui widgets; native reset uses the same
  `ReflectionFieldReset`/water clear helpers.
- Defaults absent (`RowDefaultValue` false): row not listed on reset page; normal page footer
  omits Default; reset page `Reset whole section` skips it and states count reset.

**Edge cases / failure behaviour.** Reset of a row whose default equals current → still
commits (idempotent, no-op log `reset noop`). `RowResetPopup` remains ImGui-only; the core
`RowResetToDefaultFull` lives in `menu_settings.cpp` and both callers use it (W0 layout:
exposed in `menu_internal.h`/`menu_core.h`). Section with zero resettable rows → no `Reset
defaults...` row. Arm state cleared on page change/close (`Menu_InputReset`).

**Acceptance + receipts.** T21.1 every resettable row's default shown in footer and `*` marker
toggles when reset; T21.2 section reset resets exactly `tab==id` rows, confirmation required;
T21.3 IV mask bits and grade floats reset consistently with `IvGradePresetSyncChoice` (sync
after reset); T21.4 Reset all leaves defaults (compare to fresh INI behaviour); T21.5 receipts
`[NativeMenu] reset key=<k>` (throttled `NativeMenu.set` reused) and section receipt.

**Hardening.** Fixed loops over registry (bounded), no allocation; reset SEH-fenced per row;
persist after batch only; no reset of menu-local choice state beyond onEdit.

---

## Chapter 22 — Gap spec 3 — Search / changed-only

**Goal.** Native answer to search: fixed filters + changed-only page; document why no native
text search.

**Current state.** ImGui: `s_settingFilter[96]` (`debugmenu_ui.cpp:744`), `RowMatches`
(`menu_rows.cpp:619-634`), `s_filterChanged` (`:747`), `RowIsChanged` (`:583-616`), filter
wired only into `DrawUnifiedDebugMenu` panes (`debugmenu_ui.cpp:1073-1090`); native builds
unfiltered pages (`menu_native.cpp:420-448`) → gap 3.

**Design.**
- Decision D5: no typed native search (no text field in SA frontend; fake input banned ch. 4).
  Provide: (a) Root `Changed` page (`PT_CHANGED`) listing **all modified rows across sections**
  (registry order; each row carries its section id for label prefix `"<Section>: <label>"` truncated),
  only rows `Menu_RowIsChanged`; editable in place (same `Menu_EditRow`); count in title via
  footer note `"N changed rows"`; a trailing `Reset changed...` action (ch. 21 reset all changed)
  and `Clear` semantics = nothing to clear natively (filter is stateless) — the row is omitted
  natively; document vs ImGui's "Clear" (which clears `s_settingFilter`). Page pagination 10/11 +
  More + Back as usual; live rebuild when an edit removes the `*` (row disappears on next build:
  call `RebuildPage` after commit on this page, clamp cursor).
- (b) Fixed filter presets on category/section pages: `PageState.filter` enum
  `FLT_ALL=0, FLT_CHANGED, FLT_RESTART, FLT_GATED (hard/inactive), FLT_READONLY`; a trailing
  `Filter: <name> >` action row on section pages opens a filter chooser page
  (`PT_FILTER`, 5 rows + Back); selecting sets `filter` on current page state (persisted in
  `PageState`, cleared on pop). Build counts apply filter: changed→`Menu_RowIsChanged`;
  restart→`Menu_RowNeedsRestart(key)`; gated→`Menu_RowHardOverride||RowInactiveReason`;
  read-only→`MERK_READ_ONLY`.
- (c) Optional letter-bucket "search": `Filter: starts with A..Z` variant on `PT_FILTER` for
  long sections (Water 35, Vehicle 30, Advanced 39, Main 49) — 26 buckets + `All`; implement as
  `FLT_LETTER` with `PageState.filterArg = letter`, wrap 2 pages of buckets; decision D6
  (defer to W5 if schedule tight).
- Search remains full-editor overlay: root "Open overlay (full)" exists; footer note on
  Changed page: "Typed search: overlay".

**Edge cases / failure behaviour.** Filter yields 0 rows → page = `No matches` read-only row
(not editable; Accept consumes with ERROR 4) + `Filter... >` + Back. Rebuild on filter change
keeps cursor on Filter row (`parentItem`). Changed page with filter set → ignore (always
filter=changed).

**Acceptance + receipts.** T22.1 change 3 keys in 3 sections → Changed page lists 3 rows, edit
one back to default → row disappears after rebuild; T22.2 filter Restart lists only restart
keys; T22.3 filter state resets on Back; T22.4 zero matches renders `No matches`. Receipt:
`[NativeMenu] page open type=special name=Changed items=<n>`, `filter=<name>`.

**Hardening.** Rebuild loops bounded by `NativeBridge_RowCount()`; no dynamic arrays; filter
matching uses `strncmp(...,1)` for letter bucket, case-insensitive via `toupper` (already
included in `menu_internal.h`; core must include `<ctype.h>` itself).

---

## Chapter 23 — Gap spec 4 — Info pages: INI Keys reference and All Settings coverage

**Goal.** Read-only native paginated info pages (or overlay fallback action) for the INI key
inventory and deduped coverage, sorted, clearly read-only.

**Current state.** ImGui `DrawReferencePane` (`menu_sections.cpp:774-779`), `DrawAllSettingsTab`
(`:733-760`), `GetCoverageRows` dedupe-by-key (`menu_settings.cpp:2209-2240`),
`DrawReferenceTab` (`menu_sections.cpp:26-55`); native has none (gap 4).

**Design.**
- W2: overlay fallback actions on `P:INFO` page: `Open INI Keys reference (overlay)` and `Open
  All Settings coverage (overlay)` — sets `config->debugMenuOpen=1` and an overlay request
  static (ch. 27) so the overlay opens on reference/coverage panes (existing overlay tabs).
- W4: native read-only pages `PT_INFO` with kind `INFO_INIKEYS` and `INFO_COVERAGE`:
  - Build sorted index into bounded static `short s_infoIdx[512]` (`kInfoMax=512`; assert row
    count ≤512 else clamp + log once). Sort by key string (`strcmp`) then by section id (stable
    tie-break) using simple insertion sort (n≤363, no qsort stack use; insertion 363² ≈132k
    comparisons fine once per page open, or build unsorted then qsort static comparator).
  - `INFO_INIKEYS`: one row per unique key: label = `key` (left col), value = section id(s)
    joined? keep short: primary section id; rows read-only (`IK_INFO`), Accept does nothing
    (consume, no overlay). Pagination 10/11 + More + Back. Footer note "Read-only: INI keys".
  - `INFO_COVERAGE`: from `GetCoverageRows()` (deduped 318 keys): label key, value = current
    display via `Menu_FormatValue` for first occurrence (read-only). Total shown footer
    `"<n> keys / <r> rows"`.
  - Both expose an action row "Open overlay for typed search" (same overlay-fallback).
- Sorting/sections: reference list includes `RK_*` all kinds incl. grey; no edit path
  (`ResolvePageRow` bypassed; `IK_INFO` is render-only).

**Edge cases / failure behaviour.** Row count >512 → only first 512 keys + footer note
`(truncated)`. `GetCoverageRows` empty → `No entries` row. Overlay request when overlay not
built → flag ignored (no crash). Config NULL → coverage values `"?"`.

**Acceptance + receipts.** T23.1 INI Keys page lists all unique keys sorted A→Z, paginates, read
only; T23.2 Coverage shows 318 deduped keys with values; T23.3 both overlay actions open the
matching pane; T23.4 no edit possible (L/R/Accept consume). Receipts: `[NativeMenu] diag
page=INIKeys rows=318`, `page=Coverage rows=318`.

**Hardening.** Static `s_infoIdx[512]` POD, no allocation; comparator bounded; page build
SEH-fenced; sorting only on page open (throttle tag `NativeMenu.diag`).

---

## Chapter 24 — Gap spec 5 — Live diagnostics page

**Goal.** Read-only diagnostics: effective summary, Forward+ stats, profiler-lite, noise-tile
status; refresh cadence; no texture preview natively.

**Current state.** ImGui `DrawEffectiveSummary` (`menu_sections.cpp:572-598`), Forward+ stats
text via `ForwardPlus_StatsText(char*,int)` (`debugmenu_ui.cpp:1917`; decl
`menu_internal.h:208`) inside `DrawLightingPane` (`menu_sections.cpp:262-280`), profiler:
`PfFrameInfo`/`PfNotesSnapshot` C-linkage (`menu_internal.h:164-176`), `DrawLiveDiagnostics`
(`menu_sections.cpp:661-730`), `DrawAdvancedPane` noise readout + `RegenerateUtilityTexture`?
`GenerateUtilityTexture` (`main_config.cpp:3576-3579`; `menu_sections.cpp:290-300`); native has
no live readout (gap 5,21).

**Design.**
- `PT_DIAG` page linked from Advanced→`Diagnostics...` action and root `P:CONFIG` maybe; rows are
  read-only `IK_DIAG` **info rows** (label = metric name, value = short string) with pagination;
  8–10 metrics per page:
  Page 1 Effective: `pipeline`, `buildingPipe`, `vehiclePipe`, `colorFilter`, `legacyFaithful`,
  `vanillaMode`, `ivGradeEnable/ivGradePreset`, `shadowMode`, `Forward+ : on/off + lights
  <n/p>` (from `g_fpNumLights`/`g_fpGpuLightCount` externs `menu_internal.h:290-292`;
  `forwardPlusEnable`/`forwardPlusDebug` values).
  Page 2 Perf: `frame ms`, `cpu ms`, `draws`, `verts`, `tris`, `ps/vs binds` via
  `PfFrameInfo` (wrapper `NativeBridge_DiagFrame(...)`); `profilerEnable/gpuTimers` state.
  Page 3 Noise: `NoiseQuality` name, tile size (from `s_noise[]`/quality mapping: 32..1024),
  last regenerate tick, action rows `Regenerate noise tile` (press-twice, calls
  `GenerateUtilityTexture` via `NativeBridge_RegenerateNoise()`), `Open overlay for tile
  preview` (overlay holds the preview; native cannot draw the tile in the 12-slot list without
  new art).
- Refresh cadence: values recomputed only on page build; page rebuilt on a timer in the **draw**
  hook when `PT_DIAG`/`PT_INFO`? Rebuild in draw mutates slot-4 table while drawing (risky) —
  better: recompute strings in draw each frame but throttle to `kDiagRefreshMs=250` via
  `GetTickCount` and rebuild only in input hook (page rebuild after any accepted action). For
  perf numbers, sample in draw with 250 ms cadence, cost is a few reads; no allocation.
- Effective summary string builder: extract pure `Menu_FormatEffectiveSummary(char*,int)` in
  `menu_core`/`menu_actions` from `DrawEffectiveSummary` body (W4) so ImGui and native share.
- Conflict detection helper `Menu_CheckConflicts(char*,int)` also used by ch. 25 banner.

**Edge cases / failure behaviour.** `PfFrameInfo`/`PfNotesSnapshot` absent/zero → values
`n/a`. Profiler disabled → perf rows show `off`. `config==NULL` → all `?`. Noise regenerate
SEH → footer error note `Regenerate failed (see log)`; receipt `[NativeMenu] noise regen ok|fail`.
Diagnostics excluded from restart/persist: no writes except noise action (which writes config
noise flag via `menuSetNoiseQuality` path already).

**Acceptance + receipts.** T24.1 Effective page values match overlay's effective summary for
same state; T24.2 Forward+ lights count updates live; T24.3 profiler numbers no crash with
profiler off; T24.4 Regenerate action changes tile (log + `NoiseQuality` unchanged). Receipts:
`[NativeMenu] diag page=<name> rows=<n>` (first open per page), `[NativeMenu] noise regen
ok|fail`, throttled `NativeMenu.diag`.

**Hardening.** Sampling reads only extern PODs; no D3D objects; no texture refs/content accessed
in menu; bounded buffers; SEH around every getter.

---

## Chapter 25 — Gap spec 6 — Tooltips/notes/gate reasons in helper footer

**Goal.** Surface `row.note`, `RowWarnReason`, grey reason, inactive reason, default, restart
hint, live state hints, conflict banner via a left footer note line without breaking vanilla
helper text.

**Current state.** `RowKeyTooltip` (`menu_rows.cpp:194-260`) shows `[SkyGfx] <key>`, live value,
lo..hi, effective value, override/inactive/warning reason, `r.note`, parser default, reset
hint; `SettingRow.note` populated in macros (`menu_settings.cpp` 4th/10th args); `RowWarnReason`
always NULL (`:1923-1927`); native draws label/value/`[RO]` only and calls
`DisplayHelperText(self,NULL)` (`menu_native.cpp:811`) (gap 6, 20, 21).

**Design.**
- `Menu_BuildRowNote(row, char* out, int n)`: priority (first non-empty wins, capped 96 chars):
  1 hard override `"! Overridden: <why>"`; 2 warning `"! <RowWarnReason>"`; 3 inactive
  `"(inactive) <RowInactiveReason>"`; 4 restart `"Applies at next start"`; 5 `PresetChoice
  custom`: `"Custom = your edits; pick a preset to stage values"` (gap 20); 6 `r.note` (collapsed
  first sentence, ASCII only, strip trailing period ok); 7 `Default: <RowDefaultStr>` (if
  default exists); 8 section description (`s_menuSections[].desc`, gap 10) when row is Back/
  header/empty; 9 conflict banner text when any `Menu_CheckConflicts` (root/first page only,
  e.g. pipeline vs pipes, `vanillaMode`/`legacyFaithful`/`gta5Mode` disagreement) — actually
  banner always takes priority on the page's footer for the first row? Spec: conflict banner is
  shown as an info row at top of root (`IK_GROUP_HEADER`-like with `!` prefix) and in footer
  note when page has none; and root has `Fix: derive pipes from pipeline` action row when
  disagreement (one-click fix = `ApplyPipelineFromMenu`-equivalent `derivePipelineFromPipes`
  from current pipeline; confirm press-twice).
- Drawing: `DrawFooterNote(self, text)` left-bottom as ch. 14 item 8 (x=40, y=H−10 bottom,
  FONT_MENU 0.4/0.6, LEFT, edge 0, white, max 48 chars, clip x+width ≤ 520). Drawn when text
  non-empty; replaces nothing (right helper stays). Fade: none custom — note is static per
  frame; reuses vanilla helper fade only for helper text. If note changes (cursor move), no
  animation (vanilla has none).
- Gate reasons: `Menu_RowGreyReason`/`RowInactiveReason`/`RowHardOverride` via bridge;
  read-only rows show footer `"Read-only: <reason>"`; grey rows keep `[RO]` marker? Decision:
  drop `[RO]` text marker and rely on disabled colour + footer reason (art-direction rule 5/12,
  `conventions.md:83` suggests disabled colour instead of marker) — decision D7: keep disabled
  colour only; drop `[RO]` in W5. (Parity polish kept `[RO]`; removal must be screenshot-checked.)
- Notes language: only registry notes/section desc; never invent; unit hints live in labels.
- What overlays: if conflict banner AND row reason, note = conflict text only on root first
  page; row reason everywhere else. Restart note supersedes default; warning supersedes note.

**Edge cases / failure behaviour.** Notes with non-ASCII bytes → strip to 0x20..0x7E when
building (`Menu_AsciiCollapse`), replace others with space. Very long reason → truncate with
`...` by builder. `row==NULL` (stale) → note `"Row unavailable"`. Footer note drawn with SEH
pre-set buffer.

**Acceptance + receipts.** T25.1 selecting rows shows expected note priority for: hard-override
`colorFilter`, restart `legacyFaithful`, a noted row (e.g. `ssaoRadius`/`water*`), preset row
(radiosityType etc.); T25.2 vanilla helper text still shows FET_MIG/FEH_BPO/FEH_JMP; T25.3
conflict banner appears when pipes disagree and fix row clears it; T25.4 no note overlaps
helper (x clip). Receipts: `[NativeMenu] note key=<k> kind=<override|warn|inactive|restart|
custom|note|default|desc>` first per kind per session (or throttled `NativeMenu.gate`).

**Hardening.** All note text from static strings; `Menu_AsciiCollapse` bounded; no per-frame
allocation; footer draw before `DisplayHelperText` call.

---

## Chapter 26 — Gaps 7–10: dimming, PresetChoice sync, Shields section, headers/desc/pills/hints

**Goal.** Close gaps 7, 8, 9, 10 (and 19 ON/OFF state) with concrete changes.

**Current state.** Gap 7: bridge checks only `RowIsGrey`+`ptr` (`menu_native_bridge.cpp:30-47`);
native can edit hard-overridden `colorFilter`; no inactive dim (parity `:210-213`). Gap 8:
ImGui calls `ReflectionStyleSyncChoice`/`RadiositySyncChoice`/`IvGradePresetSyncChoice`/
`WaterPresetSyncChoice` before draw (`menu_rows.cpp:88-95`); native stepper writes
`NativeBridge_RowSetInt` directly (`menu_native.cpp:573-585`) → stale display/empty custom
snapshots (`menu_presets.cpp:229-300,353,577-581,769-773,1015-1020`). Gap 9: `tab="Shields"`
7 rows (`menu_settings.cpp:436-464`) reachable only via `DrawAdvancedPane` (`menu_sections.cpp:286-287`),
no `"Shields"` section (`menu_sections.cpp:168-170`). Gap 10: no group headers/desc/pills/off
hints natively (`menu_native.cpp:433-442` flat, title-only `:766-768`); ImGui
`menu_rows.cpp:672-685`, `menu_sections.cpp:238-258,333-351,373-395`. Gap 19: `EffectSwitchOn`
invisible natively (`menu_native.cpp:437-439`).

**Design.**
- **Gap 7**: bridge adds `NativeBridge_RowHardOverride(row, eff, n, &why)` and
  `NativeBridge_RowInactiveReason(row)` and `NativeBridge_RowWarnReason(row)` forwarding to
  `menu_core`; `Menu_RowEditKind` unchanged; `MenuActions_RowCanEdit` blocks edit when
  hard-override (returns false; `ApplySettingEdit` returns early; Accept on hard-override opens
  overlay as read-only); draw: `valueDisabled=true`, value = `eff` (effective) in disabled
  colour; inactive rows remain editable, value normal, footer note (ch. 25). Receipt `gate`.
- **Gap 8**: `Menu_SyncChoices()` in `menu_actions` (calls all four sync helpers; they're
  idempotent and cheap) invoked: at top of `BuildCurrentPageItems` (SEH), before Accept/L-R edit
  on any row whose `onEdit` is one of the preset shims, and after reset (ch. 21). Native ENUM
  stepper for `PresetChoice` rows must write `active` incl. `customIndex` and rely on onEdit;
  display uses `PresetChoiceName(pc, idx)` via `NativeBridge_RowEnumName` (already includes
  `Custom`, `menu_presets.cpp:333,549-551,737-739,984-986`). Also remove `IvGradeMaskSet`
  hard-wire from bridge for `RK_MASK` (ch. 12) so future mask rows work.
- **Gap 9**: append to `s_menuSections[]` (`menu_sections.cpp:75-171`): `{ "Shields", "Shields",
  MC_GRAPHICS, "State-integrity shields (Advanced)", -1, NULL }` (generic pane = `DrawRowsForTab
  ("Shields")`); kSectionCount becomes 29 automatically; ImGui sidebar shows it (duplicate access
  kept in `DrawAdvancedPane` — acceptable); native category table adds `"Shields"` to Advanced
  category (or its own entry in category id list); bridge `SectionCount` returns 29; coverage
  receipt `sections=29 rows=363 reachable=363`. Order in sidebar: after Advanced.
- **Gap 10**: bridge exposes `SectionDesc`, `SectionSw`, `EffectSwitchOn` (wrap
  `menu_sections.cpp:373-395`). Native rendering: (a) group headers: when consecutive rows on
  a page differ in `grp`, insert `IK_GROUP_HEADER` row (label = grp, drawn normal colour, no
  value/arrow, non-editable; consumes slot; if page overflows due to headers, pagination still
  10/11 counting headers, `More` handles remainder; header-only pages impossible); (b) section
  desc: footer note fallback (ch. 25 item 8); (c) master switch: section page row order places
  the section's master toggle first — for `EF_*` sections the master row already exists in
  rows (e.g. `smaaEnable`, `ssaoEnable`); for safety prepend a synthetic action? No: rely on
  registry order where master is first row in those tabs (verify in W3 per section, flag any
  section whose master is not first and reorder rows in `menu_settings.cpp` only if harmless to
  ImGui — decision D8: reorder in registry allowed only if ImGui diff is nil/acceptable);
  (d) off hint (gap 19): if `sw>=0 && !EffectSwitchOn(sw)` title suffix not used; instead first
  page footer note `"Effect off: <label> (toggle <row>)"` and value column dimmed for rows
  belonging to the effect (read-only-style disabled colour for values only); receipt
  `[NativeMenu] section=<id> sw=<on|off|none>` first open.
- **Gap 20** (Custom explanation) is ch. 25 note item 5; keep.

**Edge cases / failure behaviour.** `grp==NULL` → treated as `""` no header. Header at page
start = normal; repeated grp collapsed. `SectionSw` out of range → treat -1. `EffectSwitchOn`
SEH → false. Shields rows have `sw -1`. Registry reorder breaks positional category table only
if not id-resolved (ch. 13 fixes).

**Acceptance + receipts.** T26.1 `colorFilter` under PBR: not editable natively, dimmed with
footnote; T26.2 preset rows: open `GTA IV` shows honest `ivGradePreset` name; editing a grade
float flips to `Custom`; T26.3 Shields section has 7 rows editable; T26.4 section with groups
shows headers (e.g. Water/Vehicle); T26.5 turning master off shows footer hint + dimmed values;
T26.6 coverage receipt. Receipts: `[NativeMenu] gate`, `[NativeMenu] section=.. sw=..`,
`[NativeMenu] coverage ...`.

**Hardening.** Header rows are still `IK_*` enum values within `PageItem.kind` bounds; no new
item count; sync helpers SEH-fenced; Shields section addition touches registry only.

---

## Chapter 27 — Gaps 11–16: confirm modal, named configs text entry, discrete steps/hex, ClampMenuRanges, stale rebuild, auto-save

**Goal.** Close gaps 11–16 plus 12/13/17/18/22 details that touch the same seams.

**Current state.** Gap 11: noise preview/regen ImGui-only (`menu_sections.cpp:290-300`,
`GenerateUtilityTexture` `main_config.cpp:3576-3579`), native cycles `NoiseQuality`
(`menu_native.cpp:619-627`). Gap 12: reset-section confirm modal ImGui
(`debugmenu_ui.cpp:1185-1254`). Gap 13: Reload INI/Apply to engine ImGui (`:1160-1180`); native
only Save + auto-persist. Gap 14: named configs combo/input/buttons (`:1258-1313`),
`RefreshCfgList` `:749-771`, `IsValidCfgName` `:773-784`; native page model has no `IK_INPUT`
(`menu_native.cpp:186-194`). Gap 15: discrete steps coarse for wide ints (parity `:236-239`).
Gap 16: keySwitch/keyReload decimal step 5 over 0..512; INI writes hex (`menu_sections.cpp:639-643`).
Gap 17: `ResolvePageRow` returns `"?"` on registry change (`menu_native.cpp:350-361`);
`GetSettingRows` rebuilds on config move (`menu_settings.cpp:1543-1545`). Gap 18:
`ClampMenuRanges` called only from ImGui (`debugmenu_ui.cpp:1069-1071`,
`menu_sections.cpp:405-526`). Gap 22: auto-save every edit (`menu_native.cpp:640`) vs explicit
Save INI.

**Design.**
- **Gap 12 confirm modal**: no modal natively — press-twice confirm (arm `kConfirmArmMs=1500`,
  value shows `Apply?`/`Reset?`), used by preset apply (ch. 20), reset pages (ch. 21), named
  config load, noise regenerate; any selection change / Back / timeout disarms; sounds per
  ch. 15; receipt confirm. ImGui modal unchanged.
- **Gap 14 named configs**: `P:CONFIG` page (reached from Presets page + root) rows: `Save INI`,
  `Reload INI`, `Apply to engine`, `Reset all defaults...`, `Named configs...`, `Open overlay
  (named configs)`, `Back`. `Named configs...` → `PT_NAMED` lists existing config names from
  `RefreshCfgList` (bounded snapshot copied into `static const char*` pointers into existing
  `std::vector<std::string>`? no allocation allowed in page build → bridge returns name by
  index `NativeBridge_CfgNameCount()` / `NativeBridge_CfgNameAt(i)` reading the overlay-owned
  list safely); each row applies with press-twice: `NativeBridge_LoadNamedConfig(name)` →
  existing load path (`loadConfigFile`/`refreshIni`) → `RebuildPage` → persist rules. Text entry
  policy (decision D9): saving a new named config stays overlay (`Open overlay (named configs)`
  sets `debugMenuOpen=1` + one-shot request `Overlay_RequestPane(PANE_CONFIGS)`); a
  character-grid native entry page (12 slots: A–Z 0–9 _ - . DEL DONE; page state `char
  s_nameBuf[32]`) is W5 stretch, only if overlay round-trip proves annoying — never ship a
  broken grid in W3. Validate names with `IsValidCfgName` (`debugmenu_ui.cpp:773-784`).
- **Gap 15 discrete steps**: ch. 11 tables add per-key overrides; remaining coarseness closed
  by step=1 for wide ints (`vehPBRLayers`, `keySwitch`, `keyReload`, `trailsLimit/Intensity` 5)
  and Accept→overlay precise entry for exact values; document "no native slider" (art).
- **Gap 16 hex hotkeys**: `Menu_RowIsHexKey` for `keySwitch`, `keyReload`; format `0x%X`; step
  1; display width 5 chars; `0x1FF` etc.; persist via existing `MenuWriteMissingIniKeys` hex
  writer untouched.
- **Gap 17 stale page rebuild**: bridge `NativeBridge_Generation()` incremented when
  `GetSettingRows()` rebuilds (wrap `GetSettingRows` in `menu_settings.cpp` or compare
  `size()`+`config` pointer in bridge cache); native stores `g_pageGen`; in draw and input
  hooks: if `NativeBridge_Generation()!=g_pageGen` → `RebuildPage()` (input hook only; in draw
  hook just skip page draw? safer: if mismatch in draw, restore slot 4 backup? No — registry
  change does not alter item count; re-resolve rows lazily via key guard and rebuild at next
  input): set `g_pageNeedsRebuild=1`; input hook rebuilds before handling, keeps cursor
  clamped; receipt `[NativeMenu] registry rebuild rows=<n> old=<n>`; also `OpenNativeRoot`
  records generation.
- **Gap 18 clamps**: `Menu_EditRow` calls `ClampMenuRanges()` after `FinishRowEdit` (inside SEH);
  also call once on `OpenNativeRoot` and before persist; `saveConfigTo` clamps stay backstop.
  Cost: full-config clamp per edit (as ImGui does per frame while open).
- **Gap 13 Reload/Apply actions**: `MenuReloadIni()` = existing overlay reload path
  (`reloadAllInis`/`readIni(currentConfig)` + `refreshIni` + `resetValues`, verify in W3 against
  `debugmenu_ui.cpp:1160-1170` body) → `RebuildPage()` + `Menu_SyncChoices()`; `MenuApplyToEngine()`
  = `resetValues()`; both receipts `[NativeMenu] reload ok`, `[NativeMenu] apply_engine`.
- **Gap 22 auto-save**: ch. 16 policy (dirty + 5s idle + flush on close + explicit save);
  `IK_SAVE` calls `Menu_PersistCurrentSlot()` immediately and clears dirty; root/preset/config
  pages show Save state note `(saved|unsaved)`? optional footer; receipt `save`.

**Edge cases / failure behaviour.** Named config list empty → `(no saved configs)` read-only
row. `IsValidCfgName` false for a listed name (legacy) → skip row + log once. Reload INI with
unsaved dirty edits → flush first (or discard? Decision D10: flush first so user edits are not
lost silently; footer note). `ClampMenuRanges` SEH → ignored (persist clamps remain).

**Acceptance + receipts.** T27.1 two-step confirms for preset/reset/noise/load; T27.2 hex keys
display `0x..` and step 1; T27.3 `vehPBRLayers` steps 1; T27.4 slot switch in overlay while
native page open → page rebuilds with new keys; T27.5 edit to out-of-range via overlay then
native page shows clamped; T27.6 save dirty→idle 5s writes INI; T27.7 Reload INI restores file
values on page. Receipts per schema.

**Hardening.** No allocation in config list bridge (return pointers to existing storage,
bounds-checked); generation counter POD static; confirm state POD static reset on page change;
SEH on reload/load.

---

## Chapter 28 — Gaps 17–22: remaining parity gaps + complete 22-gap closure list

**Goal.** Finish gaps 17–22 (17 stale rebuild, 18 clamps, 19 ON/OFF state, 20 Custom semantics,
21 read-only diagnostics counters, 22 auto-save semantics) and give every one of the 22 gaps a
one-line disposition.

**Current state (detail for the six).**
- 17 stale guard only `"?"` (`menu_native.cpp:350-361`; `menu_settings.cpp:1543-1545`) → ch. 27
  (generation rebuild).
- 18 `ClampMenuRanges` bypassed natively (`menu_sections.cpp:405-526`; `debugmenu_ui.cpp:1069-1071`)
  → ch. 27 (`Menu_EditRow` + page open).
- 19 section-switch ON/OFF invisible natively (`menu_sections.cpp:373-395`; `menu_native.cpp:437-439`)
  → ch. 26 (footer hint + dimmed values).
- 20 preset "Custom" semantics unexplained natively (`menu_presets.cpp:219-227,333,549-551,
  737-739,984-986`) → ch. 25 note item 5 + ch. 20 description.
- 21 read-only diagnostics rows lack live counters: ImGui draws `RK_NONE` rows read-only with
  notes (`shadowStateProbe` `menu_settings.cpp:591-600`, `hudSpriteFix` `:1498-1504`); native
  shows value `[RO]` and opens overlay (`menu_native.cpp:1026-1029,793-796`). Design: W3
  footer note reason (ch. 25) + W4 diagnostics page live counters (ch. 24); rows themselves
  remain read-only and Accept opens overlay. Additional: any `RK_NONE` row whose note references
  a live diagnostic gets its live value in the footer when possible — keep scope to diagnostics
  page (authoritative) and row note text otherwise.
- 22 auto-save vs explicit Save → ch. 16 + ch. 27 (dirty/5s flush).

**Design — 22-gap closure table (single source for W6 audit).**

| # | Gap (parity report §3) | Disposition | Chapter / wave |
|---:|---|---|---|
| 1 | Presets pane missing | Presets page (17 names, desc, press-twice apply) + P:CONFIG | ch. 20 / W2 |
| 2 | Per-row reset-to-default | Reset page per section + footer default + Reset all | ch. 21 / W2 |
| 3 | Search / filter / changed-only | Changed page + filter presets (no native text search) | ch. 22 / W2 |
| 4 | INI Keys / All Settings coverage | W2 overlay actions; W4 native sorted read-only pages | ch. 23 / W2+W4 |
| 5 | Live diagnostics / effective summary / Forward+ stats | W4 diagnostics pages (effective, perf, noise) | ch. 24 / W4 |
| 6 | Tooltips/notes/gate reasons | Left footer note line + priority builder | ch. 25 / W2 |
| 7 | Inactive/hard-override gating not mirrored | Core `RowHardOverride`/`RowInactiveReason` + dim/block | ch. 26 / W3 |
| 8 | PresetChoice combos un-synced | `Menu_SyncChoices()` on build/edit/reset; remove mask hard-wire | ch. 26 / W3 |
| 9 | `Shields` tab unreachable | New `MenuSection` id `"Shields"` (29th) | ch. 26 / W3 |
| 10 | Group headers/desc/pills/off hints | Header rows, desc footer, master-first, off hint | ch. 26 / W3 |
| 11 | NOISEQ preview/regenerate | Noise page: status + Regenerate action; preview in overlay | ch. 24, 27 / W4 |
| 12 | Confirmation modal for section reset | Press-twice arm/confirm (no modal) | ch. 21, 27 / W2–W3 |
| 13 | Apply-to-engine / Reload INI actions | `P:CONFIG` actions via `menu_actions` | ch. 27 / W3 |
| 14 | Named configs (save/load/text name) | Load/apply list natively; save/name via overlay (grid W5) | ch. 27 / W3 |
| 15 | Continuous numeric adjustment | Step tables + precise entry overlay fallback | ch. 11, 27 / W1+W3 |
| 16 | Hotkey hex input/display | Hex format + step 1; capture via overlay | ch. 11, 27 / W1+W3 |
| 17 | Config slot switch stale guard | Registry generation rebuild, clamped cursor | ch. 27 / W3 |
| 18 | Menu-side clamps not run | `ClampMenuRanges()` after edit + page open + pre-persist | ch. 27 / W3 |
| 19 | Section-switch ON/OFF invisible | `EffectSwitchOn` bridge; footer hint + dimmed values | ch. 26 / W3 |
| 20 | Preset "Custom" semantics unexplained | Footer note + preset page description | ch. 25, 20 / W2 |
| 21 | Read-only diagnostics lack live counters | Live counters on diagnostics page; row notes in footer | ch. 24, 25 / W4 |
| 22 | Auto-save vs explicit Save INI | Dirty + 5 s idle flush + flush on close + explicit Save | ch. 16, 27 / W3 |

Closure rule: gap is closed only when its T-row (ch. 19 matrix) passes in a runtime lane and
the receipt `[NativeMenu] coverage ...` line is present in the report.

**Edge cases / failure behaviour.** If W4 slips, gaps 4/5/11/21 keep their W2 overlay-action
fallback (closed as "overlay fallback" with explicit disposition note, not silently open).

**Acceptance + receipts.** T28.1 all 22 rows have a disposition and a passing T-row; T28.2 W6
grep audit shows no orphan gap references in code comments.

**Hardening.** Closure table is the only gap tracker; do not renumber gaps (parity report §3 is
authoritative).

---

## Chapter 29 — Refactor waves W0–W6 + dependency graph + file collision map

**Goal.** Sequence work so each wave builds green and is independently revertible.

**Current state.** Whole menu family uncommitted (`git status --short` ch. 1); baseline HEAD
`24d911a` (`2026-12-17`); last native build green `polish.md:94-101` (2,971,136 bytes).

**Design — waves.**

| Wave | Scope | Files (write) | Exit criteria |
|---|---|---|---|
| **W0** | Shared core extraction; ImGui behaviour byte-identical | new `menu_core.h/.cpp`, `menu_actions.h/.cpp`; edit `menu_internal.h`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_sections.cpp`, `menu_presets.cpp`, `debugmenu_ui.cpp`, `main_config.cpp`, `main_internal.h`, `build/skygfx.vcxproj(.filters)` | builds; ImGui menu opens; defaults audit log identical; `IniPathForSlot` moved (decl `main_internal.h`, defined `main_config.cpp`); no native TU changed |
| **W1** | Native adopts core via bridge: delete `KeyStep`/`FormatRowValue` duplication, use `Menu_FormatValue`/`Menu_StepForRow`, generic mask write, canonical `Menu_RowEditKind`; add generation counter + bridge wrappers listed ch. 9/26 | `menu_native.h`, `menu_native_bridge.cpp`, `menu_native.cpp` | native build; receipts unchanged; T11 checks; ImGui untouched |
| **W2** | Gaps 1,2,3,6 (+ overlay actions for 4/5): Presets page, reset page, changed/filter, footer notes, P:CONFIG stub | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`, `menu_actions.*`, `menu_core.*`, small `menu_sections.cpp` (desc/sw accessors) | T20/T21/T22/T25 pass; coverage receipt 356+ |
| **W3** | Gaps 7–10, 12–19, 22 (ch. 26–28): dimming, sync, Shields, headers/desc/pill, press-twice confirm, configs load, hex/steps, clamp, rebuild, auto-save; add 29th section | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`, `menu_sections.cpp` (Shields + maybe master-first order), `menu_core.*`, `menu_actions.*`, `debugmenu_ui.cpp` (named-config accessors only) | coverage 363/363 reach; T26/T27 pass |
| **W4** | Info/diagnostics pages (ch. 23/24 full native versions) | `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_core.*` (summary builder), `menu_actions.*` (noise regen wrapper) | T23/T24 pass |
| **W5** | Polish/art/input: `[RO]` marker removal decision, sounds/confirm UX, title/desc audit, footers, controller/wheel test, `+` glyph check/fallback, optional letter-filter/native name grid | `menu_native.cpp`, `menu_core.h` constants, `menu_actions.cpp` | screenshots art pass; T5/T14/T15 pass |
| **W6** | Docs + tests: receipts schema, T-matrix, coverage audit, reports, Part B handoff | `docs/reports/native-menu-*.md`, `docs/plans/native-menu-perfection-plan/*`, `tools/` only if test helper needed | all T-rows pass; closure table verified; docs updated |

**Dependency graph:** `W0 → W1 → W2 → W3 → W4 → W5 → W6` (strict chain for shared files;
within a wave, lanes may run in parallel only on disjoint files; W4 depends on W2 page model,
W5 depends on W3 runtime receipts; docs lanes can draft Part B in parallel from W1 onwards).

**File collision map (one writer per file per wave).**

| File | W0 | W1 | W2 | W3 | W4 | W5 | W6 |
|---|---|---|---|---|---|---|---|
| `menu_core.h/.cpp` | ★new | reuse | edit | edit | edit | edit | — |
| `menu_actions.h/.cpp` | ★new | — | edit | edit | edit | edit | — |
| `menu_internal.h` | edit | — | — | — | — | — | — |
| `menu_settings.cpp` | edit | — | — | maybe (master order) | — | — | — |
| `menu_rows.cpp` | edit | — | — | — | — | — | — |
| `menu_presets.cpp` | edit | — | — | — | — | — | — |
| `menu_sections.cpp` | edit | — | edit | edit | — | — | — |
| `debugmenu_ui.cpp` | edit | — | edit (accessors) | edit | — | — | — |
| `main_config.cpp`/`main_internal.h` | edit | — | — | — | — | — | — |
| `menu_native.h` | — | edit | edit | edit | edit | edit | — |
| `menu_native_bridge.cpp` | — | edit | edit | edit | edit | edit | — |
| `menu_native.cpp` | — | edit | edit | edit | edit | edit | — |
| `build/skygfx.vcxproj(.filters)` | edit | — | maybe | — | — | — | — |
| `docs/reports/native-menu-*.md` | — | — | report | report | report | report | edit |

**Edge cases / failure behaviour.** W0 must not change any output strings; if a shared
helper's ImGui behaviour changes, keep the ImGui wrapper and add the core primitive alongside
(duplicate temporarily, never regress overlay). Any wave that fails build reverts only its own
files (all uncommitted baseline → snapshot first, ch. 30).

**Acceptance + receipts.** Each wave: build exit 0, deploy size/mtime recorded, receipts
excerpt, T-rows cited. W0 golden diff note in report.

**Hardening.** No wave touches `presets_table.cpp`, `presets_vanilla.cpp`, `presets.cpp`
(definitions), `kKeyDefaults`, or ImGui theme files.

---

## Chapter 30 — Risk register + rollback protocol + non-regression rules

**Goal.** Make the work safe to attempt: risks, rollback, hard non-regression rules.

**Current state.** No git baseline for the menu family (`git status --short`: 11 untracked
`menu_*/presets_*` files + 3 modified tracked files); HEAD `24d911a`. Last runtime proof of
native pages absent (`polish.md:102-105`); all runtime items T2 from static analysis. Disk:
`E:` 112G total, 3.4G free (98% used) at 2026-12-25 16:0xZ. Build kills running game
(`polish.md:97-99`).

**Risk register.**

| # | Risk | Likelihood | Impact | Mitigation |
|---:|---|---|---|---|
| R1 | No rollback baseline (untracked family) | High | High | W0 first action: git commit of menu family or timestamped copy of `src/core/menu_*`, `presets_*`, `debugmenu_ui.cpp`, `presets.cpp`, `gta.cpp`, `main_config.cpp`, `main_hooks.cpp`, `main_internal.h`, `build/*.vcxproj*` to temp dir; record `sha256sum`; never proceed without it |
| R2 | ImGui menu broken by core extraction | Med | High | W0 keeps ImGui wrappers; golden default-audit log compare; runtime open test |
| R3 | Hook site drift (SilentPatch/MoonLoader) | Low | Med | byte verify; fail-closed install receipt; never patch unverified |
| R4 | Slot-4 corruption / crash between backup and restore | Low | High | restore on every non-GO_BACK transition + draw safety + stale guard; verify diff=0; never write table base |
| R5 | `Config` defaults/`legacyFaithful` semantics changed | Low | High | non-regression rule 3; no edits to `kKeyDefaults`/presets/vanilla baseline |
| R6 | Runtime-only defects (arrow/helper/cache/sounds) surface late | High | Med | W1/W2 runtime lane with screenshots + log receipts before gap work |
| R7 | Disk full on `E:` during saves/dumps | Med (3.4G free) | Med | require >500 MB free before tests; delete `*.dmp` after triage (not blindly); backups to temp on `C:` |
| R8 | Positional category map breaks on section insert | Med | Med | id-resolved categories in W1/W3 + validation log |
| R9 | Bridge/registry stale pointer after slot switch | Med | Med | generation rebuild (ch. 27); key-guard already in place |
| R10 | Auto-save writes half-edited state to INI | Med | Med | dirty/5 s/debounce; backup INI before tests; flush on close; never in draw |
| R11 | Scope creep into native text input/search | Med | Med | decisions D5/D9; overlay fallback; grid only W5 optional |
| R12 | Parallel lane write conflicts | Med | Med | file collision map (ch. 29); one writer per file per wave |

**Rollback protocol.**
1. Before every wave: baseline snapshot (R1) + INI backup; record `git status --short` output.
2. If build fails or runtime crash: revert only the wave's files from snapshot (per-file copy
   or `git checkout -- <file>` for tracked; copy back untracked); rebuild; verify
   `[NativeMenu] stage2b installed` or ImGui opens.
3. Per-wave commit recommended once green (W0..W6 each), so `git revert <hash>` is the
   rollback unit.
4. Emergency disable without revert: rely on fail-closed install (break byte-verification? no —
   never edit exe); safer: `NativeMenu_Install` already logs FAILED and installs nothing if
   precheck fails; a one-line temporary `return;` at top of `NativeMenu_Install` may be used
   only in a dev build with a logged receipt `[NativeMenu] stage2b DISABLED (dev)` and must be
   removed before merge.
5. Restore INI(s) from backup; relaunch; check `skygfx_dbg.log` for clean install.
6. Report incident with log excerpt + which contract (ch. 17/18) was violated.

**Non-regression rules (invariant, every lane).**
1. Never break the ImGui menu: it must open, render, save INI, and remain the full editor.
2. Never change defaults: `kKeyDefaults`, `presetConfigs[]`, `presetNames[]`,
   `ApplyVanillaBaseline`, `legacyFaithful` default OFF and memory-only overrides.
3. Never write `0x8CE008` as a pointer; only in-place slot-4 (and screen 27 rows 7/8) writes
   with backup/restore; keep trailing zero slots.
4. Never patch unverified hook sites; keep byte verification and the 3-hook failure coupling.
5. Never call `saveConfig()` or `CMenuManager::SaveSettings` for SkyGFX settings; only
   `IniPathForSlot`+`saveConfigTo`+`MenuWriteMissingIniKeys`.
6. Never add new INI keys, new GXT keys, new sprites/fonts, or animations/fades to native pages.
7. Backup all INI files before any runtime test; require free space on `E:` > 500 MB (current
   free 3.4G — watch it; clean own dumps only).
8. Never write outside the lane's named scope (this plan's Part A lane wrote only this file;
   code lanes touch only listed wave files).
9. Never leave `dbglog` unthrottled inside hooks/draw; failures once, actions throttled.
10. Never leave a gap "fixed by deleting the row": registry rows are the user contract.

**Open decisions (kept here so Part B can amend without rewriting Part A).**

| # | Decision | Default in this plan | Owner |
|---:|---|---|---|
| D0 | R14 verbatim quote ("like the rest of the program") | Treat as R1+R2+R6; do not quote | user/orchestrator |
| D1 | Native auto-save policy | dirty + 5 s idle + flush on close + explicit Save | W2 lane / user |
| D2 | Accept on INT/FLOAT = overlay precise entry | keep current behaviour | W1 lane |
| D3 | Swallow navigation while overlay open | yes (hook entry check) | W1/W5 |
| D4 | Root layout 10 content + Back at 400; Save/Reload/Apply on P:CONFIG | adopt | W2 |
| D5 | No native typed search; filters + changed page + overlay | adopt | W2 |
| D6 | Letter-bucket filter | optional W5 | W5 |
| D7 | Drop `[RO]` text marker, use disabled colour + footer reason | propose drop, screenshot check | W5 |
| D8 | Master-first row order edits in `menu_settings.cpp` | only if section master not first; nil ImGui diff | W3 |
| D9 | Named-config text entry: overlay fallback now, grid W5 optional | adopt | W3/W5 |
| D10 | Reload INI while dirty flushes first | adopt | W3 |
| D11 | Contact sound for custom confirm (HIGHLIGHT/SELECT/ERROR) | adopt ch. 15 | W3 |
| D12 | New `menu_core.*`/`menu_actions.*` file names and ownership table | adopt ch. 9 | W0 |

**Acceptance + receipts.** T30.1 snapshot/backup recorded before W0; T30.2 each wave report
includes rollback instructions and invariant checklist; T30.3 `E:` free space >500 MB at every
test start.

**Hardening.** This chapter is the release gate; a lane report missing the invariant checklist
or backup evidence is not mergeable.

---

*End of Part A (chapters 1–30). Part B (31–100) continues from these contracts: real-time
verification lanes, Quick page contents, art audit screenshots, and long-tail row polish.*


# Part B — Chapters 31–70

Scope: `docs/plans/native-menu-perfection-plan/part-b-ch31-70.md` only (docs lane; no code edits, no build).
Derived from: `docs/reports/native-menu-feature-parity.md` (section/row/kinds/gates/onEdit table),
`docs/reports/native-menu-page-map.md` (page splits), `docs/reports/native-menu-art-direction.md`
(geometry, fonts, palette, 12-slot table), `docs/reports/native-menu-vanilla-conventions.md`
(vanilla exe contract), `docs/reports/native-menu-polish.md` (Stage 2b state), plus source re-read of
`src/core/menu_sections.cpp` (`s_menuSections[]:75-171`), `src/core/menu_settings.cpp` (`BuildSettingRows`
`271-1528`) and `src/core/menu_native.cpp` (page builder `305-448`, edit path `495-649`, draw `651-824`).

Legend: **[V]** verified in the cited source/report at this snapshot; **[S]** plan decision specified by this
part (implementation choice, not a claim about existing code). Row kinds are the `RowKind` enum
(`menu_internal.h:37-50`): BOOL/BOOL8/INT/FLOAT/ENUM/MASK/S(STATIC)/N(NONE)/STB/STF/NOISEQ/INIINT.

Global invariants that every section chapter inherits (stated once):
- Pages are built from `GetSettingRows()` filtered by `row.tab == section.id`, in registry order
  (`menu_native.cpp:420-447`) — never a hard-coded key list; page splits below are the arithmetic result of
  that order at this snapshot.
- 12-slot geometry: rows at `X=57`, `Y=100+30*i` (`kRowFirstY=100`, `kRowStepY=30`, `menu_native.cpp:64-66`);
  more than 11 remaining rows ⇒ 10 rows + `More >` (slot 10, Y=400) + `Back` (slot 11, Y=430);
  otherwise N rows + `Back` at slot N (Y=100+30N). Every row is `TI_OPTION(12)` / custom action 102;
  `More >` and nav rows are `MENU_ACTION_MENU(5)` / `TI_ENTER(11)` centred `X=320`; `Back` is
  `MENU_ACTION_BACK(2)` / `TI_ENTER(11)` centred (`menu_native.cpp:880-921`; art-direction §6).
- Value formatting (`FormatRowValue`, `menu_native.cpp:451-485`): BOOL/BOOL8/MASK → `ON`/`OFF`; ENUM → name
  only (wraps, includes virtual `Custom`); INT/FLOAT/NOISEQ/RO → `NativeBridge_RowValueStr` (`%d`, `%g`,
  `"32 px (q=0)"`, `n/a`); read-only rows also get ` [RO]` and `kColTextDisabled (14,30,47)`
  (`menu_native.cpp:487-493,793-796`). Accept on numeric/RO rows opens the ImGui overlay (`1026-1029,1042-1044`).
- Every edit = raw write via bridge, `NativeBridge_FinishRowEdit(row,1)` (`onEdit` → `resetValues()`),
  SEH fence, then auto-persist `IniPathForSlot → saveConfigTo → NativeBridge_MenuWriteMissingIniKeys`
  (`menu_native.cpp:634-640,547-555`).
- Gates: `RowHardOverride` (PBR colour filter) → control disabled; `RowInactiveReason` (24 `RowGate` bits,
  `menu_settings.cpp:13-39,1841-1916`) → dimmed but editable; `RowWarnReason` is always NULL
  (`menu_settings.cpp:1922-1927`); `RowIsGrey` = STATIC/STATICB/STATICF/NONE/INIINT (`2243-2247`).
- Restart-tagged keys (`RowNeedsRestart`, `menu_rows.cpp:268-283`): `disableClouds`, `disableGamma`,
  `fixPcCarLight`, `privateHooks`, `forceWindShader`, `transparentLockon`, `fixShadows`,
  `fixShadowDecalBias`, `fixShadowNearPlane`, `explicitBuildingPipe`, `forwardPlusFallback`,
  `qualityPreset`, `treeWind`.
- Preset-choice rows (`radiosityType`, `waterPreset`, `ivGradePreset`, `reflectionStyle` ×2) are menu-local
  `PresetChoice` state, never saved (`parity §1.2`); each page containing one must call its `*SyncChoice`
  helper before build (§Chapter 69).

---

## Chapter 31 — Navigation & page-tree spec

- **Tree.** ROOT (`PT_ROOT`, title `SkyGFX+`) → category pages (`PT_CATEGORY`) → section pages
  (`PT_SECTION`, paginated) → transient pages added in ch60–66 (Shields section, Presets, Changed, Info,
  Diagnostics, Confirm). Current code has 7 categories, 28 sections, 356 reachable rows
  (`menu_native.cpp:305-322`; parity Headline).
- **Final ROOT layout [S]** (12-slot cap; supersedes `menu_native.cpp:363-370`): 8 category rows
  (`Main`, `General`, `PostFX`, `Water & World`, `Vehicle & Peds`, `Lighting & Shadows`, `Advanced`,
  `Shields`) + `Presets` + `Changed (N)` + `Save INI` (11 content) + `Back` at slot 11 (Y=430).
  `Open overlay (full)` moves to the Diagnostics page (ch65) and stays as the empty-section fallback.
- **Category map [V]** (`kCat_*`, `menu_native.cpp:305-322`): `Main`{section 0} · `General`{1} ·
  `PostFX`{2..17, 16 sections} · `Water & World`{18,19,20,22} · `Vehicle & Peds`{21,25} ·
  `Lighting & Shadows`{23,24,26} · `Advanced`{27} · **[S]** `Shields`{28 virtual}.
- **Category page titles** = category name verbatim (`g_pageTitle = kCats[cat].name`, `menu_native.cpp:391`).
  `PostFX` has 16 sections ⇒ 2 pages: P1 = SMAA, SSAO, Depth of field, Bloom, Motion blur, God rays,
  Sun shafts, Height fog, Tonemap, Film grain (10) + `More >` + `Back`; P2 = Colour filter, GTA IV,
  Screen-space SSS, Radiosity, Pipe chain / SSR, VCS trails (6) + `Back`. All other categories fit 1 page
  (Main 1, General 1, Water & World 4, Vehicle & Peds 2, Lighting & Shadows 3, Advanced 1, Shields 1).
  `More >` on a category page pushes a copy of the page state with `rowOffset = end` and `parentItem = 10`
  (`menu_native.cpp:407,941-952`).
- **Section page titles** = `s_menuSections[i].label` verbatim (`menu_native.cpp:418`; labels table in ch32–59).
  **Continuation-title decision [S]:** the title stays the section label on every page; continuation pages
  are entered only through a `More >` row (no `(2/5)` suffix — the vanilla title slot has no counter
  convention; art-direction §6 allows only the literal title). The `More >` row is the sole "there is more"
  signal and its target page carries the same title.
- **Cursor memory [V]:** each pushed page stores `parentItem` (index of the row that opened it); `PopPageState`
  restores it so popping from a section lands on the category row, and popping from a `More >` page lands on
  the `More >` row (`menu_native.cpp:181,292-303,946,961,976,1116-1122`). Fresh pushes set item 0
  (`949,964,979`). Stack depth bounded 16 (`parity §3` notes `g_pageStack[16]`).
- **Empty / RO handling:** a section with 0 matching rows adds the fallback row `Open overlay (full)`
  (`menu_native.cpp:445-446`); read-only rows stay selectable, draw disabled value + ` [RO]`, Accept opens
  the overlay (ch. 64/66 define the exception for synthetic info rows). A section whose master switch is off
  is not filtered or hidden: rows stay editable, and the off-state is shown per-row by `RowInactiveReason`
  dimming (ch. 67 footer text) plus [S] the section label suffixed ` (off)` in the category list.
- **Title strings (drawn literal, not GXT):** ROOT `SkyGFX+` (`kRootTitle`, `menu_native.cpp:44`); categories
  as above; sections by label; Presets `Presets`; Changed `Changed (N)`; INI Keys `INI Keys`; All Settings
  `All Settings`; Effective `Effective`; Diagnostics `Diagnostics`; Confirm `Confirm`. The `+` glyph in
  FONT_GOTHIC is unverified (art-direction Gaps) — fallback spelling `SKYGFX PLUS` behind a constant.
- **Page arithmetic at this snapshot [V-derived]:** 50 section pages with Shields (49 without): Main 5,
  General 3, Colour filter 2, GTA IV 3, SSS 2, Water 4, Vehicle 3, Vegetation 2, Lighting & Sky 2, Shadows 2,
  Advanced 4, Shields 1, and 1 page each for the other 17 sections. Plus 1 ROOT + 8 category pages.
- **Acceptance:** every category opens; every section title matches `s_menuSections[i].label`; each
  continuation page opens via `More >` and Back returns to the `More >` row; no page exceeds 12 items.
- **Hardening:** title pointers must outlive the draw (`g_pageTitle` points to registry literals or a static
  buffer for dynamic titles); `AddItem` enforces the 12-item cap (`menu_native.cpp:326`); category→section
  maps keep `unsigned char` indices (29 sections still fit).

---

## Chapter 32 — Section — Overview (Main)

- **Section:** id `Main` · label `Overview` · category `Main` (slot 0) · master switch none (`sw=-1`,
  `menu_sections.cpp:79-81`) · pane `DrawMainPane` (`debugmenu_ui.cpp:924-982`; its Presets block moves to ch61).
- **Inventory (49):** BOOL 36 · INT 3 (`pipelineOverride`, `gta5Mode`, `fireFxMaxPuffs`) · ENUM 8
  (`pipeline`, `buildingPipe`, `vehiclePipe`, `waterStyle`, `colorFilter`, `infraredVision`, `nightVision`,
  `fireFxTier`) · STATIC 1 (`gamePreset`) · NONE 1 (`qualityPreset`) ⇒ 47 editable / 2 read-only.
- **Groups (registry order; pages stay flat — no group-header rows [S]):** Unified pipeline (4) ·
  Rendering pipes (5) · Effects (21) · Effects - particles (7) · Rendering features (9) · State integrity (3).
- **Native pages (5):** P1 `Overview` = pipeline, pipelineOverride, qualityPreset, gamePreset, buildingPipe,
  vehiclePipe, waterStyle, colorFilter, gta5Mode, ssaoEnable + `More >` + `Back`; P2 = smaaEnable, fxaaEnable,
  godRaysEnable, heightFogEnable, motionBlurEnable, doRadiosity, radiosityEnable, colorFilterEnable,
  ivGradeEnable, grainEnable + `More >` + `Back`; P3 = sssEnable, sssPostProcessEnable, vcsTrails,
  pipeChainEnable, waterParallaxEnable, sunGlare, infraredVision, nightVision, neoWaterDrops, neoBloodDrops
  + `More >` + `Back`; P4 = effectsEnable, fireFxEnable, smokeFxEnable, emberFxEnable, fireFxTier,
  fireFxMaxPuffs, fireFxHalfRes, normalMapEnable, normalBufferEnable, detailMaps + `More >` + `Back`;
  P5 = buildingPBRWetGGX, noiseDetail, dualPass, ps2Modulate, usePCTimecyc, gpuParticlesEnable,
  texAlphaClassify, stateBaselineEnable, defaultCbShaderHygiene (9) + `Back`.
- **Stepper/format:** `pipeline` wraps `PBR, PS2, Xbox, Mobile, GTAIV, GTA5`; `buildingPipe`
  `PS2, Xbox, GTAIV, PBR, Vanilla`; `vehiclePipe` 12 names (`menu_settings.cpp:181-183`); `waterStyle`
  `Xbox, IV, V`; `colorFilter` `None, PS2, PC, Mobile, III, VC, VCS, GTAIV, Modern`; `infraredVision`/
  `nightVision` `PS2, PC`; `fireFxTier` `Off (0)…Raymarch (3)`; `pipelineOverride` −1..4 step 1;
  `gta5Mode` 0..1 step 1 (INT → `0`/`1`); `fireFxMaxPuffs` 16..1024 step 16 (`kIntKeySteps`,
  `menu_native.cpp:505`); BOOL rows ON/OFF.
- **Gates:** `colorFilter` `RG_COLORFILTER` — inactive while `colorFilterEnable=0`, **hard override** under
  PBR (`Modern (8)`, disabled; `menu_settings.cpp:1823-1831`); `sunGlare` `RG_SUNGLARE` (needs build hook);
  `neoWaterDrops` `RG_NEODROPS`; `fireFxEnable/smokeFxEnable/emberFxEnable/fireFxTier/fireFxMaxPuffs/
  fireFxHalfRes` `RG_EFFECTS_FX`; `normalMapEnable` `RG_NORMMAP_PLG`; `texAlphaClassify` `RG_TEXALPHA`
  unless `buildingPipe=BUILDING_PBR` or `vehiclePipe=CAR_MODERN`. `qualityPreset` carries the RESTART flag.
- **onEdit shims:** `pipeline`→`ApplyPipelineFromMenu`; `pipelineOverride`→`ApplyPipelineOverrideFromMenu`;
  `gta5Mode`→`Gta5ModeRowEdit`; `colorFilterEnable`→`cfEnableRowIntent` (mirror row `menu_settings.cpp:827`).
  `buildingPipe`/`vehiclePipe` have `onEdit=NULL` (raw pipe edit only — footer must say so).
- **Notes/footer:** `pipeline` remap note, `pipelineOverride` `-1 = off…`, `qualityPreset` LOAD-TIME ONLY,
  `gamePreset` "written by the Style combo / presets", `waterParallaxEnable` "rest of the water look lives on
  the Water page", `fireFx*` "inert" notes, `gpuParticlesEnable` wake-foam note.
- **Acceptance:** ROOT slot 0 → `Overview`; 5 pages with the row lists above; last row of P5 at Y=370 with
  Back at Y=400; changing `pipeline` writes the slot INI and logs `[NativeMenu] set key=pipeline value=…`;
  under PBR `colorFilter` is disabled and reads `Modern (8)`; `qualityPreset`/`gamePreset` show `[RO]`.
- **Hardening:** derive page order from the registry on every rebuild; after a `pipeline`/`buildingPipe`
  edit that flips the PBR lock, no cached dim state may survive (recompute per frame); `fireFxMaxPuffs`
  clamped 16..1024 by the stepper.

---

## Chapter 33 — Section — PC Quality-of-Life (General)

- **Section:** id `General` · label `PC Quality-of-Life` · category `General` (slot 1) · switch none ·
  generic pane · desc: PC-parity fixes, vanilla profile (`menu_sections.cpp:82-85`).
- **Inventory (24):** BOOL 11 · BOOL8 1 (`fixPcCarLight`) · INT 2 (`transparentLockon`,
  `reflectionMsaaLevel`, the latter carrying `onEdit`) · FLOAT 5 (sun ×4, `edgeSmoothStrength`) · ENUM 3
  (`treeFx`, `reflectionStyle`, `coronaZtest`) · NONE 2 (`qolVanillaProfile`, `hudSpriteFix`) ⇒ 22 editable /
  2 read-only.
- **Groups:** PC Quality-of-Life (2) · QoL: Sun, glare & sprites (7) · QoL: Vegetation & trees (5) ·
  QoL: Reflections & startup patches (6) · QoL: Building shading (2) · QoL: HUD & interior (2).
- **Native pages (3):** P1 = vanillaMode, qolVanillaProfile, sunGlare, sunCoronaIntensity, sunCoreIntensity,
  sunStreakIntensity, sunStreakSize, cutsceneGlareFix, pointLightSpriteFix, grassFixPlacement + `More >` +
  `Back`; P2 = grassBackfaceCull, grassAddAmbient, treeFx, treeWind, mirrorDistortionFix, reflectionMsaaLevel,
  reflectionStyle, coronaZtest, fixPcCarLight, transparentLockon + `More >` + `Back`; P3 = edgeSmooth,
  edgeSmoothStrength, interiorAmbientFix, hudSpriteFix (4) + `Back`.
- **Stepper/format:** sun floats 0..2 step 0.05; `edgeSmoothStrength` 0..4 step 0.05; `treeFx` ENUM
  `Off (0), PC (1), PC+ (2), Console (3)`; `reflectionStyle` ENUM over `s_reflStyleNames` including `Custom`
  (`PresetChoice`, menu-local); `coronaZtest` ENUM base −1 `- (leave alone), PS2 (disable z-test),
  PC (force z-test)`; `reflectionMsaaLevel` 0..8 step 2 + `MsaaLevelRowEdit` snap 0/2/4/8;
  `transparentLockon` 0..1 step 1; `fixPcCarLight` BOOL8 ON/OFF; `vanillaMode` ON/OFF (menu-local
  `s_vanillaMode`, not saved — `parity §1.2`).
- **Restart flags:** `treeWind`, `fixPcCarLight`, `transparentLockon` (`menu_rows.cpp:272-278`).
- **Gates:** `sunGlare` `RG_SUNGLARE` only. `qolVanillaProfile`, `hudSpriteFix` grey (`[RO]`).
- **onEdit shims:** `vanillaMode`→`vanillaModeRowEdit` (snapshot/apply of the vanilla profile);
  `treeFx`→`treeFxRowEdit`; `reflectionMsaaLevel`→`MsaaLevelRowEdit`; `reflectionStyle`→
  `ReflectionStyleRowEdit` (depends on `ReflectionStyleSyncChoice` — call before page build).
- **Footer:** `vanillaMode` master-switch note; `qolVanillaProfile` "Every fix row OFF and every mode row at
  Default = unmodified PC behaviour"; each `*Fix` row's consumer note.
- **Acceptance:** `vanillaMode` toggles and its dependent rows reflect the profile after one rebuild;
  `reflectionStyle` cycles 5 names incl `Custom` and writes the style constants; restart rows show the
  restart badge/flag in the footer; `qolVanillaProfile`/`hudSpriteFix` non-editable.
- **Hardening:** `vanillaMode` state is not in Config — never include it in save/restore or changed-only
  (its `RowIsChanged` returns true because it has no default; ch62 excludes it by key [S]); `treeFx`
  edit must be re-checked after `treeFxRowEdit` mutates Config (values re-read each frame anyway).

---

## Chapter 34 — Section — SMAA

- **Section:** id `SMAA` · label `SMAA` · category `PostFX` (slot 2) · master switch `EF_SMAA`
  (`smaaEnable`, `menu_sections.cpp:372-395`) · generic pane.
- **Inventory (1):** `smaaEnable` RK_BOOL, editable. Note: "Mirror of the switch on the main pane. SMAA has
  no other settings - quality is fixed by the implementation" (`menu_settings.cpp:779-781`).
- **Pages (1):** P1 `SMAA` = `smaaEnable` (slot 0, Y=100, value `ON`/`OFF`) + `Back` (slot 1, Y=130).
- **Stepper/format:** BOOL — L/R/Accept flips; value `ON`/`OFF`; edit → `FinishRowEdit` → persist.
- **Gates/dimming:** none on the row; the section's OFF state (master switch off) is not a row gate — show
  it only in the footer (`SMAA is off`, [S]) and in the category list suffix (ch31).
- **onEdit shims:** none. **Persistence:** auto-persist after edit.
- **Footer:** the row's `note` (above); Back shows vanilla `FEH_BPO`.
- **Acceptance:** category `PostFX` → `SMAA` shows exactly 2 rows; toggling writes `smaaEnable=` in the
  active slot INI and logs one `[NativeMenu] set key=smaaEnable …`; value colour is normal/selected, never
  disabled.
- **Hardening:** one-row page is the smallest legal page — `AddItem` must still place `Back` at slot 1
  (do not let an empty-rows fallback fire when count==1); no gate bits to cache.

---

## Chapter 35 — Section — SSAO

- **Section:** id `SSAO` · label `SSAO` · category `PostFX` (slot 3) · master switch `EF_SSAO`
  (`ssaoEnable`) · generic pane.
- **Inventory (10):** BOOL 2 (`ssaoEnable`, `ssaoTemporalEnable`) · INT 1 (`ssaoBlurPasses`) · FLOAT 5
  (`ssaoRadius`, `ssaoPower`, `ssaoTemporalBlend`, `ssaoBlurRadius`, `ssaoDepthThreshold`) · STATIC 1
  (`ssaoSampleCount`) · STATICF 1 (`ssaoKernelSize`) ⇒ 8 editable / 2 read-only.
- **Pages (1):** P1 `SSAO` = ssaoEnable, ssaoRadius, ssaoPower, ssaoKernelSize, ssaoSampleCount,
  ssaoTemporalEnable, ssaoTemporalBlend, ssaoBlurPasses, ssaoBlurRadius, ssaoDepthThreshold (10) + `Back`.
- **Stepper/format:** `ssaoRadius` 0..5 step 0.05; `ssaoPower` 0.5..4 step 0.05 (range clamp mirrors
  `ClampMenuRanges` `menu_sections.cpp:414-418`); `ssaoTemporalBlend` 0.01..0.95 step 0.01;
  `ssaoBlurPasses` 0..3 step 1; `ssaoBlurRadius` 1..8 step 0.05; `ssaoDepthThreshold` 0.001..0.1 with key
  override step 0.001 (`menu_native.cpp:499`); read-only rows `Kernel size` / `Sample count` display their
  stored value + ` [RO]`.
- **Gates/dimming:** none (`RowGate` has no SSAO bit). Read-only rows are grey via `RowIsGrey` (STF/S).
- **onEdit shims:** none; mirror key `ssaoEnable` is shared with Main P1 (`menu_settings.cpp:300`).
- **Footer:** `ssaoKernelSize` note ("Not wired to the shader - AO spread is Radius…"), `ssaoSampleCount`
  note ("Fixed at 16 samples in the shader…").
- **Acceptance:** `ssaoPower` cannot step outside 0.5..4 from the menu; `ssaoTemporalBlend` floor 0.01;
  Accept on either RO row opens the overlay; toggling `ssaoEnable` here is visible on Main P1 on return.
- **Hardening:** `ssaoPower` range is also enforced at load/save (`main_config.cpp`, `ClampMenuRanges` gap
  18) — the stepper clamp is the only native guard; `ssaoDepthThreshold` 0.001 steps cross 0.1 in 100 presses
  (accept slow ramp, or ch68 acceleration [S]).

---

## Chapter 36 — Section — Depth of field (DOF)

- **Section:** id `DOF` · label `Depth of field` · category `PostFX` (slot 4) · master switch `EF_DOF`
  (`dofEnable`) · generic pane.
- **Inventory (5):** BOOL 1 (`dofEnable`) · FLOAT 4 (`dofFocusDistance`, `dofFocusRange`, `dofBokehRadius`,
  `dofMaxBlur`) ⇒ all editable.
- **Pages (1):** P1 `Depth of field` = dofEnable, dofFocusDistance, dofFocusRange, dofBokehRadius,
  dofMaxBlur (5) + `Back`.
- **Stepper/format:** `dofFocusDistance` 0..100 step 1.0; `dofFocusRange` 0.1..50 step 1.0;
  `dofBokehRadius` 1..10 step 0.05; `dofMaxBlur` 0..1 step 0.01; `dofEnable` ON/OFF. `dofEnable` is in the
  NEW-pill list (`RowIsNewKey`, `menu_rows.cpp:294-296`) [V].
- **Gates/dimming:** `dofFocusDistance`, `dofFocusRange`, `dofBokehRadius`, `dofMaxBlur` → `RG_DOF` while
  `dofEnable=0` ("Depth of field is off (dofEnable=0)."); values stay editable.
- **onEdit shims:** none.
- **Footer:** inactive reason text for the 4 detail rows when off; else the row `note`; `dofEnable` shows
  default `FET_MIG`.
- **Acceptance:** turning DOF off dims exactly the 4 detail rows (not the master), footer explains why;
  `dofFocusDistance` hits exactly 0 and 100; change persists to `dofFocusDistance=`.
- **Hardening:** step granularity for `dofFocusDistance`/`dofFocusRange` (1.0) matches the auto range table
  (`menu_native.cpp:529-535`); keep floor/ceil clamp so 0.1..50 never yields 50.05.

---

## Chapter 37 — Section — Bloom

- **Section:** id `Bloom` · label `Bloom` · category `PostFX` (slot 5) · master switch `EF_BLOOM`
  (`bloomEnable`) · generic pane.
- **Inventory (4):** BOOL 1 (`bloomEnable`) · FLOAT 2 (`bloomThreshold`, `bloomIntensity`) · ENUM 1
  (`bloomQuality`) ⇒ all editable.
- **Pages (1):** P1 `Bloom` = bloomEnable, bloomQuality, bloomThreshold, bloomIntensity (4) + `Back`.
- **Stepper/format:** `bloomQuality` ENUM `Low (0), Medium (1), High (2), Ultra (3)` (note "0-3 = 2..6 mips");
  `bloomThreshold` 0..2 step 0.05; `bloomIntensity` 0..3 step 0.05; `bloomEnable` ON/OFF; NEW-pill key.
- **Gates/dimming:** `RG_BLOOM` on `bloomQuality`, `bloomThreshold`, `bloomIntensity` while `bloomEnable=0`.
- **onEdit shims:** none.
- **Footer:** inactive text "Bloom is off (bloomEnable=0)." when off; quality note otherwise.
- **Acceptance:** ENUM wraps Low→Ultra→Low; all three detail rows dim when off; INI writes
  `bloomQuality=`/`bloomThreshold=`/`bloomIntensity=`.
- **Hardening:** enum count from `s_bloomQ` (4) — never hard-code; stepper quantises floats by `floorf`
  rounding (`menu_native.cpp:612-615`).

---

## Chapter 38 — Section — Motion blur

- **Section:** id `Motion blur` · label `Motion blur` · category `PostFX` (slot 6) · master switch
  `EF_MOTION_BLUR` (`motionBlurEnable`) · generic pane.
- **Inventory (6):** BOOL 3 (`motionBlurEnable`, `motionBlurCameraAware`, `velocityBufferEnable`) · FLOAT 3
  (`motionBlurStrength`, `motionBlurRadial`, `motionBlurSpeedFactor`) ⇒ all editable.
- **Groups:** Motion blur (5) · Velocity buffer (1).
- **Pages (1):** P1 `Motion blur` = motionBlurEnable, motionBlurStrength, motionBlurRadial,
  motionBlurSpeedFactor, motionBlurCameraAware, velocityBufferEnable (6) + `Back`.
- **Stepper/format:** strength/radial 0..1 step 0.01; speedFactor 0..2 step 0.05; booleans ON/OFF.
- **Gates/dimming:** `RG_MOTIONBLUR` (gate list `menu_settings.cpp:101-104`) on strength, radial,
  speedFactor, cameraAware while `motionBlurEnable=0`; `velocityBufferEnable` is not gated.
- **onEdit shims:** none.
- **Footer:** `motionBlurEnable` master note; inactive text "Motion blur is off (motionBlurEnable=0).";
  `velocityBufferEnable` note (screen-space velocity target).
- **Acceptance:** velocity buffer row stays bright when blur is off; the other 4 dim; 6 rows + Back at
  slot 6 (no `More >`).
- **Hardening:** none beyond standard; `velocityBufferEnable` also mirrors the `normalBufferEnable` family
  wording (keep notes verbatim from registry).

---

## Chapter 39 — Section — God rays

- **Section:** id `God rays` · label `God rays` · category `PostFX` (slot 7) · master switch `EF_GOD_RAYS`
  (`godRaysEnable`) · generic pane.
- **Inventory (6):** BOOL 1 (`godRaysEnable`) · INT 1 (`godRaysNumSamples` 1..64) · FLOAT 4
  (`godRaysExposure`, `godRaysDecay`, `godRaysDensity`, `godRaysWeight`) ⇒ all editable.
- **Pages (1):** P1 `God rays` = godRaysEnable, godRaysExposure, godRaysDecay, godRaysDensity,
  godRaysWeight, godRaysNumSamples (6) + `Back`.
- **Stepper/format:** `godRaysExposure` 0..0.05 with key override step 0.001 (`menu_native.cpp:498`);
  decay/density 0..2 step 0.05; weight 0..5 step 0.05; samples 1..64 step 1.
- **Gates/dimming:** `RG_GODRAYS` on the 5 detail rows while `godRaysEnable=0`.
- **onEdit shims:** none.
- **Footer:** "God rays are off (godRaysEnable=0)." when off; master note otherwise.
- **Acceptance:** exposure takes 50 presses to cross 0..0.05 at 0.001 (expected); samples clamps at 64;
  detail rows dim when off.
- **Hardening:** exposure range is tiny — a coarse auto step (0.001 via override) is mandatory; keep the
  override key table entry in sync.

---

## Chapter 40 — Section — Sun shafts

- **Section:** id `Sun shafts` · label `Sun shafts` · category `PostFX` (slot 8) · master switch
  `EF_SUN_SHAFTS` (`sunShaftsEnable`) · generic pane.
- **Inventory (3):** BOOL 1 (`sunShaftsEnable`) · FLOAT 2 (`sunShaftsDensity`, `sunShaftsDecay`) ⇒ all
  editable.
- **Pages (1):** P1 `Sun shafts` = sunShaftsEnable, sunShaftsDensity, sunShaftsDecay (3) + `Back`.
- **Stepper/format:** density/decay 0..1 step 0.01; switch ON/OFF. `sunShaftsEnable` is NEW-pill.
- **Gates/dimming:** `RG_SUNSHAFTS` on density, decay while `sunShaftsEnable=0`.
- **onEdit shims:** none.
- **Footer:** inactive text "Sun shafts are off (sunShaftsEnable=0)."; otherwise row note.
- **Acceptance:** 3 rows + Back at slot 3; toggling updates Main P3 mirror.
- **Hardening:** none; keep desc "Volumetric sun shafts: density and decay." (`menu_sections.cpp:105-107`)
  as the footer fallback line.

---

## Chapter 41 — Section — Height fog

- **Section:** id `Height fog` · label `Height fog` · category `PostFX` (slot 9) · master switch
  `EF_HEIGHT_FOG` (`heightFogEnable`) · generic pane.
- **Inventory (8):** BOOL 1 (`heightFogEnable`) · FLOAT 7 (`heightFogDensity`, `heightFogHeightFalloff`,
  `heightFogStartHeight`, `heightFogR`, `heightFogG`, `heightFogB`, `heightFogTimecycleScale`) ⇒ all editable.
- **Pages (1):** P1 `Height fog` = heightFogEnable, heightFogDensity, heightFogHeightFalloff,
  heightFogStartHeight, heightFogR, heightFogG, heightFogB, heightFogTimecycleScale (8) + `Back`.
- **Stepper/format:** density 0..0.01 with key override 0.0005; falloff 0..5 step 0.05; start height
  −100..500 step **1.0** (auto table; the 5.0 entry in `kIntKeySteps` (`menu_native.cpp:512`) never applies
  to a FLOAT row — gap noted); R/G/B 0..1 step 0.01; timecycle scale 0..5 step 0.05.
- **Gates/dimming:** `RG_HEIGHTFOG` on the 7 detail rows while `heightFogEnable=0`.
- **onEdit shims:** none.
- **Footer:** "Height fog is off (heightFogEnable=0)."; density/falloff notes ("0 = default 0.0015…",
  "exp(-falloff * height)…"); "All-zero R/G/B = use the timecycle horizon colour".
- **Acceptance:** RGB rows 0..1 with 0.01 steps; start height reaches −100 and 500 exactly in 600 steps;
  detail dim when off.
- **Hardening:** [S] move `heightFogStartHeight` 5.0 into `kFloatKeySteps` (fixes 600-press traversal);
  clamp quantisation at range ends.

---

## Chapter 42 — Section — Tonemap

- **Section:** id `Tonemap` · label `Tonemap` · category `PostFX` (slot 10) · **no master switch**
  (`sw=-1`, always active — `menu_sections.cpp:111-113`) · generic pane.
- **Inventory (10):** BOOL 1 (`tonemapAutoExposure`) · FLOAT 8 (`tonemapAdaptSpeed`, `tonemapKeyStrength`,
  `tonemapMinExposure`, `tonemapMaxExposure`, `tonemapCurveLows`, `tonemapCurveHighs`, `tonemapCurveMid`,
  `tonemapBlackLift`) · ENUM 1 (`tonemapOperator`) ⇒ all editable.
- **Pages (1):** P1 `Tonemap` = tonemapAutoExposure, tonemapAdaptSpeed, tonemapKeyStrength,
  tonemapMinExposure, tonemapMaxExposure, tonemapCurveLows, tonemapCurveHighs, tonemapCurveMid,
  tonemapBlackLift, tonemapOperator (10) + `Back`.
- **Stepper/format:** adapt speed 0.01..1 step 0.01; key strength 0..1 step 0.01; min exposure −0.5..0.5
  step 0.01; max exposure −0.5..1.0 step 0.01; curve lows/highs −1..1 step 0.05; curve mid 0..1 step 0.01;
  black lift 0..0.1 with key override 0.005 (`menu_native.cpp:500`); operator ENUM
  `Filmic, ACES 1.3, ACES 2.0, AgX, Frostbite, GT7` (base 0).
- **Gates/dimming:** `RG_TONEMAP` on adapt speed, key strength, min/max exposure while
  `tonemapAutoExposure=0` ("Frame-adaptive exposure is off…: timecyc exposure wins.").
- **onEdit shims:** none. **Clamp:** menu-side `ClampMenuRanges` pins `min ≤ max` and curve bounds
  (`menu_sections.cpp:495-525`) but native pages skip it (parity gap 18) — [S] after a min/max edit apply
  the same `min = min(max)` rule inside the stepper.
- **Footer:** inactive text; min/max exposure notes; operator note.
- **Acceptance:** min/max remain ordered after any edit; curve lows/highs clamp ±1; operator cycles 6 names;
  section never shows an OFF state.
- **Hardening:** the min/max pin must run before `FinishRowEdit`/persist so the INI never holds min>max.

---

## Chapter 43 — Section — Film grain

- **Section:** id `Film grain` · label `Film grain` · category `PostFX` (slot 11) · master switch `EF_GRAIN`
  (`grainEnable`) · generic pane.
- **Inventory (3):** BOOL 1 (`grainEnable`) · FLOAT 1 (`grainIntensity`) · ENUM 1 (`grainFilter`) ⇒ all
  editable.
- **Pages (1):** P1 `Film grain` = grainEnable (`Grain filter`, ON/OFF), grainIntensity, grainFilter
  (`Grain filter`, `PS2`/`PC`) (3) + `Back`.
- **Stepper/format:** intensity 0..1 step 0.01; `grainFilter` ENUM `PS2, PC`; both switch rows ON/OFF.
- **Gates/dimming:** `RG_GRAIN` on `grainIntensity` while `grainEnable=0` (not on `grainFilter`).
- **onEdit shims:** none.
- **Footer:** `grainIntensity` note ("0 = off. The new FX grain pass (postfx_newfx.cpp) - separate from the
  legacy kernel…"); when `grainEnable=0` the inactive text replaces it.
- **Acceptance:** three rows + Back; intensity dims when the FX pass is off; `grainFilter` stays editable.
- **Hardening / gap:** **both** rows are labelled `Grain filter` in the registry (`menu_settings.cpp:1146`
  and `1154`) and land side-by-side on one page — [S] disambiguate in the native label only (`Grain FX`
  for `grainEnable`, or prefix the legacy row) without editing the ImGui registry, or accept the duplicate
  (must be decided before ch70 screenshots).

---

## Chapter 44 — Section — Colour filter

- **Section:** id `Colour filter` · label `Colour filter` · category `PostFX` (slot 12) · master switch
  `EF_COLOUR_FILTER` (`colorFilterEnable`) · generic pane.
- **Inventory (16):** BOOL 1 (`colorFilterEnable`) · BOOL8 1 (`YCbCrCorrection`) · INT 4 (`blurLeft`,
  `blurTop`, `blurRight`, `blurBottom` 0..255-range style −1000..1000) · FLOAT 10 (luma/Cb/Cr scale+offset
  ×6, `rgb1Mult`, `rgb2Mult`, `caIntensity`, `vignetteIntensity`) ⇒ all editable.
- **Groups:** Colour filter / YCbCr (10) · crop offsets (4) · Lens group (2).
- **Pages (2):** P1 = colorFilterEnable, YCbCrCorrection, lumaScale, lumaOffset, CbScale, CbOffset,
  CrScale, CrOffset, rgb1Mult, rgb2Mult + `More >` + `Back`; P2 = blurLeft, blurTop, blurRight, blurBottom,
  caIntensity, vignetteIntensity (6) + `Back`.
- **Stepper/format:** Y scale 0..10 step 0.1; Y/Cb/Cr offsets −1..1 step 0.05; RGB mults 0..2 step 0.05;
  crop offsets −1000..1000 with key override 10 (`menu_native.cpp:508-511`); ca/vignette 0..1 step 0.01;
  `YCbCrCorrection` BOOL8 ON/OFF.
- **Gates/dimming:** `colorFilter` is not on this tab; `colorFilterEnable` here and on Main are the same
  field and both run `cfEnableRowIntent`. (The `colorFilter` enum row lives on Main and is hard-overridden
  under PBR.)
- **onEdit shims:** `colorFilterEnable`→`cfEnableRowIntent` (`menu_settings.cpp:827-828`).
- **Footer:** lens notes ("0 = off. Radius/contrast are hard-coded 0.85/0.45…"); `caIntensity` is NEW-pill.
- **Acceptance:** `More >` opens P2 titled `Colour filter`; crop offsets move in 10s and stop at ±1000;
  toggling `colorFilterEnable` reflects on Main P2.
- **Hardening:** `YCbCrCorrection` is a `bool` field — bridge must use the BOOL8 path, not int; 4 crop offsets
  share one step override each (keep the 4 keys in the table).

---

## Chapter 45 — Section — GTA IV

- **Section:** id `GTA IV` · label `GTA IV` · category `PostFX` (slot 13) · master switch `EF_IV_GRADE`
  (`ivGradeEnable`) · generic pane.
- **Inventory (22 in source; parity table says 24 — gap):** BOOL 1 (`ivGradeEnable`) · MASK 5
  (`ivGradeMaskExposure/Desaturation/Gamma/Vignette/Bloom`) · NONE 2 (`ivGradeMaskSaturation`,
  `ivGradeMaskCurves` reserved) · ENUM 1 (`ivGradePreset`) · FLOAT 7 (`ivDesaturation`, `ivGamma`,
  `ivVignetteIntensity`, `ivVignetteRadius`, `ivVignetteContrast`, `ivBloomIntensity`, `ivExposure`) ·
  STATICF 2 (`ivSaturation [dead]`, `ivCurves [dead]`) · STATIC 4 (`ivWater/ivShadows/ivPeds/ivWeather
  [dead]`) ⇒ 14 editable / 8 read-only.
- **Pages (3):** P1 = ivGradeEnable, 5 masks, Saturation stage [reserved], Curves stage [reserved],
  ivGradePreset, ivDesaturation + `More >` + `Back`; P2 = ivGamma, ivSaturation, ivCurves,
  ivVignetteIntensity, ivVignetteRadius, ivVignetteContrast, ivBloomIntensity, ivExposure, ivWater, ivShadows
  + `More >` + `Back`; P3 = ivPeds, ivWeather (2) + `Back`.
- **Stepper/format:** masks = MASK toggle via `IvGradeMaskSet` (bridge `menu_native.cpp:566-571`);
  desaturation 0..2 step 0.05; gamma 0.5..2 step 0.01; vignette intensity/radius 0..2 step 0.05; contrast
  0..5 step 0.05; bloom 0..2 step 0.05; exposure 0..3 step 0.05; preset ENUM over
  `s_ivGradePresetNames` incl `Custom`.
- **Gates/dimming:** `RG_IVGRADE` on the 5 masks + 7 live floats (plus dead rows) while `ivGradeEnable=0`.
- **onEdit shims:** masks→`IvGradeMaskRowEdit` (also flips preset to Custom); preset→`IvGradePresetRowEdit`;
  7 `rFg` floats→`IvGradePresetSyncChoice`. **Sync before build:** `IvGradePresetSyncChoice` (gap 8).
- **Footer:** mask bit notes (neutral values when off); preset note (IV Full / IV Grade-only / IV Off, mask
  values); dead rows `[dead] …` notes.
- **Acceptance:** toggling a stage bit flips `ivGradePreset` to `Custom`; selecting `IV Full` re-enables 5
  bits; P1 first row is the master; dead/reserved rows show `[RO]` and are never editable.
- **Hardening:** mask writes go through `IvGradeMaskSet`, never raw int; 3 pages means `rowOffset` must be
  clamped when the registry changes; [S] reconcile the 22-vs-24 parity count (no hidden 23rd/24th row in
  `BuildSettingRows` at this snapshot).

---

## Chapter 46 — Section — Screen-space SSS

- **Section:** id `SSS` · label `Screen-space SSS` · category `PostFX` (slot 14) · master switch `EF_SSS`
  (`sssEnable`) · generic pane.
- **Inventory (15):** BOOL 3 (`sssEnable`, `sssPostProcessEnable`, `skinEnhanceEnable`) · FLOAT 12
  (`sssIntensity`, `sssVegIntensity`, `sssSkinIntensity`, `sssClothIntensity`, `sssPostProcessStrength`,
  `sssPostProcessRadius`, `sssPostProcessThreshold`, `sssAmbientBoost`, `skinWrapFactor`,
  `skinSpecularPower`, `skinSpecularStrength`, `skinSSSStrength`) ⇒ all editable.
- **Groups:** Screen-space SSS (10) · Material enhancement (skin) (5).
- **Pages (2):** P1 = sssEnable, sssIntensity, sssVegIntensity, sssSkinIntensity, sssClothIntensity,
  sssPostProcessEnable, sssPostProcessStrength, sssPostProcessRadius, sssPostProcessThreshold,
  sssAmbientBoost + `More >` + `Back`; P2 = skinEnhanceEnable, skinWrapFactor, skinSpecularPower,
  skinSpecularStrength, skinSSSStrength (5) + `Back`.
- **Stepper/format:** intensities/strengths/wrap/SSS 0..1 step 0.01; post radius 0..20 step 0.1; ambient
  boost 0..2 step 0.05; skin specular power 0..100 step 1.0; skin specular strength 0..2 step 0.05.
- **Gates/dimming:** `RG_SSSPOST` on post-process strength/radius/threshold/ambient boost while
  `sssPostProcessEnable=0`; `RG_SKIN` on the 4 skin floats while `skinEnhanceEnable=0`.
- **onEdit shims:** none. Mirrors: `sssEnable`, `sssPostProcessEnable` shared with Main.
- **Footer:** inactive text ("SSS post-process blur is off…", "Skin enhancement is off…") else row note.
- **Acceptance:** `skinSpecularPower` reaches 0 and 100 in 100 presses; both subgroups' dim rules fire
  independently; P2 titled `Screen-space SSS` despite the skin group (title rule ch31).
- **Hardening:** `skinSpecularPower` 0..100 at step 1.0 is 100 presses — candidate for ch68 acceleration.

---

## Chapter 47 — Section — Radiosity

- **Section:** id `Radiosity` · label `Radiosity` · category `PostFX` (slot 15) · master switch
  `EF_RADIOSITY` (`doRadiosity`) · generic pane.
- **Inventory (10):** BOOL 3 (`doRadiosity`, `radiosityEnable`, `radiosityAO`) · INT 3
  (`radiosityFilterPasses`, `radiosityRenderPasses`, `radiosityIntensity`) · FLOAT 1 (`radiosityAOStrength`)
  · ENUM 2 (`radiosityType` menu-local, `radiosity` config) · NONE 1 (`rageRadiosity`) ⇒ 9 editable /
  1 read-only.
- **Pages (1):** P1 `Radiosity` = radiosityType, doRadiosity, radiosityEnable, radiosity, radiosityFilterPasses,
  radiosityRenderPasses, radiosityIntensity, radiosityAO, radiosityAOStrength, rageRadiosity (10) + `Back`.
- **Stepper/format:** `radiosityType` ENUM over `s_radTypeNames` (`PS2, Shader` + Custom per PresetChoice);
  `radiosity` ENUM `PS2, Shader`; passes 0..8 step 1; intensity 0..255 step 5 (auto; [S] step 1 or keep);
  AO strength 0..1 step 0.01; switches ON/OFF.
- **Gates/dimming:** none on rows.
- **onEdit shims:** `radiosityType`→`RadiosityTypeRowEdit`; every other field row (`doRadiosity`,
  `radiosityEnable`, `radiosity`, passes ×2, intensity, `radiosityAO`, `radiosityAOStrength`)→
  `RadiosityFieldRowEdited`. **Sync before build:** `RadiositySyncChoice` (gap 8).
- **Footer:** `radiosityType` preset note; `rageRadiosity` note (RAGE-SS description); field rows default.
- **Acceptance:** editing any field flips `radiosityType` to `Custom`; selecting a style restages the fields;
  `rageRadiosity` shows `[RO]`; `doRadiosity` also updates Main P2 mirror.
- **Hardening:** `s_radChoiceInit` must be set by the sync call before the first draw or the Custom snapshot
  is empty (parity gap 8).

---

## Chapter 48 — Section — Pipe chain / SSR

- **Section:** id `Pipe chain` · label `Pipe chain / SSR` · category `PostFX` (slot 16) · master switch
  `EF_PIPE_CHAIN` (`pipeChainEnable`) · generic pane.
- **Inventory (3):** BOOL 2 (`pipeChainEnable`, `pipeChainReflEnable`) · FLOAT 1 (`pipeChainIntensity`) ⇒ all
  editable.
- **Pages (1):** P1 `Pipe chain / SSR` = pipeChainEnable, pipeChainIntensity, pipeChainReflEnable (3) + `Back`.
- **Stepper/format:** intensity 0..1 step 0.01; booleans ON/OFF.
- **Gates/dimming:** `RG_PIPECHAIN` on intensity + reflection pass while `pipeChainEnable=0`
  ("Pipe chain is off (pipeChainEnable=0).").
- **onEdit shims:** none.
- **Footer:** master note ("Intensity and the reflection kill-switch…"); inactive text when off.
- **Acceptance:** 3 rows + Back; turning `pipeChainEnable` off dims the other two but keeps them editable.
- **Hardening:** none; `pipeChainReflEnable` is the postfx reflection kill-switch (note text).

---

## Chapter 49 — Section — VCS trails

- **Section:** id `VCS trails` · label `VCS trails` · category `PostFX` (slot 17) · master switch
  `EF_VCS_TRAILS` (`vcsTrails`) · generic pane.
- **Inventory (4):** BOOL 1 (`vcsTrails`) · INT 3 (`trailsLimit`, `trailsIntensity` 0..255, `trailsResolution`
  1..4) ⇒ all editable.
- **Pages (1):** P1 `VCS trails` = vcsTrails, trailsLimit, trailsIntensity, trailsResolution (4) + `Back`.
- **Stepper/format:** limit/intensity 0..255 step 5 (key override, `menu_native.cpp:506-507`);
  resolution 1..4 step 1; switch ON/OFF.
- **Gates/dimming:** `RG_TRAILS` on the 3 detail ints while `vcsTrails=0`.
- **onEdit shims:** none.
- **Footer:** "VCS trails are off (vcsTrails=0)." when off; master note otherwise.
- **Acceptance:** 4 rows + Back; ints stop at 0/255 and 1/4; detail rows dim when off.
- **Hardening:** 0..255 at step 5 is 51 presses — acceptable; keep overrides for both wide ints.

---

## Chapter 50 — Section — Water

- **Section:** id `Water` · label `Water` · category `Water & World` (slot 18) · **no master switch**
  (`sw=-1`, always drawn — `menu_sections.cpp:135-137`) · generic pane.
- **Inventory (35):** BOOL 11 (incl. `waterParallaxEnable` ×2) · INT 1 (`reflectionMsaaLevel`) · FLOAT 20 ·
  ENUM 3 (`waterStyle`, `waterPreset`, `waterQuality`) ⇒ all editable (no grey rows).
- **Groups:** Water style & quality (4) · Water appearance (15) · Water feature switches (16).
- **Pages (4):** P1 = waterStyle, waterPreset, waterQuality, waterUseTimecycle, waterParallaxEnable,
  waterParallaxScale, waterNormalStrength, waterFresnelPower, waterSpecularPower, waterSpecularIntensity +
  `More >` + `Back`; P2 = waterUnderwaterFog, waterFoamThreshold, waterFoamSoftness, waterShallowR/G/B,
  waterDeepR/G/B, waterParallaxEnable (second row) + `More >` + `Back`; P3 = mirrorDistortionFix,
  reflectionMsaaLevel, waterUnderwaterFog (second row), waterShoreFoam, waterBodyClassify, waterFresnelSplit,
  waterRefractionValid, waterCaustics, waterSss, waterVolume + `More >` + `Back`; P4 =
  waterReflectionStrength, waterReflectionMix, waterTileScale, waterShoreFade, waterTranslucency (5) + `Back`.
- **Stepper/format:** `waterStyle` `Xbox, IV, V`; `waterQuality` `Low, Medium, High, Ultra`; `waterPreset`
  ENUM over `s_waterPresetNames` incl `Custom`; parallax scale 0..4 step 0.05; normal strength 0..4 step
  0.05; fresnel power 0..12 step 0.1; spec power 1..1024 step 1.0; spec intensity 0..4 step 0.05;
  underwater fog 0..4 step 0.05; foam threshold/softness 0..1 step 0.01; shallow/deep RGB 0..1 step 0.01;
  reflection MSAA 0..8 step 2 + `MsaaLevelRowEdit`; reflection strength/mix 0..1 step 0.01; tile scale
  0.1..8 step 0.05; shore fade 0..20 step 0.1; translucency 0..2 step 0.05.
- **Gates/dimming:** `RG_WATER_TC` on the 6 shallow/deep colour rows when `waterUseTimecycle=1`;
  `RG_WATER_PLX` on the 23-key custom-water list (`menu_settings.cpp:119-126`) when `waterParallaxEnable=0`
  (includes `waterStyle`, `waterQuality`, `waterUseTimecycle`, `waterFresnelSplit`). Order in the chain:
  `RG_WATER_TC` before `RG_WATER_PLX`.
- **onEdit shims:** `waterPreset`→`WaterPresetRowEdit`; `rFw` rows (`waterFresnelPower`, `waterSpecularPower`,
  `waterSpecularIntensity`, `waterFoamThreshold`, `waterTileScale`) and `waterNormalStrength`,
  `waterReflectionStrength`, `waterReflectionMix`→`WaterPresetSyncChoice`; `reflectionMsaaLevel`→
  `MsaaLevelRowEdit`. **Sync before build:** `WaterPresetSyncChoice`. `waterFresnelSplit` writes the global
  `g_waterFresnelSplit` (persisted only by `MenuWriteMissingIniKeys`, `menu_sections.cpp:625-626`).
- **Lock markers:** the 5 `rFw` rows carry `waterField` — show `[lock]` when
  `config->waterOverrides.IsOverridden(f)` (`menu_rows.cpp:332-357`); Accept on the marker clears the
  override (ch66).
- **Footer:** `waterPreset` staging note; `waterFresnelSplit` composite note; `waterUnderwaterFog` depth wash
  note; "The custom water pipe is off (waterParallaxEnable=0)…" when off.
- **Acceptance:** duplicate `waterParallaxEnable` (P1/P2) and `waterUnderwaterFog` (P2/P3) both editable and
  consistent; 4 pages with 3 `More >` hops; `[lock]` appears only on overridden fields; `waterUseTimecycle=1`
  dims shallow/deep rows.
- **Hardening:** 4-page offset arithmetic; the `rFw` lock state must be read live per frame (not cached);
  `specularPower` 1..1024 at step 1.0 is 1023 presses — add acceleration or a 16-step tier [S].

---

## Chapter 51 — Section — Clouds

- **Section:** id `Clouds` · label `Clouds` · category `Water & World` (slot 19) · no master switch
  (`menu_sections.cpp:138-140`) · generic pane.
- **Inventory (6):** BOOL 6 (`cloudNoiseFix`, `cloudFilterFix`, `cloudAlphaFix`, `cloudFogFix`,
  `cloudStage0Fix`, `cloudZFix`), all `rWn` with notes, all editable, each default ON.
- **Pages (1):** P1 `Clouds` = cloudNoiseFix, cloudFilterFix, cloudAlphaFix, cloudFogFix, cloudStage0Fix,
  cloudZFix (6) + `Back` (labels: Noise field (s9), Linear filtering, Alpha-test fringe, Fog off,
  Stage-0 + shader hygiene, Depth guard).
- **Stepper/format:** ON/OFF toggles.
- **Gates/dimming:** none.
- **onEdit shims:** none. Persistence: `saveConfigTo` omits these fields; `MenuWriteMissingIniKeys` writes
  all six (`menu_sections.cpp:627-638`) — auto-persist already calls it.
- **Footer:** each row's sub-fix note ("0 = disable ONLY this sub-fix.").
- **Acceptance:** toggling one sub-fix leaves the other five unchanged in the INI; six writes visible in the
  active slot INI after one edit.
- **Hardening:** these keys are outside the normal save path — a failed `MenuWriteMissingIniKeys` must be
  logged (it already has a throttle receipt `menu_sections.cpp:657-658`).

---

## Chapter 52 — Section — Buildings

- **Section:** id `Buildings` · label `Buildings` · category `Water & World` (slot 20) · no master switch ·
  generic pane.
- **Inventory (3):** ENUM 1 (`buildingPipe`, mirror of Main), BOOL 1 (`bldEnvReflect`), FLOAT 1
  (`bldSkyReflect` 0..1) ⇒ all editable.
- **Pages (1):** P1 `Buildings` = buildingPipe, bldEnvReflect, bldSkyReflect (3) + `Back`.
- **Stepper/format:** `buildingPipe` ENUM `PS2, Xbox, GTAIV, PBR, Vanilla` (base 0); `bldSkyReflect` 0..1
  step 0.01; `bldEnvReflect` ON/OFF.
- **Gates/dimming:** none on rows; note that changing `buildingPipe` to PBR triggers the Main `colorFilter`
  hard override (recompute per frame).
- **onEdit shims:** `buildingPipe` `onEdit=NULL` (raw pipe edit only; note says so — `menu_settings.cpp:1207-1208`).
- **Footer:** `buildingPipe` mirror note; `bldEnvReflect` "restores the additive Envcolor … reflection";
  `bldSkyReflect` superset note.
- **Acceptance:** 3 rows + Back; switching to PBR makes Main's `colorFilter` show `Modern (8)` disabled when
  revisited.
- **Hardening:** shared enum with Main — both rows write the same field; no drift possible. `buildingPipe`
  edit does not call `derivePipelineFromPipes` (same as ImGui) — do not add it.

---

## Chapter 53 — Section — Vehicle

- **Section:** id `Vehicle` · label `Vehicle` · category `Vehicle & Peds` (slot 21) · no master switch ·
  generic pane.
- **Inventory (30):** BOOL 6 (`vehAutoChrome`, `vehEnvStrengthMode`, `vehEnvFallback`, `vehEnvMask`,
  `vehWetEnv`, `envMapUseLODs`) · INT 3 (`envMapSize`, `reflectionMsaaLevel`, `vehPBRLayers`) · FLOAT 19 ·
  ENUM 2 (`vehiclePipe`, `reflectionStyle`) ⇒ all editable (19 floats: 6 chrome, 6 reflection fields,
  `vehEnvGlint`, `envMapFarClipMult`, 2 env mults, 3 PBR/legacy floats).
- **Groups:** Vehicle pipe (1) · Chrome BRDF (6) · Reflections (11) · Env map target (6) · PBR vehicle (3) ·
  Legacy car-pipe shading (3).
- **Pages (3):** P1 = vehiclePipe, chromeF0, chromeGloss, chromeMetallic, chromeEnvBoost, chromeClearcoat,
  vehAutoChrome, reflectionStyle, vehEnvIntensity, vehEnvStrengthMode + `More >` + `Back`; P2 = envPower,
  envFresnel, pbrIblAmbientWeight, vehChromeEnvThreshold, vehEnvFallback, vehEnvMask, vehWetEnv,
  vehEnvGlint, envMapSize, envMapUseLODs + `More >` + `Back`; P3 = envMapFarClipMult, reflectionMsaaLevel,
  envShininessMult, envSpecularityMult, vehPBRLayers, pbrAmbientFloor, vehPrelightFallback,
  leedsShininessMult, neoShininessMult, neoSpecularityMult (10) + `Back`.
- **Stepper/format:** `vehiclePipe` 12 names (`menu_settings.cpp:183`); `reflectionStyle` ENUM over
  `s_reflStyleNames` incl `Custom`; chrome F0/gloss/metallic/clearcoat 0..1 step 0.01; env boost 0..4 step
  0.05; `vehEnvIntensity` 0..0.4 step 0.01; `envPower` 1..128 step 1.0; `envFresnel` 0..0.4 step 0.01;
  `pbrIblAmbientWeight` 0..2 step 0.05; threshold 0..10 step 0.1; glint 0..1 step 0.01; `envMapSize` 4..2048
  step 128 (`kIntKeySteps`, snaps power-of-two in `EnvMapSizeRowEdit`); `envMapFarClipMult` 0.1..10 step 0.1;
  `reflectionMsaaLevel` 0..8 step 2; env mults 0..10 step 0.1; `vehPBRLayers` 0..255 step 5 (auto — [S]
  step 1); PBR/legacy floats 0..1 step 0.01.
- **Gates/dimming:** none on rows. Lock markers: 6 `reflField` rows (`vehEnvIntensity`, `vehEnvStrengthMode`,
  `envPower`, `envFresnel`, `pbrIblAmbientWeight`, `vehChromeEnvThreshold`) show `[lock]` while
  `ReflectionFieldOverridden(f)` (`menu_rows.cpp:364-392`).
- **onEdit shims:** `reflectionStyle`→`ReflectionStyleRowEdit`; the 6 `reflField` rows dispatch
  `ReflectionFieldRowEdited` inside `FinishRowEdit` (`menu_rows.cpp:176-182`); `envMapSize`→
  `EnvMapSizeRowEdit`; `reflectionMsaaLevel`→`MsaaLevelRowEdit`. **Sync before build:**
  `ReflectionStyleSyncChoice`.
- **Footer:** reflection style note; env-map size note ("power of two"); lock tooltip text when overridden.
- **Acceptance:** 3 pages; `envMapSize` snaps to a power of two and stays ≥4; `reflectionStyle` edit stages
  the reflection constants; `[lock]` only on overridden fields; `vehPBRLayers` never exceeds 255.
- **Hardening:** `vehPBRLayers` is a bitmask — step 5 skips bit combinations (parity gap 15); [S] step 1
  plus ch68 acceleration. `envMapSize` stepping by 128 can miss 4/8 edge values — rely on the onEdit snap.

---

## Chapter 54 — Section — Vegetation

- **Section:** id `Vegetation` · label `Vegetation` · category `Water & World` (slot 22) · no master switch ·
  generic pane.
- **Inventory (12):** BOOL 9 (incl. `grassAddAmbient` ×2, `grassBackfaceCull` ×2, `grassFixPlacement` ×2) ·
  INT 1 (`zwriteThresholdGrass` 0..255) · ENUM 1 (`treeFx`) · NONE 1 (`grassIntensityVar`) ⇒ 11 editable /
  1 read-only.
- **Groups:** Grass (3) · Vegetation features (2) · Grass intensity variance (1) · Grass shading (6).
- **Pages (2):** P1 = grassAddAmbient, grassBackfaceCull, grassFixPlacement, treeWind, treeFx,
  grassIntensityVar, grassAddAmbient (2nd), grassBackfaceCull (2nd), grassFixPlacement (2nd), dualPassGrass
  + `More >` + `Back`; P2 = ps2ModulateGrass, zwriteThresholdGrass (2) + `Back`.
- **Stepper/format:** `treeFx` ENUM `Off (0), PC (1), PC+ (2), Console (3)`; `zwriteThresholdGrass` 0..255
  step 5 (auto — [S] step 1); booleans ON/OFF; `grassIntensityVar` `[RO]`.
- **Gates/dimming:** none. Restart flag: `treeWind` (`menu_rows.cpp:276`).
- **onEdit shims:** `treeFx`→`treeFxRowEdit`. **Persistence:** `treeWind` restart-only.
- **Footer:** `treeWind` note (hook 0x534E90); `treeFx` consumer note; `grassIntensityVar` "STAGED - no live
  variable yet…".
- **Acceptance:** P1 shows the 3 duplicated grass toggles twice in registry order (rows 0..2 and 6..8);
  `treeWind` flagged restart in footer; `grassIntensityVar` never editable.
- **Hardening / gap:** duplicates are intentional mirrors (parity §1.2 "duplicate keys across sections") —
  do not dedupe inside a section page; [S] consider deduping only if ch62 shows confusing changed counts.

---

## Chapter 55 — Section — Lighting

- **Section:** id `Lighting` · label `Lighting` · category `Lighting & Shadows` (slot 23) · no master switch ·
  pane `DrawLightingPane` (`menu_sections.cpp:261-280`) — custom header + Forward+ stats text.
- **Inventory (2):** BOOL 1 (`forwardPlusEnable`) · INT 1 (`forwardPlusDebug` 0..2) ⇒ all editable.
- **Pages (1):** P1 `Lighting` = forwardPlusEnable, forwardPlusDebug (2) + `Back` (slot 2, Y=160).
- **Stepper/format:** `forwardPlusDebug` 0..2 step 1; labels per note "0 = off, 1 = tile overlay,
  2 = tiles + legend".
- **Gates/dimming:** `RG_FP_DEBUG` on `forwardPlusDebug` while `forwardPlusEnable=0` ("Forward+ is off…
  the debug overlay is a no-op.").
- **onEdit shims:** none.
- **Footer:** `forwardPlusDebug` note; `ForwardPlus_StatsText` output is surfaced on the Diagnostics page
  (ch65) [S] — the 12-slot page shows the 2 registry rows only.
- **Acceptance:** 2 rows + Back; `forwardPlusDebug` cycles 0→1→2→0; dims when Forward+ is off.
- **Hardening:** the custom ImGui pane's lamp-path placeholder (`menu_sections.cpp:275-277`) is not
  replicated natively ("probe counters not exported yet").

---

## Chapter 56 — Section — Lighting & Sky

- **Section:** id `Lighting & Sky` · label `Lighting & Sky` · category `Lighting & Shadows` (slot 24) · no
  master switch · generic pane.
- **Inventory (13):** BOOL 3 (`ambientClampEnable`, `transparencyEnable`, `altTimecycEnable`) · FLOAT 8
  (`ambientMult`, `ambientFloor`, `pbrAmbientFloor`, `pbrIblAmbientWeight`, sun ×4) · ENUM 2
  (`lightningIlluminatesWorld`, `coronaZtest`) ⇒ all editable.
- **Groups:** Lighting & ambient (6) · Sun & lens (4) · Weather & timecycle (3).
- **Pages (2):** P1 = ambientMult, ambientFloor, ambientClampEnable, transparencyEnable, pbrAmbientFloor,
  pbrIblAmbientWeight, sunCoronaIntensity, sunCoreIntensity, sunStreakIntensity, sunStreakSize + `More >` +
  `Back`; P2 = lightningIlluminatesWorld, coronaZtest, altTimecycEnable (3) + `Back`.
- **Stepper/format:** `ambientMult` 0..2 step 0.05; `ambientFloor` 0..0.2 step 0.01; `pbrAmbientFloor`
  0..1 step 0.01; `pbrIblAmbientWeight` 0..2 step 0.05; sun ×4 0..2 step 0.05; `lightningIlluminatesWorld`
  ENUM `Sky only, Sky and objects`; `coronaZtest` ENUM base −1 `- (leave alone), PS2 (disable z-test),
  PC (force z-test)`.
- **Gates/dimming:** none on rows (`RowGatesFor` has no gate for these keys).
- **onEdit shims:** none.
- **Footer:** sun intensity notes ("documented range 0.0-2.0, default …"); `coronaZtest` note (no code patch
  written; SilentPatchSA owns the bytes); `altTimecycEnable` note.
- **Acceptance:** 2 pages; `ambientFloor` saturates at 0.2; `coronaZtest` cycles 3 values incl base −1;
  sun rows mirror the General section values.
- **Hardening:** duplicate keys exist in General (`sunCoronaIntensity` etc.) — single field, both rows
  show the same value when re-entered.

---

## Chapter 57 — Section — Peds

- **Section:** id `Peds` · label `Peds` · category `Vehicle & Peds` (slot 25) · no master switch · generic
  pane.
- **Inventory (5):** BOOL 4 (`pedOpaqueContract`, `pedAlphaTestEnable`, `pedTexResync`, `ragdollEnable`) ·
  ENUM 1 (`pedCullMode`) ⇒ all editable.
- **Groups:** Ped render-state contracts (4) · Ped features (1).
- **Pages (1):** P1 `Peds` = pedOpaqueContract, pedAlphaTestEnable, pedCullMode, pedTexResync, ragdollEnable
  (5) + `Back`.
- **Stepper/format:** `pedCullMode` ENUM base −1, 5 names `Default (leave game), 0 (same as Default),
  CULLNONE, CULLBACK, CULLFRONT`; booleans ON/OFF.
- **Gates/dimming:** none.
- **onEdit shims:** none.
- **Footer:** `pedCullMode` note (forces CULLMODE through all three layers…); `ragdollEnable` physics note.
- **Acceptance:** 5 rows + Back; `pedCullMode` wraps through 5 labels incl the `Default (leave game)` entry.
- **Hardening:** base −1 enum arithmetic (idx = v − base) must handle −1 correctly (`menu_native.cpp:578-582`).

---

## Chapter 58 — Section — Shadows

- **Section:** id `Shadows` · label `Shadows` · category `Lighting & Shadows` (slot 26) · no master switch ·
  generic pane (desc points at `docs/reports/shadow-receipts-runbook.md`).
- **Inventory (17):** BOOL 3 (`shadowStencilVolumes`, `shadowDecalPass`, `shadowContractEnable`) · INT 4
  (`fixShadows`, `fixShadowDecalBias`, `fixShadowNearPlane`, `shadowDarkness`) · ENUM 8 (`shadowMode`,
  `pedShadows`, `stencilShadows`, `shadowFilterQuality`, `shadowBlendMode`, `shadowPed`, `shadowVehicle`,
  `shadowStatic`) · NONE 2 (`shadowStateProbe`, `interiorShadowBracket`) ⇒ 15 editable / 2 read-only.
- **Pages (2):** P1 = shadowMode, pedShadows, stencilShadows, shadowFilterQuality, fixShadows,
  fixShadowDecalBias, fixShadowNearPlane, shadowDarkness, shadowBlendMode, shadowStencilVolumes + `More >` +
  `Back`; P2 = shadowDecalPass, shadowPed, shadowVehicle, shadowStatic, shadowContractEnable, shadowStateProbe,
  interiorShadowBracket (7) + `Back`.
- **Stepper/format:** `shadowMode` base 0 `Off (0), Legacy (1), Contract (2), Map (3)`; `pedShadows` /
  `stencilShadows` base −1 `Default (key absent), 0 / PS2, 1 / PC`; `shadowFilterQuality` base 0 3 names;
  `shadowBlendMode` base 0 3 names; `shadowPed/Vehicle/Static` base −1 `Follow (default -1), Force off (0),
  Force on (1)`; `fixShadows` 0..1 step 1; `fixShadowDecalBias` −1..2 step 1; `fixShadowNearPlane` −1..1
  step 1; `shadowDarkness` 0..100 step 1.
- **Restart flags:** `fixShadows`, `fixShadowDecalBias`, `fixShadowNearPlane` (RESTART badge).
- **Gates/dimming:** `RG_SHADOW_OFF` (9 keys, `menu_settings.cpp:129-135`) while `shadowMode=0` — text "Shadow
  mode is Off (shadowMode=0): this shadow setting is stored but not applied…". `pedShadows`/`stencilShadows`
  and the 3 startup ints are **not** in that list.
- **onEdit shims:** none.
- **Footer:** mode notes ([Shadows] surface inert), `fixShadows` startup master note, diagnostics notes
  (`shadowStateProbe`, `interiorShadowBracket`).
- **Acceptance:** `shadowMode=Off` dims exactly the 9 gated rows (not `pedShadows`/`stencilShadows`);
  startup ints show RESTART; the 2 NONE rows show `[RO]`.
- **Hardening:** most `[Shadows]` surface rows are documented inert (`menu_settings.cpp:529-583` notes) —
  footer must carry that wording so the user is not misled; no native gate beyond `RG_SHADOW_OFF`.

---

## Chapter 59 — Section — Advanced

- **Section:** id `Advanced` · label `Advanced` · category `Advanced` (slot 27) · no master switch · pane
  `DrawAdvancedPane` (`menu_sections.cpp:282-305`: Shields header, Advanced rows, noise tile readout +
  Regenerate button, INI Keys, All Settings).
- **Inventory (32):** BOOL 13 · BOOL8 2 (`debugOverlay`, `cloudRenderFix`) · INT 6 (`zwriteThreshold`,
  `zwriteThresholdGrass`, `zwriteThresholdPed`, `diagLevel`, `keySwitch`, `keyReload`) · FLOAT 1
  (`normalMapIntensity`) · NOISEQ 1 (`NoiseQuality`) · STATIC 4 (`privateHooks`, `forceWindShader`,
  `transparentLockon`, `explicitBuildingPipe`) · STATICB 3 (`disableClouds`, `disableGamma`, `fixPcCarLight`)
  · NONE 1 (`ps2grassFiles`) · INIINT 1 (`forwardPlusFallback`) ⇒ 23 editable (incl. NOISEQ) / 9 read-only.
- **Groups:** Dual-pass detail (8) · PS2 modulate detail (2) · Normal mapping detail (1) · Debug switches
  (3) · Profiler switches (2) · Utility noise texture (1) · Hotkeys (2) · Startup-only keys (restart
  required) (7) · Read by readIniFile but absent from skygfx.ini (1: `ps2grassFiles`) · Backported (ours-only)
  (5).
- **Pages (4):** P1 = dualPassDefault, dualPassBuilding, dualPassVehicle, dualPassPed, dualPassGrass,
  zwriteThreshold, zwriteThresholdGrass, zwriteThresholdPed, ps2ModulateBuilding, ps2ModulateGrass + `More >`
  + `Back`; P2 = normalMapIntensity, postfxDumpDebug, diagLevel, debugOverlay, profilerEnable,
  profilerGpuTimers, NoiseQuality, keySwitch, keyReload, disableClouds + `More >` + `Back`; P3 = disableGamma,
  fixPcCarLight, privateHooks, forceWindShader, transparentLockon, explicitBuildingPipe, forwardPlusFallback,
  ps2grassFiles, ambientNightClamp, legacyCompat + `More >` + `Back`; P4 = cloudRenderFix, stochasticTexturing
  (2) + `Back`.
- **Stepper/format:** alpha thresholds 0..255 step 5 (auto; [S] step 1); `normalMapIntensity` 0..2 step 0.05;
  `diagLevel` 0..2 step 1; `keySwitch`/`keyReload` 0..512 step 5 today — **[S] hex policy in ch68**: display
  `0x%X`, step 1, INI already written hex (`menu_sections.cpp:639-643`); `NoiseQuality` cycles 4 labels
  `32 px, 128 px, 512 px, 1024 px` through `menuGet/SetNoiseQuality`; booleans ON/OFF.
- **Restart flags (8 RO rows):** `disableClouds`, `disableGamma`, `fixPcCarLight`, `privateHooks`,
  `forceWindShader`, `transparentLockon`, `explicitBuildingPipe`, `forwardPlusFallback`.
- **Gates/dimming:** `normalMapIntensity` `RG_NORMMAP_PLG | RG_NORMMAP_ON`; read-only rows grey.
- **onEdit shims:** `diagLevel`→`diagLevelRowEdit`; `profilerEnable`→`profilerEnableRowEdit`;
  `profilerGpuTimers`→`profilerGpuRowEdit`; `NoiseQuality` special path (no `ptr`, no `onEdit`).
- **Footer:** long notes for startup keys, `NoiseQuality` tile mapping, `forwardPlusFallback` "Read ONCE at
  startup…", `ps2grassFiles` "PARSER DISABLED…". Noise tile regen stays in the overlay (no slot on P2) [S];
  the Diagnostics page (ch65) shows the tile readout.
- **Acceptance:** 4 pages; the 9 read-only rows never open the editor on Accept; `profilerEnable` toggles
  live; `NoiseQuality` changes the label readout only after `menuSetNoiseQuality`; `keySwitch` accepts 0..512
  and persists as `0x…`.
- **Hardening:** RK_NOISEQ has no `ptr` — bridge `RowGetInt` must branch to `menuGetNoiseQuality`; after
  `NoiseQuality` change the tile is not regenerated natively (parity gap 11) — footer should say "applies on
  next reload/F11".

---

## Chapter 60 — Shields tab — native section design

- **Problem [V]:** `tab="Shields"` has 7 rows (`menu_settings.cpp:436-464`: `spriteStateShield`,
  `coronaBlendShield`, `spriteFlushShield`, `effectsAlphaBlock`, `camRasterRepair`, `moonMaskAlpha`,
  `skidmarkAlphaFix`; all `rWn` RK_BOOL with notes); there is no `MenuSection` id `"Shields"`; ImGui reaches
  them only through `DrawAdvancedPane` (`menu_sections.cpp:286-287` `DrawRowsFrom(rows, "Shields", …)`);
  native sections filter `row.tab == section.id` so the 7 rows are unreachable (parity gap 9; 356/363 → this
  closes the last 7 → 363/363 by parity count, 361/361 by source re-count).
- **Design [S]:** add a **native-only virtual section** — do **not** append to `s_menuSections[]`
  (`menu_sections.cpp:75-171`), which would change `kSectionCount`/the ImGui sidebar and the Reset-section
  modal's section list (`debugmenu_ui.cpp:1195` reads `s_menuSections[s_activeSection]`).
- **Bridge shape [S]:** `NativeBridge_SectionCount()` returns `kSectionCount + 1` (29); index 28 returns id
  `"Shields"`, label `"Shields"`, and a native-only desc; all other indices unchanged. Row filtering stays
  `row.tab == "Shields"` → 7 rows, no new row code.
- **Tree placement [S]:** 8th ROOT category `Shields` with `kCat_Shields[] = { 28 }`; ROOT items become
  8 categories + `Save INI` + `Open overlay (full)` + `Back` = 11 items (slot 10 = Back, Y=400).
  Alternative (category `Advanced` = {27, 28}) rejected: it changes the ROOT row count less but nests a
  second header-less section under a category that is already one section.
- **Native page (1):** P1 `Shields` = spriteStateShield, coronaBlendShield, spriteFlushShield,
  effectsAlphaBlock, camRasterRepair, moonMaskAlpha, skidmarkAlphaFix (7) + `Back` (slot 7, Y=310).
- **Stepper/format:** all BOOL ON/OFF; no gates; no onEdit; auto-persist via `PersistConfigAndExtras`
  (Config fields, so `saveConfigTo` covers them; `spriteStateShield` is also range-clamped 0..1 in
  `ClampMenuRanges` `menu_sections.cpp:450-457`).
- **Footer:** each row's note ("Gates the per-draw ALPHAFUNC/ALPHAREF/…", "Gates effectsForceAlphaBlock…",
  etc.); desc line: "Render-state bisect levers".
- **Reset-section:** works with the virtual section because the ImGui modal matches `r.tab == sec.id`; the
  native confirm (ch66) uses the same `tab == "Shields"` filter.
- **Acceptance:** ROOT row `Shields` → 7 rows; toggling `spriteStateShield` writes `spriteStateShield=`;
  ImGui sidebar still shows 28 sections and `Advanced → Shields & State integrity` still lists the 7 rows
  (no duplicate registry rows created).
- **Hardening:** keep the virtual section index as a named constant (`kVirtualShieldsSection = 28`);
  `kCat_*` arrays stay `unsigned char`; native desc must not be passed to `DrawSectionPane` (ImGui only).

---

## Chapter 61 — Presets page (native preset browser)

- **Data [V]:** 17 presets — `III PS2, III Xbox, III PC, VC PS2, VC Xbox, VC PC, SA PS2, SA Xbox, SA PC,
  LCS PS2, VCS PS2, IV Xbox 360, IV PC, Best PC (Default), skygfxplusultramaxdeluxe, Vanilla, Vanilla+QoL`
  (`presets_table.cpp:4-22`, `NUM_PRESETS = 17`); `ApplyPreset` (`presets.cpp:20-82`); `ApplyVanillaBaseline`
  for the two Vanilla entries; `PresetDivergentField` (`presets.cpp:90+`) flips saved `gamePreset` to
  `CUSTOM` when a live edit diverges. ImGui entry points: Style combo + PS2/Xbox/PC/IV/Modern + Reload INI
  (`debugmenu_ui.cpp:932-980`); native currently has none (parity gap 1).
- **Access [S]:** ROOT row `Presets` (slot 8 per the ch31 ROOT layout; `PT_PRESETS` page, title `Presets`).
- **Page model [S]:** P0 status row `Game preset` (RO, IK_INFO): value = `presetNames[config->preset]`, or
  `Custom` when `preset < 0 || preset >= NUM_PRESETS` or `PresetDivergentField(config) != NULL`. P1 title
  `Presets` = status + 9 presets (III PS2 … SA PC) + `More >` + `Back`; P2 title `Presets` = LCS PS2 …
  Vanilla+QoL (8) + `Back`.
- **Apply flow [S]:** Accept on a preset row opens a confirm page (ch66) titled `Confirm`: row 0
  `Apply <name>` → `ApplyPreset(config, idx); resetValues(); derivePipelineFromPipes(config); PersistConfigAndExtras();`
  then pop to Presets; row 1 `Cancel`. Log `[NativeMenu] set preset=…` + the built-in `[Preset] applied=…`
  receipt (`presets.cpp:79-81`). No restart required: `ApplyPreset` writes only live fields
  (`presets.cpp:46-74`) — footer states that; `qualityPreset` (restart, RO) lives on Main and is untouched.
- **Details pane via helper footer [S]:** selected preset row's footer = `building=<name> vehicle=<name>
  filter=<name> grade=<0/1> ssao=<0/1> trails=<0/1>` derived from `presetConfigs[idx]` column names with
  sentinel columns (`-1`) shown as `(keep)`. Requires a bridge accessor over `presetConfigs[]` (not exported
  today — gap in `menu_native.h:23-47`).
- **Preset-owned INI note [S]:** P0 status footer: "Presets own the keys they list; a manual edit moves
  gamePreset to Custom on save (PresetDivergentField)." Mirrors `DrawEffectiveSummary` wording
  (`menu_sections.cpp:587-589`).
- **'Custom' handling [S]:** `Best PC (Default)` and `skygfxplusultramaxdeluxe` are ordinary rows; `Custom`
  is **not** a selectable row — it only appears as the P0 status value. Selecting a preset always clears
  Custom.
- **Acceptance:** ROOT shows `Presets`; 2 pages; applying `SA PS2` logs the receipt, sets `gamePreset=6` on
  save, and returning to Main shows `gamePreset (index)` updated; editing any preset-owned row later makes
  P0 read `Custom` after save.
- **Hardening:** preset index bounds-checked before `ApplyPreset`; confirm page re-validates the index from
  `NativeBridge_RowKey`-style identity (store index + name, compare name at accept); apply is SEH-fenced;
  do not apply on Left/Right.

---

## Chapter 62 — Search / Changed-only page (native UX decision)

- **Data [V]:** `RowIsChanged` (exact ints/bools/enums; float epsilon 1e-4; rows without `kKeyDefaults`
  always "changed") and `RowMatches` (`menu_rows.cpp:582-634`; `s_filterChanged`); ImGui search + Changed
  checkbox `debugmenu_ui.cpp:1073-1090`; native has none (parity gap 3).
- **Decision [S]:** no text search natively (page model has no `IK_INPUT` kind — parity gap 14); ship a
  **Changed page** reached from ROOT row `Changed (N)` (slot 9 per ch31; `PT_CHANGED`, title `Changed (N)`).
  N is recomputed on every ROOT build; `(0)` keeps the row enabled and opens the empty-state page.
- **Listing [S]:** source = `GetSettingRows()` in registry order, deduped by key using `GetCoverageRows`
  identity (keeps first occurrence; same rule as `DrawReferenceTab` `menu_sections.cpp:26-41`), filtered by
  `RowIsChanged`; exclude menu-local rows with no parser default (`vanillaMode`, `reflectionStyle`,
  `ivGradePreset`, `waterPreset`, `radiosityType` — they have no `kKeyDefaults` entry so `RowIsChanged`
  returns true; exclude by key list [S]).
- **Pages:** title `Changed (N)`; N changed rows → same 10/11 rule; empty state: one RO info row
  `All settings are at their parser defaults` + `Back`.
- **Row display:** label = row label; value = current formatted value; footer = `section › key  default X`
  ([S] uses `RowSection`/`RowDefaultStr` — bridge accessors needed). Accept on a row edits as usual
  (same `ApplySettingEdit`); RO rows keep `[RO]` + overlay-on-accept. Editing a changed row to its default
  removes it on the next rebuild — [S] rebuild only on page pop, not mid-page, to keep cursor stable.
- **Reset-all confirm:** last content row on the final page = `Reset all N to defaults…` nav row → confirm
  page (ch66) listing `Reset N row(s)` / `Cancel`; applies `ResetRowToDefault` over the same filtered list
  and logs `[NativeMenu] reset changed N rows`.
- **Optional filter presets [S]:** a leading RO status row `Filter` cycling with Left/Right:
  `Changed only` → `All rows` (drops the changed filter, shows the whole deduped registry — effectively the
  INI Keys list with editing) → back; default `Changed only`; state is session-only.
- **Acceptance:** after changing 3 settings the ROOT row reads `Changed (3)`; page lists exactly those 3;
  Reset-all restores Default and drops them; N=0 shows the empty info row.
- **Hardening:** N computed on page build, not per frame; dedupe vector bounded; no allocations inside the
  draw hook (build list into a bounded static array of row indices, cap 512 with truncation receipt).

---

## Chapter 63 — Info pages — INI Keys reference

- **Data [V]:** every registry row, deduped by key, greyed included (`DrawReferenceTab`,
  `menu_sections.cpp:16-55`; `DrawReferencePane` `774-779`); INI section = `RowSection(r)` → `"SkyGfx"`
  except `NoiseQuality` → `"General"` (`menu_settings.cpp:2253-2257`); default = `RowDefaultStr`
  (`1794-1809`, from `kKeyDefaults`); current = `RowValueStr` (`2259+`). 318 unique keys (parity §5).
- **Native shape [S]:** RO page titled `INI Keys`; rows are synthetic IK_SETTING-like entries pointing at the
  deduped registry rows (reuse `IK_SETTING` + a `readOnlyView` flag so `FormatRowValue` works), label = key,
  value = current value + ` [RO]`; Accept opens the overlay as today (RO rule) or is a no-op [S: no-op, since
  the overlay is reachable from ROOT/Diagnostics; choose no-op to keep the page calm].
- **Pages:** 32 pages at the 10/11 rule (31 × 10 + final 8; `More >` on pages 1..31) — title `INI Keys`
  on every page; footer = `[<SkyGfx|General>] <key>  default <d>  range <lo>..<hi>`.
- **Format:** default via `RowDefaultStr` (`%g` for floats, ints exact; `n/a` when no default);
  enum default shown as the numeric default (matches `RowDefaultStr` [V]).
- **Footer/empty:** if `kKeyDefaults` lacks a key, footer shows `no parser default`.
- **Acceptance:** first row `pipeline` → value = current pipeline name + ` [RO]`, footer `[SkyGfx] pipeline
  default 0`; `NoiseQuality` footer shows `[General]`; 32 pages, last page 8 rows + Back; no row editable.
- **Hardening:** rebuild list only on open/registry change (318 entries × 10/11 rule is cheap but keep it
  timing-safe: build indices in `BuildCurrentPageItems`, SEH-fenced); avoid per-frame `std::string`
  (`DrawReferenceTab` uses `std::vector<std::string>` — native must not copy that pattern inside hooks).

---

## Chapter 64 — Info pages — All Settings coverage + Effective summary

- **Data [V]:** `GetCoverageRows` (deduped, retabbed `"All Settings"`, grouped by `CoverageGroupIndex`,
  `menu_settings.cpp:2208-2240`); `DrawAllSettingsTab` coverage header lines `menu_sections.cpp:732-760`;
  `DrawEffectiveSummary` `571-598` (pipeline/building/vehicle/filter/water; PBR→Modern note; stored preset
  note; colour-filter pass / pipe chain / grade; `pipelineOverride` note). Counts in the coverage comment:
  Config fields 436, live 235 (`menu_settings.cpp:1578-1590`); registry 363 rows / 318 unique keys /
  40 duplicated keys / 85 rows (parity §5); editable 329/363 = 90.6% overall, 329/356 = 92.4% of reachable
  (before ch60).
- **Native pages [S]:**
  - `All Settings` (RO) — P1: `Rows` = 361 (source re-count; parity says 363 — gap), `Unique keys` = 318,
    `Editable` = `329 (90.6%)` (headline figure [V] parity), `Read-only` = 27, `Duplicates` = 40 keys,
    `Subsystem groups` = N (counted like `DrawAllSettingsTab`), `Shields rows` = 7, `Unreachable` = 0 (after
    ch60); then `More >`; P2.. = the deduped coverage rows as RO key/value pairs (same 10/11 rule, 32 pages).
  - `Effective` (RO) — P1: `Pipeline`, `Building pipe`, `Vehicle pipe`, `Filter` (effective; `Modern` under
    PBR), `Water style`, `Colour filter pass` (on/bypass), `Pipe chain` (on/off), `Reflection` (on/off),
    `IV grade`, `Stored preset` (`name (idx)` or `Custom`), `pipelineOverride` (`-1` or value) = 11 rows +
    `Back` (title `Effective`).
- **Format:** values from `PipeName/BuildName/VehName/FilterName/WaterName/PresetName` equivalents
  (`menu_sections.cpp:535-569`); no editable rows; footer carries the long explanations ("PBR forces Modern…",
  "Presets are applied at load / by the Style combo; they do not continuously override…",
  "pipelineOverride=N is active…").
- **Acceptance:** `All Settings` P1 shows the counts; `Filter` row reads `Modern` when pipeline=PBR and the
  stored `colorFilter` differs while the footer explains the override; `Stored preset` shows `Custom (11)`
  for `best pc` after divergence; no row accepts an edit.
- **Hardening:** counts recomputed on page build (registry may rebuild on config switch); do not call
  `GetCoverageRows()` every frame (it allocates on rebuild only — safe, but read from a cached pointer
  validated by size/config, as the function itself does).

---

## Chapter 65 — Diagnostics page (read-only live readouts)

- **Data [V]:** `DrawLiveDiagnostics` (`menu_sections.cpp:661-730`): subsystem state (`pipeline`,
  `buildingPipe`, `vehiclePipe`, `colorFilter` + effective, `colorFilterEnable`), `modeManager`, grade,
  preset, configs, state bits (`texAlphaClassify`, `stateBaselineEnable`, `defaultCbShaderHygiene`, cloud
  six-pack), `coronaZtest`/`sunGlare`/`neoDrops` capability, pipe chain, normal map, normal buffer/velocity,
  water, forwardPlus (`g_fpNumLights`, `g_fpGpuLightCount`), `ForwardPlus_StatsText` line, profiler globals,
  `INI:` path, `d3d9device`/`g_iblTex`/`g_intzSurf`, frame stats via `PfFrameInfo` (ms/min/avg/max, draws,
  verts, tris, psBinds, vsBinds), `PfNotesSnapshot`; noise tile readout `g_CurrentNoiseSize` /
  `g_pUtilityNoise` (`menu_sections.cpp:292-293`).
- **Native shape [S]:** RO page `Diagnostics` built from synthetic IK_INFO rows (label → value), one metric
  per row; pages: P1 `Forward+` (forwardPlus enable/debug/fallback INI, lights, gpu lights, stats line
  split into up to 4 short rows), P2 `Frame` (ms, min, avg, max, draws, verts, tris, psBinds, vsBinds,
  profiler notes head), P3 `State` (pipeline/building/vehicle/filter/effective, mode, grade, preset,
  configs, state bits, corona/sunGlare/neo, pipeChain, normalMap, normalBuffer, water, INI path, pointers),
  P4 `Tools` = `Noise tile: 512x512 (resident)`, `Regenerate noise now` (action → `GenerateUtilityTexture`
  like `menu_sections.cpp:295-298`), `Open overlay (full)` (relocated ROOT item), `Back`.
- **Refresh cadence [S]:** values re-read every frame (cheap getters) but text formatting throttled to
  250 ms for frame counters and 1000 ms for the Forward+ stats string; rebuild page structure never (fixed
  rows); no dynamic allocation; store previous frame's formatted strings in a static buffer to avoid
  flicker. Forward+ stats readout hidden (row value `(forward+ off)`) while `forwardPlusEnable=0`, matching
  the ImGui pane's conditional (`menu_sections.cpp:268-274`).
- **Footer:** `PfNotes` tooltip text ("PfNote ring from src/render/profiler.cpp…"); pointer rows note
  "read-only snapshot".
- **Acceptance:** opening Diagnostics never changes any Config value; frame ms changes over time without
  cursor jumps; `Regenerate noise now` shows a receipt log line (`menu_sections.cpp:295-298` path) and the
  tile row updates; `Open overlay (full)` still opens the overlay.
- **Hardening:** all pointer formatting `%p`; SEH-fence `ForwardPlus_StatsText`, `PfFrameInfo`,
  `PfNotesSnapshot`; `PfFrameInfo` cost measured (throttle guards against per-frame spam); never call these
  from the input hook.

---

## Chapter 66 — Confirmation & unlock flows

- **Section reset confirm [V reference]:** ImGui modal `ResetSectionConfirm` (`debugmenu_ui.cpp:1185-1254`)
  counts rows where `!RowIsGrey && ptr/default exist && RowIsChanged` and resets via `ResetRowToDefault`,
  logging `reset section <label>: N row(s) -> parser defaults`. **Native [S]:** confirm page type
  `PT_CONFIRM` with `PT_CONFIRM_RESET_SECTION`: title `Confirm`; row 0 `Reset N changed row(s) in
  "<label>"` → loop `ResetRowToDefault` over the collected `p.section` rows (same filter), log
  `[NativeMenu] reset section=<label> rows=N`, pop back to the section page (rebuild); row 1 `Cancel` →
  pop. Reached from a `Reset section…` nav row appended to the last page of every section page when space
  allows; for full pages, make it the target of `Back`? No — [S] place `Reset section…` as the last content
  row of the **first** page's footer? Decision: add it behind the section's first page `More >` chain end
  is wrong; simplest: bind Accept-with-Right on the section title? No input on titles. **Chosen [S]:**
  append a synthetic nav row `Reset section…` after the last registry row on the section's final page; if
  that page has 11 rows already, the last row spills to a new 11-row page containing the remaining row(s) +
  `Reset section…` + `Back`. This keeps 12 slots and gives every section a reset entry.
- **Apply-preset confirm [S]:** `PT_CONFIRM_PRESET`: row 0 `Apply <name>` (calls
  `ApplyPreset(resetValues, derive, persist)`), row 1 `Cancel`. Preset index+name captured at push and
  re-checked at accept (`ch61`).
- **Reset-all (Changed page) confirm [S]:** `PT_CONFIRM_RESET_CHANGED`: `Reset N row(s) to defaults` /
  `Cancel`; logs `[NativeMenu] reset changed rows=N`.
- **Override/unlock flows [V]:** water profile lock (`[lock]` when `waterOverrides.IsOverridden(f)`,
  click clears — `menu_rows.cpp:332-357`; clearing helper not exported yet) and reflection lock
  (`[lock]` when `ReflectionFieldOverridden(f)`, click calls `ReflectionFieldReset(f)` — `menu_rows.cpp:364-392`,
  `ReflectionFieldOverridden/Reset` in `menu_presets.cpp:412-436`). **Native [S]:** on a row that carries
  `waterField`/`reflField` and is overridden, Accept (not L/R) opens a mini confirm: `Reset <label> to
  profile constant` → `ReflectionFieldReset(f)` / clear water override bit + `FinishRowEdit` + persist / or
  `Cancel`. The PBR hard override of `colorFilter` is **not** unlockable: Accept on that row shows footer
  "PBR forces the colour filter to Modern every frame" with no action.
- **RO/restart gate:** restart rows (ch31 list) are grey; Accept opens the overlay (existing) and the
  footer adds `RESTART required` — no unlock path [S].
- **Acceptance:** resetting SSAO after changing 3 rows resets exactly 3 and re-reads all values; cancel
  leaves the INI untouched; water/reflection lock rows are only offered when the override predicate is
  true; receipts appear in `skygfx_dbg.log`.
- **Hardening:** collect targets into a bounded pointer/index array before writing (no mutation while
  iterating the registry); SEH fence around each `ResetRowToDefault`; persist once after the batch.

---

## Chapter 67 — Helper footer text catalogue

- **Sources [V]:** `r.note` strings (4th/10th macro args, `menu_settings.cpp:271-1505`); `RowInactiveReason`
  texts (`menu_settings.cpp:1841-1916`, one per gate); `RowHardOverride` reason (`1816-1832`);
  `RowWarnReason` (always NULL today, `1922-1927`); vanilla action-driven helper keys — action 2→`FEH_BPO`,
  action 5→`FEH_JMP`, default→`FET_MIG` (`MenuManager.cpp:978-1001`, art-direction §3); `DisplayHelperText`
  style: FONT_MENU 0.4/0.6, RIGHT, edge 0, white, x=`StretchX(610)`, `y=H−StretchY(10)`, `PrintStringFromBottom`
  with alpha fade 300 → −2 per >10 ms tick → reset <1 (art-direction §3/§5; conventions §2).
- **Priority order [S] (first non-empty wins):** (1) hard override reason; (2) inactive reason (gate);
  (3) `RowWarnReason` (reserved hook); (4) row `note` first sentence/line (fit to one footer line); (5) for
  RO rows: the grey reason = the row's own note (catalogue below); (6) default action text via
  `DisplayHelperText` (`FEH_JMP` on nav rows, `FEH_BPO` on Back, `FET_MIG` on setting rows).
- **Rendering [S]:** for (1)–(4) draw our own footer string in the vanilla helper style at the vanilla
  position with a mirrored alpha state (300 start on selection change, −2 per >10 ms, reset below 1; never
  fade the active row's text while it is selected — reselect resets to 300); call `DisplayHelperText(self,
  NULL)` only when falling through to (6) so vanilla picks its key. No second line: text must be truncated
  with a trailing `...` to fit from x≈300 to x=610 at scale 0.4/0.6 (measure with `GetStringWidth` once per
  selection [S]).
- **Grey/RO reason catalogue:** GTA IV dead/reserved (`ivGradeMaskSaturation/Curves` "Reserved: …",
  `ivSaturation/ivCurves` "[dead] postfx.cpp does not read…", `ivWater/ivShadows/ivPeds/ivWeather`
  "[dead] … no consumer"); SSAO `ssaoKernelSize` "Not wired to the shader…", `ssaoSampleCount` "Fixed at 16
  samples in the shader…"; Radiosity `rageRadiosity` RAGE-SS description; Vegetation `grassIntensityVar`
  "STAGED - no live variable yet…"; Shadows `shadowStateProbe` / `interiorShadowBracket`; General
  `qolVanillaProfile` / `hudSpriteFix`; Main `qualityPreset` "LOAD-TIME ONLY…" and `gamePreset`; Advanced
  startup keys (`privateHooks`, `forceWindShader`, `explicitBuildingPipe`, `forwardPlusFallback` "Read ONCE
  at startup…", `ps2grassFiles` "PARSER DISABLED…").
- **Inactive reason catalogue:** the 24 strings at `menu_settings.cpp:1852-1914` verbatim (PBR/dim/off
  phrasing). Do not paraphrase — the footer is the only place they appear natively (parity gap 7/21).
- **Footer must not collide:** last row is always centred `Back` at Y≤430; footer band is y>427, x>520
  (art-direction §6) — our custom footer uses the same right-aligned origin, so no extra guard is needed
  beyond not drawing a right-column value on the Back row.
- **Acceptance:** selecting a gated row shows the exact `RowInactiveReason` string; selecting `gamePreset`
  shows the LOAD-TIME text in non-faded white then fades per vanilla; selecting `Back` shows `FEH_BPO`;
  selecting a `More >` row shows `FEH_JMP`.
- **Hardening:** footer buffer 160 chars, bounded copy; no allocation; re-evaluate priority every draw from
  the live row so gate changes appear immediately.

---

## Chapter 68 — Input polish catalogue

- **L/R routing [V]:** L/R on setting rows = edit (`ApplySettingEdit(dir)`); accept = toggle/enum advance
  for BOOL/BOOL8/MASK/ENUM/NOISEQ and overlay-open for INT/FLOAT/RO/NOISEQ? (NOISEQ accept advances +1,
  `menu_native.cpp:1039-1041`); L/R on nav rows swallowed (`1053`). Debounce 200 ms applies to L/R only
  (`kEditDebounceMs = 200`, `menu_native.cpp:85,1031-1036`; accept is not debounced — polish §1).
- **L/R source:** vanilla `CheckFrontEndLeftInput/Right` includes key, analog and D-pad edges (conventions
  §3); the hook receives `pressedLR` from `ProcessMenuOptions` (`menu_native.cpp:1002`). Held repeats are
  emitted by vanilla through the 200 ms slider gate; our debounce matches it.
- **Step tables [V]:** floats — key overrides `heightFogDensity 0.0005`, `godRaysExposure 0.001`,
  `ssaoDepthThreshold 0.001`, `tonemapBlackLift 0.005`; else range-based (≤0.1→0.001, ≤1→0.01, ≤5→0.05,
  ≤20→0.1, else 1.0) (`menu_native.cpp:496-536`). Ints — key overrides `envMapSize 128`,
  `reflectionMsaaLevel 2`, `fireFxMaxPuffs 16`, `trailsLimit 5`, `trailsIntensity 5`, `blurLeft/Top/Right/
  Bottom 10`, `heightFogStartHeight 5` (float row — inert); else range ≤200→1, >200→5 (`502-545`).
- **Planned table corrections [S]:** move `heightFogStartHeight` to the float table (5.0); add int overrides
  `zwriteThreshold* = 1`, `radiosityIntensity = 1`, `vehPBRLayers = 1`, `keySwitch/keyReload = 1`;
  add float tier for `waterSpecularPower` (1..1024 → 16), `skinSpecularPower` (0..100 → 5), `envPower`
  (1..128 → 4).
- **Acceleration [S]:** once a row has received ≥8 consecutive L/R edits within 2 s (no accept/nav in
  between), multiply the step by 4 (cap at 8×); reset on selection change or 500 ms idle. Vanilla has no
  acceleration (only the 200 ms repeat), so this is an explicit SkyGFX+ extension kept behind the same
  200 ms gate.
- **Hex hotkey policy [S]:** `keySwitch`/`keyReload` display `0x%X` (upper-case, `0` for unbound), step 1
  with acceleration ×16 in the fast tier; INI stays hex (`menu_sections.cpp:639-643`); footer:
  "scan code; 0 = unbound; INI is hex". No capture mode natively (would need raw-input UI) — overlay does
  editing if needed.
- **Discrete step contract:** ENUM wraps at both ends incl `Custom` (after sync hook, gap 8); BOOL/BOOL8/
  MASK flip on L, R or Accept; NOISEQ cycles 0..3; INT/FLOAT clamp at lo/hi and quantise floats with
  `floorf(nv/step + 0.5f)*step` (`menu_native.cpp:612-615`).
- **Sounds [V]:** ids START 0, SELECT 1, BACK 2, HIGHLIGHT 3, ERROR 4, NOISE_TEST 5 via
  `ReportFrontendAudioEvent 0x506EA0` (conventions §3); vanilla `UserInput` emits HIGHLIGHT on move,
  SELECT on accept, BACK on back, because our rows use types 12/11 and actions 5/2; no extra calls were
  added (polish §1). **Policy [S]:** do not add custom sound calls for edits (vanilla slider actions do not
  emit SELECT per step except on special screens — conventions §3).
- **Controller notes [S]:** analog stick edges behave like L/R; hold-repeat only through the 200 ms gate;
  no new button bindings; Accept on a confirm row follows the same accept path.
- **Acceptance:** one L/R press = one step (never two within 200 ms); accept toggles immediately regardless
  of the debounce timer; holding L across a 0..255 int advances in 5s worth of steps then accelerates;
  `keySwitch` shows `0x41`, not `65`.
- **Hardening:** `g_lastEditTick` reset on page change; ticks via `GetTickCount` wrap-safe subtraction
  (`now - last` unsigned); clamp and quantise before any write.

---

## Chapter 69 — Page staleness & rebuild triggers

- **Registry rebuild [V]:** `GetSettingRows()` rebuilds when the vector is empty or `rowsCfg != config`
  (config slot switch / `setConfig`), re-resolving all pointers (`menu_settings.cpp:1538-1545`); native
  pages store row **indices + key strings** and re-validate by key (`ResolvePageRow`,
  `menu_native.cpp:350-361`), returning `?` and swallowing edits on mismatch (parity gap 17: no rebuild on
  size change). `GetCoverageRows` additionally rebuilds when `src.size()` changes (`menu_settings.cpp:2219`).
- **Trigger table [S]:**

| Event | What becomes stale | Action |
|---|---|---|
| Config slot change (`setConfig`/named Config combo `debugmenu_ui.cpp:1258-1313`) | row indices, page row lists, Ref pointers | close native page (`ClosePageToAdvanced`) or `RebuildPage` + clamp `rowOffset`; safest: close [S] |
| `reloadAllInis()` / `refreshIni` (F11) | `config` fields, `config` pointer possibly same, `rowsCfg` same → **same indices** | values refresh by draw; re-run `RebuildPage` only if row count changed |
| `ApplyPreset` (ch61) | values only; registry count unchanged; preset-row `PresetChoice` states stay whatever they were | no rebuild; re-sync `*SyncChoice` next build |
| `onEdit` shims (`pipeline`, `pipelineOverride`, `gta5Mode`, `cfEnableRowIntent`, `vanillaMode`) | dim/gate state and preset-choice state | no structural rebuild; values/gates re-read per frame. `vanillaMode` flips many Config fields → next draw shows them |
| `NoiseQuality` / `GenerateUtilityTexture` | tile readout only | none |
| Section list changes (`kCats`, virtual Shields from ch60) | ROOT/category page item counts | compile-time tables; rebuild ROOT once at `OpenNativeRoot` (already) |
| Config slot switch **while page open** (from overlay) | everything | stale-state guard: if screen != 4 restore slot-4 backup and deactivate (`menu_native.cpp:1009-1014`); extend [S] to also deactivate when `NativeBridge_RowCount()` differs from `g_pageRowCountAtBuild` |
| Row-count change (future registry edits) | page item lists, `More >` thresholds | `RebuildPage` at the top of the draw/input hook before dispatch when count differs; clamp `rowOffset` (`menu_native.cpp:426-428` already clamps to 0) |
| Page pop from a confirm after batch reset | values + changed flags | `RebuildPage` on pop |

- **Safe rebuild points [V/S]:** only (a) `HandleAcceptOnItem` after push (`menu_native.cpp:948,963,978`),
  (b) `OpenNativeRoot`, (c) top of `NativeMenu_DrawPage`/`NativeMenu_HandleProcessMenuOptions` **before**
  reading `g_items` (never between building items and `BuildScreenFromItems`), (d) after a batch reset.
  `RebuildPage` invalidates the option-count cache (`menu_native.cpp:921`, polish §1). Never rebuild inside
  a row edit or during `FinishRowEdit` (onEdit may read registry state).
- **Preset sync trigger:** call `ReflectionStyleSyncChoice`, `RadiositySyncChoice`, `WaterPresetSyncChoice`,
  `IvGradePresetSyncChoice` at the start of `BuildCurrentPageItems` for the section being built (page-map
  §4.3; parity gap 8) — not per row per frame.
- **Acceptance:** switching config slot then returning to the native menu shows consistent values (never
  crashed rows); a page left open across `reloadAllInis` (F11) still edits the live row; deleting/adding
  registry rows (dev build) rebuilds pages at the next hook tick with cursor clamped.
- **Hardening:** keep `g_pageRowCountAtBuild`; SEH-fence `RebuildPage` (already `924-935`); no pointer
  caching across frames; all sync helpers wrapped by bridge under SEH.

---

## Chapter 70 — Per-page visual acceptance script

Reference: vanilla screens 4/27 conventions (`native-menu-vanilla-conventions.md` §2/§3, art-direction §6).
Check on screen for **every** page:

| # | Look at | Expected |
|---|---|---|
| 1 | Backdrop | black frame + back7 256×256 top-right panel intact (`m_BackgroundSprite` untouched; art-direction §1) |
| 2 | Title | FONT_GOTHIC 1.3/2.1, edge 1, `(172,203,241)`, drop black, LEFT at `(40,28)`; ROOT `SkyGFX+`, category name, section label on ALL pages incl continuation pages; `+` glyph renders (fallback `SKYGFX PLUS`) |
| 3 | Row grid | labels at `X=57`, Y = 100,130,…,430; glyph height 18 px; hover band 26 px matches row (row mouse hover selects the row) |
| 4 | Row style | FONT_MENU 0.7/1.0 edge 2, drop black; selected row light blue **only** when `m_bMapLoaded`; others `(74,90,107)` |
| 5 | Arrow | sprite 0 white at left of the selected label (`x−40`, rect `{xOff, y−5, xOff+32, y+47}`), hidden on screens 13/14/18/MAP/BRIEF |
| 6 | Values | right-aligned at `StretchX(600)`, edge 1, inherits row colour; ON/OFF for BOOL/BOOL8/MASK; enum name only; bare numbers; RO rows show ` [RO]` in `(14,30,47)` |
| 7 | Nav rows | `More >` / `Back` centred at X=320 at Y=400/430 (or slot N), no right value; selection colour + arrow apply |
| 8 | Footer | right-bottom **one line** (white, fading) with the row note/reason or vanilla `FET_MIG`/`FEH_JMP`/`FEH_BPO`; never overlaps Back (y>427, x>520) |
| 9 | No forbidden art | no checkboxes, `<`/`>`, per-row sliders, filled highlight bars, new textures, panels, dividers, fades/slides |

**Page-type script (one screenshot each):**
1. ROOT — 8 category rows + `Presets` + `Changed (N)` + `Save INI` + `Back` (12 slots, Back at Y=430);
   `Open overlay (full)` reachable from Diagnostics.
2. Category `PostFX` P1 (10 + More > + Back) and P2 (6 + Back, title still `PostFX`).
3. Section `SMAA` (1 row + Back) — smallest page.
4. Section `Overview` P1 (10 + More + Back) and P5 (9 + Back).
5. Section `Water` P2 — duplicate `Parallax` row appears both here and P1; lock marker visible only when
   overridden (`test: set an override, reopen`).
6. Section `GTA IV` P1 — mask bits ON/OFF, two `[RO]` reserved rows.
7. Section `Film grain` — double `Grain filter` label decision (ch43) visible.
8. Section `Shields` (ch60) — 7 rows + Back.
9. `Presets` P1/P2 + confirm page; status row `Game preset` `Custom` after a divergent edit.
10. `Changed (N)` page with 3 changed rows and the Reset-all confirm.
11. `INI Keys` P1 + last page; `All Settings` P1 counts; `Effective` P1 PBR lock line.
12. `Diagnostics` P1–P4, frame counters ticking; `Regenerate noise now` updates tile row.
13. Screen 27 `SkyGFX+` row at `(320,360)` selected colour/arrow, Back at `(320,390)`; exiting returns to it.

**Receipts to grep in `skygfx_dbg.log` per pass:** `[NativeMenu] page open name=ROOT …`, `page open
category=…`, `page open section=…`, `page open name=… (more)`, `page pop name=…`, `set key=… value=…`,
`save INI requested`, `[Preset] applied=…`, `[Menu] reset section …`, `[NativeMenu] page close -> screen=27
item=7`.

**Acceptance sign-off:** all 9 universal checks pass on every page type; no row exceeds 12 slots; no page
title deviates from the ch31 table; the helper footer never truncates mid-glyph (truncate with `...`).

---

## Gaps noticed while deriving this part

- GTA IV row count: parity §1.1 says 24 rows; source re-count at this snapshot is **22**
  (`ivGradeEnable`, 5 masks, 2 reserved NONE, preset, 7 live floats, 2 STATICF dead, 4 STATIC dead). Total
  source rows = **361**, not 363; reachable becomes 361/361 after ch60 (parity framing 356/363 → 363/363).
- Film grain: `grainEnable` and `grainFilter` share the label `Grain filter` (`menu_settings.cpp:1146,1154`)
  and render on the same page.
- Height fog: `heightFogStartHeight` is a FLOAT row whose step override sits in `kIntKeySteps` only
  (`menu_native.cpp:512`) → effective step 1.0 instead of 5.0.
- Wide ints at auto step 5: `vehPBRLayers`, `zwriteThreshold*`, `radiosityIntensity`; and hex keys
  `keySwitch/keyReload` at 0..512 step 5 (parity gaps 15–16) — ch68 corrections.
- Shields 7 rows unreachable (parity gap 9) — closed by ch60's virtual section.
- Preset-choice sync helpers (`*SyncChoice`) are not bridged yet (`menu_native.h:23-47`); ch61/63/64/65/66
  also need bridge accessors for `RowDefaultValue/RowDefaultStr/RowIsChanged/RowHardOverride/
  RowInactiveReason/ReflectionFieldOverridden/ReflectionFieldReset/waterOverrides` and `presetConfigs[]`.
- `RowWarnReason` is always NULL — the warn tier in ch67 is reserved plumbing.
- `ClampMenuRanges` is not run natively (parity gap 18) — tonemap min/max pin and chrome/ambient clamps rely
  on the stepper and on load/save clamps; ch42 pins min≤max before persist.
- ROOT item budget: adding Shields (ch60), Presets (ch61) and Changed (ch62) forces `Open overlay (full)` off
  ROOT; it moves to Diagnostics (ch65) and stays on empty-section fallbacks (`menu_native.cpp:445-446`).
- '`+`' glyph in FONT_GOTHIC unverified (art-direction Gaps) — title fallback constant required.

Fix type: docs | Duration: 16:09–16:13 UTC (2026-12-25) | Files: docs/plans/native-menu-perfection-plan/part-b-ch31-70.md


# Part C — Chapters 71–100

Status: execution plan, docs only. This lane wrote no source files and ran no build.
Snapshot: 2026-12-25 UTC. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope: this file only. Part A (ch 1–30) owns vision/research/architecture/gap specs/waves; Part B
(ch 31–70) owns per-section page specs; Part C turns them into 20 agent lanes, gates, receipts, tests,
rollback and handoff.
**Read-first sources (baseline, not re-derived):**
- `docs/reports/native-menu-feature-parity.md` — 28 sections, 363 rows (318 unique keys), 22 gaps, 356/363
  native-reachable, 329 editable (`:9-14`, `:64-68`, `:188-261`, `:266-328`).
- `docs/reports/native-menu-art-direction.md` — vanilla palette/fonts/row geometry, 12-slot geometry,
  avoid-list, checklist (`:100-144`).
- `docs/reports/native-menu-vanilla-conventions.md` — DrawStandardMenus, input, switching, 32-row checklist
  (`:24-63`, `:68-104`).
- `docs/reports/native-menu-polish.md` — landed polish, hardening, sizes (`:10-30`, `:57-90`, `:92-105`).
- `docs/reports/native-menu-history-map.md` — timeline, module map, duplication/ownership debt, uncommitted
  menu-family risk (`:11-18`, `:136-244`).
- `docs/reports/native-menu-page-map.md` — page tree, per-section rows, seam design (`:63-235`, `:428-493`).
- `docs/reports/native-settings-menu-plan.md` — slot-4 page swap, hooks, Stage 3, risks/tests
  (`:360-535`, `:537-611`, `:659-699`).
- `docs/reports/menu-benchmark-research.md` — 24 principles, mapping, anti-patterns (`:129-216`).
- `docs/plans/remaster-movement-mantra.md` — roles: DeepSeek lead programmer, MiMo senior art director, GLM
  scaffolding/HR, orchestrator guide; single-writer/lane rules (`:231-297`).
**Baseline anchors:** native TUs `src/core/menu_native.cpp` (1,307 lines), `menu_native_bridge.cpp` (208),
`menu_native.h` (47), `menu_internal.h` (361). `menu_native.cpp` includes only `main_internal.h` +
`menu_native.h`, never `menu_internal.h` (`menu_native.cpp:1-3`); bridge owns layout (`menu_native_bridge.cpp:5-8`).
Build: `build/skygfx.vcxproj` is hand-maintained; `premake5.lua` is a documented decoy (`premake5.lua:1-40`);
menu TUs at `build/skygfx.vcxproj:335-341`. Deploy target `E:\games\gtasa_skygfx_plus\skygfx.asi` via
`tools/fast_build.py --fastest` (`tools/fast_build.py:787-830`, `:983-1045`). Existing receipts:
`menu_native.cpp:856-877`, `:950-992`, `:1126-1128`, `:1295-1305`; `presets.cpp:87-92`; throttle at
`src/skygfx.h:129-144`.
**Roles for the run:** DeepSeek code agents A1–A19 ship `file:line` evidence; MiMo is art gate for A16 and
screenshots; GLM keeps lane order/lock hand-offs/docs index; orchestrator dispatches, verifies screenshots,
folds results and authorises commits. No lane edits outside its named scope (`remaster-movement-mantra.md:231-297`).

---

## Chapter 71 — Execution sequencing: 5 phases (P0 shared core, P1 native core adoption, P2 gap features, P3 per-section pages + Shields + presets/search/info, P4 polish + docs/verification); which chapters map to which phase; file-conflict/serialization rules (single writer for menu_native.cpp, menu_internal.h, menu_native_bridge.cpp, menu_native.h, build/skygfx.vcxproj; disjoint per-section row-table edits)

| Phase | Goal | Chapters (build) | Exit gate |
|---|---|---|---|
| P0 shared core | One neutral row model; contracts/gates authored | 71, 72; cross-cutting 93, 94, 95, 96, 98 | A1 builds; ImGui row strings unchanged; lock rules published |
| P1 native core adoption | Native uses core; nav/input/state foundations | 73, 74, 80, 81, 83, 85, 86 | No duplicate kind/format/step tables; page/slot-4 receipts stable |
| P2 gap features | Feature modules implemented against core | 75, 76, 77, 78, 79, 84 | Modules ready for Tools wiring; override/gate paths honoured |
| P3 per-section pages + integration | All sections routed, Shields real, presets/search/info wired | 82, 88, 89, 90; reachability check of 75, 77, 78, 82 | 29 sections; every row reachable; open/pop/edit/persist pass |
| P4 polish + docs/verification | Art pass, full verification, docs, handoff | 87, 91, 92, 97, 99, 100 | DoD ch 97; screenshots verified; final report lands |
**Execution order:** P0 → P1 → P2 → P3 → P4. Cross-cutting 93–96 and 98 are authored in P0 and enforced at
every gate, not deferred. Do not start a chapter whose `Depends on` is not landed and receipted.
**Single-writer lock (non-negotiable):**
- Serialized files (one writer token at a time): `src/core/menu_native.cpp`, `src/core/menu_internal.h`,
  `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `build/skygfx.vcxproj` (plus
  `build/skygfx.vcxproj.filters` when present). A1 takes it first (adds `menu_core.*`/project entries).
- Never hold the token across two lanes. Handoff bundle: `git diff --stat`, file list, build exit code, ASI
  bytes/mtime, receipt grep, rollback point (ch 95). No concurrent writes to the five paths.
- `menu_native.cpp` never includes `menu_internal.h`; only the bridge includes it. Every new native accessor is
  declared in `menu_native.h` and implemented in the bridge under the same lock.
- `build/skygfx.vcxproj` is edited by hand; never run `premake5.lua`. Add `.h` to `ClInclude` (`:179-181`),
  `.cpp` to `ClCompile` (`:335-341`).
- `menu_settings.cpp` per-section row-table edits only inside disjoint `G("Tab", ...)` blocks/tab-specific
  ranges. No agent rewrites another section's rows, reorders `s_menuSections[]`, or edits shared helpers
  (`RowGatesFor`, `kKeyDefaults`, `GetSettingRows`) without the P0 owner. If a wave finds a bug in a frozen
  block, it files the finding; the owning/later lane applies it after the first block freezes.
- REPORT OWNERSHIP: `docs/reports/native-menu-*` touched only by the owning lane while it holds the report;
  A20 owns final reconciliation/index. No source lane edits `docs/plans/native-menu-perfection-plan/` except
  this Part C lane.
**Baseline snapshot before P0:** record `git status --short`; SHA-256/page sizes of menu family + ASI; copy
`skygfx.ini` to `skygfx.ini.pre-partc.bak`; archive uncommitted menu family (history map `:11-18`, `:217-219`).
Rollback without a snapshot is not authorised. **Exit receipts:** P0 `[NativeMenu] core init`; P1 page
open/pop/set; P2 feature tags (ch 93); P3 section check/page rebuild/stage2b `sections=29`; P4 DoD (ch 91/97).

---

## Chapter 72 — Agent A1 — Shared menu core extraction (new src/core/menu_core.h/.cpp: row kind enum, grey/gate, value format, step tables, defaults; ImGui+ native consume it; ImGui output byte-identical)

**Scope:** `src/core/menu_core.h` (new), `src/core/menu_core.cpp` (new), `src/core/menu_internal.h`,
`src/core/menu_settings.cpp`, `src/core/menu_rows.cpp`, `src/core/menu_native.h`,
`src/core/menu_native_bridge.cpp`, `src/core/menu_native.cpp` (include/forwarder only),
`build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters` (if present). Single-writer token.
**Depends on:** ch 71; `menu_internal.h:37-66`; `menu_settings.cpp:1763-1809`, `:2243-2264`;
`menu_rows.cpp:171-188`; `menu_native.cpp:451-545`.
**Steps:**
1. Create `menu_core.h/.cpp` with no ImGui/Windows/D3D includes; publish `RowKind` (from
   `menu_internal.h:37-50`), `RowGate` bits (`menu_settings.cpp:13-39`), and a semantic edit-kind enum for
   native (current `NREK_*`, `menu_native.h:9-18`). Keep `SettingRow` in `menu_internal.h` including core.
2. Move pure grey/gate predicates: `RowIsGrey` kind set (`:2243-2247`), gate ownership, and a Config-param
   hard-override predicate from `RowHardOverride` (`:1815-1834`); preserve exact reason text for colourFilter/PBR.
3. Move value-format primitives: `EnumNameAt` (`:1783-1792`), `RowDefaultStr` (`:1794-1809`), numeric/enum
   templates. Expose `MenuCore_FormatImGui` (must reproduce `RowValueStr` exactly, `:2256+`) and
   `MenuCore_FormatNative` (BOOL/BOOL8/MASK->`ON/OFF`, ENUM->name-only, `[RO]`; `menu_native.cpp:451-493`).
4. Move step tables/clamps (`kFloatKeySteps`, `kIntKeySteps`, `LookupKeyStep`, `FloatStepForRow`,
   `IntStepForRow`, `menu_native.cpp:495-545`) to `MenuCore_StepFor(kind,key,lo,hi)`. ImGui consumes only
   values already identical; do not change `SliderInt`/`SliderFloat` behaviour just to share.
5. Move `kKeyDefaults` (`menu_settings.cpp:1620-1760`) and lookup to core; keep `RowDefaultValue`/
   `RowDefaultStr` as thin ImGui wrappers (`:1763-1809`). No default value or ImGui string changes.
6. Route bridge accessors (`NativeBridge_RowEditKind`, `RowValueStr`, step lookups) through core; keep C ABI
   names for A2. Delete duplicated `NativeRowEditKind` only when `menu_core.h` is included everywhere; else A2 owns.
7. Add entries to both project item groups; verify no premake run. 8. Build and capture golden evidence: print
   all 363 `RowValueStr`/`RowDefaultStr` outputs before/after (read-only shell/debugger, not a repo file);
   require byte-identical ImGui strings and unchanged native strings. Any intentional native improvement belongs
   to A5/A9, not A1. 9. Emit `[NativeMenu] core init kinds=12 gates=24 step_overrides=14` once via `dbglog_first`.
10. Hand off lock with sizes, build exit, golden diff result, `[NativeMenu] core` grep.

**Deliverables:** core files; ImGui rows consume core; bridge compiles against core; project entries; handoff log.
**Validation:** `python tools/fast_build.py --fastest` (retry up to 3× on transient lock; `--check-shaders` not
needed: no shader changes); expect exit 0, ASI deployed, no new warnings in touched TUs.
**Acceptance / receipts:** overlay opens; sample BOOL/ENUM/FLOAT/static strings identical; grep
`\[NativeMenu\] core init`; `\[NativeMenu\] stage2b installed` unchanged (`menu_native.cpp:1295-1298`).
**Hardening:** no allocation in core lookups; fixed tables; bounded `snprintf`; null checks on key/names/out;
no Config write in formatting; no new mutable statics; ImGui call order untouched; SEH stays in callers.
**Rollback:** delete `menu_core.*` + project entries, restore four existing files from snapshot, rebuild; ASI per ch 95.

## Chapter 73 — Agent A2 — Native adopts shared core (menu_native.cpp/bridge slim; delete duplicate enums/format/step code; keep behaviour)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A1 (ch 72); `menu_native.cpp:451-545`, `:557-649`; `menu_native_bridge.cpp:30-163`.
**Steps:** 1. Include `menu_core.h`; delete `NativeRowEditKind` duplicates and bridge switch mapping; bridge
returns core edit kind. 2. Replace `FormatRowValue` body (`:451-485`) with core presentation call; keep `[RO]`
and `?` stale fallback exact (`:487-493`, `:788-803`). 3. Delete native `KeyStep` tables/helpers (`:495-545`)
and call `MenuCore_StepFor`; preserve all per-key overrides and range fallbacks. 4. Keep `ApplySettingEdit`
(`:557-649`) observable behaviour: same write order, `NativeBridge_FinishRowEdit(row,1)` + SEH `resetValues()`
fallback, `PersistConfigAndExtras`. 5. Keep page model, hooks, action/type values, 200 ms debounce and receipt
text byte-identical; do not change Accept/read-only behaviour here (A5 owns row actions). 6. Add one-shot
receipt `[NativeMenu] core adopt edit_kinds=8 steps=14`; no per-frame log. 7. Build, inspect diff for removed
duplicate symbols, smoke-test toggle/enum/float/read-only rows.
**Deliverables:** slimmer native/bridge/header; no duplicate kind enum/format switch/step table; parity evidence.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks); no `--check-shaders` needed.
**Acceptance / receipts:** grep `\[NativeMenu\] core adopt|\[NativeMenu\] stage2b installed`;
`\[NativeMenu\] set key=`; hook bytes still verify (`menu_native.cpp:1158`, `:1175`, `:1191`).
**Hardening:** stack buffers only; no new allocation; output always NUL-terminated; `outSize<=0` guarded; no
pointer retained across calls; SEH fence around row read/write (`:634-640`).
**Rollback:** restore three native files from P1 snapshot; core stays or revert with A1.

## Chapter 74 — Agent A3 — Navigation polish (category labels, breadcrumbs/titles, cursor memory, More/Back geometry per art-dir proposal, empty states)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A2 (ch 73); art direction `:100-144`; page map `:63-235`.
**Steps:** 1. Keep seven effect categories; add eighth **Tools & Config** (populated by A4/A5/A6/A7/A8/A13).
Move root `Save INI` and `Open overlay (full)` into Tools; root = 8 categories + Back (`menu_native.cpp:305-322`,
`:363-370`). 2. Build breadcrumb titles: root `SkyGFX+`; category `SkyGFX+ - <Category>`; section
`SkyGFX+ - <Label>`; bounded 64-byte static buffer, no heap; title style unchanged (`DrawMenuTitle`, `:666-675`).
3. Preserve/verify cursor memory: `PageState::parentItem` (`:176-182`, `:292-303`) restores opening row; entry
sets item 0; More restores More row; clamp stale item. 4. Enforce 12-slot geometry: content `Y=100+30*i`;
slot 10 `Y=400` (More or 11th setting); slot 11 `Y=430` Back centred, no right value (`:63-78`, `:337-340`,
`:880-922`); never exceed Y=430; clamp count 12. 5. Add empty states: zero-row section -> read-only row/action
to overlay (not dead page); empty category -> disabled message; no fake setting rows. 6. Keep More/Back actions
stable: Back action 2/type 11/centre, More action 5/type 11/centre (`:903-917`); no right-column text. 7. Extend
bounded page-open receipt with `crumbs=` only; no per-frame logs. 8. Test root/category/section/More/Back/ESC
cursor positions and update lane-log page map.
**Deliverables:** Tools skeleton, breadcrumbs, verified cursor memory, geometry, empty states.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; `--check-shaders` not needed).
**Acceptance / receipts:** grep `\[NativeMenu\] page (open|pop|close)`; root = 8 categories + Back; Back lands
on opening row; no row below Y=430; empty section does not hang.
**Hardening:** bounded title/stack buffers; no pointer to transient label; clamp count/section/cat; SEH rebuild
(`:924-935`); no writes in draw.
**Rollback:** restore three files; previous root tree returns.

## Chapter 75 — Agent A4 — Presets page (native preset browser + apply + details + restart warning)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A3, A2; `presets_table.cpp:4-21`; `presets.cpp:19-92`; `debugmenu_ui.cpp:952-978`.
**Steps:** 1. Add Tools entry `Presets`; list all `NUM_PRESETS` names (`presetNames`, 17 names), paginated
10/page when >11 with More + Back; mark current `config->preset` as `(current)`. 2. Selecting opens
details/confirm page (pipes/filter/grade summary + apply warning); press-twice-within-2 s confirms, timer resets
on Back/row change, no modal stack. 3. Bridge wrapper composes the ImGui sequence: `ApplyPreset(config,idx)`,
`resetValues()`, `derivePipelineFromPipes(config)`; declare the existing extern in bridge like
`debugmenu_ui.cpp:59`. Persist via `PersistConfigAndExtras` only after confirm. 4. Restart warning: query the
restart-owned-key set for values affected by preset columns; show warning on confirm page if startup-only
values are touched; do not claim restart for live-only changes. 5. Details page offers `Open overlay (presets
& config)` and `Back`. 6. Receipts: `[NativeMenu] preset details name=... idx=... current=...`; existing
`[Preset] applied=...` (`presets.cpp:90-91`). 7. Test all 17 entries, cancel/apply, current marker, INI
`gamePreset`, helper keys.
**Deliverables:** preset browser/confirm/details/restart warning; no duplicate preset table.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] preset|\[Preset\] applied=`; apply changes `buildingPipe/
vehiclePipe/colorFilter` in INI and survives reopen; first Accept does not apply.
**Hardening:** read-only preset names; bound index; null config/out-of-range returns without write; SEH
around apply/persist; confirm state static POD only; no allocation.
**Rollback:** remove Tools entry/pages; existing preset/INI path unchanged.

## Chapter 76 — Agent A5 — Per-row & section reset (RowDefaultStr/Value, confirm modal, mode/locks)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A3, A2; `menu_settings.cpp:1763-1809`, `:1816-1927`, `:1938-2070`; `menu_rows.cpp:268-283`,
`:583-634`; `menu_presets.cpp:412-436`; `debugmenu_ui.cpp:1186-1254`.
**Steps:** 1. Bridge exports read-only helpers over existing model: `RowDefaultValue`, `RowDefaultStr`,
`ResetRowToDefault`, `RowIsChanged`, `RowNeedsRestart`, `RowHardOverride`, `RowInactiveReason`, `RowWarnReason`,
`ReflectionFieldOverridden/Reset`, water-override probe/reset. Existing defaults only (`feature-parity.md:304-322`).
2. **Row options page (UX decision):** on a setting row, L/R remains inline edit; Accept opens Row options.
It lists key, current value, default, range/note, restart flag, lock/override state. This supersedes Stage 2b's
Accept-edit shortcut; record in lane report and update ch 92 tests. 3. Row options actions: `Reset to default
(value)` when default exists, water/reflection override resets, `Reset mode default (value)` when
`ModeManager_GetMode()!=MODE_NONE && ModeManager_IsOwnedKey(key)` and `RowModeValueWritable` (`:1978-2070`), and
`Open precise editor (overlay)` for numeric/hex/read-only. Confirm = press-twice within 2 s, no stacked modals.
4. Reset writes through `ResetRowToDefault`/mode `RowStoreNumeric` equivalent, then `FinishRowEdit` +
`PersistConfigAndExtras`; never reset greyed/no-default rows. 5. **Section reset:** Tools `Reset defaults`
lists sections (paginated); selecting shows `Reset N changed rows in <section>?` using the same walk as ImGui
(`debugmenu_ui.cpp:1196-1225`): skip grey/no-ptr/no-default, count only `RowIsChanged`; confirm resets changed
rows and logs summary. 6. Use A9 accessors when present; A5 still compiles on A9 baseline. 7. Receipts:
`[NativeMenu] reset row key=... mode=default|mode|water|refl ok=...`; `[NativeMenu] reset section
name=... changed=...`. 8. Test row/mode/lock/section resets, cancel, persistence/reopen.
**Deliverables:** row options page, section reset page, confirm logic, wrappers, receipts.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] reset (row|section)|\[Menu\] reset section`; cancel leaves INI
untouched; only listed changed rows reset; grey rows untouched.
**Hardening:** null ptr guards; re-validate row key before reset; bound enumeration; no heap; clear press-twice
on Back/ESC/screen change; SEH around reset/persist.
**Rollback:** restore three files; old Accept-edit path returns.

## Chapter 77 — Agent A6 — Search / Changed-only page

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A3, A2; `menu_rows.cpp:583-634`; `debugmenu_ui.cpp:1073-1090`; benchmark `:142-160`.
**Steps:** 1. Tools entries: `Changed only` (native list) and `Search (overlay)` (action). Native does not fake
a text field; SA frontend has no free-text control (`menu-benchmark-research.md:142-160,199-216`). 2. Bridge
exposes `RowIsChanged(row)` and bounded changed-row enumeration over `GetCoverageRows()`; dedupe avoids 40
duplicated keys (`feature-parity.md:128-138`). 3. Changed page is a virtual list: each entry is a normal setting
row labelled `<Section>: <label>`; L/R edits, Accept opens row options; paginate 10/page with More + Back;
empty state `Nothing changed from parser defaults`. 4. `Search (overlay)` sets `debugMenuOpen=1`, leaves native
page via slot-4 backup on next non-Back switch; one receipt. 5. Rows with no default count as changed (existing
semantics, `menu_rows.cpp:583-588`); say so in page description. 6. Test modified key, reset, reload, duplicate
keys, empty state, >10 hits. 7. Receipts: `[NativeMenu] changed page rows=...`, `[NativeMenu] search open overlay`.
**Deliverables:** changed-only page, search action, bridge helpers.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] (changed page|search open)`; known edit appears, reset removes;
search opens ImGui.
**Hardening:** fixed page array; clamp index; no allocation in draw; no log per draw; no writes in draw; SEH.
**Rollback:** remove Tools entries/helpers; no persisted state changed.

## Chapter 78 — Agent A7 — Info pages (INI Keys, All Settings coverage, effective summary)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`,
`src/core/menu_sections.cpp` (pure summary extractor only).
**Depends on:** A3, A2; `menu_sections.cpp:571-598`, `:733-760`, `:774`; `menu_settings.cpp:2209-2240`;
`feature-parity.md:200-205`.
**Steps:** 1. Extract `DrawEffectiveSummary` text composition (`:571-598`) into pure
`MenuBuildEffectiveSummary(char*,int)`; ImGui wrapper calls it and renders identical lines, including PBR
override and stored-preset wording. 2. Bridge wrappers: `CoverageCount/At/Key`, `EffectiveSummary(out,n)`.
3. Tools `Info` hub: `Effective summary`, `INI Keys (N)`, `All Settings (N)`, `Back`. INI Keys lists unique
keys + home tab/section read-only; All Settings lists coverage rows + native value read-only; paginate 10/11
with More + Back; Accept opens overlay for selected key/row. 4. Effective summary page uses read-only rows/lines
that fit row width; no wrap/overflow into footer. 5. 318 unique keys -> ~32 pages; walk registry by index, no
heap list per frame; show counts on hub. 6. No A7 write paths except overlay fallback action. 7. Receipts:
`[NativeMenu] info page=effective|ini_keys|all_settings count=...`. 8. Test counts vs `GetCoverageRows()`,
pagination edges, overlay accept.
**Deliverables:** shared summary builder, hub/pages, bounded accessors.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] info page=`; counts match ImGui; last Back returns to hub; no Y>430.
**Hardening:** read-only draw; bounded format; no heap in page build; clamp indices; SEH; null config shows
`config unavailable`.
**Rollback:** remove Tools `Info` + helper; summary output unchanged.

## Chapter 79 — Agent A8 — Diagnostics page + noise preview strategy

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`,
`src/core/menu_sections.cpp` (reuse A7 summary/optional line extractor).
**Depends on:** A7, A3, A2; `menu_sections.cpp:283-300`, `:661-730`; `debugmenu_ui.cpp:1917+`;
`utilitynoise.cpp:282-377`.
**Steps:** 1. Tools `Diagnostics` -> paginated read-only pages: effective summary (A7), subsystem state
(pipeline/pipes/filter/grade/cloud bits/water/forward+/profiler/env map/active INI path), Forward+ stats
(`ForwardPlus_StatsText`), profiler frame/notes (`PfFrameInfo`/`PfNotesSnapshot` via bridge), noise status.
2. Noise preview strategy: native frontend has no new-art image primitive and art direction forbids new
textures/sprites (`art-direction.md:123`). Show `Noise tile: <N>x<N> (resident/MISSING)` text + `Regenerate
noise` calling `GenerateUtilityTexture(q<=0?32:q==1?128:q==2?512:1024)` like `menu_sections.cpp:291-299`; offer
`Open overlay (noise preview)` for visual check. Do not draw utility texture in native page. 3. Regenerate emits
receipt; guard RW-ready/null texture; no `Release` in native. 4. Bound lines: fixed row buffer; split metrics
one per row; no scrolling text boxes/custom help bar. 5. Read-only; Accept opens overlay only if an action is
offered; Back to Tools. 6. Receipts: `[NativeMenu] diag page=...`, `[NativeMenu] diag noise q=... size=...
ok=...`. 7. Test q 0..3, missing texture, overlay fallback, Forward+ on/off, profiler off, null config.
**Deliverables:** diagnostics pages, noise status/regen, bridge accessors, receipts.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] diag (page|noise)`; lines change with toggles; regen logs/tile
updates; null config no crash.
**Hardening:** no texture create/destroy except via `GenerateUtilityTexture`; no Release; SEH around stats/regen;
bounded `snprintf`; no per-frame logs; read-only draw.
**Rollback:** remove Diagnostics entry/accessors; no default changes.

## Chapter 80 — Agent A9 — Tooltips/gate reasons/helper footer catalogue + dimming/hard-override visuals

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A2; A3 optional; `menu_settings.cpp:1815-1927`; `menu_rows.cpp:193-260`, `:396-476`;
art direction `:56-69`, `:125-144`.
**Steps:** 1. Bridge exposes bounded reason accessors: key/label/note/lo-hi, `RowWarnReason`,
`RowInactiveReason`, `RowHardOverride` (effective+why), `RowNeedsRestart`, `RowModeOwned`/tip,
water/reflection override probes. 2. `DrawMenuRow` visuals: keep vanilla colours; selection gated by
`m_bMapLoaded`; hard override = disabled colour + effective value + `[OVR]`; read-only `[RO]` + disabled;
inactive gate stays editable (like ImGui `menu_rows.cpp:427-430`) with `[GATED]` + dim value; restart shows
`[R]`/`(restart)`. No colour-only signalling; full reason on row options. 3. Hard-override guard in
`NativeMenu_HandleProcessMenuOptions`: when `RowHardOverride`, consume L/R/Accept (except opening row
options/overlay) and never write; closes gap 7 (`feature-parity.md:210-213`). 4. Helper footer catalogue: keep
only vanilla key-driven `DisplayHelperText(self,NULL)` (`menu_native.cpp:810-811`; `art-direction.md:69`):
Back(2)->`FEH_BPO`, Menu(5)->`FEH_JMP`, Option(12)->`FET_MIG`; verify More/category/section action 5, Back
action 2, setting rows type 12. No custom help bar in `y>427,x>520`. 5. Row notes/tooltips live on A5 row
options (key, live value, range, default, note, reasons); no fake hover tooltip in draw. 6. Marker helpers
bounds-safe (96-byte value buffer reserves marker room). 7. Receipt on row-options open/first flagged row:
`[NativeMenu] row flags key=... ro=.. ovr=.. gate=.. restart=..` (throttled/first-seen). 8. Test PBR
colorFilter (blocks edit, shows Modern), read-only, gated rows editable+dim, footer keys.
**Deliverables:** gate/override accessors, marker/dim rendering, footer verification, row-option data.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] row flags`; editing hard-overridden `colorFilter` does not
change INI; gated edits persist; Back footer matches.
**Hardening:** no writes in draw; hard-override re-check before write; bounded format; null config safe; no
extra SFX/CFont change; SEH around reason accessors.
**Rollback:** restore three files; old format/marker path returns.

## Chapter 81 — Agent A10 — PresetChoice sync + MASK/noise ENUM shims + generic edit-shim parity

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`,
`src/core/menu_presets.cpp` (only shared sync dispatcher; no preset-table edits).
**Depends on:** A2; `menu_presets.cpp:214-300`, `:353`, `:504-519`, `:577-581`, `:629-666`, `:769-773`,
`:851-887`, `:1015-1020`, `:1117-1168`; `menu_native_bridge.cpp:110-138`.
**Steps:** 1. Add `NativeBridge_RowSyncChoice(row)` dispatching by exact key to `ReflectionStyleSyncChoice`,
`RadiositySyncChoice`, `WaterPresetSyncChoice`, `IvGradePresetSyncChoice`; call before section page build and
before editing an ENUM row (`feature-parity.md:214-218`). 2. Existing `s_*Choice.active` is row `ptr`; names
already include `Custom`; do not duplicate choice state. 3. MASK edits: replace blanket `IvGradeMaskSet` route
in `NativeBridge_RowSetInt` with generic bit read-modify-write on `*(int*)r.ptr` using `r->base`, then
`FinishRowEdit` calls `r->onEdit` (`IvGradeMaskRowEdit`) so preset flips Custom as ImGui (`menu_presets.cpp:1173-1189`);
keep `IvGradeMaskSet` fallback if `onEdit` null. 4. NOISEQ: use `s_noise` names, cycle 0..3 via
`MenuGet/SetNoiseQuality`, display names like ImGui (`menu_rows.cpp:117-140`), preserve q>=3->1024. 5. Audit
all `onEdit` shims (`feature-parity.md:104-125`): every edit = raw write -> `NativeBridge_FinishRowEdit(row,1)`
-> persist. Verify vanillaMode, gta5Mode, treeFx, envMapSize, reflectionMsaaLevel, reflectionStyle, radiosity*,
waterPreset/rFw+reflection*, ivGradePreset/rFg/rM, pipeline, pipelineOverride, colorFilterEnable, diagLevel,
profiler rows; `FinishRowEdit` dispatches `reflField` (`menu_rows.cpp:171-188`). 6. Verify Custom ENUM wraps
and onEdit snapshot survives. 7. Receipts: `[NativeMenu] sync key=... active=... custom=0|1` on state change;
`[NativeMenu] edit key=... kind=mask|noise|enum shim=...` throttled. 8. Test rad/water/IV/reflection edit ->
Custom; mask bit -> Custom; NOISEQ cycle; every shim row.
**Deliverables:** sync dispatcher, generic mask/noise handling, shim audit evidence.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] (sync|edit)|\[Menu\] IV grade stage-bit`; slider edit shows
Custom and selecting Custom restores; mask toggles persist.
**Hardening:** null row/config checks; no pointer across rebuild; no writes in draw; enum scan cap 64; SEH
around sync/onEdit; FinishRowEdit fallback preserved (`menu_native.cpp:634-638`).
**Rollback:** restore three files; old mask/no-sync path returns.

## Chapter 82 — Agent A11 — Shields section fix + section-table coverage (new MenuSection + ImGui tab compatibility)

**Scope:** `src/core/menu_sections.cpp`, `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h`, `src/core/menu_internal.h` (only if an accessor declaration is needed; lock token).
**Depends on:** A2, A3; `menu_settings.cpp:436-464`; `menu_sections.cpp:75-177`, `:283-305`;
`feature-parity.md:64-68,219-221`.
**Steps:** 1. Add real `MenuSection` for seven `tab="Shields"` rows (`menu_settings.cpp:436-464`), appended at
end after Advanced: `{ "Shields", "Shields", MC_GRAPHICS, "<desc from row notes>", -1, NULL }`. Append preserves
indices 0..27 and `s_activeSection`. 2. Remove `DrawAdvancedPane` Shields block (`menu_sections.cpp:283-287`)
to avoid duplicate ImGui rows; keep other blocks/noise/INI Keys/All Settings. 3. Update native category
`kCat_Advanced[] = {27, 28}` (or resolve "Shields" by id via `NativeBridge_SectionFind`); Advanced category
shows Advanced + Shields; no 0..27 shift. 4. Counts: `SectionCount()` becomes 29; rows still 363, unique keys
318; no row-table changes. 5. ImGui compatibility: nav lists Shields at bottom; Advanced pane no 7 Shield rows;
tab filter "Shields" works in `DrawRowsFrom` and reset modal; `GetCoverageRows` still dedupes. 6. Native
`PT_SECTION` Shields = 7 rows + Back; title `SkyGFX+ - Shields`. 7. Receipts: install `sections=29`;
`[NativeMenu] section check id=Shields rows=7 pages=1`; update ch 92/97 counts. 8. Test native edit/persist,
ImGui nav/pane/reset, all category pages.
**Deliverables:** Shields `MenuSection`, native category wiring, ImGui de-dup, count update.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] stage2b installed.*sections=29|page open section=Shields`;
all 7 rows editable; ImGui shows Shields once.
**Hardening:** append-only section table; validate indices; no `s_activeSection` OOB; SEH rebuild; no row-table
changes; invalidate option cache on rebuild.
**Rollback:** remove appended entry, restore Advanced pane block/category array; count returns 28.

## Chapter 83 — Agent A12 — Group headers, section descriptions, ON/OFF pills/hints, disabled styling

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`,
`src/core/menu_sections.cpp` (master-switch/desc wrapper), `src/core/menu_internal.h` (declaration only).
**Depends on:** A3, A11, A9; `menu_sections.cpp:234-258`, `:373-403`; `menu_internal.h:154-161`;
page map `:126-235`; art direction `:100-123`.
**Steps:** 1. Exports: `NativeBridge_SectionDesc(idx)`, `SectionHasSwitch(idx)`, `SectionSwitchOn(idx)`, row
`grp`. Implement `SectionSwitchOn` from the same `EffectSwitchOn` logic (`:373-403`) via a tiny non-ImGui
wrapper in `menu_sections.cpp`; no duplicated switch table. 2. Group headers: insert non-selectable `IK_GROUP`
before first row of each `grp`, using vanilla SKIP action 20 so Up/Down skip it (`vanilla-conventions.md:54`;
GR `Input.cpp:248-285`). Draw dim, left, no value/arrow; Accept no-op; group rows count against 12 slots and
paginate as needed. 3. Section desc: one dim non-selectable `IK_DESC` at slot 0 on page 1 only, trimmed with
ellipsis to fit row width; full description remains in Info/overlay. If MiMo rejects trimming, use desc-only
page or keep full desc in Tools Info; record decision. Never wrap into rows. 4. ON/OFF: for `sw>=0` append
` (OFF)` to section link/title when off and `off: settings remain editable` in desc/hint; no new pill sprite or
highlight bar (`art-direction.md:54,123`). Master switch stays existing first setting row. 5. Reuse A9 markers;
`IK_GROUP`/`IK_DESC` never get selection colour/arrow; disabled values use `kColTextDisabled` + marker; off
sections stay selectable. 6. Add kinds to `PageItem`; `BuildScreenFromItems` uses SKIP 20/type 11, explicit
X/Y; input handler swallows non-selectable kinds. 7. Receipt: `[NativeMenu] section name=... sw=... on=...
desc=1 groups=N` at page open (throttled). 8. Test SSAO off hint, multi-group Main/Water/Shadows, long desc,
pagination.
**Deliverables:** group rows, desc/hint rows, switch state, adjusted pagination, no new art.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] section name=`; group headers skipped by Up/Down; off section
shows `(OFF)` and rows stay editable; no Y>430; arrow never on header/desc.
**Hardening:** fixed `PageItem` array; no heap; clamp desc copy; validate index; no draw writes; SEH; footer unchanged.
**Rollback:** remove IK_GROUP/IK_DESC + wrappers; page builder returns to flat rows.

## Chapter 84 — Agent A13 — Named custom configs & text entry policy (native name entry or overlay fallback) + hex/hotkey policy

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`,
`src/core/debugmenu_ui.cpp` (share validator), `src/core/menu_core.cpp/.h` (shared name validator).
**Depends on:** A3, A2; `debugmenu_ui.cpp:737-784`, `:1258-1313`, `:1896-1903`; `main_config.cpp:2949-2990`,
`:3535-3550`; `menu_sections.cpp:639-643`; `menu_settings.cpp:1342-1346`.
**Steps:** 1. Move `IsValidCfgName` rules (`debugmenu_ui.cpp:773-784`) into `menu_core`; ImGui + bridge call
shared validator; accepted names unchanged. 2. Bridge scans `<asipath>configs\*.ini` with `FindFirstFileA`,
skips dirs, strips `.ini`, caps 32 entries in fixed stack arrays, sorts; no STL allocation in draw. 3. Tools
`Named configs`: list existing configs (paginated); selecting opens confirm page `Load config` (press-twice)
and `Overwrite with current settings` (press-twice); `New named config...` opens overlay (`debugMenuOpen=1`).
Text entry policy: overlay fallback, no fake native text field (benchmark `:142-160,199-216`). 4. Load calls
`loadConfigFile(<asipath>configs\<name>.ini)` (`main_config.cpp:3539-3548`) then rebuild; overwrite calls
`saveConfigTo` + `MenuWriteMissingIniKeys`; never `saveConfig()`/`SaveSettings()`. 5. Hex/hotkey policy:
`keySwitch`/`keyReload` display `0x%X` from `config->keys[0/1]`, not decimal/step-5 (`menu_native.cpp:502-513`);
Accept opens overlay precise editor (A5 row options), no speculative native key capture; persistence stays hex
(`menu_sections.cpp:639-643`); conflicts remain overlay. 6. Keep `Save INI` (active slot) and `Reload INI`
(`reloadAllInis`) in Tools; rebuild if page open. 7. Confirms use press-twice 2 s, cleared on Back/row change.
8. Receipts: `[NativeMenu] config list count=...`, `load name=... ok=...`, `save name=... ok=...`; existing
`skygfx: loadConfig`. 9. Test list/load/overwrite, traversal rejected, hex rows, overlay new name.
**Deliverables:** shared validator, bounded config list, named config page, hex policy, receipts.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] config|skygfx: loadConfig`; load updates/reopen; invalid/`..`
never listed; hex displays `0x...`; overwrite confirms.
**Hardening:** bound path/`snprintf`; reject traversal; close find handle; no heap in draw; SEH file ops; no
writes in draw; null config; preserve INI comments via `saveConfigTo`.
**Rollback:** remove Tools `Named configs`/hex display; validator remains harmless; configs untouched.

## Chapter 85 — Agent A14 — Input polish (repeat/debounce/acceleration/sounds/controller/ESC consistency)

**Scope:** `src/core/menu_native.cpp` (input state only; no bridge ABI unless tiny helper).
**Depends on:** A2, A5; `menu_native.cpp:938-1070`; `vanilla-conventions.md:49-63`; art direction `:91-98`.
**Steps:** 1. Keep vanilla 200 ms L/R debounce (`kEditDebounceMs`, `:85`; `:1031-1035`); Accept never
debounced; reset `g_lastEditTick`/repeat state on open/pop/row change/Back. 2. Repeat acceleration behind
`g_repeatCount`/`g_repeatRowKey`: first 6 repeats 1×, then 4× for INT/FLOAT only; clamp lo/hi; no acceleration
for BOOL/ENUM/MASK/nav rows; reset on release/change. 3. Sounds: no direct `ReportFrontendAudioEvent`; vanilla
`UserInput` emits HIGHLIGHT/SELECT/BACK from action/type values (`art-direction.md:39`, `conventions.md:54-55`).
Verify setting rows type 12/action 102, More/category/section action 5/type 11, Back action 2/type 11, group/desc
SKIP 20. 4. Controller/keyboard: rely only on `ProcessMenuOptions` args (`pressedLR`, `acceptPressed`,
`cancelPressed`); no polling, so gamepad and keyboard stay equal. 5. ESC/Back: ESC reaches
`SwitchToNewScreen(-2)` outside main-menu screens (`conventions.md:56`); hook pops stack or closes to screen 27
row 7; no double-pop/lost restore; Back on row options returns parent row. 6. Leave Up/Down/Home/End/PgUp/PgDn/
wheel to vanilla; consume only L/R on our rows; group/desc must not trap selection. 7. Row-change reset of
repeat/debounce/confirm state. 8. Receipt: `[NativeMenu] input repeat key=... step=... rep=...` only on first
acceleration/row change. 9. Test held L/R, quick taps, row switch, Back/ESC depth, gamepad, sounds, groups.
**Deliverables:** acceleration state, debounce reset, policy evidence, sound/ESC verification.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] input repeat`; first repeat 200 ms; multiplier numeric-only;
Back/ESC returns correct parent; no extra SFX calls in grep.
**Hardening:** fixed POD statics; clear on close/SEH; clamp step/value; no timers/heap; no writes in draw; no
Accept debounce; no swallowed input when `g_itemCount<=0`.
**Rollback:** restore input block; 200 ms path remains.

## Chapter 86 — Agent A15 — Page staleness/rebuild + slot-4 integrity guards (cache invalidation, switch screen leftovers, stale pointer checks)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`.
**Depends on:** A2, A3, A11; `menu_native.cpp:248-273`, `:350-361`, `:1002-1151`; `menu_settings.cpp:1536-1545`;
`main_config.cpp:2949-2990`; `native-menu-polish.md:57-76`.
**Steps:** 1. Page token (`g_pageConfig`, row count, section count) captured on rebuild; draw/input/switch
compare live `config`, `RowCount()`, `SectionCount()`; on change rebuild current page in place, clamp cursor,
and if section/category gone fall back to root/overlay action. 2. Keep `ResolvePageRow` key check (`:350-361`);
mismatch shows `?`, consumes edit, rebuilds after event; never get/set mismatched row. 3. Slot-4 backup:
`SaveSlot4Backup` refuses to overwrite a valid backup; only saves when current slot-4 title is `FEH_DIS` and
layout matches vanilla sanity (`:1220-1232`); restore validates backup title/terminators, writes via
`SafeWriteBytes`, invalidates option cache (`:248-256`), clears stack/active; restore on every non-GO_BACK and
stale-screen path (`:1108-1151`); log failure once. 4. Switch leftovers: any exit from screen 4 (ESC, Back root,
menu close, external switch) restores slot 4 and copies prefs->display AA/video exactly once
(`ClosePageToAdvanced`, `:860-878`); never restore over a newer screen; guard by screen + page flag. 5.
Invalidate menu-option cache after page writes/restore (`BuildScreenFromItems`, `RestoreSlot4Backup`,
`ApplyAdvancedRowEdit`, `RestoreAdvancedTable`). 6. CFont restore is A16; A15 only prevents page state leaking.
7. Receipts: `[NativeMenu] page rebuild reason=config|rows|sections|slot`; `slot4 backup valid=1 title=FEH_DIS`;
`slot4 restore ok=0|1`; `stale reset screen=...`; failure not throttled away. 8. Tests: change config slot while
page open, reload INI, open/close root 10×, ESC at root/section, no `?`, no leftover SkyGFX screen.
**Deliverables:** token/rebuild logic, hardened backup/restore, receipts, test evidence.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] (page rebuild|slot4|stale reset)|stage2b installed`; 10×
close returns vanilla Display/cursor; config switch shows selected slot values; no `?`/dangling pointer.
**Hardening:** never write outside slot-4 rows/backup; preserve `0xE2`; `SafeReadableSpan`/`SafeWriteBytes`
before writes; SEH; bounded stack; no heap; no free/delete of game memory; `PageItem` stores index+key only.
**Rollback:** restore three files; old backup logic returns; verify slot-4 restore.

## Chapter 87 — Agent A16 — Art/vanilla-plus pass (title/rows/arrow/helper/backdrop, CFont restore, arrow gating for pages 4/27, polish against native-menu-art-direction.md)

**Scope:** `src/core/menu_native.cpp` only (read-only review of art-direction). **Depends on:** A3, A9, A12;
A17–A19 landed for the final P4 pass. **Art gate:** MiMo senior art director (`remaster-movement-mantra.md:237-245`).
**Steps:** 1. Walk `art-direction.md:125-144` against `menu_native.cpp:63-95`, `:337-340`, `:652-824`,
`:880-922`: backdrop untouched (no `m_BackgroundSprite` writes); title FONT_GOTHIC 1.3/2.1 edge 1
(172,203,241) drop black at (40,28); rows FONT_MENU 0.7/1.0 edge 2, X=57, Y=100+30i, drop black; selected
only when current && `m_bMapLoaded`; normal (74,90,107); right column edge 1 RIGHT x=StretchX(600), inherits
colour/disabled (14,30,47); arrow sprite 0 exact rect/formula/truncation; Back/More centred action 5/2 type 11;
helper tail `DisplayHelperText(self,NULL)`. 2. Verify `+` glyph in FONT_GOTHIC in-game (`art-direction.md:146-151`);
if wrong, switch title literal to `SKYGFX PLUS` via one constant; never GXT for our strings. 3. Arrow gating:
draw on screens 4/27; hidden on 2/5/13/14/18 when `m_bMapLoaded==0` or sprite NULL (`:677-710`); Advance row
arrow on 27 (`:814-824`). 4. **CFont restore:** snapshot documented CFont state words (`0xC71A60` colour,
`0xC71A64` scale, `0xC71A79/7A` align flags, `0xC71A80` alpha, `0xC71A88` wrapx, `0xC71A8C` centreSize,
`0xC71A90` rightJustifyWrap, `0xC71A94` textureId, `0xC71A95` style, `0xC71A97` dropColor, `0xC71A9B`
outline; `vanilla-conventions.md:66`) before `MenuBaseFontSetup`; restore after `DisplayHelperText` in guarded
`__try/__finally`-equivalent; `SafeReadableSpan` + SEH. If direct restore proves unsafe in test, record evidence
and fall back to documented word restore (not per-frame InitPerFrame). 5. No new textures/sprites/fonts/colours;
no highlight bars/checkboxes/`<`/`>`/sliders; no custom help bar; no fade/slide/typing; no extra SFX; no
right-column text on centred rows; no Y>430. 6. Screenshot audit at 640x448 and game resolution for
root/category/section/More/Back/row options/presets/reset/info/diagnostics; check clipping, `+`, long labels,
right margin, footer collision. 7. Receipt: `[NativeMenu] art pass back7=1 arrow=1 font_restore=1
title_glyph=plus|plus_fallback` one-shot. 8. Re-run ch 92 smoke; MiMo signs or lists defects; fix/re-shoot.
**Deliverables:** conformance diff/checklist, CFont restore, arrow/title verification, screenshots index.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`); in-game
screenshot pass.
**Acceptance / receipts:** grep `\[NativeMenu\] art pass`; palette/geometry match; no tofu; arrow only legal
screens; helper visible; screen 27 row 7/Back 8 unchanged.
**Hardening:** CFont snapshot bounds/SEH; never write CFont in draw without restore; no allocation; no texture
refcount changes; draw read-only for config; arrow pointer only.
**Rollback:** restore `menu_native.cpp`; CFont restore reverts independently of A15.

## Chapter 88 — Agent A17 — Per-section page wiring wave 1 (Main/General/SMAA/SSAO/DOF/Bloom/Motion blur/God rays/Sun shafts/Height fog)

**Scope:** `src/core/menu_native.cpp` (wiring/config table), `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h`; `src/core/menu_settings.cpp` only for a verified tab-block fix (disjoint block).
**Depends on:** A3, A9, A10, A11, A12, A14, A15; `feature-parity.md:28-40`; page map `:126-161`.
**Steps:** 1. Verify rows == registry filtered tab, source order; A12 header/desc slots still paginate without
drop/overflow. Counts: Main 49, General 24, SMAA 1, SSAO 10, DOF 5, Bloom 4, Motion blur 6, God rays 6, Sun
shafts 3, Height fog 8 (`feature-parity.md:28-40`). 2. Master switches first/visible; ON/OFF hint matches
`EffectSwitchOn`; General `vanillaMode` local shim + read-only `qolVanillaProfile` correct. 3. Main switchboard:
49 rows/5 pages; pipeline/pipes/colorFilter shims (A10), mirrors equal source rows, `gamePreset`/`qualityPreset`
correct, no duplicate-key divergence. 4. Add section title/desc strings; test More chains, final Back, row
options. 5. Verify every kind/shim: BOOL/BOOL8/ENUM/INT/FLOAT/NOISEQ/RO; SSAO static; General `treeWind` restart,
`reflectionStyle` sync, `fixPcCarLight` restart, `transparentLockon`, `vanillaModeRowEdit`. 6. Fix only wave-1 tab
blocks; record commit evidence; do not touch later-wave tabs. 7. Receipt per section first open:
`[NativeMenu] section check wave=1 id=<id> rows=<N> pages=<M>`. 8. Test edit/persist/reopen: BOOL/ENUM/FLOAT/static
per section; verify INI keys.
**Deliverables:** wave-1 sections wired/verified with counts/shim evidence.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] section check wave=1`; each id present; counts match; edit
writes INI; Back/ESC parent row.
**Hardening:** builder bounds; no cached Config ptr; A9 override guard; no heap; SEH; no row reorder; preserve
ImGui output.
**Rollback:** revert wave-1 wiring/table slices; generic section loop still works.

## Chapter 89 — Agent A18 — Per-section page wiring wave 2 (Tonemap/Film grain/Colour filter/GTA IV/SSS/Radiosity/Pipe chain/VCS trails/Water/Clouds)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`;
`src/core/menu_settings.cpp` only for verified wave-2 tab-block fixes.
**Depends on:** A17 handoff; A3, A9, A10, A11, A12, A14, A15; `feature-parity.md:40-49`; page map `:162-200`.
**Steps:** 1. Verify counts: Tonemap 10, Film grain 3, Colour filter 16, GTA IV 15/24 runtime (report conflict:
feature parity says 24, page map 15; runtime `GetSettingRows()` filtered tab is authoritative; record actual),
SSS 15, Radiosity 10, Pipe chain 3, VCS trails 4, Water 35, Clouds 6. 2. GTA IV: mask bits, `ivGradePreset`
sync, grade floats/statics; A10 sync/mask -> Custom; reserved/RO marked; PBR override only where relevant.
3. Water: `waterPreset` sync, `rFw`/reflection shim, duplicates (`waterParallaxEnable` x2, `waterUnderwaterFog`
x2) share fields and show same value; lock markers/row-options reset; style/quality enums. 4. Colour filter:
`colorFilterEnable` shim; PBR hard override blocks edit/effective Modern; 16 rows/2 pages across crop/luma/Cb/Cr/
rgb/blur/vignette. 5. Radiosity: `radiosityType` sync, `doRadiosity`, `RadiosityFieldRowEdited`, AO; SSS/trails/
pipe/tonemap/grain/clouds edit through FinishRowEdit; Clouds persist via MenuWriteMissingIniKeys. 6. Fix only
wave-2 blocks; record runtime row-count table. 7. Receipt `[NativeMenu] section check wave=2 id=<id> rows=<N>
pages=<M>`. 8. Test toggle/float/enum/choice/mask/lock-reset per section; persistence; PBR override.
**Deliverables:** wave-2 wired/verified; choice-sync evidence; runtime count record.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] section check wave=2`; Water mirrors match; GTA IV edit flips
Custom/back; colorFilter read-only under PBR.
**Hardening:** A10 sync null-safe; mask writes via core/onEdit; no override write; bounded pagination; no heap;
SEH; no duplicate row rewrite.
**Rollback:** revert wave-2 slices; wave 1 unaffected.

## Chapter 90 — Agent A19 — Per-section page wiring wave 3 (Buildings/Vehicle/Vegetation/Lighting/Lighting & Sky/Peds/Shadows/Advanced)

**Scope:** `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`;
`src/core/menu_settings.cpp` only for verified wave-3 tab-block fixes; `src/core/menu_sections.cpp` for
Lighting/Advanced pane parity if needed.
**Depends on:** A17/A18 handoff; A3, A8, A9, A10, A11, A12, A14, A15; `feature-parity.md:49-58`; page map `:201-235`.
**Steps:** 1. Verify counts: Buildings 3, Vehicle 30, Vegetation 12, Lighting 2 (+Forward+ stats), Lighting &
Sky 13, Peds 5, Shadows 17, Advanced 32 (Shields separate A11: 7); reconcile runtime rows. 2. Vehicle:
reflection style sync/field shims, locks/row-options resets, envMapSize snap, MSAA; 30 rows/3 pages. 3. Vegetation:
duplicate grass rows share fields; `treeWind` restart; `treeFx` shim; RO note. 4. Lighting: `forwardPlusEnable`/
`forwardPlusDebug`; A8 stats via Diagnostics or page action; no custom pane omission. Lighting & Sky: sun/corona,
ambient clamp, mirrors. 5. Shadows: 17 rows, restart/diagnostic markers, shadow mode/fix* startup rows persist +
hint; `shadowStateProbe`/`interiorShadowBracket` notes on row options. 6. Advanced: 32 rows (Shields removed),
NOISEQ, keySwitch/keyReload hex (A13), startup/RO, diag/profiler shims, `forwardPlusFallback`; no duplicate Shields.
7. Fix only wave-3 blocks; verify `kCat_Advanced` includes Shields; update counts. 8. Receipt
`[NativeMenu] section check wave=3 id=<id> rows=<N> pages=<M>`. 9. Test edit/persist/reopen, restart markers,
RO, hex, Lighting stats, Shadows diagnostics, Vehicle lock resets.
**Deliverables:** wave-3 wired/verified; Lighting/Advanced parity; final 29-section record.
**Validation:** `python tools/fast_build.py --fastest` (retry transient locks; no `--check-shaders`).
**Acceptance / receipts:** grep `\[NativeMenu\] section check wave=3`; all ids present; 29 total; no Shields
duplicate; hex `0x...`; restart marked; no `?`.
**Hardening:** A17/A18 checklist + Shadows enum bounds; startup rows never pretend live; SEH; no draw writes;
slot-4 guards exercised on Advanced/Shields.
**Rollback:** revert wave-3 slices; prior waves + Shields remain; re-verify count.

## Chapter 91 — Agent A20 — Verification, receipts, docs & final report (build green, receipt grep checklist, screenshots checklist, docs updates, morning/user test script)

**Scope:** `docs/plans/native-menu-perfection-plan/*`, `docs/reports/native-menu-*.md`,
`docs/reports/native-menu-execution-report.md` (new if approved), `MASTER-TODO.md`/`docs/plans/next-lanes.md`
fold; no production source edits (open a fix lane and re-run if red).
**Depends on:** A1–A19, ch 92–100 docs; orchestrator screenshot verification.
**Steps:** 1. Run ch 98 gate; record exit, ASI bytes/mtime, free space, tasklist, key-string grep. 2. Run ch 92
build gates + manual script; collect receipts with ch 92/93 grep list; check no flood. 3. Verify gaps 1–22
(`feature-parity.md:188-261`) closed or explicitly deferred with reason/owner; add closure-status section
without rewriting old evidence. 4. ImGui regression: overlay, search, changed-only, presets, reset modal, named
configs, Shields nav; no row missing/duplicated; compare screenshots/strings. 5. Screenshots: root, categories,
one sample per wave, Tools pages, Shields, row options, screen 27, pause return; MiMo/orchestrator approve.
6. Update docs: page map (29 sections, Tools tree, page counts, Shields), history map (timeline/module map),
polish/parity addenda, conventions/art-direction cross-refs, receipt catalogue. 7. Fold execution summary into
`MASTER-TODO.md`/`next-lanes.md`. 8. Emit `native-menu-execution-report.md`: gap table, counts, receipts,
screenshots, deferred items, rollback point, ch 100 user script, commit status. 9. Orchestrator authorises commit;
record hash if given.
**Deliverables:** execution report, updated docs, receipt/screenshot checklists, DoD sign-off.
**Validation:** `python tools/fast_build.py --fastest` final run (retry transient locks; `--check-shaders` only
if shaders changed, none expected); post-build stat/grep.
**Acceptance / receipts:** DoD ch 97 checked; grep evidence attached; screenshots signed; build green; static
vs runtime evidence labelled honestly (`remaster-movement-mantra.md:273-275`).
**Hardening:** docs-only lane; no source/INI writes; verify quotes/lines against current tree; bounded log
extraction; no paths/secrets beyond repo convention.
**Rollback:** docs commits revertible; code per ch 95 snapshot.

## Chapter 92 — Test matrix: build gates, receipt verification list ([NativeMenu] extended receipts, page open/pop/set, cache invalidation, CFont restore), manual test script per screen (ADVANCED 27 → SkyGFX+ → ROOT → section → edit → persist → reopen; ESC paths; config slot switch; preset apply; pause menu)

**Build gates (in order; any fail stops):** (1) `tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH`; (2)
`df -h /e` free >500 MB; (3) `python tools/fast_build.py --fastest` (retry up to 3× on transient lock; expect
exit 0, `0 failed` shaders, MSBuild success, ASI deploy); (4) `stat -c '%s %y'
/e/games/gtasa_skygfx_plus/skygfx.asi` fresh; (5) `grep -a -o 'stage2b installed'
/e/games/gtasa_skygfx_plus/skygfx.asi | head -1`; (6) after launch confirm `skygfx_dbg.log` fresh mtime.
**Receipt verification list** (grep `skygfx_dbg.log`; bounded, not flood): install `\[NativeMenu\] stage2b
installed hooks=3 advRow=1 .*sections=29`; lifecycle `\[NativeMenu\] page open (name=ROOT|category=|section=|
name=.*more)`, `page pop name=`, `page close -> screen=27 item=7`; edit `\[NativeMenu\] set key=`, `\[Preset\]
applied=`, `\[Menu\] reset section`, `\[Menu\] reset `, `save INI requested`, `skygfx: loadConfig`; cache/slot
`\[NativeMenu\] slot4 (backup|restore)`, `stale reset`, `page rebuild reason=`; new modules `\[NativeMenu\]
(core init|core adopt|preset|changed page|search open|info page|diag page|diag noise|row flags|sync|edit
key=.*kind=|section name=|config|input repeat|art pass)`; CFont `\[NativeMenu\] art pass .*font_restore=1`.
**Manual test script per screen (screenshot each):**
1. Boot -> pause `ESC` -> Options (33) -> Display Setup (4) -> Advanced (27); confirm `SkyGFX+` row 7 at
   `(320,360)` and Back row 8 at `(320,390)`; open -> ROOT title `SkyGFX+`, 8 categories + Back.
2. Root -> every category/section: title/breadcrumb, desc/group rows, fit, More pages, last Back Y=430; Back/ESC
   returns to exact opening row; root Back -> ADVANCED row 7.
3. Section edits: BOOL/BOOL8 toggle L/R; ENUM/MASK/NOISEQ cycle L/R; INT/FLOAT step/debounce/acceleration;
   Accept -> Row options; RO `[RO]` + overlay fallback. Verify INI key/value and reopen persistence; log `set key=`.
4. ESC paths: section->category->root->screen 27 row 7; ESC at root; ESC during confirm/row options cancels
   without applying; no `SKYGFX` screen residue; pause menu reopens.
5. Tools: Presets (17, first Accept arms, second applies, `[Preset] applied`, cancel); Reset defaults (row +
   section, counts, mode/locks); Changed only (edit/reset lifecycle); Search (overlay); Info (counts/summary);
   Diagnostics (stats/noise text); Named configs (list/load/overwrite; invalid absent; New -> overlay); Save/Reload INI.
6. Config slot switch via overlay Config (`debugmenu_ui.cpp:219-222`) or Reload Inis/F11; reopen page -> current
   slot values, no `?`; if open-page switch path exists verify `page rebuild reason=config` + slot-4 restore.
7. Preset apply overlay + native: same INI/`gamePreset`; restart warning only where applicable. 8. Shields:
   native 7 rows edit/persist; ImGui once; Advanced pane no duplicate; reset works. 9. Pause menu close/reopen:
   vanilla Display Setup restored, no SkyGFX residue/crash/hang.

## Chapter 93 — Receipt schema: every new receipt line design (tag, fields, cap/throttle; no flood — bounded first-N + change/summary), one-shot vs throttled policy

**Policy:** one-shot init uses `dbglog_first(tag)` (`src/skygfx.h:144-152`); page/state lines use
`dbglog_throttle(tag)` (2 s, `src/skygfx.h:129-144`; `diagnostics.h:196-202`); edit lines only on state change;
draw loops never emit per frame/row. Install/restore failure lines are not throttled away (`ok=0`/`FAILED`).
Tags short ASCII; fields bounded with `snprintf`; values <=96 chars; no pointers except existing install addresses.

| Tag (grep token) | Fields (design) | When / cap |
|---|---|---|
| `[NativeMenu] core init` | `kinds=12 gates=24 step_overrides=14` | one-shot install |
| `[NativeMenu] core adopt` | `edit_kinds=8 steps=14` | one-shot install |
| `[NativeMenu] page open` | `name=<ROOT\|title> [category=\|section=\|(more)] crumbs=<...>` | open, throttled |
| `[NativeMenu] page pop` / `page close` | `name=<title>`; `page close -> screen=27 item=7` | transition, throttled |
| `[NativeMenu] set` | `key=<key> value=<formatted>` | change; bounded value |
| `[NativeMenu] preset` | `details name=<name> idx=<n> current=<n>` | details open, throttled |
| `[NativeMenu] reset row` | `key=<key> mode=default\|mode\|water\|refl ok=0\|1` | reset only, throttled |
| `[NativeMenu] reset section` | `name=<section> changed=<n> ok=0\|1` | confirm only |
| `[NativeMenu] changed page` | `rows=<n>` | page open, throttled |
| `[NativeMenu] search open` | `overlay` | action only |
| `[NativeMenu] info page` | `page=effective\|ini_keys\|all_settings count=<n>` | page open, throttled |
| `[NativeMenu] diag page` / `diag noise` | `page=<name>`; `q=<0..3> size=<n> ok=0\|1` | open/action |
| `[NativeMenu] row flags` | `key=<key> ro=.. ovr=.. gate=.. restart=..` | row options/first flagged, throttled |
| `[NativeMenu] sync` | `key=<key> active=<n> custom=0\|1` | state change only |
| `[NativeMenu] edit key=` | `kind=mask\|noise\|enum shim=<name>` | state change, throttled |
| `[NativeMenu] section name` | `name=<label> sw=.. on=.. desc=.. groups=<n>` | page open, throttled |
| `[NativeMenu] section check` | `wave=1\|2\|3 id=<id> rows=<n> pages=<n>` | first open per section |
| `[NativeMenu] config` | `list count=<n>`; `load name=<n> ok=..`; `save name=<n> ok=..` | open/action, throttled |
| `[NativeMenu] input repeat` | `key=<key> step=<n> rep=<n>` | first engage/row change |
| `[NativeMenu] page rebuild` | `reason=config\|rows\|sections\|slot` | change only, throttled |
| `[NativeMenu] slot4` | `backup valid=1 title=FEH_DIS`; `restore ok=0\|1` | open/close; failure always |
| `[NativeMenu] stale reset` | `screen=<n>` | state change, throttled |
| `[NativeMenu] art pass` | `back7=1 arrow=1 font_restore=1 title_glyph=plus\|plus_fallback` | one-shot |
| existing `[Preset] applied` | unchanged (`presets.cpp:90-91`) | apply only |
| existing `[Menu] reset section` | unchanged (`debugmenu_ui.cpp:1227`) | reset only |

No new line may contain per-frame counters, row dumps, unbounded filenames, or one line per drawn row. If a
tag exceeds 8 lines in 2 s, stop and fix the call site.

## Chapter 94 — Cross-cutting hardening checklist per lane (allocs, SEH, COM, device loss, bounded buffers, null guards, no writes in draw if avoidable)

- **Allocs:** no `new`/`malloc`/STL/literal-alloc in hooks, draw, page build or formatting; fixed stack/POD
  statics (`g_items[12]`, `g_pageStack[16]`, `valBuf[96]`). Config list fixed arrays + hard cap, find handle
  closed; no per-frame registry copy.
- **SEH:** every hook wrapper and untrusted call (CFont, `GetStringWidth`, sprite draw, helper text, registry,
  persist, originals, file scan) inside `__try/__except(EXCEPTION_EXECUTE_HANDLER)`; pre-seed output buffers;
  fallback page = Back + root title.
- **COM/device loss:** native pages create no D3D/COM/RW resources and take no COM refs; use existing game
  CFont/sprite pointers; never `Release`/destroy `g_iblTex`, utility noise or front-end sprites. ImGui owns its
  reset; native retains no ImGui pointers. Overlay config edits absorbed by A15 token/rebuild.
- **Bounded buffers:** `snprintf`/`strncpy` with `size-1` + explicit NUL; marker helpers check room; paths
  `MAX_PATH`; title/crumb/cursor bounded; enum scan capped 64 in bridge; page count clamped 12.
- **Null guards:** `self`, `config`, row, key, label, names, out, path, section/row indices, sprite pointer,
  original hooks, `SafeReadableSpan` before every game-memory read/write; null config shows read-only state,
  never writes.
- **No writes in draw:** draw reads config/formats only; edits/reset/preset/persist/rebuild/cache happen from
  input/action handlers; draw-triggered `RebuildPage` only as state repair after token mismatch and never writes
  Config/INI.
- **Hook integrity:** verify bytes + target before each hook (`menu_native.cpp:1154-1218`); fail closed with
  `stage2b FAILED`; never assume other exe versions share addresses; check ADV table before edit
  (`AdvancedScreenLooksSane`, `:1220-1232`).
- **Refcounts/leaks:** no `VirtualAlloc` per open/page (trampolines once at install); no open handles/GDI; no
  game texture/object ownership taken; no `delete` on game memory; no static STL growth.
- **State restore:** CFont snapshot/restore (A16); slot-4 backup/restore + cache invalidation (A15); helper/
  controllerError clear on switch (`MenuSwitchSideEffects`, `:827-833`); stack clear on close/stale.
- **Logging:** bounded one-shot/throttled/change-only per ch 93; no per-row/per-frame `dbglog` without guard;
  no user paths/keys beyond bounded fields.

## Chapter 95 — Rollback & backup protocol (INI backup, slot-4 backup/restore invariants, feature flags if any default-off, preserve legacyFaithful & default behaviour)

**Pre-lane backup (orchestrator):** copy `E:\games\gtasa_skygfx_plus\skygfx.ini` to `skygfx.ini.pre-partc.bak`;
copy `configs\` to `configs.pre-partc.bak\` if present; leave `skygfx_CURRENT_BACKUP.ini`/`skygfx.default.ini`
untouched; archive uncommitted menu family/docs (history map `:217-219`); record ASI SHA-256 and last
`backups\skygfx_<ts>.asi` (`tools/fast_build.py:809-822`). No lane overwrites the user's INI/named configs
during tests except the active slot under test; restore at exit.
**INI rollback:** stop game; copy `.pre-partc.bak` over `skygfx.ini`; restore `configs` if changed; verify
bytes/hash; relaunch and confirm reads. Never call `saveConfig()`/`CMenuManager::SaveSettings()`; only
`IniPathForSlot + saveConfigTo + MenuWriteMissingIniKeys`.
**Slot-4 invariants:** `NativeMenuScreen` is `0xE2` bytes (`menu_native.cpp:108-115`); backup only from vanilla
`FEH_DIS` screen 4 at `0x8CE390`; never write `aScreens` base/other screens; keep 12 items + trailing zero
terminators; restore on every non-GO_BACK and stale-screen path; always invalidate option cache
`0x8CDFF0`/`0xBA8269` after write/restore (`:248-273`); restore only if backup title `FEH_DIS`; on failure log
`[NativeMenu] slot4 restore ok=0` and fall back to screen 27 row 7 (`:1220-1232`), never leave half-written
Display. Crash between save/restore is known risk (history map `:231-233`): next launch uses vanilla exe table;
no persistent page state exists.
**Flags/defaults:** no new INI key/default introduced by this plan; all changes additive/parity. `legacyFaithful`
stays default OFF and memory-only (`remaster-movement-mantra.md:214`; history map `:124`); presets/Vanilla
defaults and `gamePreset` semantics untouched. Any emergency kill switch requested by orchestrator must be
default-off (`0 = old behaviour`), read once at init, never rewrite user INI; do not add pre-emptively.
**Per-lane rollback:** handoff notes snapshot/backup; revert only scoped files (or copy snapshot), rebuild
`--fastest`, verify phase gate receipts. ASI restore is last resort and must be followed by clean build from
restored source so binary/source do not diverge. Failed lane never rolls back another lane's files; orchestrator
sequences.

## Chapter 96 — Risk register & mitigations (slot-4 corruption, aScreens size, hook byte drift on other exe versions, cache staleness, double free of sprites, ImGui/native divergence, user test kills)

| Risk | Impact | Likelihood | Mitigation / detection | Owner |
|---|---|---|---|---|
| Slot-4 corruption/leftover SkyGFX screen | High: Display Setup broken until restart | Low-Med | Backup only vanilla `FEH_DIS`; restore all non-GO_BACK/stale paths; validate restore; invalidate cache; A15 receipts/tests; never write base/other screens | A15/A2 |
| `aScreens` size/stride or >12-item write | High crash | Low | Static asserts `0x12/0xE2` (`menu_native.cpp:114-115`), clamp 12, `SafeReadableSpan`, tests; no base pointer rewrite | A2/A11 |
| Hook byte drift on other exe versions | Hooks fail or crash | Medium | `VerifySiteBytes` before patch; fail closed with `FAILED`; no fallback to unverified addresses; target-exe tests; document v1.0 US addresses | A2/A15 |
| Cache staleness (`0x8CDFF0`/`0xBA8269`) | Wrong wrap/count/rows | Medium | Invalidate every page-table write/restore; A15 receipts/tests; static table comparison | A15 |
| Double free/Release of sprites/textures (front-end, IBL, noise) | Crash/visual break | Low | Native reads sprite pointer only; never Release/destroy; noise only via `GenerateUtilityTexture`; art check | A16/A8 |
| ImGui/native divergence (strings, defaults, shims, counts) | Two truths for user | Medium | A1 golden strings; shared registry/core; A10 shim audit; A20 overlay/native checklist; 29-section test | A1/A10/A20 |
| User test kills / game running during build | Locked ASI, lost test/corrupt observation | Med-High | Ch 98 tasklist check; fast_build kill documented; retries; post-build stat; INI backup; re-run after kill | Orchestrator |
| Uncommitted menu family / no diff baseline | Hard rollback | High at start | Snapshot/commit baseline before P0; per-lane handoffs; ASI backups | Orchestrator/GLM |
| Text-entry limit (`configs`, hotkeys) surprises user | Feature feels missing | Medium | Overlay fallback policy A13; row explanations; ch 100 says what to report; no fake native search box | A13/A7 |
| Receipt flood / log growth | Perf/diag noise | Medium | Ch 93 first/throttle/change caps; A20 grep + line-count check | All/A20 |
| Restart-only rows misreported live | User confusion | Medium | `RowNeedsRestart` markers + row-options text + preset warning; persist then tell truth | A9/A4/A12 |

Detection is always receipt grep + ch 92 script + screenshot review; do not close a risk on static evidence
alone. T2 static evidence is not runtime proof (`native-menu-polish.md:102-105`).

## Chapter 97 — Definition of Done for the 100-chapter plan (all 20 agents landed, build green, deployed ASI bytes, every gap closed or explicitly deferred, no regression to ImGui, receipts present, screenshots verified by orchestrator)

- [ ] A1–A20 landed in order with handoff evidence; no lane edit outside scope.
- [ ] P0–P4 exit gates passed; single-writer log shows no concurrent writers.
- [ ] `python tools/fast_build.py --fastest` green; deployed ASI bytes/mtime recorded; install receipt
  `sections=29`; no new warnings in touched TUs.
- [ ] All 22 gaps (`native-menu-feature-parity.md:188-261`) closed or explicitly deferred (reason/owner) in
  execution report.
- [ ] 363 rows / 318 unique keys intact; Shields 7 rows native-reachable and once in ImGui; 29 sections.
- [ ] Every section opens/pops/edits/persists/reopens; ESC/Back returns opening row; slot 4 restored on switch/
  close; config slot switch/reload shows current values, no `?`.
- [ ] Row options/reset/presets/changed/info/diagnostics/configs/hex/input/group/desc receipted + ch 92 covered.
- [ ] ImGui regression: overlay/search/changed-only/presets/reset modal/named configs/nav work; before/after
  screenshots show no unintended change.
- [ ] Receipts present and bounded (ch 92/93 grep); no per-frame/per-row flood.
- [ ] Screenshots (root, categories, sections, Tools, Shields, row options, screen 27, pause) reviewed/signed by
  orchestrator + MiMo; CFont restore/arrow gating verified.
- [ ] Rollback point/INI/config/ASI backups recorded; execution report landed; docs indexed; ch 100 script handed
  off; no overclaim (static vs runtime labelled, `remaster-movement-mantra.md:273-275`).

## Chapter 98 — Build/deploy gate procedure (tasklist check gta_sa.exe, fast_build --fastest, transient lock retries, E: free space >500MB, ASI stat/mtime, key string grep)

Run before/after every lock handoff; paste raw output into the handoff note.
```bash
# 1) game process (fast_build kills a running game itself; record whether one ran)
tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
# 2) deployment volume free space (must be >500 MB)
df -h /e
# 3) build + shader check (no --check-shaders unless shaders changed) + deploy
python tools/fast_build.py --fastest
# 4) ASI stat/mtime (fresh timestamp, non-zero size)
ls -l /e/games/gtasa_skygfx_plus/skygfx.asi
stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
# 5) key string grep in deployed binary
grep -a -o 'stage2b installed' /e/games/gtasa_skygfx_plus/skygfx.asi | head -1
grep -a -o '\[NativeMenu\]' /e/games/gtasa_skygfx_plus/skygfx.asi | head -1
# 6) process state after deploy
tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
```
Retries: on transient MSBuild/link/deploy lock, wait 5 s, ensure `gta_sa.exe` not running, retry `--fastest`
up to 3×. Never delete game ASI/INI to force a pass; never run `premake`. `--check-shaders` required only if
shaders/resources changed (core/page lanes should not touch shaders); record separately if invoked. Gate passes
only with fresh ASI bytes/mtime + install receipt; a green compile without deploy is not a pass. If `E:` free
space is near 500 MB floor, stop and report before building (`fast_build` writes `backups/` and `build/` temps).

## Chapter 99 — Documentation deliverables (plan parts, per-agent reports, MASTER-TODO/next-lanes fold, native-menu page map update, conventions/art-dir cross-refs)

1. **Plan parts:** Part A (ch 1–30), Part B (ch 31–70), Part C (this file, ch 71–100) under
   `docs/plans/native-menu-perfection-plan/`; index/README if Part A owns it; exact chapter numbering/titles and
   phase↔agent cross-links.
2. **Per-agent reports:** `docs/reports/native-menu-agent-<id>.md` per landed agent (or folded by phase):
   scope, diff, build, receipts, tests, rollback hash; `file:line` evidence; no stale copied line numbers
   (`remaster-movement-mantra.md:308-310`).
3. **Final execution report:** `docs/reports/native-menu-execution-report.md` (A20): gap closure table, section/
   page counts, receipts/screenshots, deferred items, user-test result, rollback point.
4. **Page-map update:** `docs/reports/native-menu-page-map.md`: 29 sections, Tools & Config tree, Shields,
   group/desc effects on pagination, changed-only/info/diag/config pages, exact page counts.
5. **History-map update:** `docs/reports/native-menu-history-map.md`: A1–A20 timeline entries, module map
   (`menu_core.*`, final native sizes), stale bits; don't rewrite earlier snapshots.
6. **Parity/polish updates:** `native-menu-feature-parity.md` closure addendum mapping gaps 1–22 to chapters/
   receipts; `native-menu-polish.md` final validation/screens; `native-menu-vanilla-conventions.md`/
   `native-menu-art-direction.md` cross-ref addenda (CFont restore, group/desc decision, Tools tree) without
   erasing original evidence.
7. **Repo TODO fold:** `MASTER-TODO.md` + `docs/plans/next-lanes.md`: one folded "Native menu perfection plan
   (Part C) — DONE/DEFERRED" entry with links/counts/next-lane pointers; GLM owns index hygiene.
8. **Handoff:** ch 100 script copied into execution report and given to user; orchestrator keeps screenshot
   index and rollback instructions.

## Chapter 100 — Final user test script & handoff: exact steps to reproduce/verify in-game and what to look at, and what the user should report back.

**Before launching:** close game; orchestrator has built/deployed ASI (ch 98) and backed up `skygfx.ini`/
`configs/`; note ASI timestamp; clear/rename old `skygfx_dbg.log` if present. Launch
`E:\games\gtasa_skygfx_plus\gta_sa.exe` normally.
**In-game path (keyboard; controller uses same Accept/Back/L/R):**
1. Reach gameplay/lobby; press `ESC`, choose `Options` -> `Display Setup` (4) -> `Advanced` (27). Look for
   `SkyGFX+` at row 7 and Back row 8 at Y=390; select SkyGFX+ with Accept/Enter.
2. On ROOT `SkyGFX+`: title, 8 categories, Tools & Config, Back; vanilla look (light-blue title, blue selected
   row, arrow only on selected row, back7 backdrop top-right, helper line bottom-right).
3. Walk every category/section once (SMAA, SSAO, DOF, Bloom, Motion blur, God rays, Sun shafts, Height fog,
   Tonemap, Film grain, Colour filter, GTA IV, SSS, Radiosity, Pipe chain, VCS trails, Water, Clouds, Buildings,
   Vehicle, Vegetation, Lighting, Lighting & Sky, Peds, Shadows, Advanced, Shields, Main, General): correct
   title/breadcrumb, group headers, desc/hint, `More >`, Back last, no clipping/overlap, no item below bottom.
   Back/ESC deep page returns to opening row; root Back returns to screen 27 row 7.
4. Edits (note originals): toggle SSAO (`L/R`), cycle `Tonemap operator`, hold Right on `SSAO radius` (200 ms
   then faster numeric), toggle GTA IV bit (combo -> `Custom`), try `colorFilter` under PBR (shows `[OVR]`/
   effective Modern, refuses edit), Accept on row -> Row options (key/value/default/note/range; Reset to default
   press-twice). Close/reopen; values persist.
5. Tools & Config: Presets (all 17; first Accept arms, second applies, cancel; restart warning only when
   applicable; `[Preset] applied`); Reset defaults (section count, cancel then confirm); Changed only (edit
   appears, reset removes); Search (opens ImGui); Info (summary, INI Keys/All Settings counts/pages);
   Diagnostics (stats; `Regenerate noise` updates text); Named configs (load/overwrite, New -> overlay, hex
   `0x...`); Save/Reload INI active slot.
6. ESC/slot: section->category->root->screen 27; open overlay from Tools, change Config slot (or F11/Reload
   Inis), close overlay, reopen native page -> selected slot values, no `?`, no leftover table. Open/close pause
   5×; Display Setup is vanilla again.
7. Shields: native edit/persist/reopen; ImGui nav shows once; Advanced pane no duplicate.
**Look at:** title `SkyGFX+` (`+` renders? if tofu/blank report), row/column alignment, right values not clipped/
touching helper band, arrow only pages 4/27, contrast, Back/More centred, helper text (`ENTER MENU`/`BACK`/
`ADJUST`), missing/duplicate rows, crash/hang/black screen, stale SkyGFX page in pause/display.
**Report back:** exact path/screen + reopen repro; full-screen screenshots (expected vs actual); tail of
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` lines with `[NativeMenu]`/`[Preset]`/`[Menu]`; before/after INI
values and persistence after restart; input oddity (key/button, repeat speed, double action); any crash/time and
whether `gta_sa.exe` ran during build/deploy; pass/fail screens and MiMo/orchestrator screenshot approval.
**Handoff package:** ASI + INI backup paths, this script, ch 92/93 grep checklist, ch 95 rollback, ch 97 DoD,
execution report link. User/owner reports back; orchestrator triages into fix lane (same gates/receipts) or
records accepted deferral.
Fix type: docs | Files: docs/plans/native-menu-perfection-plan/part-c-ch71-100.md

---

# Appendix — 20-Agent Dispatch Manifest

Extracted from Part C chapters 72–91 (phases per ch 71: P0 = 72; P1 = 73, 74, 80, 81, 83, 85, 86; P2 = 75, 76, 77, 78, 79, 84; P3 = 82, 88, 89, 90; P4 = 87, 91). `C` = `src/core/`; all paths are verbatim from the lane chapters.

| Agent | Phase | Title | Scope files | Depends on | Plan chapters |
|---|---|---|---|---|---|
| A1 | P0 | Shared menu core extraction (new src/core/menu_core.h/.cpp: row kind enum, grey/gate, value format, step tables, defaults; ImGui+ native consume it; ImGui output byte-identical) | `C/menu_core.h` (new), `C/menu_core.cpp` (new), `C/menu_internal.h`, `C/menu_settings.cpp`, `C/menu_rows.cpp`, `C/menu_native.h`, `C/menu_native_bridge.cpp`, `C/menu_native.cpp` (include/forwarder only), `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters` (if present) | ch 71; `menu_internal.h:37-66`; `menu_settings.cpp:1763-1809`, `:2243-2264`; `menu_rows.cpp:171-188`; `menu_native.cpp:451-545` | 72 (lane); 71; cross-cutting 93–96, 98 |
| A2 | P1 | Native adopts shared core (menu_native.cpp/bridge slim; delete duplicate enums/format/step code; keep behaviour) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A1 (ch 72); `menu_native.cpp:451-545`, `:557-649`; `menu_native_bridge.cpp:30-163` | 73 (lane); 72 |
| A3 | P1 | Navigation polish (category labels, breadcrumbs/titles, cursor memory, More/Back geometry per art-dir proposal, empty states) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A2 (ch 73); art direction `:100-144`; page map `:63-235` | 74 (lane); 73; page tree spec 31 |
| A4 | P2 | Presets page (native preset browser + apply + details + restart warning) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A3, A2; `presets_table.cpp:4-21`; `presets.cpp:19-92`; `debugmenu_ui.cpp:952-978` | 75 (lane); 61, 73, 72 |
| A5 | P2 | Per-row & section reset (RowDefaultStr/Value, confirm modal, mode/locks) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A3, A2; `menu_settings.cpp:1763-1809`, `:1816-1927`, `:1938-2070`; `menu_rows.cpp:268-283`, `:583-634`; `menu_presets.cpp:412-436`; `debugmenu_ui.cpp:1186-1254` | 76 (lane); 21, 73, 72 |
| A6 | P2 | Search / Changed-only page | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A3, A2; `menu_rows.cpp:583-634`; `debugmenu_ui.cpp:1073-1090`; benchmark `:142-160` | 77 (lane); 22, 73, 72 |
| A7 | P2 | Info pages (INI Keys, All Settings coverage, effective summary) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/menu_sections.cpp` (pure summary extractor only) | A3, A2; `menu_sections.cpp:571-598`, `:733-760`, `:774`; `menu_settings.cpp:2209-2240`; `feature-parity.md:200-205` | 78 (lane); 23, 73, 72 |
| A8 | P2 | Diagnostics page + noise preview strategy | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/menu_sections.cpp` (reuse A7 summary/optional line extractor) | A7, A3, A2; `menu_sections.cpp:283-300`, `:661-730`; `debugmenu_ui.cpp:1917+`; `utilitynoise.cpp:282-377` | 79 (lane); 24, 78, 73, 72 |
| A9 | P1 | Tooltips/gate reasons/helper footer catalogue + dimming/hard-override visuals | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A2; A3 optional; `menu_settings.cpp:1815-1927`; `menu_rows.cpp:193-260`, `:396-476`; art direction `:56-69`, `:125-144` | 80 (lane); 25, 72 |
| A10 | P1 | PresetChoice sync + MASK/noise ENUM shims + generic edit-shim parity | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/menu_presets.cpp` (only shared sync dispatcher; no preset-table edits) | A2; `menu_presets.cpp:214-300`, `:353`, `:504-519`, `:577-581`, `:629-666`, `:769-773`, `:851-887`, `:1015-1020`, `:1117-1168`; `menu_native_bridge.cpp:110-138` | 81 (lane); 12, 26, 72 |
| A11 | P3 | Shields section fix + section-table coverage (new MenuSection + ImGui tab compatibility) | `C/menu_sections.cpp`, `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/menu_internal.h` (only if an accessor declaration is needed; lock token) | A2, A3; `menu_settings.cpp:436-464`; `menu_sections.cpp:75-177`, `:283-305`; `feature-parity.md:64-68,219-221` | 82 (lane); 26, 60, 73, 72 |
| A12 | P1 | Group headers, section descriptions, ON/OFF pills/hints, disabled styling | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/menu_sections.cpp` (master-switch/desc wrapper), `C/menu_internal.h` (declaration only) | A3, A11, A9; `menu_sections.cpp:234-258`, `:373-403`; `menu_internal.h:154-161`; page map `:126-235`; art direction `:100-123` | 83 (lane); 26, 74, 82, 80 |
| A13 | P2 | Named custom configs & text entry policy (native name entry or overlay fallback) + hex/hotkey policy | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`, `C/debugmenu_ui.cpp` (share validator), `C/menu_core.cpp/.h` (shared name validator) | A3, A2; `debugmenu_ui.cpp:737-784`, `:1258-1313`, `:1896-1903`; `main_config.cpp:2949-2990`, `:3535-3550`; `menu_sections.cpp:639-643`; `menu_settings.cpp:1342-1346` | 84 (lane); 27, 74, 73 |
| A14 | P1 | Input polish (repeat/debounce/acceleration/sounds/controller/ESC consistency) | `C/menu_native.cpp` (input state only; no bridge ABI unless tiny helper) | A2, A5; `menu_native.cpp:938-1070`; `vanilla-conventions.md:49-63`; art direction `:91-98` | 85 (lane); 15, 73, 76 |
| A15 | P1 | Page staleness/rebuild + slot-4 integrity guards (cache invalidation, switch screen leftovers, stale pointer checks) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h` | A2, A3, A11; `menu_native.cpp:248-273`, `:350-361`, `:1002-1151`; `menu_settings.cpp:1536-1545`; `main_config.cpp:2949-2990`; `native-menu-polish.md:57-76` | 86 (lane); 69, 73, 74, 82 |
| A16 | P4 | Art/vanilla-plus pass (title/rows/arrow/helper/backdrop, CFont restore, arrow gating for pages 4/27, polish against native-menu-art-direction.md) | `C/menu_native.cpp` only (read-only review of art-direction) | A3, A9, A12; A17–A19 landed for the final P4 pass; art gate MiMo senior art director (`remaster-movement-mantra.md:237-245`) | 87 (lane); 14, 74, 80, 83 |
| A17 | P3 | Per-section page wiring wave 1 (Main/General/SMAA/SSAO/DOF/Bloom/Motion blur/God rays/Sun shafts/Height fog) | `C/menu_native.cpp` (wiring/config table), `C/menu_native_bridge.cpp`, `C/menu_native.h`; `C/menu_settings.cpp` only for a verified tab-block fix (disjoint block) | A3, A9, A10, A11, A12, A14, A15; `feature-parity.md:28-40`; page map `:126-161` | 88 (lane); 32–41, 74, 80, 81, 82, 83, 85, 86 |
| A18 | P3 | Per-section page wiring wave 2 (Tonemap/Film grain/Colour filter/GTA IV/SSS/Radiosity/Pipe chain/VCS trails/Water/Clouds) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`; `C/menu_settings.cpp` only for verified wave-2 tab-block fixes | A17 handoff; A3, A9, A10, A11, A12, A14, A15; `feature-parity.md:40-49`; page map `:162-200` | 89 (lane); 42–51, 88, 74, 80, 81, 82, 83, 85, 86 |
| A19 | P3 | Per-section page wiring wave 3 (Buildings/Vehicle/Vegetation/Lighting/Lighting & Sky/Peds/Shadows/Advanced) | `C/menu_native.cpp`, `C/menu_native_bridge.cpp`, `C/menu_native.h`; `C/menu_settings.cpp` only for verified wave-3 tab-block fixes; `C/menu_sections.cpp` for Lighting/Advanced pane parity if needed | A17/A18 handoff; A3, A8, A9, A10, A11, A12, A14, A15; `feature-parity.md:49-58`; page map `:201-235` | 90 (lane); 52–59, 88, 89, 79, 74, 80, 81, 82, 83, 85, 86 |
| A20 | P4 | Verification, receipts, docs & final report (build green, receipt grep checklist, screenshots checklist, docs updates, morning/user test script) | `docs/plans/native-menu-perfection-plan/*`, `docs/reports/native-menu-*.md`, `docs/reports/native-menu-execution-report.md` (new if approved), `MASTER-TODO.md`/`docs/plans/next-lanes.md` fold; no production source edits (open a fix lane and re-run if red) | A1–A19, ch 92–100 docs; orchestrator screenshot verification | 91 (lane); 92–100; 97 (DoD) |

Notes: Phase assignments follow the ch 71 phase table (P0 = 71, 72 plus cross-cutting 93, 94, 95, 96, 98; P1 = 73, 74, 80, 81, 83, 85, 86; P2 = 75, 76, 77, 78, 79, 84; P3 = 82, 88, 89, 90; P4 = 87, 91, 92, 97, 99, 100). A16's lane text says "A17–A19 landed for the final P4 pass" while the phase table places 87 in P4 — see ch 71 and ch 87. Scope paths prefixed `C/` mean `src/core/`; chapter/depends cells otherwise quote the lane chapters verbatim.
