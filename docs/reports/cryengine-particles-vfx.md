# CryEngine Particle/VFX Model vs RAGE and Ours

CE11 lane. Date 2026-12-20. Read-only research; no code edited.

Sources:

- CE: `E:/SDKs/CRYENGINE-5` (the full 2016 fork; `Engine/Shaders/HWScripts/CryFX`,
  `Code/CryEngine/Cry3DEngine`, `Code/CryEngine/RenderDll`). `E:/SDKs/CRYENGINE-1`
  is a sparse checkout of the same commit and has no shader assets; it was used
  only to confirm identical source.
- Version caveat: per `docs/reports/cryengine-version-deltas.md` and
  `cryengine-source-inventory.md`, both `CRYENGINE-*` trees are the same 2016
  public fork. There is **no distinct CE 3.8 tree** on disk. The "CE 3.8-era"
  material is read here as the **legacy CryFX particle path** (`Particles.cfi`,
  `Cry3DEngine/ParticleRender.cpp`), which 3.8 also used, and "CE5" as the
  **pfx2 path** (`Cry3DEngine/ParticleSystem/`) present in the same snapshot.
- RAGE: quoted from `docs/reports/rage-peds-vfx.md`; two anchors
  (`ptfx_sprite.fx:463-483`, `:1577-1612`) were re-verified against
  `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/game/shader_source/VFX`.
- Ours: `C:/Dev/shaisse_hub/skygfx_plus` as checked out this session.

---

## 1. CE model

### 1.1 Blend modes are enum bits, resolved in the renderer

Particles do not own a blend state. The material stores `OS_*` bits in the
render-object state, and the D3D9 pipeline resolves them at draw time.

- `CryCommon/CryParticleSystem/ParticleParams.h:663-669` -
  `EBlend { AlphaBased = OS_ALPHA_BLEND, Additive = OS_ADD_BLEND,
  Multiplicative = OS_MULTIPLY_BLEND, Opaque = 0, _ColorBased = OS_ADD_BLEND }`.
- `CryCommon/CryRenderer/IRenderer.h:988-991` - `OS_ALPHA_BLEND 0x1`,
  `OS_ADD_BLEND 0x2`, `OS_MULTIPLY_BLEND 0x4`.
- `Cry3DEngine/ParticleContainer.cpp:781` - `m_RState = uint8(nObjFlags)`: the
  low byte of the combined FOB/OS flag set becomes the object's blend state.
- `RenderDll/XRenderD3D9/D3DFXPipeline.cpp:1426-1440` - the actual mapping:

```
case OS_ALPHA_BLEND:    State = GS_BLSRC_SRCALPHA | GS_BLDST_ONEMINUSSRCALPHA;
case OS_ADD_BLEND:      // In HDR mode, this is equivalent to pure additive GS_BLSRC_ONE | GS_BLDST_ONE.
                       State = GS_BLSRC_ONE | GS_BLDST_ONEMINUSSRCCOL;
case OS_MULTIPLY_BLEND: State = GS_BLSRC_DSTCOL | GS_BLDST_SRCCOL;
```

So CE's additive is **`ONE / ONE_MINUS_SRC_COLOR`** in LDR (a screen/soft-add),
not `ONE/ONE`. `D3DFXPipeline.cpp:1461-1462` then strips depth-write for every
transparent object; depth test is left intact.

### 1.2 The opacity model is the shader's alpha, and additive premultiplies it

- `Engine/Shaders/HWScripts/CryFX/Particles.cfi:932-935`:

```
// Premultiplied alpha for additive particles
#if !%_RT_ALPHABLEND
    cFinal.xyz *= cFinal.w;
#endif
```

  `cFinal.w` is the texture alpha after alpha-clip (`:883`), so additive RGB is
  attenuated by opacity before the blend. Alpha mode keeps straight alpha.
