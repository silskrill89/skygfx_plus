// DOFChain.hlsl - depth-of-field chain (ps_3_0)
// One source, four entry points; CSOs wired through fast_build.py multi_entry:
//   main_coc     -> DOF_CoC.cso     (IDR_DOF_COC     265)
//   main_bokeh   -> DOF_Bokeh.cso   (IDR_DOF_BOKEH   266)
//   main_tent    -> DOF_Tent.cso    (IDR_DOF_TENT    267)
//   main_combine -> DOF_Combine.cso (IDR_DOF_COMBINE 268)
//
// Consumer: DrawDOF (postfx_fx_passes.cpp). Contracts per bind site:
//   CoC     s0 = scene (front buffer raster), s1 = depth (g_ssaoDepthTex, INTZ)
//           c0 = A {nearBlurProj, focalNearProj, focalFarProj, farBlurProj} (BP 4-plane, projected depth space)
//           c1 = B {dofAmount, invNearRange, invFarRange, 0}
//           out.rgb = scene, out.a = normalised CoC 0..1
//   Bokeh   s0 = CoC half-res; c0 = (bokehRadius, 1/halfW, 1/halfH, 0)
//           c3 = (feather, 0, 0, 0)
//   Tent    s0 = bokeh half-res; c0 = (1/halfW, 1/halfH, 0, 0)
//   Combine s0 = scene, s1 = tent, s2 = CoC
//           c0 = (maxBlur, 1/w, 1/h, 0)
//
// CoC definition (BP 4-plane focal model, rwgpfxdof.cpp):
//   depth is raw INTZ .r (projected depth space, 0..1).
//   A.y/A.z are projected inner focal planes (focalNear/focalFar).
//   A.x/A.w are projected outer focal planes (nearBlur/farBlur) shaping slopes.
//   near = saturate((A.y - depth) * B.y);  far = saturate((depth - A.z) * B.z);
//   CoC  = saturate(max(near, far) * B.x).  (B.x = dofAmount, clamped)
// Only inner focal planes drive the blend; outer planes shape inverse slopes.
// maxBlur is the mix cap applied in Combine, so the half-res chain keeps the
// full gradient and only the final blend clips.

sampler2D tex0 : register(s0);
sampler2D tex1 : register(s1);
sampler2D tex2 : register(s2);

uniform float4 params0 : register(c0);
uniform float4 camParams : register(c1);
uniform float4 featherParams : register(c3);

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// ---------------------------------------------------------------------------
// CoC prefilter: scene + depth -> half-res (rgb = scene, a = CoC 0..1).
// BP 4-plane focal model (Burnout Paradise rwgpfxdof.cpp).
// ---------------------------------------------------------------------------
float4 main_coc(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 scene = tex2D(tex0, uv);

    // Raw projected depth (.r). BP uses raw depth directly against projected planes.
    float depth = saturate(tex2D(tex1, uv).r);

    // A = {nearBlur, focalNear, focalFar, farBlur} (projected depth space)
    // B = {amount, 1/(A.y-A.x), 1/(A.w-A.z), 0}
    float4 A = params0;
    float4 B = camParams;

    // Guard inverse slopes (CPU should set 0 when range is degenerate).
    float invNear = B.y;
    float invFar = B.z;
    float nearW = saturate((A.y - depth) * invNear);
    float farW  = saturate((depth - A.z) * invFar);
    float coc = saturate(max(nearW, farW) * max(B.x, 0.0));
    // NaN guard (SM3.0 NaN propagates): if depth was bad, fall back to 0 CoC.
    if (!(coc >= 0.0)) coc = 0.0;
    return float4(scene.rgb, coc);
}

#define BOKEH_TAPS 16

// ---------------------------------------------------------------------------
// Bokeh gather: disk of BOKEH_TAPS golden-angle taps, radius from the centre
// CoC, per-tap weight from the tap's own CoC (a tap blurs over us only when
// its own CoC reaches this distance).
// ---------------------------------------------------------------------------
float4 main_bokeh(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 center = tex2D(tex0, uv);

    float feather = clamp(featherParams.x, 0.25, 4.0);
    float radiusPx = max(params0.x, 0.0) * center.a;
    float2 radiusUV = radiusPx * params0.yz;

    float3 acc = center.rgb;
    float wsum = 1.0;
    float maxCoC = center.a;

    [loop]
    for (int i = 0; i < BOKEH_TAPS; i++)
    {
        float fi = (float)i + 0.5;
        float r = sqrt(fi / (float)BOKEH_TAPS);
        float ang = fi * 2.39996323;   // golden angle
        float2 offs = float2(cos(ang), sin(ang)) * r;

        float4 tap = tex2D(tex0, clamp(uv + offs * radiusUV, 0.0, 1.0));
        float w = saturate((tap.a - r) * feather + 1.0);
        acc += tap.rgb * w;
        wsum += w;
        maxCoC = max(maxCoC, tap.a);
    }
    return float4(acc / max(wsum, 1e-5), maxCoC);
}

// ---------------------------------------------------------------------------
// Tent postfilter: 3x3 [1 2 1] separable kernel on the bokeh buffer.
// ---------------------------------------------------------------------------
float4 main_tent(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float2 t = max(params0.xy, 1e-7);

    float4 center = tex2D(tex0, uv);
    float3 col = float3(0.0, 0.0, 0.0);
    col += tex2D(tex0, uv + float2(-t.x, -t.y)).rgb * 1.0;
    col += tex2D(tex0, uv + float2( 0.0, -t.y)).rgb * 2.0;
    col += tex2D(tex0, uv + float2( t.x, -t.y)).rgb * 1.0;
    col += tex2D(tex0, uv + float2(-t.x,  0.0)).rgb * 2.0;
    col += tex2D(tex0, uv + float2( 0.0,  0.0)).rgb * 4.0;
    col += tex2D(tex0, uv + float2( t.x,  0.0)).rgb * 2.0;
    col += tex2D(tex0, uv + float2(-t.x,  t.y)).rgb * 1.0;
    col += tex2D(tex0, uv + float2( 0.0,  t.y)).rgb * 2.0;
    col += tex2D(tex0, uv + float2( t.x,  t.y)).rgb * 1.0;
    return float4(col * (1.0 / 16.0), center.a);
}

// ---------------------------------------------------------------------------
// Combine: full-res scene + tent blur, mixed by CoC * maxBlur.
// ---------------------------------------------------------------------------
float4 main_combine(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 scene = tex2D(tex0, uv);
    float3 blurred = tex2D(tex1, uv).rgb;
    float coc = saturate(tex2D(tex2, uv).a);

    float t = coc * saturate(params0.x);
    return float4(lerp(scene.rgb, blurred, t), scene.a);
}
