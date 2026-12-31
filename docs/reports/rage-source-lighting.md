# RAGE lighting - line-by-line verification against the GTA V shader source

Lane: RGV1. READ-ONLY analysis. Target under audit:
`shaders/include/gta5/RageLighting.hlsl` (525 lines, cited as `RL:` below) and
`docs/reports/rage-lighting-model.md` (cited as `MODEL:`).

## 0. Sources actually read

Primary tree (user-confirmed real source), abbreviated **`SRC/`** below:

```
E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/
  game/shader_source/Lighting/                 (52 files - full tree present)
  game/shader_source/common.fxh                (registers, fresnelSlick, ambient, IBL mip)
  rage/base/src/shaderlib/rage_common.fxh     (rageCalcFresnelTerm*)
  rage/base/src/shaderlib/rage_defines.fxh    (ragePow)
  game/renderer/Lights/LightGroup.cpp         (CPU spot scale/bias)
  game/renderer/Lights/LODLights.cpp          (CPU spot scale)
```

Second copy `C:/Users/aaaaaaaaa/Downloads/P1/gta5/src/dev_ng` contains the same
`game/shader_source/Lighting/` listing and was used only as a presence check.
`common/shaders/fx_max/` does **not** exist in either tree - it is not needed,
the original `.fxh` sources are present, so every `[V]` claim is checked against
source, not against preprocessed output.

Verdict legend:

| Verdict | Meaning |
|---|---|
| VERIFIED | Formula/constant matches the source (guards like `saturate`/`max` are noted when they change the domain) |
| DEVIATION | Reasonable port choice, but numerically/structurally different from what the shipped code computes |
| BUG | The stated provenance or the behaviour claimed in a comment is wrong versus the source |
| [D] | Deliberately not a RAGE function (documented as such) |
| UNVERIFIABLE | `[IV]`-tagged: needs GTA IV asm, which is not in this tree |

## 1. Verdict summary

| # | RL function (line) | Source | Verdict |
|---|---|---|---|
| 1 | `RAGE_DistanceFalloff` (118) | `lighting_common.fxh:380-383` | VERIFIED |
| 2 | `RAGE_AngularFalloff` (131) | `lighting_common.fxh:393-396` | VERIFIED |
| 3 | `RAGE_CullPlaneMask` (138) | `point.fxh:31`, `spot.fxh:39` | VERIFIED |
| 4 | `RAGE_PointAttenuation` (145) | `point.fxh:23-33` | VERIFIED (cull made optional) |
| 5 | `RAGE_SpotAttenuation` (162) | `spot.fxh:25-41` | VERIFIED |
| 6 | `RAGE_LegacyVolumeAttenuation` (185) | GTA IV asm | UNVERIFIABLE |
| 7 | `RAGE_Diffuse` (197) | `lighting_common.fxh:368-376` | VERIFIED (no wrap variant) |
| 8 | `RAGE_BlinnPhong` (205) | `lighting_common.fxh:361-364` | VERIFIED |
| 9 | `RAGE_HalfVector` (211) | `lighting_common.fxh:307` | VERIFIED |
| 10 | `RAGE_ExpandSpecularExponent` (220) | `lighting_common.fxh:197-198` | VERIFIED |
| 11 | `RAGE_FresnelSlick` (235) | `common.fxh:2452-2458` | VERIFIED (extra `saturate`) |
| 12 | `RAGE_CalcFresnelTerm` (244) | `rage_common.fxh:835-841` | VERIFIED (exponent floor differs) |
| 13 | `RAGE_CalcFresnelTermVdotN` (252) | `rage_common.fxh:844-850` | VERIFIED (equivalent form) |
| 14 | `RAGE_FresnelSchlick` (261) | - | [D] correctly documented |
| 15 | `RAGE_AmbientDownMult` (278) | `lighting_common.fxh:420`, `common.fxh:2635` | VERIFIED (both variants real) |
| 16 | `RAGE_NaturalAmbient` (284) | `common.fxh:2462-2465` | VERIFIED |
| 17 | `RAGE_ArtificialInteriorAmbient` (290) | `common.fxh:2469-2472` | VERIFIED |
| 18 | `RAGE_ArtificialExteriorAmbient` (296) | `common.fxh:2476-2479` | VERIFIED |
| 19 | `RAGE_DirectionalAmbient` (305) | `lighting_common.fxh:455-460` | VERIFIED |
| 20 | `RAGE_CalculateAmbient` (331) | `lighting_common.fxh:406-466` | DEVIATION (flags collapsed) |
| 21 | `RAGE_HemisphereAmbient` (355) | GTA IV asm | UNVERIFIABLE |
| 22 | `RAGE_EnvMipLevel` (373) | `common.fxh:2516-2528` | VERIFIED (documented clamp) |
| 23 | `RAGE_ReflectionWeight` (387) | `lighting_common.fxh:494-502` | VERIFIED |
| 24 | `RAGE_IBLSpecular` (396) | `lighting.fxh:1562-1633` + `lighting_common.fxh:470-505` | DEVIATION (Fresnel curve, no Ks) |
| 25 | `RAGE_IBLDiffuse` (411) | `common.fxh:2603-2625` | DEVIATION (extra albedo/Kd) |
| 26 | `RAGE_ShadowTerm` (424) | `dir.fxh:106-153` | DEVIATION (no selfShadow, no shadowFade) |
| 27 | `RAGE_ApplyShadowToMaterial` (444) | `dir.fxh:173-180` - **not** `tiled_lighting.fx` | BUG (citation), formula correct |
| 28 | `RAGE_ApplyLight` (456) | `lighting.fxh:1668-1685` | VERIFIED |
| 29 | `RAGE_BackLightingSign` (468) | `dir.fxh:98` | VERIFIED as a helper |
| 30 | `RAGE_BackLightingTint` (474) | `dir.fxh:158-172` | VERIFIED formula, constants missing |
| 31 | `RAGE_ShadePointLight` (485) | `light_techs_and_funcs.fxh:205-251` | DEVIATION |
| 32 | `RAGE_ShadeDirectionalLight` (506) | `dir.fxh:96-172` + `lighting.fxh:1492-1518` | DEVIATION (back-light semantics) |

