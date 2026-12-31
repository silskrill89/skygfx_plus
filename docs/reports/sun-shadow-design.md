# Single-cascade sun shadow map - design

Read-only design lane (SH1, Pool 4). This file is the only write. It designs **one** sun
shadow cascade for skygfx_plus from three verified sources:

- `docs/reports/rage-source-shadows.md` - GTA V CSM, verified against RAGE V source.
- `docs/reports/cryengine-shadows.md` - CryEngine GSM, verified against CE 3.8/5 source.
- `docs/reports/rage-shadow-model.md` - GTA IV shadow asm, mapped onto this project.

Tags: **[V-V]** RAGE V source, **[V-CE]** CE source, **[V-IV]** GTA IV asm,
**[V-PROJ]** this project, **[U]** derived by arithmetic or unverified.

The one-line conclusion first: **build a 1024² (optionally 2048²) `R32F` +
`D24S8` sun map with a CE-style camera-centred fixed box, CE XY texel snapping and a
RAGE-style orthographic depth range, render buildings and trees into it from the
existing `buildingPipe` gate, and evaluate 4-tap Poisson PCF in the quarter-res
composite pass - never in the PBR shaders.** Vehicles and peds are a later caster
extension.

---

## 1. What the sources establish (short form)

| Topic | RAGE V | CE 3.8/5 | GTA IV | Ours |
|---|---|---|---|---|
| Fit | min enclosing sphere of the frustum slice, ortho | fixed camera box, geometric growth, **perspective** sun | atlas, 4 cascades | none |
| Anchor | `rage-source-shadows.md:99-103` | `cryengine-shadows.md:79-106` | `rage-shadow-model.md:32-51` | - |
| Snap | hysteresis vs previous matrix | XY snap to 2×texel, Z off | - | - |
| Anchor | `rage-source-shadows.md:105-106` | `cryengine-shadows.md:95` | - | - |
| Depth | D32F default (D16 medium) | D32F / D16 / D24S8 | reversed depth | `R32F` + `D24S8` |
| Anchor | `rage-source-shadows.md:60` | `cryengine-shadows.md:70-71` | `rage-shadow-model.md:59-79` | `depthPrepass.cpp:152-176` |
| Filter | 16-tap Poisson + RPDB default | rotated Poisson 4/8/16 + hw compare | 4-tap hash-rotated; 16-tap Vogel | none |
| Anchor | `rage-source-shadows.md:181-197` | `cryengine-shadows.md:117-131` | `rage-shadow-model.md:97-109` | - |
| Receive | separate full-screen `ShadowRender` | separate deferred mask pass | inline in `gta_defaultPS1` | - |
| Anchor | `rage-source-shadows.md:147-151` | `cryengine-shadows.md:126-127` | `rage-shadow-model.md:76-79` | - |

Both modern engines evaluate sun shadows in a dedicated pass, not in the material
shaders (`rage-source-shadows.md:147-151`, `cryengine-shadows.md:126-127`). The GTA IV
asm is the exception because D3D9 RAGE had a forward/deferred hybrid (`rage-shadow-model.md:76-79`).

---

## 2. The design

### 2.1 Fitting the light-space ortho matrix - CE box vs RAGE sphere

**CE fixed box [V-CE]** (`cryengine-shadows.md:81-106`):

- focus = `camPos + (camDir with the sun component removed) * boxSize`
  (`LightEntity.cpp:297-300`, via `cryengine-shadows.md:90`);
- box = `AABB(focus - box, focus + box)` (`LightEntity.cpp:301`, via `:89`);
- each LOD grows by `e_GsmRangeStep` 3.0 from `e_GsmRange` 3.0 m (`:86-88`);
- sun projection is **perspective**, `fov = 2·atan(radius/DISTANCE_TO_THE_SUN)`
  (`LightEntity.cpp:601-604`, via `:93`) - we would replace it with ortho;
- snap: `mathMatrixLookAtSnap`, XY to `2 * texelWorldSize`, Z snap disabled
  (`ShadowUtils.cpp:445-505`, via `:95`).

**RAGE fit sphere [V-V]** (`rage-source-shadows.md:99-116`):

