# RC7 - Weather / ambient particle paths (reference read) vs our water drops & GPU particles

Read-only survey of the reverse-engineered source at
`E:/dev(dave)/releases/GTASource/GTA SA RE/re3-master` (the path in the request
spells `E:/dev/dave`; the real mount is `E:/dev(dave)`), plus the matching
`skygfx_plus` modules.

**Tree identity / conflict flag.** The requested path is the San Andreas
reimplementation (`re3-master`), not ReVC. I checked the Vice City tree as well:
`GTA VC RE/source/re3-miami/src/renderer/Weather.cpp`, `Rubbish.cpp` and
`Particle.cpp` are byte-identical in size to the SA tree (662 / 423 / 2534
lines, same anchor lines for every construct cited below). So the "ReVC" and
"SA" columns of the matrix carry the same observed reference behavior; where a
fact is SA-game-specific (hurricane, beastie, heat haze) I say so in the text.

All anchors below are `path:line` relative to `re3-master/` unless prefixed
with `skygfx_plus/`. Everything here is inspection only - no code was edited.

**Important limit on "per-effect numbers".** The particle system table
(initial radius, expansion, lifetime, fade, flags, texture stretch, wind
factor, spawn range) is loaded at runtime from `DATA/PARTICLE.CFG`
(`src/renderer/ParticleMgr.cpp:9,24-255`). That data file is not in the
repository, so exact lifetime / size / blend-flag values per type are not
recoverable from source. What the source does fix is: who spawns what, with
which position/velocity/color/size/explicit lifespan, which texture each type
draws, and the render-state rules. Values marked "(cfg)" below live in
`PARTICLE.CFG`. Textures come from `particle.txd`
(`src/renderer/Particle.cpp:329-489`).

---

## 1. Source map

| File | Role |
|------|------|
| `src/renderer/Weather.cpp` / `.h` | Weather state machine, wind/rain scalars, 2D rain, 3D rain streaks, hurricane splashes, post-rain steam, heat haze, beastie, lightning |
| `src/renderer/Particle.cpp` / `.h` | Particle pool (750 fixed), all particle systems, wind advection, ground collision, screen-space water/blood drops, particle rendering |
| `src/renderer/ParticleMgr.cpp` / `.h` | `PARTICLE.CFG` parser + `tParticleSystemData` (0x94 bytes) |
| `src/renderer/ParticleType.h` | `tParticleType` enum (92 types, `MAX_PARTICLES`) |
| `src/renderer/Rubbish.cpp` / `.h` | Wind-blown ground litter (leaves / newspapers), 64 sheets |
| `src/objects/ParticleObject.cpp` / `.h` | Placed environmental emitters (steam, fountains, hydrants, fires, splashes) |
| `src/extras/screendroplets.cpp` / `.h` | Camera rain-lens droplets (the ReVC "neo" droplets), 2000 drops |
| `src/renderer/WaterLevel.cpp` | Water surface mesh + spark particles near the camera |
| `src/vehicles/Boat.cpp` | Boat wake and propeller spray |
| `src/vehicles/Vehicle.cpp`, `Automobile.cpp`, `Bike.cpp` | Heli dust, wheel water/sand/dirt particles |
| `src/renderer/WaterCannon.cpp` | Water cannon jet impact |
| `src/renderer/WindModifiers.cpp` | Local wind field around objects (16 slots, 100 m) |
| `src/core/Game.cpp:886,906,940` | Per-frame update order: weather → particles → rubbish |
| `src/core/main.cpp:1283-1413` | Render order: rubbish, rain streaks, water cannons, particles |
| `src/core/config.h:318-329` | `SCREEN_DROPLETS` compiled only with librw + extended colour filter |

---

## 2. Weather scalar state (the driver for every emitter)

`CWeather::Update` (`src/renderer/Weather.cpp:143-322`) runs every frame and
produces:

- **Rain** `:224-241` - 0 or 0.25-0.5 while rainy/hurricane, toggling every
  ~16.5 s from `(ms >> 14) & 1`; forced to >= 0.5 for the first 24 min of rain
  (`InterpolationValue < 0.4`). `RAIN_CHANGE_SPEED` (`:105`) is defined but the
  scalar is set directly.
