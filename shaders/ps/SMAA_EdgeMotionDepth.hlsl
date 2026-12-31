// Combined Edge + Motion + Depth Detection (ps_3_0)
// Single pass that outputs data for both SMAA and SSAO
// RG = edges, luma | depth (SMAA blend weights)
// B = motion edge (temporal stabilization)
// A = packed depth (SSAO occlusion input)
//
// Constants:
//   c0 = (lumaThreshold, motionThreshold, motionScale, cameraMovement)
//   c1 = (screenW, screenH, 1/screenW, 1/screenH)
//   c2 = (projInfo.x, projInfo.y, projInfo.z, projInfo.w) - depth linearization
//        (uploaded by DrawSMAA_EdgeDetect; z = -n*f/(f-n), w = f/(f-n))
//
// Textures:
//   s0 = current frame (front buffer)
//   s1 = previous frame
//   s2 = depth buffer (INTZ or packed)
//   s3 = velocity buffer (RG=velocity XY, B=magnitude)

sampler2D currentTex  : register(s0);
sampler2D prevTex     : register(s1);
sampler2D depthTex    : register(s2);
sampler2D velocityTex : register(s3);

uniform float4 edgeParams : register(c0); // x=lumaThresh, y=motionThresh, z=motionScale, w=cameraMovement
uniform float4 screenSize : register(c1);
uniform float4 projInfo   : register(c2);

#define SMAA_RT_METRICS float4(screenSize.zw, screenSize.xy)
#define SMAA_HLSL_3 1
#define SMAA_INCLUDE_VS 0
#define SMAA_INCLUDE_PS 1
#define SMAA_THRESHOLD edgeParams.x
// Relative view-Z difference that counts as a depth edge (10% of the center
// pixel's view distance): far silhouettes fire, a grazing ground plane (a few
// percent per pixel) does not.
#define SMAA_DEPTH_REL_THRESHOLD 0.1

#include "SMAA.hlsli"

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float PackDepth(float depth)
{
    // INTZ is already normalized to [0,1] - pack it as-is. The old code
    // multiplied by edgeParams.w, which is cameraMovement (see c0 layout),
    // so the packed depth collapsed to 0 whenever the camera was static.
    return saturate(depth);
}

float LinearizeViewZ(float d)
{
    // Same convention as Temporal_LinearizeViewZ (TemporalCommon.hlsli):
    // projInfo.z is negative and projInfo.w = f/(f-n), so a far-plane
    // sample maps to +far and the near plane to +n.
    float denom = d - projInfo.w;
    if(abs(denom) < 1e-9)
        denom = denom < 0.0 ? -1e-9 : 1e-9;
    return projInfo.z / denom;
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 texcoord = IN.texCoord;
    float2 pixel = screenSize.zw;
    
    // ===== Luma Edge Detection (RG) =====
    float4 offset[3];
    offset[0] = SMAA_RT_METRICS.xyxy * float4(-1.0, 0.0, 0.0, -1.0) + texcoord.xyxy;
    offset[1] = SMAA_RT_METRICS.xyxy * float4( 1.0, 0.0, 0.0,  1.0) + texcoord.xyxy;
    offset[2] = SMAA_RT_METRICS.xyxy * float4(-2.0, 0.0, 0.0, -2.0) + texcoord.xyxy;
    float2 lumaEdges = SMAALumaEdgeDetectionPS(texcoord, offset, currentTex);

    // ===== Depth Edge Detection (merged into RG) =====
    // s2 is INTZ (or the far-plane dummy): INTZ is already [0,1] and a 0
    // sample means "never written" (same 1e-6 guard as the SSAO/temporal
    // passes), so those pixels contribute no depth edge instead of claiming
    // the near plane.
    float depth  = tex2D(depthTex, texcoord).r;
    float depthL = tex2D(depthTex, offset[0].xy).r;
    float depthT = tex2D(depthTex, offset[0].zw).r;
    float2 depthEdges = float2(0.0, 0.0);
    if(depth > 1e-6 && depthL > 1e-6 && depthT > 1e-6){
        // Relative view-space threshold: a palm silhouette against the sky
        // is orders of magnitude apart, while a grazing ground plane only
        // changes a few percent per pixel (so it is not smeared).
        float zC = LinearizeViewZ(depth);
        float zL = LinearizeViewZ(depthL);
        float zT = LinearizeViewZ(depthT);
        depthEdges.x = step(SMAA_DEPTH_REL_THRESHOLD * zC, abs(zC - zL));
        depthEdges.y = step(SMAA_DEPTH_REL_THRESHOLD * zC, abs(zC - zT));
    }
    // Luma is the primary signal; depth only ADDS edges luma missed
    // (low-contrast foliage/sky boundaries) and never removes one.
    float2 mergedEdges = max(lumaEdges, depthEdges);

    // ===== Motion Detection (B) =====
    // Camera movement increases threshold to reduce jitter
    float dynamicMotionThresh = edgeParams.y + (edgeParams.w * 0.5f); // base + camera movement
    
    // Signal 1: Luma diff (scene changes — explosions, spawning, lighting shifts)
    float3 current = tex2D(currentTex, texcoord).rgb;
    float3 prev = tex2D(prevTex, texcoord).rgb;
    float lumaMotion = abs(Luma(current) - Luma(prev)) * edgeParams.z;
    
    // Signal 2: Velocity buffer (actual per-pixel motion vectors from depth reconstruction)
    // s3 is bound only when g_velocityTex exists; an unbound read is black or
    // undefined. A packed magnitude is [0,1] by construction, so anything else
    // (NaN included) contributes no motion instead of poisoning the max().
    float velocityMag = tex2D(velocityTex, texcoord).b;
    velocityMag = (velocityMag >= 0.0 && velocityMag <= 1.0) ? velocityMag : 0.0;
    float velocityMotion = velocityMag * edgeParams.z;
    
    // Combine: max of both signals catches all motion sources
    float combinedMotion = max(lumaMotion, velocityMotion);
    
    // Check neighbors for luma gradient (spatial enhancement)
    float3 prevN = tex2D(prevTex, texcoord + float2(0, -pixel.y)).rgb;
    float3 prevS = tex2D(prevTex, texcoord + float2(0, pixel.y)).rgb;
    float3 prevE = tex2D(prevTex, texcoord + float2(pixel.x, 0)).rgb;
    float3 prevW = tex2D(prevTex, texcoord + float2(-pixel.x, 0)).rgb;
    
    float maxSpatialMotion = max(combinedMotion, max(
        max(abs(Luma(current) - Luma(prevN)), abs(Luma(current) - Luma(prevS))),
        max(abs(Luma(current) - Luma(prevE)), abs(Luma(current) - Luma(prevW)))
    )) * edgeParams.z;
    
    // Apply dynamic threshold based on camera movement
    float motionEdge = saturate(maxSpatialMotion / max(0.001f, dynamicMotionThresh));
    
    // ===== Depth Sampling (A) =====
    // Same center sample as the depth-edge test above. A never-written depth
    // reads 0; PackDepth(0) would claim the near plane, so emit far depth
    // (1.0) instead.
    float packedDepth = (depth > 1e-6) ? PackDepth(depth) : 1.0;

    // Output: RG=edges (luma | depth), B=motion, A=depth
    return float4(mergedEdges, motionEdge, packedDepth);
}
