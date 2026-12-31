# GTA V cascade shadows (CSM) - verified from RAGE source

Read-only analysis lane. Deliverable: what GTA V's sun CSM actually does, proved from the
real RAGE V source, and what it changes for [rage-shadow-model.md](rage-shadow-model.md).

Verification tags:

- **[V-V]** verified in GTA V / RAGE V source (file:line below).
- **[V-IV]** verified in GTA IV shader asm (carried over from rage-shadow-model.md).
- **[V-PROJ]** verified in this project's source.
- **[U]** unverified / derived by arithmetic from verified defaults.

## 0. Sources

Primary copy (all quotes below are relative to
`E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/`):

| Path | Role |
|---|---|
| `game/renderer/RenderPhases/RenderPhaseCascadeShadows.cpp` (11914 lines) | CSM manager: splits, bounds, atlas, bias, caster pass |
| `game/renderer/RenderPhases/RenderPhaseCascadeShadows.h` | types, public API |
| `game/renderer/Shadows/{ShadowTypes.h, Shadows.h, ShadowsPrivate.h}` | shadow type enums, local-light shadow info |
| `game/renderer/Shadows/ParaboloidShadows.{h,cpp}` | local (point/spot/hemisphere) light shadows |
| `game/shader_source/Lighting/Shadows/cascadeshadows_common.fxh` | constants: resolution, bias, sample types |
| `game/shader_source/Lighting/Shadows/cascadeshadows_receiving.fxh` | cascade selection, UV packing, fade |
| `game/shader_source/Lighting/Shadows/cascadeshadows_sampling.fxh` | PCF/PCSS kernels, RPDB |
| `game/shader_source/Lighting/Shadows/cascadeshadows.fxh` | caster VS/PS, receiver entry points |
| `game/shader_source/Lighting/Shadows/cascadeshadows_processing.fx` | screen-space soft-shadow blur (SM4.1/5 only) |
| `rage/base/src/shaderlib/rage_constants.h` | `CASCADE_SHADOWS_COUNT` |

Second copy `C:/Users/aaaaaaaaa/Downloads/P1/gta5/src/dev_ng/` is byte-identical for the
core files (`RenderPhaseCascadeShadows.cpp`, `cascadeshadows_common.fxh`,
`cascadeshadows_receiving.fxh`, `ShadowTypes.h`, `Shadows.h` - verified with `cmp`), so
line numbers below are valid in both.

## 1. Verified CSM spec

### 1.1 Cascade count and variants

| Item | Value | Evidence |
|---|---|---|
| Cascade count | **4** (`CASCADE_SHADOWS_COUNT`) | `rage/base/src/shaderlib/rage_constants.h:59` |
| Runtime cascade count | timecycle `TCVAR_DIRECTIONAL_SHADOW_NUM_CASCADES`, clamped/rounded 1..4 | `RenderPhaseCascadeShadows.cpp:10581-10583`, `:11461` |
| Modes | `CSM_TYPE_CASCADES` (4 cascades), `CSM_TYPE_QUADRANT` (same 4 atlas bands, 2x2 quadrants of one frustum slice, same z range), `CSM_TYPE_HIGHRES_SINGLE` ("not supported for now") | `RenderPhaseCascadeShadows.h:20-26`, `.cpp:7939`, `:7776-7786` |

So the earlier doc's open question "does GTA V actually use 4 cascades" is answered: yes, 4
by default, with a 1..4 timecycle knob, plus a quadrant variant for aircraft/high-altitude.

### 1.2 Resolution and atlas packing

