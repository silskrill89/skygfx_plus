# GTA IV RAGE water, reconstructed from the FusionShaders asm

IV2 lane. READ-ONLY analysis. Sources:

| Source | What it is |
|---|---|
| `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\water\waterVS0.asm` | Water vertex shader (PS3 port), 191 lines, vs_3_0 |
| `...\water\waterPS1.asm` | Water pixel shader, base RAGE path (no FusionShaders improvements), 124 lines, ps_3_0 |
| `...\water\waterPS2.asm` | FusionShaders **improved** water PS (header: "improved cascaded shadows + fixed water shadows + fixed shore outlines + improved water transparency + improved foam texture + fixed offset reflections + added unclamped directional toggle"), 623 lines |
| `...\water\waterPS3.asm` | Depth-only pass (writes `oDepth` from log depth, colour = 0) |
| `...\waterTex\waterTexPS1.asm` / `waterTexVS0.asm` | The water **bump simulation** ping-pong pass (54 insns, 10 texture) |
| `snippets\water.7z` → `ps3watervs.asm/.hlsl` | Same VS as `waterVS0` in HLSL form (extracted to a temp dir, not into the repo) |
| `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\water.fxc.xml` | Binds shader variants to registers/parameter names |
| `C:\Dev\shaisse_hub\skygfx_plus\shaders\ps\Water_Parallax.hlsl` | Our water PS (4 entries: `main_xbox`/`main_iv`/`main_v`/`main_gta5`) |
| `C:\Dev\shaisse_hub\skygfx_plus\shaders\vs\Water_VS.hlsl` | Our water VS (Gerstner displacement + analytic normal) |
| `src\render\waterPipe.h/.cpp` | Our profile system + c19-c22 pack |

Method: every constant was taken from the `def` lines and every expression from the
instruction order in the asm; the ps3watervs HLSL was used only to confirm the VS
register names. Where a register's meaning could not be proven from the asm it is
marked **UNVERIFIED**.

---

## 1. Pipeline overview

GTA IV water is three programs plus one off-screen simulation:

```
waterTex (256x256 ping-pong)          waterVS0                       waterPS1 / waterPS2
+----------------------+   s0   +----------------------+   s0   +----------------------+
| height/wave sim step | -----> | 4-tap heightmap      | -----> | 2-tap detail normal  |
| heightfield -> normal|        | normal + foam factor |        | depth -> alpha       |
+----------------------+        | + horizon value      |        | reflection sample    |
        ^                       +----------------------+        | fresnel composite    |
        | waterSimParam[8]                 |                     +----------------------+
        +--------------------------------+  s0/s1/s2 textures
```

The water surface is drawn as a normal transparency pass: the scene behind it is
**not** sampled. The only colour sources are `SurfaceTextureSampler` (s0, a
256x256 simulated height/normal field), `ReflectTextureSampler` (s1, a planar
reflection capture) and the constants `waterColour` / `bottomSkyColour`. The
depth buffer (s2) exists only to shape the output **alpha** (and the reflection
distortion), never to distort the background.

There is no caustics pass, no underwater branch, no SSR and no refraction colour
fetch anywhere in these shaders.

---

## 2. Register maps

### 2.1 `waterVS0.asm` (vs_3_0)

| Reg | Name (XML) | Role |
|---|---|---|
| c0-c3 | `gWorld` | object -> world |
| c8-c11 | `gWorldViewProj` | world -> clip |
| c12-c15 | `gViewInverse` | camera basis in world space: c12 = right, c14 = forward, c15 = position |
| c64-c67 | `HeightMapTransformMtx` | world -> heightmap UV |
| c68 | `waterRenderSimParam` | `.z` = water plane Z (water level) |
| s0 | `HeightMapSampler` | heightmap, R = height |

`def` constants: `c4 = (1e-10, 0.005, 0.9, 2000)`, `c5 = (1, 0, 4, 64)`,
`c6 = (16, 2, 0, -2)`, `c7 = (0.75, 0.25, 0.5, -0.5)`, `c13 = (1, -1, 0, -1000)`,
`c16 = (10, 100, 0, 0)`.

### 2.2 `waterPS1.asm` / `waterPS2.asm` (ps_3_0)

`waterPS1`:

