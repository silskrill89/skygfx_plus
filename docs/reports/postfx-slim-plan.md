# postfx.cpp slim plan — split `src/render/postfx.cpp` into role TUs

**Snapshot: 2026-12-23T19:12Z.** `src/render/postfx.cpp` = **11,846 lines** at snapshot.
This is a live tree: the file was 11,476 lines at 17:16Z and 11,846 at 19:12Z while
this plan was written (another lane added a `[WhiteFrame]`/`[BloomInfo]` block at
2757-2973 and grew the FX helper section). **All line numbers below are that
snapshot**; the manifest for each step must be re-derived from function-name
anchors at step time (see §5.1). Nothing in this plan has been applied — this is
a plan only.

Precedent: step 1 of the postfx split already landed — `postfx_receipts.cpp`
(563) / `postfx_receipts.h` (60) moved 12 receipt functions out of
`postfx.cpp`, registered by hand in `build/skygfx.vcxproj`, build green. The
dispatch record for that step is `12011 = 11445 + 563 + 3` (+ 60-line header);
`postfx.cpp` measured 11,476 at 17:16Z, i.e. +31 lines of drift before the
+370 lines added by the 19:06Z edits. `postfx_temporal.cpp` (949) is the only
other postfx role TU on disk.

---

## 1. Scope and rules (inherited, not renegotiated)

From `docs/plans/code-split-map.md` §2 and §5, plus the receipts header's "split
notes" convention:

1. **Whole functions only.** A move carries a complete function and every
   file-scope static it owns. No function is cut in half; no static is copied
   into two TUs; if two TUs need a symbol, strip `static` once and declare the
   one definition in the seam header.
2. **Linkage-only edits.** Allowed: `static` → external, `extern` decls, include
   list changes, moving a type definition to the seam header, moving a stale
   prototype. Not allowed: logic, constants, call order, render-state writes,
   default values. A bug found mid-split is a separate labelled fix.
3. **One owner per system.** After the split each system has exactly one owning
   TU; cross-TU access goes through `postfx_internal.h` (new seam header, §5.4).
   `postfx.h` stays the *public* boundary used by `main_internal.h`,
   `buildingPipe.cpp`, `depthPrepass.cpp`, `pipeline_ibl.cpp`, `mirrorPass.cpp`,
   `water_shared.h` — do not move internals there.
4. **Proof before status:** **P** line partition, **M** line multiset, **D**
   dumpbin symbol closure, **B** build. A TU on disk is not DONE until all four
   pass and it is registered in `build/skygfx.vcxproj`.
5. **vcxproj by hand.** `build/skygfx.vcxproj` is the build input and lists every
   TU explicitly. `build/skygfx.vcxproj.filters` is stale (it still lists only
   the old flat `src\postfx.cpp`, `postfx_temporal.cpp`/`postfx_receipts.cpp`
   are not there) — follow the receipts precedent and edit the `.vcxproj` only.
6. **Residue keeps building.** `postfx.cpp` keeps every unmoved system and
   compiles after every step; no empty TU; no duplicated definition.
7. **Defaults do not move.** Preserve initialization order and values; no new
   dynamic initialization in a role TU (use the same file-scope defaults the
   original statics had).

Seam-header convention (mirrors `postfx_receipts.h` / `postfx_temporal.h`):
each role TU header comment states "pure code move out of postfx.cpp — no
behaviour change" and lists only the linkage edits made in that step.

---

## 2. Result at a glance

- **33 new role TUs** + the residue `postfx.cpp` (267 lines) + one new
  `src/render/postfx_internal.h`.
- **33 move steps** (steps 1-33) plus preflight step 0.
- Partition at snapshot: **11,846 = 267 (residue) + 11,579 (33 TUs)**.
  Sum check of the per-TU counts in §3: 153+464+419+226+151+410+263+451+144+
  217+484+348+276+329+426+606+122+404+214+278+517+511+367+246+817+377+296+312+
  330+419+337+498+167 = **11,579**.
- Every TU clears the 550-line target with header included **except two
  single-function TUs** (`postfx_colourfilter_modern.cpp` 606,
  `postfx_smaa_pass.cpp` 817) — see §7 (waivers).
- Shared type definitions (~45 lines) relocate from `postfx.cpp` ranges into
  `postfx_internal.h` during the step that owns them: `FxAddrSpace` (49-56) and
  `CameraScope` (328-334) at step 2; `Grade` (951-954) at step 4/6;
  `NUM*`+`GradeColorset`+`Colorcycle` (1367-1396) at step 4; `FxPostWfSample`
  (2785-2790) stays private to `postfx_wfreceipt.cpp`; `FxShaders` (4842-4846)
  stays private to `postfx_newfx.cpp`; `FxDepthState` (5021 / 5046-5049) stays
  private to `postfx_newfx.cpp`; `ColourFilterCtx`/`ColourFilterDesc`
  (6273-6285) at step 17; `ResetRelCounts` (7195-7197) at step 31. The partition
  equation stays exact when those lines are counted as "moved to header"
  instead of "moved to TU".

---

## 3. Step list, inventory and line counts

Ordered by dependency (§4). Ranges are 1-based inclusive snapshot ranges.
A row's TU receives every listed range; functions are given with their ranges.
"Lines" is the sum of the ranges before header/includes are added to the new
`.cpp` (a standard role TU adds ~12-20 header/comment/include lines; totals
including those are in §3.1).

