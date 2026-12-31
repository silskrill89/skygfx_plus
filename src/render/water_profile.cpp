// water_profile.cpp - water style profile rows, override merge and the
// compile-time profile self-check (split from waterPipe.cpp).
#include "water_shared.h"


// ============================================================
// Resolved water-style profile (water-modes unification, step 3)
// ============================================================
// effective = waterProfileForStyle(waterStyle) with every overridden field
// replaced by its WaterOverrides value (mask bit n = WaterProfileField n).
// Resolved once per draw in WaterSetDrawState; the c19-c22 upload is its
// only consumer in this step. The field list mirrors WaterOverrides::
// SetOverride (waterPipe.h) one to one.
WaterProfile ApplyWaterOverrides(WaterProfile p, const WaterOverrides &ov)
{
    #define WATER_OVR(field, Field) \
        if(ov.IsOverridden(field)) p.Field = ov.values.Field;
    WATER_OVR(WATER_FIELD_LAYER1_SCALE,      layer1Scale)
    WATER_OVR(WATER_FIELD_LAYER2_SCALE,      layer2Scale)
    WATER_OVR(WATER_FIELD_FLOW1_U,           flow1U)
    WATER_OVR(WATER_FIELD_FLOW1_V,           flow1V)
    WATER_OVR(WATER_FIELD_FLOW2_U,           flow2U)
    WATER_OVR(WATER_FIELD_FLOW2_V,           flow2V)
    WATER_OVR(WATER_FIELD_LAYER1_AMP,        layer1Amp)
    WATER_OVR(WATER_FIELD_LAYER2_AMP,        layer2Amp)
    WATER_OVR(WATER_FIELD_LAYER_BLEND,       layerBlend)
    WATER_OVR(WATER_FIELD_FINE_SCALE,        fineScale)
    WATER_OVR(WATER_FIELD_FINE_WEIGHT,       fineWeight)
    WATER_OVR(WATER_FIELD_CROSS_WEIGHT,      crossWeight)
    WATER_OVR(WATER_FIELD_CELL_MASK_POWER,   cellMaskPower)
    WATER_OVR(WATER_FIELD_WAVE_MIX,          waveMix)
    WATER_OVR(WATER_FIELD_FRESNEL_BIAS,      fresnelBias)
    WATER_OVR(WATER_FIELD_FRESNEL_POWER,     fresnelPower)
    WATER_OVR(WATER_FIELD_FRESNEL_FLATTEN,   fresnelFlatten)
    WATER_OVR(WATER_FIELD_REFL_NORMAL_DAMP,  reflNormalDamp)
    WATER_OVR(WATER_FIELD_DIST_FADE_K,       distFadeK)
    WATER_OVR(WATER_FIELD_DIST_FADE_FLOOR,   distFadeFloor)
    WATER_OVR(WATER_FIELD_SPEC_POWER,        specPowerMul)
    WATER_OVR(WATER_FIELD_SPEC_INT,          specIntMul)
    WATER_OVR(WATER_FIELD_SPEC_DIST_FADE,    specDistFade)
    WATER_OVR(WATER_FIELD_FOAM_GAIN,         foamGain)
    WATER_OVR(WATER_FIELD_FOAM_DEPTH_SCALE,  foamDepthScale)
    WATER_OVR(WATER_FIELD_FOAM_THRESH,       foamThresh)
    WATER_OVR(WATER_FIELD_LEG_OP_EXPONENT,   legOpExponent)
    WATER_OVR(WATER_FIELD_LEG_OP_BIAS,       legOpBias)
    WATER_OVR(WATER_FIELD_REFRACT_EXPONENT,  refractExponent)
    WATER_OVR(WATER_FIELD_PIERCE_SCALE,      pierceScale)
    #undef WATER_OVR
    return p;
}

