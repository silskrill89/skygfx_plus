#include "shader_variants.h"
#include "skygfx.h"	// dbglog + resource.h (IDR_* ids)
#include <stdio.h>

// shader_variants.cpp - the static variant table (see shader_variants.h).
//
// One row per embedded shader entry: every live RCDATA row of
// resources/resource.rc, with the source file / entry point that produced the
// CSO (tools/fast_build.py single-entry /E main rule or the multi_entry list).
//
// STABILITY CONTRACT
//   `ordinal` is the entry index of the variant key. It is a STABLE ID:
//   never renumber an existing row, never reuse a retired ordinal, append new
//   rows at the end. Renumbering changes every key's hash.
//
// FEATURES
//   A row carries the SFX_* bits that affect its entry and are ON at the row's
//   quality tier. Mapped from the quality.hlsli feature table consumers:
//     SSS     -> SSS_Blur, Water_Parallax (PS)
//     ENV     -> PBR_Common.hlsli consumers (VehiclePBR_Modern, Glass_Vehicle,
//                Rubber_Vehicle, CarPaint_Reflections), VehiclePaint_GTAIV
//     CUT     -> TreeAlpha
//     CLUSTER -> VehiclePBR_Modern[main]; RAMP -> same entry (paint tint)
//     WAVE    -> Water_VS, ps2BuildingWindVS / xboxBuildingWindVS (VegBend)
//   SFX_LIGHT_* are reserved: no embedded entry currently includes
//   RageLighting.hlsl.

