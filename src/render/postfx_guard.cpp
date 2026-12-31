// =============================================================================
// postfx_guard.cpp - address-space pressure guard, gate table, SEH-guarded
// default-pool RT/camera helpers, CameraScope and FxAssertRTSize, split out of
// postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from FxAddrSpaceFrame/Low/SkipReceipt, FxTargetAllowed,
// guardedCreateCameraTexture, guardedCameraSwap,
// cameraScopeInit/Suspend/Bind/Begin/End and FxAssertRTSize (declared in
// postfx_internal.h); FxAddrSpace and CameraScope moved verbatim into
// postfx_internal.h.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"

// ============================================================
// Address-space pressure guard
// ============================================================
// gta_sa.exe is NOT Large Address Aware (see docs/reports/memory-budget.md):
// the process has 2 GiB of user address space and our render targets are
// ~129 MiB shipped (~166 MiB all-on), so the failure mode near the limit is
// a big allocation that cannot find a contiguous hole while plenty of
// total free bytes remain scattered - i.e. FRAGMENTATION. That is exactly
// what GetAvailableTextureMem cannot see: it is a VRAM/driver estimate,
// historically capped near 2 GiB, and says nothing about the process's
// address space. It is therefore logged here as a HINT ONLY and never
// feeds the verdict below.
//
// FxQueryAddressSpace walks the user range with VirtualQuery (bounded: at
// most FX_AS_MAX_REGIONS region steps, each advancing by RegionSize, so a
// pathological module map cannot stall the render thread) and reports the
// address space that is not free, the total free bytes and the largest
// single free block. The result is cached per render frame
// (RWSRCGLOBAL(renderFrame)) - the walk runs at most once per frame no
// matter how many RT helpers ask - and the receipt line is throttled:
//   [AddrSpace] used=%uK free=%uK largestFree=%uK texAvail=%uK
//
// Verdict (used ONLY for optional/quality targets, see the gate table at
// FxTargetIsOptional): low when largestFree < 256 MiB (fragmentation
// headroom) OR total free < 384 MiB. An unknown/failed walk is never
// "low": the guard fails OPEN so it can only ever drop optional targets.
//
// Upper bound 0x7FFF0000 is the top of user space for this non-LAA exe;
// under a 4 GB patch the extra GiB above 0x80000000 would be ignored, which
// makes the verdict more conservative, never less safe.

#define FX_AS_LOW_LARGEST_K (256u * 1024u) // 256 MiB
#define FX_AS_LOW_FREE_K    (384u * 1024u) // 384 MiB
#define FX_AS_MAX_REGIONS   8192
#define FX_AS_BASE          ((const BYTE*)0x10000)    // NT image/PEB: not allocatable
#define FX_AS_END           ((const BYTE*)0x7FFF0000) // top of user space (non-LAA)

// POD-only body: callable from functions that hold a __try scope.
static bool FxQueryAddressSpace(FxAddrSpace *out)
{
	if(!out)
		return false;
	out->usedK = out->freeK = out->largestFreeK = out->regions = 0;
	out->valid = false;
	MEMORY_BASIC_INFORMATION mbi;
	const BYTE *p = FX_AS_BASE;
	unsigned freeK = 0, largestK = 0, regions = 0;
	int steps = 0;
	while(steps++ < FX_AS_MAX_REGIONS && p < FX_AS_END){
		if(VirtualQuery(p, &mbi, sizeof(mbi)) != sizeof(mbi) || mbi.RegionSize == 0)
			break;
		if(mbi.State == MEM_FREE){
			unsigned regionK = (unsigned)(mbi.RegionSize / 1024);
			freeK += regionK;
			if(regionK > largestK)
				largestK = regionK;
			regions++;
		}
		const BYTE *next = (const BYTE*)mbi.BaseAddress + mbi.RegionSize;
		if(next <= p) // no forward progress: stop instead of spinning
			break;
		p = next;
	}
	out->freeK = freeK;
	out->largestFreeK = largestK;
	out->regions = regions;
	out->usedK = (unsigned)((FX_AS_END - FX_AS_BASE) / 1024) - freeK;
	// A partial walk (step cap / early VirtualQuery failure) under-sums free
	// bytes and could gate optional targets on wrong numbers: treat it as
	// unknown (valid=false) so the guard fails OPEN.
	out->valid = (p >= FX_AS_END) && (regions != 0);
	return out->valid;
}

static FxAddrSpace s_addrSpace;
static unsigned    s_addrSpaceFrame = 0xFFFFFFFFu;
static bool        s_addrSpaceValid = false;

