// =============================================================================
// postfx_colourfilter_modern.cpp - modern colour-filter + tonemap pass split
// out of postfx.cpp: CPostEffects::ColourFilter_Modern (single function, >550
// lines; plan §7 waiver: one-function TU, stage-2 refactor is separate).
//
// Pure code move out of postfx.cpp - no behaviour change: the function body is
// byte-identical to the original (plus this header and the include list).
// Linkage edits: none - every symbol it calls is already external or declared
// in postfx_internal.h / postfx_receipts.h / postfx_temporal.h. The one
// function-local static (tonemapLogCounter) moves with the function.
// CPostEffects methods keep their class-member linkage (declared in skygfx.h).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"

// Stage-0 bind doctrine (same as RenderLumaPass / FxPassToRT / FxFramePass):
// commit NULL through the rw driver cache before requesting the raster. A
// preceding pass or UpdateFrontBuffer may have raw-cleared stage 0 while the
// applied[] cache still reports this same raster (pRasterFrontBuffer), which
// makes the FB set a value no-op: the pre-draw flush emits nothing and the
// shader samples an unbound stage 0 (white texel -> full-frame whiteout).
// NULL -> flush -> raster makes the pre-draw flush a real transition.
static void
cfModernBindStage0(RwRaster *ras)
{
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	_rwD3D9RenderStateFlushCache();
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)ras);
}

// NaN/+-inf filter: self-compare catches NaN, the magnitude bound catches both
// infinities. Returns fallback for any non-finite input; finite values are
// returned unchanged so the existing clamp rules keep their exact behaviour.
static inline float
cfFiniteOr(float v, float fallback)
{
	if(!(v >= -3.402823466e+38F && v <= 3.402823466e+38F))
		return fallback;
	return v;
}

// ---- Zone-based eye adaptation easing (interior / shelter <-> open) -------
// A currArea flip (interior enex) or a CCullZones::PlayerNoRain edge
// (tunnel / awning / garage) changes the exposure target in one tick: the
// interior clamp forces sceneExposure 1.50 -> 1.00 and the shelter dampen
// drops garageDampen 1.00 -> 0.65. Rendering that raw step pops the whole
// frame bright/dark at every tunnel mouth and garage door. This state eases
// both edges with:
//   * dwell hysteresis (kCfZoneDwellMs): a raw flag must persist before the
//     settled state flips, so a one-frame boundary flicker cannot start a
//     ramp (no flashing);
//   * a dt-normalized exponential ramp (kCfZoneEaseRate) between the
//     exterior/interior targets and between open/sheltered dampening, so the
//     adaptation reads like an eye adapting to a darker/brighter zone.
// Steady state snaps to exact 0/1, so both settled ends are bit-identical to
// the previous discrete behaviour. Cutscene (pinned exposure) and
// legacyFaithful (early return above) are untouched.
struct CfZoneEaseState {
	bool state;
	bool init;
	unsigned long changedMs;
	float blend;
};
static CfZoneEaseState s_zoneIntEase = { false, false, 0, 0.0f };
static CfZoneEaseState s_zoneShlEase = { false, false, 0, 0.0f };
static const unsigned long kCfZoneDwellMs = 150;
static const float kCfZoneEaseRate = 3.0f;	// 1/s (tau ~0.33 s)

static float
cfZoneEase(CfZoneEaseState &st, bool raw, unsigned long nowMs, float dtSec)
{
	if(!st.init){
		st.init = true;
		st.state = raw;
		st.changedMs = 0;
		st.blend = raw ? 1.0f : 0.0f;
		return st.blend;
	}
	if(raw != st.state){
		if(st.changedMs == 0)
			st.changedMs = nowMs ? nowMs : 1;
		if((unsigned long)(nowMs - st.changedMs) >= kCfZoneDwellMs){
			st.state = raw;
			st.changedMs = 0;
		}
	}else{
		st.changedMs = 0;
	}
	const float target = st.state ? 1.0f : 0.0f;
	if(dtSec > 0.0f){
		const float k = 1.0f - expf(-kCfZoneEaseRate * dtSec);
		st.blend += (target - st.blend) * k;
	}else{
		st.blend = target;	// paused / bad timer: fail-safe discrete
	}
	if(st.blend > 0.9995f)
		st.blend = 1.0f;
	else if(st.blend < 0.0005f)
		st.blend = 0.0f;
	return st.blend;
}

// A1/A2/A4 shared overcast-day gate (weather.cpp Weather_OvercastSkyLift):
// 0..1 strength computed pre-A1-lift from the live timecycle sky, so it is
// 0 at night, on blue weather 0, in cutscenes, under legacyFaithful and in
// altTimecyc mode - every consumer below is bit-identical when it reads 0.
extern float g_bldSkyGate;

// Restart-key INI toggle (main.cpp, main_exports.h): skips the game's own
// gamma ramp install (main_hooks.cpp:590 hooks 0x74721C = inside
// CGamma::SetGamma). Declared here the same way debugmenu_ui.cpp:853 does.
extern bool disableGamma;

// =============================================================================
// Brightness-slider contract (GTA in-game prefs -> tonemap baseline, READ-ONLY)
// -----------------------------------------------------------------------------
// The in-game BRIGHTNESS slider (CMenuManager::m_PrefsBrightness, gta.h/gta.cpp
// 0xBA6784, default/middle 256) drives TWO independent transforms:
//
//   (1) OUR tonemap  : baseExposure, computed in ColourFilter_Modern below.
//   (2) THE GAME'S   : CMenuManager::SetBrightness -> CGamma::SetGamma
//       display gamma   (gta_sa 1.0 US 0x747200, gta-reversed Gamma.cpp):
//           level = (prefs / 512) * 0.7
//           power = 1.2 - level
//           table[i] = pow((i + 1) / 256, power) * 65535 -> SetGammaRamp
//       i.e. power 1.200 at slider 0, 0.850 at 256 (default), 0.675 at 384.
//
// That is the SAME preference applied a second time, in display space, AFTER our
// tonemap - the "double application" behind the report "the tonemapper only
// looks correct with in-game brightness dragged all the way to 0" (both channels
// darken together at 0, so 0 is the only position where they cancel into the
// tuned look).
//
// Contract (user: identity at slider MIDDLE, functional both ways, tonemapper
// follows the slider):
//   * exposure  : baseExposure = kGtaTunedBaseExposure * (prefs / 256) - a
//                 factor RELATIVE TO MID: 256 -> 1.0 -> 0.30, which is exactly
//                 the exposure today's slider-0 chain produces (the old
//                 max(0.3, prefs/256) clamp floor). Below 256 darker, above
//                 brighter, and it enters the exposure product exactly once
//                 (audited: this TU is the only reader of m_PrefsBrightness).
//   * gamma     : keep the device ramp at the BASELINE power - the power in
//                 effect when the tuned look was authored, i.e. the game's own
//                 power at slider 0 (kGtaGammaBaselinePower = 1.2) - so the
//                 slider's only live channel is our exposure (single
//                 application). The ramp is re-asserted ONLY when the device
//                 does not already carry it, so at slider 0 (today's state) this
//                 helper performs NO device write at all: the accepted look is
//                 untouched byte-for-byte until the slider is moved.
//
// READ-ONLY on the game side (@748@ / no GTA-settings writes):
//   * never writes m_PrefsBrightness, gta_sa.set or any CMenuManager field;
//   * the only write is the D3D9 device gamma ramp (our own device state) and
//     only while the GAME itself has installed one: CGamma::m_IsEnabled set,
//     gbGammaChanged set (CGamma::SetGamma ran at least once) and disableGamma
//     == 0. With the game's gamma off/absent the helper returns without touching
//     the device, so the exposure re-base alone carries the contract there.
//   * legacyFaithful never reaches it (postfx_lf() returns above), so vanilla
//     behaviour stays byte-identical there too.
//
// Addresses are gta_sa v1.0 US statics (gta-reversed source/game_sa/Gamma.h,
// VALIDATE_SIZE(CGamma, 0x10)):
//   0xC92134  CGamma { bool m_IsEnabled; float m_CurrentLevel;
//                      float m_TargetLevel; float m_PrevLevel; }
//   0xC920C8  bool gbGammaChanged - set the first time SetGamma installs a ramp
// Both sit in the exe's .data, always mapped; a pre-Init CGamma reports
// m_IsEnabled == false (BSS) and m_TargetLevel == -1000 (CGamma::Init seed),
// both of which fail the gates below and leave the device untouched.
// =============================================================================
static const float kGtaBrightnessMid      = 256.0f;	// default / middle slider position
static const float kGtaTunedBaseExposure  = 0.30f;	// exposure of the tuned look at slider 0
static const float kGtaGammaBaselinePower = 1.2f;	// CGamma ramp power at slider 0

