# Residual log-flood analysis — TACveh / PBRConst / PedAmbient (free-tier docs lane)

Lane: free-tier docs-only. Write scope: this file only. No code edits, no build,
no launch. Tree read at 2026-12-24 11:12 UTC. All line numbers re-grepped in this lane
against the current working tree unless cited from a report.

---

## 0. TL;DR

- The **06:08Z census** (54.6 MB / 405k lines in 9.3 min, ~710 lines/s) was
  dominated by `[PedAmbient]` (**222,255 lines, 54.9 %**) with `[TACveh]` 27k and
  `[PBRConst]` 18k next (`docs/reports/overnight-run-report.md:84-87`). The
  referenced `docs/reports/run-0608-triage.md` **does not exist on disk** — the
  census lives in `docs/plans/overnight-queue.md:26-29` and the overnight report;
  that gap is logged at `overnight-queue.md:29,300-301`.
- The flood for these three tags was cut by code-only lanes Q12 (PedAmbient),
  Q16/Q21 (TACveh/PBRConst v2), Q20 (building PBRConst) and Q14 (BldDedup) — all
  landed by 09:52Z (`docs/MASTER-TODO.md:360,372`; `overnight-run-report.md:89-100,334-340`).
- **What remains is bounded, not zero**: each tag now emits at a fixed time cadence
  (PedAmbient 2 s window; TACvehSum 5 s; PBRConst veh 10 s; PBRConst bld 5 s; BldDedup
  5 s). Post-cut volume has **never been measured** — only a game run (MP11) can
  confirm it (`overnight-run-report.md:97-100,308-309`).
- **Likely remaining mitigations** are window/gate tuning only (no semantics change):
  widen the 2 s PedAmbient window, cap `[PedAmbientSum]`, gate `pbrConstLog` on
  `postfxDumpDebug`, and close the class-G receipts (Q24/Q26/Q27) already in the
  tree. None has been applied in this lane.

---

## 1. 06:08 triage (the census)

Source: `overnight-queue.md:26-29,138-140`; `overnight-run-report.md:82-100`.
`docs/reports/run-0608-triage.md` is **absent** at 06:10Z and 11:12Z.

Census baseline (06:08Z, 54.6 MB / 405k lines / 9.3 min, ~710 lines/s):

| tag | lines | share | note |
|---|---|---|---|
| `[PedAmbient]` | 222,255 | 54.9 % | dominant; per-span, keyed on the alternating `in` |
| `[TACveh]` | ~27,000 | 6.7 % | v1 printed 26,943 lines in 9 min (`vehicle_state.cpp:33-34`) |
| `[VehiclePBR]` | ~21,000 | — | not this lane's tag (Q19) |
| `[PBRConst]` | ~18,000 | 4.4 % | half building (`bldConstLog`), half vehicle (`pbrConstLog`) |
| `[BldDedup]` | ~15,000 | — | Q14 |
| `[WallDepth]` | ~11,500 | — | Q20 |
| `[TreeAlphaCfg]` | ~8,200 | — | Q13 |
| `[TreeAlphaBind]` | ~4,500 | — | Q13 |

The triage conclusion recorded in `overnight-run-report.md:97-100` is that the
06:05 volume peak (11 FPS overview) was attributable to logging itself; no
post-change measurement exists — that is morning probe MP11 (`overnight-queue.md:288`).

---

## 2. What the landed cuts already do (current tree)

### 2.1 `[PedAmbient]` / `[PedAmbientSum]` (Q12 — landed)

`src/entities/chars_ambient.cpp`:
- `:146-157` — emission budget: **ONE line per `kPedAmbientWindowMs` window**
  (plus one at the first span) → at most ~300 lines / 10 min regardless of ped count.
- `:157` — `static const double kPedAmbientWindowMs = 2000.0;` (2 s window).
- `:257-264` — change test keys on `out` / `frozen` / `src`, **not on `in`**
  (the per-span `pAmbient` alternation that fired 222k lines is no longer a trigger);
  window gate `(now - s_pedAmbientLastEmitMs) >= kPedAmbientWindowMs`.
- `:265-275` — `[PedAmbient]` change receipt (only when the changed branch fires).
- `:276-285` — else `[PedAmbientSum]` summary (span count, in/out min..max,
  distinct in/out, flips).
