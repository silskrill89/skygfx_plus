# ReVC particle rendering path (re3-master) - RC4 report

Read-only survey of the ReVC particle/corona/sprite **rendering** path, compared with our
sprite-flush shield and CSprite wrapper. No code was modified; this document is the only
artifact.

## Sources

| File | Lines | Role |
|---|---|---|
| `re3-master/src/renderer/Particle.cpp` | 2534 | `CParticle` pool, `Update()`, **`Render()`** |
| `re3-master/src/renderer/Particle.h` | 108 | `CParticle` layout, `Render()` declaration |
| `re3-master/src/renderer/ParticleMgr.h/.cpp` | 138 / 255 | per-type descriptor + CFG load |
| `re3-master/src/renderer/ParticleType.h` | 92 | 83 particle types (`MAX_PARTICLES=83`) |
| `re3-master/src/renderer/Coronas.cpp/.h` | 958 / 105 | `CCoronas::Render`, `RenderReflections`, `RenderSunReflection` |
| `re3-master/src/renderer/Sprite.cpp/.h` | 603 / 31 | `CSprite` Im2D batcher used by particles and coronas |
| `re3-master/src/renderer/Sprite2d.cpp/.h` | 433 / 54 | HUD/font Im2D sprites (not particles; context) |
| `re3-master/src/renderer/RenderBuffer.cpp/.h` | 52 / 25 | shared Im3D vertex/index accumulator |
| `re3-master/src/renderer/MBlur.cpp` | ~1000 | `AddRenderFx` queue + stencil overlay (water/blood/heat-haze) |
| `re3-master/src/objects/ParticleObject.cpp/.h` | 1345 / 111 | emitter object (no draw path) |
| `re3-master/src/core/main.cpp`, `main.h` | - | frame render order, render-group macros |

Root: `E:/dev/dave/releases/GTASource/GTA SA RE/` (this checkout lives under the
`dev(dave)` directory).

**Tree identity:** the README calls this **reVC** (miami branch); `GTA_VERSION` is
`GTAVC_PC_11` (`src/core/config.h:164`). The folder name "GTA SA RE" is misleading.
The SA column below is sourced from `gta-reversed-master` where a matching file exists.

---

## 1. Rendering pipeline map

### 1.1 Frame order (where particles sit)

`RenderScene` (`src/core/main.cpp:1353`) draws clouds, horizon, roads, corona reflections,
world, peds, vehicles, water and fading entities. The effects phase follows
(`src/core/main.cpp:1323-1339`):

```
CGlass::Render()                      1323
DefinedState()                        1325
CCoronas::RenderSunReflection()        1326
CWeather::RenderRainStreaks()         1327
CWaterCannons::Render()               1329
CAntennas::Render()                   1330
CSpecialFX::Render()                  1331
CRopes::Render()                      1332
CCoronas::Render()                    1333   <- immediate corona sprites
CParticle::Render()                   1334   <- the particle batch
CPacManPickups::Render()              1335
CWeaponEffects::Render()              1336
CPointLights::RenderFogEffect()        1337
CMovingThings::Render()               1338
CRenderer::RenderFirstPersonVehicle()  1339
```

`CParticle::Update()` runs in the game update (`src/core/Game.cpp:906`), not here.
`CMBlur`'s queued screen FX are drawn later inside the motion-blur/postfx pass
(`CMBlur::RenderMotionBlur` -> `OverlayRenderFx`, `MBlur.cpp:505-506`).

The `PUSH_RENDERGROUP`/`POP_RENDERGROUP` pairs are a debug profiler only
(`main.h:3-12`, `RwHelpder.cpp`), not a sort or state mechanism.

### 1.2 How particles become geometry

**There is no `RpParticle` path in ReVC.** A full-tree grep for `RpParticle` over
`src/` + `vendor/` returns nothing; the librw submodule is empty in this checkout, so
there is no RenderWare particle plugin at all. `CParticleObject` is a pure emitter
(`ParticleObject.h:46` derives `CPlaceable`; the .cpp has no `Render` method - only
`UpdateAll`/`UpdateClose`/`UpdateFar`, `ParticleObject.cpp:429-474, 1040`).

Every visible particle is a **screen-space fixed-function quad**:

1. World position -> screen (`CSprite::CalcScreenCoors`, `Sprite.cpp:26-48`; or already
   screen-space for `DRAWTOP2D`, `Particle.cpp:1882-2049`).
