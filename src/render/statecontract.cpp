// statecontract.cpp - W1 render-state contract module.
//
// Backported from skygfx_plus_expIV src/render/statecontract.cpp (252 lines).
// See statecontract.h for the layer model and the state-profile ownership note.
//
// PORT ADAPTATIONS (all documented here, none change the public contract):
//   * d3d9device is NOT redeclared. Our skygfx.h includes rw/gta.h, which
//     declares it (src/rw/gta.h:283); the source declared it locally because
//     its skygfx.h did not pull gta.h.
//   * L3 writes go through pipeL3Set (pipelinecommon.cpp) instead of a direct
//     IDirect3DDevice9::SetRenderState. It is the same unconditional raw pin,
//     with the null-device guard built in.
//   * stateProfileApply is unchanged: it already calls pipeDeviceStateSet,
//     which IS our L1/L2/L3 chokepoint (pipelinecommon.cpp:1649).
//   * The MUTATING enter/exit helpers (pipeEnterAlphaMode, pipeEnterCullMode,
//     pipeExitAlphaMode, pipeExitCullMode, pipeForceAlphaBlock) are NOT used.
//     They canonicalise to the world baseline (SRCALPHA/INVSRCALPHA,
//     GREATEREQUAL@1, BACK cull), whereas a profile carries the exact target
//     block - SP_Multiply is ZERO/SRCCOLOR with Z on, SP_Cutout keeps the
//     alpha test ON, SP_FullscreenPass is Z off / ALWAYS / no cull. Applying
//     them would overwrite the profile they were called for.
//   * The two-layer park helpers (pipeRwParkSet / pipeL2ParkSet) are not
//     needed either: a restore writes the captured value to every layer and
//     then pins L3 unconditionally with pipeL3Set, which is exactly what the
//     park idiom protects against (a cache already holding the target while
//     the device drifted). The park helps only when no unconditional L3 write
//     follows, and here one always does.
//   * _rwD3D9RenderStateFlushCache (0x7FC200) IS called ONCE in stateTxnEnd
//     (stateTxnEnd itself lives in state_txn.cpp:202-289 since the TU split;
//     the flush is state_txn.cpp:223), after the whole L1/L2 restore loop
//     (state_txn.cpp:210-217) and before the L3 pin loop (state_txn.cpp:234)
//     and the CE-01 block Apply / device reads (state_txn.cpp:254-273). That
//     is the MirrorRestoreState3L order (mirrorPass.cpp:282-291): without the
//     flush, pending[] can still hold the restore value when the raw pin runs,
//     so the applied[] shadow and the device disagree and the next pre-draw
//     flush can push a stale value back over the pin. One flush for the whole
//     block (not per state) commits every pending[] entry in one call - the
//     old per-state flush at statecontract.cpp:313-327 (flush :322) no longer
//     exists; this TU has no flush call at all. It is not needed in
//     stateProfileApply, which goes through pipeDeviceStateSet and its own
//     layer ordering (pipelinecommon.cpp:1649-1671).
//   * postfx_utils.cpp / pipeBlendHasRwTwin: nothing dropped. This module
//     references neither - L1 capture uses the kScL1 table and
//     pipeDeviceStateSet maps the rw twin internally. (Our tree has no
//     pipeBlendHasRwTwin, and this port does not need one.)
//   * No SEH: the source has none; structure kept identical.
//
// SHADOW PHASE 2 (this port only, not in the source):
//   * ScState gains an extended block after SC_BASE_COUNT (stencil, shade
//     mode, texture raster, and the runtime-owned bias block appended at 30/31:
//     SC_DepthBias, SC_SlopeBias). kScD3D/kScL1 carry its column mapping,
//     exposed through stateD3D()/stateL1().
//   * StateTxn and the profile tables stay on the base block
//     ([0, SC_BASE_COUNT)) so Begin/End and every existing profile behave
//     exactly as before; the extended block is capture/restore only, driven
//     by shadowContract.cpp's local StencilBlock.
//   * stateTxnBeginCapture captures without applying a profile
//     (StateTxn::captureOnly). stateTxnBegin is capture + apply.
//
// SHADOW PHASE 2b (this lane):
//   * SP_ShadowVolume added (appended, ordinals stable). It owns extended
//     columns: the two-sided stencil encoding of gta-reversed
//     CStencilShadows::RenderStencilShadows (0x7113B0), which runs two draws
//     (cull front + STENCILZFAIL INCR, then cull back + STENCILZFAIL DECR). A
//     profile is one state block, so the two passes are encoded as one
//     two-sided stencil draw: cull NONE, INCR on the CW side, DECR on the CCW
//     side. Verified against the reversed source: D3D9 front is CW, so INCR
//     belongs on the primary (front) stencil states - the sides are not swapped
//     (the SP_ShadowVolume row comment carries the winding proof). Ownership is
//     opt-in per column (kScExtendedOwned), so the base
//     loop of stateProfileApply and every existing profile are unchanged.
//   * SP_ShadowDecal re-verified against the anchors; no column changed (see
//     the row comment).
//   * kScFallback removed (its only readers were always overwritten), and
//     StateTxn::l1Valid/l2Valid removed (derivable; see statecontract.h).
//     StateTxn::captureOnly is kept: it selects the receipt tag and is part
//     of the struct's contract.

