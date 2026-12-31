# Dead-source inventory (row 85)

Snapshot: 2026-12-24 01:14 UTC working tree `C:\Dev\shaisse_hub\skygfx_plus` (branch
`expIV-work`, last commit 24d911a; working tree carries uncommitted build-system +
postfx-slim changes, so `build/skygfx.vcxproj` below is the WORKING-TREE file, not HEAD).
Written: `docs/reports/dead-source-inventory.md` only; no source, shader, vcxproj or INI
file was modified.

Board row: `docs/plans/next-lanes.md:882` (row 85). That text predates several
refactors; every citation in it was re-verified against the current tree in §1 —
two of its six items no longer hold (`chars_init`/`chars_shutdown` are wired;
`TreeWind_UploadWindExt` is absent), and every cited line number has moved.

## 0. Bottom line

1. **`src/` currently holds 167 .cpp files; 153 are `ClCompile`d** by the working-tree
   `build/skygfx.vcxproj`; 14 are excluded (8 of them were compiled in HEAD and were
   dropped by the uncommitted project edits; 6 have never been compiled here). Three
   `ClCompile` entries are commented out: `src\core\config.cpp` (missing on disk,
   `vcxproj:204`) and `normalmap_plugin.cpp` / `SMAA.cpp` (`vcxproj:353-354`).
2. **9 headers are unreachable** from any compiled TU; the biggest is the 351-line
   self-archived `building_materials.h`, followed by the legacy `SMAA.h` and
   `PostFXPipeline.h`.
3. **The single highest-impact dead symbol is `EDEDPluginAttach`.** Upstream's
   `myPluginAttach` chained it (`e8cc550:src/main.cpp:850`); the current
   `main_hooks.cpp:125` stops at `TexDBPluginAttach()`, so `ededAtmOffset` stays 0 and
   every `DefinedVertexShader::WIND` branch is unreachable.
4. **Two roadsign hooks were dropped wholesale in commit 544a6d2** (`0x6FED44`,
   `0x6FF236`), leaving `CreateRoadsignTexture_RwTextureSetName` and
   `CreateRoadsignAtomicA_RpAtomicSetGeometry` defined but never injected.
5. **The shadows module facade is deliberately dormant** (`shadows.cpp:3-8` says so):
   20 of its entry points have zero external references; only `Shadows_Init`,
   `Shadows_Shutdown`, `Shadows_InstallLegacyFixes` and the contract composite path
   are wired. `shadows.h:194` advertises `Shadows_InstallHooks` as called from
   `installDeferredHooks()` — it is not (stale comment).
6. **`ModeManager_*` is an inert stub set** (`debugmenu_ui.cpp:1916-1936`): the menu
   calls `GetMode`/`IsOwnedKey`/`GetOwnedValue`/`GetAlias` (menu_rows/menu_settings/
   menu_sections) but they always return `MODE_NONE`/false; `SetMode`/`Disengage` have
   no callers at all; `Init`/`ApplyMode`/`RefreshBase`/`ClearLatch`/`RegisterListener`/
   `GetOwnedCount` are declared in `modeManager.h` and never defined.
7. **`particles_gpu.cpp` is unwired, not merely config-off**: it is compiled
   (`vcxproj:293`) and `gpuParticlesEnable` defaults 0 (`main_config.cpp:2234`), but no
   code calls `GPUParticles_Init/Shutdown/WakeSpawnFromTempBuffer/FrameFlush` even
   if the key is turned on.
8. **`DrawProfilerTab` is an orphaned menu pane** (`menu_sections.cpp:539`): the
   section registry has no Profiler entry; `PfDraw/PfBindPS/PfBindVS` are never
   called either, so even if the pane were wired the draw/bind tables would be empty
   (menu_sections.cpp:632 already says so).

## 1. Row-85 claim reconciliation

| row-85 claim (`next-lanes.md:882`) | verified in current tree | verdict |
|---|---|---|
| `Shadows_LegacyDecalAlpha` no caller, `shadows.cpp:640`, decl `shadows.h:332` | def `src/render/shadows.cpp:643` (comment block starts :640), decl `src/render/shadows.h:353`; 0 callers | claim TRUE, line numbers stale (offset +3 def, +21 decl) |
| `chars_init`/`chars_shutdown` no callers (`chars.h:48-49`) | defs `src/entities/chars.cpp:18,54`, decls `src/entities/chars.h:19-20`; CALLED at `src/core/main.cpp:635` and `:855` | STALE: both are wired; row claim should be dropped |
| `EDEDPluginAttach` never called (`extendedplg.cpp:45`) | def `src/rw/extendedplg.cpp:75`, decl `src/skygfx.h:1314`; 0 callers; upstream `e8cc550:src/main.cpp:850` chained it | claim TRUE, line stale; accidental (see §5 WIRE) |
| `TreeWind_UploadWindExt` never called (`motion_fx.cpp:362`, decl `treeWind.h:96`) | no definition anywhere in `src/`; only a comment at `src/render/pipeline_veg.h:18`; `treeWind.h` is 130 lines and has no such line | STALE: symbol already removed |
| `ModeManager_*` inert stubs (`debugmenu_ui.cpp:992`) | stubs at `src/core/debugmenu_ui.cpp:1919-1936`; header `src/core/modeManager.h` (10 declarations, 6 undefined) | claim TRUE, line stale; dormant by design (BACKPORT-TODO) |
| temporal framework dead (`temporal.cpp:182`) | 15 `Temporal_*` defs in `src/render/temporal.cpp:94-318`; file not in vcxproj; `Temporal_PingPongSwap` at :182 | claim TRUE; excluded TU (see §3) |

## 2. Build-set facts (working-tree `build/skygfx.vcxproj`, 01:08Z)

- `ClCompile` entries under `src/`: **153** (plus 6 imgui `.cpp` outside `src/` and the
  vendored bullet `third_party/bullet` list).
- `.cpp` files on disk under `src/`: **167** -> **14 excluded**, listed in §3.
- Commented-out `ClCompile`: `..\src\core\config.cpp` (`vcxproj:204`, file absent)
  `..\src\rw\normalmap_plugin.cpp` (`:353`), `..\src\render\SMAA.cpp` (`:354`).
- HEAD vs working tree: HEAD compiled `HLSL_hook.cpp`, `menu_inject.cpp`, `test.cpp`,
  `custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`, `xbox_mode.cpp`;
  the working-tree project removed all 8 and added most of the render/core split files
  (plus `gta5_mode.cpp` at `:243` and `particles_gpu.cpp` at `:293`).
- `premake5.lua` is a documented decoy (`premake5.lua:1-20`); its `files { "src/*" }`
  globs would re-add every excluded file if anyone ran it — do not.
- `build/skygfx.vcxproj.filters` is older than the project (deep-audit-build-docs.md:73).

## 3. Excluded translation units (not compiled, callers moot)

