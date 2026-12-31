# OE3 - OpenEmber renderer: volume model, SM3.0 feasibility, mapping to skygfx_plus

READ-ONLY research report. Target checkout: `C:\Dev\shaisse_hub\skygfx_plus`.
OpenEmber sources read from `raw.githubusercontent.com/opencodepers/openember/main` on 2026-12-20:
`docs/LOOK-SPEC.md`, `docs/ARCHITECTURE.md`, `README.md`, `docs/guide.md`, `docs/REPO-MAP.md`,
and the renderer shaders `crates/openember-render/src/{raymarch,look,shadow,tonemap}.wgsl`.

OpenEmber's renderer is one front-to-back volume raymarch over two 3D textures (density,
temperature) plus a stack of look functions. Everything emissive is driven by a
temperature-to-ramp colour, everything smoke-like is one soot-mixed albedo times a cheap
single-scatter light term, and "multiple scattering" is a one-line lift of the shadow term.
The exact formulas below are quoted from that shader source, not paraphrased from the docs.

**Bottom line for us:** every OpenEmber term fits `ps_3_0` except the parts that use SM4-only
integer/bit operations and `textureLoad`/`textureDimensions`. The volume march fits the
512-slot floor but is fill/texture bound, not slot bound (same conclusion as
`docs/reports/oe-fire-perf.md` T3). Our tree has **no custom fire shader today**: fire
particles ride the vanilla additive sprite family (`g_fx.Render` inside `RenderEffects`
`0x53E170`, buffered through the CSprite flush `0x70CF20`, point-light wrapper at
`0x700B6B`). The sketch in §5 replaces that fixed-function sprite shading with a ~50-60
slot billboard fire PS.

---

## 0. Terminology used below

| Short name | OpenEmber location | Our equivalent |
|---|---|---|
| density volume | `density_volume: texture_3d<f32>` (`raymarch.wgsl`) | none (no volume textures in the RW texture manager) |
| temperature volume | `temperature_volume: texture_3d<f32>` | none |
| look block | `struct Look`, 372 floats (`look.wgsl`, `docs/ARCHITECTURE.md`) | INI config + per-pass constant registers |
| camera raster | HDR half-float target, accumulated 8 samples by default | 8-bit `A8R8G8B8`/`X8R8G8B8` camera raster (`postfx.cpp:535`) |
| front buffer | composite target | `pRasterFrontBuffer`, often 2048² against a 1920x1080 camera |

---

## 1. What the OpenEmber renderer does, in order

1. Solver writes density and temperature into `R32Float` 3D textures on the device
   (`docs/ARCHITECTURE.md`). Render tiers: 128³ viewport, 256³ default still, 512³/768³
   when memory allows.
2. `raymarch.wgsl` marches the box: density (after processing nodes) and temperature
   (after blur), emission from a temperature ramp, one lit smoke term with a short+long
   shadow march, an optional rim march, and a set of data passes (density, temperature,
   velocity, pressure, matte, depth, isosurface, shaded, six-point, fuel).
3. `shadow.wgsl` draws a ground contact-shadow prepass from the same volume and blurs it
   5-tap separable.
4. `tonemap.wgsl` applies bloom, exposure, a fitted ACES (or a filmic curve), contrast, a
   4-point user tone curve, gamma, scene grade, vignette, a 4x4 Bayer dither and the alpha
   mode into an sRGB target.
5. Stills accumulate several jittered samples in linear HDR and filter with a 5-tap
   edge-aware filter (`docs/ARCHITECTURE.md`).

---

## 2. The volume rendering model, term by term

Each subsection has three labels: **Formula** (exact, quoted from the shader), **SM3.0**
(slot estimate, loop/gradient constraints, texture reads), **Mapping** (how it lands on
`postfx.cpp`, Im2D and our 8-bit camera raster). Slot estimates are FXC arithmetic+texture
counts; verify with `fxc -T ps_3_0 -Fc` per
`docs/SM3.0 D3D9 Limits and Restrictions.md` §4.

### 2.1 Raymarch and compositing

**Formula** (exact, `raymarch.wgsl` `fs_main`, mode 0 beauty path):

```
(start, end) = intersect_aabb(origin, direction, bounds_min, bounds_max)
steps        = i32(camera.quality.x)
step_length  = (march_end - start) / f32(steps)
t            = start + jitter * step_length

T = 1; L = 0
for i in 0..steps:
    p       = origin + direction * t
    density = look_smoke_density(sample_density(p))
    if density > 0.002:
        temp      = sample_temperature(p)
        segment   = exp(-density * camera.settings.y * step_length)   // sigma_smoke = settings.y
        alpha     = 1 - segment
        shadow    = look_ms_lift(look_volume_shadow(look_shade_shadow(
                        clamp(shadow_transmittance(p, jitter) * look_shadow_density(), 0, 1))))
        phase     = 0.55 + 0.45 * max(dot(direction, light), 0.0)
        smoke     = albedo(temp, density) * lit(p) * phase
                    * look_scatter() * look_scatter_gain()
                    * look_scatter_power(1, density, p, extent)
                    * look_powder(density, shadow)
                    * select(0, 1, look_render_smoke())
        emission  = flame_colour(temp, density, ramp)
                    * (heat_gain * camera.settings.z * look_emission_scale())
        L += T * alpha * (smoke + emission)
        T *= segment
        if T < 0.008: break
    t += step_length

colour = (ground_colour * T + L) * camera.settings.x      // settings.x = exposure
alpha  = hit_depth                                          // first hit, for DOF
```

