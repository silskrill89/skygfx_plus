# Ped white: the stage-0 sampleability invariant (WP2-C)

Read-only lane; this file is the only write. Snapshot 2026-12-21, `C:\Dev\shaisse_hub\skygfx_plus`.

Files read for this report: `src/entities/chars.cpp` (all 1715 l), `src/entities/chars.h`,
`src/extras/texdb.cpp` (all 1015 l), `src/render/buildingPipe.cpp` (bind path + probe),
`src/render/vehiclePipe.cpp` (material/dedupe bind path), `src/render/neoCarpipe.cpp` (stage-0
bind), `src/render/spriteFlushShield.cpp` (stage-0 park), `src/core/main.cpp` (ped branch +
stage-0 writers), `src/rw/normalmap_plugin.cpp` (TXD churn), `src/rw/gta.cpp` (globals).

Line numbers are current for this tree. The line ranges cited in the task/report B for
`vehiclePipe.cpp` are stale: `1264-1274` is now `vehiclePipe_cleanup`; the live sampleability
code is `1341-1351` (material) and `1414-1422` (dedupe).

---

## 0. Answer in one table

| # | Unenforced site | File:line | Class |
|---|---|---|---|
| U1 | Resync skipped by lever / missing device | `chars.cpp:913-917` | coverage |
| U2 | The other ped owner has no resync at all | `main.cpp:898-1126` | coverage |
| U3 | White fallback taken by pointer, never by sampleability | `chars.cpp:926-927, 968-970` | bind |
| U4 | "First material with a texture" ignores `raster == NULL` | `chars.cpp:933-945` | bind |
| U5 | A stale `cur` is adopted when the material has no raster | `chars.cpp:968` | bind |
| U6 | Mismatch repair requires `matRas && matTexD3D` | `chars.cpp:994-1000` | bind |
| U7 | Bind path can write a NULL D3D texture with no explicit decision | `chars.cpp:1031-1036` | bind |
| U8 | Change guard trusts the cached pair across texture destruction | `chars.cpp:1023-1028` | lifetime |
| U9 | No resync before dual leg 2 / after per-material binds | `chars.cpp:1509, 1527-1530` | bind |
| U10 | Span exit hands back every state except stage 0 | `chars.cpp:1192-1239` | bind |
| U11 | Cache invalidation exists only on device reset; shutdown is dead; texdb caches never revalidate | `chars.cpp:1703-1704, 1711-1715`; `texdb.cpp:124-141, 289, 299-324` | lifetime |

**Unenforced sites: 11** (7 in the stage-0 repair/bind path, 2 lifetime, 2 coverage).

The invariant, stated once:

> At every material bind of a ped draw, stage 0 must hold a texture whose `raster != NULL` and
> whose raster resolves to a non-NULL D3D texture; `gpWhiteTexture` may be used as the fallback
> only after that same test, and a fallback bind may never be remembered as stage identity.

`chars_PedStage0Resync` enforces a weaker pre-draw approximation: "make the rw cache and the
device agree on *some* raster, preferring the first textured material". It never enforces
sampleability, and it cannot enforce the per-material invariant because it runs once per atomic
before the skin pipeline binds each material (`chars.cpp:1509` then `1527/1530/1534`).

---

## 1. Ped draw: every way stage 0 can end non-sampleable

"Non-sampleable" below = `texture == NULL` (nothing bound), `texture->raster == NULL`
(`RwD3D9SetTexture` resolves to NULL), raster present but `rasterExt->d3dTexture == NULL`
(the worker writes NULL to the device), or a raster that belongs to another/freed mesh
(stale).

### 1.1 The repair itself (`chars_PedStage0Resync`, chars.cpp:911-1047)

```
919-924   cur = rw cache stage0 raster          (the only "what is bound" hint)
926-927   whiteRas = gpWhiteTexture && gpWhiteTexture->raster ? ... : NULL
927       whiteTex = chars_rasterToD3DTex(whiteRas)          // may be NULL
933-943   matTex = first material with m->texture != NULL   // NOT tested for raster
944-945   matRas = matTex ? matTex->raster : NULL
          matTexD3D = chars_rasterToD3DTex(matRas)            // may be NULL
961-963   devTex = device->GetTexture(0)                     // AddRef'd
968-970   target = matRas ? matRas : cur;
          if(!target && gpWhiteTexture) target = gpWhiteTexture->raster;
976-978   whiteBind = target==NULL || target==whiteRas || matTex==gpWhiteTexture
                        || (whiteTex && devTex==whiteTex)
979-988   if(whiteBind) { log; s_resyncLast* = NULL; }       // detection only, no bind change
994-1000  mismatch only if(matRas) { cache != matRas; if(matTexD3D && dev != matTexD3D) }
1023-1028 if(cur == lastRaster && lastTex && dev == lastTex) return;   // guard
1031-1033 park = (cur==whiteRas) ? NULL : whiteRas; set(park); set(cur);
1034-1036 tex = chars_rasterToD3DTex(cur); if(tex) dev->SetTexture(0, tex);
1037-1044 if(whiteBind) pair=NULL; else pair=(cur, tex);
```

