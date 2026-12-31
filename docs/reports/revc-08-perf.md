# RC8 - ReVC particle performance analysis

Read-only lane. Date 2026-12-20. The only file written is this report.

Task path: `E:/dev/dave/releases/GTASource/GTA SA RE/re3-master`.
Resolved path: **`E:/dev(dave)/releases/GTASource/GTA SA RE/re3-master`** - the directory
on disk is literally `dev(dave)` (parentheses), so every path below uses it. The
copy is the shared re3/reVC tree (GTA III + Vice City), so the files analysed are
the Vice City (ReVC) particle code.

All numbers are either **[V]** (read directly from source or derived from validated
struct sizes) or **EST** (estimated; assumption stated). No profiling was run - this
is a static cost model.

Files read: `src/renderer/Particle.cpp` (2534 lines), `Particle.h`, `ParticleMgr.cpp/.h`,
`ParticleType.h`, `Sprite.cpp`, `src/core/Fire.cpp/.h`, `src/objects/ParticleObject.cpp/.h`,
`src/renderer/Weather.cpp` (rain), `src/renderer/Glass.cpp` (shard system, skimmed),
`src/core/config.h`, `src/core/main.cpp` (render order), `src/fakerw/fake.cpp` (Im2D mapping).

---

## 1. Inventory and pool sizes

| Pool / limit | Value | Anchor |
|---|---|---|
| Live particles, global | **750** fixed array | `Particle.cpp:25` `#define MAX_PARTICLES_ON_SCREEN (750)`, `:152` `CParticle gParticleArray[...]` |
| Particle types (systems) | **83** (`MAX_PARTICLES = 83`) | `ParticleType.h:3-92`; confirmed by `ParticleMgr.h:136` `VALIDATE_SIZE(cParticleSystemMgr, 0x2FFC)` = 83 x 0x94 |
| Per-type config block | 148 B (`0x94`) | `ParticleMgr.h:26-69`, `:71` |
| `CParticle` instance | **88 B (`0x58`)** | `Particle.h:108` |
| Particle array footprint | 750 x 88 = **66 KB** | derived [V] |
| Particle emitters (ParticleObject) | **70** | `ParticleObject.h:7`, `:95` |
| Fire slots | **40** | `config.h:110` `NUM_FIRES = 40`, `Fire.h:36` |
| Falling-glass panes / glass entities | **45 / 32** | `config.h:114-115`, `Glass.h` |
| Sprite batch size | **64 sprites** = 384 vertices | `Sprite.cpp:50-52` |

Allocation model [V]: one global free list (`m_pUnusedListHead`, `Particle.cpp:232`),
O(1) pop on `AddParticle` (`:893-896`, `:1116-1120`) and O(1) push back on removal
(`:2316-2327`). Live particles hang off 83 per-type singly-linked lists
(`psystem->m_pParticles`, `ParticleMgr.h:68`).

**There is no per-type quota.** When the pool is empty `AddParticle` returns `nil`
silently (`Particle.cpp:895-896`): whichever system spawns first in the frame wins and
everything later in the frame is dropped. Rain, fire and smoke all compete for the
same 750 slots.

---

## 2. Per-frame CPU cost model

### 2.1 Update (`CParticle::Update`, `Particle.cpp:1125-1786`) [V anchors, EST cycles]

Fixed cost per frame:

- 6 x `pow()` for friction factors (`:1132-1137`) - trivial but unconditional.
- `CParticleObject::UpdateAll()` (`:1139`) walks the close list every frame and the
  far list round-robin (see section 5).
- Outer loop over **all 83 types** (`:1160`) even when empty - one pointer test each.

Per live particle, the inner body (`:1170-1784`) does vector integrate, wind, size
expansion, friction switch, gravity, fade timers, rotation and animation counters.
EST ~100-300 cycles/particle -> **~0.04-0.15 ms for a full 750 pool** on a 3 GHz core.

The expensive outliers are collision queries:

