# Final receipt reconciliation — decisive round (pid-4984)

Read-only reconciliation of the fixes against the live session log
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`. Only this report was written.

## Session facts (measured, not assumed)

| Fact | Value |
|---|---|
| Deployed ASI | `E:\games\gtasa_skygfx_plus\skygfx.asi`, **2,798,080 B**, mtime 2026-12-27 01:38 |
| Build banner (log line 4) | `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` |
| Session | `[SESSION] === skygfx run 2026-12-27 01:40:36 pid=4984 log=...` → `[PROBE] TERM code=0x00000000` @ 01:55:41.608 (clean detach), `[LogVol] 904.625s` |
| Log size | **16,375,058 B**, 149,381 lines (LogVol; `wc -l` 149,385). *Note: the 2.8 MB figure in the brief is the ASI size; the log itself is 16.37 MB.* |
| INI | 8,150 B @ 00:14, byte-identical to `configs/LA 1992.ini` (`MIRROR_OK`); older than ASI (01:38) and run start (01:40) → log ↔ INI in sync |
| Tree vs running build | Only file newer than the 01:38 deploy: **`src/render/postfx_radiosity.cpp` @ 01:59** (the P0 repair, `perf-radiosity-pingpong.md` "Repair") → **not in this run** |
| Errors | `[ERROR]` = **0**, `[WARN*]` = **0** |
| New files during run | only logs (`skygfx_dbg.log`, `cleo.log`, `gta_sa_d3d9.log`); **0** new `skygfx_crash_*` / `skygfx_veh_*` dumps (newest veh dump 00:39, newest crash dump 2026-12-26 20:56) |
| FPS (`[PostFX-REPORT]`, 615 lines ≈ 1 Hz) | avg **37.6 fps** (33,020 frames / 877.8 s). Per-minute: 01:42 41.4, 01:43 68.8, 01:44 59.6, 01:45 47.1, 01:46 34.9, 01:47 45.0, 01:48 20.7 (16 s), 01:51 45.5, 01:52 30.9, 01:53 34.4, **01:54 13.9, 01:55 12.8** |

Log volume is dominated by the known P0 fault path:
`GUARD 5,938,884 B / 47,134 L` + `SEQ 3,029,650 B / 47,240 L` + `Radiosity_shader 2,097,285 B / 23,565 L`
= **11.07 MB ≈ 68 % of the whole log** (LogVol top8). `[LogVol]` linesPerSec = 165, bytesPerSec = 18,100.

---

## 1. Water fix — `[WaterDraw]` fog / depth fallback

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[WaterDraw] ... fog=` | `fog=0` in every line (was `fog=1`) | **21 lines, 21/21 `fog=0`**; all `vp=1920x1080 tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1`; 01:43:54 → 01:55:35 | **FIXED✓** |
| `[Water]` context | `depthValid=1 src=prepass clipZ=2 reflMix=0.34` | **113/113 identical** to that string | **FIXED✓** |
| `[Water] depth fallback` (error) | 0 occurrences | **0**; also 0 hits for `depthValid=0` / `water.*fallback` | **FIXED✓** |

