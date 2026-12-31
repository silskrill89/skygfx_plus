// =============================================================================
// postfx_ibl.cpp - IBL buffer (quarter-res sky/cloud ambient capture), split
// out of postfx.cpp: the IBL globals, GetIBLTexture and RenderIBLBuffer.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from g_iblSurf (released by ReleaseDefaultPoolResources in postfx.cpp,
// declared in postfx_internal.h); g_iblTex was already external. GetIBLTexture
// stays file-static in this TU (only RenderIBLBuffer calls it).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"

// IBL buffer (quarter-res sky/cloud ambient)
IDirect3DTexture9 *g_iblTex = NULL;
IDirect3DSurface9 *g_iblSurf = NULL;

// DynamicSky is declared in skygfx.h (included above); no local re-declaration.

// Intended s3 sampler tuple for consuming g_iblTex (quarter-res 2D capture
// RT, single mip level). s3 is the PBR ambient/IBL source for every consumer:
// a POINT filter snaps each screen pixel to one probe texel (the hard
// block-grid cells) and WRAP folds the probe edges, while MIN/MAG alone do not
// smooth the mip pick (MIPFILTER is the member no consumer sets). The device
// is the authority: read the live tuple and write only what differs, so a
// raw sampler reset elsewhere is repaired at creation and again each capture.
// Documented intended tuple: min=LINEAR mag=LINEAR mip=LINEAR addr U/V/W=CLAMP.
static const DWORD kIblS3Filter = D3DTEXF_LINEAR;
static const DWORD kIblS3Addr   = D3DTADDRESS_CLAMP;
static void
iblAssertIntendedSampler3(IDirect3DDevice9 *dev)
{
	if(!dev)
		return;
	DWORD minF = 0, magF = 0, mipF = 0, addrU = 0, addrV = 0, addrW = 0;
	const bool got =
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MINFILTER, &minF)) &&
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MAGFILTER, &magF)) &&
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MIPFILTER, &mipF)) &&
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSU, &addrU)) &&
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSV, &addrV)) &&
		SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSW, &addrW));
	if(got && minF == kIblS3Filter && magF == kIblS3Filter && mipF == kIblS3Filter &&
	   addrU == kIblS3Addr && addrV == kIblS3Addr && addrW == kIblS3Addr)
		return;
	dev->SetSamplerState(3, D3DSAMP_MINFILTER, kIblS3Filter);
	dev->SetSamplerState(3, D3DSAMP_MAGFILTER, kIblS3Filter);
	dev->SetSamplerState(3, D3DSAMP_MIPFILTER, kIblS3Filter);
	dev->SetSamplerState(3, D3DSAMP_ADDRESSU, kIblS3Addr);
	dev->SetSamplerState(3, D3DSAMP_ADDRESSV, kIblS3Addr);
	dev->SetSamplerState(3, D3DSAMP_ADDRESSW, kIblS3Addr);
}

