// SMAA Temporal Motion Blur Pass (ps_3_0)
// Blends current frame with previous frame based on motion detection
// Moving edges get more blur for temporal stability
//
// Smooth motion-speed-weighted blending: never fully discards history,
// even at abrupt scene transitions (portals, interiors).
// History accumulates gradually; fast motion adapts faster but still smoothly.
//
// Temporal maths (velocity decode, reprojection, neighborhood clamp, depth
// rejection, blend curve) lives in include/TemporalCommon.hlsli - the SAME
// header SSAO_Temporal.hlsl and MotionBlur_Burnout.hlsl consume. What stays
// here is pass-specific policy: the luma/velocity motion signal, the radial
// edge weighting and the final resolve.
//
// Constants:
//   c0   = (blendStrength, motionScale, 0, 0)
//   c1   = (screenW, screenH, 1/screenW, 1/screenH)
//   c2   = (velocity, rotation, tanFovX, tanFovY) — velocity-driven temporal weight
//   c3   = (near, far, maxHistClamp, velToPx) — history reprojection params
//   c4   = (recipViewWindow.x, recipViewWindow.y, -n*f/(f-n), f/(f-n)) — projInfo
//   c5   = (prevDepthAvail, disocclusionThreshold, curDepthAvail, 0) — histFlags
//
// Textures:
//   s0 = current frame (after SMAA)
//   s1 = previous frame
//   s2 = velocity buffer (RG=velocity XY packed to [0,1])
//   s3 = current-frame depth (INTZ)   — bound only when depth is available
//   s4 = previous-frame depth (R32F)  — bound only when history is valid

#include "../include/TemporalCommon.hlsli"

sampler2D currentTex : register(s0);
sampler2D prevTex    : register(s1);
sampler2D velocityTex : register(s2);
// s3/s4 are gated by histFlags below: an unbound stage is never sampled.
sampler2D depthTexture : register(s3);
sampler2D prevDepthTexture : register(s4);