## 2. Zone eye-adapt

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[EyeAdapt]` mode / settled / garage | `mode=exterior|shelter|interior`, `settled=1` steady state, garage dampen active in shelter | **23 lines**: exterior **12**, shelter **11**, **interior 0**; `settled=1` 15 / `settled=0` 8 (both transient); garage=0.650 (×5), 0.656, 0.658, 0.822, 0.980, 0.994, 0.995, 1.000 (×10) — dampen and release both exercised (01:41:22 → 01:53:29). No `mode=interior` line: the only interior segment (01:40:58–01:41:22, `[InteriorSun] active=1 reason=interior`) was a cutscene (`SysDump cut=1 clGate=1`) where the receipt is suppressed by design (`zone-eye-adapt-garage-fix.md:121`) | **FIXED✓** (interior mode unexercised, by cutscene design) |
| `[GarageSun]` | `vol=1` → eased gate → sun scaled to 0; `vol=0` gate 1.000 | **603 lines**; `vol=1`: gate **0.000** sun=(0.000,…) ×12 and gate **0.938–0.942** ×4 (eased entry); `vol=0` gate=1.000 ×587; all `doorSun=0 used=pin` | **FIXED✓** |
| `[AmbEase]` | interior/exterior blend transitions | **4 lines**: interior 0.330→1.000 (out=0.196), exterior 0.330→1.000 (target 0.737) at 01:40:57–01:41:22 | **FIXED✓** |
| `[InteriorSun] ease` | `ease raw= state= blend=` on changes | **1 line** `ease raw=0 state=0 blend=0.670` (+ `blend=0.000`), `[InteriorSun] active`: exterior 575, sheltered-not-interior 18, interior 23, interior-ease 1; `transitions=1 selfheal=0` throughout | **FIXED✓** |

## 3. Building ↔ sky

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[Overcast] A1 sky lift` | gated on overcast clock 08–17 + low-chroma sky; `gate=1.00` on overcast day | **372 lines**, change-only. **Gating verified**: gate ≤ 0 for the whole session except 01:55:06–26 where **12 lines carry gate 0.08 → 0.96** at `hour=15 cloud=1.00` (`[Tonemap] TC` 01:54:39); refL 0.460→0.410, chroma 46→25, `tcSkyTop=(93,126,147)`→`(98,155,214)`. Cutscene/load disengage line `gate=0.00 refL=0.000` @ 01:41:22 | **FIXED✓** (gate engaged to 0.96, i.e. partial overcast — sky never reached the full-overcast 0.296 refL of the report's synthetic case) |
| `[Overcast] A2 ambient cap` | throttled while a cut applies | **3 lines** (all 01:55): `k=0.993 gate=0.04`, `k=0.850 gate=0.62`, `k=0.727 gate=0.96`; ambL 0.705–0.711 → out (0.716,…)/(0.620,…)/(0.536,0.513,0.499) | **FIXED✓** |
| `[Overcast] A4 CF tint` | `strength = 0.35 − 0.20·gate`; 0.350 when gate≤0; cutscene 0.350 | **372 lines**; `strength=0.158 @ gate=0.96` (= 0.35 − 0.20·0.96 ✓), staircase 0.175/0.183/0.200/…/0.333 down to 0.350 at gate≤0; cutscene line `strength=0.350 gate=0.00 cutscene=1` | **FIXED✓** |
| `[Tonemap] VAL` | `bl=0.0150 lift≈0.018` | **10 VAL lines**: 7 gameplay all `bl=0.0150` with `lift=0.017–0.018`, toe=0.550, ct=1.10–1.12, br=0.000, curve 0.35–0.37, night=0.00 nfloor=0.00; 3 cutscene-pinned `exp=0.797 toe=0.280 bl=0.0150 ct=1.15 br=0.070 lift=0.012 curve=0.20`. `cutscene exposure pinned` ×2, `TC` ×10 (hour 8→15, cloud 1.00) | **FIXED✓** |

## 4. Yellow fix

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[BldPrelight]` scan | `scan=… yellow=… tree=1 nv=… day=(…)` | **16 lines** (cap `BLD_YDAY_PRINTS=16`), **all `yellow=0`**, `tree=1`, nv 8–236, day ranges `(0..163 … 0..167)` — printed 01:41:22.34–01:41:22.48 | **FIXED✓** (detector armed, fail-closed, 0 hits) |
| `[BldPrelight] yellowDay` | only when an atom is classified lamp-yellow | **0 lines** — the `yellowDay` branch never executed (fires=0 implied). Note the named residual assets were drawn this session (`[Tree]`: `planta256` ×103, `kb_ivy2_256` ×59, `veg_bevtreebase` ×10, `vegaspalm01_128` ×2, all `prelight(day=0..151..167 … nSrc=1)`), and no yellow verdict ever fired; **coverage caveat**: only the first 16 tree/wind scans print, but any actual fire would print `yellowDay` regardless | **NOT-SEEN⚠** (branch unexercised — no positive/negative proof of the residual class; visual A/B is the only proof) |
| `[BldEntity] dn=` | `dn` in [0,1], no NaN/negative | **305 lines**; `dn=0.00` ×282, 0.01…0.45 each 1, `dn=0.50` ×8; **no NaN, no negative**. Known read-only caveat: `bld_receipts.cpp:923-926` dn/vsLum mirror is stale for the non-DN class (`yellow-bug-residual-fix.md` (d)) | **FIXED✓** (receipt sanity OK) |

## 5. Radiosity (KNOWN P0 — baseline counts for post-repair diff)

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[RadOut] path=PS` | present, `iter=4 wsum=1.875 addMax=0.137` | **63/63 `path=PS`**, all `int=35 fpass=2 rpass=4 iter=4 wsum=1.875 addMax=0.137 work=2048x2048 fb=2048x2048 clamp=0`; `lim` varies 7…180 (dynamic); `[RadAOC]` 63/63 | **FIXED✓** (receipt path alive) |
| `Radiosity_shader: composite RT bind failed - pass skipped` | **0** post-repair | **23,567 lines** (every attempt, 01:41:22 → 01:55:36) | **BROKEN✗** (P0) |
| `[GUARD] guardedSetRT: FAULT` | **0** for `radiosity_shader_*` | **47,134 lines**, all `code=0xC0000005 raster=07EFF0C8` (camera raster): `phase=radiosity_shader_composite_rt` **23,567** + `phase=radiosity_shader_rt_restore` **23,567**; matching `[SEQ …] GUARD-FAULT eip=007F9ECB` **47,134**; peak **234 lines/s** (01:43:46) | **BROKEN✗** (P0) |
| `[PostFX] Radiosity: … vcs=0` | 63-ish lines, `ff=1 vcs=0 doRad=1 mode=1 int=35 limit=120 passes=2` | **63/63 `vcs=0`** (`ff=1 doRad=1 mode=1 int=35 limit=120 passes=2 debug=0`) | **FIXED✓** |
| `[RadComp] composite fails=0 iters=4` (repair receipt) | present once post-repair | **0 lines** — repair (`postfx_radiosity.cpp` 01:59) is not in the 01:38 ASI | **NOT-SEEN⚠** (expected pre-deploy) |

**Post-repair comparison baseline (must go to 0 after relaunch):**
`composite RT bind failed = 23,567` · `GUARD FAULT composite_rt = 23,567` · `GUARD FAULT rt_restore = 23,567` · `GUARD total = 47,134` · `SEQ GUARD-FAULT = 47,134` · `complete [RadComp] lines = 0`.
Repair's own 01:45-era counts (17,032 / 34,064) were mid-session snapshots of the same run; end-of-session totals are the ones above.

## 6. VEH storm

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[VEH]` crash-handler lines | ≤1/s summaries, no flood (previous session: 990 lines / 198 dumps) | **0 lines** (`\[VEH\]` = 0). `[VEHICLE]` (state warning) 13 lines, `VehExit` 158 (change/throttled) | **FIXED✓** |
| Crash/VEH dumps | no `skygfx_crash_*` / `skygfx_veh_*` storms | **0 new dumps** during 01:40–01:55 (newest `skygfx_veh_*` 00:39, 1,005 files total on disk; newest `skygfx_crash_*` 12-26 20:56) | **FIXED✓** |
| Renewed120 AVs (underlying source) | absorbed, no second-chance misclassification | **106** `[SEQ …] VEH[n] AV READ eip=5C52D41D fault=00000023` ring records, frames 27,943–29,781 ≈ **01:51:50–01:52:40** (~2/s, 50 s window); no dumps, no [VEH] lines, fps 01:51 45.5 → 01:52 30.9 (dip, **not** a 2–6 fps stall) | **FIXED✓** |
| `[VehiclePBR]` dump blocks | bounded, no per-frame dumps | **20 blocks / 112 lines** in min 01:41 (FRAME 14131 ×3), then exactly **1 block (6 lines)/min** for the rest; `[DepthBatch]`-style throttle working | **FIXED✓** |
| `[VehSun]` burst (note) | 1/s change-only summaries | **4,222 lines** total; steady 1/s but **change-only burst at 01:45:38–47: up to 409 lines/s** (2,643 in min 01:45) while `pDirect` flag alternates per entity draw (`flag=0/1 used=pin` ×742 each, `used=zero` ×451); `used=hold`/`used=live` never appear (pin mode supersedes them by construction, `vehicle_specular.cpp:525-602`). `[VehAmbientSum]` 15 lines: `flips=0` ×14, `flips=1` ×1 (interior→exterior transition at 01:41:22) | **FIXED✓** with caveat (bounded ~10 s receipt churn, ~0.34 MB, not a dump storm) |

## 7. Config receipts

| Receipt tag | Expected | pid-4984 result | Status |
|---|---|---|---|
| `[PresetOverride]` | one per explicit modern-INI preset-owned key; `vcsTrails` absent (now 0 = preset row 14) | **26 lines**, 1 each: buildingPipe=PBR, vehiclePipe=Modern, colorFilter=Modern, radiosity=Shader, doRadiosity=1, nightVision=PS2, grainFilter=PC, smaaEnable=1, ssaoEnable=1, ivGradeEnable=1, stencilShadows=1, pedShadows=1, sunGlare=0, envMapSize=256, envMapFarClipMult=1.000000, stochasticTexturing=1, ps2Modulate=0, ps2ModulateBuilding=0, ps2ModulateGrass=0, dualPass(+Building/Default/Grass/Ped/Vehicle)=1, tagsBuildingPipe=PBR — all against `gamePreset=Maximum (Default)(14)`; **no `vcsTrails` override** (INI 0 = preset 0 ✓) | **FIXED✓** |
| `[AA] effective` | `smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0` | `[AA] effective: smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0 gamePreset=Maximum (Default)(14)` | **FIXED✓** |
| `[FX] Bloom enable` | `mips=4 threshold=1.80 intensity=0.12` | **62 lines** all `mips=4 threshold=1.80 intensity=0.12` (+1 `mips created: cleared 4`); 62 `fx_bloom_composite done: pass->cameraRT` | **FIXED✓** |
| `[FlushDraw3L]` blend consistency | rw/drv/dev agree on blend, or drift detected+repaired | **301 lines, 5 distinct shapes**: **291/301 fully consistent** (`blend rw=1 drv=1 dev=1`, `zw rw=0 drv=0 dev=0`); **10 lines** `blend(rw=1 drv=1 dev=0)` (dev blend off vs cache on, 01:41:17 → 01:55:31, ~1/min); each accompanied by `[FlushShieldReapply] … why=dev authority` (**1,460 lines**: src 2→5 ×280×2, dst 2→6 ×280×2, blend 1→0 ×146×2, src 2→7 ×15×2, blend devdrv-consensus ×18×2) → device drift is being re-applied, not left stale | **FIXED✓** (re-apply path consistently fires; 10 residual L1→dev reconciliations are the shield doing its job — watch item) |
| `[SfFlushAddSum]` | `fail=0` | **372/372 `fail=0`** (cloud 121, cloudalpha 122, deferred 122, corona 7) | **FIXED✓** |
| `[UISkin]` radar draw RT | `RT=<camera RT>` and recurring | **1 line only**: `radar draw mode=square src=mask … RT=1FF53630 VP=1920x1080@0,0` @ 01:41:54.475. Camera RT is `07EFF0C8` (`[PostFX-REPORT] camRas=07EFF0C8`, `pRasFB=07F00B40`). RT=**1FF53630 ≠ camera** → radar drew into the stuck work buffer; never drew again | **BROKEN✗** (HUD bug — direct consequence of P0, repaired in source but not deployed) |
| `[DepthBatch]` bld/veh (`[DepthBatchBld/Veh]` throttle names) | batched prepass, no failures | **339 lines** (bld 212, veh 127); **bld 212/212 drawn==meshes**; veh 34 drawn<meshes (e.g. 9/6, 3/2, 7/0 once) = by-design skip of glass/light/translucent/skip-classified meshes (`vehiclePipe.cpp:2915-2944`) | **FIXED✓** |
| `[Env2D]` | captures, skips, render normal | **301 lines**; final `captures=4773 skips=28225 render=1 force=0 stationary=0 consumerAbsent=0 intervalDue=1 frozen=0`; `frozen=0` ×301; `consumerAbsent=1` ×12 only 01:41:14–34 (load/cutscene) | **FIXED✓** |
| `[ResetChurn]` | no churn/summary/recovered | **2 lines**: `gen=0 interval_ms=0 same_params=0` @ 01:40:42, `gen=1 interval_ms=13235 same_params=0` @ 01:40:55; **no** `summary attempts=` / `recovered` lines | **FIXED✓** |

## 8. INI spot-read (`E:\games\gtasa_skygfx_plus\skygfx.ini`, read-only, 8,150 B @ 00:14)

| Key | INI line | Value | Expected | Verdict |
|---|---|---|---|---|
| `vcsTrails` | 319 | `0` | 0 | ✓ |
| `tonemapBlackLift` | 298 | `0.015000` | .015 | ✓ |
| `bloomIntensity` / `bloomThreshold` / `ivBloomIntensity` | 80 / 82 / 179 | `0.120000` / `1.800000` / `0.040000` | .12 / 1.8 / .04 | ✓ |
| Night-baseline keys (change-playbook §4.1) | 134, 133, 270, 209, 305, 297, 304, 299, 300, 301 | `envMapSize=256`, `envMapFarClipMult=1.0`, `ssaoTemporalEnable=0`, `neoWaterDrops=0`, `tonemapOperator=0` (Hable), `tonemapAutoExposure=0`, `tonemapMinExposure=0.15`, `tonemapCurveHighs=0`, `tonemapCurveLows=0`, `tonemapCurveMid=0.5` | intact | ✓ (only the two deliberate this-round changes: `vcsTrails` 1→0, `tonemapBlackLift` .02→.015) |
| Extra coherence | 149, 194, 237, 116, 242–243, 303, 296, 258, 148, 246 | `gamePreset=14`, `legacyCompat=0`, `radiosity=Shader`, `doRadiosity=1`, `int=35/fpass=2/rpass=4`, `tonemapMaxExposure=1.0`, `tonemapAdaptSpeed=0.12`, `smaaEnable=1`, `fxaaEnable=0`, `reflectionMsaaLevel=0` | matches receipts | ✓ |
| Mirror | — | `cmp skygfx.ini "configs/LA 1992.ini"` → **MIRROR_OK** | mirror contract | ✓ |

---

## Top BROKEN items needing action

1. **P0 radiosity composite/restore AV (the only blocker).** 23,567 skipped composites + 47,134 `guardedSetRT` AVs (23,567 `composite_rt` + 23,567 `rt_restore`, all `0xC0000005`, raster `07EFF0C8`) + 47,134 `[SEQ] GUARD-FAULT` + 11.07 MB (68 %) of log volume. Consequence chain confirmed in-log: RT0 stuck on work buffer → `[UISkin] radar draw RT=1FF53630` (≠ camera `07EFF0C8`), radar drawn once and HUD missing. **Repair is already in the tree** (`src/render/postfx_radiosity.cpp` 01:59: never `guardedSetRT` the camera raster, CameraScope reopen for composite/restore, `[RadComp]` receipt) — **it is NOT in the 01:38 ASI**: build + deploy, then re-run and require the baseline counters above to read **0** and `[UISkin] radar draw RT=07EFF0C8`.
2. **Residual-yellow guard unexercised** (`yellowDay` = 0 lines, `[BldPrelight]` 16/16 `yellow=0`) — no receipt can confirm the yellow fix; needs a visual A/B or a targeted capture of the previously-yellow assets (`planta256`, `kb_ivy2_256`, `veg_bevtreebase`, `vegaspalm01_128` — all drawn this session) after the P0 fix.
3. **HUD/radar overlay receipts**: only 1 radar-draw line in 15 min (`RT=1FF53630`); after re-launch expect recurring `RT=07EFF0C8` and visible radar (same root cause as #1).
4. Watch items (not blockers): (a) `[VehSun]` 10 s receipt burst 409 lines/s @ 01:45:38–47 while `pDirect` alternates per entity draw — bounded but noisy; (b) 10 `[FlushDraw3L]` lines with `blend dev=0 vs rw=1` (repaired each time by `FlushShieldReapply`); (c) late-session fps tail 13.9/12.8 @ 01:54–55 with no receipt-backed cause yet (compare post-repair); (d) `[BldEntity] dn=` mirror staleness in `bld_receipts.cpp:923-926` (read-only note from yellow lane).

## Health verdict for relaunch

**Known-good core, one known blocker in the deployed binary**: water, zone eye-adapt, building↔sky, VEH-storm, and all config/INI receipts pass; the run exited clean (`TERM code=0`, 0 errors, 0 dumps) but is structurally capped by the P0 radiosity composite fault (68 % of log, HUD/radar drawn to the wrong RT, 13–14 fps tail) — **build + deploy the 01:59 `postfx_radiosity.cpp` repair first, then relaunch and diff against the baseline counters: `composite RT bind failed`→0, `GUARD FAULT`→0, `[RadComp] composite fails=0 iters=4`, `[UISkin] radar draw RT=07EFF0C8` recurring, `[RadOut] path=PS` + `vcs=0` unchanged.**

Fix type: analysis (receipt reconciliation) | Duration: 2026-12-27T01:55Z-2026-12-27T02:05Z (~10m, read-only log/INI/source inspection) | Files: docs/reports/final-receipt-reconciliation.md