| Item | Value | Evidence |
|---|---|---|
| Layout | **one depth texture, 4 cascades stacked vertically**: width = ResX, height = 4*ResY | `.cpp:6261-6267`, `:8146-8153` |
| Per-cascade viewport | `(0, cascadeIndex*ResY, ResX, ResY)` | `.cpp:8143-8153` |
| Shader UV | `uv.y = pos.y*(1/4) + (cascadeIndex+0.5)/4`, `uv.x = pos.x+0.5` | `cascadeshadows_receiving.fxh:462-469` |
| DX11 variant | texture array, `ArraySize = 4`, per-slice RTV - but `CASCADE_SHADOW_TEXARRAY` is **0** in this drop, so the vertical strip is the active path | `.cpp:6311-6314`; `rage/base/src/shaderlib/rage_constants.h:58` |
| 7th-gen resolution | 640x640 per cascade (atlas 640x2560, 6.25 MiB at 32bpp) | `cascadeshadows_common.fxh:11-21`; the file header comment "GTAV - 1x1280x1280 ... 6.25MB" (`.cpp:13`) matches `640*640*4` pixels, not 1280x1280 - the comment is stale shorthand |
| D3D9/SM3 default | 1024x1024 per cascade (atlas 1024x4096) | `cascadeshadows_common.fxh:33-44` |
| PC DX11 resolution | per cascade `256 << ShadowQuality`, Ultra = 4096; capped 2048 (DX<11) / 4096 (DX11) | `.cpp:6745-6768` |
| Shadow formats | PC: **D32F** default, D16 at Medium/`use16BitShadowBuffer`; consoles: D24S8 default, D32F optional | `.cpp:6283-6305` |
| Depth encoding | standard (non-reversed) depth, orthographic (linear in light Z) | `SUPPORT_INVERTED_VIEWPORT` is `0` on every platform: `rage/base/src/grcore/config_switches.h:63`; `common.fxh:2117-2132` |

Atlas packing differs from GTA IV in scale (640² x4 on 7th gen vs 1280-wide single map
[V-IV]) but the idea is the same: one texture, per-cascade scale/offset constants.

### 1.3 Split scheme

Defaults (`RenderPhaseCascadeShadows.cpp:357-360`):

```
CSM_DEFAULT_SPLIT_Z_MIN        = near clip (0.5)
CSM_DEFAULT_SPLIT_Z_MAX        = 256.0
CSM_DEFAULT_SPLIT_Z_EXP_WEIGHT = 0.900
```

Splits are first uniform in Z, then lerped 90% toward a geometric progression
(`CCSMGlobals::AdjustSplitZ`, `.cpp:7035-7052`):

```
z_lin(i) = z0 + (zn-z0)*i/N
z_exp(i) = z0 * pow(zn/z0, (z_lin(i)-z0)/(zn-z0))
z(i)     = z_lin(i) + (z_exp(i)-z_lin(i)) * 0.9
```

Derived with the defaults **[U, arithmetic on V-V defaults]**:

| N | splits (m) |
|---|---|
| 4 | 0.5 / **8.58** / **23.01** / **67.65** / 256 |
| 2 | 0.5 / **23.01** / 256 |
| 1 | 0.5 / 256 |

All splits are scaled by `m_distanceMultiplier` from timecycle
(`TCVAR_DIRECTIONAL_SHADOW_DISTANCE_MULTIPLIER`, or the PC "shadow distance" setting,
whichever is larger): `.cpp:7056-7063`, `:10586-10600`. High-altitude mode extends the last
split to 7000 m (`.cpp:7073-7076`). There is also a per-script exp weight
(`m_scriptSplitZExpWeight`, `.cpp:4773`).

### 1.4 Cascade fitting

- Each cascade is a **minimum enclosing sphere of the camera frustum slice** `[z0,z1]`
  (`.cpp:7672-7679`), computed in shadow space, then turned into a box
  (`boundsBoxMin/Max`, `.cpp:7732-7734`).
- Orthographic light viewport from that box (`CalcOrthoViewport`, `.cpp:2278-2344`).
- **Texel snapping with hysteresis**: the new centre is quantised against the *previous*
  frame's cascade matrix (`.cpp:2293-2301`, `:8102-8126`) to stop shimmer.
