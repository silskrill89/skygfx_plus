# Angel Hardening Gap — Top 10 Uncovered TUs by Risk

Date: 2026-12-25 (UTC)
Scope: docs-only gap analysis. Source: `docs/reports/free-angel-hardening-map.md` (88/130 hardened, 42 uncovered).
No source edits. LOC verified by `wc -l`. Risk = unfixed-leak likelihood (COM/RT/refcount, SEH-stranded
resource, stale device object, state imbalance) x blast radius.

## Ranking

| # | File | LOC | Risk | Hardening needed | Effort |
|---|---|---|---|---|---|
| 1 | `src/render/shadowContract.cpp` | 3277 | **HIGH** | Audit shadow RT + shader lifetime contract: every `IDirect3DTexture9`/depth RT created per device must be tracked and released on `ReleaseDefaultPoolResources`/device reset; SEH-guarded release paths; null-guard all contract getters. No report has ever scoped it. | L (~4-6h) |
| 2 | `src/render/shadows.cpp` | 1403 | **HIGH** | Review shadow pass depth/texture binds: save+restore every stage/state changed; confirm SEH cleanup releases partials; cross-check against audited sibling `sunShadow.cpp` so both shadow paths share one release contract. | M-L (~3-4h) |
| 3 | `src/render/pipelinecommon.cpp` | 156 | **HIGH** | Highest fan-in TU: `CreateShaders` (L325 in postfx caller path) + shared matrix/light upload. Audit shader object ownership on create-failure and device recreation; no partial-init leak; every PBR pipe calls it, so a leak is process-wide. | S-M (~2h) |
| 4 | `src/render/postfx.cpp` | 352 | **HIGH** | Chain dispatcher + `ReleaseDefaultPoolResources` (L137-294). Normalize the release list: every `postfx_*` Release hook must also drop default-pool RTs. Close open note `s_ivGradePS` not released stale handle (leak-audit-postfx-colour-iv.md:77-83, item at :47). | S-M (~2h) |
| 5 | `src/render/state_txn.cpp` (+ state_sync 190, state_profiles 426, statecontract 224, zstate 205) | 524 | **MED-HIGH** | Explicitly excluded from `leak-audit-pipelinestate.md:3` (state_txn/state_sync/statecontract/state_profiles). Audit begin/commit/rollback symmetry: on rollback every captured state must restore; no unbounded growth of txn stack across frames (session-lifetime leak). | M (~3h) |
| 6 | `src/core/main_ped.cpp` | 625 | **MED-HIGH** | Per-frame render callback; never audited (only read as sibling contract, leak-audit-chars.md:7). Audit per-frame allocation, shader/texture one-time init vs device recreation, D3D state save/restore. | M (~2-3h) |
| 7 | `src/core/main.cpp` | 914 | **MED-HIGH** | DLL entry, hook install, DETACH teardown. Audit hook unhook on detach, resource teardown order vs D3D device release, INI-driven pipeline switch (re-init loop leaks shader handles), unmatched allocs. | M (~3h) |
| 8 | `src/render/interior_shadows.cpp` | 550 | **MED-HIGH** | Extra RT/state bracket on shadow family with no owner. Audit depth RT + state bracket symmetry (save/restore on all early-outs, SEH path), confirm release on device change. | M (~2-3h) |
| 9 | `src/render/vehicle_state.cpp` | 918 | **MED** | Three-layer state snapshots; read-only in leak-audit-vehicle-render.md:6. Audit snapshot capture/restore cardinality (equal binds/unbinds) and RT refcount equality on all branches. | M (~2-3h) |
| 10 | `src/render/PC_GrassRenderer.cpp` (+ treeWind 1064, utilitynoise 572) | 1111 | **MED** | VB/RT ownership on grass path; veg cluster shares no audit. Audit dynamic VB create/release on device reset, per-frame buffer reuse (no re-create leak), state restore. | M (~3h) |

## Next band (11-15)

| File | LOC | Note |
|---|---|---|
| `render/postfx_fx_helpers.cpp` | 191 | open `__leave` note (leak-audit-postfx-lifecycle.md:107) |
| `render/postfx_fx_post.cpp` | 289 | FX post pass, no owner |
| `render/postfx_colourfilter.cpp` + `postfx_colorcycle.cpp` | 398 + 212 | sibling to audited colourfilter_modern/dispatch |
| `render/env_probe.cpp` | 201 | env cubemap probe lifetime |
| `render/texalpha.cpp` + `transparency.cpp` | 489 + 429 | texture upload / transparency path |

Low (16+): bld_shadow, bld_variants, shader_variants, motion_fx, skinNodeHook, gta5_mode, all core
menu/presets/weather TUs (UI/data only), main_config (3578, only ini-hardening.md).

## Effort summary

- HIGH (1-4): ~11-14h
- MED-HIGH (5-8): ~10-13h
- MED (9-10): ~5-6h
- Total top-10: ~26-33h

## Status

Gap list complete. Must-do first: shadowContract -> shadows -> pipelinecommon -> postfx
(~11-14h). Then state family, main_ped/main, interior_shadows, vehicle_state, grass.
