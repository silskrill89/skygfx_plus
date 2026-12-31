# Docs dedupe / canonical index — reports + plans

Snapshot: **2026-12-26 00:24 UTC** · Project: `C:\Dev\shaisse_hub\skygfx_plus`
· Branch `expIV-work`, HEAD `24d911a`, large uncommitted worktree.
· Deployed `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,756,608 bytes, mtime 2026-12-26 00:05:10 UTC**
(stat by this lane; board currently quotes 00:02:30 UTC — same bytes, final reconcile pending U6/U8).
· Scope audited: **539 markdown docs** = `docs/reports/` 499 (496 top-level + 3 in subdirs) and
`docs/plans/` 40 (37 top-level + 3 in `native-menu-perfection-plan/`).
· Method: metadata for all 539; titles/first lines for ~180; body reads for ~45; live state
re-verified with source greps (see §7). **No docs/source/INI were deleted or edited except this file
(+ one crossref line in `docs/MASTER-TODO.md` §6).**

Legend used below (do NOT delete any file on this list; "SUPERSEDED" = status/claims are stale,
keep as history/evidence):

| Tag | Meaning |
|---|---|
| **CANONICAL** | read this first for the topic; newer docs point here |
| **EVIDENCE** | still-cited detail / exe decode / receipts; not superseded, but not the status doc |
| **SUPERSEDED** | older status/claim; newer doc owns the verdict — archive candidate |
| **DUPLICATE** | same content/round as a sibling (v1 vs v2, free-tier vs paid-tier, per-lane copies) |
| **SESSION** | one-off lane artifact (run triage, log dissect, Q-item); historical, keep for citations |

---

## 1. What to read first — new-owner reading order (12 docs max)

1. `docs/MASTER-TODO.md` — single index of open work; top header is the live state, older refresh blocks are dated history.
2. `docs/plans/next-lanes.md` — standing queue; **only the top `## State @ …` block is live**, everything below is dated history (111 numbered rows / 46 done / 65 open).
3. `docs/reports/master-findings-map.md` — defect classes A–O with root cause / fix / status (predates the 12-25 23:00–12-26 00:10 late wave).
4. `docs/reports/latest-fixes-verification.md` — receipt-pairing runbook; **build stamp frozen at 2,739,712 @ 23:37:32Z** (see §4).
5. `docs/reports/morning-probe-checklist.md` — **§7 (A1–A13)** is the newest next-run receipt table; §1–§6 are the Dec-24 06:55Z snapshot.
6. `docs/reports/overnight-run-report.md` — **§9** is the latest wave ledger (foliage, doglare, HeightFog, decal min-state, water art, R17/R19/R20, R27, state-core, main hardening).
7. `docs/reports/screenshot-issues-register.md` — every screenshot defect class A–? with owner/status (Dec 23; classes later closed by 6/9/10/11).
8. `docs/reports/foliage-chroma-speckle-fix.md` — latest materials/chroma fix + preset-14 `doglare` 0 (2026-12-26 00:01Z).
9. `docs/reports/heightfog-mosaic-fix.md` — canonical atmosphere fix (analytic HeightFog, `depth src=none`, `maxFog` 0.15).
10. `docs/reports/shadow-art-director-pass.md` — canonical latest class-B shadow verdict (`[DecalFix]`/`[DecalState]` three-layer desync).
11. `docs/reports/water-art-director-pass.md` — canonical latest water pass (`[Water] depthValid=1 src=prepass` caveat).
12. `docs/reports/native-menu-u6-u8.md` — latest menu/UI landing + parity references (`menu-parity-audit.md`, `native-menu-v12-closeout.md`).

---

## 2. Canonical-doc map per topic

### 2.1 Status / queue / verification runbooks

| Topic | Canonical | Superseded / duplicate (archive candidates) | Notes |
|---|---|---|---|
| Open work index | `docs/MASTER-TODO.md` | — | Append-only refresh blocks; old counts (99 rows, 22 leak audits) are dated, not current. |
| Standing queue | `docs/plans/next-lanes.md` | — | Top state block only. History blocks below are dated. |
| Latest-wave ledger | `docs/reports/overnight-run-report.md` (§9) | — | Q61 base (Dec 24) + §9 (Dec 26 00:12Z). |
| Findings by defect class | `docs/reports/master-findings-map.md` | — | Predates late wave; cross-check §9 of overnight report. |
| Receipt runbook | `docs/reports/latest-fixes-verification.md` | build-stamp header stale (see §4.4) | Pair table §1 still valid except HeightFog row + build bytes. |
| Next-run probe checklist | `docs/reports/morning-probe-checklist.md` (§7) | `docs/reports/next-run-probe-checklist.md` (**SUPERSEDED**, Dec 24 01:08, pre-Q-wave) | |
| Overnight queue ledger | `docs/plans/overnight-queue.md` | — | Append-only; tail has 12-26 00:10 summary. |
| Screenshot class register | `docs/reports/screenshot-issues-register.md` | `docs/reports/dec-survey-class-map.md` (EVIDENCE, histogram), `docs/reports/issue-ranking.md` (SUPERSEDED ranking, Dec 23), `docs/reports/last30min-batch.md` (SESSION) | |

### 2.2 Black-mass / shadow blobs (classes A/B/C/F)

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Class-B shadow decal blobs (latest) | `docs/reports/shadow-art-director-pass.md` (Dec 25 23:57) + `docs/reports/shadow-blob-fix.md` (Dec 25 23:14) | `docs/reports/class-b-shadow-blob-analysis.md` (EVIDENCE, Dec 24), `docs/reports/run-0608-shadow-analysis.md` (SESSION) | Three-layer state desync at decal entries; `[DecalFix]`/`[DecalState]`. |
| Stencil composite black silhouette (exe truth) | `docs/reports/shadow-black-analysis.md` (Dec 23) | `docs/reports/shad-A1-captures.md`..`shad-A4-depthstencil.md` (SESSION), `docs/reports/black-mass-consolidation.md` (**SUPERSEDED**, Dec 21 hypotheses), `docs/reports/black-mass-log-reconciliation.md` (**SUPERSEDED**, Dec 21 session), `docs/reports/black-mass-owner-map.md` (**SUPERSEDED** status; class→owner map still useful, one stale "absent" note — §4.7), `docs/reports/black-mass-light-projection.md` (EVIDENCE, light paths) | |
| Shadow subsystem consolidation (Dec 21) | `docs/reports/shadows-master.md` | `docs/reports/shadows-issues.md`, `shadows-consolidation-map.md`, `shadows-module-design.md`, `shadows-depth-boundary.md`, `shadow-contract-review.md`, `sun-shadow-design.md` — all **SUPERSEDED** for status (Dec 20-21 design snapshots) | |
| Shadow probes / runsheets (still valid procedure) | `docs/reports/shadow-receipts-runbook.md`, `shadow-contract-ab-runsheet.md`, `sunshadow-enable-runsheet.md` (EVIDENCE) | `docs/reports/shadow-bias-model.md`, `sun-shadow-basis.md`, `interior-shadows.md` (EVIDENCE) | Pre-fix receipt expectations in these need re-grep (line drift). |
| Free-tier shadow analysis | — | `docs/reports/free-shadow-composite-analysis.md` (**DUPLICATE**, folded into `shadow-black-analysis.md`/`class-b-*`) | |

### 2.3 Whiteout / washout / cutscene light

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Cutscene whiteout + light dirty flag | `docs/reports/cutscene-whiteout-lightfix.md` (Dec 25 23:33) + `docs/reports/cutscene-light-residuals.md` (Dec 26 00:01) | `docs/reports/whiteout-timeline.md`, `docs/reports/whiteout-2346-rootcause.md`, `docs/reports/whiteframe-analysis.md` (**SUPERSEDED** for status; evidence chain), `docs/reports/black-foliage-2346-log-analysis.md` (SESSION) | Fix landed, runtime UNVERIFIED. |
| Night-floor / interior washout | `docs/reports/interior-washout-fix.md` (Dec 25 23:09) | — | `[Tonemap] night floor SKIP` at `postfx_colourfilter_modern.cpp:506`. |
| Cutscene flicker (CJ/suitcase, vehicles) | `docs/reports/airport-cutscene-flicker.md`, `docs/reports/cutscene-vehicle-flicker-fix.md`, `docs/reports/ped-lighting-pipeline-audit.md` | `docs/reports/ped-interior-flicker-analysis.md`, `docs/reports/tenpenny-cutscene-audit.md` (SESSION/EVIDENCE) | |

