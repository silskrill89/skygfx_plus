# GTA V / RAGE water, reconstructed from source

Read-only source study of the shipped RAGE water shader set, compared with our
`WaterProfile` water styles (Xbox / IV / V) and the dedicated `main_gta5` port.

## Sources

Primary tree: `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Water\`

| File | Role | Read |
|------|------|------|
| `water_common.fxh` | The water pixel-spine: samplers, constant buffer, bump stacks, `WaterFogCommon`, `UnderwaterCommon`, `WaterCommon` | full (1024 lines) |
| `water.fx` | Ocean surface entry (defines `IS_OCEAN`) + LOD / FLOD / underwater entries | full (797 lines) |
| `waterTex.fx` | Fog pre-pass / depth generation, caustics composite, **the Fresnel + foam LUT generator**, foam & wet map passes | key sections (depth, composite, `PS_WaterBlend`, foam passes) |
| `water_river.fx` | River surface (flow map) | full (321 lines) |
| `water_riverocean.fx` | River/ocean blend surface | full (283 lines) |
| `water_shallow.fx` | Shallow water (flow map) | full (317 lines) |
| `water_rivershallow.fx` | River + shallow blend | full |
| `water_riverlod.fx` | River LOD variant | full |
| `water_foam.fx` | Foam ribbon overlay (animated + static foam) | full (266 lines) |
| `water_riverfoam.fx` | River foam decal | full |
| `water_terrainfoam.fx` | Terrain foam decal (deferred) | full (247 lines) |
| `water_fountain.fx` | Fountain / pool surface | full (262 lines) |
| `water_poolenv.fx` | Pool env surface | full (243 lines) |
| `water_river_common.fxh` | Flow/Fog samplers, `COMPUTE_FLOW_IN_VS`, `FoamBumpiness` | full |
| `water_river_wave.fxh` | Deep-water wave + derivative, tangent basis | full |

Second copy: `C:\Users\aaaaaaaaa\Downloads\P1\gta5\src\dev_ng\game\shader_source\Water\`
has the same 15 files + `water_common.fxh`; every file is byte-identical
(md5 checked), so all line numbers below apply to both.

Our side: `shaders/ps/Water_Parallax.hlsl` (entries `main_xbox`, `main_iv`,
`main_v`, `main_gta5`), `src/render/waterPipe.h` (`WaterProfile`),
`src/render/waterPipe.cpp` (style presets + c19-c22 upload).

## How the RAGE water pixel path is put together

1. **Fog pre-pass** (`imposter_draw` in every water fx) writes, per water pixel:
   water fog colour, screen-space depth/thickness, world position and shadow
   (`WaterFogCommon`, `water_common.fxh:671-701`).
2. **Water surface** (`WaterCommon`, `:819-1022`) samples the scene colour
   behind the water (refraction), the planar reflection / paraboloid cube,
   a 1D blend LUT (fresnel + foam), and composites.
3. **Aux passes** (`waterTex.fx`): the depth buffer used for refraction, the
   1D blend texture (`PS_WaterBlend`), caustics in the fog composite
   (`PS_FogCompositeHelper`), and the dynamic foam / wet maps.
4. **Foam decals** (`water_foam.fx`, `water_riverfoam.fx`, `water_terrainfoam.fx`)
   are separate alpha-blended draws on top.

Everything is per-title data driven: most knobs live in `gOceanParams0/1/2`
(`water_common.fxh:189-194`) and in the `water_common_locals` buffer
(`:233-280`).

## Term table

Legend for verdict: **MATCH** = same formula, **EQUIVALENT** = same intent,
different algebra, **ADAPTED** = ported with a documented compromise,
**DIVERGENT** = materially different, **MISSING** = we have nothing, **DEAD** =
present in RAGE source but not used by the shipped build, **N/A** = no
equivalent concept in our pipe.

### Normals and bump

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Water normal composite | `N = float3(Normal.xy + flatNormal.xy*flatNormal.z*BumpIntensity, Normal.z)` | `water_common.fxh:852` | `WaterV`: `N = normalize(float3(dN, 1.0))` (`Water_Parallax.hlsl:1476`); `WaterGTA5:1671` | EQUIVALENT - RAGE keeps the vertex normal's z, we assume flat up |
| Parallax | `N -= GetParallaxIntensity(BlendFactor)*V*vertexFresnel`, `vertexFresnel = pow(1+V.z, 4)` | `:847`, `:855`; `GetParallaxIntensity` returns 0 | none (the name `Water_Parallax` is historical) | DEAD in RAGE - shipped build returns 0 (`:363-367`), nothing to port |
| Ocean bump stack | `tex = WorldPos*OceanRippleScale`; `cellVal = 2*abs(.5-frac(tex))`; `cellMask = pow(max(cellVal.x,cellVal.y),32)`; high detail `bumpHigh = (WB2(tex).BumpChannel2, WB(tex*3.7).rg)`, `bump = 2*bumpHigh-1`, `bump = xy+zw`; low detail `bump = lerp(bumpLow.xy, bumpLow.zw, cellMask)` with a noise-offset second tap; `lowBump = -(StaticBump(WorldPos.yx/448 + t/10).ga*2-1) - (StaticBump(WorldPos.xy/512 - t/10).ag*2-1)`; `bump += lowBump*OceanBumpIntensity`; `return (bump, OceanRippleBumpiness)` | `:586-622` | `WaterV:1447-1476`, `WaterGTA5:1634-1671` (crossed layers at `:1657-1660`, cell mask `:1645-1646`, damping `:1666`) | ADAPTED - static bump texture, cell mask damps instead of lerping two taps, `OceanRippleBumpiness` (the z of the returned normal) is not applied |
| River bump | `texCoord = (TexCoord - FlowVector*gFlowParams.xy)*RippleScale`; `texCoord.zw += .5`; high detail: two taps at `*2.3` on WB and WB2, `lerp` by `saturate(length(FlowVector))`; `bump = 2*bump-2`; `bump *= gFlowParams.zw`; `return (bump.xy+bump.zw, RippleBumpiness)` | `:525-584` | `WaterLayerUVs` (`:999-1003`) + `WaterSampleNormals` (`:926-947`) | DIVERGENT - no flow-map warping, no second bump texture, no per-tap opacity from the flow gating |
| Shallow bump | 4 taps (`TexCoord.xyxy + RippleSpeed*|flow|*(1,0,1,0)*gFlowParams.xxyy`), two scales, `bump = 2*bump-2`, `bump *= gFlowParams.zzww` | `:492-510` | same layer helpers | DIVERGENT (same reasons) |
| Fountain bump | `(2*SampleBump(WorldPos*RippleScale)-1, RippleBumpiness)` | `:487-490` | none | N/A |

### Flow maps

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Flow vector | `flowVector = FlowSampler(uv).xy*2-1`, sampled in VS when `COMPUTE_FLOW_IN_VS` | `water_river.fx:122,151,187`; `water_shallow.fx:149,179`; `water_river_common.fxh:1-5,22-38` | constant per-layer scroll `flow1U/V`, `flow2U/V` (`waterPipe.h:122-127`) | DIVERGENT - RAGE warps the bump UV by a painted flow map; we scroll linearly |
| Flow UV warp | `TexCoord - FlowVector*gFlowParams.xy` | `water_common.fxh:556` | `base*layerScale + flow*time` (`WaterLayerUVs`) | DIVERGENT |

### Reflection and Fresnel

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Reflection normal | `reflectionNormal = lerp(N, (0,0,1), 5/6)` | `:965` | `WaterReflection` normal damp (`:655`) | MATCH in value (`reflNormalDamp = 5/6`, `waterPipe.h:175`) but NOT WIRED: `WATER_REFL_DAMP_V` is a hardcoded `#define` (`:628`), the profile field is not in the c19-c22 pack |
| Fresnel argument | `fresnel = lerp(dot(-V,N), 1, .3)` | `:967` | `WaterV:1494` `lerp(NdotV, 1.0, 0.3)` | MATCH |
| Reflection direction | `R = reflect(V, reflN)`; `R.z = lerp(-V.z + abs(-V.z - R.z), R.z, ReflectionBlend)` | `:970-971` | `SkyReflection` (`:498-516`), `saturate(R.z)` sky mix | PARTIAL - the horizon blend is implicit, `ReflectionBlend` has no equivalent |
| Reflection sources | planar via `gReflectionWorldViewProj` (`:975-980`) and paraboloid cube (`:983`), `lerp` by `ReflectionBlend` (`:991`) | `:974-991` | procedural sky tint (`SkyReflection:498`) | DIVERGENT - we have no planar reflection or cube map |
| Reflection factor | `reflectionFactor = h1tex1D(BlendSampler, fresnel)` | `:993` | `WaterReflection:643-648`: `max(styleAmt, WaterSchlick(t5)*cap)` | DIVERGENT - RAGE uses a baked LUT of the true dielectric Fresnel, we use a style curve floored by Schlick |
| Fresnel LUT contents | `R = ((n1*c - n2*sqrt(1-(n1/n2*sin(acos c))^2)) / (n1*c + n2*sqrt(...)))^2`, `n1=1, n2=1.33` | `waterTex.fx:799-804`, written by `PS_WaterBlend:806-820` | `WaterSchlick` (`:309-312`): `0.02 + 0.98*x^5` | DIVERGENT - physical IOR 1.33 curve vs Schlick approximation |
| Reflection intensity | `ReflectionIntensity = gOceanParams1.x` defined | `:215` | none | DEAD in RAGE - never referenced in `WaterCommon` |

