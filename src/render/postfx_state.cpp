// =============================================================================
// postfx_state.cpp - game-global bindings, menu guard, Im2D overrides and the
// IV facade, split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: none of the moved
// definitions was static; the shared declarations (_RwD3D9D3D9ViewTransform /
// _RwD3D9D3D9ProjTransform, FxTonemapLutShader, DrawNormalBufferToTexture,
// DrawPipeChain) moved verbatim into postfx_internal.h.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"

Imf &CPostEffects::ms_imf = *(Imf*)0xC40150;

WRAPPER void CPostEffects::DarknessFilter(uint8 alpha) { EAXJMP(0x702F00); }
WRAPPER void CPostEffects::Grain(int strengh, bool generate) { EAXJMP(0x7037C0); }
WRAPPER void CPostEffects::SpeedFX(float) { EAXJMP(0x7030A0); }
RwRaster *&CPostEffects::pRasterFrontBuffer = *(RwRaster**)0xC402D8;
float &CPostEffects::m_fInfraredVisionFilterRadius = *(float*)0x8D50B8;
RwRaster *&CPostEffects::m_pGrainRaster = *(RwRaster**)0xC402B0;
WRAPPER void CPostEffects::InfraredVision(RwRGBA color1, RwRGBA color2) { EAXJMP(0x703F80); }
WRAPPER void CPostEffects::ImmediateModeRenderStatesStore(void) { EAXJMP(0x700CC0); }
WRAPPER void CPostEffects::ImmediateModeRenderStatesSet(void) { EAXJMP(0x700D70); }
WRAPPER void CPostEffects::ImmediateModeRenderStatesReStore(void) { EAXJMP(0x700E00); }
WRAPPER void CPostEffects::SetFilterMainColour(RwRaster *raster, RwRGBA color) { EAXJMP(0x703520); }
WRAPPER void CPostEffects::DrawQuad(float x1, float y1, float x2, float y2, uchar r, uchar g, uchar b, uchar alpha, RwRaster *ras) { EAXJMP(0x700EC0); }
WRAPPER void CPostEffects::NightVision(RwRGBA color) { EAXJMP(0x7011C0); }
WRAPPER void CPostEffects::ColourFilter(RwRGBA rgb1, RwRGBA rgb2) { EAXJMP(0x703650); }
float &CPostEffects::m_fNightVisionSwitchOnFXCount = *(float*)0xC40300;
int &CPostEffects::m_InfraredVisionGrainStrength = *(int*)0x8D50B4;
int &CPostEffects::m_NightVisionGrainStrength = *(int*)0x8D50A8;
bool &CPostEffects::m_bInfraredVision = *(bool*)0xC402B9;

bool &CPostEffects::m_bDisableAllPostEffect = *(bool*)0xC402CF;

bool &CPostEffects::m_bColorEnable = *(bool*)0x8D518C;
int &CPostEffects::m_colourLeftUOffset = *(int*)0x8D5150;
int &CPostEffects::m_colourRightUOffset = *(int*)0x8D5154;
int &CPostEffects::m_colourTopVOffset = *(int*)0x8D5158;
int &CPostEffects::m_colourBottomVOffset = *(int*)0x8D515C;
float &CPostEffects::m_colour1Multiplier = *(float*)0x8D5160;
float &CPostEffects::m_colour2Multiplier = *(float*)0x8D5164;
float &CPostEffects::SCREEN_EXTRA_MULT_CHANGE_RATE = *(float*)0x8D5168;
float &CPostEffects::SCREEN_EXTRA_MULT_BASE_CAP = *(float*)0x8D516C;
float &CPostEffects::SCREEN_EXTRA_MULT_BASE_MULT = *(float*)0x8D5170;

bool &CPostEffects::m_bRadiosity = *(bool*)0xC402CC;
bool &CPostEffects::m_bRadiosityDebug = *(bool*)0xC402CD;
int &CPostEffects::m_RadiosityFilterPasses = *(int*)0x8D510C;
int &CPostEffects::m_RadiosityRenderPasses = *(int*)0x8D5110;
int &CPostEffects::m_RadiosityIntensityLimit = *(int*)0x8D5114;
int &CPostEffects::m_RadiosityIntensity = *(int*)0x8D5118;
bool &CPostEffects::m_bRadiosityBypassTimeCycleIntensityLimit = *(bool*)0xC402CE;
int &CPostEffects::m_RadiosityFilterUCorrection = *(int*)0x8D511C;
int &CPostEffects::m_RadiosityFilterVCorrection = *(int*)0x8D5120;

bool &CPostEffects::m_bDarknessFilter = *(bool*)0xC402C4;
int &CPostEffects::m_DarknessFilterAlpha = *(int*)0x8D5204;
int &CPostEffects::m_DarknessFilterAlphaDefault = *(int*)0x8D50F4;
int &CPostEffects::m_DarknessFilterRadiosityIntensityLimit = *(int*)0x8D50F8;