| file | size | why excluded | symbols / callers | recommended action |
|---|---|---|---|---|
| `src/core/menu_inject.cpp` | 21.9 KB | compiled in HEAD; removed from working-tree vcxproj; only install call commented out (main_hooks.cpp:558 `// menu_inject_init();`) | Native CMenuManager page injection replaced by the ImGui menu. Symbols: menu_inject_init:514, draw_skygfx_options:373, handle_skygfx_input:452, build_skygfx_screen:191, patch_screens_table:227, font_ready:361. | DELETE with menu_inject.h (or archive); keep-inert only if the native pause-menu page is revived |
| `src/core/test.cpp` | 0.9 KB | never built (no vcxproj entry, no callers) | Scratch `dumpMenu` at :25 only. | DELETE |
| `src/extras/skygfx_bridge.cpp` | 3.5 KB | never built (no vcxproj entry) | Shared-memory IPC bridge: Bridge_Init:35, Bridge_SendCommand:89, Bridge_ReceiveCommand:115, Bridge_GetPendingCount:132 (all exported). 0 callers in src. | DELETE or KEEP-INERT (archive under docs/Future Features) |
| `src/render/PC_PlantsMgr.cpp` | 63.7 KB | never built (no vcxproj entry; veg-O1-grass.md:15) | Upstream plant manager island: CPlantMgr::Shutdown:138, Initialise (overlay):467, Render:397, UpdateAmbientColor:284, CalculateWindBending:335, PreUpdateOnceForNewCameraPos:192, … 0 callers in src. Live grass path is main_grass.cpp (CPlantMgr_Initialise:282 hooked main.cpp:637). | DELETE or archive (never compiled; 1,736 lines) |
| `src/render/PC_PlantsMgr_overlay.cpp` | 30.3 KB | never built (no vcxproj entry) | CPlantSurfPropMgr + CGrassRenderer::Initialise:1120, LoadPlantRaster:116, SetupUVs:184, etc. | DELETE or archive |
| `src/render/SMAA.cpp` | 14.4 KB | commented out in vcxproj:354 (`<!-- <ClCompile …> -->`) | Legacy D3DX SMAA class, never instantiated; SMAA.h unreachable see §4. Live SMAA is postfx_smaa*.cpp. | DELETE SMAA.cpp/.h/EdgeDetection.h; keep AreaTex.h/SearchTex.h (used by postfx_smaa.cpp) |
| `src/render/custom_mode.cpp` | 5.6 KB | not built (removed from HEAD project) | CustomMode_ApplyDefaults:68, CustomMode_GetPreset:172. 0 callers. | DELETE or archive with the other mode files |
| `src/render/mobile.cpp` | 3.1 KB | not built (removed from HEAD project) | MobileMode_ApplyDefaults:61, MobileMode_GetPreset:104. 0 callers. | DELETE or archive |
| `src/render/pc_patched_mode.cpp` | 3.4 KB | not built (removed from HEAD project) | PCPatchedMode_ApplyDefaults:62, PCPatchedMode_GetPreset:109. 0 callers. | DELETE or archive |
| `src/render/ps2_mode.cpp` | 3.6 KB | not built (removed from HEAD project) | PS2Mode_ApplyDefaults:65, PS2Mode_GetPreset:110. 0 callers. | DELETE or archive |
| `src/render/xbox_mode.cpp` | 3.2 KB | not built (removed from HEAD project) | XboxMode_ApplyDefaults:61, XboxMode_GetPreset:108. 0 callers. | DELETE or archive |
| `src/render/temporal.cpp` | 11.4 KB | not built (no vcxproj entry; deep-audit-postfx-passes.md L7) | 15 Temporal_* functions (BeginFrame:94, Frame:99, Reset:104, ReleaseAllTargets:111, ViewportKey:123, MakeKey:135, Invalidate:146, IsFresh:161, MarkWritten:167, PingPongInit:176, PingPongSwap:182, TargetEnsure:212, ViewProj:281, StoreReproject:286, BlendFromDt:318). 0 external callers; postfx_temporal.cpp re-implements the math. temporal.h is still #included by several postfx TUs (dead include). | DELETE temporal.cpp/.h and the dead includes; also stop premake5.lua globbing it |
| `src/rw/HLSL_hook.cpp` | 1.4 KB | not built (removed from HEAD project) | HLSL::CompileVertexShader:7, CompilePixelShader:13 (both return nullptr), LoadShaderFromFile:19. HLSL_hook.h unreachable. | DELETE HLSL_hook.cpp/.h |
| `src/rw/normalmap_plugin.cpp` | 42.1 KB | commented out in vcxproj:353 (`<!-- <ClCompile …> -->`) | Standalone DK22Pac plugin duplicate with its own DllMain; deep-audit-extras-rw.md S23 ('dead duplicate'). Live path is normalmap.cpp + normmap_stubs.cpp. | DELETE (docs/reports/deep-audit-extras-rw.md already recommends) |

Tier note: `menu_inject.cpp`, `test.cpp`, `HLSL_hook.cpp`, `xbox_mode.cpp`,
`pc_patched_mode.cpp`, `mobile.cpp`, `ps2_mode.cpp`, `custom_mode.cpp` were compiled in
HEAD and dropped by the working-tree vcxproj (accidental-looking for the mode files,
intentional for `menu_inject` — its only install call is commented at
`main_hooks.cpp:558` — and neither `test.cpp` nor `HLSL_hook.cpp` has any caller).
`skygfx_bridge.cpp`, `temporal.cpp`, `PC_PlantsMgr*.cpp`, `SMAA.cpp`,
`normalmap_plugin.cpp` have never been compiled in this repo (deep-audit-build-docs.md:73;
deep-audit-postfx-passes.md L7; veg-O1-grass.md:15).

## 4. Unreachable headers (no compiled TU includes them directly or transitively)

| header | lines | included by | status | recommended action |
|---|---|---|---|---|
| `src/core/hooks.h` | 27 | 0 includers | Describes InstallAllHooks / InjectDelayedPatches; no file includes it. | DELETE |
| `src/entities/chars_render.h` | 7 | 0 includers | Doc-only note, no declarations. | DELETE (or keep as doc note in chars_shared.h) |
| `src/render/EdgeDetection.h` | 146 | only SMAA.cpp (excluded) | Legacy D3DX EdgeDetection class; unreachable. | DELETE with SMAA |
| `src/render/GrassSystem.h` | 54 | 0 includers | Obsolete grass header; duplicates PC_GrassRenderer/PC_PlantsMgr declarations (menu_settings.cpp:1240 ignores it). | DELETE |
| `src/render/PostFXPipeline.h` | 103 | 0 includers | Legacy D3DX PostFXPipeline class (getConfig/setLUTTexture/setDepthTexture/setNormalTexture unused). | DELETE |
| `src/render/SMAA.h` | 177 | only SMAA.cpp (excluded) | Legacy D3DX SMAA class. | DELETE with SMAA |
| `src/render/building_materials.h` | 351 | 0 includers | Header self-declares ARCHIVED (UN4), superseded by MaterialRecord; all Bm*/BuildingMaterials_* functions unreferenced. | KEEP-INERT (archive) or DELETE |
| `src/render/pipeline_veg.h` | 36 | 0 includers | Contract-only comments (VS constant reservations); names TreeWind_UploadWindExt at :18 as already gone. | DELETE or move comments |
| `src/rw/HLSL_hook.h` | 11 | only HLSL_hook.cpp (excluded) | Unused shader helper header. | DELETE |

`AreaTex.h` and `SearchTex.h` are clean: despite their size they are included by
`postfx_smaa.cpp` (compiled). `src/entities/chars_render.h` is doc-only (7 lines).

## 5. In-build caller-less definitions — WIRE (lost call site; accidental)

