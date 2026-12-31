# Ped white/empty texture machinery (WP2-B)

Read-only lane. This file is the only write. Snapshot 2026-12-21, `C:\Dev\shaisse_hub\skygfx_plus`.

Primary files: `src/entities/chars.cpp` (1684 l), `src/extras/texdb.cpp` (791 l),
`src/render/pipelinecommon.cpp` (2422 l). Supporting evidence read: `src/core/main.cpp`,
`src/render/buildingPipe.cpp`, `src/render/vehiclePipe.cpp`, `src/render/neoCarpipe.cpp`,
`src/render/postfx.cpp`, `src/render/spriteFlushShield.cpp`, `src/rw/defaultFuncs.cpp`,
`src/rw/normalmap_plugin.cpp`, `src/rw/gta.cpp`, `src/skygfx.h`, `external/d3d9/rwcore.h`,
and the shipped `gta_sa.exe` (disassembly only).

Tags: **[code]** static read of this tree, **[exe]** verified against the shipped exe
disassembly, **[prior]** prior lane runtime captures (not re-verified here), **[runtime]**
needs a live check. Prior capture reports cite stale line numbers; all lines below are current.

## 0. Answer in one table

| Path | Reachable for a ped? | Direct cause of white/empty? | Invariant enforced? |
|---|---|---|---|
| (a) material texture NULL | Yes | Yes | **Partial** - only when rw stage 0 is NULL and `gpWhiteTexture` is sampleable |
| (b) non-NULL raster stale/wrong | Yes | Indirect (wrong bind) | **Partial** - only when the atomic has a textured material |
| (c) cache says bound, device disagrees | Yes | Indirect | **Partial** - repaired once per atomic in the chars-owned span; not across the draw or over time |
| (d) shader expects s0, none bound | Yes (game skin shader) | Yes | **Unenforced** |
| (e) TXD evicted mid-session | Yes for our caches; no for the atomic's own material | Indirect (dangling/reused pointers) | **Unenforced** |
| (f) white fallback cached | Yes | Yes | **Unenforced in texdb, partial in chars** |

The single load-bearing unenforced invariant is **sampleability at the bind site**: whatever is
left on stage 0 must be a texture with `raster != NULL`, and `gpWhiteTexture` may only be used
as a fallback after that same test. `chars.cpp` tests the white raster only to choose a park
value (`chars.cpp:918`), never to choose or reject the bind.

---

## 1. Ground truth

### 1.1 Who draws a ped and where our code sits

- Ped atomics are recognised by `atomic->pipeline == skinPipe` (`chars.cpp:1529`;
  `skinPipe` = `*(RxPipeline**)0xC978C4`, `src/rw/gta.cpp:70`).
- Two owners exist for the same atomics: `chars_pedHookCb` (`chars.cpp:1525-1532`, installed by
  chaining `0x7491C0`) and `myDefaultCallback`'s ped branch (`src/core/main.cpp:884-1126`).
  Whichever is live at `0x7491C0` handles the atomic. Only the chars owner calls the texture
  resync. `chars_InstallPedContract` re-validates the hook byte every time (`chars.cpp:1606-1632`).
- Inside the chars owner, per atomic (`chars_renderPedAtomic`, `chars.cpp:1441-1514`):

```
chars_pedHookCb (1525)  ->  chars_renderPedAtomic (1441)
  s_pedDrewThisFrame = true                         1448
  chars_pedSpanEnsure -> SpanOpen (1466; 1379-1434)
  dual gate: zwrite && chars_atomicHasAlpha         1469-1475
  chars_PedStage0Resync(atomic)                     1478   <-- only texture repair
  pipeForceCullMode                                1481
  RxPipelineExecute leg 1                          1496
  [dual] ZWRITE=0; GE@zt -> LESS@zt; leg 2          1497-1499
```

- The per-material diffuse bind happens **inside** the game's skin pipeline, i.e. after line 1478
  and outside this tree. `chars_PedStage0Resync` is a pre-draw repair of the stage-0 binding, not
  a per-material fallback.

