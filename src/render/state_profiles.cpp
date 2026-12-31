#include "state_internal.h"

// Column order == ScState. Rows are positional and may stop early: C++ value-
// initialises the remaining columns to 0, and stateProfileValue() only reads an
// extended column when kScExtendedOwned says the profile owns it. Every source
// row is unchanged and owns the base block only.
// kScProfile is SP_COUNT x SC_COUNT = 14 x 32 = 448 DWORDs (1792 bytes). The
// bias columns appended after SC_TextureRaster (30 SC_DepthBias, 31
// SC_SlopeBias) are runtime-owned (kScRuntimeOwned): every row carries the
// default 0/0 (= +0.0f, D3D9's default = bias off), no row is ever written by
// stateProfileApply, and stateProfileValue() reports 0 for them. The static
// assert below pins the matrix dimensions.
static const DWORD kScProfile[SP_COUNT][SC_COUNT] = {
	// SP_Opaque
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_Cutout
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, TRUE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_Faded
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_AdditiveGlow
	{
		TRUE, D3DBLEND_ONE, D3DBLEND_ONE, FALSE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_ScreenCopy
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	// SP_FontHUD
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	// SP_MenuWorld
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_RadarAuthored
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	// SP_WaterDepth
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, TRUE
	},
	// SP_PedSkinOpaque
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, TRUE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_ShadowDecal - shadow composite, not a depth-tested decal.
	// Changed columns vs the previous pin (evidence: docs/reports/fusionfix-render-states.md
	// §3.9 "Shadow maps + shadow blit" and §7 C1; Render_States.txt slot indices;
	// stored-shadow block gta-reversed Shadows.cpp:770-777):
	//   SC_ZFunc        LESSEQUAL -> ALWAYS : shadowSmartBlit/shadblit pins ZFUNC=8
	//                   (slot 7) and stencilmask pins ZENABLE=1 ZWRITEENABLE=0 ZFUNC=8.
	//   SC_AlphaTestEnable TRUE -> FALSE    : every shadow blit pass pins AT=0 (slot 3).
	//   SC_AlphaRef     0 -> 1              : AT is off here; RAGE pins ALPHAREF=100
	//                   where it pins it (slot 8), and 1 is the SA no-op default (C1).
	//   SC_Cull         CCW -> NONE        : all 11 shadowSmartBlit passes pin CULLMODE=1
	//                   (slot 6, NONE); stored shadows also set CULLNONE.
	// Unchanged: blend SRCALPHA/INVSRCALPHA, ZWrite off, ZEnable on,
	// AlphaFunc GREATEREQUAL, ADD, color write ALL, fog off.
	// Re-verified (shadow phase 2b): CULL=NONE, ZFUNC=ALWAYS and AT=FALSE match
	// every anchor; no column changed. AlphaFunc/AlphaRef are inert while AT is
	// off (Rockstar pins ref 0, RAGE 100 where it pins it), so they are
	// unanchored, not wrong. No SP_ShadowDecalAlpha variant is needed: a black
	// source with SRCALPHA/INVSRCALPHA darkens the destination by exactly the
	// decal alpha, and the per-type overrides (ONE/ONE additive, ZERO/INVSRCCOLOR
	// oil) are set by the pass itself in SetRenderModeForShadowType.
	// Bias columns 30/31 (SC_DepthBias, SC_SlopeBias) are runtime-owned for this
	// row (kScRuntimeOwned): the row carries the default 0/0 (+0.0f, bias off)
	// and the value comes from stateProfileApplyOverride per shadow span.
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, TRUE,
		D3DCMP_ALWAYS, D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD,
		FALSE, D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	// SP_FullscreenPass
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	// SP_Multiply
	{
		TRUE, D3DBLEND_ZERO, D3DBLEND_SRCCOLOR, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	// SP_ShadowVolume - stencil volume, modelled on gta-reversed
	// CStencilShadows::RenderStencilShadows (0x7113B0, verified against
	// E:/SDKs/gta-reversed/source/game_sa/StencilShadows.cpp:132-200). The pass
	// runs two draws:
	//   A  cull rw FRONT + STENCILZFAIL INCR   (StencilShadows.cpp:155-158)
	//   B  cull rw BACK  + STENCILZFAIL DECR   (StencilShadows.cpp:160-163)
	// with stencil ALWAYS, masks -1, KEEP everywhere else, ztest on, zwrite off
	// and flat shading. A profile is ONE state block, so the two draws are
	// encoded as the equivalent single two-sided draw: cull NONE, INCR on the
	// CW side, DECR on the CCW side.
	//
	// Winding - why INCR is on the CW side and the sides are NOT swapped:
	//   s_cullMap (pipelinecommon.cpp:1500-1513) maps rw FRONT -> D3DCULL_CCW
	//   and rw BACK -> D3DCULL_CW, because rw front faces are CCW on screen
	//   (RW UG 7.2.4). D3DCULL_CCW discards CCW, so draw A keeps CW triangles -
	//   and D3D9 has a fixed convention with no front-face state: CW is the
	//   FRONT face. So A = front-facing (CW) = INCR, B = back-facing (CCW) =
	//   DECR. Two-sided stencil splits exactly that way: the primary
	//   D3DRS_STENCIL* block applies to front-facing triangles, D3DRS_CCW_
	//   STENCIL* to back-facing ones. Hence primary ZFAIL = INCR, CCW ZFAIL =
	//   DECR below. Swapping them would invert the volume.
	//   (RAGE's stencilVolumePoint pins cull CCW then NONE with ztest on /
	//   zwrite off, the same z-fail idiom.)
	// Base block - matched to the exe's own sequence, including colour write:
	//   The pass never writes COLORWRITEENABLE. RW 3.6 has no render state for
	//   it (kScL1[SC_ColorWrite] is rwRENDERSTATENARENDERSTATE), every write in
	//   0x7113B0-0x7116D8 is RwRenderStateSet through [RwEngineInstance+0x20],
	//   and CSprite2d::DrawRect (0x727B60) writes only TEXTURERASTER and
	//   VERTEXALPHAENABLE. So the mask composite at 0x71167F inherits the entry
	//   colour write, and it must be ON for the darkening to appear. Pinning
	//   ALL is the inherited-default case.
	//   The volume stays invisible with ALL because the exe's blend is
	//   VERTEXALPHAENABLE TRUE (0x71141B) with SRCBLEND ZERO (0x711428) and
	//   DESTBLEND ONE (0x711434): src*0 + dst*1 leaves the destination intact.
	//   Blend off would instead make the ALL volume draw paint over the scene.
	//   ZWRITE: the exe sets FALSE for the volume (0x7113DC) and FALSE again
	//   right before the composite (0x711565), so FALSE matches both draws.
	{
		// base block: blend on ZERO/ONE (exe volume setup), colour write ALL
		// (never written by the exe; the composite needs it), ztest on
		// (LESSEQUAL), zwrite off, AT off, no cull, fog off.
		// AlphaFunc/Ref are ALWAYS/0, not GREATEREQUAL/1: RW 3.6 derives
		// D3DRS_ALPHATESTENABLE from the cached alpha-test function on every
		// VERTEXALPHAENABLE write (exe 0x7FE0A0 writes D3DRS_ALPHATESTENABLE
		// = cached func != rwALPHATESTFUNCTIONALWAYS, flag written at
		// 0x7FE96D), so GREATEREQUAL would let the pass's VERTEXALPHA writes
		// re-enable alpha test after SC_AlphaTestEnable FALSE. ALWAYS makes
		// the RW coupling agree with AT off; the pair is inert while AT is off.
		TRUE, D3DBLEND_ZERO, D3DBLEND_ONE, FALSE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_ALWAYS, 0, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE,
		// extended block: the stencil half above. Column order == ScState,
		// and ScState has the SC_BASE_COUNT enumerator at index 14, so the
		// row carries that hole (unowned) and the stencil values sit at
		// indices 15..28 (SC_StencilEnable..SC_ShadeMode). Index 29
		// (SC_TextureRaster) is left unowned - it is restored with SetTexture,
		// not a render state.
		0,	// 14 SC_BASE_COUNT sentinel (not a column)
		TRUE, D3DCMP_ALWAYS, 0, 0xFFFFFFFF, 0xFFFFFFFF,
		D3DSTENCILOP_KEEP, D3DSTENCILOP_INCR, D3DSTENCILOP_KEEP,
		TRUE, D3DCMP_ALWAYS, D3DSTENCILOP_KEEP, D3DSTENCILOP_DECR,
		D3DSTENCILOP_KEEP, D3DSHADE_FLAT,
		0,	// 29 SC_TextureRaster (unowned)
		0,	// 30 SC_DepthBias: runtime-owned, default 0/0 (+0.0f)
		0	// 31 SC_SlopeBias: runtime-owned, default 0/0 (+0.0f)
	}
};
typedef char ScProfileMatchesColumns[
	(sizeof(kScProfile) == SP_COUNT * SC_COUNT * sizeof(DWORD)) ? 1 : -1];

// Which extended columns each profile owns, as a bitmask indexed by ScState.
// Zero for every pre-SP_ShadowVolume profile: stateProfileValue() keeps
// returning 0 for their tail and stateProfileApply()'s extended loop does
// nothing, so the base-only behaviour of every existing profile is unchanged.
#define SC_OWN(s) (1u << (s))
static const DWORD kScExtendedOwned[SP_COUNT] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,	// Opaque .. Multiply
	// SP_ShadowVolume
	SC_OWN(SC_StencilEnable) | SC_OWN(SC_StencilFunc) | SC_OWN(SC_StencilRef)
	| SC_OWN(SC_StencilMask) | SC_OWN(SC_StencilWriteMask)
	| SC_OWN(SC_StencilFail) | SC_OWN(SC_StencilZFail) | SC_OWN(SC_StencilPass)
	| SC_OWN(SC_StencilTwoSided) | SC_OWN(SC_StencilFuncCCW)
	| SC_OWN(SC_StencilFailCCW) | SC_OWN(SC_StencilZFailCCW)
	| SC_OWN(SC_StencilPassCCW) | SC_OWN(SC_ShadeMode)
};

