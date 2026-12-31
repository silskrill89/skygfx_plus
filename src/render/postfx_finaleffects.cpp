// =============================================================================
// postfx_finaleffects.cpp - CPostEffects::DrawFinalEffects (post-FX final
// frame slot: SMAA/FXAA3, ImGui debug menu, YCbCr filter, overlays, UFB
// window end), split out of postfx.cpp (plan step "finaleffects").
//
// Pure code move out of postfx.cpp - no behaviour change: the moved definition
// and its two file-scope static matrices (RGB2YUV, YUV2RGB) are byte-identical
// to the original (plus this header). Linkage edits: none - DrawFinalEffects is
// already an external member (declared in skygfx.h); RGB2YUV/YUV2RGB stay
// file-static in this TU. The TU exports no new seam symbol.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "forwardplus.h"

static RwMatrix RGB2YUV = {
	{  0.299f,	-0.168736f,	 0.500f }, 0,
	{  0.587f,	-0.331264f,	-0.418688f }, 0,
	{  0.114f,	 0.500f,	-0.081312f }, 0,
	{  0.000f,	 0.000f,	 0.000f }, 0,
};

static RwMatrix YUV2RGB = {
	{  1.000f,	 1.000f,	 1.000f }, 0,
	{  0.000f,	-0.344136f,	 1.772f }, 0,
	{  1.402f,	-0.714136f,	 0.000f }, 0,
	{  0.000f,	 0.000f,	 0.000f }, 0,
};

// NaN/+-inf filter for the YCbCr matrix coefficients: a non-finite config
// value would put NaN into the grading constants and black out the frame.
static inline float
feFiniteOr(float v, float fallback)
{
	if(!(v >= -3.402823466e+38F && v <= 3.402823466e+38F))
		return fallback;
	return v;
}