| Reg | Name | Role |
|---|---|---|
| s0 | `SurfaceTextureSampler` | simulated height/normal field |
| s1 | `ReflectTextureSampler` | planar reflection RT |
| s2 | `DepthBufferSampler` | scene depth |
| c39 | `globalScalars` | `.y` = final output scale |
| c66 | `waterColour` | `.a` = water alpha |
| c72 | `bottomSkyColour` | `.w` = sky/water base weight |
| c73 | `waterReflectionScale` | reflection intensity |
| c74 | `viewProj` | declared, **unused in the asm** |

`waterPS2` adds: c12-c15 `gViewInverse`, c17 `gDirectionalLight`, c18
`gDirectionalColour`, c37/c38 `gLightAmbient0/1`, c42 `globalFogColor`, c44
`globalScreenSize`, c53/c54/c56-c62 shadow params + s15 `gShadowZSamplerDir`,
c66 `currentResolution`, c72 `waterColour`, c73 `bottomSkyColour`, c74
`waterReflectionScale`, c75 `viewProj`; plus the FusionShaders feature constants
`c217`, `c218`, `c220`, `c221`, `c222`, `c223` (toggles/scales: shadow filter
mode, foam/exp toggle, FOV scale, half-pixel offset).

### 2.2.1 VS outputs -> PS inputs (the whole interface)

| VS out | PS in | Content |
|---|---|---|
| o1 | v0 | `.xyz` = clip position (`xyww`), `.w` = `saturate(0.5*(worldZ - waterZ - 2))` |
| o2 | v1 | `.xyz` = mesh normal, `.w` = foam factor x vertex-colour z |
| o3 | v2 | `.xyz` = world position, `.w` = heightmap height at centre |
| o4 | v3 | `.xyz` = camera position, `.w` = horizon projection value |
| o5 | v4 | `.xyz` = heightmap normal, `.w` = min of the 5 height taps |
| o10 | v9 | log-depth interpolator |

---

## 3. The exact math

### 3.1 Vertex shader: heightmap normal, foam factor, horizon

**(a) Height fade** (`waterVS0:49-51`)

```
world  = mul(position, gWorld)
o1.w   = saturate(0.5 * (world.z - waterRenderSimParam.z - 2))
```

0 while the surface is within 2 m of the water level, 1 at 4 m above. Used by
PS2 as the fog/reflection blend factor (`v0.w`, `waterPS2:572`).

**(b) Camera-plane point -> horizon value** (`waterVS0:52-81`)

```
dir      = 2000 * normalize(gViewInverse2.xy)          // horizontal camera forward
p        = (dir.xy, 0) + (gViewInverse3.xy, waterZ) - world.xyz
clip     = mul(p, gWorldViewProj)
t        = (clip.x - 0.5) / clip.y
o4.w     = f(t, |gViewInverse2.z| > 0.9, |gViewInverse0.z| > 0.005)   // sign/pitch select
```

`o4.w` is a signed horizon-projection value in roughly [-1, 1] that PS2 uses to
clamp the reflection sample's Y at the horizon (`waterPS2:559-563`).

**(c) Foam factor** (`waterVS0:82-106`)

```
f = min(16 * max(vColor.x, 1e-10)^4, 1) * (1 - max(normal.z, 1e-10)^64)
f = max(f, 0) * 0.75 + 0.25
o2.w = f * depthFade * vColor.z
depthFade = min((1 - saturate((1 - h0 - hUV.z) * 1000)) * 100, 1)
```

where `h0` is the centre heightmap tap and `hUV.z` its transformed Z. This is the
"shore foam band" driver: bright at grazing normals / low heights, 0.25..1.

**(d) Heightmap normal** (`waterVS0:107-179`)

4 extra taps of s0 at world offsets `(-2,-2)`, `(2,0)`, ... (2 m apart), each
converted to a `(duv, dh*16)` edge vector, then:

```
n = normalize( cross(e0,e1) + cross(e2,e0) + cross(e3,e2) + cross(e1,e3) )
```

The four cross products are individually normalized and summed - a smoothed
central-difference normal of the simulated height field, in world space.

### 3.2 Pixel shader: detail normal + parallax (RAGE "parallax")

`waterPS1:46-68`:

```
t1 = tex2D(s0, v2.xy * 0.002);   n  = (t1.zw - 0.5) * 0.0512
t2 = tex2D(s0, v2.xy * 0.010);   n += (t2.xy - 0.5) * 0.256

dist2 = dot(v2 - v3, v2 - v3)                 // world distance to camera
fade  = max(1 - 0.0004 * dist2, 0)
n     = n * (1 - fade)                        // high-freq layers fade OUT with distance
n    += v1.xy * (fade / v1.z)                  // mesh-normal parallax offset
N     = normalize(float3(n, 1.00001))
```

Two things are happening:

* **Frequency LOD swap.** The 0.002-tile layer is weighted by `(1-fade)` and the
  0.01-tile layer by `fade` (via the `r0.w` multiplies at lines 144-158). At
  distance the normal never disappears: it changes from the fine layer to the
  coarse one. Our IV entry instead fades *all* detail and floors at 25%.
* **Parallax.** The detail-normal UV is offset by the interpolated mesh normal
  divided by `N.z`: `uv += N_mesh.xy * fade / N_mesh.z`. This makes the normal
  map slide as the surface tilts - RAGE's "parallax" term.

`waterPS2` adds a third octave (`0.04545` tile) and a height-varying blend with
the VS heightmap normal (`v4`), but the structure is the same.

### 3.3 Refraction: it offsets the REFLECTION, not the scene

`waterPS1:62-86`:

```
ndc      = clip.xy / clip.w
depthUV  = (0.5 + 0.5*ndc.x, 0.5 - 0.5*ndc.y)              // waterPS1:80-84
offsetUV = (0.5 - 0.5*ndc.x, 0.5 - 0.5*ndc.y)              // note the MIRRORED U
         + rotateByN(normalize(view.xy)) * (0.5 / (0.03 * clip.w))   // ~1/z
refl     = tex2D(s1, offsetUV)                             // waterPS1:86
depth    = tex2D(s2, depthUV)                              // unoffset sample
```

(The U handed to the reflection lookup is `0.5 - 0.5*ndc.x`, the U handed to the
depth lookup is `0.5 + 0.5*ndc.x`. Intent **UNVERIFIED** - likely the reflection
RT is captured mirrored. See §6.)

So the "refraction" is purely a **screen-space offset of the reflection lookup**,
scaled by `1 / view depth` (`0.5/(0.03*z)`, i.e. `16.67/z`). The scene colour is
never fetched; the background is only seen through the hardware alpha blend.
In PS2 the offset is additionally rotated into the reflection normal
(`waterPS2:541-558`):

```
r8  = N * (1 - alpha)^2
rn  = normalize(detailN - 0.5 * view * (1 - alpha)^2 + 1e-5)   // reflection normal tilted by view
reflUV = screenUV + rotateBy(rn, view.xy) * (-0.5 / (0.03*z)),   scale clamped to 2
reflUV.y = max/min against the horizon value v3.w                 // never sample below horizon
refl   = tex2Dlod(s1, reflUV, 0)
```

`(1-alpha)^2` means shallow (transparent) water has a *more* distorted
reflection, deep water a flatter one.

### 3.4 Depth usage and the alpha curve

`waterPS1:90-108`:

```
sceneZ  = logDepthToLinear(tex2D(s2, screenUV))
diff    = sceneZ - waterDepth                       // view-space, >0 = water in front
alpha   = saturate( (max(diff, 0) * waterColour.a * 0.25)^0.25 + 0.125 )
```

`waterPS2:516-537` (the "improved water transparency" branch, `c222.y`):

```
alphaRaw = saturate( max(diff,0) / (0.05 + 0.02 * |waterDepth|^1.125) )   // view-distance normalized
x        = diff > 0 ? alphaRaw * waterColour.a : 0
alpha    = saturate(1 - exp(-3 * x))                 // exp branch (default in FusionShaders)
         = saturate( (x * 0.25)^0.25 + 0.125 )      // legacy pow branch
```

The denominator `0.05 + 0.02*|z|^1.125` is a distance normalization: the same
depth difference counts as less water further away. The exp branch is a proper
Beer-Lambert-style transparency (goes to 0 at the waterline), the pow branch is
the stock IV curve (floor 0.125).

Alpha is then used twice: as the output alpha (blend with the scene) and as the
"un-premultiply" factor of the reflection (`refl /= alpha` at line 101/575,
re-multiplied later).