namespace {

struct ShaderVariantRow {
	uint32_t idr;
	const char *source;
	const char *entry;
	uint32_t quality;
	uint32_t features;
	uint32_t ordinal;
};

// resource.rc order; ordinals 0..99. Append-only (see STABILITY CONTRACT).
const ShaderVariantRow s_rows[] = {
	// Grass + utility
	{ IDR_GRASSPS,                 "grassPS",                 "main",                SVQ_HIGH, SVF_NONE, 0 },
	{ IDR_SIMPLEPS,                "simplePS",                "main",                SVQ_HIGH, SVF_NONE, 1 },
	{ IDR_VEHICLEVS,               "vehicleVS",               "main",                SVQ_HIGH, SVF_NONE, 2 },
	// GTA IV (prebuilt binaries except GTAIVBuilding_vs)
	{ IDR_GTAIVVEHICLEVS,          "GTAIVVehicle_vs",         "prebuilt",            SVQ_HIGH, SVF_NONE, 3 },
	{ IDR_GTAIVVEHICLEPS,          "GTAIVVehicle_ps",         "prebuilt",            SVQ_HIGH, SVF_NONE, 4 },
	{ IDR_GTAIVBUILDINGVS,         "GTAIVBuilding_vs",        "main",                SVQ_HIGH, SVF_NONE, 5 },
	{ IDR_GTAIVBUILDINGPS,         "GTAIVBuilding_ps",        "prebuilt",            SVQ_HIGH, SVF_NONE, 6 },
	// SMAA + SSAO
	{ IDR_SSAOPS,                  "SSAO",                    "main",                SVQ_HIGH, SVF_NONE, 7 },
	{ IDR_SMAAPS,                  "SMAA",                    "prebuilt",            SVQ_HIGH, SVF_NONE, 8 },
	{ IDR_SMAAEDGEPS,              "SMAA_Edge",               "main",                SVQ_HIGH, SVF_NONE, 9 },
	{ IDR_SMAABLENDWEIGHTPS,       "SMAA_BlendWeight",        "main",                SVQ_HIGH, SVF_NONE, 10 },
	{ IDR_SMAABLENDNEIGHBORPS,     "SMAA_BlendNeighbor",      "main",                SVQ_HIGH, SVF_NONE, 11 },
	{ IDR_SMAAEDGENORMALPS,        "SMAA_EdgeNormal",         "main",                SVQ_HIGH, SVF_NONE, 12 },
	{ IDR_SMAAEDGEDEPTHPS,         "SMAA_EdgeDepth",          "main",                SVQ_HIGH, SVF_NONE, 13 },
	{ IDR_SMAATEMPPS,              "SMAA_Temporal",           "main",                SVQ_HIGH, SVF_NONE, 14 },
	{ IDR_SMAAEDGECOMBINEDPS,      "SMAA_EdgeCombined",       "main",                SVQ_HIGH, SVF_NONE, 15 },
	{ IDR_SMAAEDGEMOTIONDEPTHPS,   "SMAA_EdgeMotionDepth",    "main",                SVQ_HIGH, SVF_NONE, 16 },
	{ IDR_SSAO_VERTEXDEPTH,        "SSAO_VertexDepth",        "main",                SVQ_HIGH, SVF_NONE, 17 },
	{ IDR_SSAO_TEMPORAL_PS,        "SSAO_Temporal",           "main",                SVQ_HIGH, SVF_NONE, 18 },
	{ IDR_SSAO_BILATERALBLUR_PS,   "SSAO_BilateralBlur",      "main",                SVQ_HIGH, SVF_NONE, 19 },
	{ IDR_SSAO_UPSAMPLE_PS,        "SSAO_Upsample",           "main",                SVQ_HIGH, SVF_NONE, 20 },
	{ IDR_DEPTHPREPASSPS,          "DepthPrepass",            "main",                SVQ_HIGH, SVF_NONE, 21 },
	// PostFX
	{ IDR_MOTIONBLUR_BURNOUT,      "MotionBlur_Burnout",      "main",                SVQ_HIGH, SVF_NONE, 22 },
	{ IDR_COLORFILTER_CROSSMIX,    "ColorFilter_CrossMix",    "main",                SVQ_HIGH, SVF_NONE, 23 },
	{ IDR_SSS_BLUR,                "SSS_Blur",                "main",                SVQ_HIGH, SVF_SSS, 24 },
	{ IDR_NORMALBUFFERPS,          "NormalBuffer",            "main",                SVQ_HIGH, SVF_NONE, 25 },
	{ IDR_PIPECHAINPS,             "PipeChain",               "main",                SVQ_HIGH, SVF_NONE, 26 },
	{ IDR_PIPECHAIN_INPUTPS,       "PipeChain",               "main_input",          SVQ_HIGH, SVF_NONE, 27 },
	{ IDR_PIPECHAIN_MIDAPS,        "PipeChain",               "main_mid_a",          SVQ_HIGH, SVF_NONE, 28 },
	{ IDR_PIPECHAIN_MIDBPS,        "PipeChain",               "main_mid_b",          SVQ_HIGH, SVF_NONE, 29 },
	{ IDR_PIPECHAIN_OUTPUTPS,      "PipeChain",               "main_output",         SVQ_HIGH, SVF_NONE, 30 },
	{ IDR_PIPECHAIN_CLASSIFYPS,    "PipeChain",               "main_classify",       SVQ_HIGH, SVF_NONE, 31 },
	// Grading
	{ IDR_GRADINGPS,               "gradingPS",               "main",                SVQ_HIGH, SVF_NONE, 32 },
	{ IDR_CONTRASTPS,              "contrastPS",              "main",                SVQ_HIGH, SVF_NONE, 33 },
	{ IDR_BLURPS,                  "blurPS",                  "main",                SVQ_HIGH, SVF_NONE, 34 },
	{ IDR_RADIOSITYPS,             "radiosityPS",             "main",                SVQ_HIGH, SVF_NONE, 35 },
	{ IDR_VCTRAILSPS,              "vcTrailsPS",              "main",                SVQ_HIGH, SVF_NONE, 36 },
	{ IDR_MODERNCOLORFILTERPS,     "ModernColorFilterPS",     "main",                SVQ_HIGH, SVF_NONE, 37 },
	{ IDR_TONEMAPPASS,             "TonemapPass",             "main",                SVQ_HIGH, SVF_NONE, 38 },
	// PBR / Modern
	{ IDR_VEHICLEPAINT_GTAIV,      "VehiclePaint_GTAIV",      "main",                SVQ_HIGH, SVF_ENV_REFLECTION, 39 },
	{ IDR_WATER_PARALLAX,          "Water_Parallax",          "main_xbox",           SVQ_HIGH, SVF_SSS, 40 },
	{ IDR_WATER_IV,                "Water_Parallax",          "main_iv",             SVQ_HIGH, SVF_SSS, 41 },
	{ IDR_WATER_V,                 "Water_Parallax",          "main_v",              SVQ_HIGH, SVF_SSS, 42 },
	{ IDR_WATER_GTA5,              "Water_Parallax",          "main_gta5",           SVQ_HIGH, SVF_SSS, 43 },
	{ IDR_WATER_VS,                "Water_VS",                "main",                SVQ_HIGH, SVF_MULTI_WAVE, 44 },
	{ IDR_VEHICLEPBR_MODERN,       "VehiclePBR_Modern",       "main",                SVQ_HIGH, SVF_ENV_REFLECTION | SVF_CLUSTER_LIGHTS | SVF_PAINT_RAMP, 45 },
	{ IDR_GLASS_VEHICLE,           "Glass_Vehicle",           "main",                SVQ_HIGH, SVF_ENV_REFLECTION, 46 },
	{ IDR_RUBBER_VEHICLE,          "Rubber_Vehicle",          "main",                SVQ_HIGH, SVF_ENV_REFLECTION, 47 },
	{ IDR_RUBBER_VEHICLE_MODERN,   "VehiclePBR_Modern",       "main_rubber",         SVQ_HIGH, SVF_ENV_REFLECTION, 48 },
	{ IDR_CARPAINT_REFL,           "CarPaint_Reflections",    "main",                SVQ_HIGH, SVF_ENV_REFLECTION, 49 },
	{ IDR_CLAMP,                  "Clamp",                   "main",                SVQ_HIGH, SVF_NONE, 50 },
	{ IDR_DYNAMICSKY,             "DynamicSky",              "main",                SVQ_HIGH, SVF_NONE, 51 },
	// Vehicle legacy
	{ IDR_VEHICLEPBRVS,           "vehiclePipeVS",           "main_vehiclePBR",     SVQ_HIGH, SVF_NONE, 52 },
	{ IDR_PS2ENVSPECFXPS,         "VehiclePBR_Modern",       "main_ps2EnvSpecFx",   SVQ_HIGH, SVF_ENV_REFLECTION, 53 },
	{ IDR_PS2CARFXVS,             "vehiclePipeVS",           "main_ps2CarFx",       SVQ_HIGH, SVF_NONE, 54 },
	{ IDR_SPECCARFXVS,            "vehiclePipeVS",           "main_specCarFx",      SVQ_HIGH, SVF_NONE, 55 },
	{ IDR_SPECCARFXPS,            "VehiclePBR_Modern",       "main_specCarFx",      SVQ_HIGH, SVF_ENV_REFLECTION, 56 },
	{ IDR_XBOXCARVS,              "vehiclePipeVS",           "main_xboxCar",        SVQ_HIGH, SVF_NONE, 57 },
	{ IDR_LEEDSCARFXVS,           "vehiclePipeVS",           "main_leedsCarFx",     SVQ_HIGH, SVF_NONE, 58 },
	{ IDR_MOBILEVEHICLEVS,        "vehiclePipeVS",           "main_mobileVehicle",  SVQ_HIGH, SVF_NONE, 59 },
	{ IDR_MOBILEVEHICLEPS,        "VehiclePBR_Modern",       "main_mobileVehicle",  SVQ_HIGH, SVF_ENV_REFLECTION, 60 },
	{ IDR_ENVCARVS,               "envCarVS",                "main",                SVQ_HIGH, SVF_NONE, 61 },
	{ IDR_ENVCARPS,               "envCarPS",                "main",                SVQ_HIGH, SVF_NONE, 62 },
	{ IDR_NEOVEHICLEONEVS,        "vehiclePipeVS",           "main_neoPass1",       SVQ_HIGH, SVF_NONE, 63 },
	{ IDR_NEOVEHICLETWOVS,        "vehiclePipeVS",           "main_neoPass2",       SVQ_HIGH, SVF_NONE, 64 },
	// Building legacy
	{ IDR_PS2BUILDINGVS,          "ps2BuildingVS",           "main",                SVQ_HIGH, SVF_NONE, 65 },
	{ IDR_PS2BUILDINGFXVS,        "ps2BuildingFxVS",         "main",                SVQ_HIGH, SVF_NONE, 66 },
	{ IDR_PS2BUILDINGWINDVS,      "ps2BuildingWindVS",       "main",                SVQ_HIGH, SVF_MULTI_WAVE, 67 },
	{ IDR_XBOXBUILDINGVS,         "xboxBuildingVS",          "main",                SVQ_HIGH, SVF_NONE, 68 },
	{ IDR_XBOXBUILDINGPS,         "xboxBuildingPS",          "main",                SVQ_HIGH, SVF_NONE, 69 },
	{ IDR_XBOXBUILDINGSTOCHASTICPS, "xboxBuildingStochasticPS", "main",              SVQ_HIGH, SVF_NONE, 70 },
	{ IDR_XBOXBUILDINGWINDVS,     "xboxBuildingWindVS",      "main",                SVQ_HIGH, SVF_MULTI_WAVE, 71 },
	{ IDR_SPHEREBUILDINGVS,       "sphereBuildingVS",        "main",                SVQ_HIGH, SVF_NONE, 72 },
	{ IDR_SIMPLEDETAILPS,         "simpleDetailPS",          "main",                SVQ_HIGH, SVF_NONE, 73 },
	{ IDR_SIMPLEDETAILSTOCHASTICPS, "simpleDetailStochasticPS", "main",              SVQ_HIGH, SVF_NONE, 74 },
	{ IDR_SIMPLEFOGPS,            "simpleFogPS",             "main",                SVQ_HIGH, SVF_NONE, 75 },
	{ IDR_BUILDINGPBRVS,          "buildingPBRVS",           "main",                SVQ_HIGH, SVF_NONE, 76 },
	{ IDR_BUILDINGPBRPS,          "BuildingPBRPS",           "main_building",       SVQ_HIGH, SVF_ENV_REFLECTION, 77 },
	{ IDR_TERRAINSPLATPS,         "buildingPipePS",          "main_terrainSplat",   SVQ_HIGH, SVF_NONE, 78 },
	// Atmospheric
	{ IDR_HEIGHTFOG,              "HeightFog",               "main",                SVQ_HIGH, SVF_NONE, 79 },
	{ IDR_GODRAYS,                "GodRays",                 "main",                SVQ_HIGH, SVF_NONE, 80 },
	// Clouds
	{ IDR_CLOUDPS,                "CloudsPS",                "main",                SVQ_HIGH, SVF_NONE, 81 },
	// TreeAlpha
	{ IDR_TREEALPHAPS,            "TreeAlpha",               "main",                SVQ_HIGH, SVF_SOFT_CUTOUT, 82 },
	// Anti-aliasing
	{ IDR_FXAA3,                  "FXAA3",                   "main",                SVQ_HIGH, SVF_NONE, 83 },
	// Velocity
	{ IDR_VELOCITYRECONSTRUCT,    "VelocityReconstruct",     "main",                SVQ_HIGH, SVF_NONE, 84 },
	// Mirrors
	{ IDR_MIRROR_COMPOSITE,       "Mirror_Composite",        "main",                SVQ_HIGH, SVF_NONE, 85 },
	// Unified tonemap
	{ IDR_LUMINANCEREDUCE,        "LuminanceReduce",         "main",                SVQ_HIGH, SVF_NONE, 86 },
	{ IDR_LUMINANCEADAPT,         "LuminanceAdapt",          "main",                SVQ_HIGH, SVF_NONE, 87 },
	// PostFX gate family
	{ IDR_GRAIN,                  "Grain",                   "main",                SVQ_HIGH, SVF_NONE, 88 },
	{ IDR_CA,                     "ChromaticAberration",     "main",                SVQ_HIGH, SVF_NONE, 89 },
	{ IDR_DOF_COC,                "DOFChain",                "main_coc",            SVQ_HIGH, SVF_NONE, 90 },
	{ IDR_DOF_BOKEH,              "DOFChain",                "main_bokeh",          SVQ_HIGH, SVF_NONE, 91 },
	{ IDR_DOF_TENT,               "DOFChain",                "main_tent",           SVQ_HIGH, SVF_NONE, 92 },
	{ IDR_DOF_COMBINE,            "DOFChain",                "main_combine",        SVQ_HIGH, SVF_NONE, 93 },
	{ IDR_TONEMAPLUT,             "TonemapLUT",              "main",                SVQ_HIGH, SVF_NONE, 94 },
	{ IDR_BLOOM_EXTRACT,          "BloomPyramid",            "main_extract",        SVQ_HIGH, SVF_NONE, 95 },
	{ IDR_BLOOM_DOWNSAMPLE,       "BloomPyramid",            "main_downsample",     SVQ_HIGH, SVF_NONE, 96 },
	{ IDR_BLOOM_UPSAMPLE,         "BloomPyramid",            "main_upsample",       SVQ_HIGH, SVF_NONE, 97 },
	{ IDR_BLOOM_COMPOSITE,        "BloomPyramid",            "main_composite",      SVQ_HIGH, SVF_NONE, 98 },
	{ IDR_SUNSHAFTS,              "SunShafts",               "main",                SVQ_HIGH, SVF_NONE, 99 },
};

const int s_rowCount = (int)(sizeof(s_rows) / sizeof(s_rows[0]));

struct ShaderVariantFeatureName {
	uint32_t bit;
	const char *name;
};

const ShaderVariantFeatureName s_featureNames[] = {
	{ SVF_SSS, "SSS" },
	{ SVF_ENV_REFLECTION, "ENV" },
	{ SVF_SOFT_CUTOUT, "CUT" },
	{ SVF_CLUSTER_LIGHTS, "CLUSTER" },
	{ SVF_MULTI_WAVE, "WAVE" },
	{ SVF_PAINT_RAMP, "RAMP" },
	{ SVF_CLEARCOAT, "CLEAR" },
	{ SVF_LIGHT_SPECULAR, "LSPEC" },
	{ SVF_LIGHT_SPOT, "LSPOT" },
	{ SVF_LIGHT_CULL_PLANE, "LCULL" },
	{ SVF_LIGHT_CLOUD_SHADOW, "LCLOUD" },
	{ SVF_LIGHT_BACKLIGHTING, "LBACK" },
};

const char *
qualityName(uint32_t quality)
{
	switch(quality){
	case SVQ_LOW:    return "LOW";
	case SVQ_MEDIUM: return "MEDIUM";
	case SVQ_HIGH:   return "HIGH";
	case SVQ_ULTRA:  return "ULTRA";
	}
	return "?";
}

ShaderVariantKey
rowKey(const ShaderVariantRow &row)
{
	ShaderVariantKey key = { row.quality, row.features, row.ordinal };
	return key;
}

// FNV-1a 64 feed of one uint32 as 4 little-endian bytes.
void
hashFeed(uint64_t &h, uint32_t v)
{
	for(int i = 0; i < 4; i++){
		h ^= (uint8_t)(v >> (i * 8));
		h *= 1099511628211ull;
	}
}

const ShaderVariantRow *
findRowByIdr(uint32_t idr)
{
	for(int i = 0; i < s_rowCount; i++)
		if(s_rows[i].idr == idr)
			return &s_rows[i];
	return NULL;
}

} // namespace

