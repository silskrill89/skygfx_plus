# Atom shadows -> mapped onto skygfx_plus

Read-only analysis lane (AT5). Scope: O3DE Atom's shadow system - directional cascades,
projected-shadow atlas, caster passes, PCF/ESM filters, bias - extracted with file:line
anchors, then mapped onto this project. One write: this file.

Verification tags:

- **[V-A]** verified in the Atom install at `C:/O3DE/26.10/Gems/Atom` (and
  `Gems/AtomLyIntegration` for the component config).
- **[V-RAGE]** carried from `docs/reports/rage-source-shadows.md` (GTA V CSM) and
  `docs/reports/rage-shadow-model.md` (GTA IV asm).
- **[V-CE]** carried from `docs/reports/cryengine-shadows.md` (CE 3.8/5).
- **[V-PROJ]** verified in this project's source.
- **[U]** derived by arithmetic or unverified.

One-line conclusion first: Atom is the most complete reference of the three - cascades,
atlas, PCF/ESM variants, receiver-plane bias, normal offset - but its core primitives
(`Texture2DArray`, hardware compare samplers, `Gather`) do not exist in D3D9 SM3.0. The
SM3.0-feasible subset is: one-to-two sun cascades as plain `R32F` textures, manual-compare
4-tap PCF, normal-offset + receiver-plane bias, hardware depth/slope bias on the caster.
That is almost exactly what the existing `sun-shadow-design.md` already plans; Atom adds
three cheap, concrete refinements (normal-offset formula, RPDB math, bias defaults) and one
expensive dead end (ESM).

---

## 0. Where the Atom source actually is

`C:/Dev/shaisse_hub/oDerby/build/windows/External/Atom-443702a9` is a **CMake build
directory**, not source: it contains only `CMakeFiles/`, `cmake_install.cmake` and project
files. Its install script names the real root:

> `# Install script for directory: C:/O3DE/26.10/Gems/Atom` - `Atom-443702a9/cmake_install.cmake:1`

`C:/O3DE/26.10` is an installed engine tree: it ships **headers, shader assets and pass
assets** but no `Code/Source/*.cpp`. Consequences:

- `ShadowFeatureProcessor` and `ProjectedShadowFeatureProcessor` implementations are **not
  available** for reading. Only `ProjectedShadowFeatureProcessorInterface.h` is shipped
  (`Atom/Feature/Common/Code/Include/Atom/Feature/Shadows/`).
- The behaviour below is recovered from what *is* shipped: the interface headers, the
  `.azsli` shader library, the `.pass` pipeline declarations, and the component config
  header in `AtomLyIntegration`.
- No `ShadowFeatureProcessor` header exists at all in this tree - the split into
  `DirectionalLightFeatureProcessor` + `ProjectedShadowFeatureProcessor` is the current
  architecture.

---

## 1. The Atom shadow system as evidenced

### 1.1 Pipeline shape  **[V-A]**

`ShadowParent.pass` is a parent pass with one child per producer
(`:92-227`):

| Child | Template | View tag | Output |
|---|---|---|---|
| `Cascades` | `CascadedShadowmapsTemplate` | `DirectionalLightView` | `DirectionalShadowmap` |
| `Projected` | `ProjectedShadowmapsTemplate` | `ProjectedShadowView` | `ProjectedShadowmap` |
| `CascadesESM` | `EsmShadowmapsTemplate` | - | `DirectionalESM` |
| `ProjectedESM` | `EsmShadowmapsTemplate` | - | `ProjectedESM` |
| `FullscreenShadowPass` | `FullscreenShadowTemplate` | - | screen-space mask |
| `FullscreenShadowBlur` | `FastDepthAwareBlurTemplate` | - | `FullscreenShadow` |

Both caster passes draw the same material draw-list tag `"shadow"`
(`ShadowParent.pass:98`, `:116`). The cascades pass writes a `D32_FLOAT` depth attachment
(`CascadedShadowmaps.pass:37`); the ESM passes write `R32_FLOAT` color
(`ShadowParent.pass:150`).

The caster shader is depth-only: a single `MainVS` that transforms position by
`ViewSrg::m_viewProjectionMatrix` (`Shaders/Shadow/Shadowmap.azsl:25-34`). No PS. The
shader state is `Depth: LessEqual` plus hardware raster bias:

