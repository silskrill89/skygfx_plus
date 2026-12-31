# Whiteout timeline - 23:48:50 to 23:49:50 session extract

Lane: read-only (only this file written). Date: 2026-12-24.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Log: `E:/games/gtasa_skygfx_plus/skygfx_dbg.log` (10,433,796 bytes, 87,556 lines, last line `23:49:49.807` `DLL_DETACH complete`).
Window extracted: lines 66152-87555 = `23:48:50.004` - `23:49:49.807` (21,403 lines). All line numbers below are full-file line numbers in that log.

Tags: **[V]** verified in the log, **[INF]** inference, **[U]** unverified / not observable from the log.

---

## 0. TL;DR

- **[V] Only 4 `[WhiteFrame]` probes exist in the whole log**, 3 of them inside the whiteout capture range `23:48:57`-`23:49:25`: `23:48:55.473` (line 68293), `23:49:11.562` (line 72294, **out mean 0.529, clip 27.1% while in mean 0.238, clip 0.3%**), `23:49:22.328` (line 75519, out mean 0.409, clip 4.0% vs in clip 0.1%). The 4th is `23:47:33.107` (line 16369, out mean 0.978, clip 95.4%) during the cutscene. **There is no `[WhiteFrame]` probe at all in the normal range `23:49:32`-`23:49:35`**, so a probe-by-probe whiteout-vs-normal diff is not possible for that window.
- **[V] On all 3 whiteout-range probes the pass-flag string is identical:** `passes p1[shafts=0 dof=0 bloom=1] p2[cf=1 gradeDrawn=1] p3[tonemap=1 lut=2] p4[ca=0.12 grain=1/0.07] p5[iv=0 hfog=1 god=1] ssao=0 smaa=1 fxaa=0 pipe=0 mb=1 cutscene=0 menu=0` (lines 68293, 72294, 75519). `[Tanemap]` values are steady (`exp` 0.399-0.400, `sceneLuma` 0.544-0.548); the whiteout is **not** a tonemap/exposure jump.
- **[V] The only pass whose execution line occurs exclusively inside the whiteout window is `[PostFX] DrawGodRays`** - two lines in the entire log, `23:49:03.531` (line 71045) and `23:49:15.919` (line 73566), both `blend=ONE/ONE(rw+raw)`, `exp=0.0034`, `dec=1.00`, with the sun on-screen at `(-0.41,0.38)` and `(0.47,0.68)`. It never prints in `23:49:32`-`23:49:35`, nor anywhere else in the log.
- **[V] `[PostFX] DrawHeightFog` has no per-frame receipt anywhere in the log.** The only string is `DrawHeightFog enter` at `23:47:10.429` (line 1126, startup). Its only observable evidence is the `hfog=1` flag in the WhiteFrame `p5[...]` list, present on every whiteout probe.
- **[V] Bloom is not exclusive:** `[FX] pass->RT fx_bloom_extract` / `fx_bloom_composite` print every ~10 s in both the whiteout range (lines 68286-68291, 71615-71619, 73436-73440, 76708) and the normal range (lines 80343-80346, 85075-85079). However `bloomMipMax` jumps from `0.045` (48:55, line 68293) to `0.326` (49:11 line 72294, 49:22 line 75519), and the first cutscene whiteout at `23:47:33.107` had `bloomMipsCreated=1` with the four `bloom_mip` resources first created at `23:47:33.074` (lines 16352-16355).
- **[V] Strongest non-pass state correlate: the scene camera near plane is `0.30` instead of `0.10` for the whole whiteout interval.** It is `n=0.10` at `23:48:50.314` (line 66326), `n=0.30` from at latest `23:49:00.313` (line 70060) through `23:49:30.564` (line 78335), and back to `n=0.10` by `23:49:30.860` (line 78493). `[Tonemap-L1]` at `23:49:11.361` (line 72240) reads `cam(n=0.30 f=1227.14) driverProj(n=0.30 f=-1.00 A=1.0002)`; at `23:47:44.362` (line 24908) it was `cam(n=0.10 f=1227.14)`. Caveat: the severe whiteout probe at `23:47:33.107` (clip 95.4%) happened while `n=0.10`, so `n=0.30` cannot be the sole cause of every whiteout frame.

