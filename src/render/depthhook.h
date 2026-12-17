// depthhook.h — INTZ depth-surface replacement
//
// Rewritten 2026-12-01. Instead of substituting a surface at SetDepthStencilSurface
// time (which split the depth buffer against RenderWare's own cached state and
// corrupted Z-testing), the hook intercepts CreateDepthStencilSurface and hands
// the game an INTZ surface of identical dimensions. The game then owns exactly
// one depth buffer for the whole device generation, and INTZ is sampleable by
// postfx while bound. Every step fails open (original surface passed through).
//
// Thread safety: all hook functions are called from the D3D9 render thread only.

#pragma once

#include <d3d9.h>

// INTZ surface and texture (externed for postfx.cpp consumers)
extern IDirect3DTexture9 *g_intzTex;
extern IDirect3DSurface9 *g_intzSurf;

// MSAA path: resolve the live multisampled depth-stencil surface into an
// INTZ texture (returns g_intzTex on success, NULL when unsupported).
IDirect3DTexture9 *DepthHook_ResolveMsaaDepth(void);

// Install the vtable hooks on d3d9device. Safe to call multiple times.
// The Reset hook always installs (device lifecycle); the depth hooks install
// only when config->depthHookEnable is set.
void DepthHook_Install(IDirect3DDevice9 *device);

// Clear the INTZ depth buffer at frame start (no-op without INTZ).
void DepthHook_ClearDepth(void);

// Suspend: unbind the DS + disable Z so INTZ can be sampled as a texture.
// Restore: restore the saved Z state and re-bind INTZ.
// These MUST be balanced and MUST NOT nest.
void DepthHook_Suspend(void);
void DepthHook_Restore(void);

// Assert (throttled) that the live camera raster matches the INTZ dimensions.
void DepthHook_AssertDepthDims(const char *site);

// Release INTZ resources (call before Reset, on device lost, DllMain detach).
void DepthHook_ReleaseResources(void);

// Central cleanup on device reset (defined in postfx.cpp, called from hook_Reset).
void OnDeviceReset(void);
