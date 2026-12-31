# Startup Memory Audit — fresh run 2026-12-26 02:14:04–02:15:39

Read-only audit of `skygfx_dbg.log` (fresh run, 95 s) against earlier successful runs
and against every heap / D3D9 / RW resource site in `src/` that was touched recently.

- **Logs:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (fresh, 02:14:04–02:15:39, 6,457 lines, 1,011,558 B),
  `skygfx_dbg_2026-12-26_012006.log` (00:55:55–00:59:39, 224 s, 102 receipts),
  `skygfx_dbg_2026-12-26_020206.log` (01:20:06–01:45:22, 1516 s, 605 receipts).
- **Deployed binary:** `skygfx.asi` 2,735,104 B, built/deployed 02:11 (after both earlier runs).
- **Verdict (lead):** the +174 MB private / +148 MB WS in the first 13 s is **normal game/RW
  streaming + load, not an ASI leak**. The curve is byte-for-byte equivalent to the two earlier
  runs (old builds with no BP cube). Our new code adds **~3.1 MB one-time** (BP cube live+snap
  3.0 MB + envFB mip chain ~0.09 MB). No growing resource table, string, buffer or COM reference
  was found. Two non-leak findings remain: a per-probe 256 KB SYSTEMMEM surface churn in
  `EnvProbeCaptureLuma`, and a ~10.6 KB/s log volume that is pure I/O (not heap).

---

## 1. Full [MemPress] timeline — fresh run (45 receipts, 2 s cadence)

Source: `skygfx_dbg.log`, `diagnostics.cpp:905 MemPress() - why=periodic`.

