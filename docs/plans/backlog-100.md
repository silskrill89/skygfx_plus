# Backlog 100 - consolidated next-work list

Sources: every audit lane of 2026-12-19 (A/R/D/E/K/SC families) + the 20-lane and ImGui plans.
Tags: [S] = single-file mechanical fix (minutes in a lane), [M] = multi-file or judgment (a lane),
[L] = module port / needs in-game verification. Status: DONE (landed today), NEXT (this batch),
QUEUED.

## A. Shader guards (22)
1 [S][DONE 2026-12-20 L10] HairEnhance.hlsl normalize NaN guard (HairEnhance.hlsl:48)
2 [S][DONE 2026-12-20 L10] PBR_Lighting.hlsl D_GGX d guard (PBR_Lighting.hlsl:60-61)
3 [S][DONE 2026-12-20 L10] PBR_Lighting.hlsl pow saturate (PBR_Lighting.hlsl:77)
4 [S][DONE 2026-12-20 L10] buildingPipePS.hlsl sqrt(saturate) (buildingPipePS.hlsl:126)
5 [S][DONE 2026-12-20 L10] normMapBuildingPS.hlsl sqrt(saturate) (normMapBuildingPS.hlsl:40)
6 [S][DONE 2026-12-20 L10] buildingPipePS.hlsl + normMapBuildingPS normalize(UV) (buildingPipePS.hlsl:132, normMapBuildingPS.hlsl:46)
7 [S][DONE 2026-12-20 L10] SSAO_ps20.hlsl kernel normalize guard (SSAO_ps20.hlsl:85)
8 [S][DONE 2026-12-20 L10] GetViewPos denominator guards (SSAO_ps20.hlsl:97, SSAO.hlsl:152, SSAO_VertexDepth.hlsl:94)
9 [S][DONE 2026-12-20 L10] SkinSSS.hlsl normalize + pow saturate (SkinSSS.hlsl:63-83,100)
10 [S][DONE 2026-12-20 L10] CarPaint_Reflections.hlsl 1/specParams guards (CarPaint_Reflections.hlsl:118,126)
11 [S][DONE 2026-12-20 L6/L7/L10/L26] sphereBuildingVS.hlsl normalize(ReflPos.xy) guard (sphereBuildingVS.hlsl:43-45)
12 [S][DONE 2026-12-20 L6/L7/L10/L26] colorSpace.hlsl guards (colorSpace.hlsl:142,203,207,229-230)
13 [S][DONE 2026-12-20 L6/L7/L10/L26] unifiedPipe.hlsl guard (unifiedPipe.hlsl:152-153)
14 [S][DONE 2026-12-20 L6/L7/L10/L26] VehiclePaint_GTAIV.hlsl guards (VehiclePaint_GTAIV.hlsl:40,56-58,70)
15 [S][DONE 2026-12-20 L6/L7/L10/L26] VS eye-dir normalize guards (5 shaders: Water_VS, buildingPBRVS, neoVehiclePass1/2VS, pedPBRVS)
16 [S][DONE 2026-12-20 L6/L7/L10/L26] DynamicSky.hlsl guard (DynamicSky.hlsl:64)
17 [S][DONE 2026-12-20 L6/L7/L10/L26] Clamp.hlsl guard (Clamp.hlsl:14)
18 [S] VehiclePBR_Modern.hlsl:398,413,462,946 normalize(V+L)
19 [S] VehiclePBR_Modern.hlsl:164,693 normalize(lerp(N,...))
20 [S] SSAO.hlsl remaining unguarded sites
21 [S] SSAO_Temporal.hlsl remaining sites
22 [S] SSAO_VertexDepth remaining sites

## B. Config/INI (10)
23 [S][DONE 2026-12-20] envMapSize clamp [1,4096] + overflow guard (main.cpp:3313-3314)
24 [S][NEXT] radiosityFilterPasses clamp [0,6] (postfx) - needs postfx owner (postfx.cpp clamp)
25 [M] [Core]/[Ped]/[Effects] fallback: absent vs lane default
26 [S] noiseDetail vs stochasticTexturing single owner
27 [M] Wire-or-delete the 63 backported fields
28 [S] ambientFloor default align (0.10 vs documented 0.03)
29 [M] Legacy detection: minimal INI = fresh, case-insensitive keys
30 [S] Document remaining skipped save keys (qualityPreset, stochastic)
31 [M] INI key name-drift aliases (ambientClampEnable→ambientNightClamp...)
32 [S][DONE 2026-12-20] specCarFxVS: c35-c37 vs c36 register collision (vehiclePipe.cpp:30-35, REG_eyeSpec=44 relocated)

