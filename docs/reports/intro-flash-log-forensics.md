# Intro cutscene "crazy flashing lights" — log/screenshot forensics (live run)

**Lane:** READ-ONLY analysis. No source/shader/INI edits, no build, game pid 23660 untouched,
`E:\games\gtasa_skygfx_plus\*` read-only.
**Subject run:** gta_sa.exe pid 23660, deployed `skygfx.asi` 2,742,272 B @ 2026-12-26 03:52:36 UTC,
build string `DrawSMAA-hoist d0886dd+1` (binary verified to contain both `cutscene exposure clamp`
and `cutscene clip trim` strings → clip-trim code IS in the deployed build).
**Live log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session `[SESSION] === skygfx run
2026-12-26 03:59:11 pid=23660 ===`, 3821 lines, 657,810 B, last line `[04:00:41.428] [HANG]
suppressed reason=focus`.
**Intro window analysed:** `03:59:34.353 → 04:00:20.789` (2,908 receipts, 186 tags).
**Screenshot in window:** `ShareX\Screenshots\2026-12\gta_sa_OxwK3PF0oG.jpg` @ 04:00:16
(top-down CJ on ground + POLICE car + yellow taxi; visibly under-lit/flat, letterboxed).
Only ONE screenshot exists inside the window → no frame-pair proof of the flash itself; all
conclusions below are from log receipts.

---

## 0. Archive map (correction to the brief)

Rotation naming is off-by-one: the archive file name is the time the *next* session started.

| Archive | Session it actually contains | Intro evidence |
|---|---|---|
| `skygfx_dbg_2026-12-26_020250.log` | 02:02:06 | pre-intro only (1 BloomInfo line) |
| `skygfx_dbg_2026-12-26_021404.log` | 02:02:50 → 02:03:17, ends `[PROBE] TERM code=0xC0000005` (AV) | **no** intro receipts (0 BloomInfo/WfStage/Tonemap) |
| `skygfx_dbg_2026-12-26_032657.log` | **02:14:04 → 02:15:39 = the 02:14 "cutscene whiteout" run** | 2 BloomInfo, 128 PedDirect burned in 266 ms, AmbFrozen 32 (cap), **0 clip trim** |
| `skygfx_dbg_2026-12-26_035911.log` | 03:26:57 → 03:47:28 (previous run) | 1 BloomInfo, 128 PedDirect, 1 PedDirectSum, AmbFrozen 32 (cap), **0 clip trim** |

`cutscene clip trim` count = **0 in the live log and in all four archives** (grep-verified).

---

## 1. Exact timeline — every receipt that changes frame-to-frame or shot-to-shot

### 1a. Shot A — interior cutscene, area=14 int=1 cut=1 (03:59:34.353 → 03:59:57.030)

