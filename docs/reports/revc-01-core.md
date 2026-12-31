# ReVC particle core (re3-master) - RC1 report

Read-only survey of the ReVC particle implementation. No code was modified.

## Sources

| File | Lines |
|---|---|
| `re3-master/src/renderer/Particle.h` | 108 |
| `re3-master/src/renderer/Particle.cpp` | 2534 |
| `re3-master/src/renderer/ParticleMgr.h` | 138 |
| `re3-master/src/renderer/ParticleMgr.cpp` | 255 |
| `re3-master/src/renderer/ParticleType.h` | 92 |
| `re3-master/src/objects/ParticleObject.h` | 112 |
| `re3-master/src/objects/ParticleObject.cpp` | 1345 |

Root: `E:/dev(dave)/releases/GTASource/GTA SA RE/`.

**Naming note:** there is no `CParticleMgr` class and no `ParticleSystems.*` file in either tree.
The manager role is split between `CParticle` (static functions + the particle pool, `Particle.h:7`)
and `cParticleSystemMgr` (the per-type data table, `ParticleMgr.h:73`). The SA-era
`CParticleSystems` concept is represented by these two classes plus `CParticleObject`.

**re3-miami copy:** all seven particle files in `re3-miami/src/...` are byte-identical to
re3-master (`diff -q` reports no differences for `Particle.cpp/h`, `ParticleMgr.cpp/h`,
`ParticleType.h`, `ParticleObject.cpp/h`). No `ParticleSystems` file exists in either tree
(`find -iname "*ParticleSystem*"` returns nothing).

## Class map

| Symbol | Where | Role |
|---|---|---|
| `CParticle` | `Particle.h:7` | One live particle (0x58 B) **and** the static owner of the pool, RNG/sin-cos tables, `Update()`, `Render()`, spawn helpers. |
| `tParticleSystemData` | `ParticleMgr.h:26` | Per-type descriptor (0x94 B): physical params, flags, colour fades, animation, raster frame array, and the head of that type's live particle list (`m_pParticles`). |
| `cParticleSystemMgr` | `ParticleMgr.h:73` | `tParticleSystemData m_aParticles[MAX_PARTICLES]` (0x2FFC B = 83 * 0x94). Loads `DATA/PARTICLE.CFG`. Global `mod_ParticleSystemManager` (`ParticleMgr.cpp:7`). |
| `CParticleObject` | `ParticleObject.h:46` | World emitter object (derives `CPlaceable`, matrix 0x48 B). Types in `eParticleObjectType` (`ParticleObject.h:10-34`), state in `eParticleObjectState` (`36-42`). |
| `CAudioHydrant` | `ParticleObject.h:97` | 8-slot binding between a hydrant `CParticleObject` and a DMAudio entity (`List[8]`, `ParticleObject.cpp:26`). |
| `CParticle::_Next` | `Particle.h:74` | Intrusive-list step that optionally removes the current particle. |
| `tParticleType` | `ParticleType.h:3-92` | 83 particle types (`PARTICLE_SPARK=0` .. `PARTICLE_HEATHAZE_IN_DIST=82`, `MAX_PARTICLES=83`). |

### Pools / globals

| Pool | Declaration | Capacity | Bytes |
|---|---|---|---|
| Particle instances | `gParticleArray[MAX_PARTICLES_ON_SCREEN]` `Particle.cpp:25,152` | 750 | 750 * 0x58 = 66,000 (~64.5 KiB) |
| Emitter objects | `gPObjectArray[MAX_PARTICLEOBJECTS]` `ParticleObject.cpp:20`, `ParticleObject.h:7` | 70 | ~70 * 0x80 (save layout fixed at 0x84, `ParticleObject.cpp:13-17`) |
| System table | `mod_ParticleSystemManager` `ParticleMgr.cpp:7` | 83 types | 0x2FFC = 12,284 |
| Hydrant audio | `CAudioHydrant List[MAX_AUDIOHYDRANTS]` `ParticleObject.cpp:26` | 8 | - |

`CParticle` also owns `m_pUnusedListHead` (free list) plus `ms_afRandTable[20]`,
`m_SinTable[1024]`, `m_CosTable[1024]` (`Particle.h:49-56`, definitions `Particle.cpp:231-234`).

## Data layout

Offsets below are the MSVC x86 layout verified with `clang -m32 -fdump-record-layouts`
against a standalone mirror of the field lists; they match the in-tree `VALIDATE_SIZE` asserts.

