# Giant flat triangles / rectangles - origin (row 51)

Lane: doc-writer (read-only outside this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-24. Issue: `docs/plans/next-lanes.md:829` row 51; class E in
`docs/reports/screenshot-issues-register.md:226-262`.

Legend: **[V]** verified in the log/source read here · **[M]** quoted from an existing
measured doc · **[INF]** inference · **[U]** unmeasured / not observable in these logs.
Line numbers are the current-tree snapshot at write time; the tree is live and moves.

---

## 0. Headline

1. **The 06:18:44.645 flush is not a WVP collapse.** It is a screen-space Im2D batch
   (`fvf=0x144` = `XYZRHW|DIFFUSE|TEX1`, stride 28, 34 quads) whose **inherited** device
   state ignores the radial `cloud1` texture: `s0(cop=3 ca1=2 ca2=0)` =
   `SELECTARG2(DIFFUSE)` [V] (`skygfx_dbg_2026-12-23_062625.log:1033143`,
   `src/render/spriteFlushShield.cpp:507-581`). At probe time the device is also blend-off,
   depth-off (`blend=0 src=5 dst=6 zen=0 zf=8`) while rw/drv hold additive `1/2/2/1`.
2. **The probe is before the repair, and the 06:18 binary emits no stage-0 repair receipt (0 `[SfStage0]`).** In the
   current tree the probe sits above `spriteFlushReapplyConsensus()` and the flush-entry
   depth contract (`src/render/spriteFlushShield.cpp:633-647`); the log shows the old
   `[FlushShieldReapply]` writing the device from rw/drv consensus at `06:18:44.675`
   (`062625.log:1033335-1033338`). Stage 0 has no L1/L2 twin; that binary prints **zero**
   `[SfStage0]` lines, so `cop=3` is the state that is not repaired there. The current tree
   adds `spriteFlushConsensusStage0()` (`src/render/spriteflush_consensus.cpp:261-330`,
   gated by `spriteStateShield` at `:266`, called at `:420`).
3. **The giant size is measured in the newer 23:46 run, not in the 06:18 run.**
   `[SpriteQuad] tag=flush70CF20` reports half-extents up to **2338 px** (full quad span
   ~4676 px on a 1920x1080 camera) from texture `cloud1 64x64`, vertex colour
   `(109,36,31,255)` (warm orange/brown) and 40k-144k quads per 5 s during the 23:47:33-
   23:49:25 interval [V] (`skygfx_dbg.log:17048,21050,67658,68898,71940,73470,74892`).
   This is the signature of **uncapped CPointLights fog/glow sprite size** near the camera
   (`src/render/coronaShield.cpp:661-684`, `src/core/main_lights.cpp:177-190`), not a
   vertex-buffer or WVP collapse. A quad is two triangles; a ~4.7k px quad clipped by the
   viewport reads as a giant flat rectangle/trapezoid/triangle.
4. **The 06:18 run predates the size receipt** (0 `[SpriteQuad]`, 0 `[CoronaFlush]`,
   0 `[CoronaWhite]`, 0 `[SfStage0]` in `062625.log`), so "the 06:18 34-quad batch was
   oversized" is **[INF]**, not measured. The flat-colour state at 06:18 is measured; the
   oversized geometry is measured in the 23:46 run on the same `0x70CF20` path.
5. **Depth prepass and GPU particles are eliminated for these runs.** Both are already off
   in the 06:12 INI backup (`skygfx.ini.bak_edgesmooth_20261223_061220:91,133`), the live
   INI (`skygfx.ini:91,135`), and the logs have 0 `DepthPrepass`/`QuarterDepth`/`GPUPart`
   tags. The `depthPrepassEnable=0` A/B is a **no-op**, not a bisect run.
6. **Ranking:** (1) oversized CPointLights `cloud1` sprite quads; (2) stage-0
   `SELECTARG2(DIFFUSE)` flat-colour leak (blend/depth drift co-present, repaired in the
   newer run); (3) additive over-brightening / premultiply mismatch as the whiteout-window
   glow contributor; (4) WVP/vertex-buffer collapse - ruled out for the `0x70CF20` path;
   (5) depth prepass / GPU particles - eliminated; (6) missing/foreign s0 - not observed;
   (7) `[CMP2]` shadow-composite state - not a geometry producer; (8) SunGlare / CClouds
   z-test-off - lower, test with `sunGlare=0`.

---

## 1. Log / capture mapping [V]

The dispatch named the 06:26 and 23:46 files, but the cited timestamps are in the adjacent
rotation. Check the `[SESSION]` line, not the filename:

| Log | Session window | Lines | Contains | Not in this log |
|---|---|---|---|---|
| `skygfx_dbg_2026-12-23_062625.log` | 06:14:07.337 .. 06:19:20.527 | 1,190,614 | `06:18:44.645` `CFXaWDcfPn` flush (`:1033143`); 528 `[FlushShieldReapply]` | `[SpriteQuad]` 0, `[CoronaFlush]` 0, `[SfStage0]` 0, `[CoronaWhite]` 0, `[HaloCap]` 0, `[PtLightCol]` 0, `[ConeReceipt]` 0, `[CoronaDraw]` 0 |
| `skygfx_dbg_2026-12-23_163638.log` | 06:26:25.469 .. 06:29:20.401 | 470,866 | 06:27-06:29 captures | **no 06:18 lines** |
| `skygfx_dbg_2026-12-23_234625.log` | 23:34:01.443 .. 23:41:00.054 | 11 MB class | earlier run; 88 `[CMP2]`, 72 `[NeoRender]` | **no 23:48-23:49 lines** |
| `skygfx_dbg.log` (live at write) | 23:46:25.495 .. 23:49:49.807 | 87,556 | 23:48:50-23:49:49 window; 26 `[SpriteQuad]`, 13 `[CoronaFlush]`, 176 `[FlushShieldReapply]`, 94 `[CMP2]` | `[CoronaWhite]` 0, `[HaloCap]` 0, `[PtLightCol]` 0, `[CoronaDraw]` 0, `[ConeReceipt]` 0, `[HaloDraw]` 0 |

`gta_sa_CFXaWDcfPn.jpg` overlay 06:18:44/45 is mapped to `062625.log` by
`docs/reports/dec-survey-class-map.md:47` and `docs/reports/blockgrid-bisect-runsheet.md:5`
**[M]**. The whiteout window `23:48:50.004-23:49:49.807` = lines 66,152-87,555 of
`skygfx_dbg.log` (same window as `docs/reports/whiteout-timeline.md`).

Deployed values at the 06:18 capture (INI backup mtime 06:12, read here): `coronaBlendShield=1`,
`depthPrepassEnable=0`, `gpuParticlesEnable=0`, `pointLightSpriteFix=1`, `rwFixesEnable=1`,
`spriteFlushShield=1`, `spriteStateShield=1`, `sunGlare=1` [V]. Live INI at 23:46 is the same
on those keys, plus `legacyFaithful=0` (`skygfx.ini:173`), `shadowContractEnable=0`
(`:229`), `cutsceneGlareFix=1` (`:88`) [V].

---

## 2. Evidence table

| # | Evidence | Log:line | Value | Reading |
|---|---|---|---|---|
| E1 | 06:18:44.645 `[FlushDraw]` | `062625.log:1033143` | `prim=3 nv=136 ni=204 batch=34 shield=1 win(corona=0 pl=0 body=0 flush=0) blend=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 atest=1 aref=1 s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) fvf=0x144 stride=28 diffA=[66..255] n=136` | Screen-space 34 quads; stage 0 discards texture (arg2 = diffuse); inherited device blend/depth off; producer windows all 0 |
| E2 | 06:18:44.645 `[FlushDraw3L]` | `062625.log:1033144` | `blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=0) zen(rw=1 drv=1 dev=0)` | Device-only split: caches already hold additive `ONE/ONE`, `zen=1`; raw device drifted |
| E3 | Same flush window | `062625.log:1033145` | `[SpriteWin] ev=open kind=flush depth=1` | Flush window opens at the hook; producer flags were 0 at entry, so the window-gated additive re-assert/entry depth contract cannot fire (`spriteFlushShield.cpp:661`, `spriteflush_camera.cpp:122-130`) |
| E4 | 30 ms later reapply | `062625.log:1033335-1033338` | `state=blend layer=dev 0->1; src 5->2; dst 6->2; zen 0->1` (FRAME 47694 vs 47652) | The device drift is real and the old binary repaired it from rw/drv consensus; `rwdrv consensus` is the old wording, current source logs `dev authority` for rw==drv (`spriteflush_consensus.cpp:108-150`) |
| E5 | `ZState` before flush | `062625.log:1032959` | `force why=FlushZ zen=1 zfunc=4 (was 0/8)` | Depth contract is applied at flush boundary; the 44.645 probe still reads pre-force `0/8` |
| E6 | 23:46 `[SpriteQuad] flush70CF20` | `skygfx_dbg.log:17048,21050,67658,68898,70668,71940,73470,74892,76798,78439` | count 2377..144180 per 5 s; **maxSize 960..2338 px half-extent**; `s0Bound=1 texSize=64x64 col=(109,36,31,255)` (or 139,117,97,30 at 49:25) | Giant cloud1 quads measured on the `0x70CF20` flush; full span up to ~4676 px; warm orange/brown; 64x64 radial texture |
| E7 | 23:48:59.434-438 tail flush | `skygfx_dbg.log:69753,69757-69761` | `FlushDraw` inherited `src=5 dst=6 blend=1 zen=1`; `[FlushShieldReapply]` `blend 0->1, src 5->2, dst 6->2, zen 0->1`; `[CoronaFlush] site=0x700BCD s0=07D596B8 tex=cloud1 64x64 fmt=0x6 quads=0 blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 cop=4 aop=4 tf=DFFFFFFF` | At this tail flush the repair lands before the draw; s0 is valid cloud1; state canonical additive |
| E8 | 23:49:29.171 tail flush | `skygfx_dbg.log:77852` (also `:78638, :83913, :84947`) | `[CoronaFlush] ... quads=0 ... blend=1 src=2 dst=2 ... zen=1 zf=4 cop=3 aop=3 tf=000F0F0D` (and `00100F0D`, `1D11100E`, `1C12110E`) | Stage-0 `SELECTARG2` drift returns independently with additive blend and valid cloud1; `[CMP2]` at `:77847` immediately before it also reads `cop=3` |
| E9 | 23:47:33 first whiteout | `skygfx_dbg.log:16369,17048` | `[WhiteFrame] out mean=0.978 clip=95.4% in mean=0.847 clip=63.0%`; next `[SpriteQuad]` count=39314 maxSize=1772 | Cutscene whiteout; giant sprites already in the same interval |
| E10 | 23:48:55 / 49:11 / 49:22 whiteout probes | `skygfx_dbg.log:68293,72294,75519` | `out mean/clip` 0.269/5.7%, 0.529/27.1%, 0.409/4.0%; `in mean/clip` 0.060/2.4%, 0.238/0.3%, 0.031/0.1%; `p5[... hfog=1 god=1]` | Global whiteout is post-scene; at 49:11 the scene input is not clipped, so giant sprites are a co-located contributor, not sufficient for the whole whiteout (`whiteout-timeline.md` owns pass ranking) |
| E11 | `[CMP2]` in window (28 lines) | `skygfx_dbg.log:66590,67999,68279,68979,69756,70488,...` | all: `blend=0 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0 cop=3 s0=00000000(null) vcol=17000000` | Read-only composite probe at `0x71167F` (`shadowContract.cpp:1668-1735`); legacy shadow composite state, `shadowContractEnable=0` install skipped; no draw size/quad count |
| E12 | `[PtLightWin]` / `[PtLightBody]` (28 each) | `skygfx_dbg.log:66707-66709,69783-69785,70501-70503` | `additive block applied at body entry: was blend=1 src=5 dst=6 ...` (or `2/2` at `:66707`); `enter pl=1 depth=1`; `exit pl=0 depth=0` | Point-light window is opened/closed every body; the body re-applies additive state; depth is 1 at entry |
| E13 | `[PtLightDiag]` | `skygfx_dbg.log:66667,70441,70972,72644,73752,77095` | `n=1..5 fog1=1..5 fog2=0 coneBranch=0/1 glowBranch=1..5`; `cutscene=1` at 48:50-52, `cutscene=0` from 49:01 | Point lights (fog puffs) are live and the 0x700817 cone branch is taken on some frames; no per-draw receipt in this binary |
| E14 | `[FlushShieldReapply]` (77 lines in window) | `skygfx_dbg.log:66384,67733-67736,68237,68960,69757-69760,70481-70482,...` | `state=src layer=dev 7->2; blend 0->1; src 5->2; dst 6->2; zen 0->1 why=rwdrv consensus` | Device drift is continuous throughout whiteout; repaired from caches at flush boundaries |
| E15 | `[CloudShield] ZFUNC guard` | `skygfx_dbg.log:66385,70087,71943,74847,78388,82449` | every 10 s: `captured dev zfunc=8 zen=0 → canonical` | CClouds::Render body enters with raw depth test off / compare ALWAYS; guard repairs after the body (`main_scene.cpp:1160-1190`) |
| E16 | `[SunGlare]` (4 lines) | `skygfx_dbg.log:68232,71600,73414,76692` | `cutscene=0 doglare=1 zen=0 zf=4` (48:55, 49:25) / `zf=8` (49:05, 49:15) | 10 s-throttled CVehicle::Render receipt (`main_lights.cpp:53-94`); depth test is off and compare is ALWAYS on two samples; no size receipt |
| E17 | `[SpriteWin]` frame-close leak | `skygfx_dbg.log:70442,73171,74239,84918,87391` | `ev=frame-close leak kinds=1 coronas=2 pointlights=0 clouds=0 flush=0 -> zeroed` | Corona window depth=2 survives to the frame boundary and is force-zeroed (8 events in the full log); state-leak issue adjacent, not geometry |
| E18 | `FlushDraw` samples in window (12) | `skygfx_dbg.log:67099,69753,72636,73746,74890,77093` | all `cop=4 ca1=2 ca2=0`, `blend=1 src=5 dst=6` (except inherited `src=7` at `:67100`), `fvf=0x142/0x144`; `win(...)=0` on all 12 | No 06:18-style `cop=3` flush was sampled in this window; the bad stage-0 tail is seen at `CoronaFlush` after 49:29 (E8) |
| E19 | `[BldBlack]` / `[NeoRender]` | `skygfx_dbg.log:68195,66330` | BldBlack `pipe=sphere why=unknown ... c4=(0.202,0.202,0.202)`; NeoRender `RenderReflectionScene enter ... spheremapIn=1` | Spheremap/building fallback logs, no sprite size/vertex count; not the giant-quad owner |
| E20 | Depth prepass / particles absent | `062625.log`; `skygfx_dbg.log` | `DepthPrepass`/`QuarterDepth`/`DepthSrc` = 0; `GPUParticles`/`WakeParticle` = 0 | Prepass and GPU particle paths are inactive in both runs |

---

## 3. Ranked mechanisms

### M1 - oversized CPointLights `cloud1` fog/glow sprite quads (rank 1)

**Mechanism.** CPointLights submits glow dots (`0x700B6B`) and fog cones (`0x700817`) into
the buffered sprite batch, flushed at `0x70CF20` (`0x700BCD` tail jump). The sprite sizes
`a4/a5` are computed from `CalcScreenCoors` (`screen/z`) through the fixed fog-disc
radius (9.0 / 3.0) and size table; **there is no upper cap** on w/h. As the view depth `z`
approaches the near plane one puff covers the viewport many times
(`src/render/coronaShield.cpp:661-684`; `src/core/main_lights.cpp:177-190`). The flush is a
pure quad batch (`prim=3`, `nv=4*quads`, `ni=6*quads`); a quad rasterises as two triangles,
so a ~4.7k px quad clipped at the viewport edge reads as a giant flat rectangle or
triangle.

**Evidence [V].** E6: `[SpriteQuad] tag=flush70CF20` measures half-extents 960-2338 px,
with `cloud1 64x64`, `col=(109,36,31,255)`, count 40k-144k per 5 s in the 23:47-23:49
interval. `[PtLightDiag]` (E13) shows `fog1=1..5` and `coneBranch`/`glowBranch` live. The
sprite flush receipt is bounded to one line per ~5 s and measures the largest quad in any
`0x70CF20` flush (`src/render/spriteFlushShield.cpp:216-240,272-348,357-396`), so the
producer is **inferred** from texture/colour and the point-light diagnostics, not tagged
per producer. `062625.log` has 0 `[SpriteQuad]`, so the 06:18 batch's max size is **[U]**.

**Current-tree mitigation (not in the logs).** The working tree adds
`coronaClampSpriteSize()` (`coronaShield.cpp:718-744`): magnitude bound each axis to one
viewport, NaN/inf safe, "can never shrink a sprite that already fits on screen". It is
applied at the glow entry (`coronaShield.cpp:844-872`) and the cone entry
(`coronaShield.cpp:939-954`), with `[HaloCap]` and `[CoronaWhite]` receipts (`:736`,
`:818`). Both tags have **0 lines** in the 23:46 and 06:18 logs, so that clamp was not
active in either logged binary. That is why adding it is a code change whose receipt has
not yet been observed.

### M2 - stage-0 `SELECTARG2(DIFFUSE)` discards the radial texture (rank 2)

**Mechanism.** With `s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0)`, `D3DTOP_SELECTARG2` with
`COLORARG2=D3DTA_DIFFUSE` outputs the vertex diffuse colour and never samples `cloud1`
(`d3d9types.h` enum values; prior enum check in `corona-square-analysis.md:43-48`). Every
quad becomes a solid flat-colour rectangle/triangle rather than a radial falloff. If the
device also has `ALPHABLENDENABLE=0` / `ZENABLE=0`, the colour overwrites opaque and is
not occluded; if the reapply has already run, the flat colour is still added at full
strength. This is what turns a large or ordinary cloud1 quad into a flat yellow/orange/
blue block instead of a soft blob.

**06:18 evidence [V].** E1/E2/E5: the inherited state at `06:18:44.645` has `cop=3
ca2=0`, `blend=0`, `zen=0 zf=8`, with rw/drv already additive `1/2/2/1`. E3: producer
windows are all 0, so the window-gated repairs do not run (`coronaDrawRawShield` returns
false without a producer window, `corona_draw.cpp:200-201`; the flush-entry depth contract
returns without a window, `spriteflush_camera.cpp:122-130`; the additive re-assert is
`if(shield)` + window-gated, `spriteFlushShield.cpp:661`). The old binary's
`[FlushShieldReapply]` at 44.675 repairs blend/src/dst/zen from rw/drv (E4), but there is
**no stage-0 consensus receipt** in that binary (`[SfStage0]` 0 lines; current code adds it at
`spriteflush_consensus.cpp:261-330`). So the flat-texture axis remains live at 06:18 even
if the blend/depth legs were repaired before the draw.

**Recurrence [V].** E8: at `23:49:29.171`, `23:49:31.173`, `23:49:43.249`,
`23:49:45.266` the point-light tail `[CoronaFlush]` reads `cop=3 aop=3` with additive
blend and valid `cloud1`; it reads `cop=4` at `23:49:33-41` and `23:49:47-49`. Stage-0
drift therefore recurs independently of blend and size.

**Current-tree repair.** `coronaForceStage0SpriteChain()` (`corona_draw.cpp:126-180`) runs
per draw only inside the shield, gated by `spriteStateShield` (`corona_draw.cpp:303-320`);
`spriteFlushConsensusStage0()` (`spriteflush_consensus.cpp:261-330`) repairs the device
stage-0 chain at the flush **only when a texture is actually bound** and its combine
ignores it (`:303-315`), under the same `spriteStateShield` gate (`:266`). The `[SfStage0]
why=bound-texture-ignored` line (`:325`) is the direct next-run receipt.

### M3 - additive over-brightening / premultiply mismatch on huge puffs (rank 3)

**Mechanism.** The point-light tail flush is authored additive `ONE/ONE` (E7/E8:
`blend=1 src=2 dst=2`). `cloud1` has a black RGB surround and a hot core. `cloud1` quads
hundreds/thousands of pixels wide, accumulated by many puffs and many lights, add a large
amount of orange/yellow energy over the frame. The working tree adds two clamps that the
logs do not show: the glow wrapper clamps `f` to 0..255 and premultiplies by intensity only
when the live pair is additive ONE/ONE (`main_lights.cpp:296-385`, `[PtLightWhite]`
`:165`), and the cone repair premultiplies likewise (`coronaShield.cpp:983-1006`). Neither
`[PtLightCol]` (`main_lights.cpp:413`) nor `[PtLightWhite]` appears in the logs (0 lines).

**Evidence [V]/[M].** E6/E7/E8/E10/E13. Whiteout probes at 23:48:55, 23:49:11 and 23:49:22
coincide with the huge-quad interval, and the first cutscene whiteout at 23:47:33 has
`in mean=0.847 clip=63%` while the next SpriteQuad interval shows maxSize 1772 px. But the
23:49:11 whiteout has `in mean=0.238 clip=0.3%` - the scene input is not clipped there, so
the huge sprites are not sufficient for the global whiteout. Treat M3 as the **specks /
cones / orange wash** contributor; the global whiteout pass ranking remains
`whiteout-timeline.md` (GodRays > HeightFog > Bloom). Also `[SpriteQuad]` count is
aggregated over 5 s and at most 512 quads per flush (`spriteFlushShield.cpp:272-348`), so
it is a lower bound on quad volume.

### M4 - WVP / vertex-buffer collapse (ruled out for the sprite flush) [V]

The 06:18 batch is `fvf=0x144` (`XYZRHW`, screen-space positions), stride 28, 136 verts /
204 indices = 34 quads exactly (`062625.log:1033143`). `0x70CF20` receives already
transformed `RwIm2DVertex` positions in pixels (`spriteFlushShield.cpp:216-240`); no WVP
is bound for this flush, and `[FlushDraw]` shows no NaN/short-index symptom. The giant
extent is a size/coordinate output of the sprite builder (CalcScreenCoors at small z), not
a collapsed world transform. A vertex/index bug would be expected to produce degenerate or
mispaired quads, not a stable `cloud1 64x64` warm-coloured 1500-2338 px quad with a
smoothly changing size across 100 s (E6). Low/eliminated for this path.

### M5 - depth-prepass index range / leftover geometry (eliminated) [V]

`depthPrepassEnable=0` in the 06:12 backup and current INI (line 91);
`QuarterDepth_Begin()` returns immediately when the key is off (`depthPrepass.cpp:436-441`),
and the only call site is the PBR building callback (`buildingPipe.cpp:4065`). The prepass
renders to its own quarter-res RT, not the backbuffer (`depthPrepass.cpp:228-243,540-570`).
Zero `DepthPrepass`/`QuarterDepth`/`DepthSrc` lines in `062625.log`; SSAO depth alias
explicitly unavailable (`RefreshSSAODepthAlias ... no INTZ alias`). The requested A/B
`depthPrepassEnable=0` is already the deployed value and cannot change the output.

### M6 - GPU particle quad path (eliminated) [V]

`gpuParticlesEnable=0` in both INIs (live `:135`; backup `:133`), read at
`main_config.cpp:2234-2235`; the module is inert unless the key is on
(`particles_gpu.cpp:106-112,198-201`). Zero `GPUParticles`/`GpuPart`/`WakeParticle` tags in
both logs. Not the creator of the giant triangles in these runs.

### M7 - missing / foreign s0 or corona texture alpha (not causal here) [V]

`[SpriteQuad]` shows `s0Bound=1 texSize=64x64` throughout (E6); `[CoronaFlush]` shows
`s0=07D596B8 tex=cloud1 64x64 d=32 f=6 fmt=0x6` (E7/E8). There are zero `s0=NULL tag=`
lines in `skygfx_dbg.log`. The `[CMP2] ... s0=00000000(null) cop=3` line is the shadow
mask composite probe (`shadowContract.cpp:819-826,1358-1362,1668-1735`), a different draw
path; it is not a sprite flush missing its texture. A wrong/missing radial texture would
produce the flat-square colour symptom only through M2; it does not explain giant size.

### M8 - `[CMP2]` shadow-composite drift, SunGlare / CClouds depth drift (secondary) [V]

- **`[CMP2]`**: 28 lines in the whiteout window, all `blend=0 src=1 dst=2 zen=1 zw=0 zf=4
  stencil=1 sinfunc=8 sref=0 cop=3 s0=NULL vcol=17000000` (E11; vcol drifts 17→14).
  `shadowContractEnable=0` (`skygfx.ini:229`) so only the read-only probe is installed
  (`shadowContract.cpp:1739-1755,2446`). It reports the legacy shadow-container state at
  the `CSprite2d::DrawRect` mask composite; there is no quad count/exent there and no
  path from this call to the sprite flush. It is evidence of broad device-state drift,
  not of giant geometry.
- **`[SunGlare]`**: four 10 s samples, `zen=0`, `zf=8` at 23:49:05/15 (E16). This is
  `CVehicle::Render`'s depth state at the `CVehicle::DoSunGlare` call; `doglare=1` and
  `cutscene=0`. Possible unoccluded sun-glare sprite source; no size receipt; test with
  `sunGlare=0`.
- **`[CloudShield]`**: every 10 s the CClouds body is entered with raw `zfunc=8 zen=0` and
  restored to canonical after the body (E15; `main_scene.cpp:1160-1190`). CClouds draws
  the sun corona/flare sprites; depth-off at that entry can make those glows paint over
  geometry, but no size receipt ties it to the giant quads. Lower priority than M1/M2.

---

## 4. A/B levers and decision table

### 4.1 Deployed values and what each lever owns

| Lever (live INI line) | Deployed | Gates / effect in current tree | Expected receipt change |
|---|---|---|---|
| `depthPrepassEnable` (`:91`) | **0** | Early-out `depthPrepass.cpp:436-441`; only call `buildingPipe.cpp:4065` | None - already off; no-op. Do not spend a run on it |
| `gpuParticlesEnable` (`:135`) | **0** | Inert module (`particles_gpu.cpp:106-112,198-201`) | None - already off; no-op |
| `spriteFlushShield` (`:237`) | 1 | Disables flush capture/replay and `spriteFlushAdditiveReassert` (`spriteFlushShield.cpp:524-525,655-668`); **does not** disable `spriteFlushReapplyConsensus` or `spriteFlushEntryDepthContract` (called outside the shield at `:641-647`) | `[SpriteWin] ev=open kind=flush` disappears; `[FlushShieldReapply]`/`[FlushDraw]` remain; if triangles change only here, capture/replay is injecting them |
| `spriteStateShield` (`:238`) | 1 | Disables per-draw stage-0 force (`corona_draw.cpp:303-320`) and stage-0 consensus (`spriteflush_consensus.cpp:266`) | `[SfStage0]` disappears; expect flatter/more class-E colour if M2 was being repaired; if giant shapes disappear, the repair itself is injecting the stage-0 state |
| `coronaBlendShield` (`:86`) | 1 | Disables blend/ZWRITE/depth force and point-light body snapshot/pin (`corona_draw.cpp:255-266,324`; `coronaShield.cpp:356`); does **not** gate `coronaClampSpriteSize` | `[PtLightBody] additive block applied` disappears; expect more blend/depth drift (black cones/flat squares), not smaller quads |
| `pointLightSpriteFix` (`:206`) | 1 | Gates the `0x700B6B` wrapper (`main.cpp:725-729`); `CoronaWindow_InstallHooks` then sees a non-wrapper target and skips the haloentry extension (`coronaShield.cpp:1280-1293`), removing the glow-site clamp/premultiply; the `0x700817` cone entry remains installed (`:1307-1315`) | `[hooksite] pointLightSpriteFix=0` and `[sprite_install] ... MISMATCH`; `[SpriteQuad] tag=ptlight`, `[CoronaWhite]`/`[HaloCap]` for the glow site disappear; cone receipts stay |
| `sunGlare` (`:263`) | 1 | Skips `CVehicle::DoSunGlare` (`main_lights.cpp:66-94`) | `[SunGlare]` disappears; if orange/yellow glare specks vanish, glare is a contributor |
| `legacyFaithful` (`:173`) | 0 | Broad vanilla path; skips shields/clamps/premultiply (`spriteFlushShield.cpp:55-59`, `main_lights.cpp:276-281`) | Escape hatch, not a single-lever bisect |

### 4.2 Run order (one lever per session, fresh log, same corner/time, hold >15 s so the
5 s `[SpriteQuad]` and whiteout probes emit)

