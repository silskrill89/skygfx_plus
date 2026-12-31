# Log-flood residual analysis — remaining classes, receipts, owners, fixes

Lane: docs-only. Write scope: this file only. No code edits, no build, no launch.
Tree read 2026-12-24. All line numbers re-grepped against the current working
tree unless cited from a report. Complements `docs/reports/free-log-flood-residual-analysis.md`
(free-tier TACveh/PBRConst/PedAmbient cut) and `docs/reports/run-0608-triage.md`
(the 06:08 census). This report carries the hardening / leak / refcount /
fault-cleanup pass into the log-flood picture: every receipt family below is
cross-referenced to the audit that either already closed its SEH/refcount
exposure or left it open, so flood cuts are not proposed on top of un-hardened
paths.

---

## 0. TL;DR

- The 06:08 census (`run-0608-triage.md`) recorded 405,054 lines / 54.6 MB in
  9.3 min (~710 lines/s). The top three tags (`[PedAmbient]` 222,255,
  `PBRBuilding:` 28,889, `[TACveh]` 26,943) were cut by Q12/Q16/Q20/Q21/Q14
  and are now time-windowed (see §2 of the free residual).
- **Residual flood is now dominated by the next tier**: `[VehiclePBR]` 21,338,
  `[CamSwap]` 19,257, `[BldDedup]` 15,615, `[WallDepth]` 11,515,
  `[TreeAlphaCfg]` 8,182, `[TreeAlphaBind]` 4,510, `[VehLight]` 4,198,
  `[WheelSpec]` 1,920, `[PBR-Ambient]` 1,539, `[ShadowState]` 1,126 — plus
  ~527 `[SfConsensus]`/`[PostFX-REPORT]` and the 12/min `StateCoh`/`PipeState`
  drumbeat. These are **not** gated today.
- The hardening/leak/refcount/fault-cleanup pass (`docs/reports/hardening-*.md`,
  `docs/reports/leak-audit-*.md`, coverage map) closed SEH-stranded refs and
  unfenced releases in the **same** paths that own most of these receipts
  (`buildingPipe`, `bld_receipts`, `bld_material`, `spriteflush_consensus`,
  `particles_gpu`, `postfx_fx_passes`). That means the remaining receipts can now
  be throttled/gated without risking a refcount regression — the audit found
  `GetTexture` AddRefs balanced and readback surfaces created/released in-call.
- **Open P0 uncovered TUs** (`leak-audit-coverage-map.md` §3) that still own
  receipt-emitting paths and have *not* been hardened: `pipelinecommon.cpp`
  (CreateShaders, every PBR backend), `postfx.cpp` (ReleaseDefaultPoolResources,
  `s_ivGradePS` not dropped), `shadowContract.cpp` (3,277 L, LegacySync owner),
  `shadows.cpp`, the state-machine family (`state_txn/sync/profiles/contract`),
  `main_ped.cpp`, `main.cpp`. Any flood cut touching those must be preceded by
  their hardening lane, not bolted on.
- **No post-cut measurement exists** — the 09:51Z ASI has never been run
  (`overnight-run-report.md:97-100,308-309`, morning probe MP11). Volumes in §3
  are ceilings from source, not measured.

---

## 1. Hardening / leak / refcount / fault-cleanup pass — what it changed for logging

The pass is documented in 25 reports (22 `leak-audit-*`, 3 `hardening-*`) and
summarised in `docs/reports/leak-audit-coverage-map.md` (107/151 `.cpp`
covered, 44 uncovered) and `docs/reports/free-leak-audit-coverage-map.md`.
Relevant to log flood:

| Report | Owned receipts touched | Hardening outcome that bears on flood |
|---|---|---|
| `hardening-building-group.md` | `[BldDedup]`, `[PBRConst]` (bld), `[WallDepth]`, `[BldPbrTex]`, `[BldIblSamp]`, `[BldPS]`, `[BldBlack]` | Q20 (bldConstLog → 5 s window), `[WallDepth]` new-tuple gated to 5 s, `[BldPbrTex]` 64-cap + 4-slot overflow ring flushed 1 line/5 s, `[BldIblSamp]` read-first/write-diff, SEH-fenced readback (`bldUnlockSafe`/`bldReleaseSafe`), NULL `repEntry` guards. |
| `hardening-particles-gpu.md` | `[gpu_part]` activation receipt (bounded) | O1 closed: `SpriteFlushShield_Capture()` now inside `__try`; shader refs released; VB create/release fenced. Flood-relevant: no new per-frame lines added beyond the existing activation edge. |
| `hardening-postfx-fx-passes.md` | `[FxPass]` throttled receipts | `FxPassToRT`/`FxFramePass` capture-flagged viewport/DS/scissor save-restore + SEH-fenced body/restore; throttled receipts only on failure. |
| `leak-audit-sprite-corona.md` | `[SfConsensus]`, `[SfFlushAddSum]`, `[SfFlushAddSample]`, `[SpriteQuad]`, `[FlushShieldReapply]` | Sprite-flush shield capture/close pairing fixed; refs balanced. The 527-line `SfConsensus` leak is a **state** receipt, not a refcount leak — safe to throttle. |
| `leak-audit-pipelinestate.md` | `[StateCoh]`, `[PipeState]`, `[StateBlockDesired]` | State-balance defects documented as session-lifetime; `pipeRawEpoch()` 2^32 wrap collision still open (cross-TU). |
| `leak-audit-postfx-colour-iv.md` | `[IVGrade]`, `[PostFX] DrawIVGrade` | `s_ivGradePS` not dropped in `ReleaseDefaultPoolResources` (accepted — device re-create handles stale handle). |
| `leak-audit-vehicle-render.md` | `[VehiclePBR]`, `[VehLight]`, `[VehBlack]`, `[WheelSpec]` | Read-only in that report; the `vehReceiptGate`/`vehLogChanged` gating (see §3.1) is the landed flood cut, not the audit. |
| `leak-audit-postfx-receipts.md` | `[PostFX-REPORT]`, `[PostFX]` | Receipts module audited; per-frame lines remain. |
| `leak-audit-texdb.md` | `[TexDbMiss]` | Stale map/pool state closed; miss receipts still per-5-s window. |
| `leak-audit-chars.md` | `[PedAmbient]` | Ped ambient cut (Q12) landed on top of the audited chars path. |
| `leak-audit-diagnostics-crash.md` | `[VEH]`, `VEH[n]`, `[HANG]` | Watchdog thread handle leak closed; first-chance handler non-fatal. |

Net: the audit closed the **refcount/SEH** exposure that would have made flood-cut edits unsafe. What remains is **volume**, not correctness of resource lifetime — except the P0 uncovered TUs in §6, where any new gating must be preceded by their own hardening lane.

---

## 2. Already-cut classes (for completeness; see free residual §2)

| Tag | Pre-cut volume | Cadence now | Source |
|---|---|---|---|
| `[PedAmbient]`/`[PedAmbientSum]` | 222,255 / 9 min | 1 line / 2 s window | `src/entities/chars_ambient.cpp:146-157,262-285` |
| `[TACveh]` class lines | 26,943 / 9 min | run-bounded per texture + verdict change | `src/render/vehicle_state.cpp:48-57,90-120` |
| `[TACveh] summary` | — | 1 / ~5 s | `vehicle_state.cpp:124-140` |
| `[TACvehSum]` | — | 1 / ~5 s | `src/render/texalpha.cpp:33,87` |
| `[PBRConst]` (vehicle) | ~half of 18,660 | 1 / ~10 s per tag | `vehicle_state.cpp:790-809` |
| `[PBRConst]` (building) | ~half of 18,660 | 5 s `GetTickCount` window | `src/render/buildingPipe.cpp:3073+` |
| `[BldDedup]` | 15,615 / 9 min | 5 s window, only on counter move | `src/render/bld_receipts.cpp:4-29` |
| `[WallDepth]` new-tuple | part of 11,515 | first 8 process lines, then 5 s window | `hardening-building-group.md` Q20 |
| `[BldPbrTex]` | — | 64-cap + 4-slot overflow ring / 5 s | `bld_receipts.cpp` (Q25) |
| `[VehiclePBR]` banner | part of 21,338 | `vehReceiptGate`: first 8 banner events, then only on binding change after ~5 s, else ~10 s summary | `src/render/vehiclePipe.cpp:1996-2040` |

---

## 3. Remaining flood classes (not yet gated)

Baselines are the 06:08 census counts (`run-0608-triage.md` §2.2) unless noted.
"Cadence now" is what source inspection shows today.

### 3.1 High-volume per-frame receipt families