- Vertex alpha is not a binary test. `Particles.cfi:177-180` builds per-vertex
  alpha-clip parameters from `IN.Color.aaa`, and `:844-850` applies them:

```
OUT.alphaClip.xyz = ParticleAlphaTest[0].xyz + ParticleAlphaTest[1].xyz * IN.Color.aaa;
OUT.alphaClip.z = clamp(OUT.alphaClip.z, 0.001, 1 - OUT.alphaClip.y);
OUT.alphaClip.x /= OUT.alphaClip.z;
...
cDiffuseMap.a -= IN.alphaClip.y;
if (cDiffuseMap.a <= 0.004) discard;
cDiffuseMap.a = min(cDiffuseMap.a, IN.alphaClip.z) * IN.alphaClip.x;
cDiffuseMap.a = saturate(cDiffuseMap.a);
```

  The constants come from `Cry3DEngine/ParticleEffect.cpp:582-587`
  (`AlphaClip.fScale`, `fSourceMin`, `fSourceWidth`), i.e. the particle's own
  alpha both scales and clips the sprite.

### 1.3 CPU-side opacity shaping and overdraw budget

`Cry3DEngine/ParticleRender.cpp:804-943` `CParticle::ComputeRenderAlpha`:

- `:841` screen-fill estimate `fFillPix = size² * fillFactor / dist²`;
- `:864-867` fade by near/far pixel limits and a distance function;
- `:870-879` view-angle fade `pow(cosAngle/fadeAt, 8)`;
- `:881-897` water-plane clipping with a soft band;
- `:900-923` vis-area clipping with a soft band;
- `:925-942` a running **fill-rate budget**: alpha is reduced as
  `2 - pixelsRendered*fillFade`, so a screen full of particles never saturates.

`ParticleRender.cpp:946-962` writes that final alpha into the vertex colour
(`BaseVert.color.a = uAlpha`). Geometry particles share the same alpha and feed
it into `RenParams.fAlpha` / `AmbientColor` (`:416-475`).

### 1.4 Soft particles

- Enable: `FOB_SOFT_PARTICLE` (`CryCommon/CryRenderer/RenderObject.h:30`,
  bit 14), gated by `e_ParticlesSoftIntersect`
  (`RenderDll/Common/Renderer_Jobs.cpp:89-90`,
  `D3DFXPipeline.cpp:4161-4165`).
- Vertex: the quad's half-axis extent becomes `1/thickness²`.
  `Particles.cfi:161-165` saves `vPos.w` then `:277-281`:

```
float3 vAxis = (IN.XAxis + IN.YAxis) * (0.5 * ParticleSoftParams.x);
Position.w = 1 / dot(vAxis, vAxis);
```

- Pixel: `Particles.cfi:766-786`:

```
fDepth  = linear scene depth at WPos.xy;
fDist   = max(min(fDepth - WPos.w, WPos.w), 0.0);   // WPos.w = particle depth
fSoft   = 1.0 - exp(-fDist*fDist*fThicknessK);
cFinal.a *= fSoft;
#if !%_RT_ALPHABLEND
cFinal.rgb *= fSoft;                                // additive fades RGB too
#endif
```

  The min() makes the fade symmetric around the particle plane, so a sprite
  crossing geometry fades on both sides instead of popping. The depth comes
  from the scene depth texture (`sceneDepthSampler`, `:774`); alpha-blended
  particles also get fog (`:789-800`, `:941-955`).

### 1.5 Particle lighting

CE lights particles forward from the **light-volume buffer** the deferred
renderer already built, not by re-running the scene shading:

- `LightVolumes.cfi:25-26` - `StructuredBuffer<SLightVolumeInfo> lightVolumeInfos`
  and `SLightVolumeRange lightVolumeRanges` on `t5/t6`.