| Time (UTC) | Receipt (verbatim values) | Δ vs previous |
|---|---|---|
| 03:59:34.353 | `[AmbFrozen] tick=3238 prev=(0.000) new=(0.098) src=obs` → `.356 new=(0.103)` | ambient seeded 0 → 0.103 |
| 03:59:34.353 | `[PedAmb] frame=0 interior=1 in=(0.098) out=(0.150) world=(0.150) bld=(0.150) frozen=(0.098) fill=(0.498) fillDir=(-0.842,0.378,-0.385)` | game ped-ambient 0.098, mod serves 0.150 (floor) |
| 03:59:34.353–.355 | `[PedDirect] n=1..16 ctx=cutscene col=(0.498) flags=1 frameAt=(-0.842,0.378,-0.385) amb=(0.150) area=14` (burst) | 16 spans, one tick |
| 03:59:34.357–.376 | `[PedOwnerOrder] … 0.150 / 0.103 / 0.000` alternating **15 flips in 19 ms** (tool flag: alt=14, 93%) | per-entity ambient split straddling one frame |
| 03:59:34.391 | `[PipeLights] n=1 dir0=(0.000,0.000,0.000) col0=(0.498) anyNaN=0 anyZero=0` | **direct-light direction uploaded as ZERO** |
| 03:59:34.396 | `[CoronaShield] additive drift (forced) … enforced=1`, `[CoronaBlend] dev blend=1 src=2 dst=2` (additive), `[CoronaDepthExit] … OK` | corona forced additive (constant, not alternating) |
| 03:59:34.401 | `ColourFilter_switch enter` + `[PostFX] ColourFilter_switch: filter=8 pipeline=0 smaa=1 ssao=1 motionBlur=1` + `[WfStage] armed …` | postfx chain on, filter=Modern |
| 03:59:34.414 | `[BloomInfo] cutscene=1 bloomEnabled=1 passRuns=0 threshold=1.25 intensity=0.50 quality=2 exp=0.000 sceneExp=0.000 preP99=0.992 preMean=0.416 preClip=12.5% preValid=1` | **passRuns=0 → bloom does not run**; raw frame clipping 12.5% |
| 03:59:34.415 | `[PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1)` | config gates: shafts 0, dof 0, bloom 1 (but self-gated off, see §3c) |
| 03:59:34.421–.424 | `[PostFX] ColourFilter_Modern ENTER rgba1=(64,64,64,63) rgba2=(64,64,64,63)` → `grading: r=0.949 g=0.949 b=0.949 luma=0.247 bright=0.949 tint=0.3` → `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000` → `[Tonemap] TC sceneLuma=0.000 amb=(0.000) dir=(0.000) shadow=200 fog=100 cloud=0.00 sun=2.00 street=1.00 hour=8 wOld=1 wNew=1 wInterp=0.05 cutscene=1 interior=1` → `[Tonemap] VAL exp=0.898 toe=0.283 bl=0.0020 ct=1.15 br=0.070 lift=0.012 curve=0.20 night=0.00 nfloor=0.00` → `[Tonemap-L1] … ambO=(0.196) …` → `[FX] TonemapLUT enable: operator=2` → `[PostFX] IVGrade GATE … RUN` → `[IVGrade] op=2 ivTone=0 mask=0x7A` → `[IVGradeMask] mask=0x7F effective=0x7A applied=1` → `DrawHeightFog enter` → `DrawGodRays enter` → `ColourFilter_switch: done (filter=8)` | exposure state for shot A: **exp=0.898, sceneExp=1.000**; grading constant; IVGrade op2/mask0x7A |
| 03:59:34.467–.477 | `[InteriorSun] active=1 reason=interior transitions=0 selfheal=0`; `[SunBasis] idx=14 sun0=(0.019992 0.019992 -0.999600) …` | interior sun latched |
| 03:59:34.511 | `[SysDump] … area=14 int=1 cut=1 … tcAmb=(0.00,0.00,0.00) tcSkyTop=(255,255,255) tcSkyBot=(5,5,5) dir=(0.00) pAmb=(0.00,0.00,0.00) pAmbF=0x1 pDir=(0.00,0.00,0.00) pDirF=0x1 pDirAt=(-0.02,-0.02,1.00) floor=0.150 ambFloor=0.102 ibl=1` | **FFP globals pAmb=pDir=0** (full light dropout) |
| 03:59:36.012 | `[SysDump] pAmb=(0.15,0.15,0.15) pDir=(0.50,0.50,0.50)` | **+∞ → lit again (2.4 s dark sample)** |
| 03:59:36.357 | `[PedAmbient] in=(0.000) out=(0.150) src=tc frozen=(0.103) tick=5232 n=9367 flips=0` | game ped ambient zeroed, mod serves 0.150 |
| 03:59:34.606 → 03:59:56 | `[PedDirect] n=17..128` (250 ms window): `col` cycles **0.498 ↔ 0.996 ↔ 0.523**, `frameAt` cycles **(-0.842,0.378,-0.385) ↔ (-0.020,-0.020,1.000)**; 9 alternating runs ≥4 (tool) | direct-light colour **2.0×** and heading flip-flop |
| 03:59:40.510 / 42.012 / 43.510 / 45.010 / 46.510 / 48.010 / 51.014 / 52.513 | `[SysDump]` pAmb/pDir sequence: **0.15/0.50 → 0.00/0.00 → 0.15/0.50 → 0.00/0.00 → 0.15/0.52 → 0.00/0.00 → 0.15/0.50 → 0.15/0.50** | 7 A-B-A-B flips at 1.5 s sampling (true rate ≥ that) |
| 03:59:44.407–.417 | 2nd postfx window: `CF-SRC`, `ColourFilter_switch`, `[BloomInfo] exp=0.898 sceneExp=1.000 preP99=0.695 preMean=0.448 preClip=0.0%`, `grading 0.949`, `cutscene exposure clamp 1.500→1.000` | exposure **stable** inside shot A; pre-histogram follows shot content |
| 03:59:46.139 | `[VehAmbient] #1 int=1 final=(0.150) gameFrozen=(0.103) sunFlag=1 sun=live(0.996) floor=0.15 src=pAmbient path=modern` | vehicle ambient 0.150, live sun 0.996 |
| 03:59:54.406–.417 | 3rd postfx window: `[BloomInfo] exp=0.898 sceneExp=1.000 preP99=0.289 preMean=0.151 preClip=0.0%`, `grading 0.949`, clamp again | still exp 0.898 |
| 03:59:54.684 | `[Tonemap] TC sceneLuma=0.000 amb=0 dir=0 … wInterp=0.39 cutscene=1 interior=1`; `[Tonemap] VAL exp=0.898 …` | confirms VAL/TC receipts are 1-per-~20 s (throttled) |

### 1b. Shot boundary — cutscene segment gap (03:59:57.030 → 03:59:57.4xx)