### `CParticle` - 0x58 (88 B), `Particle.h:16-37`, validated `Particle.h:108`

| Off | Field | Type |
|---|---|---|
| 0x00 | `m_vecPosition` | CVector |
| 0x0C | `m_vecVelocity` | CVector |
| 0x18 | `m_nTimeWhenWillBeDestroyed` | uint32 (ms) |
| 0x1C | `m_nTimeWhenColorWillBeChanged` | uint32 (ms) |
| 0x20 | `m_fZGround` | float (ground z; **reused** as last screen x for `SCREEN_TRAIL`) |
| 0x24 | `m_vecParticleMovementOffset` | CVector (z-radius orbit offset) |
| 0x30 | `m_nCurrentZRotation` | int16 |
| 0x32 | `m_nZRotationTimer` | uint16 |
| 0x34 | `m_fCurrentZRadius` | float |
| 0x38 | `m_nZRadiusTimer` | uint16 |
| 0x3A | `m_nColorIntensity` | uint8 |
| 0x3B | `m_nAlpha` | uint8 |
| 0x3C | `m_fSize` | float |
| 0x40 | `m_fExpansionRate` | float (**reused** as last screen y for `SCREEN_TRAIL`) |
| 0x44 | `m_nFadeToBlackTimer` | int16 (per-frame decrement) |
| 0x46 | `m_nFadeAlphaTimer` | int16 (per-frame decrement) |
| 0x48 | `m_nAnimationSpeedTimer` | int16 |
| 0x4A | `m_nRotationStep` | int16 |
| 0x4C | `m_nRotation` | int16 (degrees) |
| 0x4E | `m_nCurrentFrame` | uint8 (atlas frame) |
| 0x4F | `m_Color` | RwRGBA |
| 0x54 | `m_pNext` | CParticle* |

### `tParticleSystemData` - 0x94 (148 B), `ParticleMgr.h:26-69`, validated `ParticleMgr.h:71`

| Off | Field | Off | Field |
|---|---|---|---|
| 0x00 | `m_Type` (tParticleType) | 0x48 | `m_fGravitationalAcceleration` |
| 0x04 | `m_aName[20]` | 0x4C | `m_nFrictionDecceleration` (int32, one of 50/80/90/95/96/99) |
| 0x18 | `m_fCreateRange` (squared dist) | 0x50 | `m_nLifeSpan` (ms) |
| 0x1C | `m_fDefaultInitialRadius` | 0x54 | `m_fPositionRandomError` |
| 0x20 | `m_fExpansionRate` | 0x58 | `m_fVelocityRandomError` |
| 0x24 | `m_nZRotationInitialAngle` | 0x5C | `m_fExpansionRateError` |
| 0x26 | `m_nZRotationAngleChangeAmount` | 0x60 | `m_nRotationRateError` |
| 0x28 | `m_nZRotationChangeTime` | 0x64 | `m_nLifeSpanErrorShape` |
| 0x2A | `m_nZRadiusChangeTime` | 0x68 | `m_fTrailLengthMultiplier` |
| 0x2C | `m_fInitialZRadius` | 0x6C | `Flags` (bitfield, see below) |
| 0x30 | `m_fZRadiusChangeAmount` | 0x70 | `m_RenderColouring` (CRGBA) |
| 0x34 | `m_nFadeToBlackTime` | 0x74 | `m_InitialColorVariation` (uint8) |
| 0x36 | `m_nFadeToBlackInitialIntensity` | 0x75 | `m_FadeDestinationColor` (CRGBA) |
| 0x38 | `m_nFadeToBlackAmount` | 0x7C | `m_ColorFadeTime` |
| 0x3A | `m_nFadeAlphaInitialIntensity` | 0x80 | `m_vecTextureStretch` (CVector2D) |
| 0x3C | `m_nFadeAlphaTime` | 0x88 | `m_fWindFactor` |
| 0x3E | `m_nFadeAlphaAmount` | 0x8C | `m_ppRaster` (RwRaster** frame array) |
| 0x40 | `m_nStartAnimationFrame` | 0x90 | `m_pParticles` (live list head) |
| 0x41 | `m_nFinalAnimationFrame` | | |
| 0x42 | `m_nAnimationSpeed` | | |
| 0x44 | `m_nRotationSpeed` | | |