- Depth extents are driven by the **world height map** and receiver height range, not by
  casters: `Oz_min = (h0 - Pz - Rz)*Qz`, `Oz_max = (h1 - Pz + Rz)*Qz` (`.cpp:2313-2324`),
  defaults `worldHeight = [-20, 1500]`, `recvrHeight = [-20, 800]` (`.cpp:362-370`).
- Per-cascade scale/offset constants: `A = 1/(2*extentXY, far-near)`,
  `B = A*(extentXY, -near) - 0.5` (`xy`), `B.w = cascadeIndex`, recomputed camera-relative
  each frame (`.cpp:8234-8241`, `:5570-5581`).
- Script overrides exist per cascade (`Script_SetCascadeBounds`, `.h:189-194`), and
  `TCVAR_DIRECTIONAL_SHADOW_CASCADE0_SCALE` scales cascade 0 (`.cpp:7694`).
- `m_entityTracker` can blend the focal object into cascade 0 and shrink the depth range
  around it (`.cpp:7682-7691`, `:7635-7670`).

### 1.5 Receiver: cascade selection, blending, fade

Cascade selection is **frustum-rectangle containment in shadow space**, not a view-depth
compare (this is the biggest structural difference from GTA IV) -
`cascadeshadows_receiving.fxh:405-448`:

```
positions[i] = shadowPos * A[i] + B[i]              // per-cascade [-0.5,0.5] box
range = (1 - filterSizeTexels/ResX)*0.5 - edgeDither
cascadeIndex = 3
if (|pos2.xy| < range) cascadeIndex = 2
if (|pos1.xy| < range) cascadeIndex = 1
if (|pos0.xy| < range) cascadeIndex = 0
```

- `filterSizeTexels` = 1.5 (3 for `CSM_ST_BOX4x4` / `CSM_ST_DITHER2_LINEAR`) so filter taps
  do not cross the cascade band edge.
- **No cross-cascade blending**: `CASCADE_USE_EDGE_SMOOTHING` is `0`
  (`cascadeshadows_common.fxh:68`). GTA IV's `lrp` blend over a transition band [V-IV] is
  gone. Optional edge *dithering* (`CASCADE_USE_EDGE_DITHERING`, enabled in the rendering
  pass: `cascadeshadows_rendering.fx:22`) can dither the switch.
- Fade: shadow opacity fades linearly from `0.5*shadowDistance` to `shadowDistance`
  (`m_shadowFadeStart = CSM_DEFAULT_FADE_START 0.5`, `.cpp:8211-8213`).
- "Irregular fade" (`CSM_USE_IRREGULAR_FADE 1`): the last cascade additionally fades out
  near its own XY edge using `lastPos` (`saturate(max(|lastPos|)*15 - 0.42*15)`) and the
  result is added back toward lit (`cascadeshadows_receiving.fxh:615-642`).
- Final result is squared: `shadow = saturate(shadow*shadow)` (`:642`), sharpening the
  16-tap filter.

The shadow is evaluated in a **separate full-screen pass** (`ShadowRender` techniques in
`cascadeshadows_rendering.fx:297-430`, reconstructing world position from the G-buffer
depth), and deferred lighting then reads that mask
(`cascadeshadows.fxh:24-26`). There are dedicated "first three cascades" and "last
cascade" techniques (`cascadeshadows_rendering.fx:345-430`).

### 1.6 Bias stack

Three layers, all verified:

1. **Hardware rasterizer depth bias + slope bias** on the caster pass
   (`CSMSetRenderStates`, `.cpp:9513-9640`):
   - `depthBias = CSM_DEFAULT_DEPTH_BIAS (0.02) * CSM_DEPTH_BIAS_SCALE (1e-4 on PC)
     * max(extentX,extentY) of that cascade` - i.e. bias grows with the cascade's world
     size (`.cpp:9557-9563`; constants at `cascadeshadows_common.fxh:229-256`).
   - `slopeBias = 3.30` for normal filters, `0.82` for RPDB filters
     (`CSM_DEFAULT_SLOPE_BIAS`, `CSM_DEFAULT_SLOPE_BIAS_RPDB`,
     `cascadeshadows_common.fxh:246-252`, applied `.cpp:9568-9577`).
   - depth-bias clamp `0.0015` (`cascadeshadows_common.fxh:254`).
   - Cascade 1 bias is reduced to 30% inside interiors (`.cpp:9600-9601`).
   - PC high quality multiplies per-cascade precision scales `{1, 0.8, 0.6, 0.4}` and
     slope x0.6, or `{0.018, 0.01, 0.01, 0.012}` when using D16 (`.cpp:6289-6304`).
