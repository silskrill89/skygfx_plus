# Source-Coverage Map — full codebase inventory × documentation-gap audit

> **Errata (2026-12-31, docs-correlation lane B — this report is a snapshot, several counts have
> moved since):**
> - §4 / §7.10 "no `docs/ini_map.md` exists" — it exists now (generated, 435 lines, 363 keys,
>   `docs/ini_map.md`); §7.10 and §8.3 are closed.
> - §4 "186 parsed keys not documented" — `docs/INI Configuration.md` was regenerated (185 key
>   rows + `[Race]`/`[World]`/`[General]` + INI-only sections); §7.3 closed, §7.4 mostly closed
>   (residual stale rows are marked "NOT PARSED" in place).
> - §1 "presets 4+" — actually **17** presets (`skygfx.h:290` `NUM_PRESETS`).
> - §6 tools "46 `.py` + 11 non-Python" — now **51 `.py` + 11 non-Python = 62 files** under
>   `tools/` excluding `__pycache__` (24 in `_archive/`).
> - §2 hook counts (138/107/22) are superseded by `docs/reports/hook-inventory.md` (≈214 unique
>   addresses enumerated; its §0 already says so).
> - §4 INI "341 reads / 325 unique" vs `spec-match-audit.md` "save 353 / load 359" vs `ini_map.md`
>   "363 keys" — three different counts; see `docs/reports/spec-docs-correlation.md` §3.
> - §7.7 `docs/File Inventory.md` broken relative link fixed, banner already present.
> - **Render/shader addendum (2026-12-31, lane A):** §5 "98 HLSL: `ps/` 70 … root 3" — actual
>   `ps/` **68**, `vs/` 19, root **4**, `include/` 7 (68+19+4+7 = 98; the old row summed to 99);
>   §5 `buildingPipePS.hlsl` row — `fast_build.py` compiles only `main_terrainSplat` from the root
>   file (the other five entries compile from the `ps/` copies); §1 `vehiclePipe.cpp` (5338) →
>   **5401**, `main_config.cpp` (4115) → **4172**, `skygfx.h` (1855) → **1884**, "42 `postfx_*.cpp`
>   + `postfx.cpp`" → **36** `postfx*.cpp` repo-wide; §2 documented-hook row `vehiclePipe.cpp:5315`
>   → **`:5378`** (matches `hook-inventory.md`); §1 "`Config` (354 fields)" vs `spec-match-audit.md`
>   "of 340" — unreconciled, not re-counted. Full detail: `spec-docs-correlation.md` D-R8/C-R10.


Date: 2026-12-31 · Branch `expIV-work`, commit `870acce` · Lane: read-only on code; this file is the only write.
Method: exhaustive file listing (`find src shaders tools`), receipt-tag grep (`dbglog*\("\[Tag\]"`),
hook grep (`InjectHook|InterceptCall|Nop|Patch`), INI-parse grep (`cfg.get`/`getInt2` in
`main_config.cpp`), menu-row grep (string-literal intersection of `menu_*.cpp`/`debugmenu_ui.cpp`
against parsed keys), `resource.h`/`Resource.rc`/`fast_build.py multi_entry` cross-check, and
cross-reference against `docs/` (67 root + 643 reports + 40 plans), `.serena/memories` (43 notes),
`memory-bank/` (8 files), `AGENTS.md`.

Counts at a glance:

| Surface | Count |
|---|---|
| `src/` source files | 170 `.cpp` + 111 `.h` = **281** (~161k LOC; `render/` 98.9k, `core/` 33.6k, `race/` 11.5k) |
| `shaders/` HLSL | **98** (88 entry files + 7 `include/` + redirects) |
| Embedded shader resources | **105** `IDR_*` (`resource.h`) → 104 `RCDATA` rows (`Resource.rc`) → 117 `.cso` on disk |
| Hook sites (`InjectHook`/`InterceptCall`) | 138 calls → **107 unique addresses** |
| Unique receipt tags (`dbglog*("[X]`) | **379** |
| INI keys parsed | **341 reads / 325 unique key names** (324 `[SkyGfx]`, 12 `[Race]`, 4 `[World]`, 1 `[General]`) |
| ImGui menu rows | ~311 of 325 parsed keys have a menu string/row; **14 parsed keys have no row** |
| `tools/` scripts | 46 `.py` + 11 non-Python (per `docs/reports/tools-dedupe.md`) |

---

## §1 Architecture map

