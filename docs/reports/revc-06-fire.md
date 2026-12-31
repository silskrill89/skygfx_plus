# RC6 - ReVC fire / explosion / smoke systems

Date: 2026-12-20. Lane **RC6**, read-only over the code; the only file written is this report.
Source tree: `E:/dev/dave/releases/GTASource/GTA SA RE/re3-master` (the **Vice City**
reverse-engineered codebase, "ReVC"). Every ReVC anchor below is `file:line` in that
checkout and was read this session.

Cross-references: `docs/reports/oe-our-fire.md` (our fire inventory), the other `oe-*.md`
(OpenEmber designs), `docs/reports/oe-assets.md` (SA effect textures).

Two naming cautions:

- ReVC is Vice City, not San Andreas. It has **no flare weapon** (`WeaponType.h:3-52`, 37
  weapons) - the flare is SA-only. SA-side statements in the matrix are marked as such.
- The particle *data* (lifetimes, sizes, blend flags) is `DATA/PARTICLE.CFG`, which is not
  shipped in this repo (`ParticleMgr.cpp:9` loads it at runtime). Everything the code
  overrides or derives is documented here; per-type CFG numbers cannot be quoted from
  this checkout.

---

## 0. System map

```
 script opcodes ──┐
 bullets / flames ┤
 molotov / barrel ├─► CFireManager (40 x CFire) ──► CParticle::AddParticle(FLAME, CARFLAME, CARFLAME_SMOKE ...)
 car damage ──────┤        │                              │
 CWorld::SetPeds/CarsOnFire                              ├─► CParticleObject (70) - 2d-fx + script emitters
                   │        └─► CPointLights (32), CShadows (additive ground blob)
 weapons ─────────┴─► CExplosion (48) ──► CWorld::TriggerExplosion (damage + force)
                            │              ├─► CPointLights
                            ├─► CCoronas (56)
                            └─► camera / pad shake
 CParticle::Update  ◄─ Game.cpp:906-907        CParticle::Render ◄─ main.cpp RenderEffects (1407; also 1334)
 CExplosion::Update ◄─ Weapon.cpp:119-120      CProjectileInfo::Update ◄─ Weapon.cpp:120
```

Update/render entry points:

| Tick | Anchor |
|---|---|
| `CParticle::Update()` then `gFireManager.Update()` | `Game.cpp:906-907` |
| `CExplosion::Update()`, `CProjectileInfo::Update()` | `Weapon.cpp:119-120` |
| Water cannon update | `Game.cpp:928` |
| Particle render inside `RenderEffects` | `main.cpp:1407` (second site `:1334`) |
| Fire state saved/restored for replay | `Replay.cpp:1407-1408`, `:1623-1626` |

Pool sizes (`config.h`): `NUM_FIRES = 40` (`:110`), `NUM_EXPLOSIONS = 48` (`:145`),
`NUMCORONAS = 56` (`:84`), `NUMPOINTLIGHTS = 32` (`:85`); particles
`MAX_PARTICLES_ON_SCREEN = 750` (`Particle.cpp:25`, array `:152`), 70 particle objects
(`ParticleObject.h:7`).

---

## 1. Fire: `CFire` / `CFireManager`

Data model `Fire.h:5-27`; manager `Fire.h:29-52`; global `Fire.cpp:21`.

### 1.1 Per-frame logic (`Fire.cpp:41-160`)

