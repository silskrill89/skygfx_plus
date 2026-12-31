# GTA IV RAGE render-state matrix vs our canonical profiles

Lane: IV4. Date: 2026-12-20. Read-only analysis; this file is the only write.

Sources:

| Side | Source |
|---|---|
| RAGE state vocabulary | `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/Render_States.txt` (43 slots) |
| RAGE per-pass states | `E:/SDKs/GTAIV.EFLC.FusionShaders/win32_30_nv8/*.fxc.xml` (103 effects) |
| RAGE material classes | `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/ShaderManager.xml` (94 shader variants) |
| Ours | `src/render/pipelinecommon.cpp`, `src/render/statecontract.cpp` (+ `.h`) |
| Artifacts cross-referenced | `docs/artifacts/intro-alpha-analysis.md`, `docs/artifacts/intro-shadows-analysis.md` |

Verification tags, same convention as `docs/reports/rage-parity-matrix.md`:
**[V-IV]** verified in the GTA IV FusionShaders metadata, **[V-PROJ]** verified in this
project's source, **[INF]** inference (state is not in the metadata).

---

## TL;DR

- RAGE pins only **16 of its 43** named state slots across **1689 passes**; **789
  passes (46.7%) pin nothing** and inherit the engine's base block. The metadata is an
  *exception list*, not a complete state model. [V-IV]
- The pins that exist are highly clustered: alpha test (637), alpha blend (645), cull
  (242), colour-write masks (243 across RT0-3), zwrite (128), ztest (108), alpha ref
  (122, **always 100**), stencil enable/ref (17/10), blend op (26, always ADD). [V-IV]
- RAGE never pins `ALPHAFUNC`, stencil ops/masks, depth bias, separate-alpha or blend
  factors for ordinary materials - the engine and the material tables own those. Our
  contract instead owns `ALPHAFUNC` and the blend factors, and has **no per-RT
  colour-write and no depth-bias columns**. [V-PROJ]
- Biggest mismatches: (1) our shadow-decal profile depth-tests `LESSEQUAL` with alpha
  test on, while RAGE composites shadows with `ZFUNC=ALWAYS` and no alpha test;
  (2) our alpha pin forces "alpha test ON, blend OFF" while RAGE runs AT+blend
  together or both off; (3) no additive-sprite profile with ztest OFF; (4) no per-RT
  colour-write; (5) cull convention `CCW` in the profile table vs `CW` in the world
  baseline. [V-IV]/[V-PROJ]
- Corrections C1-C3 in §7 map directly onto the two artifact docs (black shadow
  slabs, vehicle shadow skirt, missing ground shadows, sprite squares/cones).

---

## 1. Method

### 1.1 Encoding

Each `.fxc.xml` is an exported effect: shader lists, constant tables, and a
`<Techniques>` block. Every technique has passes, and a pass may carry a
`<Params>` list. Each item is one render-state override:

```xml
<Item>
    <Type value="21" />   <!-- slot index into Render_States.txt -->
    <Value value="15" />  <!-- D3D9 value (0xF) -->
</Item>
```

`Render_States.txt` is the 0-based slot table (`D3DRS_ZENABLE ; 0` ...). Three
independent cross-checks confirm the mapping [V-IV]:

1. `gta_default/deferred_draw` pins slot 21=15 and nothing else -
   `D3DRS_COLORWRITEENABLE2` on, i.e. the third MRT of the G-buffer.
2. 68 of the 70 `wd_draw` passes pin slot 10=0 and slot 3=0 -
   `D3DRS_ALPHABLENDENABLE`/`D3DRS_ALPHATESTENABLE` off for the opaque world pass
   (the two exceptions are `gta_diffuse_instance/wd_draw`, which pins nothing,
   and `gta_radar/wd_draw`, which carries the radar block).
3. `deferred_lighting/corona` p0 pins `SRCBLEND=ONE`, `DESTBLEND=ONE`, `ZENABLE=0`,
   `ZWRITEENABLE=0`, `STENCILENABLE=0` - the canonical additive corona block.

### 1.2 Caveats that bound every claim below

- **Absence of a pin is not "D3D default".** The runtime base block (per draw
  bucket) and per-material blend factors live in the exe, not in this dump. A
  technique that pins nothing may still be blended, alpha-tested or depth-tested.
  The matrix is authoritative for *explicit pins* only. [V-IV]
- `ShaderManager.xml` is the material-class table (`drawBucket`, `skinned`,
  `vertexFormat`, `effectSize`). Buckets are per shader *variant*, and several
  variants share one effect (`gta_default.sps`, `gta_alpha.sps`, `gta_decal.sps`,
  `gta_cutout.sps` all name effect `gta_default` with buckets 0/1/2/3), so a
  bucket is not a property of an effect. [V-IV]
- The seven `0FFFFFFFFh` rows (28, 32-34, 40-42) are placeholders, not states.
- Shader bodies (`.asm`) were consulted only to confirm the stipple/texkill alpha
  model (§6.3); states are purely from the metadata.

Totals parsed [V-IV]: **103 effects, 1609 techniques, 1689 passes, 61 distinct
state blocks**.

---

## 2. RAGE's state vocabulary

Only 16 of the 43 slots are ever pinned. Values are D3D9 enum values.

| Slot | State | Pins | Observed values |
|---|---|---|---|
| 0 | `ZENABLE` | 108 | 0 (66), 1 (42) |
| 2 | `ZWRITEENABLE` | 128 | 0 (106), 1 (22) |
| 3 | `ALPHATESTENABLE` | 637 | 0 (479), 1 (158) |
| 4 | `SRCBLEND` | 99 | ONE=2 (17), SRCALPHA=5 (82) |
| 5 | `DESTBLEND` | 99 | ONE=2 (41), INVSRCALPHA=6 (58) |
| 6 | `CULLMODE` | 242 | NONE=1 (99), CW=2 (113), CCW=3 (30) |
| 7 | `ZFUNC` | 34 | GREATER=5 (18), ALWAYS=8 (16) |
| 8 | `ALPHAREF` | 122 | 100 (122) - 0.392 in 0..255 |
| 10 | `ALPHABLENDENABLE` | 645 | 0 (444), 1 (201) |
| 11 | `STENCILENABLE` | 17 | 0 (17) |
| 16 | `STENCILREF` | 10 | 3 (7), 4 (3) |
| 19 | `COLORWRITEENABLE` | 46 | 0 (8), 7 (38) |
| 20 | `COLORWRITEENABLE1` | 46 | 0 (8), 7 (38) |
| 21 | `COLORWRITEENABLE2` | 105 | 0 (4), 3 (28), 4 (4), 7 (4), 15 (65) |
| 22 | `COLORWRITEENABLE3` | 46 | 15 (46) |
| 23 | `BLENDOP` | 26 | ADD=1 (26) |

