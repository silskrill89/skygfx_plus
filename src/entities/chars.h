#pragma once

#include "skygfx.h"

// legacyFaithful master switch (docs/reports/legacy-faithful-plan.md P1-P8):
// true only when the effective config enables it; 0 (default) keeps every
// existing branch byte-identical. Named chars_lf to avoid colliding with the
// shared legacy_faithful() accessor owned by skygfx.h.
static inline bool chars_lf(void)
{
	return config && config->legacyFaithful != 0;
}

// chars.h - Human pipeline module
// Owns the ped render span contract (pedOpaqueContract / pedCullMode /
// pedAlphaTestEnable / pedTexResync) and the depth-masked SSS blur pass.
// All parts share one SSS implementation (SSS_Blur shader).

void chars_init(void);
void chars_shutdown(void);

// ------------------------------------------------------------
// W4 ped-pipe contract (pedOpaqueContract / pedCullMode /
// pedAlphaTestEnable / pedTexResync) — backported from the expIV
// lineage (peds/skin.cpp SkinEntryContract / SkinExitContract /
// SkinStage0Resync).
//
// chars_InstallPedContract chains the game's AtomicDefaultRenderCallBack
// hook (0x7491C0, already hooked by main.cpp) so ped-pipe atomics run
// through this module's span contract while every non-ped atomic keeps
// the previously installed callback. Idempotent; safe to call every
// frame (chars_drawSSSBlur does). An install attempt before main.cpp's
// own hook lands is retried on the next call.
//
// Entry/Exit are the paired span contract (Entry arms, Exit restores /
// sticky-repairs). Stage0Resync is the pedTexResync park/set bind repair.
//
// Gating, exactly (0/off is NOT a no-op for Entry/Exit):
//  - pedTexResync=0: Stage0Resync returns immediately, state untouched.
//  - pedCullMode=-1: no explicit cull force; the span cull mode is kept.
//  - pedOpaqueContract=0: the OPAQUE contract is fully off - no opaque
//    capture, no enforce, no opaque restore (Exit falls back to the
//    canonical alpha-test reset). Entry/Exit still run the canonical
//    repairs a ped span cannot skip without corrupting the rest of the
//    frame: the depth guard (ZWRITE/ZTEST/ZFUNC forced on entry, handed
//    back or sticky-repaired on exit) and the alpha-block guard
//    (pipeEnter/ExitAlphaMode as a pair, the layer-3 alpha-block repair,
//    and the caller's alpha-test pair put back before the draw).
//  - pedAlphaTestEnable: selects the enforce lane (canonical cutout GE@1
//    vs the S5 test-off lane); it has no effect while the opaque contract
//    is off.
// ------------------------------------------------------------
void chars_InstallPedContract(void);
void chars_PedEntryContract(void);
void chars_PedExitContract(void);
void chars_PedStage0Resync(RpAtomic *atomic);
// Post-draw stage-0 re-check (U9): after the skin pipeline's per-material
// bind loop, re-run the resync only when the device stage 0 is left on the
// white fallback / unbound while the atomic has a sampleable material
// texture. Healthy draws return unchanged, so default behaviour is identical.
void chars_PedPostDrawCheck(RpAtomic *atomic);
// Release DEFAULT-pool RTs before a device Reset (called from postfx
// ReleaseDefaultPoolResources / OnDeviceReset). Safe to repeat; resources are
// recreated lazily by the next chars_drawSSSBlur.
void chars_ReleaseDefaultPoolResources(void);
void chars_drawSSSBlur(void);

extern void *SkinPBR;
extern void *SSS_Blur;
