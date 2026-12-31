# Residual log-flood analysis v2 — post-cut top-10 remaining tags (free-tier docs lane)

Lane: free-tier docs-only. Write scope: this file only. No code edits, no build,
no launch. Tree read 2026-12-24. Baselines are the 06:08 census
(`docs/reports/run-0608-triage.md` §2.2, 405,054 lines / 54.6 MB / 9.3 min);
cadence/gate status is from source inspection and the landed-cut records in
`docs/reports/free-log-flood-residual-analysis.md` and
`docs/reports/log-flood-residual-analysis.md`. No post-cut run has been measured
(MP11 still open).

---

## 0. TL;DR

- The Q12/Q14/Q16/Q20/Q21/Q25 cuts closed the three 06:08 dominants
  (`[PedAmbient]` 222,255; `[TACveh]` 26,943; `[PBRConst]` 18,660) and the
  `[VehiclePBR]` banner; those are now time-windowed/run-bounded (see §1).
- What is left is the **next tier**: one ungated per-mesh building tag
  (`PBRBuilding:` 28,889) plus per-frame receipt families that still fire on
  every draw/pass (`[CamSwap]`, `[WallDepth]` NODEPTH verdicts, `[TreeAlphaCfg]`,
  `[TreeAlphaBind]`, `[VehLight]`, `[WheelSpec]`, `[PBR-Ambient]`,
  `[ShadowState]`, `[PostFX]`).
- Top-10 below is ranked by 06:08 baseline volume; none of these has a
  landed gate today. Several sit on P0/P1 uncovered TUs and must be hardened
  before gating (§3).
- Volumes are ceilings from source + census, not measured post-cut numbers.

---

## 1. Already cut (excluded from top-10)

| Tag | Pre-cut lines | Cadence now | Source |
|---|---:|---|---|
| `[PedAmbient]`/`[PedAmbientSum]` | 222,255 | 1 line / 2 s window | `src/entities/chars_ambient.cpp:146-157,257-285` |
| `[TACveh]` class lines | 26,943 | run-bounded per texture + verdict change | `src/render/vehicle_state.cpp:31-57,90-120` |
| `[TACveh] summary` / `[TACvehSum]` | — | 1 / ~5 s each | `vehicle_state.cpp:124-140`; `src/render/texalpha.cpp:33,87` |
| `[PBRConst]` (veh/bld) | 18,660 | veh 1 / ~10 s per tag; bld 5 s window | `vehicle_state.cpp:790-809`; `src/render/buildingPipe.cpp:3073+` |
| `[BldDedup]` | 15,615 | 5 s window, only on counter move | `src/render/bld_receipts.cpp:4-29` |
| `[WallDepth]` new-tuple | part of 11,515 | first 8 process lines, then 5 s window | `hardening-building-group.md` (Q20) |
| `[BldPbrTex]`/`[BldPbrTexOvf]` | — | 64-cap + 4-slot overflow ring / 5 s | `bld_receipts.cpp` (Q25) |
| `[VehiclePBR]` banner | 21,338 | first 8 banner events, then binding-change/~5 s or ~10 s summary | `src/render/vehiclePipe.cpp:1996-2040` |

---

## 2. Top 10 remaining tags

Ranked by 06:08 baseline volume. "Status" = landed gate today (none for this
list). Owners and hardening state per `log-flood-residual-analysis.md` §3/§6.