Every entry has zero references outside its own header prototypes (verified by full-word
search over `src/` with comments/strings stripped, then manual review). None of these files is
in the excluded set.

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `CreateRoadsignTexture_RwTextureSetName` | `src/core/main_misc.cpp:143` | `— (hooked by address)` | 0 callers. Upstream e8cc550 wired `InjectHook(0x6FED44, …)` (`e8cc550:src/main.cpp:1767`); commit 544a6d2 (2026-06-24) deleted that line and 0x6FF236; `git grep 6FED44 HEAD -- src` = 0 hits. | WIRE: re-add `InjectHook(0x6FED44, CreateRoadsignTexture_RwTextureSetName)` in main_hooks.cpp (or delete) |
| `CreateRoadsignAtomicA_RpAtomicSetGeometry` | `src/core/main_misc.cpp:172` | `— (hooked by address)` | 0 callers. Same dropped pair: upstream `InjectHook(0x6FF236, …)` deleted in 544a6d2. | WIRE: re-add `InjectHook(0x6FF236, …)` in main_hooks.cpp (or delete) |
| `EDEDPluginAttach` | `src/rw/extendedplg.cpp:75` | `src/skygfx.h:1314` | 0 callers. Upstream `myPluginAttach` chained `… && EDEDPluginAttach()` (`e8cc550:src/main.cpp:850`); current `myPluginAttach` (main_hooks.cpp:125) ends at `TexDBPluginAttach()`. Consequence: `ededAtmOffset` stays 0, `GetDefinedShader` (extendedplg.cpp:13-22) always returns DEFAULT, so every `DefinedVertexShader::WIND` branch (buildingPipe.cpp:1938,2331,3452; motion_fx.cpp:216) is dead. | WIRE: append `&& EDEDPluginAttach()` in main_hooks.cpp:125 |
| `DrawProfilerTab` | `src/core/menu_sections.cpp:539` | `— (file-static)` | 0 callers. `s_menuSections` (menu_sections.cpp:75-180) has no Profiler section and no `drawFn` points here; the profiler rows are reachable only through the Advanced pane (menu_sections.cpp:291-295). The timing table/notify pane is unreachable. | WIRE: add a Profiler MenuSection with this drawFn, or DELETE the function |
| `UI_ImGuiCreateDeviceObjects` | `src/core/debugmenu_ui.cpp:1811` | `src/core/debugmenu_theme.h:87` | 0 callers. Reset path calls only `UI_ImGuiInvalidateDeviceObjects()` (postfx_reset.cpp:323); the header contract (debugmenu_theme.h:79-87) says depthhook calls both around Reset, but depthhook is now an inert stub and there is no post-Reset call. | WIRE in postfx_reset.cpp post-Reset leg (or DELETE; ImGui recreates lazily on next NewFrame) |
| `InvalidateSurfaceTypeCache` | `src/extras/brdfLibrary.h:623` | `— (inline in header)` | 0 callers. Comment says to call from building-pipe release / device-reset path; no reset path calls it (brdfClassCache is live via GetSurfaceTypeFromMaterial buildingPipe.cpp:3803). | WIRE into postfx reset / pipe release (low) or DELETE |
| `VehShaders_ResetSurfaceMemo` | `src/extras/veh_shaders.cpp:592` | `— (no decl)` | 0 callers. Comment says to call from a texture/pipe release path; none exists. | WIRE into the release/reset path (low) or DELETE |
| `diag_ringDump` | `src/core/diagnostics.cpp:293` | `src/skygfx.h:172` | 0 callers. Crash-context ring dump is not invoked by crashhandler.cpp (its dumps call diag_sampleRenderPhase / diag_flushLogTry only). | WIRE into the crash dump path or DELETE |
| `diag_lookupScope` | `src/core/diagnostics.cpp:337` | `src/skygfx.h:168` | 0 callers. Scope tags are registered (diag_registerScope, postfx.cpp:337-344) but never resolved on a fault. | WIRE into the crash dump backtrace hint or DELETE |
| `PfDraw` | `src/core/diagnostics.cpp:1816` | `src/core/diagnostics.h:163` | 0 callers. Profiler draw counters are never fed; menu_sections.cpp:632 already prints '(none - PfBindPS/PfBindVS are not called yet)'. | WIRE at the draw choke-point or DELETE |
| `PfBindPS` | `src/core/diagnostics.cpp:1842` | `src/core/diagnostics.h:164` | 0 callers (same as PfDraw). | WIRE or DELETE |
| `PfBindVS` | `src/core/diagnostics.cpp:1855` | `src/core/diagnostics.h:165` | 0 callers (same as PfDraw). | WIRE or DELETE |
| `diag_shutdown` | `src/core/diagnostics.cpp:151` | `src/core/diagnostics.h:53` | 0 callers. DLL_PROCESS_DETACH path (main.cpp:826-910) does not call it; log handle is left to the OS. | WIRE at detach or DELETE |
| `diag_removeVEH` | `src/core/diagnostics.cpp:1110` | `src/core/diagnostics.h:68` | 0 callers; VEH installed at main.cpp:549 and never removed. | DELETE (detach never calls RW/D3D/VEH teardown by policy) |

## 6. In-build caller-less definitions — KEEP-INERT (dormant by design / documented seam)

