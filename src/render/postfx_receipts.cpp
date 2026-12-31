// =============================================================================
// postfx_receipts.cpp - diagnostic receipts / probes split out of postfx.cpp.
//
// Pure code move out of postfx.cpp: SEH guards, POD-only bodies, early-outs and
// throttle gates are byte-identical to the original definitions. The shared
// postfx plumbing these receipts call (RT0 readback idiom, the colour-filter
// quad, ...) still lives in postfx.cpp and is reached through
// postfx_receipts.h - no duplicated state, no second copy.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"

// ============================================================
// Debug BMP dump checkpoints (INI-gated: postfxDumpDebug=1)
// Saves key surfaces to <gameDir>\skygfx_dump_<tag>_<frame>.bmp
// on the first 5 frames to diagnose black-screen issues.
// ============================================================
int g_postfxDumpFrame = 0;   // incremented once per ColourFilter_switch
static bool g_postfxDumpLoggedVerts = false;

static void DumpRasterToBMP(const char* tag, IDirect3DSurface9* src)
{
	if(!tag) tag = "?";
	if(!config || !config->postfxDumpDebug) return;
	if(g_postfxDumpFrame >= 5) return;
	if(!src) { dbglog("[Dump] %s: src NULL", tag); return; }
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) { dbglog("[Dump] %s: no device", tag); return; }

	D3DSURFACE_DESC desc;
	if(FAILED(src->GetDesc(&desc))) { dbglog("[Dump] %s: GetDesc failed", tag); return; }
	if(desc.Width < 1 || desc.Height < 1 || desc.Width > 16384 || desc.Height > 16384){
		dbglog("[Dump] %s: bad dimensions %ux%u", tag, (unsigned)desc.Width, (unsigned)desc.Height);
		return;
	}
	// The row decoder/offscreen copy below assumes the 32-bit BGRA layout.
	if(desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8){
		dbglog("[Dump] %s: unsupported format %d", tag, (int)desc.Format);
		return;
	}

	IDirect3DSurface9 *volatile sysSurf = NULL;
	volatile HRESULT hr = E_FAIL;
	volatile bool locked = false;
	FILE *volatile f = NULL;
	__try {
		IDirect3DSurface9 *capSys = NULL;
		hr = dev->CreateOffscreenPlainSurface(desc.Width, desc.Height,
			desc.Format, D3DPOOL_SYSTEMMEM, &capSys, NULL);
		sysSurf = capSys;
		if(FAILED(hr) || !capSys){
			dbglog("[Dump] %s: CreateOffscreenPlainSurface failed hr=0x%08X", tag, (unsigned)hr);
			__leave;
		}

		hr = dev->GetRenderTargetData(src, sysSurf);
		if(FAILED(hr)){
			dbglog("[Dump] %s: GetRenderTargetData failed hr=0x%08X", tag, (unsigned)hr);
			__leave;
		}

		D3DLOCKED_RECT lr;
		hr = sysSurf->LockRect(&lr, NULL, D3DLOCK_READONLY);
		if(FAILED(hr)){
			dbglog("[Dump] %s: LockRect failed", tag);
			__leave;
		}
		locked = true;
		if(!lr.pBits){
			dbglog("[Dump] %s: LockRect pBits NULL", tag);
			__leave;
		}

		// Write 24-bit BMP (BGR, bottom-up rows)
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "skygfx_dump_%s_%d.bmp", tag, g_postfxDumpFrame);
		f = fopen(path, "wb");
		if(f){
			enum { DUMP_ROW_CHUNK = 4096 };
			int w = (int)desc.Width, h = (int)desc.Height;
			int rowSize = (w * 3 + 3) & ~3;
			int dataSize = rowSize * h;
			BITMAPFILEHEADER bfh;
			BITMAPINFOHEADER bih;
			memset(&bfh, 0, sizeof(bfh));
			memset(&bih, 0, sizeof(bih));
			bfh.bfType = 0x4D42; // 'BM'
			bfh.bfSize = sizeof(bfh) + sizeof(bih) + dataSize;
			bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
			bih.biSize = sizeof(bih);
			bih.biWidth = w;
			bih.biHeight = h; // positive = bottom-up
			bih.biPlanes = 1;
			bih.biBitCount = 24;
			bih.biSizeImage = dataSize;
			bool writeOk = (fwrite(&bfh, sizeof(bfh), 1, f) == 1) &&
				(fwrite(&bih, sizeof(bih), 1, f) == 1);
			// Write rows bottom-up (BMP origin is bottom-left). The row staging
			// buffer is fixed-size, so wide targets are converted in chunks.
			BYTE row[DUMP_ROW_CHUNK * 3];
			for(int y = h - 1; writeOk && y >= 0; y--){
				const BYTE *srcRow = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
				for(int x0 = 0; writeOk && x0 < w; x0 += DUMP_ROW_CHUNK){
					int n = w - x0;
					if(n > DUMP_ROW_CHUNK) n = DUMP_ROW_CHUNK;
					for(int i = 0; i < n; i++){
						// A8R8G8B8 → BGR
						row[i*3+0] = srcRow[(x0 + i)*4+0]; // B
						row[i*3+1] = srcRow[(x0 + i)*4+1]; // G
						row[i*3+2] = srcRow[(x0 + i)*4+2]; // R
					}
					if(fwrite(row, 1, (size_t)n * 3, f) != (size_t)n * 3)
						writeOk = false;
				}
				// pad to 4-byte boundary
				for(int p = w*3; writeOk && p < rowSize; p++) fputc(0, f);
			}
			fclose(f);
			f = NULL;
			if(writeOk)
				dbglog("[Dump] %s: wrote %dx%d BMP", tag, w, h);
			else
				dbglog("[Dump] %s: write failed for %dx%d BMP", tag, w, h);
		} else {
			dbglog("[Dump] %s: fopen failed", tag);
		}
	} __finally {
		if(f) fclose(f);
		if(sysSurf){
			if(locked) sysSurf->UnlockRect();
			sysSurf->Release();
		}
	}
}