1. **R0 baseline** on the current tree (binary with `[SpriteQuad]`, `[CoronaWhite]`,
   `[SfStage0]`, `[PtLightCol]`); reproduce the `CFXaWDcfPn` corner and, separately, the
   23:48-49 cutscene/window if possible. Copy the log before restarting.
2. **R1 `spriteStateShield=0`** - separates M2 (stage-0) from M1 (size).
3. **R2 `pointLightSpriteFix=0`** - separates the glow wrapper/clamp from the cone site.
4. **R3 `coronaBlendShield=0`** - separates additive/state repair from size.
5. **R4 `sunGlare=0`** - only if `[SunGlare]` / `[CloudShield]` correlates with the orange
   specks; does not touch point-light quads.
6. `depthPrepassEnable=0` and `gpuParticlesEnable=0` are **already at their off value**;
   no run needed (confirm the install/receipt absence instead).

### 4.3 Decision table (next-run observation → mechanism → action)

| Next-run receipt / observation | Mechanism confirmed / excluded | Action |
|---|---|---|
| `[SpriteQuad] tag=ptlight maxSize` > 960 px (one viewport half) or `[CoronaWhite] site=glow/cone clamped=1 huge=1 sz=(raw)->(capped)` | **M1 oversized point-light sprite** | Keep the viewport cap; read `[PtLightDiag] coneBranch/glowBranch` to split cone 0x700817 vs glow 0x700B6B; verify `[HaloCap]` per site |
| `[SpriteQuad] tag=flush70CF20 maxSize` ~1500-2338 px with `texSize=64x64 col≈(109,36,31,255)` in the new binary, and `tag=ptlight` also huge | **M1 confirmed on the larger quad** | No new code; M1 is the size origin; record `[CoronaWhite]` clamp cap |
| `[CoronaWhite]`/`[HaloCap]` absent while `[SpriteQuad]` maxSize is huge | Clamp not present/installed in that binary (old build) or not reached | Check install lines (`[sprite_install]`, `[cone_install]`) and build stamp before attributing gameplay; old 23:46/06:18 binaries predate the clamp receipts |
| `[SfStage0] why=bound-texture-ignored ... cop=3 ... s0=...` or `[FlushDraw] ... s0(cop=3 ca2=0)` at the capture frame | **M2 stage-0 flat colour** | `spriteStateShield` A/B (R1); if it worsens when off, stage-0 repair is treating the symptom; fix the writer that leaves `SELECTARG2(DIFFUSE)` (unlit world callbacks, `defaultFuncs.cpp` / `main_scene.cpp` paths named in `corona-square-analysis.md:220-235`) |
| `[FlushDraw3L]` shows `dev` split while `rw/drv` agree, and `[FlushShieldReapply]` immediately follows; current source may log `dev authority` / `devrw consensus` instead of old `rwdrv consensus` | State drift is real, but probe is **pre-repair** | Do not treat the probe tuple as the draw state; use `[CoronaFlush]`/`[CoronaDraw]` after repair or a read-back receipt for the rasterised batch |
| `[CoronaFlush] ... cop=3 aop=3` with `blend=1 src=2 dst=2` and `tex=cloud1 64x64` | **M2 recurrence with additive blend** (E8 pattern) | Same stage-0 owner; `spriteStateShield=0` A/B; `[SfStage0]` is the proof line |
| `[PtLightCol]` shows white/high RGB or `fRaw>255` / `[PtLightWhite]` fires; `[CoronaDraw]` / `[ConeReceipt]` sizes huge | **M1 + M3 colour/intensity contributor** | Verify premultiply/f-clamp in the running binary; `pointLightSpriteFix=0` to see if glow wrapper clamp/premul is active |
| `[ConeReceipt]`/`[CoronaDraw]` sizes normal but `[FlushDraw]` `cop=3` and screenshot flat | **M2 alone**, not M1 | Stage-0 fix, not size clamp |
| `[FlushDraw]`/`[SpriteQuad]` remain canonical and the frame is white only in `[WhiteFrame]` with `p5[hfog=1 god=1]` and no giant quads | **Not M1/M2**; global whiteout is post-FX pass chain | Use `whiteout-timeline.md` ranking (GodRays > HeightFog > Bloom); do not chase sprites for the whole whiteout |
| Only `[CMP2] ... cop=3 s0=null` appears; no `[SpriteQuad]`/`[CoronaFlush]` size anomaly | **M8 shadow composite drift, not geometry** | Leave for shadow-contract lane; do not connect to giant triangles |
| `[SunGlare] ... zen=0 zf=8` and `[CloudShield] captured dev zfunc=8 zen=0` correlate with orange/yellow glow specks; with `sunGlare=0` specks vanish | Sun glare / cloud-pass depth-off contributor (not giant-quad size) | `sunGlare=0` A/B; otherwise depth-state owner (CClouds/CloudShield) |
| Zero `DepthPrepass`/`QuarterDepth`/`GPUPart` tags | **M5/M6 eliminated** | Confirm `depthPrepassEnable=0`, `gpuParticlesEnable=0`; no code change |

