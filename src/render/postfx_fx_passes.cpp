// =============================================================================
// postfx_fx_passes.cpp - FX fullscreen pass core split out of postfx.cpp:
// FxPassToRT and FxFramePass (fullscreen pass helpers) plus DrawSunShafts and
// DrawDOF (the first two FX passes; the bloom section comment stays with them).
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original (plus this header). Linkage edits in this
// step: `static` stripped from FxPassToRT and FxFramePass (declared in
// postfx_internal.h under the postfx_fx_passes.cpp seam) so the later FX passes
// in postfx.cpp (DrawBloom/DrawChromaticAberration/DrawFilmGrain/DrawFXAA3) can
// call them. DrawSunShafts/DrawDOF are unchanged externals declared in postfx.h.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"
#include "postfx_temporal.h"
#include "depthhook.h"


// Draw a fullscreen pass into a raw D3D9 RT surface. Mirrors the proven
// RenderLumaPass idiom (RT/viewport swap, ImmediateMode save-restore) plus:
// optional extra stage-1 bind (DOF depth) and additive blending (bloom
// upsample accumulation - the Bloom_Upsample.hlsl contract explicitly makes
// the accumulate the C++ lane's job via ONE/ONE).
void FxPassToRT(IDirect3DSurface9 *dst, int w, int h, void *ps,
                       RwRaster *srcRas, IDirect3DTexture9 *src0,
                       IDirect3DTexture9 *src1, bool additive, const char *tag)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !dst || !ps || w < 1 || h < 1)
		return;
	FxAssertRTSize(dst, w, h, tag);

	// Blend-leak fix: snapshot the pre-pass device blend block and restore it
	// through all three layers at cleanup. The non-additive branch writes
	// ONE/ZERO (replace) below; without a raw snapshot the rw-cache-only
	// cleanup left ONE/ZERO in the driver cache + device, which later passes'
	// RestoreRawGeomStates entry snapshots kept re-applying until PostFx.exit -
	// coronas drawn in between rendered as opaque black squares.
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);

	// Raw sampler CLAMP below bypasses the rw cache (no L2 twin); capture the
	// pre-pass state per touched stage so later WRAP-expecting passes are not
	// left sampling clamped. Restored in the shared cleanup below.
	DWORD s0AddrU = D3DTADDRESS_WRAP, s0AddrV = D3DTADDRESS_WRAP;
	DWORD s0Min = D3DTEXF_LINEAR, s0Mag = D3DTEXF_LINEAR;
	DWORD s1AddrU = D3DTADDRESS_WRAP, s1AddrV = D3DTADDRESS_WRAP;
	DWORD s1Min = D3DTEXF_LINEAR, s1Mag = D3DTEXF_LINEAR;
	bool s0SampSaved = false, s1SampSaved = false;

	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	D3DVIEWPORT9 oldVP;
	bool haveVP = false;
	bool haveDS = false;
	// Checked save: SetRenderTarget(0, NULL) is invalid in D3D9, so a NULL
	// oldRT can never be restored - binding `dst` would leave the scratch
	// surface permanently bound as RT0 (the live scene then renders into the
	// scratch and the scratch shows on screen; same doctrine as
	// guardedClearRTAndRestore). Skip the pass when the target cannot be saved.
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	// Checked DS save: on failure the out pointer is not guaranteed to have
	// been written, so read into a NULL-initialised temp and release it if the
	// call failed (never Release a slot the runtime may have left alone).
	IDirect3DSurface9 *tmpDS = NULL;
	HRESULT hrGetDS = dev->GetDepthStencilSurface(&tmpDS);
	if(SUCCEEDED(hrGetDS)){
		oldDS = tmpDS;
		haveDS = true;
	}else if(tmpDS){
		tmpDS->Release();
	}
	// Capture flag: a failed GetViewport leaves the stack slot undefined, and
	// replaying it into SetViewport would corrupt the viewport instead of
	// restoring it (same capture-flag doctrine as guardedClearRTAndRestore).
	// A missing DS capture is equally unreplayable - it is restored only when
	// captured.
	if(SUCCEEDED(dev->GetViewport(&oldVP)))
		haveVP = true;
	else if(dbglog_throttle("fxpass_rt_vp_get_fail"))
		dbglog("[FxPass] pass->RT %s: GetViewport failed - pre-pass viewport cannot be restored", tag);
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("fxpass_rt_get_fail"))
			dbglog("[FxPass] pass->RT %s: GetRenderTarget failed hr=0x%08X - pass skipped (no restore target)",
				tag, (unsigned)hrGetRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}
	if(!haveDS && dbglog_throttle("fxpass_rt_ds_get_fail"))
		dbglog("[FxPass] pass->RT %s: GetDepthStencilSurface failed hr=0x%08X - pre-pass DS cannot be restored",
			tag, (unsigned)hrGetDS);
	// Save + disable the scissor test: the fullscreen quad is clipped to the
	// scissor rect when D3DRS_SCISSORTESTENABLE is on, so a stale rect would
	// leave part of the scratch RT undefined. Restored raw after the RT
	// restore (no rw twin for scissor); SetRenderTarget resets the scissor
	// rect for the new target, so rect/enable are re-applied afterwards.
	// Capture flags per slot: neither enable nor rect is replayed unless read.
	DWORD oldScissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT oldScissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	// Checked bind: on failure the OLD target stays bound and the fullscreen
	// draw below would composite this pass's output into the scene (e.g. a
	// never-written scratch sampled by the next stage). Skip the pass instead.
	HRESULT hrRT = dev->SetRenderTarget(0, dst);
	if(FAILED(hrRT)){
		if(dbglog_throttle("fxpass_rt_fail"))
			dbglog("[FxPass] pass->RT %s: SetRenderTarget failed hr=0x%08X - pass skipped", tag, (unsigned)hrRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}
	// Pre-seed the depth snapshot so the cleanup below never replays an
	// uninitialised stack slot if a fault fires before FxProfileFullscreenPass
	// runs its own FxSaveDepthState call (SEH body below).
	FxDepthState depth;
	FxSaveDepthState(&depth);
	__try {
	dev->SetDepthStencilSurface(NULL);
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	D3DVIEWPORT9 vp = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };
	if(FAILED(dev->SetViewport(&vp)) && dbglog_throttle("fxpass_rt_vp_fail"))
		dbglog("[FxPass] pass->RT %s: SetViewport %dx%d failed - quad drawn into stale viewport", tag, w, h);

	if(srcRas){
		// Stage-0 bind through the RW cache with a forced NULL -> raster
		// transition (RenderLumaPass doctrine). When a preceding pass already
		// left this same raster in L1 AND applied[] (the CF grade pass / a
		// prior FxPass just drew the front buffer), the RwRenderStateSet is a
		// value no-op, so the pre-draw flush emits nothing and the raw NULL
		// sticks -> the shader samples an unbound stage 0. Commit NULL to
		// applied[] first so the raster set below is a real transition.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		_rwD3D9RenderStateFlushCache();
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)srcRas);
	}else if(src0){
		dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &s0AddrU);
		dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &s0AddrV);
		dev->GetSamplerState(0, D3DSAMP_MINFILTER, &s0Min);
		dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &s0Mag);
		s0SampSaved = true;
		// Same desync, mirror direction: the raw bind below must survive the
		// pre-draw flush, so commit whatever stage-0 raster the previous pass
		// left pending (FxPassToRT teardown sets L1 = NULL and nothing re-emits
		// it). After the commit cache == applied == NULL, so the flush has
		// nothing to re-emit and the raw src0 bind sticks. Sampler capture is
		// unaffected (it reads the device, not the cache). Stage 1+ has no rw
		// twin, so the src1 bind below needs no commit.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		_rwD3D9RenderStateFlushCache();
		dev->SetTexture(0, src0);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	}
	if(src1){
		dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &s1AddrU);
		dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &s1AddrV);
		dev->GetSamplerState(1, D3DSAMP_MINFILTER, &s1Min);
		dev->GetSamplerState(1, D3DSAMP_MAGFILTER, &s1Mag);
		s1SampSaved = true;
		dev->SetTexture(1, src1);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	}
	if(((s0SampSaved && (s0AddrU != D3DTADDRESS_WRAP || s0AddrV != D3DTADDRESS_WRAP ||
	                     s0Min != D3DTEXF_LINEAR || s0Mag != D3DTEXF_LINEAR)) ||
	    (s1SampSaved && (s1AddrU != D3DTADDRESS_WRAP || s1AddrV != D3DTADDRESS_WRAP ||
	                     s1Min != D3DTEXF_LINEAR || s1Mag != D3DTEXF_LINEAR))) &&
	   dbglog_throttle("pf_fxpass_samp"))
		dbglog("[FX] pass->RT %s sampler capture != WRAP/LINEAR (restored): s0 u=%lu v=%lu min=%lu mag=%lu | s1 u=%lu v=%lu min=%lu mag=%lu",
			tag, s0AddrU, s0AddrV, s0Min, s0Mag, s1AddrU, s1AddrV, s1Min, s1Mag);

	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	FxProfileFullscreenPass(&depth);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	if(additive){
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	}else{
		// Non-additive passes REPLACE the destination. ImmediateModeRenderStatesSet()
		// leaves vertex-alpha blending ON (SRCALPHA/INVSRCALPHA), so a target whose
		// alpha is not 1 - or a leaked blend block - darkens/no-ops the pass. Force
		// ONE/ZERO + blend OFF on the rw cache and the raw device; RestoreRawGeomStates
		// below restores the pre-pass block. (The header comment already promised
		// this branch wrote ONE/ZERO; the code was missing it.)
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	}

	SetupFullscreenQuad((float)w, (float)h);
	if(dbglog_throttle("pf_fxpass"))
		dbglog("[FX] pass->RT %s: ps=%p dst=%p %dx%d src0=%s s1=%p add=%d",
			tag, ps, (void*)dst, w, h,
			srcRas ? "raster(FB)" : (src0 ? "tex0" : "none"), (void*)src1, (int)additive);
	guardedIm2DRender(ps, rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6, tag);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[FxPass] pass->RT %s: FAULT code=0x%08X during pass - running cleanup",
			tag, GetExceptionCode());
	}

	// Restore phase SEH-fenced: a fault while restoring one underlying
	// resource (blend block, sampler, RT/DS/viewport) must not skip the
	// remaining restores or the refcount releases below.
	__try {
	// Cleanup - blend OFF through the RW cache FIRST (guaranteed transition ->
	// pushes L2+L3). Factors go back through the cache too; the raw snapshot
	// below restores the pre-pass block on top.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	CPostEffects::ImmediateModeRenderStatesReStore();
	// 3-layer restore of the SAVED pre-pass blend block (rw cache + RwD3D9
	// driver cache + raw device).
	if(rawGeomSaved)
		RestoreRawGeomStates(rawGeom);

	// Restore the captured raw sampler state (L3 has no rw twin) before the
	// texture unbind, then clear raw sampler binds AND the rw cache's stage-0
	// raster (RenderLumaPass doctrine: a leaked raw bind leaves the next pass
	// sampling NULL).
	if(s0SampSaved){
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, s0AddrU);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, s0AddrV);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, s0Min);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, s0Mag);
	}
	if(s1SampSaved){
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, s1AddrU);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, s1AddrV);
		dev->SetSamplerState(1, D3DSAMP_MINFILTER, s1Min);
		dev->SetSamplerState(1, D3DSAMP_MAGFILTER, s1Mag);
	}
	dev->SetTexture(0, NULL);
	dev->SetTexture(1, NULL);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);

	// Restore the target FIRST (SetRenderTarget resets the viewport and
	// scissor rect for the new target), then DS, scissor rect/enable, then
	// the saved viewport. Every replay is capture-flagged: a failed capture
	// above leaves that slot unrestored instead of writing stack garbage.
	HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
	if(FAILED(hrRestore) && dbglog_throttle("fxpass_rt_restore_fail"))
		dbglog("[FxPass] pass->RT %s: restore SetRenderTarget failed hr=0x%08X (scratch RT stays bound)",
			tag, (unsigned)hrRestore);
	if(haveDS)
		dev->SetDepthStencilSurface(oldDS);
	if(haveScissorRect)
		dev->SetScissorRect(&oldScissorRect);
	if(haveScissorEnable)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	if(haveVP)
		dev->SetViewport(&oldVP);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[FxPass] pass->RT %s: restore FAULT code=0x%08X", tag, GetExceptionCode());
	}
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
	// Depth restore LAST (device authority). The pass body and the restore
	// block are SEH-fenced above, so this runs on the fault path too; the
	// SetRenderTarget early return happens before any state was touched.
	FxRestoreDepthState(&depth);
	if(dbglog_throttle("pf_fxpass2"))
		dbglog("[FX] pass->RT %s done: RT+DS+viewport restored, s0/s1+rw raster cleared",
			tag);
}

