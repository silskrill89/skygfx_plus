# RAGE adoption brief - the top 5 not-yet-landed items

Scope: implementation brief for the RAGE layer of `docs/plans/upgrade-ladder.md` §2.3.
Read with `rage-parity-matrix.md` (the routing map) and the per-topic `rage-*.md`
reports. This document lands no code; each item below is one lane.

## 0. Selection and dedupe

Rubric, applied in order:

1. The item is RAGE-owned in the ladder - not `MERGE`'d into a CE/AT row.
2. Its RAGE anchor is verified in real source (`[V]`, `[V-RAGE]`, `[V-V]`,
   `[V-IV]`, `[V-SRC]`), not `[U]`.
3. SM3.0 / D3D9-feasible with no new asset, render target or pass.
4. Effort `S` or smaller on the ladder's scale.
5. No pending prerequisite owned by another lane.

Ties break on the owning report's own rank.

### Already landed - do not re-port

| Ladder rows | Item | Where it is now |
|---|---|---|
| R-01-R-05 | Filmic T1 + toe + white-point normalisation, exposure target, grade-before-gamma / sRGB, highlight desat, history-mean adaptation | Tonemap lane landed per this dispatch (`TonemapPass.hlsl`, `LuminanceAdapt.hlsl`) |
| R-40-R-46 | `RageLighting.hlsl` port and its deviation fixes | `shaders/include/gta5/RageLighting.hlsl` (landed per this dispatch) |
| R-47, R-48 | CSM stack | Shadow model covered by this dispatch; its prerequisites are CE-41-CE-43 and the U4 stack is outside this brief |
| R-06 | Gloss-driven environment mip | Landed in source: `shaders/ps/VehiclePBR_Modern.hlsl:574-581` (`envLod = (1-gloss)*MAX_ENV_LOD`, `tex2Dlod` at `:581`) |
| R-28, R-29 | Tangent frame, 2-channel normal reconstruct, parallax-corrected reflection | Landed: `shaders/include/rage_helpers.hlsli:43` (`PBR_ComputeTangentFrame`), `:88` (`PBR_ReconstructNormal2Ch`), `:117` (`PBR_ReflectParallax`) |
| R-30 (half) | Roughness-aware env weight | Helper exists: `shaders/include/env.hlsli:194` (`PBR_ReflLobeWeight`, the exact `saturate(specExp/563)` shape). No consumer yet - item 2 below consumes it, no new helper |
| radiosity bundle | RAGE-SS weighting, AO-gated indirect, solid-angle mask | `docs/plans/radiosity-rollout.md` (M2/M4 partial, per the ladder status note) |

That is **17 ladder rows dropped as already landed or out of scope** (R-01-R-06,
R-28, R-29, R-40-R-48), plus the radiosity bundle.

### The 5 selected

