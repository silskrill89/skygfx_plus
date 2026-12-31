# ReVC-02 - Full particle / FX catalog (ReVC)

RC2 lane. Date 2026-12-20. Read-only research; the only file written is this report.

## Sources

- **ReVC code**: `E:/dev(dave)/releases/GTASource/GTA SA RE/re3-master/src` (ReVC decompilation tree).
  `renderer/Particle.cpp` and `renderer/ParticleType.h` are byte-identical in the sibling `re3-miami`
  checkout (`diff -q`); both checkouts carry the same particle source layout.
- **ReVC data**: `PARTICLE.CFG` is a game asset, not shipped in the source tree. The only real
  `PARTICLE.CFG` on disk is GTA III's
  (`E:/dev(dave)/releases/GTASource/GTA 3 RE/source/re3-master/gamefiles/data/PARTICLE.CFG`);
  the Vice City copies under `VC_PC` are empty placeholder directories.
  All per-effect numeric values taken from that file are marked `‡` and are a **III proxy**, not VC values.
  VC-only particle types have no `‡` data.
- **SA reference**: `E:/SDKs/gta-reversed/source/game_sa/Fx` (Fx system) and the effects.fxp name list in
  `source/toolsmenu/DebugModules/ParticleDebugModule.cpp:8-16`.

All paths in the catalog are relative to `re3-master/src/`. SA paths are relative to
`gta-reversed/source/`.

## Anchor abbreviations

| Code | File |
|---|---|
| P | `renderer/Particle.cpp` |
| PT | `renderer/ParticleType.h` |
| PM | `renderer/ParticleMgr.cpp` |
| PMh | `renderer/ParticleMgr.h` |
| Ph | `renderer/Particle.h` |
| PO | `objects/ParticleObject.cpp` |
| POh | `objects/ParticleObject.h` |
| SFX | `renderer/SpecialFX.cpp` |
| MB | `renderer/MBlur.h` |
| SD | `extras/screendroplets.cpp` |
| W | `weapons/Weapon.cpp` |
| BI | `weapons/BulletInfo.cpp` |
| EX | `weapons/Explosion.cpp` |
| PI | `weapons/ProjectileInfo.cpp` |
| AU | `vehicles/Automobile.cpp` |
| BK | `vehicles/Bike.cpp` |
| BT | `vehicles/Boat.cpp` |
| VH | `vehicles/Vehicle.cpp` |
| HE | `vehicles/Heli.cpp` |
| PL | `vehicles/Plane.cpp` |
| PE | `peds/Ped.cpp` |
| PF | `peds/PedFight.cpp` |
| OB | `objects/Object.cpp` |
| ST | `objects/Stinger.cpp` |
| WL | `renderer/WaterLevel.cpp` |
| WE | `renderer/Weather.cpp` |
| WC | `renderer/WaterCannon.cpp` |
| FI | `core/Fire.cpp` |
| GR | `control/Garages.cpp` |
| SC | `control/Script6.cpp` |
| RP | `control/Replay.cpp` |
| GL | `renderer/Glass.cpp` |
| PH | `entities/Physical.cpp` |
| WD | `core/World.cpp` |
| WEFF | `weapons/WeaponEffects.cpp` |

## Legend

- **Blend**: `A` = additive (`ONE/ONE`, the default when no flag is set), `α` = alpha
  (`SRCALPHA/INVSRCALPHA`, flag `DRAW_OPAQUE`), `D` = dark (`SRCALPHA/ONE`, flag `DRAW_DARK`),
  `2D` = no sprite; the effect is drawn through the CMBlur screen-distortion pass, `-` = no raster assigned.
  `‡` = blend inferred from the III cfg flags (Appendix A).
- **Physics**: `g` = gravity (`m_fGravitationalAcceleration`), `f` = friction code
  (50/80/90/95/96/99), `Z1` = `ZCHECK_FIRST`, `ZS` = `ZCHECK_STEP`, `ZB` = `ZCHECK_BUMP`,
  `ST/SP/VT` = screen/speed/vertical trail, `D2` = `DRAWTOP2D`, `CO` = `CLIPOUT2D`,
  `RV` = `RAND_VERT_V`, `CA` = `CYCLE_ANIM`. All flags are loaded from `PARTICLE.CFG`
  (`PMh:7-23`, `PM:236-238`).
- **Life**: default `m_nLifeSpan` from cfg unless the caller passes an explicit `nLifeSpan`
  (`P:907-910`), jittered by `m_nLifeSpanErrorShape` (`P:1022-1029`).
- **Count**: particles emitted per trigger.
- **SA**: `✔` = SA has an equivalent in effects.fxp, `◐` = partial/analogous, `✘` = none.
  Names in parentheses are effects.fxp entries from `ParticleDebugModule.cpp:8-16`.

---

# 1. Architecture

ReVC uses the classic GTA sprite-particle system:

- **Fixed pool of 750 particles** (`MAX_PARTICLES_ON_SCREEN`, `P:25`), one free list
  (`m_pUnusedListHead`, `P:152`, `P:261-305`). Exhaustion silently drops the spawn (`P:893-896`).
- **83 particle types** in `tParticleType` (`PT:3-92`), one `tParticleSystemData` (0x94 bytes)
  each (`PMh:26-71`), loaded from `data/PARTICLE.CFG` (`PM:9`, `PM:24-255`).
  Each type owns a linked list of live particles.
- **`CParticleObject` emitters**: 70 slots (`POh:7`), close list (100 m around the camera) and
  far list (updated 1/32 frames), each object has a particle type, cycle count, skip-frames,
  creation chance and remove timer (`PO:474-1058`).
- **Textures** come from `models/particle.txd` (`P:329-489`).
- **Rendering** is a sprite batch (`CSprite::RenderBufferedOneXLUSprite*`), with per-type
  texture animation frames and three blend modes selected by flags; screen-space effects are
  diverted into `CMBlur` distortion rectangles (`P:1788-2306`).
- Related systems: `CParticleObject` (2dfx emitters), `ScreenDroplets` (modern screen-space
  droplets, `SD:10-13`), `CBulletTraces`, `CMotionBlurStreaks`, `CBrightLights`, `CShinyTexts`,
  `CMoneyMessages` (`SFX`), `CWeaponEffects` crosshair (`weapons/WeaponEffects.cpp`).

Global limits: 750 particles, 70 particle objects, 8 hydrant audio entities (`POh:7-8`).

## 1.1 PARTICLE.CFG schema

41 whitespace-separated fields per line, in enum order (`PMh:75-124`, loader `PM:60-248`).
Type identity comes from the line number, not from the name (`PM:72-78`).