| # | Target TU | Lines | Source ranges (snapshot) | Functions / contents (range) |
|---|---|---|---|---|
| 1 | `postfx_state.cpp` | 153 | 528-599, 888-905, 906-935, 3955-3987 | CPostEffects game-global refs + `WRAPPER`/`EAXJMP` stubs (528-599); `_RwD3D9D3D9*` externs + `FxTonemapLutShader` proto (889-896); menu guard `IsGameInMenuOrPaused` 902-904; Im2D overrides + hooks 906-935 (`Im2DColorModulationHook` 916-922, `Im2DAlphaModulationHook` 923-929, `Im2dSetPixelShader_hook` 931-935); `DrawNormalBufferToTexture`/`DrawPipeChain` protos + IV façade (`IV_IsActive`/`IV_Sub` under `__has_include("iv_mode_modular.h")` fallback, 3955-3987) |
| 2 | `postfx_guard.cpp` | 464 | 64-527 | `FxQueryAddressSpace` 64-98; `FxAddrSpaceFrame` 107-124; `FxAddrSpaceLow` 126-131; `FxAddrSpaceSkipReceipt` 134-145; gate table 146-207 (`FxTargetIsOptional` 177-195, `FxTargetAllowed` 198-207); SEH RT/camera helpers (`guardedCreateRTTexture` 219-245, `guardedCreateCameraTexture` 247-266, `guardedCameraSwap` 272-307); `CameraScope` 309-334 + `cameraScopeInit/Suspend/Bind/Begin/End` 336-454; `guardedClearRTAndRestore` 459-503; `FxAssertRTSize` 506-526 |
| 3 | `postfx_utils.cpp` | 419 | 671-738, 809-887, 1129-1160, 2032-2081, 4251-4440 | `MAX_TRACKED_RASTERS`+tracked list (671-675); `TrackRaster` 674-682, `UntrackRaster` 684-693, `ReleaseTexOwnedRaster` 701-709, `RasterEnsureSurfaceReady` 720-737; screen-size cache + `CaptureScreenSize` 854-875, `GetScreenSize` 878-886; `s_ffQuad`/`s_ffQuadIdx` + `SetupFullscreenQuad` 1129-1159; quad helpers `quadSetXY` 2037-2048, `quadSetUV` 2050-2061, `CPostEffects::DrawQuadSetUVs` 2063-2074, `DrawQuadSetDefaultUVs` 2076-2080; raw-geom guard (`zstate.h` optional include, `s_rawGeomStateIds`, `SaveRawGeomStates` 4284-4293, `rawGeomBlendOrFallback` 4300-4306, `rawGeomRwBlendOrFallback` 4311-4319, `RestoreRawGeomStates` 4321-4440) |
| 4 | `postfx_colorcycle.cpp` | 226 | 1367-1396, 11651-11846 | `NUMHOURS/NUMWEATHERS/EXTRASTART`, `GradeColorset`/`Colorcycle` structs (1367-1396 → header); `CFileMgr`/`CFileLoader` WRAPPERs + `CTimeCycle`/`CWeather` refs (11651-11684); `GradeColorset::GradeColorset/Interpolate` 11686-11708; `Colorcycle::Update` 11710-11773; `Colorcycle::Initialise` 11775-11846 |
| 5 | `postfx_frontbuffer.cpp` | 151 | 1397-1547 | UFB coalescing state (1397-1419, incl. `g_ufbCopiesLastWindow`/`g_ufbSkipsLastWindow`); `UFB_MarkCameraDirty`/`UFB_BeginWindow` 1421-1432; `UFB_EndWindow` 1434-1445; `UpdateFrontBufferBlit` 1451-1475; `CPostEffects::UpdateFrontBuffer` 1477-1546 |
| 6 | `postfx_luminance.cpp` | 410 | 936-1128, 1161-1366, 7356-7366 | shader-handle/handoff lines stay with state (see notes); luma targets + `EnsureLuminanceTargets` 980-1033; `RenderLumaPass` 1043-1127; adaptation helpers `AdaptDirection` 1177-1201, `HystereticAdaptSpeed` 1204-1210, `FxFrameDtSeconds` 1250-1256, `DtNormalizedAdaptSpeed` 1258-1273, `RunFrameExposure` 1277-1366; `ReleaseLuminanceTargets` 7356-7366 |
| 7 | `postfx_ivgrade.cpp` | 263 | 3988-4250 | no functions — data only: IV-grade shader header comment, `g_ivGradePSBytes[]` ps_3_0 bytecode (3988-4232), `s_ivGradePS`/`s_ivGradePSFailed` (4238-4239), camera-sized copy `s_ivGradeRas`/`s_ivGradeW`/`s_ivGradeH` (4243-4250) |
| 8 | `postfx_newfx.cpp` | 451 | 4770-5220 | newfx section header + `makePS`/`_rwD3D9RenderStateFlushCache` externs + IDR fallbacks + `FxShaders`/`s_fx` (4770-4848); `FxLoadShaders` 4849-4875; `FxReleasePS` 4884-4887; `FxResetShaderLatches` 4889-4905; `FxTonemapLutShader` 4909-4913; contract comments + Fx state + `FxDepthState` save/restore/profile + `FxZfuncDriftReceipt` 4914-5110; RT helpers `FxCreateRT` 5112-5151, `FxReleaseDofRTs` 5153-5163, `FxReleaseBloomRTs` 5165-5174, `ReleaseFxScratchResources` 5177-5181, `FxEnsureDofRTs` 5183-5195, `FxEnsureBloomRTs` 5197-5220 |
| 9 | `postfx_fx_helpers.cpp` | 144 | 5221-5364 | `FxPostHalfToFloat` 5224-5241, `FxPostSurfaceMax` 5245-5312, `FxPostBloomMipMax` 5317-5334, `FxGetSunScreenPos` 5340-5363 |
| 10 | `postfx_wfreceipt.cpp` | 217 | 2757-2973 | `[WhiteFrame]`/`[BloomInfo]` receipt block: `FX_PFW_WF_GRID/BINS`, `FxPostWfSample` (2782-2795), `FxPostWfSampleRT0` (2800-2882), `FxPostEntryFrameIsWhite` 2891-2895, `FxPostWfTonemapInputSample` 2900-2905, `FxPostWfReceiptExit` 2910-2947, `FxPostBloomInfoReceipt` 2954-2972 |
| 11 | `postfx_radiosity_vcs.cpp` | 484 | 1548-2031 | VCS statics (`vcsVertices`, `vcsRect`, `radiosity_vcs_vertices`, `blur_vcs_vertices`, `vcsblurrgb`, `rgbTweak`, `s_blurVCS_*`, `lastFrameBuffer`, 1561-1906); `ReleaseVCSRadiosityResources` 1552-1560; `makequad` 1582-1618; `CPostEffects::Radiosity_VCS_init` 1620-1728; `Radiosity_VCS` 1730-1890; `Blur_VCS` 1907-2030 |
| 12 | `postfx_radiosity.cpp` | 348 | 2082-2429 | `blurPS`/`radiosityPS`, `s_radiosityShaderWorkBuffer`, `s_radiosityWorkBuffer`, `kRadiosity*`, `RadiositySSAOOutputRaster` proto (2082-2117); `RadiosityFlushBlit` 2118-2137; `RadiosityFlushToFrontBuffer` 2139-2151; `RadiosityRasterToD3DTex` 2158-2170; `CPostEffects::Radiosity_shader` 2172-2426 |
| 13 | `postfx_radiosity_body.cpp` | 276 | 2430-2705 | `RadiosityBody` 2434-2694; `CPostEffects::Radiosity` 2699-2704 |
| 14 | `postfx_ivgrade_draw.cpp` | 329 | 4441-4769 | IV grade stage map + `IVG_*` enum + `Config::ivGradeMask` fallback/gating comments (4441-4492); `ResolveIvGradeMask` 4493-4498; `IVGradeMaskReader` detector (4499-4516); `IVGradeTonemapOp` 4517-4525; `IVGradeEffectiveMask` 4532-4548; `EnsureIVGradePS` 4550-4570; `DrawIVGrade` 4572-4768 |
| 15 | `postfx_colourfilter.cpp` | 426 | 2706-2756, 3580-3954 | `CPostEffects::DarknessFilter_fix` 2706-2711; `ColourFilter_Generic` 2713-2755; `ColourFilter_Mobile` 3581-3668; `ColourFilter_PS2` 3670-3752; `ColourFilter_PC` 3756-3794; `SetFilterMainColour_PS2` 3797-3818; `InfraredVision_PS2` 3820-3856; `NightVision_PS2` 3858-3885; VRNG (`vrinit`/`vradvance`/`vrget`/`vrnext`, 3890-3954) |
| 16 | `postfx_colourfilter_modern.cpp` | 606 | 2974-3579 | `CPostEffects::ColourFilter_Modern` 2974-3579 (**single function, >550 — waiver §7**) |
| 17 | `postfx_colourfilter_dispatch.cpp` | 122 | 6264-6385 | dispatch-table comment + `ColourFilterCtx`/`ColourFilterDesc` (6264-6286 → types in header); `cfPassVanillaPC/PS2/Mobile/III/VC/Modern/GTAIV` 6288-6340; `s_colourFilterDescs[]` + `s_colourFilterDescCount` + static_assert (6341-6361); `FindColourFilterDesc` 6362-6369; `ColourFilterDescTableOK` 6374-6384 |
| 18 | `postfx_fx_passes.cpp` | 404 | 5365-5768 | `FxPassToRT` 5370-5536; `FxFramePass` 5543-5615; `DrawSunShafts` 5619-5680; `DrawDOF` 5686-5757 (incl. bloom section comment 5759-5768) |
| 19 | `postfx_fx_post.cpp` | 214 | 5769-5982 | `DrawBloom` 5769-5864; `DrawChromaticAberration` 5869-5900; `DrawFilmGrain` 5904-5937; `DrawFXAA3` 5942-5982 |
| 20 | `postfx_depth.cpp` | 278 | 7051-7128, 7425-7482, 7602-7743 | `g_ssaoDepthTex`/`g_ssaoDepthSurf`/`g_ssaoNoiseTex`/`s_ssaoDepthAliased`/`s_ssaoDepthGen` + `OnIntzRecreated` 7067-7085; `g_ssaoOutputRaster`, `RadiositySSAOOutputRaster`, fallback statics + `GetDepthFallbackTex` 7103-7127; `RefreshSSAODepthAlias` 7431-7481; `PostFX_CopyDepthToTexture` 7618-7742 |
| 21 | `postfx_ssao.cpp` | 517 | 600-602, 7483-7601, 7744-7818, 7819-7892, 7893-8138 | `ssaoRaster` (600-602); `InitSSAOResources` 7483-7601; `ReleaseSSAOOverhaulResources` 7744-7754; `InitSSAOOverhaulResources` 7756-7799; `SSAOEnsureSpanTargetInited` 7808-7817; `ValidateSSAOOutput` 7830-7891; `CPostEffects::DrawSSAO` 7893-8137 |
| 22 | `postfx_ssao_overhaul.cpp` | 511 | 7129-7146, 8139-8631 | overview globals `g_ssaoQuarter*`/`g_ssaoBlurTemp*`/`g_ssaoFrameIndex`/`g_ssaoHistoryValid`/`g_ssaoQuarterW/H`/`s_ssaoInited*` (7129-7146); `DrawSSAO_Overhaul` 8139-8630 |
| 23 | `postfx_smaa.cpp` | 367 | 603-670, 739-764, 765-808, 7147-7150, 8632-8680, 7413-7424, 10204-10367 | SMAA rasters/history/latch/raw-geom statics + `smaaRestoreRawGeom` 657-663 (603-670); `SmaaGetTrustedScreenSize` 751-763 (739-764); init cam/Z rasters + `ReleaseSMAAStaticResources` 777-807 (765-808); `g_smaaAreaTex`/`g_smaaSearchTex` (7147-7150); `AreaTex.h`/`SearchTex.h` includes + `GenerateSMAAAreaTex` 8635-8656, `GenerateSMAASearchTex` 8658-8679 (8632-8680); `CheckDeviceState` 7413-7424; `DrawSMAA_EdgeDetect` 10209-10290, `SMAA_DrawPass` 10292-10299, `smaaGuardBail` 10307-10338, `smaaTexCreate` 10345-10366 (10204-10367) |
| 24 | `postfx_smaa_init.cpp` | 246 | 9958-10203 | `SmaaInitNoteFailure` 9962-9972; `SMAATryInitRasters` 9984-10203 |
| 25 | `postfx_smaa_pass.cpp` | 817 | 10368-11184 | `CPostEffects::DrawSMAA` 10368-11184 (**single function, >550 — waiver §7**) |
| 26 | `postfx_ibl.cpp` | 377 | 7151-7156, 8681-9051 | IBL globals (`g_iblTex`, `g_iblSurf`, `DynamicSky` extern, 7151-7156); `GetIBLTexture` 8684-8783; `RenderIBLBuffer` 8785-9050 |
| 27 | `postfx_normal.cpp` | 296 | 7157-7169, 9052-9116, 9207-9227, 9228-9424 | normal-buffer globals (`g_normalBufferTex/Surf`, `s_normalBufW/H`, `g_normalBufferHasContent`, `NormalBufferShader`, 7157-7169); `GetNormalBufferTexture` 9052-9115; `NormalBufferHasConsumer` 9214-9226; `DrawNormalBufferToTexture` 9228-9423 |
| 28 | `postfx_pipechain.cpp` | 312 | 7170-7188, 9117-9206, 9425-9627 | pipe-chain statics/CSO externs + `ReleasePipeChainClassifyResources` proto (7170-7188); `GetPipeChainTexture` 9117-9173; `GetPipeChainNoPackTex` 9181-9206; classify globals/comment + `ReleasePipeChainClassifyResources` 9472-9480, `GetPipeChainClassifySurf` 9482-9530; `PipeChain_ConsumerReady` 9539-9548; `PipeChain_ClassifyBegin` 9555-9601; `PipeChain_ClassifyEnd` 9603-9626 |
| 29 | `postfx_pipechain_pass.cpp` | 330 | 9628-9957 | `DrawPipeChain` 9628-9956 |
| 30 | `postfx_atmos.cpp` | 419 | 11185-11603 | `HeightFogUnbindStages` 11193-11201; `DrawHeightFog` 11203-11449; `DrawGodRays` 11451-11603 |
| 31 | `postfx_reset.cpp` | 337 | 5983-6263, 7189-7198, 7367-7412 | `derivePipelineFromPipes` extern + reset-hook comment/state (5983-6044); `PostFXResetFn`, `s_origDeviceReset`, `s_resetHookedDevice`, `s_resetGen`, churn state, `PresentParamsEqual` 6045-6063; `PostFX_DeviceResetHook` 6065-6173; `EnsureDeviceResetHook` 6177-6223; `DeviceResetArmTimerProc` 6240-6250; `PostFX_ArmDeviceResetHookEarly` 6252-6261; `ResetRelCounts` (7189-7198 → type in header); `OnDeviceReset` 7374-7412 |
| 32 | `postfx_colourfilter_switch.cpp` | 498 | 6386-6883 | `CPostEffects::ColourFilter_switch` 6386-6882 |
| 33 | `postfx_finaleffects.cpp` | 167 | 6884-7050 | `RGB2YUV` matrix 6884-6896; `CPostEffects::DrawFinalEffects` 6898-7050 |
| — | `postfx.cpp` residue | 267 | 1-63, 7199-7355, 11604-11650 | file header/includes + `colorfilterVerts`/`colorfilterIndices` (1-63); `ReleaseDefaultPoolResources` 7201-7353; `Initialise_orig` + `CPostEffects::Initialise` 11606-11611 + `Initialise_skygfx` 11613-11648 |