Ranking (pass candidates, see section 5): **1. `[PostFX] DrawGodRays` (p5)** > **2. `DrawHeightFog` (p5)** > **3. Bloom (`fx_bloom_extract` / `fx_bloom_composite`)**.

---

## 1. Session facts (in-window)

| Fact | Value | Source |
|---|---|---|
| Pipeline / filter | `pipeline=0 filter=8 bp=3 vp=10 colorFilter=8 ivMode=0` | `[PostFX] CF-SRC` line 71986 (`23:49:10.614`), identical at 66441/78396/82464 **[V]** |
| Surfaces | `pRasFB=07D20C48(2048x2048) camRas=07D1F1D0(1920x1080)` | `[PostFX-REPORT]` **[V]** |
| Tonemap LUT | `operator=2 ps=10603340`, `lut=2` | `[FX] TonemapLUT enable` last printed line 66447 (`23:48:50.478`); it prints every ~10 s before that and not again in the window **[V]** |
| Bloom config | `mips=4 threshold=1.10 intensity=0.80 ps=106049E8/10604790/106046C8/10604920` | `[FX] Bloom enable` lines 70140, 71990, 74902, 78400, 82468 **[V]** |
| SSAO / SSS | `ssao=0` (depth alias unavailable), `sssEnable=0` | lines 66416, 70113; SSS bail lines 66450-66451 **[V]** |
| SMAA | on; `Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` | e.g. line 66418 (**[V]**) |
| Radiosity | `ff=1 vcs=0 doRad=1 mode=1 int=35 limit=120 passes=2` | line 66453, 72001 **[V]** |
| Cutscene state | `CamSwap` cutscene camera active `23:47:10.326` (line 898) -> last `23:48:53.040` (line 68158); 321 `[CamSwap]` lines in window | **[V]** |
| Sun basis | `sun0=(0.909296 -0.376310 0.177686)` constant `23:47:33` -> `23:49:28.997` (line 77809), then slow drift to `(0.899071 -0.375583 0.224963)` at `23:49:49.309` (line 87436); `override=0` | `[SunBasis]` **[V]** |
| Warnings/errors | none in window (only `[ShadowState]` INFO dumps match the fail= filter) | **[V]** |

---

## 2. Exact timeline