- each cascade is the minimum enclosing sphere of the camera frustum slice `[z0,z1]`
  then turned into a box (`RenderPhaseCascadeShadows.cpp:7672-7679`, `:7732-7734`,
  via `:101-103`);
- ortho viewport from that box (`CalcOrthoViewport`, `:2278-2344`, via `:104`);
- snap quantised against the **previous frame's** matrix (`:2293-2301`, `:8102-8126`,
  via `:105-106`);
- depth extents from the world height map and receiver height range
  (`:2313-2324`, defaults `worldHeight [-20,1500]`, `recvrHeight [-20,800]`,
  `:362-370`, via `:107-109`).

**Decision for one cascade: CE fixed box + XY snap, with RAGE's ortho and depth range.**

| Criterion | CE box | RAGE sphere |
|---|---|---|
| Code to write | ~20 lines (focus, box, snap) | ~150 (frustum slice, sphere fit, hysteresis, height map) |
| Stability | inherently stable, moves only with camera | stable only after snap hysteresis |
| Texel density | wastes corners of the frustum | tightest possible |
| State | none | previous matrix must persist across frames |

The CE box is the simpler and stable choice for a first cascade, and the design table
already ranks it "adopt CE's simpler box for stage A" and "adopt" the snap
(`cryengine-shadows.md:215-217`). The RAGE sphere's only real advantage is texel
density. Keep RAGE's ortho (`rage-source-shadows.md:104`) and its height-driven depth
extents (`:107-109`), and adopt the sphere fit in M3 **only if** the M2 texel-density
acceptance check fails. Do not implement both in M1.

Suggested box: half-extent 60 m around the focus (INI), giving a 120 m cross-section.
Depth range: `[-40, 250]` along the light axis around the focus, clamped like RAGE's
receiver height range (`rage-source-shadows.md:107-109`). CE's 3 m LOD0 is far too
small for us and RAGE's 256 m far split is far too large for one map
(`cryengine-shadows.md:345-347`).

### 2.2 Light matrix and texel snapping

1. Sun direction `L` from `pDirect` (`src/rw/gta.h:285`); the shader already receives it
   as `directDir` c12 (`shaders/ps/VehiclePBR_Modern.hlsl:36`).
2. Build `lightView = lookAt(focus, focus + L, up)`, `lightProj = ortho(-half, half,
   -half, half, near, far)`.
3. Snap: project `focus` into light space, quantise XY to whole texels
   (`floor(x * res / (2*half) + 0.5) * (2*half) / res`), rebuild the matrix. CE snaps XY
   only and disables Z snap (`cryengine-shadows.md:95`, `ShadowUtils.cpp:465-503`).
   RAGE does the same against the previous matrix (`rage-source-shadows.md:105-106`).
4. Upload matrix + depth range + cascade A/B constants once per frame.

Texel snapping is CPU-side matrix math, free on the GPU (`cryengine-shadows.md:252`).
It is the cheapest shimmer fix and the only part of "texel snap per CE" that belongs to
the receive path indirectly - the PCF lookup itself never snaps anything.

### 2.3 Target format, size, VRAM

**Format: `R32F` colour render target + `D24S8` depth-stencil**, the proven pair from
this project (`depthPrepass.cpp:152-176`). Reasons:

- `R32F` is already proven to create and render here (`depthPrepass.cpp:154-157`), with
  `A8R8G8B8` as the fallback (`:160-162`).
- Sampling a real depth texture in D3D9 needs INTZ or DF16/DF24 and
  `CheckDeviceFormat` (`docs/SM3.0 D3D9 Limits and Restrictions.md:164-174`, cited at
  `rage-shadow-model.md:263-265`); the INTZ hook was removed (`rage-shadow-model.md:224-239`).
- So: `R32F` colour + manual compare, never `D32F` (`cryengine-shadows.md:221`,
  `:270-271`; `rage-shadow-model.md:263-268`).
- CE and RAGE use `D32F`/`D16`/`D24S8` because they have D3D11-class compare samplers
  (`cryengine-shadows.md:70-71`; `rage-source-shadows.md:60`).

**Size: 1024² for M1, 2048² as an M3 option.**

