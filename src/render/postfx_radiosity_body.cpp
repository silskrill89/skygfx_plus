// =============================================================================
// postfx_radiosity_body.cpp - classic radiosity stage split out of postfx.cpp:
// RadiosityBody (the __try/__finally classic path, kept out of the PERF
// wrapper because SEH blocks C++ unwinding) and CPostEffects::Radiosity.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original. Linkage edit in this step: `static`
// stripped from RadiosityBody (declared in postfx_internal.h).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"


// Body of the Radiosity stage. It keeps every __try/__finally fence, so it
// cannot hold a PerfTimer itself (C2712: a function that uses SEH cannot
// require C++ object unwinding) - the timing wrapper below does, exactly like
// UpdateFrontBufferBlit/RadiosityFlushBlit. The body is otherwise unchanged:
// the local aliases stand in for the static members it named unqualified as a
// member function.
void
RadiosityBody(int intensityLimit, int filterPasses, int renderPasses, int intensity)
{
	RwRaster *&pRasterFrontBuffer = CPostEffects::pRasterFrontBuffer;
	bool &m_bRadiosityDebug = CPostEffects::m_bRadiosityDebug;
	int &m_RadiosityFilterUCorrection = CPostEffects::m_RadiosityFilterUCorrection;
	int &m_RadiosityFilterVCorrection = CPostEffects::m_RadiosityFilterVCorrection;
	if(!config->radiosityEnable)
		return;
	if(!pRasterFrontBuffer){
		return;
	}
	// Clamp before the downsample loop / shader path: an unclamped INI value
	// makes 1<<filterPasses UB and the loop run away.
	bool clamped = false;
	if(filterPasses < 0){ filterPasses = 0; clamped = true; }
	if(filterPasses > 6){ filterPasses = 6; clamped = true; }
	// Same range clamp for the game/game-global intensity args: the FF
	// composite alpha is intensity/4 (uchar wrap past 255 -> near-opaque
	// additive, full whiteout) and a negative intensityLimit turns the
	// `D = 2*(D - limit/2)` subtract into an add that clips the frame white.
	if(intensity < 0){ intensity = 0; clamped = true; }
	if(intensity > 255){ intensity = 255; clamped = true; }
	if(intensityLimit < 0){ intensityLimit = 0; clamped = true; }
	if(intensityLimit > 255){ intensityLimit = 255; clamped = true; }
	bool legacyFaithful = config->legacyFaithful != 0;
	// === INTRO-FIX cutscene gate (docs/reports/intro-flash-exec-postfx.md) ===
	// Radiosity (shader / classic FF / VCS) had NO menu/cutscene gate: it ran
	// the uncapped content-adaptive glow (up to 4 iterations of the 2048^2
	// front buffer) through the whole intro, amplifying every exposure swing
	// and consuming a stale SSAO raster across subscene boundaries. Skip it
	// entirely while the sticky cutscene latch is engaged. legacyFaithful
	// keeps the existing dispatch untouched (vanilla parity). Bounded proof
	// receipt (throttled, change-only via the gate itself - never per frame).
	if(!legacyFaithful && PostFxCutsceneActive()){
		if(dbglog_throttle("radpost_cs"))
			dbglog("[RadPost] path=skip reason=cutscene-sticky (radiosity held off through cutscene gate)");
		return;
	}
	// Pass breadcrumb (throttled): Radiosity is a full-screen compositing pass
	// and had NO logging at all, while the game only calls it on its outdoor
	// path (hooks main.cpp:4007-4008, right behind ColourFilter_switch). If a
	// covered-frame forensics pass ever sees this tag immediately before the
	// symptom, start here. m_bRadiosityDebug is the ONE switch that turns both
	// composite variants into a REPLACE of the screen with the (heavily
	// downsampled, edge-only looking) radiosity buffer instead of a blend.
	if(dbglog_throttle("radiosity"))
		dbglog("[PostFX] Radiosity: ff=%d vcs=%d doRad=%d mode=%d int=%d limit=%d passes=%d debug=%d",
			config->radiosityEnable, config->vcsTrails, config->doRadiosity, config->radiosity,
			intensity, intensityLimit, filterPasses, (int)m_bRadiosityDebug);
/*
	{
		static bool keystate = false;
		if(GetAsyncKeyState(VK_F5) & 0x8000){
			if(!keystate){
				keystate = true;
				config->radiosity = !config->radiosity;
			}
		}else
			keystate = false;
	}
*/

	// legacyFaithful (F8): skip the VCS trails path so the vanilla classic
	// composite runs instead.
	if (config->vcsTrails && !legacyFaithful) {
		CPostEffects::Radiosity_VCS(config->trailsLimit, config->trailsIntensity);
		if (config->colorFilter == COLORFILTER_VCS)
			CPostEffects::Blur_VCS();
		return;
	}

	// REPLACE hazard (upgrades the breadcrumb above): m_bRadiosityDebug is a
	// game global (0xC402CD) that nothing in SA or this mod ever writes — a
	// garbage nonzero value flips VERTEXALPHAENABLE off in BOTH composite
	// variants (Radiosity_shader and the classic blend below), replacing the
	// screen with the downsampled radiosity buffer. Force the composite off
	// when nonzero. VCS trails above is unaffected (never reads the flag).
	if(m_bRadiosityDebug){
		if(dbglog_throttle("rad_dbg"))
			dbglog("[Radiosity] m_bRadiosityDebug=%d nonzero — composite suppressed", (int)m_bRadiosityDebug);
		return;
	}

	if(!config->doRadiosity)
		return;

	// legacyFaithful (F7): skip the shader path so the classic FF composite
	// below runs instead.
	if(config->radiosity == 1 && !legacyFaithful){
		CPostEffects::Radiosity_shader(intensityLimit, filterPasses, renderPasses, intensity);
		return;
	}

	RwRaster *workBuffer = s_radiosityWorkBuffer;
	if(workBuffer)
		if(workBuffer->width != pRasterFrontBuffer->width ||
		   workBuffer->height != pRasterFrontBuffer->height ||
		   workBuffer->depth != pRasterFrontBuffer->depth){
			RwRasterDestroy(workBuffer);
			workBuffer = nil;
			s_radiosityWorkBuffer = nil; // static must not keep the freed pointer (double free on Reset)
		}
	if(workBuffer == nil){
		workBuffer = guardedCreateCameraTexture(pRasterFrontBuffer->width,
			pRasterFrontBuffer->height, pRasterFrontBuffer->depth, "radiosity_work");
		if(!workBuffer){
			dbglog("Radiosity: work buffer create failed - pass skipped");
			return;
		}
	}
	s_radiosityWorkBuffer = workBuffer;

	RwRaster *renderBuffer, *textureBuffer;

	RwRaster *drawBuffer = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!drawBuffer){
		dbglog("Radiosity: camera raster NULL, skipping");
		return;
	}

	RwInt32 w = RwRasterGetWidth(drawBuffer);
	RwInt32 h = RwRasterGetHeight(drawBuffer);
	RwReal width = RwRasterGetWidth(pRasterFrontBuffer);
	RwReal height = RwRasterGetHeight(pRasterFrontBuffer);
	float umin, umax, vmin, vmax;

	static RwIm2DVertex verts[4];

	float nearscreen = RwIm2DGetNearScreenZ();
	float nearcam = RwCameraGetNearClipPlane(Scene.camera);
	float recipz = 1.0f/max(nearcam, 1e-7f);
	for(int i = 0; i < 4; i++){
		RwIm2DVertexSetScreenZ(&verts[i], nearscreen);
		RwIm2DVertexSetCameraZ(&verts[i], nearcam);
		RwIm2DVertexSetRecipCameraZ(&verts[i], recipz);
		RwIm2DVertexSetIntRGBA(&verts[i], 255, 255, 255, 255);
	}


	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);
	// Scissor snapshot (not in rawGeom[9]) so the raw FALSE above and the
	// __finally replay are balanced.
	DWORD savedScissor = FALSE;
	bool scissorSaved = false;
	if(d3d9device && SUCCEEDED(d3d9device->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor)))
		scissorSaved = true;
	// Camera swap bookkeeping for the __finally fence below (see
	// Radiosity_shader): true while the camera points at workBuffer.
	volatile bool camSwapped = false;
	volatile bool rawRestored = false;
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatches below

	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __finally below
		// Raw-layer determinism: the rw-cache sets below are no-ops when a
		// raw writer left the device drifted. Pin replace/no-Z/no-alpha-test
		// for the downsample ping-pong; rawGeom replays it back in __finally.
		if(d3d9device){
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		}
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		renderBuffer = workBuffer;
		textureBuffer  = pRasterFrontBuffer;
		if(!guardedCameraSwap(Scene.camera, renderBuffer, drawBuffer, "radiosity_classic_rt")){
			dbglog("Radiosity: camera swap to work buffer failed - pass skipped");
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
			__leave;
		}
		camSwapped = true;
		bool radPingOk = true;
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)textureBuffer);

		int downsampledwidth = w;
		int downsampledheight = h;

		// First step: Downsample
		for(int i = 0; i < filterPasses; i++){
			umin = (m_RadiosityFilterUCorrection + 0.5f)/width;
			umax = (downsampledwidth + 0.5f)/width;
			vmin = (m_RadiosityFilterVCorrection + 0.5f)/height;
			vmax = (downsampledheight + 0.5f)/height;

			downsampledwidth /= 2;
			downsampledheight /= 2;

			quadSetUV(verts, umin, vmin, umax, vmax);
			quadSetXY(verts, 0.0f, 0.0f, downsampledwidth+1, downsampledheight+1);

			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts, 4, colorfilterIndices, 6);

			// Switch buffers
			RwRaster *tmp = renderBuffer;
			renderBuffer = textureBuffer;
			textureBuffer = tmp;
			if(!guardedSetRT(renderBuffer, "radiosity_pingpong")){
				radPingOk = false;
				break;
			}
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)textureBuffer);
		}

		if(radPingOk){
			// Second step: Subtract intensity value
			umin = (0 + 0.5f)/width;
			umax = (downsampledwidth+1 + 0.5f)/width;
			vmin = (0 + 0.5f)/height;
			vmax = (downsampledheight+1 + 0.5f)/height;

			quadSetUV(verts, umin, vmin, umax, vmax);
			quadSetXY(verts, 0.0f, 0.0f, downsampledwidth+1, downsampledheight+1);

			// D = 2*D - limit
			// We do 2*(D - limit/2) because the fixed function combiners can't do the above
			int limit = intensityLimit*128/255;
			RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SUBTRACT);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CONSTANT);
			RwD3D9SetTextureStageState(1, D3DTSS_CONSTANT, D3DCOLOR_ARGB(255, limit, limit, limit));
			RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_ADD);
			RwD3D9SetTextureStageState(2, D3DTSS_COLORARG1, D3DTA_CURRENT);
			RwD3D9SetTextureStageState(2, D3DTSS_COLORARG2, D3DTA_CURRENT);

			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts, 4, colorfilterIndices, 6);

			RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
			RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		}

		if(!guardedCameraSwap(Scene.camera, drawBuffer, workBuffer, "radiosity_classic_restore")){
			dbglog("Radiosity: camera restore failed - composite skipped");
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
			__leave;
		}
		camSwapped = false;
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)renderBuffer);

		if(radPingOk){
			// Third step: add to framebuffer
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)!m_bRadiosityDebug);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
			}
			// Own throttle tag (the shared "radout" bucket collides with the
			// per-frame "BldBlack"/"ufb_copy" tags and is starved).
			if(dbglog_throttle("radout_ff"))
				dbglog("[RadOut] path=FF int=%d lim=%d fpass=%d rpass=%d alpha=%d work=%dx%d fb=%dx%d clamp=%d",
					intensity, intensityLimit, filterPasses, renderPasses, intensity/4,
					workBuffer->width, workBuffer->height,
					pRasterFrontBuffer->width, pRasterFrontBuffer->height, (int)clamped);
			umin = (0 + 0.5f)/width;
			umax = (downsampledwidth + 0.5f)/width;
			vmin = (0 + 0.5f)/height;
			vmax = (downsampledheight + 0.5f)/height;
			quadSetUV(verts, umin, vmin, umax, vmax);
			quadSetXY(verts, 0.0f, 0.0f, w, h);
			// Use lower intensity and proper alpha blending
			RwIm2DVertexSetIntRGBA(&verts[0], 255, 255, 255, intensity/4);
			RwIm2DVertexSetIntRGBA(&verts[1], 255, 255, 255, intensity/4);
			RwIm2DVertexSetIntRGBA(&verts[2], 255, 255, 255, intensity/4);
			RwIm2DVertexSetIntRGBA(&verts[3], 255, 255, 255, intensity/4);
			// Single pass instead of multiple additive passes
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, verts, 4, colorfilterIndices, 6);
		}


		// Immediate post-pass state only; the __finally below replays the
		// SAVED raw geometry block over it (these literals used to be the
		// final word, leaking this pass's blend/alpha into the next draw).
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);

		// Replay the saved geometry block BEFORE the front-buffer copy (the
		// synthetic composite block must not be live during the blit).
		if(scissorSaved && d3d9device)
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawRestored = true;
		}

		CPostEffects::UpdateFrontBuffer();
	} __finally {
		// Unconditional finally-style restore (see Radiosity_shader): camera
		// first (a mid-loop fault may leave it on workBuffer or a ping-pong
		// raster bound as RT0), texture stages, then the raw geometry block.
		g_inGuardedIm2DPass = outerGuard;
		if(camSwapped)
			guardedCameraSwap(Scene.camera, drawBuffer, workBuffer, "radiosity_classic_finally");
		if(scissorSaved && d3d9device)
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		if(rawGeomSaved && !rawRestored)
			RestoreRawGeomStates(rawGeom);
	}
}

// PERF wrapper for the whole Radiosity stage (classic / shader / VCS dispatch
// all run inside RadiosityBody). Per-iteration scopes are not possible without
// moving the __try bodies out: SEH blocks C++ unwinding in the same function.
void
CPostEffects::Radiosity(int intensityLimit, int filterPasses, int renderPasses, int intensity)
{
	PERF_SCOPE("Radiosity1");
	RadiosityBody(intensityLimit, filterPasses, renderPasses, intensity);
}