Jitter is a blue-noise fetch at the pixel plus a golden-ratio pair
(`blue_noise_at`, `sample_offset(seed)`), seeded per frame. Accumulation of 8 samples by
default is done outside the shader.

**SM3.0:** portable. `for` with `break` is one loop/`rep` level (max 4); every texture read
inside must be `tex2Dlod`/`texldl` because the loop varies per pixel (gradient rule, see
`docs/SM3.0 ...md` §0.4). One 3D sampler + one 2D sampler. Static slots ~180-260 for the
full body (cross-ref `oe-fire-perf.md` §4.2); executed instructions are
`steps * ~30-60`, bounded by `MaxPShaderInstructionsExecuted` (≥ 65536). The cost is fill
and 3D-texture bandwidth, not slots.

**Mapping:** we already run fullscreen Im2D passes with `texldl`-style shaders in
`postfx.cpp` (SSAO, bloom, tonemap). A volume march would be one more Im2D quad with a raw
`IDirect3DTexture9` volume bound via `dev->SetTexture` (the `g_iblTex` pattern) - but there is
no 3D texture in the RW texture manager, and the 8-bit camera raster cannot hold the result:
write the march into the `A16B16G16R16F` FX scratch when `s_fxFloatRT` is on
(`postfx.cpp:4248`) and composite before the tonemap. For ordinary fire particles the
billboard form (§5) is the right tier; the volume march is an opt-in effect per
`oe-fire-perf.md` T3.

### 2.2 Density and temperature reads, and look-side processing

**Formula** (exact):

```
sample_density(p)     = look_remap(density_at(look_volume_point(p))) * camera.sky.z
sample_temperature(p) = blurred_temperature(look_volume_point(p))

density_at(point):            // star blur, only when a Blur node is wired
    reach   = look.blur.x * camera.grid_size.w
    passes  = clamp(look.blur.y, 1, 3)
    total   = read_density(point); weight = 1
    for ring in 1..3 where ring <= passes:
        step  = reach * ring; share = 0.5 / ring; weight += share * 6
        total += share * (six neighbours at +-step on x, y, z)
    return total / weight

look_remap(density):
    value = (density - remap.x) / max(remap.y - remap.x, 1e-4)
    if clamp_on: value = clamp(value, 0, 1)
    return pow(max(value, 0), max(remap.z, 0.05))

detail_erosion(point, time):   // 4D detail, two scrolling 2D value slices
    q     = point / (cell * 4.5) * clamp(look.detail.y, 2, 4)
    shift = time * look.detail.z
    a = detail_value(q.x + q.y*0.63 + shift*0.37, q.z + q.y*0.31 + shift*0.19)
    b = detail_value(q.x - q.y*0.41 - shift*0.23 + 19.1, q.z + q.y*0.57 + shift*0.29 + 7.7)
    return 0.5 * (a + b)
```

`detail_hash(vec2<i32> p)` is a 32-bit integer hash (`u32(p.x)*374761393 ^ u32(p.y)*668265263`,
`h ^= h >> 13`, `* 1274126177`, `h ^= h >> 16`, `& 16777215 / 16777215.0`).

**SM3.0:** the blur is 1 + 6·passes texture reads (7-19) per sample - affordable once per
march step only if the blur is off or precomputed. `look_remap` needs `pow`, fine (guard the
base: X3571). **`detail_hash` is not portable**: ps_3_0 has no integer ALU, no bitwise ops
and no `u32` casts. Replace with a small noise texture (1 `texld` + 2-3 lerps) or a float
hash (`frac(sin(dot(p, k)) * 43758.5453)`, ~6 slots, watch precision). `textureSampleLevel`
on a 3D texture is `texld` with 3D coords on ps_3_0 (legal), but our engine has no volume
texture path.

**Mapping:** the equivalent of `look_remap` for us is the per-pipe material/density tweak
already in the PBR shaders; the detail noise can be our existing 2D noise texture
(`src/render/noise.h`) sampled twice with scrolling UVs. Do the blur/remap once per pixel in
the sprite PS, never per march step.

### 2.3 Absorption and transmittance (Beer-Lambert)

**Formula** (exact): `segment = exp(-density * sigma * step_length)`, `alpha = 1 - segment`,
front-to-back `L += T*alpha*colour; T *= segment`, early-out at `T < 0.008`. `sigma` is
`camera.settings.y` for smoke and the same value for the fuel pass. The shadow march uses
`look_march_density(density) = min(density * shade_a.w, shade_a.z)` (when a clamp is set).

**SM3.0:** 2 slots per step (`exp` is one `expp`/`exp` instruction plus mul). No issue.

**Mapping:** identical to our alpha-blend accumulation. Our 8-bit destination means `T`
collapses to 0 after a few overlapping sprites - the early-out is effectively free but the
colour saturates. Keep additive fire in a float scratch or cap overdraw (§4).

### 2.4 Blackbody emission from temperature

**Formula** (exact, `look.wgsl` + `raymarch.wgsl`):