Never pinned (27 slots): `FILLMODE`, `ALPHAFUNC`, `STENCILFAIL`, `STENCILZFAIL`,
`STENCILPASS`, `STENCILFUNC`, `STENCILMASK`, `STENCILWRITEMASK`, `BLENDOPALPHA`,
`SEPARATEALPHABLENDENABLE`, `SRCBLENDALPHA`, `DESTBLENDALPHA`,
`SLOPESCALEDEPTHBIAS`, `DEPTHBIAS`, `BLENDFACTOR`, `TWOSIDEDSTENCILMODE`, the four
CCW stencil slots and the placeholders.

Reading of the vocabulary [INF]: `ALPHAFUNC`, the stencil *operations*, masks and
depth bias are engine-owned per pass; the technique only flips enables and
material-class values. `ALPHAREF=100` is the only non-boolean material value RAGE
bakes into techniques.

---

## 3. The matrix

### 3.1 Coverage

| Family | Effects | Techniques | Passes |
|---|---|---|---|
| World materials (`gta_*` minus the groups below; includes `gta_im` and `gta_radar`, listed in §3.2) | 38 | 751 | 758 |
| Vehicles (`gta_vehicle_*`) | 18 | 338 | 338 |
| Glass (`gta_glass*`) | 6 | 132 | 132 |
| Decals (`gta_decal*`) | 5 | 114 | 114 |
| PostFX / 2D (`cascade*`, `rage_*`) | 8 | 51 | 81 |
| Peds + hair | 7 | 77 | 79 |
| Particles (`gpuptfx_*`, `rmptfx_*`, `gta_rmptfx_*`) | 9 | 61 | 61 |
| Deferred lighting | 1 | 19 | 56 |
| Sky + clouds | 3 | 28 | 28 |
| Shadow maps + blit | 3 | 19 | 19 |
| Trees | 2 | 16 | 18 |
| Water + mirror | 3 | 3 | 5 |
| **Total** | **103** | **1609** | **1689** |

### 3.2 World materials

| State block | Passes | Techniques |
|---|---|---|
| (no pins) | 443 | all `gta_*` world effects - `draw`, `drawskinned`, `unlit_*`, `deferred_*`, `deferredalphaclip_*`, `lightweight*`, `reflection_draw`, `paraboloid_draw`, `imposter*` variants |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 135 | most `gta_*` world effects - `wd_draw`, `wd_drawskinned`, `wd_masked_draw`, `wd_masked_drawskinned` (68/70 `wd_draw` passes, §1.1) |
| `COLORWRITEENABLE2=15` | 42 | `deferred_draw`/`deferred_drawskinned` of the opaque world effects: `gta_default`, `gta_normal*`, `gta_spec*`, `gta_reflect*`, `gta_emissive*`, `gta_parallax*`, `gta_cubemap_reflect`, ... |
| `CULLMODE=2` | 30 | `draw_inst` of every world effect |
| `SRCBLEND=5 DESTBLEND=6 CULLMODE=2` | 30 | `unlit_draw_inst` of every world effect |
| `COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=3 COLORWRITEENABLE3=15` | 24 | `gta_normal_decal`, `gta_normal_reflect_decal`, `gta_normal_spec_decal`, `gta_normal_spec_reflect_decal`, `gta_projtex`, `gta_projtex_steep` (`deferred_*` + `deferredalphaclip_*`) |
| `SRCBLEND=5 DESTBLEND=2` | 16 | `gta_emissivenight`, `gta_emissivestrong`, `gta_normal_spec_reflect_emissive*` - `unlit_draw(skinned)`, `paraboloid_draw(skinned)` |
| `ALPHABLENDENABLE=1` | 9 | `gta_terrain_va_{2,3,4}lyr/draw` |
| `ZENABLE=1 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=5 DESTBLEND=6 CULLMODE=1 ALPHABLENDENABLE=1 BLENDOP=1` | 8 | all eight `gta_radar` techniques |
| `SRCBLEND=5 DESTBLEND=6` | 4 | `gta_emissive/unlit_draw(skinned)`, `paraboloid_draw(skinned)` |
| `ZWRITEENABLE=0` | 4 | `gta_wire/draw`, `unlit_draw`, `lightweight0_draw`, `lightweight4_draw` |
| `STENCILREF=4 COLORWRITEENABLE2=15` | 3 | `gta_terrain_va_{2,3,4}lyr/deferred_draw` |
| `ALPHABLENDENABLE=0` | 2 | `gta_diffuse_instance/unlit_draw(skinned)` |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=1` | 2 | `gta_grass/deferred_draw`, `deferredalphaclip_draw` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 2 | `gta_im/Copy`, `BlitTransparentEdgeBlur` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=1` | 2 | `gta_im/CopyTransparent`, `CopyTransparentEdgeBlur` |
| `ZWRITEENABLE=0 CULLMODE=2` | 1 | `gta_wire/draw_inst` |
| `ZWRITEENABLE=0 SRCBLEND=5 DESTBLEND=6 CULLMODE=2` | 1 | `gta_wire/unlit_draw_inst` |

Key shape: the world G-buffer pass (`deferred_*`) pins **almost nothing** - cutout
is done by the pixel shader (stipple + `texkill`, see §6.3) - while the `wd_*`
passes explicitly pin blend and alpha test **off**. Blending is only pinned on
`unlit_*`/`paraboloid_*`/instanced paths, never on `draw`/`deferred_draw`.

### 3.3 Vehicles (18 effects, 338 passes)

| State block | Passes | Techniques |
|---|---|---|
| (no pins) | 108 | `deferred_draw`, `unlit_draw(skinned)`, `reflection_draw(skinned)`, `blitr2vb`, ... |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 104 | `wd_draw`, `wd_drawskinned`, `wd_masked_draw`, `wd_local_draw`, `wd_local_masked_draw` (+skinned) of 13 effects |
| `ALPHATESTENABLE=1 ALPHABLENDENABLE=1` | 54 | `draw`, `lightweight0_draw`, `lightweight4_draw` of 18 effects |
| `ALPHATESTENABLE=1 ALPHAREF=100 ALPHABLENDENABLE=1` | 54 | `drawskinned`, `lightweight0_drawskinned`, `lightweight4_drawskinned` of 18 effects |
| `ALPHATESTENABLE=0 ALPHAREF=100 ALPHABLENDENABLE=0` | 18 | `deferred_drawskinned` of 18 effects |

Two things stand out [V-IV]:

- The forward vehicle pass runs **alpha test and alpha blending enabled at the
  same time**, with no blend factors pinned (the material supplies them) and
  `ALPHAREF=100` only on the *skinned* variant.
- `deferred_drawskinned` explicitly **disables** alpha test while leaving
  `ALPHAREF=100` set - evidence that ref is a persistent material value,
  independent of the enable bit.
- `gta_vehicle_vehglass` (bucket 1) has no blend pins anywhere - glass is a
  normal bucket-classified material, not a special transparent pass.

