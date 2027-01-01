// SSAO_Temporal.hlsl - Quarter-res temporal SSAO (ps_3_0)
// Compiled via /E main -> SSAO_Temporal.cso
// Quarter-res SSAO with temporal reprojection via velocity buffer.
// 16-sample hemisphere kernel, depth-based normal reconstruction fallback,
// temporal blending with confidence-weighted history.
//
// Registers:
//   s0: depth texture (INTZ/D24S8)
//   s1: unused (was the private 4x4 noise texture)
//   s2: normal texture (g_normalBufferTex, A8R8G8B8 half-res)
//   s3: velocity texture (g_velocityTex, A8R8G8B8, RG=velocity XY packed [0,1])
//   s4: history SSAO (quarter-res RGBA8, previous frame temporal result)
//   s5: previous-frame depth (bound only when g_prevDepthValid)
//   s6: previous-frame normal (bound only when g_prevNormalValid)
//
// Constants:
//   c0: ssaoParams = {radius, power, noiseScale, temporalBlend}
//   c1: screenSize = {quarterW, quarterH, 1/quarterW, 1/quarterH}
//   c2: projInfo = {recipViewWindow.x, recipViewWindow.y, -n*f/(f-n), f/(f-n)}
//   c4: histFlags = {prevDepthAvail, disocclusionThreshold, prevNormalAvail,
//                    grain frame counter}
//   c5: lightDirView = {view-space unit dir TOWARD the directional light
//                       (xyz), light-available amount 0..1 (w)} - the
//                       lighting-aware AO gate (see SSAO_ApplyLightGate)
//   c6: aoGateParams = {lightGate 0..1, depthBias metres, intensity 0..1,
//                       debugView}

// Shared noise base: canonical hash + the film-grain lattice/hash family.
// (s1 was the private 4x4 noise texture - no longer sampled.)
#include "../include/Noise.hlsl"
// Shared temporal maths (reprojection / depth rejection / blend) - the same
// header SMAA_Temporal and MotionBlur_Burnout consume.
#include "../include/TemporalCommon.hlsli"
// Shared view-space maths (GetViewPos / ProjectToUV / BuildTBN / normal window /
// 5-tap face normal) - the ONE copy, also used by SSAO and SSAO_VertexDepth.
#include "SSAO.hlsli"

uniform sampler2D depthTexture   : register(s0);
uniform sampler2D normalTexture  : register(s2);
uniform sampler2D velocityTexture : register(s3);
uniform sampler2D historyTexture : register(s4);
uniform sampler2D prevDepthTexture : register(s5);
uniform sampler2D prevNormalTexture : register(s6);

uniform float4 ssaoParams : register(c0);  // x=radius, y=power, z=noiseScale, w=temporalBlend
uniform float4 screenSize : register(c1);  // x=quarterW, y=quarterH, z=1/quarterW, w=1/quarterH
uniform float4 projInfo   : register(c2);  // recipViewWindow, -n*f/(f-n), f/(f-n)
uniform float4 histFlags  : register(c4);  // x=prevDepthAvail, y=disocclusionThreshold, z=prevNormalAvail, w=grain frame counter
// Distance-fade band in view-space Z (metres), uploaded by DrawSSAO_Overhaul:
// AO is kept at/below x, smoothly faded to zero (white = no occlusion) by y.
// See docs/reports/distant-prop-shimmer.md (distant-prop shimmer root cause).
uniform float4 fadeParams  : register(c3);  // x=fadeStart (m), y=fadeEnd (m)
// Lighting-aware gate (2026-12-31): see SSAO_ApplyLightGate in SSAO.hlsli.
uniform float4 lightDirView : register(c5);  // xyz=toward light (view space), w=light amount
uniform float4 aoGateParams : register(c6);  // x=lightGate, y=depthBias (m), z=intensity, w=debugView

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// ---------------------------------------------------------------------------
// Decode normal from [0,1] -> [-1,1]
// ---------------------------------------------------------------------------
float3 DecodeNormalRGB(float3 encoded)
{
    return encoded * 2.0 - 1.0;
}

float3 DecodeNormal(float2 texCoord)
{
    return DecodeNormalRGB(tex2D(normalTexture, texCoord).rgb);
}

// ---------------------------------------------------------------------------
// Per-index kernel direction hash (ALU only)
// ---------------------------------------------------------------------------
// The old code did a noiseTexture fetch at float2(i * 0.1, 0.0) every
// iteration - the UV depends only on the loop index. Now it runs on the ONE
// shared hash family (NoiseHash3 in Noise.hlsl) at a per-index lattice, so
// SSAO, SSAO_Temporal and the film grain all draw from the same sequence.
float3 KernelHash(int index)
{
    return NoiseHash3(float2((float)index * 7.0, (float)index * 13.0)) * 2.0 - 1.0;
}

