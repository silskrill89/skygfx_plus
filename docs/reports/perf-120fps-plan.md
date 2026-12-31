# Perf plan — target 120 fps (frame budget 8.33 ms)

**Run analysed:** `skygfx build DrawSMAA-hoist d0886dd+1`, pid **18576**, session 21:08:50.489 → 21:19:26.381 UTC. The live log rotated at 21:19:31 to a new boot (pid 19404, pre-gameplay at snapshot time); the complete pid-18576 session is archived as **`E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_211931.log`** (16,777,753 B / 154,906 lines, 16 MB log cap hit at 21:19:26). Evidence below is from that archive unless noted. Read-only analysis; no source/shader/INI edits, no build, no game restart.

**Hardware / runtime:** NVIDIA GTX 1070 8 GB, Ryzen 7 2700X, 1920×1080 display at **100 Hz**; the game runs through **DXVK v3.0.2** (Vulkan, D3D9 translation, `d3d9.floatEmulation=Strict`, `extraFrontbuffer=True`), per `E:\games\gtasa_skygfx_plus\gta_sa_d3d9.log` + `dxvk.conf`. `skygfx.ini`: preset 14 Maximum (Default), PBR / Modern / MODERN, `radiosity=Shader`, `radiosityRenderPasses=4`, `radiosityAO=1`, `ssaoEnable=1`, `ssaoTemporalEnable=0`, `ssaoBlurPasses=2`, `smaaEnable=1`, `bloomQuality=2`, `godRaysEnable=1`, `heightFogEnable=1`, `depthPrepassEnable=0`, `motionBlurEnable=1` (skipped sub-pixel), `envMapSize=256`, `profilerEnable=0`, `postfxDumpDebug=0`.

**Important target caveat:** 120 fps = **8.33 ms/frame**; at the current ~55–61 fps smooth frame is **16.4–18.3 ms**, and in the heavy city/water scene ~12–20 fps is **50–83 ms**. The fixed PostFX chain alone is estimated **~9–13 ms**, already above the 120 fps budget. Config switches alone cannot reach 120; the plan below therefore separates quick config tradeoffs from look-preserving source work.

---

## 1. Current frame budget — what the run actually says

### 1.1 Frame rate / cadence (from `[PostFX-REPORT] frame=` deltas)

- 475 reports, frame 1 → 17513 over **578.8 s** gameplay window (21:09:26.5–21:19:05.3). Raw overall average **30.3 fps** (includes five multi-second focus/screenshot pauses).
- Active gameplay intervals (excluding pauses ≥5 s): **weighted 36.5 fps**, median 30.9 fps, min 11.7 fps, max 74.3 fps (excl. four 200+ fps startup/load intervals).
- Distribution of 1 s intervals: 10–20 fps **17.7%**, 20–30 **30.1%**, 30–40 **23.0%**, 40–50 **13.4%**, 50–60 **9.0%**, 60–80 **6.0%**. Smooth segments touch **55–61 fps**, peak **74 fps**; the prompt's ~45–50 fps average reflects the earlier part of the run; the completed archive is slower because of the heavy city/water segment.
- Windows:
  - `21:09:26–21:10:00` (cutscene/load/first world): weighted 70.3 fps (highly variable).
  - `21:10:37–21:12:35` (smooth driving): weighted **38.8** fps, median 37.5; sub-segments 54–61 fps.
  - `21:12:35–21:15:35` (heavy city/water/sun): weighted **25.3** fps, median 20.8, range 11.7–74.3.
  - `21:17:35–21:19:05` (late): weighted **43.3** fps, median 43.9, max 71.9.
- Pauses / hitches ≥5 s (no gameplay logs during these; likely focus loss / screenshot/alt-tab; `[HANG] suppressed reason=focus eip=ntdll+0x7352C` at 21:10:14 is the one explicit marker): **39.00 s** (21:09:58.6→21:10:37.6), **22.21 s** (21:13:17.2→21:13:39.4), **17.25 s** (21:14:09.2→21:14:26.5), **9.85 s**, **12.52 s**. These are not gameplay stalls, but they must be excluded from FPS comparisons. There are no other ≥0.5 s gameplay gaps apart from MemPress/SysDump keepalive fill.
- **Exit/device-reset churn (new hitch finding):** 21:19:14.733–21:19:26.381, **8,850 exit `IDirect3DDevice9::Reset` attempts** (8,852 `[RESET] enter` incl. 2 load resets; ~760/s, 1,009/s peak) all returning `0x8876086C` (`D3DERR_INVALIDCALL`), each running the full release path (`ReleaseDefaultPoolResources`, `ReleaseSMAAStaticResources`, `DepthSrc`, `EnvMap`, ~15 lines each). Busiest second **15,136 lines / 1.46 MB**; session hit the 16 MB log cap and lost the remaining tail. This is a shutdown/device-transition stall + telemetry kill, not steady gameplay; fix in Phase 1 (`postfx_reset.cpp:101-197,358-366`).

### 1.2 Log volume / top producers (clean gameplay window 21:09:26–21:19:05)

- **21,186 lines / 3.87 MB / 579.5 s = 36.6 lines/s, 6.68 KB/s** (steady 36–42 L/s; startup second 75 L/s).
- Top lines: `FlushShieldReapply` 1,126; `ShadowState` 1,028; `PostFX` 937; `VehiclePBR` 886; `ZState` 601; `PipeLights` 484; `InteriorSun` 479; `SunBasis` 478; `PostFX-REPORT` 475; `TACveh` 458; `VehSun` 428; `SkyRT` 410; `MirrorPass` 369; `FX` 315; `SfFlushAddSum` 297; `EnvMap` 287; `SMAA-DIAG` 271; `SysDump` 270; `CMP2` / `CMP2-POST` 257 each.
- Top bytes: `ShadowState` 263 KB; `CMP2-POST` 169 KB; `CMP2` 168 KB; `SysDump` 133 KB; `PostFX-REPORT` 130 KB; `PostFX` 117 KB; `SunBasis` 113 KB; `FlushShieldReapply` 107 KB; `VehiclePBR` 93 KB; `Tree` 90 KB; `SkyRT` 90 KB; `TreeRoll`/`BldPbrTexRoll`/`BldEntity` ~74 KB each.
- Busiest gameplay seconds: **21:09:31** 657 lines / 100 KB (`VehiclePBR` 112, `BldPbrTex` 82, `TacClass` 58, `BldSplat` 48, `TexDbMiss` 24); **21:09:26** 433 lines / 93 KB (`BldBlack` 42, `makePS` 28, `CutsceneObj` 20, `CMP2`/`CMP2-POST` 17 each); **21:09:07** 353 lines (`texdb` 295); **21:08:53** 193 lines (`makePS` 125, `makeVS` 18).
- Steady logging is write-through (`diagnostics.cpp:209-263,556-598`): a lock + `WriteFile` per line. At 36.6 L/s it is a minor average cost, but the startup/transition bursts (and Reset churn) are synchronous render-thread hitches.

### 1.3 Receipts / per-frame work inventory