| Field | Member | Meaning |
|---|---|---|
| A | `m_aName` | name (max 20 chars) |
| B,C,D | `m_RenderColouring` | base RGB |
| E | `m_InitialColorVariation` | +/- % per channel, clamped to 100 |
| F,G,H | `m_FadeDestinationColor` | colour fade target RGB |
| I | `m_ColorFadeTime` | ms for the colour fade |
| J | `m_fDefaultInitialRadius` | sprite radius |
| K | `m_fExpansionRate` | size change per frame |
| L,M,N | `m_nFadeToBlackInitialIntensity`, `...Time`, `...Amount` | brightness fade |
| O,P,Q | `m_nFadeAlphaInitialIntensity`, `...Time`, `...Amount` | alpha fade |
| R,S,T | `m_nZRotationInitialAngle`, `...ChangeTime`, `...AngleChangeAmount` | sprite roll |
| U,V,W | `m_fInitialZRadius`, `m_nZRadiusChangeTime`, `m_fZRadiusChangeAmount` | orbital radius |
| X,Y,Z | `m_nAnimationSpeed`, `m_nStartAnimationFrame`, `m_nFinalAnimationFrame` | texture animation |
| AA | `m_nRotationSpeed` | signed roll speed |
| AB | `m_fGravitationalAcceleration` | gravity (negative = buoyancy) |
| AC | `m_nFrictionDecceleration` | 0/50/80/90/95/96/99 |
| AD | `m_nLifeSpan` | ms |
| AE,AF,AG,AH | `m_fPositionRandomError`, `m_fVelocityRandomError`, `m_fExpansionRateError`, `m_nRotationRateError` | randomisers |
| AI | `m_nLifeSpanErrorShape` | lifetime distribution shape |
| AJ | `m_fTrailLengthMultiplier` | trail scale |
| AK,AL | `m_vecTextureStretch` | X/Y stretch |
| AM | `m_fWindFactor` | wind influence |
| AN | `m_fCreateRange` | squared max camera distance |
| AO | `Flags` | see below |

## 1.2 Flags

`ZCHECK_FIRST` 1, `ZCHECK_STEP` 2, `DRAW_OPAQUE` 4, `SCREEN_TRAIL` 8, `SPEED_TRAIL` 16,
`RAND_VERT_V` 32, `CYCLE_ANIM` 64, `DRAW_DARK` 128, `VERT_TRAIL` 256, unused 512,
`DRAWTOP2D` 1024, `CLIPOUT2D` 2048, `ZCHECK_BUMP` 4096, `ZCHECK_BUMP_FIRST` 8192 (`PMh:7-23`).

## 1.3 Blend selection

`CParticle::Render` (`P:1792-1804`, `P:1829-1849`, `P:2299-2305`):

- `DRAW_OPAQUE` -> `SRCALPHA / INVSRCALPHA`.
- else `DRAW_DARK` -> `SRCALPHA / ONE`.
- else -> `ONE / ONE` (additive).
- `DRAWTOP2D` sprites are drawn in screen space through `CSprite::RenderBufferedOneXLUSprite2D`
  (`P:1882-2049`); `WATERDROP`, `BLOODDROP`, `HEATHAZE`, `HEATHAZE_IN_DIST` and `WATER_HYDRANT`
  instead queue `CMBlur::AddRenderFx` rectangles (`MB:3-13`): `FXTYPE_WATER1/2`, `FXTYPE_BLOOD1/2`,
  `FXTYPE_HEATHAZE`, `FXTYPE_SPLASH1`.
- Trails: `SPEED_TRAIL`, `SCREEN_TRAIL`, `VERT_TRAIL` stretch the sprite along its motion
  (`P:2154-2261`).

---

# 2. Catalog - particle types (83)

## 2.1 Sparks and collision (`0-2`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 0 | SPARK | bullet/rotor/vehicle impact | rainsmall | A‡ | g .001‡ f 1‡ SP+RV‡ | 300‡ | 1/call; rotor 4 per collision | ✔ prt_spark | VH:746; W:761,1014; BI:186; P:497-501 |
| 1 | SPARK_SMALL | vehicle body damage, rotor scrape, bullet impact | rainsmall | A‡ | g .001‡ f 1‡ ST+RV‡ | 500‡ | 2-9 per damage tick (`(rand&7)+2`, AU:4414) | ✔ prt_spark_2 | AU:1904-1910,4329,4414; VH:731-742; PH:1231; P:498-501 |
| 2 | WATER_SPARK | water-surface sparkle on wave polygons | spark | VC cfg | VC cfg | VC cfg | 1 per poly vertex | ◐ (water_splash) | WL:1973-2461 (8 sites); P:504-505 |

## 2.2 Blood and gore (`6-8`, `10`, `41`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 6 | BLOOD | ped/player shot or hit, `nastyGame` + on-screen | blood | α‡ | g .03‡ f 1‡ Z1‡ | 2000‡ | 3 per hit, +2 heavy, +2 chainsaw | ✔ prt_blood | PF:1175,2245; W:640-648; P:536-537 |
| 7 | BLOOD_SMALL | shotgun/melee/rotor gore | bloodsplat2 | α‡ | g .005‡ f 1‡ Z1+SP+RV‡ | 2000‡ | 16 from rotor gore (VH:718); 1-5 elsewhere | ✔ prt_blood | VH:718; PF:3239,3287; W:664,1471; BI:150; P:540-542 |
| 8 | BLOOD_SPURT | knife/shotgun close hit, ped damage | bloodsplat2 | α‡ | g .005‡ f 1‡ SP+RV‡ | 2000‡ | 4 (PE:4965), 3 (knife) | ✔ prt_blood | PE:4965; PF:2230-2234; W:683; P:540-542 |
| 10 | DEBRIS2 | gore chunks from chainsaw/melee | gunge | α‡ | g .01‡ f 99‡ ZS+OPQ+RV‡; bounces off ground (`P:1600-1607`) | 1000‡ | 1/call | ◐ prt_cardebris | W:671; PF:3293; P:550-551 |
| 41 | BLOODDROP | chainsaw blood on screen | - (2D) | 2D `FXTYPE_BLOOD1/2` | screen-space rect, stretched by remaining life (`P:1942-1966`) | VC cfg | 1 per hit | ◐ (screen blood) | W:676; P:574-579,1942-1966 |

