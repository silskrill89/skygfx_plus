// ============================================================
// mirror_gate.cpp - mirror-buffer validity / pre-pass / content gate.
//
// Split out of mirrorPass.cpp (whole functions moved verbatim; the only
// edits are linkage-only: the cross-TU entries lost their `static`).
// Owns the skip-reason vocabulary, the raster->D3D9 texture helper, the
// bounded 8x8 luma probe and MirrorBufferGate.
// Shared surface: mirror_internal.h.
// ============================================================

#include "skygfx.h"
#include "mirror_internal.h"

// ============================================================
// BB12: mirror-buffer validity + pre-pass/content gate.
//
// DEFECT: the composite overdraw is an opaque fullscreen quad. When
// CMirrors::pBuffer holds no rendered image the overdraw paints a black
// rectangle over the scene ("big black blotches"). Three ways that happens:
//   - TypeOfMirror == MIRROR_TYPE_NONE: no mirror is active and the
//     pre-pass never rendered (the hook's gate chain covers this one),
//   - a skipped render: CMirrors::BeforeMainRender (0x727140) clears
//     pBuffer to opaque black (IMAGE|Z) and then renders into it, but its
//     raster hand-back sits INSIDE `if (RsCameraBeginUpdate(...))`
//     (gta-reversed Mirrors.cpp). A failed begin leaves the MAIN camera
//     bound to pBuffer/pZBuffer and the buffer black,
//   - a failed RT bind / depth target: pBuffer exists but pZBuffer is NULL
//     (CreateBuffer can fail the Z raster), or the device was restored and
//     the D3DPOOL_DEFAULT surfaces are stale until CMirrors re-creates them.
//
// TRACKING THE PRE-PASS: SA keeps no persistent "mirror rendered" flag -
// bRenderingReflection (0xC7C728) is true only DURING the reflected render
// and is cleared afterwards. What a COMPLETED pre-pass leaves behind at
// this point in the frame is exactly the hand-back: the main camera is no
// longer pointed at the mirror rasters and no reflection render is in
// progress. That state is tracked here per invocation; a failed hand-back
// is the "skipped render" signature above. (MirrorPass_Composite re-checks
// it because it is exported and a direct caller bypasses the hook gates.)
//
// CONTENT CHECK: the state checks cannot see a pre-pass that completed but
// produced an (almost) all-black image - the clear colour is opaque black,
// so a failed world render leaves exactly that. A sparse 8x8 luma probe of
// pBuffer's surface (GetRenderTargetData; same readback idiom as
// postfx.cpp ValidateSSAOOutput and envmap.cpp EnvProbeCaptureLuma) gives
// the positive check. GetRenderTargetData is a full pipeline stall, so it
// is BOUNDED exactly like the SSAO gate: the first kMirrorProbeBudget
// composites of each buffer generation, plus every frame under
// postfxDumpDebug. A black verdict latches for that generation (leaving the
// mirror zone destroys pBuffer - CMirrors::ShutDown/CreateBuffer - which
// re-arms the probe); a healthy buffer is trusted afterwards. Any readback
// failure fails OPEN (the composite proceeds): the gate must never turn a
// working mirror off on a probe glitch.
// ============================================================

const char *
MirrorSkipReasonName(MirrorSkipReason r)
{
	switch(r){
	case MIRROR_SKIP_NO_PBUFFER:	return "pBuffer NULL";
	case MIRROR_SKIP_NO_PZBUFFER:	return "pZBuffer NULL (mirror RT incomplete)";
	case MIRROR_SKIP_BAD_RASTER:	return "pBuffer is not a camera-texture RT";
	case MIRROR_SKIP_DEVICE_RESTORED:	return "device restored, mirror surfaces stale";
	case MIRROR_SKIP_PREPASS_RUNNING:	return "mirror pre-pass still in progress";
	case MIRROR_SKIP_CAMERA_SWAPPED:	return "pre-pass left the camera bound to the mirror rasters";
	case MIRROR_SKIP_UNRENDERED:	return "pBuffer content is black (unrendered)";
	default:			return "none";
	}
}

// Raster -> its D3D9 texture. Same extension-offset idiom as
// buildingPipe.cpp:2111 (bldRasterToD3DTex) and chars.cpp:1141
// (chars_rasterToD3DTex): the RW D3D9 driver keeps the native texture in a
// raster extension at a runtime offset (global 0xB4E9E0), validated before
// the cast - a wrong/absent extension yields NULL, never a wild pointer.
static IDirect3DTexture9 *
MirrorRasterToD3DTex(RwRaster *ras)
{
	if(!ras)
		return NULL;
	DWORD extOff = *(DWORD*)0xB4E9E0;
	if(extOff == 0 || extOff >= 0x100000)
		return NULL;
	IDirect3DTexture9 *cand = *(IDirect3DTexture9**)((uint8*)ras + extOff);
	if(!cand || (uintptr_t)cand < 0x10000u || ((uintptr_t)cand & 3u))
		return NULL;
	return cand;
}

