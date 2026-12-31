# OpenEmber export paths into our effects system (OE12)

OE12 lane. Date 2026-12-20. Read-only research; the only file written is this report.

Sources:

- OE: `docs/FORMATS.md`, `crates/openember-io/src/export/{flipbook.rs,settings.rs,manifest.rs,frames.rs,exr/mod.rs,exr/layers.rs}`,
  `crates/openember-app/src/{particle_export.rs,pass_kind.rs,export_source.rs,export_run.rs}` from
  `raw.githubusercontent.com/opencodepers/openember/main` (fetched this session). Quoted inline.
- Ours: `C:/Dev/shaisse_hub/skygfx_plus` as checked out this session, plus the game install at
  `E:/games/gtasa_skygfx_plus`.
- Prior lanes reused, not repeated: `oe-inventory.md` (export overview), `oe-particles.md` (pool vs
  OE particle model), `oe-fire-perf.md` (T1/T2/T3 budgets and the 15 % frame rule).

Tags are relative to this project: **SM3.0-feasible** (ps_3_0/vs_3_0: ALU + sampling, bounded
loops, no compute/writable textures), **CPU-feasible**, **not-feasible**.

---

## 1. Export format table

All OE exports run without a window. Flags win over environment variables, which win over
defaults. Every run also writes `manifest.json`.

| Format | What OE writes | Layout / channels / metadata | Ours |
|---|---|---|---|
| **PNG sequence** (`--export sequence`, `png`) | One 8-bit PNG per frame | RGBA, 8 bits, **sRGB, tone-mapped** (`Frame.rgba8` is "Display-referred RGBA, 8 bits per channel"). Alpha included. One file per frame in `start..=end` by `step`. Default pattern `{name}_{frame:04}.{ext}`. Export passes named in `oe-inventory.md` §5: beauty, shaded, density, temperature, velocity, pressure, matte, depth, isosurface. | CPU-feasible; in-game needs an offline TXD bake |
| **Flipbook atlas** (`--export flipbook`) | One RGBA PNG atlas of all frames + JSON sidecar + manifest | Atlas = `width*columns` x `height*rows`, cells row-major **from the top**, empty cells transparent black (`flipbook.rs::atlas`). Sidecar fields: `frame_width, frame_height, count, columns, rows, atlas, start, end, step, pass`. Defaults in `export_run.rs`: 4x4, frames 0-15, 512x288 per cell. | Best fit for TXD |
| **EXR** (`--export exr`) | One linear EXR per frame | 32-bit FLOAT (or 16-bit HALF with `bit_depth:16`), channels stored **A, B, G, R**, scanline, **no compression, no tone map**; exposure is applied. `plume_0040.exr` example. | CPU-feasible offline only |
| **EXR layers** (`--export exr-layers`) | One EXR per frame, every pass as a named layer | Each layer is four float channels `<layer>.R/G/B/A`. Layer names by pass kind (`pass_kind.rs::layer_passes`): Combined → `beauty, density, temperature, velocity, pressure`; Motion Vector → `motion_vector`; Six Point → `six_point`; Data → `density, temperature`. Standard EXR header attributes only; no units, no deep samples, no AOV metadata beyond the channel names. | CPU-feasible offline only |
| **Particles JSON** | `Export: Particles` node output, JSON | Array of rows. Per row: `frame, index, spawn_frame, position:[x,y,z], size, life`; plus `velocity:[x,y,z]` when stream type is Full (`particle_export.rs::json_for`). Six decimal places. Rows come from Burst and Particle Emitter nodes only. Time is `frame/60`. `spawn_frame` is the burst frame when `spawn_per_frame`, else 0. | CPU-feasible, dev/test use |
| **Particles CSV** | Same node, CSV | Header `frame,index,spawn_frame,x,y,z,size,life` (+ `vx,vy,vz` for Full), one line per row. | CPU-feasible, dev/test use |
| **VDB** (`--export vdb`) | One OpenVDB per frame | Two 32-bit float grids `density` and `temperature`, type `Tree_float_5_4_3`, **no compression**. File version 224, library tag 11.0, fixed UUID, grid count 2, no grid offsets. Grid metadata: `name`, `class="fog volume"`, `file_compression="none"`, `is_saved_as_half_float=false`, `file_bbox_min/max`, `world_bbox_min/max`. `AffineMap` with diagonal scale = `grid.cell_size`, no translation. Up to 128^3; one 32^3 and one 16^3 node. Leaf values in VDB order `z + 8*y + 64*x`. Extra grids (velocity etc.) are written as separate VDB files when the export view asks (`ExportSettings.extra_grids`). | CPU-feasible offline; in-game raymarch is T3 opt-in |
| GIF / MP4 | Preview only | Not an asset source for us; skip. | - |

