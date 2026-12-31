// shadowContract.cpp - W1 shadow render-state contract.
//
// Gives shadowContractEnable a consumer: a StateTxn span around the game's
// CShadows passes, plus a local extended-block save/restore for the stencil
// pass that StateTxn cannot see. See shadowContract.h for the API and
// statecontract.h for the L1/L2/L3 layer model.
//
// The phase-1 passes are alpha-blended shadow composites (z-test on, z-write
// off), which is exactly SP_ShadowDecal: blend SRCALPHA/INVSRCALPHA, ZWRITE
// off, ZENABLE on, ZFUNC ALWAYS, ALPHATEST off (ref 1), afunc GREATEREQUAL,
// NONE cull, fog off. The profile only canonicalises what the pass inherits;
// whatever the pass sets internally still wins, and stateTxnEnd restores the
// pre-pass block afterwards.
//
// HOOK MAP (read from gta_sa.exe 1.0 US, base 0x400000):
//   0x708300:            CShadows::RenderStaticShadows, hooked at its ENTRY
//                        (byte-verified prologue trampoline)
//   0x53E0C3 / 0x53DDE4: E8 -> 0x708300  static callers, DIAGNOSTIC only
//   0x53E0C8 / 0x53DDF2: E8 -> 0x70A960  stored callers, intercepted
//   0x53E0BE:            E8 -> 0x707F40  dispatch, NOT hooked
//   0x7113B0:            stencil pass, hooked via trampoline
//
// The static pass is hooked once at the callee, not at its call sites: on this
// install 0x53E0C3 already reads E8->SilentPatchSA.asi+0xDD00 (image base
// 10000000, RVA 0xDD00) while the exe file still holds E8->0x708300, and that
// wrapper eventually calls the original entry. One entry hook therefore covers
// both callers, including the redirected one. The four call sites are still
// checked and logged (OK / RUNTIME-REDIRECT / MISMATCH), but a static site is
// never patched: a mismatched site stays byte-identical.
//
// InterceptCall cannot hook the entry: it only rewrites the rel32 of an
// existing E8/E9 branch (MemoryMgr.h HookVerifySite), and 0x708300 starts with
// A1 (mov eax, ds:[0xC97B24]). The entry hook is the same prologue-trampoline
// pattern as the stencil pass below. The stored sites still use InterceptCall,
// which is SILENT on a bad site, so each is verified first.
//
// A mismatch log names BOTH sides so it can be diagnosed without a debugger:
// the exe-file baseline (ShadowContract_OnDiskCall: same build or not) and the
// loaded module that owns the runtime target (ShadowContract_DescribeTarget).
// RUNTIME-REDIRECT means the file still holds the expected E8 and another
// module redirected it first; MISMATCH means the file itself differs (another
// exe build). Hook owner means "do not double-hook": a target inside a loaded
// module is never patched, only reported.
//
// HOOK CHAIN: every site this file touches logs one [HookChain] receipt at
// install time (site, expected, runtime target, owner module+RVA, callthrough)
// so the wrap order of every mod on the site is in the log before anything can
// crash. InterceptCall saves the CURRENT target into s_origStored /
// s_origDrawRect and the hook calls that saved pointer, so a site another mod
// already wrapped would be chained, never bypassed - and the byte check in
// front of it refuses to patch a site whose target is not the expected one.
// The two entry hooks (0x708300, 0x7113B0) are trampolines and do not call a
// previous entry hook by construction; they are only installed while the entry
// still holds vanilla bytes, so a foreign entry hook is never bypassed either
// (it makes the prologue check fail and the hook is skipped, vanilla path
// kept).

#include "shadowContract.h"
#include "shadows.h"
#include <excpt.h>
#include <string.h>

// Not carried by a header in this tree (same local-declaration idiom as
// statecontract.cpp:81 and mirrorPass.cpp). gta_sa 0x7FC200: commits the RW
// D3D9 driver's pending[] to the device, applied[]-gated. Needed between the L2
// restore write and the raw L3 pin, exactly as stateTxnEnd does it.
void _rwD3D9RenderStateFlushCache(void);

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.4, W9/W11/W12):
// skip every StateTxn capture/apply/restore, SP_ShadowDecal/SP_ShadowVolume
// profile apply and the static exit re-assert; every pass runs vanilla-plain.
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

// Pass continuations. s_origStatic is the continuation of a static CALL-SITE
// intercept (none are installed today: the static sites are diagnostics only);
// s_staticTramp is the entry trampoline of 0x708300 (it replays the copied
// prologue and jumps back into the function). s_origStored is the original
// target InterceptCall extracted from the stored call sites. Keeping the two
// static pointers apart is what makes a site hook + entry hook safe: the site
// hook calls 0x708300, which enters the entry hook, whose depth guard refuses
// the nested span and continues through s_staticTramp - never back into the
// site hook.
static void (*s_origStatic)(void) = NULL;
static void (*s_staticTramp)(void) = NULL;
static void (*s_origStored)(void) = NULL;
static bool s_staticEntryHooked = false;

// [HookChain] receipt helpers, defined with the install code below but used by
// the entry-hook installers above it.
static void ShadowContract_LogChain(DWORD site, DWORD expected, DWORD found, const char *callthrough);
static DWORD ShadowContract_RuntimeBranch(DWORD site);

// Re-entrancy depth, shared by every hook (static callee, stored sites,
// stencil pass). A nested entry - a call-site hook calling the hooked callee,
// or a stored pass calling the static pass - is refused by
// ShadowContract_EnterGate and runs plain, so the contract is applied once.
static int s_depth = 0;

// Self-enable (shadowContract.h). main.cpp arms this when shadowContractEnable
// is ABSENT from the INI; an explicit 0 is never overridden. The contract is
// enabled for the session only after BOTH the install verification (static
// callee hooked, both stored sites intercepted, stencil prologue hooked) and
// the first-use depth-stencil probe (a stencil format is bound) succeed.
// s_sessionEnable caches the decision: -1 = not decided, 0 = declined,
// 1 = enabled.
static bool s_autoEnable = false;
static bool s_installVerified = false;
static int s_sessionEnable = -1;

// Retry gate for the first-use probe: at most one GetDepthStencilSurface per
// second while the decision is pending (no device yet / no depth-stencil).
static DWORD s_lastProbeMs = 0;
static bool s_probeTried = false;

// One-per-second gate for the stencil-span probe receipt.
static DWORD s_lastReceiptMs = 0;
static bool s_receiptTried = false;

void
ShadowContract_SetAutoEnable(bool enable)
{
	s_autoEnable = enable;
}

// ---------------------------------------------------------------------------
// Extended block: stencil + shade mode + texture raster (+ bias when model on)
// ---------------------------------------------------------------------------
// ScState names these columns (SC_BASE_COUNT..SC_COUNT) but StateTxn does not
// carry them: the txn stays on the base block so every profile is unchanged.
// This local POD is the save/restore for the tail.
//
// All THREE layers are captured and restored, in the tree's doctrine order
// (L1 -> L2 -> flush -> L3, the same order stateTxnEnd uses). The pass writes
// through RwRenderStateSet only (L1), but its Im3D draws go through the RW
// pipeline, and pre-existing drift can leave the driver cache (L2) and the raw
// device (L3) on different values when the pass starts; a restore that
// replays one value across the layers would destroy that split instead of
// putting it back. The rw stencil twins are partial (two-sided/CCW
// ops have none) and the rw function enum is offset from the D3D compare enum,
// so each layer is captured from its own domain. SC_TextureRaster is not a
// render state at all: it is restored with SetTexture(0, saved).
//
// Q53 mask: the block captures and restores ONLY the columns its mask names
// (block.mask, one bit per ScState column, set per column after that column is
// fully captured - same "captured last" rule as state_txn.cpp). The volume
// span captures kExtMaskBase (15..29) and, when shadowBiasModel=1, adds the
// runtime-owned bias columns 30/31 (kExtMaskBias); the decal span uses
// kExtMaskBias only when the model is on and has no extended block at all
// model-off. This is also what keeps a masked-out column from being restored
// as the save memset's zero (every restore loop gates on block.mask).
struct StencilBlock
{
	DWORD mask;		// bit i: column i is captured/restorable
	DWORD l1[SC_COUNT];	// rw cache, only where a twin exists
	DWORD l2[SC_COUNT];	// RW D3D9 driver cache
	DWORD l3[SC_COUNT];	// raw device value
	bool l3Valid[SC_COUNT];	// GetRenderState succeeded
	IDirect3DBaseTexture9 *texture;
	bool textureValid;
};

enum StencilDir { StencilSave, StencilRestore };

// Column masks (Q53). kExtMaskBase = bits 15..29 (SC_StencilEnable ..
// SC_TextureRaster): the set the volume span captured before the bias columns
// existed. kExtMaskBias = bits 30/31 (SC_DepthBias / SC_SlopeBias,
// kScRuntimeOwned for the two shadow profiles). Product terms fit a DWORD
// (SC_COUNT <= 32 is the documented column cap).
static const DWORD kExtMaskBase =
	((1u << (SC_TextureRaster + 1)) - 1u) & ~((1u << SC_StencilEnable) - 1u);
static const DWORD kExtMaskBias = (1u << SC_DepthBias) | (1u << SC_SlopeBias);
static const int kSvExtBitDepthBias = SC_DepthBias - SC_BASE_COUNT;	// 16 ("dbi")
static const int kSvExtBitSlopeBias = SC_SlopeBias - SC_BASE_COUNT;	// 17 ("sbi")
typedef char SvExtMasksFitInDword[
	(SC_COUNT <= 32 && SC_TextureRaster + 1 <= 32) ? 1 : -1];

// One column walk for both directions so save and restore cannot drift.
// l3 is seeded from the RW driver value and overwritten by the device value
// when GetRenderState succeeds, so a failed device read still restores the
// best known value. Save captures only `mask` columns; restore replays only
// block.mask columns (a faulted save leaves the unfinished column's bit clear).
static void
StencilBlock_Transfer(StencilBlock &block, StencilDir dir, DWORD mask)
{
	IDirect3DDevice9 *dev = d3d9device;

	if(dir == StencilSave){
		memset(&block, 0, sizeof(block));
	}

	if(dir == StencilRestore){
		const DWORD m = block.mask;
		if(m == 0)
			return;	// nothing captured (fault before first column / empty mask)
		// L1: rw cache, only for columns that have a twin.
		for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
			if(!(m & (1u << i)))
				continue;
			const RwRenderState rw = stateL1((ScState)i);
			if(rw != rwRENDERSTATENARENDERSTATE)
				RwRenderStateSet(rw, (void*)block.l1[i]);
		}
		// L2: RW D3D9 driver cache.
		for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
			if(!(m & (1u << i)))
				continue;
			const D3DRENDERSTATETYPE d3d = stateD3D((ScState)i);
			if(d3d != D3DRS_FORCE_DWORD)
				RwD3D9SetRenderState((RwUInt32)d3d, block.l2[i]);
		}
		// MirrorRestoreState3L order: commit L2 pending[] BEFORE the raw pin.
		_rwD3D9RenderStateFlushCache();
		// L3: unconditional raw pin (null-device guarded).
		for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
			if(!(m & (1u << i)))
				continue;
			const D3DRENDERSTATETYPE d3d = stateD3D((ScState)i);
			if(d3d != D3DRS_FORCE_DWORD && block.l3Valid[i])
				pipeL3Set(d3d, block.l3[i]);
		}
		if(dev && (m & (1u << SC_TextureRaster)) && block.textureValid)
			dev->SetTexture(0, block.texture);
		return;
	}

	for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
		if(!(mask & (1u << i)))
			continue;
		const RwRenderState rw = stateL1((ScState)i);
		const D3DRENDERSTATETYPE d3d = stateD3D((ScState)i);

		if(rw != rwRENDERSTATENARENDERSTATE){
			RwUInt32 v = 0;
			RwRenderStateGet(rw, &v);
			block.l1[i] = (DWORD)v;
		}
		if(d3d == D3DRS_FORCE_DWORD){
			// SC_TextureRaster: SetTexture, not SetRenderState. Its L1 twin
			// was captured above; the texture itself is captured after the loop.
			block.mask |= (1u << i);
			continue;
		}
		RwUInt32 v = 0;
		RwD3D9GetRenderState((RwUInt32)d3d, &v);
		block.l2[i] = (DWORD)v;
		block.l3[i] = (DWORD)v;
		if(dev){
			DWORD dv = 0;
			if(SUCCEEDED(dev->GetRenderState(d3d, &dv))){
				block.l3[i] = dv;
				block.l3Valid[i] = true;
			}
		}
		// Column complete: only now is it restorable.
		block.mask |= (1u << i);
	}

	if(dev && (mask & (1u << SC_TextureRaster))
	   && SUCCEEDED(dev->GetTexture(0, &block.texture)))
		block.textureValid = true;
}

// GetTexture takes a reference; SetTexture does not consume it. The captured
// texture is therefore released after it has been re-bound (StencilRestore),
// never by StencilBlock_Transfer itself, so a restore that faults before the
// SetTexture still reaches this release from ShadowContract_Restore.
static void
StencilBlock_Release(StencilBlock &block)
{
	if(block.texture)
		block.texture->Release();
	block.texture = NULL;
	block.textureValid = false;
}

// ---------------------------------------------------------------------------
// Runtime bias model states (docs/reports/shadow-bias-model.md §3.3-§3.4)
// ---------------------------------------------------------------------------
// The two bias columns are runtime-owned contract columns: SC_DepthBias (30)
// and SC_SlopeBias (31), mapped through kScD3D in statecontract.cpp to
// D3DRS_DEPTHBIAS / D3DRS_SLOPESCALEDEPTHBIAS. Values are float bit patterns in
// units of r (the depth-buffer LSB: 2^-24 on D24S8, 2^-16 on D16); the driver
// applies r, so the values from Shadows_ComputeBias() are already LSB counts.
//
// Q53: the old ShadowBiasBlock and its direct bias-state reads/writes are
// gone. The apply goes through the statecontract override API
// (stateProfileApplyOverride: L2 RwD3D9SetRenderState per kScD3D[col], one
// flush, L3 pipeL3Set per kScD3D[col], target recorded after each L3 write)
// and the save/restore is the masked extended block (StencilBlock,
// kExtMaskBias), which also keys every L2/L3 access on stateD3D(col) = kScD3D.
// No raw bias state id is read or written in this file.
//
// Default-off: with shadowBiasModel=0 no bias column is captured, written,
// restored or targeted and no [state_override] receipt is issued (the volume
// span's extended mask excludes 30/31, the decal span has no extended block),
// so the contract span is bit-identical to today apart from the read-only
// dbi/sbi columns in the [SV-*] receipts.
static inline DWORD
ShadowBias_FloatBits(float f)
{
	DWORD d = 0;
	memcpy(&d, &f, sizeof(d));
	return d;
}

// Computes the model values and applies the two runtime-owned bias columns for
// `profile` through the contract override API. Model off (or the model
// reporting enabled=0) returns before any contract call: no [state_override],
// no device write. The SEH guard keeps the old containment - a fault is logged
// once and the span continues with the model skipped for this pass.
static bool
ShadowContract_ApplyBias(const char *span, StateProfile profile)
{
	if(!Shadows_BiasModelEnabled())
		return false;
	bool ok = false;
	__try{
		ShadowBiasValues v;
		Shadows_ComputeBias(&v);
		if(v.enabled){
			const ScState cols[2] = { SC_DepthBias, SC_SlopeBias };
			const DWORD vals[2] = {
				ShadowBias_FloatBits(v.depthBiasLSB),
				ShadowBias_FloatBits(v.slopeBias)
			};
			ok = stateProfileApplyOverride(profile, span, cols, vals, 2);
			// The float-domain receipts stay the same [ShadowBias] lines.
			Shadows_BiasReceipt(span, &v);
			Shadows_BiasAppliedReceipt(span, &v);
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowbias_apply_fault"))
			Shadows_Receiptf(NULL,
				"[ShadowBias] apply raised (span=%s) - model skipped for this span",
				span ? span : "?");
		ok = false;
	}
	return ok;
}

// ---------------------------------------------------------------------------
// Depth-stencil probe + drift summary
// ---------------------------------------------------------------------------
// Stencil bits of a depth-stencil format (0 = no stencil).
static int
ShadowContract_StencilBits(D3DFORMAT format)
{
	switch(format){
	case D3DFMT_D15S1:	return 1;
	case D3DFMT_D24S8:	return 8;
	case D3DFMT_D24X4S4:	return 4;
	case D3DFMT_D24FS8:	return 8;
	default:		return 0;
	}
}

// Queries the bound depth-stencil once. Returns -1 when there is no device or
// no depth-stencil surface (the caller retries later), else the stencil bit
// count (0 = a depth-stencil is bound but it has no stencil). surfaceOut is an
// identity value for a receipt only: the device keeps its own reference, so the
// address stays meaningful; the extra reference from GetDepthStencilSurface is
// released here.
static int
ShadowContract_DepthStencilProbe(IDirect3DDevice9 *dev, void **surfaceOut, DWORD *formatOut)
{
	if(surfaceOut)
		*surfaceOut = NULL;
	if(formatOut)
		*formatOut = 0;
	if(!dev)
		return -1;

	IDirect3DSurface9 *surface = NULL;
	if(FAILED(dev->GetDepthStencilSurface(&surface)) || !surface)
		return -1;

	int bits = 0;
	D3DSURFACE_DESC desc;
	if(SUCCEEDED(surface->GetDesc(&desc))){
		if(surfaceOut)
			*surfaceOut = (void *)surface;
		if(formatOut)
			*formatOut = (DWORD)desc.Format;
		bits = ShadowContract_StencilBits(desc.Format);
	}
	surface->Release();
	return bits;
}

// The runtime gate for both hooked paths. shadowContractEnable=1 is the
// explicit path. The auto path needs an armed, verified install and a
// stencil-capable depth-stencil, probed at first use (never at install: the
// device may not exist then). The probe is retried at most once a second until
// it can decide, and the decision is logged exactly once.
//
// The explicit key check MUST agree with the install gate (keyOn): the install
// already accepts shadowContractEnable=1 as the alias of Contract mode, but
// the facade resolver only folds that key into shadowMode when [Shadows]
// shadowMode is ABSENT from the INI (main_config.cpp compat fold). The live
// INI persists `[Shadows] shadowMode = 1` next to the legacy key, so setting
// shadowContractEnable=1 installs the hooks and then the resolved mode stays
// LEGACY (active=0): every pass was refused ([SV-IN] cfg=1 active=0 entered=0,
// next-lanes row 11) and SP_ShadowVolume could never be applied. An explicit
// shadowContractEnable=1 therefore enters here too; default 0 is unchanged.
static bool
ShadowContract_SessionEnabled(void)
{
	if(Shadows_ContractActive())
		return true;
	if(Shadows_ConfigContractEnable() == 1)
		return true;
	if(!s_autoEnable || !s_installVerified)
		return false;
	if(s_sessionEnable >= 0)
		return s_sessionEnable != 0;

	const DWORD now = GetTickCount();
	if(s_probeTried && (DWORD)(now - s_lastProbeMs) < 1000)
		return false;
	s_probeTried = true;
	s_lastProbeMs = now;

	void *surface = NULL;
	DWORD format = 0;
	const int bits = ShadowContract_DepthStencilProbe(d3d9device, &surface, &format);
	if(bits < 0)
		return false;	// no device / no depth-stencil yet: retry later

	s_sessionEnable = (bits > 0) ? 1 : 0;
	if(s_sessionEnable){
		Shadows_Receiptf(NULL, "[ShadowContract] auto-enable: INI key absent, install verified "
		       "(static callee + stored sites + stencil prologue), depth-stencil %p fmt=0x%X "
		       "stencilBits=%d - contract ENABLED for this session",
		       surface, (unsigned)format, bits);
	}else{
		Shadows_Receiptf(NULL, "[ShadowContract] auto-enable DECLINED: depth-stencil %p fmt=0x%X "
		       "has no stencil bits - contract stays pass-through",
		       surface, (unsigned)format);
	}
	return s_sessionEnable != 0;
}

// Names the runtime-owned bias columns when their extDrift bit is set (bit 16 =
// SC_DepthBias "dbi", bit 17 = SC_SlopeBias "sbi"; bit index is column -
// SC_BASE_COUNT). Empty when neither bit is set, so model-off receipts stay
// byte-identical.
static const char *
SvExtDriftBiasNames(DWORD ext)
{
	const bool dbi = (ext & (1u << kSvExtBitDepthBias)) != 0;
	const bool sbi = (ext & (1u << kSvExtBitSlopeBias)) != 0;
	if(dbi && sbi)
		return " dbi,sbi";
	if(dbi)
		return " dbi";
	if(sbi)
		return " sbi";
	return "";
}

// One-per-second probe receipt for the stencil span: the bound depth-stencil
// (identity pointer, format, stencil bits), the L2-vs-L3 drift mask of both
// blocks (base = StateTxn, extended = StencilBlock) and the blend columns at
// span entry (M4: SRCBLEND/DESTBLEND/BLENDOP, the runbook's RC-1 split between
// the depth and opaque-composite classes). Bit i is column i of that
// block; a column only contributes when its device read succeeded, so a failed
// Get is not reported as drift. With shadowBiasModel=1 the extended block also
// captured the bias columns 30/31, so extDrift bits 16/17 (named dbi/sbi by the
// receipt suffix) appear only then. Private 1 s gate (the shared
// dbglog_throttle ring is 2 s and hash-shared with other tags).
static void
ShadowContract_ProbeReceipt(const StateTxn &txn, const StencilBlock &block)
{
	const DWORD now = GetTickCount();
	if(s_receiptTried && (DWORD)(now - s_lastReceiptMs) < 1000)
		return;
	s_receiptTried = true;
	s_lastReceiptMs = now;

	DWORD baseDrift = 0;
	for(int i = 0; i < SC_BASE_COUNT; i++){
		if(txn.l3Valid[i] && txn.l2[i] != txn.l3[i])
			baseDrift |= (1u << i);
	}
	DWORD extDrift = 0;
	for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
		if(block.l3Valid[i] && block.l2[i] != block.l3[i])
			extDrift |= (1u << (i - SC_BASE_COUNT));
	}

	void *surface = NULL;
	DWORD format = 0;
	const int bits = ShadowContract_DepthStencilProbe(d3d9device, &surface, &format);

	// Blend columns at span entry (runbook RC-1 / shad-A4 §6.1): the probe
	// already reports the stencil/depth drift; SRCBLEND/DESTBLEND/BLENDOP
	// separate the opaque-composite class from the depth class. Read from the
	// captured L3 (the device, the only layer a foreign writer can move); a
	// failed Get prints "?" instead of a fake zero.
	char blend[96];
	if(txn.l3Valid[SC_BlendEnable] && txn.l3Valid[SC_SrcBlend]
	   && txn.l3Valid[SC_DestBlend] && txn.l3Valid[SC_BlendOp])
		snprintf(blend, sizeof(blend), "en=%u src=%u dst=%u op=%u",
			(unsigned)txn.l3[SC_BlendEnable], (unsigned)txn.l3[SC_SrcBlend],
			(unsigned)txn.l3[SC_DestBlend], (unsigned)txn.l3[SC_BlendOp]);
	else
		snprintf(blend, sizeof(blend), "?");

	Shadows_NoteDrift(baseDrift | extDrift);
	Shadows_Receiptf(NULL, "[ShadowContract] probe stencilDS=%p fmt=0x%X stencilBits=%d "
	       "baseDrift=0x%04X extDrift=0x%04X%s blend %s",
	       surface, (unsigned)format, bits,
	       (unsigned)baseDrift, (unsigned)extDrift, SvExtDriftBiasNames(extDrift), blend);
}

