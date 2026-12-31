# GTA IV RAGE post-FX chain, reconstructed from FusionShaders asm

Read-only analysis lane. Sources:

- `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/rage_postfxPS26.asm` (final composite: tonemap + grading + bloom add)
- `E:/SDKs/GTAIV.EFLC.FusionShaders/win32_30_nv8/rage_postfx/rage_postfxPS1..PS28.asm` (pass chain; PS2/3/4/5/6/7/8 read here)
- `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/Bloom.asm` (7-tap positive-delta blur)
- `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/Original_Shadow_Filter.asm`, `Custom_Shadow_Filter.asm`, `Contact_Hardening_Shadows.asm`
- `E:/SDKs/GTAIV.EFLC.FusionShaders/snippets/Render_States.txt`
- Compare-only: `src/render/postfx.cpp`, `shaders/ps/TonemapPass.hlsl`, `shaders/ps/LuminanceReduce.hlsl`, `shaders/ps/LuminanceAdapt.hlsl`, `shaders/ps/gradingPS.hlsl`, `shaders/ps/ColorFilter_CrossMix.hlsl`

Tags: **[V]** = read directly from asm. **[I]** = inferred (register role / host-provided constant).
No `src/` file was modified; this report is the only write.

Note on constants: every asm starts with `def c219, 1.8395173895e+25, 3.9938258725e+24, 4.5435787456e+30, <tiny>`.
That is the FusionShaders shader-signature hash, **not** a parameter - ignore it.
`Render_States.txt` is only the D3D9 render-state enum index order used by the authoring tool
(`D3DRS_ZENABLE ; 0` ... `D3DRS_BLENDFACTOR ; 31`); it carries no postfx values.

---

## 1. The chain (from the PS list + PS26)

`rage_postfxPS26` is the terminal composite. Its inputs: `HDRSampler s2` (scene), `BloomSampler s4`,
`AdapLumSampler s5`, `BlurSampler s3` (TLAD noise), `JitterSampler s6`, `StencilCopySampler s7`,
GBuffer depth/stencil `s0/s1`.

Reconstructed RAGE IV postfx order:

1. **Exposure measurement** - PS4: 4x4 box average of HDR, `avg * Exposure * c222.x` (c222.x is a host constant, presumably 1/16) [V/I].
2. **Adaptation** - PS5: temporal lerp of measured vs adapted luminance, clamped to `[AdaptedLumMin, AdaptedLumMax]` [V].
3. **Bloom pyramid** - PS6 (max-of-4 downsample), PS3 (4-tap average downsample), PS2 (luminance),
   PS7/PS8 (dual-sigma local-contrast bloom), `Bloom.asm` (7-tap positive-delta blur) [V].
4. **Composite** - PS26: bloom add -> exposure -> tonemap -> grading -> gamma [V].

---

## 2. Tonemap - exact reconstruction (PS26 lines 197-229)

Registers: `c66.x = Exposure E`, `c81 = ToneMapParams T`, `c82 = deSatContrastGamma G`,
`c83 = ColorCorrect CC`, `c84 = ColorShift CS`, `s5 = adapted luminance EL`.

```asm
texld r1, c1.x, s5          // EL = adapted luminance (1x1)
rcp  r0.w, r1.x
mul  r0.w, r0.w, c81.y      // A = T.y / EL
rcp  r1.x, r0.w
mul  r1.x, r1.x, c81.x      // T.x * EL / T.y
texld r2, v0, s4           // B = bloom
mad  r1.xyz, r2, c66.x, -r1.x   // r1 = B*E - T.x*EL/T.y
mul  r2.xyz, r1, c81.z
mul  r2.xyz, r2, c2.x       // c2.x = 0.25
cmp  r1.xyz, r1, r2, c1.x   // max(r1,0) select
mad  r0.xyz, r3, c66.x, r1   // c = scene*E + bloomAdd
mul  r1.xyz, r0.w, r0
dp3  r1.x, r1, c1.yzww      // L = dot(A*c, (0.2125, 0.7154, 0.0721))
mad  r0.xyz, r0, r0.w, -r1.x
mad  r0.xyz, c82.x, r0, r1.x
mul  r0.w, r1.x, c84.w
mul  r1.yzw, r0.w, c84.xxyz
mov_sat r2.x, r0.w
mad  r0.xyz, c84, -r0.w, r0
mad  r0.xyz, r2.x, r0, r1.yzww
mul  r0.xyz, r0, c83
add  r0.xyz, r0, r0
mov_sat r1.x, r1.x
add  r0.w, -r8.y, c82.z     // r8.y = 1 -> G.z - 1
pow  r2.x, r1.x, r0.w
mul  oC0.xyz, r0, r2.x
```

