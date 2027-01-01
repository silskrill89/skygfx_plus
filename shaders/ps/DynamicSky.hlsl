// DynamicSky.hlsl - Dynamic sky with volumetric cloud clumps (ps_3_0)
// Unified sky + clouds system tied to weather/timecycle.
// Replaces IBL_SkyCloud with multi-layer sky and spawnable cloud clumps.
//
// Based on Ren712 dynamic sky concept, CloudWorks noise, Disney BRDF.
//
// c0 = screenParams (w, h, 1/w, 1/h)
// c1 = skyColors (topR, topG, topB, fogPresent)
// c2 = cloudParams (time, cloudCoverage, cloudAlpha, cloudSpeed)
// c3 = sunData (sunDirX, sunDirY, sunDirZ, sunBrightness)
// c4 = horizonColors (horR, horG, horB, horizonBlend)
// c5 = moonData (moonDirX, moonDirY, moonDirZ, moonPhase)
// c6 = cloudClumpParams (clumpScale, clumpDensity, clumpSoftness, clumpCount)
// c7 = weatherFog (fogR, fogG, fogB, fogDensity)
// c8 = weatherType (currentWeather, oldWeather, weatherInterp, smogBoost)
//      smogBoost = vanilla smog weight of weather 2/3 (EXTRASUNNY/SUNNY_SMOG_LA)
//      * the vanilla altitude gate (1 at/below 20 m -> 0 at/above 220 m,
//      gta-reversed TimeCycle.cpp:308,317-343).
// c9 = mieParams (miePhase, lobeStrength, mieScatter, reserved)
//      R-22 Mie sun lobe. lobeStrength 0 makes the lobe a no-op and the old sun
//      glow stays bit-identical, but c9 MUST still be uploaded explicitly:
//      pixel-shader constants are device state that persists across draws and
//      other passes write c9 (sunShadow, SSAO_Temporal, TonemapLUT), so an
//      unset c9 reads the previous pass's value, never a guaranteed 0. The
//      phase asymmetry is g = -0.49 - miePhase/2 (GTA V SkySettings.cpp:406-412).

// No texture samplers: every layer is procedural, and this pass binds nothing
// to s0-s2.
float4 screenParams    : register(c0);
float4 skyColors       : register(c1);
float4 cloudParams     : register(c2);
float4 sunData         : register(c3);
float4 horizonColors   : register(c4);
float4 moonData        : register(c5);
float4 cloudClump      : register(c6);
float4 weatherFog      : register(c7);
float4 weatherType     : register(c8);
float4 mieParams       : register(c9);

// Sin-free hashes (Hoskins "hash without sine"). hash21 is the same
// construction as WaterHash2 in Water_Parallax.hlsl. Noise.hlsl is deliberately
// NOT included: its hash is a fetch of the packed s9 tile, and this pass never
// binds s9 (an unbound sampler would read 0 and flatten the sky).
float hash11(float n) {
    n = frac(n * 0.1031);
    n *= n + 33.33;
    n *= n + n;
    return frac(n);
}

