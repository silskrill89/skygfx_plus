# FPS causes — Dec 22-23 log forensics (per-frame cost, log volume, fixes)

Lane: doc-writer (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.

Sources: `E:/games/gtasa_skygfx_plus/skygfx_dbg_2026-12-2*.log` (11 logs, 1.4 GB), `skygfx.ini`,
and the current tree at `src/core/{diagnostics.cpp,diagnostics.h,main.cpp}`, `src/skygfx.h`,
`src/render/{bld_material.cpp,bld_receipts.cpp,buildingPipe.cpp,vehicle_state.cpp,texalpha.cpp,postfx.cpp,pipeline_shaders.cpp}`.
No source file was touched. All runs in the corpus report build
`DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`; the tree has since changed
(`postfx.cpp` mtime 19:01, `diagnostics.cpp` 17:56, `bld_receipts.cpp` 17:39), so several
receipts below are already fixed in tree but not in the captured binary (marked).

Tags: **[M]** measured from log bytes/counts, **[V]** verified in source/log, **[INF]** inference, **[U]** unverified.

---

## Verdict first

- The **per-frame log volume in the 16:36 run (`...163638.log`) is 13.4 KB/frame, ~91 physical
  lines/frame and ~91 `WriteFile`/frame** (gameplay window 06:26:58–06:29:20, 5,162 post-FX
  dispatches = 36.6 dispatches/s) **[M]**. Whole-run: 69,027,320 B / 470,866 lines / 174.9 s
  = 395 KB/s, 2,692 lines/s. Every non-`PERF` event is written **twice** (timestamped line +
  `[SEQ n FRAME f]` ring copy) and every event is a separate `WriteFile` on the render thread
  under one global critical section, with a whole-file `FlushFileBuffers` at ~1 Hz **[V]**.
- **Largest byte consumers in `...163638.log`**: `[BldBlack]` 25.17 MB (36.5%), `[WallDepth]`
  14.21 MB (20.6%), `[TACveh]` 8.89 MB (12.9%), `[BldIblSamp]` 8.66 MB (12.5%), `PERF` 7.90 MB
  (11.4%) → **93.9% of the run's 69 MB is these five streams** **[M]**. 39,742 of 39,742
  `[BldBlack]` events are `why=probe probe=1` (zero verdict lines) **[M]**. `[BldIblSamp]` logs
  20,179 tuples that wrote **nothing** (`wrote=0`) **[M]**.
- **Logging is a real tax but not the whole 3 FPS story.** `...020418.log` averaged **1.6 post-FX
  dispatches/s** (8.9/s in its 54 s of gameplay) while writing only ~8.8 KB per dispatch — the
  lowest per-frame volume in the corpus — and `...112645.log` did **59.2 dispatches/s** at
  8.0 KB/frame. Speed does not track log bytes/frame monotonically → the scene/GPU/present path
  is at least co-equal **[M/INF]**.
- **GPU-side work is unmeasured and looks heavy**: every frame executes **8 `RadiosityFlush`**
  (4 iterations × 2, `skygfx.ini:218 radiosityRenderPasses = 4`, on the **2048x2048** front
  buffer) and **8 `UpdateFrontBuffer` full-frame copies + camera End/Begin flips** at
  1920x1080→2048x2048 **[M/V]**. CPU `PERF` scopes total only **2,020.5 ms over 5,162 frames =
  0.39 ms/frame (14.2 ms/s)** because `PerfTimer` is QPC wall-clock around the call and the
  renderer is DXVK/async — absence of CPU ms is not absence of GPU cost **[M/INF]**.
- **Explicit non-causes / minor**: `[ResetChurn]` = 2 resets per session, never `same_params=1`
  (`...163638.log` gen=0 then gen=1 interval 25,328 ms) **[M]**; `[VBPool]` 39 live / 533 KB in
  163638, ≤833 / 6,541 KB in the longest run, `destroyed=0` **[M]**; `[LoadTime]` + shader
  creation are boot-only (`CreateShaders` 06:26:28.844→28.983 = **139 ms**; `initialise_game`
  13,442 ms is game load) **[M]**; SSAO is off (`skygfx.ini:239`, `SSAO=0` in all 132
  `[PostFX-REPORT]` lines) **[M]**.

---

## 1. All Dec 22-23 debug logs

Content span = first/last timestamped line (file-name timestamp is rotation time, not start);
`post-FX/s` = `PERF [Bloom]` count / span; `KB/frame` = file bytes / `PERF [Bloom]` count (Bloom
is the once-per-frame colour-filter scope) **[M]**.

| Log | Bytes | Lines | Span (s) | Bloom frames | post-FX/s | KB/s | KB/frame | Lines/frame |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `...004315.log` | 337.79 MB | 2,383,857 | 715.2 | 22,101 | 30.9 | 472 | 15.3 | 107.9 |
| `...005040.log` | 141.43 MB | 1,043,259 | 372.2 | 13,064 | 35.1 | 380 | 10.8 | 79.9 |
| `...060424.log` | 204.40 MB | 1,524,718 | 600.8 | 11,634 | 19.4 | 340 | 17.6 | 131.1 |
| `...062625.log` | 155.43 MB | 1,190,614 | 313.2 | 10,120 | 32.3 | 496 | 15.4 | 117.7 |
| `...112645.log` (Dec 22) | 161.99 MB | 1,162,026 | 341.2 | 20,195 | 59.2 | 475 | 8.0 | 57.5 |
| **`...163638.log`** | **69.03 MB** | **470,866** | **174.9** | **5,162** | **29.5** | **395** | **13.4** | **91.2** |
| `...014037.log` | 12.52 MB | 83,006 | 56.0 | 1,924 | 34.4 | 223 | 6.5 | 43.1 |
| `...020418.log` | 4.21 MB | 24,713 | 297.3 | 479 | 1.6 (8.9 in 54 s gameplay) | 14 | 8.8 | 51.6 |
| `...042442.log` | 145 KB | 1,522 | 136.5 | 0 | — | 1 | — | — |
| `...050727.log` | 40 KB | 530 | 87.8 | 0 | — | 0.5 | — | — |
| `...061407.log` | 17 KB | 193 | 7.3 | 0 | — | 2 | — | — |

Startup-only fragments carry no Bloom/PERF data. In `...163638.log` the first post-FX dispatch
is at 06:26:58.2, so gameplay is 142 s and the in-gameplay rate is 5,162/142 = **36.6/s** **[M]**.

---

## 2. How the log is written (current tree)

1. `dbglog()` → `dbglog_internal()` formats into a 4 KB stack buffer (`src/core/diagnostics.cpp:353-384`).
   **`PERF [name] ms` is special-cased** (`:367-376`): it is pushed to the ring (`:373`) and handed
   to `diag_perfAccumulate` (`:374`); it gets **no** timestamped line. `diag_perfAccumulate`
   discards stats when the profiler is off (`:1460-1474`) and emits one `[Profiler] perf 1s` summary
   per second only when enabled (`:1508-1512`). **The ring put at `:373` is unconditional**, so
   every `PERF` scope exit still persists as a `[SEQ ...] PERF [...]` line — in `...163638.log`
   that is **151,686 lines / 7.90 MB (11.4%)** with `profilerEnable=0` (`skygfx.ini:206`) **[M/V]**.
2. Normal path → `diag_emitLine()` (`:311-351`): `GetLocalTime`, `snprintf` prefix, copy into
   `ringMsg` and `diag_ringPut` (`:346`), then `diag_logWrite(buf, len, level >= LOG_ERROR)` (`:350`).
3. `diag_logWrite()` (`:68-97`): one persistent `CreateFileA` handle (`FILE_APPEND_DATA`),
   `EnterCriticalSection(&s_diagThrottleLock.cs)`, **`WriteFile` for every line** (`:86`), and
   **`FlushFileBuffers` only when** `forceFlush` or `DIAG_LOG_FLUSH_MS = 1000` elapsed (`:54`, `:88-93`).
   Comment at `:83-84`: "Write-through: no user-mode batching, so no line can be lost".
4. Ring persistence (`:143-227`): `RING_SIZE 32`, `RING_MSG_LEN 160` (`:138-139`). Every
   `RING_PERSIST_EVERY 8` puts or 2 s, `diag_ringPersistTry()` writes **each pending entry with its
   own `WriteFile`** as `[SEQ n FRAME f] <msg>` (`:153-154`, `:199-213`). SEQ copies are truncated
   to 160 chars (e.g. `[BldBlack]` timestamped 560+ B vs SEQ 160 B) **[V]**.
5. `PerfTimer` (`src/skygfx.h:87-93`) takes the QPC timer **before** the destructor's `dbglog`, so
   the logging cost of every `PERF` line sits outside the reported ms **[V]**.
6. Throttle: `dbglog_throttle` (`src/skygfx.h:129-141`, 2 s, 64-slot hash ring) is redirected to
   `DiagThrottle` in TUs that include `diagnostics.h` (`src/core/diagnostics.h:201-202`), which is
   `diagLevel`-aware: 0 = 2 s, 1 = 10 s, 2 = silent (`src/core/diagnostics.cpp:1079-1119`);
   `skygfx.ini:93 diagLevel =1` → 10 s. Logged cadence confirms it (e.g. `[SMAA] entering` 15
   times in 142 s ≈ 10 s) **[V/INF]**. Important: receipts that **bypass** the throttle
   (`bldLegacyReceiptProbe` unconditional path, per-frame budgets) ignore `diagLevel` entirely.

---

## 3. Per-frame log volume estimate (`...163638.log`)

Gameplay window 06:26:58–06:29:20 = 142 s, 5,162 post-FX frames, 469,355 physical lines
(470,866 minus ~1,511 boot lines) **[M]**:

| Metric | Value |
|---|---:|
| Physical lines / frame | **90.9** |
| Bytes / frame | **13.3 KB** |
| `WriteFile` calls / frame | **~91** (30.7 non-PERF events × 2 + 29.4 PERF ring entries) |
| Events (logical) / frame | ~45 non-PERF + 29.4 PERF = ~60 |
| Lines/s, bytes/s (at 36.6 fps) | 3,305 / 489 KB/s |
| `FlushFileBuffers` calls | ~1/s = ~142/run (175 whole-run) |
| Whole-file `WriteFile` share per second | ~3,300 on one handle under one critical section |

At 3 FPS the same per-frame pattern would still write **~13 KB and ~91 `WriteFile` per frame**
(~40 KB/s) — the per-frame cap is set by per-frame budgets, not by time **[INF]**. On the 05:07
run (`...060424.log`) the same arithmetic at 19.4 fps gives ~132 `WriteFile`/frame and 17.6
KB/frame **[M/INF]**.

Sources of the `WriteFile` count, 163638: `[BldBlack]` 79,484 lines, `[WallDepth]` 65,050,
`[TACveh]` 67,796, `[BldIblSamp]` 67,942, `PERF` 151,686, everything else 38,908 (sum = 470,866).

---

## 4. Per-frame receipts and costs

### 4.1 `PERF` scopes (once per post-FX frame unless noted)

`...163638.log`: 151,686 PERF entries. Counts/frame and CPU totals over 5,162 frames **[M]**:

| Scope | Calls | /frame | Σ ms | ms/frame | avg ms | max ms |
|---|---:|---:|---:|---:|---:|---:|
| `Radiosity1` | 5,162 | 1.00 | 1,135.7 | 0.22 | 0.22 | 17.02 |
| `Bloom` | 5,162 | 1.00 | 353.7 | 0.07 | 0.07 | 30.88 |
| `SMAA` | 7,656 | **1.48** | 193.3 | 0.04 | 0.03 | 50.68 |
| `MotionBlur` | 5,162 | 1.00 | 179.2 | 0.03 | 0.03 | 37.69 |
| `IBL` | 4,828 | 0.94 | 64.2 | 0.01 | 0.01 | 0.62 |
| `RadiosityFlush` | 41,296 | **8.00** | 43.9 | 0.01 | 0.00 | 0.32 |
| `Velocity` | 5,162 | 1.00 | 20.4 | 0.00 | 0.00 | 13.21 |
| `UpdateFrontBuffer` | 41,124 | **7.97** | 18.4 | 0.00 | 0.00 | 0.19 |
| `Tonemap` | 5,162 | 1.00 | 10.6 | 0.00 | 0.00 | 0.21 |
| `IVGrade` / `GodRays` / `HeightFog` | 5,162 each | 1.00 | 0.5 / 0.4 / 0.2 | 0.00 | 0.00 | ≤0.09 |
| `CopyDepth` / `SSAO` / `CopyNormal` | 5,162 each | 1.00 | 0.0 | 0.00 | 0.00 | 0.04 |

Total measured **2,020.5 ms / 5,162 frames = 0.39 ms/frame**; `Radiosity1` alone is 56% of it
**[M]**. `SMAA` fires 1.48× per post-FX frame (7,656 vs 5,162): current tree has a single
`PERF_SCOPE("SMAA")` at `src/render/postfx.cpp:6918` inside `DrawFinalEffects` — the extra 2,494
calls came from the logged `DrawSMAA-hoist` binary (a second SMAA scope or call site); probe if it
persists **[M/V/INF]**. `RadiosityFlush` = exactly 8/frame and `UpdateFrontBuffer` ≈ 8/frame
(41,124 / 5,162 = 7.97) are the **executed** copies, not coalesced skips (the coalesce return is
before the scope, `src/render/postfx.cpp:1506-1517`, `1528`) **[V]**.

### 4.2 `[BldBlack]` — 79,484 lines = 25.17 MB = 36.5% of the run

`...163638.log`: 39,742 events, all `why=probe probe=1`; pipe split **sphere 27,992 (70.4%),
ps2 8,640 (21.7%), interior 3,078 (7.7%), pbr 32**; avg 7.7/frame, max 34/frame; averages 317 B per physical
line (560+ B timestamped, 160 B SEQ-capped) **[M]**. Larger runs: `...004315.log` **289,744
physical lines** (largest single tag block in that 337 MB file), `...112645.log` 167,296,
`...060424.log` 134,084, `...005040.log` 103,022; `...020418` only 2,900 in 479 frames **[M]**.

Source: `bldLegacyReceipt()` (`src/render/bld_receipts.cpp:923-1000`) is called per legacy mesh
draw (`buildingPipe.cpp:1731, 2056, 2197`). Each logged call costs: 4 device `GetRenderState` +
1 `RwRenderStateGet` (`bld_receipts.cpp:951-958`), a `bldVSColorFloor` scan of **up to 64
strided vertices** (`:762-776`, comment `:719-720`), texture resolution, then a 560+ B `snprintf`
and two disk lines. In tree the per-frame probe budget is already replaced by
`BLD_LEGACY_RECEIPT_PROBES = 4` per pipe per **process** + throttled probes
(`bld_receipts.cpp:823-842, 850-861`); the comment at `:823-826` names this exact flood ("8 lines
PER PIPE PER FRAME … 79.5k-134k lines per run and flooded the log (and FPS)") **[V]**. The
captured binary predates that fix.

### 4.3 `[WallDepth]` — 65,050 lines = 14.21 MB = 20.6%

`...163638.log`: 32,525 events, **NODEPTH 23,450 (72.1%)**, plain probe 9,075; avg 6.3/frame, max
20/frame; 218 B average line **[M]**. Every logged event does 3 cheap `RwRenderStateGet` pre-check
plus 12 device/D3D getters on the logged path (`buildingPipe.cpp:818-863, 884-897`); budget is 5
probe + 5 suspect checks + 5 no-depth lines per frame (`:793-815, 820-848`) **[V]**. The 72%
NODEPTH share is a **visual-state bug receipt**, not just noise: walls drawn with ZWRITE off /
depth off / opaque mesh blended — it should be triaged separately (halo-over-wall class) **[M/V]**.

### 4.4 `[TACveh]` — 67,796 lines = 8.89 MB = 12.9%

`...163638.log`: 33,898 events = classify 22,419 (4.34/frame) + **cache collision 9,542
(1.85/frame)** + suppressed-summary 1,937; budgets are 6 classify + 2 collision lines/frame
(`src/render/vehicle_state.cpp:31-38, 45-69`) — **the 2/frame collision budget is saturated
(1.85 logged/frame), so more collisions happen than are logged** **[M/V]**. The cache behind it is
512-slot direct-mapped on `(uintptr_t)tex >> 4 & 511` (`src/render/texalpha.cpp:194`), and every
call pays `GetLevelDesc` before the lookup (`:183`); a miss (or eviction) does
`LockRect` + block decode (`:227-277`). 9,542 logged collisions in 142 s = **67/s**, each a
device lock + DXT decode on the render thread — **real per-frame cost independent of the log** **[M/V]**.

### 4.5 `[BldIblSamp]` — 67,942 lines = 8.66 MB = 12.5%

`...163638.log`: 33,971 events, 6.58/frame, max 59/frame; **20,179 events (59.4%) are `wrote=0`**
(no-op receipts) **[M]**. Split by pre-state: s1 LINEAR/LINEAR/LINEAR 14,917, s2 L/L/L 5,262, s2
POINT/POINT/LINEAR 4,962, s1 ANISO/ANISO/linear 4,592, s1 LINEAR/LINEAR/POINT 3,937, s2
ANISO 300, s3 1 — i.e. the pre-state **oscillates** and the receipt fires on each flip **[M]**.
Cause is structural: the "dedupe" keeps only the **last** logged tuple per stage (`static
BldSamplerState s_logged[6]`, `src/render/bld_material.cpp:127-146`) instead of a seen-set, and
`bldSamplerForceLinear()` is called on every s1/s2 bind (`:317-319`) after `bldSetTexture`; each
call does `bldSamplerGet` = **5 device `GetSamplerState`** reads (`:73-89, 107-110`) whether or
not it logs or writes. By contrast the stage-0 mip guard already uses a 32-entry seen table
(`:185-202`) — the s1/s2 path never got the same fix. In `...004315.log` this tag is
**1,324,104 physical lines** (~half of the 337 MB file at the 127 B/line average measured in
163638) **[M/V]**.

### 4.6 `[BldDedup]`, `[PBRConst]`, `PBRBuilding`, `PS2Building`

- `[BldDedup]` 3,104 events (0.60/frame), one per **600** callback invocations
  (`bld_receipts.cpp:4-14`) → **1,862,400 building callbacks in 142 s = ~361/frame**
  (~13,100/s). Per 600 callbacks: `const_skips` 5,484–7,932, `bind_skips` ~100–154, `tex_skips`
  ~40–120 → the dedupe layer is skipping ~9–13 constant uploads and ~1–2 binds per callback **[M/V]**.
  That is the real per-frame scale of the building path: ~361 mesh callbacks/frame, each doing
  `bldSetTexture` (`GetTexture` device verify on every dedupe hit, `bld_material.cpp:261-285`),
  s1/s2 `bldSamplerGet` (5 reads each), stage-0 sampler guard (`GetLevelDesc` + `bldSamplerGet`,
  `:164-181`), and receipt hooks (`bldLegacyReceipt`, `bldWallDepthReceipt`). Order of magnitude:
  **thousands of D3D9 `Get*`/`Set*` calls per frame** before the log write **[INF]**.
- `PBRBuilding` logged every 300th callback (`buildingPipe.cpp:2915-2916`) → 4,574 events =
  1.37 M PBR callbacks; `PS2Building` same cadence (`:1482-1483`) → 1,111 events = 0.33 M;
  consistent with the ~361/frame figure **[M/V]**.
- `[PBRConst]` 2,762 events, 0.5/frame; sample `BldPBR frame=65194 blocks_uploaded=12
  blocks_reused=1188` → dedupe reuses 99% of blocks **[M]**.

### 4.7 `[PostFX-REPORT]`, misc

132 events; every line `filter=8 pipeline=0 pRasFB=(2048x2048) camRas=(1920x1080) SSAO=0 smaa=1
normalBuf=0 pipeChain=0` **[M]**. Front buffer is padded to 2048² while camera is 1920x1080 — every
full-buffer blit (`UpdateFrontBuffer`, `RadiosityFlush`, radiosity blur/composite) runs on the
2048² surface (`postfx.cpp:1478-1546`, `2140-2150`, `2301-2332`). `[SMAA-DIAG]` 14 events only
(startup). `[ShadowState]` 291 lines, `[ZState]` 372, `[FlushShieldReapply]` 286 — low **[M]**.

---

## 5. Hitches: PERF events ≥ 5 ms (`...163638.log`, 142 s gameplay)

15 events, **sum ≈ 291 ms** (~2.0 ms/s average, i.e. ~0.2% of wall time — individual dropped
frames, not sustained slowness) **[M]**:

| SEQ | FRAME | Scope | ms | Context |
|---:|---:|---|---:|---|
| 3574 | 3729 | `SMAA` | 50.68 | frame ~2, startup RT/shader creation |
| 74103 | 59033 | `MotionBlur` | 37.69 | immediately after `[PostFX] DrawMotionBlur: ... shader=0CC9B800` (SEQ 74101) = first-use shader |
| 41393 | 33342 | `MotionBlur` | 31.56 | same class |
| 967 | 1219 | `Bloom` | 30.88 | frame 1; preceded by `[FX][res] bloom_mip created 960x540..120x67` |
| 3540 | 3694 | `Bloom` | 12.66 | frame 2 RT rebuild |
| 8225 / 14286 / 18163 / 21860 / 38465 / 45274 / 48875 / 64203 / 251806 | various | `Radiosity1` | 17.02, 10.82, 10.61, 11.78, 12.55, 11.86, 12.85, 13.25, 13.84 | **9 recurring 10–17 ms spikes** inside the 4-iteration radiosity stage; no resource-create log precedes them; SEQ 251806 is preceded by a periodic `MemPress` line (SEQ 251799) |
| 71030 | 57141 | `Velocity` | 13.21 | — |

Per-tag ≥1 ms counts: `Radiosity1` 11, `Bloom` 3, `MotionBlur` 2, `Velocity` 2, `SMAA` 1 **[M]**.
Threshold table in `...060424.log`/prior scan agrees in shape (Bloom spike = RT create; Velocity
max 0.33 ms) **[M]**.

---

## 6. Ranked likely FPS causes

Ranking covers both CPU-visible and inferred GPU causes; weights are inference from the evidence
**[INF]**. Each item has a probe and a concrete fix.

### 1. Write-through, double-line logging flood — proven, top actionable CPU cost

Evidence: 13.4 KB/frame, 91 physical lines/frame, ~91 `WriteFile`/frame, 2,692 lines/s, 395 KB/s
in `...163638.log`; 17.6 KB/frame / 2,538 `WriteFile`/s in `...060424.log`; every line under one
`CRITICAL_SECTION`, `FlushFileBuffers` at 1 Hz (`diagnostics.cpp:54, 86, 91`); 93.9% of bytes from
five streams, all of which are receipts, not logic **[M/V]**. Order-of-magnitude cost: 10–30 µs
per event × ~60 events/frame ≈ **0.6–1.8 ms/frame**, plus 1 blocking flush/s (can add a multi-ms
stall on a busy/AV-filtered volume), plus the receipt work below **[INF]**. Not sufficient alone
for 3 FPS (020418 proves low FPS at 8.8 KB/frame) **[M]**.

Probe: run one capture with `diagLevel = 2` (`skygfx.ini:93`) — `DiagThrottle` goes silent
(`diagnostics.cpp:1082`) — or temporarily build with `DIAGNOSTICS_DISABLED`; compare screenshot
FPS with `profilerEnable = 1` per-frame CPU (see §7). Also time one `dbglog` of a 560 B line with
QPC if a number is wanted.

Fix (ordered):
1. Gate the `PERF` ring put on `diag_perfEnabled()` (`diagnostics.cpp:373` before `:374`) — saves
   151,686 lines / 7.90 MB (11.4%) with `profilerEnable=0`.
2. Stop double-writing in normal runs: either drop the `[SEQ]` ring persistence when not
   crash-hunting, or keep only the ring (drop the timestamped `WriteFile`), or write both into one
   buffered `WriteFile` (e.g. 64 KB user buffer flushed on 1 s tick + on ERROR) — removes ~45,000
   `WriteFile`/run and the per-line `GetLocalTime`/`snprintf` cost.
3. Default `diagLevel` to 1 (or 2) for play captures; make the unthrottled probe paths respect
   `g_diagLevel` (BldBlack probe, WallDepth, TACveh budget, BldIblSamp).
4. Remove/move the four flood tags behind `diagLevel <= 0` (see 3-6 below); together they are
   82.5% of bytes.

### 2. Unmeasured GPU load: 8 radiosity flushes + 8 front-buffer copies per frame on a 2048² buffer

Evidence: `RadiosityFlush` 41,296 = **8.00/frame**; `UpdateFrontBuffer` 41,124 = **7.97/frame**;
both executed (coalesce returns before PERF); `radiosityRenderPasses = 4` (`skygfx.ini:218`), each
iteration = blur V + blur H + additive composite on `pRasterFrontBuffer` 2048×2048
(`postfx.cpp:2301-2358`, `2140-2150`); each `UpdateFrontBuffer` is a full copy +
`RwCameraEndUpdate`/`RwCameraBeginUpdate` (`postfx.cpp:1452-1472`, comment `:1523`: "the blit is
the expensive part (full-frame copy + the camera End/Begin flip)"); `bloomQuality=2`,
`motionBlurEnable=1`, `godRaysEnable=1` (`godRaysNumSamples=20`), `heightFogEnable=1`, `smaaEnable=1`
all on (`skygfx.ini:62,129-131,148,177,233`) **[M/V]**. CPU PERF total 0.39 ms/frame cannot see
DXVK async GPU cost; `...020418.log` (lowest log volume, 8.9 dispatches/s) shows logging is not the
only limiter **[M/INF]**.

Probe: enable `profilerEnable=1` + `profilerGpuTimers=1` (`skygfx.ini:206-207`; D3D9 timestamp
queries are already implemented, `diagnostics.cpp:1122-1167`) and capture a 30 s run; read GPU ms
for `Radiosity1`/`UpdateFrontBuffer`/`Bloom`/`SMAA`. Simultaneously A/B `radiosityRenderPasses = 1`
(8→2 flushes/frame, `skygfx.ini:218`) with `present` frame-time overlay.

Fix:
- Default `radiosityRenderPasses = 1` (the code path already supports it; `postfx.cpp:2241-2251`)
  — cuts 12 full-res passes from the chain with the least visual change.
- Make the radiosity work buffer/blur run at half resolution (the blur is a low-pass filter; the
  composite can upsample) — or at least clamp to the 1920×1080 camera rect instead of the padded
  2048² front buffer.
- Coalesce `UpdateFrontBuffer` calls in the same filter switch (UFB window already tracks
  generations, `postfx.cpp:1506-1538`); 8 copies/frame means the snapshot is stale-invalidated 8×
  per frame — aim for ≤2 (entry + after HUD).
- If still GPU-bound: gate `godRays`/`heightFog`/`motionBlur` behind a quality tier when FPS < target.

### 3. Per-mesh device round-trips on the building path (~361 callbacks/frame)

Evidence: `[BldDedup]` 600-call receipts → 1.86 M callbacks / 142 s = **~361/frame**
(`bld_receipts.cpp:4-14`; `buildingPipe.cpp:1877, 2085, 2206, 3757`). Per callback:
`bldSetTexture` does a device `GetTexture` verify on every dedupe hit (`bld_material.cpp:261-285`);
s1/s2 bind calls `bldSamplerForceLinear` → 5 `GetSamplerState` + up to 5 `SetSamplerState`
(`:73-126, 317-319`); stage 0 guard does `GetSamplerGet` + `GetLevelDesc` (`:164-181`); every mesh
runs `bldLegacyReceipt` and `bldWallDepthReceipt` pre-checks (`buildingPipe.cpp:1731-1746`,
`2056-2071`, `3680`). That is **thousands of D3D9/RW state calls per frame** (under DXVK each
`Get*`/`Set*` is a wrapper call) **[M/V/INF]**.

Probe: `profilerEnable=1` (`[Profiler] perf 1s` summary, `diagnostics.cpp:1508-1512`) or ETW/CPU
sampling during a 10 s drive; A/B one capture with the receipts compiled out (or `diagLevel=2`
which does not remove the getters — only the log lines — so also A/B the getter calls).

Fix:
- Convert the s1/s2 sampler guard to read the **rw** sampler state (or cache the preferred
  filter per raster) instead of 5 device `GetSamplerState` per bind; the receipt "dedupe" should
  keep a 32-entry seen table (like `:185-202`) and should never log when `wrote == 0` (removes
  59.4% of `[BldIblSamp]` events immediately).
- Cache the device `GetTexture` verification: verify once per callback or on rw-cache
  invalidation only (`bldInvalidateTexture` sites), not on every dedupe hit.
- Skip the `bldLegacyReceipt`/`bldWallDepthReceipt` pre-filters unless the receipt state is armed
  (e.g. one global `bool g_bldReceiptsArmed` set by a menu toggle or diagLevel).

### 4. `[TACveh]` 512-slot classifier cache thrash (device locks + DXT decode per frame)

Evidence: 9,542 collision lines = 1.85/frame at a hard cap of 2/frame (`vehicle_state.cpp:36-38`)
→ >2 evictions/frame; 22,419 classification lines (4.34/frame); `TexAlpha_ClassifyEx` does
`GetLevelDesc` on every call (`texalpha.cpp:183`) and `LockRect` + block decode on every miss
(`:227-277`); slot = `(tex >> 4) & 511` (`:194`) → low address bits collide heavily **[M/V]**.
Each collision also re-decodes the evicted texture next time it is drawn — a ping-pong that
repeats every frame for the same 2–3 textures (log shows the same `vehiclegeneric256` /
`vehiclelights128` / `bobcat92wheel64` slots evicting repeatedly) **[M]**.

Probe: count classifications with a cheap counter (not log); print per-session miss rate at
shutdown; run 10 s with cache size 4096 (4×/8-way) and compare `[TACveh]` counts and frame time.

Fix: enlarge to 4096 slots with 4-way associativity keyed on full `RwTexture*` pointer + `nameHash`
(`texalpha.cpp:194-204`), skip `GetLevelDesc` on hit (cache fmt/w/h in the entry and re-validate
only when the pointer changes), and keep the receipt budget but only log collisions when
`diagLevel <= 0`.

### 5. Recurring 10–17 ms stalls inside `Radiosity1` (9/142 s) and first-use shader hitches

Evidence: §5 table — 9 `Radiosity1` spikes of 10.6–17.0 ms with no preceding resource log;
`MotionBlur` 37.69/31.56 ms right after its shader handle first appears; `SMAA` 50.68 ms on frame
~2; `Bloom` 30.88/12.66 ms at bloom_mip creation; `Velocity` 13.21 ms **[M]**. Sum ≈ 291 ms/142 s
= ~0.2% wall time → hitches, not the sustained limiter, but they are visible stutters and one
30–50 ms spike is a 2–3 frame drop at 30 fps.

Probe: with `profilerGpuTimers=1` see whether `Radiosity1` spikes are GPU (queue drain) or CPU
(QPC wall time includes a driver `Present`/`LockRect` stall); correlate with the 1 Hz
`FlushFileBuffers` tick (`diagnostics.cpp:54`) and with `MemPress` (`GetAvailableTextureMem`,
`diagnostics.cpp:591`, every 2 s via `diag_memPressTick`, `:646`) by timestamp.

Fix: pre-create all shaders/RTs at device reset/load instead of first use (the CreateShaders
phase at boot already builds the 22 shaders in 139 ms — the `MotionBlur_Burnout` handle shown at
boot `0CC9B800` appears to be a lazy second shader; move it into `CreateShaders`,
`pipeline_shaders.cpp:418-618`); move the 1 Hz `FlushFileBuffers` off the render thread (or drop
it for `diagLevel >= 1`); keep the radiosity work buffer allocation out of the frame path (it is
already guarded, but check resolution-change rebuilds, `postfx.cpp:2184-2200`).

### 6. `[BldBlack]` probe flood (binary is pre-fix; verify after rebuild)

Evidence: 79,484 lines / 25.17 MB (36.5%) in 163638; 289,744 lines in 004315; 39,742 events all
`probe=1`, zero verdicts; max 34 lines/frame. Each line costs a 64-vertex scan + 7 state reads +
560 B format + 2 writes **[M/V]**. Tree already caps probes to 4 per pipe per process
(`bld_receipts.cpp:842, 850-861`) — **fix exists in tree, re-run to confirm**; do not count this
as an open fix item beyond verification.

Probe: rebuild + one 3-minute run; expect `[BldBlack]` ≤ 8 lines (+ verdict lines only when a
black material actually occurs).

### 7. Explicit non-causes (evidence against)

- **`[ResetChurn]`**: 2 resets per session in every run that logs it: `gen=0 interval_ms=0
  same_params=0` then `gen=1 interval_ms=25328/17937/28812 same_params=0` (`...163638.log`
  06:26:33.229 & 06:26:58.560; `...060424.log` 05:09:03.273 & 05:09:21.216). No `same_params=1`
  retry churn; both resets are the normal startup sequence (device creation + first scene
  setup). Source semantics: `postfx.cpp:6020-6077` (state at `:6038-6041`, emitted before
  release at `:6077`) **[M/V]**.
- **`[VBPool]`**: 163638 live 1→11→39, 533 KB, `destroyed=0`; 060424 reaches 833 live / 6,541 KB
  in ~100 s with `destroyed=0` — growth is per resEntry, not per-frame; no destroy churn
  (`buildingPipe.cpp:3970-3996`) **[M/V]**. Watch the unbounded `destroyed=0` growth in a long
  session, but it is not a per-frame cost.
- **`[LoadTime]` / shader creation**: boot-only. 163638: dllmain_delayed_patches 223.8, chars 0.2,
  texdb 0.0, corona 0.2, dllmain 295.9, plugin_attach 29.9, after_stream_ini 25.3,
  initialise_game 13,442.0 (game load), first_render_scene 13.5 ms (`main.cpp:440-500, 611-813`;
  9 phases × 2 lines = 18 lines). CreateShaders 06:26:28.844→06:26:28.983 = **139 ms** for ~22
  shaders (`pipeline_shaders.cpp:418, 618`) — irrelevant to in-game FPS **[M/V]**.
- **SSAO**: off (`skygfx.ini:239`, all `[PostFX-REPORT]` lines `SSAO=0`, `PERF [SSAO]` 0.00 ms avg)
  **[M/V]**.
- **`PERF` scope CPU**: 0.39 ms/frame total — too small by itself; see §7 caveat.

---

## 7. What is not measured

- **No frame-time, FPS or GPU-time receipt exists in these logs.** `profilerEnable=0`,
  `profilerGpuTimers=0` (`skygfx.ini:206-207`), one `[Profiler] OFF (profilerEnable=0)` line per
  session. `PERF` is CPU QPC around the call only; under DXVK a GPU-heavy pass can report ~0 ms.
  The 3 FPS screenshot cannot be attributed with certainty from these files alone; the
  `...020418.log` session (1.6 dispatches/s at 8.8 KB/frame) is the counter-example that log
  volume is not the sole limiter **[M/INF]**.
- **SEQ `FRAME` attribution is approximate**: the ring persists in batches of 8, so a `[SEQ]`
  batch carries the frame number at persist time (e.g. one frame number can show 8 `PERF [SMAA]`
  entries). Use per-session totals, not per-frame counts from `FRAME` **[V]**.
- **`...004315.log` (11:26) and `...005040.log` have no `[WallDepth]` and the 11:26 log has no
  `PERF [SMAA]`/`[RadiosityFlush]`** — it was an earlier build/config; compare like-for-like
  only on tags present in both **[M]**.
- The live `skygfx_dbg.log` (17:18, 196 lines) is boot-only (no gameplay frames) and the deployed
  `skygfx.asi` is newer (19:10); **no post-fix gameplay log exists yet** **[M]**.

---

## 8. Fix list (documentation only)

1. `diagnostics.cpp:373` — make the `PERF` ring put conditional on `diag_perfEnabled()`; removes
   151,686 lines / 7.9 MB (11.4%) in the 16:36 run.
2. `diagnostics.cpp:350, 346, 86` — single batched write per line (or drop the `[SEQ]` duplicate
   in normal runs) and a buffered flush; stop paying one `WriteFile` + `GetLocalTime` + `snprintf`
   per event (~91/frame currently).
3. `bld_material.cpp:127-146` — fix `[BldIblSamp]` dedupe to a 32-entry seen-set and suppress
   `wrote == 0` receipts (59.4% of that tag); reuse the pattern already at `:185-202`.
4. `bld_material.cpp:73-89, 317-319` + `buildingPipe.cpp` receipts — replace per-bind device
   `GetSamplerState`/`GetTexture` round-trips with rw-cache reads or per-callback caching; arm
   receipts via one gate. (Biggest unmeasured per-frame CPU lever: ~361 callbacks/frame.)
5. `texalpha.cpp:183, 194` — 4-way/4096-slot classifier cache, no `GetLevelDesc` on hits; removes
   the observed ≥2/frame lock+decode evictions.
6. `skygfx.ini:218` + `postfx.cpp:2301-2332` — default `radiosityRenderPasses = 1`, run blur at
   half resolution; coalesce the 8 `UpdateFrontBuffer` copies/frame to ≤2.
7. Verify the in-tree `[BldBlack]` probe cap (`bld_receipts.cpp:842-861`) with a fresh run; keep
   `diagLevel = 1`/`2` for play captures.
8. Measure before/after with `profilerEnable=1` + `profilerGpuTimers=1` (`skygfx.ini:206-207`):
   the current corpus has zero GPU timing, and all CPU `PERF` totals sum to 0.39 ms/frame.

Fix type: docs | Duration: 2026-12-23 17:36–19:26 UTC | Files: docs/reports/fps-causes.md