| Step | Anchor | Behaviour |
|---|---|---|
| Water countdown regen | `:55` | `min(1.0, 0.002*timeStep + countdown)` |
| Entity follow + damage | `:57-107` | Position follows entity; ped damage `1.2*timeStep` with `WEAPONTYPE_FLAMETHROWER` (50 time-step units = 1 s, `Timer.h:26`, so ~60 HP/s); vehicles take the same unless script fire; ped/vehicle back-pointers validated (`m_pFire`, `m_pCarFire`) |
| Player ignition | `:108-116` | Any fire within `sqrt(2) m` sets the player on fire (`StartFire(ped, 0.8f, 1)`) |
| Flame cadence | `:117-118` | Next add: **80 ms**, **200 ms** if water countdown < 0.7, **400 ms** if < 0.3 |
| Vehicle flame anchor | `:121-129` | `CAR_POS_HEADLIGHTS` component transformed to world, `+0.15 z` |
| Flame particle | `:131-133` | `PARTICLE_CARFLAME`, velocity `z = rand(0.0125, 0.1) * strength` |
| Dummy randomness | `:135` | Three discarded `GetRandomNumber()` calls (sync with original exe RNG stream) |
| Smoke particle | `:137-138` | `PARTICLE_CARFLAME_SMOKE`, zero velocity |
| Active visuals | `:140-159` | While `now < extinguishTime` or script fire |
| Flicker clock | `:141-142` | `m_nStartTime` pushed `+400 ms` every time it is passed - shadow/light re-randomise every 400 ms |
| Ground shadow | `:149-152` | Only for position-only fires (`m_pEntity == nil`): `StoreStaticShadow` additive, 7x7 quad, colour `(n/2, n/2, 0)`, z-dist 10, draw distance 40 (`Shadows.h:158`) |
| Point light | `:153-156` | `CPointLights::AddLight(LIGHT_POINT, pos, ..., radius 12, (n/128, n/128, 0))` - yellow-orange, no blue |
| Auto-extinguish | `:157-159` | Else `Extinguish()` |

### 1.2 Lifetime and spawn

| Spawn | Anchor | Strength | Extinguish time |
|---|---|---|---|
| Ground fire `StartFire(pos, size, propagation)` | `Fire.cpp:203-223` | caller | `now + 10000 ms` (`:214`) |
| Entity fire `StartFire(entity, fleeFrom, strength, propagation)` | `:225-310` | caller | player ped **3333 ms** (`:289`); vehicle **4000-5000 ms** (`:291`); other **10000-11000 ms** (`:293`) |
| Script fire `StartScriptFire(pos, target, strength, propagation)` | `:420-471` | script | no expiry; removed by script (`:473-500`) |

Extinguish (`:169-201`) resets ped state/wander or clears `m_pCarFire`, drops the entity
pointer. Water (`:392-418`): countdown `-0.012*timeStep`, two
`PARTICLE_STEAM_NY_SLOWMOTION` puffs, extinguish at < 0.

`m_bPropagationFlag` is written (`:27`, `:211`, `:306`, `:443`) but **never read** anywhere in
the tree - dead in ReVC; fire propagation is not implemented in the fire manager.

### 1.3 Who starts fires

| Source | Anchor |
|---|---|
| Bullets on peds | `BulletInfo.cpp:183` |
| Shots | `ShotInfo.cpp:141` |
| Molotov explosion | `Explosion.cpp:192` (`StartFire(posGround, 1.8f, false)`) |
| Car blow-up | `Automobile.cpp:4850` (then `EXPLOSION_CAR` / `EXPLOSION_CAR_QUICK`) |
| Explosion radius ignition | `World.cpp:1844-1892` (`SetCarsOnFire`, `SetPedsOnFire`) |
| Script opcodes | `Script3.cpp:1674-1684`, `Script4.cpp:121`, `:130`, `:379`, `Script6.cpp:803` |
| Mission cleanup | `PlayerInfo.cpp:823` (`ExtinguishPoint(GetPos(), 4000)`) |

Entity side: `PED_ON_FIRE` state `Ped.cpp:2723-2744`; extinguish on death `Ped.cpp:396-397`;
player `DoStuffToGoOnFire` `PlayerPed.cpp:619` (only clears sniper mode); burning car
particles and the 5 s blow-up timer `Automobile.cpp:1557-1577`; fire-truck targeting
`Automobile.cpp:3255-3270`.

### 1.4 Fire audio

`AudioLogic.cpp:8187-8269` (`ProcessFires`): one looping sample per active fire from
`NUM_FIRES`; `SFX_CAR_ON_FIRE` for vehicles/ground, `SFX_PED_ON_FIRE` for peds; frequency
detuned per fire index; extinguishing plays `SFX_JUMBO_TAXI` at `19591 Hz` scaled by the
water countdown.

---

## 2. Explosions: `CExplosion`

