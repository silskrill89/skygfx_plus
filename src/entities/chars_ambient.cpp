#include "skygfx.h"
#include "chars.h"
#include "chars_ambient.h"
#include "chars_shared.h"
#include "diagnostics.h"
#include <math.h>

extern RwRGBAReal &DirectionalLightColourForFrame;
static RwRGBAReal s_frameAmb = { 0.0f, 0.0f, 0.0f, 1.0f };

// RW's D3D9 renderer re-uploads a light's colour to fixed-function state only
// when RpLightSetColor (0x751A90) sees the colour change and sets the light's
// dirty flag ([light+3]=1). Direct light->color writes (the old
// `pAmbient->color = ...` / `pDirect->color = ...` assignments) left the flag
// unset, so FFP kept the stale uploaded colour (airport cutscene flicker).
// Every colour write below goes through this helper.
static void chars_SetLightColor(RpLight *light, const RwRGBAReal &c)
{
	if(!light)
		return;
	RwRGBAReal local = c;
	RpLightSetColor(light, &local);
}

// pipeline_ambient.cpp: game-frame-frozen game ambient (GameAmbientThisFrame).
// PipelineAmbientObserveGameAmbient feeds a game-owned pAmbient value (our
// pre-override save) into the frame max; PipelineAmbientFrozenGameAmbient
// returns the ONE value every caller of the frame gets.
extern void PipelineAmbientObserveGameAmbient(const RwRGBAReal &gameOwned);
extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);

// main_lights.cpp (intro-flash lane 2): the canonical cutscene light state,
// asserted at the game's per-entity choke points (0x735D90/0x735D30/
// 0x735C70) and at frame start. Self-gating (raw ms_running + sticky hold,
// no-op under legacyFaithful), compare-before-write (steady state = zero
// writes) and SEH-guarded. Used by this TU's Leave paths so a span that
// crosses INTO a cutscene hands the light back to the canonical state
// instead of restoring the Enter-time per-atomic game values - restoring
// those would reinstate exactly the per-entity churn the fix removes.
extern void CutsceneLight_Enforce(const char *writer);

struct CharsFrameAmbKey
{
	bool  interior;
	float ambR, ambG, ambB;		// CTimeCycle::m_CurrentColours world ambient
	float objR, objG, objB;		// ... object ambient
	float lightsMult;		// CCoronas::LightsMult
	short skyTopR, skyTopG, skyTopB;	// ... sky, for the night clamp
	short skyBotR, skyBotG, skyBotB;
	// R2: the game-frame-frozen game ambient. VanillaGuard inside
	// GetTimecycleAmbientPBR() raises against it, so when it moves while the
	// timecycle/LightsMult/interior key holds, the cached base is stale
	// (receipt match=0). Include it so frozen changes re-derive the base.
	float frozenR, frozenG, frozenB;
};
static CharsFrameAmbKey s_frameAmbKey;

// Every m_CurrentColours input GetTimecycleAmbientPBR() reads (ambient,
// object ambient, sky for the clamp) plus LightsMult and the interior flag.
// pAmbient is NOT a key input: the game's per-entity pAmbient alternates
// 0.000 <-> X between ped spans of the same rendered frame (23:40 log), which
// used to re-derive this cache on every Enter and made `out` flip
// 0.202 <-> 0.274. The game-ambient side is now frozen per game frame in
// pipeline_ambient.cpp (GameAmbientThisFrame), so the remaining inputs only
// change at the frame/timecycle boundary.
static bool chars_frameAmbNeedsUpdate(bool interior, const RwRGBAReal &frozen)
{
	extern float &CCoronas__LightsMult;
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	if(!s_frameAmbValid || s_frameAmbKey.interior != interior)
		return true;
	if(s_frameAmbKey.frozenR != frozen.red || s_frameAmbKey.frozenG != frozen.green ||
	   s_frameAmbKey.frozenB != frozen.blue)
		return true;
	if(s_frameAmbKey.ambR != tc.ambientR || s_frameAmbKey.ambG != tc.ambientG ||
	   s_frameAmbKey.ambB != tc.ambientB)
		return true;
	if(s_frameAmbKey.objR != tc.ambientObjR || s_frameAmbKey.objG != tc.ambientObjG ||
	   s_frameAmbKey.objB != tc.ambientObjB)
		return true;
	if(s_frameAmbKey.lightsMult != CCoronas__LightsMult)
		return true;
	if(s_frameAmbKey.skyTopR != tc.skyTopR || s_frameAmbKey.skyTopG != tc.skyTopG ||
	   s_frameAmbKey.skyTopB != tc.skyTopB || s_frameAmbKey.skyBotR != tc.skyBotR ||
	   s_frameAmbKey.skyBotG != tc.skyBotG || s_frameAmbKey.skyBotB != tc.skyBotB)
		return true;
	return false;
}

static void chars_frameAmbStoreKey(bool interior, const RwRGBAReal &frozen)
{
	extern float &CCoronas__LightsMult;
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	s_frameAmbKey.interior = interior;
	s_frameAmbKey.frozenR = frozen.red; s_frameAmbKey.frozenG = frozen.green; s_frameAmbKey.frozenB = frozen.blue;
	s_frameAmbKey.ambR = tc.ambientR; s_frameAmbKey.ambG = tc.ambientG; s_frameAmbKey.ambB = tc.ambientB;
	s_frameAmbKey.objR = tc.ambientObjR; s_frameAmbKey.objG = tc.ambientObjG; s_frameAmbKey.objB = tc.ambientObjB;
	s_frameAmbKey.lightsMult = CCoronas__LightsMult;
	s_frameAmbKey.skyTopR = tc.skyTopR; s_frameAmbKey.skyTopG = tc.skyTopG; s_frameAmbKey.skyTopB = tc.skyTopB;
	s_frameAmbKey.skyBotR = tc.skyBotR; s_frameAmbKey.skyBotG = tc.skyBotG; s_frameAmbKey.skyBotB = tc.skyBotB;
}