- **Wind** `:289-290` - interpolated from `Windyness[]` `:93-101`:
  sunny 0.25, cloudy 0.7, rainy 1.0, foggy 0, extra-sunny 0, hurricane 2.0.
  `WindClipped = min(1, Wind)`.
- **WetRoads** `:210-222`, **CloudCoverage** `:243-249`, **Foggyness**
  `:251-257`, **SunGlare** `:274-287`, **Rainbow** `:267-272`.
- **Lightning** `:167-208` - only in rainy weather; random flash toggling
  (>= 50 ms between changes, `:103`), burst lasts up to 20 frames, thunder
  sound queued `150*(20-duration)` ms later, pad shake
  `40*duration+100`, `2*duration+80`.

`CWeather::Update` then calls `AddRain()` `:306`, `AddHeatHaze()` `:308-318`
and `AddBeastie()` `:320-321`.

---

## 3. Rain

### 3.1 2D raindrops (screen-space sprites)

`CWeather::AddRain` `src/renderer/Weather.cpp:427-511`:

- Bail-outs: `CCullZones::CamNoRain() || PlayerNoRain()` `:429`; in
  first-person inside a roofed car it removes the whole `PARTICLE_RAINDROP_2D`
  system `:431-437`; `Rain <= 0.1` stops spawning `:455-456`.
- Count `:458`: `numDrops = 5*Rain`, `numSplashes = 2*Rain` per frame.
- Per iteration it emits **three** screen drops `:461-484`, each:
  - position: random within the screen (`x` 0..SCREEN_WIDTH, `y` split into
    0..H/5, H/5..H/2, and 0 - three depth bands), `z = 0`;
  - velocity: `(0, 30..40, 0)` - downward screen units/s `:466,474,482`;
  - size `0.1..0.75`, animation frame `(int)Rain & 3` `:468,476,484`.
- Then **one ground-splash probe** `:486-510`: random point within
  `max(10*Rain, 40)/2` metres of the camera position `:486-495`, vertical line
  from +40 down `:498`; if it hits, 15..17 (`numSplashes+15`) `RAIN_SPLASH` /
  `RAIN_SPLASHUP` particles are scattered +-15 m around the hit `:500-508`.

Texture: `PARTICLE_RAINDROP_2D` -> `gpRainDropRaster`, i.e. `raindrop4`
(`src/renderer/Particle.cpp:373-374,596-598`). Splashes use `splash1..5` /
`splash_up1..2` (`:76-83,110-114,608-615`).

Rendering is the 2D sprite path, not the 3D Im3D particle path:
`Particle.cpp:1882-2048` (`DRAWTOP2D`), stretched per drop
`:1902-1911`, drawn through `CSprite::RenderBufferedOneXLUSprite2D*`
`:2037-2045`. Blend is the sprite-buffer default alpha/inv-alpha
(`:1797-1798`); `CLIPOUT2D` culls drops 10 px outside the screen
(`Particle.cpp:1404-1412`). `m_nFinalAnimationFrame`/`m_vecTextureStretch`
are (cfg).

### 3.2 3D rain streaks (the volumetric rain around the camera)

`CWeather::RenderRainStreaks` + `RenderOneRainStreak`
`src/renderer/Weather.cpp:513-647`:

- Pool: `Streaks[35]` (`Weather.h:63`, `Weather.cpp:53`), each
  `{position, direction, timer}` (`Weather.h:66-71`).
- Spawn `:609-622`: when a slot is free, 1/16 chance per frame
  (`(rand & 0xF00) == 0`); direction `(0,0,-12)` `:611`; position =
  `6*CamForward + CamPos + (-1.8*dir.x, -1.8*dir.y, 8)` `:612`, plus
  `2*playerSpeed*60` on x/y when not in a cutscene `:614-615`, plus
  +-5.12 m random on x/y `:619-620`.
- Lifetime `STREAK_LIFETIME = 4.0 s` `:121`; alpha ramp in/out over
  `0.3 s` `:122,592-597`; intensity `= base*0.25` `:597`.
