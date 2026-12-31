#pragma once

#include <stdint.h>

void waterPipe_init(void);
void waterPipe_shutdown(void);
void waterPipe_setRenderState(void);
void waterPipe_restoreRenderState(void);

// Release the D3DPOOL_DEFAULT water RTs before a device Reset (called from
// postfx's ReleaseDefaultPoolResources / OnDeviceReset path).
void waterPipe_ReleaseDefaultPoolResources(void);

// Style-selected water pixel shader (waterStyle: 0=Xbox, 1=IV, 2=V) with
// fallback to any available entry — shared by the draw gate in main.cpp and
// the bind in waterPipe_setRenderState.
void *waterPipe_pixelShader(void);

extern bool g_waterParallaxActive;

// INI SkyGfx/waterFresnelSplit (default 1) — defined in waterPipe.cpp, read
// by main.cpp's water config block. 1 = fresnel split composite, 0 = legacy.
extern int g_waterFresnelSplit;

// ============================================================================
// Water style profile — water-modes unification, step 1 (pure data model)
//
// One record per waterStyle (0 = Xbox, 1 = GTA IV, 2 = GTA V) holding every
// constant that today differs between the three style bodies in
// shaders/ps/Water_Parallax.hlsl and the style presets in waterPipe.cpp.
// Consumers: waterPipe.cpp resolves the profile per draw (ApplyWaterOverrides
// -> c19-c22 upload), the debug menu Water tab toggles overrides, and main.cpp
// parses/saves the hidden waterOverrides=<hex> INI key.
//
// Conventions for the tunable fields:
//   * 0 = "no style constant in this slot": the INI/uniform value stays live
//     (e.g. fresnelPower for Xbox) or the feature is off in that mode
//     (e.g. cellMaskPower). Nonzero = the mode's literal constant.
//   * Always-live multiplicative weights that cannot be "off" (specIntMul,
//     layerBlend) use 1.0 as their identity instead.
//
// Source-line tags at each value: W = shaders/ps/Water_Parallax.hlsl,
// P = src/render/waterPipe.cpp (style preset block).
// ============================================================================

// How the detail-normal UV is derived from the water vertex.
enum WaterUvDomain {
    WATER_UV_TEXCOORD = 0,   // mesh texcoord * tileScale          (Xbox)
    WATER_UV_WORLD_XY = 1    // world XY * tileScale              (IV/V)
};

// How the shore/foam term is shaped.
enum WaterFoamModel {
    WATER_FOAM_SHORE_BAND = 0,  // threshold/softness band on the shore depth (Xbox/IV)
    WATER_FOAM_DEPTH_MASK = 1   // 512-based depth mask * slope term        (V)
};

// How the water body opacity along the view path is produced.
enum WaterTranslucencyModel {
    WATER_TRANSLUCENCY_BODY = 0, // WaterBodyOpacity (thickness / NdotV)     (Xbox/IV)
    WATER_TRANSLUCENCY_EXP = 1   // exp() depth colour blend                (V)
};

// The style's primary fresnel curve (all modes keep the Schlick floor).
enum WaterFresnelModel {
    WATER_FRESNEL_SCHLICK = 0,     // F0 + (1-F0) * pow(1-NdotV, power)  (Xbox)
    WATER_FRESNEL_IV_PLANAR = 1,   // 0.2 + 0.6 * NdotV^5               (IV)
    WATER_FRESNEL_V_FLATTENED = 2  // lerp(NdotV, 1, 0.3)               (V)
};

struct WaterProfile {
    // ---- structural mirrors: they select which code path the mode runs ----
    WaterUvDomain          uvDomain;
    WaterFoamModel         foamModel;
    WaterTranslucencyModel translucencyModel;
    WaterFresnelModel      fresnelModel;

