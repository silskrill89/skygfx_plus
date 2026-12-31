// =============================================================================
// postfx_atmos.cpp - atmospheric post-effect passes (height fog, god rays),
// split out of postfx.cpp: HeightFogUnbindStages, DrawHeightFog, DrawGodRays.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original apart from the linkage edits
// below. Linkage edits: `static` stripped from DrawHeightFog and DrawGodRays
// (declared in postfx_internal.h; called from ColourFilter_switch and
// registered in Initialise_skygfx in the residue). HeightFogUnbindStages stays
// file-static in this TU. The stale static forward declarations in postfx.cpp
// are dropped because postfx_internal.h declares both passes.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"

// DrawHeightFog is a full-screen post pass that samples ONLY the front buffer
// (s0) now - the fog field is depth-INDEPENDENT (analytic view-ray horizon /
// height fog), so no depth texture is ever bound and there is no INTZ-on-DS
// feedback window to suspend. Every exit path still drops stages 0..2 from
// the raw device AND RW's per-stage texture cache: a raw SetTexture bypasses
// the cache, so a later RwD3D9SetTexture(NULL) could no-op against a stale
// entry if only one layer were scrubbed.
static void
HeightFogUnbindStages(IDirect3DDevice9 *dev)
{
	if(!dev) return;
	for(DWORD stage = 0; stage < 3; stage++){
		dev->SetTexture(stage, NULL);
		RwD3D9SetTexture(NULL, stage);
	}
}

// NaN/Inf-safe finite fallback for shader constants (range compares are false
// on NaN, so NaN lands on the safe fallback instead of poisoning the pass).
static inline float
atmosFinite(float v, float def)
{
	if(!(v >= -1e30f)) return def;
	if(!(v <=  1e30f)) return def;
	return v;
}

// Replay PS c0-cN through the rw writer (keeps the cache coherent with the
// raw device after a pass replaced the bank directly).
static void
atmosRestorePSConsts(const float *saved, int count)
{
	if(!saved) return;
	for(int i = 0; i < count; i++)
		RwD3D9SetPixelShaderConstant(i, &saved[4 * i], 1);
}

// Bounded [HeightFog] depth-source receipt: one line per transition.
// The fog pass is depth-independent now (src=none always); the receipt is
// kept so a log grep can confirm the pass is NOT sampling prepass depth.
static int s_hfogDepthSrcLast = -1;
static void
HeightFogDepthReceipt(void)
{
	if(s_hfogDepthSrcLast == 0)
		return;
	s_hfogDepthSrcLast = 0;
	dbglog("[HeightFog] depth src=none (analytic ray/horizon distance fog; prepass depth not sampled; alias=%p)",
		(void*)g_ssaoDepthTex);
}

// Bounded [PostFX] DrawHeightFog receipt: emitted on parameter change only,
// with a hard per-session line cap (steady config => one line).
struct HFogReceiptSnap {
	int valid;
	float density, H, startH, maxFog, distStart, distEnd, r, g, b;
	const void *shader;
	int fromConfig;
};
static HFogReceiptSnap s_hfogLast;
static int s_hfogReceiptLines = 0;
static const int kHFogReceiptMax = 64;

static void
HeightFogDrawReceipt(float density, float H, float startH, float maxFog,
                     float distStart, float distEnd, float fogFracFar,
                     int interior, int fromConfig,
                     float r, float g, float b, const void *shader)
{
	HFogReceiptSnap cur;
	cur.valid = 1;
	cur.density = density; cur.H = H; cur.startH = startH; cur.maxFog = maxFog;
	cur.distStart = distStart; cur.distEnd = distEnd;
	cur.r = r; cur.g = g; cur.b = b;
	cur.shader = shader; cur.fromConfig = fromConfig;
	const HFogReceiptSnap &p = s_hfogLast;
	if(p.valid
	   && p.density == cur.density && p.H == cur.H
	   && p.startH == cur.startH && p.maxFog == cur.maxFog
	   && p.distStart == cur.distStart && p.distEnd == cur.distEnd
	   && p.r == cur.r && p.g == cur.g && p.b == cur.b
	   && p.shader == cur.shader && p.fromConfig == cur.fromConfig)
		return;
	if(s_hfogReceiptLines >= kHFogReceiptMax)
		return;
	s_hfogReceiptLines++;
	s_hfogLast = cur;
	dbglog("[PostFX] DrawHeightFog: density=%.5f (key+tc*%.2f) H=%.0fm startH=%.1f maxFog=%.2f dist=%.0f..%.0fm fogFracFar=%.3f interior=%d colour=%s (%.2f,%.2f,%.2f) shader=%p depth=none n=%d/%d",
		density, 0.05f, H, startH, maxFog,
		distStart, distEnd, fogFracFar, interior,
		fromConfig ? "config" : "timecycle", r, g, b, shader,
		s_hfogReceiptLines, kHFogReceiptMax);
}