Closed form:

```
A  = T.y / EL
ba = 0.25 * T.z * max(B*E - T.x*EL/T.y, 0)          // bloom add
c  = A * (hdr*E + ba)
L  = dot(c, (0.2125, 0.7154, 0.0721))
c  = G.x*(c - L) + L                                 // saturation around luma
w  = L * CS.w
c  = lerp(c, w*CS.xyz, saturate(w))                  // colour shift, luma-weighted
c  = 2 * CC.xyz * c
c  = c * pow(saturate(L), G.z - 1)                   // luma gamma
```

Properties worth stating explicitly:

- **There is no filmic shoulder, no white point, no toe.** The "tonemap" is `exposure normalization + saturation + colour shift + colour correct + x2 + luma gamma`. Highlights are handled only by `pow(saturate(L), G.z-1)` (which for `G.z = 2.2` is `L^1.2` after the leading `L`), i.e. a soft luma compression, not a curve with an asymptote [V].
- Luma weights are Rec.601-ish: `0.2125 / 0.7154 / 0.0721` (same triple reused in PS2 and in the stipple filter).
- The `x2` after `ColorCorrect` means a neutral `CC = (0.5,0.5,0.5)` is identity [I].
- The bloom threshold is **relative to adapted luminance** (`T.x*EL/T.y`), not an absolute number [V].
- `T.x, T.y, T.z` are timecyc/engine parameters; the asm proves the algebra, not their values [I].

---

## 3. Auto-exposure - exact reconstruction (PS4, PS5)

**PS4 (measure)** [V]:

```asm
def c1, 0.5, 1.5, -1.5, -0.5
16 x texld at v0 + TexelSize * (±0.5/±1.5)   // 4x4 box
sum(r2.x) * Exposure * c222.x
```

It is the **arithmetic mean of 16 linear HDR samples**, not a log average. `c222.x` is a host constant (1/16 expected) [I].

**PS5 (adapt)** [V]:

```asm
add r0.x, c72.x, c72.x        // 2*AdaptTime
rsq r0.x, r0.x               // 1/sqrt(2*AdaptTime)
mul r0.x, r0.x, c66.x        // * ElapsedTime
min r1.x, r0.x, 1            // f = min(dt/sqrt(2*AdaptTime), 1)
adap = tex(AdapLumSampler); cur = tex(CurLumSampler)
r3.x = lerp(cur, adap, f)
r1.x = clamp(cur,  Min, Max)
r1.y = clamp(r3.x, Min, Max)
cmp  oC0 = (AdaptTime >= -1) ? r1.y : r1.x
```

`AdaptTime = timecyc LumDelay * 10` (asm comment). The rate is therefore **`dt / sqrt(2*AdaptTime)`**, i.e. a sqrt-time constant, frame-rate dependent through `dt`. The `-1` sentinel disables adaptation for zero-delay weathers (the asm comment says `-0.9999999` is used instead of `-1` to fix flicker).

---

## 4. Bloom - exact reconstruction

The bloom is **single-scale, local-contrast based** (no 6-mip COD pyramid in the composite).

### 4.1 PS6 - max-of-4 downsample [V]
`max` of 4 taps at (`±0.5, ±0.5`) texels -> half res. A firefly-preserving downsample, not an average.

### 4.2 PS3 - 4-tap average [V]
Four taps around the texel, `sum * 0.25` (def `c0.z = 0.25`), a box downsample.

### 4.3 PS2 - luminance [V]
`dp3 oC0, r0, (0.2125, 0.7154, 0.0721)`.

### 4.4 PS7 / PS8 - "Scalable bloom" [V]
Step in UV = `globalScreenSize.y * globalScreenSize.zw * 0.0018518`
= `(h/w * 0.0018518, 0.0018518)`. At 1920x1080 this is `(0.0010416, 0.0018518)` UV = **2.0 texels x, 2.0 texels y** per ring.

Two Gaussian kernels:

| ring | narrow sigma=1.33 (N) | wide sigma=4.3 (W) |
|---|---|---|
| center | 0.2932482044098259 | +0.09290778895898182 |
| 1 | 0.22394306564588196 | 0.09043987558157364 |
| 2 | 0.09969501558123543 | 0.08342331057487526 |
| 3 | 0.025843481100711958 | 0.07291734780749201 |
| 4 | 0.003894335467257663 | 0.06039368393189297 |
| 5 | - | 0.0473991386808906 |
| 6 | - | 0.03525066121688894 |
| 7 | - | 0.024841674758290057 |
| 8 | - | 0.016588619577573006 |
| 9 | - | 0.010496752439822546 |
| 10 | - | 0.006293833998248673 |
| 11 | - | 0.003575956393107322 |
| 12 | - | 0.0019252505598539797 |