### 3.4 Peds + hair

| State block | Passes | Techniques |
|---|---|---|
| `ALPHATESTENABLE=1 ALPHAREF=100 ALPHABLENDENABLE=1` | 48 | `gta_ped`, `gta_ped_reflect`, `gta_ped_skin`, `gta_ped_skin_blendshape`, `gta_hair_sorted_alpha*` - `draw`, `unlit_draw`, `lightweight*` |
| `ALPHATESTENABLE=0 CULLMODE=2 ALPHABLENDENABLE=0` | 12 | `wd_draw(skinned)` of all six ped/hair effects |
| `COLORWRITEENABLE2=15` | 8 | `deferred_draw(skinned)` of `gta_ped*` |
| (no pins) | 5 | `gta_hair_sorted_alpha_exp/deferred_draw(skinned)`, `gta_ped_face/faceblend` |
| `ZWRITEENABLE=1 ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 2 | `gta_hair_sorted_alpha/draw(skinned)` |
| `ALPHATESTENABLE=1 ALPHAREF=100 ALPHABLENDENABLE=0` | 2 | `gta_ped_skin_blendshape/deferredbs_draw(skinned)` |
| `ZWRITEENABLE=1 COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=15 COLORWRITEENABLE3=15` | 1 | `gta_hair_sorted_alpha/deferred_draw` |
| `ZWRITEENABLE=1 CULLMODE=1 COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=15 COLORWRITEENABLE3=15` | 1 | `gta_hair_sorted_alpha/deferred_drawskinned` |

Ped/hair `wd_draw` pins cull **CW** (`CULLMODE=2`), unlike the world default.

### 3.5 Trees (2 effects, 18 passes)

| State block | Passes | Techniques |
|---|---|---|
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 8 | `deferredalphaclip_draw`, `imposter_draw`, `wd_draw`, `wd_masked_draw` |
| (no pins) | 4 | `draw`, `impostershadow_draw` |
| `ALPHATESTENABLE=0 CULLMODE=3 ALPHABLENDENABLE=0 STENCILREF=3 COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=15 COLORWRITEENABLE3=15` | 2 | `deferred_draw` pass 0 |
| `ALPHATESTENABLE=0 CULLMODE=2 ALPHABLENDENABLE=0 STENCILREF=3 COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=15 COLORWRITEENABLE3=15` | 2 | `deferred_draw` pass 1 |
| `ALPHATESTENABLE=0 CULLMODE=1` | 2 | `imposterdeferred_draw` |

Trees are the only world material that pins `STENCILREF` (3) and renders the
G-buffer **twice with opposite culling** (CCW then CW) - the two-sided foliage
idiom.

### 3.6 Decals (5 effects, 114 passes)

| State block | Passes | Techniques |
|---|---|---|
| (no pins) | 68 | all five effects (`draw`, `unlit_draw`, `deferred_draw`, `deferredalphaclip_draw`, ...) |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 20 | `wd_draw(skinned)`, `wd_masked_draw(skinned)` |
| `CULLMODE=2` | 5 | `draw_inst` |
| `SRCBLEND=5 DESTBLEND=6 CULLMODE=2` | 5 | `unlit_draw_inst` |
| `COLORWRITEENABLE=0 COLORWRITEENABLE1=0 COLORWRITEENABLE2=4 COLORWRITEENABLE3=15` | 4 | `gta_decal_amb_only` (`deferred_*` + `deferredalphaclip_*`) |
| `COLORWRITEENABLE=7 COLORWRITEENABLE1=0 COLORWRITEENABLE2=3 COLORWRITEENABLE3=15` | 4 | `gta_decal_dirt` |
| `ZWRITEENABLE=1 COLORWRITEENABLE=7 COLORWRITEENABLE1=7 COLORWRITEENABLE2=7 COLORWRITEENABLE3=15` | 4 | `gta_decal_glue` |
| `COLORWRITEENABLE=0 COLORWRITEENABLE1=7 COLORWRITEENABLE2=0 COLORWRITEENABLE3=15` | 4 | `gta_decal_normal_only` |

Decals are the strongest evidence that RAGE's state model is MRT-channel based:
each decal class writes a different subset of the four G-buffer targets.

### 3.7 Glass (6 effects, 132 passes)

| State block | Passes | Techniques |
|---|---|---|
| (no pins) | 84 | `draw`, `deferred_*`, `unlit_*`, `paraboloid_draw`, `reflection_draw`, ... |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 24 | `wd_draw(skinned)`, `wd_masked_draw(skinned)` |
| `SRCBLEND=5 DESTBLEND=2` | 8 | `gta_glass_emissive*`, `gta_glass_emissivenight*` - `unlit_draw(skinned)`, `paraboloid_draw(skinned)` |
| `CULLMODE=2` | 6 | `draw_inst` |
| `SRCBLEND=5 DESTBLEND=6 CULLMODE=2` | 6 | `unlit_draw_inst` |
| `COLORWRITEENABLE2=15` | 4 | `gta_glass_emissive*` `deferred_draw(skinned)` |

Glass is bucket-1 but has **no blend state of its own** in the G-buffer - it is
written opaque into the G-buffer and lit deferred, like any other surface. Only
the emissive night variants pin additive (`SRCALPHA/ONE`).

### 3.8 Water, mirror, sky

| State block | Passes | Techniques |
|---|---|---|
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=1` | 3 | `mirror/mirror`, `water/water` p0-p1 |
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 1 | `water/water` p2 |
| (no pins) | 1 | `waterTex/waterTex` |
| `ZENABLE=1 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 6 | `{gta,rage}_atmoscatt_clouds/draw`, `unlit_draw`, `dpskyfront_draw` |
| `ZENABLE=0 ZWRITEENABLE=1 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 6 | `{gta,rage}_atmoscatt_clouds/drawMiniMe`, `FastblurMiniMe`, `blurMiniMe` |
| `ZENABLE=1 ZWRITEENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 4 | `{gta,rage}_atmoscatt_clouds/dpskyback_draw`, `paraboloid_draw` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=2 DESTBLEND=2 CULLMODE=1 ALPHABLENDENABLE=1 BLENDOP=1` | 2 | `{gta,rage}_atmoscatt_clouds/draw_sunonly` |
| (no pins) | 10 | `{gta,rage}_atmoscatt_clouds/draw_withmoon`, `draw_withstarfield*`, `draw_stencil`, `rage_bink/*` |

Water is cull-**NONE**, alpha-blended for the first two passes, opaque for the
third. The moon/starfield/stencil cloud passes pin nothing (engine state). The
cloud blur passes are the only world passes that pin `ZWRITEENABLE=1` with
`ZENABLE=0`.

### 3.9 Shadow maps + shadow blit