### 2.4 Sparkle dots / chroma / foliage / tree-edge

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Foliage chroma + canopy speckle (latest) | `docs/reports/foliage-chroma-speckle-fix.md` (Dec 26 00:01) | `docs/reports/foliage-art-direction-mission.md` (EVIDENCE, earlier art brief), `docs/reports/free-tree-edge-speckle-analysis.md` + `-v2.md` (**DUPLICATE** free-tier rounds), `docs/reports/tree-edge-speckle-analysis.md` (EVIDENCE, Dec 24) | Fix: `TAC_FADED` restored in `texAlphaVerdict`, per-material `TreeAlphaBind` `psBind=1`, preset-14 `doglare` 0. |
| Corona-atlas sparkle (round 2) | `docs/reports/sparkle-dots-residual-fix.md` (Dec 25 14:13) | `docs/reports/sparkle-dots-iv-analysis.md`, `docs/reports/angel-sparkle-dots.md`, `docs/reports/free-sparkle-dots-iv-analysis.md` + `-v2.md` (**SUPERSEDED** status; media evidence) | |
| Night glow band / square outlines (class G2) | `docs/reports/night-glow-band-analysis.md` | — | `0x715EFB` cloud-bottom → `SP_Faded`. |
| Class-G chroma/splat walls | `docs/reports/class-g-chroma-noise-analysis.md` (EVIDENCE) + `docs/reports/class-g-splat-gate-code-proof.md` (code proof) | `docs/reports/pink-yellow-halo-analysis.md` (EVIDENCE), `docs/reports/blockgrid-bisect-runsheet.md`, `docs/reports/blockgrid-receipts.md`, `docs/reports/free-block-grid-analysis.md` (**SUPERSEDED** block-grid cluster) | Doglare 0 + soft-alpha fix also targets chroma family. |

### 2.5 Corona / point-light / 2D sprites

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Corona/point-light entry doc | `docs/reports/corona-master.md` | — | Has own revision warning: Dec-20 docs cite old line numbers. Status predates Dec-25 fixes. |
| Corona depth through walls (latest) | `docs/reports/corona-window-depth-fix.md`, `docs/reports/corona-draw-pointlight-fix.md`, `docs/reports/corona-depth-exe-evidence.md`, `docs/reports/cloud-sprite-depth-fix.md` (all Dec 25 19:49–20:28) | `docs/reports/corona-square-analysis.md`, `docs/reports/corona-cone-bisect-runsheet.md` (**SUPERSEDED** for status; bisect procedure still valid) | |
| Sprite flush / 2D light inventory | `docs/reports/sprite-windows-unified.md` (EVIDENCE), `docs/reports/2d-light-plane-inventory.md` (EVIDENCE) | `docs/reports/spriteflush-split-proof.md`, `docs/reports/sprite-flush-depth-fix.md` (SESSION) | Latest residual: `docs/reports/sprite-flush-residual.md` (Dec 25 23:58, CANONICAL residual status). |
| Flashing-lights non-sprite | `docs/reports/flashing-lights-postfx-analysis.md` (EVIDENCE) | — | Companion to corona depth fixes. |

### 2.6 Water

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Water art pass (latest) | `docs/reports/water-art-director-pass.md` (Dec 25 23:56) | — | `[Water] depthValid=1 src=prepass` caveat: quarter-res prepass alias = PBR meshes only (partial coverage). |
| Water high-altitude / fog | `docs/reports/water-high-altitude-fix.md` | — | Preceded art pass. |
| Water constant cache fix | `docs/reports/water-const-reuse-fix.md` | — | Follow-up to `leak-audit-water.md`. |
| Water reference recipe (Sep 30) | `docs/plans/water-refs.md` | — | SESSION/historical recipe for IV/V pipe variants. |

### 2.7 Vehicles (reflections, IV black body, trim, crash, motion blur)

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Vehicle reflections / glass / lighting (latest) | `docs/reports/vehicle-reflections-polish.md`, `docs/reports/vehicle-lighting-consistency.md`, `docs/reports/vehicle-reflections-iv-fix.md` | — | `[VehRefl]`, `[VehGlassRefl]`, `[VehAmbient]`, `[VehSun]`; `case CAR_GTAIV` → EnvPBR. |
| IV vehicle black body | `docs/reports/iv-vehicle-black-body-analysis.md` | `docs/reports/free-iv-vehicle-black-body-analysis.md` + `-v2.md`, `docs/reports/angel-iv-vehicle-black-body.md`, `-verify.md`, `-deep2.md` (**DUPLICATE / SUPERSEDED** verification rounds) | |
| Cop/taxi cyan trim | `docs/reports/cop-cyan-trim-analysis.md` + `docs/reports/cop-cyan-trim-residual.md` | `docs/reports/cop-vs-taxi.md` (EVIDENCE), `docs/reports/free-lspd-cyan-trim-analysis.md` + `-v2.md`, `docs/reports/free-cop-cyan-trim-analysis.md`, `docs/reports/angel-cop-trim-verify.md` (**DUPLICATE**) | |
| Magenta wall | `docs/reports/magenta-wall-iv-analysis.md` + `docs/reports/magenta-wall-residual.md` | `docs/reports/free-magenta-wall-iv-analysis.md` + `-v2.md`, `docs/reports/angel-magenta-wall-verify.md` (**DUPLICATE**) | |
| IV building black | `docs/reports/iv-building-black-analysis.md` | `docs/reports/angel-iv-building-black.md` (**DUPLICATE** verification) | |
| IV vehicle crash (silent vanish) | `docs/reports/iv-vehicle-crash-analysis.md` | `docs/reports/iv-dump-forensics.md`, `docs/reports/iv-run-log-analysis.md`, `docs/reports/veh-av-dump-parse.md`, `docs/reports/veh-av-renewed-rootcause.md` (EVIDENCE), `docs/reports/angel-iv-grade-verify-deep.md` (DUPLICATE verify) | |
| IV preset umbrella | `docs/reports/iv-preset-defect-map.md` | `docs/reports/free-iv-preset-defect-map.md` + `-v2.md`, `docs/reports/free-angel-defect-map.md` (**SUPERSEDED** maps) | |
| Motion blur | `docs/reports/motion-blur-threshold-analysis.md` | `docs/reports/free-motion-blur-threshold-analysis.md` + `-v2.md`, `docs/reports/free-motion-blur-remaining-analysis.md`, `docs/reports/angel-motion-blur-verify.md` (**DUPLICATE**) | |
| Vehicle subsystem recon | `docs/reports/free-vehicle-specular-analysis.md`, `docs/reports/veh-av-renewed-rootcause.md` (EVIDENCE) | — | |
| Baseline parity (Dec 23) | `docs/reports/baseline-parity-{building,ped,postfx,vehicle,windows}.md` | — | EVIDENCE baseline snapshot, pre-campaign fixes. |

### 2.8 Peds / ragdoll / ambient

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Ped lighting / cutscene ambient (latest) | `docs/reports/ped-lighting-pipeline-audit.md` (Dec 25 23:10) + `docs/reports/cutscene-light-residuals.md` | `docs/reports/free-ped-ambient-analysis.md`, `docs/reports/ped-interior-flicker-analysis.md` (EVIDENCE) | |
| Ped gray/white mannequins (IV) | `docs/reports/ped-gray-iv-analysis.md` (Dec 24 10:07) | `docs/reports/free-ped-gray-iv-analysis.md` (**DUPLICATE**), `docs/reports/angel-ped-gray-verify.md` (**DUPLICATE** verify), `docs/reports/free-ped-white-analysis.md` (EVIDENCE) | |
| Ped-white campaign (Dec 21) | `docs/reports/pedwhite-master.md` | `docs/reports/pedwhite-A-captures.md`, `-B-machinery.md`, `-C-invariant.md` (**DUPLICATE**, consolidated into master) | **SUPERSEDED** for status by ped-gray-iv-analysis + ped-lighting-pipeline-audit. |
| Ragdoll/Bullet removal | `docs/reports/ped-ragdoll-bullet-removal.md` | `docs/plans/2026-07-30-ragdoll-restoration.md` (**SUPERSEDED** — opposite intent, see §4.5) | |
| Character verification (Dec 21) | — | `docs/reports/verify-chars.md`, `docs/reports/verify-extras.md` (**SUPERSEDED**, files deleted — §4.6) | |

