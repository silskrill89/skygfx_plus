# Leak / hardening audit — coverage map

Date: 2026-12-24 (UTC)
Purpose: single map of which subsystems/TUs have a completed leak+hardening audit
(`docs/reports/leak-audit-*.md`, `docs/reports/hardening-*.md`) and which are
still uncovered, so the next wave can be sliced without duplicate work.

Sources scanned: all `docs/reports/leak-audit-*.md` (22) and
`docs/reports/hardening-*.md` (3) = **25 audit reports**, cross-checked against
`src/**/*.cpp|*.h` (249 files).

Method: a TU counts as **covered** only when it appears in the report's write
scope (the lane that audited and edited it). Files named only as read-only
contracts / out-of-scope notes count as **uncovered** and are listed in the
"reviewed only" column.

## 1. Headline counts

| Metric | Count |
|---|---|
| Source files under `src/` (cpp+h) | 249 |
| `src/**/*.cpp` total | 151 |
| `.cpp` with a completed leak/hardening audit | **107** (70.9%) |
| `.cpp` uncovered | **44** (29.1%) |
| Audit reports | 25 (22 leak-audit, 3 hardening) |
| Headers with declared contracts verified in a report | ~30 (non-owning; not a separate metric) |

## 2. Coverage by subsystem (`.cpp` only)

| Subsystem | `.cpp` | Covered | Uncovered | Reports |
|---|---|---|---|---|
| `src/core` | 23 | 8 | 15 | leak-audit-core-hooks, leak-audit-diagnostics-crash |
| `src/entities` | 6 | 5 | 1 | leak-audit-chars, leak-audit-extras-entities |
| `src/extras` | 9 | 9 | 0 | leak-audit-extras-entities, leak-audit-texdb |
| `src/render` | 107 | 80 | 27 | 18 reports (see §3) |
| `src/rw` | 6 | 5 | 1 | leak-audit-rw-plugins |
| **Total** | **151** | **107** | **44** | |

### 2.1 Core

| Covered | Report |
|---|---|
| `src/core/main_scene.cpp`, `main_hooks.cpp`, `main_misc.cpp`, `main_lights.cpp`, `main_grass.cpp` | leak-audit-core-hooks |
| `src/core/diagnostics.cpp`, `crashhandler.cpp`, `main_guards.cpp` | leak-audit-diagnostics-crash |

### 2.2 Entities / extras

| Covered | Report |
|---|---|
| `src/entities/chars_render.cpp`, `chars_texture.cpp`, `chars_contract.cpp`, `chars_ambient.cpp` | leak-audit-chars |
| `src/entities/ragdoll.cpp`, `src/extras/dismember.cpp`, `ragdoll_death.cpp`, `vehicles.cpp`, `wheels.cpp`, `veh_shaders.cpp` | leak-audit-extras-entities |
| `src/extras/texdb.cpp`, `texdb_detail.cpp`, `texdb_lookup.cpp`, `texdb_parse.cpp` | leak-audit-texdb |

### 2.3 Render

