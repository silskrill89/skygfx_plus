# RAGE foliage/canopy shading - leaf translucency, SSS, back-lighting, wrap, alpha (lane V4)

Sources read (real GTA V shader source on disk):

- `GS = E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\`
  - `Vegetation\Trees\` - `trees_common.fxh` (3499 L), `trees.fx`, `trees_normal*.fx`, `trees_shared.h`, `billboard_nobump.fx`
  - `Lighting\` - `Lights\dir.fxh`, `lighting.fxh`, `lighting_common.fxh`, `deferred_lighting.fx`
  - `common.fxh` (material-ID/stencil defines)
- `dev_ng\game\renderer\Deferred\DeferredLighting.cpp` (foliage pass stencil setup)
- Ours: `shaders/ps/TreeAlpha.hlsl` (157 L), `src/render/treeWind.cpp` / `treeWind.h`
- Prior work reused, not re-derived: `docs/reports/rage-vegetation-terrain.md` (RGV7 - alpha basics in §1.3, wind in §1.1), `docs/reports/cryengine-lighting.md` (CE anchors).

Anchor convention: `GS` paths are relative to the root above; shader line numbers are of the files as checked out today.

---

## 0. TL;DR

1. **RAGE trees are not lit in the tree shader.** The tree PS writes a deferred G-buffer; back-lighting, SSS and ambient happen later in the foliage light passes (`dir.fxh`). There is no N·L in `trees_common.fxh`.
2. **Back-lighting = normal flip, not wrap.** For two-sided leaves the normal is flipped toward the light (`dir.fxh:96-103`), and the non-scatter backlit pass tints the light by `lerp(leafAlbedo, 1, 0.5)` (`:158-172`). The scatter pass keeps the flipped normal and adds a transmission term instead.
3. **Leaf SSS is a shadow-map thickness estimate**, not a diffusion profile: `s = ShadowFalloff * distScale * abs(receiverDepth - 4-tap shadowDepth)`, `E = max(overScatter - NdotL, 0)`, `transport = ambient*ambScale + exp(-s²)`, `L += E * transport * lightColor * leafAlbedo` (`dir.fxh:29-67`, `:338-341`). The 5-Gaussian iryoku profile is present only as a comment (`:50-56`).
4. **Per-texture-alpha translucency is compiled out**: `_USE_PER_PIXEPL_TRANSLUCENCY 0` (`trees_common.fxh:632`) - the `translucency = saturate(a*2-1)` blocks at `:1836-1839`, `:1911-1914`, `:1962-1967` are dead code. The live "translucency control" is the material `ShadowFalloff` packed into G-buffer col3.a (`lighting.fxh:106`, `trees_common.fxh:2032`).
5. **Wrap diffuse exists in RAGE but not for trees**: `saturate((NdotL + w)/(1+w)²)` (`lighting_common.fxh:370-373`, `:664-670`), only enabled by `VFX/ptfx_sprite.fx:15`. Trees get their "wrapped" look from the normal flip + SSS instead.
6. **Alpha is coverage only** - trees never blend or write alpha (`trees_common.fxh:561-565`). Conventions: `a = convertAlphaToCoverage(AlphaScale * instAlpha * tex.a)` (doubled on SM4+), `discard(a <= AlphaTest)`, plus a soft-SSA dither band `treeAlphaRange = (0.1, 0.75)` and SSTAA 4x coverage.

---

## 1. Where tree shading happens

`trees.fx` is 23 lines: defines `USE_ALPHACLIP_FADE`, includes `trees_common.fxh`. Variants add `USE_NORMAL_MAP` / `USE_SPECULAR` / wind (`trees_normal.fx:12-13`, `trees_normal_spec_wind.fx:12-15`).

The tree PS (`GetFoliageDeferred`, `trees_common.fxh:1947-2040`) fills the G-buffer:

| target | trees_common | content |
|---|---|---|
| col0 | `:2018` | albedo + SSA alpha (`GetDiffuseColour`) |
| col1 | `:2020-2025` | world normal (or 0..1), **`.a = 0` = foliage material bit** |
| col2 | `:2027-2031` | specular intensity/exponent, fresnel, **self-shadow** (`TexCoord0.w = SelfShadowing`, `:1416`) |
| col3 | `:2032-2033` | `TreeDepthness * natural/artificialAmbientScale` (sqrt-packed), **`.a = translucency control`** |

`TreeDepthness = IN.Diffuse.a` (vertex-colour alpha, "amount of darkness/depthness in a tree", `:1415`).

Stencil: `DEFERRED_MATERIAL_TREE = 3` (`common.fxh:512-515`), `DEFERRED_MATERIAL_SPECIALBIT = 16` (`common.fxh:528`) marks the grass sub-case. `DeferredLighting.cpp:2911-2929` sets the foliage pass on `DEFERRED_MATERIAL_TREE|SPECIALBIT`.

The foliage lighting pass is the `scatter` technique (`dir.fxh:521-524`: `BACKLIGHTING_ON, SCATTERING_ON`) plus the plain `backlit` pass (`:507-510`). On PC the prepass exists only on consoles, and grass is routed back to normal lighting inside the PS (`dir.fxh:361-373`):

```
if (useBackLighting) { surfaceInfo = UnPackGBuffer_S0(..., UnpackFoliageBit=true);
    if (surfaceInfo.bIsGrass) { useBackLighting = false; useScattering = false; } }
