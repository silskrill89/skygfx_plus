# Receipt Catalog - receipt tags grouped by subsystem (`[Tag]` log receipts)

Date: 2026-12-31 - Lane: documentation sweep (source-coverage-map §8.2) - Read-only on code.

**Scope:** every unique `[Tag]` string literal on a log-style line (`dbglog*`,
`*_Log(`, `*Receiptf(`, `*Logf(`, `printf` - same family the source-coverage-map §3
grep targeted; its headline: 379; this scan: **400** - delta is scan-window drift
as lanes add receipts, plus race `*_Log` wrappers that plain `dbglog` greps miss).
Tags emitted through non-log helpers are listed in §Other.

**Meaning legend** - `K` = meaning documented elsewhere (citation in cell) -
`I` = **inferred** from tag name + call site, unverified - `?` = UNKNOWN (call site shown).
Do not treat `I` rows as verified behaviour; they are a triage starting point.

**Seeds:** `.serena/memories/receipt-health.md` (10 tags with healthy/broken signatures),
`docs/reports/angel-receipt-coverage-verify.md` (44 rows), `shadow-receipts-runbook.md`,
`blockgrid-receipts.md`, `final-receipt-reconciliation.md`, source-coverage-map §3.

**Coverage:** 63 K - 302 I - 35 UNKNOWN of 400 tags (meaning-level docs existed for ~55 before this file).

## Race (2)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[Race]` | 87 | `src/race/race_ai.cpp:78` | race config/session receipts (race-R* reports) | K |
| `[RaceWorldCfg]` | 1 | `src/core/main_config.cpp:684` | race world-config receipt | K |

## Config & menus (23)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[Menu]` | 65 | `src/core/debugmenu_ui.cpp:469` | ImGui debug menu receipts | I |
| `[NativeMenu]` | 57 | `src/core/menu_native.cpp:277` | native SA-style menu receipts | I |
| `[UISkin]` | 25 | `src/core/main_config.cpp:231` | UI skin receipts | I |
| `[ovl]` | 16 | `src/core/debugmenu_ui.cpp:538` | debug overlay receipts | I |
| `[Config]` | 13 | `src/core/main_config.cpp:526` | INI load receipts | K |
| `[IVMigrate]` | 9 | `src/core/main_config.cpp:2127` | IV preset migration receipts | K |
| `[SunShadow]` | 8 | `src/core/main_config.cpp:742` | UNKNOWN (call site: `src/core/main_config.cpp:742`) | ? |
| `[LegacyFaithful]` | 8 | `src/core/main_config.cpp:2610` | legacyFaithful mode receipts | K |
| `[ImGuiMenu]` | 7 | `src/core/debugmenu_ui.cpp:970` | ImGui menu lifecycle receipts | I |
| `[Preset]` | 5 | `src/core/main_config.cpp:1545` | preset apply receipts | K |
| `[IniWatch]` | 5 | `src/core/main_config.cpp:3413` | INI hot-reload watch receipts | K |
| `[IvVignette]` | 3 | `src/core/main_config.cpp:1103` | IV vignette config receipt | I |
| `[CfgSave]` | 3 | `src/core/menu_settings.cpp:2259` | config save receipt | K |
| `[IVGrade]` | 2 | `src/core/main_config.cpp:725` | GTA IV grade receipts | K |
| `[IniOverride]` | 2 | `src/core/main_config.cpp:1023` | INI override receipt | K |
| `[PresetOwn]` | 2 | `src/core/main_config.cpp:1574` | preset-owned key ignored on legacy INI | K |
| `[Detile]` | 1 | `src/core/main_config.cpp:703` | detile config receipt | K |
| `[IVDeadKey]` | 1 | `src/core/main_config.cpp:1123` | read of a documented-dead IV key (ini-key-audit §A) | K |
| `[PresetOverride]` | 1 | `src/core/main_config.cpp:1580` | explicit key overrides preset (bounded receipt) | K |
| `[AA]` | 1 | `src/core/main_config.cpp:2772` | UNKNOWN (call site: `src/core/main_config.cpp:2772`) | ? |
| `[ShadowBias]` | 1 | `src/core/main_config.cpp:2826` | shadow bias config receipt | I |
| `[Shadows]` | 1 | `src/core/main_config.cpp:4101` | shadows config receipt | I |
| `[WaterPreset]` | 1 | `src/core/menu_presets.cpp:837` | water preset receipt | I |

