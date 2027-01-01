// ============================================================================
// SSAO.hlsli - ONE home for the view-space maths shared by every SSAO pass:
//   shaders/ps/SSAO.hlsl          (full-res AO, noise-grain rotation)
//   shaders/ps/SSAO_Temporal.hlsl (quarter-res AO + temporal resolve)
//   shaders/ps/SSAO_VertexDepth.hlsl (AO + vertex-baked AO)
// ----------------------------------------------------------------------------
// These helpers were byte-for-byte duplicated in each shader (and the old
// copy here was stale - it still built a TBN from the retired 4x4 noise
// texture and was included by nobody). This header is the single source.
//
// Design rules (mirror Noise.hlsl / TemporalCommon.hlsli):
//   * NO sampler / uniform declarations here. Every consumer has a different
//     register layout (SSAO s0/s2, SSAO_Temporal s0-s6, SSAO_VertexDepth
//     s0-s2), so every helper takes its inputs - including the depth sampler -
//     explicitly.
//   * SM3.0 only (ps_3_0): inline helpers, no dynamic loops, no SM4+ ops.
//   * Every divide / length is guarded: a NaN written to the AO target reads
//     BLACK through the C++ multiply composite on ps_3_0.
//   * Pass-specific POLICY stays in the shader: history gating and the grain
//     frame contract (SSAO_Temporal), the kernel, and how a degenerate normal
//     fails open (SSAO.hlsl -> white, SSAO_Temporal -> view normal).
//
// INCLUDE PATH
//   shaders/ps/*.hlsl -> #include "SSAO.hlsli"
//   FXC resolves quoted includes relative to the including file.
// ============================================================================
#ifndef SSAO_HLSLI_INCLUDED
#define SSAO_HLSLI_INCLUDED

// Length / normalize / divide guards (was kZeroLenEps in SSAO.hlsl).
#define SSAO_ZERO_EPS  1e-7
// View-Z denominator guard - see GetViewPos (was kDenomEps in SSAO.hlsl).
// MUST stay >= 1e-7 (project SM3.0 NaN-safety minimum): 1e-9 was below the
// rule and could let projInfo.z / denom reach fp32 overflow range.
#define SSAO_DENOM_EPS 1e-7
// Valid hardware depth window for neighbour taps: > never-written INTZ rows
// (~0) and < cleared sky (1.0). NaN fails both comparisons -> rejected.
#define SSAO_DEPTH_MIN 1e-6
#define SSAO_DEPTH_MAX 1.0

// ---------------------------------------------------------------------------
// Depth buffer value -> view-space position
// ---------------------------------------------------------------------------
// CONTRACT
//   in : texCoord  screen UV in [0,1]^2 (D3D convention, y down)
//        depth     hardware depth in [0,1]
//        projInfo  (recipViewWindow.x, recipViewWindow.y, -n*f/(f-n), f/(f-n))
//   out: view-space position; x right, y up, z forward-positive (|z| grows
//        with distance)
//   guard: the denominator (depth - projInfo.w) is ALWAYS negative for
//        on-screen depths, so clamp its MAGNITUDE only and keep the sign.
//        max(denom, eps) would flip it to +eps and yield ~1e9 garbage - that
//        garbage used to poison every reconstructed position and the AO went
//        black.
float3 GetViewPos(float2 texCoord, float depth, float4 projInfo)
{
    float2 ndc = texCoord * 2.0 - 1.0;
    ndc.y = -ndc.y;
    float depthDenom = depth - projInfo.w;
    if (abs(depthDenom) < SSAO_DENOM_EPS)
        depthDenom = depthDenom < 0.0 ? -SSAO_DENOM_EPS : SSAO_DENOM_EPS;
    float viewSpaceZ = projInfo.z / depthDenom;
    float2 viewSpaceXY = ndc * viewSpaceZ * projInfo.xy;
    return float3(viewSpaceXY, viewSpaceZ);
}

// ---------------------------------------------------------------------------
// View-space position -> screen UV (the exact inverse of GetViewPos)
// ---------------------------------------------------------------------------
// CONTRACT
//   in : viewPos   view-space position from GetViewPos
//        projInfo  same vector GetViewPos consumed
//   out: screen UV in [0,1]^2, y down (ready for tex2D)
//   The reverse of `ndc = uv*2-1; ndc.y = -ndc.y; viewXY = ndc*viewZ*projInfo.xy`
//   MUST divide by projInfo.xy AND un-flip y. The old code did neither
//   (samplePos.xy / samplePos.z), so every occlusion sample was fetched from a
//   mirrored, projection-scaled wrong texel.
float2 ProjectToUV(float3 viewPos, float4 projInfo)
{
    float invZ = 1.0 / max(viewPos.z, SSAO_ZERO_EPS);
    float2 ndc = float2(viewPos.x * invZ / max(projInfo.x, SSAO_ZERO_EPS),
                       viewPos.y * invZ / max(projInfo.y, SSAO_ZERO_EPS));
    return float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
}