```
`bIsGrass` = `normalSample.w == 1.0` (`lighting.fxh:2257-2265`).

---

## 2. Back-lighting (the live "wrap" for leaves)

### 2.1 Normal flip

`dir.fxh:96-103` (`directionalCalculateLighting`):

```
if (useBackLighting) {
    b = (dot(N, L) < 0) ? -1 : +1;
    N = N * b;                         // light the "wrong" side as front-facing
    if (!bScatter) backAdj = b;         // scatter pass keeps backAdj = +1
}
```

`N` is not restored in the scatter pass, so the whole subsequent lighting (diffuse, ambient, SSS) sees the flipped normal. In the non-scatter pass it is restored after the tint block (`:171`) and the restore in `GetLightValuesCommon` (`lighting.fxh:1497-1517`) is a no-op (`backAdj` was already applied).

### 2.2 Back-face tint (non-scatter pass only)

`dir.fxh:158-172`:

```
if (!bScatter && useBackLighting && b < 0) {
    t = (SPECULAR && material.skinBlend > 0) ? 0.25 : 0.5;
    tint = lerp(material.diffuseColor.rgb, 1.0, t);   // 0.5*albedo + 0.5
    lightColor *= tint;
    N = b * N;                                       // restore for ambient
}
```

### 2.3 Diffuse N·L

`lighting.fxh:1497-1517` / `lighting_common.fxh:1505`:

```
cosTheta = saturate(dot(N, L));     // N may be flipped by §2.1
diffNdotL = cosTheta;              // no wrap for trees (WRAP_LIGHTING undefined)
lightDiffuse = diffNdotL * Kd;      // lighting.fxh:1541 / :1627
```

Self-shadow multiplies the sun shadow term: `shadowAmount *= material.selfShadow` (`dir.fxh:142-145`), with `selfShadow` = `SelfShadowing` (default **0.8**, `trees_common.fxh:469-476`) via col2.w (`:2030`, `lighting.fxh:2225`).

---

## 3. Subsurface / leaf translucency (the SSS term)

### 3.1 Parameters

`dir.fxh:20-27`:

```
SSS_Params  = deferredLightParams[9]  = (fNormalShift, fShadowDistScaleRaw, fOverScatter, fAmbientScale)
SSS_Params2 = deferredLightParams[10] = (fShadowOffset, ...)
```

### 3.2 Thickness estimate

`dir.fxh:29-46` (`_calculateSSS_distance`):

```
p       = surface.position - fNormalShift * N        // shift behind the leaf
tc      = CascadeShadowsTexCoord(p)                  // cascade shadow space
depth4  = SampleShadowDepth4(tc.xyw)                 // 4-tap shadow depth
d       = abs(tc.z - dot(0.25, depth4)) + fShadowOffset
```

`tc.z` is the receiver's shadow-space depth; the average shadow depth is the nearest occluder behind it. `d` is therefore a **screen-space thickness through the shadow map**.

### 3.3 Transport and final term

`dir.fxh:48-58`, `:60-67`:

```
s          = fShadowFallOff * fShadowDistScale * d        // fShadowDistScale = Raw²
NdotL      = dot(N, L)                                    // N already flipped (§2.1)
E          = max(fOverScatter - NdotL, 0)
transport  = fAmbientAcc * fAmbientScale + exp(-s*s)      // single exponential
L_sss      = E * transport * lightColor * material.diffuseColor.rgb
```

Added to the light in the extra pass, `dir.fxh:338-341`:

```
if (useScattering && surfaceInfo.reflectionIntensity > 0)
    OUT.rgb += calculateSubSurfaceScattering(res, fAmbientAcc, surfaceInfo.reflectionIntensity);