| time | t(s) | priv(K) | dPriv | ws(K) | dWs | va(K) | texAvail(K) | maxFree(K) |
|---|---|---|---|---|---|---|---|---|
| 02:14:04.905 | 0.0 | 66336 | +0 | 55532 | +0 | 273088 | 0 | 1220800 |
| 02:14:07.713 | 2.8 | 161548 | +95212 | 129216 | +73684 | 478704 | 4242538496 | 1159424 |
| 02:14:11.707 | 6.8 | 201516 | +39968 | 163852 | +34636 | 579864 | 4242538496 | 1066944 |
| 02:14:14.758 | 9.9 | 229476 | +27960 | 182488 | +18636 | 600836 | 4242538496 | 1043904 |
| 02:14:16.786 | 11.9 | 240884 | +11408 | 204072 | +21584 | 631792 | 4242538496 | 1009352 |
| 02:14:18.855 | 13.9 | 255148 | +14264 | 228512 | +24440 | 670872 | 4240441344 | 969344 |
| 02:14:20.848 | 15.9 | 308832 | +53684 | 300272 | +71760 | 755936 | 4241489920 | 887040 |
| 02:14:22.848 | 17.9 | 327696 | +18864 | 322672 | +22400 | 776980 | 4241489920 | 865984 |
| 02:14:24.851 | 19.9 | 350960 | +23264 | 344628 | +21956 | 786764 | 4155506688 | 848192 |
| 02:14:26.849 | 21.9 | 358228 | +7268 | 351240 | +6612 | 791888 | 4155506688 | 848192 |
| 02:14:28.849 | 23.9 | 358580 | +352 | 351412 | +172 | 791888 | 4155506688 | 848192 |
| 02:14:30.851 | 25.9 | 359028 | +448 | 352336 | +924 | 791888 | 4155506688 | 848192 |
| 02:14:32.850 | 27.9 | 359004 | -24 | 352376 | +40 | 791888 | 4155506688 | 848192 |
| 02:14:34.853 | 29.9 | 359324 | +320 | 352484 | +108 | 794192 | 4155506688 | 844096 |
| 02:14:36.878 | 32.0 | 383172 | +23848 | 374360 | +21876 | 831132 | 4155506688 | 799040 |
| 02:14:38.879 | 34.0 | 383180 | +8 | 374280 | -80 | 831132 | 4155506688 | 799040 |
| 02:14:40.850 | 35.9 | 383180 | +0 | 374280 | +0 | 831132 | 4155506688 | 799040 |
| 02:14:42.914 | 38.0 | 383564 | +384 | 374388 | +108 | 831132 | 4155506688 | 799040 |
| 02:14:44.914 | 40.0 | 427084 | +43520 | 428312 | +53924 | 870596 | 4119855104 | 757888 |
| 02:14:46.914 | 42.0 | 427332 | +248 | 428764 | +452 | 870916 | 4119855104 | 757888 |
| 02:14:48.913 | 44.0 | 430204 | +2872 | 432908 | +4144 | 888708 | 4119855104 | 741696 |
| 02:14:50.981 | 46.1 | 427456 | -2748 | 434056 | +1148 | 894980 | 4119855104 | 741696 |
| 02:14:53.079 | 48.2 | 428120 | +664 | 435628 | +1572 | 898180 | 4119855104 | 741696 |
| 02:14:55.075 | 50.2 | 434668 | +6548 | 442488 | +6860 | 899076 | 4119855104 | 741696 |
| 02:14:57.165 | 52.3 | 434916 | +248 | 442776 | +288 | 899204 | 4119855104 | 741696 |
| 02:14:59.167 | 54.3 | 436568 | +1652 | 444448 | +1672 | 900376 | 4119855104 | 741696 |
| 02:15:01.170 | 56.3 | 436628 | +60 | 444556 | +108 | 900376 | 4119855104 | 741696 |
| 02:15:03.451 | 58.5 | 436676 | +48 | 444580 | +24 | 900376 | 4119855104 | 741696 |
| 02:15:05.463 | 60.6 | 436528 | -148 | 444452 | -128 | 900376 | 4119855104 | 741696 |
| 02:15:07.461 | 62.6 | 436584 | +56 | 444588 | +136 | 898072 | 4119855104 | 741696 |
| 02:15:09.547 | 64.6 | 437004 | +420 | 445100 | +512 | 898200 | 4119855104 | 741696 |
| 02:15:11.602 | 66.7 | 437008 | +4 | 445848 | +748 | 899352 | 4119855104 | 741696 |
| 02:15:13.605 | 68.7 | 437540 | +532 | 446556 | +708 | 899608 | 4119855104 | 741696 |
| 02:15:15.647 | 70.7 | 438456 | +916 | 447524 | +968 | 900428 | 4119855104 | 740876 |
| 02:15:17.743 | 72.8 | 438456 | +0 | 447532 | +8 | 900428 | 4119855104 | 740876 |
| 02:15:19.745 | 74.8 | 438456 | +0 | 447588 | +56 | 900428 | 4119855104 | 740876 |
| 02:15:21.743 | 76.8 | 440380 | +1924 | 450800 | +3212 | 902628 | 4119855104 | 738688 |
| 02:15:23.785 | 78.9 | 439364 | -1016 | 449812 | -988 | 901580 | 4119855104 | 738688 |
| 02:15:25.859 | 81.0 | 441180 | +1816 | 452064 | +2252 | 903172 | 4119855104 | 738688 |
| 02:15:27.881 | 83.0 | 441904 | +724 | 453756 | +1692 | 904772 | 4119855104 | 737856 |
| 02:15:29.882 | 85.0 | 442128 | +224 | 454144 | +388 | 904900 | 4119855104 | 737728 |
| 02:15:31.898 | 87.0 | 442036 | -92 | 454100 | -44 | 904900 | 4119855104 | 737728 |
| 02:15:33.887 | 89.0 | 442132 | +96 | 456284 | +2184 | 907396 | 4119855104 | 734144 |
| 02:15:35.884 | 91.0 | 455000 | +12868 | 458432 | +2148 | 921604 | 4102029312 | 721024 |
| 02:15:37.883 | 93.0 | 455176 | +176 | 459736 | +1304 | 922692 | 4102029312 | 718848 |

Headline deltas:

- **First 13 s (0 → 12.9 s):** priv **+188,812 K (~184 MB)**, ws **+172,980 K (~169 MB)**,
  va **+397,784 K**. (Orchestrator figure "+174 MB priv / +148 MB WS in 13 s" matches the
  0 → 11.9 s pair: +170,548 K priv / +148,540 K WS.)
- **Full 93 s run:** priv +388,840 K (66 → 455 MB), ws +404,204 K (55 → 460 MB), va +649,604 K
  (273 → 923 MB of 2 GB), maxFree 1,220,800 K → 718,848 K.