Counts: **21 VERIFIED, 6 DEVIATION, 1 BUG (citation), 2 UNVERIFIABLE, 1 [D].**

## 2. Per-function evidence

### 2.1 Punctual lights

**`RAGE_DistanceFalloff` (RL:118) - VERIFIED.**
`SRC/.../Lighting/lighting_common.fxh:380-383`:
```hlsl
float distanceFalloff(float distSqr, float invMaxDistSqr, float exponent)
{
	return __powapprox(saturate(1.0f - distSqr * invMaxDistSqr), exponent);
}
```
`RL:120-121` is the same with `pow`. `invSqrRadius = 1/(r*r)` is confirmed
shipped behaviour (`point.fxh:242`, `spot.fxh:452`), so the "window reaches zero
at the radius" description in `MODEL:60` is correct. The `__powapprox` note is
already in `MODEL:297` and `RL:101`.

**`RAGE_AngularFalloff` (RL:131) - VERIFIED.** `lighting_common.fxh:393-396`
identical (`saturate((angle * lightConeScale) + lightConeOffset)`).

**`RAGE_CullPlaneMask` (RL:138) - VERIFIED.** `point.fxh:31` /
`spot.fxh:39`: `(dot(float4(surfacePosition, 1.0), cullPlane) >= 0)`. Same
4-component dot including `w`.

**`RAGE_PointAttenuation` (RL:145) - VERIFIED.** `point.fxh:23-33` is
`distanceFalloff(...) * cullPlane`. The source cull is unconditional; `RL:153`
makes it a quality switch. Default quality 2 keeps it on, so the default build
matches. One structural difference: the source takes `surfaceToLightDistSqr`
from the caller (`surface.sqrDistToLight`), `RL:149-150` recomputes it from
positions - equivalent.

**`RAGE_SpotAttenuation` (RL:162) - VERIFIED.** `spot.fxh:25-41`:
`distanceFalloff * angularFalloff(dot(surfaceToLightDir, -lightToWorldDir), scale, offset) * cull`.
`RL:170-176` matches, including the negation of the light forward axis. The
source normalises `surfaceToLightDir` in the caller
(`light_techs_and_funcs.fxh:205-207`, `* rsqrt(distSq)`); `RL:168` does it
inline with a guard - same maths, safer.

The CPU cone derivation claimed in `MODEL:70-72` is confirmed:
`LODLights.cpp:545` `scale = 1/max(cosInner - cosOuter, 1e-6)` and
`spot.fxh:475` `spotOffset = -spotCosOuterAngle * spotScale`. That line of
`MODEL:` should now drop its "not read from RAGE CPU source" caveat
(`MODEL:300-301`).

**`RAGE_LegacyVolumeAttenuation` (RL:185) - UNVERIFIABLE.** `[IV]`; the GTA IV
asm is not in this tree. Nothing in the GTA V source contradicts it, but it
cannot be confirmed here.

### 2.2 BRDF terms

**`RAGE_Diffuse` (RL:197) - VERIFIED** against `lighting_common.fxh:368-376`
(non-wrap branch). The `WRAP_LIGHTING` branch (see §4, item 1) is not ported.

**`RAGE_BlinnPhong` (RL:205) - VERIFIED.** `lighting_common.fxh:361-364`:
`pow(saturate(dot(surfaceNormal, halfVector) + 1e-8f), specularExponent + 1e-8f)`.
`RAGE_SafePow` saturates the base, so the `saturate` placement is identical.
`RL:207` additionally floors the exponent at 0 (`max(exponent, 0.0)`), harmless.

**`RAGE_HalfVector` (RL:211) - VERIFIED.** `lighting_common.fxh:307`
`halfVector = normalize(eyeDir + lightDir)`.

**`RAGE_ExpandSpecularExponent` (RL:220) - VERIFIED.**
`lighting_common.fxh:197-198` (deferred) and `:235-236` (forward) are identical,
including the `500` and `558` constants.

### 2.3 Fresnel

**`RAGE_FresnelSlick` (RL:235) - VERIFIED.** `common.fxh:2452-2458`:
```hlsl
float num = (1.0 - angle);
float pow5 = num * num * num * num * num;
return (1.0f - F0) + F0 * pow5;
```
`RL:237-239` is the same except it wraps `angle` in `saturate`. Callers pass
`EdotN`/`HdotL` which are already saturated upstream (`lighting.fxh:1562`,
`:1593`), so the extra `saturate` only changes behaviour for out-of-range
inputs. The polarity note in `RL:232-234` and `MODEL:115-116` is correct:
`angle=1 -> 1-F0`, `angle=0 -> 1`.