// Dump the current bound render target (RT0)
void DumpCurrentRT(const char* tag)
{
	if(!tag) tag = "?";
	if(!config || !config->postfxDumpDebug) return;
	if(g_postfxDumpFrame >= 5) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	IDirect3DSurface9 *rt = NULL;
	HRESULT hr = dev->GetRenderTarget(0, &rt);
	if(rt){
		DumpRasterToBMP(tag, rt);
		rt->Release();
	} else {
		dbglog("[Dump] %s: no RT0 (hr=0x%08X)", tag, (unsigned)hr);
	}
}

// Called from RenderScene_after to dump the camera raster after scene render
void PostFX_DumpSceneCamera(void)
{
	if(!config || !config->postfxDumpDebug) return;
	if(g_postfxDumpFrame >= 5) return;
	DumpCurrentRT("scene_cam");
}

// ============================================================
// Debug-only raster signature probe (INI-gated: postfxDumpDebug=1)
// ============================================================
// One line per pass: reads back an 8x8 luma grid from the CURRENT RT0 and
// logs tag + min/max/mean. Used by main.cpp to attribute the block-grid
// overlay to a specific pre-world pass: each candidate pass calls this
// immediately after its body, so the first tag whose signature jumps is the
// writer. Reuses the DumpRasterToBMP/ValidateSSAOOutput GetRenderTargetData
// idiom; GetRenderTargetData is a full pipeline stall, so the per-tag
// dbglog_throttle keeps it to one readback per tag per throttle window.
// SEH-guarded (POD locals only, C2712-safe), no behaviour change when off.
void PostFX_ProbeCameraRaster(const char *tag)
{
	if(!config || !config->postfxDumpDebug) return;
	if(!tag) tag = "?";
	if(!dbglog_throttle(tag)) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	IDirect3DSurface9 *volatile rt = NULL;
	IDirect3DSurface9 *volatile sys = NULL;
	volatile HRESULT hr = E_FAIL;
	volatile bool locked = false;
	DWORD w = 0, h = 0;
	float lmin = -1.0f, lmax = -1.0f, lmean = -1.0f;

	__try {
		IDirect3DSurface9 *capRT = NULL;
		hr = dev->GetRenderTarget(0, &capRT);
		rt = capRT;
		if(FAILED(hr) || !capRT)
			__leave;
		D3DSURFACE_DESC desc;
		hr = rt->GetDesc(&desc);
		if(FAILED(hr) || desc.Width < 1 || desc.Height < 1)
			__leave;
		if(desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8){
			hr = D3DERR_INVALIDCALL;	// only the 32-bit ARGB layout below is decoded
			__leave;
		}
		w = desc.Width; h = desc.Height;
		IDirect3DSurface9 *capSys = NULL;
		hr = dev->CreateOffscreenPlainSurface(w, h, desc.Format,
			D3DPOOL_SYSTEMMEM, &capSys, NULL);
		sys = capSys;
		if(FAILED(hr) || !capSys)
			__leave;
		hr = dev->GetRenderTargetData(rt, sys);
		if(FAILED(hr))
			__leave;
		D3DLOCKED_RECT lr;
		hr = sys->LockRect(&lr, NULL, D3DLOCK_READONLY);
		if(FAILED(hr))
			__leave;
		locked = true;
		if(!lr.pBits){
			hr = E_FAIL;
			__leave;
		}
		float mn = 1.0f, mx = 0.0f, sum = 0.0f;
		for(int gy = 0; gy < 8; gy++){
			int y = (int)((size_t)gy * (h - 1) / 7);
			const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
			for(int gx = 0; gx < 8; gx++){
				int x = (int)((size_t)gx * (w - 1) / 7);
				float b = row[x * 4 + 0] / 255.0f;
				float g = row[x * 4 + 1] / 255.0f;
				float r = row[x * 4 + 2] / 255.0f;
				float l = 0.299f * r + 0.587f * g + 0.114f * b;
				if(l < mn) mn = l;
				if(l > mx) mx = l;
				sum += l;
			}
		}
		sys->UnlockRect();
		locked = false;
		lmin = mn; lmax = mx; lmean = sum / 64.0f;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		hr = E_FAIL;
	}
	if(sys){
		if(locked) sys->UnlockRect();
		sys->Release();
	}
	if(rt) rt->Release();
	if(lmin >= 0.0f)
		dbglog("[Probe] %s: rt=%ux%u luma min=%.3f max=%.3f mean=%.3f",
			tag, (unsigned)w, (unsigned)h, lmin, lmax, lmean);
	else
		dbglog("[Probe] %s: readback failed hr=0x%08X", tag, (unsigned)hr);
}