static void
cfModernAssertGtaGamma(void)
{
	static const bool  *const kGammaEnabled = (const bool  *)0xC92134;	// CGamma::m_IsEnabled
	static const float *const kGammaLevel   = (const float *)0xC9213C;	// CGamma::m_TargetLevel
	static const bool  *const kGammaChanged = (const bool  *)0xC920C8;	// gbGammaChanged

	if(disableGamma || !kGammaEnabled[0] || !kGammaChanged[0]){
		// The game owns no ramp (or its gamma is switched off): leave the
		// device exactly as the game left it - no write, no receipt spam.
		return;
	}
	const float level = *kGammaLevel;
	if(!(level > -1000.0f && level < 1000.0f))
		return;	// CGamma::Init sentinel (-1000): no live ramp yet

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	// Baseline table, built exactly like CGamma::SetGamma does (same (i+1)/256
	// shape and the same truncation), so power 1.2 reproduces the game's own
	// slider-0 ramp bit-for-bit - at slider 0 the probe below therefore matches
	// and this helper performs no device write at all.
	WORD want[256];
	for(int i = 0; i < 256; i++){
		float g = powf((i + 1) * (1.0f / 256.0f), kGtaGammaBaselinePower) * 65535.0f;
		if(!(g > 0.0f)) g = 0.0f; else if(g > 65535.0f) g = 65535.0f;
		want[i] = (WORD)g;	// truncation, same as the game's int16 cast
	}

	// Already-correct probe (the game only rewrites the ramp when the slider
	// moves; a device Reset restores the default ramp). 0.5^1.2 = 0.435 and
	// 0.125^1.2 = 0.0825 vs 0.554 / 0.171 at the game's 0.85 (slider 256), so
	// indices 31/127 separate baseline from game power, and from identity.
	D3DGAMMARAMP cur;
	dev->GetGammaRamp(0, &cur);
	if(cur.red[31] == want[31] && cur.red[127] == want[127] &&
	   cur.green[127] == want[127] && cur.blue[127] == want[127]){
		if(dbglog_throttle("gta_gamma"))
			dbglog("[GtaPrefs] gamma baseline in place (slider=%d gameLevel=%.4f gamePower=%.3f pinned=%.2f wrote=0)",
				(int)CMenuManager__m_PrefsBrightness, level, 1.2f - level,
				kGtaGammaBaselinePower);
		return;	// steady state: no device write
	}

	D3DGAMMARAMP ramp;
	for(int i = 0; i < 256; i++)
		ramp.red[i] = ramp.green[i] = ramp.blue[i] = want[i];
	// D3DSGR_NONE (no calibration): the game used D3DSGR_CALIBRATE, but we are
	// re-asserting a table we computed, and calibration is a fullscreen-only,
	// comparatively expensive driver call we do not need every slider move.
	// Passed as 0 (== D3DSGR_NONE): the RW/d3d9 headers this TU sees do not
	// declare the enumerator, but the value is fixed by the D3D9 spec.
	dev->SetGammaRamp(0, 0, &ramp);
	if(dbglog_throttle("gta_gamma"))
		dbglog("[GtaPrefs] gamma PINNED to baseline power %.2f (slider=%d gameLevel=%.4f gamePower=%.3f wrote=1)",
			kGtaGammaBaselinePower, (int)CMenuManager__m_PrefsBrightness,
			level, 1.2f - level);
}