2. Quad vertices are written into a static CPU array
   (`SpriteBufferVerts[64*6]`, `Sprite.cpp:50-53`).
3. The batch is flushed through `RwIm2DRenderPrimitive(rwPRIMTYPETRILIST, ...)`
   (`Sprite.cpp:75, 78`).

The vertex is `RwIm2DVertex`: pre-transformed XYZRHW + diffuse + 1 UV set with a
per-vertex reciprocal camera Z for perspective-correct texturing:

```cpp
// Sprite.cpp:132-141
RwIm2DVertexSetScreenX(&verts[i], xs[i]);
RwIm2DVertexSetScreenY(&verts[i], ys[i]);
RwIm2DVertexSetScreenZ(&verts[i], screenz);        // mapped from view z
RwIm2DVertexSetCameraZ(&verts[i], z);              // view-space z
RwIm2DVertexSetRecipCameraZ(&verts[i], recipz);
RwIm2DVertexSetIntRGBA(&verts[i], r*intens>>8, g*intens>>8, b*intens>>8, a);
RwIm2DVertexSetU(&verts[i], us[i], recipz);
RwIm2DVertexSetV(&verts[i], vs[i], recipz);
```

The screen Z mapping (`Sprite.cpp:126-130`) is the standard near/far remap of view z,
so depth testing works against the normal 3D depth buffer even though the quad is 2D.

**The only 3D immediate-mode geometry path in the tree** is `RenderBuffer`
(`RenderBuffer.h:12-25`, `RenderBuffer.cpp:22-52`): a 512-vertex / 1024-index CPU
Im3D array flushed with `RwIm3DTransform(..., rwIM3D_VERTEXUV)` +
`RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST, ...)`. It is used by shadows, glass,
weather, collision debug, screen droplets and `CCoronas::RenderSunReflection`
(`Coronas.cpp:642-644`) - **not** by particles.

**Custom vertex buffers** are all static CPU arrays owned by game code; the device
buffers belong to librw's Im2D/Im3D implementations:

| Buffer | Where | Size |
|---|---|---|
| `SpriteBufferVerts` | `Sprite.cpp:52` | 64 quads x 6 verts |
| `verts[4]` (immediate quad) | `Sprite.cpp:53` | 1 quad |
| `vertexbufferX[2]` (streaks) | `Coronas.cpp:244` | 2 verts |
| `TempVertexBuffer` (Im2D/Im3D union) | `RenderBuffer.cpp:8`, `.h:15-19` | 512 verts |
| `TempBufferRenderIndexList` | `RenderBuffer.cpp:9` | 1024 indices |
| `fxRect/fxType/fxZ` | `MBlur.cpp:532-534` | 64 entries |

### 1.3 `CParticle::Render()` - the batch loop (`Particle.cpp:1788-2306`)

Entry state (`1792-1798`), then `CSprite::InitSpriteBuffer2D()` (`1800`), then a flat loop
over **all 83 systems** (`1806`):

```cpp
for (int32 i = 0; i < MAX_PARTICLES; i++) {
    tParticleSystemData *psystem = &mod_ParticleSystemManager.m_aParticles[i];
    ...
    if (particle) {
        // blend-flag change -> FlushSpriteBuffer + set new blend pair  (1829-1850)
        // texture frame change -> FlushSpriteBuffer + bind raster       (1852-1861)
    }
    while (particle != nil) {
        ... // 2D branch (DRAWTOP2D) or 3D branch
        particle = particle->m_pNext;                                   // 2292
    }
    CSprite::FlushSpriteBuffer();                                      // 2295 - per system
}
```

Key properties:

- **No sorting of any kind** (no `qsort`/`Sort` in `Particle.cpp`, `Coronas.cpp` or
  `Sprite.cpp`). Order is system index order, then list order. Depth is handled by the
  z-test, not by ordering.
- **Flush triggers:** blend-flag change (`1829-1832`), texture-frame change
  (`1857, 1876`), buffer full (`Sprite.cpp:265-266, 318-319, ...`), and **end of every
  system** (`2295`). The last one means up to 83 draw calls even if each system has one
  particle.
- **Blend flags are sticky across systems:** the local `flags` (`1802`) starts as
  `DRAW_OPAQUE` and is only updated on a transition (`1849`).