// Shadow-region luma receipt: throttled, postfxDumpDebug-gated readback of the
// CURRENT RT0 sampled on a 64x64 grid, reported as dark-end percentiles
// (p1 = darkest 1% of samples) plus the fraction at/near black. Purpose: turn
// the "too dark" report into numbers instead of a screenshot impression. The
// tonemap path is bracketed by a pre/post pair around the draw ("tonemap_pre"
// / "tonemap_post" in ColourFilter_Modern). Both receipts read the same RT0,
// and TonemapPass's sRGB encode is monotonically LIFTING for every input in
// (0,1) (s*(1.063-0.063*s) >= s at s = sqrt(c) in [0,1]), so a post p1 BELOW
// the pre p1 is a real net darkening of the shadows, not gamma. Equal or
// higher post p1 means the tonemap is not crushing.
// Reuses the PostFX_ProbeCameraRaster GetRenderTargetData idiom (a full
// pipeline stall), so the same debug gate + per-tag throttle apply and the
// shipping path pays nothing. SEH-guarded (POD locals only, C2712-safe).
void PostFX_ShadowLumaReceipt(const char *tag)
{
	if(!config || !config->postfxDumpDebug) return;
	if(!tag) tag = "?";
	if(!dbglog_throttle(tag)) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	// 64x64 samples -> p1 is the 41st-darkest sample; 64 bins = 1/64 luma steps.
	enum { RECEIPT_GRID = 64, RECEIPT_BINS = 64 };
	DWORD hist[RECEIPT_BINS];
	for(int i = 0; i < RECEIPT_BINS; i++)
		hist[i] = 0;
	DWORD nearBlack = 0;	// samples with luma < 0.02 (shadow crushed to black)
	IDirect3DSurface9 *volatile rt = NULL;
	IDirect3DSurface9 *volatile sys = NULL;
	volatile HRESULT hr = E_FAIL;
	volatile bool locked = false;
	DWORD w = 0, h = 0;
	volatile bool sampled = false;

	__try {
		IDirect3DSurface9 *capRT = NULL;
		hr = dev->GetRenderTarget(0, &capRT);
		rt = capRT;
		if(FAILED(hr) || !capRT)
			__leave;
		D3DSURFACE_DESC desc;
		hr = rt->GetDesc(&desc);
		if(FAILED(hr) || desc.Width < 1 || desc.Height < 1)
			__leave;
		if(desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8){
			hr = D3DERR_INVALIDCALL;	// only the 32-bit ARGB layout below is decoded
			__leave;
		}
		w = desc.Width; h = desc.Height;
		IDirect3DSurface9 *capSys = NULL;
		hr = dev->CreateOffscreenPlainSurface(w, h, desc.Format,
			D3DPOOL_SYSTEMMEM, &capSys, NULL);
		sys = capSys;
		if(FAILED(hr) || !capSys)
			__leave;
		hr = dev->GetRenderTargetData(rt, sys);
		if(FAILED(hr))
			__leave;
		D3DLOCKED_RECT lr;
		hr = sys->LockRect(&lr, NULL, D3DLOCK_READONLY);
		if(FAILED(hr))
			__leave;
		locked = true;
		if(!lr.pBits){
			hr = E_FAIL;
			__leave;
		}
		for(int gy = 0; gy < RECEIPT_GRID; gy++){
			int y = (int)((size_t)gy * (h - 1) / (RECEIPT_GRID - 1));
			const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
			for(int gx = 0; gx < RECEIPT_GRID; gx++){
				int x = (int)((size_t)gx * (w - 1) / (RECEIPT_GRID - 1));
				float b = row[x * 4 + 0] / 255.0f;
				float g = row[x * 4 + 1] / 255.0f;
				float r = row[x * 4 + 2] / 255.0f;
				float l = 0.299f * r + 0.587f * g + 0.114f * b;
				if(l < 0.02f) nearBlack++;
				int bin = (int)(l * (RECEIPT_BINS - 1) + 0.5f);
				if(bin < 0) bin = 0;
				if(bin >= RECEIPT_BINS) bin = RECEIPT_BINS - 1;
				hist[bin]++;
			}
		}
		sys->UnlockRect();
		locked = false;
		sampled = true;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		hr = E_FAIL;
	}
	if(sys){
		if(locked) sys->UnlockRect();
		sys->Release();
	}
	if(rt) rt->Release();

	if(!sampled){
		dbglog("[Receipt] %s: shadow-luma readback failed hr=0x%08X", tag, (unsigned)hr);
		return;
	}
	// Dark-end percentiles: walk the histogram from black until the cumulative
	// count covers the requested share of all samples; report the bin centre.
	// p1/p5/p50 start at 1.0 as "not reached" sentinels (max bin centre < 1.0).
	const DWORD total = RECEIPT_GRID * RECEIPT_GRID;
	DWORD cum = 0;
	float p1 = 1.0f, p5 = 1.0f, p50 = 1.0f;
	for(int i = 0; i < RECEIPT_BINS; i++){
		cum += hist[i];
		float binCentre = ((float)i + 0.5f) / (float)RECEIPT_BINS;
		if(p1 >= 1.0f && cum >= total / 100) p1 = binCentre;
		if(p5 >= 1.0f && cum >= total * 5 / 100) p5 = binCentre;
		if(p50 >= 1.0f && cum >= total / 2) p50 = binCentre;
	}
	dbglog("[Receipt] %s: shadow luma p1=%.3f p5=%.3f p50=%.3f nearBlack=%.1f%% rt=%ux%u",
		tag, p1, p5, p50, 100.0f * (float)nearBlack / (float)total,
		(unsigned)w, (unsigned)h);
}

