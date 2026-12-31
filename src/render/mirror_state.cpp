// ============================================================
// mirror_state.cpp - state-restore layer of the mirrorPass module.
//
// Split out of mirrorPass.cpp (whole functions moved verbatim; the only
// edits are linkage-only: the cross-TU entries lost their `static`).
// Owns the 3-layer park-and-set restore helpers, the composite's saved
// state payload restore, and the depth span guard (Begin/End).
// Shared surface: mirror_internal.h.
// ============================================================

#include "skygfx.h"
#include "mirror_internal.h"

// Not carried by a header in this tree (same local-declaration idiom
// as postfx.cpp:3640 / pipelinecommon.cpp:1827).
void _rwD3D9RenderStateFlushCache(void);
// ============================================================
// Park-and-set 3-layer restore for one rw state with a D3D9 twin -
// thin wrapper over the canonical pipeRwParkSet/pipeL2ParkSet/
// pipeL3Set primitives (pipelinecommon.cpp), the same discipline as
// postfx_utils.cpp RestoreOneRawGeomState. ONE park order for the
// whole tree: PARK-THEN-TARGET PER LAYER -
//   (1) L1 park -> target, (2) L2 park -> target, flush, (3) raw pin.
// Per-layer values pass through VERBATIM (rwPark/rwTarget feed L1
// only; d3dPark/d3dTarget feed L2/L3 only); rwState ==
// rwRENDERSTATENARENDERSTATE skips the L1 leg (no rw-cache twin).
// Writing the OPPOSITE value first guarantees a real transition on
// both caches even when they already hold `target`; the target write
// then really reaches pending[], the flush commits it, and the raw
// write pins layer (3).
// ============================================================
static void
MirrorRestoreState3L(RwRenderState rwState, D3DRENDERSTATETYPE d3dState,
                     RwUInt32 rwPark, RwUInt32 rwTarget,
                     RwUInt32 d3dPark, RwUInt32 d3dTarget)
{
	if(rwState != rwRENDERSTATENARENDERSTATE)
		pipeRwParkSet(rwState, rwPark, rwTarget);		// (1) L1 park -> target
	pipeL2ParkSet(d3dState, d3dPark, d3dTarget);			// (2) L2 park -> target
	_rwD3D9RenderStateFlushCache();					// commit pending[]
	pipeL3Set(d3dState, d3dTarget);					// (3) raw pin
}

// Bool-state shorthand: rw booleans are 0/1 and map 1:1 onto their D3D9
// twins, so the park value is always the complement of the target. One
// helper instead of the park expression repeated at every restore site.
static void
MirrorRestoreBool3L(RwRenderState rwState, D3DRENDERSTATETYPE d3dState, RwUInt32 value)
{
	const RwUInt32 park = value ? 0u : 1u;
	MirrorRestoreState3L(rwState, d3dState, park, value, park, value);
}