| Time | Receipt | Meaning |
|---|---|---|
| 03:59:57.030 | `[SysDump] … area=0 int=0 cut=0 … clk=06:30:00 wx=14/14@0.43 tcAmb=(0.05,0.05,0.05) tcSkyTop=(90,175,241) tcSkyBot=(193,145,100) pAmb=(0.00) pDir=(1.00)` | **cutscene ends** → exterior, real timecycle returns |
| 03:59:57.031 | `[InteriorSun] transition 1->0 reason=exterior n=1` | interior sun off |
| 03:59:57.032 / .108 | `[AmbFrozen] tick=25662 prev=(0.103) new=(0.000) src=side` → `tick=25669 new=(0.055) src=obs` | zone-side ambient reset |
| 03:59:57.266 | `[PipeLights] n=11988 dir0=(-0.020,0.020,1.000) col0=(0.996,0.996,0.996)` | direct light colour **0.498 → 0.996 (2×)** at the boundary |
| 03:59:57.390 | `[PostFX] DrawHeightFog: density=0.00018 … interior=0 colour=timecycle (0.52,0.52,0.50) … n=1/64` | height-fog receipt fires **only here** (outside cutscene) |
| 03:59:57.413 | `[WfStage] stage=cf_grade p99=0.680 mean=0.331` … 11 stage lines … `[WfStageFirst] first=cf_grade (exit p99=0.539 mean=0.302)` | entry/histogram cadence gate is **open only in this gap** (see §4) |
| 03:59:57.420 | `[VehAmbient] #2 int=0 final=(0.150) gameFrozen=(0.055) sun=live(0.996)` | |
| 03:59:57.430–.431 | `[AmbFrozen] tick=25977 0.055→0.425→0.426 src=obs` (three changes, same tick) | ambient jumps 7.7× in 1 ms |
| 03:59:57.667 | `[VehAmbient] #3 final=(0.426) gameFrozen=(0.426) sun=live(0.418)` | **sun 0.996 → 0.418 (2.4×) between two draws** |
| 03:59:58.372 | `[PedAmbient] in=(0.055) out=(0.426) … flips=3` | ped ambient flips begin |

### 1c. Shot B — exterior cutscene, area=0 int=0 cut=1 (03:59:58.5 → 04:00:20.8)

| Time | Receipt | Δ |
|---|---|---|
| 03:59:58.527 | `[SysDump] cut=1 pAmb=(0.00) pDir=(0.00) pDirAt=(-0.91,0.38,-0.18)` | **dark** |
| 04:00:00.930 / .986 | `[AmbFrozen] tick=29491 0.426→0.406 src=drop`, `tick=29547 →0.383 src=drop` | dip-latch accepting lower side |
| 04:00:01.542 | `[SysDump] pAmb=(0.05) pDir=(1.00)` | lit |
| 04:00:03.044 | `[SysDump] pAmb=(0.00) pDir=(0.00)` | **dark again** |
| 04:00:03.491 | `[PedDirectSum] cap=128 suppressed=194175 ctx=cutscene tick=31788 note=budget_exhausted` | **194,175 ped spans saw pDirect state differ from the last recorded value** (~6.7k/s over the 29 s) |
| 04:00:04.412–.425 | 4th postfx window: `CF-SRC`, `grading 0.949`, `[BloomInfo] exp=0.472 sceneExp=0.530 preP99=0.992 preMean=0.426 preClip=1.5%` | **exposure step: exp 0.898→0.472 (−47 %), sceneExp 1.000→0.530 (−47 %)** |
| 04:00:04.542 | `[SysDump] pAmb=(0.38) pDir=(0.90)` | lit |
| 04:00:07.541 / 09.044 | `[SysDump] pAmb=(0.00) pDir=(0.00)` ×2 | **dark, 3 s** |
| 04:00:07.964 / 08.126 / 08.128 | `[AmbFrozen] 0.383→0.426 src=obs`; `tick=36686 0.426→0.274 src=drop`; `2 ms later tick=36686 0.274→0.426 src=obs` | **same-tick drop→obs pair = 1.55× ambient oscillation** |
| 04:00:08.562 / .807 | `[VehAmbient] #6 final=(0.274) sun=live(0.370)` → `#7 final=(0.426) sun=live(0.996)` | ambient 1.55×, **sun 2.7×** between draws 245 ms apart |
| 04:00:09.120–.122, 10.022–.043, 10.186–.188, 10.625–.637, 11.657–.659 | 5 more same-tick `drop → obs` pairs (0.426 ↔ 0.274) | repeated A-B-A-B at ~0.5–1 s |
| 04:00:10.376 | `[PedAmbientSum] n=16379 in=[0.055..0.426] out=[0.274..0.426] uniqIn=8 uniqOut=3 flips=9` | **9 ped-ambient flips in a 2 s window, 3 distinct out-values** |
| 04:00:12.377 | `[PedAmbientSum] … uniqOut=3 flips=4` | still flipping |
| 04:00:14.405–.420 | 5th postfx window: `grading 0.949`, `[BloomInfo] exp=0.472 sceneExp=0.530 preP99=0.320 preMean=0.161` | exposure stable at new level |
| 04:00:15.041 | `[SysDump] pAmb=(0.43) pDir=(1.00)` | lit |
| 04:00:16.544 | `[SysDump] pAmb=(0.05) pDir=(0.37) pDirF=0x0` | **direct-light FLAG OFF** (rpLIGHTLIGHTATOMICS cleared) + 0.37 colour → near-dark |
| 04:00:16.638 | `[AmbFrozen] tick=45185 0.426→0.383 src=drop` (**32nd = last** line of the 32-line session budget; live log total `grep -c AmbFrozen` = 32) | all further ambient flips become **invisible in the log** (receipt exhaustion) |
| 04:00:17.208 → 04:00:20.789 | `[VehAmbient] #17..#30` alternate `final=(0.383) ↔ (0.246)` (1.56×) and `sun=live(0.319) ↔ (0.896)` (2.8×), every ~0.25–0.9 s | A-B-A-B to the end of the log |
| 04:00:16 screenshot | CJ on ground, police car, taxi — **flat, dark, no directional shading** | consistent with `pDir=0.37 / pDirF=0x0` and `exp=0.472` at that instant |

