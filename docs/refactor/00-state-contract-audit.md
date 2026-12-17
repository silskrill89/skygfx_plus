# 00 — State Contract Audit (2026-12-10, build mode)

Scope: read-only audit of every family that mutates alpha / blend / depth / cull / fog / colour-write state. No code changed. Lighting and the user INI are untouched.

## ROOT FINDING

The same alpha/blend/depth contract is reimplemented ad hoc in ~10 families. Nothing owns the contract. Each family writes L1 (`RwRenderStateSet`), L2 (`RwD3D9SetRenderState`) and L3 (`IDirect3DDevice9::SetRenderState`) in its own order, with its own save/restore and its own receipts. Because RW L2 is a **dirty-state cache**, a direct L3 write is invisible to L2; a later L2 cache-hit is a no-op and leaves the raw device stale. That is the single mechanism behind radar plates, square smoke, opaque decals, CJ flicker, glow squares and water/IBL divergence.

## Measured footprint (`src/`, Python grep, 2026-12-10)

| Primitive | Calls |
|---|---|
| `RwRenderStateSet(` | 817 |
| `RwD3D9SetRenderState(` | 421 |
| `SetRenderState(` (device) | 705 |
| `RwRenderStateGet(` | 216 |
| alpha/blend/z/cull/fog state tokens | 1910 |

Top files by state tokens: `core/rw_fixes.cpp` 249, `render/buildingPipe.cpp` 175, `render/postfx.cpp` 169, `render/vehiclePipe.cpp` 142, `render/pipelinecommon.cpp` 135, `peds/skin.cpp` 125, `render/neopipe.cpp` 98, `core/shadows.cpp` 96, `render/postfx_colourfilter.cpp` 69, `render/waterPipe.cpp` 69, `render/envmap.cpp` 60, `render/clouds.cpp` 54, `core/render_callbacks.cpp` 53, `render/renderstate_monitor.cpp` 47, `render/postfx_ssao.cpp` 45, `core/main.cpp` 44. Also: `mirrorPass`, `postfx_newfx`, `postfx_utils`, `softparticles`, `forwardplus`, `particles_gpu`, `postfx_smaa`, `water.cpp`, `postfx_underwater`.

## Three layers (confirmed by web research, see `02-web-research.md`)

- **L1** RW high-level `RwRenderStateSet` — updates RW's own logical state and forwards to L2.
- **L2** `RwD3D9SetRenderState` — cached driver state. `setRenderState()` stores value + dirty bit; `flushCache()` only calls the D3D9 device when the value actually differs. A same-value L2 write is therefore a **no-op on L3**.
- **L3** raw `IDirect3DDevice9::SetRenderState` — the real device, but invisible to the L2 cache unless explicitly synced back with `RwD3D9GetRenderState` → `RwD3D9SetRenderState` or equivalent.

RW defaults: ALPHAFUNC GREATEREQUAL, SRC=SRCALPHA, DST=INVSRCALPHA, BLENDOP ADD, ALPHABLENDENABLE 0. `rwRENDERSTATEVERTEXALPHAENABLE` only toggles `D3DRS_ALPHABLENDENABLE` / `ALPHATESTENABLE` when `textureAlpha` is false — this is why `textureAlpha` vs vertex alpha paths diverge. RW enums: TEXTURERASTER=1, ZTEST=6, ZWRITE=8, SRC=10, DST=11, VTXALPHA=12, FOG=14, CULL=20.

## Family inventory (evidence anchors)