- `base_intensity = (64 - fogReduction)/64 * 255*Rain` `:578`; the whole pass
  is skipped when the camera moves faster than 1.75 `:581`.
- Position advances `secondsElapsed * direction` `:600`; distance fade
  8..16 m (`:115-116,547-552`).
- Geometry per streak: 5 vertices / 12 indices `:518-571`, a vertical
  billboard **11 units up / 9 units right** in camera space `:531-539`;
  UV `10 x 18`, x1.23 for large streaks `:112-114,540-545`.
- Blend `:625-643`: zwrite off, ztest on, fog off, **SRC=ONE, DEST=ONE
  (additive)**, vertex alpha on, texture `gpRainDropTex` = `raindrop4`
  `:632`; states restored after `:638-643`.

### 3.3 Raindrop ground impacts (3D particle)

`PARTICLE_RAINDROP` / `RAINDROP_SMALL` are defined and fully handled
(`Particle.cpp:596-599,1487-1517`) but **no source file spawns them** in this
tree (grep over `src` finds only the enum, the raster map and the update
case). In `re3` they are effectively dormant (scripts in the retail game can
still emit them). When one exists: on ground contact it is removed and emits
one `RAIN_SPLASH` or `RAIN_SPLASHUP` at ground z+0.05 `:1487-1515`. Its
texture is `raindrop4` (`:596-598`) and its collision is `ZCHECK_FIRST`
(`AddParticle` ground trace `:1031-1066`).

### 3.4 Screen droplets (water on the lens) - the native counterpart of our neoWaterdrops

Two layers exist:

**(a) `PARTICLE_WATERDROP` inside Particle.cpp** (`:1295-1374`,
`:1917-1940`; texture `nil` `:574-579`):

- Spawned when a raindrop / rain splash / car splash / boat splash / 2D
  raindrop is processed within 10 m of the camera `:1303-1333`; max on screen
  `6*cameraSpeed+1`, hard cap 63 `:1303,1330`; no interior `:1333`.
- Position is screen pixels (`x` 50..W-50 or 200..W-200 depending on camera
  speed; `y` full screen or 150..H-200) `:1345-1357`; velocity
  `(-0.25..0.25, 0.1..0.75, -0.01)` `:1335-1340`; size `0.1..0.15`
  `:1365`; frame 0/1 `:1368`.
- It is **not drawn as a sprite**: rendered as a screen-space distortion
  `CMBlur::AddRenderFx(... FXTYPE_WATER1/WATER2)` `:1917-1940`.
- Every 5th drop freezes and gets +1250 ms life `:1190-1197`; camera speed
  pushes drops sideways `:1200-1215`; removed when z <= 1.5 `:1220-1221`;
  counter decremented in `RemoveParticle` `:2316-2319`.

**(b) `ScreenDroplets`** (`src/extras/screendroplets.cpp`, compiled when
`SCREEN_DROPLETS` - librw + extended colour filter, `config.h:318-329`):

- 2000 drops / 700 moving (`screendroplets.h:11-12`), 64x64 procedural
  circular mask `:79-103`, backbuffer as second texture `:208`, custom pixel
  shader `screenDroplet_PS` `:105-131,196-238`.
- Rain fill `:429-438`: `angle = 180 - cameraPitch`, clamped >= 40,
  `(angle-40)/150 * Rain * 0.5` amount; each unit adds 20 drops
  (`FillScreenMoving` `:368-388`). 2000 ms life, fading `:382-384`.
- Camera movement slides drops `:400-427,487-534`; screen-space delta is the
  camera translation projected on right/up/at x10 `:412-415`; drops leave
  500 ms "trace" drops every 20 units of travel `:477-485`.
- Splash registration `:390-398`: a particle object within 50 m (comment:
  "20 originally") sets `ms_splashDuration = 14`, which sprays
  `ndrops[] = {125,250,500,1000,1000,...}` non-fading 10 s drops
  `:452-474`.

VC/SA differences: none in these files (identical trees); in the retail
games the droplets are the "neo" water drops enabled by the Neo pipeline.