| Site | Cost |
|---|---|
| `ZCHECK_FIRST` at spawn - `CWorld::ProcessVerticalLine` (`:1051`) | 1 vertical line test per spawned particle of that type |
| `ZCHECK_BUMP_FIRST` at spawn - `CWorld::FindGroundZFor3DCoord` (`:1076`) | 1 ground query |
| `ZCHECK_STEP` **per particle per frame** (`:1594`, `:1686`) | 1 vertical line test per particle per frame |

EST 1-5 us per vertical line test -> a single rainy/debris system holding 100
`ZCHECK_STEP` particles costs **0.1-0.5 ms/frame by itself**. This is the dominant
update-side cost, not the arithmetic.

Rain also spawns through the same pool: `CWeather::AddRain` (`Weather.cpp:427-511`)
emits `5*Rain` x 3 2D drops + one splash site with `(2*Rain + 15)` splashes per frame
(`:458-459`, `:461-510`), and each splash site runs its own `ProcessVerticalLine`
(`:498`). At full rain that is ~32 spawns/frame and 5 line tests/frame.

### 2.2 Spawn (`AddParticle`, `:872-1123`) [V anchors]

Per spawn: ~80 lines of setup, ~6-20 RNG calls, optional collision query, optional
`CReplay::RecordParticle` (`:891`). Smoke-family types are additionally gated to every
other frame (`:877-888`, `nParticleCreationInterval & CTimer::GetFrameCounter()`).
EST ~0.2-1 us per spawn without collision, several us with.

### 2.3 Render (`CParticle::Render`, `:1788-2306`) [V anchors, EST]

Per drawn particle: `CalcScreenCoors` (matrix multiply + divide, `:2057`,
`Sprite.cpp:26-48`), **2 RNG calls** for texture stretch (`:2100-2101`), a long
type-dispatch chain, then 6 vertices written by function calls
(`Sprite.cpp:252-267`, 8 setters x 6 verts). EST ~0.2 us/particle -> **~0.15 ms at 750**.

Per batch: `FlushSpriteBuffer` -> `RwIm2DRenderPrimitive` (`Sprite.cpp:70-81`) ->
`im2d::RenderPrimitive` (`fakerw/fake.cpp:423-424`) = one dynamic-VB lock/copy
(<=12 KB) + one draw. EST 2-10 us native D3D9, **10-30 us through DXVK**
(project assumption, `oe-fire-perf.md:41-42`: 5-20 us/draw CPU).

### 2.4 Cost summary [EST]

| Component | Typical scene | Heavy (fire + rain + traffic smoke) | Worst (750 pool full) |
|---|---|---|---|
| Update arithmetic | 0.02 ms | 0.08 ms | 0.15 ms |
| Collision queries | 0.01 ms | 0.2-0.5 ms | 0.5-1.5 ms |
| Render vertex build | 0.03 ms | 0.15 ms | 0.15 ms |
| Draw calls (see 3) | 0.1-0.2 ms | 0.3-0.6 ms | 0.8-2.5 ms (83+ flushes under DXVK) |
| **CPU total** | **~0.2 ms** | **~0.8-1.3 ms** | **~1.6-4.3 ms** |
| GPU fill (see 4) | <0.1 ms | 0.3-1 ms | 1-4 ms |

---

## 3. Draw batching

[V] `SPRITEBUFFERSIZE 64` (`Sprite.cpp:50`): every sprite is expanded on the CPU to 2
triangles / 6 vertices into a static array, and the buffer flushes when 64 sprites are
queued (`Sprite.cpp:264-266`) or on demand.

Flush points inside the particle pass:

| Trigger | Anchor |
|---|---|
| Blend/dark mode changes between types | `Particle.cpp:1829-1832` |
| Texture (raster) change | `:1852-1859`, `:1871-1879` (per animation frame too) |
| **End of every type loop** | `:2295` `CSprite::FlushSpriteBuffer()` |
| 2D types also toggle z-test around each flush | `Sprite.cpp:73-76`, set at `:573`, `:585` |