- `LightVolumes.cfi:73-115` `ProjectLightVolume` - loops the volumes for the
  object, applies `GetPhysicalLightAttenuation(dist, 1/radius, bulbRadius)`,
  an optional projector-cone falloff (`:91-97`), accumulates
  colour-weighted direction, adds the sun (`:104-106`), then normalises:
  `ambientMult = (1 - fDirectional) * 0.25`.
- `LightVolumes.cfi:119-123` `GetEnvLighting` - wrapped diffuse:

```
cLight = cDirectional * (ambientMult + max(0, dot(vDirectional, vNormal) + backLighting));
return cLight * diffuseTerm + emissiveTerm;
```

- `Particles.cfi:871-881` calls it per pixel; `:926-930` adds a glow map term
  and the vertex colour.
- pfx2 exposes the same as artist controls:
  `Features/FeatureAppearance.cpp:153-180` (albedo, back-light with an
  energy-normaliser, emissive, curvature, receive-shadows).
- Particles can also be **light sources**: `ParticleRender.cpp:604-642`
  creates a `CDLight` from a particle's `LightSource` params.

### 1.6 Flares / coronas (LensOptics)

- `Engine/Shaders/HWScripts/CryFX/LensOptics.cfx:105-112`
  `ToneMappedPreMulAlpha`: `rgb *= a`, then Hable-style tone map - every flare
  output is premultiplied and compressed before it reaches the blender.
- Every technique blends `ONE / ONE_MINUS_SRC_COLOR` with depth test off, e.g.
  `:500-503` (GhostTest), `:519-521` (Ghost), `:537-539` (Glow), `:573-575`
  (IrisShafts). Blending is the same soft-add as particles.
- `RenderDll/XRenderD3D9/CRELensOpticsD3D.cpp:40-63` runs a
  **soft-occlusion query** manager for flares, and `:89-100` attaches the
  per-light occlusion query and its plane-size ratio to the flare element.

### 1.7 Other render-path details worth knowing

- **Half-res additive particles**: `CREParticle.cpp:378-381` sends additive
  (or forced-additive) after-water particles to the half-res particle pass.
- **Depth fixup for DOF**: `Particles.cfi:963-967` writes `-fZ` into alpha and
  `BlendFactors`; declared in `Particles.ext:72-78`.
- **Refraction**: normal-map-warped scene target, `Particles.cfi:754-763`,
  enabled by `Particles.ext:20-26`.
- **Trails / beams**: connected particle sequences share one polyline, map the
  texture along its length and average adjacent positions
  (`ParticleRender.cpp:982-1033`); `SetTailVertices` handles stretch tails
  (`:1036-1038`).

---

## 2. Term table

CE anchors are in the 2016 fork; RAGE anchors are from `rage-peds-vfx.md`
(re-verified where noted); ours are the current checkout.

