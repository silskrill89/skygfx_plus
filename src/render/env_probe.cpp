// env_probe.cpp - capture luma probe, SkyRT probe and three-layer fog helpers.
// Split from envmap.cpp (pure move); role contract in env_shared.h.
#include "env_shared.h"

void
EnvFogSave(EnvFogState *f)
{
	if(!f) return;
	// Pre-seed: a failed Get leaves the out-param untouched, so garbage can
	// never reach a later restore. TRUE is the game default.
	f->rw = TRUE; f->drv = TRUE; f->dev = TRUE;
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &f->rw);
	RwD3D9GetRenderState(D3DRS_FOGENABLE, &f->drv);
	if(d3d9device)
		d3d9device->GetRenderState(D3DRS_FOGENABLE, &f->dev);
}

void
EnvFogSet(bool on)
{
	// Deterministic entry on ALL layers: a plain RwRenderStateSet no-ops when
	// the cache already holds the wanted value and can never repair a
	// device-side drift.
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)(on ? TRUE : FALSE));
	RwD3D9SetRenderState(D3DRS_FOGENABLE, on ? TRUE : FALSE);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_FOGENABLE, on ? TRUE : FALSE);
}

void
EnvFogRestore(const EnvFogState *f)
{
	if(!f) return;
	// rw first (so nested Gets see the restore), then driver pending, then the
	// raw device - the raw write closes the gap when a layer already held the
	// saved value and the rw set no-ops.
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)f->rw);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, f->drv ? TRUE : FALSE);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_FOGENABLE, f->dev ? TRUE : FALSE);
}

// ---- Capture content probe ----
// Verifies envFB actually holds something after a capture instead of trusting
// that the (SEH-fenced) sky + scene draws above wrote pixels. GetRenderTargetData
// requires a FULL-SIZE system-memory copy of the bound RT, so this is gated to
// one probe per ENV_PROBE_INTERVAL_MS (dbglog_throttle's tag window is shared
// with the log line) and only runs while the capture target is still bound.
// A small 8x8 grid is locked and reduced to luma; the log carries avg/max and
// the surface dims/format. Any HRESULT failure logs the bound RT instead of
// faulting - the fallback the lane allows when a readback is not cheap/possible.
// POD acquisition/readback body. The bound RT is AddRef'd and released
// by the wrapper; the SYSTEMMEM surface is CACHED (one per width/height/
// format) and released only by EnvProbeReleaseCachedSys (device reset /
// shutdown). A fault anywhere in the driver calls (GetDesc/
// CreateOffscreenPlainSurface/GetRenderTargetData/LockRect) must still
// leave no locked cached surface held (the body unlocks via
// *pLocked) and no AddRef'd RT stranded.
static IDirect3DSurface9 *g_envProbeSys = NULL;
static int g_envProbeSysW = 0, g_envProbeSysH = 0;
static D3DFORMAT g_envProbeSysFmt = (D3DFORMAT)0;

void
EnvProbeReleaseCachedSys(void)
{
	if(g_envProbeSys){
		g_envProbeSys->Release();
		g_envProbeSys = NULL;
	}
	g_envProbeSysW = 0;
	g_envProbeSysH = 0;
	g_envProbeSysFmt = (D3DFORMAT)0;
}

