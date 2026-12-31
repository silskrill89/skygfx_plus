#include "state_internal.h"
#include "pipeline_state.h"
#include <string.h>
// Not carried by a header in this tree (same local-declaration idiom as
// mirrorPass.cpp:209 / pipelinecommon.cpp:2358). gta_sa 0x7FC200.
void _rwD3D9RenderStateFlushCache(void);
// Q52 extended resync helper (state_sync.cpp). Not carried by a header yet -
// same local-declaration idiom as the flush helper above.
void stateContractSyncExtendedCacheFromDevice(const char *producer, DWORD mask);

// RW 3.6 deferred-state raw slots (same idiom as shadowContract.cpp:1861-1879):
// desired[state] at kScRsDesiredBase + state*8, applied[] at +state*4. SEH-
// guarded; read-only here.
static const DWORD kScRsDesiredBase = 0xC991D0u;
// D3D9's last render-state id is D3DRS_BLENDOPALPHA (209); RW's desired[]/
// applied[] arrays cover the same 0..209 range (applied base 0xC98E88 to
// desired base 0xC991D0 = 210 * 4 bytes).
enum { kScRsStatesMax = 210 };

static bool
scRawRead(DWORD addr, DWORD *out)
{
	if(!out)
		return false;
	__try{
		*out = *(const volatile DWORD *)addr;
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*out = 0xFFFFFFFFu;
		return false;
	}
}

// IDirect3DStateBlock9::Apply restores the device behind RW's back: the L2
// desired[] queue still holds whatever the pass wrote (and applied[] equals
// it after the pre-Apply flush), so a later L2 write to any state whose
// desired[] differs from the restored device would flush that stale desired[]
// over the block-restored value - the same desired[] trust hole the block
// filter in pipeline_state.cpp validates. Resync desired[] to the device the
// block just restored: queue the device value through L2 for every state
// whose desired[] differs (or cannot be read) and commit with one flush, so
// applied[] == desired[] == device and no later flush can push a stale value.
static void
scResyncDesiredFromDevice(const char *producer)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	int resynced = 0;
	for(unsigned s = 0; s < (unsigned)kScRsStatesMax; s++){
		DWORD devVal = 0;
		if(FAILED(dev->GetRenderState((D3DRENDERSTATETYPE)s, &devVal)))
			continue;
		DWORD desired = 0xFFFFFFFFu;
		const bool ok = scRawRead(kScRsDesiredBase + s * 8u, &desired);
		if(ok && desired == devVal)
			continue;
		RwD3D9SetRenderState((RwUInt32)s, devVal);
		resynced++;
	}
	if(resynced){
		_rwD3D9RenderStateFlushCache();
		if(dbglog_throttle("StateTxn_blockdesired"))
			dbglog("[StateTxn] block apply desired resync n=%d producer=%s",
			       resynced, producer ? producer : "?");
	}
}

// CE-01: live state blocks, by owning txn, so the device-reset path can release
// every DEFAULT-pool block before IDirect3DDevice9::Reset (a live block makes
// Reset fail). Fixed capacity: the txn path is used around pass boundaries, so
// nesting is shallow; an overflow is a leak and is logged, never silently
// dropped. Entries are removed by stateTxnEnd / StateContract_ReleaseDeviceBlocks.
static const int kScMaxLiveBlocks = 8;
static StateTxn *s_liveBlock[kScMaxLiveBlocks];

static void
scRegisterBlock(StateTxn *txn)
{
	for(int i = 0; i < kScMaxLiveBlocks; i++){
		if(!s_liveBlock[i]){
			s_liveBlock[i] = txn;
			return;
		}
	}
	dbglog("[StateContract] stateTxnBeginBlock: block registry full (%d) - block not tracked for Reset", kScMaxLiveBlocks);
}

static void
scUnregisterBlock(StateTxn *txn)
{
	for(int i = 0; i < kScMaxLiveBlocks; i++){
		if(s_liveBlock[i] == txn)
			s_liveBlock[i] = NULL;
	}
}

