# Perf audit — run 02:14 (pid 10216) — Mini-Team A consolidated

**Run:** ASI 2,735,104 B deployed 2026-12-26 02:11:15; session 02:14:04.905 → 02:15:39.738 (94.83 s), TERM code=0 (clean exit).
**Log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` — 6,457 lines / 1,011,558 B / 68.1 L/s / 10.7 KB/s.
**Evidence base:** this lane's log quantification + `docs/reports/perf-log-analyzer.md` (lane 11, FPS/memory/floods) + `docs/reports/envcube-cost-audit.md` (lane 12, cube cost model) + `docs/reports/live-capture.md` (screenshots). Read-only audit; no source changed.

---

## TL;DR

**The "performance is fucked" number: 46.5 fps average hides a 200 → 4–8 fps progressive collapse starting 02:14:42.4** (PostFX-REPORT frame deltas; min 3.76 fps at 02:15:02.9). Not stalls — **no gameplay gap ≥0.5 s exists**; this is a sustained-cost regression.

Three colliding causes, ranked:
1. **EnvCube capture is structurally ~7 world renders per call** (1×2D env + 6 faces), and its cadence gate is *always due* (renderFrame ticks thousands/s). It ran through the whole run — cheap in the cutscene (tiny scene list), ruinous once the open-world scene loaded. **Its PBR consumer is dead code** (`c46.z=0`, `vehiclePipe.cpp:3868`) — the 6 face renders currently serve glass only.
2. **Scene-complexity step at the knee**: `[BldSplat]`/`WallDepthSum` first fire 02:14:43.829 with `n=8008`, then 47k–179k per 5 s — the exact moment 195→25 fps. Second drop (25→15) coincides with `VehRefl ibl=0→1` at 02:14:46.879.
3. **Memory: stepwise growth, mostly explained** (lane 15 `startup-memory-audit.md`): no net RT/COM leak; first-13 s +184 MB = game/RW load + first-use PostFX RTs (velocity 7.9 MB, bloom 5.4 MB, water pair 15.8 MB) + EnvCube 3 MB one-time; **post-60 s flat** except a +12.9 MB step at 02:15:35.9. The earlier "+80 MB/min" slope (lane 11) covers the warmup+mid-run steps (32 s, 40 s), not a live leak. Residual cost: one real per-probe hit — `env_probe.cpp:90` alloc/free 256 KB SYSTEMMEM + `GetRenderTargetData` stall ×37/95 s.

**Progress receipts (real):** clean shutdown, bounded receipts all held their caps (PedDirect 128/160, PedAmbPin 32/32 one-shot bursts), lane 11's analyzer now pinpoints the knee to ±1 s from one log, lane 12's cost model explains the cube. The regression is now *localized*; it is not yet *fixed*.

---

## 1. Quantified timeline

| Phase | Window | Evidence |
|---|---|---|
| Startup / load | 02:14:04.9–22.5 | Gaps up to **2.583 s** (`CreateShaders`), texdb flood 296 L/s @02:14:13 (393 lines total), MemPress 66→308 MB. All 14 gaps ≥0.5 s live here + shutdown. |
| Cutscene warm | 02:14:23.3–42.4 | frame=1 @23.307. **128.65 fps** weighted (24–212). PedDirect burst 128 L in 0.27 s @23.2 (busiest second of run: 558 L). EnvCube created @23.241. Mem 358 MB by 26.8 (warmup end). |
| **Knee** | 02:14:42.4–43.9 | 195→154→**25.7 fps**. `[BldSplat]`/`WallDepthSum n=8008` onset **02:14:43.829**, n rises to 47k–179k/5 s, `BldSplatOvf suppressed` 4k–29k. |
| Slide | 02:14:44–52 | 25→15.5 (48.0)→10.5 (49.1)→9.4→6.7 fps. `VehRefl ibl=0→1` @46.879. |
| Bottom | 02:14:52–02:15:33 | Middle third **7.84 fps**, last third **8.37 fps**; min **3.76 fps** @02:15:02.9. Memory stepwise (load/first-use) per lane 15. |
| Partial recovery | 02:15:35–37 | 9.6→**14.2**→13.1 fps, coincident with a **+12.9 MB mem step** @02:15:35.884. |
| Shutdown | 02:15:38–39.7 | Orderly receipts, `[LogVol]`, 2× `[PROBE] TERM code=0`. No crash markers. |

**Gap analysis (adjacent log lines):** 6,454 timed gaps; median 0.0 s, mean 14.7 ms, p95 0.087 s; **0 gaps ≥0.5 s in gameplay**. Max 2.583 s (startup). So: no hitch spikes — sub-1.5 s hitches are masked by MemPress/SysDump keepalive and must be read from the FPS timeline instead.

**SysDump:** 60 lines, wall cadence med **1.503 s** (target 1.5), max 3.281 s (startup only). `t=` is a clean ms clock (dt/wall = 1.001 med). **`frame=` is garbage** — `RWSRCGLOBAL(renderFrame)` (diagnostics.cpp:318-321) is a 16-bit sub-pass counter: wraps (49898→6180), negative deltas, implied 0–14,741 "fps". Never use it; use `[PostFX-REPORT] frame=` (lane 11 tool already does).

**EnvCube windows:** 37 `capture ok` receipts, med **2.055 s** apart — **this is the 2 s `dbglog_throttle` (`skygfx.h:96`), NOT the capture cadence**. All capture receipts (`[EnvCube]`, `[EnvMap] sphere.luma`, `[NeoRender]`) are independently 2 s-throttled, so the true capture count is unmeasured (lane 12: gate `ENVMAP_UPDATE_INTERVAL=2` renderFrame ticks is due on **every** `RenderSphereReflections` call ≈ once per display frame).

---

## 2. Ranked subsystem cost suspects

| # | Suspect | Cost evidence | Verdict |
|---|---|---|---|
| 1 | **EnvCube 6-face capture + StretchRect snapshot** | Code-derived (lane 12): **7 world renders/call** (2D env + 6 faces × 3 CRenderer list walks = 21 list walks), 12 StretchRect (6 face copy + 6 live→snap), ~30 surface AddRef/Release pairs, per-face camera/transform/fog/sky state save-restore, + luma probe 256² `GetRenderTargetData` readback ~0.5/s (pipeline flush). Runs every call because the tick gate is vacuous. **Consumer dead for PBR paint** (`c46.z=0` @vehiclePipe.cpp:3868; only glass sets it @:3097) and gated off indoors (`cube=0` in 9/20 `[VehRefl]` receipts) — cost paid, product unused for long stretches. Scales with scene size → explains why it was survivable at 128 fps in the cutscene and catastrophic after the terrain scene loaded. | **Primary structural tax + collapse amplifier** |
| 2 | **Scene-complexity step / BldSplat path** | Knee 02:14:42.4→43.9 (195→25 fps) lands within 1 s of `[BldSplat]` onset 02:14:43.829; `WallDepthSum n` 8008 → 47k–179k/5 s; `BldSplatOvf suppressed` in the thousands. Either the detail-splat path is itself expensive per wall, or it marks the open-world scene loading (and #1 then multiplies its cost ×7). | **Collapse trigger — needs A/B bisect** |
| 3 | **Memory (growth vs leak)** | priv 66→455 MB total. Lane 11 measured +80 MB/min over 02:14:26.8–02:15:37.9; lane 15's finer read: **stepwise (32 s, 40 s, 50 s steps), flat after ~60 s, no net RT/COM leak** — warmup + first-use PostFX RTs + 3 MB cubes. VA 273→923 MB; +12.9 MB final step @02:15:35.884. | **Downgraded: load/first-use, not a leak; keep counters as verification** |
| 4 | **PostFX chain** (Radiosity, SSAO, colour filter MODERN, SSS blur, SMAA 3 passes, bloom, godrays, tonemap, IV grade, height fog, motion blur) | Code-derived (lane 13 `postfx-perf-audit.md`): Radiosity = 4 iters × (2× 2048×2048 5-tap blur + 2 full-frame flushes + composite) per frame, **no menu/cutscene gate**; UpdateFrontBuffer = 15 calls (9 full 1920x1080→2048x2048 blits + IVGrade + 2 SMAA copies) + 8 Radiosity flushes + ~30 camera flips/frame; SMAA 4 full-res multi-tap passes + 2 copies every frame **no IsGameInMenuOrPaused gate**; every 30th frame 3 full-res `GetRenderTargetData` readbacks + ~11–12 stage readbacks (each = 1920x1080 SYSTEMMEM alloc/create/free); heightFogEnable=1 enables a quarter-res depth prepass (quarter-depth swap + 2nd draw per PBR building mesh) even though HeightFog no longer samples depth; dead handles: ColorFilter_CrossMix (loaded, no dispatch consumer), DOFChain CSOs zero cost, DOF off. | **Major per-frame cost, unmeasured (needs [PerfSum] postfxMs)** |
| 5 | **Log I/O + floods** (lane 16 `log-misc-audit.md`) | Gameplay-only **62.3 L/s / 10.1 KB/s**; bursts 558 L/s @02:14:23, 332 L/s @02:14:43. Top sites: PBRBuilding 1,205 L/109 KB (`buildingPipe.cpp:3711`, draw-counter `%300`), texdb 392 L, VehiclePBR 214 L, PostFX 190 L, makePS/VS 173 L, ShadowState 156 L (`bld_shadow.cpp:118/146`), PedDirect 128 L, CopPaint 74 L/37 KB (`vehiclePipe.cpp:2282`), CMP2+CMP2-POST ~45 KB. (The `[LogVol]` misc-folding bug is tracked as row 9.) Write-through per line (diagnostics.cpp:547). | **Hitch/telemetry debt, not the slide** |
| 6 | **State sync floods** (LegacySync 50 L, MirrorPass 71 L, ShadowState 156 L, CMP2 53 L, CopPaint 74 L) | All bounded/changed-only; MirrorPass depth-scope snapshot per mirror attempt (`TypeOfMirror=0` all run = work with no mirror); LegacySync per-pass state compare. CPU small. | **Low — cap working as designed** |
| 7 | **[PedDirect]/[PedAmbPin] per-span work** | PedDirect 128 L in **0.266 s** (481 L/s burst) once @cutscene start, cap 160 held; PedAmbPin 32 L in 0.122 s once @02:14:48, cap held. One-shot bursts, not per-frame. | **Ruled out** |
| 8 | **Draw hotpath churn** (lane 14 `draw-hotpath-audit.md`) | `[VehPerf]` EnvPBR dedupe skips up to 786k VS / 1.5M tex per 10 s (~50–80k vehicle mesh draws/s); `[LegacySync]` ~450–600 reconciles/s; `spriteFlushShield` per-flush Capture/Replay in `src/render/spriteflush_state.cpp:85-236,464-646,597-606,277-291` (~82 COM reads + ~10 driver-cache flushes at capture, ~144 TSS writes at replay); `LegacySync_Reconcile` `src/render/shadowContract.cpp:2687-2691,2479-2524,2873-2875` (~41 device GetRenderState + unconditional stage-0 park/flush per decal pass call); per-mesh: vehicleEnvPBR sampler/cube/IBL/Forward churn (`vehiclePipe.cpp:3795,3826,3873`, s6 binds `3803-3814`/`3048-3059` even cube=NULL), glass per-mesh brackets/readbacks (`vehiclePipe.cpp:3157-3319`, `vehicle_glass.cpp:820-895`), per-mesh building sampler guard (`bldSamplerGuardS3`/`bldSetTexture` hit-path GetTexture + 64-key scan; `buildingPipe.cpp:4024/4028/4302`, `bld_material.cpp:472-492`, `bld_receipts.cpp:1785-1882`), per-mesh TAC restore flush (`buildingPipe.cpp:4667`), per-mesh GetTimecycleAmbientPBR (`vehiclePipe.cpp:3994/3418`), ~20 strstri scans per vehicle mesh (`vehicle_glass.cpp:628-781`), `TexAlpha_ClassifyEx` GetLevelDesc before cache (`texalpha.cpp:339-342`). | **High CPU/COM cost, scene-load dependent** |
| 9 | **`[LogVol]` misc folding bug** (lane 16) | `diagnostics.cpp:110-141` mis-attributes tagged lines as misc in the top5 receipt (my earlier "misc 946 KB" reading is this bug, not untagged spam). | **Telemetry bug** |
| 10 | **Config/loader hygiene** (lane 17 `config-audit-02h14.md`) | Unknown key `[SkyGfx] ragdollEnable = 1` (fires 2x/run) → add to kExternalKeys (`main_config.cpp:2710-2716`); `tonemapMinExposure=0.054` floored to 0.150 at `postfx_colourfilter_modern.cpp:350-351` (loader range [-0.5..0.5] vs consumer [0.15..1.0]) — unify; `dbglog_first()` 64-slot hash collisions → 9 startup receipts dropped ([PresetOwn], [IniOverride], [UISkin], [LegacyFaithful]); fresh-vs-live INI default drift; perf-risky live values: radiosity 4 passes @2048², SSAO 16 samples + 2 blur passes, SMAA 3 passes, bloom, god rays 20 taps; `pbrAmbientFloor` no clamp (`main_config.cpp:2171`). | **Config/loader bug** |

---

## 3. Leak / growth action list (cross-subsystem)

Steady-state: stepwise growth, **no net RT/COM leak** (lane 15 `startup-memory-audit.md`: post-60 s flat; the +12.9 MB step @02:15:35.884 co-occurs with fps recovery). Ranked residual attribution candidates (most→least likely alloc churn on the new paths):

1. **EnvCube/envmap resource churn** — `EnvCubeEnsure` retries `CreateCubeTexture` on **every capture** if creation ever failed (envmap.cpp:85-125, no failure latch); cubes are 2×6×256²×4 B = 3.0 MiB VRAM (envmap.cpp:45-54 clamps to 256 despite "prefer 128" comment); RT0/DS not restored after capture (envmap.cpp:764-782) can leave stale bindings.
2. **Luma probe** — `CreateOffscreenPlainSurface(256² SYSTEMMEM)` + `GetRenderTargetData` **created and freed per arm** (env_probe.cpp:86-93,131-148), ~0.5/s (37 in 95 s) — alloc/free churn + a GPU sync readback hitch each arm; lane 15 confirms no leak from this, it is a periodic stall.
3. **Per-object caches on the exploding object stream** — `PBRBuilding` per-object path (buildingPipe.cpp:3711) implies per-object work/caches; BldSplat variant table (bld_variants.cpp:43-95, bounded logs but check the unbounded side: detail variant lookups per wall).
4. **PostFX per-pass RT history** — SSAO temporal ping-pong R32F pair (postfx_temporal.cpp:250), SMAA history, radiosity; 1080p RT sets are 8–16 MB each. Re-verify no Reset/recreate churn (this run: `[RESET]` only at startup, no gameplay env churn — EnvMap receipts confirm cadence keys reset only in startup).
5. **texdb/MatRec classification caches** (load-heavy: 393 texdb L) — one-time-ish, low priority.

**Actions:** (a) add create/release counters for D3D resources (cubes, offscreen surfaces, RTs) into the next-run receipt (see §5); (b) A/B run with EnvCube disabled and watch the MemPress slope — if slope survives, move suspicion to (3)/(4); (c) latch `EnvCubeEnsure` failures (retry ≤ every 5 s); (d) cache the luma sysmem surface or drop the probe.

---

## 4. Prioritized fix list (targets for other lanes; file:line)

### P0 — kill the collapse
1. **EnvCube cadence + consumer gate** (envmap lane): gate capture on wall-clock/display-frame interval (100–150 ms) instead of `ENVMAP_UPDATE_INTERVAL=2` renderFrame ticks (envmap.cpp:138, 831-842, 675-678); add `!isIndoor` + consumer-present gate to `EnvCubeCapture` gates (envmap.cpp:667-671; cf. bind gates vehiclePipe.cpp:2827, 3803). Est. −75..−90% cube cost; 100% during interiors/car-free scenes. Full options table: `docs/reports/envcube-cost-audit.md` §4 (round-robin 1 face/update = −83%, 128² faces, direct-to-cube RT, drop snapshot cube).
2. **BldSplat knee bisect** (building lane): A/B disable the detail-splat path that fires at the knee (emission: bld_variants.cpp:43-95 `[BldSplat]`/`[BldSplatOvf]`, bld_receipts.cpp:1904; wall-depth summary buildingPipe.cpp:1049-1091) and re-measure the 02:14:42–52 window. Determine: splat cost per wall vs scene-load marker. If per-wall cost is real: budget/suppress detail variants at distance.
3. **Leak attribution + fix** (cross): §3 actions; deliver create/release counters before the next long run.

### P1 — remove dead/wasted work
4. **Decide the cube's fate for PBR paint**: `c46.z` forced 0 at vehiclePipe.cpp:3868 (only glass sets it :3097; shader gate `VehiclePBR_Modern.hlsl:623` `layerCfg.z`). Either wire it (visual fix, no perf win) or drop cube capture to glass-presence-gated (perf win: −6/7 of env renders when no glass on screen).
5. **PBRBuilding log flood**: remove or `dbglog_throttle` the per-object line at buildingPipe.cpp:3711 (1,205 L/72 s = 18.7% of the log).
6. **envFB clobber + RT restore bugs**: cube faces render into `envFB`, leaving level 0 = −Z face (envmap.cpp:745-746; mip ordering envmap.cpp:1315 vs :1477, leeds env_capture.cpp:486,532); restore RT0/DS/viewport at end of `EnvCubeCapture` (envmap.cpp:764-782).
7. **Luma probe**: drop or `dbglog_first`-only + cache the sysmem surface (env_probe.cpp:43-148; call sites envmap.cpp:1259, env_capture.cpp:482).

### P2 — telemetry hygiene
8. **SysDump `frame=`**: replace `diag_currentFrame()`'s `RWSRCGLOBAL(renderFrame)` (diagnostics.cpp:318-321, used at :957) with the PostFX report frame counter or a once-per-Present counter — the current field misleads every downstream tool.
9. **Cube capture counter** (§5) so the next run measures true capture rate instead of the 2 s-throttle illusion.
10. **texdb load flood** (296 L/s): already self-capping ("miss log full … suppressed"); leave unless it re-enters gameplay.

### P3 — postfx / hotpath / config cleanup (lanes 13, 14, 17)
Expected FPS gain order (rough): postfx readbacks+redundant passes (biggest per-frame ms), hotpath COM churn (moderate, scene-load dependent), log/misc/config hygiene (small, ongoing).

11. **Gate the postfx chain on game state** (postfx lane; lane 13): Radiosity (4 iters × 2×2048² 5-tap blur + 2 full-frame flushes + composite), SMAA (4 full-res passes + 2 copies), UpdateFrontBuffer (15 calls incl. 9 full 1920×1080→2048×2048 blits + ~30 camera flips/frame) all run in cutscenes/menus; add the IsGameInMenuOrPaused gate (cf. SMAA temporal "frozen" gating). Also: heightFogEnable=1 enables quarter-res depth prepass (quarter-depth swap + 2nd draw per PBR building mesh) though [HeightFog] depth src=none — disable (height fog depth prepass removal target).
12. **Reduce postfx readbacks** (postfx lane): every 30th in-world frame 3 full-res GetRenderTargetData+LockRect readbacks + ~11–12 stage readbacks per due frame until the 16-line [WfStage] budget is spent — each creates/frees a 1920×1080 SYSTEMMEM surface. Gate to debug (`postfxDumpDebug=0` currently still emits two).
13. **Hotpath per-mesh churn** (draw lane, `draw-hotpath-audit.md`): spriteFlushShield per-flush Capture/Replay (`spriteflush_state.cpp:85-236,464-646,597-606,277-291`: ~82 COM reads + ~10 driver-cache flushes at capture, ~144 TSS writes at replay per flush); `LegacySync_Reconcile` (~41 device GetRenderState + unconditional stage-0 park/flush per decal pass; `shadowContract.cpp:2687-2691,2479-2524,2873-2875`); vehicleEnvPBR per-mesh churn even with cube=NULL (`vehiclePipe.cpp:3795,3826,3873`, s6 binds `3803-3814`/`3048-3059`); receipt gates doing device work before arming (`vehiclePipe.cpp:4118-4140`, `3116-3127`); per-mesh building sampler guard (`bldSamplerGuardS3`/`bldSetTexture` hit-path GetTexture + 64-key scan; `buildingPipe.cpp:4024/4028/4302`, `bld_material.cpp:472-492`, `bld_receipts.cpp:1785-1882`); per-mesh TAC restore flush (`buildingPipe.cpp:4667`); per-mesh GetTimecycleAmbientPBR (`vehiclePipe.cpp:3994/3418`); glass per-mesh brackets/readbacks (`vehiclePipe.cpp:3157-3319`, `vehicle_glass.cpp:820-895`); ~20 strstri scans per vehicle mesh (`vehicle_glass.cpp:628-781`); `TexAlpha_ClassifyEx` GetLevelDesc before cache (`texalpha.cpp:339-342`). Also fix the `[VehPerf]` dedupe skips (up to 786k VS / 1.5M tex per 10 s) by making the dedupe key tighter.

---

## 5. Measurement plan for next run (bounded, no flood)

Keep the existing doctrine: bounded receipts held up this run (PedDirect/PedAmbPin caps worked). Add **exactly one aggregate line** and counters — not more per-frame logs:

1. **`[PerfSum]` 1 line per SysDump tick (1.5 s)** emitted from `diag_sysDumpTick` (diagnostics.cpp:947-1080) with QPC-accumulated buckets since last emit:
   `frames=<n> fps=<f> fAvg=<ms> fWorst=<ms> envCap=<n> envMs=<ms> postfxMs=<ms> logBytes=<n> privK=<k>`.
   Brackets: `EnvCubeCapture` (envmap.cpp:665), `ColourFilter_switch` postfx chain entry (postfx.cpp), frame end hook. ~200 B/1.5 s.
2. **EnvCube capture counter** — increment a static in `EnvCubeCapture` (envmap.cpp:783 replaces/augments the throttled line); report via `[PerfSum]`. Kills the "37 captures" illusion.
3. **Resource create/release counters** (cube/RT/offscreen, §3) — two integers in `[PerfSum]`; slope = leak proof.
4. **Run the lane-11 analyzer every run**: `python tools/perf_log_analyze.py --json <out> --since HH:MM --until HH:MM`; the thirds/timeline output is already the right shape for A/B.
5. **A/B matrix (60 s, same route, 4 runs)**: baseline / EnvCube off / BldSplat path off / both off. Compare FPS thirds + MemPress slope + `envCap` count. This isolates suspects 1/2/3 in one evening.
6. Optional next: D3D9 event queries around the postfx passes if `[PerfSum] postfxMs` shows the chain dominating.

---

## 6. What "progress" looks like in this run

- Clean TERM, no crash indicators; bounded receipts all held caps (no receipt floods).
- One log is now enough to localize the regression to ±1 s (analyzer) and to price the cube (cost audit).
- Remaining gap: the fixes above have not landed, and per-pass postfx cost is still unmeasured. Next run should carry `[PerfSum]` + the A/B matrix.

---

Fix type: audit | Duration: 2026-12-26T02:18Z–02:23Z | Files: docs/reports/perf-02h14-audit.md