| Time | Line | Event |
|---|---|---|
| `23:48:50.004` | 66152 | Window start; `[PBRConst] BldPBR frame=6839 ...` |
| `23:48:50.314` | 66324 | `[CamInfo]` scene=cur=`07D1C09C` same=1, `n=0.1000 f=1227.1432`, driver `A=1.000081 B32=-0.100008 zn=0.1000 zf=1228.2003` |
| `23:48:50.314` | 66326 | `[WVP] cam(n=0.10 f=1227.14) driver(n=0.10 f=1228.20 ...)` |
| `23:48:50.384` | 66384 | `[FlushShieldReapply] state=src layer=dev 7->2 why=rwdrv consensus` |
| `23:48:50.438` | 66412 | `[PostFX-REPORT] frame=6841 filter=8 pipeline=0 ...` |
| `23:48:50.478` | 66441-66453 | Last `[BloomInfo] cutscene=1 bloomEnabled=1 passRuns=0 threshold=1.10 intensity=0.80 ...`; `[PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1)`; `ColourFilter_Modern grading r=1.080 g=0.919 b=0.790`; `TonemapLUT enable operator=2`; `[PF] Lens group CA(int=0.120) Grain(int=0.066)`; `Radiosity` |
| `23:48:50.786` | 66628 | `[WVP] driver projection desync (driver wider - kept): driver(A=1.000081 B32=-0.100008 ...) camera(n=0.100 f=60.000 ...)` |
| `23:48:52.152` | 67568 | `[WVP] ortho projection repaired (zn/zf rangeMatched=0 ...)` (cutscene ortho camera) |
| `23:48:53.040` | 68158 | Last `[CamSwap] 1822A8DC -> 07D1C09C (n=0.1000 f=1227.1432 type=1 sceneCam=07D1C09C)`; cutscene camera swaps stop |
| `23:48:55.392` | 68232 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` |
| `23:48:55.444` | 68286-68291 | `fx_bloom_extract` (960x540, `ps=106049E8`, `src0=raster(FB)`), `fx_bloom_down`, `fx_bloom_composite` (`ps=10604920`, s0=`pRasterFrontBuffer`), **plus 1x `[FxState] zfunc=8->4 restored=1` (line 68287)** |
| `23:48:55.473` | 68293 | `[WhiteFrame] src=both` out mean 0.269 clip 5.7% / in mean 0.060 clip 2.4%, `bloomMipMax=0.045`, `cutscene=0` |
| `23:48:57.416` | 68960 | `[FlushShieldReapply] state=src layer=dev 7->2` (block opens at `23:48:57.394`, line 68932 `[BUILDING] ZWRITE off/desynced on entry`) |
| `23:48:57.438` | 68979 | `[CMP2] site=71167F ... vcol=17000000` |
| `23:48:57.869` | 69192 | `[PostFX] UpdateFrontBuffer: 6 copies, 4 coalesced (last window)` |
| `23:48:57.908` | 69208 | `[PostFX] DrawMotionBlur: vel=0.000 ... fullF=0.00 strength=0.000` |
| `23:49:00.313` | 70060 | `[WVP] cam=07D1C09C cam(n=0.30 f=1227.14) driver(n=0.30 f=1226.70 ...)` - **near plane now 0.30** (first sample after the change; previous n=0.10 sample at `23:48:50.786`) |
| `23:49:00.476` | 70136-70149 | `CF-SRC pipeline=0 ... colorFilter=8`; `[PF] FX pre-tonemap ... (gates: 0/0/1)`; `Bloom enable mips=4 threshold=1.10`; `grading r=1.079 g=0.919 b=0.791`; `Lens group`; `Radiosity` |
| `23:49:00.802` | 70249 | `[WVP] driver projection desync (driver wider - kept): driver(A=1.000245 B32=-0.300073 ...) camera(n=0.300 f=60.000 A=1.005025 ...)` |
| `23:49:03.531` | 71045 | **`[PostFX] DrawGodRays: sun=(-0.41,0.38) exp=0.0034 dec=1.00 shader=0CE12DB8 blend=ONE/ONE(rw+raw)`** |
| `23:49:05.416` | 71600 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=8` |
| `23:49:05.455` | 71615-71619 | `fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite` (no `FxState` line) |
| `23:49:09.820` | 71864 | `[PostFX] UpdateFrontBuffer: 0 copies, 0 coalesced (last window)` |
| `23:49:10.614` | 71986-72001 | (see above) plus `DrawMotionBlur: vel=3.653 lin=259.23/s ang=11.95/s norm=1.00 ramp=1.00 fullF=1.00 strength=0.007` (line 71997) |
| `23:49:11.361` | 72238-72240 | `[Tonemap] TC sceneLuma=0.548 amb=(0.048,0.048,0.048) dir=(1.0,1.0,1.0) shadow=120 fog=52 cloud=1.00 sun=2.00 street=1.00 hour=6 wOld=14 wNew=14 cutscene=0 interior=0`; `VAL exp=0.399 toe=0.550 bl=0.0020 ct=1.11 br=0.070 lift=0.033 curve=0.36 night=0.00`; `L1 cam(n=0.30 f=1227.14) driverProj(n=0.30 f=-1.00 A=1.0002) trusted=1 ... ambO=(0.737,0.737,0.737) baseExp=0.84 carcols=0.966 sunDamp=0.920 sceneExp=0.535 minE=0.150 maxE=0.269` |
| `23:49:11.562` | 72294 | **`[WhiteFrame] src=mod` out p99=0.992 mean **0.529** clip **27.1%** / in p99=0.977 mean 0.238 clip 0.3%, `bloomMipMax=0.326`, `cf rgba1=(104,106,63,63) rgba2=(95,24,12,63)`** |
| `23:49:15.413` | 73414 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=8` |
| `23:49:15.502` | 73436-73440 | `fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite` |
| `23:49:15.919` | 73566 | **`[PostFX] DrawGodRays: sun=(0.47,0.68) exp=0.0034 dec=1.00 shader=0CE12DB8 blend=ONE/ONE(rw+raw)`** |
| `23:49:19.836` | 74572 | `[PostFX] UpdateFrontBuffer: 7 copies, 4 coalesced (last window)` |
| `23:49:20.657` | 74901-74906 | `[PF] FX pre-tonemap ... (gates: 0/0/1)`; `Bloom enable ...`; grading `1.080/0.921/0.794` (74905); `Lens group` (74906); `Radiosity` (74912) |
| `23:49:20.848` | 74992 | `[WVP] driver projection desync (driver wider - kept): ... camera(n=0.300 f=60.000 ...)` |
| `23:49:22.328` | 75519 | `[WhiteFrame] src=mod` out p99=0.992 mean 0.409 clip 4.0% / in p99=0.539 mean 0.031 clip 0.1%, `bloomMipMax=0.326` |
| `23:49:25.479` | 76692 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` |
| `23:49:25.514` | 76708-76712 | `fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite` |
| `23:49:28.997` | 77809 | `[SunBasis]` sun0 starts to drift away from `(0.909296 -0.376310 0.177686)` |
| `23:49:29.855` | 78091 | `[PostFX] UpdateFrontBuffer: 7 copies, 5 coalesced (last window)` |
| `23:49:30.564` | 78335 | `[WVP] cam(n=0.30 f=1227.14) driver(n=0.30 f=1226.70 ...)` (last n=0.30 sample) |
| `23:49:30.661` | 78399-78400 | `[PF] FX pre-tonemap ... (gates: 0/0/1)`; `Bloom enable ...` |
| `23:49:30.860` | 78493 | `[WVP] driver projection desync (driver wider - kept): ... camera(n=0.100 f=60.000 ...)` - **near plane back to 0.10** |
| `23:49:33.179` | 79394 | `[CMP2] site=71167F ... vcol=16000000` (was `17000000`) |
| `23:49:35.175` | 80181-80185 | `[CMP2] ... vcol=16000000`; `[FlushShieldReapply]` blend/src/dst/zen reapply (4 lines) |
| `23:49:35.513` | 80343-80346 | `fx_bloom_extract` / `fx_bloom_down` (`s0 min=3 mag=3`) / `fx_bloom_composite` - **normal range, bloom active** |
| `23:49:37.735` | 81195 | `[PostFX] DrawMotionBlur: vel=0.057 lin=2.72/s fullF=0.00 strength=0.000` |
| `23:49:39.220` | 81703 | `[CMP2] ... vcol=15000000` |
| `23:49:40.665` | 82464-82472 | `CF-SRC`; `[PF] FX pre-tonemap`; `Bloom enable`; `grading r=1.073 g=0.918 b=0.801`; `Lens group` |
| `23:49:40.988` | 82664 | `[WVP] ... camera(n=0.100 f=60.000 ...)` |
| `23:49:45.530` | 85075-85079 | `fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite` |
| `23:49:47.274` | 86039 | `[CMP2] ... vcol=14000000` |
| `23:49:49.807` | 87551-87555 | `Dismember_Shutdown`, `Ragdoll_Shutdown`, `[Shadows/shutdown]`, `[IVMode] shutdown`, `DLL_DETACH complete` |

