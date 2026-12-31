# Reflections analysis: state, defects, target

Consolidates every reflection source in the mod, the defects seen in captures, and the
target composition. Written 2026-12-20.

Sources folded: `docs/artifacts/intro-pbr-analysis.md`, `intro-materials-analysis.md`,
`intro-water-analysis.md`, `docs/plans/vehicle-parity-deltas.md`,
`docs/plans/water-refs.md`, `docs/plans/dx9-sm30-limits.md`,
`docs/plans/reflections-glass-30-lane.md`, `docs/artifacts/screenshot-catalog-diff.md`,
plus the tree at `b7396c4` + working-tree changes.

Marks used throughout: **[V]** verified in the tree at the cited line ·
**[R]** reconstructed from in-tree comments / git history, not from a capture ·
**[P]** proposed design, no tree symbol · **[?]** unverifiable with what is in the repo.

Capture basis: 33-frame intro batch (2026-12-20 19:24:05-19:27:29) and the 801-frame
screenshot set for water. Runtime config at capture (from `intro-materials-analysis.md:12-15`
and `intro-water-analysis.md:16-21`): `pipeline=PBR`, `buildingPipe=PBR`,
`vehiclePipe=Modern`, `colorFilter=Modern`, `waterStyle=V`, `waterQuality=3`,
`waterReflectionMix=0.319` (default is 0.7), `waterNormalStrength=1.566`.

---

## 1. Earlier (specular only) vs now (env / IBL / mirror / water enabled)

**There is no capture in the repo labelled "before".** The earlier column below is
reconstructed from in-tree comments, git commit titles and the deltas doc; it is not
screenshot evidence. The "now" column is what the tree and the 19:24 batch show.

| Facet | Earlier | Now | Evidence | Conf |
|---|---|---|---|---|
| Building PBR env | PBR building callback had **no env branch**: env-mapped materials rendered flat (diffuse + sun spec only) | s1 = MatFX env texture, F-gated additive; s3 = IBL sky lerp for non-env materials; `c47` gate | shader comment `VehiclePBR_Modern.hlsl:938-945`; code `buildingPipe.cpp:2588-2642`, shader `:961-997` **[V]** | high |
| Vehicle env source | `layer2 = lerp(body, envTerm, kr)` against an **empty** reflection texture → paint darkened by `kr`, no environment | env → IBL → sky fallback chain, content mask, reflection mask, coverage mode | shader `:484-502` (comment says "single biggest reason Modern read darker than Mobile"), `:495-511` **[V]** | high |
| Vehicle paint gloss | `fxParams.shininess` non-zero only for MatFX env-flagged materials → most paint had shininess 0 → reflections invisible | shininess derived from paint glossiness | `docs/superpowers/plans/2026-09-08-vehicle-reflection-fix.md:9,40`; commit `6be76d4` **[R]** | med |
| IBL / dynamic sky | Flat blue IBL wash; no hemisphere ambient | `g_iblTex` quarter-res sky capture; multiplicative `SkyHemisphereTint` on both vehicle and building paths | commits `01204d7` ("remove flat blue IBL wash"), `ca922ef`; `postfx.cpp:7033-7083`, shader `:158-171,927-929` **[V]** | high |
| Mirror (CMirrors planar) | Game's fullscreen mirror blit | Our composite overdraw through `Mirror_Composite.ps` hooked at `0x53EABA` | `mirrorPass.h:3-27`, `mirrorPass.cpp:77-88`, `main.cpp:2966-2970`, `resource.h:137-142` **[V]**; working-tree only (`git status: ?? mirrorPass.cpp/.h`) | high |
| Water | Analytic timecycle sky tint × fresnel (classic SA formula) | **Still analytic** `SkyReflection()` tint lerp; real RTs added only for refraction/depth copies. Presets V/IV changed lobe constants | `Water_Parallax.hlsl:484-492,1418-1439`; `waterPipe.cpp:1723-1727,1829-1840`; `water-refs.md:45`; `waterPipe.cpp:87-120,547` **[V]** | high |
| Glass | Low env strength (0.15-0.45), no IBL sky mix | env strength 1.05-1.60, IBL sky mix, perspective-projected env UV | deltas `vehicle-parity-deltas.md:10`; `Glass_Vehicle.hlsl:68-112,174-175`; commit `24d911a` **[V]** | med |
| Env capture content | Deltas doc: no sky dome, 60 m far plane kept | Sky dome drawn into the capture; far plane restored before the sky draw; world radius `60 × envMapFarClipMult` (120 m at ULTRA) | deltas `:12` says L40 DONE; code `envmap.cpp:1278,1351-1373` **[V]** | high |
| Reflection knobs | Absent | `bldEnvReflect=1`, `bldSkyReflect=0.15`, `vehEnvFallback=1`, `vehEnvStrengthMode=1`, `vehEnvMask=1` | `main.cpp:3620-3625,3971-3977`; `git log -S` attributes them to `b7396c4` **[V]** | high |