| # | Tag | Baseline lines (9.3 min) | Cadence now | Owner (source) | Hardening state | Likely mitigation |
|---:|---|---:|---|---|---|---|
| 1 | `PBRBuilding:` | 28,889 | per-mesh, no gate | `src/render/buildingPipe.cpp` mesh loop (`run-0608-triage.md:61,131`) | building group hardened | Gate on `diagLevel` or 5 s summary; Q20 only cut `PBRConst`, not this line |
| 2 | `[CamSwap]` | 19,257 | per-frame, no gate found | `src/render/pipeline_transform.cpp:446` (`run-0608-triage.md:64`) | mirror path audited | Gate on `diagLevel` or convert to 5 s summary |
| 3 | `[WallDepth]` (residual NODEPTH verdicts) | 11,515 (6,058 NODEPTH) | new-tuple gated; NODEPTH verdict lines remain | `src/render/buildingPipe.cpp:951-1145` (`run-0608-triage.md:67,123-128`) | hardened | Cap at 5 s aggregate (`WallDepthSum` already exists); keep state receipts |
| 4 | `[TreeAlphaCfg]` | 8,182 | per tree draw sample (`c0.x=1.000 c1=...`) | `src/render/treeWind.cpp:305-340` (`run-0608-triage.md:68,116-122`) | **uncovered (P1 #18)** — harden first | Dedupe like `TreeAlphaBind` (tuple history + `fmt=`); move to 5 s summary |
| 5 | `[TreeAlphaBind]` | 4,510 | undeduped in deployed binary (3,670 identical `seville`) | `src/render/treeWind.cpp:478-620`, `src/render/texalpha.cpp:20-27` (`run-0608-triage.md:69,118-120`) | **uncovered (P1 #18)** | Working tree has tuple dedupe + `fmt=` + `summary win_ms=10000` (untracked); rebuild to verify, then gate |
| 6 | `[VehLight]` | 4,198 | per-vehicle-light draw | `src/render/vehiclePipe.cpp` light upload, `pipeline_lights.cpp` audited (`run-0608-triage.md:70`) | audited | Gate on `postfxDumpDebug` or 5 s summary |
| 7 | `[WheelSpec]` | 1,920 | per wheel spec draw | `src/render/vehiclePipe.cpp` (`run-0608-triage.md:71`) | audited | 5 s summary or `diagLevel` gate |
| 8 | `[PBR-Ambient]` | 1,539 | per ambient block | `src/render/pipeline_ambient.cpp` (`run-0608-triage.md:72`) | audited | 5 s summary |
| 9 | `[ShadowState]` | 1,126 | per shadow pass | `src/render/shadowContract.cpp` (P0 uncovered, 3,277 L) (`run-0608-triage.md:73`) | **uncovered (P0 #3/#4)** — harden first | Convert to 5 s summary or `diagLevel` only after hardening |
| 10 | `[PostFX]` | 739 | per PostFX pass | `src/render/postfx.cpp` (P0 uncovered), `postfx_receipts.cpp` audited (`run-0608-triage.md:74`) | close `s_ivGradePS` note + harden `postfx.cpp` first | Gate receipts on `diagLevel` |

Just below the cut: `[VehPaint]` 424 / `[VehGlass2]` 452, `[CoronaBlend]`/`[CoronaDepthExit]` 266 each,
`[SpriteQuad]` 152, `[FlushDraw]`/`[FlushDraw3L]` 161 each, `[SkinMat]` 152,
`[SfConsensus]` 527, `[PostFX-REPORT]` 527, `[LegacySync]` 127, `[StateCoh]` 109,
`[PipeState]` 108, `[FlushShieldReapply]` 100 (see `log-flood-residual-analysis.md` §3.2–3.4).

---

## 3. Hardening prerequisite gate

Do not gate receipts on these owners until their TU is hardened
(`leak-audit-coverage-map.md` P0/P1; `log-flood-residual-analysis.md` §6):

| TU | LOC | Receipts owned | Why gate |
|---|---:|---|---|
| `src/render/pipelinecommon.cpp` | 156 | CreateShaders (every PBR backend) | Highest fan-in; stale handle/fail-create hits all pipes |
| `src/render/postfx.cpp` | 352 | `ReleaseDefaultPoolResources`, `s_ivGradePS` not dropped | Reset/re-create release path for pooled PostFX resources |
| `src/render/shadowContract.cpp` | 3,277 | `[LegacySync]`, `[CMP2]`, `[CMP2-POST]` | Largest render TU; owns RT/shader decisions |
| `src/render/shadows.cpp` | 1,403 | shadow pass receipts | Sibling of audited `sunShadow.cpp` |
| `src/render/interior_shadows.cpp` | 550 | interior shadow receipts | Extra RT/state bracket |
| `state_txn/sync/profiles/contract/zstate.cpp` | 524/190/426/224/205 | `[StateCoh]`, `[PipeState]`, `[StateBlockDesired]`, ZWRITE | State-balance defects are session-lifetime leaks |
| `src/core/main_ped.cpp` | 625 | ped render receipts | Per-frame state pair |
| `src/core/main.cpp` | 914 | DLL entry, hook install, detach | Teardown/handle policy owner |
| `src/render/treeWind.cpp` | (P1 #18) | `[TreeAlphaCfg]`, `[TreeAlphaBind]`, `[Tree]`, `[TreeRoll]` | Harden before gating |

Already-hardened owners where gating is safe today: `buildingPipe.cpp` (building group),
`bld_receipts.cpp`, `bld_material.cpp`, `vehiclePipe.cpp`/`vehicle_state.cpp`/`texalpha.cpp`
(read-only in vehicle audit), `pipeline_ambient.cpp`, `mirrorPass.cpp` family,
`spriteflush_consensus.cpp`/`spriteFlushShield.cpp`, `texdb_*`, `coronaShield.cpp`.

---

## 4. Proposed mitigations (docs-only; none applied here)

1. **Gate `PBRBuilding:`** on `diagLevel` or convert to a 5 s summary
   (`buildingPipe.cpp` mesh loop) — biggest single remaining volume (28,889).
2. **Gate `[CamSwap]`** on `diagLevel` or 5 s summary (`pipeline_transform.cpp:446`).
3. **Cap `[WallDepth]`** to 5 s aggregate NODEPTH verdicts; keep state receipts.
4. **Harden + dedupe `treeWind.cpp`** first, then gate `[TreeAlphaCfg]`/`[TreeAlphaBind]`
   (tuple history + `fmt=` already in working tree; rebuild to verify).
5. **Gate `[VehLight]`, `[WheelSpec]`, `[PBR-Ambient]`** on `diagLevel` or 5 s summary
   (owners audited; safe).
6. **Harden `shadowContract.cpp`/`postfx.cpp` first**, then gate `[ShadowState]`/`[PostFX]`.
7. **Rebuild + deploy + stamp provenance** — working tree carries untracked receipt
   rewrites (`chars_ambient.cpp`, `treeWind.cpp`) not in the deployed binary
   (`d0886dd+1`); without a rebuild, volumes cannot be re-measured
   (`run-0608-triage.md` §1, §7 item 1).
8. **Unify the ~5 s windows** (`[TACveh] summary`, `[TACvehSum]`, `[PBRConst] bld`,
   `[BldDedup]`, and new gated tags) into one combined `[LogSum]` line if
   cross-TU factoring is acceptable.

---

## 5. Evidence index

- Census (top-40 tags, minute table): `docs/reports/run-0608-triage.md` §2.1–2.2.
- Landed cuts + residual risk: `docs/reports/free-log-flood-residual-analysis.md` §2–4.
- Broader residual + hardening prerequisite: `docs/reports/log-flood-residual-analysis.md` §3–6.
- Owners map: `log-flood-residual-analysis.md` §4; `run-0608-triage.md` §6.
- Hardening coverage: `docs/reports/leak-audit-coverage-map.md`,
  `docs/reports/free-leak-audit-coverage-map.md`.
- Open class-G items: `docs/plans/next-lanes.md:1094`.
- Tunables: `kPedAmbientWindowMs=2000` (`chars_ambient.cpp:157`),
  `TACVEH_*` (`vehicle_state.cpp:31-57`), `TAC_SUM_INTERVAL_MS=5000`
  (`texalpha.cpp:33`), `pbrConstLog` 10 s (`vehicle_state.cpp:801-802`),
  `bldConstLog` 5 s (`buildingPipe.cpp:3073+`), `BLD_DEDUP_WINDOW_MS=5000`
  (`bld_receipts.cpp:4-29`), `vehReceiptGate` (`vehiclePipe.cpp:1996-2040`).

FREE_TIER_OK