void
DrawHeightFog(void)
{
	DBGLOG_ENTER("DrawHeightFog");
	if(postfx_lf() || !config || !config->heightFogEnable || !HeightFog)
		return;
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	if(IsGameInMenuOrPaused()){
		// INTRO-FIX proof receipt (throttled): on subscene gap frames the RAW
		// CCutsceneMgr__ms_running is false but the sticky cutscene latch
		// holds the skip - this line proves the boundary frame did not draw
		// fog (it used to emit DrawHeightFog n=1/64 there).
		if(!CCutsceneMgr__ms_running && PostFxCutsceneActive() && dbglog_throttle("hfog_csgate"))
			dbglog("[PostFX] DrawHeightFog skip: cutscene-sticky (raw ms_running=0, latch hold)");
		return;
	}
	// Cutscene gate: cinematic cutscenes (a) are authored with their own
	// lighting/mood, (b) zero the timecycle so the analytic colour/range are
	// meaningless, and (c) include interiors where a view-ray horizon fog is
	// physically wrong. Live 02:14 log fired DrawHeightFog during the airport
	// intro cutscene and produced a gray veil frame next to the whiteout.
	// Same sticky cutscene gate the tonemap path uses
	// (PostFxCutsceneActive - holds through the subscene-boundary frames where
	// the raw CCutsceneMgr__ms_running flickers false). Defence in depth for
	// direct callers: the menu/pause gate above already includes the latch.
	if(PostFxCutsceneActive())
		return;

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	// Depth-independent by design (2026-12-25 23:27 mosaic fix): the fog
	// field is a smooth analytic function of the world view ray, camera
	// position and timecycle range. The quarter-res prepass depth only
	// covers PBR building silhouettes; mixing its valid pixels (small depth
	// fog) with invalid ones (analytic far fog) produced the 4px stair-step
	// blocky patches, and the old maxFog .35 / tauD .25 washed the frame
	// pale cyan. Do NOT re-introduce a depth sample here.
	HeightFogDepthReceipt();

	// Interiors are enclosed: distance/height fog must not wash small rooms.
	// The timecycle farClip/fogStart is outdoor-authored and can produce a
	// visible haze at interior distances. Skip cleanly (no state touched yet).
	const bool isInterior = (CGame__currArea && *CGame__currArea != 0);
	if(isInterior){
		if(dbglog_throttle("hfog_skip_interior"))
			dbglog("[HeightFog] SKIP interior=%d (enclosed room, distance/height fog disabled)", (int)isInterior);
		return;
	}

	// Re-sync the front buffer: ColourFilter_Modern leaves pRasterFrontBuffer
	// at the pre-tonemap graded intermediate. Without this the fog pass
	// repaints the camera from that stale buffer, which made enabling height
	// fog look like it was replacing the colour filter / tonemapper output.
	CPostEffects::UpdateFrontBuffer();

	// Effective fog params — sanitize the values skygfx.h's comments promised
	// but readIni never defaulted (INI ships heightFogEnable only, so falloff
	// read as 0 => heightFactor == 1.0 at EVERY height, and menu-dragged
	// density 0.042 => near-opaque fog at 100m: a full-screen blue wash
	// stacked on top of the game's own distance fog).
	CColourSet &tc = CTimeCycle__m_CurrentColours;
	float fogDensity = config->heightFogDensity;
	if(fogDensity <= 0.0f) fogDensity = 0.0015f;   // documented default
	if(fogDensity > 0.004f) fogDensity = 0.004f;    // never a near-opaque wall
	float fogFalloff = config->heightFogHeightFalloff;
	if(!(fogFalloff > 0.0f)) fogFalloff = 0.1f;     // 0/NaN = no height falloff anywhere
	if(fogFalloff > 8.0f) fogFalloff = 8.0f;
	// heightFogHeightFalloff is a dimensionless key (menu 0..5, shipped 0.8),
	// NOT a height in metres. Map it to a height scale H in metres so 0.8
	// yields ~125 m (real aerial haze) instead of 0.8 m.
	float fogHeightScale = 100.0f / fogFalloff;
	if(fogHeightScale < 5.0f) fogHeightScale = 5.0f;
	if(fogHeightScale > 2000.0f) fogHeightScale = 2000.0f;

	float tcDensity = 0.0f;
	if(config->heightFogTimecycleScale > 0.0f && tc.fogStart > 1.0f){
		tcDensity = config->heightFogTimecycleScale / tc.fogStart;
		if(tcDensity > 0.001f) tcDensity = 0.001f; // capped: was the grey-wash term
	}
	float effectiveDensity = fogDensity + tcDensity;
	// Calibration (2026-12-25): the INI density key is an artistic 0..0.004
	// scale, NOT a per-metre extinction coefficient. Uploaded raw it gave
	// tau ~ 3.3 at 800 m. Scaled 0.05 -> ~0.00024 /m at shipped values:
	// fog ~0.6% at 30 m, ~4% at 200 m, capped at maxFog 15% from farClip on
	// (see docs/reports/heightfog-mosaic-fix.md).
	const float kFogDensityScale = 0.05f;
	effectiveDensity *= kFogDensityScale;
	// Subtle headroom: the shader caps totalFog at this (was .35 pale wash,
	// before that .8 beige wash).
	const float kFogMax = 0.15f;

	// Distance-fog range (metres): timecycle far clip drives the horizon
	// distance (clamped to a sane 400..2500 m band). Start from the
	// timecycle fogStart when it is sane, else 10% of farClip.
	float distEnd = atmosFinite(tc.farClip, 0.0f);
	if(!(distEnd >= 400.0f)) distEnd = 800.0f;
	if(distEnd > 2500.0f) distEnd = 2500.0f;
	float distStart = atmosFinite(tc.fogStart, 0.0f);
	if(distStart > distEnd * 0.6f) distStart = distEnd * 0.6f;
	if(!(distStart >= 30.0f)) distStart = distEnd * 0.10f;
	if(distStart < 30.0f) distStart = 30.0f;
	const float kSkyFalloff = 8.0f;	// sky elevation falloff (exp(-elev*8))

	// Colour: explicit config RGB wins, else calibrated timecycle horizon.
	// Raw skyBot is a bright cyan at daytime (tinted the horizon pale cyan);
	// blend it toward skyTop, desaturate 25% and darken 15% so the fog reads
	// as a muted aerial-haze tone instead of a cyan/white veil.
	float fogR = config->heightFogR, fogG = config->heightFogG, fogB = config->heightFogB;
	bool fogFromConfig = (fogR + fogG + fogB) > 0.001f;
	if(fogFromConfig){
		fogR = atmosFinite(fogR, 0.0f);
		fogG = atmosFinite(fogG, 0.0f);
		fogB = atmosFinite(fogB, 0.0f);
	}else{
		float br = atmosFinite(tc.skyBotR / 255.0f, 0.5f);
		float bg = atmosFinite(tc.skyBotG / 255.0f, 0.5f);
		float bb = atmosFinite(tc.skyBotB / 255.0f, 0.5f);
		float tr = atmosFinite(tc.skyTopR / 255.0f, 0.4f);
		float tg = atmosFinite(tc.skyTopG / 255.0f, 0.5f);
		float tb = atmosFinite(tc.skyTopB / 255.0f, 0.6f);
		fogR = br + (tr - br) * 0.35f;
		fogG = bg + (tg - bg) * 0.35f;
		fogB = bb + (tb - bb) * 0.35f;
		float luma = 0.2126f * fogR + 0.7152f * fogG + 0.0722f * fogB;
		fogR = (fogR + (luma - fogR) * 0.25f) * 0.85f;
		fogG = (fogG + (luma - fogG) * 0.25f) * 0.85f;
		fogB = (fogB + (luma - fogB) * 0.25f) * 0.85f;
	}
	if(!(fogR >= 0.0f)) fogR = 0.0f; if(fogR > 1.0f) fogR = 1.0f;
	if(!(fogG >= 0.0f)) fogG = 0.0f; if(fogG > 1.0f) fogG = 1.0f;
	if(!(fogB >= 0.0f)) fogB = 0.0f; if(fogB > 1.0f) fogB = 1.0f;

	// Inert guard: at zero density the height term vanishes but the tauD
	// horizon ramp still applies (shader), so only a non-finite density
	// aborts; shader guards keep the math safe.
	if(!(effectiveDensity >= 0.0f)) effectiveDensity = 0.0f;

	// Approx fog factor at far clip for receipt (level ray: height + tauD),
	// capped by the shader's maxFog.
	float tauFar = effectiveDensity * max(0.0f, distEnd) + 0.10f;
	float fogFracFar = 1.0f - expf(-tauFar);
	if(fogFracFar < 0.0f) fogFracFar = 0.0f;
	if(fogFracFar > kFogMax) fogFracFar = kFogMax;
	if(!(fogFracFar >= 0.0f) || !(fogFracFar <= 1.0f)) fogFracFar = 0.0f; // NaN/inf guard
	HeightFogDrawReceipt(effectiveDensity, fogHeightScale,
		atmosFinite(config->heightFogStartHeight, 0.0f), kFogMax, distStart, distEnd, fogFracFar,
		(int)isInterior, fogFromConfig ? 1 : 0, fogR, fogG, fogB, HeightFog);

	// PS constants c0-c8 are shared by the whole postfx chain — save them so
	// the fog pass can't leak state into later same-frame/next-frame passes
	// (decouples height fog from tonemap/colourfilter consumers).
	float savedPSConsts[4 * 9];
	volatile bool savedPSConstsValid = false;

	// Declared before __try so the __except path can restore them too
	DWORD rawGeom[9];
	volatile bool rawGeomSaved = false;

	// ImmediateMode store flag: restored on the fault path.
	volatile bool imStored = false;
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below

	// Fullscreen quad (no depth binding, no depth hook window).
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		// Save raw geometry states BEFORE the Im2D state Set
		rawGeomSaved = SaveRawGeomStates(rawGeom);

		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 9));

		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// s0: scene colour (front buffer). s1 is intentionally NOT bound: the
		// shader has no depth sampler.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);

		// c0: fogParams — sanitized values computed above. x extinction (1/m),
		// y height scale H in metres (100/falloff), z startHeight, w maxFog.
		float startH = atmosFinite(config->heightFogStartHeight, 0.0f);
		float c0[4] = {
			effectiveDensity,
			fogHeightScale,
			startH,
			kFogMax
		};
		RwD3D9SetPixelShaderConstant(0, c0, 1);

		// c1: fog colour (config RGB or calibrated timecycle horizon)
		float c1[4] = { fogR, fogG, fogB, 1.0f };
		RwD3D9SetPixelShaderConstant(1, c1, 1);

		// c2: projInfo (same as SSAO pattern) — finite-guarded; the f-n
		// denominator is floored at epsilon (division safety, NaNs finite-fell).
		RwCamera *cam = Scene.camera;
		float n = atmosFinite(cam->nearPlane, 0.1f);
		float f = atmosFinite(cam->farPlane, 500.0f);
		float nf = f - n;
		if(!(nf >= 1e-7f)) nf = 1e-7f;
		float c2[4] = {
			atmosFinite(cam->recipViewWindow.x, 1.0f),
			atmosFinite(cam->recipViewWindow.y, 1.0f),
			atmosFinite(-n * f / nf, 0.0f),
			atmosFinite(f / nf, 1.0f)
		};
		RwD3D9SetPixelShaderConstant(2, c2, 1);

		// c3: front-buffer UV scale — s0 is the padded 2048² front buffer
		// while the quad is camera-sized; the shader fetches scene x fbParams.xy.
		float fbU = 1.0f, fbV = 1.0f;
		if(CPostEffects::pRasterFrontBuffer){
			fbU = (float)w / max((float)CPostEffects::pRasterFrontBuffer->width, 1.0f);
			fbV = (float)h / max((float)CPostEffects::pRasterFrontBuffer->height, 1.0f);
		}
		float c3[4] = { fbU, fbV, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(3, c3, 1);

		// c4: camera position
		RwFrame *camFrame = RwCameraGetFrame(cam);
		RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
		float c4[4] = { 0, 0, 0, 0 };
		if(camLTM){
			c4[0] = atmosFinite(camLTM->pos.x, 0.0f);
			c4[1] = atmosFinite(camLTM->pos.y, 0.0f);
			c4[2] = atmosFinite(camLTM->pos.z, 0.0f);
		}
		RwD3D9SetPixelShaderConstant(4, c4, 1);

		// c5/c6/c7: camera basis vectors (world). c5 right, c6 up, c7 forward.
		// Full vectors so the shader can build the per-pixel world view ray.
		float c5[4] = { 0, 0, 0, 0 };
		float c6[4] = { 0, 0, 0, 0 };
		float c7[4] = { 0, 0, 1, 0 };
		if(camLTM){
			c5[0] = atmosFinite(camLTM->right.x, 1.0f);
			c5[1] = atmosFinite(camLTM->right.y, 0.0f);
			c5[2] = atmosFinite(camLTM->right.z, 0.0f);
			c6[0] = atmosFinite(camLTM->up.x, 0.0f);
			c6[1] = atmosFinite(camLTM->up.y, 1.0f);
			c6[2] = atmosFinite(camLTM->up.z, 0.0f);
			c7[0] = atmosFinite(camLTM->at.x, 0.0f);
			c7[1] = atmosFinite(camLTM->at.y, 0.0f);
			c7[2] = atmosFinite(camLTM->at.z, 1.0f);
		}
		RwD3D9SetPixelShaderConstant(5, c5, 1);
		RwD3D9SetPixelShaderConstant(6, c6, 1);
		RwD3D9SetPixelShaderConstant(7, c7, 1);

		// c8: distance fog range + sky elevation falloff (w unused / 0: no depth)
		float c8[4] = { distStart, distEnd, kSkyFalloff, 0.0f };
		RwD3D9SetPixelShaderConstant(8, c8, 1);

		// Render fullscreen quad — RT-sized with UV 0..1 (colorfilterVerts are a
		// hardcoded 2048² quad whose /2048 UVs misalign every screen-sized buffer)
		SetupFullscreenQuad((float)w, (float)h);
		// Bump BEFORE the draw: if the draw faults, the pass's end-sync still
		// runs instead of leaving a stale front buffer behind.
		UFB_MarkCameraDirty(); // height fog renders into the camera raster
		overrideIm2dPixelShader = HeightFog;
		RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
		overrideIm2dPixelShader = nil;

		// Restore PS constants saved before the pass (fog c0-c8 overwrite) —
		// replayed through the rw writer so cached copies stay coherent.
		if(savedPSConstsValid){
			atmosRestorePSConsts(savedPSConsts, 9);
			savedPSConstsValid = false;
		}

		// Cleanup: drop s0 (front buffer) + any stale stages 0..2.
		HeightFogUnbindStages(dev);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

		CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawGeomSaved = false;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dbglog("[PostFX] DrawHeightFog CRASHED exception=0x%08X", GetExceptionCode());
		if(savedPSConstsValid){
			atmosRestorePSConsts(savedPSConsts, 9);
			savedPSConstsValid = false;
		}
		HeightFogUnbindStages(dev);
		if(imStored)
			CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved)
			RestoreRawGeomStates(rawGeom);
	}
	g_inGuardedIm2DPass = outerGuard;

	// Sync front buffer so god rays can read the fogged scene
	CPostEffects::UpdateFrontBuffer();
}

