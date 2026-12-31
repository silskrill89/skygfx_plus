#pragma once
// =============================================================================
// postfx_receipts.h - diagnostic receipts / probes split out of postfx.cpp.
//
// Owns the debug-only measurement surface of PostFX: BMP dumps, RT0 luma
// probes, the shadow-luma receipt, the [WhiteFrame] / [BloomInfo] sampling and
// receipts, and the per-frame summary report. Every entry point self-gates on
// postfxDumpDebug (or a cadence/throttle) and none changes render state.
//
// Split notes (pure code move out of postfx.cpp - no behaviour change):
//   * SEH blocks, POD-only locals, guard flags and every early-out are
//     byte-identical to the original definitions; only the linkage of the
//     symbols listed here changed (file-static -> shared with postfx.cpp).
//   * The shared postfx plumbing in the "seam" section below still LIVES in
//     postfx.cpp. It is declared here so the receipts TU calls the same
//     instances instead of growing duplicates; postfx.cpp keeps the
//     definitions and all of its own call sites unchanged.
// =============================================================================

#include <d3d9.h>
#include <rwcore.h>

// ---- seam: shared postfx plumbing consumed by the receipts -----------------
// (definitions stay in postfx.cpp)
bool IsGameInMenuOrPaused();
extern void *overrideIm2dPixelShader;
extern RwIm2DVertex *colorfilterVerts;

// ---- receipt state shared with postfx.cpp ----------------------------------
// --- [WhiteFrame] receipt state ---------------------------------------------
// Snapshot of the last ColourFilter_Modern upload, consumed by the bounded
// white-frame probe at the PostFX exits. Written
// and read on the render thread within the same frame, so no locking is
// needed; the fields are display-only and never feed rendering decisions.
// valid is false until the tonemap block actually ran (e.g. the bypass with
// tonemapPassPS NULL fills nothing and the probe prints zeros).
struct FxWhiteFrameState {
	bool  valid;
	int   lutOp;          // tonemap operator actually drawn (0 = Hable filmic)
	float exposure, toe, sceneLuma, autoFlag;
	float baseExposure, sceneExposure, carcolsAdapt, sunDampen, garageDampen;
	float minExp, maxExp, key, blackLift;
	float gradeR, gradeG, gradeB, tintLuma, tintBrightness;
	bool  gradeSkipped;        // pass 1 skipped (colorFilterEnable=0 bypass)
	int   rgba1[4], rgba2[4];   // colour filter constants as passed in
};
extern FxWhiteFrameState s_wfState;
extern int g_postfxDumpFrame;      // incremented once per ColourFilter_switch
extern unsigned int postfxReportFrame;

// ---- entry points used by postfx.cpp / other TUs ---------------------------
void DumpCurrentRT(const char *tag);
void LogColorfilterVerts(void);
void postfxReportSummary(void);
bool FxWhiteFrameDue(void);
void PostFX_ProbeCameraRaster(const char *tag);
void PostFX_ShadowLumaReceipt(const char *tag);
