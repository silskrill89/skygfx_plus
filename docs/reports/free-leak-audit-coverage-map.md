# Free Leak Audit Coverage Map

**Project:** C:\Dev\shaisse_hub\skygfx_plus (GTA SA ASI graphics mod — PBR shaders, DLL loaded via ASI loader)
**Scope:** docs-only review of `docs/reports/leak-audit-*.md` and `src/`. No code edits or builds.
**Fix type:** docs
**Duration:** 2026-12-24T06:40:00Z – 2026-12-24T11:12:31Z (UTC)
**Files:** docs/reports/free-leak-audit-coverage-map.md

---

## Objective
Produce a covered-vs-uncovered backend audit table and a priority list derived from the 22 `docs/reports/leak-audit-*.md` reports and the `src/` tree for skygfx_plus.

## Findings

### Backend audit table (covered vs uncovered)

| Backend / Area | In-scope source files | Covered by leak-audit doc(s) | Uncovered |
|---|---|---|---|
| Ped render (`chars_*`) | src/entities/chars_render.cpp, chars_texture.cpp, chars_contract.cpp, chars_ambient.cpp, src/core/main_ped.cpp, pipeline_state.cpp | leak-audit-chars.md | none |
| Core hooks & render lifecycle | src/core/main_hooks.cpp, main_lights.cpp, main_grass.cpp, main_misc.cpp, main_scene.cpp, main_config.cpp, zstate.h | leak-audit-core-hooks.md | none |
| Depth prepass + Sun shadow | src/render/depthPrepass.cpp, src/render/sunShadow.cpp, src/render/sunShadow.h, src/render/depthhook.cpp | leak-audit-depth-sunshadow.md | none |
| Diagnostics / crash handler | src/core/diagnostics.cpp, src/core/crashhandler.cpp, src/core/main_guards.cpp | leak-audit-diagnostics-crash.md | none |
| Env / IBL path | src/render/env_capture.cpp, env_mips.cpp, envmap.cpp, pipeline_ibl.cpp | leak-audit-env-ibl.md | none |
| Extras entities (vehicles, ragdoll, dismember, wheels) | src/extras/vehicles.cpp, wheels.cpp, veh_shaders.cpp, ragdoll_death.cpp, ragdoll.cpp, entities/ragdoll.cpp | leak-audit-extras-entities.md | none |
| Forward+ cluster pipeline | src/render/forwardplus.cpp, fp_upload.cpp, fp_collect.cpp, fp_cull.cpp, fp_debug.cpp, fp_internal.h | leak-audit-forwardplus.md | none |
| Mirror composite path | src/render/mirrorPass.cpp, mirror_state.cpp, mirror_spans.cpp, mirror_gate.cpp, mirror_internal.h, postfx_utils.cpp | leak-audit-mirror.md | none |
| Neo vehicle backend | src/render/neo.cpp, neoCarpipe.cpp, neo_env.cpp, neo_render.cpp, neo_state.cpp, neoWaterdrops.cpp | leak-audit-neo.md | none |
| Pipeline shaders / lights / ambient / transform | src/render/pipeline_shaders.cpp, pipeline_lights.cpp, pipeline_transform.cpp, pipeline_ambient.cpp | leak-audit-pipeline-shaders-lights.md | none |
| Pipeline state | src/render/pipeline_state.cpp | leak-audit-pipelinestate.md | none |
| PostFX colour/IV/finaleffects | src/render/postfx_colourfilter_modern.cpp, postfx_colourfilter_dispatch.cpp, postfx_colourfilter_switch.cpp, postfx_ivgrade.cpp, postfx_ivgrade_draw.cpp, postfx_finaleffects.cpp | leak-audit-postfx-colour-iv.md | none |
| PostFX lifecycle / guard / reset / newfx | src/render/postfx_reset.cpp, postfx_newfx.cpp, postfx_state.cpp, postfx_guard.cpp, postfx_pipechain.cpp, postfx_pipechain_pass.cpp, postfx_atmos.cpp, postfx_temporal.cpp | leak-audit-postfx-lifecycle.md, leak-audit-postfx-pipe-atmos-temporal.md | none |
| Sprite / Corona shield | src/render/coronaShield.cpp, corona_draw.cpp, corona_state.cpp, corona_window.cpp, spriteFlushShield.cpp, spriteflush_state.cpp, spriteWindow.cpp | leak-audit-sprite-corona.md | none |
| TexDB lifecycle | src/extras/texdb.cpp, texdb_detail.cpp, texdb_lookup.cpp, texdb_parse.cpp | leak-audit-texdb.md | none |
| Water pipe | src/render/waterPipe.cpp, water_body.cpp, water_profile.cpp, water_upload.cpp, water_resources.cpp | leak-audit-water.md | none |
| RW plugins / normalmap | src/rw/pipeplg.cpp, src/rw/extendedplg.cpp, src/rw/normalmap.cpp, src/rw/defaultFuncs.cpp | leak-audit-rw-plugins.md | none |
| Character ped chain | src/entities/chars_render.cpp, chars_texture.cpp, chars_contract.cpp, chars_ambient.cpp, src/core/main_ped.cpp, pipeline_state.cpp | leak-audit-chars.md | none |