```
// look_colour_at, source == 0 (temperature)
kelvin = select(300 + temperature * 620,
                min(300 + temperature * 760, 1950),
                blackbody_flag)
return look_ramp(kelvin)
```

`look_blackbody(kelvin)` is a 7-step piecewise mix in linear sRGB (0 below 700 K):

```
if kelvin <= 700: return 0
c = (0.15, 0.01, 0.00) * clamp((kelvin - 700)/100, 0, 1)
c = mix(c, (0.55, 0.08, 0.01), clamp((kelvin -  800)/200,  0, 1))
c = mix(c, (1.00, 0.30, 0.04), clamp((kelvin - 1000)/300,  0, 1))
c = mix(c, (1.00, 0.62, 0.18), clamp((kelvin - 1300)/400,  0, 1))
c = mix(c, (1.00, 0.86, 0.55), clamp((kelvin - 1700)/500,  0, 1))
c = mix(c, (1.00, 0.95, 0.85), clamp((kelvin - 2200)/800,  0, 1))
c = mix(c, (0.95, 0.97, 1.00), clamp((kelvin - 3000)/2000, 0, 1))
```

The alternate non-volume flame path is `flame_color(temperature, density)`:

```
threshold = camera.settings.w
heat  = clamp((temperature - threshold) / 4, 0, 1)
thick = clamp(density / 1.8, 0, 1)
core  = heat * (0.30 + 0.70 * thick)
dark=(0.14,0.008,0.001) orange=(0.90,0.16,0.010) yellow=(1.00,0.55,0.080) white=(1.00,0.92,0.750)
c = mix(dark, orange, smoothstep(0,    0.34, core))
c = mix(c,    yellow, smoothstep(0.34, 0.64, core))
c = mix(c,    white,  smoothstep(0.64, 0.94, core))
```

Emission gain (`raymarch.wgsl`): `heat_gain = select(6.0 /*FIRE_GAIN*/,
12.0 /*BLACKBODY_GAIN*/, blackbody)`, `emission *= heat_gain * settings.z * emission_scale`.
Then the shoulder (§2.5) and the AO/flames modifiers.

**Note on the 1950 K cap:** because `min(...)` caps the blackbody path at 1950 K, the last
two mixes of `look_blackbody` are permanently at weight 0 and 0.5 - the look can never reach
the white-yellow stops. That is the documented "golden core" (`README.md`, `LOOK-SPEC.md`),
and it is a pure shader-constant consequence, not a separate art decision.

**SM3.0:** the 7-mix form is ~55-65 slots (each mix = 2 clamp ops + 3 sub + 3 mad). The
4-stop/ramp-texture form is 1 `texld` + 1 addr (~5 slots). No loops. Fully portable.

**Mapping:** compute in the fire sprite PS. Our pipeline is linear HDR before
`TonemapPass`, so the ramp must output linear colour; the existing `TonemapPass.hlsl`
(Hable/Uncharted 2 + sRGB encode) does the display transform. In an 8-bit camera raster the
blackbody output must be pre-compressed (§2.11) or it clips to white in the core.

### 2.5 Emission and the 4-stop emission ramp

**Formula** (exact, `look.wgsl`):

```
look_emission_ramp(position):
    colour = emit_colour[0].rgb
    for i in 1..3:
        point    = emit_colour[i]              // .rgb = colour, .w = stop position
        previous = emit_colour[i-1].w
        span     = max(point.w - previous, 1e-5)
        t        = clamp((position - previous)/span, 0, 1)
        colour  += (point.rgb - colour) * t
    return colour

look_emission_position(temperature, density):
    if ramp_source_is_density: return clamp(density, 0, 1)
    return clamp(temperature / 4, 0, 1)
```

Used as: `emission = look_emission_ramp(pos)` when the ramp is on, else the blackbody/ramp
colour; then `look_flame_colour(...)` (remap, shaping by flames/density, colour override,
opacity, range) and `look_flame_emission(...)` (min density, hot-band cut, opacity, range).

The luminance-preserving shoulder after all emission terms:

```
peak = max(e.r, max(e.g, e.b))
if peak > 1.2:
    rolled = 1.2 + (peak - 1.2) / (1.0 + (peak - 1.2) * 0.25)
    e *= rolled / peak
```

**SM3.0:** 3 lerps with clamps = ~25-30 slots as constants; 1 `texld` from a 64x1 baked
ramp = ~5 slots. Portable either way.

**Mapping:** bake the 4 stops into a 64x1 `A8R8G8B8` texture once (created next to our other
small textures, bound at s2). The same ramp can be used by the blackbody term (§2.4) and by
the smoke sprite path if we ever shade smoke. Because the ramp is a per-sprite look, keep it
in the fire PS, not in the global colour filter - `ColourFilter_Modern` grades the whole
frame.

### 2.6 Soot / smoke shading

**Formula** (exact, `look.wgsl`):

```
look_soot_mix(temperature, density):
    warm  = clamp((temperature - 0.35) / 1.45, 0, 1)
    hot   = warm * warm * (3 - 2*warm)                 // smoothstep
    dense = clamp((density - 1.0) / 1.6, 0, 1) * 0.22
    return clamp(max(hot, dense) * clamp(soot_strength, 0, 1), 0, 1)

look_smoke_albedo(temperature, density):
    return mix(look_albedo(), soot_colour.rgb, look_soot_mix(temperature, density))

look_albedo(): shade_tint if a Color node overrides, else shade_color.rgb when the
               Shading/Volume Shade node is on, else (0.66, 0.68, 0.72)
```