12 types `Explosion.h:6-20`; pool `NUM_EXPLOSIONS = 48`; creation `Explosion.cpp:104-359`;
per-frame visuals `:361-485`.

```cpp
enum eExplosionType {
  EXPLOSION_GRENADE, EXPLOSION_MOLOTOV, EXPLOSION_ROCKET, EXPLOSION_CAR,
  EXPLOSION_CAR_QUICK, EXPLOSION_BOAT, EXPLOSION_HELI, EXPLOSION_HELI2,
  EXPLOSION_MINE, EXPLOSION_BARREL, EXPLOSION_TANK_GRENADE, EXPLOSION_HELI_BOMB };
```

### 2.1 Per-type data (`Explosion.cpp:154-342`)

| Type | Radius | Power | Stop time (ms) | Emitters at spawn | Light / shake |
|---|---:|---:|---:|---|---|
| GRENADE | 9 | 300 | +750 | `EXPLOSION_LFAST` size 4.5, grey ± random, only if camera < 40 m (`:168-173`) | pt light + 2 coronas (`:386-391`), shake 0.6 |
| MOLOTOV | 6 | **0** | +3000 | Ground fire `StartFire(1.8f)` if ground found and not water/tunnel (`:182-193`); no blast | shake **0.2** only (`:352-353`) |
| ROCKET | 10 | 300 | +750 | `EXPLOSION_LFAST` 5.5 white if camera < 40 m (`:202-203`) | pt light + coronas, shake 0.6 |
| CAR / CAR_QUICK / BOAT | 9 | 300 | +4250 | `AddJetExplosion` from boot/bumper/wheel/forks, 1-2 jets (`:221-241`) | pt light + coronas (`:445-451`), shake 0.6 |
| HELI | 6 | 300 | +750 | 10 x (`MFAST` 2.5 + `LFAST` 5.0 + `AddJetExplosion(1.4, 3.0)`) (`:255-284`) | pt light + coronas, shake 0.6 |
| HELI2 | 12 | 500 | +750 | same 10x burst | same |
| MINE | 10 | 150 | +750 | none | pt light + coronas |
| BARREL | 7 | 150 | +750 | 6 x `EXPLOSION_MEDIUM` at ±2.56/±2.56/±5.12 m (`:302-313`) | pt light + coronas |
| TANK_GRENADE | 10 | 150 | +750 | none at spawn; ring in update | pt light + coronas |
| HELI_BOMB | 8 | 50 | +750 | none at spawn; ring in update | pt light + coronas |

Common to every type: permanent heli-shadow blob at `pos + 5z`, 8x8 (`:120-125`; the
non-`FIX_BUGS` call swaps the last two args - `nTime = 1 ms` and `scale = 30000`, so the
shadow effectively never shows); free-slot search `:127-137`; field init `:138-153`;
`CWorld::TriggerExplosion` when `power != 0` and no delayed lifetime `:349-350`; camera
shake and pad shake `:352-357`. `m_nParticlesExpireTime` is non-zero only when the caller
passes `lifetime`, which delays the blast to `Explosion.cpp:369-374`.

### 2.2 Per-frame visuals (`Explosion.cpp:361-485`)

- Radius grows `0.5 * timeStep` per frame (`:376`) - the corona/fireball scale, not a
  damage radius; damage happens once in `TriggerExplosion`. Iteration counter `:479-482`.
- GRENADE/ROCKET/HELI/HELI2/MINE/BARREL (`:380-392`): odd frames add a point light
  `radius 20, rgb (1,1,0.5)` plus a normal corona `r=8` orange-white; even frames only a
  dimmer corona; a second star corona uses `m_fRadius` as size, texture `gpCoronaTexture[7]`.
- MOLOTOV (`:393-418`): every frame `SetPedsOnFire` + `SetCarsOnFire` in **6 m**; for the
  first 10 iterations a ring of `EXPLOSION_MEDIUM` particles (5 x iteration x 0.55) around
  the impact, clamped to ground z from a vertical line probe (`:396-417`).
