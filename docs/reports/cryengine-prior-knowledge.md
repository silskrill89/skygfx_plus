# CryEngine parity — prior knowledge consolidation

Read-only CE2 lane. Written 2026-12-20. Purpose: before new source-analysis lanes
open CryEngine files again, state exactly what the existing documents already
settled, what is implemented, and what is still unresolved.

**Prior docs consolidated: 6.**

| # | Doc | Tree | Nature |
|---|-----|------|--------|
| 1 | `docs/plans/2026-10-25-cryengine-parity-matrix.md` | `E:/dev(dave)/skygfx_plus_expIV` | Effect-by-effect matrix vs CE 3.8.6, SM3.0 verdicts, top-8 ranking, do-not-port list, register ledger |
| 2 | `docs/plans/2026-10-25-cryengine-sm30-upgrades.md` | same | Two fully specified "cheapest genuine" ports (fog sun lobe, projected caustics) + rejected candidates + measured slot counts |
| 3 | `docs/plans/2026-10-25-cryengine-cloud-reference.md` | same | Cloud/sky/atmosphere/fog/sunshafts algorithms, noise-asset mapping, cloud port plan |
| 4 | `docs/Crysis 1 Feature Parity Roadmap.md` | `C:/Dev/shaisse_hub/skygfx_plus` | Older, aspirational Crysis-1/CE2-era roadmap (rendering + physics + animation/AI) |
| 5 | `docs/plans/dx9-sm30-limits.md` | same | SM3.0/D3D9 hardware limits with Microsoft Learn references |
| 6 | `docs/SM3.0 D3D9 Limits and Restrictions.md` | same | SM3.0 limits plus FXC warning triage and a measured repo snapshot (2026-12-20) |

---

## 0. Scope caveat: two checkouts

Docs 1-3 were written against the `skygfx_plus_expIV` tree on `E:`. Docs 4-6
describe the current `skygfx_plus` tree on `C:`. They do not have the same file
layout: the E: docs cite `src/render/postfx_ssao.cpp`, `postfx_newfx.cpp`,
`postfx_smaa.cpp`, `postfx_underwater.cpp`, `chars.cpp`, `vegImposter.cpp`; the
current tree has a monolithic `postfx.cpp` and no `postfx_ssao.cpp` /
`postfx_newfx.cpp` / `postfx_smaa.cpp` / `postfx_underwater.cpp` (SMAA lives in
`src/render/SMAA.cpp`; temporal work in `postfx_temporal.cpp` / `temporal.cpp`).
`skygfx.default.ini`, cited by doc 2, is also absent here.

Consequence: **every `file:line` anchor in docs 1-3 is suspect in this tree.**
Their *findings* (algorithms, CE source lines, slot estimates, design decisions)
remain valid; their *locations* must be re-resolved by the lane that implements
anything. This report therefore records decisions and statuses, not line numbers.

---

## 1. What is already decided (settled, don't re-litigate)

### 1.1 Parity philosophy
- Parity is **effect-level, never pipeline-level**. CE 3.8.6 is SM4/SM5 deferred
  (G-buffer MRT, compute, tessellation, CSM); we are forward RW 3.6 / D3D9 SM3.0
  with PBR world pipes and an Im2D post chain (doc 1 §0).
- Anything needing compute/UAV/atomics/3D RT/tessellation/geometry shaders is
  out by construction (docs 1 §1, 2 §4.2, 3 §4).
- New per-pixel terms must **not** go into the PBR pixel shader; every port lands
  as its own full-screen pass with its own small shader (docs 1 §1, 2 §0).

### 1.2 Do-not-port list (decided against)
CSM / 4-cascade shadow maps and shadow-mask generation; SVOGI; LPV GI; GPU
particles; all tessellation variants (water/vegetation/terrain/`CommonTessellation`);
deferred shading / G-buffer conversion; MSAA post composites; `Stereo.cfx`;
asset-specific shaders (`Hair`, `CloakLayer`, `Eye`, `Monitor`, `Glass`, `Scopes`,
`Hud3D`, `MonoFrameworkUI`, `Scaleform`); offline tooling (`DXTCompress`,
`MeshBaker*`, `ReferenceImage`); deferred rain/snow; cloud-shadow generation as
compute; `RenderCloudPS` volume path; voxel fog pipeline; `Stars.cfx`;
van der Corput jitter; 48-tap distance clouds; `rotrandomcm` 16-tap 4D noise;
cirrus/alto path (dead in the reference tree).