**SM2/3.0:** ~15-18 slots. Portable.

**Mapping:** in the fire PS this is the dark skirt term (cool low-heat texels go toward the
soot colour instead of grey). In our PBR shaders the equivalent is the existing material
albedo; the soot mix could be added to the smoke sprite draws in the effects phase.

### 2.7 Single-scatter approximation

**Formula** (exact pieces):

```
phase = 0.55 + 0.45 * max(dot(direction, light), 0)          // no HG, a cosine-ish lobe

lit = look_ambient()
    + look_light_at(p, centre, extent)
    + look_key() * 0.9 * shadow
    + look_environment(direction)

look_light_at = sum over 8 point lights:
    falloff = clamp(1 - length(light.xyz - p)/light.radius, 0, 1)
    sum += colour * strength * falloff * falloff
  + spot: smoothstep(cos_cone, cos_outer, dot(ray, dir)) * intensity
          * clamp(1 - d/(8*extent), 0, 1)^2

environment = ((top/bottom gradient) * 0.40 + ambient * 0.012) * stage_environment

smoke = albedo * lit * phase * scatter * scatter_gain
      * scatter_power * powder * render_smoke
```

Advanced scatter terms:

```
look_scatter_power(base, density, p, extent):
    if scatter_radius > 0: base += average of 4 density taps at reach = radius*extent*0.02
    if scatter_occlusion > 0: base *= 1 - clamp(scatter_occlusion * density, 0, 1)

look_powder(density, shadow) = clamp(1 - powder * density * (1 - shadow), 0, 1)

rim: phase_r = 0.25 + 0.75 * dot(direction, rim_dir)^2
     vis     = rim_transmittance(p, jitter)        // 10 steps
     skin    = smoothstep(0.00005, 0.003, density)
               * (1 - 0.72 * smoothstep(0.20, 0.95, density))
               * (1 - 0.85 * smoothstep(0.60, 2.40, temperature))
     lit += rim_colour * (0.40, 0.66, 1.32) * (29 * vis^3 * phase_r * skin)
```

**SM3.0:** phase 3 slots, lit ~10-20 (8 point lights unrolled = 8 × ~6 = 48 if all on),
powder 4, rim shading ~20 plus the rim march (~5 slots/step × 10). Portable; the rim march
must use `texldl`.

**Mapping:** our sun/ambient already exist (`pDirect`, `pAmbient`, `Scene` in `src/rw/gta.h`).
For a billboard fire, use one dot with the sun direction and one shadow tap - do not port the
8-light sum or the rim march. The rim term maps naturally onto our existing rim-light
constants in the PBR shaders.

### 2.8 Multiple-scattering approximation

**Formula** (exact, the whole approximation):

```
look_ms_lift(shadow):
    ms = clamp(shade_ms.x, 0, 1)
    if ms <= 0: return shadow
    return clamp(shadow + ms * 0.62 * (1 - shadow), 0, 1)
```

Also `smoke += emission * flames_contribution` (`scatter_a.x`) recycles emission into the
scattering term, and the powder term darkens the lit side of dense smoke.

**SM3.0:** 4 slots. Trivial.

**Mapping:** one line in the fire PS if a shadow term exists. This is not a multi-octave
multiple-scatter model; it is a grey lift of the shadowed samples, and it should be described
as such in any port.

### 2.9 Shadow march

**Formula** (exact, `raymarch.wgsl` `shadow_transmittance`):

```
light  = normalize(camera.light_direction.xyz)
extent = length(bounds_max - bounds_min)

short_steps  = i32(look_light_steps(camera.quality.y))
short_length = extent / short_steps
short_point  = p + light * short_length * (0.2 + 0.6*jitter + 0.5*look.scatter_a.w)
short_optical = 0
for i in 0..short_steps:
    if outside bounds: break
    short_optical += look_march_density(sample_density(short_point)) * (1 + look_absorption())
    short_point   += light * short_length

long_steps  = i32(camera.quality.w)
long_length = extent / long_steps * 1.8
long_point  = p + light * long_length * (0.5 + 0.5*jitter)
long_optical = 0
for i in 0..long_steps:
    if outside bounds: break
    long_optical += look_march_density(sample_density(long_point)) * (1 + look_absorption())
    long_point   += light * long_length

near = exp(-short_optical * short_length * sigma * 1.6)
far  = exp(-long_optical  * long_length  * sigma * 1.2)
return near * far
```

Ground contact shadow (`shadow.wgsl`):

```
ground_shadow(p):
    steps = i32(quality.z); step_length = extent / steps
    point = p + light * step_length * 0.5
    optical = 0
    for i in 0..steps:
        if outside bounds: break
        optical += sample_density(point)
        point   += light * step_length
    return exp(-optical * step_length * sigma)
```

then a separable 5-tap blur `0.40*centre + 0.24*(±1) + 0.06*(±2)`.