These are intentionally dormant: documented inert stubs, retired chains, macro-gated
facades, or attribute/debug helpers. Keep as-is unless a cleanup pass wants the decls gone.

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `ModeManager_SetMode` | `src/core/debugmenu_ui.cpp:1920` | `src/core/modeManager.h:67` | Inert stub (debugmenu_ui.cpp:1916-1924 comment 'Inert stub: the active mode is always NONE'); 0 callers. menu_sections.cpp:4-9 comment says clicking a radio row runs it but no call site exists. | KEEP-INERT (or delete UI rows): wiring needs a modeManager.cpp backport, absent from src/ |
| `ModeManager_Disengage` | `src/core/debugmenu_ui.cpp:1921` | `src/core/modeManager.h:74` | Inert stub; 0 callers. | KEEP-INERT |
| `ModeManager_GetMode / GetOwnedValue / IsOwnedKey / GetAlias` | `src/core/debugmenu_ui.cpp:1919-1936` | `src/core/modeManager.h:87,99,105,102` | Called by the menu (menu_rows.cpp:311,313,326; menu_settings.cpp:2092-2104; menu_sections.cpp:818) but every stub returns MODE_NONE/false, so the MODE badge/radio UI is inert. Declared but never defined: ModeManager_Init, ApplyMode, RefreshBase, ClearLatch, RegisterListener, GetOwnedCount (modeManager.h:52,62,84,120,125,109). | KEEP-INERT (whole ModeManager facade is a documented BACKPORT-TODO stub) |
| `ShadowContract_SetAutoEnable` | `src/render/shadowContract.cpp:123` | `src/render/shadowContract.h:106` | 0 callers; TODO(hook) M3 at shadows.cpp:201 names this call explicitly. | KEEP-INERT (M3 seam) |
| `Shadows_InstallHooks` | `src/render/shadows.cpp:259` | `src/render/shadows.h:194` | 0 callers; shadows.h:194 comment says 'from installDeferredHooks(); mode-gated' but installDeferredHooks (main_hooks.cpp:138-170) never calls it. Body is TODO(hook) M2 and only latches. | KEEP-INERT (M2/M3); fix the stale header comment |
| `Shadows_FrameBegin` | `src/render/shadows.cpp:277` | `src/render/shadows.h:208` | 0 callers; no shadow frame bracket (TODO(hook) M3/M5). | KEEP-INERT (M3 seam) |
| `Shadows_FrameEnd` | `src/render/shadows.cpp:288` | `src/render/shadows.h:209` | 0 callers. | KEEP-INERT (M3 seam) |
| `Shadows_GetMode` | `src/render/shadows.cpp:328` | `src/render/shadows.h:216` | 0 callers; facade getter. | KEEP-INERT |
| `Shadows_RestartPending` | `src/render/shadows.cpp:365` | `src/render/shadows.h:229` | 0 callers; facade getter. | KEEP-INERT |
| `Shadows_ProfileFor` | `src/render/shadows.cpp:448` | `src/render/shadows.h:270` | 0 callers; facade policy getter. | KEEP-INERT |
| `Shadows_MakeDecalOpacity` | `src/render/shadows.cpp:594` | `src/render/shadows.h:325` | 0 callers (the live decal opacity path is Shadows_DecalOpacity via shadowContract composite). | KEEP-INERT or DELETE |
| `Shadows_LegacyDecalAlpha` | `src/render/shadows.cpp:643` | `src/render/shadows.h:353` | 0 callers; documented M2 wrapper 'that routes it through Shadows_DecalOpacity' (shadows.cpp:10-13). The live formula is consumed by ShadowContract_CompositeDecalColor. | KEEP-INERT or DELETE (row-85 claim verified) |
| `Shadows_SetField` | `src/render/shadows.cpp:788` | `src/render/shadows.h:359` | 0 callers; shadow debug-menu bridge (menu rows use the legacy debugmenu vars instead). | KEEP-INERT |
| `Shadows_SetVolumeProfiled` | `src/render/shadows.cpp:873` | `src/render/shadows.h:361` | 0 callers. | KEEP-INERT |
| `Shadows_SetDecalBiasMode` | `src/render/shadows.cpp:879` | `src/render/shadows.h:362` | 0 callers. | KEEP-INERT |
| `Shadows_SetNearPlaneMode` | `src/render/shadows.cpp:885` | `src/render/shadows.h:363` | 0 callers. | KEEP-INERT |
| `Shadows_SetPedShadows` | `src/render/shadows.cpp:891` | `src/render/shadows.h:364` | 0 callers. | KEEP-INERT |
| `Shadows_SetStencilShadows` | `src/render/shadows.cpp:897` | `src/render/shadows.h:365` | 0 callers. | KEEP-INERT |
| `Shadows_SetInteriorSun` | `src/render/shadows.cpp:903` | `src/render/shadows.h:366` | 0 callers. | KEEP-INERT |
| `Shadows_PedQuality` | `src/render/shadows.cpp:913` | `src/render/shadows.h:370` | 0 callers. | KEEP-INERT |
| `Shadows_StencilQuality` | `src/render/shadows.cpp:919` | `src/render/shadows.h:371` | 0 callers. | KEEP-INERT |
| `Shadows_LastReceipt` | `src/render/shadows.cpp:999` | `src/render/shadows.h:385` | 0 callers. | KEEP-INERT |
| `Shadows_GetStats` | `src/render/shadows.cpp:1008` | `src/render/shadows.h:386` | 0 callers. | KEEP-INERT |
| `Shadows_Fault` | `src/render/shadows.cpp:1039` | `src/render/shadows.h:395` | 0 callers. | KEEP-INERT |
| `GPUParticles_Init` | `src/render/particles_gpu.cpp:191` | `src/render/particles_gpu.h:142` | 0 callers; cfg gate `gpuParticlesEnable` defaults 0 (main_config.cpp:2234). Module compiled (vcxproj:293); no lifecycle hook installs/calls it even with the gate on. | KEEP-INERT (wire at init/water flush when BACKPORT-TODO lands) |
| `GPUParticles_Shutdown` | `src/render/particles_gpu.cpp:229` | `src/render/particles_gpu.h:146` | 0 callers. | KEEP-INERT |
| `GPUParticles_WakeSpawnFromTempBuffer` | `src/render/particles_gpu.cpp:265` | `src/render/particles_gpu.h:156` | 0 callers; file header notes 'this tree has no wake flush hook yet'. | KEEP-INERT |
| `GPUParticles_FrameFlush` | `src/render/particles_gpu.cpp:365` | `src/render/particles_gpu.h:162` | 0 callers; GPUParticles_Render is called in-file at particles_gpu.cpp:416 from FrameFlush only. | KEEP-INERT |
| `GetTimecycleAmbientRaw` | `src/render/pipeline_ambient.cpp:759` | `src/skygfx.h:1672` | 0 callers; documented RETIRED chain (pipeline_ambient.cpp:38-49: 'Verified ZERO callers in src/'); would return {0,0,0}. | KEEP-INERT (or delete the three decls) |
| `GetLightsMult` | `src/render/pipeline_ambient.cpp:766` | `src/skygfx.h:1674` | 0 callers; retired accessor. | KEEP-INERT |
| `UpdateTimecycleLighting` | `src/render/pipeline_ambient.cpp:773` | `src/skygfx.h:1675` | 0 callers; body is #if 0 RETIRED (pipeline_ambient.cpp:775). buildingPipe.cpp:549-558 says deliberately never called. | KEEP-INERT |
| `stateTxnBeginBlock` | `src/render/state_txn.cpp:93` | `src/render/statecontract.h:191` | 0 callers; CE-01 state-block path is half-wired: StateContract_ReleaseDeviceBlocks is called (postfx_reset.cpp:174) but no txn opens with D3DSBT_ALL block. | KEEP-INERT or DELETE |
| `stateTxnSetPass` | `src/render/state_txn.cpp:113` | `src/render/statecontract.h:193` | 0 callers (ce-01 pass label). | KEEP-INERT or DELETE |
| `SunShadow_Describe` | `src/render/sunShadow.cpp:188` | `src/render/sunShadow.h:35` | 0 callers; diagnostic summary writer. Rest of the module IS wired: SetEnabled main_config.cpp:540, Begin/End buildingPipe.cpp:4226-4235, Composite postfx_colourfilter_switch.cpp:306, ReleaseResources postfx.cpp:185. | KEEP-INERT (diagnostic helper) |
| `TexAlpha_Classify` | `src/render/texalpha.cpp:458` | `src/render/texalpha.h:108` | 0 callers; named as a future dependency in particles_gpu.cpp:18. | KEEP-INERT |
| `SkyNoise::PerlinTileable2` | `src/render/utilitynoise.cpp:466` | `src/render/noise.h:51` | 0 callers; CPU mirror helper (Init/BindAndUpload/UniversalSize are wired from pipelinecommon.cpp:16-41). | KEEP-INERT |
| `SkyNoise::FbmTileable2` | `src/render/utilitynoise.cpp:473` | `src/render/noise.h:52` | 0 callers. | KEEP-INERT |
| `SkyNoise::WorleyFbm2` | `src/render/utilitynoise.cpp:514` | `src/render/noise.h:54` | 0 callers. | KEEP-INERT |
| `SkyNoise::White2` | `src/render/utilitynoise.cpp:531` | `src/render/noise.h:55` | 0 callers. | KEEP-INERT |
| `SkyNoise::BlueNoise2` | `src/render/utilitynoise.cpp:537` | `src/render/noise.h:56` | 0 callers. | KEEP-INERT |
| `SkyNoise::CloudDensity` | `src/render/utilitynoise.cpp:560` | `src/render/noise.h:63` | 0 callers. | KEEP-INERT |
| `MirrorResetShaderLatches` | `src/render/mirrorPass.cpp:743` | `src/render/mirrorPass.h:36` | 0 callers; comment at mirrorPass.cpp:232-241 says the c0/c1 shadow is device-keyed and self-healing, 'no external caller required'. | KEEP-INERT |
| `MotionFxClockSeconds` | `src/render/motion_fx.cpp:328` | `src/render/motion_fx.h:34` | 0 callers; motion_fx.h:12 declares it the only family clock, no consumer yet. | KEEP-INERT |
| `GTA5_Init` | `src/render/gta5_mode.cpp:33` | `src/render/gta5_mode.h:29` | 0 callers; stub lifecycle seam (file header: RAGE-3/4/5/7 lanes will fill). | KEEP-INERT |
| `GTA5_Shutdown` | `src/render/gta5_mode.cpp:40` | `src/render/gta5_mode.h:30` | 0 callers; stub seam. | KEEP-INERT |
| `DepthHook_Install` | `src/render/depthhook.cpp:34` | `src/skygfx.h:1405; src/render/depthhook.h:25` | 0 callers; inert stub by design after the depth hook was removed (depthhook.cpp:1-8). Kept for consumers that compile against the API. | KEEP-INERT (or delete stub + decl) |
| `Transparency_SetZEnabled` | `src/render/transparency.cpp:267` | `src/render/transparency.h:58` | 0 callers; lineage depth-triple writer kept verbatim (header:53-63); window path uses Transparency_BeginDraw/EndDraw. | KEEP-INERT or DELETE |
| `Transparency_SetZWrite` | `src/render/transparency.cpp:275` | `src/render/transparency.h:59` | 0 callers. | KEEP-INERT or DELETE |
| `Transparency_SetZFunc` | `src/render/transparency.cpp:283` | `src/render/transparency.h:60` | 0 callers. | KEEP-INERT or DELETE |
| `Transparency_IsOpen` | `src/render/transparency.cpp:333` | `src/render/transparency.h:75` | 0 callers. | KEEP-INERT or DELETE |
| `InteriorShadows_InstallHooks` | `src/render/interior_shadows.cpp:543` | `src/render/interior_shadows.h:115` | 0 callers; documented retired no-op (interior_shadows.h:113-115; main_hooks.cpp:169-170 says bracket lives in RenderScene_before/after). | DELETE (retired no-op) or KEEP-INERT |