**`RAGE_CalcFresnelTerm` (RL:244) - VERIFIED.** `rage_common.fxh:835-841`:
`fresnel = 1.0 - saturate(abs(dot(E, N))); fresnel = ragePow(fresnel, exponent);`
`ragePow(a,b)` is `pow(abs(a), b)` (`rage_defines.fxh:415`), so `RL:247`'s
`RAGE_SafePow(abs(f), ...)` is faithful. The only difference is
`max(exponent, 1e-4)` versus the source's raw exponent - see §3.1.

**`RAGE_CalcFresnelTermVdotN` (RL:252) - VERIFIED.** `rage_common.fxh:844-850`
uses `saturate(1.0f - VdotN)`; `RL:254` uses `1.0 - saturate(VdotN)`. The two
are equal for every real input (both clamp to 1 for `V<0` and to 0 for `V>1`),
so this is a form difference only.

**`RAGE_FresnelSchlick` (RL:261) - [D].** Correctly tagged; it is not a RAGE
symbol. Note it is *used* inside `RAGE_IBLSpecular`, which is tagged `[V]` -
see §3.4.

### 2.4 Ambient

**`RAGE_AmbientDownMult` (RL:278) - VERIFIED.** Both variants quoted in
`RL:271-276` really exist:
- `lighting_common.fxh:420` `max(0.0, (surface.normal.z + ambientDownWrap) * ooOnePlusAmbientDownWrap)` with `ambientDownWrap = gLightNaturalAmbient0.w` and `ooOnePlusAmbientDownWrap = gLightNaturalAmbient1.w` (`common.fxh:1004-1005`).
- `common.fxh:2635` `max(0.0, (nz + gLightNaturalAmbient0.w) * gLightArtificialIntAmbient0.w)`.

**`RAGE_NaturalAmbient` / `RAGE_ArtificialInteriorAmbient` /
`RAGE_ArtificialExteriorAmbient` (RL:284-299) - VERIFIED**, `common.fxh:2462-2479`,
each `A0.rgb * downMult + A1.rgb`.

**`RAGE_DirectionalAmbient` (RL:305) - VERIFIED.**
`lighting_common.fxh:455-460`: `dotProd = saturate(dot(directionalAmbientDirection, surface.normal)); naturalDirAmbient += gDirectionalAmbientColour.rgb * dotProd;`
and `directionalAmbientDirection = float3(gLightArtificialIntAmbient1.w, gLightArtificialExtAmbient0.w, gLightArtificialExtAmbient1.w)`
(`common.fxh:1007`), exactly the weights in `RL:303-304`.

**`RAGE_CalculateAmbient` (RL:331) - DEVIATION.** See §3.2. The register
mapping in the struct (`RL:311-324`) is correct, including `inInterior =
globalScalars2.z` (`common.fxh:873`: `#define gInInterior float(globalScalars2.z)`).

### 2.5 IBL

**`RAGE_EnvMipLevel` (RL:373) - VERIFIED.** `common.fxh:2516-2528` is
identical (`1500`, `offset = numMips - 5`, the two-part branch and the
`refMip*refMip*5` tail). The clamp is a documented deviation (`RL:371-372`,
`MODEL:294-296`) and it is justified: with `maxRefMip = 4` (`common.fxh:2534`,
SM3 path) and `specExp = 1500`, the source formula returns `-1`, and the
paraboloid sampling path then uses `refMip * maxRefMip` as the LOD
(`common.fxh:2547`), i.e. `-4` - a negative LOD that D3D9 leaves undefined.

**`RAGE_ReflectionWeight` (RL:387) - VERIFIED.** `lighting_common.fxh:494-502`:
`reflectedLight *= max(naturalAmbientScale, artificialAmbientScale);` then
`lerp(reflectedLight / PI, reflectedLight, saturate(specularExponent / 563.0f))`.
Constants `PI` and `563` match.

**`RAGE_IBLSpecular` (RL:396) - DEVIATION.** See §3.4.

**`RAGE_IBLDiffuse` (RL:411) - DEVIATION.** See §3.5.

### 2.6 Shadows

**`RAGE_ShadowTerm` (RL:424) - DEVIATION.** See §3.3.

**`RAGE_ApplyShadowToMaterial` (RL:444) - BUG (citation only).** The formula
`reflectionIntensity *= shadow; specularIntensity *= shadow; specularExponent *= shadow;`
is real, but it lives in `SRC/.../Lights/dir.fxh:173-180`, not in
`tiled_lighting.fx` as stated in `RL:441` and `MODEL:189`:
```hlsl
#if SPECULAR
if (bScatter)
{
    material.reflectionIntensity *= shadowAmount;
    material.specularIntensity *= shadowAmount;
    material.specularExponent *= shadowAmount;
}
#endif // SPECULAR
```
Two consequences: it is gated on `bScatter` (the SSS/foliage pass) and on
`SPECULAR`, and `tiled_lighting.fx` contains no such code (its only shadow
handling is the depth-aware `BlurShadowLookup` at `tiled_lighting.fx:494-552`).

**`RAGE_ApplyLight` (RL:456) - VERIFIED.** `lighting.fxh:1682`:
`finalColor.rgb = finalColor.rgb * res.lightColor * res.lightAttenuation * res.shadowAmount;`
`RL:459` adds `max()` and `saturate()` guards - same for in-range values.

### 2.7 Back-lighting