void
MirrorPass_CompositeRestore(const MirrorCompositeSaved *s)
{
	__try {
		// ---- raw geom block FIRST ----
		// RestoreRawGeomStates ends with the tree's canonical on-state pass
		// (FOGENABLE/VERTEXALPHAENABLE forced TRUE on rw, ALPHATESTENABLE/
		// ALPHABLENDENABLE forced TRUE raw+L2 - postfx.cpp:4216-4227). It
		// therefore overwrites the rw fog/vtxalpha/blend cache. Running it
		// first (the neo_render.cpp:74-78 RF7 order, where the caller's own
		// restore is "the final authority") means the saved-baseline restore
		// below is what the main view actually receives - previously the
		// canonical tail silently clobbered savedFog/savedVtxAlpha after the
		// 3-layer park-and-set had already restored them.
		if(s->rawGeomSaved)
			RestoreRawGeomStates(s->rawGeom);
		if(s->pushedStates){
			// ---- restore every state this pass forced ----
			// Texture stage 0 (raster + filter) has NO D3DRS twin: RW maps
			// it onto SetTexture(0) / the sampler M*FILTER triad, so the L1
			// leg IS the restore. Park first so the cache always transitions.
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, s->savedTexRaster);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,
				(void*)(s->savedFilter == (RwUInt32)rwFILTERLINEAR ?
					(RwUInt32)rwFILTERNEAREST : (RwUInt32)rwFILTERLINEAR));
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)s->savedFilter);

			// Blend/Z/fog family: L1+L2 park-and-set, one flush, raw L3 pin.
			MirrorRestoreBool3L(rwRENDERSTATEVERTEXALPHAENABLE, D3DRS_ALPHABLENDENABLE,
				s->savedVtxAlpha);
			MirrorRestoreBool3L(rwRENDERSTATEFOGENABLE, D3DRS_FOGENABLE,
				s->savedFog);
			MirrorRestoreBool3L(rwRENDERSTATEZTESTENABLE, D3DRS_ZENABLE,
				s->savedZTest);
			// ZWRITE is the one state this pass forces that had no restore
			// here: the depth span guard repaired the DEVICE at exit, but the
			// L1 rw cache stayed at FALSE (the span's device-first decision
			// can return silent when the raw restore already put the device
			// back, leaving rw stale). Restoring the captured baseline keeps
			// the composite neutral on its own; the span End still owns the
			// pre-span repair afterwards.
			MirrorRestoreBool3L(rwRENDERSTATEZWRITEENABLE, D3DRS_ZWRITEENABLE,
				s->savedZWrite);
			// RwBlendFunction == D3DBLEND 1:1 for rwBLENDZERO..SRCALPHASAT;
			// a captured out-of-domain value (raw-only D3DBLEND_BLENDFACTOR
			// = 14, the SSS blend-back family) has no rw twin -> L1 leg
			// skipped, L2/L3 still restored verbatim.
			RwUInt32 srcPark = (s->savedSrcBlend == (RwUInt32)rwBLENDONE) ?
				(RwUInt32)rwBLENDZERO : (RwUInt32)rwBLENDONE;
			if(s->savedSrcBlend >= (RwUInt32)rwBLENDZERO &&
			   s->savedSrcBlend <= (RwUInt32)rwBLENDSRCALPHASAT)
				MirrorRestoreState3L(rwRENDERSTATESRCBLEND, D3DRS_SRCBLEND,
					srcPark, s->savedSrcBlend, srcPark, s->savedSrcBlend);
			else
				MirrorRestoreState3L(rwRENDERSTATENARENDERSTATE, D3DRS_SRCBLEND,
					0, 0, srcPark, s->savedSrcBlend);
			RwUInt32 dstPark = (s->savedDstBlend == (RwUInt32)rwBLENDONE) ?
				(RwUInt32)rwBLENDZERO : (RwUInt32)rwBLENDONE;
			if(s->savedDstBlend >= (RwUInt32)rwBLENDZERO &&
			   s->savedDstBlend <= (RwUInt32)rwBLENDSRCALPHASAT)
				MirrorRestoreState3L(rwRENDERSTATEDESTBLEND, D3DRS_DESTBLEND,
					dstPark, s->savedDstBlend, dstPark, s->savedDstBlend);
			else
				MirrorRestoreState3L(rwRENDERSTATENARENDERSTATE, D3DRS_DESTBLEND,
					0, 0, dstPark, s->savedDstBlend);

			// Shader-bind hygiene: the Im2D dispatch left Mirror_Composite
			// bound at the device (the Im2D hook only rewrites the PS on the
			// NEXT dispatch). Clear it through the rw cache - the same
			// postfx / chars.cpp SSS idiom - so a non-Im2D fullscreen blit
			// between here and RenderScene cannot run through it.
			RwD3D9SetPixelShader(NULL);
		}
		if(s->savedPSConstsValid && d3d9device)
			d3d9device->SetPixelShaderConstantF(0, s->savedPSConsts, 2);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("mirror_crash"))
			dbglog("[MirrorPass] finally restore FAULT code=0x%08X", GetExceptionCode());
	}
}