### 2.9 IV mode / preset identity

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| IV rework (executed) | `docs/reports/iv-mode-rework-plan.md` | `docs/plans/iv-mode-modular.md` (already self-marked **SUPERSEDED** 2026-12-24), `docs/reports/iv-mode-audit.md`, `docs/reports/iv-settings-audit.md` (**SUPERSEDED** pre-rework) | |
| IV rework landing audit | `docs/reports/iv-rework-audit.md` | — | |
| Default preset (Maximum) | `docs/reports/default-maxed-preset.md` (**EVIDENCE**; row-14 values drift-fixed 2026-12-26 — `vcsTrails=0`, `doglare=0`, `neoWaterDrops=0` in-file) + `docs/reports/max-preset-overbright-audit.md` (EVIDENCE; pre-fix state, now banner-marked) | — | Current row 14: `vcsTrails=0`, `doglare=0`. |
| INI defaults audit | `docs/reports/ini-key-audit.md` (Q11), `docs/reports/ini-audit-master.md`, `docs/reports/ini-hardening.md` | `docs/reports/ini-audit-1.md`..`ini-audit-4.md` (folded into master), `docs/reports/q04-ini-doc-citations.md` (SESSION) | |

### 2.10 Menus / UI look / radar

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Menu parity (latest) | `docs/reports/menu-parity-audit.md` (count stale — §4.9) | `docs/reports/native-menu-feature-parity.md`, `native-menu-page-map.md`, `native-menu-history-map.md`, `native-menu-vanilla-conventions.md` (EVIDENCE) | |
| Native menu execution (Part C) | `docs/reports/native-menu-execution-report.md` (title stale — §4.10) | `docs/reports/native-menu-a1-core.md`..`a19-wave3.md`, `native-menu-stage1-impl.md`, `stage2-impl.md`, `stage2b.md`, `native-menu-adv-crash-fix.md`, `native-menu-art-direction.md`, `native-menu-debrand.md`, `native-menu-polish.md` (SESSION lane artifacts), `docs/plans/native-menu-perfection-plan.md` + `docs/plans/native-menu-perfection-plan/part-{a,b,c}-*.md` (**SUPERSEDED** by execution report) | |
| V-wave restyle (GTA VI look) | `docs/reports/native-menu-v12-closeout.md` + `native-menu-v11-acceptance.md` | `docs/reports/native-menu-v1-style.md`, `v2-rows`, `v3-check`, `v4-chrome`, `v5-markers`, `v6-check`, `v7-motion`, `v8-backdrop`, `v9-check`, `v9-fix` (**SESSION** per-lane; V11/V12 own status) | Authority: `docs/reports/gta6-menu-visual-research.md`; plan `docs/plans/gta6-look-menu-rearrangement-plan.md`. |
| U-wave latest (U6/U8) | `docs/reports/native-menu-u6-u8.md` (Dec 26 00:04) | `docs/reports/ui-look-u1-radar-byteverify.md`, `ui-look-u3-row.md`, `ui-look-u4-imgui.md`, `ui-look-u4b-imgui-rowgate.md`, `ui-look-u5-native-skin.md`, `ui-look-u7-radar.md`, `ui-skin-ini-keys.md` (SESSION lane artifacts), `docs/plans/ui-look-preset-plan.md` (**SUPERSEDED** status; §47 says V6–V12 pending) | |
| Radar square map | `docs/reports/radar-map-fix.md` (Dec 25 23:28) | `docs/reports/ui-look-u1-radar-byteverify.md`, `ui-look-u7-radar.md`, `docs/reports/menu-R23-race-world-section.md` (EVIDENCE), `docs/reports/gta5-pause-menu-radar-research.md` (research) | |
| ImGui alignment | `docs/reports/imgui-menu-gta6-align.md` | `docs/reports/menu-benchmark-research.md`, `docs/reports/menu-simplify-M1-nav.md`, `menu-simplify-M2-native.md`, `docs/reports/menu-active-addr-fix.md` (SESSION/EVIDENCE) | |
| Menu design / research | `docs/reports/native-settings-menu-plan.md` (design) | `docs/reports/settings-qol-parity-gaps.md`, `docs/reports/p1-gta5-settings-inventory.md` (EVIDENCE) | |
| Old menu plans | — | `docs/plans/effects-menu-overhaul.md` (self-marked **SUPERSEDED** by `docs/plans/imgui-full-recovery.md`), `docs/plans/gta5-mode-program.md` (PLANNING), `docs/plans/game-mode-dll-architecture.md` (design) | |

### 2.11 Race R* / World W* / MCLA / sa_expansion

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Program plan | `docs/plans/mcla-sa-definitive-edition-plan.md` | — | §9/§10/§12 own lane rows. |
| Race lanes | `docs/reports/race-R01..R28*.md` (21 docs) — each lane is canonical for its own module | `docs/reports/race-R17-progress.md` + `race-R20-gate.md` **SUPERSEDED** for wiring status by `docs/reports/race-R17-R20-wiring.md` (Dec 25 23:57); `race-R11-wave-check.md` overlaps `world-W11-wave-check.md` | R07/R08/R09/R10/R11/R12 docs exist; wiring state per next-lanes top block. |
| World lanes | `docs/reports/world-W01..W13*.md` (14 docs: two W13 — `world-W13-asset-legal.md` + `world-W13-texture-tool.md`) | — | W12 = polish tracker; W09/W11 wave checks PASS with conditions. |
| MCLA tooling | `docs/reports/mcla-R27-remap.md` (latest), `mcla-race-route-conversion.md`, `mcla-race-mission-formats.md`, `mcla-drive-assets-inventory.md`, `mcla-iso-compat.md` | — | R27 blockers: `class_mask_empty=103`, no district placement, 64 caps, axis sign. |
| Scaffold analyses | `docs/reports/larecomp-scaffold-analysis.md`, `rusty-mcla-scaffold-analysis.md`, `takedown-scaffold-analysis.md` (EVIDENCE) | — | |
| sa_expansion ABI | `docs/reports/sa-expansion-X0-abi.md` + `docs/plans/sa-expansion-asi-plan.md` | — | X1+ pending. |
| Local parts / community | `docs/reports/local-parts-inventory.md`, `docs/plans/community-scaffold-2026-12-25.md` (EVIDENCE) | — | |

### 2.12 Leak audits / hardening / state sync

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Leak-audit suite | `docs/reports/leak-audit-*.md` — **24 docs** (each canonical for its subsystem; newest `leak-audit-state-core.md` Dec 25 23:58) | `docs/reports/free-leak-audit-coverage-map.md`, `docs/reports/free-leak-audit-coverage-map-v2.md` (**DUPLICATE** maps) | |
| Coverage map | `docs/reports/leak-audit-coverage-map.md` (counts stale — §4.8) | — | 107/151 cpp = 70.9% as of Dec 24; now 24 leak + 4 hardening. |
| Hardening reports | `docs/reports/hardening-{building-group,particles-gpu,postfx-fx-passes,main-cpp}.md` (4 docs; `main-cpp` newest Dec 25 23:59) | — | |
| Hardening gap map | `docs/reports/free-angel-hardening-map.md`, `docs/reports/angel-hardening-gap.md` | — | SUPERSEDED by later wave (state-core, main-cpp). |
| State core | `docs/reports/leak-audit-state-core.md` (latest), `docs/reports/rw-deferred-state.md`, `docs/reports/state-sync-extended-audit.md`, `docs/reports/statecontract-bias-columns-design.md`, `docs/reports/zstate-audit.md`, `docs/reports/leak-audit-pipelinestate.md` | `docs/reports/rw36-state-defer-analysis.md` (**SUPERSEDED** by `rw-deferred-state.md`), `docs/reports/shadow-contract-review.md` (SUPERSEDED design) | |
| Task selection | — | `docs/reports/next-task-selection.md`, `docs/reports/free-next-task-selection-v2.md` (**SUPERSEDED**, Dec 24), `docs/reports/free-angel-queue-status.md`, `docs/reports/resource-routing-map.md` (EVIDENCE) | |
| VF verification (Dec 21) | — | `docs/reports/verify-building.md`, `verify-chars.md`, `verify-env-mirror.md`, `verify-extras.md`, `verify-postfx.md`, `verify-sprites.md`, `verify-state-core.md`, `verify-vegetation.md`, `verify-vehicle.md` (**SUPERSEDED** historical verification of the Dec 21 tree) | |

### 2.13 Log flood / performance / INI

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Log flood (latest) | `docs/reports/log-flood-residual-pass.md` (Dec 25 23:58) | `docs/reports/log-flood-residual-analysis.md`, `docs/reports/free-log-flood-residual-analysis.md` + `-v2.md` (**SUPERSEDED** analyses), `docs/reports/logdiss-01-live.md`..`logdiss-10-deaths.md` (SESSION, Dec 21) | |
| FPS / perf | `docs/reports/fps-causes.md`, `docs/reports/perf-ranking.md`, `docs/reports/memory-budget.md` (EVIDENCE) | — | |
| INI | `docs/reports/ini-key-audit.md`, `ini-audit-master.md`, `ini-hardening.md` | `ini-audit-1..4.md` (folded), `q04-ini-doc-citations.md` | |

### 2.14 Crash / hang / launch / exit / save-load