The direct leaks, in order of reachability:

- **U3 (fallback by pointer).** `target` is only ever used for the white-latch
  classification; the value actually bound is `cur` (1032-1033) and `cur`'s D3D texture
  (1034-1036). When `cur == NULL` and `gpWhiteTexture` is NULL or rasterless, `park` is also
  NULL (`cur == whiteRas == NULL`), both `RwRenderStateSet` calls are cache no-ops, and the
  function returns with stage 0 NULL. A rasterless white is never rejected as a fallback, only
  classified.
- **U4 (material by pointer).** If the first material with a texture has `raster == NULL`, the
  walk stops there and `matRas = NULL`, even when a later material of the same geometry has a
  sampleable texture. The mismatch/retarget path then never runs.
- **U5 (stale `cur`).** With `matRas == NULL`, `target = cur` keeps whatever the previous mesh
  (or the previous frame) left in the rw cache. The mismatch block is skipped (it is inside
  `if(matRas)`), so the guard can return (1023) or the stale raster is re-pinned (1031-1036).
  This is the untextured-material case: the skin pipeline will bind NULL for that material
  afterwards anyway, but our pre-draw repair actively re-establishes the wrong texture.
- **U6 (mismatch gate).** `if(matTexD3D && devTex != matTexD3D)` means a material raster that
  exists but has no D3D texture is never compared against the device. `if(matRas)` means a
  material with no raster never clears a stale device bind. Both are exactly the cases where
  the device is left holding the previous mesh.
- **U7 (bind decision).** `RwRenderStateSet(cur)` calls the RW worker with `cur->rasterExt
  ->d3dTexture`, which may be NULL (`chars_rasterToD3DTex` returns NULL, 1034 skips the pin).
  Result: rw cache = `cur`, device = NULL, pair cached as `(cur, NULL)`. Conversely `cur ==
  NULL` with a non-NULL device is not repaired at all: the NULL texture path of
  `RwD3D9SetTexture` only writes when the cache is non-NULL (report B, exe `0x7FDFEC`), and
  `dev->SetTexture(0, NULL)` is never called here. There is no branch that says "the target is
  not sampleable, bind an explicit neutral instead".

### 1.2 Around the repair (`chars_renderPedAtomic`, chars.cpp:1472-1545)

- **U9 (once per atomic, between legs).** `chars_PedStage0Resync(atomic)` runs at 1509, then
  `RxPipelineExecute` (1527) performs all per-material binds for leg 1. Leg 2 starts at 1530
  with no resync. Whatever the last leg-1 material left on stage 0 is what leg 2's untextured
  materials inherit. After the atomic, the same state is inherited by the next atomic until its
  own resync.
- **Per-material bind (dominant, outside this tree).** Inside `RxPipelineExecute` the game's
  skin pipeline binds each `RpMaterial->texture` (including NULL for untextured materials).
  No pre-draw check can see or veto that. Report B documents this at `pedwhite-B-machinery.md`
  §2(a).
- **U10 (exit).** `chars_PedExitContract` (1192-1239) restores alpha-test, ZWRITE, cull and the
  depth trio. Stage 0 is not read, restored or normalised. A non-sampleable stage-0 bind made
  during the span is handed to the next consumer unchanged.
- **Hook coverage.** `chars_pedHookCb` (1556-1563) owns the ped only while its E9 chain is live
  (`chars_InstallPedContract`, 1637-1663, re-validates every frame). If main.cpp's callback is
  re-installed over it, the ped branch in `main.cpp:898-1126` draws the ped with no stage-0
  repair at all (**U2**); that branch has a `[PedDraw]` receipt (999-1038) but no resync and no
  stage-0 normalisation.