- CAR family (`:419-459`): after 3.5 s, random jet explosions from a wheel component and
  `EXPLOSION_MEDIUM` puffs every 125 ms + rand(127); point light `radius 15, rgb (1,0,0)`
  and two coronas on odd frames (`:445-451`); before that, `ENGINE_SMOKE2` every other
  iteration (`:452-458`).
- TANK_GRENADE / HELI_BOMB (`:460-475`): expanding sphere of `EXPLOSION_LARGE` for 5
  iterations.

### 2.3 Blast physics and damage (`World.cpp:2102-2235`)

`CWorld::TriggerExplosion` walks sectors within the radius and calls
`TriggerExplosionSectorList`:

- Force `vecDistance * (fPower * mass/1400 * falloff / max(dist,0.01))`, `falloff =
  min((radius-dist)*2/radius, 1)`, applied as move + turn force (`:2174-2194`).
- Vehicle: `1100 * falloff` damage, physics switch, bomb timer `/10` (`:2196-2206`).
- Ped: `250 * falloff`, forced fall animation, threat events (`:2207-2225`).
- Object: `300 * falloff`, glass/exploding barrels/hydrants handled first (`:2139-2168`).

---

## 3. Particles: the actual fire / smoke art

### 3.1 Types and data

- 87 types `ParticleType.h:3-92`; fire family indices: `FLAME 13`, `FIREBALL 14`,
  `CARFLAME 27`, `EXPLOSION_MEDIUM 41`, `EXPLOSION_LARGE 42`, `EXPLOSION_MFAST 43`,
  `EXPLOSION_LFAST 44`, `ENGINE_SMOKE 62`, `ENGINE_SMOKE2 63`, `CARFLAME_SMOKE 64`,
  `FIREBALL_SMOKE 65`, `ROCKET_SMOKE 80`, `HEATHAZE 86`, `HEATHAZE_IN_DIST 87`.
- Per-type record `tParticleSystemData` `ParticleMgr.h:26-69` (lifetime, frame range,
  fade, gravity, friction, colour, flags, texture pointer).
- Instance `CParticle` `Particle.h:10-37` (58 bytes: position, velocity, destroy time,
  size, expansion, colour, alpha, frames...).
- Loader `ParticleMgr.cpp:24-255`: reads `DATA/PARTICLE.CFG`, one line per type, 44 params
  (`ParticleMgr.h:77-124`).

### 3.2 Textures (`Particle.cpp`)

| Particle family | Texture | Anchor |
|---|---|---|
| FLAME, CARFLAME | `flame1` | `:410-411`, `:558-561` |
| FIREBALL | `flame5` - but the raster is `flame1` due to a copy-paste bug (`:413-421`) | `:563-565` |
| EXPLOSION_MEDIUM/LARGE/MFAST/LFAST | `explo01`-`explo06` animation | `:92-99`, `:621-626` |
| ENGINE/CARFLAME/FIREBALL/ROCKET smoke | `cloudmasked` | `:632-639` |
| SMOKE, STEAM, SMOKE_SLOWMOTION... | `smoke1`-`smoke5` animation | `:57-64`, `:523-534` |

### 3.3 Spawn (`Particle.cpp:866-1123`)

Create-range cull `:900-901`; lifetime `:907-910`; colour variation `:960-986`; random
position/velocity/expansion errors `:998-1029`; per-type tweaks `:1087-1111` -
`EXPLOSION_MEDIUM` random size 0.3-0.8 and z jitter, `EXPLOSION_LARGE` 0.8-1.4
(`:1093-1105`). A per-type creation interval skips some smoke types on alternate frames
(`nParticleCreationInterval`, `:237`, `:246`, `:877-888`).

### 3.4 Update (`Particle.cpp:1125-1786`)

Movement, wind (`:1284-1293`), gravity/friction (`:1672-1702`), fade to black/alpha
(`:1704-1719`), rotation and animation frames (`:1721-1766`), `z-radius` swirl
(`:1768-1781`). Fire-specific: every `PARTICLE_FIREBALL` spawns a `HEATHAZE` particle at
its position each update (`:1263-1267`).

### 3.5 Render and blend (`Particle.cpp:1788-2306`)

Base state `:1792-1798`: fog off, Z-write off, vertex alpha on, `SRCALPHA / INVSRCALPHA`.
Per-system switch `:1829-1850`:

| System flags (from PARTICLE.CFG) | Src blend | Dest blend |
|---|---|---|
| `DRAW_OPAQUE` | `SRCALPHA` | `INVSRCALPHA` |
| `DRAW_DARK` | `SRCALPHA` | `ONE` |
| neither (default, all additive fire/glow) | `ONE` | `ONE` |

Texture/frame switching `:1852-1881`; smoke quad stretching `:2060-2082`; on-screen size cap
`fParticleScaleLimit` `:2104-2107`; billboard draw `:2142-2286`; state restore `:2299-2303`.

Heat haze is not a sprite: `HEATHAZE` / `HEATHAZE_IN_DIST` convert their position to screen
space and inject a rect into `CMBlur::AddRenderFx(..., FXTYPE_HEATHAZE)` (`:1917-2016`),
i.e. the distortion is a post-process, not part of the particle draw.

---

## 4. Particle objects - world smoke/fire emitters

- 70-object pool `ParticleObject.h:7`; 22 emitter types `:10-34`.
- `AddObject` `ParticleObject.cpp:132-365`: per type sets particle type, `skipFrames`,
  `creationChance`, colour, `vecTarget`, remove timer. FIRE: `SMALL_FIRE` (`:273-281`,
  FLAME, skip 2, chance 2), `BIG_FIRE` (`:283-291`, FLAME, skip 2, chance 4), `DARK_SMOKE`
  (`:210-218`, STEAM_NY, colour 16,16,16), `FIRE_TRAIL` (`:313-321`), `SMOKE_TRAIL`
  (`:323-331`), `FIREBALL_AND_SMOKE` (`:333-341`), `ROCKET_TRAIL` (`:343-351`),
  `EXPLOSION_ONCE` (`:353-361`).
- Update `:474-1038`: close list >100 m demotes to far list (`:478`); `skipFrames` /
  `creationChance` gate spawns (`:498-508`); SMALL_FIRE spawns 1 FLAME + 1 CARFLAME_SMOKE
  (`:512-536`); BIG_FIRE 1 FLAME + 4 smoke (`:538-570`); FIREBALL/ROCKET trails
  (`:572-632`); FIRE_TRAIL (`:634-654`).
- Spawn sites: 2d-effect entries on map models `Particle.cpp:2496-2534` (effect
  `particleType` 3 = small fire, 4 = dark smoke, 0-2/5-6 steam/fountains); script opcode
  `ADD_MOVING_PARTICLE_EFFECT` `Script4.cpp:1466-1483`.

---

## 5. Molotov, flare, flamethrower

| Item | Anchor | Data |
|---|---|---|
| Molotov projectile arc | `ProjectileInfo.cpp:104-118` | Velocity from throw power (`0.22*speed+0.15`, min 0.2), 2 s fuse |
| Molotov model | `ProjectileInfo.cpp:177-179` | `MI_MOLOTOV` |
| Molotov collision | `ProjectileInfo.cpp:321-334` | Explodes on collision/LOS break, ignored within 2 m of the thrower |
| Molotov detonation | `ProjectileInfo.cpp:223-224` | `EXPLOSION_MOLOTOV` |
| Molotov fire ring | `Explosion.cpp:393-418` | 6 m ped/car ignition per frame, expanding EXPLOSION_MEDIUM ring |
| Flamethrower | `Weapon.cpp:293-298`, `:2179-2241` | `FireAreaEffect`: `CShotInfo::AddShot` + 5 FIREBALL particles with direction scaled 0.7 each (`:2155-2176`) |
| Barrel | `Weapon.cpp:3227` | `EXPLOSION_BARREL`, lifetime 100 ms |
| Flare | none | Not a ReVC weapon; SA-only |

---

## 6. Comparison with our tree

Per `oe-our-fire.md` (and re-checked here):

- **No fire/smoke/explosion rendering code of our own.** No `CFire`/`CExplosion` hook; the
  vanilla effects phase (`g_fx.Render`) runs inside the `RenderEffects` bracket
  (`src/core/main.cpp:2291-2311`, install `:5888`).
