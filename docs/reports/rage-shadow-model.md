# RAGE shadow model → mapped onto skygfx_plus

Scope: how RAGE does shadows (CSM, bias, PCF, capsule/contact shadows, AO interplay),
what of it is actually present in local sources, and which parts can be built here
under RW 3.6 + SM3.0. Read-only lane: no `src/` edits.

Verification tags used on every claim:

- **[V-IV]** verified in real RAGE shader source present at
  `E:/SDKs/GTAIV.EFLC.FusionShaders` (GTA IV, RAGE, D3D9 / SM3.0).
- **[V-PROJ]** verified in this project's source.
- **[U]** unverified - documented/community GTA V behaviour, no RAGE V source
  is present locally. Treat as a hypothesis to test, not a fact.

## 0. Sources actually available

| Source | Engine | What it gives | Status |
|---|---|---|---|
| `E:/SDKs/GTAIV.EFLC.FusionShaders` | RAGE (GTA IV), D3D9 SM3.0 | Real cascade shadow generation, conversion, receiver filter (PCF/PCSS), bias, atlas code | **[V-IV]** |
| `E:/SDKs/GTAIV.EFLC.FusionFix` | RAGE (GTA IV) | Only a README/utility mentions shadows - no shadow implementation | **[V-IV]** |
| `E:/SDKs/fivem/ext/native-decls/SetLightShadowDetails.md`, `SetLightShadowFadeDistance.md` | RAGE (GTA V) | GTA V per-light shadow parameters: flags, distance, fade, depth-bias scale | Native docs only - behaviour is **[U]** |
| `E:/SDKs/RW36_031126`, `Renderware 3.7 SDK` | RenderWare | RW 3.6 render-state / raster API our hooks sit on | Context for constraints |
| `docs/plans/dx9-sm30-limits.md`, `docs/SM3.0 D3D9 Limits and Restrictions.md` | - | ps_3_0/vs_3_0 budgets | Project reference |

No GTA V RAGE shader source, RDR2 source, or decompiled RAGE V shadow code exists in
`E:/SDKs` (the directory listing has no GTA V / RDR / RAGE SDK). GTA IV is the only
RAGE title with readable shadow shaders, and it is the closest documented model of
the family. Every GTA V-specific statement below is therefore tagged **[U]**.

## 1. The RAGE shadow model as evidenced

### 1.1 Cascaded shadow maps packed in one atlas  **[V-IV]**

GTA IV's RAGE pipeline renders a directional sun shadow map as **four cascades in a
single atlas** and selects/blends between them per pixel:

- `gta_defaultPS1.asm:173` - `mad r21, r5, c110.yyyw, -r5.yzww // shadow cascade mask`
  builds a 4-component mask from the view depth against the cascade split vector.
- `gta_defaultPS1.asm:175-197` - cascade ranges from `gFacetCentre` (`c54`) and
  `gShadowParam18192021.w` (`c53.w`), then a `lrp` blend of the current and next
  cascade's scale/offset over a transition band (`v9.w` = view-space distance).
- `gta_defaultPS1.asm:211-215` - "fix pixels leaking into other cascades": taps are
  clamped to the selected cascade's atlas rectangle (`max/min` against `r20.z/w`).
- `win32_30_nv8/shadowZ/shadowZVS0.asm` - per-cascade branch; `facetMask[4]` is indexed
  with `mova a0.x` from `frac(c56.y)` and multiplies the cascade scale.
- `snippets/ShaderManager.xml:13` - `shadowmap_res = 1280` (the atlas resolution knob).

Shadow matrix constants: `gShadowMatrix c60-c63`, `gShadowParam0123 c57`,
`gShadowParam14151617 c56`, `gShadowParam4567 c58`, `gShadowParam891113 c59`
(`gta_defaultPS1.asm:83-89`). This is the standard CSM packing: one light-space matrix
plus per-cascade scale/offset/bias packed into float4 parameter blocks.