uint64_t
ShaderVariant_Hash(const ShaderVariantKey &key)
{
	uint64_t h = 14695981039346656037ull;	// FNV-1a 64 offset basis
	hashFeed(h, key.quality);
	hashFeed(h, key.features);
	hashFeed(h, key.entry);
	return h;
}

uint32_t
ShaderVariant_Find(const ShaderVariantKey &key)
{
	const uint64_t want = ShaderVariant_Hash(key);
	for(int i = 0; i < s_rowCount; i++){
		const ShaderVariantRow &row = s_rows[i];
		// Exact field match first (the authority), hash as the fast reject.
		if(row.quality != key.quality || row.features != key.features ||
		   row.ordinal != key.entry)
			continue;
		if(ShaderVariant_Hash(rowKey(row)) == want)
			return row.idr;
	}
	return 0;
}

int
ShaderVariant_Describe(uint32_t idr, char *buf, size_t cap)
{
	if(buf == NULL || cap == 0)
		return 0;
	buf[0] = '\0';
	const ShaderVariantRow *row = findRowByIdr(idr);
	if(row == NULL)
		return 0;

	int n = snprintf(buf, cap, "%s[%s] q=%s sfx=",
	                 row->source, row->entry, qualityName(row->quality));
	if(n < 0)
		return 0;
	if((size_t)n >= cap)
		return (int)(cap - 1);

	if(row->features == SVF_NONE){
		n += snprintf(buf + n, cap - n, "-");
	} else {
		bool first = true;
		const int featureCount = (int)(sizeof(s_featureNames) / sizeof(s_featureNames[0]));
		for(int i = 0; i < featureCount; i++){
			if(!(row->features & s_featureNames[i].bit))
				continue;
			n += snprintf(buf + n, cap - n, first ? "%s" : "|%s",
			              s_featureNames[i].name);
			first = false;
			if((size_t)n >= cap)
				break;
		}
	}
	if((size_t)n < cap)
		n += snprintf(buf + n, cap - n, " id=%u", idr);

	return (size_t)n < cap ? n : (int)(cap - 1);
}