### 1.2 The stage-0 cache model (verified in the exe)

`RwD3D9SetTexture` = `0x7FDE70`, worker = `0x7FDCD0` **[exe]**:

```
rwRENDERSTATETEXTURERASTER (L1) == RW D3D9 per-stage cache (L2) == [0xC9A508 + stage*24]
  RwRenderStateGet reads it directly                      0x7FDE50
  RwD3D9SetTexture(texture, stage)                         0x7FDE70
    texture != NULL -> worker(texture->raster, stage)      0x7FDFD6-0x7FDFDA
    texture == NULL -> if cache[stage] != 0 { cache=0; dev->SetTexture(stage, NULL) }  0x7FDFEC-0x7FE094
  worker(raster, stage)                                   0x7FDCD0
    if cache[stage] == raster: RETURN (no device write)    0x7FDDEB-0x7FDDF5
    cache[stage] = raster
    dev->SetTexture(stage, rasterExt->d3dTexture)         0x7FDE09-0x7FDE0E
```

Consequences that the rest of this report depends on:

1. There is **one** texture cache, not three layers: the rw render state and the driver cache are
   the same slot. Only a raw `IDirect3DDevice9::SetTexture` can make the device disagree with it.
   `spriteFlushShield.cpp:469-474` states the same ("no L2 texture getter").
2. A plain `RwD3D9SetTexture(sameRaster, 0)` is a complete no-op even if the device was changed
   behind the cache by a raw writer. That is exactly why the park-and-set idiom exists.
3. `RwD3D9SetTexture(NULL, 0)` only repairs the device when the cache is non-NULL. Cache NULL +
   device stale is **not** repaired by a NULL set.
4. The raster extension offset is `*(DWORD*)0xB4E9E0` (read at `0x7FDCDB`), confirming
   `chars_rasterToD3DTex` (`chars.cpp:880-891`). `postfx.cpp:8868`'s comment calling `0xB4E9E0`
   an "entity pool" is wrong; the five raster-extension users are right.

### 1.3 Ped shader inventory: there is no skygfx ped shader

- `SkinPBR` is declared (`pipelinecommon.cpp:51`, `skygfx.h:1244`, `chars.h:52`) but **never
  created**: `makePS(IDR_SKINPBR, ...)` is commented out (`pipelinecommon.cpp:1121`), the resource
  is parked (`resources/Resource.rc:83`, `resources/resource.h:64`), and no ped draw binds it.
- `shaders/vs/pedPBRVS.hlsl` exists but is not compiled or embedded: no resource id, no
  `Resource.rc` entry, no shader-list entry.
- `SkinSSS.hlsl` / `SkinEnhance.hlsl` are likewise unreferenced by `src/`.
- `SSS_Blur` (`IDR_SSS_BLUR`, `pipelinecommon.cpp:1092`) is used only by the post-process pass
  (`chars_drawSSSBlur`), not by the ped draw.

So path (d) cannot come from a skygfx ped shader. It can only come from the game's skin
pipeline shader (or a stale shader left bound by an earlier pass).

### 1.4 texdb is not on the ped path in this tree

- `TexInfo` consumers are only in `buildingPipe.cpp` (`:1549, :1858, :2903`; detail maps at
  `:1291-1297, :1326, :1356`).
- `chars.cpp` contains no reference to `TexInfo`, `FindTexInfo`, `materialType`, `detail` or
  `texdb` (grep-verified). The `materialType=` parser (`texdb.cpp:347-361`) has no ped reader.
- `RwTextureGetTexDBInfo` (`texdb.cpp:532-544`) hands out the shared `faketexinfo` when the
  plugin slot is empty; `fakeTexInfo` re-zeroes `detailnum/detail` on every hand-out
  (`texdb.cpp:519-530`).
- `TexDbFindCB` (`texdb.cpp:606-661`) never substitutes white on a TXD miss: it returns NULL
  so the game can stream the TXD later (`texdb.cpp:617-625`). It writes the plugin slot only
  when `texdbOffset > 0` and `FindTexInfo(name)` hits (`texdb.cpp:629-659`).