// Fault-safe state-block helpers. D3D9 calls normally report failure through
// the HRESULT, but the txn path runs inside caller SEH fences
// (shadowContract.cpp); a fault in one of these calls must not leak the
// DEFAULT-pool block reference or abort a bulk release.
static bool
scBlockApplyGuarded(IDirect3DStateBlock9 *block)
{
	bool ok = false;
	__try{
		ok = SUCCEEDED(block->Apply());
	}__finally{
		block->Release();
	}
	return ok;
}

static bool
scBlockCaptureGuarded(IDirect3DStateBlock9 *block)
{
	bool ok = false;
	__try{
		ok = SUCCEEDED(block->Capture());
	}__except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}
	return ok;
}

static void
scBlockReleaseGuarded(IDirect3DStateBlock9 *block)
{
	__try{
		block->Release();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("StateTxn_block_release_fault"))
			dbglog("[StateTxn] state block Release raised - continuing");
	}
}

// Q52: masked extended capture for the txn block layer. StateTxn stays
// base-only (statecontract.h:128-165: l1/l2/l3/l3Valid/captured are
// SC_BASE_COUNT; the rollback receipt and divergence loop stay base-only), so
// owned extended columns are saved in this side table keyed by the txn
// address. An entry exists only when scExtOwnedMask() is non-zero, so default
// rows allocate nothing, issue no extra API calls and keep their
// [state_capture]/[state_restore] receipts byte-identical.
struct ScExtBlock {
	DWORD mask;		// bit i: column i fully captured and restorable
	DWORD l1[SC_COUNT];	// rw cache where a twin exists (bias: none)
	DWORD l2[SC_COUNT];	// RW D3D9 driver cache
	DWORD l3[SC_COUNT];	// raw device value
	bool l3Valid[SC_COUNT];
};
// The base StateTxn arrays stay base-sized (compile-time proof; an extended
// index on txn.l1/l2/l3 would be the OOB this side block exists to avoid).
typedef char ScTxnBaseArraysStayBase[
	(sizeof(((StateTxn *)0)->l1) == SC_BASE_COUNT * sizeof(DWORD)
	 && sizeof(((StateTxn *)0)->l2) == SC_BASE_COUNT * sizeof(DWORD)
	 && sizeof(((StateTxn *)0)->l3) == SC_BASE_COUNT * sizeof(DWORD)
	 && sizeof(((StateTxn *)0)->l3Valid) == SC_BASE_COUNT * sizeof(bool)) ? 1 : -1];

static const int kScMaxExtTxns = 8;
struct ScExtEntry {
	const StateTxn *owner;
	ScExtBlock blk;
	bool used;
};
static ScExtEntry s_extTxns[kScMaxExtTxns];

// Extended-column ownership mask for a profile. Mirrors kScExtendedOwned and
// kScRuntimeOwned in state_profiles.cpp (file-static there, out of this lane's
// write scope): only the two shadow rows own extended columns; every other
// row gets mask 0. SC_COUNT == 32 is the documented DWORD-mask cap
// (ScColumnsFitInOwnedMask in statecontract.cpp).
static DWORD
scExtOwnedMask(StateProfile profile)
{
	DWORD mask = 0;
	if(profile < 0 || profile >= SP_COUNT)
		return 0;
	if(profile == SP_ShadowVolume){
		// kScExtendedOwned[SP_ShadowVolume]: stencil/shade 15..28. Skip the
		// columns kScD3D marks as not a render state (29 texture raster is
		// outside this range; the check keeps the rule table-driven).
		for(int i = SC_StencilEnable; i <= SC_ShadeMode; i++){
			if(kScD3D[i] == D3DRS_FORCE_DWORD)
				continue;
			mask |= (1u << i);
		}
	}
	if(profile == SP_ShadowDecal || profile == SP_ShadowVolume){
		// kScRuntimeOwned: bias 30/31 (runtime-owned, no L1 twin).
		if(kScD3D[SC_DepthBias] != D3DRS_FORCE_DWORD)
			mask |= (1u << SC_DepthBias);
		if(kScD3D[SC_SlopeBias] != D3DRS_FORCE_DWORD)
			mask |= (1u << SC_SlopeBias);
	}
	return mask;
}

