// =============================================================================
// postfx_smaa_init.cpp - SMAA deferred raster init split out of postfx.cpp:
// SmaaInitNoteFailure and SMAATryInitRasters.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original (plus this header).
// Linkage edits in this step: none - SMAATryInitRasters was already external
// (declared in postfx.h), SmaaInitNoteFailure stays file-static (used only by
// SMAATryInitRasters in this TU). This TU consumes postfx_smaa.cpp,
// postfx_radiosity_vcs.cpp, postfx_guard.cpp and postfx_utils.cpp seams via
// postfx_internal.h.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"

// Record one failed deferred-init attempt for SMAA. After
// kSmaaInitMaxAttempts consecutive failures the init is latched off exactly
// like a guarded SEH fault (s_smaaBroken), with a single ERROR log, instead
// of staying pending forever. Returns true when it latched.
static bool SmaaInitNoteFailure(const char *what)
{
	s_smaaInitFailStreak++;
	if(s_smaaInitFailStreak < kSmaaInitMaxAttempts)
		return false;
	dbglog("[RasterInit] ERROR: SMAA raster init failed %d consecutive attempts (last: %s) - latching SMAA off until resolution change or device reset",
		s_smaaInitFailStreak, what ? what : "?");
	s_smaaBroken = true;
	s_smaaPendingInit = false;
	return true;
}

