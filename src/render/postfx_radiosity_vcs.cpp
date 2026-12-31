// =============================================================================
// postfx_radiosity_vcs.cpp - VCS radiosity/blur trails split out of postfx.cpp:
// ReleaseVCSRadiosityResources, makequad, CPostEffects::Radiosity_VCS_init,
// CPostEffects::Radiosity_VCS, CPostEffects::Blur_VCS and their VCS vertex/raster
// state.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original. Linkage edits in this step: `static`
// stripped from s_vcsRadPendingInit, s_blurVCS_lastWidth, s_blurVCS_lastHeight
// and s_blurVCS_justInitialized (declared in postfx_internal.h); the already
// external vcs_radiosity_target1/2, lastFrameBuffer and vcsblurrgb are declared
// in postfx_internal.h for the residue/reset code.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"


RwRaster *vcs_radiosity_target1, *vcs_radiosity_target2;
static int s_vcsRadLastWidth = 0, s_vcsRadLastHeight = 0, s_vcsRadLastConfigRes = 0;
bool s_vcsRadPendingInit = false;

void ReleaseVCSRadiosityResources(void)
{
	if(vcs_radiosity_target1){ UntrackRaster(vcs_radiosity_target1); RwRasterDestroy(vcs_radiosity_target1); vcs_radiosity_target1 = nil; }
	if(vcs_radiosity_target2){ UntrackRaster(vcs_radiosity_target2); RwRasterDestroy(vcs_radiosity_target2); vcs_radiosity_target2 = nil; }
	s_vcsRadLastWidth = 0;
	s_vcsRadLastHeight = 0;
	s_vcsRadLastConfigRes = -1; // force recreate next Radiosity_VCS call
	s_vcsRadPendingInit = false;
}
static RwIm2DVertex vcsVertices[24];
RwRect vcsRect;
RwImVertexIndex vcsIndices1[] = {
	0, 1, 2, 1, 2, 3,
		4, 5, 2, 5, 2, 3,
	4, 5, 6, 5, 6, 7,
		8, 9, 6, 9, 6, 7,
	8, 9, 10, 9, 10, 11,
		12, 13, 10, 13, 10, 11,
	12, 13, 14, 13, 14, 15,
};

RwImVertexIndex radiosityIndices[] = {
	0, 1, 2, 1, 2, 3
};

RwD3D9Vertex radiosity_vcs_vertices[44];

//#define LIMIT (config->trailsLimit)
//#define INTENSITY (config->trailsIntensity)

void
makequad(RwD3D9Vertex *v, int width, int height, int texwidth = 0, int texheight = 0)
{
	float w, h, tw, th;
	w = width;
	h = height;
	tw = texwidth > 0 ? texwidth : w;
	th = texheight > 0 ? texheight : h;
	v[0].x = 0;
	v[0].y = 0;
	v[0].z = 0.0f;
	v[0].rhw = 1.0f;
	v[0].u = 0.5f / tw;
	v[0].v = 0.5f / th;
	v[0].emissiveColor = 0xFFFFFFFF;
	v[1].x = 0;
	v[1].y = h;
	v[1].z = 0.0f;
	v[1].rhw = 1.0f;
	v[1].u = 0.5f / tw;
	v[1].v = (h + 0.5f) / th;
	v[1].emissiveColor = 0xFFFFFFFF;
	v[2].x = w;
	v[2].y = 0;
	v[2].z = 0.0f;
	v[2].rhw = 1.0f;
	v[2].u = (w + 0.5f) / tw;
	v[2].v = 0.5f / th;
	v[2].emissiveColor = 0xFFFFFFFF;
	v[3].x = w;
	v[3].y = h;
	v[3].z = 0.0f;
	v[3].rhw = 1.0f;
	v[3].u = (w + 0.5f) / tw;
	v[3].v = (h + 0.5f) / th;
	v[3].emissiveColor = 0xFFFFFFFF;
}