texdb is therefore relevant to ped whitening only through (e)/(f) lifetime of its cached
white/detail pointers, not through the ped draw itself.

### 1.5 gpWhiteTexture is not guaranteed sampleable

`gpWhiteTexture` is `*(RwTexture**)0xB4E3EC` (`src/rw/gta.cpp:17`). It can be NULL or have a
NULL raster; this is documented at `texdb.cpp:128-134, 210-214, 226-231` and
`buildingPipe.cpp:233-250`. The neutral helpers in the other pipes test it:

- `bldTextureMissing` / `bldWhiteTexture` (`buildingPipe.cpp:240-250`),
- `vehMaterialTexMissing` / `vehMaterialTexture` (`vehiclePipe.cpp:1264-1274`),
- `vehDedupeTexture` (`vehiclePipe.cpp:1337-1345`),
- `pipeSetTexture` (`skygfx.h:1319`) does **not** test the raster - it only maps NULL.

The ped resync is the only stage-0 fallback that does not normalise by sampleability.

---

## 2. Paths

### (a) Material texture NULL

**State machine** (`chars_PedStage0Resync`, `chars.cpp:904-1016`):

```
cur = rw stage0 raster                               912-916
matTex = first material with m->texture != NULL     924-934
matRas = matTex ? matTex->raster : NULL              935

cur == NULL                                          937
  bind = matTex ? matTex : gpWhiteTexture            940
  if(bind && bind->raster)  park/set -> white/target  941-946
  if(bind && bind->raster)  RwD3D9SetTexture(bind,0)  947-948
  else                     dev->SetTexture(0, NULL)  949-950
  if(bind)                 raw pin rasterToD3DTex()  951-955
  return (last pair NOT updated)                      963

cur != NULL
  matRas && cur != matRas ?  no (matRas == NULL here) 969
  guard: cur==last && lastTex && device==lastTex ? RETURN : 994-1005
  else park/set cur, raw pin, cache pair              1008-1015
```

**Exact invariant:** at draw entry, stage 0 holds a sampleable texture - the material's diffuse
when it has one, otherwise a sampleable white. `gpWhiteTexture` is a fallback only after
`gpWhiteTexture->raster != NULL`.

**Status: PARTIAL.**
- Enforced only in the `cur == NULL` branch with a sampleable white.
- `cur != NULL` (the normal case after any textured ped): the untextured material inherits the
  previous mesh's raster, or the guard returns on the cached pair. No white is bound.
- A material texture that exists but has `raster == NULL` is not normalised to white (`940`
  picks by pointer, not sampleability). It goes to `dev->SetTexture(0,NULL)` while the rw cache
  is already NULL, so nothing repairs a stale device.
- Even a correct pre-draw white is overwritten by the pipeline's own per-material NULL bind after
  line 1478; only the game pipeline can fix the per-material case. Prior captures call this out:
  `docs/artifacts/shot-batch-S3.md:25`, `shot-batch-S4.md:25`, `shot-batch-S1.md:26`.

### (b) Non-NULL raster that is stale/wrong

| Case | What happens | Where |
|---|---|---|
| `matRas != NULL && cur != matRas` | `cur = matRas`, last pair cleared, park/set + pin | `chars.cpp:969-990, 1008-1015` |
| `cur == matRas`, device holds another | guard probes `dev->GetTexture(0)`; miss re-binds | `chars.cpp:994-1005` |
| `matRas == NULL` (no texture, or `texture->raster == NULL`) | no mismatch repair; guard or stale re-bind of `cur` | `chars.cpp:969`, `994-1015` |
| Multi-material atomic | only the first material with a texture is considered; the rest are bound later by the pipeline | `chars.cpp:927-933` |
| Material raster exists but its D3D texture is NULL | park/set writes NULL to the device (`rasterExt[0]`), raw pin skipped | exe `0x7FDE09`; `chars.cpp:1011-1013` |

**Exact invariant:** stage 0 must equal the raster of the material the pipeline is about to bind,
and no stale raster may survive a material that has no sampleable texture.