---

## 4. Post-rain, hurricane, heat haze, beastie

- **Hurricane ground splashes** `Weather.cpp:371-394` - runs while
  `Wind > 1.1` (`:452-453`). 20 iterations per frame; each picks a distance
  `rand/255 + (-10..30)` m and an angle either fully random or
  `cameraOrientation + (rnd-128)/160` `:380-387`; ground z found by raycast;
  emits `PARTICLE_GROUND_STEAM` with velocity `(-0.002,-0.002,0.015)` and
  colour `(255,255,255,32)` `:392`.
- **Steam after rain** `Weather.cpp:398-425` - for 800 frames after rain stops
  (`StreamAfterRainTimer`), only 6..18 h, same 20-particle ring around the
  camera/target entity, velocity `(0,0,0.015)`, alpha 24 `:401-419`.
- **Heat haze** `Weather.cpp:324-337` - sunny, not interior/cutscene, every
  8th frame; screen-space position (`x = W/2`, `y` 40..90 % of H or 25..90 %
  in first person), `PARTICLE_HEATHAZE_IN_DIST`; rendered as
  `FXTYPE_HEATHAZE` blur rect (`Particle.cpp:1968-2016`).
- **Beastie** (tumbleweed/bug sprite) `Weather.cpp:339-352` - sunny, not in a
  vehicle, every 10th frame, 5/6 chance; spawns 60..90 m around the camera,
  z +7.5..30. Update `Particle.cpp:1240-1259`: velocity
  `(0.5cos, cos, 0.25sin)`, removed above 40 m z, above speed 2, or closer
  than 60 m to the camera. Texture `beastie` (`:668-670`).

---

## 5. Dust, sand, leaves, "sandstorm"

### 5.1 Dust emitters that actually exist in source

- **Helicopter rotor dust / water** `src/vehicles/Vehicle.cpp:2110-2213` -
  32 (`32+rnd`) points on a ring of radius `radius` around the heli
  `:2136-2140`; ground sampled every 4th point `:2142-2156`; over water it
  emits `STEAM_NY_SLOWMOTION` (colour from timecycle, alpha 8..32) or
  `PARTICLE_CAR_SPLASH` with rotation `0..10`, `0..90`, frame 1 and size
  `0.3*radius*baseSize` `:2160-2175`; over ground a `PARTICLE_HELI_DUST`
  with alpha 32 and surface-tinted colour, only below 20 m `:2176-2208`.
- **Ped foot dust** `src/peds/Ped.cpp:3112-3136` - `PARTICLE_PEDFOOT_DUST` on
  tarmac / gravel / pavement / sand / beach, size passed in.
- **Ped foot splash** `Ped.cpp:3099-3110` - `PARTICLE_RAIN_SPLASHUP`,
  colour `(32,32,32,32)`, frame = rand&1, life 200, direction
  `-0.05 * forward`.
- **Wheel surface particles** `src/vehicles/Automobile.cpp:4489-4531` -
  gravel/mud -> `WHEEL_DIRT`; sand/beach -> `PARTICLE_SAND` (skipped 1/4
  frames, suppressed by wet roads) `:4507-4519`; wet roads -> `WATERSPRAY`
  `:4520-4530`. Same in `Bike.cpp:2280-2300`.
- **Car water-wheel splash** `Automobile.cpp:3824-3850` - `PARTICLE_PED_SPLASH`
  (carsplash texture) + `RUBBER_SMOKE` when a wheel touches `SURFACE_WATER`,
  size `min(speed*0.25..0.75, 0.6)`, splash sound every 16 frames `:3846-3847`.
- **Water cannon impact** `src/renderer/WaterCannon.cpp:213-256` - knocks
  peds and emits `STEAM_NY_SLOWMOTION` + `CAR_SPLASH` with rotations
  `0..10/0..90`, frame 1 `:246-248`.

`PARTICLE_CAR_DUST` is defined and textured (`Particle.cpp:515-519`) but has
no emitter in source; `PARTICLE_FLYERS` (`:554-556`, newspaper texture) and
`PARTICLE_TREE_LEAVES` (`:546-548`, leaf texture) are likewise unspawned in
this tree.