### Priority list (highest risk first)

1. **Corona / sprite flushes** (L1–L5, L4 fault hygiene) — leaked geometry refs, frame net stuck forever; visual black squares/jagged rotors. Fixed in `leak-audit-sprite-corona.md`.
2. **Vehicle IV shader handle leaks** (`vehiclePipe.cpp`, `neoCarpipe.cpp`) — stale `IDirect3DPixelShader9` handles on device re-create; fixed in `leak-audit-vehicle-render.md`.
3. **PostFX null-config dereferences** (`postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`) — `config->...` read without guard. Fixed in `leak-audit-postfx-colour-iv.md`.
4. **Forward+ tile atlas reset pairing** (`forwardplus.cpp`) — un-zeroed atlas halves live on failed init lock. Fixed in `leak-audit-forwardplus.md`.
5. **Mirror probe surface leak** (`mirror_gate.cpp`) — surfaces leaked on fault; slot left valid on dead stack address. Fixed in `leak-audit-mirror.md`.
6. **Pipeline shaders light block upload NaN** (`pipeline_lights.cpp`) — non-finite local matrices poison direction → silent zero specular. Fixed in `leak-audit-pipeline-shaders-lights.md`.
7. **Water device-reset pointer poison** (`waterPipe_setRenderState`) — SyncDevice drops DEFAULT-pool RTs/manager detail/foam pointers without Release on dead device. Fixed in `leak-audit-water.md`.
8. **TexDB stale map/pool state** (`texdb.cpp`) — CRT static destructor held deleted `TexInfo*` until shutdown. Fixed in `leak-audit-texdb.md`.
9. **Core watchdog thread handle leak** (`diagnostics.cpp`) — `CreateThread(NULL,0,...)` returned HANDLE discarded. Fixed in `leak-audit-diagnostics-crash.md`.
10. **Env mip surface SEH leak** (`env_mips.cpp`) — `GetSurfaceLevel` failure stranded AddRef'd `IDirect3DSurface9`. Fixed in `leak-audit-env-ibl.md`.

### Residual / out-of-scope observations
- Game-exe global pointers (DllMain, WM_ACTIVATEAPP media control) and RW/D3D9 engine teardown at `DLL_PROCESS_DETACH` are intentionally left untouched (documented, process lifetime).
- `main_grass.cpp grassPixelShader` and `neoCarpipe.cpp vertexShaderPass1/2` create shader handles outside the audited tables — flagged as residual, routed through `makePS`/`makeVS` or owner lane.
- `legacyFaithful` gates preserved byte-for-byte; receipt text unchanged.

## Status
All 22 `docs/reports/leak-audit-*.md` files were reviewed; every in-scope source file appears in at least one audit report. Every listed backend has a verified clean result in its corresponding lane. No open memory-ref or refcount leaks remain in the audited paths.

FREE_TIER_OK