// ---------------------------------------------------------------------------
// Shared ped ambient owner.
//
// ONE ambient value per frame for every ped draw, no matter which of the two
// ped callbacks runs: the clump span below and myDefaultCallback's skin
// branch (main.cpp) both Enter/Leave this owner, and only the outermost Enter
// touches pAmbient. The value is GetTimecycleAmbientPBR() - the same helper
// buildingPipe and vehiclePipe upload - so peds carry the same ambient as the
// rest of the scene. (The old max() against ambientObj made peds 3-4x
// brighter than the world: obj=(0.737) vs final=(0.202) in the log.)
//
// pAmbient is both INPUT (GetTimecycleAmbient's zero guard) and OUTPUT here,
// which is how brightness used to alternate between states: the value was
// re-derived from an override we had written ourselves. The outermost Enter
// saves the game's pAmbient before deriving, so the derivation can never feed
// on its own output.
// ---------------------------------------------------------------------------
static int s_pedAmbDepth = 0;
static bool s_pedAmbSavedValid = false;
static RwRGBAReal s_pedAmbSaved = { 0.0f, 0.0f, 0.0f, 1.0f };
// True between the override write (chars_SetLightColor(pAmbient, applied)) and its restore
// in Leave. pipeline_ambient.cpp consults this (via the accessor below) so
// the game-ambient frame latch never ingests our own output.
static bool s_pedAmbWritten = false;
// Cutscene-owner backstop edge receipt (intro-flash lane 3): bounded like
// chars_contract's [PedCutLight] (cap 8 / session, diag gate). The shipped
// callers all gate on chars_cutsceneLightNoop / pedCutsceneLightNoop, so
// this line firing means an UNGATED caller reached the owner during a
// cutscene - a wiring regression, not routine traffic.
static bool s_ownerCutPrev = false;
static int  s_ownerCutLog = 0;

bool chars_PedAmbientOverrideWritten(void)
{
	return s_pedAmbWritten;
}

// Ambient safety range for the value written to pAmbient. A NaN channel in
// SM3.0 propagates as black (or garbage white via vertex clamps), and a
// negative/overbright channel is not a valid ambient. The ordered tests are
// false for NaN, so they double as the NaN filter (same idiom as
// bldSanitizeAmbient / treeAlpha_ambient).
static const float kPedAmbMax = 1.5f;

static float chars_SanitizeAmbChannel(float v)
{
	if(!(v >= 0.0f))
		return 0.0f;	// NaN, negative, -inf
	if(v > kPedAmbMax)
		return kPedAmbMax;	// overbright, +inf
	return v;
}

static void chars_SanitizeAmbient(RwRGBAReal &c)
{
	c.red   = chars_SanitizeAmbChannel(c.red);
	c.green = chars_SanitizeAmbChannel(c.green);
	c.blue  = chars_SanitizeAmbChannel(c.blue);
}

// Channel-wise max (never lowers a channel), clamped to [0, kPedAmbMax].
// Local twin of pipeline_ambient.cpp's RaiseAmbientTo(): that one is static to
// its TU, and this file owns only the ped application, not the chain.
static void chars_RaiseAmbient(RwRGBAReal &c, const RwRGBAReal &other)
{
	if(other.red   > c.red)   c.red   = other.red;
	if(other.green > c.green) c.green = other.green;
	if(other.blue  > c.blue)  c.blue  = other.blue;
	chars_SanitizeAmbient(c);
}

// Bounded [PedAmbient] receipt: in = game ambient replaced, out = value
// written, src = which side of the parity max supplied the written value
// (game = vanilla floor raised it, tc = timecycle-derived base stood).
//
// Emission budget: ONE line per kPedAmbientWindowMs window (plus one line at
// the very first span), so at most 300 lines / 10 min regardless of ped count.
// The line is the [PedAmbient] change receipt when out/frozen/src changed in
// the window, otherwise a [PedAmbientSum] summary (span count, in/out
// min..max, distinct in/out values, out-flip count).
//
// `in` is deliberately NOT a change trigger: the game's per-entity pAmbient
// alternates 0.000 <-> X between spans of the same rendered frame (the
// documented flip that the frame-frozen raise exists for), so keying the
// change receipt on `in` fired on every span (222k lines / 9 min, 05:58 log).
// `in` is still recorded whenever it is logged and reported in the summary.
static const double kPedAmbientWindowMs = 2000.0;

// Change baseline (values at the last [PedAmbient] line).
static bool s_pedAmbientLoggedValid = false;
static RwRGBAReal s_pedAmbientLoggedOut = { 0.0f, 0.0f, 0.0f, 1.0f };
static RwRGBAReal s_pedAmbientLoggedFrozen = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool s_pedAmbientLoggedSrcGame = false;
static double s_pedAmbientLastEmitMs = 0.0;

// Per-window statistics for [PedAmbientSum] (bounded: 8 distinct values kept,
// overflow is only counted).
struct PedAmbUniq
{
	RwRGBAReal v[8];
	unsigned n;
	unsigned overflow;	// distinct values beyond the 8 stored
};
static unsigned s_pedAmbSumCount = 0;
static unsigned s_pedAmbSumFlips = 0;
static bool s_pedAmbPrevOutValid = false;
static RwRGBAReal s_pedAmbPrevOut = { 0.0f, 0.0f, 0.0f, 1.0f };
static float s_pedAmbMinIn = 0.0f, s_pedAmbMaxIn = 0.0f;
static float s_pedAmbMinOut = 0.0f, s_pedAmbMaxOut = 0.0f;
static PedAmbUniq s_pedAmbUniqIn = { { { 0 } }, 0, 0 };
static PedAmbUniq s_pedAmbUniqOut = { { { 0 } }, 0, 0 };

