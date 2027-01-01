// HeightFog.hlsl - depth-INDEPENDENT analytic distance + height fog (ps_3_0)
// Fullscreen post-process: reads ONLY scene colour (s0 = padded front buffer,
// fetch x fbParams.xy). NO depth sampler, NO prepass-depth branch: the fog
// field is a continuous analytic function of the per-pixel world view ray,
// camera position and timecycle range, so it can never form silhouette /
// stair-step blocks at the edge of partial-coverage depth (the 2026-12-25
// 23:27 quarter-res mosaic).
//
// Model (hybrid curve, 2027-01-01 scope extension): the first half of the
// timecycle range follows the VANILLA law (RenderWare rwFOGTYPELINEAR ramps
// opacity 0->1 linearly between the camera fog distance FogSt and the far
// clip FarClp); beyond join+window the ORIGINAL Koschmieder exponential
// (distance-fog.md) takes over. The two raw formulas are lerped in OPTICAL
// DEPTH across a one-sided smoothstep window (C0+C1 at both edges, no seam).
// The height term is unchanged from 2026-12-31; the sky-elevation fade is
// EXTENDED by fix A (2027-01-01, signed off): see the sky-family elevation
// fade in the FAMILY SPLIT block below (bounds uploaded in c2.z/c2.w).
//   rayDir  = world view ray from camera basis (right/up/at) + NDC
//   t       = view-ray length at which the ray meets the ground/sea plane
//             z = 0 (downward rays), clamped to distEnd; upward rays use
//             distEnd (far horizon).
//   t       = min(t, distEnd)                                  (horizon clamp)
//   span    = distEnd - distStart ; join = distStart + 0.5*span
//   winW    = 0.125 * span                                      (window width)
//   fV      = saturate((t - distStart) / span)                  (seg A: vanilla)
//   tauV    = -log(max(1 - fV, 1e-4)) * wx                      (seg A tau x wx)
//   tauK    = beta * max(t - distStart, 0)                      (seg B: original
//             Koschmieder; beta already includes wx)
//   s       = smoothstep((t - join) / winW)                     (0 at join,
//             1 at join+winW; zero slope at BOTH edges => C0+C1)
//   tau0    = lerp(tauV, tauK, s)        (= wx * lerp(tauV0, tauK0, s):
//             the weather/night multiplier hits the COMBINED curve once)
//   tauD    = -log(max(1 - (1-exp(-tau0))*horizon, 1e-4))       (sky fade on
//             the OPACITY so the zenith stays clean)
//   tauH    = heightDensity * exp(-(y0-h0)/H) * t * integralFactor
//             (exp height fog integral along the ray, unchanged term)
//   horizon = exp(-max(rayDir.z,0) * skyFalloff)               (sky elevation
//             fade: level rays/horizon = 1, upper sky falls to ~0)
//   tau     = tauD + tauH * horizon
//   fog     = min(1 - exp(-tau), maxFog)                       (maxFog 0.94)
//   FAMILY SPLIT (2027-01-01 fog-cloud blend, user evidence 14:17 aerial):
//     geoFam = planeHit * step(tPlane, dEnd)  (downward ray whose ground-plane
//             hit lies INSIDE the far clip - that pixel can only be world
//             geometry; beyond the clip the ray only ever sees sky/clouds)
//     farRamp  = smoothstep over the last 15 % of [dStart, dEnd] (C0/C1)
//     geometry : fog = lerp(fog, 1.0, farRamp)   -> the draw-distance edge is
//                SWALLOWED (vanilla rwFOGTYPELINEAR reaches exactly 100 % at
//                FarClp; the old 0.94 ceiling left a visible world edge)
//     sky/cloud: fog = min(fog, skyCap=c3.w=0.40) -> the native cloud layer
//                (drawn fog-free in vanilla: clouds force FOGENABLE=0) is
//                never erased by this post pass; clouds stay layered over the
//                horizon haze instead of dissolving into it
//   SKY-RAY ELEVATION FADE (fix A, 2027-01-01, signed off):
//     skyFamily fog *= 1 - smoothstep(c2.z, c2.w, max(rayDir.z, 0))
//       rayDir.z = sin(view-ray elevation): 0 at the horizon, 1 at the zenith.
//       Bounds c2.z/c2.w (default 0.15..0.45 = ~8.6..26.8 deg) are uploaded
//       by DrawHeightFog (postfx_atmos.cpp kSkyElevFadeLo/Hi) and guarded
//       here against a stale/zero/non-finite upload (same pattern as skyCap).
//       Effect: the far-field warm-grey veil no longer rides UP the sky, so
//       the graded timecycle colour survives above the horizon band. The
//       sub-8.6 deg horizon/cloud band is UNCHANGED (skyCap 0.40 behaviour
//       kept for the fog-cloud blend), and the geometry family is UNCHANGED
//       (its rays point down -> max(rayDir.z,0)=0 -> factor 1). Pure ALU.
//   out     = lerp(scene, fogColor, fog)
//
// Clear midday ground-level curve (EXTRASUNNY_LA, FogSt 10, FarClp 800):
// hybrid = vanilla-exact to the join 405 m (49 % at 400 m), then the
// original exponential (91 % at 800 m, +height ~92 %) - diagram and the
// C0/C1 continuity proof: docs/reports/fog-vanilla-match.md.
// Every constant is finite-guarded (no divide by zero, NaN lands on no fog).