// Per-frame cached view of the address space (walk at most once per frame).
// Returns NULL when the walk failed - callers must treat that as "unknown"
// and fail open (never gate on an unknown verdict).
const FxAddrSpace *FxAddrSpaceFrame(void)
{
	unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(s_addrSpaceFrame != frame){
		// New frame: walk once. A failed walk is cached too (invalid for this
		// frame) so even the failure path is bounded to one walk per frame.
		s_addrSpaceFrame = frame;
		s_addrSpaceValid = FxQueryAddressSpace(&s_addrSpace);
		if(s_addrSpaceValid && dbglog_throttle("addrspace")){
			unsigned texAvail = 0;
			if(d3d9device)
				texAvail = (unsigned)d3d9device->GetAvailableTextureMem(); // hint only
			dbglog("[AddrSpace] used=%uK free=%uK largestFree=%uK texAvail=%uK",
				s_addrSpace.usedK, s_addrSpace.freeK, s_addrSpace.largestFreeK, texAvail);
		}
	}
	return s_addrSpaceValid ? &s_addrSpace : NULL;
}

bool FxAddrSpaceLow(const FxAddrSpace *as)
{
	if(!as || !as->valid)
		return false; // unknown is never "low": fail open
	return as->largestFreeK < FX_AS_LOW_LARGEST_K || as->freeK < FX_AS_LOW_FREE_K;
}

// One receipt per tag per throttle window: names the tag and the shortfall.
void FxAddrSpaceSkipReceipt(const char *tag, const FxAddrSpace *as)
{
	if(!tag || !as)
		return;
	unsigned shortLargest = as->largestFreeK < FX_AS_LOW_LARGEST_K ?
	                        FX_AS_LOW_LARGEST_K - as->largestFreeK : 0;
	unsigned shortFree = as->freeK < FX_AS_LOW_FREE_K ?
	                     FX_AS_LOW_FREE_K - as->freeK : 0;
	if(dbglog_throttle(tag))
		dbglog("[AddrSpace] SKIP %s: largestFree=%uK (short %uK), free=%uK (short %uK) - optional target dropped",
			tag, as->largestFreeK, shortLargest, as->freeK, shortFree);
}

// ------------------------------------------------------------
// Gate table - which targets this file may drop under pressure.
//
// target (phase tag)          | optional? | threshold            | action
// ----------------------------+-----------+----------------------+----------------------------
// luma_measure/adapt_a/adapt_b| no        | -                    | always created (tonemap
//                             |           |                      |   exposure; 8x8/1x1 only)
// normal_buffer               | no        | -                    | always created (SSAO +
//                             |           |                      |   PBR screen-normal blend)
// ibl_tex                     | YES       | low VA verdict       | skip -> RenderIBL bails,
//                             |           |                      |   s3 consumers check NULL
// prev_normal                 | YES       | low VA verdict       | skip -> normal history
//                             |           |                      |   invalidated, no ghost
// pipechain_tex (A/B)         | YES       | low VA verdict       | skip -> DrawPipeChain
//                             |           |                      |   bails (reflections off)
// pipechain_classify          | YES       | low VA verdict       | skip -> pass 3 binds the
//                             |           |                      |   1x1 pack0 dummy
// dof_coc/bokeh/tent          | YES       | low VA verdict       | skip -> DOF pass off
// bloom_mip                   | YES       | low VA verdict       | skip -> bloom pass off
// vcs_radiosity (A/B)         | YES       | low VA verdict       | skip force-init -> VCS
//   (SMAATryInitRasters)      |           |                      |   trails stay off
// SMAA edge/blend/prevFrame/  | no        | -                    | always created: SMAA is the
//   scene (+ scratch Z)       |           |                      |   ONLY AA in this build, and
//                             |           |                      |   any missing raster disables
//                             |           |                      |   the whole pass
//
// Targets created OUTSIDE this file are never gated here: front buffer
// (game-owned), colour filter (game PostFX chain), depth prepass (only when
// depth features are on). No required target is ever gated.
// ------------------------------------------------------------
static bool FxTargetIsOptional(const char *tag)
{
	static const char *const kOptionalTags[] = {
		"ibl_tex",
		"prev_normal",
		"pipechain_tex",
		"pipechain_classify",
		"dof_coc",
		"dof_bokeh",
		"dof_tent",
		"bloom_mip",
	};
	if(!tag)
		return false;
	for(unsigned i = 0; i < sizeof(kOptionalTags) / sizeof(kOptionalTags[0]); i++)
		if(strcmp(tag, kOptionalTags[i]) == 0)
			return true;
	return false;
}

