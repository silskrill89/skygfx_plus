// Burnout Paradise-Style Motion Blur (ps_3_0)
// Inspired by GTA V's directional motion blur with jitter and velocity clamping
//
// Constants:
//   c0 = (blurStrength, radialStrength, maxSamples, speedFactor)
//        blurStrength   = speed-ramped strength (C++ effectiveStrength).
//        radialStrength = 0..1 blend of the radial (centre-out) direction.
//        maxSamples     = 8 (receipt only: the tap loop below is fixed at 8).
//        speedFactor    = multiplier applied to the camera term c2.x.
//   c1 = (screenW, screenH, 1/screenW, 1/screenH)
//        .xy = render dimensions, used for every pixel<->UV conversion,
//        .zw = one pixel in UV (pixel.x = 1/screenW, pixel.y = 1/screenH).
//   c2 = (cameraTerm, fullFrameW, fbScaleU, fbScaleV)
//        cameraTerm  = camera blur in UV-WIDTH units: camBlurPx / screenW
//                      (camera movement x strength x speed-ramp x camera-aware
//                      on the C++ side). The shader multiplies it by c0.w and
//                      converts to pixels via screenW (see blurAmountPx).
//        fullFrameW  = 0 edge-only lens blur (running) .. 1 full frame (vehicle)
//        fbScaleU/V  = (screenW/frontBufferW, screenH/frontBufferH): the front
//                      buffer holds the frame 1:1 at its top-left of a larger
//                      (e.g. 2048x2048) raster, so s0 fetches scale into the
//                      content region. s1/s2 are screen-sized -> UV 0..1 direct.
//   c3 = (near, far, tanFovX, maxBlurPx) — depth-aware blur scaling.
//        tanFovX (z) is uploaded for parity with the SMAA temporal pass and is
//        not consumed here. maxBlurPx (w) is the blur cap in SCREEN PIXELS and
//        is ISOTROPIC: the blur direction is normalised in pixel space and the
//        length applied there, so the cap is maxBlurPx in every direction
//        (it used to be maxBlurPx horizontally and maxBlurPx*H/W vertically).
//   c4 = (velocityValid, 0, 0, 0) — 1 only when s1 holds THIS frame's velocity
//        buffer. 0 keeps the legacy camera-only math untouched (s1 may be
//        unbound), so velocityBufferEnable=0 behaves exactly as before.
//   c5 = (focalRadius, focalSoftness, edgeGain, 0)
//        focalRadius  = half-extent (UV) of the clear centre box around the
//                       car; 0.20 = centre 40%. 0 disables the mask (legacy).
//        focalSoftness= smoothstep width outside the box.
//        edgeGain     = 1 keeps the blur radial at speed (ignores fullFrameW);
//                       0 reproduces the legacy lensW exactly.
//
// Textures:
//   s0 = current frame (front buffer — fetched at tex*fbScale)
//   s1 = motion buffer (RG=motion XY, B=motion magnitude, A=depth)
//   s2 = depth buffer (INTZ, sampled while depth hook is suspended)
//
// Temporal maths (velocity decode / length clamp, depth linearization) is
// include/TemporalCommon.hlsli - the SAME header the SSAO and SMAA temporal
// resolves consume. The directional scatter blur itself stays pass-specific.

#include "../include/TemporalCommon.hlsli"

sampler2D currentTex : register(s0);
sampler2D motionTex  : register(s1);
sampler2D depthTex   : register(s2);