| Subsystem | Evidence in archive | Per-frame implication |
|---|---|---|
| **Radiosity** | `[RadOut] path=PS int=35 lim=120 fpass=2 rpass=4 iter=4 wsum=1.875 addMax=0.137 work=2048x2048 fb=2048x2048 clamp=0` (52 receipts, every frame when outdoor); `[RadAOC] ... aoRas=1920x1080 drawRas=1920x1080 workRas=2048x2048 ...` | 4 iterations × (2 × 2048² 5-tap blur + 2 × 2048² full-frame `RadiosityFlushToFrontBuffer` + 1 × 1920×1080 composite) = **8 blurs at 4.19 MP, 8 full 2048² blits, 4 full-res composites, 8 camera End/Begin swaps** + final UFB |
| **SMAA** | `[SMAA-DIAG] Pass0..Pass3 Temporal`; `searchSteps=16`; `[SMAA-DIAG] Pass3 skipped: paused/menu` at 21:14:25.685 after Pass0–2 still ran; `[SMAAHist]` | 4 full-res passes (~13-tap EdgeMotionDepth, HIGH 16-step BlendWeight, 4-tap BlendNeighbor, 19-tex Temporal) + **scene copy + history-save copy**; paused/menu still runs spatial passes/copies |
| **Frontbuffer** | `[PostFX] UpdateFrontBuffer: 8 copies, 5 coalesced (last window)` | **8 × 1920×1080→2048×2048 full-frame blits + camera flips** per frame; plus Radiosity's 8 separate flushes |
| **Bloom** | `[FX] Bloom enable: mips=4 threshold=1.25 intensity=0.42` | extract 960×540 + 3 down + 3 up + composite 1080p = **8 `FxPassToRT`/`FxFramePass` draws**, each with ~40–60 D3D state Get/Set calls |
| **SSAO** | `DrawSSAO_Overhaul ENTER/completed`; quarter-res 480×270; `ssaoTemporalEnable=0`, `ssaoBlurPasses=2` | 16-tap quarter SSAO + 4 × 9-tap quarter blur passes + full-res white Clear + full-res upsample + full-res multiply composite; shader still executes history/prev-depth fetches with `c0.w=0` |
| **Temporal / depth copies** | `[SMAAHist] pass3 vel=... prevDepth=...`; `MBOut drew=0 reason=subpixel_bound` | Velocity full-res (2-tap) + `CopyDepthToPrev` full-res R32F are live; **MotionBlur already skips cleanly** (all 52 `MBOut` drew=0 `subpixel_bound`) |
| **Other full-res PostFX** | `IVGrade RUN`, `DrawHeightFog`, `DrawGodRays` (6 draws / 17 receipts, mostly offscreen skip), `FX` CA/Grain, `TonemapLUT` | CF grade + TonemapLUT (`pow`), CA 3-tap, Grain hash, IVGrade + private copy + UFB, HeightFog 1-tap+`expf`, GodRays 20 taps when sun on screen |
| **Env 2D + cube** | `[NeoRender] RenderReflectionScene enter`; `[EnvCube] capture frame=... faces=1/6 ... size=128`; 239 `[EnvMap] sphere.luma` lines, median 2.021 s apart | **2D env world render every frame** (`ENVMAP_UPDATE_INTERVAL=2` renderFrame ticks; renderFrame advances ~600–1000/s vs 20–60 display fps) + **second `CRenderer__ConstructRenderList()`** + 3 world render lists; cube is already fixed to 128² / 1 face per 120 ms; luma probe = 256² `GetRenderTargetData` ~0.4/s |
| **Quarter depth prepass** | `[DepthPrepass] quarter-res depth 480x270 ... fmt=114`; `heightFogEnable=1` in INI, `depthPrepassEnable=0` | **Per PBR building mesh and per opaque/rubber vehicle mesh**: `QuarterDepth_Begin/End` saves RT/DS/VP + 10 render states + 3 PS constants, sets RT/DS/VP + 10 states, draws the mesh a second time, restores ~13 states + 3 constants |
| **World/mesh CPU** | `[TACvehSum] draws=...` (~250–360k per 5 s window); `[PBRConst] BldPBR ... calls=...` (26–95k per 5 s); `[BldDedup] bind_skips=... const_skips=...` (70–195k / 475k–1.37M per 5 s); `[VehPerf] ... vs/ps/tex/pbr skips` | Dense scene ≈ **1,000–3,000 vehicle texture-alpha calls/frame** and **140–900 building atomic callbacks/frame**; both world passes double this. Vehicle PBR path does 3 × 5 `GetSamplerState` + 6 `SetSamplerState` s6 + 3 texture dedupes + view-transform read **per mesh**; building PBR path does per-mesh `GetSamplerState` guards on s0/s1/s3 + `GetTexture`/`GetLevelCount` + receipt helpers |
| **Sprites / state sync** | `[SpriteQuad] tag=flush70CF20` 8–34k quads / 200–600 flushes per 5 s, maxSize up to 2,175 px; `flush701FE9` corona up to 36k quads / 202 flushes per 5 s; `FlushShieldReapply` 1,126; `SfFlushAddSum` 297; `LegacySync` run counter ~84/s; `CMP2`/`CMP2-POST` 257 each | ~4–5 sprite flush Capture/Replay brackets per frame (`spriteflush_state`: ~48 stage-state GetTextureStageState + 12 dev GetRenderState + 12 Rw reads; replay writes up to 8×6 TSS); ~84 LegacySync reconciles/s; composite probe guard runs per stencil composite |
| **Readbacks / logging** | `WfStage` 17 lines (16-line budget spent by 21:09:43); `postfxDumpDebug=0`; `EnvProbeCaptureLuma` 239 lines (~0.4/s); `LogVol` 36.6 L/s | Entry + tonemap-input + exit **1920×1080 `GetRenderTargetData` + SYSTEMMEM create/free every 30th in-world frame** (2 of 3 are debug-only); EnvMap luma 256² readback every 2 s |
| **Forward+** | `[FpCollect] lights=0 cap=256 ... raw=0` in most receipts (only early scene had 4 lights) | Cluster shader early-outs when `clusterParams.w<1`; not a top GPU cost. Per-atomic `ForwardPlus_SetConstants()` still does 4 `SetSamplerState` + `SetTexture` s5 |
| **Clouds / water** | cloud quads per frame 36 smooth → ~175 heavy, max 2,175 px; `WaterDraw ... tier=3 v=2044 i=3066` in heavy segment | Large-alpha cloud overdraw + water Ultra shader (`waterQuality=3`, parallax/caustics/SSS) are variable GPU costs in the heavy segment |

### 1.4 Estimated frame budget (no GPU timers in log; profiler off)

`profilerEnable=0` and all 52 `PERF [` lines are absent (`PERF` is suppressed when disabled, `diagnostics.cpp:606-622`). Estimates below are code-derived counts + DXVK/GTX-1070 1080p cost scale, calibrated so smooth frame ≈17–18 ms and heavy frame ≈50–70 ms. Marked **est.**; replace with measured values in the validation diagnostic run (§5).