**Receipts with NO change inside a shot (stability evidence):** `ColourFilter_Modern grading`
(all 5 samples `r=g=b=0.949 luma=0.247 bright=0.949 tint=0.3`), `[IVGrade] op=2 ivTone=0 mask=0x7A`
(1 sample), `[Tonemap] VAL exp=0.898 toe=0.283 …` (both shot-A samples), `[BloomInfo]` passRuns=0
(all 5), `[CoronaBlend]` (all 24 identical `blend=1 src=2 dst=2`), `[CoronaDepthExit] OK` (all 24),
`[InteriorSun] active=1 reason=interior` (stable through shot A), `[MirrorState]` (all 24 identical).

---

## 2. A-B-A-B / repeated toggling tags (live + archives)

Run with `python tools/analyze_cj_flicker.py --log <live> --from 03:59:34 --to 04:00:21 --alt-min 4`
(output: session temp `flash_forensics/cj_flicker_intro.txt`) plus custom python over live + both
introspective archives.

### 2a. Light-value alternations (the ones that change screen brightness)

| Tag / field | Alternation | Evidence |
|---|---|---|
| `[SysDump] pAmb / pDir` | `0.15,0.50 ↔ 0.00,0.00` — 7 flips in shot A at 1.5 s sampling; `0.00↔0.38↔0.43↔0.05` and `pDir 0.00↔1.00↔0.90↔0.37` in shot B; `pDirF 0x1 ↔ 0x0` at 04:00:16.544 | live log, §1 |
| `[PedDirect] col` | `0.498 ↔ 0.996 ↔ 0.523` (2.0×), 9 alternating runs ≥4 in shot A; **archive 02:14:23.230→.494: 112 receipts in 264 ms alternating every 1–4 ms** | live + `…_032657.log` |
| `[PedDirect] frameAt` | `(-0.842,0.378,-0.385)` ↔ `(-0.020,-0.020,1.000)` (outdoor ↔ interior heading) every 2–4 ms in 02:14 archive, every receipt in live | live + archive |
| `[AmbFrozen] new` | `0.426 ↔ 0.274` and `0.383 ↔ 0.246` via `src=drop` → `src=obs` **in the same tick** (tick=36686, 40217, 37113, 37679, 38582, 38746, 39184) | live; archive 02:14 `0.773→0.181 src=drop` then `obs` |
| `[VehAmbient] final` + `sun=live` | `0.426 ↔ 0.274` (1.55×) and `0.383 ↔ 0.246` (1.56×); `sun 0.996 ↔ 0.370 ↔ 0.354 ↔ 0.319` (2.7–2.8×); archive 02:14 alternates **`src=pAmbient ↔ src=timecyc`** with `0.770 ↔ 0.304` (2.5×) and `sun 1.000 ↔ 0.411` | live + `…_032657.log` |
| `[PedAmbientSum] flips` | flips=3 (03:59:58.372), 2 (04:00:02.373), **9 (04:00:10.376)**, 4 (04:00:12.377); `uniqOut=3` | live |
| `[PedOwnerOrder] amb` | `0.150 ↔ 0.103 ↔ 0.000`, 15 flips in 19 ms (tool: alt=14, 93 %) | live |
| `[PipeLights] dir0/col0` | `col0 0.498 ↔ 0.996 ↔ 1.000`; `dir0 (-0.020,-0.020,1.000) ↔ (-0.909,0.376,-0.178) ↔ (0.392,0.905,-0.167)` — 5 alternating runs | live |

### 2b. Render-state toggles flagged by the tool (alt ≥ 4, 03:59:34–04:00:21)

`[ZState]` flips=53 alt=20 (38 %) · `[FlushShieldReapply] field rw↔drv` flips=45 alt=43 (**96 %**) ·
`[BldShadow]` flips=45 alt=18 · `[MirrorPass]` flips=42 alt=39 (93 %, gate+no-gate pairs) ·
`[SkyRT] entry↔exit` flips=30 alt=28 (93 %) · `[DecalState] decal_static↔decal_stored` 89 % ·
`[PedOwnerOrder] close↔open` 93 % · `[PF]` (FX-group receipt vs done receipt) 89 % ·
`[FlushDraw3L]` fields `2↔5`, `2↔6` 71 % · `[SMAA]` 75 % · `[CopTrim] 0↔1` 80 %.

Of these only `[ZState]`, `[FlushShieldReapply]`, `[BldShadow]`, `[FlushDraw3L]` touch live
device state during the shot; the rest are enter/exit receipt pairs (expected). None of them
carry a brightness value, so they are *secondary* suspects at most.

### 2c. Not found (asked for, absent)

`[PedAmbPin]` — **0 hits**, `[Lighting]`/`[PedFill]`-style `Lighting` tag — **0 hits** (these tag
names do not exist in this build). `[WhiteFrame]` — 0 hits in live and all archives.
`cutscene clip trim` — 0 hits everywhere.

---

## 3. Flash classification — which of (a)/(b)/(c)/(d)