**`RAGE_BackLightingSign` (RL:468) - VERIFIED as a helper.**
`dir.fxh:98`: `float BackLightingRequired = dot(surface.normal.xyz, surface.lightDir) < 0.0f ? -1.f : 1.f;`

**`RAGE_BackLightingTint` (RL:474) - VERIFIED formula, incomplete constants.**
`dir.fxh:160-170`:
```hlsl
float transluceny = 0.5f;
#if SPECULAR
if (material.skinBlend > 0.0) { transluceny = 0.25f; }
#endif
float3 tintColor = lerp(material.diffuseColor.rgb, 1.0f.xxx, transluceny);
lightColor *= (isBackLightingRequired > 0.f) ? 1.f : tintColor;
```
`RL:476` reproduces `lerp(diffuse, 1, translucency)` but leaves the `0.5`/`0.25`
selection and the `skinBlend` branch to the caller.

**`RAGE_ShadeDirectionalLight` (RL:506) - DEVIATION.** See §3.7.

### 2.8 Composite helpers

**`RAGE_ShadePointLight` (RL:485) - DEVIATION.** See §3.6.

## 3. Deviations with corrected code

### 3.1 `RAGE_CalcFresnelTerm` exponent floor (minor)

Source `rage_common.fxh:838` uses the exponent as-is; `pow(x, 0)` is 1, while
`pow(x, 1e-4)` is 0 when `x == 0`. `RL:247`:

```diff
-    f = RAGE_SafePow(abs(f), max(exponent, 1e-4));
+    f = RAGE_SafePow(abs(f), max(exponent, 0.0));
```

### 3.2 `RAGE_CalculateAmbient` - boolean gates collapsed (RL:331)

Source `lighting_common.fxh:406-466` takes four flags and only evaluates each
bundle when its flag is set:

```hlsl
float3 calculateAmbient(bool naturalAmb, bool artificialExteriorAmb, bool artificialInteriorAmb, bool directionalAmb,
                        surfaceProperties surface, materialProperties material, float Kd)
{
    ...
    if (artificialInteriorAmb || artificialExteriorAmb)
    {
        if (artificialExteriorAmb && !artificialInteriorAmb) { environmentalAmbient += artificialExteriorAmbient(downMult); }
        if (artificialInteriorAmb && !artificialExteriorAmb) { environmentalAmbient += artificialInteriorAmbient(downMult); }
        if (artificialInteriorAmb && artificialExteriorAmb)
        {
            environmentalAmbient += artificialExteriorAmbient(downMult) * (1.0 - material.inInterior);
            environmentalAmbient += artificialInteriorAmbient(downMult) * material.inInterior;
        }
        environmentalAmbient *= material.artificialAmbientScale;
    }
    if (naturalAmb || directionalAmb)
    {
        if (naturalAmb) { naturalDirAmbient += naturalAmbient(downMult); }
        if (directionalAmb) { float dotProd = saturate(dot(directionalAmbientDirection, surface.normal)); naturalDirAmbient += gDirectionalAmbientColour.rgb * dotProd; }
        naturalDirAmbient *= material.naturalAmbientScale;
    }
    return (naturalDirAmbient + environmentalAmbient) * Kd * material.diffuseColor.rgb;
}
```

`RL:331-349` always evaluates every bundle, so a caller that wants
exterior-only or natural-only ambient still gets the other terms. Corrected
signature:

```diff
-float3 RAGE_CalculateAmbient(float3 NWS, float naturalAmbientScale,
-                             float artificialAmbientScale,
-                             RAGE_AmbientParams p,
-                             float Kd, float3 diffuseColor)
+float3 RAGE_CalculateAmbient(float3 NWS, float naturalAmbientScale,
+                             float artificialAmbientScale,
+                             RAGE_AmbientParams p,
+                             float Kd, float3 diffuseColor,
+                             float4 ambFlags) // x=natural y=artExt z=artInt w=directional
 {
     float downMult = RAGE_AmbientDownMult(NWS.z, p.naturalDownOffset, p.downScale);
     float inInt = saturate(p.inInterior);
+    float3 environmental = 0.0;

-    float3 environmental =
-        RAGE_ArtificialExteriorAmbient(downMult, p.artificialExtA0, p.artificialExtA1) * (1.0 - inInt) +
-        RAGE_ArtificialInteriorAmbient(downMult, p.artificialIntA0, p.artificialIntA1) * inInt;
-    environmental *= artificialAmbientScale;
+    float ext = ambFlags.y, intr = ambFlags.z;
+    if (ext + intr > 0.0)
+    {
+        if (ext > 0.0 && intr == 0.0) { environmental += RAGE_ArtificialExteriorAmbient(downMult, p.artificialExtA0, p.artificialExtA1); }
+        if (intr > 0.0 && ext == 0.0) { environmental += RAGE_ArtificialInteriorAmbient(downMult, p.artificialIntA0, p.artificialIntA1); }
+        if (intr > 0.0 && ext > 0.0)
+        {
+            environmental += RAGE_ArtificialExteriorAmbient(downMult, p.artificialExtA0, p.artificialExtA1) * (1.0 - p.inInterior);
+            environmental += RAGE_ArtificialInteriorAmbient(downMult, p.artificialIntA0, p.artificialIntA1) * p.inInterior;
+        }
+        environmental *= artificialAmbientScale;
+    }

-    float3 naturalDir = RAGE_NaturalAmbient(downMult, p.naturalA0, p.naturalA1);
-    naturalDir += RAGE_DirectionalAmbient(NWS, p.directionalAmbientColour, p.directionalAmbientWeights);
-    naturalDir *= naturalAmbientScale;
+    float3 naturalDir = 0.0;
+    if (ambFlags.x + ambFlags.w > 0.0)
+    {
+        if (ambFlags.x > 0.0) { naturalDir += RAGE_NaturalAmbient(downMult, p.naturalA0, p.naturalA1); }
+        if (ambFlags.w > 0.0) { naturalDir += RAGE_DirectionalAmbient(NWS, p.directionalAmbientColour, p.directionalAmbientWeights); }
+        naturalDir *= naturalAmbientScale;
+    }

     return (naturalDir + environmental) * Kd * max(diffuseColor, 0.0);
 }
```

