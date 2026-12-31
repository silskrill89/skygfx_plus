#pragma once
#include "skygfx.h"

// env_shared.h - role contract: cross-TU contract for the envmap.cpp split.
//
// Split from envmap.cpp (pure move: whole functions, linkage-only edits).
// Owner map:
//   envmap.cpp      core: env globals, cadence keys, raster/camera creation,
//                   game classes+hooks, reflection-scene helpers, sphere guard
//                   and span, RenderSphereReflections orchestration, shutdown.
//   env_capture.cpp capture primitives + the leeds capture path (alpha-write
//                   mask, clear colour, sky draw, sky state, checked restores,
//                   RenderReflectionMap_leeds).
//   env_mips.cpp    env probe mip generation and the sampler filter authority.
//   env_probe.cpp   capture luma probe, SkyRT probe, three-layer fog helpers.
//
// Everything below is declared here once and defined in exactly ONE .cpp.
// Static helpers stay file-local in their owner; only symbols that cross a
// TU boundary are listed.

// ---- Env capture alpha-write policy (RF5) ----
// envFB is a rwRASTERTYPECAMERATEXTURE created with depth 0, so RW 3.6 D3D9
// creates it in the display-mode format (the camera / back buffer format):
// X8R8G8B8 in the normal 32-bit mode, A8R8G8B8 in A8-backed or windowed
// modes. In X8 there is no alpha channel and sampling returns 1.0. In A8 the
// alpha channel is real and the scene render overwrites it through the alpha
// blend equation (dstA = srcA*srcA + dstA*(1-srcA) under the
// SRCALPHA/INVSRCALPHA states the world renderers set), so geometry with low
// texture/vertex alpha drives it towards 0.
// The reflection has no meaningful alpha of its own: consumers either read
// .rgb only (Glass_Vehicle, CarPaint_Reflections, VehiclePBR_Modern main /
// main_normMapVehicle, main_mobileVehicle's ReflCol.rgb) or multiply their
// OUTPUT alpha by the sampled env alpha (main_ps2EnvSpecFx, main_specCarFx
// and simplePS on the leeds FX pass, all drawn with SRCALPHA blending). An env
// alpha of 0 therefore blacks out the reflection on exactly those passes.
// Both captures clear alpha to 255; masking alpha writes off for the capture
// keeps it 255 for every pixel (a no-op on X8, the fix on A8). The exact
// pre-capture mask is restored on every exit path.
struct EnvCaptureAlphaWrite {
	DWORD saved;     // D3DRS_COLORWRITEENABLE at capture entry
	bool  savedOk;   // false when the device query failed (restore to ALL)
};

// ---- Fog enable, three layers ----
// The reflection renderers force FOGENABLE on (RenderRoadsAndBuildings /
// RenderFadingInBuildings) or off (RenderReflectionScene, CarPipe's copy), and
// they only ever touch the rw cache. A cache-only save/restore leaves the RW
// D3D9 driver pending cache and the raw device stale whenever they had drifted
// from the rw cache on entry (the sphere.entry probe shows exactly that: rw=1
// drv=1 dev=0). One snapshot type and one save/set/restore trio for every
// caller in this file.
struct EnvFogState {
	RwUInt32 rw;   // rwRENDERSTATEFOGENABLE (layer 1, rw cache)
	DWORD drv;     // D3DRS_FOGENABLE pending (layer 2, RW D3D9 driver)
	DWORD dev;     // D3DRS_FOGENABLE (layer 3, raw IDirect3DDevice9)
};

// SkyDrawState: the render-state block CClouds::RenderSkyPolys (0x714650)
// rewrites WITHOUT restoring. Verified in the exe:
//   0x7147EE  ZTEST  = 0      0x7147F9  ZWRITE = 0
//   0x714805  VTXALPHA = 0    0x714812  SRCBLEND = 5 (SRCALPHA)
//   0x71481E  DESTBLEND = 6   0x71482A  FOGENABLE = 0
//   0x714837  CULLMODE = 1 (NONE)
//   0x7155EE  ZWRITE stays 0  0x715606  ZTEST back to 1
//   0x715613  VTXALPHA = 1    0x715624  FOGENABLE = 0
//   0x715630/0x71563D  blend 5/6
// The exit block restores ZTEST and VTXALPHA only, so after the sky-polys
// draw the frame is left with ZWRITE off, CULLNONE and fog off. In a
// reflection sub-render that leaks into the rest of the main frame.
struct SkyDrawState {
	// One saved value PER LAYER (see the three-layer comment in
	// neoCarpipe.cpp's FIX E block): rw cache, RW D3D9 driver pending
	// cache, raw IDirect3DDevice9. Restoring the driver layer from the
	// device snapshot (the old code) is a cross-layer restore: when the
	// two had drifted before the span, the driver was left holding the
	// device's pre-span value or the sky's value.
	//
	// Trimmed (PA3 #13) to the states the draw actually leaves dirty:
	// ZWRITE, FOGENABLE, SRCBLEND, DESTBLEND and CULLMODE are the ones the
	// exit block does NOT put back (see the exe notes above), so each of
	// those keeps its own snapshot on all three layers. ZTEST and VTXALPHA
	// are re-established by the sky's own exit block (ZTEST=1,
	// VTXALPHA=1) through the rw API, which leaves all three layers
	// agreeing on 1; a single rw-layer restore of the caller's value then
	// propagates through the driver to the device, so a per-layer snapshot
	// for those two would be redundant.
	RwUInt32 zwrite, fog, src, dst, cull;
	RwUInt32 drvZwrite, drvFog, drvSrc, drvDst, drvCull;
	DWORD devZwrite, devFog, devSrc, devDst, devCull;
	RwUInt32 ztest, vtxAlpha;
};

// ---- exported by envmap.cpp (core) ----
bool EnvCadenceDecide(const CVector &camPos, RwMatrix *camLtm, bool forceRender, bool gateConsumer);
void EnvCadenceCommit(const CVector &camPos, RwMatrix *camLtm, int envSize, int pipe);
void EnvScanRenderListForConsumer(void);
extern unsigned envConsumerSkips;	// shared cadence streak counter
extern RwRaster *envUpdateLastFB;	// cadence keys read by the leeds path
extern int envUpdateLastSize;
extern int envUpdateLastPipe;
extern bool envUpdateHasPos;
void RenderReflectionScene(void);

// ---- exported by env_capture.cpp ----
void EnvCaptureAlphaWriteDisable(EnvCaptureAlphaWrite *s);
void EnvCaptureAlphaWriteRestoreChecked(const EnvCaptureAlphaWrite *s);
void EnvCaptureClearColor(RwRGBA *c, bool blendWhite);
bool EnvSkyPolysChecked(void);
void SkyDrawStateSave(SkyDrawState *s);
void SkyDrawStateRestoreChecked(const SkyDrawState *s);
void EnvCheckedEndUpdate(RwCamera *cam);
void EnvSwapCheckedReBegin(RwCamera *cam);
void RenderReflectionMap_leeds(void);

// ---- exported by env_mips.cpp ----
int EnvMapRasterSize(void);
UINT EnvProbeMipLevels(RwRaster *ras);
void EnvGenerateMips(void);

// ---- exported by env_probe.cpp ----
void EnvFogSave(EnvFogState *f);
void EnvFogSet(bool on);
void EnvFogRestore(const EnvFogState *f);
void EnvProbeCaptureLuma(const char *site);
void EnvProbeReleaseCachedSys(void);
void SkyRTProbe(const char *site);