- **U1 (lever/device).** `pedTexResync=0` (913-914) and `d3d9device == NULL` (916-917) return
  before any repair. The lever is documented in `chars.h:27-28`; neither path logs that the
  invariant is unguarded for that draw.

### 1.3 texdb side (only through cached white/detail pointers)

texdb does not run on the ped draw (`chars.cpp` has no `TexInfo`/`FindTexInfo`/`texdb`
reference; report B §1.4). Its ped-relevant contribution is the white/detail pointers it hands
to other pipes and caches:

- `findDetailTexture` returns `gpWhiteTexture` on a miss without testing `->raster`
  (`texdb.cpp:140`); the result is cached in `detailTextures[]` (`:572`).
- `resolveDetail` caches `gpWhiteTexture` into `info->detail` when the pool has no entry
  (`:317-323`), and after that returns early forever (`:309-310`); only `detailPoolAlive`
  (shutdown) and pool membership are revalidated.
- `detailTextureLive` returns true for `gpWhiteTexture` unconditionally, even if it has no
  raster (`:289-290`).
- Device reset does not clear any of these, only `chars`' pair (`chars.cpp:1703-1704`).

---

## 2. Minimal checks and why the reference pipes' check is sufficient there but not here

### 2.1 The reference checks

`buildingPipe.cpp:240-250` (current):

```c
static bool bldTextureMissing(const RwTexture *tex){ return tex == NULL || tex->raster == NULL; }
static RwTexture *bldWhiteTexture(void){ return bldTextureMissing(gpWhiteTexture) ? NULL : gpWhiteTexture; }
```

applied in `bldSetTexture` (`:252-334`): a missing texture is replaced by `bldWhiteTexture()`
(possibly NULL), the dedupe slot is cleared for the fallback (`:271-278`) so the bind always
reaches the device, and the first stage-0 bind is raw-pinned (`:315-333`).

`vehiclePipe.cpp:1341-1351` and `:1414-1422`:

```c
static bool vehMaterialTexMissing(const RpMaterial *m){
    return m == NULL || m->texture == NULL || m->texture->raster == NULL; }
static RwTexture *vehMaterialTexture(const RpMaterial *m){
    if(vehMaterialTexMissing(m)) return gpWhiteTexture; return m->texture; }
...
if(t && !t->raster) t = NULL;
RwTexture *bind = t ? t : gpWhiteTexture;
if(d->tex[stage] == bind){ d->texSkip++; return; }
RwD3D9SetTexture(bind, stage); d->tex[stage] = bind;
```

`neoCarpipe.cpp:1003-1006` is the same rule at its material binder
(`matTex == NULL || matTex->raster == NULL -> gpWhiteTexture`).

**Why that is sufficient there:** in all three pipes the check sits in the one function that
performs every stage bind for the draw. The pipe owns the bind sequence, so a single
normalisation covers every stage-0 write in that draw, the fallback is bound (not merely
classified), the dedupe is either bypassed for the fallback (building) or the cached value is
already normalised (vehicle), and the device is pinned on the first bind. Nothing binds behind
them.

**Why the same check is not sufficient here:** `chars` is not the binder. Its single check runs
once per atomic at 1509; the skin pipeline then binds each material at 1527/1530/1534. A
`raster != NULL` test at 940 would fix U3's fallback selection but leave U4-U7 untouched (stale
`cur`, raster-with-D3D-missing, guard), and it cannot cover the per-material binds at all.
The ped twin needs the test at every decision point it owns (target choice, mismatch, bind,
pair) plus a post-draw receipt, because the invariant at the actual bind site is inside the
game pipeline and cannot be repaired from this tree without hooking it.

### 2.2 Patch list (minimal, in priority order)

P1 - `chars.cpp:926-927` (U3): normalise the fallback.

```c
RwTexture *whiteTexObj = (gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : NULL;
RwRaster  *whiteRas    = whiteTexObj ? whiteTexObj->raster : NULL;
IDirect3DTexture9 *whiteTex = chars_rasterToD3DTex(whiteRas);   // may still be NULL
```

P2 - `chars.cpp:933-945` (U4): select by sampleability, keep the first rasterless texture only
for the receipt.

```c
RwTexture *matTex = NULL, *firstRasterless = NULL;
for(i...){
  RpMaterial *m = geom->matList.materials[i];
  if(!m || !m->texture) continue;
  if(m->texture->raster && chars_rasterToD3DTex(m->texture->raster)){ matTex = m->texture; break; }
  if(!firstRasterless) firstRasterless = m->texture;
}
```