## 2.3 Fire and explosions (`13,14,27,42-45,59,60,75`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 13 | FLAME | fire objects (small/big fire 2dfx) | flame1 | A‡ | g -.005‡ f 1‡ | 2000‡ | 1 per cycle | ✔ flame/fire | PO:524,555; P:558-560 |
| 14 | FIREBALL | burning car, flamethrower/molotov | flame5 -> **flame1** (bug, `P:415-421`) | A‡ | g -.003‡ f 96‡; spawns a HEATHAZE each update (`P:1263-1267`) | 2000‡ | 2-4 per tick | ◐ fire_med | AU:2033-2037; W:2163-2166; P:563-564 |
| 27 | CARFLAME | car/bike/boat/hydrant fire | flame1 | A‡ | g -.005‡ f 1‡ | 2000‡ | 1 per fire tick | ✔ fire_car/overheat_car | FI:131; AU:1560; BK:1120; BT:293; P:558-560 |
| 42 | EXPLOSION_MEDIUM | barrel/molotov/vehicle explosion | explo01-06 (anim) | A‡ | g -.001‡ f 96‡; size randomised 0.3-0.8 (`P:1093-1098`) | 6000‡ | 6 (barrel), 5*ff (molotov), 1-2 repeatedly (car) | ✔ explosion_medium | EX:312,415,442; PO:582,614; P:621-625 |
| 43 | EXPLOSION_LARGE | tank grenade / heli bomb | explo01-06 | A‡ | g -.001‡ f 96‡; size 0.8-1.4 (`P:1100-1105`) | 6000‡ | 10*ff per iteration | ✔ explosion_large | EX:472; P:621-625 |
| 44 | EXPLOSION_MFAST | heli explosion ring, jet explosion | explo01-06 | A‡ | g -.001‡ f 96‡ | 3500‡ | 10 per heli explosion; `3*4*fPower` in AddJetExplosion | ✔ explosion_small | P:2350-2372; EX:265; P:621-625 |
| 45 | EXPLOSION_LFAST | grenade/rocket initial blast | explo01-06 | A‡ | g -.001‡ f 96‡ | 3500‡ | 1 per blast | ◐ explosion_tiny | EX:172,203,274; P:621-625 |
| 59 | CARFLAME_SMOKE | smoke above burning vehicles, fire objects | cloudmasked | α‡ | g -.008‡ f 95‡; sub-sampled (`P:877-888`); size-culled (`P:2104-2106`) | 2000‡ | 1 per fire tick, 4 per big fire | ◐ fire_car | FI:137; PO:533,566; AU:1568; BK:1128; P:632-638 |
| 60 | FIREBALL_SMOKE | rocket/fireball trails | cloudmasked | α‡ | g -.004‡ f 95‡ | 2000‡ | 1 per cycle | ◐ fire_med | PO:599,627; P:632-638 |
| 75 | ROCKET_SMOKE | rocket projectile, emitted along the travelled line | cloudmasked | VC cfg | VC cfg; line emission `AddParticlesAlongLine` | caller 3000 (`PI:306`) | ~1 per 0.7 m of flight | ◐ (smoke trail) | PI:306; P:632-638 |

## 2.4 Smoke, steam and gas (`17-23,28-33,50,51,57,58,61`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 17 | GUNSMOKE | no native caller (legacy) | - (no raster) | A‡ | g -.002‡ f 95‡ | 1000‡ | - | ✔ gunsmoke | P:573-579 |
| 18 | GUNSMOKE2 | muzzle smoke, vehicle MG | rubber1-5 | α‡ | g -.001‡ f 80‡; minigun spawns HEATHAZE (`P:1269-1282`) | 1400‡ | 1-3 per shot, 15 in tank burst (AU:3364) | ✔ gunsmoke | W:1171,1203-1205,1285; AU:3370; P:581-584 |
| 19 | CIGARETTE_SMOKE | no native caller | gunsmoke3 | VC cfg | VC cfg | VC cfg | - | ✔ cigarette_smoke | P:587-588 |
| 20 | SMOKE | weapon smoke, dry-ice object | smoke1-5 | A‡ | g -.01‡ f 95‡ | 1000‡ | 1 per cycle | ✔ smoke30m | W:3086; PO:295; P:521-533 |
| 21 | SMOKE_SLOWMOTION | dry-ice slow-motion object | smoke1-5 | A‡ | g -.003‡ f 95‡ | 3000‡ | 1 per cycle | ◐ smoke30m | PO:305; P:521-533 |
| 22 | DRY_ICE | no native caller (dry-ice object uses SMOKE) | smoke1-5 | VC cfg | VC cfg | VC cfg | - | ◐ vent/vent2 | P:524-525 |
| 23 | TEARGAS | tear-gas projectile cloud | heathaze | VC cfg | VC cfg | VC cfg | 3 per tick | ✔ teargas | PI:297-299; P:591-592 |
| 28 | STEAM | heli MG hit on ground | smoke1-5 | A‡ | g -.005‡ f 95‡ | 2000‡ | 1 per hit | ✔ vent | P:1692-1697; P:526-529 |
| 29 | STEAM2 | boat foam ring | smokeII_3 | α‡ | g -.002‡ f 95‡ | 8000‡ | 2 per animation frame | ✔ vent2 | SFX:1452; P:509-510 |
| 30 | STEAM_NY | street steam objects, boat foam trail | smokeII_3 | α‡ | g -.005‡ f 95‡ | 1400‡ | 1 per object tick; 1 per foam frame | ✔ vent | P:2512,2515; SFX:1477; P:510-512 |
| 31 | STEAM_NY_SLOWMOTION | fire extinguish, water cannon, wheel steam | smokeII_3 | α‡ | g -.0015‡ f 95‡ | 1400‡ | 2 per extinguish tick | ◐ vent | FI:411-412; WC:246; AU:2605,2646,2847; P:510-513 |
| 32 | GROUND_STEAM | hurricane splashes, after-rain ground stream | smokeII_3 | VC cfg | VC cfg | VC cfg | 20 per weather tick | ◐ vent | WE:392,419; P:511-513 |
| 33 | ENGINE_STEAM | damaged engine | smokeII_3 | α‡ | g -.005‡ f 95‡; sub-sampled; speed x2 in size growth (`P:1422-1423`) | 4000‡ | 1 per damage tick | ✔ overheat_car | AU:651-675,4431,4436; BK; BT; P:513-514 |
| 50 | WATER_CANNON | no native caller | smoke1-5 | VC cfg | VC cfg | VC cfg | - | ◐ water_fountain | P:526-529 |
| 51 | EXTINGUISH_STEAM | no native caller | smoke1-5 | VC cfg | VC cfg | VC cfg | - | ✔ extinguisher | P:526-529 |
| 57 | ENGINE_SMOKE | damaged engine (electric/low health) | cloudmasked | α‡ | g -.009‡ f 95‡; sub-sampled; size-culled | 2000‡ | 1 per damage tick | ✔ overheat_car | AU 8 sites; BK; BT; P:632-638 |
| 58 | ENGINE_SMOKE2 | damaged engine, explosion smoke | cloudmasked | α‡ | g .002‡ f 1‡; sub-sampled | 1300‡ | 1 per tick | ◐ overheat_car_electric | AU:1570,4416,4429; BK:1123,2210; BT:300; EX 2; P:632-638 |
| 61 | PAINT_SMOKE | no native caller | smoke1-5 | A‡ | g 0‡ f 95‡ | 3000‡ | - | ✔ spraycan | P:531-533 |