Manifest (`manifest.rs`): `name, start, end, step, width, height, pass, quality, fps, format,
pattern, columns, rows, fit_subject, frames, file_count, cancelled, files[]` with per file
`path` (relative to the run folder), `frame`, `bytes` and an FNV-1a 64 `checksum`. The checksum
makes an import reproducible.

Naming tokens (`settings.rs`/`FORMATS.md`): `{name}`, `{frame}`, `{frame:0N}` (zero-padded),
`{ext}`. The run folder is `folder/name`. A particle export with
`params.filename = "assets/exports/shot"` writes `shot.json` or `shot.<frame>.json`.

---

## 2. Consumer design per format

### 2.0 Common SA-side ground truth

- **Texture container.** TXD is the only in-game 2D texture format. RW 3.6 TXD holds DXT1/3/5 or
  32-bit ARGB; names are 32 bytes max. Our archived builder
  (`tools/_archive/txd_builder.py`) writes D3D9 32-bit ARGB, 1 mip, no DXT - it must be
  extended or replaced before any import is shippable.
- **Loading.** `src/rw/normalmap_plugin.cpp:887-916` already uses
  `CTxdStore::AddTxdSlot/LoadTxd/RemoveTxd` and
  `RwTexDictionaryFindNamedTexture` (0x7F39F0, declared at `:771`). The harvest pattern the
  particle path wants is still a BACKPORT-TODO in `src/render/particles_gpu.cpp:9-22`
  (`CTxdStore::FindTxdSlot 0x731850`, `CTxdStore::GetTxd 0x408340`,
  `RwTexDictionarySetCurrent/RwTextureRead`).
- **Particle pool.** `src/render/particles_gpu.h`: fixed POD ring `GPUPART_MAX_POOL = 1024`
  (min 64, default 512), `GpuParticleInst` = pos, vel, age, life, size, seed, spawnMs, alive -
  **no colour, no texture id, no frame index**. Spawn budget is 3 per tick
  (`GPUPART_SPAWN_PER_TICK`). There is no draw: phase 1 ends at `particles_gpu.cpp:349-351`.
- **Blend states.** `SP_AdditiveGlow` and `SP_Faded` exist (`statecontract.cpp:141-152`);
  SrcAlpha/One (translucent additive) does not.
- **Shaders.** None. `shaders/ps` has 70 entries and no wake/particle/fire shader;
  `WakeParticlePS.cso` and `IDR_WAKEPARTICLEPS` are not in `resources/`.
- **SM3.0 limits.** 16 PS samplers, 4 VS samplers, no compute, no writable textures
  (`docs/SM3.0 D3D9 Limits and Restrictions.md:57,78-88`). A 3D texture can be sampled by
  ps_3_0 `texld`/`texldl`, but nothing in `src/` or `shaders/` creates or binds one today.

### 2.1 PNG sequence

**Produces.** Tone-mapped 8-bit sRGB RGBA frames, one per simulation frame, plus a manifest.

**How we consume it.**

1. Offline packer: read the manifest; the tone map is already done by OE, so the pixels are
   directly TXD-ready. Either (a) pack the sequence into one flipbook atlas (the §2.2 path), or (b) keep
   N pages and animate by swapping texture stage s0.
2. For fire, the useful source passes are `beauty` (full colour + alpha) and `density`
   (greyscale smoke alpha). `temperature` is already through OE's fire ramp, so it bakes a
   ready-made colour, not a temperature field.
