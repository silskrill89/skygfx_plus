# Attribution Artifact — sessions × screenshots × defect classes

Lane: ATTRIBUTION. Read-only analysis of the December 2026 San Andreas session logs,
the ShareX screenshot folder and the repo state. Date of analysis: 2026-12-20.

**Headline:** the log record covers 10 sessions (11 counting the live one) between
Dec 14 23:13 and Dec 20 19:24. Every defect class catalogued in
`docs/artifacts/screenshot-catalog-2026-12.md` first appears **after the last log
of Dec 18 17:56 and before the next log of Dec 20 19:17** (31 of 32 catalogued
defect shots have no log coverage). Only the black-wedge class has one in-session
witness: `gta_sa_V9jRqVfwDE.jpg` at Dec 18 17:55, during session S9.

---

## 0. Confidence key

| Level | Meaning |
|---|---|
| HIGH | Defect and the owning code path are both directly evidenced in the same session log. |
| MEDIUM | Defect screenshot falls in the same session/build as the suspect feature, but no direct error line names the defect. |
| LOW | Defect falls in a log gap; attribution is by nearest build + working-tree diff only. |

---

## 1. Sources and method

### Logs (E:\games\gtasa_skygfx_plus)

| File | Size | Last write |
|---|---|---|
| skygfx_dbg.log | 1.9 MB when first read → 64 KB at 19:24 | Dec 20 19:24 (LIVE) |
| skygfx_dbg.prev.log | 137 KB | Dec 14 23:14 |
| skygfx_dbg_2026-12-14.prev.log | 21 KB | Dec 14 23:39 |
| skygfx_dbg_2026-12-14.log | 1.37 MB | Dec 14 23:51 |
| skygfx_dbg_2026-12-15.prev.log | 295 KB | Dec 15 00:34 |
| skygfx_dbg_2026-12-15.log | 258 KB | Dec 15 00:41 |
| skygfx_dbg_2026-12-17.prev.log | 1.01 MB | Dec 17 23:20 |
| skygfx_dbg_2026-12-17.log | 10.9 MB | Dec 17 23:50 |
| skygfx_dbg_2026-12-18.prev.log | 4.55 MB | Dec 18 05:04 |
| skygfx_dbg_2026-12-18.log | 25.3 MB | Dec 18 17:56 |

**Live-log caveat (important):** `skygfx_dbg.log` was being written by a running game
during this analysis. Its content was truncated and rewritten at **19:23:44** while
being read. The 19:17–19:21 session content below survives only as excerpts
captured in this conversation; the 19:23+ session was read fresh. Any re-run of
this analysis will see different content in that file.

### Screenshots

`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` holds 1035 files
(923 `gta_sa_*`). **ShareX names are random hashes** (`gta_sa_<hash>.png`), so the
timestamp is the file **mtime**, not something encoded in the filename. Mapping
rule used: a shot belongs to a session if it is inside that session's window or
within 60 minutes of it; otherwise it is "no log coverage".

### Repo / git state

- HEAD: `24d911a` 2026-12-17 17:21 `fix: restore legacy vehicle pipe parity and glass/env reflections`.
- Working tree heavily modified: 104 files, +25 249 / −7 501 vs HEAD (src, shaders,
  resources, premake). `git diff --stat` includes `postfx.cpp` +4 814/−…,
  `buildingPipe.cpp` +1 699, `vehiclePipe.cpp` +1 537, `main.cpp` +1 607,
  `pipelinecommon.cpp` +982, `normalmap.cpp` +294, `PBR_Common.hlsl`,
  `VehiclePBR_Modern.hlsl`, `buildingPBRVS.hlsl`, etc.
- Commit dates in history are unreliable as session anchors (several sessions ran
  uncommitted working-tree builds), so attribution below uses **build stamps** from
  the logs, not commit hashes.

---

## 2. Session timeline

Build lineage is the `SESSION-START … built=` stamp of the running module and the
`[BUILD] asipath=… size=… mtime=… built=…` stamp of the ASI on disk. They do not
always agree (the running module can be older or newer than the file on disk),
which is flagged where it happens.