| # | ID | Item | Effort | Target | Owner report |
|---|---|---|---|---|---|
| 1 | R-22 | Mie sun lobe + non-additive sky | S | `shaders/ps/DynamicSky.hlsl` | `rage-sky-atmosphere.md` §4 #1 |
| 2 | R-11 | Ambient-scaled reflection + exponent softening (consumes R-30's helper) | XS | `shaders/ps/VehiclePBR_Modern.hlsl` | `rage-source-vehicles.md` §3 #8; `rage-megashader-helpers.md` §3 #4 |
| 3 | R-14 | `reflNormalDamp` reaches the water shader | XS | `shaders/ps/Water_Parallax.hlsl`, `src/render/water_upload.cpp` | `rage-source-water.md` Top 10 #2 |
| 4 | R-10 | Wide second specular lobe | S | `shaders/ps/VehiclePBR_Modern.hlsl` | `rage-source-vehicles.md` §3 #7 |
| 5 | R-31 | Filtered abs + octave-fade fBm | S | `shaders/include/Noise.hlsl` | `rage-megashader-helpers.md` §3 #6, §4.7 |

**Item count: 5.**

---

## 1. R-22 - Mie sun lobe + non-additive sky

### What it changes

The sun is currently a screen-space radial glow, `exp(-sunDist*6)` plus a smoothstep
disc (`DynamicSky.hlsl:165-172`). It has no angular dependence on the sun direction
and it only adds. RAGE evaluates a Cornette-Shanks phase lobe from the angle between
the view ray and the sun, then composites the sky **non-additively**: the sky is
darkened by the inverse of the lobe before the sun colour is added. That is the bright
halo with the dark rim GTA V shows around the sun.

### Exact formula / anchor

`sky_system.fx:537-551` (`calcSunData`), `:874-877` (non-additive composite):

```
cosTheta = dot(viewDir, -sunDir)
phase    = (1 + cosTheta^2) / (miePhaseSqrPlusOne - miePhaseTimesTwo*cosTheta)^1.5
           * mieConstantTimesScatter
sunCol   = sunColorHdr * saturate(phase) * mieIntensityMult
invAlpha = saturate(1 - phase)          // sky darkening, not alpha
skyColor = skyColor * invAlpha + sunCol
```

The constants are packed on the CPU (`SkySettings.cpp:406-412`):

```
g            = -0.49 - miePhase/2
sunConstants = { 2g, g^2+1, (mieScatter/1000) * 1.5*(1-g^2)/(2+g^2), mieIntensityMult }
```

`g` is negative (forward scatter toward the sun); the third term is the
Henyey-Greenstein normalisation `phaseK = 3(1-g^2)/(2(2+g^2))` folded with the scatter
scale. For the first cut `g = -0.75` and `phaseK = 1` are acceptable constants; both
belong in c9.x/c9.y so they stay tunable without a recompile.

### View direction (prerequisite, inside this item)

The capture's v axis is `sin(elevation)` (`DynamicSky.hlsl:124-138`) and consumers
read elevation only, so u is free. Choose u = azimuth and reconstruct per pixel:

```
float  z   = uv.y * 2.0 - 1.0;
float  r   = sqrt(saturate(1.0 - z*z));
float  az  = uv.x * 6.2831853;
float3 viewDir = float3(r*cos(az), r*sin(az), z);
```

The sun/moon placement must use the same parameterisation
(`azSun = atan2(sunDir.y, sunDir.x)`, `zSun = sunDir.z`), replacing the current
`sunUV = (sunDir.x*0.5+0.5, sunDir.z*0.5+0.5)` proxy. Do not mix the two.

### Target file and function

`shaders/ps/DynamicSky.hlsl`, `main()` - replace the sun block at `:160-172`; add the
Mie constants to the header at `:7-27` (c9-c10 are free; c0-c8 are used).

### Slot / register budget

- No new samplers (the pass binds none, `:17-18`).
- Two new constants in a pass that has c0-c8 used: **c9, c10** - no PBR register impact.
- ~25-35 ps_3_0 ALU for `normalize`, the phase, its `pow 1.5` and the two composites.

### Proof required

1. `fxc /Fc` slot count before/after, pasted into the lane report.
2. Numeric sweep of `cosTheta` in [-1, 1] against the reference phase formula
   (max error <= 1/255), with `g` fixed.
3. Captures at four camera yaws: the disc is round, no smear, no discontinuity at
   the u seam.
4. Before/after sky capture at noon and sunset.
5. The `skyFloor` invariant (`:144-154`) still holds: no branch can output black.

### Risk

Medium. The azimuth convention is new; a later R-23 (view-direction gradient) must
reuse it or be redone. The disc moves (atan2 vs the `sunDir.x` proxy), so keep the old
glow selectable by an INI key for A/B. Banding will be exposed once the lobe is
smooth - R-24 (HDR target + dither) is the follow-up, not part of this item.

### Acceptance

With the key on, the lobe matches the reference phase within 1/255 across
`cosTheta`, the sky darkens at the sun rim, and the disc is round at four yaws.

---

## 2. R-11 - Ambient-scaled reflection and exponent softening

### What it changes

The environment reflection is added at full radiance regardless of how rough the
surface is or how dark the ambient is. RAGE scales the reflection by the ambient
level and normalises its lobe between irradiance (`1/PI`) and radiance (`1`) by the
specular exponent. The effect: matte paint stops mirroring the sky, and reflections
stop glowing in shadow.

The exact formula already exists in our tree as a helper with no consumer:
`PBR_ReflLobeWeight` (`shaders/include/env.hlsli:194-199`). This item is the consumer
plus the ambient scale, **not** a new helper.

### Exact formula / anchor

`lighting_common.fxh:494-501`:

```
refl *= max(naturalAmbientScale, artificialAmbientScale)   // :494-495
refl  = lerp(refl/PI, refl, saturate(specExp/563))          // :498-501
```

Our ambient scales are material scalars in RAGE; the equivalents here are the
ambient level (`ambientColor`, PS c24) and the captured sky (`skyFill`):

```hlsl
float ambScale = max(Luma(ambientColor.rgb), Luma(skyFill));
envCol *= max(ambScale, 1e-3);                    // :494-495
envCol *= PBR_ReflLobeWeight(1.0 - glossiness);   // :498-501, helper remaps exp->roughness
```

`PBR_ReflLobeWeight` derives `specExp = 2/alpha^2 - 2` from roughness
(`env.hlsli:184-191`), so RAGE's Blinn-Phong-specific `563` is already remapped - no
new constant. If captures show the lobe too soft, the calibration knob is
`fxParams.z`, a documented dead component (`VehiclePBR_Modern.hlsl:89-96`), not a new
register.

### Target file and function

`shaders/ps/VehiclePBR_Modern.hlsl`, `main()`: after `envCol` is assembled at `:619`
and the sky tie at `:624`, before `EnvComposite` at `:654`. Vehicle-only first;
`main_building` has no gloss-driven env yet.

### Slot / register budget

- ~6-8 ps_3_0 slots: one 3-dot luma, one `max`, one `mul`, plus the helper's lerp.
- No new constants: c24 (`ambientColor`), c22.x (`glossiness`), helper ALU.
- The shader is already 1110-1247 slots: if the delta crosses the budget, fold the
  ambient scale into the existing `reflTint` multiply (one mul saved).

### Proof required

1. `fxc /Fc` delta for `main`.
2. A/B captures on the test car in direct sun vs full shadow: the reflection dims
   in shadow without shifting hue.
3. Gloss sweep 0 / 0.5 / 1 at a fixed camera: rough paint loses the mirror.
4. Energy check: at gloss 1 and `ambScale` 1 the output is bit-identical.

### Risk

Low. Night ambient luma is small, so chrome can go dark - the `1e-3` floor is the
guard; if it is still too dark, floor at a fraction of the day level rather than
dropping the scale. `PBR_ReflLobeWeight` is shared: adding a consumer must not change
the helper itself.

### Acceptance

Matte paint (gloss 0) loses the mirror reflection, gloss 1 is bit-identical, and
reflections dim in shadow without changing hue.

---

## 3. R-14 - `reflNormalDamp` reaches the water shader

### What it changes

The water reflection normal is lerped toward flat by a per-style profile value. The
value exists on the CPU and is even exposed as a menu override, but the shader uses a
hardcoded `#define`, so the field and the override are dead. Wiring it makes
`WATER_FIELD_REFL_NORMAL_DAMP` live for the V / GTA5 styles.

### Exact formula / anchor

`water_common.fxh:965`:

```
reflectionNormal = lerp(N, float3(0,0,1), reflNormalDamp)
```

Ours: `#define WATER_REFL_DAMP_V (5.0/6.0)` at `Water_Parallax.hlsl:632`; the profile
field is `WaterProfile::reflNormalDamp` (`waterPipe.h:94`), defaults V/GTA5 = 5/6
(`water_profile.cpp:216`, `:257`), IV = 0 (`:180`).

### Target file and function

- `src/render/water_upload.cpp`: hoist the effective-profile resolution
  (`WaterProfile eff = WaterProfileForStyleExt(style); if(config) eff =
  ApplyWaterOverrides(...)`, currently `:624-625`) above the c18 upload
  (`:597-608`) and write `waterFx3[1] = eff.reflNormalDamp`. c18.y is documented
  "reserved" at `:597` today.
- `shaders/ps/Water_Parallax.hlsl`: c18 is already declared (`:163`). Replace
  `WATER_REFL_DAMP_V` with `waterFxParams3.y` at the V and GTA5 call sites
  (`:1513`, `:1704-1705`). `main_iv` passes `0.0` (`:1378`) and the IV profile is 0 -
  leave it unless its profile changes.

### Slot / register budget

Zero new registers (c18.y is already uploaded), zero new samplers, +1-2 slots for
the uniform read. The c19-c22 pack is untouched.

### Proof required

1. Shader capture with damp 0 vs 5/6 at a fixed water camera, glancing and normal
   incidence.
2. Every style's default output is bit-identical (the upload reproduces today's
   literals).