// ============================================================
// Depth scope for the mirror span (2026-11-10).
//
// Measured defect (session 06:25): [zfix] fired 37x with the RAW DEVICE
// at ZWRITE=0 / ZENABLE=0 / ZFUNC=ALWAYS while both caches claimed the
// world baseline - i.e. the game's RenderMirrorBuffer span (and our
// composite restore) leaves depth testing AND depth writes OFF at the
// device. Every later pipe entry then had to repair it, and anything
// drawn between the leak and the next protected entry - the player ped
// (CJ), building fragments - ran with no depth test and no depth write:
// triangles paint in submission order, so back faces / interior parts
// land over front faces ("CJ rendered backwards, backfaces drawn to the
// front of the camera") and buildings resolve in the wrong order as the
// camera moves ("choppy").
//
// Contract (same shape as the cull guard):
//   MirrorPass_DepthScopeBegin(&snap)  captures the pre-span depth trio on
//                                      ALL THREE layers. No writes. Returns
//                                      whether the raw-device read succeeded.
//   MirrorPass_DepthScopeEnd(&snap, ok) compares the device trio; if it
//                                      moved, restores the CAPTURED values
//                                      through the 3-layer idiom (L1
//                                      park+set / L2 park+set / flush / L3
//                                      pin). Silent when the device held the
//                                      pre-span depth.
// The snapshot is a PER-INVOCATION local (passed by pointer), never a static
// slot: reentry/nesting can no longer clobber another invocation's capture
// (AN9 row 11). The hook pairs Begin/End inside a __try/__finally, so the
// pair stays balanced on every exit path - early return OR fault.
// ============================================================

// ============================================================
// MirrorState receipt (state-integrity audit, 2026-12-23).
//
// The mirror span rewrites device render state; the exe analysis showed the
// stencil shadow pass runs at most twice per frame (main view 0x7271DE and
// the CMirrors buffer path 0x53EABF) with its own stencil content, so any
// state the span leaks into the main view can surface as black / wrong-blend
// artifacts. This receipt snapshots a small raw-device state set at span
// entry (DepthScopeBegin) and compares it at the end of the shared span exit
// (after the depth AND cull guards have run), naming any field that moved.
//
// Snapshot fields: zfunc, zwrite, blend (ALPHABLENDENABLE), src, dst, cull,
// stencil enable - the raw L3 device values, which are what the main view
// reads. enter=%08x / exit=%08x are a packed bit-signature of that set:
//   bits  0.. 3  zfunc   (D3DCMPFUNC, 1..8)
//   bit       4  zwrite  (BOOL)
//   bit       5  blend   (ALPHABLENDENABLE)
//   bits  6..10  src     (D3DBLEND)
//   bits 11..15  dst     (D3DBLEND)
//   bits 16..17  cull    (D3DCULL, 1..3)
//   bit      18  stencil (STENCILENABLE)
//
// The entry snapshot is keyed on the per-invocation MirrorDepthSnap local's
// address (the same identity DepthScopeEnd uses), never a single global
// slot, so nested invocations can never clobber each other's capture
// (AN9 row 11). No field is written to the device here - read-only "Get".
// ============================================================
struct MirrorStateReceiptSnap {
	DWORD zfunc, zwrite, blend, src, dst, cull, stencil;
};

enum { MIRROR_STATE_RECEIPT_SLOTS = 4 };
struct MirrorStateReceiptSlot {
	const MirrorDepthSnap *key;
	MirrorStateReceiptSnap snap;
	bool valid;
	bool haveSnap;
};
static MirrorStateReceiptSlot s_mirrorReceiptSlots[MIRROR_STATE_RECEIPT_SLOTS];
static unsigned s_mirrorReceiptNext = 0;
// Field names in the same order as MirrorStateReceiptSnap / the packer.
static const char *const kMirrorReceiptNames[7] = {
	"zfunc", "zwrite", "blend", "src", "dst", "cull", "stencil"
};

