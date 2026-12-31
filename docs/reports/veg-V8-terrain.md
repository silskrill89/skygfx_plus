# RAGE terrain layer blending + vegetation coupling - port notes (lane V8)

Read-only source survey: no source was modified. This report is the only
artifact written (the lane is read-only; the brief explicitly asked for this
file, so it is the single allowed write).

## Sources read

RAGE (GTA V source on disk):

- `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Terrain\`
  - `Terrain.fxh` (791 L) - legacy megatexture path: blend maps, 6 diffuse +
    6 normal layers, height-from-diffuse.
  - `terrain_cb_common.fxh` (3956 L) - combo/uber path: lookup weights, CPV
    override, binary-cube layer weights, height blending, blended detail
    normals, POM + self-shadow, macro tint, deferred output.
  - `terrain_cb_switches.fxh`, `terrain_cb_4lyr_2tex_blend.fx`,
    `terrain_cb_w_4lyr_2tex_blend.fx`, `terrain_uber_4lyr.fx` (entry variants).
- `...\game\shader_source\Vegetation\Grass\grass.fx` (1967 L), `grass_regs.h`,
  `grass_globals.fxh` - the terrain-coupled part of vegetation.
- `...\game\shader_source\Megashader\megashader_deferredRS.fxh`,
  `decal.fx`, `decal_dirt.fx`, `decal_glue.fx`,
  `Custom\decal_normal_blend_2lyr.fx` - decal layers.

Ours (compared against):

- `shaders/buildingPipePS.hlsl:221-255` (`main_terrainSplat`), stage contract
  `:181-206`, entry comment `:171-206`.
- `src/render/buildingPipe.cpp:1299-1333` (`buildingPipe_terrainSplatPS`),
  selector `:1335-1360`, declaration `:33`.
- `shaders/vs/buildingPBRVS.hlsl` (TEXCOORD1 world normal, TEXCOORD2 world pos).
- `docs/plans/backlog-100.md:160` (splat has no live consumer).

CE anchors are quoted from the CE7 survey
(`docs/reports/cryengine-vegetation-terrain.md`) against `E:\SDKs\CRYENGINE-5`;
they were not re-verified in this lane.

**Scope note on our design docs:** there is no `docs/plans/terrain-*` file in
this checkout. The "ours" side of this report is therefore
`main_terrainSplat` (`shaders/buildingPipePS.hlsl:221-255`) plus its binding
code. It is also currently dead: `terrainSplatPS` is declared
(`buildingPipe.cpp:33`) and read (`:1302`, `:1356`) but never assigned, so
`buildingPipe_terrainSplatPS` always returns NULL before touching state
(`backlog-100.md:160`).

**Scope note on decals/vegetation in the Terrain folder:** the GTA V Terrain
shader source contains no decal or vegetation code. Decals are separate
deferred GBuffer composites (`Megashader`) and vegetation is a separate shader
family (`Vegetation/Grass`). What follows separates those three honestly.

---

## 1. RAGE megatexture path (`Terrain.fxh`)

This is the older 4-6 layer terrain: two RGBA blend maps select among six
diffuse and six normal maps. It is the clearest statement of RAGE's weight-map
contract.

### 1.1 Weight maps

```hlsl
bw   = tex2D(TerrainBlendMap1, uv*BlendMapScale1 + BlendMapOffset1).zyxw;  // :711
ao   = bw.w;  w1 = bw.xyz;                                                 // :713-715
w2   = tex2D(TerrainBlendMap2, uv*BlendMapScale2 + BlendMapOffset2).zyx;   // :725
total = dot(1,w1) + dot(1,w2);                                             // :726
w1 /= total;  w2 /= total;              // "it all has to add to one or we get dark spots..." :727-728
```

Notes:

- The blend maps are `MEGA_CHANNEL_012` / `MEGA_CHANNEL_345` (`:570`, `:590`),
  i.e. three layer channels + one spare per map. The `.zyx` swizzle reverses
  the channel order and `.w` is an AO term (`:713`).
- The 6th layer is implicit: nothing forces `Σw = 1`, so the divide at `:727-728`
  is mandatory. In the 4-texture variant the 4th weight is
  `1 - dot(w1, 1)` (`:722`, `:625`), and in the 3-texture variant the weights
  are simply `normalize(w1)` (`:718`).
- Weight fetch and layer fetch are separate so normals and colours reuse the
  same weights: `MegaTexPCFColorOnly` returns them through out params
  (`:707-742`), `MegaTexPCFNormalOnly` re-fetches the same blend maps
  (`:748`, `:757`).

### 1.2 Layer composition

```hlsl
final = Σ_i col_i * w_i          // FetchSixWithFourWeights :675-676; four :625; three :612
final *= final;                 // "do the 2.0 Gamma thing..." :734
```

### 1.3 Height from diffuse (the height proxy when there is no height map)

```hlsl
#if COMPUTE_HEIGHT_FROM_DIFFUSE   // :33
final.w = .2 + dot(final.rgb, 1.1*float3(0.30,0.59,0.11));  // :737-739
#endif
```

This is the cheap fallback this report recommends reusing for our splat: when a
packed height map is not available, luminance of the blended albedo is the
height signal.

### 1.4 Detail normals

```hlsl
final = Σ_i normal_i * w_i;                       // :762-763
final.xy = -(final.xy*2-1);  final.z = 1;          // partial-derivative mode :766-775
final.xyz = normalize(final.xyz);                  // :775
```

The normal maps are DXT5 normal maps whose **alpha is reused as layer
height** in the combo path (section 2.3). Per-layer bump self-shadow strength
is a material constant (`MegaTexBump123/456`, `:241-261`;
`MinBumpSelfShadow`, `:265-272`).

---

## 2. RAGE combo path (`terrain_cb_common.fxh`)

Up to 8 layers, driven by a lookup texture and/or CPV, with height blending,
blended detail normals, POM and macro tint. `LAYER_COUNT` defaults to 4
(`:76-78`); layer UV sets are mapped per layer at `:120-152`.

### 2.1 Weight maps: lookup texture + CPV override

```hlsl
texel = tex2D(lookupSampler, uv).xyzw;                                 // :2259
w     = float4(texel.xyz, saturate(1 - (texel.x+texel.y+texel.z)));     // :2260  implicit 4th layer
cpvW  = float4(cpv.rgb,   saturate(1 - (cpv.r+cpv.g+cpv.b)));          // :2266
w     = lerp(w, cpvW, cpv.a);        // CPV alpha = hand-painted override :2267
```

`GetBlendWeightsFromTexture` is `:2257-2261`, `GetBlendWeights` `:2263-2268`.
This is the same "texture weights, fourth implicit, normalized-ish" contract as
the megatexture path, plus the CPV override that artists use to paint roads or
sidewalk layers on top of the terrain material.

### 2.2 Binary-cube layer weights (the 8-layer crossfade)

The 3-channel weight vector is expanded to 8 layer weights by selecting, per
channel, either the weight or its complement:

```hlsl
sel(c, m) = m*c + (1-m)*(1-c);                       // per channel :1705-1707
GetAlpha  = sel(r,mr)*sel(g,mg)*sel(b,mb);           // :1712 (MAX: saturate each :1710)
alpha0716.x = GetAlpha(0,0,0);  alpha0716.z = GetAlpha(0,0,1);   // layer 0,1 :1744-1748
alpha2534.x = GetAlpha(0,1,0);  ... alpha0716.y = GetAlpha(1,1,1); // layer 2..7 :1750-1754
```

Because `Π_k (m_k + (1-m_k)) = 1`, the 8 weights sum to exactly 1 - the cube is
a trilinear crossfade, not 8 independent weights. `BlendTerrainColor`
(`:1735-1781`) applies them to 8 diffuse layers; `BlendTerrainNormal`
(`:1871-1915`) applies the same weights to 8 normal maps.

### 2.3 Height blending (the anti-mush rule)

```hlsl
h_i = normalTex_i.a;                                  // normal alpha = layer height
b_i = w_i * pow(w_i * h_i, 10);                        // :2281-2285 (k = 10, "BlendStrength")
if (dot(b,b) > 0)  w = normalize(b);                   // :2286-2289
```

RAGE reads four layer normal maps up front (`:2281-2284`), weights the blend by
height with a sharp exponent, and renormalizes so the sum stays 1. Net effect:
the layer with the tallest texel wins the transition, so a rock edge cuts into
sand instead of dissolving into 50/50 mud. This is the single most portable
idea in the file - it needs one alpha channel per layer and no extra samplers.

### 2.4 Blended detail normals

```hlsl
Snorm  = normalTex1.xyz*w.x + normalTex2.xyz*w.y
       + normalTex3.xyz*w.z + normalTex4.xyz*w.w;      // :2305-2308
