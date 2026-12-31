# SkyGFX Plus — Free Next Task Selection v2 (Docs-Only Lane)

## Objective
Rank the 10 highest-impact *remaining code* rows (not run-only probes/docs debt), with a dependency graph, next dispatch wave, blocker flags, and a leak/refcount/fault-cleanup hardening-pass brief. No code edits/builds.

## Findings

### Top 10 Highest-Impact Remaining Code Rows (Ranked)

1. **Row 3 — G1 NULL window/media globals guard (`0xC920D8`, `0xC17054`)**  
   - *Files:* `src/core/main_guards.cpp`, `src/core/main.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 3; `launch-failure-master.md` §2.1/§4 #1  
   - *Impact:* Highest-confidence crash class (23 dumps `+0x3480DB`); guard exists but was not installed in the 17:53 run.  
   - *Status:* Open code row (guard install + receipt).

2. **Row 4 — FAILFAST probe blind spot (`TERM only`)**  
   - *Files:* `src/core/crashhandler.cpp:443-448`  
   - *Evidence:* `docs/plans/next-lanes.md` row 4; `launch-failure-master.md` §3.2 #7  
   - *Impact:* Fail-fast deaths invisible without `TERM+FAILFAST`; needed to distinguish kills from hangs.  
   - *Status:* Open code row.

3. **Row 8 — Hang family D4 CV wait / D1 NtReadFile**  
   - *Files:* `src/render/postfx.cpp` (PostFX draws), `src/core/crashhandler.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 8; `launch-failure-master.md` §2.2  
   - *Impact:* Blocks on `SleepConditionVariableSRW` from `DrawFinalEffects` and `NtReadFile`; stability blocker.  
   - *Status:* Open code row (postfx slim now complete, so unblocked for edits).

4. **Row 88 — Shadow state latch/flush under RW3.6 deferred state**  
   - *Files:* `src/render/shadowContract.cpp` (`LegacySync_*`), `src/render/pipeline_state.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 88; 01:52-01:56 run `[CMP2]` 123/150 re-interpreted  
   - *Impact:* Decides whether shadow writes are swallowed or flushed; core to black ground blobs.  
   - *Status:* Open code row (doc row 92 landed).

5. **Row 89 — `pipeline_state` flush ordering vs `[StateCoh] alpha-exit restore!=pin`**  
   - *Files:* `src/render/pipeline_state.cpp:1255-1310`, `src/render/statecontract.cpp:313-327`  
   - *Evidence:* `docs/plans/next-lanes.md` row 89; `[StateCoh]` drift on `vtx/ref/fn`  
   - *Impact:* Alpha-exit restore/pin ordering; fixes L1/L2/L3 coherence drift.  
   - *Status:* Open code row (Q35/Q36 landed partially).

6. **Row 90 — Sprite producer attribution (`flush70CF20` 265k/5s, `maxSize=2338px`)**  
   - *Files:* `src/render/spriteFlushShield.cpp`, `src/core/main_lights.cpp`, `src/render/corona_draw.cpp`, `src/render/coronaShield.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 90; giant-triangle-origin report  
   - *Impact:* Names the producer of oversized quads and garbage `tf`; unblocks rows 28/29/50-53.  
   - *Status:* Open code row (bounded receipts landed; attribution unrun).

7. **Row 17 — Body-alpha classification (TAC + paint markers + c48.w)**  
   - *Files:* `src/render/vehiclePipe.cpp:2827-2829`, `src/render/vehicle_state.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 17; `vehicle-parity-deltas.md`  
   - *Impact:* See-through/dissolving body panels; visual correctness for vehicles.  
   - *Status:* In-flight code row (TACveh flood cut landed; classification still open).

8. **Row 43 — GTAIV building pipe black silhouette (legacy stage-0 / ambient)**  
   - *Files:* `src/render/buildingPipe.cpp`, `src/render/bld_material.cpp`, `src/render/pipeline_ambient.cpp`, `src/render/bld_variants.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 43; Dec 23 frames in `PIPELINE_GTAIV`  
   - *Impact:* Black building silhouettes in IV preset; ambient floor not reaching draw.  
   - *Status:* Open code row (ambient freeze landed; IV path still affected).

9. **Row 94 — RW3.6 epoch wrap: external epoch consumers**  
   - *Files:* `src/render/buildingPipe.cpp`, `src/core/main_scene.cpp`  
   - *Evidence:* `docs/plans/next-lanes.md` row 94; `leak-audit-pipelinestate.md`  
   - *Impact:* 32-bit epoch collision after wrap; robustness beyond single wrap fix.  
   - *Status:* Open code row.