The `:2295` flush is unconditional per type, so **a type holding a single particle
costs its own draw call**. With 83 types each holding one particle that is **83 draw
calls for 83 sprites**; the same 83 sprites in one batch would be **2 draws**. Worst
case at full pool with evenly spread types: 83 + overflow flushes. Best case (all rain
in one type): 750/64 = 12 draws.

Since every particle is drawn in type order with no sort, additive particles are
order-independent (correct by luck), while alpha-blended (`DRAW_OPAQUE`) types are
drawn in arbitrary order with z-write off (`:1795`) - correct colour, wrong
occlusion. No depth sort exists anywhere.

State setup per frame: 7 `RwRenderStateSet` at entry (`:1792-1798`) and 5 restores at
exit (`:2299-2303`). librw caches states, so repeated sets are cheap, but each real
blend-state transition can force a pipeline change under DXVK.

---

## 4. Overdraw analysis - additive smoke and fire

[V] Blend modes (`Particle.cpp:1834-1847`): `DRAW_OPAQUE` -> SrcAlpha/InvSrcAlpha;
otherwise **`DRAW_DARK` -> SrcAlpha/ONE, everything else -> ONE/ONE (additive)**.
Additive consumes the full quad area regardless of alpha - no discard, no early-out.
Z-test is on, z-write off (`:1795`), so particles are rejected only by the opaque
world (early-z still helps for occluded ones), but never reject each other: all
overlapping quads are shaded and blended.

Quad size: half-extent = `m_fSize * w`, with `w = fovScale * SCREEN_WIDTH / z`
(`Sprite.cpp:26-48`). Full quad area therefore scales as **1/z^2**:

`area_px ~= 4 * fSize^2 * (1920*1080) / z^2`

| Distance z | fSize | Quad px | Screens (2.07 Mpx) |
|---|---|---|---|
| 20 m | 1.0 | 20.7k | 0.010 |
| 10 m | 1.0 | 82.9k | 0.040 |
| 10 m | 2.0 | 331.8k | 0.160 |
| 5 m | 1.0 | 331.8k | 0.160 |
| 5 m | 2.0 | 1.33 M | 0.64 (capped for smoke at ~0.52) |

The only overdraw control is a **screen-size cap for 8 smoke types**
(`fParticleScaleLimit = 0.5`, `Particle.cpp:239`, applied at `:2104-2106`): a banned
type is skipped only if its half-extent exceeds half the screen. Flame, fireball,
heat-haze, splash and all other types have **no cap at all**.

Screen-coverage scenarios [EST]:

| Scenario | Quads | Avg quad | Covered px | Screens |
|---|---|---|---|---|
| Single burning car, 30 flames + 20 smoke at 8-15 m | 50 | 120k | 6.0 M | 2.9 |
| Busy firefight / several fires | 200 | 80k | 16 M | 7.7 |
| Full pool, near camera, smoke cap hit | 750 | 520k | 388 M | **187** |
| Full pool, no cap (non-banned types) | 750 | 2.07 M | 1.55 G | **750** |

The 187-750 screen ceiling is theoretical but the cap arithmetic is exact: the smoke
cap allows 0.52 Mpx per sprite and nothing limits the other 75 types.

GPU time on the project's reference GPU (GTX 1070 figures reused from
`oe-fire-perf.md:32-42`: ~128 Gpx/s ROP, 1 screen = 0.016 ms ROP):

| Screens | ROP ms |
|---|---|
| 3 | 0.05 |
| 8 | 0.13 |
| 20 | 0.33 |
| 187 | 3.0 |

Texture traffic is one fetch per pixel from small, cached, uncompressed-atlas sprites,
so this is ROP/ALU bound, not bandwidth bound. On the 7 ms healthy baseline the 15%
line is 1.05 ms (`oe-fire-perf.md:56-69`) -> **~65 screens of additive overdraw is the
ceiling** with a trivial shader. Vanilla VC sits at 3-8 screens normally and can blow
past 20 in a big fire, which is 30-50% of the strict budget in one pass.