int
ShaderVariant_EntryCount(void)
{
	return s_rowCount;
}

int
ShaderVariant_KeyCount(void)
{
	int keys = 0;
	for(int i = 0; i < s_rowCount; i++){
		const uint64_t h = ShaderVariant_Hash(rowKey(s_rows[i]));
		bool seen = false;
		for(int j = 0; j < i; j++){
			if(ShaderVariant_Hash(rowKey(s_rows[j])) == h){
				seen = true;
				break;
			}
		}
		if(!seen)
			keys++;
	}
	return keys;
}

void
ShaderVariant_Init(void)
{
	// Idempotent one-shot receipt. Called from the main-thread init path
	// after the log file is up; a plain static flag is enough there (the
	// build uses /Zc:threadSafeInit- but this flag needs no guard).
	static bool done = false;
	if(done)
		return;
	done = true;

	const int entries = ShaderVariant_EntryCount();
	const int keys = ShaderVariant_KeyCount();
	dbglog("[ShaderVar] entries=%d keys=%d", entries, keys);

	// Collision report: a duplicate key would make ShaderVariant_Find
	// ambiguous. Must never fire (ordinals are unique by contract).
	if(keys != entries){
		for(int i = 0; i < s_rowCount; i++){
			const uint64_t hi = ShaderVariant_Hash(rowKey(s_rows[i]));
			for(int j = 0; j < i; j++){
				if(ShaderVariant_Hash(rowKey(s_rows[j])) == hi)
					dbglog("[ShaderVar] COLLISION entry=%u ordinal=%u with ordinal=%u",
					       s_rows[i].idr, s_rows[i].ordinal, s_rows[j].ordinal);
			}
		}
	}
}