### Refraction

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Refract ray | `refrDir = refract(V, N, RefractionIndex)`; `blend = saturate(refrDir.z)` | `:737-740`; `RefractionIndex = gFlowParams2.y` (`:211`) | `WaterRefractUV:1107-1116` - screen-space `N.xy * scale` | SIMPLIFIED - no IOR, no ray/plane projection |
| Refraction position | project `WorldPos + (N.xy + V)*min(depth*blend, 5)` by `gRefractionWorldViewProj`; `pos = lerp(ScreenPos, proj, blend)`; `pos2 = 0.9*pos1 + 0.1*ScreenPos` | `:741-746` | `raw = screenUV + N.xy*clip.w*rGate*(1-0.7*dist)` (`:1111-1113`) | SIMPLIFIED |
| Refraction validity | `if refractionDepth > ScreenDepth keep pos else ScreenPos` | `:748-754` | `WaterRefractValid:678-691` (off-screen fade + depth test) | EQUIVALENT - ours is a smooth version |
| Refraction colour | `tap1*(1,.5,0) + tap2*(0,.5,1)` (chromatic dispersion) | `:757-758` | single `tex2D(sceneTex, ...)` (`:1125`) | MISSING - one tap, no dispersion |
| Fog-prepass offset | `WorldPos + (-N.xy,0 + V)*refractionColor.a`, `a = LightingSampler(ScreenPos).g` | `:878,888` | none | N/A - needs the lighting buffer we do not have |
| `cannotRefract` | `paramsSample.y` of the lighting buffer | `:897,900` | `WaterRefractValid` depth test | EQUIVALENT |