### 5.2 Leaves / litter - `CRubbish` (`src/renderer/Rubbish.cpp`)

This is the real wind-blown ambient effect, a non-particle Im3D system:

- 64 sheets (`Rubbish.h:5-12`; 32 with `SQUEEZE_PERFORMANCE`), 4 texture
  groups: `gameleaf01_64`, `gameleaf02_64`, `newspaper01_64`, `newspaper02_64`
  (`Rubbish.cpp:400-407`).
- Spawn `:241-267`: one sheet per update while a free slot exists, at
  `RUBBISH_MAX_DIST(23) + rand/256` metres around the camera `:247-254`, angle
  random or camera-relative `:249-252`, ground z raycast; hidden in
  `ATTRZONE_NORAIN` `:260-263`.
- Wind stir `:304-341`: frequency from wind - 1/32 chance when Wind < 0.1,
  1/8, 1/2, every frame when >= 0.7 (`freq` 31/7/1/0 with `&`) `:307-315`;
  animation duration `Wind*1500+1000` ms, travel `3*Wind` m, height 0.2
  `:320-323`.
- Vehicle stir `:159-215`: a car within 20 m kicks sheets behind it into a
  2 s animation, height `3*speed`, distance scaled `25*speed`.
- Render `:49-157`: Im3D quads, alpha <= 100, distance fade 20..23 m
  `:94-98`, textures per group `:63-65`, z-write off, alpha on, fog on
  `:59-61`.
- Despawn beyond 24 m, checked 4 sheets per frame `:343-353`.

### 5.3 "Sandstorm"

There is **no sandstorm** in this source (grep for `sandstorm`/`sand storm`
returns nothing). The desert / storm ambiance is composed of: wind-scalar
`CWeather::Wind`, wind-blown rubbish, wheel `PARTICLE_SAND`, hurricane
ground steam, and wind-modifier fields around objects
(`src/renderer/WindModifiers.cpp:13-52`, 16 slots within 100 m of the camera,
40 m height fade, 20..50 m radius fade). Weather types are only
sunny/cloudy/rainy/foggy/extra-sunny/hurricane (`Weather.h:1-12`).

---

## 6. Water splash / wake

### 6.1 Boat wake and propeller spray (`src/vehicles/Boat.cpp`)

- **Propeller jet** `:434-460`: every other frame for visible AI boats within
  `70*GenerationDistMultiplier` m of the camera `:445-446`;
  `BOAT_SPLASH` (texture `boatwake2`, `Particle.cpp:407-408,628-630`) size
  1.25 with rotation `0..5`, `0..90`, frame 1, **life 500 ms** `:452-454`;
  plus a `CAR_SPLASH` 0.5 with rotation `0..30`, `0..45`, frame 3, life 500
  `:456-458`. Players get no particles `:437-444`.
- **Bow/stern wake** `:547-681`: only when speed > 0.05, upright, not
  first-person, visible, and not cruising every other frame `:549-550`.
  Per model, splash position is a hull offset (side * 0.5..1.85, front *
  bbox.y, +0.5 z) and velocity is a mix of `-0.5..0.35 * moveSpeed`,
  `0.15..0.25*speed` up and lateral `0.15..0.5*speed*right`
  `:554-607,626-667`; size = speed (clamped 0.75) `:608`.
  Both sides emit `CAR_SPLASH` (carsplash texture) + `BOAT_SPLASH`
  (boatwake2), with `life = 300 + splashDir.z*1000` ms `:611-623,668-680`,
  culled beyond 70 m and when more than 3 m above water `:614-616`.
  Cruise autopilot multiplies velocity by 1.5 `:609-610,668-669`.
- **First-person boat spray on lens** `:684-715`: while underwater volume is
  rising and < 20 drops on screen, spawns `PARTICLE_WATERDROP` (screen px,
  size 0.1-0.15, frame rand&1), biased outward with camera speed
  `:700-710`.

### 6.2 Water surface sparks (`src/renderer/WaterLevel.cpp`)