Callers in the shipped code pass `true,true,true,true` (`tiled_lighting.fx:592-599`,
`dir.fxh:333`), so for those call sites the current port is numerically
equivalent. The uncollapsed version matters only for the `deferred_ambient.fx`
interior/exterior-difference form (`deferred_ambient.fx:89-94`).

### 3.3 `RAGE_ShadowTerm` - missing `selfShadow` and `shadowFade` (RL:424)

Source `dir.fxh:106-153`:
```hlsl
if (receiveShadows)
{
    shadowAmount = CalcCascadeShadows(...);     // or Fast / HighQuality
    #if SELF_SHADOW
        shadowAmount *= material.selfShadow;
    #endif
    if (useCloudShadows) { shadowAmount *= CalcCloudShadows(surface.position); }
}
```
and the per-light fade at `light_techs_and_funcs.fxh:247`:
`res.shadowAmount = lerp(1.0f, res.shadowAmount, light.shadowFade);`

```diff
-float RAGE_ShadowTerm(float cascadeShadow, float cloudShadow,
-                      float receiveShadows, float useCloudShadows)
+float RAGE_ShadowTerm(float cascadeShadow, float cloudShadow, float selfShadow,
+                      float shadowFade, float receiveShadows, float useCloudShadows)
 {
     float s = 1.0;
     if (receiveShadows > 0.5)
     {
         s = saturate(cascadeShadow);
+        s *= saturate(selfShadow);
 #if RAGE_LIGHT_CLOUD_SHADOW
         if (useCloudShadows > 0.5)
         {
             s *= saturate(cloudShadow);
         }
 #endif
     }
-    return s;
+    return lerp(1.0, s, saturate(shadowFade));
 }
```

### 3.4 `RAGE_IBLSpecular` - wrong Fresnel curve, missing `Ks` (RL:396)

The shipped reflection path (`lighting.fxh:1562-1633`, `tiled_lighting.fx:601-609`)
computes:
```hlsl
const float EdotN = saturate(dot(res.surface.eyeDir, res.surface.normal));
float reflectFresnel = fresnelSlick(res.material.fresnel, EdotN);
components.Kd = 1.0f - res.material.specularIntensity * reflectFresnel;
components.Ks = res.material.specularIntensity;
...
OUT.rgb += calculateReflection(surface.normal, material, res.surface.eyeDir, 1.0 - components.Kd, false);
```
so `Kr = 1 - Kd = specularIntensity * fresnelSlick(fresnel, EdotN)`. `RL:401`
instead uses textbook Schlick with `F0` and `NdotV`, and drops
`specularIntensity`. The `[V]` tag on `RL:394` is therefore wrong for the
Fresnel factor (it is `[D]`), even though `RAGE_ReflectionWeight` is `[V]`.

```diff
-float3 RAGE_IBLSpecular(float3 reflectedLight, float3 F0, float NdotV,
-                        float reflectionIntensity, float naturalScale,
-                        float artificialScale, float specularExponent,
-                        float useBackLighting)
+float3 RAGE_IBLSpecular(float3 reflectedLight, float materialFresnel, float EdotN,
+                        float specularIntensity, float reflectionIntensity,
+                        float naturalScale, float artificialScale,
+                        float specularExponent, float useBackLighting)
 {
-    float3 F = RAGE_FresnelSchlick(F0, NdotV);
+    float F = RAGE_FresnelSlick(materialFresnel, EdotN);   // lighting.fxh:1569
     float3 r = RAGE_ReflectionWeight(reflectedLight, naturalScale,
                                      artificialScale, specularExponent);
     float intensity = (useBackLighting > 0.5) ? 1.0
                                              : reflectionIntensity * reflectionIntensity;
-    return r * F * intensity;
+    return r * F * specularIntensity * intensity;           // Kr = 1 - Kd
 }
```

(`reflectionIntensity^2` is applied at `lighting_common.fxh:489`, inside
`#if REFLECT && REFLECT_DYNAMIC` and only `if (!useBackLighting)` - the port's
ordering is commutative and matches.)

### 3.5 `RAGE_IBLDiffuse` - extra `albedo * Kd` (RL:411)

Source `common.fxh:2603-2625`:
```hlsl
const float3 reflectionVector = worldNormal;
float refMip = 1.;
float2 UVs = DualParaboloidTexCoord(reflectionVector, 1.0f);
return UnpackColor_3h(tex2Dlod(parabTex, float4(UVs, 0.0, refMip * maxRefMip)).rgb)*0.5;
```
No albedo, no `Kd` - those are applied by `calculateAmbient`
(`lighting_common.fxh:465`). Note also that `calcReflectionDiffuse` has **no
call sites** in the shipped tree: it is dead code (grep over all `.fx`/`.fxh`
returns only the definition). The mip claim in `MODEL:113` ("at max mip") is
correct (`refMip = 1`).

