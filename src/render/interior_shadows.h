#ifndef SKYGFX_INTERIORSHADOWS_H
#define SKYGFX_INTERIORSHADOWS_H

// ---------------------------------------------------------------------------
// Interior contact shadows: vertical sun for the real-time shadow decal.
//
// The under-car / under-ped contact shadow is the real-time shadow-map decal.
// CShadows / CRealTimeShadow derive the decal's light direction from
// CTimeCycle::m_VectorToSun (CVector[16] at 0xB7CA50, stride 12 bytes, indexed
// by the current timecyc value at 0xB79FD0 masked with 0xF), then feed it to
// CRealTimeShadow::SetLightProperties (0x705900) -> CalcPedShadowValues. That
// is the outdoor sun, so indoors (and in garages / shelter, which are NOT
// interiors: garages keep CGame::currArea == 0) the decal is projected with the
// outdoor azimuth and sits skewed under the vehicle.
//
// There is NO hook and NO trampoline in this module. Instead the frame is
// bracketed from main_scene.cpp:
//   InteriorShadows_FrameEnter() - only if the player is actually inside an
//     interior (*CGame::currArea != 0, gta-reversed Game.h:20), saves all 16
//     m_VectorToSun entries verbatim and writes a near-vertical direction -
//     normalize(0.02,0.02,-1), NOT exactly (0,0,-1): an exactly vertical sun
//     makes cross(worldUp, sun) zero, and normalizing that yields NaN (black
//     decal / degenerate shadow matrix) - to every entry; otherwise does
//     nothing. Outdoor shelter (CCullZones::PlayerNoRain) is NOT an interior
//     and does not trigger the override (2026-12-23 gate).
//   InteriorShadows_FrameLeave() - restores the saved entries verbatim; always
//     restores a pending override, even if legacyFaithful was switched on while
//     the bracket was open.
// Outside that condition m_VectorToSun is never touched. A throttled receipt
//   [InteriorSun] active=%d reason=%s transitions=%u selfheal=%u
// is logged at most once per second from FrameEnter, plus a bounded (first 16)
//   [InteriorSun] transition <old>-><new> reason=%s n=%u
// line whenever the active decision flips between frames (interior-boundary
// toggling, the frame-alternating input to shadow flashing).
//
// TIMING (docs/reports/sun-shadow-basis.md): the enter hook intercepts the
// CTimeCycle::Update call at 0x53C0DA and runs after it returns, so the index
// Update just wrote is overridden, not rewritten. The leave runs at RenderScene
// entry (0x53EABF hook body), after the stencil latch (0x53C163),
// CStencilShadows::Process (0x711D90), the ped/cutscene decals
// (0x5B1F81/0x5E6900) and CRealTimeShadowManager::Update (0x53EA0D).
//
// EXTENSION (shadow basis arrays): m_VectorToSun alone is not enough. Every
// frame CTimeCycle::Update derives the decal quad's basis from the current sun
// entry and stores it in six 16-float arrays. All six are saved and overridden
// by the same bracket (SA 1.0 US addresses, verified in
// E:/SDKs/gta-reversed/source/game_sa/TimeCycle.h:114-119 and
// E:/SDKs/plugin-sdk-sa/plugin_sa/game_sa/CTimeCycle.cpp:24-34):
//
//   field                        address     saved  overridden
//   m_fShadowDisplacementY[16]   0xB79E50    yes    yes
//   m_fShadowDisplacementX[16]   0xB79E90    yes    yes
//   m_fShadowSideY[16]           0xB79ED0    yes    yes
//   m_fShadowSideX[16]           0xB79F10    yes    yes
//   m_fShadowFrontY[16]          0xB79F50    yes    yes
//   m_fShadowFrontX[16]          0xB79F90    yes    yes
//
// The arrays are contiguous (0xB79E50..0xB79FCF; 0xB79FD0 is the timecyc value
// that indexes them). Consumer: CRealTimeShadowManager::Update (gta-reversed
// RealTimeShadowManager.cpp:102-109) passes all six to
// CShadows::StoreRealTimeShadow (0x707CA0), which also reads m_VectorToSun.
// The values written indoors come from the game's own formula
// (CShadows::CalcPedShadowValues, 0x7076C0; gta-reversed Shadows.cpp:301-319)
// applied to the same near-vertical sun: front/side describe a straight-down
// light and displacement is the matching near-zero offset (-0.01,-0.01), not
// the outdoor sun's sideways offset. FrameLeave restores all six verbatim.
//
// The bracket is deliberately frame-scoped (not per-call): a second plugin
// (Renewed120.asi) reaches the shadow array walker from a shifted stack, so
// patching the callee or its callers is not compatible with it. FrameEnter /
// FrameLeave are idempotent and self-healing: an unmatched enter restores the
// true sun before re-saving (and logs [IntSun] mismatch, bounded), a repeated
// leave is a no-op, and a mid-bracket rewrite of m_VectorToSun or the six
// basis arrays is detected on leave and logged once with the first differing
// table/index/got/want ([IntSun] shadow tables changed inside the bracket).
//
// SHADOWS-MODULE MAPPING (shadows.cpp consolidation)
//   This file is the interior-sun slice of the future shadows module. The
//   canonical (legacy) names stay so main.cpp keeps linking untouched; the
//   Shadows_-prefixed names below are the consolidated spelling.
//
//     legacy (interiorShadows)            shadows-module alias
//     InteriorShadows_FrameEnter()        Shadows_InteriorSunEnter()
//     InteriorShadows_FrameLeave()        Shadows_InteriorSunLeave()
//     InteriorShadows_SetEnabled(bool)    Shadows_InteriorSetEnabled(bool)
//     InteriorShadows_IsEnabled()         Shadows_InteriorEnabled()
//     InteriorShadows_InstallHooks()      (retired no-op, not re-exported)
//     InteriorShadowsFrameScope           ShadowsInteriorFrameScope
//
// CALL SITES (main_scene.cpp owns them; this module only provides the halves):
//   main_scene.cpp  CTimeCycleUpdate_InteriorSunHook(): InteriorShadows_FrameEnter();
//                   (InterceptCall on 0x53C0DA, after CTimeCycle::Update returns)
//   main_scene.cpp  RenderScene_before() tail:          InteriorShadows_FrameLeave();
//                   (0x53EABF hook body; 0x53EABA is owned by mirrorPass.cpp)
// Include this header with the other render includes.
// ---------------------------------------------------------------------------