void
CPostEffects::Radiosity_VCS_init(void)
{
	dbglog("Radiosity_VCS_init: start");
	static float uOffsets[] = { -1.0f, 1.0f, 0.0f, 0.0f,   -1.0f, 1.0f, -1.0f, 1.0f };
	static float vOffsets[] = { 0.0f, 0.0f, -1.0f, 1.0f,   -1.0f, -1.0f, 1.0f, 1.0f };
	int i;
	int resMult = config->trailsResolution;
	RwUInt32 c;
	float w, h;

	if(resMult < 1)
		resMult = 1;
	if(resMult > 8)
		resMult = 8; // matches the clamp in Radiosity_VCS
	RwRaster *camRasForDepth = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRasForDepth){
		dbglog("Radiosity_VCS_init: no camera raster for depth, skipping");
		return;
	}
	int rtDepth = camRasForDepth->depth;
	// Create first, swap after: a fault/failure never destroys the working
	// pair up front. On failure both targets are dropped (never a half pair
	// at a stale size) and the pending-init skip keeps the pass off.
	RwRaster *newT1 = guardedCreateCameraTexture(256 * resMult, 128 * resMult, rtDepth, "vcs_rad_target1");
	RwRaster *newT2 = newT1 ? guardedCreateCameraTexture(256 * resMult, 128 * resMult, rtDepth, "vcs_rad_target2") : NULL;
	if(!newT1 || !newT2){
		if(newT1) RwRasterDestroy(newT1);
		if(newT2) RwRasterDestroy(newT2);
		if(vcs_radiosity_target1)
			{ UntrackRaster(vcs_radiosity_target1); RwRasterDestroy(vcs_radiosity_target1); vcs_radiosity_target1 = nil; }
		if(vcs_radiosity_target2)
			{ UntrackRaster(vcs_radiosity_target2); RwRasterDestroy(vcs_radiosity_target2); vcs_radiosity_target2 = nil; }
		if(dbglog_throttle("vcs_rad_init_fail"))
			dbglog("Radiosity_VCS_init: target create failed %dx%d - VCS trails skipped",
				256 * resMult, 128 * resMult);
		return;
	}
	if(vcs_radiosity_target1)
		{ UntrackRaster(vcs_radiosity_target1); RwRasterDestroy(vcs_radiosity_target1); }
	vcs_radiosity_target1 = newT1;
	if(vcs_radiosity_target2)
		{ UntrackRaster(vcs_radiosity_target2); RwRasterDestroy(vcs_radiosity_target2); }
	vcs_radiosity_target2 = newT2;

	// NOTE: D3D9 surface for CAMERATEXTURE rasters is NOT created here.
	// It is created lazily by SMAATryInitRasters() (called from
	// RenderScene_before, outside the main camera's BeginUpdate).
	// Using RwD3D9SetRenderTarget on a fresh CAMERATEXTURE raster
	// mid-frame would crash (NULL nativeData). Radiosity_VCS will
	// skip the first frame after init to let the deferred init run.
	// This replaces the old inline force-init via Scene.camera which
	// crashed RW 3.6's D3D9 driver mid-frame (same bug as SMAA force-init).
//	RwD3D9CreateVertexBuffer(stride, size, &vbuf, &offset);

	w = 256 * resMult;
	h = 128 * resMult;

	// Full-screen quad maps UV 0..1 across the SCREEN. Derive its extents
	// from the trusted screen-size cache (live camRas only as the pre-capture
	// fallback): a transient camRas read here left the quad sized to a
	// non-screen raster, compositing the VCS trails at the wrong scale.
	int screenW = 256 * resMult, screenH = 128 * resMult;
	if(!GetScreenSize(&screenW, &screenH)){
		RwRaster *camRasLive = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		if(camRasLive){
			screenW = camRasLive->width;
			screenH = camRasLive->height;
		}
	}

	// TODO: tex coords correct?
	makequad(radiosity_vcs_vertices, 256 * resMult, 128 * resMult);
	makequad(radiosity_vcs_vertices+4, screenW, screenH);

	// One-shot size receipt: the blur chain and the composite quad are built
	// from different size sources (target vs screen), so a mismatch between the
	// two is the first thing to check when the VCS layer composites at the
	// wrong scale. Re-logged only when init runs again (res change).
	if(dbglog_throttle("vcs_rad_size"))
		dbglog("[Radiosity_VCS] targets %dx%d, composite screen %dx%d",
			256 * resMult, 128 * resMult, screenW, screenH);

	// black vertices; at 8
	for(i = 0; i < 4; i++){
		radiosity_vcs_vertices[i+8] = radiosity_vcs_vertices[i];
		radiosity_vcs_vertices[i+8].emissiveColor = 0;
	}

	// two sets blur vertices; at 12
	c = D3DCOLOR_ARGB(0xFF, 36, 36, 36);
	for(i = 0; i < 2*4*4; i++){
		radiosity_vcs_vertices[i+12] = radiosity_vcs_vertices[i%4];
		radiosity_vcs_vertices[i+12].emissiveColor = c;
		switch(i%4){
		case 0:
			radiosity_vcs_vertices[i+12].u = (uOffsets[i/4] + 0.5f) / w;
			radiosity_vcs_vertices[i+12].v = (vOffsets[i/4] + 0.5f) / h;
			break;
		case 1:
			radiosity_vcs_vertices[i+12].u = (uOffsets[i/4] + 0.5f) / w;
			radiosity_vcs_vertices[i+12].v = (h + vOffsets[i/4] + 0.5f) / h;
			break;
		case 2:
			radiosity_vcs_vertices[i+12].u = (w + uOffsets[i/4] + 0.5f) / w;
			radiosity_vcs_vertices[i+12].v = (vOffsets[i/4] + 0.5f) / h;
			break;
		case 3:
			radiosity_vcs_vertices[i+12].u = (w + uOffsets[i/4] + 0.5f) / w;
			radiosity_vcs_vertices[i+12].v = (h + vOffsets[i/4] + 0.5f) / h;
			break;
		}
	}
}