bool &CPostEffects::m_bCCTV = *(bool*)0xC402C5;
bool &CPostEffects::m_bFog = *(bool*)0xC402C6;
bool &CPostEffects::m_bNightVision = *(bool*)0xC402B8;
bool &CPostEffects::m_bHeatHazeFX = *(bool*)0xC402BA;
bool &CPostEffects::m_bHeatHazeMaskModeTest = *(bool*)0xC402BB;
bool &CPostEffects::m_bGrainEnable = *(bool*)0xC402B4;
bool &CPostEffects::m_waterEnable = *(bool*)0xC402D3;

bool &CPostEffects::m_bSpeedFX = *(bool*)0x8D5100;
bool &CPostEffects::m_bSpeedFXTestMode = *(bool*)0xC402C7;
uint8 &CPostEffects::m_SpeedFXAlpha = *(uint8*)0x8D5104;

/* My own */
bool CPostEffects::m_bBlurColourFilter = true;
bool CPostEffects::m_bYCbCrFilter = false;
float CPostEffects::m_lumaScale = 219.0f/255.0f;
float CPostEffects::m_lumaOffset = 16.0f/255.0f;
float CPostEffects::m_cbScale = 1.23f;
float CPostEffects::m_cbOffset = 0.0f;
float CPostEffects::m_crScale = 1.23f;
float CPostEffects::m_crOffset = 0.0f;
/////
///// Menu state guard — skip expensive PostFX during menus/loading/pause
/////
/////
///// Deterministic sticky cutscene visual gate (intro-flash fix,
///// docs/reports/intro-flash-exec-postfx.md). ONE source of truth for "the
///// cutscene postfx policy is engaged": the raw CCutsceneMgr__ms_running goes
///// false for one frame (measured >=0.39 s, SysDump cut=0 03:59:57.030 ->
///// PedDirect cutscene=1 03:59:57.419) at cutscene subscene boundaries
///// (prolog1->prolog3, area 14->0). That gap used to open the whole gameplay
///// postfx set (SSAO/Bloom/IVGrade/MB/HeightFog/GodRays/WfStage) for the gap
///// frames - a one-frame look flip at every boundary. The latch engages on
///// the raw flag and holds kPostFxCsGateHoldMs of WALL-CLOCK after the last
///// raw-true frame: frame-time based hysteresis so any number of calls per
///// frame cannot drain the hold early (GetTickCount subtraction is
///// wrap-safe), and the clear happens only when the cutscene truly ended
///// (hold overlaps the end fade; invisible in practice). 750 ms > the
///// measured 0.39 s boundary gap with margin.
/////
static const unsigned kPostFxCsGateHoldMs = 750;
static bool     s_csGateActive  = false; // sticky latch (policy engaged)
static unsigned s_csGateOffTick = 0;     // GetTickCount of first raw-false frame while held
static bool     s_csGateReceipted = false; // edge-receipt bookkeeping (GateUpdate)

// ---- OUTPUT debounce (brightness-flicker fix, crash-042008-forensics §11) --
// The latch above is the CANDIDATE state; what every consumer sees (the
// cutscene exposure pin at postfx_colourfilter_modern.cpp:359/486, the menu
// guard, the pass gates) is the PUBLISHED state below, which only follows the
// candidate once the candidate has held still this long. Session evidence:
// [CutsceneGate] release 04:15:42.574 -> re-engage 04:15:42.640, 66 ms apart,
// flipping exposure 0.797 <-> 0.382 (a 2.0-2.1x whole-frame brightness step
// one frame wide). 300 ms sits in the dispatched 250-400 ms band: ~4.5x the
// measured 66 ms blip, so a blip can never switch exposure policy, while a
// true cutscene still pins within one debounce window (one late pin, never a
// flash). The hold above is untouched: release still needs kPostFxCsGateHoldMs
// of raw-false FIRST, so a real cutscene end takes hold+debounce (1050 ms).
static const unsigned kPostFxCsGateDebounceMs = 300;
static bool     s_csGateCandidate = false; // latch decision (pre-debounce)
static bool     s_csGateOut = false;       // published state (all consumers)
static unsigned s_csGateStableTick = 0;    // GetTickCount of last candidate change
static bool     s_csGateDebPending = false; // GateUpdate announced a held switch

bool PostFxCutsceneActive(void)
{
	if(CCutsceneMgr__ms_running){
		s_csGateActive = true;
		s_csGateOffTick = 0;
	}else if(s_csGateActive){
		unsigned now = GetTickCount();
		if(s_csGateOffTick == 0)
			s_csGateOffTick = now;
		else if(now - s_csGateOffTick >= kPostFxCsGateHoldMs){
			s_csGateActive = false;
			s_csGateOffTick = 0;
		}
	}
	// Debounce stage: publish the candidate only after it has been stable for
	// kPostFxCsGateDebounceMs of wall-clock (GetTickCount subtraction is
	// wrap-safe). A candidate that flips back inside the window (the 66 ms
	// blip) never reaches s_csGateOut, so no consumer ever sees the flip.
	// Safe to call any number of times per frame: only the first call after
	// the window expires performs the switch.
	const bool cand = s_csGateActive;
	if(cand != s_csGateCandidate){
		s_csGateCandidate = cand;
		s_csGateStableTick = GetTickCount();
	}else if(s_csGateOut != s_csGateCandidate &&
	         GetTickCount() - s_csGateStableTick >= kPostFxCsGateDebounceMs){
		s_csGateOut = s_csGateCandidate;
	}
	return s_csGateOut;
}