static void
EnvProbeCaptureLumaBody(const char *site, IDirect3DSurface9 **pRt,
	IDirect3DSurface9 **pSys, bool *pLocked)
{
	IDirect3DSurface9 *rt = NULL;
	if(FAILED(d3d9device->GetRenderTarget(0, &rt)) || !rt){
		*pRt = rt;
		dbglog("[EnvMap] %s luma probe: RT0 unavailable", site);
		return;
	}
	*pRt = rt;
	D3DSURFACE_DESC rd;
	if(FAILED(rt->GetDesc(&rd))){
		dbglog("[EnvMap] %s luma probe: RT0 GetDesc failed", site);
		return;
	}
	if(envFB && ((int)rd.Width != envFB->width || (int)rd.Height != envFB->height)){
		dbglog("[EnvMap] %s luma probe: RT0 %ux%u fmt=%u is not envFB %dx%d - skipped",
			site, rd.Width, rd.Height, (unsigned)rd.Format,
			envFB->width, envFB->height);
		return;
	}
	if(rd.Format != D3DFMT_X8R8G8B8 && rd.Format != D3DFMT_A8R8G8B8){
		dbglog("[EnvMap] %s luma probe: RT0 %ux%u fmt=%u unsupported - skipped",
			site, rd.Width, rd.Height, (unsigned)rd.Format);
		return;
	}
	IDirect3DSurface9 *sys = g_envProbeSys;
	if(!sys || (int)rd.Width != g_envProbeSysW || (int)rd.Height != g_envProbeSysH
		|| rd.Format != g_envProbeSysFmt){
		// Invalidate the cache BEFORE releasing: otherwise a create failure
		// below returns with g_envProbeSys dangling at the released object
		// (UAF in GetRenderTargetData + double-Release via
		// EnvProbeReleaseCachedSys). Exactly one Release per cached surface.
		if(sys){
			g_envProbeSys = NULL;
			g_envProbeSysW = 0;
			g_envProbeSysH = 0;
			g_envProbeSysFmt = (D3DFORMAT)0;
			sys->Release();
		}
		sys = NULL;
		HRESULT hr = d3d9device->CreateOffscreenPlainSurface(rd.Width, rd.Height,
			rd.Format, D3DPOOL_SYSTEMMEM, &sys, NULL);
		if(FAILED(hr) || !sys){
			dbglog("[EnvMap] %s luma probe: sysmem surface failed hr=0x%08X", site, hr);
			return;
		}
		g_envProbeSys = sys;
		g_envProbeSysW = rd.Width;
		g_envProbeSysH = rd.Height;
		g_envProbeSysFmt = rd.Format;
	}
	// Publish to the SEH wrapper so its `if(locked && sys) UnlockRect()`
	// can actually fire if a fault lands between LockRect and UnlockRect
	// (previously *pSys was never assigned, so a fault left the cached
	// surface locked for the rest of the process).
	*pSys = sys;
	HRESULT hrRT = d3d9device->GetRenderTargetData(rt, sys);
	if(FAILED(hrRT)){
		dbglog("[EnvMap] %s luma probe: GetRenderTargetData hr=0x%08X", site, hrRT);
		return;
	}
	D3DLOCKED_RECT lr;
	if(FAILED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY))){
		dbglog("[EnvMap] %s luma probe: LockRect failed", site);
		return;
	}
	*pLocked = true;
	if(!lr.pBits){
		dbglog("[EnvMap] %s luma probe: LockRect returned NULL bits", site);
		return;
	}
	unsigned sum = 0, maxL = 0, n = 0;
	for(int y = 0; y < 8; y++){
		for(int x = 0; x < 8; x++){
			unsigned px = (unsigned)x * rd.Width / 8 + rd.Width / 16;
			unsigned py = (unsigned)y * rd.Height / 8 + rd.Height / 16;
			DWORD v = *(DWORD*)((BYTE*)lr.pBits + py * lr.Pitch + px * 4);
			unsigned r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
			unsigned l = (77*r + 150*g + 29*b) >> 8;
			sum += l;
			if(l > maxL) maxL = l;
			n++;
		}
	}
	sys->UnlockRect();
	*pLocked = false;
	*pSys = NULL;	// unlocked normally: nothing for the wrapper to undo
	dbglog("[EnvMap] %s capture luma avg=%u max=%u (%u samples of %ux%u fmt=%u)",
		site, n ? sum / n : 0, maxL, n, rd.Width, rd.Height, (unsigned)rd.Format);
}

// SEH-fenced wrapper: a fault in the probe must never abort the capture that
// already completed, and must never strand an AddRef'd RT/sysmem surface or
// a locked system surface (POD-only frame, C2712-safe).
void
EnvProbeCaptureLuma(const char *site)
{
	if(!site || !d3d9device) return;
	// Debug/diag only, or >=10s cadence. Avoids 256^2 GetRenderTargetData
	// readback on the hot path in normal gameplay.
	bool debugOn = config && (config->postfxDumpDebug != 0 || config->diagLevel <= 0);
	if(debugOn){
		if(!dbglog_throttle(site)) return;
	}else{
		static DWORD s_lastEnvProbeMs = 0;
		DWORD now = GetTickCount();
		if(s_lastEnvProbeMs != 0 && (DWORD)(now - s_lastEnvProbeMs) < 10000)
			return;
		s_lastEnvProbeMs = now;
	}
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *sys = NULL;
	bool locked = false;
	__try {
		EnvProbeCaptureLumaBody(site, &rt, &sys, &locked);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envprobe_fault"))
			dbglog("[EnvMap] luma probe FAULT code=0x%08X site=%s", GetExceptionCode(), site ? site : "?");
	}
	if(locked && sys)
		sys->UnlockRect();
	if(rt) rt->Release();
	// The sysmem surface is cached (g_envProbeSys); it is released only
	// by EnvProbeReleaseCachedSys (device reset / shutdown).
}

