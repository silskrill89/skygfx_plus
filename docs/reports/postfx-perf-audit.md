# PostFX per-frame performance audit (live INI, fresh log 02:14:04–02:15:39)

Scope: `src/render/postfx*.cpp` only (audit, no code edits). Evidence from
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (6457 lines, build `DrawSMAA-hoist
d0886dd+1`, preset `Maximum (Default)(14)`, 1920x1080 camera raster
`07EBF1D0`, 2048x2048 padded front buffer `07EC0C48`).

## 0. TL;DR

- The active postfx chain is **~50+ full-screen-equivalent passes per frame**
  plus **~21 full-frame raster copies** and **~30 camera End/Begin flips**.
- **Radiosity is the single largest postfx cost**: `radiosityRenderPasses=4`
  drives 4 iterations × (2 × 2048×2048 5-tap blurs + 2 full-frame flushes +
  1 full-res composite) = 8 blur passes at 4.2 MP, 8 full-frame blits
  (1920×1080 → 2048×2048) and 4 composites per frame (`postfx_radiosity.cpp:249`,
  `:344-459`; log `[RadOut] ... rpass=4 iter=4 work=2048x2048`). It also has
  **no menu/cutscene gate** and runs full 4 iterations in cutscenes.
- **Front-buffer ping-pong copies**: log evidence `UpdateFrontBuffer: 9 copies,
  6 coalesced (last window)` — 15 `UpdateFrontBuffer()` calls and 9 real
  1920×1080→2048×2048 blits per frame, each wrapped in
  `RwCameraEndUpdate/BeginUpdate` (`postfx_frontbuffer.cpp:134-182`).
- **SMAA runs 4 full-res passes + 2 full-res copies every frame**, including
  menus/cutscenes (no `IsGameInMenuOrPaused` gate at `postfx_smaa_pass.cpp:93`;
  log shows `entering SMAA` at 02:14:20.403 menu and 02:14:23.289/33.291
  cutscene).
- **Readback stalls**: every 30th in-world frame (`FxWhiteFrameDue`,
  `postfx_receipts.cpp:453-470`) takes **3 full-res `GetRenderTargetData` +
  `LockRect` readbacks** (entry, tonemap-input, exit) plus up to 12 stage
  readbacks until the 16-line `[WfStage]` budget is spent; each readback also
  creates+frees a full 1920×1080 `D3DPOOL_SYSTEMMEM` surface
  (`postfx_wfreceipt.cpp:92-101`). With `postfxDumpDebug=0` two of the three
  readbacks are pure debug receipts.
- **Per-mesh world-draw tax**: `heightFogEnable=1` turns on the quarter-res
  depth prepass (`depthPrepass.cpp:461-464`, `buildingPipe.cpp:4497-4506`), so
  every PBR building mesh is drawn a second time with a full RT/DS/viewport +
  ~24 `Get/SetRenderState` save/restore pair — although HeightFog itself no
  longer samples depth (`postfx_atmos.cpp:20-24,138-145`; log
  `[HeightFog] depth src=none`).

Frame-rate evidence from `[PostFX-REPORT]` timestamps (log `frame=` deltas):
cutscene/menu ≈160–200 fps; first in-world frames (02:14:43–47, light
geometry) ≈25 fps; from 02:14:49 onward ≈5–10 fps. The 49 s drop coincides
with world/PBR load (and `RenderReflectionScene` env-cube capture), not with a
postfx config transition — the postfx chain is constant from 02:14:43 on.
PostFX is one large share of that frame budget, not the only one.

## 1. Active per-frame pass inventory (gameplay, non-interior)

Order = `ColourFilter_switch` (`postfx_colourfilter_switch.cpp`) → game
`Radiosity` hook (02:14:43.98) → `DrawFinalEffects` → SMAA.