**SM3.0:** per march step ~8-10 slots (1 `texldl`, address add, density remap, optical mad).
Unrolled 8+8 steps ≈ 130-160 slots; as two `[loop]`s ≈ 12 static slots but ~16 x ~8 executed
instructions. Within the 512 floor; fill cost matters more. The blur is 10 `texld` total.

**Mapping:** for a sprite, replace the march with 1-3 texture taps of the sprite itself
(self-shadow, as in the §5 sketch) or one tap of a depth texture (soft particle / occlusion).
We already have camera depth through the depth prepass / INTZ hook (`depthhook.cpp`), so a
screen-space occlusion read is available without a new march. A true light march belongs to
the opt-in volume tier, not to per-particle shading.

### 2.10 The 4-stop ramp(s)

Two different 4-stop ramps exist:

1. **Blackbody look ramp** (`look_ramp`): 4 control points `look.ramp[i] = (kelvin, r, g, b)`,
   linear between them, clamped at both ends:

```
color = ramp[0].yzw
for i in 1..3:
    if ramp[i].x > previous:
        t = clamp((kelvin - previous) / (ramp[i].x - previous), 0, 1)
        color = mix(color, ramp[i].yzw, t)
        previous = ramp[i].x
```

2. **Emission ramp** (§2.5): 4 stops with `.rgb` colour and `.w` position, same linear
   mixing.

**SM3.0:** constants form ~20-30 slots; baked 64x1 texture 1 `texld`. The loop over 4 stops
with a dynamic `previous` is fine but the compiler unrolls it (constant bound) - watch the
slot count.

**Mapping:** one 64x1 ramp texture shared by both uses, or constants if the stops are keyed
per frame. In our pipeline a small `A8R8G8B8` texture is the cheapest and matches the
`g_iblTex` raw-`IDirect3DTexture9` pattern.

### 2.11 Tonemap and gamma

**Formula** (exact, `tonemap.wgsl`):

```
color  = (hdr + bloom * bloom_strength) * exp2(exposure_stops)
color  = color / white_point

// ACES (Stephen Hill fit)
ACES_IN  = mat3(0.59719,0.07600,0.02840, 0.35458,0.90834,0.13383, 0.04823,0.01566,0.83777)
ACES_OUT = mat3(1.60475,-0.10208,-0.00327, -0.53108,1.10813,-0.00605, -0.07367,-0.07276,1.07602)
rrt_odt_fit(v) = (v*(v + 0.0245786) - 0.000090537) / (v*(0.983729*v + 0.432951) + 0.238081)
aces(c) = clamp(ACES_OUT * rrt_odt_fit(ACES_IN * c), 0, 1)
mapped  = aces(color) / aces(1)

// alternative filmic
x = max(color - 0.004, 0)
filmic(x) = clamp((x*(6.2*x + 0.5)) / (x*(6.2*x + 1.7) + 0.06), 0, 1)

// contrast about 0.5, then the 4-point user curve (smoothstep between points)
mapped = clamp((mapped - 0.5) * contrast + 0.5, 0, 1)
mapped = tone_curve(mapped)            // per channel

// gamma: the target is sRGB, so gamma 2.2 is the identity
mapped  = pow(clamp(mapped, 0, 1), gamma / 2.2)

// scene grade: saturation, vibrance, brightness, swizzle
// vignette, then 4x4 Bayer dither at 1/255
dither  = (bayer(vPos.xy) - 0.5) * (1/255) * (1 + dither_strength)
mapped  = clamp(mapped + dither, 0, 1)
alpha   = max(mapped.r, max(mapped.g, mapped.b)) or luminance, invertible
if straight alpha: out = mapped / max(alpha, 1e-4)
```

**SM3.0:** ACES ~15-20, filmic ~8, tone curve ~20 (4 segments unrolled), gamma `pow` ~3-6,
grade ~15, vignette ~8, Bayer ~5-10. Total ~70-90 slots. Portable, with two catches:
`pow` of a possibly negative base warns (X3571 - clamp first), and the Bayer table indexed by
`vPos` is a dynamically indexed local array - **not allowed on ps_3_0** (X3550 class). Use a
4x4 texture fetch or the arithmetic Bayer (`a = frac(x*0.5); b = frac(y*0.5); ...`).

**Mapping:** we already own this stage - `TonemapPass.hlsl` is our ACES/Hable + sRGB encode
point (`postfx.cpp:982` says it is the ONLY linear-to-sRGB encode). Do **not** port
OpenEmber's tonemap into the fire sprite; keep fire linear, compress it with the shoulder
(§2.5) so the 8-bit write does not clip, and let `TonemapPass` finish. The exception is any
fire drawn after the tonemap (HUD/menu overlays): that one must gamma-encode itself.

---

## 3. SM3.0 feasibility summary

