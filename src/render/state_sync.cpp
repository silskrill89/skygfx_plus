#include "state_internal.h"
#include "pipeline_state.h"

// ---------------------------------------------------------------------------
// Bounded StateSync receipt: one line per distinct (fn, key) pair, hard cap
// of 64 keys for the process lifetime. Render-thread only (single-threaded
// renderer, plain static storage, no lock needed - same rule as
// pipeline_state.cpp). The key is the D3D render state id; l2 is the RW
// driver cache value and l3 the raw device value at the moment the seam
// runs, so a sync whose two layers disagreed is attributable after the fact
// without logging every sync. Once the cap is reached nothing more is
// logged.
// ---------------------------------------------------------------------------
static const int kScSyncReceiptCap = 64;
static const char *s_syncReceiptFn[kScSyncReceiptCap];
static unsigned s_syncReceiptKey[kScSyncReceiptCap];
static int s_syncReceiptCount = 0;

static bool
scSyncReceiptNew(const char *fn, unsigned key)
{
	for(int i = 0; i < s_syncReceiptCount; i++){
		if(s_syncReceiptKey[i] == key && s_syncReceiptFn[i] == fn)
			return false;
	}
	if(s_syncReceiptCount >= kScSyncReceiptCap)
		return false;
	s_syncReceiptFn[s_syncReceiptCount] = fn;
	s_syncReceiptKey[s_syncReceiptCount] = key;
	s_syncReceiptCount++;
	return true;
}

// NOTE (Q52): base loop only. state-sync-extended-audit.md §6: this direction
// has 0 callers; the extended loop (§4.3) is not added without a caller and
// the base-only boundary of statecontract-bias-design §2.8 is kept.
void
stateContractSyncDeviceFromCache(const char *producer)
{
	if(!d3d9device)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	int synced = 0;
	for(int i = 0; i < SC_BASE_COUNT; i++){
		// RwD3D9GetRenderState writes the driver cache value for every base
		// column, so there is nothing to seed (the old kScFallback was always
		// overwritten).
		DWORD v = 0;
		RwD3D9GetRenderState((RwUInt32)kScD3D[i], &v);
		// One-shot receipt before the pin: l2 is the value about to be
		// pushed onto the device, l3 is what the device holds right now.
		// Read-only diagnostic, bounded by scSyncReceiptNew.
		if(scSyncReceiptNew("device_from_cache", (unsigned)kScD3D[i])){
			DWORD l3 = 0;
			dev->GetRenderState(kScD3D[i], &l3);
			dbglog("[StateSync] fn=%s key=%u l2=%u l3=%u",
				"device_from_cache", (unsigned)kScD3D[i], (unsigned)v, (unsigned)l3);
		}
		// PORT: pipeL3Set == the source's dev->SetRenderState, guarded.
		pipeL3Set(kScD3D[i], v);
		synced++;
	}
	stateContractReceipt("state_sync_dev", producer, SP_COUNT, NULL, synced);
}

// L1 twin for one ScState column: the rw state plus the rw-domain value of a
// raw D3D9 value. Returns false when the column has no rw twin (kScL1 is
// rwRENDERSTATENARENDERSTATE) or the value is outside the rw domain, in which
// case only L2 can carry it. Same mapping pipeDeviceStateSet applies on its L1
// leg (pipelinecommon.cpp:1656-1663).
static bool
scRwTwinValue(int i, DWORD v, RwRenderState *rwState, RwUInt32 *rwValue)
{
	RwRenderState state = kScL1[i];
	if(state == rwRENDERSTATENARENDERSTATE)
		return false;
	RwUInt32 value = v;
	switch(kScD3D[i]){
	case D3DRS_ALPHABLENDENABLE:
	case D3DRS_ZWRITEENABLE:
	case D3DRS_ZENABLE:
	case D3DRS_FOGENABLE:
		value = v ? TRUE : FALSE;
		break;
	case D3DRS_SRCBLEND:
	case D3DRS_DESTBLEND:
		if(v < 1 || v > 11)
			return false;
		break;
	case D3DRS_ALPHAFUNC:
		if(v < 1 || v > 8)
			return false;
		break;
	case D3DRS_CULLMODE:
		if(v == D3DCULL_NONE)
			value = rwCULLMODECULLNONE;
		else if(v == D3DCULL_CCW)
			value = rwCULLMODECULLFRONT;
		else
			value = rwCULLMODECULLBACK;
		break;
	default:
		break;
	}
	*rwState = state;
	*rwValue = value;
	return true;
}

