# RC5 - ReVC particle textures: inventory and overhaul art needs

Lane: RC5 (read-only asset analysis). Date: 2026-12-20.
Project: `C:\Dev\shaisse_hub\skygfx_plus`. Only file written: this report.

Inputs read:

- ReVC source: `E:\dev(dave)\releases\GTASource\GTA SA RE\re3-miami\`
  (`src/renderer/Particle.cpp`, `Particle.h`, `ParticleMgr.cpp`, `ParticleType.h`,
  `gamefiles/models/particle.txd`, 2,668,072 B).
- SA install: `E:\games\gtasa_skygfx_plus\models\` - `particle.txd` (650,536 B,
  34 textures), `effectsPC.txd` (407,080 B, 36 textures), `effects.fxp`, `texdb.txt`.
- `docs/reports/oe-assets.md` (OE9) for the SA-side asset doctrine and tier budgets.

Parsed read-only with an inline Python TXD chunk walker; nothing extracted or modified.

> **Path note (conflict flagged):** the brief named `re3-master` as the ReVC tree, but
> ReVC is *Vice City*, and the VC tree is `re3-miami`. Both `re3-master` and
> `re3-miami` ship a byte-identical `particle.txd` (2,668,072 B) and the same
> `Particle.cpp` texture code, so the inventory below is valid for either. I read
> `re3-miami` because it is the Vice City implementation.

**Summary**

- ReVC's whole effect sprite set is **one dictionary**: `particle.txd`, 116 textures,
  2.67 MB. The renderer references **77 distinct texture names**, and **all 77 are
  present** in it (`Particle.cpp:317-491`).
- Every referenced sprite is **A8R8G8B8, 32 bpp, single mip, D3D8 platform**
  (RW texture version `0x8`, `rasterFormat 0x500`). Sizes are tiny: 41x 32^2,
  29x 64^2, 6x 16^2, 1x 128^2.
- SA is the opposite: its effect art is **split** across `particle.txd` (generic
  shadows/clouds/coronas/water) and `effectsPC.txd` (the few fire/smoke sprites), and
  only **17 of the 77 VC names exist by exact name** in SA. SA has *no* `flame1`,
  `flame5`, `explo01-06` or `gunflash1-4` at all (`oe-assets.md` §1.3).
- The ReVC set is therefore the richer **fire/explosion** source (VC-style names and
  shapes SA never shipped), but it is low-res, single-mip and mip-aliased. An overhaul
  keeps the slot names and re-authors HD, mipped, alpha-correct art (cross-ref
  `oe-assets.md` §2-§3 tiers).
- The project itself ships **no** particle/fire/smoke art or shader: `particles_gpu.{h,cpp}`
  is a Phase-1 pool only (no draw), and `resources/textures.txd` holds 4 vehicle env maps.

---

## 1. ReVC source references (anchors)

| What | Anchor | Detail |
|---|---|---|
| TXD slot lookup | `src/renderer/Particle.cpp:317` | `CTxdStore::FindTxdSlot("particle")`, then `Push/SetCurrentTxd` around load |
| Filename arrays | `src/renderer/Particle.cpp:57-152` | `SmokeFiles[]`, `RubberFiles[]`, `RainSplashFiles[]`, `WatersprayFiles[]`, `ExplosionMediumFiles[]`, `GunFlashFiles[]`, `RainSplashupFiles[]`, `BirdfrontFiles[]`, `BoatFiles[]`, `CardebrisFiles[]`, `CarsplashFiles[]` |
| Texture loads | `src/renderer/Particle.cpp:334-489` | `RwTextureRead(name, nil)` per sprite; `RwTextureGetRaster` cached alongside |
| Raster -> particle-type map | `src/renderer/Particle.cpp:521-669` | `entry->m_ppRaster = &gpXRaster` switch over `PARTICLE_*` |
| Per-type config | `src/renderer/ParticleMgr.cpp:24-255` | `PARTICLE.CFG` parsed into `tParticleSystemData` (radius, expansion, colour fade, animation frames, stretch, flags...) |
| Type enum | `src/renderer/ParticleType.h` | `tParticleType` (`PARTICLE_FIRST`..`PARTICLE_LAST`) |

Texture names are resolved by `RwTextureRead` against the `particle` TXD slot, so the
TXD is the single art dependency for every 2D particle in ReVC.

---

## 2. ReVC `particle.txd` asset table (77 referenced sprites)

All rows: **A8R8G8B8 (8888), 32 bpp, 1 mip level**. `VC TXD` = present in
`re3-miami/gamefiles/models/particle.txd`; `SA?` = how many family members exist by
exact name across SA `particle.txd` + `effectsPC.txd`.

| Texture(s) | Used by effects (Particle.cpp switch) | Format | Size | SA? | VC TXD |
|---|---|---|---|---|---|
| `smoke1..smoke5` | SMOKE, SMOKE_SLOWMOTION, STEAM, EXTINGUISH_STEAM, WHEEL_WATER, WATER, WATER_CANNON, HELI_DUST, PAINT_SMOKE, DRY_ICE, GARAGEPAINT_SPRAY, BULLETHIT_SMOKE | 8888 32bpp | 32x32 | 2/5 (`smoke4`,`smoke5`) | yes |
| `smokeII_3` | WHEEL_DIRT, SAND, STEAM2, STEAM_NY(_SLOWMOTION), GROUND_STEAM, ENGINE_STEAM, PEDFOOT_DUST, CAR_DUST, EXHAUST_FUMES | 8888 32bpp | 32x32 | 1/1 | yes |
| `rubber1..rubber5` | RUBBER_SMOKE, GUNSMOKE2, BOAT_THRUSTJET | 8888 32bpp | 32x32 | 0/5 | yes |
| `splash1..splash5` | RAIN_SPLASH, RAIN_SPLASH_BIGGROW | 8888 32bpp | 32x32 | 0/5 | yes |
| `waterspray1..3` | WATERSPRAY | 8888 32bpp | 64x64 | 0/3 | yes |
| `explo01..explo06` | EXPLOSION_MEDIUM, EXPLOSION_LARGE, EXPLOSION_MFAST, EXPLOSION_LFAST | 8888 32bpp | 32x32 | 0/6 | yes |
| `gunflash1..4` | GUNFLASH, GUNFLASH_NOANIM | 8888 32bpp | 32x32 | 0/4 | yes |
| `splash_up1..2` | RAIN_SPLASHUP | 8888 32bpp | 32x32 | 2/2 | yes |
| `birdf_01..04` | BIRD_FRONT | 8888 32bpp | 16x16 | 0/4 | yes |
| `boats_01..08` | SHIP_SIDE | 8888 32bpp | 64x64 | 0/8 | yes |
| `cardebris_01..04` | CAR_DEBRIS, HELI_DEBRIS, BIRD_DEBRIS | 8888 32bpp | 32x32 | 4/4 | yes |
| `carsplash_01..04` | SPLASH, PED_SPLASH, CAR_SPLASH, WATER_HYDRANT | 8888 32bpp | 64x64 | 1/4 (`carsplash_02`) | yes |
| `raindrop4` | SHARD, RAINDROP, RAINDROP_2D | 8888 32bpp | 64x64 | 0 | yes |
| `boatwake2` | BOAT_SPLASH | 8888 32bpp | 64x64 | 0 (SA has `boatwake1`) | yes |
| `flame1` | FLAME, CARFLAME | 8888 32bpp | 64x64 | 0 | yes |
| `flame5` | FIREBALL | 8888 32bpp | 64x64 | 0 | yes |
| `rainsmall` | SPARK, SPARK_SMALL, RAINDROP_SMALL, HELI_ATTACK | 8888 32bpp | 64x64 | 0 | yes |
| `blood` | BLOOD | 8888 32bpp | 16x16 | 0 | yes |
| `gameleaf01_64` | DEBRIS, TREE_LEAVES | 8888 32bpp | 128x128 | 1/1 | yes |
| `letter` | DEBRIS, TREE_LEAVES | 8888 32bpp | 32x32 | 0 | yes |
| `cloud3` | (loaded as `gpCloudRaster1`; not assigned in switch) | 8888 32bpp | 64x64 | 0 (SA has `cloud1`) | yes |
| `cloudmasked` | ENGINE_SMOKE, ENGINE_SMOKE2, CARFLAME_SMOKE, FIREBALL_SMOKE, ROCKET_SMOKE, TEST | 8888 32bpp | 64x64 | 1/1 | yes |
| `bloodsplat2` | BLOOD_SMALL, BLOOD_SPURT | 8888 32bpp | 64x64 | 0 | yes |
| `gunge` | DEBRIS2 | 8888 32bpp | 64x64 | 0 | yes |
| `collisionsmoke` | CARCOLLISION_DUST, BURNINGRUBBER_SMOKE | 8888 32bpp | 64x64 | 1/1 | yes |
| `bullethitsmoke` | (loaded as `gpBulletHitRaster`; BULLETHIT_SMOKE routes to `gpSmokeRaster`) | 8888 32bpp | 64x64 | 1/1 | yes |
| `gunshell` | GUNSHELL_FIRST, GUNSHELL, GUNSHELL_BUMP1/2 | 8888 32bpp | 32x32 | 1/1 | yes |
| `pointlight` | glow / point light sprite | 8888 32bpp | 32x32 | 1/1 | yes |
| `spark` | WATER_SPARK | 8888 32bpp | 64x64 | 0 (SA has `waterspark_16`) | yes |
| `newspaper02_64` | FLYERS | 8888 32bpp | 64x64 | 0 | yes |
| `gunsmoke3` | CIGARETTE_SMOKE | 8888 32bpp | 32x32 | 0 | yes |
| `dot` | (generic dot sprite) | 8888 32bpp | 64x64 | 0 | yes |
| `heathaze` | TEARGAS | 8888 32bpp | 32x32 | 0 | yes |
| `beastie` | BEASTIE | 8888 32bpp | 16x16 | 1/1 | yes |
| `raindrip64`, `raindripb64`, `raindrip64_d`, `raindripb64_d` | rain drips (dark = `_d` variants) | 8888 32bpp | 32x32 | 0/4 | yes |

Totals: 77 referenced names, all 116/116 dictionary textures loadable, 17 present by
exact name in SA.

### Notes on the ReVC code

- `flame5` is loaded but its raster is deliberately overwritten with `flame1`'s raster
  (`Particle.cpp:411-421`, `#if 0` / "copy-paste bug?" comment), so FIREBALL and FLAME
  currently share `flame1` art.