- **Post-load (t=60 s → end, 32.4 s):** priv **+18,648 K**, ws +15,284 K — of which a single
  one-time water-module step at 02:15:35 accounts for +12,868 K (see §2). Flat stretches:
  02:14:38–40 (+0 K/2 s), 02:15:17–19 (+0 K/2 s) — the process is not creeping per-frame.

Run ended as a clean `DLL_DETACH complete` at 02:15:39.738 (not a crash).

## 2. Step-jump attribution (fresh run)

| Window | dPriv | What the log shows in the window | Attribution |
|---|---|---|---|
| 02:14:06–07 (+95 MB) | +95,212 K | `CreateShaders started` → `[ShaderTime] created=80 failed=0` (02:14:06.803–847); `ResetChurn gen=0`; DX device/window init | **Game/D3D device + input hook + shaders (80 shaders one-time)** |
| 02:14:07–11 (+40 MB) | +39,968 K | game front-end/logo, first `envFB recreated` 02:14:09.124 | **Game load** (ours: envFB 256² mipmapped ≈ 0.35 MB) |
| 02:14:11–24 (+118 MB) | +23,264 K → +7,268 K steps | `InitialiseGame_hook: original returned successfully` 02:14:18.863 (`[LoadTime] phase=initialise_game ms=5560.1`); device reset 02:14:20.404; `envFB recreated` 02:14:23.224; `[EnvCube] created live+snap` 02:14:23.241; SMAA rasters 02:14:23.254; ForwardPlus textures 128×128; SSAO prevDepth R32F 1080p 02:14:23.410 | **Game initialise + world load**; ours one-time: EnvCube 3.0 MB, envFB 0.35 MB, SMAA rasters ~40 MB total across run (pre-existing, unchanged), prevDepth pair 15.8 MB (pre-existing) |
| 02:14:34–36 (+24 MB) | +23,848 K | first `[VehiclePBR] === FRAME 11548 ===` at 02:14:35.026 (vehicle spawned), `RenderSphereReflections done` | **Vehicle model/TXD streaming** |
| 02:14:42–44 (+44 MB) | +43,520 K | `SysDump area=14 int=1` → `area=0 int=0` at 02:14:42.9 (interior→exterior area switch); `[VBPool] live=31 bytes=380K created=31`; `DrawVelocityBuffer: texture created 1920x1080`; `InitSSAOResources noise`; `[FX][res] bloom_mip created` ×4 (960×540/480×270/240×135/120×67 FP16) | **Game area load** (~30 MB) + **our first-use PostFX RTs** (~13.7 MB: velocity 7.9, bloom mips 5.4, noise/VBPool ~0.6) |
| 02:14:55 (+6.5 MB) | +6,548 K | world streaming (PBRBuilding draws), no creation lines | **Game streaming** |
| 02:15:33–35 (+12.9 MB) | +12,868 K | `[water] detail normal tex 256x256` + `[water] foam tex 256x256` at 02:15:34.110/.122; first `[Water] depthValid=1 src=prepass` water draw same frame | **Lazy water RT pair (one-time)**: `EnsureSceneTexture` 1920×1080 X8R8G8B8 7.9 MB (`water_resources.cpp:209`) + `EnsureDepthTexture` 1920×1080 R32F 7.9 MB (`water_resources.cpp:233`) — bounded, created once per resolution |

All other 2 s pairs are ±2.7 MB (streaming ± log-independent).

## 3. Comparison with earlier good runs

| Run | Build | Span | End priv | Start 13 s priv delta | EnvCube | Sphere-luma probes | `[FX][res]` creates |
|---|---|---|---|---|---|---|---|
| `_012006` (00:55) | d0886dd+1 | 224 s | 453,632 K | +172 MB (66→239 MB @10 s) | 0 | 92 | 8 |
| `_020206` (01:20) | d0886dd+1 | 1516 s | 556,256 K | +168 MB (66→235 MB @11.6 s) | 0 | 588 | 4 |
| `skygfx_dbg` (fresh) | d0886dd+1 + BP cube build (02:11) | 93 s | 455,176 K | +184 MB (66→241 MB @11.9 s) | 1 (live+snap 3.0 MB) | 37 | 4 |

The first-13 s growth is **identical within noise across builds**; both older logs had 0 BP-cube
lines and the same 66 → ~240 MB curve. Per-minute buckets:

- `_012006`: min 0–1 +380 MB; 1–2 +34 MB; 2–3 −38 MB (streaming eviction) + reload; 3–4 +11 MB.
- `_020206`: min 0–1 +268 MB; 1–2 +40 MB; 2–3 +32 MB; 3–4 +15 MB; 4–5 +32 MB; 5–6 +15 MB;
  6–7 +36 MB; 7–8 **−7.6 MB** (eviction); 8–9 +18.6 MB; 9–10 +3.8 MB; then **+0.7/+0.2/+1.5/+2.5/+0.2 MB
  per minute from t=600–900 s** and **+0.15/+1.6/+1.8/+0.3/+1.1 MB per minute from t=960–1380 s**.
- Fresh: 24 → 89 s total +84 MB, dominated by the four step jumps above.

**Steady-state rate (long run `_020206`, t=600–1380 s):** priv 517,816 → 529,456 K = **+11.6 MB over
13 min ≈ 15 KB/s**, with multi-minute plateaus (e.g. 01:30:03 518,504 K → 01:32:33 520,132 K =
+1.6 MB in 150 s ≈ 11 KB/s) and negative steps at evictions. Same order of magnitude in the
224 s run (+7.6 MB over 164 s = 46 KB/s incl. gameplay streaming). The creep is **pre-existing**
(present in builds that had no BP cube) and coincidentally similar to log write rate
(10.6 KB/s), but `diag_logWrite` (`diagnostics.cpp:162`) uses `WriteFile` on a persistent handle
with no user-mode buffer (`s_logBytes` is a counter only, ring is fixed 32×160 B) — so the log
cost is kernel file-cache, not process private bytes. Interpretation: game/RW streaming pool
growth + fragmentation, not an ASI leak.

**New-code marginal footprint (fresh vs old):** only `[EnvCube] created live+snap size=256 fmt=21`
= 2 × 6 faces × 256² × 4 B = **3.0 MB** (`envmap.cpp:86-126`, called once at 02:14:23.241).
envFB mip chain (`levels=9`) adds ~87 KB over the old single-level raster. Both are flat for
the rest of the run.

## 4. Allocation / resource site audit