| Size | `R32F` | `D24S8` | Total | Texel at 120 m box | At 100 m, 1080p, 60° vfov |
|---|---|---|---|---|---|
| 1024² | 4 MiB | 4 MiB | 8 MiB | 11.7 cm | ~1.1 screen px **[U]** |
| 2048² | 16 MiB | 16 MiB | 32 MiB | 5.9 cm | ~0.55 screen px **[U]** |

Arithmetic is **[U]**: 1024·1024·4 B = 4 MiB; `D24S8` is 4 B/px. For reference, CE's
2048² pool (`cryengine-shadows.md:68-69`) and RAGE's 640²×4 (6.25 MiB) or 1024²×4 atlas
(`rage-source-shadows.md:57-59`) are in the same range. 8 MiB for M1 is negligible;
32 MiB at 2048² is acceptable but should be an INI option, not the default.

One texture, one viewport - no atlas, no vertical strip (`rage-source-shadows.md:53-55`
describes the RAGE atlas; we do not need it for one cascade).

### 2.4 Caster render list

The existing caster is **buildings only**, drawn inside the `buildingPipe` PBR callback
(`buildingPipe.cpp:2885-2895`; `rage-shadow-model.md:203-222`). Trees already flow
through the same pipe via the tree-alpha PS (`buildingPipe.cpp:2861-2867`), so
"buildings + trees" is one gate, not two.

Priority order:

| Prio | Caster | Where | Milestone | Anchor |
|---|---|---|---|---|
| P0 | buildings, trees | `buildingPipe` PBR callback | M1 | `buildingPipe.cpp:2885-2895` |
| P1 | vehicles | `vehiclePipe` PBR callback | M4 | `rage-shadow-model.md:251`, `:297-309` |
| P2 | peds | ped pipe (no depth hook today) | M4+ | `rage-shadow-model.md:251` |

Caster pass rules:

- Depth-only PS writing `VPOS.z`; alpha-tested materials (trees) need the cutout, like
  RAGE's caster PS which writes `(1,1,1,alpha)` only for alpha-tested materials
  (`rage-source-shadows.md:209-211`).
- `DSS_LessEqual`, colour writes off, full state save/restore around the pass - the
  prepass is the template (`depthPrepass.cpp:206-348`).