| Covered | Report |
|---|---|
| `pipeline_state.cpp` | leak-audit-pipelinestate |
| `pipeline_shaders.cpp`, `pipeline_lights.cpp`, `pipeline_transform.cpp`, `pipeline_ambient.cpp` | leak-audit-pipeline-shaders-lights |
| `depthPrepass.cpp`, `depthhook.cpp`, `sunShadow.cpp` | leak-audit-depth-sunshadow |
| `coronaShield.cpp`, `corona_draw.cpp`, `corona_state.cpp`, `corona_window.cpp`, `spriteFlushShield.cpp`, `spriteflush_consensus.cpp`, `spriteflush_state.cpp`, `spriteflush_camera.cpp`, `spriteWindow.cpp` | leak-audit-sprite-corona |
| `particles_gpu.cpp` | hardening-particles-gpu |
| `neo.cpp`, `neoCarpipe.cpp`, `neo_env.cpp`, `neo_render.cpp`, `neo_state.cpp`, `neoWaterdrops.cpp` | leak-audit-neo |
| `vehiclePipe.cpp`, `vehicle_glass.cpp`, `vehicle_specular.cpp`, `vehicle_env.cpp` | leak-audit-vehicle-render |
| `buildingPipe.cpp`, `bld_receipts.cpp`, `bld_material.cpp` | hardening-building-group |
| `waterPipe.cpp`, `water_body.cpp`, `water_profile.cpp`, `water_upload.cpp`, `water_resources.cpp` | leak-audit-water |
| `env_capture.cpp`, `env_mips.cpp`, `envmap.cpp`, `pipeline_ibl.cpp` | leak-audit-env-ibl |
| `forwardplus.cpp`, `fp_upload.cpp`, `fp_collect.cpp`, `fp_cull.cpp`, `fp_debug.cpp` | leak-audit-forwardplus |
| `mirrorPass.cpp`, `mirror_state.cpp`, `mirror_spans.cpp`, `mirror_gate.cpp` | leak-audit-mirror |
| `postfx_receipts.cpp`, `postfx_wfreceipt.cpp`, `postfx_utils.cpp`, `postfx_frontbuffer.cpp` | leak-audit-postfx-receipts |
| `postfx_reset.cpp`, `postfx_newfx.cpp`, `postfx_state.cpp`, `postfx_guard.cpp` | leak-audit-postfx-lifecycle |
| `postfx_fx_passes.cpp` | hardening-postfx-fx-passes |
| `postfx_pipechain.cpp`, `postfx_pipechain_pass.cpp`, `postfx_atmos.cpp`, `postfx_temporal.cpp` | leak-audit-postfx-pipe-atmos-temporal |
| `postfx_radiosity.cpp`, `postfx_radiosity_body.cpp`, `postfx_radiosity_vcs.cpp`, `postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`, `postfx_depth.cpp` | leak-audit-postfx-rad-ssao |
| `postfx_smaa.cpp`, `postfx_smaa_init.cpp`, `postfx_smaa_pass.cpp`, `postfx_luminance.cpp`, `postfx_ibl.cpp`, `postfx_normal.cpp` | leak-audit-postfx-smaa-luma-ibl |
| `postfx_colourfilter_modern.cpp`, `postfx_colourfilter_dispatch.cpp`, `postfx_colourfilter_switch.cpp`, `postfx_ivgrade.cpp`, `postfx_ivgrade_draw.cpp`, `postfx_finaleffects.cpp` | leak-audit-postfx-colour-iv |

### 2.4 RW

| Covered | Report |
|---|---|
| `src/rw/pipeplg.cpp`, `extendedplg.cpp`, `normalmap.cpp`, `defaultFuncs.cpp`, `normmap_stubs.cpp` | leak-audit-rw-plugins |

## 3. Uncovered `.cpp` — prioritized

Risk = likelihood of an unfixed leak (COM/RT/refcount, SEH-stranded resource,
stale device object) × blast radius (fan-in, per-frame vs one-shot).

### P0 — device-resource owners / high fan-in, audit first

| # | File | LOC | Owner scope | Why | Likely risk |
|---|---|---|---|---|---|
| 1 | `src/render/pipelinecommon.cpp` | 156 | render core | Shared matrix/light upload + `CreateShaders` home; every PBR backend calls it. Small file, huge fan-in. | HIGH — shader/device lifetime and constant-cache owners live here; a stale-handle or failed-create path hits all pipes at once. |
| 2 | `src/render/postfx.cpp` | 352 | postfx core | PostFX chain dispatcher + `ReleaseDefaultPoolResources`. Colour-IV lane explicitly left an open note here (`s_ivGradePS` not dropped in reset release, `docs/reports/leak-audit-postfx-colour-iv.md:77-83`). | HIGH — reset/re-create release path for pooled PostFX resources. |
| 3 | `src/render/shadowContract.cpp` | 3277 | shadows | Largest render TU; contract/lifetime of shadow resources, never in a write scope. | HIGH — big surface, per-frame, owns RT/shader decisions. |
| 4 | `src/render/shadows.cpp` | 1403 | shadows | Shadow pass; sibling of `sunShadow.cpp` (audited) but itself untouched. | HIGH — depth/texture bind + SEH cleanup not reviewed. |
| 5 | `src/render/interior_shadows.cpp` | 550 | shadows | Interior shadow path; no report. | MED-HIGH — extra RT/state bracket. |
| 6 | `src/render/state_txn.cpp`, `state_sync.cpp`, `state_profiles.cpp`, `statecontract.cpp`, `zstate.cpp` | 524/190/426/224/205 | state machine | `pipeline_state.cpp` was audited; its 5 sibling state TUs were explicitly **not** (`docs/reports/leak-audit-pipelinestate.md:2`: "no edits to state_txn/state_sync/statecontract/state_profiles"). | MED-HIGH — state-balance defects are session-lifetime leaks. |
| 7 | `src/core/main_ped.cpp` | 625 | core ped callback | Read as a sibling contract in `leak-audit-chars.md:7`, never audited itself. | MED-HIGH — render callback, per-frame state pair. |
| 8 | `src/core/main.cpp` | 914 | core entry | DLL entry, hook install, `DLL_PROCESS_DETACH` policy — referenced by nearly every report (e.g. `leak-audit-neo.md` residual note) but never audited. | MED-HIGH — teardown/handle policy owner. |