// Which extended columns each profile owns at RUNTIME: the profile owns the
// column (so a per-pass override may target it) but the value is supplied per
// pass through stateProfileApplyOverride, never read from kScProfile. Kept
// DISJOINT from kScExtendedOwned on purpose: if these bits were in
// kScExtendedOwned, stateProfileApply would write the row default 0 into
// D3DRS_DEPTHBIAS/D3DRS_SLOPESCALEDEPTHBIAS on every shadow span even with
// shadowBiasModel=0, clobbering an inherited non-zero bias (model-off must stay
// byte-identical). stateProfileValue() therefore returns 0 for these columns
// (the model-off default); stateProfileTargetValue() returns the active
// override value when one is set.
static const DWORD kScRuntimeOwned[SP_COUNT] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0,	// Opaque .. PedSkinOpaque
	SC_OWN(SC_DepthBias) | SC_OWN(SC_SlopeBias),	// 10 SP_ShadowDecal
	0, 0,	// 11 FullscreenPass, 12 Multiply
	SC_OWN(SC_DepthBias) | SC_OWN(SC_SlopeBias)	// 13 SP_ShadowVolume
};
#undef SC_OWN

// Ownership masks are DWORDs: SC_COUNT == 32 is the documented cap and
// 1u << 31 is legal unsigned. The two masks must stay disjoint for every
// profile: a column owned in both would re-enable the stateProfileApply zero
// write. MSVC cannot read a const array element in an integral constant
// expression (C2131), so the check is a one-time runtime receipt (below)
// instead of a 14-line typedef; it runs once on the first profile apply /
// override apply.
typedef char ScOwnedFitsInDword[(SC_COUNT <= 32) ? 1 : -1];