| # | Pass / op | File:line | Res | Notes / per-frame cost |
|---|-----------|-----------|-----|------------------------|
| 1 | Velocity reconstruct | `postfx_temporal.cpp:551-878` (`:801` draw) | 1920×1080 | full Clear + 2-tap pass (depth + prev depth); `GetTransform`×2, 4×4 inverse CPU |
| 2 | SSAO_Temporal (16-sample) | `postfx_ssao_overhaul.cpp:327-333` | 480×270 | 16 taps/px (`SSAO_Temporal.hlsl:134`) |
| 3 | SSAO bilateral blur H+V × `ssaoBlurPasses=2` | `postfx_ssao_overhaul.cpp:343-425` | 480×270 | 4 × 9-tap quarter passes (`SSAO_BilateralBlur.hlsl:122`) |
| 4 | SSAO upsample + **full-res Clear** | `postfx_ssao_overhaul.cpp:431-483`, Clear `:440` | 1920×1080 | 4 taps + a full-res white Clear every frame |
| 5 | SSAO multiply composite | `postfx_ssao_overhaul.cpp:517-545` | 1920×1080 | 1 tap, blend ZERO/SRCCOLOR |
| 6 | CopyDepthToPrev | `postfx_temporal.cpp:286-499` (`:430` draw) | 1920×1080 | full-res R32F render (ClampShader) |
| 7 | CopyNormalToPrev | `postfx_temporal.cpp:506-527` | — | early-out (normalBufferEnable=0) |
| 8 | Bloom extract | `postfx_fx_post.cpp:141-142` | 960×540 | 4-tap FP16 |
| 9 | Bloom downsample ×3 | `postfx_fx_post.cpp:145-153` | 480×270, 240×135, 120×67 | 4 taps each (mips=4 from quality=2, log `mips=4`) |
| 10 | Bloom upsample ×3 (ONE/ONE) | `postfx_fx_post.cpp:157-164` | 120×67→480×270 | 9 taps each |
| 11 | Bloom composite → cameraRT | `postfx_fx_post.cpp:170` | 1920×1080 | 2 taps; reads 8-bit FB with `bloomThreshold=1.25` (source max is 1.0 → near-empty above the 0.75 knee) |
| 12 | ColourFilter_Modern pass 1 (tint) | `postfx_colourfilter_modern.cpp:176-182` | 1920×1080 | 1 tap |
| 13 | TonemapLUT operator=2 | `postfx_colourfilter_modern.cpp:714` | 1920×1080 | 1 tap + several `pow()` (`TonemapLUT.hlsl:95,142,185`); auto-exposure off → `RunFrameExposure` skipped (`:195-196`) |
| 14 | Chromatic aberration | `postfx_fx_post.cpp:206` | 1920×1080 | 3 taps (caIntensity=0.02) |
| 15 | Film grain | `postfx_fx_post.cpp:242` | 1920×1080 | 1 tap + hash (grainIntensity=0.015) |
| 16 | IVGrade | `postfx_ivgrade_draw.cpp:426` | 1920×1080 | 1 pass + private raster copy (`:318-325`) + UFB |
| 17 | Motion blur (only when speed ramp ≥ threshold) | `postfx_temporal.cpp:1275` | 1920×1080 | 8 taps (`MotionBlur_Burnout.hlsl:230`); log `[MBOut] drew=1` at 02:14:54.059 etc.; skipped when static (`:1021-1025`) |
| 18 | HeightFog | `postfx_atmos.cpp:374` | 1920×1080 | 1 tap + expf; skipped in interiors (`:150-155`); density 0.00018, maxFog 0.15 |
| 19 | GodRays (sun on-screen only) | `postfx_atmos.cpp:741` | 1920×1080 | **20-tap ray march** (`godRaysNumSamples=20`, cap `:560-564`; log `[GodRaysOut] mode=draw ... c2=(20)` at 02:14:44.026); skipped off-screen (`:525-529`, log at 02:14:43.958/02:15:27.243/02:15:37.229) |
| 20 | SSS blur | `postfx_colourfilter_switch.cpp:540` | — | bails immediately (`sssEnable=0`, log 02:14:43.971) |
| 21 | **Radiosity shader** (game hook `0x704D5D`) | `postfx_radiosity.cpp:107-525`; body `postfx_radiosity_body.cpp:94-101` | work/blur **2048×2048**, composite 1920×1080 | 4 iterations × (2 blur draws `:379,:385` at 2048² + 2 `RadiosityFlushToFrontBuffer` `:380,:386` + 1 composite `:447`) + camera swaps `:345,:391` + UFB `:494` |
| 22 | SMAA scene copy | `postfx_smaa_pass.cpp:308-326` | 1920×1080 | RwRasterRenderFast + camera Suspend/Bind |
| 23 | SMAA Pass 0 EdgeMotionDepth | `postfx_smaa_pass.cpp:436-519`; `postfx_smaa.cpp` DrawSMAA_EdgeDetect | 1920×1080 | ~13 taps (SMAA 3×3 luma + 3 depth + prev + velocity) (`SMAA_EdgeMotionDepth.hlsl:80-160`) |
| 24 | SMAA Pass 1 BlendWeight | `postfx_smaa_pass.cpp:521-578` | 1920×1080 | edge pattern searches (HIGH preset, 16 steps max) + area/search LUT (`SMAA.hlsli:1023-1230`) |
| 25 | SMAA Pass 2 BlendNeighbor | `postfx_smaa_pass.cpp:599-650` | 1920×1080 | 4 area taps |
| 26 | SMAA Pass 3 Temporal resolve | `postfx_smaa_pass.cpp:652-833` | 1920×1080 | 19 `tex2D` sites incl. 9-tap neigh. clamp (`SMAA_Temporal.hlsl`) |
| 27 | SMAA history save copy | `postfx_smaa_pass.cpp:867-895` | 1920×1080 | RwRasterRenderFast + camera Suspend/Bind |
| — | SunShafts, DOF, FXAA3, normal buffer, PipeChain, YCbCr, auto-exposure luma | — | — | all disabled (`sunShaftsEnable=0`, `dofEnable=0`, `fxaaEnable=0`, `normalBufferEnable=0`, `pipeChainEnable=0`, `tonemapAutoExposure=0`, `m_bYCbCrFilter=false`) — verified in INI + log |
| — | `DumpCurrentRT` / `PostFX_ProbeCameraRaster` / `PostFX_ShadowLumaReceipt` | `postfx_colourfilter_switch.cpp:548`, `postfx_receipts.cpp:176,270` | — | `postfxDumpDebug=0` → early return, no readback |