## Core (hooks/guards/scene/weather) (49)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[water]` | 23 | `src/core/main_scene.cpp:1618` | water flatroute receipts; healthy = one-shot install, broken = per-frame repeats (receipt-health.md) | K |
| `[G1Guard]` | 12 | `src/core/main_guards.cpp:16` | window/media NULL guard receipts (main_guards) | K |
| `[FBWP]` | 10 | `src/core/main_scene.cpp:1006` | front-buffer write-path receipts | I |
| `[Profiler]` | 8 | `src/core/diagnostics.cpp:1988` | profiler receipts | K |
| `[Tag]` | 8 | `src/core/main_misc.cpp:15` | tag render receipts | I |
| `[CutsceneLight]` | 7 | `src/core/main_lights.cpp:575` | cutscene light hook receipts | K |
| `[RENDER]` | 7 | `src/core/main_scene.cpp:59` | scene render receipts | I |
| `[IntSun]` | 7 | `src/core/main_scene.cpp:437` | interior sun receipts (main_scene/interior_shadows) | K |
| `[LoadTime]` | 6 | `src/core/main.cpp:452` | init timing receipts | K |
| `[World]` | 6 | `src/core/main_hooks.cpp:21` | world pack config receipts | K |
| `[wx_skip]` | 6 | `src/core/weather.cpp:250` | weather skip receipts | I |
| `[Roadsign]` | 5 | `src/core/main_misc.cpp:155` | road sign receipts | I |
| `[FxAlpha]` | 5 | `src/core/main_scene.cpp:313` | effects-phase alpha receipts | I |
| `[hooksite]` | 4 | `src/core/main.cpp:750` | hook install/skip decisions | K |
| `[MoonMask]` | 4 | `src/core/main_misc.cpp:222` | moon mask receipts | I |
| `[PedCutLight]` | 4 | `src/core/main_ped.cpp:186` | ped cutscene light receipts | I |
| `[SpriteQuad]` | 3 | `src/core/main_lights.cpp:280` | sprite quad receipts | K |
| `[CloudShield]` | 3 | `src/core/main_scene.cpp:1118` | UNKNOWN (call site: `src/core/main_scene.cpp:1118`) | ? |
| `[Overcast]` | 3 | `src/core/weather.cpp:230` | weather overcast receipt | I |
| `[wx_dir]` | 3 | `src/core/weather.cpp:461` | weather direction receipts | I |
| `[LogVol]` | 2 | `src/core/diagnostics.cpp:250` | log volume | K |
| `[Grass]` | 2 | `src/core/main_grass.cpp:190` | grass manager receipts | I |
| `[HaloMult]` | 2 | `src/core/main_lights.cpp:426` | corona halo multiplier receipt | I |
| `[PedAmbPin]` | 2 | `src/core/main_ped.cpp:251` | ped ambient pin receipt | I |
| `[PedOwner]` | 2 | `src/core/main_ped.cpp:534` | ped owner receipt | I |
| `[PED]` | 2 | `src/core/main_ped.cpp:559` | ped module receipt | I |
| `[PROBE]` | 1 | `src/core/crashhandler.cpp:453` | UNKNOWN (call site: `src/core/crashhandler.cpp:453`) | ? |
| `[SESSION]` | 1 | `src/core/diagnostics.cpp:1648` | diagnostics session | K |
| `[EDED]` | 1 | `src/core/main_hooks.cpp:161` | legacy tag in main_hooks | I |
| `[nop]` | 1 | `src/core/main_hooks.cpp:504` | NOP patch receipt | I |
| `[fixPcCarLight]` | 1 | `src/core/main_hooks.cpp:572` | PC car light mute patch receipt | I |
| `[privateHooks]` | 1 | `src/core/main_hooks.cpp:627` | privateHooks patch receipts | I |
| `[Lights]` | 1 | `src/core/main_lights.cpp:36` | cutscene-light module receipt | I |
| `[SunGlare]` | 1 | `src/core/main_lights.cpp:75` | sun glare receipt | I |
| `[PtLightWhite]` | 1 | `src/core/main_lights.cpp:180` | white point-light receipt | I |
| `[PtLightCol]` | 1 | `src/core/main_lights.cpp:433` | point-light colour receipt; healthy = non-black within radius 6.0 (receipt-health.md PtLightColor) | K |
| `[PtLight]` | 1 | `src/core/main_lights.cpp:448` | point light draw receipts | I |
| `[CutsceneLightSum]` | 1 | `src/core/main_lights.cpp:617` | UNKNOWN (call site: `src/core/main_lights.cpp:617`) | ? |
| `[CutsceneHook]` | 1 | `src/core/main_ped.cpp:385` | cutscene ped hook receipt | I |
| `[CutsceneObj]` | 1 | `src/core/main_ped.cpp:449` | cutscene object receipt | I |
| `[PedDraw]` | 1 | `src/core/main_ped.cpp:679` | ped draw receipt | I |
| `[probe]` | 1 | `src/core/main_ped.cpp:715` | UNKNOWN (call site: `src/core/main_ped.cpp:715`) | ? |
| `[DefCB]` | 1 | `src/core/main_ped.cpp:727` | default callback receipt | I |
| `[Ped]` | 1 | `src/core/main_ped.cpp:764` | ped module receipt | I |
| `[PedLight]` | 1 | `src/core/main_ped.cpp:776` | ped light receipt | I |
| `[SAMP]` | 1 | `src/core/main_scene.cpp:23` | SA-MP detection receipt | I |
| `[FxAlphaGate]` | 1 | `src/core/main_scene.cpp:726` | effects-phase alpha gate receipt | I |
| `[WxHour]` | 1 | `src/core/weather.cpp:87` | weather hour receipt | I |
| `[wx_amb]` | 1 | `src/core/weather.cpp:334` | weather ambient receipt | I |

## Ped / entities (18)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[PostFX]` | 117 | `src/entities/chars_render.cpp:142` | postfx pass gating/state receipts (117 occurrences; source-coverage-map §3) | K |
| `[GUARD]` | 28 | `src/entities/chars_render.cpp:85` | null-frame / address-space guard receipts | K |
| `[PedContract]` | 6 | `src/entities/chars_render.cpp:1209` | ped span contract receipts (clump sites) | I |
| `[PedOwnerOrder]` | 5 | `src/entities/chars_contract.cpp:637` | ped owner order receipts | I |
| `[PedWhite]` | 3 | `src/entities/chars_texture.cpp:85` | ped white texture receipt | I |
| `[PedAmb]` | 2 | `src/entities/chars_ambient.cpp:794` | ped ambient receipt | I |
| `[PedTex]` | 2 | `src/entities/chars_texture.cpp:315` | ped texture receipt | I |
| `[PedAmbient]` | 1 | `src/entities/chars_ambient.cpp:299` | ped ambient receipt (2nd path) | I |
| `[PedAmbientSum]` | 1 | `src/entities/chars_ambient.cpp:310` | ped ambient sum | I |
| `[PedDirectSum]` | 1 | `src/entities/chars_ambient.cpp:457` | ped direct light sum | I |
| `[PedDirect]` | 1 | `src/entities/chars_ambient.cpp:465` | ped direct light receipt | I |
| `[PedFillPerf]` | 1 | `src/entities/chars_ambient.cpp:584` | ped fill/perf receipt | I |
| `[PedAlphaTest]` | 1 | `src/entities/chars_contract.cpp:387` | ped alpha-test contract receipt | I |
| `[SSSZ]` | 1 | `src/entities/chars_render.cpp:571` | SSAO/SSS depth receipt | I |
| `[PedShader]` | 1 | `src/entities/chars_render.cpp:1017` | ped shader receipt | I |
| `[PedStage0]` | 1 | `src/entities/chars_texture.cpp:161` | ped stage-0 texture receipt | I |
| `[PedMultiMat]` | 1 | `src/entities/chars_texture.cpp:297` | ped multi-material receipt | I |
| `[PedTexFix]` | 1 | `src/entities/chars_texture.cpp:490` | ped texture fix receipt | I |

## Extras / texdb (6)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[LensPolicy]` | 2 | `src/extras/veh_shaders.cpp:195` | vehicle lens policy receipt | I |
| `[TexdbDetail]` | 1 | `src/extras/texdb_detail.cpp:258` | texdb detail receipt | I |
| `[TexLookup]` | 1 | `src/extras/texdb_lookup.cpp:125` | texture lookup receipt | I |
| `[MatRec]` | 1 | `src/extras/texdb_parse.cpp:319` | material record receipt | I |
| `[TexdbTime]` | 1 | `src/extras/texdb_parse.cpp:575` | texdb timing receipt | I |
| `[PaintMark]` | 1 | `src/extras/veh_shaders.cpp:360` | paint mark receipt | I |

