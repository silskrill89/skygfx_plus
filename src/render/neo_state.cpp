#include "skygfx.h"
#include "neo_state.h"

void
carFogSave3L(CarFogState3L *f)
{
	if(!f)
		return;
	// Pre-seeded (never bare): a failed Get leaves the out-param
	// untouched, so garbage must never reach a later restore. TRUE is
	// the game default; faithful capture is what matters here.
	f->rw = TRUE; f->drv = TRUE; f->dev = TRUE;
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &f->rw);
	RwD3D9GetRenderState(D3DRS_FOGENABLE, &f->drv);
	if(d3d9device){
		DWORD v = f->dev;
		d3d9device->GetRenderState(D3DRS_FOGENABLE, &v); f->dev = v;
	}
}

void
carFogDisable3L(void)
{
	// Deterministic entry: force all three layers OFF — a plain
	// RwRenderStateSet no-ops when the cache already holds 0 and can
	// never repair a device-side drift.
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, 0);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, FALSE);
	// Sanctioned L3 writer (pipeL3Set) instead of a raw
	// dev->SetRenderState: keeps the raw-write epoch / L3 shadow / state-
	// block cache honest (a raw move without an epoch bump lets a later
	// pipeDeviceStateSet skip its L3 repair on a stale "live" hit).
	if(d3d9device)
		pipeL3Set(D3DRS_FOGENABLE, FALSE);
}

void
carFogRestore3L(const CarFogState3L *f)
{
	if(!f)
		return;
	// rw first (so nested/consumer Gets see the restore), then driver
	// pending, then raw device — same direction as pipeExitAlphaMode;
	// the raw write is what closes the gap when a layer already held
	// the saved value (cache-only restore cannot).
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)f->rw);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, f->drv ? TRUE : FALSE);
	// L3 through pipeL3Set (sanctioned raw writer): same device pin as the
	// old raw SetRenderState, plus the epoch/shadow bookkeeping the
	// state-block fast path relies on.
	if(d3d9device)
		pipeL3Set(D3DRS_FOGENABLE, f->dev ? TRUE : FALSE);
}
// D3D-domain blend factors span D3DBLEND_ZERO(1)..D3DBLEND_INVSRCCOLOR2(17);
// 0 and out-of-range are failed-Get / foreign-raw-write garbage and clamp
// to the caller-named fallback (same spirit as pipeBlendToD3D, but the
// device layers may legitimately hold 14..17 — chars.cpp SSS uses
// D3DBLEND_BLENDFACTOR — so the bound is the D3D range, not the rw one).
static RwUInt32
carBlendClampDev(RwUInt32 v, RwUInt32 fallback)
{
	if(v < 1 || v > 17)
		return fallback;
	return v;
}

void
carBlendSave3L(CarBlendState3L *s)
{
	if(!s)
		return;
	// Pre-seeded with the world-canonical trio (TagRenderCB /
	// pipeEnterAlphaMode baseline) so a failed Get can never leak
	// garbage into the restore below.
	s->vtxRw = FALSE; s->srcRw = rwBLENDSRCALPHA; s->dstRw = rwBLENDINVSRCALPHA;
	s->rasRw = NULL;
	s->vtxDrv = FALSE; s->srcDrv = D3DBLEND_SRCALPHA; s->dstDrv = D3DBLEND_INVSRCALPHA;
	s->vtxDev = FALSE; s->srcDev = D3DBLEND_SRCALPHA; s->dstDev = D3DBLEND_INVSRCALPHA;

	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s->vtxRw);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s->srcRw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s->dstRw);
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &s->rasRw);

	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s->vtxDrv);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s->srcDrv);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s->dstDrv);

	if(d3d9device){
		DWORD v;
		v = s->vtxDev; d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &v); s->vtxDev = v;
		v = s->srcDev; d3d9device->GetRenderState(D3DRS_SRCBLEND, &v);         s->srcDev = v;
		v = s->dstDev; d3d9device->GetRenderState(D3DRS_DESTBLEND, &v);        s->dstDev = v;
	}
}

