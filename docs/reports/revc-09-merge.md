# RC9 - Combined particle system: ReVC + SA + our overhaul + OE tiers

Lane RC9 (read-only design). Date 2026-12-20. Project `C:\Dev\shaisse_hub\skygfx_plus`.
The only file written is this report. No code was changed.

## Sources read this session

| Side | Checkout | Files |
|---|---|---|
| ReVC (VC, 2002) | `E:/dev/dave/releases/GTASource/GTA SA RE/re3-master` | `src/renderer/Particle.{h,cpp}`, `ParticleMgr.{h,cpp}`, `ParticleType.h`, `Coronas.{h,cpp}`, `Sprite.*`, `MBlur.*`, `src/objects/ParticleObject.*` |
| SA (2004) | `E:/SDKs/gta-reversed/source/game_sa` | `Fx/*` (`FxManager`, `FxSystem`, `FxSystemBP`, `FxPrim`, `FxPrimBP`, `FxEmitter`, `FxEmitterBP`, `FxEmitterPrt`, `FxInfoManager`, `FxPrtMult`, `FxMemoryPool`, `FxTools`, `Particle.h`, `eFxInfoType.h`, `EmissionInfo.h`, `MovementInfo.h`, `RenderInfo.h`), `Coronas.*`, `RegisteredCorona.h`, `PointLights.*`, `FireManager.h`, `Fire.h`, `CreepingFire.*`, `Explosion.h` |
| Ours | this tree | `src/render/particles_gpu.*`, `coronaShield.*`, `spriteFlushShield.*`, `statecontract.*`, `depthhook.cpp`, `depthPrepass.*`, `postfx.cpp`, `neoWaterdrops.cpp` |
| Prior lanes (cross-refs) | `docs/reports/` | `revc-03-regressions.md` (VC/SA/ours particles), `revc-04-rendering.md` (ReVC sprite path), `revc-06-fire.md` (ReVC fire/explosion), `oe-particles.md`, `oe-merge-design.md`, `oe-fire-perf.md`, `oe-turbulence.md`, `oe-integration-plan.md`, `cryengine-particles-vfx.md`, `rage-peds-vfx.md` |

**Tree identity.** `re3-master` is the **reVC** (Vice City) source, not San Andreas: its README is
the miami branch and `GTA_VERSION` is `GTAVC_PC_11` (`revc-04-rendering.md` §Sources, citing
`src/core/config.h:164`). The folder name "GTA SA RE" is misleading. `re3-miami` is a second
VC fork; it was not needed.

**Provenance caveat.** `E:` was intermittently unavailable during this lane (the same mount
flakiness `revc-03-regressions.md` hit). Every `E:` anchor below was read in a window where
the path resolved, or is attributed to the prior lane report that recorded it. Local files
(our tree, mirrored copies) were always available.

---

## 0. Target and the honest ceiling

"≈ GTA V level" is defined here as the RAGE `ptfx` feature list in
`rage-peds-vfx.md` §1.4-1.7: per-particle **lit**, **soft**, **distorted** and
**normal-spec** sprites; opacity-premultiplied additive; data-driven blend modes; trails and
beams; GPU particle batching with HDR pack; coronas with direction-cone fade, off-screen
skip and dynamic z-bias.

What SM3.0/D3D9 can reach:

- **Yes, at full parity:** sprite techniques (lit/soft/distort/normalspec/refract), blend
  groups, back-to-front sorting, atlas batching, trails/ribbons, corona shaping, colour and
  size curves, per-particle lighting from a small light set, flipbook animation.
- **Approximate only:** volumetrics (fixed-step raymarch, no compute), soft particles
  against a *proxy* depth (the INTZ hook is gone, `src/render/depthhook.cpp:1-13`), particle
  lighting without a light-volume buffer (we loop the 32 point lights on the CPU instead).
- **Not reachable:** deferred G-buffer integration, compute-driven particle simulation,
  morphing particle meshes, per-pixel decals folded into the particle pass, and any
  technique that needs a depth source we do not own (soft/DOF/distortion are gated on that
  decision, §7.3).

So the design target is: **every RAGE sprite technique has a T0/T1 twin; the volume tier is
a fixed-step approximation; every VC and SA feature is either implemented or explicitly
rejected with a reason** (§8).

---

## 1. What each codebase actually is

| Side | Model in one line | Storage | Draw |
|---|---|---|---|
| **ReVC (VC)** | Flat table of 83 particle *types*; one global intrusive list per type | 750 `CParticle` (0x58 B each) + free list (`Particle.cpp:25,150`, `revc-04` §1.3) | Screen-space FFP quads through `CSprite`'s 64-quad buffer, flushed per blend/texture change **and per system** (`Particle.cpp:2295`) |
| **SA** | Blueprint hierarchy: `FxSystemBP` -> `FxPrimBP` -> (emitter) with per-prim `FxInfo` curve chains | 1000-game-emitter particle pool (`FxManager.h:19`) + `FxMemoryPool` bump allocator | Per system/prim via `RwIm3D`-style quads in `FxEmitterBP::Render`, z-write globally off (`FxManager.cpp:247-260`) |
| **Ours** | State shields around the host's sprite path + one inert wake-particle pool | `GpuParticleInst gPool[1024]` (`particles_gpu.cpp:43`) | None yet (`particles_gpu.cpp:349-351`); the module is not in `build/skygfx.vcxproj` today |

Both originals share one structural fact: **neither sorts**. Correct occlusion comes from the
z-test, and additive sprites are order-independent. This is the one place where our overhaul
can be strictly better than both (and than RAGE, which sorts).

---

## 2. Feature superset table

Legend for the last column: **keep** = adopt as-is, **extend** = adopt plus our additions,
**reject** = deliberately not adopted, **ours** = only we have it.

### 2.1 Systems and data

| Feature | VC (ReVC) | SA | Ours | Decision |
|---|---|---|---|---|
| Blueprint vs instance split | No - one flat type table | Yes - `FxSystemBP_c` (shared) vs `FxSystem_c` (live) (`FxSystemBP.h:17-52`, `FxSystem.h:39-136`) | No | **keep SA** - BP is immutable, instances are cheap |
| Prim/emitter hierarchy | No - one list per type | Yes - system owns `FxPrim_c*[]`; emitters are prims (`FxSystem.cpp:92-96`, `FxPrim.h:6-23`) | No | **keep SA** |
| Per-type parameter record | `tParticleSystemData`, 0x94 B, 44 cfg params (`ParticleMgr.h:26-69`) | `FxInfo` chain per prim, keyed curves (`FxInfoManager.h:39-41`) | No | **keep SA**, import VC cfg rows as info presets |
| External data file | `DATA/PARTICLE.CFG` (`ParticleMgr.cpp:9`) | `.fx` text projects (`FxTools.h:46-64`) | INI + ImGui | **keep both loaders** (VC cfg compat + `.fx`) |
| Particle pool | 750, linked free list, **reject new** when full (`Particle.cpp:888-891`) | 1000 emitters, **random eviction** when full (`FxManager.cpp:275-285`) | Ring, overwrite oldest (`particles_gpu.cpp:93-107`) | **SA capacity, VC safety, our determinism** - priority LRU (§3.2) |
| Determinism | Global `rand`-ish table | `CGeneral::GetRandomNumber` | LCG per pool (`particles_gpu.cpp:58-71`) | **ours** - per-emitter LCG seeded by index |
| Memory allocation in frame path | No (free list) | `FxMemoryPool` bump alloc | No | **keep** - static arrays only |