### 3.5 Fresnel (with the exact asm sign)

`waterPS1:102-107` (identical in PS2 at 580-585):

```
x     = dot(cameraToSurface, N)                       // N faces the camera -> x < 0 above water
x     = (x < 0) ? (1 + x) : 1                         // cmp: above water 1-|NdotV|, below 1
x5    = |x|^5
fres  = 0.2 + 0.6 * x5
```

Above water: `0.2 + 0.6*(1 - NdotV)^5` -> 0.2 face-on, **0.8 at grazing**.
Below water: `x = 1` -> a constant 0.8 (the underside is always a strong mirror).
PS2 evaluates the same curve on `NdotV` against the tilted reflection normal.

### 3.6 Composite

`waterPS1:109-114`:

```
oC0.w = alpha
oC0.rgb = ( waterColour * (0.5 * bottomSkyColour.w)
          + (refl * waterReflectionScale) * (fres * alpha * 0.5) ) * globalScalars.y
```

With SRCALPHA/INVSRCALPHA blending the final pixel is

```
final = alpha * ( waterColour*k + refl*fres*0.5 ) + (1 - alpha) * scene
```

so the reflection reaches at most `0.4 * refl` (grazing, alpha = 1) and the water
tint is always modulated by alpha. `waterPS2:574-613` adds the lit diffuse and
specular:

```
diffuse = saturate(NdotL * c220.z + c220.w) * gDirectionalColour * shadow
spec    = pow( saturate(dot(L, reflect(V, N))), 512 - 511*foam )
          * gDirectionalColour.w * gDirectionalColour * gDirectionalLight.w * shadow
refl    = lerp(refl * -scale + fogColor, refl * scale, v0.w)   // fog by height fade
```

### 3.7 Foam

`waterPS2:590-605` (FusionShaders improved):

```
f  = tex2D(s0, 0.05 * world.xy)                       // base octave
f += tex2D(s0, -2 * uv)  * 0.5
f += tex2D(s0,  4 * uv)  * 0.25
f += tex2D(s0, -8 * uv)  * 0.125
f  = saturate(f - 0.4375)
```

4 octaves at 1x/2x/4x/8x of `0.05*worldXY`, summed as a geometric series and
thresholded at 0.4375. The VS foam factor `v1.w` sets the band width and the
foam-lit colour is mixed in at the end (`lrp r2.xyz, r0.z, r1, r0.xyww`). The
same foam factor also **lowers the specular power** from 512 to 1 (`512-511*foam`)
- foam is rough, open water is a needle.

### 3.8 Water bump simulation (`waterTexPS1`)

`waterSimParam` = c72..c79, `waterTexResValue` = c66 (1/resolution), s0 =
previous normal/height field, s1 = noise.

```
n      = tex2D(s1, uv + vColor.xy)                     // noise
pert   = (n.x*2 - 1) * vColor.w * 10, gated by (n.z - vColor.z) > 0
h      = 9-tap Laplacian of s0 at +/- 1 texel (axial weight 0.7071)
h      = h * 0.146447 - centre
h      = (h * c72.x) + (1 - centre) * c73.x            // integrate + damp
h     *= c75.x
out.y  = h * c79.x + centre.y                          // new height
out.z  = 0.5 * (right.x - left.x) + 0.5                 // normal x (encoded)
out.w  = 0.5 * (up.x   - down.x) + 0.5                  // normal y (encoded)
out.x  = 0.5 * h*c79.x*c79.x + (centre.y - 0.5)*c76.x*c79.x + centre.x
```

This is a damped wave-equation step on a 256x256 heightfield, outputting a
normal-encoded texture. It is the animated source of RAGE's water detail - our
detail map is static.

---

## 4. Comparison table

"our Water" = `main_iv` (`Water_IV`) unless noted; V/GTA5 rows where they differ.