static ScExtEntry *
scExtFind(const StateTxn *txn)
{
	if(!txn)
		return NULL;
	for(int i = 0; i < kScMaxExtTxns; i++){
		if(s_extTxns[i].used && s_extTxns[i].owner == txn)
			return &s_extTxns[i];
	}
	return NULL;
}

static void
scExtRelease(const StateTxn *txn)
{
	ScExtEntry *e = scExtFind(txn);
	if(e){
		e->used = false;
		e->owner = NULL;
	}
}

// Capture the owned extended columns for txn. Column mask bits are set last,
// after all layers are captured (same "captured last" rule as the base loop),
// so a fault mid-column leaves it unrestorable.
static void
scExtCapture(const StateTxn *txn, DWORD owned)
{
	if(!owned)
		return;
	scExtRelease(txn);
	ScExtEntry *e = NULL;
	for(int k = 0; k < kScMaxExtTxns; k++){
		if(!s_extTxns[k].used){
			e = &s_extTxns[k];
			break;
		}
	}
	if(!e){
		if(dbglog_first("StateTxn_ext_registry_full"))
			dbglog("[StateTxn] ext capture registry full (%d) - owned extended columns not captured", kScMaxExtTxns);
		return;
	}
	memset(e, 0, sizeof(*e));
	e->used = true;
	e->owner = txn;
	ScExtBlock &b = e->blk;
	IDirect3DDevice9 *dev = d3d9device;
	for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
		if(!(owned & (1u << i)))
			continue;
		if(kScD3D[i] == D3DRS_FORCE_DWORD)
			continue;	// 14 hole / 29 SC_TextureRaster: not a render state
		if(kScL1[i] != rwRENDERSTATENARENDERSTATE){
			RwUInt32 v = 0;
			RwRenderStateGet(kScL1[i], &v);
			b.l1[i] = (DWORD)v;
		}
		{
			RwUInt32 v = 0;
			RwD3D9GetRenderState((RwUInt32)kScD3D[i], &v);
			b.l2[i] = (DWORD)v;
		}
		if(dev){
			DWORD v = 0;
			if(SUCCEEDED(dev->GetRenderState(kScD3D[i], &v))){
				b.l3[i] = v;
				b.l3Valid[i] = true;
			}
		}
		b.mask |= (1u << i);
	}
	if(!b.mask)
		scExtRelease(txn);
}

// Capture the base block into txn. Shared by Begin (capture + apply) and
// BeginCapture (capture only), so the two can never drift. profile selects
// which extended columns are owned by this txn (SP_COUNT = no profile, so no
// extended capture - the rollback boundary stays base-only).
static void
scCapture(StateTxn &txn, StateProfile profile, const char *producer)
{
	memset(&txn, 0, sizeof(txn));
	txn.profile = SP_COUNT;	// no profile: stateProfileName() reports Invalid
	txn.producer = producer;
	txn.captureOnly = true;
	// A stale extended side-table entry keyed on this txn address (a previous
	// End that faulted before its release, or a reused stack slot) must never
	// be adopted by this txn. Drop it unconditionally here - including the
	// capture-only / no-profile paths where scExtCapture returns early.
	scExtRelease(&txn);

	IDirect3DDevice9 *dev = d3d9device;
	for(int i = 0; i < SC_BASE_COUNT; i++){
		// L1 exists exactly where the column has a rw twin; L2 is always read
		// (the RW driver cache owns every base column).
		if(kScL1[i] != rwRENDERSTATENARENDERSTATE){
			RwUInt32 v = 0;
			RwRenderStateGet(kScL1[i], &v);
			txn.l1[i] = (DWORD)v;
		}
		{
			RwUInt32 v = 0;
			RwD3D9GetRenderState((RwUInt32)kScD3D[i], &v);
			txn.l2[i] = (DWORD)v;
		}
		if(dev){
			DWORD v = 0;
			if(SUCCEEDED(dev->GetRenderState(kScD3D[i], &v))){
				txn.l3[i] = v;
				txn.l3Valid[i] = true;
			}
		}
		// Column complete: only now is it restorable. A capture that faults
		// before this line leaves the bit clear and stateTxnEnd skips it.
		txn.captured |= (1u << i);
	}
	// Extended columns only where the profile owns them (kScExtendedOwned /
	// kScRuntimeOwned); default rows have mask 0 and do nothing here.
	scExtCapture(&txn, scExtOwnedMask(profile));
}

