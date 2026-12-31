// pipeline_ibl.cpp - the once-per-frame IBL buffer gate shared by every
// pipe that binds g_iblTex. RenderIBLBuffer() itself lives in postfx_ibl.cpp.
// Split from pipelinecommon.cpp (pure move).
#include "pipeline_ibl.h"
#include "diagnostics.h"
#include "postfx.h"	// GetScreenSize — same trusted screen-size source as GetIBLTexture/RenderIBLBuffer

// The IBL capture texture (defined in postfx_ibl.cpp, released by
// ReleaseDefaultPoolResources). Declared once here instead of per receipt.
extern IDirect3DTexture9 *g_iblTex;

// Bounded probe cadence for the two anomaly receipts below: each receipt is
// a per-2s diagnostic (its log line is already dbglog_throttle-gated), so
// running its read-only device queries every frame was pure per-frame
// churn (GetTexture AddRef/Release + GetSamplerState/GetLevelDesc loops).
// Sampling at the same 2 s window keeps the log contract (at most one line
// per tag per 2 s) and bounds the extra query cost to once per window.
static bool
pipeIblProbeDue(double *lastMs)
{
	double now = perfNow();
	if(*lastMs != 0.0 && (now - *lastMs) < (double)DBGLOG_THROTTLE_MS)
		return false;
	*lastMs = now;
	return true;
}

// ============================================================
// [PipeIbl] receipts — bounded anomaly probes at the shared gate
// (default path unchanged: both only log, one line per 2 s per tag).
//
// This TU owns the once-per-frame gate only, so the state it can observe is
// what RenderIBLBuffer() left behind:
//   capture  g_iblTex is a quarter-res 2D RT (A16B16G16R16F preferred,
//            A8R8G8B8 fallback, one mip level), bound raw on s3 by the PBR
//            building cb and the vehicle Env cb. A missing texture, a
//            foreign format, a size that disagrees with the trusted screen
//            source (the magnified-probe / block-grid class), extra mip
//            levels, or DynamicSky==NULL (capture skipped -> the creation-
//            cleared black target is what s3 samples: black-IBL class).
//   stage 3  every s3 consumer forces CLAMP + LINEAR on min/mag/mip through
//            bldSamplerForceLinear / vehForceEnvSampler and hands the entry
//            tuple back at cb exit, and each cb unbinds s3 on exit — so a
//            texture still bound on s3 at the gate is a leftover bind, and
//            a non-CLAMP/LINEAR tuple on it is the sampler-leak class
//            (POINT snaps the ~quarter-res probe into blocks, WRAP folds
//            the probe edges). Dormant sampler state on an unbound s3 is
//            ignored (cleanup parks it at WRAP/LINEAR by design).
// ============================================================
static void
pipeIblCaptureReceipt(RwUInt32 curFrame, RwRaster *camRas)
{
	static double s_lastCaptureProbeMs = 0.0;
	if(!pipeIblProbeDue(&s_lastCaptureProbeMs))
		return;
	IDirect3DTexture9 *tex = g_iblTex;
	D3DSURFACE_DESC desc = {};
	const bool descOk = tex != NULL && SUCCEEDED(tex->GetLevelDesc(0, &desc));
	const UINT levels = tex ? tex->GetLevelCount() : 0;

	// Expected size uses the same source GetIBLTexture sized the target with
	// (trusted cache; live camera raster only before the first capture).
	int scrW = 0, scrH = 0;
	if(!GetScreenSize(&scrW, &scrH)){
		scrW = camRas->width;
		scrH = camRas->height;
	}
	int wantW = scrW / 4;
	int wantH = scrH / 4;
	if(wantW < 16) wantW = 16;
	if(wantH < 16) wantH = 16;

	const bool fmtOk = descOk && (desc.Format == D3DFMT_A16B16G16R16F ||
	                              desc.Format == D3DFMT_A8R8G8B8);
	const bool sizeOk = descOk && (int)desc.Width == wantW && (int)desc.Height == wantH;
	const bool levelsOk = tex != NULL && levels == 1;
	if(tex == NULL || !descOk || !fmtOk || !sizeOk || !levelsOk || DynamicSky == NULL){
		if(dbglog_throttle("PipeIblCap")){
			dbglog("[PipeIbl] capture anomaly frame=%u tex=%p sky=%p descOk=%d fmt=%u "
			       "size=%ux%u want=%dx%d levels=%u",
			       curFrame, tex, DynamicSky, descOk ? 1 : 0, (unsigned)desc.Format,
			       (unsigned)desc.Width, (unsigned)desc.Height, wantW, wantH, levels);
		}
	}
}

