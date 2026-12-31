// BloomPyramid.hlsl - physically-inspired bloom pyramid (ps_3_0)
// One source, four entry points; CSOs wired through fast_build.py multi_entry:
//   main_extract    -> Bloom_Extract.cso    (IDR_BLOOM_EXTRACT    270)
//   main_downsample -> Bloom_Downsample.cso (IDR_BLOOM_DOWNSAMPLE 271)
//   main_upsample   -> Bloom_Upsample.cso   (IDR_BLOOM_UPSAMPLE   272)
//   main_composite  -> Bloom_Composite.cso  (IDR_BLOOM_COMPOSITE  273)
//
// Consumer: DrawBloom (postfx.cpp). Contracts per bind site:
//   extract    s0 = scene; c0 = (threshold, softThreshold, karisOn, invSizePx)
//   downsample s0 = previous mip; c0 = (mipLevel, filterRadius, invSizePx, 0)
//              mipLevel 0 = first (Karis) downsample
//   upsample   s0 = smaller mip; c0 = (filterRadius, invSizePx, 0, 0)
//              drawn ONE/ONE into the larger mip: the accumulation is the
//              C++ lane's blend, this shader emits the tent-upsampled colour
//   composite  s0 = scene, s1 = fully upsampled pyramid
//              c0 = (intensity, saturation, blendMode, 0)
//
// invSizePx is 1/srcWidth only (single component). The y tap uses the same
// value: the front buffer is the 2048x2048 padded raster in the worst case
// and the bloom mips are square-ish derivations of the camera, so the extra
// y error is sub-texel for the low-pass filters here. Documented, not hidden.

sampler2D srcTex : register(s0);
sampler2D bloomTex : register(s1);

uniform float4 passParams : register(c0);

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

inline float Luma709(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

// ---------------------------------------------------------------------------
// HDR safety guard for every pyramid tap and the composite output.
//
// Why max()/min() and NOT a literal `(x == x)` NaN test:
//   `(x == x) ? x : 0.0` is CONSTANT-FOLDED to `x` by fxc 9.29.952 (ps_3_0).
//   Proved with /Fc on a probe shader: the test emitted zero instructions and
//   the value passed through unchanged (`max`/`add` only, no cmp). It is dead
//   code in SM3.0, so it cannot guard anything.
//   D3D9 SM3.0 `max dst, src0, src1` is defined as
//       dst = (src0 >= src1) ? src0 : src1
//   so when src0 is NaN the unordered compare is false and max() returns
//   src1. `max(c, 0)` is therefore a real NaN -> 0 guard on this pipeline,
//   and it drops negative HDR exactly like the old downstream max(col,0).
//   min(..., 16.0) then bounds Inf / un-cleared-mip garbage; its src0 is the
//   finite max() result, so no NaN can reach min().
//
// BLOOM_HDR_MAX = 16.0: 4x the tonemap white point (TonemapPass W=4.0,
// RAGE/marked white point f(4)=1) and above the whole legal graded range
// (white-frame analysis: ~2.4 pre-tonemap at exp 0.405; extract threshold
// 1.10 * composite intensity 0.80). Bit-exact for every value in [0, 16];
// it only clips out-of-range HDR (values > 16, Inf, or garbage/uninitialised
// A16B16G16R16F mip texels that would otherwise flow unbounded into the
// tonemap).
// ---------------------------------------------------------------------------
#define BLOOM_HDR_MAX 16.0

inline float3 BloomSafe(float3 c)
{
    return min(max(c, 0.0), BLOOM_HDR_MAX);
}

// COD-style soft-knee prefilter: smooth threshold plus a hard cut above it.
inline float3 Prefilter(float3 c, float threshold, float softKnee)
{
    float br = max(c.r, max(c.g, c.b));
    float knee = max(softKnee, 1e-5);
    float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-5);
    float contrib = max(soft, br - threshold) / max(br, 1e-5);
    return c * max(contrib, 0.0);
}

// Karis average weight: dims single hot pixels so a sun glint or specular
// spark cannot dominate a whole mip.
inline float KarisWeight(float3 c)
{
    return 1.0 / (1.0 + Luma709(c));
}

// ---------------------------------------------------------------------------
// Extract: scene -> mip0 (half res), 2x2 box with soft knee + Karis.
// ---------------------------------------------------------------------------
float4 main_extract(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float2 o = max(passParams.w, 1e-7) * 0.5;   // half a source texel

    float4 t0 = tex2D(srcTex, uv + float2(-o.x, -o.y));
    float4 t1 = tex2D(srcTex, uv + float2( o.x, -o.y));
    float4 t2 = tex2D(srcTex, uv + float2(-o.x,  o.y));
    float4 t3 = tex2D(srcTex, uv + float2( o.x,  o.y));

    // Sanitise the 4 scene taps BEFORE Prefilter/Karis: a NaN or Inf scene
    // texel would otherwise survive the prefilter multiply and poison a mip.
    float3 c0 = Prefilter(BloomSafe(t0.rgb), passParams.x, passParams.y);
    float3 c1 = Prefilter(BloomSafe(t1.rgb), passParams.x, passParams.y);
    float3 c2 = Prefilter(BloomSafe(t2.rgb), passParams.x, passParams.y);
    float3 c3 = Prefilter(BloomSafe(t3.rgb), passParams.x, passParams.y);

    float w0 = 1.0, w1 = 1.0, w2 = 1.0, w3 = 1.0;
    if (passParams.z >= 0.5)
    {
        w0 = KarisWeight(c0);
        w1 = KarisWeight(c1);
        w2 = KarisWeight(c2);
        w3 = KarisWeight(c3);
    }
    float3 col = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3) / max(w0 + w1 + w2 + w3, 1e-5);
    return float4(col, 1.0);
}

