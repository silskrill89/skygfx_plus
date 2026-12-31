# ReVC-03 - Particle regressions: Vice City vs San Andreas vs skygfx_plus

Read-only research lane. No code was modified. Date: 2026-12-20.

## Provenance / path corrections

The paths in the task do not exist on this machine as given, so the nearest real
sources were used:

| Requested | Actually used |
|---|---|
| `E:/dev/dave/releases/GTASource/GTA SA RE/re3-master` | Not present. Used the public mirror `mrxenginner/reVC` branch `miami`, `src/renderer/Particle.cpp` (2529 lines), `Particle.h`, `ParticleMgr.h`, `ParticleType.h` (raw.githubusercontent.com, fetched 2026-12-20). |
| `E:/SDKs/gta-reversed source/game_sa` | Not present. Used `E:/SDKs/gta-reversed/source/game_sa` (the real checkout on this box). |
| our tree | `C:/Dev/shaisse_hub/skygfx_plus` (as given). |

Line anchors for ReVC refer to the mirror snapshot above. The re3 project was
DMCA'd upstream, so no canonical repository exists any more; the mirror is a
faithful copy of the reversed VC source.

Severity: 1 = cosmetic, 2 = minor, 3 = visible, 4 = systemic/visual identity,
5 = gameplay or crash.

## Architecture in one paragraph each

**ReVC (VC, 2002).** One global pool of 750 `CParticle` sprites
(`Particle.cpp:25,150`) with a free list (`:230,257-264`). Every particle type
has a `tParticleSystemData` row (`ParticleMgr.h`) with per-type radius,
expansion, gravity, friction preset, life span and error shapes, fade timers,
animation frames, trail flags and a raster pointer. Simulation and rendering
are per-type, CPU-side, with hardcoded special cases for rain droplets, heat
haze, blood, birds, ships and hydrants.

**SA (2004).** A completely different system: `FxManager_c` owns `.fx`
blueprints (`FxSystemBP_c`) and live systems (`FxSystem_c`), each system made
of prims/emitters (`FxPrimBP_c`) with up to 4 textures and a list of
`FxInfo_c` objects (`Fx/FxManager.h:19-34`, `Fx/FxPrimBP.h:50-60`). Emission,
movement and render properties are keyed interpolation curves
(`Fx/FxInfoManager.h:39-41`), driven from data files. Particle storage is a
fixed 1000-emitter pool (`FxManager.h:19`).

**Ours.** `src/render/particles_gpu.*` is a phase-1 GPU wake-sprite path: POD
ring pool, wake-vertex sampling, wind drift, linear age/expire. No hooks, no
draw, no shader, no blend state (`particles_gpu.cpp:9-26,349-350`), gated by
`gpuParticlesEnable` default 0 (`skygfx.h:876`, `main.cpp:4495`). Screen-space
water drops exist separately in `src/render/neoWaterdrops.cpp:252-290`.

## Regressions

### P-01 - Screen-space 2D particle path (lens water drops, blood drops, heat haze)

- Direction: **SA lost** (VC has it, SA has no Fx counterpart)
- Severity: **4**
- ReVC: `Particle.cpp:1877` (`DRAWTOP2D` branch), water/blood/heat-haze CMBlur
  effects `:1928-1932,1954-1958,1972,2008`; camera-speed droplet motion
  `:1177-1217`; droplet spawn budget `:1290-1369`.
- SA: no screen-space lens-drop type in `Fx/` (grep for water/rain drop finds
  only audio counters). Heat haze became a deferred pass:
  `Fx/FxManager.cpp:247-260`, `Fx/eFxInfoType.h:38`.
- Ours: no draw path yet (`particles_gpu.cpp:349-350`); droplet rendering
  already exists in `neoWaterdrops.cpp:252-290`.
- Verdict: **restore** (fold the existing water-drop work into the particle
  path; VC-style CMBlur refraction is the reference).

### P-02 - Pool exhaustion policy (SA randomly kills live effects)