3. A grep receipt that `WATER_REFL_DAMP_V` is gone from the wired call sites.

### Risk

Low. `eff` is resolved per draw after c18 today; hoisting it must not change the
c19-c22 values (assert the same resolved struct). If the IV entry is wired too it
still reads 0 at its default, so no visual change.

### Acceptance

Setting `WATER_FIELD_REFL_NORMAL_DAMP` to 0 or 5/6 visibly changes the water
reflection normal, while every style default is bit-identical.

---

## 4. R-10 - Wide second specular lobe

### What it changes

RAGE's paint adds a second, broad specular highlight - the closest thing it has to a
clearcoat sheen. Ours has a GGX clearcoat but no wide lobe, so the highlight is tight
everywhere. The RAGE lobe is a `pow(NdotH, 15)` term at intensity 0.75 added straight
to the paint colour, with **no NdotL and no Fresnel**.

### Exact formula / anchor

`vehicle_common.fxh:3587-3618` (forward), `:3826-3869`, `:4470-4514` (deferred):

```
spec2Factor    = 15.0
spec2Intensity = 0.75
_spec2Intensity = spec2Intensity * secondSpecIntScale * baseColor.r * specMap.xyz
_spec2Factor   *= specMap.w
spec2LightDir  = lerp(gDirectionalLight, float3(0,0,-1), specular2Color_DirLerp.a)
spec2Color     = GetSpecular2Color(N, spec2LightDir)
secondSpecular = spec2Color * _spec2Intensity * pow(NdotH, _spec2Factor)
diffuseColor  += secondSpecular
```