## 2.5 Vehicles, wheels and rotors (`3-5,39,52-56,63,64,66-69`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 3 | WHEEL_DIRT | wheel on grass/gravel/mud | smokeII_3 | α‡ | g .002‡ f 1‡ | 1000‡ | 4 per contact | ✔ prt_wheeldirt | AU:4485-4503; BK:2261-2279; P:508-519 |
| 4 | SAND | wheel on sand | smokeII_3 | VC cfg | VC cfg | VC cfg | 1 per contact | ✔ prt_sand/prt_sand2 | AU:4516; BK:2291; P:509-519 |
| 5 | WHEEL_WATER | no native caller; on ground hit spawns rain splashes (`P:1519-1553`) | smoke1-5 | A‡ | g .004‡ f 1‡ Z1‡ | 1000‡ | 1/call | ◐ water_speed | P:521-522,1519-1553 |
| 39 | WATERSPRAY | wheel spray on wet roads | waterspray1-3 | VC cfg | VC cfg | VC cfg | 1 per contact (alternate frames) | ◐ (water spray) | AU:4524; BK:2298; P:617-618 |
| 52 | PED_SPLASH | car wheels in water | carsplash_01-04 | A‡ | g .01‡ f 1‡ VT‡ | 2000‡ | 1 per wheel | ◐ prt_splash | AU:3836; P:601-605 |
| 53 | PEDFOOT_DUST | ped footstep on hard surfaces | smokeII_3 | α‡ | g -.0005‡ f 1‡ | 1000‡ | `times` per step | ◐ | PE:3130; P:514-516 |
| 54 | CAR_DUST | no native caller | smokeII_3 | VC cfg | VC cfg | VC cfg | - | ◐ prt_wheeldirt | P:514-516 |
| 55 | HELI_DUST | rotor downwash | smoke1-5 | A‡ | g -.001‡ f 1‡ | 1000‡ | many, area-sampled | ✔ heli_dust | VH:2208; AU:3359; P:526-530 |
| 56 | HELI_ATTACK | Hunter MG tracer | rainsmall | A‡ | ZS+ST‡; on ground hit -> STEAM (`P:1692-1697`) | 500‡ | 1 per shot | ◐ heli_dust | W:3035; P:498-501 |
| 63 | CARCOLLISION_DUST | car collision, Yardie door smoke | collisionsmoke | α‡ | g -.0015‡ f 90‡; sub-sampled; size-culled | 2000‡ | 1 per collision, 5 per door | ✔ prt_collisionsmoke | AU:4335; P:2402; P:641-643 |
| 64 | CAR_DEBRIS | car panels/glass breaking | cardebris_01-04 (anim) | α‡ | g .01‡ f 90‡ | 1000‡ | 1-3 per component | ✔ prt_cardebris | OB 8 sites; GL; AU; P:646-649 |
| 66 | HELI_DEBRIS | plane/heli debris | cardebris_01-04 | α‡ | g .065‡ f 90‡ | 1500‡ | 1-2 per event | ◐ prt_cardebris | HE:890; PL:182,236; P:646-649 |
| 67 | EXHAUST_FUMES | vehicle exhaust | smokeII_3 | α‡ | g -.002‡ f 96‡; sub-sampled; size x2 growth; size-culled | 1000‡ | 1-2 per tick | ◐ | AU:2017-2026; BK:1709-1711; P:518-519 |
| 68 | RUBBER_SMOKE | tyre smoke, water puffs | rubber1-5 | α‡ | g -.0005‡ f 1‡; sub-sampled; size-culled | 1000‡ | 1 per wheel tick | ◐ | PO 8; AU 7; PE 2; BK 1; P:583-584 |
| 69 | BURNINGRUBBER_SMOKE | burning tyre | collisionsmoke | α‡ | g -.002‡ f 90‡; sub-sampled; size-culled | 2000‡ | 1-2 per tick | ◐ prt_collisionsmoke | AU:1824-1828; BK:1308-1311; P:641-643 |

## 2.6 Water, wake and splashes (`12,26,40,46-49`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 12 | WATER | no native caller | smoke1-5 | A‡ | g 0‡ f 1‡ | 2000‡ | - | ◐ water_splash | P:521-533 |
| 26 | SPLASH | fountain 2dfx | carsplash_01-04 | A‡ | g 0‡ f 1‡ | 1000‡ | 4 per cycle | ✔ prt_splash | PO:956-974; P:601-605 |
| 40 | WATERDROP | screen droplets from boat wake / car splash | - (2D) | 2D `FXTYPE_WATER1/2` | camera-speed drift, interior clears, max 63 on screen (`P:1182-1222`, `P:1917-1940`) | VC cfg | 1 per splash, capped | ◐ (screen rain) | P:1361; BT:712; P:574-579 |
| 46 | CAR_SPLASH | car/ped water splash, foam, hydrant, easter egg | carsplash_01-04 | A‡ | g .01‡ f 1‡ SP+VT‡; spawns WATERDROP on screen (`P:1295-1374`) | 2000‡ | up to 16 per tick | ✔ water_splash/prt_watersplash | PO 21; AU 4; BT 3; PE 2; P:1148; WC; VH; P:601-605 |
| 47 | BOAT_SPLASH | boat wake at water line | boatwake2 | A‡ | g .01‡ f 1‡ | 1000‡ | 8 per boat tick (OB:259-320) | ✔ prt_boatsplash | OB:259-320; BT 3; W 1; P:628-629 |
| 48 | BOAT_THRUSTJET | no native caller | rubber1-5 | α‡ | g .01‡ f 50‡ | 1600‡ | - | ✔ boat_prop | P:581-584 |
| 49 | WATER_HYDRANT | fountain/hydrant 2dfx | carsplash_01-04 | 2D `FXTYPE_SPLASH1` (`P:2104-2138`) | g .007‡ f 99‡ SP‡; z jitter (`P:1107-1109`) | 500‡ | 4 per cycle | ✔ water_hydrant | PO:222,232,241; P:601-605 |

## 2.7 Rain and weather (`34-38,79-82`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 34 | RAINDROP | no native caller in this port (weather uses RAINDROP_2D); on ground hit spawns RAIN_SPLASH/UP (`P:1487-1517`) | raindrop4 | A‡ | g .05‡ f 1‡ Z1‡ | 1000‡ | 1/call | ◐ (SA rain system) | P:595-599 |
| 35 | RAINDROP_SMALL | no native caller; narrow X render (`P:2262-2273`) | rainsmall | A‡ | g .05‡ f 1‡ Z1‡ | 1000‡ | 1/call | ◐ | P:497-501 |
| 36 | RAIN_SPLASH | rain hitting ground, wheel water | splash1-5 | A‡ | g 0‡ f 1‡ | 500‡ | 1/call | ◐ water_splash | WE:505; P:1494,1529; PO:877; P:608-610 |
| 37 | RAIN_SPLASH_BIGGROW | water circles when car/ped enters water | splash1-5 | A‡ | g 0‡ f 1‡ | 5500‡ | 4 per event | ✔ water_splash_big | PE:1725; AU:3796; P:608-610 |
| 38 | RAIN_SPLASHUP | rain splash-up, ped foot splash, ped rain splash | splash_up1-2 | A‡ | g 0‡ f 1‡ | 50‡ | 1 per call; `times` for foot | ◐ water_splsh_sml | WE:507; PE:3108,4995; P:1505,1540; PO:882; P:613-614 |
| 79 | BEASTIE | ambient flying creature | beastie | VC cfg | circular sine flight, removed within 60 m or above z 40 (`P:1240-1259`) | VC cfg | 1 per 10 frames | ✘ | WE:351; P:668-669 |
| 80 | RAINDROP_2D | 2D rain streak | raindrop4 | A (D2 path) | `DRAWTOP2D`+`CLIPOUT2D`‡, screen space | 1000‡ | `5*Rain` x 3 per tick | ◐ (SA weather rain) | WE:468-484; P:595-598 |
| 81 | HEATHAZE | fireball, minigun, car fire | - (2D) | 2D `FXTYPE_HEATHAZE` | screen rect depends on look direction (`P:1982-2016`) | VC cfg | 1 per fireball update | ✔ (FxInfoHeatHaze) | P:1265,1279; AU:2048-2054; W 2; BK 1; P:576-578 |
| 82 | HEATHAZE_IN_DIST | distant heat haze | - (2D) | 2D `FXTYPE_HEATHAZE` | screen rect, thin Y (`P:1968-1980`) | VC cfg | 1 per tick | ◐ | WE:336; P:576-578 |