### Water colour, absorption, ambient

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Fog light | `fogLight = WaterAmbientColor - SunDirection.z*WaterDirectionalColor*shadow` | `:927` | `WaterBodyLight` (`:239`) + timecycle ambient/dir (c12/c13) | PARTIAL - the `-SunDirection.z*dir*shadow` term is not in ours |
| Body colour | `waterColor = WaterColor.rgb^2 * fogLight * FogLightIntensity` | `:930` | `WaterBodyColour:974-988` (shallow->deep lerp) | DIVERGENT - no square, no fog-light product |
| Opacity input | `WaterColor.a = pow(IN.PSOpacity, 2)` | `water.fx:525`, `water_river.fx:208` | `deepColor.w` = timecycle `waterA` | EQUIVALENT role |
| Sun pierce | `pierce = pow(saturate(dot(refract(V, lerp(N,Normal,.5), 1/1.5), -SunDirection)),2)*saturate(depth/10)`; `pierce *= FogPierceIntensity*pierce`; ocean: `waterColor += nWaterColor*WaterDirectionalColor*pierce` | `:932-937`; fog-pass variant uses IOR `1/1.65` (`water.fx:450`) | `SunPierce:543-566 * qualityParams.z * dayF` (`:1047-1054`) | PARTIAL - `pierceScale` maps to `FogPierceIntensity`, ours adds a day gate and has no `nWaterColor` colouring |
| Depth absorption | `depthBlend = saturate(exp(float2(-20,-60*abs(V.z)) * WaterColor.a * depth * e))` | `:939` | `WaterV:1559-1560`: `exp(float2(-20,-60*abs(V.z)) * deepColor.w * thickness * 0.25)` | DIVERGENT - exponent `0.25` hardcoded vs RAGE `e * WaterColor.a`; `0.25` is not read from `WaterProfile::refractExponent` |
| Lit refraction | `litRefr = lerp(2*nWaterColor*refr, refr, depthBlend.y)` | `:940` | `:1561` | MATCH |
| Body mix | `waterColor = lerp(waterColor, litRefr, depthBlend.x)` | `:941` | `:1562` | MATCH |
| Fog-prepass override | `if(UseFogPrepass) waterColor = refractionColor.rgb` | `:944-945` | none (we have no pre-pass) | N/A |
| Fog composite | `waterColor = fogColor^2 * (ambient + shadow*FogLightIntensity*sun)`; `+ FogPierceIntensity*sample2.b*shadow*nFogColor*sunColor`; `lerp(waterColor, refr, depthBlend.x)` | `waterTex.fx:703-722` | `WaterBodyColour` + `WaterHighlights` | PARTIAL |
| Ambient / directional | `gWaterAmbientColor`, `gWaterDirectionalColor` | `:186-187` | timecycle c12/c13 (`waterPipe.cpp:1923-1927`) | EQUIVALENT role |

