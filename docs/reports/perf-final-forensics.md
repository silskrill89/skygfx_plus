# Perf final forensics — session pid 4984 (2026-12-27 01:40:36 → 01:55:41)

## Lane objective / scope
- **Objective:** parse `[PostFX-REPORT] frame=` deltas from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (16,375,058 B, 149,385 lines), build the fps curve / stall list, quantify the radiosity P0 fault storm and every remaining churn counter, verify already-fixed receipts, rank remaining perf sinks with cheapest next wins.
- **Read-only:** only this report written. No source/shader/INI edits, no build, no taskkill, no `E:\games` writes.
- **Session receipts:** log line 2 `[SESSION] === skygfx run 2026-12-27 01:40:36 pid=4984`; build line 4 `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`; clean exit line 149374/149385 `[PROBE] TERM code=0x00000000`; teardown lines 149375–149384; final `[LogVol]` line 149384 `904.625s lines=149381 bytes=16374381 linesPerSec=165 bytesPerSec=18100`.
- **Deployed binary:** `E:\games\gtasa_skygfx_plus\skygfx.asi` mtime 2026-12-27 01:38. The CameraScope fix in `src/render/postfx_radiosity.cpp` (mtime 01:59, untracked / not built; `cl /Zs` EXIT:0 per `docs/reports/perf-radiosity-pingpong.md:107-110`) is **not** in the running binary — proven by 0 `[RadComp]` lines and 23,567 `composite RT bind failed` lines in this log.

## Headline / ranked result
1. **#1 remaining sink — radiosity P0 fault storm (fix already in source, unbuilt).** 23,567 failed frames (≈100% of gameplay frames 01:41:54.475→01:55:36.889), 47,134 first-chance `0xC0000005` faults (2/frame: `radiosity_shader_composite_rt` + `radiosity_shader_rt_restore`, raster `07EFF0C8`), **117,939 log lines (78.9% of all lines) / 11.07 MB (67.6% of the entire 16.37 MB log)**, log at **97.6% of the 16 MiB `DIAG_LOG_SIZE_CAP`**. The deployed build aborts at iteration 0 after 2 full-res 2048² blur draws, so **all radiosity output is discarded and both RT binds fault on every frame**.
2. **#2 — working radiosity GPU cost once rebuilt** (config-first: `skygfx.ini` `radiosityRenderPasses = 4` → 2/1, or `doRadiosity = 0`): the fixed pass runs 4 iterations × (2× 2048² blur + 1× 1080p composite) + 4 camera reopens/frame, vs the broken build's 2 blur draws and 0 composites.
3. **#3 — late-session scene/weather load** (not a stall; not storm-driven): gameplay fps falls 59.6 → 46.1 → 37.7 → **17.6 fps avg** across the session, with a sustained 12–15 fps phase 01:53:30–01:55:21 and dips to 6.3–7.0 fps at 01:54:47–49 / 01:55:07–09. Storm rate is constant (~1 failed frame/frame) through both 59.6 fps and 17.6 fps phases, so the storm does **not** explain the collapse. Coincides with weather 2→14→15 (countryside) and game clock 14:23→15:50; churn counters are flat/lower in the slow phase.
4. **#4 — remaining log/receipt churn (non-storm):** `[VehSun]` flood 01:45–01:46 (2,643 + 685 lines/min; 409/s peak at 01:45:47; only 9 unique bodies), plus `ShadowState` 1,335, `FlushShieldReapply` 1,460, `CopPaint` 591, `CMP2`+`CMP2-POST` 660, `Overcast` 747, `PipeLights` 623 lines. Total non-storm volume is only 5.31 MB / ~31.5k lines (5.9 KB/s).
5. **#5 — memory growth:** priv 66.5 MB → 623.7 MB (+557 MB over 15 min), ws 55 MB → 520 MB, `maxFree` 1,226,176K → 474,816K. Not fps-correlated inside this 15-min run (fps recovered mid-session while priv kept rising); long-session risk, monitor/audit later.