### 1.3 Cloud lane design decisions (doc 3)
- Whole cloud family is one file, `Clouds.cfx`; the shipped path is
  density+shadow injection into a 3D texture, not a per-pixel raymarch.
- SM3.0 must use `CloudsLayerPS` (inline density), `[loop]` with a constant-driven
  bound, 24 steps half-res / 16 full-res; an unrolled loop is a compile failure.
- 3D noise is replaced by the 2D universal tile via a **shear** mapping
  (`uv = xy·s + z·(0.37,-0.21)·s`), never a `frac(z)` slice.
- **Do not repack R/G/B/A** of `Noise.hlsl`; it is a shared contract.
- Cloud shadow volume becomes one 256² A8R8G8B8 PS→RT aux texture at **s10**:
  R = base density, G = sun optical depth, B = sky/zenith OD, A = ground/nadir OD.
- Cut: temporal reprojection (no history VP), min/max-depth bilateral upsample
  (until profiled), atmospheric in-loop attenuation, cloud blockers, Mie LUT
  (use analytic Schlick), `noise3d.dds`, `cloud_mie_phase_function.dds`.
- Reversed-alpha output (`SRC=ONE, DST=SRCALPHA`) must be set and restored
  explicitly; never use NaN-as-mask.
- Height-fog closed-form integral (`FogVolume.cfx` / `VolumetricFog.cfi`) is
  called "the single highest-value change"; the analytic per-pixel variant is
  ~25 ALU, no raymarch. Sky phase goes into `DynamicSky`, not a `SkyHDR` LUT port.

### 1.4 Two fully specified cheap ports (doc 2)
- **A. Height-fog radial sun in-scatter** (`VolumetricFog.cfi:56-79`,
  `D3DHWShader.cpp:1415-1447`): 0 new taps, c6/c7 inside the existing c0-c7
  save window, `heightFogSunScatter` / `...Intensity` INI keys, default OFF.
  Measured delta 31 → 57 slots (68 with `pow`).
- **B. Projected underwater caustics** (`DeferredCaustics.cfx:85-178`, reduced
  from 8 taps to 2): reuse `caustics_sampler.dds` (128² A8R8G8B8, 1 mip,
  tileable), s2 + c8-c10, expand save range c0-c7 → c0-c10, `tex2Dlod` only,
  `waterCaustics` / `...Intensity` keys, default OFF. Measured 53 → 89 slots.
- Order: **A first, then B**; both must be re-measured with `fxc /Fc` after merge.

### 1.5 Register / contract ledger (authoritative)
- Frozen: `c22`/`c23` via `pipeUploadPBR()`; `s9` + `c49-c52` universal noise.
- Occupied world PS slots as listed in doc 1 §4 (s0-s8, c0-c48).
- **Next free world slots: `s10` and `c53`.** Post passes have their own
  namespaces; a post pass needing more than c0-c8 also starts at c53.
- Never repurpose `c44` (chrome) or `c45` (Forward+ cluster).

### 1.6 SM3.0 rules (docs 5, 6)
- 512 static slots is the guaranteed floor; the device cap
  (`MaxPixelShader30InstructionSlots`) can be up to 32768. FXC success ≠ device
  success (`makePS` validates at create time).
- 224 PS float constants, 16 PS samplers, 4 VS samplers, 32 temps, 4 RTs,
  loop/rep nesting 4, call 4, dynamic `if` 24.
- Gradient ops (`texld`/`texldb`/`texldp`/`dsx`/`dsy`) are illegal in per-pixel
  varying flow control with computed operands; use `texldl`/`texldd`, hoist
  gradients, or branchless masks (`GodRays.hlsl` pattern).