### Foam

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Foam band argument | `foam = FoamMask*(length(flatNormal.xy)*0.27 + 0.44)` | `:953` | `WaterFoamBand:1024-1032` - window on the shore fade | DIVERGENT - RAGE's band is slope-driven, ours is shore-depth-driven |
| Foam LUT | `foam = h2tex1D(BlendSampler, foam + FoamIntensity).g * refractionColor.a`; LUT `.g = smoothstep(0.5, 0.7, interp)` | `:954`; `waterTex.fx:811-819` | `smoothstep(0.02, ...) * (1 - smoothstep(thresh*0.5, thresh, shoreFade))` (`:1027-1028`) | DIVERGENT - different driver and window; RAGE gates foam by water opacity |
| Foam lighting | `waterColor += (WaterDirectionalColor*saturate(dot(N,-SunDirection)*.7+.3)*shadow + WaterAmbientColor)*foam` | `:955-956` | `WaterHighlights:528-541` | PARTIAL |
| Foam mask source | `StaticFoam(worldXY*DynamicFoamScale).g * lerp(0,1,1-0.65)`; wet map `.r * lerp(0,1,0.65) * saturate((2*grid - depth)/(2*grid))` | `water.fx:502-505`; `:24-25` `FOAMWEIGHT 0.65`, `FOAMSCALE 1.0` | body-contract `B.foam` + `WaterFoamWave` (`:594-605`) | PARTIAL - `foamGain = 0.65` matches `FOAMWEIGHT` by name only |
| Standalone foam overlay | `animated = lerp(len(2*WB(WorldPos*RippleScale).ba-1), 1, animOp*half)`; `static = Foam(WorldPos*FoamScale).r + 1`; `opacity = pow(FoamOpacity.r, 2)*heightOp*depth`; `alpha = saturate(anim*static*opacity)` | `water_foam.fx:175-183` | none | MISSING |
| River foam decal | `foamAlpha = pow(CPV.g*foam.a, 2)`; `foamColor = ambient + dir*shadow` | `water_riverfoam.fx:132-139` | none | MISSING |