// Saves + overrides m_VectorToSun + the six shadow-basis arrays when inside an
// interior (*CGame::currArea != 0). Render thread only.
void InteriorShadows_FrameEnter(void);

// Restores the entries saved by FrameEnter. Safe in a __finally block; safe to
// call when FrameEnter did nothing or was never called. Render thread only.
void InteriorShadows_FrameLeave(void);

// Master switch for the bracket (default true = behaviour before the switch
// existed). Backed by a POD static; safe to call from the menu thread. Turning
// it off does not touch game memory - FrameLeave still restores a pending
// override, and the next FrameEnter simply does nothing.
void InteriorShadows_SetEnabled(bool enabled);
bool InteriorShadows_IsEnabled(void);

// Deprecated: no hooks are installed any more (no patching at 0x707CA0). Kept
// as a no-op for legacy callers; the bracket hook lives in main_scene.cpp.
void InteriorShadows_InstallHooks(void);

// RAII convenience bracket (normal unwinding only - use the explicit pair in a
// __finally block when SEH-safe restore is required).
struct InteriorShadowsFrameScope {
	InteriorShadowsFrameScope() { InteriorShadows_FrameEnter(); }
	~InteriorShadowsFrameScope() { InteriorShadows_FrameLeave(); }
};

// ---------------------------------------------------------------------------
// shadows-module aliases (see the mapping table above). Inline so the
// consolidation can paste them into shadows.h unchanged.
// ---------------------------------------------------------------------------
inline void Shadows_InteriorSunEnter(void) { InteriorShadows_FrameEnter(); }
inline void Shadows_InteriorSunLeave(void) { InteriorShadows_FrameLeave(); }
inline void Shadows_InteriorSetEnabled(bool enabled) { InteriorShadows_SetEnabled(enabled); }
inline bool Shadows_InteriorEnabled(void) { return InteriorShadows_IsEnabled(); }
typedef InteriorShadowsFrameScope ShadowsInteriorFrameScope;

#endif