uniform float4 params : register(c0); // x=blendStrength, y=motionScale
uniform float4 screenSize : register(c1);
uniform float4 motionParams : register(c2); // x=velocity, y=rotation, z=tanFovX, w=tanFovY
uniform float4 histParams : register(c3); // x=near, y=far, z=maxHistClamp, w=velToPx
uniform float4 projInfo : register(c4); // recipViewWindow, -n*f/(f-n), f/(f-n)
uniform float4 histFlags : register(c5); // x=prevDepthAvail, y=disocclusionThreshold, z=curDepthAvail, w=0

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;
    float2 pixel = screenSize.zw;

    // Sample current and previous frame
    float3 current = tex2D(currentTex, tex).rgb;
    float3 prev = tex2D(prevTex, tex).rgb;

    // Sample velocity buffer for velocity-magnitude-driven motion signal.
    // s2 is bound only when a velocity buffer exists, and histParams.w
    // (velToPx) is 0 exactly then (postfx.cpp) -> NEVER sample it otherwise:
    // an unbound read decodes to a bogus (-1,-1) vector. Zero velocity is the
    // neutral fallback; the luma motion path is untouched.
    bool hasVel = histParams.w > 0.0;
    float2 velVec = float2(0.0, 0.0);
    if (hasVel)
        velVec = Temporal_DecodeVelocity(tex2D(velocityTex, tex).rg);

    // Calculate motion based on luminance difference
    float lumaDiff = abs(Luma(current) - Luma(prev)) * params.y;
    float motion = hasVel
        ? max(lumaDiff, Temporal_MotionSignalFromVelocity(velVec, 8.0) * params.y)
        : lumaDiff;

    // Clamp motion to [0, 1]
    motion = saturate(motion);

    // Sample neighbors for edge-aware blending
    float3 currentN = tex2D(currentTex, tex + float2(0, -pixel.y)).rgb;
    float3 currentS = tex2D(currentTex, tex + float2(0, pixel.y)).rgb;
    float3 currentE = tex2D(currentTex, tex + float2(pixel.x, 0)).rgb;
    float3 currentW = tex2D(currentTex, tex + float2(-pixel.x, 0)).rgb;

    float3 prevN = tex2D(prevTex, tex + float2(0, -pixel.y)).rgb;
    float3 prevS = tex2D(prevTex, tex + float2(0, pixel.y)).rgb;
    float3 prevE = tex2D(prevTex, tex + float2(pixel.x, 0)).rgb;
    float3 prevW = tex2D(prevTex, tex + float2(-pixel.x, 0)).rgb;

    // Calculate motion at neighbors
    float lumaDiffN = abs(Luma(currentN) - Luma(prevN)) * params.y;
    float lumaDiffS = abs(Luma(currentS) - Luma(prevS)) * params.y;
    float lumaDiffE = abs(Luma(currentE) - Luma(prevE)) * params.y;
    float lumaDiffW = abs(Luma(currentW) - Luma(prevW)) * params.y;

    float motionN = lumaDiffN;
    float motionS = lumaDiffS;
    float motionE = lumaDiffE;
    float motionW = lumaDiffW;

    if (hasVel)
    {
        motionN = max(lumaDiffN, Temporal_MotionSignal(tex2D(velocityTex, tex + float2(0, -pixel.y)).rg, 8.0) * params.y);
        motionS = max(lumaDiffS, Temporal_MotionSignal(tex2D(velocityTex, tex + float2(0, pixel.y)).rg, 8.0) * params.y);
        motionE = max(lumaDiffE, Temporal_MotionSignal(tex2D(velocityTex, tex + float2(pixel.x, 0)).rg, 8.0) * params.y);
        motionW = max(lumaDiffW, Temporal_MotionSignal(tex2D(velocityTex, tex + float2(-pixel.x, 0)).rg, 8.0) * params.y);
    }

    // Average motion in neighborhood
    float avgMotion = saturate((motion + motionN + motionS + motionE + motionW) * 0.2);

    // ---- Cloud-shadow-style exponential accumulation ----
    // Shared curve (TemporalCommon.hlsli): at rest the weight is params.x
    // (long accumulation); at full motion it approaches 1-params.x. The power
    // curve biases toward more history at moderate motion, then the result is
    // clamped so history is never fully discarded.
    float blendFactor = Temporal_BlendFactor(params.x, histParams.z, avgMotion, 1.5);

    // ---- Velocity-driven temporal weight (c2 = velocity, rotation, tanFovX, tanFovY) ----
    // Real-lens-style motion softness: camera motion raises the current-frame
    // fraction (less ghosting) while screen edges keep more history (softer,
    // like lens edge softness). FOV-normalized via tanFov so the radial
    // falloff is angular, not resolution-dependent. No luminance change,
    // no vignette darkening.
    float vel = saturate(motionParams.x + motionParams.y);
    float2 ndc = (tex - 0.5) * 2.0;
    float2 ang = ndc * float2(motionParams.z, motionParams.w);
    float radial = saturate(length(ang));
    float velScale = 1.0 + 0.6 * vel;             // more current when moving
    float edgeScale = 1.0 - 0.35 * radial * vel;  // edges keep more history
    blendFactor = clamp(blendFactor * velScale * edgeScale, params.x, histParams.z);

    // Reproject history using the velocity buffer (s2): sample the previous
    // frame at the position this pixel occupied last frame. velToPx (c3.w) is
    // 0 when no velocity buffer is bound, so the sample stays unshifted.
    // Reuses the center vector decoded above - the old code fetched the same
    // texel a second time.
    float2 velUV = hasVel ? velVec * histParams.w : float2(0.0, 0.0);
    float2 prevUV = Temporal_ReprojectUV(tex, velUV);

    // Off-screen / disocclusion rejection: if the reprojected sample falls
    // outside [0,1]^2 there is no valid history for this pixel. Sampling
    // anyway would clamp to the edge texels and blend them in as ghosting;
    // use the current frame (confidence = 0) instead.
    float3 hist = current;
    if (Temporal_UVInBounds(prevUV) > 0.5)
    {
        // Neighborhood colour clamp (TemporalCommon): stale or
        // mis-reprojected history cannot leave unbounded ghost trails.
        // When velocity is unavailable prevUV == tex, so the frame already
        // fetched above is the history sample - no second fetch.
        float3 histSample = hasVel ? tex2D(prevTex, prevUV).rgb : prev;
        hist = Temporal_NeighborhoodClamp(histSample, current,
                                          currentN, currentS, currentE, currentW);

        // ---- Depth-based history rejection ----
        // histFlags.z gates the current-depth reads (s3) and histFlags.x the
        // previous-frame depth (s4). With depth unavailable both are 0 and no
        // unbound stage is sampled -> identical to the pre-depth behavior.
        float depthConfidence = 1.0;
        if (histFlags.z > 0.5)
        {
            float centerDepth = tex2D(depthTexture, tex).r;
            // Sky / never-written INTZ is not a valid disocclusion signal.
            if (centerDepth > 1e-6 && centerDepth < 0.999)
            {
                // Current-depth heuristic: depth at the reprojected UV in THIS
                // frame (SSAO_Temporal's depthDiff/smoothstep window).
                float repDepth = tex2D(depthTexture, prevUV).r;
                if (repDepth > 1e-6 && repDepth < 0.999)
                {
                    depthConfidence *= Temporal_DepthConfidence(centerDepth, repDepth);
                }

                // Previous-frame depth delta, normalized by current view-Z.
                // Only when prev-depth history is valid (histFlags.x).
                if (histFlags.x > 0.5)
                {
                    float prevFrameDepth = tex2D(prevDepthTexture, prevUV).r;
                    float curViewZ = Temporal_LinearizeViewZ(centerDepth, projInfo);
                    float prevViewZ = Temporal_LinearizeViewZ(prevFrameDepth, projInfo);
                    depthConfidence *= Temporal_DisocclusionWeight(curViewZ, prevViewZ, histFlags.y);
                }
            }
        }
        // Reject history where the depth test found a disocclusion.
        hist = lerp(hist, current, 1.0 - depthConfidence);
    }

    // Blend current and reprojected history
    float3 result = lerp(hist, current, blendFactor);

    return float4(result, 1.0);
}