3. Bake to TXD as DXT5 (alpha) with 4 px cell padding and per-cell mips disabled or padded, then
   load through a new TXD slot.

**Missing on our side.** Active PNG→TXD packer (the builder is archived and has no DXT/mips);
flipbook packer; TXD harvest in `particles_gpu.cpp`; a fire/particle PS; the draw path; a
per-instance animation frame in `GpuParticleInst`.

### 2.2 Flipbook atlas

**Produces.** One RGBA atlas plus the sidecar (`frame_width, frame_height, count, columns, rows,
atlas, start, end, step, pass`) and the manifest.

**How we consume it.** This is the lowest-friction asset. The atlas is already a sprite sheet,
so the sidecar maps directly to shader constants:

- `uvScale = 1/columns, 1/rows`; `cell = (frame % columns, frame / columns)`; sample with a
  half-texel inset to stop bleeding.
- Playback: `frame = floor(age/life * count)` or a fixed fps from the manifest. `GpuParticleInst`
  already carries `age`, `life` and `seed`; one extra `frame` or reuse of `seed` gives per-instance
  phase.
- 512^2 DXT5 is 256 KB, the number `oe-fire-perf.md` uses for T1/T2. A 4x4 atlas at 128^2 per
  cell is the natural first target.
- The same atlas feeds T1 (one quad per flame) and T2 (8-16 slices per puff) from
  `oe-fire-perf.md`.

**Missing.** Sidecar parsing (compile the JSON to an INI line or a generated header; do not add a
JSON dependency to the DLL); TXD packer with DXT5 + padding; TXD slot + harvest; animated-UV PS;
quad batch and sort; bloom/soft-depth composite optional.

### 2.3 EXR layers

**Produces.** Linear float RGBA per layer. Combined run: `beauty, density, temperature,
velocity, pressure`; other runs: `motion_vector`, `six_point`, `density+temperature`.

**How we consume it.** EXR never ships. It is an authoring input:

- `beauty` → tone-map offline to 8-bit with our own curve, then the §2.2 TXD path.
- `density` and `temperature` → the exact data for a fire ramp LUT and for alpha-from-density.
  A small 1D/2D LUT texture (e.g. 256x1 A8R8G8B8) can be uploaded as a normal TXD and sampled by
  the fire PS, so the ramp stays editable without re-baking the atlas.
- `velocity`, `pressure` → debug/authoring only; no consumer in the effects path.
- For T3, density/temperature are also the reference to compare a VDB raymarch against.

**Missing.** An EXR reader in tooling (none in `src/` or `tools/`); a LUT generator; an HDR
storage/tone-map decision (TXD is 8-bit, so HDR must be resolved offline); a runtime LUT upload
path (we have texture stages, but no fire PS to sample it).

### 2.4 Particles JSON / CSV

**Produces.** A per-frame stream of sprite rows: `frame, index, spawn_frame, position, size, life`
(+ `velocity` for Full). No rotation, colour, alpha, texture or age.

**How we consume it.**

- Primary: a tuning/reference dataset. Map OE rows to our spawn parameters (rate, life min/max,
  initial speed, size over life) and to expected pool snapshots for unit tests.
- Secondary: a dev-only playback loader that fills the pool from rows keyed by `frame`. It is
  useful for A/B comparing our emitter against OE, but it is not a shipping effect: rows are
  pre-baked, have no colour/texture, and ignore gameplay.
- The CSV is the easier one to diff and to load from a test harness.

**Missing.** A parser (tiny, no dependency needed for CSV); the row→pool mapping table; colour
and alpha fields in `GpuParticleInst`; a licence-clean test fixture decision.

### 2.5 VDB

**Produces.** Sparse `density` + `temperature` float grids with world transform metadata.

**How we consume it.** Two routes, both offline-first:

1. **Slice bake (T2, recommended first).** Read the VDB offline, sample 8-16 camera-facing
   slices, write them as a flipbook atlas. This reuses the whole §2.2 consumer and needs no 3D
   texture in-game.