enum MirrorProbeResult {
	MIRROR_PROBE_UNKNOWN = 0,
	MIRROR_PROBE_CONTENT,
	MIRROR_PROBE_BLACK
};

static const int kMirrorProbeBudget = 3;		// composites probed per buffer generation
static const unsigned kMirrorBlackLumaMax = 2;	// 8-bit luma; the clear colour is 0

// Fault-safe COM release for the probe's temporary surfaces. Release is a
// device/driver call; a fault inside an SEH handler must not terminate the
// process, so it runs in its own guarded frame and always clears the slot
// first (no double-release, no retry on a poisoned pointer).
static void
MirrorProbeReleaseGuarded(IDirect3DSurface9 **slot)
{
	if(!slot || !*slot)
		return;
	IDirect3DSurface9 *s = *slot;
	*slot = NULL;
	__try {
		s->Release();
	} __except(EXCEPTION_EXECUTE_HANDLER){
		// A surface whose Release faults is leaked rather than re-released.
	}
}

// Sparse 8x8 luma probe of the mirror surface. Returns the max luma of the
// grid: the pre-pass clear is pure black, so any real render (even a dark
// night scene) leaves non-zero samples, while an unrendered buffer is 0.
// UNKNOWN on any unsupported/failed step - the caller fails open.
//
// The two temporary COM surfaces are published through rtIO/sysIO so the SEH
// wrapper above can release them if anything faults mid-probe (the ext-offset
// read and the locked-rect walk are the driver-owned steps). Cleared to NULL
// as soon as they are released on the normal path so the wrapper never
// double-releases.
static MirrorProbeResult
MirrorProbeBufferContentCore(RwRaster *mirrorRas, unsigned *maxLuma,
                             IDirect3DSurface9 **rtIO, IDirect3DSurface9 **sysIO)
{
	if(!maxLuma || !rtIO || !sysIO)
		return MIRROR_PROBE_UNKNOWN;
	*maxLuma = 0;
	if(!mirrorRas || !d3d9device)
		return MIRROR_PROBE_UNKNOWN;
	IDirect3DTexture9 *tex = MirrorRasterToD3DTex(mirrorRas);
	if(!tex)
		return MIRROR_PROBE_UNKNOWN;

	D3DSURFACE_DESC desc;
	if(FAILED(tex->GetLevelDesc(0, &desc)) || desc.Width < 1 || desc.Height < 1)
		return MIRROR_PROBE_UNKNOWN;
	// Only plain 32-bit colour targets can be probed; anything else fails
	// open (the composite proceeds - the validity checks still ran).
	if(desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8)
		return MIRROR_PROBE_UNKNOWN;
	// The extension texture must describe THIS raster (defends against a
	// stale offset pointing at an unrelated texture).
	if((int)desc.Width != mirrorRas->width || (int)desc.Height != mirrorRas->height)
		return MIRROR_PROBE_UNKNOWN;

	IDirect3DSurface9 *rt = NULL;
	if(FAILED(tex->GetSurfaceLevel(0, &rt)) || !rt)
		return MIRROR_PROBE_UNKNOWN;
	*rtIO = rt;
	IDirect3DSurface9 *sys = NULL;
	HRESULT hr = d3d9device->CreateOffscreenPlainSurface(desc.Width, desc.Height,
		desc.Format, D3DPOOL_SYSTEMMEM, &sys, NULL);
	if(FAILED(hr) || !sys){
		MirrorProbeReleaseGuarded(rtIO);
		return MIRROR_PROBE_UNKNOWN;
	}
	*sysIO = sys;
	hr = d3d9device->GetRenderTargetData(rt, sys);
	MirrorProbeReleaseGuarded(rtIO);
	if(FAILED(hr)){
		MirrorProbeReleaseGuarded(sysIO);
		return MIRROR_PROBE_UNKNOWN;
	}
	D3DLOCKED_RECT lr;
	if(FAILED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY))){
		MirrorProbeReleaseGuarded(sysIO);
		return MIRROR_PROBE_UNKNOWN;
	}
	unsigned maxL = 0;
	for(int gy = 0; gy < 8; gy++){
		const unsigned y = (unsigned)gy * (desc.Height - 1) / 7;
		const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
		for(int gx = 0; gx < 8; gx++){
			const unsigned x = (unsigned)gx * (desc.Width - 1) / 7;
			const DWORD v = *(const DWORD*)(row + (size_t)x * 4);
			const unsigned r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
			const unsigned l = (77 * r + 150 * g + 29 * b) >> 8;
			if(l > maxL) maxL = l;
		}
	}
	sys->UnlockRect();
	MirrorProbeReleaseGuarded(sysIO);
	*maxLuma = maxL;
	return (maxL <= kMirrorBlackLumaMax) ? MIRROR_PROBE_BLACK : MIRROR_PROBE_CONTENT;
}