Port without a spec map (`specMap.w -> 1`, `secondSpecIntScale` folded into the
knob, `spec2Color` = sun colour):

```hlsl
float3 H2 = HalfVecSafe(V, L);
float  s2 = pow(saturate(dot(N, H2)), 15.0) * 0.75 * baseColor.r * lB2 * fxParams.z;
layer2 += sunContrib * s2;
```

`fxParams.z` is a dead component (`VehiclePBR_Modern.hlsl:89-96`), so the intensity
is tunable with no new register - but the CPU uploader must start writing it
(`vehiclePipe.cpp`, `RwD3D9SetPixelShaderConstant(1, ...)` at `:2351`).

### Target file and function

`shaders/ps/VehiclePBR_Modern.hlsl`, `main()` after the env block (`:654-667`),
beside the mobile glint (`:664-667`). Not `main_mobileVehicle` - it has its own glint
at `:656-666` already.

### Slot / register budget

- ~8-10 ps_3_0 slots: one `pow`, two muls, one mad (the half-vector normalize can
  share the GGX sun lobe's `H` at `:686` if hoisted).
- No new constants: c1.z repurposed, c22.x gloss, c12 sun.
- Gate behind a new INI key, default off.

### Proof required

1. `fxc /Fc` delta for all 7 entry points (only `main` should change).
2. A/B on the test car: day, night, back-lit.
3. The dark-side capture must be judged, not just looked at.
4. Energy check on the sun-facing side.

### Risk

Medium. RAGE adds it without NdotL or Fresnel, so it gains energy and can brighten
faces pointing away from the sun. If the dark-side capture fails, multiply by
`saturate(NdotL_sun)` (a documented deviation) rather than dropping the lobe. The
`baseColor.r` factor couples it to paint hue: a white car will be much stronger than a
black one, exactly as in RAGE.

### Acceptance

With the key on, the broad highlight is visible on sun-facing paint, the shader stays
inside its ps_3_0 budget, and the key off is bit-identical.

---

## 5. R-31 - Filtered abs + octave-fade fBm

### What it changes

Our procedural noise is unfiltered: an octave keeps full amplitude however small its
footprint is on screen, so distant clouds and water detail shimmer. RAGE's noise
library is band-limited - an analytic box-filtered `|x|` and a per-octave fade once
the footprint exceeds ~0.2 px.

### Exact formula / anchor

`noise.fxh:101-106`:

```
F(t) = sin(t) * 0.5 * t * t
boxAvg(|x|) ~= (F(x + dx/2) - F(x - dx/2)) / dx
```

Octave fade, `noise.fxh:42` (`filteredsnoise2D`):

```
value *= 1 - smoothstep(0.2, 0.75, width)
```

`turbulence2D` (`:117`) sums `filteredabs` over octaves.

### Target file and function

`shaders/include/Noise.hlsl`:

- add `NoiseFilteredAbs(float x, float dx)` next to the hash/lattice block;
- add `NoiseFbm3Filtered(float2 uv, float baseScale, float footprint)` beside
  `NoiseFbm3` (`:116-123`), fading the 3.17x / 9.41x taps by
  `1 - smoothstep(0.2, 0.75, footprint * octaveScale)`.

Keep `NoiseFbm3` unchanged so existing callers stay bit-identical. First consumer:
`shaders/ps/CloudsPS.hlsl:203` (`NoiseFbm3(uv, bodyScale)`), passing the screen-space
UV derivative (`ddx/ddy` is legal in ps_3_0 outside varying flow control). Note
`DynamicSky.hlsl` does **not** include Noise.hlsl (it carries its own `noise3d`), so
it cannot be the first consumer.

### Slot / register budget

No new constants or samplers. ~6-10 ALU per filtered octave: one `sincos`, two mad,
one div. The 3-tap fetch count is unchanged.

### Proof required

1. Near-field bit-identical capture (footprint 0 => fade 1).
2. A shimmer metric on a fixed camera pan (frame-to-frame luma variance in a distant
   cloud region) must drop at equal tap count.
3. `fxc /Fc` delta.
4. The `sin`-based approximation checked against a supersampled reference of the same
   noise field - the report (§4.7) already says this is a heuristic, not the exact
   integral.

### Risk

Low-medium. `sin` on a large argument loses precision in ps_3_0; clamp `dx` before
use. If the fade is too aggressive, mid-distance clouds lose detail - the smoothstep
window is the tuning constant. `NoiseFbm3` is shared: do not change its signature.

### Acceptance

With the filtered path on, distant cloud shimmer measurably drops while the
near-field capture is bit-identical.

---

## 6. Lane order and file ownership

- Items 1, 3 and 5 touch disjoint files (`DynamicSky.hlsl`;
  `Water_Parallax.hlsl` + `water_upload.cpp`; `Noise.hlsl` + `CloudsPS.hlsl`) and can
  run in parallel.
- Items 2 and 4 both edit `VehiclePBR_Modern.hlsl` - serialise them (item 2 first:
  it needs no CPU upload change; item 4 touches `vehiclePipe.cpp` too).
- Item 2 consumes `PBR_ReflLobeWeight`; do not edit the helper.
- Item 1 establishes the sky azimuth convention; R-23 and R-24 must reuse it.
- Every item keeps its own INI key, default off, per the ladder's legacy guarantee
  (`upgrade-ladder.md` §5).

---

Fix type: docs | Duration: 13:19-13:32 UTC | Files: docs/reports/rage-adoption-brief.md