**Status: PARTIAL.** Enforced only when a textured material exists and the cached pair is valid.
The `matRas == NULL` case is the open hole (same branch as (a)).

### (c) Cache says bound but device disagrees

**State machine:**

```
raw writers (bypass 0xC9A508): postfx, depthhook, cloud restore, water, forwardplus
        |
        v  dev->SetTexture(0, T)  ; rw cache unchanged
  [0xC9A508] = R  ,  device = T  ,  R != T

chars_PedStage0Resync:
  cur = R                                         912-916
  guard (cur==last && lastTex && device==lastTex)? -> may return  994-1005
  park  = (cur == whiteRas) ? NULL : whiteRas      1008
  set park   -> worker: cache != park -> device = park
  set cur    -> worker: cache != cur  -> device = mapping(cur)
  raw pin    -> device = mapping(cur) (redundant unless the cache write failed) 1011-1013
  lastPair = (cur, mapping(cur))                   1014-1015
```

**Exact invariant:** after the resync, `driverCache[0] == device[0]`, and
`(s_resyncLastRaster, s_resyncLastTex)` describes exactly that coherent pair.

**Status: PARTIAL.**
- Enforced at resync exit while the pair is valid: park/set is a real device transition
  (exe `0x7FDDEB-0x7FDE0E`), and the raw pin re-asserts.
- The pair is invalidated only on device reset (`chars.cpp:1672-1673`) and shutdown (`:1683`),
  never when a texture/raster is destroyed - see (e).
- No post-pin verification: `s_resyncLastTex` is trusted, not read back.
- Once per atomic: the dual-pass second leg (`chars.cpp:1499`) is not preceded by a resync.
- Not run at all when the other owner (`main.cpp:884-1126`) handles the ped.
- Per-material binds after line 1478 are outside the repair.
- Producers of divergence seen in this tree: `main.cpp:2637-2648` (cloud stage-0 restore),
  `postfx.cpp:1190-1219` (raw set + explicit cache clear), `postfx.cpp:6423-6461`,
  `postfx.cpp:6732-6782`, `postfx.cpp:7900-7961`, `spriteFlushShield.cpp:469-482`.
  `neoCarpipe.cpp:998-1006` and `buildingPipe.cpp:315-333` document the same divergence for
  their own pipes and pin the device explicitly.

### (d) Shader expects s0 but none bound

```
skygfx ped shader?     none exists:
  SkinPBR declared      pipelinecommon.cpp:51
  never created         pipelinecommon.cpp:1121; Resource.rc:83
  pedPBRVS not built    no resource id / shader list entry
game skin shader       bound by the exe-side pipeline
stale shader           chars span does NOT run main.cpp's defaultCbShaderHygiene (main.cpp:997-1029)
                       when it owns the atomic (chars.cpp:1529-1531)
```

**Exact invariant:** no shader that samples s0 runs without a sampleable stage 0, and no shader
from a previous pass survives into the ped draw.

**Status: UNENFORCED.**
- If (a) leaves stage 0 NULL/rasterless, the game shader samples an unbound stage. The value it
  reads depends on the shader: `buildingPipe.cpp:234-236` says black for its PS;
  `docs/artifacts/shot-batch-S1.md:26` says white for the ped path. Either way the draw is
  untextured, which is the reported flat-grey/white ped class.
- The chars span has no shader hygiene of its own; the main.cpp owner does. Whether that matters
  for the ped pipeline is **[runtime]**, but the two owners differ by construction.

### (e) TXD evicted mid-session

| Holder | Owned? | Invalidated? | Where |
|---|---|---|---|
| `RpMaterial->texture` | Yes, RW refcount | n/a while atomic alive | game/RW |
| TexInfo plugin on RwTexture | dies with the texture (ctor only, no destructor) | n/a | `texdb.cpp:571-576, 585` |
| `s_resyncLastRaster`, `s_resyncLastTex` | **No** | device reset + shutdown only | `chars.cpp:901-902, 1672-1673, 1683` |
| `detailTextures[]` | No (detailTxd owns the textures) | never revalidated | `texdb.cpp:96, 370, 745-764` |
| `TexInfo::detail` | No | never revalidated (`resolveDetail` early-returns) | `texdb.cpp:215-233` |
| `gPlayerTxd` (CTexDictionary*) | No | never cleared | `normalmap_plugin.cpp:768, 1120, 1155, 1162` |