2. **Receiver-plane depth bias (RPDB)**, per tap, in the PS
   (`ComputeRecieverPlaneDepthBias`, `cascadeshadows_sampling.fxh:280-303`): derivatives of
   `(uv, depth)`, inverse Jacobian, clamped to ±1. Used by the default filter and applied
   to every tap through `ddist_duv`.
3. **Normal offset**: the constant exists (`CSM_DEFAULT_NORMAL_OFFSET 0.75` =
   0.0075 world units, `cascadeshadows_common.fxh:262-264`), is uploaded to
   `gCSMShaderVars_deferred[0].z` (`.cpp:8256-8266`), but **no shader in this source reads
   it** - `ComputeCascadeShadowsTexCoord` takes `useSimpleNormalOffset` and never uses it
   (`cascadeshadows_receiving.fxh:395-510`). In this build it is dead code.

### 1.7 Filter kernels (PCF / PCSS)

`eCSMSampleType` (`cascadeshadows_common.fxh:152-219`), default `CSM_ST_POISSON16_RPDB_GNORM`:

| Type | Taps | Notes |
|---|---|---|
| POINT / LINEAR / TWOTAP / BOX3x3 / BOX4x4 | 1..16 grid | baseline |
| DITHER2/4/16 | 2/4/16 | "spiral" taps rotated by a 64x64 dither texture (`CASCADE_SHADOWS_DITHER_RES 64`) |
| DITHER16_RPDB | 16 | dither taps + receiver-plane depth bias |
| **POISSON16_RPDB_GNORM** (default) | 16 | fixed Poisson disk + RPDB; "GNORM" is currently an alias of the same function (`.fxh:863-866`) |
| SOFT16 | 4 + 16 | PCSS-lite: 4-tap blocker average, `penumbra = (receiver-avgBlocker)*500`, radius `saturate(max(penumbra,0.2))`, then 16 dither taps (`cascadeshadows_sampling.fxh:1108-1148`) |
| HIGHRES_BOX4x4 | 9 | high-altitude single-map mode |

- Dither radius: `0.35` texels base (`CSM_DEFAULT_DITHER_RADIUS`,
  `cascadeshadows_common.fxh:267`), per-cascade multipliers `{4,3,2,1}` when synchronized
  filtering is off (`:268-269`, `receiving.fxh:498-503`), i.e. cascade 0 gets the widest
  kernel.
- Soft-shadow quality setting maps to `{LINEAR, BOX3x3, POISSON16_RPDB_GNORM, SOFT16}`
  (`.cpp:292`, `:11320-11328`).
- Real PCSS/contact-hardening on PC comes from vendor libraries when enabled:
  `AMD_Shadows` with per-cascade sun width `{500, 20, 1, 1}` and filter radius index
  (`.cpp:159-180`), and `GFSDK_ShadowLib` (`.cpp:150-155`, `:3565-3580`).
- The screen-space soft-shadow blur (`cascadeshadows_processing.fx`) compiles as
  `ps_4_1`/`ps_5_0` only (`cascadeshadows_processing.fx:19-23`) - it does not exist on D3D9.
- The shared sampling helper's `__tex2DPCF` returns `0` for `__SHADERMODEL < 40`
  (`cascadeshadows_sampling.fxh:95-108`). The D3D9/SM3 receiver path in this drop is a
  stub; treat the algorithm as SM4+ and do not use it as a D3D9 reference.