```

The `exp(-s²)` is achromatic; the commented-out iryoku profile (`:50-56`) had per-channel coefficients (`float3(0.233,0.455,0.649)*exp(-s²/0.0064) + ...`). Colour in the live term comes only from `lightColor` and leaf albedo.

### 3.4 ShadowFalloff = translucency control

`trees_common.fxh:2032` packs `Pack2ZeroOneValuesToU8(0.0, ShadowFalloff)`; `lighting.fxh:2306` unpacks it into `specularSkinBlend, reflectionIntensity`. With `a = 0`:

```
packed   v = ShadowFalloff * (0.5 - 1/255) = 0.496 * SF
unpacked b = saturate(2v) = 0.992 * SF      -> reflectionIntensity
specularSkinBlend = 1 - 0 = 1
```

so `fShadowFallOff ≈ ShadowFalloff` (material slider, default **1.0**, `trees_common.fxh:496-503`). `lighting.fxh:106` documents this: *"for trees this is Translucency Control"*. Higher `ShadowFalloff` -> larger `s` -> less transmitted light.

---

## 4. Wrap diffuse (generic RAGE facility, not used by trees)

`lighting_common.fxh:16-20`:

```
#ifdef USE_WRAP_LIGHTING -> WRAP_LIGHTING 1, else 0
```

`lighting_common.fxh:370-373` and `:664-670`, `lighting.fxh:1508-1510`:

```
cosTheta  = saturate(dot(N, L));
diffNdotL = saturate((cosTheta + wrapLigthtingTerm) / ((1 + wrapLigthtingTerm) * (1 + wrapLigthtingTerm)));
specNdotL = cosTheta;
```

Note the denominator is **squared** (`(1+w)²`), not the usual half-lambert `(1+w)`. The only user of `USE_WRAP_LIGHTING` in the whole shader tree is `VFX/ptfx_sprite.fx:15` (`wrapLigthtingTerm` at `:45`). Tree shaders never define it - the canopy's "wrap" comes from §2.1 + §3.

---

## 5. Ambient and canopy depthness

`lighting_common.fxh:406-466`:

```
downMult = max(0, (N.z + ambientDownWrap) / (1 + ambientDownWrap))   // hemisphere
ambient  = ( naturalAmbient(downMult) + gDirectionalAmbientColour * saturate(dot(dirAmbDir, N)) )
           * material.naturalAmbientScale
         + artificialAmbient(downMult) * material.artificialAmbientScale;
ambient *= Kd * material.diffuseColor.rgb;
```

`ambientDownWrap = gLightNaturalAmbient0.w`, `ooOnePlusAmbientDownWrap = gLightNaturalAmbient1.w` (`common.fxh:1004-1005`).

Tree ambient scale round-trip:

```
PS:   col3.xy = sqrt(TreeDepthness * instScale * 0.5)          trees_common.fxh:2032-2033
unpack: surfaceInfo.ambScale = 2 * (col3.x * SSAO)^2           lighting.fxh:2295-2302
        = TreeDepthness * instScale * SSAO^2