// ---------------------------------------------------------------------------
// Tangent frame (tangent, bitangent, normal) around `normal`
// ---------------------------------------------------------------------------
// CONTRACT
//   in : normal       normalized view-space surface normal
//        noiseVector  per-pixel random vector in [-1,1] (already fetched -
//                     the kernel loop usually needs the same value, so this
//                     helper never samples a texture itself)
//   out: orthonormal float3x3; rows are tangent, bitangent, normal, so
//        mul(v, BuildTBN(...)) expresses v in that frame
//   guard: a noise vector parallel to the normal leaves a zero-length
//        tangent; normalize() of that is NaN on SM3.0. The fallback MUST be
//        orthogonal to `normal`: a fixed (1,0,0) was degenerate whenever the
//        normal itself was (1,0,0) (cross(n,n) = 0 -> zero bitangent -> NaN
//        through the kernel rotate). Pick the axis with the smallest
//        |component| (never parallel to a unit normal) and project it.
float3x3 BuildTBN(float3 normal, float3 noiseVector)
{
    float3 tangentProjected = noiseVector - normal * dot(noiseVector, normal);
    float tangentLen = length(tangentProjected);
    float3 tangent;
    if (tangentLen > SSAO_ZERO_EPS)
    {
        tangent = tangentProjected / tangentLen;
    }
    else
    {
        float3 fallbackAxis = abs(normal.z) < 0.99 ? float3(0.0, 0.0, 1.0)
                                                   : float3(1.0, 0.0, 0.0);
        float3 fallbackProjected = fallbackAxis - normal * dot(fallbackAxis, normal);
        float fallbackLen = length(fallbackProjected);
        tangent = fallbackLen > SSAO_ZERO_EPS
                ? fallbackProjected / fallbackLen
                : float3(1.0, 0.0, 0.0);
    }
    float3 bitangent = cross(normal, tangent);
    return float3x3(tangent, bitangent, normal);
}

// ---------------------------------------------------------------------------
// Unit-normal validity window
// ---------------------------------------------------------------------------
// CONTRACT
//   in : normalLen  length of a normal decoded from [0,1] to [-1,1]
//   out: true when the vector is plausibly a unit normal
//   Valid data is unit-length (NormalBuffer.hlsl writes n*0.5+0.5 of a
//   normalized view-space normal; sky = (0,0,1)). A NULL/unbound texture
//   samples black -> decodes to (-1,-1,-1), length 1.73. The old `len < 0.5`
//   check ACCEPTED that garbage; the window [0.5, 1.5] rejects it (and zero)
//   while tolerating 8-bit quantization of a real normal.
bool NormalLengthInWindow(float normalLen)
{
    return normalLen >= 0.5 && normalLen <= 1.5;
}