| # | Term | CE | RAGE | Ours | Verdict |
|---|------|----|------|------|---------|
| 1 | Additive blend equation | `ONE / ONE_MINUS_SRC_COLOR` (`D3DFXPipeline.cpp:1433-1435`) | `ONE / ONE` ADD (`rage_blendsets.h:1`) | `ONE / ONE` ADD (`statecontract.cpp:147-152`) | **ADAPT** - `ONE/ONE` is only safe with premultiply; otherwise CE's soft-add |
| 2 | Additive opacity | `cFinal.xyz *= cFinal.w` (`Particles.cfi:932-935`) | `color.xyz = opacity*color.xyz; color.w=1` (`ptfx_sprite.fx:1583-1587`) | none: RGB = `mult*colour+bias` (`main.cpp:1617-1622`) | **GAP** - port 1 |
| 3 | Alpha from particle data | `alphaClip = base + slope*vtxA`, clamped (`Particles.cfi:177-180`, `844-850`) | cutout/alpha shaders per technique | forced `GREATEREQUAL@0` = pass-all (`coronaShield.cpp:213-224`) | **GAP** |
| 4 | Soft particles | `1-exp(-d²k)`, thickness from quad axes, alpha **and** RGB (`Particles.cfi:161-165`, `277-281`, `766-786`) | squared depth diff + roundness + faux shadow (`ptfx_sprite.fx:463-483`) | none | **GAP** - blocked on depth |
| 5 | Particle lighting | light volumes + sun, wrap + backlight, ambient (`LightVolumes.cfi:73-123`; `Particles.cfi:871-881`) | per-sprite forward lighting (`ptfx_sprite.fx:496-650`) | fixed-function, unlit | **GAP** - port 4 |
| 6 | Emissive / glow | glow map added after lighting (`Particles.cfi:926-930`) | emissive term (`ptfx_sprite.fx:826-829`) | none | **GAP** (low) |
| 7 | Corona / flare | premultiplied + tone-mapped + soft-add (`LensOptics.cfx:105-112`, `500-503`) | `BS_Add` + CPU size/intensity shaping (`Coronas.cpp:307-456`, `705`) | forced `ONE/ONE`, window + flush replay (`coronaShield.cpp:177-192`; `spriteFlushShield.cpp:579-623`) | **PARTIAL** |
| 8 | Corona occlusion / shaping | soft occlusion query (`CRELensOpticsD3D.cpp:40-63`, `89-100`) | direction cone, off-screen skip, dynamic z-bias (`Coronas.cpp:354-442`) | none | **GAP** - port 5 |
| 9 | Overdraw budget | screen-fill, distance, view-angle, fill-rate fade (`ParticleRender.cpp:840-942`) | per-particle soft/DOF | none; whole batch rasterises | **GAP** - port 3 |
| 10 | Half-res particles | additive half-res pass (`CREParticle.cpp:378-381`) | n/a | none | **SKIP** |
| 11 | Depth fixup | writes depth for DOF (`Particles.cfi:963-967`; `Particles.ext:72-78`) | DOF output (`ptxgpu_render.fx:639-685`) | none | **SKIP** |
| 12 | Refraction / distortion | normal-map warp of scene target (`Particles.cfi:754-763`) | distortion sprite (`ptfx_sprite.fx:437-459`) | none | **SKIP** |
| 13 | Connected particles / trails | stream texcoords, neighbour alignment (`ParticleRender.cpp:982-1033`) | ribbons/beams | none (CSprite quads only) | **SKIP** / low |
| 14 | State ownership | per-object `m_RState` (`CREParticle.cpp:140-190`; `D3DFXPipeline.cpp:1426-1447`) | per-pass state block | global window + park/set + flush replay | **ADAPT** |

---

## 3. What CE does better

1. **Opacity is part of the shading result.** CE multiplies RGB by the final
   alpha in the shader before blending (`Particles.cfi:932-935`); RAGE does the
   same on the CPU (`ptfx_sprite.fx:1583-1587`). Ours never does - the CSprite
   wrapper only re-derives RGB from `mult*colour+bias` (`main.cpp:1617-1622`) and
   the shield pins the blend pair (`coronaShield.cpp:177-192`). This is the
   single mechanism behind the solid yellow cone.
2. **Additive is energy-aware.** CE pairs the premultiply with
   `ONE/ONE_MINUS_SRC_COLOR` (`D3DFXPipeline.cpp:1433-1435`), which rolls off
   instead of clipping to white when many sprites overlap. `ONE/ONE` (ours and
   RAGE) relies entirely on the premultiply to avoid saturation.
3. **Soft intersection is volumetric, not a hack.** CE derives thickness from
   the quad's own extent (`1/dot(axis,axis)`), uses a symmetric min() around the
   particle plane and an exponential falloff, and attenuates RGB for additive
   (`Particles.cfi:766-786`). RAGE's squared-depth-diff (`ptfx_sprite.fx:463-483`)
   is a cheaper approximation; ours has nothing.