The wavy water mesh emits `PARTICLE_WATER_SPARK` at grid vertices above a
wind/sun dependent height `fMinSparkZ = (wave2Amp*WindClipped + 0.05 + 0.4*
WindClipped + 0.2) * (1 - 0.02*SunGlare)` (`:1886-1887`, PS2 variant
`:1858-1859`), 1 in 4 grid cells `(i+j+rand)&3` `:1960`, position offset
`-0.05 * cameraForward` `:1971`, velocity zero, rotation speed 15, random
rotation -90..90 `:1973-1981` (same block at `:2392-2461`). Texture `spark`
(`Particle.cpp:504-506`).

### 6.3 Other water splash emitters

- Car falls into water: `CParticleObject::AddObject(POBJECT_SPLASHES_AROUND, ...)`
  `Automobile.cpp:3805-3814`.
- Particle objects `POBJECT_CAR_WATER_SPLASH` / `PED_WATER_SPLASH` /
  `POBJECT_SPLASHES_AROUND` (`ParticleObject.cpp:251-271`) - splash rings +
  `RUBBER_SMOKE`/`CAR_SPLASH` every other frame while the object is updated
  (`:656-860`).
- Water fountains / hydrants (`ParticleObject.cpp:220-249,890-1010`) -
  `PARTICLE_WATER_HYDRANT`, rendered through the `FXTYPE_SPLASH1` blur rect
  (`Particle.cpp:2083-2138`), with hydrant audio entities
  (`ParticleObject.cpp:26-65`).
- Boat weapon impact `src/weapons/Weapon.cpp:3121` - `BOAT_SPLASH` at the
  water level.

---

## 7. Environmental emitters (`CParticleObject`)

Placed emitters (2d-effect driven) with a state machine per object
(`ParticleObject.cpp:84-407`), updated when within **100 m (2D)** of the
camera (`:474-496`), otherwise round-robin one per frame (`:447-471`).
Types `ParticleObject.h:12-33`: pavement steam (fast/slow), wall steam,
dark smoke, fire hydrant, car water splash, ped water splash, splashes
around, small/big fire, dry ice, water fountain vertical/horizontal, fire
trail, smoke trail, fireball+smoke, rocket trail, explosion, Catalina gun
flashes. Per-type defaults (skip frames, creation chance, effect cycles) are
in `ParticleObject.cpp:172-360`; spawn bodies `:510-1010`.

---

## 8. How the reference attaches effects to camera / player

| Effect | Anchor | Attachment |
|--------|--------|-----------|
| 3D rain streaks | `Weather.cpp:609-622` | camera position + 6 m forward + 8 m up; player speed shifts x/y; suppressed when camera speed > 1.75 (`:581`) |
| 2D rain drops | `Weather.cpp:461-484` | pure screen space |
| Rain ground splashes | `Weather.cpp:486-510` | camera position, radius `max(10*Rain,40)/2` m |
| Screen waterdrops (a) | `Particle.cpp:1295-1374` | generated from any rain/splash particle within 10 m of camera; count scales with camera speed |
| Screen droplets (b) | `screendroplets.cpp:400-427,487-534` | camera matrix translation drives drop sliding; rain amount from camera pitch |
| Hurricane splashes / post-rain steam | `Weather.cpp:371-394,398-425` | `TheCamera.pTargetEntity` position if set, else camera position; 20 per frame within -10..30 m |
| Heat haze / beastie | `Weather.cpp:324-352` | screen space / 60..90 m around camera |
| Rubbish sheets | `Rubbish.cpp:247-255,343-353` | spawn ring at 23-24 m around camera, despawn > 24 m |
| Water sparks | `WaterLevel.cpp:1971` | water cells near camera, offset 0.05 m along camera forward |
| Boat wake | `Boat.cpp:549-681` | boat-local hull offsets; camera-distance cull 70 m |
| Heli dust | `Vehicle.cpp:2136-2213` | heli ring; surface test per point |
| Wheel splash/dust | `Automobile.cpp:3824-3850,4489-4531` | wheel collision points |
| Particle objects | `ParticleObject.cpp:474-496` | 100 m camera radius |
| Global particle admission | `Particle.cpp:900-901` | `m_fCreateRange` (cfg) compared to squared camera distance |
| Wind | `Particle.cpp:1284-1293` | `vecWind = rand(0.75..1.25) * -Wind * 0.002 * windFactor * dt` added to velocity |

