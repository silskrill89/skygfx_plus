# Performance Log Analyzer — tool + fresh-run findings

**Tool:** `tools/perf_log_analyze.py` (new, stdlib only, read-only on log)
**Report log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` — session 02:14:04–02:15:39, pid 10216, build 2,735,104 @ 02:11:15, 6,457 lines / 1,011,558 B / 94.84 s
**Report date:** 2026-12-26

---

## 1. CLI

```bash
python tools/perf_log_analyze.py --log <file> \
    [--top 25] [--json out.json] \
    [--since HH:MM:SS] [--until HH:MM:SS] [--min-gap 0.5] [--quiet]
```

- `--log` defaults to `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
- `--top N` — rows in top lists (tags, gaps, busiest seconds)
- `--json PATH` — writes the full analysis (all timelines + top lists + recommendations)
- `--since` / `--until` — inclusive wall-clock window (HH:MM:SS or HH:MM:SS.mmm); untimed marker lines are still scanned
- `--min-gap SEC` — minimum adjacent-line gap reported as stall candidate (default 0.5 s)
- Exit codes: 0 ok, 1 bad log/args/parse error. `python -m py_compile` clean.

Parsing notes:
- Timestamps `[HH:MM:SS.mmm]` with midnight-rollover handling; CRLF stripped; byte counts are raw file bytes.
- Tags: leading `[TAG]` in the message, else `MemPress()`/`why=` → `MemPress`, else message prefix (`PBRBuilding:`, `texdb:`, `makePS(...)`, `HOOK:` …); lines with no tag prefix → `misc`. Untimed lines (e.g. `[PROBE] TERM`) are counted separately, not dropped.
- Derived FPS uses `[PostFX-REPORT] frame=` (`postfxReportFrame`, incremented per rendered frame, 1 Hz throttle). `[SysDump] frame=` (RW `renderFrame`) is parsed but explicitly flagged unreliable.

### Fresh-run run output (console summary, trimmed kernel)

```
size: 1011558 B | lines: 6457 (timed 6455, untimed 2, skipped 0)
span: 02:14:04.905 -> 02:15:39.738 (94.833 s) | 68.07 lines/s | 10663.9 B/s | avg 156.7 B/line
```

Self-report line `[LogVol]` agrees: 94.843 s, lines=6454, bytes=1011063, 68.0 lines/s, 10660 B/s.

---

## 2. Key findings

### 2.1 Top flood tags (by lines; distinct tags = 290)

| # | tag | lines | bytes | %lines | %bytes | lines/s | max lines in 1 s | active s |
|---|-----|------:|------:|------:|------:|------:|------:|------:|
| 1 | **PBRBuilding** | 1205 | 109,281 | **18.67%** | 10.81% | 12.71 | 50 | 72 |
| 2 | texdb | 393 | 44,899 | 6.09% | 4.44% | 4.14 | **296** | 11 |
| 3 | VehiclePBR | 214 | 21,487 | 3.32% | 2.12% | 2.26 | 112 | 14 |
| 4 | PostFX | 190 | 29,434 | 2.94% | 2.91% | 2.00 | 28 | 24 |
| 5 | ShadowState | 156 | 40,570 | 2.42% | 4.01% | 1.64 | 4 | 45 |
| 6 | makePS | 155 | 10,436 | 2.40% | 1.03% | 1.63 | 125 | 3 |
| 7 | PedDirect | 128 | 24,212 | 1.98% | 2.39% | 1.35 | 128 | 1 |
| 8 | ZState | 100 | 8,709 | 1.55% | 0.86% | 1.05 | 3 | 37 |
| 9 | TACveh | 97 | 12,256 | 1.50% | 1.21% | 1.02 | 10 | 28 |
| 10 | BldPbrTex | 96 | 14,184 | 1.49% | 1.40% | 1.01 | 50 | 4 |

Top by bytes: PBRBuilding 109 KB (10.81%), texdb 44.9 KB (4.44%), ShadowState 40.6 KB (4.01%), CopPaint 37.3 KB (3.69%), CMP2-POST 34.9 KB (3.45%), CMP2 34.6 KB (3.43%).

**Busiest seconds**

| clock | lines | bytes | dominant tags |
|-------|------:|------:|---------------|
| 02:14:23 | 558 | 116,828 | PedDirect=128, BldBlack=42, makePS=28, CutsceneObj=20, CMP2=17 |
| 02:14:13 | 359 | 40,441 | texdb=296, TexLookup=22, MatRec=8 |
| 02:14:43 | 332 | 47,719 | BldSplat=46, BldPbrTex=29, TacClass=23, PostFX=16 |
| 02:14:35 | 308 | 48,830 | VehiclePBR=112, VehGlassRoute=16, VehBodyAlpha=16, Glass=16 |
| 02:14:41 | 201 | 31,343 | BldPbrTex=50, TacClass=25, TexDbMiss=15 |