void
stateTxnBeginCapture(StateTxn &txn, const char *producer)
{
	scCapture(txn, SP_COUNT, producer);
	stateContractReceipt("state_capture", producer, SP_COUNT, &txn, 0);
}

void
stateTxnBegin(StateTxn &txn, StateProfile profile, const char *producer)
{
	scCapture(txn, profile, producer);
	txn.profile = profile;
	txn.captureOnly = false;
	stateProfileApply(profile, producer);
}

// CE-01: capture the full device state alongside the ledger. The block is the
// only primitive that restores texture stages, sampler states, streams and
// shaders; the ledger stays the diagnostic source of truth.
// Q37 KEEP-INERT: 0 call sites in the tree today, and none may be assumed -
// scCapture here runs with SP_COUNT (no profile, no extended capture), and
// the live-block registry below is empty on every live path. StateContract_
// ReleaseDeviceBlocks is still called from postfx_reset.cpp:174 and is a
// harmless no-op while no caller opens a block. The implementation is kept
// complete for a future caller; the rollback receipt stays base-only.
bool
stateTxnBeginBlock(StateTxn &txn, const char *producer)
{
	scCapture(txn, SP_COUNT, producer);
	IDirect3DDevice9 *dev = d3d9device;
	// Lost/absent device: CreateStateBlock fails. The ledger above still
	// restored what it could name, and End is then a ledger-only restore.
	if(dev && SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &txn.block)) &&
	   txn.block){
		if(!scBlockCaptureGuarded(txn.block)){
			// Failed OR raised mid-Capture: clear the owner field before the
			// guarded Release so the reference cannot leak or be released
			// twice by a later stateTxnEnd.
			IDirect3DStateBlock9 *block = txn.block;
			txn.block = NULL;
			scBlockReleaseGuarded(block);
		} else {
			scRegisterBlock(&txn);
		}
	}
	stateContractReceipt("state_block_capture", producer, SP_COUNT, &txn,
		txn.block ? 1 : 0, txn.pass);
	return txn.block != NULL;
}

// Q37 KEEP-INERT: 0 call sites today. The pass label only reaches the
// stateTxnEnd receipt (the Begin receipts already ran before this call and
// carry no pass= field). Kept for a future caller; NULL/absent leaves every
// receipt byte-identical to the pre-CE-01 format.
void
stateTxnSetPass(StateTxn &txn, const char *pass)
{
	txn.pass = pass;
}

// Q37: called from postfx_reset.cpp:174 before the original Reset. Inert
// while no txn opens a block (stateTxnBeginBlock has 0 callers): the registry
// is empty and the loop releases nothing. Safe to call unconditionally.
void
StateContract_ReleaseDeviceBlocks(void)
{
	int released = 0;
	for(int i = 0; i < kScMaxLiveBlocks; i++){
		StateTxn *txn = s_liveBlock[i];
		if(!txn)
			continue;
		// Clear the registry slot and the owner field BEFORE Release: a
		// faulting Release can then never leave a dangling block pointer for
		// stateTxnEnd to double-release. Per-block SEH keeps one fault from
		// abandoning the remaining blocks before Reset.
		s_liveBlock[i] = NULL;
		IDirect3DStateBlock9 *block = txn->block;
		txn->block = NULL;
		// NULL-check: Capture may have failed and left the block NULL, and a
		// released block is always NULLed by its owner before this runs.
		if(block){
			scBlockReleaseGuarded(block);
			released++;
		}
	}
	if(released)
		dbglog("[StateContract] released %d live state block(s) before device Reset", released);
}

// One-shot receipt bits for the L3-from-L2 fallback pin in stateTxnEnd (one
// bit per base column; SC_BASE_COUNT is 14, DWORD like StateTxn::captured).
// Render-thread only, plain static.
static DWORD s_l3FallbackLogged = 0;
// Same one-shot bits for the owned extended columns (Q52); separate mask so
// the base bits stay the SC_BASE_COUNT contract.
static DWORD s_extL3FallbackLogged = 0;