Bottom line: "earlier" was a lit diffuse base plus a sun GGX lobe, with env-mapped
surfaces flat on the building path and a darkening no-op env lerp on the vehicle path.
"Now" adds a perspective env render, a quarter-res IBL sky capture, a planar mirror
composite, and a water preset system. Water is the exception: it never left the analytic
tint model described in `water-refs.md:45`.

---

## 2. Full reflection inventory

### A. Vehicle environment render (the perspective env map)

| Item | Detail | Evidence |
|---|---|---|
| Producer | `RenderSphereReflections()` → `RenderSphereReflectionsSwappedSpan()`: swaps the main camera raster/Z to `envFB`, renders the world list + sky dome, restores | `envmap.cpp:1215-1444,1477-1606` **[V]** |
| Target | Single square 2D `rwRASTERTYPECAMERATEXTURE` `envFB` (`envMapSize²`; 512 at ULTRA, not a cubemap) + Z buffer | `envmap.cpp:155,178-179`; `main.cpp:3549` **[V]** |
| Capture radius | `sphereRadius = 60.0f * envMapFarClipMult` (120 m at ULTRA), fog at 0.75× | `envmap.cpp:1278,1311-1312,1377-1378` **[V]** |
| Cadence | At most every `ENVMAP_UPDATE_INTERVAL` invocations; invalidates on first render, raster/size/pipe change, teleport | `envmap.cpp:1525-1544` **[V]** |
| Consumer gate | Only when building pipe is up AND (`CAR_MOBILE`, or `CAR_ENV`/`CAR_MODERN` with a neo car) | `envmap.cpp:1484-1486` **[V]** |
| Texture / register | `reflectionTex` → `s1` (`envMapTex`) | `vehiclePipe.cpp:3370`, shader `:23` **[V]** |
| Consumers | `main()` env block `:436-577`; `main_normMapVehicle` `:773-791`; `main_ps2EnvSpecFx` `:701-703`; `main_specCarFx`; `main_mobileVehicle`; `Glass_Vehicle.hlsl:88` | **[V]** |
| UV transform | Car env frames `Env1Xform` / `Env2Xform` (MatFX scale/offset, camera-derived) | `vehiclePipe.cpp:577-662,664-685` **[V]** |
| Modulators | `maskTex` s2 (reflection mask), `CarPipe::reflectionMask` | shader `:24,481-482`; `vehiclePipe.cpp:3373` **[V]** |

### B. IBL / dynamic-sky capture