### 2.2 Emission

| Feature | VC | SA | Ours | Decision |
|---|---|---|---|---|
| Continuous rate | Yes (per-type) | Yes (`m_fEmissionIntensity`, `FxEmitter.cpp:150-175`) | 3 spawns/tick (`particles_gpu.cpp:232-239`) | **extend** - rate accumulator + carry |
| Burst | No | Yes (Emission `m_fCount`) | No | **keep SA** |
| Sub-frame emission | No | Yes (`timeSince` in `FxEmitter.cpp:161-170`) | No | **keep SA** |
| Spawn box | Error box (`Particle.cpp:993-1000`) | `SizeMin/SizeMax` box (`FxEmitter.cpp:216-241`) | Jitter box (`particles_gpu.cpp:280-289`) | **keep SA** |
| Spawn sphere / surface | No | Yes, radius sign selects inside/surface | No | **keep SA** |
| Direction cone, speed range | No | Yes (`FxEmitter.cpp:243-270`) | Wind drift only | **keep SA** |
| Weather-gated emission | No | `FX_INFO_EMWEATHER_DATA` (`eFxInfoType.h:17`) | No | **keep SA** |
| Emitter rotation | No | `FX_INFO_EMROTATION_DATA` | No | **keep SA** |
| LOD start/end | No | Yes (`FxEmitterBP.h:9-10`) | No | **keep SA** |

### 2.3 Motion and forces

| Feature | VC | SA | Ours | Decision |
|---|---|---|---|---|
| Gravity | Yes (`Particle.cpp:1471-1474`) | `FX_INFO_FORCE_DATA` | No | **keep both** |
| Friction presets | 6 presets (`:1444-1469`) | `FX_INFO_FRICTION_DATA` | Damping `1-0.5dt` (`:323-325`) | **extend** - curve-driven damping |
| Wind | +/-25% jitter, wind factor (`:1279-1288`) | `FX_INFO_WIND_DATA` | Birth drift only | **extend** - per-step acceleration |
| Attract point / line | No | Yes (`eFxInfoType.h:25-26`) | No | **keep SA** |
| Ground collide | Yes (`:1476-1697`) | `FX_INFO_GROUNDCOLLIDE_DATA` | No | **keep SA** |
| Noise force | No | `FX_INFO_NOISE_DATA` | No | **keep SA** + OE turbulence profiles |
| Jitter | No | `FX_INFO_JITTER_DATA` | No | **keep SA** |
| Float / underwater | No | `FX_INFO_FLOAT_DATA`, `FX_INFO_UNDERWATER_DATA` | No | **keep SA** |
| Vortex / attract / bounds / colliders | No | No (only attract + ground) | No | **ours (OE)** - add box/sphere/plane, vortex |
| Per-particle local-to-system | No | Yes (`FxEmitterPrt.h:21`) | No | **keep SA** |

### 2.4 Appearance

| Feature | VC | SA | Ours | Decision |
|---|---|---|---|---|
| Keyed curves per property | Linear timers only (`:1699-1714`) | Yes, `FxInterpInfo` (`FxInfoManager.h:39-41`) | Linear age/life | **keep SA** |
| Colour range / bright / self-lit | Colour fade to dest | Yes (`FX_INFO_COLOURRANGE`, `COLOURBRIGHT`, `SELFLIT`) | No | **keep SA** |
| Anim texture / flipbook | Frame index per type | `FX_INFO_ANIMTEXTURE_DATA` | No | **keep SA** + OE T1 layers |
| Sprite rect / stretch | Texture stretch (`:946-947`) | `FX_INFO_SPRITERECT_DATA`, `RenderInfo.h:22-25` | No | **keep SA** |
| Flat (ground-aligned) quad | No | `FX_INFO_FLAT_DATA` | No | **keep SA** |
| Smoke type | Texture family only | `FX_INFO_SMOKE_DATA` (`RenderInfo.h:41-46`) | No | **keep SA** |
| Trail | `SCREEN_TRAIL`, `SPEED_TRAIL`, `VERT_TRAIL` (`ParticleMgr.h:9-13`, `revc-04` §1.3) | `FX_INFO_TRAIL_DATA` | No | **keep both** - trail modes as flags on one ribbon path |
| Rotation | Yes (`m_nRotation`) | `FX_INFO_ROTSPEED_DATA` | No | **keep SA** |
| Heat haze | Yes - CMBlur rect (`Particle.cpp:1917-2016`) | Yes - deferred pass flag (`FxManager.cpp:247-260`) | Flags mirrored only (`postfx.cpp:374-375`) | **keep SA** (postfx, not the VC 2D hack) |
| 4 textures per prim + mask | No - one raster per type | Yes (`FxPrimBP.h:57`, `FxEmitterBP.cpp:82-107`) | No | **keep SA** |
| Per-particle colour | Yes (`Particle.h:36`) | `FxEmitterPrt_c::m_MultColor` (`FxEmitterPrt.h:13`) | No | **keep both** |

### 2.5 Draw, blend, state

| Feature | VC | SA | Ours | Decision |
|---|---|---|---|---|
| Blend control | 3 presets from 2 flag bits (`Particle.cpp:1824-1847`) | 11 source/dest ids + alpha-on per prim (`FxPrimBP.h:53-55`) | 2 of 3 needed profiles (`statecontract.cpp:141-152`) | **keep SA ids**, map to 8 groups (§6.1), add `SP_TranslucentAdd` |
| Additive semantics | `ONE/ONE`, no premultiply | `ONE/ONE`, no premultiply | `ONE/ONE`; premultiply only in the point-light wrapper (`main.cpp:1656-1672`) | **extend** - premultiply every additive draw (CE/RAGE rule) |
| Alpha test | Static per type | `ALPHAREF=0` globally (`FxManager.cpp:254`) | Forced `GREATEREQUAL@0` (`coronaShield.cpp:258-267`) | **extend** - PS `clip(tex.a*vtxA-ref)` |
| Depth policy | ZWRITE off, z-test inherited | ZWRITE off, ZTEST on (`FxManager.cpp:252-259`) | Shield-enforced contract (`spriteFlushShield.h`) | **keep ours** as the backend |
| Sorting | None | None | None | **ours** - bucketed back-to-front (§6.2) |
| Batching | Flush per blend/texture change **and per system** | Per system/prim | None | **ours** - atlas + (blend, page) batches; explicitly **do not** copy the per-system flush |
| State capture/restore | None - hard-coded exits, blend leaks (`revc-04` §1.9) | None - writes the RW cache | 11 states x 3 layers + 8 stages + geometry (`spriteFlushShield.h:83-106`) | **keep ours** |
| Producer window | No concept | No concept | Depth-counted window (`coronaShield.h:37-45`, `:68-79`) | **keep ours** |
| Screen-space 2D branch | `DRAWTOP2D` (`Particle.cpp:1882-2049`) | Not in `Fx/` (SA lost it, `revc-03` P-01) | Waterdrops in `neoWaterdrops.cpp` | **restore as a group** (§6.1 group 7) |