void
carBlendRestore3L(const CarBlendState3L *s)
{
	if(!s)
		return;
	// rw cache first, then driver pending, then raw device — each layer
	// gets its OWN saved value. This replaces the old hardcoded
	// SRCALPHA/INVSRCALPHA/VERTEXALPHA=0 literals (layer-1-only), which
	// (a) overwrote any caller that legitimately ran a different blend
	// and (b) double-no-op'd when the cache already held the literals,
	// permanently stranding layers (2)/(3) on the mask-pass values.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)s->vtxRw);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)s->srcRw);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)s->dstRw);
	// TEXTURERASTER: the mask pass left the cache bound to
	// reflectionMask->raster, so this Set is a real cache transition
	// (unless the caller had the very same raster bound — then every
	// layer already agrees and the no-op is correct) and RW's own flush
	// re-binds the driver/device stage-0 texture from the restored
	// raster. No raw IDirect3DBaseTexture9 poke: AddRef discipline on a
	// borrowed COM pointer would be the wrong tool here.
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)s->rasRw);

	// Bounded receipt (dbglog_throttle: <=1 per 2 s, fixed tag): a
	// disagreement in the SAVED values proves the entry state of this
	// span was already three-layer divergent (a leaked raw writer / an
	// earlier pass), i.e. the blend state being handed back is not a
	// coherent baseline. Read-only report of the capture.
	if((s->vtxRw != s->vtxDrv || s->vtxDrv != s->vtxDev ||
	    s->srcRw != s->srcDrv || s->srcDrv != s->srcDev ||
	    s->dstRw != s->dstDrv || s->dstDrv != s->dstDev) &&
	   dbglog_throttle("neo_state_blend3l"))
		dbglog("[NeoState] blend 3L entry drift: vtx=%u/%u/%u src=%u/%u/%u dst=%u/%u/%u ras=%p",
			(unsigned)s->vtxRw, (unsigned)s->vtxDrv, (unsigned)s->vtxDev,
			(unsigned)s->srcRw, (unsigned)s->srcDrv, (unsigned)s->srcDev,
			(unsigned)s->dstRw, (unsigned)s->dstDrv, (unsigned)s->dstDev,
			(void*)s->rasRw);

	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, s->vtxDrv ? TRUE : FALSE);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, carBlendClampDev(s->srcDrv, D3DBLEND_SRCALPHA));
	RwD3D9SetRenderState(D3DRS_DESTBLEND, carBlendClampDev(s->dstDrv, D3DBLEND_INVSRCALPHA));
	// L3 through pipeL3Set (sanctioned raw writer) so the raw-write epoch,
	// the L3 shadow and the state-block cache stay coherent with the
	// device write - a raw dev->SetRenderState here moved the device
	// without an epoch bump, letting a later pipeDeviceStateSet skip its
	// L3 pin on a stale "live" block hit and leave the leaked blend live.
	if(d3d9device){
		pipeL3Set(D3DRS_ALPHABLENDENABLE, s->vtxDev ? TRUE : FALSE);
		pipeL3Set(D3DRS_SRCBLEND, carBlendClampDev(s->srcDev, D3DBLEND_SRCALPHA));
		pipeL3Set(D3DRS_DESTBLEND, carBlendClampDev(s->dstDev, D3DBLEND_INVSRCALPHA));
	}
}

// Checked raw-geometry state hand-back for the RenderReflectionScene
// finally (RF7). A fault inside RestoreRawGeomStates would abort the rest
// of the __finally and skip the fog restore after it, so the call is
// fenced like every other renderer call in this span (same pattern as
// EnvSwapRestoreRT0 in envmap.cpp). POD-only body.
void
CarCheckedRawGeomRestore(const DWORD *state)
{
	if(!state)
		return;
	__try {
		RestoreRawGeomStates(state);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envtex_rawgeom_fault"))
			dbglog("[EnvTex] raw geometry state restore FAULT code=0x%08X", GetExceptionCode());
	}
}
void
carStage0Save(CarStage0State *s)
{
	if(!s)
		return;
	// Pre-seeded with the RW default stage-0 setup (defaultFuncs.cpp): a
	// failed Get leaves the out-param untouched, so garbage must never
	// reach the restore.
	s->colorOp = D3DTOP_MODULATE; s->colorArg1 = D3DTA_TEXTURE; s->colorArg2 = D3DTA_DIFFUSE;
	s->alphaOp = D3DTOP_MODULATE; s->alphaArg1 = D3DTA_TEXTURE; s->alphaArg2 = D3DTA_DIFFUSE;
	if(!d3d9device)
		return;
	d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &s->colorOp);
	d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &s->colorArg1);
	d3d9device->GetTextureStageState(0, D3DTSS_COLORARG2, &s->colorArg2);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &s->alphaOp);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &s->alphaArg1);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG2, &s->alphaArg2);
}