// ---------------------------------------------------------------------------
// Bilateral 5-tap face normal from depth derivatives
// ---------------------------------------------------------------------------
// CONTRACT
//   in : texCoord   center UV
//        centerPos  view-space position of the center pixel (GetViewPos of
//                   the depth the caller already sampled - never re-sampled
//                   here)
//        depthTex   depth sampler (s0 in every SSAO pass)
//        projInfo   projection info for GetViewPos
//        texelSize  1/resolution (screenSize.zw)
//   out: UNNORMALIZED cross product of the bilateral deltas
//        faceLen    its length; the caller applies its own degeneracy policy
//                   (SSAO.hlsl fails open to white, SSAO_Temporal falls back
//                   to the view normal) - that policy is pass-specific and
//                   deliberately NOT in this header.
//   On each axis the tap with the smaller |view-Z delta| wins, so an edge tap
//   does not tilt the reconstructed normal.
//   guard: each neighbour depth is validated against the valid hardware
//        window (SSAO_DEPTH_MIN..SSAO_DEPTH_MAX). Sky (1.0) / never-written
//        (~0) / NaN taps are marked invalid (valid = 0); the bilateral pair
//        selection prefers a valid tap and an axis with no valid tap yields
//        a zero delta, so faceLen = 0 and the caller's own degeneracy policy
//        applies. Previously a sky/garbage tap could win the pair and feed a
//        far-plane position into the cross.
float3 ReconstructFaceNormal(float2 texCoord, float3 centerPos,
                             sampler2D depthTex, float4 projInfo,
                             float2 texelSize, out float faceLen)
{
    float2 texelX = float2(texelSize.x, 0.0);
    float2 texelY = float2(0.0, texelSize.y);
    float depthLeft  = tex2D(depthTex, texCoord - texelX).r;
    float depthRight = tex2D(depthTex, texCoord + texelX).r;
    float depthUp    = tex2D(depthTex, texCoord - texelY).r;
    float depthDown  = tex2D(depthTex, texCoord + texelY).r;
    // Valid-tap flags (NaN fails both comparisons). GetViewPos is safe for
    // every hardware depth in [0,1] (its denominator guard keeps it finite),
    // so no per-tap branch is needed - only the selection below is masked.
    float validLeft  = (depthLeft  > SSAO_DEPTH_MIN && depthLeft  < SSAO_DEPTH_MAX) ? 1.0 : 0.0;
    float validRight = (depthRight > SSAO_DEPTH_MIN && depthRight < SSAO_DEPTH_MAX) ? 1.0 : 0.0;
    float validUp    = (depthUp    > SSAO_DEPTH_MIN && depthUp    < SSAO_DEPTH_MAX) ? 1.0 : 0.0;
    float validDown  = (depthDown  > SSAO_DEPTH_MIN && depthDown  < SSAO_DEPTH_MAX) ? 1.0 : 0.0;
    float3 posLeft  = GetViewPos(texCoord - texelX, depthLeft, projInfo);
    float3 posRight = GetViewPos(texCoord + texelX, depthRight, projInfo);
    float3 posUp    = GetViewPos(texCoord - texelY, depthUp, projInfo);
    float3 posDown  = GetViewPos(texCoord + texelY, depthDown, projInfo);
    float3 deltaXRight = posRight - centerPos;
    float3 deltaXLeft  = centerPos - posLeft;
    float3 deltaYDown  = posDown - centerPos;
    float3 deltaYUp    = centerPos - posUp;
    // Bilateral pair selection: prefer a valid tap, then the smaller |z|.
    float3 bestDeltaX = (validRight > 0.5 && (validLeft < 0.5 ||
                        abs(deltaXRight.z) < abs(deltaXLeft.z))) ? deltaXRight : deltaXLeft;
    float3 bestDeltaY = (validDown > 0.5 && (validUp < 0.5 ||
                        abs(deltaYDown.z) < abs(deltaYUp.z))) ? deltaYDown : deltaYUp;
    // No valid tap on an axis -> zero delta -> faceLen 0 (degenerate).
    bestDeltaX *= step(0.5, validLeft + validRight);
    bestDeltaY *= step(0.5, validUp + validDown);
    float3 faceNormal = cross(bestDeltaX, bestDeltaY);
    faceLen = length(faceNormal);
    return faceNormal;
}

// ---------------------------------------------------------------------------
// Lighting-aware AO gate + intensity ("RW-way" integration, 2026-12-31)
// ---------------------------------------------------------------------------
// CONTRACT (user contract: AO must only darken areas NOT directly lit):
//   ao        raw occlusion in [0,1], 1 = unoccluded (SSAO_Temporal's output)
//   normal    unit VIEW-space surface normal (same space as GetViewPos)
//   lightDir  xyz = unit view-space direction TOWARD the game's directional
//             light (c5, uploaded from pDirect's frame -> -at, transformed by
//             the camera LTM), w = light-available amount 0..1 (0 at night /
//             no light: gate off, AO applies everywhere as pure ambient AO)
//   gate      x = lightGate strength 0..1 (0 = legacy always-on multiply),
//             z = intensity 0..1 (overall AO strength; 1 = old full pow()
//             occlusion), y/w unused here (bias is the caller's depth test)
//   out       aoApplied = lerp(1.0, ao, 1.0 - directLitFactor), where
//             directLitFactor = saturate(N.L) * lightAmount * lightGate.
//             Sun-facing (direct-lit) surfaces therefore get AO = 1 (no-op);
//             ambient / baked-shadow surfaces keep the full AO.
// Guard: every term is saturate()d - no NaN/negative can reach pow() or the
// multiply composite.
float SSAO_ApplyLightGate(float ao, float3 normal, float4 lightDir, float4 gate)
{
    float aoRaw = saturate(ao);
    // Overall strength: 0 = no AO, 1 = full occlusion (old behaviour).
    aoRaw = lerp(1.0, aoRaw, saturate(gate.z));
    // Direct-lit factor (N.L against the game's own directional light).
    float nDotL = saturate(dot(normal, lightDir.xyz));
    float directLit = saturate(nDotL * saturate(lightDir.w) * saturate(gate.x));
    // AO only where not directly lit.
    return lerp(aoRaw, 1.0, directLit);
}

#endif // SSAO_HLSLI_INCLUDED