## 2.8 Weapons and shells (`15,16,70-74`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 15 | GUNFLASH | muzzle flash, tank MG | gunflash1-4 (anim) | A‡ | g 0‡ f 1‡ | 250‡ | 3-4 per shot | ✔ gunflash | W:1673-1677; AU:3384-3388; P:567-570 |
| 16 | GUNFLASH_NOANIM | most firearms (27 sites) | gunflash1-4 | A‡ | g 0‡ f 1‡ | 25‡ | 3-7 per shot (uzi 7) | ◐ gunflash | W:1155-1165 and 27 sites; P:567-570 |
| 70 | BULLETHIT_SMOKE | bullet impact on walls/vehicles | smoke1-5 | A‡ | g -.001‡ f 90‡ | 2000‡ | 1-2 per impact | ◐ cement/wallbust | W 6; BI:177; ST:178; P:531-533 |
| 71 | GUNSHELL_FIRST | first ejected shell | gunshell | α‡ | g .01‡ f 90‡ ZB+ZBF‡ | 1000‡ | 1 per shot | ✔ prt_gunshell | W:1307; P:652-657 |
| 72 | GUNSHELL | ejected shell (bounce chain start) | gunshell | α‡ | g .01‡ f 90‡ ZB‡ | 1000‡ | 1 per shot | ✔ prt_gunshell | W:1312; P:652-657 |
| 73 | GUNSHELL_BUMP1 | shell hits ground | gunshell | α‡ | g .01‡ f 90‡ ZB‡ | 1000‡ | 1 per bounce | ◐ prt_gunshell | P:1617-1640 |
| 74 | GUNSHELL_BUMP2 | second bounce | gunshell | α‡ | g .01‡ f 90‡ ZB‡ | 400‡ | 1 per bounce | ◐ prt_gunshell | P:1642-1665 |

## 2.9 Debris, ambient and misc (`9,11,24,25,62,65,76-78`)

| # | Effect | Trigger | Texture(s) | Blend | Physics | Life | Count | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 9 | DEBRIS | breaking objects (animated leaf/paper textures) | gameleaf01_64, letter | α‡ | g .01‡ f 95‡; z velocity x0.5-3 (`P:1089-1091`) | 1000‡ | 1 per fragment | ✔ prt_cardebris | OB:642,678; P:545-548 |
| 11 | FLYERS | no native caller | newspaper02_64 | VC cfg | VC cfg; min size 12 px (`P:2090-2097`) | VC cfg | - | ✘ | P:554-555 |
| 24 | GARAGEPAINT_SPRAY | garage paint spray | smoke1-5 | A‡ | g -.0005‡ f 95‡ | 4000‡ | 1 per tick | ✔ spraycan | GR:499; P:526-533 |
| 25 | SHARD | no native caller | raindrop4 | A‡ | g 0‡ f 96‡ | 300‡ | - | ✔ prt_glass | P:595-598 |
| 62 | TREE_LEAVES | no native caller | gameleaf01_64, letter | A‡ | g 0‡ f 1‡ | 1000‡ | - | ✔ tree_hit_fir/palm | P:545-548 |
| 65 | BIRD_DEBRIS | shot seagull | cardebris_01-04 | VC cfg | VC cfg | VC cfg | 8 per kill | ✘ | P:2470-2489 |
| 76 | TEST | debug / chainsaw blood | cloudmasked | D‡ | g 0‡ f 1‡ | 3000‡ | 1/call | ✘ | W:660; PF:2237,3234,3282; VH:719-720; P:632-638 |
| 77 | BIRD_FRONT | distant seagulls | birdf_01-04 (anim) | α‡ | CYCLE_ANIM‡, 8000 ms | 8000‡ | 1 per spawn | ✘ | WL:3046; P:660-661 |
| 78 | SHIP_SIDE | horizon ships | boats_01-08 (anim) | VC cfg | VC cfg; fade-in 96 alpha, fade-out at end (`P:2418-2432`) | VC cfg | 1 per 4 s | ✘ | WL:3105; P:664-665 |

---

# 3. Catalog - `CParticleObject` emitters (22)

`eParticleObjectType` (`POh:10-34`). Each object re-emits every `m_nSkipFrames` frames with
`m_nCreationChance` (0 = always), `m_nNumEffectCycles` particles per burst, culled at 100 m
(`PO:474-1058`). Trigger `2dfx` = `EFFECT_PARTICLE` mapping in `P:2510-2532`.

| ID | Object | Emits | Cycles | Skip | Chance | Target/notes | Native triggers | SA | Anchors |
|---|---|---|---|---|---|---|---|---|---|
| 0 | PAVEMENT_STEAM | STEAM_NY | 1 | 3 | 8 | 2dfx type 0 | P:2512 | ✔ vent | PO:174-181 |
| 1 | PAVEMENT_STEAM_SLOWMOTION | STEAM_NY_SLOWMOTION | 1 | 1 | 8 | - | - | ◐ vent | PO:183-190 |
| 2 | WALL_STEAM | STEAM_NY | 1 | 3 | 8 | 2dfx type 1 | P:2515 | ✔ vent | PO:192-199 |
| 3 | WALL_STEAM_SLOWMOTION | STEAM_NY_SLOWMOTION | 1 | 1 | 8 | - | - | ◐ | PO:201-208 |
| 4 | DARK_SMOKE | STEAM_NY (tinted 16,16,16,255) | 1 | 3 | 8 | 2dfx type 4 | P:2524 | ◐ smoke30m | PO:210-218 |
| 5 | FIRE_HYDRANT | WATER_HYDRANT | 1 | 1 | 0 | target z 0.3, 5 s life, hydrant audio | WD:2157; PH:681 | ✔ water_hydrant | PO:239-249 |
| 6 | CAR_WATER_SPLASH | CAR_SPLASH | 0 | 1 | 0 | registers ScreenDroplets splash (`SD:68`) | AU:3764-3774 | ✔ water_splash | PO:251-262 |
| 7 | PED_WATER_SPLASH | CAR_SPLASH | 0 | 1 | 0 | same | PE:1673,1709; BK:2687 | ✔ water_splash | PO:251-262 |
| 8 | SPLASHES_AROUND | SPLASH | 15 | 2 | 0 | random offset by size | AU:3812; PE:1738 | ◐ prt_splash | PO:264-271 |
| 9 | SMALL_FIRE | FLAME + CARFLAME_SMOKE | 1 | 2 | 2 | 1 flame + 1 smoke | P:2521 | ✔ fire | PO:273-281 |
| 10 | BIG_FIRE | FLAME + 4x CARFLAME_SMOKE | 1 | 2 | 4 | - | - | ✔ fire_large | PO:283-291 |
| 11 | DRY_ICE | SMOKE | 1 | 1 | 0 | 2dfx type 2 | P:2518 | ◐ vent | PO:293-301 |
| 12 | DRY_ICE_SLOWMOTION | SMOKE_SLOWMOTION | 1 | 1 | 0 | - | - | ◐ | PO:303-311 |
| 13 | WATER_FOUNTAIN_VERT | WATER_HYDRANT | 1 | 1 | 0 | target z 0.1; 4 splash + hydrant | P:2527 | ✔ water_fountain | PO:220-228 |
| 14 | WATER_FOUNTAIN_HORIZ | WATER_HYDRANT | 1 | 1 | 0 | 3x CAR_SPLASH | P:2530 | ✔ water_fountain | PO:230-237 |
| 15 | FIRE_TRAIL | EXPLOSION_MEDIUM | 1 | 3 | 2 | rand vel 0.01 | - | ◐ fire | PO:313-321 |
| 16 | SMOKE_TRAIL | FIREBALL_SMOKE | 1 | 1 | 2 | rand vel 0.02 | - | ◐ smoke30m | PO:323-331 |
| 17 | FIREBALL_AND_SMOKE | FLAME then FIREBALL_SMOKE | 1 | 1 | 0 | rand vel 0.1 | - | ◐ fire_med | PO:333-341 |
| 18 | ROCKET_TRAIL | FLAME / FIREBALL_SMOKE | 1 | 2 | 8 | rand vel 0.1 | - | ◐ | PO:343-351 |
| 19 | EXPLOSION_ONCE | EXPLOSION_LARGE | 1 | 1 | 0 | removed immediately | - | ✔ explosion_large | PO:353-361 |
| 20 | CATALINAS_GUNFLASH | (not wired) | - | - | - | no case in `AddObject` switch | - | ✘ | POh:32 |
| 21 | CATALINAS_SHOTGUNFLASH | (not wired) | - | - | - | no case in `AddObject` switch | - | ✘ | POh:33 |