The 2004-hardware view is the opposite: on a GeForce 3/PS2-class part with ~1-2 Gpx/s,
8 screens = 16 Mpx = 8-16 ms. That is why the original design is so frugal (tiny
textures, aggressive fade) and why it is not a template for fill-heavy modern effects.

---

## 5. LOD and culling

| Mechanism | Behaviour | Anchor |
|---|---|---|
| Emitter close/far LOD | within 100 m (2D sq) -> updated every frame; beyond -> far list, updated **1/32 frames** round-robin | `ParticleObject.cpp:430-472` (`frame = FrameCounter & 31`, `:448`, `:459-463`), `:478`, `:490-491`; promotion back at `:1052-1057` |
| Emitter cap | 70 objects total across both lists | `ParticleObject.h:7` |
| Creation range cull | per type, `m_fCreateRange` (already squared at parse) vs squared camera distance, tested **at spawn only** | `Particle.cpp:900`, `ParticleMgr.cpp:232-233` |
| Screen-size cap | 8 smoke types, 0.5 screen | `Particle.cpp:2104-2106` |
| 2D clip | `CLIPOUT2D` types removed when outside screen + 10 px, in update | `:1404-1412` |
| Near/far cull | `CalcScreenCoors` rejects z <= near+1 or z >= far | `Sprite.cpp:31-32` |
| Frustum cull (x/y) | **none** - off-screen sprites are clamped to the screen rect (degenerate quads) but still submitted | `Sprite.cpp:229-246` |
| Distance fade / LOD per particle | none | - |

So the LOD budget is spent on *emitters*, not *particles*: a fountain 101 m away stops
emitting almost entirely, but a single 750-particle rain burst at your feet is never
reduced.

---

## 6. The fire manager (cross-ref `oe-fire-perf.md`)

[V] 40 fire slots (`config.h:110`), linearly scanned every frame
(`Fire.cpp:313-319`). Each active fire spawns a `PARTICLE_CARFLAME` **plus** a
`PARTICLE_CARFLAME_SMOKE` every 80 ms (200/400 ms when wet or extinguished,
`Fire.cpp:117-118`, `:131-138`), adds one point light (`:156`) and, for script fires
with no entity, one additive static shadow (`:150`).

Arithmetic: 12.5 spawns/s x 2 particles = **25 particles/s per fire**; 40 fires = 1000
particles/s. With EST 1-3 s lifetimes that is 1000-3000 live particles from fires
alone against a 750 pool -> **roughly 8-20 simultaneous fires saturate the entire
particle pool** and silently starve rain, smoke and everything else. The smoke half is
halved by the every-other-frame gate (`Particle.cpp:877-888`), but the order of
magnitude stands.

This is the same "budget, not capability" conclusion as `oe-fire-perf.md` (section
6): the 15% frame budget, not shader slots, is what binds. There, T1 billboards pass
everywhere and T2 needs caps; here, the vanilla system already runs out of *pool*, not
of pixels.

---

## 7. What our overhaul should copy or avoid

Cross-ref `oe-fire-perf.md` sections 1.3, 5.1 and 6 (fill-bound; half-res is the
biggest lever; T1 always safe, T2 with caps).

### Copy

1. **Fixed pool + O(1) intrusive free list** (`Particle.cpp:232`, `:893-896`,
   `:1116-1120`, `:2326-2327`). No allocation in the frame loop, deterministic memory.
2. **Emitter distance LOD with a far list serviced 1/N frames**
   (`ParticleObject.cpp:430-472`). Cheap, invisible, and exactly the pattern our
   emitter side should adopt. Our GPU pool currently has no such staging.
3. **Creation-range cull with squared distance** (`:900`) - one compare, no sqrt.
4. **Additive-by-default so no sorting is needed** (`:1844-1846`). If we add a
   translucent mode we must sort (`oe-particles.md` section 5 already notes this).
5. **Screen-size cap for the big soft smoke types** (`:2104-2106`) - crude (binary
   ban, not fade) but it is the difference between 8 and 187 screens worst case.