---

## 5. Receipts that exist now vs what the next build will print

- **Exists in `skygfx_dbg.log` (23:46 build):** `[SpriteQuad] tag=flush70CF20` (maxSize,
  count, s0Bound, texSize, col), `[CoronaFlush]` (s0/tex/size/fmt/quads/blend/state),
  `[FlushDraw]`/`[FlushDraw3L]`, `[FlushShieldReapply]`, `[PtLightBody]`/`[PtLightWin]`,
  `[PtLightDiag]`, `[CMP2]`, `[CloudShield]`, `[SunGlare]`, `[SpriteWin]` [V].
- **Absent in both logs (present in current tree):** `[SpriteQuad] tag=ptlight`
  (`main_lights.cpp:243-266`), `[CoronaWhite]`/`[HaloCap]` (`coronaShield.cpp:736,818`),
  `[SfStage0]` (`spriteflush_consensus.cpp:288,325`; also replay at
  `spriteflush_state.cpp:516`), `[PtLightCol]`/`[PtLightWhite]`
  (`main_lights.cpp:165,413`), `[CoronaDraw]`/`[ConeReceipt]`/`[HaloDraw]`
  (`corona_draw.cpp:600,856`; `coronaShield.cpp:646`), `[SfFlushAdd]` (only at 23:47:36 in
  the 23:46 log; 0 in the whiteout window) [V].