## C. Memory/crash safety (22)
33 [S][DONE 2026-12-20] RwMatrixInvert ignored return → identity fallback (vehiclePipe.cpp:295-300, 979, 1235, 1715, 1893, 2275, 3285; buildingPipe.cpp:175)
34 [S][DONE 2026-12-20] env UV div-zero guards (vehiclePipe.cpp:343-344, 436-437)
35 [M] RwCameraGetRaster unguarded (postfx 5 clusters)
36 [S][NEXT] texdb.txt malformed quote + hasdetail clamp - recon in L74
37 [S] PC_PlantsMgr ASSERT-only clamps → runtime clamps
38 [S] normalmap_plugin fxMaterials[10] clamp (dead file)
39 [S] normalmap_plugin strlen-2 underflow
40 [S] normalmap_plugin filename[128] overflow
41 [S] neoWaterdrops camera/frame null guards
42 [S] grainRaster/RwRasterLock unchecked
43 [S] strcpy extension-replace overflow (diagnostics, main)
44 [S] grass shader resource checks (main.cpp:1345)
45 [S] null instance material guards (building/vehicle)
46 [S] PC_PlantsMgr RpGeometryCreate ASSERT
47 [S] chars GetSurfaceLevel/RwRasterCreate checks
48 [S] SMAA.cpp include callback NULL
49 [M] classify statics non-reentrant
50 [S][DONE 2026-12-20] dbglog_throttle race + msg+14 overread (skygfx.h:108-152 CS lock; diagnostics.cpp:136 overread guard)
51 [S] normalmap.cpp:146 geom unchecked
52 [M] SMAA.cpp ctor zero-init + HRESULT bail
53 [M] SMAA.cpp LockRect checks
54 [S] forwardplus partial init A/B cleanup

## D. Render state (12)
55 [S] postfx:5882 PipeChainShader NULL bind
56 [S] SMAA tail sampler hygiene
57 [S] ColourFilter_PS2 VERTEXALPHA restore
58 [S] SetFilterMainColour_PS2 FOGENABLE/VERTEXALPHA restore
59 [M] neoCarpipe SpecularPass VS+s0-s3 restore
60 [M] neoCarpipe DiffusePass TSS + alpha L2/L3 restore
61 [M] neoWaterdrops FVF/streams/TSS/wrong-value literals
62 [S] sampler address/filter leaks across 10 postfx passes
63 [S] waterPipe_restoreRenderState sampler defaults
64 [S] DrawIVGrade CameraScope (SC3 flagged)
65 [M] postfx EffectsSuppressed enforcement
66 [S][DONE 2026-12-20] VehiclePBR s3 IBL availability gate c46.y (vehiclePipe.cpp:2692, 2982; s3 bind 2698, 2986)

## E. Depth/INTZ (8) - DEFERRED INDEFINITELY

depthHookEnable removed 2026-12-20 (user decision: it only causes bugs); depth-based postfx features are deferred indefinitely. Items 67-74 target the deleted INTZ hook and are kept for history only.

67 [M][DEFERRED INDEFINITELY] g_gameDS accept only swap-chain DS + format/MSAA check
68 [S][DEFERRED INDEFINITELY] INTZ support check vs real RT; g_intzChecked
69 [S][DEFERRED INDEFINITELY] detach: vtable restore + release
70 [S][DEFERRED INDEFINITELY] write-only state cleanup (g_dsWidth/Height, g_hookedDev)
71 [S][DEFERRED INDEFINITELY] thread contract: assert install thread
72 [M][DEFERRED INDEFINITELY] migrate all borrowers to DepthHook_GetDepthTexture
73 [S][DEFERRED INDEFINITELY] PostFX_CopyDepthToTexture F2/F5/F7/F8
74 [S][DEFERRED INDEFINITELY] RenderScene_before deferred-create queue for mid-frame RTs