// ============================================================
// GTA5 water-style profile row (RAGE port)
// ============================================================
// The dedicated main_gta5 entry's constants, kept in the same WaterProfile
// data model as the styles in waterPipe.h. Source tags: R = GTAV Source
// water_common.fxh / water.fx, T = watertune defaults (water-refs.md:26-34),
// W = Water_Parallax.hlsl. The four structural mirrors select which shader
// path the entry runs; the 16 packable tunables reach the shader through
// c19-c22 (the rest are resolved here and documented at the shader site).
static constexpr WaterProfile WaterGTA5Profile()
{
    WaterProfile p = {};
    p.uvDomain = WATER_UV_WORLD_XY;                // R: GetOceanBump world-space tex
    p.foamModel = WATER_FOAM_DEPTH_MASK;           // R: foam x depth mask
    p.translucencyModel = WATER_TRANSLUCENCY_EXP;  // R:939 depthBlend exp
    p.fresnelModel = WATER_FRESNEL_SCHLICK;        // proper F0 (RAGE LUT not portable)
    p.layer1Scale = 0.04f;       // R/T OceanRippleScale (watertune RippleScale)
    p.layer2Scale = 0.148f;      // R: bumpHigh.zw at tex*3.7
    p.flow1U = 0.005f;           // ADAPTED: RAGE taps are static (animated bump sim)
    p.flow1V = 0.003f;           //   our detail map is static, so drift gently
    p.flow2U = -0.006f;
    p.flow2V = 0.004f;
    p.layer1Amp = 1.0f;          // R: no per-layer amp (bumpHigh sum)
    p.layer2Amp = 1.0f;
    p.layerBlend = 1.0f;         // R: bump = bumpHigh.xy + bumpHigh.zw
    p.fineScale = 3.7f;          // unused: the x3.7 tap IS layer 2 here
    p.fineWeight = 0.0f;         // R: no third bump tap
    p.crossWeight = 0.5f;        // R: OceanBumpIntensity (UNVERIFIED default)
    p.cellMaskPower = 32.0f;     // R: pow(cellMask, 32)
    p.waveMix = 0.25f;           // W: Gerstner blend weight
    p.fresnelBias = 0.02f;       // Schlick F0 (water)
    p.fresnelPower = 5.0f;       // Schlick x^5
    p.fresnelFlatten = 0.0f;     // no LUT hack: physical F0 instead
    p.reflNormalDamp = 5.0f / 6.0f; // R: reflectionNormal = lerp(N,(0,0,1),5/6)
    p.distFadeK = 0.0f;          // R: no distance normal fade
    p.distFadeFloor = 0.0f;
    p.specPowerMul = 1118.0f;    // R/T DEFAULT_SPECULARFALLOFF
    p.specIntMul = 1.0f;         // R: DEFAULT_SPECULARINTENSITY
    p.specDistFade = 0.0f;       // R: no distance term on the spec
    p.foamGain = 0.65f;          // R: FOAMWEIGHT
    p.foamDepthScale = 100.0f;   // W: depth mask saturate((512-w*100)/512)
    p.foamThresh = 0.44f;        // R: foam base len(flatN.xy)*0.27+0.44
    p.legOpExponent = 1.0f;
    p.legOpBias = 0.0f;
    p.refractExponent = 2.71828183f; // R:939 depthBlend e constant
    p.pierceScale = 1.1f;        // T: FogPierce
    return p;
}

// Style profile lookup including the GTA5 row: waterProfileForStyle()
// (waterPipe.h) covers styles 0-2, the dedicated RAGE row lives above.
// Selection rows: 0 = Xbox (default), 1 = IV, 2 = V, 3 = GTA5. Any other id
// falls through waterProfileForStyle() to the Xbox row.
WaterProfile WaterProfileForStyleExt(int style)
{
    const int mode = (style == WATER_STYLE_IV || style == WATER_STYLE_V ||
                      style == WATER_STYLE_GTA5) ? style : WATER_STYLE_XBOX;
    // One bounded receipt (once per process): the profile row actually selected.
    if(dbglog_first("water_profile"))
        dbglog("[WaterProfile] mode=%d", mode);
    return mode == WATER_STYLE_GTA5 ? WaterGTA5Profile() : waterProfileForStyle(mode);
}