4. **Lighting is cheap and complete.** The light-volume loop gives per-pixel
   point lights with physical attenuation, projector cones, sun shadow and a
   wrapped diffuse + back-light + ambient model (`LightVolumes.cfi:73-123`) - all
   from data the deferred pass already produced. This is SM3.0-friendly maths.
5. **Alpha test is data-driven.** The particle's own alpha scales and clips the
   sprite (`Particles.cfi:844-850`), so a soft texture stays soft instead of
   being forced through a fixed reference.
6. **Flares are occlusion-aware and tone-mapped.** `CRELensOpticsD3D.cpp:40-63`
   plus `LensOptics.cfx:105-112` never produce the detached blown-out blob our
   cone/dot pair can.
7. **State is per object.** CE has no global "corona window" that a flush can
   consume mid-body; each render object carries its own `m_RState`
   (`CREParticle.cpp:140-190`). Our window/park/set model is the structural
   reason for hazard 8 in the fortify plan.

---

## 4. Mapping to our stack

### 4.1 Grove lamp cone - the eight candidates vs CE

Sources: `docs/artifacts/grove-lamp-fortify-plan.md` §2, current code.

| # | Fortify candidate | CE counterpart | What CE would do | Verdict now |
|---|---|---|---|---|
| 1 | Additive `ONE/ONE` over a non-premultiplied cone texture (`coronaShield.cpp:177-192`) | premultiply + soft-add (`Particles.cfi:932-935`; `D3DFXPipeline.cpp:1433-1435`) | multiply cone RGB by its alpha before the blend | **Confirmed primary gap.** Port 1. |
| 2 | Vertex-alpha fallback `f==0 -> 0xFF` | alpha is a continuous opacity, only clamped | keep 0 as 0 | **Already fixed** in the current tree: `main.cpp:1611` is `f < 0 ? 0xFF : f`; the fortify doc's `:1599` is stale. |
| 3 | Z accumulation (`ZWRITE=FALSE` but ZTEST untouched) | transparent drops **depth write**, keeps depth test (`D3DFXPipeline.cpp:1461-1462`) | test against the lamp/wall, no repeated add | **Real gap.** Port 2. |
| 4 | Texture stage kills alpha | stage outputs are the shader's (`Particles.cfi:841-850`) | alpha always reaches the blender | Needs the P2 probe; if using `SRCALPHA/ONE`, stage-0 `ALPHAOP` must be `MODULATE`. |
| 5 | Bad `mult` / light index | CE light volume is bounded by the object's range list | clamp the volume lookup | Probe P1 only; CPU-side, not a CE-derived fix. |
| 6 | `RwInt16 f` wrap | CE alpha is float through the pipeline | clamp to [0,1] | Probe P1; `fAlpha` is `RwInt16` at `main.cpp:1611`. |
| 7 | Alpha test off / ref 0 | dynamic alpha clip (`Particles.cfi:177-180`) | shape by alpha, not a constant ref | Port 6 (needs a sprite PS). |
| 8 | Window consumed mid-body (`spriteFlushShield.cpp:579-586`) | no window exists | per-object state | Structural; port 7/8 (state ownership). |

The decisive CE insight for the cone: its gradient lives in **alpha**, and CE
makes additive RGB pay for alpha (`cFinal.xyz *= cFinal.w`). Pinning
`SRC=ONE, DST=ONE` throws that away. The fixed-function equivalent of CE's
premultiply under `ONE/ONE` is **`SRCBLEND=SRCALPHA, DESTBLEND=ONE`** (black
surround adds nothing, rim fades correctly); the equivalent under CE's own
LDR pair is `ONE/ONE_MINUS_SRCCOLOR` plus the shader premultiply. The
`coronaShield.cpp:144-147` comment ("SRCALPHA would write that surround") only
holds for `SRCALPHA/INVSRCALPHA`, not `SRCALPHA/ONE`.

### 4.2 Corona path

