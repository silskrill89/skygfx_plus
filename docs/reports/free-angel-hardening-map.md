# Free Angel — Hardening Coverage Map (render + core)

Date: 2026-12-25 (UTC)
Scope: `src/render/*.cpp` (107) + `src/core/*.cpp` (23) = **130 TUs**. Docs-only; no source edits.
Method: a TU is **hardened** only if it appears in the write scope of a `docs/reports/leak-audit-*.md`
or `docs/reports/hardening-*.md` report (25 reports, all dated <= 2026-12-24; verified by grep that no
newer audit exists). Files named only as read-only contracts stay **uncovered**.
Cross-check: `leak-audit-coverage-map.md`, `free-leak-audit-coverage-map-v2.md`.

## 1. Headline

| Area | .cpp | Hardened | Uncovered | % |
|---|---|---|---|---|
| `src/render` | 107 | 80 | 27 | 74.8% |
| `src/core` | 23 | 8 | 15 | 34.8% |
| **Total** | **130** | **88** | **42** | 67.7% |

## 2. Hardened TUs by report

| Report | Files (src/render + src/core) |
|---|---|
| leak-audit-core-hooks | core: main_scene, main_hooks, main_misc, main_lights, main_grass |
| leak-audit-diagnostics-crash | core: diagnostics, crashhandler, main_guards |
| leak-audit-pipelinestate | render: pipeline_state |
| leak-audit-pipeline-shaders-lights | render: pipeline_shaders, pipeline_lights, pipeline_transform, pipeline_ambient |
| leak-audit-depth-sunshadow | render: depthPrepass, depthhook, sunShadow |
| leak-audit-sprite-corona | render: coronaShield, corona_draw, corona_state, corona_window, spriteFlushShield, spriteflush_consensus, spriteflush_state, spriteflush_camera, spriteWindow |
| leak-audit-neo | render: neo, neoCarpipe, neo_env, neo_render, neo_state, neoWaterdrops |
| leak-audit-vehicle-render | render: vehiclePipe, vehicle_glass, vehicle_specular, vehicle_env |
| hardening-building-group | render: buildingPipe, bld_receipts, bld_material |
| leak-audit-water | render: waterPipe, water_body, water_profile, water_upload, water_resources |
| leak-audit-env-ibl | render: env_capture, env_mips, envmap, pipeline_ibl |
| leak-audit-forwardplus | render: forwardplus, fp_upload, fp_collect, fp_cull, fp_debug |
| leak-audit-mirror | render: mirrorPass, mirror_state, mirror_spans, mirror_gate |
| leak-audit-postfx-receipts | render: postfx_receipts, postfx_wfreceipt, postfx_utils, postfx_frontbuffer |
| leak-audit-postfx-lifecycle | render: postfx_reset, postfx_newfx, postfx_state, postfx_guard |
| hardening-postfx-fx-passes | render: postfx_fx_passes |
| leak-audit-postfx-pipe-atmos-temporal | render: postfx_pipechain, postfx_pipechain_pass, postfx_atmos, postfx_temporal |
| leak-audit-postfx-rad-ssao | render: postfx_radiosity, postfx_radiosity_body, postfx_radiosity_vcs, postfx_ssao, postfx_ssao_overhaul, postfx_depth |
| leak-audit-postfx-smaa-luma-ibl | render: postfx_smaa, postfx_smaa_init, postfx_smaa_pass, postfx_luminance, postfx_ibl, postfx_normal |
| leak-audit-postfx-colour-iv | render: postfx_colourfilter_modern, postfx_colourfilter_dispatch, postfx_colourfilter_switch, postfx_ivgrade, postfx_ivgrade_draw, postfx_finaleffects |
| hardening-particles-gpu | render: particles_gpu |

## 3. Uncovered TUs (42)

**render (27):** PC_GrassRenderer, bld_shadow, bld_variants, env_probe, gta5_mode, interior_shadows,
motion_fx, pipelinecommon, postfx, postfx_colorcycle, postfx_colourfilter, postfx_fx_helpers,
postfx_fx_post, shader_variants, shadowContract, shadows, skinNodeHook, state_profiles, state_sync,
state_txn, statecontract, texalpha, transparency, treeWind, utilitynoise, vehicle_state, zstate

**core (15):** debugmenu_ui, main, main_config, main_ped, menu_presets, menu_rows, menu_sections,
menu_settings, presets, presets_table, presets_vanilla, weather, weather_dir, weather_sun, weather_timecyc

## 4. Top 10 uncovered by risk

Risk = unfixed-leak likelihood (COM/RT/refcount, SEH-stranded resource, stale device object) x blast radius.

| # | File | LOC | Why it ranks | Risk |
|---|---|---|---|---|
| 1 | render/shadowContract.cpp | 3277 | Largest render TU; shadow RT/shader lifetime contract, no report scope | HIGH |
| 2 | render/shadows.cpp | 1403 | Shadow pass depth/texture binds + SEH cleanup unreviewed; sibling sunShadow audited | HIGH |
| 3 | render/pipelinecommon.cpp | 156 | Shared matrix/light upload + `CreateShaders`; highest fan-in, every PBR pipe calls it | HIGH |
| 4 | render/postfx.cpp | 352 | Chain dispatcher + `ReleaseDefaultPoolResources`; open note `s_ivGradePS` not released (leak-audit-postfx-colour-iv.md:77-83) | HIGH |
| 5 | render/state_txn.cpp (+ state_sync 190, state_profiles 426, statecontract 224, zstate 205) | 524 | Explicitly excluded from leak-audit-pipelinestate.md:2; state imbalance = session-lifetime leak | MED-HIGH |
| 6 | core/main_ped.cpp | 625 | Per-frame render callback; only read as sibling contract (leak-audit-chars.md:7) | MED-HIGH |
| 7 | core/main.cpp | 914 | DLL entry, hook install, DETACH teardown policy — referenced everywhere, never audited | MED-HIGH |
| 8 | render/interior_shadows.cpp | 550 | Extra RT/state bracket, shadow family, no owner | MED-HIGH |
| 9 | render/vehicle_state.cpp | 918 | Three-layer state snapshots; read-only in leak-audit-vehicle-render.md:6 | MED |
| 10 | render/PC_GrassRenderer.cpp (+ treeWind 1064, utilitynoise 572) | 1111 | VB/RT ownership on grass path; veg cluster shares no audit | MED |

Next band (11-15): postfx_fx_helpers (191, open `__leave` note leak-audit-postfx-lifecycle.md:107),
postfx_fx_post (289), postfx_colourfilter (398) + postfx_colorcycle (212), env_probe (201),
texalpha (489) + transparency (429).
Low (16+): bld_shadow/bld_variants, shader_variants, motion_fx, skinNodeHook, gta5_mode, and all core
menu/presets/weather TUs (UI/data only), main_config (3578, only ini-hardening.md).

## 5. Status

Docs map complete. 88/130 hardened, 42 uncovered (27 render, 15 core). Top risk cluster:
shadowContract/shadows/interior_shadows, pipelinecommon, postfx, state family, main_ped/main.