void
carStage0Restore(const CarStage0State *s)
{
	if(!s || !d3d9device)
		return;
	d3d9device->SetTextureStageState(0, D3DTSS_COLOROP, s->colorOp);
	d3d9device->SetTextureStageState(0, D3DTSS_COLORARG1, s->colorArg1);
	d3d9device->SetTextureStageState(0, D3DTSS_COLORARG2, s->colorArg2);
	d3d9device->SetTextureStageState(0, D3DTSS_ALPHAOP, s->alphaOp);
	d3d9device->SetTextureStageState(0, D3DTSS_ALPHAARG1, s->alphaArg1);
	d3d9device->SetTextureStageState(0, D3DTSS_ALPHAARG2, s->alphaArg2);
}
void
carSpecSave3L(CarSpecState3L *s)
{
	if(!s)
		return;
	// Pre-seeded (never bare): a failed Get leaves the out-param untouched,
	// so garbage must never reach the restore. TRUE/SRCALPHA/GREATER are the
	// world-canonical baseline.
	s->zwriteRw = TRUE; s->fogRw = TRUE;
	s->srcRw = rwBLENDSRCALPHA; s->dstRw = rwBLENDINVSRCALPHA;
	s->alphaTestRw = rwALPHATESTFUNCTIONGREATER; s->vtxAlphaRw = TRUE;
	s->zwriteDrv = TRUE; s->fogDrv = TRUE;
	s->srcDrv = D3DBLEND_SRCALPHA; s->dstDrv = D3DBLEND_INVSRCALPHA;
	s->alphaFuncDrv = D3DCMP_GREATER; s->alphaBlendDrv = TRUE;
	s->zwriteDev = TRUE; s->fogDev = TRUE;
	s->srcDev = D3DBLEND_SRCALPHA; s->dstDev = D3DBLEND_INVSRCALPHA;
	s->alphaFuncDev = D3DCMP_GREATER; s->alphaBlendDev = TRUE;

	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s->zwriteRw);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &s->fogRw);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s->srcRw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s->dstRw);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &s->alphaTestRw);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s->vtxAlphaRw);

	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s->zwriteDrv);
	RwD3D9GetRenderState(D3DRS_FOGENABLE, &s->fogDrv);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s->srcDrv);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s->dstDrv);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &s->alphaFuncDrv);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s->alphaBlendDrv);

	if(d3d9device){
		DWORD v;
		v = s->zwriteDev; d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &v);     s->zwriteDev = v;
		v = s->fogDev;    d3d9device->GetRenderState(D3DRS_FOGENABLE, &v);        s->fogDev = v;
		v = s->srcDev;    d3d9device->GetRenderState(D3DRS_SRCBLEND, &v);         s->srcDev = v;
		v = s->dstDev;    d3d9device->GetRenderState(D3DRS_DESTBLEND, &v);        s->dstDev = v;
		v = s->alphaFuncDev; d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &v);     s->alphaFuncDev = v;
		v = s->alphaBlendDev; d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &v); s->alphaBlendDev = v;
	}
}

// First layer capture inside the state's legal domain wins; the canonical
// fallback is last so a triple failed-Get can never leak garbage.
static RwUInt32
carSpecPick(RwUInt32 rw, RwUInt32 drv, RwUInt32 dev, RwUInt32 minV, RwUInt32 maxV, RwUInt32 fallback)
{
	RwUInt32 v = rw;
	if(v < minV || v > maxV) v = drv;
	if(v < minV || v > maxV) v = dev;
	if(v < minV || v > maxV) v = fallback;
	return v;
}

// Blend-factor pick with the real per-layer domains: the rw cache only
// spans rwBLENDZERO(1)..rwBLENDSRCALPHASAT(11), but the D3D driver/device
// layers also legitimately carry the raw-only extras
// D3DBLEND_BLENDFACTOR(14)..D3DBLEND_INVSRCCOLOR2(17) (chars.cpp SSS uses
// BLENDFACTOR - see carBlendClampDev above). Picking with the rw bound
// rejected a valid D3D value and clobbered it with the fallback;
// pipeDeviceStateSet already skips its L1 leg for values > 11.
static RwUInt32
carSpecPickBlend(RwUInt32 rw, RwUInt32 drv, RwUInt32 dev, RwUInt32 fallback)
{
	RwUInt32 v = rw;
	if(v < 1 || v > 11) v = drv;
	if(v < 1 || v > 17) v = dev;
	if(v < 1 || v > 17) v = fallback;
	return v;
}

