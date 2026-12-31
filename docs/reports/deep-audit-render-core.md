# Deep-audit DA2 — render core (postfx / pipelinecommon / statecontract)

Date: 2026-12-20 · Lane: DA2 · Mode: read-only audit (no code changed)
Files read in full:

- `src/render/pipelinecommon.cpp` (2192 lines)
- `src/render/statecontract.cpp` (440) / `statecontract.h` (130)
- `src/render/postfx.cpp` (9796) / `postfx.h` (49)

Cross-references used only to confirm connections: `shadowContract.cpp`,
`postfx_temporal.cpp`, `skygfx.h`, `main.cpp`, `debugmenu_ui.cpp`,
`premake5.lua` (targeted greps / short reads, not audited).

Method: every claim below is tied to file:line evidence in the audited set.
No issue is listed from memory or from another tree. "Unverified" marks the few
places where a shader (outside the audited set) could compensate for a C++
finding; those are flagged, not asserted as bugs.

---

## 1. Top 10 issues, ranked

Ranking = correctness first, then crash risk, then perf, then architecture.
Class tags: **[C]** correctness · **[X]** crash risk · **[P]** perf ·
**[A]** architecture · **[T]** toggleability.

### #1 [C] `FxFramePass` writes the camera raster without `UFB_MarkCameraDirty()`

Evidence: `postfx.cpp:4330-4392` (the draw at :4371; no mark anywhere in the
function). Contract it violates: `postfx.cpp:1204-1214` and `:5115-5117`
("every camera-raster write must call UFB_MarkCameraDirty()"), enforced by the
skip test at `:1277-1285`. Contrast `DrawFXAA3`, which calls it right after the
same helper: `:4733-4734`.

Concrete trace (all inside the UFB window opened at `:5117`):
`:5127` copy → `DrawSunShafts` writes camera (`:4446`, no mark) → `DrawDOF`
combine writes camera (`:4529`, no mark) → `DrawBloom` composite writes camera
(`:4617`, no mark) → `:5137` copy **skipped** (generation unchanged) → Modern
path `:5242` copy **skipped** → `ColourFilter_Modern` grades the *stale* front
buffer (`:2419`) and overwrites the camera with it. Net: sun shafts, DOF and
bloom output are discarded whenever a colour filter runs after the group.
Same for the lens group: `:5283` copy → CA + grain write camera
(`:4653`,`:4689`, no marks) → `:5291` copy skipped, so CA/grain never reach the
front buffer for later FB consumers (height fog, SSS).

### #2 [C] SSAO history is marked valid even when no SSAO pass ran

Evidence: `postfx.cpp:6638` (`spanOk` = camera span begun), `:6645`
(`temporalOk = spanOk`), `:6710`, `:6804` (`upOk = spanOk && ...`), then
`:6926-6928` unconditionally flips `g_ssaoFrameIndex` and sets
`g_ssaoHistoryValid = true`. If `cameraScopeBegin` failed, every draw was
skipped but the next frame still reads the other quarter raster as history
(`:6659`, blend weight gated by `g_ssaoHistoryValid` at `:6693`) → ghosting from
a never-written history buffer.

### #3 [X] Fault-path restores can run unbalanced (depth hook / immediate-mode)

Evidence:
- `DrawNormalBufferToTexture`: `DepthHook_Suspend()` at `:7474` inside `__try`,
  but `DepthHook_Restore()` is called unconditionally in `__except` (`:7515`).
  `ImmediateModeRenderStatesStore()` is at `:7482` inside the `__try`, while
  `ImmediateModeRenderStatesReStore()` at `:7519` runs after the block on both
  paths → a fault before the Store is followed by a ReStore with no matching
  Store.
- `DrawHeightFog`: `DepthHook_Suspend()` at `:9257`, unconditional
  `DepthHook_Restore()` in `__except` at `:9389`. It tracks `imStored` (`:9248`,
  `:9261`, `:9390`) but has no `depthSuspended` flag.
- The documented-correct pattern is `DrawSSAO` (`:6298-6302`, `:6507-6509`):
  `DepthHook_Restore` is a counted pair; an extra Restore closes an outer
  pass's window (envmap sphere span).

### #4 [X] `DrawIVGrade` flips the camera with no fault fence

