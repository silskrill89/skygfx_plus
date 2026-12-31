#pragma once
#include "skygfx.h"
#include "texalpha.h"	// shared TAC enum/cache (UN4: one alpha classifier)

// vehicle_state.h - role contract: the vehicle render-state shield, the
// bind/constant dedupe tracker, receipts and the shared register map.
//
// Split from vehiclePipe.cpp (pure move). vehicle_state.cpp owns:
//   * the shared vehicle register map (REG_*): VS/PS constant slots for the
//     transform/light/material block and the per-shader env/spec registers.
//     Every vehicle callback and every vehicle_* module uses these names -
//     never re-derive a slot from a raw constant index.
//   * the per-texture alpha classifier (TAC) that decides opaque/cutout/
//     faded for the blend and alpha-test state,
//   * VehicleRenderState + the save/restore bundle, the TEXTUREADDRESS
//     hand-back and the exit-state receipt,
//   * the NULL-shader bind guards (vehBindVS/vehBindPS) and the per-callback
//     bind/constant dedupe tracker,
//   * the FX additive-blend repair pass,
//   * the IV/paint receipts and the frame-constant PBR upload cache.
//
// The render callbacks stay in vehiclePipe.cpp (the public callback
// surface); they call into this module through the declarations below.

enum {
	// common
	REG_transform	= 0,
	REG_ambient	= 4,
	REG_directCol	= 5,	// 7 lights (main + 6 extra)
	REG_directDir	= 12,	//
	REG_matCol	= 19,
	REG_surfProps	= 20,

	// env
	REG_fxParams	= 30,
	REG_envXform	= 31,
	REG_envmat	= 32,

	// spec tex
	REG_specmat	= 35,	// 3 regs: c35-c37 (PS2 cb)
	REG_lightdir	= 38,

	// spec light
	REG_eye		= 36,	// c36: legacy camera position (main_mobileVehicle campos)
	REG_eyeSpec	= 44,	// c44: main_specCarFx eye. MUST stay outside REG_specmat
				// (c35-c37, PS2 cb) - c36 used to be eye AND specmat.y.

	// leeds env tex matrix (main_leedsCarFx texmat_leeds)
	REG_envtexmat	= 40,	// 4 regs: c40-c43; relocated from c36
};

struct VehicleRenderState {
	int alphafunc, src, dst, fog;
	DWORD texturefactor;
	// ZWRITE / ALPHATESTENABLE are forced by the FX passes and used to be
	// handed back as hard-coded TRUE. Keep the cb-entry values so the restore
	// is exact. ZWRITE has an rw-side value; ALPHATESTENABLE has no rw render
	// state, so it is snapshotted from the device (L2/L3 share the value).
	int zwrite;
	DWORD alphatestenable;
	// TEXTUREADDRESS leak plug (audit item 2): the env FX branches at :929/
	// :944 (PS2 cb) and :1081/:1092 (spec cb) push rwTEXTUREADDRESSWRAP
	// through the rw cache only and NOTHING ever restores it — the WRAP
	// survived past the callback into every later pass. L1 = rw cache; there
	// is NO D3DRS counterpart for addressing (L2 not applicable), so the
	// device layer is the per-stage sampler addressing (L3), snapshotted at
	// entry and restored by vehiclePipe_fxAdditiveBlend.
	int textureaddress;
	DWORD sampU[3], sampV[3];
};

struct VehBindDedupe {
	void *vs;
	void *ps;
	RwTexture *tex[3];	// stages 0-2 (diffuse/env/spec or mask)
	bool pbrValid;		// c22/c23 hold exactly `pbr`
	float pbr[7];		// pipeUploadPBR argument tuple
	unsigned int vsSkip, psSkip, texSkip, pbrSkip;
};

enum {
	PBRC_EYE_VS = 0,	// VS c34 = camera eye
	PBRC_VIEWROT_PS,	// PS c25-c27 = view rotation
	PBRC_LIGHTS_PS,	// PS c5-c18 = sun + extra directional lights
	PBRC_COUNT
};

struct PbrConstCacheEntry {
	bool valid;
	unsigned int frame;
	const void *object;	// camera for eye/viewrot, sun light for lights
	int aux;		// extra light count for the light block
	int count;		// number of fingerprint floats
	float values[16];
};

// Shared globals the kept callbacks (and the env cache release) name
// directly; owned here.
// s_vehAlphaCache (the one TAC cache) is declared in texalpha.h.
extern PbrConstCacheEntry s_pbrConstCache[PBRC_COUNT];
extern unsigned int s_pbrConstUploads, s_pbrConstReused;
extern unsigned int s_vehIvDrawNo;

DWORD vehiclePipe_blendToD3D(int rwBlend, DWORD fallback);
const char *vehAlphaClassName(int cls);
int vehClassifyTextureAlpha(RwTexture *tex);
void vehiclePipe_setupResEntry(RwResEntry *repEntry,
	RxD3D9ResEntryHeader **outHeader, RxD3D9InstanceData **outData,
	RwInt32 *outMeshes);
void vehiclePipe_saveRenderState(VehicleRenderState *state);
void vehiclePipe_restoreTextureAddress(const VehicleRenderState *state);
void vehiclePipe_logExitState(const char *tag);
void vehiclePipe_cleanup();
bool vehBindVS(void *vs, const char *tag);
void *vehBindPS(void *ps, const char *tag);
void vehDedupeInit(VehBindDedupe *d);
void vehDedupeTexture(VehBindDedupe *d, RwTexture *t, int stage);
bool vehDedupeVS(VehBindDedupe *d, void *vs, const char *tag);
void *vehDedupePS(VehBindDedupe *d, void *ps, const char *tag);
void vehDedupeForcePS(VehBindDedupe *d, void *ps);
void vehDedupePBR(VehBindDedupe *d, float glossiness, float specular,
                  float c22_3, float c22_4, float c23_1, float c23_2, float c23_3);
void vehDedupeLog(const VehBindDedupe *d, const char *tag);
void vehiclePipe_fxAdditiveBlend(RxD3D9ResEntryHeader *header,
	RxD3D9InstanceData *data, const VehicleRenderState *state);
bool vehIvReceiptWant(unsigned int n);
void vehIvFrameTail(const void *atomic, LONGLONG qpc0);
bool pbrConstReuse(int id, unsigned int frame, const void *object, int aux,
                   const float *values, int count);
int pbrLightFingerprint(float *v);
void pbrConstLog(const char *tag);
void vehPaintReceipt(const char *texName, const RwRGBAReal &matCol,
                     const RwRGBA &matColSrc, float envEff, float shine,
                     int maskOn, float iblWeight, int iblBound,
                     const float *sky, const float *amb, float metallicness);