| Feature | RAGE does | our Water does | Verdict |
|---|---|---|---|
| **Reflection source** | Samples the planar reflection RT (`ReflectTextureSampler`, s1) at a distorted screen UV (PS1:86, PS2:568) | Analytic sky gradient `lerp(skyBot, skyTop, saturate(R.z))` + sun glint (`SkyReflection`, W:498-509); no reflection texture | **missing** |
| **Reflection distortion** | UV offset by the normal, perspective-divided by view depth (`16.67/z`), horizon-clamped, `(1-alpha)^2` tilt | No screen-space offset; only the analytic reflected ray direction | **missing** |
| **Reflection weight** | `refl * 0.5 * fresnel * alpha` (PS1:107-113), reflection unpremultiplied then premultiplied | `reflAmt` (IV curve floored by Schlick, capped by `waterParams.w`) as the F lobe of the split | parity in structure; different curve |
| **Fresnel curve** | `0.2 + 0.6*(1-NdotV)^5` above, constant 0.8 below (PS1:102-107) | IV: `0.2 + 0.6*NdotV^5`, floored by Schlick, capped (`WaterIV:1361`); V: `lerp(NdotV,1,0.3)` | **RAGE better** (IV curve is inverted) |
| **Refraction of the scene** | None - background never sampled (only depth) | `tex2D(sceneTex, screenUV + N.xy*scale*rGate)` (`WaterSampleBehind`, W:1121-1128), depth-validated | **we are better** |
| **Refraction offset scaling** | `offset * 0.5/(0.03*z)` = perspective-correct 1/z (PS1:77-83) | Constant screen-space offset, faded by distance `(1-0.7*distFactor)` (W:1107-1116) | RAGE more correct; ours gated by thickness |
| **Depth buffer usage** | One sample at screen UV: `diff = sceneZ - waterZ` -> alpha curve only (PS1:90-108) | Thickness, front/junction fade, body opacity, foam band, caustics attenuation, refraction gate and refraction validity, SSS (W:397-430, 561-722) | **we are better** (much richer) |
| **Alpha / transparency** | `saturate(diff/(0.05+0.02*z^1.125) * a)` -> `1-exp(-3x)` (PS2); stock `(diff*a*0.25)^0.25+0.125` (PS1) | `1 - exp2(-(thickness/NdotV)/halfCol) * timecycA * translucency * vtx * frontFade` (`WaterBodyOpacity`, W:363-374) | mixed: RAGE normalizes by view distance; ours is path-length based |
| **Normal source** | Simulated 256x256 height field (waterTex ping-pong) -> VS heightmap normal + PS detail taps | Static mip-mapped detail map, 2-3 scrolling layers + analytic Gerstner normal from the VS | **RAGE better** (animated, self-consistent) |
| **Heightmap normal** | 5 taps in the VS, world-space central differences at 2 m, 4 normalized cross products (waterVS0:107-179) | 2 sum-of-sines Gerstner slopes in the VS (`Water_VS:105-126`) | parity in function; RAGE follows the real field |
| **Detail normal LOD** | Swaps fine (0.002 tile) -> coarse (0.01) with distance; never disappears (PS1:144-158) | Fades amplitude `1-0.85*distFactor`; IV floors at 25% (`WaterIV:1334`) | **RAGE better** (no detail loss, no pop) |
| **Parallax** | Detail UV += `meshN.xy * fade / N.z` (PS1:57-61); reflection UV is the refracted UV | Named "parallax" but only the refraction offset of the scene (W:1107) | partial: RAGE has normal-map parallax, we have scene parallax |
| **Foam** | 4-octave sum of s0 at 0.05*worldXY, threshold 0.4375, band width by VS foam factor, spec power 512->1 (PS2:590-605) | Shore-depth band `smoothstep(...)` x profile gain, optional s4 tile `.r`, wave-slope breakup (`WaterFoamBand`, W:1024-1044) | **RAGE better** on detail; ours is shoreline-aware |
| **Foam depth mask** | Foam alpha tied to the same depth alpha; band from heightmap seam | `saturate((512 - thickness*depthScale)/512)` for the V/GTA5 foam models (W:1029-1030) | parity (V) |
| **Specular** | `pow(saturate(dot(L, reflect(V,N))), 512-511*foam) * dirCol.w * shadow` (PS2:496-507) | Blinn `NdotH^specPow` + wide base lobe, profile power/intensity, distance fade (W:990-996) | RAGE ties power to foam; ours has a wide lobe; **RAGE better** |
| **Lighting** | ambient blend `amb0/amb1` + directional diffuse with shadow map (PS2:486-507) | Timecycle ambient/directional in `WaterBodyLight` (W:239-248), day-gated; no shadow map | RAGE has shadows; ours has day/night gating |
| **Shadows on water** | Full cascaded shadow filter, 8-16 taps (PS2:175-478) | None | **missing** |
| **Fog** | `lerp(reflection, fogColor, heightFade)` (PS2:571-572) | Far blend toward horizon colour (W:288-293, 508) | parity-ish |
| **Below-water** | No branch: normal never flipped, fresnel constant 0.8, alpha unchanged (PS1:102-103) | Camera-facing normal flip, TIR opacity, below-aware refraction direction, underwater shimmer (W:302-305, 518-523, 957-962) | **we are better** |
| **Caustics** | None in these shaders | Cry-style caustics from s4, shallow band, day-gated (W:701-708, 1059-1069) | **we are better** |
| **Sun pierce / SSS** | None | `SunPierce` (refract toward sun), SSS crest scatter (W:543-555, 716-722) | **we are better** |
| **Vertex waves** | Heightmap-driven normal only; position not displaced | Gerstner displacement + analytic normal (`Water_VS:80-126`) | **we are better** (actual displacement) |
| **Log depth** | Read in PS (PS1:90-92, 116-122), written by PS3 | LinearizeDepth in the PS | parity |