---

## 3. WhiteFrame probes and whiteout vs normal correlation

All 4 probes in the log (fields trimmed to the discriminating ones):

| Probe | Line | out mean / clip | in mean / clip | `bloomMipsCreated` / `bloomMipMax` | Notes |
|---|---|---|---|---|---|
| `23:47:33.107` | 16369 | **0.978 / 95.4%** | 0.847 / 63.0% | `1` / 0.217 | cutscene, `src=both`; near plane `n=0.10`; mips created 16352-16355; 7x `FxState` in bloom pass 16357-16365 |
| `23:48:55.473` | 68293 | 0.269 / 5.7% | 0.060 / 2.4% | `0` / 0.045 | 5 s after cutscene camera exit; `src=both`; `exp=0.400`; `cutscene=0` |
| `23:49:11.562` | 72294 | **0.529 / 27.1%** | 0.238 / **0.3%** | `0` / **0.326** | **`src=mod`; near plane `n=0.30`; `exp=0.399 sceneLuma=0.548`; `cf rgba1=(104,106,63,63)`; grading `(1.082,0.922,0.795)`** |
| `23:49:22.328` | 75519 | **0.409 / 4.0%** | 0.031 / 0.1% | `0` / **0.326** | `src=mod`; near plane `n=0.30`; `cf rgba1=(96,97,58,63)` |

