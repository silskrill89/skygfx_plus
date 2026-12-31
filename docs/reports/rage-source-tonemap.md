# RAGE (GTA V) tonemap + exposure math, extracted from real source

Scope: read-only extraction of GTA V's tonemapping, eye adaptation and luminance
reduction, compared against `shaders/ps/TonemapPass.hlsl` (`RageTonemap()` is
currently documented there as **UNVERIFIED**). No `src/` or `shaders/` edits -
this document is the spec for a follow-up fix lane.

Verification tags:

- **[V-RAGE]** verified in real RAGE source (quoted, with `file:line`).
- **[V-PROJ]** verified in this project's source.
- **[CALC]** arithmetic derived from the [V-RAGE] formulas (my computation, not
  a literal from the source).
- **[U]** unverified / not in the source.

## 0. Sources

| Source | Path | Status |
|---|---|---|
| RAGE GTA V shader source | `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/game/shader_source/PostFX/` (`postfx.fx`, `exposureGPU.fx`, `avgLuminanceCompute.fx`), plus `game/shader_source/common.fxh` | **[V-RAGE]** |
| Second copy | `C:/Users/aaaaaaaaa/Downloads/P1/gta5/src/dev_ng` | byte-identical for `postfx.fx`, `exposureGPU.fx`, `avgLuminanceCompute.fx`, `common.fxh`, `PostProcessFX.cpp/.h` (verified with `diff -q`) |
| RAGE C++ defaults | `game/renderer/PostProcessFX.cpp`, `PostProcessFX.h` | **[V-RAGE]** |
| Our shader | `shaders/ps/TonemapPass.hlsl` | **[V-PROJ]** |

