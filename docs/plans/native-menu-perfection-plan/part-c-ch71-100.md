# Native Menu Perfection Plan — Part C: Execution Plan (Chapters 71–100)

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
## 71 Execution sequencing: 5 phases (P0 shared core, P1 native core adoption, P2 gap features, P3 per-section pages + Shields + presets/search/info, P4 polish + docs/verification); which chapters map to which phase; file-conflict/serialization rules (single writer for menu_native.cpp, menu_internal.h, menu_native_bridge.cpp, menu_native.h, build/skygfx.vcxproj; disjoint per-section row-table edits)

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
## 72 Agent A1 — Shared menu core extraction (new src/core/menu_core.h/.cpp: row kind enum, grey/gate, value format, step tables, defaults; ImGui+ native consume it; ImGui output byte-identical)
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
## 73 Agent A2 — Native adopts shared core (menu_native.cpp/bridge slim; delete duplicate enums/format/step code; keep behaviour)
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
## 74 Agent A3 — Navigation polish (category labels, breadcrumbs/titles, cursor memory, More/Back geometry per art-dir proposal, empty states)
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
## 75 Agent A4 — Presets page (native preset browser + apply + details + restart warning)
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
## 76 Agent A5 — Per-row & section reset (RowDefaultStr/Value, confirm modal, mode/locks)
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
## 77 Agent A6 — Search / Changed-only page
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
## 78 Agent A7 — Info pages (INI Keys, All Settings coverage, effective summary)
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
## 79 Agent A8 — Diagnostics page + noise preview strategy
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
## 80 Agent A9 — Tooltips/gate reasons/helper footer catalogue + dimming/hard-override visuals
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
## 81 Agent A10 — PresetChoice sync + MASK/noise ENUM shims + generic edit-shim parity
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
## 82 Agent A11 — Shields section fix + section-table coverage (new MenuSection + ImGui tab compatibility)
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
## 83 Agent A12 — Group headers, section descriptions, ON/OFF pills/hints, disabled styling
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
## 84 Agent A13 — Named custom configs & text entry policy (native name entry or overlay fallback) + hex/hotkey policy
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
## 85 Agent A14 — Input polish (repeat/debounce/acceleration/sounds/controller/ESC consistency)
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
## 86 Agent A15 — Page staleness/rebuild + slot-4 integrity guards (cache invalidation, switch screen leftovers, stale pointer checks)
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
## 87 Agent A16 — Art/vanilla-plus pass (title/rows/arrow/helper/backdrop, CFont restore, arrow gating for pages 4/27, polish against native-menu-art-direction.md)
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
## 88 Agent A17 — Per-section page wiring wave 1 (Main/General/SMAA/SSAO/DOF/Bloom/Motion blur/God rays/Sun shafts/Height fog)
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
## 89 Agent A18 — Per-section page wiring wave 2 (Tonemap/Film grain/Colour filter/GTA IV/SSS/Radiosity/Pipe chain/VCS trails/Water/Clouds)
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
## 90 Agent A19 — Per-section page wiring wave 3 (Buildings/Vehicle/Vegetation/Lighting/Lighting & Sky/Peds/Shadows/Advanced)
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
## 91 Agent A20 — Verification, receipts, docs & final report (build green, receipt grep checklist, screenshots checklist, docs updates, morning/user test script)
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
## 92 Test matrix: build gates, receipt verification list ([NativeMenu] extended receipts, page open/pop/set, cache invalidation, CFont restore), manual test script per screen (ADVANCED 27 → SkyGFX+ → ROOT → section → edit → persist → reopen; ESC paths; config slot switch; preset apply; pause menu)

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
## 93 Receipt schema: every new receipt line design (tag, fields, cap/throttle; no flood — bounded first-N + change/summary), one-shot vs throttled policy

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
## 94 Cross-cutting hardening checklist per lane (allocs, SEH, COM, device loss, bounded buffers, null guards, no writes in draw if avoidable)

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
## 95 Rollback & backup protocol (INI backup, slot-4 backup/restore invariants, feature flags if any default-off, preserve legacyFaithful & default behaviour)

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
## 96 Risk register & mitigations (slot-4 corruption, aScreens size, hook byte drift on other exe versions, cache staleness, double free of sprites, ImGui/native divergence, user test kills)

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
## 97 Definition of Done for the 100-chapter plan (all 20 agents landed, build green, deployed ASI bytes, every gap closed or explicitly deferred, no regression to ImGui, receipts present, screenshots verified by orchestrator)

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
## 98 Build/deploy gate procedure (tasklist check gta_sa.exe, fast_build --fastest, transient lock retries, E: free space >500MB, ASI stat/mtime, key string grep)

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
## 99 Documentation deliverables (plan parts, per-agent reports, MASTER-TODO/next-lanes fold, native-menu page map update, conventions/art-dir cross-refs)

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
## 100 Final user test script & handoff: exact steps to reproduce/verify in-game and what to look at, and what the user should report back.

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
