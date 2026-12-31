#pragma once
#include "bld_shared.h"

// bld_material.h - texture / sampler / material-colour helpers.

struct BldSamplerState {
	DWORD min, mag, mip, addrU, addrV;
	DWORD bias;	// D3DSAMP_MIPMAPLODBIAS raw float bits (0 = default)
	bool valid;	// false: no device / a Get failed (fields pre-seeded)
};
bool bldTextureMissing(const RwTexture *tex);
RwTexture *bldWhiteTexture(void);
RwTexture *bldEffectiveTexture(RwTexture *tex, IDirect3DTexture9 **d3dOut);
bool bldTexBindsNull(RwTexture *tex);
void bldSamplerGet(int stage, BldSamplerState *s);
void bldSamplerSet(int stage, const BldSamplerState *s);
void bldSamplerForceLinear(int stage, bool clampAddr, const char *tag, BldSamplerState *prevOut);
void bldSamplerGuardStage0Mip(IDirect3DTexture9 *d3d, const char *tag, const char *texName, BldSamplerState *entry);
// Per-mesh s3 (IBL) sampler re-assert: reads the live tuple, writes only what
// differs from CLAMP/LINEAR, one bounded receipt per distinct pre-state.
void bldSamplerGuardS3(const char *tag, BldSamplerState *entry);
// Memoised level-0 desc (fmt/w/h/levels) of a texture's D3D9 object.
void bldTexDesc(RwTexture *tex, int *fmt, int *w, int *h, int *levels);
bool bldSetTexture(RwTexture *tex, int stage, BldSamplerState *s0Entry = NULL);
void bldInvalidateTexture(int stage);
void bldInvalidateTextures(void);
void bldInvalidatePS(void);
void buildingPipe_uploadSurfProps(RpMaterial *material, int loc);
RwRGBAReal bldSanitizeAmbient(const RwRGBAReal &in);
RwRGBAReal bldUploadAmbient(void);
bool bldAmbientBelowFloor(const RwRGBAReal &in);
int bldClassifyTextureAlphaMemo(RwTexture *tex);
