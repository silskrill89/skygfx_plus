# copcarla vs taxi - material / texture comparison

Read-only parse of the shipped assets. No game files modified.

- IMG: `E:\games\gtasa_skygfx_plus\models\gta3.img` (VER2 directory)
- TXDs: `copcarla.txd`, `taxi.txd` (from the IMG) and `models/generic/vehicle.txd` (loose)
- Data: `data/carcols.dat`, `data/vehicles.ide`
- Code: `src/rw/defaultFuncs.cpp`, `src/extras/veh_shaders.cpp`,
  `src/render/vehicle_glass.cpp`, `docs/reports/material-classification-unified.md`

## Bottom line

They are not "the same car with a different livery" in this install. `copcarla.dff`
and `taxi.dff` are two independent high-poly replacements that only share the SA
frame skeleton and the shared `vehicle.txd` texture library:

| | copcarla.dff | taxi.dff |
|---|---|---|
| geometries / atomics / frames | 22 / 22 / 46 | 22 / 22 / 46 |
| materials | **127** | **107** |
| chassis verts | 1350 | 1256 |
| materials with env-map plugin (`ReflectionMaterial`) | **127 (all)** | 99 |
| materials with `SpecularMaterial` | 60 | 52 |
| materials with `NodeName` env texture | 51 | 50 |
| materials with alpha != 255 | 16 | 15 |
| materials with paint marker P1 (RGB `0x00FF3C`) | 19 | **27** |
| materials with paint marker P2 (RGB `0xAF00FF`) | **27** | **0** |
| `vehiclepoldecals128` (police livery) materials | **16** | **0** |

`carcols.dat`: `copcarla, 0,1` (black/white), `taxi, 6,1` (yellow/white).
`vehicles.ide`: 596 `copcarla` = POLICE_LA, 420 `taxi` = TAXI.

## Per-mesh comparison

Geometry flags are **identical per mesh** in both files, so they are not a cause:

- `0x00F3` = TRISTRIP|POSITIONS|TEXTURED|PRELIT|NORMALS|LIGHT (all body meshes)
- `0x0037` = TRISTRIP|POSITIONS|TEXTURED2|TEXTURED|PRELIT (wheel, exhaust, windscreen_dam)

Material legend (colour marker is the RwRGBA `r,g,b,a` packed the way the game
reads it, `r | g<<8 | b<<16`, see `defaultFuncs.cpp:512`):

- `P1` = `0x00FF3C` (bytes `3C FF 00 FF`) - car paint marker, colour 1
- `P2` = `0xAF00FF` (bytes `FF 00 AF FF`) - car paint marker, colour 2
- `Lt` = light markers `0x00AFFF`, `0x00FFB9`, `0xC8FF00`, `0x003CFF`
- `W` = white `0xFFFFFFFF`; `A128`/`A102`/`A242` = white with alpha 128/102/242
- `[E]` = `ReflectionMaterial` (env map), `[S]` = `SpecularMaterial`,
  `[N]` = `NodeName` block carrying an extra env-map texture name
  (`xvehicleenv128` for body, `vehicleenvmap128` for lights)