### Counts

- Full-screen (1920×1080) shader passes: **16** (velocity, SSAO upsample,
  SSAO composite, CopyDepthToPrev, CF grade, TonemapLUT, CA, Grain, IVGrade,
  MotionBlur*, HeightFog, GodRays*, bloom composite, Radiosity composite ×4,
  SMAA ×4) → **19–20** with MB/GodRays on, **+8** full 2048×2048 blur passes
  from Radiosity (x2 in pixels, ≈8 full-res equivalents).
- Low-res passes: SSAO 5 × 480×270 (temporal + 4 blur), Bloom 7 ×
  (960×540 → 120×67), quarter depth prepass 480×270.
- Full-frame raster copies: **UFB 9** + **Radiosity flushes 8** + **IVGrade
  copy 1** + **SMAA scene 1** + **SMAA history 1** = **~20–21 per frame**
  (each 1920×1080 read + 2048×2048-row write; Radiosity flushes and UFB copies
  each carry a camera End/Begin flip).
- Camera End/Begin flips (`RwCameraEndUpdate/BeginUpdate` or
  `guardedCameraSwap` / `cameraScope*`): UFB copies ~9 + Radiosity flush 8 +
  Radiosity swaps 8 + SMAA 3 + IVGrade 1 + SSAO span 1 ≈ **30 per frame**.
- Bottom line full-screen-equivalents of pixel work: **~40–55×** at 1080p,
  of which Radiosity alone is ~21×.

## 2. Low-res buffers in use

| Buffer | Size / fmt | File:line |
|--------|-----------|-----------|
| SSAO quarter ping-pong ×2 + blur temp | 480×270 | `postfx_ssao.cpp` InitSSAOOverhaulResources (~200-264), `postfx_ssao_overhaul.cpp:25-28,159-161` |
| Quarter depth prepass RT (R32F) + DS (D24X8) | 480×270 | `depthPrepass.cpp:50-62`, log `[DepthPrepass] quarter-res depth 480x270 ... fmt=114` |
| Bloom mips 0..3 | 960×540, 480×270, 240×135, 120×67, A16B16G16R16F | `postfx_newfx.cpp:520-548`; log `[FX][res] bloom_mip created` 02:14:43.891-893 |
| Radiosity work buffer | **2048×2048** (= padded FB, 2.1× screen pixels) | `postfx_radiosity.cpp:135-151`, log `work=2048x2048 fb=2048x2048` |
| DOF half-res CoC/Bokeh/Tent | not allocated (DOF off) | `postfx_newfx.cpp:505-518` |
| Luma measure 8×8 / adapt 1×1 ×2 | not allocated (auto-exposure off) | `postfx_luminance.cpp:196-245` |

## 3. Per-frame allocations / locks / readbacks

| Item | Cadence | File:line | Evidence |
|------|---------|-----------|----------|
| `FxPostWfSampleRT0`: `CreateOffscreenPlainSurface(1920×1080 SYSTEMMEM)` + `GetRenderTargetData` + `LockRect` + Release, at entry | every 30th in-world frame (`FxWhiteFrameDue`; needClamp because `bloomEnable=1`) | `postfx_receipts.cpp:453-470`, `postfx_colourfilter_switch.cpp:94-103`, `postfx_wfreceipt.cpp:57-152` | 3 full-res stalls per due frame |
| Same, tonemap-input sample | every due frame | `postfx_colourfilter_modern.cpp:713`, `postfx_wfreceipt.cpp:169-174` | debug-only ([WhiteFrame] `in`), not needed for bloom clamp |
| Same, `[WfStage]` stage samples | every due frame while `s_wfStageEmitted < 16` | `postfx_wfreceipt.cpp:212-231` | log lines 2793-2804 (11 stages at 02:14:43.984) and 3877-3881 (5 at 02:14:56.793) = 16 budget reached; 2 due frames × ~12 back-to-back readbacks |
| Same, exit sample (`FxPostWfReceiptExit`) | **every due frame forever** (no budget gate) | `postfx_wfreceipt.cpp:269-307`, `postfx_colourfilter_switch.cpp:564-565` | debug-only ([WhiteFrame]/[WfStage] emit) |
| `[BloomInfo]` receipt | cutscene + 2 s throttle | `postfx_wfreceipt.cpp:314-332` | log 2 lines (02:14:23.299, 02:14:33.286) |
| `ValidateSSAOOutput` readback | first 3 frames after SSAO output raster (re)create, then off (unless `postfxDumpDebug`) | `postfx_ssao.cpp:295-354`, called `postfx_ssao_overhaul.cpp:511` | log `composite: ... aoOk=1` |
| `LumAuditReadback` (8×8 + 1×1×2) | only when auto exposure on | `postfx_luminance.cpp:73-153,624-644` | NOT taken (tonemapAutoExposure=0) |
| `FxPostBloomMipMax` (up to 4 mip readbacks) | only when a `[WhiteFrame]` line is emitted | `postfx_fx_helpers.cpp:123-140`, `postfx_wfreceipt.cpp:289` | none in log |
| Per-readback surface alloc/free | every readback | `postfx_wfreceipt.cpp:92-94`, `postfx_receipts.cpp:51-53`, `postfx_ssao.cpp:316-318` | 4 full-res system surfaces per due frame |
| Steady-state heap allocs | none found in hot path | — | — |