    // ---- tunables ----
    float layer1Scale;      // layer-1 detail UV multiplier
    float layer2Scale;      // layer-2 detail UV multiplier
    float flow1U, flow1V;    // layer-1 scroll per second (U, V)
    float flow2U, flow2V;    // layer-2 scroll per second (U, V)
    float layer1Amp;        // layer-1 normal amplitude
    float layer2Amp;        // layer-2 normal amplitude
    float layerBlend;       // layer-2 weight in the normal sum
    float fineScale;        // tier-3 fine layer UV multiplier (relative to layer-1 UV)
    float fineWeight;       // tier-3 fine layer weight
    float crossWeight;      // tier-3 crossed low-frequency layer weight
    float cellMaskPower;    // anti-tiling cell mask exponent (0 = no mask)
    float waveMix;          // Gerstner wave-normal blend weight
    float fresnelBias;      // primary fresnel curve bias / F0
    float fresnelPower;     // primary fresnel pow exponent (0 = INI/curve-defined)
    float fresnelFlatten;   // lerp(NdotV, 1, flatten) weight (0 = no flatten)
    float reflNormalDamp;   // reflection normal lerp toward flat (0 = no damp)
    float distFadeK;        // distance normal-fade coefficient
    float distFadeFloor;    // distance normal-fade floor (unused when K == 0)
    float specPowerMul;     // spec power constant (0 = INI value passes through)
    float specIntMul;       // spec intensity multiplier on the INI value
    float specDistFade;     // spec distance attenuation coefficient
    float foamGain;         // foam term gain
    float foamDepthScale;   // foam depth-mask scale (0 = no depth mask)
    float foamThresh;       // foam height-smoothstep lower edge
    float legOpExponent;    // legacy composite opacity exponent (1 = no pow)
    float legOpBias;        // legacy composite opacity additive bias
    float refractExponent;  // V exp depth-blend thickness exponent (0 = no exp blend)
    float pierceScale;      // tier-3 sun pierce intensity
};