// true = create the target, false = skip it (optional target under pressure).
bool FxTargetAllowed(const char *tag)
{
	if(!FxTargetIsOptional(tag))
		return true; // required target: never gated
	const FxAddrSpace *as = FxAddrSpaceFrame();
	if(!FxAddrSpaceLow(as))
		return true;
	FxAddrSpaceSkipReceipt(tag, as);
	return false;
}

// ============================================================
// SEH-guarded DEFAULT-pool RT creation (0x7F9ECB class): RW 3.6's
// D3D9 driver can fault creating render-target textures while the
// device is mid-frame. POD-only bodies (C2712-safe) so callers that
// hold C++ locals can still create through them. On fault the helper
// logs the phase tag and returns NULL; callers skip their pass
// cleanly and never bind a half-created target. g_inGuardedIm2DPass
// marks the region for the VEH (it logs GUARD-FAULT and passes
// control to the local __except instead of swallowing the fault).
// ============================================================
IDirect3DTexture9 *guardedCreateRTTexture(IDirect3DDevice9 *dev, UINT w, UINT h,
                                                D3DFORMAT fmt, const char *phase)
{
	if(!dev || w < 1 || h < 1)
		return NULL;
	// Address-space guard: required targets always pass, optional ones are
	// dropped under pressure (table at FxTargetIsOptional). Fails open.
	if(!FxTargetAllowed(phase))
		return NULL;
	const char *ph = phase ? phase : "?";
	IDirect3DTexture9 *tex = NULL;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		if(FAILED(dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, fmt,
		                             D3DPOOL_DEFAULT, &tex, NULL)))
			tex = NULL;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedCreateRTTexture: FAULT phase=%s code=0x%08X %ux%u",
		       ph, GetExceptionCode(), (unsigned)w, (unsigned)h);
		tex = NULL;
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return tex;
}

RwRaster *guardedCreateCameraTexture(int w, int h, int depth, const char *phase)
{
	if(w < 1 || h < 1)
		return NULL;
	const char *ph = phase ? phase : "?";
	RwRaster *ras = NULL;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		ras = RwRasterCreate(w, h, depth, rwRASTERTYPECAMERATEXTURE);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedCreateCameraTexture: FAULT phase=%s code=0x%08X %dx%d",
		       ph, GetExceptionCode(), w, h);
		ras = NULL;
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return ras;
}

// EndUpdate(cam) -> SetRaster(new) -> BeginUpdate(cam), SEH-contained.
// On any fault or failed begin, puts the camera back on prevRas and
// re-begins so the caller never continues with a half-swapped (ended /
// dangling-raster) camera. Returns false when the swap failed.
bool guardedCameraSwap(RwCamera *cam, RwRaster *newRas, RwRaster *prevRas, const char *phase)
{
	if(!cam || !newRas)
		return false;
	const char *ph = phase ? phase : "?";
	bool ok = true;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		RwCameraEndUpdate(cam);
		RwCameraSetRaster(cam, newRas);
		if(!RwCameraBeginUpdate(cam))
			ok = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedCameraSwap: FAULT phase=%s code=0x%08X ras=%p",
		       ph, GetExceptionCode(), newRas);
		ok = false;
	}
	if(!ok && prevRas){
		__try {
			RwCameraSetRaster(cam, prevRas);
			if(!RwCameraBeginUpdate(cam)){
				dbglog("[GUARD] guardedCameraSwap: restore BeginUpdate failed phase=%s - retrying", ph);
				if(!RwCameraBeginUpdate(cam))
					dbglog("[GUARD] guardedCameraSwap: restore BeginUpdate retry FAILED phase=%s", ph);
			}
		} __except(EXCEPTION_EXECUTE_HANDLER){
			dbglog("[GUARD] guardedCameraSwap: restore FAULT phase=%s code=0x%08X",
			       ph, GetExceptionCode());
		}
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return ok;
}

// ---------------------------------------------------------------------------
// CameraScope: POD-only scope guard for camera update windows. No ctor/dtor,
// so enclosing functions that use __try stay C2712-safe.
//
//   CameraScope cs;
//   cameraScopeInit(&cs, "tag");
//   cameraScopeSuspend(&cs, Scene.camera, "tag");   // EndUpdate
//   ...work that must run while the camera is ended (e.g. scene copy)...
//   if(cameraScopeBind(&cs, tmpRaster)){            // SetRaster + checked Begin
//       ...draw into tmpRaster...
//   }
//   cameraScopeEnd(&cs);   // idempotent; restores the original raster
//
// cameraScopeBind(): SetRaster(new) -> CHECKED BeginUpdate. On failure it
// retries ONCE on the original raster and logs; a false return means the
// caller must not run draws that depend on the new raster.
// cameraScopeEnd(): SEH-contained and idempotent; leaves the camera begun on
// its original raster whenever that is possible.
// ---------------------------------------------------------------------------