- **Per-particle texture frame:** `frames[particle->m_nCurrentFrame]` (`1873`) is indexed
  only when `m_nFinalAnimationFrame != 0` and `frames != nil` (`1871`).
- **Alpha-0 particles are skipped** (`1868-1869`).
- **Some systems never draw sprites:** engine smoke/steam/exhaust/dust are
  `particleBanned` for the size-limit test (`1815-1825`), and water/blood/heat-haze go to
  the `CMBlur` queue instead (`1937, 1963, 1977, 2013, 2138`).
- **Two geometry branches:** `DRAWTOP2D` uses the 2D vertex path
  (`RenderBufferedOneXLUSprite2D[_Rotate_Dimension]`, `2025, 2037`), everything else uses
  the 3D-screened path (`RenderBufferedOneXLUSprite[_Rotate_Dimension]`, `2144, 2191,
  2237, 2252, 2264, 2277`).
- Trail modes `SCREEN_TRAIL`/`SPEED_TRAIL`/`VERT_TRAIL` stretch the quad along the
  previous screen position or velocity (`2154-2261`); `SCREEN_TRAIL` reuses
  `m_fZGround`/`m_fExpansionRate` as the previous screen X/Y (`2202-2203`, fields at
  `Particle.h:20,29`).

Known in-tree defects on this path (useful as "do not copy" notes):

| Where | Defect |
|---|---|
| `Sprite.cpp:575` | `CRect rect(x - w, y - h, x + h, y + h)` - right edge uses `h`, not `w` |
| `Particle.cpp:1919, 1944, 2085` | `int32 timeLeft = (destroy - now) / destroy` - integer division, almost always 0 |
| `Sprite.cpp:73-79` | `m_bFlushSpriteBufferSwitchZTest` is batch-global and set by the *last* call, so one 2D particle turns z-test OFF for a mixed 3D+2D batch |
| `Particle.cpp:2295` | flush per system defeats batching across systems with the same texture/blend |

### 1.4 Sorting

There is **no sorting** anywhere in the particle/corona/sprite path: no `qsort`, no
`Sort`, no depth-key pass in `Particle.cpp`, `Coronas.cpp` or `Sprite.cpp`, and no
render-order list in `Renderer.cpp`. Draw order is purely structural:

1. frame order: world -> transparent world -> effects -> postfx (`main.cpp:1323-1339`);
2. `CParticle::Render`: system index `0..82`, then each system's intrusive list
   (`Particle.cpp:1806, 1864, 2292`);
3. `CCoronas::Render`: corona slot `0..55` (`Coronas.cpp:262`, `NUMCORONAS` at
   `config.h:84`).

Correct occlusion comes from the z-test (`screenz` per vertex, `Sprite.cpp:126-130`), not
from draw order. Additive sprites are order-independent by construction; alpha-blended
ones can pop when the list order changes. ReVC's only ordering heuristic is the
batching flush on texture/blend change.

### 1.5 Blend states

| Producer | SRC / DST | ZWRITE | ZTEST | VERTEXALPHA | Anchor |
|---|---|---|---|---|---|
| `CParticle::Render` entry | SRCALPHA / INVSRCALPHA | FALSE | (inherited) | TRUE | `Particle.cpp:1792-1798` |
| particle system `DRAW_OPAQUE` | SRCALPHA / INVSRCALPHA | - | - | - | `1834-1838` |
| particle system `DRAW_DARK` | SRCALPHA / ONE | - | - | - | `1841-1843` |
| particle system default | **ONE / ONE** | - | - | - | `1844-1846` |
| `CCoronas::Render` | **ONE / ONE** | FALSE | per-corona TRUE/FALSE | TRUE | `Coronas.cpp:257-260, 322-325` |
| `CCoronas::RenderReflections` | **ONE / ONE** | FALSE | FALSE | TRUE | `Coronas.cpp:453-459` |
| `CCoronas::RenderSunReflection` | **ONE / ONE** | FALSE | TRUE | TRUE | `Coronas.cpp:532-540` |
| `CMBlur::OverlayRenderFx` | SRCALPHA/ONE, then SRCALPHA/INVSRCALPHA or DESTALPHA/INVDESTALPHA | (inherited) | TRUE | TRUE | `MBlur.cpp:655-657, 673-683, 719-721, 737-739` |