// Per-style profile. style: 0 = Xbox (default), 1 = GTA IV, 2 = GTA V.
// Every value is TODAY's literal with its source line; see the conventions
// above for the 0-marker. Kept constexpr so the self-check block in
// waterPipe.cpp can pin it against the same literals at compile time.
constexpr WaterProfile waterProfileForStyle(int style)
{
    WaterProfile p = {};
    switch(style){
    case 1:   // ---------------------------- GTA IV ----------------------------
        p.uvDomain = WATER_UV_WORLD_XY;               // W:1040 wuv = worldPos.xy * tileScale
        p.foamModel = WATER_FOAM_SHORE_BAND;          // W:1113-1121
        p.translucencyModel = WATER_TRANSLUCENCY_BODY;// W:375-384 WaterSplitLobes
        p.fresnelModel = WATER_FRESNEL_IV_PLANAR;     // W:1093
        p.layer1Scale = 0.02f;      // W:1041 uv1 = wuv * 0.02 + flow1
        p.layer2Scale = 0.10f;      // W:1042 uv2 = wuv * 0.10 + flow2
        p.flow1U =  0.011f;         // W:1041
        p.flow1V =  0.007f;         // W:1041
        p.flow2U = -0.014f;         // W:1042
        p.flow2V =  0.019f;         // W:1042
        p.layer1Amp = 0.0512f;      // W:1067 n1.xy * 0.0512
        p.layer2Amp = 0.256f;       // W:1067 n2.xy * 0.256
        p.layerBlend = 1.0f;        // W:1067 blend weight folded into the amps
        p.fineScale = 3.7f;         // W:1058 uv1 * 3.7
        p.fineWeight = 0.35f;       // W:1059
        p.crossWeight = 0.0f;       // no crossed layers
        p.cellMaskPower = 0.0f;     // no cell mask
        p.waveMix = 0.50f;          // W:1072
        p.fresnelBias = 0.2f;       // W:1093 0.2 + 0.6 * NdotV^5
        p.fresnelPower = 5.0f;      // W:1093 NdotV^5
        p.fresnelFlatten = 0.0f;    // no flatten
        p.reflNormalDamp = 0.0f;    // no damped reflection normal
        p.distFadeK = 4e-4f;        // W:1066 c11.y, P:1618
        p.distFadeFloor = 0.25f;    // W:1066 0.25 + 0.75 * saturate(...)
        p.specPowerMul = 250.0f;    // P:1615 pins the INI spec power
        p.specIntMul = 0.6f;        // P:1616
        p.specDistFade = 0.0f;      // W:1109 no distance term on the IV spec
        p.foamGain = 0.25f;         // W:1119
        p.foamDepthScale = 0.0f;    // shore band, no depth * scale term
        p.foamThresh = 0.55f;       // W:1119 smoothstep(0.55, 0.85, h)
        p.legOpExponent = 0.25f;    // W:1157 pow(lop, 0.25)
        p.legOpBias = 0.125f;       // W:1157 + 0.125
        p.refractExponent = 0.0f;   // no exp depth blend
        p.pierceScale = 0.35f;      // P:1613 (the IV preset leaves it)
        break;
    case 2:   // ---------------------------- GTA V -----------------------------
        p.uvDomain = WATER_UV_WORLD_XY;                // W:1218 wuv = worldPos.xy * tileScale * 0.02
        p.foamModel = WATER_FOAM_DEPTH_MASK;           // W:1302-1307
        p.translucencyModel = WATER_TRANSLUCENCY_EXP;  // W:1365-1368 exp depth colour blend
        p.fresnelModel = WATER_FRESNEL_V_FLATTENED;    // W:1280
        p.layer1Scale = 1.0f;       // W:1219 uv1 = wuv (0.02 already in wuv, :1218)
        p.layer2Scale = 1.73f;      // W:1220 uv2 = wuv * 1.73
        p.flow1U =  0.013f;         // W:1219
        p.flow1V = -0.009f;         // W:1219
        p.flow2U = -0.017f;         // W:1220
        p.flow2V =  0.011f;         // W:1220
        p.layer1Amp = 1.0f;         // W:1224-1226 no constant amplitude
        p.layer2Amp = 1.0f;         // W:1231-1233
        p.layerBlend = 0.7f;        // W:1251 (n1.xy + n2.xy * 0.7)
        p.fineScale = 3.7f;         // W:1238 uv1 * 3.7
        p.fineWeight = 0.35f;       // W:1239
        p.crossWeight = 0.30f;      // W:1242-1243 crossed low-freq layers
        p.cellMaskPower = 32.0f;    // W:1248 pow(saturate(t1.w), 32.0)
        p.waveMix = 0.25f;          // W:1256
        p.fresnelBias = 0.02f;      // W:1283 Schlick floor F0
        p.fresnelPower = 0.0f;      // flatten curve, no pow exponent
        p.fresnelFlatten = 0.3f;    // W:1280 lerp(NdotV, 1.0, 0.3)
        p.reflNormalDamp = 5.0f / 6.0f; // W:1273 lerp(N, flatN, 5.0 / 6.0)
        p.distFadeK = 0.0f;         // no distance normal fade
        p.distFadeFloor = 0.0f;     // unused when distFadeK == 0
        p.specPowerMul = 1118.0f;   // P:1620 pins the INI spec power
        p.specIntMul = 0.3f;        // P:1621
        p.specDistFade = 0.6f;      // W:1297 (1 - 0.6 * distFactor) on spec
        p.foamGain = 0.65f;         // W:1304
        p.foamDepthScale = 100.0f;  // W:1303 saturate((512 - thickness * 100) / 512)
        p.foamThresh = 0.45f;       // W:1305 smoothstep(0.45, 0.8, h)
        p.legOpExponent = 1.0f;     // W:1342 no pow on the legacy opacity
        p.legOpBias = 0.0f;         // W:1342
        p.refractExponent = 0.25f;  // W:1366 thickness * 0.25
        p.pierceScale = 0.5f;       // P:1623
        break;
    case 0:
    default:  // ---------------------------- Xbox -----------------------------
        p.uvDomain = WATER_UV_TEXCOORD;               // W:848 uv = IN.texCoord * tileScale
        p.foamModel = WATER_FOAM_SHORE_BAND;          // W:924-932
        p.translucencyModel = WATER_TRANSLUCENCY_BODY;// W:375-384 WaterSplitLobes
        p.fresnelModel = WATER_FRESNEL_SCHLICK;       // W:902
        p.layer1Scale = 1.00f;      // W:851 tuv1 = uv * 1.00 + flow1
        p.layer2Scale = 2.37f;      // W:852 tuv2 = uv * 2.37 + flow2
        p.flow1U =  0.021f;         // W:849
        p.flow1V =  0.013f;         // W:849
        p.flow2U = -0.016f;         // W:850
        p.flow2V =  0.027f;         // W:850
        p.layer1Amp = 1.0f;         // W:856-858 n1.xy *= amp1 (mip restore only)
        p.layer2Amp = 1.0f;         // W:875 weight lives in layerBlend
        p.layerBlend = 0.7f;        // W:875 (n1.xy + n2.xy * 0.7)
        p.fineScale = 2.37f * 3.7f; // W:868 uv * (2.37 * 3.7)
        p.fineWeight = 0.35f;       // W:869
        p.crossWeight = 0.0f;       // no crossed layers
        p.cellMaskPower = 0.0f;     // no cell mask
        p.waveMix = 0.35f;          // W:880
        p.fresnelBias = 0.02f;      // W:902 Schlick F0
        p.fresnelPower = 0.0f;      // W:902 INI c1.z exponent passes through
        p.fresnelFlatten = 0.0f;    // no flatten
        p.reflNormalDamp = 0.0f;    // no damped reflection normal
        p.distFadeK = 0.0f;         // no distance normal fade
        p.distFadeFloor = 0.0f;     // unused when distFadeK == 0
        p.specPowerMul = 0.0f;      // P:1609 INI spec power passes through
        p.specIntMul = 1.0f;        // P:1610 INI intensity passes through
        p.specDistFade = 0.6f;      // W:920 spec *= (1 - 0.6 * distFactor)
        p.foamGain = 0.25f;         // W:930
        p.foamDepthScale = 0.0f;    // shore band, no depth * scale term
        p.foamThresh = 0.55f;       // W:930 smoothstep(0.55, 0.85, h)
        p.legOpExponent = 1.0f;     // W:976 no pow on the legacy opacity
        p.legOpBias = 0.0f;         // W:976
        p.refractExponent = 0.0f;   // no exp depth blend
        p.pierceScale = 0.35f;      // P:1613 default
        break;
    }
    return p;
}