### P1 — feature backends / hook-bearing TUs

| # | File | LOC | Owner scope | Why | Likely risk |
|---|---|---|---|---|---|
| 9 | `src/core/main_config.cpp` | 3578 | core config | Largest core TU; INI parse/buffers, hot-reload. Only in `ini-hardening.md` (config-focused), not a leak audit. | MED — boundaries/alloc on reparse; no D3D. |
| 10 | `src/render/postfx_fx_helpers.cpp` | 191 | postfx fx | Out-of-scope note in `leak-audit-postfx-lifecycle.md:107`: `FxPostSurfaceMax` skips `UnlockRect` on `__leave`. | MED — lock/RT cleanup. |
| 11 | `src/render/postfx_fx_post.cpp` | 289 | postfx fx | Bloom/CA/grain/FXAA3 callers; only referenced by `hardening-postfx-fx-passes.md:75`. | MED — RT acquire/release per frame. |
| 12 | `src/render/postfx_colourfilter.cpp`, `postfx_colorcycle.cpp` | 398/212 | postfx colour | Sibling of the audited `postfx_colourfilter_*` trio; not in the colour-iv write scope. | MED — colour-filter chain state/reset. |
| 13 | `src/render/bld_shadow.cpp`, `bld_variants.cpp` | 219/463 | building group | Building group lane covered `bld_receipts`/`bld_material` only (`hardening-building-group.md`). | MED — building RT/state paths. |
| 14 | `src/render/motion_fx.cpp` | 502 | motion | No report. | MED — per-frame FX state. |
| 15 | `src/render/env_probe.cpp` | 201 | env/IBL | `env_capture`/`env_mips`/`envmap` audited, `env_probe` not. | MED — probe RT lifetime. |
| 16 | `src/render/vehicle_state.cpp` | 913 | vehicle | Read-only in `leak-audit-vehicle-render.md:6`; never in a write scope. | MED — three-layer state snapshots. |
| 17 | `src/render/texalpha.cpp`, `transparency.cpp` | 489/429 | transparency | No report. | MED — alpha/state brackets. |
| 18 | `src/render/PC_GrassRenderer.cpp`, `treeWind.cpp`, `utilitynoise.cpp` | 1111/1064/572 | vegetation | Veg shares no leak audit; `main_grass.cpp` was covered by core-hooks instead. | MED — VB/RT ownership on grass path. |
| 19 | `src/render/skinNodeHook.cpp` | 413 | hooks | Hook-bearing (skin node), no report. | MED — hook/trampoline + state. |
| 20 | `src/render/shader_variants.cpp` | 337 | shaders | Sibling of `pipeline_shaders.cpp`; owned-slot table is the `pipeline_shaders` one, variants not reviewed. | MED — variant handle ownership. |
| 21 | `src/rw/gta.cpp` | 233 | rw wrappers | Wrapper/EAXJMP declarations; inspected only incidentally (`leak-audit-rw-plugins.md:42`). | LOW-MED — no alloc, address-table only. |