- `GUNSMOKE`, `WATERDROP`, `BLOODDROP`, `HEATHAZE`, `HEATHAZE_IN_DIST` are assigned
  `m_ppRaster = nil` - they are drawn without a texture (points/other path).

---

## 3. ReVC vs SA

| Aspect | ReVC (`particle.txd`) | SA (`particle.txd` + `effectsPC.txd`) |
|---|---|---|
| Dictionaries | one | split (34 + 36 textures) |
| Effect sprites referenced | 77 | 17 by exact name |
| Fire sprites | `flame1`, `flame5` (64^2) | `fireball6` only (32^2, per `oe-assets.md` §1.3) |
| Explosion sprites | `explo01..06` | none of that name |
| Gun flash | `gunflash1..4` | none |
| Muzzle/impact smoke | `bullethitsmoke`, `collisionsmoke`, `gunsmoke3` | `bullethitsmoke`, `bullethitsmoke1`, `collisionsmoke` |
| Spark | `spark` (64^2) | `waterspark_16` |
| Boat wake | `boatwake2` | `boatwake1` |
| Format | A8R8G8B8, 1 mip, D3D8 | A8R8G8B8 / X8R8G8B8, 1 mip, D3D9 (`oe-assets.md` §1.1) |

The practical takeaway: SA's vanilla effect art is *thin on fire and explosions*, while
ReVC already has a full set of named flame/explosion/gunflash slots - at low resolution.