// ---------------------------------------------------------------------------
// Downsample: mip i-1 -> mip i, 2x2 box. mipLevel 0 gets the Karis weighting
// (first downsample, still close to the HDR scene); later mips are plain.
// ---------------------------------------------------------------------------
float4 main_downsample(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float radius = max(passParams.y, 0.0);
    float2 o = max(passParams.z, 1e-7) * (0.5 * max(radius, 1.0));

    float4 t0 = tex2D(srcTex, uv + float2(-o.x, -o.y));
    float4 t1 = tex2D(srcTex, uv + float2( o.x, -o.y));
    float4 t2 = tex2D(srcTex, uv + float2(-o.x,  o.y));
    float4 t3 = tex2D(srcTex, uv + float2( o.x,  o.y));

    // Clamp before the Karis weights: the weights divide by (1 + Luma), and a
    // NaN/Inf mip texel would turn every weight into NaN (NaN propagates as
    // black/garbage in SM3.0). BloomSafe maps NaN -> 0 and bounds [0, 16];
    // a positive-weighted average of values in [0, 16] stays in [0, 16], so
    // the output needs no extra clamp.
    float3 s0 = BloomSafe(t0.rgb);
    float3 s1 = BloomSafe(t1.rgb);
    float3 s2 = BloomSafe(t2.rgb);
    float3 s3 = BloomSafe(t3.rgb);

    float w0 = 1.0, w1 = 1.0, w2 = 1.0, w3 = 1.0;
    if (passParams.x < 0.5)
    {
        w0 = KarisWeight(s0);
        w1 = KarisWeight(s1);
        w2 = KarisWeight(s2);
        w3 = KarisWeight(s3);
    }
    float3 col = (s0 * w0 + s1 * w1 + s2 * w2 + s3 * w3)
               / max(w0 + w1 + w2 + w3, 1e-5);
    return float4(col, 1.0);
}

// ---------------------------------------------------------------------------
// Upsample: smaller mip -> larger mip (2x), 3x3 tent, ONE/ONE accumulate.
// ---------------------------------------------------------------------------
float4 main_upsample(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float2 t = max(passParams.y, 1e-7) * max(passParams.x, 1.0);

    float3 col = float3(0.0, 0.0, 0.0);
    col += tex2D(srcTex, uv + float2(-t.x, -t.y)).rgb * 1.0;
    col += tex2D(srcTex, uv + float2( 0.0, -t.y)).rgb * 2.0;
    col += tex2D(srcTex, uv + float2( t.x, -t.y)).rgb * 1.0;
    col += tex2D(srcTex, uv + float2(-t.x,  0.0)).rgb * 2.0;
    col += tex2D(srcTex, uv + float2( 0.0,  0.0)).rgb * 4.0;
    col += tex2D(srcTex, uv + float2( t.x,  0.0)).rgb * 2.0;
    col += tex2D(srcTex, uv + float2(-t.x,  t.y)).rgb * 1.0;
    col += tex2D(srcTex, uv + float2( 0.0,  t.y)).rgb * 2.0;
    col += tex2D(srcTex, uv + float2( t.x,  t.y)).rgb * 1.0;
    // One guard on the tent sum instead of 9 per-tap guards: all weights are
    // positive and sum to 16, so clamping the /16 result is bit-exact for any
    // taps already in [0, 16] (the pyramid's legal range) and maps NaN -> 0 /
    // Inf -> 16. A NaN tap zeroes this output pixel rather than poisoning the
    // larger mip through the ONE/ONE accumulation.
    return float4(BloomSafe(col * (1.0 / 16.0)), 1.0);
}

// ---------------------------------------------------------------------------
// Composite: scene + pyramid -> camera raster (full-frame replace; the final
// blend mode lives inside the shader, the draw itself is opaque).
// blendMode 0 = additive (uploaded today), 1 = lerp, 2 = screen.
// ---------------------------------------------------------------------------
float4 main_composite(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 scene = tex2D(srcTex, uv);
    // Guard the pyramid read: an un-cleared or garbage mip must not inject
    // NaN/Inf/out-of-range HDR into the full-frame output written back to the
    // camera raster (the white-frame report ranks this additive composite as
    // the bloom chain's carrier into the tonemap). Exact for [0, 16].
    float3 bloom = BloomSafe(tex2D(bloomTex, uv).rgb);

    // Saturation on the bloom contribution only (1 = unchanged, 0 = grey).
    float lum = Luma709(bloom);
    bloom = lerp(float3(lum, lum, lum), bloom, saturate(passParams.y));

    float intensity = max(passParams.x, 0.0);
    float3 col;
    if (passParams.z < 0.5)
        col = scene.rgb + bloom * intensity;
    else if (passParams.z < 1.5)
        col = lerp(scene.rgb, bloom, saturate(intensity));
    else
        col = 1.0 - (1.0 - saturate(scene.rgb)) * (1.0 - saturate(bloom * intensity));
    // max(col, 0) already mapped NaN->0 (D3D9 max src0 NaN -> src1); the min
    // caps the composite at BLOOM_HDR_MAX so this pass can never write
    // unbounded HDR into the front buffer. Bit-exact for all legal [0, 16]
    // scene+bloom output; only >16 (or Inf) is clipped.
    return float4(BloomSafe(col), scene.a);
}