normal = CalculateWorldNormal(Snorm.xy, bumpiness,
             worldTangent, worldBinormal, worldNormal); // :2310
```

The tangent basis comes from the VS; `bumpiness` is a material slider. Tint
normal is blended in at `:2313-2315`.

### 2.5 POM height blend + self-shadow

Weighted height and weighted scale/bias are the same layer weights, applied to
a per-layer height map (red = height, green = specular - `:757+`, `:1918`):

```hlsl
H(uv)   = Σ_i heightMap_i(uv).r * w_i;                          // :2012-2036
scaleBias = Σ_i float2(heightScale_i, heightBias_i) * w_i;      // :2071-2093
maxScale  = scaleBias.x * globalHeightScale * edgeWeight;       // :2137-2138
maxOff    = (-tanEye.xy / max(zLimit, tanEye.z)) * maxScale;    // :2148-2150
biasOff   = ( tanEye.xy / max(zLimit, tanEye.z)) * scaleBias.y * globalScale; // :2151
// ray-march: while H(uv+off) < currentHeight: currentHeight -= 1/steps; off += maxOff/steps  // :2163-2178
t = (curH*prevDelta - prevH*curDelta) / (prevDelta - curDelta); // refine :2181-2190
result.xy = biasOff + maxOff*(1 - t);                           // :2193
```

Self-shadow traces the same blended height toward the light:
`v = (H(uv+inXY*off) - heightRef - off)*(i+1)` over 7 samples,
`shadow = saturate(max v)*amount` (`:2102-2119`). `edgeWeight` fades POM out at
chunk borders and with distance (`:3523-3551`).

### 2.6 Macro tint (decal-like overlay) and wetness

```hlsl
tinted = lerp(diffuse, luminance(diffuse)*tintColor*TintIntensity, TintBlendAmount); // :2297
d      = clamp((viewDist - TerrainTintNear) / TerrainTintFar, 0, 1);                 // :2298
color  = lerp(tinted, tintColor, d);                                                 // :2299
```

The tint texture (diffuse + optional normal, `:2312-2315`) is a low-frequency
overlay that kills tiling repetition at range. Per-layer tint is
`BlendLayerColorTint` (`:1784-1803`), used at `:1824-1845`. Per-layer wetness is
`BlendWetnessMultiplier` (`:2212-2253`).

### 2.7 Deferred output

`PS_TexturedDeferred` (`:3494-3674`) ends with:

```hlsl
surfLightingProperties.diffuseColor = texel.color.rgb;      // :3590
surfLightingProperties.slope = CalcSlope(normalize(N).z);   // :3663-3666
OUT = PackGBuffer(texel.normal, surfLightingProperties);    // :3671
```

So the terrain shader's product for every downstream system (including
vegetation placement, which is engine-side) is: albedo, world normal, specular,
self-shadow and **slope** in the GBuffer.

---

## 3. Decal layers

Decals are not part of the terrain shader - they are separate deferred draws
that composite into the same GBuffer. The blend state is the whole contract
(`Megashader/megashader_deferredRS.fxh`):

```hlsl
AlphaBlendEnable = true;                                       // :10
BlendOp = ADD; SrcBlend = SRCALPHA; DestBlend = INVSRCALPHA;    // :24-26
#ifdef DECAL_WRITE_SLOPE
  BlendOpAlpha = ADD; SrcBlendAlpha = ZERO; DestBlendAlpha = INVSRCALPHA;
  SeparateAlphaBlendEnable = true;                             // :28-33
  #define NORMAL_COLOR_WRITE RED+GREEN+BLUE+ALPHA             // :37