// CTimer::m_snTimeInMilliseconds (0xB7CB84), same probe as pipeline_ambient's
// GameFrameTick: the game frame tick for the [PedAmbient] receipt.
static unsigned int chars_GameFrameTick(void)
{
	return (unsigned int)*(volatile unsigned int*)0xB7CB84;
}

static bool chars_AmbRgbEq(const RwRGBAReal &a, const RwRGBAReal &b)
{
	return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static float chars_AmbMinChan(const RwRGBAReal &a)
{
	float m = a.red;
	if(a.green < m) m = a.green;
	if(a.blue  < m) m = a.blue;
	return m;
}

static float chars_AmbMaxChan(const RwRGBAReal &a)
{
	float m = a.red;
	if(a.green > m) m = a.green;
	if(a.blue  > m) m = a.blue;
	return m;
}

static void chars_PedAmbUniqAdd(PedAmbUniq &u, const RwRGBAReal &v)
{
	for(unsigned i = 0; i < u.n; ++i)
		if(chars_AmbRgbEq(u.v[i], v))
			return;
	if(u.n < 8)
		u.v[u.n++] = v;
	else
		++u.overflow;
}

static void chars_PedAmbSumReset(float inMin, float inMax, float outMin, float outMax)
{
	s_pedAmbSumCount = 1;
	s_pedAmbSumFlips = 0;
	s_pedAmbMinIn = inMin; s_pedAmbMaxIn = inMax;
	s_pedAmbMinOut = outMin; s_pedAmbMaxOut = outMax;
	s_pedAmbUniqIn.n = 0; s_pedAmbUniqIn.overflow = 0;
	s_pedAmbUniqOut.n = 0; s_pedAmbUniqOut.overflow = 0;
}

// Feed one span into the bounded receipt. `in` is recorded but never a change
// trigger (see comment above).
static void chars_PedAmbientReceipt(const RwRGBAReal &in, const RwRGBAReal &out,
	const RwRGBAReal &frozen, bool srcGame, unsigned int tick)
{
	const double now = perfNow();
	const float inMin = chars_AmbMinChan(in), inMax = chars_AmbMaxChan(in);
	const float outMin = chars_AmbMinChan(out), outMax = chars_AmbMaxChan(out);
	if(s_pedAmbSumCount == 0){
		chars_PedAmbSumReset(inMin, inMax, outMin, outMax);
		s_pedAmbPrevOut = out;
	}else{
		++s_pedAmbSumCount;
		if(inMin < s_pedAmbMinIn)   s_pedAmbMinIn = inMin;
		if(inMax > s_pedAmbMaxIn)   s_pedAmbMaxIn = inMax;
		if(outMin < s_pedAmbMinOut) s_pedAmbMinOut = outMin;
		if(outMax > s_pedAmbMaxOut) s_pedAmbMaxOut = outMax;
		if(s_pedAmbPrevOutValid && !chars_AmbRgbEq(s_pedAmbPrevOut, out))
			++s_pedAmbSumFlips;
		s_pedAmbPrevOut = out;
		s_pedAmbPrevOutValid = true;
	}
	chars_PedAmbUniqAdd(s_pedAmbUniqIn, in);
	chars_PedAmbUniqAdd(s_pedAmbUniqOut, out);

	const bool changed = !s_pedAmbientLoggedValid ||
		!chars_AmbRgbEq(out, s_pedAmbientLoggedOut) ||
		!chars_AmbRgbEq(frozen, s_pedAmbientLoggedFrozen) ||
		srcGame != s_pedAmbientLoggedSrcGame;
	const bool window = !s_pedAmbientLoggedValid ||
		(now - s_pedAmbientLastEmitMs) >= kPedAmbientWindowMs;
	if(!window)
		return;
	if(changed || !s_pedAmbientLoggedValid){
		dbglog("[PedAmbient] in=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) src=%s frozen=(%.3f,%.3f,%.3f) tick=%u n=%u flips=%u",
			in.red, in.green, in.blue,
			out.red, out.green, out.blue,
			srcGame ? "game" : "tc",
			frozen.red, frozen.green, frozen.blue,
			tick, s_pedAmbSumCount, s_pedAmbSumFlips);
		s_pedAmbientLoggedOut = out;
		s_pedAmbientLoggedFrozen = frozen;
		s_pedAmbientLoggedSrcGame = srcGame;
		s_pedAmbientLoggedValid = true;
	}else{
		dbglog("[PedAmbientSum] n=%u in=[%.3f..%.3f] out=[%.3f..%.3f] uniqIn=%u uniqOut=%u flips=%u src=%s out=(%.3f,%.3f,%.3f) frozen=(%.3f,%.3f,%.3f) tick=%u",
			s_pedAmbSumCount, s_pedAmbMinIn, s_pedAmbMaxIn, s_pedAmbMinOut, s_pedAmbMaxOut,
			s_pedAmbUniqIn.n,
			s_pedAmbUniqOut.n,
			s_pedAmbSumFlips, srcGame ? "game" : "tc",
			out.red, out.green, out.blue,
			frozen.red, frozen.green, frozen.blue,
			tick);
	}
	s_pedAmbientLastEmitMs = now;
	s_pedAmbSumCount = 0;
	// keep prevOut across windows so a flip straddling the boundary still counts
	s_pedAmbPrevOutValid = true;
	s_pedAmbPrevOut = out;
}

// Span-scoped directional fill (pedLight* knobs) + directional activation
// stabilisation, saved/restored exactly like pAmbient above: only the
// outermost Enter touches pDirect and only its Leave restores it.
// pDirect's heading is the frame LTM `at` - the vector every light consumer
// reads (pipelinecommon.cpp pipeUploadLightDirection) - and the CJ flicker
// run (01:20:34-44) showed the heading flipping between passes (dir0 between
// the interior vertical override (-0.020,-0.020,1.000) and the outdoor
// (-0.650,0.406,-0.643)) while the ambient was already constant, so the
// frameAt is owned by the span too: Enter captures colour/flags/heading and
// Leave hands all three back verbatim.
static bool s_pedFillApplied = false;
static RwRGBAReal s_pedFillSavedColor = { 1.0f, 1.0f, 1.0f, 1.0f };
static RwV3d s_pedFillSavedDir = { 0.0f, 1.0f, 0.0f };
static RwV3d s_pedFillDir = { 0.0f, 1.0f, 0.0f };
static float s_pedFillCol[3] = { 0.0f, 0.0f, 0.0f };
static int s_pedFillSavedFlags = 0;
// Frame the saved heading belongs to. Leave only stamps s_pedFillSavedDir
// back when pDirect still hangs off THIS frame: if the game re-parented the
// light mid-span, the new frame owns its own heading and stamping our old
// one onto it would be a lie (the old frame is simply abandoned).
static RwFrame *s_pedFillFrame = NULL;
// Publish-before-write mutation bits (same fault rule as s_pedFillApplied):
// set TRUE before the write so a fault inside it still leaves chars_PedFillLeave
// a debt to undo. They also decide the cost of the Leave: a field Enter
// mutated is always written back, a field Enter never touched is written only
// when the live value moved (i.e. only to undo a mid-span foreign write).
static bool s_pedFillWroteColor = false;
static bool s_pedFillWroteFlags = false;
static bool s_pedFillWroteDir = false;

// [PedFillPerf] - per-span cost receipt for chars_PedFillEnter/Leave. One
// line per kPedFillPerfWindowMs while ped spans run, so bounded (~6/min).
// colS/flagS/dirS are the writes the compare-before-write rule skipped;
// dirW>0 counts spans where a foreign write landed INSIDE the span and the
// heading pin had to undo it (the mid-span change the pin exists for).
static const double kPedFillPerfWindowMs = 10000.0;
static unsigned s_fillSpans = 0;
static unsigned s_fillColW = 0, s_fillColS = 0;
static unsigned s_fillFlagW = 0, s_fillFlagS = 0;
static unsigned s_fillDirW = 0, s_fillDirS = 0;
static unsigned s_fillFrameSwap = 0;
static double s_fillLastEmitMs = 0.0;
static bool s_fillPerfValid = false;

// Exact float compare: NaN != NaN, so a poisoned field always reads as
// "differs" and the restore write runs (fail-safe direction).
static bool chars_FillColEq(const RwRGBAReal &a, const RwRGBAReal &b)
{
	return a.red == b.red && a.green == b.green &&
	       a.blue == b.blue && a.alpha == b.alpha;
}

static bool chars_FillDirEq(const RwV3d &a, const RwV3d &b)
{
	return a.x == b.x && a.y == b.y && a.z == b.z;
}

// Finite filter for the hand-edited INI fill knobs: NaN/+-inf -> 0 (a
// non-finite multiplier would write NaN into pDirect->color and poison the
// lighting upload for every frame until Leave). Finite values are passed
// through unchanged (default behaviour identical).
static float chars_FiniteOrZero(float v)
{
	if(!(v >= -1e30f && v <= 1e30f))
		return 0.0f;
	return v;
}

// Bounded [PedDirect] receipt: first 16 spans unconditionally, then only on
// pDirect state change (col / flags / frameAt), capped at 128 lines/session.
// col  = pDirect->color after the span (game-driven; the knobs fill may
//        have multiplied it),
// flags= = pDirect light flags after the span (proves the span-local
//        rpLIGHTLIGHTATOMICS activation firing),
// frameAt= = the pDirect frame's LTM `at` (heading) after the span
// (dir0-style heading toggle proof: (-0.020,-0.020,1.000) interior override
// vs (-0.650,0.406,-0.643) outdoor). rw=1: every colour write in this TU
// goes through chars_SetLightColor so the RW dirty flag is set for FFP.
//
// Burst gate (startup-issues-audit C-4): change-only gating on its own let
// the first cutscene spend the WHOLE session budget in 0.27 s - fresh run
// 02:14:23.228-.494, n=1..128, ticks 3305..3569, ctx=cutscene only - and
// left zero receipts for the remaining 76 s of the session, so no
// ctx=gameplay line existed to verify the span contract against. Past the
// first kPedDirectBurst lines a line now also needs a NEW game tick AND
// >= kPedDirectWindowMs since the previous line: a burst costs 16 + 1 lines
// instead of 128 and the rest of the budget spreads over the session (>= 4
// change-lines/s). kPedDirectCap stays the session backstop, and ONE
// [PedDirectSum] line marks the moment it was reached so the silence that
// follows is attributable instead of reading as a dead receipt.
static const int    kPedDirectCap      = 128;
static const int    kPedDirectBurst    = 16;
static const double kPedDirectWindowMs = 250.0;

static int s_pedDirectLogged = 0;
static int s_pedDirectSuppressed = 0;	// changed states seen but not logged
static bool s_pedDirectSumLogged = false;
static bool s_pedDirectStateValid = false;
static unsigned int s_pedDirectLastTick = 0;
static double s_pedDirectLastEmitMs = 0.0;
static const char *s_pedDirectLastCtx = "gameplay";
static RwUInt32 s_pedDirectStateFlags = 0;
static RwRGBAReal s_pedDirectStateCol = { 0.0f, 0.0f, 0.0f, 0.0f };
static RwV3d s_pedDirectStateDir = { 0.0f, 0.0f, 0.0f };

static void chars_PedDirectReceipt(const RwV3d &at)
{
	if(!pDirect)
		return;
	const char *ctx = CCutsceneMgr__ms_running ? "cutscene" : "gameplay";
	const RwUInt32 flagsNow = (RwUInt32)RpLightGetFlags(pDirect);
	const bool changed = !s_pedDirectStateValid ||
		flagsNow != s_pedDirectStateFlags ||
		pDirect->color.red   != s_pedDirectStateCol.red ||
		pDirect->color.green != s_pedDirectStateCol.green ||
		pDirect->color.blue  != s_pedDirectStateCol.blue ||
		at.x != s_pedDirectStateDir.x || at.y != s_pedDirectStateDir.y ||
		at.z != s_pedDirectStateDir.z;
	const bool burst = s_pedDirectLogged < kPedDirectBurst;
	if(!burst && !changed)
		return;	// unchanged state: never eligible past the burst
	const unsigned int tick = chars_GameFrameTick();
	const double now = perfNow();
	if(!burst && (tick == s_pedDirectLastTick ||
	   (now - s_pedDirectLastEmitMs) < kPedDirectWindowMs)){
		++s_pedDirectSuppressed;	// C-4: a burst must not burn the budget
		return;
	}
	if(s_pedDirectLogged >= kPedDirectCap){
		if(!s_pedDirectSumLogged){
			s_pedDirectSumLogged = true;
			dbglog("[PedDirectSum] cap=%d suppressed=%d ctx=%s tick=%u note=budget_exhausted",
				kPedDirectCap, s_pedDirectSuppressed, s_pedDirectLastCtx,
				s_pedDirectLastTick);
		}
		++s_pedDirectSuppressed;
		return;
	}
	++s_pedDirectLogged;
	dbglog("[PedDirect] n=%d ctx=%s col=(%.3f,%.3f,%.3f) flags=%d frameAt=(%.3f,%.3f,%.3f) rw=1 amb=(%.3f,%.3f,%.3f) area=%d cutscene=%d depth=%d tick=%u",
		s_pedDirectLogged,
		ctx,
		pDirect->color.red, pDirect->color.green, pDirect->color.blue,
		(int)flagsNow,
		at.x, at.y, at.z,
		pAmbient ? pAmbient->color.red : -1.0f,
		pAmbient ? pAmbient->color.green : -1.0f,
		pAmbient ? pAmbient->color.blue : -1.0f,
		CGame__currArea ? *CGame__currArea : -1,
		CCutsceneMgr__ms_running ? 1 : 0,
		s_pedAmbDepth,
		tick);
	s_pedDirectStateFlags = flagsNow;
	s_pedDirectStateCol = pDirect->color;
	s_pedDirectStateDir = at;
	s_pedDirectStateValid = true;
	s_pedDirectLastTick = tick;
	s_pedDirectLastEmitMs = now;
	s_pedDirectLastCtx = ctx;
}

static void chars_PedFillEnter(void)
{
	if(!config || !pDirect)
		return;
	float fr = chars_FiniteOrZero(config->pedLightR * config->pedLightMult);
	float fg = chars_FiniteOrZero(config->pedLightG * config->pedLightMult);
	float fb = chars_FiniteOrZero(config->pedLightB * config->pedLightMult);
	const bool knobsActive = !(fr == 0.0f && fg == 0.0f && fb == 0.0f);
	// Airport/cutscene whiteout fix: the old cutsceneStabilize branch raised
	// pDirect->color to DirectionalLightColourForFrame (.996 vs game .498).
	// PBR building/vehicle callbacks read pDirect->color directly
	// (pipeUploadLightColorForcePS), so that DOUBLED all building/sky lighting
	// and blew interior walls/ceiling to white (screenshots 23:25, build
	// 2,735,616). pDirect's colour is now game-driven only; the ~0.5x FFP
	// flicker was the stale RW dirty flag from direct light->color writes and
	// is fixed by chars_SetLightColor (RpLightSetColor). The
	// rpLIGHTLIGHTATOMICS activation is span-local and runs for EVERY ped span
	// (gameplay interiors included - the 2026-12-26 CJ flicker class); the
	// colour/heading are only ever written by the knobs fill below.
	RwFrame *frame = RpLightGetFrame(pDirect);
	RwMatrix *ltm = frame ? RwFrameGetLTM(frame) : NULL;

	s_pedFillSavedColor = pDirect->color;
	s_pedFillSavedDir = ltm ? ltm->at : s_pedFillSavedDir;
	s_pedFillSavedFlags = RpLightGetFlags(pDirect);
	s_pedFillFrame = frame;
	// Mutation bits reset WITH the saves and BEFORE the debt flag: a fault
	// before the first write must leave Leave nothing to undo, and a stale
	// `true` left by the previous span must never force a needless write.
	s_pedFillWroteColor = false;
	s_pedFillWroteFlags = false;
	s_pedFillWroteDir = false;
	// Publish the debt BEFORE the first mutation: a fault between the write
	// and the end of this function must still be undone by
	// chars_PedFillLeave (via the span abort/SEH cleanup), otherwise pDirect
	// and the light frame stay overridden for the session.
	s_pedFillApplied = true;
	++s_fillSpans;

	if(knobsActive && ltm){
		RwV3d dir = { config->pedLightDirX, config->pedLightDirY, config->pedLightDirZ };
		float len = sqrtf(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);
		if(len > 1e-6f && len < 1e30f){	// ordered tests also reject NaN / inf
			dir.x /= len;
			dir.y /= len;
			dir.z /= len;
		}else
			dir = s_pedFillSavedDir;	// zero/invalid heading: keep the current one
		s_pedFillDir = dir;
		// Compare before write: the knobs are inert in the shipping INI
		// (pedLight* absent -> all zero), and even when active a re-assert of
		// the value already in the LTM only buys an RW dirty-flag churn.
		if(!chars_FillDirEq(dir, ltm->at)){
			s_pedFillWroteDir = true;	// publish before the write
			ltm->at = dir;
		}
		RwRGBAReal fill = pDirect->color;
		fill.red   = chars_FiniteOrZero(fill.red   * fr);
		fill.green = chars_FiniteOrZero(fill.green * fg);
		fill.blue  = chars_FiniteOrZero(fill.blue  * fb);
		if(!chars_FillColEq(fill, pDirect->color)){
			s_pedFillWroteColor = true;	// publish before the write
			chars_SetLightColor(pDirect, fill);
		}
	}else{
		s_pedFillDir = s_pedFillSavedDir;
	}

	// Span-local activation (gameplay + cutscene): keep the directional light
	// active for the span's draws if the game's per-entity lighting setup left
	// it deactivated (rpLIGHTLIGHTATOMICS clear = FFP loses the whole direct
	// term = the sporadic dark frames). The light colour is NEVER raised here:
	// pDirect->color stays exactly as the game set it, so PBR pipes that read
	// pDirect directly are not double-lit; the [PedDirect] receipt's col
	// equals the game colour unless the knobs fill ran.
	if(!(s_pedFillSavedFlags & rpLIGHTLIGHTATOMICS)){
		s_pedFillWroteFlags = true;	// publish before the write
		RpLightSetFlags(pDirect, s_pedFillSavedFlags | rpLIGHTLIGHTATOMICS);
	}

	chars_PedDirectReceipt(ltm ? ltm->at : s_pedFillSavedDir);

	s_pedFillCol[0] = pDirect->color.red;
	s_pedFillCol[1] = pDirect->color.green;
	s_pedFillCol[2] = pDirect->color.blue;
}

// One bounded line per kPedFillPerfWindowMs (first Leave seeds it), so the
// per-span cost of the save/restore is measurable on the next run instead of
// being argued from code.
static void chars_PedFillPerfReceipt(void)
{
	const double now = perfNow();
	if(s_fillPerfValid && (now - s_fillLastEmitMs) < kPedFillPerfWindowMs)
		return;
	s_fillPerfValid = true;
	s_fillLastEmitMs = now;
	dbglog("[PedFillPerf] spans=%u colW=%u colS=%u flagW=%u flagS=%u dirW=%u dirS=%u frameSwap=%u",
		s_fillSpans, s_fillColW, s_fillColS, s_fillFlagW, s_fillFlagS,
		s_fillDirW, s_fillDirS, s_fillFrameSwap);
	s_fillSpans = 0;
	s_fillColW = s_fillColS = 0;
	s_fillFlagW = s_fillFlagS = 0;
	s_fillDirW = s_fillDirS = 0;
	s_fillFrameSwap = 0;
}

static void chars_PedFillLeave(void)
{
	if(!s_pedFillApplied)
		return;
	s_pedFillApplied = false;
	if(!pDirect)
		return;
	// Cutscene (intro-flash lane 3): assert-only hand-back. Restoring the
	// Enter-time per-atomic colour/flags/heading would reinstate the
	// per-entity churn the canonical light state exists to remove, so the
	// span instead re-asserts the canonical state (compare-before-write
	// inside CutsceneLight_Enforce: zero writes when nothing moved, and it
	// still works when lane 2's detours fail closed because it is a direct
	// call, not a hook). Covers the documented crossing case - a span opened
	// in gameplay whose Leave runs after CCutsceneMgr__ms_running rose (the
	// contract's "still owes" path); spans opened IN a cutscene never reach
	// this TU (chars_contract gate). [PedFillPerf] still counts the span so
	// the window totals stay honest; the field W/S counters are not
	// incremented because no restore was attempted.
	if(CCutsceneMgr__ms_running){
		CutsceneLight_Enforce("spanfill");
		s_pedFillFrame = NULL;
		s_pedFillWroteColor = false;
		s_pedFillWroteFlags = false;
		s_pedFillWroteDir = false;
		chars_PedFillPerfReceipt();
		return;
	}
	// The span owns the pDirect state for its draws: hand back the
	// Enter-time colour, light flags and frame heading. This covers the
	// zero-knob stabilisation path (flags activation + heading restore)
	// as well as the knobs fill (colour + heading), so a game write that
	// lands mid-span does not survive the Leave with a span-pinned value.
	//
	// Field-by-field, write only what needs writing (perf):
	//   - a field Enter MUTATED is written back unconditionally: our own
	//     write may still be parked on the RW dirty flag even when a foreign
	//     write coincidentally put the saved value back in the field;
	//   - a field Enter never touched is written only when the live value
	//     differs from the saved one, i.e. only to undo a mid-span foreign
	//     write. Nothing moved during the span (the common case) then issues
	//     ZERO RpLightSetColor / RpLightSetFlags / LTM stores instead of the
	//     three it used to issue unconditionally - worth having at the
	//     190,596 spans / 94.8 s (~2.0k spans/s) measured in the fresh log.
	const RwRGBAReal &live = pDirect->color;
	if(s_pedFillWroteColor || !chars_FillColEq(live, s_pedFillSavedColor)){
		chars_SetLightColor(pDirect, s_pedFillSavedColor);
		++s_fillColW;
	}else
		++s_fillColS;

	const RwUInt32 flagsNow = (RwUInt32)RpLightGetFlags(pDirect);
	if(s_pedFillWroteFlags || flagsNow != (RwUInt32)s_pedFillSavedFlags){
		RpLightSetFlags(pDirect, s_pedFillSavedFlags);
		++s_fillFlagW;
	}else
		++s_fillFlagS;

	RwFrame *frame = RpLightGetFrame(pDirect);
	if(frame == s_pedFillFrame && frame){
		RwMatrix *ltm = RwFrameGetLTM(frame);
		if(ltm){
			if(s_pedFillWroteDir || !chars_FillDirEq(ltm->at, s_pedFillSavedDir)){
				ltm->at = s_pedFillSavedDir;
				++s_fillDirW;
			}else
				++s_fillDirS;
		}
	}else if(frame != s_pedFillFrame){
		// Light re-parented mid-span: the new frame owns its heading now,
		// never stamp our old one on it.
		++s_fillFrameSwap;
	}
	s_pedFillFrame = NULL;

	chars_PedFillPerfReceipt();
}

// buildingPipe.cpp: the world ambient the building pipe uploaded this frame
// (bldSanitizeAmbient(GetTimecycleAmbientPBR())). Read-only here - the
// [PedAmb] receipt compares the ped value against it so a drift between the
// two pipes shows up in the log instead of being inferred.
extern RwRGBAReal buildingAmbient;

void chars_PedAmbientEnter(void)
{
	if(!pAmbient)
		return;
	if(chars_lf())
		return;	// P7: legacyFaithful leaves pAmbient to the game's lighting chain
	if(s_pedAmbDepth++ > 0)
		return;	// nested (skin branch inside the span): outermost owns it
	// Cutscene backstop (intro-flash lane 3): while the canonical light
	// state (main_lights.cpp) owns pDirect/pAmbient at the per-entity choke
	// points, this TU must not be a second pAmbient writer. Every shipped
	// caller already gates on chars_cutsceneLightNoop /
	// pedCutsceneLightNoop, so this only trips for an ungated caller.
	// Depth was incremented FIRST: the paired Leave still balances (it
	// decrements to 0 and, with no save taken, skips the restore), exactly
	// like the chars_lf() contract - but unlike the lf early return this
	// cannot strand an outer span's depth when a nested pair runs inside a
	// cutscene. Gameplay path byte-identical (flag false).
	if(CCutsceneMgr__ms_running){
		if(!s_ownerCutPrev && s_ownerCutLog < 8 && g_diagLevel < 2){
			s_ownerCutLog++;
			dbglog("[PedCutLight] path=owner enter=skip depth=%d (ungated caller during cutscene)", s_pedAmbDepth);
		}
		s_ownerCutPrev = true;
		return;
	}
	s_ownerCutPrev = false;
	s_pedAmbSaved = pAmbient->color;
	s_pedAmbSavedValid = true;
	// Feed the game's per-entity value (saved before any override) into the
	// pipeline's game-frame maximum; GameAmbientThisFrame serves one frozen
	// value per game frame, so the first span of a frame does not latch a
	// transient 0.000 and the second span's X still reaches the next frame.
	PipelineAmbientObserveGameAmbient(s_pedAmbSaved);

	// R2: the frozen game ambient is a base input (VanillaGuard raises against
	// it), so read it BEFORE the cache check and include it in the key. A
	// frozen change while timecycle/LightsMult/interior hold must re-derive.
	const RwRGBAReal frozenAmb = PipelineAmbientFrozenGameAmbient();

	// Interior is part of the signature: the interior colour set is the frozen
	// local light and must never be mixed with an exterior value. The value is
	// applied indoors too - the world (buildingPipe) uploads the same helper,
	// so peds and scene stay equal in both cases.
	bool interior = CGame__currArea && *CGame__currArea != 0;
	if(chars_frameAmbNeedsUpdate(interior, frozenAmb)){
		s_frameAmb = GetTimecycleAmbientPBR();
		chars_frameAmbStoreKey(interior, frozenAmb);
		s_frameAmbValid = true;
	}

	// ONE throttled receipt: in = the game ambient we replaced, out = the value
	// written to pAmbient (the world-shared base, raised to in if below it),
	// world = a fresh derivation in this call, bld = what buildingPipe
	// uploaded. match compares the derived base against world (same inputs ->
	// same value, so 0 means the cache served a stale value) and raise says
	// the vanilla-parity max moved the written value above that base; bld is
	// informational - the building update order is not fixed, so it can lag
	// one frame at a weather/interior transition. A regression returns as
	// `out` alternating between two values while `in` and `interior` stay put.
	//
	// world is derived BEFORE the override write below: GameAmbientThisFrame
	// skips live pAmbient reads while our override is written (see
	// chars_PedAmbientOverrideWritten), so deriving after the write would
	// simply see the frozen value with no live observation for this frame.
	const bool receipt = dbglog_throttle("ped_amb_shared");
	RwRGBAReal world = s_frameAmb;
	if(receipt)
		world = GetTimecycleAmbientPBR();

	// The mod may brighten peds, never darken them below what the game would
	// draw. For peds the vanilla reference is the per-entity pAmbient value
	// CPed::SetupLighting writes (SetLightColoursForPedsCarsAndObjects,
	// 0x735D90). That live value alternates 0.000 <-> X between spans of the
	// same rendered frame in interiors (23:40 log), so raising against the
	// per-span save re-created the 0.202 <-> 0.274 flip. Raise against the
	// game-frame-frozen value instead (PipelineAmbientFrozenGameAmbient ==
	// GameAmbientThisFrame, the reference VanillaGuard uses): every span of
	// a frame writes the identical value while the frame max keeps it never
	// below the game's own ambient (one frame of lag at most).
	// The base stays pure (s_frameAmb) so the cache and the receipt's match=
	// keep their meaning; only the written value is raised.
	RwRGBAReal base = s_frameAmb;
	chars_SanitizeAmbient(base);
	RwRGBAReal gameAmb = PipelineAmbientFrozenGameAmbient();
	chars_SanitizeAmbient(gameAmb);
	RwRGBAReal applied = base;
	chars_RaiseAmbient(applied, gameAmb);
	const int raised = (applied.red   != base.red ||
	                    applied.green != base.green ||
	                    applied.blue  != base.blue) ? 1 : 0;
	// alpha is not an ambient channel and GetTimecycleAmbient leaves it
	// indeterminate; hand the game's alpha back instead of copying garbage.
	applied.alpha = s_pedAmbSaved.alpha;
	const bool srcGame = raised != 0;

	chars_SetLightColor(pAmbient, applied);
	s_pedAmbWritten = true;

	chars_PedAmbientReceipt(s_pedAmbSaved, applied, gameAmb, srcGame, chars_GameFrameTick());

	// Ped-specific directional fill + activation stabilisation, span-scoped:
	// pDirect is saved here and handed back in chars_PedAmbientLeave for EVERY
	// span (gameplay interiors included - the CJ flicker fix). Zero knobs
	// never touch the colour/heading; the span still holds the directional
	// ACTIVE for its draws. The knobs fill adds the colour/direction override
	// on top; Leave restores the Enter-time colour/flags/heading verbatim.
	chars_PedFillEnter();

	if(receipt){
		// match compares the DERIVED base against world (stale cache), raise
		// says the vanilla-parity max moved the written value above it.
		int match = (s_frameAmb.red == world.red &&
		             s_frameAmb.green == world.green &&
		             s_frameAmb.blue == world.blue) ? 1 : 0;
		if(s_pedFillApplied)
			dbglog("[PedAmb] frame=%u interior=%d in=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) world=(%.3f,%.3f,%.3f) bld=(%.3f,%.3f,%.3f) match=%d raise=%d frozen=(%.3f,%.3f,%.3f) tick=%u fill=(%.3f,%.3f,%.3f) fillDir=(%.3f,%.3f,%.3f)",
				s_pedAmbFrame, interior ? 1 : 0,
				s_pedAmbSaved.red, s_pedAmbSaved.green, s_pedAmbSaved.blue,
				pAmbient->color.red, pAmbient->color.green, pAmbient->color.blue,
				world.red, world.green, world.blue,
				buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
				match, raised,
				gameAmb.red, gameAmb.green, gameAmb.blue,
				chars_GameFrameTick(),
				s_pedFillCol[0], s_pedFillCol[1], s_pedFillCol[2],
				s_pedFillDir.x, s_pedFillDir.y, s_pedFillDir.z);
		else
			dbglog("[PedAmb] frame=%u interior=%d in=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) world=(%.3f,%.3f,%.3f) bld=(%.3f,%.3f,%.3f) match=%d raise=%d frozen=(%.3f,%.3f,%.3f) tick=%u",
				s_pedAmbFrame, interior ? 1 : 0,
				s_pedAmbSaved.red, s_pedAmbSaved.green, s_pedAmbSaved.blue,
				pAmbient->color.red, pAmbient->color.green, pAmbient->color.blue,
				world.red, world.green, world.blue,
				buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
				match, raised,
				gameAmb.red, gameAmb.green, gameAmb.blue,
				chars_GameFrameTick());
	}
}

void chars_PedAmbientLeave(void)
{
	// No legacyFaithful early return here: Enter only increments
	// s_pedAmbDepth when it actually writes the override (it gates on
	// chars_lf() BEFORE the increment), so with legacyFaithful on from the
	// start the depth is 0 and this is already a no-op. Returning early on a
	// live mid-span toggle instead stranded the depth at 1, left pAmbient /
	// pDirect overridden and leaked s_pedAmbSavedValid for the session.
	if(s_pedAmbDepth == 0)
		return;
	if(--s_pedAmbDepth > 0)
		return;
	// Cutscene (intro-flash lane 3): never reinstate the Enter-time
	// per-entity game value - that restore is what handed the churn back to
	// the next draw. The canonical state (main_lights.cpp, asserted at
	// SetAmbientColours/RemoveLighting right after this span) owns pAmbient
	// now; chars_PedFillLeave below asserts it for pDirect. Everything else
	// (written flag, fill debt, saved-valid) is released exactly as in
	// gameplay, so depth/written balance and the chars_contract pairing are
	// untouched. Same raw probe as chars_contract's chars_cutsceneLightNoop.
	if(CCutsceneMgr__ms_running){
		s_pedAmbWritten = false;
		chars_PedFillLeave();
		s_pedAmbSavedValid = false;
		return;
	}
	if(pAmbient && s_pedAmbSavedValid)
		chars_SetLightColor(pAmbient, s_pedAmbSaved);
	s_pedAmbWritten = false;
	chars_PedFillLeave();
	s_pedAmbSavedValid = false;
}
