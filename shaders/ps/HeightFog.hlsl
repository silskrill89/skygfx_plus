// HeightFog.hlsl - depth-INDEPENDENT analytic distance + height fog (ps_3_0)
// Fullscreen post-process: reads ONLY scene colour (s0 = padded front buffer,
// fetch x fbParams.xy). NO depth sampler, NO prepass-depth branch: the fog
// field is a continuous analytic function of the per-pixel world view ray,
// camera position and timecycle range, so it can never form silhouette /
// stair-step blocks at the edge of partial-coverage depth (the 2026-12-25
// 23:27 quarter-res mosaic).
//
// Model:
//   rayDir  = world view ray from camera basis (right/up/at) + NDC
//   t       = view-ray length at which the ray meets the ground/sea plane
//             z = 0 (downward rays), clamped to distEnd; upward rays use
//             distEnd (far horizon).
//   f       = saturate((t - distStart) / (distEnd - distStart))
//   tauH    = density * exp(-(y0-h0)/H) * t * integralFactor   (exp height fog
//             integral along the ray from camera height y0 to ray end height)
//   tauD    = kTauD * f * f                                     (far-horizon ramp)
//   horizon = exp(-max(rayDir.z,0) * skyFalloff)                (sky elevation
//             fade: level rays/horizon = 1, upper sky falls to ~0)
//   tau     = (tauH + tauD) * horizon
//   fog     = min(1 - exp(-tau), maxFog)
//   out     = lerp(scene, fogColor, fog)
//
// Calibration (see docs/reports/heightfog-mosaic-fix.md): daylight defaults
// give ~0.6 % at 30 m, ~4 % at 200 m, capped at maxFog 15 % from farClip on.
// Every constant is finite-guarded (no divide by zero, NaN lands on no fog).

sampler2D sceneTex : register(s0);

uniform float4 fogParams  : register(c0); // (density 1/m, H=m, h0=startH, maxFog)
uniform float4 fogColor   : register(c1); // fog RGB (config or calibrated timecycle)
uniform float4 projInfo   : register(c2); // (recipVW.x, recipVW.y, -nf/(f-n), f/(f-n))
uniform float4 fbParams   : register(c3); // (frontBufferU, frontBufferV, 0, 0)
uniform float4 camPos     : register(c4); // camera world position
uniform float4 camRight   : register(c5); // camera right  (unit, world)
uniform float4 camUp      : register(c6); // camera up     (unit, world)
uniform float4 camAt      : register(c7); // camera forward(unit, world)
uniform float4 fogDist    : register(c8); // (distStart m, distEnd m, skyFalloff, unused)

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;

    // Scene colour from the padded front buffer (scaled UV).
    float3 scene = tex2D(sceneTex, tex * fbParams.xy).rgb;

    // Per-pixel world view ray (unit).
    float2 ndc = tex * 2.0 - 1.0;
    ndc.y = -ndc.y;
    float3 rayDir = ndc.x * projInfo.x * camRight.xyz
                  + ndc.y * projInfo.y * camUp.xyz
                  + camAt.xyz;
    float rayLen = sqrt(dot(rayDir, rayDir));
    rayDir = rayDir / max(rayLen, 1e-5);

    // Distance-fog range (sanitized; caller already clamps, guards keep it
    // safe for any uploaded value).
    float dStart = max(fogDist.x, 1.0);
    float dEnd = max(fogDist.y, dStart + 1.0);
    float skyFalloff = max(fogDist.z, 0.01);

    // Analytic ray end distance: downward ray intersects the ground/sea
    // plane z = 0; upward rays (and camera at/below z=0) use the far
    // distance. Both branches are continuous at the horizon (tPlane ->
    // clipped to dEnd for shallow downward rays). No depth sample is read.
    float down = -rayDir.z;
    float planeHit = step(1e-4, down) * step(0.0, camPos.z);
    float tPlane = camPos.z / max(down, 1e-4);
    float t = lerp(dEnd, min(tPlane, dEnd), planeHit);
    t = clamp(t, 0.0, 20000.0);

    // World height at the ray end (0 on the plane hit, camera.z + dz*t
    // otherwise) and the exponential height-fog optical-depth integral.
    float worldZ = camPos.z + rayDir.z * t;
    float fogDensity = fogParams.x;
    float H = max(fogParams.y, 1e-3);
    float startHeight = fogParams.z;
    float maxFog = saturate(fogParams.w);
    float y0 = camPos.z;
    float dy = worldZ - y0;
    float expHeight = exp(clamp(-(y0 - startHeight) / H, -30.0, 12.0));
    float q = clamp(-dy / H, -20.0, 20.0);
    float small = step(abs(q), 1e-4);
    float denomQ = lerp(-q, 1.0, small);
    float denomQSafe = (abs(denomQ) < 1e-5) ? 1.0 : denomQ;
    float integralFactor = lerp((1.0 - exp(q)) / denomQSafe, 1.0, small);
    float tauH = fogDensity * expHeight * t * integralFactor;

    // Far-horizon distance ramp (was 0.25 with maxFog 0.35 = pale wash).
    float f = saturate((t - dStart) / (dEnd - dStart));
    float tauD = 0.10 * f * f;

    // Combined optical depth, weighted by the horizon elevation fade:
    // level/downward rays keep their full fog, upward rays fade to ~0 toward
    // the zenith so the upper sky stays its timecycle colour.
    float horizon = exp(-max(rayDir.z, 0.0) * skyFalloff);
    float tau = (tauH + tauD) * horizon;
    tau = clamp(tau, 0.0, 80.0);

    // NaN guard: NaN fails the compare and lands on the no-fog side.
    float totalFog = saturate(1.0 - exp(-tau));
    totalFog = (totalFog >= 0.0) ? totalFog : 0.0;
    totalFog = min(totalFog, maxFog);

    float3 result = lerp(scene, saturate(fogColor.rgb), totalFog);
    return float4(saturate(result), 1.0);
}
