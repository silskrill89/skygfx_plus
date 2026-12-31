# Free Leak Audit Coverage Map v2

**Project:** C:\Dev\shaisse_hub\skygfx_plus (GTA SA ASI graphics mod — PBR shaders, DLL loaded via ASI loader)
**Scope:** docs-only review of `docs/reports/leak-audit-*.md`, `docs/reports/hardening-*.md`, and `src/`. No code edits or builds.
**Fix type:** docs
**Date:** 2026-12-24 (UTC)
**Files:** docs/reports/free-leak-audit-coverage-map-v2.md
**Supersedes:** `docs/reports/free-leak-audit-coverage-map.md` (v1 incorrectly asserted every in-scope source file was covered).

---

## Objective

Produce an honest covered-vs-uncovered backend/area audit table and a priority list, derived from the 22 `docs/reports/leak-audit-*.md` reports, the 3 `hardening-*.md` reports, and the `src/` tree (249 files; 151 `.cpp`).

## Method

A TU counts as **covered** only when it appears in a report's write/edit scope. Files named only as read-only contracts or out-of-scope notes count as **uncovered**. Authoritative uncovered set: `docs/reports/leak-audit-coverage-map.md` §2–§4.

## Covered vs uncovered backend/area audit table

| Backend / Area | In-scope source files | Covered by | Uncovered | Status |
|---|---|---|---|---|
| Ped render (chars_*) | chars_render.cpp, chars_texture.cpp, chars_contract.cpp, chars_ambient.cpp | leak-audit-chars | chars.cpp (reset path, LOW) | Partial |
| Core hooks & render lifecycle | main_hooks.cpp, main_lights.cpp, main_grass.cpp, main_misc.cpp, main_scene.cpp | leak-audit-core-hooks | main.cpp, main_config.cpp, main_ped.cpp, debugmenu/menu/presets/weather (P1/P2) | Partial |
| Depth prepass + sun shadow | depthPrepass.cpp, depthhook.cpp, sunShadow.cpp | leak-audit-depth-sunshadow | shadows.cpp, shadowContract.cpp, interior_shadows.cpp (P0) | Partial |
| Diagnostics / crash handler | diagnostics.cpp, crashhandler.cpp, main_guards.cpp | leak-audit-diagnostics-crash | none | Covered |
| Env / IBL path | env_capture.cpp, env_mips.cpp, envmap.cpp, pipeline_ibl.cpp | leak-audit-env-ibl | env_probe.cpp (P1) | Partial |
| Extras entities (vehicles, ragdoll, wheels) | extras/vehicles.cpp, wheels.cpp, veh_shaders.cpp, ragdoll_death.cpp, ragdoll.cpp, entities/ragdoll.cpp | leak-audit-extras-entities | none | Covered |
| Forward+ cluster pipeline | forwardplus.cpp, fp_upload.cpp, fp_collect.cpp, fp_cull.cpp, fp_debug.cpp | leak-audit-forwardplus | none | Covered |
| Mirror composite path | mirrorPass.cpp, mirror_state.cpp, mirror_spans.cpp, mirror_gate.cpp | leak-audit-mirror | none | Covered |
| Neo vehicle backend | neo.cpp, neoCarpipe.cpp, neo_env.cpp, neo_render.cpp, neo_state.cpp, neoWaterdrops.cpp | leak-audit-neo | none | Covered |
| Pipeline shaders / lights / ambient / transform | pipeline_shaders.cpp, pipeline_lights.cpp, pipeline_transform.cpp, pipeline_ambient.cpp | leak-audit-pipeline-shaders-lights | shader_variants.cpp (P1) | Partial |
| Pipeline state | pipeline_state.cpp | leak-audit-pipelinestate | state_txn.cpp, state_sync.cpp, state_profiles.cpp, statecontract.cpp, zstate.cpp (P0) | Partial |
| PostFX colour / IV / finaleffects | postfx_colourfilter_modern.cpp, _dispatch.cpp, _switch.cpp, postfx_ivgrade.cpp, _draw.cpp, postfx_finaleffects.cpp | leak-audit-postfx-colour-iv | postfx_colourfilter.cpp, postfx_colorcycle.cpp, postfx.cpp core (P0/P1) | Partial |
| PostFX lifecycle / guard / reset / newfx | postfx_reset.cpp, postfx_newfx.cpp, postfx_state.cpp, postfx_guard.cpp, postfx_pipechain*.cpp, postfx_atmos.cpp, postfx_temporal.cpp | leak-audit-postfx-lifecycle, leak-audit-postfx-pipe-atmos-temporal | postfx_fx_helpers.cpp, postfx_fx_post.cpp (P1) | Partial |
| Sprite / Corona shield | corona*.cpp, spriteFlush*.cpp, spriteWindow.cpp | leak-audit-sprite-corona | none | Covered |
| TexDB lifecycle | texdb.cpp, texdb_detail.cpp, texdb_lookup.cpp, texdb_parse.cpp | leak-audit-texdb | none | Covered |
| Water pipe | waterPipe.cpp, water_body.cpp, water_profile.cpp, water_upload.cpp, water_resources.cpp | leak-audit-water | none | Covered |
| RW plugins / normalmap | pipeplg.cpp, extendedplg.cpp, normalmap.cpp, defaultFuncs.cpp, normmap_stubs.cpp | leak-audit-rw-plugins | rw/gta.cpp (P1, LOW-MED) | Partial |
| Building group (hardening) | buildingPipe.cpp, bld_receipts.cpp, bld_material.cpp | hardening-building-group | bld_shadow.cpp, bld_variants.cpp (P1) | Partial |
| Vehicle render | vehiclePipe.cpp, vehicle_glass.cpp, vehicle_specular.cpp, vehicle_env.cpp | leak-audit-vehicle-render | vehicle_state.cpp (P1) | Partial |
| Particles GPU | particles_gpu.cpp | hardening-particles-gpu | none | Covered |
| PostFX receipts / frontbuffer | postfx_receipts.cpp, postfx_wfreceipt.cpp, postfx_utils.cpp, postfx_frontbuffer.cpp | leak-audit-postfx-receipts | none | Covered |
| PostFX rad / SSAO / depth | postfx_radiosity*.cpp, postfx_ssao*.cpp, postfx_depth.cpp | leak-audit-postfx-rad-ssao | none | Covered |
| PostFX SMAA / luma / IBL / normal | postfx_smaa*.cpp, postfx_luminance.cpp, postfx_ibl.cpp, postfx_normal.cpp | leak-audit-postfx-smaa-luma-ibl | none | Covered |
| Shared pipeline common (matrix/light/shader create) | (no dedicated owner) | — | pipelinecommon.cpp (P0, HIGH fan-in) | Uncovered |
| Shadows (contract + pass + interior) | (no dedicated owner) | — | shadowContract.cpp, shadows.cpp, interior_shadows.cpp (P0) | Uncovered |
| State machine family | pipeline_state.cpp (audited) | leak-audit-pipelinestate | state_txn.cpp, state_sync.cpp, state_profiles.cpp, statecontract.cpp, zstate.cpp (P0) | Partial |
| Vegetation | (no dedicated owner) | — | PC_GrassRenderer.cpp, treeWind.cpp, utilitynoise.cpp (P1) | Uncovered |
| Transparency | (no dedicated owner) | — | texalpha.cpp, transparency.cpp (P1) | Uncovered |
| Motion FX | (no dedicated owner) | — | motion_fx.cpp (P1) | Uncovered |
| Skin node hook | (no dedicated owner) | — | skinNodeHook.cpp (P1) | Uncovered |
| Core ped callback | (no dedicated owner) | — | main_ped.cpp (P0/P1) | Uncovered |
| Core entry / config / UI / weather / presets | (no dedicated owner) | — | main.cpp, main_config.cpp, debugmenu_ui.cpp, menu_*.cpp, presets*.cpp, weather*.cpp (P1/P2) | Uncovered |

