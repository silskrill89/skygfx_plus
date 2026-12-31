// Water_VS.hlsl - Gerstner wave vertex displacement (vs_3_0)
//
// WAVE MODEL: directional sum-of-sines (Gerstner height field) waves
// evaluated in world XZ and displaced along world up (+Z; the SA world is
// Z-up and every water body is a horizontal plane). One sincos per wave gives
// both the height and the analytic slope:
//
//   ph_i = k_i * dot(D_i, p.xz) + w_i * t
//   h_i  = A_i * sin(ph_i)                 height (m)
//   g_i  = A_i * k_i * cos(ph_i) * D_i     slope (dh/dx, dh/dy)
//   h    = h0 [+ h1]                      h1 only at HIGH+ (SFX_MULTI_WAVE)
//   grad = g0 [+ g1]
//   N    = normalize(float3(-grad, 1.0))   z = up, same convention as the PS
//                                         normal path N = normalize(dN, 1)
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_MULTI_WAVE (HIGH+)  two waves: the 34 m primary + the crossed 17 m
//                           fine wave.
//   LOW/MEDIUM              the primary wave only. The first-wave math is
//                           shared verbatim (declared before the #if), so
//                           the primary terms are instruction-identical
//                           across tiers and the fine wave's registers
//                           (dir1/k1/w1/a1/sn1/cs1) simply do not exist.
// The flat-water identity (amplitude 0 -> height 0, grad 0, N = (0,0,1)) is
// exact at every tier: every wave term is amplitude-scaled.
//
// The displaced position feeds the existing WorldViewProj/World transforms, so
// worldPos/viewDir/screenPos all follow the surface. The analytic normal is
// written to TEXCOORD6 and blended into every style's normal path by
// Water_Parallax.hlsl.
//
// AMPLITUDE/FREQUENCY/SPEED/SHAPE: driven by c11 = (height, scale, speed,
// waveLength) and c12 = (waveRate, 0, 0, 0) (INI waterWaveHeight/
// waterWaveScale/waterWaveSpeed/waterWaveLength/waterWaveRate, uploaded by
// waterPipe.cpp WaterSetDrawState). waterWaveHeight is OPT-IN and defaults
// to 0: the wave amplitude then collapses to 0 and the water plane stays
// exactly flat (a displaced plane would cut through coast/land). scale
// multiplies the wavenumbers, speed the angular rates; a zero/absent scale,
// speed, length or rate falls back to the base shape (34 m / 17 m,
// 1.05 / 1.60 rad/s), so the defaults reproduce the original math exactly.
// waveLength is max-clamped to [1, 1024] m and waveRate to 64.
//
// Constants:
//   c0-c3 = WorldViewProjection
//   c4-c7 = World
//   c8 = (camPosX, camPosY, camPosZ, time)
//   c9 = (sunDirX, sunDirY, sunDirZ, sunBrightness)
//   c10 = (bodyClassifyOn, 0, 0, 0)  water body classification gate: 1 when
//         the CPU wrote body codes into the vertex NORMAL channel this
//         flush, 0 otherwise (the whole channel is then forwarded as zeros
//         so the PS body contract pins every scale to the vanilla 1.0).
//   c11 = (waveHeight, waveScale, waveSpeed, waveLength)
//   c12 = (waveRate, 0, 0, 0)

#include "../include/quality.hlsli"	// SFX_MULTI_WAVE (SKYGFX_QUALITY tier)

uniform float4x4 worldViewProj : register(c0);
uniform float4x4 world         : register(c4);
uniform float4   camTime       : register(c8);  // xyz=camera pos, w=time
uniform float4   sunDir        : register(c9);  // xyz=sun dir (negated), w=brightness
uniform float4   bodyParams    : register(c10); // x=classification gate
uniform float4   waveParams    : register(c11); // xyzw=(height, scale, speed, waveLength)
uniform float4   waveParams2   : register(c12); // x=waveRate

struct VS_INPUT {
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float4 color    : COLOR0;
    float2 texCoord : TEXCOORD0;
};

struct VS_OUTPUT {
    float4 position  : POSITION;
    float2 texCoord  : TEXCOORD0;
    float4 worldPos  : TEXCOORD1;
    float3 viewDir   : TEXCOORD2;
    float3 lightDir  : TEXCOORD3;
    float4 screenPos : TEXCOORD4;
    float4 vtxColor  : COLOR0;
    // Water body channel (waterBodyClassify -> PS contract):
    //   x = bodyType code 0=OCEAN 1=SHALLOW 2=INTERIOR 3=RIVER 4=POND 5=LAKE
    //   y = bodyBlend 0..1 (ramps to 0 within 5 m of a type-changing edge)
    //   z = signed aspect (sign = plane long axis, |z| = extent ratio)
    //   w = 0
    // ZEROED when c10.x == 0 so the PS all-zero mag gate pins every scale
    // to the vanilla 1.0.
    float4 bodyType  : TEXCOORD5;
    // Analytic wave normal (tangent space, z = up), blended into the PS
    // normal path (Water_Parallax.hlsl).
    float3 waveNormal : TEXCOORD6;
};