## RW layer (2)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[hook]` | 8 | `src/rw/MemoryMgr.h:120` | MemoryMgr hook verify receipts | I |
| `[patch]` | 2 | `src/rw/MemoryMgr.h:196` | MemoryMgr patch receipts | I |

## Render - PostFX (49)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[PipeChain]` | 34 | `src/render/postfx_pipechain.cpp:90` | 4-pass pipe-chain ping-pong + classify receipts (postfx_pipechain) | K |
| `[SMAA]` | 28 | `src/render/postfx_finaleffects.cpp:60` | SMAA pass receipts (angel-receipt-coverage-verify) | K |
| `[FX]` | 25 | `src/render/postfx_colourfilter_modern.cpp:1356` | colour-filter FX dispatch receipts | I |
| `[RasterInit]` | 19 | `src/render/postfx_smaa_init.cpp:28` | deferred raster init receipts (no dedicated doc before this catalog) | K |
| `[Dump]` | 16 | `src/render/postfx_frontbuffer.cpp:284` | diagnostic dump receipts | K |
| `[Tonemap]` | 15 | `src/render/postfx_colourfilter_modern.cpp:356` | tonemap receipts | K |
| `[SMAA-DIAG]` | 15 | `src/render/postfx_smaa_pass.cpp:183` | SMAA diagnostics receipts | K |
| `[FxPass]` | 11 | `src/render/postfx_fx_passes.cpp:84` | postfx fx pass receipts | I |
| `[Radiosity_VCS]` | 9 | `src/render/postfx_radiosity_vcs.cpp:173` | VCS radiosity receipts | K |
| `[RESET]` | 8 | `src/render/postfx_reset.cpp:147` | device reset receipts | I |
| `[SSAO]` | 7 | `src/render/postfx_ssao.cpp:226` | SSAO pass receipts | I |
| `[PostFxLife]` | 5 | `src/render/postfx_guard.cpp:470` | postfx lifetime/teardown receipts | I |
| `[CutsceneGate]` | 5 | `src/render/postfx_state.cpp:173` | cutscene postfx gate receipts | K |
| `[MBOut]` | 5 | `src/render/postfx_temporal.cpp:1036` | motion-blur output dump | K |
| `[Blur_VCS]` | 4 | `src/render/postfx_radiosity_vcs.cpp:464` | VCS radiosity blur receipt | I |
| `[GodRaysOut]` | 3 | `src/render/postfx_atmos.cpp:461` | god rays output receipt | I |
| `[GtaPrefs]` | 3 | `src/render/postfx_colourfilter_modern.cpp:236` | UNKNOWN (call site: `src/render/postfx_colourfilter_modern.cpp:236`) | ? |
| `[PF]` | 3 | `src/render/postfx_colourfilter_switch.cpp:345` | postfx colour-filter switch receipt | I |
| `[SunGate]` | 3 | `src/render/postfx_fx_helpers.cpp:154` | sun gate receipt | I |
| `[LumAudit]` | 3 | `src/render/postfx_luminance.cpp:241` | luminance audit | K |
| `[RadOut]` | 3 | `src/render/postfx_radiosity.cpp:364` | radiosity output receipt | I |
| `[RadComp]` | 3 | `src/render/postfx_radiosity.cpp:441` | radiosity composite receipt | I |
| `[ResetChurn]` | 3 | `src/render/postfx_reset.cpp:140` | device reset churn receipts | I |
| `[HeightFog]` | 2 | `src/render/postfx_atmos.cpp:67` | height fog receipt | I |
| `[EyeAdapt]` | 2 | `src/render/postfx_colourfilter_modern.cpp:773` | eye-adaptation receipt | I |
| `[FilterDispatch]` | 2 | `src/render/postfx_colourfilter_switch.cpp:472` | colour filter dispatch receipt | I |
| `[UFBOut]` | 2 | `src/render/postfx_frontbuffer.cpp:89` | unlit front-buffer output dump | I |
| `[BloomInfo]` | 2 | `src/render/postfx_fx_post.cpp:134` | bloom info dump | K |
| `[AddrSpace]` | 2 | `src/render/postfx_guard.cpp:113` | address-space guard receipts (postfx_guard) | I |
| `[RadPost]` | 2 | `src/render/postfx_radiosity.cpp:119` | radiosity post pass receipt | I |
| `[Probe]` | 2 | `src/render/postfx_receipts.cpp:251` | postfx/ped probe receipt | I |
| `[Receipt]` | 2 | `src/render/postfx_receipts.cpp:353` | receipt plumbing | I |
| `[WfStage]` | 2 | `src/render/postfx_wfreceipt.cpp:209` | white-frame stage receipt | I |
| `[Contrast]` | 1 | `src/render/postfx_colourfilter_modern.cpp:1197` | contrast/tonemap receipt | I |
| `[Tonemap-L1]` | 1 | `src/render/postfx_colourfilter_modern.cpp:1236` | UNKNOWN (call site: `src/render/postfx_colourfilter_modern.cpp:1236`) | ? |
| `[DepthAlias]` | 1 | `src/render/postfx_depth.cpp:128` | depth alias receipt | I |
| `[GridProbe]` | 1 | `src/render/postfx_ibl.cpp:276` | IBL grid probe receipt | I |
| `[IBLMie]` | 1 | `src/render/postfx_ibl.cpp:436` | IBL Mie scattering receipt | I |
| `[IVGradeMask]` | 1 | `src/render/postfx_ivgrade_draw.cpp:137` | IV grade mask receipt | I |
| `[FxState]` | 1 | `src/render/postfx_newfx.cpp:257` | fx state receipt | I |
| `[FxDepth]` | 1 | `src/render/postfx_newfx.cpp:380` | fx depth receipt | I |
| `[RadAOC]` | 1 | `src/render/postfx_radiosity.cpp:351` | radiosity AO composite receipt | I |
| `[Radiosity]` | 1 | `src/render/postfx_radiosity_body.cpp:103` | radiosity body receipt | I |
| `[PostFX-REPORT]` | 1 | `src/render/postfx_receipts.cpp:411` | postfx periodic report dump | I |
| `[ImGuiReset]` | 1 | `src/render/postfx_reset.cpp:311` | ImGui device-reset receipt | I |
| `[SMAAHist]` | 1 | `src/render/postfx_temporal.cpp:302` | SMAA history receipt | I |
| `[POSTFX]` | 1 | `src/render/postfx_temporal.cpp:841` | postfx temporal receipt (PostFX variant) | I |
| `[WfStageFirst]` | 1 | `src/render/postfx_wfreceipt.cpp:266` | first white-frame stage receipt | I |
| `[WhiteFrame]` | 1 | `src/render/postfx_wfreceipt.cpp:298` | white-frame diagnostic | K |