### 2.6 Gameplay producers

| Feature | VC | SA | Ours | Decision |
|---|---|---|---|---|
| Fire manager | 40 fires, dead propagation flag | 60 fires (`FireManager.h:13`), generations + `CreepingFire`, Fx per fire (`Fire.h:76`) | Vanilla only | **keep SA** |
| Explosions | 48 slots, 12 types | 16 slots, 13 types (`Explosion.h:13-28,56`) | Vanilla only | **keep SA** |
| Coronas | 56 slots, 9 rasters, flare, reflections (`config.h:84` per `revc-06`) | 64 slots, 10 types, 3 flare types, reflections + sun (`RegisteredCorona.h:16-35`, `Coronas.h:11`) | Windowed, ONE/ONE forced | **keep SA** + shaping |
| Point lights | 32 | 32 (`PointLights.h:38`) | Windowed, wrapper premultiplies | **keep SA** |
| Particle objects | 70 objects, 22 emitter types (`revc-06` §4) | `CParticleObject` family (not reversed in gta-reversed) | None | **keep VC list as data** |
| Fire audio | Loop per fire | `FxSystem_c::DoFxAudio` name table (`FxSystem.cpp:384-405`) | None | **keep SA** |

### 2.7 Ours only (the parts the superset must not lose)

- Three-layer state coherence (rw cache / RW driver cache / raw device) and the
  park-and-set transition trick (`coronaShield.cpp:173-187`).
- Capture/replay in `__finally`, REPLACE rewrite, cross-layer ZWRITE heal
  (`spriteFlushShield.h:24-42`).
- Canonical window-close re-sync (`spriteFlushShield.cpp:583-630`).
- Producer-window deferral in the effects phase sweep (`main.cpp:2183-2284`).
- `SP_AdditiveGlow` pinned over the corona batch and depth contract enforcement.
- POD-only, no-heap, deterministic pool (`particles_gpu.*`).
- The existing postfx chain (colour filter locked to MODERN under PBR) and the water-drop
  distortion path.

---

## 3. Data model

### 3.1 Layers

Adopt SA's five layers, with our own pool as a second particle source:

```
FxBlueprint      immutable preset (from .fx, VC cfg row, or our INI)
  FxPrimBP       one emitter definition inside a blueprint
    FxInfo[]     keyed parameter entries (emission / movement / render)
FxSystemInst     live instance of a blueprint (matrix, time, rate, status)
  FxPrimInst     live emitter (emission carry, rng, texture frame)
    FxParticle   live sprite (the only thing that is drawn)
```

Two particle **sources** feed one draw list:

- **Source G (game):** the host's live `FxSystem_c` / `FxEmitterPrt_c` list. It is already
  reversed and layout-validated, so we *read* it; we do not mirror it. The host keeps
  simulating it.
- **Source O (ours):** our own POD pool, used for wake foam, OE puffs, corona-derived
  sprites, and any new emitter.

```
struct FxDrawItem {           // 24 B, POD, built every frame
    float  sx, sy, sz;        // screen-space centre + view depth
    float  size, rot;
    uint32 colour;           // ARGB, already lit and premultiplied per blend group
    uint16 texId;            // atlas page + sub-rect id
    uint8  blendGroup;
    uint8  flags;            // FLAT, DISTORT, SOFT, TRAIL, SCREEN2D
    uint16 depthKey;         // bucketed sort key
    uint16 src;              // particle index (pool) or game particle ordinal
};
```

### 3.2 POD pools and budgets

| Pool | Size | Bytes/entry | Total | Source cap it replaces |
|---|---:|---:|---:|---|
| `FxParticle` (ours) | 2048 | 72 | 144 KB | SA 1000 emitters, VC 750 |
| `FxEmitterInst` | 512 | 32 | 16 KB | SA 1000 emitters (fewer, richer) |
| `FxSystemInst` | 256 | 48 | 12 KB | SA unbounded list |
| `FxPrimInst` | 1024 | 24 | 24 KB | - |
| `FxBlueprint` | 128 | 192 | 24 KB | VC 83 types, SA .fx files |
| `FxCurve` | 1024 | 8 keys x 8 B | 64 KB | SA interp tables |
| `FxDrawItem` | 2048 | 24 | 48 KB | - |
| Depth buckets | 256 | 4 | 1 KB | - |
| Vertex staging (4 quads/item) | 8192 | 32 | 256 KB | - |
| **Total (no textures)** | | | **~590 KB** | |

Textures: one shared atlas 512x512 DXT5 = 256 KB; the noise tile already exists
(`Noise.hlsl` `s9`); flipbook pages (T1) 2-4 MB optional. All default-pool allocations
are registered with the device-reset path like the postfx resources.

**Allocation policy (the VC/SA merge decision):**

1. Free list first (VC).
2. If empty: reject the spawn **unless** the emitter is marked `FX_PRIO_MUST`, in which
   case evict the lowest-priority oldest particle of the same priority class (deterministic
   LRU by `(priority, spawnSeq)`), never SA's random system.
3. Generation counters make every handle stale-safe; no pointers between particles and
   emitters, only indices.

This keeps VC's "never kill a live effect to make room" default, bounds the worst case, and
is fully deterministic (a replay of the same inputs produces the same pool).

### 3.3 Per-effect parameters - the FxInfo chain

One `FxInfo` per parameter entry:

```
struct FxInfo {              // 12 B
    uint16 type;             // eFxInfoType + our extensions
    uint16 curve;            // index into FxCurve, 0xFFFF = constant
    float  base, bias;       // constant or curve endpoints
};
```

The chain is processed in a **fixed order** (emission, then movement, then render), exactly
like SA (`FxInfoManager.h:39-41`), so results never depend on file order. Each of the three
processors fills a fixed struct:

- `EmissionInfo_t` (0x68 in SA) - count, radius, size min/max, speed/bias, direction,
  angle min/max, life/bias, pos, rotation min/max, wind/rain gates
  (`EmissionInfo.h:5-29`).
- `MovementInfo_t` (0x2C) - pos, vel, rot[4], float/underwater flags (`MovementInfo.h:5-17`).
- `RenderInfo_t` (0xA4) - colour1/2 + type, size X/Y + bias, sprite rect, trail, anim frame,
  heat haze, self-lit, flat matrix, direction, smoke (`RenderInfo.h:12-84`).

**Mapping of the VC type record onto the chain** (so a `particle.cfg` row imports as a preset):

