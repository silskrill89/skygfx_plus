# OE9 - Fire/smoke assets: inventory, OpenEmber-look needs, minimal sets per tier

Lane: OE9 (read-only asset analysis). Date: 2026-12-20.
Project: `C:\Dev\shaisse_hub\skygfx_plus`. Only file written: this report.

Inputs read:

- `E:\games\gtasa_skygfx_plus\models\` - `particle.txd`, `particle.txd.original.bak`,
  `effectsPC.txd`, `vehicles_effects.txd`, `effects.fxp`, `texdb.txt` (parsed read-only
  with an inline Python TXD chunk walker; nothing extracted or modified).
- `docs/reports/oe-fire-perf.md` (OE8), `oe-inventory.md` (OE1),
  `oe-particles.md` (OE4), `oe-merge-design.md` (OE7).
- `src/render/utilitynoise.cpp`, `src/render/noise.h`,
  `shaders/include/Noise.hlsl`, `src/render/particles_gpu.{h,cpp}`,
  `docs/plans/merge-matrix-src.md`, `docs/plans/merge-matrix-shaders-resources.md`.

**Summary**

- `particle.txd` contains **no fire or smoke texture at all** - 34 textures, all
  32-bit, all single-mip: water wake, grass billboards, shadows, coronas, clouds,
  blood, skid. The 34 MB `particle.txd.original.bak` (HD pack) has the same set at
  higher resolution and still no fire/smoke.
- All vanilla fire/smoke art is **8 small sprites (32-64 px) in `effectsPC.txd`** -
  `fireball6`, `smoke`, `smoke4`, `smoke5`, `smokeII_3`, `collisionsmoke`,
  `bullethitsmoke`, `bullethitsmoke1` - confirmed by the `TEXTURE:` table in
  `effects.fxp`.
- `utilitynoise.cpp` can make **2D fields only** (Perlin fBm, Worley F1, white,
  blue/Bayer) in one packed RGBA8 tile. It directly supplies the dither/detail
  needs, cannot make a colour ramp, a flipbook or a 3D texture by itself; its
  primitives are enough for a new small baker for the first two.
- Minimal new art per tier: **T1 ~0.3 MB** (one 512^2 flame atlas + ramp),
  **T2 ~2.1 MB** (8 atlas pages + ramp), **T3 ~0.14-1.1 MB** (32^3 or 64^3 3D
  noise + ramp). These match the memory rows in `oe-fire-perf.md` §2.5/§3.5/§4.5.
- OpenEmber is MIT (LICENSE fetched 2026-12-20, "Copyright (c) 2026 The OpenEmber
  authors"). MIT math/snippets may be ported **with the notice preserved**; the
  solver/UI/Rust crates are not portable anyway and are effectively reimplemented.

---

## 1. Existing assets usable for upgraded fire

### 1.1 TXD inventory on disk

`particle.txd` and `effectsPC.txd` are the two dictionaries the effects system
uses. All textures in them are D3D9 platform (9), single mip level, and either
`D3DFMT_A8R8G8B8` (RW raster format `0x500`, flags `0x1` - has an 8-bit alpha
channel) or `D3DFMT_X8R8G8B8` (`0x600`, flags `0x0` - no alpha; consumers must use
additive blend or vertex alpha).

| File | Bytes | Textures | Fire/smoke content | Notes |
|---|---|---|---|---|
| `models/particle.txd` | 650,536 | 34 | **none** | Vanilla-era particle sprites (Oct 2004). Full list in §1.2. |
| `models/effectsPC.txd` | 407,080 | 36 | **the whole vanilla fire/smoke set** (8 sprites, §1.3) | The effects sprite dictionary; `effects.fxp` references 35 of its textures. |
| `models/particle.txd.original.bak` | 34,036,264 | 44 | **none** | 2018 HD replacement pack; same names mostly at 4-8x resolution (clouds 1024^2, coronas 512^2, `particleskid` 1024^2). Still **no mips** and no fire/smoke. |
| `models/vehicles_effects.txd` | 88,024 | 4 | none | `env_chrome/glass/paint/rubber`, 64^2 A8R8G8B8, 7 mips. |
| `resources/textures.txd` (repo) | 22,600 | 4 | none | Same four env maps as DXT5 with mips (`fourCC 0x35545844` = "DXT5"; the project already ships DXT5). |

No TXD in `models/` is fire- or smoke-specific; `models/txd/` holds only frontend/loader
dictionaries (`LD_*`, `LOADSC*`, `INTRO*`) and there is no `models/` directory in the repo
checkout itself.

`models/texdb.txt` (a global texture dump, not per-file) lists fire/flame-named
textures that live somewhere in the model corpus - `flamethrower` 256x256 (alpha),
`flameOptic` 64x128 (alpha), `flametin` 128x128, `flametin2` 64x64, `flame2_b` 64x64,
`flameicon` 256x256 (format 4, alpha, no mip), `fire_exicon` 256x256 (format 4,
alpha, no mip), `fire_ex_tex` 64x128. These are HUD/menu/vehicle-fire art in other
TXD archives, not the world fire particles; they are candidates only for ember/glow
sprites.

### 1.2 `particle.txd` contents (34 textures, read-only)

All 32-bit, one mip. `A8` = A8R8G8B8 with alpha; `X8` = X8R8G8B8, no alpha.

| Group | Name | Size | Format |
|---|---|---|---|
| Water | `waterwake` | 64x64 | A8 |
| Water | `waterclear256` | 128x128 | X8 |
| Grass | `txgrassbig0`, `txgrassbig1` | 64x256 | A8 |
| Shadows | `shad_rcbaron`, `shad_ped` | 32x32 | A8 |
| Shadows | `shad_heli`, `shad_car`, `shad_bike` | 64x64 | A8 |
| Shadows | `shad_exp` | 32x32 | X8 |
| Coronas | `coronastar` | 128x128 | X8 |
| Coronas | `coronaringb`, `coronareflect`, `coronamoon` | 64x64 | X8 |
| Coronas | `coronaheadlightline` | 16x16 | X8 |
| Coronas | `headlight`, `headlight1` | 64x64 | X8 |
| Coronas | `lockonFire`, `lockon` | 32x32 / 64x64 | A8 |
| Clouds | `cloudmasked`, `cloudhigh` | 64x64 | A8 |
| Clouds | `cloud1` | 64x64 | X8 |
| Misc | `white` | 16x16 | X8 |
| Misc | `wincrack_32` | 32x32 | A8 |
| Misc | `target256` | 64x64 | A8 |
| Misc | `roadsignfont` | 32x512 | A8 |
| Misc | `particleskid` | 32x32 | A8 |
| Misc | `lunar` | 32x32 | A8 |
| Misc | `lamp_shad_64` | 64x64 | A8 |
| Misc | `handman` | 64x64 | X8 |
| Misc | `finishFlag` | 16x16 | X8 |
| Misc | `seabd32` | 32x32 | X8 |
| Misc | `carfx1` | 32x32 | A8 |
| Misc | `bloodpool_64` | 64x64 | A8 |

Usable for fire: `white` (mask), `coronastar`/`coronaringb`/`coronareflect`
(glow/ember shapes, additive), `cloudmasked`/`cloudhigh` (soft smoke body at
64^2, 1024^2 in the HD pack), `carfx1`. Nothing here is a flame.

### 1.3 Vanilla fire/smoke wiring (`effects.fxp`)

`effects.fxp` (616,708 B) names 35 unique textures. The fire/smoke ones are all in
`effectsPC.txd`:

| Texture | Size | Format | Used by (effect names in `effects.fxp`) |
|---|---|---|---|
| `fireball6` | 32x32 | A8 | `fire`, `fire_car`, `fire_bike`, `fire_med`, `fire_large`, `explosion*`, `molotov_flame`, `tank_fire`, `flamethrower`, `overheat_car`, `flame`, `lickyflames`, `newfirecar`, `newfirecarbig` |
| `smoke` | 32x32 | A8 | `smoke`, `BlackSmoke`, `WhiteSmoke`, `explosion*`, `riot_smoke`, `gunsmoke` |
| `smoke4` | 32x32 | X8 | smoke variants |
| `smoke5` | 32x32 | X8 | smoke variants |
| `smokeII_3` | 32x32 | A8 | `prt_smokeII_3_expand` |
| `collisionsmoke` | 64x64 | A8 | `prt_collisionsmoke` |
| `bullethitsmoke`, `bullethitsmoke1` | 64x64 | A8 | impact smoke |
| `pointlight`, `sphere`, `sphere_CJ`, `coronaringa` | 32-64 | A8/X8 | glow support |

Smoke-adjacent textures referenced from `particle.txd`: `cloudmasked`,
`coronaringa`; plus `waterspark_16` for sparks.

Consequence: an upgraded fire that keeps the vanilla texture names gets 32-64 px
art. At the T1 near-flame quad (256x384 px, `oe-fire-perf.md` §2.1) `fireball6` is
magnified 8-12x - visibly soft. This is the main art gap the tiers must fill.

### 1.4 Code-side assets

| Piece | State |
|---|---|
| `utilitynoise.cpp` | The only runtime texture generator: one 2D RGBA8 tile (32..1024), channels R=6-octave tileable Perlin fBm, G=tileable Worley F1, B=white hash, A=Bayer 8x8 or 64x64 Mitchell blue noise. CPU scalar generators exported via `noise.h` (`PerlinTileable2`, `FbmTileable2`, `Worley2`, `WorleyFbm2`, `White2`, `BlueNoise2`, `Fbm3`, `CloudDensity`). No 3D, no colour, no animation, no shapes. |
| `shaders/include/Noise.hlsl` | Shader side of the same tile at `s9`: `NoiseFbm3`, `NoiseCloudDensity`, `NoiseDither`, `NoiseBlue`, hash family. SM3.0-safe (tex2D only, no dynamic loops). |
| `particles_gpu.{h,cpp}` | Phase 1 pool only: POD ring (`GpuParticleInst`: pos, vel, age, life, size, seed, spawnMs, alive), LCG, caps probe, wake-vertex sampling. **No draw, no shader.** The `effectsPC.txd` harvest is an explicit BACKPORT-TODO (`particles_gpu.cpp:9-22`), as is `WakeParticlePS.cso` (not in this tree - `merge-matrix-shaders-resources.md:138`). |
| `fire.cpp`, `smoke.cpp`, `softparticles.cpp`, `muzzleflash.cpp` | E-lineage only (`merge-matrix-src.md:131,138,159,160,171`) - **absent from this checkout**. No fire/smoke shader exists in `shaders/`. |

### 1.5 Gaps

- No flame/smoke HD art, no flipbook, no blackbody ramp, no 3D/volume texture, no
  ember sprite anywhere in the shipped assets.
- Every effects texture is single-mip; minified fire/smoke will alias unless new
  atlases are authored with mips.
- The depth target needed for soft particles already exists (`g_ssaoDepthTex`,
  INTZ alias) - no asset work.

---

## 2. What an OpenEmber-style look needs

OpenEmber's look (`oe-inventory.md` §3) is blackbody `300 + T*760` K capped at
1950 K, a luminance-preserving shoulder above a 1.2 peak, a blue-biased rim, soot
material, shear and 4D detail, rendered by a raymarch plus sprite puffs. Mapped to
assets:

| Asset | Purpose | Minimal spec | Can `utilitynoise.cpp` make it? | Verdict |
|---|---|---|---|---|
| **Blackbody ramp** | temperature -> RGB for flame/embers | 256x1 A8R8G8B8 LUT, or analytic | **No** - it has no colour mapping at all (fixed RGBA channel semantics). | Analytic in PS (0 B, ~15-25 slots) for T1; LUT (1 KB) via a new 20-line baker for T2/T3 art control. |
| **3D noise tile** | volume density / detail / distortion | 32^3 RGBA8 (128 KB) or 64^3 (1 MB), tileable | **No** - 2D only; `perlinTile` is 2D and output is an `RwTexture` (`RwRaster` has no 3D type). | New 3D baker (CPU, then `dev->CreateVolumeTexture`) or authored/imported from OpenEmber VDB. Cheapest now: sample the existing 2D tile 2.5D. |
| **Flipbook atlas** | animated flame/smoke puffs | 512^2 DXT5 page, 4x4 or 8x8 frames, alpha | **Not as-is** - one static tile, no time dimension. Its primitives (fBm, Worley, hash) are exactly what a frame bake needs. | Runtime-bakeable with a new ~60-100 line baker using the same math (functions are file-static today and would need exposing/duplicating), or authored offline via OpenEmber's `--export flipbook` (PNG atlas + JSON sidecar, `oe-inventory.md` §5). |
| **Ember sprites** | hot dots, sparks, glow | 32-64^2 radial with noise breakup | **Not as-is** - noise, not shapes; but `White2`/`BlueNoise2` can texture a radial mask in a tiny new bake. | Reuse `effectsPC.txd` `pointlight`/`fireball6` and `particle.txd` `coronastar` for T1; optional 64^2 bake later. |
| **Erosion/detail noise** | smoke breakup, edge erosion | existing packed tile | **Yes** - already generated (`GenerateUtilityTexture`, `s9`). | No new asset. |
| **Dither/jitter** | raymarch and dither noise | 64^2 blue noise | **Yes** - A channel already generated. | No new asset. |
| **Soft-particle depth** | fade against geometry | INTZ alias | n/a | Existing `g_ssaoDepthTex`; no asset. |
| **Heat distortion/flow** | refraction | 2D flow or normal map | Partly - derive from R/G finite differences of the existing tile at runtime. | No new asset initially. |

Key limits of `utilitynoise.cpp` as a baker (from its source):

- Square only, `A8R8G8B8`, one mip, `WRAP`, linear-mip-linear; resolution 32..1024.
- Four fixed channel meanings; no way to request "red only" or a colour ramp.
- No time/animation, no atlas layout, no shape masks, no 3D.
- The exported `SkyNoise::*` scalar generators in `noise.h` are usable **without a
  D3D device**, which is what a new atlas/volume baker would build on.

Concrete additions a baker needs (all CPU, no new dependencies):

1. A writable RGBA8 raster helper (already possible: `RwRasterCreate` + lock is the
   `GenerateUtilityTexture` pattern, `utilitynoise.cpp:286-337`).
2. A ramp evaluator (colour stops or Planckian fit).
3. A frame loop writing atlas cells (2D) and a slice loop writing a volume (3D).
4. For 3D: a raw `IDirect3DVolumeTexture9` - the RW raster API cannot express a
   volume texture, so this bypasses `RwTexture` and binds through
   `dev->SetTexture(stage, volume)` like `g_iblTex` does.

---

## 3. Minimal asset set per tier

Tier naming differs between reports: `oe-fire-perf.md` (OE8) uses **T1 billboard,
T2 flipbook, T3 raymarch**, while `oe-merge-design.md` (OE7) uses T0 billboard,
T1 flipbook, T2 raymarch. This section follows **`oe-fire-perf.md`**, the requested
input.

### T1 - upgraded billboard fire PS (<=120 slots, 1-3 texld/px, additive)

Budget from `oe-fire-perf.md` §2.5: fire atlas 512^2 DXT5 = 256 KB, optional noise
128^2 = 64 KB, total <0.5 MB.

| # | Asset | Spec | Source | Bytes | Generation recipe |
|---|---|---|---|---|---|
| A1 | Flame flipbook atlas | 512^2 A8R8G8B8 (DXT5 after offline compress), 4x4 frames of 128^2 | **Runtime bake** (new baker) or OpenEmber flipbook export | 1 MB uncompressed / 256 KB DXT5 | Per frame f (0..15): `uv` in cell; `body = perlinFbm(uv*3 + f*0.13, uv.y*3 - f*0.21)`; `cells = worleyTile(uv*4, 8)`; `shape = smoothstep(0.45 - 0.08*fNorm, 0.72, body - cells*0.35)`; vertical teardrop mask `m = saturate(1.0 - uv.y*1.2) * saturate(uv.y*4)`; `temp = shape*m`; `rgb = ramp(temp)`; `a = shape*m`. 16 frames x 128^2 x ~7 noise taps = ~1.8 M evals, tens of ms at startup. |
| A2 | Blackbody ramp | analytic or 256x1 A8R8G8B8 | **Analytic** (0 B) for T1 | 0 (or 1 KB) | Analytic: `T = fireT`; `rgb = clamp(float3(3.24*T*T, 1.62*T*T*T, 1.0)*T, 0, 1)`-style Planckian fit, or the OpenEmber look curve (`300 + T*760` K capped at 1950 K). LUT alternative: `K = 300 + t*760`; `rgb = blackbody(K)` with an artistic warm bias. |
| A3 | Detail/dither noise | existing packed tile 128^2 | **Already generated** | 64 KB | `GenerateUtilityTexture(128)`; bind at `s2`, use R for erosion and A for dither. No new asset. |
| A4 | Ember sprite | reuse `pointlight` (32^2 A8) / `fireball6` (32^2 A8) / `coronastar` (128^2 X8) | **Existing** | 0 | Additive, vertex-alpha sized. Optional later: one 64^2 radial frame added to A1. |
| A5 | Depth for soft fade | INTZ alias | **Existing** | 0 | `g_ssaoDepthTex`. |

T1 total new: **0.26-1.06 MB** (256 KB-1 MB atlas + optionally 1 KB ramp), inside the
<0.5 MB budget when the atlas is DXT5.

### T2 - layered flipbook volume (8-16 slices/puff, 64-256 puffs)

Budget from `oe-fire-perf.md` §3.5: 8-16 pages at 512^2 DXT5 = 2-4 MB, optional
32^3 noise 128 KB, total ~2-4.2 MB.

| # | Asset | Spec | Source | Bytes | Generation recipe |
|---|---|---|---|---|---|
| B1 | Flipbook page set | 8 pages 512^2 DXT5 (8 frames each), or one 8-page array | **Authored/offline preferred**; runtime bake possible | 2 MB | Offline: OpenEmber `--export flipbook` with `columns x rows` + JSON sidecar per pass, or a DCC bake. Runtime: same baker as A1 with 8 pages x 8 frames, page-varying coverage/erosion (`coverage -= p*0.04`) so slices decorrelate. 8 pages x 512^2 x ~7 taps = ~7.3 M evals - 0.2-1 s at startup, acceptable once but a candidate for offline. |
| B2 | Blackbody ramp LUT | 256x1 A8R8G8B8 | **Runtime bake** (new, trivial) | 1 KB | As A2, written into a 256x1 raster. Needed at T2 because the look block wants a tunable ramp (OE7 §3 T2: "Temperature -> colour through a blackbody ramp"). |
| B3 | Erosion/detail noise | existing packed tile 128^2 | **Already generated** | 64 KB | `s2` in the T2 slot table (`oe-fire-perf.md` §3.2). |
| B4 | Distortion volume | 32^3 RGBA8 | **New 3D baker** or authored | 128 KB | Optional. `for z: perlin3(x,y,z)` fBm into R, Worley3 F1 into G, white into B, blue into A; tileable by wrapping the lattice at N. Skip at first and use the 2D tile with a z-offset. |
| B5 | Depth | INTZ alias | **Existing** | 0 | Soft-slice fade. |

T2 total new: **~2.1 MB** (B1+B2+B3) or **~2.2 MB** with B4; 4 MB if 16 pages.

### T3 - raymarched volume (16-32 steps, 32^3-64^3 noise)

Budget from `oe-fire-perf.md` §4.5: 32^3 RGBA8 = 128 KB, 64^3 = 1 MB, 128^3 = 8 MB,
64^2 blue noise = 16 KB.

| # | Asset | Spec | Source | Bytes | Generation recipe |
|---|---|---|---|---|---|
| C1 | 3D noise volume | 32^3 RGBA8 (default) or 64^3 | **New 3D baker** (preferred) or authored/OpenEmber VDB | 128 KB / 1 MB | Bake at startup: `for z,y,x: u=x/N...`; `R = fbm3(u,v,w,4 octaves)`, `G = worley3(u*8,v*8,w*8)`, `B = hash3(x,y,z)`, `A = blueNoise2(x,y)`. Wrap lattice at N for seamless sampling. 32^3 x 4 octaves = 131k evals - a few ms. Create `D3DFMT_A8R8G8B8` volume via `CreateVolumeTexture`, bind like `g_iblTex`. |
| C2 | Blue-noise jitter | 64^2 | **Already generated** | 16 KB | A channel of the existing tile. |
| C3 | Blackbody ramp | analytic or 256x1 LUT | **Analytic/runtime** | 0-1 KB | As A2/B2. |
| C4 | Detail tile | existing packed tile 128^2 | **Already generated** | 64 KB | 2D detail on top of the 3D volume. |
| C5 | Depth | INTZ alias | **Existing** | 0 | Ray clip/early-out. |
| C6 | Sprite puffs (optional) | T1 atlas | Reuse A1 | 0 | Sprites blended into the volume (`oe-fire-perf.md` §4 T3 lists s2 blue noise; puffs are optional). |

T3 total new: **0.14 MB** (32^3 + ramp) to **1.1 MB** (64^3 + ramp), matching the
0.14-8.1 MB table.

### Notes that cut across tiers

- **Compression**: runtime bakes produce A8R8G8B8. DXT5 (8-bit alpha) is needed to
  hit the `oe-fire-perf.md` memory rows; compress offline or ship the baked atlas as
  a resource. The project already loads DXT5 (`resources/textures.txd`).
- **Mips**: author atlases with mips. Every current effects texture is single-mip
  (§1.1), which is why the existing smoke aliases at distance.
- **Alpha semantics**: fire is additive/premultiplied (RGB carries the energy, alpha
  is opacity); smoke is straight `SrcAlpha/OneMinusSrcAlpha`. The same atlas can
  serve both if RGB is premultiplied at bake time and the blend is chosen per
  material.
- **No new asset needed** for dither, erosion, depth or jitter - those come from
  the existing utility tile and the INTZ alias.

---

## 4. License note

Source: `github.com/opencodepers/openember`, `LICENSE` fetched 2026-12-20:
**MIT**, "Copyright (c) 2026 The OpenEmber authors". MIT grants use, copy,
modify, merge, publish, distribute, sublicense and sell, on the condition that
the copyright notice and permission notice are included in all copies or
substantial portions of the Software.

**May be reused verbatim (with the MIT notice preserved):**

- Shader math that is language-neutral in intent and can be translated to HLSL:
  the blackbody/ramp curve, density/erosion formulas, ray setup, blue-noise
  jitter, six-point lighting and the look-block constants (`oe-inventory.md` §3,
  §7). A WGSL->HLSL translation is a derivative work; MIT permits it, but the
  ported file must carry the copyright + permission notice and a note that it
  was ported from OpenEmber.
- Documentation facts and formulas (LOOK-SPEC, NODES, PARTICLES, ARCHITECTURE)
  - the repo's MIT wording covers "software and associated documentation files";
  attribution is still the safe path.
- File formats and data conventions (flipbook JSON sidecar fields, manifest) -
  formats as such are not copyrightable, and MIT covers the code anyway.

**Must be reimplemented (not reusable as-is):**

- The wgpu/compute solver, `GpuSolver` WGSL passes, node-graph compiler, egui UI,
  MCP server and the Rust crates - different runtime/language and outside the
  D3D9/SM3.0 target (`oe-inventory.md` §6-7). The *ideas* (pass split, AOVs,
  accumulation) are not copyrightable; the *code* is, so an independent
  implementation does not need the notice (but crediting the inspiration is good
  practice).
- Anything we write from our own math (the 2D/3D bakers built on
  `utilitynoise.cpp` primitives) - our code, no MIT obligation.

**Obligations and caveats**

1. Add the MIT text + "Portions derived from OpenEmber (c) 2026 The OpenEmber
   authors" to the credits/readme and to the header of any ported shader/function.
2. MIT does not grant trademark rights - do not brand the feature "OpenEmber".
   Descriptive "OpenEmber-inspired" is fine; our own name is cleaner.
3. Generated outputs (PNG flipbooks, VDB/EXR exports) are produced by the tool,
   not licensed copies of it; but example scenes/assets shipped in the OpenEmber
   repo remain their authors' content under the repo license - attribute if used.
4. Vanilla SA textures (`effectsPC.txd`, `particle.txd`) remain Rockstar's. The
   existing doctrine is borrow-at-runtime, never redistribute
   (`particles_gpu.cpp:10-12`, `oe-merge-design.md` §7.4) - keep it.

---

## 5. Open questions for the implementation lane

- Which tier is the first target? T1 needs only A1+A2 and is safe on every
  measured baseline (`oe-fire-perf.md` §6); T2 is the practical ceiling with
  caps (<=96 puffs, 8 slices).
- Do we bake at runtime (no external toolchain, A8R8G8B8, startup ms) or offline
  (DXT5/mips, needs an authoring step and a resource slot)? Recommended split:
  runtime for T1, offline for T2/T3 pages.
- The T1 atlas consumes `s0`; the existing `s2` detail tile and the INTZ alias are
  already available, so no new sampler budget is needed.
