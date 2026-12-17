# Staged Alpha & Visual Resolution Plan (2026-12-17)

Source audit: `docs/plans/2026-12-17-sa-screenshot-alpha-audit.md`
Repo: `E:\dev(dave)\skygfx_plus_expIV` (branch `very-experimental`)
Goal: close A1-A12 one stage at a time, with zero regressions to PS2 / Xbox / GTA:IV / Mobile / NEO / legacy CAR_ENV / building paths and every toggle.

## Rules (apply to every stage)

1. One stage per build wave. Build: `python tools/fast_build.py --shaders` then `python tools/fast_build.py --fastest`, then `--verify-embed`.
2. Never cross off an issue without: fresh screenshot, matching log receipt, and a toggle sweep (PBR, PS2, Xbox, NEO, legacy, Modern off/on).
3. Log first, change second: add a receipt for the layer that is actually wrong before editing shared state.
4. Keep L1 (RW) / L2 (driver) / L3 (raw device) state in sync through named helpers; no ad-hoc raw address calls at call sites.
5. Keep existing shader fallbacks and conservative clamps; no removal of fallback paths.
6. Never launch the game from tooling. User captures screenshots/logs.
7. No commits unless the user explicitly asks.

## Stage map

| Stage | Name | Issues closed | Key files |
|---|---|---|---|
| S0 | Baseline + rollback anchor | - | git diff snapshot, current log/screenshot set |
| S1 | Receipts + decal/material identification | diagnostics for A2/A3/A9 | `src/skygfx.h`, `vehiclePipe.cpp`, `buildingPipe.cpp`, `texalpha.cpp` |
| S2 | Modern PBR paint/glass reflection gate | A4, A9 | `shaders/ps/VehiclePBR_Modern.hlsl`, `Glass_Vehicle.hlsl`, `vehiclePipe.cpp` |
| S3 | Single AlphaContract + default-pipe baseline | A1 | `src/render/render_callbacks.cpp`, new `src/render/alpha_contract.h/.cpp` |
| S4 | TexAlpha v2 sticky + semantic overrides | A2, A3, A5 | `src/render/texalpha.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp` |
| S5 | Faded / vertex-alpha / garage slab invariants | A6 | `buildingPipe.cpp`, `render_callbacks.cpp`, `rw_fixes.cpp` |
| S6 | Sprite / TempBuffer / Corona authority | A8, A10 | `rw_fixes.cpp`, corona/sprite code |
| S7 | Historical corruption regression sweep | A7 | log + screenshot verification |
| S8 | Light/lens polish + taillight classification | A10, A12 | `veh_shaders.cpp`, `vehiclePipe.cpp`, `Glass_Vehicle.hlsl` |
| S9 | Pause/HUD/menu integrity | A11 | `debugmenu_ui.cpp`, menu hooks |
| S10 | Performance + pipeline parity sweep | parity | `envmap.cpp`, `waterPipe.cpp`, pipe callbacks |
| S11 | Cleanup, docs, permanent cross-off | all | this doc + audit doc |

## Stage details and acceptance gates

### S0 - Baseline and rollback anchor
- Capture current `git status --short` and `git diff --stat`; store build size/hash of `skygfx.asi` and last log name/timestamp.
- Keep untouched backup build path outside deploy dir if a stage regresses.
- Gate: current working tree state is known and restorable.

### S1 - Receipts + decal/material identification
- Widen/confirm `[VehEnv]` receipt: log `s1` desired D3D ptr, device ptr, match flag, env texture pointer, env scale, and first opaque/glass draw frame.
- Add one-shot `[TexAlphaDiag]` for road/decal/foliage materials: texture name, alpha channel flags, material alpha, vertex alpha, texalpha class/reason; include material and atomic names for road decals (A2) and wire/fence meshes (A3).
- Add `[TexDefsMissing]` unique summary for LOD TXD misses so missing textures are distinguished from wrong alpha.
- Gate: next run gives exact texture names/elements for A2/A3 and `[VehEnv] s1 match=1` for A9.

### S2 - Modern PBR paint/glass reflection gate
- Verify env capture readback (centre/corners non-zero), reflectionTex creation/raster, and s1 binding through `vehEnvBindTexture`.
- Keep perspective env sample + sky backface fallback; ensure env term visibly contributes on white/dark paint and glass at day and night.
- Check `Glass_Vehicle`: window reflection, alpha range, pale base only for tinted glass; never pitch black.
- Keep building viewRot upload untouched; vehicle viewRot columns verified.
- Gate: screenshots show sky/road reflection on paint and glass; `[VehEnv]` receipt; no regression to legacy CAR_ENV/NEO pass.

### S3 - Single AlphaContract + default-pipe baseline
- Create one `AlphaContract` resolver returning canonical blend/depth/alpha-test fields for world opaque, cutout, faded, additive, glass, sprite.
- Make `render_callbacks.cpp` default pipeline (props, pickups, interiors) resolve through it; remove contradictory pre-seed/exit overrides that fight per-draw material state.
- Fix A1 yellow mission marker cone: verify marker is drawn through default/marker path with correct blend/alpha-test/cull; log marker draw state and texname.
- Keep `PipeEnforceAlphaBaseline` toggle-safe: reapply canonical baseline only at pipe boundaries, never mid-object.
- Gate: interior marker renders correctly; markers/props/pickups do not draw over CJ; no alpha drift in `frame_repair`.