#endif
SET_COLOR_WRITE_ENABLE( ... )   // per decal type :42-64
```

- The alpha channel of the normal target carries slope; `ZERO/INVSRCALPHA`
  means a decal can only *remove* slope coverage, matching
  `surfLightingProperties.slope` written by the terrain PS (`:3665`).
- Write masks decide what a decal touches: normal-only decals write only the
  normal target (`:48-51`), dirt writes colour + normal (`:44-45`), glue writes
  colour + normal + a second colour target + two alpha channels (`:56-57`).
- `decal.fx:8-10` sets `DECAL_SHADER`, `DECAL_DEFAULT_SPEC_ZERO`,
  `DECAL_WRITE_SLOPE`; `decal_dirt.fx:8` adds `DECAL_DIRT`;
  `Custom/decal_normal_blend_2lyr.fx` is a 2 diffuse + 2 normal layer blend
  (`:10` header, `:16-20` defines, `NORMAL_MAP 1`).
- The blend is plain source-over in the deferred buffer, so decals stack in
  submission order - the same ordering hazard as RW's shared render state.

If a vegetation system reads the GBuffer slope, a decal that writes slope
changes what can grow there. Whether SA's plant manager reads it is engine
side and not visible in this shader source.

---

## 4. Vegetation coupling (grass on terrain)

The terrain shader never samples vegetation; the coupling runs the other way -
grass receives terrain data as constants / instance data and matches itself to
the ground.

```hlsl
float4 groundColor : groundColor0 REGISTER2(vs, GRASS_CREG_GROUNDCOLOR); // c69, grass.fx:87
#define groundColorD groundColor_local   // per-instance :93  /  groundColor :97
float4 _terrainNormal : terrainNormal0 REGISTER2(vs, GRASS_CREG_TERRAINNORMAL); // c102, :248
#define terrainNormal (_terrainNormal.xyz)                                       // :249
```

Grass normal blend (`ComputeGrassNormal`, `:571-580`, applied `:793` / `:890`):

```hlsl
float3 invViewVec = normalize(float3(gViewInverse[3].xy - worldPos.xy, 0));
float3 n = normalize(worldNormal + gViewDirNormalScaler * invViewVec);
n = normalize(lerp(n, n + gLightDirNormalScaler * toLightDir, isTop));
// then: grassNormal = ComputeGrassNormal(terrainNormal, ...)  :793
```

Ground colour match (`:788-790`, `:1324`, `:1361`):

```hlsl
groundBlend        = IN_Color1.r;                                  // painted blend amount :788
OUT.groundColor0   = float4(groundColorD.rgb, groundBlend);         // :790
color.rgb          = lerp(color.rgb, color.rgb*IN.groundColor0.rgb, IN.groundColor0.w); // PS :1324
lighting.diffuse   = lerp(diffuse, diffuse*groundColor, groundBlend);                  // :1361
```

So the plant's base fades toward the terrain colour (per-instance ground
colour, or the global `c69`) and its normal is blended toward the terrain
normal (`c102`). Both are cheap and both are exactly what our grass path lacks
(see `docs/reports/rage-vegetation-terrain.md:257-259` for the wind side).

---

## 5. Comparison to our `main_terrainSplat`

Ours (`shaders/buildingPipePS.hlsl:221-255`, bound by
`buildingPipe.cpp:1299-1333`):

```hlsl
base   = tex2D(s0, uv) * vcolor * colorScale;                       // :225
macro  = tex2D(s1, uv*8);  micro = tex2D(s1, uv*32);                // :229-230
mask   = saturate(tex2D(s2, uv).a * luma(vcolor) * maskGain);       // :233-235
slope  = saturate((N.z - slopeBias) / max(slopeRange, 1e-7));       // :239-242
elev   = saturate(worldZ * heightScale + heightBias);               // :248-249
detailMix = saturate(mask * lerp(1, slope, elev));                  // :251
detail    = lerp(macro, micro, elev);                               // :252
base.rgb *= lerp(1, detail*detailGain, detailMix);                  // :253
```

| Aspect | Ours | RAGE | Gap |
|---|---|---|---|
| Layer count | 1 base + 1 detail texture reused at 2 frequencies | 4-8 independent layers | 2 vs 8 |
| Weights | heuristic `s2.a * vtx luma * maskGain`, slope and elevation gates | blend map xyz + implicit 4th, CPV alpha override, renormalized | no painted weights |
| Weight normalization | none (mask is a 0-1 gate) | explicit divide by total (`Terrain.fxh:726-728`) | no energy-preserving blend |
| Height blend | none | `b_i = w_i*(w_i*h_i)^10`, normalize (`terrain_cb_common.fxh:2285-2289`) | none |
| Height source | none (elevation band only) | normal-map alpha, or diffuse luma fallback (`Terrain.fxh:737-739`) | none |
| Detail normals | none - VS world normal only used for slope (`:239-242`) | weighted sum of 4-8 normal maps + world TBN (`:2305-2310`) | none |
| POM / self-shadow | none | full march + shadow trace (`:2102-2207`) | none |
| Macro variation | none | tint overlay with distance blend (`:2294-2299`) | none |
| Vertex colour role | mask multiplier (`:234`) | CPV override weights (`:2266-2267`) | different role |
| Vegetation coupling | none | grass reads terrain normal + ground colour (section 4) | none |
| Wiring | `terrainSplatPS` never assigned - dead (`buildingPipe.cpp:33, 1302, 1356`; `backlog-100.md:160`) | shipped | inert feature |

The most important structural difference: RAGE's weights are a **distribution
over layers** (they sum to 1 and are normalized after every modulation), while
ours is a **single scalar mask** between two variants of one detail texture.
Height blending only makes sense once there is a distribution.

---

## 6. Candidate matrix (5 rows)

`RAGE` and `CE` columns cite file:line; CE anchors are from the CE7 survey.
Effort: S < 1 day, M 1-3 days, L > 3 days in our pipeline.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V8-1 | Height-based layer blend | `b_i = w_i*pow(w_i*h_i,10); normalize(b)` - `terrain_cb_common.fxh:2280-2289`; height = normal alpha, diffuse-luma fallback `Terrain.fxh:737-739` | height map shifts midpoint, `pow(blendFac, blendFalloff)` - `shadeLib.cfi:729-733` | none - scalar mask only (`buildingPipePS.hlsl:251`) | PORT (first) | S-M |
| V8-2 | Weight-map + CPV override | lookup xyz + implicit 4th, `lerp(map, cpv, cpv.a)` - `terrain_cb_common.fxh:2257-2268`; megatexture normalize `Terrain.fxh:726-728` | vcol G layer id + slope projection + distance - `CommonZPass.cfi:197-210` | `s2.a * vtx luma * maskGain` heuristic (`buildingPipePS.hlsl:233-235`) | PORT (partial - keep s2.a as one channel) | M |
| V8-3 | Blended detail normals | `Σ normal_i*w_i` then world TBN - `terrain_cb_common.fxh:2303-2315`; `MegaTexPCFNormalOnly` `Terrain.fxh:745-787` | per-layer `NORMAL_MAP` + TBN from layer info - `Terrain.ext:22-31`, `CommonZPass.cfi:184-214` | none - world normal used only for slope (`buildingPipePS.hlsl:239-242`) | PORT (derivative-based, no new samplers) | S-M |
| V8-4 | Parallax height + self-shadow | POM march + refine - `terrain_cb_common.fxh:2122-2207`; shadow trace `:2102-2119` | OBM/POM material properties - `Terrain.ext:46-69` | none | DEFER / SKIP (fill-rate) | L |
| V8-5 | Vegetation-ground coupling | grass consumes terrain normal `c102` and ground colour `c69` - `grass.fx:247-249, 571-580, 788-790, 1324, 1361` | vegetation samples terrain base/normal in the veg PS - `Vegetation.cfx:489-498, 722-725` | none | PORT (ground-colour tint first) | S |

---

## 7. SM3.0 notes

- Everything in V8-1..V8-3 is plain ps_3_0: 2-4 extra `tex2D`, a few `pow`,
  `normalize`, `ddx/ddy`. `pow` is expensive on old HW - use `x*x` (k=2) or
  three multiplies (k=8) instead of `pow(x,10)`.
- Height blending for us does not need extra samplers if the height comes from
  the detail texel's alpha or luma; it needs a second detail layer to be
  meaningful, which costs one sampler (s2 is already the mask; s3 is IBL in
  PBR and free on the terrain path).
- Blended detail normals from `ddx/ddy` of a single detail texel are legal in
  ps_3_0 and need zero new textures:
  `n_ts = normalize(float3(-ddx(luma), -ddy(luma), 1))`, then rotate by the VS
  world normal. This is the cheapest RAGE-like win.
- POM with a dynamic loop and `tex2Dlod` is legal but the 7-sample self-shadow
  trace inside a stepped march is a fill-rate trap on 2004-era targets - keep it
  behind a config flag or skip.

## 8. Summary

RAGE's terrain blending is a normalized N-layer weight distribution with an
artist-painted override, sharpened by a height term and accompanied by blended
detail normals. Our `main_terrainSplat` is a single-mask two-variant detail
overlay with no distribution to blend, and it is not even wired. The order that
maximizes parity per effort: (1) height blend, (2) second detail layer with
normalized weights, (3) detail normal from derivatives, (4) grass ground-colour
coupling, (5) POM only if a config flag and profiling justify it.

Fix type: veg-V8-terrain | Date: 2026-12-20 | Files: docs/reports/veg-V8-terrain.md
