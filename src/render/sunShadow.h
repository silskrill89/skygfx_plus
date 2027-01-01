// sunShadow.h - single-cascade sun shadow map for the PBR building path.
//
// Design: docs/reports/sun-shadow-design.md (M1 = target + light matrix +
// caster pass; the M2 receive path - 4-tap PCF composite - is folded in here
// because both halves share the light matrix and the target).
//
// Caster: called once per building mesh from the PBR building callback on the
// SAME gate as the quarter-res depth prepass (buildingPipe.cpp). It binds its
// own 1024^2 R32F colour map (the readable shadow depth) with a matching
// non-MSAA D24S8 depth-stencil, swaps the light WVP into VS c0-c3 (the PBR VS
// reads them as `combined`), draws the mesh with a depth-only PS and restores
// every state and constant it touched.
//
// Composite: full-screen multiply pass over the scene, fed by the quarter-res
// depth prepass (receiver depth, depthPrepass.cpp) and the sun map
// (4-tap hash-rotated Poisson PCF, manual compare, pow(x,2)).
//
// Everything is fail-closed: a creation/bind fault logs one line and the
// feature degrades to off. Default OFF behind the module's own enable flag
// (no config dependency): the wiring layer calls SunShadow_SetEnabled().

#pragma once

#include <stdio.h>

// Internal enable flag (default false = OFF). While off every entry point in
// this module is a no-op: no hook, no target creation, no shader compile and
// no device call. The wiring layer owns the decision and calls SetEnabled().
bool SunShadow_Enabled(void);
void SunShadow_SetEnabled(bool enabled);

// Composite quality tier (0/1 = shipped M1 4-tap defaults, 2 = soft/wide;
// see sunShadow.cpp). Pure flag/constant write, no device work.
void SunShadow_SetQuality(int quality);

// One-line state summary (flag, targets, frame stamps, light matrix, shader
// handles, one-shot log flags) written to `out`; NULL `out` is ignored.
// Read-only: touches no device state.
void SunShadow_Describe(FILE *out);

// Caster pass around one building mesh draw.
//   cameraWVP  - the main-camera WVP already uploaded to VS c0-c3 (restored)
//   worldMat   - the atomic world matrix already uploaded to VS c24-c27
//   alphaCutout- 1 for alpha-tested casters (trees / cutout materials): the
//                caster PS clips on the diffuse alpha
// Returns false when disabled, in an interior (CGame::currArea != 0), device
// lost, target/light unavailable or a bind faulted; the caller then skips the
// caster draw (End stays idempotent).
bool SunShadow_Begin(const float *cameraWVP, const float *worldMat, int alphaCutout);

// Restores exactly what SunShadow_Begin saved (idempotent when not begun).
void SunShadow_End(void);

// Lazily compiles/returns the caster pixel shader (NULL on failure). The
// caller binds it around its caster draw and re-binds its own PS after.
void *SunShadow_GetCasterPS(void);

// Full-screen composite: reads the quarter-res prepass depth as receiver
// depth, reconstructs world position, evaluates the 4-tap PCF sun mask and
// multiplies it into the scene (multiply blend) before the colour filter /
// tonemap. No-op unless the internal enable flag is ON, the player is not in
// an interior (CGame::currArea != 0 skips), the quarter-res prepass alias is
// present (g_ssaoDepthTex != NULL), and a caster ran this frame.
void SunShadow_Composite(void);

// Releases the D3DPOOL_DEFAULT targets and the runtime-compiled shaders
// (device reset).
void SunShadow_ReleaseResources(void);