---

## 4. New art needed for a combined fire/smoke/particle overhaul

Cross-ref `docs/reports/oe-assets.md` §2 (what the look needs) and §3 (minimal set per
tier). The ReVC set changes the *starting point* but not the *target*:

1. **Keep the ReVC slot names as material keys.** They are a ready-made mapping for
   particle type -> material (`flame1`, `flame5`, `smoke1..5`, `smokeII_3`,
   `explo01..06`, `gunflash1..4`, `collisionsmoke`, `bullethitsmoke`, `spark`). This
   gives an overhaul a stable name contract that both VC- and SA-derived data can feed.
2. **Re-author HD, mipped, alpha-correct sprites.** Every current sprite is 16-128 px,
   single mip, straight 8888. `oe-assets.md` §1.5: minified single-mip art aliases.
   Author with mips and DXT5 (8-bit alpha) to hit the memory rows.
3. **Fire flipbook + blackbody ramp.** VC's `flame1`/`flame5` are 64^2 stills. The
   OpenEmber-style look needs a flipbook atlas and a temperature->RGB ramp
   (`oe-assets.md` §2 rows "Flipbook atlas", "Blackbody ramp"; §3 A1/A2). This is the
   single biggest new-art item.
4. **Smoke set.** `smoke1..5`, `smokeII_3`, `cloudmasked`, `collisionsmoke` cover the
   smoke body; re-author at 128-256 with erosion-friendly alpha, keep the existing
   packed noise tile (`s2`) for breakup - no new noise asset (`oe-assets.md` §2
   "Erosion/detail noise" = Yes).
