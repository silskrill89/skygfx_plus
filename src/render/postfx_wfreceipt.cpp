// =============================================================================
// postfx_wfreceipt.cpp - [WhiteFrame] / [BloomInfo] bounded receipts split out
// of postfx.cpp: FxPostWfSampleRT0 (SEH RT0 luma histogram readback),
// FxPostEntryFrameIsWhite, FxPostWfTonemapInputSample, FxPostWfReceiptExit and
// FxPostBloomInfoReceipt with their sample state.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original. Header moves: struct FxPostWfSample ->
// postfx_internal.h. Linkage edits in this step: `static` stripped from
// s_pfWfEntry, s_pfWfTonemapIn, s_pfWfDueThisFrame, FxPostWfSampleRT0,
// FxPostEntryFrameIsWhite, FxPostWfTonemapInputSample, FxPostWfReceiptExit and
// FxPostBloomInfoReceipt (declared in postfx_internal.h);
// s_pfBloomMipsCreatedThisFrame was already external (newfx step).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_internal.h"

// ============================================================
// [WhiteFrame] / [BloomInfo] bounded receipts (postfx.cpp)
// ============================================================
// The [WhiteFrame] receipt used to print `in p99=-1.000` on every white
// event: its pre-sample was tied to RWSRCGLOBAL(renderFrame) at PostFX entry,
// and renderFrame advances mid-call (log 2026-12-23_020418: ColourFilter_switch
// entry FRAME 30878 -> exit [WhiteFrame] FRAME 30884), so the same-call check
// failed and the pre value was reported as invalid. Even when it matched, the
// entry RT0 is not the tonemap input: SSAO/DOF/bloom run in between.
// The sample below is taken at the ACTUAL tonemap draw (immediately before
// TonemapPass/TonemapLUT reads pRasterFrontBuffer), on RT0 at that moment,
// with the same 64x64 histogram idiom. It is bounded by the existing
// FxWhiteFrameDue cadence (one extra readback every 8 cutscene / 30 normal
// frames, only on due frames). Every existing guard (SEH body, POD locals,
// postfxDumpDebug on [BloomInfo] - see note there, throttle, p99 > 0.98
// emit gate, null checks) is kept. [BloomInfo] additionally reports why the
// deployed logs were empty: it was behind postfxDumpDebug, which was 0 in
// every logged run (no [Receipt]/[Probe]/[Dump] after_filter lines), while
// [WhiteFrame] has no such gate.
//
// bloomMipsCreated is set by FxEnsureBloomRTs when it recreates the pyramid
// this call; bloomMipMax is the max channel value sampled from the live
// bloom mips when a [WhiteFrame] line is actually emitted (sentinel -1 when
// no bloom RT/readback exists). Both are printed in the same line.



FxPostWfSample s_pfWfEntry = { 1.0f, 0.0f, 0.0f, false };
FxPostWfSample s_pfWfTonemapIn = { 1.0f, 0.0f, 0.0f, false };
bool s_pfWfDueThisFrame = false;
bool s_pfBloomMipsCreatedThisFrame = false;

