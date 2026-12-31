#pragma once
// =============================================================================
// postfx_temporal.h - temporal / motion-derived PostFX family
//
// Home of the previous-frame history state and the passes that produce and
// consume it: motion vectors (velocity reconstruction), motion blur, and the
// prev-depth / prev-normal history copies that feed SSAO-Temporal and
// SMAA-Temporal reprojection.
//
// Split notes (pure code move out of postfx.cpp - no behaviour change):
//   * SEH blocks, POD-only locals, guard flags and every early-out are
//     byte-identical to the original definitions; only the linkage of the
//     symbols listed here changed (file-static -> shared with postfx.cpp).
//   * The shared postfx plumbing in the "seam" section below still LIVES in
//     postfx.cpp. It is declared here so the temporal TU calls the same
//     instances instead of growing duplicates; postfx.cpp keeps the
//     definitions and all of its own call sites unchanged.
// =============================================================================

#include <d3d9.h>
#include <rwcore.h>

// ---- seam: shared postfx plumbing consumed by the temporal passes ----------
// (definitions stay in postfx.cpp)
IDirect3DTexture9 *guardedCreateRTTexture(IDirect3DDevice9 *dev, UINT w, UINT h,
                                         D3DFORMAT fmt, const char *phase);
void guardedClearRTAndRestore(IDirect3DDevice9 *dev, IDirect3DSurface9 *surf,
                              int w, int h, D3DCOLOR color, const char *phase);
void RefreshSSAODepthAlias(void);
IDirect3DTexture9 *GetDepthFallbackTex(void);
bool IsGameInMenuOrPaused();
void SetupFullscreenQuad(float w, float h);
extern RwIm2DVertex s_ffQuad[4];
extern RwImVertexIndex s_ffQuadIdx[6];
void UFB_MarkCameraDirty(void);

// ---- previous-frame depth history (full-res R32F RT, never aliased) -------
extern IDirect3DTexture9 *g_prevDepthTex;
extern IDirect3DSurface9 *g_prevDepthSurf;
extern bool g_prevDepthValid;
extern int s_prevDepthW, s_prevDepthH;

// ---- previous-frame normal history (half-res, dims of g_normalBufferTex) --
extern IDirect3DTexture9 *g_prevNormalTex;
extern IDirect3DSurface9 *g_prevNormalSurf;
extern bool g_normalHistoryValid;

// ---- velocity buffer (per-pixel motion vectors) ---------------------------
extern IDirect3DTexture9 *g_velocityTex;
extern bool g_velocityFrameValid;

// ---- entry points used by postfx.cpp / the colour-filter dispatch ---------
void CreatePrevDepthTexture(IDirect3DDevice9 *dev, int w, int h);
void ReleaseVelocityBufferResources(void);
void CopyDepthToPrev(void);
void CopyNormalToPrev(void);
void DrawVelocityBuffer(void);