// ---------------------------------------------------------------------------
// Contract span
// ---------------------------------------------------------------------------
// Shared entry bookkeeping for every hooked path (static entry, stored sites,
// stencil pass). Returns false when the pass must run plain: a nested shadow
// pass (the outer txn already owns the state - this is what stops a call-site
// hook and the 0x708300 entry hook from double-applying) or the runtime toggle
// is off. On true the caller owns exactly one s_depth-- in its termination
// block.
//
// The gate's inputs are reported to the caller (depth BEFORE the check, the
// session decision) so a receipt can attribute a refused pass instead of
// guessing. Both out parameters are optional.
static bool
ShadowContract_EnterGate(int *depthOut, int *sessionOut)
{
	const int depth = s_depth;
	const bool session = ShadowContract_SessionEnabled();
	if(depthOut)
		*depthOut = depth;
	if(sessionOut)
		*sessionOut = session ? 1 : 0;
	if(depth > 0 || !session)
		return false;
	s_depth++;
	return true;
}

static bool
ShadowContract_Enter(void)
{
	return ShadowContract_EnterGate(NULL, NULL);
}

// Restores the extended block (when one was saved) and then the txn.
// statecontract has no SEH of its own and MSVC forbids a nested __except in a
// __finally (C2702), so both restores are guarded here. They are sequential,
// not nested: a stencil fault still restores the txn. A fault must never
// escape the termination block and mask the pass's own exception. With Q53 the
// block can carry the runtime-owned bias columns (kExtMaskBias) too; the
// caller clears the override target after this returns on every path.
static void
ShadowContract_Restore(StateTxn &txn, const char *tag, StencilBlock *block)
{
	__try{
		if(block)
			StencilBlock_Transfer(*block, StencilRestore, block->mask);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowcontract_stencil_restore_fault"))
			Shadows_Receiptf(NULL,
				"[ShadowContract] stencil restore raised (tag=%s) - render state may be dirty",
				tag ? tag : "?");
		Shadows_NoteFault(SHADOW_FAULT_STENCIL_RESTORE);
	}
	// The reference from GetTexture is dropped on every path - restored,
	// faulted or never captured - so no stencil pass can leak a texture ref.
	if(block){
		__try{
			StencilBlock_Release(*block);
		}__except(EXCEPTION_EXECUTE_HANDLER){
			if(dbglog_first("shadowcontract_stencil_release_fault"))
				Shadows_Receiptf(NULL, "[ShadowContract] stencil texture release raised (tag=%s)",
					tag ? tag : "?");
			Shadows_NoteFault(SHADOW_FAULT_STENCIL_RESTORE);
		}
	}
	__try{
		stateTxnEnd(txn);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowcontract_restore_fault"))
			Shadows_Receiptf(NULL,
				"[ShadowContract] restore raised (tag=%s) - render state may be dirty",
				tag ? tag : "?");
		Shadows_NoteFault(SHADOW_FAULT_RESTORE);
	}
}

// CShadows::RenderStaticShadows deliberately leaves VERTEXALPHAENABLE FALSE
// and ZWRITEENABLE TRUE on exit (gta-reversed Shadows.cpp:644-645). The txn
// restores the PRE-pass block instead, which diverges from vanilla whenever
// those values differed on entry. Re-assert the two anchored columns through
// the chokepoint after the restore so the caller sees vanilla's exit state.
//
// The stored pass also has explicit exit writes, but it early-outs before them
// when nothing is queued (Shadows.cpp:760-762); pinning them unconditionally
// would then CREATE the divergence instead of removing it, so it keeps the
// plain pre-pass restore.
static void
ShadowStatic_ExitState(void)
{
	if(lf_win())
		return;	// W11: vanilla's own exit re-assert stands
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, FALSE);	// rwRENDERSTATEVERTEXALPHAENABLE
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, TRUE);
}

// Runs an exit-state re-assert under SEH. It is called from a __finally,
// where a nested __except is illegal (C2702), so the guard has to live in its
// own function.
static void
ShadowContract_ApplyExitState(const char *tag, void (*exitState)(void))
{
	if(!exitState)
		return;
	__try{
		exitState();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowcontract_exitstate_fault"))
			Shadows_Receiptf(NULL, "[ShadowContract] exit-state re-assert raised (tag=%s)",
				tag ? tag : "?");
		Shadows_NoteFault(SHADOW_FAULT_RESTORE);
	}
}

// ---------------------------------------------------------------------------
// Entry-drift readback
// ---------------------------------------------------------------------------
// A profile apply goes through pipeDeviceStateSet (L1 + L2 + L3), but only the
// device readback proves what L3 actually holds: a foreign raw writer can move
// IDirect3DDevice9 state while both caches keep the profile values, and the
// applied[]-gated flush then never repairs it (the [ShadowState] drift
// signature: ZWRITE dev=0 while rw/drv=1 at shadow-pass entry).
//
// The depth columns are exactly the ones that silently clip a stencil volume
// (z-fail counts back faces that FAIL the depth test), so ZWRITE/ZFUNC/ZENABLE
// are read back and compared with the profile target, and blend enable with
// them (the volume draws assume it is off). One GetRenderState per column is
// cheap enough to run every span. On divergence the target is re-pinned through
// pipeL3Set - the unconditional raw pin, which also bumps the epoch so every
// stale L3 proof is invalidated. The repair always runs; only the receipt is
// throttled, so a persistent drift cannot flood the log.
static void
ShadowContract_EntryDriftCheck(StateProfile profile)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	static const ScState checked[] = {
		SC_ZWrite, SC_ZFunc, SC_ZEnable, SC_BlendEnable,
	};
	const bool log = dbglog_throttle("shadowcontract_entry_drift");
	for(int i = 0; i < (int)(sizeof(checked) / sizeof(checked[0])); i++){
		const ScState col = checked[i];
		const D3DRENDERSTATETYPE d3d = stateD3D(col);
		if(d3d == D3DRS_FORCE_DWORD)
			continue;
		const DWORD want = stateProfileValue(profile, col);
		DWORD have = 0;
		if(FAILED(dev->GetRenderState(d3d, &have)) || have == want)
			continue;
		pipeL3Set(d3d, want);
		if(log)
			Shadows_Receiptf(NULL, "[ShadowContract] entry drift re-applied state=0x%X dev=0x%X want=0x%X",
				(unsigned)d3d, (unsigned)have, (unsigned)want);
	}
	// Q53: runtime-owned bias columns. Only while an override target is live
	// (shadowBiasModel=1 and stateProfileApplyOverride succeeded), so model-off
	// issues no extra Get here and a targetless column has nothing to repair.
	static const ScState checkedBias[] = { SC_DepthBias, SC_SlopeBias };
	for(int i = 0; i < (int)(sizeof(checkedBias) / sizeof(checkedBias[0])); i++){
		const ScState col = checkedBias[i];
		if(!stateProfileTargetValid(profile, col))
			continue;
		const D3DRENDERSTATETYPE d3d = stateD3D(col);
		if(d3d == D3DRS_FORCE_DWORD)
			continue;
		const DWORD want = stateProfileTargetValue(profile, col);
		DWORD have = 0;
		if(FAILED(dev->GetRenderState(d3d, &have)) || have == want)
			continue;
		pipeL3Set(d3d, want);
		if(log)
			Shadows_Receiptf(NULL, "[ShadowContract] entry drift re-applied state=0x%X dev=0x%X want=0x%X",
				(unsigned)d3d, (unsigned)have, (unsigned)want);
	}
}

// exitState may be NULL. When set, it is applied after a restore that followed
// a pass which returned normally (a faulted pass never reached vanilla's exit).
// shadowPass is the facade pass this span belongs to: it feeds ShadowStats
// (Shadows_NoteSpan) so the counters come from the spans, not the receipts.
static void
ShadowContract_RunEx(ShadowPass shadowPass, StateProfile profile, const char *tag,
	void (*pass)(void), void (*exitState)(void))
{
	if(!pass)
		return;
	if(lf_win()){
		// W11/W12: no capture, no profile apply, no restore / exit override.
		pass();
		return;
	}

	if(!ShadowContract_Enter()){
		pass();
		return;
	}

	// The capture reads foreign device/driver state and can fault. It runs
	// after Enter() incremented s_depth, so it is contained here: on a fault
	// the partial txn is released, the depth is dropped and the pass runs
	// plain. Without that, one fault would leave s_depth > 0 and the contract
	// would be pass-through for the rest of the session.
	StateTxn txn;
	StencilBlock extBlock;
	memset(&txn, 0, sizeof(txn));
	memset(&extBlock, 0, sizeof(extBlock));
	// Decal spans capture the runtime-owned bias columns (30/31) only, and only
	// when the model is on: model off -> no block capture and no write at all.
	const DWORD extMask = Shadows_BiasModelEnabled() ? kExtMaskBias : 0;
	bool begun = false;
	__try{
		stateTxnBegin(txn, profile, tag);
		begun = true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowcontract_capture_fault"))
			Shadows_Receiptf(NULL, "[ShadowContract] capture raised (tag=%s) - running pass plain",
				tag ? tag : "?");
		Shadows_NoteFault(SHADOW_FAULT_CAPTURE);
	}

	if(!begun){
		// The capture can fault mid-column. StateTxn::captured holds only the
		// columns that were FULLY captured, so this release restores just
		// those (a no-op on their values: capture never modified them) and
		// leaves every uncaptured column untouched - never the memset zeros
		// of a partial txn (which would write SRCBLEND=0, CULLMODE=0,
		// ZFUNC=0, ... to the device). The receipt tag stays "state_release":
		// scCapture marks the txn captureOnly before the column loop.
		__try{	// undo whatever the partial capture recorded
			stateTxnEnd(txn);
		}__except(EXCEPTION_EXECUTE_HANDLER){
			if(dbglog_first("shadowcontract_restore_fault"))
				Shadows_Receiptf(NULL,
					"[ShadowContract] restore raised (tag=%s) - render state may be dirty",
					tag ? tag : "?");
			Shadows_NoteFault(SHADOW_FAULT_RESTORE);
		}
		s_depth--;
		pass();
		return;
	}

	// The profile is applied: verify the device really holds it (a foreign raw
	// writer can leave L3 behind both caches) and re-pin any drifted column
	// before the pass runs. Same readback for the decal spans.
	Shadows_NoteSpan(shadowPass);
	ShadowContract_EntryDriftCheck(profile);
	// Runtime bias model, decal spans: the bias columns are captured into the
	// masked extended block, then applied through the contract override API
	// after the profile and restored with the span. Model off -> no write at
	// all. The capture is guarded like the txn capture; a fault skips the model
	// for this span and the restore replays only the completed columns.
	if(profile == SP_ShadowDecal && extMask){
		bool biasCaptured = false;
		__try{
			StencilBlock_Transfer(extBlock, StencilSave, extMask);
			biasCaptured = true;
		}__except(EXCEPTION_EXECUTE_HANDLER){
			if(dbglog_first("shadowcontract_bias_capture_fault"))
				Shadows_Receiptf(NULL,
					"[ShadowContract] bias capture raised (tag=%s) - model skipped for this span",
					tag ? tag : "?");
			Shadows_NoteFault(SHADOW_FAULT_CAPTURE);
		}
		if(biasCaptured)
			ShadowContract_ApplyBias("decal", profile);
	}

	bool completed = false;
	__try{
		pass();
		completed = true;
	}__finally{
		ShadowContract_Restore(txn, tag, extMask ? &extBlock : NULL);
		stateProfileClearOverride(profile);
		if(completed)
			ShadowContract_ApplyExitState(tag, exitState);
		s_depth--;
	}
}

void
ShadowContract_Run(StateProfile profile, const char *tag, void (*pass)(void))
{
	// The stored decal pass is the only caller of the public form.
	ShadowContract_RunEx(SHADOW_PASS_STORED_DECAL, profile, tag, pass, NULL);
}

// ---------------------------------------------------------------------------
// Hook bodies
// ---------------------------------------------------------------------------
static void
ShadowStatic_hook(void)
{
	if(lf_win()){
		if(s_origStatic)
			s_origStatic();
		return;
	}
	ShadowContract_RunEx(SHADOW_PASS_STATIC_DECAL, SP_ShadowDecal,
		"CShadows::RenderStaticShadows", s_origStatic, ShadowStatic_ExitState);
}

// Entry hook of 0x708300. A separate body from ShadowStatic_hook: it continues
// through the trampoline, never through s_origStatic (which would be the hook's
// own entry when a static call site is intercepted too, i.e. infinite
// recursion). Both bodies share s_depth, so site + entry cannot double-apply.
static void
ShadowStaticEntry_hook(void)
{
	if(lf_win()){
		if(s_staticTramp)
			s_staticTramp();
		return;
	}
	ShadowContract_RunEx(SHADOW_PASS_STATIC_DECAL, SP_ShadowDecal,
		"CShadows::RenderStaticShadows", s_staticTramp, ShadowStatic_ExitState);
}

static void
ShadowStored_hook(void)
{
	if(lf_win()){
		if(s_origStored)
			s_origStored();
		return;
	}
	ShadowContract_Run(SP_ShadowDecal, "CShadows::RenderStoredShadows", s_origStored);
}

// ---------------------------------------------------------------------------
// Bounded stencil-span receipt (black-mass lane)
// ---------------------------------------------------------------------------
// The black-mass reconciliation (docs/reports/black-mass-log-reconciliation.md)
// had no receipt at the volume or composite draw and never saw the 1 s probe,
// so the stencil span itself is recorded here. It is unthrottled in time (the
// mass lives inside one second; the 1 s/2 s gates can miss it) and bounded by
// frame instead: the first kSvReceiptFull stencil-pass entries of a render
// frame (RWSRCGLOBAL(renderFrame)) log full receipts, every further entry only
// feeds one [SV-SUM] line flushed when the next frame starts.
//
// It runs BEFORE the depth/session gate, so a pass that is refused is recorded
// with the gate's inputs (d = s_depth before the check, sess = the session
// decision, plus cfg/active/auto/ver/latch). Every value is read live from the
// device - the RW driver cache is exactly what a foreign raw writer desyncs.
// [SV-PROF] prints every SP_ShadowVolume column as dev/profile, so "profile
// applied" vs "profile never applied" vs "applied but not on the device" are
// distinguishable from the log alone.
//
// The mask composite (CSprite2d::DrawRect at 0x727B60, called from 0x71167F
// inside the pass) is intercepted separately: it inherits the pass's block,
// including COLORWRITEENABLE, which nothing in the pass ever sets.
//
// COMPOSITE COUNT AND DARKENING ([ShadowDark]). The composite is the only
// draw of the pass that darkens the frame - the volume draws run blend
// ZERO/ONE - and the exe draws it exactly ONCE per stencil pass: in
// 0x7113B0-0x7116D8 the only E8 to 0x727B60 is at 0x71167F, on a straight-line
// path with no loop around it. The pass itself is referenced once in the exe
// (the tail jmp E9 at 0x53E159, end of 0x53DF40), and 0x53DF40 is called from
// exactly two sites: 0x7271DE (main shadow render) and 0x53EABF (CMirrors
// buffer render). So composites > 1 per frame means the pass ran once per
// view, each with its own stencil content - never a redundant draw - and NO
// duplicate is skipped here: identity of the stencil MASK (always
// 0xFFFFFFFF, set at 0x71144B/0x711455) does not imply identity of the
// stencil BUFFER, so skipping the second composite would drop the mirror's
// shadows. What the frame actually darkens by is recorded instead:
// each executed composite is a black quad with SRCALPHA/INVSRCALPHA (the pass
// sets SRCBLEND=5 / DESTBLEND=6 at 0x7115A2/0x7115AE), so it keeps
// (1 - a/255) of the framebuffer; the product over the frame's draws is
// accumulated in 16.16 fixed point and printed as est% = 1 - keep. The
// estimate assumes every draw covers the same pixels (the stencil masks of
// the two views differ), so it is an upper bound over the covered area;
// alphaSum is the raw per-draw evidence.
static const int kSvReceiptFull = 2;

// >0 while the stencil pass (and its composite draws) runs.
static int s_svInPass = 0;
// The current stencil-pass invocation owns a full receipt.
static bool s_svLogCall = false;
// Full-receipt ordinal inside the frame.
static int s_svIndex = 0;

// Per-frame accumulator. Zero-initialised (static storage); `valid` marks a
// frame key that has been seen, because frame 0 is a legal key.
struct SvReceiptFrame
{
	unsigned frame;
	bool valid;
	int calls;
	int full;
	int nested;	// entries with s_depth > 0
	int sessionOff;	// entries with the session decision false
	int entered;	// entries that got the span
	int maxDepth;
	char lastResult;
	DWORD baseDrift;
	DWORD extDrift;
	DWORD colorWriteOr;
	DWORD colorWriteAnd;
	DWORD blendEnableOr;
	DWORD stencilEnableOr;
	int composites;
	int compositeSkipped;
	DWORD compositeCwOr;
	DWORD compositeCwAnd;
	unsigned compositeAlphaMax;
	unsigned compositeAlphaSum;	// sum of executed per-draw alpha bytes
	unsigned compositeKeepQ16;	// product of (1 - a/255), 16.16 fixed point
};
static SvReceiptFrame s_svFrame;

static void
SvReceipt_Flush(void)
{
	if(!s_svFrame.valid || s_svFrame.calls == 0)
		return;
	Shadows_Receiptf(NULL, "[SV-SUM] f=%u calls=%d full=%d nested=%d sessOff=%d entered=%d maxD=%d ret=%d "
	       "baseDrift=0x%04X extDrift=0x%04X%s cwOr=%02X cwAnd=%02X blendEnOr=%u stEnOr=%u "
	       "cmp=%d cmpSkip=%d cmpCwOr=%02X cmpCwAnd=%02X cmpAMax=%u",
	       s_svFrame.frame, s_svFrame.calls, s_svFrame.full, s_svFrame.nested,
	       s_svFrame.sessionOff, s_svFrame.entered, s_svFrame.maxDepth,
	       (int)s_svFrame.lastResult,
	       (unsigned)s_svFrame.baseDrift, (unsigned)s_svFrame.extDrift,
	       SvExtDriftBiasNames(s_svFrame.extDrift),
	       (unsigned)s_svFrame.colorWriteOr, (unsigned)s_svFrame.colorWriteAnd,
	       (unsigned)s_svFrame.blendEnableOr, (unsigned)s_svFrame.stencilEnableOr,
	       s_svFrame.composites, s_svFrame.compositeSkipped, (unsigned)s_svFrame.compositeCwOr,
	       (unsigned)s_svFrame.compositeCwAnd, s_svFrame.compositeAlphaMax);
	// One [ShadowDark] line per frame with composites: the bounded form of the
	// receipt (at most one per frame, never per draw). est is 1 - keep, with
	// keep the fixed-point product of every executed draw's (1 - a/255).
	if(s_svFrame.composites > 0){
		const unsigned keep = s_svFrame.compositeKeepQ16;
		const double darkening = 100.0 * (double)(65536u - keep) / 65536.0;
		Shadows_Receiptf(NULL, "[ShadowDark] frame=%u composites=%d alphaSum=%u (est %.0f%% darkening)",
			s_svFrame.frame, s_svFrame.composites, s_svFrame.compositeAlphaSum, darkening);
	}
	s_svFrame.calls = 0;
	s_svFrame.full = 0;
	s_svFrame.nested = 0;
	s_svFrame.sessionOff = 0;
	s_svFrame.entered = 0;
	s_svFrame.maxDepth = 0;
	s_svFrame.lastResult = 0;
	s_svFrame.baseDrift = 0;
	s_svFrame.extDrift = 0;
	s_svFrame.colorWriteOr = 0;
	s_svFrame.colorWriteAnd = 0;
	s_svFrame.blendEnableOr = 0;
	s_svFrame.stencilEnableOr = 0;
	s_svFrame.composites = 0;
	s_svFrame.compositeSkipped = 0;
	s_svFrame.compositeCwOr = 0;
	s_svFrame.compositeCwAnd = 0;
	s_svFrame.compositeAlphaMax = 0;
	s_svFrame.compositeAlphaSum = 0;
	s_svFrame.compositeKeepQ16 = 65536;	// 1.0: nothing darkened yet
}

// Starts one record for a stencil-pass entry. Returns true when this entry
// owns a full receipt (the first kSvReceiptFull of the frame).
static bool
SvReceipt_Begin(int depth, bool entered, bool session)
{
	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(!s_svFrame.valid || frame != s_svFrame.frame){
		SvReceipt_Flush();
		s_svFrame.frame = frame;
		s_svFrame.valid = true;
		s_svFrame.maxDepth = 0;
		s_svFrame.lastResult = 0;
		s_svFrame.colorWriteAnd = 0xFFFFFFFF;
		s_svFrame.compositeCwAnd = 0xFFFFFFFF;
		s_svFrame.compositeKeepQ16 = 65536;	// 1.0: new frame, no darkening yet
		s_svIndex = 0;
	}
	s_svFrame.calls++;
	if(depth > s_svFrame.maxDepth)
		s_svFrame.maxDepth = depth;
	if(depth > 0)
		s_svFrame.nested++;
	if(!session)
		s_svFrame.sessionOff++;
	if(entered)
		s_svFrame.entered++;
	if(s_svFrame.full >= kSvReceiptFull)
		return false;
	s_svFrame.full++;
	return true;
}