| Topic | Canonical | Superseded / duplicate | Notes |
|---|---|---|---|
| Crash timeline | `docs/reports/crash-master-timeline.md` | `crash-dump-signatures.md`, `crash-location-history.md`, `crash-window-logs.md` (folded into master) | |
| Launch failure | `docs/reports/launch-failure-master.md` | — | Dec 23 consolidation. |
| Hangs | `docs/reports/hang-2026-12-24-060829.md`, `hang-d4-d1-triage.md`, `hang-dump-forensics.md` | — | Watchdog suppression Q17/Q18. |
| Run triage | `docs/reports/run-0608-triage.md`, `run-1636-triage.md` | — | SESSION. |
| Silent-vanish A/B | `docs/reports/silent-vanish-ab-protocol.md`, `vanish-ab-matrix.md`, `veh-av-renewed-rootcause.md` | — | |
| Shutdown / exit crashes | `docs/reports/shutdown-av-7f36c2.md`, `exit-crash-810cb2.md` (Dec 25 20:09), `save-load-crash-renewed-fx.md` (Dec 26 00:18) | — | `wer-localdumps.md` = tooling. |
| Old crash plans | `docs/plans/crash-recon-2026-12-20.md`, `docs/plans/2026-11-09-crash-forensics.md` | — | SESSION. |
| Dump/state forensics | `docs/reports/wer-localdumps.md`, `docs/reports/window-struct-fields.md`, `docs/reports/regression-comparison.md` (EVIDENCE) | — | |

### 2.15 Research / reference batches (Dec 20–22) — archive-family map

These are snapshot research corpora, not status docs. Keep; do not read first. Each family's
inventory/idea-pass is the entry when a citation is needed.

| Family | Files | Entry / notes |
|---|---|---|
| CryEngine | `cryengine-*.md` (14) | `cryengine-source-inventory.md` + per-topic notes; `upgrade-ladder.md` plan consumes them. |
| Atom (O3DE) | `atom-01..11-*.md` (10) | `atom-01-inventory.md`, `atom-10-idea-pass.md`; `bulk-forwardplus-idea-pass.md` overlaps. |
| RAGE | `rage-*.md` (15: `rage-source-*`, `rage-*-model`, `rage-megashader-helpers`, `rage-parity-matrix`) | `rage-parity-matrix.md` entry. |
| ReVC / LibertyRecomp | `revc-01..10-*.md` (10), `larecomp-scaffold-analysis.md`, `docs/plans/2026-09-10-libertyrecomp-postfx-port.md` | `revc-10-plan.md` = merged plan. |
| OpenEmber | `oe-*.md` (11) | `oe-inventory.md` / `oe-integration-plan.md`. |
| Vegetation | `veg-C*`, `veg-O*`, `veg-V*` (18), `vegetation-parity-matrix.md`, `veg-implementation-brief.md` | `vegetation-parity-matrix.md` entry; `docs/reports/verify-vegetation.md` older verify. |
| FusionFix / IV asm | `fusionfix-*.md` (5) | `fusionfix-enable-plan.md` entry. |
| Deep audit | `deep-audit-*.md` (10) | `deep-audit-master-plan.md` (skeleton; DA reports exist). |
| Blue splotch | `blue-A-captures.md`, `blue-B-code.md` | SESSION capture batch. |
| Ped white | `pedwhite-*.md` (4) | Use `pedwhite-master.md`. |
| Shad captures | `shad-A1..A4` | Use `shadows-master.md`/`shadow-black-analysis.md`. |
| Screen corpora | `dec-survey-class-map.md`, `last30min-batch.md`, `issue-ranking.md` | Use `screenshot-issues-register.md`. |
| Inventories/unification | `2d-light-plane-inventory.md`, `dead-source-inventory.md`, `local-parts-inventory.md`, `variant-inventory.md`, `material-classification-unified.md`, `building-variants-unified.md`, `sprite-windows-unified.md`, `window-struct-fields.md`, `interop-contracts.md`, `resource-routing-map.md` | EVIDENCE. |
| Quality/perf specs | `quality-tiers.md`, `memory-budget.md`, `perf-ranking.md`, `fps-causes.md` | EVIDENCE. |
| Q-item reports | `q02-preset-columns.md`, `q03-vanilla-preset-columns.md`, `q04-ini-doc-citations.md`, `q29-shader-bounds-proof.md`, `q30-building-pbr-guard.md`, `q34-shadows-cleanup.md`, `q43-eded-wind.md`, `q45-imgui-recreate.md`, `q57-skygfx-cleanup.md`, `q59-cso-collision.md` | SESSION (overnight queue Q-items; status folded in overnight-run-report). |
| Parity/parity gaps | `rockstar-logic-diffs.md`, `rockstar-parity-gap-scorecard.md`, `settings-qol-parity-gaps.md`, `p1-gta5-settings-inventory.md` | EVIDENCE. |
| Lineage/backport | `dead-source-inventory.md`, `docs/reports/veh-av-*`, `docs/plans/merge-matrix-*.md`, `docs/plans/feature-backport-program.md`, `docs/plans/imgui-full-recovery.md` | EVIDENCE/plans. |

### 2.16 Plans (docs/plans) — status & overlap

| Plan | Status | Overlaps / superseded by |
|---|---|---|
| `next-lanes.md` | CANONICAL live queue (top block) | — |
| `overnight-queue.md` | CANONICAL overnight ledger (historical Q01–Q66 + tail summary) | — |
| `mcla-sa-definitive-edition-plan.md` | CANONICAL race/world program | race/world reports |
| `native-menu-perfection-plan.md` + `native-menu-perfection-plan/part-{a,b,c}-*.md` | Executed (A1–A20) | **SUPERSEDED** by `native-menu-execution-report.md`; part-c assembly duplicates the top-level master file |
| `gta6-look-menu-rearrangement-plan.md` | Executed through V12 (static/build); V10 deferred | closeout `native-menu-v12-closeout.md` |
| `ui-look-preset-plan.md` | U0–U8 landed; D4 input-binding open (§423) | `native-menu-u6-u8.md`, `ui-look-u*.md`; status block §47 stale |
| `sa-expansion-asi-plan.md`, `game-mode-dll-architecture.md`, `community-scaffold-2026-12-25.md`, `remaster-movement-mantra.md`, `rockstar-parity-master-prompt.md` | Charter/design, no/partial code | overlap each other + `upgrade-ladder.md` + `mcla-sa-definitive-edition-plan.md`; treat as charters |
| `gta5-mode-program.md`, `dx9-connector-scaffold.md` (report), `upgrade-ladder.md` | Planning | — |
| `code-split-map.md`, `merge-matrix-{src,shaders-resources,build-tools}.md`, `feature-backport-program.md`, `imgui-full-recovery.md` | Executed/historical program | report counterparts |
| `30-lane-fix-program.md`, `visual-corruption-20-lane.md`, `reflections-glass-30-lane.md`, `backlog-100.md`, `swarm-deploy-2026-10-01.md` | Historical programs (Dec 19–20 / Oct) | superseded by board; `backlog-100.md` mostly DONE |
| `radiosity-rollout.md` | Spec; overlaps `docs/reports/radiosity-port-{plan,map}.md`, `rage-radiosity.md` | `max-preset-overbright-audit.md` (vcsTrails=0 changes active path) |
| `m1-discriminator-runsheet.md` | SESSION runsheet (Dec 23, pre-fix) | `black-mass-*` |
| `vehicle-parity-deltas.md` | SESSION (Dec 20) | — |
| `effects-menu-overhaul.md` | **SUPERSEDED** (self-marked) by `imgui-full-recovery.md` | — |
| `iv-mode-modular.md` | **SUPERSEDED** (self-marked 2026-12-24) by `docs/reports/iv-mode-rework-plan.md` | — |
| `2026-07-30-ragdoll-restoration.md` | **SUPERSEDED** by ragdoll removal (see §4.5) | — |
| `2026-08-01-remaining-roadmap.md`, `2026-09-10-libertyrecomp-postfx-port.md`, `2026-11-09-crash-forensics.md`, `crash-recon-2026-12-20.md`, `swarm-deploy-2026-10-01.md` | Historical (pre-campaign) | archive candidates |
| `water-refs.md`, `sm30-optimization-rules.md` (+ `dx9-sm30-limits.md` full research) | Reference | keep |

---

## 3. Overlap clusters (counts + canonical pick)