void cameraScopeInit(CameraScope *s, const char *phase)
{
	s->cam = NULL;
	s->prevRas = NULL;
	s->active = false;
	s->swapped = false;
	s->phase = phase ? phase : "?";
}

void cameraScopeSuspend(CameraScope *s, RwCamera *cam, const char *phase)
{
	if(phase)
		s->phase = phase;
	s->cam = cam;
	s->prevRas = cam ? RwCameraGetRaster(cam) : NULL;
	s->active = (cam != NULL);
	s->swapped = false;
	if(!cam)
		return;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		RwCameraEndUpdate(cam);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] cameraScopeSuspend: FAULT phase=%s code=0x%08X",
		       s->phase, GetExceptionCode());
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
}

bool cameraScopeBind(CameraScope *s, RwRaster *newRas)
{
	if(!s || !s->active || !s->cam)
		return false;
	RwCamera *cam = s->cam;
	RwRaster *prev = s->prevRas;
	bool ok = true;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		if(newRas && newRas != prev){
			RwCameraSetRaster(cam, newRas);
			s->swapped = true;
		}
		if(!RwCameraBeginUpdate(cam))
			ok = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] cameraScopeBind: FAULT phase=%s code=0x%08X ras=%p",
		       s->phase, GetExceptionCode(), newRas);
		ok = false;
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	if(!ok){
		// Retry once on the original raster so we never return with the
		// camera half-swapped or stranded (ended).
		dbglog("[GUARD] cameraScopeBind: begin failed phase=%s ras=%p -> retry on %p",
		       s->phase, newRas, prev);
		LONG outerGuard2 = g_inGuardedIm2DPass;
		InterlockedIncrement(&g_guardDepth);
		g_inGuardedIm2DPass = 1;
		__try {
			if((RwCamera*)RWSRCGLOBAL(curCamera) == cam)
				RwCameraEndUpdate(cam);
			if(s->swapped)
				RwCameraSetRaster(cam, prev);
			if(!RwCameraBeginUpdate(cam))
				dbglog("[GUARD] cameraScopeBind: retry FAILED phase=%s", s->phase);
		} __except(EXCEPTION_EXECUTE_HANDLER){
			dbglog("[GUARD] cameraScopeBind: retry FAULT phase=%s code=0x%08X",
			       s->phase, GetExceptionCode());
		}
		g_inGuardedIm2DPass = outerGuard2;
		InterlockedDecrement(&g_guardDepth);
		s->swapped = false;
		s->active = false;	// caller must skip dependent draws; end() no-ops
		return false;
	}
	return true;
}

bool cameraScopeBegin(CameraScope *s, RwCamera *cam, RwRaster *newRas, const char *phase)
{
	cameraScopeSuspend(s, cam, phase);
	return cameraScopeBind(s, newRas);
}

void cameraScopeEnd(CameraScope *s)
{
	if(!s || !s->active || !s->cam)
		return;
	RwCamera *cam = s->cam;
	RwRaster *prev = s->prevRas;
	bool swapped = s->swapped;
	const char *phase = s->phase;
	s->active = false;	// idempotent even if a fault is caught below
	s->swapped = false;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		if((RwCamera*)RWSRCGLOBAL(curCamera) == cam)
			RwCameraEndUpdate(cam);
		if(swapped && prev)
			RwCameraSetRaster(cam, prev);
		if(!RwCameraBeginUpdate(cam)){
			dbglog("[GUARD] cameraScopeEnd: BeginUpdate failed phase=%s - retrying", phase);
			if(!RwCameraBeginUpdate(cam))
				dbglog("[GUARD] cameraScopeEnd: BeginUpdate retry FAILED phase=%s", phase);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] cameraScopeEnd: FAULT phase=%s code=0x%08X", phase, GetExceptionCode());
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
}