// Live device columns for one receipt, plus the SP_ShadowVolume target for
// each column (the row itself stays owned by statecontract.cpp). ok[i] is
// false when the column has no D3D state (SC_TextureRaster) or the device read
// failed; dev[i]/want[i] are then meaningless and printed as "?". want[i] is
// the contract TARGET: for the runtime-owned bias columns (30/31) that is the
// live override value when one is set, else 0 (stateProfileTargetValue).
struct SvColumns
{
	DWORD dev[SC_COUNT];
	DWORD want[SC_COUNT];
	bool ok[SC_COUNT];
	DWORD baseDrift;	// bit i: base column i differs from the profile target
	DWORD extDrift;		// bit i: ext column i+SC_BASE_COUNT differs from target
				// (bits 16/17 = dbi/sbi when a bias override target is live)
};

static void
SvColumns_Read(SvColumns &c)
{
	memset(&c, 0, sizeof(c));
	IDirect3DDevice9 *dev = d3d9device;
	for(int i = 0; i < SC_COUNT; i++){
		c.want[i] = stateProfileTargetValue(SP_ShadowVolume, (ScState)i);
		const D3DRENDERSTATETYPE d3d = stateD3D((ScState)i);
		if(!dev || d3d == D3DRS_FORCE_DWORD)
			continue;
		if(FAILED(dev->GetRenderState(d3d, &c.dev[i])))
			continue;
		c.ok[i] = true;
		if(c.dev[i] == c.want[i])
			continue;
		// A runtime-owned column (bias 30/31) only has a target while an
		// override is live; with no target there is nothing to drift from and
		// dev vs the row default 0 must not light extDrift bits 16/17.
		if(!stateProfileTargetValid(SP_ShadowVolume, (ScState)i))
			continue;
		if(i < SC_BASE_COUNT)
			c.baseDrift |= (1u << i);
		else
			c.extDrift |= (1u << (i - SC_BASE_COUNT));
	}
}

// Column order == ScState, for the receipt text. Index 14 is the SC_BASE_COUNT
// sentinel hole (no state, never printed); the stencil/texture tail sits at
// 15..29 and the runtime-owned bias columns at 30/31 ("dbi" = SC_DepthBias,
// "sbi" = SC_SlopeBias; "db"/"sb" are already SC_DestBlend/SC_SrcBlend).
// Unsized + size assert: a sized array would pad a missing entry with NULL,
// which snprintf("%s") would dereference.
static const char *const kSvColumnName[] = {
	"bl", "sb", "db", "zw", "ze", "zf", "af", "ar", "at", "bo", "sa", "cw", "cu", "fo",
	"--",	// 14 SC_BASE_COUNT sentinel (not a column)
	"se", "sf", "sr", "sm", "sw", "sfl", "szf", "sp", "2s", "cf", "cfl", "czf", "cp", "sh", "tx",
	"dbi", "sbi"	// 30 SC_DepthBias, 31 SC_SlopeBias (runtime-owned)
};
typedef char SvColumnNamesMatchColumns[
	(sizeof(kSvColumnName) / sizeof(kSvColumnName[0]) == SC_COUNT) ? 1 : -1];

// Appends "name=value" ("name=dev/profile" when withWant) for column i.
static int
SvAppendColumn(const SvColumns &c, int i, bool withWant, char *buf, int len, int cap)
{
	int w;
	if(len >= cap - 1)
		return cap - 1;
	if(!c.ok[i]){
		w = snprintf(buf + len, cap - len, "%s%s=?", len ? " " : "", kSvColumnName[i]);
	}else if(withWant){
		w = snprintf(buf + len, cap - len, "%s%s=%u/%u", len ? " " : "",
			kSvColumnName[i], (unsigned)c.dev[i], (unsigned)c.want[i]);
	}else{
		w = snprintf(buf + len, cap - len, "%s%s=%u", len ? " " : "",
			kSvColumnName[i], (unsigned)c.dev[i]);
	}
	if(w < 0)
		return len;
	len += w;
	return len < cap ? len : cap - 1;
}

static int
SvFormatColumns(const SvColumns &c, bool withWant, char *buf, int cap)
{
	int n = 0;
	for(int i = 0; i < SC_COUNT; i++){
		if(stateD3D((ScState)i) == D3DRS_FORCE_DWORD)
			continue;
		n = SvAppendColumn(c, i, withWant, buf, n, cap);
	}
	buf[n] = 0;
	return n;
}

static void
SvLogEntry(int index, int depth, bool entered, bool session, const SvColumns &c)
{
	char text[1024];
	SvFormatColumns(c, false, text, sizeof(text));
	Shadows_Receiptf(NULL, "[SV-IN] #%d f=%u d=%d enter=%d sess=%d cfg=%d active=%d auto=%d ver=%d latch=%d | %s",
		index, (unsigned)s_svFrame.frame, depth, entered ? 1 : 0, session ? 1 : 0,
		Shadows_ConfigContractEnable(), Shadows_ContractActive(),
		s_autoEnable ? 1 : 0, s_installVerified ? 1 : 0, s_sessionEnable, text);

	// applied=0 means the span was refused: the profile columns are the
	// profile's TARGET values (stateProfileTargetValue / stateProfileValue),
	// never written, so the dev/want half must not be read as "profile
	// applied". The apply itself is already gated (StencilPass_hook only calls
	// StateContract_ApplyShadowProfile on the entered path); this line makes
	// the receipt say so instead of implying it. The bias columns (dbi/sbi) are
	// runtime-owned: they carry a target only while an override is live.
	SvFormatColumns(c, true, text, sizeof(text));
	Shadows_Receiptf(NULL, "[SV-PROF] #%d applied=%d base=0x%04X ext=0x%04X%s dev/want: %s",
		index, entered ? 1 : 0, (unsigned)c.baseDrift, (unsigned)c.extDrift,
		SvExtDriftBiasNames(c.extDrift), text);
}

static void
SvLogOut(int index, char result, const SvColumns &c)
{
	char text[1024];
	SvFormatColumns(c, false, text, sizeof(text));
	Shadows_Receiptf(NULL, "[SV-OUT] #%d f=%u ret=%d applied=1 | %s",
		index, (unsigned)s_svFrame.frame, (int)result, text);
}

// Feeds the frame summary from every entry (not only the logged ones): the
// OR/AND masks and the max depth then cover the whole frame.
static void
SvReceipt_Accumulate(const SvColumns &c)
{
	s_svFrame.baseDrift |= c.baseDrift;
	s_svFrame.extDrift |= c.extDrift;
	if(c.ok[SC_ColorWrite]){
		s_svFrame.colorWriteOr |= c.dev[SC_ColorWrite];
		s_svFrame.colorWriteAnd &= c.dev[SC_ColorWrite];
	}
	if(c.ok[SC_BlendEnable])
		s_svFrame.blendEnableOr |= c.dev[SC_BlendEnable];
	if(c.ok[SC_StencilEnable])
		s_svFrame.stencilEnableOr |= c.dev[SC_StencilEnable];
}

// Mask-composite draw of the stencil pass: CSprite2d::DrawRect(const CRect&,
// const CRGBA&) at 0x727B60, called from 0x71167F inside the pass (exe:
// e8 dc 64 01 00; gta-reversed Sprite2d.cpp:333). Intercepted so the colour
// write the composite inherits is recorded AT the draw. The log shares the
// enclosing pass receipt's frame budget; the summary counts every composite.
static void (__cdecl *s_origDrawRect)(const void *rect, const void *rgba) = NULL;

// Stored/static decal opacity policy (shadows.h, Shadows_DecalOpacity) applied
// to the shadow composite's constant source alpha before the draw. The
// composite is a full-screen black quad whose alpha is the pass's constant
// source alpha (gta-reversed StencilShadows.cpp:214-217); this is the one draw
// in the contract that carries a constant shadow alpha instead of an
// engine-authored per-decal vertex alpha. The policy reads [Shadows]
// shadowDarkness (0..100, default 50) through Shadows_ShadowDarkness(); there
// is no separate enable key, so the clamp is active by default. The composite
// has no per-decal distance or cascade coordinates, so distance/shadowDistance/
// nx/ny are 0: Shadows_DecalDistanceFade treats a non-positive window as "no
// fade" (1) and Shadows_DecalEdgeFade(0,0) is 0, leaving the darkness clamp
// opacity >= 1 - shadowDarkness/100, i.e. drawAlpha <= shadowDarkness/100.
//
// EXE TRUTH for the scaled byte (gta_sa.exe 1.0 US, 0x71163C-0x71165B). The
// pass seeds CRGBA(0,0,0,50) at 0x71162B-0x711637 (push 0x32; push 0; push 0;
// push 0; call 0x7170C0) and then scales the alpha byte IN PLACE:
//   movzx edx, byte ptr [esp+3]   ; CRGBA.a = 50
//   mov   ecx, ds:[0xB7C4E8]      ; CTimeCycle::m_CurrentColours.m_nShadowStrength
//                                 ; (low word; [0xB7C4EA] is 0)
//   imul  ecx, edx
//   sar   ecx, 8
//   mov   byte ptr [esp+3], cl    ; pushed alpha = (50 * strength) >> 8
//                                 ; gta-reversed StencilShadows.cpp:191:
//                                 ; CRGBA{ 0, 0, 0, (uint8)(50u * m_nShadowStrength / 256) }
// The intercept at 0x71167F (call 0x727B60) is AFTER that write, so the byte
// read from rgba here is already the exe-scaled alpha the game pushes - the
// D3D source alpha the composite blends with is that byte / 255. It must be
// normalized ONCE by 255 and never multiplied by [0xB7C4E8] again (that would
// double-scale). The round trip (byte/255)*255+0.5 truncates back to the same
// byte for all 0..255, so the default is byte-identical whenever the darkness
// clamp does not engage (the exe composite alpha is well below the 0.50
// default clamp).
static DWORD
ShadowContract_CompositeDecalColor(DWORD color, bool logReceipt)
{
	// rgba is the CRGBA at the 0x71167F call: byte 3 (color >> 24) is already
	// the post-[0xB7C4E8] alpha written at 0x71165B.
	const unsigned pushedAlpha = (unsigned)((color >> 24) & 0xFF);
	const float sourceAlpha = (float)pushedAlpha / 255.0f;
	const float opacity = Shadows_DecalOpacity(sourceAlpha, 0.0f, 0.0f, 0.0f, 0.0f);
	const float drawAlpha = Shadows_DecalDrawAlpha(opacity);
	unsigned applied = (unsigned)(drawAlpha * 255.0f + 0.5f);
	if(applied > 255)
		applied = 255;

	DWORD out = color;
	if(applied < pushedAlpha)
		out = (color & 0x00FFFFFFu) | ((DWORD)applied << 24);

	if(logReceipt){
		Shadows_Receiptf(NULL, "[DecalOpacity] policy=Shadows_DecalOpacity/v-model lever=shadowDarkness "
			"value=%d scale=post-0x71165B srcAlpha=%.4f opacity=%.4f drawAlpha=%.4f alpha=%u->%u applied=%d",
			Shadows_ShadowDarkness(), sourceAlpha, opacity, drawAlpha,
			pushedAlpha, applied, applied < pushedAlpha ? 1 : 0);
	}
	return out;
}

static void __cdecl
DrawRect_hook(const void *rect, const void *rgba)
{
	// Composite stencil coherence. The composite is a full-screen black quad
	// masked by the stencil volume: whatever test it inherits must only
	// reference stencil bits the volume draws could have written, and its ref
	// must lie inside that mask. STENCILWRITEMASK is exactly the set of bits
	// the volume count can occupy, so the test is clamped to it (a mask over
	// unwritten bits compares stale values from earlier passes), the ref is
	// clamped into the mask, and an unsatisfiable test (FUNC NEVER) skips the
	// draw: NEVER fails for every fragment, so the draw it would issue is a
	// no-op by definition. Every write is minimal (only values that differ)
	// and restored after the draw, on the device only: the RW caches are not
	// touched, so nothing here can outlive the call.
	DWORD savedMask = 0, savedRef = 0, savedTwoSided = 0;
	bool changedMask = false, changedRef = false, changedTwoSided = false;
	bool skipDraw = false;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		DWORD en = 0, fn = 0, mask = 0, wm = 0, ref = 0, two = 0;
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILENABLE, &en)) && en
		   && SUCCEEDED(dev->GetRenderState(D3DRS_STENCILFUNC, &fn))
		   && SUCCEEDED(dev->GetRenderState(D3DRS_STENCILMASK, &mask))
		   && SUCCEEDED(dev->GetRenderState(D3DRS_STENCILWRITEMASK, &wm))
		   && SUCCEEDED(dev->GetRenderState(D3DRS_STENCILREF, &ref))){
			if(fn == D3DCMP_NEVER){
				skipDraw = true;
			}else{
				const DWORD effMask = mask & wm;
				const DWORD effRef = ref & effMask;
				if(effMask != mask && SUCCEEDED(dev->SetRenderState(D3DRS_STENCILMASK, effMask))){
					savedMask = mask;
					changedMask = true;
				}
				if(effRef != ref && SUCCEEDED(dev->SetRenderState(D3DRS_STENCILREF, effRef))){
					savedRef = ref;
					changedRef = true;
				}
			}
			// Two-sided mode splits the test by winding; the game's composite
			// sets only the primary stencil states, so with two-sided on a
			// back-facing quad would be tested by CCW states nobody authored.
			if(SUCCEEDED(dev->GetRenderState(D3DRS_TWOSIDEDSTENCILMODE, &two)) && two
			   && SUCCEEDED(dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE))){
				savedTwoSided = two;
				changedTwoSided = true;
			}
		}
	}

	if(s_svInPass > 0){
		const DWORD color = rgba ? *(const DWORD *)rgba : 0;
		const unsigned alpha = (unsigned)((color >> 24) & 0xFF);
		SvColumns c;
		SvColumns_Read(c);
		const unsigned cw = c.ok[SC_ColorWrite]
			? (unsigned)c.dev[SC_ColorWrite] : 0xFFFFFFFFu;

		s_svFrame.composites++;
		if(skipDraw)
			s_svFrame.compositeSkipped++;
		if(c.ok[SC_ColorWrite]){
			s_svFrame.compositeCwOr |= c.dev[SC_ColorWrite];
			s_svFrame.compositeCwAnd &= c.dev[SC_ColorWrite];
		}
		if(alpha > s_svFrame.compositeAlphaMax)
			s_svFrame.compositeAlphaMax = alpha;
		if(!skipDraw){
			// What this frame actually darkens by (see the [ShadowDark]
			// comment above): a black SRCALPHA/INVSRCALPHA quad keeps
			// (1 - a/255) of the framebuffer. 16.16 fixed point, no FP in
			// the hook; keep <= 0x10000 and (255 - a) <= 255, so the
			// intermediate fits in 32 bits.
			s_svFrame.compositeAlphaSum += alpha;
			s_svFrame.compositeKeepQ16 =
				(s_svFrame.compositeKeepQ16 * (255u - alpha) + 127u) / 255u;
		}

		if(s_svLogCall){
			IDirect3DBaseTexture9 *tex = NULL;
			if(dev)
				dev->GetTexture(0, &tex);
			// A failed GetRenderState leaves dev[] at its memset value; print
			// it as "?" so a zero is never mistaken for a measured zero.
			char fld[8][16];
			static const char *const names[8] = { "en", "fn", "ref", "m", "wm", "f", "zf", "p" };
			static const ScState cols[8] = {
				SC_StencilEnable, SC_StencilFunc, SC_StencilRef, SC_StencilMask,
				SC_StencilWriteMask, SC_StencilFail, SC_StencilZFail, SC_StencilPass
			};
			for(int i = 0; i < 8; i++){
				if(c.ok[cols[i]])
					snprintf(fld[i], sizeof(fld[i]), "%u", (unsigned)c.dev[cols[i]]);
				else
					snprintf(fld[i], sizeof(fld[i]), "?");
			}
			Shadows_Receiptf(NULL, "[SV-CMP] #%d f=%u cw=%02X writes=%d | blend en=%u sr=%u ds=%u op=%u | "
			       "z en=%u fn=%u wr=%u | st %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s | "
			       "2s=%u cf=%u | guard mask=%d ref=%d skip=%d | col=%08X rgba=%u,%u,%u,%u tex=%p",
				s_svIndex, (unsigned)s_svFrame.frame, cw,
				(cw & D3DCOLORWRITEENABLE_ALL) ? 1 : 0,
				(unsigned)c.dev[SC_BlendEnable], (unsigned)c.dev[SC_SrcBlend],
				(unsigned)c.dev[SC_DestBlend], (unsigned)c.dev[SC_BlendOp],
				(unsigned)c.dev[SC_ZEnable], (unsigned)c.dev[SC_ZFunc],
				(unsigned)c.dev[SC_ZWrite],
				names[0], fld[0], names[1], fld[1], names[2], fld[2], names[3], fld[3],
				names[4], fld[4], names[5], fld[5], names[6], fld[6], names[7], fld[7],
				c.ok[SC_StencilTwoSided] ? (unsigned)c.dev[SC_StencilTwoSided] : 0xFFFFFFFFu,
				c.ok[SC_StencilFuncCCW] ? (unsigned)c.dev[SC_StencilFuncCCW] : 0xFFFFFFFFu,
				changedMask ? 1 : 0, changedRef ? 1 : 0, skipDraw ? 1 : 0,
				(unsigned)color, (unsigned)(color & 0xFF),
				(unsigned)((color >> 8) & 0xFF), (unsigned)((color >> 16) & 0xFF),
				alpha, tex);
			if(tex)
				tex->Release();
		}
	}

	if(!skipDraw && s_origDrawRect){
		// Decal opacity policy, after the profile apply and before the draw.
		// The [SV-CMP] log and the [ShadowDark] accumulator above keep the
		// source alpha; only the draw call receives the policy alpha.
		const void *drawRgba = rgba;
		DWORD adjusted = 0;
		if(rgba){
			const DWORD srcColor = *(const DWORD *)rgba;
			const DWORD out = ShadowContract_CompositeDecalColor(srcColor,
				dbglog_first("decal_opacity_receipt"));
			if(out != srcColor){
				adjusted = out;
				drawRgba = &adjusted;
			}
		}
		s_origDrawRect(rect, drawRgba);
	}

	if(dev){
		if(changedTwoSided)
			dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, savedTwoSided);
		if(changedRef)
			dev->SetRenderState(D3DRS_STENCILREF, savedRef);
		if(changedMask)
			dev->SetRenderState(D3DRS_STENCILMASK, savedMask);
	}
}

// ---------------------------------------------------------------------------
// Stencil pass hook (0x7113B0) - CStencilShadows::RenderStencilShadows
// ---------------------------------------------------------------------------
// gta_sa.exe 1.0 US prologue, read from the exe:
//   83 EC 18          sub  esp, 18h
//   B9 00 AE A9 00    mov  ecx, 0A9AE00h     ; Fx_c
//   E8 ...            call 0x49EA50
// The first 8 bytes are complete instructions, so the trampoline replays them
// and jumps back to 0x7113B8. The pass takes no args and returns its bool in
// AL with a plain ret (cdecl); the hook has the same shape.
//
// WHAT THE PASS WRITES (exe 0x7113B0-0x7116D8; gta-reversed
// StencilShadows.cpp:132-200 is the same sequence). Every write is
// RwRenderStateSet, i.e. the L1 cache called through [RwEngineInstance+0x20];
// the pass never touches the device or the RW D3D9 driver directly:
//
//   volume setup      ZWRITE(FALSE), STENCILENABLE(TRUE), SHADEMODE(FLAT),
//                     FOG(FALSE), TEXTURERASTER(NULL), VERTEXALPHA(TRUE),
//                     SRCBLEND(ZERO), DESTBLEND(ONE),
//                     STENCIL MASK/WRITEMASK(0xFFFFFFFF),
//                     STENCILFUNC(ALWAYS), FAIL/ZFAIL/PASS(KEEP), REF(0),
//                     ZTEST(TRUE)
//   front-face volume STENCILZFAIL(INCR), CULL(FRONT)
//   back-face volume  STENCILZFAIL(DECR), CULL(BACK)
//   mask composite    VERTEXALPHA(FALSE), ZWRITE(TRUE), ZTEST(TRUE),
//                     STENCILENABLE(FALSE), SHADEMODE(GOURAUD), CULL(BACK),
//                     ZWRITE(FALSE), ZTEST(FALSE), STENCILENABLE(TRUE),
//                     FOG(FALSE), VERTEXALPHA(TRUE), SRCBLEND(SRCALPHA),
//                     DESTBLEND(INVSRCALPHA), SHADEMODE(FLAT),
//                     TEXTURERASTER(NULL), CULL(NONE), REF(1),
//                     STENCILFUNC(LESSEQUAL), FAIL/ZFAIL/PASS(KEEP)
//   exit              STENCILENABLE(FALSE), ZWRITE(TRUE), ZTEST(TRUE),
//                     VERTEXALPHA(FALSE), SHADEMODE(GOURAUD), CULL(BACK)
//
// Ownership: the base txn covers BlendEnable(VERTEXALPHA), SrcBlend,
// DestBlend, ZWrite, ZEnable, AlphaFunc, Cull and FogEnable; the extended
// StencilBlock covers Stencil*, ShadeMode and TextureRaster, plus the
// runtime-owned bias columns 30/31 when shadowBiasModel=1. The pass does NOT
// write TWOSIDED/CCW stencil ops, texture address/filter, blend op, separate
// alpha or alpha-test enable. It also early-outs at 0x7113D0 when fx quality
// is low, before writing anything: the span is then a pure capture/restore.
//
// The span captures the base block (StateTxn) and the extended block
// (StencilBlock), then applies SP_ShadowVolume through
// StateContract_ApplyShadowProfile: the two-sided stencil encoding of this
// pass's front/back volume draws. The apply happens AFTER both captures, so the
// restore puts the PRE-pass block back, and BEFORE the pass, whose own per-draw
// writes (cull, primary STENCILZFAIL) still win - the profile only fills the
// columns the pass leaves alone (two-sided mode, CCW ops, masks, shade mode)
// and canonicalises the rest on all three layers.
//
// The pass's mask-composite draw (CSprite2d::DrawRect, full-screen black) runs
// inside this span and the game never sets COLORWRITEENABLE (RW 3.6 has no
// such render state). SP_ShadowVolume pins COLORWRITEENABLE to ALL, so the
// composite inherits colour write ON; the volume draws stay a dst no-op through
// blend ZERO/ONE, not through colour-write masking.
static const DWORD kStencilPassAddr = 0x7113B0;
static const BYTE kStencilHead[8] = { 0x83, 0xEC, 0x18, 0xB9, 0x00, 0xAE, 0xA9, 0x00 };
static const int kStencilCopied = 8;
static const int kStencilPrologueLen = 13;	// 8 copied + E9 rel32
static char (__cdecl *s_stencilTrampoline)(void) = NULL;