| Bucket | Smooth (≈17–18 ms) | Heavy (≈50–70 ms) | Basis |
|---|---:|---:|---|
| Radiosity 4×2048² | 2.5–4.5 ms | 2.5–4.5 ms | fixed 168M tap fetches + 8 blits + 8 camera swaps + 4 composites |
| SMAA 4 passes + 2 copies | 1.5–3.0 ms | 1.5–3.0 ms | 4 full-res passes incl. 16-step search + 19-tex temporal + 2 full copies |
| UFB 8 copies + camera flips | 0.8–1.8 ms | 0.8–1.8 ms | 8 full padded blits, 6 coalesced calls, 1080p→2048² |
| Bloom + SSAO + grade/tonemap/IV/CA/grain/fog/GodRays/velocity/copy-depth | 2.5–4.5 ms | 2.5–4.5 ms | ~12 full-res passes + 8 low-res FX passes; GodRays 20-tap only when sun on-screen |
| Debug readbacks (WfStage 3/due frame + luma) | 0.2–0.8 ms avg + hitch | 0.2–0.8 ms + hitch | 3 × 8.3 MB GPU→CPU sync per 30 in-world frames; 256² every 2 s |
| **Fixed PostFX subtotal** | **~7.5–14.5 ms** | **~7.5–14.5 ms** | already ≥ 8.33 ms at mid/upper range |
| 2D env world render + second render list | 1.8–4.0 ms | 6–15 ms | full extra world render (roads/everything-bar-roads/fading entities) + list build; doubles building/vehicle callbacks |
| Quarter depth prepass per building/vehicle mesh | 2–5 ms | 8–22 ms | ~40+ D3D calls + second draw per mesh; 200–2,800 prepass brackets/frame |
| Per-mesh sampler/state queries + classification/receipt overhead | 1.5–4 ms | 6–18 ms | 15 `GetSamplerState` + 6 `SetSamplerState` per vehicle PBR mesh; 18 `GetSamplerState` per building mesh + per-mesh receipts |
| Sprite flush / LegacySync / CMP2 | 0.4–1.2 ms | 0.6–1.8 ms | ~4–5 Capture/Replay per frame; ~84 reconciles/s; composite probes |
| Logging / misc CPU | 0.1–0.4 ms (bursts 1–5 ms) | 0.1–0.4 ms (bursts) | 36.6 L/s write-through, 657 L/s bursts |
| Clouds / water / terrain GPU | 1–3 ms | 4–10 ms | cloud overdraw 36→175 quads/frame; water Ultra; terrain detile taps |

These buckets overlap (env doubles per-mesh work; depth prepass and sampler queries share the mesh loop), so savings are not purely additive at the top of each range.

---

## 2. Top costs blocking 120 fps (ranked by expected look-preserving saving)

Anchors are current working-tree lines.