void
CPostEffects::DrawFinalEffects(void)
{
	// Front-buffer copy tracking window (see UFB_BeginWindow): the HUD has
	// been drawn into the camera raster since the last postfx window, so the
	// first copy here must always run.
	UFB_BeginWindow();

	// SMAA: pure D3D9 RT switching — safe regardless of camera Begin/EndUpdate state.
	// Runs before ImGui so the debug menu stays on top (test requires menu open).
	// No front-buffer sync here: DrawSMAA never samples pRasterFrontBuffer (it
	// only NULL-guards it) — its scene source is the camera-sized copy taken
	// from the camera raster, so the copy + camera flip would be pure waste.
	if(!postfx_lf() && config && config->smaaEnable){
		if(SMAA_Edge){
			if(dbglog_throttle("smaa_entry"))
				dbglog("[SMAA] DrawFinalEffects: entering SMAA (Edge=%p Temporal=%p)", SMAA_Edge, SMAA_Temporal);
			// PERF: aggregate SMAA (edge/blend/neighbor/temporal + copies) in
			// one scope; per-pass scopes would cost four aggregation slots.
			{
				PERF_SCOPE("SMAA");
				DrawSMAA();
			}
			UFB_MarkCameraDirty(); // SMAA composites back into the camera raster
		}else if(dbglog_throttle("smaa_noedge")){
			// Silent-skip receipt: with the shader NULL this gate used to drop
			// the whole SMAA slot without a log, so an enabled toggle looked
			// like it did nothing (the same failure mode as a silent latch).
			dbglog("[SMAA] SKIP: smaaEnable=1 but SMAA_Edge is NULL (shader resource failed to load)");
		}
	}

	// FXAA3 (W7-3): same late AA slot as SMAA. Never together with SMAA -
	// DrawFXAA3 self-gates and, when both are enabled, SMAA (above) wins and
	// DrawFXAA3 logs the suppression exactly once.
	if(!postfx_lf() && config && config->fxaaEnable){
		if(dbglog_throttle("pf_fxaa"))
			dbglog("[PF] FXAA3 slot: fxaaEnable=%d smaaWins=%d (DrawFXAA3 self-gates)",
				config->fxaaEnable, (int)(config->smaaEnable && SMAA_Edge ? 1 : 0));
		DrawFXAA3();
	}

	// ImGui debug menu: always render last (on top of everything)
	{
		IDirect3DDevice9 *dev = d3d9device;
		if(dev && config && config->debugMenuOpen)
			DrawUnifiedDebugMenu(dev);
	}

	// YCbCr filter (only when enabled)
	if(m_bYCbCrFilter){
		if(!CPostEffects::pRasterFrontBuffer || !gradingPS){
			// Missing source or shader: a NULL override would fall through to
			// the Im2D fixed-function path with zero vertex colour (black quad)
			// and a NULL front buffer would sample an unbound stage 0.
			if(dbglog_throttle("ycbcr_skip"))
				dbglog("[PostFX] YCbCr filter SKIP: pRasterFrontBuffer=%p gradingPS=%p",
					CPostEffects::pRasterFrontBuffer, gradingPS);
		}else{
			UpdateFrontBuffer();

			// Snapshot every rw state this pass writes (filter, fog, ztest, zwrite,
			// texture raster, vertex alpha) and restore it exactly on exit. The old
			// code pushed hardcoded literals it never saved, so any differing
			// caller state leaked past DrawFinalEffects into the next frame.
			// Deliberately NOT the ImmediateModeRenderStates idiom: its Set() also
			// changes the blend states during the draw, which this pass never did.
			// Pre-seeded (never bare): a failed Get leaves the out-param untouched.
			RwUInt32 savedFilter = rwFILTERLINEAR, savedFog = TRUE, savedZTest = TRUE,
			         savedZWrite = TRUE, savedVtxAlpha = TRUE;
			RwRaster *savedTexRaster = NULL;
			RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &savedFilter);
			RwRenderStateGet(rwRENDERSTATEFOGENABLE, &savedFog);
			RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &savedZTest);
			RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &savedZWrite);
			RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &savedTexRaster);
			RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha);

			// Scissor save + disable: a leaked scissor rect would clip the
			// full-screen filter. Raw capture/restore, pre-seeded.
			IDirect3DDevice9 *cfDev = d3d9device;
			DWORD oldScissorEnable = FALSE;
			RECT oldScissorRect;
			bool haveScissorEnable = false, haveScissorRect = false;
			if(cfDev){
				haveScissorEnable = SUCCEEDED(cfDev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable));
				haveScissorRect = SUCCEEDED(cfDev->GetScissorRect(&oldScissorRect));
				cfDev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			}

			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			// Stage-0 bind doctrine: commit NULL through the rw driver cache
			// before requesting the front buffer (UpdateFrontBuffer is a raw
			// stage-0 clear site; a stale applied[] entry would turn this set
			// into a value no-op sampling an unbound stage 0).
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			_rwD3D9RenderStateFlushCache();
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

			// Finite guard on the configured YCbCr matrix coefficients: a NaN
			// constant would poison the grading output for the frame.
			float lumaScale  = feFiniteOr(m_lumaScale, 219.0f/255.0f);
			float lumaOffset = feFiniteOr(m_lumaOffset, 16.0f/255.0f);
			float cbScale    = feFiniteOr(m_cbScale, 1.23f);
			float cbOffset   = feFiniteOr(m_cbOffset, 0.0f);
			float crScale    = feFiniteOr(m_crScale, 1.23f);
			float crOffset   = feFiniteOr(m_crOffset, 0.0f);

			RwMatrix m = RGB2YUV;

			RwMatrix m2;
			m2.right.x = lumaScale;
			m2.up.x = 0.0f;
			m2.at.x = 0.0f;
			m2.pos.x = lumaOffset;
			m2.right.y = 0.0f;
			m2.up.y = cbScale;
			m2.at.y = 0.0f;
			m2.pos.y = cbOffset;
			m2.right.z = 0.0f;
			m2.up.z = 0.0f;
			m2.at.z = crScale;
			m2.pos.z = crOffset;

			RwMatrixOptimize(&m2, nil);

			RwMatrixTransform(&m, &m2, rwCOMBINEPOSTCONCAT);
			RwMatrixTransform(&m, &YUV2RGB, rwCOMBINEPOSTCONCAT);
			Grade red, green, blue;
			red.r = m.right.x;
			red.g = m.up.x;
			red.b = m.at.x;
			red.a = m.pos.x;
			green.r = m.right.y;
			green.g = m.up.y;
			green.b = m.at.y;
			green.a = m.pos.y;
			blue.r = m.right.z;
			blue.g = m.up.z;
			blue.b = m.at.z;
			blue.a = m.pos.z;

			RwD3D9SetPixelShaderConstant(0, &red, 1);
			RwD3D9SetPixelShaderConstant(1, &green, 1);
			RwD3D9SetPixelShaderConstant(2, &blue, 1);

			float tonemapP[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(5, tonemapP, 1);

			// SEH-guarded choke-point: contained fault, override reset on all exits.
			guardedIm2DRender(gradingPS, rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6, "ycbcr");
			UFB_MarkCameraDirty(); // YCbCr filter rendered into the camera raster

			// Restore exactly what was saved at entry (all six states this pass set).
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)savedFilter);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)savedFog);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)savedZTest);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)savedZWrite);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)savedTexRaster);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)savedVtxAlpha);
			if(cfDev){
				if(haveScissorRect)
					cfDev->SetScissorRect(&oldScissorRect);
				if(haveScissorEnable)
					cfDev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
			}

			// #6: no trailing UFB - no downstream FB reader this frame; next frame's
			// UFB window bumps gen so the first needed copy will run.
		}
	}

	// F9/FPS correlation readout: screen-final slot, after the whole PostFX
	// chain (colour filter, tonemap, SMAA, YCbCr) so it is never filtered,
	// and before UFB_EndWindow. Self-gated: null device, INI latch, F9 edge
	// toggle, and menu-open suppression (the menu frame already carries it).
	DebugOverlayDraw(d3d9device);

	// Forward+ cluster/tile debug overlay: POST-RENDER slot (after the scene,
	// before the next frame's cull). Self-gated inside on forwardPlusDebug
	// (g_fpDbgView) and forwardPlusEnable; one if here keeps it cheap when off.
	if(config && config->forwardPlusDebug)
		ForwardPlus_DrawClusterDebug();

	// SMAA runs at top of DrawFinalEffects (before ImGui) via D3D9 SetRenderTarget.

	UFB_EndWindow();

	// Frame boundary (DrawFinalEffects exit): last lineage site of the frame,
	// re-pin the canonical three-layer baseline after every postfx pass above.
	if(config && config->stateBaselineEnable)
		pipeApplyWorldBaseline("[Final]");
}