- We own state shields around the effects phase: `effectsForceAlphaBlock`
  (`main.cpp:2179-2284`), the corona/point-light window (`coronaShield.cpp:596-662`,
  `:740-864`), the sprite flush (`spriteFlushShield.cpp:635-797`), and the
  `CSprite` point-light wrapper that premultiplies RGB by intensity for additive sprites
  (`main.cpp:1586-1691`).
- Heat haze is mirrored flags only (`postfx.cpp:374-375`, `skygfx.h:1087-1088`), no pass.
- `particles_gpu.{h,cpp}` is an inert phase-1 pool: no draw, no shader, no device state
  (`particles_gpu.cpp:349-351`).
- The lineage checkout carries a soft-particle family (`fire.cpp`, `smoke.cpp`,
  `softparticles.cpp`) that this tree does not (`oe-our-fire.md:20-23`).

So ReVC's value to us is the **reference model** of the gameplay-side systems (which
emitter, how often, what light, what blend) - not portable code, since our host is the SA
`FxSystem_c` / `effects.fxp` pipeline, not `CParticle` / `PARTICLE.CFG`.

---

## 7. Comparison with OpenEmber designs

| Report | Design | ReVC relation |
|---|---|---|
| `oe-particles.md` | Puff model (emission, forces, collisions, shape, rendering, injection), sprite draw One/One / SrcAlpha/OneMinusSrcAlpha / SrcAlpha/One, back-to-front sort | ReVC is the minimal ancestor: no per-puff simulation, no sorting, blend chosen per *system* not per puff; same three blend pairs |
| `oe-turbulence.md` | 9 turbulence profiles mapped to T1 billboard / T3 raymarch / CPU solver; "Billowing Fire" is the top T1 pick (~100-115 slots) | ReVC fire is a single flame texture plus a point light - no noise, no erosion, no vorticity; the profile mapping is entirely new work |
| `oe-fire-perf.md` | T1 billboard (0.05-0.1 ms), T2 flipbook (0.8-1.6 ms), T3 raymarch (1-2 ms); ceiling = T2 capped or T3 opt-in | ReVC's whole fire pass is a handful of FFP quads + 1 light - cheaper than T1, with none of its look |
| `oe-assets.md` | SA textures: `fireball6` 32x32 A8 is the one fire sprite for everything; 8 small sprite family in `effectsPC.txd` | ReVC's art is the same class of tiny sprite sheets: `flame1`, `explo01-06`, `smoke1-5` in `particle.txd` |
| `oe-merge-design.md` | One unified effects stack (emitter/puff/volume data model, T0-T2 render tiers, hooks) | ReVC supplies the emitter semantics for a gameplay layer; OpenEmber supplies the simulation/render design; neither supplies SA hook code |

The three designs are complementary: **ReVC = what the game spawns**, **OpenEmber = how
the puff behaves and draws**, **our tree = where it hooks**.

---

## 8. Matrix (5 rows)

