# OE5 lane - OpenEmber turbulence profiles mapped onto SM3.0 / Noise.hlsl

READ-ONLY analysis. Target: `C:\Dev\shaisse_hub\skygfx_plus`.

Sources:

- **OpenEmber `docs/TURBULENCE.md`** -
  <https://raw.githubusercontent.com/opencodepers/openember/main/docs/TURBULENCE.md>
  (official repo doc; presets live in `crates/openember-graph/src/turbulence.rs`).
- **`shaders/include/Noise.hlsl`** - the packed-noise/hash toolbox this repo owns.
- **`docs/SM3.0 D3D9 Limits and Restrictions.md`** - slot/constant/sampler limits and
  the FXC warnings that bite.
- Placement vocabulary (`T1` billboard, `T2` layered volume, `T3` raymarch) follows
  `docs/reports/oe-fire-perf.md`, which already measured the three tiers on this project.

All instruction counts below are **estimates** from ALU-counting the primitives in §2.
Nothing here was compiled: this lane writes one file and builds nothing. Re-measure with
`fxc -Fc` (checklist in the SM3.0 doc §6) before gating anything on these numbers.

---

## 1. The nine profiles, as documented

OpenEmber's solver fields per profile. "Turbulence" is the noise-force amplitude,
"Vorticity"/"Confinement" the vorticity-confinement epsilon and the confinement scale,
"Wind" a constant directional bias in m/s, "Noise scale" the feature size in metres,
"Speed" the time scroll and "Octaves" the fBm depth.

| Id | Name | Motion | Turbulence | Vorticity | Confinement | Wind (m/s) | Force strength | Noise scale (m) | Speed | Octaves |
| --- | --- | --- | ---: | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| `calm` | Calm | Still air with the faintest drift | 0.12 | 0.6 | 0.2 | (0, 0, 0) | 0.2 | 0.55 | 0.25 | 1 |
| `wispy_smoke` | Wispy Smoke | Thin curling threads that fold and fade | 0.55 | 1.6 | 0.6 | (0.15, 0.05, 0) | 0.9 | 0.42 | 0.55 | 2 |
| `billowing_fire` | Billowing Fire | Fat rolling billows with a hot core | 1.4 | 2.4 | 1.0 | (0, 0, 0) | 2.0 | 0.38 | 0.8 | 2 |
| `rolling_plume` | Rolling Plume | Large slow sideways lobes | 1.05 | 2.0 | 1.2 | (0.45, 0.1, 0) | 1.5 | 0.50 | 0.45 | 2 |
| `chimney_draft` | Chimney Draft | Steady rising column with light cross wind | 0.85 | 1.2 | 0.5 | (0.5, 0.35, 0) | 1.1 | 0.62 | 0.6 | 2 |
| `storm_gust` | Storm Gust | Hard side wind with sharp eddies and heavy drag | 2.6 | 2.8 | 1.4 | (2.4, 0.2, -0.6) | 3.2 | 0.30 | 1.6 | 3 |
| `vortex_twist` | Vortex Twist | Tight spin around the vertical axis | 1.8 | 3.6 | 2.0 | (0, 0.2, 0) | 2.2 | 0.34 | 1.0 | 2 |
| `ember_storm` | Ember Storm | Fast fine detail and high vorticity | 3.4 | 4.2 | 1.8 | (-0.8, 0.6, 0.9) | 4.5 | 0.24 | 2.2 | 4 |
| `dense_fog_drift` | Dense Fog Drift | Low heavy fog that creeps along the floor | 0.38 | 0.9 | 0.3 | (0.35, -0.05, 0.2) | 0.7 | 0.78 | 0.3 | 2 |

Secondary fields that also differ per profile (documented, not in the table):
`velocity_damping` (0.35 for Dense Fog Drift down to 0 for the fire presets),
`subgrid_strength`/`subgrid_scale` (up to 0.5 at 0.9 cells for Ember Storm), and the
force box `falloff` (0.3 to 0.7). The seed rule is fixed and shared:
`turbulence_seed = 2654435769 XOR seed_offset`, one offset per profile, so a profile is
deterministic and two profiles never share a noise pattern.

---

## 2. The Noise.hlsl toolbox and what each primitive costs

`Noise.hlsl` is backed by **one** packed A8R8G8B8 tile at `s9` (WRAP/LINEAR, no mips):