```diff
-float3 RAGE_IBLDiffuse(float3 irradiance, float3 albedo, float Kd)
-{
-    return irradiance * 0.5 * albedo * Kd;
-}
+// raw parab-map irradiance, as common.fxh:2603 returns it
+float3 RAGE_IBLDiffuse(float3 parabMapColour)
+{
+    return parabMapColour * 0.5;
+}
+// if a composite is wanted, keep the RAGE factors at the call site:
+//   ambientDiffuse = RAGE_IBLDiffuse(parab) * albedo * Kd;
```

### 3.6 `RAGE_ShadePointLight` - simplified BRDF (RL:485)

The shipped deferred point/spot PS (`Lights/Deferred/light_techs_and_funcs.fxh:205-251`)
computes `Kd`, `Ks` and the specular normalisation via `GetLightValues`
(`lighting.fxh:1547-1633`):

| Term | Source | Port |
|---|---|---|
| `EdotN` | `saturate(dot(eyeDir, normal))` `lighting.fxh:1562` | absent |
| `Kd` | `1 - specularIntensity * fresnelSlick(fresnel, EdotN)` `:1576` | absent (=1) |
| `Ks` | `specularIntensity` `:1578` | absent |
| `specNormalisation` | `(2 + specularExponent) / 8` `:1597` | absent |
| specular lobe | `calculateBlinnPhong(N,H,exp) * fresnelSlick2(fresnel.xx, float2(EdotN, HdotL)).y * specNorm * Ks * specNdotL` `:1595-1613` | `RAGE_BlinnPhong(...) * NdotL` |
| diffuse | `diffNdotL * Kd` `:1627` | `diffuseColor * NdotL` |

```diff
 float3 RAGE_ShadePointLight(float3 positionWS, float3 NWS, float3 VWS,
                             float3 lightPosWS, float3 lightColour,
                             float invSqrFalloffDist, float falloffExponent,
-                            float3 diffuseColor, float specularExponent)
+                            float3 diffuseColor, float specularExponent,
+                            float materialFresnel, float specularIntensity)
 {
     float3 LWS = RAGE_SafeNormalize(lightPosWS - positionWS, float3(0.0, 0.0, 1.0));
     float NdotL = RAGE_Diffuse(NWS, LWS);
-    float3 result = diffuseColor * NdotL;
+    float EdotN = saturate(dot(-VWS, NWS));           // lighting.fxh:1562
+    float Kd = 1.0 - specularIntensity * RAGE_FresnelSlick(materialFresnel, EdotN);
+    float Ks = specularIntensity;
+    float3 result = diffuseColor * NdotL * Kd;
 #if RAGE_LIGHT_SPECULAR
     float3 H = RAGE_HalfVector(VWS, LWS);
-    result += RAGE_BlinnPhong(NWS, H, specularExponent).xxx * NdotL;
+    float HdotL = saturate(dot(H, LWS));
+    float specNorm = (2.0 + specularExponent) / 8.0;
+    result += RAGE_BlinnPhong(NWS, H, specularExponent).xxx
+            * RAGE_FresnelSlick(materialFresnel, HdotL)
+            * specNorm * Ks * NdotL;
 #endif
     float3 surfaceToLight = lightPosWS - positionWS;
     float atten = RAGE_DistanceFalloff(dot(surfaceToLight, surfaceToLight),
                                       invSqrFalloffDist, falloffExponent);
     return result * lightColour * atten;
 }
```

### 3.7 `RAGE_ShadeDirectionalLight` - back-light flip cancels for the normal path (RL:506)

Source flow, `dir.fxh:96-103` then `lighting.fxh:1492-1518`:

1. `B = (dot(N, L) < 0) ? -1 : 1; surface.normal = N * B; backLightingAdjust = B` (non-scatter only).
2. `GetLightValuesCommon`: `normal *= backLightingAdjust` -> `N * B * B = N`, then
   `cosTheta = saturate(dot(N, L))`, then `normal *= backLightingAdjust` again.
3. `lightColor` is tinted by the back-light tint when `B < 0` (`dir.fxh:158-172`).

Net effect: for the ordinary back-lit pass (`bScatter == false`) the diffuse
term is **zero** on back faces (`saturate(dot(N,L)) == 0`); the flip only
survives in the scatter/SSS path, where `backLightingAdjust` stays `1.0`
(`dir.fxh:101-102`) so `NdotL = saturate(dot(-N, L))`. `RL:515`
(`RAGE_Diffuse(N, L * backSign)`) implements the flipped dot for *both*
paths, which is not what the shipped pipeline computes.