// Override slot IDs for the 30 tunables (mask bit n = field n). The four
// structural mirrors are deliberately NOT overridable: they select shader
// code paths, not values, so a value override would be incoherent.
enum WaterProfileField {
    WATER_FIELD_LAYER1_SCALE = 0,
    WATER_FIELD_LAYER2_SCALE,
    WATER_FIELD_FLOW1_U,
    WATER_FIELD_FLOW1_V,
    WATER_FIELD_FLOW2_U,
    WATER_FIELD_FLOW2_V,
    WATER_FIELD_LAYER1_AMP,
    WATER_FIELD_LAYER2_AMP,
    WATER_FIELD_LAYER_BLEND,
    WATER_FIELD_FINE_SCALE,
    WATER_FIELD_FINE_WEIGHT,
    WATER_FIELD_CROSS_WEIGHT,
    WATER_FIELD_CELL_MASK_POWER,
    WATER_FIELD_WAVE_MIX,
    WATER_FIELD_FRESNEL_BIAS,
    WATER_FIELD_FRESNEL_POWER,
    WATER_FIELD_FRESNEL_FLATTEN,
    WATER_FIELD_REFL_NORMAL_DAMP,
    WATER_FIELD_DIST_FADE_K,
    WATER_FIELD_DIST_FADE_FLOOR,
    WATER_FIELD_SPEC_POWER,
    WATER_FIELD_SPEC_INT,
    WATER_FIELD_SPEC_DIST_FADE,
    WATER_FIELD_FOAM_GAIN,
    WATER_FIELD_FOAM_DEPTH_SCALE,
    WATER_FIELD_FOAM_THRESH,
    WATER_FIELD_LEG_OP_EXPONENT,
    WATER_FIELD_LEG_OP_BIAS,
    WATER_FIELD_REFRACT_EXPONENT,
    WATER_FIELD_PIERCE_SCALE,
    WATER_FIELD_COUNT
};