static bool
MirrorStateReceiptRead(MirrorStateReceiptSnap *out)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !out)
		return false;
	DWORD zfunc = 0, zwrite = 0, blend = 0, src = 0, dst = 0, cull = 0, stencil = 0;
	if(FAILED(dev->GetRenderState(D3DRS_ZFUNC, &zfunc)) ||
	   FAILED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &zwrite)) ||
	   FAILED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend)) ||
	   FAILED(dev->GetRenderState(D3DRS_SRCBLEND, &src)) ||
	   FAILED(dev->GetRenderState(D3DRS_DESTBLEND, &dst)) ||
	   FAILED(dev->GetRenderState(D3DRS_CULLMODE, &cull)) ||
	   FAILED(dev->GetRenderState(D3DRS_STENCILENABLE, &stencil)))
		return false;
	out->zfunc = zfunc;
	out->zwrite = zwrite;
	out->blend = blend;
	out->src = src;
	out->dst = dst;
	out->cull = cull;
	out->stencil = stencil;
	return true;
}

static DWORD
MirrorStateReceiptPack(const MirrorStateReceiptSnap *s)
{
	return ((s->zfunc & 0xFu) << 0)
	     | ((s->zwrite ? 1u : 0u) << 4)
	     | ((s->blend ? 1u : 0u) << 5)
	     | ((s->src & 0x1Fu) << 6)
	     | ((s->dst & 0x1Fu) << 11)
	     | ((s->cull & 0x3u) << 16)
	     | ((s->stencil ? 1u : 0u) << 18);
}

static MirrorStateReceiptSlot *
MirrorStateReceiptFind(const MirrorDepthSnap *key)
{
	for(int i = 0; i < MIRROR_STATE_RECEIPT_SLOTS; i++)
		if(s_mirrorReceiptSlots[i].valid && s_mirrorReceiptSlots[i].key == key)
			return &s_mirrorReceiptSlots[i];
	return NULL;
}

static void
MirrorStateReceiptBegin(const MirrorDepthSnap *key)
{
	if(!key || !d3d9device)
		return;
	MirrorStateReceiptSlot *slot = MirrorStateReceiptFind(key);
	if(!slot){
		const unsigned idx = s_mirrorReceiptNext++ % (unsigned)MIRROR_STATE_RECEIPT_SLOTS;
		slot = &s_mirrorReceiptSlots[idx];
		slot->key = key;
		slot->valid = true;
	}
	slot->haveSnap = MirrorStateReceiptRead(&slot->snap);
}

// Called from MirrorPass_SpanExit AFTER the depth and cull restores (the
// state the main view actually receives). Exported across TUs with a local
// declaration in mirror_spans.cpp (mirror_internal.h is not in this lane's
// write scope; same idiom as _rwD3D9RenderStateFlushCache above).
void
MirrorState_ReceiptEnd(const MirrorDepthSnap *key)
{
	if(!key)
		return;
	// Close the slot BEFORE the device check: a device that vanished between
	// Begin and End must not leave a slot marked valid on a dead stack key.
	MirrorStateReceiptSlot *slot = MirrorStateReceiptFind(key);
	if(!slot)
		return;
	slot->valid = false;
	if(!slot->haveSnap)
		return;
	slot->haveSnap = false;
	if(!d3d9device)
		return;

	MirrorStateReceiptSnap now;
	if(!MirrorStateReceiptRead(&now))
		return;

	const DWORD enterVals[7] = { slot->snap.zfunc, slot->snap.zwrite, slot->snap.blend,
				     slot->snap.src, slot->snap.dst, slot->snap.cull, slot->snap.stencil };
	const DWORD exitVals[7] = { now.zfunc, now.zwrite, now.blend,
				    now.src, now.dst, now.cull, now.stencil };
	int mismatch = 0;
	char names[96];
	int len = 0;
	names[0] = 0;
	for(int i = 0; i < 7; i++){
		if(enterVals[i] == exitVals[i])
			continue;
		mismatch++;
		const int n = snprintf(names + len, sizeof(names) - (size_t)len,
			"%s%s", len ? "," : "", kMirrorReceiptNames[i]);
		if(n > 0){
			len += n;
			if(len > (int)sizeof(names) - 1)
				len = (int)sizeof(names) - 1;
		}
	}

	const DWORD enterPack = MirrorStateReceiptPack(&slot->snap);
	const DWORD exitPack = MirrorStateReceiptPack(&now);
	if(mismatch > 0){
		if(dbglog_first("mirror_state_mismatch") || dbglog_throttle("mirror_state_mismatch"))
			dbglog("[MirrorState] enter=%08x exit=%08x mismatch=%d names=%s",
				(unsigned)enterPack, (unsigned)exitPack, mismatch, names);
	}else if(dbglog_throttle("mirror_state_receipt")){
		dbglog("[MirrorState] enter=%08x exit=%08x mismatch=%d",
			(unsigned)enterPack, (unsigned)exitPack, mismatch);
	}
}