- `:427` — a second `dbglog_throttle("ped_amb_shared")` gate keeps the
  `[PedAmb]` block to the 2 s throttle.

Net: the 222k/9 min top tag is reduced to ~300 lines/10 min.

### 2.2 `[TACveh]` / `[TACvehSum]` (Q16/Q21 v2 — landed 07:13-07:14Z)

`src/render/vehicle_state.cpp`:
- `:31-57` — v2 budget comment + enum: `TACVEH_PER_TEX=3` (first lines per distinct
  texture name), `TACVEH_PER_VERDICT=2`, `TACVEH_PER_TEX_MAX=6` (hard cap incl.
  verdict-change reprints), `TACVEH_NAME_CAP=256`, `TACVEH_COLL_FIRST=16` (collisions
  per process), `TACVEH_SUMMARY_MS=5000`.
- `:90-120` — `tacVehClassWant()`: run-bounded per-texture/per-verdict classification.
- `:124-140` — one `[TACveh] summary … class_logged/suppressed, coll_logged/suppressed`
  per ~5 s window, only when there was traffic.
- `:162,165,183` — the actual classification / collision `dbglog` lines (v1 format
  preserved).

`src/render/texalpha.cpp`:
- `:23-95` — `[TACvehSum] draws/hits/miss/evict/unique` one line per ~5 s window
  (`:33` `TAC_SUM_INTERVAL_MS = 5000`, `:87` emit), only when traffic happened.
- `:50-59` — set-index hash mix (fixes the ~30 % cache thrash that fed collisions).
- `:97-140` — `[TacClass]` one line per distinct texture name (cap 64/run).

### 2.3 `[PBRConst]` (Q20/Q21 — landed)

`src/render/vehicle_state.cpp:790-809` — `pbrConstLog`:
- `:801-802` — **one line per ~10 s window per tag** (`now - s_lastMs < 10000.0` returns).
- `:804-805` — silent when both uploads and reused are 0.
- `:806-807` — emits `[PBRConst] <tag> frame= blocks_uploaded= blocks_reused=`
  (window totals; field names unchanged for grep parity).
- Note: the Q21 acceptance called for the line to be gated on `postfxDumpDebug`; the
  landed `pbrConstLog` is time-windowed but **not** explicitly `postfxDumpDebug`-gated
  (only ~6 lines/10 min per tag now, so the gate is optional).

`src/render/buildingPipe.cpp:3073-…` — `bldConstLog` moved to a 5 s `GetTickCount`
window (Q20 DONE 07:41Z per `MASTER-TODO.md:360` and `overnight-run-report.md:334-340`);
the `% 600` call-counter form is gone (`grep "% 600"` in `buildingPipe.cpp` = 0).

### 2.4 adjacent cuts that feed the same census

`src/render/bld_receipts.cpp:4-29` — `bldDedupLog` is now a 5 s `GetTickCount`
wrap-safe window (`BLD_DEDUP_WINDOW_MS=5000`), silent unless a counter moved, counters
zeroed on emit (Q14 DONE 09:52Z).

---

## 3. What the residual flood is now

After the above cuts, the **per-run** volume from the three tags is structurally
bounded:

| tag | cadence now | hard source | approx. ceiling (10 min) |
|---|---|---|---|
| `[PedAmbient]` / `[PedAmbientSum]` | 1 line per 2 s window | `chars_ambient.cpp:146-157,262` | ~300 |
| `[TACveh]` class lines | run-bounded per texture + verdict change | `vehicle_state.cpp:48-57,90-120` | bounded by distinct textures (≤256 names × 6, practically far fewer) |
| `[TACveh] summary` | 1 per ~5 s window | `vehicle_state.cpp:124-140` | ~120 |
| `[TACvehSum]` | 1 per ~5 s window | `texalpha.cpp:33,87` | ~120 |
| `[PBRConst]` (vehicle) | 1 per ~10 s window per tag | `vehicle_state.cpp:801-807` | ~60 per tag |
| `[PBRConst]` (building) | 5 s `GetTickCount` window | `buildingPipe.cpp:3073+` | ~120 |
| `[BldDedup]` | 5 s window, only on counter move | `bld_receipts.cpp:4-29` | ~120 |