// ============================================================
// Lane G2 (player-following plane / occluder hunt) helpers.
// ============================================================

// SkyRTProbe: throttled (2 s, the project dbglog_throttle interval)
// snapshot of the raster ACTUALLY bound at a sky/env draw site. Reads the
// LIVE device RT0 (not the camera field) so a leaked reflection target is
// provable from the log, plus the camera raster, viewport and the Z/fog
// block on all three layers (rw cache / rw driver / raw device).
// NOTE on the log labels: "ZT/ZW/FOG ... dev=N" are the RAW DEVICE render-
// state VALUES (IDirect3DDevice9::GetRenderState), NOT the device pointer.
// dev=0 on one state while the other dev values are non-zero (e.g. ZW/FOG
// dev=1) means that one state drifted on the device, not a NULL d3d9device.
// Read-only: no state is written.
void SkyRTProbe(const char *site)
{
	if(!site) return;
	// Debug/diag only, or >=10s cadence. Avoids per-frame COM state queries
	// on hot paths in normal gameplay.
	bool debugOn = config && (config->postfxDumpDebug != 0 || config->diagLevel <= 0);
	if(debugOn){
		if(!dbglog_throttle(site)) return;
	}else{
		static DWORD s_lastSkyRTProbeMs = 0;
		DWORD now = GetTickCount();
		if(s_lastSkyRTProbeMs != 0 && (DWORD)(now - s_lastSkyRTProbeMs) < 10000)
			return;
		s_lastSkyRTProbeMs = now;
	}

	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	RwCamera *curCam = (RwCamera*)RWSRCGLOBAL(curCamera);
	RwRaster *curRas = curCam ? RwCameraGetRaster(curCam) : NULL;

	IDirect3DSurface9 *rt0 = NULL;
	int rtW = 0, rtH = 0;
	unsigned rtFmt = 0;
	if(d3d9device && SUCCEEDED(d3d9device->GetRenderTarget(0, &rt0)) && rt0){
		D3DSURFACE_DESC desc;
		if(SUCCEEDED(rt0->GetDesc(&desc))){
			rtW = (int)desc.Width; rtH = (int)desc.Height; rtFmt = (unsigned)desc.Format;
		}
		rt0->Release();
	}else if(rt0){
		rt0->Release();
		rt0 = NULL;
	}
	D3DVIEWPORT9 vp;
	vp.X = vp.Y = vp.Width = vp.Height = 0; vp.MinZ = 0.0f; vp.MaxZ = 1.0f;
	if(d3d9device) d3d9device->GetViewport(&vp);

	RwUInt32 rwZt = 0, rwZw = 0, rwFog = 0;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZt);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZw);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &rwFog);
	DWORD drvZt = 0, drvZw = 0, drvFog = 0;
	RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZt);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZw);
	RwD3D9GetRenderState(D3DRS_FOGENABLE, &drvFog);
	DWORD devZt = 0, devZw = 0, devFog = 0;
	DWORD drvZf = 0, devZf = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZENABLE, &devZt);
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZw);
		d3d9device->GetRenderState(D3DRS_FOGENABLE, &devFog);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &devZf);
	}
	RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZf);
	dbglog("[SkyRT] %s: cam=%p camRas=%p %dx%d curCam=%p curRas=%dx%d RT0=%dx%d fmt=%u vp=%ux%u@%u,%u ZT rw=%u drv=%u dev=%u ZW rw=%u drv=%u dev=%u FOG rw=%u drv=%u dev=%u ZF drv=%u dev=%u",
		site, (void*)Scene.camera, (void*)camRas, camRas ? camRas->width : 0, camRas ? camRas->height : 0,
		(void*)curCam, curRas ? curRas->width : 0, curRas ? curRas->height : 0,
		rtW, rtH, rtFmt, vp.Width, vp.Height, vp.X, vp.Y,
		(unsigned)rwZt, (unsigned)drvZt, (unsigned)devZt,
		(unsigned)rwZw, (unsigned)drvZw, (unsigned)devZw,
		(unsigned)rwFog, (unsigned)drvFog, (unsigned)devFog,
		(unsigned)drvZf, (unsigned)devZf);
}