- CE: `LensOptics` = premultiplied, tone-mapped, soft-add, occlusion-queried,
  depth-test-off (`LensOptics.cfx:105-112`, `500-503`;
  `CRELensOpticsD3D.cpp:40-63`).
- RAGE: `BS_Add` (`ONE/ONE`) with CPU cone/edge/z-bias shaping
  (`Coronas.cpp:307-456`, `705`).
- Ours: `SP_AdditiveGlow` = `ONE/ONE`, ZWRITE off, ZTEST on, LESS-EQUAL
  (`statecontract.cpp:147-152`), forced around the `CPointLights`/`CCoronas`
  batch (`coronaShield.cpp:157-253`), with the flush shield capturing/replaying
  the shared batch (`spriteFlushShield.cpp:515-670`).

Our pair matches RAGE's corona pair, not CE's. Given that SA's glow textures
are black-surround/opaque-core, `ONE/ONE` is correct for the core; it is only
wrong on the fade rim and the cone, where source alpha is the gradient.

---

## 5. Ranked port list

Ranked by (visual payoff x confidence) / effort. Effort: S <= half a day,
M = 1-3 days, L = needs new targets/hooks or a depth source.
SM3.0 column: whether the port is expressible on ps_3_0/vs_3_0 + D3D9 fixed
function (D3D9 caps, no SM4 features).