### (a) Exposure / tonemap swing — **PRESENT but shot-to-shot only, not per frame**
- Shot A: `exp=0.898 sceneExp=1.000` at 03:59:34.414, 03:59:44.413, 03:59:54.413 (and
  `[Tonemap] VAL exp=0.898` at .424 and 03:59:54.684) — **constant across 20 s**.
- Shot B: `exp=0.472 sceneExp=0.530` at 04:00:04.425 and 04:00:14.412 — constant.
- One step between shots: **−47 % brightness** at 04:00:04.425 (sceneExp 1.000 → 0.530).
- Root of the step: `sceneExposure = 1/max(0.5 + sceneLuma*2.5, …)` clamped to [0.5,1.5], then
  cutscene-clamped to ≤1.0 (`postfx_colourfilter_modern.cpp:304-315`). Shot A has
  `sceneLuma=0.000` (timecycle zeroed) → pins 1.5 → clamp 1.0; shot B has real timecycle
  luminance → 0.530. So the step is *deterministic at shot boundaries*, not a flicker.
- Receipt artefact (not a visual event): `[BloomInfo] exp=0.000 sceneExp=0.000` at 03:59:34.414
  is taken *before* the first `ColourFilter_Modern` fills `s_wfState`; VAL at +10 ms shows 0.898.
- **Verdict: (a) contributes a 1.9× brightness change once per shot boundary; it cannot produce
  the "crazy" flashing by itself.**

### (b) FFP lighting `pAmbient`/`pDirect` flip — **DOMINANT, per-frame**
Quantified:
1. `[SysDump]` (1.5 s sampling) shows the FFP globals going to **exactly (0,0,0)** for both
   `pAmb` and `pDir` 5× during shot A (03:59:34.511, 42.012, 45.010, 48.010) and 4× during shot B
   (03:59:58.527, 04:00:03.044, 07.541, 09.044, 18.047), alternating with 0.15/0.50 and 0.38/0.90.
   `pDirF=0x0` (light flag cleared) at 04:00:16.544.
2. `[PedDirectSum] suppressed=194175` (04:00:03.491): after the 16-line burst, **every** ped span
   found `pDirect` colour/flags/heading different from the last recorded value → the direct light
   state is unstable at span granularity (~6.7 k changes/s).
3. `[PedDirect] col` 0.498 ↔ 0.996 = exactly 2.0×, `frameAt` flips between the outdoor sun
   heading and the interior override heading. Archive 02:14 shows the same at **1–4 ms spacing**.
4. `[VehAmbient] sun=live` 0.996 ↔ 0.370 (2.7×) and `final` 0.426 ↔ 0.274 (1.55×) between draws
   245 ms apart; `[AmbFrozen]` proves the same-tick `drop`→`obs` mechanism.
5. `[PipeLights] col0/dir0` uploaded to the PBR building/vehicle shaders follows the same values.
- **Verdict: (b) is the flash. Magnitudes: ambient 1.55–4.0×, direct light 0→1.0 (infinite) and
  0.37↔0.996 (2.7×), ped direct 2.0×, all changing within a single frame (span granularity).**

### (c) Corona / bloom / godrays / sun-glare pulse — **RULED OUT for the cutscene window**
- Bloom: `[BloomInfo] passRuns=0` on all 5 lines; `DrawBloom` early-returns on
  `IsGameInMenuOrPaused()` (`postfx_fx_post.cpp:81`) which is true while `CCutsceneMgr::ms_running`
  (`postfx_state.cpp:90-92`). Bloom never runs inside the intro → cannot pulse.
- Height fog: `DrawHeightFog` returns on `IsGameInMenuOrPaused()` (`postfx_atmos.cpp:122`) **and**
  on `CCutsceneMgr__ms_running` (`postfx_atmos.cpp:~130`); its only receipt in the log is
  `n=1/64` at 03:59:57.390, i.e. in the non-cutscene gap.
- God rays: same `IsGameInMenuOrPaused()` gate (`postfx_atmos.cpp:468`); only `DrawGodRays enter`
  scope line at 03:59:34.424 (one-shot scope receipt).
- Sun glare: `[PresetOwn] key=sunGlare raw=0` (disabled); `doglare=0` in every `[SysDump]`.
- Corona: `[CoronaBlend]` all 24 lines identical (`blend=1 src=2 dst=2` additive),
  `[CoronaDepthExit] … OK` all 24, but `[CoronaShield] additive drift (forced) … enforced=1`
  (03:59:34.396, 03:59:40.382, 04:00:08.478, 04:00:10.482) — constant, no alternation.
- **Verdict: (c) not the flash. The forced-additive corona shield is a separate, constant state.**

### (d) PostFX state toggles — **NOT per frame; only shot-boundary changes**
- `grading r=g=b=0.949` identical at all 5 samples; `IVGrade op=2 mask=0x7A` (1 sample);
  `ColourFilter_Modern ENTER rgba1/rgba2=(64,64,64,63)` identical; `filter=8 pipeline=0 smaa=1
  ssao=1 motionBlur=1` identical in all 5 `ColourFilter_switch` lines.
- `[ZState]`/`[ShadowState]` alternations are enter/exit pairs (in↔out), not value flips of a
  brightness control.
- **Verdict: (d) contributes nothing measurable; the only postfx change is the (a) exposure step.**