static void
scOwnedOverlapCheck(void)
{
	static bool checked = false;
	if(checked)
		return;
	checked = true;
	DWORD overlap = 0;
	for(int p = 0; p < SP_COUNT; p++)
		overlap |= kScExtendedOwned[p] & kScRuntimeOwned[p];
	if(overlap && dbglog_first("state_owned_overlap"))
		dbglog("[state_owned] overlap=0x%08X (kScExtendedOwned & kScRuntimeOwned)",
		       (unsigned)overlap);
}

static const char *kScProfileName[SP_COUNT] = {
	"Opaque", "Cutout", "Faded", "AdditiveGlow", "ScreenCopy", "FontHUD",
	"MenuWorld", "RadarAuthored", "WaterDepth", "PedSkinOpaque", "ShadowDecal", "FullscreenPass", "Multiply",
	"ShadowVolume"
};

const char *
stateProfileName(StateProfile profile)
{
	if(profile < 0 || profile >= SP_COUNT)
		return "Invalid";
	return kScProfileName[profile];
}

DWORD
stateProfileValue(StateProfile profile, ScState state)
{
	if(profile < 0 || profile >= SP_COUNT || state < 0 || state >= SC_COUNT)
		return 0;
	// Extended columns are opt-in per profile (kScExtendedOwned); an unowned
	// column has no profile value even though the table cell is 0.
	if(state >= SC_BASE_COUNT && !(kScExtendedOwned[profile] & (1u << state)))
		return 0;
	return kScProfile[profile][state];
}