The `UNVERIFIED` note at `TonemapPass.hlsl:90-92` ("no RAGE/GTA V tonemap source
is present in E:/SDKs") no longer holds: the source is at the path above.

## 1. The RAGE tonemap curve

### 1.1 Definition  **[V-RAGE]**

`postfx.fx:2881-2891`:

```hlsl
float fullFilmicTonemap(float inputValue, half4 srcFilmic0, half4 srcFilmic1)
{
    float A = srcFilmic0.x;  float B = srcFilmic0.y;
    float C = srcFilmic0.z;  float D = srcFilmic0.w;
    float E = srcFilmic1.x;  float F = srcFilmic1.y;
    return (((inputValue*(A*inputValue+C*B)+D*E)/(inputValue*(A*inputValue+B)+D*F))-E/F);
}
```

Numbered:

```
(T1)  f(x) = ( x*(A*x + C*B) + D*E ) / ( x*(A*x + B) + D*F ) - E/F
```

with `srcFilmic0 = {A,B,C,D}` and `srcFilmic1 = {E,F,W,_}` (see 1.3).
An identical CPU copy is `PostProcessFX.cpp:4064-4074`, and the pre-factored GPU
form is `common.fxh:2194-2204` (`filmicTweakedTonemap`):

```
(T2)  f(x) = ( x*(A*x + CmulB) + DmulE ) / ( x*(A*x + B) + DmulF ) - EdivF
      CmulB = C*B,  DmulE = D*E,  DmulF = D*F,  EdivF = E/F
```

### 1.2 Default parameter values  **[V-RAGE]**

`PostProcessFX.cpp:11094-11110` (`g_visualSettings.Get(key, default)`):

| Param | Default | Key |
|---|---|---|
| A | 0.22 | `Tonemapping.bright.filmic.A` / `.dark.` |
| B | 0.30 | `...filmic.B` |
| C | 0.10 | `...filmic.C` |
| D | 0.20 | `...filmic.D` |
| E | 0.01 | `...filmic.E` |
| F | 0.30 | `...filmic.F` |
| W | 4.00 | `...filmic.W` (white point) |
| exposure | bright `-2.0`, dark `+1.0` | `...filmic.exposure` |

A second, older default set exists in the param block constructor
(`PostProcessFX.h:308-309`): `m_filmicParams[0] = (0.22, 0.15, 0.10, 0.40)`,
`m_filmicParams[1] = (0.01, 0.30, 3.0, 0.0)` - i.e. B=0.15, D=0.40, W=3.0. These
are pre-load values only; `UpdateVisualDataSettings()` overwrites them with the
table above. Timecycle keyframes can override all of them per frame
(`PostProcessFX.cpp:7585-7634`, `TCVAR_POSTFX_TONEMAP_FILMIC_*`).

### 1.3 Per-frame parameter derivation  **[V-RAGE]**

`postfx.fx:2894-2913` (`getFilmicParams`), called at `postfx.fx:3168` and
`postfx.fx:3573`:

```
(T3)  t        = saturate(exposure * TonemapParams.x + TonemapParams.y)
(T4)  srcFilmic0 = lerp(BrightTonemapParams0, DarkTonemapParams0, t)
(T5)  srcFilmic1 = lerp(BrightTonemapParams1, DarkTonemapParams1, t)
(T6)  fp0.z    = 1 / f(srcFilmic1.z)          // = 1/f(W)  "ooFilmicToneMappedWhitePoint"
(T7)  fp0.w    = 1 / srcFilmic1.z             // = 1/W     "ooWhitePoint"
(T8)  fp1      = ( C*B, D*E, D*F, E/F )
```

`TonemapParams` is filled on the CPU (`PostProcessFX.cpp:7636-7645`):

```
(T9)  range       = (darkExposure == brightExposure) ? 1 : (darkExposure - brightExposure)
(T10) t           = saturate((currentExposure - brightExposure) / range)   // same t as T3
(T11) TonemapParams = ( 1/range, -brightExposure/range )
```

With the defaults (bright -2.0, dark +1.0): range = 3, `TonemapParams = (0.3333, 0.6667)`,
so `t = (exposure + 2)/3` where `exposure` is log2 exposure.

### 1.4 Application  **[V-RAGE]**

`common.fxh:2208-2214`:

```
(T12) x  = max(0, sampleColor * exposure)        // exposure = 2^finalExposure
(T13) y  = f(x) * fp0.z                          // fp0.z = 1/f(W)
(T14) out = saturate(y)
```

`exposure` is `GetExposure(IN.tex) = IN.tex.z` (`postfx.fx:1597-1600`), and
`IN.tex.z` is set in the composite VS as `Pow2Exposure.x` = `2^finalExposure`
(`postfx.fx:1123-1125`). `IN.tex1` (same VS) = `Pow2Exposure.y` = `finalExposure`
in log2 space, and is what feeds T3.

After the tonemap the composite does colour correction and gamma
(`postfx.fx:3169-3170`, `3211`, `3227-3228`):

```
(T15) c = ApplyColorCorrection(c)     // postfx.fx:1651-1667, in LINEAR space
(T16) c = ragePow(c, Gamma)           // Gamma = 1/2.2 default (PostProcessFX.cpp:7670, PostProcessFX.h:301)
(T17) c = saturate(c); c.a = dot(c.rgb, (0.299,0.587,0.114))
```

Note T15: RAGE grades **before** the gamma encode. `PS_Simple`
(`postfx.fx:3564-3583`) uses `pow(toneMappedColour, 0.4545)` instead of
`ragePow(c, Gamma)` - a plain 2.2 gamma, not the sRGB piecewise OETF.

### 1.5 Shape of the default curve  **[CALC]**

Defaults A=0.22 B=0.3 C=0.1 D=0.2 E=0.01 F=0.3 W=4:

- `f(0) = 0` exactly (`D*E/(D*F) - E/F = 0`).
- `f(4) = 0.728592`, so the normalization factor `fp0.z = 1/f(4) = 1.37260`.
- Toe slope at 0: `f'(0) = (C*B*D*F - D*E*B)/(D*F)^2 = 0.33333`; after normalization
  `0.4575`. **RAGE's toe is compressive, not linear.**
- Denominator roots for D=0.2: `x = -0.2434`, `x = -1.1202` - both negative, so
  the `max(0, ...)` in T12 keeps it finite.

| x | RAGE `saturate(f(x)/f(4))` | our `RageTonemap(x)` **[V-PROJ]** |
|---|---|---|
| 0.1 | 0.0614 | 0.1000 |
| 0.25 | 0.1688 | 0.2500 |
| 0.5 | 0.3272 | 0.5000 |
| 0.8 | 0.4737 | 0.7345 |
| 1.0 | 0.5506 | 0.8170 |
| 2.0 | 0.7939 | 0.9306 |
| 4.0 | 1.0000 | 0.9400 |
| 8.0 | 1.0000 (saturated) | 0.9400 |

Values are for a neutral input (r=g=b) so the desat ramp is a no-op; both
operators are applied per channel before any desaturation.

Our curve is far brighter in the shadows/mids and never reaches the white point.

## 2. Exposure / eye adaptation

### 2.1 Target exposure  **[V-RAGE]**

`postfx.fx:1910-1924` (`CalculateTargetExposure`):

```
(E1) target = exposureCurveA * pow(currentLum, exposureCurveB) + exposureCurveOffset
(E2) target += exposureTweak
(E3) target = clamp(target, exposureMin, exposureMax)
(E4) target += abs(target) * exposurePush * sign(target)
(E5) target = clamp(target, exposureMin, exposureMax)
```

Parameter sources (`PostProcessFX.cpp:4223-4226`, `11210-11226`,
`PostProcessFX.h:319-332`):

| Uniform | Value | Where |
|---|---|---|
| exposureCurveA | -106.6890744998712 | `Exposure.curve.scale` |
| exposureCurveB | 0.0041897015173052825 | `Exposure.curve.power` |
| exposureCurveOffset | 104.60364172443734 | `Exposure.curve.offset` |
| exposureTweak | 0 (+ timecycle `TCVAR_POSTFX_EXPOSURE`, + sun tweak §2.5) | `PostProcessFX.cpp:7683`, `8084-8091` |
| exposureMin / Max | -2.3 / 2.0 (timecycle-overridable) | `PostProcessFX.h:319-320`, `7684-7685` |
| exposurePush | 0 (cutscene camera can set it) | `PostProcessFX.h:322`, `7931` |

**[CALC]** Because B is tiny the curve is almost exactly linear in log10:

```
(E6) target ~= (A + Offset) + A*B*ln(lum) = -2.0855 - 1.0290*log10(lum)
     => 2^target ~= 0.236 * lum^(-0.310)
```

i.e. ~1.03 stops of exposure per decade of scene luminance. Sanity check:
lum 0.18 -> target -1.321 -> exposure 0.400.

### 2.2 Adaptation (legacy `postfx.fx` path)  **[V-RAGE]**

`postfx.fx:1926-1960` (`PS_CalculateExposure`):

```
(E7)  multiplier   = saturate(adaptationMult * averageTimestep) / averageTimestep
(E8)  absDiff      = abs(target - prevExposure) * multiplier
(E9)  signDiff     = sign(target - prevExposure)
(E10) absDiff      = min(adaptationMaxStepSize, absDiff)
(E11) if (absDiff <= adaptationMinStepSize || signDiff == 0) final = target
      else { final = prev + absDiff*signDiff*averageTimestep;
             final = signDiff < 0 ? clamp(final, target, prev)
                                  : clamp(final, prev, target); }
(E12) final = clamp(final, exposureMin, exposureMax)
(E13) output = float4(2^final, final, target, currentLum)
```

`adaptationMaxStepSize` = 15.0, `adaptationMinStepSize` = 0.15,
`adaptationMult` (`m_adaptionStepMult`) = 9.0, `adaptationThreshold` = 0.0
(`PostProcessFX.h:330-334`, `11218-11226`). `averageTimestep` and
`averageExposure` are the mean over the last N frames of a history ring
(N = `m_adaptionNumFramesAvg` = 30, `PostProcessFX.cpp:7996-8074`).

`PS_ResetExposure` (`postfx.fx:1962-1968`) snaps to target on camera cuts
(`2^target, target, target, lum`).

### 2.3 Adaptation (GPU path `exposureGPU.fx`)  **[V-RAGE]**

`exposureGPU.fx:119-129`:

```
(G1) target = A*pow(curLum, B) + Offset + Tweak;  target = clamp(target, min, max)
```

(no push term), then `exposureGPU.fx:132-182`:

```
(G2) avgExposure = mean(history[0..historySize-1])
(G3) absDiff  = abs(target - avgExposure) * ADAPTION_STEP_PERCENTAGE * timeStep
(G4) absDiff  = min(ADAPTION_MAX_STEP_SIZE * timeStep, absDiff)
(G5) if (absDiff > ADAPTION_THRESHOLD*timeStep || adaptionActive > 0)
         if (absDiff <= ADAPTION_MIN_STEP_SIZE*timeStep) { new = target; active = 0; }
         else { new = avgExposure + absDiff*sign(target-avgExposure); active = 1; }
     else new = previous frame's exposure (source at (1,0))
(G6) new = clamp(new, EXPOSURE_MIN, EXPOSURE_MAX)
```

and `exposureGPU.fx:229-233` stores `2^exposure` at texel (0,0) ("to save
calculating the power on a per pixel bases in the postfx shader"), with a debug
value `target - avgExposure` at (2,0) (lines 235-239).

### 2.4 Colour compression  **[V-RAGE]**

`PostProcessFX.cpp:7916-7920`: `packScalar = 2^(-exposure) * W` when
`g_useAutoColourCompression` - the HDR range is scaled around the white point.

### 2.5 Sun exposure tweak  **[V-RAGE]**

`PostProcessFX.cpp:8084-8091`:

```
(E14) exposureTweak += sunExposureAdjust * sunVisibility * saturate(dirLightIntensity / 64)
```

## 3. Luminance measurement / downsample

### 3.1 Weights  **[V-RAGE]**

`common.fxh:579`: `#define LumFactors float3(0.2125f, 0.7154f, 0.0721f)` (Rec.709).

### 3.2 HDR -> luminance init pass  **[V-RAGE]**

`postfx.fx:1753-1780` (`PS_Lum4x3Conversion`):

```
(L1) s[i] = dot(tex2D(CurLumSampler, uv_i).rgb, LumFactors)   // 12 taps, 4x3
(L2) s[i] = (isnan(s[i]) || isinf(s[i])) ? 0 : s[i]
(L3) out  = sum(s[0..11]) / 12
```

### 3.3 Box downsample chain  **[V-RAGE]**

All use `getOffset()` (`postfx.fx:1748-1751`) with `LuminanceDownsampleOOSrcDstSize`
(1/srcW, 1/srcH, 1/dstW, 1/dstH), and write the plain mean of the taps:

| Function | Lines | Taps | Divide |
|---|---|---|---|
| `PS_Lum5x5` | 1840-1875 | 25 | /25 |
| `PS_Lum4x5` | 1807-1838 | 20 | /20 |
| `PS_Lum4x3` | 1784-1804 | 12 | /12 |
| `PS_Lum3x3` | 1891-1908 | 9 | /9 |
| `PS_Lum2x2` | 1877-1887 | 4 | /4 |

### 3.4 Compute path  **[V-RAGE]**

`avgLuminanceCompute.fx:31-90`: 16x16 threads (`THREAD_GROUP_SIZE 16`), a
groupshared tree reduction of 256 values per group,

```
(L4) init: L = dot(HDRColorTexture[idx].rgb, LumFactors)
           L = (isnan(L) || isinf(L)) ? 0 : L
(L5) PixCount = 1 / (srcWidth * srcHeight)
(L6) out[group] = (sum of the 256 values) * PixCount       // plain arithmetic mean
```

Note: **no log-average and no geometric mean anywhere** - RAGE averages
luminance linearly.

## 4. What our shader does (context)

**[V-PROJ]** `TonemapPass.hlsl`:

- `FilmicTonemap(x, toe)`, lines 72-87: same rational form as T1 with
  A=0.22, B=0.30, CB=0.03, D=toe (clamped to >=1e-4), E=0.01, F=0.30.
- `RageTonemap(x)`, lines 110-128: **invented** exponential-shoulder curve
  (`K=0.55`, `W=0.94`, slope-1 knee) followed by a highlight desaturation ramp
  (`desat = saturate((luma-0.45)*1.7)`), luma with Rec.601 weights.
- Exposure, lines 286-307: `exposure = c5.x`, optional
  `key = 1.03 - 2/(2+log2(lum+1))`, `autoExp = clamp(key/lum, c7.y, c7.z)`,
  `exposure *= lerp(1, autoExp, c7.w)`.
- Post stages, lines 335-353: `LinearToSRGB` (approx sRGB OETF, coefficients
  1.063 / -0.063), `PostGrade`, `FilmicGrading`, black lift, `PivotCurve`.
- `RageTonemap` is selected by `c8.w >= 0.5`; `postfx.cpp:2773` uploads
  `c8.w = 0.0`, so it is currently dead code.

## 5. Differences: our `RageTonemap()` vs RAGE

Everything below is a real deviation from [V-RAGE].

| # | Item | Ours | RAGE | Severity |
|---|---|---|---|---|
| 1 | Curve family | exponential shoulder `K + (W-K)*(1-exp(-t/(W-K)))` | rational filmic T1 | **high** - not the same operator at all |
| 2 | Toe | exactly linear below K=0.55 | rational toe, slope 0.457 at 0 (after normalization) | high |
| 3 | White point | W=0.94 as the shoulder asymptote | W=4.0, used only to normalize by `1/f(W)`; output saturates at 1 | high |
| 4 | Knee | explicit K=0.55 | none | high |
| 5 | Highlight desat | inside the tonemap (`saturate((luma-0.45)*1.7)`) | not in the tonemap; `ApplyColorCorrection` after it, driven by timecycle `Desaturate` | medium |
| 6 | Luma weights (desat) | Rec.601 (0.299,0.587,0.114) | Rec.709 (0.2125,0.7154,0.0721) | medium |
| 7 | Output clamp | none in `RageTonemap` (saturate later in `LinearToSRGB`) | `saturate()` immediately (T14) | low |
| 8 | Pre-tonemap compression | `SoftKnee` (line 310) runs before both operators | none; only `min(c, 65504)` (`postfx.fx:3165`) | medium |
| 9 | Gamma | approx sRGB OETF | `pow(c, 1/2.2)` (`postfx.fx:3211`) | medium |
| 10 | Grade order | grade AFTER gamma encode | grade BEFORE gamma (`postfx.fx:3170`) | medium |
| 11 | Exposure curve | `key = 1.03-2/(2+log2(lum+1))`, `E = key/lum` | `E = 2^clamp(A*lum^B+Offset+Tweak, min, max)` | high |
| 12 | Adaptation | `prev + s*(measured-prev)`, s = `tonemapAdaptSpeed` (0.12 default), `LuminanceAdapt.hlsl:41-43` | history mean (30 frames) + min/max step clamp (E7-E12 / G3-G6) | medium |
| 13 | Exposure clamp | `[c7.y, c7.z]` = config-driven, defaults 0.5/2.0 | `[-2.3, 2.0]` in log2 = `[0.203, 4.0]` linear | medium |
| 14 | NaN/Inf handling in luma | none in `LuminanceReduce.hlsl` (guard is later, `lum > 1e-4 && lum < 1e6`) | explicit `(isnan||isinf) ? 0` at every reduce step (L2, L4) | low |
| 15 | Luma weights (measure) | Rec.709 (0.2126,0.7152,0.0722) `LuminanceReduce.hlsl:19` | (0.2125,0.7154,0.0721) | negligible |
| 16 | Exposure application | `c *= exposure` before `SoftKnee` | `max(0, c*exposure)` immediately before the curve | low |

**[CALC]** Exposure comparison at equal measured luminance (RAGE from E6, ours
from the key formula with `keyStrength = 1`):

| lum | RAGE `2^target` | ours `autoExp` |
|---|---|---|
| 0.05 | 0.596 | 1.280 |
| 0.18 | 0.400 | 0.759 |
| 0.50 | 0.293 | 0.513 |
| 1.00 | 0.236 | 0.363 |

Ours is ~2x brighter and has a steeper luminance response (~1.43 stops/decade
measured between 0.18 and 1.0 vs RAGE's 1.03).

## 6. Our Hable-path parameters -> RAGE parameters

`FilmicTonemap()` (`TonemapPass.hlsl:72-87`) is *literally the same formula* as
RAGE's `fullFilmicTonemap` (T1) - the CryEngine `FilmMapping()` constants and the
RAGE defaults coincide.

| Ours | Value | RAGE | Value | Match |
|---|---|---|---|---|
| A (Shoulder Strength) | 0.22 | A | 0.22 | exact |
| B (Linear Strength) | 0.30 | B | 0.30 | exact |
| CB = LinearAngle*B | 0.03 | C*B | 0.10*0.30 = 0.03 | exact |
| D (toeStrength, `c5.y`, clamped 0.18..0.55) | adaptive | D | 0.20 (fixed; bright/dark sets are lerped by `t` instead) | **same slot, different use** |
| E (Toe Numerator) | 0.01 | E | 0.01 | exact |
| F (Toe Denominator) | 0.30 | F | 0.30 | exact |
| - | - | W (white point) | 4.00 | **missing** |
| - | - | `1/f(W)` normalization | 1.3726 | **missing** |
| - | - | `exposure = 2^finalExposure` | - | partially (we multiply by `c5.x`/autoExp) |
| x (input) | `max(c,0)` | x | `max(0, c*exposure)` | same guard |

So the "Hable" path is already ~RAGE minus the white-point normalization, and
the adaptive toe (`D`) is doing the job RAGE gives to the `t`-lerp between the
bright and dark parameter sets.

Side note: the comment at `TonemapPass.hlsl:105-106` says `Hable(0.5) ~ 0.19`.
**[CALC]** `FilmicTonemap(0.5, D)` gives 0.244 at D=0.18, 0.233 at D=0.22,
0.194 at D=0.40, 0.171 at D=0.55 - the quoted 0.19 corresponds to D=0.40 (the
`PostProcessFX.h:308` param-block default), not to the current [0.18, 0.55]
range. Stale number, not a bug.

## 7. Corrected HLSL body (for the follow-up fix lane)

Drop-in replacement for `RageTonemap()` (`TonemapPass.hlsl:110-128`). SM3.0-safe:
no `pow` on a possibly negative base, denominator guarded at the real roots
(T1's denominator has roots at x = -0.2434 and -1.1202 for D=0.2, both excluded by
the caller's `max(c,0)` guard at line 328, plus the explicit `max()` below).

```hlsl
// === RAGE filmic tonemap (GTA V) - VERIFIED against RAGE source ===
// f(x) = (x*(A*x + C*B) + D*E) / (x*(A*x + B) + D*F) - E/F
//   postfx.fx:2881-2891 (fullFilmicTonemap), common.fxh:2194-2214 (filmicToneMap)
// Defaults: PostProcessFX.cpp:11094-11110
//   A=0.22 B=0.30 C=0.10 D=0.20 E=0.01 F=0.30 W=4.00
// The white-point normalization 1/f(W) is RAGE's filmicParams0.z (postfx.fx:2902).
// NOTE: RAGE has NO highlight-desaturation in the tonemap; that lives in
// ApplyColorCorrection (postfx.fx:1651-1667), so the desat ramp was removed here.
float3 RageTonemap(float3 x)
{
    const float A = 0.22;
    const float B = 0.30;
    const float C = 0.10;
    const float D = 0.20;
    const float E = 0.01;
    const float F = 0.30;
    const float W = 4.00;

    const float CmulB = C * B;    // 0.03
    const float DmulE = D * E;    // 0.002
    const float DmulF = D * F;    // 0.06
    const float EdivF = E / F;    // 0.0333333

    // 1/f(W) - the normalization RAGE bakes into filmicParams0.z.
    const float fW = ((W * (A * W + CmulB) + DmulE) / (W * (A * W + B) + DmulF)) - EdivF;
    const float ooFW = 1.0 / fW;  // 1.37260 for the default params

    float3 den = max(x * (A * x + B) + DmulF, 1e-5);
    float3 num = x * (A * x + CmulB) + DmulE;
    return saturate((num / den - EdivF) * ooFW);
}
```

Equivalent, reusing the already-verified-equal `FilmicTonemap` (fewer constants,
same bits except for the `1e-5` guard):

```hlsl
float3 RageTonemap(float3 x)
{
    const float W = 4.00;
    const float ooFW = 1.0 / FilmicTonemap(W, 0.20);   // = 1/0.728592
    return saturate(FilmicTonemap(x, 0.20) * ooFW);
}
```

Optional parity steps for the same lane (each has a cost, decide explicitly):

1. Bypass `SoftKnee` for the RAGE branch (RAGE has no pre-compression).
2. Use `pow(c, 1.0/2.2)` instead of `LinearToSRGB` on the RAGE branch - RAGE does
   a plain 2.2 gamma, not the sRGB piecewise OETF.
3. Grade before gamma if full RAGE ordering is wanted (big look change, affects
   the Hable path too - likely out of scope).
4. Keep the Rec.601 weights only in stages that are meant to be SA-native; use
   Rec.709 (0.2125, 0.7154, 0.0721) anywhere RAGE parity is claimed.
5. If RAGE exposure is wanted too, replace the `key/lum` formula with E1-E5
   (curve A/B/Offset above) and the history-mean adaptation E7-E12; the min/max
   are in log2, so the linear clamp is `[0.203, 4.0]` for the defaults.

## 8. Open items

- The `Gamma` uniform value at runtime depends on `g_gammaFrontEnd` when the
  front-end is up (`PostProcessFX.cpp:7670`); 1/2.2 is the in-game default.
- `ragePow` is a rage-core helper (implementation not in this source drop);
  treated as `pow`.
- Timecycle values (`TCVAR_POSTFX_TONEMAP_FILMIC_*`, `TCVAR_POSTFX_EXPOSURE*`)
  are per-weather data, not in the source; the defaults above are the fallbacks.

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`), `Feature/Common/Assets/Shaders/PostProcessing/`.

- Tonemap is a full **ACES** pipeline, not a filmic curve: RRT + ODT with a baked output-transform LUT and spline parameters (`DisplayMapper.azsl:24-90`, `Aces.azsli`, `BakeAcesOutputTransformLutCS.azsl`), preceded by shaper/look LUT grading.
- Exposure is **histogram auto-exposure in EV100**: log2 luminance histogram (`LuminanceHistogramGenerator.azsl:54-78`), goal exposure `log2(avgLum / middleGray)` clamped to min/max, separate `speedUp`/`speedDown` adaptation (`EyeAdaptation.azsl:43-78`), NaN guard on average luminance.

Verdict: **Atom is better for colour correctness and adaptation behaviour, heavier and less artist-controllable than RAGE's timecycle-parameterised filmic curve.** Port: do not port ACES (3D LUT + more ALU). The reusable ideas are log-space exposure with asymmetric adaptation speeds and the NaN guard - both fit the existing `TonemapPass.hlsl`.