### Conflict with dispatch premise (flagged)
The dispatch states the storm's removal is the #1 predicted win / expects a post-rebuild fps improvement. Evidence here: the storm's **CPU/SEH/log** cost is real and deterministic (2 AV dispatches + 5 synchronous write-through `WriteFile` calls per frame ≈ 0.04–0.18 ms/frame) but it is **not** the cause of the 12–15 fps late collapse (fault rate is ~1/frame even in the 59.6 fps phase), and rebuilding with the current INI (`radiosityRenderPasses = 4`) **re-enables** the radiosity GPU chain (6 extra 2048² blur draws + 4 1080p composites + 4 camera reopens per frame vs the broken build's 2 blur draws). Net fps after rebuild with INI unchanged is therefore expected roughly flat to slightly lower; the designed ping-pong saving (1.0–2.5 ms) is versus the old blit-based build, not versus this abort-at-iter-0 build. Realizing a visible fps win requires the rebuild **plus** config-first `radiosityRenderPasses` 4→2/1 (or radiosity off). Details in §6.

---

## 1. FPS curve (`[PostFX-REPORT] frame=`, 1 Hz throttle)
- 615 report lines (lines 1237→149323), frame=1 at 01:40:58.540 → frame=33021 at 01:55:36.375; **614 deltas**. Session duration 904.625 s → 36.5 fps overall incl. load + 187 s minimized gap (PostFX frame counter; final RW renderFrame = 38,227 per `[SysDump]` line 149376).
- Phase table (report intervals with dt < 1.5 s; gaps isolated separately in §2):

| window | mean fps | notes |
|---|---|---|
| 01:40:58–01:41:54 | 252 → 365 → 32 (load/menu) | uncapped/loading; frames 1→9,464; `[RadPost] path=skip reason=cutscene-sticky` ×5 (lines 1247, 1608, 2248, 2864, 3233) hold radiosity off |
| 01:41:54–01:44:00 | **59.6** (92 s, 91 reports) | gameplay start; storm active on every frame |
| 01:44:00–01:48:15 | **46.1** (248 s, 244 reports) | |
| 01:51:22–01:53:30 | **37.7** (125 s, 123 reports) | after 187 s minimized gap |
| 01:53:30–01:55:21 | **17.6** (91 s, 88 reports) | weather 2→14→15, clock 14:23→15:50; sustained 12–15 fps, dips 6.3–7.0 |

- Stable gameplay aggregate (546 intervals, 555.6 s, 23,200 frames, dt<1.5 s): **mean 41.76 fps, median 37.7, p10 13.9, p25 24.7, p75 53.6, p90 73.7, min 6.3 (01:54:47.664→48.780, 7 frames), max 116.5**.
- `[PostFX-REPORT]` frame deltas never fell to ≤3 frames in any non-gap interval (0 intervals with df≤3); there are no frozen-frame reports — the wild "stalls" in this session are report/hang gaps ending in `[SMAA] SKIP: paused/menu` or focus loss.

## 2. Stalls / dips (timestamps)
**All long gaps end in a pause/menu receipt or focus loss; none are render-thread stalls** (contrast with the prior `Renewed120` second-chance stall class, now fixed — see §4 VEH).

| gap (wall) | duration | frames advanced | fps | classification / evidence |
|---|---|---|---|---|
| 01:41:44.530 → 01:41:54.475 | 9.95 s | 4 | 0.4 | menu/pause; `[SMAA] SKIP paused/menu` line 3483 at 01:41:53.460 |
| 01:42:10.739 → 01:42:17.468 | 6.73 s | 2 | 0.3 | paused/menu; line 7421 at 01:42:16.758 |
| 01:42:36.625 → 01:43:01.219 | 24.59 s | 45 | 1.8 | focus loss; `[HANG] suppressed reason=focus` line 12969 at 01:42:52.832; line 12973 at 01:43:00.716 |
| 01:48:15.200 → 01:51:22.816 | **187.62 s** | 4 | 0.0 | minimized/away; line 106929 `SKIP paused/menu` at 01:51:22.172 (log silent 186.8 s) |
| 01:53:46.217 → 01:53:53.402 | 7.19 s | 5 | 0.7 | paused/menu; line 138991 at 01:53:52.761 |
| 01:42:10 gap, 01:46:30.502 → 01:46:34.280 | 3.78 s | 18 | 4.8 | paused/menu; line 83769 at 01:46:33.600 |
| 01:52:33.752 → 01:52:36.674 | 2.92 s | 13 | 4.4 | paused/menu; line 124473 at 01:52:36.117 |
| 01:54:13.807 → 01:54:17.590 | 3.78 s | 14 | 3.7 | paused/menu; line 141721 at 01:54:16.788 |
| 01:53:34.720 → 01:53:37.091 | 2.37 s | 4 | 1.7 | paused/menu; line 136541 at 01:53:36.423 |
| 01:55:20.930 → 01:55:27.024 | 6.09 s | 5 | 0.8 | paused/menu; line 148195 at 01:55:26.465 |
| 01:41:22.409 → 01:41:54.475 | 32.07 s | (radiosity gated) | — | cutscene-sticky gate (`[RadPost] path=skip`); first storm fault is the single frame at 01:41:22.409 before the gate re-closed |
| 01:53:53.402 → 01:53:56.278 | 2.88 s | 5 | 1.7 | residual menu-transition gap (prior `SKIP` 01:53:52.761; no stall indicators) |
| 01:55:36.889 → 01:55:41.606 | 4.72 s | — | — | clean teardown (`TERM code=0`, lines 149374–149385) |

- Per-frame timestamp gaps from the 23,567 storm frames confirm the same picture: median frame interval 0.019 s (p90 0.044 s); only **14 gaps > 0.3 s**, each matching the table above; **43 gaps > 0.15 s**. No gameplay stall without a pause/menu/focus boundary.
- **Real dips (not stalls):** 71 report intervals with fps < 15 (dt<1.5 s): 01:46:29–01:46:47 (10–12 fps), 01:47:48–49 (14.6), 01:48:06–11 (12–14), then the long collapse **01:54:04.50–01:55:20.93** (mostly 12–15 fps, troughs 6.3 at 01:54:47.7, 6.3–8.4 at 01:54:48–52, 6.7–7.0 at 01:55:07.5–09.6).
- Correlates of the late collapse: `[SysDump]` weather `wx=2/2` until 01:53:08 → `wx=2/14@0.17` 01:53:20 → `wx=14/15` 01:54:36 → `wx=15/9` 01:55:33, clock 13:57→16:06; `area=0 int=0 cut=0` throughout. Churn counters are **not** elevated in the collapse (see §3: `SfFlushAddSum` forced 1,895 → 662/min; `BldSplatOvf` 176k → 79k/min; `Env2D`/`ShadowState`/`PipeLights` flat). → scene/GPU-bound, not storm/log-bound.

## 3. Dominant cost — radiosity P0 fault storm (quantified)
**Evidence (exact):**
- `Radiosity_shader: composite RT bind failed - pass skipped`: **23,567 lines**, first `[01:41:22.409]` line 2505 (frame ≈7,429), continuous from `[01:41:54.475]` line 3653, last `[01:55:36.889]` line 149371.
- `[GUARD] guardedSetRT: FAULT … code=0xC0000005 raster=07EFF0C8`: **47,134 lines** = exactly `2 × 23,567`:
  - `phase=radiosity_shader_composite_rt`: 23,567 (e.g. lines 2504, 149369)
  - `phase=radiosity_shader_rt_restore`: 23,567 (e.g. lines 2507, 149372)
  - 0 other guardedSetRT phases, 0 blur-V/blur-H bind failures (`blur V/H RT bind failed` grep = 0).
- `[SEQ n FRAME f] GUARD-FAULT eip=007F9ECB phase= depth=1` (no timestamp): 47,134 (plus 106 VEH AV, §4) = `SEQ 47,240` in final `[LogVol]`.
- Failed frames vs gameplay frames: report frames 9,464 @01:41:54.475 → 33,021 @01:55:36.375 = **23,557 frames**; failures after the first = 23,566 → **≈1 failure per rendered frame (100% of gameplay frames; 23,567 failed frames total)**. `[RadOut] path=PS … iter=4 wsum=1.875 … work=2048x2048` emitted 63× (throttled, lines 2502→148332) with `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 … passes=2` throughout.
- **What the deployed build actually executes per frame:** because there is exactly 1 composite fault + 1 restore fault per frame (not 4 composite faults), the pre-repair loop aborts at **iteration 0** after V blur (workA) + H blur (workB) — **2 full-screen 2048² blur draws per frame whose result is never composited or shown; `UpdateFrontBuffer()` skipped (`aborted`)**. Radiosity contributes 0 to the image all session; the full intended pass (4 iterations) does not run.
- **Log share:** storm lines = 47,134 GUARD + 47,134 SEQ (of 47,240) + 23,565 `Radiosity_shader` (LogVol count; grep 23,567) ≈ **117,833–117,939 lines = 78.9% of 149,381**; bytes per final `[LogVol]` = GUARD 5,938,884 + SEQ 3,029,650 + Radiosity_shader 2,097,285 = **11,065,819 B = 67.6% of 16,374,381 B**. Disk size 16,375,058 B = **97.6% of the 16 MiB cap (`DIAG_LOG_SIZE_CAP = 16ull*1024*1024`, `src/core/diagnostics.cpp:95`)** — the storm was about to latch the log cap (~24k more lines).
- **Per-frame SEH/handling cost (mechanism, `src/render/pipelinecommon.cpp:80-104`, `src/core/diagnostics.cpp:1312-1356`, `:209-275`, `:422-445`):** each fault runs
  1. VEH `diag_crashHandler` (InterlockedIncrement + `snprintf` + durable `diag_ringPut` → `diag_ringPersistTry` → `WriteFile` of the `[SEQ …] GUARD-FAULT` line);
  2. SEH unwind to `guardedSetRT` `__except` → `dbglog([GUARD] … FAULT …)` → `GetLocalTime` + `vsnprintf` + ring + `diag_logWrite` under critical section → `WriteFile` (+ 1 s `FlushFileBuffers` cadence, `DIAG_LOG_FLUSH_MS=1000` `diagnostics.cpp:56`);
  3. caller `dbglog("Radiosity_shader: composite RT bind failed - pass skipped")` → another `WriteFile`.
  ⇒ **2 first-chance AVs + 5 synchronous write-through `WriteFile` calls per frame (~470 B/frame)**. Rough cost: SEH+VEH 2×≈10–40 µs + 5×`WriteFile`≈15–75 µs + formatting/ring/locks ≈5–20 µs = **≈0.04–0.18 ms/frame CPU**; plus 2 wasted 2048² blur draws (**≈0.3–1.0 ms/frame GPU**, same order as the 1.0–2.5 ms estimated for 8 blits in `perf-radiosity-pingpong.md:46`). At the gameplay mean 23.9 ms/frame (41.76 fps) this is ≈0.5–3% of the frame; storm rate is ~1/frame in all phases (including 59.6 fps early and 17.6 fps late), so it is a constant per-frame tax, not the collapse driver.

## 4. Other churn counters / receipts check
| counter | lines | measured | verdict |
|---|---|---|---|
| `[ResetChurn]` | 2 | line 356 `gen=0 interval_ms=0` 01:40:42.005; line 866 `gen=1 interval_ms=13235 same_params=0` 01:40:55.229 | **clean** — one load-time reset only; 0 in-game resets |
| `[Env2D]` | 301 | last line `captures=4773 skips=28225 render=1 …` → 14.5% capture ratio, **5.44 captures/s**; states: 152 skip-idle, 90 rendered, 24/21 stationary, 8 consumerAbsent, 2 force; `dtMs` 78–219 | **clean** — under 10 Hz cap; wave-1 cadence intact |
| `[DepthBatch]` | 339 | 01:41:04.43→01:55:34.95; bld 212 calls / 756 meshes; veh 127 calls / 435 meshes | **clean** — atomic prepass batching working (~3.5 meshes/call) |
| `[VEH]` / Renewed120 AVs | 106 AV lines + 0 dump/stall lines | all `VEH[n] AV READ eip=5C52D41D fault=00000023` (`Renewed120.asi+0xD41D`), lines 20756→21444, **01:43:18.85–01:43:20.94 (2.09 s, 106 lines ≈ 50/s)**; report fps across cluster **48.2**; no fault 0x29 lines; no new `skygfx_veh_*.dmp` (latest 00:39, prior session); no `VEH` stall logs | **fixed verified** — 106 AVs absorbed without stall (second-chance fix `crashhandler.cpp:1551-1579` working) |
| `[LogVol]` | 13 | final: 904.625 s, 149,381 lines, 16,374,381 B, 165 lines/s, 18,100 B/s; top8 GUARD/SEQ/Radiosity_shader + ShadowState 343,390B/1,335L, VehSun 338,743B/4,222L, CopPaint 297,038B/591L, CMP2-POST 216,692B/330L, CMP2 215,372B/330L | storm = 67.6% bytes / 78.9% lines; non-storm ≈35 lines/s ≈5.9 KB/s |
| `[BldSplatOvf]` | 125 | sum `suppressed=1,933,234` over 125×5 s windows (avg 15,466/5 s ≈ 3,093/s; max 34,988 @01:52:27.84; min 1); one 5 s receipt/window | **churn noted, not dominant** — bounded receipts; high splat suppression count (watch in scene A/B) |
| `[SfFlushAddSum]` | 372 | forced: deferred 24,934 / cloud 23,291 / corona 1,119; already: cloudalpha 24,212; **fail=0 all classes**; ~58 forced/s over 854 s (initial burst deferred=806 @01:41:22.38) | **working, moderate** — sprite flush forced churn ~58/s, no failures |
| `[MemPress]` | 333 (all `why=periodic`) | 66,532K priv / 55,212K ws at 01:40:36 → 623,744K priv / 520,236K ws at 01:55:26 (peak), `maxFree` 1,226,176K → 474,816K; teardown returns to 443,064K priv / 314,024K ws | **growth watch** — +557 MB priv over 15 min; no demand-pressure receipts; not correlated with the intra-session fps phases |

## 5. Already-fixed receipts (verified in this log)
- **WaterDraw fog=0:** 21/21 lines `fog=0`, `tier=3`, `style=2`, `rt=1`, `dsrc=2`, `body=1`; 01:43:54.794 (line 33702) → 01:55:35.034 (line 149155). PASS.
- **EyeAdapt:** 23 lines, `mode=exterior` 12 / `shelter` 11, `settled=1` 15 / `0` 8, `exp` 0.248–0.429 (lines 2492, 135727 last), no NaN; garage/int clamp stable. PASS.
- **BldPrelight yellow=0:** 16/16 `yellow=0 tree=1` (lines 2362→2573, 01:41:22.347–.485); scans 1,656–2,416; day ranges 0..167. PASS.
- **Overcast:** 747 lines — A4 372, A1 372, A2 3; weather transitions 14/14→14/2→2/0→0/2→2/2→2/14→14/15→15/9 all produce A1+A4 pairs; last A2 `gate=0.96` line 148201 @01:55:26.932. PASS.
- **AA effective:** line 63 `[AA] effective: smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0 gamePreset=Maximum (Default)(14)`; `smaa=1` in every `[SysDump]`/`[PostFX-REPORT]`; 12 `[SMAA] SKIP: paused/menu` (lines 3483, 7421, 12973, 31998, 60432, 83769, 106929, 124473, 136541, 138991, 141721, 148195) only at pause/menu boundaries + 3 startup skips (lines 859/885/893). PASS.
- **0 VEH stalls / 106 Renewed120 AVs absorbed:** see §4 — single 2.1 s cluster at 01:43:18.85–20.94, report fps 48.2, no dumps, no stall. PASS.
- **`[RadComp]` receipt:** 0 occurrences (fix unbuilt). Expected post-rebuild: `[RadComp] composite fails=0 iters=4` (change-only, once; `postfx_radiosity.cpp:566-570`), no `Radiosity_shader: composite RT bind failed`, no radiosity GUARD faults; `[RadOut] path=PS … iter=4` continues.

## 6. Ranked remaining perf sinks + cheapest next wins (config-first, code second)
1. **Radiosity P0 storm — rebuild the already-written fix (`src/render/postfx_radiosity.cpp`, unbuilt).**
   - Win: −47,134 AVs, −117.9k lines / −11.07 MB log (log drops 68%, cap risk gone), −2 SEH+5 writes/frame (~0.04–0.18 ms/frame), RT/HUD correctness restored.
   - **Config-first companion (strongly recommended in same run):** `skygfx.ini` line 243 `radiosityRenderPasses = 4` → **2** (halves the 4×(V+H blur + composite); visual falloff minor) or 1; for pure max fps set line 116 `doRadiosity = 0` (or `radiosityEnable = 0`, line 240). `radiosityFilterPasses = 2` (line 241) is radius, not iteration count; `radiosityAO = 1` (line 238) adds AO sample/bind.
   - Expected post-rebuild fps: storm removal alone **+0.2–0.8%** (~+0.1–0.3 fps at 42 fps) + log/cap/cleanup; **but** with `radiosityRenderPasses=4` the working pass adds 6× 2048² blur + 4× 1080p composite + 4 camera reopens per frame vs the broken build's 2 blur draws → net **~flat to −2%** vs current. With `radiosityRenderPasses=2` → net **~+1–4%** vs current in GPU-bound windows; with radiosity off → **~+2–5%** (removes the 2 wasted blur draws + storm). The ping-pong fix's designed **1.0–2.5 ms** saving (`perf-radiosity-pingpong.md:46`) applies versus the pre-pingpong blit build.
2. **Working radiosity GPU cost (second-order, config-first):** 8 blur draws @2048² + 4 composites @1920×1080 per frame after fix = the largest single per-frame GPU item introduced back by the rebuild. Cheapest next knobs (no rebuild needed): `radiosityRenderPasses` (above), `radiosityFilterPasses` (lower radius → fewer tap span), `radiosityAO = 0`; code-second: blur at half-res work buffers (1024²) or cap iterations when `limit` is low (log shows `limit` falling 120→7 at 01:55, `[PostFX] Radiosity` lines 2500→148330).
3. **Late-session scene/weather load (largest observable fps loss, 17.6 fps phase):** not storm/log/VEH. Cheapest next probe = 5-min INI A/B during the same weather/time window (countryside, 14:00–16:00): toggle `ssaoEnable` 1→0 (line 264; 16-tap + 2 blur passes), `smaaEnable` 1→0 (line 258), `motionBlurEnable` 1→0 (line 202), `bloomEnable` 1→0 (line 79), `waterQuality` 3→2 (line 348), `stochasticTexturing` 1→0 (line 282), `shadowStencilVolumes` 1→0 (line 61). Code-second: per-pass ms timers (profiler off, no `PERF` data in this log) to attribute before changing shaders; note weather 14/15 = countryside foliage/alpha likely cost.
4. **Non-storm receipt churn (code, small):** `[VehSun]` missing throttle — 2,643 lines in 01:45 (20 lines/s avg, **409/s peak 01:45:47**, 685 in 01:46; 9 unique bodies, `flag=1 used=pin col=(0.000,0.000,0.000)`) out of 4,222 total/331 KB; `ShadowState` 1,335/335 KB; `CopPaint` 591/290 KB; `CMP2`+`CMP2-POST` 660/422 KB; `FlushShieldReapply` 1,460/135 KB. Cost is line-call overhead only now that storm is gone (~35 lines/s total). Add a throttle/dedupe to `[VehSun]` first.
5. **Memory growth watch:** +557 MB priv / +465 MB ws over 15 min, `maxFree` −751 MB. Not causally tied to the in-run fps phases; schedule a long-session leak audit later.
6. **Moderate-keep:** `[SfFlushAddSum]` 49,344 forced sprite flushes (~58/s, fail=0) and `[BldSplatOvf]` 1.93 M suppressed splats (~3.1k/s) — bounded, no failures, candidate probe only after (3) if scene attribution points there.

### Expected post-rebuild receipts (acceptance)
- No `Radiosity_shader: composite RT bind failed - pass skipped`; no `[GUARD] guardedSetRT: FAULT phase=radiosity_shader_*`; `GUARD-FAULT` and storm `SEQ` lines → 0.
- `[RadComp] composite fails=0 iters=4` once (change-only) — note with `radiosityRenderPasses=2` this should read `iters=2`.
- `[RadOut] path=PS … iter=<INIs renderPasses> wsum=1.875 addMax=0.137` continues; log volume `[LogVol]` drops from ~165 lines/s / 18.1 KB/s to ~35 lines/s / ~6 KB/s (no storm); `[UISkin] radar` RT returns to camera raster (HUD visible).

---
Fix type: analysis (perf final forensics) | Duration: ~25m (log parsing/analysis + report, read-only) | Files: docs/reports/perf-final-forensics.md
