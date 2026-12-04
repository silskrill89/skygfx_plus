#pragma once
// ============================================================
// THE ONE POSTFX GATE  (user rule, 2026-12-04)
//
// "No effect may ever be applied to the game's own frontend / pause
//  (Escape) screen."
//
// Every visual pass must consult PostFX_EffectsSuppressed() (or
// PostFX_ScenePaused() where the legacy cutscene bundle is intended)
// BEFORE touching the frame. Adding a pass that does not go through
// this header is a bug — the gate lives here, once, so the default is
// "effects are suppressed on menus", not per-pass opt-in.
//
// Why: the game draws the pause/frontend menu into the camera raster
// BEFORE our postfx hooks run. Any full-screen pass that still runs on
// a menu frame (SMAA, FXAA, YCbCr, grading, tonemap, blur, fog, ...)
// smears or tints the menu — the reported "funny menu glitch".
//
// Gate semantics:
//   PostFX_EffectsSuppressed()  menu active OR game disable-all flag.
//                               Cutscenes are NOT menus (they render a
//                               real scene and keep their effects).
//   PostFX_ScenePaused()        the above PLUS cutscene — the legacy
//                               IsGameInMenuOrPaused() bundle, kept for
//                               callers that predate the cutscene split.
// ============================================================
#include "skygfx.h"

static inline bool PostFX_EffectsSuppressed(void)
{
	// MENU ONLY. Deliberately NOT CPostEffects::m_bDisableAllPostEffect:
	// the game flips that transiently while rendering the sun/flare path
	// and other effects. Vanilla could honour it, but our PBR pipeline
	// emits linear HDR that MUST be tonemapped every frame -- letting a
	// transient flag skip the chain produced the 'looking at the sun turns
	// tonemapping off, scene goes overbright' defect (2026-12-04).
	return CMenuManager__m_bMenuActive;
}

static inline bool PostFX_ScenePaused(void)
{
	return PostFX_EffectsSuppressed() || CCutsceneMgr__ms_running;
}