> `"RasterState": { "depthBias": "10", "depthBiasSlopeScale": "4" }` - `Shadowmap.shader:12-16`

(identical in `ShadowmapPass.shader.template:10-13`).

### 1.2 Directional cascades  **[V-A]**

- Up to **4 cascades** (`Shadow::MaxNumberOfCascades` - `ShadowConstants.h:56`).
- The shadow coords are per-cascade, and the cascade index is the array slice:
  `float3(shadowCoord.xy, indexOfCascade)` (`DirectionalLightShadowCalculator.azsli:207`).
  So directional cascades are **texture-array slices**, not atlas tiles.
- Per-cascade matrices: `m_worldToLightViewMatrices[]` and
  `m_lightViewToShadowmapMatrices[]` (`DirectionalLightShadowCalculator.azsli:172-173`).
- Frustum splitting is configurable: automatic (ratio between uniform and logarithmic,
  default **0.9**) or manual far depths per cascade
  (`DirectionalLightComponentConfig.h:75-96`).
- Optional view-frustum "correction" toward the ground height for better near-camera
  quality (`DirectionalLightComponentConfig.h:98-106`).
- The sample finds **all cascades that could contain an occluder** along the light ray and
  filters the min over that range - not just the cascade the pixel lands in
  (`DirectionalLightShadowCalculator.azsli:103-136`).
- Cascade blending (off by default) blends over a band of **0.015** in shadow-UV space
  (`:408`, `CalculateCascadeBlendAmount`).

### 1.3 Atlas  **[V-A]**

The atlas applies to **projected shadows only** (spot/point-style lights), not the sun
cascades. `ShadowmapAtlasLib.azsli` describes a mip-tree allocator: a root subtable per
atlas slice, each node `{m_nextTableOffset, m_shadowmapIndex}`, walked by halving the
shadowmap size until `MinShadowmapSize` = **256** (`:11`, `:34-63`). The shader-side
lookup is a loop over a `Buffer<uint2>`; the CPU-side allocator is `ShadowmapAtlas.h`
(referenced in the comments at `:14`, `:33` - the file itself is not shipped).

Per-shadow descriptor: near plane default 0.01, far 10000, aspect 1, FOV Y 90°, max FOV
150° (`ProjectedShadowFeatureProcessorInterface.h:27-36`); shadowmap max size is the same
`ShadowmapSize` enum (256-2048, `:68`).

### 1.4 Filters - PCF, ESM, no PCSS  **[V-A]**

Filter methods: `None`, `Pcf`, `Esm`, `EsmPcf` (`ShadowConstants.h:32-40`). PCF tap
counts: 4, 9 or 16 bilinear taps (`:44-51`), max 64 samples (`:57`).

The PCF is **bicubic-approximation**, not Poisson: a 3x3, 5x5 or 7x7 box is reconstructed
from 4/9/16 bilinear compare fetches and the result is squared
(`BicubicPcfFilters.azsli:22-77`, `:80-126`, `:129-178`; `return shadow * shadow` at
`:76`, `:125`, `:177`). Each tap is a hardware `SampleCmpLevelZero` on a
`SamplerComparisonState` (`:72`, `:121`, `:173`).

**There is no PCSS in Atom.** A grep over the whole installed Atom tree finds no blocker
search, no penumbra radius, no contact-hardening path; the only "Blocker" hits are material
silhouette-blocker inputs (`StandardPBR_MaterialInputs.azsli:25`). The tap count is a
compile-time option, the kernel radius is fixed at one texel grid. This is worth stating
because the brief lists "PCF/PCSS filters": the PCSS half is absent in the reference.

ESM is the alternative: `EsmExponentialShift = 87` (`Shadow.azsli:11`), sample =
`exp(-zReceiver * esmExponent) * occluder` (`ESM.azsli:15-21`), and `EsmPcf` falls back to
PCF when the ESM ratio exceeds **1.04** (`DirectionalLightShadowCalculator.azsli:394-398`;
`ProjectedShadow.azsli:244-248`).

### 1.5 Bias settings  **[V-A]**

Three independent mechanisms:

| Mechanism | Where | Default |
|---|---|---|
| Shadow-space z bias (`shadowBias`, added to light-space z) | `DirectionalLightShadowCalculator.azsli:170-183` | **0.0015** (`DirectionalLightComponentConfig.h:126`) |
| Normal-offset bias (world-space offset along geometric normal) | `NormalOffsetShadows.azsli:18-22`; applied `DirectionalLightShadowCalculator.azsli:176` | **2.5** (`:115`) |
| Receiver-plane depth bias (ddx/ddy-derived per-tap depth adjust) | `ReceiverPlaneDepthBias.azsli:16-43`; consumed at `BicubicPcfFilters.azsli:68` etc. | **on** (`:123`) |
| Slope bias (`slopeBiasBase * tan(theta)`) | `DirectionalLightShadowCalculator.azsli:230-257` | **disabled** - `static const bool useSlopeBias = false` (`:228`) |
| Hardware raster depth + slope bias (caster) | `Shadowmap.shader:12-16` | **10 / 4** |

The normal-offset formula is one line worth copying:

> `return worldNormal * normalOffsetBias * (2.0 / shadowMapDimension);` -
> `NormalOffsetShadows.azsli:20`

The receiver-plane bias is computed from `ddx_fine`/`ddy_fine` of the shadow coords
(`DirectionalLightShadowCalculator.azsli:192-201`), applied per tap
(`ApplyReceiverPlaneDepthBias = dot(bias, texCoordOffset)` clamped to `min(..., 0)`,
`ReceiverPlaneDepthBias.azsli:36-43`). It is skipped for the compute path because there are
no derivatives there (`:191-192`).

### 1.6 Fullscreen shadow + blur  **[V-A]**

For opaque/cutout materials, visibility is read from a screen-space mask instead of
evaluating PCF per material:

> `if (UseFullscreenShadows()) visibility = PassSrg::m_fullscreenShadow.Load(...)` -
> `DirectionalLightShadow.azsli:56-68`, `:89-99`, `:130-141`

The mask is produced by `FullscreenShadow.azsl` (reconstructs world pos/normal from linear
depth, `:78-151`) and then blurred by a depth-aware blur with const falloff **2/3** and
depth-falloff strength **50** (`DirectionalLightComponentConfig.h:132-139`;
`ShadowParent.pass:208-227`).

### 1.7 Transmission / SSS

`GetThickness()` returns the normalized depth delta times `far_minus_near`
(`DirectionalLightShadowCalculator.azsli:138-166`), used for thick/thin transmission with a
shrink factor along the normal (`DirectionalLightShadow.azsli:84-128`).

### 1.8 Caching  **[V-A]**

`SetUseCachedShadows` lets a shadow re-render only when a draw in its view moved, tracked
by a view-tag bit registry (`ProjectedShadowFeatureProcessorInterface.h:77-84`). The
directional path exposes the same idea through the component.

### 1.9 Defaults that matter  **[V-A]**

`DirectionalLightComponentConfig.h`: shadowmap **1024**, cascades **4**, split ratio
**0.9**, far clip **100 m**, filter **None**, normal bias **2.5**, sample count **32**,
RPDB **on**, z bias **0.0015**, cascade blend **off**, fullscreen blur **on**, angular
diameter **0.5°** (`:57-139`).

---

## 2. Design table - Atom | RAGE | CE | ours | verdict

Anchors: Atom as above; RAGE from `rage-source-shadows.md` / `rage-shadow-model.md` as
carried by `sun-shadow-design.md`; CE from `cryengine-shadows.md`; ours from this repo.

