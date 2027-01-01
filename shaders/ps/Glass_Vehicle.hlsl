/*===================================================================================
SkyGFX Plus - Vehicle Glass Shader (ps_3_0)

Two material modes:
  1. LIGHT MODE (headlights/taillights):
     The lens texture is the interior — show it at full brightness.
     A glossy plastic/glass cover is drawn ON TOP via env reflection + sun specular.
     High alpha so the light clearly sits on the car surface, not sinking in.

  2. GLASS MODE (windows, windshields):
     Dark tinted glass with env reflections as the glossy surface.
     Semi-transparent so interior is visible through the glass.
     Fresnel makes edges more reflective (real glass behavior).

Layers for both:
  1. Base layer: interior texture × tint × boost (the thing behind the glass)
  2. Gloss layer: env reflection weighted by Fresnel (the glass surface itself)
  3. Sun specular: additive highlight from directional light
  4. Tint overlay: colored glass tint (subtle for lights, stronger for windows)
===================================================================================*/

#include "../include/PBR_Common.hlsl"

sampler2D diffuseTex : register(s0);
sampler2D envMapTex  : register(s1);
sampler2D iblTex     : register(s3); // IBL sky capture (g_iblTex); may be unbound
samplerCUBE envCubeTex : register(s6); // BP dynamic cube snapshot

float4 fxParams    : register(c1);  // .xy = tanHalfFovX/Y (env perspective projection); .z,.w unused here
float4 glassParams : register(c22); // { tintR, tintG, tintB, opacity }
float4 lightParams : register(c23); // { isLight, lightBoost, lensSpecStrength, 0 }
                                     // light draws: .z is the cover-spec strength
                                     // (was tintStrength, hard-0 on light draws);
                                     // glass draws keep their own c23.z upload.
float4 directCol   : register(c5);  // sun/main light colour (PS c5, cb-level upload
                                     // vehiclePipe.cpp:2847-2862; same value
                                     // VehiclePBR_Modern main() scales its spec by)
float3 directDir   : register(c12); // world-space sun dir (PS c12, uploaded by the Env cb)
float3 viewRight    : register(c25); // view matrix row 0 (world→view rotation)
float3 viewUp       : register(c26); // view matrix row 1
float3 viewFwd      : register(c27); // view matrix row 2
float4 skyParams    : register(c28); // xyz=skyTop color (0-1), w=skyReflect strength
float4 layerCfg      : register(c46); // z = env cube snapshot bound on s6

// Rec.709 luma (same helper as VehiclePBR_Modern.hlsl:118).
float Luma(float3 c){ return dot(c, float3(0.299, 0.587, 0.114)); }

struct PS_INPUT{
    float2 texcoord0 : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float3 WorldPos    : TEXCOORD2;
    float3 ViewDir     : TEXCOORD3;
    float3 SunDir      : TEXCOORD4;
    float4 color       : COLOR0;
};

// ---- The one reflection helper ------------------------------------------------
// BP cube path: sample dynamic cube snapshot by world reflection vector.
// Fallback: legacy 2D perspective env map (s1) -> IBL (s3) -> sky tint.
float3 SampleVehicleReflection(float3 R_world, float3 N)
{
    if(layerCfg.z > 0.5){
        float3 cube = texCUBE(envCubeTex, R_world).rgb;
        cube = (dot(cube, cube) == dot(cube, cube)) ? cube : float3(0,0,0);
        cube = max(cube, 0.0);
        if(dot(cube, cube) > 1e-6)
            return cube;
        // If cube is unexpectedly empty, fall through to legacy path.
    }

    float3 R_view = float3(dot(R_world, viewRight), dot(R_world, viewUp), dot(R_world, viewFwd));
    float rz = max(abs(R_view.z), 0.08);
    float tanX = max(fxParams.x, 1e-7);
    float tanY = max(fxParams.y, 1e-7);
    float2 reflUV = saturate(float2(
        0.5 + 0.5 * clamp(R_view.x / (rz * tanX), -1.0, 1.0),
        0.5 - 0.5 * clamp(R_view.y / (rz * tanY), -1.0, 1.0)));

    float3 env = tex2D(envMapTex, reflUV).rgb;
    env = (dot(env, env) > 1e-6) ? env : float3(0.0, 0.0, 0.0);
    // s3 can be unbound (g_iblTex NULL / indoor / during the sphere-map capture)
    float2 skyUV = float2(0.5, saturate(R_world.z * 0.5 + 0.5));
    float3 ibl = tex2D(iblTex, skyUV).rgb;
    ibl = (dot(ibl, ibl) > 1e-6) ? ibl : float3(0.0, 0.0, 0.0);

    // Validity fallback: only an EMPTY env sample falls through to the IBL.
    float3 refl = env;
    if(dot(refl, refl) <= 1e-6)
        refl = ibl;
    // Subtle IBL depth tint (same 3.2% as lerp(x, x + 0.08*ibl, 0.4)).
    refl += ibl * 0.032;
    // Sky tint: driven by the sky params THEMSELVES (colour + strength), NOT by
    // the IBL binding.
    float skyAmt = saturate(N.z) * saturate(skyParams.w) * 0.15;
    refl += saturate(skyParams.rgb) * skyAmt;
    return refl;
}