P3 - `chars.cpp:968-1000` (U5, U6): choose a sampleable target and compare both layers
against it, including the degenerate cases.

```c
RwRaster *want = (matTex && matRas && matTexD3D) ? matRas
               : (whiteRas && whiteTex)          ? whiteRas
               : NULL;                       // explicit neutral, never a stale cur
bool mismatch = false;
if(want){
  if(cacheRas != want) mismatch = true;
  if(devTex != (IDirect3DBaseTexture9*)chars_rasterToD3DTex(want)) mismatch = true;
}else{
  mismatch = (cacheRas != NULL) || (devTex != NULL);   // clear both layers
}
if(mismatch){ cur = want; pair = NULL; }
```

P4 - `chars.cpp:1031-1036` (U7): bind what was decided, and make the unbind explicit.

```c
RwRaster *bindRas = (cur && chars_rasterToD3DTex(cur)) ? cur : whiteRas;
IDirect3DTexture9 *bindTex = chars_rasterToD3DTex(bindRas);
RwRaster *park = (bindRas == whiteRas) ? NULL : whiteRas;
RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)park);
RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)bindRas);
dev->SetTexture(0, bindTex);        // NULL is a deliberate unbind, not a cache artifact
```

P5 - `chars.cpp:1023-1028, 1410, 1427` (U8): bound the pair's lifetime to the span instead of
trusting it across frames. Clear `s_resyncLastRaster/Tex` in `chars_pedSpanOpen` and
`chars_pedSpanClose`; keep the device probe. (A destruction hook, `RwTextureDestroy` is already
wrapped at `normmap_stubs.cpp:18` / `normalmap_plugin.cpp:117`, would be the complete fix; span
scoping is the minimal one that removes use-after-free from the guard.)

P6 - `chars.cpp:1530` (U9): re-run `chars_PedStage0Resync(atomic)` immediately before the
second `RxPipelineExecute` (only when `dodual`, only when `config->pedTexResync`). This does not
fix the per-material bind (impossible here); it stops leg 1's last material from being leg 2's
entry state.

P7 - `chars.cpp:1238` (U10, optional): at the end of `chars_PedExitContract`, read stage 0 back
and normalise it with the same P4 rule, or at minimum emit the exit receipt (§3). The next
draw's resync repairs it, but the span currently leaks an unguarded state to every following
consumer.

P8 - `main.cpp:989` (U2): after the ped entry contract, call the same repair through a local
extern (main.cpp already declares `chars_PedAmbientEnter/Leave` locally at 887-888 because
`chars.h` is owned by another lane):

```c
extern void chars_PedStage0Resync(RpAtomic *atomic);
if(isPedPipe && config->pedTexResync)
    chars_PedStage0Resync(atomic);
```

P9 - `texdb.cpp:140, 289-290, 322` (U11): a local `sampleableWhite()` helper
(`gpWhiteTexture && gpWhiteTexture->raster ? gpWhiteTexture : nil`) used at both fallback
sites, and make `detailTextureLive` return false for a rasterless white. Also clear
`detailTextures[]` / `info->detail` in `chars_ReleaseDefaultPoolResources`'s caller path
(`postfx.cpp:6139`) or on device reset.

`chars.h:24-40` documents the levers but not the invariant; the contract text should state
that `pedTexResync` guarantees *sampleable* stage 0 or an explicit NULL, never a rasterless
fallback.

---

## 2b. Can a raster be destroyed mid-session while cached? (TXD eviction)

Yes for every raw cache; no for the atomic's own material while the atomic lives.

- **Atomic material texture: no.** `RpMaterial` holds the texture with an RW refcount while
  the atomic exists. `CTxdStore::RemoveTxd` destroys the dictionary, and `RwTextureDestroy`
  decrements refcounts: a texture still referenced by a live ped material survives the TXD
  unload.
- **`s_resyncLastRaster` / `s_resyncLastTex`: yes.** They hold no reference
  (`chars.cpp:908-909`) and can name a raster from a *previous* mesh (U5) or a previous frame.
  Once that mesh/TXD loses its last reference and is unloaded, the raster and its D3D texture
  are freed and the cache dangles. The guard at 1023-1028 then compares the device against a
  freed address; allocator reuse can make the comparison succeed and skip a needed repair.