// Log colorfilterVerts raw values once
void LogColorfilterVerts(void)
{
	if(g_postfxDumpLoggedVerts) return;
	g_postfxDumpLoggedVerts = true;
	if(!colorfilterVerts) return;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	RwRaster *fb = CPostEffects::pRasterFrontBuffer;
	dbglog("[Dump] colorfilterVerts: camRas=%p(%dx%d) pRasFB=%p(%dx%d)",
		camRas, camRas ? camRas->width : 0, camRas ? camRas->height : 0,
		fb, fb ? fb->width : 0, fb ? fb->height : 0);
	for(int i = 0; i < 4; i++){
		dbglog("[Dump]   vert[%d]: x=%.3f y=%.3f z=%.3f rhw=%.6f u=%.6f v=%.6f color=0x%08X",
			i, colorfilterVerts[i].x, colorfilterVerts[i].y, colorfilterVerts[i].z,
			colorfilterVerts[i].rhw, colorfilterVerts[i].u, colorfilterVerts[i].v,
			colorfilterVerts[i].emissiveColor);
	}
}
// Per-frame summary report: logs all critical state at most once per second
unsigned int postfxReportFrame = 0;
void postfxReportSummary()
{
	static unsigned int lastFrame = 0;
	static double lastReportMs = 0.0;
	if(!config) return;
	if(postfxReportFrame == lastFrame) return;
	lastFrame = postfxReportFrame;
	// Frame-based dedupe above is not enough on a fast frame rate: throttle
	// the line itself to one per second (perfNow() is milliseconds).
	double nowMs = perfNow();
	if(lastReportMs != 0.0 && nowMs - lastReportMs < 1000.0) return;
	lastReportMs = nowMs;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : 0;
	int pfbW = CPostEffects::pRasterFrontBuffer ? RwRasterGetWidth(CPostEffects::pRasterFrontBuffer) : 0;
	int pfbH = CPostEffects::pRasterFrontBuffer ? RwRasterGetHeight(CPostEffects::pRasterFrontBuffer) : 0;
	int camW = camRas ? RwRasterGetWidth(camRas) : 0;
	int camH = camRas ? RwRasterGetHeight(camRas) : 0;
	dbglog("[PostFX-REPORT] frame=%u filter=%d pipeline=%d pRasFB=%p(%dx%d) camRas=%p(%dx%d) gradingPS=%p overridePS=%p SSAO=%d smaa=%d normalBuf=%d pipeChain=%d bPBRVS=%p bPBRPS=%p vPBRVS=%p vPBRMod=%p",
		postfxReportFrame, config->colorFilter, config->pipeline,
		CPostEffects::pRasterFrontBuffer, pfbW, pfbH,
		camRas, camW, camH,
		gradingPS, overrideIm2dPixelShader,
		config->ssaoEnable, config->smaaEnable, config->normalBufferEnable, config->pipeChainEnable,
		buildingPBRVS, buildingPBRPS, vehiclePBRVS, VehiclePBR_Modern);
}
FxWhiteFrameState s_wfState;
// ============================================================
// [WhiteFrame] bounded receipt
// ============================================================
// Full-white output detector for the "pitch white right before a cutscene"
// report. The [Tonemap] receipts cannot answer it: they print CPU-side
// parameters (exposure, timecycle sceneLuma), and in a cutscene the timecycle
// is zeroed, so a genuinely white frame logs sceneLuma=0 exp~1.5 - exactly
// like a normal dark cutscene. This probe measures the ACTUAL RT0 pixels on a
// 64x64 grid (histogram, same GetRenderTargetData idiom as
// PostFX_ShadowLumaReceipt) at TWO PostFX boundaries - entry (the game's
// frame) and exit (our final output) - and reports p99 (brightest 1% end),
// mean and the share of samples in the top bin (luma >= 0.984).
//
// Bounded by construction:
//   * cadence: one sampled frame every 8 frames in a cutscene, every 30
//     frames otherwise (2 RT0 readbacks on a sampled frame, 0 otherwise);
//   * logging: one [WhiteFrame] line per dbglog_throttle window (2 s);
//   * only RT0 is read, and only a 64x64 grid is decoded from it.
// src= attributes the white: pre = the game's frame was already white at
// entry (fade / authored white), mod = the chain made it white, both = white
// in and white out (the mod at least did not remove it).
// ============================================================
static unsigned s_wfNextFrame = 0;
static unsigned s_wfCallFrame = 0;