// Mask composite inside the stencil pass: E8 at 0x71167F -> 0x727B60
// (CSprite2d::DrawRect(const CRect&, const CRGBA&), gta-reversed
// Sprite2d.cpp:333). Intercepted so DrawRect_hook sees the state the
// composite inherits.
static const DWORD kCompositeCallAddr = 0x71167F;
static const DWORD kCompositeCallTarget = 0x727B60;

static char __cdecl
StencilPass_hook(void)
{
	// W9: legacyFaithful skips the SP_ShadowVolume apply and the capture /
	// restore; the vanilla stencil pass runs with its inherited state (ZFUNC
	// never written, COLORWRITE untouched, blend ZERO/ONE).
	if(lf_win()){
		s_svInPass++;
		const char lfResult = s_stencilTrampoline();
		s_svInPass--;
		return lfResult;
	}
	// Gate receipt first (see the bounded receipt block): a refused pass still
	// records d (s_depth before the check) and the session decision, which is
	// exactly what the black-mass log could not decide.
	int entryDepth = 0;
	int session = 0;
	const bool entered = ShadowContract_EnterGate(&entryDepth, &session);

	SvColumns entryCols;
	SvColumns_Read(entryCols);
	const bool full = SvReceipt_Begin(entryDepth, entered, session != 0);
	SvReceipt_Accumulate(entryCols);
	s_svLogCall = full;
	if(full){
		s_svIndex = s_svFrame.full;
		SvLogEntry(s_svIndex, entryDepth, entered, session != 0, entryCols);
	}

	if(!entered){
		s_svInPass++;
		const char result = s_stencilTrampoline();
		s_svInPass--;
		s_svFrame.lastResult = result;
		return result;
	}

	// The capture half reads foreign device/driver state and can fault. It
	// runs after Enter() incremented s_depth, so it is contained here: on a
	// fault the partial txn and texture ref are released, the depth is
	// dropped, and the pass runs plain. Otherwise one fault would leave
	// s_depth > 0 and the contract would be pass-through for the session.
	StateTxn txn;
	StencilBlock block;
	memset(&txn, 0, sizeof(txn));
	memset(&block, 0, sizeof(block));
	// Model off: the block captures exactly the pre-Q53 extended set (15..29);
	// model on: adds the runtime-owned bias columns 30/31 (kExtMaskBias).
	const DWORD extMask = kExtMaskBase | (Shadows_BiasModelEnabled() ? kExtMaskBias : 0);
	bool txnOpen = false;
	bool blockSaved = false;
	bool profileApplied = false;

	__try{
		stateTxnBeginCapture(txn, "StencilShadowsPass");
		txnOpen = true;
		StencilBlock_Transfer(block, StencilSave, extMask);
		blockSaved = true;
		// SP_ShadowVolume after both captures: the restore below puts the
		// pre-pass block back, not the profile. The pass's per-draw writes win
		// over it because the pass sets them after this point.
		StateContract_ApplyShadowProfile(SPID_VOLUME, "StencilShadowsPass");
		profileApplied = true;
		// Runtime bias model, volume span: the bias columns go through the
		// contract override API after the profile, saved/restored by the masked
		// extended block. Model off -> no write at all and no [state_override].
		ShadowContract_ApplyBias("volume", SP_ShadowVolume);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("shadowcontract_stencil_capture_fault"))
			Shadows_Receiptf(NULL, "[ShadowContract] stencil capture/apply raised - running pass plain");
		Shadows_NoteFault(SHADOW_FAULT_STENCIL_CAPTURE);
	}

	if(!profileApplied){
		// Restores whatever was captured (extended block first, then the base
		// txn) and drops the texture reference; a partial profile apply is
		// undone by the block restore. The depth is dropped and the pass runs
		// plain. ShadowContract_Restore guards its own legs. The override
		// target is cleared on every exit (faulted or partial included).
		if(txnOpen)
			ShadowContract_Restore(txn, "StencilShadowsPass", blockSaved ? &block : NULL);
		else if(blockSaved)
			StencilBlock_Release(block);
		stateProfileClearOverride(SP_ShadowVolume);
		s_depth--;
		s_svInPass++;
		const char result = s_stencilTrampoline();
		s_svInPass--;
		s_svFrame.lastResult = result;
		return result;
	}

	// Entry-drift readback right after the SP_ShadowVolume apply: the device is
	// the only layer a foreign raw writer can move without touching L1/L2, and
	// a stale ZWRITE/ZFUNC/ZENABLE is what silently clips the volume.
	Shadows_NoteSpan(SHADOW_PASS_STENCIL_VOLUME);
	ShadowContract_EntryDriftCheck(SP_ShadowVolume);

	// Probe receipt on the captured block: depth-stencil identity/format/bits
	// plus the L2-vs-L3 drift mask, at most once a second.
	ShadowContract_ProbeReceipt(txn, block);

	char result = 0;
	s_svInPass++;	// composite bracket: DrawRect_hook logs while this is set
	__try{
		// Last-moment readback before the pass (cheap: one Get per column): a
		// drift introduced between the apply and here is still repaired. The
		// pass's own per-draw writes win afterwards.
		ShadowContract_EntryDriftCheck(SP_ShadowVolume);
		result = s_stencilTrampoline();
		if(full){
			SvColumns outCols;
			SvColumns_Read(outCols);
			SvLogOut(s_svIndex, result, outCols);
		}
	}__finally{
		s_svInPass--;
		ShadowContract_Restore(txn, "StencilShadowsPass", &block);
		stateProfileClearOverride(SP_ShadowVolume);
		s_depth--;
	}
	s_svFrame.lastResult = result;
	return result;
}

static void
ShadowContract_InstallStencilPass(void)
{
	if(s_stencilTrampoline)
		return;

	// Chain receipt for the entry (see ShadowContract_LogChain). expected=0:
	// vanilla starts with 83 EC 18 (sub esp, 18h), not a branch. A non-zero
	// found is another mod's entry hook; the prologue check below then skips
	// this install, so the trampoline (callthrough=no) never bypasses it.
	ShadowContract_LogChain(kStencilPassAddr, 0, ShadowContract_RuntimeBranch(kStencilPassAddr), "no");

	if(memcmp((const void *)kStencilPassAddr, kStencilHead, kStencilCopied) != 0
	   || *(const BYTE *)(kStencilPassAddr + kStencilCopied) != 0xE8)
	{
		Shadows_Receiptf(NULL, "[ShadowContract] stencil pass 0x%08X prologue MISMATCH - hook SKIPPED (vanilla path kept)",
			(unsigned)kStencilPassAddr);
		return;
	}

	BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE,
		PAGE_EXECUTE_READWRITE);
	if(!tramp){
		Shadows_Receiptf(NULL, "[ShadowContract] stencil pass trampoline VirtualAlloc FAILED - hook SKIPPED");
		return;
	}
	memcpy(tramp, (const void *)kStencilPassAddr, kStencilCopied);
	tramp[kStencilCopied] = 0xE9;
	*(int *)(tramp + kStencilCopied + 1) =
		(int)((kStencilPassAddr + kStencilCopied)
			- ((intptr_t)tramp + kStencilPrologueLen));
	FlushInstructionCache(GetCurrentProcess(), tramp, kStencilPrologueLen);
	s_stencilTrampoline = (char (__cdecl *)(void))tramp;

	InjectHook(kStencilPassAddr, StencilPass_hook, PATCH_JUMP);
	Shadows_Receiptf(NULL, "[ShadowContract] stencil pass 0x%08X hooked via trampoline %p",
		(unsigned)kStencilPassAddr, tramp);

	// The composite call is inside the pass that was just hooked: intercept it
	// so DrawRect_hook can record the colour write it inherits (the pass never
	// sets COLORWRITEENABLE). Byte-verified as an E8 to the expected target
	// first; on mismatch the vanilla call is kept.
	const BYTE compositeOp = *(const BYTE *)kCompositeCallAddr;
	const DWORD compositeTarget = (compositeOp == 0xE8)
		? *(const DWORD *)(kCompositeCallAddr + 1) + kCompositeCallAddr + 5 : 0;
	// Chain receipt: InterceptCall saves the target found here into
	// s_origDrawRect and DrawRect_hook calls it through (yes), except for the
	// one deliberate no-op: a composite whose inherited stencil test is FUNC
	// NEVER cannot draw a fragment, so the draw is skipped by definition.
	// Overlap with another hook on this call stays harmless - the hook runs
	// inside the stencil span (or inside a foreign wrapper of it) and restores
	// every device state it changes before returning.
	ShadowContract_LogChain(kCompositeCallAddr, kCompositeCallTarget, compositeTarget, "yes");
	if(compositeOp == 0xE8 && compositeTarget == kCompositeCallTarget){
		InterceptCall(&s_origDrawRect, DrawRect_hook, kCompositeCallAddr);
		Shadows_Receiptf(NULL, "[ShadowContract] mask composite 0x%08X E8->%08X intercepted (CSprite2d::DrawRect)",
			(unsigned)kCompositeCallAddr, (unsigned)compositeTarget);
		// The duplicate-composite decision, recorded once: the exe proves one
		// composite per stencil pass, so more than one per frame is more than
		// one PASS (each with its own stencil buffer content), not a redundant
		// draw. See the [ShadowDark] block above.
		Shadows_Receiptf(NULL, "[ShadowDark] duplicate skip NOT installed: one 0x727B60 call per "
			"0x7113B0 pass (0x71167F, no loop); pass callers 0x7271DE (main) + 0x53EABF (mirror) "
			"-> composites > 1 per frame are separate views, not duplicates");
	}else{
		Shadows_Receiptf(NULL, "[ShadowContract] mask composite 0x%08X op=%02X target=%08X MISMATCH "
		       "(expect E8->%08X) - intercept SKIPPED, vanilla call kept",
			(unsigned)kCompositeCallAddr, (unsigned)compositeOp,
			(unsigned)compositeTarget, (unsigned)kCompositeCallTarget);
	}
}

// ---------------------------------------------------------------------------
// RW 3.6 deferred-state raw slots (gta_sa 1.0 US, capstone ground truth)
// ---------------------------------------------------------------------------
// desired[state] at kRsDesiredBase + state*8, applied[state] at
// kRsAppliedBase + state*4, dirty-list length at kRsDirtyCount, stage-0
// texture-alpha latch at kRsAlphaLatch. Every read is SEH-guarded so the
// receipts/probe can never take a pass down; LegacySync_GuardLatch is the only
// writer, and it touches only kRsAlphaLatch.
static const DWORD kRsDesiredBase = 0xC991D0u;
static const DWORD kRsAppliedBase = 0xC98E88u;
static const DWORD kRsDirtyCount  = 0xC9A5ECu;
static const DWORD kRsAlphaLatch  = 0xC9A4ECu;
static const DWORD kRsAlphaBlend  = 27u;	// D3DRS_ALPHABLENDENABLE

static bool
LegacySync_RawRead(DWORD addr, DWORD *out)
{
	__try{
		*out = *(const volatile DWORD *)addr;
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*out = 0xFFFFFFFFu;
		return false;
	}
}

// ---------------------------------------------------------------------------
// Read-only composite probe (shadowContractEnable=0)
// ---------------------------------------------------------------------------
// Black-mass owner map class B (docs/reports/black-mass-owner-map.md): every
// Dec 22-23 log has "[ShadowContract] install SKIPPED (shadowContractEnable=0)"
// and zero [SV-CMP]/[SV-SUM] lines, so the contract (and its [SV-CMP] receipt)
// never ran and the device state at the mask composite 0x71167F (call
// 0x727B60, CSprite2d::DrawRect) is unknown. This probe installs the same
// call-site intercept from the contract-off branch WITHOUT the contract:
// DrawRectProbe_hook only READS (GetRenderState, GetTexture + GetLevelDesc,
// GetTextureStageState, the CRGBA arg) and calls the original DrawRect, so it
// makes ZERO state writes: no StateTxn, no profile, no [SV-CMP]/[ShadowDark],
// SP_ShadowVolume untouched. It is never installed when the contract install
// runs (shadowContractEnable=1 or armed auto-enable), so the contract-on path
// is unchanged.
//
// Safety: the five call-site bytes are verified against the exact exe encoding
// (E8 DC 64 01 00 = E8 rel32 -> 0x727B60) plus HookIsExecutable/HookSpanCommitted
// before InterceptCall writes anything; a mismatch or foreign hook leaves the
// site byte-identical and logs why. All reads run inside __try/__except; a
// fault still calls the original DrawRect, so no composite can be dropped.
//
// Cadence: bounded - the first kCmp2FullDraws composites log every draw, then
// at most one line per 2 s (private GetTickCount gate, independent of the
// shared dbglog_throttle ring).
static const BYTE kCompositeCallBytes[5] = { 0xE8, 0xDC, 0x64, 0x01, 0x00 };
static void (__cdecl *s_origDrawRectProbe)(const void *rect, const void *rgba) = NULL;
static const unsigned kCmp2FullDraws = 16;
static unsigned s_cmp2Draws = 0;
static DWORD s_cmp2LastMs = 0;
static bool s_cmp2ThrottleTried = false;
// Per-frame composite draw count (rules out multi-draw stacking in one frame).
static unsigned s_cmp2FrameKey = 0xFFFFFFFFu;
static bool s_cmp2FrameValid = false;
static unsigned s_cmp2FrameDraws = 0;
// Instruction after the composite call 0x71167F (E8 DC 64 01 00 -> 0x727B60):
// 0x711684 = mov edx, ds:[0xC97B24]. [CMP2-POST] runs on the hook's return
// from the DrawRect call, exactly at that point, and only reads.
static const DWORD kCompositeNextAddr = 0x711684;
static const BYTE kCompositeNextBytes[6] = { 0x8B, 0x15, 0x24, 0x7B, 0xC9, 0x00 };

enum Cmp2Field {
	kCmp2_Blend, kCmp2_Src, kCmp2_Dst, kCmp2_Zen, kCmp2_Zw, kCmp2_Zf,
	kCmp2_Stencil, kCmp2_SinFunc, kCmp2_Sref, kCmp2_Smask, kCmp2_Swmask,
	kCmp2_Cop,
	kCmp2_Aop, kCmp2_Aa1, kCmp2_Aa2, kCmp2_Ca1, kCmp2_Ca2,
	kCmp2_Tf, kCmp2_Cvtx, kCmp2_Dms, kCmp2_At, kCmp2_Af, kCmp2_Ar,
	kCmp2_FieldCount
};

// RW 3.6 deferred-state pairing for [CMP2] (Q33 / row 88). Under the deferred
// model the device is the last-flushed value (applied[]) while RW holds a
// queued desired[] (pending[]) that only the pre-draw flush commits. Every
// render-state read in the probe is therefore paired with its three RW layers
// so the receipt can print rw/drv/dev/pend together:
//   rw    = L1 rw cache (RwRenderStateGet via its stateL1 twin, "?" when the
//           state has no twin or the read failed)
//   drv   = L2 RW driver cache (RwD3D9GetRenderState = pending[] API read)
//   dev   = raw device (IDirect3DDevice9::GetRenderState, the existing field)
//   pend  = raw desired[state] slot at kRsDesiredBase + state*8 (SEH-guarded)
// Read-only: no flush is pushed from the probe (the contract-off path makes
// zero state writes). The paired section is emitted only while the deferred
// queue is non-empty (dirty count != 0 or unreadable), so the default [CMP2]
// and [CMP2-POST] lines are byte-identical when pending is empty.
struct Cmp2Pair
{
	DWORD rw, drv, pend;
	bool rwOk, drvOk, pendOk;
};
struct Cmp2PairState
{
	int field;
	D3DRENDERSTATETYPE d3d;
	ScState col;	// SC_COUNT when the state has no ScState/rw twin
	const char *name;
};
static const Cmp2PairState kCmp2PairStates[] = {
	{ kCmp2_Blend,   D3DRS_ALPHABLENDENABLE,      SC_BlendEnable,      "blend" },
	{ kCmp2_Src,     D3DRS_SRCBLEND,              SC_SrcBlend,         "src" },
	{ kCmp2_Dst,     D3DRS_DESTBLEND,             SC_DestBlend,        "dst" },
	{ kCmp2_Zen,     D3DRS_ZENABLE,               SC_ZEnable,          "zen" },
	{ kCmp2_Zw,      D3DRS_ZWRITEENABLE,          SC_ZWrite,           "zw" },
	{ kCmp2_Zf,      D3DRS_ZFUNC,                 SC_ZFunc,            "zf" },
	{ kCmp2_Stencil, D3DRS_STENCILENABLE,         SC_StencilEnable,    "stencil" },
	{ kCmp2_SinFunc, D3DRS_STENCILFUNC,           SC_StencilFunc,      "sinfunc" },
	{ kCmp2_Sref,    D3DRS_STENCILREF,            SC_StencilRef,       "sref" },
	{ kCmp2_Smask,   D3DRS_STENCILMASK,           SC_StencilMask,      "smask" },
	{ kCmp2_Swmask,  D3DRS_STENCILWRITEMASK,      SC_StencilWriteMask, "swmask" },
	{ kCmp2_Tf,      D3DRS_TEXTUREFACTOR,         SC_COUNT,            "tf" },
	{ kCmp2_Cvtx,    D3DRS_COLORVERTEX,           SC_COUNT,            "cvtx" },
	{ kCmp2_Dms,     D3DRS_DIFFUSEMATERIALSOURCE, SC_COUNT,            "dms" },
	{ kCmp2_At,      D3DRS_ALPHATESTENABLE,       SC_AlphaTestEnable,  "at" },
	{ kCmp2_Af,      D3DRS_ALPHAFUNC,             SC_AlphaFunc,        "af" },
	{ kCmp2_Ar,      D3DRS_ALPHAREF,              SC_AlphaRef,         "ar" },
};
static const int kCmp2PairCount =
	(int)(sizeof(kCmp2PairStates) / sizeof(kCmp2PairStates[0]));

struct Cmp2Fields
{
	DWORD val[kCmp2_FieldCount];
	bool ok[kCmp2_FieldCount];
	void *s0;
	unsigned s0w, s0h, s0fmt;
	int s0Kind;	// 0 = NULL, 1 = 2D desc read, 2 = desc failed, 3 = non-2D
	DWORD vcol;
	bool vcolOk;
	void *ps;	// device pixel shader at the probe point
	bool psOk;
	DWORD latch, des27, app27, dirty, l1vtx;
	bool latchOk, des27Ok, app27Ok, dirtyOk, l1vtxOk;
	Cmp2Pair pair[kCmp2PairCount];
};