Logging itself: `[LogVol] 94.843s lines=6454 ... linesPerSec=68` (write-through
to file under a lock). Not per-frame stalls but noticeable CPU on slow frames
(PBRBuilding/SfFlush/LegacySync dominate the 68 lines/s).

## 4. Redundant copies (cameraRT / frontbuffer / temp)

- **`UpdateFrontBuffer()`** (`postfx_frontbuffer.cpp:184-287`): blits camera
  1920×1080 into padded front buffer 2048×2048 and flips camera End/Begin
  (`:134-182`). 15–16 calls per frame; 9 copies + 6 coalesced per log
  (`[PostFX] UpdateFrontBuffer: 9 copies, 6 coalesced`, 02:14:50.491,
  02:15:00.637, 02:15:10.647). Call sites: `postfx_colourfilter_switch.cpp:330,
  340,478,490,536`; `postfx_colourfilter_dispatch.cpp:73` (redundant with the
  FX-group exit at `:340` — coalesced); `postfx_colourfilter_modern.cpp:185`;
  `postfx_fx_post.cpp:135,191,232`; `postfx_ivgrade_draw.cpp:455`;
  `postfx_temporal.cpp:1095,1334`; `postfx_atmos.cpp:161,416,588`.
  Root cause: `colorfilterVerts` are a hardcoded 2048² quad and the padded FB
  is both the sampler source and camera-raster destination, so every pass that
  writes the camera raster is followed by a padded-FB resync copy.
- **Radiosity flushes**: 2 × `RadiosityFlushToFrontBuffer()` per iteration ×
  4 = **8** full-frame blits (`postfx_radiosity.cpp:380,386`), each with
  `cameraScopeSuspend` + End/Begin (`:53-71`); these sit outside the UFB
  coalescing window so they never coalesce.
- **IVGrade**: private 1920×1080 copy camera→`s_ivGradeRas` (`postfx_ivgrade_draw.cpp:288-341`)
  then `UpdateFrontBuffer()` at `:455`.
- **SMAA**: scene copy camera→`g_smaaSceneRaster` (`postfx_smaa_pass.cpp:308-326`)
  and history save camera→`g_smaaPrevFrameRaster` (`:867-895`) = 2 full-frame
  copies + camera suspends.
- **Radiosity work buffer** is sized to the padded FB (2048×2048) so the 8
  blur passes shade 4.19 MP per pass vs 2.07 MP for the real screen.

## 5. Shader binds / state save/restores per frame

- Each `FxPassToRT` (`postfx_fx_passes.cpp:42-282`) per call: `SaveRawGeomStates`
  (9 GetRenderState), GetRenderTarget/Release, GetDepthStencilSurface/Release,
  GetViewport, GetScissorRect ×2, GetRenderState(SCISSORTESTENABLE),
  SetRenderTarget + DS/viewport, `FxSaveDepthState` (ZState save),
  `FxProfileFullscreenPass` (ZState/ZFUNC + scissor + ~10 RwRenderStateSet +
  ~7 raw D3D writes), up to 8 GetSamplerState + raw sampler writes, then
  cleanup + `RestoreRawGeomStates` + `FxRestoreDepthState` (ZState restore +
  two more GetRenderState drift checks) = ~40–60 D3D9 Get/Set calls per pass.
  8 calls per frame (bloom chain) plus 2 `FxFramePass` (CA, grain).
- `FxFramePass` (`postfx_fx_passes.cpp:293-493`) does the same for CA/grain.
- `ColourFilter_Modern` (`postfx_colourfilter_modern.cpp:81-89,658-677,723-774`):
  5 scissor/sampler Get, `GetPixelShaderConstantF` + restore loop, raw
  `SetTexture(0/1/2,NULL)` + `RwD3D9SetPixelShader(NULL)` +
  `RwD3D9SetVertexShader(NULL)` every frame; final `_rwD3D9RenderStateFlushCache`.