`CCoronas::Render` leaves its ONE/ONE additive block live on exit - it only restores
`VERTEXALPHA=FALSE`, `ZTEST=TRUE`, `ZWRITE=TRUE` (`Coronas.cpp:434-436`).

### 1.6 Texture binding

- Corona textures: 9 rasters loaded from the `particle` TXD (`Coronas.cpp:57, 68-96`),
  bound per corona (`Coronas.cpp:332`) and per flare element (`377`).
- Particle textures: `tParticleSystemData::m_ppRaster` (`ParticleMgr.h:67`) points at a
  per-type array of frame rasters (bound in `CParticle::Initialise`,
  `Particle.cpp:501-669`; rasters declared `182-229`). Bound with
  `RwRenderStateSet(rwRENDERSTATETEXTURERASTER, curFrame)` at the batch splits
  (`1858, 1877`).
- No texture-stage state is ever touched by the particle/corona path - it relies on the
  fixed-function default `MODULATE(TEXTURE, DIFFUSE)`.
- Address mode: `rwTEXTUREADDRESSWRAP` and perspective correction are set once at
  `Particle.cpp:1792-1793`.

### 1.7 Per-particle vs batched draws

| Consumer | Batch | Draw calls |
|---|---|---|
| `CParticle::Render` sprites | 64 quads (`Sprite.cpp:50`) | 1 per 64 quads, **plus 1 per texture/blend change, plus 1 per system** (`2295`) |
| `CCoronas::Render` | none - immediate `RenderOneXLUSprite[_Rotate_Aspect]` (`342, 352, 378`) | 1 per corona + 1 per flare element |
| `CCoronas::Render` streaks | none - `RwIm2DRenderLine` (`430`) | 1 per streak segment (5 max) |
| `CCoronas::RenderReflections` | 64 quads | 1 per flush (`519`) |
| `CCoronas::RenderSunReflection` | Im3D buffer | 1 per `RenderStuffInBuffer` (`642-644`) |
| `CMBlur` water/blood/heat-haze | queue of 64 (`MBlur.cpp:530`) | up to 3 per fx (mask, copy, drops) |

### 1.8 Postfx FX queue (water / blood / heat haze)

`CMBlur::AddRenderFx` (`MBlur.cpp:548-591`) clips the rect to the screen, dedupes against
already-queued same-type rects, rejects the radar/HUD/vehicle-name/zone-name areas, and
queues `{rect, z, type}`. `OverlayRenderFx` (`594`) then:

1. enables the stencil buffer (`609-611`),
2. writes the fx mask (texture `gpDotRaster`/`gpHeatHazeRaster`, `ALWAYS/REPLACE`,
   `SRCALPHA/ONE`) (`637-657, 701-721`),
3. draws the front-buffer copy through the stencil (`EQUAL/KEEP`), with different
   blend pairs for blur on/off (`660-683, 729-739`),
4. disables the stencil (`744-746`).

State is not snapshotted: the caller (`RenderMotionBlur`) ends with a canonical reset
(`MBlur.cpp:508-514`).

### 1.9 State management summary (what is set vs restored)

| Function | Sets | Restores |
|---|---|---|
| `CParticle::Render` | texture-address wrap, perspective, fog OFF, zwrite OFF, vtx-alpha ON, SRCALPHA/INVSRCALPHA (`1792-1798`) | vtx-alpha OFF, zwrite ON, ztest ON, SRCALPHA/INVSRCALPHA (`2299-2303`). **Not** restored: fog, texture address/perspective, pre-entry blend |
| particle per-system switch | blend pair from flags (`1834-1847`) | nothing - next system re-evaluates from sticky `flags` |
| `CCoronas::Render` | zwrite OFF, vtx-alpha ON, ONE/ONE (`257-260`), ZTEST per corona, raster per corona | vtx-alpha OFF, ztest ON, zwrite ON (`434-436`). **Blend left ONE/ONE** |
| `CCoronas::RenderReflections` | fog OFF, zwrite OFF, ztest OFF, vtx-alpha ON, ONE/ONE, raster (`453-459`) | SRCALPHA/INVSRCALPHA, vtx-alpha OFF, zwrite ON, ztest ON (`521-525`). Fog not restored |
| `CCoronas::RenderSunReflection` | zwrite OFF, ztest ON, fog OFF/LINEAR, ONE/ONE, vtx-alpha ON, raster (`532-540`) | zwrite ON, ztest ON, SRCALPHA/INVSRCALPHA, fog OFF, vtx-alpha OFF (`646-648`) |
| `CMBlur::OverlayRenderFx` | ztest ON, vtx-alpha ON, stencil ON -> OFF, multiple blend pairs, rasters | stencil OFF only; caller resets (`508-514`) |