| mesh | flags | verts cop/taxi | copcarla.dff materials | taxi.dff materials |
|---|---|---|---|---|
| chassis | 0x00F3 | 1350/1256 | W:generic[ENS], P1:grunge[ENS], P2:grunge[ENS], W:cop-interior[E], W:carpback[E], W:carplate[E], P2:generic[E], P1:generic[E], W:generic[E], A128:generic[ENS], W:lights[ENS], A102:generic[ENS], Lt:lights[ES], Lt:lights[ES], Lt:lights[ES], Lt:lights[ES], W:dash32[E], W:cop-interior[ENS], W:steering[E], W:generic[E], W:generic[ES], A128:generic[ENS] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], W:carpback[E], W:carplate[E], P1:generic[E], W:generic[ENS], W:lights[ES], A102:generic[ENS], Lt:lights[ES], Lt:lights[ES], Lt:lights[ES], Lt:lights[ES], W:dash32[E], W:steering[E], W:taxi-sign[ENS], W:generic[E], W:generic[E], A128:generic[ENS] |
| chassis_vlo | 0x00F3 | 70/60 | P1:grunge[ENS], P2:grunge[ENS], W:lights[ENS], W:cop-interior[ENS], W:generic[E] | P1:grunge[ENS], W:lights[ES], W:generic[E] |
| wheel | 0x0037 | 134/134 | W:generic[E], W:tyres[E], W:cop-wheel[E] | W:dash32[E], W:tyres[E], W:taxi-wheel[EN] |
| exhaust_ok | 0x0037 | 16/16 | W:generic[E] | W:generic[E] |
| windscreen_ok | 0x00F3 | 12/12 | A128:generic[ENS] | A128:generic[ENS] |
| windscreen_dam | 0x0037 | 12/12 | W:shatter[E] | W:shatter[EN] |
| door_lf_ok | 0x00F3 | 149/137 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], P2:generic[E], W:generic[E], W:lights[ENS], P1:poldecals[EN], P2:poldecals[E], W:generic[ES], A128:generic[ENS] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], P1:generic[E], W:generic[ENS], W:lights[ES], W:generic[E], A128:generic[ENS] |
| door_lf_dam | 0x00F3 | 103/91 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], W:shatter[E], P2:generic[E], W:generic[E], P1:poldecals[EN], P2:poldecals[E], A242:scratch[E], W:generic[ES] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], W:shatter[EN], P1:generic[E], W:generic[ENS], W:generic[E], A242:scratch |
| door_rf_ok | 0x00F3 | 149/137 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], P2:generic[E], W:generic[E], W:lights[ENS], P1:poldecals[EN], P2:poldecals[E], W:generic[ES], A128:generic[ENS] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], P1:generic[E], W:generic[ENS], W:lights[ES], W:generic[E], A128:generic[ENS] |
| door_rf_dam | 0x00F3 | 103/91 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], W:shatter[E], P2:generic[E], W:generic[E], P1:poldecals[EN], P2:poldecals[E], A242:scratch[E], W:generic[ES] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], W:shatter[EN], P1:generic[E], W:generic[ENS], W:generic[E], A242:scratch |
| door_lr_ok | 0x00F3 | 89/83 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], P2:generic[E], W:generic[E], P1:poldecals[EN], W:generic[ES], A128:generic[ENS] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], P1:generic[E], W:generic[ENS], W:generic[E], A128:generic[ENS] |
| door_lr_dam | 0x00F3 | 71/65 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], W:shatter[E], P2:generic[E], W:generic[E], P1:poldecals[EN], A242:scratch[E], W:generic[ES] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], W:shatter[EN], P1:generic[E], W:generic[ENS], W:generic[E], A242:scratch |
| door_rr_ok | 0x00F3 | 89/83 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], P2:generic[E], W:generic[E], P1:poldecals[EN], W:generic[ES], A128:generic[ENS] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], P1:generic[E], W:generic[ENS], W:generic[E], A128:generic[ENS] |
| door_rr_dam | 0x00F3 | 71/65 | W:generic[ENS], P2:grunge[ENS], W:cop-interior[E], W:shatter[E], P2:generic[E], W:generic[E], P1:poldecals[EN], A242:scratch[E], W:generic[ES] | W:generic[ENS], P1:grunge[ENS], W:taxi-interior[E], W:shatter[EN], P1:generic[E], W:generic[ENS], W:generic[E], A242:scratch |
| bonnet_ok | 0x00F3 | 70/62 | P1:grunge[ENS], P2:poldecals[E] | P1:grunge[ENS] |
| bonnet_dam | 0x00F3 | 49/45 | P1:grunge[ENS], P2:poldecals[E], A242:scratch[E] | P1:grunge[ENS], A242:scratch |
| boot_ok | 0x00F3 | 46/40 | P1:grunge[ENS], P2:poldecals[E] | P1:grunge[ENS] |
| boot_dam | 0x00F3 | 28/26 | P1:grunge[ENS], P2:poldecals[E], A242:scratch[E] | P1:grunge[ENS], A242:scratch |
| bump_front_ok | 0x00F3 | 160/160 | P1:grunge[ENS], W:generic[ES] | P1:grunge[ENS], W:generic[E] |
| bump_front_dam | 0x00F3 | 111/111 | P1:grunge[ENS], A242:scratch[E], W:generic[ES] | P1:grunge[ENS], W:generic[E], A242:scratch |
| bump_rear_ok | 0x00F3 | 150/164 | P1:grunge[ENS], W:generic[ES] | P1:grunge[ENS], W:dash32[E], W:generic[E] |
| bump_rear_dam | 0x00F3 | 111/111 | P1:grunge[ENS], A242:scratch[E], W:generic[ES] | P1:grunge[ENS], W:generic[E], A242:scratch |