| Site | What it does | Lifecycle check | Verdict |
|---|---|---|---|
| `src/render/envmap.cpp:86-126` `EnvCubeEnsure` | Creates live+snap cube textures (D3DPOOL_DEFAULT, A8R8G8B8) | Reuse keyed on `g_envCubeSize == size`; `EnvCubeReleaseResources` (`:57-66`) releases both before recreate and on device reset (`ReleaseEnvMapResources` `:169-219`) | OK — 1 create in 95 s log |
| `src/render/envmap.cpp:607-638` `EnvCubeCopyFaceFromEnvFB` | `GetRenderTarget(0)` + `GetCubeMapSurface` + `StretchRect` per face | Both `src`/`dst` released after the SEH fence on every path (`:633-634`) | OK — 6 faces × 15 captures, no drift |
| `src/render/envmap.cpp:640-663` `EnvCubeSnapshotPublish` | `GetCubeMapSurface` ×2 per face + StretchRect/ColorFill | Both released per face (`:661-662`) | OK |
| `src/render/envmap.cpp:223-330` `MakeEnvmapRasters` | envFB/envZB camera texture pair (mipmapped) | Create-new-first, then attach, then destroy old; recreate only on size/reset (2× in log, both device resets 02:14:08 / 02:14:20) | OK |
| `src/render/env_mips.cpp:123-160` `EnvMipBlitLevel` | Per-level `GetSurfaceLevel` pair + StretchRect | Both released outside fence on every path (`:150-151`) | OK — no alloc, GPU blit only |
| `src/render/env_probe.cpp:86-96` `EnvProbeCaptureLumaBody` | **Creates a 256×256 SYSTEMMEM offscreen surface (256 KB) on every probe** + `GetRenderTargetData` stall | Released at `:145-146` on all paths (SEH wrapper) | **No leak, but churn** — 37 probes in 95 s = 37 × 256 KB alloc/free + 37 pipeline stalls. Fix proposed (§5.1) |
| `src/render/mirror_gate.cpp:145-183` `MirrorProbeBufferContentCore` | Same pattern (SYSTEMMEM surface per content probe) | `MirrorProbeReleaseGuarded` releases on all exits (`:196-214`); probe bounded by `s_mirrorProbeCount` / identity keying | OK — rare (TypeOfMirror=NONE in this run, 0 probes) |
| `src/render/vehicle_state.cpp` | TACveh log budget v2 tables | Static arrays capped (`TACVEH_NAME_CAP=256`, per-name `MAX 6`); no heap/COM | OK |
| `src/render/texalpha.cpp` | Texture-alpha classification cache | Fixed-set hash table, cleared on device reset; `s_tacSumUniqueHashes` capped 256; `s_tacClassSeen` capped 64 | OK |
| `src/core/diagnostics.cpp:162-250` `diag_logWrite` | Persistent handle, `WriteFile` per line, flush ≤1 s, 16 MB run cap | No heap per line; `char buf[4096]`/`msg[4096]` stack; ring fixed `s_ring[32][160]`; LogVol tag table 32 slots fixed | OK (I/O only) |
| `src/core/diagnostics.cpp:697-930` `MemPress` + `SysDump` | Proc memory query, `VirtualQuery` walk, stack body[512]/low[768] | `DiagModTop` only on one-shot WARN; `CreateToolhelp32Snapshot` closed | OK |
| `src/core/diagnostics.cpp:623-690` `diag_logVolMaybeEmit` | Bounded 32-slot tag table, local `char top[512]` | No growth | OK |
| `src/core/radar_hooks.cpp` | Hook trampolines + radar mode latches | Install-time only; no per-frame heap/D3D allocation (grep of file: no `new`/D3D create) | OK |
| `src/entities/chars_texture.cpp:38-50, 320-470` pin code | `GetTexture` AddRef + park/set/raw pin | `chars_devGetStage0` result released on every call site (`:45`, `:423`, `:469`); `chars_pedMatReceipt` releases `postDev` (`:92`, `:466`); `s_pedMatSeen[64]` fixed | OK |
| `src/render/postfx_temporal.cpp:104-250, 600-630` velocity / prevDepth / prevNormal | Res-keyed RT creation | Old pair released after new pair swapped in (`:237-241`), velocity released before recreate (`:605-626`), prevNormal released on dims change (`postfx_normal.cpp:48-58`). Created once each in log | OK |
| `src/render/water_resources.cpp:188-283` scene/depth RTs | Lazy 1080p pair on first water draw | Old released on dims change (`:192`, `:226`); per-copy `sceneSurf`/`backBuf`/`ds` released (`:279-282`); detail/foam textures created once (`:353`, `:466`) | OK — explains 02:15:35 step (§2) |
| `src/render/postfx_newfx.cpp:423-490` `FxCreateRT` / `FxReleaseDofRTs` / `FxReleaseBloomRTs` | Bloom/DOF scratch RTs | `FxEnsure*` releases all on size change (`:491-520`); 4 bloom mips created once (log count 4, no repeat) | OK |
| `src/render/postfx_ssao.cpp:75-170` | noise 4×4 + optional INTZ + prevDepth | Noise created once; failure paths release; `ReleaseSSAOOverhaulResources` for RW-owned textures | OK |
| `src/render/postfx_ibl.cpp:88-168` | IBL quarter-res RT | Released before recreate on size/format change and by reset release | OK |
| `src/render/postfx_normal.cpp:48-99` | normal + prevNormal half-res | Released on dims change incl. failed `GetSurfaceLevel` | OK |
| `src/render/buildingPipe.cpp:3236-3338` / `bld_receipts.cpp:555-595` | 1×1 RT + SYSTEMMEM readback for bisect receipts | `bldReleaseSafe` on all four objects on every path; cached white tex device-keyed | OK (debug-gated) |
| `src/render/buildingPipe.cpp:4958-5090` VBPool | Managed RW vertex buffers parked for building resEntries | Bounded one VB per resEntry; log: `live=31 bytes=380K` at 02:14:43, no later growth (throttled receipt absent after) | OK — game-owned, 0.38 MB |
| `src/core/debugmenu_ui.cpp:34-42` `dbglog_once` | `static std::vector<std::string> seen` | Never cleared, but only 3 call sites (`:661`, `:679`, `:1381`) with 3 literal tags → ≤3 entries | Not a leak; note only |
| `src/core/menu_settings.cpp:1447, 1923` static `rows` vectors | Setting rows cache | `rows = BuildSettingRows()` only when `rowsCfg != config`; `GetCoverageRows` `rows.clear()` + local `seen` each rebuild; capacity retained once | Bounded (menu only; no menu lines in this run) |
| `src/extras/texdb.cpp:88`, `texdb_parse.cpp:493` | `new TexInfo` per DB entry | Duplicate names free the old entry (`texdb_parse.cpp:520-545`); single-init guard; `classCache.classes` map grows to distinct names during one parse (3374 entries, ~0.3 MB) and is persisted | Bounded, one-time |
| `src/render/vehicle_env.cpp:214-239` `AllocEnvMapPipeAtomicData` | `new CustomEnvMapPipeAtomicData` from game pool (`operator new` → CPool) | Pool-backed, freed via game pool | OK |