**Pattern:** ReVC never captures pre-entry state. Each function hard-codes an entry block
and a canonical exit block, and several states leak past exit. There is no concept of a
"producer window" or of cache-vs-device coherence - in ReVC the RW cache *is* the only
layer (librw D3D9), so a `RwRenderStateSet` is assumed to reach the device.

---

## 2. Our side - sprite flush shield / CSprite path

We do not render particles; we own the state discipline around the host game's Im2D
draws. The host is SA, whose `CSprite::FlushSpriteBuffer` is `0x70CF20`
(`gta-reversed-master/source/game_sa/Sprite.cpp:13, 48-70`), using a 384-quad buffer
(`Sprite.cpp:270-283`) and `RwIm2DRenderIndexedPrimitive` (SA) - vs ReVC's 64-quad,
non-indexed `RwIm2DRenderPrimitive` (`Sprite.cpp:50, 75`).

| Piece | Anchor | What it does |
|---|---|---|
| Flush-bracket capture | `src/render/spriteFlushShield.cpp:83-220` | 11 render states on 3 layers (rw cache / RW driver cache / raw device) + 8 texture stages + FVF/stream0/indices (AddRef'd) |
| Depth contract | `spriteFlushShield.cpp:226-244` | ZENABLE=TRUE, ZFUNC=LESSEQUAL through `pipeDeviceStateSet` |
| ZWRITE replay | `spriteFlushShield.cpp:254-272` | cross-layer heal + `_rwD3D9RenderStateFlushCache` before the raw pin |
| Blend/alpha replay | `spriteFlushShield.cpp:321-406` | park-and-set on every cached layer, sanitised blend factors, source order |
| Replay + REPLACE rewrite | `spriteFlushShield.cpp:414-521` | captured REPLACE (blend off) is rewritten to canonical normal-alpha, never replayed verbatim |
| Flush hook | `spriteFlushShield.cpp:635-763` | hooks both draw sites `0x70CF62`/`0x70CF9B` of `0x70CF20`; capture before draw, close in `__finally` |
| Postfx TempBuffer hook | `spriteFlushShield.cpp:768-788` | same bracket at `0x701FE9` |
| Window-close canonical resync | `spriteFlushShield.cpp:583-630` | after the producer body: canonical world signature on L1+L2+L3 |
| Producer window flags | `src/render/coronaShield.cpp:45-60, 191-195` | `g_inCoronasRender`, point-light depth, clouds depth |
| Per-draw raw shield | `coronaShield.cpp:197-306` | forces additive blend + zwrite OFF + depth contract right before the draw |
| CCoronas entry trampoline | `coronaShield.cpp:878-1019` | captures a 4-family snapshot, normalises BLENDOP, draws, restores |
| CPointLights body hook | `coronaShield.cpp:739-862` | body-scoped additive block + snapshot replay at exit |
| CSprite wrapper extension | `coronaShield.cpp:672-683` | runs the raw shield, then delegates to the main.cpp wrapper |
| Point-light colour wrapper | `src/core/main.cpp:1586-1691` | saturating colour, additive premultiply by intensity (`1667-1672`) |
| Effects-phase sweep | `src/core/main.cpp:2182-2288` | defers while a producer window is open (`2204-2211`), else pins the canonical alpha block |
| RenderEffects / PostFx hooks | `src/core/main.cpp:2294-2315, 2326-2337` | enter/exit sweep + frame-boundary close |
| State profiles | `src/render/statecontract.h:33-46`, `statecontract.cpp:129-163` | `SP_AdditiveGlow` = blend ON, ONE/ONE, zwrite OFF, ztest ON, LESSEQUAL |

Structural difference from ReVC:

- **Ownership instead of inline writes.** ReVC's producer sets its blend inline and
  leaks it; we mark a window (depth-counted) and hand the state back at the first flush
  after the body, then re-sync the world signature.
- **Three layers, not one.** ReVC's single RW cache is our L1; we additionally repair
  the RW driver cache (L2, `pending[]`/`applied[]`) and pin the raw device (L3).
- **Capture/restore instead of hard-coded exits.** We snapshot, replay in `__finally`,
  and rewrite a captured REPLACE. ReVC hard-codes.
- **No geometry of our own.** `particles_gpu.cpp` is an inert POD pool with no draw path
  and is not even in the build (`src/render/particles_gpu.cpp:349-351`; plan row FX-1).

---

## 3. Parity matrix

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| RD-1 | Sprite-batch flush state capture/restore | none - hard-coded entry/exit blocks, flush saves nothing (`Particle.cpp:1792-1798, 2299-2303`) | none - `FlushSpriteBuffer` toggles ztest only (`gta-reversed` `Sprite.cpp:48-70`) | full 11-state x 3-layer + 8 stages + geometry capture at both flush sites, replay in `__finally` (`spriteFlushShield.cpp:83-220, 414-521`) | keep - this is the stack's state backend | S |
| RD-2 | Producer-window ownership for corona / point-light / cloud bodies | none - each producer writes inline and partly leaks (`Coronas.cpp:434-436`) | none - `CCoronas` writes ONE/ONE into the rw cache only (`gta-reversed` `Coronas.cpp:190-197`) | depth-counted window + snapshot replay + frame-boundary close (`coronaShield.cpp:615-662, 739-862`) | keep / extend | M |
| RD-3 | Colour shaping at the additive sprite | none - full RGB added, intensity only in vertex colour (`Coronas.cpp:342-350`) | same family as ReVC | saturate + premultiply by intensity when ONE/ONE (`main.cpp:1605-1690`) | adopt as-is | S |
| RD-4 | Deferred screen-fx queue with stencil (water/blood/heat haze) | yes - 64-entry queue, stencil mask + front-buffer copy (`MBlur.cpp:530-591, 594-746`) | same `CMBlur` family | no dedicated hook; only the postfx-exit alpha sweep covers it (`main.cpp:2326-2337`) | gap - add a window around `OverlayRenderFx` | M |
| RD-5 | Particle vertex path / GPU batching | Im2D CPU quads, 64-quad buffer, flush per system (`Sprite.cpp:50`, `Particle.cpp:2295`) | Im2D CPU quads, 384-quad indexed buffer (`gta-reversed` `Sprite.cpp:270-283`) | shields the same Im2D path; `particles_gpu` inert and not in build (`particles_gpu.cpp:349-351`) | partial - finish the GPU draw path | L |

---

## 4. What our overhaul should adopt (ranked)

1. **Keep the flush bracket + producer window as the state backend (RD-1/RD-2).**
   Highest value, already ours: ReVC has nothing comparable and leaks state at three of
   four producers. Do not replace it with ReVC-style inline writes. (Effort: none; guard
   it with the existing `[FxAlpha]` no-drift logs.)
2. **Extend the window to `CMBlur::OverlayRenderFx` (RD-4).** The one ReVC mechanism we
   do not cover: stencil enable/disable, a front-buffer texture bind, and up to three
   different blend pairs inside one function. A capture/close bracket here closes the
   last unowned state block in the effects phase. (M)
3. **Adopt texture-keyed batching discipline in any new particle path (RD-5).**
   ReVC flushes on texture/blend change; our GPU path should group by
   (texture, blend, ztest) and flush once - and must *not* copy the per-system flush
   (`Particle.cpp:2295`) that turns 83 systems into 83 draw calls. (S, inside M2)
4. **Fix the batch-global ztest switch when touching the path.** `m_bFlushSpriteBufferSwitchZTest`
   (`Sprite.cpp:73-79`) applies the last caller's policy to the whole batch; split the
   batch on a policy change instead of inheriting it. (S)
5. **Port the 2D screen-space particle branch semantics (`DRAWTOP2D`) only if we add a
   particle renderer.** It is the one ReVC branch with genuinely different geometry
   (screen-space coords, `Particle.cpp:1882-2049`) and it comes with the batch-ztest
   hazard above. (M, after M2)
6. **Do not copy the hard-coded exit blocks or the immediate-mode corona draws.**
   ReVC's `CCoronas::Render` issues one draw per corona (`Coronas.cpp:342-378`) and leaves
   ONE/ONE live; batching coronas and restoring state is strictly better. (Reject)
