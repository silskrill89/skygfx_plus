# Native menu perfection plan — Part A (chapters 1–30)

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