void
CPostEffects::ColourFilter_Modern(RwRGBA rgba1, RwRGBA rgba2)
{
	if(postfx_lf())
		return;
	if(dbglog_throttle("cfmodern_enter"))
		dbglog("[PostFX] ColourFilter_Modern ENTER rgba1=(%d,%d,%d,%d) rgba2=(%d,%d,%d,%d) pRFB=%p gradingPS=%p camRas=%p",
			rgba1.red, rgba1.green, rgba1.blue, rgba1.alpha,
			rgba2.red, rgba2.green, rgba2.blue, rgba2.alpha,
			CPostEffects::pRasterFrontBuffer, gradingPS,
			Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL);

	if(!CPostEffects::pRasterFrontBuffer){
		dbglog("[PostFX] WARNING: pRasterFrontBuffer is NULL in ColourFilter_Modern!");
		return;
	}

	// [WhiteFrame] receipt: the colour filter constants this call consumed.
	s_wfState.rgba1[0] = rgba1.red;   s_wfState.rgba1[1] = rgba1.green;
	s_wfState.rgba1[2] = rgba1.blue;  s_wfState.rgba1[3] = rgba1.alpha;
	s_wfState.rgba2[0] = rgba2.red;   s_wfState.rgba2[1] = rgba2.green;
	s_wfState.rgba2[2] = rgba2.blue;  s_wfState.rgba2[3] = rgba2.alpha;

	// Log render state before postfx
	if(dbglog_throttle("cf_modern_state"))
		dbglog("[PostFX] cf_modern PRE-RENDER pRasFB=%p camRas=%p overridePS=%p gradingPS=%p zTest=%d zWrite=%d",
			CPostEffects::pRasterFrontBuffer,
			Scene.camera ? RwCameraGetRaster(Scene.camera) : 0,
			overrideIm2dPixelShader, gradingPS, -1, -1);

	// Scissor save + disable: a leaked scissor rect from an earlier pass would
	// clip the full-screen grading/tonemap quads to that rect (partial grade,
	// stale remainder). No rw twin: raw capture/restore, pre-seeded so a
	// failed Get can never replay stack garbage (same rule as FxPassToRT).
	IDirect3DDevice9 *cfScDev = d3d9device;
	DWORD cfOldScissorEnable = FALSE;
	RECT cfOldScissorRect;
	bool cfHaveScissorEnable = false, cfHaveScissorRect = false;
	if(cfScDev){
		cfHaveScissorEnable = SUCCEEDED(cfScDev->GetRenderState(D3DRS_SCISSORTESTENABLE, &cfOldScissorEnable));
		cfHaveScissorRect = SUCCEEDED(cfScDev->GetScissorRect(&cfOldScissorRect));
		cfScDev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	}

	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	cfModernBindStage0(CPostEffects::pRasterFrontBuffer);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	if(!Colorcycle::initialised)
		Colorcycle::Initialise();

	GradeColorset cset;
	Colorcycle::Update(&cset);
	Grade red, green, blue;
	red = cset.red;
	green = cset.green;
	blue = cset.blue;

	// Modern grading for PBR: timecycle provides color tint, not brightness multiplier.
	// Vanilla two-pass pipeline (MODULATE2X + ADD) is calibrated for gamma-encoded [0,1] values.
	// PBR outputs linear HDR where values can be 5-20+ (sky, reflections).
	// So we extract the timecycle's COLOR HUE and apply it as a gentle tint around neutral (1.0).
	float a1 = rgba1.alpha/128.0f;
	float a2 = rgba2.alpha/128.0f;
	float raw_r = a1*rgba1.red/255.0f + a2*rgba2.red/255.0f;
	float raw_g = a1*rgba1.green/255.0f + a2*rgba2.green/255.0f;
	float raw_b = a1*rgba1.blue/255.0f + a2*rgba2.blue/255.0f;
	// === INTRO-FIX cutscene CF-tint slew (docs/reports/intro-flash-exec-postfx.md) ===
	// The game re-authorizes the CF colours per cutscene subscene (live:
	// rgba1/rgba2 (64,64,64,63) -> (99,100,59,63)/(90,23,11,63) in ONE frame
	// at the prolog1->prolog3 boundary, alpha unchanged) - a hard tint +
	// brightness pop on the same frame as the exposure swing. While the
	// sticky cutscene gate is up, slew-limit the rgb blend toward its raw
	// target at <= 0.02/frame: one-frame authoring pops are absorbed, while
	// slow alpha fades (which drive raw through a1/a2 gradually) ride through
	// almost unchanged. Alphas a1/a2 pass through untouched. Outside
	// cutscenes the statics reset, so gameplay tint is bit-identical.
	static float s_csTintR = -1.0f, s_csTintG = -1.0f, s_csTintB = -1.0f;
	if(PostFxCutsceneActive()){
		if(s_csTintR < 0.0f){ s_csTintR = raw_r; s_csTintG = raw_g; s_csTintB = raw_b; }
		const float kCsTintSlew = 0.02f;
		bool limited = false;
		float d;
		d = raw_r - s_csTintR;
		if(d >  kCsTintSlew){ d =  kCsTintSlew; limited = true; }
		else if(d < -kCsTintSlew){ d = -kCsTintSlew; limited = true; }
		s_csTintR += d;
		d = raw_g - s_csTintG;
		if(d >  kCsTintSlew){ d =  kCsTintSlew; limited = true; }
		else if(d < -kCsTintSlew){ d = -kCsTintSlew; limited = true; }
		s_csTintG += d;
		d = raw_b - s_csTintB;
		if(d >  kCsTintSlew){ d =  kCsTintSlew; limited = true; }
		else if(d < -kCsTintSlew){ d = -kCsTintSlew; limited = true; }
		s_csTintB += d;
		if(limited && dbglog_throttle("cstint_slew"))
			dbglog("[Tonemap] cutscene tint slew: r=%.3f->%.3f g=%.3f->%.3f b=%.3f->%.3f (target pop absorbed)",
				s_csTintR, raw_r, s_csTintG, raw_g, s_csTintB, raw_b);
		raw_r = s_csTintR; raw_g = s_csTintG; raw_b = s_csTintB;
	}else{
		s_csTintR = s_csTintG = s_csTintB = -1.0f;
	}
	// Luminance of the raw tint — encodes overall brightness level (night=dark, day=bright)
	float luma = 0.299f*raw_r + 0.587f*raw_g + 0.114f*raw_b;
	float inv = (luma > 0.001f) ? 1.0f/luma : 1.0f;
	// Extract color hue from raw, blend toward neutral with TINT_STRENGTH
	// 0.0 = no tint (neutral 1,1,1), 1.0 = full vanilla timecycle color shift
	float TINT_STRENGTH = 0.35f;
	// A4 - overcast-neutral tint (plan A4, docs/reports/building-sky-code-fix.md):
	// the 0.35 vanilla-blend warm/desat tint is what turns the grey
	// overcast-day sky olive (pass-1 r=.944 g=.962 b=.906, B/R ~0.96 vs the
	// timecycle's B>R). While the A1 overcast gate is engaged, blend toward
	// neutral so the lifted sky stays blue-grey; blue sky, dusk and night
	// (gate = 0) keep the exact 0.35. The cutscene pin stays bit-identical
	// (PostFxCutsceneActive forces the original strength), and legacyFaithful
	// never reaches this line (postfx_lf early return above).
	if(!PostFxCutsceneActive() && g_bldSkyGate > 0.0f)
		TINT_STRENGTH = 0.35f - 0.20f * g_bldSkyGate;	// 0.35 -> 0.15 at full gate
	static int s_ovTintBucket = -1;
	{
		const int b = (int)(g_bldSkyGate * 10.0f + 0.5f);
		if(b != s_ovTintBucket){
			s_ovTintBucket = b;
			dbglog("[Overcast] A4 CF tint strength=%.3f gate=%.2f cutscene=%d",
			       TINT_STRENGTH, g_bldSkyGate, PostFxCutsceneActive() ? 1 : 0);
		}
	}
	red.r   = 1.0f + (raw_r*inv - 1.0f) * TINT_STRENGTH;
	green.g = 1.0f + (raw_g*inv - 1.0f) * TINT_STRENGTH;
	blue.b  = 1.0f + (raw_b*inv - 1.0f) * TINT_STRENGTH;
	// Subtle brightness from timecycle level, neutral (1.0x) at luma 0.5.
	// Was 0.85 + luma*0.1 → always 5-15% darker. Day/night mood is already
	// carried downstream by the tonemap's sceneLuma-driven exposure and
	// adaptive grading, so pass 1 must not darken every scene on top of it.
	float brightness = max(0.85f, min(1.15f, 0.90f + luma * 0.20f));
	red.r   *= brightness;
	green.g *= brightness;
	blue.b  *= brightness;
	// Clamp to prevent extremes
	red.r   = max(0.5f, min(2.0f, red.r));
	green.g = max(0.5f, min(2.0f, green.g));
	blue.b  = max(0.5f, min(2.0f, blue.b));
	red.g = red.b = red.a = 0.0f;
	green.r = green.b = green.a = 0.0f;
	blue.r = blue.g = blue.a = 0.0f;

	// [WhiteFrame] receipt: final grading constants + the tint inputs.
	s_wfState.gradeR = red.r; s_wfState.gradeG = green.g; s_wfState.gradeB = blue.b;
	s_wfState.tintLuma = luma; s_wfState.tintBrightness = brightness;
	// gradeDrawn reflects an actual graded draw: identity bypass OR a missing
	// gradingPS both skip pass 1 (a NULL override would fall back to the game's
	// Im2D fixed-function path with zero vertex colour -> black quad).
	s_wfState.gradeSkipped = s_tonemapIdentityGrade || !gradingPS;

	// Brightness-slider contract, display half: assert the game's gamma ramp at
	// the baseline power BEFORE any pass runs, so the slider's display-space
	// contribution cannot vary under the tonemap draw below (see the block
	// comment above for the full contract and the read-only guarantees).
	cfModernAssertGtaGamma();

	if(dbglog_throttle("cf_modern_grading"))
		dbglog("[PostFX] ColourFilter_Modern grading: r=%.3f g=%.3f b=%.3f luma=%.3f bright=%.3f tint=%.1f",
			red.r, green.g, blue.b, luma, brightness, TINT_STRENGTH);

	RwD3D9SetPixelShaderConstant(0, &red, 1);
	RwD3D9SetPixelShaderConstant(1, &green, 1);
	RwD3D9SetPixelShaderConstant(2, &blue, 1);

	if(!gradingPS){
		dbglog("[PostFX] WARNING: gradingPS is NULL! ColourFilter_Modern will render with no shader");
	}

	// Filter-quad blend doctrine: the grading/tonemap quads must REPLACE the
	// frame, never blend with it. The rw cache can carry a stale blend block
	// from an earlier pass (e.g. BLENDFACTOR additive from VCS trails, or
	// HUD SRCALPHA with a quad whose vertex alpha is 0 — colorfilterVerts
	// carry emissiveColor=0) which darkens or no-ops the graded output.
	// Force ONE/ZERO (replace) on both layers for the filter draws; the
	// cleanup below restores SRCALPHA/INVSRCALPHA.
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);

	// Pass 1: Color grading (diagonal matrix multiply). SEH-guarded so the
	// override is cleared on fault as well as success. SKIPPED on the
	// colorFilterEnable=0 bypass (s_tonemapIdentityGrade): that path only
	// wants the tonemap's gamma encode, not the timecycle tint.
	if(!s_tonemapIdentityGrade && gradingPS){
		guardedIm2DRender(gradingPS, rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6, "cf_modern_p1");
		UFB_MarkCameraDirty(); // grading rendered into the camera raster
		// [WfStage] per-pass luma receipt: graded camera raster (tonemap input).
		// Bounded inside FxPostWfStageSample (wfDue frames only, slot/line cap).
		FxPostWfStageSample("cf_grade");
	}

	// Copy graded linear output to pRasterFrontBuffer for tonemap input
	UpdateFrontBuffer();

	// --- Unified tonemap: measure the graded frame for adaptive exposure ---
	// timecyc supplies COLOUR (pass 1 above); the rendered frame supplies
	// BRIGHTNESS here, so exposure is frame-consistent across all pipes.
	// Only runs when the feature is enabled; otherwise the legacy timecyc-only
	// exposure path below is used unchanged. The identity-grade bypass forces
	// it OFF: TonemapPass re-derives sceneLuma (and therefore PostGrade's
	// adaptive intensity) from the measured frame whenever c5.w >= 0.5, which
	// would re-introduce grading the bypass asked us to skip.
	bool autoExposureOn = !s_tonemapIdentityGrade &&
		(config && config->tonemapAutoExposure && luminanceReducePS && luminanceAdaptPS);
	float adaptSpeed = config ? config->tonemapAdaptSpeed : 0.12f;
	// The measure/adapt passes run at the END of the exposure block below
	// (before the tonemap draw): they need THIS frame's exposure estimate to
	// rate-limit the A/B adaptation pair (HystereticAdaptSpeed). They only
	// read pRasterFrontBuffer, which UpdateFrontBuffer() already filled, so
	// moving them later in the frame changes nothing they measure.
	IDirect3DTexture9 *frameLumaTex = NULL;

	// Pass 2: Hable/Uncharted 2 filmic tonemap + sRGB gamma encode
	if(tonemapPassPS){
		// PERF: whole tonemap pass - the luma measure/adapt pair
		// (RunFrameExposure), constant setup, the guarded draw and the
		// shadow-luma receipts. RAII: closes on every exit of the block.
		PERF_SCOPE("Tonemap");
		// Re-setup render states for tonemap pass (reads pRasterFrontBuffer).
		// Re-assert replace blending — UpdateFrontBuffer's blit ran in between.
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		// UpdateFrontBuffer just ran between pass 1 and pass 2 and is a known
		// raw stage-0 clear site: NULL -> flush -> FB (doctrine) guarantees the
		// tonemap's FB bind is a real device transition (not a value no-op on
		// a stale applied[]=FB cache -> unbound stage 0 -> white texel).
		cfModernBindStage0(CPostEffects::pRasterFrontBuffer);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);

		// === Brightness-slider contract: exposure half (identity at MID = 256) ===
		// BEFORE: baseExposure = max(0.3, prefs/256) - an ABSOLUTE exposure that
		//   handed the slider a 0.30..1.50 range while the tuned look runs at the
		//   0.30 clamp floor (slider 0): MID was 3.3x the tuned exposure, so the
		//   only way to reach the tuned look was to drag the slider to 0 - and
		//   the game's gamma ramp (cfModernAssertGtaGamma, above) moved with it
		//   as a second, display-space application of the same pref.
		// AFTER : baseExposure = kGtaTunedBaseExposure * (prefs/256) - the slider
		//   is a factor RELATIVE TO MID: 256 -> 1.0 -> 0.30, byte-identical to
		//   today's slider-0 chain; below 256 darker, above 256 brighter, both
		//   live (no clamp eats the low end here - the exposure chain's own
		//   minExpFloor and the 0.15 shader guard in Tonemap.hlsli still bound
		//   the bottom, so slider 0 can never render black).
		// Single application, audited: this is the ONLY reader of
		// CMenuManager__m_PrefsBrightness in src/, and it enters the product
		// once (baseExposure * carcolsAdapt * sunDampen * garageDampen [* sceneExposure
		// when auto=0]); sceneExposure / carcolsAdapt / sunDampen / garageDampen
		// never read the pref, so nothing else can double it.
		float brightness = (float)CMenuManager__m_PrefsBrightness;
		brightness = cfFiniteOr(brightness, kGtaBrightnessMid);
		if(!(brightness >= 0.0f))
			brightness = 0.0f;
		else if(brightness > 512.0f)
			brightness = 512.0f;	// covers the 0..384 slider and CGamma's /512 scale
		float brightnessFactor = brightness * (1.0f / kGtaBrightnessMid);	// 1.0 at mid, [0..2]
		float baseExposure = kGtaTunedBaseExposure * brightnessFactor;
		if(dbglog_throttle("gta_prefs"))
			dbglog("[GtaPrefs] slider=%d factor=%.3f baseExp=%.3f (mid %.0f -> %.3f identity)",
				(int)CMenuManager__m_PrefsBrightness, brightnessFactor, baseExposure,
				kGtaBrightnessMid, kGtaTunedBaseExposure);

		// === Timecycle-driven adaptive tonemap ===
		// The timecycle is the authority over tonemapping mood.
		// Every parameter derives from CColourSet fields that timecyc.dat authors control.
		CColourSet &tc = CTimeCycle__m_CurrentColours;
		bool isInterior = (*CGame__currArea != 0);
		// INTRO-FIX: sticky cutscene latch, not the raw flag - the raw
		// ms_running goes false for a frame at subscene boundaries and would
		// flip the whole cutscene policy (clamp/trim/night guard) off there.
		// The latch OUTPUT is additionally debounced 300 ms
		// (kPostFxCsGateDebounceMs, postfx_state.cpp; crash-042008 §11), so
		// the release->re-engage pair 66 ms apart (04:15:42.574/.640) can
		// never flip the exposure pin below for a single frame.
		bool isCutscene = PostFxCutsceneActive();
		// Cutscene exposure is pinned + deterministic; never let the
		// frame-adaptive path re-multiply it by a measured/live ratio.
		if(isCutscene)
			autoExposureOn = false;

		// --- Timecycle signals (normalized 0-1 where applicable) ---
		// NOTE: SA CColourSet stores ambient/directional as floats ALREADY in 0-1
		// range (game divides timecyc.dat values by 255; weather.cpp blends them
		// with altR/255.0f and clamps to [0,1] — same convention). Do NOT divide
		// by 255 here: doing so collapsed sceneLuma to ~0.003, which clamped
		// exposure to 1.5 + toe to 0.33 → the permanent gray veil, day and night.
		float tcAmbientLuma  = 0.299f*tc.ambientR + 0.587f*tc.ambientG + 0.114f*tc.ambientB;
		// Finite guard: a garbage timecycle float must not poison sceneLuma and
		// with it exposure/toe/curve for the frame.
		tcAmbientLuma = cfFiniteOr(tcAmbientLuma, 0.0f);
		// Directional luma: the timecyc "Dir" column, never CColourSet +0x18.
		// +0x18 is the game's m_fAmbientBeforeBrightness (gta.h), which inflated
		// sceneLuma by ~0.5 every hour (pinning toeStrength at its clamp and
		// raising gradeCurve at dusk). Weather__Dir* carries the real Dir colour;
		// pDirect covers the first frames before the weather module is loaded.
		extern RpLight *&pDirect;
		float dirR = Weather__DirRed, dirG = Weather__DirGreen, dirB = Weather__DirBlue;
		if(dirR <= 0.0f && dirG <= 0.0f && dirB <= 0.0f && pDirect){
			dirR = pDirect->color.red;
			dirG = pDirect->color.green;
			dirB = pDirect->color.blue;
		}
		// NaN/negative guard: a garbage light colour must not poison sceneLuma
		// (and with it exposure/toe/curve) for the frame.
		if(!(dirR >= 0.0f)) dirR = 0.0f; else if(dirR > 1.0f) dirR = 1.0f;
		if(!(dirG >= 0.0f)) dirG = 0.0f; else if(dirG > 1.0f) dirG = 1.0f;
		if(!(dirB >= 0.0f)) dirB = 0.0f; else if(dirB > 1.0f) dirB = 1.0f;
		float tcDirLuma      = 0.299f*dirR + 0.587f*dirG + 0.114f*dirB;
		float sceneLuma      = tcAmbientLuma + tcDirLuma * 0.5f;

		// === Eye-adaptation design: sceneLuma slew limit (0.5/s) ==========
		// sceneLuma feeds EVERY brightness consumer: the exposure reciprocal,
		// toe/grade params, the night floor and (via the c5.z upload) the
		// shader's PostGrade adaptive scale + the [Contrast] levels stretch
		// (amt = saturate((sceneLuma-0.28)/0.18), Tonemap.hlsli). Raw timecycle
		// travel is minutes-slow, but per-frame weather/interpolation jitter
		// can cross the whole 0.18-wide range window in a tick and snap amt
		// between the 0.00 and 1.00 buckets = random global brightness jumps.
		// Slew-limit the signal instead: kEyeLumaRate 0.5/s turns a real zone
		// change (0.4 -> 0) into a ~0.8 s "fade to dark" while killing any
		// sub-second jitter outright (a 0.05 spike moves 0.008 in one frame
		// and never reaches a bucket edge). dt<=0 (paused/first frame) snaps,
		// the same fail-safe cfZoneEase uses. Cutscene: values are damped,
		// never pinned (the grade pins below are constants and stay
		// byte-identical); the identity bypass still overwrites sceneLuma
		// with 0 AFTER this block. Receipt formats unchanged (they print the
		// slewed value in the same fields).
		static float s_eyeLumaSm = -1.0f;
		{
			const float kEyeLumaRate = 0.5f;	// units/s (report: eyeLumaRate)
			float ldt = FxFrameDtSeconds();
			if(!(s_eyeLumaSm >= 0.0f))
				s_eyeLumaSm = sceneLuma;	// first frame (or NaN) = seed
			if(ldt > 0.0f){
				float d = sceneLuma - s_eyeLumaSm;
				float step = kEyeLumaRate * ldt;
				if(d > step) d = step; else if(d < -step) d = -step;
				s_eyeLumaSm += d;
			}else{
				s_eyeLumaSm = sceneLuma;	// paused / bad timer: discrete
			}
			sceneLuma = s_eyeLumaSm;
		}

		float shadowNorm     = max(0.0f, min(1.0f, cfFiniteOr((float)tc.shadowStrength / 255.0f, 0.0f)));
		float fogFactor      = max(0.0f, min(1.0f, cfFiniteOr(tc.fogStart / 500.0f, 0.0f)));       // less fog = 1, heavy fog = 0
		float clouds         = max(0.0f, min(1.0f, cfFiniteOr(tc.cloudAlpha, 0.0f)));
		float sunBright      = max(0.0f, min(2.0f, cfFiniteOr(tc.spriteBrightness, 0.0f)));
		float streetLights   = max(0.0f, min(1.0f, cfFiniteOr(tc.lightsOnGroundBrightness, 0.0f)));
		float envMult        = CCustomCarEnvMapPipeline__m_EnvMapLightingMult;
		// Dark-frame guard: envMult feeds the exposure product directly. A
		// garbage/negative/non-finite value (pipe not initialised this frame,
		// cutscene reset, etc.) would scale exposure to <= 0 -> black frame or
		// NaN the whole pass. Clamp to the plausible physical range before use.
		envMult = max(0.0f, min(2.0f, cfFiniteOr(envMult, 0.0f)));

		float exposure, toeStrength;
		float gradeContrast, gradeBrightness, gradeLift, gradeCurve;

		// === Unified timecycle-driven adaptive tonemap (outdoor + cutscene + interior) ===
		// The timecycle is the authority — cutscene/interior timecyc.dat entries already
		// encode the correct mood. We use the same adaptive path for everything.
		// Cutscene/interior gets a gentle dampening factor where the sun is pointing at camera.

		// --- Garage/sheltered area detection ---
		// Garages are NOT interiors (currArea==0) but have partial occlusion.
		// CCullZones detect sheltered areas (no rain zones). In garages, there's
		// only skylight from the front opening — reduce exposure to match.
		// Tunnels/garages/open-airs: the interior clamp and the shelter dampen
		// are EASED (dwell + dt-normalized ramp) so crossing a tunnel mouth or
		// a garage door adapts smoothly instead of popping (zone eye
		// adaptation). Cutscene keeps the pinned exposure below.
		extern bool CCullZones__PlayerNoRain(void);
		bool isSheltered = CCullZones__PlayerNoRain() && !isInterior;
		const unsigned long zoneNowMs = GetTickCount();
		const float zoneDtSec = FxFrameDtSeconds();
		const float interiorBlend = cfZoneEase(s_zoneIntEase, isInterior, zoneNowMs, zoneDtSec);
		const float shelterBlend  = cfZoneEase(s_zoneShlEase, isSheltered, zoneNowMs, zoneDtSec);

		// === Eye-adaptation design: dark-zone latch (hysteresis) =============
		// AUTODARK-FIX (docs/reports/aces20-official-alignment.md §"Auto-
		// darkening/muting at noon (12:34→12:40)"): the 0.65x shelter dampen
		// below used to fire whenever CCullZones::PlayerNoRain() flickered -
		// even in bright noon gameplay (live log 01:00:11.2-16.2 at the pier:
		// exp 0.277 -> 0.181 -> 0.281, a 35% dip for ~2.5 s plus the eased
		// 0.65 tail - the measured "random darker" event). It is now gated by
		// the dark-zone latch: the dampen only applies inside interiors
		// (interiorBlend >= 0.5) or when the timecycle itself is genuinely
		// dark (sceneLuma < 0.08; released only above 0.14 - enter/exit
		// hysteresis so a boundary cannot flap). A shelter flag in a
		// mid-bright scene (noon pier/beach PlayerNoRain flicker) can no
		// longer darken the frame at all: exposure holds CONSTANT there.
		// The same latch drives the slow dark rate of the eye-adaptation ease
		// further down (one latch, two consumers).
		// NOTE: the latch deliberately does NOT include shelterBlend itself -
		// including it would let the shelter flag turn its own dampen on
		// (circular). Underpasses in full daylight therefore keep the base
		// exposure (no 35% dip); night/dusk shelters and interiors keep the
		// exact 0.65 dampen they had (bit-identical blend math).
		static bool s_eyeDark = false;	// dark-zone latch (hysteresis)
		{
			const float kEyeDarkEnter = 0.08f;	// sceneLuma below -> latch ON
			const float kEyeDarkExit  = 0.14f;	// release only above this
			const bool darkIn  = (interiorBlend >= 0.5f) || (sceneLuma < kEyeDarkEnter);
			const bool darkOut = (interiorBlend < 0.5f) && (sceneLuma > kEyeDarkExit);
			if(darkIn) s_eyeDark = true;
			else if(darkOut) s_eyeDark = false;
		}
		// 35% darker in garages (eased), gated by the dark latch above.
		float garageDampen = 1.0f + (0.65f - 1.0f) * (s_eyeDark ? shelterBlend : 0.0f);

		// --- Exposure: reciprocal of scene brightness + timecycle dampening ---
		// sceneLuma is now normalized 0-1 from timecycle ambient+directional
		// Night (sceneLuma≈0.05): exposure≈1.3 (brighter, lifts shadows)
		// Midday (sceneLuma≈0.35): exposure≈0.7 (darker, prevents blowout)
		// Clamp low is named: the night floor below derives its legacy target
		// from it (reciprocal of the darkest gain this reciprocal can apply).
		const float sceneExpMin = 0.50f;
		// === INTRO-FIX cutscene exposure policy (docs/reports/intro-flash-exec-postfx.md) ===
		// The game zeroes or re-authors the CColourSet fields per cutscene
		// subscene, so sceneLuma (and the reciprocal below) swung 1.500 <->
		// 0.530 at every subscene boundary (live: exp 0.898 -> 0.472, a 0.9
		// stop pop mid-intro). Inside a cutscene the timecyc is NOT a
		// brightness signal (same reasoning the old top-only clamp used): pin
		// sceneExposure to 1.0 and reduce exposure to the brightness slider
		// ONLY (see the product below) - deterministic, cannot swing per
		// shot/frame/subscene. Removed with it: the top-only "cutscene
		// exposure clamp" (it left the underexposure side free) and the
		// histogram "cutscene clip trim" + s_cutsceneEvTrim (provably dead in
		// cutscenes: its s_pfWfEntry input was never sampled there because
		// FxWhiteFrameDue required !IsGameInMenuOrPaused, which included the
		// cutscene; and a per-shot histogram trim is antithetical to
		// stability anyway). Gameplay (non-cutscene) path is unchanged.
		// Interior clamp target: same root cause the removed cutscene clamp
		// had. The game zeroes the timecycle ambient/directional (sceneLuma==0)
		// inside interiors, so the outdoor reciprocal pins its 1.50 MAX and the
		// tonemap doubles an interior already lit by the game's interior
		// lighting. Timecycle luma is not a brightness signal in interiors;
		// the interior target is min(ext, 1.0). It is blended in by the eased
		// interior weight (0 = exterior target, 1 = interior clamp) so the
		// tunnel/garage-door transition ramps instead of stepping.
		float sceneExposure = 1.0f;
		float sceneExposureExt = 1.0f;
		float sceneExposureInt = 1.0f;
		if(!isCutscene){
			sceneExposureExt = 1.0f / max(sceneExpMin + sceneLuma * 2.5f, 1e-7f);
			sceneExposureExt = max(sceneExpMin, min(1.50f, sceneExposureExt));
			sceneExposureInt = min(sceneExposureExt, 1.0f);
			sceneExposure = sceneExposureExt + (sceneExposureInt - sceneExposureExt) * interiorBlend;
			if(isInterior && interiorBlend >= 1.0f && sceneExposureExt > 1.0f){
				if(dbglog_throttle("tonemap_intexp"))
					dbglog("[Tonemap] interior exposure clamp: sceneExp %.3f -> 1.000 (timecyc not authoritative in interiors)", sceneExposureExt);
			}
		}
		// Carcols env mult nudges ±5%
		float carcolsAdapt = 0.95f + envMult * 0.05f;
		// Bright sun → slightly less exposure (prevent highlight blowout)
		float sunDampen = 1.0f - max(0.0f, min(0.08f, sunBright * 0.05f));
		// Mood exposure (prefs brightness + carcols + sun + garage). When
		// auto-exposure is on, the frame-derived term inside TonemapPass supplies
		// brightness, so the timecyc reciprocal is dropped here (no double-apply).
		// INTRO-FIX cutscene: brightness-slider ONLY. carcolsAdapt (envMult),
		// sunDampen (spriteBrightness) and garageDampen (CCullZones) are all
		// per-frame game state that can flicker at subscene boundaries - with
		// sceneExposure pinned to 1.0 above, dropping them makes cutscene
		// exposure exactly baseExposure: constant across the whole intro
		// except for deliberate brightness-slider moves. Gameplay unchanged.
		if(isCutscene){
			exposure = baseExposure;
		}else{
			exposure = baseExposure * carcolsAdapt * sunDampen * garageDampen;
			if(!autoExposureOn)
				exposure *= sceneExposure;
		}

		// --- Minimum-exposure floor (config-driven) ----------------------
		// The product above can fall far below 1 exactly when the geometry
		// is darkest: at dusk the timecyc still reports full directional
		// light (sceneLuma 0.548 -> sceneExposure 0.535), so a base exposure
		// of 0.84 landed at 0.398 and night frames crushed to black with
		// only emissive sprites surviving. Floor the FINAL exposure at
		// tonemapMinExposure (the existing clamp-low field, i.e. the same
		// value TonemapPass clamps its auto-exposure key to) so dark frames
		// keep visible geometry. Capped at 1.0: the floor may restore
		// neutral exposure but must never force over-exposure.
		float minExpFloor = cfFiniteOr(config ? config->tonemapMinExposure : 0.5f, 0.5f);
		minExpFloor = max(0.15f, min(minExpFloor, 1.0f));
		exposure = max(exposure, minExpFloor);

		// === Zone eye-adaptation receipt (change-only, bounded) ===
		// One line when the zone mode (interior/shelter/exterior) changes or
		// when the eased blends settle, proving the transition ramped rather
		// than toggled. Cutscenes keep the pinned path and stay quiet.
		if(!isCutscene){
			static int s_eyeLastMode = -1;
			static int s_eyeLastSettled = -1;
			static unsigned long s_eyeLastLogMs = 0;
			const int mode = (isInterior ? 1 : 0) | (isSheltered ? 2 : 0);
			const bool settled = (interiorBlend == 0.0f || interiorBlend == 1.0f)
			                  && (shelterBlend == 0.0f || shelterBlend == 1.0f);
			const int settledI = settled ? 1 : 0;
			const unsigned long nowMs = GetTickCount();
			const bool timeOk = (s_eyeLastLogMs == 0 || (unsigned long)(nowMs - s_eyeLastLogMs) >= 250);
			if((mode != s_eyeLastMode || settledI != s_eyeLastSettled) && timeOk){
				const char *modeStr = isInterior ? "interior" : (isSheltered ? "shelter" : "exterior");
				dbglog("[EyeAdapt] mode=%s int=%d shl=%d intBlend=%.3f shlBlend=%.3f sceneExp=%.3f ext=%.3f intClamp=%.3f garage=%.3f exp=%.3f settled=%d",
					modeStr, (int)isInterior, (int)isSheltered,
					interiorBlend, shelterBlend,
					sceneExposure, sceneExposureExt, sceneExposureInt,
					garageDampen, exposure, settledI);
				s_eyeLastMode = mode;
				s_eyeLastSettled = settledI;
				s_eyeLastLogMs = nowMs ? nowMs : 1;
			}
		}

		// === INTRO-FIX bounded proof receipt (change-only) ===
		// Fires on cutscene engage and whenever the pinned exposure actually
		// changes (brightness slider mid-cutscene) - never per frame. Proves
		// the fixed policy is engaged and that exp is slider-only.
		{
			static bool  s_csExpReceipted = false;
			static float s_csExpLast = -1.0f;
			if(isCutscene){
				if(!s_csExpReceipted || !(exposure >= s_csExpLast - 0.0005f && exposure <= s_csExpLast + 0.0005f)){
					s_csExpReceipted = true;
					s_csExpLast = exposure;
					dbglog("[Tonemap] cutscene exposure pinned: exp=%.3f base=%.3f sceneExp=1.000 (timecyc+histogram ignored)",
						exposure, baseExposure);
				}
			}else{
				s_csExpReceipted = false;
				s_csExpLast = -1.0f;
			}
		}

		// --- CE 3.8.6-style eye adaptation (rate limit + deadband) ---------
		// Run the measure/adapt chain with CE exponential adaptation:
		//   eyeS   = 1-exp(-eyeRate*dt)   (CE default eyeSpeed 1.0)
		//   rangeS = 1-exp(-rangeRate*dt) (CE default rangeSpeed 4.0)
		// tonemapAdaptSpeed (config default 0.12) maps to CE eyeRate 1.0/s.
		// The two 1x1 targets alternate as source/destination every frame, so
		// a skipped/faulted write must NOT rotate the history pair (handled in
		// RunFrameExposure). Speed model: dt-normalized CE exponential when
		// the frame timer is available, legacy per-frame hysteresis otherwise.
		// Both share the deadband direction state (AdaptDirection).
		if(autoExposureOn){
			float dtSec = FxFrameDtSeconds();
			float eyeFrame = 0.0f, rangeFrame = 0.0f;
			// R1-A direction key (docs/reports/re5-r1-decision.md §1 Defect A):
			// AdaptDirection must flip on SCENE brightness travel. In auto mode
			// the exposure product above deliberately drops sceneExposure
			// (:486-492, the frame-derived term supplies brightness instead),
			// so the mood product alone (baseExposure*carcols*sun*garage) is
			// near-constant and never registers a day->night/interior move -
			// the deadband reference tracked sun/garage/carcols instead of the
			// scene. Key on exposure * sceneExposure: the full estimate (== the
			// auto=0 exposure, and the same product the fallback below uses),
			// which rises when the scene darkens (dark adaptation, dir>0) and
			// falls when it brightens (light adaptation, dir<0).
			float adaptKey = exposure * sceneExposure;
			if(kAdaptDtNormalized && dtSec > 0.0f){
				ComputeCEAdaptSpeeds(adaptSpeed, adaptKey, dtSec, &eyeFrame, &rangeFrame);
			}else{
				eyeFrame = HystereticAdaptSpeed(adaptSpeed, adaptKey);
				rangeFrame = eyeFrame;
			}
			frameLumaTex = RunFrameExposure(eyeFrame, rangeFrame);
			if(!frameLumaTex){
				// Targets/shader unavailable: fall back to the timecyc path
				// for THIS frame exactly as if the feature were off.
				autoExposureOn = false;
				exposure = max(exposure * sceneExposure, minExpFloor);
			}
			// RenderLumaPass clears stage 0 (raw + RW cache) on exit so the
			// next pass rebinds deterministically. The tonemap draw below was
			// pre-bound to pRasterFrontBuffer BEFORE RunFrameExposure, so
			// without this re-bind it sampled an unbound stage 0 -> black
			// frame the moment frame-adaptive exposure was turned on.
			cfModernBindStage0(CPostEffects::pRasterFrontBuffer);
		}

		// Interior: timecycle encodes the correct mood, no extra dampening

		// --- Toe: shadow lift driven by sceneLuma + timecycle shadow depth ---
		// sceneLuma is normalized 0-1, so toe responds properly to time-of-day.
		// NOTE: In the Hable/Uncharted2 filmic tonemap, LOWER D (toeStrength) values
		// produce MORE shadow lift, not less — the denominator term D*F dominates.
		// The minimum of 0.05 was causing a permanent "gray veil" shadow lift even
		// in bright scenes. Raised to 0.15 for midday to keep blacks solid.
		// Night scenes still get up to 0.35 for gentle shadow detail.
		// D RISES with daylight: in the Hable/Uncharted2 curve, HIGHER D = tighter toe =
		// solid blacks; LOWER D = more shadow lift. The old form drove D down to its
		// 0.15 floor at midday (max gray veil) and up to ~0.26 at night — inverted, so
		// daylight washed out and shadows vanished. Now night keeps the proven gentle
		// lift (~0.27) and midday clamps high (tight toe, blacks stay black).
		float toeStrengthVal = 0.22f + sceneLuma * 1.0f + shadowNorm * 0.08f;
		toeStrength = max(0.18f, min(0.55f, toeStrengthVal));

		// --- Grade params: fully timecycle-driven ---
		// Contrast: shadow strength × fog clearance (deep shadows + clear sky = max contrast)
		gradeContrast = 1.10f + shadowNorm * 0.30f * fogFactor;

		// Brightness: street lights provide fill in dark scenes.
		// BUG FIX (over-bright audit): PostGrade (TonemapPass/TonemapLUT)
		// applies this as a flat additive +b AFTER contrast, weighted by its own
		// adaptive = saturate((sceneLuma - 0.04) / 0.26), which is 1.0 for every
		// sceneLuma >= 0.30 (daytime). Uploading the raw timecyc street-lights
		// value here (1.0 even at 07:00 in the shipped timecyc - log hour=7
		// street=1.00) added a permanent +0.02..+0.07 sRGB offset (= 5..18/255)
		// to every daylight pixel, lifting midtones and the black floor (the
		// grey/milky veil; transfer at exp 0.509: 0 -> 0.049, 0.2 -> 0.350
		// with b=0.07 vs 0 -> 0.002, 0.2 -> 0.281 with b=0). That is the
		// opposite of "fill in dark scenes": at night PostGrade's adaptive
		// weight is 0, so the fill never reached a dark scene. Weight the fill
		// by the dark-scene share (1 - adaptive) so it is exactly 0 in
		// daylight, contributes only in the dusk transition, and night is
		// unchanged (b = gradeBrightness * adaptive == 0 there before and after).
		float darkShare = 1.0f - max(0.0f, min(1.0f, (sceneLuma - 0.04f) * (1.0f / (0.30f - 0.04f))));
		gradeBrightness = (0.02f + streetLights * 0.05f) * darkShare;

		// Lift: overcast/cloudy raises blacks slightly; heavy fog also lifts.
		// A5 RE-DERIVED (docs/reports/grading-contrast-fix.md): the halved
		// 0.0179 (clouds*0.010+(1-fog)*0.008) shipped flat+dim - day mean
		// 65.6 / p95 90.9 / std 24.3 vs film refs 81.8/129.5/34.6 - and sat
		// below the old accepted-night lift band (VAL lift 0.031-0.035).
		// clouds*0.014 + (1-fog)*0.012 = 0.026 at clouds=1/fog=0: midway
		// between the halved 0.018 and the old 0.034, i.e. it moves TOWARD
		// the accepted night baseline, never away from it (night VAL lift
		// 0.026 vs old 0.031-0.035 vs current 0.018). Night-safe by the
		// same mechanism as before: PostGrade weights lift by adaptive
		// (sceneLuma 0.04..0.30 -> 0 at night), so the effective night lf
		// stays ~0.011 (old ~0.014, current ~0.008); the cutscene pin below
		// still overwrites gradeLift (0.012), intro frames untouched.
		gradeLift = clouds * 0.014f + (1.0f - fogFactor) * 0.012f;

		// Curve blend: brighter scenes get more S-curve for depth
		gradeCurve = 0.20f + sceneLuma * 0.30f;

		// === INTRO-FIX cutscene grade pins (docs/reports/intro-flash-exec-postfx.md) ===
		// toe/contrast/brightness/lift/curve all derive from sceneLuma, which
		// the game zeroes or re-authors per cutscene subscene (live A/B at the
		// prolog1->prolog3 boundary: toe 0.283->0.55, curve 0.20->0.37,
		// br 0.070->0.000, a shadow-lift + black-level + S-curve pop). Pin
		// them to the proven stable-window constants (the exact VAL set of the
		// 03:59:34-54 window) so the grade cannot pop mid-cutscene. The
		// brightness slider stays live (exposure above); blackLift/keyStrength
		// are config constants and stay as-is; the colorFilterEnable=0
		// identity bypass below still overrides when active.
		if(isCutscene){
			toeStrength     = 0.28f;
			gradeContrast   = 1.15f;
			gradeBrightness = 0.070f;
			gradeLift       = 0.012f;
			gradeCurve      = 0.20f;
		}

		// Throttled diagnostic
		static unsigned int tonemapLogCounter = 0;
		float blackLift = cfFiniteOr(config ? config->tonemapBlackLift : 0.015f, 0.015f);
		float keyStrength = cfFiniteOr(config ? config->tonemapKeyStrength : 1.0f, 1.0f);

		// --- Auto-exposure clamp window ---------------------------------
		// Dark-frame guard: a config minExposure of 0 (or negative) lets a
		// bogus huge measured luminance drive the exposure to ~0 -> black
		// frame. minExpFloor (already sanitised to [0.15..1.0] and applied
		// to the final exposure above) is reused here so the shader clamp
		// and the CPU floor can never disagree; keep maxExposure >= min.
		// Neutral-inclusion: a window that excludes 1.0 makes the frame-
		// adaptive path a pure darkener (the shipped menu values 0.054/0.269
		// multiply even a BLACK frame by <=0.269). Auto-exposure must always
		// be able to leave exposure unchanged, so widen the window to
		// include 1.0 and say so (throttled).
		float minExpCfg = minExpFloor;
		float maxExpCfg = cfFiniteOr(config ? config->tonemapMaxExposure : 2.0f, 2.0f);
		maxExpCfg = max(maxExpCfg, minExpCfg);
		if(autoExposureOn){
			float lo = min(minExpCfg, 1.0f);
			float hi = max(maxExpCfg, 1.0f);
			if(lo != minExpCfg || hi != maxExpCfg){
				if(dbglog_throttle("tonemap_clamp"))
					dbglog("[Tonemap] auto-exposure clamp [%.3f..%.3f] excluded 1.0 - widened to [%.3f..%.3f]",
						minExpCfg, maxExpCfg, lo, hi);
				minExpCfg = lo;
				maxExpCfg = hi;
			}
		}

		// --- Night-aware exposure floor ---------------------------------
		// Night frames are crushed by the filmic curve: at x -> 0 the Hable
		// form subtracts E/F, so a night input of ~1e-2 linear lands on
		// near-black, and the timecyc reciprocal (capped at 1.5x) cannot
		// recover it - only emissive sprites survive (intro screenshot
		// analyses: several near-black night frames).
		//
		// Derivation (no new constant): minExposure is the darkest gain the
		// frame-adaptive path may apply - TonemapPass clamps autoExp to c7.y -
		// so its RECIPROCAL is exactly the exposure that cancels that
		// worst-case darkening (exposure * minExposure == 1.0). With the
		// shipped 0.150 that is 6.67x: a night frame is then never darker
		// than the neutral frame, whatever the measured luminance does.
		// minExpCfg here is minExpFloor = clamp(config, 0.15, 1.0), and the
		// config loader keeps tonemapMinExposure <= 0.5, so the floor is at
		// least 2.0 in practice (6.67 with the shipped 0.150).
		//
		// Trigger: timecyc sceneLuma, faded over the SAME dark-scene window
		// TonemapPass's PostGrade already uses (adaptive = saturate(
		// (sceneLuma - 0.04) / 0.26), documented in TonemapPass.hlsl).
		// At sceneLuma >= 0.30 nightFactor is exactly 0.0 and exposure is
		// left completely untouched - the day path is bit-identical.
		// Dusk entries with the sun still up (log: sceneLuma=0.548) are
		// deliberately NOT lifted: their crush comes from the black building
		// masses (ambient path), not from the tonemap.
		float nightFactor = 1.0f - max(0.0f, min(1.0f, (sceneLuma - 0.04f) * (1.0f / (0.30f - 0.04f))));
		// Cutscenes are authored-lit and the game zeroes the timecyc inside
		// them (log: amb=(0,0,0), dir=(0,0,0) -> sceneLuma=0 while the frame is
		// well lit), so sceneLuma is not a darkness signal there - never lift.
		if(isCutscene)
			nightFactor = 0.0f;
		float nightFloor = 0.0f;
		// The lift must also reach the LEGACY path. The shipped INI has
		// tonemapAutoExposure=0 (log: every [Tonemap-L1] line prints auto=0),
		// so the old `&& autoExposureOn` gate computed nightFactor and then
		// dropped it (nfloor=0.00 in every sample) - exactly the frames the
		// intro audit flags as near-black. Target per path:
		//   auto ON : 1/minExpCfg, cancel TonemapPass's worst-case autoExp
		//             darkening (it clamps autoExp to c7.y) - unchanged.
		//   auto OFF: the shader applies no auto term, so the only night gain
		//             in the chain is the timecyc reciprocal above, clamped to
		//             [sceneExpMin..1.50]; its reciprocal 1/sceneExpMin cancels
		//             that worst case without inventing a new constant.
		// The identity-grade bypass stays a no-op (guard kept), and the
		// cutscene guard above still zeroes nightFactor.
		if(nightFactor > 0.0f && !s_tonemapIdentityGrade){
			// Guard: sceneLuma <= 0.001 means timecyc measurement missing/zeroed
			// (interior, cutscene, or bad timecyc) - NOT a real night signal.
			// Real night exteriors carry non-zero ambient (sceneLuma ~0.02-0.15).
			// Applying the night floor on invalid luma forces exposure to 2.0 and
			// washes out interiors (log: interior=1 auto=0 sceneLuma=0.000 -> exp
			// 1.182->2.000). For auto=0 (legacy static-exposure path) only lift
			// when we have real exterior night evidence: valid luma, not interior,
			// not cutscene. Auto=1 (frame-adaptive) also requires valid luma.
			const bool sceneLumaValid = (sceneLuma > 0.001f);
			const bool allowNightFloor = sceneLumaValid && !isInterior && !isCutscene;
			float nightTarget = autoExposureOn ? (1.0f / max(minExpCfg, 1e-3f))
			                                   : (1.0f / sceneExpMin);
			nightFloor = nightTarget;
			if(exposure < nightFloor){
				if(allowNightFloor){
					float prevExposure = exposure;
					exposure = exposure + (nightFloor - exposure) * nightFactor;
					if(dbglog_throttle("tonemap_nightfloor"))
						dbglog("[Tonemap] night floor clamp: exp %.3f -> %.3f (floor %.3f nightF %.2f auto=%d sceneLuma=%.3f interior=%d cutscene=%d)",
							prevExposure, exposure, nightFloor, nightFactor, (int)autoExposureOn, sceneLuma, (int)isInterior, (int)isCutscene);
				}else if(dbglog_throttle("tonemap_nightfloor_skip")){
					dbglog("[Tonemap] night floor SKIP: exp=%.3f floor=%.3f nightF=%.2f auto=%d sceneLuma=%.3f interior=%d cutscene=%d (invalid/zero luma or no exterior night evidence)",
						exposure, nightFloor, nightFactor, (int)autoExposureOn, sceneLuma, (int)isInterior, (int)isCutscene);
				}
			}
		}

		// === Eye-adaptation design: asymmetric, dark-only, deadbanded ease ==
		// (docs/reports/aces20-official-alignment.md, "Eye-adaptation design")
		// The exposure PRODUCT above is recomputed raw every frame, so timecycle
		// / env-mult / sprite-brightness jitter could move the whole frame
		// brighter and darker at random in normal gameplay. This stage is the
		// classic asymmetric eye model ON TOP of the brightness contract
		// (baseExposure = 0.30*(prefs/256) above is untouched):
		//   * DEADBAND +-15% around the current eased value: while the raw
		//     target stays inside the band NOTHING moves -> mid-bright gameplay
		//     cannot drift (the random-swing fix);
		//   * DARK direction (target below current) runs the SLOW rate 0.8/s
		//     (~2.9 s to 90%) ONLY while the dark latch is set - interior
		//     eased blend >= 0.5 or sceneLuma < 0.08; released only when the
		//     interior is open AND sceneLuma > 0.14 (enter/exit hysteresis,
		//     so a tunnel mouth cannot flap): the slow "fade to dark" into
		//     genuinely dark spaces;
		//   * BRIGHT direction (target above current) is ALWAYS the instant
		//     rate 9.0/s (tau 0.11 s), latch or not: leaving a dark space, or
		//     anything getting brighter, snaps to the new level immediately -
		//     return-to-normal is instant, never a slow climb;
		//   * outside the latch, dimming also uses the instant rate, so a
		//     genuine >15% daylight dip follows instead of lingering (the
		//     deadband already absorbed the random small ones).
		// GATES: cutscene (pinned exposure) and auto=1 (the shader's own EMA
		// owns adaptation there) bypass the ease and only sync its state, so
		// both keep their exact current behavior; legacyFaithful never reaches
		// this code (postfx_lf returns above). Receipt: throttled 2 s
		// [EyeAdapt] ease ... line; the existing [EyeAdapt] mode line and the
		// [Tonemap] VAL format are unchanged.
		{
			static float s_eyeExpSm = -1.0f;	// eased exposure (the "eye")
			const float kEyeLightRate = 9.0f;	// bright: ~instant (report: eyeLightRate)
			const float kEyeDarkRate  = 0.8f;	// dark: slow, ~2.9 s to 90% (eyeDarkRate)
			const float kEyeDeadband  = 0.15f;	// +-15% hold band (eyeDeadband)
			if(!(s_eyeExpSm > 0.0f))
				s_eyeExpSm = exposure;	// first frame: seed from the raw product

			// s_eyeDark is the dark-zone latch computed above (interior blend
			// >= 0.5 or sceneLuma < 0.08, hysteresis exit > 0.14). It both
			// gates the shelter dampen and selects the slow dark rate here.
			const float tgtExp = exposure;
			if(isCutscene || autoExposureOn){
				// Pinned/auto path: no CPU ease (behavior byte-identical to
				// before); sync so switching either path on later starts from
				// the live value with no stale ramp.
				s_eyeExpSm = exposure;
			}else{
				const float dt = FxFrameDtSeconds();
				const float ratio = exposure / max(s_eyeExpSm, 1e-6f) - 1.0f;
				float rateUsed = 0.0f;
				if(ratio > kEyeDeadband || ratio < -kEyeDeadband){
					// bright -> always instant; dark -> slow only in the latch
					const float rate = (ratio > 0.0f || !s_eyeDark)
						? kEyeLightRate : kEyeDarkRate;
					rateUsed = rate;
					if(dt > 0.0f){
						float k = 1.0f - expf(-rate * dt);
						s_eyeExpSm += (exposure - s_eyeExpSm) * k;
					}else{
						s_eyeExpSm = exposure;	// paused / bad timer: discrete
					}
				}
				// Inside the deadband exposure HOLDS at the eased value (up to
				// 15% off the raw target - the accepted stability trade); the
				// max() re-asserts the config floor if it was raised live.
				exposure = max(s_eyeExpSm, minExpFloor);
				if(dbglog_throttle("eye_ease"))
					dbglog("[EyeAdapt] ease exp=%.3f tgt=%.3f sm=%.3f dark=%d rate=%.1f/s band=+-%.0f%% luma=%.3f int=%.2f shl=%.2f garage=%.3f",
						exposure, tgtExp, s_eyeExpSm, (int)s_eyeDark, rateUsed,
						kEyeDeadband * 100.0f, sceneLuma, interiorBlend, shelterBlend, garageDampen);
			}
		}

		// --- colorFilterEnable=0 bypass: IDENTITY grade -----------------------
		// The bypass path routes through this tonemap so the frame still gets
		// its sRGB gamma encode; everything downstream must be a no-op:
		//   sceneLuma 0        -> PostGrade adaptive scale 0 => brightness/
		//                         contrast/lift/curve all neutral
		//   blackLift 0        -> no black-level lift
		//   curveP x/y 0       -> PivotCurve bit-exact early-out (see below)
		// Exposure/toe stay on the normal timecycle path so overall brightness
		// matches the graded path — only the timecycle TINT (pass 1) is skipped.
		if(s_tonemapIdentityGrade){
			sceneLuma = 0.0f;
			gradeBrightness = 0.0f;
			gradeContrast = 1.0f;
			gradeLift = 0.0f;
			gradeCurve = 0.0f;
			blackLift = 0.0f;
		}

		// === [Contrast] range-control receipt (change-only, bucketed) ===
		// Mirrors the PostGrade range stage in shaders/include/Tonemap.hlsli:
		// the kTonemapRange* constants there and the kRange*C mirrors below
		// are ONE contract in two languages (C++ cannot share the HLSL
		// constants) - change them together. Fires once per 0.1 amplitude
		// step (time-of-day / weather travel), never per frame; bucket 0
		// logs once when the control disengages (night/interior/cutscene).
		{
			const float kRangeLoC = 0.28f, kRangeHiC = 0.46f;   // == kTonemapRangeLo/Hi
			const float kRangeBlackC = 0.05f, kRangeGainC = 0.45f; // == kTonemapRangeBlack/Gain
			float rangeAmt = (sceneLuma - kRangeLoC) / (kRangeHiC - kRangeLoC);
			rangeAmt = max(0.0f, min(1.0f, rangeAmt));
			static int s_rngBucket = -1;
			const int rb = (int)(rangeAmt * 10.0f + 0.5f);
			if(rb != s_rngBucket){
				s_rngBucket = rb;
				dbglog("[Contrast] range amt=%.2f bp=%.3f gain=%.3f window=[%.2f..%.2f] lift=%.3f ct=%.2f sceneLuma=%.3f",
					rangeAmt, kRangeBlackC * rangeAmt, 1.0f + kRangeGainC * rangeAmt,
					kRangeLoC, kRangeHiC, gradeLift, gradeContrast, sceneLuma);
			}
		}

		if(tonemapLogCounter++ % 3600 == 0){
			extern int16 &CWeather__OldWeatherType;
			extern int16 &CWeather__NewWeatherType;
			extern float &CWeather__InterpolationValue;
			extern uint8 &CClock__ms_nGameClockHours;
			dbglog("[Tonemap] TC sceneLuma=%.3f amb=(%.3f,%.3f,%.3f) dir=(%.3f,%.3f,%.3f) shadow=%d fog=%.0f cloud=%.2f sun=%.2f street=%.2f hour=%d wOld=%d wNew=%d wInterp=%.2f cutscene=%d interior=%d",
				sceneLuma, tc.ambientR, tc.ambientG, tc.ambientB, dirR, dirG, dirB,
				tc.shadowStrength, tc.fogStart, clouds, sunBright, streetLights,
				CClock__ms_nGameClockHours, CWeather__OldWeatherType, CWeather__NewWeatherType, CWeather__InterpolationValue,
				isCutscene, isInterior);
			dbglog("[Tonemap] VAL exp=%.3f toe=%.3f bl=%.4f ct=%.2f br=%.3f lift=%.3f curve=%.2f night=%.2f nfloor=%.2f",
				exposure, toeStrength, blackLift, gradeContrast, gradeBrightness, gradeLift, gradeCurve,
				nightFactor, nightFloor);

			// ---- Lane L1: geometry/transform + every exposure factor ----
			// One line per log slot. The driver projection is the matrix the
			// PBR pipes actually compose WVP with (pipelinecommon
			// pipeGetComposedTransformMatrix); if it disagrees with the live
			// camera's near/far here, a mid-frame camera swap was not
			// restored and the world was drawn with the swapped projection.
			// The ambient block shows which lighting term is zero.
			extern float &CCoronas__LightsMult;
			extern RpLight *&pAmbient;
			RwCamera *diagCam = Scene.camera;
			RwRaster *diagCamRas = diagCam ? RwCameraGetRaster(diagCam) : NULL;
			int diagScrW = 0, diagScrH = 0;
			bool diagScreenKnown = GetScreenSize(&diagScrW, &diagScrH);
			float A   = _RwD3D9D3D9ProjTransform.m[2][2];
			float B32 = _RwD3D9D3D9ProjTransform.m[3][2];
			float pn = (A > 1e-6f) ? -B32/A : -1.0f;
			float pf = (A > 1e-6f && A < 1.0f) ? pn/(1.0f - 1.0f/A) : -1.0f;
			RwRGBAReal pAmb = {0, 0, 0, 0};
			if(pAmbient) pAmb = pAmbient->color;
			dbglog("[Tonemap-L1] cam(n=%.2f f=%.2f) driverProj(n=%.2f f=%.2f A=%.4f) camRas=%p %dx%d trusted=%d %dx%d fb=%dx%d spheremap=%d | ambW=(%.3f,%.3f,%.3f) ambO=(%.3f,%.3f,%.3f) lightsMult=%.2f pAmb=(%.3f,%.3f,%.3f) | baseExp=%.2f carcols=%.3f sunDamp=%.3f garage=%.3f sceneExp=%.3f exp=%.2f auto=%d minE=%.3f maxE=%.3f key=%.2f toe=%.2f tint=(%.2f,%.2f,%.2f)",
				diagCam ? diagCam->nearPlane : -1.0f, diagCam ? diagCam->farPlane : -1.0f,
				pn, pf, A,
				diagCamRas, diagCamRas ? diagCamRas->width : 0, diagCamRas ? diagCamRas->height : 0,
				(int)diagScreenKnown, diagScrW, diagScrH,
				CPostEffects::pRasterFrontBuffer ? RwRasterGetWidth(CPostEffects::pRasterFrontBuffer) : 0,
				CPostEffects::pRasterFrontBuffer ? RwRasterGetHeight(CPostEffects::pRasterFrontBuffer) : 0,
				(int)gRenderingSpheremap,
				(float)CTimeCycle_GetAmbientRed(), (float)CTimeCycle_GetAmbientGreen(), (float)CTimeCycle_GetAmbientBlue(),
				tc.ambientObjR, tc.ambientObjG, tc.ambientObjB,
				CCoronas__LightsMult,
				pAmb.red, pAmb.green, pAmb.blue,
				baseExposure, carcolsAdapt, sunDampen, garageDampen, sceneExposure,
				exposure, (int)autoExposureOn, minExpCfg, maxExpCfg,
				keyStrength,
				toeStrength, red.r, green.g, blue.b);
		}

		// Final finite guard: every factor above is sanitized, but keep the
		// uploaded c5 exposure finite even if a future edit adds an unsanitized
		// multiplier (NaN in c5 blacks out the tonemap).
		exposure = cfFiniteOr(exposure, 1.0f);
		if(!(exposure > 0.0f))
			exposure = 1.0f;

		// [WhiteFrame] receipt: snapshot everything the tonemap draw below
		// consumes, so the bounded white probe can attribute a white frame
		// to the tonemap inputs without re-deriving them at the exit.
		s_wfState.exposure = exposure;
		s_wfState.toe = toeStrength;
		s_wfState.sceneLuma = sceneLuma;
		s_wfState.autoFlag = autoExposureOn ? 1.0f : 0.0f;
		s_wfState.baseExposure = baseExposure;
		s_wfState.sceneExposure = sceneExposure;
		s_wfState.carcolsAdapt = carcolsAdapt;
		s_wfState.sunDampen = sunDampen;
		s_wfState.garageDampen = garageDampen;
		s_wfState.minExp = minExpCfg;
		s_wfState.maxExp = maxExpCfg;
		s_wfState.key = keyStrength;
		s_wfState.blackLift = blackLift;

		// Pack into c5: {exposure, toeStrength, sceneLuma, autoExposureFlag}
		// c5.w is the frame-adaptive exposure flag read by TonemapPass.
		float tonemapP[4] = { exposure, toeStrength, sceneLuma, autoExposureOn ? 1.0f : 0.0f };
		RwD3D9SetPixelShaderConstant(5, tonemapP, 1);

		// Pack into c6: {brightness, contrast, lift, curveBlend} — all timecycle-driven
		float gradeP[4] = { gradeBrightness, gradeContrast, gradeLift, gradeCurve };
		RwD3D9SetPixelShaderConstant(6, gradeP, 1);

		// Pack into c7: {blackLift, minExposure, maxExposure, keyStrength}
		// The auto-exposure clamp + key blend are only read when c5.w >= 0.5.
		// minExpCfg/maxExpCfg were sanitised above (floor, ordering and the
		// neutral-inclusion widening for the frame-adaptive path).
		float blackP[4] = {
			blackLift,
			autoExposureOn ? minExpCfg : 0.0f,
			autoExposureOn ? maxExpCfg : 0.0f,
			autoExposureOn ? keyStrength : 0.0f
		};
		RwD3D9SetPixelShaderConstant(7, blackP, 1);

		// Pack into c8: {curveLows, curveHighs, curveMid, 0} — user pivot
		// curve applied at the TonemapPass OUTPUT (per-channel gain ramp
		// around the mid pivot; bit-exact identity when both intensities
		// are 0). Uploaded here for THIS draw only — other passes (DynamicSky
		// weatherP, screenParams) re-upload their own c8 before theirs.
		// Identity-grade bypass forces both intensities to exact 0.0 so
		// PivotCurve's early-out returns the pixel untouched.
		float curveP[4] = {
			s_tonemapIdentityGrade ? 0.0f : cfFiniteOr(config ? config->tonemapCurveLows : 0.0f, 0.0f),
			s_tonemapIdentityGrade ? 0.0f : cfFiniteOr(config ? config->tonemapCurveHighs : 0.0f, 0.0f),
			cfFiniteOr(config ? config->tonemapCurveMid : 0.5f, 0.5f),
			0.0f
		};
		RwD3D9SetPixelShaderConstant(8, curveP, 1);

		// Bind the frame luminance (s1) for frame-adaptive exposure.
		// The raw s1 sampler writes below bypass the rw cache (no L2 twin):
		// capture the pre-draw sampler state so the CLAMP/LINEAR settings are
		// restored after the draw instead of leaking into later s1 consumers.
		IDirect3DDevice9 *cfDev = d3d9device;
		// Restore is gated on "we wrote s1" (not on all four Gets succeeding):
		// the out-params are pre-seeded with the canonical WRAP/LINEAR values,
		// so a partial Get failure replays the canonical value instead of
		// leaving the CLAMP override behind.
		bool s1SampTouched = false;
		DWORD s1AddrU = D3DTADDRESS_WRAP, s1AddrV = D3DTADDRESS_WRAP;
		DWORD s1Min = D3DTEXF_LINEAR, s1Mag = D3DTEXF_LINEAR;
		if(autoExposureOn && frameLumaTex && cfDev){
			s1SampTouched = true;
			cfDev->GetSamplerState(1, D3DSAMP_ADDRESSU, &s1AddrU);
			cfDev->GetSamplerState(1, D3DSAMP_ADDRESSV, &s1AddrV);
			cfDev->GetSamplerState(1, D3DSAMP_MINFILTER, &s1Min);
			cfDev->GetSamplerState(1, D3DSAMP_MAGFILTER, &s1Mag);
			cfDev->SetTexture(1, frameLumaTex);
			cfDev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			cfDev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			cfDev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			cfDev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		}

		// --- TonemapLUT branch ---
		// tonemapOperator > 0 swaps the Hable/Uncharted2 filmic curve for the
		// LUT operator shader (1-5 = ACES 1.3 / ACES 2.0 / AgX / Frostbite /
		// GT7 — the mapping is owned by TonemapLUT.hlsl); operator 0 keeps this
		// filmic path bit-for-bit. Same s0/s1 + c5-c8 contract as TonemapPass
		// (every constant uploaded above and the s1 auto-exposure bind stay
		// valid for the LUT pass) plus c9 = {operator, 0, 0, 0}. Falls back to
		// the filmic path when the LUT shader is missing (resource lane not
		// landed leaves the handle NULL).
		void *tmPS = tonemapPassPS;
		s_wfState.lutOp = 0;
		if(config && config->tonemapOperator > 0 && FxTonemapLutShader()){
			tmPS = FxTonemapLutShader();
			s_wfState.lutOp = config->tonemapOperator;
			float opP[4] = { (float)config->tonemapOperator, 0.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(9, opP, 1);
			if(dbglog_throttle("fx"))
				dbglog("[FX] TonemapLUT enable: operator=%d ps=%p (operator 0 = filmic)",
					config->tonemapOperator, tmPS);
		}

		// SEH-guarded choke-point: contained fault, override reset on all exits.
		// Shadow-luma receipt brackets the draw: same RT0 before/after, and the
		// sRGB encode only lifts, so post p1 < pre p1 == real shadow darkening.
		// PostGrade has NO separate C++ stage to bracket: it runs INSIDE this
		// one draw (TonemapPass.hlsl main, after the sRGB encode), so this pair
		// already contains its contrast crush. Isolate PostGrade's share by
		// re-running with colorFilterEnable=0 (s_tonemapIdentityGrade): that
		// forces sceneLuma=0 and gradeContrast=1/brightness=lift=curve=0, i.e.
		// PostGrade exactly identity, while exposure/filmic/encode stay live -
		// the post-p1 delta between the two runs is PostGrade (plus the pass-1
		// tint, which that bypass also skips).
		s_wfState.valid = true;
		PostFX_ShadowLumaReceipt("tonemap_pre");
		FxPostWfTonemapInputSample();   // [WhiteFrame] real tonemap-input histogram (RT0, pre-draw)
		guardedIm2DRender(tmPS, rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6, "tonemap");
		UFB_MarkCameraDirty(); // tonemap rendered into the camera raster
		// [WfStage] per-pass luma receipt: grade+tonemap output (camera raster).
		// Splits a white exit into "tonemap/operator produced white" (this
		// sample white while cf_grade / in p99 is dark) vs "a downstream pass
		// produced white" (this sample normal, exit white). Bounded inside
		// FxPostWfStageSample (wfDue frames only, slot/line cap).
		FxPostWfStageSample("cf_tonemap");
		PostFX_ShadowLumaReceipt("tonemap_post");
		if(cfDev){
			if(s1SampTouched){
				cfDev->SetSamplerState(1, D3DSAMP_ADDRESSU, s1AddrU);
				cfDev->SetSamplerState(1, D3DSAMP_ADDRESSV, s1AddrV);
				cfDev->SetSamplerState(1, D3DSAMP_MINFILTER, s1Min);
				cfDev->SetSamplerState(1, D3DSAMP_MAGFILTER, s1Mag);
			}
			cfDev->SetTexture(1, NULL);
		}
	}

	// Restore all render states (match ColourFilter_PC pattern + FOG=TRUE).
	// Coverage verified: this restores every rw-cached state written above
	// (texture filter, fog, ztest, zwrite, texture raster, vertex alpha,
	// src/dest blend). The ImmediateModeRenderStatesStore/ReStore idiom is
	// deliberately NOT used here: RunFrameExposure -> RenderLumaPass already
	// nests that same game-side state block, so an outer Store would be
	// clobbered by the inner ReStore and this function would exit with the
	// immediate-mode set instead of the canonical one. The s1 raw sampler
	// state is captured/restored above; stage-0 raster goes through the
	// NULL -> flush -> raw-clear doctrine below.
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	// Commit the stage-0 NULL to the rw driver cache (applied[] + device)
	// BEFORE the raw device clear below. Without the flush the cache can keep
	// applied[]=pRasterFrontBuffer while the raw clear leaves the device
	// unbound; a later pass that re-requests the FB then sees a value no-op
	// flush and samples an unbound stage 0 (white texel -> whiteout).
	_rwD3D9RenderStateFlushCache();
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);

	// Full D3D9 pipeline cleanup after tonemap pass
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		dev->SetTexture(0, NULL);
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		RwD3D9SetPixelShader(NULL);
		RwD3D9SetVertexShader(NULL);
	}
	// Restore the pre-pass scissor (rect then enable, only the slots captured).
	if(cfScDev){
		if(cfHaveScissorRect)
			cfScDev->SetScissorRect(&cfOldScissorRect);
		if(cfHaveScissorEnable)
			cfScDev->SetRenderState(D3DRS_SCISSORTESTENABLE, cfOldScissorEnable);
	}
}