2. **True raymarch (T3, opt-in).** Resample to 32^3-64^3, upload as a D3D9 volume texture
   (`CreateVolumeTexture`; R32F for density or A8R8G8B8 packing density+temperature), draw a box
   and march in ps_3_0 with `texldl` (the gradient rule forbids `texld` in a loop). Budget and
   caps come from `oe-fire-perf.md` §4 (16-32 steps, half-res default, 0.14-8.1 MB).

**Missing.** A VDB parser in tooling (none); a 3D texture creation/upload path (nothing in `src/`
does this - grep for VolumeTexture/D3DPT_VOLUME/sampler3D returns zero); a raymarch PS and
volume draw; a half-res particle target; `CheckDeviceFormat` for volume-texture support;
perf caps and an opt-in INI gate. This is the highest-effort path and should come last.

---

## 3. Existing fire asset inventory

### 3.1 Textures in the game install

Loose TXDs under `E:/games/gtasa_skygfx_plus/models` (names parsed from the dictionaries):

| TXD | Textures | Fire/smoke-relevant |
|---|---|---|
| `effectsPC.txd` | smoke5, bullethitsmoke, smoke4, bullethitsmoke1, smokeII_3, collisionsmoke, smoke, fireball6, sphere, pointlight, sphere_CJ, wjet6, cloudmasked, ... | the main fire/smoke sprite set used by `effects.fxp` |
| `particle.txd` (**modified**) | lockonFire, shad_exp, cloudmasked, shad_car, shad_ped, ... | only `lockonFire` and `shad_exp` are fire-adjacent |
| `particle.txd.original.bak` | includes `rainfx, star, lensflare, carlights, helilight, traflight, Sky2, Sky3, Skysnow` | backup of the pre-mod dictionary |
| `vehicles_effects.txd` | env_chrome, env_glass, env_paint, env_rubber | none |
| `misc.txd` | wheel textures | none |

Inside `gta3.img` / `gta_int.img` / `cutscene.img` (IMG directory scan):

| TXD | Textures |
|---|---|
| `flame.txd` | flameicon, flame2_b |
| `fire_ex.txd` | fire_ex_tex, fire_exicon |
| `smoke.txd` / `smokev.txd` | smoke / smokev |
| `fire_brx.txd` | fire_break |
| `firela.txd` | fireLA92 wheel/plate/interior/decal |
| `smokecantxd.txd` | aluminiumbands256 |
| `laesmokecuts.txd`, `laesmokecnthus.txd` | building textures for the smoke houses |
| cutscene `csflame.txd`, `cssmoke*.txd`, `csfirela.txd` | cutscene fire/smoke assets |

### 3.2 Effect systems in `models/effects.fxp`

Parsed from the FXP system table (system → textures). Fire/smoke families:

| System | Textures |
|---|---|
| `fire`, `fire_bike`, `fire_car`, `fire_large`, `fire_med` | bullethitsmoke, sphere_CJ, wjet6 |
| `flamethrower` | bullethitsmoke, sphere_CJ |
| `molotov_flame` | sphere |
| `tank_fire` | smokeII_3, sphere |
| `Flame` (map) | sphere |
| `overheat_car` | bullethitsmoke |
| `overheat_car_electric` | pointlight, smokeII_3, waterspark_16 |
| `riot_smoke`, `cigarette_smoke` | collisionsmoke |
| `smoke30lit`, `smoke30m`, `smoke50lit`, `vent`, `vent2` | bullethitsmoke |
| `WS_factorysmoke` | smoke5 |
| `explosion_large/medium/molotov/small/tiny` | fireball6, bullethitsmoke, cardebris_01 |
| `explosion_barrel`, `explosion_crate` | smokeII_3, cardebris_01..05 |
| `prt_smokeII_3_expand`, `prt_smoke_huge`, `prt_collisionsmoke` | collisionsmoke |
| `prt_spark`, `prt_spark_2` | sphere |
| `nitro` | cloudmasked, collisionsmoke, smoke, sphere_CJ |
| `shootlight`, `smoke_flare`, `wallbust`, `spraycan`, `teargas`, `extinguisher` | sphere, waterspark_16, smoke4, bullethitsmoke, smoke, collisionsmoke |

### 3.3 Object and model references