> Inventory note: `postfx_ivgrade.cpp` (step 7) owns data only (bytecode + state);
> all its code is in `postfx_ivgrade_draw.cpp` (step 14). The two halves are
> kept separate because the bytecode block alone is 245 lines and the draw +
> gating is 329 lines; together they exceed 550.

### 3.1 Post-move sizes including a standard role-TU header

A role TU header (split-notes comment + `#include "skygfx.h"`, `"diagnostics.h"`,
`"postfx.h"`, `"postfx_internal.h"` + TU-specific includes, mirroring
`postfx_receipts.cpp:1-14`) is ~14-20 lines. TUs that land above ~500 source
lines and therefore have a thin margin:

| TU | source lines | +~16 hdr | action |
|---|---|---|---|
| `postfx_radiosity_vcs.cpp` | 484 | ~500 | keep header ≤20 lines; no extra headers |
| `postfx_colourfilter_switch.cpp` | 498 | ~514 | same |
| `postfx_ssao.cpp` | 517 | ~533 | same; if header needs >33 lines move `ValidateSSAOOutput` (74 lines, 7819-7892) to its own TU or trim comment-only lines |
| `postfx_ssao_overhaul.cpp` | 511 | ~527 | same |
| `postfx_colourfilter_modern.cpp` | 606 | ~622 | **waiver (§7)** |
| `postfx_smaa_pass.cpp` | 817 | ~833 | **waiver (§7)** |