### S4 - TexAlpha v2 sticky + semantic overrides
- Sticky per-texture alpha class cache (no per-frame recompute drift).
- Add semantic rules/overrides for: road decal/splatter textures (A2), wire/fence/chain-link cutout textures (A3), vegetation cards/cones/trunks (A5), LOD roads (`roadcoast*_lod`).
- Preserve cutout ZWRITE TRUE + alpha-test GE; faded textures use blend ON, ZWRITE FALSE; never treat black-RGB alpha-cutout texel as opaque black.
- Gate: Grove road decals and fences are transparent/cutout correctly; trees do not pop into black/white; no glass/vehicle regressions.

### S5 - Faded / vertex-alpha / garage slab invariants
- Fix A6 translucent grey garage slab: identify mesh/texture in log, verify FADED vs CUTOUT, vertex alpha handling, ZWRITE parking/restore in building loop.
- Audit BldZW parking path so one mesh cannot leave blend/zwrite state for the next.
- Gate: garage opening looks correct from in/out; `metpat64shadow`-class faded surfaces unchanged; no floating slabs.

### S6 - Sprite / TempBuffer / Corona authority
- Unify `TempBuffer`/Im2D/sprite draw state under one authority; stop `frame_repair` from needing to re-pin ALPHABLEND OFF.
- Fix corona pool counter repair (-5/-7 mismatch) so active count stays consistent.
- Force additive only for real glow-family batches; do not leak into other sprite batches.
- Night test for distant light halos (A8/A10) and pause/HUD (A11).
- Gate: no black halo quads at night, no counter mismatch warnings, sprite batches leave canonical state.

### S7 - Historical corruption regression sweep
- Verify A7 whiteout/rainbow/channel-shred/floating-slab classes from Dec 5/10 do not return after S2-S6.
- Check unique log tags: texture flush skips, render target mismatches, NaN signs, frame repair.
- Gate: multi-mode day/night run has zero whiteout/rainbow/huge slab events.

### S8 - Light/lens polish + taillight classification
- Replace texture-name-only `vehiclelights*` headlight forcing with front/rear-aware classification (or per-texel color/tint path) so tail red and head warm tint both work.
- Keep opaque lens render state + textured lens color + clearcoat layers on top; no see-through tails.
- Gate: screenshots of front and rear lamps in day/night; red rear octagons preserved; no glassy see-through tail.

### S9 - Pause/HUD/menu integrity
- Verify menu strings/skins and no HUD corruption after alpha changes; check Dec 14 issues do not return.
- Gate: pause + menu + HUD screenshots clean.

### S10 - Performance + pipeline parity sweep
- Keep alternate-frame env span/water reflection optimizations; verify no stale env/water after toggle.
- Sweep every pipeline: PBR, PS2, Xbox, GTAIV, Mobile, NEO, legacy CAR_ENV, legacy CAR_SPEC, building variants.
- Gate: all modes render, no crash, log errors clean.

### S11 - Cleanup and cross-off
- Update `docs/plans/2026-12-17-sa-screenshot-alpha-audit.md` cross-off matrix with dated evidence.
- Remove temporary heavy diagnostics after receipts confirm fixes; keep lightweight summaries.
- Gate: final build + verify-embed + doc cross-off complete.

## Issue cross-off matrix

| ID | Issue | Stage | Status | Evidence |
|---|---|---|---|---|
| A1 | Giant yellow mission marker cone | S3 | OPEN | 18:22 fGUCC6f4eB |
| A2 | Black road decals/blotches | S1/S4 | OPEN | 19:56 AxDb4II1Vo, fevac5nh9I, E3lvFn4GVR |
| A3 | Black diagonal wire/fence bands | S1/S4 | OPEN | E3lvFn4GVR |
| A4 | Flat opaque pale windshields | S2 | IN VERIFY | Glass shader deployed 19:5x |
| A5 | Trees black cones / dead / pop | S4 | OPEN | Dec screenshots |
| A6 | Garage translucent grey slab / floating slabs | S5 | OPEN | 1boTR8U8ev, historical Dec 4-5 |
| A7 | Whiteout / rainbow / channel shred | S7 | HISTORICAL | Dec 5-10; verify no return |
| A8 | Night black/mosaic sky / halos | S6 | OPEN-LAST | 17:57 Ojpybax8qQ, IFgQHQRdWk |
| A9 | Modern PBR reflections missing | S2 | IN VERIFY | env shader fix deployed 19:5x |
| A10 | Rear lamp see-through / lens | S2/S8 | PARTIAL | red octagons visible 19:56 AlzUKwZN6y |
| A11 | Pause/HUD corruption | S9 | OPEN-LAST | Dec14 ExD2MMgMzG |
| A12 | Traffic light housings | - | NOT A BUG | vanilla SA meshes |