6. **Per-type config block carrying texture pointer + all simulation constants**
   (`ParticleMgr.h:26-69`) - data-driven, one struct, no per-particle config lookups.

### Avoid

1. **One flush per type** (`:2295`). Batch by (blend, atlas) across types instead:
   the same 83 sprites become 2 draws. Under DXVK this is the largest CPU-side win.
2. **A single global quota-less pool.** Rain and fire fight over 750 slots and the
   loser vanishes without a counter. Give each family a soft quota plus a global cap.
3. **Per-particle collision every frame** (`:1594`, `:1686`). Do collision at spawn
   only, or against an analytic ground plane, or amortised over frames.
4. **RNG in the render path** (`:2100-2101`, plus per-type random stretch). It makes
   output non-deterministic per frame and defeats any reproducibility.
5. **No x/y frustum cull** (`Sprite.cpp:229-246`): clamp-to-screen still submits
   degenerate triangles and burns vertex work.
6. **`pow()` per frame for six constants** (`:1132-1137`) - precompute on time-step
   change.
7. **Size formulas before the cap test** - in the 2D path the rect uses `h` where `w`
   was meant (`Sprite.cpp:575` `CRect rect(x - w, y - h, x + h, y + h)`). Do not
   photocopy this function.

### For our stack specifically

Our `particles_gpu` pool is 1024 max / 512 default (`particles_gpu.h:37-39`), ~1.4x
ReVC's 750 at max, and has no draw path yet (`oe-particles.md` section 2.2). The draw
port is the moment to get batching right: one atlas, one quad batch, one draw for
additive, a sorted batch only for translucent. `oe-fire-perf.md`'s fill model says
half-res (`fireFxHalfRes`) is the single biggest lever; the ReVC numbers agree - fill
scales with 1/z^2 per particle and there is no LOD on particles at all, only a crude
size cap.

---

## 8. Matrix rows

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| RC8-1 | Particle pool + allocation | 750-slot fixed array, O(1) free list, 83 per-type lists, **no per-type quota** (`Particle.cpp:25,152,232,893-896,1116-1120`) | n/v | Ring pool, 1024 cap / 512 default, no quota (`particles_gpu.h:37-39`) | **copy O(1) pool, add soft per-family quota** | S |
| RC8-2 | Draw batching | 64 sprites/batch but flush per type/texture/anim-frame -> up to 83 draws for 83 sprites (`Sprite.cpp:50,70-81`; `Particle.cpp:1832,1857,1876,2295`) | Shares the buffered CSprite flush at `0x70CF20` (our tree: `coronaShield.cpp:689-691`) | No draw path yet; one wake quad batch planned | **avoid per-type flush; one batch per (blend, atlas)** | M |
| RC8-3 | Emitter LOD / culling | Close <100 m every frame, far list 1/32 frames; spawn-time range cull; no x/y frustum cull (`ParticleObject.cpp:430-472,478,490-491,1052-1057`; `Particle.cpp:900`; `Sprite.cpp:229-246`) | n/v | None (spawns follow wake flushes) | **copy the close/far staging** | S |
| RC8-4 | Overdraw control | Additive ONE/ONE default, z-write off, no inter-particle rejection; 0.5-screen cap for 8 smoke types only (`Particle.cpp:1795,1844-1846,2104-2106`) | n/v | None | **adapt: keep cap, add half-res + per-frame px budget** | M |
| RC8-5 | Per-frame collision in update | `ProcessVerticalLine` per particle per frame under `ZCHECK_STEP` (`Particle.cpp:1594,1686`), per spawn under `ZCHECK_FIRST` (`:1051`) | n/v | None | **avoid per-frame; spawn-time or analytic ground only** | S |

SA column entries are `n/v` (not verified) wherever the SA source is not available in
this checkout; the one filled entry is anchored in our own tree. Effort scale follows
the house style: **S** <= half a day, **M** = 1-3 days, **L** = needs new render
targets/hooks (`oe-particles.md:56`).
