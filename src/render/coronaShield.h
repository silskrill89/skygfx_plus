#ifndef SKYGFX_CORONASHIELD_H
#define SKYGFX_CORONASHIELD_H

#include "skygfx.h"

// ---------------------------------------------------------------------------
// W1-P3: corona / point-light / sprite state shield (module)
//
// Backported from skygfx_plus_expIV src/core/rw_fixes.cpp (very-experimental,
// e46be5d) "SUBSYSTEM: CORONA / SPRITE-STATE WINDOW". State profiles are
// owned by statecontract.h (this module keeps no local copy).
//
// WINDOW CONTRACT (POD flags, render thread only):
//   * OPEN at a glow-producer entry: CCoronas::Render (0x6FAEC0) or
//     CPointLights::Render (0x7002D0). g_inCoronasRender becomes TRUE.
//   * Every glow draw inside the window is repaired immediately before its
//     rasterisation by coronaDrawRawShield() (raw additive block through
//     L1 rw cache + L2 driver cache + raw L3 device).
//   * g_coronaBodyDone arms when the producer body has finished; the next
//     buffered-sprite flush that rasterises the batch consumes it (that
//     close lives in the flush-hook lane).
//   * CoronaWindow_Close() is the frame-boundary safety net: it expires a
//     window that never reached a flush and replays/repairs the state.
//
// SilentPatchSA defers the corona batch past CCoronas::Render's return, so
// the window must survive the producer return; it is never closed at body
// exit.
//
// INSTALL ORDER: CoronaWindow_InstallHooks() re-targets the 0x700B6B CSprite
// call that main.cpp already wrapped, and hooks 0x6FAEC0 / 0x7002D0. It must
// be called after main.cpp's DllMain hook block (it verifies the live bytes
// and skips cleanly on mismatch, so a wrong order never corrupts code).
// ---------------------------------------------------------------------------

// ---- Window flags -------------------------------------------------------
// SHARED: read by main.cpp effectsForceAlphaBlock in the source tree.
extern bool g_inCoronasRender;
// TRUE while the CClouds render body owns the batch (depth-derived). Armed by
// spriteProducerWindowClouds from main.cpp's CClouds hygiene.
extern bool g_inCloudsRender;
// Body-scoped CPointLights gate leg (fog cones / glow dots).
extern bool g_inPointLightsRender;
// TRUE from the end of the CCoronas/CPointLights body until the first
// buffered flush afterwards (or CoronaWindow_Close).
extern bool g_coronaBodyDone;
// The flush-shield latch (TRUE while a capture is live) is OWNED by
// spriteFlushShield.cpp and queried via SpriteFlushShield_IsOpen()
// (spriteFlushShield.h). It is deliberately not re-exported here: a second
// extern of the same name shadowed the real latch and read as permanently
// false.

// ---- Pre-window capture (CCoronas entry) --------------------------------
extern bool  g_coronaPreValid;    // capture completed this window
extern int   g_coronaPreFuncRw;   // ALPHATESTFUNCTION (L1 snapshot)
extern int   g_coronaPreRefRw;    // ALPHATESTFUNCTIONREF (L1 snapshot)
extern DWORD g_coronaPreFuncDev;  // ALPHAFUNC (L3 snapshot)
extern DWORD g_coronaPreRefDev;   // ALPHAREF (L3 snapshot)
extern DWORD g_coronaPreSepAlpha; // raw-only SEPARATEALPHABLENDENABLE
extern DWORD g_coronaPreColorWrite; // raw-only COLORWRITEENABLE
extern DWORD g_coronaPreBlend;    // ALPHABLENDENABLE
extern DWORD g_coronaPreSrcBlend; // SRCBLEND
extern DWORD g_coronaPreDstBlend; // DESTBLEND
extern DWORD g_coronaPreBlendOp;  // BLENDOP
extern DWORD g_coronaPreZWrite;   // ZWRITEENABLE

// ---- Entry points -------------------------------------------------------
// Re-arm the window at a producer entry (body-done disarmed, window armed).
void CoronaWindow_Open(void);
// Frame-boundary safety close (depth contract + captured-state replay).
void CoronaWindow_Close(void);
// Install 0x6FAEC0 / 0x7002D0 / 0x700B6B hooks (byte-verified, skip on
// mismatch). Gated on Config.rwFixesEnable like the rest of the rw-fix set.
// Idempotent (one-shot latch): it owns a trampoline over 0x6FAEC0, so a
// second call must never re-copy the already-installed jump.
void CoronaWindow_InstallHooks(void);
// TRUE while any glow producer owns the sprite batch.
bool spriteProducerWindowActive(void);
// CClouds hygiene: arm/clear the cloud-producer flag around its render body.
void spriteProducerWindowClouds(bool on);

#endif