Evidence: `postfx.cpp:3730-3734` — `RwCameraEndUpdate` → `RwRasterRenderFast`
→ `RwCameraBeginUpdate`, no `__try/__finally`. If the blit faults the camera is
stranded ended for the rest of the frame. The same operation everywhere else is
fenced: `UpdateFrontWindow` equivalent `:1291-1310` (`__finally`, volatile
`ctxPushed`), `RadiosityFlushToFrontBuffer` `:1830-1840`, `cameraScope*`
`:132-258`.

### #5 [C] `FxFramePass` samples camera-sized inputs with padded-FB UVs

Evidence: `:4352` binds s0 = `pRasterFrontBuffer`, but s1/s2 are camera- or
half-res scratch textures (`g_fxDofTentTex`/`g_fxDofCoCTex` at `:4529`,
`g_fxBloomTex[0]` at `:4617`) while the quad is `colorfilterVerts`
(`:4371`) — a hardcoded 2048² quad whose visible window spans only
UV 0..0.9375 × 0..0.5273 at 1080p. The exact failure class is documented and
fixed for SMAA: `:504-512` ("spatially compressed vs the current frame →
ghosting/doubling", "edge taps off by 1.9× vertically"). HeightFog handles it
explicitly by uploading an FB→screen scale (`c3`, `:9306-9315`). Whether the
DOF/bloom shaders compensate internally is not verifiable from the audited set
("unverified"). The GodRays pass has the same shape: sun UV computed in screen
space (`:9506`) but drawn on the padded quad (`:9531`).

### #6 [C] `CaptureScreenSize` trusts any camera raster

Evidence: `:748-754` copies `camRas->width/height` with no validation. Call
sites: `:4917` (ColourFilter_switch) and `:7757` (DrawPipeChain). The cache
exists precisely because the live read can report a transient 2048×1024
(`:718-744`), and that transient is exactly what would poison it. The sibling
authority `SmaaGetTrustedScreenSize` already validates against `RsGlobal`
(`:645-657`). Consumers of the cache: `:7045` (IBL), `:7592` (classify),
`:1458` (VCS quad), `:1884` (radiosity), `:3679` (IV grade), `:4713` (FXAA3),
`:4631` (CA).

### #7 [C] `GetPipeChainTexture` never recreates on resolution change

Evidence: `:7322-7343` returns `*tex` immediately if non-NULL; no size tracking.
Contrast `GetIBLTexture` self-heal `:7061-7072` and `GetNormalBufferTexture`
`:7269-7280`. After a resolution change the two ping-pong RTs keep the old
size while passes 1-2 render at the new screen viewport and pass 3 samples with
screen UVs → partial coverage / stretched reads for the whole chain. (Device
Reset releases them, `:5709-5712`; a resolution change does not.)

### #8 [P] `stateTxnEnd` flushes the RW driver cache per state

Evidence: `statecontract.cpp:313-327`; `_rwD3D9RenderStateFlushCache()` at
`:322` sits inside the `for(i < SC_BASE_COUNT)` loop → up to 14 flushes per span
(each walks the driver's dirty list). The documented invariant is only
"L2 committed before the L3 pin" (`statecontract.cpp:28-35`), which one flush
after the L2 loop and before a second L3 loop preserves exactly.

### #9 [T] Sun shafts can never run: exposure is a hard 0 constant

Evidence: `:3976` `kSunShaftsExposure = 0.0f` ("EYE-GATE: 0 = visually OFF"),
`:4418-4424` returns whenever it is ≤ 0. The config key exists and the group
calls the pass (`:4412`, `:5131`), so `sunShaftsEnable=1` is a no-op switch.

### #10 [A] The D3D↔RW twin mapping exists twice

Evidence: `pipeDeviceStateSet` switch `pipelinecommon.cpp:1441-1508` vs
`scRwTwinValue` `statecontract.cpp:359-396`; the header itself warns that two
copies drift by construction (`statecontract.h:22-28`). A third partial copy of
the cull mapping lives in `pipeForceCullMode` (`:1571-1597`).

### Runner-ups (below the cut, same evidence standard)

- **R1 [C]** `rgb1.red *= config->rgb1Mult` etc. on `uint8` with no clamp:
  `postfx.cpp:5103-5109` wraps modulo 256 if a multiplier > 1.
- **R2 [X]** `DumpRasterToBMP` uses a fixed `BYTE row[4096*3]` stack buffer
  indexed by the surface width: `:433-440` overflows for widths > 4096
  (`postfxDumpDebug`-gated, but the code path is reachable on 4K+).
- **R3 [C]** `Colorcycle::Initialise` loop bounds do not match the array shape
  `Grade[24][NUMWEATHERS=23]`: `:9729-9743` writes `[j<8][i<24]`, so `[7][23]`
  aliases `[8][0]` and hours 8..23 are never initialised. Related:
  `:9719` indexes the 24-hour table with `tunnelWeather % NUMHOURS` (8).
- **R4 [C]** `DrawGodRays` sun UV is screen-space while the draw uses
  `colorfilterVerts`: `:9506` vs `:9531` (same class as #5).
- **R5 [C]** `PipeChain_ClassifyEnd` restores the raw device from RW-cache
  values instead of a device snapshot: `:7703-7708` (the saved values come from
  `RwRenderStateGet`, `:7673-7675`, not `GetRenderState`).
- **R6 [C]** `postfxReportSummary` dereferences `config` unguarded
  (`:834-840`) while the same file uses `config ? ...` everywhere else.
- **R7 [A]** `CPostEffects::DrawSSAO` is dead: declared `skygfx.h:1019`,
  defined `postfx.cpp:6277`, zero callers in `src/` (the switch only dispatches
  the overhaul, `:4945-4950`). ~250 lines kept in parallel with
  `DrawSSAO_Overhaul`.
- **R8 [P]** `scCapture` performs three driver reads per column per span
  (`statecontract.cpp:270-290`).
- **R9 [C]** `ColourFilter_Mobile` selects `contrastPS` off a live `VK_F5`
  poll in the shipping path: `:2914-2917`.

---

## 2. Best fix per top-10 issue, and what must change together

1. **#1 UFB mark** — Add `UFB_MarkCameraDirty()` in `FxFramePass` right after
   `guardedIm2DRender` (`:4371`), one place covers all six consumers. Together:
   nothing else; the coalescer (`:1277-1285`) then behaves as documented. If
   the group-level copies at `:5137`/`:5291` are kept, they become real copies
   again (E2 below proposes removing them instead).
2. **#2 SSAO history** — `g_ssaoHistoryValid = spanOk && temporalOk;` and flip
   `g_ssaoFrameIndex` only on the same condition (`:6926-6928`). Together: the
   temporal blend gate at `:6693`; SMAA's `g_smaaHistoryValid` (`:9113`) and
   `g_prevDepthValid` (`postfx_temporal.cpp:250`) are the same pattern and
   already correct.
3. **#3 Unbalanced restores** — Hoist `depthSuspended` / `imStored` exactly as
   `DrawSSAO` does (`:6298-6302`) in `DrawNormalBufferToTexture` and
   `DrawHeightFog`, or move `Store()`/`Suspend()` before the `__try`. Together:
   `depthhook`'s suspend counter (`DepthHook_Suspend/Restore` callers in
   `postfx_temporal.cpp:204`, `postfx.cpp:4505`, `:6344`, `:6599`, `:7474`,
   `:7836`, `:8939`, `:9257`).
4. **#4 IV grade fence** — Wrap `:3730-3734` in the `volatile bool ctxPushed`
   `__try/__finally` idiom from `UpdateFrontBuffer` (`:1296-1310`), or reuse
   `CameraScope`. Together: the `UpdateFrontBuffer()` at `:3792` assumes the
   camera was re-begun.
5. **#5 UV space** — Either draw `s_ffQuad` sized to the camera raster when any
   camera-sized texture is bound, or upload an FB→screen scale per shader like
   HeightFog `c3` (`:9306-9315`). Together: DOF combine and bloom composite
   shader headers (not in this audit set) must be checked for an existing
   texel-size-based rescale before changing the C++ side.
6. **#6 Screen-size capture** — Validate `camRas` against `RsGlobal` (reuse
   the `SmaaGetTrustedScreenSize` logic, `:645-657`) before `CaptureScreenSize`
   updates the cache; otherwise keep the last value. Together: every consumer
   listed in #6, and `DrawPipeChain`'s second capture point (`:7757`).
7. **#7 PipeChain RTs** — Track `w/h` beside `g_pipeChainTexA/B` and
   release+recreate when they change (mirror `GetNormalBufferTexture`
   `:7269-7280`). Together: `g_pipeChainSurfA/B` and `ReleaseDefaultPoolResources`
   (`:5709-5712`).
8. **#8 Flush hoist** — In `stateTxnEnd`, do all L1/L2 restores in one loop,
   `_rwD3D9RenderStateFlushCache()` once, then all L3 pins in a second loop.
   Together: `shadowContract.cpp` spans (only caller today,
   `shadowContract.cpp:147`) and the stencil span (`:217`).
9. **#9 Sun shafts** — Make the exposure a config value (or restore the expIV
   non-zero value). Together: `FxGetSunScreenPos` (`:4144-4167`) and the
   additive `FxFramePass` path; note #1 must be fixed first or the pass's output
   is discarded anyway.