`ReVC` = re3-master checkout; `SA` = San Andreas v1.0 vanilla as far as our docs establish
(community sources noted); `ours` = `C:/Dev/shaisse_hub/skygfx_plus` today.
Effort scale from `oe-particles.md`: **S** <= half a day, **M** 1-3 days, **L** new
targets/hooks.

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| F1 | Fire manager (`CFire` pool, entity/ground/script fires, damage, water extinguish) | Full: 40-slot pool, per-entity lifetimes, 80 ms flame cadence, water countdown (`Fire.cpp:41-160`, `:203-310`, `:392-471`) | Same manager family; OpenSA ships `FireManager.cpp`, `Fire.cpp`, `CreepingFire.cpp` (propagation lives there - ReVC's propagation flag is dead) | None hooked; no fire code of our own (`oe-our-fire.md:13-32`) | Reference model; gameplay-side, not portable as-is | M |
| F2 | Explosion type table + blast damage/force | 12 types with radius/power/stop time and per-type emitters (`Explosion.h:6-20`, `Explosion.cpp:104-359`); blast `World.cpp:2102-2235` | Same `CExplosion` family (OpenSA has `Explosion.cpp`) | None; explosion light burst only gets the corona window (`coronaShield.cpp:740-864`) | Lift the per-type data as a spec | S |
| F3 | Per-particle-system material policy (blend/flags) | Additive One/One default; `DRAW_OPAQUE` -> SrcAlpha/InvSrcAlpha; `DRAW_DARK` -> SrcAlpha/One (`Particle.cpp:1829-1850`); flags per system from `PARTICLE.CFG` (`ParticleMgr.cpp:24-255`) | `effects.fxp` systems through `g_fx.Render` (`oe-our-fire.md:42-46`) | Sprite flush hook exists (`spriteFlushShield.cpp:635-797`) but no per-prim policy; alpha pinned phase-wide (`main.cpp:2179-2284`) | Best first lift; fits the existing flush hook | M |
| F4 | Fire light emission (point light + corona + additive shadow) | `AddLight(r=12, rgb=(n/128,n/128,0))` + 7x7 additive shadow (`Fire.cpp:140-159`); explosions `r=20/15` + 2 coronas (`Explosion.cpp:386-391`, `:445-451`) | Same point-light/corona/shadow trio | `CPointLights`/`CCoronas` wrapped; only point lights get opacity premultiply; no fire-specific flicker or budget (`oe-our-fire.md:50`, `:125-140`) | Lift as an emitter budget on the existing wrapper | S |
| F5 | Smoke / heat haze / volumetric look | `FIREBALL` spawns `HEATHAZE` every update (`Particle.cpp:1263-1267`); `HEATHAZE` -> `CMBlur` `FXTYPE_HEATHAZE` (`:1917-2016`); smoke = soft quads, no depth fade | Same heat-haze postfx family | Heat-haze flags mirrored only, no pass (`oe-our-fire.md:48`); `particles_gpu` inert (`:49`, `particles_gpu.cpp:349-351`) | First visible win: heat-haze consumer + T1 billboard PS from OE designs | M |

---

## 9. Ranked: what to lift for realistic fire/smoke

Ordered by payoff for a *render-side* project like ours over effort.

1. **Per-system blend/flag policy in the sprite-flush hook (F3, M).** ReVC's three-way
   switch (`Particle.cpp:1829-1850`) is the smallest correct model; every fire, smoke and
   glow inherits it, and we already own the flush (`spriteFlushShield.cpp:635-797`).
2. **T1 billboard fire PS with the Billowing Fire profile (M).** `oe-turbulence.md` §6
   ranks it first (~100-115 slots); uses the `s9` noise tile already in `Noise.hlsl`.
   Builds directly on 1.
3. **Heat-haze consumer for fireballs (F5, M).** ReVC proves both trigger
   (`FIREBALL` -> `HEATHAZE`) and effect (`CMBlur` `FXTYPE_HEATHAZE`); our postfx hook is
   the natural home (`main.cpp:5895`/`:5923`).
4. **Fire light budget (F4, S).** Flickered point light + one corona + an additive ground
   blob per fire, capped against the existing 32-light / 56-corona windows
   (`coronaShield.cpp`). Cheap and very visible at night.
5. **Explosion type spec (F2, S).** Port the 12-row table as data: radius, power, stop
   time, particle burst, corona sizes/colours, shake - drives 4 and the particle bursts.
6. **Emitter bookkeeping from `CParticleObject` (M).** Close/far list, 70-object cap,
   `skipFrames`/`creationChance`, 2d-effect types (`ParticleObject.cpp:132-365`,
   `:474-1038`; `Particle.cpp:2496-2534`).
7. **Fire manager gameplay logic (F1, M).** Damage cadence, water extinguish, ped/vehicle
   state links, script opcodes. Only worth it if we want to *change* fire behaviour, not
   just its look.
8. **T2 flipbook / T3 raymarch tiers (L).** Per `oe-fire-perf.md` §6: T2 capped at
   96 puffs x 8 slices is the strict-budget ceiling; T3 opt-in with half-res. Needs a new
   particle target and a shader family.

Not worth lifting: ReVC's dead propagation flag, the dummy RNG calls
(`Fire.cpp:135`), and the swapped-argument permanent shadow (`Explosion.cpp:120-125`).