```diff
 float3 RAGE_ShadeDirectionalLight(float3 NWS, float3 VWS, float3 LWS,
                                   float3 lightColour, float3 diffuseColor,
-                                  float specularExponent, float shadowAmount)
+                                  float specularExponent, float shadowAmount,
+                                  float bScatter, out float backLightingAdjust)
 {
     float3 N = NWS;
     float backSign = 1.0;
 #if RAGE_LIGHT_BACKLIGHTING
     backSign = RAGE_BackLightingSign(NWS, LWS);
+    if (bScatter < 0.5) { backLightingAdjust = backSign; }  // dir.fxh:101-102
 #endif
-    float NdotL = RAGE_Diffuse(N, LWS * backSign);
+    // GetLightValuesCommon re-multiplies by backLightingAdjust:
+    //   non-scatter -> flip undone -> saturate(dot(NWS, LWS))
+    //   scatter     -> flip kept   -> saturate(dot(-NWS, LWS))
+    float NdotL = RAGE_Diffuse(N * backSign * (bScatter < 0.5 ? backSign : 1.0), LWS);
+    // tint only on back faces (dir.fxh:158-170)
+    if (backSign < 0.0) { lightColour *= RAGE_BackLightingTint(diffuseColor, 0.5); }
     float3 result = diffuseColor * NdotL;
 #if RAGE_LIGHT_SPECULAR
     float3 H = RAGE_HalfVector(VWS, LWS);
     result += RAGE_BlinnPhong(N, H, specularExponent).xxx * NdotL;
 #endif
     return RAGE_ApplyLight(result, lightColour, 1.0, shadowAmount);
 }
```

If the intent is simply "a RAGE-flavoured directional light", the honest
minimal fix is to drop the flip from the diffuse term and document that the
translucency comes from the tint plus the SSS/scatter path:

```diff
-    float NdotL = RAGE_Diffuse(N, LWS * backSign);
+    float NdotL = RAGE_Diffuse(N, LWS);   // dir.fxh net effect for bScatter == false
```

## 4. Present in the real source, missing from the port

Grouped by importance for our pipeline.

**BRDF / specular (high)**
1. `WRAP_LIGHTING` diffuse: `saturate((NdotL + wrap) / ((1+wrap)*(1+wrap)))` - `lighting_common.fxh:370-372`, also `:664-670` and `:1508-1514`.
2. Specular normalisation `(2 + specularExponent) / 8` - `lighting.fxh:1597`, `lighting_common.fxh:697`.
3. `fresnelSlick2(float2 F0, float2 angle)` - `common.fxh:2442-2448`, used for `(EdotN, HdotL)` in one call at `lighting.fxh:1595`.
4. `GetLightValues`/`ApplyLightToBRDF` split (`Kd`, `Ks`, `EdotN`) - `lighting.fxh:1547-1664`.
5. Forward specular Fresnel `(1 - fresnel) + fresnel * pow(1 - HdotL, 5)` - `lighting_common.fxh:692`.

**Ambient (high)**

6. Ambient scale squaring: `naturalAmbientScale *= naturalAmbientScale; artificialAmbientScale *= artificialAmbientScale;` - `lighting_common.fxh:192-193` and `:230-231`. Our `RAGE_CalculateAmbient` takes the scales raw, so a consumer feeding the gbuffer values gets a different result unless it squares first.
7. `CalculateBakeAdjust` / `ArtificialBakeAdjustMult` (interior bake fade, `gBakeAdjust`, `gInInterior`) - `common.fxh:1324-1340`, used for packing `col3` at `lighting.fxh:1974` (`naturalAmbientScale + naturalAmbientPush`).
8. The portal-attenuated ambient form in `deferred_ambient.fx:89-111` (exterior/interior difference, distance/side/normal-wrap attenuation, `wrapAmount = 0.75`).

**Shadows (high)**

9. `selfShadow` multiply - `dir.fxh:142-145`.
10. `shadowFade` lerp (`res.shadowAmount = lerp(1, shadow, light.shadowFade)`) - `light_techs_and_funcs.fxh:191-192`, `:247`.
11. Cloud shadows: `CalcCloudShadows` (`cascadeshadows_receiving.fxh:245-259`) and the fog-shadow interaction (`cascadeshadows_rendering.fx:146`, `:245`).
12. Cascade shadow machinery: `CalcCascadeShadows{,Fast,HighQuality}` in `cascadeshadows_receiving.fxh` (750 lines) - cascade selection, blending, PCF, dithering.
13. Shadow-fade / interior-exterior attenuation on local lights - `point.fxh:99-106`, `spot.fxh:159-166`.

**Local lights (medium)**

14. Capsule lights: `CalculateLightingForward` capsule path - `lighting_common.fxh:627-640`.
15. Vehicle headlight twins - `light_techs_and_funcs.fxh:81-201`.
16. Textured light projection (point: `point.fxh:111-127`; spot cone projection with `t = cosOuter/sqrt(1-cosOuter^2)`: `spot.fxh:171-194`).
17. Light volumes (ray-sphere/ray-cone marching, gradient `lerp(outerColour, light.colour, __powapprox(temp2*temp2, outerExponent))`) - `point.fxh:165-198`, `spot.fxh:261-407`.
18. `clipAttenuatedPixels` / `rageDiscard(atten < LIGHT_ATTEN_THRESHOLD)` with `LIGHT_ATTEN_THRESHOLD = 1e-6` - `light_common.fxh:27`.

**Reflection / IBL (medium)**

19. `DualParaboloidTexCoord` - `common.fxh:2492-2496`.
20. `CalculateCubeMapMIP` (cube-map variant, `log2(fMapWidth*sqrt(3)) - 0.5*log2(exp+1)`) - `common.fxh:2506-2512`.
21. `calcReflectionFlatClamped` - `common.fxh:2563-2600`.
22. `UnpackColor_3h` / `UnpackReflection_3h` (the parab map is packed, not raw irradiance) - `common.fxh:1454`, `:1564`.
23. Filtered importance sampling (`importance_sampling.fxh`, Phong/BlinnPhong/diffuse sampling with `fresnelSlick`, SM4+): `FISBlinnPhong` `:363-392`, `FISDiffuse` `:394-412`, `FISPreComputeLODFactor` `:139-147`. `MODEL:136` says the IBL is "Blinn-Phong plus the IBL split" - true on SM3, but on the shipped PC (SM5) the environment lookup is filtered importance sampling, not a plain mip lookup.