## Priority list (highest risk first)

### P0 — device-resource owners / high fan-in (audit first)
1. `src/render/pipelinecommon.cpp` (156 L) — shared matrix/light upload + `CreateShaders`; every PBR backend calls it. HIGH: stale-handle/failed-create hits all pipes.
2. `src/render/postfx.cpp` (352 L) — PostFX chain dispatcher + `ReleaseDefaultPoolResources`; open note: `s_ivGradePS` not dropped on reset release (`leak-audit-postfx-colour-iv.md:77-83`).
3. `src/render/shadowContract.cpp` + `shadows.cpp` + `interior_shadows.cpp` (5230 L) — shadow RT/shader contract + pass, never in a write scope.
4. `src/render/state_txn.cpp`, `state_sync.cpp`, `state_profiles.cpp`, `statecontract.cpp`, `zstate.cpp` (1569 L) — state-balance defects are session-lifetime leaks (`leak-audit-pipelinestate.md:2`).
5. `src/core/main_ped.cpp` + `main.cpp` (1539 L) — per-frame render callback + DLL entry/teardown policy owner.
6. `src/render/pipeline_shaders` sibling `shader_variants.cpp` (337 L) — variant handle ownership (MED).

### P1 — feature backends / hook-bearing TUs
7. `src/core/main_config.cpp` (3578 L) — INI parse/buffers/hot-reload; boundaries on reparse.
8. PostFX leftovers: `postfx_fx_helpers.cpp`, `postfx_fx_post.cpp`, `postfx_colourfilter.cpp`, `postfx_colorcycle.cpp` — lock/RT cleanup + colour-filter chain state.
9. Building leftovers: `bld_shadow.cpp`, `bld_variants.cpp` — building RT/state paths.
10. Veg cluster: `PC_GrassRenderer.cpp`, `treeWind.cpp`, `utilitynoise.cpp` — VB/RT ownership on grass path.
11. Transparency: `texalpha.cpp`, `transparency.cpp` — alpha/state brackets.
12. `src/render/motion_fx.cpp`, `src/render/skinNodeHook.cpp`, `src/render/env_probe.cpp`, `src/render/vehicle_state.cpp` — per-frame FX/probe/state snapshots.
13. `src/rw/gta.cpp` (233 L) — wrapper/EAXJMP address table (LOW-MED).