| OpenEmber term | Exact cost driver | Loops / gradient risk | Texture reads | Est. slots | Verdict |
|---|---|---|---|---|---|
| Primary raymarch | 32-64 steps x density/temp/shadow | loop + `break`; must use `texldl` | 2-4 per step | 180-260 static | Portable, fill-bound (T3) |
| Density/temperature blur+remap | 7-19 taps, `pow` | no | 7-19 | 80-120 unrolled | Keep outside the march |
| Detail 4D noise | integer hash | n/a - **not SM3** | 0 | 20-30 after noise-texture port | Port via texture |
| Blackbody (7 mixes) | 7 x (2 clamp + 3 sub + 3 mad) | no | 0 | **55-65** (or 5 with ramp tex) | Portable |
| `flame_color` | 3 smoothstep + 3 mixes | no | 0 | 30-35 | Portable |
| Emission ramp 4 stops | 3 lerps + clamps | no | 0 | 25-30 (or 5 as tex) | Portable |
| Soot mix | smoothsteps + mix | no | 0 | 15-18 | Portable |
| Phase | 1 dp3 + mad | no | 0 | 3 | Portable |
| Rim | 10-step march + skin | loop + `texldl` | 10 | ~70 | Portable, skip per sprite |
| Shadow march | short+long loops | 2 loops + `texldl` | 8-16 | 130-160 unrolled | Portable, expensive |
| Ground shadow prepass | 8-16 steps + blur | loop | 8-16 + 10 | 60-100 | Portable |
| MS lift | 4 ops | no | 0 | 4 | Portable |
| Tonemap (ACES+grade+dither) | mat3 + curve + pow | no | 0-1 | 70-90 | Portable (fix Bayer indexing) |

SM3.0 gaps found in the OpenEmber shader (all in `raymarch.wgsl`):

| OpenEmber construct | SM3.0 status | Port |
|---|---|---|
| `u32`/`i32`, `^`, `>>`, `&`, `%` in `detail_hash` / `blue_noise_at` | not available | noise texture, or float hash |
| `textureLoad(tex, cell, 0)` | not available | `texldl` at texel centre with point filtering |
| `textureDimensions(tex)` | not available | pass dimensions as constants |
| `texture_3d` | legal in ps_3_0 (`texld` with 3D coords) but no RW volume path in our tree | raw `CreateVolumeTexture` + `SetTexture`, or 2D slice atlas |
| `select(a, b, c)` | available as `cmp`/if | `c ? b : a` |
| `array<vec2<f32>, 3>` corners | VS-side only in OpenEmber | we use FFP `RwIm2DVertex` |
| `textureSampleLevel` | `texldl`/`tex2Dlod` | same |
| `@builtin(position)` | `vPos` (ps_3_0) | `dcl vPos` |
| Dynamic array indexing (`table[pixel.x]`) | local arrays cannot be dynamically indexed | texture or arithmetic |

Reference: `docs/SM3.0 D3D9 Limits and Restrictions.md` §0-§2 (512-slot floor, gradient
rule, `texldl`, samplers, constants, flow-control nesting).

---

## 4. Mapping onto the existing skygfx_plus passes

### 4.1 Where each OpenEmber stage lands

| OpenEmber stage | Our pass / file | Notes |
|---|---|---|
| Volume raymarch (T3) | new Im2D fullscreen quad in `postfx.cpp`, before the pre-tonemap FX group (`postfx.cpp:5332-5352`) | Needs a 3D texture and a float target; opt-in only |
| Density/temperature look processing | inside the fire PS, once per pixel | Never per march step |
| Blackbody / emission ramp / soot | fire PS (sprite or fullscreen) | Ramp baked into a 64x1 texture |
| Single scatter | fire PS, one dot with the sun + 1 depth/shadow tap | Reuse `pDirect`/`pAmbient` |
| Multi scatter lift | fire PS | 4 slots, no pass |
| Shadow march | 1-3 sprite taps or 1 depth tap | True march is T3-only |
| 4-stop ramp | 64x1 texture at s2 | Shared by blackbody and emission |
| Tonemap / gamma | existing `TonemapPass.hlsl` | Do not duplicate; fire stays linear |
| Ground shadow | we already have contact shadows in `shadowContract.cpp` | Not needed for fire |

### 4.2 The three integration surfaces

**`postfx.cpp` chain** (order confirmed in code): normal buffer → velocity → SSAO
(`postfx.cpp:5149-5159`) → pre-tonemap FX group: sun shafts → DOF → bloom
(`postfx.cpp:5332-5352`) → colour filter (MODERN forces `TonemapPass`, `postfx.cpp:2624`,
`5368`) → IV grade / height fog → `DrawFinalEffects` (`postfx.cpp:5581`) → SMAA
(`:5593`) / FXAA → HUD. Fire sprites are drawn before all of this, in the scene pass.
Consequences:
- fire colour is linear HDR entering this chain, but it has already been quantised by the
  8-bit camera raster write;
- the bloom threshold reads the pre-tonemap values, so a fire clamped to 1.0 by the 8-bit
  write gathers almost no bloom;
- the SSAO/velocity/depth targets are available to a fire pass if we run it after them.

**Im2D**: our fullscreen quads are `RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts,
4, indices, 6)` (e.g. `postfx_temporal.cpp:224`, `postfx.cpp` colour-filter quad). Im2D vertex
format is `RwIm2DVertex` (x, y, z, w, RGBA, u, v), FVF `XYZRHW | DIFFUSE | TEX1`, so a PS for
an Im2D draw takes `TEXCOORD0` + `COLOR0` with no custom VS. `overrideIm2dPixelShader` +
`Im2dSetPixelShader_hook` already exists in `postfx.cpp` and re-applies an override PS to
every later Im2D dispatch - the cleanest place to bind a fire PS for an Im2D-drawn fire pass
(clear it afterwards; a stale override leaks onto later draws, see `main.cpp:2166-2171`).