// Optional per-field overrides on top of a style profile. Pure data: no INI
// key or debug-menu entry is wired to it yet. `values` holds the override
// values; a field not set in `mask` has no meaning.
struct WaterOverrides {
    uint32_t mask;
    WaterProfile values;

    bool IsOverridden(WaterProfileField f) const
    {
        return (mask & (1u << (uint32_t)f)) != 0;
    }
    void SetOverride(WaterProfileField f, float v)
    {
        mask |= 1u << (uint32_t)f;
        switch(f){
        case WATER_FIELD_LAYER1_SCALE:      values.layer1Scale = v; break;
        case WATER_FIELD_LAYER2_SCALE:      values.layer2Scale = v; break;
        case WATER_FIELD_FLOW1_U:           values.flow1U = v; break;
        case WATER_FIELD_FLOW1_V:           values.flow1V = v; break;
        case WATER_FIELD_FLOW2_U:           values.flow2U = v; break;
        case WATER_FIELD_FLOW2_V:           values.flow2V = v; break;
        case WATER_FIELD_LAYER1_AMP:        values.layer1Amp = v; break;
        case WATER_FIELD_LAYER2_AMP:        values.layer2Amp = v; break;
        case WATER_FIELD_LAYER_BLEND:       values.layerBlend = v; break;
        case WATER_FIELD_FINE_SCALE:        values.fineScale = v; break;
        case WATER_FIELD_FINE_WEIGHT:       values.fineWeight = v; break;
        case WATER_FIELD_CROSS_WEIGHT:      values.crossWeight = v; break;
        case WATER_FIELD_CELL_MASK_POWER:   values.cellMaskPower = v; break;
        case WATER_FIELD_WAVE_MIX:          values.waveMix = v; break;
        case WATER_FIELD_FRESNEL_BIAS:      values.fresnelBias = v; break;
        case WATER_FIELD_FRESNEL_POWER:     values.fresnelPower = v; break;
        case WATER_FIELD_FRESNEL_FLATTEN:   values.fresnelFlatten = v; break;
        case WATER_FIELD_REFL_NORMAL_DAMP:  values.reflNormalDamp = v; break;
        case WATER_FIELD_DIST_FADE_K:       values.distFadeK = v; break;
        case WATER_FIELD_DIST_FADE_FLOOR:   values.distFadeFloor = v; break;
        case WATER_FIELD_SPEC_POWER:        values.specPowerMul = v; break;
        case WATER_FIELD_SPEC_INT:          values.specIntMul = v; break;
        case WATER_FIELD_SPEC_DIST_FADE:    values.specDistFade = v; break;
        case WATER_FIELD_FOAM_GAIN:         values.foamGain = v; break;
        case WATER_FIELD_FOAM_DEPTH_SCALE:  values.foamDepthScale = v; break;
        case WATER_FIELD_FOAM_THRESH:       values.foamThresh = v; break;
        case WATER_FIELD_LEG_OP_EXPONENT:   values.legOpExponent = v; break;
        case WATER_FIELD_LEG_OP_BIAS:       values.legOpBias = v; break;
        case WATER_FIELD_REFRACT_EXPONENT:  values.refractExponent = v; break;
        case WATER_FIELD_PIERCE_SCALE:      values.pierceScale = v; break;
        default: break;
        }
    }
    void ClearOverride(WaterProfileField f)
    {
        mask &= ~(1u << (uint32_t)f);
    }
    void ResetAll()
    {
        mask = 0;
        values = WaterProfile();
    }
};

// One bit per tunable: the override mask must be able to hold them all.
static_assert(WATER_FIELD_COUNT <= 32, "WaterOverrides mask is a uint32_t");