Every material in both files has exactly one texture and an empty mask name.

## Texture inventory

### Per-vehicle TXDs (both are tiny DXT1 stubs, 1 mip level, no alpha)

`copcarla.txd` - 12,288 B, 2 textures:

| texture | format | size | levels | mask name | alpha |
|---|---|---|---|---|---|
| copcarla92wheel64 | DXT1 | 64x64 | 1 | - | none (all opaque) |
| copcarla92interior128 | DXT1 | 128x128 | 1 | - | none |

`taxi.txd` - 11,676 B, 3 textures:

| texture | format | size | levels | mask name | alpha |
|---|---|---|---|---|---|
| taxi92wheel64 | DXT1 | 64x64 | 1 | - | none |
| taxi92sign64 | DXT1 | 64x32 | 1 | - | none |
| taxi92interior128 | DXT1 | 128x128 | 1 | - | none |

Both TXDs are D3D9 natives (platform id 9, filter `0x1101`), dictionary device id 2.

### Shared `vehicle.txd` (6,847,004 B, 19 textures) - the ones these cars use

| texture | format | size | alpha measured |
|---|---|---|---|
| xvehicleenv128 | X8R8G8B8 | 128x128 | opaque |
| vehicleenvmap128 | X8R8G8B8 | 128x128 | opaque |
| vehiclespecdot64 | X8R8G8B8 | 256x256 | opaque |
| vehiclegrunge256 | X8R8G8B8 | 256x256 | opaque |
| vehiclegeneric256 | X8R8G8B8 | 512x512 | opaque |
| vehiclelights128 | DXT1 | **2048x2048** | no 1-bit alpha used |
| vehicletyres128 | X8R8G8B8 | 64x128 | opaque |
| vehicleshatter128 | DXT3 | 128x128 | 98% non-opaque (glass shards) |
| vehiclescratch64 | A8R8G8B8 (mask `vehiclescratch64a`) | 256x64 | 92% non-opaque |
| vehiclepoldecals128 | A8R8G8B8 (mask `vehiclepoldecals128a`) | 128x128 | 46% non-opaque |
| vehicledash32 | A8R8G8B8 (mask `vehicledash32a`) | 32x32 | 40% non-opaque |
| vehiclesteering128 | A8R8G8B8 (mask `vehiclesteering128a`) | 128x128 | 51% non-opaque |
| carplate / carpback | X8R8G8B8 | 4x4 | opaque |

Not referenced by these two DFFs: `vehiclelightson128` (2048x2048 DXT1),
`platecharset`, `plateback1/2/3`.

Note: the `*a` mask textures named in the TXD headers are **not present** in
`vehicle.txd` - only the main texture is - so alpha comes from each texture's own
alpha channel.

## Exact differences