// ============================================================
// Water style profile self-check (water-modes unification, step 1)
// ============================================================
// Compile-time pin: waterProfileForStyle() must return exactly the literals
// documented at its definition in waterPipe.h, which are today's constants
// from Water_Parallax.hlsl / the style presets in this file. Both sides are
// written independently here, so any drift in either the table or a literal
// fails the build instead of silently changing the water look.
// Verified by the compiler: these static_asserts are evaluated on every
// build of this TU (python tools/fast_build.py), no runtime needed.
#define WATER_PROFILE_CHECK(style, field, literal) \
    static_assert(waterProfileForStyle(style).field == (literal), \
                  "water profile drift: style " #style ", field " #field)

// ---- style 0: Xbox (Water_Parallax.hlsl main_xbox) ----
WATER_PROFILE_CHECK(0, uvDomain, WATER_UV_TEXCOORD);
WATER_PROFILE_CHECK(0, foamModel, WATER_FOAM_SHORE_BAND);
WATER_PROFILE_CHECK(0, translucencyModel, WATER_TRANSLUCENCY_BODY);
WATER_PROFILE_CHECK(0, fresnelModel, WATER_FRESNEL_SCHLICK);
WATER_PROFILE_CHECK(0, layer1Scale, 1.00f);
WATER_PROFILE_CHECK(0, layer2Scale, 2.37f);
WATER_PROFILE_CHECK(0, flow1U, 0.021f);
WATER_PROFILE_CHECK(0, flow1V, 0.013f);
WATER_PROFILE_CHECK(0, flow2U, -0.016f);
WATER_PROFILE_CHECK(0, flow2V, 0.027f);
WATER_PROFILE_CHECK(0, layer1Amp, 1.0f);
WATER_PROFILE_CHECK(0, layer2Amp, 1.0f);
WATER_PROFILE_CHECK(0, layerBlend, 0.7f);
WATER_PROFILE_CHECK(0, fineScale, 2.37f * 3.7f);
WATER_PROFILE_CHECK(0, fineWeight, 0.35f);
WATER_PROFILE_CHECK(0, crossWeight, 0.0f);
WATER_PROFILE_CHECK(0, cellMaskPower, 0.0f);
WATER_PROFILE_CHECK(0, waveMix, 0.35f);
WATER_PROFILE_CHECK(0, fresnelBias, 0.02f);
WATER_PROFILE_CHECK(0, fresnelPower, 0.0f);
WATER_PROFILE_CHECK(0, fresnelFlatten, 0.0f);
WATER_PROFILE_CHECK(0, reflNormalDamp, 0.0f);
WATER_PROFILE_CHECK(0, distFadeK, 0.0f);
WATER_PROFILE_CHECK(0, distFadeFloor, 0.0f);
WATER_PROFILE_CHECK(0, specPowerMul, 0.0f);
WATER_PROFILE_CHECK(0, specIntMul, 1.0f);
WATER_PROFILE_CHECK(0, specDistFade, 0.6f);
WATER_PROFILE_CHECK(0, foamGain, 0.25f);
WATER_PROFILE_CHECK(0, foamDepthScale, 0.0f);
WATER_PROFILE_CHECK(0, foamThresh, 0.55f);
WATER_PROFILE_CHECK(0, legOpExponent, 1.0f);
WATER_PROFILE_CHECK(0, legOpBias, 0.0f);
WATER_PROFILE_CHECK(0, refractExponent, 0.0f);
WATER_PROFILE_CHECK(0, pierceScale, 0.35f);

// ---- style 1: GTA IV (main_iv) ----
WATER_PROFILE_CHECK(1, uvDomain, WATER_UV_WORLD_XY);
WATER_PROFILE_CHECK(1, foamModel, WATER_FOAM_SHORE_BAND);
WATER_PROFILE_CHECK(1, translucencyModel, WATER_TRANSLUCENCY_BODY);
WATER_PROFILE_CHECK(1, fresnelModel, WATER_FRESNEL_IV_PLANAR);
WATER_PROFILE_CHECK(1, layer1Scale, 0.02f);
WATER_PROFILE_CHECK(1, layer2Scale, 0.10f);
WATER_PROFILE_CHECK(1, flow1U, 0.011f);
WATER_PROFILE_CHECK(1, flow1V, 0.007f);
WATER_PROFILE_CHECK(1, flow2U, -0.014f);
WATER_PROFILE_CHECK(1, flow2V, 0.019f);
WATER_PROFILE_CHECK(1, layer1Amp, 0.0512f);
WATER_PROFILE_CHECK(1, layer2Amp, 0.256f);
WATER_PROFILE_CHECK(1, layerBlend, 1.0f);
WATER_PROFILE_CHECK(1, fineScale, 3.7f);
WATER_PROFILE_CHECK(1, fineWeight, 0.35f);
WATER_PROFILE_CHECK(1, crossWeight, 0.0f);
WATER_PROFILE_CHECK(1, cellMaskPower, 0.0f);
WATER_PROFILE_CHECK(1, waveMix, 0.50f);
WATER_PROFILE_CHECK(1, fresnelBias, 0.2f);
WATER_PROFILE_CHECK(1, fresnelPower, 5.0f);
WATER_PROFILE_CHECK(1, fresnelFlatten, 0.0f);
WATER_PROFILE_CHECK(1, reflNormalDamp, 0.0f);
WATER_PROFILE_CHECK(1, distFadeK, 4e-4f);
WATER_PROFILE_CHECK(1, distFadeFloor, 0.25f);
WATER_PROFILE_CHECK(1, specPowerMul, 250.0f);
WATER_PROFILE_CHECK(1, specIntMul, 0.6f);
WATER_PROFILE_CHECK(1, specDistFade, 0.0f);
WATER_PROFILE_CHECK(1, foamGain, 0.25f);
WATER_PROFILE_CHECK(1, foamDepthScale, 0.0f);
WATER_PROFILE_CHECK(1, foamThresh, 0.55f);
WATER_PROFILE_CHECK(1, legOpExponent, 0.25f);
WATER_PROFILE_CHECK(1, legOpBias, 0.125f);
WATER_PROFILE_CHECK(1, refractExponent, 0.0f);
WATER_PROFILE_CHECK(1, pierceScale, 0.35f);

// ---- style 2: GTA V (main_v) ----
WATER_PROFILE_CHECK(2, uvDomain, WATER_UV_WORLD_XY);
WATER_PROFILE_CHECK(2, foamModel, WATER_FOAM_DEPTH_MASK);
WATER_PROFILE_CHECK(2, translucencyModel, WATER_TRANSLUCENCY_EXP);
WATER_PROFILE_CHECK(2, fresnelModel, WATER_FRESNEL_V_FLATTENED);
WATER_PROFILE_CHECK(2, layer1Scale, 1.0f);
WATER_PROFILE_CHECK(2, layer2Scale, 1.73f);
WATER_PROFILE_CHECK(2, flow1U, 0.013f);
WATER_PROFILE_CHECK(2, flow1V, -0.009f);
WATER_PROFILE_CHECK(2, flow2U, -0.017f);
WATER_PROFILE_CHECK(2, flow2V, 0.011f);
WATER_PROFILE_CHECK(2, layer1Amp, 1.0f);
WATER_PROFILE_CHECK(2, layer2Amp, 1.0f);
WATER_PROFILE_CHECK(2, layerBlend, 0.7f);
WATER_PROFILE_CHECK(2, fineScale, 3.7f);
WATER_PROFILE_CHECK(2, fineWeight, 0.35f);
WATER_PROFILE_CHECK(2, crossWeight, 0.30f);
WATER_PROFILE_CHECK(2, cellMaskPower, 32.0f);
WATER_PROFILE_CHECK(2, waveMix, 0.25f);
WATER_PROFILE_CHECK(2, fresnelBias, 0.02f);
WATER_PROFILE_CHECK(2, fresnelPower, 0.0f);
WATER_PROFILE_CHECK(2, fresnelFlatten, 0.3f);
WATER_PROFILE_CHECK(2, reflNormalDamp, 5.0f / 6.0f);
WATER_PROFILE_CHECK(2, distFadeK, 0.0f);
WATER_PROFILE_CHECK(2, distFadeFloor, 0.0f);
WATER_PROFILE_CHECK(2, specPowerMul, 1118.0f);
WATER_PROFILE_CHECK(2, specIntMul, 0.3f);
WATER_PROFILE_CHECK(2, specDistFade, 0.6f);
WATER_PROFILE_CHECK(2, foamGain, 0.65f);
WATER_PROFILE_CHECK(2, foamDepthScale, 100.0f);
WATER_PROFILE_CHECK(2, foamThresh, 0.45f);
WATER_PROFILE_CHECK(2, legOpExponent, 1.0f);
WATER_PROFILE_CHECK(2, legOpBias, 0.0f);
WATER_PROFILE_CHECK(2, refractExponent, 0.25f);
WATER_PROFILE_CHECK(2, pierceScale, 0.5f);

// ---- style 3: GTA5 (WaterGTA5Profile in this file, Water_Parallax.hlsl
//      main_gta5) - the row lives in the .cpp, not waterPipe.h, so it is
//      pinned against its own literals here.
#define WATER_GTA5_CHECK(field, literal) \
    static_assert(WaterGTA5Profile().field == (literal), \
                  "GTA5 water profile drift: field " #field)
WATER_GTA5_CHECK(uvDomain, WATER_UV_WORLD_XY);
WATER_GTA5_CHECK(foamModel, WATER_FOAM_DEPTH_MASK);
WATER_GTA5_CHECK(translucencyModel, WATER_TRANSLUCENCY_EXP);
WATER_GTA5_CHECK(fresnelModel, WATER_FRESNEL_SCHLICK);
WATER_GTA5_CHECK(layer1Scale, 0.04f);
WATER_GTA5_CHECK(layer2Scale, 0.148f);
WATER_GTA5_CHECK(flow1U, 0.005f);
WATER_GTA5_CHECK(flow1V, 0.003f);
WATER_GTA5_CHECK(flow2U, -0.006f);
WATER_GTA5_CHECK(flow2V, 0.004f);
WATER_GTA5_CHECK(layer1Amp, 1.0f);
WATER_GTA5_CHECK(layer2Amp, 1.0f);
WATER_GTA5_CHECK(layerBlend, 1.0f);
WATER_GTA5_CHECK(fineScale, 3.7f);
WATER_GTA5_CHECK(fineWeight, 0.0f);
WATER_GTA5_CHECK(crossWeight, 0.5f);
WATER_GTA5_CHECK(cellMaskPower, 32.0f);
WATER_GTA5_CHECK(waveMix, 0.25f);
WATER_GTA5_CHECK(fresnelBias, 0.02f);
WATER_GTA5_CHECK(fresnelPower, 5.0f);
WATER_GTA5_CHECK(fresnelFlatten, 0.0f);
WATER_GTA5_CHECK(reflNormalDamp, 5.0f / 6.0f);
WATER_GTA5_CHECK(distFadeK, 0.0f);
WATER_GTA5_CHECK(distFadeFloor, 0.0f);
WATER_GTA5_CHECK(specPowerMul, 1118.0f);
WATER_GTA5_CHECK(specIntMul, 1.0f);
WATER_GTA5_CHECK(specDistFade, 0.0f);
WATER_GTA5_CHECK(foamGain, 0.65f);
WATER_GTA5_CHECK(foamDepthScale, 100.0f);
WATER_GTA5_CHECK(foamThresh, 0.44f);
WATER_GTA5_CHECK(legOpExponent, 1.0f);
WATER_GTA5_CHECK(legOpBias, 0.0f);
WATER_GTA5_CHECK(refractExponent, 2.71828183f);
WATER_GTA5_CHECK(pierceScale, 1.1f);
#undef WATER_GTA5_CHECK

#undef WATER_PROFILE_CHECK