// Full-frame pass onto the CURRENT RT (the camera raster): s0 = front buffer
// (colorfilterVerts map UV 0..1 over the padded FB - the ColourFilter_Modern/
// DrawGodRays sampling convention), optional raw s1/s2 for combine/composite
// passes. Additive only for the GodRays-contract sun shafts; every other
// consumer replaces the frame (their shaders emit full-frame colour).
void FxFramePass(void *ps, IDirect3DTexture9 *src1, IDirect3DTexture9 *src2,
                        bool additive, const char *tag)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !ps || !CPostEffects::pRasterFrontBuffer)
		return;

	// Stage-1/2 raw binds below bypass the rw cache (no L2 twin): capture the
	// pre-pass sampler state per touched stage so the CLAMP/LINEAR writes do
	// not leak into later passes (same contract as FxPassToRT).
	DWORD s1AddrU = D3DTADDRESS_WRAP, s1AddrV = D3DTADDRESS_WRAP;
	DWORD s1Min = D3DTEXF_LINEAR, s1Mag = D3DTEXF_LINEAR;
	DWORD s2AddrU = D3DTADDRESS_WRAP, s2AddrV = D3DTADDRESS_WRAP;
	DWORD s2Min = D3DTEXF_LINEAR, s2Mag = D3DTEXF_LINEAR;
	bool s1SampSaved = false, s2SampSaved = false;

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);
	// This pass draws ONTO the current RT (camera raster) and never swaps
	// RT0/DS, so there is nothing to bind/restore for those. The viewport and
	// scissor are still captured (checked, with flags) so cleanup only
	// replays slots that were actually read: a failed GetViewport/GetScissorRect
	// must not write an undefined stack value into the device.
	D3DVIEWPORT9 oldVP;
	bool haveVP = false;
	if(SUCCEEDED(dev->GetViewport(&oldVP)))
		haveVP = true;
	// Checked RT0 probe: drawing with no render target bound is invalid in
	// D3D9; skip the frame pass when the current target cannot be read
	// (same doctrine as FxPassToRT's GetRenderTarget gate). Probe only - the
	// reference is released immediately, the target stays bound.
	IDirect3DSurface9 *curRT = NULL;
	HRESULT hrGetRT = dev->GetRenderTarget(0, &curRT);
	if(FAILED(hrGetRT) || !curRT){
		if(dbglog_throttle("fxframe_rt_get_fail"))
			dbglog("[FxPass] pass->cameraRT %s: GetRenderTarget failed hr=0x%08X - pass skipped (no bound target)",
				tag, (unsigned)hrGetRT);
		if(curRT) curRT->Release();
		return;
	}
	curRT->Release();
	// Save + disable the scissor test: this pass draws a full-frame quad onto
	// the current (camera) RT, which a stale scissor rect would clip (partial
	// frame left ungraded). Raw restore at cleanup (no rw twin for scissor).
	// Both capture slots are flag-tracked; enable is only replayed when read.
	DWORD oldScissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT oldScissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	// Pre-seed the depth snapshot so the cleanup below never replays an
	// uninitialised stack slot if a fault fires before FxProfileFullscreenPass
	// runs its own FxSaveDepthState call (SEH body below).
	FxDepthState depth;
	FxSaveDepthState(&depth);
	__try {
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	// Defensive: a leaked half/quarter-res viewport from a prior pass would
	// clip this full-screen camera-RT draw and leave a horizontal (and/or
	// vertical) seam at the viewport boundary (timecycle-coloured line when
	// the pass blends fog/grade; 2027-01 seam report). Force full camera size.
	{
		int fxW = 0, fxH = 0;
		if(GetScreenSize(&fxW, &fxH) && fxW > 0 && fxH > 0){
			D3DVIEWPORT9 fullVP = { 0, 0, (DWORD)fxW, (DWORD)fxH, 0.0f, 1.0f };
			dev->SetViewport(&fullVP);
		}
	}
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	FxProfileFullscreenPass(&depth);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	if(additive){
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	}else{
		// REPLACE contract (CA/Grain/FXAA3/composite/DOF combine): force ONE/ZERO
		// + blend OFF. ImmediateModeRenderStatesSet() enables SRCALPHA/INVSRCALPHA
		// and colorfilterVerts carry alpha 0; without this a non-opaque FB alpha
		// (or a leaked blend block) modulates/zeroes the full-frame output.
		// RestoreRawGeomStates below restores the pre-pass block.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	}

	// Stage-0 bind through the RW cache with the SAME forced NULL -> raster
	// transition as FxPassToRT (RenderLumaPass doctrine). A preceding pass
	// that raw-cleared stage 0 (ColourFilter_Modern cleanup, FxPassToRT
	// teardown, UpdateFrontBuffer) while the driver cache still reports
	// applied[]=FB makes the FB set a value no-op: the flush emits nothing
	// and the shader samples an unbound stage 0 (white texel -> full-frame
	// whiteout on CA/Grain/FXAA3/composite). Commit NULL first, flush, then
	// request FB so the pre-draw flush is a real transition.
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	_rwD3D9RenderStateFlushCache();
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);
	if(src1){
		dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &s1AddrU);
		dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &s1AddrV);
		dev->GetSamplerState(1, D3DSAMP_MINFILTER, &s1Min);
		dev->GetSamplerState(1, D3DSAMP_MAGFILTER, &s1Mag);
		s1SampSaved = true;
		dev->SetTexture(1, src1);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	}
	if(src2){
		dev->GetSamplerState(2, D3DSAMP_ADDRESSU, &s2AddrU);
		dev->GetSamplerState(2, D3DSAMP_ADDRESSV, &s2AddrV);
		dev->GetSamplerState(2, D3DSAMP_MINFILTER, &s2Min);
		dev->GetSamplerState(2, D3DSAMP_MAGFILTER, &s2Mag);
		s2SampSaved = true;
		dev->SetTexture(2, src2);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	}
	if(((s1SampSaved && (s1AddrU != D3DTADDRESS_WRAP || s1AddrV != D3DTADDRESS_WRAP ||
	                     s1Min != D3DTEXF_LINEAR || s1Mag != D3DTEXF_LINEAR)) ||
	    (s2SampSaved && (s2AddrU != D3DTADDRESS_WRAP || s2AddrV != D3DTADDRESS_WRAP ||
	                     s2Min != D3DTEXF_LINEAR || s2Mag != D3DTEXF_LINEAR))) &&
	   dbglog_throttle("pf_fxframe_samp"))
		dbglog("[FX] pass->cameraRT %s sampler capture != WRAP/LINEAR (restored): s1 u=%lu v=%lu min=%lu mag=%lu | s2 u=%lu v=%lu min=%lu mag=%lu",
			tag, s1AddrU, s1AddrV, s1Min, s1Mag, s2AddrU, s2AddrV, s2Min, s2Mag);

	if(dbglog_throttle("pf_fxframe"))
		dbglog("[FX] pass->cameraRT %s: ps=%p s0=pRasterFrontBuffer(%p) s1=%p s2=%p add=%d",
			tag, ps, (void*)CPostEffects::pRasterFrontBuffer, (void*)src1, (void*)src2, (int)additive);
	guardedIm2DRender(ps, rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6, tag);
	// This pass just rendered into the camera raster: bump the front-buffer
	// copy generation so the coalescer (UFB window) cannot skip the copy that
	// publishes it. Without the mark, sun shafts/DOF/bloom/CA/grain output is
	// overwritten by the colour filter's stale front-buffer grade.
	UFB_MarkCameraDirty();
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[FxPass] pass->cameraRT %s: FAULT code=0x%08X during pass - running cleanup",
			tag, GetExceptionCode());
	}

	// Restore phase SEH-fenced: a fault while restoring one underlying
	// resource (sampler, blend, scissor, viewport) must not skip the rest.
	__try {
	// Restore the captured raw sampler state (L3 has no rw twin) before the
	// texture unbinds, so the next WRAP-expecting pass is not left clamped.
	if(s1SampSaved){
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, s1AddrU);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, s1AddrV);
		dev->SetSamplerState(1, D3DSAMP_MINFILTER, s1Min);
		dev->SetSamplerState(1, D3DSAMP_MAGFILTER, s1Mag);
	}
	if(s2SampSaved){
		dev->SetSamplerState(2, D3DSAMP_ADDRESSU, s2AddrU);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSV, s2AddrV);
		dev->SetSamplerState(2, D3DSAMP_MINFILTER, s2Min);
		dev->SetSamplerState(2, D3DSAMP_MAGFILTER, s2Mag);
	}
	if(src1) dev->SetTexture(1, NULL);
	if(src2) dev->SetTexture(2, NULL);
	// Clear the raw stage-0 bind too (RenderLumaPass doctrine); the entry
	// NULL-commit makes the next pass's FB bind a real transition regardless
	// of what the rw driver cache thinks applied[] holds.
	dev->SetTexture(0, NULL);
	// Cleanup - no TRUE re-set: RestoreRawGeomStates below restores the
	// pre-pass snapshot through all three layers, and the next consumer pass
	// sets its own blend state on entry.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved)
		RestoreRawGeomStates(rawGeom);
	// Raw scissor restore (rect then enable), no rw twin. Each slot is
	// replayed only when its capture above succeeded.
	if(haveScissorRect)
		dev->SetScissorRect(&oldScissorRect);
	if(haveScissorEnable)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	// Viewport replayed only when the pre-pass capture succeeded (the pass
	// does not swap the viewport, so this is a same-value replay that guards
	// the slot against a failed capture; see the capture-flag doctrine).
	if(haveVP)
		dev->SetViewport(&oldVP);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[FxPass] pass->cameraRT %s: restore FAULT code=0x%08X", tag, GetExceptionCode());
	}
	// Depth restore LAST (device authority), after ReStore/RawGeom which have
	// no ZFUNC twin. The pass body and the restore block are SEH-fenced
	// above, so this runs on the fault path as well.
	FxRestoreDepthState(&depth);
	if(dbglog_throttle("pf_fxframe2"))
		dbglog("[FX] pass->cameraRT %s done: ImmediateMode+RawGeom restored, fog/z re-enabled", tag);
}