void
stateTxnEnd(StateTxn &txn)
{
	// Owned extended block captured at Begin (Q52), if any. NULL/mask 0 is the
	// default-row path: no extended restore ops, receipts unchanged.
	// Snapshot it into a local and release the side-table slot BEFORE any
	// restore/device call, so a fault later in this function (the caller's SEH
	// fence in shadowContract.cpp catches it) can never leave a stale entry
	// keyed on this txn address for a later txn to adopt.
	ScExtBlock extBlk;
	memset(&extBlk, 0, sizeof(extBlk));
	{
		ScExtEntry *ext = scExtFind(&txn);
		if(ext){
			extBlk = ext->blk;
			scExtRelease(&txn);
		}
	}
	const DWORD extMask = extBlk.mask;
	// L1/L2 restore loop: only a fully captured column is restorable. A
	// partial capture (fault in scCapture) leaves the rest zeroed by memset,
	// and writing those zeros back would corrupt live state instead of
	// undoing nothing. L2 is always captured with the column, so it is always
	// restored; L1 only where the column has a rw twin.
	int restored = 0;
	for(int i = 0; i < SC_BASE_COUNT; i++){
		if(!(txn.captured & (1u << i)))
			continue;
		if(kScL1[i] != rwRENDERSTATENARENDERSTATE)
			RwRenderStateSet(kScL1[i], (void*)txn.l1[i]);
		RwD3D9SetRenderState((RwUInt32)kScD3D[i], txn.l2[i]);
		restored++;
	}
	// Extended L1/L2 restore (owned columns only), same order as the base
	// loop: L1 where a twin exists, then L2, committed by the ONE flush below.
	// Not counted in `restored` - the rollback receipt stays the base-count
	// contract (rollback=14 keys=14).
	if(extMask){
		for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
			if(!(extMask & (1u << i)))
				continue;
			if(kScL1[i] != rwRENDERSTATENARENDERSTATE)
				RwRenderStateSet(kScL1[i], (void*)extBlk.l1[i]);
			RwD3D9SetRenderState((RwUInt32)kScD3D[i], extBlk.l2[i]);
		}
	}
	// ONE flush after the whole restore loop, before any raw pin
	// (MirrorRestoreState3L order, mirrorPass.cpp:282-291): every L2 pending[]
	// entry is committed together, and no pin can be overwritten by a later
	// pre-draw flush. The flush is applied[]-gated, so it is a no-op when
	// nothing changed.
	_rwD3D9RenderStateFlushCache();
	// L3 pin loop: last, after the flush, so the device keeps the captured
	// value. PORT: pipeL3Set is the guarded raw pin (null device -> no-op);
	// L3 is pinned from the captured device read where it succeeded, and
	// from the captured L2 otherwise. A column whose device read failed at
	// capture still has L2 (always captured, device domain - the same value
	// RwD3D9SetRenderState above just restored), so skipping the pin there
	// would restore L2 but leave L3 on whatever the pass's raw writes left:
	// the rollback would only reach two of the three layers. Pinning L3 from
	// L2 is the only original value left to restore and makes the rollback
	// cover all three layers on every captured column.
	for(int i = 0; i < SC_BASE_COUNT; i++){
		if(!(txn.captured & (1u << i)))
			continue;
		if(txn.l3Valid[i]){
			pipeL3Set(kScD3D[i], txn.l3[i]);
		} else {
			pipeL3Set(kScD3D[i], txn.l2[i]);
			// One-shot receipt per column for the fallback pin.
			if(!(s_l3FallbackLogged & (1u << i))){
				s_l3FallbackLogged |= (1u << i);
				dbglog("[StateTxn] l3 pin from l2 key=%u l2=%u col=%d",
					(unsigned)kScD3D[i], (unsigned)txn.l2[i], i);
			}
		}
	}
	// Extended L3 pin loop, after the same flush: captured device value where
	// the device read succeeded, captured L2 otherwise (same fallback rule as
	// the base loop). Masked to owned columns only.
	if(extMask){
		for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
			if(!(extMask & (1u << i)))
				continue;
			if(extBlk.l3Valid[i]){
				pipeL3Set(kScD3D[i], extBlk.l3[i]);
			} else {
				pipeL3Set(kScD3D[i], extBlk.l2[i]);
				if(!(s_extL3FallbackLogged & (1u << i))){
					s_extL3FallbackLogged |= (1u << i);
					dbglog("[StateTxn] ext l3 pin from l2 key=%u l2=%u col=%d",
						(unsigned)kScD3D[i], (unsigned)extBlk.l2[i], i);
				}
			}
		}
	}
	// CE-01 block leg, LAST: Apply restores every column the ledger cannot
	// name, so it must not be undone by the ledger writes above. RW 3.6's
	// cache is stale after Apply (the report's caveat), so L1/L2 are resynced
	// from the device immediately after. Released exactly once, then NULLed -
	// the txn stays usable as a ledger record for the receipt.
	bool blockRestored = false;
	if(txn.block){
		IDirect3DStateBlock9 *block = txn.block;
		txn.block = NULL;
		scUnregisterBlock(&txn);
		// Apply + Release as one fault-safe unit: Release runs in a __finally
		// even on a failed Apply (lost device) or an Apply fault, after the
		// pointer has already been unpublished above - a default-pool block
		// must neither outlive the txn nor leak when the caller's SEH fence
		// catches a fault here.
		blockRestored = scBlockApplyGuarded(block);
		if(blockRestored){
			// Apply is an untracked device-wide writer: drop the L3/block
			// proofs and bump the raw-write epoch before anything below
			// pipes L3 again.
			PipelineState_DropStateBlockCache("stateTxnEnd block apply");
			stateContractSyncCacheFromDevice(txn.producer);
			// Extended cache resync for owned columns only; mask 0 (default
			// rows / no profile) returns before any device call.
			if(extMask)
				stateContractSyncExtendedCacheFromDevice(txn.producer, extMask);
			// Close the desired[] trust hole for every state the ledger
			// cannot name: L2 must match the device Apply just restored.
			scResyncDesiredFromDevice(txn.producer);
		}
	}
	// The extended side-block entry was already released at the top of this
	// function (its snapshot lives in extBlk); nothing else to drop here.
	// Rollback receipt (throttled like every per-frame log): rollback =
	// columns restored from the ledger, keys = columns the txn captured. It
	// runs on every stateTxnEnd path (partial-capture release, ledger
	// restore, block restore), so a rollback that reached fewer keys than the
	// txn captured is visible alongside the existing state_* receipt.
	if(dbglog_throttle("StateTxn_rollback")){
		int keys = 0;
		for(int i = 0; i < SC_BASE_COUNT; i++)
			if(txn.captured & (1u << i))
				keys++;
		dbglog("[StateTxn] rollback=%d keys=%d", restored, keys);
	}
	stateContractReceipt(blockRestored ? "state_block_restore"
		: (txn.captureOnly ? "state_release" : "state_restore"),
		txn.producer, txn.profile, &txn, restored, txn.pass);
}