---

## 9. Our side

### 9.1 `skygfx_plus/src/render/neoWaterdrops.cpp`

A screen-space rain-lens droplet overlay in the same lineage as
`screendroplets.cpp`, implemented directly on D3D9:

- 2000 drops / 700 moving (`skygfx_plus/src/render/neo.h:143-144`), mask
  texture `dropmask` (`src/render/neo.cpp:29`), front buffer as sampled
  texture (`neoWaterdrops.cpp:690-691`).
- Process `:356-370`: movement -> spray -> moving drops -> fade.
- Camera motion `:372-408`: delta of camera modelling matrix position
  `:376-378`, projected onto right/up/at and x10 `:387-390`; disabled in
  top-down and in first-person car look modes `:393-402`; pitch-derived
  `ms_rainStrength` `:404-407`.
- Rain fill `:493-531`: `(clamp(180-pitch,40..)-40)/150 * Rain * 0.5`
  amount, 20 drops per unit `:469-491`; blood variant gated by
  `neoBloodDrops` `:476-477`; splash-duration burst `:510-530`.
- Trigger hooks `:183-314`: `CMotionBlurStreaksRender` for Process/Render
  `:186-194`; audio events `water_hydrant/water_fountain/water_fnt_tme`
  `:196-208`; `FxManager::CreateFxSystem` for `water_splash_big`,
  `water_splash`, `water_splsh_sml` `:210-227`; `Fx_c::AddParticle` for
  `prt_watersplash` (30 m), `prt_boatsplash` (40 m), `prt_wake` (10 m),
  `prt_splash` (15 m), `prt_blood` (5 m) - distance to last camera pos
  decides fill amount `:231-290`; chainsaw and harvester triggers
  `:291-313`.
- `RegisterSplash` `:316-324` sets a splash burst when a point is within a
  given distance of the last camera position.
- Render `:669-773`: skips first person on foot / cutscene / no drops
  `:672-674`, clears underwater `:676-680`, batches drop quads into a
  dynamic VB `:682-688`, samples `CPostEffects::pRasterFrontBuffer`
  `:690-691`, two texture stages (mask + screen) `:718-735`, FVF
  `XYZRHW|DIFFUSE|TEX2` `:90,737-740`, alpha blend `:734-735`, then a
  three-layer blend restore (`Rw` cache / driver pending / raw device)
  `:755-766` and state teardown `:768-772`.
- Fog/ztest/zwrite off during the pass `:713-716`.

### 9.2 `skygfx_plus/src/render/particles_gpu.{h,cpp}`

GPU-resident wake-foam sprite path, phase 1 (inert):

- Gate: `gpuParticlesEnable` (default 0, `skygfx.h:876`,
  `main.cpp:4495-4496`), re-read every entry point, plus init + caps
  (`particles_gpu.cpp:84-91`).
- POD ring pool, max 1024, default 512, min 64
  (`particles_gpu.h:37-39`), instance `{pos, vel, age, life, size, seed,
  spawnMs, alive}` `:47-57`; no heap, oldest slot overwritten
  (`particles_gpu.cpp:95-107`).
- Caps probe requires VS/PS 3.0 `:133-155`; capacity from
  `MaxPrimitiveCount/2` `:113-125`.
- Wake spawn `:217-297`: samples the game Im3D TempBuffer
  (`TempBufferVerticesStored`, `TempVertexBuffer` `:35-36`), at most 3
  spawns per game tick shared across wake segments `:232-239`, random start
  vertex `:262`, rejects insane coords `:73-82,265-268`, jitter +-0.3 m xy and
  0.05..0.15 z `:280-282`, drift `0.15 + 0.02*wind` along `CWeather__WindDir`
  with +-0.2 random `:241-257,283-286`, vz `0.1..0.3`, life 1..2.5 s,
  size `(0.2..0.55)*(0.5+0.5*vertexAlpha)` `:287-290`.