bool
MirrorPass_DepthScopeBegin(MirrorDepthSnap *snap)
{
	if(!snap || !d3d9device)
		return false;
	MirrorStateReceiptBegin(snap);
	snap->rwZWrite = TRUE;
	snap->rwZTest = TRUE;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &snap->rwZWrite);
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &snap->rwZTest);

	snap->drvZWrite = TRUE;
	snap->drvZen = TRUE;
	snap->drvZFunc = D3DCMP_LESSEQUAL;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &snap->drvZWrite);
	RwD3D9GetRenderState(D3DRS_ZENABLE, &snap->drvZen);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &snap->drvZFunc);

	snap->devZWrite = TRUE;
	snap->devZen = TRUE;
	snap->devZFunc = D3DCMP_LESSEQUAL;
	return
		SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &snap->devZWrite)) &&
		SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &snap->devZen)) &&
		SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &snap->devZFunc));
}

void
MirrorPass_DepthScopeEnd(const MirrorDepthSnap *snap, bool valid)
{
	if(!snap || !d3d9device || !valid)
		return;
	const MirrorDepthSnap want = *snap;

	// Device-first decision (AN9 row 13, "snapshot once"): the raw L3 device
	// is the authoritative layer and the one the measured leak lived in (Z
	// off at the device while both caches claimed the world baseline). One
	// read of the trio decides; a rw/driver-only drift is harmless (the next
	// pipe entry forces all three layers) and is repaired by the full 3-layer
	// restore below whenever the device actually moved. This drops the
	// per-frame rw/driver re-reads.
	DWORD devZWrite = TRUE, devZen = TRUE, devZFunc = D3DCMP_LESSEQUAL;
	if(FAILED(d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZWrite)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_ZENABLE, &devZen)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_ZFUNC, &devZFunc)))
		return;

	// Device held the pre-span depth - healthy, silent.
	if(devZWrite == want.devZWrite && devZen == want.devZen &&
	   devZFunc == want.devZFunc)
		return;

	// Park-and-set the caches (a park->target pair cannot be no-op'd by
	// a value-compare skip), commit pending[], then pin the raw device.
	pipeRwParkSet(rwRENDERSTATEZWRITEENABLE, want.rwZWrite ? FALSE : TRUE, want.rwZWrite);
	pipeRwParkSet(rwRENDERSTATEZTESTENABLE, want.rwZTest ? FALSE : TRUE, want.rwZTest);
	pipeL2ParkSet(D3DRS_ZWRITEENABLE, want.drvZWrite ? D3DZB_FALSE : D3DZB_TRUE, want.drvZWrite);
	pipeL2ParkSet(D3DRS_ZENABLE, want.drvZen ? D3DZB_FALSE : D3DZB_TRUE, want.drvZen);
	pipeL2ParkSet(D3DRS_ZFUNC,
		(want.drvZFunc == D3DCMP_ALWAYS) ? D3DCMP_NEVER : D3DCMP_ALWAYS, want.drvZFunc);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ZWRITEENABLE, want.devZWrite);
	pipeL3Set(D3DRS_ZENABLE, want.devZen);
	pipeL3Set(D3DRS_ZFUNC, want.devZFunc);

	if(dbglog_first("mirror_depth_first") || dbglog_throttle("mirror_depth"))
		dbglog("[MirrorDepth] mirror span depth restored -> dev zw=%u zen=%u zfunc=%u "
		       "(span left zw=%u zen=%u zfunc=%u)",
			(unsigned)want.devZWrite, (unsigned)want.devZen, (unsigned)want.devZFunc,
			(unsigned)devZWrite, (unsigned)devZen, (unsigned)devZFunc);
}