VS_OUTPUT main(VS_INPUT IN)
{
    VS_OUTPUT OUT;

    float2 wp = IN.position.xy;
    float  t  = camTime.w;

    float  amp   = max(waveParams.x, 0.0);
    float  freqK = waveParams.y > 0.0 ? waveParams.y : 1.0;
    float  rateW = waveParams.z > 0.0 ? waveParams.z : 1.0;
    // Base shape: 34 m primary wavelength (fine wave = length/2) and a
    // 1.0 angular-rate multiplier reproduce 34/17 m and 1.05/1.60 rad/s.
    // Clamped so a tiny/absent length cannot blow up k (aliasing) and a huge
    // rate cannot make the phase jump between frames.
    float  waveLen  = clamp(waveParams.w > 0.0 ? waveParams.w : 34.0, 1.0, 1024.0);
    float  waveRate = min(waveParams2.x > 0.0 ? waveParams2.x : 1.0, 64.0);

    // ---- Primary Gerstner wave (shared verbatim by every tier) ----
    // Unit-length direction; the 34 m wavelength keeps the wave longer than
    // the ocean grid spacing so shared vertices cannot alias.
    // waveParams = (height, scale, speed, waveLength), waveParams2 = (rate,..):
    // height 0 (default) -> amplitude 0 -> a perfectly flat plane.
    // scale/speed/length/rate <= 0 (absent, old INI or NULL config) fall back
    // to the base 34 m shape at 1.0x so nothing changes by default.
    float2 dir0 = float2(0.80, 0.60);
    float  k0 = 6.2831853 / waveLen * freqK;        // 2*pi / wavelength
    float  w0 = 1.05 * rateW * waveRate;            // angular speed (rad/s)
    float  a0 = 0.16 * amp;                         // amplitude (m)

    float sn0, cs0;
    sincos(k0 * dot(dir0, wp) + w0 * t, sn0, cs0);

    float  height = a0 * sn0;
    float2 grad   = (a0 * k0 * cs0) * dir0;

#if SFX_MULTI_WAVE
    // ---- Crossed fine wave (HIGH+ only) ----
    // Half the wavelength (17 m), faster (1.60 rad/s), crossed direction.
    // Max displacement bound: |height| <= (0.16 + 0.07) * amp = 0.23*amp m.
    float2 dir1 = float2(-0.60, 0.80);
    float  k1 = 6.2831853 / (waveLen * 0.5) * freqK;
    float  w1 = 1.60 * rateW * waveRate;
    float  a1 = 0.07 * amp;

    float sn1, cs1;
    sincos(k1 * dot(dir1, wp) + w1 * t, sn1, cs1);

    height += a1 * sn1;
    grad   += (a1 * k1 * cs1) * dir1;
#else
    // SFX_MULTI_WAVE == 0 (SKYGFX_QUALITY < HIGH): primary wave only. The
    // fine wave's inputs/outputs (dir1/k1/w1/a1/sn1/cs1) are never declared
    // here, so the LOW/MEDIUM variant carries no dead registers. The primary
    // terms above are the same source lines the HIGH path runs.
#endif

    float3 dispPos = IN.position + float3(0.0, 0.0, height);

    // Analytic tangent-space normal. z = 1 makes |n| >= 1; the 1e-7 floor
    // keeps rsqrt defined for any input (SM3.0 NaN -> black rule).
    float3 nW = float3(-grad.x, -grad.y, 1.0);
    OUT.waveNormal = nW * rsqrt(max(dot(nW, nW), 1e-7));

    OUT.position  = mul(float4(dispPos, 1.0), worldViewProj);
    OUT.screenPos = OUT.position;
    OUT.worldPos  = mul(float4(dispPos, 1.0), world);

    // Base UV: the game fills the water render buffer with the original SA
    // water texture mapping, so passing it through keeps the tile scale
    // identical to the original SA water texture scale. Degenerate-UV guard:
    // fall back to a world-space mapping per vertex (SM3.0 allows branches
    // without dependent texture reads). Uses the undisplaced XZ so the UV
    // fallback does not swim with the waves.
    float2 baseUV = IN.texCoord;
    if(abs(baseUV.x) + abs(baseUV.y) < 1e-6)
        baseUV = IN.position.xy * 0.0625;
    OUT.texCoord = baseUV;

    // Unnormalized camera->surface vector; the PS normalizes with a 1e-7 guard.
    OUT.viewDir = OUT.worldPos.xyz - camTime.xyz;

    OUT.lightDir = -sunDir.xyz;

    // Game vertex colour/alpha — SA modulates its water quads through COLOR0;
    // the PS uses it as a modulation so per-vertex shore fades (if present
    // in the buffer) survive.
    OUT.vtxColor = IN.color;

    // Water body channel: the CPU classified every vertex of this flush and
    // stored (bodyType, blend, signed aspect) in the NORMAL channel. Scale
    // by c10.x so a flush where classification was off forwards plain zeros
    // instead of stale/garbage values.
    OUT.bodyType = float4(IN.normal, 0.0) * saturate(bodyParams.x);

    return OUT;
}