| # | Window | Log | Build marker | ASI size | Module built | Disk ASI mtime / built |
|---|---|---|---|---|---|---|
| S1 | Dec 14 23:13:31–23:14:59 | skygfx_dbg.prev.log | corona-flush-shield | 2 616 832 | Dec 9 18:14:59 | 23:10:45 / Dec 14 20:49:00 |
| S2 | Dec 14 23:39:07–23:39:09 | 2026-12-14.prev.log | corona-flush-shield | 2 619 392 | Dec 14 23:26:14 | 23:32:12 / Dec 14 23:27:57 |
| S3 | Dec 14 23:40:06–23:51:33 | 2026-12-14.log | corona-flush-shield | 2 619 392 | Dec 14 23:26:14 | 23:39:09 / Dec 14 23:27:57 |
| S4 | Dec 15 00:32:46–00:34:19 | 2026-12-15.prev.log | corona-flush-shield | 2 619 904 | Dec 15 00:01:46 | 00:31:57 / Dec 14 23:27:57 |
| S5 | Dec 15 00:40:39–00:41:48 | 2026-12-15.log | corona-flush-shield | 2 619 904 | Dec 15 00:01:46 | 00:39:30 / Dec 14 23:27:57 |
| S6 | Dec 17 23:19:02–23:20:05 | 2026-12-17.prev.log | corona-flush-shield | 2 640 384 | Dec 17 20:36:10 | 23:14:53 / Dec 17 20:36:10 |
| S7 | Dec 17 23:42:06–23:50:38 | 2026-12-17.log | corona-flush-shield | 2 640 896 | Dec 17 20:36:10 | 23:39:31 / Dec 17 20:36:10 |
| S8 | Dec 18 05:02:37–05:04:29 | 2026-12-18.prev.log | corona-flush-shield | 2 671 104 | Dec 18 00:55:06 | 05:02:08 / Dec 18 00:55:07 |
| S9 | Dec 18 17:41:39–17:56:36 | 2026-12-18.log | corona-flush-shield | 2 671 104 | Dec 18 00:55:06 | 05:02:08 / Dec 18 00:55:07 |
| S10a | Dec 20 19:17:32–19:21:02 | skygfx_dbg.log (captured) | DrawSMAA-hoist d0886dd+1 | not logged | not logged | not logged (new format has no `[BUILD]` line) |
| S10b | Dec 20 19:23:44–19:24+ | skygfx_dbg.log (live) | DrawSMAA-hoist d0886dd+1 | not logged | not logged | not logged |

Build marker strings are hand-maintained and coarse ("corona-flush-shield"
persists across five different ASI sizes), so the size/stamp columns are the
real lineage.

### Active features per session (from log content)

| # | PostFX flags (from `[PostFX-REPORT]`) | Feature deltas / notable diagnostics |
|---|---|---|
| S1 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | SMAA-DIAG, MirrorPass, EnvMap, texdefs, BldOpacity, ForwardPlus; 3 PostFX reports |
| S2 | (no PostFX report) | 55 shaders created, short 2 s session |
| S3 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | 58 PostFX reports; VehiclePBR/water/Ped/BldZW/EnvMap spam; crash receipts |
| S4 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | 8 PostFX reports; Ped/VehiclePBR/VehOpacity; crash receipts |
| S5 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | 6 PostFX reports; crash receipts |
| S6 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | **first** `[VehLight]`, `[DecalTrace]`, `[ReflTrace]` lines |
| S7 | SSAO=0 smaa=1 normalBuf=1 pipeChain=0 | traces heavy: ReflTrace 12 788, GlassTrace 12 515, DecalTrace 11 223, VehLight 1 252; 15 crash-related lines |
| S8 | SSAO=0 smaa=1 normalBuf=1 **pipeChain=1** | first `RpNormMapPluginAttach FAILED` = 3 964; GlassTrace/ReflTrace/DecalTrace; VehLight 289 |
| S9 | SSAO=0 smaa=1 normalBuf=1 **pipeChain=1** | `RpNormMapPluginAttach FAILED` = 21 018; traces: Refl 23 735 / Glass 22 973 / Decal 22 661; VehLight 2 658; `[perf]` 435 |
| S10a/b | SSAO=0 smaa=1 **normalBuf=0 pipeChain=0** | `normalmap_init()` hook, moon-mask hook, MirrorPass hook (0x53EABA), ShadowContract install **SKIPPED (shadowContractEnable=0)**, flushshield OK ×3, PBRConst/BldDedup/SkyRT/CoronaBlend diagnostics; `FindResource FAILED` for 12 postfx IDs (261,262,265–274 = grain, CA, DOF, tonemap LUT, bloom, sunshafts) |