| Cluster | Files | Canonical | Cleanup note |
|---|---|---|---|
| black-mass-* | 4 (`consolidation`, `light-projection`, `log-reconciliation`, `owner-map`) | `shadow-black-analysis.md` → `class-b-shadow-blob-analysis.md` → `shadow-art-director-pass.md` | All 4 black-mass-* are **SUPERSEDED** for status (Dec 21-23); keep as evidence, archive candidate. |
| corona-* | 6 + `2d-light-plane-inventory`, `sprite-windows-unified`, `spriteflush-split-proof`, `sprite-flush-*`, `cloud-sprite-depth-fix`, `flashing-lights-postfx-analysis` | `corona-master.md` (entry) + 4 Dec-25 fix docs | `corona-square-analysis`/`corona-cone-bisect-runsheet` pre-fix. |
| tree-edge / foliage / sparkle / chroma | `tree-edge-speckle-analysis`, `free-tree-edge-*` (3), `foliage-art-direction-mission`, `foliage-chroma-speckle-fix`, `sparkle-dots-iv-analysis`, `sparkle-dots-residual-fix`, `angel-sparkle-dots`, `free-sparkle-dots-iv-analysis{,-v2}`, `pink-yellow-halo-analysis`, `night-glow-band-analysis`, `class-g-chroma-noise-analysis`, `class-g-splat-gate-code-proof`, `free-block-grid-analysis`, `blockgrid-*` (2) | `foliage-chroma-speckle-fix.md` (Dec 26) + `sparkle-dots-residual-fix.md` (Dec 25) + `night-glow-band-analysis.md` | 16 docs → 3 canonical; free v1/v2 duplicates. |
| whiteout / washout / cutscene light | `whiteout-timeline`, `whiteout-2346-rootcause`, `whiteframe-analysis`, `cutscene-whiteout-lightfix`, `interior-washout-fix`, `cutscene-light-residuals`, `airport-cutscene-flicker`, `cutscene-vehicle-flicker-fix`, `ped-lighting-pipeline-audit`, `ped-interior-flicker-analysis`, `tenpenny-cutscene-audit`, `black-foliage-2346-log-analysis`, `flashing-lights-postfx-analysis` | `cutscene-whiteout-lightfix.md`, `interior-washout-fix.md`, `cutscene-light-residuals.md` | First 3 = evidence chain; rest split cutscene vs postfx. |
| leak-audit-* + hardening-* + coverage maps | 24 leak-audit + 4 hardening + 3 coverage maps (`leak-audit-coverage-map`, `free-leak-audit-coverage-map{,-v2}`) + `free-angel-hardening-map`, `angel-hardening-gap` | `leak-audit-coverage-map.md` (update counts) + per-subsystem `leak-audit-*.md` | 5 docs are duplicate maps; counts stale. |
| native-menu-* / menu-* / ui-look-* | 44 native-menu + 7 ui-look/u-skin + 15 menu-*/gta*-menu-research + 6 plans (`native-menu-perfection-plan*`, `gta6-look-menu-rearrangement-plan`, `ui-look-preset-plan`, `native-settings-menu-plan`, `effects-menu-overhaul`) | `native-menu-execution-report.md` (A-wave), `native-menu-v12-closeout.md` (V-wave), `native-menu-u6-u8.md` (U6/U8), `menu-parity-audit.md` | Per-lane a*/v*/u* are evidence; plan copies in `native-menu-perfection-plan/part-*` duplicate the master file. |
| race R* / world W* / MCLA | 21 race + 14 world + 5 mcla + 1 X0 + plan + scaffold analyses (3) | lane reports + `race-R17-R20-wiring.md`; plan `mcla-sa-definitive-edition-plan.md` | R17/R20 status folded into wiring report; R11/W11 checks overlap. |
| UI-look docs | `ui-look-u1/u3/u4/u4b/u5/u7`, `ui-skin-ini-keys`, `radar-map-fix`, `imgui-menu-gta6-align`, `menu-parity-audit` | `ui-look-preset-plan.md` + `native-menu-u6-u8.md` | u-docs are per-lane sessions. |
| Overnight / probe / run docs | `overnight-run-report`, `morning-probe-checklist`, `next-run-probe-checklist`, `overnight-queue`, `last30min-batch`, `logdiss-01..10` (10), `run-0608-triage`, `run-1636-triage`, `hang-*` (3), `crash-*` (4), `launch-failure-master`, `iv-dump-forensics`, `iv-run-log-analysis`, `ivrun*` | `overnight-run-report.md` §9 + `morning-probe-checklist.md` §7 + `latest-fixes-verification.md` | `next-run-probe-checklist` superseded. |
| IV preset defect / free / angel swarm | `iv-preset-defect-map`, `free-iv-preset-defect-map{,-v2}`, `iv-vehicle-black-body-analysis`, `free-iv-vehicle-black-body{,-v2}`, `angel-iv-vehicle-black-body{,-verify,-deep2}`, `iv-building-black-analysis`, `angel-iv-building-black`, `iv-vehicle-crash-analysis`, `iv-mode-*` (3), `iv-rework-audit`, `iv-settings-audit`, `iv-dump-forensics`, `iv-run-log-analysis`, `angel-iv-grade-verify-deep`, `free-angel-*` (3), `angel-*verify*` (12) | `iv-preset-defect-map.md` umbrella + per-topic canonical in §2.7/2.9 | free-*/angel-* = Dec 24-25 duplicate rounds. |
| Shadows subsystem | 12 `shadow*`/`shadows-*` + 2 `sun-shadow-*` + `sunshadow-enable-runsheet` + `interior-shadows` + `shad-A1..A4` + `run-0608-shadow-analysis` + `class-b-shadow-blob-analysis` + `free-shadow-composite-analysis` + `q34-shadows-cleanup` + `shadow-art-director-pass` | `shadow-art-director-pass.md` (latest status) + `shadows-master.md` (subsystem) + `shadow-black-analysis.md` (exe truth) | 6 of the 12 shadow* are Dec-20-21 design snapshots (superseded). |
| Water | `water-art-director-pass`, `water-high-altitude-fix`, `water-const-reuse-fix`, `leak-audit-water`, `water-refs.md` plan | `water-art-director-pass.md` | — |
| Log flood | `log-flood-residual-analysis`, `free-log-flood-residual-analysis{,-v2}`, `log-flood-residual-pass`, `logdiss-*` (10), `fps-causes` | `log-flood-residual-pass.md` | 3 analysis docs superseded by pass. |
| Ped white/gray | `pedwhite-master`, `pedwhite-A/B/C`, `ped-gray-iv-analysis`, `free-ped-gray-iv-analysis`, `free-ped-white-analysis`, `free-ped-ambient-analysis`, `angel-ped-gray-verify`, `ped-lighting-pipeline-audit`, `ped-interior-flicker-analysis`, `cutscene-light-residuals` | `ped-lighting-pipeline-audit.md` + `ped-gray-iv-analysis.md` + `cutscene-light-residuals.md` | 6 superseded/duplicate. |
| Old research corpora | `atom-*` (10), `cryengine-*` (14), `rage-*` (15), `revc-*` (10), `oe-*` (11), `veg-*` (21), `shad-*` (4), `blue-*` (2), `fusionfix-*` (5), `deep-audit-*` (10), `baseline-parity-*` (5), `verify-*` (9), `ini-audit-*` (7) | family entry tables in §2.15 / §2.13 | Reference only; archive families as-is. |
| Old plans | `30-lane-fix-program`, `visual-corruption-20-lane`, `reflections-glass-30-lane`, `swarm-deploy-2026-10-01`, `backlog-100`, `merge-matrix-*` (3), `2026-07-30-ragdoll-restoration`, `2026-08-01-remaining-roadmap`, `2026-09-10-libertyrecomp-postfx-port`, `2026-11-09-crash-forensics`, `crash-recon-2026-12-20`, `m1-discriminator-runsheet`, `vehicle-parity-deltas`, `radiosity-rollout`, `water-refs`, `effects-menu-overhaul`, `iv-mode-modular` | `next-lanes.md` + `overnight-queue.md` + current program plans (§2.16) | 8 explicit SUPERSEDED/historical. |

---

## 4. Stale / false claim highlights (doc says X, tree/build says Y)