---

# 4. Screen-space and non-sprite FX

| Effect | Trigger | Blend / target | Details | Anchors |
|---|---|---|---|---|
| WATERDROP | boat wake, car splash on screen | 2D, `FXTYPE_WATER1/2` | max 63 on screen, cleared indoors, camera-speed drift, stretched by remaining life | P:1182-1222, 1361, 1917-1940 |
| BLOODDROP | chainsaw blood | 2D, `FXTYPE_BLOOD1/2` | same rect path, thicker with life | P:1942-1966 |
| HEATHAZE / HEATHAZE_IN_DIST | fireballs, minigun, distant haze | 2D, `FXTYPE_HEATHAZE` | look-direction dependent rect | P:1968-2016 |
| WATER_HYDRANT splash | hydrant/fountain | 2D, `FXTYPE_SPLASH1` | queued instead of sprite | P:2104-2138 |
| ScreenDroplets | rain/water splash on camera | custom pixel shader: droplet mask over a screen copy | 2000 drops + 700 moving max, mask 64x64, sizes 4-15 at 640 width | SD:10-13, 25-27, 105-120; SD:68 |
| CBulletTraces | gunshots, lines behind-camera clipped | alpha (`SRCALPHA/INVSRCALPHA`), `smoketrail` texture | 16 max; life 750/1000/2000 ms by weapon class, thickness .4/.7/1.0, visibility 150/200/220; lifetime halved when 5 active, quartered when 10 | SFX:388-485, 487-626 |
| CMotionBlurStreaks | melee weapon swings (bat/club/katana) | alpha, untextured, fog on | 3-frame trail, colour 100,100,100 | SFX:253-377; SFX:102-131 |
| CBrightLights | car/traffic/siren lights | alpha, untextured geometry buffer | 60 m fade, 8 quads per car light | SFX:950-1197 |
| CShinyTexts | shiny text quads | additive `ONE/ONE` | walk-dont texture or flat | SFX:1199-1339 |
| CMoneyMessages | money pickup text | font billboard | 2000 ms lifetime | SFX:1343-1420 |
| C3dMarkers | arrow/cylinder markers | textured 3D atomics | pulse + rotation | SFX:649-941 |
| CWeaponEffects crosshair | target marking | alpha; `rwBLENDINVDESTALPHA` (bug) or inv-src under FIX_BUGS | rotates 0.02 rad/frame | WEFF:68-133 |

---

# 5. San Andreas comparison

SA does not use the ReVC sprite-particle system at all. Every effect is a
data-driven **Fx system** loaded from `models/effects.fxp` (`Fx/Fx.cpp:125`):

- `FxManager_c` loads blueprint systems; each `FxPrimBP_c` carries its own
  source/dest blend IDs and alpha flag (`Fx/FxPrimBP.h:56-59`), textures, and an
  `FxInfoManager_c` of pluggable info blocks (`eFxInfoType.h:8-53`):
  emitter rate/size/speed/dir/angle/life/pos/weather/rotation, noise, force,
  friction, attract point/line, ground collide, wind, jitter, rot speed, float,
  underwater, colour, size, sprite rect, heat haze, trail, flat, dir, anim
  texture, colour range, self-lit, colour bright, smoke.
- `Fx_c` owns 17 static systems (`prt_blood`, `prt_boatsplash`, `prt_bubble`,
  `prt_cardebris`, `prt_collisionsmoke`, `prt_gunshell`, `prt_sand`, `prt_sand2`,
  `prt_smoke_huge`, `prt_smokeII_3_expand`, `prt_spark`, `prt_spark_2`,
  `prt_splash`, `prt_wake`, `prt_watersplash`, `prt_wheeldirt`, `prt_glass`)
  plus named per-entity systems (`Fx/Fx.cpp:65-83`, `147-158`).
- 2dfx particle effects are named Fx strings, not numeric types
  (`Entity/Entity.cpp:1037-1039`).
- There is no `CParticleObject` / `tParticleType` / `PARTICLE.CFG` in SA
  (no such symbols in gta-reversed; the SA docs state no shipped version has
  `particle.cfg`).

effects.fxp effect names available for mapping (80, `ParticleDebugModule.cpp:8-16`):
`blood_heli, boat_prop, camflash, carwashspray, cement, cloudfast, coke_puff,
coke_trail, cigarette_smoke, explosion_barrel, explosion_crate, explosion_door,
exhale, explosion_fuel_car, explosion_large, explosion_medium, explosion_molotov,
explosion_small, explosion_tiny, extinguisher, flame, fire, fire_med, fire_large,
flamethrower, fire_bike, fire_car, gunflash, gunsmoke, insects, heli_dust, jetpack,
jetthrust, nitro, molotov_flame, overheat_car, overheat_car_electric,
prt_boatsplash, prt_cardebris, prt_collisionsmoke, prt_glass, prt_gunshell,
prt_sand, prt_sand2, prt_smokeII_3_expand, prt_smoke_huge, prt_spark, prt_spark_2,
prt_splash, prt_wake, prt_watersplash, prt_wheeldirt, petrolcan, puke, riot_smoke,
spraycan, smoke30lit, smoke30m, smoke50lit, shootlight, smoke_flare, tank_fire,
teargas, teargasAD, tree_hit_fir, tree_hit_palm, vent, vent2, water_hydrant,
water_ripples, water_speed, water_splash, water_splash_big, water_splsh_sml,
water_swim, waterfall_end, water_fnt_tme, water_fountain, wallbust, WS_factorysmoke`.