### 1.8 Caster pass and other pieces

- Depth-only pass into the D32F atlas; PS writes `(1,1,1,alpha)` only for alpha-tested
  materials (`cascadeshadows.fxh:941-977`). Skinned, instanced, PN-tri, tree, grass and
  rope techniques all exist (`:1106-1200`).
- Per-cascade draw lists and visibility; `m_numCascades` skips later cascades
  (`.cpp:11461`).
- Caster rasterizer modes: default / two-sided / cull-front (`.h:36-42`).
- Shadow map also drives: particle shadows, alpha shadows, underwater/fogray "mini" map
  (320/512², `cascadeshadows_common.fxh:20-21`, `.cpp:6774-6822`), light-shaft/volume
  shadows, and the `CSM_ST_HIGHRES_BOX4x4` path.
- Local lights are separate: paraboloid (dual-paraboloid) shadow maps with a static cache,
  up to 8 forward local shadows (`ParaboloidShadows_shared.h:18-45`), disabled below SM4
  (`:11-16`).

## 2. Corrections to rage-shadow-model.md

| Earlier claim | Now verified | Verdict |
|---|---|---|
| GTA V cascade count/splits/atlas unknown **[U]** (§1.1, §6 Q1) | 4 cascades; splits 0.5-256 m, 90% geometric blend; vertical atlas | **Resolved**: replace [U] with [V-V] |
| GTA IV-style reversed depth is "the RAGE model" (§1.2) | GTA V is standard depth, D32F, orthographic; `SUPPORT_INVERTED_VIEWPORT` is 0 everywhere | **GTA-IV-specific**, not a RAGE-wide invariant |
| Normal-offset bias is one of three bias layers (§1.5) | Normal offset is uploaded but unused in this source; real layers are hw depth+slope bias (scaled by cascade extent) and RPDB | **Partly wrong for GTA V**; RPDB confirmed |
| PCSS with blocker search is the main filter (§1.6) | Default is 16-tap Poisson + RPDB; PCSS-lite only in SOFT16; real CHS via AMD/NV libs on PC | **Overstated for GTA V** |
| Cascade selection = view-depth vs split vector + `lrp` blend (§1.1) | GTA V selects by shadow-space rectangle containment; **no cascade blend** | **GTA-IV-specific** |
| Atlas "1280" (§1.1) | 640² per cascade x4 on 7th gen; 256<<quality up to 4096 per cascade on PC | **Corrected** |
| Capsule shadows in GTA V **[U]** (§1.7) | No capsule-shadow implementation in the searched renderer/shader paths; "capsule" in source is capsule *lights* and a debug visualiser | **Still [U]**, leaning "not in this system" |
| AO applied to ambient only **[U]** (§1.8) | Not re-checked in this lane | **Open** |
| The plan should avoid the PBR shader because of instruction budget (§4 item 5) | GTA V itself evaluates CSM in a separate full-screen `ShadowRender` pass and reads the mask in deferred lighting | **Confirmed direction**: composite pass, not PBR shader |

## 3. Plan for skygfx_plus

Constraints [V-PROJ]: RW 3.6 / D3D9 / SM3.0 only; no readable game depth (`depthhook.h`);
existing quarter-res building-only depth prepass (`depthPrepass.cpp`); PBR shaders at
1110-1247 slots; stencil shadow volumes still own the "real" shadows.

GTA V's architecture - render depth-only cascades, then evaluate the shadow mask in a
separate full-screen pass - maps cleanly onto us. Keep it that way; do not put CSM into the
PBR shaders.

### 3.1 Stage A - single cascade (minimum viable)