- Hardware `D3DRS_DEPTHBIAS` + `D3DRS_SLOPESCALEDEPTHBIAS` on the caster pass
  (`cryengine-shadows.md:253-254`; RAGE's bias stack `rage-source-shadows.md:157-168`).
- Cull mode: keep the game's default cull in M1. CE/RAGE expose two-sided and
  cull-front variants (`rage-source-shadows.md:214`); SA geometry is often single-sided,
  so cull-front risks holes.
- Skip sky, transparent/blended effects, decals, and anything the main camera does not
  see. Skip while `gRenderingSpheremap` is set (the prepass already does:
  `buildingPipe.cpp:2885-2887`).

This is additive: SA's stencil shadow volumes still own the "real" shadows
(`rage-source-shadows.md:240`; `rage-shadow-model.md:168-199`).

### 2.5 How the existing quarter-res depth prepass relates

`depthPrepass.cpp` already renders a quarter-res `R32F` + `D24S8` target from the
building callback (`depthPrepass.cpp:128-201`, gate at `buildingPipe.cpp:2885-2895`).
It is **not** the shadow map and cannot be reused as one:

- different projection (camera depth vs light-space ortho) - explicitly ruled out at
  `rage-source-shadows.md:279-280`;
- it stores camera linear depth for SSAO/SSS/DOF, no shadow compare
  (`rage-shadow-model.md:220-222`).

What it **is** useful for: it is the receiver depth in the composite pass. The composite
reconstructs view/world position from it (the `GetViewPos` pattern already lives in
`shaders/ps/SSAO.hlsl:22-58`, referenced at `rage-shadow-model.md:326-327`). So the
prepass is the *receiver*, the new map is the *caster*, and they are deliberately
separate targets. Never publish the shadow map through the SSAO alias
(`rage-shadow-model.md:341-342`).

Caveat: the prepass is buildings-only today, so receivers (peds, vehicles) are holes
until it is extended (`rage-shadow-model.md:297-312`; `cryengine-shadows.md:293-299`).

### 2.6 The receive path in the PBR shaders

**Primary: a separate quarter-res composite pass** (`rage-source-shadows.md:242-244`,
`:234`; `cryengine-shadows.md:232`; `rage-shadow-model.md:355-357`). It reads the
prepass depth, evaluates the shadow mask, and feeds it into the SSAO/SSS chain. This is
the CE/RAGE architecture and keeps the cost out of the material shaders.

**If the lookup must go into a PBR shader, only `main_building()` gets it**
(`shaders/ps/VehiclePBR_Modern.hlsl:826`):

- insert after `NdotL` is computed (`:868`) and attenuate **only** `sunContrib` (`:886`)
  and the sun term of `specTotal` (`:896`);
- never touch `ambientColor` c24 (`:41`) or the clustered lights (`:912-931`) - ambient
  is unshadowed in RAGE IV too (`rage-shadow-model.md:155-162`);
- `main()` (vehicle) must not get it in M1-M3: vehicles do not cast yet
  (`rage-shadow-model.md:251`) and the vehicle PS is the largest shader
  (`dx9-sm30-limits.md:205`).

**Kernel: 4-tap Poisson, hash rotation, manual compare, `pow(x,2)` shaping.**

- CE uses a rotated Poisson disk at 4/8/16 taps (`cryengine-shadows.md:117-121`,
  `ShadowCommon.cfi:155-190`) and shapes with `pow(shadowTest, 2)`
  (`cryengine-shadows.md:125`, `ShadowCommon.cfi:310`).
- CE rotates with `rotrandom.dds` (`cryengine-shadows.md:122`, `ShadowCommon.cfi:93-124`);
  GTA IV's 4-tap filter derives rotation from a screen-position hash
  (`dp2add` + `frc` + `sincos`, `rage-shadow-model.md:99-102`). Use the hash in the
  composite: no extra sampler, and we have only 16 samplers total
  (`cryengine-shadows.md:238-241`).
- RAGE V's default is 16 taps + RPDB (`rage-source-shadows.md:181-189`); that is an SM4
  design - `__tex2DPCF` returns 0 below SM4 (`rage-source-shadows.md:203-205`). Do not
  port it.

**Register budget** (the brief quotes a 996-slot vehicle PS; this project's limit doc
records `VehiclePBR_Modern` at **1199** slots and `BuildingPBRPS` at 1110,
`dx9-sm30-limits.md:205-206`. Treat 996 as a per-entry figure **[U]**; the conclusion is
identical at either number):

| Item | Slots |
|---|---|
| 4 × `texldl` (2D = 2 slots each) | 8 |
| 4 offset `mad` + 4 compare (`sub`+`cmp`) | 8-12 |
| sum/average (3) + `pow` (1) + fade (2) | 6 |
| **Total** | **~22-26** |

Plus ~6 constant vectors (shadow matrix 4, A/B or params 1, depth range 1). `texldl` is
2 slots for 2D in ps_3_0 (`cryengine-shadows.md:240`). That fits the composite's 512
guaranteed slots easily, and even fits the building PS's remaining headroom - but it is
still the wrong place: the building PS is already 1110 slots
(`dx9-sm30-limits.md:206`) and the composite can be quarter-res
(`cryengine-shadows.md:348-350`).

---

## 3. SM3.0 / D3D9 constraints

| Constraint | Consequence | Anchor |
|---|---|---|
| No hardware PCF compare | manual compare only; `__tex2DPCF` is a stub below SM4 | `rage-source-shadows.md:203-205`; `cryengine-shadows.md:222`, `:267-269` |
| No guaranteed `D32F` sampling | use `R32F` colour + `D24S8` DS | `cryengine-shadows.md:270-271`; `rage-shadow-model.md:263-268` |
| INTZ depth hook removed | no readable game depth; build our own | `depthhook.h:1-51`, via `rage-shadow-model.md:224-239` |
| `texldl` = 2 slots (2D) | 4 taps = 8 slots; 16 taps = 32 | `cryengine-shadows.md:240` |
| 512 guaranteed instruction slots | composite is fine; PBR shaders are already 1110-1247 | `dx9-sm30-limits.md:9`, `:29`, `:205-206` |
| 224 ps constants, 16 samplers, 32 temps | 4-tap + 6 constants fits; no room for a 4-cascade block in a PBR shader | `cryengine-shadows.md:238-241` |
| No texture arrays, one viewport per pass | no RAGE vertical atlas / CE pool | `cryengine-shadows.md:274`; `rage-source-shadows.md:53-56` |
| No dynamic `c#` indexing | per-cascade constants must be unrolled (matters at 2+ cascades) | `cryengine-shadows.md:241`; `rage-shadow-model.md:150-153` |
| Gradients illegal inside varying flow control | no RPDB / `dsx`/`dsy` inside an `if` in M1 | `rage-shadow-model.md:257` |
| `R32F` linear filtering not guaranteed | query `D3DUSAGE_QUERY_FILTER`; else point taps | `cryengine-shadows.md:323-324` |
| No MSAA depth resolve | DS must be non-MSAA, same size as the colour RT | `depthPrepass.cpp:167-176`; `cryengine-shadows.md:241` |

The INTZ removal is a decision, not a bug: `depthHookEnable` was removed 2026-12-20 by
user decision (`rage-shadow-model.md:230-231`). Do not re-litigate it in this feature.

---

## 4. Milestones M1-M4

Effort is developer-days for one familiar dev, including in-game verification (same unit
as the source reports).

### M1 - target, matrix, caster pass (2-3 d)

| Work | Detail |
|---|---|
| New `csm.cpp/h` | 1024² `R32F` + `D24S8`, modeled on `depthPrepass.cpp:128-201`; never the SSAO alias |
| Light matrix | CE fixed box (`cryengine-shadows.md:89-90`), ortho (`rage-source-shadows.md:104`), XY snap (`cryengine-shadows.md:95`), RAGE depth extent (`rage-source-shadows.md:107-109`) |
| Caster pass | reuse the `buildingPipe.cpp:2885-2895` gate; depth-only PS; hw depth+slope bias; `DSS_LessEqual`; full save/restore |
| Debug | temporary render of the map to screen (or `skygfx_dbg.log` stats) |

Acceptance:

- the map shows correct building/tree silhouettes for the current sun direction
  (`pDirect`, `src/rw/gta.h:285`);
- with the feature off, the frame is bit-identical to today;
- no state leak after the pass (A/B frame diff), matching the prepass contract
  (`depthPrepass.cpp:316-348`);
- 10 min in-game, no crash, no device-lost regression.

### M2 - composite pass, 4-tap PCF (2-3 d)

| Work | Detail |
|---|---|
| Composite PS | quarter-res; reconstruct position from prepass depth (`SSAO.hlsl:22-58`); containment select (`rage-source-shadows.md:118-131`); fade 0.5..1.0 (`:139-140`); 4-tap Poisson with hash rotation (`rage-shadow-model.md:99-102`); `pow(x,2)` (`cryengine-shadows.md:125`) |
| Hook | into the SSAO/SSS chain in `postfx.cpp` (`DrawSSAO_Overhaul`, `postfx.cpp:6717`) |
| Composite decision | ambient-only vs final multiply; start ambient-only (RAGE IV is unshadowed ambient, `rage-shadow-model.md:155-162`) |

Acceptance:

- visible ground/building shadows from buildings and trees;
- acne at default bias below an agreed A/B threshold, no banding;
- toggleable at runtime, INI default off;
- ≤ 1 ms at 1080p (quarter-res composite);
- no PBR shader source change.

### M3 - bias and quality (2-3 d)

| Work | Detail |
|---|---|
| Bias | hw depth+slope bias scaled by cascade extent (`rage-source-shadows.md:157-168`), CE per-cascade const/slope ratio model (`cryengine-shadows.md:225-226`), receiver-plane bias only in straight-line code |
| Resolution | 2048² INI option; A/B against 1024² |
| Fit | switch to RAGE sphere fit **only if** M2 texel density fails (`rage-source-shadows.md:99-116`) |
| Shimmer | verify hysteresis during a camera pan (`rage-source-shadows.md:105-106`) |

Acceptance:

- peter-panning ≤ 1 texel at 100 m;
- no visible shimmer while panning;
- VRAM ≤ 32 MiB with the 2048² option;
- documented 1024 vs 2048 screenshots and frame-time delta.

### M4 - more casters (3-5 d)

| Work | Detail |
|---|---|
| Vehicles | caster draw from the `vehiclePipe` PBR callback; must preserve the `pipeUploadPBR` c22/c23 contract (`pipelinecommon.cpp:1262`; `cryengine-shadows.md:342-344`) |
| Peds | ped-pipe caster hook (none exists today, `rage-shadow-model.md:251`) |
| Optional | second cascade (`rage-source-shadows.md:261-273`) only after this lands |

Acceptance:

- vehicle shadow follows the car, ped shadows appear;
- each new pipe restores state exactly (A/B frame diff per pipe);
- no c22/c23 regression (vehicle shading identical with the feature off);
- caster + composite ≤ 2 ms at 1080p.

Totals: ~7-9 d for M1-M3, ~10-14 d through M4. This brackets the earlier estimates:
~8.5-10 d for a single-cascade stage plus 3-5 d for vehicle/ped casters
(`rage-source-shadows.md:246-273`) and the Stage 2 range of the CE report
(`cryengine-shadows.md:300-316`).

---

## 5. Do not do

- **Do not put PCF or cascade selection in `main()` (vehicle PS).** It is the largest
  shader (1199 slots, `dx9-sm30-limits.md:205`) and vehicles do not cast yet
  (`rage-shadow-model.md:251`). The same applies to any CSM in the PBR shaders
  (`rage-shadow-model.md:355-357`; `cryengine-shadows.md:331-333`).
- **Do not reuse the SSAO depth alias for the shadow map.** `rage-shadow-model.md:341-342`.
- **Do not re-introduce the INTZ depth hook.** Removed by user decision
  (`rage-shadow-model.md:224-239`, `:358-360`).
- **Do not sample a `D32F`/`D16` depth texture as the shadow map.** Needs INTZ/DF
  (`cryengine-shadows.md:270-271`).
- **Do not use the prepass depth as the shadow depth** (different projection)
  (`rage-source-shadows.md:279-280`).
- **Do not add cascade blending.** GTA V does not blend either
  (`rage-source-shadows.md:135-137`, `:271`).
- **Do not implement normal offset in M1.** It is dead code in the GTA V build
  (`rage-source-shadows.md:173-177`); CE has none at all (`cryengine-shadows.md:165-168`).
  It exists only if a later cascade needs it (GTA IV has it, `rage-shadow-model.md:113-118`).
- **Do not do PCSS/contact hardening before casters exist.** `cryengine-shadows.md:307`;
  `rage-shadow-model.md:258`.
- **Do not add a 4th cascade before ped/vehicle casters exist.**
  `rage-source-shadows.md:271-273`.
- **Do not port the CE pool/atlas or local-light cube shadows.** D3D9 has one viewport
  (`cryengine-shadows.md:274`, `:328-329`).
- **Do not render sky, terrain, transparent blends or decals into the caster pass.**
  RAGE casts world/characters/vehicles only (`rage-source-shadows.md:207-220`); CE does
  nothing special for terrain (`cryengine-shadows.md:74-75`, `:234`).
- **Do not hook a new pipe without replicating its PBR constant contract.**
  `cryengine-shadows.md:342-344`; `pipelinecommon.cpp:1262`.
- **Do not assume `R32F` linear filtering exists.** Query the device format
  (`cryengine-shadows.md:323-324`).
- **Do not expect this to replace the stencil shadows.** It is additive
  (`rage-source-shadows.md:240`).

---

## 6. Open questions

1. Cheapest useful map size at SA draw distances: 1024² vs 2048² depends on the final
   box size (`cryengine-shadows.md:345-347`). Resolved by the M3 A/B.
2. Composite at quarter res or native? Our only depth is quarter res
   (`cryengine-shadows.md:348-350`).
3. Does the game's stencil pass tolerate a rasterizer depth-bias change around it
   (`cryengine-shadows.md:340-342`)? M3 in-game A/B.
4. Can the prepass be extended to vehicles without breaking the c22/c23 contract
   (`cryengine-shadows.md:343-344`)? M4.
5. Ambient-only vs final multiply for the shadow composite - same split question as AO
   (`rage-shadow-model.md:163-164`, `:324-331`). M2.