## Render - shadows & state (31)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[ShadowContract]` | 30 | `src/render/shadowContract.cpp:434` | StateTxn span around the game shadow pass (shadow-contract-review.md) | K |
| `[LegacySync]` | 13 | `src/render/shadowContract.cpp:2225` | UNKNOWN (call site: `src/render/shadowContract.cpp:2225`) | ? |
| `[Shadow]` | 6 | `src/render/shadows.cpp:406` | UNKNOWN (call site: `src/render/shadows.cpp:406`) | ? |
| `[ShadowFix]` | 6 | `src/render/shadows.cpp:1273` | legacy shadow fix receipts (13 decal sites + bias) | I |
| `[StateTxn]` | 6 | `src/render/state_txn.cpp:64` | render-state transaction receipts | K |
| `[AF]` | 5 | `src/render/pipeline_state.cpp:2070` | UNKNOWN (call site: `src/render/pipeline_state.cpp:2070`) | ? |
| `[InteriorShadows]` | 4 | `src/render/interior_shadows.cpp:580` | interior shadow receipts | I |
| `[StateCoh]` | 4 | `src/render/pipeline_state.cpp:221` | state coherence receipts | I |
| `[ShadowState]` | 3 | `src/render/bld_shadow.cpp:118` | building shadow state receipt | I |
| `[InteriorSun]` | 3 | `src/render/interior_shadows.cpp:251` | interior sun receipt | I |
| `[PipeRW]` | 3 | `src/render/pipeline_state.cpp:160` | RW state wrapper receipt | I |
| `[StateSync]` | 3 | `src/render/state_sync.cpp:56` | render-state sync receipts | K |
| `[StateBlock]` | 2 | `src/render/pipeline_state.cpp:300` | render-state block receipts | K |
| `[PipeState]` | 2 | `src/render/pipeline_state.cpp:638` | pipeline state receipt | I |
| `[ShadowDark]` | 2 | `src/render/shadowContract.cpp:955` | UNKNOWN (call site: `src/render/shadowContract.cpp:955`) | ? |
| `[state_override]` | 2 | `src/render/state_profiles.cpp:324` | state profile override receipt | I |
| `[StateContract]` | 2 | `src/render/state_txn.cpp:86` | state contract receipts | I |
| `[BldShadow]` | 1 | `src/render/bld_shadow.cpp:201` | building shadow receipt | I |
| `[SunBasis]` | 1 | `src/render/interior_shadows.cpp:516` | sun basis vector receipt | I |
| `[StateBlockDesired]` | 1 | `src/render/pipeline_state.cpp:403` | desired render-state block receipt | I |
| `[PipeAlpha]` | 1 | `src/render/pipeline_state.cpp:1501` | pipeline alpha latch receipt | I |
| `[Cull]` | 1 | `src/render/pipeline_state.cpp:1829` | cull state receipt | I |
| `[SV-SUM]` | 1 | `src/render/shadowContract.cpp:937` | UNKNOWN (call site: `src/render/shadowContract.cpp:937`) | ? |
| `[SV-IN]` | 1 | `src/render/shadowContract.cpp:1110` | UNKNOWN (call site: `src/render/shadowContract.cpp:1110`) | ? |
| `[SV-PROF]` | 1 | `src/render/shadowContract.cpp:1123` | UNKNOWN (call site: `src/render/shadowContract.cpp:1123`) | ? |
| `[SV-OUT]` | 1 | `src/render/shadowContract.cpp:1133` | UNKNOWN (call site: `src/render/shadowContract.cpp:1133`) | ? |
| `[DecalOpacity]` | 1 | `src/render/shadowContract.cpp:1211` | UNKNOWN (call site: `src/render/shadowContract.cpp:1211`) | ? |
| `[SV-CMP]` | 1 | `src/render/shadowContract.cpp:1315` | UNKNOWN (call site: `src/render/shadowContract.cpp:1315`) | ? |
| `[HookChain]` | 1 | `src/render/shadowContract.cpp:3349` | UNKNOWN (call site: `src/render/shadowContract.cpp:3349`) | ? |
| `[ShadowM2]` | 1 | `src/render/shadows.cpp:1401` | UNKNOWN (call site: `src/render/shadows.cpp:1401`) | ? |
| `[state_owned]` | 1 | `src/render/state_profiles.cpp:238` | state ownership receipt | I |

