# Whiteout 23:46 run - root-cause analysis (23:48:50-23:49:50 extract)

Lane: docs (only this file written). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-24.
Companion: `docs/reports/whiteout-timeline.md` (same log, pass-by-pass matrix; this report adds the post-tonemap tail, the arithmetic exclusion, the second (archive) run and the next-run receipt table).

## 0. Log identity (read this first)

| File | Bytes | Lines | Range | What it is |
|---|---|---|---|---|
| `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` | 10,433,796 | 87,556 | `23:46:25.495` - `23:49:49.807` | **the 23:46-23:50 run** (`pid=18268`). The 3 `[WhiteFrame]` lines quoted in the task live here at lines 68293 / 72294 / 75519. |
| `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_234625.log` | 11,321,505 | 95,359 | `23:34:01.443` - `23:41:00.054` | **archive of the preceding run** (`pid=11208`); same build. Contains 1 `[WhiteFrame]` (23:34:44.187, line 18662) and is used here only as a counter-example / baseline. |

Both runs: `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (live line 4; archive line 4). That is the **pre-FxFramePass / pre-GodRays-guards / pre-state-receipts** binary (2,792,960 bytes). All line numbers below are full-file lines in `skygfx_dbg.log` unless prefixed `arc:`.

Window = lines 66152-87556 = `23:48:50.004` - `23:49:49.807` (21,405 lines). Tags: **[V]** = directly in the log, **[INF]** = inference from log + source, **[U]** = not observable in this log.

INI at run time (read-only, `E:\games\gtasa_skygfx_plus\skygfx.ini`): `colorFilter=Modern`, `bloomEnable=1 threshold=1.096 intensity=0.802 quality=2`, `caIntensity=0.12`, `grainEnable=1 grainIntensity=0.066`, `godRaysEnable=1 exposure=0.0034 decay=1.0 density=0.84 weight=1.0 numSamples=20`, `heightFogEnable=1 density=0.002 tcScale=1.0`, `motionBlurEnable=1 strength=0.007 speedFactor=1.902 radial=0.965 cameraAware=1`, `tonemapOperator=2` (ACES 2.0), `tonemapAutoExposure=0`, `postfxDumpDebug=0`.

---

## 1. TL;DR

1. **[V] The white is injected at or after the tonemap draw, not before it.** On the three post-cutscene probes the pre-tonemap sample is normal (`in` mean 0.060 / 0.238 / 0.031; clip 2.4% / 0.3% / 0.1%) while the exit sample is white (`out p99=0.992`, mean 0.269 / 0.529 / 0.409, clip 5.7% / 27.1% / 4.0%): lines 68293, 72294, 75519.
2. **[V] The tonemap itself cannot make that white.** ACES 2.0 (`shaders/ps/TonemapLUT.hlsl:243-254`, renormalised `h(1)=1.7616`) with the logged `exp=0.399` maps a full-scale 8-bit input (1.0) to ~0.65 sRGB after `PostGrade`/`FilmicGrading`; `out p99=0.992` needs `x~0.95`, i.e. a pre-exposure input of ~2.4 - impossible from the 8-bit front buffer (`pRasFB=07D20C48(2048x2048)`, `[PostFX-REPORT]` line 68292). Exposure/sceneExp/sceneLuma are constant across white and non-white frames (72238-72240, 24906-24908).
3. **[V] Every pass between the two probe points is either off, bounded, or a convex average** - except the two lens passes (CA, Grain) and the front-buffer blit:
   - HeightFog: **not running** - no INTZ depth (`RefreshSSAODepthAlias: ... intzTex=00000000 aliased=0` at 66416, 70113, 71869, 74775, 78296; `DrawVelocityBuffer: g_ssaoDepthTex NULL, skipping` at 68285, 71614, 73435, 76707, 80342, 85074; `DrawHeightFog` bails on `!g_ssaoDepthTex`, `git show HEAD:src/render/postfx.cpp` function body).
   - MotionBlur: normalised weighted average of s0 (`shaders/ps/MotionBlur_Burnout.hlsl` main) - cannot exceed the tonemapped scene; `fullF=1.00` also occurs in the normal range (23:49:47.723, line 86381, `vel=0.156 strength=0.007`) so it is not discriminating.
   - SSS: off (`sssEnable=0`, 66451 etc.). SSAO: off (`ssao=0`, 66416). IVGrade: `SKIP` (66449 etc.).
   - GodRays (old code): bounded additive `<= 20 taps * 0.0034 * 1.0 * sunVis` = **<= 0.068** on an 8-bit target (<= 0.043 at the 15.919 draw, <= 0.012 at the 03.531 draw once shader `sunVis` is applied) - it can only clip pixels already >= ~0.93; `in` has 0.3% of pixels >= 0.98. It drew **twice** (71045, 73566) and **not at all** near the archive's whiteout (arc:18662). **Revised down from `whiteout-timeline.md` #1.**
4. **[INF] Ranked remaining mechanisms** (all sit in the tonemap->exit tail or in the surface the probes read):
   - **#1 Post-tonemap lens passes (CA -> Grain) writing the camera raster through a bad stage-0 bind / stale front buffer.** They are the only always-on full-frame REPLACE passes after the tonemap (`[PF] Lens group in: CA(int=0.120) Grain(int=0.066)`, 66448/70144/71994/74906/78404/82472, `p4[ca=0.12 grain=1/0.07]` on every probe). The current tree documents this exact failure class twice (`src/render/postfx_fx_passes.cpp:296-310`, `src/render/postfx_colourfilter_modern.cpp:26,193,668`: *"unbound stage 0 (white texel -> full-frame whiteout on CA/Grain/FXAA3/composite)"*) and ships `FxFramePass` (NULL -> flush -> FB bind) as the fix. The deployed binary had **zero** `fx_ca`/`fx_grain` pass receipts (grep: 0 in both logs) so nothing in this log proves the bind landed.
   - **#2 Front-buffer / RT-surface desync.** `in` is read from RT0 (camera raster); the tonemap and the lens passes read `pRasterFrontBuffer` (2048x2048). If the UFB coalescer skips the blit or a pass fails to mark the camera dirty, the two diverge and `in` normal / `out` white is exactly what the probe reports. `[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)` prints at 74831 (23:49:20.584, 1.7 s before the 75519 probe) and at 23:48:00.427 / 23:48:20.427 / 23:40:40.602; the new tree adds the missing mark inside `FxFramePass` (`postfx_fx_passes.cpp:352`).
   - **#3 Blend/state leak.** The UFB blit disables scissor but not blend (`postfx_frontbuffer.cpp:148-153`: "a leaked alpha blend would accumulate instead of replacing"); the device-vs-RW blend block drifts all over this log (`[FlushDraw3L]` dev!=rw at 67100, 80172, 81677; `[FxAlpha] Clouds: layer drift BEFORE repair ... dev(... ref=1 op=1)` at 71938; `[PipeState] alpha exit drifted pin` at 71906 = 23:49:10.569, one second before the worst probe). Endemic (also every 10 s in normal frames) -> lead only, not proof.
   - **#4 Regime-A only (cutscene-phase): bloom mip creation frame.** Both "`in` already white" events (live 23:47:33.107 = 16369; archive 23:34:44.187 = arc:18662) fire on the frame the four `bloom_mip` RTs are first created (`bloomMipsCreated=1`, `[FX][res] bloom_mip created` x4 at 16352-16355) with 7 `[FxState] zfunc=8->4` lines and `bloomMipMax=0.217`. The current tree clears fresh mips on create and receipts it (`postfx_fx_post.cpp:29,114-115`; `[FX][res] %s created ... | [PostFxLife] clear=0xFF000000`), the deployed log has **no** "cleared" line -> whether the deployed build cleared is **[U]**.
5. **Screenshots vs probes:** the receipt is gated `out p99 > 0.98` + 2 s throttle (`postfx_wfreceipt.cpp:247-250`), cadence every 30 calls (`FxWhiteFrameDue`, `postfx_receipts.cpp:449-466`). From `23:48:55` to `23:49:49` the game rendered ~1,180 frames (~39 due frames) and only 3 emitted; between `23:49:22.328` and `23:49:49` ~30 due frames emitted **none** -> the "white/gray wash" the user saw toggling after 23:49:22 was **below p99 0.98** on every sampled frame (a mid-grey wash), while 23:49:11.562 (p99 0.992, clip 27.1%) is the hard white frame.
6. **Receipts the task asked about that do not exist in this binary:** `[StateCoh]`, `[WfStage]`, `[GodRaysOut]`, `[MBOut]`, `[LumAudit]`, `[PostFxLife]`, `[UFBOut]`, `[SunGate]` = 0 lines in both logs. They are new-build only (untracked split sources, mtime 2026-12-24 00:49-01:03). Section 6 is their verification table.

---

## 2. Every receipt in the window (23:48:50-23:49:50)

Raw counts in the 21,405-line window (noise tags `[PedAmbient]` 7414, `[PBR*]` 5682, `[BldDedup]` 1484, `[TACveh]` 1011, `[CamSwap]` 321 omitted from the table only where noted):

| Tag | Lines | In window | Role / verdict |
|---|---|---|---|
| `[WhiteFrame]` | 3 | 68293 (`23:48:55.473`), 72294 (`23:49:11.562`), 75519 (`23:49:22.328`) | probes, see §3 |
| `[PostFX] DrawGodRays` | 2 | 71045 (`23:49:03.531` `sun=(-0.41,0.38) exp=0.0034 dec=1.00 shader=0CE12DB8`), 73566 (`23:49:15.919` `sun=(0.47,0.68)`) | old unguarded pass; bounded, §4.4 |
| `DrawGodRays enter` / `DrawHeightFog enter` | 0 | only once each at startup (1126/1127, `23:47:10.429`) | one-shot init receipts |
| `[FX] fx_bloom_extract/down/composite` | 24 | 68286-68291, 71615-71619, 73436-73440, 76708-76712, 80343-80346, 85075-85079 | 6 waves every ~10 s, whiteout **and** normal range; `Bloom enable mips=4 threshold=1.10 intensity=0.80` (70140, 71990, 74902, 78400, 82468) identical |
| `[FX] TonemapLUT enable` | 1 | 66447 (`operator=2 ps=10603340`) | unchanged |
| `[FxState] zfunc=8->4 restored=1` | 1 | 68287 (`23:48:55.444`, inside `fx_bloom_extract`) | also 7x at 16357-16365 (23:47:33 bloom creation); 0 in later bloom waves (they run at 20/30/40/45 s without it) -> creation-frame artifact, not the white trigger by itself |
| `[BloomInfo]` | 1 | 66441 (`cutscene=1 bloomEnabled=1 passRuns=0 ... preP99=0.695 preMean=0.584 preValid=1`) | cutscene-only receipt (`postfx_wfreceipt.cpp:285-290` still gates on `CCutsceneMgr__ms_running`); last cutscene `[CamSwap]` 68158 (`23:48:53.040`) -> silence after 66441 is expected, not a missing receipt |
| `[PF] FX pre-tonemap group` | 6 | 66443, 70139, 71989, 74901, 78399, 82467 `SunShafts->DOF->Bloom (gates: 0/0/1)` | identical all frames |
| `[PF] Lens group in` | 6 | 66448, 70144, 71994, 74906, 78404, 82472 `CA(int=0.120) Grain(int=0.066) in=cameraRT out=cameraRT` | identical; no per-pass s0 receipt in this build |
| `[PostFX] ColourFilter_Modern grading` | 6 | 66446 `1.080/0.919/0.790`, 70143 `1.079/0.919/0.791`, 71993 `1.081/0.922/0.794`, 74905 `1.080/0.921/0.794`, 78403 `1.079/0.918/0.790`, 82471 `1.073/0.918/0.801` | no whiteout signature |
| `[PostFX] CF-SRC` / `ColourFilter_switch` | 6 / 6 | 66439-66440, 70136-70137, 71986-71987, 74898-74899, 78396-78397, 82464-82465 `pipeline=0 bp=3 vp=10 colorFilter=8 ivMode=0 smaa=1 ssao=0 motionBlur=1` | identical |
| `[PostFX] ColourFilter_Modern ENTER / PRE-RENDER` | 6 / 6 | e.g. 66444-66445 `pRFB=07D20C48 ... zTest=-1 zWrite=-1` | identical |
| `[PostFX] UpdateFrontBuffer pRasFB` | 6 | 66442 etc. `pRasFB=07D20C48(2048x2048) camRas=07D1F1D0(1920x1080)` | sizes constant |
| `[PostFX] UpdateFrontBuffer: N copies` | 5 | 69192 `6/4` (57.869), 71864 `0/0` (09.820), 74572 `7/4` (19.836), 78091 `7/5` (29.855), 82032 `7/5` (39.877) | 0/0 = DrawFinalEffects window with no blit (SMAA-only frame), not an anomaly by itself |
| `[PostFX] UpdateFrontBuffer: coalesced` | 2 | 74831 (`23:49:20.584`), 82420 (`23:49:40.602`) | coalescer active; see mechanism #2 |
| `[PostFX] DrawMotionBlur` | 5 | 69208 (`vel=0.000 strength=0.000`), 71997 (`vel=3.653 lin=259.23/s fullF=1.00 strength=0.007`), 74908 (`vel=0.000 strength=0.000`), 81195 (`vel=0.057 strength=0.000`), 86381 (`vel=0.156 lin=39.20/s fullF=1.00 strength=0.007`) | `fullF=1.00` in both ranges |
| `[PostFX] IVGrade GATE ... SKIP` | 6 | 66449, 70145, 71996, 74907, 78405, 82473 | off |
| `[PostFX] chars_drawSSSBlur bailing: sssEnable=0` | 6 | 66451, 70147, 71999, 74910, 78407, 82475 | off |
| `[PostFX] RefreshSSAODepthAlias ... intzTex=00000000` | 6 | 66416, 70113, 71869, 74775, 78296, 82340 | **depth unavailable all window** |
| `[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL` | 6 | 68285, 71614, 73435, 76707, 80342, 85074 | **depth unavailable all window** |
| `[PostFX] Radiosity` + `[RadAOC]` | 6 each | 66453-66454 … `doRad=1 mode=1 int=35 passes=2`, `workRas=2048x2048 fb=2048x2048 quadUV=0..0.9375x0..0.5273 aoRas=0x0` | runs **after** `ColourFilter_switch: done` (e.g. 72000-72002) -> outside the probe |
| `[PostFX] CF-SRC` legacy `UpdateFrontBuffer: 6 copies` | see row | | |
| `[Tonemap] TC / VAL / L1` | 9 | 1118-1122 (47:10), 24906-24908 (47:44), **72238-72240 (23:49:11.361)** | L1 at 72240 `cam(n=0.30 f=1227.14) driverProj(n=0.30 f=-1.00) camRas=07D1F1D0 1920x1080 fb=2048x2048`; TC/VAL identical to 47:44 (`sceneLuma=0.548 exp=0.399`) |
| `[SunBasis]` | 55 | sun0 `(0.909296 -0.376310 0.177686)` constant until 77809 (`23:49:28.997`), then drift to `(0.899071 -0.375583 0.224963)` at 87436 | no step to the sun at white frames |
| `[SunGlare]` | 4 | 68232 (`23:48:55.392 zf=4`), 71600 (`23:49:05.416 zf=8`), 73414 (`23:49:15.413 zf=8`), 76692 (`23:49:25.479 zf=4`) | only logged from `doglare()` in `CVehicle::Render` (`src/core/main_lights.cpp:53-64`), 2 s throttle -> vehicle-dependent, sparse in normal range too (0 after 23:49:25) |
| `[PipeLights]` | 54 | `anyNaN=0 anyZero=0` every line; n 792..55366; dir0 flips between sun/shadow candidate directions | clean |
| `[WVP]` | 13 | 66326 `cam(n=0.10 f=1227.14)`, 70060 `cam(n=0.30 f=1227.14)`, 70249 / 72060 / 74992 `driver projection desync (driver wider - kept)`, 78335 `n=0.30` (30.564), 78493 `n=0.10` (30.860), 82664 `n=0.10` (40.988) | near-plane 0.30 for `23:49:00`-`23:49:30`; see §4.6 #5 |
| `[CMP2] site=71167F` | 28 | 66590 `vcol=17000000` throughout whiteout; `16000000` from 79394 (`23:49:33.179`), `15000000` 81703, `14000000` 86039 | vcol steps after the whiteout ends; fires in both ranges |
| `[FlushShieldReapply]` | 77 | 2-state (`src`/`dst`) and 4-state (`blend/src/dst/zen`) sets, e.g. 66384, 67733-67736, 68237, 68960 | fires in both ranges |
| `[FlushDraw]` / `[FlushDraw3L]` | 12 / 12 | 67099-67100 (51.453: `src(rw=2 drv=2 dev=7)`), 69753-69754 (59.434), 72636, 73746, 74890, 77093, 80171-80172 (35.163: `src(rw=2 drv=2 dev=5)`), 81676-81677 (`blend(rw=1 drv=1 dev=0)`), 82766, 83870, 84924, 86010 | device/rw drift present in normal range too -> endemic, not a discriminator |
| `[StateBlock]` | 6 | `hit=0 miss=... skip=0` | cache never hits (constant) |
| `[PipeState]` | 12 | `L3 drift` + `alpha exit drifted pin` every ~10 s (66327, 66357, 70057, 70077, 71881, **71906**, 74815, 74823, 78331, 78342, 82393, 82403) | **also every 10 s through the normal range** -> background, not a whiteout signal |
| `[SMAA-DIAG] PRE-PASS` | 6 | e.g. `drawBuf=07D1F1D0(1920x1080) pRFB=07D20C48(1920x1080) RT0=1AF32858` | the dims printed after `pRFB` are the camera w/h, not the FB's (`postfx_smaa_pass.cpp:354-356` passes `w,h`) - do not read `pRFB=...(1920x1080)` as an FB resize |
| `[FxAlpha] Clouds ... layer drift BEFORE repair` | 5 | e.g. 71938 `rw(... ref=2) d3d(... ref=2) dev(... ref=1 op=1)` | sprite-window drift, both ranges |
| `[FxAlphaGate] DEFER tag=PostFx.exit` | 5 | 74914 (`23:49:20.658`) etc. | normal |
| `[InteriorSun] active=0 reason=exterior` | 55 | 72305 (`23:49:11.569`) etc. | normal |
| `[CMP2]`/`[ZState]`/`[Mirror*]`/`[Corona*]`/`[PtLight*]`/`[SkyRT]` | many | unchanged pattern whiteout vs normal | no signal |
| D3D errors (`hr=0x`, `D3DERR`, `error`, `FAILED`) | **0** | grep -ic = 0 | no device failure in the window |
| `[StateCoh]` `[WfStage]` `[GodRaysOut]` `[MBOut]` `[LumAudit]` `[PostFxLife]` `[UFBOut]` `[SunGate]` | **0** | - | new-build receipts only |

`[WhiteFrame]` line shape (all 3 probes, only the numbers differ):
`src=both|mod out p99=0.992 mean=.. clip=.. in p99=.. mean=.. clip=.. inValid=1 bloomMipsCreated=0 bloomMipMax=0.045|0.326 | tonemap valid=1 lut=2 exp=.. | cf rgba1=(..) rgba2=(..) grade=(..) tintLuma=.. tintBright=.. | passes p1[shafts=0 dof=0 bloom=1] p2[cf=1 gradeDrawn=1] p3[tonemap=1 lut=2] p4[ca=0.12 grain=1/0.07] p5[iv=0 hfog=1 god=1] ssao=0 smaa=1 fxaa=0 pipe=0 mb=1 cutscene=0 menu=0`
- `src=both` when `in p99 > 0.98`, else `src=mod` (`postfx_wfreceipt.cpp:258`).
- `p5[hfog=1 god=1]` are **config flags**, not "the pass ran" (`postfx_wfreceipt.cpp:281-283`); `mb=1` likewise.

---

## 3. Timeline (23:48:50 -> 23:49:50, with the pre-window context that matters)

| Time | Line(s) | Event |
|---|---|---|
| `23:47:10.429` | 1126-1127 | `DrawHeightFog enter`, `DrawGodRays enter` (one-shot) |
| `23:47:33.074-075` | 16352-16355 | `[FX][res] bloom_mip created` 960x540 / 480x270 / 240x135 / 120x67 `A16B16G16R16F` |
| `23:47:33.075-076` | 16357-16365 | 7x `[FxState] zfunc=8->4 restored=1` inside the bloom chain |
| `23:47:33.107` | 16369 | **`[WhiteFrame] src=both out p99=0.992 mean=0.978 clip=95.4% in p99=0.992 mean=0.847 clip=63.0% bloomMipsCreated=1 bloomMipMax=0.217`** (regime A: input already white; `cutscene=0` in the flags, `n=0.10`) |
| `23:48:50.314` | 66326 | `[WVP] cam(n=0.10 f=1227.14) driver(n=0.10 f=1228.20 ...)` |
| `23:48:50.440` | 66416 | `RefreshSSAODepthAlias ... intzTex=00000000 aliased=0` (first in window) |
| `23:48:50.478` | 66439-66453 | full CF frame block: CF-SRC / switch / **`[BloomInfo] cutscene=1 ... preP99=0.695 preMean=0.584`** / UFB pRasFB / PF FX group / CF_Modern ENTER / PRE-RENDER / grading / TonemapLUT / Lens group / IVGrade SKIP / SSS bail / Radiosity |
| `23:48:52.152` | 67568 | `[WVP] ortho projection repaired` (ortho sub-camera) |
| `23:48:53.040` | 68158 | last `[CamSwap] ... type=1 sceneCam=07D1C09C` -> cutscene camera switching ends |
| `23:48:53.670 -> 54.276` | 68174->68175 | **0.61 s with no log line** (hitch 1) |
| `23:48:55.392` | 68232 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` |
| `23:48:55.444` | 68285-68291 | VelBuf skipped (depth NULL) / `fx_bloom_extract` / **1x `[FxState] zfunc=8->4`** / extract done / down / composite / done |
| `23:48:55.473` | 68293 | **probe 1**: `src=both out p99=0.992 mean=0.269 clip=5.7% in p99=0.992 mean=0.060 clip=2.4% bloomMipMax=0.045` (`in` p99 0.992 with mean 0.060: a small hot spot, not a white frame) |
| `23:48:57.869` | 69192 | UFB `6 copies, 4 coalesced` |
| `23:48:57.908` | 69208 | `DrawMotionBlur vel=0.000 ... strength=0.000` (bails) |
| `23:49:00.313` | 70060 | `[WVP] cam(n=0.30 f=1227.14) driver(n=0.30 f=1226.70 ...)` -> **near plane 0.30** |
| `23:49:00.476` | 70136-70150 | CF frame block (`Bloom enable mips=4 threshold=1.10 intensity=0.80`, grading `1.079/0.919/0.791`) |
| `23:49:03.531` | 71045 | **`[PostFX] DrawGodRays: sun=(-0.41,0.38) exp=0.0034 dec=1.00 shader=0CE12DB8 blend=ONE/ONE(rw+raw)`** |
| `23:49:05.416` | 71600 | `[SunGlare] ... zf=8` |
| `23:49:05.455` | 71614-71619 | bloom wave 2 (no `FxState` line) |
| `23:49:05.782` | 71738 | `[PostFX-REPORT] frame=7175` (next report `frame=7185` at `23:49:10.614`: **10 postfx calls in 4.83 s = 2.1 fps**) |
| `23:49:06.357 -> 23:49:09.812` | 71861->71862 | **3.46 s with no log line at all** (hitch 2; last line `[PedAmbient]`, first resumed line `MemPress`) |
| `23:49:09.820` | 71863-71865 | `[SMAA] DrawFinalEffects: entering SMAA`, UFB `0 copies, 0 coalesced`, `pipeApplyWorldBaseline: [Final]` |
| `23:49:10.443` | 71866-71869 | SMAA-DIAG PRE-PASS / Pass0 / Pass1, `RefreshSSAODepthAlias` |
| `23:49:10.569` | 71906 | `[PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=1 fn=5 op=1` |
| `23:49:10.584` | 71938-71943 | `[FxAlpha] Clouds: layer drift BEFORE repair ... dev(... ref=1 op=1)`; FlushShieldReapply src/dst -> 2; CloudShield ZFUNC guard |
| `23:49:10.614` | 71986-72002 | CF frame block: `Lens group in: CA(int=0.120) Grain(int=0.066)`, **`DrawMotionBlur vel=3.653 lin=259.23/s norm=1.00 ramp=1.00 fullF=1.00 strength=0.007`**, SSS bail, `Radiosity ... aoRas=0x0 workRas=2048x2048 fb=2048x2048 quadUV=0..0.9375x0..0.5273` |
| `23:49:11.361` | 72238-72240 | `[Tonemap] TC sceneLuma=0.548 ... hour=6 ... cutscene=0 interior=0`; `VAL exp=0.399 toe=0.550 ...`; `L1 cam(n=0.30 f=1227.14) ... fb=2048x2048` |
| `23:49:11.562` | 72294 | **probe 2 (worst): `src=mod out p99=0.992 mean=0.529 clip=27.1% in p99=0.977 mean=0.238 clip=0.3% bloomMipMax=0.326`** |
| `23:49:11.569` | 72305 | `[InteriorSun] active=0 reason=exterior` |
| `23:49:15.413` | 73414 | `[SunGlare] ... zf=8` |
| `23:49:15.502` | 73435-73440 | bloom wave 3 |
| `23:49:15.919` | 73566 | **`[PostFX] DrawGodRays: sun=(0.47,0.68) exp=0.0034 dec=1.00 blend=ONE/ONE(rw+raw)`** |
| `23:49:19.836` | 74572 | UFB `7 copies, 4 coalesced` |
| `23:49:20.584` | 74831 | `[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)` |
| `23:49:20.658` | 74903-74914 | CF frame block; `DrawMotionBlur vel=0.000 strength=0.000`; `[FxAlphaGate] DEFER tag=PostFx.exit` |
| `23:49:22.328` | 75519 | **probe 3: `src=mod out p99=0.992 mean=0.409 clip=4.0% in p99=0.539 mean=0.031 clip=0.1% bloomMipMax=0.326`** |
| `23:49:25.479` | 76692 | `[SunGlare] ... zf=4` |
| `23:49:25.514` | 76707-76712 | bloom wave 4 |
| `23:49:28.997` | 77809 | `[SunBasis]` sun0 starts drifting (first change since 47:33) |
| `23:49:28.0 -> 29.2` | - | 14 frames in 1.14 s (12.3 fps, hitch 3) |
| `23:49:30.564` | 78335 | `[WVP] cam(n=0.30 f=1227.14)` (last n=0.30) |
| `23:49:30.860` | 78493 | `[WVP] ... camera(n=0.100 f=60.000 ...)` -> **near plane back to 0.10** |
| `23:49:33.179` | 79394 | first `[CMP2] ... vcol=16000000` (was 17000000) |
| `23:49:35.513` | 80342-80346 | bloom wave 5 (normal range; `s0 min=3 mag=3` on `fx_bloom_down`) |
| `23:49:37.735` | 81195 | `DrawMotionBlur vel=0.057 strength=0.000` (bails) |
| `23:49:47.723` | 86381 | `DrawMotionBlur vel=0.156 lin=39.20/s ramp=1.00 fullF=1.00 strength=0.007` (normal range) |
| `23:49:49.807` | 87551-87555 | shutdown, `DLL_DETACH complete` |

Cross-run baseline (archive `23:34-23:41`, same build): cutscene white `23:34:44.187` arc:18662 (`in` 0.845 -> `out` 0.970, `bloomMipsCreated=1`), near plane `n=0.30` windows at `23:35:18-28`, `23:36:08-23:36:28`, `23:39:47-58`, `23:40:08-48` and **no** `[WhiteFrame]` after 23:34:44. `[PostFX] DrawGodRays` drew at arc:33438 (`23:35:18.679`, `sun=(-0.37,1.43)`) and arc:58286 (`23:39:52.030`, `sun=(1.43,0.11)`) - **neither near the whiteout**, and n=0.30 windows occurred with no whiteout. `[PipeState]` drift lines every ~10 s as in the live run.

---

## 4. What the numbers allow

### 4.1 Two regimes (do not mix them)

| Regime | Frames | `in` (pre-tonemap) | `out` | `bloomMipsCreated` | `n` | Reading |
|---|---|---|---|---|---|---|
| **A - cutscene-phase** | live 16369 (`23:47:33.107`); arc:18662 (`23:34:44.187`) | p99 0.992, mean 0.845-0.847, clip 63% | p99 0.992, mean 0.970-0.978, clip 94-95% | **1** (mips just created) | 0.10 | input is already white before the tonemap; only 2 events, both on the bloom-mip creation frame -> §4.5 |
| **B - post-cutscene** | 68293 (`23:48:55.473`), 72294 (`23:49:11.562`), 75519 (`23:49:22.328`) | mean 0.060 / 0.238 / 0.031; clip 2.4% / 0.3% / 0.1% | mean 0.269 / 0.529 / 0.409; clip 5.7% / 27.1% / 4.0% | 0 | 0.30 (00.313-30.564) | input normal/dark, output white -> white is created at or after the tonemap draw |

A single root cause cannot be assumed for both. Regime B is the user's reported toggling.

### 4.2 The tonemap cannot produce `out` from `in` (arithmetic, [V] inputs + [INF] shader math)

`TonemapLUT.hlsl` main: `c *= exposure` -> `OpAces20` (`h(x)=f^2/(f+t1)`, `f=m2*(x/(x+s2))^g`, `invWhite=1/1.7616`) -> `LinearToSRGB` -> `PostGrade` -> `FilmicGrading` -> `blackLift` -> `PivotCurve`.
- `in` p99 0.539 x `exp` 0.399 = 0.215 -> `OpAces20` 0.183 linear -> sRGB 0.464 -> after PostGrade/curve ~0.45-0.5. **Expected out p99 ~0.5; observed 0.992 with 4.0% of pixels in the top bin (>= ~0.984).**
- Reaching `out` 0.992 needs `x ~0.95` -> `in ~2.4`. The tonemap source is the 8-bit front buffer (`pRasFB=07D20C48(2048x2048)`), max 1.0 -> even an all-white source gives `0.399 -> 0.374 linear -> 0.645 sRGB -> ~0.64-0.70` after grade. **No 8-bit FB content can make 0.992 through this tonemap at exp 0.399.** Same for the 27.1% frame (in p99 0.977 -> expected out p99 ~0.55).
- `auto=0` in every probe + INI `tonemapAutoExposure=0` -> the adaptive path is off; `[LumAudit]` would be absent by design.
- So the white is written **after** the tonemap draw, or the exit probe reads a different surface than the tonemap wrote.

### 4.3 Surface identity caveat for the probes

`in` is taken at `FxPostWfTonemapInputSample()` on RT0 just before the tonemap draw; the tonemap itself reads `s0 = pRasterFrontBuffer` (`postfx_colourfilter_modern.cpp:628-630`). `out` is taken at `FxPostWfReceiptExit()` after the last `UpdateFrontBuffer()` + SSS (bail) - RT0 is whatever the camera flip left, i.e. the camera raster `07D1F1D0(1920x1080)` when the blit's `RwCameraBeginUpdate` landed. Neither surface is receipted in this binary: if the front buffer is stale/desynced, `in` (camera) and the tonemap source (FB) differ and the probe reports `in` normal / `out` white for a **tonemap-input** white (not a post-tonemap one). The new build's `[UFBOut] ... rt0=%dx%d fmt=%d rt0ok=%d` receipts this.

### 4.4 Per-pass bounds in the tonemap->exit tail (deployed binary)

| Pass | Draws in whiteout range? | Max contribution | Verdict |
|---|---|---|---|
| CA (`caIntensity=0.12`) | yes - `Lens group in` every frame (66448, 70138, 71994, 74906, ...); no per-pass receipt in this build | offset <= `0.12*2.5` px; samples s0 (FB) | can only copy/sample, not add; **if s0 is wrong/stale it writes whatever it samples** -> candidate #1/#2 |
| Grain (`grainIntensity=0.066`) | yes (same block) | `+<=0.066` procedural noise on s0 | same as CA; cannot explain clip 27.1% on its own |
| IVGrade | `SKIP` (66449 etc.) | 0 | excluded |
| MotionBlur | draws only when `effectiveStrength >= 1e-4`; at 71997 `ramp=1.00 strength=0.007`; at 74908 `strength=0.000` (bails) | output = normalised mean of 9 taps of s0 (`MotionBlur_Burnout.hlsl` main) -> convex, cannot exceed s0 | excluded as a white source; `fullF=1.0` occurs in normal range (86381) |
| HeightFog | **no** - `g_ssaoDepthTex` NULL all window (68285, 71614, 73435, 76707, 80342, 85074; 66416 etc.) | 0 | **excluded** (revises `whiteout-timeline.md` #2) |
| GodRays | 2 draws only: 71045 (`sun=(-0.41,0.38)`), 73566 (`sun=(0.47,0.68)`) | `result <= 20 taps * weight(1.0) * decay(1.0) * edgeFade(1.0) = 20`, `* exposure 0.0034 * sunVis` -> **<= 0.068** (shader `sunVis`: 0.18 at `(-0.41,0.38)` -> 0.012; 0.64 at `(0.47,0.68)` -> 0.0435) | cannot produce 0.992/27.1% from a 0.3%-clip input; **revised down** |
| SSS | bails (`sssEnable=0`) | 0 | excluded |
| UpdateFrontBuffer blit | 6-7 copies/10 s; coalesced at 74831 and 82420 | copy; intends replace | candidate #2/#3 |
| SMAA | runs in `DrawFinalEffects` **before** the CF (separate window, 71863); `Pass3 skipped: motion vectors unavailable` (66419, 70119, 71872, 74781, 78302, 82346) | AA only | out of the probe path |

Old `DrawGodRays` projection defect (present in the deployed binary; current tree documents it at `src/render/postfx_atmos.cpp:369-374` and `src/render/postfx_fx_helpers.cpp:165-176`): `cw = vz * proj.m[3][2]` (B32 ~ -0.1) instead of `m[2][3]` (=1.0 in perspective) -> NDCT/UV magnified ~10x and mirrored. Applying the inverse map to the two logged draws: `(-0.41,0.38)` -> true `(0.591,0.512)`, `(0.47,0.68)` -> `(0.497,0.518)`. Consequence: the `[-0.5,1.5]` gate on the wrong UV only passes when the **true** sun is within ~[0.4,0.6]^2 (screen centre), which is why the pass drew only twice in the whole run; and `c0` handed to the shader is in that wrong, out-of-range space (shader clamps the march to `[0,1]`), so it added the bounded amount in the wrong place. It is a real defect the new build fixes, but it is **not** the 23:49:11.562 white.

### 4.5 Regime A: bloom-mip creation frame

Both cutscene-phase whites (16369, arc:18662) have `bloomMipsCreated=1` and occur 33 ms after the four `[FX][res] bloom_mip created ... A16B16G16R16F` lines (16352-16355) with 7 `[FxState] zfunc=8->4` lines inside the bloom pass and `bloomMipMax=0.217`. The old build has no "cleared" receipt; D3D9 leaves a fresh DEFAULT-pool FP16 RT undefined (the `FxEnsureBloomRTs` create comment in `postfx_fx_post.cpp`: "commonly stale driver memory / white or NaN FP16", receipt at `:444`). The current tree clears each fresh mip to 0 (`FxClearBloomRTsOnCreate`, `postfx_fx_post.cpp:29,114-115`) and logs `[PostFxLife] clear=0xFF000000`. **[U]** for the deployed binary; **[INF]** that A = uninitialised mip on the creation frame (or a genuine game fade; `in` is already 0.85-0.99 at the pre-tonemap sample, which includes the bloom composite - the only HDR-writing pass before the sample). It explains regime A only.

### 4.6 Regime B: the ranked remaining mechanisms

**#1 CA -> Grain full-frame pass with a bad stage-0 bind / stale FB (REPLACE of the camera raster).**
- The lens group runs after `ColourFilter_Modern` returns and is the first thing that overwrites the camera raster after the tonemap (`postfx_colourfilter_switch.cpp:467-484`, `DrawChromaticAberration()` at :475, `DrawFilmGrain()` at :479). Both passes are full-frame REPLACE draws that sample `pRasterFrontBuffer` (`[PF] Lens group in: ... in=cameraRT out=cameraRT`; `UpdateFrontBuffer()` at `postfx_fx_post.cpp:191` and `:232`).
- The current tree, written after this run, names this exact failure twice: *"a preceding pass that raw-cleared stage 0 (ColourFilter_Modern cleanup, FxPassToRT teardown, UpdateFrontBuffer) while the driver cache still reports applied[]=FB makes the FB set a value no-op: the flush emits nothing and the shader samples an unbound stage 0 (white texel -> full-frame whiteout on CA/Grain/FXAA3/composite)"* (`src/render/postfx_fx_passes.cpp:296-310`), and the same for the tonemap bind (`postfx_colourfilter_modern.cpp:190-193, 665-670`). `UpdateFrontBuffer` is called immediately before both lens passes (`DrawChromaticAberration` / `DrawFilmGrain` each call it, `postfx_fx_post.cpp:192,231`) - exactly the "preceding pass raw-cleared stage 0" pattern.
- Deployed-binary evidence: **none positive** - no `fx_ca`/`fx_grain` `pass->cameraRT` line exists in either log (grep 0), config p4[ca=0.12 grain=1/0.07] on every probe. So the mechanism is plausible and targeted by the new fix but unproven here.
- Shape caveat: a purely unbound stage 0 samples white everywhere -> 100% clip; observed clip is 4.0% / 5.7% / 27.1% with means 0.27-0.53 -> the sampled white must be **partial**. A stale FB holding a bright region (e.g. from the regime-A/bloom/bright-sky frame) or a wrong-texture bind fits better than a bare unbound texel.

**#2 Front-buffer / RT-surface desync (`in` and `out` not measuring the same source).**
- `[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)` at 74831 (`23:49:20.584`) and 82420; the coalescer skips the cam->FB blit whenever the camera-dirty generation matches (`postfx_frontbuffer.cpp:239-256`). Any writer that renders into the camera raster without `UFB_MarkCameraDirty()` leaves the FB stale and the tonemap reads last-generation content while `in` (camera raster) looks normal.
- Post-run tree: the per-pass mark was moved into `FxFramePass` (`postfx_fx_passes.cpp:349-352`: *"Without the mark, sun shafts/DOF/bloom/CA/grain output is overwritten by the colour filter's stale front-buffer grade"*). In this binary `[FX] pass->cameraRT` lines exist only for bloom; CA/grain drew with no receipt and no mark is visible.
- Also unverified here: whether RT0 at the exit probe is the camera raster (the out numbers fit a 1920x1080 camera raster: a 2048^2 sample with black pad would make mean 0.529 impossible). New `[UFBOut] ... rt0ok=` and `[WfStage] stage=ufb` close both.

**#3 Leaked blend / state coherence into a full-frame pass or the blit.**
- `postfx_frontbuffer.cpp:148-153`: the blit saves/clears scissor and vertex-alpha but not `D3DRS_ALPHABLENDENABLE` - "a leaked alpha blend would accumulate instead of replacing". Old `DrawGodRays` deliberately leaves the device at `ONE/ONE` until its cleanup (old source, `git show HEAD:src/render/postfx.cpp`, cleanup sets `D3DRS_ALPHABLENDENABLE FALSE` raw after `ImmediateModeRenderStatesReStore`); `[FlushShieldReapply]` (77 lines) and `[FlushDraw3L]` (dev != rw at 67100, 80172, 81677) show the device and RW caches disagree routinely in both ranges. `[PipeState] alpha exit drifted pin` at 71906 (`23:49:10.569`) is 1 s before probe 2, but the identical line fires every 10 s in the normal range -> correlate, not cause.
- New receipts: `[StateCoh] alpha-exit restore!=pin` (`pipeline_state.cpp:1297`), `[UFBOut] ... scissor= blend=`, `[GodRaysOut] ... dev(blend=..) rw(blend=..)`.

**#4 GodRays - bounded, revised down from #1 in `whiteout-timeline.md`.**
Bounded <= +0.068 (<= +11/255 at the 15.919 draw); drew twice, neither within 3.5 s of a probe (03.531 is 8 s before probe 2; 15.919 is 6.4 s before probe 3); did not draw near the archive's regime-A white; the archive had n=0.30 windows with no white. Keep as a cosmetic bias/bug class, not the whiteout mechanism.

**#5 (context) near plane 0.30 / `[SunGlare] zf=8` / `vel=3.653` spike / 3.46 s stall.**
All four are the cutscene-exit camera-mode transition (`n=0.10` at 66326 -> `n=0.30` at 70060 -> `n=0.10` at 78493; `[WVP] driver projection desync (driver wider - kept)` 66628, 70249, 72060, 74992, 78493, 82664; `[Tonemap-L1]` at 72240). In the archive the same n=0.30 windows (23:35:18-28, 23:39:47-40:48) produced **no** whiteout, and the regime-A whites happened at n=0.10 -> the near plane is **not** causal. The 3.46 s stall (23:49:06.357->09.812) and the following frame's `vel=3.653` motion-blur spike precede probe 2; if the stall was an alt-tab/screenshot, the frame sequence around probe 2 is atypical (camera dt spike), which is a confound for MB/velocity-driven paths but MB is a convex average (§4.4).
Sun direction constant (`[SunBasis]` `(0.909296 -0.376310 0.177686)` until 23:49:28.997) -> no sun-basis step to blame.

---

## 5. New build: fixed-by-design vs still unproven

Working tree at report time (untracked split sources `src/render/postfx_*.cpp`, `pipeline_state.cpp`, mtimes 2026-12-24 00:49-01:03) contains these changes on top of the deployed binary:

| Change | Source reference | Addresses | Status |
|---|---|---|---|
| `FxFramePass`: stage-0 `NULL -> flush -> FB` bind doctrine for CA/Grain/FXAA3/composite/DOF-combine, REPLACE blend forced (ONE/ZERO, blend off) | `src/render/postfx_fx_passes.cpp:247-352` | mechanism #1 (unbound white texel), #3 (leaked blend) | code present, **unproven** (never ran) |
| `UFB_MarkCameraDirty()` inside `FxFramePass` after every full-frame pass | `postfx_fx_passes.cpp:349-352` | mechanism #2 | code present, unproven |
| GodRays: `fb==camRas` feedback guard, `fb<screen`, `camRas!=screen`, on-screen sun `[0,1]` gate, exposure/decay/density/tap clamps + `gainBound <= 0.25` rescale, RT0 size guard, blend read-back (`blend_mismatch` skip), corrected sun projection (`cw = vz*proj.m[2][3]`, ortho reject), content-rect quad UV (`uMax=w/fbW, vMax=h/fbH`), shader `saturate()` + decay/sample clamps | `postfx_atmos.cpp:285-600`, `postfx_fx_helpers.cpp:146-190`, `shaders/ps/GodRays.hlsl` | #4 + the old projection/UV/gate defects | code present, unproven |
| Bloom clear-on-create + receipt | `postfx_fx_post.cpp:29-70,114-115,444` | regime A | code present, unproven |
| `[WfStage]` stage bisect sampler + `[WhiteFrame]` already has the real tonemap-input sample (`inValid=1` here already) | `postfx_wfreceipt.cpp:164-270`, `postfx.cpp:200-201,464,483-621`, `postfx_colourfilter_modern.cpp:152-155,631-634` | attribution of the tail | new receipt |
| `[UFBOut]`, `[GodRaysOut]`, `[MBOut]`, `[StateCoh]`, `[PostFxLife]`, `[SunGate]`, `[LumAudit]`, `[FX] pass->cameraRT fx_ca/fx_grain`, `[FX] Bloom mips created: cleared` | `postfx_frontbuffer.cpp:74-104`, `postfx_atmos.cpp:309,572,587`, `postfx_temporal.cpp:932-1203`, `pipeline_state.cpp:140,1297`, `postfx_guard.cpp:465-512`, `postfx_newfx.cpp:444`, `postfx_reset.cpp:363-367`, `postfx_fx_helpers.cpp:157-188`, `postfx_luminance.cpp:573-600` | verification | new receipts |
| `[BloomInfo]` gate: cutscene-only, no `postfxDumpDebug` | `postfx_wfreceipt.cpp:285-290` | - | note: still cutscene-only, do not expect it outside cutscenes |
| `[WhiteFrame]` / `[WfStage]` emit gate: **white-only** (`exit p99>0.98`, or `p99>0.98||mean>0.25` for stages) | `postfx_wfreceipt.cpp:206-249` | - | residual: normal frames still have **no** stage sample |
| Build tag string still `DrawSMAA-hoist d0886dd+1` | `src/core/main.cpp:552` | - | **caveat: the next log cannot be identified by the build line**; identify by receipt presence (row below) |

Still unproven (no log exists for any of the above): which mechanism produced the 23:48:55-23:49:22 regime-B white; whether the deployed binary cleared fresh bloom mips; whether RT0 at exit was the camera raster; whether CA/Grain's s0 bind landed on the FB in the deployed binary.

---

## 6. Next-run verification table (new receipts)

Prereqs for the run: deploy the rebuilt binary and confirm the new receipt set is live before judging anything.

```
grep -c "\[WfStage\] armed"        skygfx_dbg.log   # expect exactly 1  -> new binary confirmed
grep -c "\[UFBOut\]\|\[GodRaysOut\]\|\[MBOut\]" skygfx_dbg.log  # expect >0 each -> new binary confirmed
```
Then, on the run (same toggling as this session; leave INI as is: `tonemapAutoExposure=0`, `postfxDumpDebug=0` are fine):

| # | What to grep | Normal signature | Bug signature | Verdict |
|---|---|---|---|---|
| 1 | `grep "\[WfStage\]" skygfx_dbg.log` | only `[WfStage] armed stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss max=16 gate=white(p99>0.98||mean>0.25)` and no `stage=` lines (no white frame) | on the first white exit a block of `[WfStage] stage=<name> p99=.. mean=.. clip=..% valid=1` in executed order: **`cf_grade, cf_tonemap, tonemap, ca, grain, ivgrade, motionblur, heightfog, godrays, ufb, sss`** | read the first stage whose p99/mean jumps: see mapping below |
| 1a | stage mapping | - | `cf_grade` white -> pre-tonemap (bloom/shafts/game fade; regime A); `cf_grade` dark + `cf_tonemap` white -> tonemap/LUT; `cf_tonemap` normal + `ca`/`grain` white -> lens pass wrote it (mechanism #1); `godrays` white -> godrays; `ufb` white while `sss`/`heightfog` normal -> blit wrote it (mechanism #2); `heightfog` white -> fog ran (depth came back) | **the single decisive receipt** |
| 1b | budget caveat | - | `FX_PFW_WF_STAGE_MAX=16` lines per **session** (`postfx_internal.h:228`), emit also under `dbglog_throttle("wfstage")` (2 s). One wave = ~11 lines; a second wave prints only ~5 and the budget is gone | for a second capture, restart the game; do not chase a "missing" stage block after a second white event |
| 2 | `grep "\[UFBOut\]" skygfx_dbg.log` | `[UFBOut] coalesce ...` / `copy_ok ... rt0=1920x1080 fmt=21 rt0ok=1 scissor=0 blend=0` | `blend=1` (leaked alpha blend at the blit, #3); `scissor=1` (clipped copy, stale remainder); `rt0ok=0` (camera restore did not land on a camRas-sized surface - probe surface doubt); `skip_alias` / `skip_fbsmall` / `skip_mismatch` on a frame where the camera changed; `copy_fail`; a `coalesce` on a white frame with the camera having changed | #2/#3 proof |
| 3 | `grep "pass->cameraRT fx_ca\|pass->cameraRT fx_grain" skygfx_dbg.log` | `pass->cameraRT fx_ca: ps=.. s0=pRasterFrontBuffer(07D20C48) s1=00000000 s2=00000000 add=0` and `fx_grain` likewise, every ~2 s | `s0=pRasterFrontBuffer(00000000)` or a non-FB pointer; or no `fx_ca`/`fx_grain` line while `[PF] Lens group in: CA(int=0.120) Grain(int=0.066)` prints; `add=1` on a lens pass | #1 proof |
| 4 | `grep "\[GodRaysOut\]" skygfx_dbg.log` | `mode=draw reason=ok` with `sun=(0.4..0.6, 0.4..0.6)` (in-screen, **not** the old 10x-scaled values), `c1=(0.0034,1.00,0.84,1.00) c2=(20) gain=0.068`, `fb=2048x2048 uv=(0.9375,0.5273) rt=1920x1080`, `dev(blend=1 src=2 dst=2) rw(blend=1 src=2 dst=2) n=k/32`; or `mode=skip reason=sun offscreen(margin)` / `fb==camRas(feedback)` / `rt0 mismatch` | old-style `[PostFX] DrawGodRays: sun=(-0.41,0.38)` with no `[GodRaysOut]` -> old binary; `gain` > 0.25 (impossible after the clamp); `reason=gain_clamped` repeatedly; `reason=blend_mismatch dev(...)`; `fb==camRas(feedback)` on a white frame; `dev(...)` != `rw(...)` | godrays attribution / old-defect confirmation |
| 5 | `grep "\[MBOut\]" skygfx_dbg.log` | `drew=0 reason=strength_deadzone` (expected at strength 0.007 unless driving) or `drew=1 ok=1 velValid=.. velTex=.. depth=fallback s0=07D20C48(2048x2048) w=1920 h=1080 strength=0.0070 camTerm=.. fullF=0.00|1.00 fb=0.937x0.527 maxBlurPx=32` | `drew=1 ok=0`; `s0=` not `07D20C48`; `depth=intz` when no INTZ; `strength` large; `velTex=00000000` with `velValid=1` | MB cleared/attributed (already bounded mathematically) |
| 6 | `grep "\[StateCoh\]" skygfx_dbg.log` | absent or occasional `alpha-exit restore!=pin` (compare rate with `[PipeState] alpha exit drifted pin`, which is endemic every ~10 s) | `[StateCoh] alpha-exit restore!=pin vtx=.. src=.. dst=.. ref=.. fn=.. op=..` **on the frame at/just before a white probe** (time-correlated); `[StateCoh] l3 shadow invalidated` clustered at the white | lead only; time-correlate, do not count |
| 7 | `grep "\[PostFxLife\]" skygfx_dbg.log` | `reset gen=..` only after a reset; `[FX][res] bloom_mip created ... | [PostFxLife] clear=0xFF000000 hidef=1` once per bloom (re)creation | `guardedClearRT: GetRenderTarget failed hr=` / `Clear failed hr=` / `restore SetRenderTarget failed hr=`; a bloom `created` line **without** the `clear=0xFF000000` receipt; a `reset gen=` mid-session with the white | regime-A / creation-white proof |
| 8 | `grep "\[LumAudit\]" skygfx_dbg.log` | **absent** while `tonemapAutoExposure=0` (`[WhiteFrame] ... auto=0`) | only if auto exposure is enabled: `src=.. meas ... bad=.. ok=0` or `adapt prev/cur` NaN/huge | skip unless auto exposure is turned on |
| 9 | `grep "\[SunGate\]" skygfx_dbg.log` | absent or `reject: offscreen uv=..` / `behind/degenerate` / `non-finite sun dir` (informational; the new gate logs why godrays skip) | old-binary signature: no `[SunGate]` lines and `[PostFX] DrawGodRays: sun=(-0.41,0.38)` | sun-gate check |
| 10 | `grep "Bloom mips created: cleared\|bloom_mip created" skygfx_dbg.log` | `[FX] Bloom mips created: cleared 4 mip(s) to 0` on the creation frame, then the 4 `created` lines with `[PostFxLife] clear=0xFF000000` | creation lines without any clear receipt -> redeploy; creation frame followed by a regime-A white -> clear-on-create insufficient | regime A |
| 11 | `grep "\[WhiteFrame\]" skygfx_dbg.log` | compare to this run: `in` and `out` should now be separated by the stage block (#1); same pass string `p1..p5` | `in` mean/p99 normal + `out` p99 0.992 (same as here) with `stage=ca/grain` white -> confirmed #1; `stage=cf_tonemap` white with normal `cf_grade` -> tonemap/LUT; `stage=ufb` white -> blit | tie back to this run's numbers (68293/72294/75519) |
| 12 | `grep "Pass3 skipped\|\[SMAA-DIAG\] PRE-PASS"` | unchanged (`velTex=00000000 produced=0`) | `pRFB` dims: the PRE-PASS print still passes the camera w/h with the pRFB pointer (`postfx_smaa_pass.cpp:354-356`) - ignore the second pair | do not misread |
| 13 | `grep "\[BloomInfo\]" skygfx_dbg.log` | only during cutscenes (`cutscene=1 ...`), 2 s throttle; silent after cutscene exit (last here 66441) | `preP99>0.98 preMean>0.70` right before a `[BloomInfo] input clamp: pre-bloom frame white ... bloom skipped` (that clamp line is the pre-bloom frame itself white) | expected silence outside cutscenes |
| 14 | `grep "\[SunGlare\]" skygfx_dbg.log` | sparse, only on frames where `doglare()` runs for a vehicle (`CVehicle::Render`), 2 s throttle; may stop entirely | not a state discriminator by itself | ignore |
| 15 | guard/bisect knobs (no source edit needed) | to bisect a captured white: `godRaysEnable=0` then `caIntensity=0`+`grainEnable=0` then `motionBlurEnable=0`, one run each; `[WfStage]` should then name the pass or the white should vanish | - | run only after #1 does not name the pass |
| 16 | to force a second sample of the same white event | the stage block is session-capped (16 lines) - restart the process for each white capture | - | - |
| 17 | residual gap | normal frames have **no** stage sample (`[WfStage]` only on white exit); a normal-frame reference still requires the `[WhiteFrame]` probe on a sampled frame or a manual bisect | - | - |

### What to decide from the first white event

1. `[WfStage]` block → the first stage whose p99/mean jumps names the pass (one run, one white frame).
2. If the block names `ca` or `grain` → mechanism #1 confirmed; the next question is whether `fx_ca`/`fx_grain` showed `s0=pRasterFrontBuffer(07D20C48)` and `[UFBOut]` showed `rt0ok=1, blend=0, scissor=0` on that frame (if yes -> the s0 bind was fine and the stale content came from a `coalesce`/`skip_*` -> #2).
3. If the block names `ufb` → #2 (blit wrote it); check `[UFBOut]` `outcome` and `blend`.
4. If the block names `cf_tonemap` with `cf_grade` normal → tonemap/LUT path (contradicts §4.2 and would point at a bind/constant problem inside the tonemap draw).
5. If no block prints and the white still happens → `[WfStage]` gate/cadence missed it (session cap already spent, or `wfDue` frame cadence every 30 calls vs the intermittent white) -> restart and shorten the run to the toggle window.

---

## 7. Evidence limits

- Every tag here is throttled: `[PostFX-REPORT]` ~0.5 s, `[CFFrame]`-group 2 s (shared `fx`/`pf_*` tags), `[WVP]`/`[BloomInfo]`/`[SunGlare]`/bloom `[FX]` ~2-10 s, `[WhiteFrame]` 2 s + only on `out p99>0.98`; absence between samples is weak evidence. The two conclusive absences are the one-shot `enter` lines and the fact that `DrawHeightFog` bails on a NULL depth that is receipted 6/6 times.
- No normal-range `[WhiteFrame]`: "white vs normal" is compared via pass-execution receipts and `[Tonemap]`/grading values, not a same-probe normal sample.
- The 3 probes are sparse relative to the screenshots: the per-frame white/gray toggling 23:48:55-23:49:47 is seen only through 3 sampled frames (plus the absence of probes after 23:49:22 -> sub-0.98 wash).
- The deployed source state cannot be diffed from git (`postfx.cpp` at HEAD is the Dec 17 monolith; the run's split/working copy predates the untracked split); old-behaviour statements are taken from `git show HEAD:src/render/postfx.cpp`, the log's own line formats, and the comments in the post-run tree.
- Log-file naming: the task named `skygfx_dbg_2026-12-23_234625.log`, but that file is the previous run (23:34-23:41); the 23:46-23:50 run is `skygfx_dbg.log`. Both are used here and each citation carries its line numbers.

---

Fix type: docs | Duration: 2026-12-24T01:02Z-2026-12-24T01:11Z | Files: docs/reports/whiteout-2346-rootcause.md
