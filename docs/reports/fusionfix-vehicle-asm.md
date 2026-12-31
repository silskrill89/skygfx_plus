# GTA IV vehicle paint shader family — asm deep analysis (FusionShaders `win32_30_nv8`)

IV1 lane report. Read-only analysis of:

- `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8` (1739 `.asm`, 103 `.fxc.xml`, 18 `gta_vehicle*` effects)
- `E:\SDKs\GTAIV.EFLC.FusionFix\shaders\GTAIV.EFLC.FusionShaders` (FusionFix's submodule copy)

Scope: `gta_vehicle_paint1/2/3` PS+VS, with the env / dirt / damage / spec / reflection carriers from the same family (`gta_vehicle_vehglass`, `gta_vehicle_chrome`, `gta_cubemap_reflect`) where the paint effects delegate a feature.

---

## 0. TL;DR

- **The two trees are byte-identical.** `diff -rq` over the whole FusionShaders tree returns nothing; the only entry that differs is `.git` (directory in the standalone checkout, gitfile in FusionFix's submodule). FusionFix pins the submodule at commit `a851405` and the standalone checkout is at the same commit. There is **no FusionFix-vs-base asm delta to report**.
- The interesting delta is **FusionShaders vs vanilla GTA IV**, and it is documented inside the asm itself: `// Summary:` headers, commented-out original instructions, hard-coded Fusion constants (`c110`–`c142`) and the FusionFix-injected pixel constants `c208`–`c223`.
- The paint family is an **uber-shader permutation set**: 3 effects (`paint1/2/3`) × 11 VS × 9 PS, selected by 21 techniques each. `PSn` in these filenames means *pixel shader slot n*, **not** PlayStation 2.
- The core forward paint shader (`paint1PS2`, 283 instruction slots) is: albedo × material × vertex colour → signed **dirt blend** (also kills specular) → **spec map** driving both Phong exponent (`α·190` dir / `α·47.5` point) and intensity (`rgb·mask·0.15`) → hemispheric ambient → 1 directional + 2×4 vectorised point lights → **PCSS shadow** → Fresnel-weighted specular → fog or **volumetric fog** → log-depth write.
- Damage is a separate mechanism: a **vertex texture fetch + manual bilinear** decode of a 16-bit fixed-point payload in the VS (`VS1/2/3/4/5/6/7/8/9/10`), and an `R2VB` blit pixel shader (`PS1`, 299 slots) that writes displaced positions back into the vertex buffer.

---

## 1. Sources, method, naming

| Thing | Value |
|---|---|
| Platform profile | `win32_30_nv8` → D3D9 SM3.0 (`vs_3_0` / `ps_3_0`), compiled by Microsoft HLSL compiler 9.26.952.2844 (some 9.23.949.2378) |
| Base tree HEAD | `a8514056851f60b9332d772f37d536be9bc61883` "Merge pull request #55 from sTc2201/main" |
| FusionFix submodule | `160000 commit a851405… shaders/GTAIV.EFLC.FusionShaders` |
| Tree diff | `diff -rq A B` → 0 content differences (only `.git` type differs) |
| XML parsing note | `.fxc.xml` starts with `<?xml version="1.0" encoding="UTF - 8"?>` and has multiple top-level elements; ElementTree needs the declaration stripped and a synthetic root |

Naming used throughout:

- `gta_vehicle_paintNPSm.asm` = **pixel shader** index `m-1` of effect `paintN` (the XML `<PixelShaders>` list is 0-based).
- `gta_vehicle_paintNVSm.asm` = **vertex shader** index `m`.
- Most asms carry a `def c219` (PS) / `def c230` (VS) marker whose `.w` component is a denormal float encoding an integer ID (e.g. `9.6129074653e-43 // 686` = 686 × 2⁻¹⁴⁹). In paint1 the PS IDs are 685–692 (PS1–PS8; PS9 has no marker) and the VS IDs 2700–2708 (VS0–VS8; VS9/VS10 have none). FusionFix's `GetFusionShaderID()` in `source/shaders.ixx` reads an embedded `FusionShader` ID from the bytecode; for VS it subtracts 2000.

---

## 2. Effect inventory (`gta_vehicle_paint1/2/3`)

Technique → VS/PS mapping (identical in all three paint effects):

| Technique | VS | PS | Params (Type,Value) |
|---|---|---|---|
| `blitr2vb` | VS0 | PS1 | — |
| `draw` | VS1 | PS2 | (10,1) (3,1) |
| `drawskinned` | VS2 | PS2 | (8,100) (10,1) (3,1) |
| `lightweight0_draw` | VS1 | PS3 | (10,1) (3,1) |
| `lightweight0_drawskinned` | VS2 | PS3 | (8,100) (10,1) (3,1) |
| `lightweight4_draw` | VS1 | PS4 | (10,1) (3,1) |
| `lightweight4_drawskinned` | VS2 | PS4 | (8,100) (10,1) (3,1) |
| `deferred_draw` | VS3 | PS5 | — |
| `deferred_drawskinned` | VS4 | PS5 | (8,100) (10,0) (3,0) |
| `wd_draw` | VS5 | PS6 | (10,0) (3,0) |
| `wd_drawskinned` | VS6 | PS6 | (10,0) (3,0) |
| `wd_masked_draw` | VS5 | PS7 | (10,0) (3,0) |
| `wd_masked_drawskinned` | VS6 | PS7 | (10,0) (3,0) |
| `wd_local_draw` | VS9 | PS9 | (10,0) (3,0) |
| `wd_local_drawskinned` | VS10 | PS9 | (10,0) (3,0) |
| `wd_local_masked_draw` | VS9 | PS9 | (10,0) (3,0) |
| `wd_local_masked_drawskinned` | VS10 | PS9 | (10,0) (3,0) |
| `unlit_draw` | VS7 | PS8 | — |
| `unlit_drawskinned` | VS8 | PS8 | — |
| `reflection_draw` | VS1 | PS3 | — |
| `reflection_drawskinned` | VS2 | PS3 | — |

`Params` are render-state overrides: **Type 10 = alpha blending**, **Type 8 = skinning bone count**, **Type 3 = alpha test**. So the `wd_*` passes disable blend+alpha-test (pure shadow-map/depth writes), `draw` enables both, and `deferred_draw` leaves the states to the deferred setup.

### 2.1 What differs between paint1, paint2, paint3

Per-file diff of the three trees (only the payload differs, the c219 marker always differs):

| Shader | paint1 vs paint2 | paint1 vs paint3 |
|---|---|---|
| PS1, PS6, PS7, PS9 | marker only | marker only |
| PS2–PS5, PS8 | 10 lines: dirt UV source + marker | 38–296 lines: paint3 adds a second diffuse texture and moves registers |
| VS* | marker only | marker only |

- **paint1**: dirt sampled at `v5` (`dcl_texcoord7`) — `paint1PS2:183 texld r3, v5, s1`.
- **paint2**: dirt sampled at `v0` (base UV) — `paint2PS2:182 texld r3, v0, s1`. Otherwise identical.
- **paint3**: extra `TextureSampler2` (`s1`, sampled at `v0.zw`) × `matDiffuseColor2` (`c72`), lerped into the base by its alpha; `SpecSampler` moves `s2 → s4`, `DirtSampler` `s1 → s2`; material registers shift +1 (`dirtLevel c72→c73`, `dirtColor c73→c74`, `specMapIntMask c74→c75`, `reflectivePowerED c75→c76`, `LuminanceConstants c76→c77`).
  - `paint3PS2:172 texld r1, v0.zwzw, s1`
  - `paint3PS2:182 mul r1, r1, c72`
  - `paint3PS2:183 lrp r0.xyz, r1.w, r1, r4`  (base = lerp(diffuse1·c66, diffuse2·c72, diffuse2.a))

---

## 3. Vertex shader family

All VS are `vs_3_0` with output semantics mapped to PS inputs `v0..v9` (v9 = log-depth interpolator, always declared).

| VS | Techniques | Registers (from header) | Outputs |
|---|---|---|---|
| VS0 | `blitr2vb` | none | `o0` position (passthrough), `o1` texcoord ×(1,1,0,0) |
| VS1 | draw, lightweight0/4, reflection | `b8 switchOn`; `c0-3 gWorld`; `c8-11 gWorldViewProj`; `c12-15 gViewInverse`; `c208 BoundRadius`; `s0 DamageSampler` | o0 clip, o1 uv, o2 normal, o3 view vec, o4 colour, o5 world pos, o6 dirt uv, o10 logdepth |
| VS2 | *skinned | VS1 + `gBoneMtx c64` (48 × float4x3 = 144 regs), `dcl_blendindices v1`, colour in `v5` | same |
| VS3 | deferred_draw | VS1 | same but `o5` = `texcoord6` (screen UV), not world pos |
| VS4 | deferred skinned | VS3 + bone matrix | same |
| VS5 | wd_draw / wd_masked | `b8`; `c0-3 gWorld`; `c60-63 gShadowMatrix`; `c208 BoundRadius`; `s0` | `o0` shadow-space position (z flipped), `o1.x` depth |
| VS6 | wd skinned | VS5 + bone + `c56/57/59` shadow params + `facetMask c208` + `BoundRadius c212` | same |
| VS7 | unlit_draw | `b8`; `c8-11 gWorldViewProj`; `c208`; `s0` | o0 clip, o1 uv, o2 colour, o3 texcoord1 |
| VS8 | unlit skinned | VS7 + bone | same |
| VS9 | wd_local | `b8`; `c0-3 gWorld`; `c56/57/59` shadow params; `c60-63 gShadowMatrix`; `facetMask c208`; `BoundRadius c212`; `s0` | `o0` pos, `o1.xyzw` depth/alpha payload |
| VS10 | wd_local skinned | VS9 + bone | same |

Instruction counts (paint1): VS0 2 · VS1 246 · VS2 238 · VS3 246 · VS4 238 · VS5 124 · VS6 200 · VS7 119 · VS8 125 · VS9 189 · VS10 204. The 8 texture fetches in every non-trivial VS are the damage decode.

### 3.1 The shared damage-displacement block (all VS except VS0)

Present in every VS under `if b8` (switchOn). Pseudocode (`paint1VS1:47-149`):

```
d     = length(v0)                                  // 48-50
inv   = 1/(d + 1e-5)                                // 51-52
uv    = (v0.xy * inv * 0.5 + 0.5) * 126.7327        // 53-65  sphere-ish projection
// 4 texldl taps of s0 (DamageSampler) at the 4 bilinear corners  // 66-77
// each tap: reconstruct a 16-bit fixed-point value from 8-bit channels
//   hi = floor(t*65536); lo = (t - hi*65536)/256; value = hi*256 + floor(lo) ...
//    with sign/frac corrections via slt/mad                 // 78-133
// bilinear blend of the 4 corners → v ∈ [0,256]
disp  = (v - 128) / 128                              // 134-144
pos   = v0 + disp * 0.5 * min(d / BoundRadius, 1)    // 145-149
```

The same block then reconstructs the damaged normal by projecting the decoded offset onto a triangle plane (`paint1VS1:159-249`) and normalising. `VS2` additionally transforms `pos`/`N` by a single bone matrix (`paint1VS2:259-266`, one influence only, `mova a0.x` from `v1.x`).

Rationale for the manual bilinear: `DamageSampler` is a *vertex* texture (integer data), point-sampled, so the shader does the 2×2 filter and fixed-point unpack itself.

### 3.2 Forward VS tail (VS1)

```
world = mul(gWorld, pos)                       // 259-262
clip  = mul(gWorldViewProj, world)             // 272-276
o1    = v2                                    // base UV
o2    = normalize(mul(gWorld, N))             // 265-271  world normal
o3    = gViewInverse[3] - world                // 264, 281  view vector (camPos - P)
o4    = float4(v1.rgb, 1)                      // 280
o5    = world                                 // 281
o6    = v3                                    // dirt UV (texcoord1)
```

### 3.3 Shadow-caster VS (VS5)

Same damage block, then `world = gWorld·pos`, `o0 = gShadowMatrix·world`, with a **reversed depth** flip and `w=1`:

```
min r0.z, r0.z, 1
add o0.z, -r0.z, 1          // paint1VS5:148-149  (1 - z)
mad o0.xyw, r0.xyzx, c7.xxzy, c7.yyzx   // :150  → (x, y, 1-z, 1)
mov o1.x, r0.w             // :151  depth for PS9-style compare
```

VS9 (`wd_local`) additionally transforms into cascade space with `gShadowParam0123/891113/14151617` and emits a 4-component payload `o1` used by PS9's `texkill` (`paint1VS9:195-220`, `paint1PS9:19-24`).

---

## 4. Pixel shader family

Instruction counts (paint1): PS1 299 (16 tex) · PS2 283 (15 tex) · PS3 179 (15 tex) · PS4 232 (15 tex) · PS5 78 (3 tex) · PS6 1 · PS7 1 · PS8 15 (2 tex) · PS9 6.

### 4.1 PS1 (`blitr2vb`) — damage buffer → vertex buffer

- Registers: `b8 switchOn`; `c66 BoundRadius`; `s0 DamageSampler`; `s1 DamageVertBuffer`.
- Stages: sample the packed vertex buffer (`s1`, `paint1PS1:32`) → decode 16-bit fixed point with the same floor/frac trick as the VS (`:34-115`) → 4-tap manual bilinear of `s0` (`:49-59`) → plane projection of the damaged normal (`:116-306`) → output the modified position.
- Output: `cmp oC0.xyz, -r0_abs.w, r0, r1` (`:309`) selects damaged vs original, `mov oC0.w, r0.w` (`:310`).
- This PS runs on a quad and writes the result into the vertex buffer via render-to-vertex-buffer (R2VB), i.e. it is the write-back half of the damage system whose read half is in the VS.

### 4.2 PS2 (`draw`) — the core paint shader

Parameter/register set (`paint1PS2:59-113`, abbreviated):

- Material: `matDiffuseColor c66`, `dirtLevel c72`, `dirtColor c73`, `specMapIntMask c74`, `reflectivePowerED c75`, `LuminanceConstants c76`
- Textures: `TextureSampler s0`, `DirtSampler s1`, `SpecSampler s2`, `gShadowZSamplerDir s15`
- Lighting: `gDirectionalLight c17`, `gDirectionalColour c18`, `gLightAmbient0/1 c37/38`, `globalScalars c39`, `gLightPosX/Y/Z c19-21`, `gLightDirX/Y/Z c22-24`, `gLightFallOff c25`, `gLightConeScale/Offset c26/27`, `gLightColR/G/B c29-31` (4 lights packed per float4), `gLightPointPosX/Y/Z c32-34`, `gLightPointColR/G/B c35/64/65`, `gLightPointFallOff c36`, `gLightDir2X/Y/Z c67-69`, `gLightConeScale2/Offset2 c70/71`
- Shadow/fog: `gViewInverse c12`, `gDepthFxParams c16`, `globalFogParams c41`, `globalFogColor c42`, `globalFogColorN c43`, `gShadowParam* c53/56/57/58/59`, `gFacetCentre c54`, `gShadowMatrix c60`
- FusionFix-injected (not in the parameter list): `c209-c218` and `c220-c223`; of these this shader actually reads `c209 c210 c211 c212 c213 c214 c215 c216 c217 c218 c220 c221 c223` (see §6.4). `c208`, `c219` (ID marker) and `c222` are not referenced here.
- `NearFarPlane c128` is declared but never referenced.

Inputs: `v0` UV, `v1` world normal, `v2` view vector, `v3` vertex colour, `v4` world position, `v5` dirt UV, `v9` log-depth vec.

**Stage 1 — material decode (`:168-194`)**

```
base    = tex2D(s0, v0) * matDiffuseColor * v3          // 168,177,178
specTex = tex2D(s2, v0)                                  // 171
specPow = specTex.a * reflectivePowerED                  // 172
specExpP= specPow * 47.5                                 // 173   (point lights)
specInt = dot(specTex.rgb, specMapIntMask) * reflectivePowerED * 0.15   // 174-176
lumaV   = dot(v3.rgb, LuminanceConstants) * globalScalars.z             // 179-180
if (dirtLevel > 0) {
    d        = tex2D(s1, v5).x                           // 183
    k        = d * dirtLevel                             // 184
    base     = (d >= 0) ? lerp(base, dirtColor, k) : base // 185-190
    dirtFac  = (d >= 0) ? 1 - k : 1                       // 185-190
} else dirtFac = 1
specInt *= dirtFac                                       // 194
```

Note the signed-texture fallback: a negative dirt texel means "no dirt" and leaves the base untouched. Dirt therefore attenuates both albedo and specular with the same factor.

**Stage 2 — normals and view (`:169-170, 195-196`)**

```
N = normalize(v1 + 1e-5)      // world normal
V = normalize(v2 + 1e-5)      // view vector
```

**Stage 3 — ambient + directional (`:197-214`)**

```
hemi    = saturate(0.5 - 0.5*N.z)                        // 197
ambient = lerp(gLightAmbient0, gLightAmbient1, hemi)     // 198-199
R       = reflect(-V, N)                                 // 200-202  (= 2(N·V)N - V)
NdotL   = saturate(dot(N, -gDirectionalLight.xyz) * c220.z + c220.w)  // 204,210
shadow  = PCSS(...)                                     // §4.2 stage 6
specDir = gDirectionalColour.rgb * gDirectionalColour.w
        * pow(saturate(dot(-gDirectionalLight.xyz, R) + 1e-5), specPow*190 + 1e-5) * shadow  // 203,211-214,536-539
diffDir = gDirectionalColour.rgb * gDirectionalColour.w * NdotL * shadow                   // 203,538-539
```

The directional specular is then multiplied by `gDirectionalLight.w` again in the combine (`:592 mad r3.xyz, r7, c17.w, r8`).

`c220.z/.w` is the "unclamped directional" toggle: `(4/3, -1/3)` reproduces the original `saturate((NdotL-0.25)*4/3)` (the two original instructions are commented out at `:208-209`), `(1, 0)` gives plain `saturate(NdotL)`.

**Stage 4 — two vectorised point lights (`:541-643`)**

Each group of instructions processes **4 lights at once** because `gLightPosX` is a float4 of 4 lights' x coordinates, etc. Two sets are evaluated (lights A: `c19-31`, lights B: `c32-36/64-65/67-71`).

```
for each light group (4 lights/lane):
    d      = lightPos - P                                // 541-543, 593-595
    dist2  = dot(d, d)                                   // 544-546
    invD   = rsqrt(dist2 + 1e-6)                         // 547-551
    a      = max(1 - dist2 * gLightFallOff, 0)           // 553-554
    a      = a*a; a = a*a - 0.1; a = (a > 0) ? a*1.11111 : 0   // 555-558
    ndl    = dot(d, N)                                   // 559-561
    E      = saturate(invD * ndl * a)                     // 562-563
    cone   = saturate(dot(d, -lightDir) * invD * gLightConeScale + gLightConeOffset) // 564-570
    E     *= cone
    spec   = exp(specExpP * log(saturate(dot(d, R) * invD)))  // 571-584
    spec  *= E
    colR   = dot(gLightColR, E); colG = dot(gLightColG, E); colB = dot(gLightColB, E)
    specR  = dot(gLightColR, spec); ...
```

**Stage 5 — combine (`:642-666`)**

```
lightDiffuse  = ambient * lumaV + diffDir + pointDiffuse       // 540, 642
lightSpecular = specDir * gDirectionalLight.w + pointSpec       // 592, 643
fresnel       = saturate(0.5 + 0.5*(1 - |dot(V,N)|)^4)          // 644-648
specInt      *= fresnel                                        // 649
color         = base * lightDiffuse + specInt * lightSpecular   // 650-652
alpha         = base.a * globalScalars.x                        // 653
```

**Stage 6 — shadows (`:219-528`)**

- Cascade mask from view depth vs `gFacetCentre` / `gShadowParam18192021` (`:219-223`).
- `// Shadow Fixes` banner (`:224-266`): cascade ranges, current/previous range, depth-based blend factor (`v9.w`), resolution-scaled bias/blur, FOV-scaled normal-offset bias, filter-stretch fix, cascade leak fix.
- Projection: `dp4` with `gShadowParam0123/4567/891113/14151617` (`:267-271`).
- `// Improved Shadow Filter` banner (`:276-412`): rotated Poisson taps from `c130-c137` (8 float4 offsets → 16 taps per stage), rotated by `sincos` of interleaved-gradient-noise from screen position (`c118`, `:277-283`); blocker search (`:310-313`, `:334-338`, …) accumulating `blockerSum/blockerCount` (`dp4 r25.x, r23, r24 // blocker sum`, `dp4 r25.y, r23, c110.y // blocker count`); penumbra estimate (`:390-399`: `penumbra = (recvZ - avgBlockerZ)/avgBlockerZ`), clamped by `c217.x` max softness and floored by `c218.x` min softness; optional CHSS path (`if_eq -c218_abs.z, c218_abs.z`, `:285`).
- The second pass (`:414-528`) is selected by `c221.x` (definition) and does either 4 rotated taps or 16 fixed taps.
- `// Improved Fadeout` banner (`:529-535`): `f = saturate(depth / gShadowParam18192021.w)²`, `shadow = lerp(shadow, 1, f)` (fades the shadow out with distance).

**Stage 7 — fog (`:653-666`)**

```
fogAmt = saturate((depth - gDepthFxParams.z) / (gDepthFxParams.w - gDepthFxParams.z))
luma   = dot(color, float3(0.2125,0.7154,0.0721))
color  = lerp(color, luma, 1 + fogAmt*(gDepthFxParams.x-1))
color *= pow(luma, fogAmt*(gDepthFxParams.y-1))
```

**Stage 8 — volumetric fog (`:667-749`)**

Branch: `if ((globalFogParams.x - 1000) * c210.y >= 0)` → classic fog above; else analytic atmosphere:

```
V      = normalize(P - camPos); dist = |P - camPos|; invDist = 1/dist
sky    = lerp(c212.rgb, c213.rgb, saturate(V.x*0.5+0.5))       // :691-693
sky    = sky * (1 - saturate(V.z*c212.w)*(1-c213.w)) + c214.rgb // :694-696
sun    = saturate(dot(V, c216.xyz))                             // :698
phase  = sun^3 * ...; mie = ...                                 // :700-721
inscatter = (sky*phaseWeight + mie) * c214.w
ext    = exp(-c211.y * (V.z*heightTweak)) * ...                 // :726-745
color  = lerp(color, lerp(globalFogColorN, inscatter, ext^c211.z), ext)  // :747-748
```

Constants (`source/shaders.ixx` in FusionFix): `c210` = (1/maxPQ, volFogEnabled, smoothLightVolumes, 0); `c211` = (density, heightFalloff, power, altitudeTweak); `c212` = (azimuthColor.rgb, azimuthHeight); `c213` = (azimuthColorEast.rgb, azimuthStrength); `c214` = (skyColor.rgb, hdrExposure); `c215` = (sunColor.rgb, hdrSunExposure); `c216` = (sunDir.x, -sunDir.z, sunDir.y, 0).

**Stage 9 — log depth (`:751-757`)**

```
mul r19.x, v9.w, c209.x        // v9.w * (1/near)
log r19.x, r19.x
mul r19.x, r19.x, c209.y       // * 1/log2(far/near)
rcp r19.y, v9.w; mul r19.y, r19.y, v9.z   // (far/near)/w  fallback
cmp oDepth, -|v9.y|, r19.y, r19.x
```

`c209` is set by FusionFix as `(1/near, 1/log2(far/near), far/near, near)` (`shaders.ixx:330-360`).

### 4.3 PS3 (`lightweight0` + `reflection_draw`)

Same material/dirt/ambient/directional/shadow/fog/volumetric code as PS2, but **zero point lights**: 179 slots instead of 283. Registers drop `gLightPosX/Y/Z`, `gLightDirX/Y/Z`, `gLightFallOff`, `gLightCone*`, `gLightCol*`, `gLightPoint*`, `gLightDir2*`. The directional specular is folded in at `:488` by `mul r5.xyz, r5, c17.w` instead of the PS2 `mad`.

Because `reflection_draw` uses this shader, the "reflection" pass of a vehicle is rendered with the cheap 0-point-light variant.

### 4.4 PS4 (`lightweight4`)

PS2 with **one** point-light group (lights A only): `gLightPosX/Y/Z c19-21 … gLightColR/G/B c29-31`; the second group (`gLightPoint*`, `gLightDir2*`, `gLightCone*2`) is absent. 232 slots.

### 4.5 PS5 (`deferred_draw`) — G-buffer writer

Header: `// Summary: stipple mask + added snow toggle + adjusted normal encoding`.

Registers: `gDirectionalLight c17`, `globalScalars c39`, `stencil c52`, `matDiffuseColor c66`, `matDiffuseColor2 c72`, `dirtLevel c73`, `dirtColor c74`, `specularFactorED c75`, `specularColorFactorED c76`, `specMapIntMask c77`, `specular2FactorED c78`, `specular2ColorIntensityED c79`, `specular2Color c80`, `reflectivePowerED c81`, `LuminanceConstants c82`; `s0` albedo, `s1` dirt, `s2` spec.

Stages:

1. **Snow override (`:67-71`)**:
   ```
   dirt = float4(dirtColor, dirtLevel)
   if (snow) dirt = float4(1,1,1, saturate(dirtLevel*10))
   ```
2. **Material (`:72-86`)** as PS2, plus `dp3 r3.y, v3, c82` written to `oC2.z = luma * globalScalars.z` (`:85-86`).
3. **Dirt (`:88-96`)** as PS2.
4. **Dual specular (`:100-125`)** (exact decode):
   ```
   spec1  = dot(specTex.rgb, specMapIntMask) * reflectivePowerED * 0.15   // r3.x
   pow1   = specTex.a * reflectivePowerED * 190                            // r2.w
   t      = pow1 / (lumaV * specularFactorED)                              // :103-105
   k      = specular2ColorIntensityED² / specularColorFactorED             // :106-111
   spec2  = k * specular2Color                                              // :114
   spec2 *= 6.8 * specular2FactorED                                         // :102,109
   specPow= pow(max(NdotL,1e-5), spec2 * t)                                 // :115-123
   oC0.rgb= (specular2ColorIntensityED > 0) ? base + spec2*specPow : base   // :124-125
   ```
5. **Normal encode (`:128-137`)**:
   ```
   Nn  = N + 1
   hi  = floor(Nn*128); frac = Nn*128 - hi
   lo  = floor(frac*float3(8,8,4))
   oC1.xyz = hi/256                         // 8-bit high
   oC1.w   = dot(lo, float3(32,4,1)) / 255  // 2-2-2 low bits packed
   ```
6. **Spec/depth outputs (`:126-127,139-146`)**:
   ```
   oC2.x = (dirtFac * matDiffuseColor2.w) * 0.5
   oC2.y = sqrt(specPow * matDiffuseColor2.w / 512)
   oC3   = float4(stencil.x, 0, 0, 0)       // stipple mask: mul oC3, r4.xyyy, c52.x with r4=(1,0,6.8,…)
   ```
7. Log-depth write (`:148-154`).

### 4.6 PS6 / PS7 (`wd_draw`, `wd_masked_draw`)

One instruction each: `mad oC0, v0.x, c0.xxxy, c0.yyyx` → `oC0 = (v0.x, v0.x, v0.x, 1)`. No samplers, no params. These passes disable alpha test and blending (Params type 3 = 0), so the pixel shader is a stub whose only job is to keep the depth write.

### 4.7 PS8 (`unlit_draw`)

Registers: `globalScalars c39`, `matDiffuseColor c66`, `dirtLevel c72`, `dirtColor c73`; `s0` albedo, `s1` dirt at `v2` (texcoord1). 15 slots: albedo×material×colour, dirt lerp, alpha × `globalScalars.x`, log depth. No lighting.

### 4.8 PS9 (`wd_local`)

Registers: `gShadowParam14151617 c56`. 6 slots:

```
abs r0.x, c56.x
cmp r0.x, -r0.x, 1, 0            // r0.x = (c56.x > 0) ? 0 : 1   (NaN-safe sign test)
add r0.y, 0.01, -v0.z
mul r0, r0.x, r0.y
texkill r0                      // discard when r0.x*depth > 0
mov oC0, v0.w
```

A depth-based alpha test for the "local" shadow casters, driven by a shadow parameter rather than a texture.

---

## 5. Material subsystems across the family

### 5.1 Paint / specular

- Single specular map (`SpecSampler`) with a **dual-purpose** channel split: `.a` = exponent scale, `.rgb` masked by `specMapIntMask` = intensity scale.
- Directional Phong exponent = `α·190`, point-light exponent = `α·47.5` (`paint1PS2:173,213`).
- Specular lobe is Phong (`R = reflect(-V,N)`, `dot(L,R)`), not Blinn (`paint1PS2:200-202,211`).
- Fresnel factor `0.5+0.5(1-|N·V|)⁴` multiplies the specular intensity (`:644-649`).
- `vehglass` uses the same spec chain plus an environment map; `chrome` has **no** environment sampler at all (`gta_vehicle_chromePS2` declares only `s0/s1/s2/s15`) — chrome is pure Phong with a high exponent.

### 5.2 Dirt

Identical structure in PS2/3/4/5/8: signed dirt texel `d`; `base = lerp(base, dirtColor, d*dirtLevel)`; specular × `(1-d*dirtLevel)`; negative `d` = clean. Snow mode (PS5 only) replaces `dirtColor` with white and boosts `dirtLevel` ×10.

### 5.3 Damage

Read side: VS samples `DamageSampler` (vertex texture) with 8 taps per vertex and reconstructs 16-bit fixed-point values by hand; displaces along the normal with a `min(dist/BoundRadius,1)` falloff. Write side: PS1 (`blitr2vb`) does the same decode and writes the displaced position back through R2VB. `BoundRadius` is the per-vehicle normalisation radius (`c208`, or `c212` when the shadow parameters occupy `c208`).

### 5.4 Environment / reflection

- **Paint** has no environment sampler. Reflections on paint come from the specular lobe only.
- **vehglass PS2** (`EnvironmentSampler s4`) is the only vehicle material here with a true env map. Paraboloid mapping (`gta_vehicle_vehglassPS2:191-211`):
  ```
  R = reflect(-V, N)
  uv = 1 - (R.xy / (2*(1+saturate(R.z))) + 0.5)      // 196-201
  env = tex2Dlod(s4, uv)                             // 203
  w   = saturate(R.z * 5)                            // 204  (grazing-angle weight)
  envFres = 0.2*(1-|N·V|)^4                          // r1.z from :188 (c2 = 0.8,0.5,0.2,0)
  envSpec = env * w * envFres * 10 * (2*globalScalars.w) * reflectivePowerED * 1.8   // 205-211
  ```
- **gta_cubemap_reflect** is the full lit reflection shader (`samplerCUBE EnvironmentSampler s1`, `StippleTexture s10`, shadow map `s15`) used to render the environment cube; `gta_cubemap_reflectPS1:171 texld r1, r1, s1` samples the cube directly.
- **Badges / lightsemissive** also carry `EnvironmentSampler`, so the env feature is per-material, not per-effect.

---

## 6. What FusionShaders / FusionFix changed

### 6.1 Tree diff (the literal question)

`diff -rq` between the two trees: **no differences** across all 1739 asm, 103 xml, snippets and resources. Same commit (`a851405`). FusionFix does not patch the shader sources in its submodule; it consumes them as-is (buildshaders.bat compiles the `.fxc.xml` through RageShaderEditor and copies the `.fxc` into the game's update folder).

Per-family result (base vs FusionFix copy): `gta_vehicle_paint1` 0 differing files · `gta_vehicle_paint2` 0 · `gta_vehicle_paint3` 0 · `gta_vehicle_vehglass` 0 · `gta_vehicle_chrome` 0 · `gta_vehicle_badges` 0 · `gta_vehicle_lightsemissive` 0 · `gta_cubemap_reflect` 0 · every other folder 0.

### 6.2 Documented changes inside the asm (`// Summary:` headers)

| Shader | Summary |
|---|---|
| paint1/2/3 PS2, PS3, PS4 (and most vehicle PS) | `improved cascaded shadows + added volumetric fog + added unclamped directional toggle` |
| paint1/2/3 PS5 | `stipple mask + added snow toggle + adjusted normal encoding` |
| cubemap_reflect PS1/… | `removed unnecessary stipple + improved cascaded shadows + added volumetric fog + added unclamped directional toggle` |
| other vehicle PS5s | `stipple mask` or `stipple mask + added snow toggle` |

### 6.3 Visible edits inside the paint asm

- **Unclamped directional toggle** (`paint1PS2:208-211`, `PS3:156-158`, `PS4:184-186`):
  ```
  // add r1.z, r1.z, c3.w          ← original
  // mul_sat r1.z, r1.z, c2.z      ← original
  mad_sat r1.z, r1.z, c220.z, c220.w
  ```
- Shadow code banners: `// Shadow Fixes` (`PS2:224-266`), `// Improved Shadow Filter` (`PS2:276-412`), `// Improved Fadeout` (`PS2:529-535`), plus hard-coded filter constants `c110-c142` defined at the top of PS2/3/4 (`PS2:139-155`).
- `// LogDepth Write` blocks at the end of every forward PS (`PS2:751-757`) and `dcl_texcoord9 v9` + `dcl_texcoord9 o10 // LogDepth Interpolator` in VS/PS.

### 6.4 Injected constants (set by FusionFix, not part of the original RAGE params)

| Const | Set in `shaders.ixx` | Contents |
|---|---|---|
| `c208` | :607 | (SSAO intensity, SS density, SS decay, 0) |
| `c209` | :359 | (1/near, 1/log2(far/near), far/near, near) |
| `c210` | :597 | (1/maxPQ, volumetricFog on, smooth light volumes, 0) |
| `c211` | :579 | (vol fog density, height falloff, power, altitude tweak) |
| `c212` | :65 | (azimuth colour rgb, azimuth height) |
| `c213` | :81 | (azimuth colour east rgb, azimuth strength) |
| `c214` | :97 | (sky colour rgb, HDR exposure) |
| `c215` | :113 | (sun colour rgb, HDR sun exposure) |
| `c216` | :127 | (sunDir.x, -sunDir.z, sunDir.y, 0) |
| `c217` | :450 | (CHSS max softness, CHSS light size, tonemapping, noBloomColorShift) |
| `c218` | :438 | (shadow softness, shadow bias, CHSS on, cascade blend size) |
| `c220` | :483 | (water half-pixel x, water half-pixel y, unclamp scale, unclamp offset) |
| `c221` | :522 | (definition, snow, menu blur, tree alpha mul) |
| `c222` | :545 | (autoexposure, smooth shorelines, gamma, motion blur) |
| `c223` | :567 | (tree lighting offset, FOV scale, definition, night flag) |

### 6.5 Behavioural summary of the Fusion changes in the paint shaders

1. Cascaded shadows: cascade mask/blend rework, leak fix, filter-stretch fix, normal-offset bias.
2. PCSS-quality filter with rotated Poisson taps, blocker search and penumbra estimate, switchable CHSS.
3. Fadeout smoothing at the cascade/distance limit.
4. Volumetric fog (analytic height fog + sun in-scattering) replacing the classic fog when enabled.
5. Unclamped/configurable directional-light terminator.
6. Deferred pass: stipple mask, snow dirt override, packed normal encoding.
7. Logarithmic depth buffer output.

---

## 7. Appendix

### 7.1 File map (paint1)

| File | Lines | Slots | Role |
|---|---|---|---|
| `gta_vehicle_paint1VS0.asm` | 13 | 2 | blit passthrough |
| `gta_vehicle_paint1VS1.asm` | 286 | 246 | forward draw |
| `gta_vehicle_paint1VS2.asm` | 281 | 238 | forward draw skinned |
| `gta_vehicle_paint1VS3.asm` | 281 | 246 | deferred draw |
| `gta_vehicle_paint1VS4.asm` | 281 | 238 | deferred draw skinned |
| `gta_vehicle_paint1VS5.asm` | 153 | 124 | shadow caster |
| `gta_vehicle_paint1VS6.asm` | 238 | 200 | shadow caster skinned |
| `gta_vehicle_paint1VS7.asm` | 153 | 119 | unlit |
| `gta_vehicle_paint1VS8.asm` | 163 | 125 | unlit skinned |
| `gta_vehicle_paint1VS9.asm` | 220 | 189 | local shadow caster |
| `gta_vehicle_paint1VS10.asm` | 240 | 204 | local shadow caster skinned |
| `gta_vehicle_paint1PS1.asm` | 312 | 299 | damage R2VB blit |
| `gta_vehicle_paint1PS2.asm` | 759 | 283 | forward draw (2×4 point lights) |
| `gta_vehicle_paint1PS3.asm` | 605 | 179 | lightweight0 / reflection |
| `gta_vehicle_paint1PS4.asm` | 684 | 232 | lightweight4 (1×4 point lights) |
| `gta_vehicle_paint1PS5.asm` | 156 | 78 | deferred G-buffer |
| `gta_vehicle_paint1PS6.asm` | 9 | 1 | depth stub |
| `gta_vehicle_paint1PS7.asm` | 9 | 1 | masked depth stub (identical to PS6) |
| `gta_vehicle_paint1PS8.asm` | 57 | 15 | unlit |
| `gta_vehicle_paint1PS9.asm` | 25 | 6 | local shadow depth test |

### 7.2 GMEM/YMEM constant quick reference (paint PS2/3/4)

| Range | Meaning |
|---|---|
| `c0-c10` | inline literals (`def`), per-shader |
| `c12-15` | `gViewInverse` (c15 = camera position) |
| `c16` | `gDepthFxParams` |
| `c17` | `gDirectionalLight` (direction + intensity in `.w`) |
| `c18` | `gDirectionalColour` (rgb + intensity `.w`) |
| `c19-36` | point lights A + B, packed 4 lights per float4 |
| `c37-38` | `gLightAmbient0/1` |
| `c39` | `globalScalars` (x alpha, z ambient, w reflection) |
| `c41-43` | fog params/colors |
| `c53-63` | shadow params + `gShadowMatrix` |
| `c64-71` | point light colours B, dirs B, cones B |
| `c66` | `matDiffuseColor` |
| `c72-76` | dirt/spec/luminance material params |
| `c110-c142` | inline shadow/filter/atmosphere literals |
| `c208-c223` | FusionFix-injected (see §6.4) |

---

## 8. What `VehiclePBR_Modern` could adopt, ranked

Our current `shaders/ps/CarPaint_Reflections.hlsl` already has GGX/Smith/Schlick, a dual-paraboloid env map, metallic flake and a plain dirt lerp. The list below is ranked by value ÷ effort, and only includes things we do **not** already do.

### 1. PCSS shadow filtering (rotated Poisson + blocker search)
Why: our shadow path is the biggest quality gap; GTA IV's Fusion filter is a compact, SM3.0-proven PCSS.
Evidence: `gta_vehicle_paint1PS2.asm:276-283` (interleaved-gradient-noise rotation + `sincos`), `:310-313` (`dp4 r25.x, r23, r24 // blocker sum` / `dp4 r25.y, r23, c110.y // blocker count`), `:390-399` (penumbra estimate), `:401-405` (softness clamp `c217.x`/`c218.x`), `:529-535` (distance fadeout).
Adopt: 8–16 rotated taps, blocker search pass, `penumbra = (recvZ-avgBlockerZ)/avgBlockerZ`, clamp by max softness. Cost: 2 short loops.

### 2. Dirt model that attenuates specular with the same factor as albedo
Why: cheap, physically plausible, and our dirt currently only tints albedo.
Evidence: `paint1PS2:184-194` (`k = d*dirtLevel`, `lrp base`, `mul r1.x, r1.x, r3.x` → spec × (1-k)).
Adopt: `float k = dirt*dirtLevel; base = lerp(base, dirtColor, k); spec *= (1-k);` plus the signed-texture fallback (`cmp` on `-d`).

### 3. Spec map driving both exponent and intensity
Why: one texture gives artists per-texel gloss and spec strength with the mask trick; matches our `specMapTex` already bound at s2.
Evidence: `paint1PS2:171-176` (`specTex.a*reflectivePowerED`, `dot(specTex.rgb, specMapIntMask)*reflectivePowerED*0.15`, exponent ×190), `:213-214` (`mad r1.w, r1.w, c0.x, c0.y` → `pow`).
Adopt: `alpha = specTex.a*reflectivePowerED; exponent = alpha*190; intensity = dot(specTex.rgb, mask)*reflectivePowerED*0.15;` keep our GGX but drive roughness from `1/alpha`.

### 4. Fresnel weighting of the specular lobe
Why: one instruction chain, big visual payoff on car paint at grazing angles.
Evidence: `paint1PS2:644-649`:
```
dp3 r2.x, r4, r2            // N·V
add r2.x, -r2_abs.x, 1
mul r2.x, r2.x, r2.x
mul r2.x, r2.x, r2.x        // (1-|N·V|)^4
mad_sat r2.x, r2.x, 0.5, 0.5
mul r1.x, r1.x, r2.x
```
Adopt: `spec *= 0.5+0.5*pow(1-abs(NdotV),4)`.

### 5. Hemispheric ambient
Why: replaces a flat ambient term with a sky/ground gradient for free.
Evidence: `paint1PS2:197-199` (`hemi = saturate(0.5-0.5*N.z); ambient = lerp(ambient0, ambient1, hemi)`).
Adopt in our ambient/IBL fallback path: `ambient = lerp(ground, sky, 0.5-0.5*N.z)`.

### 6. Vectorised light packing (4 lights per float4)
Why: we upload 7 directional lights as 7 separate registers; GTA IV packs 4 lights per float4 and does one 4-wide instruction stream.
Evidence: `paint1PS2:541-570` (`add r3, c19, -v4.x` … `dp4 r6.x, c29, r9`), register table `:67-83` (`gLightPosX c19`, `gLightColR c29` … each a float4 of 4 lights).
Adopt: pack our 7 direct lights as `float4 lightPosX[2]`, etc., and unroll two groups of 4 (second group masked).

### 7. Point-light attenuation window
Why: smoother cutoff than a plain `1-d²` and no banding at the radius.
Evidence: `paint1PS2:553-558`:
```
mad r9, r9, -c25, r10.x   // 1 - d²·falloff
max r12, r9, c1.w
mul r9, r12, r12
mad r9, r9, r9, c4.x      // a²·a² - 0.1
mul r11, r9, c4.y        // ×1.1111
cmp r9, r9, r11, c1.w
```
Adopt: `a = max(1-d²/r²,0); a = a*a; a = a*a; a = max(a-0.1,0)*1.1111;`.

### 8. Paraboloid environment mapping
Why: cheaper and better distributed than our spherical UV for the env map, and it is what GTA IV glass uses.
Evidence: `gta_vehicle_vehglassPS2:196-203`:
```
mov_sat r1.x, r5.z
add r1.x, r1.x, c1.w ; add r1.x, r1.x, r1.x ; rcp r1.x, r1.x
mad r4.xy, r5, r1.x, c2.y
add r4.xy, -r4, c1.w
texldl r4, r4, s4
```
Adopt as an alternative to `SphereEnvMapUV` when the env source is a paraboloid render target.

### 9. Configurable directional terminator (`saturate(NdotL*scale+offset)`)
Why: trivial, gives art control over the light wrap exactly like the FusionFix toggle.
Evidence: `paint1PS2:208-211` with `c220.z/.w` (`shaders.ixx:483` sets `(1,0)` or `(4/3,-1/3)`).
Adopt: expose `directionalScale/Offset` in `fxParams`/`pbrParams`.

### 10. Damage-driven vertex displacement (VS damage block + PS1)
Why: a real dent model that could feed our damage system; highest effort.
Evidence: `paint1VS1.asm:47-149` (decode + displace `mad r3.xyz, r3, c4.z, v0`), `paint1PS1.asm:32-132` (same decode on the R2VB write-back), `paint1PS1.asm:309-310` (`cmp oC0.xyz, -r0_abs.w, r0, r1`).
Adopt only if we get a per-vehicle damage texture; the manual bilinear/fixed-point decode is needed because vertex textures are point-sampled.

### 11. Packed normal encoding for MRT (high 8 bits + 2-2-2 low bits in alpha)
Why: only if we ever write a normal G-buffer; it is a compact 8-8-8-8 scheme.
Evidence: `paint1PS5.asm:128-137` (`mad r1.xyz, r1, r1.w, c1.x`, `dp3 r0.z, r1, c4` with `c4 = (32,4,1,1/255)`, `mul oC1.w, r0.z, c4.w`).
Adopt: `n = N+1; hi = floor(n*128); lo = floor(frac(n*128)*float3(8,8,4)); oC1 = float4(hi/256, dot(lo,float3(32,4,1))/255)`.

### 12. Analytic volumetric fog / sun in-scattering
Why: nice atmosphere, but we already ship `HeightFog.hlsl`; adopt only the sun-scatter phase term.
Evidence: `paint1PS2.asm:684-748` (sky azimuth blend, sun phase, extinction `pow`, final `lrp`), constants `c211-c216` (`shaders.ixx:65-127, 567-597`).

### Not worth adopting
- Stipple/deferred G-buffer path (`PS5` MRT, `oC3` stipple) — no G-buffer in SA.
- Log-depth write (`PS2:751-757`) — D3D9 non-log depth in SA.
- `PS6/PS7` depth stubs and `PS9` local-shadow `texkill` — shadow-caster specifics of RAGE's cascade setup.