All other TUs land at 144-470 lines post-header.

---

## 4. Dependency order

Waves are the natural points to run `--rebuild` + smoke (§5.6). The order puts
each defining TU before its consumers where practical; where ownership is
circular, the seam header carries the declaration and the de-static edit is
called out in the step.

| Wave | Steps | Why this order |
|---|---|---|
| W0 preflight | 0 | Create `postfx_internal.h`, register it, freeze the baseline |
| W1 foundation | 1 state, 2 guard, 3 utils, 4 colorcycle, 5 frontbuffer, 6 luminance, 7 ivgrade | Nothing here consumes a later TU. `state` exports `IsGameInMenuOrPaused` (already declared in `postfx_receipts.h:22`), Im2D hooks, IV façade. `guard` exports `CameraScope` + SEH RT helpers. `utils` exports `s_ffQuad`, `SetupFullscreenQuad`, `GetScreenSize`, `Track/Untrack/ReleaseTexOwnedRaster/RasterEnsureSurfaceReady`, `quadSet*`, raw-geom save/restore. `luminance` exports `RenderLumaPass`, `RunFrameExposure`, adaptation helpers, `s_tonemapIdentityGrade`, `kAdaptDtNormalized`. `ivgrade` exports `s_ivGradePS*`, `s_ivGradeRas/W/H` for step 14 |
| W2 FX core | 8 newfx, 9 fx_helpers, 10 wfreceipt | `newfx` exports `FxLoadShaders`, `FxResetShaderLatches`, `FxTonemapLutShader`, `ReleaseFxScratchResources`, `FxCreateRT`, `FxEnsureDofBloomRTs`, `FxProfileFullscreenPass`, `FxRestoreDepthState`, `FxSaveDepthState`, `s_fx*`, `kSunShafts*` (used by steps 14, 16, 18, 19, 26, 31, 32). `fx_helpers` exports `FxPostBloomMipMax`, `FxPostSurfaceMax`, `FxGetSunScreenPos`. `wfreceipt` exports `FxPostEntryFrameIsWhite`, `FxPostWfTonemapInputSample`, `FxPostWfReceiptExit`, `FxPostBloomInfoReceipt`, `s_pfWfEntry` (used by 16, 19, 32) |
| W3 radiosity | 11 radiosity_vcs, 12 radiosity, 13 radiosity_body | `vcs` exports `ReleaseVCSRadiosityResources`, `Radiosity_VCS_init`, `Radiosity_VCS`, `Blur_VCS`, `vcs_radiosity_target1/2`, `s_vcsRadPendingInit` (also consumed by step 24 `SMAATryInitRasters`). `radiosity` exports `RadiosityFlushBlit`, `RadiosityFlushToFrontBuffer`, `RadiosityRasterToD3DTex`, `Radiosity_shader`, `s_radiosityWorkBuffer`, `s_radiosityShaderWorkBuffer`. `radiosity_body` exports `Radiosity`/`RadiosityBody` |
| W4 colour filter | 14 ivgrade_draw, 15 colourfilter, 16 colourfilter_modern (W), 17 colourfilter_dispatch | `ivgrade_draw` consumes `ivgrade` (7), `state` (1), `utils` (3), `guard` (2), `frontbuffer` (5), `radiosity` (12), `vcs` (11), `newfx` (8). Variants (15) consume `state`, `utils`, `colorcycle`, `frontbuffer`. Modern (16) consumes `luminance` (6), `newfx` (8), `wfreceipt` (10), `frontbuffer`, `colorcycle`, `utils`. Dispatch (17) consumes variants, modern, `frontbuffer`; `cfPassGTAIV` → `DrawIVGrade` (14) |
| W5 FX chain | 18 fx_passes, 19 fx_post | `fx_passes` consumes `newfx` (8), `fx_helpers` (9), `guard`, `utils`, `state`, `frontbuffer`. `fx_post` consumes `newfx`, `fx_passes`, `wfreceipt`, `frontbuffer`, `utils`, `state` |
| W6 depth/SSAO | 20 depth, 21 ssao, 22 ssao_overhaul | `depth` first: exports `g_ssaoDepthTex/Surf` (extern in `skygfx.h` for `g_normalBufferTex` is separate), `g_ssaoOutputRaster`, `RadiositySSAOOutputRaster`, `GetDepthFallbackTex`, `RefreshSSAODepthAlias`, `PostFX_CopyDepthToTexture`, `OnIntzRecreated`, `SSAO_PublishDepthAlias`. `ssao` ↔ `ssao_overhaul` is circular: ssao uses overhaul's globals (7129-7146) and overhaul uses ssao's `InitSSAOOverhaulResources`/`ValidateSSAOOutput`/`SSAOEnsureSpanTargetInited`/`InitSSAOResources`. Move **ssao first** (21): de-static the 8 overhaul globals in the residue + declare them in `postfx_internal.h`, then step 22 moves their definitions into `postfx_ssao_overhaul.cpp` |
| W7 SMAA | 23 smaa, 24 smaa_init, 25 smaa_pass (W) | `smaa` exports all SMAA globals/helpers (`s_smaa*`, `g_smaa*`, `SmaaGetTrustedScreenSize`, `ReleaseSMAAStaticResources`, `GenerateSMAA*Tex`, `CheckDeviceState`, `smaaRestoreRawGeom`, `DrawSMAA_EdgeDetect`, `SMAA_DrawPass`, `smaaGuardBail`, `smaaTexCreate`). `smaa_init` exports `SMAATryInitRasters` (called from `RenderScene_before` in `main.cpp`) and consumes `radiosity_vcs`'s `s_vcsRadPendingInit` + VCS lazy init. `smaa_pass` = `DrawSMAA` |
| W8 buffer producers | 26 ibl, 27 normal, 28 pipechain, 29 pipechain_pass | `ibl` (26) exports `g_iblTex` (already extern in `skygfx.h:1055` for normal) and consumes `newfx`/`luminance`/`guard`/`utils`. `normal` (27) exports `g_normalBufferTex` (already extern `skygfx.h:1055`), `g_normalBufferHasContent`, `GetNormalBufferTexture`, `NormalBufferHasConsumer`, `DrawNormalBufferToTexture`. `pipechain` (28) exports pipe-chain statics, classify accessors and `PipeChain_ConsumerReady/ClassifyBegin/ClassifyEnd`; `pipechain_pass` (29) = `DrawPipeChain` |
| W9 drivers | 30 atmos, 31 reset, 32 colourfilter_switch, 33 finaleffects | `atmos` (30) de-statics `DrawHeightFog`/`DrawGodRays` (called from `ColourFilter_switch`/`DrawFinalEffects` and registered in `Initialise_skygfx`). `reset` (31) consumes `newfx`'s `FxResetShaderLatches` and residue's `ReleaseDefaultPoolResources`. `colourfilter_switch` (32) consumes dispatch (17), modern (16), ivgrade_draw (14), fx (18/19), smaa_pass (25), ssao_overhaul (22), normal (27), pipechain_pass (29), reset (31), atmos (30), frontbuffer, utils, wfreceipt. `finaleffects` (33) consumes `frontbuffer`, `smaa_pass` (25), `fx_post` (19) |