### Specular

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Specular | `H = normalize(L+V)`; `spec = SpecularIntensity * pow(saturate(dot(-H,N)), SpecularFalloff) * shadow`; `return lightCol*spec` | `:469-475` | `WaterSunSpec:990-996` | EQUIVALENT + extra wide lobe: `pow(NdotH, specPow) + 0.3*pow(NdotH, specPow/16)` |
| Specular defaults | `SpecularIntensity = 1.0`, `SpecularFalloff = 1118` | `:18-19` | V profile: `specPowerMul 1118`, `specIntMul 0.3`, `specDistFade 0.6` (`waterPipe.h:178-180`); GTA5 row: `1.0`, `0.0` (`waterPipe.cpp:1588-1590`) | DIVERGENT on intensity and distance fade vs RAGE |

### Waves, ocean parameters, vertex work

| Term | RAGE formula | Source | Our equivalent | Verdict |
|------|--------------|--------|----------------|---------|
| Deep-water wave | `waveLength = 9.81*period^2/(2*PI)`; `k = 2*PI/waveLength`; `omega = 2*PI/period`; `phase = k*dot(p,dir) - omega*t`; `p.z -= r*cos(phase)`; `deriv = k*r*sin(phase)`; tangent basis from `(dx,dy)` | `water_river_wave.fxh:110-136` | analytic Gerstner normal in `Water_VS` -> `waveNormal` (TEXCOORD6), blended by `WaterBlendWaveNormal:947-955` | EQUIVALENT family - deep-water dispersion vs Gerstner sum |
| Noise-modulated period | `mixto = 1-mag + 2*mag*noise(...)`; `period = DWavePeriod1*mixto*3 + amp*0.002`; distance falloff | `water_river_wave.fxh:170-178` | none | MISSING (minor) |
| Ocean param pack | `OceanParams0 = (RippleBumpiness, RippleScale, SpecIntensity, SpecFalloff)`, `OceanParams1 = (ReflectionIntensity, FogPierceIntensity, ParallaxIntensity, OceanBumpIntensity)`, `OceanParams2.x` vertex perturbation | `:189-194`, `:213-221` | `WaterProfile` (`waterPipe.h:113-228`) | PARTIAL - most map, `ParallaxIntensity`/`ReflectionIntensity` are dead in RAGE |
| Ocean defaults | `RippleBumpiness .356`, `RippleScale .04`, `SpecInt 1.0`, `SpecFalloff 1118`, `ReflInt .202`, `FogPierce 2`, `Parallax .3` | `:15-22` | V profile values | see divergences |
| Vertex depth offset | `depth = log(.01)/(-20)/opacity^2/e`; `offset = view*depth/depthFactor`; position pushed toward depth target | `water.fx:333-352`, `water_river.fx:70-95` | none - we draw forward with a scene depth copy | N/A |
| Fog-pass vertex scatter | `offset = (V + float3(sincos(noise*PI)*0.1, 0))*sampleN*5` | `:681-690` | none | MISSING (fog-prepass only) |

## Top 10 divergences to close

Ordered by visual payoff per line changed. "Minimal change" means the smallest
edit to a `WaterProfile` field, a shader helper, or one constant upload.

### 1. Fresnel is a dielectric curve (IOR 1.33), not Schlick / flatten

RAGE feeds `lerp(dot(-V,N),1,.3)` into a LUT whose contents are the exact
Fresnel reflectance for air->water, `n2 = 1.33` (`waterTex.fx:799-804`). We
approximate with `lerp(NdotV,1,.3)` (V) or `0.2+0.6*NdotV^5` (IV), floored by
Schlick `0.02+0.98*x^5` (`WaterReflection:643-648`).