| VC `tParticleSystemData` field | FxInfo entry |
|---|---|
| `m_fCreateRange` | system cull distance |
| `m_fDefaultInitialRadius`, `m_fExpansionRate` | `SIZE` (base, bias) |
| `m_nZRotationInitialAngle`, `m_nZRotationAngleChangeAmount`, `m_nZRotationChangeTime` | `ROTSPEED` |
| `m_fInitialZRadius`, `m_fZRadiusChangeAmount`, `m_nZRadiusChangeTime` | `EMPOS` z-radius (our `SWIRL` extension) |
| `m_nFadeToBlack*` | `COLOURRANGE` to black |
| `m_nFadeAlpha*` | `COLOUR` alpha curve |
| `m_nStartAnimationFrame`, `m_nFinalAnimationFrame`, `m_nAnimationSpeed` | `ANIMTEX` |
| `m_nRotationSpeed` | `ROTSPEED` |
| `m_fGravitationalAcceleration` | `FORCE` |
| `m_nFrictionDecceleration` | `FRICTION` |
| `m_nLifeSpan`, `m_nLifeSpanErrorShape` | `EMLIFE` |
| `m_fPositionRandomError` | `EMSIZE`/`EMPOS` error |
| `m_fVelocityRandomError` | `EMSPEED` error |
| `m_fExpansionRateError`, `m_nRotationRateError` | `SIZE`/`EMRATE` error |
| `m_fTrailLengthMultiplier` | `TRAIL` |
| `m_RenderColouring`, `m_InitialColorVariation`, `m_FadeDestinationColor`, `m_ColorFadeTime` | `COLOUR`/`COLOURRANGE` |
| `m_vecTextureStretch` | `SPRITERECT` |
| `m_fWindFactor` | `WIND` |
| `Flags` (`DRAW_OPAQUE`, `DRAW_DARK`, `DRAWTOP2D`, `SCREEN_TRAIL`, ...) | `blendGroup` + `flags` |
| `m_ppRaster` | `texId` |

**Extensions on top of SA's 30 info types** (all optional, all default off): `TURBULENCE`
(OE profile index + strength), `VORTEX`, `BOUNDS` (box/sphere/plane, response
ignore/stop/bounce/kill), `LIGHTING` (self-lit vs lit), `SOFTDEPTH`, `DISTORT`, `SWIRL`.
The full SA enum is kept verbatim (`eFxInfoType.h:8-53`), including the MH-only values, so
`.fx` files load unchanged.

### 3.4 Emitters

`FxPrimInst` carries what SA's `FxEmitter_c` carries (`FxEmitter.h:7-24`): a back-index to
the system, the BP prim, `m_fEmissionIntensity` as the fractional carry, a per-emitter LCG,
the current texture frame, and a flags word. Emission is a fixed-point accumulator:

```
carry += rate * rateMult * dt;           // rate from the EMRATE chain
n = floor(carry); carry -= n;
for (i = 0; i < n; i++) Spawn(i / n * dt); // sub-frame phase
```

The global spawn budget (`fxMaxSpawnsPerFrame`, default 512) is shared round-robin by
emitter priority; an emitter that is refused keeps its carry (debt) so nothing is silently
lost.

### 3.5 Config surface

Three layers, all defaulting **off** (stable-config rule, as `gpuParticlesEnable` does at
`main.cpp:4495`):

```
[SkyGfx]
fxMasterEnable=0          ; master
fxTier=0                  ; 0 sprites, 1 flipbook, 2 volume
fxDrawGameFx=1            ; take over the host's Fx draw (source G)
fxDrawOwnFx=1             ; our pool (source O)
fxMaxParticles=2048       ; clamp FX_MAX_PARTICLES
fxMaxSpawnsPerFrame=512
fxSortMode=1              ; 0 none, 1 grouped+bucketed, 2 strict back-to-front
fxAtlasEnable=1
fxSoftDepth=0             ; needs a depth source
fxDistortion=0
fxLitSprites=0
fxHeatHaze=0
fxFlipbookLayers=3
fxRaymarchSteps=16
fxTurbulenceProfile=0
fxProfileOverrides=       ; hidden hex mask, WaterProfile pattern
```

Parsing/clamping follows `main.cpp:4445-4490`, save `:5293-5305`, menu rows
`debugmenu_ui.cpp` (the `gpuParticlesEnable` row is `:1692`), reset registry `:2835`,
presets `presets.cpp:279`.

---

## 4. Update architecture