// ---------------------------------------------------------------------------
// Main entry point
// ---------------------------------------------------------------------------
float4 main(PS_INPUT IN) : COLOR
{
    float centerDepth = tex2D(depthTexture, IN.texCoord).r;

    // Sky pixel / never-written INTZ (garbage rows) — output unoccluded white
    if (centerDepth >= 0.999 || centerDepth <= 1e-6)
        return float4(1.0, 1.0, 0.0, 1.0);

    float3 centerPos = GetViewPos(IN.texCoord, centerDepth, projInfo);

    // --- Normal acquisition: buffer or depth fallback ---
    // Mirror SSAO.hlsl's validity window: a NULL/unbound buffer decodes to
    // (-1,-1,-1) (length 1.73), which the old `length < 0.5` check accepted as
    // valid. Only a sane unit-length normal is normalized and used.
    float3 normal = DecodeNormal(IN.texCoord);
    float normalLen = length(normal);
    if (NormalLengthInWindow(normalLen))
    {
        normal /= normalLen;
    }
    else
    {
        // Depth-derivative fallback. Degeneracy policy is pass-specific:
        // this pass falls back to the view normal (SSAO.hlsl fails open).
        float faceLen;
        float3 faceNormal = ReconstructFaceNormal(IN.texCoord, centerPos,
                                                  depthTexture, projInfo,
                                                  screenSize.zw, faceLen);
        normal = faceLen > SSAO_ZERO_EPS ? faceNormal / faceLen : float3(0.0, 0.0, 1.0);
    }

    // --- TBN frame ---
    // Rotation noise is the film-grain pattern itself (Noise.hlsl NoiseGrain:
    // IGN hash, 5.588238 px/frame scroll, base + 2 octaves) - the SAME
    // sequence the film-grain pass draws, so AO dither and grain cannot beat
    // against each other. It crawls with the frame counter (c4.w, uploaded
    // from RWSRCGLOBAL(renderFrame); was hard-coded 0).
    //
    // QUARTER-RES CAVEAT: pixelCoord is in QUARTER-res pixels here
    // (screenSize.xy = quarterW/H), so the grain lattice spans 4x the
    // screen-space distance it does for the full-res film grain and
    // SSAO.hlsl. Structure and crawl phase match, but exact per-pixel
    // alignment with the film grain needs FULL-RES coordinates
    // (texCoord * full width/height), which this pass is not given.
    float frame = fmod(histFlags.w, 64.0); // mod for fp32 precision
    float2 pixelCoord = IN.texCoord * screenSize.xy;
    float2 grainSeed = float2(NoiseGrain(pixelCoord, frame),
                             NoiseGrain(pixelCoord + 0.5, frame));
    float3 randVec = NoiseHash3(grainSeed) * 2.0 - 1.0;
    float3x3 TBN = BuildTBN(normal, randVec);

    float occlusion = 0.0;
    float radius = ssaoParams.x;
    float power = ssaoParams.y;
    float depthBias = max(aoGateParams.y, 0.0);

    // --- 16-sample hemisphere kernel ---
    for (int i = 0; i < 16; ++i)
    {
        // KernelHash already returns [-1,1]^3 (NoiseHash3*2-1). The old code
        // remapped it a SECOND time (x*2-1 -> [-3,1], abs(z)*2-0.5 ->
        // [-0.5,1.5]) - the exact bug SSAO.hlsl documented and fixed, still
        // live here because SSAO_Temporal is the path that actually runs.
        // That skewed every hemisphere sample off-axis and let z go negative
        // (below the surface = self-occlusion on every pixel).
        float3 tapHash = KernelHash(i);
        float3 tapSample = float3(tapHash.x, tapHash.y, abs(tapHash.z));
        float tapLen = length(tapSample);
        float3 unitSample = tapLen > 1e-7 ? tapSample / tapLen : float3(0.0, 0.0, 1.0);
        float3 kernelDir = mul(unitSample, TBN);
        // Kernel length is known analytically: after the normalize above the
        // sample has length 1, it is scaled by abs(tapHash.x) * radius, and the
        // TBN is orthonormal - so |kernelDir| == abs(tapHash.x) * radius. Reuse
        // it instead of recomputing length(kernelDir).
        float kernelLen = abs(tapHash.x) * radius;
        float3 kernelSample = kernelDir * kernelLen;

        float3 samplePos = centerPos + kernelSample;

        // Project to screen space (exact GetViewPos inverse - see ProjectToUV)
        float2 sampleCoord = ProjectToUV(samplePos, projInfo);

        // Branchless guards. The old `if (samplePos.z > 1e-7) { if (in bounds)
        // { if (invalid depth) continue; ... } }` put non-uniform control flow
        // inside the loop, which forced FXC to fully unroll (1363 slots vs the
        // 512 guaranteed by ps_3_0 -> CreatePixelShader could fail -> SSAO
        // silently off). Every rejection is now a 0/1 mask multiply, so the
        // rep loop survives (well under 512 slots) and the result is identical
        // for valid inputs.
        float zMask = step(1e-7, samplePos.z);
        float2 inside = step(float2(0.0, 0.0), sampleCoord) *
                        step(sampleCoord, float2(1.0, 1.0));
        float boundsMask = inside.x * inside.y;

        float sampleDepth = tex2D(depthTexture, sampleCoord).r;
        // Invalid/sky depth (<= 1e-6 or >= 1.0) is not an occluder
        // (parity with SSAO.hlsl); strict bounds kept as < 1.0.
        float depthMask = step(1e-6, sampleDepth) * (1.0 - step(1.0, sampleDepth));

        float3 sampleViewPos = GetViewPos(sampleCoord, sampleDepth, projInfo);

        // Range check and angle-aware occlusion
        float sampleDist = length(sampleViewPos - centerPos);
        float rangeCheck = smoothstep(radius, 0.0, sampleDist);  // FIXED: inverted
        // Guard the normal dot: a zero kernel length would make kernelDir
        // meaningless (NaN through the multiply composite in SM3.0).
        float normalDotDir = kernelLen > 1e-7 ? max(dot(normal, kernelDir), 0.0) : 0.0;
        // Compare against the kernel-LIFTED point (hemisphere test),
        // matching SSAO.hlsl - centerPos over-occludes on tilted surfaces.
        // Bias (c6.y, metres, view-Z): the kernel point must sit BEHIND the
        // occluder surface by at least the bias. Without it, glancing-angle
        // surfaces (lift's view-Z component ~0) sat on the fp tie of the raw
        // step and self-occluded across whole walls/floors = screen-wide
        // darkening. View-Z grows with distance, so "behind" = larger z.
        occlusion += zMask * boundsMask * depthMask *
                     rangeCheck * step(sampleViewPos.z + depthBias, samplePos.z) * normalDotDir;
    }

    // saturate BEFORE pow: a negative/NaN base makes pow() NaN in SM3.0 and
    // NaN reads black through the multiply composite.
    occlusion = saturate(1.0 - (occlusion / 16.0));
    occlusion = pow(occlusion, max(power, 1e-3));

    // --- Distance fade: distant props must receive NO AO (shimmer fix) ------
    // Root cause (docs/reports/distant-prop-shimmer.md): this pass had no
    // view-distance term at all - only the per-sample world-space rangeCheck
    // (radius metres) - so every pixel out to the far plane got full AO. At
    // large view-Z the 16-tap kernel footprint collapses toward sub-texel, the
    // normals come from QUARTER-res depth derivatives (normalBuf is off), and
    // the per-frame grain rotation (histFlags.w = renderFrame, lines above)
    // re-rolls the kernel every frame. With ssaoTemporalEnable=0 (c0.w==0,
    // early-out below) there is no history to average that out, so the
    // multiply composite (scene x ao) crawls across distant props = shimmer.
    // Fade to white (1.0 = no occlusion) over [fadeStart, fadeEnd] view-Z.
    //   * `centerPos.z > fadeStart` guard: at/below the band start the lerp
    //     never executes -> near-field AO is byte-identical to before.
    //   * fadeT >= 1.0 writes an exact 1.0 (no lerp rounding) past the end.
    //   * Degenerate band (end <= start, bad upload) is widened by 1 m so
    //     smoothstep can never divide by zero (SM3.0 NaN -> black frame).
    if (centerPos.z > fadeParams.x)
    {
        float fadeEnd = max(fadeParams.y, fadeParams.x + 1.0);
        float fadeT = smoothstep(fadeParams.x, fadeEnd, centerPos.z);
        occlusion = (fadeT >= 1.0) ? 1.0 : lerp(occlusion, 1.0, fadeT);
    }

    // --- Temporal reprojection ---
    // Temporal disabled / no-history path: c0.w is the history blend weight.
    // C++ uploads 0 when ssaoTemporalEnable is off (accepted baseline) or when
    // history/prev-depth is invalid, so no history can be blended. Skip
    // velocity/history/prev-depth/prev-normal sampling and return the
    // current-frame AO only. Occlusion is identical to the previous no-history
    // result; confidence is set to 1.0 (history is not consumed when w==0).
    if (ssaoParams.w <= 0.0)
    {
        // Lighting-aware gate + intensity (AO only where not directly lit).
        occlusion = SSAO_ApplyLightGate(occlusion, normal, lightDirView, aoGateParams);
        return float4(occlusion, 1.0, 0.0, 1.0);
    }

    // s3 (velocity) is bound only when g_velocityTex exists (postfx.cpp leaves
    // the stage empty otherwise). Decode [0,1] -> [-1,1] and reject the values
    // an unbound/stale read produces: black decodes to (-1,-1), white to
    // (1,1) - both implausible UV offsets that mirror the reprojection. NaN
    // fails the comparison too and falls back to zero. A real velocity is a
    // small UV delta, so valid data keeps its exact math.
    // Decode / gate / reproject are TemporalCommon.hlsli (shared with
    // SMAA_Temporal and MotionBlur_Burnout).
    float2 velocity = Temporal_SanitizeVelocity(
        Temporal_DecodeVelocity(tex2D(velocityTexture, IN.texCoord).rg), 0.999);

    float2 prevUV = Temporal_ReprojectUV(IN.texCoord, velocity);

    // Confidence: how likely the history sample is valid
    float confidence = 1.0;
    // Disocclusion: if previous UV is off-screen, zero out history.
    // Positive-form test so NaN UVs are rejected too.
    if (Temporal_UVInBounds(prevUV) < 0.5)
    {
        confidence = 0.0;
    }
    else
    {
        // Also check depth consistency for disocclusion.
        float4 historySample = tex2D(historyTexture, prevUV);

        // Carry the history's own confidence (.g, written by the return).
        confidence = historySample.g;

        // Depth-based history rejection is only meaningful against the
        // PREVIOUS-frame depth (s5). The current depth buffer at prevUV is
        // THIS frame's geometry: on a disocclusion it matches the center and
        // history was never rejected. s5 is bound only when g_prevDepthValid,
        // which is exactly histFlags.x, so gate the whole test on it - never
        // fall back to the current-frame depth (that was the AN1 #20 bug: the
        // old unconditional `prevDepth = tex2D(depthTexture, prevUV)` let the
        // test compare a frame against itself).
        if (histFlags.x > 0.5)
        {
            float prevDepth = tex2D(prevDepthTexture, prevUV).r;

            confidence *= Temporal_DepthConfidence(centerDepth, prevDepth);

            // ---- T5: Depth-aware disocclusion using previous-frame depth ----
            // centerPos.z IS GetViewPos's view-Z (same signed-denominator
            // guard), already computed above - no second linearization.
            // Linearize the prev depth with the SAME signed guard.
            float prevViewZ = Temporal_LinearizeViewZ(prevDepth, projInfo);
            confidence *= Temporal_DisocclusionWeight(centerPos.z, prevViewZ, histFlags.y);
        }

        // ---- T7: Normal history rejection using previous-frame normal (s6) ----
        // Gate on histFlags.z (prevNormalAvail)
        if (histFlags.z > 0.5)
        {
            float3 prevNormal = DecodeNormalRGB(tex2D(prevNormalTexture, prevUV).rgb);
            float normalMismatch = 1.0 - saturate(dot(normal, prevNormal));
            if (normalMismatch > 0.5)
            {
                confidence *= 0.25;  // heavily reduce history weight
            }
        }

        // ---- Cloud-shadow-style exponential history blend ----
        // NO confidence floor: confidence must be able to reach 0 on hard
        // disocclusion (helicopter blades, camera whipping past geometry).
        // The old max(confidence, 0.1) kept ~10% stale history every frame
        // and left ghost trails behind moving cutouts.
        occlusion = lerp(occlusion, historySample.r, ssaoParams.w * confidence);
    }

    // Clamp output
    occlusion = saturate(occlusion);

    // Lighting-aware gate + intensity AFTER the temporal blend: the history
    // (s4.r) keeps the raw occlusion, so a past gate can never be re-blended
    // in and the gate always re-evaluates against this frame's light.
    occlusion = SSAO_ApplyLightGate(occlusion, normal, lightDirView, aoGateParams);

    return float4(occlusion, confidence, 0.0, 1.0);
}