Note: PBRBuilding appears on 72 distinct seconds (every gameplay second) at up to 50 lines/s — it is a steady `PBRBuilding: frame ... object=...` per-object log, not just a burst.

### 2.2 Worst timestamp gaps (stall candidates)

Adjacent-line gaps >= 0.5 s: 14 occurrences; median 0.0 s, p95 0.087 s, max 2.583 s; 0 backward steps.

| gap | lines | window | context |
|----:|-------|--------|---------|
| 2.583 s | L394→L395 | 02:14:09.124 → 02:14:11.707 | `CreateShaders: already created, skipping` → MemPress (startup/reset) |
| 1.817 s | L780→L781 | 02:14:14.767 → 02:14:16.584 | texdb miss → SysDump (load phase) |
| 1.755 s | L833→L834 | 02:14:17.100 → 02:14:18.855 | texdb miss → MemPress (load phase) |
| 1.665 s | L6446→L6448 | 02:15:38.072 → 02:15:39.737 | SysDump → SysDump (shutdown transition; 02:15:37.896 `[SMAA] Pass3 skipped: paused/menu`) |
| 1.607 s | L157→L158 | 02:14:05.189 → 02:14:06.796 | plugin_attach → SysDump (startup) |
| 1.561 s | L419→L420 | 02:14:11.742 → 02:14:13.303 | `TexLookup miss name=map` → SysDump |
| 1.328 s | L778→L779 | 02:14:13.430 → 02:14:14.758 | LoadTime after_stream_ini → MemPress |

Excluding periodic keepalive tags (MemPress/SysDump), the top gaps are: 2.592 s at 02:14:09.124→02:14:11.716 (shader/load startup), 1.842 s at 02:15:37.896→02:15:39.738 (shutdown), 1.826 s at 02:14:20.692→02:14:22.518 (scene init), plus two 1.76–1.83 s texdb load gaps.

**Interpretation:** all large gaps are startup/load/shutdown, none in steady gameplay. The 1.5 s SysDump / ~2 s MemPress cadence fills silence, so a multi-second hang would show as a gap in *all* lines; a sub-1.5 s hitch is masked by periodic lines — use the PostFX frame-rate timeline for gameplay stalls.

### 2.3 SysDump cadence and frame counter

- 60 lines, 59 intervals; wall interval min 1.488 s, median 1.503 s, mean 1.607 s, p95 1.89 s, max 3.281 s (startup).
- `t=` delta is clean: median 1500 ms, `dt_ms / wall_ms` median 1.001 (min 0.99, max 1.009); `t` is a reliable monotonic ms clock.
- **`frame=` is NOT reliable as FPS:** range 0..64082, raw delta median 903, 3 negative deltas (16-bit wrap: e.g. 49898→6180, 64082→15172, 58692→6096), maxAbs raw jump 52,596. Wrapped-16 rates range 0..14,741/s (median 666/s) and swing wildly. `diag_currentFrame()` reads `RWSRCGLOBAL(renderFrame)`, which is not a per-render-frame count in this build. Use `[PostFX-REPORT] frame=` instead (below).
- `clk=` game clock is garbage early (00:00:00 → 08:00:00 jumps) and only settles at ~06:31–07:24; not a perf signal.

### 2.4 Derived frame rate from `[PostFX-REPORT] frame=` (the real "performance is fucked" finding)

72 reports, 02:14:23.307 frame=1 → 02:15:37.773 frame=3461: **+3460 frames in 74.466 s = 46.46 fps average.**
Interval FPS: min **3.76**, median **8.65**, mean 48.02, p95 194.81, max 212.36.

| phase | window | weighted fps | mean fps | range |
|-------|--------|------:|------:|-------|
| first third | 02:14:23.307..02:14:47.000 | **128.65** | 131.25 | 24.32..212.36 |
| middle third | 02:14:47.000..02:15:11.622 | **7.84** | 7.89 | 3.76..25.44 |
| last third | 02:15:11.622..02:15:37.773 | **8.37** | 8.37 | 5.95..14.23 |