void
CPostEffects::Radiosity_VCS(int limit, int intensity)
{
	if(postfx_lf())
		return;
	int i;
	int resMult = config->trailsResolution;
	RwRaster *fb;
	RwRaster *fb1, *fb2, *tmp;

	if(resMult < 1)
		resMult = 1; // 0/negative would make every target create a 0x0 failure
	if(resMult > 8)
		resMult = 8; // 256*8 x 128*8 = 2048x1024; unbounded INI would exhaust VRAM
	// INI trailsLimit/trailsIntensity are read unclamped in main_config. The
	// 8-bit blend factors below are D3DCOLOR_ARGB values: values past 255
	// wrap in the macro (e.g. intensity=64 -> *4 = 256 -> 0, and 63 -> 252)
	// so an out-of-range value silently flips the composite between absent
	// and near-2x additive. Clamp to the menu-equivalent 0..255 range.
	bool clamped = false;
	if(limit < 0){ limit = 0; clamped = true; }
	if(limit > 255){ limit = 255; clamped = true; }
	if(intensity < 0){ intensity = 0; clamped = true; }
	if(intensity > 255){ intensity = 255; clamped = true; }
	fb = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!fb){
		if(dbglog_throttle("vcs_rad_nocam"))
			dbglog("[Radiosity_VCS] SKIP: camera raster NULL");
		return;
	}
	// The composite below draws into the CAMERA raster with a quad sized from
	// the captured screen size. If the camera is transiently pointed at a
	// non-screen raster (pipeline swap / reflection), that quad would sample
	// the low-res VCS target at the wrong scale - skip this frame (same
	// trusted-size doctrine as DrawIVGrade and SMAA).
	{
		int trustedW = 0, trustedH = 0;
		if(GetScreenSize(&trustedW, &trustedH) &&
		   (fb->width != trustedW || fb->height != trustedH)){
			if(dbglog_throttle("vcs_rad_transient"))
				dbglog("[Radiosity_VCS] SKIP: camera raster %dx%d != screen %dx%d (transient)",
					fb->width, fb->height, trustedW, trustedH);
			return;
		}
	}
	if(s_vcsRadLastWidth != fb->width || s_vcsRadLastHeight != fb->height || s_vcsRadLastConfigRes != resMult){
		Radiosity_VCS_init();
		// Only latch the size trackers / pending flag when init actually
		// produced the pair: a failed create previously latched here with
		// NULL targets, so the pass never retried and later bound NULL.
		if(!vcs_radiosity_target1 || !vcs_radiosity_target2){
			s_vcsRadLastWidth = 0;
			s_vcsRadLastHeight = 0;
			s_vcsRadLastConfigRes = -1;
			if(dbglog_throttle("vcs_rad_init_retry"))
				dbglog("[Radiosity_VCS] SKIP: target create failed, retry next frame");
			return;
		}
		s_vcsRadLastWidth = fb->width;
		s_vcsRadLastHeight = fb->height;
		s_vcsRadLastConfigRes = resMult;
		// Defer to next frame: RADIOSITY_VCS rasters are CAMERATEXTURE and
		// need their D3D9 surfaces created by SMAATryInitRasters() (called
		// from RenderScene_before, outside the main camera's BeginUpdate).
		// Bail now; SMAATryInitRasters will init them, then next frame runs.
		s_vcsRadPendingInit = true;
		if(dbglog_throttle("vcs_rad_pending"))
			dbglog("[Radiosity_VCS] SKIP: rasters recreated, pending init, will run next frame");
		return;
	}

	// If rasters were newly created and pending init, skip this frame too
	// (guard against the edge case where the flag wasn't consumed yet)
	if(s_vcsRadPendingInit){
		if(dbglog_throttle("vcs_rad_pending2"))
			dbglog("[Radiosity_VCS] SKIP: rasters still pending init");
		return;
	}
	// Defensive: targets released/NULL without the trackers being reset
	// (Reset releases both) - reschedule init instead of binding NULL.
	if(!vcs_radiosity_target1 || !vcs_radiosity_target2){
		s_vcsRadLastWidth = 0;
		s_vcsRadLastHeight = 0;
		s_vcsRadLastConfigRes = -1;
		if(dbglog_throttle("vcs_rad_notarget"))
			dbglog("[Radiosity_VCS] SKIP: rasters NULL, reinit scheduled");
		return;
	}

	RwRect r;
	r.x = 0;
	r.y = 0;
	r.w = 256 * resMult;
	r.h = 128 * resMult;

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store (raw Set below)
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);

	CameraScope camScope;
	cameraScopeInit(&camScope, "radiosity_vcs");
	cameraScopeSuspend(&camScope, Scene.camera, "radiosity_vcs_copy");

	// Fault fence: a fault in the unguarded raster copy / camera bind / state
	// writes must still pop the raster context, restore the camera and replay
	// the raw state below (same doctrine as Radiosity_shader).
	volatile bool ctxPushed = false;
	__try {
	RwRasterPushContext(vcs_radiosity_target2);
	ctxPushed = true;
	RwRaster *vcsCopy = RwRasterRenderScaled(fb, &r);
	RwRasterPopContext();
	ctxPushed = false;

	// Never buy into the blur/composite on an uninitialised target: a failed
	// scaled copy leaves target2 with stale or undefined content, and the blur
	// chain would spread it across the whole frame as a blocky overlay.
	bool radPassOk = false;
	if(vcsCopy)
		radPassOk = cameraScopeBind(&camScope, vcs_radiosity_target2);
	else if(dbglog_throttle("vcs_rad_copyfail"))
		dbglog("[Radiosity_VCS] SKIP: scaled camera copy failed (%dx%d -> %dx%d)",
			fb->width, fb->height, r.w, r.h);
	if(radPassOk){
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
		RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, limit/2, limit/2, limit/2));
		guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices, 4, radiosityIndices, 6, "radiosity_vcs_add");

		fb1 = vcs_radiosity_target1;
		fb2 = vcs_radiosity_target2;
		for(i = 0; i < 4; i++){
			// guardedSetRT (same wrapper as the classic Radiosity ping-pong at
			// :2183): a raw RwD3D9SetRenderTarget fault here would kill the
			// process instead of failing the pass open.
			if(!guardedSetRT(fb1, "radiosity_vcs_pingpong")){
				radPassOk = false;
				break;
			}

			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
			// The black fill must fully cover fb1 before the blur accumulates
			// into it; a failed fill would leave uninitialised content in the
			// chain that the composite then adds full-screen.
			if(!guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices+8, 4, radiosityIndices, 6, "radiosity_vcs_blurA")){
				radPassOk = false;
				break;
			}

			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, fb2);
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
			bool blurOk;
			if((i % 2) == 0)
				blurOk = guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices+12, 4*4, vcsIndices1, 6*7, "radiosity_vcs_blurB0");
			else
				blurOk = guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices+28, 4*4, vcsIndices1, 6*7, "radiosity_vcs_blurB1");
			// Abort the chain on a contained blur fault: the ping-pong target
			// would be half-written and the composite below would add it
			// full-screen (same doctrine as the black-fill check above).
			if(!blurOk){
				radPassOk = false;
				break;
			}

			tmp = fb1;
			fb1 = fb2;
			fb2 = tmp;
		}
	}
	cameraScopeEnd(&camScope); // restore fb and re-begin (checked)

	if(radPassOk){
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, fb2);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		// Two identical additive draws of the blurred trails. intensity*4
		// (default 152) twice = 304/255 -> >1.0 additive gain on the front
		// buffer (overbright, flat lift where fb2 saturates). Clamp each draw
		// to 127 so the pair's total additive factor is <= 254/255 < 1.0.
		int compF = intensity*4;
		if(compF > 127) compF = 127;
		RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, compF, compF, compF));
		guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices+4, 4, radiosityIndices, 6, "radiosity_vcs_comp");
		guardedIm2DRender(nil, rwPRIMTYPETRILIST, radiosity_vcs_vertices+4, 4, radiosityIndices, 6, "radiosity_vcs_comp");
		// Own throttle tag: "radout" hashes to the same bucket as "BldBlack" /
		// "ufb_copy" (FNV-1a % 1024), which log every frame, so the shared tag
		// was starved and the VCS composite never produced a receipt. "vcs_radout"
		// collides with no other throttle tag.
		if(dbglog_throttle("vcs_radout"))
			dbglog("[RadOut] path=VCS lim=%d int=%d res=%d bf_lim=%d bf_comp=%d fb=%p clamp=%d",
				limit, intensity, resMult, limit/2, compF, (void*)fb, (int)clamped);
	}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[Radiosity_VCS] FAULT code=0x%08X", GetExceptionCode());
		if(ctxPushed)
			RwRasterPopContext();
		ctxPushed = false;
		cameraScopeEnd(&camScope);
	}

	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom); // BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR leak past ReStore
		rawGeomSaved = false;
	}
}