---

## 5. Top 10 divergences ranked by visual impact

Impact = how much the pixel changes vs RAGE at the same camera. "Minimal change"
is the smallest edit in our profile system (`WaterProfile` + the c19-c22 pack +
the entry that reads it).

### 1. No planar reflection - the sky gradient is not a reflection (impact: very high)

RAGE's water is essentially a distorted mirror of the buildings; ours is a
gradient. Grass/foliage/timecyc detail reflected in water is the single biggest
visual cue.

*Minimal change:* add a structural mirror `WaterReflectionModel { SKY_ANALYTIC,
PLANAR_SCREEN }` and one tunable `reflPlanarWeight`; extend the pack with
`c23 = (reflPlanarWeight, reflDistort, horizonClamp, reflFogBlend)`. Shader:
in `WaterReflection`, when `reflPlanarWeight > 0`, replace the tint with
`tex2D(reflTex, screenUV + N.xy * reflDistort / max(viewZ,1))`. C++: a mirrored
camera capture into an RT (the only non-trivial part; `mirrorPass.cpp` is not a
texture source today). Until the RT exists, the field stays 0 and the output is
bit-identical.

### 2. IV fresnel curve is inverted (impact: very high)

RAGE: `0.2 + 0.6*(1-NdotV)^5` (grazing = 0.8, face-on = 0.2). Ours: `0.2 + 0.6*NdotV^5`
(face-on = 0.8, grazing = 0.2). This is why our IV water reads as a flat sheet
with a bright top-down sheen and a dark horizon instead of a mirror at the horizon.

*Minimal change:* `WATER_FRESNEL_IV_PLANAR` in `WaterIV:1361` -> use
`(1 - ivN)` instead of `ivN` (and the below-water branch -> constant 0.8, matching
the `cmp` at PS1:103). `fresnelBias/fresnelPower` already hold 0.2/5 but are not in
the pack - either wire them into c23 or leave the literal.

### 3. Reflection is not the dominant lobe at grazing (impact: high)

RAGE's composite gives the reflection `0.5*fresnel` of the source, and the source
is premultiplied by alpha at blend time; with fresnel 0.8 at grazing that is 0.4
of the reflection RT. Our split gives `F * skyReflect` with F capped by
`waterParams.w` (default < 1) and multiplied by `WaterReflMix(0.7)`.

*Minimal change:* `waterReflectionMix` default 0.7 -> 1.0 for the IV row (it is
`c16.w`, already uploaded) plus the `fresnelBias` fix above. No code change.

### 4. Depth -> alpha curve differs (impact: high)

RAGE normalizes the depth difference by view distance (`0.05+0.02*z^1.125`) and
uses `1-exp(-3x)` - far water gets *more* transparent, and the waterline goes to
alpha 0. Ours uses `1-exp2(-pathLen/halfCol)` with a floor from timecyc alpha and
`frontFade`, and deliberately goes opaque at grazing.