void
carSpecRestore3L(const CarSpecState3L *s)
{
	if(!s)
		return;
	RwUInt32 zwrite = carSpecPick(s->zwriteRw, s->zwriteDrv, s->zwriteDev, 0, 1, TRUE);
	RwUInt32 fog    = carSpecPick(s->fogRw, s->fogDrv, s->fogDev, 0, 1, TRUE);
	RwUInt32 src    = carSpecPickBlend(s->srcRw, s->srcDrv, s->srcDev, rwBLENDSRCALPHA);
	RwUInt32 dst    = carSpecPickBlend(s->dstRw, s->dstDrv, s->dstDev, rwBLENDINVSRCALPHA);
	RwUInt32 afunc  = carSpecPick(s->alphaTestRw, s->alphaFuncDrv, s->alphaFuncDev, 1, 8, rwALPHATESTFUNCTIONGREATER);
	RwUInt32 valpha = carSpecPick(s->vtxAlphaRw, s->alphaBlendDrv, s->alphaBlendDev, 0, 1, TRUE);

	// Bounded receipt (dbglog_throttle: <=1 per 2 s, fixed tag): reports a
	// divergent entry snapshot (leak into the neo pass) and a preserved
	// raw-only D3D blend factor (>11) that the old rw-bounded pick
	// clobbered to the fallback. Read-only over the capture.
	if((s->zwriteRw != s->zwriteDrv || s->zwriteDrv != s->zwriteDev ||
	    s->fogRw != s->fogDrv || s->fogDrv != s->fogDev ||
	    s->srcRw != s->srcDrv || s->srcDrv != s->srcDev ||
	    s->dstRw != s->dstDrv || s->dstDrv != s->dstDev ||
	    s->alphaTestRw != s->alphaFuncDrv || s->alphaFuncDrv != s->alphaFuncDev ||
	    s->vtxAlphaRw != s->alphaBlendDrv || s->alphaBlendDrv != s->alphaBlendDev ||
	    src > 11 || dst > 11) &&
	   dbglog_throttle("neo_state_spec3l"))
		dbglog("[NeoState] spec 3L entry drift: zw=%u/%u/%u fog=%u/%u/%u src=%u/%u/%u dst=%u/%u/%u af=%u/%u/%u va=%u/%u/%u pick src=%u dst=%u",
			(unsigned)s->zwriteRw, (unsigned)s->zwriteDrv, (unsigned)s->zwriteDev,
			(unsigned)s->fogRw, (unsigned)s->fogDrv, (unsigned)s->fogDev,
			(unsigned)s->srcRw, (unsigned)s->srcDrv, (unsigned)s->srcDev,
			(unsigned)s->dstRw, (unsigned)s->dstDrv, (unsigned)s->dstDev,
			(unsigned)s->alphaTestRw, (unsigned)s->alphaFuncDrv, (unsigned)s->alphaFuncDev,
			(unsigned)s->vtxAlphaRw, (unsigned)s->alphaBlendDrv, (unsigned)s->alphaBlendDev,
			(unsigned)src, (unsigned)dst);

	// One write per state moves L1+L2+L3 together; pipeDeviceStateSet maps
	// the rw twins internally (ALPHABLENDENABLE <-> VERTEXALPHAENABLE,
	// ALPHAFUNC <-> ALPHATESTFUNCTION). This also closes the old
	// VERTEXALPHAENABLE=1 leak: it is restored here alongside the rest.
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, zwrite ? TRUE : FALSE);
	pipeDeviceStateSet(D3DRS_FOGENABLE, fog ? TRUE : FALSE);
	pipeDeviceStateSet(D3DRS_SRCBLEND, src);
	pipeDeviceStateSet(D3DRS_DESTBLEND, dst);
	pipeDeviceStateSet(D3DRS_ALPHAFUNC, afunc);
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, valpha ? TRUE : FALSE);
}