| # | Cost | File:line anchors | Evidence / per-frame count | Est. cost | Blocks 120 because |
|---:|---|---|---|---|---|
| **1** | **2D sphere env re-renders the whole world every frame + constructs the render list twice** (cube is already optimized; 2D is not) | `envmap.cpp:142` (`ENVMAP_UPDATE_INTERVAL=2` renderFrame ticks), `:818-873` (`EnvCadenceDecide`, `intervalDue` at `:853`), `:1225` (`CRenderer__ConstructRenderList` inside span), `:1265-1276` (`CarPipe::RenderReflectionScene`), `:1465` (`doRender`), `:1491` (`RenderSphereReflectionsSwappedSpan`), `:1521` (second list build); `neo_render.cpp:28-89` (`CRenderer__RenderRoads`, `__RenderEverythingBarRoads`, `__RenderFadingInEntities` at `:73-75`; raw-geom/fog save/restore) | `renderFrame` advances ~600–1000/s (from `[SysDump] frame=` / `[EnvCube] capture frame=`), so `intervalDue` is true every display frame. 239 luma receipts at ~2 s are only the throttle. Extra env render doubles world draw submission + building/vehicle callbacks + `TACveh`/`PBRConst` counts. | **1.8–4 ms smooth; 6–15 ms heavy** (plus it multiplies items 3/5) | Removes the largest single CPU/GPU duplicate; world draw + callbacks are the slope that drops 55→15 fps as scene density rises |
| **2** | **Per-mesh quarter-depth prepass** (`QuarterDepth_Begin/End` inside building and vehicle mesh loops) | `depthPrepass.cpp:461-464` (`heightFogEnable` enables it), `:466-668` (Begin: `GetRenderTarget`/`GetDepthStencil`/`GetViewport`, 10 `GetRenderState` `:514-523`, RT/DS/VP + 10 `SetRenderState` `:532-577`, 3 `Get/SetPixelShaderConstantF` `:645-650`), `:687-715` (End restores 13 states + 3 PS constants); `buildingPipe.cpp:4506-4518` (inside mesh loop); `vehiclePipe.cpp:2369-2386`, calls `:3570` (rubber) and `:4550` (opaque PBR) | Every eligible PBR building mesh and opaque/rubber vehicle mesh runs a full save/restore bracket + a second depth-only draw. At 55 fps: ~200 building + ~600 vehicle brackets/frame; heavy: ~1,000 + ~1,800. ~40+ D3D calls per bracket. | **2–5 ms smooth; 8–22 ms heavy** | Per-mesh RT/state churn + duplicate vertex/draw submission; scales directly with scene density |
| **3** | **Per-mesh sampler/device-state queries in building + vehicle PBR callbacks** | Building: `bld_material.cpp:85-103` (`bldSamplerGet`: 6 `GetSamplerState`), `:133-183` (`ForceLinear`, called per s1 bind at `:537`), `:234-` (`GuardStage0Mip`, 6 more, called at `:544`), `:312-373` (`bldSamplerGuardS3`, 6 more), `:429-500` (`bldSetTexture` hit calls `GetTexture`); `buildingPipe.cpp:4035` (s3 guard per mesh), `:4039` (s0 bind), `:4184` (s1 bind). Vehicle: `vehicle_glass.cpp:111-128` (`vehSamplerGet`: 5 `GetSamplerState`), `:152-175` (`vehForceEnvSampler`), called per mesh `vehiclePipe.cpp:3117-3165` (glass), `:3877-3964` (PBR s1/s2/s3), `:3893-3901` (6 × `SetSamplerState` s6 per mesh) | Vehicle PBR opaque loop: 3 stages × 5 `GetSamplerState` + 6 `SetSamplerState` s6 **per mesh**; ~1,000–3,000 vehicle draws/frame. Building: ~18 `GetSamplerState` + `GetTexture`/`GetLevelCount` per mesh. `GetSamplerState`/`GetTexture`/`GetRenderState` are driver COM calls amplified by DXVK translation. | **1.5–4 ms smooth; 6–18 ms heavy** | Pure CPU/driver overhead in the hottest mesh loop; no visual value once the tuple is already canonical |
| **4** | **Radiosity 4 iterations @2048² + 8 full blits + 8 camera swaps** | `postfx_radiosity.cpp:258-260` (`iterations=renderPasses`, max 4), `:363-410` (per-iter camera swap, blur V, `RadiosityFlushToFrontBuffer` `:399`, blur H, flush `:405`, restore camera `:410`), `:53-84` (flush = full `RwRasterRenderFast` + camera scope), `:465-468` composite; config `skygfx.ini [SkyGfx] radiosityRenderPasses=4` (`main_config.cpp:1901`, not preset-owned) | `[RadOut]` every active frame: `fpass=2 rpass=4 iter=4 work=2048x2048 fb=2048x2048`. 8 × 4.19 MP 5-tap blur draws + 8 × 4.19 MP full blits + 4 full-res composites + 8 camera End/Begin. | **2.5–4.5 ms** | Largest fixed GPU PostFX item; ~21 full-screen equivalents by itself |
| **5** | **SMAA 4 full-res passes + scene/history copies + HIGH 16-step search; no pause/menu gate** | `postfx_smaa_pass.cpp:93-100` (no pause gate), `:25-90` (`SmaaStateGuard`, 20 Get + 20 Set sampler), `:307-340` (scene copy + camera suspend), `:436-519` Pass0, `:521-578` Pass1 (`searchSteps=16` `:414,:532,:564`), `:599-650` Pass2, `:652-833` Pass3 temporal, `:836-857` spatial fallback copy, `:867-895` history save (runs even when temporal skipped); `postfx_finaleffects.cpp:52-67` | 4 full-res passes + 2 full-res copies per active frame; `SMAA` log at 21:14:25.685 shows Pass0–2 + paused fallback still running while paused/menu (`Pass3 skipped: paused/menu`). History save still runs after paused skip. | **1.5–3 ms** | Fixed GPU fill + copies; also makes paused frames expensive |
| **6** | **Frontbuffer 8 full-frame copies per frame** | `postfx_frontbuffer.cpp:134-182` (camera End/Begin + `RwRasterRenderFast` 1080p→2048²), `:244-276` (coalescing); call sites: `postfx_colourfilter_switch.cpp:343,353,491,503,549`; `postfx_fx_post.cpp:138,197,241`; `postfx_ivgrade_draw.cpp:458`; `postfx_atmos.cpp:179,434,610` | Log: `8 copies, 5 coalesced` per window. Nine full-res passes rewrite the camera raster, forcing padded-FB resync copies (2× pixel footprint of 1080p). | **0.8–1.8 ms** | Fixed 8 full-frame blits + flips; adds up with radiosity flushes |
| **7** | **Per-mesh building/vehicle classification + receipt/dedupe overhead (beyond sampler queries)** | Building: `buildingPipe.cpp:4020-4520` (per-mesh `bldPbrTexReceipt`, `bldLogPbrTex`, `bldDrawSortRecord`, `bldWallDepthReceipt` 3 Rw gets `:1114-1117`, `bldProbeStage0`, `bldDoorWallReceipt`, `bldPSProbe`, `bldTexDbMissReceipt`, `bldMeshTACClassify`), `:3789-3840` per-atomic light/constant uploads; `bld_receipts.cpp`. Vehicle: `vehiclePipe.cpp:2918-2930` (`vehClassifyMesh` with `strstri` name scans `vehicle_glass.cpp:284-285,712-716`), repeated `vehClassifyTextureAlpha` `vehiclePipe.cpp:3354,3517,4340` (plus `vehClassifyMesh`), `:4085` / `:3501` `GetTimecycleAmbientPBR` per mesh, `:4154-4155` `RwD3D9GetTransform(D3DTS_VIEW)` per mesh, per-mesh receipt gates `:4276-4530` | `TACvehSum draws` ~50–60k/s (~1,000–3,000/frame); `PBRConst` calls ~12–18k/s (~140–900/frame); `BldDedup` 70–195k bind + 475k–1.37M const skips per 5 s. Most receipts are bounded/suppressed but the helper/gate logic still executes per mesh. | **0.7–2 ms smooth; 3–8 ms heavy** | CPU work per mesh × two world passes; many checks/logic remain on the hot path even after budgets are spent |
| **8** | **Debug full-res readbacks (WfStage/WhiteFrame) + EnvMap luma readback** | `postfx_receipts.cpp:471-488` (`FxWhiteFrameDue`: every 30th in-world frame while bloom on), `postfx_wfreceipt.cpp:57-147` (`CreateOffscreenPlainSurface(1920x1080 SYSTEMMEM)` + `GetRenderTargetData`), `:169-174` (`FxPostWfTonemapInputSample` every due frame), `:200-231` (stage samples until 16-line budget), `:269-307` (`FxPostWfReceiptExit` readback every due frame); `env_probe.cpp:156-174` (`EnvProbeCaptureLuma` ~0.4/s, 256²); call `envmap.cpp:1279` | 3 full-res GPU→CPU syncs per due frame (entry needed only for bloom white clamp; tonemap-input + exit feed debug receipts only with `postfxDumpDebug=0`); 16 extra stage readbacks spent in first 3 episodes; 256² luma readback every 2.021 s (239 lines). | **0.2–0.8 ms avg + 5–20 ms hitch spikes** | GPU sync stalls; periodic visible hitches; extra bad under DXVK |
| **9** | **Sprite flush Capture/Replay + LegacySync / CMP2 state sync** | `spriteflush_state.cpp:118-262` (Capture: 8 Rw gets, 12 RwD3D9 gets, 12 dev `GetRenderState`, 48 dev `GetTextureStageState`, GetFVF/Stream/Indices), `:500-715` (Replay writes all 8 stages × 6 TSS `:673-679`, `GetTexture` `:642`); `spriteFlushShield.cpp:1617-1653,1865-1895` (per-flush bracket); `spriteflush_consensus.cpp:640-675` (`[FlushShieldReapply]`); `shadowContract.cpp:2250-2275` (`LegacySync_ReadLeg` 3 reads/column), `:2692-` (`Reconcile`), `:2655-2690` (`DecalState_Capture`), `:1658-2101` (CMP2 probe; 2s-throttled reads, 5-call depth guard per composite) | 4–5 flush brackets/frame from `SpriteQuad` (cloud/corona); LegacySync run counter rate **84/s** in the first 380 s (~1.5/frame smooth, ~4/frame heavy); LegacySync logs 149 receipts; CMP2/CMP2-POST 257 each | **0.4–1.2 ms smooth; 0.6–1.8 ms heavy** | Large COM read/write batches per sprite flush; LegacySync reads three layers per column on every reconcile |
| **10** | **Misc fixed PostFX passes: Bloom chain, CA+Grain, IVGrade copy, HeightFog, GodRays** | `postfx_fx_post.cpp:71-174` (Bloom mips=4: extract + 3 down + 3 up + composite), `:179-251` (CA 3-tap + Grain), `postfx_ivgrade_draw.cpp:288-341` (private 1080p copy) + `:458` UFB, `postfx_atmos.cpp:115-179` (HeightFog full-res), `:467-769` (GodRays 20-tap when sun in [0,1], 6 draws in 17 receipts); `postfx_colourfilter_modern.cpp:48-220,245,780-822` (CF tint + TonemapLUT `pow`) | 8 FX-pass draws each with ~40–60 D3D calls; 2–3 extra full-res passes (CA/grain/GodRays) + IVGrade copy; bloom mips 4 | **1.2–2.8 ms** | Fixed GPU + D3D state churn; several small passes can be fused/config-gated |
| **11** | **Cloud/water overdraw + terrain/detail shader cost** | Clouds: `core/main_scene.cpp:1125-1530` (`CClouds__Render_hygiene` state save/restore), `spriteFlushShield.cpp:1578,1617-1653` (flush bracket per batch); water `water_body.cpp`/`Water_Parallax.hlsl`; terrain `shaders/buildingPipePS.hlsl:227-320` (`main_terrainSplat`: 4+ texture taps, 3× `DetileField` noise = 24 hash evals, ddx/ddy), `shaders/include/Detile.hlsli:95-150`; `VehiclePBR_Modern.hlsl:1048-1090` (`PBR_EdgeSmoothNormal` + `PBR_EdgeParaOffset` always run even with `edgeSmoothEnable=0`: extra diffuse tap + derivatives per building pixel; `PBR_Common.hlsl:63-78,120-127`) | Cloud quads 36/frame smooth → ~175/frame heavy, max 2,175 px; water present in heavy segment; terrainSplat active on natural ground; edgeSmooth=0 in INI but shader has no early-out | **1–3 ms smooth; 4–10 ms variable** | GPU fill/overdraw and fragment ALU; heavy segment drops coincide with these + higher draw counts |
| **12** | **Logging bursts + Reset churn** | `diagnostics.cpp:209-263` (write-through lock + `WriteFile`), `:556-598`; `postfx_reset.cpp:50-197,358-366` | Steady 36.6 L/s ~minor; startup bursts 657 L/s (21:09:31) and exit **8,850 Reset attempts / 12 s, 15,136 log lines in 1 s, 16 MB cap** | **<0.2 ms steady; 1–5 ms burst; 12 s exit stall** | Bursts serialize on log lock; Reset churn is a severe transition stall and destroys forensic log tail |