- Flush `:299-351`: once per game tick `:308-312`, clamped dt
  (<= 100 ms) `:314-321`, age/expire, velocity damping `1-0.5*dt`
  `:323-345`, `poolCount` recount `:347`.
- No draw yet: `WakeParticlePS` and the wake flush hook are
  BACKPORT-TODOs (`particles_gpu.cpp:349-350`, `.h:9-20,106`).

---

## 10. Comparison summary

- The reference rain-lens layer and our `neoWaterdrops` are the same design
  (camera-motion slide + rain fill + splash bursts + trace drops, 2000/700
  caps). Ours replaces ReVC's Im2D UV2 + `screenDroplet_PS` with a raw D3D9
  vertex buffer and fixed-function two-stage modulate; ours has no
  non-fading 10 s splash drops, uses a texture mask instead of a procedural
  64x64 circle, and computes splash triggers from audio/FX hooks rather than
  particle objects.
- Our `neoWaterdrops` has a divide-by-zero hazard at `:267-269`
  (`1.0f/(len/2.0f)` when a splash source sits exactly at the last camera
  position); the ReVC splash amount instead uses a clamped linear falloff
  `1 - (dist-5)/15` (`screendroplets.cpp:459-464`).
- ReVC's 3D rain streaks, 2D rain, ground splash particles and wind-blown
  rubbish have no counterpart in our tree; the vanilla game still draws its
  own rain, but the mod does not touch or extend it.
- Wake foam: the reference emits CPU boat wake particles (`boatwake2`,
  `carsplash_*`, additive, 300-500 ms + z-scaled life, 70 m cull). Our
  `particles_gpu` is a GPU-pooled successor that samples the wake Im3D verts,
  but it is not wired to a wake flush and draws nothing yet.
- No sandstorm exists in the reference either; the closest ambient storm
  components are wind-scalar-driven rubbish + hurricane ground steam, both
  absent from our tree.

---

## Matrix (5 rows)

Format: `id | feature | ReVC | SA | ours | verdict | effort`

| id | feature | ReVC | SA | ours | verdict | effort |
|----|---------|------|----|------|---------|--------|
| WX-01 | Camera rain-lens droplets (slide with camera, rain fill, splash bursts, trace drops) | yes - `screendroplets.cpp` 2000/700, PS distortion, splash from particle objects | yes - identical `screendroplets.cpp` (shared re3 source) | `neoWaterdrops.cpp` - 2000/700, fixed-function mask+frontbuffer, splash from audio/FX hooks | parity (implementation differs; minor div-by-zero at `:472`) | S |
| WX-02 | Volumetric rain: 3D streaks + 2D drops + ground splash particles | yes - 35 streaks additive `Weather.cpp:574-647`, `5*Rain` screen drops + 15..17 splashes/frame `:461-510` | yes - identical | none in this tree (vanilla game rain untouched) | missing in mod / vanilla fallback | M |
| WX-03 | Boat wake & water splash particle family | yes - `BOAT_SPLASH`(boatwake2)+`CAR_SPLASH`, 300-500 ms+ life, 70 m cull (`Boat.cpp:547-681`) | yes - identical | `particles_gpu` phase 1: wake-vert pool/spawn/age only, no hook, no draw | partial - scaffolding only | M |
| WX-04 | Wind-blown leaves/litter (Rubbish) + leaf/flyer particles | yes - 64 sheets, wind-frequency stir, car kick, 23 m ring (`Rubbish.cpp`) | yes - identical | none (`treeWind` is foliage motion, not litter) | missing | M |
| WX-05 | Dust/sand/storm emitters (heli dust, ped dust, wheel sand/dirt, waterspray, "sandstorm") | no sandstorm; emitters as listed (`Vehicle.cpp:2110-2213`, `Ped.cpp:3112-3136`, `Automobile.cpp:4489-4531`) | yes - identical | none | missing (sandstorm n/a by design) | S-M |
