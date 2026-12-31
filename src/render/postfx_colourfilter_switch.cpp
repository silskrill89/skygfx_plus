// =============================================================================
// postfx_colourfilter_switch.cpp - CPostEffects::ColourFilter_switch driver,
// split out of postfx.cpp (plan step "colourfilter_switch").
//
// Pure code move out of postfx.cpp - no behaviour change: the moved definition
// is byte-identical to the original apart from the linkage edits below.
// Linkage edits: the stale `extern void derivePipelineFromPipes(Config *c)`
// prototype moved from postfx.cpp into postfx_internal.h (main.cpp defines it).
// No file-scope statics in this block; every function-local static (keystate,
// PS2_TO_PC_GAMMA, MODULATE2X_COMPENSATION, TOTAL_CORRECTION, SoftCompress
// thresholds, s_descChecked/s_descOK) moves verbatim with the function.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "chars.h"
#include "sunShadow.h"

void
CPostEffects::ColourFilter_switch(RwRGBA rgb1, RwRGBA rgb2)
{
	DBGLOG_ENTER("ColourFilter_switch");

	// Arm the release-only Reset hook before any device Reset can happen this
	// frame (the game's Present path Resets on device loss).
	EnsureDeviceResetHook();

	// Null config guard: every gate below reads config-> fields directly; a
	// missing config must bail cleanly instead of faulting the postfx hook.
	if(!config){
		if(dbglog_throttle("cf_nocfg"))
			dbglog("[PostFX] ColourFilter_switch: config NULL - skipping postfx");
		return;
	}

	// Intro-flash fix (docs/reports/intro-flash-exec-postfx.md): once-per-frame
	// refresh of the sticky cutscene gate BEFORE any pass gate below (or in
	// any later hook) reads it - emits the bounded [CutsceneGate] edge/hold
	// receipts. Everything cutscene-sensitive gates on IsGameInMenuOrPaused()
	// / PostFxCutsceneActive(), which now hold through subscene gap frames.
	PostFxCutsceneGateUpdate();

	// Pipe-conjunction #4 — EVERY-FRAME re-derivation, before any gate below
	// reads config->pipeline (SSAO dispatch region above runs first in this
	// function but doesn't key on pipeline; the timecycle gate and the PBR
	// Modern-filter force further down do). This is the catch-all for pipe
	// writers with no reload hook of their own: pause-menu menu_inject
	// cycles (menu_inject.cpp:124 buildingPipe-only) and the legacy DebugMenu
	// vars (debugmenu_ui.cpp:169/:177, nil callbacks). Snapshot-cheap: only
	// acts when the pipes actually changed (the grade bool is not derived here).
	derivePipelineFromPipes(config);

	// Pipeline-source breadcrumb (lane-A, build-2 flip hunt): the reported
	// "pipeline=3 (Mobile)" <-> "pipeline=0" flip — note pipeline 0 is
	// PIPELINE_PBR (skygfx.h:178), NOT PS2 — is NOT two different variables:
	// there is no g_pipeline-style global anywhere in src; every postfx gate
	// (this log, the bypass cfGate, the PBR Modern force) reads the SAME
	// config->pipeline, which derivePipelineFromPipes rewrites EVERY FRAME
	// from the ground-truth pipes (buildingPipe/vehiclePipe). A flip with
	// filter=8 (MODERN, the rule-3 PBR lock at main.cpp:585) therefore means
	// SOMETHING IS WRITING THE PIPES at runtime (menu_inject buildingPipe
	// cycle, debug-menu pipelineOverride application
	// (debugmenu_ui.cpp:612-615), presets.cpp:117-118). postfx stays on the
	// EFFECTIVE value — the render callbacks key off the pipes, so reading
	// the derived pipeline is the only self-consistent choice. This line
	// logs all sources so the next test pins the writer.
	if(dbglog_throttle("cf_pipeline"))
		dbglog("[PostFX] CF-SRC: effective pipeline=%d override=%d bp=%d vp=%d colorFilter=%d ivGradeEnable=%d",
			config->pipeline, config->pipelineOverride, config->buildingPipe,
			config->vehiclePipe, config->colorFilter, (int)config->ivGradeEnable);

	// Log entry with full context for crash correlation
	if(dbglog_throttle("cf_switch"))
		dbglog("[PostFX] ColourFilter_switch: filter=%d pipeline=%d smaa=%d ssao=%d motionBlur=%d",
			config->colorFilter, config->pipeline, config->smaaEnable,
			config->ssaoEnable, config->motionBlurEnable);

	if(!CPostEffects::pRasterFrontBuffer){
		DBGLOG_BAIL("ColourFilter_switch", "pRasterFrontBuffer NULL");
		return;
	}

	// Trusted screen-size capture point (postfx entry — main camera is on the
	// screen here, see GetScreenSize above). Geometry-phase readers
	// (pipe-chain classify, IBL capture) size themselves from this cache
	// instead of a live read that can hit a transient non-screen raster.
	CaptureScreenSize(Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL);

	// [WhiteFrame] bounded probe: sample this frame at entry (the game's
	// frame) and at exit (our output) when the cadence gate allows. Cost is
	// two RT0 readbacks on a sampled frame and nothing otherwise; the actual
	// tonemap input sample is taken in ColourFilter_Modern on the same due
	// frames (FxPostWfTonemapInputSample).
	s_pfBloomMipsCreatedThisFrame = false;
	s_pfWfEntry.valid = false;
	s_pfWfTonemapIn.valid = false;
	// Intro-flash fix: per-frame invalidation of the SSAO output stamp. The
	// producer (DrawSSAO_Overhaul, postfx_ssao_overhaul.cpp) sets it only on
	// a validated same-frame composite; radiosity's AO gate refuses the
	// raster while it is false, so no consumer can ever read stale AO
	// (cutscene/menu skip, disabled, or failed validation).
	g_ssaoOutputFrameValid = false;
	bool wfDue = FxWhiteFrameDue();
	s_pfWfDueThisFrame = wfDue;
	// [WfStage] one-shot armed line + reset of this frame's stage buffer.
	FxPostWfStageArm();
	if(wfDue){
		// A frame that fills nothing (no Modern call) must report valid=0,
		// not the previous frame's snapshot.
		s_wfState.valid = false;
		FxPostWfSampleRT0(&s_pfWfEntry);
	}

	// Debug dump: log colorfilterVerts once, increment frame counter
	LogColorfilterVerts();
	g_postfxDumpFrame++;

	// Generate normal buffer from stereo disparity (before SSAO)
	if(!postfx_lf() && config->normalBufferEnable){
		PERF_SCOPE("NormalBuf");
		DrawNormalBufferToTexture();
	}

	// Velocity buffer: per-pixel motion vectors via depth reconstruction
	// Must run before SSAO so the velocity texture is available for temporal reprojection
	{
		PERF_SCOPE("Velocity");
		DrawVelocityBuffer();
	}

	// SSAO must run before color filter to read original scene
	{
		PERF_SCOPE("SSAO");
		// The old full-res ps20-era SSAO path is gone: everything runs through
		// the overhaul. Verified safe without temporal: the entry guard does
		// not test ssaoTemporalEnable, ping-pong history RTs are always
		// allocated + NULL-checked, and the history weight is validity-gated,
		// so a Temporal-off / Blur-0 config skips the blur loop and accumulates
		// no history. SSAO_Temporal is still required (shader load).
		if(!postfx_lf() && config->ssaoEnable && SSAO_Temporal){
			DrawSSAO_Overhaul();    // Quarter-res SSAO (+temporal, +bilateral blur)
		}else if(!postfx_lf() && config->ssaoEnable && dbglog_throttle("ssao_modern_missing")){
			// Never fall back to the removed path silently (AN2 #18).
			dbglog("[PostFX] SSAO disabled: modern SSAO shaders not loaded (SSAO_Temporal=%p)", SSAO_Temporal);
		}
	}

	// Copy current depth to prev-depth history AFTER SSAO has consumed
	// the previous frame's depth, so temporal reprojection (T5) works correctly.
	{
		PERF_SCOPE("CopyDepth");
		CopyDepthToPrev();
	}
	// Same for normals: SSAO (T7, s6) just consumed last frame's copy, so this
	// frame's normals can now become the history for the next frame.
	{
		PERF_SCOPE("CopyNormal");
		CopyNormalToPrev();
	}

	// 4-Pipe chain (after SSAO, uses normal buffer)
	if(config->pipeChainEnable && config->normalBufferEnable){
		PERF_SCOPE("PipeChain");
		DrawPipeChain();
	}

	{
		static bool keystate = false;
		if(GetAsyncKeyState(config->keys[0]) & 0x8000){
			if(!keystate){
				keystate = true;
				if(numConfigs){
					currentConfig = (currentConfig+1) % numConfigs;
					CMessages__AddMessageJumpQWithNumber("skygfx~1~.ini", 500, 0, currentConfig + 1, -1, -1, -1, -1, -1, false);
					setConfig();
				}
			}
		}else
			keystate = false;
	}

	{
		static bool keystate = false;
		if(GetAsyncKeyState(config->keys[1]) & 0x8000){
			if(!keystate){
				keystate = true;
				reloadAllInis();
			}
		}else
			keystate = false;
	}

	RwRGBA rgb1pc = rgb1;
	RwRGBA rgb2pc = rgb2;

	// PS2 to PC color space conversion
	// PS2 gamma ~1.5, PC gamma 2.2
	// PS2 uses MODULATE2X (doubles brightness)
	// PS2 alpha range: 0-128, PC: 0-255
	//
	// For color filter values (used with MODULATE2X):
	//   Scale by 0.34 (0.68 gamma * 0.5 mod2x)
	//
	// For sun/ambient/high-intensity values:
	//   Use softer curve to prevent banding
	//   Apply sqrt-based compression for high values
	static const float PS2_TO_PC_GAMMA = 0.68f;
	static const float MODULATE2X_COMPENSATION = 0.5f;
	static const float TOTAL_CORRECTION = PS2_TO_PC_GAMMA * MODULATE2X_COMPENSATION;

	// Soft compression for high-intensity values (sun, bright lights)
	// Prevents banding by compressing the upper range
	auto SoftCompress = [](uint8 val) -> uint8 {
		float f = val / 255.0f;
		// Apply sqrt-based compression for high values
		// This preserves detail in bright areas while preventing banding
		static const float SOFT_COMPRESS_THRESHOLD = 0.5f;
		static const float SQRT_COMPRESS_THRESHOLD = 0.7f;
		if(f > SQRT_COMPRESS_THRESHOLD){
			f = 0.5f + (f - 0.5f) * 0.7f; // Compress upper range
		}
		f *= PS2_TO_PC_GAMMA; // Apply gamma correction
		return (uint8)(f * 255.0f);
	};

	if(!postfx_lf() && (config->usePCTimecyc || config->pipeline == PIPELINE_PBR)){
		// PC timecycle - values already in PC space
		rgb1.alpha /= 2;
		rgb2.alpha /= 2;
	}else if(!postfx_lf()){
		// PS2 timecycle - convert to PC space
		// Use soft compression for color filter values
		rgb1.red = SoftCompress(rgb1.red);
		rgb1.green = SoftCompress(rgb1.green);
		rgb1.blue = SoftCompress(rgb1.blue);
		rgb2.red = SoftCompress(rgb2.red);
		rgb2.green = SoftCompress(rgb2.green);
		rgb2.blue = SoftCompress(rgb2.blue);

		// Apply MODULATE2X compensation
		rgb1.red = (uint8)(rgb1.red * MODULATE2X_COMPENSATION);
		rgb1.green = (uint8)(rgb1.green * MODULATE2X_COMPENSATION);
		rgb1.blue = (uint8)(rgb1.blue * MODULATE2X_COMPENSATION);
		rgb2.red = (uint8)(rgb2.red * MODULATE2X_COMPENSATION);
		rgb2.green = (uint8)(rgb2.green * MODULATE2X_COMPENSATION);
		rgb2.blue = (uint8)(rgb2.blue * MODULATE2X_COMPENSATION);

		// Clamp to prevent overflow
		rgb1.red = min(rgb1.red, (uint8)255);
		rgb1.green = min(rgb1.green, (uint8)255);
		rgb1.blue = min(rgb1.blue, (uint8)255);
		rgb2.red = min(rgb2.red, (uint8)255);
		rgb2.green = min(rgb2.green, (uint8)255);
		rgb2.blue = min(rgb2.blue, (uint8)255);

		// Convert alpha from PS2 range (0-128) to PC range (0-255)
		if(rgb1.alpha >= 128)
			rgb1.alpha = 255;
		else
			rgb1.alpha = (uint8)(rgb1.alpha * 2.0f);
		if(rgb2.alpha >= 128)
			rgb2.alpha = 255;
		else
			rgb2.alpha = (uint8)(rgb2.alpha * 2.0f);

		// Also fix PC variants
		rgb1pc.red = SoftCompress(rgb1pc.red);
		rgb1pc.green = SoftCompress(rgb1pc.green);
		rgb1pc.blue = SoftCompress(rgb1pc.blue);
		rgb2pc.red = SoftCompress(rgb2pc.red);
		rgb2pc.green = SoftCompress(rgb2pc.green);
		rgb2pc.blue = SoftCompress(rgb2pc.blue);

		rgb1pc.red = (uint8)(rgb1pc.red * MODULATE2X_COMPENSATION);
		rgb1pc.green = (uint8)(rgb1pc.green * MODULATE2X_COMPENSATION);
		rgb1pc.blue = (uint8)(rgb1pc.blue * MODULATE2X_COMPENSATION);
		rgb2pc.red = (uint8)(rgb2pc.red * MODULATE2X_COMPENSATION);
		rgb2pc.green = (uint8)(rgb2pc.green * MODULATE2X_COMPENSATION);
		rgb2pc.blue = (uint8)(rgb2pc.blue * MODULATE2X_COMPENSATION);

		rgb1pc.red = min(rgb1pc.red, (uint8)255);
		rgb1pc.green = min(rgb1pc.green, (uint8)255);
		rgb1pc.blue = min(rgb1pc.blue, (uint8)255);
		rgb2pc.red = min(rgb2pc.red, (uint8)255);
		rgb2pc.green = min(rgb2pc.green, (uint8)255);
		rgb2pc.blue = min(rgb2pc.blue, (uint8)255);

		if(rgb1pc.alpha >= 128)
			rgb1pc.alpha = 255;
		else
			rgb1pc.alpha = (uint8)(rgb1pc.alpha * 2.0f);
		if(rgb2pc.alpha >= 128)
			rgb2pc.alpha = 255;
		else
			rgb2pc.alpha = (uint8)(rgb2pc.alpha * 2.0f);
	}

	if(!postfx_lf()){
		rgb1.red *= config->rgb1Mult;
		rgb1.green *= config->rgb1Mult;
		rgb1.blue *= config->rgb1Mult;

		rgb2.red *= config->rgb2Mult;
		rgb2.green *= config->rgb2Mult;
		rgb2.blue *= config->rgb2Mult;
	}

	vcsblurrgb = rgb2;

	int colorFilter = config->colorFilter;

	// Front-buffer copy tracking window: from here to the end of this
	// function every camera-raster write must call UFB_MarkCameraDirty().
	UFB_BeginWindow();

	// M1 sun shadow composite (sunShadow.cpp): full-screen multiply of the
	// 4-tap PCF sun mask over the scene, fed by the quarter-res prepass depth
	// (g_ssaoDepthTex) and the sun map. Runs right after the scene draw and
	// before the colour filter / tonemap (and before bloom/shafts/DOF, so the
	// shadows are darkened in linear HDR before any of them read the frame).
	// Self-gating: disabled flag, NULL depth alias or no caster this frame all
	// return immediately without touching the device.
	SunShadow_Composite();
	UFB_MarkCameraDirty();

	// [BloomInfo] bounded receipt: before the FX group so cutscene frames
	// report state even when bloom/DOF/shafts are all off (config
	// postfxDumpDebug gate removed; was the reason every log had 0 lines).
	FxPostBloomInfoReceipt();

	// Pre-tonemap FX group (sun shafts -> DOF -> bloom), ported from expIV.
	// Runs on the current frame before the colour filter, in the linear HDR
	// space the PBR pipes emit. Each pass self-gates on its enable key and
	// shader handle (NULL when the shader pack is not embedded), so the group
	// is zero-cost at the shipped defaults (all three off).
	{
		bool fxGroupAny = !postfx_lf() && (config->sunShaftsEnable || config->dofEnable || config->bloomEnable);
		if(fxGroupAny){
			UpdateFrontBuffer();
			if(dbglog_throttle("pf_fxgroup"))
				dbglog("[PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: %d/%d/%d) in=cameraRT out=cameraRT",
					config->sunShaftsEnable, config->dofEnable, config->bloomEnable);
			DrawSunShafts();
			DrawDOF();
			{
				PERF_SCOPE("Bloom");
				DrawBloom();
			}
			UpdateFrontBuffer();
		}
	}

	// Debug toggle: bypass colour filter entirely
	if(!config->colorFilterEnable){
		if(dbglog_throttle("cf_switch"))
			dbglog("[PostFX] ColourFilter_switch BYPASSED (colorFilterEnable=0)");
		UpdateFrontBuffer();

		// Gamma ownership — the bypass skips the COLOUR FILTER, not the sRGB
		// encode (see s_tonemapIdentityGrade). Only routes through the Modern
		// tonemap when this frame WOULD have run it (filter resolves to
		// MODERN, or PBR forces it): pipelines whose filter never gamma-
		// encoded must not gain an encode here (double gamma).
		int cfGate = colorFilter;
		if(!postfx_lf() && config->pipeline == PIPELINE_PBR)
			cfGate = COLORFILTER_MODERN;
		if(cfGate == COLORFILTER_MODERN && tonemapPassPS){
			s_tonemapIdentityGrade = true;
			ColourFilter_Modern(rgb1, rgb2); // pass-1 tint skipped, tonemap runs
			s_tonemapIdentityGrade = false;
			FxPostWfStageSample("tonemap");	// [WfStage] bypass-path tonemap
			// Re-sync: ColourFilter_Modern leaves pRasterFrontBuffer at the
			// PRE-tonemap linear frame (the normal path re-syncs further down,
			// after the IVGrade/height-fog chain — the bypass returns here).
			// Without this, chars_drawSSSBlur and any later FB consumer would
			// read the un-gamma-encoded frame again.
			UpdateFrontBuffer();
		}

		// Lens passes (CA -> film grain) also run on the bypass path: the
		// bypass skips the COLOUR FILTER only, not the lens chain. Same
		// self-gating and front-buffer re-sync as the main path's group.
		{
			const bool caOn = (!postfx_lf() && config->caIntensity > 0.0f);
			const bool grainOn = (!postfx_lf() && config->grainEnable && config->grainIntensity > 0.0f);
			if(caOn || grainOn){
				// #6: sync once for the first pass; CA/Grain no longer do internal UFBs.
				UpdateFrontBuffer();
				if(caOn){
					DrawChromaticAberration();
					FxPostWfStageSample("ca");
					// Grain samples FB (s0); sync CA's camera output only when grain follows.
					if(grainOn)
						UpdateFrontBuffer();
				}
				if(grainOn){
					DrawFilmGrain();
					FxPostWfStageSample("grain");
				}
				// No trailing UFB: downstream syncs on demand; coalescing covers the rest (#6).
			}
		}

		// SSS still runs even when colour filter is bypassed - it's independent.
		// Sync FB for SSS input (lens group no longer does a trailing UFB, #6).
		UpdateFrontBuffer();
		chars_drawSSSBlur();
		FxPostWfStageSample("sss");
		UFB_MarkCameraDirty(); // SSS blur writes the camera raster
		// Keep the per-frame report alive during bypass windows: this early
		// return used to skip postfxReportSummary (below), so the report went
		// silent exactly when the filter was bypassed — the "PostFX-REPORT
		// stops while rendering continues" symptom. NOTE: the
		// colorFilterEnable flag itself is owned by main.cpp (two call sites
		// alternate it) — reported to orchestrator, NOT fixed here.
		postfxReportFrame++;
		postfxReportSummary();
		if(wfDue)
			FxPostWfReceiptExit();
		UFB_EndWindow();
		return;
	}

	// PBR pipeline always uses Modern colour filter (Hable filmic tonemap in PostFX)
	if(!postfx_lf() && config->pipeline == PIPELINE_PBR)
		colorFilter = COLORFILTER_MODERN;

	// VCS trails isn't compatible with PC/PS2 color filter, falls off to VCS color filter
	if (!postfx_lf() && config->vcsTrails) {
		if (colorFilter == COLORFILTER_PC || colorFilter == COLORFILTER_PS2) {
			colorFilter = COLORFILTER_VCS;
		}
	}

	if(dbglog_throttle( "cf_switch"))
		dbglog("[PostFX] ColourFilter_switch filter=%d pipeline=%d rgb1=(%d,%d,%d,%d) rgb2=(%d,%d,%d,%d) pRasterFrontBuffer=%p",
			colorFilter, config->pipeline,
			rgb1.red, rgb1.green, rgb1.blue, rgb1.alpha,
			rgb2.red, rgb2.green, rgb2.blue, rgb2.alpha,
			CPostEffects::pRasterFrontBuffer);

	// Dispatch through the descriptor table (single source of truth for the
	// per-variant call). Unknown/dirty ids keep the old safe fallback: NEVER
	// abort the postfx chain - the pre-table `return` here skipped IVGrade,
	// motion blur, height fog, god rays, the final front-buffer sync and the
	// SSS blur, so we fall through to the same path as NONE/PC.
	ColourFilterCtx cfCtx = { rgb1, rgb2, rgb1pc, rgb2pc };
	const ColourFilterDesc *cfDesc = FindColourFilterDesc(colorFilter);
	if(postfx_lf()){
		cfPassVanillaPC(cfCtx);
	}else if(cfDesc){
		cfDesc->pass(cfCtx);
	}else{
		if(dbglog_throttle("cf_unknown"))
			dbglog("[PostFX] ColourFilter_switch: unknown filter=%d, falling back to PC", colorFilter);
		cfPassVanillaPC(cfCtx);
	}
	FxPostWfStageSample("tonemap");

	// One-line dispatch receipt + descriptor-table self-check under
	// postfxDumpDebug: the same id -> same name/ps/pass the table resolved.
	if(config && config->postfxDumpDebug){
		static bool s_descChecked = false, s_descOK = true;
		if(!s_descChecked){
			s_descChecked = true;
			s_descOK = ColourFilterDescTableOK();
			if(!s_descOK)
				dbglog("[FilterDispatch] DESCRIPTOR TABLE INVALID (%d entries)", (int)s_colourFilterDescCount);
		}
		dbglog("[FilterDispatch] id=%d name=%s ps=%s entries=%d table=%s",
			colorFilter, cfDesc ? cfDesc->name : "<unknown>",
			cfDesc ? cfDesc->psName : "fallback:PC",
			(int)s_colourFilterDescCount, s_descOK ? "ok" : "INVALID");
	}

	// Non-Modern colour filters render into the camera raster here (the
	// Modern path bumps per pass: grading and tonemap). A missing bump would
	// show a stale frame downstream; a redundant one only costs one copy.
	if(colorFilter != COLORFILTER_MODERN)
		UFB_MarkCameraDirty();

	// Post-tonemap lens passes (CA -> film grain), ported from expIV. They run
	// on the graded/tonemapped frame straight out of the dispatch above, before
	// the IV grade / motion blur / atmosphere tail. Entry sync: the Modern
	// path leaves pRasterFrontBuffer at the pre-tonemap graded frame, so
	// re-sync the camera raster here. Each pass self-gates on its config key
	// and shader handle (NULL when the shader pack is not embedded) and the
	// group re-syncs the front buffer on exit.
	{
		const bool caOn = (!postfx_lf() && config->caIntensity > 0.0f);
		const bool grainOn = (!postfx_lf() && config->grainEnable && config->grainIntensity > 0.0f);
		if(caOn || grainOn){
			// #6: sync once for the first pass; CA/Grain no longer do internal UFBs.
			UpdateFrontBuffer();
			if(dbglog_throttle("pf_lens"))
				dbglog("[PF] Lens group in: CA(int=%.3f) Grain(int=%.3f) in=cameraRT out=cameraRT",
					config->caIntensity, config->grainIntensity);
			if(caOn){
				DrawChromaticAberration();
				FxPostWfStageSample("ca");
				// Grain samples FB (s0); sync CA's camera output only when grain follows.
				if(grainOn)
					UpdateFrontBuffer();
			}
			if(grainOn){
				DrawFilmGrain();
				FxPostWfStageSample("grain");
			}
			// No trailing UFB: IVGrade/final syncs on demand; coalescing covers the rest (#6).
		}
	}

	// Per-frame summary report (one compact line per frame)
	postfxReportFrame++;
	postfxReportSummary();

	// IV grade: runs on the freshly graded/tonemapped frame, before
	// motion blur / height fog / god rays. Gated by the ordinary grade bool
	// (config->ivGradeEnable) and the iv* sliders
	// (exposure/desaturation/gamma/vignette/
	// bloom) as live shader constants, gated per stage by ivGradeMask. The
	// EFFECTIVE filter id is passed so the grade can see whether the Modern
	// tonemap already ran this frame (single-tonemap precedence).
	{
		PERF_SCOPE("IVGrade");
		DrawIVGrade(colorFilter);
		FxPostWfStageSample("ivgrade");
	}

	// Motion blur: after colour filter + SMAA, before final front buffer sync
	{
		PERF_SCOPE("MotionBlur");
		if(!postfx_lf()){
			DrawMotionBlur();
			FxPostWfStageSample("motionblur");
		}
	}

	// Atmospheric effects: after colour filter + motion blur, before front buffer sync
	{
		PERF_SCOPE("HeightFog");
		if(!postfx_lf()){
			DrawHeightFog();
			FxPostWfStageSample("heightfog");
		}
	}
	{
		PERF_SCOPE("GodRays");
		if(!postfx_lf()){
			DrawGodRays();
			FxPostWfStageSample("godrays");
		}
	}

	UpdateFrontBuffer();
	FxPostWfStageSample("ufb");
	// SSS post-process blur: runs after colour filter
	// Reads from pRasterFrontBuffer (colour-filtered scene), writes to camera raster.
	chars_drawSSSBlur();
	FxPostWfStageSample("sss");
	UFB_MarkCameraDirty(); // SSS blur writes the camera raster

	if(dbglog_throttle("cf_done"))
		dbglog("ColourFilter_switch: done (filter=%d)", colorFilter);

	// Debug dump: final image after all post-processing
	DumpCurrentRT("after_filter");

	//static int doramp = 0;
	//{
	//	static bool keystate = false;
	//	if(GetAsyncKeyState(VK_F4) & 0x8000){
	//		if(!keystate){
	//			doramp = !doramp;
	//			keystate = true;
	//		}
	//	}else
	//		keystate = false;
	//}
	//if(doramp)
	//	renderRamp();

	if(wfDue)
		FxPostWfReceiptExit();
	UFB_EndWindow();
}