// Reads the live device state and the CRGBA argument. Read-only: the only
// non-Get call is Release on the reference GetTexture returned. Returns false
// when a device read raised (the ok[] flags still cover what was read).
static bool
Cmp2_ReadDevice(Cmp2Fields &f, IDirect3DDevice9 *dev, const void *rgba)
{
	if(rgba){
		__try{
			f.vcol = *(const DWORD *)rgba;
			f.vcolOk = true;
		}__except(EXCEPTION_EXECUTE_HANDLER){
			f.vcolOk = false;
		}
	}
	if(!dev)
		return false;

	__try{
		DWORD v = 0;
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &v))){ f.val[kCmp2_Blend] = v; f.ok[kCmp2_Blend] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &v))){ f.val[kCmp2_Src] = v; f.ok[kCmp2_Src] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &v))){ f.val[kCmp2_Dst] = v; f.ok[kCmp2_Dst] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ZENABLE, &v))){ f.val[kCmp2_Zen] = v; f.ok[kCmp2_Zen] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &v))){ f.val[kCmp2_Zw] = v; f.ok[kCmp2_Zw] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &v))){ f.val[kCmp2_Zf] = v; f.ok[kCmp2_Zf] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILENABLE, &v))){ f.val[kCmp2_Stencil] = v; f.ok[kCmp2_Stencil] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILFUNC, &v))){ f.val[kCmp2_SinFunc] = v; f.ok[kCmp2_SinFunc] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILREF, &v))){ f.val[kCmp2_Sref] = v; f.ok[kCmp2_Sref] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILMASK, &v))){ f.val[kCmp2_Smask] = v; f.ok[kCmp2_Smask] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_STENCILWRITEMASK, &v))){ f.val[kCmp2_Swmask] = v; f.ok[kCmp2_Swmask] = true; }
		DWORD v2 = 0;
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLOROP, &v2))){ f.val[kCmp2_Cop] = v2; f.ok[kCmp2_Cop] = true; }
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &v2))){ f.val[kCmp2_Aop] = v2; f.ok[kCmp2_Aop] = true; }
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &v2))){ f.val[kCmp2_Aa1] = v2; f.ok[kCmp2_Aa1] = true; }
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAARG2, &v2))){ f.val[kCmp2_Aa2] = v2; f.ok[kCmp2_Aa2] = true; }
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLORARG1, &v2))){ f.val[kCmp2_Ca1] = v2; f.ok[kCmp2_Ca1] = true; }
		if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLORARG2, &v2))){ f.val[kCmp2_Ca2] = v2; f.ok[kCmp2_Ca2] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_TEXTUREFACTOR, &v2))){ f.val[kCmp2_Tf] = v2; f.ok[kCmp2_Tf] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_COLORVERTEX, &v2))){ f.val[kCmp2_Cvtx] = v2; f.ok[kCmp2_Cvtx] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, &v2))){ f.val[kCmp2_Dms] = v2; f.ok[kCmp2_Dms] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHATESTENABLE, &v2))){ f.val[kCmp2_At] = v2; f.ok[kCmp2_At] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHAFUNC, &v2))){ f.val[kCmp2_Af] = v2; f.ok[kCmp2_Af] = true; }
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHAREF, &v2))){ f.val[kCmp2_Ar] = v2; f.ok[kCmp2_Ar] = true; }

		IDirect3DPixelShader9 *ps = NULL;
		if(SUCCEEDED(dev->GetPixelShader(&ps))){
			f.ps = (void *)ps;
			f.psOk = true;
			if(ps)
				ps->Release();	// GetPixelShader adds a reference
		}

		// RW 3.6 deferred-state slots (read-only, SEH-guarded helper) and the
		// L1 VERTEXALPHAENABLE cache: the deferred-state evidence the receipt
		// carries is otherwise only read inside LegacySync.
		f.latchOk = LegacySync_RawRead(kRsAlphaLatch, &f.latch);
		f.des27Ok = LegacySync_RawRead(kRsDesiredBase + kRsAlphaBlend * 8u, &f.des27);
		f.app27Ok = LegacySync_RawRead(kRsAppliedBase + kRsAlphaBlend * 4u, &f.app27);
		f.dirtyOk = LegacySync_RawRead(kRsDirtyCount, &f.dirty);
		{
			const RwRenderState vtxRw = stateL1(SC_BlendEnable);
			RwUInt32 vtxRaw = 0xFFFFFFFFu;
			if(vtxRw != rwRENDERSTATENARENDERSTATE
			   && RwRenderStateGet(vtxRw, &vtxRaw) != FALSE){
				f.l1vtx = (DWORD)vtxRaw;
				f.l1vtxOk = true;
			}
		}

		// Deferred-state pairing: read every probed render state's L1 cache,
		// L2 API value and raw desired[] slot only when the deferred queue is
		// non-empty (dirty count != 0 or unreadable). Empty queue leaves the
		// default receipt byte-identical. Read-only: no flush, no setter.
		if(!(f.dirtyOk && f.dirty == 0)){
			for(int i = 0; i < kCmp2PairCount; i++){
				const Cmp2PairState &pstate = kCmp2PairStates[i];
				Cmp2Pair &p = f.pair[i];
				if(pstate.col != SC_COUNT){
					const RwRenderState rw = stateL1(pstate.col);
					if(rw != rwRENDERSTATENARENDERSTATE){
						RwUInt32 v = 0xFFFFFFFFu;
						if(RwRenderStateGet(rw, &v) != FALSE){
							p.rw = (DWORD)v;
							p.rwOk = true;
						}
					}
				}
				RwUInt32 d = 0xFFFFFFFFu;
				RwD3D9GetRenderState((RwUInt32)pstate.d3d, &d);
				p.drv = (DWORD)d;
				p.drvOk = true;	// RwD3D9GetRenderState is a pending[] read
				p.pendOk = LegacySync_RawRead(kRsDesiredBase + (DWORD)pstate.d3d * 8u, &p.pend);
			}
		}

		IDirect3DBaseTexture9 *tex = NULL;
		if(SUCCEEDED(dev->GetTexture(0, &tex)) && tex){
			f.s0 = (void *)tex;
			if(tex->GetType() == D3DRTYPE_TEXTURE){
				D3DSURFACE_DESC desc;
				if(SUCCEEDED(((IDirect3DTexture9 *)tex)->GetLevelDesc(0, &desc))){
					f.s0w = desc.Width;
					f.s0h = desc.Height;
					f.s0fmt = (DWORD)desc.Format;
					f.s0Kind = 1;
				}else{
					f.s0Kind = 2;
				}
			}else{
				f.s0Kind = 3;
			}
			tex->Release();
		}else if(tex){
			tex->Release();
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		return false;
	}
	return true;
}

static void
Cmp2_FmtRaw(bool ok, DWORD v, char *buf, size_t cap)
{
	if(ok) snprintf(buf, cap, "%u", (unsigned)v);
	else   snprintf(buf, cap, "?");
}

// Formats one probe snapshot. Every failed read prints "?" so a zero is never
// mistaken for a measured zero (same idiom as [SV-CMP]).
static void
Cmp2_Emit(const char *tag, const Cmp2Fields &f, unsigned frame, unsigned drawsFrame)
{
	char fld[kCmp2_FieldCount][16];
	for(int i = 0; i < kCmp2_FieldCount; i++){
		if(!f.ok[i])
			snprintf(fld[i], sizeof(fld[i]), "?");
		else if(i == kCmp2_Tf)
			snprintf(fld[i], sizeof(fld[i]), "%08X", (unsigned)f.val[i]);
		else
			snprintf(fld[i], sizeof(fld[i]), "%u", (unsigned)f.val[i]);
	}
	char smask[16], swmask[16];
	if(f.ok[kCmp2_Smask])
		snprintf(smask, sizeof(smask), "%08X", (unsigned)f.val[kCmp2_Smask]);
	else
		snprintf(smask, sizeof(smask), "?");
	if(f.ok[kCmp2_Swmask])
		snprintf(swmask, sizeof(swmask), "%08X", (unsigned)f.val[kCmp2_Swmask]);
	else
		snprintf(swmask, sizeof(swmask), "?");

	char s0[96];
	if(f.s0Kind == 1)
		snprintf(s0, sizeof(s0), "%p(%ux%u fmt=%u)", f.s0, f.s0w, f.s0h, (unsigned)f.s0fmt);
	else if(f.s0Kind == 0)
		snprintf(s0, sizeof(s0), "%p(null)", f.s0);
	else if(f.s0Kind == 3)
		snprintf(s0, sizeof(s0), "%p(non-2D)", f.s0);
	else
		snprintf(s0, sizeof(s0), "%p(desc?)", f.s0);

	char vcol[16];
	if(f.vcolOk)
		snprintf(vcol, sizeof(vcol), "%08X", (unsigned)f.vcol);
	else
		snprintf(vcol, sizeof(vcol), "?");

	char psTxt[16];
	if(f.psOk) snprintf(psTxt, sizeof(psTxt), "%p", f.ps);
	else       snprintf(psTxt, sizeof(psTxt), "?");
	char latch[16], des27[16], app27[16], dirty[16], l1vtx[16];
	Cmp2_FmtRaw(f.latchOk, f.latch, latch, sizeof(latch));
	Cmp2_FmtRaw(f.des27Ok, f.des27, des27, sizeof(des27));
	Cmp2_FmtRaw(f.app27Ok, f.app27, app27, sizeof(app27));
	Cmp2_FmtRaw(f.dirtyOk, f.dirty, dirty, sizeof(dirty));
	Cmp2_FmtRaw(f.l1vtxOk, f.l1vtx, l1vtx, sizeof(l1vtx));

	// Paired rw/drv/dev/pend section: only while the deferred queue is
	// non-empty (same gate as the read); empty pending leaves this empty so
	// the default receipt is byte-identical to the original line.
	char pend[1024];
	pend[0] = '\0';
	if(!(f.dirtyOk && f.dirty == 0)){
		size_t off = 0;
		int n = snprintf(pend, sizeof(pend), " pend(rw/drv/dev/pend");
		if(n > 0) off = (size_t)n;
		for(int i = 0; i < kCmp2PairCount && off + 1 < sizeof(pend); i++){
			const Cmp2PairState &pstate = kCmp2PairStates[i];
			const Cmp2Pair &p = f.pair[i];
			char a[12], b[12], c[12], d[12];
			Cmp2_FmtRaw(p.rwOk, p.rw, a, sizeof(a));
			Cmp2_FmtRaw(p.drvOk, p.drv, b, sizeof(b));
			Cmp2_FmtRaw(f.ok[pstate.field], f.val[pstate.field], c, sizeof(c));
			Cmp2_FmtRaw(p.pendOk, p.pend, d, sizeof(d));
			n = snprintf(pend + off, sizeof(pend) - off,
				" %s=%s/%s/%s/%s", pstate.name, a, b, c, d);
			if(n < 0)
				break;
			if((size_t)n >= sizeof(pend) - off){
				off = sizeof(pend) - 1;
				break;
			}
			off += (size_t)n;
		}
		if(off + 1 < sizeof(pend))
			snprintf(pend + off, sizeof(pend) - off, ")");
	}

	Shadows_Receiptf(NULL,
		"%s f=%u draws=%u blend=%s src=%s dst=%s zen=%s zw=%s zf=%s "
		"stencil=%s sinfunc=%s sref=%s smask=%s swmask=%s cop=%s s0=%s vcol=%s "
		"aop=%s aa1=%s aa2=%s ca1=%s ca2=%s tf=%s cvtx=%s dms=%s at=%s af=%s ar=%s "
		"ps=%s latch=%s des27=%s app27=%s dirty=%s vtx=%s%s",
		tag, frame, drawsFrame,
		fld[kCmp2_Blend], fld[kCmp2_Src], fld[kCmp2_Dst], fld[kCmp2_Zen],
		fld[kCmp2_Zw], fld[kCmp2_Zf], fld[kCmp2_Stencil], fld[kCmp2_SinFunc],
		fld[kCmp2_Sref], smask, swmask, fld[kCmp2_Cop], s0, vcol,
		fld[kCmp2_Aop], fld[kCmp2_Aa1], fld[kCmp2_Aa2], fld[kCmp2_Ca1], fld[kCmp2_Ca2],
		fld[kCmp2_Tf], fld[kCmp2_Cvtx], fld[kCmp2_Dms], fld[kCmp2_At], fld[kCmp2_Af],
		fld[kCmp2_Ar], psTxt, latch, des27, app27, dirty, l1vtx, pend);
}

static void __cdecl
DrawRectProbe_hook(const void *rect, const void *rgba)
{
	const unsigned ordinal = ++s_cmp2Draws;
	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(!s_cmp2FrameValid || frame != s_cmp2FrameKey){
		s_cmp2FrameValid = true;
		s_cmp2FrameKey = frame;
		s_cmp2FrameDraws = 0;
	}
	const unsigned drawsFrame = ++s_cmp2FrameDraws;

	bool log = ordinal <= kCmp2FullDraws;
	if(!log){
		const DWORD now = GetTickCount();
		if(!s_cmp2ThrottleTried || (DWORD)(now - s_cmp2LastMs) >= 2000){
			s_cmp2ThrottleTried = true;
			s_cmp2LastMs = now;
			log = true;
		}
	}

	if(log){
		Cmp2Fields f;
		memset(&f, 0, sizeof(f));
		const bool readOk = Cmp2_ReadDevice(f, d3d9device, rgba);
		if(!readOk && dbglog_first("shadowcontract_cmp2_read_fault"))
			Shadows_Receiptf(NULL, "[ShadowContract] composite probe read fault (draw %u) - probe stays read-only",
				ordinal);
		Cmp2_Emit("[CMP2] site=71167F", f, frame, drawsFrame);
	}

	// Call through: the probe never changes the arguments or any state.
	if(s_origDrawRectProbe)
		s_origDrawRectProbe(rect, rgba);
	else
		((void (__cdecl *)(const void *, const void *))kCompositeCallTarget)(rect, rgba);

	// Post-draw canonical depth guard (P4): RenderSunReflection leaves the
	// device at ZTEST=off/ZFUNC=ALWAYS (zen=0 zf=8), which leaks into
	// following sprite/cloud draws (CMP2-POST / CloudShield receipts).
	// Restore canonical world depth (ZEN=TRUE ZFUNC=LESSEQUAL) on all three
	// layers so the leak cannot propagate. Not applied under legacyFaithful.
	// The CMP2-POST snapshot below records the post-guard state.
	// Avoid recompute if state already canonical (5 cheap reads vs 5 writes).
	// F4 (perf-verify): the old shortcut read ONLY the raw device (L3). When
	// the rw cache (L1) or the RW driver cache (L2) had drifted while the
	// device happened to read canonical, the repair writes - which re-author
	// ALL THREE layers - were skipped, leaving cache drift a later flush could
	// re-push onto the device. Skip only when L1, L2 AND L3 all read canonical.
	// L1 has no ZFUNC twin (rw cache only stores ZTEST on/off), so its
	// canonical test is rwRENDERSTATEZTESTENABLE==TRUE.
	if(d3d9device && config && !config->legacyFaithful){
		DWORD zen = 0xFFFFFFFFu, zf = 0xFFFFFFFFu;
		const bool gotZen = SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &zen));
		const bool gotZf  = SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &zf));
		RwUInt32 rwZt = 0;
		RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZt);			// L1 rw cache
		DWORD drvZen = 0xFFFFFFFFu, drvZf = 0xFFFFFFFFu;
		RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZen);				// L2 RW driver cache
		RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZf);
		const bool depthCanonical = gotZen && gotZf &&
			zen == (DWORD)D3DZB_TRUE && zf == (DWORD)D3DCMP_LESSEQUAL &&
			rwZt != 0 &&
			drvZen == (DWORD)D3DZB_TRUE && drvZf == (DWORD)D3DCMP_LESSEQUAL;
		if(!depthCanonical){
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
			RwD3D9SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
			RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			d3d9device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
			d3d9device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		}
	}

	// Post-draw snapshot: emitted after the composite draw + depth guard, so it
	// reflects the state handed to the next draw (canonical when guard runs).
	// Read-only observation, same gate.
	if(log){
		Cmp2Fields pf;
		memset(&pf, 0, sizeof(pf));
		const bool postOk = Cmp2_ReadDevice(pf, d3d9device, rgba);
		if(!postOk && dbglog_first("shadowcontract_cmp2_post_read_fault"))
			Shadows_Receiptf(NULL, "[ShadowContract] composite post probe read fault (draw %u) - probe stays read-only",
				ordinal);
		Cmp2_Emit("[CMP2-POST] site=711684", pf, frame, drawsFrame);
	}
}

static void
ShadowContract_InstallCompositeProbe(void)
{
	static bool s_cmp2Installed = false;
	if(s_cmp2Installed)
		return;
	s_cmp2Installed = true;

	const DWORD site = kCompositeCallAddr;
	const BYTE op = *(const BYTE *)site;
	DWORD target = 0;
	if(op == 0xE8)
		target = *(const DWORD *)(site + 1) + site + 5;

	// [HookChain] receipt before any decision (same shape as the contract sites).
	ShadowContract_LogChain(site, kCompositeCallTarget, target, "yes");

	// Byte-verify the exact call encoding before the patch, the instruction
	// after the call ([CMP2-POST] return point 0x711684), and that both spans
	// are committed executable memory. A mismatch or a foreign hook leaves the
	// site byte-identical.
	const bool bytesOk = memcmp((const void *)site, kCompositeCallBytes, sizeof(kCompositeCallBytes)) == 0;
	const bool nextOk = (site + 5 == kCompositeNextAddr)
		&& memcmp((const void *)kCompositeNextAddr, kCompositeNextBytes, sizeof(kCompositeNextBytes)) == 0;
	const bool memOk = HookIsExecutable(site) && HookSpanCommitted(site, 5)
		&& HookIsExecutable(kCompositeNextAddr)
		&& HookSpanCommitted(kCompositeNextAddr, sizeof(kCompositeNextBytes));
	if(!bytesOk || !nextOk || !memOk){
		Shadows_Receiptf(NULL, "[ShadowContract] composite probe 0x%08X MISMATCH (op=%02X target=%08X, "
			"expect E8->%08X bytes E8 DC 64 01 00; next=0x%08X ok=%d; mem=%d) - probe SKIPPED, vanilla call kept",
			(unsigned)site, (unsigned)op, (unsigned)target, (unsigned)kCompositeCallTarget,
			(unsigned)kCompositeNextAddr, nextOk ? 1 : 0, memOk ? 1 : 0);
		return;
	}

	InterceptCall(&s_origDrawRectProbe, DrawRectProbe_hook, site);
	if(!s_origDrawRectProbe){
		Shadows_Receiptf(NULL, "[ShadowContract] composite probe 0x%08X intercept FAILED - probe SKIPPED",
			(unsigned)site);
		return;
	}
	Shadows_Receiptf(NULL, "[ShadowContract] composite probe (read-only, shadowContractEnable=0) armed: "
		"0x%08X E8->%p bytes verified, post site 0x%08X verified, first %u draws then 2s throttle, zero state writes",
		(unsigned)site, (const void *)(intptr_t)s_origDrawRectProbe,
		(unsigned)kCompositeNextAddr, kCmp2FullDraws);
}

// ---------------------------------------------------------------------------
// Legacy shadow-pass state sync (shadowContractEnable=0)
// ---------------------------------------------------------------------------
// Evidence (23:34 run, skygfx_dbg_2026-12-23_234625.log): in the default
// legacy mode (shadowContractEnable=0) every [CMP2] line at 0x71167F read the
// device ALPHABLENDENABLE=0 / STENCILENABLE=0 while later lines show
// src=5 dst=6 (the exe wrote them through RwRenderStateSet -> L1) with blend
// still 0, and [FlushShieldReapply] state=blend layer=rw 1->0 why=devdrv
// consensus proves the rw cache (L1) held TRUE while the driver cache (L2)
// and the raw device (L3) were 0. The exe pass (0x7113B0-0x7116D8) writes
// every state through RwRenderStateSet (L1) only; RW skips the driver/device
// write when L1 already equals the requested value, so a stale raw writer
// that moved the device while L1 stayed behind leaves the shadow volumes and
// the composite rendering solid black.
//
// This entry hook reconciles the states the pass writes BEFORE it runs:
// ALPHABLENDENABLE/VERTEXALPHAENABLE, SRCBLEND, DESTBLEND, ZWRITE, ZTEST
// (ZENABLE), STENCILENABLE/FUNC/REF/MASK/WRITEMASK/FAIL/ZFAIL/PASS,
// SHADEMODE, CULLMODE, FOGENABLE (numeric states: L1/L2/L3) and
// TEXTURERASTER (stage-0 bind). Truth is the raw device (the only layer that
// rasterises): L1 and L2 are brought to the L3 value when they differ (L1
// through its rw twin, L2 through RwD3D9SetRenderState, L3 pinned by
// pipeL3Set when the device read failed or differs). No pre-pass value is
// invented, so rendering semantics are unchanged; the pass's own
// RwRenderStateSet calls now see a cache that differs from what they request
// and therefore produce a real L1 -> L2 -> flush -> device transition.
// TEXTURERASTER has no L2 numeric twin: it is re-bound from L1 truth through
// an rw park-and-set (the cache cannot swallow the transition) so the device
// stage-0 bind matches L1 before the pass sets it to NULL.
//
// legacyFaithful (lf_win()) bypasses the sync entirely and just runs the
// trampoline. The hook is installed only on the OFF path beside
// ShadowContract_InstallCompositeProbe; the contract-on path and its byte
// checks are untouched. One bounded [LegacySync] receipt (first 4 passes,
// then on-change of the six logged columns gated to one per 2 s) records
// blend/src/dst/zw/zen/stencil as L1|L2|L3 before and after the sync, so the
// drift is proven in the next run. That same bounded line now also carries the
// RW 3.6 deferred-state evidence the ordering fix turns on - the stage-0
// texture-alpha latch [0xC9A4EC] before/after, the L1 VERTEXALPHAENABLE,
// desired[27] and applied[27] (D3DRS_ALPHABLENDENABLE) and the dirty-list
// count - folded into the same on-change signature, so no new per-pass line
// exists.
//
// DEFERRED-STATE ORDERING (exe): RW 3.6 queues RwRenderStateSet /
// RwD3D9SetRenderState (0x7FC2D0) into pending[] + a dirty list, and only
// _rwD3D9RenderStateFlushCache at 0x7FC200 ever commits it. Every L1/L2 write
// this sync makes is therefore followed by LegacySync_Flush() BEFORE any raw
// L3 pin or any further device read - the same L1 -> L2 -> flush -> L3 order
// stateTxnEnd uses. Without that flush the pin lands under a dirty list the
// next pre-draw flush pushes straight back over it, and the device reads after
// the sync would report a state the flush has not committed yet.
//
// LATCH GUARANTEE: the exe's 0x71141B VERTEXALPHA(TRUE) only queues state 27
// while the stage-0 texture-alpha latch [0xC9A4EC] is 0 (worker 0x7FE0A0), and
// its own TEXTURERASTER(NULL) at 0x71140E is a complete no-op when that same
// raster pointer is already cached - so the latch must be PROVEN 0 at pass
// entry. The proof is the real cache-different park in
// LegacySync_ApplyTexture (non-NULL -> NULL, so the stage-0 worker 0x7FDCD0
// re-evaluates the latch), read back AFTER the flush so both the synchronous
// and the deferred worker timing are covered. When the park could not run
// (gpWhiteTexture NULL) or the worker still leaves the latch at 1, a scoped
// guarded write clears exactly that one dword and one one-shot [LegacySync]
// receipt names the reason; no other raw address is ever written.
enum LegacySyncShape
{
	LS_BOOL,	// TRUE/FALSE
	LS_BLEND,	// rw/D3D blend factor 1..11
	LS_CULL,	// rw/D3D cull 1..3
	LS_FUNC,	// compare function 1..8 (stencil: rw == D3D numbering)
	LS_ALPHAFUNC,	// alpha test func: D3DCMP 1..8 vs rw 1..7 (rw has no
			// NOTEQUAL and rw ALWAYS=7 != D3DCMP ALWAYS=8)
	LS_OP,		// stencil op 1..8
	LS_SHADE,	// shade mode 1..2
	LS_IDENTITY	// masks / ref: same value both domains
};

// RW 3.6 deferred-state raw slots: see the block above the composite probe.
static const DWORD kFlushAddr     = 0x7FC200u;	// _rwD3D9RenderStateFlushCache

// Commit the deferred dirty list. Resolved through the tree's RW wrapper
// (_rwD3D9RenderStateFlushCache, declared at the top of this file, defined as
// EAXJMP(0x7FC200) in main_scene.cpp - the RW import this file already uses at
// the StencilBlock restore). The raw target the wrapper jumps to is
// byte-verified once (committed executable span + a code-shaped first byte,
// the same idiom as HookVerifySite); a refused target skips every flush and is
// receipted once instead of jumping blind. Returns true when the flush ran.
static bool
LegacySync_Flush(void)
{
	static bool checked = false;
	static bool ok = false;
	if(!checked){
		checked = true;
		ok = HookIsExecutable(kFlushAddr) && HookSpanCommitted(kFlushAddr, 8)
			&& HookIsPatchablePrologue(*(const BYTE *)kFlushAddr);
		if(!ok && dbglog_first("legacysync_flush_verify"))
			Shadows_Receiptf(NULL, "[LegacySync] flush target 0x%08X byte-verify FAILED (op=%02X) "
			       "- deferred dirty list NOT committed at pass entry",
			       (unsigned)kFlushAddr,
			       HookIsExecutable(kFlushAddr) ? (unsigned)*(const BYTE *)kFlushAddr : 0u);
	}
	if(!ok)
		return false;
	_rwD3D9RenderStateFlushCache();
	return true;
}