### Conclusion
**Combination, dominated by (b):** the flash is FFP lighting state churn —
`pAmbient`/`pDirect` colour, flags and heading changing at ped-span granularity (0↔0.15 ambient,
0↔0.50↔1.00 direct, 0.498↔0.996 ped direct, `pDirF` 0x1↔0x0), amplified by the ambient dip-latch
(`drop`/`obs`) oscillating 1.55×. Layered on top: one deterministic −47 % exposure step per shot
boundary (a). Bloom/godrays/heightfog/glare (c) and colour grading (d) are provably inactive or
constant during the intro.

---

## 4. Why `cutscene clip trim` never logs (dead receipt, structural)

Code chain (all in the deployed binary — strings verified with `grep -a -c` on `skygfx.asi`):

1. `postfx_colourfilter_modern.cpp:235` — `bool isCutscene = CCutsceneMgr__ms_running;`
2. `postfx_colourfilter_modern.cpp:328-345` — trim block: `if(!isCutscene) reset; else { if(s_pfWfEntry.valid){ … dbglog_throttle("tonemap_cuttrim"); dbglog("[Tonemap] cutscene clip trim: …") } sceneExposure *= trim; }`
3. `s_pfWfEntry` is only sampled at `postfx_colourfilter_switch.cpp:92-103`:
   `s_pfWfEntry.valid = false;` (every frame) → `bool wfDue = FxWhiteFrameDue();` → `if(wfDue) FxPostWfSampleRT0(&s_pfWfEntry);`
4. `postfx_receipts.cpp:453-469` — `FxWhiteFrameDue()`:
   `needReceipt = config->postfxDumpDebug != 0;`
   `needClamp   = config->bloomEnable != 0 && !IsGameInMenuOrPaused();`
   `if(!needReceipt && !needClamp) return false;`
5. `postfx_state.cpp:90-92` — `IsGameInMenuOrPaused() { return CMenuManager__m_bMenuActive || CCutsceneMgr__ms_running || CPostEffects::m_bDisableAllPostEffect; }`

