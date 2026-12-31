// chars_shared.h - cross-TU statics for the split chars_* module.
// Definitions live in chars.cpp; each extern is the original static with only
// its linkage keyword changed. The CharsPedSpan type moved here because the
// shared span state (s_pedSpan) is read by both the span owner
// (chars_contract.cpp) and the clump span wrapper (chars_render.cpp).

#pragma once

#include "skygfx.h"

// Stage-0 resync pair: chars_texture.cpp owns the repair, chars_contract.cpp
// drops it at span open/close, chars.cpp drops it on device reset.
extern RwRaster *s_resyncLastRaster;
extern IDirect3DTexture9 *s_resyncLastTex;

// SSS blur helper rasters (chars_render.cpp), released on device reset.
extern RwRaster *sssBlurRasterA;
extern RwRaster *sssBlurRasterB;
extern int sssLastW, sssLastH;

// Frame ambient cache validity (chars_ambient.cpp): invalidated at the frame
// boundary (chars_render.cpp) and on device reset (chars.cpp).
extern bool s_frameAmbValid;
extern unsigned int s_pedAmbFrame;	// frame tick for the [PedAmb] receipt

// Draw-boundary cull mode re-asserted by chars_renderPedAtomic.
extern RwUInt32 s_cullDraw;

// Ped span state: chars_contract.cpp owns the lifecycle, the clump span
// wrapper (chars_render.cpp) reads it to close a span at clump return.

struct CharsPedSpan
{
	bool       open;
	void      *key;		// RpClump* when attached, RpAtomic* when detached
	bool       ambOverridden;	// this span owes one chars_PedAmbientLeave
};
extern CharsPedSpan s_pedSpan;

// chars_render.cpp teardown helpers reached from chars.cpp.
void chars_alphaProbeClear(void);
void chars_UninstallPedContract(void);