// ============================================================
// SMAATryInitRasters — deferred force-init of CAMERATEXTURE
// rasters. Called from RenderScene_before (main.cpp) so the init
// runs OUTSIDE the main camera's BeginUpdate (RW 3.6 D3D9 driver
// crashes creating render-target textures mid-frame).
// Handles SMAA rasters + VCS radiosity rasters.
// Harmless to call every frame; only executes once per resource.
// After init, each raster is tracked via TrackRaster so
// RasterEnsureSurfaceReady can verify it.
// ============================================================
void SMAATryInitRasters(void)
{
	if(!s_smaaPendingInit && !s_vcsRadPendingInit)
		return;

	// Diagnostic: confirm this function is reached (throttled: a retry loop
	// after a benign BeginUpdate failure keeps the pending flag set).
	if(dbglog_throttle("smaa_init_diag"))
		dbglog("[RasterInit] SMAATryInitRasters: s_smaaPendingInit=%d s_vcsRadPendingInit=%d",
			s_smaaPendingInit, s_vcsRadPendingInit);

	if(!s_smaaInitCam){
		s_smaaInitCam = RwCameraCreate();
		if(!s_smaaInitCam){
			// Transient resource failure is NOT a fault: keep the pending
			// flags so the next frame retries - but bounded by
			// s_smaaInitFailStreak (latch after kSmaaInitMaxAttempts).
			dbglog("[RasterInit] ERROR: RwCameraCreate failed (attempt %d/%d)",
				s_smaaInitFailStreak + 1, kSmaaInitMaxAttempts);
			SmaaInitNoteFailure("RwCameraCreate");
			return;
		}
		// Attach a frame (required by BeginUpdate - crashes without it).
		// RwFrameCreate is checked: RwCameraSetFrame(cam, NULL) /
		// BeginUpdate(NULL frame) faults, and a failed frame must not strand
		// the camera just created (mirrors envmap MakeEnvmapCam).
		RwFrame *initFrame = RwFrameCreate();
		if(!initFrame){
			dbglog("[RasterInit] ERROR: RwFrameCreate failed (attempt %d/%d) - scratch camera destroyed",
				s_smaaInitFailStreak + 1, kSmaaInitMaxAttempts);
			RwCameraDestroy(s_smaaInitCam);
			s_smaaInitCam = NULL;
			SmaaInitNoteFailure("RwFrameCreate");
			return;
		}
		RwCameraSetFrame(s_smaaInitCam, initFrame);
		dbglog("[RasterInit] Scratch camera created %p with frame", s_smaaInitCam);
	}

	// Z raster for the scratch camera at the CURRENT target size (BeginUpdate
	// needs one). A fixed 4x4 could not back a full-size CAMERATEXTURE
	// BeginUpdate, so it is recreated here - never mid-frame - when the size
	// changes (resolution change / device reset).
	if(s_smaaInitCam){
		RwRaster *camRasForDepth = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		int depth = camRasForDepth ? camRasForDepth->depth : 32;
		int zw = g_smaaRtWidth, zh = g_smaaRtHeight;
		if(zw < 8 || zh < 8){
			// No camera-sized target booked yet: fall back to the camera raster.
			zw = camRasForDepth ? camRasForDepth->width : 64;
			zh = camRasForDepth ? camRasForDepth->height : 64;
		}
		if(!s_smaaInitZRas || s_smaaInitZRasW != zw || s_smaaInitZRasH != zh){
			RwRaster *oldZ = s_smaaInitZRas;
			RwRaster *newZ = RwRasterCreate(zw, zh, depth, rwRASTERTYPECAMERATEXTURE);
			if(newZ){
				// Attach the new raster before releasing the old one so the
				// camera never holds a dangling pointer.
				RwCameraSetZRaster(s_smaaInitCam, newZ);
				s_smaaInitZRas = newZ;
				s_smaaInitZRasW = zw; s_smaaInitZRasH = zh;
				if(oldZ) RwRasterDestroy(oldZ);
				dbglog("[RasterInit] Scratch Z raster %dx%d depth=%d", zw, zh, depth);
			}else{
				dbglog("[RasterInit] ERROR: scratch Z raster %dx%d depth=%d creation failed%s",
					zw, zh, depth, oldZ ? " (keeping previous)" : "");
				SmaaInitNoteFailure("Z raster");
			}
		}
	}

	// Crash fix: save the exe's global camera pointer (0xC9BCC0) before we
	// call RwCameraBeginUpdate on our scratch camera. Each EndUpdate clears it
	// to NULL, and game code at 0x7F98DF dereferences [0xC9BCC0]+0x60 → crash.
	// Restore it after all BeginUpdate/EndUpdate pairs are done.
	void* savedCam = *(void**)0xC9BCC0;

	// ---- SMAA rasters ----
	// The four CAMERATEXTURE rasters are CREATED here (never mid-frame in
	// DrawSMAA): RW 3.6's D3D9 driver faults creating render-target textures
	// while the device is in an active render state (crash 0x7F9ECB). Then
	// their D3D9 surfaces are force-initialized via the scratch camera's
	// BeginUpdate. DrawSMAA only raises s_smaaPendingInit.
	if(s_smaaPendingInit){
		int w = g_smaaRtWidth, h = g_smaaRtHeight;
		RwRaster *camRasForDepth = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		int camDepth = camRasForDepth ? camRasForDepth->depth : 32;

		if(w < 8 || h < 8){
			if(dbglog_throttle("smaa_init_dims"))
				dbglog("[RasterInit] SMAA raster init skipped: bad dims %dx%d", w, h);
			s_smaaPendingInit = false;
		} else {
			// Per-raster channel budget (exact shader reads/writes):
			//   edge      RG edges (SMAA_Edge.hlsl:39) or RGBA whose B/A are
			//             never read back (SMAA_EdgeMotionDepth.hlsl:145),
			//             then RGB colour on the pass-2 reuse
			//             (SMAA_BlendNeighbor.hlsl:35 writes colour into
			//             edge) and RGB sampled by the temporal resolve
			//             (SMAA_Temporal.hlsl:62). Alpha is never sampled
			//             -> 24-bit is exact.
			//   blend     RG horizontal + BA vertical weights, all four read
			//             back by SMAANeighborhoodBlendingPS
			//             (SMAA.hlsli:1266-1268) -> must stay 32-bit.
			//   prevFrame RGB history only (SMAA_Temporal.hlsl:62-63,90-93,
			//             157; SMAA_EdgeMotionDepth.hlsl:110,125-128) -> 24-bit.
			//   scene     RGB copy of the graded frame (luma edge
			//             SMAA.hlsli:705-733, neighbourhood colour 1273-1299;
			//             the alpha it copies only lands in dead channels)
			//             -> 24-bit.
			// 24-bit = rwRASTERFORMAT888 (X8R8G8B8): every consumed channel
			// keeps its full 8 bits, only the never-sampled alpha byte is
			// dropped. Only when the camera is 32-bit - a 16-bit frame keeps
			// its own depth so copies stay in one format family.
			int rgbDepth = (camDepth == 32) ? 24 : camDepth;
			// Create each missing raster and log every failure explicitly
			// (a NULL RwRasterCreate used to be silent here).
			struct { RwRaster **p; const char *n; int depth; } mk[4] = {
				{ &g_smaaEdgeRaster,     "edge",      rgbDepth },
				{ &g_smaaBlendRaster,    "blend",     camDepth },
				{ &g_smaaPrevFrameRaster,"prevFrame", rgbDepth },
				{ &g_smaaSceneRaster,    "scene",     rgbDepth },
			};
			bool anyCreateFail = false;
			for(int i = 0; i < 4; i++){
				if(*mk[i].p)
					continue;
				*mk[i].p = RwRasterCreate(w, h, mk[i].depth, rwRASTERTYPECAMERATEXTURE);
				if(!*mk[i].p && mk[i].depth != camDepth){
					// Driver rejected the 24-bit camera texture: keep SMAA
					// alive at the camera depth instead of latching it off
					// (alpha is unused either way - this only costs 1 byte/px).
					*mk[i].p = RwRasterCreate(w, h, camDepth, rwRASTERTYPECAMERATEXTURE);
					if(*mk[i].p)
						dbglog("[RasterInit] SMAA %s raster: 24-bit rejected, using depth=%d",
							mk[i].n, camDepth);
				}
				if(!*mk[i].p){
					anyCreateFail = true;
					dbglog("[RasterInit] ERROR: SMAA %s raster %dx%d depth=%d creation failed",
						mk[i].n, w, h, mk[i].depth);
				}
			}
			if(anyCreateFail)
				SmaaInitNoteFailure("RwRasterCreate");
			else if(dbglog_throttle("smaa_init_create"))
				dbglog("[RasterInit] SMAA rasters %dx%d: edge=%p(d%d) blend=%p(d%d) prev=%p(d%d) scene=%p(d%d)",
					w, h,
					g_smaaEdgeRaster, g_smaaEdgeRaster->depth,
					g_smaaBlendRaster, g_smaaBlendRaster->depth,
					g_smaaPrevFrameRaster, g_smaaPrevFrameRaster->depth,
					g_smaaSceneRaster, g_smaaSceneRaster->depth);
		}

		if(g_smaaEdgeRaster && g_smaaBlendRaster && g_smaaPrevFrameRaster && g_smaaSceneRaster){
			RwRaster *initRas[] = { g_smaaEdgeRaster, g_smaaBlendRaster, g_smaaPrevFrameRaster, g_smaaSceneRaster };
			bool allOk = true;
			for(int i = 0; i < 4; i++){
				RwCameraSetRaster(s_smaaInitCam, initRas[i]);
				bool running = (RwCameraBeginUpdate(s_smaaInitCam) != NULL);
				if(running){
					// EndUpdate ONLY after a successful BeginUpdate, and
					// track each raster on its own success (not cumulatively).
					RwCameraEndUpdate(s_smaaInitCam);
					TrackRaster(initRas[i]);
				} else {
					allOk = false;
				}
			}
			if(allOk){
				dbglog("[RasterInit] SMAA rasters force-initialized as render targets");
				s_smaaRastersInitialized = true;
				s_smaaPendingInit = false;
				s_smaaInitFailStreak = 0; // init succeeded: reset the retry budget
			} else {
				// Benign failure (camera could not begin): retry next frame,
				// bounded - a permanent failure latches via SmaaInitNoteFailure
				// after kSmaaInitMaxAttempts instead of retrying forever.
				dbglog("[RasterInit] SMAA raster init incomplete (BeginUpdate failed, attempt %d/%d), will retry next frame",
					s_smaaInitFailStreak + 1, kSmaaInitMaxAttempts);
				SmaaInitNoteFailure("RwCameraBeginUpdate");
			}
		}
	}

	// ---- VCS radiosity rasters ----
	// OPTIONAL (quality) target: gated on address-space pressure. The SMAA
	// rasters above are REQUIRED - SMAA is the only AA in this build and a
	// missing raster disables the whole pass - so they are never gated.
	// A skip leaves the pending flag set: the force-init is retried next
	// frame and the VCS pass stays off until the surfaces exist.
	if(s_vcsRadPendingInit && vcs_radiosity_target1 && vcs_radiosity_target2){
		const FxAddrSpace *as = FxAddrSpaceFrame();
		if(FxAddrSpaceLow(as)){
			FxAddrSpaceSkipReceipt("vcs_radiosity", as);
		} else {
			RwRaster *vcsRas[] = { vcs_radiosity_target1, vcs_radiosity_target2 };
			bool vcsAllOk = true;
			for(int i = 0; i < 2; i++){
				RwCameraSetRaster(s_smaaInitCam, vcsRas[i]);
				if(RwCameraBeginUpdate(s_smaaInitCam)){
					// EndUpdate ONLY after a successful BeginUpdate.
					RwCameraEndUpdate(s_smaaInitCam);
					TrackRaster(vcsRas[i]);
				}else
					vcsAllOk = false;
			}
			if(vcsAllOk){
				dbglog("[RasterInit] VCS radiosity rasters force-initialized as render targets");
				s_vcsRadPendingInit = false;
			}else if(dbglog_throttle("vcs_rad_init_retry"))
				dbglog("[RasterInit] VCS radiosity raster init incomplete, will retry next frame");
		}
	}

	// Restore the game's camera pointer so 0x7F98DF doesn't read NULL+0x60.
	*(void**)0xC9BCC0 = savedCam;

	// Crash fix (2026-09-14 #3): the scratch camera leaves the last init
	// raster bound as the D3D9 render target, corrupting all downstream
	// rendering (READ crash at 0x7FBD4A +0x60). Detach it and restore the
	// backbuffer so the main frame renders to the correct target.
	RwCameraSetRaster(s_smaaInitCam, NULL);
	if(d3d9device){
		IDirect3DSurface9 *bb = NULL;
		if(SUCCEEDED(d3d9device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))){
			d3d9device->SetRenderTarget(0, bb);
			bb->Release();
		}
		dbglog("[RasterInit] scratch camera detached, backbuffer restored");
	}
}