// 1) Sun shafts - pre-tonemap, additive rays (GodRays-compatible contract;
// see the CONTRACT ASSUMPTIONS block).
void DrawSunShafts(void)
{
	FxLoadShaders();
	if(postfx_lf() || !config || !config->sunShaftsEnable || !s_fx.sunShafts)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	float sunX = 0.5f, sunY = 0.5f;
	if(!FxGetSunScreenPos(&sunX, &sunY))
		return;
	// Finite guard: a non-finite sun position would put NaN into the shader's
	// offset vector and black out the whole additive pass. Self-compare is
	// false only for NaN.
	if(!(sunX == sunX) || !(sunY == sunY)){
		if(dbglog_throttle("fx"))
			dbglog("[FX] SunShafts skip: non-finite sun screen pos (NaN)");
		return;
	}

	if(dbglog_throttle("fx"))
		dbglog("[FX] SunShafts enable: sun=(%.2f,%.2f) density=%.2f decay=%.2f ps=%p",
			sunX, sunY, config->sunShaftsDensity, config->sunShaftsDecay, s_fx.sunShafts);

	// Exposure is config-driven (config->godRaysExposure - the same per-sample
	// brightness knob the God Rays lane uses), sanitized like DrawGodRays so a
	// zero-init config does not collapse the pass. exposure<=0 is exactly the
	// shader's own black-out branch, so skipping the draw there is pixel-neutral
	// (ONE/ONE adds 0) and provable in the log.
	// Finite clamp: <=0 / NaN falls back to the default; an absurdly large
	// (or +inf) value is capped so the additive sum cannot reach non-finite
	// in the shader. All in-range values are unchanged.
	float exposure = config->godRaysExposure;
	if(!(exposure > 0.0f))
		exposure = kSunShaftsExposureDefault;
	if(exposure > 1.0f)
		exposure = 1.0f;

	static bool s_shaftsGateLogged = false;
	if(exposure <= 0.0f){
		if(!s_shaftsGateLogged){
			s_shaftsGateLogged = true;
			dbglog("[FX] SunShafts eye-gate: exposure=0 -> draw skipped");
		}
		return;
	}

	// Below every gate: the pass only syncs the front buffer when it draws.
	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	// Sanitize like DrawGodRays: zero-init/non-finite config must not collapse
	// the pass. Density is documented 0..1: <=0/NaN -> default, >1 cap to 1.
	// Decay is documented 0..1: anything outside (0,1] (incl. NaN) -> 1.0.
	float density = config->sunShaftsDensity;
	if(!(density > 0.0f)) density = 0.84f;
	if(density > 1.0f) density = 1.0f;
	float decay = config->sunShaftsDecay;
	if(!(decay > 0.0f && decay <= 1.0f)) decay = 1.0f;

	float c0[4] = { sunX, sunY, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, c0, 1);
	float c1[4] = { density, decay, exposure, kSunShaftsWeight };
	RwD3D9SetPixelShaderConstant(1, c1, 1);
	float c2[4] = { kSunShaftsTintRGB, kSunShaftsTintRGB, kSunShaftsTintRGB, 1.0f };
	RwD3D9SetPixelShaderConstant(2, c2, 1);

	static bool s_shaftsLayoutLogged = false;
	if(!s_shaftsLayoutLogged){
		s_shaftsLayoutLogged = true;
		dbglog("[FX] SunShafts c1=(%.3f,%.3f,%.4f,%.3f) c2=(%.1f,%.1f,%.1f,%.1f)",
		       c1[0], c1[1], c1[2], c1[3], c2[0], c2[1], c2[2], c2[3]);
	}

	FxFramePass(s_fx.sunShafts, NULL, NULL, true, "fx_sunshafts");
	static bool s_shaftsArmedLogged = false;
	if(!s_shaftsArmedLogged){
		s_shaftsArmedLogged = true;
		dbglog("[FX] SunShafts armed+drawn: sun=(%.2f,%.2f) exposure=%.4f",
		       sunX, sunY, exposure);
	}
}