- `data/default.ide:78-83`: objects 361 `flame`, 362 `minigun`, 366 `fire_ex` use TXD `flame`.
- `data/object.dat`: `flame`, `fire_ex`, `Des_burn_win`, `BD_Fire1_O`, `Lae_smokecutscene`,
  `CJ_FLAME_Drum_(F)`, `fire_hydrant`, `kmb_smokecan`.
- Map IDEs: `DYN_FIREBIN0`, `CJ_FIREBIN_(L0)`, `CJ_FLAME_Drum`, `CJ_FLAME_Drum_(F)`,
  `CJ_FIREHYDRANT`, `CJ_FIRE_EXT`, `CJ_SMOKE_MACH`, `fireyfire`, `Lae_smokecutscene`,
  `kmb_smokecan`, `fire_break`, `fire_break_glass`, `Flame_tins`, `Smokes_bed`.
- IMG models: `flame.dff`, `fire_ex.dff`, `smoke.dff`, `smokev.dff`, `kmb_smokecan.dff`,
  `cj_flame_drum*.dff`, `cj_firebin_(l0).dff`, `dyn_firebin0.dff`, `fireyfire.dff`,
  `lae_smokecutscene.dff`, plus cutscene `csflame.dff`, `cssmoke*.dff`, `csfirela.dff`.

### 3.4 Our source tree

| Path | What it is |
|---|---|
| `src/render/particles_gpu.{h,cpp}` | POD pool (1024 max), wake-vertex spawn, age/expire, damping; no draw, no colour, no texture, no shader. `gpuParticlesEnable` default 0. |
| `src/render/statecontract.cpp:141-152` | `SP_AdditiveGlow` and `SP_Faded` blend profiles (the fire/smoke blend primitives). |
| `src/render/coronaShield.cpp` | CSprite wrapper extension (`0x700B6B`) - the existing sprite state window. |
| `src/rw/normalmap_plugin.cpp:771,887-916` | CTxdStore / RwTexDictionary precedents for loading textures from a TXD. |
| `src/extras/texdb.cpp` | Material surface database (not a texture harvester). |
| `tools/_archive/txd_builder.py` | Archived PNG→TXD writer (D3D9, 32-bit ARGB, 1 mip). |
| `shaders/ps`, `shaders/vs`, `resources/` | No wake/particle/fire shader, no `WakeParticlePS.cso`, no `IDR_WAKEPARTICLEPS`. |
| `src/extras/brdfLibrary.h` | `SURFACE_FIRE_HYDRANT` material entry - unrelated to effects. |
| `shaders/ps/MotionBlur_Burnout.hlsl` | Name collision only; not a fire effect. |

---

## 4. Ranked import list

Ordered by (visual payoff x confidence) / effort, given the pool and shader state above.

| # | Asset | Source export | Why first | Depends on |
|---|---|---|---|---|
| 1 | **Fire flipbook (beauty, alpha), 4x4 or 8x8 at 128^2** | flipbook | Smallest consumer surface: one atlas → DXT5 TXD → one animated-UV billboard PS. T1 is the only tier that always fits the 15 % budget (`oe-fire-perf.md` §6). | TXD packer, TXD harvest, PS + draw |
| 2 | **Soft smoke/puff card (single frame or 8 frames)** | PNG sequence / flipbook | Feeds the existing `particles_gpu` pool (wake foam now, fire/smoke later); one texture covers many effects. | same, plus pool anim field |
| 3 | **Ember/spark sheet (additive, short)** | flipbook | Additive blend profile already exists (`SP_AdditiveGlow`); cheap and order-independent. | same as #1 |
| 4 | **Density/temperature EXR layers** | exr-layers | Authoring data: fire ramp LUT + alpha curve + T2 slice reference. No runtime consumer yet. | Offline EXR reader, LUT bake |
| 5 | **VDB plume (32^3-64^3)** | vdb | Highest fidelity, highest cost: needs 3D textures, raymarch PS, half-res target and an opt-in gate (T3). Slice-bake it into #1 first. | Everything in #1 plus volume texture path |

Non-assets worth keeping: particles JSON/CSV as test fixtures and parameter references, and the
manifest/checksum fields for reproducible imports.
