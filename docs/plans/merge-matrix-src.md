# Merge matrix: `src/` trees
Lane I1 (merge program, wave 0). Report-only: this file is the only write.

| | C (this lineage) | E (reference) |
|---|---|---|
| Project | `C:/Dev/shaisse_hub/skygfx_plus` | `E:/dev(dave)/skygfx_plus_expIV` |
| Branch | `expIV-work` (dirty: today's fixes) | `very-experimental` |
| HEAD | `24d911a` | `e46be5d` |
| Files under `src/` | 87 | 119 |
| LOC under `src/` (*.cpp/*.h/*.hpp) | 69,346 | 100,828 |

C = this lineage, E = reference. The two trees are separate clones (no common object store on that path), so this is a content comparison, not a git merge-base diff.

**Snapshot caveat:** the C working tree was being written by other lanes while this lane ran (`render/envmap.cpp`, `render/vehiclePipe.cpp` and `rw/gta.h` measured twice gave different results). Every number below comes from ONE final consistent pass (raw classification md5 `9857a9b5d66b1ecb410a16a5960709c2`) - re-run the pass before acting on exact counts. The structure and the recommendations are not affected.

## Method
- Union of every path under `src/` on both sides (157 paths), compared by content (`cmp -s`), not by name.
- Changed-line counts: `git diff --no-index --numstat <Cfile> <Efile>` (exit code 1 on difference, ignored). **Column order is `added removed` from C to E**, i.e. `+<lines unique to E> / -<lines unique to C>`.
- Line counts: `wc -l` semantics per side. C-side uncommitted state: `git -C C:/Dev/shaisse_hub/skygfx_plus status --short -- <file>`.
- Difference hints: function-like definitions at column 0 in the `-U0` diff (`-` = C-only, `+` = E-only), cross-checked by grepping the split TUs.
- 4 `rw/*.h` differ only by line endings (CRLF on C, LF on E) and produce an empty numstat: classified IDENTICAL and tagged `EOL-only` in the tables.
## Summary
| Class | Files | Note |
|---|---|---|
| BOTH-DIFF | 33 | real content divergence |
| IDENTICAL | 16 | 12 byte-identical + 4 EOL-only (CRLF vs LF) |
| ONLY-C | 38 | exists only in this lineage |
| ONLY-E | 70 | exists only in the reference lineage |
| **Total** | **157** | |

## Most conflicting files (by changed lines, `+E/-C` sum)
| # | File | +E | -C | Total | C dirty |
|---|---|---|---|---|---|
| 1 | `render/postfx.cpp` | 3618 | 6639 | 10257 | modified |
| 2 | `core/main.cpp` | 1622 | 2935 | 4557 | modified |
| 3 | `render/buildingPipe.cpp` | 2737 | 844 | 3581 | modified |
| 4 | `render/vehiclePipe.cpp` | 2332 | 923 | 3255 | modified |
| 5 | `render/waterPipe.cpp` | 2738 | 366 | 3104 | modified |
| 6 | `render/pipelinecommon.cpp` | 1637 | 501 | 2138 | modified |
| 7 | `render/forwardplus.cpp` | 1746 | 247 | 1993 | modified |
| 8 | `core/crashhandler.cpp` | 1487 | 13 | 1500 | clean |
| 9 | `render/envmap.cpp` | 802 | 574 | 1376 | modified |
| 10 | `render/depthhook.cpp` | 605 | 640 | 1245 | modified |

## Groups
Order inside a group: BOTH-DIFF (largest conflict first), ONLY-C, ONLY-E, IDENTICAL. `+E/-C` is `git diff --no-index --numstat` from C to E.

### core

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `core/main.cpp` | BOTH-DIFF | 4912 | 3599 | 1622/2935 | modified | Both diverged hard. C extra: water/roadsign/sprite/skidmark/tag hooks + the whole INI parse/save cluster. E extra: forwardplus feed, ModeListener, RsMon/StateBlock, shadows/underwater/rwFixes installers. |
| `core/crashhandler.cpp` | BOTH-DIFF | 304 | 1778 | 1487/13 | clean | Same subsystem, different split: C keeps forensics in diagnostics.cpp, E keeps them here (E-only crash* module/minidump/addr-classify layer). |
| `core/debugmenu_ui.cpp` | BOTH-DIFF | 5161 | 4403 | 6/764 | modified | C has a large block E lacks (TreeAlpha_SetProfile, UploadUnifiedConstants, DmCol/DmColU32 +22 fns); E has a few lines C lacks. |
| `core/weather.cpp` | BOTH-DIFF | 459 | 615 | 369/213 | modified | Both rewrote timecyc parsing (ParseTimecycFile on both sides); E adds ScaleColourByte, Weather_SyncDirectionalLight, Weather_ApplyDirColumn. |
| `core/diagnostics.cpp` | BOTH-DIFF | 437 | 64 | 24/398 | modified | C has the ring-buffer/heartbeat/watchdog layer (diag_ringPut/ringDump/heartbeat, findGameWindow, watchdogThread); E is a thin stub. |
| `core/diagnostics.h` | BOTH-DIFF | 67 | 38 | 32/61 | clean | E: layer-split header (L2 of the m0272 diagnostics stack); C: one header with the DIAGNOSTICS_DISABLED opt-out. |
| `core/main_exports.h` | BOTH-DIFF | 87 | 23 | 6/70 | clean | E keeps only struct FX after the hooks.cpp purge; C still exports the hooks.cpp bridge symbols. |
| `core/presets.cpp` | BOTH-DIFF | 146 | 169 | 26/3 | clean | E: presets disabled (ApplyPreset is a no-op) + modeManager include; C: presets still mutate Config. |
| `core/weather.h` | BOTH-DIFF | 31 | 35 | 7/3 | clean | E: documents directional-column restore and weathers2 always selected; C: hash-based set selection. |
| `core/hooks.h` | ONLY-C | 27 | - | -/- | - | only in C: hooks.h — Game hook installation. |
| `core/menu_inject.cpp` | ONLY-C | 420 | - | -/- | - | only in C: menu_inject.cpp — Native CMenuManager settings injection for SkyGFX |
| `core/menu_inject.h` | ONLY-C | 21 | - | -/- | - | only in C: menu_inject.h — Native CMenuManager settings injection for SkyGFX |
| `core/test.cpp` | ONLY-C | 47 | - | -/- | - | only in C: struct CEntryData |
| `core/config.cpp` | ONLY-E | - | 2009 | -/- | - | only in E: config.cpp — INI parse / save / EMIT machinery extracted from main.cpp |
| `core/crashhandler.h` | ONLY-E | - | 93 | -/- | - | only in E: crashhandler.h — L1 CONTAINMENT LAYER of the diagnostics stack |
| `core/debug_handl.h` | ONLY-E | - | 91 | -/- | - | only in E: debug_handl.h — STABLE PUBLIC API (facade) for the diagnostics stack. |
| `core/debugmenu_theme.cpp` | ONLY-E | - | 656 | -/- | - | only in E: skygfx.h's log sink. Declared locally so this visual-foundation TU does not |
| `core/log.cpp` | ONLY-E | - | 577 | -/- | - | only in E: log.cpp — L0 FOUNDATION LAYER: logging, ring buffer, frame correlation, |
| `core/log.h` | ONLY-E | - | 204 | -/- | - | only in E: log.h — L0 FOUNDATION LAYER of the diagnostics stack (m0272 layer split). |
| `core/modeManager.cpp` | ONLY-E | - | 1853 | -/- | - | only in E: modeManager.cpp — graphics mode manager: single-active-mode state |
| `core/physicscfg.cpp` | ONLY-E | - | 419 | -/- | - | only in E: physicscfg.cpp - sky_physics.ini service (see physicscfg.h for the full |
| `core/physicscfg.h` | ONLY-E | - | 119 | -/- | - | only in E: physicscfg.h - dedicated sky_physics.ini config service for every physics / |
| `core/render_callbacks.cpp` | ONLY-E | - | 1200 | -/- | - | only in E: render_callbacks.cpp — default atomic render-callback machinery |
| `core/rw_fixes.cpp` | ONLY-E | - | 3006 | -/- | - | only in E: rw_fixes.cpp — RenderWare-level FIX machinery (render-state / byte-code |
| `core/shadows.cpp` | ONLY-E | - | 806 | -/- | - | only in E: shadows.cpp — CShadows / shadow render-state contract (near-camera BLACK |
| `core/debugmenu_theme.h` | IDENTICAL | 132 | 132 | -/- | - | byte-identical |
| `core/modeManager.h` | IDENTICAL | 125 | 125 | -/- | - | byte-identical |

**Merge recommendation**

**Base: neither wholesale - hand merge with E's module split as the skeleton.**
- Keep E's split (`config.cpp`, `log.cpp`, `modeManager.cpp`, `physicscfg.cpp`, `render_callbacks.cpp`, `rw_fixes.cpp`, `shadows.cpp`, `debugmenu_theme.cpp`) as the structure: C's `main.cpp` (4912) is a monolith that E already broke up (E main 3599 + 8 TUs).
- `crashhandler.cpp` + `diagnostics.cpp/.h` are ONE unit and must be merged together: C put the forensics in diagnostics, E put them in crashhandler. The C side is dirty (today's fixes) -> start from C's diagnostics and port E's crash* module/minidump helpers into `crashhandler.cpp`.
- `main.cpp` HARD MERGE: keep E's shape, port C's water/roadsign/sprite/skidmark/tag hooks and the INI cluster (the INI cluster belongs in E's `config.cpp`). Re-verify C's dirty edits after the port.
- `debugmenu_ui.cpp`: base C (larger, dirty).
- `weather.cpp/.h`: hand merge - C is dirty, E has the directional-column restore.
- `presets.cpp`: decision needed. E disabled presets on purpose (they fought the mode-profile system); C still applies them. Base E unless presets are wanted.
- `main_exports.h`: base C for now - C still ships `hooks.h`, E's version assumes `hooks.cpp` is gone.
- C-only files (`menu_inject.*`, `test.cpp`, `hooks.h`) carry over as-is; E-only files carry over as-is.

### render

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `render/postfx.cpp` | BOTH-DIFF | 8791 | 5770 | 3618/6639 | modified | E split this module into 9 TUs (postfx_ssao/smaa/colourfilter/luminance/motionblur/underwater/newfx/utils). C's monolith has 70 fns E lacks (guarded RT/camera helpers, cameraScope*). |
| `render/buildingPipe.cpp` | BOTH-DIFF | 2487 | 4380 | 2737/844 | modified | C extra: buildingPipe_blendToD3D, bldConstReuse, bldLightFingerprint, bldConstLog (blend + constant-cache helpers). E extra: TexAlphaClassTag, bldIndoorNeutralTex. |
| `render/vehiclePipe.cpp` | BOTH-DIFF | 3583 | 4992 | 2332/923 | modified | C extra: vehiclePipe_blendToD3D, restoreTextureAddress, pbrConstReuse, pbrLightFingerprint, pbrConstLog. E extra: TexAlphaClassTag. |
| `render/waterPipe.cpp` | BOTH-DIFF | 933 | 3305 | 2738/366 | modified | E ~3.5x bigger: wave-buffer grid (WbBuildGrid, WbGridCellX/Y +26) + raster convert. C has draw-state capture/restore and default-pool release helpers. |
| `render/pipelinecommon.cpp` | BOTH-DIFF | 1550 | 2686 | 1637/501 | modified | C extra: guardedSetRT, guardedIm2DRender (RT/state guards). E is +1637/-501 larger overall. |
| `render/forwardplus.cpp` | BOTH-DIFF | 489 | 1988 | 1746/247 | modified | E rewrote to a unified brightest-sorted light list + s7 atlas (FpUpdateDebugView, FpFallbackEnabled, FpZeroIndexTexture +23). C keeps tile culling (CullLightsToTiles, UploadTileTexture, UploadLightConstants). |
| `render/envmap.cpp` | BOTH-DIFF | 1254 | 1482 | 802/574 | modified | Near-total rewrite on both sides. C-only: SkyRTProbe. E-only: ReflProxy_BeginFrame/AddSphere. |
| `render/depthhook.cpp` | BOTH-DIFF | 800 | 766 | 605/640 | modified | Both reworked INTZ. C: CreateINTZResources/TextureGuarded, DpFormatHasStencil, DpCanSubstituteINTZ, hook_SetDS +7. E: DpGetScreenSizeOrFallback, DpInvalidate/RebindSsaoDepthAlias, DpDestroyIntz +10. |
| `render/postfx.h` | BOTH-DIFF | 29 | 199 | 172/2 | clean | E: shared header for the module split; C: bare header. |
| `render/forwardplus.h` | BOTH-DIFF | 17 | 101 | 86/2 | clean | E: full API/structs; C: stub. |
| `render/depthhook.h` | BOTH-DIFF | 50 | 45 | 27/33 | modified | C documents the INTZ substitution contract in the header; E trimmed the comments. |
| `render/waterPipe.h` | BOTH-DIFF | 21 | 17 | 0/4 | modified | E removed the waterPipe_ReleaseDefaultPoolResources decl (-4, +0). |
| `render/EdgeDetection.h` | ONLY-C | 146 | - | -/- | - | only in C: class EdgeDetection { |
| `render/GrassSystem.h` | ONLY-C | 101 | - | -/- | - | only in C: extern "C" { |
| `render/PC_GrassRenderer.cpp` | ONLY-C | 617 | - | -/- | - | only in C: PC_GrassRenderer - interface class for drawing plants on GTA_PC/GTA_XBOX: |
| `render/PC_GrassRenderer.h` | ONLY-C | 169 | - | -/- | - | only in C: VuGrassRenderer - interface class for drawing plants with VU1; |
| `render/PC_PlantsMgr.cpp` | ONLY-C | 2135 | - | -/- | - | only in C: CPlantManager - takes care about plants generated around camera; |
| `render/PC_PlantsMgr.h` | ONLY-C | 386 | - | -/- | - | **likely rename** render/grasssys.h (0.96 overlap). only in C: PlantsMgr - management of plants seeded around camera; |
| `render/PC_PlantsMgr_overlay.cpp` | ONLY-C | 1035 | - | -/- | - | only in C: filename:	PlantsMgr_overlay.cpp |
| `render/PostFXPipeline.h` | ONLY-C | 103 | - | -/- | - | only in C: class PostFXPipeline { |
| `render/SMAA.cpp` | ONLY-C | 374 | - | -/- | - | only in C: /** |
| `render/SMAA.h` | ONLY-C | 177 | - | -/- | - | only in C: /** |
| `render/custom_mode.cpp` | ONLY-C | 171 | - | -/- | - | only in C: custom_mode.cpp — Custom / PBR rendering mode. |
| `render/iv_mode.cpp` | ONLY-C | 117 | - | -/- | - | only in C: iv_mode.cpp — GTA IV rendering style. |
| `render/mobile.cpp` | ONLY-C | 105 | - | -/- | - | only in C: mobile.cpp — Mobile rendering style. |
| `render/neo.cpp` | ONLY-C | 209 | - | -/- | - | only in C: if(xboxcarpipe >= 0 // xboxwaterdrops){ |
| `render/neo.h` | ONLY-C | 206 | - | -/- | - | **likely rename** render/neopipe.h (0.99 overlap). only in C: extern RwTexDictionary *neoTxd; |
| `render/neoCarpipe.cpp` | ONLY-C | 956 | - | -/- | - | **possible rename** render/neopipe.cpp (0.41 - verify). only in C: Lane G2 probe (envmap.cpp): throttled RT0/raster/Z snapshot at sky/env draws. |
| `render/neoWaterdrops.cpp` | ONLY-C | 810 | - | -/- | - | **possible rename** render/neopipe.cpp (0.43 - verify). only in C: enum eCamMode |
| `render/pc_patched_mode.cpp` | ONLY-C | 106 | - | -/- | - | only in C: pc_patched_mode.cpp — Enhanced PC rendering (the original skygfx "Best PC"). |
| `render/ps2_mode.cpp` | ONLY-C | 109 | - | -/- | - | only in C: ps2_mode.cpp — PlayStation 2 rendering style. |
| `render/utilitynoise.cpp` | ONLY-C | 251 | - | -/- | - | only in C: ============================================================================ |
| `render/xbox_mode.cpp` | ONLY-C | 105 | - | -/- | - | only in C: xbox_mode.cpp — Xbox rendering style. |
| `render/building_materials.h` | ONLY-E | - | 299 | -/- | - | only in E: Building material / FX profile table (embedded defaults + optional |
| `render/clouds.cpp` | ONLY-E | - | 452 | -/- | - | only in E: clouds.cpp - CLOUD RENDER-STATE HYGIENE - extraction 2026-11-28 (soft-particle tree) |
| `render/fire.cpp` | ONLY-E | - | 57 | -/- | - | only in E: fire.cpp - SOFT PARTICLE FAMILY: fire / flames / sparks |
| `render/grasssys.cpp` | ONLY-E | - | 393 | -/- | - | only in E: grasssys.cpp - consolidated PC plant island translation unit. |
| `render/grasssys.h` | ONLY-E | - | 487 | -/- | - | only in E: grasssys.h - consolidated PC plant island public API (merged 2026-10-27). |
| `render/mirrorPass.cpp` | ONLY-E | - | 799 | -/- | - | only in E: ============================================================ |
| `render/mirrorPass.h` | ONLY-E | - | 14 | -/- | - | only in E: SA CMirrors composite pass — mirror distortion fix (src/render/mirrorPass.cpp). |
| `render/motion_fx.cpp` | ONLY-E | - | 265 | -/- | - | only in E: --------------------------------------------------------------------------- |
| `render/motion_fx.h` | ONLY-E | - | 60 | -/- | - | only in E: ============================================================================= |
| `render/muzzleflash.cpp` | ONLY-E | - | 29 | -/- | - | only in E: muzzleflash.cpp - SOFT PARTICLE FAMILY: muzzle flash / camflash |
| `render/neopipe.cpp` | ONLY-E | - | 1966 | -/- | - | only in E: neopipe.cpp - consolidated NEO pipe translation unit. |
| `render/neopipe.h` | ONLY-E | - | 220 | -/- | - | only in E: neopipe.h - consolidated NEO pipe public API (merged 2026-10-27). |
| `render/noise.cpp` | ONLY-E | - | 976 | -/- | - | only in E: ============================================================================ |
| `render/noise.h` | ONLY-E | - | 104 | -/- | - | only in E: Universal noise service. CPU generators + the packed RGBA utility-noise |
| `render/particles_gpu.cpp` | ONLY-E | - | 790 | -/- | - | only in E: particles_gpu.cpp - GPU particle sprite path (m0336 lane). |
| `render/particles_gpu.h` | ONLY-E | - | 41 | -/- | - | only in E: particles_gpu.h - GPU particle sprite path (m0336 lane). |
| `render/postfx_colourfilter.cpp` | ONLY-E | - | 2021 | -/- | - | only in E: postfx_colourfilter.cpp - colour-filter chain, IV grade, colour cycle (m0060 split). |
| `render/postfx_gates.h` | ONLY-E | - | 43 | -/- | - | only in E: ============================================================ |
| `render/postfx_luminance.cpp` | ONLY-E | - | 511 | -/- | - | only in E: postfx_luminance.cpp - luminance measure/adapt targets + auto exposure (m0060 split). |
| `render/postfx_motionblur.cpp` | ONLY-E | - | 578 | -/- | - | only in E: postfx_motionblur.cpp - velocity buffer + DrawVelocityBuffer (m0060 split). |
| `render/postfx_newfx.cpp` | ONLY-E | - | 949 | -/- | - | only in E: postfx_newfx.cpp - W3456 post-effect passes: sun shafts, DOF, bloom, |
| `render/postfx_smaa.cpp` | ONLY-E | - | 1470 | -/- | - | only in E: postfx_smaa.cpp - SMAA passes + static resources (m0060 split). |
| `render/postfx_ssao.cpp` | ONLY-E | - | 1806 | -/- | - | only in E: postfx_ssao.cpp - SSAO passes + depth/prev-depth/normal-buffer resources (m0060 split). |
| `render/postfx_underwater.cpp` | ONLY-E | - | 560 | -/- | - | only in E: postfx_underwater.cpp — W7-D lane of the 8-lane burst: underwater volume |
| `render/postfx_underwater.h` | ONLY-E | - | 57 | -/- | - | only in E: ============================================================ |
| `render/postfx_utils.cpp` | ONLY-E | - | 339 | -/- | - | only in E: postfx_utils.cpp - shared postfx helpers (m0060 split from postfx.cpp): |
| `render/profiler.cpp` | ONLY-E | - | 678 | -/- | - | only in E: ============================================================================= |
| `render/profiler.h` | ONLY-E | - | 36 | -/- | - | only in E: skygfx minimal pass/frame profiler (prefix Pf/PF). |
| `render/renderstate_monitor.cpp` | ONLY-E | - | 815 | -/- | - | only in E: renderstate_monitor.cpp — three-layer render-state divergence monitor. |
| `render/renderstate_monitor.h` | ONLY-E | - | 86 | -/- | - | only in E: renderstate_monitor.h — three-layer render-state divergence monitor. |
| `render/smoke.cpp` | ONLY-E | - | 76 | -/- | - | only in E: smoke.cpp - SOFT PARTICLE FAMILY: white/grey smoke policy - extraction 2026-11-28 |
| `render/softparticles.cpp` | ONLY-E | - | 501 | -/- | - | only in E: softparticles.cpp - SOFT PARTICLE SYSTEM (umbrella) - extraction 2026-11-28 |
| `render/statecontract.cpp` | ONLY-E | - | 252 | -/- | - | only in E: extern IDirect3DDevice9 *&d3d9device; |
| `render/statecontract.h` | ONLY-E | - | 65 | -/- | - | only in E: enum StateProfile |
| `render/texalpha.cpp` | ONLY-E | - | 1727 | -/- | - | only in E: texalpha.cpp — per-TEXTURE alpha classification for the PBR pipes. |
| `render/texalpha.h` | ONLY-E | - | 146 | -/- | - | only in E: Texture alpha classification — per-TEXTURE alpha semantics for the PBR |
| `render/transparency.cpp` | ONLY-E | - | 39 | -/- | - | only in E: transparency.cpp — centralized depth-state (ZENABLE/ZFUNC/ZWRITE) management. |
| `render/transparency.h` | ONLY-E | - | 33 | -/- | - | only in E: transparency.h — convenience 3-layer writers for the depth triple |
| `render/treeWind.cpp` | ONLY-E | - | 231 | -/- | - | only in E: ============================================================================= |
| `render/treeWind.h` | ONLY-E | - | 140 | -/- | - | only in E: ============================================================================= |
| `render/underwater.cpp` | ONLY-E | - | 31 | -/- | - | only in E: underwater.cpp — water-droplet / splash-foam hook installs extracted from |
| `render/water.cpp` | ONLY-E | - | 592 | -/- | - | only in E: water.cpp — CWaterLevel water/wake direct-flush hooks + the temp-buffer |
| `render/watersplash.cpp` | ONLY-E | - | 59 | -/- | - | only in E: watersplash.cpp - SOFT PARTICLE FAMILY: water splash policy - extraction 2026-11-28 |
| `render/wind.cpp` | ONLY-E | - | 177 | -/- | - | only in E: ============================================================================= |
| `render/AreaTex.h` | IDENTICAL | 14980 | 14980 | -/- | - | byte-identical |
| `render/SearchTex.h` | IDENTICAL | 132 | 132 | -/- | - | byte-identical |

**Merge recommendation**

**Base: E for architecture, C for state-contract guards - hand merge for the shared files.**
- `postfx.*`: base E's module split (9 TUs, ~14k lines) and port C's monolith-only functions (guarded RT/camera helpers, `cameraScope*`) into `postfx_utils.cpp`/`postfx.cpp`. Biggest conflict (10,257 changed lines) - one lane, never parallel.
- `forwardplus.*`: base E (rewrite: unified list + s7 atlas); re-port C's tile culling only if a benchmark shows it is faster. C's `forwardplus.h` is a 17-line stub, E's is the real API.
- `waterPipe.*`: base E (wave grid), port C's `CaptureWaterDrawState`/`RestoreWaterDrawState` + default-pool release.
- `buildingPipe.cpp`, `vehiclePipe.cpp`, `pipelinecommon.cpp`: hand merge - C's const-cache/blend/guard helpers (`bldConstReuse`, `pbrConstReuse`, `pbrLightFingerprint`, `guardedSetRT`) are real robustness/perf work; E's larger versions have the newer shader paths. Port C's helpers into E's file, not the reverse.
- `depthhook.cpp/.h`: hand merge (both reworked INTZ independently; C has the substitution contract, E has the SSAO-depth-alias rebind/destroy lifecycle).
- `envmap.cpp`: hand merge - both rewrote it; start from E (larger) and diff C's `SkyRTProbe` in.
- C-only pipeline variants (`ps2_mode`, `xbox_mode`, `iv_mode`, `mobile`, `neo*`, `custom_mode`, `pc_patched_mode`, `SMAA.*`, grass/plants) are C's architecture - carry them over, then re-point them at E's split modules.
- E-only postfx/particle/state files (`statecontract.*`, `renderstate_monitor.*`, `profiler.*`, `postfx_gates.h`, ...) carry over as-is.

### rw

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `rw/gta.h` | BOTH-DIFF | 392 | 581 | 192/3 | modified | E is a superset: named address layer + offsetof layout contract. Hand-check the few C-only lines. |
| `rw/pipeplg.cpp` | BOTH-DIFF | 74 | 37 | 20/57 | clean | E dropped the PDS pipeline-hack section (-57) and added a provenance header (+20). |
| `rw/gta.cpp` | BOTH-DIFF | 232 | 262 | 33/3 | clean | E is a superset: pCameraBeingUpdated, RwD3D9RasterExtOffset, pedPool, gGameState, pvMediaControl. |
| `rw/HLSL_hook.cpp` | ONLY-C | 34 | - | -/- | - | only in C: namespace HLSL |
| `rw/HLSL_hook.h` | ONLY-C | 11 | - | -/- | - | only in C: namespace HLSL |
| `rw/defaultFuncs.cpp` | ONLY-C | 535 | - | -/- | - | only in C: void |
| `rw/extendedplg.cpp` | ONLY-C | 52 | - | -/- | - | only in C: #include <fstream> |
| `rw/normalmap.cpp` | ONLY-C | 411 | - | -/- | - | only in C: Normal map integration for skygfx |
| `rw/normalmap_plugin.cpp` | ONLY-C | 1328 | - | -/- | - | only in C: using namespace plugin; |
| `rw/ColData.h` | IDENTICAL | 17 | 17 | -/- | - | byte-identical |
| `rw/LinkList.h` | IDENTICAL | 148 | 148 | -/- | - | byte-identical |
| `rw/MemoryMgr.h` | IDENTICAL | 98 | 98 | -/- | - | byte-identical |
| `rw/ModuleList.hpp` | IDENTICAL | 211 | 211 | -/- | - | byte-identical |
| `rw/Pools.h` | IDENTICAL | 161 | 161 | -/- | - | byte-identical |
| `rw/normmap_stubs.cpp` | IDENTICAL | 87 | 87 | -/- | - | byte-identical |
| `rw/rphanim.h` | IDENTICAL `EOL-only` | 673 | 673 | -/- | - | byte-identical |
| `rw/rtanim.h` | IDENTICAL `EOL-only` | 654 | 654 | -/- | - | byte-identical |
| `rw/rtquat.h` | IDENTICAL `EOL-only` | 646 | 646 | -/- | - | byte-identical |
| `rw/rtslerp.h` | IDENTICAL `EOL-only` | 262 | 262 | -/- | - | byte-identical |

**Merge recommendation**

**Base: E.** `gta.h` (+192/-2) and `gta.cpp` (+33/-3) are strict supersets - take E, hand-check the 2 C-only lines in `gta.h`. The 4 rw/*.h with CRLF-vs-LF only are identical. `pipeplg.cpp`: base E only if C does not need the PDS pipeline hack - C still has the PDS section, so verify before dropping it. C-only `HLSL_hook.*`, `normalmap*`, `defaultFuncs.cpp`, `extendedplg.cpp` carry over.

### entities

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `entities/chars.cpp` | BOTH-DIFF | 730 | 446 | 323/607 | modified | Divergent classifier designs. C: RW clump walk (chars_classifyAtomic/ByFrameName/ByTexture/ByPosition, EnsureClassifyBuffer +9). E: texture/head-part (icontains_ascii, chars_TextureIsHeadPart, chars_getStage0Raster +3). |
| `entities/chars.h` | BOTH-DIFF | 70 | 54 | 1/17 | modified | C: chars_init + chars_ReleaseDefaultPoolResources + classifyAtomic API; E: chars_OnDeviceReset only. |
| `entities/Ragdoll.h` | ONLY-C | 138 | - | -/- | - | **possible rename** entities/sftbdyphsx.h (0.51 - verify). only in C: ---- Animation / Bone types (RW SDK baked into game exe) ---- |
| `entities/ragdoll.cpp` | ONLY-C | 585 | - | -/- | - | only in C: extern "C" { |
| `entities/sftbdyphsx.cpp` | ONLY-E | - | 1339 | -/- | - | only in E: sftbdyphsx.cpp - consolidated body/limb translation unit. |
| `entities/sftbdyphsx.h` | ONLY-E | - | 254 | -/- | - | only in E: sftbdyphsx.h - consolidated public API for src/entities/sftbdyphsx.cpp. |
| `entities/softbody.cpp` | ONLY-E | - | 1303 | -/- | - | only in E: softbody.cpp - native RW-physics softbody/ragdoll core. |
| `entities/softbody.h` | ONLY-E | - | 113 | -/- | - | only in E: softbody.h - native RW-physics softbody/ragdoll core (P1 of |
| `entities/PlantSurfPropMgr.h` | IDENTICAL | 32 | 32 | -/- | - | byte-identical |

**Merge recommendation**

**Base: C for chars (dirty, today's fixes), hand merge the classifier.** C's clump-walk classifier and E's texture/head-part classifier answer different questions - keep both entry points and pick the dispatch at runtime. Ragdoll: C's `ragdoll.cpp`/`Ragdoll.h` and E's `softbody.cpp`/`sftbdyphsx.cpp` are different systems (`Ragdoll.h` overlaps `sftbdyphsx.h` at 0.51 - verify whether it is a rename before keeping both).

### extras

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `extras/ragdoll_death.cpp` | BOTH-DIFF | 1227 | 1504 | 321/44 | clean | E adds RagdollWaterForces, RagdollPedIsLive; C has ReadIniInt. |
| `extras/veh_shaders.cpp` | BOTH-DIFF | 541 | 388 | 3/156 | clean | C has 6 veh-shader helpers E lacks (VehShaders_GetDirtLevel, ApplyDirtToPBR, CheckColorSaturation, GenerateColor, GetColorArea +1). |
| `extras/wheels.cpp` | BOTH-DIFF | 169 | 86 | 4/87 | clean | E removed the 4 zero-caller accessors (Wheels_SelectForVehicle/GetEntry/GetClassForModel/GetCount); C keeps them. |
| `extras/wheels.h` | BOTH-DIFF | 44 | 37 | 5/12 | clean | Same dead-code sweep: E dropped 4 accessor decls, C still declares them. |
| `extras/vehicles.cpp` | BOTH-DIFF | 378 | 375 | 0/3 | clean | E removed GetVehicleDBCount/GetVehicleDB (-3, +0). |
| `extras/ragdoll_death.h` | BOTH-DIFF | 143 | 143 | 1/1 | clean | 1-line: the opaque dismemberment ptr is now documented as coming from sftbdyphsx.h on E (dismember.h on C). |
| `extras/debugmenu_public.h` | ONLY-C | 152 | - | -/- | - | only in C: extern "C" { |
| `extras/dismember.cpp` | ONLY-C | 633 | - | -/- | - | **possible rename** entities/sftbdyphsx.cpp (0.51 - likely coincidental). only in C: ============================================================ |
| `extras/dismember.h` | ONLY-C | 54 | - | -/- | - | only in C: ============================================================ |
| `extras/skygfx_bridge.cpp` | ONLY-C | 134 | - | -/- | - | only in C: struct BridgeCommand { |
| `extras/texdb.cpp` | ONLY-C | 346 | - | -/- | - | only in C: static TexInfo faketexinfo; |
| `extras/water_swell.h` | ONLY-E | - | 121 | -/- | - | only in E: water_swell.h - the canonical (x,y,t) -> surface-height water swell law |
| `extras/brdfLibrary.h` | IDENTICAL | 627 | 627 | -/- | - | byte-identical |

**Merge recommendation**

**Base: mixed, all small.** E for `wheels.*` and `vehicles.cpp` (pure dead-code sweep - take E). C for `veh_shaders.cpp` (6 extra helpers). `ragdoll_death.*`: hand merge (tiny) - E adds 2 functions, C has `ReadIniInt`. `dismember.*`, `texdb.cpp`, `skygfx_bridge.cpp`, `debugmenu_public.h` are C-only; `water_swell.h` is E-only.

### peds (E-only subsystem)

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `peds/peds_pipe.cpp` | ONLY-E | - | 265 | -/- | - | only in E: peds_pipe.cpp — ped pipe control point (Phase 1 skeleton + Phase 3 SKIN |
| `peds/peds_pipe.h` | ONLY-E | - | 179 | -/- | - | only in E: peds_pipe.h — ped pipe control point (Phase 1 skeleton, INERT until wired). |
| `peds/skin.cpp` | ONLY-E | - | 1279 | -/- | - | only in E: skin.cpp — skin/skin-material sub-module. Phase 3 (SKIN absorb) LIVE. |
| `peds/skin.h` | ONLY-E | - | 216 | -/- | - | only in E: Exported for the render_callbacks legacy (pedsPipeEnable=0) fallback: |

**Merge recommendation**

**Base: E, wholesale.** `peds/` does not exist on C. Copy the whole directory; `premake5.lua` globs `src/*/*` per directory, so `peds/` needs a new `files` line or a wildcard change (out of this lane's scope - flag to the orchestrator).

### root (src/)

| File | Class | C ln | E ln | +E/-C | C uncommitted | What differs |
|---|---|---|---|---|---|---|
| `skygfx.h` | BOTH-DIFF | 1437 | 1733 | 595/299 | modified | Central config/externs header: both added large blocks (E +595, C -299). C is dirty with today's fixes. |
| `texdefs.cpp` | ONLY-E | - | 2393 | -/- | - | only in E: texdefs.cpp — unified texture-definition layer. |
| `texdefs.h` | ONLY-E | - | 277 | -/- | - | only in E: texdefs — unified texture-definition layer (texdb.txt metadata + |

**Merge recommendation**

**Base: hand merge.** `skygfx.h` is the shared root header: both sides added big blocks (E +595, C -299) and C is dirty. Merge E's structure first, then apply C's dirty diff hunk by hunk with a build after each. `texdefs.cpp/.h` are E-only - copy over if E's code references them.

## Non-source files under `src/` (E only)

| File | Class | Note |
|---|---|---|
| `.lsai/mjsf.json` | ONLY-E | generated/tooling artifact (LSAI workspace config) - do not copy into C |
| `entities/.lsai/mjsf.json` | ONLY-E | generated/tooling artifact (LSAI workspace config) - do not copy into C |
| `graphify-out/graph.json` | ONLY-E | generated/tooling artifact (graphify graph dump, 620 KB, contains absolute E: paths) - do not copy into C |

## Likely renames (ONLY-C name ~ ONLY-E name, by line overlap)

| C file | Best E match | Overlap | Verdict |
|---|---|---|---|
| `render/neo.h` | `render/neopipe.h` | 0.99 | rename - take E's, drop C's |
| `render/PC_PlantsMgr.h` | `render/grasssys.h` | 0.96 | rename - take E's, but C also has `GrassSystem.h` + `PC_GrassRenderer.cpp` (extra) |
| `entities/Ragdoll.h` | `entities/sftbdyphsx.h` | 0.51 | verify by hand |
| `render/neoCarpipe.cpp` | `render/neopipe.cpp` | 0.41 | verify by hand |
| `render/neoWaterdrops.cpp` | `render/neopipe.cpp` | 0.43 | verify by hand |
| `extras/dismember.cpp` | `entities/sftbdyphsx.cpp` | 0.51 | probably coincidental (shared RW boilerplate) |
## Hand-merge priority list (suggested lane order)

Order is judgment-based (dependency + risk), not the raw changed-line ranking above - the tree moves, the order should not.

| Wave | File(s) | Why |
|---|---|---|
| 1 | `render/postfx.*` + E's `postfx_*` TUs | biggest conflict, needs a dedicated lane |
| 2 | `core/main.cpp` + E's core split TUs | every hook lives here |
| 3 | `skygfx.h` | shared root header - do it after 1-2 so the extern set is final |
| 4 | `render/buildingPipe.cpp`, `render/vehiclePipe.cpp` | same shape: C's helper families vs E's newer paths |
| 5 | `render/waterPipe.cpp`, `render/pipelinecommon.cpp`, `render/forwardplus.cpp` | large, mostly one-sided rewrites |
| 6 | `render/envmap.cpp`, `render/depthhook.cpp` | both rewrote them independently |
| 7 | `core/crashhandler.cpp` + `core/diagnostics.*` | merge as one unit |
| 8 | `entities/chars.cpp` | dirty on C |
| 9 | everything small (`rw/*`, `extras/*`, `core/weather.*`, `core/presets.cpp`, `core/debugmenu_ui.cpp`) | each small |