#include "statecontract.h"
#include "state_internal.h"

// StateTxn::captured is one bit per base column; keep it a DWORD.
typedef char ScCapturedFitsInDword[(SC_BASE_COUNT <= 32) ? 1 : -1];

// The extended-column ownership masks (kScExtendedOwned in state_profiles.cpp,
// 1u << state) are DWORDs: SC_COUNT == 32 is the documented cap, and
// 1u << 31 is legal unsigned.
typedef char ScColumnsFitInOwnedMask[(SC_COUNT <= 32) ? 1 : -1];

// Column order == ScState. SC_BASE_COUNT is itself an enumerator (value 14),
// so index 14 is a hole in both tables and the extended block starts at
// SC_StencilEnable (15). The tables carry that hole; do not remove it or the
// named SC_StencilEnable..SC_ShadeMode lookups shift by one (the earlier
// packing placed D3DRS_STENCILENABLE at 14, so SC_StencilEnable resolved to
// D3DRS_STENCILFUNC and D3DRS_STENCILENABLE was never applied by any profile).
// The bias block (30 SC_DepthBias, 31 SC_SlopeBias) is appended after the
// texture raster column (29); 0..29 are unchanged.
const D3DRENDERSTATETYPE kScD3D[] = {
	D3DRS_ALPHABLENDENABLE,
	D3DRS_SRCBLEND,
	D3DRS_DESTBLEND,
	D3DRS_ZWRITEENABLE,
	D3DRS_ZENABLE,
	D3DRS_ZFUNC,
	D3DRS_ALPHAFUNC,
	D3DRS_ALPHAREF,
	D3DRS_ALPHATESTENABLE,
	D3DRS_BLENDOP,
	D3DRS_SEPARATEALPHABLENDENABLE,
	D3DRS_COLORWRITEENABLE,
	D3DRS_CULLMODE,
	D3DRS_FOGENABLE,
	// extended block (shadow phase 2): index 14 is SC_BASE_COUNT (no state)
	D3DRS_FORCE_DWORD,	// 14 SC_BASE_COUNT sentinel
	D3DRS_STENCILENABLE,
	D3DRS_STENCILFUNC,
	D3DRS_STENCILREF,
	D3DRS_STENCILMASK,
	D3DRS_STENCILWRITEMASK,
	D3DRS_STENCILFAIL,
	D3DRS_STENCILZFAIL,
	D3DRS_STENCILPASS,
	D3DRS_TWOSIDEDSTENCILMODE,
	D3DRS_CCW_STENCILFUNC,
	D3DRS_CCW_STENCILFAIL,
	D3DRS_CCW_STENCILZFAIL,
	D3DRS_CCW_STENCILPASS,
	D3DRS_SHADEMODE,
	D3DRS_FORCE_DWORD,	// 29 SC_TextureRaster: not a SetRenderState state
	D3DRS_DEPTHBIAS,	// 30 SC_DepthBias
	D3DRS_SLOPESCALEDEPTHBIAS	// 31 SC_SlopeBias
};
typedef char ScD3DMatchesColumns[(sizeof(kScD3D)/sizeof(kScD3D[0]) == SC_COUNT) ? 1 : -1];