### P2 — UI / preset / weather / small

| # | File | LOC | Owner scope | Why | Likely risk |
|---|---|---|---|---|---|
| 22 | `src/core/debugmenu_ui.cpp` | 1935 | menu | Read-only contract in `leak-audit-postfx-lifecycle.md:6`. | LOW — ImGui-style UI, no D3D resource ownership beyond menu surfaces. |
| 23 | `src/core/menu_settings.cpp`, `menu_presets.cpp`, `menu_sections.cpp`, `menu_rows.cpp` | 2322/1222/780/696 | menu | No report. | LOW — data/UI rows. |
| 24 | `src/core/presets.cpp`, `presets_table.cpp`, `presets_vanilla.cpp` | 151/162/237 | presets | No report; `presets` are static tables. | LOW — heap tables only. |
| 25 | `src/core/weather.cpp`, `weather_dir.cpp`, `weather_sun.cpp`, `weather_timecyc.cpp` | 381/125/132/259 | weather | No report. | LOW — data/timecycle, no device calls. |
| 26 | `src/render/gta5_mode.cpp` | 44 | mode toggle | Tiny, no report. | LOW. |
| 27 | `src/entities/chars.cpp` | 58 | entities | Read as reset/shutdown contract in `leak-audit-chars.md:6`, not a write scope. | LOW — small reset path; verify shutdown pairing. |

## 4. Residual open items from closed lanes (grep these first)

| Item | Source | State |
|---|---|---|
| External 32-bit `pipeRawEpoch()` consumers (`buildingPipe.cpp` `s_alphaBlockPin`, `main_scene.cpp` `s_alphaBlockVerifiedEpoch`) can collide after a 2^32-bump wrap | `leak-audit-pipelinestate.md:37-38` | Open, cross-TU, theoretical |
| `postfx.cpp` `ReleaseDefaultPoolResources` destroys `s_ivGradeRas` but not `s_ivGradePS` | `leak-audit-postfx-colour-iv.md:77-83` | Accepted (device re-create handles stale handle) |
| `postfx_fx_helpers.cpp` `FxPostSurfaceMax` `__leave` after `LockRect` without unlock | `leak-audit-postfx-lifecycle.md:107` | Open, harmless (surface destroyed) |
| `main_grass.cpp` `grassPixelShader` outside owned-shader table | `leak-audit-pipeline-shaders-lights.md` residual | **Closed** by `leak-audit-core-hooks.md` (grass PS re-creation leak fixed) |
| `neoCarpipe.cpp` `vertexShaderPass1/2` outside owned-shader table | `leak-audit-pipeline-shaders-lights.md` residual | **Closed** by `leak-audit-neo.md` (N1) |
| `particles_gpu.cpp:835` `SpriteFlushShield_Capture()` outside `__try` (O1) | `leak-audit-sprite-corona.md` O1 | **Closed** by `hardening-particles-gpu.md` (O1) |
| `texdb_detail.cpp` mid-edit transient compile error (O2) | `leak-audit-sprite-corona.md` O2 | Transient, not a leak |

## 5. Shortlist for the next wave

1. `src/render/pipelinecommon.cpp` (P0, 156 L — quick win, highest fan-in)
2. `src/render/postfx.cpp` (P0) — close the `s_ivGradePS` note
3. `src/render/shadowContract.cpp` + `shadows.cpp` + `interior_shadows.cpp` (P0, one lane)
4. state family: `state_txn.cpp`, `state_sync.cpp`, `state_profiles.cpp`, `statecontract.cpp`, `zstate.cpp` (P0, one lane — same idiom as `pipeline_state.cpp`)
5. `src/core/main_ped.cpp` + `main.cpp` (P0/P1)
6. postfx leftovers: `postfx_fx_helpers.cpp`, `postfx_fx_post.cpp`, `postfx_colourfilter.cpp`, `postfx_colorcycle.cpp` (P1, one lane)
7. building leftovers: `bld_shadow.cpp`, `bld_variants.cpp` (P1)
8. veg cluster: `PC_GrassRenderer.cpp`, `treeWind.cpp`, `utilitynoise.cpp` (P1)