Extra dependency notes (confirmed from the source at snapshot; comments excluded):

- `SMAATryInitRasters` (`postfx_smaa_init.cpp`) touches `s_vcsRadPendingInit` and
  the VCS rasters → step 24 must call a radiosity-vcs helper rather than the
  static; declare `RadiosityVCS_PendingInit()` (new small external wrapper in
  `postfx_radiosity_vcs.cpp`, the only logic-free wrapper allowed by rule 1:
  it forwards to the existing init path) or de-static `s_vcsRadPendingInit`.
  Preferred: de-static `s_vcsRadPendingInit` + expose the existing
  `Radiosity_VCS_init` call already used by `SMAATryInitRasters`.
- `Initialise_skygfx` in the residue registers scope tags for 15 pass
  functions (`DrawSSAO`, `DrawSSAO_Overhaul`, `DrawVelocityBuffer`,
  `DrawHeightFog`, `DrawGodRays`, `DrawSunShafts`, `DrawDOF`, `DrawBloom`,
  `DrawChromaticAberration`, `DrawFilmGrain`, `DrawFXAA3`,
  `DrawNormalBufferToTexture`, `DrawPipeChain`, `RenderIBLBuffer`,
  `ColourFilter_switch`). Functions that are still `static` at snapshot and
  become reachable from another TU must be de-static at their step and
  declared in `postfx_internal.h`: `DrawSSAO_Overhaul` (step 22),
  `DrawHeightFog`/`DrawGodRays` (step 30). The rest are already external
  (members, or non-static globals like `DrawSunShafts` etc.).
- `ColourFilter_Modern` (step 16) calls `FxPostWfTonemapInputSample` (step 10)
  and `FxTonemapLutShader` (step 8) → both must precede it.
- `ColourFilter_switch` (step 32) calls `FxPostWfReceiptExit` /
  `FxPostBloomInfoReceipt` (10), `EnsureDeviceResetHook` (31), `DrawIVGrade`
  (14), `DrawSSAO_Overhaul` (22), `DrawHeightFog`/`DrawGodRays` (30),
  `DrawNormalBufferToTexture` (27), `DrawPipeChain` (29) → all precede 32.
- `DrawFinalEffects` (step 33) calls `DrawSMAA` (25), `DrawFXAA3` (19),
  `UFB_*` (5) → precedes.