## Render - sprites & coronas (49)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[FlushShield]` | 8 | `src/render/spriteFlushShield.cpp:206` | sprite flush shield receipts | K |
| `[CoronaExit]` | 6 | `src/render/coronaShield.cpp:166` | corona render exit receipt | I |
| `[coronaShield]` | 4 | `src/render/coronaShield.cpp:1331` | UNKNOWN (call site: `src/render/coronaShield.cpp:1331`) | ? |
| `[CoronaDepth]` | 4 | `src/render/corona_draw.cpp:29` | corona depth accounting | I |
| `[SpriteWin]` | 4 | `src/render/spriteWindow.cpp:46` | sprite window receipts | I |
| `[flushshield_install]` | 3 | `src/render/spriteFlushShield.cpp:1967` | flush shield hook install receipt | I |
| `[SfStage0]` | 3 | `src/render/spriteflush_consensus.cpp:377` | sprite flush stage-0 receipt | I |
| `[PtLightWin]` | 2 | `src/render/coronaShield.cpp:490` | point-light producer window receipt | I |
| `[HaloDraw]` | 2 | `src/render/coronaShield.cpp:666` | halo draw receipt | I |
| `[corona_entry_install]` | 2 | `src/render/coronaShield.cpp:1363` | corona entry hook install receipt | I |
| `[CoronaDraw]` | 2 | `src/render/corona_draw.cpp:255` | corona draw receipt | I |
| `[SpriteDepthFix]` | 2 | `src/render/corona_state.cpp:245` | sprite depth fix receipt | I |
| `[CoronaDepthExit]` | 2 | `src/render/corona_window.cpp:167` | corona depth exit receipt | I |
| `[CoronaZ]` | 2 | `src/render/corona_window.cpp:660` | corona z-state receipt | I |
| `[SfFlushAdd]` | 2 | `src/render/spriteFlushShield.cpp:879` | flush add receipt | I |
| `[FlushDraw]` | 2 | `src/render/spriteFlushShield.cpp:1567` | sprite flush draw receipt | I |
| `[PtLightDiag]` | 1 | `src/render/coronaShield.cpp:333` | point light diagnostics | I |
| `[PtLightBody]` | 1 | `src/render/coronaShield.cpp:472` | point light body receipt | I |
| `[HaloCap]` | 1 | `src/render/coronaShield.cpp:781` | halo capture receipt | I |
| `[CoronaWhite]` | 1 | `src/render/coronaShield.cpp:863` | white corona receipt | I |
| `[ConePremul]` | 1 | `src/render/coronaShield.cpp:1059` | cone premultiplied alpha receipt | I |
| `[CoronaFlush]` | 1 | `src/render/coronaShield.cpp:1269` | corona flush receipt | I |
| `[pointlights_install]` | 1 | `src/render/coronaShield.cpp:1402` | point-light hook install receipt | I |
| `[sprite_install]` | 1 | `src/render/coronaShield.cpp:1428` | sprite wrapper hook install receipt | I |
| `[cone_install]` | 1 | `src/render/coronaShield.cpp:1449` | corona cone hook install receipt | I |
| `[coronaflush_install]` | 1 | `src/render/coronaShield.cpp:1508` | corona flush-tail hook install receipt | I |
| `[CoronaStage0]` | 1 | `src/render/corona_draw.cpp:157` | corona stage-0 texture receipt | I |
| `[CoronaDrawPost]` | 1 | `src/render/corona_draw.cpp:228` | corona draw post receipt | I |
| `[PoolDepth]` | 1 | `src/render/corona_draw.cpp:417` | corona pool depth receipt | I |
| `[CoronaSrc]` | 1 | `src/render/corona_draw.cpp:696` | corona source state receipt | I |
| `[ConeCol]` | 1 | `src/render/corona_draw.cpp:751` | corona cone colour receipt | I |
| `[ConeReceipt]` | 1 | `src/render/corona_draw.cpp:875` | cone draw receipt | I |
| `[ZTimeline]` | 1 | `src/render/corona_state.cpp:82` | corona z timeline receipt | I |
| `[CoronaCam]` | 1 | `src/render/corona_window.cpp:378` | corona camera receipt | I |
| `[CoronaShield]` | 1 | `src/render/corona_window.cpp:646` | corona shield install/state | I |
| `[CoronaBlend]` | 1 | `src/render/corona_window.cpp:684` | corona blend shield receipt | I |
| `[SfFlushAddSum]` | 1 | `src/render/spriteFlushShield.cpp:842` | flush add sum | I |
| `[SfFlushAddSample]` | 1 | `src/render/spriteFlushShield.cpp:1014` | flush add sample receipt | I |
| `[SfFlushCorona]` | 1 | `src/render/spriteFlushShield.cpp:1103` | corona flush receipt | I |
| `[SfFlushFail]` | 1 | `src/render/spriteFlushShield.cpp:1164` | flush failure receipt | I |
| `[FlushDraw3L]` | 1 | `src/render/spriteFlushShield.cpp:1585` | sprite flush 3-layer draw receipt | I |
| `[Flush701FE9]` | 1 | `src/render/spriteFlushShield.cpp:1857` | 0x701FE9 screen-space flush receipt | I |
| `[SfCamera]` | 1 | `src/render/spriteflush_camera.cpp:109` | sprite flush camera receipt | I |
| `[FlushCam]` | 1 | `src/render/spriteflush_camera.cpp:116` | flush camera receipt | I |
| `[FlushZ]` | 1 | `src/render/spriteflush_camera.cpp:166` | flush z-state receipt | I |
| `[SfConsensusSum]` | 1 | `src/render/spriteflush_consensus.cpp:535` | sprite flush consensus sum | I |
| `[SfConsensus]` | 1 | `src/render/spriteflush_consensus.cpp:584` | sprite flush consensus receipt | I |
| `[FlushShieldReapply]` | 1 | `src/render/spriteflush_consensus.cpp:672` | flush shield reapply receipt | I |
| `[SfDepthHeal]` | 1 | `src/render/spriteflush_state.cpp:566` | sprite flush depth heal receipt | I |

## Render - buildings (42)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[BUILDING]` | 11 | `src/render/buildingPipe.cpp:639` | building pipe callback receipts | K |
| `[IVFallback]` | 6 | `src/render/buildingPipe.cpp:2482` | IV fallback path receipts | I |
| `[BldPrelight]` | 3 | `src/render/buildingPipe.cpp:800` | building prelight handling receipt | I |
| `[BldDraw]` | 3 | `src/render/buildingPipe.cpp:2350` | building draw receipt | I |
| `[BldIblSamp]` | 2 | `src/render/bld_material.cpp:223` | building IBL sample receipt | I |
| `[BldStage0]` | 2 | `src/render/bld_receipts.cpp:90` | building stage-0 texture receipt | I |
| `[BldPS]` | 2 | `src/render/bld_receipts.cpp:704` | building pixel-shader bind receipt | I |
| `[BldBlack]` | 2 | `src/render/bld_receipts.cpp:1322` | building black-material receipt | I |
| `[BldPbrTex]` | 2 | `src/render/bld_receipts.cpp:1860` | building PBR texture receipt | I |
| `[BldSplat]` | 2 | `src/render/bld_receipts.cpp:1925` | building terrain splat receipt | I |
| `[TexDbMiss]` | 2 | `src/render/buildingPipe.cpp:451` | texdb miss receipts | I |
| `[PBRConst]` | 2 | `src/render/buildingPipe.cpp:3544` | PBR constant upload receipt | I |
| `[BldBisect]` | 2 | `src/render/buildingPipe.cpp:3631` | building black-mass bisect probe | I |
| `[DepthBatch]` | 2 | `src/render/buildingPipe.cpp:4504` | building depth batch receipt | I |
| `[BldMatSamp]` | 1 | `src/render/bld_material.cpp:298` | building material sample receipt | I |
| `[BldTexKey]` | 1 | `src/render/bld_material.cpp:520` | building texture key receipt | I |
| `[BldMat]` | 1 | `src/render/bld_material.cpp:753` | building material selection receipt | I |
| `[TACstat]` | 1 | `src/render/bld_material.cpp:872` | TAC stats receipt | I |
| `[BldDedup]` | 1 | `src/render/bld_receipts.cpp:48` | building texture dedup receipt | I |
| `[Tree]` | 1 | `src/render/bld_receipts.cpp:260` | tree receipt in bld_receipts | I |
| `[BldEntity]` | 1 | `src/render/bld_receipts.cpp:349` | building per-entity receipt | I |
| `[BldBlackSum]` | 1 | `src/render/bld_receipts.cpp:1132` | building black-pixel sum diagnostic | I |
| `[BldTex]` | 1 | `src/render/bld_receipts.cpp:1243` | building texture bind receipt | I |
| `[BldPbrTexRoll]` | 1 | `src/render/bld_receipts.cpp:1559` | UNKNOWN (call site: `src/render/bld_receipts.cpp:1559`) | ? |
| `[BldSplatRoll]` | 1 | `src/render/bld_receipts.cpp:1594` | UNKNOWN (call site: `src/render/bld_receipts.cpp:1594`) | ? |
| `[BldTACRoll]` | 1 | `src/render/bld_receipts.cpp:1629` | UNKNOWN (call site: `src/render/bld_receipts.cpp:1629`) | ? |
| `[BldPbrTexOvf]` | 1 | `src/render/bld_receipts.cpp:1838` | UNKNOWN (call site: `src/render/bld_receipts.cpp:1838`) | ? |
| `[BldTAC]` | 1 | `src/render/bld_receipts.cpp:1948` | building texture-alpha-class receipt | I |
| `[BldSplatOvf]` | 1 | `src/render/bld_variants.cpp:178` | building splat overflow receipt | I |
| `[BldCaps]` | 1 | `src/render/bld_variants.cpp:527` | building caps variant receipt | I |
| `[BldVar]` | 1 | `src/render/bld_variants.cpp:551` | building variant receipt | I |
| `[BldVariant]` | 1 | `src/render/bld_variants.cpp:586` | building variant selection receipt | I |
| `[DrawSort]` | 1 | `src/render/buildingPipe.cpp:380` | building draw-sort receipt | I |
| `[BldNoPS]` | 1 | `src/render/buildingPipe.cpp:1122` | building no-pixel-shader path receipt | I |
| `[WallDepthSum]` | 1 | `src/render/buildingPipe.cpp:1320` | building wall depth sum | I |
| `[WallDepth]` | 1 | `src/render/buildingPipe.cpp:1455` | building wall depth receipt | I |
| `[DoorWall]` | 1 | `src/render/buildingPipe.cpp:1550` | door/wall material receipt | I |
| `[BldAlphaProbe]` | 1 | `src/render/buildingPipe.cpp:1874` | building alpha probe | I |
| `[BldAmbGuard]` | 1 | `src/render/buildingPipe.cpp:2274` | building ambient guard | I |
| `[IVBld]` | 1 | `src/render/buildingPipe.cpp:2527` | IV-mode building receipt | I |
| `[BldPbrProbe]` | 1 | `src/render/buildingPipe.cpp:3236` | building PBR probe | I |
| `[VBPool]` | 1 | `src/render/buildingPipe.cpp:5528` | vertex-buffer pool receipt | I |