1. **Paint markers.** The cruiser uses the second car colour on 27 materials
   (`P2` 0xAF00FF); the taxi has **zero** `P2` materials. The taxi carries 27
   `P1` materials, the cruiser 19. With carcols (0,1) vs (6,1) the cruiser is
   painted two-tone (black/white) and the taxi one-tone (yellow) from the same
   system. `P1` and `P2` also appear on the four light-lens materials
   (`Lt`), which is how SA colours head/tail/indicator/reverse lenses.
2. **Police livery overlays.** 16 materials on the cruiser use
   `vehiclepoldecals128` (bonnet, boot and all four doors, ok + damaged),
   split 8 with `P1` (black) and 8 with `P2` (white) tint. The taxi has none.
   This is the only body texture on either car with real alpha.
3. **Vehicle-specific textures.** Cruiser: `copcarla92interior128` on 11
   materials, `copcarla92wheel64` on the rim. Taxi: `taxi92interior128` on 9,
   `taxi92sign64` on the roof sign, `taxi92wheel64` on the rim. The taxi's wheel
   hub uses `vehicledash32` (an alpha interior texture) where the cruiser's uses
   `vehiclegeneric256`; the cruiser's `bump_rear_ok` uses `vehicledash32` where
   the taxi's uses `vehiclegeneric256` - texture mix-ups in both mods.
4. **Env/spec coverage.** Every cruiser material (127/127) has the env-map
   plugin; the taxi has 8 without. 60 vs 52 have a specular plugin.
5. **Alpha materials.** 16 vs 15 materials with alpha != 255 (`A128` glass,
   `A102` glass, `A242` scratch); counts are close, but the cruiser's alpha is
   also on body panels via the decal texture.
6. **Geometry flags, frame set, texture formats** are identical per mesh - not
   a cause.

Pipeline-side differences (code, not assets) also separate the two cars:

- `veh_shaders.cpp`: `glassCop {0.06,0.07,0.10, 0.50}` vs
  `glassTaxi {0.35,0.28,0.15, 0.30}` - the cruiser glass is dark blue and much
  stronger, the taxi glass warm and lighter (`vehicle_glass.cpp:159-177`).
- `veh_shaders.cpp`: lens policy `copcarla = LENS_CLEAR` (explicit entry).
- Paint type is hash-selected per model (`VehShaders_SelectPaintType`,
  `veh_shaders.cpp:235-246`) with group weights - the emergency group is 50%
  Gloss, so the cruiser and taxi can get different paint BRDFs even with
  identical material colours.

## Verdict - what makes the cruiser look wrong

Proven from the data: the cruiser's look is dominated by materials the taxi
does not have - 27 secondary-colour panels and 16 livery-overlay panels whose
final colour is (car colour) x (decal alpha), tinted with two different paint
markers (black and white on the same door). The taxi's body is uniformly
primary paint with no decal overlays. So any error in alpha blending or in the
car-colour substitution lands on exactly the cruiser-only materials and is
invisible on the taxi; the two cars can never look the same even if the shared
textures are identical.

Most likely visible defects, in order:

1. `vehiclepoldecals128` overlays: A8R8G8B8 with 46% non-opaque texels,
   classified as "Car Body" by name but FADED (blend) by the measured alpha
   (`material-classification-unified.md`, row `vehiclepoldecals128`), material
   alpha 255, and paint-tinted. Opaque/misblended rendering shows the whole
   decal rectangle; correct rendering shows only the badge.
2. The 27 `P2` panels: the cruiser is majority secondary colour, the taxi has
   none, so a secondary-colour bug (wrong colour, marker not substituted)
   changes most of the cruiser and nothing of the taxi.
3. The cop glass preset (dark, 0.50 strength) plus `LENS_CLEAR` policy - a
   pipeline choice that is intentionally different per model.

Not the cause: geometry flags, missing textures (every referenced name resolves
in the paired TXD or `vehicle.txd`), and texture format (both per-vehicle TXDs
are single-level DXT1 stubs with no alpha; all real alpha lives in the shared
`vehicle.txd`).

Caveat: this is asset + code analysis of a heavily modded install, not an
in-game capture. The material facts are measured; the ranking of visible
defects is inference.