Notes:
- **`[RESET]` lines: zero** in all ten logs (case-insensitive search).
- No `makePS` / shader-creation failures in S1–S9. S10 is the first session with
  missing shader resources.
- Crash receipts in S3/S4/S5/S7/S9 are attributed by the log itself to
  `Renewed120.asi` (`[crashbudget] … last mod=Renewed120.asi`). The `CRASH[n]`
  lines are the receipt handler's dumps (scope=(none)), not a skygfx SEH hit, so
  they are **not** usable to attribute the visual defects.
- Hook set S1–S9: `CPostEffects::Initialise`, `InitialiseGame`, `TexDefsExternalInit`,
  `hookBuildingPipe`, `hookVehiclePipe`, WaterLevel ×3 (RenderAndEmptyRenderBuffer,
  RenderWakeSegment, RenderWater). S10 drops `TexDefsExternalInit` and the two
  inline-flush Water hooks, adds `normalmap_init()` and `moon mask -> 0x713C4C`.

---

## 3. Screenshot → session mapping

Catalogued defects (`screenshot-catalog-2026-12.md`, 30 rows + 2 appendix) grouped
by capture cluster:

| Capture cluster | Files | Maps to session | Notes |
|---|---|---|---|
| Dec 18 17:44–17:55 | 18 shots incl. appendix `V9jRqVfwDE` | **S9** | `V9jRqVfwDE` FPS counter reads build `B 12-18 05:02` = S9 disk ASI mtime 05:02. Black tree shapes + blob shadow visible here. |
| Dec 18 21:02 | `TCJKAGD808`, `XHM6QSk5c6` | none | Whole-black frame, yellow triangle. |
| Dec 19 23:23–23:37 | 7 shots | none | Near-black scenes, black wedges, palm alpha corruption. |
| Dec 20 00:46 | 7 shots | none | Black wedges, yellow vegetation, shadow blotches, near-black. |
| Dec 20 01:06–01:19 | 11 shots | none | Black wedges, missing HUD, light-fixture artifacts, paint banding. |
| Dec 20 03:59–04:00 | 4 shots | none | Patchy black ground shadows, black car roof. |
| Dec 20 06:33 | 3 shots | none | Not catalogued in detail. |
| Dec 20 19:17–19:21 | 22 shots | **S10a** | Not yet catalogued. |

Older clusters that do map: S1 11 shots (Dec 14 23:16–23:17), S2 18 (23:29–23:37),
S3 41 (23:40–Dec 15 00:11), S4 9 (00:28–00:33), S5 0, S6 8 (Dec 17 22:25–23:20),
S7 14 (23:42–Dec 18 00:16), S8 8 (04:48–05:04). 619 `gta_sa_*` shots are more than
60 min from any surviving log (mostly Dec 1–11, before this log set).

---

## 4. Per-defect-class attribution table