Normal capture range `23:49:32`-`23:49:35`: **no `[WhiteFrame]` line**; 2 `[CMP2]` (`vcol=16000000`, lines 79394, 80181), 2-4 `[FlushShieldReapply]` (lines 79386-79387 at `23:49:33.164`; 80182-80185 at `23:49:35.175`), `[SunBasis]` ticks, 1 `[PostFX-REPORT]` per ~0.5 s, no `DrawGodRays`, no `BloomInfo` (BloomInfo stops after `23:48:50.478`), no `Tonemap` block (Tonemap prints only at 47:10/47:20/47:30/47:44/49:11).

Reading of the 4 probes **[INF]**: at `23:49:11.562` the pre/post-mod input is nearly normal (`in` mean 0.238, clip 0.3%) but the `src=mod` output has 27.1% clipped pixels and mean 0.529, with `grading`/`cf` inputs unchanged from normal (`r=1.082 g=0.922 b=0.795` vs `1.079/0.918/0.790` at 30:662). The whiteout is introduced **inside the post chain between the `in` and `out` probe points**, not by the scene render or the colour filter math. The only pass-port that differs from the baseline configuration on those frames is the p5 pair `hfog=1 god=1` plus the `n=0.30` projection state.

---

## 4. Pass matrix - what fires in whiteout range vs normal range

| Tag / pass | Whiteout `23:48:57`-`23:49:25` | Normal `23:49:32`-`23:49:35` | Whole log | Verdict |
|---|---|---|---|---|
| `[WhiteFrame]` probe | 3 probes (68293, 72294, 75519), all `p5[... hfog=1 god=1] bloom=1 cf=1 tonemap=1 lut=2 ca=0.12 grain=1/0.07 mb=1 ssao=0 smaa=1` | **0 probes** | 4 probes | probe-level equality across all whiteout frames; no normal-frame probe **[V]** |
| `[PostFX] DrawGodRays` (p5) | **2 lines**: 71045 `03.531` sun=(-0.41,0.38), 73566 `15.919` sun=(0.47,0.68); `exp=0.0034 dec=1.00 blend=ONE/ONE(rw+raw) shader=0CE12DB8` | **0** | 2 execution lines + `DrawGodRays enter` 1127 (`23:47:10.429`) | **whiteout-exclusive in this log** **[V]** |
| `DrawHeightFog` (p5) | flag `hfog=1` in all 3 probes; no execution line | flag unknown; no execution line | `DrawHeightFog enter` only, line 1126 (`23:47:10.429`) | enabled on every probed whiteout frame; silent **[V]/[U]** |
| `fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite` | 68286-68291 (`55.444`), 71615-71619 (`05.455`), 73436-73440 (`15.502`), 76708-76712 (`25.514`) | 80343-80346 (`35.513`), 85075-85079 (`45.530`) | every ~10 s | **fires in both** - not exclusive **[V]** |
| `BloomInfo` | none after `23:48:50.478` line 66441 (`cutscene=1 passRuns=0`) | none | last line 66441 | stale `cutscene=1`/`passRuns=0` while `[FX]` bloom passes run every 10 s **[INF]** |
| `[PF] FX pre-tonemap group` | 66443, 71989, 74901, 78399 (`gates: 0/0/1` = only bloom gate open) | 78399 at `30.661` (0.3 s before range) | same | identical both **[V]** |
| `[PF] Lens group` | 66448, 71994, 74906, 82472 `CA(int=0.120) Grain(int=0.066)` | 78402, 82505 equivalent | same | identical both **[V]** |
| `[PostFX] ColourFilter_Modern grading` | 66446 `1.080/0.919/0.790`; 71993 `1.081/0.922/0.794`; 74905 `1.080/0.921/0.794` | 78403 `1.079/0.918/0.790`; 82561 `1.073/0.918/0.801` | - | no whiteout signature **[V]** |
| `[Tonemap] TC / VAL / L1` | 72238-72240 (`11.361`) only | none | 47:10, 47:20, 47:30, 47:44 (24906-24908), 49:11 | values unchanged vs 47:44; L1 `n` changed 0.10->0.30 **[V]** |
| `[CMP2] site=71167F` | 68979, 69756, 70488, 71024, 71673, 72664, 73226, 73770, 74303, 74961, 75729, 76493, 77171 `vcol=17000000` | 79394, 80181 `vcol=16000000` | first vcol change `23:49:33.179` | fires in **both**; only `vcol` byte changes (steps 0x17->0x16->0x15->0x14 at 49:33/49:39/49:47) **[V]** |
| `[FlushShieldReapply]` | fires continuously; either a 4-state set (`blend/src/dst/zen`, e.g. `52.386`, `59.435`, `03.485`, `12.588`, `16.628`, `22.686`) or a 2-state set (`src/dst`, e.g. `55.395`, `57.416`, `01.468`, `05.486`, `10.584`, `14.626`) | 2-state at `33.164` (79386-79387), 4-state at `35.175` (80182-80185), 2-state at `37.177` | - | fires in **both** (`why=rwdrv consensus`), not a discriminator **[V]** |
| `[PostFX] UpdateFrontBuffer` | `57.869` 6 copies/4 coalesced; `09.820` 0/0; `19.836` 7/4 | `29.855` 7/5; `39.877` 7/5 | - | both **[V]** |
| `[PostFX] DrawMotionBlur` | `57.908` vel=0.000; `10.614` **vel=3.653 lin=259.23/s fullF=1.00** strength=0.007; `20.658` vel=0.000 | `37.735` vel=0.057 fullF=0.00 | - | only non-zero `fullF=1.00` sample is inside whiteout range; strength 0.007, `vel` from camera motion **[V]** |
| `[SunGlare]` | 68232 `55.392 zf=4`; 71600 `05.416 zf=8`; 73414 `15.413 zf=8`; 76692 `25.479 zf=4` | none in range | 4 lines total | only whiteout-range lines exist; `zf=8` on the 2 middle ticks only **[V]** |
| `[FxState] zfunc=8->4 restored=1` | `55.444` x1 (line 68287) | none | 7x at `23:47:33` (16357-16365), 1x at `48:55` (68287) | only in the two post-cutscene/first-bloom frames; bloom passes later have 0 **[V]** |
| `[SMAA] Pass3 skipped` | `00.446`, `10.443`, `20.472` | `30.484`, `40.486` | - | both **[V]** |
| `[PostFX] RefreshSSAODepthAlias` | `50.440`, `00.445`, `10.443`, `20.471` | `30.483`, `40.485` | - | both; SSAO/SSS disabled throughout **[V]** |
| `[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL, skipping` | `55.444` | `35.513` | - | both **[V]** |