const RwRenderState kScL1[] = {
	rwRENDERSTATEVERTEXALPHAENABLE,
	rwRENDERSTATESRCBLEND,
	rwRENDERSTATEDESTBLEND,
	rwRENDERSTATEZWRITEENABLE,
	rwRENDERSTATEZTESTENABLE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATEALPHATESTFUNCTION,
	rwRENDERSTATEALPHATESTFUNCTIONREF,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATECULLMODE,
	rwRENDERSTATEFOGENABLE,
	// extended block (shadow phase 2): same SC_BASE_COUNT hole at index 14
	rwRENDERSTATENARENDERSTATE,	// 14 SC_BASE_COUNT sentinel
	rwRENDERSTATESTENCILENABLE,
	rwRENDERSTATESTENCILFUNCTION,
	rwRENDERSTATESTENCILFUNCTIONREF,
	rwRENDERSTATESTENCILFUNCTIONMASK,
	rwRENDERSTATESTENCILFUNCTIONWRITEMASK,
	rwRENDERSTATESTENCILFAIL,
	rwRENDERSTATESTENCILZFAIL,
	rwRENDERSTATESTENCILPASS,
	rwRENDERSTATENARENDERSTATE,	// two-sided mode: raw D3D only
	rwRENDERSTATENARENDERSTATE,	// CCW func
	rwRENDERSTATENARENDERSTATE,	// CCW fail
	rwRENDERSTATENARENDERSTATE,	// CCW zfail
	rwRENDERSTATENARENDERSTATE,	// CCW pass
	rwRENDERSTATESHADEMODE,
	rwRENDERSTATETEXTURERASTER,	// 29 SC_TextureRaster
	rwRENDERSTATENARENDERSTATE,	// 30 SC_DepthBias: no rw bias twin
	rwRENDERSTATENARENDERSTATE	// 31 SC_SlopeBias: no rw bias twin
};
typedef char ScL1MatchesColumns[(sizeof(kScL1)/sizeof(kScL1[0]) == SC_COUNT) ? 1 : -1];

D3DRENDERSTATETYPE
stateD3D(ScState state)
{
	if(state < 0 || state >= SC_COUNT)
		return D3DRS_FORCE_DWORD;
	return kScD3D[state];
}

RwRenderState
stateL1(ScState state)
{
	if(state < 0 || state >= SC_COUNT)
		return rwRENDERSTATENARENDERSTATE;
	return kScL1[state];
}

// ============================================================
// CE-01 reset half - canonical reset after a device Reset / pipeline switch.
//
// OnDeviceReset releases default-pool resources and latches but never
// re-authors the canonical state, so the next frame starts from D3D's own
// defaults with a stale rw cache. This helper does that, reusing the existing
// owners instead of duplicating them:
//   (1) the canonical profile row, read column-by-column from kScProfile
//       (the table is the source - no local copy of the values),
//   (2) pipeApplyWorldBaseline, which owns the shared world columns and pins
//       all three layers,
// and emits ONE receipt for the whole reset.
// The profile runs first so the baseline (which deliberately omits the
// alpha-test function/reference) wins every column the two share.
// ============================================================
void
StateContract_CanonicalReset(const char *tag)
{
	// Null-device safe: the Reset teardown reaches this with the device gone.
	if(!d3d9device)
		return;
	// (1) Canonical profile row on all three layers. This is the base loop of
	//     stateProfileApply() without its own receipt, so a reset logs one
	//     line, not one per leg.
	for(int i = 0; i < SC_BASE_COUNT; i++)
		pipeDeviceStateSet(kScD3D[i], stateProfileValue(SP_Opaque, (ScState)i));
	// (2) World baseline: blend pair, depth block, vertex alpha off, cull BACK,
	//     colour write, alpha test off, separate alpha off - park-and-set on
	//     L1/L2 and pinned raw on L3, which is exactly what a post-Reset cache
	//     needs.
	pipeApplyWorldBaseline(tag);
	// (3) One receipt per reset. No capture was taken (a reset discards the old
	//     block rather than restoring it), so divergence is not measurable
	//     here; applied counts the base columns the two legs together cover.
	stateContractReceipt("state_canonical_reset", tag, SP_Opaque, NULL, SC_BASE_COUNT);
}