uniform float4 blurParams    : register(c0);
uniform float4 screenSize    : register(c1);
uniform float4 cameraParams  : register(c2);
uniform float4 depthFov      : register(c3); // x=near, y=far, z=tanFovX, w=maxBlurPx
uniform float4 velocityParams: register(c4); // x=velocity buffer valid this frame
uniform float4 focalParams   : register(c5); // xy=box radius/softness, z=edge gain

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// Simple noise for jitter (reduces banding)
float2 Jitter(float2 tex, float2 color)
{
    // Magic offset from GTA V's jitter formula
    const float2 JitterOffset = { 58.164f, 47.13f };
    float2 jitterLookup = tex * JitterOffset + (color * 8.0f);
    // Simple hash-based noise
    float noise = frac(sin(dot(jitterLookup, float2(12.9898, 78.233))) * 43758.5453);
    return float2(noise - 0.5, noise - 0.5);
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;
    float2 screenDim = screenSize.xy; // w, h in pixels (c1.xy, >= 1 on the C++ side)
    float2 pixel = screenSize.zw;     // one pixel in UV: 1/w, 1/h
    float2 center = float2(0.5, 0.5);
    
    // Sample current pixel (front buffer content region — see fbScale above)
    float3 color = tex2D(currentTex, tex * cameraParams.zw).rgb;
    
    // Sample motion buffer
    float4 motionData = tex2D(motionTex, tex);
    float2 motionVector = Temporal_DecodeVelocity(motionData.rg); // Unpack from [0,1] to [-1,1]
    float motionMagnitude = motionData.b;

    // Blur cap as a UV-WIDTH fraction (maxBlurPx / screenW). Used ONLY as the
    // input clamp for the velocity-buffer path below; the rendered blur length
    // is capped in PIXEL space (see blurAmountPx) so the cap is isotropic.
    float maxBlurUV = depthFov.w * pixel.x;

    // Per-pixel velocity, only when s1 holds THIS frame's buffer (c4.x).
    // Clamp the vector length to maxBlurUV so one disocclusion/teleport spike
    // cannot whip the blur direction across the screen, and guard the
    // division with an epsilon (NaN renders black on ps_3_0). When the buffer
    // is invalid or disabled the legacy expressions below are left untouched.
    // (This clamp stays in UV: it only tames the velocity BUFFER input, and a
    //  tighter vertical limit there is conservative - the final step is capped
    // in pixels below regardless of direction.)
    if(velocityParams.x > 0.5)
    {
        motionVector = Temporal_ClampVelocity(motionVector, maxBlurUV);
        motionMagnitude = min(motionMagnitude, maxBlurUV);
    }

    // Calculate radial vector from screen center (vanishing point).
    // Normalised-UV space on purpose: radialDist is 0 at centre .. ~0.707 at
    // corners and radialW below depends on that 0..0.707 range.
    float2 radialVec = tex - center;
    float radialDist = length(radialVec);
    float2 radialDir = radialVec / max(radialDist, 0.001);
    
    // Combine motion vector with radial blur (Burnout style)
    // At screen center, use mostly motion vector
    // At edges, blend in radial component
    float radialBlend = saturate(radialDist * 2.0);
    float2 blurDir = lerp(motionVector, radialDir, radialBlend * blurParams.y);
    
    // Calculate blur amount based on:
    // 1. Motion magnitude from buffer
    // 2. Camera velocity (global movement, already speed-ramped on the C++ side)
    // 3. Speed factor from config
    // Units: UV-WIDTH fraction. blurAmount * screenW = blurred pixels along x
    // (the velocity magnitude is a UV delta and camBlurPx/screenW is a pixel
    // length over screenW, so both are fractions of the screen WIDTH). Every
    // term below is a dimensionless weight until blurAmountPx.
    float blurAmount = motionMagnitude * blurParams.x;
    blurAmount += cameraParams.x * blurParams.w; // Camera velocity contribution

    // Focal-point mask: keep a clear box around the car (centre 40% at the
    // default radius 0.20) and fade the blur back in outside it. Box SDF:
    // negative inside, 0 on the edge, positive outside. focalParams.x == 0
    // disables the mask so the legacy output is unchanged.
    float focalW = 1.0;
    if(focalParams.x > 0.0)
    {
        float2 q = abs(tex - center) - float2(focalParams.x, focalParams.x);
        float boxDist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        focalW = smoothstep(0.0, max(focalParams.y, 1e-4), boxDist);
    }

    // Lens weight: fullFrameW (cameraParams.y) ramps 0->1 with speed on the
    // C++ side. 0 = edge-only "running" blur (centre stays sharp, radial
    // falloff to the frame edges), 1 = uniform full-frame blur (bicycle and
    // vehicles). edgeGain (focalParams.z) = 1 keeps the radial profile no
    // matter what: the faster the camera moves, the more the edges blur
    // relative to the centre. radialDist is 0 at centre .. ~0.707 at corners,
    // so the 1.41421356 factor normalises corner weight to 1.
    float radialW = saturate(radialDist * 1.41421356);
    float lensW = lerp(radialW, 1.0, saturate(cameraParams.y) * (1.0 - saturate(focalParams.z)));
    blurAmount *= lensW * focalW;

    blurAmount = min(blurAmount, blurParams.z * 0.01); // Legacy maxSamples*0.01 UV-width clamp

    // Depth-aware blur scaling: linear eye-space depth from the INTZ buffer
    // (NormalBuffer.hlsl pattern). Far surfaces keep full blur; near surfaces
    // (lin -> near) fade toward 0 so the global camera-velocity term doesn't
    // smear close geometry.
    float z = tex2D(depthTex, tex).r;
    float lin = Temporal_LinearizeDepthNearFar(z, depthFov.x, depthFov.y);
    float depthW = saturate(lin / depthFov.y * 1.5);
    blurAmount *= depthW;

    // ---- Pixel-space length, early-out and step -------------------------
    // Convert the UV-width fraction to screen pixels (x). Positive test first
    // so a NaN/negative amount returns the untouched frame instead of falling
    // through a NaN min() to the cap.
    float blurAmountPx = blurAmount * screenDim.x;
    if(!(blurAmountPx > 0.0))
        return float4(color, 1.0); // zero (focal-box centre, zero depth weight) or NaN
    blurAmountPx = min(blurAmountPx, max(depthFov.w, 0.0)); // c3.w maxBlurPx cap

    // Early exit in PIXEL units. The old test was blurAmount < 0.001 in UV =
    // 0.001*1920 = 1.92 px at 1080p. That was written when the camera term
    // was a dimensionless number that overshot the UV slots (it pinned the cap
    // at almost any strength). Now the camera term is scaled in pixels
    // (camBlurPx = 32 * effectiveStrength * ramp * aware, then x speedFactor
    // here), so at the INI defaults (strength 0.4, speedFactor 0.3) the full
    // ramp value is 3.84 px before the lens/focal/depth weights and anything
    // below ramp ~0.71 fell under 1.92 px -> unblurred frame, and the blur
    // snapped in at 1.92 px instead of scaling with strength. 0.5 px is
    // sub-pixel (every tap lands in the centre bilinear footprint), so
    // skipping there is visually lossless while the effect is linear in the
    // strength knob down to that floor.
    if(blurAmountPx < 0.5)
        return float4(color, 1.0);

    // Direction -> step. blurDir is UV-space; a UV step is NOT isotropic in
    // pixels: |blurDir * (w,h)| is w along x but only h along y, so
    // normalising in UV and scaling by a width-derived length capped the blur
    // at 32 px along x and 32*(h/w) = 18 px along y at 1080p. Normalise the
    // direction in PIXEL space, apply the pixel length there, then convert
    // back to UV: the pixel-space direction is the same vector as before
    // ((dx*w, dy*h)), only the length becomes blurAmountPx pixels in every
    // direction. Zero/NaN direction -> the taps would all land on `color`
    // anyway, so return it directly (positive test: NaN fails it).
    float2 dirPx = blurDir * screenDim;
    float dirPxLen = length(dirPx);
    if(!(dirPxLen > 1e-7))
        return float4(color, 1.0);
    float2 blurStep = (dirPx / dirPxLen) * blurAmountPx * pixel; // px -> UV
    
    // Apply jitter to reduce banding (GTA V technique)
    float2 jitterOffset = Jitter(tex, color.rg);
    tex += blurStep * jitterOffset * 0.5;
    
    // Multi-sample blur (8 directional steps, ONE fetch per step = 8 taps).
    //
    // Chromatic aberration note: each step used to take 3 taps at per-channel
    // UV scales 1.0 / 0.98 / 0.96 and keep (R.r, G.g, B.b) - 24 full-screen
    // fetches. At a blur length of a few pixels those offsets differ by a
    // fraction of a pixel, so the split was visually identical to a single
    // tap while tripling the bandwidth. It is dropped here rather than kept
    // on 3 steps: a partial split reintroduces channel seams between the
    // affected and unaffected steps, and the fringing was never visible.
    float3 result = float3(0, 0, 0);
    float totalWeight = 0;
    
    // Center sample (highest weight)
    float centerWeight = 1.0;
    result += color * centerWeight;
    totalWeight += centerWeight;
    
    // Directional samples
    for(int i = 1; i <= 8; i++)
    {
        float t = (float)i / 8.0;
        float2 offset = blurStep * t;
        
        // Scale into the front-buffer content region AFTER combining screen
        // UV + offset (fbScale, see header) so taps stay screen-aligned.
        float2 sampleCoord = (tex + offset) * cameraParams.zw;
        float3 sample = tex2D(currentTex, sampleCoord).rgb;
        
        // Weight falloff (sharper center, softer edges)
        float weight = 1.0 - t;
        weight *= weight; // Quadratic falloff
        
        result += sample * weight;
        totalWeight += weight;
    }
    
    // Normalize
    result /= totalWeight;
    
    return float4(result, 1.0);
}
