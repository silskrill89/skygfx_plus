// depthPrepass.h - quarter-res depth-only geometry prepass (SSAO depth source).
//
// The INTZ depth hook was removed (2026-12-20, user decision); this is the
// non-hooking replacement: the PBR building callback draws its meshes into
// our own quarter-res colour RT (+ non-MSAA depth-stencil) and the result is
// published as the g_ssaoDepthTex alias. No game depth-stencil is touched.
//
// Everything is fail-closed: a creation/bind fault logs one line and SSAO
// keeps running with a NULL depth source (its existing checks turn it off).

#pragma once

// Binds the quarter-res RT0/DS and a quarter-res viewport, saving every state
// it changes (RT, DS, viewport, z/alpha/cull/stencil/scissor/colour-write).
// Also (re-)publishes the SSAO depth alias each frame, so a runtime
// depthPrepassEnable off->on toggle recovers the alias even though the target
// was never recreated.
// False when disabled by config, device lost, target creation failed or a
// bind faulted; the caller then skips the prepass draw.
bool QuarterDepth_Begin(void);

// Restores exactly what QuarterDepth_Begin saved (idempotent when not begun).
void QuarterDepth_End(void);

// Alpha-cutout mode for the depth prepass (power lines / fences / foliage).
// When enabled, DepthPrepass.hlsl samples s0 alpha and clips texels below ref
// so cutout quads do not write solid quarter-res depth (grey halo artifact).
// Default disabled (0,0): solid meshes stay bit-identical. State is latched and
// uploaded by the next QuarterDepth_Begin; caller must also bind the diffuse
// texture to s0 and set an appropriate sampler for the draw(s) that need it.
// ref is clamped to [0,1] (typical GTA cutout ~0.5).
void QuarterDepth_SetAlphaClip(int enabled, float ref);

// Lazily loads and returns the DepthPrepass pixel shader (NULL on failure).
// The caller binds it around its prepass draw and re-binds its own PS after.
void *QuarterDepth_GetPS(void);

// Points the SSAO depth alias (g_ssaoDepthTex/g_ssaoDepthSurf in postfx.cpp)
// at the current quarter-res surface, or clears it when none exists.
void QuarterDepth_PublishToSSAO(void);

// Releases the D3DPOOL_DEFAULT targets and the PS handle (device reset).
// Clears the SSAO alias first - it is borrowed and must never be released by
// its holder.
void QuarterDepth_ReleaseResources(void);