**8-bit camera raster**: RT0 is `A8R8G8B8`/`X8R8G8B8` (`postfx.cpp:535`), additive blending
saturates at 1.0, and there is no alpha channel for HDR. Fire must therefore:
1. compress with the emission shoulder before the write (exact formula in §2.5), or
2. render into the `A16B16G16R16F` FX scratch when `s_fxFloatRT` is on (`postfx.cpp:4248`),
   then composite before bloom/tonemap, or
3. render half-res (the `oe-fire-perf.md` fill lever) and upsample.

### 4.3 The current fire sprite path

There is no fire-specific shader in this tree. Fire particles are part of the additive
sprite family that `RenderEffects` (`0x53E170`) draws (`main.cpp:2339`: `g_fx.Render`
(particles), `CCoronas`, glass, weapon FX). The sprites are buffered by CSprite and flushed
at `0x70CF20` (hooked state-wise by `spriteFlushShield.cpp`, draw sites `0x70CF62`/`0x70CF9B`),
and the point-light wrapper at `0x700B6B` (`main.cpp:1587-1691`) already premultiplies
additive colour by intensity. The shading itself is fixed-function: texture x vertex
colour, ONE/ONE additive, 8-bit. A replacement PS binds at the flush draw sites (set before
the draw, restore after) or as an Im2D override if the fire is drawn as an Im2D quad.

---

## 5. Minimal ps_3_0 billboard fire shader

Design: one quad per flame, additive, `ps_3_0`, target <= 120 slots (T1 of
`oe-fire-perf.md`). It keeps the vanilla fire texture and vertex stream, derives a
temperature proxy from the sprite shape, colours it through the 4-stop ramp, adds a 3-tap
self shadow and a Reinhard shoulder that keeps the core coloured in the 8-bit target.

### 5.1 Shader

```hlsl
// BillboardFire.hlsl - ps_3_0 fire-sprite shading (T1 of docs/reports/oe-fire-perf.md)
//
// Replaces the vanilla fixed-function fire sprite: texture * vertex colour,
// written additively into the 8-bit camera raster. Keeps the quad, the FVF and
// the texture; derives heat from the sprite shape, colours it through the
// 4-stop blackbody ramp, adds a 3-tap self shadow and a shoulder.
//
// Samplers:
//   s0  fire sprite texture   (RGBA; .a = shape, .rgb = detail)
//   s1  noise texture         (64x64 L8; warp + dither)
//   s2  4-stop emission ramp  (64x1 A8R8G8B8; stops baked left to right)
//
// Constants (SetPixelShaderConstantF):
//   c0  time, heat gain, warp, shadow strength
//   c1  tint rgb, opacity scale
//   c2  light uv offset xy, shadow gain, dither amount
//
// fxc -T ps_3_0 -E main -Fc BillboardFire.asm BillboardFire.hlsl

sampler2D fireTex  : register(s0);
sampler2D noiseTex : register(s1);
sampler2D rampTex  : register(s2);

float4 fxParams    : register(c0);
float4 tintParams  : register(c1);
float4 lightParams : register(c2);

struct PS_IN
{
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;   // sprite vertex colour: rgb tint, a intensity
};

float4 main(PS_IN i) : COLOR
{
    float2 uv = i.uv;
    float  t  = fxParams.x;

    // 1) Two scrolling noise taps from one sampler.          [2 texld]
    float n  = tex2D(noiseTex, uv * 1.7 + float2( 0.11, -0.29) * t).r;
    float n2 = tex2D(noiseTex, uv * 3.9 - float2( 0.17,  0.23) * t + n).r;

    // 2) Warp the sprite shape, then read it.                  [1 texld]
    float2 wuv   = uv + (float2(n, n2) - 0.5) * fxParams.z;
    float  shape = tex2D(fireTex, wuv).a;

    // 3) Heat: shape x per-particle intensity.                 [2]
    float heat = saturate(shape * i.color.a * fxParams.y);

    // 4) 4-stop blackbody ramp, baked in s2.                   [1 texld]
    float3 ember = tex2D(rampTex, float2(heat, 0.5)).rgb
                 * i.color.rgb * tintParams.rgb;

    // 5) Three-tap self shadow toward the top of the flame.
    //    tex2Dlod keeps the gradient rule: no implicit derivatives in a loop.
    float  occ = 0.0;
    float2 p   = wuv;
    [unroll] for (int k = 0; k < 3; k++)
    {
        p   += lightParams.xy;
        occ += tex2Dlod(fireTex, float4(p, 0.0, 0.0)).a;
    }
    float shadow = saturate(1.0 - occ * (0.3333 * lightParams.z));

    // 6) Emission then a Reinhard shoulder for the 8-bit target. [~8]
    float3 emission = ember * (heat * heat * 2.4 + 0.05 * heat) * shadow;
    emission = emission / (1.0 + emission);

    // 7) Soot skirt: the cool thin edge goes dark, not grey.    [~6]
    float soot = saturate(0.30 - heat) * 1.5;
    emission = lerp(emission, emission * float3(0.20, 0.16, 0.14), soot);

    // 8) Dither from the noise tap, then additive output.       [~4]
    float dither = (n2 - 0.5) * (1.0 / 255.0) * lightParams.w;
    return float4(max(emission + dither, 0.0) * tintParams.a, shape);
}
```