| # | Doc / claim | Current truth (2026-12-26 00:24 UTC) | Evidence | Action suggestion |
|---|---|---|---|---|
| 1 | `docs/reports/default-maxed-preset.md`: row 14 `vcsTrails=1`, `doglare=1`; build 2,733,056 B | Row 14 has **`vcsTrails=0`**, **`doglare=0`**; bp=PBR vp=CAR_MODERN cf=Modern grade=1; deployed ASI **2,756,608 B @ 00:05:10Z** | `src/core/presets_table.cpp:98-130` (vcsTrails `:106`, doglare 0 comment), `max-preset-overbright-audit.md` §1, `foliage-chroma-speckle-fix.md` §0.2 | **DONE 2026-12-26** — inline drift-fix notes at `:19`/`:23` instead of a banner; history not rewritten |
| 2 | `docs/reports/max-preset-overbright-audit.md`: "vcsTrails=1 ACTIVE every frame", build 2,735,616 | Fixed by row-14 `vcsTrails` 1→0; PS radiosity path now active; no post-fix run recorded | `presets_table.cpp:106-117`, `overnight-run-report.md` §9.2 | **DONE 2026-12-26** — PRE-FIX evidence banner added to the audit header |
| 3 | `docs/reports/distance-fog-implementation.md`: `kFogMax=0.35`, depth-prepass path, "bails if `g_ssaoDepthTex` NULL", `[HeightFog] depth src=prepass` | **Analytic ray/horizon fog, depth-independent**: `[HeightFog] depth src=none`, `kFogMax=0.15f`, `maxFog=0.15`; interior skip; superseded by `heightfog-mosaic-fix.md` | `src/render/postfx_atmos.cpp:67,107,153,197`; `shaders/ps/HeightFog.hlsl:25,83,94` | Mark **SUPERSEDED** header |
| 4 | `docs/reports/latest-fixes-verification.md`: header frozen at 2,739,712 B @ 23:37:32Z; §1 row expects `[HeightFog] depth src=prepass` | Deployed 2,756,608 B @ **00:05:10Z** (stat 00:20Z); `[HeightFog] depth src=none` on current build; A1-A13 table is `morning-probe-checklist.md` §7 | board/top state + `postfx_atmos.cpp:67`; `morning-probe-checklist.md` §7 | Re-date header pointer to morning §7 (or fold-in) |
| 5 | `docs/plans/2026-07-30-ragdoll-restoration.md`: plan to restore ragdoll physics | **Ragdoll + Bullet removed 2026-12-25**: `src/entities/ragdoll.*`, `src/extras/ragdoll_death.*`, `src/extras/dismember.*` deleted; **0** `ragdoll`/`bullet` hits in `src/` and `build/skygfx.vcxproj`; `third_party/bullet/` kept on disk only | `docs/reports/ped-ragdoll-bullet-removal.md`; greps in §7 | Mark **SUPERSEDED** (opposite directive) |
| 6 | `docs/reports/verify-extras.md` (and `deep-audit-extras-rw.md`, `leak-audit-extras-entities.md`, `dead-source-inventory.md`, `memory-budget.md`, `ini-key-audit.md` etc.) cover `dismember.cpp`, `ragdoll_death.cpp`, `entities/ragdoll.cpp` | Those files are deleted; any `ragdollEnable` row/key reference is historical | file absent (`ls` fails); `src/` grep 0 | Add global note in index (this file); no per-file patching |
| 7 | `docs/reports/black-mass-owner-map.md`: "`light-cone-black-analysis.md` is not present… `black-mass-light-projection.md` is also absent" | Both files exist: `docs/reports/light-cone-black-analysis.md` (36 KB, 12-23 19:27), `docs/reports/black-mass-light-projection.md` (65 KB, 12-23 19:23) | `ls docs/reports` | Stale by 1 minute (map is 19:26) — note only |
| 8 | `docs/reports/leak-audit-coverage-map.md` (+ free v1/v2, `next-task-selection.md`, `free-next-task-selection-v2.md`): 22 `leak-audit-*` + 3 `hardening-*` = 25/26 reports; 107/151 cpp (70.9%) | On disk **24 `leak-audit-*.md` + 4 `hardening-*.md`** (added `leak-audit-state-core.md` Dec 25, `hardening-main-cpp.md` Dec 25); coverage % not re-counted | `ls docs/reports/leak-audit-*.md`, `hardening-*.md` | Update counts when next coverage pass runs |
| 9 | `docs/reports/menu-parity-audit.md`: registry **166 row macros / 152 unique keys** | Board re-scan 23:47Z: **356 rows / 315 unique keys** (A20 static parse: 361 rows / 316 unique keys; V-wave/race R23 added rows) | `docs/plans/next-lanes.md` top state block (23:40 block) | Mark counts stale; keep audit table |
| 10 | `docs/reports/native-menu-execution-report.md`: brand title `SKYGFX PLUS`, `plus_fallback` receipt hit | `plus_fallback` = **0** in current ASI; V-wave art logs `title_glyph=none`; execution report §5/§11 references stale | `docs/reports/native-menu-v11-acceptance.md:48` | Note only |
| 11 | `docs/reports/morning-probe-checklist.md` §3: "Foliage chroma lane — pending; Water art lane — pending; Shadow art lane — pending; R17/R19/R20 wiring — pending" | All landed 2026-12-25 23:00–12-26 00:10 UTC (foliage `TAC_FADED` + per-material bind, water art pass, shadow decal min-state, R17/R19/R20 wired). Runtime still UNVERIFIED | `overnight-run-report.md` §9.2; `morning-probe-checklist.md` §7 A1–A13 | §7 already supersedes; §3 is dated 06:55Z |
| 12 | `docs/plans/ui-look-preset-plan.md:47`: "V1 tokens landed… V6–V12 pending" | V-wave complete V1–V12 (V10 deferred by decision); U0–U8 landed incl. U6/U8 (`native-menu-u6-u8.md`); D4 controller binding still open | `native-menu-v12-closeout.md` §0; `native-menu-u6-u8.md`; plan `:423` | Dated status block; add pointer to closeout |
| 13 | `docs/reports/black-mass-consolidation.md` / `black-mass-log-reconciliation.md` verdicts (building-PBR-zero "best fit" / stencil composite ranked) | Superseded: class-B = three-layer render-state desync at stored/static shadow-decal entries; class A/F covered by owner/later docs; `[DecalFix]` landed | `shadow-art-director-pass.md`, `class-b-shadow-blob-analysis.md`, `shadow-black-analysis.md` | **SUPERSEDED** for status |
| 14 | `docs/reports/black-mass-owner-map.md`: points to `m1-discriminator-runsheet` and pre-fix fates; `docs/plans/m1-discriminator-runsheet.md` Dec 23 | Runsheet is pre-fix (Dec 23 19:58); `black-mass-light-projection.md` absent note wrong (see #7) | — | SESSION |
| 15 | `docs/reports/next-run-probe-checklist.md` (Dec 24 01:08) | Predates Q01–Q66, late wave; superseded by `morning-probe-checklist.md` + `latest-fixes-verification.md` | — | **SUPERSEDED** |
| 16 | `docs/reports/verify-*.md` (VF1–VF9, Dec 21): verify Dec-21 tree claims | 5 days of later changes (IV rework, postfx slim, log cuts, state contract, corona/shadow/water fixes, ragdoll removal); line numbers/behavior stale | — | Historical EVIDENCE only |
| 17 | `docs/reports/overnight-queue.md` / board mtime: `2,756,608 @ 00:02:30Z` | On-disk `skygfx.asi` mtime **00:05:10.6Z** (same 2,756,608 bytes) — final reconcile pending U6/U8 lane | `stat` 00:20Z | Recorded; board owns reconcile |
| 18 | `docs/reports/overnight-run-report.md` §3: Q14/Q24/Q26/Q30/Q41/Q43/Q65 "open" | Doc's own §8/§9 resolves them DONE; §3/§4 are historical | self-noted `master-findings-map.md` §6 | No action |
| 19 | `docs/reports/corona-master.md` fixed/open status (Dec 21) + Dec-20 light docs' `coronaShield.cpp` line numbers (≈830 lines) | Current corona fixes Dec 25 (`corona-window-depth-fix`, `corona-draw-pointlight-fix`, `corona-depth-exe-evidence`, `cloud-sprite-depth-fix`); line numbers moved (own revision warning) | `corona-master.md:12` warning | Status stale; entry doc remains canonical pointer |
| 20 | `docs/reports/distance-fog-implementation.md` "Required companion edit (one line, orchestrator's call)" | Landed and then made moot by analytic rewrite (`postfx_atmos.cpp:67`) | `heightfog-mosaic-fix.md` | Covered by #3 |
| 21 | `docs/reports/pedwhite-master.md` + `free-ped-*` (Dec 21 / 24) ped-white/gray fixes/status | Later fixes: `ped-gray-iv-analysis.md`, `chars_pedStage0ForceCombine`, `ped-lighting-pipeline-audit.md`, `cutscene-light-residuals.md` (SEH + `ambOverridden`), `RpLightSetColor` wrapper at `chars_ambient.cpp:403` | `cutscene-whiteout-lightfix.md`, `cutscene-light-residuals.md` | Mark older ped white docs SUPERSEDED |
| 22 | `docs/reports/sparkle-dots-iv-analysis.md`, `free-sparkle-dots-iv-analysis{,-v2}.md`, `angel-sparkle-dots.md` (sparkle root cause primary) | Later: `sparkle-dots-residual-fix.md` (corona-atlas additive re-assert, Dec 25 14:13) and `foliage-chroma-speckle-fix.md` (preset 14 `doglare` 0 was the yellow/magenta blob source, Dec 26 00:01) | those reports | **SUPERSEDED** status; evidence kept |
| 23 | `docs/reports/black-foliage-2346-log-analysis.md`, `whiteout-2346-rootcause.md`, `whiteout-timeline.md` ("root cause not runtime-proven closed") | 12-25 fixes: cutscene fill-light raise removed (`RpLightSetColor` wrapper, `rw=1`, `saved==out`), night-floor SKIP for interior/cutscene/zero-luma; runtime UNVERIFIED | `cutscene-whiteout-lightfix.md`, `interior-washout-fix.md`, `cutscene-light-residuals.md` | Historical evidence |

*(Dated build numbers in per-lane reports — 2,860,544 / 2,894,336 / 2,948,608 / 2,950,656 / 2,954,240 / 3,045,888 / 3,193,344 / 2,735,616 / 2,739,712 — are snapshots of their lane, not errors; only the "live" docs listed above are stale.)*

---

## 5. Cross-reference table — latest-fixes receipt greps

Grep set (from `E:/games/gtasa_skygfx_plus`):

```bash
grep -aE '\[Preset\]|\[SunGlare\]|\[TreeAlphaBind\]|\[TreeAlphaGate\]|\[CutsceneHook\]|\[PedLight\]|\[DecalFix\]|\[DecalState\]|\[HeightFog\]|DrawHeightFog|\[VehRefl\]|\[VehGlassRefl\]|\[VehAmbient\]|\[VehSun\]|\[RadOut\]|\[UISkin\]|\[NativeMenu\]|\[ImGuiMenu\]|\[Tonemap\]|\[DepthSrc\]|\[DepthAlias\]|\[Water\]|\[WaterDraw\]|\[Race\]' skygfx_dbg.log
```

Verify deploy first:

```bash
stat -c '%n size=%s mtime=%y' "E:/games/gtasa_skygfx_plus/skygfx.asi"   # expect 2756608, 2026-12-26 00:05:10 UTC (board says 00:02:30Z)
grep -nE '^(gamePreset|ui_preset)' "E:/games/gtasa_skygfx_plus/skygfx.ini"  # expect 14, "V"
```

| # | Receipt grep (expect) | Source anchor | Canonical report | Checklist row |
|---|---|---|---|---|
| A1 | `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1` | `src/core/presets.cpp:90` | `overnight-run-report.md` §9.2 | `morning-probe-checklist.md` §7 A1 |
| — | `[Preset] default max preset applied … (gamePreset key absent)` (should be 0 when `gamePreset=14`) | `src/core/main_config.cpp:1453` | `default-maxed-preset.md` | A1 FAIL gate |
| A2 | `[SunGlare]` ≈ 0 / no `doglare=1`; `[Preset]` receipt row 14 `doglare=0` | `src/core/main_lights.cpp:69`, `presets_table.cpp` row 14 | `foliage-chroma-speckle-fix.md` §0.2 | §7 A2 |
| A13 | `[TreeAlphaBind] tex=… psBind=1 …`; `[TreeAlphaGate] ps=1 active=1 autoSoft=1 tac=1` | `src/render/treeWind.cpp:501,719,724,831`; `texalpha.cpp` | `foliage-chroma-speckle-fix.md` | §7 A13 |
| A3 | `[CutsceneHook] skinPipe=… pAmbient=… dualPassDefault=… dualPassPed=…`; `[PedLight] … ctx=cutscene … rw=1 … saved=(…) out=(…)` with `saved == out` | `src/core/main_ped.cpp:171`; `src/entities/chars_ambient.cpp:403` | `cutscene-whiteout-lightfix.md`, `cutscene-light-residuals.md` | §7 A3 |
| A4 | `[DecalFix] site=decal_static\|decal_stored f=… forced=1 mask=0x8 … after blend=1\|1\|1`; `[DecalState] …` | `src/render/shadowContract.cpp:2861` (snapshot `:2612,2693`) | `shadow-art-director-pass.md`, `shadow-blob-fix.md` | §7 A4 |
| A5 | `[HeightFog] depth src=none …`; `[PostFX] DrawHeightFog … maxFog=0.15 … interior=0`; `[HeightFog] SKIP interior=1` indoors | `src/render/postfx_atmos.cpp:67,107,153,197`; `shaders/ps/HeightFog.hlsl` | `heightfog-mosaic-fix.md` | §7 A5 |
| A6 | `[VehRefl] … envBound=1 ibl=1 s1ok=1 … pipe=10` | `src/render/vehiclePipe.cpp:4061` | `vehicle-reflections-polish.md`, `vehicle-reflections-iv-fix.md` | §7 A6 |
| A7 | `[VehGlassRefl] … glass=1 envBound=1 s1ok=1 …`; `[VehAmbient] #n int=0\|1 final=(…) gameFrozen=(…) sun=live\|hold\|zero`; `[VehSun] flag=… used=…` | `src/render/vehiclePipe.cpp:3102`; `src/render/vehicle_specular.cpp:389,249` | `vehicle-lighting-consistency.md`, `vehicle-reflections-polish.md` | §7 A7 |
| A8 | `[Water] depthValid=1 src=prepass …`; `[WaterDraw] vp=… dsrc=…`; `[DepthAlias] src=prepass` (caveat: prepass = PBR meshes only, far-clear 1.0) | `src/render/waterPipe.cpp:397,621` | `water-art-director-pass.md`, `water-high-altitude-fix.md` | §7 A8 |
| A9 | `[Tonemap] night floor SKIP: exp=… floor=2.000 … interior=1 cutscene=0` (no `night floor clamp: exp -> 2.000` indoors) | `src/render/postfx_colourfilter_modern.cpp:506` | `interior-washout-fix.md` | §7 A9 |
| A10 | `[UISkin] radar hook installed addr=0x585700 len=6 …`; `drawmap hook installed addr=0x586B00`; `[UISkin] radar draw mode=square src=mask\|interior_map …` | `src/core/radar_hooks.cpp:436,404,166` | `radar-map-fix.md` | §7 A10 |
| A11 | `[NativeMenu] stage2b installed hooks=3 advRow=1 … sections=30`; `[NativeMenu] simplified categories=7 sections=30 tools=7`; `[ImGuiMenu] style spec=style-v1 tabs=7 sections=30 … ui_preset=V` | `src/core/menu_native.cpp:4866,4914`; `src/core/debugmenu_ui.cpp:1369` | `menu-parity-audit.md`, `native-menu-execution-report.md`, `native-menu-u6-u8.md`, `native-menu-v12-closeout.md` | §7 A11 |
| A12 | `[Race] progress record id=… place=… best_ms=…`; `[Race] gate blocked id=… reason=gate_locked`; `[Race] gate probe … status=unproven reason=no_verified_address` | `src/race/race_core.cpp:64-132`; `src/race/race_gate.cpp:159,172` | `race-R17-R20-wiring.md` | §7 A12 |
| — | `[RadOut] path=PS\|VCS\|FF int=… lim=… addMax=…` (post-fix expect `path=PS`, `addMax` ≤ 0.137, not `VCS` on preset 14) | `src/render/postfx_radiosity*.cpp:338/413/290` | `max-preset-overbright-audit.md` + `presets_table.cpp:106` | `latest-fixes-verification.md` §1 |
| — | `[DepthSrc] event=release\|publish\|create\|ready …` (bounded; renewal = regression) | `src/render/depthPrepass.cpp:208` | `latest-fixes-verification.md` §1 | — |
| — | `[Water] depth fallback -> g_ssaoDepthTex …` (per-frame = regression) | `src/render/waterPipe.cpp:533` | `water-art-director-pass.md` | — |
| — | `[HeightFog] SKIP interior=1` is correct; `maxFog >= 0.25` or `depth src=prepass` = stale binary | `postfx_atmos.cpp:153` | `heightfog-mosaic-fix.md` | §7 A5 FAIL gate |
| — | `[NativeMenu]` / `[ImGuiMenu]` counts ≠ 7/30/7 = registry drift; `ui_preset` hidden while `customSkinning=0` = skin gate | `menu_native.cpp` | `menu-parity-audit.md` | §7 A11 FAIL gate |
| — | `[Race] progress fault where=record\|save` = SEH caught (collect receipt) | `race_core.cpp` | `race-R17-R20-wiring.md` | §7 A12 FAIL gate |
| — | `[TreeAlphaBind] … psBind=0` all binds / `tac=2` for soft-alpha leaves = TAC_CUTOUT regression | `treeWind.cpp`, `texalpha.cpp` | `foliage-chroma-speckle-fix.md` | §7 A13 FAIL gate |
| — | `[VehRefl] envBound=0` in main pass = binding regression; `pipe != 10` for IV model = `CAR_GTAIV` dispatch miss | `vehiclePipe.cpp:4061,4830` | `vehicle-reflections-iv-fix.md` | §7 A6 FAIL gate |

> Reminder: **no runtime boot has been recorded on the 2,756,608 build** (no log in this slice); every row above is a *next-run* check. Runtime verification of cutscene/whiteout, foliage, water prepass caveat, `[Race]`, and preset-14 visuals is still open per `next-lanes.md` top block.

---

## 6. Next cleanup suggestions (no deletions done here)

1. **P0 — stale-claim banners on 8 live-ish docs** (1-line edit each, orchestrator approval): `default-maxed-preset.md` (#4.1), `max-preset-overbright-audit.md` (#4.2), `distance-fog-implementation.md` (#4.3), `latest-fixes-verification.md` header build stamp + HeightFog row (#4.4), `leak-audit-coverage-map.md` counts (#4.8), `menu-parity-audit.md` counts (#4.9), `black-mass-owner-map.md` absent note (#4.7), `ui-look-preset-plan.md` §47 pointer (#4.12).
2. **P1 — explicit SUPERSEDED markers on plans**: `2026-07-30-ragdoll-restoration.md` (point to `ped-ragdoll-bullet-removal.md`), `native-menu-perfection-plan.md` + `native-menu-perfection-plan/part-*.md` (point to `native-menu-execution-report.md`), `gta6-look-menu-rearrangement-plan.md` (point to `native-menu-v12-closeout.md`), `ui-look-preset-plan.md` (point to `native-menu-u6-u8.md`), `iv-mode-modular.md`/`effects-menu-overhaul.md` already marked.
3. **P2 — archive candidates (move to `docs/reports/archive/` after approval; never delete)**:
   - `black-mass-{consolidation,log-reconciliation,owner-map,light-projection}.md`
   - `whiteout-timeline.md`, `whiteout-2346-rootcause.md`, `whiteframe-analysis.md`, `black-foliage-2346-log-analysis.md`
   - free-tier duplicates: `free-iv-preset-defect-map{,-v2}`, `free-iv-vehicle-black-body-analysis{,-v2}`, `free-lspd-cyan-trim-analysis{,-v2}`, `free-cop-cyan-trim-analysis`, `free-magenta-wall-iv-analysis{,-v2}`, `free-sparkle-dots-iv-analysis{,-v2}`, `free-tree-edge-speckle-analysis{,-v2}`, `free-motion-blur-threshold-analysis{,-v2}`, `free-motion-blur-remaining-analysis`, `free-ped-*` (4), `free-log-flood-residual-analysis{,-v2}`, `free-leak-audit-coverage-map{,-v2}`, `free-next-task-selection-v2`, `free-angel-*` (3), `free-shadow-composite-analysis`, `free-block-grid-analysis`, `free-pipeline-shaders-analysis`, `free-texdb-analysis`, `free-spriteflush-analysis`, `free-vehicle-specular-analysis`, `free-ped-ambient-analysis`, `free-ped-white-analysis`, `free-routing-iceman-test`, `free-tier-routing-test`
   - angel duplicate verify rounds: `angel-cop-trim-verify`, `angel-iv-building-black`, `angel-iv-grade-verify-deep`, `angel-iv-vehicle-black-body{,-verify,-deep2}`, `angel-magenta-wall-verify`, `angel-motion-blur-verify`, `angel-night-cloud-band-verify`, `angel-ped-gray-verify`, `angel-shadow-black-verify{,-deep}`, `angel-build-status-verify-deep`, `angel-receipt-coverage-verify`, `angel-hardening-gap`, `angel-sparkle-dots` (keep one pointer to canonical)
   - `pedwhite-A/B/C` (consolidated in `pedwhite-master.md`), `pedwhite-master.md` itself once `ped-lighting-pipeline-audit.md` owns status
   - `shadows-{issues,consolidation-map,module-design,depth-boundary}.md`, `shad-A1..A4`, `shadow-contract-review.md`, `sun-shadow-design.md`
   - `logdiss-01..10.md`, `last30min-batch.md`, `next-run-probe-checklist.md`
   - `verify-*.md` (9)
   - `ini-audit-1..4.md` (folded into `ini-audit-master.md`)
   - old plans: `2026-08-01-remaining-roadmap.md`, `2026-09-10-libertyrecomp-postfx-port.md`, `2026-11-09-crash-forensics.md`, `swarm-deploy-2026-10-01.md`, `crash-recon-2026-12-20.md`, `m1-discriminator-runsheet.md`, `vehicle-parity-deltas.md`, `30-lane-fix-program.md`, `visual-corruption-20-lane.md`, `backlog-100.md`, `merge-matrix-*.md`
4. **P3 — merge-on-next-touch**: fold the 5 duplicate coverage/hardening maps into `leak-audit-coverage-map.md` (and update counts to 24 leak + 4 hardening); merge `corona-square-analysis` + `corona-cone-bisect-runsheet` procedural steps into `corona-master.md` if a corona lane reopens; merge `free-shadow-composite-analysis.md` into `shadow-black-analysis.md`; consolidate `sparkle-dots-iv-analysis`/`angel-sparkle-dots`/`free-sparkle-*` into `sparkle-dots-residual-fix.md` when sparkle reopens.
5. **P4 — out-of-scope follow-up**: docs root also has likely dupes (`RW SDK Reference.md` vs `RW_SDK_REFERENCE.md`, `debug/reports` cross-links); audit later together with `docs/artifacts/` + `docs/superpowers/` + `memory-bank/`. Also `docs/reports/screenshots/` (3 md) not covered here.
6. **Registry hygiene**: several plan files list counts that already drifted (menu 166→356 rows, leak suite 22→24, board 99→111 rows, build sizes). Standardize: live counts only in `next-lanes.md` top block + `MASTER-TODO.md` header; per-lane docs carry their own snapshot date.

---

## 7. Evidence / greps run for this audit

```
date -u                                                   -> Sat Dec 26 00:21–00:24 UTC 2026
stat E:/games/gtasa_skygfx_plus/skygfx.asi                -> 2756608 bytes, 2026-12-26 00:05:10.608918800 +0000
grep -rniE 'ragdoll|bullet' src/ --include=*.cpp --include=*.h | wc -l   -> 0
grep -ciE 'ragdoll|bullet|dismember' build/skygfx.vcxproj                -> 0
ls src/entities/ragdoll.* src/extras/ragdoll_death.* src/extras/dismember.* -> No such file
grep -n 'depth src' src/render/postfx_atmos.cpp           -> :67 '[HeightFog] depth src=none (analytic ray/horizon distance fog; prepass depth not sampled; ...)'
grep -n 'kFogMax' src/render/postfx_atmos.cpp             -> :197 const float kFogMax = 0.15f;
sed -n '98,130p' src/core/presets_table.cpp               -> row 14 Maximum (Default): BP=PBR, VP=CAR_MODERN, CF=Modern,
                                                              :106 vcsTrails=0, :125 doglare=0
sed -n '500,512p' src/render/postfx_colourfilter_modern.cpp -> :506 '[Tonemap] night floor SKIP ...'
grep -n 'DecalFix' src/render/shadowContract.cpp          -> :2861 receipt
grep -n 'CAR_GTAIV' src/render/vehiclePipe.cpp            -> :4830 case CAR_GTAIV (dispatch :4839/4843)
grep -n 'TreeAlphaBind' src/render/treeWind.cpp           -> :719,:724 receipts (per-material bind)
ls docs/reports/leak-audit-*.md | wc -l                  -> 24
ls docs/reports/hardening-*.md | wc -l                   -> 4
grep -cE '^\| *[0-9]+ *\|' docs/plans/next-lanes.md      -> 111 board rows
ls docs/reports/*.md | wc -l / find docs/plans -name '*.md' | wc -l -> 496 (+3 sub) / 37 (+3 sub) = 539 md
```

**Doc count examined**: 539 md in scope (499 `docs/reports`, 40 `docs/plans`); metadata for all, titles/first lines for ~180, body reads for ~45, full reads for 0 (line-anchored extracts). Duplicate/overlap clusters named: **20** (§3). Stale/false claims flagged: **23 rows** (§4). Runtime state on the 2,756,608 build: **UNVERIFIED** (no boot recorded this lane).

---

Fix type: docs | Duration: 2026-12-26 00:20-00:25 UTC | Files: docs/reports/docs-dedupe-index.md, docs/MASTER-TODO.md (1-line §6 crossref)