**Effects (lower)**

24. Caustics - `dir.fxh:249-275`.
25. Sub-surface scattering transport (`exp(-s*s)` + ambient accumulation, overscatter `max(fOverScatter - NdotL, 0)`) - `dir.fxh:29-67`.
26. `material.emissiveIntensity * EdotN` emissive term - `tiled_lighting.fx:611`, `light_techs_and_funcs.fxh:233`.
27. Glass lighting (`lerp(abs(cosTheta), saturate(cosTheta), diffuseAlpha)`) - `lighting_common.fxh:658-662`, `lighting.fxh:1501-1506`.

## 5. Corrections to `docs/reports/rage-lighting-model.md`

| Location | Claim | Correction |
|---|---|---|
| `MODEL:132-134` | "In the shipped PC deferred build, punctual specular is not evaluated: `GetLightValues` sets `Ks = 0`" | Wrong as a general statement. `Ks = 0` only when `specular == false` (`lighting.fxh:1587`, `:1617`) or in `GetLightValuesFast` (`:1534`). The deferred point/spot PS calls `GetLightValues(res, true, !useFiller, false, ...)` (`light_techs_and_funcs.fxh:237`), so non-filler lights *do* evaluate Blinn-Phong specular. |
| `MODEL:189` + table row `RAGE_ApplyShadowToMaterial` | source = `tiled_lighting.fx` | `dir.fxh:173-180`, gated on `bScatter` and `SPECULAR`. |
| `MODEL:113` | diffuse IBL "sampled along the normal at max mip, `* 0.5`" | Correct, but `calcReflectionDiffuse` has no call sites - dead code. |
| `MODEL:136` | "No energy-conserving GGX ... Blinn-Phong plus the IBL split is the model" | True for the punctual path; the SM4+ IBL uses filtered importance sampling (`importance_sampling.fxh`). GGX specifically is absent - correct. |
| `MODEL:20-22` | sources listed as "preprocessed `.fx` with `#line` markers" from `build/dev_ng/common/shaders/fx_max/` | The unprocessed originals are available: `game/shader_source/Lighting/*.fxh`, `game/shader_source/common.fxh`, `rage/base/src/shaderlib/rage_common.fxh`. `fx_max/` does not exist in these trees. |
| `MODEL:300-301` | spot `coneScale/coneOffset` "not read from RAGE CPU source" | Now confirmed: `LODLights.cpp:545`, `spot.fxh:475`. |
| `MODEL:44` | GTA IV `saturate(0.5 - 0.5*N.z)` ramp | Consistent with `RL:357` but not verifiable here (no GTA IV asm in this tree). |
| `MODEL:63` | "falloffExponent ... (2 is a common value)" | Not verifiable from the source - it is per-light data (`light.falloffExponent`). Drop or mark as a guess. |

## 6. What is genuinely correct in the port

For the record, these RAGE facts stated in the port hold up against the source:
no inverse-square falloff (window instead), `1/r^2` as `invSqrRadius`,
`saturate(cos*scale+offset)` cone with `offset = -cosOuter*scale`,
`dot(float4(pos,1), cullPlane) >= 0` culling, world-space normals
(`lighting_common.fxh:302`), the dual-paraboloid mip formula,
`max(nat,art)` reflection weight and the `563` lerp, `expandRange`/`558`
exponent remap, `fresnelSlick` polarity, `rageCalcFresnelTerm` using
`pow(abs(x), e)`, the `A0*downMult + A1` ambient bundles, the
`(IntAmb1.w, ExtAmb0.w, ExtAmb1.w)` directional weights, and
`final = brdf * lightColor * attenuation * shadow`.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 engine (`C:/O3DE/26.10/Gems/Atom`), the SDK behind the `Atom-443702a9` build dir in oDerby. Shaders under `Feature/Common/Assets/ShaderLib/Atom/Features/PBR/`.

- **BRDF core**: GGX NDF + height-correlated Smith (`Microfacet/Ggx.azsli:36,52`), Schlick Fresnel, multiscatter compensation (`Microfacet/Brdf.azsli:104-127`). Diffuse defaults to plain Lambert; `NormalizedDisneyDiffuse` exists for the Skin material (`Brdf.azsli:38-51`).
- **IBL**: split-sum with a precomputed BRDF lookup map (`SampleBrdfMap.azsli:16-21`) instead of RAGE's analytic env weighting; reflection probes plus a full-screen diffuse-GI pass (`Shaders/DiffuseGlobalIllumination/DiffuseGlobalFullscreen.azsl`).
- **Lights**: clustered Forward+ (`LightCulling`) with per-tile light lists and photometric units (`PhotometricValue`, disk/capsule lights) - same structure as our forward+ but full light structs, not RAGE's per-light constant slots.
- **Ambient**: probe-driven. No equivalent of RAGE's natural / artificial-interior / artificial-exterior ambient stack.

Verdict: **equal on the BRDF, better organised on IBL (LUT split-sum), worse on game-specific ambient.** Port: keep our GGX+Smith; Atom's BRDF-LUT split-sum is only worth copying if we ever add a real env probe. RAGE's ambient chain stays the reference.