## Render - vehicles (65)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[VEHICLE]` | 24 | `src/render/vehiclePipe.cpp:86` | vehicle render-callback receipts | K |
| `[VehiclePBR]` | 17 | `src/render/vehiclePipe.cpp:2616` | PBR c22/c23 upload receipts (pipeUploadPBR) | K |
| `[EnvTex]` | 14 | `src/render/neo_env.cpp:46` | neo env texture receipt | I |
| `[NeoDrops]` | 7 | `src/render/neoWaterdrops.cpp:174` | neo water-drop FX receipts | K |
| `[NeoCar]` | 6 | `src/render/neoCarpipe.cpp:53` | neo car pipe receipts | K |
| `[EXITGUARD]` | 5 | `src/render/vehicle_env.cpp:116` | exit-path null guards (vehicle_env) | K |
| `[VehIVfx]` | 4 | `src/render/vehiclePipe.cpp:403` | IV vehicle FX receipts | I |
| `[VehGlass2]` | 4 | `src/render/vehiclePipe.cpp:3454` | vehicle glass receipt (2nd path) | I |
| `[TACveh]` | 4 | `src/render/vehicle_state.cpp:136` | vehicle texture-alpha-class receipts | I |
| `[VehState]` | 3 | `src/render/vehicle_state.cpp:214` | vehicle state receipts | I |
| `[Neo]` | 2 | `src/render/neo.cpp:41` | neo pipe core receipts | K |
| `[WaterDrops]` | 2 | `src/render/neoWaterdrops.cpp:423` | water drop receipts | I |
| `[NeoEnv]` | 2 | `src/render/neo_env.cpp:335` | neo env receipts | K |
| `[NeoRender]` | 2 | `src/render/neo_render.cpp:55` | neo render receipts | K |
| `[NEO]` | 2 | `src/render/neo_render.cpp:265` | UNKNOWN (call site: `src/render/neo_render.cpp:265`) | ? |
| `[NeoState]` | 2 | `src/render/neo_state.cpp:129` | neo state receipts | K |
| `[CopTrim]` | 2 | `src/render/vehiclePipe.cpp:2346` | cop trim receipt | I |
| `[VehInterior]` | 2 | `src/render/vehiclePipe.cpp:4594` | vehicle interior receipt | I |
| `[PIPE]` | 2 | `src/render/vehicle_env.cpp:289` | UNKNOWN (call site: `src/render/vehicle_env.cpp:289`) | ? |
| `[VehEnv]` | 2 | `src/render/vehicle_env.cpp:372` | vehicle env receipt | I |
| `[Glass]` | 2 | `src/render/vehicle_glass.cpp:329` | vehicle glass receipt | I |
| `[TaxiGlass]` | 2 | `src/render/vehicle_glass.cpp:593` | taxi glass receipt | I |
| `[VehExit]` | 2 | `src/render/vehicle_state.cpp:415` | vehicle state exit receipt | I |
| `[WATERDROPS]` | 1 | `src/render/neoWaterdrops.cpp:1009` | water drop FX receipt | I |
| `[TACvehSum]` | 1 | `src/render/texalpha.cpp:92` | vehicle TAC sum | I |
| `[TacClass]` | 1 | `src/render/texalpha.cpp:148` | TAC class receipt | I |
| `[VehIVfault]` | 1 | `src/render/vehiclePipe.cpp:317` | IV vehicle fault receipt | I |
| `[VehIVpre]` | 1 | `src/render/vehiclePipe.cpp:332` | IV vehicle pre receipt | I |
| `[VehIVdraw]` | 1 | `src/render/vehiclePipe.cpp:361` | IV vehicle draw receipt | I |
| `[VehPrelight]` | 1 | `src/render/vehiclePipe.cpp:642` | vehicle prelight receipt | I |
| `[IVSurfRestoreSum]` | 1 | `src/render/vehiclePipe.cpp:728` | IV surface restore sum | I |
| `[IVSurfRestore]` | 1 | `src/render/vehiclePipe.cpp:732` | IV surface restore receipt | I |
| `[VehIVstate]` | 1 | `src/render/vehiclePipe.cpp:941` | IV vehicle state receipt | I |
| `[VehIV]` | 1 | `src/render/vehiclePipe.cpp:959` | IV vehicle receipt | I |
| `[VehIVpost]` | 1 | `src/render/vehiclePipe.cpp:1078` | IV vehicle post receipt | I |
| `[VehAmb]` | 1 | `src/render/vehiclePipe.cpp:1429` | vehicle ambient receipt | I |
| `[VehAmb2]` | 1 | `src/render/vehiclePipe.cpp:1446` | vehicle ambient (2nd path) receipt | I |
| `[WheelSpec]` | 1 | `src/render/vehiclePipe.cpp:2170` | wheel specular receipt | I |
| `[CopPaint]` | 1 | `src/render/vehiclePipe.cpp:2293` | cop paint receipt | I |
| `[VehBodyAlpha]` | 1 | `src/render/vehiclePipe.cpp:2438` | vehicle body alpha receipt | I |
| `[VehLights]` | 1 | `src/render/vehiclePipe.cpp:2703` | vehicle lights receipt | I |
| `[VehLight]` | 1 | `src/render/vehiclePipe.cpp:3087` | vehicle light receipt | I |
| `[LensFinal]` | 1 | `src/render/vehiclePipe.cpp:3114` | vehicle lens final receipt | I |
| `[VehGlass]` | 1 | `src/render/vehiclePipe.cpp:3126` | vehicle glass receipt | I |
| `[VehPBRConst]` | 1 | `src/render/vehiclePipe.cpp:3153` | vehicle PBR constants receipt | I |
| `[VehGlassRefl]` | 1 | `src/render/vehiclePipe.cpp:3300` | vehicle glass reflection receipt | I |
| `[VehBlack]` | 1 | `src/render/vehiclePipe.cpp:4184` | vehicle black-material receipt | I |
| `[VehRefl]` | 1 | `src/render/vehiclePipe.cpp:4395` | vehicle reflection receipt | I |
| `[VEH]` | 1 | `src/render/vehiclePipe.cpp:4847` | vehicle pipe receipt | I |
| `[EnvSamp]` | 1 | `src/render/vehiclePipe.cpp:4979` | env sample receipt | I |
| `[LightSprite]` | 1 | `src/render/vehicle_glass.cpp:94` | light sprite receipt | I |
| `[IblSamp]` | 1 | `src/render/vehicle_glass.cpp:165` | IBL sample receipt | I |
| `[TrimBlue]` | 1 | `src/render/vehicle_glass.cpp:370` | cop trim blue receipt | I |
| `[VehGlassRoute]` | 1 | `src/render/vehicle_glass.cpp:581` | vehicle glass routing receipt | I |
| `[VehParity]` | 1 | `src/render/vehicle_specular.cpp:82` | vehicle parity receipt | I |
| `[VehSpecRange]` | 1 | `src/render/vehicle_specular.cpp:123` | vehicle specular range receipt | I |
| `[VehSun]` | 1 | `src/render/vehicle_specular.cpp:250` | vehicle sun specular receipt | I |
| `[GarageSun]` | 1 | `src/render/vehicle_specular.cpp:440` | garage sun specular receipt | I |
| `[VehAmbient]` | 1 | `src/render/vehicle_specular.cpp:634` | vehicle ambient (specular module) receipt | I |
| `[VehAmbientSum]` | 1 | `src/render/vehicle_specular.cpp:674` | vehicle ambient sum | I |
| `[PaintSubst]` | 1 | `src/render/vehicle_specular.cpp:757` | paint substitution receipt | I |
| `[VehSamp]` | 1 | `src/render/vehicle_state.cpp:602` | vehicle sample receipt | I |
| `[VehPerf]` | 1 | `src/render/vehicle_state.cpp:692` | vehicle perf receipt | I |
| `[FrameTail]` | 1 | `src/render/vehicle_state.cpp:840` | vehicle frame tail receipt | I |
| `[VehPaint]` | 1 | `src/render/vehicle_state.cpp:1020` | vehicle paint receipt | I |

