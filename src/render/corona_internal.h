#ifndef SKYGFX_CORONA_INTERNAL_H
#define SKYGFX_CORONA_INTERNAL_H

// Cross-TU declarations for the coronaShield module after the role split:
//   coronaShield.cpp  - shared flags, CPointLights body hook, public API, install
//   corona_window.cpp - window lifecycle (open/close), state family table,
//                       snapshot/replay, CCoronas entry/exit hook, camera net
//   corona_draw.cpp   - per-draw raw shield, CSprite wrapper + register thunk,
//                       0x700817 cone intercept, depth asserts, receipts
//   corona_state.cpp  - get/park/set helpers, depth-contract helpers,
//                       ZFUNC/ZENABLE timeline
// Every moved function body is verbatim from the original file (linkage-only
// edits: `static` removed on the symbols declared here). The public surface is
// coronaShield.h.
//
// zstate.h is the SINGLE owner of ZENABLE/ZFUNC/ZWRITEENABLE writes for this
// module (it is in the same directory, so the include always resolves; the
// old optional `CORONA_HAS_ZSTATE` fallback copies of every depth helper were
// dead code and were removed in the corona-shield refactor).

#include "skygfx.h"
#include "zstate.h"

// ---- shared state (coronaShield.cpp) ----
extern bool s_coneReceiptDone;
extern DWORD s_poolInheritedZf;
extern DWORD s_coronaPreZEnableDev;
extern DWORD s_coronaPreZFuncDev;
extern DWORD s_coronaPreAtestDev;
extern void (*CCoronas__Render_trampoline)(void);

// ---- state helpers (corona_state.cpp) ----
DWORD coronaGetRS(D3DRENDERSTATETYPE state, DWORD fallback);
bool  coronaDepthHeld(DWORD *zenOut, DWORD *zfOut);
extern bool s_zTimelineArmed;
extern bool s_zTimelineDone;
void  coronaZTimelineArm(void);
void  coronaZTimeline(const char *phase, bool force);
RwUInt32 coronaRwBlendFromD3D(DWORD d3db);
void  coronaParkSet(D3DRENDERSTATETYPE d3d, RwRenderState rw,
                    RwUInt32 rwPark, RwUInt32 rwTarget,
                    DWORD d3dPark, DWORD d3dTarget);
void  coronaForceDepthTest(const char *where);
void  spriteEnforceDepthContract(const char *path);

// ---- shared helpers (corona_draw.cpp; de-static'd in the corona-shield
// refactor so coronaShield.cpp's receipts use the SAME implementation) ----
// TRUE while any glow producer window shields the per-draw repairs.
bool coronaShieldWindowActive(void);
// Names the bound stage-0 raster (cloud1 / cloudmasked / other / null +
// WxHxdepth/format) for the receipt lines.
void coronaTextureTag(RwUInt32 texRas, char *out, size_t cap);

// ---- window (corona_window.cpp) ----
void CCoronas__Render_blendprobe_hook(void);

// ---- draw (corona_draw.cpp) ----
void CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_shield(float x, float y,
	float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f,
	int a10, float a11, RwUInt8 alpha);
void CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_receipt(float x,
	float y, float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b,
	RwInt16 f, int a10, float a11, RwUInt8 alpha);
extern void (*CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig)(
	float x, float y, float z, float a4, float a5,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11,
	RwUInt8 alpha);

#endif // SKYGFX_CORONA_INTERNAL_H