// 2) DOF - CoC -> bokeh -> tent on half-res intermediates, combine full-res.
//    Depth source = g_ssaoDepthTex (INTZ/depthhook alias); without it CoC
//    cannot be computed and the pass degrades to off.
extern IDirect3DTexture9 *g_ssaoDepthTex;
void DrawDOF(void)
{
	FxLoadShaders();
	if(postfx_lf() || !config || !config->dofEnable)
		return;
	if(!s_fx.dofCoC || !s_fx.dofBokeh || !s_fx.dofTent || !s_fx.dofCombine)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas)
		return;
	int w = camRas->width, h = camRas->height;
	if(w < 1 || h < 1)
		return;
	if(!g_ssaoDepthTex){
		if(dbglog_throttle("fx"))
			dbglog("[FX] DOF skip: g_ssaoDepthTex NULL (no depth for CoC)");
		return;
	}
	int hw = max(1, w / 2), hh = max(1, h / 2);
	if(!FxEnsureDofRTs(hw, hh))
		return;

	// Finite clamps for the config-driven DOF constants: NaN/negative falls
	// back to the shipped default (`!(x >= 0)` is true for NaN), extreme
	// values are capped so the shader math cannot reach non-finite. Every
	// valid in-range config value is passed through unchanged.
	float dofFocusDistance = config->dofFocusDistance;
	if(!(dofFocusDistance >= 0.0f)) dofFocusDistance = 20.0f;
	if(dofFocusDistance > 1e4f) dofFocusDistance = 1e4f;
	float dofFocusRange = config->dofFocusRange;
	if(!(dofFocusRange >= 0.0f)) dofFocusRange = 15.0f;
	if(dofFocusRange > 1e4f) dofFocusRange = 1e4f;
	float dofBokehRadius = config->dofBokehRadius;
	if(!(dofBokehRadius >= 0.0f)) dofBokehRadius = 4.0f;
	if(dofBokehRadius > 1e2f) dofBokehRadius = 1e2f;
	float dofMaxBlur = config->dofMaxBlur;
	if(!(dofMaxBlur >= 0.0f)) dofMaxBlur = 0.5f;
	if(dofMaxBlur > 1.0f) dofMaxBlur = 1.0f;

	if(dbglog_throttle("fx"))
		dbglog("[FX] DOF enable: focus=%.1f range=%.1f radius=%.2f maxBlur=%.2f ps=%p/%p/%p/%p",
			dofFocusDistance, dofFocusRange, dofBokehRadius,
			dofMaxBlur, s_fx.dofCoC, s_fx.dofBokeh, s_fx.dofTent, s_fx.dofCombine);

	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	// CoC prefilter: scene + depth -> half-res (rgb = scene, a = CoC).
	// BP 4-plane focal model (Burnout Paradise rwgpfxdof.cpp), mapped to
	// existing config keys (no new keys):
	//   focalNear(inner)=focusDistance-focusRange, focalFar(inner)=focusDistance+focusRange
	//   nearBlur(outer)=focalNear-rangeWidth, farBlur(outer)=focalFar+rangeWidth
	// Outer planes shape inverse slopes; inner planes drive the blend.
	RwCamera *cam = Scene.camera;
	float nearP = cam ? cam->nearPlane : 0.1f;
	float farP = cam ? cam->farPlane : 1000.0f;
	if(!(nearP > 0.0f)) nearP = 0.05f;
	if(!(farP > nearP)) farP = nearP + 1000.0f;
	const float rangeWidth = max(dofFocusRange, 0.001f);
	float focalNear = max(dofFocusDistance - dofFocusRange, nearP);
	float focalFar = max(dofFocusDistance + dofFocusRange, focalNear + 0.001f);
	float nearBlurPlane = max(focalNear - rangeWidth, nearP);
	float farBlurPlane = max(focalFar + rangeWidth, focalFar + 0.001f);
	// Project view-space plane distance to raw depth space (BP ProjectAndClampFocalPlane).
	float zProjScale = farP / max(farP - nearP, 1e-3f);
	float wProjOffset = -(nearP * zProjScale);
	auto projectFocal = [&](float p) -> float {
		float pp = max(p, nearP);
		float d = (pp * zProjScale + wProjOffset) / max(pp, 1e-3f);
		if(!(d >= 0.0f)) d = 0.0f;
		if(d > 1.0f) d = 1.0f;
		return d;
	};
	float A0 = projectFocal(nearBlurPlane);
	float A1 = projectFocal(focalNear);
	float A2 = projectFocal(focalFar);
	float A3 = projectFocal(farBlurPlane);
	// Ensure monotonic ordering in projected space (nearBlur<=focalNear<=focalFar<=farBlur).
	if(A1 < A0) A1 = A0;
	if(A2 < A1) A2 = A1;
	if(A3 < A2) A3 = A2;
	float invNearRange = (A1 - A0) > 1e-6f ? (1.0f / (A1 - A0)) : 0.0f;
	float invFarRange  = (A3 - A2) > 1e-6f ? (1.0f / (A3 - A2)) : 0.0f;
	// B.x = amount (1.0). maxBlur is applied in combine as mix cap.
	float cocP[4] = { A0, A1, A2, A3 };
	RwD3D9SetPixelShaderConstant(0, cocP, 1);
	float cocB[4] = { 1.0f, invNearRange, invFarRange, 0.0f };
	RwD3D9SetPixelShaderConstant(1, cocB, 1);
	// INTZ can be bound as the scene depth-stencil by the depth hook while
	// the CoC shader samples it as s1. Suspend the hook for the draw and
	// restore it right after (counted pair; no-op when the hook is inactive).
	DepthHook_Suspend();
	FxPassToRT(g_fxDofCoCSurf, hw, hh, s_fx.dofCoC,
		CPostEffects::pRasterFrontBuffer, NULL, g_ssaoDepthTex, false, "fx_dof_coc");
	DepthHook_Restore();

	// Bokeh gather on the half-res CoC buffer.
	float bokP[4] = { dofBokehRadius, 1.0f / max((float)hw, 1.0f), 1.0f / max((float)hh, 1.0f), 0.0f };
	RwD3D9SetPixelShaderConstant(0, bokP, 1);
	// c3 = feather - the Bokeh pass reads c3; neutral default 1.0 (the
	// shader clamps it to [0.25, 4]).
	float bokFeather[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(3, bokFeather, 1);
	FxPassToRT(g_fxDofBokehSurf, hw, hh, s_fx.dofBokeh,
		NULL, g_fxDofCoCTex, NULL, false, "fx_dof_bokeh");

	// Tent postfilter.
	float tentP[4] = { 1.0f / max((float)hw, 1.0f), 1.0f / max((float)hh, 1.0f), 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, tentP, 1);
	FxPassToRT(g_fxDofTentSurf, hw, hh, s_fx.dofTent,
		NULL, g_fxDofBokehTex, NULL, false, "fx_dof_tent");

	// Combine: full scene + tent blur + CoC -> camera raster.
	float combP[4] = { dofMaxBlur, 1.0f / max((float)w, 1.0f), 1.0f / max((float)h, 1.0f), 0.0f };
	RwD3D9SetPixelShaderConstant(0, combP, 1);
	FxFramePass(s_fx.dofCombine, g_fxDofTentTex, g_fxDofCoCTex, false, "fx_dof_combine");
}

// 3) Bloom - extract -> downsample xN -> upsample/accumulate chain -> composite.
//    bloomQuality 0-3 selects 2-6 mips (contract per the Bloom_*.hlsl headers:
//    extract c0=(threshold, softThreshold, karisOn, invSizePx); downsample
//    c0=(mipLevel, filterRadius, invSizePx, unused) with mipLevel 0 = first
//    (Karis) downsample; upsample c0=(filterRadius, invSizePx, 0, 0) drawn
//    ONE/ONE into the larger mip; composite c0=(intensity, saturation,
//    blendMode, unused) with s0 = scene, s1 = fully upsampled pyramid).
// [BloomInfo] bounded receipt + saturated-frame input clamp: both share the
// 64x64 RT0 histogram helper defined with the [WhiteFrame] probe below.