// =====================================================
// IBL Buffer - quarter-res sky/cloud ambient
// =====================================================
static IDirect3DTexture9 *GetIBLTexture(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return NULL;

	// Size from the trusted screen-size cache: a live Scene.camera read here
	// can hit a transient non-screen raster (measured 2048x1024 during PBR
	// geometry => this texture was allocated 512x256 instead of 480x270, see
	// GetScreenSize). Fall back to the live read only before the first
	// postfx capture of the session.
	int scrW = 0, scrH = 0;
	if(!GetScreenSize(&scrW, &scrH)){
		RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		if(!camRas) return NULL;
		scrW = camRas->width;
		scrH = camRas->height;
	}
	int w = scrW / 4;
	int h = scrH / 4;
	if(w < 16) w = 16;
	if(h < 16) h = 16;

	// Self-heal: a texture allocated inside a transient window keeps the wrong
	// aspect for the whole session, and RenderIBLBuffer derives its viewport
	// from the (now correct) screen size each frame — viewport/texture would
	// never match. Recreate instead of silently reusing the mismatched one.
	if(g_iblTex){
		D3DSURFACE_DESC desc = {};
		bool sizeOk = SUCCEEDED(g_iblTex->GetLevelDesc(0, &desc)) &&
		              (int)desc.Width == w && (int)desc.Height == h;
		if(sizeOk)
			return g_iblTex;
		dbglog("[PostFX] GetIBLTexture: mis-sized %ux%u -> %dx%d (transient camRas read at creation)",
			desc.Width, desc.Height, w, h);
		if(g_iblSurf){ g_iblSurf->Release(); g_iblSurf = NULL; }
		g_iblTex->Release();
		g_iblTex = NULL;
	}

	// Capture format. This surface holds LINEAR sky/cloud radiance written by
	// DynamicSky.hlsl with no tonemap/exposure/gamma, and it is the s3 ambient
	// source for every PBR consumer. An 8-bit target quantizes that linear
	// range hard (a dawn/dusk sky at ~0.05 linear lands near 13/255), so the
	// ambient term goes black while direct light still lights the world.
	// A16B16G16R16F keeps the full range AND the alpha channel (cloud shadow)
	// the consumers read. R16F is deliberately NOT used even when available:
	// it stores only red, dropping green/blue and alpha entirely.
	//
	// Format policy is the shared float-RT capability path (s_fxFloatRT, the
	// same flag FxCreateRT uses for DOF/bloom): probe the device once, then
	// fall back to A8R8G8B8 on any failure. Creation itself goes through the
	// SEH-guarded helper (not FxCreateRT) because this target is built
	// mid-frame from the world draw, where the RW 3.6 D3D9 driver can fault.
	//
	// LDR fallback: the capture stays LINEAR in 8 bits - no exposure/gamma
	// encode is applied - so consumers must NOT decode. (An encode would need
	// a shader change outside this lane; the float path is the preferred one
	// exactly so consumers stay unchanged.) See the s3 bind lines in
	// vehiclePipe.cpp / buildingPipe.cpp for the sample sites.
	D3DFORMAT iblFmt = D3DFMT_A8R8G8B8;
	if(s_fxFloatRT){
		IDirect3D9 *d3d = NULL;
		if(SUCCEEDED(dev->GetDirect3D(&d3d)) && d3d){
			HRESULT hrFmt = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
				D3DFMT_X8R8G8B8, D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE,
				D3DFMT_A16B16G16R16F);
			if(SUCCEEDED(hrFmt)){
				iblFmt = D3DFMT_A16B16G16R16F;
			}else{
				s_fxFloatRT = false;
				dbglog("[PostFX] GetIBLTexture: A16B16G16R16F RT unsupported (hr=0x%08X), using A8R8G8B8",
					(unsigned)hrFmt);
			}
			d3d->Release();
		}
	}

	g_iblTex = guardedCreateRTTexture(dev, w, h, iblFmt, "ibl_tex");
	if(!g_iblTex && iblFmt == D3DFMT_A16B16G16R16F){
		s_fxFloatRT = false;
		iblFmt = D3DFMT_A8R8G8B8;
		dbglog("[PostFX] GetIBLTexture: float capture create FAILED, falling back to A8R8G8B8");
		g_iblTex = guardedCreateRTTexture(dev, w, h, iblFmt, "ibl_tex");
	}
	if(!g_iblTex)
		return NULL;
	if(FAILED(g_iblTex->GetSurfaceLevel(0, &g_iblSurf)) || !g_iblSurf){
		// Half-created pair: release any surface the failed call still handed
		// back, then the texture, so the next call retries cleanly.
		if(g_iblSurf){ g_iblSurf->Release(); g_iblSurf = NULL; }
		g_iblTex->Release();
		g_iblTex = NULL;
		return NULL;
	}
	// Fresh D3DPOOL_DEFAULT RT = undefined content, and g_iblTex is a
	// persistent sample source for the PBR geometry pipes (s3 ambient). Clear
	// to black once at creation so a skipped/faulted first render samples
	// "no sky ambient" instead of driver garbage of any hue.
	guardedClearRTAndRestore(dev, g_iblSurf, w, h, 0xFF000000, "ibl_tex_clear");
	//
	// Explicit intended s3 sampler state after capture create/clear (see
	// iblAssertIntendedSampler3): binds the capture's consumption contract at
	// creation so the fresh RT is never first sampled under D3D defaults.
	iblAssertIntendedSampler3(dev);
	dbglog("GetIBLTexture: OK %dx%d fmt=%s", w, h,
		iblFmt == D3DFMT_A16B16G16R16F ? "A16B16G16R16F" : "A8R8G8B8");
	return g_iblTex;
}