| Topic | Atom | RAGE | CE | Ours | Verdict |
|---|---|---|---|---|---|
| Sun fit | 4 cascades from camera frustum, auto split ratio 0.9 (`DirectionalLightComponentConfig.h:75-96`) | min enclosing sphere per frustum slice, ortho (`rage-source-shadows.md:99-116`) | fixed camera box, geometric growth (`cryengine-shadows.md:81-106`) | none - `SHADOW_MODE_MAP` reserved (`src/render/shadows.h:43`) | **Adopt CE box** for cascade 1 (already decided in `sun-shadow-design.md:70-90`); Atom's split ratio for cascade 2+ |
| Storage | `Texture2DArray`, slice = cascade (`DirectionalLightShadowCalculator.azsli:207`) | vertical atlas strip (`rage-source-shadows.md:53-55`) | 2048² pool atlas (`cryengine-shadows.md:68-69`) | none | **Skip array/atlas**; D3D9 has no texture arrays (`docs/SM3.0 D3D9 Limits and Restrictions.md`, sampler section). One plain texture per cascade |
| Depth format | `D32_FLOAT` caster target (`CascadedShadowmaps.pass:37`), sampled as float | `D32F` default (`rage-source-shadows.md:60`) | `D32F`/`D16`/`D24S8` (`cryengine-shadows.md:70-71`) | `R32F` + `D24S8` proven (`depthPrepass.cpp:152-176`) | **Keep ours**: `R32F` colour, never sample a D3D9 depth texture (`sun-shadow-design.md:114-121`) |
| Caster state | depth-only VS, `LessEqual`, hw bias 10/4 (`Shadowmap.shader:4-16`) | caster PS alpha-tests (`rage-source-shadows.md:209-211`) | hw depth+slope bias (`cryengine-shadows.md:253-254`) | prepass is the template (`depthPrepass.cpp:206-348`) | **Adopt** hw bias 10/4 as the starting point; keep the existing save/restore contract |
| PCF kernel | bicubic-approx 3x3/5x5/7x7 from 4/9/16 hw-compare taps, squared (`BicubicPcfFilters.azsli:22-178`) | 16-tap Poisson + RPDB default; SOFT16 PCSS-lite (`rage-source-shadows.md:179-189`) | rotated Poisson 4/8/16, `pow(x,2)` (`cryengine-shadows.md:117-131`) | none | **Adapt Atom's tap math to 4-tap Poisson** (already `sun-shadow-design.md:211-223`): manual compare, `pow(x,2)`. No hw compare in D3D9 |
| PCSS / contact hardening | **absent** (grep: no blocker search) | SOFT16 PCSS-lite only; real CHS via vendor libs (`rage-source-shadows.md:189`, `:198`) | optional blocker search, VeryHigh/DX10 gate (`cryengine-shadows.md:128-129`) | none | **Defer** (2-3 d); only worth it at quarter-res composite, after casters exist |
| ESM | full alternative path: `R32F` ESM + PCF fallback at 1.04, shift 87 (`ShadowParent.pass:150`; `ESM.azsli:15-21`) | not the default | not used for sun | none | **Skip**: light-leak, needs an extra blur pass, and PCF is enough at 1024² |
| Normal offset | `normal * bias * 2/size` (`NormalOffsetShadows.azsli:18-22`), default 2.5 | has it in IV (`rage-shadow-model.md:113-118`) | none (`cryengine-shadows.md:165-168`) | none | **Adopt** - one line, kills acne under PCF |
| Receiver-plane bias | ddx/ddy per tap, clamp `min(,0)` (`ReceiverPlaneDepthBias.azsli:16-43`) | in 16-tap kernel | not named | none | **Adopt in straight-line code only** (gradients illegal in varying flow control) |
| Slope bias | implemented but disabled (`DirectionalLightShadowCalculator.azsli:228`) | bias stack (`rage-source-shadows.md:157-168`) | per-cascade const/slope model (`cryengine-shadows.md:225-226`) | none | **Skip for now** - Atom itself found it artifact-prone (`:225-227`) |
| Cascades blend | optional, band 0.015 (`:333-344`, `:408`) | none (`rage-source-shadows.md:135-137`) | - | none | **Defer** until 2 cascades |
| Sun caching | `SetUseCachedShadows` via view flags (`ProjectedShadowFeatureProcessorInterface.h:77-84`) | - | - | - | **Adapt later** (1 d) if the caster cost matters |
| Composite | fullscreen mask + depth-aware blur, then material reads mask (`DirectionalLightShadow.azsli:130-141`) | separate `ShadowRender` full-screen | separate deferred mask pass | quarter-res SSAO/SSS chain in `postfx.cpp` | **Adopt the architecture**: shadow mask in a dedicated quarter-res pass, never in the PBR PS |
| Local-light shadows | projected atlas, mip-tree allocator (`ShadowmapAtlasLib.azsli:34-63`) | - | pool atlas | none (SA has decal/stencil) | **Skip** - low value for SA street lights, high cost |
| Transmission thickness | `GetThickness()` from depth delta (`DirectionalLightShadowCalculator.azsli:138-166`) | - | - | SSS blur exists | **Defer**; nice with SSS materials |
| Existing legacy shadows | none (engine-owned) | stencil volumes remain (`rage-source-shadows.md:240`) | - | `CShadows` decal + stencil under a state contract (`shadowContract.h:6-33`) | **Keep additive**: the sun map does not replace stencil shadows |