void
stateContractSyncCacheFromDevice(const char *producer)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	int synced = 0;
	for(int i = 0; i < SC_BASE_COUNT; i++){
		// The seed value is unused when the device read fails (nothing is
		// restored in that case), so no fallback table is needed.
		DWORD v = 0;
		if(SUCCEEDED(dev->GetRenderState(kScD3D[i], &v))){
			// One-shot receipt before the resync writes: l2 is the RW driver
			// cache value the caches hold now, l3 the device value about to
			// be written back. Read BEFORE any write so the pre-sync drift is
			// what gets recorded; bounded by scSyncReceiptNew (cap 64).
			if(scSyncReceiptNew("cache_from_device", (unsigned)kScD3D[i])){
				RwUInt32 l2 = 0;
				RwD3D9GetRenderState((RwUInt32)kScD3D[i], &l2);
				dbglog("[StateSync] fn=%s key=%u l2=%u l3=%u",
					"cache_from_device", (unsigned)kScD3D[i], (unsigned)l2, (unsigned)v);
			}
			// L1 FIRST (doctrine order), then L2. Updating only L2 leaves the rw
			// cache on its old value: the next RwRenderStateSet of the value the
			// device already holds is then a cache-hit no-op, and the L2/L3 leg
			// that follows it never sees a transition.
			RwRenderState rwState;
			RwUInt32 rwValue;
			if(scRwTwinValue(i, v, &rwState, &rwValue))
				RwRenderStateSet(rwState, (void*)rwValue);
			RwD3D9SetRenderState((RwUInt32)kScD3D[i], v);
			synced++;
		}
	}
	stateContractReceipt("state_sync_cache", producer, SP_COUNT, NULL, synced);
}

// Q52: masked extended resync for the txn block leg. Only columns the owning
// txn captured as owned (mask bits, SC_BASE_COUNT..SC_COUNT) are read from
// the device and written back to L1/L2. mask 0 (default rows / no owned
// extended column) returns before any device call, so the base path and its
// [state_sync_cache] receipt stay byte-identical. L1 is written only where
// the audited twin table (pipeRwTwinValue) has a mapping; bias 30/31 has no
// rw twin and skips L1, and a twin whose rw domain is not audited is left to
// L2 (audit §4.2: do not assume rw stencil enums equal D3D's). No flush here:
// the caller owns the flush (stateTxnEnd's block leg closes with
// scResyncDesiredFromDevice + one flush).
void
stateContractSyncExtendedCacheFromDevice(const char *producer, DWORD mask)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !mask)
		return;
	int synced = 0;
	for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
		if(!(mask & (1u << i)))
			continue;
		const D3DRENDERSTATETYPE d3d = kScD3D[i];
		if(d3d == D3DRS_FORCE_DWORD)
			continue;	// 14 hole / 29 SC_TextureRaster: not a render state
		DWORD v = 0;
		if(FAILED(dev->GetRenderState(d3d, &v)))
			continue;
		if(scSyncReceiptNew("cache_from_device_ext", (unsigned)d3d)){
			RwUInt32 l2 = 0;
			RwD3D9GetRenderState((RwUInt32)d3d, &l2);
			dbglog("[StateSync] fn=%s key=%u l2=%u l3=%u",
				"cache_from_device_ext", (unsigned)d3d, (unsigned)l2, (unsigned)v);
		}
		// L1 first (doctrine order), then L2.
		RwRenderState rwState;
		RwUInt32 rwValue;
		if(pipeRwTwinValue(d3d, v, &rwState, &rwValue))
			RwRenderStateSet(rwState, (void*)rwValue);
		RwD3D9SetRenderState((RwUInt32)d3d, v);
		synced++;
	}
	if(synced)
		stateContractReceipt("state_sync_cache_ext", producer, SP_COUNT, NULL, synced);
}