Flags (`ParticleMgr.h:7-23`): `ZCHECK_FIRST` (1), `ZCHECK_STEP` (2), `DRAW_OPAQUE` (4),
`SCREEN_TRAIL` (8), `SPEED_TRAIL` (16), `RAND_VERT_V` (32), `CYCLE_ANIM` (64), `DRAW_DARK` (128),
`VERT_TRAIL` (256), unused (512), `DRAWTOP2D` (1024), `CLIPOUT2D` (2048), `ZCHECK_BUMP` (4096),
`ZCHECK_BUMP_FIRST` (8192).

### `cParticleSystemMgr` - 0x2FFC, `ParticleMgr.h:136`
`tParticleSystemData m_aParticles[83]`; alignment 4. Zero-initialised in the constructor
(`ParticleMgr.cpp:11-14`), then PARTICLE.CFG values overwrite it.

## Lifecycle

### Create - `CParticle::AddParticle` (`Particle.cpp:866-1123`)

1. Bail if `CTimer::GetIsPaused()` (`874-875`).
2. Throttle: engine smoke/exhaust types are skipped when
   `nParticleCreationInterval & CTimer::GetFrameCounter()` (`877-888`; interval defaults to 1,
   `Particle.cpp:237`, so they spawn every other frame).
3. Replay record (`890-891`), then pop the free-list head; nil if the 750 pool is exhausted (`893-896`).
4. Distance cull: `m_fCreateRange` is a **squared** range (PARSE `SQR(...)`, `ParticleMgr.cpp:232-234`)
   compared to `(camera - pos).MagnitudeSqr()` (`898-901`).
5. Copy type defaults: size, expansion, lifespan (or caller `nLifeSpan`), fade timers
   (stored as per-frame decrements = amount / time, integer division, `912-924`), rotation,
   current frame, z-radius (`904-937`).
6. Position (heat haze converts to screen space and writes the type's global
   `m_vecTextureStretch`, `940-953`), velocity, colour (explicit colour, else render colour +
   fade timer + initial variation, `960-986`).
7. Rotation speed (random sign, `988-996`), random position/velocity/expansion/rotation/lifespan
   errors (`998-1029`).
8. `ZCHECK_FIRST` ground probe via `CWorld::ProcessVerticalLine` (`1031-1066`) - note it caches
   the last result in **function statics shared by every particle type**; `ZCHECK_BUMP`
   (`1068-1085`) uses another shared static `Z_Ground`.
9. Per-type special cases (debris z-jitter, explosion size jitter, hydrant z lift, `1087-1111`).
10. Push onto the type's list head (`1116-1120`) - lists are LIFO, newest first.

`AddParticlesAlongLine` (`833-864`) just strides a segment by `fPower` and calls `AddParticle`.

### Update - `CParticle::Update` (`Particle.cpp:1125-1786`)

Frame order (`CGame::Process`, `Game.cpp:906`): called after `CEventList::Update()` and before
`gFireManager.Update()` / population.

1. Abort when paused (`1127-1128`).
2. Precompute friction multipliers `pow(0.5|0.8|0.9|0.95|0.96|0.99, timeStep)` (`1132-1137`).
3. `CParticleObject::UpdateAll()` (`1139`) - emitters spawn particles before they are simulated.
4. Clock easter egg at 23:00/15/30/45 (`1142-1158`).
5. For every type 0..82 in enum order (`1160`), walk the list newest-first with `_Next`
   (`1170`), per particle:
   - water-drop 2D specials (`1182-1222`), heat-haze rotation (`1224-1238`), beastie orbit (`1240-1259`);
   - integrate `vecPos += velocity * timeStep` (`1261`);
   - fireball/gunsmoke child heat-haze spawns (`1263-1282`);
   - wind drift from `CWeather::Wind * m_fWindFactor` (`1284-1293`);
   - rain/car/boat splash -> spawn screen water drops, capped by `numWaterDropOnScreen < 63` (`1295-1374`);
   - expire on lifespan or `m_nAlpha == 0` (`1376-1380`);
   - colour fade (`1382-1402`), 2D clip (`1404-1412`);
   - size/expansion (`1414-1447`), friction (`1449-1474`);
   - gravity clamped at `-50 * g` plus z-collision (`ProcessVerticalLine`) and per-type splash/shell/ blood responses (`1476-1702`);
   - fade-to-black / alpha (`1704-1719`), z-rotation (`1721-1730`), z-radius (`1732-1741`),
     animation frames (`1743-1759`), rotation (`1761-1766`), z-radius orbit offset (`1768-1781`),
     store position (`1783`).