| Tag | Baseline lines (9.3 min) | Cadence now | Owner | Likely fix | Evidence |
|---|---:|---|---|---|---|
| `[CamSwap]` | 19,257 | per-frame (no gate found) | `src/render/mirrorPass.cpp` / `mirror_spans.cpp` / `mirror_gate.cpp` (leak-audit-mirror) | Gate on `diagLevel` or convert to 5 s summary; mirror path is already audited (refs balanced). | `run-0608-triage.md:64`; `leak-audit-mirror.md` |
| `[TreeAlphaCfg]` | 8,182 | per tree draw sample, `c0.x=1.000 c1=(...)` | `src/render/treeWind.cpp:305-340` (leak-audit **not** done — P1 uncovered) | Dedupe like `TreeAlphaBind` (tuple history + `fmt=` field); move to 5 s summary. Audit `treeWind.cpp` first (P1). | `run-0608-triage.md:116-122`; coverage map P1 #18 |
| `[TreeAlphaBind]` | 4,510 | undeduped in deployed binary (3,670 identical `seville`) | `src/render/treeWind.cpp:478-620`, `texalpha.cpp:20-27` | Working tree already has tuple dedupe + `fmt=` + `summary win_ms=10000` (untracked) — rebuild to verify; if `seville` still emits 3,670 lines, the tree's `treeWind.cpp` is not in the build. | `run-0608-triage.md:118-120`; `overnight-run-report.md:14` (stale binary note) |
| `[VehLight]` | 4,198 | per-vehicle-light draw | `src/render/vehiclePipe.cpp` light upload (`pipeline_lights.cpp` audited) | Gate on `postfxDumpDebug` or 5 s summary; light constants are render inputs, receipt is diagnostic. | `run-0608-triage.md:70`; `leak-audit-pipeline-shaders-lights.md` |
| `[WheelSpec]` | 1,920 | per wheel spec draw | `src/render/vehiclePipe.cpp` | 5 s summary or `diagLevel` gate. | `run-0608-triage.md:71` |
| `[PBR-Ambient]` | 1,539 | per ambient block | `src/render/pipeline_ambient.cpp` (audited) | 5 s summary. | `run-0608-triage.md:72` |
| `[ShadowState]` | 1,126 | per shadow pass | `src/render/shadowContract.cpp` (P0 uncovered, 3,277 L) | **Do not gate until `shadowContract.cpp` + `shadows.cpp` are hardened** (P0). Then convert to 5 s summary or `diagLevel`. | `run-0608-triage.md:73`; coverage map P0 #3/#4 |
| `[PostFX]` | 739 | per PostFX pass | `src/render/postfx.cpp` (P0 uncovered), `postfx_receipts.cpp` (audited) | Close `s_ivGradePS` note + harden `postfx.cpp` first; then gate receipts on `diagLevel`. | `run-0608-triage.md:74`; coverage map P0 #2 |
| `[VehPaint]` / `[VehGlass2]` | 424 / 452 | per vehicle paint/glass draw | `src/render/vehiclePipe.cpp`, `vehicle_glass.cpp` (audited) | 5 s summary or `diagLevel`. | `run-0608-triage.md:27-28` |
| `[CoronaBlend]` / `[CoronaDepthExit]` | 266 / 266 | per corona | `src/render/coronaShield.cpp` (audited) | Already audited; gate on `diagLevel`. | `run-0608-triage.md:38-39` |
| `[SpriteQuad]` | 152 | per sprite quad | `src/core/main_lights.cpp` (audited via core-hooks) | 5 s summary; sprite path hardened. | `run-0608-triage.md` (below cut) |
| `[FlushDraw]`/`[FlushDraw3L]` | 161 each | per flush draw | `src/render/spriteflush_state.cpp` (audited) | 5 s summary. | `run-0608-triage.md` (below cut) |
| `[SkinMat]` | 152 | per skin mat | `src/render/skinNodeHook.cpp` (P1 uncovered, hook-bearing) | Harden hook first (P1 #19), then gate. | `run-0608-triage.md` (below cut) |
| `[WallDepth]` | 11,515 | NODEPTH-heavy (gen_chrome 1,285/1,285); post-Q20 new-tuple gated to 5 s | `src/render/buildingPipe.cpp:951-1145` (hardened) | Volume already cut by Q20; residual is the `NODEPTH` verdict lines (state receipts, useful). Keep, but cap at 5 s aggregate (`WallDepthSum` already exists). | `run-0608-triage.md:123-128`; `hardening-building-group.md` Q20 |

### 3.2 State / coherence drumbeats (12/min, steady)

| Tag | Baseline | Cadence | Owner | Likely fix | Evidence |
|---|---:|---|---|---|---|
| `[StateCoh]` | 109 | 55 `l3 shadow invalidated` + 54 `alpha-exit restore!=pin`, ~12/min | `src/render/pipeline_state.cpp` (audited) | L3 alpha-exit pin repair instead of receipt-only (already proposed in `run-0608-triage.md` §5 #4). | `run-0608-triage.md:111` |
| `[PipeState]` | 108 | 54 `L3 drift` + 54 `alpha exit drifted pin` | `pipeline_state.cpp` | Same lane; state-machine family (`state_txn/sync/profiles/contract`) is P0 uncovered — harden first. | `run-0608-triage.md:112`; coverage map P0 #6 |
| `[FlushShieldReapply]` | 100 | 76 `zen 1->0`, 3 `0->1`, 18 `zw 0->1`, all `dev authority` | `src/render/spriteFlushShield.cpp` / `spriteflush_consensus.cpp` (audited) | Already audited; receipts are the device-authority repair log. Convert to 5 s summary if volume matters. | `run-0608-triage.md:113` |
| `[LegacySync]` | 127 | 3 hooks + 1 latch guard + 123 reconcile receipts | `src/render/shadowContract.cpp:2345-2376,2538,2669-2770` (P0 uncovered) | **Harden `shadowContract.cpp` first** (P0 #3), then gate reconcile receipts on `diagLevel` or 5 s. `decal_stored drift=2` (24 lines) is the visual-relevant subset. | `run-0608-triage.md:97-103` |

### 3.3 Sprite / deferred-additive family (visual-attribution, not pure flood)

| Tag | Baseline | Cadence | Owner | Likely fix | Evidence |
|---|---:|---|---|---|---|
| `[SfConsensus]` | 527 | ~every 2 s, all `why=deferred-additive-hold mask=7` | `src/render/spriteflush_consensus.cpp:30-47,464` (audited) | State receipt; safe to throttle to 5 s summary now that refs are balanced. The underlying hold (`*(int*)0xC6A158 > 0`) is the real defect (visual black polys) — fix the hold, then the receipt volume collapses. | `run-0608-triage.md:85-96` |
| `[SfFlushAddSum]` | 292 | `cls=deferred/cloud/cloudalpha/corona`, `forced=` climbs to 833 | `spriteflush_consensus.cpp` | 5 s summary already effectively; keep for attribution. | `run-0608-triage.md:93` |
| `[SfFlushAddSample]` | 8 | sample lines | `spriteflush_consensus.cpp` | Keep (low volume). | `run-0608-triage.md:94` |
| `[SpriteQuad]` | 152 | per quad (black-vertex additive batch) | `src/core/main_lights.cpp` | 5 s summary. | `run-0608-triage.md:94` |

### 3.4 Other named floods from the census (receipts, not necessarily "flood" in volume)

| Tag | Baseline | Owner | Note / likely fix | Evidence |
|---|---:|---|---|---|
| `[TexDbMiss]` | 136 | `src/extras/texdb_detail.cpp`, `texdb_lookup.cpp` (audited) | 5 s window already (first 32 distinct then 1/5 s). Keep. | `run-0608-triage.md:154` |
| `[BldBlack]` | 171 | `src/render/bld_material.cpp:620-630`, `bld_receipts.cpp:819-1121` (hardened) | Receipt; keep for material-zero attribution (`@hite`). | `run-0608-triage.md:152` |
| `[VehBlack]` | 236 | `src/render/vehiclePipe.cpp` | Receipt; keep. | `run-0608-triage.md:153` |
| `[BldIblSamp]` | 26 | `bld_material.cpp` (hardened) | 5 s sample; keep. | `run-0608-triage.md:159` |
| `[BldTACRoll]` / `[BldSplatRoll]` | 106 / 103 | `buildingPipe.cpp`, `bld_receipts.cpp` | 5 s roll; keep. | `run-0608-triage.md` (below cut) |
| `[TreeRoll]` | 99 | `treeWind.cpp` | 5 s roll; keep. | `run-0608-triage.md:121` |
| `[PostFX-REPORT]` | 527 | `postfx_receipts.cpp` (audited) | 5 s report; keep but gate on `diagLevel`. | `run-0608-triage.md:23` |
| `PBRBuilding:` | 28,889 | `buildingPipe.cpp` mesh loop | Already partially cut (Q20 building PBRConst); the 28k is the per-mesh `PBRBuilding:` line, not gated. Gate on `diagLevel` or 5 s summary. | `run-0608-triage.md:61` |
| `Ragdoll poll:` | 293 | `src/entities/ragdoll.cpp` (audited via extras) | Receipt; keep or gate. | `run-0608-triage.md:33` |
| `[VEHICLE]` ZWRITE | 238 | `vehiclePipe.cpp`, `zstate.cpp` | State repair receipt; `zstate.cpp` is P0 uncovered. Harden first. | `run-0608-triage.md:157` |
| `[BUILDING]` ZWRITE | 43 | `buildingPipe.cpp` | Same. | `run-0608-triage.md:157` |
| `[SMAA] Pass3 skipped` | 54 | `postfx_smaa_pass.cpp` (audited) | Feature silently off (`g_ssaoDepthTex` NULL); keep receipt, but it is a config issue, not a flood. | `run-0608-triage.md:156` |
| `DrawVelocityBuffer ... NULL` | 45 | `postfx_temporal.cpp` (audited) | Same. | `run-0608-triage.md:155` |

### 3.5 Fault / crash receipts (not flood, but part of the pass)

| Receipt | Baseline | Owner | Note |
|---|---:|---|---|
| `VEH[n]` / `[VEH]` (Renewed120 AV storm) | 380 + 190 | external `Renewed120.asi` @ `0x5C0FD41D`; contained by `src/core/diagnostics.cpp:688,811` and `crashhandler.cpp` | Not skygfx's to fix; cap dump write rate (37 dumps / 190 events), clean 233 old dumps (12 MB). `leak-audit-diagnostics-crash.md` closed the watchdog handle leak. |
| `[HANG]` | 1 | `crashhandler.cpp:642-762,861`; last path `buildingPipe.cpp` | Ring tail empty despite 405k lines — fix ring-tail snapshot. Parse the hang dump. |
| `MemPress` | — | `diagnostics.cpp` | 65,720K → 504,852K over the run; no proof of leak. Re-measure post-cut. |

---

## 4. Owners map (receipt → source, post-audit status)

| Receipt / tag | Primary owner | Audit status |
|---|---|---|
| `[PedAmbient]` | `src/entities/chars_ambient.cpp` | audited (leak-audit-chars); cut landed |
| `[TACveh]`, `[TacClass]` | `src/render/vehicle_state.cpp`, `texalpha.cpp` | vehicle path read-only in leak-audit-vehicle-render; cut landed |
| `[PBRConst]` (veh/bld) | `vehicle_state.cpp:790-809`, `buildingPipe.cpp:3073+` | hardened (building group); cut landed |
| `[BldDedup]` | `bld_receipts.cpp:4-29` | hardened |
| `[WallDepth]` | `buildingPipe.cpp:951-1145` | hardened |
| `[BldPbrTex]` / `[BldPbrTexOvf]` | `bld_receipts.cpp` (Q25) | hardened |
| `[BldIblSamp]` | `bld_material.cpp` (Q27) | hardened |
| `[BldBlack]` / `[BldTex]` | `bld_material.cpp:620-630`, `bld_receipts.cpp:819-1121` | hardened |
| `[BldPS]` | `bld_receipts.cpp` (Q31) | hardened |
| `[VehiclePBR]` | `vehiclePipe.cpp:1996-2040` | read-only in leak-audit-vehicle-render |
| `[VehLight]`, `[WheelSpec]`, `[VehPaint]`, `[VehGlass2]`, `[VehBlack]` | `vehiclePipe.cpp`, `vehicle_glass.cpp`, `vehicle_specular.cpp`, `vehicle_env.cpp` | audited (leak-audit-vehicle-render) |
| `[TreeAlphaBind]`, `[TreeAlphaCfg]`, `[Tree]`, `[TreeRoll]` | `treeWind.cpp:305-620` | **uncovered** (P1 #18) — harden before gating |
| `[CamSwap]` / mirror receipts | `mirrorPass.cpp`, `mirror_state.cpp`, `mirror_spans.cpp`, `mirror_gate.cpp` | audited (leak-audit-mirror) |
| `[ShadowState]`, `[LegacySync]` | `shadowContract.cpp:2345-2770`, `shadows.cpp`, `interior_shadows.cpp` | **uncovered** (P0 #3/#4/#5) — harden first |
| `[StateCoh]`, `[PipeState]`, `[StateBlockDesired]` | `pipeline_state.cpp` (audited); siblings `state_txn/sync/profiles/contract/zstate.cpp` **uncovered** (P0 #6) | harden family first |
| `[SfConsensus]`, `[SfFlushAddSum]`, `[SfFlushAddSample]`, `[SpriteQuad]`, `[FlushShieldReapply]` | `spriteflush_consensus.cpp`, `spriteFlushShield.cpp` (audited) | audited; sprite path hardened (particles O1 closed) |
| `[TexDbMiss]` | `texdb_detail.cpp`, `texdb_lookup.cpp` | audited (leak-audit-texdb) |
| `[PBR-Ambient]` | `pipeline_ambient.cpp` | audited (leak-audit-pipeline-shaders-lights) |
| `[PostFX]`, `[PostFX-REPORT]`, `[IVGrade]` | `postfx.cpp` (P0 uncovered), `postfx_receipts.cpp` (audited) | close `s_ivGradePS` note + harden `postfx.cpp` first |
| `[SkinMat]` | `skinNodeHook.cpp` | **uncovered** (P1 #19) |
| `[SMAA] Pass3 skipped`, `DrawVelocityBuffer ... NULL` | `postfx_smaa_pass.cpp`, `postfx_temporal.cpp` | audited |
| `[VEHICLE]`/`[BUILDING]` ZWRITE | `vehiclePipe.cpp`, `buildingPipe.cpp`, `zstate.cpp` | `zstate.cpp` uncovered (P0 #6) |
| `VEH[n]`/`[VEH]`/`[HANG]` | `diagnostics.cpp`, `crashhandler.cpp` | audited (leak-audit-diagnostics-crash) |
| `[gpu_part]` | `particles_gpu.cpp` | hardened (O1 closed) |
| `[FxPass]` | `postfx_fx_passes.cpp` | hardened |

---

## 5. Proposed mitigations (docs-only; none applied here)

1. **Widen PedAmbient window** 2000 → 5000 ms (`chars_ambient.cpp:157`) — ~300 → ~120 lines/10 min; re-run ped-ambient acceptance.
2. **Coalesce `[PedAmbientSum]`** — emit only when `n>0`, drop after N unchanged windows.
3. **Cap `[TACveh]` per-texture lines** — lower `TACVEH_PER_TEX`/`TACVEH_PER_TEX_MAX` or gate classification lines on `postfxDumpDebug`.
4. **Gate `pbrConstLog` on `postfxDumpDebug`** (matches Q21 acceptance wording).
5. **Unify the 5 s windows** — `[TACveh] summary`, `[TACvehSum]`, `[PBRConst] bld`, `[BldDedup]` → one combined `[LogSum]` line if cross-TU factoring is acceptable.
6. **Gate remaining high-volume tags on `diagLevel`** (CamSwap, TreeAlpha*, VehLight, WheelSpec, PBR-Ambient, PostFX, VehPaint/Glass2, SpriteQuad, FlushDraw, BldBlack/VehBlack, Ragdoll poll, ZWRITE receipts) — but only after their owner TU is hardened (§6).
7. **Close class-G receipts** — Q24 (`bldSplatTerrainOnly` default 0 → gate), Q26 (texalpha classifier CUTOUT vs building `backend` not fully wired, `next-lanes.md:1094`), Q27 (s3 sampler re-assert landed).
8. **Rebuild + deploy + stamp provenance** — the working tree carries untracked receipt rewrites (`chars_ambient.cpp`, `treeWind.cpp`) that the deployed binary (`d0886dd+1`) does not contain; without a rebuild, items 1–6 cannot be re-measured. Stamp git describe + dirty flag in the `skygfx build` line (`main.cpp:551-552`).
9. **Fix ring-tail snapshot** — `[HANG]` `.txt` is empty despite 405k lines; parse the hang dump and record `cutscene/menu/passId/sinceHb` fields.
10. **Cap VEH dump write rate** — 37 dumps for 190 events; clean 233 old dumps (12 MB) after keeping one sample.

---

## 6. Hardening prerequisite gate (do not gate receipts on these until audited)

Per `leak-audit-coverage-map.md` P0, these uncovered TUs own receipt-emitting or
state-owning paths and must be hardened before any flood cut lands on them:

| TU | LOC | Receipts owned | Why gate |
|---|---:|---|---|
| `src/render/pipelinecommon.cpp` | 156 | CreateShaders (every PBR backend), matrix/light upload | Highest fan-in; a stale handle/fail-create hits all pipes. |
| `src/render/postfx.cpp` | 352 | `ReleaseDefaultPoolResources`, `s_ivGradePS` not dropped | Reset/re-create release path for pooled PostFX resources. |
| `src/render/shadowContract.cpp` | 3,277 | `[LegacySync]`, `[CMP2]`, `[CMP2-POST]` | Largest render TU; owns RT/shader decisions. |
| `src/render/shadows.cpp` | 1,403 | shadow pass receipts | Sibling of audited `sunShadow.cpp`; depth/texture bind + SEH cleanup. |
| `src/render/interior_shadows.cpp` | 550 | interior shadow receipts | Extra RT/state bracket. |
| `state_txn.cpp`, `state_sync.cpp`, `state_profiles.cpp`, `statecontract.cpp`, `zstate.cpp` | 524/190/426/224/205 | `[StateCoh]`, `[PipeState]`, `[StateBlockDesired]`, `[ZState]`, ZWRITE receipts | State-balance defects are session-lifetime leaks. |
| `src/core/main_ped.cpp` | 625 | ped render receipts | Per-frame state pair. |
| `src/core/main.cpp` | 914 | DLL entry, hook install, `DLL_PROCESS_DETACH` | Teardown/handle policy owner. |

P1 (harden before gating, lower blast): `main_config.cpp`, `postfx_fx_helpers.cpp`,
`postfx_fx_post.cpp`, `postfx_colourfilter.cpp`, `postfx_colorcycle.cpp`,
`bld_shadow.cpp`, `bld_variants.cpp`, `motion_fx.cpp`, `env_probe.cpp`,
`vehicle_state.cpp`, `texalpha.cpp`, `transparency.cpp`, `PC_GrassRenderer.cpp`,
`treeWind.cpp`, `utilitynoise.cpp`, `skinNodeHook.cpp`, `shader_variants.cpp`.

---

## 7. Evidence index

- Census + minute table + top-40 tags: `docs/reports/run-0608-triage.md` §2.1–2.2.
- 06:08 triage report gap: `docs/plans/overnight-queue.md:29,300-301`.
- PedAmbient/TACveh/PBRConst cut: `docs/reports/free-log-flood-residual-analysis.md` §2–3.
- Landed status: `docs/MASTER-TODO.md:360,372`; `docs/reports/overnight-run-report.md:89-100,281-283,308-309,334-340`.
- Class-G open items: `docs/plans/next-lanes.md:1094`.
- Hardening findings: `docs/reports/hardening-building-group.md`,
  `hardening-particles-gpu.md`, `hardening-postfx-fx-passes.md`.
- Leak/refcount/fault-cleanup coverage: `docs/reports/leak-audit-coverage-map.md`,
  `docs/reports/free-leak-audit-coverage-map.md`.
- Sprite/decal/state anomalies: `run-0608-triage.md` §3.1–3.4, §4.
- VEH storm: `docs/reports/veh-av-renewed-rootcause.md`, `veh-av-dump-parse.md`.
- Hang: `run-0608-triage.md` §3.9.
- Tunables: `kPedAmbientWindowMs=2000` (`chars_ambient.cpp:157`),
  `TACVEH_*` (`vehicle_state.cpp:31-57`), `TAC_SUM_INTERVAL_MS=5000`
  (`texalpha.cpp:33`), `pbrConstLog` 10 s (`vehicle_state.cpp:801-802`),
  `bldConstLog` 5 s (`buildingPipe.cpp:3073+`), `BLD_DEDUP_WINDOW_MS=5000`
  (`bld_receipts.cpp:4-29`), `vehReceiptGate` (`vehiclePipe.cpp:1996-2040`).

Fix type: docs | Duration: 2026-12-24T12:13:38Z - 2026-12-24T12:17:02Z | Files: docs/reports/log-flood-residual-analysis.md