void
stateContractReceipt(const char *tag, const char *producer, StateProfile profile,
	const StateTxn *txn, int applied, const char *pass)
{
	if(!dbglog_throttle(tag))
		return;
	int div = 0;
	if(txn){
		for(int i = 0; i < SC_BASE_COUNT; i++){
			// Only captured columns carry meaningful values; an uncaptured one
			// is memset-zero and would report a false divergence.
			if(!(txn->captured & (1u << i)))
				continue;
			// L2 is always captured with the column. L1 exists only where the
			// column has a rw twin; L3 only where the device read succeeded.
			if(kScL1[i] != rwRENDERSTATENARENDERSTATE && txn->l1[i] != txn->l2[i])
				div++;
			else if(txn->l3Valid[i] && txn->l2[i] != txn->l3[i])
				div++;
		}
	}
	// Two format strings, not one with an empty suffix: the no-pass receipt
	// stays byte-identical to the pre-CE-01 line.
	if(pass)
		dbglog("[%s] producer=%s profile=%s applied=%d divergence=%d pass=%s",
			tag, producer ? producer : "?", stateProfileName(profile), applied, div, pass);
	else
		dbglog("[%s] producer=%s profile=%s applied=%d divergence=%d",
			tag, producer ? producer : "?", stateProfileName(profile), applied, div);
}