// SEH-guarded RT0 luma readback into histogram statistics (same bounded
// 64x64 grid / 64 bins as postfx_receipts.cpp's helper). POD-only body
// (C2712-safe); never logs and never changes render state.
void FxPostWfSampleRT0(FxPostWfSample *out)
{
	if(!out)
		return;
	out->p99 = 1.0f; out->mean = 0.0f; out->clipPct = 0.0f; out->valid = false;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	DWORD hist[FX_PFW_WF_BINS];
	for(int i = 0; i < FX_PFW_WF_BINS; i++)
		hist[i] = 0;
	DWORD w = 0, h = 0;
	IDirect3DSurface9 *volatile rt = NULL;
	IDirect3DSurface9 *volatile sys = NULL;
	volatile HRESULT hr = E_FAIL;
	volatile bool locked = false;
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
		for(int gy = 0; gy < FX_PFW_WF_GRID; gy++){
			int y = (int)((size_t)gy * (h - 1) / (FX_PFW_WF_GRID - 1));
			const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
			for(int gx = 0; gx < FX_PFW_WF_GRID; gx++){
				int x = (int)((size_t)gx * (w - 1) / (FX_PFW_WF_GRID - 1));
				float b = row[x * 4 + 0] / 255.0f;
				float g = row[x * 4 + 1] / 255.0f;
				float r = row[x * 4 + 2] / 255.0f;
				float l = 0.299f * r + 0.587f * g + 0.114f * b;
				int bin = (int)(l * (FX_PFW_WF_BINS - 1) + 0.5f);
				if(bin < 0) bin = 0;
				if(bin >= FX_PFW_WF_BINS) bin = FX_PFW_WF_BINS - 1;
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
	if(!sampled)
		return;

	const DWORD total = FX_PFW_WF_GRID * FX_PFW_WF_GRID;
	DWORD cum = 0;
	float p99 = 1.0f, mean = 0.0f;
	for(int i = FX_PFW_WF_BINS - 1; i >= 0; i--){
		float binCentre = ((float)i + 0.5f) / (float)FX_PFW_WF_BINS;
		mean += binCentre * (float)hist[i];
		cum += hist[i];
		if(p99 >= 1.0f && cum >= total / 100)
			p99 = binCentre;
	}
	out->p99 = p99;
	out->mean = mean / (float)total;
	out->clipPct = 100.0f * (float)hist[FX_PFW_WF_BINS - 1] / (float)total;
	out->valid = true;
}


// True when THIS call's PostFX-entry sample exists and the pre-bloom frame is
// fully white: p99 > 0.98 (the [WhiteFrame] contract) and mean > 0.70. The
// entry sample is reset at every ColourFilter_switch entry, so it is always
// the same call's sample (renderFrame itself drifts mid-call and cannot be
// used as the identity).
bool FxPostEntryFrameIsWhite(void)
{
	return s_pfWfEntry.valid &&
		s_pfWfEntry.p99 > 0.98f && s_pfWfEntry.mean > 0.70f;
}

// Sample the ACTUAL tonemap input RT (RT0 holds the graded camera raster =
// the content of pRasterFrontBuffer that TonemapPass consumes) right before
// the tonemap draw. Bounded to the existing FxWhiteFrameDue cadence.
void FxPostWfTonemapInputSample(void)
{
	if(!s_pfWfDueThisFrame)
		return;
	// Debug-only readback: entry sample (bloom white clamp) stays active.
	if(!config || config->postfxDumpDebug == 0)
		return;
	FxPostWfSampleRT0(&s_pfWfTonemapIn);
}

// ============================================================
// [WfStage] per-stage whiteout bisect receipts
// ============================================================
// Buffers one RT0 sample per postfx stage in ColourFilter_switch (only on the
// existing FxWhiteFrameDue cadence; zero readbacks on non-due frames) and
// emits them at the exit receipt only when the exit sample looks white
// (p99 > 0.98 || mean > 0.25). Bounded: at most FX_PFW_WF_STAGE_MAX stage
// lines per session + dbglog_throttle("wfstage") per emission wave. Diagnostic
// only: no render state touched, no behaviour change.
struct FxPostWfStageRec {
	const char *name;
	FxPostWfSample s;
};
static FxPostWfStageRec s_wfStages[FX_PFW_WF_STAGE_SLOTS];
static int s_wfStageCount = 0;
static int s_wfStageEmitted = 0;
static bool s_wfStageArmedLogged = false;
// First stage whose own output already reads white (p99>0.98 || mean>0.25) —
// the pass the [WhiteFrame] exit receipt names.
static const char *s_wfFirstWhiteStage = NULL;
static bool s_wfFirstWhiteLogged = false;

// Called at every ColourFilter_switch entry: clears this frame's stage buffer
// and logs the one-shot `[WfStage] armed` line.
void FxPostWfStageArm(void)
{
	s_wfStageCount = 0;
	if(s_wfStageArmedLogged)
		return;
	s_wfStageArmedLogged = true;
	dbglog("[WfStage] armed stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss max=%d gate=white(p99>0.98||mean>0.25)",
		FX_PFW_WF_STAGE_MAX);
}

// Record one stage sample. No-op unless this frame is a wfDue frame and the
// session emission budget is not yet exhausted.
void FxPostWfStageSample(const char *stage)
{
	if(!stage)
		return;
	if(!s_pfWfDueThisFrame)
		return;
	// Debug-only: stage readbacks are expensive full-res GetRenderTargetData.
	if(!config || config->postfxDumpDebug == 0)
		return;
	if(s_wfStageEmitted >= FX_PFW_WF_STAGE_MAX)
		return;
	if(s_wfStageCount >= FX_PFW_WF_STAGE_SLOTS)
		return;
	FxPostWfStageRec *r = &s_wfStages[s_wfStageCount];
	r->name = stage;
	FxPostWfSampleRT0(&r->s);
	// Track the FIRST stage whose own output already reads white — names the
	// pass that created the white frame, keeping guards/legacyFaithful intact.
	if(!s_wfFirstWhiteStage && r->s.valid &&
	   (r->s.p99 > 0.98f || r->s.mean > 0.25f))
		s_wfFirstWhiteStage = stage;
	s_wfStageCount++;
}

// Emit the buffered stage lines when the exit sample looks white.
static void FxPostWfStageEmit(const FxPostWfSample *exitS)
{
	if(!exitS || !exitS->valid)
		return;
	if(!(exitS->p99 > 0.98f || exitS->mean > 0.25f))
		return;
	if(s_wfStageEmitted >= FX_PFW_WF_STAGE_MAX)
		return;
	if(s_wfStageCount <= 0)
		return;
	if(!dbglog_throttle("wfstage"))
		return;
	for(int i = 0; i < s_wfStageCount; i++){
		if(s_wfStageEmitted >= FX_PFW_WF_STAGE_MAX)
			break;
		if(!s_wfStages[i].name)
			continue;
		const FxPostWfSample &st = s_wfStages[i].s;
		dbglog("[WfStage] stage=%s p99=%.3f mean=%.3f clip=%.1f%% valid=%d",
			s_wfStages[i].name, st.p99, st.mean, st.clipPct, st.valid ? 1 : 0);
		s_wfStageEmitted++;
	}
	// Name the pass that first made the exit frame white.
	if(!s_wfFirstWhiteLogged && s_wfFirstWhiteStage){
		s_wfFirstWhiteLogged = true;
		if(dbglog_throttle("wfstage_firstwhite"))
			dbglog("[WfStageFirst] first=%s (exit p99=%.3f mean=%.3f)",
				s_wfFirstWhiteStage, exitS->p99, exitS->mean);
	}
	s_wfStageCount = 0;
}

// Exit receipt: same contract/guards as FxWhiteFrameReceipt(false) (exit RT0
// p99 > 0.98, "whiteframe" throttle) plus the real tonemap-input histogram,
// bloomMipsCreated flag and bloomMipMax, all in the same line.
void FxPostWfReceiptExit(void)
{
	// Debug-only readback + [WhiteFrame] text path. Entry sample (bloom clamp)
	// is taken separately in the colourfilter switch and remains active.
	if(!config || config->postfxDumpDebug == 0)
		return;
	FxPostWfSample s;
	FxPostWfSampleRT0(&s);
	if(!s.valid)
		return;
	FxPostWfStageEmit(&s);
	if(s.p99 <= 0.98f)
		return;
	if(!dbglog_throttle("whiteframe"))
		return;
	const FxWhiteFrameState &st = s_wfState;
	const bool inValid = s_pfWfTonemapIn.valid;
	const float inP99  = inValid ? s_pfWfTonemapIn.p99    : -1.0f;
	const float inMean = inValid ? s_pfWfTonemapIn.mean   : -1.0f;
	const float inClip = inValid ? s_pfWfTonemapIn.clipPct : -1.0f;
	const char *src = (inValid && s_pfWfTonemapIn.p99 > 0.98f) ? "both" : "mod";
	const int bloomMipsCreated = s_pfBloomMipsCreatedThisFrame ? 1 : 0;
	const float bloomMipMax = FxPostBloomMipMax();
	dbglog("[WhiteFrame] src=%s out p99=%.3f mean=%.3f clip=%.1f%% in p99=%.3f mean=%.3f clip=%.1f%% inValid=%d bloomMipsCreated=%d bloomMipMax=%.3f | tonemap valid=%d lut=%d exp=%.3f toe=%.3f sceneLuma=%.3f auto=%.0f baseExp=%.3f sceneExp=%.3f carcols=%.3f sun=%.3f garage=%.3f minE=%.3f maxE=%.3f key=%.2f bl=%.4f | cf rgba1=(%d,%d,%d,%d) rgba2=(%d,%d,%d,%d) grade=(%.3f,%.3f,%.3f) tintLuma=%.3f tintBright=%.3f | passes p1[shafts=%d dof=%d bloom=%d] p2[cf=%d gradeDrawn=%d] p3[tonemap=%d lut=%d] p4[ca=%.2f grain=%d/%.2f] p5[ivGradeEnable=%d hfog=%d god=%d] ssao=%d smaa=%d fxaa=%d pipe=%d mb=%d cutscene=%d menu=%d",
		src, s.p99, s.mean, s.clipPct, inP99, inMean, inClip, inValid ? 1 : 0,
		bloomMipsCreated, bloomMipMax,
		(int)st.valid, st.lutOp, st.exposure, st.toe, st.sceneLuma, st.autoFlag,
		st.baseExposure, st.sceneExposure, st.carcolsAdapt, st.sunDampen, st.garageDampen,
		st.minExp, st.maxExp, st.key, st.blackLift,
		st.rgba1[0], st.rgba1[1], st.rgba1[2], st.rgba1[3],
		st.rgba2[0], st.rgba2[1], st.rgba2[2], st.rgba2[3],
		st.gradeR, st.gradeG, st.gradeB, st.tintLuma, st.tintBrightness,
		config->sunShaftsEnable, config->dofEnable, config->bloomEnable,
		config->colorFilterEnable, st.gradeSkipped ? 0 : 1,
		(int)st.valid, st.lutOp,
		config->caIntensity, config->grainEnable, config->grainIntensity,
		(int)config->ivGradeEnable, config->heightFogEnable, config->godRaysEnable,
		config->ssaoEnable, config->smaaEnable, config->fxaaEnable,
		config->pipeChainEnable, config->motionBlurEnable,
		(int)CCutsceneMgr__ms_running, (int)CMenuManager__m_bMenuActive);
}

// [BloomInfo] receipt: cutscene-only, one line per dbglog throttle window.
// The postfxDumpDebug gate was the reason every deployed log had zero
// [BloomInfo] lines (postfxDumpDebug=0 in all logged runs; [WhiteFrame] has
// no such gate). The sample is still SEH-guarded and bounded by the throttle;
// cutscene gate + null checks stay.
void FxPostBloomInfoReceipt(void)
{
	if(!config)
		return;
	if(!CCutsceneMgr__ms_running)
		return;   // cutscene-only receipt
	if(!dbglog_throttle("bloominfo"))
		return;
	FxPostWfSample s;
	FxPostWfSampleRT0(&s);
	float threshold = (config->bloomThreshold > 0.0f) ? config->bloomThreshold : 1.0f;
	float intensity = (config->bloomIntensity > 0.0f) ? config->bloomIntensity : 0.8f;
	dbglog("[BloomInfo] cutscene=1 bloomEnabled=%d passRuns=%d threshold=%.2f intensity=%.2f quality=%d exp=%.3f sceneExp=%.3f preP99=%.3f preMean=%.3f preClip=%.1f%% preValid=%d",
		(int)config->bloomEnable,
		(int)(config->bloomEnable && !IsGameInMenuOrPaused()),
		threshold, intensity, (int)config->bloomQuality,
		s_wfState.exposure, s_wfState.sceneExposure,
		s.p99, s.mean, s.clipPct, (int)s.valid);
}