*Minimal change:* add `alphaModel` (structural) and `alphaExpGain` (tunable) to the
pack; in `WaterBodyOpacity`, when the model is RAGE, evaluate
`(1 - exp(-alphaExpGain * saturate(thickness/(0.05+0.02*pow(viewZ,1.125))) * deepColor.w))`.
This is one branch and three instructions.

### 5. Foam has no multi-octave texture (impact: high near shores)

RAGE foam = 4 octaves of the simulated surface texture at `0.05*worldXY`,
thresholded - it has structure and breaks up naturally. Ours is a smooth band
plus an optional s4 tile.

*Minimal change:* add `foamOctaves` (0-4) to the profile; in `WaterFoamBand`,
when `foamOctaves > 0`, sum `tex2D(detailTex, worldXY*0.05*2^i) * 2^-i` for
i = 0..foamOctaves and `saturate(sum - 0.4375)`, then multiply the existing band.
Reuses s1 - no new sampler.

### 6. Normal LOD fades instead of swapping frequency (impact: medium-high)

RAGE keeps a normal at every distance by moving from the fine layer to the
coarse one; ours fades amplitude to zero (IV floors at 25% - a compromise that
leaves a flat far field).

*Minimal change:* reinterpret `distFadeFloor` as a swap weight: in
`WaterSampleNormals`, `wFine = (1-fade)`, `wCoarse = fade` when
`distFadeFloor >= 1` (a new "swap" mode), else today's fade. Profile:
`distFadeFloor = 1.0` for IV. Two mads.

### 7. No animated normal field (impact: medium)

RAGE runs a 256x256 wave simulation every frame; our detail map is static and
only scrolls. Motion coherence (waves growing/decaying, seams healing) is absent.

*Minimal change:* profile field `simWeight`; shader reads a third scrolling tap
with a Laplacian-derived blend as an approximation, or (proper) a C++ ping-pong
RT port of `waterTexPS1` at 256x256 (the shader is 54 instructions, the smallest
real fix). Keep `simWeight = 0` = today.

### 8. Specular model (impact: medium)

RAGE: Blinn-ish on `reflect(V,N)`, power `512-511*foam` (rough foam, needle-sharp
open water), shadowed, using the directional colour. Ours: `NdotH` with a fixed
profile power plus a wide lobe; no foam coupling, no shadow.

*Minimal change:* add a structural mirror `WaterSpecModel { BLINN_NDOTH, RAGE_REFLECT }` and a `specFoamMod` tunable; in `WaterSunSpec`, `specPow *= lerp(1, 1-specFoamMod, foam)` (pass foam in) and use `dot(L, reflect(V,N))` when the model is RAGE. Two lines.

### 9. Refraction offset is not perspective-correct (impact: medium)

RAGE divides the offset by view depth (`0.5/(0.03*z)`); ours is constant in
screen space, scaled only by distance fade and thickness gate. Near water
therefore distorts too little, far water too much.

*Minimal change:* in `WaterRefractUV`, multiply by `clamp(refScale / max(viewZ,1), 0, 2)`
(a `refractPerspective` flag in c23; today's `refractScale` = c8.w is already a
uniform).

### 10. Below-water path (impact: medium, we win)

RAGE has no below-water handling: the normal is not flipped, fresnel is pinned
at 0.8, the reflection is sampled at the sky RT. Ours has the TIR curve, the
camera-facing flip and the underwater shimmer.

*Minimal change:* none - keep. It is the one area where we are strictly better,
and it should not be regressed while porting the RAGE look.

---

## 6. What is *not* in the asm (avoid overclaiming)

* No scene-colour refraction - the background is only seen through the alpha
  blend; the "refraction" is a reflection-UV offset.
* No caustics, no sun pierce, no SSS, no underwater shading, no SSR.
* No cubemap - the reflection is a planar RT (`ReflectTextureSampler`).
* The parallax is a detail-UV offset by the mesh normal, not a view-ray march.
* `waterPS2` is a community rewrite, not stock RAGE: its header lists the
  changes, and several constants (`c217/c218/c220-c223`) are engine-side
  feature toggles, not part of the original shader. The stock path is
  `waterPS1`.
* The `0.5 - 0.5*ndc.x` U used for the reflection lookup vs the `0.5 + 0.5*ndc.x`
  used for the depth sample is **UNVERIFIED** in intent (likely the reflection RT
  is stored mirrored); it is reported as-is.