| Step | What | Effort |
|---|---|---|
| A1 | New `csm.cpp/h`: 1024x1024 `R32F` (fallback `A8R8G8B8`) depth target + matching DS, modeled on `depthPrepass.cpp:128-201`; never the SSAO alias | 1 d |
| A2 | Per-frame light matrix: sun dir from `pDirect`, minimum enclosing sphere of `[near, splitZ]`, ortho viewport, texel snap against previous frame | 1.5 d |
| A3 | Caster pass from `buildingPipe` callback (reuse the prepass gate `buildingPipe.cpp:2724-2734`): PBR VS + depth-only PS, hardware depth/slope bias, `DSS_LessEqual`, full state save/restore | 1.5 d |
| A4 | Full-screen composite pass: reconstruct view pos from the prepass depth (or the same depth RT), containment select, 4-tap PCF, A/B constants, fade 0.5..1.0 (GTA V model) | 2 d |
| A5 | Composite into SSAO/SSS chain; decide ambient-vs-final multiply | 1 d |
| A6 | In-game verification, acne/peter-panning tuning, INI + defaults, presets | 1.5-2 d |
| | **Total** | **~8.5-10 d** (matches the earlier 7-10 d estimate) |

Quality expectation: one 1024² cascade over ~100 m at 4-tap PCF is visibly blocky and
acne-prone; bias like GTA V (hw depth+slope scaled by cascade extent) is essential.

### 3.2 Stage B - two cascades (+2-3 d over A)

| Step | What | Effort |
|---|---|---|
| B1 | Split at `[0.5, 23, 256]` scaled to our working distance (GTA V N=2 default, or ~20 m/100 m), timecycle/settings multiplier optional | 0.5 d |
| B2 | Atlas 1024x2048, two viewports `(0, i*1024, 1024, 1024)`, per-cascade A/B constants (8 vec4), `cascadeIndex` in `B.w` | 0.5 d |
| B3 | Two caster passes with per-cascade visibility/draw list (or one pass with viewport array if RW lets us set viewports per draw) | 1 d |
| B4 | Selection + fade in composite (same shader, 2 more compares) and tuning | 0.5-1 d |
| | **Total** | **+2.5 d**, so **~11-13 d** for A+B |

Do **not** add: cascade blending (GTA V does not blend either), normal offset (dead in GTA
V), PCSS (needs more taps than our SM3 budget in a composite pass is worth at 1024²), or a
4th cascade before ped/vehicle casters exist.

### 3.3 What would change the estimate

- Hooking vehicles/peds into the caster pass: +3-5 d (each pipe needs its own state contract
  and gate), and is the main quality unlock.
- Reusing the existing prepass depth as the shadow-map depth: not possible (different
  projection), but the *receiver* depth is already there.
- If the composite must be split ambient/direct to avoid darkening sunlight, add ~1 d.

## 4. What still cannot be verified here

1. Whether capsule/contact shadows for characters exist elsewhere in RAGE V (not in the
   renderer/shader files searched).
2. Whether AO is ambient-only in the deferred lighting pass.
3. Final shipping constants (`dx11shadowres` overrides, quality presets) vs the code
   defaults - the code is the source, not the retail settings.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`). Shadows in `Feature/Common/Assets/Shaders/Shadow/` and `ShaderLib/Atom/Features/Shadow/`.

- Up to **4 cascades** (`Code/Include/Atom/Feature/CoreLights/ShadowConstants.h:55`), PCF 4/9/16 taps with bicubic compare, or **ESM / ESM+PCF** (`FullscreenShadow.azsl`, `DepthExponentiation.azsl`), plus an optional **cascade blend** band (`DirectionalLightShadowCalculator.azsli:78,90`).
- Shadow mask evaluated in a **separate full-screen pass** (`FullscreenShadow.azsl`); depth-only caster pass (`Shadowmap.azsl`); per-cascade matrices and slope bias in `ViewSrg`.
- No static shadow caching (CE has it), no PCSS contact hardening.

Verdict: **equal to RAGE on the core spec, better on filtering options (ESM, cascade blend), worse on atlas/quadrant flexibility.** Port: confirms Stage A/B. ESM on our `R32F` target is ps_3_0-legal (`exp` only) and cheaper than 16-tap Poisson but light-bleeds - keep 4-9 tap PCF and add the blend band.