| Item | Detail | Evidence |
|---|---|---|
| Producer | `GetIBLTexture()` + `RenderIBLBuffer`: quarter-res sky/cloud ambient RT (e.g. 512×256 for a 2048×1024 cam raster) | `postfx.cpp:7033-7083`, `:726` comment **[V]** |
| Texture | `g_iblTex` (`IDirect3DTexture9*`, A8R8G8B8), `g_iblSurf` | `postfx.cpp:5603-5604` **[V]** |
| Register | `s3` (`iblTex`) | shader `:25`; `Glass_Vehicle.hlsl:26` **[V]** |
| Vehicle binds | `s3`, CLAMP/LINEAR, cleared indoors and during sphere capture | `vehiclePipe.cpp:2957-2958,3125-3126,3409-3414` **[V]** |
| Building bind | `s3` raw D3D texture | `buildingPipe.cpp:2352-2355` **[V]** |
| Sampling convention | Elevation only: `SkySample(v) = tex2D(iblTex, float2(0.5, v))`; azimuth ignored so the sun disc cannot smear | shader `:128-130` **[V]** |
| Consumers | `SkyHemisphereTint` ambient tint (vehicle + building), vehicle sky-lift, glass sky mix, rubber sky-lift, building sky reflection | shader `:158-171,422-424,504-511,927-929,983-996,1036`; glass `:89-112` **[V]** |
| Indoor policy | `s3` set to NULL indoors; `c46.y` availability flag 0 | `vehiclePipe.cpp:3406-3410`; deltas `:16` **[V]** |

### C. Mirror (planar, game-owned)

| Item | Detail | Evidence |
|---|---|---|
| Producer | Game `CMirrors`: `pBuffer` (0xC7C71C), 1024×512 or 512×256 by FX quality; `TypeOfMirror` (0xC7C724), `bFudgeNow` (0xC7C72A) | `mirrorPass.cpp:77-88`; globals also in `envmap.cpp:982-983` **[V]** |
| Our contribution | Overdraw the game's fullscreen blit quad through `Mirror_Composite.ps`, fetching `pBuffer` per pixel from fragment NDC | `mirrorPass.h:3-27` **[V]** |
| Hook | `CMirrors::RenderMirrorBuffer` at `0x53EABA`, installed by `mirrorPass_init()` | `main.cpp:2966-2970`; `mirrorPass.h:8` **[V]** |
| Shader / resource | `shaders/ps/Mirror_Composite.hlsl` → `IDR_MIRROR_COMPOSITE` 277 | `resource.h:137-142` **[V]** |
| Gating | 8-track gate read from `MirrorFlags` (0xC7C618); falls through to the game path otherwise | `mirrorPass.h:19-21`; `mirrorPass.cpp:81-83,90-91` **[V]** |

### D. Water

| Item | Detail | Evidence |
|---|---|---|
| Reflection texture | **None.** No env, IBL or planar reflection sampler in the water shader; samplers are s0 scene copy, s1 detail, s2 depth, s4 foam | `Water_Parallax.hlsl:131-134` **[V]** |
| Analytic reflection | `SkyReflection()` = lerp(skyBot, skyTop, R.z), underwater tint, horizon convergence. No clouds, no sun disc, no scene geometry | `Water_Parallax.hlsl:484-492` **[V]** |
| Reflection weighting | `reflN = lerp(N, flatN, 5/6)`, `reflAmt = max(V-bias, Schlick) * c1.w`, then `* c16.w` | `Water_Parallax.hlsl:1418-1432` **[V]** |
| Sun glint | `WaterSunSpec(NdotH, distFactor)` with V preset power 1118 and intensity 0.3× | `Water_Parallax.hlsl:1439`; `waterPipe.cpp:1723-1727` **[V]** |
| CPU constants | c1 = (normalStrength, tileScale, fresnelPower, reflectionStrength); c9/c10 = sky top/bottom; c16.w = reflectionMix | `waterPipe.cpp:1743-1746,1798-1799,1829-1840` **[V]** |
| Refraction RTs | Scene colour copy + R32F depth copy (not reflections) | `waterPipe.cpp:87-120,512-547` **[V]** |
| Defaults | `waterReflectionStrength=0.55`, `waterReflectionMix=0.7`; capture ran with mix 0.319 | `main.cpp:4103,4259`; intro-water `:17` **[V]** |

### E. Glass