- **Note on the consensus policy:** the logged binary repaired `layer=dev` from
  `rwdrv consensus`; current `spriteflush_consensus.cpp:108-150` heals the cache legs to
  the **device** when rw==drv and logs `dev authority`. A next-run receipt that reads
  `dev authority` is not a missing repair - it is the new policy. Expect `[SfConsensus]
  leak ... free` for an incomplete read.

---

## 6. Fix candidates (proposal only - no source/INI changed by this lane)

1. **M1:** keep the viewport magnitude cap on both point-light draw sites (already in
   the current tree at `coronaShield.cpp:718-744,869,952`); verify it with `[CoronaWhite]`
   `clamped=1` and `[HaloCap] was/now`. This is the only mechanism with a measured
   2000+ px quad receipt.
2. **M2:** keep the stage-0 bound-texture-ignored consensus at the flush
   (`spriteflush_consensus.cpp:261-330`) and the per-draw stage-0 chain
   (`corona_draw.cpp:126-180`); verify with `[SfStage0]`. If a non-sprite unlit pass leaves
   `SELECTARG2(DIFFUSE)` at the device, the repair belongs at the flush (outside producer
   windows too), not only inside the shield.
3. **M3:** verify the glow/cone premultiply and `f` clamp in the running binary
   (`main_lights.cpp:296-385`, `coronaShield.cpp:983-1006`); `[PtLightCol]`/`[PtLightWhite]`
   must fire before blaming additive accumulation.
4. **Do not** pursue depth prepass, GPU particles, WVP collapse, or `[CMP2]` for this
   screenshot class; the first two are off in the capture-time INI, the third is
   contradicted by `FVF=0x144`/screen-space vertices, and the fourth is a read-only shadow
   composite probe.

---

Fix type: docs | Duration: 01:02-01:11 UTC | Files: docs/reports/giant-triangle-origin.md