### Destroy

`RemoveParticle` (`2316-2328`): unlink from the type list (or head), push onto the free list;
decrements `numWaterDropOnScreen` for `PARTICLE_WATERDROP`. `RemovePSystem` (`2308-2314`) drains
a whole type. There is no per-frame removal budget - removal is inline during the update walk.

### Emitter objects - `CParticleObject`

- Three intrusive lists: close / far / unused (`ParticleObject.cpp:22-24`), initialised `84-106`.
- `AddObject` overloads (`108-407`) map an `eParticleObjectType` to a `tParticleType` and set
  `m_nNumEffectCycles`, `m_nSkipFrames`, `m_nCreationChance`, size, target, life time.
- `UpdateAll` (`429-472`): the whole close list every frame; the far list is round-robin,
  one slot per frame keyed on `frameCounter & 31` (multiple objects when the list exceeds 32).
- `UpdateClose` (`474-1038`): beyond 100 m 2D it either frees or demotes to the far list
  (`476-496`); then the skip-frames / creation-chance gate (`498-509`) and a per-type spawn
  switch (`510-1026`); remove timer at `1030-1037`.
  Chance semantics are quirky: `chance == 0` always spawns, positive chance spawns when
  `rand % chance != 0`, negative spawns when `rand % chance == 0` (`502-508`).
- `UpdateFar` (`1040-1058`): expiry plus promotion back to close inside 100 m.
- `RemoveAllExpireableParticleObjects` is called on restart (`Game.cpp:761`).

### Draw - `CParticle::Render` (`1788-2306`)

Call sites: `RenderEffects` (`main.cpp:1407`) and `RenderEffects_new` (`main.cpp:1334`), i.e. after
the world and water, after `CCoronas::Render()`, before weapon effects / moving things.

- Sets wrap addressing, perspective, fog off, z-write off, alpha on, SRCALPHA/INVSRCALPHA
  (`1792-1798`), then `CSprite::InitSpriteBuffer2D()` (`1800`).
- Iterates types in enum order (`1806`). Blend class change (`DRAW_OPAQUE`/`DRAW_DARK`) flushes
  the batch and re-sets states (`1829-1850`): opaque = SRCALPHA/INVSRCALPHA, dark =
  SRCALPHA/ONE, normal = ONE/ONE (additive). Texture/raster or atlas frame change also flushes
  (`1852-1880`).
- `DRAWTOP2D` types are drawn in screen space; waterdrop/blooddrop/heat-haze are not drawn but
  queued into `CMBlur::AddRenderFx` (`1882-2049`).
- 3D types: `CSprite::CalcScreenCoors`, texture stretch, per-type size clamps, then one of
  rotated / `SCREEN_TRAIL` / `SPEED_TRAIL` / `VERT_TRAIL` / plain sprite variants
  (`2051-2290`). Batch is flushed at the end of every type (`2295`), so batching only happens
  within one particle type.
- Restores alpha/z-write/z-test/blend states (`2299-2303`).
- Sprite buffer: 64 sprites (`SPRITEBUFFERSIZE`, `Sprite.cpp:50`), `RwIm2DVertex` quads
  (x, y, z, w, colour, u/v) rendered with `RwIm2DRenderPrimitive(rwPRIMTYPETRILIST, ...)`
  (`Sprite.cpp:52,70-81,252-264`).

No depth sorting exists - draw order is type order, then LIFO within a type; occlusion relies
on the z-test for 3D sprites.

## File:line anchors

| Topic | Anchor |
|---|---|
| Particle enum / MAX_PARTICLES | `ParticleType.h:3-92` |
| `CParticle` fields / size assert | `Particle.h:16-37`, `Particle.h:108` |
| Flags bitfield | `ParticleMgr.h:7-23` |
| `tParticleSystemData` / size assert | `ParticleMgr.h:26-69`, `ParticleMgr.h:71` |
| PARTICLE.CFG parameter enum | `ParticleMgr.h:73-124` |
| Manager size 0x2FFC | `ParticleMgr.h:136` |
| CFG parse loop | `ParticleMgr.cpp:24-255` |
| Texture load / raster-to-type switch | `Particle.cpp:329-489`, `491-672` |
| Pool + free list init | `Particle.cpp:253-306` |
| Spawn | `Particle.cpp:866-1123` |
| Simulate | `Particle.cpp:1125-1786` |
| Draw | `Particle.cpp:1788-2306` |
| Free / remove | `Particle.cpp:2308-2328` |
| Emitter pool / lists | `ParticleObject.cpp:20-106` |
| Emitter spawn switch | `ParticleObject.cpp:474-1038` |
| Emitter save/load (0x84) | `ParticleObject.cpp:1060-1247` |
| Sprite batch / Im2D flush | `Sprite.cpp:50-81`, `Sprite.cpp:252-264` |