- `ReleaseDefaultPoolResources` stays in the residue (`postfx.cpp:7201-7353`)
  and is the teardown hub: it *directly reads and NULLs* nearly every
  system's globals for the `[RESET]` receipt and the release block. Those
  globals therefore must be de-static'd when their owner TU moves, and
  declared in `postfx_internal.h`. (The existing precedent is
  `postfx_temporal.h`'s `g_velocityTex` block.) Per-step list:
  - step 6 luminance: `g_lumaMeasTex/Surf`, `g_lumaAdaptTexA/SurfA/TexB/SurfB`, `s_tonemapIdentityGrade`, `kAdaptDtNormalized` (last two also used by colourfilter/modern/switch).
  - step 7 ivgrade: `s_ivGradeRas`, `s_ivGradeW`, `s_ivGradeH`, `s_ivGradePS`, `s_ivGradePSFailed` (last two used by step 14).
  - step 8 newfx: `g_fxBloomTex/Surf[]`, `g_fxDofCoC/Bokeh/Tent` (Tex+Surf), `s_fxBloomW`, `s_fxBloomMips`, `s_fxFloatRT`, `kSunShafts*`, `s_fx`, `s_fxLoadTried` (only where the residue or another TU needs them — the residue's receipt needs `g_fx*` and `s_fxFloatRT`? `s_fxFloatRT` is used by `ibl` step 26; `s_fxBloomW` by `fx_post`; `kSunShafts*` by `fx_passes`).
  - step 11 radiosity_vcs: `vcs_radiosity_target1/2`, `s_blurVCS_lastWidth/lastHeight`, `s_blurVCS_justInitialized`, `s_vcsRadPendingInit`, `lastFrameBuffer` (misc count).
  - step 12 radiosity: `s_radiosityShaderWorkBuffer`, `s_radiosityWorkBuffer`.
  - step 20 depth: `g_ssaoDepthTex`, `g_ssaoDepthSurf`, `s_ssaoDepthAliased`, `s_ssaoDepthGen`, `g_ssaoOutputRaster`, `g_ssaoNoiseTex` (managed-only; receipt comment; keep as owned static unless referenced).
  - step 21 ssao: `ssaoRaster` (if external readers exist) — checked: only ssao TU uses it.
  - step 22 ssao_overhaul: `g_ssaoQuarterRaster/TexRW[2]`, `g_ssaoBlurTempRaster/TexRW`, `g_ssaoQuarterW/H`, `g_ssaoHistoryValid`, `s_ssaoInitedBlurRas/OutRas`, `g_ssaoFrameIndex` — de-static'd at step 21 (so step 21 compiles) and defined here.
  - step 23 smaa: `g_smaa*` rasters/tex, `s_smaaInitCam`, `s_smaaInitZRas(W/H)`, `s_smaa*` flags/streak, `kSmaaInitMaxAttempts`, `s_smaaRawGeom/Saved`, `g_smaaHistoryValid`, `g_smaaRtWidth/Height` — de-static'd here; the residue's `ReleaseDefaultPoolResources` receipt and `ReleaseSMAAStaticResources` reference these.
  - step 26 ibl: `g_iblTex`, `g_iblSurf`.
  - step 27 normal: `g_normalBufferSurf`, `s_normalBufW/H`, `g_normalBufferHasContent` (the last is also read by `pipechain`).
  - step 28 pipechain: `g_pipeChainTexA/SurfA/TexB/SurfB`, `g_pipeChainClassifyTex/Surf`, `s_classifyW/H`, `s_classifyBegins`, `s_classifyPerfMs/T0/Count`, classify statics used by `pipechain_pass`.
  - step 31 reset: `s_resetRel` (residue + pipechain read it), `ResetRelCounts` type in header.
  - step 3 utils: `s_ffQuad`, `s_ffQuadIdx`, `s_trackedRasters`, `s_trackedRasterCount`, `MAX_TRACKED_RASTERS`, `g_screenSizeW/H`, `s_rawGeomStateIds`.
  - step 5 frontbuffer: `s_ufbCamGen`, `s_ufbSyncedGen`, `s_ufbSyncedCamRas`, `s_ufbSyncedFB`, `s_ufbWindowDepth/Copies/Skips`, `g_ufbCopiesLastWindow`, `g_ufbSkipsLastWindow` (last two are debugger/menu-visible globals; keep external).
  - step 17 dispatch: `s_colourFilterDescCount` (read by switch TU) + `ColourFilterCtx`/`ColourFilterDesc` in header.
  - step 10 wfreceipt: `s_pfWfEntry` (read by `ColourFilter_switch`), `s_pfWfTonemapIn`, `s_pfWfDueThisFrame`, `s_pfBloomMipsCreatedThisFrame`.
  - step 30 atmos: `DrawHeightFog`, `DrawGodRays` (de-static).

---

## 5. Proof procedure (every step)

Run from the repo root. Freeze the baseline first: record
`date -u`, `wc -l src/render/postfx.cpp`, `git status --short src/render/postfx.cpp build/skygfx.vcxproj`.

### 5.1 P — line partition (manifest)

Write a manifest for the step (same shape as
`.serena/agent-reports/split-tooling/do_split.py`): a dict of
`{new_tu: [(a,b), ...]}` plus `header_moves: [(a,b)]` and `deletes: [(a,b)]`,
all in 1-based inclusive lines **of the current `postfx.cpp`**, resolved by
function-name anchors from a fresh outline (the file drifted 11,476 → 11,846
during planning; never trust the snapshot numbers blindly):

```python
# outline: list (start,end,name) of every top-level definition; see
# .serena/agent-reports/split-tooling/outline.py for the existing tool
# (brace-depth matcher; tolerate col-0 blocks inside a function such as
# Blur_VCS's `if(0){...}` at 2010-2016 — the end is the matching col-0 `}`).
# recompute the step's ranges from the function ranges printed by the outline
```

Assertions before writing anything:

1. Every line `1..L_before` belongs to exactly one of: residue (kept),
   `new_tu` ranges, `header_moves`, `deletes`. No gap, no overlap, no line
   twice (`len(assigned) == L_before` and `len(set(assigned)) == L_before`).
2. Each moved function's `(start,end)` from the outline lies wholly inside one
   range of one destination (no function split across TUs).
3. Partition equation:
   `L_before == L_residue_after + L_new_tu + L_header_moves + L_deletes`.
   At snapshot: `11846 == 267 + 11579 + 0 + 0` for the full program; each step
   must satisfy it on its own current counts.
4. `L_new_tu` + expected header (~14-20 lines) < 550, or the step is one of the
   two §7 waiver TUs.

### 5.2 M — line multiset

Compare the pre-step `postfx.cpp` byte lines against the post-step
`postfx.cpp` + new TU + header-moved lines:

```python
from collections import Counter
orig = Counter(open(orig_path, "rb").read().splitlines())
new = Counter()
for p in [postfx_path, new_tu_path]:
    new.update(open(p, "rb").read().splitlines())
# header_moves: add Counter(lines of postfx_internal.h that were moved verbatim)
assert new == orig  # after applying the DECLARED edits below
```

Declared edits allowed for a step (list them explicitly in the manifest, one
line per edit, and show the diff of the assertion):
- `static` stripped from each de-static'd definition (the linkage table from §4);
- the moved header lines (exactly the struct/type block listed for that step);
- any new `extern` declarations live in `postfx_internal.h` (new lines, not
  compared against the original multiset) and are NOT counted as edits;
- includes added to the new TU's header block (new lines);
- stale prototypes that moved to `postfx_internal.h` (counted as header moves);
- any line change beyond that list fails M. No behaviour/constant/comment
  rewording inside moved bodies.

### 5.3 D — dumpbin closure

Objects live in `build/obj/Release/`; the linked DLL is `build/Release/skygfx.dll`
(deployed as `skygfx.asi`).

```bash
dumpbin /symbols build/obj/Release/postfx.obj        > /tmp/pfx_before.sym
# after build:
dumpbin /symbols build/obj/Release/postfx.obj        > /tmp/pfx_after.sym
dumpbin /symbols build/obj/Release/postfx_<role>.obj  > /tmp/pfx_tu.sym
dumpbin /exports build/Release/skygfx.dll            > /tmp/pfx_exp_after.txt
```

- Union of external symbols of `postfx.obj` (after) + `postfx_<role>.obj` must
  equal the pre-step `postfx.obj` external multiset, **plus** the expected
  delta: the de-static'd symbols for this step move from the local-static
  symbol set to external (or appear only in the new TU). Any unexplained
  missing symbol = a function was lost; any duplicate = a copy instead of a
  move; any leftover static declared in the header but still defined static =
  linkage edit forgotten.
- `dumpbin /exports build/Release/skygfx.dll` must be identical to the
  pre-split file (the DLL export set must not change). Save the pre-step list
  once at step 0 and diff at every step.

### 5.4 Header and vcxproj edits (hand edits)

`src/render/postfx_internal.h` (new, step 0): seed with the file banner, the
"pure code move" notes, and the conventional include set (`skygfx.h`,
`diagnostics.h`, `postfx.h` where needed; forward-declare types rather than
including heavy headers). Each step appends only its own seam block (types,
`extern` vars, function decls grouped by owning TU) — keep blocks labelled
with the owner TU name.

`build/skygfx.vcxproj` at snapshot (verify line numbers before editing — the
file is also hand-edited by other lanes):

```xml
<!-- ClInclude group: postfx.h is :140, postfx_receipts.h is :141,
     postfx_temporal.h is :145. Add once in step 0: -->
<ClInclude Include="..\src\render\postfx_internal.h" />

<!-- ClCompile group: postfx.cpp is :273, postfx_temporal.cpp :274,
     postfx_receipts.cpp :275. Add one line per step after :275: -->
<ClCompile Include="..\src\render\postfx_state.cpp" />
...
```

`build/skygfx.vcxproj.filters` is not maintained for the postfx role TUs (the
receipts precedent added none) — do not touch it unless the orchestrator asks.
Do not regenerate the project from premake: the receipts registration is a
hand edit in the working tree.

Per-TU extra includes to carry (minimal, declared):
- `postfx_colorcycle.cpp`: `#include "ModuleList.hpp"` (the previous split hit
  C3861 `ModuleList` not found in the colourfilter TU for `Colorcycle::Initialise`;
  the colorcycle TU owns that code now).
- `postfx_utils.cpp`: the optional `#if __has_include("zstate.h") #include "zstate.h" #endif`
  block at 4251-4253 (raw-geom restore).
- `postfx_newfx.cpp`: the optional `zstate.h` block + `FxDepthState` typedef
  (5019-5049) and the `makePS` / `_rwD3D9RenderStateFlushCache` externs.
- `postfx_smaa.cpp`: `#include "AreaTex.h"` / `"SearchTex.h"` (8632-8633).
- `postfx_depth.cpp`: `#include "depthPrepass.h"` if the moved code references
  depth prepass symbols (it currently appears in the postfx.cpp include block
  at the top).
- Everything else: `skygfx.h`, `diagnostics.h`, `postfx.h`,
  `postfx_internal.h` only; add a specific header only if compile fails on a
  missing type.

### 5.5 B — build gate

```bash
python tools/fast_build.py            # incremental after each step
python tools/fast_build.py --rebuild  # full rebuild at each wave gate
python tools/fast_build.py --launch   # runtime smoke at wave gates/end
```

- Both must pass; **zero new warnings in any `src/render/postfx*` file**
  (baseline: the receipts step recorded 172 warnings, all pre-existing outside
  the owned files — third_party bullet C4305/C4244 and `skygfx.h:2` C4005 from
  the `/D` flag; keep the warning count at or below that baseline and do not
  silence warnings by editing out-of-scope headers).
- Verify every new TU has an object: `ls build/obj/Release/postfx_<role>.obj`.
- Runtime smoke at wave gates: default settings, check the log
  (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`) for unchanged `[Receipt]` /
  `[Probe]` / `[RESET]` lines and no new `[GUARD-FAULT]`, `[AddrSpace]`
  regressions. A green build with changed default receipts is not DONE.

### 5.6 Commit convention

One step per commit: `refactor(postfx): move <role> to postfx_<role>.cpp (pure move)`.
The commit body lists the linkage edits (de-static list) and the proof outputs
(P/M/D/B) or points to the lane report. Never fold a behaviour fix or a
function-internal refactor into a move commit.

---

## 6. Collision warnings (two split lanes must never collide)

### 6.1 Files written by every move step

| File | Who touches it | Rule |
|---|---|---|
| `src/render/postfx.cpp` | every step (shrinks; de-static edits; residue) | single writer at a time — serialize steps; never run two split lanes against the residue concurrently |
| `src/render/postfx_<role>.cpp` | its own step only | owned exclusively by that step |
| `src/render/postfx_internal.h` | every step (append its seam block) + step 0 seed | single writer or append-only blocks under an orchestrator merge; header is the shared choke point |
| `build/skygfx.vcxproj` | step 0 (ClInclude) + every step (one ClCompile line) | **dirty at snapshot** (128 insertions / 9 deletions vs HEAD, LF→CRLF warning): commit/reconcile before starting; hand edits only, no premake regen; one lane at a time |

### 6.2 Files a step must NOT touch / needs coordination

| File | Reason |
|---|---|
| `src/render/postfx_receipts.cpp` / `.h` | owned by the receipts lane. Step 10 (`postfx_wfreceipt.cpp`) is split out as its own TU precisely so it does not edit the receipts files. Note: `postfx_receipts.h:20-22` declares the seam (`IsGameInMenuOrPaused`, `overrideIm2dPixelShader`, `colorfilterVerts`) — after step 1/3 the definitions live in `postfx_state.cpp`/residue, but the receipts header declarations stay valid. Reconcile with the receipts lane before moving anything that header declares |
| `src/render/postfx_temporal.cpp` / `.h` | owned by the temporal lane (already landed). Its seam block (`postfx_temporal.h:22-31`) names owners that change at steps 2 (`guardedCreateRTTexture`/`guardedClearRTAndRestore`), 20 (`RefreshSSAODepthAlias`/`GetDepthFallbackTex`), 1 (`IsGameInMenuOrPaused`), 3 (`SetupFullscreenQuad`/`s_ffQuad`/`s_ffQuadIdx`), 5 (`UFB_MarkCameraDirty`). No code change is needed (linkage is unchanged), but the header's "definitions stay in postfx.cpp" comment becomes stale — hand that comment update to the temporal owner after steps 1-5/20 land; do not edit it from the split lane |
| `src/skygfx.h` | out of scope for every step. Public declarations already used cross-module stay (`g_normalBufferTex`, `g_iblTex`?, `ReleaseDefaultPoolResources`, `SMAATryInitRasters`, `Save/RestoreRawGeomStates`, `g_inGuardedIm2DPass`, `g_guardDepth`, `GetScreenSize` in `postfx.h`). Do not add internal seam here |
| `src/render/postfx.h` | public boundary included by `main_internal.h`, `buildingPipe.cpp`, `depthPrepass.cpp`, `pipeline_ibl.cpp`, `mirrorPass.cpp`, `water_shared.h`. Only touch if a public prototype's comment must follow a move; prefer leaving it unchanged. Do not move internal seam here |
| `src/render/postfx_temporal.h` | see above |
| `build/skygfx.vcxproj.filters` | stale; not maintained for postfx TUs — leave alone |

### 6.3 Per-step special touches (beyond the four common files)

| Step | Extra edits |
|---|---|
| 0 | new `postfx_internal.h`; vcxproj ClInclude |
| 2 | `CameraScope`/`FxAddrSpace` structs → header; de-static `FxAddrSpaceFrame/Low/SkipReceipt`, `FxTargetAllowed`, `cameraScope*`, `guardedCameraCreate/RTTexture/ClearRTAndRestore`, `guardedCameraSwap`, `FxAssertRTSize` |
| 3 | optional `zstate.h` include; de-static `TrackRaster`, `UntrackRaster`, `ReleaseTexOwnedRaster`, `RasterEnsureSurfaceReady`, `CaptureScreenSize`; move/drop prototypes `DrawSSAO_Overhaul`, `DrawHeightFog`, `DrawGodRays` from this range (keep in residue until their steps) |
| 4 | `NUM*`/`GradeColorset`/`Colorcycle` (+`Grade` 951-954 from the luminance range) → header; `#include "ModuleList.hpp"` |
| 6 | `s_tonemapIdentityGrade`, `kAdaptDtNormalized`, `RunFrameExposure`, adapt helpers de-static; luma target globals de-static for the residue's `ReleaseDefaultPoolResources` receipt |
| 7 | de-static `s_ivGradePS*`, `s_ivGradeRas/W/H` |
| 8 | optional `zstate.h` block; de-static FX shader/RT statics needed by residue/fx/ibl |
| 11 | de-static `vcs_radiosity_target1/2`, `s_blurVCS_*`, `s_vcsRadPendingInit`, `lastFrameBuffer` |
| 12 | de-static `s_radiosityShaderWorkBuffer`, `s_radiosityWorkBuffer` |
| 14 | de-static nothing new; includes `postfx_internal.h` decls for `EnsureIVGradePS` etc. |
| 17 | `ColourFilterCtx`/`ColourFilterDesc` → header; `s_colourFilterDescCount` external |
| 21 | de-static `ssaoRaster` only if externally used; **de-static the 8 overhaul globals** (7129-7146) so step 22 can define them |
| 22 | de-static `DrawSSAO_Overhaul`; de-static overhaul globals defined here |
| 23 | AreaTex/SearchTex includes; de-static SMAA statics |
| 26 | de-static `g_iblTex`/`g_iblSurf` (`g_iblTex` also needs visibility to pipechain) |
| 27 | de-static `g_normalBufferSurf`, `s_normalBufW/H`, `g_normalBufferHasContent` |
| 28 | de-static pipechain statics + classify globals |
| 30 | de-static `DrawHeightFog`, `DrawGodRays` (called from `ColourFilter_switch`/`DrawFinalEffects`, registered in `Initialise_skygfx`) |
| 31 | `ResetRelCounts` → header; de-static `s_resetRel`; includes `statecontract.h` if `OnDeviceReset`/hook uses it |
| 32 | `postfx_colourfilter_dispatch.cpp` + `postfx_internal.h` decls must be in place from step 17 |

---

## 7. Waivers and open decisions for the orchestrator

1. **Two single functions exceed 550 lines.** Pure-move splitting cannot put
   them under 550 because a whole function may not be cut (rule 1):
   - `CPostEffects::ColourFilter_Modern` = **606 lines** (2974-3579)
   - `CPostEffects::DrawSMAA` = **817 lines** (10368-11184)
   Options: **(a) recommended** — land them as one-function TUs with a
   documented waiver in the TU header (they are already isolated as their own
   TUs, which is the triage goal), then schedule two labelled *stage-2*
   refactor steps that extract internal stages into file-static helpers inside
   the same TU (behaviour-preserving, but not pure moves: proof = P + D + B +
   diff review + runtime receipts, no M expectation). **(b)** defer steps 16
   and 25 until the stage-2 refactors land first, so their TUs arrive <550.
   **(c)** leave them in the residue — rejected, the residue would stay
   >1,600 lines and the slim goal is lost. The rest of the 33-step plan is
   independent of this choice.
2. **`postfx_wfreceipt.cpp` (2757-2973) is fresh uncommitted work** from another
   lane's receipt rewrite (it sits in the 19:06Z growth). It is self-contained
   (`FxPost*` functions + `s_pfWf*` state) and is proposed as its own TU so no
   step edits `postfx_receipts.cpp/.h`. If the receipts lane prefers to own it,
   coordinate its move into `postfx_receipts.cpp` instead of creating step 10's
   file; only one lane may edit either file.
3. **Thin margins:** `postfx_ssao.cpp` (517), `postfx_ssao_overhaul.cpp` (511),
   `postfx_colourfilter_switch.cpp` (498), `postfx_radiosity_vcs.cpp` (484).
   Keep their headers ≤20 lines; if `postfx_ssao.cpp` needs more, move
   `ValidateSSAOOutput` + its comment (7819-7892, 74 lines) into its own TU.
4. **`postfx.cpp` and `build/skygfx.vcxproj` are dirty at snapshot** (another
   lane's work in progress). Step 0 must reconcile/commit those edits and take
   a fresh baseline before any split step starts; otherwise P/M/D proofs are
   against a moving target.
5. **`postfx_ivgrade.cpp` is data-only.** It has no functions to anchor by name;
   its manifest anchors are the bytecode array `g_ivGradePSBytes[]` and the
   `s_ivGradePS*` block. Keep the bytecode verbatim (no reformatting) so the M
   check on that range is a straight byte compare.

---

## 8. Step-by-step count summary

| Step | TU | Lines moved | Cumulative postfx.cpp (from 11,846) |
|---|---|---|---|
| 0 | (preflight: `postfx_internal.h`, baseline, vcxproj ClInclude) | 0 | 11,846 |
| 1 | `postfx_state.cpp` | 153 | 11,693 |
| 2 | `postfx_guard.cpp` | 464 | 11,229 |
| 3 | `postfx_utils.cpp` | 419 | 10,810 |
| 4 | `postfx_colorcycle.cpp` | 226 | 10,584 |
| 5 | `postfx_frontbuffer.cpp` | 151 | 10,433 |
| 6 | `postfx_luminance.cpp` | 410 | 10,023 |
| 7 | `postfx_ivgrade.cpp` | 263 | 9,760 |
| 8 | `postfx_newfx.cpp` | 451 | 9,309 |
| 9 | `postfx_fx_helpers.cpp` | 144 | 9,165 |
| 10 | `postfx_wfreceipt.cpp` | 217 | 8,948 |
| 11 | `postfx_radiosity_vcs.cpp` | 484 | 8,464 |
| 12 | `postfx_radiosity.cpp` | 348 | 8,116 |
| 13 | `postfx_radiosity_body.cpp` | 276 | 7,840 |
| 14 | `postfx_ivgrade_draw.cpp` | 329 | 7,511 |
| 15 | `postfx_colourfilter.cpp` | 426 | 7,085 |
| 16 | `postfx_colourfilter_modern.cpp` (waiver) | 606 | 6,479 |
| 17 | `postfx_colourfilter_dispatch.cpp` | 122 | 6,357 |
| 18 | `postfx_fx_passes.cpp` | 404 | 5,953 |
| 19 | `postfx_fx_post.cpp` | 214 | 5,739 |
| 20 | `postfx_depth.cpp` | 278 | 5,461 |
| 21 | `postfx_ssao.cpp` | 517 | 4,944 |
| 22 | `postfx_ssao_overhaul.cpp` | 511 | 4,433 |
| 23 | `postfx_smaa.cpp` | 367 | 4,066 |
| 24 | `postfx_smaa_init.cpp` | 246 | 3,820 |
| 25 | `postfx_smaa_pass.cpp` (waiver) | 817 | 3,003 |
| 26 | `postfx_ibl.cpp` | 377 | 2,626 |
| 27 | `postfx_normal.cpp` | 296 | 2,330 |
| 28 | `postfx_pipechain.cpp` | 312 | 2,018 |
| 29 | `postfx_pipechain_pass.cpp` | 330 | 1,688 |
| 30 | `postfx_atmos.cpp` | 419 | 1,269 |
| 31 | `postfx_reset.cpp` | 337 | 932 |
| 32 | `postfx_colourfilter_switch.cpp` | 498 | 434 |
| 33 | `postfx_finaleffects.cpp` | 167 | **267** |

Step count: **33 move steps** (+ preflight step 0). Final residue `postfx.cpp`:
**267 lines** (includes + `ReleaseDefaultPoolResources` + `Initialise_skygfx`).
Tile sizes: 27 TUs ≤ 470 source lines; 4 TUs 484-517; 2 waiver TUs 606 and 817.
Waves: W0 (step 0), W1 (1-7), W2 (8-10), W3 (11-13), W4 (14-17), W5 (18-19),
W6 (20-22), W7 (23-25), W8 (26-29), W9 (30-33).