5. **Explosion set.** `explo01..06` are six 32^2 frames; an HD flipbook page set is
   needed if explosions get the same treatment as fire (§3 T2 B1).
6. **Ember / glow / spark.** `pointlight`, `spark`, `dot`, `rainsmall`, `gunflash1..4`
   can stay as small additive sprites at T1; optional 64^2 radial bake later
   (`oe-assets.md` §3 A4).
7. **3D noise volume** only if we go to raymarched fire/smoke (`oe-assets.md` §3 C1,
   32^3 = 128 KB or 64^3 = 1 MB) - new 3D baker, not expressible as an `RwRaster`.

Not needed (already covered): depth for soft particles (`g_ssaoDepthTex`), dither/jitter
(existing utility tile A channel), erosion noise (existing tile).

Art budget, following `oe-assets.md` §3: **T1 ~0.3-1.1 MB** (512^2 flame atlas +
ramp) is the first target; **T2 ~2.1 MB** for the layered set; **T3 0.14-1.1 MB** if a
3D volume is added. The ReVC sprites themselves are negligible (2.67 MB whole TXD) and
remain Rockstar's - borrow at runtime, never redistribute.

---

## 5. Matrix

| id | feature | ReVC | SA | ours | verdict | effort |
|---|---|---|---|---|---|---|
| RC5-1 | Fire / flame sprite | `flame1`, `flame5` 64^2 8888 1-mip (FIREBALL wrongly reuses `flame1`) | `fireball6` 32^2 only | none (no fire shader/art; `particles_gpu` pool only) | ReVC is the better slot set; both need HD flipbook + ramp | M (art) / L with shader |
| RC5-2 | Smoke / steam / dust | `smoke1..5`, `smokeII_3`, `cloudmasked`, `collisionsmoke` | `smoke`,`smoke4`,`smoke5`,`smokeII_3`,`collisionsmoke` | none | Name-compatible; re-author 128-256 mipped, reuse noise tile | S-M |
| RC5-3 | Explosion | `explo01..06` (6x 32^2) | none of that name | none | ReVC-only art; needs HD page set for parity | M |
| RC5-4 | Gun flash / impact / spark | `gunflash1..4`, `bullethitsmoke`, `spark` | `bullethitsmoke(1)`, `waterspark_16` | none | Small additive set; keep at T1, optional bake | S |
| RC5-5 | Water splash / wake / debris | `splash1..5`, `waterspray1..3`, `carsplash_01..04`, `boats_01..08`, `boatwake2`, `cardebris_01..04` | `carsplash_02`, `cardebris_01..04`, `boatwake1` | none | Many VC slots absent in SA; port names + re-author | S-M |