(each ring weight is applied twice, at +offset and -offset)

```hlsl
avg = N.center*t0 + sum_{i=1..4} N_i*(t(+i) + t(-i));
out = avg + W.center*max(t0-avg,0)
        + sum_{i=1..12} W_i*(max(t(+i)-avg,0) + max(t(-i)-avg,0));
```

So the **narrow blur is the local reference level** and the **wide kernel spreads only the excess above it**. No absolute threshold exists in this pass - the local average is the threshold. PS7 and PS8 differ only in the sign encoding of the offsets.

### 4.5 Bloom.asm - 7-tap cross positive-delta blur [V]
Fixed radius = 1 texel (TexelSize), taps at ±1, ±2, ±3 on each axis:

```asm
def c0, 0.9, 0.8, 0.7, 0.172413796    // 0.172413796 = 1/5.8
center = tex(v0);
acc = 0;
acc += 0.9 * max(tap(±1x) - center, 0);  // both signs
acc += 0.8 * max(tap(±2x) - center, 0);
acc += 0.7 * max(tap(±3x) - center, 0);
out = center + acc * 0.172413796;
```

`1/5.8 = 1/(1 + 2*(0.9+0.8+0.7))`: the normalization assumes the center has weight 1.

### 4.6 Composite (PS26)
`c = A*(hdr*E + 0.25*T.z*max(B*E - T.x*EL/T.y, 0))` - bloom is added in scene-linear before exposure normalization.

### 4.7 Mip chain
Not provable from asm alone: the render targets and their sizes live in the game's C++ PostFX code, which is not in this SDK. What the asm proves: at least two downsample passes (PS6 max, PS3 box), one blur pass for the bloom source (PS7/PS8), and one fixed-radius cross blur (`Bloom.asm`). Treat "how many mips" as **[I]**.

---

## 5. Colour grading - exact reconstruction (PS26)

Three stages, all inside PS26:

1. **Saturation** (line 215): `c = G.x*(c - L) + L`. `G.x = 1` is identity; `G.x < 1` desaturates. (Despite the name `deSatContrastGamma`, x multiplies chroma.)
2. **ColourShift** (lines 217-221): `w = L*CS.w`; `c = lerp(c, w*CS.xyz, saturate(w))`. A luma-proportional hue push, weighted by its own magnitude - bright pixels get shifted more.
3. **ColorCorrect + gamma** (lines 222-228): `c *= CC.xyz`, `c *= 2`, `c *= pow(saturate(L), G.z-1)`.

No lift/gamma/gain, no contrast S-curve, no channel mixer: RAGE IV's grade is **saturation -> luma shift -> RGB gain -> luma gamma**.

---

## 6. Shadow filtering

### 6.1 Vanilla (`Original_Shadow_Filter.asm`, ported from 1.0.4.0) [V]
4-tap rotated PCF on the cascade atlas (`s15 = gShadowZSamplerDir`):

```
theta = frac((3*W*u + 7.138*H*v) / (2*pi) + 0.5) * 2*pi - pi
offsets (x texel scale = 3):
  (-0.25*sin, -0.25*cos)
  ( 0.75*sin,  0.75*cos)
  (-0.50*cos, -0.50*sin)
  ( 1.00*cos, -1.00*sin)
each tap: binary depth compare; result = 0.25 * sum(4 booleans)
```
That is only 5 possible penumbra levels (0, 0.25, 0.5, 0.75, 1).

### 6.2 Custom (`Custom_Shadow_Filter.asm`) [V]
16-tap Vogel disk, rotated by blue noise (`theta = blueNoise(u*k, v*k).z * 2*pi`):

```
( 0.189936, 0.027087) (-0.212612, 0.233913) ( 0.047718,-0.366684) ( 0.297731, 0.398260)
(-0.509063,-0.065287) ( 0.507855,-0.287598) (-0.152306, 0.642612) (-0.302402,-0.580507)
( 0.697802, 0.277117) (-0.699096, 0.321096) ( 0.356514,-0.706642) ( 0.266890, 0.836019)
(-0.751586,-0.416099) ( 0.910294,-0.170145) (-0.534347, 0.805859) (-0.113327,-0.949003)
```
max radius ~0.956 texels, 16 hardware-compared taps -> 1/16 = 6.25% penumbra steps.

### 6.3 Contact hardening / PCSS (`Contact_Hardening_Shadows.asm`) [V]
Same 16 Vogel taps, but the radius is derived per pixel:

```
c138 = {500, 10, 1.5, 2}     // lightSize, maxBlur, minBlur, extraBias
c139 = {1000, 0, 0, 0}       // shadowmap depth offset

8 taps -> blockers (sample > receiver): blockerSum, blockerCount
if (blockerCount > 0):
    avgBlocker = blockerSum / blockerCount
    penumbra   = |avgBlocker - receiver| / (1000 - avgBlocker) * 500
else penumbra = 0
radiusTexels = clamp(penumbra + 1.5, 1.5, 10) * <cascade scale>
radiusTexels = max(radiusTexels, 1.5)
receiverDepth += (radiusTexels - 1.5) * <cascade scale> * c53.z * 2.0 * c223.y
8 taps -> receivers at the new radius
```

The `1000` offset and the negative depth sign are explicitly there to avoid a division by zero ("Shadowmap depth sign is inverted and offset..." - asm comment).

---

## 7. Side-by-side: RAGE IV vs skygfx_plus

| Aspect | RAGE IV (asm evidence) | skygfx_plus | Divergence |
|---|---|---|---|
| Tonemap curve | `c * L^(G.z-1)`, no shoulder/toe, no white point (PS26:224-228) | Hable/U2: `((x(Ax+CB)+DE)/(x(Ax+B)+DF)) - E/F`, A=0.22 B=0.30 CB=0.03 D∈[0.18,0.55] E=0.01 F=0.30 (`TonemapPass.hlsl:72-87`) | Different family: RAGE has no filmic shoulder; ours has no luma gamma |
| Output encode | `pow(saturate(L), gamma-1)` (log-domain-ish, no sRGB OETF) | sRGB OETF polynomial `s*(1.063-0.063*s)`, s=sqrt(c) (`TonemapPass.hlsl:139-143`) | RAGE gamma is luma-only; ours is per-channel sRGB |
| Exposure | `A = T.y/EL` (divide by adapted luminance) (PS26:199-200) | `autoExp = clamp(key/lum, min, max)`, `key = 1.03 - 2/(2+log2(lum+1))` (`TonemapPass.hlsl:299-301`) | RAGE is a plain reciprocal; ours is a key-based curve (same shape as GTA V exposure) |
| Adaptation | `f = min(dt/sqrt(2*AdaptTime), 1)`, `AdaptTime = LumDelay*10`, clamp `[Min,Max]` (PS5) | `adapted = prev + s*(measured-prev)`, s = clamped `tonemapAdaptSpeed` (0.12 default), hysteretic A/B (`LuminanceAdapt.hlsl:41-42`) | RAGE rate is sqrt-time; ours is linear in a fixed per-frame speed |
| Luminance measure | 4x4 box mean of linear HDR (PS4) | 8x8 RT, 4x4 taps per tile of `dot(c,(0.2126,0.7152,0.0722))` (`LuminanceReduce.hlsl`) | Same idea; ours is two-stage, RAGE is one 16-tap pass |
| Bloom model | Local-contrast: narrow sigma=1.33 average as threshold, wide sigma=4.3 spread of the excess (PS7/PS8), plus fixed 7-tap positive-delta blur (Bloom.asm) | COD pyramid: extract (threshold 1.0, soft knee 0.5, Karis) -> 2-6 mip downsample -> tent upsample, additive composite intensity 0.8 (`postfx.cpp:4539-4618`) | Fundamentally different: RAGE is threshold-free/relative; ours is absolute-threshold multi-scale |
| Bloom threshold | Relative to adapted luminance: `T.x*EL/T.y` (PS26:204) | Absolute `bloomThreshold = 1.0` default (`main.cpp:4354`) | RAGE auto-scales with exposure; ours does not |
| Bloom normalization | `0.25*T.z` on the positive excess; `1/5.8` in Bloom.asm | Pyramid sum, then `bloomIntensity` | RAGE is energy-conserving-ish per pass; ours accumulates all mips |
| Grading | saturation -> luma-weighted ColorShift -> ColorCorrect -> x2 -> luma gamma (PS26) | 3x4 colour matrix (`gradingPS.hlsl:17-21`) + brightness/contrast/lift/S-curve (`TonemapPass.hlsl:155-185`) + warm/cool filmic grade (`:208-236`) | RAGE has no contrast curve; ours has no colour-shift stage |
| Our "GTA IV" filter | (this is the real chain above) | `FilterGTAIV`: Uncharted2 with A=0.15 B=0.50 C=0.10 D=0.20 E=0.02 F=0.30, then `pow(1/gamma)`, vignette (`ColorFilter_CrossMix.hlsl:104-143`) | Our IV-named path is a U2 variant, **not** the RAGE chain |
| Shadows | Vanilla 4-tap rotated PCF; 16-tap Vogel; PCSS contact hardening (snippets) | None of our own: game stencil shadows; `shadowContract.cpp` only manages render state | No PCF/PCSS in our code to compare |