Collapse transition detail:
```
02:14:40.41..41.41  195 frames -> 194.81 fps
02:14:41.41..42.42  154        -> 153.54 fps
02:14:42.42..43.94   39        ->  25.66 fps   <- knee
02:14:43.94..44.96   25        ->  24.32 fps
02:14:45.99..47.00   26        ->  25.67 fps
02:14:48.02..49.05   16        ->  15.53 fps
02:14:49.05..50.11   11        ->  10.45 fps
02:14:51.19..52.26   10        ->   9.42 fps
02:14:53.34..54.38    7        ->   6.72 fps
02:14:55.41..56.52    6        ->   5.42 fps
02:15:02.89..03.96    4        ->   3.76 fps   <- lowest (02:15:02.893..03.957)
02:15:33.60..34.64   10        ->   9.58 fps
02:15:35.65..36.71   15        ->  14.23 fps   <- partial recovery
02:15:37.77          14        ->  13.11 fps
```

**It is a progressive slide from ~200 fps to 4–8 fps over ~15 s starting ~02:14:42.4, not a single-frame stall.** A ~25 fps plateau (02:14:43.9–47.0) precedes the slide to 10 fps (02:14:49) and 5–8 fps (02:14:52+), then a recovery to ~13–14 fps only at 02:15:35.

Coincident log events (for bisect, from the same log):
- `[BldSplat]`/`[BldSplatRoll]`/`[BldSplatOvf]` first fires at 02:14:43.829 (`WallDepthSum n=8008`, `BldSplatOvf suppressed=1`), then `n` rises to 47k–179k with `suppressed` in the thousands per 5 s — terrain splat path becomes active right at the knee.
- `[VehRefl]`/`[VehGlassRefl]` toggles `ibl=0` → `ibl=1` (`s3=1FE8B020`) at 02:14:46.879, just before the second drop (25 → 15 fps).
- EnvCube keeps capturing every ~2.05 s throughout (see 2.6), with `EnvMap` luma capture each time.
- Working set climbs in parallel (see 2.5).

### 2.5 MemPress growth timeline

45 samples, 02:14:04.905 → 02:15:37.883 (92.98 s), `why=periodic`.
Total: priv **66,336K → 455,176K (+379.7 MB, 245.0 MB/min, 4,182 KB/s)**; ws **55,532K → 459,736K (+394.7 MB, 254.7 MB/min)**; va used 273,088K → 922,692K; sysCommit +1,437,096K; maxFree 1,220,800K → 718,848K (min 718,848K).

| clock | priv K | ws K | Δpriv K | priv rate KB/s | note |
|-------|------:|-----:|------:|------:|------|
| 02:14:04.905 | 66,336 | 55,532 | — | — | session start |
| 02:14:07.713 | 161,548 | 129,216 | +95,212 | 33,907 | init spike |
| 02:14:14.758 | 229,476 | 182,488 | +27,960 | 9,164 | texdb/load |
| 02:14:20.848 | 308,832 | 300,272 | +53,684 | 26,936 | scene load |
| 02:14:26.849 | 358,228 | 351,240 | +7,268 | 3,638 | warmup end |
| 02:14:30.851 | 359,028 | 352,336 | +448 | 224 | steady |
| 02:15:33.887 | 442,132 | 456,284 | +96 | 48 | steady |
| 02:15:35.884 | 455,000 | 458,432 | **+12,868** | 6,444 | jump (coincides with fps 9.58→14.23) |
| 02:15:37.883 | 455,176 | 459,736 | +176 | 88 | last sample |

Per-interval Δpriv: min −2,748K (one release), median +434K, max +95,212K; interval rate median 212.6 KB/s, max 33,907 KB/s.
**Steady state after 20 s warmup (02:14:26.849..02:15:37.883, 71.03 s): priv +96,948K (1,364.8 KB/s = 79.97 MB/min), ws +108,496K (89.49 MB/min).** Priv/ws keep climbing right through the FPS collapse; no plateau at the 455 MB level — it only stops at shutdown. Not a single leak proof, but ~80–90 MB/min sustained during gameplay is the strongest co-factor with the slide.

### 2.6 EnvCube / EnvMap / EnvCapture cadence and overhead indicators