- `DrawHeightFog` (`postfx_atmos.cpp:256-276,379-382`): saves/restores 9 PS
  constants (`GetPixelShaderConstantF(0..8)` + 9 uploads) and 8 raw geom
  states per frame; `DrawGodRays` (`:650,688,753-754`) saves/restores 8 PS
  constants; `DrawMotionBlur` (`postfx_temporal.cpp:1099-1129,1313-1316`)
  saves/restores 8 PS constants + sampler snapshot for s1/s2. These constants
  are overwritten again by the very next pass, so the save/restore round-trip
  is pure overhead (each `GetPixelShaderConstantF`/GetRenderState is a driver
  state read).
- `DrawSMAA` (`postfx_smaa_pass.cpp:34-90` SmaaStateGuard): 20
  `GetSamplerState` + 20 `SetSamplerState` on exit, plus
  `SaveRawGeomStates`/`ImmediateModeRenderStates*` and 8 guarded RT switches;
  `smaa.cpp:240-300` binds velocity/depth/prev frame raw and restores them.
- `DrawSSAO_Overhaul` (`postfx_ssao_overhaul.cpp:103-118,547-566`): 5 PS consts
  + 14 sampler Get + 14 sampler Set + 7-stage texture unbind +
  `RwD3D9SetTexture(NULL,s)` ×7.
- `DrawIVGrade` does `_rwD3D9RenderStateFlushCache()` twice per frame
  (`postfx_ivgrade_draw.cpp:380`, plus modern `:32,:754`).
- `DrawVelocityBuffer` snapshot/restore of 10 PS constants, 6 sampler states,
  raw geom, RT + Clear full-res every frame.

## 6. WfStage / luminance / probe readback stalls

- `FxWhiteFrameDue` (`postfx_receipts.cpp:453-470`): fires when
  `postfxDumpDebug != 0` OR (`bloomEnable != 0 && !IsGameInMenuOrPaused()`).
  Live INI: `bloomEnable=1`, `postfxDumpDebug=0` → fires every 30th in-world
  frame (8 in cutscene, but cutscene sets `IsGameInMenuOrPaused` → needClamp
  false → **zero due frames during cutscene/menu**; confirmed: no `[WfStage]`
  lines at 02:14:23/33, first at 02:14:43.984 in-world).
- Per due frame in gameplay: **entry** sample (`ColourFilter_switch.cpp:102`),
  **tonemap-input** sample (`ColourFilter_Modern.cpp:713`), **exit** sample
  (`ColourFilter_switch.cpp:564-565`) = 3 full-res `GetRenderTargetData`
  stalls per 30 frames for the whole session; plus **11–12 stage samples**
  per due frame until the `FX_PFW_WF_STAGE_MAX=16` line budget is spent
  (log: 11 at 02:14:43.984, 5 at 02:14:56.793 → budget exhausted, then
  stage readbacks stop at `postfx_wfreceipt.cpp:218-219`).
- Only the **entry** sample feeds a non-debug consumer
  (`FxPostEntryFrameIsWhite` → `DrawBloom` input clamp, `postfx_fx_post.cpp:129`).
  The tonemap-input and exit samples feed only `[WhiteFrame]`/`[WfStage]`
  debug lines — both gated behind `postfxDumpDebug=0` in every shipped run.
- Luminance readback (`LumAuditReadback`, `postfx_luminance.cpp:624-644`):
  auto-exposure path only; `tonemapAutoExposure=0` → never runs (no
  `[LumAudit]` lines in log).
- `ValidateSSAOOutput`: bounded to 3 after AO output create — no steady-state
  stall (comment `postfx_ssao.cpp:287-293`).
- `[WhiteFrame]` bloom-mip readbacks (`FxPostBloomMipMax`): only when a
  `[WhiteFrame]` line emits — none in this log.

## 7. Passes that run when disabled / identity / gated wrongly

1. **Radiosity in cutscenes/menus**: `Radiosity_shader` has no
   `IsGameInMenuOrPaused` check (`postfx_radiosity.cpp:107-120`). Log at
   02:14:23.308 and 02:14:33.309 (cutscene=1) shows `[RadAOC] ... workRas=2048x2048`
   + `[RadOut] ... iter=4`: full 4-iteration radiosity while every other
   world postfx pass is skipped. Also two game hook sites (`main.cpp:727-728`,
   `0x704D5D` and `0x704FB3`) — confirm only one fires per frame (throttled log
   cannot count); if both execute in a frame the cost doubles.