// --- [GodRaysOut] bounded receipt -------------------------------------------
// Session-capped + per-tag throttled (same budget for draw and skip lines).
// Reports what was actually uploaded to the shader (c0-c2), the worst-case
// additive gain bound, the quad/FB UV domain and the live device blend state
// so a whiteout frame can be attributed or refuted without another run.
static const int kGodRaysOutMaxLines = 32;
static int s_godRaysOutLines = 0;

static bool
GodRaysOutDue(const char *tag)
{
	if(s_godRaysOutLines >= kGodRaysOutMaxLines)
		return false;
	if(!dbglog_throttle(tag ? tag : "godrays_out"))
		return false;
	s_godRaysOutLines++;
	return true;
}

static void
GodRaysOutSkip(const char *reason, float sx, float sy, int w, int h, int fbW, int fbH)
{
	if(!GodRaysOutDue("godrays_out_skip"))
		return;
	dbglog("[GodRaysOut] mode=skip reason=%s sun=(%.3f,%.3f) cam=%dx%d fb=%dx%d n=%d/%d",
		reason ? reason : "?", sx, sy, w, h, fbW, fbH,
		s_godRaysOutLines, kGodRaysOutMaxLines);
}

void
DrawGodRays(void)
{
	DBGLOG_ENTER("DrawGodRays");
	// legacyFaithful (F12): god rays are a MISSING (mod-only) effect; under
	// legacyFaithful nothing is drawn (byte-identical vanilla SA frame).
	if(postfx_lf())
		return;
	if(!config || !config->godRaysEnable || !GodRays)
		return;
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive - holds through subscene-boundary gap frames where
	// the raw flag flickers false; gap frames used to attempt a draw with
	// per-shot sun projection = additive pop risk at every camera cut).
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	RwRaster *fbRas = CPostEffects::pRasterFrontBuffer;
	int fbW = fbRas ? fbRas->width : 0;
	int fbH = fbRas ? fbRas->height : 0;

	// ---- Hard guards: feedback / front-buffer validity --------------------
	// 1) s0 (front buffer) must not alias the camera raster we render into:
	//    sampling the bound render target is undefined (feedback lock).
	if(fbRas == camRas){
		GodRaysOutSkip("fb==camRas(feedback)", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}
	// 2) The front buffer must hold the whole screen (padded >= screen): a
	//    smaller or zero-sized FB has no valid content rect to sample.
	if(fbW < w || fbH < h){
		GodRaysOutSkip("fb<screen", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}
	// 3) The camera raster must be the trusted screen size. A transient
	//    sub-camera raster (envmap/reflection/IBL) would misplace the sun and
	//    the ray march.
	int scrW = 0, scrH = 0;
	if(GetScreenSize(&scrW, &scrH) && (w != scrW || h != scrH)){
		GodRaysOutSkip("camRas!=screen", 0.0f, 0.0f, w, h, fbW, fbH);
		return;
	}

	// ---- Sun projection (shared helper) -----------------------------------
	// FxGetSunScreenPos carries the corrected row-vector perspective divide
	// (w_clip = vz * proj.m[2][3], NOT m[3][2] which was B32 = -fn/(f-n) ~
	// -0.1), finite sun-dir checks, behind-camera/ortho reject and the
	// [-0.5,1.5] offscreen gate. The old inline copy used m[3][2], which
	// mirrored and ~10x-scaled the sun UV and let behind-camera suns pass.
	float sunScreenX = 0.5f, sunScreenY = 0.5f;
	if(!FxGetSunScreenPos(&sunScreenX, &sunScreenY))
		return;
	// sunVis contract replicated from GodRays.hlsl (1 inside the viewport,
	// fading over the 0.5-UV margin). NaN-safe.
	float ex = fabsf(sunScreenX - 0.5f) - 0.5f;
	float ey = fabsf(sunScreenY - 0.5f) - 0.5f;
	float sunFade = max(ex, ey) * 2.0f;
	if(!(sunFade > 0.0f)) sunFade = 0.0f;
	if(sunFade > 1.0f) sunFade = 1.0f;
	float sunVis = 1.0f - sunFade;
	if(!(sunVis > 0.01f))
		return;
	// Soft margin: the shader fades sunVis to 0 over a 0.5-UV margin and
	// clamps/edge-fades samples, so near-edge suns must NOT be hard-skipped
	// (that caused a frame-to-frame bronze/blue sky flash when the projected
	// sun sat on the screen edge, e.g. y~=0 toggling in/out of [0,1]).
	// Keep a generous reject only for suns far outside the sampled domain.
	{
		const float kSunMargin = 0.45f;
		if(!(sunScreenX >= -kSunMargin && sunScreenX <= 1.0f + kSunMargin &&
		     sunScreenY >= -kSunMargin && sunScreenY <= 1.0f + kSunMargin)){
			GodRaysOutSkip("sun offscreen(margin)", sunScreenX, sunScreenY, w, h, fbW, fbH);
			return;
		}
	}

	// ---- Parameter sanitize + hard additive-gain bound --------------------
	// Worst-case per-channel add: exposure * weight * sum(decay^i) * sunVis
	// (edge/masks/scene <= 1; camera raster is 8-bit so scene <= 1). The
	// shipped defaults bound out at 20 * 0.0034 = 0.068. Config/INI values are
	// otherwise unbounded (menu allows exposure 0.05 -> >1.0 = whiteout), so
	// clamp the inputs AND scale exposure down if the bound still exceeds
	// kGrGainMax. density > 1 would overshoot past the sun and leave content;
	// the shader itself clamps numSamples to 20.
	static const float kGrExposureDef = 0.0034f;
	static const float kGrExposureMax = 0.02f;
	static const float kGrDecayDef    = 1.0f;
	static const float kGrDensityDef  = 0.84f;
	static const float kGrDensityMax  = 1.0f;
	static const float kGrWeightDef   = 1.0f;
	static const float kGrWeightMax   = 2.0f;
	static const float kGrGainMax     = 0.25f;

	float grExposure = config->godRaysExposure;
	if(!(grExposure > 0.0f)) grExposure = kGrExposureDef;	// <=0 or NaN
	if(grExposure > kGrExposureMax) grExposure = kGrExposureMax;
	float grDecay = config->godRaysDecay;
	if(!(grDecay > 0.0f && grDecay <= 1.0f)) grDecay = kGrDecayDef;
	float grDensity = config->godRaysDensity;
	if(!(grDensity > 0.0f)) grDensity = kGrDensityDef;
	if(grDensity > kGrDensityMax) grDensity = kGrDensityMax;
	float grWeight = config->godRaysWeight;
	if(!(grWeight > 0.0f)) grWeight = kGrWeightDef;
	if(grWeight > kGrWeightMax) grWeight = kGrWeightMax;

	int taps = config->godRaysNumSamples;
	if(taps < 1) taps = 20;
	int tapCap = max(8, h / 30);
	if(taps > tapCap) taps = tapCap;
	if(taps > 20) taps = 20;	// GodRays.hlsl clamps numSamples to 20

	float decaySum = 0.0f, wPow = 1.0f;
	for(int i = 0; i < taps; i++){
		decaySum += wPow;
		wPow *= grDecay;
	}
	float gainBound = grExposure * grWeight * decaySum * sunVis;
	if(!(gainBound > 0.0f) || !(gainBound == gainBound)){
		GodRaysOutSkip("gain invalid", sunScreenX, sunScreenY, w, h, fbW, fbH);
		return;
	}
	bool gainClamped = false;
	if(gainBound > kGrGainMax){
		float k = kGrGainMax / gainBound;
		grExposure *= k;
		gainBound = kGrGainMax;
		gainClamped = true;
	}

	// Re-sync the front buffer so god rays read the current post-grade frame
	// (pRasterFrontBuffer may still hold the pre-tonemap intermediate if the
	// earlier effects were disabled this frame). Below every gate: the pass
	// never samples it on an early-out path.
	CPostEffects::UpdateFrontBuffer();

	// ---- Target RT hard guard: RT0 must be camera-sized -------------------
	// The pass relies on the current RT being the camera raster; verify the
	// live RT0 dimensions before drawing (a foreign/stale target would get
	// the rays composited into it while we still mark the camera dirty).
	int rtW = 0, rtH = 0;
	bool rtOk = false;
	{
		IDirect3DSurface9 *rt0 = NULL;
		if(SUCCEEDED(dev->GetRenderTarget(0, &rt0)) && rt0){
			D3DSURFACE_DESC rd;
			if(SUCCEEDED(rt0->GetDesc(&rd))){
				rtW = (int)rd.Width;
				rtH = (int)rd.Height;
				rtOk = (rtW == w && rtH == h);
			}
			rt0->Release();
		}
	}
	if(!rtOk){
		GodRaysOutSkip("rt0 mismatch", sunScreenX, sunScreenY, w, h, fbW, fbH);
		return;
	}

	// ---- Quad + c0 UV domain ----------------------------------------------
	// RT-sized quad whose UVs span the valid padded-FB content rect
	// (w/fbW, h/fbH): texel-exact 1:1 sampling of pRasterFrontBuffer for any
	// FB size (colorfilterVerts are a hardcoded 2048^2 quad). c0 is uploaded
	// in that same texcoord domain (sunScreen -> sunUV): with density <= 1
	// every marched sample is a convex combination of the pixel texcoord and
	// sunUV, so it stays inside the valid content rect (never the pad).
	float uMax = (float)w / (float)fbW;
	float vMax = (float)h / (float)fbH;
	if(uMax > 1.0f) uMax = 1.0f;
	if(vMax > 1.0f) vMax = 1.0f;
	float c0x = sunScreenX * uMax;
	float c0y = sunScreenY * vMax;

	RwIm2DVertex grQuad[4];
	{
		static const float qpx[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		static const float qpy[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
		static const float quu[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		static const float qvv[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
		for(int i = 0; i < 4; i++){
			RwIm2DVertex *v = &grQuad[i];
			v->x = qpx[i] * (float)w;
			v->y = qpy[i] * (float)h;
			v->z = 0.0f;
			v->rhw = 1.0f;
			v->u = quu[i] * uMax;
			v->v = qvv[i] * vMax;
			RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
		}
	}
	static RwImVertexIndex grIdx[6] = { 0, 1, 2, 0, 2, 3 };

	// SEH-fenced state/setup/draw phase: a fault must still leave the
	// ImmediateMode snapshot, raw geom states and PS constants restored.
	DWORD rawGeom[9];
	bool rawGeomSaved = false;
	float savedPSConsts[4 * 8];
	volatile bool savedPSConstsValid = false;
	volatile bool imStored = false;
	LONG outerGuard = g_inGuardedIm2DPass;

	__try {
		g_inGuardedIm2DPass = 1;
		rawGeomSaved = SaveRawGeomStates(rawGeom); // no depth hook in this pass

		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// Enable additive blending — through the RW cache FIRST, then the
		// L1+L2+L3 chokepoint (rw cache + RW driver pending + raw device) so
		// RwIm2D re-emitting its cached rwRENDERSTATEVERTEXALPHAENABLE at draw
		// time cannot rewrite D3DRS_ALPHABLENDENABLE=FALSE over the raw set.
		// The draw would then degrade to a REPLACE of the whole screen with the
		// shader's ray-only output (GodRays.hlsl deliberately emits NO scene
		// colour for the additive contract).
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, TRUE);
		pipeDeviceStateSet(D3DRS_SRCBLEND, D3DBLEND_ONE);
		pipeDeviceStateSet(D3DRS_DESTBLEND, D3DBLEND_ONE);

		// s0: scene color (front buffer)
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);

		// Save PS c0-c7 (this pass overwrites c0-c2) so later same-frame/week
		// passes do not inherit the ray constants.
		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 8));

		// c0: sun position in the quad's texcoord domain (see above). Clamp to the
	// allowed margin so a near-edge sun never targets an extreme UV.
	{
		float c0xC = c0x; float c0yC = c0y;
		float uLo = -0.45f * uMax, uHi = (1.0f + 0.45f) * uMax;
		float vLo = -0.45f * vMax, vHi = (1.0f + 0.45f) * vMax;
		if(c0xC < uLo) c0xC = uLo; if(c0xC > uHi) c0xC = uHi;
		if(c0yC < vLo) c0yC = vLo; if(c0yC > vHi) c0yC = vHi;
		c0x = c0xC; c0y = c0yC;
	}
		float c0[4] = { c0x, c0y, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(0, c0, 1);

		// c1: ray params — sanitized + hard-bounded above
		float c1[4] = { grExposure, grDecay, grDensity, grWeight };
		RwD3D9SetPixelShaderConstant(1, c1, 1);

		// c2: num samples (hard-capped to the shader's 20-tap loop)
		float c2[4] = { (float)taps, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(2, c2, 1);

		// ---- Blend hard guard + bounded receipt --------------------------------
		// Read the live device blend block back: if the additive pair is not
		// actually live on the device, skip the draw (a REPLACE with ray-only
		// output is worse than no rays) and report the mismatch.
		DWORD devBlend = 0, devSrc = 0, devDst = 0;
		bool devReadOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend)) &&
		                 SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &devSrc)) &&
		                 SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &devDst));
		bool blendOk = devReadOk && devBlend == TRUE &&
		               devSrc == (DWORD)D3DBLEND_ONE && devDst == (DWORD)D3DBLEND_ONE;

		if(!blendOk){
			if(GodRaysOutDue("godrays_out_skip"))
				dbglog("[GodRaysOut] mode=skip reason=blend_mismatch sun=(%.3f,%.3f) dev(blend=%lu src=%lu dst=%lu) want(blend=1 src=%d dst=%d) n=%d/%d",
					sunScreenX, sunScreenY,
					(unsigned long)devBlend, (unsigned long)devSrc, (unsigned long)devDst,
					(int)D3DBLEND_ONE, (int)D3DBLEND_ONE,
					s_godRaysOutLines, kGodRaysOutMaxLines);
		}else{
			// Pass breadcrumb (legacy grep contract) + bounded [GodRaysOut].
			if(dbglog_throttle("grad_draw"))
				dbglog("[PostFX] DrawGodRays: sun=(%.2f,%.2f) c0=(%.3f,%.3f) exp=%.4f dec=%.2f shader=%p blend=ONE/ONE(rw+raw)",
					sunScreenX, sunScreenY, c0x, c0y, grExposure, grDecay, GodRays);
			if(GodRaysOutDue("godrays_out")){
				RwUInt32 rwBlend = 0, rwSrc = 0, rwDst = 0;
				RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwBlend);
				RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
				RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
				dbglog("[GodRaysOut] mode=draw reason=%s sun=(%.3f,%.3f) c0=(%.3f,%.3f) vis=%.2f c1=(%.4f,%.2f,%.2f,%.2f) c2=(%d) gain=%.3f fb=%dx%d uv=(%.4f,%.4f) rt=%dx%d dev(blend=%lu src=%lu dst=%lu) rw(blend=%lu src=%lu dst=%lu) n=%d/%d",
					gainClamped ? "gain_clamped" : "ok",
					sunScreenX, sunScreenY, c0x, c0y, sunVis,
					grExposure, grDecay, grDensity, grWeight, taps, gainBound,
					fbW, fbH, uMax, vMax, rtW, rtH,
					(unsigned long)devBlend, (unsigned long)devSrc, (unsigned long)devDst,
					(unsigned long)rwBlend, (unsigned long)rwSrc, (unsigned long)rwDst,
					s_godRaysOutLines, kGodRaysOutMaxLines);
			}

			// Render fullscreen quad — SEH-guarded so the override clears on fault too.
			guardedIm2DRender(GodRays, rwPRIMTYPETRILIST, grQuad, 4, grIdx, 6, "godrays");
			UFB_MarkCameraDirty(); // god rays rendered into the camera raster
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;
		if(dbglog_throttle("godrays_crash"))
			dbglog("[PostFX] DrawGodRays CRASHED exception=0x%08X", GetExceptionCode());
	}
	g_inGuardedIm2DPass = outerGuard;

	// Restore PS constants saved before the pass (c0-c2 overwritten) through
	// the rw writer so cached copies stay coherent with the device.
	if(savedPSConstsValid)
		atmosRestorePSConsts(savedPSConsts, 8);

	if(imStored){
		// Cleanup — blend OFF through the rw cache FIRST (guaranteed transition),
		// then the 3-layer chokepoint for the raw mirror; blend factors back
		// through the rw cache too. NO explicit TRUE re-sets here: the old
		// sequence (pipeDeviceStateSet(ALPHABLENDENABLE,FALSE) followed by
		// RwRenderStateSet(VERTEXALPHAENABLE,TRUE)) left the rw cache at blend-on
		// while L2/L3 held blend-off until the raw restore repaired it (state
		// drift). ReStore + RestoreRawGeomStates restore the pre-pass snapshot
		// through all three layers, with the canonical on-states last.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

		CPostEffects::ImmediateModeRenderStatesReStore();
	}
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}
}