// SEH fence (envmap EnvProbeCaptureLuma idiom): the extension-offset read is
// the one step whose pointer provenance is driver-internal, so a fault in the
// probe must degrade to UNKNOWN (fail open), never abort the frame.
// The two temporary surfaces are owned here so the __except path releases
// them (previously a fault after GetSurfaceLevel/CreateOffscreenPlainSurface
// leaked both COM references for the rest of the process).
static MirrorProbeResult
MirrorProbeBufferContent(RwRaster *mirrorRas, unsigned *maxLuma)
{
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *sys = NULL;
	if(maxLuma)
		*maxLuma = 0;
	__try {
		return MirrorProbeBufferContentCore(mirrorRas, maxLuma, &rt, &sys);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		MirrorProbeReleaseGuarded(&rt);
		MirrorProbeReleaseGuarded(&sys);
		if(maxLuma)
			*maxLuma = 0;
		return MIRROR_PROBE_UNKNOWN;
	}
}

// Bounded-probe generation state. Keyed on the buffer identity (raster +
// its D3D9 texture + dims): a zone change destroys/recreates pBuffer, which
// resets the window and any latched black verdict.
static RwRaster *s_mirrorProbeRas = NULL;
static IDirect3DTexture9 *s_mirrorProbeTex = NULL;
static int s_mirrorProbeW = 0;
static int s_mirrorProbeH = 0;
static int s_mirrorProbeCount = 0;
static bool s_mirrorProbeBlack = false;

// Full gate: cheap validity + pre-pass tracking every invocation, bounded
// content probe as described above. Returns MIRROR_SKIP_NONE when the
// composite may run. Never writes device state.
MirrorSkipReason
MirrorBufferGate(RwRaster *mirrorRas, RwCamera *cam, unsigned *maxLuma, bool *probed)
{
	// Null-output guard: the exported gate used to deref both out-params
	// unconditionally. Valid callers are unaffected (their outputs are still
	// written through the same pointers).
	unsigned dummyLuma = 0;
	bool dummyProbed = false;
	if(!maxLuma) maxLuma = &dummyLuma;
	if(!probed) probed = &dummyProbed;
	*maxLuma = 0;
	*probed = false;

	// ---- validity (cheap reads, every invocation) ----
	if(!mirrorRas)
		return MIRROR_SKIP_NO_PBUFFER;
	if(!CMirrors__pZBuffer)
		return MIRROR_SKIP_NO_PZBUFFER;
	if(RwRasterGetType(mirrorRas) != rwRASTERTYPECAMERATEXTURE ||
	   mirrorRas->width <= 0 || mirrorRas->height <= 0)
		return MIRROR_SKIP_BAD_RASTER;
	if(CMirrors__d3dRestored)
		return MIRROR_SKIP_DEVICE_RESTORED;

	// ---- pre-pass tracking (per invocation, see the block header) ----
	if(CMirrors__bRenderingReflection)
		return MIRROR_SKIP_PREPASS_RUNNING;
	if(cam && (RwCameraGetRaster(cam) == mirrorRas ||
		   RwCameraGetZRaster(cam) == CMirrors__pZBuffer))
		return MIRROR_SKIP_CAMERA_SWAPPED;

	// ---- content check (bounded readback) ----
	IDirect3DTexture9 *tex = MirrorRasterToD3DTex(mirrorRas);
	if(s_mirrorProbeRas != mirrorRas || s_mirrorProbeTex != tex ||
	   s_mirrorProbeW != mirrorRas->width || s_mirrorProbeH != mirrorRas->height){
		s_mirrorProbeRas = mirrorRas;
		s_mirrorProbeTex = tex;
		s_mirrorProbeW = mirrorRas->width;
		s_mirrorProbeH = mirrorRas->height;
		s_mirrorProbeCount = 0;
		s_mirrorProbeBlack = false;
	}
	if(s_mirrorProbeBlack)
		return MIRROR_SKIP_UNRENDERED;
	const bool wantProbe = s_mirrorProbeCount < kMirrorProbeBudget ||
			       (config && config->postfxDumpDebug);
	if(wantProbe){
		s_mirrorProbeCount++;
		const MirrorProbeResult pr = MirrorProbeBufferContent(mirrorRas, maxLuma);
		*probed = (pr != MIRROR_PROBE_UNKNOWN);
		if(pr == MIRROR_PROBE_BLACK){
			s_mirrorProbeBlack = true;
			return MIRROR_SKIP_UNRENDERED;
		}
	}
	return MIRROR_SKIP_NONE;
}