GTA V keeps the same family design (CSM for the sun) but the local sources cannot prove
cascade count, split scheme or atlas layout **[U]**. The FiveM native decls show GTA V
exposes per-light `shadowDistance`, `shadowFade` and `shadowDepthBiasScale`
(`SetLightShadowDetails.md`) - evidence that distance/fade/bias are runtime-tunable
parameters in RAGE V **[U]** (the natives are real API; what the engine does with them is not verifiable here).

### 1.2 Shadow-map generation: depth-only, reversed  **[V-IV]**

`cascadeGenVS0.asm:12-28` transforms the vertex by `gWorld` then `gShadowMatrix` and
writes:

```
min r0.z, r0.z, c4.x        // clamp to near plane
add o0.z, -r0.z, c4.x       // reversed depth: 1 - z
mad o0.xyw, r0.xyzx, c4.xxzy, c4.yyzx
mov o1.x, r0.w             // w = linear view depth for the PS
```

`cascadeGenPS1.asm` writes `oC0 = v0.x` to every channel. So the shadow map stores a
reversed, normalized light-space depth, with the linear depth also passed to the pixel
shader. The vertex shader has a skinned twin (`cascadeGenVS1.asm`) with `gBoneMtx[48]`
- i.e. characters cast into the same cascades **[V-IV]**.

The receiver samples this map at `s15` (`gShadowZSamplerDir`, `gta_defaultPS1.asm:149`,
`deferred_lightingPS1.asm:57`), and the GTA IV deferred lighting pass (`deferred_lightingPS1.asm`)
samples the G-buffer (`s0-s4`) plus the stencil texture (`s6`, `GBufferStencilTextureSampler`)
alongside the shadow map.

### 1.3 Depth conversion / pre-filter of the shadow map  **[V-IV]**

`win32_30_nv8/cascadeConvert/`:

- `cascadeConvertPS2.asm` - depth remap: `mad r0.x, r0.x, -c139.x, c139.y` with
  `c139 = {0.0005, 0.5}` → `d' = 0.5 - 0.0005*d`. This is a constant depth-bias/remap
  baked into the stored shadow map, plus a normalized signed range.
- `cascadeConvertPS3.asm` / `PS4.asm` - a 9-tap blur of the shadow map using
  `gShadowParam18192021.x/.y` as per-cascade texel size (Vogel/3x3 pattern around
  `v0`). Applied per cascade, with different texel scales.
- `cascadeConvertPS5.asm` - plain copy (1 tap).
- `cascadeConvertPS1.asm` - writes a constant `-3.4e38` (invalid far value) to clear.

This is the "convert" pass between cascade generation and lighting: depth remap, then
an optional pre-blur for the cheaper cascades.

### 1.4 PCF filtering  **[V-IV]**

- `snippets/Original_Shadow_Filter.asm:3-30` - 4 rotated taps: rotation from a
  screen-position hash (`dp2add` + `frc` + `sincos`), `blur factor` from `c112.x = 3`,
  offsets `{0.75, -0.5, 0.5}` and `{-0.25, 1, -1}`; then `add r25, r1.z, -r25` (depth
  compare) and `dp4 ... -c110.x` (average of the four comparisons).
- `snippets/Custom_Shadow_Filter.asm:1-109` - 16 taps on a **Vogel disk**
  (`c130-c137` = 16 2D offsets), rotated by **blue noise** (`texld r24, r24, s10`) or
  interleaved gradient noise (commented alternative, `c138`). Each group of four taps
  is one `texldl` pair (2D → 2 slots per tap in SM3.0).
- `gta_defaultPS1.asm:226-333` - the same 16-tap Vogel PCF inline, with
  `if_eq -c218_abs.z, c218_abs.z` selecting a cheap blur (`c218.x`) vs the full filter.
  Uses `texldl` (explicit LOD) so the gradient restriction never applies.