| Channel | Field | Good for |
|---|---|---|
| `.r` | tileable Perlin fBm | macro body, billows |
| `.g` | tileable Worley F1 | erosion, cauliflower edges |
| `.b` | white-noise hash | per-pixel jitter |
| `.a` | blue noise (Mitchell) | ordered dither, raymarch step jitter |

The ALU hash family is the IGN "hash without sine" (`NoiseHash12`, `Noise.hlsl:71-75`):

```hlsl
float NoiseHash12(float2 p)
{
    float3 magic = float3(0.06711056, 0.00583715, 52.9829189);
    return frac(magic.z * frac(dot(p, magic.xy)));
}
```

Estimated cost per primitive (ps_3_0, FXC June 2010 lowering; TEX = s9 fetches):

| Primitive | TEX | ALU | Why |
|---|---:|---:|---|
| `NoiseHash12` | 0 | ~5 | `dp2` + `mul` + `frc` + `mul` + `frc` |
| `NoiseHash3` | 0 | ~15 | 3 hashes + 2 adds |
| `NoiseLatticeBilinear` | 0 | ~23 | 4 hashes + 3 `lrp` |
| `NoiseValueNoise` | 0 | ~32 | lattice + smoothstep + floor/frac |
| `NoiseFbm3` (3-tap infinite fBm) | 3 | ~8 | `Noise.hlsl:116-123` |
| `NoiseCloudDensity` | 4 | ~12 | `Noise.hlsl:130-137` |
| `NoiseGrain` | 0 | ~18 | 3 hashes + mads |
| one raw `s9` fetch | 1 | 0 | returns **all four** fields at once |

**The central thesis for the GPU paths: fetching beats hashing.** One `s9` fetch costs
1 texture slot and 0 ALU and returns four decorrelated fields; one octave of ALU value
noise costs ~32 ALU for a single field. So on the PS side use the tile for the fBm body
and reserve the hash family for what has no tile UV: per-particle seeds on the CPU,
flicker, and jitter. `NoiseCloudDensity` is also wasteful for what it does - it spends 4
fetches where 2 suffice, because each fetch already carries Perlin **and** Worley:

```hlsl
float n1 = tex2D(uniNoiseTex, uv * s + scroll);      // .r octave 1, .g erosion
float n2 = tex2D(uniNoiseTex, uv * s * 3.17 + off);  // .r octave 2, .b jitter
float body = 0.65 * n1.r + 0.35 * n2.r;
float x    = body - n1.g * erosion;                  // 2 TEX + ~8 ALU
```

`NoiseFbm3` is the other free lunch: three taps at 1x / 3.17x / 9.41x read like a deep
octave stack, so a 3- or 4-octave profile maps to **3 taps, not 4-8** - exactly what
Storm Gust (3 oct) and Ember Storm (4 oct) need.

---

## 3. SM3.0 constraints that shape the mapping

From `docs/SM3.0 D3D9 Limits and Restrictions.md`:

- **512 slots is the only guaranteed budget** (§0.1); the T1 billboard tier is capped at
  120 in `oe-fire-perf.md`, well inside it. A raymarch body must stay ≤ ~260 static (§4.2
  of `oe-fire-perf.md`).
- **Gradient rule (§1):** `tex2D` inside per-pixel-varying flow control is illegal
  (X3553). The march loop must use `tex2Dlod`/`texldl` with an explicit LOD (the `s9`
  tile has no mips, so LOD 0 is the only level) or a constant-bound unrolled loop.
  `Noise.hlsl` stays legal today precisely because every fetch is unconditional
  (`Noise.hlsl:30-35`).
- **No bitwise ops, no integer textures** - hence the frac/dot hash family; there is no
  integer noise on this profile.
- **32 temps, 16 PS samplers, 224 PS constants.** Samplers are not the binding limit;
  slots are.
- **`half` is `float`** - no precision or bandwidth saving from `half`.

Consequence for the three placements:

| Path | Budget | What a profile's fields can actually do |
|---|---|---|
| Billboard PS (T1) | ≤120 slots total | fBm body + 1 warp + ramp; no true curl (4x field cost), no vorticity field |
| Volume raymarch (T3) | ~180-260 static, 16-32 steps | 1-2 fetches per step; pseudo-3D via per-slice UV offset; vorticity only pre-baked |
| CPU solver | O(particles), no PS budget | true curl, true vorticity confinement, sub-stepped advection - all affordable |