// Sticky cutscene gate (defined in postfx_state.cpp, declared in
// postfx_internal.h - this TU does not include that seam header; local
// prototype keeps one definition). INTRO-FIX: the cadence term below must
// follow the sticky latch, not the raw flag that flickers at subscene
// boundaries.
bool PostFxCutsceneActive(void);

// Cadence gate: the readback is a full pipeline stall, so this is the cost
// bound. FxWhiteFrameDue is called once per ColourFilter_switch invocation, so
// s_wfCallFrame is the one id that is stable from the PostFX-entry sample
// through the bloom clamp and the exit sample. RWSRCGLOBAL(renderFrame) is NOT
// that id: it is a 16-bit counter that advances on every RwCameraBeginUpdate,
// and the chain calls UpdateFrontBuffer (EndUpdate/BeginUpdate) in between -
// keying on it made the entry sample look stale (in p99=-1) on every white
// frame and wrapped the `< next` cadence permanently at 65536.
//
// INTRO-FIX (docs/reports/intro-flash-exec-postfx.md): the old cutscene
// consumer of s_pfWfEntry (the "cutscene clip trim" in
// postfx_colourfilter_modern.cpp) is REMOVED - it was dead by construction
// (this gate required !IsGameInMenuOrPaused, which included the cutscene, so
// s_pfWfEntry was never valid there) and a per-shot histogram trim is
// antithetical to the pinned cutscene exposure policy. What remains is the
// live pair: the [WhiteFrame] debug receipt (postfxDumpDebug) and DrawBloom's
// input clamp (gameplay only). needClamp rides on IsGameInMenuOrPaused, which
// now uses the sticky cutscene latch, so the clamp cannot open on boundary
// gap frames either.
bool FxWhiteFrameDue(void)
{
	s_wfCallFrame++;
	if(!config)
		return false;
	// Sample only when a consumer will read it: the [WhiteFrame] receipt when
	// debug is on, or DrawBloom's input clamp (which is skipped in menus /
	// cutscenes). Shipping path with no debug and no bloom pays nothing.
	bool needReceipt = config->postfxDumpDebug != 0;
	bool needClamp = config->bloomEnable != 0 && !IsGameInMenuOrPaused();
	if(!needReceipt && !needClamp)
		return false;
	// Signed distance is wrap-safe for the 32-bit call counter.
	if((int)(s_wfCallFrame - s_wfNextFrame) < 0)
		return false;
	s_wfNextFrame = s_wfCallFrame + (PostFxCutsceneActive() ? 8u : 30u);
	return true;
}

