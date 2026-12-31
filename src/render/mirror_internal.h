#pragma once

// mirror_internal.h - cross-TU surface of the mirrorPass module split.
//
// Only what genuinely crosses a translation unit boundary lives here:
// the game globals owned by mirrorPass.cpp, the gate's skip vocabulary,
// the composite state payload, the depth-span snapshot, and the few
// functions the hook / composite call across TUs. Everything else stays
// file-static in its own TU (the split moved whole functions verbatim).

#include "skygfx.h"

// ---- game globals (defined in mirrorPass.cpp) ----
extern RwRaster *&CMirrors__pBuffer;
extern RwRaster *&CMirrors__pZBuffer;
extern bool &CMirrors__bRenderingReflection;
extern bool &CMirrors__d3dRestored;
extern uint8 &CMirrors__MirrorFlags;

// ---- gate (mirror_gate.cpp) ----
enum MirrorSkipReason {
	MIRROR_SKIP_NONE = 0,
	MIRROR_SKIP_NO_PBUFFER,
	MIRROR_SKIP_NO_PZBUFFER,
	MIRROR_SKIP_BAD_RASTER,
	MIRROR_SKIP_DEVICE_RESTORED,
	MIRROR_SKIP_PREPASS_RUNNING,
	MIRROR_SKIP_CAMERA_SWAPPED,
	MIRROR_SKIP_UNRENDERED
};

const char *MirrorSkipReasonName(MirrorSkipReason r);
MirrorSkipReason MirrorBufferGate(RwRaster *mirrorRas, RwCamera *cam,
                                  unsigned *maxLuma, bool *probed);

// ---- composite state payload (mirror_state.cpp) ----
// POD payload for MirrorPass_CompositeRestore. C2702: MSVC forbids
// __except inside a __finally termination block, so the guarded restore
// body lives in its own function (which carries the SEH) and the
// __finally only calls it.
struct MirrorCompositeSaved {
	bool pushedStates;
	bool rawGeomSaved;
	bool savedPSConstsValid;
	DWORD rawGeom[9];
	float savedPSConsts[8];
	RwUInt32 savedFilter, savedFog, savedZTest, savedZWrite;
	RwUInt32 savedVtxAlpha, savedSrcBlend, savedDstBlend;
	void *savedTexRaster;
};

void MirrorPass_CompositeRestore(const MirrorCompositeSaved *s);

// ---- depth span guard (mirror_state.cpp) ----
struct MirrorDepthSnap {
	RwUInt32 rwZWrite, rwZTest;			// L1 (ZFUNC has no rw twin)
	DWORD drvZWrite, drvZen, drvZFunc;	// L2 RW driver cache
	DWORD devZWrite, devZen, devZFunc;	// L3 raw device
};

bool MirrorPass_DepthScopeBegin(MirrorDepthSnap *snap);
void MirrorPass_DepthScopeEnd(const MirrorDepthSnap *snap, bool valid);

// ---- band fix + shared span exit (mirror_spans.cpp) ----
void MirrorPass_ForceFFP(void);
void MirrorPass_SpanExit(IDirect3DVertexShader9 *staleVS,
                         IDirect3DPixelShader9 *stalePS,
                         IDirect3DBaseTexture9 *staleS0,
                         const MirrorDepthSnap *depthSnap, bool depthSnapValid,
                         RwUInt32 savedCull);