---

## 4. Field → approximation vocabulary

What each OpenEmber field becomes in each path:

| Field | Billboard PS | Raymarch step | CPU solver |
|---|---|---|---|
| Turbulence | fBm amplitude / threshold offset | per-step density amplitude | force amplitude |
| Noise scale | UV scale (constant) | UV scale per slice | noise frequency |
| Speed | time scroll (free, VS/constant) | per-step time offset | integration velocity |
| Octaves | 1 tap each, or 3-tap `NoiseFbm3` | same, per step (costly) | free (hash loops) |
| Vorticity | **fake**: one domain warp / rotation | pre-baked rotation offset | **real** curl + confinement |
| Confinement | warp amplitude multiplier | slice rotation | confinement force |
| Wind | UV drift (free) | per-step constant offset (free) | additive velocity |
| Force strength | emission gain / alpha | emission gain | force multiplier |
| Velocity damping | temporal fade of the scroll | per-slice attenuation | velocity *= (1-d) |
| Subgrid | extra high-freq tap or dither | extra tap (costly) | extra hash term |

The honest split: **vorticity and confinement are cheap on the CPU and expensive on the
GPU.** A true vorticity field needs `curl` of the velocity (finite differences = 4x the
field cost) plus a confinement force - fine for a few hundred particles, not for 2M
pixels. On the PS side they collapse to "how hard do I warp/rotate the UV".

---

## 5. Per-profile mapping

Format: documented fields, then the layer stack, the estimate, the placement verdict.

### 1. Calm

**Fields:** turbulence 0.12 · vorticity 0.6 · confinement 0.2 · wind (0,0,0) · force 0.2 ·
scale 0.55 m · speed 0.25 · octaves 1.

**Layers:** L1 body only - one `s9` fetch of `.r` at `uv * 0.55` scrolled at `0.25 * t`.
No erosion, no warp (vorticity 0.6 and confinement 0.2 are below any visible warp
threshold). Turbulence 0.12 becomes a 0.12 threshold offset; force 0.2 becomes a low
emission gain.

**Estimate:** 1 TEX + ~8 ALU noise block. Full PS (ramp + depth/edge fade + premultiply,
the T1 baseline) ≈ **70-78 slots**.

**Placement: billboard PS (T1).** It is the cheapest thing that is not a static texture.
A CPU solver for this is pointless (a constant drift), and a raymarch needs a depth
field for no visible gain.

### 2. Wispy Smoke

**Fields:** turbulence 0.55 · vorticity 1.6 · confinement 0.6 · wind (0.15,0.05,0) ·
force 0.9 · scale 0.42 m · speed 0.55 · octaves 2.

**Layers:** L1 two-tap fBm (0.65/0.35) from `.r` at `s` and `3.17s`; L2 light Worley
erosion (~0.2) from the first tap's `.g`; L3 one domain warp `uv += (n-0.5) * 0.16`
(vorticity 1.6 / 10) using the second tap - no derivatives, no trig; L4 the wind is a
constant UV drift, free.

**Estimate:** 2 TEX + ~17 ALU. Full PS ≈ **85-95 slots**.

**Placement: billboard PS (T1).** Thin curling threads are exactly what a 2-tap fBm plus
a warp produces on a camera-facing quad; there is no depth structure worth raymarching.

### 3. Billowing Fire

**Fields:** turbulence 1.4 · vorticity 2.4 · confinement 1.0 · wind (0,0,0) · force 2.0 ·
scale 0.38 m · speed 0.8 · octaves 2.

**Layers:** L1 two-tap fBm; L2 Worley erosion ~0.35 from `.g` - this is the cauliflower
billow edge, the whole look; L3 rotation warp driven by the second tap at amplitude
`0.12 * confinement` (fake vorticity 2.4); L4 hot core = radial mask times `(1 - density)`
as an emission add, force 2.0 as the gain; L5 damping is 0 for the fire presets, so no
temporal fade term is needed.

**Estimate:** 3 TEX + ~26 ALU. Full PS ≈ **100-115 slots** - still under the 120 T1 cap.

**Placement: billboard PS (T1).** Highest payoff in the set and it fits the cap. A
raymarched version is a T3 opt-in hero effect (explosion fireball) only; see §6 of
`oe-fire-perf.md` - T3 is fill-bound and half-res-only at the strict 7 ms baseline.

### 4. Rolling Plume