## 7. In-build caller-less definitions — DELETE (dead leftovers, superseded duplicates, #if 0)

Zero callers and no documented future seam; most are stale copies or names whose feature
was superseded. Line numbers are the definition signature line as reported by `grep -n`.

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `UploadUnifiedConstants` | `src/core/debugmenu_ui.cpp:363` | `src/skygfx.h:1444` | 0 callers; body starts with `return;` and the comment 'DEAD CODE: never called … unified pipeline was never integrated' (debugmenu_ui.cpp:358-363). | DELETE |
| `UI_ImGuiIsInitialized` | `src/core/debugmenu_ui.cpp:1799` | `src/core/debugmenu_theme.h:84` | 0 callers; trivial getter over s_uiImGuiInitialized. | DELETE |
| `diag_heartbeat` | `src/core/diagnostics.cpp:830` | `src/core/diagnostics.h:107` | 0 callers; watchdog deliberately removed (main.cpp:550: 'heartbeat() is never called, causes false freeze dialog'). | DELETE |
| `diag_startWatchdog` | `src/core/diagnostics.cpp:900` | `src/core/diagnostics.h:110` | 0 callers; call removed at main.cpp:550. | DELETE |
| `diag_stopWatchdog` | `src/core/diagnostics.cpp:907` | `src/core/diagnostics.h:113` | 0 callers. | DELETE |
| `diag_renderPassId` | `src/core/diagnostics.cpp:980` | `src/core/diagnostics.h:97` | 0 callers; crashhandler reads diag_sampleRenderPhase snapshots instead (crashhandler.cpp:930,1268). | DELETE |
| `SetLightsWithTimeOfDayColour` | `src/core/main_lights.cpp:13` | `— (local; _orig fn ptr main_lights.cpp:11)` | 0 callers; upstream InterceptCall was already commented out (e8cc550:src/main.cpp:1864). | DELETE |
| `mysrand` | `src/core/main_misc.cpp:130` | `— (no decl)` | 0 callers; replaced by ps2srand/ps2rand (main.cpp:756-757). | DELETE |
| `RwIm3DTransform` | `src/core/main_scene.cpp:1318` | `— (wrapper)` | 0 callers; emulation wrapper. | DELETE |
| `RwIm3DEnd` | `src/core/main_scene.cpp:1322` | `— (wrapper)` | 0 callers. | DELETE |
| `RwIm3DRenderIndexedPrimitive` | `src/core/main_scene.cpp:1326` | `— (wrapper)` | 0 callers. | DELETE |
| `RagdollBone::BlendKeyframe` | `src/entities/ragdoll.cpp:272` | `src/entities/Ragdoll.h:79` | 0 callers. | DELETE or KEEP-INERT |
| `RagdollBone::Limit` | `src/entities/ragdoll.cpp:284` | `src/entities/Ragdoll.h:80` | 0 callers. | DELETE or KEEP-INERT |
| `ReadIniInt` | `src/extras/ragdoll_death.cpp:280` | `— (file-static)` | 0 callers (LoadJointIni uses GetPrivateProfileIntA directly). | DELETE |
| `TexDbGetCachedSurfaceType` | `src/extras/texdb_lookup.cpp:335` | `src/extras/brdfLibrary.h:853` | 0 callers; comment claims brdfLibrary consumes it, but brdfLibrary.h only has the prototype (no inline body uses it). | DELETE (or wire into GetSurfaceTypeFromMaterial) |
| `VehShaders_IsTireTexture` | `src/extras/veh_shaders.cpp:491` | `src/skygfx.h:1328` | 0 callers; tire classification goes through VehShaders_GetSurfaceType directly (vehiclePipe.cpp:2219). | DELETE |
| `VehShaders_GetDirtLevel` | `src/extras/veh_shaders.cpp:636` | `src/skygfx.h:1337` | 0 callers; dirt feature not wired into the PBR path. | DELETE (or WIRE the dirt feature) |
| `VehShaders_ApplyDirtToPBR` | `src/extras/veh_shaders.cpp:646` | `src/skygfx.h:1338` | 0 callers. | DELETE (or WIRE) |
| `VehShaders_CheckColorSaturation` | `src/extras/veh_shaders.cpp:796` | `src/skygfx.h:1341` | 0 callers; paint color randomizer not wired (vehiclePipe.cpp:2823 uses VehShaders_SelectPaintType). | DELETE |
| `VehShaders_GenerateColor` | `src/extras/veh_shaders.cpp:823` | `src/skygfx.h:1342` | 0 callers. | DELETE |
| `VehShaders_GetMinSaturation` | `src/extras/veh_shaders.cpp:884` | `src/skygfx.h:1345` | 0 callers. | DELETE |
| `GetVehicleDBCount` | `src/extras/vehicles.cpp:421` | `— (no decl)` | 0 callers. | DELETE |
| `GetVehicleDB` | `src/extras/vehicles.cpp:422` | `— (no decl)` | 0 callers. | DELETE |
| `Wheels_SelectForVehicle` | `src/extras/wheels.cpp:132` | `src/extras/wheels.h:35` | 0 callers. Only Wheels_Init is called (vehicle_env.cpp:232); the loaded wheel DB has no consumer. | DELETE or WIRE per-vehicle wheel selection |
| `Wheels_GetEntry` | `src/extras/wheels.cpp:178` | `src/extras/wheels.h:38` | 0 callers. | DELETE |
| `Wheels_GetClassForModel` | `src/extras/wheels.cpp:183` | `src/extras/wheels.h:41` | 0 callers; body is a stub returning WHEEL_CLASS_SEDAN anyway. | DELETE |
| `Wheels_GetCount` | `src/extras/wheels.cpp:188` | `src/extras/wheels.h:44` | 0 callers. | DELETE |
| `CMaths_Floor` | `src/render/PC_GrassRenderer.cpp:63` | `— (no decl)` | 0 callers; helper. | DELETE |
| `CMaths_Max` | `src/render/PC_GrassRenderer.cpp:65` | `— (no decl)` | 0 callers; helper. | DELETE |
| `GetDontCollideWithFlyer` | `src/render/envmap.cpp:321` | `— (inline in local class)` | 0 callers; local CAtomicModelInfo member. | DELETE |
| `ForwardPlus_DebugView` | `src/render/fp_debug.cpp:59` | `— (no decl)` | 0 callers; getter over file-static g_fpDbgView. | DELETE |
| `InteriorShadows_IsEnabled` | `src/render/interior_shadows.cpp:229` | `src/render/interior_shadows.h:111; inline alias :131` | 0 callers: only references are the unused inline alias Shadows_InteriorEnabled (interior_shadows.h:131). | DELETE |
| `IVMode_GetPreset` | `src/render/iv_mode.cpp:134` | `src/skygfx.h:1690` | 0 callers; sibling GetPreset functions live in excluded mode TUs (see §3). | DELETE |
| `CustomPipe::CreateRwPipeline` | `src/render/neo.cpp:182` | `src/render/neo.h:58` | Inside `#if 0` block neo.cpp:155-221 (D3D8 legacy); 0 callers. | DELETE (with the #if 0 block) |
| `CustomPipe::SetRenderCallback` | `src/render/neo.cpp:188` | `src/render/neo.h:59` | Inside `#if 0` block neo.cpp:155-221; 0 callers. | DELETE |
| `CustomPipe::setatomicCB` | `src/render/neo.cpp:216` | `src/render/neo.h:61` | Inside `#if 0` block neo.cpp:155-221; 0 callers. | DELETE |
| `WaterDrops::FillScreen` | `src/render/neoWaterdrops.cpp:845` | `src/render/neo.h:182` | 0 callers. | DELETE or KEEP-INERT |
| `CRenderer__RenderFadingInUnderwaterEntities` | `src/render/neo_render.cpp:25` | `src/rw/gta.h:359` | 0 callers; unused WRAPPER. | DELETE |
| `pipeUploadLightDirectionInv` | `src/render/pipeline_lights.cpp:269` | `src/skygfx.h:1471` | 0 callers. | DELETE |
| `MakeProjectionMatrix` | `src/render/pipeline_transform.cpp:81` | `src/skygfx.h:1454` | 0 callers; the comment at pipeline_transform.cpp:328 still names it as the projection source, but no code calls it (the repair path copies camera fields inline). | DELETE or WIRE |
| `pipeGetCameraTransformMatrix` | `src/render/pipeline_transform.cpp:511` | `src/skygfx.h:1457` | 0 callers. | DELETE |
| `CPostEffects::ColourFilter_PC` | `src/render/postfx_colourfilter.cpp:255` | `— (#if 0 block)` | Inside `/* For reference only */ #if 0` (postfx_colourfilter.cpp:253-…). | DELETE |
| `FxEntryFrameIsWhite` | `src/render/postfx_receipts.cpp:571` | `src/render/postfx_receipts.h:57` | 0 callers; superseded by FxPostEntryFrameIsWhite (postfx_wfreceipt.cpp), which is live at postfx_fx_post.cpp:129. | DELETE (duplicate) |
| `FxBloomInfoReceipt` | `src/render/postfx_receipts.cpp:588` | `src/render/postfx_receipts.h:58` | 0 callers; superseded by the wfreceipt path (postfx_colourfilter_switch.cpp:86-89 etc). | DELETE (duplicate) |
| `FxWhiteFrameReceipt` | `src/render/postfx_receipts.cpp:608` | `src/render/postfx_receipts.h:56` | 0 callers; comments reference the old contract, live exit receipt is FxPostWfReceiptExit / FxPostWfTonemapInputSample (postfx_wfreceipt.cpp:156,237; callers postfx_colourfilter_switch.cpp:394,488, postfx_colourfilter_modern.cpp:630). | DELETE (duplicate) |
| `CPostEffects::SpeedFX` | `src/render/postfx_state.cpp:21` | `src/skygfx.h:1131` | 0 callers; unused EAXJMP game wrapper (declared `static` in skygfx.h). | DELETE |
| `CPostEffects::SetFilterMainColour` | `src/render/postfx_state.cpp:29` | `src/skygfx.h:1127` | 0 callers; unused EAXJMP wrapper. | DELETE |
| `stateContractSyncDeviceFromCache` | `src/render/state_sync.cpp:34` | `src/render/statecontract.h:207` | 0 callers (the live direction is stateContractSyncCacheFromDevice). | DELETE or KEEP-INERT |
| `uploadLightCol` | `src/render/vehicle_specular.cpp:13` | `— (no decl)` | 0 callers; leftover helper (also referenced only in comments at vehicle_specular.cpp:221-222). | DELETE |
| `ZState_DisableDepth` | `src/render/zstate.cpp:180` | `src/render/zstate.h:78` | 0 callers. | DELETE |
| `DNInstance_default` | `src/rw/defaultFuncs.cpp:130` | `src/skygfx.h:1481` | 0 callers; legacy base-skygfx PC pipe path; live building path uses CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2 (buildingPipe.cpp:4797,4834). | DELETE |
| `CCustomBuildingDNPipeline__CreateCustomObjPipe` | `src/rw/defaultFuncs.cpp:346` | `— (no decl)` | 0 callers; same legacy PC pipe creation. | DELETE |
| `CCustomCarEnvMapPipeline__CustomPipeRenderCB` | `src/rw/defaultFuncs.cpp:393` | `src/skygfx.h:1482` | 0 callers; live vehicle callbacks are the *_PS2/Specular/Xbox/leeds/mobile/EnvPBR/Env/Switch variants (vehiclePipe.cpp:206,728,910,1212,1408,1819,3496,3868). | DELETE |
| `SetDefinedShader` | `src/rw/extendedplg.cpp:24` | `src/rw/gta.h:415` | 0 callers in this tree and in upstream (e8cc550 only has the prototype); EDED writer side never invoked. | DELETE (or WIRE with EDEDPluginAttach) |
| `pdsConstruct` | `src/rw/pipeplg.cpp:34` | `— (registered only in commented code)` | 0 callers; registration line is commented out (pipeplg.cpp:86-94). | DELETE or KEEP-INERT |
| `pdsCopy` | `src/rw/pipeplg.cpp:43` | `— (same)` | 0 callers; same comment. | DELETE or KEEP-INERT |
| `pdsMatCB` | `src/rw/pipeplg.cpp:53` | `— (same)` | 0 callers; same comment. | DELETE or KEEP-INERT |

### 7.1 `src/rw/gta.cpp` unreferenced game/RW binding wrappers

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `CGeneral::GetATanOfXY` | `src/rw/gta.cpp:73` | src/rw/gta.h:6 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `RpMaterialRegisterPlugin` | `src/rw/gta.cpp:91` | — (header declares via rw SDK; no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `RpMaterialSetStreamRightsCallBack` | `src/rw/gta.cpp:93` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9SetPixelShaderConstant` | `src/rw/gta.cpp:105` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9SetVertexShaderConstant` | `src/rw/gta.cpp:116` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9SetVertexShader` | `src/rw/gta.cpp:117` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9SetPixelShader` | `src/rw/gta.cpp:118` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9SetVertexDeclaration` | `src/rw/gta.cpp:121` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9DrawIndexedPrimitive` | `src/rw/gta.cpp:122` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9DrawPrimitive` | `src/rw/gta.cpp:124` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rwD3D9DrawIndexedPrimitiveUP` | `src/rw/gta.cpp:125` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `_rxPipelineDestroy` | `src/rw/gta.cpp:140` | — (no use) | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `DNInstance` | `src/rw/gta.cpp:154` | src/skygfx.h:1490 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `CCustomCarEnvMapPipeline__CustomPipeAtomicSetup` | `src/rw/gta.cpp:161` | src/skygfx.h:1494 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `gtaGetPipelineID` | `src/rw/gta.cpp:163` | src/skygfx.h:1496 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `GTAfree` | `src/rw/gta.cpp:172` | src/skygfx.h:1499 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `RpHAnimHierarchyGetNodeMatrix` | `src/rw/gta.cpp:225` | src/rw/rphanim.h:397 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |
| `RpHAnimFrameGetHierarchy` | `src/rw/gta.cpp:234` | src/rw/rphanim.h:386,391 | 0 references (wrapper/EAXJMP only; comment-stripped scan) | DELETE or KEEP as SDK table (no behaviour if kept) |

## 8. Header-inline dead APIs (reachable headers, unused functions)

`src/extras/brdfLibrary.h` is included by compiled TUs. Its live chain is
`GetSurfaceTypeFromMaterial` (`brdfLibrary.h:862`, called `buildingPipe.cpp:3803`) ->
`TexDbGetMaterialRecord` (`texdb_lookup.cpp:365`), which proves that function and its
callees (`MaterialRecordNameValid`, `brdfClassCache`, `ClassifySurfaceByNameInContext`,
`ClassifyVisualSurfaceByName`, `ClassifyVehicleSurface` via `veh_shaders.cpp:606`) are
LIVE despite having no cpp-side name match. The following inline functions are not on any
live chain:

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `PackBRDFConstants` | `src/extras/brdfLibrary.h:504` | header-only | 0 call sites anywhere (header or cpp) | DELETE |
| `InvalidateSurfaceTypeCache` | `src/extras/brdfLibrary.h:623` | header-only | 0 call sites anywhere (header or cpp) | WIRE at reset or DELETE |
| `ClassifySurfaceTypeByName` | `src/extras/brdfLibrary.h:806` | header-only | 0 call sites anywhere (header or cpp) | DELETE (legacy alias, no callers) |
| `ClassifyGameplaySurface` | `src/extras/brdfLibrary.h:838` | header-only | 0 call sites anywhere (header or cpp) | DELETE |
| `ClassifyGameplaySurface (rec overload)` | `src/extras/brdfLibrary.h:844` | header-only | 0 call sites anywhere (header or cpp) | DELETE |

`src/extras/debugmenu_public.h` (external debugmenu-plugin shim, `gDebugMenuAPI` defined
`main.cpp:12`): `DebugMenuLoad` IS live (`debugmenu_ui.cpp:210`, `vehiclePipe.cpp:4022`),
but these inline helpers have zero callers anywhere in the tree:

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `DebugMenuAddInt8` | `src/extras/debugmenu_public.h:43` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddInt16` | `src/extras/debugmenu_public.h:45` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddInt32` | `src/extras/debugmenu_public.h:47` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddInt64` | `src/extras/debugmenu_public.h:49` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddUInt8` | `src/extras/debugmenu_public.h:51` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddUInt16` | `src/extras/debugmenu_public.h:53` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddUInt32` | `src/extras/debugmenu_public.h:55` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddUInt64` | `src/extras/debugmenu_public.h:57` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddFloat32` | `src/extras/debugmenu_public.h:59` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddFloat64` | `src/extras/debugmenu_public.h:61` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuEntrySetStrings` | `src/extras/debugmenu_public.h:67` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |
| `DebugMenuAddVarBool16` | `src/extras/debugmenu_public.h:139` | header-only (inline) | 0 callers | DELETE dead shim helpers (keep DebugMenuLoad) |

## 9. Zero-reference globals

| symbol | def file:line | decl file:line | consumer status | recommended action |
|---|---|---|---|---|
| `g_hitMassSqrtFactor` | `src/extras/ragdoll_death.cpp:204` | — (static) | 0 refs (file-static init only). | DELETE |
| `g_bldShadowCount` | `src/render/bld_shadow.cpp:46` | — (extern const def) | 0 refs; comment says for consumers in other TUs, none. | DELETE or KEEP-INERT |
| `vcsVertices` | `src/render/postfx_radiosity_vcs.cpp:34` | — (static) | 0 refs; residue of the VCS split. | DELETE (verify no macro alias first) |
| `vcsRect` | `src/render/postfx_radiosity_vcs.cpp:35` | — | 0 refs. | DELETE |
| `rgbTweak` | `src/render/postfx_radiosity_vcs.cpp:402` | — | 0 refs. | DELETE |
| `white4f` | `src/render/vehicle_env.cpp:15` | — | 0 refs (black4f is used). | DELETE |
| `pdsMatOffset` | `src/rw/pipeplg.cpp:30` | — | 0 uses; only inside commented registration at pipeplg.cpp:87. | DELETE |
| `g_scopeTagLock` | `src/core/diagnostics.cpp:327` | src/skygfx.h:165 | 0 refs; scope registry has no lock user. | DELETE together with diag_lookupScope decision |
| `pdsOffset` | `src/skygfx.h:1358` | — (extern decl only; no definition in src) | 0 refs; declared but never defined. | DELETE decl |

## 10. Top-15 priority list

Ranked by behavioural impact and confidence of the evidence; all are verified above.

1. **WIRE `EDEDPluginAttach`** — `src/rw/extendedplg.cpp:75`, chained by upstream
   `e8cc550:src/main.cpp:850`; current `main_hooks.cpp:125` omits it. Restores the
   `DefinedVertexShader::WIND` path (`buildingPipe.cpp:1938-2065,2331-2352,3452-3470`;
   `motion_fx.cpp:216`); `ededAtmOffset` is otherwise always 0.
2. **WIRE the two roadsign hooks** — `CreateRoadsignTexture_RwTextureSetName`
   (`main_misc.cpp:143`) at `0x6FED44` and `CreateRoadsignAtomicA_RpAtomicSetGeometry`
   (`main_misc.cpp:172`) at `0x6FF236`; both InjectHook lines were deleted in 544a6d2
   (`git show 544a6d2 -- src/main.cpp`, `-` lines 602-603).
3. **WIRE `Shadows_InstallHooks` contract** — header `shadows.h:194` says it is called
   from `installDeferredHooks()`, but `main_hooks.cpp:138-170` does not; body is a TODO
   latch. Either fix the comment or wire the M2/M3 hook point.
4. **WIRE `DrawProfilerTab` or remove it** — `menu_sections.cpp:539` is unreachable
   because `s_menuSections` has no Profiler entry; plus `PfDraw/PfBindPS/PfBindVS`
   (`diagnostics.cpp:1816,1842,1855`) are never called, so the table would be empty.
5. **WIRE `UI_ImGuiCreateDeviceObjects`** — `debugmenu_ui.cpp:1811`; post-Reset
   `UI_ImGuiInvalidateDeviceObjects` is called (`postfx_reset.cpp:323`) but the rebuild
   counterpart never is (header `debugmenu_theme.h:79-87` promises both).
6. **Deal with `ModeManager_*`** — `debugmenu_ui.cpp:1916-1936`: stubs return
   `MODE_NONE`/false while the menu renders MODE badges and radio rows; 6 declared
   entry points are undefined. Either port the missing `modeManager.cpp` or delete the
   inert UI path.
7. **DELETE the superseded PostFX receipt duplicates** — `FxEntryFrameIsWhite`
   (`postfx_receipts.cpp:571`), `FxBloomInfoReceipt` (`:588`), `FxWhiteFrameReceipt`
   (`:608`); the live socket is `postfx_wfreceipt.cpp` (`FxPostEntryFrameIsWhite` called
   `postfx_fx_post.cpp:129`).
8. **Resolve `stateTxnBeginBlock` / `stateTxnSetPass`** (`state_txn.cpp:93,113`): CE-01's
   state-block restore path is half-wired — `StateContract_ReleaseDeviceBlocks()` IS
   called (`postfx_reset.cpp:174`) but no txn ever opens a block.
9. **Resolve `particles_gpu.cpp`** — `GPUParticles_Init/Shutdown/FrameFlush/
   WakeSpawnFromTempBuffer` (`:191,229,365,265`) have zero callers even with
   `gpuParticlesEnable=1` (`main_config.cpp:2234`); either wire Init+flush at the
   water-flush hook or mark the TU excluded like `temporal.cpp`.
10. **DELETE the legacy mode TUs** (`ps2_mode.cpp`, `xbox_mode.cpp`, `mobile.cpp`,
    `pc_patched_mode.cpp`, `custom_mode.cpp`): not compiled, 2 functions each,
    0 callers; their declarations in `skygfx.h:1683-1698` and `IVMode_GetPreset`
    (`iv_mode.cpp:134`) are dead API.
11. **DELETE `temporal.cpp/.h`** — 15 dead functions (`:94-318`), excluded TU;
    `temporal.h` is still included by postfx TUs (dead includes). Also remove the
    `premake5.lua` glob exposure.
12. **DELETE `SMAA.cpp/.h` + `EdgeDetection.h`** — excluded TU / unreachable headers;
    keep `AreaTex.h` and `SearchTex.h` (used by `postfx_smaa.cpp`).
13. **DELETE `normalmap_plugin.cpp`** — commented-out vcxproj entry, 42 KB duplicate;
    live normalmap is `normalmap.cpp` + `normmap_stubs.cpp`.
14. **DECIDE on the shadow facade's unused getters** (the 20 `Shadows_*` entries in §6):
    keep-inert until M3, or prune the unused setters/getters and the stale
    `Shadows_LegacyDecalAlpha` / `Shadows_MakeDecalOpacity` pair.
15. **Housekeeping batch** — `UploadUnifiedConstants` (marked DEAD CODE),
    `diag_*` watchdog helpers (`heartbeat/start/stopWatchdog`, removed by design at
    `main.cpp:550`), `mysrand` (superseded by `ps2srand`), `RwIm3D*` wrappers,
    `VehShaders_*` dirt/color helpers, `Wheels_*` query API, legacy `defaultFuncs.cpp`
    PC pipe trio, 18 unused `gta.cpp` bindings, and the orphan `hooks.h` /
    `PostFXPipeline.h` / `GrassSystem.h` headers.

## 11. False positives checked and excluded (live despite no cpp-side ref)

- `chars_init` / `chars_shutdown` — called `main.cpp:635` / `:855`.
- `dbglog_loc` — reached via macros `dbglog_warn`/`dbglog_err` (`skygfx.h:54-55`;
  3 live call sites in `skinNodeHook.cpp`).
- `TexDbGetMaterialRecord` — called from `brdfLibrary.h:883` inside the live
  `GetSurfaceTypeFromMaterial` (`buildingPipe.cpp:3803`).
- `MaterialRecordNameValid`, `brdfClassCache`, `ClassifySurfaceByNameInContext`,
  `ClassifyVisualSurfaceByName`, `ClassifyVehicleSurface` — same live inline chain.
- `gDebugMenuAPI` / `DebugMenuLoad` — `main.cpp:12`, called `debugmenu_ui.cpp:210`,
  `vehiclePipe.cpp:4022`.
- `Shadows_Init` (`main_config.cpp:3333`), `Shadows_Shutdown` (`main.cpp:902`),
  `Shadows_InstallLegacyFixes` (`main_hooks.cpp:528`), `SunShadow_SetEnabled/Begin/End/
  Composite/ReleaseResources` (`main_config.cpp:540`, `buildingPipe.cpp:4226-4235`,
  `postfx_colourfilter_switch.cpp:306`, `postfx.cpp:185`) — wired.
- `SkyNoise::Init/BindAndUpload/UniversalSize` — wired `pipelinecommon.cpp:16-41`;
  `SkyNoise::Worley2` and `SkyNoise::Fbm3` are internal to `utilitynoise.cpp`.
- Other shared globals (`perfFreq`, `d3d9device`, …) — reachable through header
  inline/macro bodies; not dead.

## 12. Method / reproducibility

- Compiled set: XML comments stripped from `build/skygfx.vcxproj`, every `ClCompile`
  `Include` under `src/` collected; compared to `find src -name '*.cpp'`.
- Definitions: comment/string-stripped C++ scan over `src/` (268 files, bullet
  `third_party` excluded) extracts every `name(` at brace depth <= 1 followed by a
  `{` body; whole-word occurrence counts over the same stripped text produce the
  candidate list; qualified calls are counted per `::` component.
- Every table line was re-checked against raw `grep -n` output; line numbers are the
  line containing the definition name. Where the scanner's signature line differed from
  the real function start (e.g. `CPostEffects::ColourFilter_PC` inside `#if 0`), the
  corrected line is used and noted.
- Build-state caveat: the working-tree `build/skygfx.vcxproj` is modified vs HEAD
  (`git status --short build/skygfx.vcxproj`); a concurrent build-system lane was
  editing it at 01:03Z. Re-check the 14 excluded files if the project changes.

**Counts**: excluded TUs 14; unreachable headers 9; in-build caller-less symbols 140 (WIRE 14, KEEP-INERT 51, DELETE 75); header-inline dead APIs 17; zero-reference globals 9. Dormant-vs-dead split: 51 dormant/keep-inert vs 89 dead (accidental-lost 14 + delete 75).