void
stateProfileApply(StateProfile profile, const char *producer)
{
	if(profile < 0 || profile >= SP_COUNT)
		return;
	scOwnedOverlapCheck();
	// pipeDeviceStateSet keeps L1/L2/L3 coherent on every transition
	// (pipelinecommon.cpp:1649-1671); the layer ordering of the L2 write and
	// the L3 pin is owned there, not here.
	for(int i = 0; i < SC_BASE_COUNT; i++)
		pipeDeviceStateSet(kScD3D[i], kScProfile[profile][i]);
	// Extended columns only where the profile owns them (SP_ShadowVolume).
	// TextureRaster has no D3D render state: it is a SetTexture column and is
	// restored by shadowContract's StencilBlock, so it is never applied here.
	for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
		if(!(kScExtendedOwned[profile] & (1u << i)))
			continue;
		if(kScD3D[i] == D3DRS_FORCE_DWORD)
			continue;
		pipeDeviceStateSet(kScD3D[i], kScProfile[profile][i]);
	}
	stateContractReceipt("state_apply", producer, profile, NULL, 1);
}

// ---------------------------------------------------------------------------
// Runtime-owned column overrides (SC_DepthBias / SC_SlopeBias)
// ---------------------------------------------------------------------------
// The bias columns are computed per pass (Shadows_ComputeBias) and cannot live
// in the const row. This surface applies them for a profile that owns them in
// kScRuntimeOwned and keeps the active target for drift/receipt readers.
// Render-thread only, plain statics (same rule as state_txn.cpp). One active
// override slot is enough: the shadow gate refuses nested spans, and the clear
// at span end stops a stale target leaking into the next span.
// Local declaration, same idiom as state_txn.cpp:6 / shadowContract.cpp:67.
// gta_sa 0x7FC200: commits the RW D3D9 driver's pending[] to the device.
void _rwD3D9RenderStateFlushCache(void);

static StateProfile s_overrideProfile = SP_COUNT;
static DWORD s_overrideValid = 0;
static DWORD s_overrideValue[SC_COUNT];