material: material.ambScale = surfaceInfo.ambScale^2           lighting_common.fxh:192-193
```

`TreeDepthness` (vertex alpha) is the baked canopy AO; SSAO is folded in at the G-buffer read.

---

## 6. Alpha / cutout conventions

All anchors in `trees_common.fxh` unless noted.

**Parameters** (`:478-503`): `AlphaScale` (default 1.0), `AlphaTest` (default 0.0), `ShadowFalloff` (1.0), `SelfShadowing` (0.8).

**Alpha source** (`:996-1034`): `inst.alpha` = per-instance alpha or `globalAlpha`.

**Coverage conversion** (`:558-582`):

```
convertAlphaToCoverage(a) = a * 2.0        // SM4+ only, else a
```

Comment `:561-565`: *"The alpha for trees is not written, nor is it blended"*.

**Plain cutout** (`GetDiffuseColour`, `:1905-1929`):

```
a = convertAlphaToCoverage(AlphaScale * inst.alpha * tex.a);
discard(a <= AlphaTest);                    // :1923 (low quality: a <= AlphaTest + 0.07, :1921)
```

**Soft SSA band** (`:585-615`, `:2321-2335`): `USE_SOFT_TREE_SSA 1` -> `treeAlphaRange = (0.1, 0.75)`:

```
discard( (a < y && SSAIsOpaquePixelFrac(pos)) || a <= x );     // :2330
a = saturate((a - x) / (y - x) + 1/255);                        // :2332
```

Randomized-dither variant at `:2072-2085` uses `frac(vpos)`-style dithering; `AlphaOnly` debug path remaps at `:2206-2213`.

**SSTAA / MSAA coverage** (`:1804-1896`): 4 taps offset by `ddx/ddy(uv)`, each `step(AlphaTest, convertAlphaToCoverage(a_i))` -> 4-bit coverage, `rageDiscard(all zero)`; console path uses `EvaluateAttributeAtSample` per sample. `coverage` is a G-buffer output (`lighting.fxh:107-121`).

**Fade** (`:2276-2335`): `FadeDiscard(IN.Position, globalFade)` when `ALPHA_CLIP` (from `trees.fx:21 USE_ALPHACLIP_FADE`, `:21-24`).

**Billboards** (`billboard_nobump.fx:161-181`, `:205-211`): PS3 has no alpha test in MRT mode, so a 4x4 `FakeStippleMask` with compare levels `{1,64,128,196}/255` simulates it against `billboard_alphaRef`.

**Two-sided facing** (`:1969-1982`): `fFacing *= -1` on PC; `N *= globalDoubleSidedRendering ? sign(fFacing) : 1`.

**G-buffer alpha is not blend alpha**: col1.a = 0 (material bit), col2.w = self-shadow, col3.a = translucency control. Nothing blends tree alpha.

---

## 7. Comparison to our `TreeAlpha.hlsl`

Ours is a **forward GTA:SA building-pipe PS**, bound only on the Console profile (`treeWind.cpp:119-133`); FF profiles set `alphamul` 0.625 / 1.0 / 4.0 (`treeWind.cpp:139-159`, `treeWind.h:98-108`).

| Axis | RAGE GTA V | ours (`TreeAlpha.hlsl`) |
|---|---|---|
| Pipeline | deferred G-buffer + foliage light pass | forward building PS, Console profile only (`treeWind.cpp:119-133`) |
| Cutout | `a=2*AlphaScale*instAlpha*tex.a`, `discard(a<=AlphaTest)`, SSA dither band, SSTAA coverage (`trees_common.fxh:1804-1929`, `:2321-2335`) | `aOut = tex.a*COLOR0.a*colorScale.x`; `discard` if `saturate(aOut*alphamul) < alphaRef` (`:134-136`); CPU pushes `ref' = clamp(round(ref/alphamul),1,255)` (`treeWind.cpp:243-251`) |
| Alpha output | never written/blended; coverage only (`trees_common.fxh:561-565`) | `aOut` unscaled, no blend (deliberate deviation, header `:28-30`, `:156`) |
| Diffuse N·L | `saturate(dot(N,L))` with two-sided flip (`dir.fxh:96-103`, `lighting.fxh:1505`) | none - vertex prelight only; flatten to luma 0.5, lift 0.15 to white (`:140-146`) |
| Back-light tint | `lerp(albedo,1,0.5)` on back faces (`dir.fxh:158-172`) | none |
| Translucency / SSS | shadow-map thickness, `exp(-s²)`, `ShadowFalloff` control (`dir.fxh:29-67`; `trees_common.fxh:2032`) | none |
| Wrap diffuse | generic `(NdotL+w)/(1+w)²`, sprites only (`lighting_common.fxh:370-373`) | none |
| Ambient | hemisphere `downMult(N.z)` * depthness AO * SSAO (`lighting_common.fxh:406-466`; `lighting.fxh:2298-2302`) | flat floor `saturate(max(vcol, c24.rgb))` (`:147-152`), c24 = floored building ambient (`treeWind.cpp:279-285`) |
| Self-shadow | `SelfShadowing` (0.8) in col2.w -> `shadowAmount *= selfShadow` (`dir.fxh:142-145`) | none |
| Double-sided | facing flips normal (`trees_common.fxh:1969-1982`) | no normal in PS input (`:119-122`) |
| Profile role | artistic alpha + SSS scale per material | FusionFix `alphamul` on alpha and ALPHAREF |