- **In-session TXD churn is real in this tree:** `normalmap_plugin.cpp:878-918`
  (`LoadTxd`/`UnLoadTxd` -> `CTxdStore::RemoveTxd`) is called repeatedly while composing player
  textures (`:920-1113`). The game's own ped/vehicle TXD streaming does the same.
- **texdb detail cache:** safer, because `detailTxd` lives until shutdown and owns its
  textures (`texdb.cpp:960-983`), but `TexInfo::detail` can hold `gpWhiteTexture`, which is a
  game-owned global that can be NULL early and is never revalidated against a replacement.
- **`gpWhiteTexture`:** session-lifetime in practice, but it is a raw global
  (`gta.cpp:17`) with no ownership here; it is documented as possibly NULL/rasterless
  (`texdb.cpp:128-140`), and nothing prevents the game from replacing it on a TXD reload.
- **Device reset:** destroys DEFAULT-pool D3D textures while the `RwRaster` headers persist.
  `chars` clears its pair at 1703-1704, but `detailTextures[]` and `TexInfo::detail` are not
  cleared anywhere.

What would invalidate the cache: (1) a hook on `RwTextureDestroy`/`RwRasterDestroy` (both
already wrapped in this tree: `normmap_stubs.cpp:18`, `normalmap_plugin.cpp:117`,
`gta.cpp:80`); (2) holding a refcount on the cached texture; (3) span-scoped lifetime (clear
at `chars_pedSpanOpen/Close`); (4) the device-reset clear that already exists at
`chars.cpp:1703-1704`, extended to texdb; (5) the per-call device probe (961-963), which
catches device drift but not a freed-and-reused raster.

---

## 3. White-detection receipt that discriminates the remaining hypotheses in one run

The current `[PedWhite]` (`chars.cpp:979-988`) is 2-second throttled and carries
`atomic, mats, cache, dev, matRas, name` only. It cannot tell a rasterless white from a
rasterless material, a stale `cur` from a device divergence, or our bind from the pipeline's
per-material bind. Replace it with a bounded per-atomic sequence (first 16 ped atomics of the
frame, then an aggregate), one line each:

```
[PedWhite] f=%u seq=%u a=%p cl=%p mats=%d m='%s'
  matTex=%p matRas=%p matD3D=%p cur=%p curD3D=%p dev=%p
  gpW=%p gpWRas=%p gpWD3D=%p
  h: cacheNull=%d devNull=%d noMat=%d rasLess=%d d3dLess=%d stale=%d whiteTgt=%d guard=%d mis=%d
  act=%d pair=(%p,%p) postDev=%p postD3D=%p
[PedWhiteSum] f=%u atomics=%u nullDevEntry=%u nullDevPost=%u whiteEntry=%u whitePost=%u
  rasLess=%u d3dLess=%u stale=%u guardHit=%u mis=%u pinned=%u
```

Field sources: `f = s_pedAmbFrame`; `cur/matTex/matRas/matD3D/gpW/gpWRas/gpWD3D` as computed
in the resync; `dev = device->GetTexture(0)` at entry (release it, as 1045-1046 does);
`postDev/postD3D` = the same read after `RxPipelineExecute` (after 1527, and again after 1530
when dual); `act` = 0 none, 1 park+set, 2 raw pin, 3 park+set without pin, 4 guard return;
`pair` = `(s_resyncLastRaster, s_resyncLastTex)` after the call.

One run discriminates:

| Hypothesis | Signature |
|---|---|
| H1 white fallback rasterless/NULL | `gpWRas=0` or `gpWD3D=0`, `whiteTgt=1`, `act=3` |
| H2 material texture has no raster | `rasLess=1`, `matRas=0` |
| H3 raster exists, D3D texture missing | `d3dLess=1`, `matRas!=0`, `matD3D=0` |
| H4 stale previous-mesh raster | `stale=1`, `mis=0`, `act=1` |
| H5 cache/device divergence | `cur!=0 && dev!=curD3D` at entry, `act=1/2` |
| H6 pipeline leaves stage 0 bad | `dev!=0` at entry but `postDev=0` (or `postDev=white`) |
| H7 guard false hit | `guard=1` while `curD3D != pair.tex` or `pair.ras` no longer matches a live material |

`postDev` is the key field: it separates everything our repair can own (H1-H5, H7) from the
per-material bind that only the game pipeline can produce (H6). The bounded `seq` (instead of
the 2 s throttle) keeps atomics in order so a white ped's material sequence is visible in full.
