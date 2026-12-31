// ===========================================================================
// zstate.h - single owner for the depth-test / depth-write device state
//
// CONTRACT
//   This module is the ONLY sanctioned writer of D3DRS_ZENABLE,
//   D3DRS_ZFUNC and D3DRS_ZWRITEENABLE outside game code. Every other
//   translation unit must call ZState_* instead of issuing a raw
//   SetRenderState / RwD3D9SetRenderState for those ids. The one exception
//   is the game's own renderer, whose writes are the baseline this module
//   captures and restores.
//
//   All writes go through pipeL3Set (pipeline_state.cpp), the verified raw
//   layer-(3) pin: the device is the authority, the write only happens on a
//   real device mismatch, and every real write bumps the raw-write epoch so
//   no stale pin proof can survive it.
//
// FIELD SOURCES (captured by ZState_Save, all read live from the device)
//   zen    <- IDirect3DDevice9::GetRenderState(D3DRS_ZENABLE)
//             (D3DZBUFFERTYPE: D3DZB_FALSE / D3DZB_TRUE / D3DZB_USEW)
//   zfunc  <- IDirect3DDevice9::GetRenderState(D3DRS_ZFUNC)
//             (D3DCMPFUNC: NEVER / LESS / EQUAL / LESSEQUAL / ...)
//   zwrite <- IDirect3DDevice9::GetRenderState(D3DRS_ZWRITEENABLE)
//             (BOOL as DWORD: FALSE / TRUE)
//   A failed readback (or no device yet) leaves the capture at the D3D9
//   defaults: zen=TRUE, zfunc=LESSEQUAL, zwrite=TRUE.
//
// RESET TOLERANCE
//   IDirect3DDevice9::Reset clears every render state to its default and
//   invalidates the pipeL3Set shadow (the epoch no longer proves anything).
//   ZState_Restore therefore never trusts a cached value: it re-reads the
//   live device for its receipt and re-pins every captured field through
//   pipeL3Set. A capture taken before a Reset may be stale afterwards; the
//   restore is best-effort (re-apply, no crash, no assumption that the
//   device accepted the value).
//
//   No hooks, no allocation, no D3D calls at static init: plain POD state
//   and function calls only, safe from any render-thread context.
// ===========================================================================
#pragma once

#include <windows.h>
#include <d3d9.h>

// The three depth states this module owns. POD, trivially copyable.
struct ZState
{
	DWORD zen;    // D3DRS_ZENABLE     (D3DZBUFFERTYPE)
	DWORD zfunc;  // D3DRS_ZFUNC       (D3DCMPFUNC)
	DWORD zwrite; // D3DRS_ZWRITEENABLE (BOOL as DWORD)
};

// Capture the live device values into *s. Read-only: issues no writes.
// Null *s is a no-op; a null device or failed readback yields the defaults
// documented above.
void ZState_Save(ZState *s);

// Force ZENABLE/ZFUNC to the given values.
//   - Reads the live device back first (the "was" in the receipt).
//   - If *s is non-null it receives that pre-force capture, so the caller can
//     hand it to ZState_Restore afterwards. *s is not modified to the forced
//     values.
//   - Writes ONLY the fields that differ, through pipeL3Set.
//   - Emits one throttled receipt when something actually moved:
//       [ZState] force why=%s zen=%u zfunc=%u (was %u/%u)
void ZState_Force(ZState *s, DWORD zen, DWORD zfunc, const char *why);

// Restore every captured field (zen/zfunc/zwrite) through pipeL3Set.
// Null *s is a no-op. One throttled receipt, emitted only when the live
// device differed from the capture before the restore:
//   [ZState] restore why=%s zen=%u zfunc=%u zwrite=%u (was %u/%u/%u)
void ZState_Restore(const ZState *s, const char *why);

// Convenience wrappers.
//   ZState_ForceDepthTest: zen=TRUE,     zfunc=LESSEQUAL
//   ZState_DisableDepth:   zen=FALSE,    zfunc=ALWAYS
//   ZState_ForceZWrite:    zwrite=on, only on a diff, one throttled receipt
void ZState_ForceDepthTest(const char *why);
void ZState_DisableDepth(const char *why);
void ZState_ForceZWrite(BOOL on, const char *why);