10. **#10 Twin mapping** — Extract one `pipeRwTwin(D3DRENDERSTATETYPE, DWORD,
    RwRenderState*, RwUInt32*)` (the union of `:1441-1508` and `:359-396`) and
    call it from both; have `pipeForceCullMode` use it too. Together:
    `statecontract.cpp` column tables (`kScL1`, `kScD3D`) stay the owner of the
    enum→D3D mapping; only the value normalisation dedupes.

---

## 3. Efficiency wins

- **E1 [P] Hoist raw-geom save/restore out of per-pass helpers.** `FxPassToRT`
  saves at `:4188-4189` and restores at `:4292-4293`; `FxFramePass` at
  `:4337-4338` / `:4388-4389`. A 6-mip bloom chain is ~12 passes → ~12 ×
  (9 `GetRenderState` + 9 RW-driver sets + 9 raw device sets + the forced
  on-state block `:3594-3616`). One save before the chain and one restore after
  is equivalent: no world draw runs between the passes.
- **E2 [P] Collapse the front-buffer copies around the FX/lens groups.** Each
  pass already syncs internally (`:4426`, `:4491`, `:4582`, `:4638`, `:4679`)
  and the groups add copies at `:5127`, `:5137`, `:5283`, `:5291` (and `:5242`
  right after). Each copy is an ~8 MP blit plus camera End/Begin. Keep one copy
  before and one after each group; let the passes assume the caller synced.
  (Do #1 first or the copies silently skip.)
- **E3 [P] Height fog reads back 8 PS constant registers per frame**
  (`GetPixelShaderConstantF`, `:9258`) purely to restore them. Re-uploading the
  known values (or saving only the registers the pass writes, c0-c5) avoids a
  driver read.
- **E4 [P] `pipeBindNoise` re-binds and re-uploads 4 constants on every call**
  (`pipelinecommon.cpp:951-983`) with no per-frame stamp; a `lastFrame` skip
  (same pattern as the IBL stamp, `:1286-1290`) removes the duplicate work when
  it is called more than once per frame.
- **E5 [P] `SMAATryInitRasters` begins/ends the scratch camera once per raster**
  (`:8134-8148`, plus VCS at `:8166-8177`). Init-only cost; batching the
  BeginUpdate across rasters would halve the driver churn. Low priority.
- **E6 [P] `ValidateSSAOOutput` readbacks** (`:6213-6274`) are full pipeline
  stalls, bounded to 3 per raster creation. Acceptable as shipped; keep the cap
  if the validation is ever re-enabled periodically (the comment records a past
  every-60-frame hitch, `:6208-6211`).
- **E7 [A] Dead `DrawSSAO`** (R7) costs maintenance and review time, not
  runtime; deleting it halves the SSAO surface to audit.

---

## 4. Legacy-path guarantee (every place a feature can alter vanilla when off)

- **L1 [C] `Im2dSetPixelShader_hook` is not a pass-through.** `:810-814`
  ignores the game's requested shader and binds `overrideIm2dPixelShader`,
  which is NULL outside our passes. The colour/alpha hooks are pass-throughs
  when no override is active (`:795-808`). Hook installed unconditionally at
  `:9568`. If any vanilla Im2D draw sets its own pixel shader, it is dropped
  with every feature off. (Whether vanilla does is outside this audit; the
  asymmetry with the other two hooks is the finding.)
- **L2 [X] Device Reset vtable patch is always installed.** `:4778-4824`,
  armed from `:4869-4871` and early via `:4853-4862`; no config gate. It calls
  our release path before chaining, so it changes Reset behaviour for the
  whole game process.
- **L3 [T] `derivePipelineFromPipes(config)` runs every frame** (`:4881`) and
  rewrites `pipeline`/`colorFilter`/`ivMode` from the pipes, so user config is
  not the user's after the first frame.
- **L4 [C] Colour-filter inputs are always converted.** Even for the vanilla PC
  filter, rgb values go through the PS2→PC soft compression and the
  `rgb1Mult`/`rgb2Mult` scaling (`:4998-5109`).
- **L5 [C] `RestoreRawGeomStates` exits with forced ON states, not the saved
  ones.** `:3594-3616` forces ZTEST/ZWRITE/FOG/VERTEXALPHA/ALPHATEST/ALPHABLEND
  TRUE on all three layers after restoring the snapshot. This is deliberate
  ("canonical on-state") but it means "save/restore" does not return the
  pre-pass state; ALPHABLEND off is not restorable.
- **L6 [P] All shaders are created at init regardless of config.**
  `CreateShaders` (`pipelinecommon.cpp:991-1146`) loads ~60 shaders even with
  every feature off (startup time + memory in the address space of a 32-bit
  process).
- **L7 [C] Sampler state is left behind.** `FxFramePass` restores stage 1/2
  textures but not the CLAMP/LINEAR sampler modes it set (`:4353-4366`); the
  policy is documented at `:2819-2820`. `FxPassToRT` does restore them
  (`:4295-4310`) — inconsistent. `RenderLumaPass` leaves stage-0 CLAMP/LINEAR
  (`:972-975`, `:996-997`).
- **L8 [T] Hotkeys are polled every frame** (`:4974`, `:4989`) even with all
  features off.

Self-gated calls that are *not* violations (verified): `DrawVelocityBuffer`
gates on `velocityBufferEnable` (`postfx_temporal.cpp:305-310`),
`CopyDepthToPrev` gates on its consumers (`:151-158`), the SSAO dispatch gates
at `:4945`, and `pipeApplyWorldBaseline` gates on `stateBaselineEnable`
(`:5505-5506`).

---

## 5. Toggleability gaps (features that cannot be turned off/on at will)

- **G1 [T] `s_smaaBroken` latch.** `:8457-8463`; only a resolution change
  (`:8438-8455`) or device reset (`:697`) clears it. Toggling `smaaEnable`
  off/on in the menu does not.
- **G2 [T] `s_fxLoadTried` one-shot.** `:3875-3881`; a failed first load is
  never retried until `FxResetShaderLatches` (`:3914-3930`), i.e. a Reset.
- **G3 [T] `s_fxFloatRT` latch.** `:4008`, `:4048-4051`; one failed float RT
  create downgrades every later FX RT to A8R8G8B8 for the session.
- **G4 [T] `s_ivGradePSFailed` latch.** `:3467`, `:3622-3635`; never reset by
  `OnDeviceReset` (`:5781-5809`). One transient failure disables the IV grade
  until restart.
- **G5 [T] `shadersCreated` latch.** `pipelinecommon.cpp:989-997`, `:1144`;
  main shader handles are never released or reloaded on device loss, while the
  FX handles are (`:3906-3929`, `:5795`). Asymmetric ownership of
  device-lifetime objects.
- **G6 [T] PBR forces the Modern colour filter.** `:5199-5200`; the
  `colorFilter` key is ignored whenever the pipes derive PBR (`:4881`).
- **G7 [T] `vcsTrails` forces the VCS filter** (`:5203-5207`) and makes the
  radiosity shader path unreachable (`:2057-2062`).
- **G8 [T] `colorFilterEnable=0` disables unrelated features.** The bypass
  returns at `:5195`, so IV grade, motion blur, height fog and god rays
  (`:5305`, `:5311`, `:5317`, `:5321`) never run while SSAO, SMAA, lens FX and
  SSS do.
- **G9 [T] `m_bRadiosityDebug` nonzero suppresses radiosity** (`:2070-2074`)
  and nothing in the mod can write it (comment says the game never does
  either) — no key to clear it.
- **G10 [T] SSAO has no fallback.** `:6529-6537`: without
  `SSAO_Temporal`/`SSAO_BilateralBlur`/`SSAO_Upsample` SSAO is off even if the
  base `SSAO` shader loaded, and `DrawSSAO` is unreachable (R7).
- **G11 [T] `TrackRaster` cap 8.** `:567-576` silently stops tracking; an
  untracked CAMERATEXTURE makes `RasterEnsureSurfaceReady` return false
  (`:614-631`) and SMAA self-skip forever.

---

## 6. Code placement (proposed moves only, no code changed)

- **P1 `pipelinecommon.cpp:65-336` → `ambient.cpp`.** The whole "Shared
  timecycle lighting" block (luminance, interior test, floor, night ceiling,
  frame cache, `GetTimecycleAmbient*`, dormant `UpdateTimecycleLighting`).
  Single responsibility; nothing in it touches device state.
- **P2 `pipelinecommon.cpp:340-676` → `transform.cpp`.** Matrix globals,
  `RwToD3DMatrix`, `MakeProjectionMatrix`, `transpose`, `pipeSyncDriverProjection`,
  `pipeGetComposedTransformMatrix`, `pipeGetCameraTransformMatrix`,
  `pipeGetWorldMatrix`, `pipeGetLeedsEnvMapMatrix`. Remove the hidden call-order
  dependency (`:586-599`) by returning the composed matrices from one entry.
- **P3 `pipelinecommon.cpp:704-852` → `lightupload.cpp`.** The eight
  `pipeUploadLight*` helpers are pure and file-independent.
- **P4 `pipelinecommon.cpp:1172-2192` → `pipestate.cpp`.** L1/L2/L3
  primitives, epoch, cull/alpha guards, shadow probe (or its own
  `diagnostics.cpp`), world baseline. `statecontract.cpp` then becomes the only
  owner of the twin mapping (#10).
- **P5 `pipelinecommon.cpp:854-1146` → `shaderload.cpp`.** `makePS`, `makeVS`,
  `CreateShaders`, `GetCloudsPS`, `GetTreeAlphaPS`.
- **P6 `postfx.cpp:27-258` → `postfx_utils.cpp`.** Guarded RT/texture/camera
  helpers and `CameraScope` (already shared by SSAO/SMAA/radiosity).
- **P7 `postfx.cpp:373-477` + `:6213-6274` → `debugdump.cpp`.** BMP dump,
  `DumpCurrentRT`, `ValidateSSAOOutput` (same readback idiom).
- **P8 `postfx.cpp:3795-4735` → `postfx_fx.cpp`.** FX shader table and the
  DOF/bloom/shafts/CA/grain/FXAA passes (`FxPassToRT`, `FxFramePass`,
  `FxProfileFullscreenPass`, RT ensure/release).
- **P9 `postfx.cpp` split of the remaining giants:**
  `:498-701` + `:8000-9143` → `postfx_smaa.cpp`; `:5509-6981` →
  `postfx_ssao.cpp` (delete or co-locate the dead `DrawSSAO` `:6277-6520`);
  `:7322-7998` → `postfx_pipechain.cpp`; `:7032-7255` → `ibl.cpp`;
  `:9601-9796` → `colorcycle.cpp`; the embedded IVGrade bytecode
  `:3231-3463` → a resource (`.cso` under `resources/`) or `ivgrade.cpp`.
- **P10 Doc fix, not a move:** `statecontract.h:12` says "Ships with NO
  callers yet", but `shadowContract.cpp:167` / `:217` already call
  `stateTxnBegin` / `stateTxnBeginCapture`. The header comment is stale and
  should be corrected in place.

---

## Counts by class

Items per section:

| Section | Items | Breakdown |
|---|---|---|
| Top 10 | 10 | correctness 5 · crash 2 · perf 1 · architecture 1 · toggleability 1 |
| Runner-ups | 9 | R1-R9: correctness 6 · crash 1 · perf 1 · architecture 1 |
| Efficiency | 7 | E1-E7 (all perf) |
| Legacy-path | 8 | L1-L8: correctness 4 · crash 1 · perf 1 · toggleability 2 |
| Toggleability | 11 | G1-G11 |
| Placement | 10 | P1-P10 |

Same items counted once each by class (the legacy-path row above is a
cross-cutting slice of the class counts, not an extra set):

| Class | Total |
|---|---|
| Correctness | 15 |
| Crash risk | 4 |
| Perf | 10 |
| Architecture | 2 |
| Toggleability | 14 |
| Placement | 10 |
| **All items** | **55** |

Top-10 summary: **correctness 5 · crash risk 2 · perf 1 · architecture 1 ·
toggleability 1**. Every entry is backed by file:line in the audited set; the
three "unverified" spots (#5 shader-side rescale, L1 vanilla Im2D shader use,
R5 pre-classify device state) are marked rather than asserted.

Fix type: audit | Duration: 20:14-20:27 UTC | Files: docs/reports/deep-audit-render-core.md