---

# 6. Appendix A - III `PARTICLE.CFG` values (proxy, not VC)

The Vice City cfg is not present on disk. These are GTA III's rows
(`.../GTA 3 RE/source/re3-master/gamefiles/data/PARTICLE.CFG`), keyed by name and
included only as a reference for shared effects. III also has `BOAT_WAKE`,
which the VC enum does not. Do not treat these as ReVC values.

| Name | Init radius (E) | Expansion (F) | Life ms (P) | Gravity (N) | Friction (O) | Flags | Flag names |
|---|---|---|---|---|---|---|---|
| BIRD_FRONT | 1.05 | 0.0 | 8000 | 0.0 | 1 | 68 | OPQ+CA |
| BLOOD | 0.02 | 0.0 | 2000 | 0.03 | 1 | 5 | Z1+OPQ |
| BLOOD_SMALL | 0.007 | 0.0 | 2000 | 0.005 | 1 | 53 | Z1+OPQ+SP+RV |
| BLOOD_SPURT | 0.008 | 0.0 | 2000 | 0.005 | 1 | 52 | OPQ+SP+RV |
| BOAT_SPLASH | 0.2 | 0.2 | 1000 | 0.01 | 1 | 0 | - |
| BOAT_THRUSTJET | 1.4 | 0.06 | 1600 | 0.01 | 50 | 4 | OPQ |
| BOAT_WAKE | 1.5 | 0.45 | 1600 | 0.0 | 50 | 4 | OPQ |
| BULLETHIT_SMOKE | 0.15 | 0.03 | 2000 | -0.001 | 90 | 0 | - |
| BURNINGRUBBER_SMOKE | 0.35 | 0.06 | 2000 | -0.002 | 90 | 4 | OPQ |
| CARCOLLISION_DUST | 0.10 | 0.02 | 2000 | -0.0015 | 90 | 4 | OPQ |
| CARFLAME | 0.8 | -0.02 | 2000 | -0.005 | 1 | 0 | - |
| CARFLAME_SMOKE | 0.05 | 0.01 | 2000 | -0.008 | 95 | 4 | OPQ |
| CAR_DEBRIS | 0.5 | 0.0 | 1000 | 0.010 | 90 | 4 | OPQ |
| CAR_SPLASH | 1.0 | 0.00 | 2000 | 0.01 | 1 | 272 | SP+VT |
| DEBRIS | 0.5 | 0.0 | 1000 | 0.01 | 95 | 4 | OPQ |
| DEBRIS2 | 0.04 | 0.0 | 1000 | 0.01 | 99 | 38 | ZS+OPQ+RV |
| ENGINE_SMOKE | 0.5 | 0.04 | 2000 | -0.009 | 95 | 4 | OPQ |
| ENGINE_SMOKE2 | 1.0 | 0.06 | 1300 | 0.002 | 1 | 4 | OPQ |
| ENGINE_STEAM | 0.5 | 0.05 | 4000 | -0.005 | 95 | 4 | OPQ |
| EXHAUST_FUMES | 0.03 | 0.06 | 1000 | -0.002 | 96 | 4 | OPQ |
| EXPLOSION_LARGE | 1.1 | 0.04 | 6000 | -0.001 | 96 | 0 | - |
| EXPLOSION_LFAST | 1.1 | 0.04 | 3500 | -0.001 | 96 | 0 | - |
| EXPLOSION_MEDIUM | 0.6 | 0.04 | 6000 | -0.001 | 96 | 0 | - |
| EXPLOSION_MFAST | 0.6 | 0.04 | 3500 | -0.001 | 96 | 0 | - |
| EXTINGUISH_STEAM | 0.1 | 0.0 | 1000 | 0.0 | 1 | 0 | - |
| FIREBALL | 0.1 | 0.02 | 2000 | -0.003 | 96 | 0 | - |
| FIREBALL_SMOKE | 0.05 | 0.03 | 2000 | -0.004 | 95 | 4 | OPQ |
| FLAME | 0.8 | -0.02 | 2000 | -0.005 | 1 | 0 | - |
| GARAGEPAINT_SPRAY | 0.15 | 0.015 | 4000 | -0.0005 | 95 | 0 | - |
| GUNFLASH | 0.1 | 0.0 | 250 | 0.0 | 1 | 0 | - |
| GUNFLASH_NOANIM | 0.1 | 0.0 | 25 | 0.0 | 1 | 0 | - |
| GUNSHELL | 0.015 | 0.0 | 1000 | 0.010 | 90 | 4100 | OPQ+ZB |
| GUNSHELL_BUMP1 | 0.015 | 0.0 | 1000 | 0.010 | 90 | 4100 | OPQ+ZB |
| GUNSHELL_BUMP2 | 0.015 | 0.0 | 400 | 0.010 | 90 | 4100 | OPQ+ZB |
| GUNSHELL_FIRST | 0.015 | 0.0 | 1000 | 0.010 | 90 | 12292 | OPQ+ZB+ZBF |
| GUNSMOKE | 0.15 | 0.0 | 1000 | -0.002 | 95 | 0 | - |
| GUNSMOKE2 | 0.05 | 0.02 | 1400 | -0.001 | 80 | 4 | OPQ |
| HELI_ATTACK | 0.01 | 0.0 | 500 | 0.0 | 1 | 10 | ZS+ST |
| HELI_DEBRIS | 1.5 | 0.0 | 1500 | 0.065 | 90 | 4 | OPQ |
| HELI_DUST | 0.2 | 0.1 | 1000 | -0.001 | 1 | 0 | - |
| PAINT_SMOKE | 0.1 | 0.01 | 3000 | 0.0 | 95 | 0 | - |
| PEDFOOT_DUST | 0.01 | 0.015 | 1000 | -0.0005 | 1 | 4 | OPQ |
| PED_SPLASH | 0.1 | 0.06 | 2000 | 0.01 | 1 | 256 | VT |
| RAINDROP | 0.4 | 0.0 | 1000 | 0.05 | 1 | 1 | Z1 |
| RAINDROP_2D | 0.5 | 0.0 | 1000 | 0.0 | 1 | 3072 | D2+CO |
| RAINDROP_SMALL | 0.3 | 0.0 | 1000 | 0.05 | 1 | 1 | Z1 |
| RAIN_SPLASH | 0.08 | 0.0 | 500 | 0.0 | 1 | 0 | - |
| RAIN_SPLASHUP | 0.1 | 0.0 | 50 | 0.0 | 1 | 0 | - |
| RAIN_SPLASH_BIGGROW | 0.5 | 0.06 | 5500 | 0.0 | 1 | 0 | - |
| RUBBER_SMOKE | 0.4 | 0.005 | 1000 | -0.0005 | 1 | 4 | OPQ |
| SHARD | 0.03 | 0.0 | 300 | 0.0 | 96 | 0 | - |
| SMOKE | 0.15 | 0.015 | 1000 | -0.01 | 95 | 0 | - |
| SMOKE_SLOWMOTION | 0.15 | 0.015 | 3000 | -0.003 | 95 | 0 | - |
| SPARK | 0.005 | 0.0 | 300 | 0.001 | 1 | 48 | SP+RV |
| SPARK_SMALL | 0.005 | 0.0 | 500 | 0.001 | 1 | 40 | ST+RV |
| SPLASH | 0.1 | 0.007 | 1000 | 0.0 | 1 | 0 | - |
| STEAM | 0.5 | 0.05 | 2000 | -0.005 | 95 | 0 | - |
| STEAM2 | 0.5 | 0.015 | 8000 | -0.002 | 95 | 4 | OPQ |
| STEAM_NY | 0.5 | 0.05 | 1400 | -0.005 | 95 | 4 | OPQ |
| STEAM_NY_SLOWMOTION | 0.5 | 0.05 | 1400 | -0.0015 | 95 | 4 | OPQ |
| TEST | 0.2 | 0.025 | 3000 | 0.0 | 1 | 128 | DK |
| TREE_LEAVES | 0.2 | 0.0 | 1000 | 0.0 | 1 | 0 | - |
| WATER | 0.01 | 0.0 | 2000 | 0.0 | 1 | 0 | - |
| WATERSPRAY | 0.2 | 0.0 | 800 | 0.002 | 1 | 0 | - |
| WATER_CANNON | 0.03 | 0.03 | 1000 | 0.0 | 1 | 0 | - |
| WATER_HYDRANT | 0.8 | 0.01 | 500 | 0.007 | 99 | 16 | SP |
| WHEEL_DIRT | 0.05 | 0.0 | 1000 | 0.002 | 1 | 4 | OPQ |
| WHEEL_WATER | 0.05 | 0.0 | 1000 | 0.004 | 1 | 1 | Z1 |