**Fields:** turbulence 1.05 · vorticity 2.0 · confinement 1.2 · wind (0.45,0.1,0) ·
force 1.5 · scale 0.50 m · speed 0.45 · octaves 2.

**Layers per step:** L1 two-tap fBm at 0.50 m with a slow 0.45 scroll; L2 the wind is a
per-step constant offset (free); L3 no per-step warp - bake the vorticity/confinement
rotation into the slice offset on the CPU or in the vertex shader, because a per-step
warp would double the per-step cost. Pseudo-3D by offsetting the UV per depth slice
(`uv += z * (0.13, 0.07)`), which keeps the 2D tile usable with no 3D texture.

**Estimate:** per step 2 TEX + ~10 ALU. 10 steps → 20 TEX, ~100 executed ALU. Static body
with a rolled `[loop]` and `tex2Dlod`: **~30-35 slots**; full T3 shader ≈ **190-220
static**.

**Placement: volume raymarch step (T3).** Large slow soft lobes are a depth phenomenon;
a flat billboard cannot show them. Half-res, 8-12 steps per the `oe-fire-perf.md` verdict.

### 5. Chimney Draft

**Fields:** turbulence 0.85 · vorticity 1.2 · confinement 0.5 · wind (0.5,0.35,0) ·
force 1.1 · scale 0.62 m · speed 0.6 · octaves 2.

**Layers (CPU):** per particle, `NoiseHash3(p.xz * 0.62 + t)` (~15 ALU) for the lateral
velocity, a base rise plus a noise term for `vy`, and an analytic radial pull to the axis
(confinement 0.5) - no real vorticity field needed at this epsilon. Wind is added to the
integrated position.

**Estimate:** ~30 ALU per particle per frame. At 500 particles that is ~15k ALU/frame -
free. Optional sheet PS: 2 TEX + ~12 ALU ≈ 85 slots.

**Placement: CPU solver.** The look is a *trajectory* (a column that rises and stays
coherent); a per-pixel shader cannot integrate upward motion, it can only warp a texture.
The billboard sheet is the cheap fallback if particles are unavailable.

### 6. Storm Gust

**Fields:** turbulence 2.6 · vorticity 2.8 · confinement 1.4 · wind (2.4,0.2,-0.6) ·
force 3.2 · scale 0.30 m · speed 1.6 · octaves 3.

**Layers (CPU):** true 2D curl from finite differences on the hash field (3 evals per
component, or reuse `NoiseHash3`), `NoiseFbm3`-style 3-frequency sum for the 3 "octaves",
2 sub-steps for the 1.6 speed, then real vorticity confinement (`omega = dvy/dx - dvx/dy`,
force along `normalize(grad|omega|) x omega`). Velocity damping is high for this preset,
so the particle lifetime is short and the sub-step cost is bounded.

**Estimate:** ~50-60 ALU per particle per frame with 2 sub-steps. In a PS this would be
central differences at 3 taps = 12 TEX + 60-90 ALU - over the T1 cap and it aliases
badly at speed 1.6.

**Placement: CPU solver.** High speed and high vorticity are transport, not shading; the
per-pixel version is temporal noise.

### 7. Vortex Twist

**Fields:** turbulence 1.8 · vorticity 3.6 · confinement 2.0 · wind (0,0.2,0) ·
force 2.2 · scale 0.34 m · speed 1.0 · octaves 2.

**Layers:** L1 one tap for the body; L3 rotation **without trig**: take the tile's `.rg`,
map to `[-1,1]`, `rsqrt(dot(n,n))`-normalise, use `(c,s)` to rotate the UV (4 mad). The
angle scales with `confinement * 2.0`. L2 an optional second tap after the rotation for
detail. Vorticity 3.6 is expressed as the rotation strength, not a field.

**Estimate:** 2 TEX + ~20 ALU. Full PS ≈ **80-90 slots**.

**Placement: billboard PS (T1).** Best motion-per-instruction in the set: a full twist
from two channels of one fetch and no `sin`/`cos` (which lower to a multi-instruction
sequence on ps_3_0).

### 8. Ember Storm

**Fields:** turbulence 3.4 · vorticity 4.2 · confinement 1.8 · wind (-0.8,0.6,0.9) ·
force 4.5 · scale 0.24 m · speed 2.2 · octaves 4 · subgrid 0.5 @ 0.9 cells.