- **EnvCube**: created 1× (`live+snap`, size=256, BP face 128×128, 6 faces), **37 `capture ok`** events over 74.508 s (`fallback=2D`, `faces=6/6`). Capture interval: min 2.000 s, median **2.055 s**, mean 2.070 s, max 2.365 s → **0.497 captures/s** (~50% of the run's wall seconds contain a cube capture).
- **EnvMap**: 46 lines — 37 `sphere.luma capture` (same cadence: median 2.057 s; luma avg 65..127, max 144..255), 2 `envFB recreated` (02:14:09.1, 02:14:23.2), 2 `ReleaseEnvMapResources` (02:14:08.5, 02:14:20.4), 1 shutdown, 4 other. No envmap churn during gameplay; cadence keys reset only in startup.
- **EnvCapture** tag: 0 lines in the log (none emitted). Total capture events (cube captures + luma captures) = **74**, i.e. ~1 capture-class event every ~1 s.
- Overhead indicators:
  - Log burst around captures (±250 ms window): median 38 lines (≈ baseline 68 lines/s × 0.5 s = 34; the capture itself does not flood logs), max 546 at 02:14:23.242 which is the cutscene/PedDirect init spike, not a steady capture cost.
  - Indicative FPS in PostFX intervals containing a capture: mean 47.8 fps (median 8.6, min 5.4) vs non-capture intervals 48.2 fps (median 8.7, min 3.8). **No measurable capture-vs-non-capture FPS delta in 1 s buckets — but 2.05 s cadence aliases against the 1 Hz reports and the time drift confounds it; this is not proof EnvCube is free.**
  - What is certain: every 2.05 s the engine does 1 cube capture (6 faces at 256, `fallback=2D`) + 1 separate 256×256 luma capture, for 74 capture events in 75 s, while the game is already at 4–14 fps. This is a GPU/render-target churn cost invisible to the log-line meter; A/B via INI (raise EnvCube cadence / disable during motion) is the clean test.

### 2.7 WfStage

17 lines: 1 armed (`stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss max=16 gate=white(p99>0.98||mean>0.25)`), 16 stage events in 3 episodes.
Transitions: cf_grade=2, cf_tonemap=2, tonemap=2, ca=2, grain=2, ivgrade=1, motionblur=1, heightfog=1, godrays=1, ufb=1, sss=1.
Episodes: 02:14:23.289 (armed only), 02:14:43.984 (11 stages), 02:14:56.793 (5 stages — truncated by run end). Armed once; no re-arm loop.

### 2.8 Receipt rates (`[PedDirect]`, `[PedAmbPin]`, `[UISkin]`)

| tag | count | rate / window s | rate / active s | active span | max in 1 s | burst clock | subtypes |
|-----|------:|------:|------:|------:|------:|------|------|
| PedDirect | 128 | 1.35 | **481.2** | 0.266 s | 128 | 02:14:23 | `ctx=cutscene` ×128 |
| PedAmbPin | 32 | 0.337 | **262.3** | 0.122 s | 32 | 02:14:48 | `why=dual1`=20, `why=single`=12 |
| UISkin | 10 | 0.105 | 0.26 | 39.074 s | 5 | 02:14:04 | setup hooks + radar config/draw/accom lines; no runtime flood |

These are one-shot bursts, not per-frame receipts: PedDirect fires 128 lines in 0.27 s once in the cutscene; PedAmbPin 32 lines in 0.12 s once at 02:14:48; UISkin is init config only.

### 2.9 Crash / PROBE / TERM markers

- 4 marker lines total; 2 are untimed `[PROBE] TERM` at EOF:
  - L6447 `[PROBE] TERM code=0x00000000 extra=0x00000000 caller=0x7705DBBD ...`
  - L6457 `[PROBE] TERM code=0x00000000 extra=0xFFFFFFFF caller=0x7705DC0D ...`
  - Both `code=0`, 0 nonzero codes. The run ends with orderly receipts (`texdb shutdown complete`, `envmap shutdown complete`, `DLL_DETACH complete`, `[LogVol]`), so TERM is an exit probe, not a crash.
- Non-crash markers: L4 `VEH handler + watchdog installed` (watchdog armed, not fired) and L6453 `DLL_DETACH: ... SKIPPED (process terminating, no RW calls)` (normal shutdown notice).
- Crash/fatal/exception/access-violation indicators: **0**.

---

## 3. Recommendations (ordered by evidence)

1. **Kill the PBRBuilding logging flood first.** `PBRBuilding` = 1,205 lines (18.67% of all lines, 10.81% of bytes) across 72/72 gameplay seconds, up to 50 lines/s, `frame ... object=...` per object. Move to `dbglog_throttle` or a gated per-second summary. Together with texdb (296 lines/s during load), VehiclePBR (112/s), PostFX, ShadowState and makePS, the top 6 tags are ~36% of all lines. The run is only 10.6 KB/s / 68 lines/s in aggregate, so logging I/O is unlikely to be the entire 200→8 fps collapse, but the 558-line/s and 332-line/s bursts are synchronous-write hitch suspects and should not stay in a perf run.
2. **Bisect the FPS collapse using the window that the tool already pinpoints.** PostFX-REPORT frame deltas drop 195 → 25 fps at 02:14:42.4→43.9, then 25 → 15 → 10 → 5–8 fps over 02:14:47–02:14:56, and stay ~8 fps until a partial recovery to ~13 fps at 02:15:35. Run A/B with `--since 02:14:23 --until 02:15:37` on: (a) the terrain `BldSplat` path that first appears at 02:14:43.829 (`WallDepthSum n` jumps from ~8k to 47k–179k per 5 s, `BldSplatOvf suppressed` 4k–29k per 5 s) and (b) the `VehRefl ibl=0→1` switch at 02:14:46.879. Also see `docs/reports/perf-ranking.md` / `fps-causes.md` for known suspects.
3. **Investigate the steady memory climb.** priv +380 MB total, and still **+95 MB (80 MB/min priv, 89 MB/min ws)** after 20 s warmup; no plateau before shutdown. Combined with the monotone FPS slide, treat as a likely leak/growth path (textures, IBL/env resources, per-object caches) and pair with the leak audit docs. Note the +12.9 MB step at 02:15:35.884 coincides with the FPS recovery to 13–14 fps (possible paging/scene change), so confirm memory↔FPS causality with a longer run.
4. **Throttle or gate EnvCube/EnvMap captures for the next run.** 37 cube captures + 37 luma captures in 74.5 s at a fixed ~2.05 s cadence, regardless of scene motion or FPS (even at 4–8 fps). Cost per capture is not visible in log lines or in 1 Hz FPS buckets (aliased), so run an INI A/B: disable EnvCube capture (or raise cadence) and re-run; if FPS stays at 8, deprioritize; if it recovers, add motion/static-scene gating and a minimum interval of several seconds.
5. **Do not use SysDump `frame=` for FPS** — it wraps at 16 bits and is non-monotonic (`negative_raw_deltas=3`, wrapped rates 0..14,741/s). Use `[PostFX-REPORT] frame=` deltas (implemented). Consider fixing `diag_currentFrame()` in `src/core/diagnostics.cpp` (or dropping the field) so the SysDump line is not misleading.
6. **Marker hygiene:** the 2 untimed `[PROBE] TERM` lines at EOF are exit probes with `code=0`; no crash indicators in this run. Treat the run as a clean shutdown with a severe in-game FPS regression + memory growth, not as a crash.
7. **Gap watch:** no steady-state stall gaps >= 0.5 s; largest gaps (2.58 s) are startup/shutdown. If chasing hitches, use a shorter `--min-gap` on a window that excludes periodic MemPress/SysDump (`gaps_excluding_keepalive`) or rely on the PostFX FPS timeline.
8. **Receipts are healthy:** PedDirect / PedAmbPin are single bursts (cutscene and one pedestal event), UISkin is init-only; no per-frame receipt flood from these.

---

## 4. JSON output shape

Top-level keys:
- `meta` (span, bytes, lines, rates, window filter)
- `tags` (`distinct_tags`, `top_by_lines`, `top_by_bytes`, `all` with lines, bytes, pct, max_lines_in_1s, active_seconds)
- `busiest_seconds`
- `gaps` + `gaps_excluding_keepalive` (top gaps with prev/next line numbers, clocks, tags, text snippets)
- `sysdump` (`wall_interval_s`, `t_delta_ms`, `frame_field` with 16-bit wrap diagnostics + `reliable: false`, `timeline`)
- `postfx_fps` (`avg_fps`, `fps_stats`, `thirds`, `lowest_intervals`, `intervals`)
- `mempress` (`first`, `last`, `growth`, `peak`, `interval_rate_kb_s`, `biggest_jump`, `steady_after_warmup`, `timeline`)
- `env` (`envcube` with cadence/bursts/capture-vs-non-capture fps, `envmap` counts, `env_capture_tag_lines`)
- `wfstage` (`armed`, `stage_transition_counts`, `episodes`)
- `receipts` (per tag count, rates, burst, subtypes)
- `markers` (`probe_terms`, `other_markers`, `crash_indicators`, `shutdown_notice_markers`, `untimed_lines`)
- `logvol` (parsed self-report line)
- `recommendations`

---

Fix type: tooling | Duration: 2026-12-26T02:20:45Z | Files: tools/perf_log_analyze.py, docs/reports/perf-log-analyzer.md