// Once-per-frame refresh point (ColourFilter_switch entry) + bounded proof
// receipts: edge lines on engage/release and a throttled HOLD line while the
// latch spans a raw-false subscene gap. PostFxCutsceneActive() itself never
// logs, so every pass can query it freely.
void PostFxCutsceneGateUpdate(void)
{
	const bool raw = CCutsceneMgr__ms_running != 0;
	const bool act = PostFxCutsceneActive();
	// Did the published state just cross an edge this pass? Captured BEFORE
	// the engage/release receipts below update s_csGateReceipted.
	const bool edge = (act && !s_csGateReceipted) || (!act && s_csGateReceipted);
	if(act && !s_csGateReceipted){
		s_csGateReceipted = true;
		dbglog("[CutsceneGate] engage raw=%d holdMs=%u (sticky cutscene postfx policy on)",
			(int)raw, kPostFxCsGateHoldMs);
	}else if(!act && s_csGateReceipted){
		s_csGateReceipted = false;
		dbglog("[CutsceneGate] release raw=0 holdMs=%u (cutscene truly ended, gameplay postfx resume)",
			kPostFxCsGateHoldMs);
	}else if(act && !raw && dbglog_throttle("csgate_hold")){
		dbglog("[CutsceneGate] hold raw=0 gapMs=%u holdMs=%u (subscene boundary frame suppressed)",
			s_csGateOffTick ? (GetTickCount() - s_csGateOffTick) : 0u, kPostFxCsGateHoldMs);
	}
	// Debounce receipts (bounded, change-only, throttled on the shared
	// csgate_deb tag): "held" while a candidate switch is being waited out,
	// "dropped" when the candidate returns to the published state before the
	// window expires - i.e. the receipt that proves the 66 ms blip was
	// absorbed without a single unpinned tonemap frame. The engage/release
	// lines above stay edge-exact on the PUBLISHED state, so a dropped blip
	// prints no release/engage pair at all (that absence is the fix).
	if(s_csGateCandidate != act){
		s_csGateDebPending = true;
		if(dbglog_throttle("csgate_deb"))
			dbglog("[CutsceneGate] debounce held cand=%d out=%d stableMs=%u/%u (policy switch deferred)",
				(int)s_csGateCandidate, (int)act,
				GetTickCount() - s_csGateStableTick, kPostFxCsGateDebounceMs);
	}else if(s_csGateDebPending){
		s_csGateDebPending = false;
		if(!edge && dbglog_throttle("csgate_deb"))
			dbglog("[CutsceneGate] debounce dropped cand=%d out=%d (candidate blip shorter than %u ms, exposure policy never flipped)",
				(int)s_csGateCandidate, (int)act, kPostFxCsGateDebounceMs);
	}
}

bool IsGameInMenuOrPaused() {
	// Cutscene term is the sticky latch, not the raw flag (intro-flash fix):
	// the raw ms_running gap at subscene boundaries must not flip this gate.
	return CMenuManager__m_bMenuActive || PostFxCutsceneActive() || CPostEffects::m_bDisableAllPostEffect;
}

/////
///// Im2D overrides
/////


int overrideColorMod = -1;
int overrideAlphaMod = -1;
void *overrideIm2dPixelShader = NULL;
void InitSSAOResources(void);

void Im2DColorModulationHook(RwUInt32 stage, RwUInt32 type, RwUInt32 value)
{
	if(overrideColorMod >= 0)
		RwD3D9SetTextureStageState(stage, type, overrideColorMod);
	else
		RwD3D9SetTextureStageState(stage, type, value);
}
void Im2DAlphaModulationHook(RwUInt32 stage, RwUInt32 type, RwUInt32 value)
{
	if(overrideAlphaMod >= 0)
		RwD3D9SetTextureStageState(stage, type, overrideAlphaMod);
	else
		RwD3D9SetTextureStageState(stage, type, value);
}

void
Im2dSetPixelShader_hook(void *ps)
{
	// Pass-through when no override is active (legacyFaithful): the game's
	// own requested shader (the hook site pushes its argument) must reach
	// RwD3D9SetPixelShader unchanged. Previously the hook always bound
	// overrideIm2dPixelShader, so outside our passes (NULL) it silently
	// dropped every vanilla Im2D shader request - the same asymmetry the
	// colour/alpha modulation hooks already avoid.
	if(overrideIm2dPixelShader)
		RwD3D9SetPixelShader(overrideIm2dPixelShader);
	else
		RwD3D9SetPixelShader(ps);
}