struct LegacySyncState
{
	ScState col;
	LegacySyncShape shape;
};

// Column order of the first six entries == the [LegacySync] receipt order
// (blend, src, dst, zw, zen, stencil). SC_TextureRaster is handled separately
// (texture bind, not SetRenderState).
static const LegacySyncState kLegacySyncStates[] = {
	{ SC_BlendEnable,      LS_BOOL },	// ALPHABLENDENABLE / VERTEXALPHAENABLE
	{ SC_SrcBlend,         LS_BLEND },
	{ SC_DestBlend,        LS_BLEND },
	{ SC_ZWrite,           LS_BOOL },
	{ SC_ZEnable,          LS_BOOL },	// ZTEST
	{ SC_StencilEnable,    LS_BOOL },
	{ SC_StencilFunc,      LS_FUNC },
	{ SC_StencilRef,       LS_IDENTITY },
	{ SC_StencilMask,      LS_IDENTITY },
	{ SC_StencilWriteMask, LS_IDENTITY },
	{ SC_StencilFail,      LS_OP },
	{ SC_StencilZFail,     LS_OP },
	{ SC_StencilPass,      LS_OP },
	{ SC_ShadeMode,        LS_SHADE },
	{ SC_Cull,             LS_CULL },
	{ SC_FogEnable,        LS_BOOL },
};
static const int kLegacySyncLogCols = 6;

struct LegacySyncLeg
{
	DWORD l1, l2, l3;
	bool l1ok, l2ok, l3ok;
};

// Nth-reconcile cadence for forced L3 device reads when L1/L2 agree.
static unsigned s_legacySyncL3Reconcile = 0;

static void
LegacySync_ReadLeg(ScState col, LegacySyncLeg &leg, bool forceL3 = false)
{
	leg.l1 = leg.l2 = leg.l3 = 0xFFFFFFFFu;
	leg.l1ok = false;
	leg.l2ok = true;	// RwD3D9GetRenderState is a pending[] read
	leg.l3ok = false;

	const RwRenderState rw = stateL1(col);
	if(rw != rwRENDERSTATENARENDERSTATE){
		RwUInt32 v = 0xFFFFFFFFu;
		if(RwRenderStateGet(rw, &v) != FALSE){
			leg.l1 = (DWORD)v;
			leg.l1ok = true;
		}
	}
	const D3DRENDERSTATETYPE d3d = stateD3D(col);
	if(d3d == D3DRS_FORCE_DWORD)
		return;
	RwUInt32 d = 0xFFFFFFFFu;
	RwD3D9GetRenderState((RwUInt32)d3d, &d);
	leg.l2 = (DWORD)d;

	// Always read L3 (raw device) so drift between the rw/drv caches and the
	// device is visible on every reconcile. (The wave-1 perf slim read L3
	// lazily — only on L1/L2 disagreement or every Nth reconcile — and let
	// raw-writer device drift go undetected until after a cloud sprite batch
	// had already rendered with the wrong blend: black wedges / ghost clouds.)
	(void)forceL3;

	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		DWORD dv = 0xFFFFFFFFu;
		if(SUCCEEDED(dev->GetRenderState(d3d, &dv))){
			leg.l3 = dv;
			leg.l3ok = true;
		}
	}
}

static bool
LegacySync_LegAgrees(const LegacySyncLeg &leg)
{
	if(leg.l1ok && leg.l2ok && leg.l3ok)
		return leg.l1 == leg.l2 && leg.l2 == leg.l3;
	if(leg.l2ok && leg.l3ok)
		return leg.l2 == leg.l3;
	if(leg.l1ok && leg.l2ok)
		return leg.l1 == leg.l2;
	return true;
}

// True when a raw D3D value can be represented in the rw domain, and its
// rw-domain value. Same domain map as scRwTwinValue/pipeRwTwinValue.
static bool
LegacySync_RwValue(LegacySyncShape shape, DWORD target, RwUInt32 *out)
{
	switch(shape){
	case LS_BOOL:
		*out = target ? TRUE : FALSE;
		return true;
	case LS_BLEND:
		if(target < 1 || target > 11)
			return false;	// raw-only D3DBLEND extras have no rw twin
		*out = (RwUInt32)target;
		return true;
	case LS_CULL:
		if(target == D3DCULL_NONE)
			*out = rwCULLMODECULLNONE;
		else if(target == D3DCULL_CCW)
			*out = rwCULLMODECULLFRONT;
		else if(target == D3DCULL_CW)
			*out = rwCULLMODECULLBACK;
		else
			return false;
		return true;
	case LS_FUNC:
		if(target < 1 || target > 8)
			return false;
		*out = (RwUInt32)target;
		return true;
	case LS_ALPHAFUNC:{
		// D3DCMP 1..8 -> rwALPHATESTFUNCTION: identical 1..6, rw has no
		// NOTEQUAL(7), D3DCMP ALWAYS(8) -> rwALPHATESTFUNCTIONALWAYS(7).
		static const RwUInt32 kMap[9] = {
			0, 1, 2, 3, 4, 5, 6, 0xFFFFFFFFu, 7
		};
		if(target < 1 || target > 8 || kMap[target] == 0xFFFFFFFFu)
			return false;
		*out = kMap[target];
		return true;
	}
	case LS_OP:
		if(target < 1 || target > 8)
			return false;
		*out = (RwUInt32)target;
		return true;
	case LS_SHADE:
		if(target < 1 || target > 2)
			return false;
		*out = (RwUInt32)target;
		return true;
	case LS_IDENTITY:
		*out = (RwUInt32)target;
		return true;
	}
	return false;
}

// Park value guaranteed different from target: used only when the L1 read
// failed, so a cache-hit cannot swallow the target write.
static RwUInt32
LegacySync_Park(LegacySyncShape shape, RwUInt32 target)
{
	switch(shape){
	case LS_BOOL:
		return target ? (RwUInt32)FALSE : (RwUInt32)TRUE;
	case LS_BLEND:
		return (target == (RwUInt32)rwBLENDSRCALPHA) ? (RwUInt32)rwBLENDINVSRCALPHA
		                                             : (RwUInt32)rwBLENDSRCALPHA;
	case LS_CULL:
		return (target == (RwUInt32)rwCULLMODECULLNONE) ? (RwUInt32)rwCULLMODECULLBACK
		                                               : (RwUInt32)rwCULLMODECULLNONE;
	case LS_FUNC:
		return (target == (RwUInt32)rwSTENCILFUNCTIONALWAYS) ? (RwUInt32)rwSTENCILFUNCTIONNEVER
		                                                   : (RwUInt32)rwSTENCILFUNCTIONALWAYS;
	case LS_ALPHAFUNC:
		// target is rw-domain here (callers pass the mapped twin).
		return (target == (RwUInt32)rwALPHATESTFUNCTIONALWAYS)
			? (RwUInt32)rwALPHATESTFUNCTIONGREATER
			: (RwUInt32)rwALPHATESTFUNCTIONALWAYS;
	case LS_OP:
		return (target == (RwUInt32)rwSTENCILOPERATIONKEEP) ? (RwUInt32)rwSTENCILOPERATIONZERO
		                                                  : (RwUInt32)rwSTENCILOPERATIONKEEP;
	case LS_SHADE:
		return (target == (RwUInt32)rwSHADEMODEFLAT) ? (RwUInt32)rwSHADEMODEGOURAUD
		                                            : (RwUInt32)rwSHADEMODEFLAT;
	case LS_IDENTITY:
		return (target == 0xFFFFFFFFu) ? 0u : 0xFFFFFFFFu;
	}
	return target ^ 1u;
}

// Device-truth target for one column: the raw device when it read back, the
// driver cache otherwise. Never invents a pre-pass value.
static bool
LegacySync_Target(const LegacySyncLeg &pre, DWORD *out)
{
	if(pre.l3ok){
		*out = pre.l3;	// device truth: the layer that rasterises
		return true;
	}
	if(pre.l2ok){
		*out = pre.l2;
		return true;
	}
	return false;
}

// Phase 1 of one column: L1 (rw cache) then L2 (RW D3D9 driver cache). Both
// are DEFERRED in RW 3.6 - LegacySync_Reconcile runs LegacySync_Flush()
// between this phase and the raw L3 pins, so nothing written here has reached
// the device when this returns. Returns 1 when any layer was written.
static int
LegacySync_ApplyL12(ScState col, LegacySyncShape shape, const LegacySyncLeg &pre)
{
	const D3DRENDERSTATETYPE d3d = stateD3D(col);
	if(d3d == D3DRS_FORCE_DWORD)
		return 0;

	DWORD target;
	if(!LegacySync_Target(pre, &target))
		return 0;

	int wrote = 0;

	// L1: rw cache follows the device truth through its twin. Only written
	// when it differs (or the read failed -> park-and-set), so a healthy
	// pass is untouched and the pass's own later sets still transition.
	const RwRenderState rw = stateL1(col);
	if(rw != rwRENDERSTATENARENDERSTATE){
		RwUInt32 rwTarget = 0;
		if(LegacySync_RwValue(shape, target, &rwTarget)){
			if(pre.l1ok){
				if(pre.l1 != (DWORD)rwTarget){
					RwRenderStateSet(rw, (void*)rwTarget);
					wrote = 1;
				}
			}else{
				RwRenderStateSet(rw, (void*)LegacySync_Park(shape, rwTarget));
				RwRenderStateSet(rw, (void*)rwTarget);
				wrote = 1;
			}
		}
	}
	// L2: RW D3D9 driver cache (0x7FC2D0 stages pending[] + the dirty list).
	if(!pre.l2ok || pre.l2 != target){
		RwD3D9SetRenderState((RwUInt32)d3d, (RwUInt32)target);
		wrote = 1;
	}
	return wrote;
}

// Phase 2 of one column: raw device pin (the layer an applied[]-gated flush
// cannot repair by itself). Runs only AFTER LegacySync_Flush(), so the dirty
// list can no longer push a stale desired[] value back over the pin at the
// next pre-draw flush. Returns 1 when the device was pinned.
static int
LegacySync_ApplyL3(ScState col, const LegacySyncLeg &pre)
{
	IDirect3DDevice9 *dev = d3d9device;
	const D3DRENDERSTATETYPE d3d = stateD3D(col);
	if(!dev || d3d == D3DRS_FORCE_DWORD)
		return 0;

	DWORD target;
	if(!LegacySync_Target(pre, &target))
		return 0;

	if(!pre.l3ok || pre.l3 != target){
		pipeL3Set(d3d, target);
		return 1;
	}
	return 0;
}

// Stage-0 texture raster: L1 truth is the rw cache raster, re-bound to the
// device through a park-and-set (the cache cannot swallow the transition).
// Returns 1 when a definite mismatch was seen (ras NULL vs device bound or
// vice versa); the moderate re-bind on two non-null pointers is not counted
// because raster->D3D identity is not observable here.
//
// RW 3.6 texture-alpha coupling (exe verified): RwD3D9's VERTEXALPHAENABLE
// handler (0x7FE0A0) only queues D3DRS_ALPHABLENDENABLE when the per-stage
// texture-alpha latch [0xC9A4EC] is 0; when the latch is 1 (stage-0 raster
// has alpha, set/cleared only by the stage-0 worker 0x7FDCD0 on a real cache
// transition) the VERTEXALPHAENABLE write sets the L1 cache and returns with
// NO ALPHABLENDENABLE write. A NULL stage-0 raster whose L1 cache is already
// NULL makes the exe's own TEXTURERASTER(NULL) a worker no-op, so the latch
// can stay 1 and the pass's VERTEXALPHA(TRUE) would be silently skipped with
// ALPHABLENDENABLE still 0 (black composite). Therefore the NULL path always
// forces a non-NULL -> NULL L1 transition (white park) so the worker clears
// the latch, even when the device texture already reads NULL. On the non-NULL
// path the park-to-NULL leg clears the latch and the exe's TEXTURERASTER(NULL)
// clears it again after the re-bind.
//
// wroteL12 reports whether any rw cache write was made (the caller must flush
// before pinning L3 or reading the device again); parked reports whether a
// real cache-different transition actually ran - the evidence used to decide
// whether the latch still needs the guarded write below. needL3Null defers the
// raw stage-0 unbind to the post-flush L3 phase: it is an L3 pin and must not
// land between an L1 write and its flush.
static int
LegacySync_ApplyTexture(bool *wroteL12, bool *parked, bool *needL3Null)
{
	*wroteL12 = false;
	*parked = false;
	*needL3Null = false;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return 0;
	RwUInt32 raw = 0xFFFFFFFFu;
	if(RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &raw) == FALSE)
		return 0;
	RwRaster *ras = (raw == 0xFFFFFFFFu) ? NULL : (RwRaster *)raw;

	IDirect3DBaseTexture9 *devTex = NULL;
	dev->GetTexture(0, &devTex);

	const int mismatch = (ras == NULL) ? (devTex != NULL ? 1 : 0)
	                                   : (devTex == NULL ? 1 : 0);

	RwRaster *white = gpWhiteTexture ? gpWhiteTexture->raster : NULL;
	if(ras == NULL){
		// Force the L1 NULL -> non-NULL -> NULL transition even when the
		// device already reads NULL: the worker's final NULL leg clears the
		// VERTEXALPHAENABLE alpha latch. Without a park raster the latch
		// cannot be cleared through the rw cache (raw SetTexture does not
		// touch it); the device unbind below still repairs L3.
		if(white){
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)white);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
			*wroteL12 = true;
			*parked = true;
		}
		if(devTex || white)
			*needL3Null = true;	// raw unbind: NULL through cache NULL is not a device repair, deferred to L3 phase
	}else{
		// Park to NULL then re-bind L1's raster: forces the rw cache
		// transition and therefore the device SetTexture.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)ras);
		*wroteL12 = true;
		*parked = true;
	}
	if(devTex)
		devTex->Release();
	return mismatch;
}

// Raw stage-0 unbind (L3): runs in the L3 phase, after LegacySync_Flush(),
// exactly like every other raw pin - the L1 raster already reads NULL by then,
// so the flush cannot re-bind over it.
static void
LegacySync_ApplyTextureL3(bool needNull)
{
	if(!needNull)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev)
		dev->SetTexture(0, NULL);
}

// Scoped guarded write for the latch only: exactly one dword, only at pass
// entry, and only when the real cache-different transition could not be proven
// to have cleared it. One one-shot [LegacySync] receipt names the reason.
// Returns true when the write landed.
static bool
LegacySync_GuardLatch(const char *reason)
{
	bool wrote = false;
	__try{
		*(volatile DWORD *)kRsAlphaLatch = 0;
		wrote = true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		wrote = false;
	}
	if(dbglog_first("legacysync_latch_guard"))
		Shadows_Receiptf(NULL, "[LegacySync] latch guard: %s write 0 -> [0x%08X] at pass entry "
		       "(reason: %s) so 0x71141B VERTEXALPHA(TRUE) queues ALPHABLENDENABLE=1",
		       wrote ? "scoped" : "FAILED", (unsigned)kRsAlphaLatch, reason);
	return wrote;
}

// Site tag: the same reconcile now runs at the stencil pass entry and at both
// decal pass entries (0x708300 static, 0x70A960 stored). One bounded gate per
// site (first 4 passes, then on-change at most once per 2 s), so each site's
// pre state is recorded without one site starving the others; #%u stays the
// global reconcile ordinal.
enum LegacySyncSite {
	LSS_STENCIL = 0,
	LSS_DECAL_STATIC = 1,
	LSS_DECAL_STORED = 2,
	LSS_COUNT = 3
};
static const char *const kLegacySyncSiteNames[LSS_COUNT] = {
	"stencil", "decal_static", "decal_stored"
};
static unsigned s_legacySyncRuns = 0;
struct LegacySyncSiteGate
{
	unsigned logged;
	bool haveSig;
	DWORD lastSig;
	DWORD lastMs;
};
static LegacySyncSiteGate s_legacySyncGates[LSS_COUNT] = { { 0, false, 0, 0 } };

static void
LegacySync_FmtLeg(const LegacySyncLeg &leg, char *buf, size_t cap)
{
	char a[16], b[16], c[16];
	if(leg.l1ok) snprintf(a, sizeof(a), "%u", (unsigned)leg.l1); else snprintf(a, sizeof(a), "?");
	if(leg.l2ok) snprintf(b, sizeof(b), "%u", (unsigned)leg.l2); else snprintf(b, sizeof(b), "?");
	if(leg.l3ok) snprintf(c, sizeof(c), "%u", (unsigned)leg.l3); else snprintf(c, sizeof(c), "?");
	snprintf(buf, cap, "%s|%s|%s", a, b, c);
}

// Raw-slot column for the receipt: "?" when the SEH-guarded read faulted.
static void
LegacySync_FmtRaw(bool ok, DWORD v, char *buf, size_t cap)
{
	if(ok) snprintf(buf, cap, "%u", (unsigned)v);
	else   snprintf(buf, cap, "?");
}

// One more value folded into the on-change signature (same FNV mix as the six
// logged columns), so a latch / dirty / desired[] move re-arms the bounded
// receipt instead of hiding behind the six-column gate.
static void
LegacySync_SigMix(DWORD *sig, bool ok, DWORD v)
{
	*sig = (*sig ^ (ok ? v : 0xFFFFFFFFu)) * 16777619u;
}

// ---------------------------------------------------------------------------
// [DecalState] pass-entry snapshot (decal sites only, read-only)
// ---------------------------------------------------------------------------
// Records the decal-relevant state dims that kLegacySyncStates and kDecalWant
// do not carry: the alpha-test triple (raw device + rw cache func/ref), ZFUNC,
// the fixed-function stage-0 texture ops, D3DRS_TEXTUREFACTOR and the bound
// stage-0 texture. Captured at the very top of the reconcile, BEFORE any of
// this file's writes, so the [DecalState] line is the truth the pass's own
// draw would have inherited had the hook not run - the "before draw" evidence
// for the class-B investigation (stage-0 SELECTARG2/MODULATE2X/TFACTOR
// pollution renders the shadow texture flat black or double-dark; alpha-func
// pollution plus the RW VERTEXALPHA->ALPHATESTENABLE coupling cuts the soft
// shadow ramp into stippled edges).
// tf and s0 pointer are PRINTED but kept out of the change signature: both
// move every frame (weather texture factor, per-batch texture bind) and must
// not re-arm the bounded first-4/change-only gate.
struct DecalStateSnap
{
	bool ok;
	DWORD atEn, atRef, atFunc;
	bool rwFuncOk, rwRefOk;
	DWORD rwFunc, rwRef;
	DWORD zf;
	DWORD s0cop, s0aop, s0ca1, s0ca2, s0aa1, s0aa2;
	DWORD tf;
	const void *s0tex;
};

static void
DecalState_Capture(DecalStateSnap *s)
{
	memset(s, 0, sizeof(*s));
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	s->ok = true;
	DWORD v;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHATESTENABLE, &v))) s->atEn   = v;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHAREF,        &v))) s->atRef  = v;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_ALPHAFUNC,       &v))) s->atFunc = v;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC,           &v))) s->zf     = v;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_TEXTUREFACTOR,   &v))) s->tf     = v;
	RwUInt32 rv = 0;
	const RwRenderState rwFunc = stateL1(SC_AlphaFunc);
	s->rwFuncOk = rwFunc != rwRENDERSTATENARENDERSTATE
		&& RwRenderStateGet(rwFunc, &rv) != FALSE;
	s->rwFunc = rv;
	rv = 0;
	const RwRenderState rwRef = stateL1(SC_AlphaRef);
	s->rwRefOk = rwRef != rwRENDERSTATENARENDERSTATE
		&& RwRenderStateGet(rwRef, &rv) != FALSE;
	s->rwRef = rv;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLOROP,   &v))) s->s0cop = v;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAOP,   &v))) s->s0aop = v;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLORARG1, &v))) s->s0ca1 = v;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_COLORARG2, &v))) s->s0ca2 = v;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &v))) s->s0aa1 = v;
	if(SUCCEEDED(dev->GetTextureStageState(0, D3DTSS_ALPHAARG2, &v))) s->s0aa2 = v;
	IDirect3DBaseTexture9 *tex = NULL;
	if(SUCCEEDED(dev->GetTexture(0, &tex)) && tex){
		s->s0tex = (const void *)tex;
		tex->Release();
	}
}