### A — sprite/flush/postfx/cloud (`src/core/rw_fixes.cpp`)
- `SpriteFlushState` :372-382, `s_spriteFlushState` :384, `spriteFlushShieldCapture` :388, `spriteEnforceDepthContract` :486, `spriteRestoreZWrite` :511, `spriteFlushShieldClose` :545.
- `spriteSyncDeviceToCache()` :867 — **current root-fix primitive**: reads 10 L2 states via `RwD3D9GetRenderState` (ALPHABLENDENABLE, SRCBLEND, DESTBLEND, ZWRITEENABLE, ZENABLE, ALPHAFUNC, ALPHAREF, ALPHATESTENABLE, BLENDOP, ZFUNC; fallback {TRUE, SRCALPHA, INVSRCALPHA, TRUE, D3DZB_TRUE, GREATEREQUAL, 1, TRUE, ADD, LESSEQUAL}), then pins raw L3 and syncs back. This replaced the white-texture substitution.
- `SpriteFlushIndexedDraw_hook()` :940 — menu frames skip via `PostFX_EffectsSuppressed()`. Producer gate reads batch count at `0xC6A158`. `spriteFlushShield=1`: cloud family ONE/ONE additive + stage-0 park; others `spriteSyncDeviceToCache()` (label `SpriteFlush_70CF20/sync`). `=0`: FIX A glow reconcile + FIX B fail-closed normal-alpha, SEH `__try/__finally` POD snapshot restore via `pipeDeviceStateSet`, window closes push canonical world signature and `spriteEnforceDepthContract`. Receipts: `[probe] sprite_flush`, `[sprite_stage0]`, `[PtLightGlow] root-cause/fail-closed`, `[CoronaResync]`.
- `PostFxFlush_701FE9_hook()` :1790 — batch `0xC4B950`. family=1 -> shield/corona additive. family=0 front/camera raster -> screen-copy skip + sync; blend==0 -> keep REAL texture + sync (former white bind manufactured square smoke and erased radar tiles); blend!=0 -> sync. **Stale receipt string** still says `unknown blend0->white / unknown blend1->skip`; L3 restore armed but never taken after root-fix.
- `CloudRegionFlush_7273D0_hook` :2038; `FontAtlasBind_727B30_hook` :1974 / `fontLaneReanchorS0` :1986 (font-only: 0x727B30 has only 0x719862/0x719b13 callers); `CFont_RenderFontBuffer_hook` :2243; `CCoronas__Render_blendprobe_hook` :2442; installs `rwFixes_installHooks` :2721.
- Byte-verified installs: postfx 0x701FE9 -> 0x734EA0; cloud 0x719B2B -> 0x7273D0; atlas 0x719B13 -> 0x727B30; fontbuf 0x57BF70/0x719B5D/0x719F43 -> 0x719840; radar section 0x586F3C/0x587BD9/0x588188 -> 0x585FF0; radar sprite 0x588284/0x5882DB -> 0x727B60. MISMATCH skips only that site.

### B — building / vehicle PBR + Xbox + PS2 (`src/render/buildingPipe.cpp`, `vehiclePipe.cpp`, `pipelinecommon.cpp`)
- `buildingPipe_saveRenderState` :454, `buildingPipe_restoreRenderState` :475, `pipeForceAlphaBlock` :553 (repairs alpha ref 0->1, pushes L1+L2, alpha test ON, blend ADD, raw-only states), `bpipeBlendLeakProbe` :922, `bldStage0DevContract` :1314, `bldBindDiffuse3L` :1442, `buildingPipe_bindTexStage` :1563, PS2 CB :1683, Xbox CB :2225, `buildingPipe_guardedClassifyDraw` :2863, PBR CB :2954, Switch :3830, `hookBuildingPipe` :4324.
- PBR blend policy: TAC_OPAQUE blendOff/shaderAlpha=1; CUTOUT blendOff/shaderAlpha=0; FADED blendOn/shaderAlpha=0; UNKNOWN only when matTranslucent; matTranslucent forces blendOn=1/shaderAlpha=0; paint marker alpha 16 is NOT translucency. Decal ZWRITE park ~3437-3490 only when `decalBlend && tac!=OPAQUE`. Blend writes ~3546-3559 across L1/L2/L3; Xbox ~2420-2474; PS2 env ~1980-2102 bracket/restore.
- `pipeUploadPBR()` owns c22/c23 — never upload manually. c24 ambient used by vehicle `main()` and building `main_building()`.