## What is reusable for our particles_gpu overhaul (SM3.0 / D3D9)

1. **Vertex format parity.** ReVC particles end in `RwIm2DVertex` (screen XYZ + W, diffuse,
   UV) submitted as trilists - the same layout as `D3DFVF_XYZRHW|DIFFUSE|TEX1` used by our
   `WakeParticlePS` plan. The existing quad-building/clip math (`Sprite.cpp`) can be ported
   almost verbatim; only the pixel shader changes.
2. **Render state model.** Three blend classes (alpha/inv-alpha, alpha/one, one/one), z-test
   toggle, alpha enable, z-write off. Directly expressible as D3D9 render states in our flush.
3. **Per-particle state set.** `GpuParticleInst` (`particles_gpu.h:47-57`, 48 B) already has
   pos/vel/age/life/size/seed/spawnMs. ReVC's fields suggest growing it by colour RGBA,
   alpha/intensity, rotation (int16), atlas frame (uint8) and ground z - still well under a
   cache-friendly 64 B.
4. **Update math is portable C++.** Friction table, gravity clamp, expansion-vs-speed, colour
   fade, alpha fade, animation stepping, z-radius orbit and the sin/cos table are pure math
   over POD; they do not need RW or CEntity except for the collision probes.
5. **Data-driven type table.** `tParticleSystemData` is the model for a GPU emitter config:
   83 types with lifetime, expansion, gravity, friction, colour fade, anim frames, flags and
   wind factor. Our pool currently has no type table at all - this is the biggest structural
   gap.
6. **Trail modes** (`SCREEN_TRAIL`, `SPEED_TRAIL`, `VERT_TRAIL`) are simple quad stretches we
   can implement in the same batch.
7. **Emitter object system** (70-slot pool, close/far lists, 100 m LOD, skip/chance gating) is
   a ready-made design for world emitters; its intrusive-list code is POD-friendly.
8. **Not reusable as-is:** `RwIm2DRenderPrimitive`/CSprite internals, `CWorld` collision calls
   (fine inside our ASI, but not in a standalone GPU module), DMAudio hydrant coupling, and the
   CMBlur heat-haze/blood/water deferred effects (our postfx chain would need its own
   distortion pass). The 2D screen-space particle path stores world-invalid positions, so it
   must stay a separate pass.

Performance notes worth carrying over: 750 hard cap, no sort, per-type batch breaks, six
`pow()` calls per frame, and shared function statics in ground probing (a correctness hazard,
not a feature).

## Particle parity matrix

Legend: ReVC = re3-master implementation above; SA = stock SA v1.0 behaviour (`Yes*` = matches
by reimplementation, not re-verified against the exe in this lane); ours = `particles_gpu`
phase 1 (`src/render/particles_gpu.h`).

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| P-01 | 83-type system table from PARTICLE.CFG (lifetime, expansion, gravity, friction, colour fade, anim frames, flags, wind) | Yes | Yes* | No - hardcoded wake-only pool | Gap | M |
| P-02 | Particle pool + per-type LIFO lists + free list (750 cap, pop/push) | Yes | Yes* | Partial - 1024-slot ring, oldest-first overwrite, age/expire, 3 spawns/tick | Partial | S |
| P-03 | CPU update: gravity, 6-level friction, expansion, alpha/colour fade, atlas animation, z-collision, wind, trails | Yes | Yes* | Minimal - velocity drift, age/expire, no fade/anim/collision | Gap | L |
| P-04 | Im2D sprite draw: atlas frames, 3 blend classes, z-test toggle, rotation, 3 trail modes, 2D/heat-haze deferred | Yes | Yes* | None - `GPUParticles_FrameFlush` ages only; `WakeParticlePS` draw phase is TODO | Gap | L |
| P-05 | Emitter objects: 70-slot pool, close/far/unused lists, 100 m LOD, skip-frames/creation-chance gating | Yes | Yes* | None - wake vertices only, no world emitters | Gap | M |

Effort scale: S = days, M = 1-2 weeks, L = multi-week lane.