// Bind a raw surface as RT0, clear it, then restore the previous
// RT/DS/viewport. The restore runs on BOTH paths so a fault never
// leaves a half-bound render target behind.
void guardedClearRTAndRestore(IDirect3DDevice9 *dev, IDirect3DSurface9 *surf,
                                     int w, int h, D3DCOLOR color, const char *phase)
{
	if(!dev || !surf)
		return;
	const char *ph = phase ? phase : "?";
	IDirect3DSurface9 *oldRT = NULL, *oldDS = NULL;
	D3DVIEWPORT9 oldVP;
	bool haveVP = false;
	// Checked save: SetRenderTarget(0, NULL) is invalid in D3D9, so a NULL
	// oldRT can never be restored - binding `surf` would leave the scratch
	// surface permanently bound as RT0 (the live scene then renders into the
	// scratch and the scratch's cleared colour/sampler shows on screen).
	// Skip the whole clear when the current target cannot be saved (same
	// doctrine as RenderLumaPass).
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	dev->GetDepthStencilSurface(&oldDS);
	// Capture flags: on a failed read the stack slot is undefined, and
	// replaying it into SetViewport/SetRenderState would corrupt state instead
	// of restoring it.
	if(SUCCEEDED(dev->GetViewport(&oldVP)))
		haveVP = true;
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("gclear_rt_get_fail"))
			dbglog("[PostFxLife] guardedClearRT: GetRenderTarget failed hr=0x%08X phase=%s - clear skipped (no restore target)",
				(unsigned)hrGetRT, ph);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}
	// Save + disable the scissor test: Clear is clipped to the scissor rect
	// when D3DRS_SCISSORTESTENABLE is on, so a stale rect would leave part of
	// a freshly created/cleared scratch RT undefined (white/NaN). Restored
	// raw after the RT restore (no rw twin for scissor).
	DWORD oldScissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT oldScissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		// Checked bind BEFORE the clear: if SetRenderTarget fails the OLD
		// target stays bound and Clear would wipe the live scene to `color`
		// instead of the scratch surface. Skip the clear on failure (callers
		// treat the surface as dirty and rewrite it before the next read).
		HRESULT hrRT = dev->SetRenderTarget(0, surf);
		if(FAILED(hrRT)){
			if(dbglog_throttle("gclear_rt_fail"))
				dbglog("[GUARD] guardedClearRT: SetRenderTarget failed hr=0x%08X phase=%s (clear skipped)",
					(unsigned)hrRT, ph);
		}else{
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			dev->SetDepthStencilSurface(NULL);
			D3DVIEWPORT9 vp = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };
			dev->SetViewport(&vp);
			HRESULT hrClear = dev->Clear(0, NULL, D3DCLEAR_TARGET, color, 0.0f, 0);
			if(FAILED(hrClear) && dbglog_throttle("gclear_fail"))
				dbglog("[PostFxLife] guardedClearRT: Clear failed hr=0x%08X phase=%s color=0x%08X",
					(unsigned)hrClear, ph, (unsigned)color);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedClearRT: FAULT phase=%s code=0x%08X", ph, GetExceptionCode());
	}
	__try {
		// SetRenderTarget resets the viewport (and scissor rect) for the new
		// target, so restore the target FIRST and the viewport/scissor after.
		HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
		if(FAILED(hrRestore) && dbglog_throttle("gclear_restore_fail"))
			dbglog("[PostFxLife] guardedClearRT: restore SetRenderTarget failed hr=0x%08X phase=%s (scratch RT stays bound)",
				(unsigned)hrRestore, ph);
		dev->SetDepthStencilSurface(oldDS);
		if(haveScissorRect)
			dev->SetScissorRect(&oldScissorRect);
		if(haveScissorEnable)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
		if(haveVP)
			dev->SetViewport(&oldVP);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] guardedClearRT: restore FAULT phase=%s code=0x%08X", ph, GetExceptionCode());
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
}

// ============================================================
// FxAssertRTSize - throttled assert-style receipt for an RT/consumer size
// mismatch: the consumer (viewport, quad, UV constants) assumes w x h while
// the D3D9 surface says otherwise, which silently scales every UV-derived
// tap in that pass by the size ratio. One line per tag per throttle interval
// (dbglog_throttle hashes the tag string), so a per-frame mismatch can never
// flood the log. No-op when the sizes agree.
// ============================================================
void FxAssertRTSize(IDirect3DSurface9 *surf, int w, int h, const char *tag)
{
	if(!surf || w < 1 || h < 1)
		return;
	D3DSURFACE_DESC d;
	if(FAILED(surf->GetDesc(&d)))
		return;
	if((int)d.Width == w && (int)d.Height == h)
		return;
	const char *t = tag ? tag : "rt_size";
	if(dbglog_throttle(t))
		dbglog("[PostFX] RT-SIZE MISMATCH %s: surface %ux%u, consumer assumes %dx%d",
			t, (unsigned)d.Width, (unsigned)d.Height, w, h);
}