**Reading of the diff:** ours approximates FusionFix's *GTA IV console tree lighting* (flatten/lift/floor), not RAGE's model. It has no lighting vector at all - the canopy look comes from the baked vertex prelight - so RAGE's backlight flip, SSS and depthness AO are all unimplementable without new VS inputs (normal, light dir) and a thickness source. The one convention we share is the "scale alpha, compare against a threshold" gate, and ours keeps the FFP test and the PS clip in agreement by scaling the ref on the CPU instead of the alpha twice.

---

## 8. Candidate matrix

`CE` column from `docs/reports/cryengine-lighting.md` (CE 3.8 source anchors verified there, not re-read in this lane). Effort is for our ps_3_0 forward pipe.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V4-01 | Two-sided back-lighting (normal flip + back-face tint) | `dir.fxh:96-103`, `:158-172`; diffuse `lighting.fxh:1505` | ThinTranslucencyBRDF, leaves `shadeLib.cfi:621-630`, `:649-677` | none; flatten/lift only `TreeAlpha.hlsl:140-146` | **Later** - needs normal + sun dir in the tree PS (5 VS variants write COLOR0/TEXCOORD0 only) | M |
| V4-02 | Leaf SSS transport from shadow thickness | `dir.fxh:29-67`, `:338-341`; control packed `trees_common.fxh:2032` -> `lighting.fxh:2306` | ThinTranslucencyBRDF `shadeLib.cfi:621-630` | none | **Later** - no shadow-map sample in our forward tree path; a fake needs V4-01 plus an alpha-as-thickness guess | L (faithful) / M (fake) |
| V4-03 | Wrap (half-lambert) diffuse | `lighting_common.fxh:370-373`, `:664-670` - sprites only (`ptfx_sprite.fx:15`) | Burley/ThinTranslucency (`cryengine-lighting.md` §1.3) | `Rubber_Vehicle.hlsl:103-104`, `SkinEnhance.hlsl:42-43` only | **Skip for trees** - RAGE itself does not wrap leaves; one line to add once V4-01 provides N·L | S (after V4-01) |
| V4-04 | Canopy depthness AO + hemisphere ambient | `trees_common.fxh:1415`, `:2032-2033`; `lighting.fxh:2298-2302`; `lighting_common.fxh:406-466` | hemisphere sky-light `SkyLightManager.cpp:230-302` (via CE report) | flat ambient floor `TreeAlpha.hlsl:147-152` | **Later** - vertex alpha is already the cutout source in our meshes, so depthness needs a new channel or a texture-luma proxy; hemisphere needs N.z | M |
| V4-05 | Soft cutout (SSA dither band / alpha-to-coverage) | `trees_common.fxh:2321-2335`, `:585-615`; SSTAA `:1804-1896`; stipple `billboard_nobump.fx:161-181` | cutout via alpha test (no leaf-specific anchor in this lane) | binary `discard` `TreeAlpha.hlsl:135-136` + FFP test | **Try** - pure PS change (VPOS + 4x4 stipple, remap a between x,y); no MSAA needed; matches RAGE's `treeAlphaRange` convention | S |

---

## 9. Caveats / corrections

- `docs/reports/cryengine-lighting.md` cites `RageLighting.hlsl:462-477` for RAGE back-lighting. That is the GTA IV-era model; the live GTA V implementation is `GS/Lighting/Lights/dir.fxh` §2-3 above. Same idea (back-face tint), different code.
- `_USE_PER_PIXEPL_TRANSLUCENCY 0` (`trees_common.fxh:632`) means any report quoting `translucency = saturate(a*2-1)` as live tree behaviour is wrong - it is compiled out on all platforms here.
- `GetDiffuseAlphaCoverage` only exists under `SSTAA` (`trees_common.fxh:1802-1899`); the default PC path is the plain cutout / SSA dither.
- The wrap denominator is squared (`(1+w)²`): do not copy it as half-lambert without checking against `lighting_common.fxh:372`.
- The SSS `E` term is evaluated with the **flipped** normal in the scatter pass (flip is not restored, `dir.fxh:96-103` + `:191`), so it peaks at grazing angles rather than strictly behind the leaf. Do not port the iryoku formula assuming an unflipped normal.