---

## 8. Top 5 changes worth porting (with exact constants)

Ranked by value to this project (SM3.0, D3D9, RW 3.6).

### 1. Add a "RAGE IV" tonemap operator (operator 6) - the real GTA IV look
Today our IV path is a U2 variant. The real operator is cheap (no exp/log) and exactly specified:

```
A  = 1.0;                      // T.y/EL with T.y=1 - use our adapted luminance
ba = 0.25 * 1.0 * max(bloom*E - 1.0*EL, 0);
c  = A * (hdr*E + ba);
L  = dot(c, (0.2125, 0.7154, 0.0721));
c  = 1.0*(c - L) + L;           // G.x = 1 (identity) unless the timecyc grade says otherwise
w  = L * 1.0;                  // CS.w
c  = lerp(c, w*CS.xyz, saturate(w));
c  = 2.0 * CC.xyz * c;          // CC = (0.5,0.5,0.5) is identity
c  = c * pow(saturate(L), 2.2 - 1.0);
```
Constants: luma `(0.2125, 0.7154, 0.0721)`, bloom scale `0.25`, final scale `2.0`, default gamma `2.2` (→ exponent `1.2`), neutral `CC = 0.5`, neutral `CS = (1,1,1,0)`.
No new RT, no new state - it slots into `TonemapPass.hlsl` next to `RageTonemap`.

### 2. Make the bloom threshold relative to adapted luminance
Replace the absolute `bloomThreshold = 1.0` gate in `Bloom_Extract` by `threshold * EL` (or `T.x*EL/T.y` as in PS26:204). Constants: `T.x = 1.0`, `T.y = 1.0`, `EL` = our 1x1 adapted luminance. Effect: bloom behaves identically at day and night exposure instead of only in bright scenes.

### 3. Add the RAGE local-contrast bloom as a second bloom mode
Exact constants (section 4.4): 12-ring Gaussian with `W = {0.09290778895898182, 0.09043987558157364, 0.08342331057487526, 0.07291734780749201, 0.06039368393189297, 0.0473991386808906, 0.03525066121688894, 0.024841674758290057, 0.016588619577573006, 0.010496752439822546, 0.006293833998248673, 0.003575956393107322, 0.0019252505598539797}` and `N = {0.2932482044098259, 0.22394306564588196, 0.09969501558123543, 0.025843481100711958, 0.003894335467257663}`, radius step `0.0018518` (UV) per ring. One pass, one RT, no mip chain - much cheaper than our 2-6 mip pyramid and gives the IV "glow around bright local contrast" look. Also port the cheap 7-tap: weights `(0.9, 0.8, 0.7)`, normalize `0.172413796`.

### 4. Sqrt-rate eye adaptation
In `LuminanceAdapt.hlsl`, replace `s = saturate(adaptSpeed)` by
`s = min(dt * adaptSpeed / sqrt(2.0 * adaptTime), 1.0)`, with `adaptTime = LumDelay * 10` (timecyc, default ~10) and the hard clamps `AdaptedLumMin` / `AdaptedLumMax`.
Constants: `2.0` (the doubling), `10.0` (LumDelay scale), sentinel `-0.9999999` for "adaptation off".
Effect: adaptation speed stops depending on frame rate and matches RAGE's settling.

### 5. 16-tap Vogel disk constants (reusable in SSAO/soft shadows)
The 16 offsets in section 6.2 (max radius 0.956), rotated by
`theta = blueNoise(u*k, v*k).z * 2*pi`, averaged as `1/16` (6.25% steps), plus PCSS radius
`clamp(|avgBlocker - receiver| / (1000 - avgBlocker) * 500, 1.5, 10)` texels with light size `500`,
extra bias `2`, depth offset `1000`.
Our project has no shadowmap filter to replace (stencil shadows), but the Vogel constants + the
penumbra formula are directly reusable in the SSAO denoiser and any future shadow pass.

---

## 9. Caveats

- Constant **values** for `T`, `G`, `CC`, `CS`, `E`, `AdaptTime`, `AdaptedLumMin/Max` are engine/timecyc data, not in the asm. Only the algebra is proven here.
- Mip count and RT formats of the bloom chain live in GTA IV's C++ postfx code - not in this SDK.
- The shadow snippets are fragments pasted into `gta_defaultPS*`; host constants (`c53`, `c112`, `c223`, `r20`) come from that surrounding shader.