## Render - water/env/forward+ (21)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[EnvMap]` | 30 | `src/render/envmap.cpp:217` | env capture/probe lifecycle receipts | K |
| `[MirrorPass]` | 20 | `src/render/mirrorPass.cpp:296` | mirror composite install/state; healthy = `installed` at boot (receipt-health.md) | K |
| `[ForwardPlus]` | 18 | `src/render/forwardplus.cpp:300` | cluster light pipeline receipts | K |
| `[EnvSwap]` | 14 | `src/render/envmap.cpp:1012` | env texture swap receipts | I |
| `[EnvCube]` | 8 | `src/render/envmap.cpp:111` | env cubemap receipt | I |
| `[FpCollect]` | 5 | `src/render/fp_collect.cpp:79` | forward+ light collect receipts | I |
| `[FpUpload]` | 4 | `src/render/fp_upload.cpp:213` | forward+ upload receipts | I |
| `[EnvCap]` | 2 | `src/render/env_capture.cpp:109` | env capture receipt | I |
| `[SkyRT]` | 2 | `src/render/env_capture.cpp:289` | sky render-target receipt | I |
| `[EnvMips]` | 2 | `src/render/env_mips.cpp:107` | env mips receipt | I |
| `[FpCull]` | 2 | `src/render/fp_cull.cpp:73` | forward+ cull receipts | I |
| `[MirrorState]` | 2 | `src/render/mirror_state.cpp:323` | mirror state receipt | I |
| `[Water]` | 2 | `src/render/waterPipe.cpp:455` | water pipe receipts | I |
| `[Env2D]` | 1 | `src/render/envmap.cpp:886` | 2D env receipt | I |
| `[FpAudit]` | 1 | `src/render/forwardplus.cpp:113` | forward+ audit receipt | I |
| `[MirrorDepth]` | 1 | `src/render/mirror_state.cpp:397` | mirror depth receipt | I |
| `[WaterDraw]` | 1 | `src/render/waterPipe.cpp:695` | water draw receipt | I |
| `[WaterBody]` | 1 | `src/render/water_body.cpp:497` | water body receipts | K |
| `[WaterProfile]` | 1 | `src/render/water_profile.cpp:111` | water profile receipts | K |
| `[WaterRes]` | 1 | `src/render/water_resources.cpp:158` | water resource receipts | K |
| `[WaterUp]` | 1 | `src/render/water_upload.cpp:185` | water upload receipts | K |

