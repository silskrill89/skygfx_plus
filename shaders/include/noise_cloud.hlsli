// noise_cloud.hlsli - Cloud shadow FBM noise (CloudWorks by Brian Tu) and hash.
// Split out of PBR_Common.hlsl.

#ifndef NOISE_CLOUD_HLSLI_INCLUDED
#define NOISE_CLOUD_HLSLI_INCLUDED

// ---- Cloud noise (CloudWorks by Brian Tu, CC BY-NC-SA 3.0) ----
// Single shared implementation, used by PBR cloud shadows and IBL_SkyCloud.
// NoiseHashSin2 is the frozen legacy sin hash: do NOT swap it for another
// hash family (e.g. Noise.hlsl) without re-validating visual output.
static float NoiseSinSeed = 1618.03398875;
float NoiseHashSin2(float n) { return frac(sin(n / 1873.1873) * NoiseSinSeed); }

float NoiseCloudWorks3D(float3 p) {
    float3 fr = floor(p); float3 ft = frac(p);
    float n = 1153.0 * fr.x + 2381.0 * fr.y + fr.z;
    float nr = n + 1153.0;
    float nd = n + 2381.0;
    float no = nr + 2381.0;
    float v  = lerp(NoiseHashSin2(n), NoiseHashSin2(n + 1.0), ft.z);
    float vr = lerp(NoiseHashSin2(nr), NoiseHashSin2(nr + 1.0), ft.z);
    float vd = lerp(NoiseHashSin2(nd), NoiseHashSin2(nd + 1.0), ft.z);
    float vo = lerp(NoiseHashSin2(no), NoiseHashSin2(no + 1.0), ft.z);
    return lerp(lerp(v, vr, ft.x), lerp(vd, vo, ft.x), ft.y);
}

// ---- analytic filtering (RAGE noise.fxh:42, :101-117) ----------------------
// One octave's footprint `width` is how many lattice cells one pixel spans at
// that octave's frequency. Once a cell approaches the sampling Nyquist it can
// no longer be resolved: it only shimmers, so the octave's amplitude is faded
// out. The window is RAGE's smoothstep(0.2, 0.75, width) (noise.fxh:42).
// width == 0 (uniform input) returns exactly 1, so the legacy fBm is unchanged.
float NoiseOctaveFade(float width)
{
    return 1.0 - smoothstep(0.2, 0.75, width);
}

// Band-limited |x|: the box average of |t| over [x - dx/2, x + dx/2]
// (RAGE noise.fxh:101 `filteredabsintegral`). The exact antiderivative of |t| is
// 0.5 * t * |t|, so the average is (x1*|x1| - x0*|x0|) / (2*dx).
// RAGE substitutes sin(t) * 0.5 * t*t for the antiderivative: same t^2/2
// envelope with an extra high-frequency fade, but it is NOT the integral of |t|
// (its derivative is t*sin(t) + 0.5*t^2*cos(t) = 0.35 at t = 0.5 instead of
// |t| = 0.5, a 30% shift on the noise's mean value). That would change the fBm
// even at zero footprint, so this keeps the exact average - identity when
// dx -> 0 - and gets the band limiting from NoiseOctaveFade per octave.
// dx is guarded: it is 0 for a uniform input and can be huge across a depth
// or UV edge, both of which break the divide.
float NoiseFilteredAbs(float x, float dx)
{
    float d   = clamp(dx, 1e-4, 16.0);
    float x0  = x - 0.5 * d;
    float x1  = x0 + d;
    float avg = (x1 * abs(x1) - x0 * abs(x0)) / (2.0 * d);
    // dx == 0 must return the legacy |x| bit-exactly (no 1e-4 blur residue).
    return lerp(abs(x), avg, step(1e-4, dx));
}

// Screen-space footprint of the noise coordinate, in lattice cells per pixel:
// the longer axis of the pixel's footprint parallelogram. ddx/ddy are legal
// anywhere in ps_3_0 (every consumer of this header is a pixel shader).
// Guarded: derivatives across a depth or UV seam can be arbitrarily large, and
// the fade window is saturated far below the clamp, so clamping changes no
// visible result while keeping every later multiply finite.
float NoiseFootprint3D(float3 p)
{
#if defined(NOISE_CLOUD_NO_DERIVATIVES)
    // Vertex-shader (or other derivative-less) consumer opt-out.
    return 0.0;
#else
    float3 dpx = ddx(p);
    float3 dpy = ddy(p);
    return clamp(max(length(dpx), length(dpy)), 0.0, 16.0);
#endif
}

float NoiseCloudWorksFBM(float3 p) {
    // Footprint in cells per pixel; each octave scales it by its frequency.
    float fp = NoiseFootprint3D(p);

    float  f    = 0.0;
    float  freq = 1.0;
    float  amp  = 0.5000;
    float3 q    = p;

    // The base octave is the cloud body: box-filtered but never faded, or the
    // whole cloud would fade out at distance. The 3 detail octaves fade once
    // their frequency reaches the Nyquist limit (RAGE's fBm2D/octave-fade).
    f += amp * NoiseFilteredAbs(NoiseCloudWorks3D(q), fp);
    q *= 2.01; freq *= 2.01; amp *= 0.5;
    f += amp * NoiseOctaveFade(fp * freq) * NoiseFilteredAbs(NoiseCloudWorks3D(q), fp * freq);
    q *= 2.02; freq *= 2.02; amp *= 0.5;
    f += amp * NoiseOctaveFade(fp * freq) * NoiseFilteredAbs(NoiseCloudWorks3D(q), fp * freq);
    q *= 2.03; freq *= 2.03; amp *= 0.5;
    f += amp * NoiseOctaveFade(fp * freq) * NoiseFilteredAbs(NoiseCloudWorks3D(q), fp * freq);
    return f;
}

#endif // NOISE_CLOUD_HLSLI_INCLUDED