bool
stateProfileApplyOverride(StateProfile profile, const char *producer,
	const ScState *cols, const DWORD *values, int count)
{
	if(profile < 0 || profile >= SP_COUNT || !cols || !values || count <= 0)
		return false;
	scOwnedOverlapCheck();
	// Validate the whole column list before any write: a rejected column must
	// not leave the earlier ones half-applied.
	for(int k = 0; k < count; k++){
		const ScState col = cols[k];
		if(col < 0 || col >= SC_COUNT
		   || !(kScRuntimeOwned[profile] & (1u << col))
		   || stateD3D(col) == D3DRS_FORCE_DWORD){
			if(dbglog_first("state_override_reject"))
				dbglog("[state_override] reject producer=%s profile=%s col=%d (not runtime-owned)",
				       producer ? producer : "?", stateProfileName(profile), (int)col);
			return false;
		}
	}
	if(s_overrideProfile != profile){
		s_overrideProfile = profile;
		s_overrideValid = 0;
	}
	// Same order as the captured restore (StencilBlock / ShadowBias_ApplyValues):
	// L1 is skipped (kScL1 has no rw bias twin), L2 writes, one flush, then L3
	// raw pins. The explicit flush keeps the proven order of the existing
	// apply path rather than relying on pipeDeviceStateSet's "L3 pin always
	// follows" argument.
	for(int k = 0; k < count; k++)
		RwD3D9SetRenderState((RwUInt32)stateD3D(cols[k]), (RwUInt32)values[k]);
	_rwD3D9RenderStateFlushCache();
	int applied = 0;
	for(int k = 0; k < count; k++){
		pipeL3Set(stateD3D(cols[k]), values[k]);
		// Record the target only after its L3 write, so a faulted column has
		// no target (same "captured last" rule as state_txn.cpp).
		s_overrideValue[cols[k]] = values[k];
		s_overrideValid |= (1u << cols[k]);
		applied++;
	}
	if(dbglog_throttle("state_override")){
		const DWORD dbBits = (s_overrideProfile == profile
			&& (s_overrideValid & (1u << SC_DepthBias))) ? s_overrideValue[SC_DepthBias] : 0;
		const DWORD sbBits = (s_overrideProfile == profile
			&& (s_overrideValid & (1u << SC_SlopeBias))) ? s_overrideValue[SC_SlopeBias] : 0;
		dbglog("[state_override] producer=%s profile=%s dbKey=%u dbBits=0x%08X sbKey=%u sbBits=0x%08X n=%d",
		       producer ? producer : "?", stateProfileName(profile),
		       (unsigned)stateD3D(SC_DepthBias), (unsigned)dbBits,
		       (unsigned)stateD3D(SC_SlopeBias), (unsigned)sbBits, applied);
	}
	return applied == count;
}

void
stateProfileClearOverride(StateProfile profile)
{
	if(profile < 0 || profile >= SP_COUNT)
		return;
	if(s_overrideProfile == profile){
		s_overrideValid = 0;
		s_overrideProfile = SP_COUNT;
	}
}

DWORD
stateProfileTargetValue(StateProfile profile, ScState state)
{
	if(profile < 0 || profile >= SP_COUNT || state < 0 || state >= SC_COUNT)
		return 0;
	if(state >= SC_BASE_COUNT && (kScRuntimeOwned[profile] & (1u << state))){
		if(s_overrideProfile == profile && (s_overrideValid & (1u << state)))
			return s_overrideValue[state];
		// Runtime-owned column with no active override: the row default is 0.
		return 0;
	}
	return stateProfileValue(profile, state);
}

bool
stateProfileTargetValid(StateProfile profile, ScState state)
{
	if(profile < 0 || profile >= SP_COUNT || state < 0 || state >= SC_COUNT)
		return false;
	if(state >= SC_BASE_COUNT && (kScRuntimeOwned[profile] & (1u << state)))
		return s_overrideProfile == profile && (s_overrideValid & (1u << state)) != 0;
	return true;
}

// Shadow profile surface (see ShadowProfileId in statecontract.h). Positional,
// same order as the enum; the rows themselves stay in kScProfile above.
static const StateProfile kShadowProfile[SPID_COUNT] = {
	SP_ShadowDecal,
	SP_ShadowVolume
};

const StateProfile *
StateContract_ShadowProfile(int which)
{
	if(which < 0 || which >= SPID_COUNT)
		return NULL;
	return &kShadowProfile[which];
}

void
StateContract_ApplyShadowProfile(int which, const char *tag)
{
	const StateProfile *profile = StateContract_ShadowProfile(which);
	if(!profile)
		return;
	// The txn path is stateTxnBegin (capture + apply) followed by stateTxnEnd
	// (restore). One call cannot hand the captured block back, so this is
	// exactly the apply leg stateTxnBegin runs after its capture, tagged.
	// A caller that needs capture + restore uses the txn API with the profile
	// from StateContract_ShadowProfile().
	stateProfileApply(*profile, tag ? tag : "shadow_profile");
}

