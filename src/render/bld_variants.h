#pragma once
#include "bld_shared.h"

// bld_variants.h - variant descriptor rows, caps, and the PS selectors.

enum BldVariantId { BLD_V_PS2 = 0, BLD_V_IV, BLD_V_XBOX, BLD_V_SPHERE, BLD_V_PBR, BLD_V_COUNT };

// Capabilities: everything the parity matrix's rows encode as behaviour.
// Declared here (moved from bld_variants.cpp in M4) because the cap-gated
// call sites live in buildingPipe.cpp.
enum BldVariantCaps : unsigned {
	BLD_CAP_PS_ENV          = 1u << 0,   // selectPS may return the env PS family
	BLD_CAP_SELECT_PS       = 1u << 1,   // callback uses buildingPipe_selectPS
	BLD_CAP_IV_SWAP         = 1u << 2,
	BLD_CAP_PS2_MODULATE    = 1u << 3,
	BLD_CAP_ENV_ADDITIVE    = 1u << 4,   // reflection = extra additive draw
	BLD_CAP_ENV_C47         = 1u << 5,   // reflection = c47 weight in the main draw
	BLD_CAP_WIND_VS_MESH    = 1u << 6,
	BLD_CAP_WIND_VS_ATOMIC  = 1u << 7,
	BLD_CAP_WIND_CPU_TILT   = 1u << 8,
	BLD_CAP_TREE_PS         = 1u << 9,
	BLD_CAP_TREE_CPU_ONLY   = 1u << 10,
	BLD_CAP_TAC             = 1u << 11,
	BLD_CAP_ALPHA_POLICY    = 1u << 12,
	BLD_CAP_DUAL_PASS       = 1u << 13,
	BLD_CAP_TAG             = 1u << 14,
	BLD_CAP_FORWARD_PLUS    = 1u << 15,
	BLD_CAP_IBL             = 1u << 16,
	BLD_CAP_DEPTH_PREPASS   = 1u << 17,
	BLD_CAP_PIPECHAIN       = 1u << 18,
	BLD_CAP_TERRAIN_SPLAT   = 1u << 19,
	BLD_CAP_BLDPS_PROBE     = 1u << 20,
	BLD_CAP_FLOOR_AMBIENT   = 1u << 21,  // PS c24 / VS c4 use the floored value
	BLD_CAP_AMBIENT_C24     = 1u << 22,
	BLD_CAP_SURF_BY_NAME    = 1u << 23,
	BLD_CAP_MATCOL_ALWAYS   = 1u << 24,
	BLD_CAP_SPHERE_PASS     = 1u << 25,
	BLD_CAP_NULL_HANDOFF    = 1u << 26,  // no buildingPipe_cleanup at exit
};

void bldSetActiveVariant(BldVariantId id);
// UN6 M4: plain runtime test of one capability on the active descriptor row
// (no #if anywhere in the building pipe - every variant-specific block is a
// branch on this mask).
bool bldVariantCap(unsigned capMask);
void bldVariantReceipt(void);
void *buildingPipe_selectPS(TexInfo *texinfo, bool hasEnvMap);
void *buildingPipe_terrainSplatPS(TexInfo *texinfo, RwTexture *diffuse, RpAtomic *atomic, RpMaterial *material);