**Already-fixed / confirmed not blockers in this build (do not redo):** EnvCube is 128², single cube, round-robin 1 face / 120 ms, failure-latched; `EnvProbeCaptureLuma` reuses a cached SYSTEMMEM surface; MotionBlur subpixel bound skips the pass (`MBOut drew=0`); cutscene sticky gates suppress radiosity/SSAO/heightfog; SMAA temporal Pass3 already skips paused/menu (but spatial passes do not); `WfStage` is capped at 16 stage lines; UFB coalescing removes 5 of 13 calls; Forward+ cluster GPU path is effectively idle when `lights=0`.

---

## 3. Prioritized optimization plan

### Phase 0 — config-only quick test (no rebuild; expect ~2–3.5 ms, not 120 alone)

All keys below are read directly and are **not preset-owned** for preset 14 (`main_config.cpp:1901,2246,2680,2694,2034,2255`; unlike `smaaEnable`, `ssaoEnable`, `envMapSize`, `doRadiosity`, `radiosity` which log `[PresetOwn]`).

| Key (`[SkyGfx]`) | Change | Expected gain | Risk / note |
|---|---|---:|---|
| `radiosityRenderPasses` | **4 → 2** (keep `radiosity=Shader`, `radiosityFilterPasses=2`) | **1.2–2.2 ms** (halves blur/flush/composite loop; weights renormalize so total energy stays 1.0) | Small reduction in glow spread/width; A/B exterior glow; fallback 4→3 if too flat |
| `godRaysNumSamples` | 20 → 12 | 0–0.4 ms (only when sun on-screen; 6/17 receipts drew) | Slightly shorter/softer rays; keep `godRaysEnable=1` |
| `bloomQuality` | 2 → 1 | 0.1–0.2 ms (mips 4→3, one less down/up draw) | Subtle halo radius change |
| `caIntensity` / `grainEnable` | optional 0.02→0 / 1→0 | 0.3–0.6 ms (removes 1–2 full-res passes + UFB) | Visible only as loss of subtle CA/grain; keep if user insists on maxed look |
| `waterQuality` / `textureDetile` | optional 3→2 / 1→0 | 0.5–2 ms in heavy segment / 0.2–0.5 ms ground-heavy | Look change (water detail / tiling breakup); do not bundle with primary ask |

