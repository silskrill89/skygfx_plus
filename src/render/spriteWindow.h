// ===========================================================================
// spriteWindow.h - unified sprite-window depth accounting
//
// ONE depth counter per glow/sprite producer kind plus the buffered-sprite
// flush, replacing the hand-rolled witnesses that grew around the glow path
// (g_inCoronasRender, g_inPointLightsRender, g_inCloudsRender,
// s_pointLightWindowDepth, s_cloudsWindowDepth, s_spriteForceDepth; see
// docs/reports/sprite-windows-unified.md section 2, conflict C3).
//
// This module TRACKS ONLY: it owns no D3D state, captures no snapshot and
// writes nothing to the device. The state shield and its replay stay in the
// caller (coronaShield.cpp / spriteFlushShield.cpp) until their migration
// steps. What it does own is the LIFETIME POLICY:
//
//   * Open/Close are depth-counted per kind (the chars.cpp contract): a
//     nested open bumps the depth, a close releases ONE level, and only the
//     close that reaches depth 0 is the outermost close.
//   * IsOpen(kind) is the single predicate callers gate on - no caller keeps
//     a second bool for the same window.
//   * FrameClose() is the ONE leak policy: at the frame boundary every kind
//     still open is force-released, one [SpriteWin] receipt names the leaks,
//     and every counter is zeroed. A producer that faults mid-body therefore
//     cannot pin a window across frames.
//
// Migration step 1 (this change) wires the FLUSH kind into
// spriteFlushShield.cpp. The producer kinds (CORONAS / POINTLIGHTS / CLOUDS)
// are declared now so later steps only replace their local witnesses; the
// g_inCoronasRender / g_inPointLightsRender mirrors remain the authority for
// those call sites in the meantime.
//
// POD-only, render thread only, no allocation: the counters are file-scope
// ints and the functions contain no C++ objects (SEH/C2712-safe when called
// from a __finally).
// ===========================================================================
#pragma once

enum SpriteWindowKind {
	SPRITE_WIN_CORONAS = 0,	// CCoronas::Render producer body
	SPRITE_WIN_POINTLIGHTS,	// CPointLights::Render producer body
	SPRITE_WIN_CLOUDS,	// CClouds::Render body
	SPRITE_WIN_FLUSH,	// buffered-sprite flush capture (0x70CF20 / 0x701FE9)
	SPRITE_WIN_KIND_COUNT
};

// Enter one window level. Outermost opens are receipted ([SpriteWin], one
// throttle tag); nested opens only bump the depth.
void SpriteWindow_Open(SpriteWindowKind kind);

// Release one window level. The close that reaches depth 0 is the outermost
// close (the caller replays its snapshot there). A close at depth 0 is a
// caller bug: it is receipted once (first-latch) and the depth stays 0.
void SpriteWindow_Close(SpriteWindowKind kind);

// True while the kind holds at least one level - the ONE window predicate.
bool SpriteWindow_IsOpen(SpriteWindowKind kind);

// Current nesting depth (0 = closed). Read-only; Open/Close are the only
// writers.
int SpriteWindow_Depth(SpriteWindowKind kind);

// Frame boundary: force-release every kind still open (one receipt naming
// the leaks), then zero every counter. Call from the frame-close hook after
// the per-frame replay, never from inside a live window.
void SpriteWindow_FrameClose(void);