2. **CopyDepthToPrev in menus/cutscenes**: `DepthHistoryHasConsumer()`
   (`postfx_temporal.cpp:261-284`) returns true from `ssaoBlurPasses>0` even
   though `DrawSSAO_Overhaul` bails on `IsGameInMenuOrPaused` (`:53`) and
   `DrawSMAA` Pass 3 is gated off in menu (`smaa_pass.cpp:666`). Log
   `[SMAAHist] pass3 ... copyFrame=57339` at 02:14:33.281 (cutscene) — the
   full-res depth copy runs during cutscenes.
3. **SMAA in menus/cutscenes**: no `IsGameInMenuOrPaused` gate at
   `postfx_smaa_pass.cpp:93`. Log line 857 (`entering SMAA` in menu,
   02:14:20.403) and 02:14:23.289 (cutscene): 4 full-res passes + 2 copies +
   2–3 camera suspends run on paused/cutscene frames (Pass 3 temporal falls
   back to the spatial copy path).
4. **Quarter-res depth prepass driven by `heightFogEnable`**:
   `QuarterDepth_ConfigOn()` = `depthPrepassEnable || heightFogEnable`
   (`depthPrepass.cpp:461-464`) and building callback gate
   `buildingPipe.cpp:4498`. INI: `depthPrepassEnable=0`, `heightFogEnable=1`,
   yet HeightFog never samples depth (`postfx_atmos.cpp:20-24,138-145`,
   log `[HeightFog] depth src=none ... n=1/64`). The prepass is still needed
   as the depth source for SSAO/velocity/SMBA/MB (INTZ hook removed), but the
   gate is misleading and the implementation runs `QuarterDepth_Begin/End`
   **per PBR building mesh** (`depthPrepass.cpp:466-700`: ~12 GetRenderState,
   ~12 SetRenderState, RT+DS swap, viewport, 3 PS const Get+Set) plus a second
   draw per mesh.
5. **Octet of full-res passes with tiny config values still live**: CA
   (intensity 0.02) and Grain (0.015) are each a full-screen pass plus UFB
   copies; IVGrade runs desat/vignette/bloom after the tonemap even though the
   tonemap already stripped exposure/gamma (`IVGradeEffectiveMask`).
6. Correctly skipped (no action): SunShafts/DOF/FXAA/normal/pipeChain/YCbCr/
   auto-exposure/SSS/DebugMenu overlays; motion blur deadzone (`[MBOut]
   drew=0 reason=speed_ramp_low`); GodRays off-screen skip; height fog interior
   skip; `DumpCurrentRT`/probes under `postfxDumpDebug=0`.

## 8. Ranked optimization list (file:line, expected savings, risk)

Estimates are derived from pass/tap pixel counts and call counts in the log,
not from GPU timers.