In-session TXD load/unload is real: `normalmap_plugin.cpp:878-918` (`LoadTxd`/`UnLoadTxd` →
`CTxdStore::RemoveTxd`) is used repeatedly while building player textures (`:926-1113`).
`detailTxd` itself is destroyed only at shutdown (`texdb.cpp:745-764`), so the detail pool is
safe from eviction but not from `gpWhiteTexture` being replaced.

**Exact invariant:** every cached texture/raster pointer is either refcounted by its holder or
invalidated before the object can be destroyed.

**Status: UNENFORCED.** Consequence: the (c) guard can compare against freed addresses (and
skip a needed repair after allocator reuse), and a cached white/detail can outlive its object.

### (f) White fallback cached

```
chars: NULL-cache branch binds white but does NOT cache it        963 (early return)
       normal branch caches whatever cur is, white included      1014-1015
       guard only invalidates on a different cur, not on destruction
texdb: findDetailTexture miss -> detailTextures[n] = gpWhiteTexture  117-135, 370
       resolveDetail miss    -> info->detail   = gpWhiteTexture  226-231
       once set, resolveDetail returns early forever              218
buildingPipe: deliberately never dedupes the white fallback      271-278
vehicle: rasterless texture normalised to white before bind       1337-1345
```

**Exact invariant:** the white fallback is shared state, never identity - it may be bound, but
must not be remembered across calls without revalidation against the live `gpWhiteTexture`.

**Status: UNENFORCED in texdb; PARTIAL in chars.** The chars guard can hold white but a
different `cur` invalidates it; texdb's white/detail caches are never revalidated.

---

## 3. Which invariant is unenforced

1. **Sampleability at the bind site (primary).** `chars.cpp:940-955` chooses the fallback by
   texture pointer, not by `texture->raster != NULL`, and never rejects a rasterless
   `gpWhiteTexture`. It is the direct producer of a white/empty ped draw, and it is the exact
   check that `buildingPipe.cpp:240-250` and `vehiclePipe.cpp:1264-1274` already perform for
   their pipes. The ped twin lags both.
2. **Cached-pointer lifetime (secondary).** `s_resyncLastRaster/Tex` and texdb's white/detail
   caches have no ownership and no invalidation on texture destruction (`chars.cpp:1672-1673` is
   device-reset only).
3. **Per-draw coherence (tertiary).** The (c) repair runs once per atomic, only in the
   chars-owned span, and not between dual-pass legs.

## 4. Appendix - exe evidence

`gta_sa.exe` (GTA SA 1.0 US, shipped in the game dir), read-only disassembly:

```
0x7FDCD0  worker behind RwD3D9SetTexture
  0x7FDCDB  mov eax, [0xB4E9E0]          ; raster extension offset
  0x7FDCE0  lea esi, [eax+edx]           ; rasterExt = raster + offset
  0x7FDDEB  cmp edx, [0xC9A508+stage*24]; cache[stage] == raster ?
  0x7FDDF5  je 0x7FDE41                 ;   yes -> complete no-op
  0x7FDDF7  mov [0xC9A508+stage*24], edx; cache[stage] = raster
  0x7FDE09  mov ebp, [esi]              ; rasterExt->d3dTexture
  0x7FDE0E  call [edx+0x104]            ; device->SetTexture(stage, tex)
0x7FDE50  RwRenderStateGet(TEXTURERASTER): reads [0xC9A508+stage*24] (same slot)
0x7FDE70  RwD3D9SetTexture
  0x7FDFD6  mov edx, [ebx]              ; texture->raster
  0x7FDFDA  call 0x7FDCD0
  0x7FDFEC  NULL texture path: only if cache[stage] != 0 -> SetTexture(stage, NULL)
```