| Module | Purpose | Key files (LOC) | Documented? |
|---|---|---|---|
| **core/main** | DLL entry, DllMain, hook install, timers, plugin attach, version check | `src/core/main.cpp` (951), `main_hooks.cpp` (672), `hooks.h`, `main_internal.h` | PARTIAL — AGENTS.md §Key Source Files lists only `main.cpp`; `deep-audit-core.md` covers all 27 `core/*.cpp` in full |
| **core/config** | THE single INI parser (`readIniFile` `:960-2837`), saver (`saveConfigTo` `:2910-3454`), clamps, read-tracking, `[Race]`/`[World]` keys | `main_config.cpp` (4115) | PARTIAL — `docs/INI Configuration.md` + `docs/reports/ini-key-audit.md` document 154 of 325 keys (see §4) |
| **core/menu** | Two menus: ImGui debug menu (`menu_rows/sections/presets/settings`, `debugmenu_ui`) + native SA-style menu (`menu_native` 4956, bridge) | 12 files, ~9.4k | DOCUMENTED (extensive: `native-menu-a1..a19`, `menu-R23`, `ui-look-*`, `dedupe-menu.md`) |
| **core/presets** | 4+ preset configs, vanilla preset, preset round-trip with INI | `presets.cpp`, `presets_table.cpp`, `presets_vanilla.cpp`, `presets_internal.h` | DOCUMENTED (`default-maxed-preset.md`, `q02/q03-preset-columns`) |
| **core/weather** | Multi-timecyc weather system over `CTimeCycle`; sun/dir/timecyc splits | `weather*.cpp` (5 files) | DOCUMENTED (`docs/Weather Timecycle.md`, `Timecycle Fix.md`) |
| **core/misc** | Grass plant mgr, cutscene lights, scene hygiene, radar hooks, ped/misc, diagnostics, crash handler, modeManager (inert stub) | `main_grass/guards/lights/misc/ped/scene.cpp`, `radar_hooks.cpp`, `diagnostics.cpp` (2581), `crashhandler.cpp` (1771), `modeManager.h` | PARTIAL — DA1 read them; `modeManager.h` BACKPORT-TODO stub noted only in header |
| **render/pipes** | Building pipe (PS2/Xbox/PBR/GTAIV callbacks), vehicle pipe (PS2/Xbox/Neo/Leeds/Mobile/Env/GTAIV/PBR), water pipe, pipe creation hooks | `buildingPipe.cpp` (5913), `vehiclePipe.cpp` (5338), `waterPipe.cpp` + 4 splits, `neoCarpipe.cpp` | DOCUMENTED (`docs/Building Pipeline.md`, `Vehicle Pipeline.md`, `Neo Vehicle Pipe.md`, `Water Rendering.md`, `deep-audit-world-pipes.md`) |
| **render/pipeline-\*** | Shared plumbing split from `pipelinecommon.cpp`: shader loader, lights, ambient chain, IBL gate, state doctrine, transform | `pipeline_shaders/lights/ambient/ibl/state/transform.cpp`, `pipelinecommon.cpp` | DOCUMENTED (`deep-audit-render-core.md`, `state-sync-extended-audit.md`, `interop-contracts.md`) |
| **render/postfx** | 40+ TUs: colour filter (switch/dispatch/modern), SSAO, SMAA, radiosity (classic/VCS), tonemap/luminance, pipe-chain, IV grade, bloom/DOF via `postfx_fx_*`, front-buffer, reset/guard, receipts | 42 `postfx_*.cpp` + `postfx.cpp` | DOCUMENTED (DA2/DA3, `verify-postfx.md`, `postfx-*` reports; largest doc surface in repo) |
| **render/shadows** | Shadow facade, shadow contract (StateTxn span), sun shadow map (single cascade + PCF), interior shadows, bld_shadow | `shadows.cpp`, `shadowContract.cpp` (3588), `sunShadow.cpp`, `interior_shadows.cpp`, `bld_shadow.cpp` | DOCUMENTED (`shadows-master.md`, `sun-shadow-design.md`, `shadow-contract-review.md`, `interior-shadows.md`) |
| **render/env/reflect** | Env-map capture/mips/probe, sphere reflections, mirror pass (4 TUs), vehicle env/glass/specular, forward+ (4 TUs) | `envmap.cpp` (1614) + `env_capture/mips/probe`, `mirrorPass*` (4), `vehicle_env/glass/specular`, `forwardplus` + `fp_*` | PARTIAL — DA4 covers pipes; `forwardplus` has only 6 docs, `mirror` root doc = 1 |
| **render/sprites** | Corona shield (4 TUs), sprite flush shield (4 TUs), sprite window (2), transparency, motion FX, skin node hook, texalpha (TAC), zstate, statecontract, depth prepass | 20+ files | PARTIAL — `corona-master.md`, `sprite-windows-unified.md`, `zstate-audit.md`, `texalpha` in DA-reports; no root design docs for motion_fx/zstate/depthPrepass |
| **render/veg** | Tree wind + TreeAlpha, grass renderer, utility noise, particles GPU, gta5_mode (STUB) | `treeWind.cpp`, `PC_GrassRenderer.cpp`, `utilitynoise.cpp`, `particles_gpu.cpp`, `gta5_mode.cpp` | PARTIAL — `veg-O1..O6`, `veg-V1..V8` reports; `gta5_mode` stub only 8 doc mentions |
| **entities/chars** | Ped render/ambient/contract/texture (5 TUs) + PlantSurfPropMgr | `chars*.cpp` (3.7k) | DOCUMENTED (`deep-audit-entities.md`, `verify-chars.md`, `leak-audit-chars.md`) |
| **extras** | Vehicle registry (`vehicles.cpp`), veh_shaders data bridge, wheels DFF system, texdb (4 TUs) | 4.3k | PARTIAL — DA6 covers; `wheels-*` docs exist; texdb root doc = 1 |
| **race/** | R01–R28 racing feature: core/state/hooks/checkpoints/markers/route/HUD/modes/opponents/AI/rubberband/results/rewards/progress/gate/data | 16 cpp (11.5k) | DOCUMENTED — every file header cites its `race-R*` report (21 reports) |
| **world/** | MCLA world asset packs (W01–W13): loader + zone registry | 2 cpp (3.1k) | DOCUMENTED (`world-W01..W13`, 14 reports) |
| **rw/** | RW 3.6 wrappers: gta.cpp (WRAPPER/EAXJMP), normalmap plugin, pipeplg, extendedplg, normmap_stubs, dead `defaultFuncs.cpp` (emptied) | 4.5k | DOCUMENTED (`RW_SDK_REFERENCE.md`, `RW SDK Reference.md`, `deep-audit-extras-rw.md`, `dedupe-dead-rw-code.md`) |
| **skygfx.h** | Umbrella header: enums (Pipeline/Car/Building/GamePreset), `Config` (354 fields), 106 externs, `CPostEffects`, MaterialRecord | 1855 lines | PARTIAL — AGENTS.md documents only PBR register subset; Config fields individually tracked via INI audit |

---

## §2 Hook inventory (address → handler → file:line → documented?)

138 `InjectHook`/`InterceptCall` calls, 107 unique addresses. **Documented: 22/107** (in any of
`docs/SkyGFX Source Code Reference.md` hook table, `docs/GTA SA Key Addresses.md`, `AGENTS.md`,
`docs/reports/leak-audit-core-hooks.md`). The other **85 are undocumented as hook sites** (some
addresses appear in RE reference docs but not as *our* install sites).

### Documented (22) — cite `SkyGFX Source Code Reference.md:81-127`, `AGENTS.md:134-137`

| Addr | Handler | Site | Doc |
|---|---|---|---|
| 0x53C15E | CustomBuildingPipeline__Update | buildingPipe.cpp:5862 | SrcRef:81 |
| 0x5D7100 | CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2 | buildingPipe.cpp:5863 | SrcRef:82, AGENTS |
| 0x5D7D90 | CCustomBuildingPipeline__CreateCustomObjPipe_PS2 | buildingPipe.cpp:5864 | SrcRef:83 |
| 0x5D7F40 | IsCBPCPipelineAttached | buildingPipe.cpp:5868 / normalmap.cpp:267 | SrcRef:84 |
| 0x5D7200 | Patch 0xC3 disable interpolation | buildingPipe.cpp:5865 | SrcRef:85 |
| 0x5DA610 | CustomPipeAtomicSetup_hook | normalmap.cpp:189 / main.cpp:677 | SrcRef:91,123 |
| 0x5DAE61 | saveIntensity | main_hooks.cpp:527 | SrcRef:92 |
| 0x5DAEC8 | Patch setTextureAndColor | main_hooks.cpp:529 | SrcRef:93 |
| 0x5D9EEB / 0x5D9EFB | D3D9RenderDefault_DUAL / Black_DUAL | main.cpp:673-674 | SrcRef:94-95 |
| 0x4C88F0 | give vehicle pipe to upgrades → 0x5DA610 | main.cpp:677 | SrcRef:96 |
| 0x704D1E | CPostEffects::ColourFilter_switch | main.cpp:726 | SrcRef:102, AGENTS |
| 0x704D5D / 0x704FB3 | CPostEffects::Radiosity | main.cpp:727-728 | SrcRef:103-104 |
| 0x704D48 | DarknessFilter_fix | main.cpp:729 | SrcRef:105 |
| 0x704F4B / 0x704F59 | InfraredVision_PS2 / Grain_PS2 | main.cpp:732-733 | SrcRef:106-107 |
| 0x5BCF14 | afterStreamIni_LoadTime | main.cpp:646 | SrcRef:113 |
| 0x7491C0 | myDefaultCallback → chars_pedHookCb | main.cpp:651 / chars_render.cpp:1298 | SrcRef:114 |
| 0x5BF8EA | CPlantMgr_Initialise | main.cpp:659 | SrcRef:115 |
| 0x756DFE | rxD3D9DefaultRenderCallback_Hook | main.cpp:660 | SrcRef:116 |
| 0x5DADB7 | fixSeed | main_hooks.cpp:525 | SrcRef:117 |
| 0x53EBE9 | CPostEffects::DrawFinalEffects | main.cpp:742 | AGENTS:135 |
| 0x5D9FE9 | setVehiclePipeCB | vehiclePipe.cpp:5315 | AGENTS:137 |

### UNDOCUMENTED (85) — grouped by file:line

**PostFX / frame (render-critical, rank 1)**
| Addr | Handler | Site |
|---|---|---|
| 0x53EAD3 | RenderEffects_hook | main.cpp:703 |
| 0x53E227 | CPostEffects__Render_hook | main.cpp:711 |
| 0x53EABF | RenderScene_hook / LoadTime | main.cpp:644, main_hooks.cpp:185 |
| 0x53DCAC, 0x53DFD8 | CCoronas__RenderReflections_hook | main.cpp:705-706 |
| 0x53E12B | CCoronas__RenderSunReflection_hook | main.cpp:707 |
| 0x53E175 | CSkidmarks__Render | main.cpp:681 |
| 0x5BD779 | CPostEffects::Initialise | main_hooks.cpp:445 |
| 0x748CFB | InitialiseGame(_LoadTime/_hook) | main.cpp:643, main_hooks.cpp:451 |
| 0x7FB824/0x7FB885/0x7FB8A6 | Im2dSetPixelShader / ColorMod / AlphaMod hooks | postfx.cpp:320-322 |
| 0x700B6B | CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect (pointLightSpriteFix) | main.cpp:748 |
| 0x704EDA/0x704EE8/0x705078/0x705091 | NightVision_PS2 / Grain_PS2 | main.cpp:735-740 |

**Water / clouds / scene hygiene**
| Addr | Handler | Site |
|---|---|---|
| 0x6E8790/0x6E8EF1/0x6E91E4/0x6E9963 | CWaterLevel__RenderAndEmptyRenderBuffer_hook | main_hooks.cpp:646-649 |
| 0x53DCA2/0x53DFA0 | CClouds__Render_hygiene | main_hooks.cpp:581-582 |
| 0x53E121 | CClouds__RenderBottomFromHeight_hygiene | main_hooks.cpp:588 |
| 0x714145→0x71422A | disableClouds jump | main_hooks.cpp:575 |
| 0x713C4C | renderMoonMask | main_hooks.cpp:662 |
| 0x6ABCFD | doglare (sunGlare) | main_hooks.cpp:592 |

**Pipes / env / skin**
| Addr | Handler | Site |
|---|---|---|
| 0x5D5B10 | CCustomCarEnvMapPipeline__PreRenderUpdate | vehiclePipe.cpp:5317 |
| 0x5D5B80 | CCarFXRenderer__IsCCPCPipelineAttached | vehiclePipe.cpp:5322 / normalmap.cpp:325 |
| 0x7323C0 | CVisibilityPlugins__RenderWheelAtomicCB | vehiclePipe.cpp:5318 |
| 0x80483C | RwTextureRead_HACK | vehiclePipe.cpp:5330 |
| 0x536BCE, 0x5540AD, 0x554174, 0x5543C2, 0x554504, 0x55495E, 0x409870 | CEntity::GetIsOnScreen family (envmap visibility) | envmap.cpp:1604-1610 |
| 0x53E9F9 | RenderSphereReflections | envmap.cpp:1613 |
| 0x53D903 | PipelinePluginAttach → normalmap_pluginAttachHook | normalmap.cpp:645, main.cpp:775 |
| 0x7491C0 (chars) | chars_pedHookCb / restore | chars_render.cpp:1298,1315 |
| 0x534E90 | TreeWind_ModifyMatrixForTreeInWind | main_hooks.cpp:654 |

**Shadows / sprites / corona / transparency (rank 1-2)**
| Addr | Handler | Site |
|---|---|---|
| 0x53DDD6 / 0x53E0BE | ShadowBeginA/B_hook | shadows.cpp:1360-1661 |
| kStencilPassAddr, kCompositeCallAddr, kStaticPassAddr, site table | StencilPass/DrawRect/ShadowStatic/legacy-sync hooks | shadowContract.cpp:1593,1613,2117,3100,3235,3300,3526 |
| coronaEntry, CPointLights site, sprite sites, hooks[i] table | corona blendprobe / pointlight / halo / cone hooks | coronaShield.cpp:1381,1408,1434,1454,1514 |
| 0x701FE9-family + indexed draw sites | SpriteFlushIndexedDraw / PostFxFlush hooks | spriteFlushShield.cpp:1974,1976,1999 |
| Transparency_RenderEntityList_hook (site) | entity-list transparency park | transparency.cpp:427 |
| MirrorPass_RenderMirrorBuffer (site) | CMirrors composite | mirrorPass.cpp:817 |

**Guards / diagnostics / menu / race / texdb / misc**
| Addr | Handler | Site |
|---|---|---|
| 0x7480D6 / 0x746924 / 0x746960 / 0x748E87 | window/media null guards | main_guards.cpp:112,183,274,330 |
| 0x7FAD30 / 0x7FAD90 / 0x7618B0 | FrustumTestSphere/Box_Guard, PSSetCameraConstantD_Guard | main.cpp:661-663 |
| 0x7646E0 | _rwD3D9VSGetComposedTransformMatrix | main.cpp:620 |
| 0x42453B/0x42454D/0x5A3476…0x5A3DFB + 8 Patch sites | ps2rand/ps2srand/normalize | main.cpp:762-794 |
| 0x5E675E/0x5E676D/0x706BC4/0x706BD3/0x7113B8/0x711D95/0x70F9B8 | FX::GetFxQuality_ped/stencil | main_hooks.cpp:544-550 |
| 0x553AD1→0x553AE5, 0x742E33, 0x742FE0, 0x74721C, 0x5BBF6F/0x5BBF83 (Nop/Patch) | misc game patches | main.cpp:680, main_hooks.cpp:590,595,596,497-501 |
| kVaSetLightColours/kVaSetAmbientColours/kVaDeActivateDirectional | cutscene light hooks | main_lights.cpp:1015,1031,1047 |
| s_origCTimeCycleUpdate site | interior sun | main_scene.cpp:486 |
| kProcessMenuOptionsSite / kSwitchToNewScreenSite | native menu hooks | menu_native.cpp:4800,4808 |
| 0x731CCB / 0x7319EB / 0x731FD5 | addTxdSlot / setCurrentTxd / TexDbFindCB | texdb.cpp:201-202, texdb_lookup.cpp:485 |
| 0x4C4412, 0x534335 | CTagManager SetupAtomic / RenderTag | main.cpp:714-715 |
| 0x5A3C75…0x5A3D05 | ps2rand sites (5A3 block) | main.cpp:778-793 |
| 0x6FB17C Nop/Patch, 0x5901BD, 0x748AA8, 0x733313…0x73444A, 0x6E716B/6E7176, 0x553C7D…, 0x726516… | misc byte patches | main_config.cpp:172-179, main_hooks.cpp:620,624, main.cpp:801-826, texdb_lookup.cpp:485 |
| 0x420C40 (commented madness), 0x71FAE0 (commented) | disabled | envmap.cpp:1611-1612 |

**Risk note:** the PostFX-frame cluster (0x53EAD3, 0x53E227, 0x53EABF, 0x53E175, 0x7FB824-8A6)
and the shadow cluster (kStencilPassAddr family, 0x53DDD6/0x53E0BE) are render-critical and
have **zero hook-table documentation** — only in-code comments.

---

## §3 Receipt/log-tag inventory

379 unique `dbglog*("[Tag]")` tags in `src/`. Frequency leaders (occurrences): `[PostFX]` 117,
`[Race]` 87, `[NativeMenu]` 57, `[Menu]` 46, `[ShadowContract]` 35, `[PipeChain]` 34,
`[EnvMap]` 30, `[SMAA]` 28, `[GUARD]` 28, `[UISkin]` 25, `[VEHICLE]` 24, `[water]` 23,
`[MirrorPass]` 20, `[RasterInit]` 19, `[ForwardPlus]` 18, `[VehiclePBR]` 17, `[Tonemap]` 16,
`[Dump]` 16, `[SMAA-DIAG]` 15, `[LegacySync]` 14.

**Documentation status:** 352/379 tags *appear somewhere* in `docs/`, but appearance ≠ meaning.
Meaning-level documentation exists for only **~55 tags**:
- `.serena/memories/receipt-health.md` — 10 tags with healthy/broken signatures (`font_flush`,
  `statesync`, `mb_pssplit`, `splashfoam`, `water` flatroute, `PtLightColor`, `bind-elision`,
  `PedRS`, `veg` tex0, `MirrorPass`).
- `docs/reports/angel-receipt-coverage-verify.md` — 44 table rows (mostly log-observation, partial meaning).
- `shadow-receipts-runbook.md`, `blockgrid-receipts.md`, `final-receipt-reconciliation.md` — tag-specific.

### Tag → first emitter (render-critical subset)

| Tag | First emitter | Meaning (from code context) | Documented? |
|---|---|---|---|
| `[PostFX]` | entities/chars_render.cpp:142 (also 40+ postfx TUs) | postfx pass gating/state receipts | PARTIAL (98 docs mention; no tag catalog) |
| `[ShadowContract]` | core/menu_settings.cpp:486, render/shadowContract.cpp | StateTxn span around game shadow pass | YES (`shadow-contract-review.md`, runbook) |
| `[PipeChain]` | render/postfx_pipechain.cpp:90 | 4-pass pipe-chain ping-pong + classify | PARTIAL (2 docs) |
| `[EnvMap]` | render/envmap.cpp:217 | env capture/probe lifecycle | PARTIAL (20 docs) |
| `[SMAA]` / `[SMAA-DIAG]` | render/postfx_finaleffects.cpp:60, postfx_smaa_pass | SMAA pass receipts | PARTIAL |
| `[VEHICLE]` / `[VehiclePBR]` | render/vehiclePipe.cpp:83 / :2049 | vehicle callback + PBR upload receipts | PARTIAL |
| `[BUILDING]` / `[Bld*]` (40+ Bld tags) | render/buildingPipe.cpp:639, bld_receipts.cpp | building material/variant/splat receipts | PARTIAL (`blockgrid-receipts.md`, `bld-*` reports) |
| `[ForwardPlus]`, `[FpCollect]`, `[FpCull]`, `[FpUpload]` | render/forwardplus.cpp:300, fp_collect.cpp:79 | cluster light pipeline | PARTIAL (6 docs) |
| `[MirrorPass]` | render/mirrorPass.cpp:296 | mirror composite install/state | YES (15 docs) |
| `[RasterInit]` | render/postfx_smaa_init.cpp:28 | deferred raster init | NO dedicated doc |
| `[GUARD]` / `[G1Guard]` / `[EXITGUARD]` | entities/chars_render.cpp:85, core/main.cpp:346, render/vehicle_env.cpp | null-frame / address-space guards | PARTIAL (leak-audit-* reports) |
| `[Config]` / `[IniWatch]` / `[Preset]` / `[IVMigrate]` / `[LegacyFaithful]` | core/main_config.cpp:526/:3367/:…/:2127/:2610 | INI load/reload/migration receipts | PARTIAL (`ini-audit-1..4`, `ini-key-audit`) |
| `[Race]` / `[RaceWorldCfg]` | core/main_config.cpp:265/:684, race/* | race config + session receipts | YES (race-R* reports) |
| `[StateTxn]` / `[StateSync]` / `[StateBlock]` | render/state_txn.cpp:64, state_sync.cpp | 3-layer render-state doctrine | YES (`state-sync-extended-audit.md`) |
| `[LoadTime]` | core/main.cpp:432 | init timing receipts | NO |
| `[hooksite]` | core/main.cpp:750 | hook install decisions | NO |
| `[Profiler]` / `[LogVol]` / `[SESSION]` | core/diagnostics.cpp:1988 | diagnostics plumbing | PARTIAL (`Debug Tools.md`) |
| `[CutsceneLight]` / `[CutsceneGate]` / `[AmbChain]` / `[IntSun]` | main_hooks.cpp:209, postfx_colourfilter_switch.cpp:42, pipeline_ambient.cpp, main_scene.cpp:437 | lighting chain receipts | PARTIAL (`cj-flicker-*`, `cutscene-*` reports) |
| `[Neo*]` (Neo/NeoCar/NeoEnv/NeoDrops/NeoRender/NeoState) | render/neoCarpipe.cpp:53, neo_env.cpp:46, neoWaterdrops.cpp:174 | neo pipe + water drops | PARTIAL (`Neo Vehicle Pipe.md`) |
| `[Tonemap]` / `[IVGrade]` / `[Radiosity_VCS]` | postfx_colourfilter_modern.cpp:153, postfx_radiosity_vcs.cpp:173 | grade/tonemap/VCS radiosity | YES (aces/tonemap reports) |
| `[WaterBody]` / `[WaterUp]` / `[WaterProfile]` / `[WaterRes]` | render/water_body.cpp, water_upload.cpp, water_profile.cpp, water_resources.cpp | water split receipts | PARTIAL (`Water Rendering.md` is 66 lines) |
| `[SpriteQuad]` / `[FlushShield]` / `[Sf*]` / `[Corona*]` (15 tags) | spriteFlushShield.cpp:206, coronaShield.cpp:166 | sprite/corona depth accounting | PARTIAL (`corona-master.md`, `sprite-windows-unified.md`) |
| `[World]` | core/main_config.cpp:265 | world pack config | YES (world-W* reports) |
| `[Dump]` / `[WhiteFrame]` / `[BloomInfo]` / `[LumAudit]` / `[MBOut]` | postfx_receipts.cpp, postfx_wfreceipt.cpp, postfx_temporal.cpp:1036 | diagnostic probes | PARTIAL |
| remaining ~200 tags (Amb*, Ped*, Bld*, Veh*, Env*, Fx*, Depth*, Shadow*, Tree*, Grass*, IV*, Reset*, ZState*, …) | spread across render/ + entities/ | mostly per-frame diagnostic receipts | INCIDENTAL mentions only — **no meaning catalog** |

**Gap:** there is no single receipt catalog mapping `[Tag]` → emitter file:line → meaning →
healthy signature. `receipt-health.md` (10 tags) is the closest and is 47 lines.

---

## §4 INI key inventory → consumer → ImGui row → documented?

Parser: `readIniFile()` `src/core/main_config.cpp:1222-…` (single parse site; all other files read
the resolved `config`). 341 `cfg.get`/`getInt2` reads → **325 unique key names**: `[SkyGfx]` 324 reads,
`[Race]` 12, `[World]` 4, `[General]` 1. External readers whitelisted in `kExternalKeys`
(`main_config.cpp:2836-2841`): `debugOverlay` (debugmenu_ui.cpp:1419), `enableNormalMaps`
(**no reader — dead key**), `forwardPlusFallback` (forwardplus.cpp:182), `stochastic` (alias).

| Metric | Count | Source |
|---|---|---|
| Unique parsed keys | 325 | this audit |
| Keys with an ImGui/native menu row (string present in `menu_*.cpp`/`debugmenu_ui.cpp`) | **311** | string intersection |
| Parsed keys with **NO menu row** | **14** | below |
| Documented table keys in `docs/INI Configuration.md` | 154 | this audit (ini-key-audit says 153) |
| Documented keys with a parse site | 137 | comm |
| Documented keys with **no parse site** (stale/renamed) | **13–17** | ini-key-audit §A |
| Parsed keys **not documented** | **186–188** | ini-key-audit §B (B1: `[Shadows]/[Ped]/[Effects]/[Core]/[General]` 27, …) |

### Keys with NO ImGui row (14) — flag

`grassInstancing`, `ivGradeMask`, `ivMode` (read-only alias), `legacyFaithful`,
`normalBufferOffset`, `normalBufferScale` (retired — reads commented out),
`normalMapPlayerOnly`, `raceDataDir` (path string), `reflectionMode`, `reflectionOverrides`,
`stochastic` (alias), `tagsBuildingPipe`, `uiPreset` (internal UI state key),
`waterOverrides` (CSV blob).

Mostly intentional (aliases/paths/internal), but `grassInstancing`, `legacyFaithful`,
`reflectionMode`, `tagsBuildingPipe` are user-facing levers with no UI affordance — flag for review.

### Rows with no parsed key (~9) — flag

`ambientClampEnable`, `debugOverlay`, `forwardPlusFallback`, `ivGradePreset`, `radiosityType`,
`reflectionStyle`, `transparencyEnable`, `vanillaMode`, `waterPreset` — of these `debugOverlay`/
`forwardPlusFallback` are external readers (documented in ini-key-audit §external); the rest are
derived/UI-only state. Rows are built in `menu_settings.cpp:81` `BuildSettingRows()` (macros
`rW/rI/rF/rE/rS/...`) + `menu_sections.cpp:487 BackfillRow()` + `menu_native.cpp`.

### Documentation status of INI keys

- `docs/INI Configuration.md` (332 lines, 26 sections): DOCUMENTED for 154 keys; "Parsed in"
  citations were drift-fixed to `main_config.cpp` (line 8 note), but **186 parsed keys have no row
  at all** (see `docs/reports/ini-key-audit.md` §B for the full list with parse/save line numbers —
  that report IS the key-level gap register and is kept current as of 2026-12-24).
- `[Race]`/`[World]`/`[General]` keys: **zero coverage** in `INI Configuration.md` (no `race*`,
  `world*`, `NoiseQuality` rows) — they live only in `main_config.cpp:2647-2660` and race/world
  reports.
- Machine-generated full map: `tools/ini_map.py` (regex consumer table → `--md/--json`), not
  checked into docs (no `docs/ini_map.md` exists).

---

## §5 Shader inventory

98 HLSL files: 88 entry-point files (`shaders/ps/` 70 incl. `xbox/` `gta5/`, `shaders/vs/` 19,
root 3) + 7 `include/` + `stochasticBuildingPS`/`unifiedPipe` (dead root sources). 105 `IDR_*`
in `resources/resource.h`, 104 `RCDATA` rows in `resources/Resource.rc` (1:1, no mismatches),
117 `.cso` in `resources/cso/` → **13 CSOs never embedded** (dead at runtime):
`GTA_SA_ModernColor, HairEnhance, IBL_SkyCloud, PBR_Lighting, SkinEnhance, VehiclePBR_GTA5,
grassSwayVS, iiiTrailsPS, mobileBuildingVS, pedPBRVS, postfxVS, ps2BuildingSSSVS,
vectorMotionBlur`.

### Multi-entry consolidated files (canonical: `tools/fast_build.py:421-473`)

| Source | Entries → CSO | Consumer |
|---|---|---|
| `vehiclePipeVS.hlsl` (root) | main_vehiclePBR→vehiclePBRVS, main_ps2CarFx, main_specCarFx, main_xboxCar, main_leedsCarFx, main_mobileVehicle, main_neoPass1, main_neoPass2 (8) | vehiclePipe.cpp / neoCarpipe.cpp via `ownVS` |
| `VehiclePBR_Modern.hlsl` | main, main_normMapVehicle, main_mobileVehicle, main_specCarFx, main_building, main_rubber, main_ps2EnvSpecFx (7) | vehiclePipe.cpp:500, buildingPipe (BuildingPBRPS), shader_variants.cpp:92-126 |
| `buildingPipePS.hlsl` (root) | main_simple, main_simpleDetail, main_simpleFog, main_xboxBuilding, main_normMapBuilding, main_terrainSplat (6) | buildingPipe.cpp |
| `Water_Parallax.hlsl` | main_xbox, main_iv, main_v, main_gta5 (4) | waterPipe.cpp (`waterStyle` 0-3) |
| `PipeChain.hlsl` | main, main_input, main_mid_a, main_mid_b, main_output, main_classify (6) | postfx_pipechain*.cpp (IDR_PIPECHAIN* 144-149) |
| `BloomPyramid.hlsl` | main_extract/downsample/upsample/composite (4) | postfx (IDR_BLOOM_* 270-273) |
| `DOFChain.hlsl` | main_coc/bokeh/tent/combine (4) | postfx (IDR_DOF_* 265-268) |

All other entry files use single-entry `/E main` rule (fast_build.py:486-521).

### Register documentation status

| Shader family | Registers | Documented? |
|---|---|---|
| VehiclePBR_Modern (PS) | c0-c46 + c48-c111 cluster | YES — AGENTS.md §PBR Shader Register Layout; `docs/VehiclePBR Modern.md`; full C++-writer cross-check in `deep-audit-shaders.md` §2 |
| buildingPBRVS/BuildingPBR PS | c0-c47 | YES — AGENTS.md (VS), deep-audit-shaders §2 (c47=`buildingPipe.cpp:2717`, c22/c23=`:2668`) |
| Water | c0-c6, c8-c22 | PARTIAL — deep-audit-shaders §2 (c7 dead), `Water Rendering.md` is 66 lines |
| SMAA/SSAO/postfx passes | per-pass (postfxVS + inline) | PARTIAL — deep-audit-shaders, no per-pass register table in root docs |
| vehiclePipeVS entries (ps2/xbox/leeds/mobile/neo) | c0-c32 incl. overloaded c30/c32 | PARTIAL — deep-audit-shaders §2 overload warnings; root `Vehicle Pipeline.md` is 82 lines |
| Latent s9/c49-c52 vs c48-c111 collision (Noise.hlsl vs cluster lights) | — | DOCUMENTED as risk in deep-audit-shaders §2 only |

### Dead/never-loaded resources (rank-1 code-health, documented in DA7 only)

- `IDR_CLOUDSSKYPS`, `IDR_CUSTOMBUILDINGVS`, `IDR_NORMMAPBUILDINGPS`, `IDR_NORMMAPVEHICLEPS` —
  defined in `resource.h`, embedded in `Resource.rc`, **never referenced in `src/`** (and absent
  from `shader_variants.cpp` table).
- `IDR_SKINPBR` — loader line commented out (`pipeline_shaders.cpp:509`) + absent from variant table.
- Dead root HLSL: `stochasticBuildingPS.hlsl`, `unifiedPipe.hlsl` (+ `buildingPipePS` duplicate
  stems) — documented in `deep-audit-shaders.md` §6.

**Coverage verdict:** shader tree is the best-documented surface (DA7 read all 91 sources;
`shader_variants.cpp` self-documents every embedded row with source/entry/quality/features).

---

## §6 TOOLS inventory

Live (`tools/` top level, one line each):

| Script | Purpose |
|---|---|
| `fast_build.py` | Smart incremental build: MSBuild + parallel FXC (multi_entry table :421) + deploy to `E:\games\...\skygfx.asi` |
| `fix_build.py` | Build script / bug-fix checklist helper |
| `build.bat` | Build wrapper (fast\|shaders\|deploy\|launch\|clean\|watch) |
| `compile_shaders.bat` | Delegates to `fast_build.py --shaders` |
| `skytool.py` | Unified knowledge CLI (sync/ingest/xref/graph/gaps/mem/dream/yt/research) |
| `ini_map.py` | Read-only INI key → code map generator (`--md`/`--json`) |
| `knowledge.py` / `memory.py` / `research.py` | Knowledge / memory / research subsystem CLIs (skytool backends) |
| `angel_swarm.py` | Self-healing free/paid model lane dispatcher (overnight queue → manifest) |
| `swarm/bootstrap.py` | Assigns the 8 free bots with directives |
| `perf_log_analyze.py` | `skygfx_dbg.log` performance analyzer |
| `live_correlate.py` | ShareX screenshot ↔ skygfx_dbg.log correlator |
| `visual_artifact_scan.py` | Scan screenshot batches for known visual artifact classes |
| `analyze_cj_flicker.py` | CJ/ped flicker screenshot-diff harness + receipt miner |
| `intro_flash_check.py` | Automated acceptance checker for intro-cutscene flash |
| `assets.py` | Unified asset tools |
| `release_packager.py` | Release packager |
| `proto.py` | Prototype iteration helper |
| `gemini_api.py` | Direct Gemini API CLI for the workflow |
| `extract_pdf_info.py` | Extract 32→64-bit transition info from Intel/MS PDFs |
| `gen_compile_commands.py` | `compile_commands.json` from `skygfx.vcxproj` for clangd |
| `fibrodyslexia.py` | Tkinter/flask accessibility helper (unrelated to render code) |
| `obsidian-mcp-wrapper.ps1/.bat` | Obsidian MCP server wrappers |
| `set_wer_localdumps.reg` | Windows WER LocalDumps registration (crash dumps) |
| `wheel_extractor.cpp` | Wheel DFF extractor (native) |

Subdirs: `race/` (`import_xarchive.py` R26 importer, `mcla_race_convert.py`, `mcla_mission_graph.py`,
`remap_routes.py` R27 Y-up→Z-up), `asset/` (`list_xarchive.py` W08, `convert_texture.py` W13,
`beta_provenance.md`), `refs/` (`scrape_la1992_refs.py`), `swarm/` (+`dispatch-checklist.md`),
`_archive/` (~20 retired scripts: memory-startup, gap_detector, dff_*, wheel_*, youtube_* …).

**Documentation:** `docs/reports/tools-dedupe.md` (57-file audit, 2026-12-26) + `AGENTS.md`
(covers only `fast_build.py`/`skytool.py`) + `docs/Build System.md`. No single purpose-index doc
for all 46 `.py`.

---

## §7 GAP LIST — ranked by risk

Legend: **R1** render-critical · **R2** operational/tooling · **R3** hygiene.
Status: UNDOC = no meaning-level doc · PARTIAL = exists but incomplete.

### R1 — render-critical (close first)

1. **Hook table: 85/107 addresses undocumented** (§2). PostFX-frame cluster (0x53EAD3,
   0x53E227, 0x53EABF, 0x7FB824-8A6), shadow cluster (kStencilPassAddr, 0x53DDD6/0x53E0BE),
   water×4, envmap visibility×7, corona/sprite shield hooks.
   *Missing:* address → handler → purpose → conflict-risk (SilentPatch) table.
   *Home:* new `docs/reports/hook-inventory.md` + 5-row summary in AGENTS.md §Hooks.
2. **Receipt catalog: ~324/379 tags without meaning-level docs** (§3). Per-frame diagnostic
   receipts (`[Bld*]` 40+, `[Ped*]`, `[Veh*]`, `[Fx*]`, `[Depth*]`, `[Reset*]`) have no
   emitter/meaning/healthy-signature mapping.
   *Missing:* tag → file:line → meaning → healthy/broken signature table.
   *Home:* expand `.serena/memories/receipt-health.md` (currently 10 tags) or new
   `docs/reports/receipt-catalog.md`.
3. **INI: 186 parsed keys undocumented** (`docs/reports/ini-key-audit.md` §B is the register but
   `INI Configuration.md` itself is the doc users read) + **zero `[Race]`/`[World]`/`[General]`
   coverage** in the INI doc. *Missing:* 186-row key table with type/default/range/consumer line.
   *Home:* regenerate `docs/INI Configuration.md` from `tools/ini_map.py --md`; add Race/World sections.
4. **13–17 documented INI keys with no parse site** (renamed/retired: `enableNormalMaps`,
   `normalBufferOffset/Scale`, `smaaPreset/Predication/Temporal`, `normalMap*`, `ps2ModulateVehicle`,
   `ps2grassFiles`) — users following the doc get no effect. *Home:* fix rows in
   `INI Configuration.md` (citations already drift-fixed once; re-verify).
5. **Dead embedded shaders**: 4 `IDR_*` never loaded + `IDR_SKINPBR` commented + 13 unembedded
   CSOs + 2 dead root HLSL. *Documented only in `deep-audit-shaders.md` §6* — not in AGENTS.md
   build rules or `Resource.rc` itself. *Home:* AGENTS.md gotcha + comments at `resource.h` sites.
6. **`modeManager.h` inert stub** (BACKPORT-TODO, all `ModeManager_*` return no-ops in
   `debugmenu_ui.cpp`) — documented only inside the header; 8 doc mentions of `gta5_mode` stub.
   *Home:* memory-bank `systemPatterns` note + AGENTS gotcha.

### R2 — operational/tooling

7. **`docs/File Inventory.md` is stale**: claims 67 src files / 69 HLSL; actual **281 src files /
   98 HLSL** (render/ alone is 107 cpp). Claims "Core 11 files", "Render 28" — wrong by 3-4×.
   *Fix:* regenerate or delete in favor of this map.
8. **No tools purpose-index** beyond `tools-dedupe.md` (deletion audit, not a user guide).
   *Home:* `docs/Build System.md` §tools or AGENTS.md table (10 rows).
9. **14 parsed keys with no menu row** (§4) — 4 user-facing (`grassInstancing`,
   `legacyFaithful`, `reflectionMode`, `tagsBuildingPipe`) have no UI; document as
   INI-only levers or add rows.
10. **`tools/ini_map.py` output never committed** — the machine key→code map exists as a tool but
    no `docs/ini_map.md`; would close gap #3 mechanically.
11. **Forward+ / motion_fx / zstate / interior_shadows / depthPrepass / texdb**: implemented,
    leak-audited, but no root design doc (0-6 root-doc mentions). *Home:* one `docs/*.md` each or
    a combined `docs/Render Shields & Prepasses.md`.
12. **AGENTS.md §Key Source Files lists 8 of 281 files** and §Hooks 4 of 107 addresses.
    *Fix:* expand to the §1 table (subsystem → file set) and point at this map.

### R3 — hygiene

13. `deep-audit-master-plan.md` DA10 is a **stale skeleton** ("pending DA1…DA9") though DA1-DA9
    all exist — merge or mark superseded.
14. `.serena/memories/project-status.md` marked STALE in its own first line (2026-10-01).
15. `docs/reports/` has 643 files with 2026-12-26 dedupe index (`docs-dedupe-index.md`) — new
    reports since then (incl. this one) are not indexed.
16. 3 src headers never mentioned in any md: `pipeline_transform.h`, `shader_variants.h`,
    `skinNodeHook.h` (their .cpp siblings are covered — header contracts undocumented).
17. `IDR_GRASSPS`/`IDR_NEOVEHICLEONEVS` loaded via raw `FindResource` instead of `ownPS/ownVS`
    — loader-idiom inconsistency documented nowhere (surprise factor for future edits).

---

## §8 Recommended documentation fixes (concrete)

1. **Create `docs/reports/hook-inventory.md`** — full §2 tables (107 addresses, grouped by
   subsystem, documented/undocumented column, conflict notes for SilentPatch-shared sites
   0x74872D/0x44E82E/0x44ECEE). Then trim AGENTS.md §Hooks to: 4 key hooks + link.
2. **Create `docs/reports/receipt-catalog.md`** — all 379 tags in grouped tables
   (`[Bld*]`, `[Ped*]`, `[Veh*]`, `[PostFX*]`, `[Race]`, guards, config) with columns:
   tag · first-emitter file:line · meaning · healthy signature · frequency. Seed from
   `receipt-health.md` + `angel-receipt-coverage-verify.md`. Make `receipt-health.md` a pointer to it.
3. **Regenerate `docs/INI Configuration.md` key tables from `python tools/ini_map.py --md`** —
   closes the 186-key gap and the 13 stale rows in one pass; add `## [Race] / [World] / [General]`
   sections (12+4+1 keys, consumers `main_config.cpp:2647-2660`).
4. **Edit AGENTS.md**: §Key Source Files → subsystem table (§1 of this map, ~15 rows);
   §Gotchas += dead `IDR_*` list, `modeManager` stub, `FindResource` vs `ownPS` idiom,
   `File Inventory.md` stale warning.
5. **Create `docs/INDEX.md`** — 1-page router: build→AGENTS/Build System, shaders→Shader
   Architecture + deep-audit-shaders, INI→INI Configuration + ini-key-audit, hooks→(new)
   hook-inventory, receipts→(new) receipt-catalog, deep audits DA1-DA9, race R01-R28, world W01-W13.
6. **Regenerate or retire `docs/File Inventory.md`** (counts are 4× stale) — replace body with
   pointer to this report's §1/§5.
7. **Consolidate DA10**: rewrite `deep-audit-master-plan.md` as an index over DA1-DA9 with their
   issue tables, or delete.
8. **Root design docs** (one each, ~60 lines): forward+, motion_fx+sprite shields, zstate/state
   contract, interior shadows, texdb, gta5_mode stub status — each can be distilled from the
   existing leak-audit/deep-audit report rather than written fresh.
9. **14 no-row INI keys**: add an "INI-only (no menu row)" subsection to `INI Configuration.md`
   so users know they exist; open a menu-row backlog item for `grassInstancing`/`legacyFaithful`/
   `reflectionMode`/`tagsBuildingPipe`.

---

Footer: `Fix type: source map + documentation coverage audit | Duration: ~30 min | Files: docs/reports/source-coverage-map.md`
