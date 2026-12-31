// ============================================================================
// TemporalCommon.hlsli - ONE home for the temporal maths shared by every
// motion-derived effect:
//   shaders/ps/SSAO_Temporal.hlsl     (history reprojection + depth rejection)
//   shaders/ps/SMAA_Temporal.hlsl     (history reprojection + clamp + blend)
//   shaders/ps/MotionBlur_Burnout.hlsl (velocity decode/clamp, depth weighting)
// ----------------------------------------------------------------------------
// Design rules (mirror Noise.hlsl):
//   * NO sampler / uniform declarations here. Every consumer has a different
//     register layout (SSAO s0-s6/c0-c4, SMAA s0-s4/c0-c5, MotionBlur s0-s2/
//     c0-c5), so every helper takes its inputs explicitly. This header is pure
//     maths - it never samples a texture.
//   * SM3.0 only (ps_3_0): inline helpers, no dynamic loops, no bitwise ops,
//     no SM4+ intrinsics.
//   * Every divide / vector length is guarded (TEMPORAL_EPS): NaN writes black
//     on ps_3_0.
//   * Pass-specific policy (which taps, when to branch, how to combine) stays
//     in the shader. Only the maths that was duplicated moves here.
//
// INCLUDE PATH
//   shaders/ps/*.hlsl -> #include "../include/TemporalCommon.hlsli"
//   FXC resolves quoted includes relative to the including file.
// ============================================================================
#ifndef TEMPORAL_COMMON_INCLUDED
#define TEMPORAL_COMMON_INCLUDED

#define TEMPORAL_EPS 1e-7

// ---------------------------------------------------------------------------
// Velocity / motion-vector decode
// ---------------------------------------------------------------------------
// The velocity buffer (and motion blur's motion buffer) packs a signed UV
// delta into RG as [0,1]: encoded = v * 0.5 + 0.5. This is the ONE unpack.
float2 Temporal_DecodeVelocity(float2 packedRG)
{
    return packedRG * 2.0 - 1.0;
}

// Reject the offsets an unbound/stale buffer produces: black decodes to
// (-1,-1), white to (1,1) - both implausible UV deltas that would mirror the
// reprojection. NaN fails the comparison and falls back to zero too. A real
// velocity is a small UV delta, so valid data keeps its exact math.
float2 Temporal_SanitizeVelocity(float2 velocity, float maxOffset)
{
    return (abs(velocity.x) < maxOffset && abs(velocity.y) < maxOffset)
        ? velocity : float2(0.0, 0.0);
}

// Clamp a velocity vector to a maximum length (UV units) while preserving its
// direction. A zero-length vector stays zero (no NaN through the divide).
float2 Temporal_ClampVelocity(float2 velocity, float maxLen)
{
    float len = length(velocity);
    return velocity * (min(len, maxLen) / max(len, TEMPORAL_EPS));
}

// Velocity-magnitude motion signal from an already-decoded vector: the
// per-tap form used by SMAA's 5-tap neighborhood (the caller reuses its
// decoded center vector instead of re-fetching the buffer).
float Temporal_MotionSignalFromVelocity(float2 velocity, float gain)
{
    return saturate(length(velocity) * gain);
}

// Velocity-magnitude motion signal: |decode(rg)| * gain, saturated.
float Temporal_MotionSignal(float2 packedRG, float gain)
{
    return Temporal_MotionSignalFromVelocity(Temporal_DecodeVelocity(packedRG), gain);
}

// ---------------------------------------------------------------------------
// Reprojection
// ---------------------------------------------------------------------------
// Previous-frame UV = current UV - this frame's velocity (UV units).
float2 Temporal_ReprojectUV(float2 uv, float2 velocity)
{
    return uv - velocity;
}

// On-screen test, 1 = inside [0,1]^2. POSITIVE form so NaN UVs are rejected
// too (NaN fails every comparison; an `x < 0 || x > 1` form lets it through
// to tex2D).
float Temporal_UVInBounds(float2 uv)
{
    return (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0) ? 1.0 : 0.0;
}

// ---------------------------------------------------------------------------
// Depth / disocclusion
// ---------------------------------------------------------------------------
// View-space Z from a hardware depth value.
// projInfo = (recipViewWindow.x, recipViewWindow.y, -n*f/(f-n), f/(f-n)).
// The denominator (depth - f/(f-n)) is ALWAYS negative for on-screen depths:
// guard by MAGNITUDE only and keep the sign. max(denom, eps) flips it to +eps
// and yields ~1e9 garbage.
float Temporal_LinearizeViewZ(float depth, float4 projInfo)
{
    float denom = depth - projInfo.w;
    if(abs(denom) < 1e-9)
        denom = denom < 0.0 ? -1e-9 : 1e-9;
    return projInfo.z / denom;
}

// near/far variant (motion blur's depth-aware blur weighting).
float Temporal_LinearizeDepthNearFar(float depth, float nearPlane, float farPlane)
{
    return nearPlane * farPlane /
           max(farPlane - depth * (farPlane - nearPlane), TEMPORAL_EPS);
}

// Same-surface confidence from a raw depth difference: 1 when equal, falling
// to 0 across the [nearWindow, farWindow] window. Shared by both resolves.
float Temporal_DepthConfidence(float depthA, float depthB,
                               float nearWindow = 0.001, float farWindow = 0.05)
{
    return 1.0 - smoothstep(nearWindow, farWindow, abs(depthA - depthB));
}

// Disocclusion weight (1 = keep history, 0 = reject) for a linearized
// current/previous view-Z pair: the delta is normalised by the current depth
// and compared against threshold.
float Temporal_DisocclusionWeight(float curViewZ, float prevViewZ, float threshold)
{
    float normDelta = abs(curViewZ - prevViewZ) / max(abs(curViewZ), TEMPORAL_EPS);
    return normDelta > threshold ? 0.0 : 1.0;
}

// ---------------------------------------------------------------------------
// History
// ---------------------------------------------------------------------------
// Neighborhood colour clamp: history is clamped to the min/max box of the
// current 5-tap cross. Stale or mis-reprojected history cannot leave unbounded
// ghost trails. Returns the clamped history.
float3 Temporal_NeighborhoodClamp(float3 history, float3 center,
                                  float3 north, float3 south,
                                  float3 east, float3 west)
{
    float3 nMin = min(center, min(min(north, south), min(east, west)));
    float3 nMax = max(center, max(max(north, south), max(east, west)));
    return clamp(history, nMin, nMax);
}

// Blend factor from a motion signal in [0,1]. At motion 0 the weight sits at
// minWeight (long accumulation); at motion 1 it approaches (1 - minWeight).
// The power curve biases toward more history at moderate motion, then the
// result is clamped to [minWeight, maxWeight]. Never fully discards history
// (minWeight > 0, maxWeight <= 1).
float Temporal_BlendFactor(float minWeight, float maxWeight, float motion, float response)
{
    float w = minWeight + motion * (1.0 - 2.0 * minWeight);
    w = max(w, minWeight);
    // saturate keeps pow's base in [0,1]: a negative base is NaN on SM3.0.
    // w is already <= 1 for any minWeight in [0,1], so this is a domain
    // guard, not a value change (and saturate is a free asm modifier).
    w = 1.0 - pow(saturate(1.0 - w), max(response, 1e-3));
    return clamp(w, minWeight, maxWeight);
}

#endif // TEMPORAL_COMMON_INCLUDED