static void
pipeIblS3Receipt(RwUInt32 curFrame)
{
	static double s_lastS3ProbeMs = 0.0;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!pipeIblProbeDue(&s_lastS3ProbeMs))
		return;
	IDirect3DBaseTexture9 *s3 = NULL;
	DWORD minF = D3DTEXF_POINT, magF = D3DTEXF_POINT, mipF = D3DTEXF_POINT;
	DWORD addrU = D3DTADDRESS_WRAP, addrV = D3DTADDRESS_WRAP;
	int isIbl = 0;
	bool gotOk = false;
	bool sampOk = false;
	// Acquisition + queries are fenced and the AddRef'd s3 is released below
	// on EVERY path: a driver fault in GetTexture/GetSamplerState cannot leak
	// the s3 surface reference. POD-only locals (C2712-safe).
	__try {
		if(SUCCEEDED(dev->GetTexture(3, &s3)) && s3 != NULL){
			gotOk = true;
			sampOk =
				SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MINFILTER, &minF)) &&
				SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MAGFILTER, &magF)) &&
				SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MIPFILTER, &mipF)) &&
				SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSU, &addrU)) &&
				SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSV, &addrV));
			isIbl = (s3 == (IDirect3DBaseTexture9*)g_iblTex) ? 1 : 0;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		sampOk = false;
		if(dbglog_throttle("PipeIblS3Fault"))
			dbglog("[PipeIbl] s3 receipt FAULT code=0x%08X", GetExceptionCode());
	}
	if(gotOk && s3){
		const bool sampBad = !sampOk || minF != D3DTEXF_LINEAR || magF != D3DTEXF_LINEAR ||
		                     mipF != D3DTEXF_LINEAR || addrU != D3DTADDRESS_CLAMP ||
		                     addrV != D3DTADDRESS_CLAMP;
		if(dbglog_throttle("PipeIblS3")){
			dbglog("[PipeIbl] s3 leftover bind frame=%u tex=%p isIbl=%d sampBad=%d "
			       "min=%u mag=%u mip=%u addr=%u/%u",
			       curFrame, (void*)s3, isIbl, sampBad ? 1 : 0,
			       (unsigned)minF, (unsigned)magF, (unsigned)mipF,
			       (unsigned)addrU, (unsigned)addrV);
		}
	}
	if(s3)
		s3->Release();
}

// ============================================================
// ============================================================
// RenderIBLBuffer — once-per-frame gate shared by every pipe that
// consumes g_iblTex (dynamic-sky capture, bound raw on s3 by the
// vehicle Env cb's opaque :2099 and rubber :1876 paths, and by the
// PBR building cb).
//
// This used to live as a function-local stamp inside the PBR building
// callback ONLY, so any combo with buildingPipe != PBR (e.g.
// BUILDING_GTAIV buildings + CAR_MODERN vehicles) never rendered the
// IBL target: g_iblTex stayed undefined, the vehicle cb skipped its
// s3 bind, and vehicle IBL reflections went black. The Env cb calls
// this too now; the shared stamp guarantees at most ONE render per
// frame regardless of which pipe wins the race (buildings normally
// render before vehicles, so the building call usually wins — same
// timing as before; when no PBR building draws this frame, the
// vehicle side fills the gap instead).
//
// The stamp advances even when the camera gate fails (defer; do not
// retry within the frame) — same contract the building cb had.
// ============================================================
void
pipeEnsureIBLBuffer(void)
{
	static RwUInt32 lastIBLFrame = 0;
	RwUInt32 curFrame = RWSRCGLOBAL(renderFrame);
	if(curFrame == lastIBLFrame)
		return;
	lastIBLFrame = curFrame;

	// Gate on valid camera state: on frame 1 the game renders building
	// atomics before any RwCameraBeginUpdate has run, so the exe-side
	// Im2D dispatch reads a NULL camera global and faults (crash
	// 0x7FBD4A). Defer to a later frame; the previous/stale IBL stays
	// in use until then.
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(camRas){
		RenderIBLBuffer();
		// [PipeIbl] anomaly receipts (log-only, throttled; no state writes).
		pipeIblCaptureReceipt(curFrame, camRas);
		pipeIblS3Receipt(curFrame);
	}else if(dbglog_throttle("ibl_nocam")){
		dbglog("RenderIBL: skip, camera not ready (frame %u)", curFrame);
	}
}