| Item | Detail | Evidence |
|---|---|---|
| Samplers | s0 tint/glass tex, s1 env map, s3 IBL | `Glass_Vehicle.hlsl:24-26` **[V]** |
| Env projection | View-space reflect vector through camera basis, fold at z<0, perspective UV from c1.xy tanHalfFov | `Glass_Vehicle.hlsl:68-88`; `vehiclePipe.cpp:2938-2941` **[V]** |
| IBL mix | IBL sample gated on content, 8% tint, upward sky blend from c28 | `Glass_Vehicle.hlsl:89-112` **[V]** |
| Strength | `envStrength = lerp(1.05, 1.60, fresnel)`; alpha `lerp(0.28, 0.72, fresnel)` | `Glass_Vehicle.hlsl:174-175,195` **[V]** |
| Bind | s1 `reflectionTex`, s3 `g_iblTex` in the glass branch of the Env cb | `vehiclePipe.cpp:2943-2944,2957-2958` **[V]** |

---

## 3. Defects observed and ranked causes

### 3.1 Mirror ball / grazing env replaces paint (SEVERE)

Captures: `HYtWk3wZ2m`, `Gwqch56BPl`, `Z0bBO6IVaA`, `KtlpPmkCd3`, `FEKNTWIIDG`,
`dt8kLCTZi7`, `7Y8h0v3CSz`, `44kJZx4a69`, `mCrYQfjH1E`, `YpLpGmfsQ0`, `7JlJLKHThS`
(`intro-pbr-analysis.md:29`). Symptom: dark paint erased at grazing, body reads as a
mirror sphere / x-ray.

Ranked causes:

1. **Coverage, not content, is the knob.** `kr = saturate(clearcoatFresnel * (1 + 2*carcolsShine) + 0.05) * lB1` then `kr = saturate(max(kr, metallicness*0.55))` and `kr = saturate(kr * envCoverage * envUsable)` (`VehiclePBR_Modern.hlsl:552-562`). At grazing `clearcoatFresnel → 1` (`:521`), so `kr → 1`: the body term vanishes by construction. The legacy branch `layer2 = lerp(layer1, envTerm, kr)` (`:576`) is exactly the mirror ball; the energy branch `layer1 + capped envAdd` (`:569-574`) is the fix and is selected by `chromeParams.z` (= `vehEnvStrengthMode`, default 1, `vehiclePipe.cpp:2696-2700`). Deltas doc `:8` still lists the lerp as the current state → **row stale vs tree**, but the legacy branch still exists for mode 0.
2. **Cap too high for dark paint.** `envCap = lerp(0.55, 1.5, metallicness)` (`:572`). Paint gets 0.55, but a 0.1-luma paint plus 0.55 env is already 6× the body; on chrome (metallicness≈1) the cap is 1.5, i.e. a full mirror by design.
3. **Specular overdrive on top.** Deltas `:18` lists `specTotal*1.5, rim .18` vs reference `*1.0/.10`. Tree now has `specTotal *= 1.0 * lB2` and `rimLight = ... * 0.10` (`:661-663`) → **row stale vs tree**, resolved or partially resolved.
4. **No roughness breakup on the env.** `paintNoise.y/z` are explicitly "reserved for future reflection breakup" (`:384`); the env is sampled sharp at one UV (`:460-461`).

Discriminator (from deltas `:25`): dark car facing the sun at 75-85° incidence. Mirror ball → cause 1; body transparent → alpha delta #2.

### 3.2 Black quads / black wedges (SEVERE, most frequent)

Captures: MT-A 12 files and MT-B 10 files (`intro-materials-analysis.md:48-49`), plus
the black car hood/roof/glass class MT-C (`:50`).

Ranked causes:

1. **Ambient collapse on the building composite.** `color = baseColor * ibl` (`VehiclePBR_Modern.hlsl:933`): `ibl` is a multiplicative hue ratio centred at 1 (`:158-171`) and can never lift a black. `IN.color` already carries ambient (`:870-875`), so at night/prelight ≈ 0 the product is 0. This is the ranked #1 in `intro-pbr-analysis.md:28`.
2. **Texture-bind dedupe leaving a stale/null texture** on building draws: `[BldDedup] tex_skips=50…64` per frame in the log (`intro-materials-analysis.md:18,48`). A dedupe cache invalidated by a non-PBR draw is the primary suspect.
3. **Sprite/corona quads drawn opaque with the wrong texture** (MT-B), consistent with `[ShadowState] drift=0x400/0x200` and `[CoronaShield] additive drift (forced)` (`intro-materials-analysis.md:21-22,49,122-124`).
4. **Vehicle black panels (MT-C):** env/IBL returning 0 on flat-up faces (`normalBuf=00000000`, glossiness 0.15-0.37, specular 0.04-0.11 in the log, `intro-materials-analysis.md:50`), or paint texture missing. Note `normalBuf` is now intentionally unbound (`vehiclePipe.cpp:3437-3440`), so its 0 is expected, not a cause.
5. **No ambient floor in the shadow term** (`intro-pbr-analysis.md:34`, #7).

### 3.3 Flat plastic paint (SEVERE)

Captures: the car-paint list of 3.1, plus `DSMC8ScNW3` interior (`intro-pbr-analysis.md:36`).
Symptom: no env, no clearcoat lobe, no highlight roll-off.

Ranked causes:

1. **Env capture does not run in the cutscene** if the vehicle pipe fell back to PS2 (`envSampled` gate, `envmap.cpp:1484-1486`) or if cadence reused a stale frame (`:1525-1544`). `intro-pbr-analysis.md:29` names `PreRenderUpdate` (`vehiclePipe.cpp:529-575`) being camera-derived and stale in cutscenes as the suspect.
2. **Low material glossiness** → `σ = 1 - glossiness` is large, `D_GGX` vanishes: glossiness 0.15-0.37 in the log (`intro-materials-analysis.md:50`). `pbrParams.x` is the primary variable (`VehiclePBR_Modern.hlsl:359`).
3. **Shadowed/indoor IBL is NULL by policy** (`vehiclePipe.cpp:3410`), so interiors get no sky term at all.
4. **Glass path is separate and underlit** (deltas `:10`): envStrength is now 1.05-1.60 (`Glass_Vehicle.hlsl:174-175`), but `envMapTex` may be the same missing env.

### 3.4 Milky / stretched windshield (MAJOR)

Capture: `KrbJVcdIFG`, `44kJZx4a69`, `HYtWk3wZ2m` (`intro-materials-analysis.md:53`;
`intro-pbr-analysis.md:32`). Symptom: huge milky white band, no horizon shape.

Ranked causes:

1. **Env UV built from the cutscene camera** (`Env1Xform`/`Env2Xform`, `vehiclePipe.cpp:577-685`) while the env texture is a 512² perspective render with a 120 m world radius: at grazing the projected UV sweeps a large solid region of a low-res, mostly-sky texture.
2. **Env texture content is sky-dominated** at the horizon (sky dome drawn last into the capture, `envmap.cpp:1373`), so a smeared sample reads as a white sheet.
3. **Glass env is additive on top of the tint** with no cap (`Glass_Vehicle.hlsl:175,178`), unlike the body's cap (`:572-574`).

### 3.5 Capped water reflection (SEVERE)

Captures: all water frames; worst at sunrise 574/576 (`intro-water-analysis.md:41-45`).
Symptom: water never shows the sky colour, clouds or the sun disc; matte sheet.

Ranked causes:

1. **There is no real reflection source.** `SkyReflection()` is a timecycle tint lerp (`Water_Parallax.hlsl:484-492`); no env/IBL/mirror texture is bound (samplers `:131-134`). Nothing to sharpen can fix a missing source.
2. **Reflection mix was 0.319 at capture** (vs default 0.7): `reflAmt *= WaterReflMix(1.0)` (`:1432`; `waterPipe.cpp:1829-1840`).
3. **Normal damping** `lerp(N, flatN, 5/6)` (`:1418`) flattens the wave normal the reflection uses.
4. **Needle-shaped sun glint:** V preset `specPow=1118`, `specInt=0.3×0.892`, plus `(1-0.6*distFactor)` (`waterPipe.cpp:1723-1727`; `Water_Parallax.hlsl:1439`).

### 3.6 Cone-shaped blown-out wedge (MAJOR)

Captures: `yrU0bwutGE`, `d9pJB7ltsX`, `qvtvBS82Vz` (`intro-pbr-analysis.md:31`).
White clipped cone by day, blue/violet at night, no texture inside. Suspects, ranked:
(a) an additive light-cone mesh shaded through the PBR building path;
(b) clustered-light specular with near-zero roughness (`VehiclePBR_Modern.hlsl:644-647`);
(c) the building sky/env block (`:961-997`) with `bldSkyReflect`. Discriminate by toggling
`bldEnvReflect` (`c47`) and the cluster pass (`intro-pbr-analysis.md:82`). **[?]** which of the three it is.

### 3.7 Yellow-green hood sheen (MAJOR)

Capture: `FEKNTWIIDG`, `dt8kLCTZi7` (`intro-pbr-analysis.md:33`). Contaminated IBL tint:
`SkyHemisphereTint` ratio (`:158-171`) or the IBL sky face sampled by elevation, plus
`specularTint` c23. Ranked cause: IBL hue ratio applied to a car with a green-yellow sky
face; second: `reflTint` (`:538`).

---

## 4. Target: photoreal composition within SM3.0

### 4.1 Principles

1. **Reflection adds light; it never deletes the body.** `color = body + env*kr` with a
   luma cap, or `F*env + (1-F)*body` with an explicit small F. The legacy replace-lerp
   (`VehiclePBR_Modern.hlsl:576`) is the mirror-ball generator and should be a debug mode only.
2. **Validity gates content, never coverage.** An empty env must set `kr = 0`, not lerp
   toward black (the pattern already in `:500-502`).
3. **Separation of roles:** ENV answers "what is around me" (world, horizon, skyline);
   IBL answers "how bright is the sky overall" (hemisphere); SPEC answers "where is the
   sun/lamp"; MIRROR answers "what is exactly across this plane"; WATER answers "sky +
   scene above the surface".
4. **One tint timeline.** `SkyHemisphereTint` is multiplicative and centred at 1; it may
   tint but never lift. Keep it that way (`:150-171`).
5. **Indoor/night policy is explicit:** neutral IBL or none, with a defined min env.
6. **Everything must fit ps_3_0:** 224 float constants, 16 samplers, 512 guaranteed
   instruction slots, no dynamic constant indexing in the pixel shader, no gradient ops
   in varying flow control (`dx9-sm30-limits.md:9-23,33-37`).

### 4.2 ReflectionProfile (PROPOSED)

`grep -n "ReflectionProfile"` over the tree: **no matches**. This is a design, not an
existing symbol. **[P]**

```cpp
// PROPOSED - no tree symbol.
enum ReflectionSourceBits : uint8_t {
    REFL_SPEC        = 1u << 0,  // sun/6-light/cluster GGX + clearcoat lobe
    REFL_ENV         = 1u << 1,  // perspective env render (reflectionTex, s1)
    REFL_IBL         = 1u << 2,  // dynamic-sky capture (g_iblTex, s3)
    REFL_MIRROR      = 1u << 3,  // CMirrors planar buffer
    REFL_WATER_SKY   = 1u << 4,  // analytic timecycle sky tint
    REFL_WATER_SCENE = 1u << 5   // future SSR / planar scene reflection
};

struct ReflectionProfile {
    uint8_t sources;       // mask of ReflectionSourceBits
    uint8_t composite;     // 0 = legacy replace-lerp (debug), 1 = additive-with-cap
    uint8_t indoorPolicy;  // 0 = sky allowed, 1 = neutral IBL, 2 = env off
    uint8_t maskPolicy;    // 0 = off, 1 = material mask, 2 = mask x content
    float   f0;            // dielectric F0 [0.02..0.08]; glass 0.04, paint 0.04
    float   fresnelGain;   // exponent shaping of the coverage curve
    float   coverage;      // max fraction of body the reflection may cover [0..1]
    float   contentScale;  // source brightness multiplier [0..1]
    float   capLuma;       // additive luma cap: paint 0.55, chrome 1.5
    float   tintMix;       // 0 = neutral, 1 = paint-tinted (metal -> 0)
    float   roughnessBias; // blurs/widens the env lobe
    float   skyWeight;     // IBL sky contribution
    float   nightFloor;    // min source validity under low ambient
};
```

Mapping to real knobs (all exist today): `sources` ↔ `c46.x` layer bits and `c47.x`;
`composite` ↔ `c44.z` (`vehEnvStrengthMode`); `coverage` ↔ `c3.x` (`vehEnvIntensity`);
`capLuma` ↔ the `envCap` in `:572`; `maskPolicy` ↔ `c20.w` (`vehEnvMask`); `skyWeight` ↔
`c20.x` (`pbrIblAmbientWeight`); water mix ↔ `c16.w` (`waterReflectionMix`).

### 4.3 Modes and target look

| Mode | Sources | What it should look like | Anti-reference |
|---|---|---|---|
| `SPEC_ONLY` | SPEC | Paint keeps its colour at every angle; one sun lobe + one tight clearcoat lobe that rolls off; lamps give small round highlights. No world in the paint. | Current flat plastic (`intro-pbr-analysis.md:29`) and mirror ball (`VehiclePBR_Modern.hlsl:576`) |
| `ENV` | ENV (+SPEC) | Paint mirrors the street: horizon line, skyline, lamps; dark paint stays dark, reflection is an addition capped at paint luma. Grazing grows the lobe, not the entire body. | `HYtWk3wZ2m` x-ray body |
| `IBL` | IBL (+SPEC) | Soft sky gradient on upward faces; no horizon detail; indoor = neutral. | Green-yellow hood (`:33`) |
| `ENV_IBL` | ENV + IBL | ENV is the sharp world; IBL only tints and fills when the env sample is empty; sky blend on up-facing normals. | Milky windshield (`:32`) |
| `MIRROR` | MIRROR | Exact planar image, no tint, no cap, only inside mirror zones; everything else falls back to the game path. | Composite distortion (`mirrorPass.h:13-17`) |
| `WATER` | WATER_SKY (+SCENE later) | Sky colour + clouds + sun disc on the surface, fresnel split, wave normals modulating the reflection, capped below chrome. | Matte sheet (`intro-water-analysis.md:38-45`) |
| `GLASS` | ENV + IBL | Dark tinted base; env visible but hue-preserving; grazing alpha rises; no uncapped white band. | Milky band `KrbJVcdIFG` |

### 4.4 SM3.0 budget check

Adding a real water reflection (scene copy already exists as s0; an SSR march or planar
RT would be the cost) must respect: 16 samplers (water uses 4 now, `Water_Parallax.hlsl:131-134`),
224 constants (water c0-c22 used), and no `tex2D` with a temp-register UV inside
varying flow control (`dx9-sm30-limits.md:16-19`). The existing water shader already
documents that rule (`Water_Parallax.hlsl:496-499`). A cubemap `texld` costs 4 slots
(`dx9-sm30-limits.md:18-19`), so an env cube for water is not free.

---

## 5. Open questions for the next capture session

1. **Cutscene env binding:** is `s1`/`s3` bound during the intro cutscene, and did
   `PreRenderUpdate` run? Log the pointers per frame, not per 300 frames.
2. **Env capture gate:** does `envSampled` (`envmap.cpp:1484-1486`) pass in cutscenes, or
   does the vehicle pipe fall back to the PS2 callback (`iCanHasNeoCar == 0`)?
3. **Env cadence:** is the capture skipped during the intro (camera jump invalidation vs
   frozen-world skip, `:1525-1544`)?
4. **Mirror ball discriminator:** dark car facing the sun at 75-85°, `vehEnvStrengthMode=1`
   vs `0`. If the ball persists in mode 1, the cap (`:572`) is the cause, not the lerp.
5. **Blocky mask:** force `paintNoise` (c23) and `maskTex` (s2) to constants one at a time
   (`intro-pbr-analysis.md:81`).
6. **Cone attribution:** toggle `bldEnvReflect` and the clustered-light pass on the same
   frame (`intro-pbr-analysis.md:82`).
7. **Black-wedge attribution:** does disabling `[BldDedup]` change the black polygon count?
   Log the bound texture handle per building draw.
8. **Night ambient floor:** log `IN.color` and `ibl` on a black facade at night
   (`intro-pbr-analysis.md:79`).
9. **Water reflection mix:** confirm the deployed INI value (0.319 in this batch) and
   re-capture at 0.7 and 1.0 to separate mix from missing source.
10. **Water source:** capture with a hypothetical env-bound water path (any debug mode)
    to see whether the blotchy normals are the real problem or the missing sky is.
11. **IBL indoors:** does the garage/tunnel reflect daylight sky? (deltas `:16`, item #9)
12. **Glass env content:** dump the env texture at the glass UV for `KrbJVcdIFG`; is it sky,
    world, or garbage?
13. **Specular tint:** capture with `specularTint` c23 zeroed to isolate the yellow-green sheen.
14. **Mirror pass in the batch:** was `MirrorPass_Composite` active at all in these captures?
    (Log the gate result from `mirrorPass.cpp`.)

---

## Cross-check register

| Claim | Check | Result |
|---|---|---|
| `ReflectionProfile` exists in the tree | `grep -rn ReflectionProfile` | No matches → PROPOSED only |
| Deltas #5: env capture has no sky dome, 60 m far plane kept | `envmap.cpp:1351-1373` | Tree draws `CClouds__RenderSkyPolys()` and restores the far plane; radius is 60×mult. Row resolved (doc says L40 DONE) |
| Deltas #8: env UV `max(R.z,0.05)`, clamp ±1.2, no fold | `VehiclePBR_Modern.hlsl:140-148` | Tree folds at z<0, uses `abs`, clamps ±1. Row stale vs tree; verify in-game |
| Deltas #11: `specTotal*1.5`, rim .18 | `VehiclePBR_Modern.hlsl:661-663` | Tree is `*1.0` and rim 0.10. Row stale vs tree |
| Deltas #1: ours env REPLACES paint at grazing | `VehiclePBR_Modern.hlsl:568-577` | Both modes exist; default `vehEnvStrengthMode=1` selects additive-with-cap. Legacy lerp remains for mode 0. Partially addressed |
| Water has an env/IBL/mirror reflection | `Water_Parallax.hlsl:131-134,484-492` | No reflection texture; analytic tint only |
| Mirror pass is part of the build | `git status` | `?? mirrorPass.cpp/.h` — working-tree addition, not committed |
| `normalBuf=00000000` is a defect | `vehiclePipe.cpp:3437-3440` | Normal buffer is intentionally unbound for PBR; not a cause |
| Memory-bank / Serena memories could be folded | `glob .opencode/memory-bank/*.md`, `.serena/memories/*.md` | No files in this checkout → "memory of the deltas" is limited to the deltas doc |

## Sources folded

- `docs/artifacts/intro-pbr-analysis.md` (PBR shading, car paint, env, cone, wet road)
- `docs/artifacts/intro-materials-analysis.md` (MT-A…MT-K classes, texture/env suspects, log counters)
- `docs/artifacts/intro-water-analysis.md` (water reflection, normals, foam, horizon)
- `docs/artifacts/screenshot-catalog-diff.md` (recurring classes across 7 sessions)
- `docs/plans/vehicle-parity-deltas.md` (#1, #3, #5, #8, #9, #11, discriminators)
- `docs/plans/water-refs.md` (classic water reflection formula, per-style presets)
- `docs/plans/dx9-sm30-limits.md` (register/sampler/instruction limits)
- `docs/plans/reflections-glass-30-lane.md` (lane 8 water, lane 27 lineage diff)
- `docs/superpowers/plans/2026-09-08-vehicle-reflection-fix.md` (shininess source)
- Code: `envmap.cpp`, `postfx.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp`, `waterPipe.cpp`, `mirrorPass.cpp/.h`, `main.cpp`, `skygfx.h`, `resource.h`; shaders `VehiclePBR_Modern.hlsl`, `Glass_Vehicle.hlsl`, `Water_Parallax.hlsl`, `Mirror_Composite.hlsl`.
