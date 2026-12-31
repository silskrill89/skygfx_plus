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

#include "skygfx.h"

// Optional depth-state module (zstate.h) - one probe for every corona TU, so
// CORONA_HAS_ZSTATE is identical in all of them.
#if __has_include("zstate.h")
#  include "zstate.h"
#  define CORONA_HAS_ZSTATE 1
#else
#  define CORONA_HAS_ZSTATE 0
#endif

// ---- shared state (coronaShield.cpp) ----
extern bool s_coneReceiptDone;
extern DWORD s_poolInheritedZf;
extern DWORD s_coronaPreZWriteDrv;
extern RwUInt32 s_coronaPreZWriteRw;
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
void  spriteRestoreZWrite(DWORD devZw, DWORD drvZw, RwUInt32 rwZw);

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