RwD3D9Vertex blur_vcs_vertices[24];
RwImVertexIndex blur_vcs_Indices[] = {
	0, 1, 2, 2, 1, 3,
	4, 5, 6, 6, 5, 7,
	8, 9, 10, 10, 9, 11,
};
RwRaster *lastFrameBuffer;
int s_blurVCS_lastWidth = 0, s_blurVCS_lastHeight = 0;
int s_blurVCS_justInitialized = 0;
RwRGBA vcsblurrgb;
RwRGBA rgbTweak;

#define BLUROFFSET (2.1f)
#define BLURINTENSITY (39.0f)

void
CPostEffects::Blur_VCS(void)
{
	if(postfx_lf())
		return;
	if(!CPostEffects::pRasterFrontBuffer){
		dbglog("Blur_VCS: pRasterFrontBuffer is NULL, skipping");
		return;
	}
	int i;
	int bufw, bufh;
	int screenw, screenh;
	int intensity;
	bufw = CPostEffects::pRasterFrontBuffer->width;
	bufh = CPostEffects::pRasterFrontBuffer->height;
	if(bufw < 1 || bufh < 1){
		if(dbglog_throttle("blur_vcs_badfb"))
			dbglog("[Blur_VCS] SKIP: pRasterFrontBuffer dims %dx%d invalid", bufw, bufh);
		return;
	}

	/*if(GetAsyncKeyState(VK_F7) & 0x8000){
		s_blurVCS_justInitialized = 1;
		return;
	}*/

	if(s_blurVCS_lastWidth != bufw || s_blurVCS_lastHeight != bufh){
		RwRaster *newBuf = guardedCreateCameraTexture(bufw, bufh,
			CPostEffects::pRasterFrontBuffer->depth, "blur_vcs_lastframe");
		if(!newBuf){
			// Skip the pass; leave the size trackers untouched so the
			// create is retried next frame instead of latching off.
			dbglog("[Blur_VCS] lastFrameBuffer create failed %dx%d - pass skipped", bufw, bufh);
			return;
		}
		if(lastFrameBuffer)
			RwRasterDestroy(lastFrameBuffer);
		lastFrameBuffer = newBuf;
		s_blurVCS_justInitialized = 1;
		s_blurVCS_lastWidth = bufw;
		s_blurVCS_lastHeight = bufh;
	}
	if(!lastFrameBuffer)
		return;

	// Null-safe camera raster (used for quad sizing and both scene copies).
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas || camRas->width < 1 || camRas->height < 1){
		if(dbglog_throttle("blur_vcs_nocam"))
			dbglog("[Blur_VCS] SKIP: camera raster NULL/invalid");
		return;
	}
	screenw = camRas->width;
	screenh = camRas->height;

	makequad(blur_vcs_vertices, screenw, screenh, bufw, bufh);
	for(i = 0; i < 4; i++)
		blur_vcs_vertices[i].x += BLUROFFSET;
	makequad(blur_vcs_vertices+4, screenw, screenh, bufw, bufh);
	for(i = 4; i < 8; i++){
		blur_vcs_vertices[i].x += BLUROFFSET;
		blur_vcs_vertices[i].y += BLUROFFSET;
	}
	makequad(blur_vcs_vertices+8, screenw, screenh, bufw, bufh);
	for(i = 8; i < 12; i++)
		blur_vcs_vertices[i].y += BLUROFFSET;
	makequad(blur_vcs_vertices+12, screenw, screenh, bufw, bufh);
	for(i = 12; i < 16; i++)
		blur_vcs_vertices[i].emissiveColor = D3DCOLOR_ARGB(0xff, vcsblurrgb.red, vcsblurrgb.green, vcsblurrgb.blue);
	makequad(blur_vcs_vertices+16, screenw, screenh, bufw, bufh);
	makequad(blur_vcs_vertices+20, screenw, screenh, bufw, bufh);
	for(i = 20; i < 24; i++)
		blur_vcs_vertices[i].emissiveColor = 0;

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store (raw Set below)
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);

	// get current frame
	CameraScope camScope;
	cameraScopeInit(&camScope, "blur_vcs_copy");
	cameraScopeSuspend(&camScope, Scene.camera, "blur_vcs_copy");
	// Fault fence: a fault in the raw raster copies must still pop the raster
	// context, close the camera scope and replay the raw state below.
	volatile bool ctxPushed = false;
	__try {
	RwRasterPushContext(CPostEffects::pRasterFrontBuffer);
	ctxPushed = true;
	RwRasterRenderFast(camRas, 0, 0);
	RwRasterPopContext();
	ctxPushed = false;
	bool blurOk = cameraScopeBind(&camScope, NULL); // checked re-begin, same raster

	if(blurOk){
		// blur frame
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, CPostEffects::pRasterFrontBuffer);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVBLENDFACTOR);
		intensity = BLURINTENSITY*0.8f;
		RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, intensity, intensity, intensity));
		guardedIm2DRender(nil, rwPRIMTYPETRILIST, blur_vcs_vertices, 12, blur_vcs_Indices, 3*6, "blur_vcs_blur");

		// add colour filter color
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		guardedIm2DRender(nil, rwPRIMTYPETRILIST, blur_vcs_vertices+12, 4, blur_vcs_Indices, 6, "blur_vcs_tint");

		// blend with last frame
		if(s_blurVCS_justInitialized)
			s_blurVCS_justInitialized = 0;
		else{
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, lastFrameBuffer);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVBLENDFACTOR);
			RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, 32, 32, 32));
			guardedIm2DRender(nil, rwPRIMTYPETRILIST, blur_vcs_vertices+16, 4, blur_vcs_Indices, 6, "blur_vcs_prev");
		}
	}

	// blend with black. Is this real?
if(0){
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, NULL);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVBLENDFACTOR);
	RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, 32, 32, 32));
	guardedIm2DRender(nil, rwPRIMTYPETRILIST, blur_vcs_vertices+20, 4, blur_vcs_Indices, 6, "blur_vcs_black");
}

	cameraScopeSuspend(&camScope, Scene.camera, "blur_vcs_save");
	RwRasterPushContext(lastFrameBuffer);
	ctxPushed = true;
	RwRasterRenderFast(camRas, 0, 0);
	RwRasterPopContext();
	ctxPushed = false;
	cameraScopeBind(&camScope, NULL); // checked re-begin, same raster
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[Blur_VCS] FAULT code=0x%08X", GetExceptionCode());
		if(ctxPushed)
			RwRasterPopContext();
		ctxPushed = false;
		cameraScopeEnd(&camScope);
	}

	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom); // SRCBLEND/DESTBLEND/BLENDFACTOR leak past ReStore
		rawGeomSaved = false;
	}
}
