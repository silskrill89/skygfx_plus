# Native menu V12 (P5) — V-wave closeout: GTA VI-look restyle (Style Spec v1)

Status: docs-only closeout report. Lane V12 (`docs/plans/gta6-look-menu-rearrangement-plan.md` P5/V12 row, `:399,479`; authority `docs/reports/gta6-menu-visual-research.md` Style Spec v1). Snapshot: 2026-12-25 UTC. Write scope: this file only; no source, INI, build or resource edits. No agent launched the game or captured a screenshot.

Evidence labels: **PASS (static/build)** = re-verified in source, reports or the deployed ASI by this lane; **UNVERIFIED** = requires the next in-game user run/screenshots (V11 §2–§3).

## 0. Verdict

**PASS (static/build)** — V1–V12 complete: P0–P3 code waves (V1/V2/V4/V5/V7/V8) plus their wave checks (V3/V6/V9), the V9 collision/slide fix, P4/V10 deferred by decision, and P5 acceptance (V11) + closeout (V12). **UNVERIFIED (runtime)** — no screenshot, live log, motion feel, SA/V toggle or post-build boot has been observed (`native-menu-v11-acceptance.md:7-9,118-126`; `world-W11-wave-check.md:13`). User/orchestrator owns the final visual and usability verdict (plan `:381-382`).

## 1. Final deploy evidence

Verified by this lane 2026-12-25 19:19–19:20 UTC (`stat`, `sha256sum`, `tasklist`, binary `grep -aoF -c`):