---

## 5. Top 3 pass candidates (ranked)

### #1 - `[PostFX] DrawGodRays` (post p5)
- **Exact lines:** `71045` `[23:49:03.531] [PostFX] DrawGodRays: sun=(-0.41,0.38) exp=0.0034 dec=1.00 shader=0CE12DB8 blend=ONE/ONE(rw+raw)`; `73566` `[23:49:15.919] [PostFX] DrawGodRays: sun=(0.47,0.68) exp=0.0034 dec=1.00 shader=0CE12DB8 blend=ONE/ONE(rw+raw)`.
- **Why:** only pass execution line in the entire 87,556-line log that occurs inside the whiteout capture range and not in the normal range; blends additive `ONE/ONE` directly on `rw+raw`; both sun positions are inside the on-screen square; `p5[... god=1]` is set on all 3 whiteout `[WhiteFrame]` probes (lines 68293, 72294, 75519).
- **Weakness:** only 2 lines (either edge-gated or tightly throttled), so "every whiteout frame" is **[U]**; the severe whiteout probe at `23:47:33.107` (line 16369) predates the first `DrawGodRays` execution line; `exp=0.0034` is small on paper - whether it can produce 27% clip depends on `D_GGX`-style additive accumulation not visible in the log **[INF]**.

### #2 - `DrawHeightFog` (post p5)
- **Exact lines:** flag evidence `68293`, `72294`, `75519` (`p5[iv=0 hfog=1 god=1]`); the only named line is `1126` `[23:47:10.429] DrawHeightFog enter`.
- **Why:** enabled on every probed whiteout frame and the only other p5 pass; height-fog is depth dependent, so it is the pass most exposed to the `n=0.30` projection anomaly (candidate state correlate below).
- **Weakness:** **zero per-frame receipts anywhere in the log**; cannot be confirmed or excluded from the log alone **[U]**.