float4 main(PS_INPUT IN) : COLOR
{
    // Guard every normalize (a NaN renders black in SM3.0) and compute each
    // length ONCE: the guard test and the divide share the same value.
    float nLen = length(IN.WorldNormal);
    float3 N = nLen > 1e-6 ? IN.WorldNormal / nLen : float3(0, 1, 0);
    float vLen = length(IN.ViewDir);
    float3 V = vLen > 1e-6 ? IN.ViewDir / vLen : float3(0, 0, 1);
    // PS c12 (directDir) is world-space; the shared VS's IN.SunDir is not
    // reliable for rotated vehicles.
    float lLen = length(directDir);
    float3 L = lLen > 1e-6 ? -directDir / lLen : float3(0, 0, -1);
    float4 diff = tex2D(diffuseTex, IN.texcoord0);

    float NdotV = saturate(dot(N, V));

    // Fresnel (F0 = 0.04, glass/plastic dielectric). Schlick is monotonic in
    // incidence angle: 0.04 face-on -> 1.0 at grazing.
    float3 F0 = float3(0.04, 0.04, 0.04);
    float fresnel = SchlickFresnelScalar(NdotV, 0.04);

    // Environment reflection at unit scale: env -> IBL -> sky (see helper).
    float3 R_world = reflect(-V, N);
    float3 refl = SampleVehicleReflection(R_world, N);

    // Sun contribution
    float NdotL = saturate(dot(N, L));
    float3 sunContrib = ComputeSunContribution(N, V, L, F0, NdotL);

    // Energy conservation — reduce diffuse by specular reflectance
    // Glass F0=0.04, so ~4% of energy is reflected specularly
    float3 diffConservation = EnergyConservation(F0);

    // Glass params
    float3 tint = glassParams.xyz;
    float opacity = glassParams.w;
    float isLight = lightParams.x;
    float lightBoost = lightParams.y;
    float tintStrength = lightParams.z;

    // ================================================================
    // LIGHT PATH — headlight/taillight lens
    //
    // The lens texture IS the interior — show it at full brightness.
    // A glossy plastic/glass cover is layered ON TOP via env reflection.
    // High alpha ensures the light sits visibly on the car surface.
    // ================================================================
    if(isLight > 0.5){
        // LAYER 1: Interior (the glowing lens/reflector texture)
        // FULLY OPAQUE — the light mesh has nothing behind it,
        // so alpha MUST be 1.0 to prevent see-through/culling bug
        float3 interior = diff.rgb * lightBoost * tint;

        // ---- Cover parameters (register wiring, vehiclePipe.cpp light branch) ----
        // glassParams.w (c22.w): cover roughness — FREE on light draws (alpha
        //   is forced 1.0 below, opacity is never read in this branch). CPU
        //   uploads 0.18 intact / 0.45 broken(no-texture lens).
        // lightParams.z (c23.z): cover-spec strength. Was hard-0 on light
        //   draws (tintStrength had no consumer here); CPU now uploads
        //   vehGlassFresnel (sliders win; modern preset 1.0 = identity),
        //   x0.6 on a broken lens. The glass path uploads its own c23.z and
        //   returns below this branch — register semantics stay per-draw.
        float lensRough = saturate(glassParams.w);
        float lensSpecK = lightParams.z;
        // Broken-lens flag derived from the CPU roughness upload (0.18 -> 0,
        // 0.45 -> 1): cracked/broken cover reflects less, keeps its texture.
        float brokenK = saturate((lensRough - 0.30) * (1.0 / 0.15));

        // LAYER 2: Glossy cover glass ON TOP of the opaque lens.
        // Tinted by the lens colour — untinted white env/sun gloss washed the
        // lens (and the whole light) toward white; the cover must stay in hue.
        // Tamed: the LA1992 polish values (0.20+0.85*fresnel / 0.28+0.45*fresnel)
        // made lenses read neon/pink-washed; keep a modest clearcoat sheen.
        // Broken lens (brokenK=1): env halved — rougher cover, dimmer mirror —
        // but NEVER zeroed (still catches street/corona light, never flat white).
        float3 glossLayer = refl * tint * (0.08 + 0.55 * fresnel);
        glossLayer *= lerp(1.0, 0.5, brokenK);

        // LAYER 3: physical dielectric specular lobe on the cover — the
        // "highlights properly" term. D_GGX * F_SchlickLH * V_SmithCorrelated
        // from microfacet.hlsli: the SAME helpers/constants as
        // VehiclePBR_Modern main()'s clearcoat lobe (F0 = 0.04 glass). This
        // replaces the old broad fake sheen (sunContrib * tint * (0.15+0.30*f))
        // that read as flat wet plastic.
        //   sun radiance = PS c5 directCol (cb upload vehiclePipe.cpp:2847-2862),
        //   the SAME pinned sun colour VehiclePBR main() scales its spec by ->
        //   lens highlight tracks body spec / scene exposure (incl. the 0.5x
        //   gameplay pin) instead of a fixed additive constant.
        //   Guards: Hlen (NaN -> black in SM3.0), NdotL already saturated,
        //   D_GGX/V_SmithCorrelated have built-in epsilon floors.
        float3 H = V + L;
        float Hlen = length(H);
        H = Hlen > 1e-6 ? H / Hlen : float3(0, 1, 0);
        float NdotH = max(dot(N, H), 0.0);
        float LdotH = max(dot(L, H), 0.0);
        float3 lensF0 = float3(0.04, 0.04, 0.04);
        float3 specLobe = D_GGX(NdotH, lensRough) * F_SchlickLH(LdotH, lensF0)
                        * V_SmithCorrelated(NdotV, NdotL, lensRough);
        // Hue: dielectric specular is white; blend 35% toward the lens tint so
        // a red taillight keeps a hue hint without the old 100% tint white-wash
        // (or a fully untinted wash). The lerp FLOOR is what makes the broken
        // guard compose instead of double-dim: even the 0.18-dimmed broken
        // tint keeps >= ~0.71 of the lobe, so a broken lens STILL catches the
        // sun highlight while its interior stays dark.
        float3 specTint = lerp(float3(1, 1, 1), tint, 0.35);
        float3 lensSpec = specLobe * NdotL * directCol.rgb * specTint * lensSpecK;

        // Composite: opaque interior + gloss overlay + spec lobe on top
        float3 color = interior + glossLayer + lensSpec;

        // Alpha: ALWAYS 1.0 — lens must be fully opaque, nothing behind it
        return float4(color, 1.0);
    }

    // ================================================================
    // GLASS PATH — windows, windshields
    //
    // Glass is semi-transparent alpha-blended over the car body.
    // The diffuse texture for glass meshes IS the window tint (dark/transparent).
    // We preserve this texture and composite the env reflection over it.
    // The car body always shows through at (1-alpha).
    // ================================================================

    // LAYER 1: The actual glass texture (preserves window tint from game TXD)
    // IN.color.rgb is the SA vehicle vertex COLOR0 — on vehicle glass meshes it
    // is a magenta paint-marker/prelight placeholder (255,0,255), not a real
    // tint, so multiplying by it turned every window magenta/pink. Build the
    // base from the neutral glass tint (glassParams.xyz, c22 / vehLensGlassTint)
    // and the diffuse texture instead; fall back to white when tint is unset.
    float3 glassTint = glassParams.xyz;
    float tintLum = dot(glassTint, float3(0.299, 0.587, 0.114));
    float3 safeTint = (tintLum > 1e-4) ? glassTint : float3(1.0, 1.0, 1.0);
    float3 glassBase = diff.rgb * safeTint * diffConservation;

    // LAYER 2: Reflected environment, Fresnel-weighted with a clearcoat
    // baseline. Mirror test (F0 = 0.04):
    //   face-on  NdotV = 1.0 -> F = 0.04
    //   mid      NdotV = 0.5 -> F = 0.07
    //   grazing  NdotV = 0.0 -> F = 1.00
    // Tamed: keep a dark transparent pane with mostly-grazing reflection. The
    // LA1992-polish weights (0.30+0.66*fresnel) made every window a sky mirror
    // at face-on and amplified the magenta/sunrise env; restore a modest face-on
    // sheen that rises to a clear mirror mostly at grazing. Slight face-on bump
    // so the BP cube/env reads subtly on side glass without whitening it.
    //
    // NIGHT BALANCE + WRAP (@602@): the old math was
    //   color = lerp(glassBase, refl, reflW)      (refl at UNIT scale)
    // i.e. it REPLACED up to 74 % of the interior texture with a full-bright
    // reflection and had no time-of-day term at all. At night the interior
    // texture is vertex-dark while the env capture keeps its emissive light
    // sources (streetlamps/shop windows) -> the reflection overpowered the
    // interior, did not "wrap", and windows read way too bright (1992-film
    // reference: interior clearly visible, only mild reflection).
    // New math:
    //   color = glassBase + refl * reflW * nightDim
    //   nightDim = saturate(Luma(c28.skyTop) * 1.8)
    // The interior ALWAYS shows through (additive wrap, never replaced); the
    // reflection keeps the same Fresnel cap (face-on 0.12 -> grazing 0.74) and
    // is scaled by the timecycle sky luminance that already rides c28
    // (uploaded per glass mesh, vehiclePipe.cpp:3249-3256):
    //   day  skyTop ~(0.47,0.62,0.71) -> luma 0.59 -> nightDim 1.0 (unchanged)
    //   night skyTop ~(0.00,0.08,0.08) -> luma 0.06 -> nightDim ~0.11
    // (both values observed in live [VehGlassRefl]/[VehPaint] sky= receipts).
    // LIGHT mode returns above and is untouched (lenses stay full brightness).
    float reflW = saturate(0.12 + 0.62 * fresnel);
    float nightDim = saturate(Luma(skyParams.rgb) * 1.8);
    // ADDITIVE CEILING (@602@ follow-up, docs/reports/final-fixes-approval.md
    // §3a): the nightDim scale alone still let the additive reflection
    // blow out in the two windows where nightDim is PARTIAL — dusk 19-21 and
    // dawn 05-07 (nightDim 0.27-0.81) — and on bright-sky nights (skyTop luma
    // >= 0.556 -> nightDim 1.0). Cap the ADD (glassBase is never touched, so
    // the interior texture always shows through) by a ceiling that tracks the
    // same night factor:
    //   deep night (nightDim 0.09)  -> 0.12
    //   dusk       (nightDim 0.63)  -> 0.36   (was 0.47)
    //   day        (nightDim 1.00)  -> 1.05   (never binds: reflW <= 0.74)
    float3 reflAdd = refl * (reflW * nightDim);
    reflAdd = min(reflAdd, lerp(0.12, 1.05, saturate((nightDim - 0.5) * 2.0)));
    float3 color = glassBase + reflAdd;

    // LAYER 3: Sun highlight on the glass surface (tamed; was 0.08)
    color += sunContrib * 0.04;

    // LAYER 4: Colored tint overlay (very subtle)
    float3 tintColor = tint * 0.10;
    float tintAlpha = opacity * tintStrength * 0.05;
    color = lerp(color, color + tintColor, tintAlpha);

    // Alpha: View-angle-dependent transparency, driven by the same Fresnel as
    // the reflection. Tamed back toward a natural dark transparent window: the
    // raised 0.30..0.95 / opacity-floor 0.50 curve blocked the interior and let
    // the (now-magenta-tinted) reflection dominate. Keep grazing more reflective
    // but restore see-through face-on transparency.
    float alpha = clamp(max(opacity, 0.12) * lerp(0.48, 0.86, fresnel), 0.08, 0.90);

    return float4(saturate(color), saturate(alpha));
}