void RenderIBLBuffer(void)
{
	static int iblLogged = 0;
	if(!DynamicSky){ if(!iblLogged){ dbglog("RenderIBL: DynamicSky=NULL"); iblLogged=1; } return; }

	// Defense-in-depth: skip if camera isn't ready (frame 1 before BeginUpdate).
	// RwCameraGetRaster(NULL) would crash the D3D9 driver, and Im2D dispatch
	// needs a live camera context. The call-site gate in buildingPipe.cpp
	// catches this earlier; this guard prevents crash if entry is reached anyway.
	if(!Scene.camera){
		if(!iblLogged){ dbglog("RenderIBL: Scene.camera NULL (first-frame defer)"); iblLogged=1; }
		return;
	}

	// Lane G gate: Scene.camera exists on frame 1 but the exe-side camera global
	// at 0xC9BCC0 is still NULL before the first RwCameraBeginUpdate. Existence
	// != begun. RwIm2DRenderIndexedPrimitive dereferences it → null deref fault.
	if(*(void**)0xC9BCC0 == NULL){
		if(dbglog_throttle("ibl_nobegun"))
			dbglog("RenderIBL: skip, camera not begun");
		return;
	}

	// Get screen size BEFORE switching RT so we can bail without leaking refs
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas){ if(!iblLogged){ dbglog("RenderIBL: camRas NULL"); iblLogged=1; } return; }

	IDirect3DTexture9 *tex = GetIBLTexture();
	if(!tex || !g_iblSurf){ if(!iblLogged){ dbglog("RenderIBL: no tex/surf"); iblLogged=1; } return; }
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	// Re-assert the intended s3 tuple on every capture (see
	// iblAssertIntendedSampler3): something raw-writes the sampler defaults
	// between guards, so the contract is restated here each frame.
	iblAssertIntendedSampler3(dev);
	if(!iblLogged){ dbglog("RenderIBL: OK tex=%p surf=%p", tex, g_iblSurf); iblLogged=1; }

	// PERF: whole IBL capture - RT save/bind, clear, the sky quad, the probe
	// readback and the RT/viewport restore. RAII: the early returns below
	// (RT bind failure) still close it.
	PERF_SCOPE("IBL");

	// Viewport size MUST come from the same source GetIBLTexture sized the
	// texture with (trusted screen cache, live read only as pre-capture
	// fallback) — otherwise a texture allocated inside a transient camRas
	// window is rendered into with a viewport that never matches it.
	int scrW = camRas->width, scrH = camRas->height;
	GetScreenSize(&scrW, &scrH);
	int rtW = scrW / 4;
	int rtH = scrH / 4;
	if(rtW < 16) rtW = 16;
	if(rtH < 16) rtH = 16;

	// Size-vs-use receipt: texture, viewport and quad all derive from the same
	// trusted cache, so a mismatch here means every s3 consumer magnifies a
	// wrongly-sized capture (the 512x256-in-a-480x270-slot class of bug).
	// Receipt only - no behaviour change.
	FxAssertRTSize(g_iblSurf, rtW, rtH, "ibl_capture_size");

	// Save current render target and viewport. The RT save is checked: oldRT
	// is the only value the restore below can put back, and SetRenderTarget(0,
	// NULL) is invalid in D3D9 - a failed save must skip the pass instead of
	// binding the IBL target and never being able to restore the scene RT
	// (same doctrine as RenderLumaPass).
	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	D3DVIEWPORT9 oldVP = { 0, 0, 0, 0, 0.0f, 1.0f };
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	dev->GetDepthStencilSurface(&oldDS);
	const bool vpSaved = SUCCEEDED(dev->GetViewport(&oldVP));
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("ibl_rt_get_fail"))
			dbglog("RenderIBL: GetRenderTarget failed hr=0x%08X - pass skipped", (unsigned)hrGetRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}

	// Scissor is NOT part of SaveRawGeomStates and nothing in this tree manages
	// it: a scissor rect left enabled by an earlier pass clips the full-screen
	// sky quad AND the Clear (D3D9 clips Clear to the scissor rect) while the
	// rest of the IBL target keeps the PREVIOUS frame's content - which the
	// PBR consumers then magnify (s3) into hard-edged axis-aligned blocks.
	// Capture both the enable and the rect here (SetRenderTarget resets the
	// rect) for the [GridProbe] receipt; both are disabled before the Clear
	// and restored AFTER the render target comes back.
	DWORD scissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT scissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&scissorRect)))
		haveScissorRect = true;
	if(dbglog_throttle("ibl_gridprobe")){
		D3DSURFACE_DESC texDesc = {};
		if(g_iblTex) g_iblTex->GetLevelDesc(0, &texDesc);
		// s3 sampler tuple read back from the device after the setup above.
		DWORD smpMin = 0, smpMag = 0, smpMip = 0, smpU = 0, smpV = 0, smpW = 0;
		dev->GetSamplerState(3, D3DSAMP_MINFILTER, &smpMin);
		dev->GetSamplerState(3, D3DSAMP_MAGFILTER, &smpMag);
		dev->GetSamplerState(3, D3DSAMP_MIPFILTER, &smpMip);
		dev->GetSamplerState(3, D3DSAMP_ADDRESSU, &smpU);
		dev->GetSamplerState(3, D3DSAMP_ADDRESSV, &smpV);
		dev->GetSamplerState(3, D3DSAMP_ADDRESSW, &smpW);
		dbglog("[GridProbe] ibl_capture tex=%ux%u fmt=%u viewport=%dx%d quad=%dx%d scissor(raw)=%lu camRas=%dx%d smp=min=%lu mag=%lu mip=%lu addr=%lu/%lu/%lu",
			(unsigned)texDesc.Width, (unsigned)texDesc.Height, (unsigned)texDesc.Format, rtW, rtH, rtW, rtH,
			(unsigned long)scissorEnable, camRas->width, camRas->height,
			(unsigned long)smpMin, (unsigned long)smpMag, (unsigned long)smpMip,
			(unsigned long)smpU, (unsigned long)smpV, (unsigned long)smpW);
	}

	// Set IBL buffer as render target (no depth needed).
	// Checked bind: the draw below is the full-screen DynamicSky quad. If the
	// bind failed the quad would paint the sky (a blue gradient) over whatever
	// RT is still bound - the scene camera - and then "restore" that same RT
	// unchanged, i.e. a full-screen blue wash. Skip the pass instead; the IBL
	// texture keeps its previous (or creation-cleared) content.
	HRESULT hrRT = dev->SetRenderTarget(0, g_iblSurf);
	if(FAILED(hrRT)){
		if(dbglog_throttle("ibl_rt_fail"))
			dbglog("RenderIBL: SetRenderTarget(ibl) failed hr=0x%08X - pass skipped", (unsigned)hrRT);
		if(vpSaved)
			dev->SetViewport(&oldVP);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}
	dev->SetDepthStencilSurface(NULL);
	D3DVIEWPORT9 iblVP = { 0, 0, (DWORD)rtW, (DWORD)rtH, 0.0f, 1.0f };
	dev->SetViewport(&iblVP);

	// Snapshot BEFORE any raw render-state write below: the scaled-copy and
	// sky capture both run with the pass states, and the restore must replay
	// the pre-pass values, not a post-write capture.
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);

	// No scissor, no blending for a full-target replace: the sky quad must own
	// every texel, and the capture must not accumulate over last frame's sky.
	// This MUST run before the Clear: D3D9 clips Clear to the active scissor
	// rect, so clearing while a stale scissor test is on leaves the rest of
	// the target with the previous frame's content. ALPHABLENDENABLE goes
	// through pipeDeviceStateSet (L1 rw twin + L2 driver cache + L3 device)
	// so the rw cache never stays stale while the device is off; scissor has
	// no rw twin and is restored by hand (not in that list).
	RwD3D9SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, FALSE);

	// The target is a persistent sample source shared across frames (s3): clear
	// it before every capture so nothing unwritten - a scissor-clipped region,
	// a blended partial draw, a faulted quad - can survive from the previous
	// frame as a blocky ghost. Clear() with a NULL rect wipes the whole
	// surface, independent of the viewport (but not of the scissor test, now
	// off). Clear failure is receipted and the pass still runs.
	HRESULT hrClear = dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xFF000000, 0.0f, 0);
	if(FAILED(hrClear) && dbglog_throttle("ibl_clear_fail"))
		dbglog("[PostFX] RenderIBL: Clear failed hr=0x%08X", (unsigned)hrClear);

	// PS constants c0-c9 are persistent device state shared with other passes
	// (TonemapLUT, SSAO_Temporal, sunShadow all write the same banks); snapshot
	// them before the sky uploads below and replay them after the draw so the
	// capture cannot leak its timecycle/weather block.
	float savedPSConsts[4 * 10];
	bool savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 10));

	float screenP[4] = { (float)scrW, (float)scrH, 1.0f/max((float)scrW, 1e-7f), 1.0f/max((float)scrH, 1e-7f) };
	RwD3D9SetPixelShaderConstant(0, screenP, 1);

	// Sky colors from timecycle (zenith = sky top, horizon = sky bottom)
	extern CColourSet &CTimeCycle__m_CurrentColours;
	CColourSet &tc = CTimeCycle__m_CurrentColours;
	float skyC[4] = {
		tc.skyTopR / 255.0f,
		tc.skyTopG / 255.0f,
		tc.skyTopB / 255.0f,
		tc.fogStart > 0.0f ? 1.0f : 0.0f
	};
	RwD3D9SetPixelShaderConstant(1, skyC, 1);

	// Cloud params: time, coverage from weather, cloud alpha from timecycle, unused
	extern float cloudAnimTimer;
	extern float &CWeather__CloudCoverage;
	float cloudP[4] = {
		cloudAnimTimer * 0.01f,
		CWeather__CloudCoverage,
		tc.cloudAlpha,
		0.0f
	};
	RwD3D9SetPixelShaderConstant(2, cloudP, 1);

	// Sun direction from timecycle
	float sunD[4];
	GetSunDirection(sunD[0], sunD[1], sunD[2]);
	sunD[3] = tc.spriteBrightness / 10.0f;
	RwD3D9SetPixelShaderConstant(3, sunD, 1);

	// Weather type for smog support
	// GTA SA weather types: 0=Sunny, 1=SunnyWindy, 2=Cloudy, 3=Rainy, 4=Smoggy, ...
	extern int16 &CWeather__OldWeatherType;
	extern int16 &CWeather__NewWeatherType;
	extern float &CWeather__InterpolationValue;
	float oldW = (float)CWeather__OldWeatherType;
	float newW = (float)CWeather__NewWeatherType;
	float wInterp = CWeather__InterpolationValue;
	// Calculate smog boost: 1.0 when fully smoggy, 0.0 otherwise
	float smogBoost = 0.0f;
	if(CWeather__OldWeatherType == 4) smogBoost = 1.0f - wInterp;
	if(CWeather__NewWeatherType == 4) smogBoost = wInterp;
	float weatherP[4] = { newW, oldW, wInterp, smogBoost };
	RwD3D9SetPixelShaderConstant(8, weatherP, 1);

	// Horizon colors from timecycle (c4 = skyBot)
	float horizC[4] = {
		tc.skyBotR / 255.0f,
		tc.skyBotG / 255.0f,
		tc.skyBotB / 255.0f,
		0.8f  // horizon blend factor
	};
	RwD3D9SetPixelShaderConstant(4, horizC, 1);

	// Moon data (c5) — opposite sun direction, phase from time
	float moonD[4] = { -sunD[0], -sunD[1], -sunD[2], 0.5f };
	RwD3D9SetPixelShaderConstant(5, moonD, 1);

	// Cloud clump params (c6) — reasonable defaults
	float clumpP[4] = { 3.0f, 0.6f, 1.5f, 6.0f };
	RwD3D9SetPixelShaderConstant(6, clumpP, 1);

	// Weather fog from timecycle (c7)
	// fogStart in SA: lower = denser fog. Invert to get density.
	float fogD = 0.0f;
	if(tc.fogStart > 0.0f){
		fogD = max(0.0f, min(1.0f, 1.0f / max(tc.fogStart, 1.0f)));
	}
	float fogC[4] = {
		tc.lowCloudsR / 255.0f,
		tc.lowCloudsG / 255.0f,
		tc.lowCloudsB / 255.0f,
		fogD
	};
	RwD3D9SetPixelShaderConstant(7, fogC, 1);

	// Mie sun-lobe params (c9) — R-22 DynamicSky consumer:
	//   c9 = {miePhase, lobeStrength, mieScatter, reserved}
	// c9 is persistent device state that other passes write (TonemapLUT,
	// SSAO_Temporal, sunShadow), so it MUST be uploaded explicitly here or the
	// sky lobe reads whatever ran before (that can kill the legacy sun disc).
	// Config fields are the GTA V timecycle ones (Config::sunMiePhase,
	// sunMieScatter, sunMieIntenMult — zero-init/unwired, so lobe off by
	// default). lobeStrength 0 makes the lobe a no-op in DynamicSky and keeps
	// the legacy additive glow/disc bit-identical, so when off upload all zeros.
	float mieP[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int mieLobeOn = 0;
	if(config && config->sunMieIntenMult > 0.0f){
		mieP[0] = config->sunMiePhase;
		mieP[1] = config->sunMieIntenMult;
		mieP[2] = config->sunMieScatter;
		mieP[3] = 0.0f;
		mieLobeOn = 1;
	}
	RwD3D9SetPixelShaderConstant(9, mieP, 1);
	{
		static int iblMieLogged = 0;
		if(iblMieLogged < 4){
			dbglog("[IBLMie] c9=(%.3f,%.3f,%.3f,%.3f) lobe=%d",
				mieP[0], mieP[1], mieP[2], mieP[3], mieLobeOn);
			iblMieLogged++;
		}
	}

	// Render fullscreen quad with IBL shader
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);

	// The IBL target is quarter-res (rtW x rtH), not the padded 2048² front
	// buffer the game's colorfilterVerts were built for: with those verts only
	// the top-left rtW/2048 x rtH/2048 of the sky shader's UV range was visible.
	// A target-sized white quad maps UV 0..1 across the whole IBL buffer.
	SetupFullscreenQuad((float)rtW, (float)rtH);

	// SEH-guarded choke-point: contained fault, override reset on all exits.
	// RT/viewport/state restore below runs unconditionally afterwards.
	bool iblDrawOk = guardedIm2DRender(DynamicSky, rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6, "ibl_buffer");
	if(!iblDrawOk && dbglog_throttle("ibl_draw_fault"))
		dbglog("[PostFX] RenderIBL: sky capture FAULTED - IBL left cleared to black");

	// Debug signature of the capture itself (RT0 is still the IBL target here;
	// self-gated on postfxDumpDebug): the first tag whose 8x8 luma grid jumps
	// attributes the block-grid overlay to this pass instead of guessing.
	// The probe decodes only 32-bit ARGB, so on a float IBL target it reports
	// a failed readback instead of a luma grid (debug-only; no shipping path).
	PostFX_ProbeCameraRaster("ibl_capture");

	// Replay the saved PS constant bank (c0-c9) through the rw writer so the
	// rw cached copies stay in sync with the device (same owner as the
	// uploads above).
	if(savedPSConstsValid){
		for(int i = 0; i < 10; i++)
			RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
	}

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}

	// Restore old render target FIRST (SetRenderTarget resets the viewport and
	// scissor rect for the new target), then DS, scissor rect/enable, then the
	// saved viewport. RT restore is checked (same doctrine as RenderLumaPass):
	// a silent failure would leave the quarter-res IBL target bound for the
	// rest of the world draw.
	HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
	if(FAILED(hrRestore) && dbglog_throttle("ibl_restore_fail"))
		dbglog("[PostFX] RenderIBL: restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	dev->SetDepthStencilSurface(oldDS);
	if(haveScissorRect)
		dev->SetScissorRect(&scissorRect);
	if(haveScissorEnable)
		RwD3D9SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnable);
	if(vpSaved)
		dev->SetViewport(&oldVP);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
}