- Direction: **SA regression**
- Severity: **4**
- ReVC: pool full only means the new particle is rejected
  (`Particle.cpp:888-891`); existing particles are never killed to make room.
  Free list `:230,257-264`, recycling on expiry `:2311`.
- SA: when the emitter pool is empty, `FxManager_c::FreeUpParticle()` picks a
  **random** system and forces it to give up a particle, looping until one
  does: `Fx/FxManager.cpp:274-285`, called from `Fx/FxEmitter.cpp:181-191`.
- Ours: ring overwrites the oldest slot, deterministic
  (`particles_gpu.cpp:93-107`, capacity `particles_gpu.h:37-39`).
- Verdict: **restore** (keep a deterministic priority/LRU policy; do not copy
  SA's random eviction). Effort S.

### P-03 - Blend-mode control

- Direction: **SA gained**
- Severity: **3**
- ReVC: only two flag bits drive three presets - opaque, dark, additive -
  switched when the type changes: `Particle.cpp:1824-1842` (initial state
  `:1792-1793`, restore `:2296-2297`).
- SA: per-prim data-driven source/dest blend ids plus alpha-on flag
  (`Fx/FxPrimBP.h:53-55`, parsed at `Fx/FxPrimBP.cpp:82-83`); the 11-entry
  blend-function table appears in the (commented) reconstruction
  `Fx/FxEmitterBP.cpp:116-138`.
- Ours: no render body, therefore no blend state at all
  (`particles_gpu.cpp:349-350`).
- Verdict: **adapt** (data-driven blend like SA; keep VC's additive group
  flush so ordering stays stable). Effort S.

### P-04 - Draw ordering / sorting

- Direction: **unchanged in SA** (both rely on z-test; ours has nothing)
- Severity: **2**
- ReVC: no depth sort. Groups by type and flushes the sprite buffer on
  blend/texture/frame change (`Particle.cpp:1824-1874`), per-type flush
  `:2290`; z-write off `:1790`.
- SA: no depth sort either (`grep -i sort` over `Fx/` returns nothing).
  Renders per system/prim with z-write globally off
  (`Fx/FxManager.cpp:252-259`), per-prim blend `Fx/FxEmitterBP.cpp:136-138`.
- Ours: no draw (`particles_gpu.cpp:349-350`).
- Verdict: **adapt** - neither original sorts, so this is an opportunity, not
  a regression to restore; sort back-to-front in the overhaul. Effort M.

### P-05 - Spawn shapes

- Direction: **SA gained**
- Severity: **3**
- ReVC: spawn at a point plus a uniform random error box, optional vertical
  component via `RAND_VERT_V`: `Particle.cpp:993-1000`; hydrant height special
  case `:1102-1104`.
- SA: box from `SizeMin/SizeMax` **or** sphere of `radius` (inside when
  positive, on the surface when negative), then direction cone with
  min/max angle and speed bias: `Fx/FxEmitter.cpp:216-241` (shape) and
  `:243-270` (velocity cone).
- Ours: jitter box around wake vertices, +/-0.3 XY, 0.05-0.15 Z:
  `particles_gpu.cpp:280-289`.
- Verdict: **adapt** (keep the point+jitter path for wake; adopt the cone and
  sphere for future emitters). Effort M.

### P-06 - Forces

- Direction: **SA gained**
- Severity: **3**
- ReVC: gravity `Particle.cpp:1471-1474`; six friction presets
  `:1444-1469`; wind with +/-25% random per axis scaled by wind factor
  `:1279-1288`; ground checks `:1476-1697`.
- SA: force, friction, attract point/line, ground collide, wind, jitter,
  noise, float, underwater as separate interpolated infos
  (`Fx/eFxInfoType.h:22-32`), dispatched by `Fx/FxInfoManager.h:39-41`
  (e.g. `Fx/FxInfoForce.h:6-15`).
- Ours: wind drift only (`particles_gpu.cpp:243-257,283-286`) plus velocity
  damping (`:323-325`).
- Verdict: **adapt** (simple wind for wake; curve-driven forces for a general
  emitter). Effort M.

### P-07 - Lifetime curves

- Direction: **SA gained**
- Severity: **3**
- ReVC: linear timers only - fade-to-black and fade-alpha
  (`Particle.cpp:1699-1714`), colour fade to a destination
  `:1377-1397`, life-span error shape `:1017-1024`.
- SA: keyed interpolation tables `Fx/FxInterpInfo.h:5-12`, applied to every
  property through `Fx/FxInfoManager.h:39-41` (`Fx/FxInfoEmPos.h:8`,
  `Fx/FxInfoAnimTexture.h:8`, ...).
- Ours: linear age vs life (`particles_gpu.cpp:333-337`), random life
  `:288`.
- Verdict: **adapt** (curves for the overhaul, VC's linear fade as fallback).
  Effort L.

### P-08 - Texture handling

- Direction: **SA gained**
- Severity: **3**
- ReVC: one raster per particle type from `particle.txd`
  (`Particle.cpp:325-332` and the per-type assignment block), per-frame
  animation index, per-type texture stretch `:946-947`, frame flush
  `:1846-1874`.
- SA: up to 4 textures per prim with a `"<name>m"` mask fallback
  (`Fx/FxPrimBP.h:57`, `Fx/FxEmitterBP.cpp:82-107`); animated texture via
  curve (`Fx/FxInfoAnimTexture.h:6-15`).
- Ours: none - explicitly a BACKPORT-TODO (`particles_gpu.cpp:10-16`).
- Verdict: **adapt**. Effort M.

### P-09 - Whole-system frustum culling

- Direction: **SA changed** (perf win, pop risk)
- Severity: **2**
- ReVC: every live particle is updated and drawn; only spawning is
  distance-limited (`Particle.cpp:895`), update loop `:1155`.
- SA: per-system bounding sphere vs frustum planes
  (`Fx/FxManager.cpp:222-225,239-243`), cull distance and bounding sphere
  (`Fx/FxSystemBP.h:23-27`), LOD start/end (`Fx/FxEmitterBP.cpp:73-74`,
  `Fx/FxInfoManager.h:23-24`).
- Ours: no culling.
- Verdict: **adapt** (cull with padding; keep particles alive while the
  system is culled). Effort M.

### P-10 - Heat haze

- Direction: **SA changed**
- Severity: **2**
- ReVC: heat haze is a 2D CMBlur particle with look-direction-dependent rects
  (`Particle.cpp:1219-1233,1972,2008`).
- SA: a flag on the system, rendered in a separate heat-haze pass
  (`Fx/FxManager.cpp:247-260`, `Fx/eFxInfoType.h:38`).
- Ours: no particle heat haze (postfx is separate).
- Verdict: **adapt** (defer to the postfx pass, SA-style; skip the VC 2D hack).
  Effort L.

## What the newer game actually lost

Only two things in this comparison are true losses rather than redesigns:

1. **The camera-lens 2D particle path** (P-01): water droplets, blood drops and
   immediate heat haze. SA kept only heat haze, as a postprocess, and dropped
   the lens drops entirely.
2. **Non-destructive pool policy** (P-02): VC drops the new particle when
   full; SA kills a random live system's particle instead.

Everything else that VC had was either carried over in another subsystem
(blood pools via `CShadows`, `Shadows.cpp:89,169`; rain via weather) or
superseded by SA's blueprint/curve system (P-03, P-05 to P-08).

## Priority matrix (5 rows)

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| P-01 | lens/screen-space particles | DRAWTOP2D + CMBlur water/blood/heat haze | heat haze only, postprocess | no draw; waterdrops in neoWaterdrops.cpp | restore | M |
| P-02 | pool exhaustion | reject new particle | random live-system eviction | oldest-slot ring overwrite | restore | S |
| P-03 | blend modes | 2 flags, 3 presets | 11 data-driven blend ids | none | adapt | S |
| P-05 | spawn shapes | point + error box | box or sphere + direction cone | jitter box only | adapt | M |
| P-07 | lifetime curves | linear fade timers | keyed interpolation per property | linear age/life | adapt | L |