Called once per frame from the host update (SA's `FxManager_c::Update`, `0x4A9A80`), after
the host's own update so source G is already advanced:

```
FxStack_Update(dt):
  dt = clamp(dt, 0, 0.1)                          // particles_gpu.cpp:314-321 doctrine
  # ---- A. systems ----
  for s in systems (index order):
      if s.killStatus == KILLED: free; continue
      s.time += dt * timeMult  (or constTime)
      if s.time > loopLength: rearm / kill
  # ---- B. emission ----
  for e in emitters (index order):
      EmissionInfo = ProcessEmission(chain, s.time)
      SpawnBudget_Consume(e, EmissionInfo)
  # ---- C. motion ----
  for p in particles (slot order):
      MovementInfo = ProcessMovement(chain, p.age / p.life)
      apply forces in enum order  -> integrate -> collide -> bounds
      p.age += dt; if expired -> free
  # ---- D. draw list (lazy, in FxStack_Render) ----
```

Rules:

1. **Fixed order everywhere.** Systems, prims and particles iterate by index; info entries
   by the enum order. No pointer-chasing order dependence.
2. **Per-emitter LCG.** `rng = rng * 1664525 + 1013904223` (`particles_gpu.cpp:58-71`),
   seeded `hash(emitterIndex, systemGeneration)`. Same inputs -> same cloud, independent of
   draw order or frame pacing.
3. **Culling keeps particles alive.** Frustum-cull per system bounding sphere
   (`FxSystem.cpp:334-345`, `FxManager.cpp:211-226`); a culled system is skipped for
   emission and draw but not aged out, so effects do not pop when they re-enter
   (`revc-03` P-09).
4. **LOD** from distance: emitter LOD start/end (`FxEmitterBP.h:9-10`) selects a
   reduced rate or a smaller texture page; never changes the look of surviving particles.
5. **No allocation.** All pools are static; `FxMemoryPool` is only used at init.
6. **Single-threaded.** The D3D9 device is not thread-safe here; no locks, no jobs.
7. **Budget accounting** is exposed in the debug menu: live/max particles, spawns refused,
   evictions, draw calls, quads, state changes.

Cost: 2048 particles x ~100-200 ALU of motion = well under 0.05 ms on the render thread;
the emission curves (per emitter, not per particle) are negligible. The expensive part is
draw-list construction (2048 x screen transform + sort), estimated 0.1-0.2 ms - see §5.6.

---

## 5. Draw architecture

### 5.1 Hook points (SA v1.0 US)

| Site | Address | Use |
|---|---|---|
| `FxManager_c::Render` | `0x4A92A0` | **Primary takeover point.** It already owns the z-test/z-write block and iterates every system BP (`FxManager.cpp:247-260`). Hook the call, run ours when `fxMasterEnable`, else call orig. |
| `FxManager_c::Update` | `0x4A9A80` | Optional: post-update for our pool and extra forces. |
| `FxSystem_c::AddParticle` | `0x4AA440` | Mirror spawn events into our stats/priorities (no data copy needed). |
| `FxManager_c::CreateFxSystem` | `0x4A9BB0` family | System creation; used to seed our LCG and priority. |
| `CParticle::Render` (legacy 2D) | - | Leave vanilla; it draws through the shielded `CSprite` flush. Add a blend-policy window only. |
| `CSprite` flush | `0x70CF20` (draw sites `0x70CF62` / `0x70CF9B`) | Existing shield; every legacy sprite batch drains here. |
| `RenderEffects` | `0x53E170`, call site `0x53EAD3` (installed `main.cpp:5894`) | Phase bracket: open/close the producer window and the heat-haze mask. |
| `CPostEffects::Render` exit | `0x53E227` (installed `main.cpp:5895`) | Distortion/heat-haze consumer, before the colour filter. |
| `ColourFilter_switch` | `0x704D1E` | Postfx chain entry. |

The first two are the only new code patches; everything else is already hooked.

### 5.2 Collect -> classify -> sort -> batch

```
FxStack_Render(camera, heatHazePass):
  BeginDrawList()
  # source G
  for bp in g_fxMan.m_FxSystemBPs:  for prim in bp:
      if prim has 0 particles: continue
      RenderInfo = ProcessRender(chain, systemTime, lifeRatio)
      for p in prim.particles: Emit(RenderInfo, p)      # -> FxDrawItem
  # source O
  for p in own pool: Emit(own chain, p)
  EndDrawList()                                        # count, blend groups
  SortDrawList(mode)
  for batch in batches (blendGroup, atlasPage, ztest):
      SpriteFlushShield_Capture()
      BindAtlas(batch.page)
      ApplyBlendGroup(batch.group)
      UploadAndDraw(batch)                              # dynamic VB, one draw
      SpriteFlushShield_Close()
```

Batching key: `(blendGroup, atlasPage, ztest)`. With one atlas page and ~6 blend groups the
whole effects phase is **6-12 draw calls**, versus VC's up to 83 and SA's one per prim.

`Emit()` does the CPU work per particle: transform centre to screen (or leave world for the
VS path), evaluate size/colour (curves), apply CPU point-light lighting if the lit path is
not a PS, classify the blend group, compute the depth bucket, and write the 4 vertices.

### 5.3 Vertex format and shader tiers

| Tier | Vertex path | FVF | PS |
|---|---|---|---|
| **T0** | `vs_3_0` billboard (default) | `XYZ` (centre) + `DIFFUSE` + `TEX2` (uv0 atlas, uv1 = corner offset + rotation + depth) = 32 B | `fxSpritePS`: atlas, opacity premultiply, alpha clip, optional soft depth, optional 4-light |
| T0 fallback | FFP vertex pipe | `XYZRHW` + `DIFFUSE` + `TEX2` = 28 B | same PS (the project's original `particles_gpu.h:13-16` doctrine) |
| **T1** | same VS | same | `fxFlipbookPS`: N slices accumulated in-shader or CPU-sorted slice quads |
| **T2** | box VS | `XYZ` + face id | `fxVolumePS`: fixed-step raymarch, `texldl` only |

The VS is a deliberate change from the "no custom VS" note in `particles_gpu.h:13-16`:
soft depth needs view-space depth, and the billboard basis needs the view matrix, both of
which the FFP path cannot supply without re-deriving them on the CPU per vertex (8192
vertices/frame). VS constants are 10 vec4 of 256 - free. The FFP path stays as a fallback
key so the change is bisectable.

### 5.4 Render targets - and the depth trap

**Sprite tiers (T0/T1) must draw into the front buffer**, because that is the only target
that has the scene depth-stencil bound. A separate half-res RT has no depth buffer; doing
soft/depth-tested sprites there would need a downsampled depth and a manual z-test in the
PS. That is a real SM3.0/D3D9 constraint, not a preference:

| Pass | Target | Depth | Why |
|---|---|---|---|
| T0/T1 sprites | `pRasterFrontBuffer` (camera-sized viewport) | hardware scene depth | correct occlusion for free |
| Distortion / heat haze mask | half-res RGBA8 | none (manual compare against `g_ssaoDepthTex`) | it is a screen-space warp, not geometry |
| T2 volume | half-res RT | none (ray-box + manual depth occlusion) | fill-bound; no depth needed for a bounded volume |
| Composite | front buffer | n/a | 1 fullscreen quad per half-res pass |

This is why "half-res particles" (a CryEngine/RAGE idea, `cryengine-particles-vfx.md` port 9)
is marked **SKIP** for the sprite tiers: it would cost us hardware depth testing.

### 5.5 State contract

Our draw runs inside the existing ownership model, not beside it:

1. Open the producer window for the whole stack draw (`CoronaWindow_Open` semantics,
   `coronaShield.h:66-70`) so `effectsForceAlphaBlock` defers (`main.cpp:2183-2284`).
2. `SpriteFlushShield_Capture()` before the first state write, `Close()` on every exit path
   (including SEH) - the snapshot is generic, it is not tied to the 0x70CF20 hook
   (`spriteFlushShield.h:108-121`).
3. Every state write goes through `pipeDeviceStateSet` / the three-layer helpers.
4. On exit, the canonical world signature is re-pushed (`spriteFlushShield.cpp:583-630`).

### 5.6 Draw-call and CPU budget

2048 quads = 8192 vertices x 32 B = 256 KB uploaded per frame (one `Lock(DISCARD)`), 6-12
draw calls, ~0.1-0.2 ms CPU for transform + sort + vertex build. Compare SA: one
`RwIm3D` batch per prim plus a state block per prim; VC: up to 83 flushes.

---

## 6. Blend and sort policy

### 6.1 Blend groups

Eight groups; SA's 11 blend ids map onto them, VC's 3 presets map onto 0/5/2.

| # | Group | SRC | DST | ZWRITE | ZTEST | Sort | Sources |
|---|---|---|---|---|---|---|---|
| 0 | Opaque | ONE | ZERO | on | on | none | VC `DRAW_OPAQUE` when alpha=1, SA opaque |
| 1 | Cutout | ONE | ZERO | on | on | none | alpha-tested debris, shells |
| 2 | Additive | ONE | ONE | off | on | none | VC default, SA additive, RAGE ADD, OE Additive |
| 3 | Alpha | SRCALPHA | INVSRCALPHA | off | on | back-to-front | VC `DRAW_OPAQUE` with alpha, SA alpha, RAGE NORMAL, OE Translucent |
| 4 | Alpha-additive | SRCALPHA | ONE | off | on | back-to-front | VC `DRAW_DARK`, SA `SRCALPHA/ONE`, OE Translucent-additive |
| 5 | Dark / negative | ZERO | INVSRCCOLOR | off | on | none | VC `DRAW_DARK` (SRCALPHA/ONE) alternative, shadows |
| 6 | Multiply | DESTCOLOR | ZERO | off | on | none | glass tint, smoke shadow |
| 7 | Distortion / 2D | SRCALPHA | ONE (to mask RT) | off | off for 2D | none | VC `DRAWTOP2D`, CMBlur, heat haze, water drops |

**Premultiply rule (non-negotiable).** Every additive or alpha-additive draw multiplies RGB
by the final opacity before the blend, in the PS (`color.rgb *= opacity`) or on the CPU for
the FFP path. `ONE/ONE` with a non-premultiplied texture is exactly the blown-out corona
mechanism documented in `rage-peds-vfx.md:274-278` and `cryengine-particles-vfx.md:31-49`.
The existing point-light wrapper already does this for `CPointLights`
(`main.cpp:1656-1672`); the stack extends the same rule to every additive producer.

Alpha test is per-sprite: `clip(tex.a * vtxA - alphaRef)` inside the PS, with `alphaRef` a
constant (default 0). The fixed-function `GREATEREQUAL@0` pair is kept only for the legacy
batch.

### 6.2 Sort policy

- **Additive is order-independent** - never sorted, always batched by texture.
- **Alpha and alpha-additive are sorted back-to-front.** Algorithm: compute a 16-bit depth
  key from view depth (linear over `[near, far]`, clamped), then a counting sort over 256
  buckets into a `uint16` index array. O(n), allocation-free, deterministic; within a bucket
  the order is the emission order (stable).
- **Group order** is fixed: `0,1` -> `2` -> `4` -> `3` -> `5,6` -> `7`. With
  `fxSortMode=2` (strict) all transparent groups go into one back-to-front list and the
  blend switches per batch; with `fxSortMode=1` (default) the group order wins and the only
  artifact is additive fire drawn under alpha smoke. That artifact is documented, not hidden.
- **No sort for trails** inside a ribbon; ribbons are emitted as strips in their own batch.
- **Screen-space 2D group is drawn last with z-test off**, matching `DRAWTOP2D`.

### 6.3 Depth and alpha policy summary

- Transparent: `ZWRITE=off`, `ZTEST=on`, `ZFUNC=LESS-EQUAL` (VC/SA/RAGE all agree).
- Opaque/cutout: `ZWRITE=on`.
- Screen-space 2D and flares: `ZTEST=off` where the original does (`CCoronas`
  reflections, VC `DRAWTOP2D`), otherwise on.
- Depth contract is enforced through `SpriteEnforceDepthContract()`
  (`spriteFlushShield.h:123-126`) before every batch.

---

## 7. SM3.0 / D3D9 limits (explicit)

### 7.1 Hard limits that shape this design

| Limit | Value | Consequence here |
|---|---|---|
| PS instruction slots | 512 guaranteed (`docs/SM3.0 D3D9 Limits and Restrictions.md:17-23`) | every tier PS must be measured; T0 target <= 120, T1 <= 200, T2 <= 260 |
| PS float constants | 224 | ~16 constants for the sprite block, ~24 for the volume |
| PS samplers | 16 | s0 atlas, s1 depth, s2 noise, s3 ramp/mask - 4 used |
| VS constants | 256 | 10 used |
| Temps | 32 | counted in `fxc -Fc` for every tier |
| Flow control | 24 nesting, 4 loops | T2 uses one bounded loop |
| Gradient rule | `texld` in varying flow control is illegal (X3553) | T2 must use `texldl` LOD 0; every branch is branchless-masked |
| No integer/bitwise ALU | - | hash via frac/dot; no integer textures |
| No dynamic loops around texture fetch | - | fixed step counts only |
| 4 render targets | - | distortion mask is one RT, not MRT-packed |
| Volume textures | sample-only in D3D9 | T2 reads a 3D noise volume, never writes it |
| MRT + blending | needs per-RT blend query | not used |
| `half` = `float` | - | no bandwidth saving; DXT compression is the only saving |
| Vertex textures | 4 VS samplers, only `texldl`, format queried | not used (we upload constants instead) |
| INTZ | format must be queried; hook removed here | soft depth is capability-gated (§7.3) |
| R32F render targets | point-filter only on much hardware | distortion mask uses RGBA8 |
| DrawPrimitiveUP | driver copy per call | use a dynamic VB with DISCARD |

### 7.2 Per-tier budgets

| Tier | PS slots (target) | Samplers | PS constants | Temps | VS slots |
|---|---:|---:|---:|---:|---:|
| T0 sprite (soft+lit) | 100-120 | 4 | 16 | <= 24 | 25-35 |
| T1 layered flipbook | 130-190 | 5 | 20 | <= 28 | 25-35 |
| T2 volume (16 steps) | 180-260 static, ~700-960 executed | 4 | 24 | 32 | ~30 |

All of these are estimates; each must be re-measured with `fxc -Fc` (the doc's §6 checklist)
before it ships, and gated on `MaxPixelShader30InstructionSlots` if above 512.

### 7.3 Capability gates (queried, never assumed)

- `CheckDeviceFormat(D3DUSAGE_DEPTHSTENCIL, ... INTZ)` - soft depth. Today the INTZ hook is
  removed (`depthhook.cpp:1-13`) and `g_ssaoDepthTex` is only the quarter-res SSAO prepass
  alias (`depthPrepass.h:1-9`), so `fxSoftDepth` defaults to 0 and fails open.
- `CheckDeviceFormat` for R32F/A16B16G16R16F if the volume ever wants float targets.
- `MaxPrimitiveCount` clamps quads per draw (the pool already does this,
  `particles_gpu.cpp:113-125`).
- Vertex-shader version 3.0 (already probed, `particles_gpu.cpp:133-155`).

### 7.4 What we deliberately do not attempt

- Compute-shader simulation (no compute in D3D9).
- Dynamic flow control around texture fetches in the volume march.
- Writable volume textures.
- MRT-packed particle fields with per-RT blending.
- Half-res depth-tested sprites (no depth buffer at half res).
- Any pass that needs a full-resolution depth source we do not own.

---

## 8. No-missing-feature checklist

Disposition: **M0..M5** = milestone, **HOST** = already provided by the host game, **N/A** =
rejected with reason, **REJECT** = deliberately not copied.

### 8.1 VC (ReVC)

| # | Feature | Disposition |
|---|---|---|
| 1 | 83-type flat table | M1 (imported as presets) |
| 2 | `tParticleSystemData` 44 params | M1 (mapped, §3.3) |
| 3 | `particle.cfg` loader | M1 |
| 4 | 750-particle pool + free list | M1 (2048 pool, §3.2) |
| 5 | Reject-when-full | M1 (default policy) |
| 6 | 3 blend presets | M0 (group table) |
| 7 | Per-type raster + frame animation | M0 (atlas) |
| 8 | Screen-space `DRAWTOP2D` | M2 (group 7) |
| 9 | CMBlur water/blood/heat-haze queue | M4 (distortion mask) |
| 10 | Trail modes SCREEN/SPEED/VERT | M2 (ribbon flags) |
11 | z-radius swirl, rotation timers | M2 |
12 | Fade-to-black / fade-alpha timers | M2 (curves) |
13 | Gravity + 6 friction presets + wind | M2 |
14 | Ground checks | M2 |
15 | 70 particle objects, 22 emitter types | M2 (data table) |
16 | 40 fires, flame cadence, water countdown | M3 |
17 | 48 explosions, 12 types | M3 |
18 | 56 coronas, 9 rasters, flares, reflections | M3 |
19 | 32 point lights | HOST + M3 |
20 | Fire audio | M3 |
21 | Per-system flush (83 draws) | **REJECT** - batches by atlas/blend instead |
22 | Leaked blend at corona exit | **REJECT** - the shield owns state |
23 | Integer-division lifetime bug (`revc-04` §1.3 defects) | **REJECT** - fix in ours |

### 8.2 SA (gta-reversed)

| # | Feature | Disposition |
|---|---|---|
| 24 | BP/system/prim/emitter split | M1 |
25 | 1000-emitter pool + FxMemoryPool | M1 (512 emitters, 2048 particles) |
26 | `.fx` text project loader | M1 |
27 | 30 FxInfo types + curves | M2 |
28 | Box/sphere spawn + cone velocity | M2 |
29 | 4 textures/prim + mask fallback | M0 (atlas) |
30 | 11 blend ids + alpha-on | M0 (group map) |
31 | rateMult/timeMult/constTime | M2 |
32 | Play/Pause/Stop/Kill + loop interval | M2 |
33 | Bone attach | M2 |
34 | Bounding sphere cull + cullDist + LOD | M2 |
35 | Heat-haze deferred pass | M4 |
36 | Flat particles | M2 |
37 | Underwater info | M2 |
38 | Weather-gated emission | M2 |
39 | Anim textures | M2 |
40 | Self-lit / colour-bright / colour-range | M2 |
41 | Smoke type | M2 |
42 | Trail info | M2 |
43 | Rotating emitter | M2 |
44 | Local-to-system particles | M2 |
45 | Fx audio by name | M3 |
46 | 60 fires + generations + creeping fire | M3 |
47 | 16 explosions, 13 types | M3 |
48 | 64 coronas, 10 types, flares, reflections, sun | M3 |
49 | 32 point lights + fog effect | HOST + M3 |
50 | Random eviction | **REJECT** - deterministic LRU |
51 | Per-prim state writes into the RW cache | **REJECT** - shield owns state |
52 | Global `ALPHAREF=0` | **REJECT** - per-sprite PS clip |

### 8.3 RAGE / GTA V target

| # | Feature | Disposition |
|---|---|---|
| 53 | Lit sprite (normal-mapped, forward lighting) | M4 (4 lights + sun + ambient) |
54 | Soft sprite (squared depth diff, roundness, faux shadow) | M4 (needs depth) |
55 | Distortion/refraction sprite | M4 |
56 | Normal-spec sprite | M4 (same PS, one flag) |
57 | Water-refraction sprite | M2 (waterdrops) + M4 |
58 | Thermal variant | M4 (colour ramp only) |
59 | GPU particle HDR pack | M2 (HDR colour, no DOF target) |
60 | DOF depth output | **N/A** - no depth source; postfx DOF consumes `g_ssaoDepthTex` |
61 | Per-particle forward lighting | M4 (4 nearest lights) |
62 | Corona cone fade / off-screen skip / z-bias | M3 |
63 | Opacity premultiply | M0 |
64 | Blend-mode data | M0 |
65 | Trails/beams | M2 |
66 | Deferred G-buffer integration | **N/A** - forward D3D9 host |
67 | Mesh particle morph | **N/A** - no mesh particle representation |

### 8.4 OpenEmber-inspired

| # | Feature | Disposition |
|---|---|---|
| 68 | Puff model: emission, forces, collisions, shapes, rendering | M2 (chain) + M5 (forces) |
69 | Continuous + burst emission | M2 |
70 | Initial speed axis/cone/range | M2 |
71 | Drag/gravity/bounce/friction/bounds | M2 |
72 | Wind/vortex/turbulence/point forces | M5 (turbulence), M2 (others) |
73 | Colliders box/sphere/plane/cylinder | M2 (mesh **N/A**) |
74 | Size/colour/opacity over life | M2 |
75 | Sub-frame emission | M2 |
76 | Entangled/clumped emission styles | **N/A** - low payoff, high bookkeeping (`oe-particles.md` §3) |
77 | Injection Fuel/Temperature (solver coupling) | **N/A** - no solver |
78 | 9 turbulence profiles (HLSL + CPU mirror) | M5 |
79 | T1 layered flipbook | M5 |
80 | T2 raymarched volume | M5 (perf-gated) |
81 | VDB/EXR export, node graph | **N/A** - offline tool, not runtime (`oe-integration-plan.md` R9) |

### 8.5 Ours (must not regress)

| # | Feature | Disposition |
|---|---|---|
| 82 | Three-layer state capture/replay | M0 (keep) |
| 83 | Producer window + deferral | M0 (keep) |
| 84 | Canonical close re-sync | M0 (keep) |
| 85 | `SP_AdditiveGlow` + `SP_Faded` | M0 (+ `SP_TranslucentAdd`) |
| 86 | Point-light premultiply wrapper | M0 (keep, extend) |
| 87 | Water drops | M2 (fold into group 7) |
| 88 | Postfx chain | M0 (distortion consumer in M4) |
| 89 | INI/ImGui/preset plumbing | every milestone |
| 90 | Device reset safety | M0 (register all default-pool objects) |

**Feature count:** 90 rows, 74 scheduled in M0-M5, 16 N/A/REJECT with a reason. Every VC and SA
row is either scheduled or explicitly rejected; no row is silently dropped.

---

## 9. Risks

| # | Risk | Why it bites | Mitigation |
|---|---|---|---|
| 1 | No full-res depth source | soft particles, distortion occlusion, DOF, and the VC CMBlur parity all need it; the INTZ hook was removed by decision | keep them capability-gated (default off) and make the depth decision an explicit M4 gate; the quarter-res SSAO alias is the only fallback |
| 2 | FFP `TEX2` + PS quirk | fixed-function may not populate `t1` unless stage 1 is configured | validate early; the VS path is the default and avoids it |
| 3 | Taking over `FxManager::Render` breaks heat haze / day-night balance | the original owns `m_bHeatHazeEnabled` and the balance factor (`FxManager.cpp:247-260`) | keep a `fxDrawGameFx` bisect key and reproduce the flag exactly |
| 4 | State leak inside our own draw | the effects phase is the last state writer of the frame (`revc-04` §1.9) | capture/close in `__finally`; no raw writes; `[FxAlpha]` no-drift log |
| 5 | PS slot creep | blackbody + noise + soft + 4 lights is 120 slots fast | LUT the ramp, cap lights at 4, measure every tier |
| 6 | Fill rate at 1080p | additive overdraw is bandwidth-bound long before slots (`oe-fire-perf.md` §5.1) | per-frame overdraw budget, screen-size cap, tier self-cap in ms |
| 7 | Pool starvation | 2048 with 1000 host emitters live can starve ours | priority classes + debt carry + counters in the menu |
| 8 | Merge conflicts | `main.cpp`, `skygfx.h`, `debugmenu_ui.cpp` are hot | contiguous blocks, one writer per file per wave |
| 9 | E: source flakiness | re-verification of anchors may fail | anchors are recorded in the prior lane reports; re-verify when the mount is up |

---

## 10. Matrix

`ReVC` = re3-master (VC); `SA` = gta-reversed / SA v1.0; `ours` = this tree today.
Effort: **S** <= half a day, **M** = 1-3 days, **L** = new targets/hooks/shader family,
**XL** = multi-lane program.

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| FXS-1 | Per-particle data model and simulation | Flat 83-type table, linear timers, 750 pool (`ParticleMgr.h:26-69`, `Particle.cpp:25`) | BP/prim/emitter + 30 keyed info types, 1000 pool (`FxInfoManager.h:39-41`, `FxManager.h:19`) | Phase-1 POD ring, 1024, no draw (`particles_gpu.cpp:43,349-351`) | **adopt SA as the model, VC cfg as import presets** | L |
| FXS-2 | Draw, blend and sort | 3 presets, unsorted, per-system flush, leaked state (`Particle.cpp:1824-1847,2295`; `revc-04` §1.9) | 11 data-driven ids, unsorted, z-write off (`FxPrimBP.h:53-55`, `FxManager.cpp:247-260`) | No draw; 3-layer flush shield + producer window (`spriteFlushShield.h:83-106`, `coronaShield.h:37-45`) | **keep our state backend, add SA blend ids + our sort/atlas** | M |
| FXS-3 | Pool policy and budgets | Reject when full (`Particle.cpp:888-891`) | Random live-system eviction (`FxManager.cpp:275-285`) | Ring overwrite oldest (`particles_gpu.cpp:93-107`) | **restore VC safety + deterministic priority LRU** | S |
| FXS-4 | Gameplay producers (fire, explosion, corona, light, audio) | 40 fires / 48 explosions / 56 coronas / 32 lights, audio loops (`revc-06` §1-2) | 60 fires + creeping fire / 16 explosions / 64 coronas / 32 lights, Fx audio (`FireManager.h:13`, `Explosion.h:13-28`, `RegisteredCorona.h:16-35`) | Vanilla runs behind the RenderEffects bracket and corona window (`main.cpp:2290-2311,5894`) | **adopt SA producer set, fold into one emitter budget** | L |
| FXS-5 | Shading parity and tiers (premultiply, lit, soft, distort, flipbook, volume) | No premultiply; heat haze via CMBlur (`Particle.cpp:1917-2016`) | No premultiply; heat haze pass flag (`FxManager.cpp:247-260`) | Premultiply only in the point-light wrapper (`main.cpp:1656-1672`); no heat-haze pass (`postfx.cpp:374-375`) | **gap - closest to GTA V, build in T0/T1/T2 tiers** | XL |

---

## 11. M0-M5 ladder

Each rung is independently switchable and independently revertible; no rung changes the
meaning of an existing INI key. Effort is in lane-days.

### M0 - Unified sprite batch and state backend (foundation)

- **Goal:** one batch that draws any sprite producer, inside the existing shield.
- **Scope:** register `particles_gpu.cpp` and the new TUs in `build/skygfx.vcxproj` (it is
  absent today); harvest the atlas from `effectsPC.txd` / `particle.txd` (borrowed, never
  destroyed); the `fxSpriteVS`/`fxSpriteFFP` + `fxSpritePS` pair with opacity premultiply
  and per-sprite alpha clip; the 8-group blend table incl. the new `SP_TranslucentAdd`
  profile; the producer window around our draw; dynamic VB with device-reset handling.
- **Acceptance:** master key 0 -> byte-identical (no shader loaded, no state traffic);
  key 1 -> 1024-quad test batch, `[FlushDraw]` shows no layer drift after close, FXC slot
  count recorded and <= 120; draw calls <= 12 for the test scene.
- **Files:** `src/render/particles_gpu.*`, `statecontract.*`, `coronaShield.*`,
  `spriteFlushShield.*`, `shaders/ps/FxSpritePS.hlsl`, `shaders/vs/FxSpriteVS.hlsl`,
  `resources/resource.h/.rc`, `tools/fast_build.py`, `pipelinecommon.cpp`, `main.cpp`,
  `skygfx.h`, `debugmenu_ui.cpp`, `presets.cpp`, `build/skygfx.vcxproj`.

### M1 - Data model, blueprints and loaders

- **Goal:** one POD data model fed by three loaders (VC cfg, SA `.fx`, our INI presets).
- **Scope:** the structs of §3; pool budgets; the FxInfo chain; the VC->info mapping; the
  `.fx` text parser (`FxTools` field format); the profile/override model; the pool policy;
  generation handles; the debug counters.
- **Acceptance:** a VC cfg row and an SA `.fx` prim both instantiate the same chain struct
  with equal field values where they overlap; INI round-trip; no heap after init; a
  10-minute soak with zero evictions from the priority path.
- **Effort:** 8-10.

### M2 - Full simulation: the FxInfo chain and per-particle motion

- **Goal:** every SA info type plus our extensions runs on our pool.
- **Scope:** the 30 SA types, curves, forces, collisions (ground, box, sphere, plane),
  trails, flat, anim textures, underwater, weather, local-to-system, bone attach,
  screen-space 2D group, water-drop fold-in, culling/LOD, the rate accumulator with
  sub-frame phases, and the priority budget.
- **Acceptance:** every info type has a pure-function test and a visual A/B; no NaN over a
  soak; 2048 particles update in <= 0.1 ms.
- **Effort:** 15-20 (XL).

### M3 - Gameplay producers: fire, explosions, coronas, point lights, audio

- **Goal:** every host glow/fire producer becomes an emitter in the same stack.
- **Scope:** fold `CFireManager`, `CExplosion`, `CCoronas`, `CPointLights` into the draw list;
  fire light/corona/shadow budget; the SA explosion type table; corona shaping (cone fade,
  off-screen skip, dynamic z-bias, occlusion); audio name map; creeping-fire generations.
- **Acceptance:** same number of visible glows as vanilla, no double draw, point lights and
  coronas capped, the window still closes cleanly when an explosion precedes a flush.
- **Effort:** 10-12.

### M4 - Shading parity: lit, soft, distortion, heat haze

- **Goal:** close the RAGE sprite gap.
- **Scope:** lit sprite PS (4 nearest point lights + sun + ambient), soft depth against
  `g_ssaoDepthTex` (fail open), distortion mask RT + postfx consumer, heat haze, normal-spec
  and thermal variants, faux shadow.
- **Gate:** the depth-source decision. Without a full-res depth source, `fxSoftDepth`
  stays 0 and only the quarter-res SSAO alias is available.
- **Acceptance:** `oe-particles.md` sprite rows pass; slot count <= caps; measured cost at
  1080p recorded; heat haze visible on a fireball.
- **Effort:** 12-15.

### M5 - Volumetric tiers and the OE turbulence library

- **Goal:** T1 flipbook and T2 raymarch, the 9 turbulence profiles, and the perf gate.
- **Scope:** layered flipbook with half-res accumulation + one composite; 9 profiles in
  HLSL with a CPU mirror; a 3D noise volume; fixed-step raymarch with `texldl`, blackbody
  ramp, forward+ lights, depth occlusion; runtime self-cap.
- **Acceptance (hard gate):** <= 2 ms added at 1080p on the target GPU, no frame drop below
  baseline, otherwise the rung ships disabled and this report records the number; every
  profile has a shader twin and a CPU mirror that agree within tolerance; the gradient rule
  is respected.
- **Effort:** 20-25 (XL, may close as not viable).

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/OpenParticleSystem`, the particle gem in the Atom SDK). Simulation runs through `SimuCore` modules over a POD `ParticleDataPool`, rendered as sprite/ribbon/mesh particles through the PBR material system with dedicated depth and shadowmap passes (`ParticleSprite.azsl`, `ParticleMesh_Shadowmap.azsl`, `ParticleMeshStructuredBuffer.azsli`). It has no SA-style CPU collect/sort/batch contract and no per-particle lighting loop - lighting comes from the standard scene lights in material evaluation.

Verdict: **equal in concepts (sprites/ribbons/mesh, blend modes, depth-tested soft particles), not comparable as an implementation** - it is a modern GPU-era system. Port: only the ordering lesson transfers - depth/shadow pass before the translucent pass and soft particles from the depth buffer - which the merge plan already has as the depth trap (§5.4). No re-rank.