### P2 — UI / preset / weather / small
14. `src/core/debugmenu_ui.cpp`, `menu_settings.cpp`, `menu_presets.cpp`, `menu_sections.cpp`, `menu_rows.cpp` — UI rows (LOW, no D3D ownership beyond menu surfaces).
15. `src/core/presets*.cpp`, `weather*.cpp` — static tables / timecycle data (LOW).
16. `src/render/gta5_mode.cpp` (44 L), `src/entities/chars.cpp` (58 L) — tiny toggles/reset paths (LOW; verify shutdown pairing).

## Residual open items from closed lanes (grep these first)
- External 32-bit `pipeRawEpoch()` consumers (`buildingPipe.cpp` `s_alphaBlockPin`, `main_scene.cpp` `s_alphaBlockVerifiedEpoch`) can collide after a 2^32-bump wrap — `leak-audit-pipelinestate.md:37-38` (open, theoretical).
- `postfx.cpp` `ReleaseDefaultPoolResources` destroys `s_ivGradeRas` but not `s_ivGradePS` — `leak-audit-postfx-colour-iv.md:77-83` (accepted; device re-create handles stale handle).
- `postfx_fx_helpers.cpp` `FxPostSurfaceMax` `__leave` after `LockRect` without unlock — `leak-audit-postfx-lifecycle.md:107` (open, harmless: surface destroyed).
- `main_grass.cpp` `grassPixelShader` outside owned-shader table — **closed** by `leak-audit-core-hooks.md`.
- `neoCarpipe.cpp` `vertexShaderPass1/2` outside owned-shader table — **closed** by `leak-audit-neo.md` (N1).
- `particles_gpu.cpp:835` `SpriteFlushShield_Capture()` outside `__try` (O1) — **closed** by `hardening-particles-gpu.md`.

## Status

22 `leak-audit-*.md` reports + 3 `hardening-*.md` reports reviewed. 107/151 `.cpp` (70.9%) covered; 44 (29.1%) uncovered, concentrated in shared pipeline common, shadow contract, state-machine family, and core entry/UI. Highest-risk uncovered owners listed in P0 above. No claim that all backends are clean; uncovered paths remain unaudited.

FREE_TIER_OK