Minimal change: add helper `WaterFresnelDielectric(cosA, n2)` (the
`GetReflectionCoefficient` formula, guarded for `cosA<=0`), add
`WATER_FRESNEL_DIELECTRIC` to `WaterFresnelModel`, and in `WaterV` replace
`saturate(lerp(NdotV,1.0,0.3) * waterParams.w)` (`:1494`) with
`saturate(WaterFresnelDielectric(lerp(NdotV,1.0,0.3), 1.33) * waterParams.w)`.
Profile: `fresnelModel = WATER_FRESNEL_DIELECTRIC`, `fresnelBias = 1.33`
(reinterpreted as IOR for this model), `fresnelFlatten = 0.3`.

### 2. `reflNormalDamp` is in the profile but never reaches the shader

`waterPipe.h:175` already carries `5.0/6.0`, but `Water_Parallax.hlsl:628`
hardcodes `#define WATER_REFL_DAMP_V (5.0/6.0)` because the field is not in the
c19-c22 pack (comment at `:624-628`).

Minimal change: pack `profile.reflNormalDamp` into the reserved slot `c18.y`
(`:115` "reserved") and pass it as `reflDamp` to `WaterReflection` in all four
entries. No profile value changes.

### 3. V specular intensity and distance fade disagree with RAGE

RAGE: intensity 1.0, falloff 1118, no distance term (`:18-19`, `:469-475`).
Our V profile: `specIntMul 0.3`, `specDistFade 0.6` (`waterPipe.h:179-180`), while
our own GTA5 row already uses `1.0` / `0.0` (`waterPipe.cpp:1588-1590`).

Minimal change: `waterProfileForStyle(2)`: `specIntMul = 1.0f`,
`specDistFade = 0.0f`. If the needle power makes that invisible, lower the wide
lobe weight in `WaterSunSpec:994` instead of changing the profile.

### 4. The depth-absorption exponent is a literal, not the profile field

`WaterV:1559-1560` hardcodes `* 0.25`, while `refractExponent` exists in the
profile (V = 0.25, GTA5 = e at `waterPipe.cpp:1596`). RAGE uses
`WaterColor.a * depth * e` (`:939`).

Minimal change: replace the literal with `max(profileParams2.w? ...)` - i.e.
read `WaterProfile::refractExponent` through the pack - and set V's
`refractExponent = 2.71828183f` (same as the GTA5 row). One shader line, one
profile value.

### 5. Foam is slope-driven with a `smoothstep(0.5,0.7)` LUT, not a shore window

RAGE: `foam = FoamMask*(len(flatNormal.xy)*0.27 + 0.44)` then
`smoothstep(0.5,0.7, foam + FoamIntensity)` and `* refractionColor.a`
(`:953-954`, LUT `waterTex.fx:811`). Ours: a window on `shoreFade` times a
depth mask (`WaterFoamBand:1024-1032`).

Minimal change: in the `WATER_FOAM_DEPTH_MASK` branch compute
`band = smoothstep(0.5, 0.7, base + 0.27*length(normalXY) + foamTexIntensity)`
with `base = profileParams3.w` (V already 0.44 in `waterPipe.cpp:1593`), keeping
the depth mask as a multiplier. Needs the flat normal passed into
`WaterFoamBand` (available at every call site) and one new field for the 0.27
slope gain (or reuse `foamGain` and move 0.65 to a new weight).

### 6. Cell mask should choose between two taps, not damp one

RAGE low-detail ocean: `bump = lerp(bumpLow.xy, bumpLow.zw, cellMask)`
(`:609-614`). Ours: `bumpXY * (1 - 0.5*cellMask)` (`WaterGTA5:1666`),
documented as ADAPTED because our bump is static.

Minimal change (no extra fetch): `bumpXY = lerp(n1.xy, n2.xy, cellMask)` in
`WaterGTA5`, reusing the two taps already sampled at `:1648`.