### C — texture alpha classification (`src/render/texalpha.cpp`)
`TexAlpha_Classify()` :1416: kill switch -> UNKNOWN; null tex -> OPAQUE; name hints wire/cable/lasunion/fire_esc_fence -> CUTOUT, skid/shadow/decal -> FADED; null raster -> retryable UNKNOWN; cache hit returns stored class (bounded retry); scan-rate telemetry never gates classification (stability fix); `TacClassifyTex` :1062 uses D3D LockRect; FADED->OPAQUE uniform-alpha demote + receipt. `TacClassFromHist` :611, `TacFormatHasNoAlpha` :707, scanners :741-1007, `TexAlpha_ResetCache` :1635, `TexAlpha_OnDeviceReset` :1666. Config `texAlphaClassify=1`.

### D — ped/skin (`src/peds/skin.cpp`)
Full duplicate contract: local `pipeForceAlphaBlock` :50, `pipeAlphaFuncToD3D` :52, `skinOpaqueCapture` :80, `skinOpaqueDiverged` :139, `skinOpaqueEnforce` :154, `skinOpaqueRestore` :233, `SkinEntryContract` :415, `SkinAmbientOverrideEnter/Exit` :623/:675, `SkinExitContract` :701, `skinSetAlphaTestTwoLayer` :804, `skinSetZWriteTwoLayer` :817, `SkinStage0Resync` :896, `SkinDrawDual` :1047, `SkinHeadPartReceipt` :1121, `SkinExitMonitor` :1145. This is the CJ/P1 flicker family.

### E — water / depth / IBL (`src/render/waterPipe.cpp`, `depthhook.cpp`, `envmap.cpp`)
`waterPipe_setRenderState` :1626, `waterPipe_restoreRenderState` :2776, `waterPipe_BindVanillaRaster3L` :3043, `waterPipe_directFlushRoute` :3104, `s_saved*` :163-243 (cull/Z/fog/blend mirrors across RW/driver/device), `EnsureDepthTexture` :1161, `CopySceneToTexture` :1188, `WbClassifyFlush` :842. `depthhook.cpp`: INTZ :64-75, vtable hooks :80-86, `DepthHook_Install` :427, `DepthHook_AssertDepthDims` :502, `DepthHook_ClearDepth` :523, `DepthHook_Suspend/Restore` :560/:580, `DepthHook_ResolveMsaaDepth` :653.

### F — postfx chain (`postfx.cpp`, `postfx_colourfilter.cpp`, `postfx_ssao.cpp`, `postfx_newfx.cpp`, `postfx_utils.cpp`, `postfx_smaa.cpp`, `postfx_underwater.cpp`)
Largest L1 user (postfx.cpp 161 RwRenderStateSet). Colour filter for PBR must be `COLORFILTER_MODERN(8)`, runtime override in `ColourFilter_switch`. PostFX must restore every state it modifies.

### G — misc producers
`core/main.cpp` (INI, hooks, alpha sites :234-235/:266/:1436-1447/:1551-1568/:2229-2232), `core/render_callbacks.cpp` (:391/:602-656/:909-1008/:1108-1141), `core/shadows.cpp`, `render/neopipe.cpp`, `render/softparticles.cpp`, `render/particles_gpu.cpp`, `render/forwardplus.cpp`, `render/mirrorPass.cpp`, `render/renderstate_monitor.cpp`.

## Invariants for the refactor

1. A profile owns the full contract: alpha func/ref/test, blend enable/src/dst/op/sep-alpha, zenable/zwrite/zfunc, colour-write, cull, fog, texture stage-0 raster.
2. Any L3 write must be paired with an L2 sync; any L2 write must survive a cache-hit (dirty bit) check.
3. Every family bracket must save/restore L1+L2+L3, not just one layer.
4. SEH fences and byte-verified hook installs stay; installs become thin adapters to the registry.
5. Lighting, INI values and shader register layout do not change.
6. One throttled receipt schema names producer, texture, class/profile, blend, alpha, zwrite and L1/L2/L3 divergence — replacing the current many ad-hoc tags.

## Status

Audit complete. Web research complete (`02-web-research.md`). Writing MDs done; awaiting user clearance before implementation/testing.