---

# 7. Appendix B - particle.txd texture inventory

Textures read by the particle system (`P:329-489`) and the effects that use them:

| Texture | Used by |
|---|---|
| smoke1..5 | SMOKE, SMOKE_SLOWMOTION, DRY_ICE, GARAGEPAINT_SPRAY, STEAM, WATER, WATER_CANNON, EXTINGUISH_STEAM, HELI_DUST, PAINT_SMOKE, BULLETHIT_SMOKE, WHEEL_WATER |
| smokeII_3 | WHEEL_DIRT, SAND, STEAM2, STEAM_NY, STEAM_NY_SLOWMOTION, GROUND_STEAM, ENGINE_STEAM, PEDFOOT_DUST, CAR_DUST, EXHAUST_FUMES |
| rubber1..5 | RUBBER_SMOKE, GUNSMOKE2, BOAT_THRUSTJET |
| splash1..5 | RAIN_SPLASH, RAIN_SPLASH_BIGGROW |
| splash_up1..2 | RAIN_SPLASHUP |
| waterspray1..3 | WATERSPRAY |
| explo01..06 | EXPLOSION_MEDIUM/LARGE/MFAST/LFAST |
| gunflash1..4 | GUNFLASH, GUNFLASH_NOANIM |
| birdf_01..04 | BIRD_FRONT |
| boats_01..08 | SHIP_SIDE |
| cardebris_01..04 | CAR_DEBRIS, HELI_DEBRIS, BIRD_DEBRIS |
| carsplash_01..04 | SPLASH, PED_SPLASH, CAR_SPLASH, WATER_HYDRANT |
| boatwake2 | BOAT_SPLASH |
| flame1 | FLAME, CARFLAME |
| flame5 | FIREBALL (raster actually points at flame1, `P:413-421`) |
| raindrop4 | RAINDROP, RAINDROP_2D, SHARD |
| rainsmall | SPARK, SPARK_SMALL, RAINDROP_SMALL, HELI_ATTACK |
| blood | BLOOD |
| bloodsplat2 | BLOOD_SMALL, BLOOD_SPURT |
| gameleaf01_64, letter | DEBRIS, TREE_LEAVES |
| cloud3 | loaded but unused by any type |
| cloudmasked | ENGINE_SMOKE, ENGINE_SMOKE2, CARFLAME_SMOKE, FIREBALL_SMOKE, ROCKET_SMOKE, TEST |
| gunge | DEBRIS2 |
| collisionsmoke | CARCOLLISION_DUST, BURNINGRUBBER_SMOKE |
| bullethitsmoke | loaded but unused (`gpBulletHitTex`, `P:450-451`) |
| gunshell | GUNSHELL_FIRST/GUNSHELL/BUMP1/BUMP2 |
| pointlight | loaded but unused by particles |
| spark | WATER_SPARK |
| newspaper02_64 | FLYERS |
| gunsmoke3 | CIGARETTE_SMOKE |
| dot | loaded but unused |
| heathaze | TEARGAS (raster) |
| beastie | BEASTIE |
| raindrip64, raindripb64, raindrip64_d, raindripb64_d | loaded but unused by any particle type |
| smoketrail (SpecialFX) | CBulletTraces (`SFX:97-98`) |

---

# 8. Matrix

Effort: **S** <= half a day, **M** = 1-3 days, **L** = needs new render targets/hooks.

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| RVC-01 | Sprite particle pool + PARTICLE.CFG table (83 types, 750 particles) | Yes: `P:25`, `PT:3-92`, `PM:24-255` | No: replaced by effects.fxp Fx blueprints (`Fx/Fx.cpp:125`) | No such system; runs the SA engine's Fx system | Reference only - do not port the legacy pool; SA's Fx is the superset | L |
| RVC-02 | Particle-object emitters from 2dfx (22 POBJECT types) | Yes: `PO:172-362`, `P:2510-2532` | Named Fx systems via 2dfx (`Entity/Entity.cpp:1037-1039`) | Inherits SA named-Fx 2dfx | SA already covers it; only a name mapping is missing if ReVC 2dfx data must load | S |
| RVC-03 | Screen-space droplets + heat haze (CMBlur FXTYPE rects) | Yes: `P:1917-2016`, `MB:3-13` | FxInfoHeatHaze (`eFxInfoType.h:38`) + weather rain; no CMBlur rect system | Heat-haze flag in postfx (`src/render/postfx.cpp:374`), `neonWaterdrops`, GPU wake pool without draw | Partial: heat haze present; screen droplet distortion is a worthwhile backport | M |
| RVC-04 | Particle blend modes and trails (DRAW_OPAQUE/DARK, SCREEN/SPEED/VERT trails) | Yes: `P:1792-1847`, `P:2154-2261` | Per-primitive blend IDs (`Fx/FxPrimBP.h:56-59`) + FxInfoTrail (`eFxInfoType.h:39`) | `statecontract` blend profiles; wake pool has no draw yet (`src/render/particles_gpu.h`) | Covered by SA Fx for game particles; our own wake draw path is still open | S |
| RVC-05 | Weather/ambient emitters (2D rain, ground steam, beastie, heat haze in distance) | Yes: `WE:336-507` | CWeather rain + named Fx effects | Inherits SA weather | No port needed; SA weather already is the richer system | S |