| Check | Result |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\skygfx.asi` |
| Bytes | **3,193,344** (expected; matches V9-fix / V11) |
| mtime UTC | **2026-12-25 19:17:33.784475800 +0000** (expected 19:17:33 UTC) |
| sha256 | `2d6a5b29a604ab4ba080411ca0a886d6dd890c75be30d4870459a2d754e41e0d` (expected `2d6a5b29…`) |
| Game process | `tasklist | grep -i gta_sa` → not running |
| Receipt literals in ASI (`grep -aoF -c`, each ≥1) | `stage2b installed`, `style motion`, `style backdrop`, `style fallback reason=%s`, `[Race] checkpoint`, `[Race] data load`, `[Race] hooks installed`, `[World] zone load`, `[World] pack load` |
| V11 acceptance cross-check | Same bytes/mtime/sha256 as `native-menu-v11-acceptance.md:13-18`; seven style receipts + skin/UISkin format strings each once (`:27-42`) |
| Source freshness | `src/core/menu_native.cpp` mtime 2026-12-25 19:17:28.985 UTC < ASI mtime (`native-menu-v11-acceptance.md:19`); R06 `race_checkpoints.obj` 19:17:01 UTC < ASI (`race-R06-checkpoints.md:82-83`) |
| Git | HEAD `24d911a297542d35f1b62325ebcc4aa92d1cc722`; `src/core/menu_native.cpp` and `docs/reports/` untracked (`??`); `git status --porcelain` 488 entries (uncommitted worktree) |
| Live INI | `customSkinning = 1`, `ui_preset = "V"` (`native-menu-v11-acceptance.md:23`) |

## 2. V1–V12 ledger

ASI sizes are from each lane report's deploy record; deltas after V5 include concurrent U-wave (`ui-look` skin selector) and race/world lane objects.

| Lane | Wave | What landed | ASI after lane (bytes, UTC) | Report | Verdict |
|---|---|---|---|---|---|
| V1 | P0 | Style Spec v1 tokens (`kVi*`, sunset ramp, 12 type roles), geometry/motion constants, `Style_DrawRect` wrapper, pure helpers, `StyleClocks` POD scaffolding, `style init` receipt | 3,047,424, 17:38:42 | `native-menu-v1-style.md` | landed, build green |
| V2 | P1 | Rows/type/palette, wide cream bar + 3 px rail, arrow retired except screen 27, group/desc slots, measured truncation, `style layout` receipt | 3,056,128, 17:43:12 | `native-menu-v2-rows.md` | landed, build green |
| V3 | P1 check | Static audit of V1/V2 (budget, truncation, arrow, receipts, artifact) | same | `native-menu-v3-check.md` | PASS static; D1 Back-row clip (low), R1–R4 risks |
| V4 | P2 | Eyebrow, text-only `VI` / `LAUNCH SERIES` bundle mark, Pricedown title at (40,26), 3-segment crumb strip + sunset underline, footer divider; V3 D1 fixed (`kStyleCanvasH=448` clamp); `style chrome` + `style fallback reason=measure` receipts | 3,061,248, 17:47:19 | `native-menu-v4-chrome.md` | landed; D1 fixed; R2 closed |
| V5 | P2 | Markers `[LOCKED]/[RESTART]/[GATED]/[MODIFIED]/[RO]/[OFF]/[ERROR]`, armed solid cream bar + `[press again]` (no blink), read-only bar ruling (R1), copy normalisation (no mod name), footer left note **omitted by design**, `style markers` receipt | 3,069,952, 18:04 | `native-menu-v5-markers.md` | landed, build green |
| V6 | P2 check | Static audit of V4/V5 (chrome, crumbs, markers, armed, copy, no mod name, receipts, artifact) | same | `native-menu-v6-check.md` | PASS static; D2 `[ERROR]` no producer |
| V7 | P3 | Input/open/rebuild clock writes + draw-only easing 140/120/90 ms, 140 ms bar slide, 120 ms page-in (4 px slide + alpha), 90 ms armed fill, SA-classic snap, `style motion` receipt; U-wave skin selector landed in the same binary | 3,132,416, 19:12:10 | `native-menu-v7-motion.md` | landed, build green |
| V8 | P3 | V-only `vi-night` fill, 24 dusk bands, 12-band bottom-right sunset wash (max alpha 40/255), 6-stop 2 px top keyline, `style backdrop` receipt | 3,188,736, 19:14:01 (concurrent redeploy 19:14:04) | `native-menu-v8-backdrop.md` | landed, build green |
| V9 | P3 check | Static audit of V7/V8 (clocks draw-read-only, easing, SA gating, backdrop order/math/wash/keyline, CFont/SEH, receipts) | same | `native-menu-v9-check.md` | PASS static with defects D1 (medium, `dbglog_first` slot collisions) + D2–D5 notes |
| V9-fix | P3 fix | D1 fixed via file-local one-shot guards (markers/motion/measure no longer use shared 64-slot table); D2 page-in slide clamp so Back row never clips; D5 wash assert `<= 40`; D3 documented accepted; D4 skipped | **3,193,344, 19:17:33** | `native-menu-v9-fix.md` | landed, build green; final artifact |
| V10 | P4 optional | v1.5 six pixel-grid pictograms / Latin custom display font | — | — | **DEFERRED by decision** (decision-gated; plan `:370-376,477`); Tier B list deferred; revisit only after first screenshots/user decision |
| V11 | P5 acceptance | Receipt-literal grep of ASI, runtime receipt checklist, 14-item screenshot checklist, SA/V toggle expectations, static-vs-runtime split, residuals | same | `native-menu-v11-acceptance.md` | PASS static/build; runtime UNVERIFIED |
| V12 | P5 closeout | This report + `docs/MASTER-TODO.md` / `docs/plans/next-lanes.md` fold | same | `native-menu-v12-closeout.md` | done |

Race/world context in the same deployed ASI: P0/P1/P2 lanes R01, R02, R02b, R03, R04, R06, R18, R28, W01–W08, W10 and checks W09/W11 are documented in `docs/reports/race-*.md` and `docs/reports/world-*.md` (see §6 and next-lanes state block); this closeout does not re-audit them. R04 built 3,188,736 B @19:14:04 (`race-R04-core-hooks.md:20`), R06 built 3,193,344 B @19:17:03 (`race-R06-checkpoints.md:83`); deployed 19:17:33 carries both plus V9-fix (receipt greps above).

## 3. V3 / V6 / V9 / V11 checks

- **V3 (P1):** PASS with 1 low visual defect (D1 Back-row bar clipped at canvas bottom) and risks R1–R4; D1 fixed in V4 (`native-menu-v4-chrome.md:9`), R1 ruled in V5, R2 closed in V4, R3 closed in V5, R4 runtime check folded into V11 receipts (`native-menu-v3-check.md:24-40`).
- **V6 (P2):** PASS static on chrome/crumb/marker/armed/copy/no-mod-name/receipts/artifact (`native-menu-v6-check.md:30-31,39-40`); D2 `[ERROR]` colour-mapped with no native producer (accepted).
- **V9 (P3):** PASS static with **D1 fixed** (V9-fix file-local guards for markers/motion/measure), **D2 fixed** (page-in slide clamp), **D5 fixed** (assert `<=40`), **D3 accepted** (stale-page `EnsurePageFresh → RebuildPage` may transitively write clocks on state repair, not per frame), **D4 skipped** (no rect/clock fallback receipt, no reduced-motion toggle; SA-classic is the only zero-motion path) (`native-menu-v9-check.md:39-45`; `native-menu-v9-fix.md:29-54`).
- **V11 (P5):** PASS static/build; runtime UNVERIFIED; residuals listed in V11 §5 (`native-menu-v11-acceptance.md:128-135`).

## 4. Frozen contracts held

Per V3/V6/V9/V11 audits (no V-lane edit): hook sites `0x57BA58` (draw), `0x576FE0` (process menu options), `0x573680` (switch to new screen) with `VerifySiteBytes` fail-closed install (`menu_native.cpp:100-103,6186-6226,6314-6339`); slot-4 backup/restore; 12-slot table/action ids and pagination 10/11; screen-27 row injection (row 7 `ADVANCED SETTINGS`, `kAdvRow=1`); 29 sections / 57 section pages / 361 rows / 316 keys static parse; `legacyFaithful` (forces `customSkinning=0`, `uiPreset="SA"` in memory); no writes to `m_BackgroundSprite`/`0xBA8298`/`m_aFrontEndSprites`; CFont snapshot/restore on every exit; SEH fences; no heap in V code; no clock writes in draw (except accepted D3 state-repair path); persistence and existing receipt formats unchanged (`native-menu-v11-acceptance.md:107-116`; `native-menu-v9-check.md:29-31,34-35`; `native-menu-v6-check.md:30-31`).

## 5. Rollback pointers

- Baseline archive: `docs/plans/gta6-look-menu-rearrangement-plan/baseline/` — `baseline-pre-v1.txt` (433 B), `menu-family-pre-v1-2026-12-25.tar.gz` (217,639 B), `skygfx.ini.pre-v1.bak` (7,977 B), all 2026-12-25 17:37 UTC (pre-V1 snapshot; captured at V1 start).
- Live-INI backups in game dir: `skygfx.ini.pre-partc.bak`, `skygfx.ini.bak_uilook_20261225` (7,977 B each, 17:51 UTC; `native-menu-v11-acceptance.md:23`); baseline copies are also inside the baseline archive above.
- Git: HEAD `24d911a297542d35f1b62325ebcc4aa92d1cc722`; `src/core/menu_native.cpp` and `docs/reports/` are untracked, so rollback of the V-wave code is by restoring `src/core/menu_native.cpp` from `menu-family-pre-v1-2026-12-25.tar.gz` (pre-V1) or reverting per-lane deltas from the V1–V9-fix reports. Worktree uncommitted (488 porcelain entries).
- Per-lane recipes in `native-menu-v1-style.md` … `native-menu-v9-fix.md` and `docs/reports/native-menu-execution-report.md` §11.

## 6. Residual gaps

1. **V10 (P4) deferred by decision** — no v1.5 rect icons or custom display font; v1 has zero per-row icons; Tier B items (rounded 9-slice pills, per-row 32×32 icon atlas, full custom UI font, gradient title fill, blurred live scene, interactive L1/R1 tabs) remain out of v1 (`native-menu-v11-acceptance.md:130`; plan `:370-376`).
2. **Footer left note omitted** — V5 deliberately omitted the optional selected-row footer note to avoid the Back at Y=430 and vanilla right helper; footer is divider + vanilla `DisplayHelperText` only. Row-options `Note`/`Reason` info rows still exist. Revisit after P2 per plan open decision #2 (`:156,186,454`; `native-menu-v11-acceptance.md:131`).
3. **Tooltip/footer polish** — helper/tooltip wording, `Forward+` hook glyph in non-drawn/shared strings, "instancing" Vegetation desc: pre-existing execution-report §9 items, not V-wave regressions (`native-menu-v11-acceptance.md:134-135`).
4. **Row counts** — A20 static parse gives 361 rows / 316 unique keys and GTA IV 22 rows / 3 pages vs 363/318 in plan/parity/A11; confirm at runtime via `NativeBridge_RowCount()` / Diagnostics (`native-menu-v11-acceptance.md:132`).
5. **V9 accepted notes** — D3 stale-page clock write accepted; D4 skipped (no rect/clock fallback receipt, no reduced-motion toggle); V6 D2 no `[ERROR]` producer; Back-row bar at Y=430 canvas-clamped to ~21 base px intentionally (`native-menu-v11-acceptance.md:133-134`).
6. **Docs drift** — execution report §5/§11 still names `SKYGFX PLUS`/`title_glyph=plus_fallback`; current source/ASI use `Graphics`/`GRAPHICS` and `title_glyph=none`. Use the V11/V12 reports for the P5 run (`native-menu-v11-acceptance.md:135`).
7. **Runtime race/world checks** — W09/W11 conditions stand: no post-build boot yet; game dir has no `asset_packs\`/`race\` and no race/world INI keys (default-off boot); detach release not wired (`world-W09-wave-check.md:13-15`; `world-W11-wave-check.md:13-15`).
8. **Remaining lanes after this wave** — R07 markers, R08 route line, R09 HUD, R10 modes/integration (needs byte-verified frame-tick hook in `race_hooks.cpp` and `RaceCheckpoints_Update` wiring plus removing the `RaceCheckpoints_LinkAnchor` pragma), R11 wave check (folded into W11 per plan `:375`; R06–R11 open), W12 HUD/UI polish tracker (folds V-wave + race/world state), W08 lister run awaiting user-supplied ISO/MCLA listing (ISO status NOT EVIDENCED; BYO local only; `world-W11-wave-check.md:42`), and the user runtime test (§7).

## 7. Next user test checklist pointer

- **V-wave runtime test:** `docs/reports/native-menu-v11-acceptance.md` §2 (receipt grep list + expected lines + no-flood + SA/V switch expectations) and §3 (14-item screenshot checklist); supporting script in `docs/reports/native-menu-execution-report.md` §5–§6.
- **Race/world default-off and enabled boot receipts:** `docs/reports/world-W11-wave-check.md` §4 (grep `^\[(World|Race|RaceWorldCfg)\]` in `skygfx_dbg.log`); copy `asset_packs/base` + `race_packs/base` into the game dir only for the enabled-path check (deploy decision `[OPEN]`).
- Prepare: close the game; clear/rename `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`; keep `customSkinning = 1`, `ui_preset = "V"` for the V pass; launch `gta_sa.exe` normally. No agent has run the game; all visual/behavioural verdicts are the user's.

---

Fix type: docs | Duration: 2026-12-25 19:19–19:21 UTC | Files: docs/reports/native-menu-v12-closeout.md