### #3 - Bloom (`fx_bloom_extract` / `fx_bloom_down` / `fx_bloom_composite`)
- **Exact lines:** whiteout range `68286-68291` (`23:48:55.444`), `71615-71619` (`23:49:05.455`), `73436-73440` (`23:49:15.502`), `76708-76712` (`23:49:25.514`); normal range `80343-80346` (`23:49:35.513`), `85075-85079` (`23:49:45.530`); first creation `16352-16355` (`23:47:33.074`, `A16B16G16R16F`).
- **Why considered:** `bloomMipMax` 0.045 -> 0.326 between the 48:55 and 49:11 probes; the only cutscene whiteout probe (16369) has `bloomMipsCreated=1`; a `[FxState] zfunc=8->4 restored=1` anomaly occurred inside `fx_bloom_extract` on the `48:55.444` and `23:47:33` frames (`68287`, `16357-16365`).
- **Why ranked 3rd:** the pass demonstrably runs in both whiteout and normal ranges with identical config (`mips=4 threshold=1.10 intensity=0.80`), so it cannot be the whiteout-exclusive trigger; at most an amplifier (`bloomMipMax=0.326` indicates a bright source feeding it) **[INF]**.

Non-pass state correlate (not a pass, but stronger than #2 in evidence quality): **near plane `n=0.30` instead of `0.10`** - first `WVP` sample `70060` (`23:49:00.313`) `cam(n=0.30 f=1227.14) driver(n=0.30 f=1226.70 ...)`, `[Tonemap-L1]` `72240` (`23:49:11.361`) `cam(n=0.30 ...)`, driver camera constant `camera(n=0.300 ...)` at `70249` (`23:49:00.802`) and `74992` (`23:49:20.848`), last `n=0.30` sample `78335` (`23:49:30.564`), back to `camera(n=0.100 ...)` at `78493` (`23:49:30.860`). The 0.10 window samples are `66326`/`66628` (`23:48:50.314`/`.786`) and `82664` (`23:49:40.988`). The true switch instant lies between the 10 s samples (`48:50.786` -> `49:00.313`, and `49:30.564` -> `49:30.860`), i.e. bracketing the whiteout screenshots `23:48:57`-`23:49:25` almost exactly, and reverting before the normal screenshots `23:49:32`-`23:49:35` **[V]** for the bracketing, **[INF]** for causality.

---

## 6. Evidence limits

- Most tags are throttled (`[PostFX-REPORT]` ~0.5 s, `[SunBasis]` ~1 s, `[WVP]`/`[CamInfo]`/`[BloomInfo]`/`[SunGlare]` ~10 s, bloom `[FX]` ~10 s, `[FX]`/`DrawGodRays` edges only). Absence between samples is weak evidence; only the one-shot `[WhiteFrame]` probes and the single `enter` lines are conclusive when absent.
- **Normal range has no `[WhiteFrame]` sample**, so "fires on every normal frame" cannot be checked probe-for-probe; the comparison rests on pass execution prints (`DrawGodRays` absent, bloom present) and state samples.
- The whiteout apparently spans two regimes: a cutscene-phase whiteout at `23:47:33.107` (mean 0.978, clip 95.4%, near `n=0.10`, `bloomMipsCreated=1`, cutscene camera swaps) and the post-cutscene probes `23:48:55`-`23:49:22` (near `n=0.30`, `src=mod`, `bloomMipsCreated=0`, `bloomMipMax=0.326`). A single root cause must explain both or there are two mechanisms.
- `[BloomInfo]` reports `cutscene=1 bloomEnabled=1 passRuns=0` from `23:47:10` through `23:48:50` although `[FX]` bloom passes execute at `23:48:55.444` and every 10 s after; the flag appears stale after cutscene exit at `23:48:53.040` **[V]** on the mismatch, **[U]** on cause.

---

## 7. Suggested next probes (no code edited)

1. Log `DrawHeightFog` at first execution, and log `DrawGodRays` every invocation with an unthrottled frame counter, to test the p5 pair per frame.
2. Capture the caller of the `n=0.30` near-plane change around `23:48:53`-`23:49:00` (between WVP samples `66628` and `70060`) and the `0.30 -> 0.10` revert between `78335` and `78493`.
3. Add a `[WhiteFrame]` probe inside the normal range (or make it every-N-seconds rather than event-driven) so whiteout and normal frames can be compared with the same probe.

---

Fix type: docs | Duration: 2026-12-24T00:35Z-2026-12-24T00:55Z | Files: docs/reports/whiteout-timeline.md