**Layers (CPU):** one `NoiseHash3` for velocity, one extra hash for the subgrid term,
integrate, lifetime-driven spawn/kill. Per ember PS: 1 tap (or 1 hash) for flicker +
alpha, ~4 ALU.

**Estimate:** ~28-30 ALU per ember per frame on the CPU; the tiny billboard is
**≤50 slots**. A per-pixel 4-octave version at speed 2.2 would be 3 TEX + ~30 ALU at every
pixel *and* would read as popping noise, not fine detail.

**Placement: CPU solver + 1-tap billboard.** Embers are discrete particles by nature; this
is the cheapest "wow" in the set if a particle system already exists.

### 9. Dense Fog Drift

**Fields:** turbulence 0.38 · vorticity 0.9 · confinement 0.3 · wind (0.35,-0.05,0.2) ·
force 0.7 · scale 0.78 m · speed 0.3 · octaves 2 · damping 0.35.

**Layers per step:** two-tap fBm at the large 0.78 m scale, slow 0.3 scroll, height
attenuation by world `y` (the "creeps along the floor" look), per-slice UV offset for
pseudo-3D. Damping 0.35 cannot be integrated in a single-pass PS; bake it as a
low-frequency drift offset instead.

**Estimate:** per step 2 TEX + ~8 ALU. 8 steps → 16 TEX, ~64 executed ALU. Static ≈
**28 slots**; full shader ≈ **180-210**.

**Placement: volume raymarch step (T3), half-res.** Fog is inherently volumetric (depth
attenuation is the look); a layered-card T2 is the fallback if no volume pass exists.

### Summary of placements

| Path | Profiles |
|---|---|
| Billboard PS (T1) | Calm, Wispy Smoke, Billowing Fire, Vortex Twist |
| Volume raymarch (T3) | Rolling Plume, Dense Fog Drift |
| CPU solver | Chimney Draft, Storm Gust, Ember Storm |

---

## 6. Top 3 look-per-slot for SA fire effects

Criterion: visual payoff for an SA fire (1-5), primarily *absolute* payoff, with the
marginal noise cost (the part the profile adds on top of an existing T1 billboard) as the
tiebreak. Cost is the marginal noise block, not the whole shader.

| Rank | Profile | Path | Look | Marginal cost | Ratio |
| ---: | --- | --- | ---: | --- | ---: |
| 1 | Billowing Fire | T1 billboard | 5 | 3 TEX + 26 ALU | 0.18 |
| 2 | Vortex Twist | T1 billboard | 4 | 2 TEX + 20 ALU | 0.20 |
| 3 | Wispy Smoke | T1 billboard | 4 | 2 TEX + 17 ALU | 0.22 |

- **The set is robust, the order is not.** All three sit in a 0.18-0.22 ratio band, well
  inside the estimate error, so a pure-ratio ordering would put Wispy Smoke first. The
  order above weights absolute payoff: Billowing Fire is the hero flame silhouette and
  every SA fire needs it; Vortex Twist adds the most motion per instruction; Wispy Smoke
  is the cheapest complete plume and always rides above the flame.
- **Ship one → ship Billowing Fire.** It is the only one of the three that alone reads as
  a fire, and at ~110 slots it still fits the 120-slot T1 cap from `oe-fire-perf.md`.
- **Honourable mention: Ember Storm on the CPU.** At ~28 ALU per ember it is effectively
  free per particle and is the best additive garnish in the set - it is excluded from the
  ranking only because "per-slot" does not apply to the CPU path.
- **Calm** wins the raw ratio while having almost no payoff; **Storm Gust** and
  **Ember Storm** in a PS would be expensive *and* alias, which is why they are CPU
  profiles here.

---

## 7. Caveats

- No shader was compiled for this report. The ALU counts are hand counts of the HLSL
  primitives; ps_3_0 lowering can differ (e.g. `saturate` is often a modifier, not a
  slot; `dp2` may become `dp2add`).
- `s9` is a 2D tile. True 3D turbulence in a raymarch needs either a 3D noise volume
  (as `oe-fire-perf.md` T3 assumes) or the per-slice UV offset used here.
- The gradient rule is the first thing that will bite a raymarch port: keep the march
  loop rolled with `tex2Dlod`/`texldl` (LOD 0), or unroll it with constant bounds.
- OpenEmber's fields are solver parameters; the mapping in §4 is an approximation
  vocabulary, not a port of the solver.