- No `oC#`/`oDepth` writes inside dynamic flow control or predication.
- Slot costs are not 1/line: cube `texld` 4, `texldl` 2 (5 cube), `texldb` 6,
  `texldd` 3, `pow` 3, `sincos` 8, `nrm` 3, `if`/`loop`/`rep` 3.
- `half` == `float`; no 16-bit ALU.
- INTZ is a FourCC, always `CheckDeviceFormat`; never bind a depth surface as
  sampler and depth-stencil simultaneously. Float RT blending is usually
  unsupported; query and fall back.
- FXC warnings to treat as errors: X3553, X3550, X3511, X4500, X5608, X5609.

---

## 2. What is implemented today

Doc 1 marks these **SHIPPED**: SMAA 1x, FXAA, bloom, tonemap (6 operators + LUT),
eye adaptation, film grain, chromatic aberration, vignette, PBR/GGX + Smith +
Schlick. **PARTIAL**: SSAO, TAA (temporal SMAA only), DOF, motion blur, sun shafts,
height fog, volumetric fog (missing), water, underwater fog, vegetation,
imposters, IBL (single probe), SSR (water/vehicle only), SSS, clouds/atmosphere,
lens flare (game-owned).

Quick read-only check of the current tree agrees where checkable:
- `shaders/ps/` contains `HeightFog.hlsl`, `CloudsPS.hlsl`, `IBL_SkyCloud.hlsl`,
  `SSAO.hlsl`, `SSAO_Temporal.hlsl`, `SSAO_BilateralBlur.hlsl`,
  `SSAO_Upsample.hlsl`, `SSAO_VertexDepth.hlsl`; SMAA is `src/render/SMAA.cpp`.
- `HeightFog.hlsl` is still the **linear-depth** formula
  (`1 - exp(-density·linearDepth)` × height factor), i.e. the closed-form
  integral from doc 3 §5.2 is **not yet implemented** here.
- `shadowContract.cpp` implements the shadow **state contract** around the
  game's stencil shadow passes (the doc-1 position "we only fix their
  blend/state contract"), not any shadow-map replacement.
- `waterCaustics` exists in `src/skygfx.h` / `main.cpp` but as a **water-pipe**
  option (default 1), not the underwater post-pass described in doc 2 §2. It is
  not evidence that Recipe B exists.

Nothing in the six docs claims any of the top-8 matrix ports or recipes A/B is
already landed; all are plans.

---

## 3. Deduped feature list

One row per distinct feature; sources collapsed. Status is the consolidated
state, not any single doc's wording.

Legend: **SHIPPED** (doc says implemented), **PARTIAL**, **MISSING**,
**N-A** (out of scope / game-owned), **NO-PORT** (decided against),
**PLANNED** (spec exists), **OPEN** (docs disagree or no decision).

### Lighting / shadows / AO
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| PBR / GGX + Smith + Schlick | 1 | yes | SHIPPED | Done; roughness remap matches CE `(1-smoothness)²` |
| IBL / env probes | 1 | yes (single probe) | PARTIAL | One dynamic-sky cubemap; no probe grid/parallax |
| SSAO (kernel) | 1 | yes | PARTIAL | Ships; candidate for HMAO replacement |
| HMAO / horizon AO | 1, 2 | yes | MISSING | Doc 1 ranks it #3; doc 2 rejects as not cheap. **OPEN priority** |
| SSDO (directional + colour bleed) | 1, 2 | yes | MISSING | Doc 1 #4; doc 2 rejects. **OPEN priority** |
| Terrain AO | 1 | yes (heightmap) | MISSING | P3, not planned |
| CSM / 4-cascade shadows | 1, 2, 3 | no | NO-PORT | Replace would tear out SA stencil shadows; contact shadow is the substitute |
| Contact shadows | 1, 2 | yes (depth ray) | OPEN | Doc 1 #7; doc 2 says it is a CE 5.x invention, not a 3.8.6 port |
| Shadow blur / soft shadows | 1 | yes (as contact shadow) | MISSING | Depends on CSM; folded into contact shadows |
| Specular AA (normal variance) | 2 | yes | NO-PORT | Must live in the over-budget PBR PS; no gloss buffer |
| SVOGI / voxel GI | 1, 2, 3 | no | NO-PORT | No compute/UAV/3D RT |
| LPV GI | 1, 2, 3 | no | NO-PORT | No 3D RT blending |
| Dynamic lighting (many lights) | 4 | partial | SHIPPED-ish | Forward+ 7 direct lights already in PBR PS |