10. **Row 95 — Detach/teardown residual cleanup gaps**  
    - *Files:* `src/core/main.cpp` (detach), `src/rw/normalmap.cpp`, `src/rw/defaultFuncs.cpp`, shader build skip list  
    - *Evidence:* `docs/plans/next-lanes.md` row 95; `overnight-run-report.md` §4/§7  
    - *Impact:* `diag_shutdown()` absent in detach; normalmap unregister gap; DNInstance decl leak; 15 shaders without IDR.  
    - *Status:* Open code/doc row.

### Dependency Graph (Simplified)

```
[Crash detection] Row3 (NULL guard) + Row4 (FAILFAST)  -> unblock crash triage
        |
[Hang stability] Row8 (D4/D1) -> depends on PostFX slim (DONE) / legacy-sync (done)
        |
[State coherence] Row89 (flush ordering) -> Row88 (shadow latch/flush) -> Row92 doc (DONE)
        |
[Shadow visual] Row88/89 -> Row44/45 (ground blobs) -> Rows 10/11/24/27 (probes)
        |
[Sprite visual] Row90 (producer attribution) -> Rows 50/51/52/53/29 (corona/sprite)
        |
[Vehicle visual] Row17 (body-alpha) -> Row98 (dxtA classifier, DONE) -> Row55/56 (magenta)
        |
[Building visual] Row43 (GTAIV pipe) -> pipeline_ambient freeze (DONE)
        |
[Robustness] Row94 (epoch wrap) -> Row92 doc (DONE)
        |
[Teardown] Row95 (detach gaps) -> independent
```

### In-Flight / Blocked Rows (Flagged)

- **Probe-only rows (no code change, need game run):** 10, 15, 24, 27, 29, 31, 64-67, 69-70, 72-76, 79-80, 81-82. Blocked on MP1-MP14 runs and user captures.
- **Doc/debt rows (no code change):** 93 (INI key-audit), 99 (build/probe confirmation partial).
- **Serialized files:** `shadowContract.cpp`, `buildingPipe.cpp`, `vehiclePipe.cpp`, `postfx.cpp` (slim complete) — dispatch at most one row per file per wave.

### Suggested Next Dispatch Wave

1. **Wave A (crash/stability, file-disjoint):** Row 3, Row 4, Row 8 (postfx serialized alone).  
2. **Wave B (state/shadow, serialized shadowContract):** Row 88 → then Row 89 (sequential, same file family).  
3. **Wave C (visual attribution):** Row 90 (sprite/corona) + Row 17 (vehicle body-alpha) in parallel (disjoint files).  
4. **Wave D (robustness):** Row 43 (building ambient/IV pipe) + Row 94 (epoch wrap) in parallel.  
5. **Wave E (teardown):** Row 95 (main.cpp detach + rw teardown).  

### Leak/Refcount/Fault-Cleanup Hardening Pass Brief

- **Suite size:** 26 reports (22 leak-audit + 3 hardening + 1 water-const-fix); all resolved in the 07:37-09:52Z waves.
- **Refcount/memoization:** `bldPbrTex` 32-slot `bldTexDesc` memoization (`buildingPipe.cpp:4244`); `BldMatSamp` dedupe key now includes `bias`; `bldPSProbeSphere` capped at 6 readbacks (`BLD_PS_READBACK_MAX=6`).
- **Fault cleanup:** `vehiclePipe_cleanup()` on all `vehIvFence*` fault exits; `postfx_dump_debug` state + `locked` flag + `pBits` guard; `RwFrameCreate` tracking with scissor + bind SEH + PS c0.
- **Hardening:** `bldConstLog` moved to 5s `GetTickCount` window; `bldDedupLog` wrap-safe 5s window; `bldSamplerGuardS3` re-asserts LINEAR/CLAMP + `MIPMAPLODBIAS`; `TexAlphaVerdict` CUTOUT arm for alpha-carrying formats with zero-alpha texels.
- **Residual:** No runtime leak/refcount observation exists for any hardening fix (all code-side; MP3/MP11 probes own verification).

## Status
- **Fix Type:** docs
- **Duration:** free-tier docs lane
- **Files:** `docs/reports/free-next-task-selection-v2.md`
- **No code edits/builds performed.**

FREE_TIER_OK