| Rank | Change | File:line | Expected GPU / CPU savings | Risk |
|------|--------|-----------|----------------------------|------|
| 1 | **Cut `radiosityRenderPasses` from 4 to 1 (or 2)** — `iterations = renderPasses`; live INI `radiosityRenderPasses=4`. Immediate config-only fix; also consider a code clamp to 2. | `postfx_radiosity.cpp:249-252`, INI `radiosityRenderPasses` | Removes 3/4 of Radiosity: 6 of 8 2048² 5-tap blurs (~126M texel reads), 6 of 8 full-frame flushes (~98 MB), 3 of 4 composites, 6 camera swaps + 6 flush flips + 6 camera End/Begin → **~15–18 full-res-equivalent passes saved** (largest single win, likely the biggest postfx item by far) | Low code risk (existing INI knob; look changes: additive accumulation weight/falloff). Visual check recommended. |
| 2 | **Gate Radiosity on `IsGameInMenuOrPaused()`** (like Bloom/SSAO/MB/IVGrade) so cutscenes/menus don't run 4 iterations. | `postfx_radiosity.cpp:107-120` | Removes ~20 screen-equivalents + 8 flushes per cutscene/menu frame (explains part of the 190→? cutscene budget; cutscene fps is high but this is pure waste) | Low: radiosity-only look in cutscenes; verify no visual dependency. |
| 3 | **Stop the debug-only full-res readbacks**: gate `FxPostWfTonemapInputSample` and the exit sample (and `FxPostWfReceiptExit`) on `postfxDumpDebug`, keep only the entry sample for the bloom clamp; reuse a cached SYSTEMMEM surface instead of `CreateOffscreenPlainSurface` every call; make stage sampling run only when `postfxDumpDebug` (the 16-line budget is already exhausted at 02:14:56). | `postfx_wfreceipt.cpp:57-152,169-174,212-231,269-307`; `postfx_colourfilter_modern.cpp:713`; `postfx_colourfilter_switch.cpp:564-565` | Removes 2 of 3 full-res `GetRenderTargetData`/`LockRect` stalls every 30 frames (~6.7% of frames get a multi-ms pipeline stall) + the 4 full-res system-surface alloc/free per due frame; keeps the white-frame bloom clamp intact | Low: diagnostics receipts only (debug runs with `postfxDumpDebug=1` unchanged); test with debug on. |
| 4 | **Eliminate front-buffer copy ping-pong**: fewer `UpdateFrontBuffer()` sync points — e.g. chain CA+Grain into one pass (or have FxFramePass sample the camera raster / keep s0 bound across consecutive camera-RT passes), drop the redundant UFB at `postfx_colourfilter_dispatch.cpp:73`, skip UFB between Grain exit and IVGrade when nothing sampled the FB, and merge `UpdateFrontBuffer` calls in the lens group. | `postfx_frontbuffer.cpp:184-287`; call sites `postfx_colourfilter_switch.cpp:330,340,478,490,536`; `postfx_colourfilter_dispatch.cpp:73`; `postfx_colourfilter_modern.cpp:185`; `postfx_fx_post.cpp:135,191,232`; `postfx_ivgrade_draw.cpp:455`; `postfx_temporal.cpp:1095,1334`; `postfx_atmos.cpp:161,416,588` | Each copy removed = 8.3 MB read + 8.3 MB write + 1 camera End/Begin flip. Removing 4–5 of the 9 copies ≈ **70–85 MB/frame** and 4–5 flips (≈5–10% of postfx bandwidth + CPU state churn) | Medium-High: every pass's UV domain depends on FB vs camera raster (documented whiteout/feedback history); needs staged A/B with `postfxDumpDebug` receipts. |
| 5 | **Radiosity buffer/shading size**: size work buffer to camera raster (1920×1080) or reduce blur target; skip per-iteration camera swaps by using one camera span. | `postfx_radiosity.cpp:135-151,344-396` | 2.1× fewer pixels per blur pass (2048²→1920×1080) if safe; removing per-iteration End/Begin swaps removes 8 flips | Medium: colorfilterVerts 2048² quad UV assumptions + FB remap (see `aoUvScale` code) — needs UV rework and visual diff. |
| 6 | **SMAA**: gate `DrawSMAA` on `IsGameInMenuOrPaused()`; optionally lower the hardcoded HIGH preset to MEDIUM (search steps 16→8) or prefer FXAA3 (1 pass, currently off) during heavy scenes. | `postfx_smaa_pass.cpp:93,98-106,412-414`; `postfx_finaleffects.cpp:57-74` | Menu/cutscene: 4 full-res passes + 2 copies removed. Preset MEDIUM: BlendWeight search cost roughly halves on edge pixels (full-res multi-tap). FXAA swap: ~4 passes+copies → 1 pass | Low to gate menu/cutscene; Medium for preset/AA quality change. |
| 7 | **Decouple depth-prepass from `heightFogEnable` and reduce per-mesh prepass churn**: make the gate = depth consumers (SSAO/SMAA/MB), and batch the prepass by binding the quarter RT once per frame instead of per mesh (or skip prepass when only height fog needs depth — it doesn't). | `depthPrepass.cpp:461-464,466-700`; `buildingPipe.cpp:4497-4506`; `postfx_depth.cpp:209-243` | Per PBR building mesh saves ~24 Get/SetRenderState + RT/DS/viewport switch + a second draw call; hundreds of meshes/frame in the city → large CPU/driver/world-draw saving (also removes the misleading `heightFogEnable` coupling) | Medium: moving the prepass outside per-mesh draw needs a second world pass or per-frame mesh list; keep SSAO/velocity/SMAA depth alive. |
| 8 | **Gate `CopyDepthToPrev` on `IsGameInMenuOrPaused()`** (mirror SSAO/SMAA gates) so paused/cutscene frames don't run the full-res depth copy. | `postfx_temporal.cpp:286-308` (`DepthHistoryHasConsumer` `:261-284`) | 1 full-res pass + state save/restore + RT swap per cutscene/menu frame | Low. |
| 9 | **Trim redundant PS-constant/sampler save-restore round-trips** in HeightFog/GodRays/MotionBlur/SMAA/SSAO (the next pass overwrites the same bank; `GetPixelShaderConstantF`/`GetRenderState`/`GetSamplerState` are driver state reads). Cache scissor/RT/DS once per frame. | `postfx_atmos.cpp:256-276,650,688,753-754`; `postfx_temporal.cpp:1099-1129,1313-1316`; `postfx_smaa_pass.cpp:34-90`; `postfx_ssao_overhaul.cpp:103-118,547-566`; `postfx_fx_passes.cpp:42-282` | ~300–600 D3D9 Get/Set calls/frame + per-pass state churn reduced → ~0.5–2 ms CPU/frame on slow CPUs | Medium: state-contract hardening was added after real whiteout/bleed bugs; reduce only with regression tests. |
| 10 | **GodRays tap budget**: lower `godRaysNumSamples` 20→8/10 and gate on `sunVis`/window. | `postfx_atmos.cpp:560-564`; `GodRays.hlsl:95` | ~60% of a 20-tap full-res ray march on frames where the sun is on-screen (log `[GodRaysOut] mode=draw c2=(20)` at 02:14:44.026) | Low: ray quality/shape only. |
| 11 | **Fold HeightFog into tonemap/IVGrade or run it before the padded-FB resync**; at 0.00018/m maxFog 0.15 it is subtle yet costs 1 full-res pass + 2 UFB copies. | `postfx_atmos.cpp:161,374,416`; `postfx_colourfilter_switch.cpp:520-527` | 1 full-res pass + up to 2 copies per frame | Medium-High: visual parity (analytic ray fog math). |
| 12 | **Minor**: skip the full-res SSAO output Clear when upsample writes every pixel (fail-open clear safety only); `ssaoBlurPasses` 2→1 saves 2 quarter-res 9-tap passes; drop `s_ivGradeRas` copy by letting IVGrade sample the FB with the same UV remap as HeightFog/GodRays; bloom pyramid 4 mips is near-zero output at `bloomThreshold=1.25` on an 8-bit FB (0..1) — consider 2–3 mips or LDR-correct threshold. | `postfx_ssao_overhaul.cpp:440`; `postfx_ivgrade_draw.cpp:288-341`; `postfx_fx_post.cpp:96-108`; `postfx_fx_passes.cpp:705-711` comment ("linear HDR space") vs 8-bit FB | Small (1–3 screen-equivalents total) | Low-Medium (visual QA). |

## 9. Unfinished BP postfx shader edits (DOFChain / ColorFilter_CrossMix)

- `shaders/ps/DOFChain.hlsl` (mtime 02:10, **untracked** in git) +
  `resources/cso/DOF_CoC.cso`, `DOF_Bokeh.cso`, `DOF_Tent.cso`,
  `DOF_Combine.cso` rebuilt 02:10, embedded in the 02:11 `skygfx.asi` that this
  run loaded. Per-frame impact **zero** in this run: `dofEnable=0` →
  `DrawDOF` returns at `postfx_fx_passes.cpp:586` before any RT creation
  (no `dof_coc` create in log; `FxEnsureDofRTs` never called). If DOF is
  enabled later: 4 passes (3 × 960×540 + 1 full-res combine) with a
  **16-tap golden-angle bokeh** (`DOFChain.hlsl` `#define BOKEH_TAPS 16`) —
  moderate cost, half-res. Also 4 unused `IDirect3DPixelShader9` handles are
  loaded at startup (`FxLoadShaders`, `postfx_newfx.cpp:95-118`).
- `shaders/ps/ColorFilter_CrossMix.hlsl` (mtime 02:08, **modified** in git,
  large BP-vignette/guards rewrite) + `ColorFilter_CrossMix.cso` rebuilt 02:10
  and `resources/Resource.rc:51` re-enabled (`NB1 re-enabled: makePS 1191`).
  `pipeline_shaders.cpp:479` loads the handle once per session; **no dispatch
  site binds `ColorFilter_CrossMix`** (grep of `src/` outside
  `pipeline_shaders.cpp`/`shader_variants.cpp` finds no consumer) → no
  per-frame perf cost today, but the shader is dead-weight VRAM/handle and an
  uncommitted edit that would become a full-screen pass with multiple `pow()`
  if ever wired. Recommend: commit or revert before the next build; keep it
  out of the live dispatch until validated.
- Working-tree shader diffs vs embedded CSO timestamps are otherwise
  consistent (`HeightFog.hlsl` 23:32 → `.cso` 23:33; `GodRays`,
  `MotionBlur_Burnout`, `SMAA_Temporal` `.hlsl`/`.cso` both 12-24 11:16;
  `BloomPyramid.hlsl` 12-23 17:34 → bloom CSOs 12-23 17:34; `TonemapLUT`/.cso
  00:38; `TemporalCommon.hlsli` present and included by
  `SMAA_Temporal.hlsl:21`).

## 10. Bottom line

1. Config-only quick win: `radiosityRenderPasses=4 → 1` (or 2) removes
   ~75% of the single largest postfx cost (item 1).
2. Gate Radiosity + CopyDepthToPrev + SMAA behind `IsGameInMenuOrPaused()`
   (items 2, 6, 8) to stop paying for them on cutscene/menu frames.
3. Make the `[WfStage]` readbacks debug-only and cache the readback surface
   (item 3) — removes periodic full-res pipeline stalls every 30 frames.
4. The remaining structural cost is the FB↔camera ping-pong (9 copies / 16 UFB
   calls, ~30 camera End/Begin flips/frame) and per-mesh depth prepass state
   churn; both are medium/high-risk but the only way to move the postfx
   budget below the current ~50 screen-equivalents/frame.

Fix type: audit | Duration: 2026-12-26T02:23:06Z | Files: docs/reports/postfx-perf-audit.md