### AA / post
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| SMAA 1x | 1 | yes | SHIPPED | Full pipeline with LUTs |
| TAA (reprojection) | 1, 2 | yes | MISSING | Doc 1 ranks #2 (P0); doc 2 says "far more LOC", P0 but not cheap. **OPEN priority** |
| FXAA | 1 | yes | SHIPPED | Extra vs CE |
| Bloom | 1, 4 | yes | SHIPPED | Bright-pass + mip chain |
| DOF | 1, 4 | yes | PARTIAL | Missing tile min-CoC + near field (doc 1 #6) |
| Motion blur | 1, 4 | yes | PARTIAL | Screen-space only, no per-object velocity |
| Sun shafts / god rays | 1, 3, 4 | yes | PARTIAL | Missing occlusion mask, sun-distance falloff, soft-light display |
| Tonemap | 1, 4 | yes | SHIPPED | 6 operators + LUT |
| Eye adaptation | 1, 4 | yes | SHIPPED | 8×8 measure + 1×1 adaptation |
| Colour grading | 4 | yes | SHIPPED | `colorSpace.hlsl` constants c37-c43 |
| Film grain | 1, 4 | yes | SHIPPED | |
| Chromatic aberration | 1 | yes | SHIPPED | |
| Vignette | 1 | yes | SHIPPED | |
| Sharpening | 1, 2 | yes | MISSING | Doc 2 rejects; doc 1 says fold into CA later |
| Lens flare / lens optics | 1 | yes | N-A (game-owned) | Only state hygiene; P3 |
| HDR FP16 pipeline | 4 | yes | PARTIAL | Float scratch RT exists with A8R8G8B8 fallback |

### Water
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| Water shading (3 tiers) | 1, 4 | yes | PARTIAL | No vertex displacement / tessellation |
| Water SSR + planar reflection | 1 | yes | PARTIAL | Water/vehicle only |
| Underwater fog | 1 | yes | PARTIAL | Beer-Lambert screen-space; no volume shapes |
| Water crest foam + soft intersection | 1 | yes | PLANNED | Matrix top-8 #8, 25-35 slots |
| Projected caustics | 1, 2 | yes | PLANNED | Recipe B, fully specified, default OFF |
| Gerstner/FFT ocean | 4 | partial | OPEN | Doc 4 only; not in CE3.8.6 plan |

### Reflections
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| General screen-space reflections | 1, 2 | yes | MISSING | Doc 1 #1 (P0); doc 2 says 110-150 slots, high smear risk. **OPEN priority** |

### Clouds / sky / atmosphere / fog
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| Volumetric cloud layer | 1, 3, 4 | partial | PLANNED | `CloudsVolumetric.hlsl`, 24/16 steps, aux s10; full design in doc 3 |
| Cloud shadow (PS→RT) | 3 | yes | PLANNED | 256² aux, 8 steps, refresh on animation |
| Distance clouds | 3 | yes (cap 16 taps) | OPEN | 48-tap tier rejected; height-map quad only if wanted |
| Sky analytic phase | 3 | yes | PLANNED | Extend `DynamicSky`, no LUT assets |
| Stars | 3 | no | NO-PORT | `SV_VertexID` |
| Cirrus/alto | 3 | n/a | NO-PORT | Dead branch, assets absent |
| Height fog (closed form) | 1, 3 | yes | PLANNED | Highest-value single change; current shader is linear-depth |
| Height fog sun lobe | 2 | yes | PLANNED | Recipe A |
| Volumetric fog (analytic raymarch) | 1, 3 | yes (8 steps) | OPEN | Doc 1 #5 (12-16 steps); doc 3 says 8-step is affordable. Step count **OPEN** |
| Volumetric fog (voxel/froxel) | 1, 3 | no | NO-PORT | CS injection + 3D texture |

### World / materials
| Feature | Source(s) | SM3.0 | Status | Consolidated decision |
|---|---|---|---|---|
| Vegetation wind bending | 1, 3, 4 | yes | PARTIAL | No touch-bend, no tessellation |
| Vegetation imposters | 1 | yes | PARTIAL | Infrastructure defaults OFF |
| Terrain multi-layer / POM | 1, 4 | partial | N-A | Game owns terrain; no terrain shader in tree |
| Decals | 1 | yes | N-A | Only blend-state handling |
| Particles | 1, 4 | no (GPU) / yes (CPU) | N-A | Game owns; only water-drop hook |
| SSS | 1, 4 | yes (no thickness) | PARTIAL | Screen-space blur + wrap lighting |
| Normal mapping | 1, 4 | yes | SHIPPED-ish | `s8`/`c48` in world ledger |
| POM / parallax | 4 | yes | OPEN | Only in doc 4; no CE3.8.6 row |
| Detail maps, anisotropic | 4 | yes | OPEN | Only in doc 4 |

### Non-rendering (doc 4 only)
Physics/destruction, cloth, vehicle damage, ragdoll, facial animation, foot IK,
eye tracking, AI behaviours are **out of the current effect-parity scope**.
They have no SM3.0 analysis and no CE3.8.6 source rows. Treat doc 4's phases 5-6
as aspirational, not decided.

---

## 4. Conflicts and unresolved decisions

1. **PBR PS slot count is contradictory across docs.**
   - Doc 1 §1: "roughly 300-380 slots" (estimate).
   - Doc 2 §0: FXC-measured 702 (`main`) / 653 (`main_building`).
   - Doc 6 §5: measured `VehiclePBR_Modern` 1014; doc 6 also quotes the stale
     `pipelinecommon.cpp` list at 1199 and older 1245.
   All agree on the conclusion ("do not add to the PBR PS") but no single number
   is authoritative. Device-cap claims inherit the uncertainty.
2. **Priority order is not settled.** Doc 1 ranks SSR, TAA, HBAO, SSDO, fog
   raymarch, DOF, contact shadows, water foam. Doc 2 rejects HBAO, SSDO, SSR and
   sharpening as poor gain/slot and recommends fog sun + caustics first. Both can
   be true (best visual delta vs cheapest), but no document reconciles them.
3. **Contact shadows**: planned in doc 1 (#7) vs explicitly "not a 3.8.6 port"
   in doc 2.
4. **Caustics gating**: should `waterCaustics` work with `waterUnderwaterFog=0`?
   Doc 2 leaves it open with a one-line gate change.
5. **Volumetric fog step count**: 12-16 (doc 1) vs 8 (doc 3).
6. **TAA**: P0 in doc 1, but the cloud doc cuts temporal reprojection for the
   cloud pass for lack of history/VP ownership. Whether the tree has reusable
   history infrastructure is not established in these docs.
7. **Fog sun colour source**: `sunCore` vs `directional` colour, decide at
   acceptance.
8. **Fog sun clipping**: post-tonemap pass means the lobe is in display space;
   cap intensity ≤ 0.75.
9. **Caustic texture redistribution**: `caustics_sampler.dds` provenance not
   cleared; procedural fallback specified but not built.
10. **Device-cap assumption**: docs 2/6 assume target hardware reports ≥ 702 (or
    1014); portability to a 512-slot device is untested and cannot reproduce on
    the 32768-slot dev box.
11. **Doc 4 vs docs 1-3**: doc 4 is a CE2/Crysis-1 full-parity roadmap whose
    "GTA:SA Current: None" columns are stale for post-FX. It should be treated
    as historical context, not a live plan.

---

## 5. Questions the new source-analysis lanes must answer

These are not answered by any of the six docs.

**A. Current-tree ground truth (highest priority)**
1. Re-measure every compiled entry point in this tree with the June 2010 FXC
   (`/T ps_3_0 /E <entry> /O3 /Fc`), starting with `VehiclePBR_Modern` `main` /
   `main_building`, `SSAO*`, `HeightFog`, `CloudsPS`, `IBL_SkyCloud`,
   `Water_Parallax`. One authoritative table to replace 300-380 / 702 / 1014 /
   1199.
2. What is the target machine's `MaxPixelShader30InstructionSlots`, and is >512
   acceptable as a product constraint (mid/high tier) or must everything be
   portable?
3. Which post passes exist in this tree's monolithic `postfx.cpp`, what is each
   one's constant/sampler namespace, and what are the next free post slots?
4. Are `s10` and `c53` still free in the world shaders here? Is `s9`/`c49-c52`
   still the noise contract?
5. Does the tree already own a velocity buffer, normal buffer, depth copy and
   history/ping-pong RTs reusable by TAA, SSR, SSDO, DOF? (`postfx_temporal.cpp`,
   `temporal.cpp`, `depthhook.cpp` are candidates.)
6. What is the current water pipe actually doing (`waterCaustics` default 1 in
   `waterPipe`) and does anything already project caustics on geometry?

**B. CryEngine reference tree**
7. Is `E:\dev\dave\releases\GTASource\CRYENGINE-release\Engine\Shaders` still
   present and unchanged? All CE line numbers in docs 1-3 depend on it.
8. Which CE files have no row yet in doc 1's matrix (`Illum.cfx`, particle
    variants, `PostEffectsGame.cfx` overlays, `SkyHDR` night terms, `Common.cfi`
   linear fog, banding/dither paths)?
9. Exact CE blend/depth state for each effect we plan to port (the cloud doc found
   CE leaves blend to the engine; the matrix does not record state for other rows).

**C. Feasibility details the docs leave open**
10. Can HMAO fit at quarter-res without a depth-dependent dynamic loop, and what
    is its measured slot count vs the current kernel SSAO in *this* tree?
11. Can a general SSR march stay under 512 with `[loop]` + constant bound, and
    what is the actual hit-refinement cost?
12. Does TAA have a usable previous-VP/history owner in this tree, and what is
    the ghosting risk vs the matrix's claim?
13. For the cloud port: exact `[loop]` slot measurement of `CloudsVolumetric.hlsl`
    with 16/24 steps, and whether the 256² aux pass should refresh per frame or
    on cloud-animation delta.
14. For height fog: the closed-form integral's actual delta in this tree's
    `HeightFog.hlsl`, and whether c6/c7 are still inside its save window.
15. Is `reversed-alpha` (`ONE`/`SRCALPHA`) compatible with this tree's Im2D state
    helpers, and which existing pass already does it?
16. Do float render targets with blending exist on the target device (needed by
    any HDR-space composite), or must every composite be LDR?

**D. Product / authorisation**
17. Which list is authorised for the next implementation wave: doc 1's top-8 or
    doc 2's A-then-B? The two documents must be reconciled into one ordered
    backlog before more source analysis is spent.
18. Is CE asset reuse (`caustics_sampler.dds`, any noise/cloud textures) legally
    cleared, or must every port use procedural assets?
19. Should doc 4's non-graphics phases (physics, animation, AI) be formally
    dropped from the parity definition, or kept as a separate long-term track?

---

## 6. One-paragraph summary

Six documents agree on the hard boundaries (effect-level parity only; no
compute/tessellation/deferred conversion; never grow the PBR PS; frozen
`c22`/`c23`, `s9`, `c49-c52`; next free `s10`/`c53`) and on the do-not-port list.
They agree on a large cloud/sky/fog design and on two fully specified cheap
ports (fog sun lobe, projected caustics). They do **not** agree on the PBR slot
count, on the priority order among SSR/TAA/HBAO/SSDO/fog/contact shadows, on the
volumetric-fog step count, or on whether contact shadows count as a port. The
current tree still has the linear-depth height fog and none of the planned ports;
all `file:line` anchors from the E: docs need re-resolving here before any lane
implements from them.