| Rank | Port | CE anchor | Effort | Target | SM3.0 | Payoff |
|---|---|---|---|---|---|---|
| 1 | **Premultiply additive sprites.** Either set the corona pair to `SRCALPHA/ONE` (fixed function) or add a ps_3_0 that does `color.rgb *= color.a` before `ONE/ONE`. Prefer CE's soft-add (`ONE/ONE_MINUS_SRCCOLOR`) for the batch if the glow core stays acceptable. | `Particles.cfi:932-935`; `D3DFXPipeline.cpp:1433-1435` | S | `coronaShield.cpp:177-192`, `main.cpp:1617-1622` | **Yes** - fixed function, or a 4-instruction ps_3_0 | Fixes the solid cone and the oversized glow in one change |
| 2 | **Enforce the depth contract inside the corona window.** ZTEST on, ZFUNC LESS-EQUAL, ZWRITE off (CE's transparent contract). Today the shield forces ZWRITE but never ZTEST. | `D3DFXPipeline.cpp:1461-1462` | S | `coronaShield.cpp:191`, `263-279` (`spriteEnforceDepthContract`) | **Yes** - fixed function | Kills repeated-add saturation where cone quads overlap |
| 3 | **Screen-fill opacity budget.** Estimate the sprite's projected area from `a4/a5` and camera distance, fade alpha past a pixel budget exactly like CE's `fFillPix` path. | `ParticleRender.cpp:840-867`, `925-942` | S | `main.cpp:1591-1639` (wrapper has size and position) | **Yes** - CPU | Stops oversized glows; independent of blend fix |
| 4 | **Per-sprite light-volume accumulation.** Loop the 32 `PointLight`s at `0xC3F0E0` (already declared, `main.cpp:1571`), attenuate by radius/projector, modulate `r,g,b`. This is CE's `ProjectLightVolume` done on the CPU for one sprite centre. | `LightVolumes.cfi:73-115` | M | `main.cpp:1591-1639` | **Yes** - CPU; optionally a vs_3_0 constant array | Makes coronas take the lamp colour and falloff instead of a flat blob |
| 5 | **Corona shaping.** Off-screen skip, direction-cone fade against the fixture, dynamic z-bias toward the camera. | `Coronas.cpp:354-442` (RAGE); `LensOptics.cfx` for the CE variant | M | `main.cpp:1591-1639`, `coronaShield.cpp` | **Yes** - CPU + fixed function | Detached lamp head / blob behind the fixture |
| 6 | **Shader-driven alpha clip for sprites.** Replace the forced `GREATEREQUAL@0` with `clip(tex.a * vtxA - ref)` in a ps_3_0 used by the flush replay, with per-vertex alpha in the vertex stream. | `Particles.cfi:177-180`, `844-850` | M | `spriteFlushShield.cpp` replay + new `shaders/ps/SpriteAlphaClip.hlsl` + `resources/Resource.rc` | **Yes** - ps_3_0 | Shapes soft cones correctly; the only way to make alpha test per-sprite in a shared batch |
| 7 | **Soft-particle depth fade.** `1-exp(-d²k)` with thickness from the quad extent; fade alpha and, for additive, RGB. | `Particles.cfi:161-165`, `277-281`, `766-786` | L | `spriteFlushShield.cpp` replay + new PS | **Technically yes**, but **blocked on a depth source**: the INTZ hook was removed (`src/render/depthhook.cpp:3-13`); only the quarter-res building depth prepass exists (`g_ssaoDepthTex`, `src/render/depthPrepass.cpp:9`) | Hard card edges where a cone meets a wall |
| 8 | **Glow-map / emissive term.** Add `glow * tex.a * params` after lighting. | `Particles.cfi:926-930` | S/M | sprite PS (same one as port 6) | **Yes** - ps_3_0 | Better lamp cores; low standalone value |
| 9 | **Half-res additive particles.** Render additive after-water particles at half res and upsample. | `CREParticle.cpp:378-381` | L | new RT + sprite flush | **Yes** in principle (D3D9 RTs), but invasive and interacts with the flush shield | Fill-rate only; skip for now |
| 10 | **Connected-particle trails / beams.** Polyline stream with texture mapped along length. | `ParticleRender.cpp:982-1033` | L | new render path; not the CSprite batch | **Yes** - vs_3_0 can build the strip | Missing effect class; out of the corona lane |

Recommended order for the lamp work: **1 → 2 → 3**, then 4/5. Ports 1-3 are all
small, all touch the corona lane, and each is independently bisectable with the
existing INI keys.

### 5.1 Why port 1 is first

The fortify plan ranks the additive pair as cause 1 and the flush probe (P2)
can prove it: if `[FlushDraw]` shows `src=2 dst=2` with `diffA=[0..255]` and the
cone is solid, the gradient exists and the blend is discarding it. CE's shader
line `cFinal.xyz *= cFinal.w` is the exact missing operation. With
`SRCBLEND=SRCALPHA, DESTBLEND=ONE` no shader is needed at all, which keeps the
port inside the current pass-through architecture.

### 5.2 Why port 2 is second

CE never lets a transparent object accumulate depth writes, but it also never
disables the depth test for particles. Our shield forces `ZWRITE=FALSE` and
leaves `ZENABLE/ZFUNC` to whatever the batch inherited
(`coronaShield.cpp:183` in the fortify plan's reading; `:191` in the current
tree). If the inherited state is `ZENABLE=0` or `ZFUNC=ALWAYS`, overlapping
cone quads add repeatedly and saturate to solid yellow - exactly the symptom.
`SpriteEnforceDepthContract` already exists (`coronaShield.cpp:262-279`); it
just is not called at the cone flush.

---

## 6. Notes and limits

- CE is a multi-threaded, multi-pass, modern renderer; SA is a forward
  fixed-function RW 3.6 pipeline. Ports 1-3 and 5 transfer as *semantics*;
  port 4 is an approximation (CPU light loop instead of a light-volume buffer);
  port 7 is blocked by the missing depth source, not by SM3.0.
- The `CE 3.8-era` vs `CE5` split is not verifiable on this disk: both requested
  trees are the same 2016 fork. The legacy CryFX path and the pfx2 path were
  both read from it, and the report labels which is which.
- RAGE anchors are quoted from `rage-peds-vfx.md`; only the two ptfx_sprite.fx
  ranges were re-checked here.
- No source was modified in either the CE tree or this project; only this
  report was written.
