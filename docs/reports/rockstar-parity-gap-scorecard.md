# Rockstar-parity gap scorecard — skygfx_plus_expIV

Lane: docs (write scope: this file only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-25. Read-only audit: no source/INI edits, no build, no game run.

Goal: evidence-based scorecard for the user directive "extend everything to parity of
Rockstar's current stage — as if all the games were running together at once, now,
with Rockstar compatibility". Audit, not wishful thinking: every row says what exists
in the tree today, what Rockstar-current-stage plausibly expects (**[INF]** = judgment,
not source-proven), the gap, the owner, and the receipt/probe that would close it.

Evidence labels: **S** = static/source or build-only (compiled, not run); **P** = pre-fix
runtime log capture (Dec 22–23 logs or 2026-12-25 13:50 receipts); **U** = unverified-runtime
(no post-fix game run exists). `master-findings-map.md:109-113`, `dx9-connector-scaffold.md:307`
and `native-menu-execution-report.md:10-19` all state the same: runtime verification is UNRUN.
Missing source: `docs/reports/gta6-menu-visual-research.md` is **not present in the tree**
(searched `docs/` for `*gta6*` / `*menu*visual*`: 0 hits); native-menu evidence is taken from
`native-menu-{execution-report,debrand,feature-parity,a14-input}.md` instead.

Sources read: `docs/reports/{master-findings-map,dx9-connector-scaffold,native-menu-execution-report,native-menu-debrand,native-menu-feature-parity,native-menu-a14-input,morning-probe-checklist,ini-key-audit,legacy-faithful-plan,legacy-faithful-reverify,baseline-parity-{building,ped,vehicle,postfx,windows},shadows-master,radiosity-port-map,oe-particles,foliage-art-direction-mission,verify-env-mirror,renewed120-crash-surface,logdiss-07-renewed,crash-dump-signatures,crash-master-timeline,perf-ranking,fps-causes,interop-contracts,community-scaffold-2026-12-25}.md`,
`docs/plans/{next-lanes,dx9-sm30-limits,gta5-mode-program,2026-07-30-ragdoll-restoration}.md`,
`docs/MASTER-TODO.md`, `src/skygfx.h`, `src/core/{main_config,presets_table,menu_native,diagnostics,crashhandler,weather}.cpp`,
`src/render/*.cpp`, `src/entities/chars_render.cpp`.

Parity % = capability coverage vs the Rockstar-current-stage expectation below (**[INF]**, a
judgment, NOT measured); bands: ALIGNED ≥85, PARTIAL 50–84, LOW 25–49, MISSING <25. All rows
carry **U** because no post-fix game run exists (the one measured baseline is pre-fix logs).

---

## 1. Subsystem scorecard (25 rows)

### 1a. Rendering subsystems

| # | Subsystem | Current state (evidence) | Rockstar-current-stage expectation [INF] | Parity | Top gap(s) | Owning files | Closing receipt / probe |
|---:|---|---|---|---|---|---|---|
| 1 | Buildings | PBR pipe w/ GGX (`pipeUploadPBR`), IBL s3, forward+ (PBR+PS2 only), terrain splat, dual pass, TreeAlpha; legacy PS2/Xbox + IV swap; 19 non-EXACT rows vs vanilla (`baseline-parity-building.md:23-51`); class B/C/G/G2/H/K fixes FIXED-UNVERIFIED (`master-findings-map.md:19-29`) | PBR world with parallax/height, lightmap AO, clustered lights, state-proven | 50% PARTIAL **S/U** | No runtime proof of class-G/B fixes; no parallax/height or lightmap AO; forward+ not Xbox (`dx9-connector-scaffold.md:256`) | `buildingPipe.cpp`, `bld_*.cpp`, `pipeline_*.cpp`, `shaders/ps/BuildingPBRPS*` | MP2/MP3/MP4: `[BldSplat]`, `[WallDepth]`, `[CMP2]` zero-hit + screenshots |
| 2 | Vehicles | CAR_MODERN PBR, IV branch over frozen CSO (code says "not IV parity", `baseline-parity-vehicle.md:66`), env/spec/glass/neo/mobile; class E/F/K FIXED-UNVERIFIED; 17 non-EXACT; GTA V mode is a stub (`gta5_mode.cpp:1-9`) | Layered/clearcoat paint, accurate IBL/env reflections, glass, stable at speed | 50% PARTIAL **S/U** | Runtime proof (black body/trim/crash); IV paint parity; no SSR (DX9 ceiling) | `vehiclePipe.cpp`, `vehicle_specular.cpp`, `vehicle_env.cpp`, `vehicle_glass.cpp`, `neo*.cpp` | MP1 + MP10: `[VehIV]`/`[VehIVpost]`, `[VehBlack]`, `[CopTrim]`, `[VehIVfault]`=0 |
| 3 | Peds | Span/contract/ambient/stage0 resync/dual-pass/SSS; 0 EXACT, 2 EQUIV, 6 DIFFERS (`baseline-parity-ped.md:43`); gray-mannequin fix FIXED-UNVERIFIED (`master-findings-map.md:21`); ragdoll is plan-only (`docs/plans/2026-07-30-ragdoll-restoration.md`) | Remaster-grade character shading, cloth, ragdoll | 35% LOW **S/U** | Runtime proof; ragdoll unimplemented; no cloth/hair | `src/entities/chars_*.cpp`, `ragdoll.cpp` | MP1 visual slate + `[PedWhite]`/`[PedAmb]` receipts |
| 4 | Sky / timecyc | Multi-timecyc weather forced to set 2 (`weather.cpp:31-36`), DynamicSky/Clouds/IBL sky, colorcycle grade; night glow band FIXED-UNVERIFIED; RAGE survey: sky is 5-colour timecycle gradient + cloud layers, no Rayleigh (`rage-sky-atmosphere.md:21-30`) | Timecycle-driven sky + volumetric cloud layers; blended weather sets | 45% LOW **S/U** | Volumetric clouds/scattering absent; weather blend disabled; runtime visual unverified | `weather*.cpp`, `postfx_ibl.cpp`, `shaders/ps/{DynamicSky,CloudsPS}.hlsl` | Night-band + weather screenshots; `[PipeIbl]`; MP2 |
| 5 | Water | Full replacement pipe, 4 styles × 4 tiers, 35 menu rows; default `waterParallaxEnable=1` (`main_config.cpp:2126`); vanilla 3-wave normal/textures lost (4 DIFFERS, `baseline-parity-postfx.md:63-71`); no receipt row (`dx9-connector-scaffold.md:117,269`) | Depth-aware refractive water, vanilla-consistent baseline option | 55% PARTIAL **S/U** | No runtime A/B; no water receipts; default never vanilla | `waterPipe.cpp`, `water_profile.cpp`, `water_upload.cpp`, `water_resources.cpp`, `water_body.cpp` | Water A/B with harness config (`legacy-faithful-plan.md:63-65`) + new water receipt tag |
| 6 | Shadows (stencil contract / decal / sun) | Engine stencil volumes + `shadowContract.cpp`; contract **OFF** default (`shadowContractEnable=0` `main_config.cpp:2328`; `shadowMode=1` `:2468`); sunShadow M1 single-cascade default 0 (`sunShadow.cpp:1-30`, `main_config.cpp:2332`); depth prepass default 0; decal canonicalisation DIFFERS (`baseline-parity-windows.md:40-41`); stencil span never shown entered (`shadows-master.md:24-30`); class B/C FIXED-UNVERIFIED | Cascaded sun maps + contact/cached shadows with owned state | 30% LOW **S/U** | Contract/sun/depth all opt-in + unproven; sunShadow HLSL compiled at runtime, not CSO; no CSM/contact | `shadowContract.cpp`, `shadows.cpp`, `sunShadow.cpp`, `depthPrepass.cpp`, `state_profiles.cpp` | MP5/MP6/MP7: `[SV-IN] entered=1`, `[SV-PROF]`, `[SunShadow]`, `[CMP2]` zero-hit |
| 7 | PostFX (tonemap / colour filter / bloom / DOF / CA / grain / god rays / sun shafts / height fog) | 35 `postfx_*.cpp` TUs; tonemap, colour-filter enum, bloom, DOF, CA, film grain, god rays, sun shafts, height fog, FXAA3, front buffer; vanilla verdicts 10 EXACT / 4 EQUIV / 9 DIFFERS / 16 MISSING (`baseline-parity-postfx.md:80-85`); many effects default off (`main_config.cpp:2426-2455`); **whiteout OPEN** (`master-findings-map.md:27`) | Coherent HDR-ish grading chain stable across cutscene/weather | 65% PARTIAL **S/U** | Whiteout root cause open; chain unproven in runtime; defaults scattered | `postfx_*.cpp`, `shaders/ps/{BloomPyramid,DOFChain,GodRays,SunShafts,Grain}.hlsl` | MP9 white capture (`[WhiteFrame]`/`[WfStage]`), MP8, visual slate |
| 8 | SSAO | Quarter-res temporal SSAO + bilateral/upsample (`postfx_ssao_overhaul.cpp:1-6`); depth alias is building-only quarter-res (`dx9-connector-scaffold.md:59,142`); depth substitution deferred (`MASTER-TODO.md:178-193`); coupling to radiosity AO gate | Full-res/temporal AO independent of building-only depth | 45% LOW **S/U** | Depth source scope/quality; runtime visual; radiosity coupling | `postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`, `depthPrepass.cpp`, `shaders/ps/SSAO*.hlsl` | MP8; SSAO A/B screenshots; `[PrepassConst]` |
| 9 | SMAA / temporal | 3-pass SMAA + temporal resolve, FXAA3 fallback; default off (`main_config.cpp:2611`); documented issues: previous-frame depth = current-frame depth, building-only depth (cited in `baseline-parity-postfx.md` SMAA row, `deep-audit-postfx-passes.md` #1/#2) | History-validated temporal AA with motion vectors | 40% LOW **S/U** | History/depth correctness; default off; no runtime proof | `postfx_smaa*.cpp`, `postfx_temporal.cpp`, `shaders/ps/SMAA*.hlsl` | SMAA on/off A/B + edge receipt; MP8 |
| 10 | Radiosity | Three paths: classic (PS2-equivalent), shader (default, DIFFERS), VCS trails (`baseline-parity-postfx.md:39-41`); `radiosityEnable` default 0 non-legacy (`main_config.cpp:1807`), `radiosity=1` shader (`:1663`); RAGE indirect survey (`radiosity-port-map.md:1-7`) | Stable ambient/indirect bounce, bounded cost | 40% LOW **S/U** | Runtime artefact proof; mode default divergence; GPU cost unmeasured (8 flushes/frame pre-fix `fps-causes.md:33`) | `postfx_radiosity*.cpp`, `shaders/ps/{radiosityPS,blurPS}.hlsl` | MP8 bisect; `PERF` scope; A/B screenshots |
| 11 | SSS | 15 menu rows (`native-menu-execution-report.md:99`), skin/veg/cloth intensities, `SSS_Blur` post-process (`chars_drawSSSBlur` `chars_render.cpp:161-525`); runs after tonemap; bails without SSAO depth (`baseline-parity-ped.md:42`) | Lit skin/foliage translucency, chain-coherent | 35% LOW **S/U** | Chain-position dependency; no runtime proof; needs depth alias | `src/entities/chars_render.cpp`, `shaders/ps/{SSS_Blur,SkinSSS}.hlsl` | SSS on/off screenshots; `[FxFramePass]` |
| 12 | Particles | GPU sprite path phase 1/2, inert unless `gpuParticlesEnable` (default 0, `main_config.cpp:2370`); BACKPORT-TODO: no effectsPC.txd harvest, no `WakeParticlePS`, no wake flush hook (`particles_gpu.cpp:1-27`); vanilla particles run | GPU-driven, textured, soft/volumetric particles | 15% MISSING **S/U** | Textures, custom PS, spawn hook; soft particles blocked by deferred depth | `particles_gpu.cpp`, `resources/resource.rc`, `shaders/ps/` | Enable arm + new `[GPUParticles]` receipt; particle A/B |
| 13 | Foliage / tree wind | TreeAlpha soft-cutout + mip boost default 1 (`main_config.cpp:2399`); `treeWind` default 0 (`:2419`); EDED wind chained but `ededWindEnable` 0 (`next-lanes.md:50-55`); grass files exist (`PC_GrassRenderer.cpp`, `main_grass.cpp`); speckle FIXED-UNVERIFIED (`master-findings-map.md:26`) | Dense, wind-animated, soft-edged vegetation at all LODs | 35% LOW **S/U** | Wind off by default; speckle/TreeAlpha runtime proof; grass status unproven | `treeWind.cpp`, `buildingPipe.cpp`, `bld_variants.cpp`, `PC_GrassRenderer.cpp`, `shaders/ps/TreeAlpha.hlsl` | MP4: `[TreeAlphaGate] ps=1`, `[TreeAlphaBind] psBind=1`; wind arm |
| 14 | Motion blur | `DrawMotionBlur`/`DrawVelocityBuffer` (`postfx_temporal.cpp:537-605`); fresh default 0 (`main_config.cpp:2612`); threshold/isotropic fix FIXED-UNVERIFIED (`master-findings-map.md:28`); reads building-only depth (`postfx_temporal.cpp:600`) | Subtle camera/per-object blur from full velocity buffer | 45% LOW **S/U** | Runtime confirmation; depth scope; per-object velocity coverage | `postfx_temporal.cpp`, `shaders/ps/{vectorMotionBlur,MotionBlur_Burnout}.hlsl` | `[MBOut]` receipts; MP visual slate |
| 15 | Reflections / IBL | `g_iblTex` quarter-res sky/cloud capture with s3 tuple (`postfx_ibl.cpp:17-33`); envmap leeds+sphere, mirror pass, neo env; 12 claims: 10 VERIFIED, 2 PARTIAL; residuals S1–S4 (`verify-env-mirror.md:10,46-54`) | Coherent sky/IBL + planar/local reflections | 50% PARTIAL **S/U** | Mirror reset latch dead code, leeds mip ordering, unguarded EndUpdate; no runtime | `postfx_ibl.cpp`, `envmap.cpp`, `mirrorPass.cpp`, `neoCarpipe.cpp`, `pipeline_ibl.cpp` | Reset-cycle test; `[PipeIbl] capture anomaly` / `s3 leftover bind` = 0; mip receipt |
| 16 | Environment capture | Clear-colour policy floored from skyTop; cadence keys; mip chain via StretchRect; invalidation via `ReleaseEnvMapResources` (`env_capture.cpp:1-40`, `verify-env-mirror.md:12-20`); S1–S4 residual | Stable sky/reflection probes, no stale/black maps | 55% PARTIAL **S/U** | S1–S4; no runtime capture-log sample | `env_capture.cpp`, `env_mips.cpp`, `env_probe.cpp`, `envmap.cpp` | `[EnvMap] mip generation failed` = 0; `[PipeIbl]`; device Reset run |

### 1b. Platform / systems

| # | Subsystem | Current state (evidence) | Rockstar-current-stage expectation [INF] | Parity | Top gap(s) | Owning files | Closing receipt / probe |
|---:|---|---|---|---|---|---|---|
| 17 | Native settings menu | 29 sections, 57 pages, 361 rows / 316 unique keys static (plan said 363/318) (`native-menu-execution-report.md:10-15,124-132`); debranded title `Graphics` / `GRAPHICS SETTINGS` (`native-menu-debrand.md:16-23`, `menu_native.cpp:53`); deployed ASI 3,045,888 B @ 2026-12-25 17:30:17 UTC (stat); runtime UNVERIFIED; residuals rows 102–111 | Complete vanilla-consistent settings surface, zero mod branding | 75% PARTIAL **S/U** | Runtime navigation/receipts; residuals 102–111 (`Forward+` glyph, 3 `RowNeedsRestart` keys, stale page/history maps); ImGui overlay still says "Changed only" | `menu_native.cpp`, `menu_core.*`, `menu_sections.cpp`, `menu_native_bridge.cpp`, `menu_rows.cpp` | Board rows 100/101: `[NativeMenu]` grep set + screenshot walk |
| 18 | Presets / config / INI | 17 presets incl `IV PC`, `IV Xbox 360`, `Vanilla`, `Vanilla+QoL`, `Best PC (Default)` and branded `skygfxplusultramaxdeluxe` (`presets_table.cpp:5-21`); IV = ordinary preset (`master-findings-map.md:39,104`); `legacyFaithful` default 0 (`main_config.cpp:2336`); INI: 326 parsed, 153 documented, 186 undocumented, 153 wrong `Parsed In` (`ini-key-audit.md:17-27`) | Unified player-visible quality presets, fully documented config | 55% PARTIAL **S/U** | INI doc debt; preset-name identity; `readIniFile` rewrites missing keys (`morning-probe-checklist.md:23`); `gamePreset=CUSTOM` on edit | `presets_table.cpp`, `main_config.cpp`, `presets.cpp`, `docs/INI Configuration.md` | Doc/parser diff = 0; MP1 round-trip; native Info page count == parser count |
| 19 | Input | Native menu consumes engine `ProcessMenuOptions` only, 200 ms debounce, repeat acceleration, no raw key reads (`native-menu-a14-input.md:13-25`); overlay key binds (`keySwitch`/`keyReload`) via menu core; runtime unverified | Full controller/gamepad + remap parity with menus | 65% PARTIAL **S/U** | Runtime feel; controller coverage unproven; binding scope limited | `menu_native.cpp`, `menu_core.cpp`, `menu_rows.cpp` | `[NativeMenu] input repeat` receipts + gamepad test |
| 20 | Performance / FPS | Pre-fix measured: cutscene 9–12 FPS vs 95–140 open world (`perf-ranking.md:5-20`); measured postfx cost cannot explain it; GPU unmeasured; 8 radiosity flushes + 8 frontbuffer copies/frame (`fps-causes.md:33`); log flood 54.6 MB / 9.3 min pre-fix (`master-findings-map.md:30`); fixes build-only; 7 shaders >512-slot floor (`dx9-connector-scaffold.md:191-196`) | Stable 60+ with measured frame-time budget/GPU timing | 30% LOW **P/U** | No post-fix FPS/log-volume run; no GPU timing harness | `diagnostics.cpp`, `postfx_radiosity*.cpp`, `postfx.cpp`, `pipeline_shaders.cpp` | MP11: `[LogVol]` + FPS; PERF cutscene re-run |
| 21 | Crash / stability | Minidump + VEH handler (`crashhandler.cpp:1-30`), watchdog focus/fault suppression, 26 leak/hardening reports; class E build-verified; class I whiteout OPEN; G1/G2 crashes trace to modloader/SilentPatch stacks (`crash-dump-signatures.md:26-28,74-79`); post-fix soak unrun | Crash-free multi-hour sessions incl. alt-tab/cutscene/restart | 40% LOW **S/U** | No post-fix runtime session; whiteout; teardown/epoch-wrap residuals rows 94–95 | `crashhandler.cpp`, `diagnostics.cpp`, `state_txn.cpp`, `main_config.cpp` | MP12 + soak with zero new dumps; `[HANG]`=0 |
| 22 | Logging | `dbglog`/`dbglog_throttle`; `[LogVol]` 60 s + 16 MB cap + ring/newest-4 archive (`diagnostics.cpp:60,83,174-215`); flood cuts Q12–Q31/Q14/Q19/Q15 build-only; no post-fix runtime log sampled (S0, `dx9-connector-scaffold.md:307`) | Bounded, readable logs with no frame-time tax | 55% PARTIAL **S/U** | Post-fix volume/FPS unmeasured; receipt presence unobserved at runtime | `diagnostics.cpp`, `diagnostics.h`, receipt owners | MP11 `[LogVol] capped` value + S0 receipt-presence report |
| 23 | Hardening / leaks | 22 leak-audit reports (+1 coverage map) + 3 hardening + water-const = 26 reports (`dx9-connector-scaffold.md:289`); static+compile proof only; residuals INI docs, epoch-wrap external consumers, teardown (`MASTER-TODO.md:42-45`); mirror reset latch dead code (`verify-env-mirror.md:46-49`) | Zero handle/COM/state leaks across reset/detach/alt-tab | 55% PARTIAL **S only** | Zero runtime leak observation; rows 94–95 open | `leak-audit-*.md`, `hardening-*.md`, `pipeline_state.cpp`, `postfx_reset.cpp` | Reset/detach soak + handle counts; rows 94–95 closure |
| 24 | Compatibility (SilentPatch / Renewed / modloader) | Hook-chain comments preserve SilentPatch/Renewed sites (`main.cpp:606,730`, `shadows.cpp:1359`, `interior_shadows.h:69`); Renewed120 forensic + MP10 gate unrun (`renewed120-crash-surface.md:11-35`); SilentPatch-deferred corona batch race risk [INF] (`baseline-parity-windows.md:31,34`); modloader internal crashes (8 dumps, third-party, `crash-master-timeline.md:130,184`); no load-order matrix test | Other ASIs coexist as one shared runtime | 35% LOW **S/U** | No compatibility test matrix; corona deferred-flush ordering; Renewed gate unrun | `main_hooks.cpp`, `main.cpp`, `corona_window.cpp`, `interior_shadows.cpp` | MP10 + launch matrix per ASI; corona exit-ordering probe |
| 25 | legacyFaithful vanilla path | Default 0 (`main_config.cpp:2336`); `applyLegacyFaithfulOverrides` `:903-964`; 76/81 non-EXACT rows gated by design (`legacy-faithful-plan.md:34-48`); F1–F19 all landed post-split (`legacy-faithful-reverify.md:15-19`); gates in 47 files (362 matching lines); `[LegacyFaithful]` receipts (`chars_render.cpp:934`, `buildingPipe.cpp:116`, `corona_window.cpp:556`); 5 ungated by design | One-click vanilla behaviour for A/B and compatibility | 60% PARTIAL **S/U** | Runtime A/B not run; 5 ungated rows; default path is deliberately not vanilla | `main_config.cpp`, 47 gated TUs, `legacy-faithful-plan.md` | `legacyFaithful=1` harness run (`legacy-faithful-plan.md:63-65`) + `[LegacyFaithful]` receipts + screenshot diff |

---

## 2. Ranked "extend to parity" backlog — top 20

Ranking: runtime proof and open defect closure first (they gate every visual claim), then
missing capability, then identity/doc debt. Sizes: S ≤ 1 file lane, M = focused multi-file,
L = program/wave.

| ID | Subsystem | What to do | Files | Size | Proof | Depends |
|---|---|---|---|---|---|---|
| R01 | All | Execute MP1–MP14 on the current build + S0 receipt-presence sample; record which §4.2 receipt tags actually fire | `docs/reports/morning-probe-checklist.md`, INI/backups, `skygfx_dbg.log` | M | MP decision tables T1–T14 PASS; zero-hit gates = 0; S0 tag/count report | — |
| R02 | PostFX | Find and close whiteout (class I): bisect post-tonemap lens/frontbuffer/state; keep `[WhiteFrame]`/`[WfStage]` receipts | `postfx_finaleffects.cpp`, `postfx_wfreceipt.cpp`, `postfx_state.cpp` | M | MP9: white frame absent; `in` vs `out` p99 sane; `[WfStage]` clean | R01 |
| R03 | Shadows | Bring shadow contract + sunShadow + depth prepass from opt-in to proven: MP5/MP6/MP7 arms; decide default after proof | `shadowContract.cpp`, `shadows.cpp`, `sunShadow.cpp`, `depthPrepass.cpp`, `state_profiles.cpp` | M | `[SV-IN] entered=1`, `[SV-PROF]`, `[SunShadow]` composite ok, `[CMP2]` zero-hit | R01 |
| R04 | PostFX chain | Runtime-verify every pass (tonemap, CF, bloom, DOF, CA, grain, god rays, sun shafts, height fog) and set per-preset defaults from evidence | `postfx_*.cpp`, `presets_table.cpp`, `shaders/ps/*` | L | Per-pass screenshots + `[FxFramePass]`/`PERF`; no whiteout | R01, R02 |
| R05 | Particles | Finish GPU particle parity: effectsPC.txd harvest, `WakeParticlePS` CSO, wake flush hook, texture/alpha gates | `particles_gpu.cpp`, `resources/resource.rc`, `resources/resource.h`, `tools/fast_build.py` | L | `[GPUParticles]` receipt with textures bound; particle A/B | R01, depth decision |
| R06 | Sky / timecyc | Volumetric cloud/scattering scoping on SM3.0; restore weather-set blend policy instead of forced set 2 | `weather.cpp`, `shaders/ps/{DynamicSky,CloudsPS}.hlsl`, `main_config.cpp` | L | Weather/night screenshots + `[PipeIbl]` | R01 |
| R07 | Water | Add water receipts and vanilla-parity arm; reconcile 3-wave normal + vanilla texture path with the replacement pipe | `waterPipe.cpp`, `water_upload.cpp`, `water_profile.cpp`, `water_body.cpp` | M | Water A/B harness (`legacy-faithful-plan.md:63-65`) + new receipt | R01 |
| R08 | Native menu | Runtime walk of rows 100/101 + close residuals 102–111 (step diffs, `kKeyDefaults`, `RowNeedsRestart`, docs maps) | `menu_core.cpp`, `menu_rows.cpp`, `menu_settings.cpp`, `docs/reports/native-menu-*.md` | M | `[NativeMenu]` grep set matches §5; signed screenshot index | — |
| R09 | Identity | Remove left-over drawn brands: preset name `skygfxplusultramaxdeluxe`; ImGui "Changed only"; INI section `"SkyGfx"` only if format allows | `presets_table.cpp`, `menu_sections.cpp`, `debugmenu_ui.cpp` | S | ASI byte search 0 for brand strings; screenshots; preset list neutral | — |
| R10 | Config / INI | Fix INI doc debt: 186 undocumented keys, 153 wrong `Parsed In`; reconcile 326 parsed vs 316 native registry keys | `docs/INI Configuration.md`, `main_config.cpp`, `menu_settings.cpp` | M | Parser↔doc diff = 0; native Info page count == parser count | — |
| R11 | Peds | Runtime-verify ped gates + decide ragdoll restoration (plan exists, zero code) | `src/entities/chars_*.cpp`, `ragdoll.cpp` | L | `[PedWhite]`/`[PedAmb]` receipts; ragdoll probe | R01 |
| R12 | Vehicles | IV paint parity: recover/rebuild the frozen IV PS source or re-derive the halving; re-test black body/cop trim | `vehiclePipe.cpp`, `vehicle_specular.cpp`, `shaders/` | M | MP1 `[Preset] applied=IV PC(12)` + `[VehBlack]`/`[CopTrim]` + screenshots | R01 |
| R13 | Perf / FPS | Post-fix FPS + log-volume run (MP11); GPU timing scopes for radiosity/frontbuffer copies | `diagnostics.cpp`, `postfx_radiosity*.cpp`, `postfx.cpp` | M | `[LogVol]` capped sane; cutscene FPS vs pre-fix 9–12 baseline; PERF scopes | R01 |
| R14 | Stability | Post-fix soak (alt-tab, cutscene, restart, detach) + MP10 Renewed120 gate | `crashhandler.cpp`, `interior_shadows.cpp`, `main_hooks.cpp` | M | Zero new dumps; `[HANG]`=0; MP10 PASS | R01 |
| R15 | Compatibility | Corona deferred-batch ordering with SilentPatch: verify window exit restore vs deferred flush | `corona_window.cpp`, `coronaShield.cpp`, `spriteflush_*.cpp` | M | Corona A/B with SilentPatch loaded; windows row 2 probe | R01, R16 |
| R16 | Compatibility | Define and run a supported-ASI launch matrix (SilentPatch, Renewed120, modloader, EDED) and load-order rules | `main_hooks.cpp`, `main.cpp`, `docs/reports/` | M | Launch/dump matrix; hook-chain log evidence | — |
| R17 | Env capture | Close S1–S4: call `MirrorResetShaderLatches` on Reset, fence leeds EndUpdate, fix mip ordering | `mirrorPass.cpp`, `envmap.cpp`, `postfx.cpp` | S | Source fix + `[EnvMap] mip generation failed` = 0 + Reset run | — |
| R18 | Shaders | Regenerate fxc `/Fc` slot list; reconcile the two over-512 shader lists; cap-gate >512 | `pipeline_shaders.cpp`, `pipelinecommon.cpp`, `docs/plans/dx9-sm30-limits.md` | S | `fxc` slot summary per entry; `--check-shaders 113/0`; caps log | — |
| R19 | Reflections / IBL | Runtime-verify `g_iblTex` sky capture + reset invalidation + s3 sampler repair; remove stale generation claim | `postfx_ibl.cpp`, `pipeline_ibl.cpp`, `envmap.cpp` | M | `[PipeIbl]` clean; screenshot; Reset arm | R01 |
| R20 | Cross-title mode | Decide GTA5 lane: fill RAGE-3/4/5/7 shader binds or relabel/remove stub so `PIPELINE_GTA5` never promises undelivered parity | `gta5_mode.cpp`, `skygfx.h`, `presets_table.cpp`, `main_config.cpp` | L | Preset apply + shader bind receipts; or stub removed from user-facing list | R01, R04 |

Not included above (kept visible on the board): shader/graphics polish items, 53 old open board
rows, MP1–MP14 itself is R01; full list `docs/plans/next-lanes.md` (111 rows, 65 open).

---

## 3. Cross-title compatibility matrix (what already behaves like a shared Rockstar runtime — and what breaks it)

| Surface | Behaves like shared runtime (evidence) | Breaks the illusion (evidence) | Action |
|---|---|---|---|
| Pipeline enum | `PIPELINE_PBR/PS2/Xbox/Mobile/GTAIV/GTA5` (`skygfx.h:226-231`), `CAR_*` / `BUILDING_*` / `COLORFILTER_*` enums (`:198-218`, `:1106-1114`); IV = ordinary preset, no mode façade (`master-findings-map.md:39,104`) | `PIPELINE_GTA5` is a stub (`gta5_mode.cpp:1-9`) yet appears as a pipeline value | R20 |
| Presets | 17 presets incl `III/VC/SA/LCS/VCS`, `IV Xbox 360`, `IV PC`, `Best PC (Default)`, `Vanilla`, `Vanilla+QoL` (`presets_table.cpp:5-21`); IV applies columns like any preset (`native-menu-execution-report.md:170`) | Preset named `skygfxplusultramaxdeluxe` is in the drawn preset list (`presets_table.cpp:19`; `native-menu-a4-presets.md:48`) | R09 |
| legacyFaithful | 76/81 non-EXACT rows gated; `applyLegacyFaithfulOverrides` (`main_config.cpp:903-964`); F1–F19 landed (`legacy-faithful-reverify.md:15-19`); gates in 47 files | Default 0 so default path is deliberately non-vanilla; runtime A/B never run; 5 ungated by design (`legacy-faithful-plan.md:40-43`) | R01 |
| DX9.0c connector scaffold | 11 shared surfaces, single-writer L1/L2/L3, state profiles/txns, register/sampler map, quality tiers (`dx9-connector-scaffold.md:45-66,200-207`); SM3.0-only | No runtime receipt observed (S0); two twin tables; RT headers local externs; 7 shaders over 512 slots; forward+ building-only (`dx9-connector-scaffold.md:320-362`) | R01, R18 |
| Native menu | Debranded title `Graphics`, `GRAPHICS SETTINGS`, categories `Post-processing`/`System`, neutral wording (`native-menu-debrand.md:16-23,108-112`; `menu_native.cpp:53`); vanilla `UserInput` sounds/actions (`native-menu-a14-input.md:13-21`) | `Forward+` still draws the `+` hook-mark glyph (row 105); ImGui overlay still says "Changed only" (`native-menu-debrand.md:91`); runtime walk unrun | R08 |
| Dev overlays | `debugOverlay` default 0 = OFF (`debugmenu_ui.cpp:731,1416`); F9 toggles | ImGui debug menu (`debugmenu_ui.cpp`, 5,161 lines) remains a separate in-game overlay with mod-era labels | R09 / R08 |
| INI / config identity | `skygfx.ini` external; named configs under `configs\*.ini`; native Reload/Save via shared core (`native-menu-execution-report.md:118-122`) | File name, section `"SkyGfx"` (`menu_sections.cpp:832-863`), 186 undocumented keys, 153 wrong doc cells (`ini-key-audit.md:17-27`); missing keys rewritten on launch (`morning-probe-checklist.md:23`); live edit persists `gamePreset=CUSTOM` (`:24`) | R10 |
| Logs / receipts | One log, throttled tags, `[LogVol]` cap (`diagnostics.cpp:83,174-215`); `[Preset] applied`, `[NativeMenu]`, `[PipeState]` | `skygfx_dbg.log` name/`[SkyGfx]` section are log-only (not drawn); no post-fix log sampled | R01, R11 |
| Other ASIs | Hook chains preserve SilentPatch/Renewed sites (`main.cpp:606,730`; `shadows.cpp:1359`; `interior_shadows.h:69`); EDED attach chained (`next-lanes.md:50-55`) | No load-order matrix; SilentPatch deferred-corona ordering risk [INF] (`baseline-parity-windows.md:31,34`); Renewed120 MP10 unrun; modloader crashes third-party (`crash-master-timeline.md:130,184`) | R14, R15, R16 |
| Game/title identity | GTA SA v1.0 US executable, WRAPPER/EAXJMP over RW 3.6 baked addresses (`AGENTS.md` Gotchas); single game target | Hard-coded 1.0-US addresses mean "shared runtime" is source-level reuse, not binary portability; `docs/plans/gta5-mode-program.md` non-goals exclude RAGE asset formats/physics/streaming | §5 note |
| Docs | Rich evidence trail (`docs/reports/`, 384 files); plan/board current to 17:02Z | Stale branded docs/titles: `native-menu-page-map.md` (28 sections, pre-A12 pages), `native-menu-history-map.md`, parity/polish/part-c (rows 107–109); `next-lanes.md` state block still says `SKYGFX PLUS` at 17:02Z before the 17:28 debrand | R08 |
| Visual language | Native pages use vanilla colours/fonts with CFont restore (`native-menu-execution-report.md:67`); no logo/brand title | ImGui pane descriptions still mod-era; `SKYGFX` remains inside the ASI's internal strings/receipts (not drawn) | R08, R09 |

---

## 4. Quantitative summary

Basis: counts from the sources cited in §1; **none** is a post-fix runtime measurement.

| Measure | Count | Source |
|---|---:|---|
| Subsystems scored | **25** | §1 (16 rendering + 9 platform/systems) |
| Parity band: ALIGNED / PARTIAL / LOW / MISSING | **0 / 12 / 12 / 1** | §1 ratings (PARTIAL: bld, veh, water, postfx, refl/IBL, env cap, native menu, presets/INI, input, logging, hardening, legacyFaithful; LOW: peds, sky, shadows, SSAO, SMAA, radiosity, SSS, foliage, motion blur, perf, crash, compat; MISSING: particles) |
| Subsystems runtime-verified post-fix | **0** | `master-findings-map.md:109-113`; `dx9-connector-scaffold.md:307,328`; `native-menu-execution-report.md:10-19` |
| Defect classes in master table: runtime-verified / build-only-verified / partial / open | **0 / 14 / 2 / 1** | `master-findings-map.md:15-33` (17 rows; E = VERIFIED-build only; F, G = PARTIAL; I = OPEN instrumented) |
| Morning probes MP1–MP14 run | **0 / 14** | `morning-probe-checklist.md:55-78`; `MASTER-TODO.md:44` |
| Board rows: total / done / open | **111 / 46 / 65** | `next-lanes.md:4-25` (53 old + 12 new 100–111) |
| Native menu: sections / pages / rows / unique keys (static) | **29 / 57 / 361 / 316** | `native-menu-execution-report.md:76-114,124-132` (plan said 363/318) |
| Native-menu feature-parity gaps closed or deferred | **22 / 22** | `native-menu-feature-parity.md:8-12`; `native-menu-execution-report.md:15` |
| INI keys: parsed / documented / parsed-undocumented / wrong `Parsed In` cells | **326 / 153 / 186 / 153** | `ini-key-audit.md:17-27` |
| Presets | **17** (incl. `Vanilla`, `Vanilla+QoL`, `Best PC (Default)`, IV rows, 1 branded) | `presets_table.cpp:5-21` |
| Presets selectable without any mod-era name | **16 / 17** | `presets_table.cpp:19` |
| Shader CSOs built / failed (`--check-shaders`) | **96 / 0** (113 / 0) | `dx9-connector-scaffold.md:285`; `native-menu-execution-report.md:14` |
| Shaders above 512 ps_3_0 slot floor | **7** (4 above 1024; second list says 6 live) | `dx9-connector-scaffold.md:191-196,322-326` |
| Leak/hardening reports (audits + hardening + water-const) | **22 + 3 + 1 = 26** (+1 coverage map) | `dx9-connector-scaffold.md:289`; `ls docs/reports/leak-audit-*.md` = 23 incl. map |
| legacyFaithful: non-EXACT rows / gated / ungated by design | **81 / 76 / 5** | `legacy-faithful-plan.md:34-48` |
| Baseline-parity verdicts across 5 reports (non-EXACT) | ped 8, bld 19, pfx 25, win 12, veh 17 = **81** | `legacy-faithful-plan.md:36-43` |
| Deployed ASI | **3,045,888 B @ 2026-12-25 17:30:17 UTC** (stat); debrand build 17:28:26 UTC | stat; `native-menu-debrand.md:104-112` |

Open rows relevant to this scorecard: **65 open board rows** — 12 new native-menu/identity rows
(100–101 runtime probes, 102–111 residuals), 53 older rows (dominated by MP1–MP14 probes and
non-code rows 93–95: INI docs, epoch-wrap external consumers, teardown). Per
`next-lanes.md:64-70` no *code* row from the 1–99 set is open; the 102–111 set includes small
code/doc residuals. Unverifiable from this lane (no game run): every visual/feel/volume/FPS
claim, all `[test]`-only receipts, and all runtime compatibility observations.

---

## 5. What parity does NOT mean

- **Not hardware-blind.** An upgrade is admitted only when `hardware_supports(feature)` (D3DCAPS9 /
  `CheckDeviceFormat` probe) **and** `spec_matches(abstract_contract)` both hold
  (`dx9-connector-scaffold.md:158-173`; `community-scaffold-2026-12-25.md:14-20`). Nothing upgrades
  by default on an unprobed device; over-cap shaders fail creation and leave the handle NULL.
- **Not beyond DX9.0c / SM3.0.** `ps_3_0`/`vs_3_0` only: 512-slot guaranteed floor, 224 PS constant
  registers, no dynamic constant indexing, 1 simultaneous RT guaranteed (no AA with MRT), no
  compute/tessellation; depth substitution is deferred indefinitely (`dx9-connector-scaffold.md:175-199`;
  `MASTER-TODO.md:178-193`). RAGE features needing SM4+/deferred/GBuffer land only as full-screen
  passes on the D3D9 base (`dx9-connector-scaffold.md:209-219`), or stay out.
- **Not a marketing clone list.** No feature is added because a newer title ships it; an `UNVERIFIED`
  port ships off by default and never claims parity (`gta5-mode-program.md:11-19`); no default-on
  effect without a receipt and a gate (`legacy-faithful-plan.md` gate convention). Volumetric
  clouds, compute particles, SSR, virtualised geometry and 4K-native assets are gated out unless
  their spec fits — named as gaps, not promised as parity.
- **Not byte-identical vanilla by default.** The default path is the modern look (PBR pipe +
  tonemap + water ON); vanilla behaviour is the opt-in `legacyFaithful=1` / `Vanilla` preset, and
  vanilla A/B needs the harness config (`usePCTimecyc=1`, `rgb1Mult=rgb2Mult=1`,
  `waterParallaxEnable=0`, `radiosity=PS2`, extras off, `legacy-faithful-plan.md:63-65`).
- **Not asset/physics/streaming parity.** Shared runtime here means source-level pipeline, state,
  preset and config reuse on GTA SA v1.0 US; it is not RAGE asset formats, physics, streaming or
  DLC from newer Rockstar titles (`gta5-mode-program.md:31-32`; `AGENTS.md` Gotchas: RW 3.6 baked
  into the SA exe at fixed addresses).
- **Not a claim from build evidence.** A green compile, a byte count or a static grep is **S**;
  until MP1–MP14 / S0 run, every parity band above stays capped by **U** — parity is claimed only
  when a receipt or probe proves it.

---

*No source files were modified by this lane. Static counts are from the cited reports and current
tree; runtime confirmation remains with MP1–MP14, S0 and board rows 100–101.*