float hash21(float2 p) {
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float noise3d(float3 p) {
    float3 fr = floor(p);
    float3 ft = frac(p);
    float n = 1153.0 * fr.x + 2381.0 * fr.y + fr.z;
    float nr = n + 1153.0;
    float nd = n + 2381.0;
    float no = nr + 2381.0;
    float v  = lerp(hash11(n), hash11(n + 1.0), ft.z);
    float vr = lerp(hash11(nr), hash11(nr + 1.0), ft.z);
    float vd = lerp(hash11(nd), hash11(nd + 1.0), ft.z);
    float vo = lerp(hash11(no), hash11(no + 1.0), ft.z);
    return lerp(lerp(v, vr, ft.x), lerp(vd, vo, ft.x), ft.y);
}

// 2 octaves (weights sum to 1.0): the 4-octave stack cost 2x more noise3d
// for detail that the smoothstep coverage mask discards anyway.
float fbm(float3 p) {
    float f = 0.0;
    f += 0.6667 * noise3d(p); p *= 2.01;
    f += 0.3333 * noise3d(p);
    return f;
}

// Multi-clump cloud field
float cloudField(float3 pos, float time, float coverage)
{
    float result = 0.0;
    float density = cloudClump.y * coverage;
    float softness = cloudClump.z;
    int count = (int)cloudClump.w;

    // Generate clump positions from hash
    for(int i = 0; i < 8; i++)
    {
        if(i >= count) break;
        float fi = (float)i;
        float3 center = float3(
            hash11(fi * 17.0 + 1.0) * 2.0 - 1.0,
            hash11(fi * 31.0 + 2.0) * 0.3 + 0.5,  // upper sky
            hash11(fi * 43.0 + 3.0) * 2.0 - 1.0
        );
        center.xz += time * 0.02 * float2(hash11(fi * 7.0), hash11(fi * 11.0));
        float radius = 0.15 + hash11(fi * 53.0) * 0.2;

        // Sphere falloff with noise displacement on the surface.
        float dist = length(pos - center);
        float sphere = saturate(1.0 - dist / max(radius, 1e-7));
        // pow(0, 0) is undefined in SM3.0 (NaN -> black): floor the exponent.
        sphere = pow(sphere, max(softness, 1e-3));
        sphere *= smoothstep(0.3, 0.7, fbm(pos * cloudClump.x + center * 0.5));
        result += sphere;
    }

    return saturate(result * density);
}

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    float time = cloudParams.x;
    float coverage = cloudParams.y;
    float cloudAlpha = cloudParams.z;
    float cloudSpeed = cloudParams.w;

    // ---- Range validation: clamp all incoming constants to valid ranges ----
    // This prevents corrupted timecycle values from destroying the sky
    float3 zenith = saturate(skyColors.rgb);
    float3 horizon = saturate(horizonColors.rgb);
    float3 fogColor = saturate(weatherFog.rgb);
    float fogDensity = saturate(weatherFog.w);
    float sunBright = saturate(sunData.w);
    float sunLen = length(sunData.xyz);
    float3 sunDir = sunLen > 1e-6 ? sunData.xyz / sunLen : float3(0.0, 0.0, 1.0);
    float moonLen = length(moonData.xyz);
    float3 moonDir = moonLen > 1e-6 ? moonData.xyz / moonLen : float3(0.0, 0.0, 1.0);
    float cloudA = saturate(cloudAlpha);
    float cov = saturate(coverage);
    float smogBoost = saturate(weatherType.w);

    // ---- Sky gradient ----
    // The IBL capture is a direction lookup, and its consumers pin the v axis
    // to sin(elevation) with z up: SkyElevation() in VehiclePBR_Modern.hlsl
    // (and GTA5_SkyElevation) sample v = N.z*0.5 + 0.5, i.e. N.z = 2*v - 1.
    // The fullscreen quad maps uv straight onto the target (SetupFullscreenQuad:
    // TL uv (0,0) ... BL uv (0,1)), so texture v == uv.y and the elevation a
    // texel must be shaded at is simply
    //     height = sin(elevation) = N.z = 2*uv.y - 1 = ndc.y.
    // The old code reconstructed a perspective ray with a fixed 70 deg FOV;
    // that capped height at ~0.57 even on the v=1 row, so the zenith row never
    // reached the zenith colour and the whole upper hemisphere was biased
    // toward the horizon. saturate keeps the below-horizon half (v < 0.5) on
    // the horizon colour instead of mirroring it back up: this capture's lower
    // rows are the ground hemisphere.
    float height = saturate(uv.y * 2.0 - 1.0);

    // Smooth sky gradient with horizon blending
    float skyGrad = saturate(height * height * 1.5);
    float3 skyColor = lerp(horizon, zenith, skyGrad);

    // ---- Timecycle sky floor ----
    // c1/c4 are the game's own sky top/bottom for this frame, so this gradient
    // is the darkest colour the sky may ever return. Every later branch - the
    // horizon fog lerp toward lowClouds, the cloud composite, the smog tint -
    // can only pull the result DOWN, and at night those targets are near zero
    // while the sky itself is still ~(0,23,24)..(0,31,32). One branch handing
    // back pure black makes the IBL capture black, and that capture feeds the
    // PBR ambient and reflection terms, so the whole night world goes black.
    // Keeping the pre-branch gradient and max()-ing it back at the end makes
    // every branch brightness-only: no branch can output black.
    float3 skyFloor = skyColor;

    // Fog blend at horizon
    float fogBlend = saturate(1.0 - height * 3.0) * fogDensity;
    skyColor = lerp(skyColor, fogColor, fogBlend);

    // ---- Mie sun lobe (R-22) ----
    // GTA V sky_system.fx:537-551 (calcSunData) + :874-877 (non-additive
    // composite). g = -0.49 - miePhase/2 (SkySettings.cpp:406-412); negative g
    // is forward scatter toward the sun. Everything here is a no-op when
    // lobeStrength (c9.y) is 0: invAlpha is exactly 1 and the add is exactly 0.
    float lobeStrength = saturate(mieParams.y);

    // Per-pixel view direction. The IBL consumers pin v to sin(elevation) with
    // z up (see the gradient comment above), so v is the elevation axis; u is
    // free and is taken as azimuth. This is the convention R-23/R-24 must reuse.
    // Unit length by construction - r^2 + z^2 = (1 - z^2) + z^2 = 1 - so there
    // is no normalize (and no zero-length guard) to apply.
    float  vz  = uv.y * 2.0 - 1.0;
    float  vr  = sqrt(saturate(1.0 - vz * vz));
    float  vaz = uv.x * 6.2831853;
    float3 viewDir = float3(vr * cos(vaz), vr * sin(vaz), vz);

    // sunDir is already length-guarded and normalized above.
    float cosTheta = dot(viewDir, -sunDir); // angle between the ray and the sun
    // g must stay inside (-1, 1): the Henyey-Greenstein phase is only defined
    // there. |g| >= 1 makes phaseK <= 0, and |g| > 1.8e19 overflows g*g to
    // inf so phaseK = inf/inf = NaN (c9 is shared device state, see header).
    float g  = clamp(-0.49 - mieParams.x * 0.5, -0.999, 0.999);
    float gg = g * g;
    // Cornette-Shanks phase denominator; floored before pow() because a
    // non-positive base is undefined in SM3.0 (NaN propagates as black).
    float phaseDenom = max(1.0 + gg - 2.0 * g * cosTheta, 1e-4);
    // Henyey-Greenstein normalisation phaseK = 3(1-g^2)/(2(2+g^2))
    //                                          = 1.5(1-g^2)/(2+g^2);
    // 2 + g^2 >= 2, so its denominator never needs a guard.
    float phaseK = 1.5 * (1.0 - gg) / (2.0 + gg);
    // mieScatter <= 0 means unit scatter; otherwise it is the /1000 GTA V scale.
    float scatterScale = mieParams.z > 0.0 ? mieParams.z * 0.001 : 1.0;
    float phase = (1.0 + cosTheta * cosTheta) / pow(phaseDenom, 1.5)
                  * phaseK * scatterScale;
    float lobe  = saturate(phase) * lobeStrength;

    // Non-additive composite: darken the sky by the inverse of the lobe, then
    // add the sun colour (the bright halo with the dark rim GTA V shows).
    float  invAlpha = saturate(1.0 - lobe);
    float3 mieSun   = float3(1.0, 0.95, 0.8) * sunBright * lobe;
    skyColor = skyColor * invAlpha + mieSun;

    // ---- Sun glow ----
    // v is the elevation axis (z up, v = N.z*0.5 + 0.5), so the disc's vertical
    // position comes from sunDir.z, not sunDir.y: at noon (sun overhead) it must
    // land on the v=1 zenith row, and at sunrise on the v=0.5 horizon row. u is
    // the horizontal axis (sunDir.x as a simple horizontal proxy).
    // legacyWeight fades the old additive glow/disc out as the Mie lobe takes
    // over; it is exactly 1 at lobeStrength 0, so the default is unchanged.
    float2 sunUV = float2(sunDir.x * 0.5 + 0.5, sunDir.z * 0.5 + 0.5);
    float sunDist = length(uv - sunUV);
    float legacyWeight = saturate(1.0 - lobeStrength);
    float sunGlow = exp(-sunDist * 6.0) * 0.3 * sunBright * legacyWeight;
    // Inverted range is undefined in HLSL, so express the tight disc as
    // 1 - smoothstep(lo, hi, x) with lo < hi.
    float sunDisc = (1.0 - smoothstep(0.015, 0.02, sunDist)) * sunBright * legacyWeight;
    skyColor += float3(1.0, 0.95, 0.8) * sunGlow;
    skyColor += float3(1.0, 0.98, 0.9) * sunDisc * 2.0;

    // ---- Moon ----
    // Same elevation convention as the sun (z is the vertical axis).
    float2 moonUV = float2(moonDir.x * 0.5 + 0.5, moonDir.z * 0.5 + 0.5);
    float moonDist = length(uv - moonUV);
    float moonDisc = 1.0 - smoothstep(0.02, 0.025, moonDist);
    float moonBright = moonDisc * 0.8 * saturate(1.0 - abs(moonData.w - 0.5) * 2.0);
    skyColor += float3(0.8, 0.85, 1.0) * moonBright;

    // Stars (only at night) - hash-derived cell sparks, no sin chain.
    // Night comes from the sun's elevation (z is up: sunDir.z < 0 after
    // sunset), not from sunBright: spriteBrightness is a 0..1 timecycle value,
    // so saturate(1 - spriteBrightness/10) stayed ~1 at noon (stars by day)
    // while the moon disc is what actually carries the night sky.
    float night = saturate(-sunDir.z * 4.0);
    float2 starPos = uv * 200.0;
    float2 starCell = floor(starPos);
    float2 starOff = frac(starPos) - 0.5;
    float starSeed = hash21(starCell);
    float starShape = saturate(1.0 - dot(starOff, starOff) * 4.0);
    float stars = smoothstep(0.97, 1.0, starSeed) * starShape * night * 0.5;
    skyColor += float3(1.0, 1.0, 0.9) * stars;

    // ---- Volumetric cloud clumps ----
    // Vanilla smog restore: smogBoost (c8.w) is the smog weather 2/3 weight
    // times the vanilla altitude gate. The smog timecycle rows carry
    // cloudAlpha 0, so smog does NOT add cloud coverage (the old path boosted
    // coverage and painted a yellow-brown tint keyed on weather 4 CLOUDY_LA).
    float adjustedCoverage = saturate(cov);

    float3 cloudPos = float3(uv, time * cloudSpeed);
    float clumps = cloudField(cloudPos, time, adjustedCoverage);

    // Traditional layered clouds on top
    float3 cloudPos2 = float3(uv * 6.0, time * 0.3);
    float layeredClouds = fbm(cloudPos2);
    float density = lerp(0.55, 0.25, adjustedCoverage);
    layeredClouds = smoothstep(density - 0.1, density + 0.2, layeredClouds);

    // Combine clumps + layered
    float totalClouds = saturate(clumps + layeredClouds * 0.5);
    totalClouds *= cloudA; // cloudA is already saturated

    // Cloud lighting (no normal map — use procedural normal from noise)
    float2 normUV = uv * 4.0 + time * 0.01;
    // Guarded normalize: a zero-length normalize is undefined in SM3.0 and
    // NaN writes black. z = 1 already keeps |n| >= 1; the max() makes the
    // guard explicit and cheap.
    float3 rawNorm = float3(
        noise3d(float3(normUV, 0.0)) - 0.5,
        noise3d(float3(normUV, 1.0)) - 0.5,
        1.0
    );
    float3 cloudNorm = rawNorm * rsqrt(max(dot(rawNorm, rawNorm), 1e-7));
    float sunFacing = saturate(sunDir.z);
    float cloudLight = saturate(dot(cloudNorm, sunDir));
    cloudLight = cloudLight * 0.5 + 0.5; // wrap

    // Cloud color (lit by sun, shaded by phase)
    float3 cloudColor = lerp(float3(0.95, 0.97, 1.0), float3(1.0, 0.9, 0.7), sunFacing * 0.3);
    cloudColor *= cloudLight;

    // Apply clouds to sky
    skyColor = lerp(skyColor, cloudColor, totalClouds * 0.8);

    // Vanilla smog haze: lift the low sky toward the horizon colour (c4 =
    // timecycle skyBot, which in smog weather IS the lightened grey the
    // engine's CalcColoursForPoint blends toward the ground). No synthetic
    // tint - the look comes from the timecycle row, altitude-gated by
    // smogBoost (c8.w) exactly like the game's colour set.
    skyColor = lerp(skyColor, horizon, smogBoost * 0.45 * saturate(1.0 - height * 2.0));

    // Cloud shadow factor (for PBR pipeline)
    float cloudShadow = lerp(0.5, 1.0, 1.0 - totalClouds * 0.5);

    // No branch may go below the timecycle sky (see skyFloor): applied once,
    // after the last lerp, so a future branch cannot reintroduce the black.
    skyColor = max(skyColor, skyFloor);

    return float4(skyColor, cloudShadow);
}