| State block | Passes | Techniques |
|---|---|---|
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 8 | `shadowZ/{wd_draw, wd_drawskinned, unlit_draw, unlit_drawskinned}`, `shadowZDir/{wd_draw, wd_drawskinned, wd_masked_draw, wd_masked_drawskinned}` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 7 | `shadowSmartBlit/{clearf, dithergen, warpcascade, blitshaft, sh2mm, mm2mm, mm2mmb}` |
| `ZWRITEENABLE=1 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 2 | `shadowSmartBlit/rewarp`, `processfaceted` |
| `ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=0` | 1 | `shadowSmartBlit/shadblit` |
| `ZENABLE=1 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=0` | 1 | `shadowSmartBlit/stencilmask` |

The shadow pipeline is split cleanly [V-IV]: depth-only renders with no blend and
no alpha test (`shadowZ*`), then a full-screen composite family with z off/always,
zwrite off, cull none, blend off and alpha test off (`shadowSmartBlit/*`).
`shadblit` and `stencilmask` keep ztest enabled but pin `ZFUNC=ALWAYS`.
No stencil ops are pinned anywhere in this family.

### 3.10 Deferred lighting (1 effect, 19 techniques, 56 passes)

| State block | Passes | Techniques |
|---|---|---|
| `ZENABLE=1 ZWRITEENABLE=0 CULLMODE=3 ZFUNC=5` | 13 | `lightVolume*`, `fillerVolume*`, `ambientScaleVolume` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=2 DESTBLEND=2 CULLMODE=2 ALPHABLENDENABLE=1 STENCILENABLE=0 BLENDOP=1` | 7 | `lightShafts` p0-p5, `corona` p0 |
| `... CULLMODE=3 ...` (same, CCW) | 6 | `lightShafts` p6-p11 |
| `ZENABLE=0 ZWRITEENABLE=0 CULLMODE=3 ZFUNC=5` | 5 | `fillerVolumePoint` p0-p2, `debugVolumePoint` p0-p1 |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 4 | `lightShadowDirectional` p0-p1, `lightNoDirectional` p0-p1 |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=0` | 4 | `gbufferDepthCopy` p0-p2, `refMipBlur` p0 |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8` | 4 | `gbufferDepthCopy` p5-p8 |
| `ZENABLE=1 ZWRITEENABLE=0 CULLMODE=3` | 2 | `stencilVolumePoint` p0, p2 |
| `ZENABLE=1 ZWRITEENABLE=0 CULLMODE=1` | 2 | `stencilVolumePoint` p1, p3 |
| `ZENABLE=1 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=2 DESTBLEND=2 CULLMODE=2 ALPHABLENDENABLE=1 STENCILENABLE=0 BLENDOP=1` | 2 | `corona` p1, `paraboloid_corona` |
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 2 | `gbufferDepthCopy` p3-p4 |
| `ZENABLE=1 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=2 ALPHABLENDENABLE=0 STENCILENABLE=0` | 1 | `brightlight` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=5 DESTBLEND=6 CULLMODE=2 ALPHABLENDENABLE=1 STENCILENABLE=0 BLENDOP=1` | 1 | `smokeBoard` |
| `ZENABLE=1 ZWRITEENABLE=0` | 1 | `waterFx` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=0` | 1 | `gbufferDepthCopy` p9 (duplicated AT pin in the XML) |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=5 DESTBLEND=6 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=1` | 1 | `refMipBlur` p1 |

This is the only family that uses `ZFUNC=GREATER` (the classic back-face light
volume test) and the only one that pins `STENCILENABLE` (always to 0). The
`stencilVolumePoint` passes pin cull CCW then NONE, ztest on and zwrite off - the
z-fail stencil volume idiom. The stencil func/ops themselves are never in the
metadata (engine-owned) [V-IV].

### 3.11 PostFX, 2D, particles

| State block | Passes | Techniques |
|---|---|---|
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 35 | `rage_postfx` all 28 passes, `rage_default` wd_*, `cascadeGen`, `rage_im/CopyDepth` |
| (no pins) | 19 + 47 | `rage_default` (14), `rage_im` (5); all `gpuptfx_update`, most `rmptfx_*`/`gta_rmptfx_*` material passes |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 11 | `cascadeConvert/convert`, `rage_fastmipmap/*`, `rage_im/Copy`, `rage_perlinnoise/*` |
| `ZWRITEENABLE=1 ALPHATESTENABLE=0 CULLMODE=1 ZFUNC=8 ALPHABLENDENABLE=0` | 4 | `cascadeConvert/convert` p1-p3, `blit` |
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0 STENCILREF=3` | 3 | `rage_billboard_nobump/{draw, deferred_draw, deferredalphaclip_draw}` |
| `ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 3 | `rage_billboard_nobump/wd_draw`, `wd_masked_draw`, `blit_average` |
| `COLORWRITEENABLE2=15` | 2 | `rage_default/deferred_draw(skinned)` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=1` | 2 | `rage_im/CopyTransparent`, `CopyTransparentEdgeBlur` |
| `CULLMODE=2` | 1 + 1 | `rage_default/draw_inst`, `gta_rmptfx_mesh/draw_inst` |
| `SRCBLEND=5 DESTBLEND=6 CULLMODE=2` | 1 + 1 | `rage_default/unlit_draw_inst`, `gta_rmptfx_mesh/unlit_draw_inst` |
| `CULLMODE=1` | 5 | `gpuptfx_simplerender/draw_Rain*`, `gta_rmptfx_gpurender/draw_Rain*` |
| `ZENABLE=1 ZWRITEENABLE=1 ALPHATESTENABLE=0 CULLMODE=3 ALPHABLENDENABLE=0` | 2 | `rmptfx_collision/draw(skinned)` |
| `ALPHATESTENABLE=0 ALPHABLENDENABLE=0` | 4 | `gta_rmptfx_mesh/wd_*` |
| `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 CULLMODE=1 ALPHABLENDENABLE=0` | 1 | `rmptfx_collision/CopyRT` |

`rage_postfx`'s 28 passes pin only "blend off, alpha test off" - everything else
is engine state. Particle material passes pin almost nothing: RAGE particles
take their blend state from the material, not the technique.

### 3.12 Observations from the matrix

1. **Opaque G-buffer passes are deliberately stateless**: `draw`/`deferred_*`
   pin nothing except MRT masks; cutout is shader-side. [V-IV]
2. **`wd_*` passes are the "explicit opaque" variant**: blend and alpha test are
   forced off on all 59 world effects. [V-IV]
3. **Forward alpha is AT+blend together**, ref 100, factors material-owned.
   [V-IV]
4. **Every composite/blit pass that pins z uses z off or `ZFUNC=ALWAYS` with
   zwrite off and cull none, and blend plus alpha test pinned off**
   (`rage_postfx`, `shadowSmartBlit`, `gta_im`/`rage_im` Copy paths). [V-IV]
5. **Stencil is engine-owned**: the metadata only disables it for 2D passes and
   sets refs per material class (trees 3, terrain 4, billboards 3). [V-IV]
6. **No pass in the dump ever pins `ALPHAFUNC`, stencil ops, depth bias, or a
   non-ADD blend op.** [V-IV]

---

## 4. Our canonical profiles

`statecontract.cpp:128-207` (`kScProfile`), 13 profiles x 14 base columns
(`ScState`, `statecontract.h:49-91`). Columns: BlendEnable, SrcBlend, DestBlend,
ZWrite, ZEnable, ZFunc, AlphaFunc, AlphaRef, AlphaTestEnable, BlendOp, SepAlpha,
ColorWrite (RT0 only), Cull, Fog.

| Profile | Blend (en/src/dst) | Z (write/test/func) | Alpha test (en/func/ref) | Cull | Other |
|---|---|---|---|---|---|
| `SP_Opaque` | off / ONE / ZERO | on / on / LESSEQUAL | off / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_Cutout` | off / ONE / ZERO | on / on / LESSEQUAL | **on** / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_Faded` | on / SRCALPHA / INVSRCALPHA | **off** / on / LESSEQUAL | off / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_AdditiveGlow` | on / ONE / ONE | off / **on** / LESSEQUAL | off / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_ScreenCopy` | on / SRCALPHA / INVSRCALPHA | off / off / ALWAYS | off / GREATEREQUAL / 1 | NONE | CW=ALL, ADD, Fog off |
| `SP_FontHUD` | on / SRCALPHA / INVSRCALPHA | off / off / ALWAYS | off / GREATEREQUAL / 1 | NONE | CW=ALL, ADD, Fog off |
| `SP_MenuWorld` | off / ONE / ZERO | on / on / LESSEQUAL | off / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_RadarAuthored` | on / SRCALPHA / INVSRCALPHA | off / off / ALWAYS | off / GREATEREQUAL / 1 | NONE | CW=ALL, ADD, Fog off |
| `SP_WaterDepth` | off / ONE / ZERO | on / on / LESSEQUAL | off / GREATEREQUAL / 1 | NONE | CW=ALL, ADD, Fog on |
| `SP_PedSkinOpaque` | off / ONE / ZERO | on / on / LESSEQUAL | **on** / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |
| `SP_ShadowDecal` | on / SRCALPHA / INVSRCALPHA | off / **on / LESSEQUAL** | **on** / GREATEREQUAL / **0** | CCW | CW=ALL, ADD, Fog off |
| `SP_FullscreenPass` | off / ONE / ZERO | off / off / ALWAYS | off / GREATEREQUAL / 1 | NONE | CW=ALL, ADD, Fog off |
| `SP_Multiply` | on / ZERO / SRCCOLOR | on / on / LESSEQUAL | off / GREATEREQUAL / 1 | CCW | CW=ALL, ADD, Fog on |

Plus the pipe-level policies [V-PROJ]:

| Policy | Where | Effect |
|---|---|---|
| `pipeEnterAlphaMode` | `pipelinecommon.cpp:1806-1980` | Forces blend pair SRCALPHA/INVSRCALPHA, `BLENDOP=ADD`, `ALPHABLENDENABLE=FALSE`, alpha ref 0->1 bump, `ALPHAFUNC` from the rw cache, `ALPHATESTENABLE=TRUE`, separate alpha off, `COLORWRITEENABLE=ALL` |
| `pipeExitAlphaMode` | `pipelinecommon.cpp:1982-2047` | Restores the captured tuple, but **always leaves `ALPHATESTENABLE=TRUE`** (`:2023-2026`) |
| `pipeForceCullMode` | `pipelinecommon.cpp:1570-1597` | Accepts only NONE or BACK; everything else becomes BACK (`D3DCULL_CW`) |
| `pipeApplyWorldBaseline` | `pipelinecommon.cpp:2131-2192` | Per frame: blend off, SRCALPHA/INVSRCALPHA, ADD, ZWrite/ZTest on, `ZFUNC=LESSEQUAL`, **cull CW**, `ALPHATESTENABLE=TRUE`, colour write ALL |

---

## 5. Diff table

Verdicts: **same** (state exists on both sides with compatible semantics),
**different** (both model it, policy disagrees), **partial** (we model a subset),
**missing** (RAGE uses it, we do not model it at all), **n/a** (RAGE engine-owned,
nothing to diff).

| State | RAGE evidence [V-IV] | Ours [V-PROJ] | Verdict |
|---|---|---|---|
| `ZENABLE` | 108 pins: off for all 2D/blit/waterFx/corona-p0/lightShafts; on for light volumes, cloud draws, radar, collision, stencil mask | `SC_ZEnable` in all 13 profiles; baseline forces on (`:2165`, `:2186`) | **same** (capability), different defaults |
| `ZWRITEENABLE` | 106 off / 22 on; off everywhere except shadow depth, decal glue, hair, cascade convert, collision, shadow blit | `SC_ZWrite`; baseline on; off in 7 profiles | **same** |
| `ZFUNC` | only GREATER=5 (18, light volumes) and ALWAYS=8 (16, blits/depth copy) are pinned; LESSEQUAL never pinned | `SC_ZFunc`; LESSEQUAL/ALWAYS only, no GREATER profile | **partial** |
| `ALPHATESTENABLE` | 158 on (ped/vehicle/hair forward), 479 off (`wd_*`, G-buffer) | `SC_AlphaTestEnable`; enter and exit force TRUE; only `SP_Opaque`/`SP_ShadowDecal` carry their own | **different** (global pin vs per-pass) |
| `ALPHAREF` | 122 pins, all 100 | `SC_AlphaRef`; 0->1 bump at enter (`:1925-1928`); profiles 0/1 | **different** value model |
| `ALPHAFUNC` | never pinned (engine-owned) | `SC_AlphaFunc`, profiles GREATEREQUAL | **n/a** |
| `SRCBLEND`/`DESTBLEND` | 3 pairs pinned: (SRCALPHA, INVSRCALPHA) 58, (ONE, ONE) 17, (SRCALPHA, ONE) 24 | 4 pairs in profiles: (ONE,ZERO), (SRCALPHA,INVSRCALPHA), (ONE,ONE), (ZERO,SRCCOLOR) | **partial** - the (SRCALPHA, ONE) soft-additive pair is missing |
| `ALPHABLENDENABLE` | 645 pins (201 on / 444 off) | `SC_BlendEnable` | **same** |
| `BLENDOP` | 26 pins, all ADD | `SC_BlendOp`, all ADD | **same** |
| `SEPARATEALPHABLENDENABLE`, `SRCBLENDALPHA`, `DESTBLENDALPHA`, `BLENDOPALPHA` | never pinned | not profile columns; forced FALSE/SRCALPHA/INVSRCALPHA/ADD on entry (`:1943-1953`) | **n/a** |
| `CULLMODE` | 242 pins: NONE 99, CW 113, CCW 30 | `SC_Cull`; profiles NONE/CCW; baseline pins CW; `pipeForceCullMode` clamps FRONT to BACK | **different** convention (see C7) |
| `STENCILENABLE` | 17 pins, all 0 | extended block, capture/restore only, no profile | **partial** |
| `STENCILREF` | 10 pins: trees 3, terrain 4, billboard 3 | extended block, capture/restore only | **missing** from profiles |
| `STENCILFUNC/MASK/WRITEMASK/FAIL/ZFAIL/PASS`, CCW ops | never pinned (engine-owned) | extended block, captured by `shadowContract` | **n/a** |
| `COLORWRITEENABLE` (RT0) | 46 pins: 0 (8), 7 (38) | `SC_ColorWrite`; every profile = ALL; entry forces ALL (`:1947`) | **partial** |
| `COLORWRITEENABLE1/2/3` | 46 / 105 / 46 pins | **not modelled** | **missing** |
| `DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` | in the vocabulary (slots 29-30), never pinned in techniques | not in `ScState` | **missing** |
| `FOGENABLE` | never pinned | `SC_FogEnable` in profiles | **n/a** |
| `SHADEMODE`, `TEXTURERASTER` | never pinned | extended block, capture/restore | **n/a** |
| `FILLMODE`, `BLENDFACTOR` | never pinned | not modelled | **n/a** |

---

## 6. Cross-reference: RAGE pass states vs the artifact docs

### 6.1 Shadow artifacts (`intro-shadows-analysis.md`)

| Artifact | Mechanism in the doc | RAGE state evidence | What it changes |
|---|---|---|---|
| #1 black slabs (~20/55 shots) | Shadow volume painted into the colour pass; stencil ineffective; contract off | `deferred_lighting/stencilVolumePoint`: ZENABLE=1, **ZWRITEENABLE=0**, cull CCW then NONE; `lightVolumePoint`: ZFUNC=GREATER, ZWRITE=0; shadow-map family renders depth-only with AT=0, ABL=0 | The volume fill must be a depth-tested, depth-nonwriting, blend-off, alpha-test-off pass. Our contract has no such profile at all (§5). |
| #2 vehicle shadow skirt | Shadow decal drawn around/at car depth, blended solid black | `shadowSmartBlit/*`: z off or `ZFUNC=ALWAYS`, zwrite off, cull none, AT off; `shadowZ*`: depth-only, no blend | The composite must not be depth-tested against the receiver, and the depth render must be separated from the composite. Our `SP_ShadowDecal` is a single blended, depth-tested, alpha-tested decal. |
| #3 missing ground shadows | Decal rejected entirely | same | `ZFUNC=ALWAYS` removes the depth-test rejection; `SP_ShadowDecal`'s alpha test with ref 0 is a second rejection mechanism if a ref leaks. |
| #4 hard-edged black blobs | Opaque shadow texture or lost blend | `shadowSmartBlit/dithergen` exists: RAGE dithers the shadow edge; state block is z off/zwrite off/AT off/ABL off | State alone does not fix it: the edge softness is in the blit shaders (dither/PCF). The state fix is to stop alpha-testing the decal so its gradient is not binarised. |
| #5 acne / V marks | low z-offset / bias | RAGE vocabulary has `DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` (slots 29-30) but techniques leave them to the engine; no values in the dump | We cannot copy a bias value; we can add the columns to the contract so the shadow profile can own them. |

### 6.2 Alpha artifacts (`intro-alpha-analysis.md`)

| Artifact | Mechanism in the doc | RAGE state evidence | What it changes |
|---|---|---|---|
| #1 sprite/corona squares and cones (#14, #20, #22, #23, #26, #32) | Effects sprites inherit the pinned blend from the PBR alpha pin | `deferred_lighting/corona` p0: `ZENABLE=0 ZWRITEENABLE=0 ALPHATESTENABLE=0 SRCBLEND=ONE DESTBLEND=ONE CULLMODE=CW STENCILENABLE=0 BLENDOP=ADD`; `lightShafts` p0-p11 same with cull CCW/CW; `draw_sunonly` ONE/ONE | A sprite profile with ztest **off**, zwrite off, additive pair, AT off, stencil off. Our `SP_AdditiveGlow` keeps ztest on and cull CCW; `coronaShield.cpp` only reads Blend/ZWrite/BlendOp from it, never ZEnable. |
| #2 vehicle body/glass transparency (#5, #6, #13, #24, #27, #28) | Vertex-alpha decision + glass classification + dual-pass gate | Vehicle `draw(skinned)` = AT on + blend on + ref 100; `wd_*` = both off; glass has no blend pins - G-buffer opaque. | The opaque body pass should not be blended; cutouts belong to AT/ref (or PS-side), and glass belongs to the opaque G-buffer class, not to a translucent forward pass. |
| #3 night near-black frames | not alpha (darkness lane) | - | - |
| #5 light-card cone colour (#12 white shaft, #32 blue cone) | cone cards get the pinned blend instead of their additive material pair | `corona`/`lightShafts` blocks above | Same as #1. |
| HUD (#32, #33 fine) | - | `gta_radar` is fully explicit: blend SRCALPHA/INVSRCALPHA, ztest on, zwrite off, cull none | Our `SP_RadarAuthored` matches the blend, differs on ztest (we disable it). |

### 6.3 The alpha mechanism RAGE actually uses

The `.asm` next to the XML shows the G-buffer cutout is **stipple + `texkill`**,
not D3D alpha test: `gta_defaultPS3.asm` ("added stippled transparency + stipple
mask"), `PS5`/`PS6` ("simplified transparency code", `texkill r20`, `StippleTexture
s10`). This explains why `wd_*` techniques can pin `ALPHATESTENABLE=0` and still be
cutouts, and why `deferredalphaclip_*` pins nothing at all. [V-IV]

---

## 7. Top 10 profile corrections

Ordered by evidence strength x artifact impact. Each names the exact target and
what would falsify it.

**C1 - `SP_ShadowDecal`: composite without depth rejection or alpha test.**
Set `ZFunc = ALWAYS` (keep `ZEnable`), `AlphaTestEnable = FALSE`, `AlphaRef = 1`,
`Cull = NONE`; keep blend SRCALPHA/INVSRCALPHA, `ZWrite = FALSE`, `BlendOp = ADD`,
`ColorWrite = ALL`.
Evidence: `shadowSmartBlit/shadblit` (`ZFUNC=8`, AT=0, ABL=0, CULL=1),
`stencilmask` (`ZENABLE=1 ZWRITEENABLE=0 ZFUNC=8`), `clearf/dithergen/...`
(z off, zwrite off, cull none) [V-IV]; ours `statecontract.cpp:189-194` [V-PROJ].
Artifacts: missing ground shadows (#3), hard-edged blobs (#4), and the depth half
of the vehicle skirt (#2). Caveat: `ALWAYS` is only safe while the decal geometry
is correctly projected to the receiver; if it is not, it will paint over the car
(#2). The durable fix is the depth/composite split in C2.
Falsified if: a capture with `shadowContractEnable=1` shows the decal still
rejected, or shows the skirt growing.

**C2 - Add `SP_ShadowDepth` and `SP_ShadowVolume` to the contract.**
`SP_ShadowDepth`: blend off, AT off, `ZWrite = TRUE`, `ZEnable = TRUE`,
`ZFunc = LESSEQUAL`, `ColorWrite = 0` [INF - a depth-only pass writes no colour,
but RAGE leaves colour write to the engine], cull as material.
`SP_ShadowVolume`: blend off, AT off, `ZWrite = FALSE`, `ZEnable = TRUE`,
`ZFunc = LESSEQUAL`, `ColorWrite = 0`, `Cull = NONE` (RAGE alternates CCW/NONE;
one profile cannot alternate, so NONE is the safe union).
Evidence: `shadowZ`/`shadowZDir` (`AT=0 ABL=0`, depth-only) and
`stencilVolumePoint` (`ZWRITEENABLE=0 ZENABLE=1`, cull 3 then 1) [V-IV]; our
extended stencil block exists but is never profiled (`statecontract.cpp:66-91`)
[V-PROJ]. Artifact: black slabs (#1) and the skirt's depth half (#2).

**C3 - `SP_AdditiveGlow`: sprites are a 2D additive pass.**
Set `ZEnable = FALSE` (keep `ZWrite = FALSE`), `AlphaTestEnable = FALSE`,
`Cull = NONE`; keep ONE/ONE, ADD.
Evidence: `deferred_lighting/corona` p0 (`ZENABLE=0 ZWRITEENABLE=0 AT=0 ONE/ONE`),
`lightShafts`, `draw_sunonly` [V-IV]; ours `statecontract.cpp:147-152` keeps
`ZEnable = TRUE LESSEQUAL` and cull CCW [V-PROJ]. Note `coronaShield.cpp:178-191`
currently reads only Blend/ZWrite/BlendOp from this profile, so the `ZEnable`
correction only takes effect if that call site also applies it.
Artifacts: tan/brown sprite squares, blue cone, white shaft (#1, #5).

**C4 - Alpha-test policy: restore the entry value, use a material ref.**
Stop forcing `ALPHATESTENABLE=TRUE` at exit (`pipelinecommon.cpp:2023-2026`);
restore the captured value, keeping the TRUE canonicalisation only when the raw
epoch shows an un-mirrored leftover. Let `ALPHAREF` come from the material
(RAGE's only value is 100) instead of the 0->1 bump.
Evidence: RAGE pins AT both ways and keeps `ALPHAREF=100` even when AT is off
(`gta_vehicle_*/deferred_drawskinned`) [V-IV]; our unconditional TRUE is a
deliberate mitigation documented at `:2015-2022` [V-PROJ].
Artifacts: vehicle decal squares (#2), glass (#2 row), any pass that should be
opaque-masked but inherits AT.
Risk: the mitigation exists for a real observed leak - keep the epoch-gated TRUE.

**C5 - Add the (SRCALPHA, ONE) blend pair.**
RAGE pins it 24x on emissive/night `unlit_draw`/`paraboloid_draw`
(`gta_emissivenight`, `gta_emissivestrong`, `gta_glass_emissive*`,
`gta_normal_spec_reflect_emissive*`) [V-IV]; our profile set has no soft-additive
pair [V-PROJ]. Artifacts: night glow blobs and light cards (#12, #15).

**C6 - Add an opaque-mask profile that survives the alpha pin.**
RAGE's `wd_masked_draw` pins AT=0 and ABL=0 in 58 passes and the mask is
shader-side (§6.3) [V-IV]. Our `SP_Opaque` is the closest profile (AT off,
blend off, zwrite on) but `pipeEnterAlphaMode`/`pipeExitAlphaMode` re-enable AT
around the draw. Route the cutout mask through a profile whose AT=0 survives exit
(or add a `keepAlphaTest` flag to the pin).
Artifacts: masked world geometry drawn opaque where the mask is stippled;
black-cutout pools.

**C7 - Reconcile the cull convention; keep NONE reversible.**
`statecontract.cpp` profiles use `D3DCULL_CCW`, while `pipelinecommon.cpp`
maps `D3DCULL_CCW -> rw CULLFRONT` (`:1477-1478`) and the world baseline pins
`D3DCULL_CW` (`:2175`, `:2188`). Under the tree's own mapping the profiles cull
front faces while the pipeline culls back. Pick one convention and document it;
`pipeForceCullMode` already preserves NONE, which matches RAGE's 99 NONE pins
(water, trees, imposters, blits, billboards, particles, radar, mirror) [V-IV].
Artifacts: tree/water/imposter rendering (double-sided materials), latent for
`SP_ShadowDecal` under the contract.

**C8 - Add per-RT colour-write to `ScState`.**
RAGE uses the full 4-target mask set (243 pins): decal classes write single
G-buffer channels (`gta_decal_normal_only`: RT0=0, RT1=7, RT2=0), projection
textures write `7/7/3/15`, trees write `7/7/15/15` [V-IV]. Ours has one
`SC_ColorWrite` column and forces it to ALL at every pin (`:1947`, `:2190`)
[V-PROJ]. Needed before any MRT path (mirror/reflection/decal) can share our
contract. Artifact impact: indirect today, structural for IV parity.

**C9 - Add `ZFUNC=GREATER` support.**
RAGE pins GREATER 18x for light volumes (`ZFUNC=5`, ztest on, zwrite off) [V-IV].
Our profiles only carry LESSEQUAL/ALWAYS [V-PROJ]; `pipeEnterAlphaMode` preserves
whatever the cache holds, but no profile or helper can request GREATER.
Needed for stencil light-volume parity (point lights, light shafts).

**C10 - Add depth-bias columns to the contract.**
`DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` are in RAGE's vocabulary (slots 29-30) but
techniques leave them to the engine, so the dump has no values [V-IV]. Our
`ScState` has no bias column, so the shadow profile cannot own the acne offset
[V-PROJ]. Artifact: acne/V marks (#5). This is a vocabulary gap, not a value port.

---

## 8. Appendix: per-effect index

`Tech` = techniques, `Pass` = passes. The last column is the **union** of pins
across all techniques: `k=v1/v2` means both values appear somewhere. Short names:
Z=ZENABLE, ZW=ZWRITEENABLE, AT=ALPHATESTENABLE, SRC/SRCBLEND, DST/DESTBLEND,
CULL/CULLMODE, ZF/ZFUNC, AREF/ALPHAREF, ABL/ALPHABLENDENABLE, STEN/STENCILENABLE,
SREF/STENCILREF, CW0-CW3/COLORWRITEENABLE0-3, OP/BLENDOP.

| Effect | Tech | Pass | Pinned states (union) |
|---|---|---|---|
| cascadeConvert | 2 | 5 | Z=0 ZW=0/1 AT=0 CULL=1 ZF=8 ABL=0 |
| cascadeGen | 2 | 2 | AT=0 ABL=0 |
| deferred_lighting | 19 | 56 | Z=0/1 ZW=0 AT=0 SRC=2/5 DST=2/6 CULL=1/2/3 ZF=5/8 ABL=0/1 STEN=0 OP=1 |
| gpuptfx_simplerender | 5 | 5 | CULL=1 |
| gpuptfx_update | 10 | 10 | none |
| gta_atmoscatt_clouds | 13 | 13 | Z=0/1 ZW=0/1 AT=0 SRC=2 DST=2 CULL=1 ABL=0/1 OP=1 |
| gta_cubemap_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_cutout_fence | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_decal_amb_only | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=0 CW1=0 CW2=4 CW3=15 |
| gta_decal_dirt | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=0 CW2=3 CW3=15 |
| gta_decal_glue | 22 | 22 | ZW=1 AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=7 CW3=15 |
| gta_decal_normal_only | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=0 CW1=7 CW2=0 CW3=15 |
| gta_default | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_diffuse_instance | 16 | 16 | AT=0 ABL=0 |
| gta_emissive | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_emissivenight | 24 | 24 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_emissivestrong | 24 | 24 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_glass | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_glass_emissive | 22 | 22 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_glass_emissivenight | 22 | 22 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_glass_normal_spec_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_glass_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_glass_spec | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_grass | 6 | 6 | AT=0 ABL=0/1 |
| gta_hair_sorted_alpha | 12 | 12 | ZW=1 AT=0/1 CULL=1/2 AREF=100 ABL=0/1 CW0=7 CW1=7 CW2=15 CW3=15 |
| gta_hair_sorted_alpha_exp | 12 | 14 | AT=0/1 CULL=2 AREF=100 ABL=0/1 |
| gta_im | 13 | 14 | Z=0 ZW=0 AT=0 CULL=1 ABL=0/1 |
| gta_normal | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_cubemap_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_decal | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_normal_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_reflect_alpha | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_normal_reflect_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_normal_spec | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_spec_cubemap_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_spec_decal | 24 | 24 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_normal_spec_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_normal_spec_reflect_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_normal_spec_reflect_emissive | 22 | 22 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_normal_spec_reflect_emissivenight | 22 | 22 | AT=0 SRC=5 DST=2/6 CULL=2 ABL=0 CW2=15 |
| gta_parallax | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_parallax_specmap | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_parallax_steep | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_ped | 12 | 12 | AT=0/1 CULL=2 AREF=100 ABL=0/1 CW2=15 |
| gta_ped_face | 1 | 1 | none |
| gta_ped_reflect | 12 | 12 | AT=0/1 CULL=2 AREF=100 ABL=0/1 CW2=15 |
| gta_ped_skin | 12 | 12 | AT=0/1 CULL=2 AREF=100 ABL=0/1 CW2=15 |
| gta_ped_skin_blendshape | 16 | 16 | AT=0/1 CULL=2 AREF=100 ABL=0/1 CW2=15 |
| gta_projtex | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_projtex_steep | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW0=7 CW1=7 CW2=3 CW3=15 |
| gta_radar | 8 | 8 | Z=1 ZW=0 AT=0 SRC=5 DST=6 CULL=1 ABL=1 OP=1 |
| gta_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_reflect_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_rmptfx_gpurender | 3 | 3 | CULL=1 |
| gta_rmptfx_litsprite | 7 | 7 | none |
| gta_rmptfx_mesh | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_rmptfx_raindrops | 4 | 4 | none |
| gta_spec | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_spec_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_spec_reflect | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| gta_spec_reflect_decal | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 |
| gta_terrain_va_2lyr | 2 | 3 | ABL=1 SREF=4 CW2=15 |
| gta_terrain_va_3lyr | 2 | 4 | ABL=1 SREF=4 CW2=15 |
| gta_terrain_va_4lyr | 2 | 5 | ABL=1 SREF=4 CW2=15 |
| gta_trees | 8 | 9 | AT=0 CULL=1/2/3 ABL=0 SREF=3 CW0=7 CW1=7 CW2=15 CW3=15 |
| gta_trees_extended | 8 | 9 | AT=0 CULL=1/2/3 ABL=0 SREF=3 CW0=7 CW1=7 CW2=15 CW3=15 |
| gta_vehicle_badges | 13 | 13 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_basic | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_chrome | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_disc | 13 | 13 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_generic | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_interior | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_interior2 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_lightsemissive | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_mesh | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_paint1 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_paint2 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_paint3 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_rims1 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_rims2 | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_rubber | 13 | 13 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_shuts | 13 | 13 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_tire | 21 | 21 | AT=0/1 AREF=100 ABL=0/1 |
| gta_vehicle_vehglass | 13 | 13 | AT=0/1 AREF=100 ABL=0/1 |
| gta_wire | 24 | 24 | ZW=0 AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| mirror | 1 | 1 | AT=0 CULL=1 ABL=1 |
| rage_atmoscatt_clouds | 13 | 13 | Z=0/1 ZW=0/1 AT=0 SRC=2 DST=2 CULL=1 ABL=0/1 OP=1 |
| rage_billboard_nobump | 6 | 6 | AT=0 CULL=1 ABL=0 SREF=3 |
| rage_bink | 2 | 2 | none |
| rage_default | 22 | 22 | AT=0 SRC=5 DST=6 CULL=2 ABL=0 CW2=15 |
| rage_fastmipmap | 6 | 6 | Z=0 ZW=0 AT=0 CULL=1 ABL=0 |
| rage_im | 10 | 10 | Z=0 ZW=0 AT=0 CULL=1 ABL=0/1 |
| rage_perlinnoise | 2 | 2 | Z=0 ZW=0 AT=0 CULL=1 ABL=0 |
| rage_postfx | 1 | 28 | AT=0 ABL=0 |
| rmptfx_collision | 3 | 3 | Z=0/1 ZW=0/1 AT=0 CULL=1/3 ABL=0 |
| rmptfx_default | 3 | 3 | none |
| rmptfx_litsprite | 4 | 4 | none |
| shadowSmartBlit | 11 | 11 | Z=0/1 ZW=0/1 AT=0 CULL=1 ZF=8 ABL=0 |
| shadowZ | 4 | 4 | AT=0 ABL=0 |
| shadowZDir | 4 | 4 | AT=0 ABL=0 |
| water | 1 | 3 | AT=0 CULL=1 ABL=0/1 |
| waterTex | 1 | 1 | none |