**Therefore, whenever `isCutscene == true` (the trim's own pre-condition),
`IsGameInMenuOrPaused()` is also true → `needClamp == false`; with `postfxDumpDebug == 0`
(`needReceipt == false`) → `FxWhiteFrameDue()` returns false → the entry histogram is never taken →
`s_pfWfEntry.valid` stays false → the trim body is skipped → the receipt cannot print.**
The two conditions are logically mutually exclusive: **the clip trim is dead code in the shipping
config, exactly in the scenario it was written for.**

Corroborating log evidence:
- `[BloomInfo] passRuns=0` on **all 5** lines — that field is literally
  `config->bloomEnable && !IsGameInMenuOrPaused()` (`postfx_wfreceipt.cpp:314-340`), i.e. direct
  proof `IsGameInMenuOrPaused()==1` for the whole intro.
- `postfxDumpDebug=0`: 0 `[FBWP]` lines in the log (`main_scene.cpp:1024` would print
  `[FBWP] frameBuffer watchpoint probe active (postfxDumpDebug=1)`), default `0`
  (`main_config.cpp:2001`, `presets_vanilla.cpp:148`).
- `[WfStage] stage=…` samples appear **once**, at 03:59:57.413 — inside the `cut=0` gap
  (`[SysDump] … cut=0` at 03:59:57.030). Stage sampling also requires `s_pfWfDueThisFrame`
  (`postfx_wfreceipt.cpp:212-218`), so the cadence gate is demonstrably **closed during cutscene
  frames and open only outside them**. 03:59:34.401 (first cutscene frame) produced no trim line
  because `wfDue` was false there, and `dbglog_throttle("tonemap_cuttrim")` would have allowed the
  first call of the session anyway (stamp = 0) — so `valid=false`, not throttling, is the blocker.
- Secondary hazard (not the current blocker, but must be fixed with it): `dbglog_throttle` uses a
  **64-slot hash of the tag string** (`skygfx.h:129-141`), so unrelated tags share a 2 s window.
  `tonemap_cuttrim` shares slot 15 with `wfstage` (`postfx_wfreceipt.cpp:244`), `menu_rows_tab`,
  `shadowcontract_entry_drift`; `tonemap_cutexp` shares slot 16 with `cf_switch` and
  `cf_modern_grading`. Observed live: the postfx receipt family
  (`cf_switch`, `cfmodern_enter`, `cf_modern_grading`, `bloominfo`) all emit at an identical
  10.00 s cadence instead of their nominal 2 s window, and `cutscene exposure clamp` printed only
  3× in 90 s — i.e. slot contention already delays/starves these receipts.

Also note: even if the gate opened, `s_pfWfEntry` must succeed an RT0 readback
(`postfx_wfreceipt.cpp:53-166`: requires `D3DFMT_A8R8G8B8/X8R8G8B8`); `[BloomInfo] preValid=1`
proves the same helper succeeds later in the same call, so readback itself is healthy.

---

## 5. Candidate code paths for the sibling analysis lanes

**Lane A — FFP direct-light state churn (pDirect colour/flags/heading)**
- `src/entities/chars_ambient.cpp:470-545` `chars_PedFillEnter` — span-local
  `rpLIGHTLIGHTATOMICS` activation, LTM `at` write, knobs fill (inert in shipping INI).
- `src/entities/chars_ambient.cpp:577-625` `chars_PedFillLeave` — writes back saved colour/flags/
  heading per span (~2 k spans/s; the documented fight with the game's per-frame light writes).
- `src/entities/chars_ambient.cpp:414-467` `chars_PedDirectReceipt` (+ `:405-410` burst/window
  constants, `:440` `[PedDirectSum]`).
- `src/entities/chars_ambient.cpp:479-483` — history comment: old `cutsceneStabilize` raised
  `pDirect->color` to `DirectionalLightColourForFrame` (.996 vs game .498) and caused the whiteout;
  current build leaves it game-driven, so the remaining 0.498↔0.996 churn is **game-driven or a
  third writer** — identify it here.
- `src/core/weather_dir.cpp:28-51` `Weather_SyncDirectionalLight` — writes
  `DirectionalLightColourForFrame` + `RpLightSetColor(pDirect, …)`; interior-guarded at line 33
  (`CGame__currArea != 0 → return`), i.e. **inactive during the interior shot** but active in shot B.
- `src/core/main_lights.cpp:14-37` `SetLightsWithTimeOfDayColour` (wrapper currently **not wired**;
  mobile-only `RpLightSetColor` at :49-50) — confirm no other hook writes pDirect.
- `src/core/weather.cpp:317-320`, `src/core/diagnostics.cpp:1164-1169` (readers, for correlation).
- Game side to attribute: `SetLightsWithTimeOfDayColour` 0x7354E0, `SetLightColoursForPedsCarsAndObjects`
  0x735D90 (per the comments in `chars_ambient.cpp:668+`).

**Lane B — ambient dip-latch oscillation (`drop`/`obs`, 0.426↔0.274)**
- `src/render/pipeline_ambient.cpp:289` `kGameAmbDipHoldTicks = 2` (too short for cutscene shots);
  `:292` `kAmbFrozenLogCap = 32` (**receipt budget exhausted at 04:00:16.6 — later flips invisible**);
  `:341-405` `GameAmbientRollFrame` with the `drop` branch at `:388-397`;
  `:443-470` `GameAmbientServe` + `[AmbFrozen]` receipt (`:458`).
- `src/entities/chars_ambient.cpp:640+` `chars_PedAmbientEnter` (raise-against-frozen),
  `:293` `[PedAmbientSum] flips=…`, `:165-190` flip statistics.
- `src/render/vehicle_specular.cpp:360-395` `[VehAmbient]` receipt (exposes `final`, `gameFrozen`,
  `sun=live`, and in the 02:14 archive the `src=pAmbient ↔ src=timecyc` alternation).
- Building/world side: `buildingAmbient` / `GetTimecycleAmbientPBR()` upload in
  `src/render/buildingPipe.cpp` (same frozen input — check whether the world ambient inherits the
  1.55× oscillation).

**Lane C — tonemap/exposure + receipt plumbing**
- `src/render/postfx_colourfilter_modern.cpp:235` (`isCutscene`), `:304-315` (cutscene exposure
  clamp, `dbglog_throttle("tonemap_cutexp")`), `:328-345` (clip trim, `tonemap_cuttrim`),
  `:354` (`tonemap_intexp`), `:473` (`tonemap_clamp`), `:544` (`tonemap_nightfloor`).
- `src/render/postfx_colourfilter_switch.cpp:92-103` (entry sample gated by `wfDue`), `:317-320`
  (`FxPostBloomInfoReceipt`), `:332` (`[PF] FX pre-tonemap group` gates).
- `src/render/postfx_receipts.cpp:453-469` (`FxWhiteFrameDue` — the gate that makes the trim dead).
- `src/render/postfx_state.cpp:90-92` (`IsGameInMenuOrPaused` includes the cutscene flag).
- `src/render/postfx_wfreceipt.cpp:49-166` (RT0 histogram helper), `:160-164`
  (`FxPostEntryFrameIsWhite`), `:200-265` (`WfStage` arm/sample/emit), `:244`
  (`dbglog_throttle("wfstage")` — slot-15 collision), `:314-340` (`FxPostBloomInfoReceipt`).
- `src/skygfx.h:96` (`DBGLOG_THROTTLE_MS 2000`), `:129-141` (`dbglog_throttle` 64-slot hash) —
  the starvation mechanism behind the missing/10 s-cadence receipts.

**Lane D — postfx passes, corona, point lights, interior sun**
- `src/render/postfx_fx_post.cpp:71-81` (`DrawBloom` cutscene/menu gate + `:120-131` white-frame
  input clamp), `:131` (`[BloomInfo] input clamp` receipt).
- `src/render/postfx_atmos.cpp:115-135` (`DrawHeightFog` gates incl. explicit cutscene gate),
  `:457-470` (`DrawGodRays` gates), `:71-110` (height-fog receipt).
- `src/render/corona_window.cpp:614-630` (`[CoronaShield] additive drift (forced)` — constant
  forced-additive corona state), `src/render/corona_draw.cpp:666` (corona throttle).
- `src/render/coronaShield.cpp:223-270` (`[PtLightDiag]` — point-light count steps 10→0→1→2
  across the intro: no point light registered in shot A at all).
- `src/render/interior_shadows.cpp:67-80, 409` (`[SunBasis]`, `[InteriorSun]` — stable in shot A,
  transition only at 03:59:57.031).
- `src/render/pipeline_lights.cpp:18` (PipeLights 1 s receipt; `dir0=(0,0,0)` at 03:59:34.391 —
  zero-direction upload, check the normalisation guard).

---

## 6. Permanent fix requirements + receipts that prove them

| # | Requirement | Receipt that must change (proof) |
|---|---|---|
| F1 | **Single owner of `pDirect` per frame.** No per-span save/restore fighting the game's per-frame light write: apply fill/activation once per frame (or restore only fields the span actually mutated *and* only if no foreign write landed), and never re-point `ltm->at` when the game has moved the light. | `[PedDirectSum] suppressed / spans → 0` (today `suppressed=194175`); `[PedDirect] col` and `frameAt` constant within a shot (0 alternating runs, tool `--alt-min 4` → 0 flags). |
| F2 | **Ambient latch must not oscillate inside a shot.** `drop` requires a minimum dwell (time-based, e.g. ≥250 ms of strictly-lower observations) in addition to `kGameAmbDipHoldTicks`, and a same-tick `drop`→`obs` pair must be impossible (commit the drop only at frame roll, after all observations). | `[AmbFrozen]` same-tick `drop→obs` pairs = 0; `[VehAmbient] uniqOut per shot = 1` (today 3); `[PedAmbientSum] flips` per 2 s = 0 (today 9). |
| F3 | **No full-zero FFP light while a shot renders.** Either the mod serves its frozen/floor value to `pAmbient`/`pDirect` at one well-defined point each frame, or it documents the game's authored zero and then must not compensate elsewhere. `pDirF=0x0` must not occur mid-cutscene. | `[SysDump]` count of `pAmb=(0.00,0.00,0.00)`/`pDir=(0.00,0.00,0.00)` samples during `cut=1` → 0; `pDirF=0x0` occurrences → 0. |
| F4 | **Exposure constant within a shot, stepped only at shot boundaries with a documented transition.** Kill the 1.9× shot-A/shot-B step or ramp it over ≤200 ms with a receipted shot-boundary event. | New bounded per-frame `[TonemapFrame]` receipt (own throttle tag, ≤10 lines/s): `exp` delta between consecutive frames = 0 inside a shot; `[BloomInfo] exp/sceneExp` series shows at most one step per shot. |
| F5 | **Make the clip-trim receipt reachable** — decouple `FxWhiteFrameDue`'s `needClamp` from `IsGameInMenuOrPaused()` (the entry sample is consumed by the cutscene trim itself), **or** set `needReceipt = postfxDumpDebug != 0 || CCutsceneMgr__ms_running`. | `[Tonemap] cutscene clip trim` lines appear during `cutscene=1` (`trim=1.000` when `preP99 ≤ 0.96`, `<1` only while clipping). |
| F6 | **Fix `dbglog_throttle` slot collisions** (per-tag timestamp table instead of `hash(tag)%64`, or ≥512 slots + no shared windows). | Each throttled receipt emits at its own nominal window live: `cutscene exposure clamp` every 2 s while the clamp applies (today 3×/90 s at a 10 s group cadence), `cf_switch`/`bloominfo`/`cf_modern_grading` decoupled from each other. |
| F7 | **Cutscene pass gates (bloom/heightfog/godrays) stay off during cutscene but must not cause a boundary pop.** Receipt the ON/OFF transition and keep it consistent with F4's exposure step. | `[PF] FX pre-tonemap group` + a new `pass-gate change` receipt showing a single, receipted transition at the cutscene boundary; no gate flip inside a shot. |
| F8 | **Screenshot proof harness** (the window had only 1 shot). Capture ≥10 shots per cutscene segment and diff. | `tools/analyze_cj_flicker.py --dark-thresh 0.94` over the set: 0 DARK frames and mean-luma A/B delta < 2 % inside a shot; `tools/live_correlate.py` maps each shot to its log window. |

**Cross-run regression set:** the same receipts must be clean in all three intros (live
03:59:34, archive 03:27:53, archive 02:14:23) — the 02:14 archive is the harshest (112 pDirect
receipts in 264 ms, `AmbFrozen 0.773→0.181`, `VehAmbient src=pAmbient↔timecyc 0.770↔0.304`).

**Known receipts that will hide the bug if left as-is:** `[AmbFrozen]` 32-line cap
(`pipeline_ambient.cpp:292`, exhausted at 04:00:16.6 in the live run and at 32 lines in both
archives) and `[PedDirect]` 128-line cap (`chars_ambient.cpp:405`) — both must be raised or
replaced by a rolling counter (`[PedDirectSum]` already exists and is the right pattern).

---

### Commands used (read-only)
```
grep/awk/python over E:\games\gtasa_skygfx_plus\skygfx_dbg.log (+ 4 archives)
python tools/analyze_cj_flicker.py --log <live> --from 03:59:34 --to 04:00:21 --alt-min 4 --top 25
grep -a -c "<string>" E:\games\gtasa_skygfx_plus\skygfx.asi     # binary contains clip-trim code
git log / sed / grep -n  over src\   (file:line citations)
```
No files outside this report were written; no build; pid 23660 untouched.

Fix type: analysis | Duration: 2026-12-26 04:05:00–04:31:00 UTC | Files: docs/reports/intro-flash-log-forensics.md