static void
LegacySync_Reconcile(int site)
{
	if(!d3d9device)
		return;
	if(site < 0 || site >= LSS_COUNT)
		site = LSS_STENCIL;
	const char *siteName = kLegacySyncSiteNames[site];
	const int n = (int)(sizeof(kLegacySyncStates) / sizeof(kLegacySyncStates[0]));
	const bool decalSite = (site == LSS_DECAL_STATIC || site == LSS_DECAL_STORED);
	// Always reconcile against full device truth (L1/L2/L3) — the wave-1
	// Nth-only L3 slim missed raw-writer drift (cloud batch src/dst 5/6 while
	// rw/drv caches said additive 2/2) and produced black squares/ghost clouds.
	const unsigned l3Tick = ++s_legacySyncL3Reconcile;
	(void)l3Tick;
	(void)decalSite;
	const bool forceL3 = true;
	LegacySyncLeg pre[16];
	int preDrift = 0;
	for(int i = 0; i < n; i++){
		LegacySync_ReadLeg(kLegacySyncStates[i].col, pre[i], forceL3);
		if(!LegacySync_LegAgrees(pre[i]))
			preDrift++;
	}

	// [DecalState] snapshot BEFORE any of our writes: pass-entry truth of the
	// dims neither the 16-column reconcile nor kDecalWant carry (stage ops,
	// texture factor, texture bind, ZFUNC) plus the alpha-test triple the
	// semantic block below is about to repair.
	DecalStateSnap ds;
	if(decalSite)
		DecalState_Capture(&ds);

	// Stage-0 texture-alpha latch BEFORE any of our writes: pass-entry truth.
	DWORD latchBefore = 0xFFFFFFFFu;
	const bool latchBeforeOk = LegacySync_RawRead(kRsAlphaLatch, &latchBefore);

	// Phase 1: every L1/L2 write (both deferred by RW 3.6).
	int wroteL12 = 0;
	int fixed = 0;
	bool texWrote = false;
	bool texParked = false;
	bool texNeedNull = false;
	// Avoid recompute if state already canonical (no drift detected).
	if(preDrift != 0){
		for(int i = 0; i < n; i++)
			wroteL12 += LegacySync_ApplyL12(kLegacySyncStates[i].col,
			                                kLegacySyncStates[i].shape, pre[i]);
		fixed = wroteL12;
		fixed += LegacySync_ApplyTexture(&texWrote, &texParked, &texNeedNull);
		if(texWrote)
			wroteL12++;

		// After ANY L1/L2 write: commit the deferred dirty list BEFORE the raw L3
		// pins and before the device is read again (L1 -> L2 -> flush -> L3).
		if(wroteL12)
			LegacySync_Flush();
	}

	// Latch guarantee at pass entry. The park transition above is the real
	// proof and is read back AFTER the flush (covers both the synchronous and
	// the deferred stage-0 worker); only when it cannot be proven to have
	// cleared the latch does the scoped guarded write run - one dword, one
	// one-shot receipt naming the reason.
	DWORD latchAfter = 0xFFFFFFFFu;
	bool latchAfterOk = LegacySync_RawRead(kRsAlphaLatch, &latchAfter);
	if(!latchAfterOk || latchAfter != 0){
		const char *reason = !latchAfterOk
			? "latch dword unreadable - cache-different transition not provable"
			: (!texParked
				? "gpWhiteTexture NULL - no cache-different stage-0 transition available"
				: "stage-0 worker left latch=1 after the park transition");
		LegacySync_GuardLatch(reason);
		latchAfterOk = LegacySync_RawRead(kRsAlphaLatch, &latchAfter);
	}

	// Phase 2: raw device pins, now safe (the dirty list is already committed,
	// so a later pre-draw flush cannot push a stale desired[] over them).
	if(preDrift != 0){
		for(int i = 0; i < n; i++)
			fixed += LegacySync_ApplyL3(kLegacySyncStates[i].col, pre[i]);
		LegacySync_ApplyTextureL3(texNeedNull);
	}

	// Decal semantic enforcement (class-B black-blob fix): LegacySync reconciles
	// L1/L2/L3 to device truth but does NOT enforce semantic correctness. When all
	// layers agree blend is OFF (0|0|0) at a decal pass entry, reconciliation is a
	// no-op and the shadow decal draws opaque black (blend off + alpha-cut
	// stipple texture = solid/stippled black blobs). For decal sites only, force
	// the minimum shadow-decal composite state. Two groups:
	//   bits 0-4 (kept stable vs the first DecalFix build):
	//     blend ON, SRCALPHA/INVSRCALPHA, ZWRITE OFF, ZENABLE ON - the composite
	//     state both passes render with (SetRenderModeForShadowType DEFAULT).
	//   bits 5-8 (added here): the alpha-test triple + fog at the values the
	//     pass itself declares at entry - gta-reversed Shadows.cpp
	//     RenderStaticShadows (0x708300, lines 558-563) and RenderStoredShadows
	//     (0x70A960, lines 772-779) both write rwRENDERSTATEALPHATESTFUNCTIONREF
	//     NULL and rwRENDERSTATEFOGENABLE FALSE. Those are RwRenderStateSet
	//     writes: when the L1 cache already reads NULL/FALSE the write is a
	//     cache-hit no-op and the DEVICE keeps the polluted value (aref 64 from
	//     main_misc's temporary two-layer alpha, afunc LESS/EQUAL from an FF
	//     pipe, fog TRUE from weather) - the same three-layer desync class that
	//     produces the black blobs. Forcing exactly the values the pass
	//     declares repairs the desync without inventing semantics.
	//   SC_AlphaFunc want is D3DCMP_ALWAYS, NOT an exe-written value (the exe
	//   writes only the REF): ALWAYS keeps RW's VERTEXALPHAENABLE coupling from
	//   re-deriving D3DRS_ALPHATESTENABLE = (afunc != ALWAYS) after our pin
	//   (SP_ShadowVolume rationale, state_profiles.cpp:155-161). Visually
	//   identical to the vanilla inherited GREATER@ref0: under
	//   SRCALPHA/INVSRCALPHA an alpha-0 texel leaves the destination unchanged
	//   whether it is discarded by the test or drawn at 0 source alpha.
	// Never touches stencil site; never runs in legacyFaithful (caller already
	// guards). Bounded receipt on change. Per-pass cost: <=9 three-layer reads
	// plus writes only on drift (the table is a no-op when all legs agree).
	if(decalSite){
		struct DecalWant { ScState col; LegacySyncShape shape; DWORD want; const char *name; };
		// mask bit i == table index i. KEEP 0-4 stable: existing [DecalFix]
		// logs read mask=0x8 as zw.
		static const DecalWant kDecalWant[] = {
			{ SC_BlendEnable,      LS_BOOL,      1u, "blend" },
			{ SC_SrcBlend,         LS_BLEND,     (DWORD)D3DBLEND_SRCALPHA,    "src"  },
			{ SC_DestBlend,        LS_BLEND,     (DWORD)D3DBLEND_INVSRCALPHA, "dst"  },
			{ SC_ZWrite,           LS_BOOL,      0u, "zw"   },
			{ SC_ZEnable,          LS_BOOL,      1u, "zen"  },
			{ SC_AlphaFunc,        LS_ALPHAFUNC, (DWORD)D3DCMP_ALWAYS, "afunc" },
			{ SC_AlphaRef,         LS_IDENTITY,  0u, "aref" },
			{ SC_AlphaTestEnable,  LS_BOOL,      0u, "atest" },
			{ SC_FogEnable,        LS_BOOL,      0u, "fog"  },
		};
		static const int kDecalWantN = (int)(sizeof(kDecalWant)/sizeof(kDecalWant[0]));
		int semFixed = 0;
		DWORD semMask = 0;
		int semWroteL12 = 0;
		for(int i = 0; i < kDecalWantN; i++){
			LegacySyncLeg cur;
			// Decal fixes need full device truth (task: keep full device truth
			// on suspect columns and decal fixes).
			LegacySync_ReadLeg(kDecalWant[i].col, cur, true);
			const DWORD want = kDecalWant[i].want;
			// L1 holds the rw twin of the want, which differs from the raw
			// D3D value for LS_ALPHAFUNC (rw ALWAYS=7 vs D3DCMP ALWAYS=8);
			// compare each layer against its own domain. A column with no rw
			// twin (SC_AlphaTestEnable) is judged on L2/L3 only, or the dead
			// L1 read would force it on every pass.
			const RwRenderState rw = stateL1(kDecalWant[i].col);
			RwUInt32 rwWant = 0;
			const bool hasRw = rw != rwRENDERSTATENARENDERSTATE
				&& LegacySync_RwValue(kDecalWant[i].shape, want, &rwWant);
			const bool need =
				(hasRw && (!cur.l1ok || cur.l1 != (DWORD)rwWant))
				|| !cur.l2ok || cur.l2 != want
				|| !cur.l3ok || cur.l3 != want;
			if(!need) continue;
			// L1/L2: write desired value directly (not device-truth).
			if(hasRw){
				if(!cur.l1ok || cur.l1 != (DWORD)rwWant){
					if(!cur.l1ok){
						RwRenderStateSet(rw, (void*)LegacySync_Park(kDecalWant[i].shape, rwWant));
						RwRenderStateSet(rw, (void*)rwWant);
					}else{
						RwRenderStateSet(rw, (void*)rwWant);
					}
					semWroteL12++;
				}
			}
			const D3DRENDERSTATETYPE d3d = stateD3D(kDecalWant[i].col);
			if(d3d != D3DRS_FORCE_DWORD && (!cur.l2ok || cur.l2 != want)){
				RwD3D9SetRenderState((RwUInt32)d3d, (RwUInt32)want);
				semWroteL12++;
			}
			semMask |= (1u << i);
			semFixed++;
		}
		if(semWroteL12)
			LegacySync_Flush();
		// L3 pin after flush so deferred dirty list cannot overwrite it.
		for(int i = 0; i < kDecalWantN; i++){
			if(!(semMask & (1u << i))) continue;
			const D3DRENDERSTATETYPE d3d = stateD3D(kDecalWant[i].col);
			if(d3d == D3DRS_FORCE_DWORD) continue;
			IDirect3DDevice9 *dev = d3d9device;
			if(!dev) continue;
			DWORD dv = 0xFFFFFFFFu;
			const bool ok = SUCCEEDED(dev->GetRenderState(d3d, &dv));
			if(!ok || dv != kDecalWant[i].want)
				pipeL3Set(d3d, kDecalWant[i].want);
		}
		if(semFixed > 0 && dbglog_throttle("decal_semantic_fix")){
			LegacySyncLeg b, s, d, zw, ze;
			LegacySync_ReadLeg(SC_BlendEnable, b, true);
			LegacySync_ReadLeg(SC_SrcBlend, s, true);
			LegacySync_ReadLeg(SC_DestBlend, d, true);
			LegacySync_ReadLeg(SC_ZWrite, zw, true);
			LegacySync_ReadLeg(SC_ZEnable, ze, true);
			// at(en/af/ar): raw device legs of the alpha-test triple after
			// the force (rw-side before/after is in [DecalState]).
			DecalStateSnap dsa;
			DecalState_Capture(&dsa);
			Shadows_Receiptf(NULL,
				"[DecalFix] site=%s f=%u forced=%d mask=0x%X after blend=%u|%u|%u src=%u|%u|%u dst=%u|%u|%u zw=%u|%u|%u zen=%u|%u|%u at(en=%u af=%u ar=%u)",
				siteName, (unsigned)RWSRCGLOBAL(renderFrame), semFixed, (unsigned)semMask,
				(unsigned)b.l1,(unsigned)b.l2,(unsigned)b.l3,
				(unsigned)s.l1,(unsigned)s.l2,(unsigned)s.l3,
				(unsigned)d.l1,(unsigned)d.l2,(unsigned)d.l3,
				(unsigned)zw.l1,(unsigned)zw.l2,(unsigned)zw.l3,
				(unsigned)ze.l1,(unsigned)ze.l2,(unsigned)ze.l3,
				(unsigned)dsa.atEn, (unsigned)dsa.atFunc, (unsigned)dsa.atRef);
		}
	}

	// Deferred-state evidence for the receipt, read after the flush so it
	// describes the cache the pass inherits: L1 VERTEXALPHAENABLE plus the raw
	// RW 3.6 slots for D3DRS_ALPHABLENDENABLE and the dirty list.
	RwUInt32 vtxRaw = 0xFFFFFFFFu;
	const RwRenderState vtxRw = stateL1(SC_BlendEnable);
	const bool vtxOk = vtxRw != rwRENDERSTATENARENDERSTATE
		&& RwRenderStateGet(vtxRw, &vtxRaw) != FALSE;
	DWORD des = 0xFFFFFFFFu, app = 0xFFFFFFFFu, dirty = 0xFFFFFFFFu;
	const bool desOk = LegacySync_RawRead(kRsDesiredBase + kRsAlphaBlend * 8u, &des);
	const bool appOk = LegacySync_RawRead(kRsAppliedBase + kRsAlphaBlend * 4u, &app);
	const bool dirtyOk = LegacySync_RawRead(kRsDirtyCount, &dirty);

	// Signature of the six logged columns before the sync plus the deferred-
	// state evidence: bounds the receipt to the first 4 passes plus on-change,
	// independent of frame rate and of the texture pointer. On-change is
	// additionally private-gated to one receipt per 2 s so an alternating
	// pre-pass state cannot log every stencil pass (the first 4 passes are
	// always logged, so the next run's evidence is never suppressed by the
	// gate).
	DWORD sig = 2166136261u;
	for(int i = 0; i < kLegacySyncLogCols && i < n; i++){
		sig = (sig ^ pre[i].l1) * 16777619u;
		sig = (sig ^ pre[i].l2) * 16777619u;
		sig = (sig ^ pre[i].l3) * 16777619u;
		sig = (sig ^ ((pre[i].l1ok ? 1u : 0u) | (pre[i].l2ok ? 2u : 0u)
		              | (pre[i].l3ok ? 4u : 0u))) * 16777619u;
	}
	LegacySync_SigMix(&sig, latchBeforeOk, latchBefore);
	LegacySync_SigMix(&sig, latchAfterOk, latchAfter);
	LegacySync_SigMix(&sig, vtxOk, (DWORD)vtxRaw);
	LegacySync_SigMix(&sig, desOk, des);
	LegacySync_SigMix(&sig, appOk, app);
	LegacySync_SigMix(&sig, dirtyOk, dirty);
	// [DecalState] dims re-arm the same gate (alpha-test triple, rw func/ref,
	// ZFUNC, stage-0 COLOROP/ALPHAOP). tf and s0 pointer stay out of the mix:
	// both move every frame and would pin the gate open at the 2 s cadence.
	if(decalSite && ds.ok){
		LegacySync_SigMix(&sig, true, ds.atEn);
		LegacySync_SigMix(&sig, true, ds.atRef);
		LegacySync_SigMix(&sig, true, ds.atFunc);
		LegacySync_SigMix(&sig, ds.rwFuncOk, ds.rwFunc);
		LegacySync_SigMix(&sig, ds.rwRefOk, ds.rwRef);
		LegacySync_SigMix(&sig, true, ds.zf);
		LegacySync_SigMix(&sig, true, ds.s0cop);
		LegacySync_SigMix(&sig, true, ds.s0aop);
	}
	const unsigned run = ++s_legacySyncRuns;
	const DWORD now = GetTickCount();
	LegacySyncSiteGate &gate = s_legacySyncGates[site];
	const bool changed = !gate.haveSig || sig != gate.lastSig;
	const bool log = (gate.logged < 4)
		|| (changed && (DWORD)(now - gate.lastMs) >= 2000u);
	if(log){
		// Post-sync device reads only when logging: every write and flush above
		// has landed first. Use full L3 truth for the receipt.
		LegacySyncLeg post[16];
		for(int i = 0; i < n; i++)
			LegacySync_ReadLeg(kLegacySyncStates[i].col, post[i], true);
		char preTxt[6][32], postTxt[6][32];
		for(int i = 0; i < kLegacySyncLogCols && i < n; i++){
			LegacySync_FmtLeg(pre[i], preTxt[i], sizeof(preTxt[i]));
			LegacySync_FmtLeg(post[i], postTxt[i], sizeof(postTxt[i]));
		}
		char latchB[16], latchA[16], latchTxt[40], vtxTxt[16];
		char desTxt[16], appTxt[16], dirtyTxt[16];
		LegacySync_FmtRaw(latchBeforeOk, latchBefore, latchB, sizeof(latchB));
		LegacySync_FmtRaw(latchAfterOk, latchAfter, latchA, sizeof(latchA));
		snprintf(latchTxt, sizeof(latchTxt), "%s->%s", latchB, latchA);
		LegacySync_FmtRaw(vtxOk, (DWORD)vtxRaw, vtxTxt, sizeof(vtxTxt));
		LegacySync_FmtRaw(desOk, des, desTxt, sizeof(desTxt));
		LegacySync_FmtRaw(appOk, app, appTxt, sizeof(appTxt));
		LegacySync_FmtRaw(dirtyOk, dirty, dirtyTxt, sizeof(dirtyTxt));
		Shadows_Receiptf(NULL,
			"[LegacySync] #%u site=%s f=%u drift=%d fixed=%d "
			"before blend=%s src=%s dst=%s zw=%s zen=%s stencil=%s "
			"after blend=%s src=%s dst=%s zw=%s zen=%s stencil=%s "
			"latch=%s vtx=%s des27=%s app27=%s dirty=%s",
			run, siteName, (unsigned)RWSRCGLOBAL(renderFrame), preDrift, fixed,
			preTxt[0], preTxt[1], preTxt[2], preTxt[3], preTxt[4], preTxt[5],
			postTxt[0], postTxt[1], postTxt[2], postTxt[3], postTxt[4], postTxt[5],
			latchTxt, vtxTxt, desTxt, appTxt, dirtyTxt);
		// [DecalState]: the "before draw" truth of the dims the two receipts
		// above do not carry. Same gate as the [LegacySync] line (first 4 per
		// site + on-change at most once per 2 s). Pre-fix values: the capture
		// ran before every write this function makes.
		if(decalSite && ds.ok){
			char rwf[16], rwr[16];
			LegacySync_FmtRaw(ds.rwFuncOk, ds.rwFunc, rwf, sizeof(rwf));
			LegacySync_FmtRaw(ds.rwRefOk, ds.rwRef, rwr, sizeof(rwr));
			Shadows_Receiptf(NULL,
				"[DecalState] site=%s f=%u atest(en=%u ref=%u func=%u) rwfunc=%s rwref=%s "
				"zf=%u s0cop=%u s0aop=%u ca=%u|%u aa=%u|%u tf=0x%08X s0=%p "
				"(pre-fix inherited)",
				siteName, (unsigned)RWSRCGLOBAL(renderFrame),
				(unsigned)ds.atEn, (unsigned)ds.atRef, (unsigned)ds.atFunc,
				rwf, rwr, (unsigned)ds.zf,
				(unsigned)ds.s0cop, (unsigned)ds.s0aop,
				(unsigned)ds.s0ca1, (unsigned)ds.s0ca2,
				(unsigned)ds.s0aa1, (unsigned)ds.s0aa2,
				(unsigned)ds.tf, ds.s0tex);
		}
		gate.lastSig = sig;
		gate.haveSig = true;
		gate.lastMs = now;
		gate.logged++;
	}
}

static char (__cdecl *s_legacySyncTrampoline)(void) = NULL;
static bool s_legacySyncInstalled = false;

static char __cdecl
ShadowLegacySync_hook(void)
{
	// W9: legacyFaithful bypass - just trampoline.
	if(lf_win()){
		if(s_legacySyncTrampoline)
			return s_legacySyncTrampoline();
		return 0;
	}
	__try{
		LegacySync_Reconcile(LSS_STENCIL);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("legacysync_reconcile_fault"))
			Shadows_Receiptf(NULL, "[LegacySync] reconcile raised - shadow pass runs vanilla-plain");
	}
	if(s_legacySyncTrampoline)
		return s_legacySyncTrampoline();
	return 0;
}

static void
ShadowContract_InstallLegacySync(void)
{
	if(s_legacySyncInstalled)
		return;
	s_legacySyncInstalled = true;

	// Chain receipt (same shape as the contract-on entry hooks).
	ShadowContract_LogChain(kStencilPassAddr, 0, ShadowContract_RuntimeBranch(kStencilPassAddr), "no");

	// Exact same prologue verification as ShadowContract_InstallStencilPass:
	// 83 EC 18 B9 00 AE A9 00 (sub esp,18h; mov ecx,0A9AE00h) + the E8 of
	// the following call. A mismatch (another exe build, or another mod's
	// entry hook) leaves the entry byte-identical and keeps the vanilla pass.
	if(memcmp((const void *)kStencilPassAddr, kStencilHead, kStencilCopied) != 0
	   || *(const BYTE *)(kStencilPassAddr + kStencilCopied) != 0xE8){
		Shadows_Receiptf(NULL, "[LegacySync] stencil pass 0x%08X prologue MISMATCH - hook SKIPPED (vanilla pass kept)",
			(unsigned)kStencilPassAddr);
		return;
	}

	BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE,
		PAGE_EXECUTE_READWRITE);
	if(!tramp){
		Shadows_Receiptf(NULL, "[LegacySync] stencil pass trampoline VirtualAlloc FAILED - hook SKIPPED");
		return;
	}
	memcpy(tramp, (const void *)kStencilPassAddr, kStencilCopied);
	tramp[kStencilCopied] = 0xE9;
	*(int *)(tramp + kStencilCopied + 1) =
		(int)((kStencilPassAddr + kStencilCopied)
			- ((intptr_t)tramp + kStencilPrologueLen));
	FlushInstructionCache(GetCurrentProcess(), tramp, kStencilPrologueLen);
	s_legacySyncTrampoline = (char (__cdecl *)(void))tramp;

	InjectHook(kStencilPassAddr, ShadowLegacySync_hook, PATCH_JUMP);
	// Verify the patch landed (InjectHook is silent on a verify/VirtualProtect
	// refusal); only a confirmed E9 keeps the trampoline latched as installed.
	if(*(const volatile BYTE *)kStencilPassAddr != 0xE9){
		Shadows_Receiptf(NULL, "[LegacySync] stencil pass 0x%08X entry patch FAILED (op=%02X) - hook SKIPPED "
		       "(vanilla path kept)", (unsigned)kStencilPassAddr,
		       (unsigned)*(const volatile BYTE *)kStencilPassAddr);
		s_legacySyncTrampoline = NULL;
		VirtualFree(tramp, 0, MEM_RELEASE);
		return;
	}
	Shadows_Receiptf(NULL, "[LegacySync] stencil pass 0x%08X hooked at entry via trampoline %p "
	       "(legacy state sync, shadowContractEnable=0)", (unsigned)kStencilPassAddr, tramp);
}

// ---------------------------------------------------------------------------
// Static decal pass hook (0x708300) - CShadows::RenderStaticShadows
// ---------------------------------------------------------------------------
// gta_sa.exe 1.0 US prologue, read from the exe:
//   A1 24 7B C9 00    mov eax, ds:[0xC97B24]   ; RW engine instance
//   83 EC 18          sub esp, 18h
//   53                push ebx
// The first 8 bytes are complete instructions, so the trampoline replays them
// and jumps back to 0x708308 - the same pattern as the stencil pass above.
//
// Why the callee and not the call sites: 0x53E0C3 is redirected by
// SilentPatchSA.asi before this plugin installs (runtime owner
// SilentPatchSA.asi+0xDD00, exe file still E8->0x708300) and its wrapper
// eventually calls this entry; 0x53DDE4 calls it directly. One entry hook
// covers every caller. The call sites stay diagnostics only (see install).
//
// InterceptCall is not usable on the entry: it only rewrites the rel32 of an
// existing E8/E9 branch (MemoryMgr.h HookVerifySite) and this entry starts
// with A1. The verified trampoline is the entry-hook equivalent.
static const DWORD kStaticPassAddr = 0x708300;
static const int kStaticCopied = 8;
static const BYTE kStaticHead[8] = { 0xA1, 0x24, 0x7B, 0xC9, 0x00, 0x83, 0xEC, 0x18 };
static const int kStaticPrologueLen = 13;	// 8 copied + E9 rel32