### 1.5 Shadow bias  **[V-IV]**

Three bias layers are visible:

1. **Normal-offset bias** (`gta_defaultPS1.asm:199-203`):
   `mul r20.xy, r20.xy, c53.z` (scale with shadow resolution) → `c218_abs.y`
   (project setting) → `c223.y` (FOV scale) → `mad r4.xyz, r22, r20.x, r4` where `r22`
   is the normal transformed into shadow space (`gta_defaultPS1.asm:159-161`).
2. **Receiver-plane depth bias** (`snippets/Receiver_Plane_Depth_Bias.asm:1-14`):
   `dsx`/`dsy` of `(uv, lightDepth)`, cross product, reciprocal, then
   `dot(planeNormal, offset)` added to light depth. This is the AMD/Isidoro
   presentation method - it replaces a constant bias by a geometric one.
3. **PCSS penumbra-scaled bias** (`snippets/Contact_Hardening_Shadows.asm:145-155`):
   `mad r1.z, r25.x, r25.y, r1.z` with `r25.y = texel * c138.w * c223.y` - extra bias
   proportional to penumbra width, to avoid haloing.

The shadow map also carries the baked `0.5 - 0.0005*d` remap (§1.3), and `c139.x =
0.0005` reappears at `gta_defaultPS1.asm:205` (`mad r4.z, r4.z, -c139.x, c139.y`).

### 1.6 PCSS / contact-hardening  **[V-IV]**

`snippets/Contact_Hardening_Shadows.asm:1-155` implements percentage-closer soft
shadows:

- blocker search over the Vogel taps (`add r23, r24, -r1.z`, `cmp`, `dp4` blocker sum
  and count, lines 44-47, 71-75, 99-103, 127-131),
- if any blocker: `avgBlocker = sum/count`, `penumbra = (receiver - avgBlocker) *
  lightSize / avgBlocker` (`add r25.y, -r25.x, c139.x`, `rcp`, `mul`), clamped to
  `c138.y` (max blur) and floored at `c138.z` (min blur),
- `c138 = {lightSize, maxBlur, minBlur, extraBias}`; the filter radius is
  `r20.xy * penumbra` and the bias grows with it,