Ours-column anchors: no sun map - `src/render/shadows.h:43` (`SHADOW_MODE_MAP` "reserved
(M5)") and `sun-shadow-design.md:13-18`; legacy passes - `shadowContract.h:6-33`;
prepass - `src/render/depthPrepass.cpp:1`, caster gate `src/render/buildingPipe.cpp:3666-3673`;
shader budget - `docs/SM3.0 D3D9 Limits and Restrictions.md:278-279`
(`VehiclePBR_Modern` 1014 slots used / 1199 limit, `BuildingPBRPS` 760/1110).

---

## 3. The SM3.0 / D3D9-feasible subset

| Atom feature | D3D9 SM3.0? | Why | What to do instead |
|---|---|---|---|
| `Texture2DArray` cascades | **No** | no texture arrays in D3D9 | one `R32F` texture per cascade, bound to a distinct sampler |
| `SampleCmpLevelZero` hardware PCF | **No** | no compare samplers below D3D10; `__tex2DPCF` is a stub (`rage-source-shadows.md:203-205`) | manual compare: `texldl` + `cmp`/`mad` |
| `Gather` (2x2 fetch) | **No** | D3D11+ (used in `FullscreenShadow.azsl:122-123`) | 4 explicit taps |
| Compute-shader shadow pass | **No** | SM3.0 has no CS (`FullscreenShadow.azsl:153-173` is DX path only) | pixel shader at quarter res |
| 64-tap PCF | **Marginal** | `texldl` = 2 slots per 2D tap in ps_3_0; 64 taps = 128 slots plus compare math | 4 taps; 9 at most at quarter res |
| 4-cascade block in the PBR shader | **No** | per-cascade constants + dynamic indexing; PBR PS already 760-1014 slots | unroll at most 2 cascades, or keep it all in the composite |
| Atlas with array slices | **Partial** | atlas works (one viewport per pass), array slices do not | per-light pass + atlas tile if ever needed |
| `ddx_fine`/`ddy_fine` | **Yes** | ps_3_0 supports derivatives | RPDB allowed in straight-line code only |
| `R32F` sampling | **Queried** | filtering not guaranteed | `CheckDeviceFormat` + point taps fallback |
| Fullscreen mask + depth-aware blur | **Yes** | plain full-screen quads | quarter-res depth-aware blur is cheap |
| ESM (`R32F`, exp) | **Yes but** | needs a linear-filtered `R32F` and a blur; leaky | skip |

Net feasible design: a 1024² `R32F` sun map (+ `D24S8`), depth-only caster with hw bias
10/4, manual-compare 4-tap PCF with normal-offset and receiver-plane bias in a quarter-res
composite, optional second cascade and cascade blend band. This is `sun-shadow-design.md`'s
plan with three improvements taken from Atom.

---

## 4. Ranked implementation plan

Effort = developer-days for one dev familiar with the codebase, including in-game
verification (same unit as the source reports). "Value" is shadow quality gained per day.

| Rank | Item | Effort | Value | Depends on | Notes |
|---|---|---|---|---|---|
| 1 | Sun map M1: `R32F`+`D24S8` 1024², CE box + XY snap, caster pass from `buildingPipe` | 2-3 d | high | - | `sun-shadow-design.md:272-289` |
| 2 | Composite M2: quarter-res mask, 4-tap Poisson PCF, `pow(x,2)`, hash rotation | 2-3 d | high | 1 | `sun-shadow-design.md:290-304` |
| 3 | Normal-offset bias | 0.5 d | high | 1 | Atom `NormalOffsetShadows.azsli:18-22`, default 2.5 scaled by `2/size` |
| 4 | Bias/quality M3: hw depth+slope bias 10/4 start, RPDB in straight-line code, 2048² INI option | 1.5-2.5 d | high | 1,2 | Atom `Shadowmap.shader:12-16`, `ReceiverPlaneDepthBias.azsli:16-43` |
| 5 | Vehicle/ped casters M4 | 3-5 d | medium | 1 | `sun-shadow-design.md:322-335`; preserve c22/c23 contract |
| 6 | Second cascade + optional 0.015 blend band | 2-3 d | medium | 2,4 | Atom `DirectionalLightShadowCalculator.azsli:333-344`, `:408` |
| 7 | Shadow-map caching (skip caster when nothing moves) | 1 d | low | 1 | Atom `ProjectedShadowFeatureProcessorInterface.h:77-84` |
| 8 | Depth-aware fullscreen blur of the mask | 1-2 d | low | 2 | Atom `ShadowParent.pass:208-227`; our SSAO blur can host it |
| 9 | Thickness for SSS transmission | 1-2 d | low | 1,2 | Atom `DirectionalLightShadowCalculator.azsli:138-166` |
| 10 | PCSS-lite contact hardening (blocker search) | 2-3 d | low-medium | 2,6 | no Atom implementation to copy; use CE `ShadowCommon.cfi:256-310` (`cryengine-shadows.md:128`) |
| 11 | ESM path | 2 d | negative | 2 | leak + extra pass; Atom keeps it as an alternative, we should not |

Rank 1-4 is the recommended first slice: **6-9 d** for one sun cascade with good filtering,
matching `sun-shadow-design.md:337-340`. Ranks 6-8 are polish (~4-6 d). Rank 10 only after
multiple cascades exist.

---

## 5. Do not do

- **Do not port the Atom pipeline wholesale.** Texture arrays, compare samplers, `Gather`
  and compute are D3D11/DX12 primitives; the pass/atlas architecture does not survive the
  translation. Use Atom for math and defaults, ours for the target and pass shape.
- **Do not implement ESM first.** Atom ships both and its default filter is `None`
  (`DirectionalLightComponentConfig.h:112`); ESM buys softness at the price of light leaks
  and an extra blur pass.
- **Do not chase PCSS in Atom.** It is not there; CE/SOFT16 are the only references
  (`cryengine-shadows.md:128-132`; `rage-source-shadows.md:189`).
- **Do not copy Atom's 4-cascade constant block into the PBR shaders.** They are already at
  760/1014 slots (`docs/SM3.0 D3D9 Limits and Restrictions.md:278-279`).
- **Do not sample a `D32F`/`D16` depth texture as the shadow map.** Same rule as the RAGE/CE
  reports (`sun-shadow-design.md:114-121`).
- **Do not re-enable the INTZ depth hook.** Removed by user decision
  (`sun-shadow-design.md:262-264`).
- **Do not expect this to replace stencil shadows.** Atom has no such concept; ours keeps
  `CShadows` under the contract (`shadowContract.h:6-33`).

---

## 6. Open questions

1. Does the Atom `CascadedShadowmapsPass` cull casters per cascade? The pass asset shows
   only the `SkinnedMeshes` input (`CascadedShadowmaps.pass:27-31`); the .cpp is not
   shipped. If it does not, our per-cascade draw list must do it - cost matters at 3+ casts.
2. Atom's split ratio 0.9 at 100 m far clip: what cascade far depths does that give us for
   2 cascades? Arithmetic only - needs the split formula from the .cpp (not available).
   Derive from `SetShadowmapFrustumSplitSchemeRatio` semantics (`:89-98`) instead.
3. Is `R32F` linear filtering available on the target D3D9 device? Must be queried
   (`docs/SM3.0 D3D9 Limits and Restrictions.md:345-347`); decides whether the PCF taps use
   bilinear or point fetches.
4. Do the Atom bias defaults (0.0015 z, 2.5 normal) transfer to a 120 m box at 1024²? They
   are tuned for 4 cascades at 100 m; our texel size differs, so start there and A/B.
5. Does the depth-aware blur of the mask pay for itself at quarter res, or is 4-tap PCF
   already smooth enough? M2 acceptance decides.