sampler2D sceneTex : register(s0);

uniform float4 fogParams  : register(c0); // (heightDensity 1/m, H=m, h0=startH, maxFog)
uniform float4 fogColor   : register(c1); // fog RGB (config or calibrated timecycle)
uniform float4 projInfo   : register(c2); // (recipVW.x, recipVW.y, skyElevFadeLo, skyElevFadeHi)
                                           // xy = view-window reciprocals (ray build);
                                           // zw = fix A sky-ray elevation-fade bounds -
                                           // this pass never depth-linearizes, so the
                                           // canonical projInfo.z/w are free here
                                           // (uploaded per frame by DrawHeightFog)
uniform float4 fbParams   : register(c3); // (frontBufferU, frontBufferV, wxMult, skyFogCap)
uniform float4 camPos     : register(c4); // camera world position
uniform float4 camRight   : register(c5); // camera right  (unit, world)
uniform float4 camUp      : register(c6); // camera up     (unit, world)
uniform float4 camAt      : register(c7); // camera forward(unit, world)
uniform float4 fogDist    : register(c8); // (distStart m, seg-B Koschmieder beta 1/m, skyFalloff, distEnd m)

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
    // safe for any uploaded value). distStart may be NEGATIVE (vanilla FogSt
    // is -22..-200 for cloudy/foggy/sandstorm rows = fog already at the
    // camera), so it is clamped into [-2000, dEnd-1], never floored at 1.
    float dEnd = max(fogDist.w, 1.0);
    float dStart = clamp(fogDist.x, -2000.0, dEnd - 1.0);
    float beta = clamp(fogDist.y, 0.0, 0.05);   // segment-B Koschmieder beta 1/m (incl. wx)
    float skyFalloff = max(fogDist.z, 0.01);
    float wx = clamp(fbParams.z, 0.1, 4.0);     // combined weather/night multiplier (segment A)
    // Sky-family fog ceiling (c3.w, uploaded by DrawHeightFog). Guards a
    // stale/zero constant: 0 would mean "no horizon haze at all", so fall
    // back to the legacy 0.94 ceiling instead.
    float skyCap = saturate(fbParams.w);
    skyCap = (skyCap > 0.01) ? skyCap : 0.94;

    // Sky-ray elevation fade bounds (fix A; c2.z/c2.w, uploaded by
    // DrawHeightFog). Guards: a stale/zero/non-finite upload (another pass's
    // projInfo leaked, constant never written) falls back to the landed
    // 0.15..0.45 so the fade can never invert or NaN the sky family.
    float elevLo = projInfo.z;
    float elevHi = projInfo.w;
    if(!(elevHi > elevLo) || !(elevLo >= 0.0f) || !(elevHi <= 1.0f)){
        elevLo = 0.15f;
        elevHi = 0.45f;
    }

    // Analytic ray end distance: downward ray intersects the ground/sea
    // plane z = 0; upward rays (and camera at/below z=0) use the far
    // distance. Both branches are continuous at the horizon (tPlane ->
    // clipped to dEnd for shallow downward rays). No depth sample is read.
    float down = -rayDir.z;
    float planeHit = step(1e-4, down) * step(0.0, camPos.z);
    float tPlane = camPos.z / max(down, 1e-4);
    float t = lerp(dEnd, min(tPlane, dEnd), planeHit);
    t = clamp(t, 0.0, 20000.0);
    t = min(t, dEnd);                                  // horizon clamp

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

    // Distance fog: HYBRID curve (2027-01-01 scope extension).
    //   segment A (t <= join):      VANILLA LINEAR RAMP - RenderWare
    //     rwFOGTYPELINEAR between the camera fog distance (FogSt) and the far
    //     clip (FarClp): bit-faithful near-field haze, scaled by wx once.
    //   segment B (t >= join+winW): ORIGINAL KOSCHMIEDER exponential
    //     (tau = beta*(t-distStart), beta from distance-fog.md incl. wx) -
    //     accurate far field/horizon.
    //   join   = midpoint of [distStart, distEnd] (spec).
    //   window = 12.5 % of span after the join: smoothstep lerps the two
    //     RAW optical depths; smoothstep has zero slope at both edges, so
    //     value AND slope match segment A at the join and segment B at the
    //     window end - C0+C1, no visible seam. Pure ALU (no branch, no fetch).
    // wx lands exactly once: lerp is linear, so tau0 = wx*lerp(tauV0,
    // tauK0, s) - segment A scales tauV by wx, segment B already carries wx
    // inside beta. The sky-elevation fade multiplies the OPACITY (as before)
    // so the zenith stays clean; 1e-4 floors keep -log() finite.
    float spanS = max(dEnd - dStart, 1.0);
    float joinT = dStart + 0.5 * spanS;
    float winW = max(0.125 * spanS, 0.01);
    float fV = saturate((t - dStart) / spanS);              // vanilla linear 0..1
    float tauV = -log(max(1.0 - fV, 1e-4)) * wx;           // seg A optical depth x wx
    float tauK = beta * max(t - dStart, 0.0);               // seg B (beta has wx)
    float x = saturate((t - joinT) / winW);                 // 0 at join, 1 at window end
    float s = x * x * (3.0 - 2.0 * x);                      // smoothstep (C1 at edges)
    float tau0 = lerp(tauV, tauK, s);

    float horizon = exp(-max(rayDir.z, 0.0) * skyFalloff);
    float f0 = 1.0 - exp(-tau0);
    float tauD = -log(max(1.0 - f0 * horizon, 1e-4));

    // Height term keeps its original horizon weighting.
    float tau = tauD + tauH * horizon;
    tau = clamp(tau, 0.0, 80.0);

    // NaN guard: NaN fails the compare and lands on the no-fog side.
    float totalFog = saturate(1.0 - exp(-tau));
    totalFog = (totalFog >= 0.0) ? totalFog : 0.0;
    totalFog = min(totalFog, maxFog);

    // ---- family split: geometry vs sky/cloud (fog-cloud blend) ------------
    // geoFam: a downward ray whose ground-plane hit lands inside the far clip
    // can only be showing world geometry (anything past the clip is sky/cloud),
    // so it takes the vanilla far-edge swallow; every other ray sees only sky
    // and clouds and is held at skyCap so the native cloud layer survives the
    // post fog (vanilla draws clouds with fog OFF). farRamp is a one-sided
    // smoothstep over the last 15 % of the range: C0/C1 at its start edge, so
    // the mid-field hybrid calibration (fog-vanilla-match.md) is untouched.
    float geoFam   = planeHit * step(tPlane, dEnd);
    float rampW    = max(0.15 * spanS, 1.0);
    float rampX    = saturate((t - (dEnd - rampW)) / rampW);
    float farRamp  = rampX * rampX * (3.0 - 2.0 * rampX);
    float fogGeo   = lerp(totalFog, 1.0, farRamp);
    float fogSky   = min(totalFog, skyCap);
    // Fix A: ELEVATION FADE for SKY rays - the far-field veil must not ride
    // up the sky. fogSky fades with the view-ray elevation (smoothstep over
    // [elevLo, elevHi] of sin(elevation), manual form = C0/C1 like every
    // other smoothstep here). Below elevLo (~8.6 deg) the factor is exactly
    // 1 -> the horizon/cloud band keeps the landed skyCap 0.40 behaviour;
    // geometry rays point down -> max(rayDir.z,0)=0 -> factor 1, so the
    // geometry family and its far-edge swallow are byte-identical.
    float efT     = saturate((max(rayDir.z, 0.0) - elevLo) / max(elevHi - elevLo, 1e-4));
    float skyElev = 1.0 - efT * efT * (3.0 - 2.0 * efT);
    fogSky *= skyElev;
    totalFog       = lerp(fogSky, fogGeo, geoFam);
    totalFog       = (totalFog >= 0.0) ? totalFog : 0.0;

    float3 result = lerp(scene, saturate(fogColor.rgb), totalFog);
    return float4(saturate(result), 1.0);
}