Residual risk / open edges:

1. **Unmeasured on the post-cut build.** The 09:51Z ASI (2,948,608 bytes) has not
   been run; the post-cut log volume and FPS are only a morning probe (MP11,
   `overnight-queue.md:288`; `overnight-run-report.md:97-100,281-283,308-309`).
2. **`[TACveh]` per-texture carve-out.** The run-bounded classification still prints
   up to `TACVEH_PER_TEX=3` lines per distinct texture name plus verdict-change
   reprints up to `TACVEH_PER_TEX_MAX=6`; in a scene with many distinct car textures
   this is the only unbounded-ish remaining leg of these three tags
   (`vehicle_state.cpp:51-54`).
3. **`[PedAmbient]` 2 s window is front-loaded at first span** (`chars_ambient.cpp:146-147`)
   and still reprints on any out/frozen/src transition inside a window — a
   weather/interior transition can emit back-to-back window lines.
4. **`[PBRConst]` vehicle not `postfxDumpDebug`-gated** (see §2.3) — minor (~6/10 min/tag).
5. **Class-G receipt reservoirs not in this census** but still open in the board:
   Q24 (`bldSplatTerrainOnly` authored but **default 0** = no gate yet), Q26 (`texalpha`
   classifier now CUTOUT for alpha-carrying zero-alpha, but building policy
   `backend` not fully wired per `next-lanes.md:1094`), Q27 (`bld_material.cpp`
   s3 sampler re-assert). These are quality/attribution items, not flood emitters.

---

## 4. Likely mitigations (if MP11 shows residual volume is still too high)

Docs-only proposals; none is applied in this lane.

1. **Widen the PedAmbient window** — `kPedAmbientWindowMs` 2000 → 5000
   (`chars_ambient.cpp:157`) cuts ~300 → ~120 lines/10 min and still preserves the
   change-only `[PedAmbient]` receipt. Requires re-running the ped-ambient acceptance
   (one `out=` per frame; distinct `out=` per frame == 1).
2. **Coalesce `[PedAmbientSum]`** — emit the summary only when `n>0` and at most one
   per window (already one/window); optionally drop it when no change for N windows.
3. **Cap `[TACveh]` per-texture lines more aggressively or move to sample-only** —
   lower `TACVEH_PER_TEX` / `TACVEH_PER_TEX_MAX` or emit classification lines only
   on `postfxDumpDebug` (they are diagnostic receipts, not render inputs).
4. **Gate `pbrConstLog` on `postfxDumpDebug`** — matches the Q21 acceptance wording
   and silences the tag in normal runs.
5. **Unify the 5 s windows** — `[TACveh] summary`, `[TACvehSum]`, `[PBRConst] bld`,
   `[BldDedup]` all already share a ~5 s cadence; one combined `[LogSum]` line could
   replace four, if cross-TU factoring is acceptable.
6. **Close class-G receipts** — land Q24 (gate default) / Q26 wiring so the new
   `[TacClass]` / `[BldSplat]` receipts do not add a second wave of lines after the
   flood cuts (`next-lanes.md:1094`).

---

## 5. Evidence index

- Census: `docs/plans/overnight-queue.md:26-29,138-140`; `docs/reports/overnight-run-report.md:82-100`.
- 06:08 triage report gap: `overnight-queue.md:29,300-301`.
- PedAmbient cut: `src/entities/chars_ambient.cpp:146-157,157,262-285`.
- TACveh v2: `src/render/vehicle_state.cpp:31-57,90-120,124-140,162,165,183`;
  `src/render/texalpha.cpp:23-95,50-59,97-140`.
- PBRConst vehicle: `src/render/vehicle_state.cpp:790-809`.
- PBRConst building: `src/render/buildingPipe.cpp:3073-…`.
- BldDedup: `src/render/bld_receipts.cpp:4-29`.
- Landed status: `docs/MASTER-TODO.md:360,372`; `docs/reports/overnight-run-report.md:89-100,281-283,308-309,334-340`.
- Open class-G: `docs/plans/next-lanes.md:1094`.

FREE_TIER_OK