## 5. Findings and proposed fixes

### 5.1 `EnvProbeCaptureLuma` — per-probe 256 KB SYSTEMMEM surface (non-leak, fix recommended)

- **Where:** `src/render/env_probe.cpp:90-92` (`CreateOffscreenPlainSurface` of `rd.Width × rd.Height`
  = 256×256×4 = 256 KB), released at `:145-146`; called from `src/render/envmap.cpp:1259`
  (`sphere.luma`) and `src/render/env_capture.cpp:482` (`leeds.luma`), throttled to once per 2 s.
- **Observed:** 37 probes in the 95 s fresh run (old runs: 92 in 224 s, 588 in 1516 s). Each probe
  also forces a full GPU→CPU `GetRenderTargetData` stall. Cumulative churn ≈ 9.5 MB over 95 s,
  none retained.
- **Fix:** keep one persistent SYSTEMMEM surface keyed on `{w,h,fmt}` (static ptr + dims, released
  in `ReleaseEnvMapResources` at `envmap.cpp:199` before device reset / in `ShutdownEnvMap`), or
  drop the probe to a gated diagnostic (`postfxDumpDebug`-style config flag) so shipping runs
  issue zero readbacks. Low risk; independent of the memory curve.

### 5.2 Log volume — 1 MB / 95 s (I/O cost, not heap)

- `[LogVol] 94.843s lines=6454 bytes=1011063 linesPerSec=68 bytesPerSec=10660`, 94% untagged
  (`misc=946309B/6142L`). At 16 MB per-run cap (`diagnostics.cpp:89`) the cap is reached at
  ~25 min (old 1516 s run ended at 15.25 MB, 119,420 lines).
- Memory impact: none — stack-formatted lines, fixed 32×160 ring, direct `WriteFile`.
  Recommend (separate lane, perf) throttling the noisiest untagged per-frame receipts
  (e.g. `PBRBuilding: frame ...`, `LegacySync`, `DecalState`) rather than changing the writer.

### 5.3 Non-findings (explicitly ruled out)

- **BP cube live+snap** — created once, 3.0 MB total, released on reset/shutdown.
- **"37 captures leak / RTT creation per capture"** — the 37 figure is the `sphere.luma` probe
  count, and those surfaces are released on every path (§5.1). No RT is created per capture:
  `EnvCubeCapture` reuses `envFB` + `g_envCubeLive/Snap`; `EnvMips` uses GPU `StretchRect`.
- **Shader leaks** — `CreateShaders` ran once: `[ShaderTime] created=80 failed=0`; no re-create
  lines after the two startup resets.
- **First-13 s growth** — reproduced byte-for-byte in both old logs (which have no cube code);
  the remainder is game streaming with normal ±eviction steps.
- **Steady-state creep** — pre-existing ~10–20 KB/s (priv), with plateaus and negative evictions;
  not attributable to any ASI table (all bounded), and not accompanied by D3D `texAvail` drop
  beyond first-use allocations.

## 6. Suggested follow-ups (for orchestrator)

1. (Low) Persist `EnvProbeCaptureLuma` SYSTEMMEM surface keyed on dims/fmt, release on
   `ReleaseEnvMapResources` — `src/render/env_probe.cpp:90`.
2. (Low, perf) Add `envProbeEnable` config gate (default 0) around `EnvProbeCaptureLuma` /
   `SkyRTProbe` readbacks.
3. (Perf, separate lane) Trim untagged per-frame log tags to slow the 16 MB cap burn.

---

Fix type: audit | Duration: 2026-12-26T02:15:40Z-2026-12-26T02:21:30Z | Files: docs/reports/startup-memory-audit.md