### 7. `OceanRippleBumpiness` (flatNormal.z) is dropped

RAGE returns `float3(bump, OceanRippleBumpiness)` and multiplies it into the
normal as `flatNormal.xy*flatNormal.z*BumpIntensity` (`:621`, `:852`),
default 0.356 (`:15`). We fold everything into `strength`.

Minimal change: multiply the V bump by `profileParams1.z` (`layer1Amp`,
currently 1.0 for V) and set `layer1Amp = 0.356f` in the V profile. One field,
no new uniform.

### 8. Refraction is single-tap; RAGE is a two-tap chromatic mix

RAGE: `tap1*(1,.5,0) + tap2*(0,.5,1)` with `tap2` at `0.9*pos1 + 0.1*ScreenPos`
(`:746-758`), each tap depth-validated (`:753-754`). Ours: one `tex2D` at the
clamped offset (`:1125`).

Minimal change: in `WaterV` (tier >= 3 only, to bound cost) sample a second
`sceneTex` fetch at `0.9*R.raw + 0.1*screenUV`, apply `WaterRefractValid` to
each, and mix `refr = c1*(1,.5,0) + c2*(0,.5,1)`. Shader helper only;
`refractionBlend`-style weights can ride `waterFxParams2.z` if they must be
tunable.

### 9. Body colour ignores the square and the fog-light term

RAGE: `waterColor = WaterColor.rgb^2 * (Ambient - Sun.z*Dir*shadow) * FogLightIntensity`
(`:927-930`). Ours: `WaterBodyColour` lerps shallow->deep from the depth ramp,
lit by `WaterBodyLight` (c12/c13) - the documented UNVERIFIED colour-space
compromise (`WaterGTA5` header comment).

Minimal change: add `bodyColorGamma` to the profile (default 1.0, V 2.0) and
apply it in `WaterBodyColour`; then use the existing `timeLight0/timeLight1`
with the `-SunDirection.z` weight in `WaterBodyLight`. Two helper edits, one
field. If the colour space is wrong this is the first term to A/B.

### 10. Foam must be gated by water opacity

RAGE multiplies the foam LUT by `refractionColor.a` (`:954`), i.e. foam
disappears where the water column is transparent. Our highlights are added
unweighted (`WaterSplitOpaque:332-338`, `WaterHighlights:528-541`).

Minimal change: in `WaterV` reorder so `depthBlend.x` (already computed at
`:1559`) is available before foam, and pass `foam *= saturate(depthBlend.x)` into
`WaterHighlights`. Shader only.

## Honourable mentions (not in the top 10)

- Reflection horizon blend `R.z = lerp(-V.z+abs(-V.z-R.z), R.z, ReflectionBlend)`
  (`:971`) - no profile field; would be a new `reflHorizonBlend`.
- `WaterColor.a` should be `pow(vertexOpacity, 2)` (`water.fx:525`) - ours is
  the raw timecyc alpha.
- Noise-modulated wave period (`water_river_wave.fxh:170-178`).
- Standalone foam overlay (`water_foam.fx:175-183`) and river foam decal
  (`water_riverfoam.fx:132-139`) have no counterpart.
- Dead in RAGE (do not port): `ReflectionIntensity` (`:215`),
  `ParallaxIntensity` (`:365-367`), `cellMask *= depthScale` is commented out
  (`:595`).

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`). This SDK ships **no water shader or water gem** - only editor icons (`Assets/Editor/Icons/Components/WaterVolume.svg`, `WaterRippleGenerator.svg`). Generic pieces a water shader would build on do exist (dielectric Fresnel in `PBR/Microfacet/Fresnel.azsli`, planar reflection probes, SSR/refraction composite), but there is no reference implementation to compare.

Verdict: **not comparable** - RAGE remains the only water reference in this set. Port: no change to the RAGE plan; the one Atom-side idea worth noting is capturing the water reflection target through the reflection-probe path instead of the perspective env window.