## Render - pipeline core (20)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[PipeXf]` | 6 | `src/render/pipeline_transform.cpp:547` | pipeline transform receipts | I |
| `[PBR-Ambient]` | 3 | `src/render/pipeline_ambient.cpp:197` | UNKNOWN (call site: `src/render/pipeline_ambient.cpp:197`) | ? |
| `[AmbChain]` | 3 | `src/render/pipeline_ambient.cpp:1180` | ambient light chain receipts | K |
| `[PipeIbl]` | 3 | `src/render/pipeline_ibl.cpp:79` | pipeline IBL receipt | I |
| `[PipeLightsFix]` | 3 | `src/render/pipeline_lights.cpp:106` | pipeline lights fix receipt | I |
| `[WVP]` | 3 | `src/render/pipeline_transform.cpp:407` | world-view-proj matrix receipts | I |
| `[Pipeline]` | 2 | `src/render/pipelinecommon.cpp:39` | pipeline module receipt | I |
| `[AmbFix]` | 2 | `src/render/pipeline_ambient.cpp:1025` | ambient repair receipt | I |
| `[ShaderTime]` | 2 | `src/render/pipeline_shaders.cpp:162` | shader load timing | I |
| `[PipeShaders]` | 2 | `src/render/pipeline_shaders.cpp:610` | pipeline shader load receipt | I |
| `[ShaderVar]` | 2 | `src/render/shader_variants.cpp:323` | shader variant receipt | I |
| `[AmbSlew]` | 1 | `src/render/pipeline_ambient.cpp:490` | ambient slew-rate receipt | I |
| `[AmbCut]` | 1 | `src/render/pipeline_ambient.cpp:766` | ambient cutscene gate receipt | I |
| `[AmbEase]` | 1 | `src/render/pipeline_ambient.cpp:878` | ambient easing receipt | I |
| `[AmbFrozen]` | 1 | `src/render/pipeline_ambient.cpp:892` | frozen ambient (cutscene hold) receipt | I |
| `[PipeLights]` | 1 | `src/render/pipeline_lights.cpp:38` | pipeline lights receipt | I |
| `[ShaderVarBind]` | 1 | `src/render/pipeline_shaders.cpp:114` | shader variable bind receipt | I |
| `[CamInfo]` | 1 | `src/render/pipeline_transform.cpp:322` | camera info receipt | I |
| `[CamSwap]` | 1 | `src/render/pipeline_transform.cpp:596` | camera swap receipt | I |
| `[WVPCache]` | 1 | `src/render/pipeline_transform.cpp:652` | WVP cache receipt | I |

## Render - vegetation/misc (9)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[gpu_part]` | 10 | `src/render/particles_gpu.cpp:127` | GPU particle receipts | I |
| `[UtilityNoise]` | 5 | `src/render/utilitynoise.cpp:300` | utility noise receipts | I |
| `[GTA5]` | 3 | `src/render/gta5_mode.cpp:27` | gta5_mode stub receipts | I |
| `[TreeAlphaBind]` | 3 | `src/render/treeWind.cpp:695` | UNKNOWN (call site: `src/render/treeWind.cpp:695`) | ? |
| `[TreeAlphaCfg]` | 3 | `src/render/treeWind.cpp:1002` | UNKNOWN (call site: `src/render/treeWind.cpp:1002`) | ? |
| `[TreeAlphaMip]` | 2 | `src/render/treeWind.cpp:1091` | UNKNOWN (call site: `src/render/treeWind.cpp:1091`) | ? |
| `[TreeAlphaGate]` | 1 | `src/render/treeWind.cpp:369` | UNKNOWN (call site: `src/render/treeWind.cpp:369`) | ? |
| `[N5]` | 1 | `src/render/treeWind.cpp:395` | treeWind receipt | I |
| `[TreeAlpha]` | 1 | `src/render/treeWind.cpp:859` | UNKNOWN (call site: `src/render/treeWind.cpp:859`) | ? |

## Render - other (14)

| Tag | x | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[SkinNode]` | 6 | `src/render/skinNodeHook.cpp:341` | skin node install/re-install receipts | I |
| `[ZState]` | 3 | `src/render/zstate.cpp:115` | z-state receipts | I |
| `[DepthPrepass]` | 2 | `src/render/depthPrepass.cpp:441` | depth prepass receipts | I |
| `[SkinHook]` | 2 | `src/render/skinNodeHook.cpp:282` | skin node hook receipts | I |
| `[Transparency]` | 2 | `src/render/transparency.cpp:312` | UNKNOWN (call site: `src/render/transparency.cpp:312`) | ? |
| `[ZStateAudit]` | 2 | `src/render/zstate.cpp:76` | z-state audit receipts | I |
| `[DepthHook]` | 1 | `src/render/depthhook.cpp:55` | depth hook receipt | I |
| `[DepthSrc]` | 1 | `src/render/depthPrepass.cpp:225` | depth source receipt | I |
| `[PrepassDS]` | 1 | `src/render/depthPrepass.cpp:460` | depth prepass depth-stencil receipt | I |
| `[PrepassConst]` | 1 | `src/render/depthPrepass.cpp:678` | depth prepass constants | I |
| `[MotionFx]` | 1 | `src/render/motion_fx.cpp:183` | motion FX receipt | I |
| `[Plants]` | 1 | `src/render/PC_GrassRenderer.cpp:479` | plant renderer receipt | I |
| `[SkinMat]` | 1 | `src/render/skinNodeHook.cpp:256` | skin material receipt | I |
| `[TranspRoute]` | 1 | `src/render/transparency.cpp:103` | UNKNOWN (call site: `src/render/transparency.cpp:103`) | ? |

## §Other - tags emitted through non-`dbglog` helpers

| Tag | Helper | First emitter | Meaning | Kind |
|---|---|---|---|---|
| `[CMP2] / [CMP2-POST]` | Shadows_Receiptf | `src/render/shadowContract.cpp` | mask-composite probe receipts (enter/exit of the 0x71167F call) | I |
| `[DecalFix] / [DecalState]` | Shadows_Receiptf | `src/render/shadowContract.cpp` | decal pass state repair receipts | I |
| `[OK] / [NEW] / [MODIFIED] / [ERROR] / [WARN] / [GATED] / [LOCKED] / [RESTART] / [PROBE] / [SysDump]` | ini-diff / misc | `src/core/main_config.cpp` | UNKNOWN (call site: main_config.cpp - likely INI diff/status vocabulary, not per-frame receipts) | ? |

## How to use

1. Triage a run: grep the tag in `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`.
2. `K` rows: compare against the cited doc / healthy signature (receipt-health.md table).
3. `I` rows: receipt exists but semantics unverified - confirm at the call site before trusting.
4. `?` rows: meaning unknown; if it fires every frame it is a perf/log-noise candidate.

Footer: `Fix type: documentation sweep (source-coverage §8.2) | Files: docs/reports/receipt-catalog.md`