### 5.2 Slot budget

| Block | Texture slots | Arithmetic (est.) |
|---|---|---|
| noise taps + warp | 2 | 8 |
| fire shape | 1 | 2 |
| ramp + tint | 1 | 3 |
| 3-tap shadow | 3 | 8 |
| emission + shoulder | 0 | 10 |
| soot skirt | 0 | 6 |
| dither + output | 0 | 4 |
| **Total** | **7** | **~41** |

FXC estimate: **~50-60 slots** (7 texture, ~41-50 arithmetic), well under the 120 cap and
under the 512 portable floor. Constants: 3 vec4; samplers: 3 of 16. The optional soft-particle
fade adds 1 `texldl` (depth) + ~4 slots.

### 5.2.1 Why each guard is there

- `tex2Dlod` in the loop, not `tex2D`: the loop varies per pixel and the gradient rule
  rejects implicit-derivative fetches there (X3553/X3570, `docs/SM3.0 ...md` §0.4).
- `saturate` everywhere a value feeds the ramp: the ramp texture address must stay in
  `[0,1]`, and clamp is free as an instruction modifier.
- The Reinhard shoulder `e/(1+e)` bounds the output to `[0,1)` so the additive write cannot
  clip the core to flat white; the OpenEmber peak shoulder (§2.5) is the better-looking
  variant if slots allow (`peak`-based scaling preserves hue exactly, ~6 extra slots).
- Alpha output stays the texture shape so an enabled alpha test behaves as before. If
  `ALPHAREF` cuts the soft tail, disable the test for fire draws - `spriteFlushShield`
  restores the captured state afterwards.

### 5.3 Integration checklist

1. Create a 64x1 ramp texture and a 64x64 noise texture once (raw `IDirect3DTexture9`,
   `A8R8G8B8`/`L8`), bind at s1/s2 for the fire draws only.
2. Bind the shader around the fire sprite draw: at the `0x70CF20` flush draw sites (the
   shield already snapshots/restores the surrounding state) or via
   `overrideIm2dPixelShader` if the fire is an Im2D quad. Restore the previous PS handle
   afterwards - the shield does not capture the PS handle itself.
3. Set `c0-c2` per frame (`SetPixelShaderConstantF`); keep the additive ONE/ONE block the
   corona window already enforces.
4. Gate everything behind an INI key, default inert (`fireFxEnable=0`), as in
   `oe-fire-perf.md` §7.

---

## 6. Risks and limits

- **8-bit saturation**: additive fire overdraw clips. Use the shoulder, a float scratch
  target or half-res; the tonemap cannot recover clipped colour.
- **Fill, not slots**: the T1 estimate is ~0.05-0.1 ms typical, ~0.5 ms worst on a GTX 1070
  (`oe-fire-perf.md` §2) - slot count never binds.
- **Alpha test**: the soft fire tail is exactly what `ALPHAREF` cuts; verify the state for
  particle draws before shipping.
- **State contract**: any PS/sampler/constant we set must be restored on every path
  (including the SEH fault path) - same doctrine as `spriteFlushShield` / `coronaShield`.
- **512-slot devices**: the sketch is portable; the volume tier is not guaranteed unless
  gated on `MaxPixelShader30InstructionSlots` (`pipelinecommon.cpp:743-765`).
- **No real volume in our engine**: OpenEmber's closest analogue (3D density/temperature)
  needs a raw 3D texture; the 2D billboard is a look-alike, not a simulation.

---

## 7. References

OpenEmber (official):
- `https://raw.githubusercontent.com/opencodepers/openember/main/docs/LOOK-SPEC.md`
- `https://raw.githubusercontent.com/opencodepers/openember/main/docs/ARCHITECTURE.md`
- `https://raw.githubusercontent.com/opencodepers/openember/main/README.md`
- `https://raw.githubusercontent.com/opencodepers/openember/main/docs/guide.md`
- `https://raw.githubusercontent.com/opencodepers/openember/main/crates/openember-render/src/raymarch.wgsl`
- `https://raw.githubusercontent.com/opencodepers/openember/main/crates/openember-render/src/look.wgsl`
- `https://raw.githubusercontent.com/opencodepers/openember/main/crates/openember-render/src/shadow.wgsl`
- `https://raw.githubusercontent.com/opencodepers/openember/main/crates/openember-render/src/tonemap.wgsl`

Local:
- `docs/SM3.0 D3D9 Limits and Restrictions.md` - slot floor, gradient rule, `texldl`, flow control.
- `docs/reports/oe-fire-perf.md` - fire tiers T1/T2/T3, fill budget, INI knobs.
- `src/render/postfx.cpp` - colour-filter chain, SSAO, bloom, tonemap, SMAA, float FX scratch.
- `src/render/spriteFlushShield.h` - `0x70CF20` flush state contract.
- `src/core/main.cpp:1587-1691, 2136-2360` - CSprite point-light wrapper and the effects-phase alpha resync.
- `shaders/ps/TonemapPass.hlsl` - our tonemap and sRGB encode.
