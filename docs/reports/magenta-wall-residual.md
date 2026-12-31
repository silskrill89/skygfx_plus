# Magenta-wall residual — receipt correlation and fix

## Scope
`src/render/buildingPipe.cpp`, `src/render/bld_material.cpp`,
`src/render/bld_variants.cpp`, `src/render/bld_receipts.cpp`,
`src/render/bld_receipts.h`, `shaders/buildingPipePS.hlsl`.
Does NOT touch vehiclePipe / sprite / corona. Default behavior and
`legacyFaithful` preserved; all receipts preserved.

## Correlated receipts (run 0608, 06:07:40–06:08:12, skygfx_dbg.log)

| Receipt | GGQcmhwfT3 BADLANDS wall (06:07:46) | wLwDtH6ilP Wasted wall (06:08:10) |
|---|---|---|
| `[WallDepth]` | `gen_chrome` NODEPTH ×1285, `blend(dev=1 src=5 dst=6 \| rw vtx=0)`, `hasAlpha=0`, `ps=buildingPBRPS` — opaque wall running blended | `sjmlaeloda999` ×3 at 06:08:12.280–293, normal state (blend 0, depth on), `ps=buildingPBRPS` |
| `[BldTACRoll]` | `gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1` — TAC_OPAQUE on non-alpha format, ALWAYS forced | — |
| `[BldPbrTex]` / `[BldPbrTexRoll]` | Cap spent at startup; no first-sight proof for gen_chrome/block2_high in window | `sjmlaeloda999` first-sight receipt — no texinfo/format proof logged |
| `[BldTex]` | `@hite` fmt=22 matCol=0,0,0,255 at 06:08:07.152 → material-zero | — |
| `[BldBlack]` | `pipe=pbr why=mat verdict=material-zero tex='@hite'` | `pipe=pbr @hite material-zero` (06:07:58.953) |
| `[TexDbMiss]` | `ws_dudelogo pbr:no_texinfo` at 06:07:41.955 and **06:07:46.959** (shot instant) → `fallback=faketexinfo` | `roadsback01_LA` at 06:08:11.957 |

## Layer-3 device state desync — already fixed

`buildingPipe_setVertexAlpha()` (buildingPipe.cpp:990-1011) pins L3
`D3DRS_ALPHABLENDENABLE` to the same value the rw cache + driver cache hold,
on every per-mesh call. The opaque-wall-running-blended case
(`gen_chrome`, `hasAlpha=0` but `blend=dev=1`) is the class this pin repairs.
No change needed here — verified present and correct.

## Fixes

### 1. bldTexFormatCarriesAlpha — DXT1 hidden RGB (bld_receipts.cpp)

`D3DFMT_DXT1` was missing from the alpha-carrying format list, so DXT1
textures returned `tacAlphaCarrying == 0` ("not alpha-carrying"). In the
`TAC_OPAQUE` path, `forceAlways = !tacOpaqueGuard \|\| (tacAlphaCarrying != 1)`
evaluated to true, forcing `D3DCMP_ALWAYS` alpha test — bypassing any 1-bit
alpha cutout the DXT1 may carry and drawing transparent texels opaque
("hidden RGB" exposed as solid).

DXT1 supports 1-bit alpha (D3DFMT_DXT1 with alpha bit). Added
`case D3DFMT_DXT1:` → `val = 1` so DXT1 is recognised as potentially
alpha-carrying. With the `bldTacOpaqueAlphaGuard` on (default), `TAC_OPAQUE`
on DXT1 now keeps the entry alpha test instead of forcing ALWAYS; truly
opaque DXT1 walls (alpha all 255) are bit-identical, and DXT1 walls with
genuine 1-bit cutouts are now protected instead of drawn solid.

### 2. bldSetTexture dedupe — GetTexture failure (bld_material.cpp)

In the per-stage dedupe hit path, when `d3d9device->GetTexture(stage, &bound)`
failed, the code fell through to `s_bldDedupTexSkips++` and returned true
(skip bind) without verifying the device actually holds the cached texture.
A failed readback means the device may hold a stale/different stage texture,
and the shader would sample it → black/wrong-textured building mass.
Added an `else` branch that forces `RwD3D9SetTexture` + raw device pin on
`GetTexture` failure, so a dedupe skip never happens when the device state
cannot be confirmed.

### 3. CPU terrain-splat selector gate (bld_variants.cpp)

`buildingPipe_terrainSplatPS()` binds `main_terrainSplat`, which reads
TEXCOORD1/2 as world normal / world position. Only `buildingPBRVS` writes
those interpolators; on the fallback VS path (`xboxBuildingVS`/`WindVS`) they
are undefined → NaN → black/magenta shading. The call site already guarantees
`!fallbackSelected`, but the function now self-guards with
`if(!buildingPBRVS) return NULL;` so it can never bind the splat PS under the
wrong VS (defence in depth; default behavior unchanged — the PBR path still
selects the splat exactly as before).

## Hardening (leak / refcount / fault cleanup)

- `bldSetTexture` dedupe hit path: `GetTexture` failure now forces a bind
  instead of a skip — no stale-stage sampling, no leaked texture state.
- `bldTexFormatCarriesAlpha`: memo table is direct-mapped 64 slots, keyed on
  `(tex, raster, d3d)` identity; a raster swap or recreated device texture
  re-reads. No allocator work, no destructor. DXT1 addition changes only the
  returned value for DXT1 identities.
- All existing SEH-contained release helpers (`bldReleaseSafe`,
  `bldUnlockSafe`, `bldPSReadback1x1`, `bldBisectReadback1x1`,
  `ReleaseBuildingPipeCaches`) are unchanged and already release every handle
  on every path including the fault path.

## Preservation

- `legacyFaithful` gates (`bldLegacyFaithful()`) are untouched — every new
  check is placed after the legacyFaithful early-return, so legacy mode is
  bit-identical.
- All receipt formats (`[WallDepth]`, `[BldTACRoll]`, `[BldPbrTex]` /
  `[BldPbrTexRoll]`, `[BldTex]`, `[BldBlack]`, `[BldTAC]`, `[BldSplat]`)
  are unchanged; no new receipt lines, no changed field order.
- No shader edits — `shaders/buildingPipePS.hlsl` is not modified; the
  terrain-splat shader contract (`main_terrainSplat` requires `buildingPBRVS`)
  is enforced on the CPU side only.

## Validation

- `python tools/fast_build.py --check-shaders` → 113 passed / 0 failed, exit 0
- `python tools/fast_build.py --fastest` → build + deploy, exit 0,
  `skygfx.asi` redeployed to `E:\games\gtasa_skygfx_plus\skygfx.asi`