// ---------------------------------------------------------------------------
// Legacy state sync at the decal pass entries (shadowContractEnable=0)
// ---------------------------------------------------------------------------
// The two stored-shadow decal passes have no entry sync in legacy mode:
//   0x708300 CShadows::RenderStaticShadows  (same entry the static hook uses)
//   0x70A960 CShadows::RenderStoredShadows
// Neither takes arguments (every caller - 0x53E0C3/0x53DDE4 static and
// 0x53E0C8/0x53DDF2 stored - issues a plain call with no stack args and the
// functions read none of the incoming EAX/ECX/EDX): 0x708300 starts
// A1 24 7B C9 00 83 EC 18 (mov eax, ds:[0xC97B24]; sub esp,18h) then push
// ebx; 0x70A960 starts 55 8B EC 83 E4 F8 81 EC F0 00 00 00 (push ebp;
// mov ebp,esp; and esp,-8; sub esp,0F0h) then mov eax, ds:[0xC97B24].
// Both prologues are complete instructions (8 and 12 bytes), so the same
// verified trampoline pattern as 0x7113B0 replays them and is called as a
// no-argument cdecl continuation: the extra hook return address sits below
// the frame, where neither function reads an argument, and the epilogue
// returns into the hook which returns to the original caller.
//
// The reconcile is identical to the stencil entry (16 columns -> flush ->
// latch guarantee -> L3), tagged site=decal_static / site=decal_stored, and
// lf_win() bypasses it to the trampoline. Installed only in the off branch.
static const DWORD kStoredPassAddr = 0x70A960;
static const int kStoredCopied = 12;
static const BYTE kStoredHead[12] = {
	0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC, 0xF0, 0x00, 0x00, 0x00
};
static const int kStoredPrologueLen = 17;	// 12 copied + E9 rel32

typedef void (__cdecl *LegacySyncVoidFn)(void);
static LegacySyncVoidFn s_legacyDecalStaticTramp = NULL;
static LegacySyncVoidFn s_legacyDecalStoredTramp = NULL;

static void __cdecl
ShadowLegacyDecalStatic_hook(void)
{
	if(lf_win()){
		if(s_legacyDecalStaticTramp)
			s_legacyDecalStaticTramp();
		return;
	}
	__try{
		LegacySync_Reconcile(LSS_DECAL_STATIC);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("legacysync_reconcile_fault_decal_static"))
			Shadows_Receiptf(NULL, "[LegacySync] reconcile raised (site=decal_static) - shadow pass runs vanilla-plain");
	}
	if(s_legacyDecalStaticTramp)
		s_legacyDecalStaticTramp();
}

static void __cdecl
ShadowLegacyDecalStored_hook(void)
{
	if(lf_win()){
		if(s_legacyDecalStoredTramp)
			s_legacyDecalStoredTramp();
		return;
	}
	__try{
		LegacySync_Reconcile(LSS_DECAL_STORED);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("legacysync_reconcile_fault_decal_stored"))
			Shadows_Receiptf(NULL, "[LegacySync] reconcile raised (site=decal_stored) - shadow pass runs vanilla-plain");
	}
	if(s_legacyDecalStoredTramp)
		s_legacyDecalStoredTramp();
}

// Byte-verified entry trampoline for one decal pass (same pattern and receipts
// as ShadowContract_InstallLegacySync): prologue bytes checked first, E9
// verified after InjectHook, free + skip on any mismatch.
static bool
LegacySync_InstallDecalEntry(const char *name, DWORD addr, const BYTE *head, int copied,
                             int prologueLen, LegacySyncVoidFn hook, LegacySyncVoidFn *trampOut)
{
	ShadowContract_LogChain(addr, 0, ShadowContract_RuntimeBranch(addr), "no");

	if(memcmp((const void *)addr, head, (size_t)copied) != 0
	   || !HookIsExecutable(addr) || !HookSpanCommitted(addr, copied + 5)){
		Shadows_Receiptf(NULL, "[LegacySync] %s pass 0x%08X prologue MISMATCH - hook SKIPPED (vanilla pass kept)",
			name, (unsigned)addr);
		return false;
	}

	BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE,
		PAGE_EXECUTE_READWRITE);
	if(!tramp){
		Shadows_Receiptf(NULL, "[LegacySync] %s pass trampoline VirtualAlloc FAILED - hook SKIPPED", name);
		return false;
	}
	memcpy(tramp, (const void *)addr, (size_t)copied);
	tramp[copied] = 0xE9;
	*(int *)(tramp + copied + 1) =
		(int)((addr + copied) - ((intptr_t)tramp + prologueLen));
	FlushInstructionCache(GetCurrentProcess(), tramp, (SIZE_T)prologueLen);

	InjectHook(addr, hook, PATCH_JUMP);
	if(*(const volatile BYTE *)addr != 0xE9){
		Shadows_Receiptf(NULL, "[LegacySync] %s pass 0x%08X entry patch FAILED (op=%02X) - hook SKIPPED "
		       "(vanilla path kept)", name, (unsigned)addr,
		       (unsigned)*(const volatile BYTE *)addr);
		VirtualFree(tramp, 0, MEM_RELEASE);
		return false;
	}
	*trampOut = (LegacySyncVoidFn)tramp;
	Shadows_Receiptf(NULL, "[LegacySync] %s pass 0x%08X hooked at entry via trampoline %p "
	       "(legacy state sync, shadowContractEnable=0)", name, (unsigned)addr, tramp);
	return true;
}

static void
ShadowContract_InstallLegacyDecalSync(void)
{
	static bool s_installed = false;
	if(s_installed)
		return;
	s_installed = true;

	LegacySync_InstallDecalEntry("decal_static", kStaticPassAddr, kStaticHead, kStaticCopied,
		kStaticPrologueLen, ShadowLegacyDecalStatic_hook, &s_legacyDecalStaticTramp);
	LegacySync_InstallDecalEntry("decal_stored", kStoredPassAddr, kStoredHead, kStoredCopied,
		kStoredPrologueLen, ShadowLegacyDecalStored_hook, &s_legacyDecalStoredTramp);
}

static void
ShadowContract_InstallStaticPass(void)
{
	if(s_staticEntryHooked)
		return;

	// Chain receipt for the entry first. expected=0: vanilla holds no branch
	// here (A1 = mov eax, ds:[0xC97B24]). found != 0 means another mod already
	// owns the entry; the prologue check below then refuses to install, so
	// this trampoline (callthrough=no) never bypasses that hook. Overlap stays
	// harmless in the other direction too: a mod that hooks the entry AFTER
	// us sees our E9 and chains to it if it chains at all.
	ShadowContract_LogChain(kStaticPassAddr, 0, ShadowContract_RuntimeBranch(kStaticPassAddr), "no");

	// A prologue that does not match is never patched: it is either another exe
	// build or another mod's entry hook (E9), which must keep owning the entry.
	if(memcmp((const void *)kStaticPassAddr, kStaticHead, kStaticCopied) != 0){
		Shadows_Receiptf(NULL, "[ShadowContract] static pass 0x%08X prologue MISMATCH - hook SKIPPED "
		       "(vanilla path kept)", (unsigned)kStaticPassAddr);
		return;
	}
	if(!HookVerifySite(kStaticPassAddr, PATCH_JUMP))
		return;	// logged by HookVerifySite, entry left untouched

	BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE,
		PAGE_EXECUTE_READWRITE);
	if(!tramp){
		Shadows_Receiptf(NULL, "[ShadowContract] static pass trampoline VirtualAlloc FAILED - hook SKIPPED");
		return;
	}
	memcpy(tramp, (const void *)kStaticPassAddr, kStaticCopied);
	tramp[kStaticCopied] = 0xE9;
	*(int *)(tramp + kStaticCopied + 1) =
		(int)((kStaticPassAddr + kStaticCopied)
			- ((intptr_t)tramp + kStaticPrologueLen));
	FlushInstructionCache(GetCurrentProcess(), tramp, kStaticPrologueLen);

	InjectHook(kStaticPassAddr, ShadowStaticEntry_hook, PATCH_JUMP);
	s_staticTramp = (void (*)(void))tramp;
	s_staticEntryHooked = true;
	Shadows_Receiptf(NULL, "[ShadowContract] static pass 0x%08X hooked at entry via trampoline %p "
	       "(all RenderStaticShadows callers covered)", (unsigned)kStaticPassAddr, tramp);
}

// ---------------------------------------------------------------------------
// Install - byte-verified per site, skip on mismatch.
// ---------------------------------------------------------------------------
// Names the loaded module that owns an address, for the mismatch log.
// VirtualQuery gives the allocation base of an image mapping, which is also its
// HMODULE, so GetModuleFileNameA can name it without psapi. "no loaded module"
// when the address is not backed by a loaded image (a heap cave, or a garbage
// rel32).
static void
ShadowContract_DescribeTarget(DWORD addr, char *out, size_t outSize)
{
	MEMORY_BASIC_INFORMATION mbi;
	if(!addr || VirtualQuery((const void *)addr, &mbi, sizeof(mbi)) != sizeof(mbi)
	   || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE){
		snprintf(out, outSize, "no loaded module");
		return;
	}
	char path[MAX_PATH] = "";
	GetModuleFileNameA((HMODULE)mbi.AllocationBase, path, sizeof(path));
	const char *name = strrchr(path, '\\');
	name = name ? name + 1 : path;
	snprintf(out, outSize, "%s+0x%X", name[0] ? name : "?",
		(unsigned)(addr - (DWORD)mbi.AllocationBase));
}

// One [HookChain] receipt per hook site at install time. It records the wrap
// order that a crash dump cannot: what the site holds when this file installs.
//  site        byte address patched (or only checked)
//  expected    what this file's byte verification wants to find there
//  found       runtime rel32 target, 0 when the site holds no E8/E9 branch
//  owner       loaded module + RVA of found (ShadowContract_DescribeTarget)
//  callthrough yes = the hook this file installs invokes the target that was
//              at the site before we patched it (InterceptCall saved it);
//              no  = a trampoline entry hook, which resumes inside the
//              function body instead - only installed while the entry holds
//              vanilla bytes, so it never bypasses a foreign hook;
//              na  = diagnostic only, nothing is patched at this site.
static void
ShadowContract_LogChain(DWORD site, DWORD expected, DWORD found, const char *callthrough)
{
	char owner[64];
	ShadowContract_DescribeTarget(found, owner, sizeof(owner));
	Shadows_Receiptf(NULL, "[HookChain] site=0x%08X expected=0x%08X found=0x%08X owner=%s callthrough=%s",
		(unsigned)site, (unsigned)expected, (unsigned)found, owner, callthrough);
}

// Runtime rel32 target of a site, 0 when it holds no E8/E9 branch (a vanilla
// prologue, or bytes another mod rewrote to something that is not a branch).
static DWORD
ShadowContract_RuntimeBranch(DWORD site)
{
	const BYTE op = *(const BYTE *)site;
	if(op != 0xE8 && op != 0xE9)
		return 0;
	return *(const DWORD *)(site + 1) + site + 5;
}

// Reads the call site from the exe file on disk, so a mismatch is classified
// instead of guessed: file still E8->expected means a runtime redirect (another
// ASI hooked the call first, keeping the E8 opcode); file already different
// means a different exe build. The VA -> file offset mapping comes from the
// loaded module's own section headers (their in-memory copy is not what hooks
// patch). False when the file cannot be read or the VA has no raw backing.
static bool
ShadowContract_OnDiskCall(DWORD addr, BYTE *opOut, DWORD *targetOut)
{
	HMODULE exe = GetModuleHandleA(NULL);
	char path[MAX_PATH] = "";
	if(!exe || !GetModuleFileNameA(exe, path, sizeof(path)))
		return false;
	const BYTE *base = (const BYTE *)exe;
	const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
	if(dos->e_magic != IMAGE_DOS_SIGNATURE)
		return false;
	const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
	if(nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
		return false;

	const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
	DWORD fileOffset = 0;
	bool mapped = false;
	for(int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++){
		// Runtime base, not OptionalHeader.ImageBase: the site address is a
		// runtime VA, and the two differ if the exe was ever relocated.
		const DWORD va = (DWORD)exe + sec->VirtualAddress;
		const DWORD span = sec->Misc.VirtualSize > sec->SizeOfRawData
			? sec->Misc.VirtualSize : sec->SizeOfRawData;
		if(addr >= va && addr < va + span){
			const DWORD delta = addr - va;
			if(delta + 5 > sec->SizeOfRawData)
				return false;
			fileOffset = sec->PointerToRawData + delta;
			mapped = true;
			break;
		}
	}
	if(!mapped)
		return false;

	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
		NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if(file == INVALID_HANDLE_VALUE)
		return false;
	BYTE bytes[5] = { 0 };
	DWORD read = 0;
	SetFilePointer(file, (LONG)fileOffset, NULL, FILE_BEGIN);
	const bool ok = ReadFile(file, bytes, sizeof(bytes), &read, NULL) && read == sizeof(bytes);
	CloseHandle(file);
	if(!ok)
		return false;
	*opOut = bytes[0];
	DWORD rel = 0;
	memcpy(&rel, bytes + 1, sizeof(rel));
	*targetOut = (bytes[0] == 0xE8) ? rel + addr + 5 : 0;
	return true;
}

void
ShadowContract_InstallHooks(void)
{
	static bool s_installed = false;
	if(s_installed)
		return;
	s_installed = true;

	// The facade's resolved mode is the canonical signal, but install runs from
	// DllMain (InjectDelayedPatches), before afterStreamIni() feeds the
	// [Shadows] surface to Shadows_ConfigureFromIni - so the legacy
	// shadowContractEnable key is still consulted here as the alias main.cpp
	// maps into shadowMode (M4: one value, two spellings; never a second
	// policy). s_autoEnable only arms the install when the key is absent
	// (main.cpp cannot express "absent" any other way): the hooks must exist to
	// be verified, and the actual enable waits for the first-use depth-stencil
	// probe in ShadowContract_SessionEnabled.
	const bool keyOn = (Shadows_ConfigContractEnable() == 1) || Shadows_ContractActive();
	if(!keyOn && !s_autoEnable){
		if(dbglog_first("shadowcontract_install_off"))
			Shadows_Receiptf(NULL, "[ShadowContract] install SKIPPED (shadowContractEnable=0)");
		// Bounded (once per install latch) off receipt naming both keys the
		// contract reads: the legacy [SkyGfx] key is the alias the resolver
		// folds, and [Shadows] shadowMode is the canonical surface (2=Contract
		// enters SP_ShadowVolume; 1=Legacy leaves the game pass vanilla).
		Shadows_Receiptf(NULL, "[ShadowContract] off: shadowContractEnable=%d shadowMode=%d "
		       "(set shadowContractEnable=1 in [SkyGfx] or shadowMode=2 in [Shadows], "
		       "restart required)",
		       Shadows_ConfigContractEnable(), config ? config->shadowMode : -1);
		// Contract off: install ONLY the read-only [CMP2] composite probe
		// (ShadowContract_InstallCompositeProbe above) plus the legacy state
		// sync entry hook at 0x7113B0 (ShadowContract_InstallLegacySync:
		// reconciles L1/L2 to the device truth before the vanilla pass so its
		// RwRenderStateSet writes are not cache-hit no-ops). No StateTxn, no
		// profile, no [SV-CMP]/[ShadowDark]; the contract-on path below is
		// untouched.
		ShadowContract_InstallCompositeProbe();
		ShadowContract_InstallLegacySync();
		ShadowContract_InstallLegacyDecalSync();
		return;
	}

	// The four call sites are checks first. Static sites are DIAGNOSTIC only:
	// the pass itself is hooked at 0x708300 (ShadowContract_InstallStaticPass),
	// which covers every caller, including SilentPatchSA's redirect of
	// 0x53E0C3. Stored sites have no entry hook, so a verified one is
	// intercepted as before. A site is never patched unless it verified.
	struct Site {
		DWORD addr;
		DWORD expect;
		void (**orig)(void);
		void (*hook)(void);
		const char *name;
		bool intercept;
	};
	static const Site sites[] = {
		{ 0x53E0C3, 0x708300, &s_origStatic, ShadowStatic_hook, "CShadows::RenderStaticShadows A", false },
		{ 0x53DDE4, 0x708300, &s_origStatic, ShadowStatic_hook, "CShadows::RenderStaticShadows B", false },
		{ 0x53E0C8, 0x70A960, &s_origStored, ShadowStored_hook, "CShadows::RenderStoredShadows A", true },
		{ 0x53DDF2, 0x70A960, &s_origStored, ShadowStored_hook, "CShadows::RenderStoredShadows B", true },
	};

	int verified = 0;
	int intercepted = 0;
	for(int i = 0; i < (int)(sizeof(sites) / sizeof(sites[0])); i++){
		const Site &site = sites[i];
		const BYTE op = *(const BYTE *)site.addr;
		DWORD target = 0;
		if(op == 0xE8)
			target = *(const DWORD *)(site.addr + 1) + site.addr + 5;
		const bool ok = (op == 0xE8 && target == site.expect);
		if(ok)
			verified++;

		// Chain receipt before any decision: it records the wrap order even
		// when the site is refused. InterceptCall sites call the saved
		// previous target through (yes); the static diagnostics patch nothing
		// (na) - the callee entry hook covers them, so a foreign wrapper on
		// them stays harmless (see the HOOK MAP comment).
		ShadowContract_LogChain(site.addr, site.expect, target,
			site.intercept ? "yes" : "na");

		// On-disk baseline: the same exe build or not (see
		// ShadowContract_OnDiskCall). Kept per site so a mismatch line carries
		// both the file bytes and the runtime target.
		BYTE fileOp = 0;
		DWORD fileTarget = 0;
		const bool fileKnown = ShadowContract_OnDiskCall(site.addr, &fileOp, &fileTarget);
		char fileNote[80];
		if(!fileKnown)
			snprintf(fileNote, sizeof(fileNote), "exe-file unreadable");
		else if(fileOp != 0xE8)
			snprintf(fileNote, sizeof(fileNote), "exe-file op=%02X (different build)", (unsigned)fileOp);
		else if(fileTarget == site.expect)
			snprintf(fileNote, sizeof(fileNote), "exe-file E8->%08X (same build)", (unsigned)fileTarget);
		else
			snprintf(fileNote, sizeof(fileNote), "exe-file E8->%08X (different build)", (unsigned)fileTarget);

		if(ok){
			if(site.intercept){
				Shadows_Receiptf(NULL, "[ShadowContract] install 0x%08X op=E8 orig=%08X OK (expect %08X = %s; %s) - intercepting",
					(unsigned)site.addr, (unsigned)target, (unsigned)site.expect, site.name, fileNote);
				InterceptCall(site.orig, site.hook, site.addr);
				intercepted++;
			}else{
				Shadows_Receiptf(NULL, "[ShadowContract] install 0x%08X op=E8 orig=%08X OK (expect %08X = %s; %s) - "
				       "diagnostic only, not patched (callee 0x%08X hooked once)",
					(unsigned)site.addr, (unsigned)target, (unsigned)site.expect, site.name,
					fileNote, (unsigned)kStaticPassAddr);
			}
			continue;
		}

		char owner[64];
		if(op == 0xE8)
			ShadowContract_DescribeTarget(target, owner, sizeof(owner));
		else
			snprintf(owner, sizeof(owner), "n/a");
		// A file that still holds the expected E8 means the runtime target was
		// redirected by another module; anything else is a build mismatch.
		const bool runtimeRedirect = fileKnown && fileOp == 0xE8 && fileTarget == site.expect;
		Shadows_Receiptf(NULL, "[ShadowContract] install 0x%08X op=%02X orig=%08X %s (expect E8->%08X = %s; "
		       "runtime target owner: %s; %s; intercept SKIPPED, vanilla path kept)",
		       (unsigned)site.addr, (unsigned)op, (unsigned)target,
		       runtimeRedirect ? "RUNTIME-REDIRECT" : "MISMATCH",
		       (unsigned)site.expect, site.name, owner, fileNote);
	}

	// The static callee hook covers both static sites (a redirected site
	// included). The stencil pass is independent of the call sites: a mismatch
	// there does not skip this one, and vice versa.
	ShadowContract_InstallStaticPass();
	ShadowContract_InstallStencilPass();

	// Auto-enable needs the whole install live: the static entry hook, both
	// stored sites intercepted and the stencil trampoline. The static call
	// sites are diagnostics - a runtime redirect there does not block, because
	// the callee hook still covers the pass.
	const int siteCount = (int)(sizeof(sites) / sizeof(sites[0]));
	const int storedCount = 2;
	const bool live = s_staticEntryHooked && (intercepted == storedCount)
		&& (s_stencilTrampoline != NULL);
	if(s_autoEnable && !keyOn)
		s_installVerified = live;

	Shadows_Receiptf(NULL, "[ShadowContract] install done: %d/%d sites verified, %d stored intercepted, "
		"static callee %s, stencil pass %s, shadowContractEnable=%d, auto=%d",
		verified, siteCount, intercepted,
		s_staticEntryHooked ? "hooked" : "not hooked",
		s_stencilTrampoline ? "hooked" : "not hooked",
		Shadows_ConfigContractEnable(),
		s_autoEnable ? 1 : 0);

	if(s_autoEnable && !keyOn){
		if(live)
			Shadows_Receiptf(NULL, "[ShadowContract] auto-enable armed: INI key absent, install verified "
			       "(static callee + %d stored sites + stencil prologue) - depth-stencil probed at first use",
			       intercepted);
		else
			Shadows_Receiptf(NULL, "[ShadowContract] auto-enable NOT armed: install verification failed "
			       "(static callee %s, %d/%d stored sites, stencil pass %s)",
			       s_staticEntryHooked ? "hooked" : "not hooked", intercepted, storedCount,
			       s_stencilTrampoline ? "hooked" : "not hooked");
	}
}