**Do NOT disable `heightFogEnable` for perf:** `QuarterDepth_ConfigOn()` is `depthPrepassEnable || heightFogEnable` (`depthPrepass.cpp:461-464`). Setting both off removes the quarter-depth source for SSAO/velocity/SMAA and is not a safe look-preserving switch. First fix the prepass (Phase 1 #2), then decouple the key from the depth consumer.

### Phase 1 — next-build source changes, ordered (keep the maxed look)

Each item is independently shippable; validate in this order.

#### 1. Throttle 2D env capture to wall-clock + skip unchanged camera (P0, biggest win)
- **Files:** `src/render/envmap.cpp` (`:142`, `:818-873`, `:1465-1501`, `:1521`); optionally `src/render/env_probe.cpp` (`:156-174`).
- **Change:** replace `ENVMAP_UPDATE_INTERVAL` renderFrame-tick gate with a wall-clock gate (~**100 ms**, i.e. 10 Hz; keep cube's independent 120 ms/face gate). Add `envUpdateLastWallMs`, reuse when camera stationary (position delta <0.25 m and rotation <0.5°), keep force-render on reset/raster/size/pipe change and teleport. When skipped, the main-frame `CRenderer__ConstructRenderList()` at `:1521` still runs; only the capture's internal list build (`:1225`) + `CarPipe::RenderReflectionScene()` (`:1265-1276`) + `CRenderer` triple pass are skipped. Do not call `CRenderer__ConstructRenderList()` inside the span on skipped frames. Gate `EnvProbeCaptureLuma` to debug/first-only or 10 s cadence.
- **Expected:** **1.5–3.5 ms smooth; 6–15 ms heavy**; halves world draw callbacks (and the per-mesh CPU in #2/#3 on skipped frames).
- **Risk:** low; 2D reflections update at 10 Hz instead of every frame (cube already 120 ms/face; glass/vehicle env may show slight lag on fast camera motion). Validate reflection screenshots day/night/wet/glass, `[NeoRender]`/`[EnvMap]`/`[EnvCube]` receipts, and camera-move teleport invalidation.

#### 2. Batch the quarter-depth prepass: no `QuarterDepth_Begin/End` per mesh (P0)
- **Files:** `src/render/depthPrepass.cpp` (`:461-464`, `:466-668`, `:687-715`), `src/render/buildingPipe.cpp:4506-4518`, `src/render/vehiclePipe.cpp:2369-2386,3570,4550`.
- **Change:** run the depth-only draw for all eligible meshes of one atomic under **one** `QuarterDepth_Begin/End` bracket (pre-loop before the main mesh loop) so RT/DS/viewport/state/PS save-restore happens once per atomic instead of per mesh; remove the per-mesh `buildingPipe_bindPS(depthPS)` / restore bounce. Keep eligibility identical (PBR VS, not fallback, main camera, not `gRenderingSpheremap`; keep alpha/cutout semantics irrelevant to depth). For vehicles, collect the opaque/rubber eligible mesh list in a first pass and run one bracket per atomic (or per callback). Decouple `QuarterDepth_ConfigOn()` from `heightFogEnable` by adding the actual consumers (`depthPrepassEnable || ssaoEnable || smaaEnable || velocityBufferEnable`) and set `depthPrepassEnable=1` in the preset if needed so HeightFog is no longer the accidental owner.
- **Expected:** **2–5 ms smooth; 8–22 ms heavy** (most of the ~40+ D3D calls per bracket and draw-state churn removed; one extra depth draw per mesh remains).
- **Risk:** moderate; must preserve exact depth coverage for SSAO/SMAA/velocity/MB and not pollute main-camera projection during env capture. Validate SSAO edge quality, velocity/SMAA temporal, silhouettes/cutouts, interior/exterior/cutscene screenshots. Diagnostic upper bound: A/B with `heightFogEnable=0` + `depthPrepassEnable=0` (not shippable; disables SSAO depth/MB) to measure prepass share.

#### 3. Cache per-mesh sampler/device state in building + vehicle PBR paths (P0)
- **Files:** `src/render/bld_material.cpp:85-103,133-183,234-373,429-544`; `src/render/buildingPipe.cpp:4035,4039,4161,4184`; `src/render/vehicle_glass.cpp:111-128,152-175`; `src/render/vehiclePipe.cpp:3117-3165,3877-3964,3893-3901,4154-4155`.
- **Change:**
  - **Vehicle:** hoist `vehForceEnvSampler(dev, 1/2/3)` out of the mesh loop: assert once at callback entry and only reassert when the stage texture actually changes (`vehDedupeTexture` returns changed) or after a known raw writer; bind s6 sampler tuple once per callback when `envCube` exists (currently 6 `SetSamplerState`/mesh). Replace per-mesh `RwD3D9GetTransform(D3DTS_VIEW)`/`GetTimecycleAmbientPBR`/PS light upload with per-atomic cached values (`opaqueConstsDone` already exists for some). Keep `vehPaintSamplerGuard` frame-cached.
  - **Building:** add a per-callback/per-frame sampler-generation cache. Call `bldSamplerGuardS3` at callback entry (already `Async` via `iblS3Entry`) and only after raw writers (`TreeAlpha`, `TagRenderCB`, `PipeChain`, Im2D) instead of every mesh (`:4035`). In `bldSetTexture`, run `bldSamplerForceLinear` for s1 only when the bind is not a dedupe hit (or generation invalidated); run `bldSamplerGuardStage0Mip` only when the d3d texture differs from the last guarded one. Avoid steady-state `GetTexture` on dedupe hits; keep a generation counter invalidated by `bldInvalidateTextures`/`bldDrawSortReset`.
- **Expected:** **1.5–4 ms smooth; 6–18 ms heavy**.
- **Risk:** moderate — sampler drift produces block grids / wrong addressing. Keep the existing invalidation hooks and fallback read-first behavior behind a "dirty generation" flag; validate `[IblSamp]`/`[BldIblSamp]`/`[VehSamp]` receipts, block-grid screenshots, glass/road/metal env cases. Do this after #1/#2 so per-mesh counts are already halved on env frames.

#### 4. Radiosity: RT ping-pong, remove 8 full blits and 8 camera swaps (P1; config fallback exists)
- **Files:** `src/render/postfx_radiosity.cpp:53-84,258-260,363-410,465-468`.
- **Change:** allocate two 2048² work rasters (A/B). Render blur V from front buffer → A; blur H from A → B; sample B for the additive composite; iterate by swapping A/B. Bind RTs directly (`guardedSetRT`/raw with viewport/state fence) instead of camera-swapping onto the work buffer and calling `RadiosityFlushToFrontBuffer` twice per iteration. Keep 4 iterations, normalized fallback weights, AO gate (`c2`/s1), UV remap, and final `UpdateFrontBuffer()`. Remove the 8 per-iteration full 2048² `RwRasterRenderFast` copies and 8 `guardedCameraSwap` calls; only composite reads the work raster.
- **Expected:** **1–2.5 ms** (the 8 blits + 8 camera flips and their state save/restore); keep look identical.
- **Risk:** moderate (state/UV/projection); validate `RadOut iter=4`, pixel-diff radiosity on/off, AO gate, cutscene skip; keep Phase 0 `rpass=2` as fallback/tradeoff.

#### 5. SMAA: gate pause/menu, stop history copy when temporal skipped, add optional quality knob (P1)
- **Files:** `src/render/postfx_smaa_pass.cpp:93-100,300-340,652-833,836-857,867-895`; `src/render/postfx_finaleffects.cpp:52-67`.
- **Change:**
  - Add early return for pause/menu only (e.g. `CMenuManager__m_bMenuActive` / `IsGameInMenuOrPaused()` without cutscene; cutscene keep SMAA) before scene copy and passes; the log at 21:14:25 proves Pass0–2 + copies run while paused.
  - Only run history-save copy when `temporalRan == true` (currently saves even after temporal skip, then invalidates); frees one full copy on paused/spatial fallback frames.
  - Reduce `SmaaStateGuard` (`:25-90`) to save/restore only stages it actually modifies or write-diff.
  - Optional config (not shipped default): expose `smaaSearchSteps` (or `smaaQuality`: HIGH 16 default, MED 8) and `smaaTemporalEnable=1` default; 16→8 cuts Pass1 searches, temporal-off removes Pass3 19-tex + history copy (tradeoff: more shimmer/aliasing).
- **Expected:** **0.4–1.2 ms** active (gate + copy skip + state guard); optional 0.5–1 ms with lower quality/temporal off.
- **Risk:** low for pause/copy skip; medium for quality/temporal tradeoffs. Validate edge AA day/night, moving camera ghosting, paused frame visual unchanged.

#### 6. Reduce UpdateFrontBuffer copies (P1)
- **Files:** `src/render/postfx_frontbuffer.cpp:134-182,244-276`; call sites `postfx_colourfilter_switch.cpp:343,353,491,503,549`; `postfx_fx_post.cpp:138,197,241`; `postfx_ivgrade_draw.cpp:288-341,458`; `postfx_atmos.cpp:179,434,610`.
- **Change:** fuse CA + Grain into one full-res shader pass (one draw instead of two + remove the intermediate UFB between them, `postfx_fx_post.cpp:197,241`), or make grain/CA sample the previous pass's actual output. Check IVGrade private copy (`postfx_ivgrade_draw.cpp:288-341`) can sample the already-synced front buffer and write the camera directly, removing one full copy + flip. Remove any remaining redundant `UpdateFrontBuffer()` before/after a pass that already leaves FB current; let coalescing cover the rest. Target 8 → 4–5 real copies/frame.
- **Expected:** **0.4–1.0 ms**.
- **Risk:** moderate (stale frontbuffer / feedback). Validate `[PostFX] UpdateFrontBuffer: N copies` receipt, stale-frame screenshots after camera cuts/alt-tab, CA/grain/IVGrade visual parity.

#### 7. Lighten sprite-flush capture/replay and LegacySync/CMP2 (P1/P2)
- **Files:** `src/render/spriteflush_state.cpp:118-262,500-715`; `src/render/spriteFlushShield.cpp:1617-1653,1865-1895`; `src/render/shadowContract.cpp:2250-2275,2655-2690,2692-`, `:1658-2101`.
- **Change:**
  - Capture only stages the shield actually touches (s0 + s1; stages 2–7 pre-seeded canonical disabled) or lazily read stages only if a raw writer generation touched them; replay only changed fields. Do not remove the replay/restore correctness for existing leaks.
  - `LegacySync_ReadLeg`: read L1/L2 first; only issue device `GetRenderState` (L3) when L1/L2 disagree or every Nth reconcile; keep full device truth on suspect columns and decal fixes. Cache the pre-state; keep `LegacySync_Flush()` ordering. CMP2 probe already reads device only when logging; keep its depth guard but avoid recomputing if state already canonical.
- **Expected:** **0.3–0.8 ms**.
- **Risk:** moderate (black sprites, decal/shadow state leak). Validate `[FlushShieldReapply]`/`SfFlushAddSum`/`[LegacySync]`/`[DecalState]` receipts, cloud/corona/decal/shadow screenshots.

#### 8. Per-mesh receipt/classification fast path + hoist frame constants (P1)
- **Files:** `src/render/buildingPipe.cpp:4020-4520` (receipt helpers per mesh), `src/render/bld_receipts.cpp`; `src/render/vehiclePipe.cpp:2918-2930,4085,4276-4550`, `src/render/vehicle_glass.cpp:284-285,600-800`.
- **Change:** add one cheap `bldDiagHot`/`vehDiagHot` bool (derived from due-window/debug/diagLevel) and skip per-mesh receipt helper calls entirely when false instead of early-returning inside each helper (`bldPbrTexReceipt`, `bldLogPbrTex`, `bldDrawSortRecord`, `bldWallDepthReceipt`, `bldProbeStage0`, `bldDoorWallReceipt`, `bldPSProbe`, `bldTexDbMissReceipt`, `vehBodyAlphaReceipt`, `vehCopTrimReceipt`, `vehWheelSpecReceipt`, paint/glass gates). Compute `vehClassifyTextureAlpha` once per mesh/material and pass the verdict into the branch; cache strstri/flags by texture pointer/name; hoist ambient/view/light constants per atomic (`opaqueConstsDone`).
- **Expected:** **0.7–2 ms smooth; 3–8 ms heavy** (telemetry-only skip; no visual change).
- **Risk:** low for receipts; cache invalidation risk for texture classification (keep key on texture pointer + material alpha + vertex alpha; verify glass/lens/trim cases). Validate first-N receipts still emitted on a clean run (`diagLevel`/due windows), visual parity.

#### 9. Gate debug readbacks; remove luma probe from hot path (P1 easy)
- **Files:** `src/render/postfx_receipts.cpp:471-488`; `src/render/postfx_wfreceipt.cpp:57-147,169-174,200-231,269-307`; `src/render/env_probe.cpp:156-174,186-`.
- **Change:** keep `FxPostWfSampleRT0` entry sample for bloom white clamp; gate `FxPostWfTonemapInputSample` and `FxPostWfReceiptExit` sampling (and `FxPostWfStageSample` readbacks) behind `postfxDumpDebug != 0`. If entry readback still hitches at 120 fps, reduce cadence (30→60 frames) or StretchRect to a tiny RT before `GetRenderTargetData`. Make `EnvProbeCaptureLuma` and `SkyRTProbe` debug-only (`postfxDumpDebug`/`diagLevel<=0`) or ≥10 s.
- **Expected:** **0.2–0.8 ms avg + removes 5–20 ms spikes**; cuts 3 full-res readbacks/30 frames to 1 (or fewer).
- **Risk:** low; lose some white-frame/luma diagnostics. Keep `[WhiteFrame]` text path behind `postfxDumpDebug`; validate white fade/cutscene clamp and no gameplay `WfStage`/`EnvMap luma` readbacks.

#### 10. Shader early-outs / pass fusions (P2, look-preserving pieces first)
- **Files:** `shaders/include/PBR_Common.hlsl:63-78,120-127`; `shaders/ps/VehiclePBR_Modern.hlsl:1048-1090`; `shaders/buildingPipePS.hlsl:227-320`; `shaders/include/Detile.hlsli:95-150`; `shaders/ps/SSAO_Temporal.hlsl:60-240` + `postfx_ssao_overhaul.cpp:319-333`.
- **Change:**
  - `PBR_EdgeSmoothNormal`: add `if(edgeStrength <= 0.0) return Nv;`; in `main_building` skip `PBR_EdgeParaOffset`/edgeUV when `edgeStrength <= 0` (shipped `edgeSmooth=0`), removing an extra diffuse texture tap + ddx/ddy per building pixel. Keep edgeSmooth path unchanged.
  - `SSAO_Temporal`: when `ssaoParams.w <= 0` skip history/prev-depth/normal sampling (uniform branch) or skip binding s3–s6 when `ssaoTemporalEnable=0`; current shader still fetches history even with blend 0.
  - Terrain detile: share `DetileField` between base/macro/micro or make detail warp optional; config `textureDetile=0` already removes detile cost (look tradeoff). Add `bloomQuality=1`/`godRaysNumSamples=12` via config if accepted; fuse CA+Grain (§6).
- **Expected:** **0.3–0.8 ms** building/heavy; optional 0.2–0.5 ms SSAO; terrain 0.2–0.5 ms.
- **Risk:** shader recompile required (`fast_build.py --shaders` then full build); validate edge off bit-identical look, edge on, terrain detail/tile breakup, AA/AO visuals.

#### 11. Logging bursts + Reset-churn latch (P2, easy hitch fixes)
- **Files:** `src/render/postfx_reset.cpp:50-197,358-366`; logging gates in `vehiclePipe.cpp:4460-4530` / `bld_receipts.cpp` / `pipeline_shaders.cpp`.
- **Change:**
  - In `PostFX_DeviceResetHook`, latch/backoff repeated failed `Reset` (`hr == D3DERR_INVALIDCALL` / same params) after e.g. 3 consecutive failures: skip heavy `OnDeviceReset` release + stillbound probe/logs for a cooldown, still call original Reset; cap `[RESET]`/`[ResetChurn]` lines. This removes the 8,850-attempt/12 s churn and 16 MB cap hit.
  - Trim startup/transition bursts: `[VehiclePBR]` banner/MESH first-vehicle 112-line burst, `BldPbrTex`/`TacClass` first-seen caps, `makePS/makeVS` load lines. Keep first-N receipt contracts; steady 36.6 L/s is fine.
- **Expected:** **exit 12 s stall removed; 1–5 ms transition hitches**; no steady fps impact.
- **Risk:** low; verify alt-tab/reset/resize still restores device resources on the first attempts and `PROBE TERM` clean exit.

#### 12. If heavy-scene 120 still not reached after Phase 1 (Phase 2 tradeoffs)
- Profile first; then consider: clouds (overdraw 36→175 quads/frame, max 2,175 px; reduce layers/distance or `disableClouds=1` — large visual change), water (`waterQuality=3→2`), terrain detail/taps (`detailMaps`/`stochasticTexturing`/`textureDetile`), SMAA search steps/temporal off, radiosity passes 4→2/3, SSAO sample/blur reductions, `envMapSize` preset/source reduction. Keep these as explicit feature-cost choices, not default look-preserving fixes.

---

## 4. Suggested next-build file set (by lane; no edits made here)

| Lane | Files | Work |
|---|---|---|
| Env | `src/render/envmap.cpp`, `src/render/env_probe.cpp` | wall-clock 2D cadence, stationary-camera reuse, debug-only luma |
| Depth | `src/render/depthPrepass.cpp`, `src/render/buildingPipe.cpp`, `src/render/vehiclePipe.cpp`, `src/core/main_config.cpp`/preset if decoupling key | per-atomic prepass bracket, remove per-mesh Begin/End, consumer-based gate |
| Sampler | `src/render/bld_material.cpp`, `src/render/buildingPipe.cpp`, `src/render/vehicle_glass.cpp`, `src/render/vehiclePipe.cpp` | stage sampler generation cache; hoist vehicle s1/s2/s3/s6 guards; remove steady-state `GetTexture`/`GetSamplerState` |
| Radiosity | `src/render/postfx_radiosity.cpp` | two-RT ping-pong, no FlushToFrontBuffer, no camera swaps |
| SMAA | `src/render/postfx_smaa_pass.cpp`, optional config keys `src/skygfx.h` + `src/core/main_config.cpp` | pause/menu gate, skip history copy when temporal skipped, optional quality/temporal keys |
| UFB / passes | `src/render/postfx_frontbuffer.cpp`, `src/render/postfx_fx_post.cpp`, `src/render/postfx_ivgrade_draw.cpp`, `src/render/postfx_colourfilter_switch.cpp` | fuse CA+grain, remove redundant resyncs |
| State sync | `src/render/spriteflush_state.cpp`, `src/render/spriteFlushShield.cpp`, `src/render/shadowContract.cpp` | lighter Capture/Replay; lazy L3 reads in LegacySync; cheap CMP2 guard |
| Mesh overhead | `src/render/buildingPipe.cpp`, `bld_receipts.cpp`, `src/render/vehiclePipe.cpp`, `vehicle_glass.cpp` | hot diag gate; hoist ambient/view/lights; single TAC classify; texture flag cache |
| Readbacks | `src/render/postfx_wfreceipt.cpp`, `src/render/postfx_receipts.cpp`, `src/render/env_probe.cpp` | debug-gate tonemap/exit/WfStage/luma readbacks |
| Shaders | `shaders/include/PBR_Common.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/buildingPipePS.hlsl`, `shaders/include/Detile.hlsli`, `shaders/ps/SSAO_Temporal.hlsl` | edgeStrength early-out; SSAO temporal-off branch; detile sharing |
| Reset/log | `src/render/postfx_reset.cpp`, receipt producers (`vehiclePipe.cpp`, `bld_receipts.cpp`, `pipeline_shaders.cpp`) | Reset failure latch/cooldown; burst reductions |

Build only after the game is stopped; shader edits require `python tools/fast_build.py --shaders` before the normal MSBuild/deploy path.

---

## 5. Validation plan

1. **Baseline record (already captured):** archive `skygfx_dbg_2026-12-26_211931.log`; use `python tools/perf_log_analyze.py --log "<archive>" --top 25` and window-filter `--since 21:09:26 --until 21:19:05` (excludes startup and Reset-churn tail; the analyzer's raw run includes the 16 MB Reset flood). Baseline: active weighted 36.5 fps; smooth sub-segments 54–61; heavy 11.7–25; UFB 8 copies/5 coalesced; RadOut `rpass=4 iter=4`; luma 239 (~0.4/s); WfStage 17 lines / 16 stage budget spent; gameplay log 36.6 L/s.
2. **Per-change A/B runs (60–90 s, same route/save, game focused, no screenshot pauses in the comparison window):**
   - Run each lane's change or small group against baseline (env, depth, sampler, radiosity, SMAA, UFB, readbacks, sync) so attribution stays clean; keep `profilerEnable=0` and `postfxDumpDebug=0` for performance runs.
   - Parse `[PostFX-REPORT] frame=` deltas: report P50/P95 frame ms, weighted fps, 10–20/20–30/… bins, and pause/hitch gaps. Target **<8.33 ms P50** (≥120 fps) in the smooth route; report heavy urban/water segment separately (expected Phase-1 range ~40–70 fps until Phase 2 if cloud/water/geometry dominates).
   - Confirm receipts: `RadOut rpass=4 iter=4` (or config 2), `UpdateFrontBuffer: copies/coalesced` (target ≤5 copies), `[EnvCube] faces=1/6 size=128`, luma lines drop to debug-only (~0), `SMAA Pass3 skipped: paused/menu` with no Pass0–2 work on paused frames, `MBOut drew=0`, `[WfStage]` only under debug, `[LogVol]` ≤~40 L/s + no >~300 L/s bursts, `ResetChurn` count 0 in gameplay and ≤handful on exit.
   - Confirm world counters scale as expected: `TACvehSum`/`PBRConst`/`BldDedup` per 5 s; `SpriteQuad` counts; `LegacySync` run counter id; `EnvMap` release lines not flooding.
3. **Visual parity (must pass before calling a lane done):** day noon, wet road, night, interior, cutscene/intro, vehicle glass/chrome/matte/trim, foliage/tree-alpha, terrain/road, sky/clouds, water, shadows/decals. Check: no block-grid blocks (sampler cache), no stale reflection after camera cuts (env cadence), no black sprites/corona squares (sprite state), no decal black blobs (LegacySync), no edge-smooth halos (shader), SSAO/velocity silhouettes intact, bloom white clamp still suppresses fade/cutscene whiteouts. Use `tools/visual_artifact_scan.py` if screenshots are produced (not needed for this read-only pass).
4. **Profiler diagnostic run (optional, after functional A/B):** set `[SkyGfx] profilerEnable=1` (try `profilerGpuTimers=1`; DXVK may reject GPU queries — check log/Profiler init) for 60 s on both smooth and heavy routes, then revert to 0. This turns the `est.` rows in §1.4 into measured CPU/GPU ms and confirms whether the next bottleneck is GPU fill (radiosity/SMAA/clouds/water) or CPU (env/prepass/sampler). Add bounded counters if desired: `env2dCaptures`, `quarterDepthBrackets`, `samplerGets`, `resetChurn` one line per SysDump tick, not per-frame logs.
5. **Exit/pause validation:** alt-tab away/back (focus loss pauses), pause menu, and exit the game. Confirm clean `[PROBE] TERM`, no Reset storm (`[ResetChurn]` ≤ few), log stays well below 16 MB cap, device resources restore.
6. **Acceptance gates:** Phase 0 config alone: >=10–15% smooth fps, radiosity/rays look accepted. Phase 1 look-preserving build: smooth route P50 ≤8.33 ms (120 fps) or at minimum ≥100 fps with clear next bottleneck measured; heavy route materially improved with no visual regressions. Do not claim 120 until the same route shows ≥120 fps weighted and P95 hitch-free; note 100 Hz display means perceived 120 also needs a 120 Hz display mode/refresh.

---

*No source, shader, or INI edits were made. No build was run; game pid 19404 was left untouched. Log archive was only read. Baseline `tools/perf_log_analyze.py` was run against the live log and the rotated pid-18576 archive; after rotation the live log is a fresh boot only, so all gameplay numbers come from `skygfx_dbg_2026-12-26_211931.log`.*

Fix type: analysis | Duration: 2026-12-26 21:08–21:24 UTC | Files: docs/reports/perf-120fps-plan.md
