#pragma once
#include "skygfx.h"
#include "texalpha.h"

// bld_shared.h - cross-module contract of the building-pipe split.
// Shared statics stay DEFINED in buildingPipe.cpp; every other TU sees them
// through the extern declarations at the bottom of this header.

// legacyFaithful master switch (docs/reports/legacy-faithful-plan.md §2):
// true when the effective config enables the vanilla-SA parity mode. Reads
// the effective config only; legacyFaithful=0 makes every gate a no-op.
static inline bool bldLegacyFaithful(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

enum {
	// common
	REG_transform	= 0,
	REG_ambient	= 4,
	REG_directCol	= 5,	// 7 lights (main + 6 extra)
	REG_directDir	= 12,	//
	REG_matCol	= 19,
	REG_surfProps	= 20,
	// Wind
	REG_windPos = 21,
	REG_windIntensity = 22,

	REG_shaderParams= 29,
	// PBR building
	REG_worldMat = 24,	// 4x4 world matrix (c24-c27) for PBR vertex shader
	// DN and UVA
	REG_dayparam	= 30,
	REG_nightparam	= 31,
	REG_texmat	= 32,
	// Env
	REG_fxParams	= 36,
	REG_envXform	= 37,
	REG_envmat	= 38,

};
struct BldConstSlot {
	short reg;	// -1 = free
	short stage;	// 0 = vertex shader, 1 = pixel shader
	short count;	// floats stored (1..16)
	float v[16];
};

// Texture dedupe entry. RwTexture* ALONE is not the bound state: the
// texture's raster can be swapped under it (streaming, plugin slots,
// render-target reuse), and the raster's D3D9 texture can be recreated.
// RwD3D9SetTexture resolves tex->raster every call, so a skip keyed on the
// RwTexture only would leave the device on the OLD raster -> the black
// untextured building masses. Key on the full bind identity instead.
struct BldTexSlot {
	RwTexture *tex;
	RwRaster *ras;
	IDirect3DTexture9 *d3d;	// raster's device texture (identity only)
	RwUInt32 filterAddressing;	// sampler states RwD3D9SetTexture sets
};

struct BldDedupCache {
	void *vs;		// last bound vertex shader
	void *ps;		// last bound pixel shader
	BldTexSlot tex[3];	// last bound texture on stages 0..2 (per-mesh stages)
	BldConstSlot con[16];
	unsigned int conNext;	// replacement cursor when the table is full
	bool firstStage0;	// stage 0 not yet bound in this callback (device pin)
};
// --- shader handles defined in buildingPipe.cpp -----------------------------
extern void *ps2BuildingVS;
extern void *ps2BuildingFxVS;
extern void *ps2BuildingWindVS;
extern void *gtaivBuildingVS;
extern void *gtaivBuildingPS;
extern void *simpleDetailStochasticPS;
extern void *simpleDetailPS;
extern void *xboxBuildingWindVS;
extern void *xboxBuildingVS;
extern void *xboxBuildingStochasticPS;
extern void *xboxBuildingPS;
extern void *sphereBuildingVS;
extern void *simpleFogPS;
extern void *buildingPBRVS;
extern void *buildingPBRPS;

// --- shared statics (defined in buildingPipe.cpp) ---------------------------
extern BldDedupCache s_bldDedup;
extern unsigned int s_bldDedupBindSkips;
extern unsigned int s_bldDedupConstSkips;
extern unsigned int s_bldDedupTexSkips;
extern void *s_bldDispatchVS;
extern void *s_bldDispatchPS;
extern RwRGBAReal buildingAmbient;
extern void *s_terrainSplatPS;
extern bool s_terrainSplatTried;
extern float &CWeather__WetRoads;

// --- shared helpers (defined in buildingPipe.cpp) ---------------------------
void bldConstInvalidate(int stage, int reg);
void bldSetVSConst(int reg, const void *values, int count);
void bldSetPSConst(int reg, const void *values, int count);
bool buildingPipe_cutoutEntryTestKeepsMask(RwUInt32 func, RwUInt32 ref);
bool buildingPipe_meshHasAlpha(RxD3D9InstanceData *inst, bool vertexAlphaIsAlpha);
CBaseModelInfo *CVisibilityPlugins__GetModelInfo(RpAtomic *atomic);
RwRGBA *GetInstVertexColors(RpGeometry *geometry);
RwRGBA *GetInstExtraColors(RpGeometry *geometry);

// --- external (pipelinecommon.cpp) -----------------------------------------
extern void *GetTreeAlphaPS(void);
extern void makePS(int res, void **sh);