Defect classes are taken from the catalog and the three per-screenshot reports
(`docs/reports/screenshots/*.md`, which classify black wedges as "black
shader/texture output (b)", ground blotches as "alpha/blend/colour-state
corruption (d)", near-black scenes as "building-pipeline shader/texture failure").

| Class (group) | First seen | Sessions active then | Active features then | Most likely owner file(s) | Confidence |
|---|---|---|---|---|---|
| **LIGHTS** — whole-scene black/unlit (9) | Dec 18 21:02 | none (gap S9→S10); nearest S9 | S9 build (Dec 18 00:55): pipeChain=1, normalBuf=1, corona-flush-shield, traces, 21 018 normalmap attach failures | `src/render/postfx.cpp` (colour filter/tonemap), `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/include/PBR_Common.hlsl`, `src/render/pipelinecommon.cpp` | LOW |
| **LIGHTS** — light-fixture artifact, black rect + glow (2) | Dec 20 01:17 | none | nearest S9; S10 build later misses bloom/DOF/sunshaft shader resources | `src/render/coronaShield.cpp`, `src/render/vehiclePipe.cpp`, `src/render/postfx.cpp` | LOW |
| **LIGHTS** — car-paint banding / washed out (2) | Dec 20 01:17 | none | nearest S9 | `src/render/vehiclePipe.cpp`, `shaders/ps/VehiclePBR_Modern.hlsl`, `src/render/pipelinecommon.cpp` (`pipeUploadPBR`) | LOW |
| **ALPHAS** — black untextured geometry / wedge (16) | Dec 18 17:55 (`V9jRqVfwDE`) | **S9** | pipeChain=1, normalBuf=1, `RpNormMapPluginAttach FAILED` ×21 018, Refl/Glass/Decal traces, VehLight diag, build Dec 18 00:55 | `src/render/buildingPipe.cpp`, `src/render/pipelinecommon.cpp`, `shaders/buildingPipePS.hlsl`, `src/rw/normalmap.cpp` | MEDIUM |
| **ALPHAS** — missing/wrong texture on meshes or vegetation (5) | Dec 19 23:37 | none | nearest S9 | `shaders/ps/TreeAlpha.hlsl`, `src/extras/texdb.cpp`, `src/render/buildingPipe.cpp` | LOW |
| **ALPHAS** — HUD missing entirely (10) | Dec 20 01:17 | none | nearest S9 | `src/render/postfx.cpp` (front-buffer raster / DrawFinalEffects), MirrorPass in `src/render/mirrorPass.cpp` | LOW |
| **SHADOWS** — patchy black ground blotches (5) | Dec 20 00:46 | none | nearest S9; in S10 `shadowContractEnable=0` so ShadowContract hooks are installed but inactive | `src/render/postfx.cpp` + `shaders/ps/SSAO.hlsl`, `shaders/include/PBR_Common.hlsl` (cloud shadow), `src/render/buildingPipe.cpp` (BldZW/BldOpacity), `src/render/shadowContract.cpp` (inactive) | LOW |
| **SHADOWS** — black blob under car | Dec 18 17:55 | **S9** | as ALPHAS/S9 row | `src/render/vehiclePipe.cpp`, `src/render/postfx.cpp` | LOW–MEDIUM |

Group roll-up: LIGHTS 3 rows (LOW), ALPHAS 3 rows (1 MEDIUM, 2 LOW),
SHADOWS 2 rows (LOW / LOW–MEDIUM).

---

## 5. What the logs actually prove

1. **Normalmap attach breaks exactly at the Dec 18 00:55 build.** `RpNormMapPluginAttach FAILED`
   is 0 in S1–S7, then 3 964 (S8) and 21 018 (S9); `pipeChain` flips 0→1 in the same build.
   The only catalogued defect with an in-session witness (black wedges, Dec 18 17:55)
   is from S9. Owner: `src/rw/normalmap.cpp` (attach/registration), with
   `src/render/buildingPipe.cpp` as the consumer.
2. **The worst defect cluster has no logs.** All Dec 18 21:02 – Dec 20 06:33 shots
   (including every HUD-missing, light-artifact and shadow-blotch case) fall in the
   gap between S9 (ends 17:56) and S10 (starts 19:17). Attribution there is by
   nearest build only; no log line names these failures.
3. **The S10 build is the first with missing shader resources:** `FindResource FAILED`
   for postfx IDs 261, 262, 265–274 (grain, CA, DOF CoC/Bokeh/Tent/Combine,
   tonemap LUT, bloom extract/down/up/composite, sunshafts) and `normalBuf=0`.
   Both are live risks for the 19:17–19:21 screenshots, but neither is proven to
   cause a specific catalogued defect.
4. **No `[RESET]` events exist** in any log, so the ARCH-4/Reset lane cannot be
   connected to observed defects from these logs.
5. **Crash receipts are not skygfx attribution evidence** in this window: the log
   attributes them to `Renewed120.asi`.
6. **The log set is lossy and live.** Rotation keeps ~2 days at a time
   (`skygfx_dbg_YYYY-MM-DD.log`), the current file is truncated on each game
   start, and it changed under this analysis at 19:23:44.