## F. Raster/RT lifecycle (6)
75 [M] EnsureClassifyBuffer CAMERATEXTURE mid-frame guard
76 [M] SMAA area/search DYNAMIC textures in safe window
77 [S] IBL texture create SEH (guarded helper)
78 [S][DEFERRED INDEFINITELY] velocity texture create SEH
79 [M] RT registry + RtReleaseAll (K10 #1)
80 [S] envmap cadence reset-detection robustness (envFB NULL + identity)

## G. SMAA/postfx (10)
81 [S] SMAA_Temporal stale comments (~115 maxHistClamp)
82 [S] VCS radiosity init loop EndUpdate-after-failed-Begin
83 [S][DEFERRED INDEFINITELY] Edge-detect s3 velocity keyed on velocityBufferEnable
84 [M] SMAA HUD-in-history: hook move (needs in-game verify)
85 [S][DEFERRED INDEFINITELY] Remove dead SMAA_ps20 assets + SSAO_VertexDepth or wire them
86 [S] ssaoKernelSize/ssaoSampleCount wire or delete
87 [S][DONE 2026-12-20] xboxBuildingVS fallback: c36 fxParams / c37 envXform uploaded in the xbox building path (buildingPipe.cpp:1265-1266; register decls :65-66 REG_fxParams=36, REG_envXform=37; verified L5/L65). Note: the L5/L65 citation "buildingPipe.cpp:1874-1879" is stale line drift - that range is the bmSalt/vertex-alpha code.
88 [S] DrawPipeChain sampler restore list
89 [M] pipeChain classify RT reentrancy
90 [S] PERF_SCOPE gating on profilerEnable + in-memory aggregation

## H. Lighting/timecycle (10)
91 [M] Weather_Update clobbering interior/zone timecycle boxes
92 [S] Ped ambient override wrong global (0xC886E8 vs 0xC886C4) - runtime check
93 [S] Ped override exterior-only gate
94 [S] Ped ambient double-count in SSS pass
95 [M] Brightness pref applied twice (ambient getter + tonemap exposure)
96 [L] Unify the 7 day/night signals into one dayFactor
97 [M] Unify PBR ambient with water/tonemap ambient
98 [S] Env-map rendered before weather override (ordering)
99 [S] Streak knobs leaking into star brightness
100 [M] Auto-exposure: audit full range after L1 widening

## NEXT batch (9 lanes)
Lane A: items 1,2,3,9,10 (ps shader guards)
Lane B: items 4,5,6,7,8 (building/SSAO shader guards)
Lane C: items 23,24 (INI clamps)
Lane D: item 36 (texdb parser safety)
Lane E: items 33,34 (matrix invert + env UV guards)
Lane F: item 50 (dbglog throttle safety)
Lane G: item 32 (specCarFxVS register collision)
Lane H: item 87 (xboxBuildingVS fallback constants)
Lane I: item 66 (IBL availability gate)

Status 2026-12-20: shader items 1-17 plus 23, 32, 33, 34, 50, 66 DONE (Lanes A,B,E,F,G,I and the L6/L7/L10/L26 shader-guard work).
Lane C half-done (24 radiosityFilterPasses clamp still NEXT). Lane D (36) still NEXT (recon in L74), Lane H (87) DONE 2026-12-20.

## I. Crysis 1 parity goals (mapped 2026-12-20 from docs/Crysis 1 Feature Parity Roadmap.md)
C 1.  HDR rendering works (bright areas bloom, dark areas adapt)
C 2.  Shadows cascade across terrain
C 3.  4+ dynamic lights per object
C 4.  Water has waves, refraction, foam
C 5.  Trees bend in wind
C 6.  Terrain has multiple blended textures
C 7.  Moving objects have motion blur
C 8.  Camera DOF blurs background - DEFERRED INDEFINITELY (depth-based)
C 9.  Bright scenes bloom
C10.  Sun has visible rays - DEFERRED INDEFINITELY (depth-based)
C11.  All Crysis 1 features functional at Medium settings
C12.  30+ FPS on mid-range hardware
C13.  No visual artifacts
C14.  All features toggleable via INI

## J. New NEXT discovered 2026-12-20 (verified against tree)

- [M][NEXT] Glass IBL sky mix not ported: glass branch binds no s3/c28 (vehiclePipe.cpp:2469-2470 "s2/s3/s4/s5 have no consumer here"; s3 IBL binds only on the rubber/opaque paths at :2698, :2986). Needs s3 + c28 binding in the glass branch.
- [M][NEXT] Terrain splat has no live consumer: `terrainSplatPS` is declared (buildingPipe.cpp:26) but never assigned - the guard at :793/818 always sees NULL. Needs Config field + IDR_TERRAINSPLATPS resource + makePS + a VS exporting world normal/Z. `main_terrainSplat` already exists (buildingPipePS.hlsl:193).
- [S][NEXT] Water Gerstner shape constants not config-driven: waterWaveHeight/Scale/Speed + VS c11 exist (waterPipe.cpp:1196-1204, skygfx.h:582-584), but wavelengths 34 m/17 m and amplitude 0.16 are hardcoded (Water_VS.hlsl:92-96).
- Water_Parallax.hlsl waveNormal (TEXCOORD6): already consumed (Water_Parallax.hlsl:154, 745, 947, 1138) - no action.

### Fold-in 2026-12-20 (F17)

- [S][DONE 2026-12-20] W5 cloud hygiene parity: blend/write restore via `pipeDeviceStateSet` (`main.cpp:2544-2567`); unconditional Z restore (`main.cpp:2537-2543`).
- [S][DONE 2026-12-20] IDR_TREEALPHAPS 257 embedded (696-byte CSO, `resource.rc:114`); IDR_MIRROR_COMPOSITE 277 and IDR_CLOUDSSKYPS 255 are reserved-only (no CSO). ID range map in MASTER-TODO §5b.
- [S][DONE 2026-12-20 M5] TreeAlpha menu stub replaced by `extern void TreeAlpha_SetProfile(int fx);` (`debugmenu_ui.cpp:31`); `treeAlphaPS` double definition unified into `treeWind.cpp:31` (extern `pipelinecommon.cpp:17`, load `:990`) - unify lane dispatched.
- [S][DONE 2026-12-20 M9] Item 80 envmap reset-generation invalidation (`envmap.cpp:32-44`, `:103`, `:114`, `:145-147`).
- [M][DONE 2026-12-20] Modules landed: `statecontract` (L50), `coronaShield` (L35), `mirrorPass` phase 1 (L54), `spriteFlushShield` phase 1 (L44/L49), `treeWind` + `motion_fx` (L51).

### Fold-in 2026-12-20 analysis wave

Sources: AN/SI/ST/PA audit digest (MASTER-TODO §5c), DEBUG_PROTOCOL §9-10, `vehicle-parity-deltas.md`, `crash-recon-2026-12-20.md`. Every item spot-checked in the tree before listing.

- [S] `EDEDPluginAttach` never called - EDED plugin never attaches (`extendedplg.cpp:45`, decl `skygfx.h:1134`). Call from the attach/init path.
- [S] `TreeWind_UploadWindExt` never called (`motion_fx.cpp:362`, decl `treeWind.h:96`). Wire into the tree-wind pass or delete.
- [S][DEFERRED INDEFINITELY] `[RESET]` instrumentation lived in the depthhook Reset vtable hook - removed 2026-12-20 (depth hook deferred indefinitely). The 0x7F9A3C root cause remains open under a non-deferred owner.
- [M] ModeManager half-module: `ModeManager_*` symbols are inert stubs (`debugmenu_ui.cpp:992`). Finish or delete.
- [M] `WindTabel[]` extern with no definition in the tree (`PC_PlantsMgr.cpp:329`). Provide definition or wrapper.
- [M] 0x5DA610 wholesale replace by `normalmap_init()` vs other patches on the same body (`main.cpp:5107-5113`). Verify the prologue audit covers all orphaned patches.
- [M] Glass draw does not force ALPHABLENDENABLE nor restore the alpha-test bundle (`vehiclePipe.cpp:2857-2984`). Black windows on alpha 255/0 meshes.
- [M] 0x7F9A3C READ@0: HIGH hypothesis live `D3DPOOL_DEFAULT` at Reset (`crash-recon-2026-12-20.md:35`). Release-ordering fix once the `[RESET]` log confirms.
- [L] Vehicle parity: paint composite env-replaces at grazing (`VehiclePBR_Modern.hlsl:380-390`). Port the additive+cap composite.
- [L] Vehicle parity: body-alpha classification not ported (`vehiclePipe.cpp:2827-2829`). Needs TAC classes + paint-marker alpha + c48.w.

Verified DONE this wave (do not re-open): transparency VAs (`transparency.cpp:20-27`) · velocity HRESULT (`postfx.cpp:3897-3910`) · `Transparency_InstallHooks` (`main.cpp:5100`) · `s_spriteForceValid` (`spriteFlushShield.cpp:515-516`) · parity #6 (`vehiclePipe.cpp:2841-2850`) · parity #7 (`vehiclePipe.cpp:2853`) · parity #9 (`vehiclePipe.cpp:2788,2960`). (`[RESET]` instrumentation was in `depthhook.cpp` - superseded: depth hook removed 2026-12-20, deferred indefinitely.)

## K. Simplify program - smallest-first ladder (2026-12-20)

Same ladder as MASTER-TODO §10 (doctrine there). Tag = size of the lane that owns the rung: [S] single file, [M] multi-file/judgment, [L] module port / needs in-game verification. Append-only.

- [S] Include shaders: `shaders/include/*.hlsl` shared snippets (PBR_Common, colorSpace, Clamp, ...) - dedupe and guard once here, not per entry point.
- [S] Small shaders: single-purpose `shaders/ps|vs` entries - merge duplicates, drop dead entry points.
- [M] Shader cores: `VehiclePBR_Modern.hlsl`, `buildingPipePS.hlsl`, `Water_Parallax.hlsl` multi-entry bodies - one code path per feature, entry points as thin wrappers.
- [M] `treeWind` / `motion_fx`: tree system - one owner for wind state; wire or delete `TreeWind_UploadWindExt` (`motion_fx.cpp:362`).
- [L] `buildingPipe` / `vehiclePipe`: per-pipe callbacks - move shared work down into pipelinecommon instead of duplicating.
- [M] `coronaShield`: module with no callers yet - finish the hook or fold it back.
- [M] `pipelinecommon`: the shared home - absorb what the pipes duplicate; keep the shader-load table single-source.
- [L] Shadow contract: one documented owner for shadow maps/softness/cloud shadow constants - in-game verification required.
- [L] `postfx`: the big pass chain - only after the smaller homes are settled; split passes into their own files as they simplify.

### Fold-in 2026-12-20 deep-audit core (DA1)

- [S] `readIniFile` writes the global `config` instead of the target slot - nine reads (`main.cpp:3700-3701`, `3749-3750`, `3764`, `3868-3869`, `3882-3883`) -> `c->`.
- [M] Per-config settings in process globals with one-way latches (`main.cpp:3964` -> `extendedplg.cpp:22`; `iCanHasSunGlare` `main.cpp:3725-3729`) -> move into `Config`, derive capability flags per load.
- [M] Legacy debug menu enum tables (`debugmenu_ui.cpp:221-223`, `243`, `256`) -> one table per enum, rows always created.

### Fold-in 2026-12-20 deep-audit render-core

- [S] `FxFramePass` camera writes without `UFB_MarkCameraDirty()` (`postfx.cpp:4330-4392`) -> mark after each write.
- [S] SSAO history marked valid with no pass (`postfx.cpp:6638`, `6926-6928`) -> gate on `spanOk`.
- [S] Unbalanced fault-path restore (`postfx.cpp:7515`, `9389`) -> counted Suspend/Restore pair.

### Fold-in 2026-12-20 deep-audit postfx-passes

- [M] SMAA reads current-frame depth as history (`postfx.cpp:4957`, `postfx_temporal.cpp:481`) -> move the copy to the last consumer.
- [M] Quarter-res prepass publishes building-only depth globally (`buildingPipe.cpp:2724`, `skygfx.h:424`) -> private to SSAO.
- [S] Shadow contract leaks one texture ref per stencil pass (`shadowContract.cpp:109`) -> `Release` after the restore bind.

### Fold-in 2026-12-20 deep-audit world-pipes

- [S] Env-map plugin slot dereferenced unchecked in PS2/Xbox cbs (`buildingPipe.cpp:1367`, `1596`; `vehiclePipe.cpp:1486`, `1912`, `3566`, `4238`) -> guard like `buildingPipe.cpp:2599-2611`.
- [M] `BldDedupCache` stale after `TagRenderCB` (`buildingPipe.cpp:447-469`) -> invalidate after the tag path.
- [S] `CAR_MOBILE`/`CAR_ENV` no fallback - hole in the world (`vehiclePipe.cpp:4379-4388`) -> PS2 fallback like `:4396`.

### Fold-in 2026-12-20 deep-audit entities

- [L] Ragdoll raw `CPed*`, no pool/identity validation, never released (`ragdoll.cpp:534-549`, `575-590`, `610-623`) -> pool index + generation.
- [M] Ped contract not a no-op when disabled (`chars.cpp:1225-1302`, `chars.h:64-67`) -> wrap entry/exit in the config gate.
- [M] `applyImpulse` gets an absolute world position as COM-relative `rel_pos` (`ragdoll_death.cpp:815`, `831`; `dismember.cpp:480`) -> `worldPoint - COM`.

### Fold-in 2026-12-20 deep-audit extras-rw

- [M] `GetGameTime()` is not a clock (`dismember.cpp:119`, `CTimer.cpp:16`) -> one time unit in one helper.
- [S] `vehicles.ide` tokens keep leading whitespace (`vehicles.cpp:233`) -> trim.
- [S] `handling.cfg` parser can never parse a line (`vehicles.cpp:247`) -> fix the tokenizer.

### Fold-in 2026-12-20 deep-audit shaders

- [L] Six live PS over 512 slots (`pipelinecommon.cpp:871-874`) -> static variants via multi-entry (`fast_build.py:443-471`).
- [S] `HalfVec` unguarded in the live vehicle PBR PS (`VehiclePBR_Modern.hlsl:153`, `624`, `638`) -> `HalfVecSafe`.
- [S] `SSAO_Temporal` double-remaps its kernel hash (`SSAO_Temporal.hlsl:145`) -> `tapHash` directly.

### Fold-in 2026-12-20 deep-audit build-docs

- [S] `premake5.lua` decoy - regenerating kills the working build (`premake5.lua:3`, `72`) -> deprecate or match the vcxproj.
- [S] `build()` reports success on MSBuild failure (`tools/fast_build.py:678`) -> check the exit code.
- [S] `transparency.cpp` compiled twice (`build/skygfx.vcxproj:169`, `188`) -> drop the duplicate.

### Fold-in 2026-12-20 deep-audit legacy-toggles

- [L] No master OFF for the base renderer (`main.cpp:5372`, `53`; `skygfx.h:224`) -> master gate that reproduces vanilla.
- [M] Always-on exe patches with no INI key (`main.cpp:5553`, `5732`, `5336`) -> key each patch or document it.
- [S] Vanilla preset exists but is unreachable (`presets.cpp:176`, `skygfx.h:278`, `main.cpp:4055`) -> expose it.

### Fold-in 2026-12-20 rage family (summary)

- [L] Single-cascade sun shadow map (`rage-parity-matrix.md` §5, `rage-source-shadows.md:236` A1-A6) -> own R32F depth RT + full-screen composite.
- [S] Gloss-driven env mip for vehicle reflections (`rage-source-vehicles.md:295` #1) -> `tex2Dlod` mip from glossiness + env mip chain.
- [S] Water dielectric Fresnel IOR 1.33 (`rage-source-water.md:147` #1) -> new `WaterFresnelDielectric` helper + profile model.

### Fold-in 2026-12-20 veg family (summary)

- [M] Per-vertex grass sway with per-plant phase (`veg-O5-perf.md:40` V1) -> grass wind VS, retire the CPU matrix bend.
- [M] Per-vertex tree branch bend with painted stiffness (`veg-O5-perf.md:40` V2) -> `TreeWindRage.hlsl` + `TreeWind_UploadWindExt`.
- [S] Leaf translucency + cutout quality (`veg-O5-perf.md:40` V4, `veg-V4-leaves.md:17`) -> `TreeAlpha.hlsl`.