- the factor is reduced for later cascades (`c138` comment: "Factor is reduced for
  later cascades to improve consistency").

### 1.7 Capsule shadows  **[U]**

GTA V uses capsule/analytic shadows for characters in addition to the shadow map
(common RAGE V technique). No source is present locally to verify this. Under SM3.0
the shape would be: a CPU-built capsule list per skeleton, uploaded as constants or a
data texture, evaluated analytically in the PS. ps_3_0 cannot index `c#` dynamically
(`docs/plans/dx9-sm30-limits.md` §2), so it would need a data texture read with a
`loop`/`aL` or a fully unrolled fixed capsule count. Marked **[U]** and not recommended
here (see §4).

### 1.8 AO interplay  **[V-IV partial]**

- In `gta_defaultPS1.asm:154-156` the ambient term is hemispheric:
  `mad_sat r1.x, r2.z, c0.x, c0.y` mixes `gLightAmbient0/1` by normal.z. The shadow
  factor multiplies only the directional term; ambient is not shadowed.
- `deferred_lightingPS1.asm` samples the G-buffer stencil texture (`s6`) which in RAGE
  IV carries material/AO-ish data, but the local asm alone cannot prove SSAO is
  ambient-only. In RAGE V, AO is documented as applied to ambient/indirect **[U]**.
- Our own SSAO is a **final-colour multiply**, not ambient-only:
  `postfx.cpp:6880-6903` (`SRCBLEND=ZERO`, `DESTBLEND=SRCCOLOR`, "Photoshop multiply").

## 2. Our current shadow systems

### 2.1 Stencil shadow volumes + the shadow state contract  **[V-PROJ]**

SA draws its shadows as stencil shadow volumes (`CShadows`) plus projected decals.
The relevant hooks:

- `src/render/shadowContract.h:28-34` - `ShadowContract_Run` and
  `ShadowContract_InstallHooks`.
- `src/render/shadowContract.cpp:288-293` - four byte-verified `E8` call sites:
  `0x53E0C3` / `0x53DDE4` → `CShadows::RenderStaticShadows` (`0x708300`),
  `0x53E0C8` / `0x53DDF2` → `CShadows::RenderStoredShadows` (`0x70A960`).
- `src/render/shadowContract.cpp:204-262` - the stencil pass at `0x7113B0` hooked via
  an 8-byte trampoline, wrapped in `stateTxnBeginCapture` so the pass's own stencil
  setup is untouched, and a local `StencilBlock` save/restore
  (`shadowContract.cpp:55-112`) for the extended state block.
- `src/render/statecontract.cpp:60-124` - the state columns, including the extended
  stencil block (`D3DRS_STENCIL*`, two-sided/CCW, shade mode, texture raster).
- `src/render/statecontract.cpp:189-207` - `SP_ShadowDecal` profile:
  blend `SRCALPHA/INVSRCALPHA`, `ZWRITE off`, `ZENABLE on`, `ZFUNC LESSEQUAL`,
  alpha-test on `GREATEREQUAL@0`, CCW cull, fog off; `SP_Multiply` follows.
- `src/core/main.cpp:4247-4249` - `shadowContractEnable` read from INI, clamped, and
  **default 0** (`debugmenu_ui.cpp:2597`).
- `src/core/main.cpp:5414-5420` - `GetFxQuality_ped` hooks at `0x5E675E/0x5E676D/
  0x706BC4/0x706BD3` and `GetFxQuality_stencil` at `0x7113B8/0x711D95/0x70F9B8`.
- `src/core/main.cpp:5448-5480` - `fixShadows`: 13 static z-offset operands patched
  from `0.06` to `0.0` and `0x8CD4F0` (z-hack near-plane multiplier) `2.0 → 256.0`;
  with `fixShadows=0` the PC constants stay. This is our only bias knob, and it is a
  compile-time/startup constant, not slope-scaled.

Current defect evidence: `docs/artifacts/intro-shadows-analysis.md:74-121` ranks
opaque black shadow-volume slabs (≈20/55 frames), detached vehicle shadow skirts,
missing ground shadows and hard blob decals. The contract that exists for exactly
this is disabled by default.

### 2.2 Depth prepass prototype  **[V-PROJ]**

`src/render/depthPrepass.cpp`:

- `depthPrepass.cpp:37-53` - own targets: quarter-res `R32F` colour RT (fallback
  `A8R8G8B8`) plus a matching non-MSAA `D24S8` (fallback `D16`) depth-stencil, PS from
  `IDR_DEPTHPREPASSPS`.
- `depthPrepass.cpp:128-201` - `QuarterDepth_TargetCreate`: `(screenW+3)/4` size,
  render-target usage, publishes the RT as the `g_ssaoDepthTex` alias.
- `depthPrepass.cpp:206-311` - `QuarterDepth_Begin`: saves RT/DS/viewport and 11 render
  states, binds, clears once per frame (colour 1.0 = far, depth 1.0), sets z/zwrite/
  LESSEQUAL, disables alpha/stencil/scissor, uploads depth-basis constants c220-c222.
- `depthPrepass.cpp:316-348` - `QuarterDepth_End`: exact restore, SEH-guarded.
- `src/render/buildingPipe.cpp:2724-2734` - the only invocation: building PBR meshes,
  PBR VS bound, main camera only (`(RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera`
  and `!gRenderingSpheremap`), skipped for the fallback VS.
- `depthPrepass.h:1-33` - contract: fail-closed, no game depth-stencil read/bound/
  substituted.

This is structurally the same idea as RAGE's `cascadeGen` depth-only pass, but at
quarter res, one cascade, buildings only, and with no shadow compare - it currently
feeds SSAO/SSS/DOF, not shadows.

### 2.3 Depth-hook removal decision  **[V-PROJ]**

- `src/render/depthhook.h:1-51` - "DEPTH HOOK REMOVED - deferred indefinitely":
  no hook armed, no INTZ created, accessors always NULL/0,
  `DepthHook_IsDepthUnavailable()` always true.
- `docs/MASTER-TODO.md:41-55` - depth-based postfx features (SSAO depth, normal
  buffer, velocity, SSS, height fog, god rays, DOF) deferred indefinitely;
  `depthHookEnable` removed 2026-12-20 by user decision.
- `src/render/postfx.cpp:5828-5878` - `RefreshSSAODepthAlias`: when
  `depthPrepassEnable` is on it returns early and relies on the prepass alias;
  otherwise it logs "depth hook removed - no INTZ alias" and SSAO consumers disable.

Consequence for shadows: there is **no readable game depth buffer** any more. Any
depth-based shadow technique must either (a) build its own depth (the prepass), or
(b) render its own caster depth (a shadow map). RAGE's receiver-side tricks assume a
full-scene depth source; ours only has buildings at quarter res.

## 3. Technique-by-technique feasibility (RW 3.6 + SM3.0)

Constraints from `docs/plans/dx9-sm30-limits.md`: ps_3_0 = 512 guaranteed instruction
slots (our PBR shaders are already 1110-1247), 224 ps constants, 16 samplers, 32 temps,
`texldl` = 2 slots (2D), no dynamic `c#` indexing, gradient ops illegal inside varying
flow control. RW 3.6 gives us D3D9 state blocks/raster hooks and no modern RT features
beyond what D3D9 exposes.

| RAGE technique | What it needs | Feasible? | What we would change |
|---|---|---|---|
| CSM cascade depth render (§1.1-1.2) | Full-scene caster geometry in every cascade, per-cascade VS matrices, depth RT | **Partial** | The prepass already renders a depth-only target from the building callback (`buildingPipe.cpp:2724-2734`); we lack ped/vehicle/foliage casters (no hook in those pipes for a depth pass, and no game depth). 4 cascades × quarter-res = tiny RT cost, but 4× draw calls of the world. |
| Atlas + cascade select/blend (§1.1) | Per-cascade scale/offset constants, view depth | **Yes** (in a dedicated PS) | A new fullscreen shadow-composite PS with 4 constant blocks; do not add to the 1199-slot PBR shaders. |
| Reversed depth + linear w (§1.2) | vs_3_0 output semantics | **Yes** | DepthPrepass.hlsl already writes VPOS.z; a shadow VS would write `1-z` and `w`. |
| Shadow-map depth remap/pre-blur (§1.3) | `mad` + 9-tap blur | **Yes** | Trivial ps_3_0; 9 taps = 9 slots + ALU. |
| PCF 4/16-tap Vogel (§1.4) | Depth texture sampler + `texldl` | **Yes** | 16 taps = 16 `texldl` (32 slots) + compare ALU; fits a dedicated pass, not the PBR shaders. Needs a depth-texture-readable format (see risk below). |
| Normal-offset bias (§1.5) | Normal in shadow space, FOV/resolution scale | **Yes** | VS-side math; constants already exist in our light upload path (`pipelinecommon.cpp`). |
| Receiver-plane bias (§1.5) | `dsx`/`dsy` on `(uv, depth)` | **Yes, with care** | Must sit outside varying flow control (`dx9-sm30-limits.md` §6); no `if` around the gradients. |
| PCSS blocker search (§1.6) | 2× the taps + division | **Yes at low res** | ~48 taps at quarter res is affordable as its own pass; too heavy for the PBR shaders. |
| Capsule shadows (§1.7) | Bone/skeleton CPU work, capsule buffer, dynamic indexing | **Partial / not worth it** | No dynamic `c#` indexing; would need a data texture + `loop aL` (max 4 nested) or a fixed unrolled capsule count. High effort, ped-only payoff. |
| AO interplay (§1.8) | Separate ambient vs direct | **Partial** | Our SSAO multiplies final colour (`postfx.cpp:6890-6918`). Ambient-only AO would need the AO applied inside the PBR shaders where ambient is a uniform (`buildingPBR` c4 ambient; `VehiclePBR_Modern` c24), not as a screen multiply. |
| Shadow atlas seam fix (§1.1) | `shadowSmartBlit` | N/A until we have an atlas | - |

Hardware note: sampling a depth-stencil surface as a texture in D3D9 requires INTZ
(IHV FourCC) or DF16/DF24/DF24S and `CheckDeviceFormat` (`docs/SM3.0 D3D9 Limits and
Restrictions.md:164-174`). The removed INTZ hook is exactly this path
(`depthhook.h:1-13`). A shadow map that we render ourselves into `R32F` (proven to
work: `depthPrepass.cpp:154-157`) avoids INTZ entirely and does manual depth compare -
the safest route here.

## 4. Ranked top 5 implementable improvements

Ranked by value / effort under our constraints. Effort is engineering effort in
days for one familiar developer, including in-game verification.

### 1. Enable and stabilise the shadow state contract (S, 1-2 d)

- **Maps to RAGE:** state hygiene around the shadow pass; RAGE's shadow passes
  assume a clean pre-pass state (its constants are uploaded per pass, not inherited).
- **Why first:** the contract already exists and is disabled by default; the
  intro-shadows analysis attributes the critical black slabs to exactly this leak.
- **Anchors:** `src/core/main.cpp:4247-4249` (default 0),
  `src/render/shadowContract.cpp:267-322` (install), `shadowContract.cpp:204-262`
  (stencil trampoline), `src/render/statecontract.cpp:189-207` (`SP_ShadowDecal`),
  `src/core/main.cpp:1480-1500` (probe hook).
- **Risk:** low code-wise; medium verification effort (needs a shadow-heavy frame).

### 2. Adopt RAGE's bias model for the stencil shadow path (S, 0.5-1 d)

- **Maps to RAGE:** normal-offset + receiver-plane/slope-scaled bias (§1.5),
  replacing our static `0.06 → 0.0` patch.
- **Why:** cheapest visible quality win; acne/hard banding are a constant-bias
  artefact. A per-frame scale from FOV/near plane is possible without new shaders.
- **Anchors:** `src/core/main.cpp:5448-5480` (13 static operands + `0x8CD4F0`),
  `docs/artifacts/intro-shadows-analysis.md:119-121` (acne evidence).
- **Risk:** low; keep `fixShadows` as the on/off and make the offset a runtime float.

### 3. Extend the quarter-res depth prepass to all opaque pipes (M, 3-5 d)

- **Maps to RAGE:** the depth source every RAGE shadow/contact pass assumes
  (`cascadeGen` renders all casters; receivers read G-buffer depth). Our prepass is
  buildings-only.
- **Why:** it is the enabler for contact shadows and for any screen-space shadow
  work; currently `depthPrepass.cpp` runs only when the building PBR callback draws
  (`buildingPipe.cpp:2724-2734`), so peds, vehicles and non-PBR buildings are holes
  in the depth.
- **Anchors:** `src/render/depthPrepass.cpp:128-201` (targets), `206-311` (begin),
  `316-348` (end), `src/render/buildingPipe.cpp:2724-2734` (gate + call),
  `src/render/vehiclePipe.cpp` (vehicle PBR callback - add the same call),
  `src/render/postfx.cpp:5828-5878` (alias lifecycle).
- **Risk:** medium: each new pipe must save/restore state exactly (the prepass does,
  but the caller's state differs per pipe); a wrong gate produces depth from
  reflections (the existing `gRenderingSpheremap` guard exists for this).

### 4. Screen-space contact shadows from the prepass depth (M-L, 4-6 d)

- **Maps to RAGE:** PCSS/contact-hardening intent (§1.6) + AO interplay (§1.8),
  without needing a real sun shadow map.
- **Why:** it is the only RAGE-style soft-shadow technique that works with our
  existing depth source and SM3.0, and it addresses the "missing ground shadow"
  class by darkening contact regions.
- **Shape:** ray-march the quarter-res depth along the sun direction (from timecyc
  `pDirect`), 6-8 steps, ps_3_0; composite before/with SSAO. `texldl` only if LOD is
  needed; keep gradients out of branches.
- **Anchors:** `src/render/postfx.cpp:6522-6934` (`DrawSSAO_Overhaul`), `6880-6918`
  (multiply composite - decide whether contact shadow multiplies ambient-only),
  `shaders/ps/SSAO.hlsl:22-58` (depth sampler + `GetViewPos` reconstruction to
  reuse), `resources/resource.h` / `resources/resource.rc` (new `IDR_*`),
  `src/render/depthPrepass.cpp:37-53`.
- **Risk:** medium-high: the depth has no sky/skinned geometry yet (item 3 is a
  prerequisite), and the AO multiply is on final colour, so contact shadow will
  darken direct light too unless the composite is split.

### 5. Single-cascade sun shadow map for building geometry (L, 7-10 d)

- **Maps to RAGE:** CSM-lite (§1.1-1.2): one cascade, depth-only render, PCF 4-tap,
  normal-offset bias, sampled in `main_building` to attenuate the directional term.
- **Why:** it is the smallest real shadow-map step; the prepass already proves we can
  render our own depth target from the building callback. Full CSM is not worth it
  until casters (peds/vehicles) exist.
- **Anchors:** `src/render/buildingPipe.cpp:2724-2734` (reuse the prepass pattern),
  `src/render/depthPrepass.cpp:128-201` (target creation pattern - do NOT reuse the
  SSAO alias for a shadow map), `src/render/pipelinecommon.cpp` (light direction and
  matrix upload; `pipeUploadPBR` c22/c23 must not be bypassed), `shaders/ps/
  VehiclePBR_Modern.hlsl` `main_building` (sample + attenuate), `resources/resource.h`.
- **Risk:** high: only buildings cast and only PBR buildings receive; the sun
  direction and cascade matrix must match the camera exactly; SM3.0 constants in the
  PBR shader are already near budget (`dx9-sm30-limits.md` §0, §8), so the sample must
  be cheap (4 taps) or moved to a composite pass.

## 5. What is not worth doing here

- **Capsule shadows** **[U]**: ped-only, needs skeleton CPU work and a data-texture
  loop under no-dynamic-indexing. Effort far above the payoff in a stencil-volume
  pipeline.
- **Full 4-cascade CSM in the PBR shaders**: our building shader is already 1110
  slots / near the 224-constant budget; cascade blend + 16-tap PCF + PCSS would not
  fit. Any CSM must live in a separate composite pass.
- **Re-introducing the INTZ depth hook**: removed by user decision
  (`depthhook.h:1-13`, `MASTER-TODO.md:41-55`); a self-rendered `R32F` shadow map
  avoids it entirely.

## 6. Open questions

1. Does GTA V actually use 4 cascades, and what split scheme? **[U]** - needs RAGE V
   source or a shipped shader dump, absent locally.
2. Are GTA V capsule shadows still active in the current build? **[U]**
3. Does RAGE V apply AO to ambient only? **[U]** - GTA IV asm shows ambient is
   unshadowed and hemispheric (`gta_defaultPS1.asm:154-156`), but AO's exact target
   is not provable from the local asm.
4. Will the prepass even run in the intro frames where shadows break? It is gated on
   `depthPrepassEnable` (default 0 in presets: `src/core/presets.cpp:206`), so today
   the answer is no unless enabled.
