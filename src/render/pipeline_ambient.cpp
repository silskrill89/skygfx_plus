// pipeline_ambient.cpp - the shared timecycle ambient chain (one
// implementation per stage) plus the [AmbChain] receipt.
// Split from pipelinecommon.cpp (pure move); declarations in skygfx.h.
#include "pipeline_ambient.h"
#include "diagnostics.h"
#include <math.h>

// ============================================================
// Shared timecycle lighting — single source of truth for all pipelines
// ============================================================
// Ambient pipeline (each stage has exactly ONE implementation):
//   1 TimecycleRead  raw timecycle ambient * lightsMult * 0.85
//   2 ZeroGuard      channel-max with the game's ambient this frame when
//                    the timecycle ambient is dim relative to it
//                    (< kZeroGuardGameAmbientFraction of game ambient)
//   3 NightCeiling   ClampAmbientToSky: ambient <= sky luminance
//   4 BaseFloor      LiftAmbientToFloor(ambientFloor)      [exterior]
//   4b VanillaGuard  channel-max with the game's own ambient this frame
//                    (day or night) - the mod may brighten, never darken
//                    below vanilla (see RaiseAmbientToVanilla)
//   5 PbrFloor       NightCeiling again, VanillaGuard again, then
//                    LiftAmbientToFloor(pbrAmbientFloor)   [PBR only]
// GetTimecycleAmbient() runs 1-4b; GetTimecycleAmbientPBR() adds 5.
// The floor is the true LAST stage of the PBR path: a floor that a later
// stage can cut is not a floor. With the lift before the ceiling re-assert,
// pbrAmbientFloor>0 returned DARKER than pbrAmbientFloor=0 whenever the
// ceiling cut more than the lift added (night sample: 0.871 lum -> ceiling
// 0.107 -> vanilla guard ~0.10, below both floors). A floor only raises, so
// it can never break the never-below-vanilla law; it may exceed the night
// ceiling by design - the explicit anti-black knob outranks the already
// relaxed (kNightAmbientFloor) sky law.
// The two floor knobs are distinct config values but share the one
// LiftAmbientToFloor() implementation.
//
// CCoronas__LightsMult is applied ONCE, in stage 1 (weather.cpp applies it
// separately to the sun scalar). No upload site multiplies ambient by it
// again - the earlier "applied at upload time" note described a plan, not
// this code, and following it would double-apply the multiplier.
extern float &CCoronas__LightsMult;   // defined by the game (buildingPipe.cpp)

// ============================================================
// RETIRED legacy chain (kept, not removed): s_tcAmbient / s_lightsMult,
// GetTimecycleAmbientRaw(), GetLightsMult() and UpdateTimecycleLighting().
// Verified ZERO callers in src/ (only comments mention them; skygfx.h still
// declares the entry points). UpdateTimecycleLighting() is deliberately never
// called (see buildingPipe.cpp) - GetTimecycleAmbient() reads the live
// timecycle instead, so the statics stay {0,0,0}/1.0. The accessors are kept
// because skygfx.h exposes them; the update body is retired below. Do NOT
// re-wire this chain without deleting the live-timecycle read in stage 1, or
// the two sources would disagree.
// ============================================================
static RwRGBAReal s_tcAmbient = {0, 0, 0, 0};   // pure timecycle ambient (no multiplier)
static float s_lightsMult = 1.0f;                 // CCoronas__LightsMult

// Rec.709 luminance - the ONE dot product every ambient stage uses.
static float
ColourLuminance(float r, float g, float b)
{
	return 0.2126f*r + 0.7152f*g + 0.0722f*b;
}

static float
AmbientLuminance(const RwRGBAReal &c)
{
	return ColourLuminance(c.red, c.green, c.blue);
}

// Interior exemption: the night law is a SKY law and the floor is an outdoor
// floor - indoors the room is lit by lamps + prelight geometry, not the sky.
// PARITY-5 interiorAmbientFix: 0 = no exemption (vanilla PC clamps indoors
// too).
static bool
AmbientIsInterior(void)
{
	if(!config || !config->interiorAmbientFix)
		return false;
	// Null guard matches the other readers (chars.cpp:1418, weather.cpp:381):
	// the pointer is a fixed game address today, but a stale/null global must
	// read as "exterior", not fault.
	return CGame__currArea && *CGame__currArea != 0;
}

// Ordered finite test (false for NaN). Same idiom as pipeline_transform's
// pipeXfFinite; no CRT call.
static bool
AmbientChannelFinite(float v)
{
	return v <= 1e30f && v >= -1e30f;
}

// The ONE additive floor: lift luminance to floorLum, clamped per channel at
// 1. Additive (not scaling) so a true zero can still be lifted. floorLum <= 0
// is a no-op, so callers need no separate gate. The gate is NaN-safe
// (`!(x > 0)` is true for NaN, unlike `x <= 0`) and bounded above: a corrupt
// non-finite/absurd config value must not turn the lift into NaN.
static void
LiftAmbientToFloor(RwRGBAReal &c, float floorLum)
{
	if(!(floorLum > 0.0f) || !(floorLum <= 1e6f))
		return;
	const float lum = AmbientLuminance(c);
	if(lum >= floorLum)
		return;
	const float add = floorLum - lum;
	c.red   = min(c.red   + add, 1.0f);
	c.green = min(c.green + add, 1.0f);
	c.blue  = min(c.blue  + add, 1.0f);
}

// Channel-wise max (never lowers a channel) - the zero-ambient guard.
static void
RaiseAmbientTo(RwRGBAReal &c, const RwRGBAReal &other)
{
	if(other.red   > c.red)   c.red   = other.red;
	if(other.green > c.green) c.green = other.green;
	if(other.blue  > c.blue)  c.blue  = other.blue;
}

// ============================================================
// Night brightness law — no material may out-shine the sky from
// ambient/IBL alone; only lights (directional sun/moon, Forward+
// tiled point lights, emissives) may exceed it.
// Single shared choke point: GetTimecycleAmbient() feeds buildings
// (via GetTimecycleAmbientPBR -> buildingAmbient -> VS c4/PS c24),
// vehicles (uploadLights / PS c24), peds (pAmbient override in
// main.cpp) and neoCarpipe — so every pipe inherits the ceiling.
// ============================================================
// Night ambient floor for the sky ceiling. k = skyL/ambL is unbounded below:
// at night skyL is only a few thousandths, so k crushed ambient to a few
// percent of its value and geometry rendered near-black while emissive
// sprites still drew. Keep at least this fraction of the ambient at night.
// In daylight k is ~1 (the clamp only fires when ambL > skyL), so daytime
// output is unchanged. 0.35 = night geometry stays visible without letting
// ambient fully out-shine the sky.
static const float kNightAmbientFloor = 0.35f;

// Day-release window (the ceiling fade): skyL <= kNightSkyStart is full
// night (fade t = 0), skyL >= kNightSkyEnd is full day (ceiling is a no-op).
// The vanilla guard does not use this window - it applies day and night.
static const float kNightSkyStart = 0.25f;
static const float kNightSkyEnd   = 0.45f;

// Sky luminance the player sees: zenith (skyTop) + horizon (skyBot), the same
// timecycle values the game draws the sky from (gta.h CColourSet).
static float
SkyLuminance(void)
{
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	const float topL = ColourLuminance((float)tc.skyTopR, (float)tc.skyTopG, (float)tc.skyTopB) / 255.0f;
	const float botL = ColourLuminance((float)tc.skyBotR, (float)tc.skyBotG, (float)tc.skyBotB) / 255.0f;
	return 0.5f * (topL + botL);
}

static void
ClampAmbientToSky(RwRGBAReal &c)
{
	if(!config)
		return;
	// Two lineages, one law: ambientNightClamp is this tree's original gate
	// (default 1), ambientClampEnable is the sibling lineage's toggle for the
	// same night ceiling (default 0). Either one enables it, so each tree's
	// default keeps its current behavior.
	if(!config->ambientNightClamp && !config->ambientClampEnable)
		return;
	// Interior exemption: indoors the sky is not the light source and the
	// interior colour set keeps skyTop/skyBot near black while the room is
	// lit by lamps + prelight geometry. Clamping to that (non-)sky crushed
	// the whole interior to k~0.06 of its ambient (log: k=0.058
	// skyL=0.012 ambL=0.202), i.e. the "interior pitch black, HUD fine"
	// report. The night law is a SKY law - skip it where there is no sky.
	if(AmbientIsInterior())
		return;
	const float skyL = SkyLuminance();
	const float ambL = AmbientLuminance(c);
	if(ambL <= skyL)
		return;                    // already <= sky (normal daytime case: factor = 1)
	// < 1/255 => timecycle not populated yet (startup frame) or a black
	// interior set: never derive k from a zero sky (k would be 0 and the
	// ambient black). Use the night floor instead.
	const float kRaw = (skyL > 0.003f) ? skyL / ambL : 0.0f;
	// Night floor: keep a visible fraction of the ambient even when the sky
	// is tiny. This intentionally relaxes the strict "ambient <= sky" law at
	// night so unlit geometry does not go near-black.
	float k = (kRaw < kNightAmbientFloor) ? kNightAmbientFloor : kRaw;
	// Day release: as the sky itself brightens, fade the clamp out so a
	// bright-sky frame can never be changed by this (factor -> 1 by skyL=0.45).
	if(skyL >= kNightSkyEnd)
		return;
	float t = (skyL - kNightSkyStart) / (kNightSkyEnd - kNightSkyStart);
	if(t < 0.0f) t = 0.0f;
	if(t > 1.0f) t = 1.0f;
	k = k + (1.0f - k) * t;
	c.red   *= k;
	c.green *= k;
	c.blue  *= k;
	if(dbglog_throttle("night_ceiling"))
		dbglog("[PBR-Ambient] night ceiling k=%.3f skyL=%.3f ambL=%.3f", k, skyL, ambL);
}

// ============================================================
// A2 - overcast-day ambient cap toward the sky (plan A2,
// docs/reports/building-sky-code-fix.md).
//
// The night ceiling (ClampAmbientToSky) wants ambient <= sky but releases by
// skyL 0.45, and ApplyVanillaGuard then maxes the result straight back to the
// game's object ambient - so in overcast DAYLIGHT (weather 16 keeps
// Amb_Obj=186 / Dir=255 while skyTop drops to 80) final ambient sits at
// 0.65-0.80 against a visible sky of ~0.31: buildings read ~2x brighter than
// the sky they are lit by (report 3a/3e). This cap re-asserts the mod's
// "ambient never out-shines the sky" law for that ONE gated case, measured
// against the PRE-lift sky (g_bldSkyRefL) so the A1 sky lift cannot loosen
// it. It is the only stage allowed to lower ambient, and only here.
//
// Gates (all must hold, else this path is bit-identical to before):
//   g_bldSkyGate > 0 - weather.cpp A1 gate: clock 08-17, low-chroma
//                      overcast sky, skyL > 0.25, not legacyFaithful, not a
//                      cutscene (it is 0 at night, on blue weather 0, in
//                      altTimecyc mode and on every early return);
//   exterior         - interiors have no sky to measure against.
// The cut is scaled by the gate strength so the weather-16 -> weather-0
// blend ramps the cap off instead of popping it.
// ============================================================
extern float g_bldSkyGate;	// weather.cpp: A1 gate strength, 0..1
extern float g_bldSkyRefL;	// weather.cpp: pre-lift sky luminance, Rec.709

static const float kOvercastAmbCap = 1.25f;	// cap = 1.25 x pre-lift skyL

static void
CapAmbientToOvercastSky(RwRGBAReal &c)
{
	if(!(g_bldSkyGate > 0.0f))
		return;		// night / blue sky / cutscene / legacyFaithful: untouched
	if(AmbientIsInterior())
		return;		// no sky indoors
	const float skyL = g_bldSkyRefL;
	if(!(skyL > 0.05f))
		return;
	const float ambL = AmbientLuminance(c);
	const float cap = kOvercastAmbCap * skyL;
	if(!(ambL > cap))
		return;		// already under the cap (clear-weather case)
	float k = cap / ambL;		// < 1: cut every channel proportionally
	k = 1.0f + (k - 1.0f) * g_bldSkyGate;	// ramp with gate strength
	// Non-finite/absurd guard: never hand a poisoned factor downstream
	// (NaN would render as black on the SM3.0 constant path).
	if(!(k > 0.0f) || !(k <= 1.0f))
		return;
	c.red   *= k;
	c.green *= k;
	c.blue  *= k;
	if(dbglog_throttle("bldsky_cap"))
		dbglog("[Overcast] A2 ambient cap k=%.3f gate=%.2f skyL=%.3f ambL=%.3f -> (%.3f,%.3f,%.3f)",
		       k, g_bldSkyGate, skyL, ambL, c.red, c.green, c.blue);
}

// VanillaGuard - the last raising stage before the opt-in PBR floor (which
// only raises further, so it can never undo this guard).
//
// The mod may BRIGHTEN the game's ambient, never darken it below what the
// game itself applies. Without this the stages stack downward: the extra
// x0.85 attenuation (no Rockstar counterpart) lowers the raw ambient, then
// the night ceiling can cut the result, i.e. down to ~30% of what vanilla
// renders with - the black world geometry at night. A per-channel max can
// only raise, so every frame already at or above the game ambient stays
// bit-identical and no frame can ever darken.
//
// Runs at ANY time of day. The old night-only gate (skyL < kNightSkyEnd)
// left dawn uncovered: at skyL ~0.62 the ceiling has already released its
// clamp, yet PBR ambient was 0.202 against pAmbient 0.306 (-34%). Raising
// to the game ambient is the floor we want in daylight too, and it cannot
// undo the ceiling's day release because it never lowers a channel.
//
// Reference: GameAmbientThisFrame(), never the live pAmbient. Our own
// ped/world overrides write pAmbient during the frame (chars_PedAmbientEnter,
// main.cpp skin branch), so a derivation reading the live global would feed
// on its own output - the input/output trap chars.cpp documents for peds.
// The frame-frozen game ambient is built only from game-owned observations
// (see the cache below) and never from our override writes.
//
// Deliberately NOT interior-exempt: the exemption above exists because the
// ceiling CRUSHES against a black interior sky. This guard is the opposite
// direction (raise only), so indoors it can only restore the game's own
// ambient, never darken.
// Defined in chars_ambient.cpp: true while pAmbient->color holds OUR ped
// override (written at chars_PedAmbientEnter, restored at Leave). Our own
// writes are never ingested into the game-ambient latch.
extern bool chars_PedAmbientOverrideWritten(void);

// main_lights.cpp (intro-flash lane 2): THE project cutscene gate - raw
// CCutsceneMgr__ms_running plus a short sticky hold across the subscene
// boundary gap (measured >=0.39 s where ms_running reads false between
// prolog1 and prolog3), and it folds to false under legacyFaithful so lf
// behaviour is untouched. One gate for lights (weather_dir), spans
// (chars_contract) and this latch; read fresh, no state of ours to keep.
extern bool CutsceneLight_GateActive(void);

static RwRGBAReal GameAmbientThisFrame(void);	// frame-frozen game ambient, defined below

static void
RaiseAmbientToVanilla(RwRGBAReal &c)
{
	RaiseAmbientTo(c, GameAmbientThisFrame());
}

// The zero-ambient guard in GetTimecycleAmbient() needs the GAME's ambient,
// not the live global: our own ped/world overrides write pAmbient->color
// during the frame (chars_PedAmbientEnter, main.cpp skin branch), so reading
// it at guard time lets a derivation feed on its own output - the exact
// input/output trap chars.cpp documents for peds.
//
// The old cache was the first pAmbient read per RWSRCGLOBAL(renderFrame).
// That still flipped frame-to-frame: the game writes pAmbient per entity
// (interior ped spans carry 0.000 and X in the same rendered frame) and
// renderFrame advances more than once inside one game frame (reflection /
// mirror passes), so the first read returned 0.000 on one call and X on the
// next -> the 0.202 <-> 0.274 interior flicker in
// docs/reports/ped-interior-flicker-analysis.md (23:40 run).
//
// Freeze shape: ONE value per GAME frame. Within a game frame every call
// (buildings, vehicles, peds, any render pass) gets the identical `frozen`
// value; the per-channel max of all GAME-OWNED pAmbient observations in the
// frame becomes next frame's frozen value at the frame roll. The frame tick
// is CTimer::m_snTimeInMilliseconds (0xB7CB84), which advances exactly once
// per game frame before RenderScene, unlike renderFrame. Our own override
// writes are excluded by chars_PedAmbientOverrideWritten() so the latch can
// only follow the game's own ambient and never self-feeds.
struct GameAmbientFrameCache
{
	bool frozenValid;	// frozen holds a usable value
	bool tickInterior;	// game interior state of the open tick
	bool frozenInterior;// interior side `frozen` was latched from
	unsigned int tick;	// game frame of accum (CTimer ms)
	bool frameOpen;		// tick has been rolled
	bool accumValid;	// accum holds >=1 game-owned observation this frame
	int  lowStreak;		// consecutive rolled ticks strictly below frozen
	RwRGBAReal frozen;	// value served to every caller this game frame
	RwRGBAReal accum;	// per-channel max game-owned pAmbient this frame
};
static GameAmbientFrameCache s_gameAmb = {
	false, false, false, 0, false, false, 0,
	{ 0.0f, 0.0f, 0.0f, 1.0f },
	{ 0.0f, 0.0f, 0.0f, 1.0f }
};

// Same safety range as chars_ambient's ped ambient sanitize.
static const float kGameAmbMax = 1.5f;

// R1 dip hold: a tick that only observed the LOW side of the game's
// per-entity pAmbient split (0.000 without the matching X) must not dip the
// latch. A strictly lower accum is accepted only after this many consecutive
// lower ticks, so a straddled/single-span frame holds the previous high value
// instead of alternating X -> low -> X. Real lighting changes still land,
// two game frames (~25 ms at 80 fps) later.
static const int kGameAmbDipHoldTicks = 2;

// [AmbFrozen] receipt cap: first 32 effective value changes per session.
static const int kAmbFrozenLogCap = 32;
static int s_ambFrozenLogCount = 0;
static bool s_ambServedValid = false;
static RwRGBAReal s_ambServedLast = { 0.0f, 0.0f, 0.0f, 1.0f };
static const char *s_ambChangeSrc = "obs";

// ---- cutscene latch debounce (intro-flash lane 3, plan P0) -----------------
// During an exterior cutscene the game's per-entity pAmbient split
// (SetLightColoursForPedsCarsAndObjects fMult) arrives as alternating
// high/low observations: the 2-tick dip hold above is ~16 ms at the ~120 fps
// the intro runs at, so `frozen` stepped down on a 2-tick low run and the
// next high observation raised it again - the [AmbFrozen] same-tick
// drop->obs pairs 0.426<->0.274 / 0.383<->0.246 that pulsed every PBR
// building, vehicle and ped ambient (docs/reports/intro-flash-render-
// state-plan.md P0). Three rules make the latch cutscene-stable:
//   1 dwell   - under the gate a strictly-lower accum must persist
//               kCutsceneAmbDipHoldMs of wall-clock (not 2 game frames)
//               before it may become `frozen`; short low runs are straddles
//               of the per-entity split, not lighting changes.
//   2 hold    - a roll-committed drop with no game-owned observation yet in
//               the new tick serves the PREVIOUS value (unconfirmed drops
//               never reach a caller).
//   3 freeze  - ONE served value per game frame: the first serve of the
//               tick computes it, every later serve in the same tick
//               returns the cache, so a later observation cannot move the
//               value mid-frame (the drop->obs pair becomes structurally
//               impossible; the raise lands in the next frame's roll).
// Gameplay and legacyFaithful: the gate is false, all three rules inert,
// code path identical to before. The never-below-vanilla law is untouched -
// a hold only DELAYS a lower value, it never invents one.
static const unsigned kCutsceneAmbDipHoldMs = 500;
// Gameplay dwell (longer than the old 2-tick debounce, shorter than the
// cutscene 500 ms gate): a lower accum must persist this long before it
// may become `frozen`, so transient per-entity lows/deactivations never
// dip the latch while real lighting changes (seconds) still land.
static const unsigned kGameplayAmbDipHoldMs = 400;
static bool     s_cutAmbGate = false;	// gate sampled at the frame roll
static bool     s_cutAmbPrevGate = false;	// gate on the previous roll (edge detect)
static unsigned long s_cutAmbLowSinceMs = 0;	// GetTickCount of the current lower streak (0 = none)
static bool     s_ambDropPending = false;	// roll dropped this tick, no observation yet
static RwRGBAReal s_ambTickHeld = { 0.0f, 0.0f, 0.0f, 1.0f };
static unsigned int s_ambTickHeldTick = 0;
static bool     s_ambTickHeldValid = false;

// ---- zone-transition ambient ease (interior <-> exterior) ------------------
// A currArea flip swaps the served game ambient from the old side's value to
// the new side's first observation in a single tick (GameAmbientServe's
// `frozenInterior != tickInterior` branch). Rendered raw that is a hard
// ambient pop at every enex / tunnel mouth. Ease the handoff with a
// wall-clock exponential ramp from the previously served value to the new
// side's target: steady state (blend == 1) is bit-identical to `served`, and
// the game-frame freeze (one value per tick) still holds because this runs
// only in the first serve of the tick (later serves hit the tick cache).
static const float kAmbZoneEaseRate = 4.0f;	// 1/s (tau = 0.25 s)
static bool s_ambZoneInit = false;
static bool s_ambZoneSide = false;
static unsigned long s_ambZoneLastMs = 0;
static float s_ambZoneBlend = 1.0f;
static RwRGBAReal s_ambZoneFrom = { 0.0f, 0.0f, 0.0f, 1.0f };
static RwRGBAReal s_ambZoneOut = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool s_ambZoneOutValid = false;
static int s_ambZoneLastStateLog = 1;
static int s_ambZoneLogCount = 0;

// ---- ambient low-pass / slew (brightness-flicker fix, crash-042008 §11) ----
// The served game ambient tracks the game's own latch, which oscillates
// 0.664<->0.776 every few seconds in-session because CCoronas::LightsMult
// toggles 0.82-1.00 and the weather blend moves ambientObj (wOld=14->wNew=2)
// within a second (forensics §10.2 rank 2, [PBR-Ambient] 45/45 final==game).
// The chain must not forward those as frame-to-frame luminance steps, so the
// served value eases toward the latch with a wall-clock exponential instead
// of stepping: one update per game frame (the tick freeze caches the result,
// so every caller in a frame still sees ONE value - rule 3 unchanged), and a
// constant target is approached geometrically (error * e^-t/tau), i.e. an
// IDENTITY at steady state: the night look converges to exactly the pre-fix
// value, only the transition is ramped. Bypassed (pass-through + state
// resync) for legacyFaithful (byte-identical) and while the cutscene light
// gate owns the canonical value, so gameplay resumes by easing from the
// cutscene value, never by jumping. The dip dwell (kGameplayAmbDipHoldMs /
// kCutsceneAmbDipHoldMs), the monotonic frozen latch and the zone side
// tracking all run upstream of this and are untouched.
static const float kAmbSlewTauSec = 0.35f;	// 350 ms: dispatched 250-500 ms band
static const unsigned long kAmbSlewMaxGapMs = 1000;	// longer gap: resync, no ramp
static const unsigned long kAmbSlewDtClampMs = 250;	// wall-clock jump clamp
static const float kAmbSlewLogEps = 0.01f;	// remaining error worth a receipt
static RwRGBAReal s_ambSlewOut = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool s_ambSlewValid = false;
static unsigned long s_ambSlewLastMs = 0;

// Ease `target` toward the previously served value. Returns the value every
// caller of this game frame gets; see the block comment above for the laws.
static RwRGBAReal
GameAmbientSlew(const RwRGBAReal &target, unsigned long nowMs)
{
	// legacyFaithful: byte-identical pass-through (state resynced so a later
	// A/B toggle cannot inherit a stale ramp). Cutscene gate: the canonical
	// light pin owns the value - forward it untouched.
	if((config && config->legacyFaithful) || s_cutAmbGate){
		s_ambSlewOut = target;
		s_ambSlewValid = true;
		s_ambSlewLastMs = nowMs;
		return target;
	}
	if(!s_ambSlewValid){
		s_ambSlewOut = target;	// first observation: seed, no invented ramp
		s_ambSlewValid = true;
		s_ambSlewLastMs = nowMs;
		return target;
	}
	unsigned long dtMs = nowMs - s_ambSlewLastMs;	// unsigned: wrap-safe
	s_ambSlewLastMs = nowMs;
	if(dtMs > kAmbSlewMaxGapMs){
		s_ambSlewOut = target;	// pause/load gap: resync, never animate
		return target;
	}
	if(dtMs > kAmbSlewDtClampMs)
		dtMs = kAmbSlewDtClampMs;
	const float dtSec = (float)dtMs * 0.001f;
	const float k = (dtSec > 0.0f) ? (1.0f - expf(-dtSec / kAmbSlewTauSec)) : 0.0f;
	if(k > 0.0f){
		s_ambSlewOut.red   += (target.red   - s_ambSlewOut.red)   * k;
		s_ambSlewOut.green += (target.green - s_ambSlewOut.green) * k;
		s_ambSlewOut.blue  += (target.blue  - s_ambSlewOut.blue)  * k;
	}
	s_ambSlewOut.alpha = target.alpha;	// rgb-only filter; alpha passes through
	// Bounded evidence receipt: only while the low-pass is still chasing a
	// moving target (global 2 s throttle on the amb_slew tag).
	float err = target.red - s_ambSlewOut.red;   if(err < 0.0f) err = -err;
	float e2  = target.green - s_ambSlewOut.green; if(e2 < 0.0f) e2 = -e2;
	if(e2 > err) err = e2;
	e2 = target.blue - s_ambSlewOut.blue;       if(e2 < 0.0f) e2 = -e2;
	if(e2 > err) err = e2;
	if(err > kAmbSlewLogEps && dbglog_throttle("amb_slew"))
		dbglog("[AmbSlew] tau=%.0fms dtMs=%lu target=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) err=%.3f",
			kAmbSlewTauSec * 1000.0f, dtMs,
			target.red, target.green, target.blue,
			s_ambSlewOut.red, s_ambSlewOut.green, s_ambSlewOut.blue, err);
	return s_ambSlewOut;
}

// [AmbCut] bounded receipt counters: prove the debounce actually suppressed
// dips (holdDrops>0) while `drops`/`holds` stay 0 in the steady state.
static unsigned s_cutAmbHoldDrops = 0;	// lower ticks whose drop was refused by the dwell
static unsigned s_cutAmbCommitted = 0;	// drops committed while the gate was on
static unsigned s_cutAmbHolds = 0;	// unconfirmed-drop serves held back
static unsigned s_cutAmbFreezes = 0;	// serves answered from the tick freeze
static bool     s_cutAmbEngaged = false;	// gate just engaged: force one [AmbCut] line

static bool
GameAmbientIsInterior(void)
{
	return CGame__currArea && *CGame__currArea != 0;
}

static bool
GameAmbientLower(const RwRGBAReal &a, const RwRGBAReal &b)
{
	return a.red < b.red || a.green < b.green || a.blue < b.blue;
}

static bool
GameAmbientRaised(const RwRGBAReal &a, const RwRGBAReal &b)
{
	return a.red > b.red || a.green > b.green || a.blue > b.blue;
}

static bool
GameAmbientDiffers(const RwRGBAReal &a, const RwRGBAReal &b)
{
	return a.red != b.red || a.green != b.green || a.blue != b.blue;
}

static float
SanitizeGameAmbChannel(float v)
{
	if(!(v >= 0.0f))
		return 0.0f;	// NaN, negative, -inf (ordered tests are false for NaN)
	if(v > kGameAmbMax)
		return kGameAmbMax;	// overbright, +inf
	return v;
}

static unsigned int
GameFrameTick(void)
{
	// CTimer::m_snTimeInMilliseconds (0xB7CB84): game clock in ms, the same
	// source particles_gpu.cpp reads.
	return (unsigned int)*(volatile unsigned int*)0xB7CB84;
}

static void
GameAmbientRollFrame(unsigned int tick)
{
	if(s_gameAmb.frameOpen && s_gameAmb.tick == tick)
		return;	// same game frame: frozen stays frozen for every caller
	// Game clock went backwards (CTimer reset at load/new game): the dip hold
	// streak belongs to the old timeline, drop it rather than carrying it
	// into the new one.
	if(s_gameAmb.frameOpen && tick < s_gameAmb.tick){
		s_gameAmb.lowStreak = 0;
		s_cutAmbLowSinceMs = 0;
		s_ambDropPending = false;
		s_ambTickHeldValid = false;
	}
	// Cutscene gate, sampled ONCE per game frame (the same-tick early return
	// above guarantees this runs at most once per tick). GameAmbientServe
	// reuses the sample for the tick freeze, so a mid-tick flag change can
	// never split one frame across two policies.
	s_cutAmbGate = CutsceneLight_GateActive();
	if(s_cutAmbGate != s_cutAmbPrevGate){
		// Gate edge (either direction): drop every pending dip state so a
		// cutscene switch never inherits the previous segment's lower-streak
		// / unconfirmed drop / tick freeze (plan P0 rule 3). Gameplay
		// resumes from a clean latch instead of a held cutscene value.
		s_cutAmbPrevGate = s_cutAmbGate;
		s_gameAmb.lowStreak = 0;
		s_cutAmbLowSinceMs = 0;
		s_ambDropPending = false;
		s_ambTickHeldValid = false;
		if(s_cutAmbGate)
			s_cutAmbEngaged = true;	// force one [AmbCut] line on engage
	}
	// Default source tag: an observation raising the served value inside the
	// new tick. Specific roll paths below override it.
	s_ambChangeSrc = "obs";
	const bool interiorNow = GameAmbientIsInterior();
	const bool hadFrame = s_gameAmb.frameOpen;
	const bool sideChanged = hadFrame && s_gameAmb.tickInterior != interiorNow;

	// Frame roll: fold the previous tick's game-owned max into `frozen`.
	// `accum` belongs to the OLD tick's side (s_gameAmb.tickInterior).
	if(s_gameAmb.accumValid){
		if(!s_gameAmb.frozenValid){
			// Very first observation of the session: seed the latch instead
			// of serving a zero ambient for one frame.
			s_gameAmb.frozen = s_gameAmb.accum;
			s_gameAmb.frozenValid = true;
			s_gameAmb.frozenInterior = s_gameAmb.tickInterior;
			s_gameAmb.lowStreak = 0;
			s_ambChangeSrc = "seed";
		}else if(sideChanged){
			// En-ex transition: accept the old side's last game-owned value
			// outright (the new side is served directly from its first
			// observation by GameAmbientServe, so no stale-side max).
			s_gameAmb.frozen = s_gameAmb.accum;
			s_gameAmb.frozenInterior = s_gameAmb.tickInterior;
			s_gameAmb.lowStreak = 0;
			s_ambChangeSrc = "side";
		}else if(!GameAmbientLower(s_gameAmb.accum, s_gameAmb.frozen)){
			// Same side, accum is >= frozen in every channel: accept.
			const bool raised = GameAmbientRaised(s_gameAmb.accum, s_gameAmb.frozen);
			s_gameAmb.frozen = s_gameAmb.accum;
			s_gameAmb.frozenInterior = s_gameAmb.tickInterior;
			s_gameAmb.lowStreak = 0;
			if(raised)
				s_ambChangeSrc = "roll";
		}else{
			// accum is lower in at least one channel: a tick that observed
			// only the low side of the game's per-entity split must not dip
			// the latch. Hold for kGameAmbDipHoldTicks consecutive lower
			// ticks; channels that rose still lift (monotonic latch).
			if(s_gameAmb.lowStreak == 0)
				s_cutAmbLowSinceMs = GetTickCount();	// dwell stamp
			++s_gameAmb.lowStreak;
			bool acceptDrop;
			// Wall-clock dwell for BOTH paths: gameplay uses a shorter
			// window (kGameplayAmbDipHoldMs) than the cutscene gate
			// (kCutsceneAmbDipHoldMs, preserved). Transient per-entity lows
			// that never persist the dwell never commit, so the latch holds.
			const unsigned long held = GetTickCount() - s_cutAmbLowSinceMs;
			const unsigned dwellMs = s_cutAmbGate ? kCutsceneAmbDipHoldMs
			                                    : kGameplayAmbDipHoldMs;
			acceptDrop = (held >= dwellMs);
			if(!acceptDrop)
				++s_cutAmbHoldDrops;
			if(acceptDrop){
				s_gameAmb.frozen = s_gameAmb.accum;
				s_gameAmb.frozenInterior = s_gameAmb.tickInterior;
				s_gameAmb.lowStreak = 0;
				s_cutAmbLowSinceMs = 0;
				s_ambChangeSrc = "drop";
				// The drop is committed but not yet observed in the NEW
				// tick: GameAmbientServe holds the previous value back
				// until a game-owned observation confirms it (rule 2).
				s_ambDropPending = true;
				if(s_cutAmbGate)
					++s_cutAmbCommitted;
			}else{
				RwRGBAReal before = s_gameAmb.frozen;
				RaiseAmbientTo(s_gameAmb.frozen, s_gameAmb.accum);
				if(GameAmbientRaised(s_gameAmb.frozen, before))
					s_ambChangeSrc = "raise";
			}
		}
	}else if(sideChanged){
		// Zone transition on a tick with no game-owned observation: reset the
		// dip hold. frozenInterior stays on the old side, so the new side's
		// first game-owned observation is served directly (no stale max).
		s_gameAmb.lowStreak = 0;
	}
	s_gameAmb.tick = tick;
	s_gameAmb.frameOpen = true;
	s_gameAmb.tickInterior = interiorNow;
	s_gameAmb.accumValid = false;
}

// Stable game-owned object-ambient reference:
// AmbientLightColourForFrame_PedsCarsAndObjects = timecycle ambientObj *
// CCoronas::LightsMult (the fMult 1.0 full value). The live pAmbient global
// is rewritten per entity draw by SetLightColoursForPedsCarsAndObjects
// (fMult 0.05..1.0) and by SetLightsWithTimeOfDayColour (raw world ambient,
// ~0.03 at noon), so latch observations alternate between ~0.45x and ~0.84x
// every few seconds (21:49 live log: [AmbFrozen] 0.447 <-> 0.842, each side
// persisting past the 400 ms dwell and committing drop/roll). The timecycle
// object ambient is the same value at full fMult and only follows weather /
// time (slow, monotonic), so every game-ambient observation is raised to it:
// the per-entity split can no longer dip the latch while real lighting
// changes still land through the normal dwell path. Upward-only channel max
// (never below vanilla full); cutscene (canonical light pin owns those) and
// legacyFaithful stay byte-identical.
static void
GameAmbientRaiseToObjectAmbient(RwRGBAReal &c)
{
	if(CutsceneLight_GateActive())
		return;
	if(config && config->legacyFaithful)
		return;
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	const float mult = (CCoronas__LightsMult > 0.0f && CCoronas__LightsMult <= 1e6f)
		? CCoronas__LightsMult : 1.0f;
	float o[3];
	o[0] = tc.ambientObjR * mult;
	o[1] = tc.ambientObjG * mult;
	o[2] = tc.ambientObjB * mult;
	for(int i = 0; i < 3; ++i){
		if(!AmbientChannelFinite(o[i]) || !(o[i] > 0.0f))
			o[i] = 0.0f;
		else if(o[i] > kGameAmbMax)
			o[i] = kGameAmbMax;
	}
	if(o[0] > c.red)   c.red   = o[0];
	if(o[1] > c.green) c.green = o[1];
	if(o[2] > c.blue)  c.blue  = o[2];
}

static void
GameAmbientAccumulate(const RwRGBAReal &raw)
{
	RwRGBAReal c = raw;
	c.red   = SanitizeGameAmbChannel(c.red);
	c.green = SanitizeGameAmbChannel(c.green);
	c.blue  = SanitizeGameAmbChannel(c.blue);
	GameAmbientRaiseToObjectAmbient(c);
	// Ignore deactivations / transient near-zero writes: the game writes
	// ~0 for entities with no lighting (or for a deactivated direct term).
	// These must not pull the frame latch down to 0 / the .135 floor.
	if(c.red < 0.01f && c.green < 0.01f && c.blue < 0.01f)
		return;
	if(!s_gameAmb.accumValid){
		s_gameAmb.accum = c;
		s_gameAmb.accumValid = true;
		if(!s_gameAmb.frozenValid){
			// Very first observation of the session: seed the frozen value
			// instead of serving a zero ambient for one frame.
			s_gameAmb.frozen = c;
			s_gameAmb.frozenValid = true;
			s_gameAmb.frozenInterior = s_gameAmb.tickInterior;
			s_gameAmb.lowStreak = 0;
			s_ambChangeSrc = "seed";
		}
		return;
	}
	if(c.red   > s_gameAmb.accum.red)   s_gameAmb.accum.red   = c.red;
	if(c.green > s_gameAmb.accum.green) s_gameAmb.accum.green = c.green;
	if(c.blue  > s_gameAmb.accum.blue)  s_gameAmb.accum.blue  = c.blue;
}

// [AmbCut] bounded cutscene latch receipt (intro-flash lane 3): one line at
// gate engage, then only while a counter moved, throttled to 2 s and capped
// at kAmbCutLogCap per session. A steady cutscene prints holdDrops>0 with
// drops=0 (dips refused, none committed); a fully quiet window prints
// nothing. Called only from the first serve of a tick under the gate.
static const int kAmbCutLogCap = 48;
static const double kAmbCutLogMs = 2000.0;
static int s_cutAmbLogCount = 0;
static double s_cutAmbLastLogMs = 0.0;
static unsigned s_cutAmbLoggedHoldDrops = 0;
static unsigned s_cutAmbLoggedCommitted = 0;
static unsigned s_cutAmbLoggedHolds = 0;
static unsigned s_cutAmbLoggedFreezes = 0;

static void
AmbCutReceiptMaybe(unsigned int tick, const RwRGBAReal &served, const char *src)
{
	if(s_cutAmbLogCount >= kAmbCutLogCap)
		return;
	const bool changed = s_cutAmbEngaged ||
		s_cutAmbLoggedHoldDrops != s_cutAmbHoldDrops ||
		s_cutAmbLoggedCommitted != s_cutAmbCommitted ||
		s_cutAmbLoggedHolds != s_cutAmbHolds ||
		s_cutAmbLoggedFreezes != s_cutAmbFreezes;
	if(!changed)
		return;
	const double now = perfNow();
	if(!s_cutAmbEngaged && s_cutAmbLastLogMs != 0.0 && now - s_cutAmbLastLogMs < kAmbCutLogMs)
		return;
	s_cutAmbEngaged = false;
	s_cutAmbLastLogMs = now;
	s_cutAmbLogCount++;
	dbglog("[AmbCut] n=%d/%d tick=%u src=%s served=(%.3f,%.3f,%.3f) frozen=(%.3f,%.3f,%.3f) holdDrops=%u drops=%u holds=%u freezes=%u",
		s_cutAmbLogCount, kAmbCutLogCap, tick, src,
		served.red, served.green, served.blue,
		s_gameAmb.frozen.red, s_gameAmb.frozen.green, s_gameAmb.frozen.blue,
		s_cutAmbHoldDrops, s_cutAmbCommitted, s_cutAmbHolds, s_cutAmbFreezes);
	s_cutAmbLoggedHoldDrops = s_cutAmbHoldDrops;
	s_cutAmbLoggedCommitted = s_cutAmbCommitted;
	s_cutAmbLoggedHolds = s_cutAmbHolds;
	s_cutAmbLoggedFreezes = s_cutAmbFreezes;
}

// Value every caller of this game frame receives. Monotonic within a tick:
// a game-owned observation can only raise it (max with the committed latch),
// never dip it; across a zone transition the new side's own observation is
// served directly (R3). Emits the bounded [AmbFrozen] receipt on change.
static RwRGBAReal
GameAmbientServe(unsigned int tick)
{
	// Cutscene rule 3 - ONE served value per game frame. The first serve of
	// the tick computes and caches it; every later serve in the same tick
	// returns the cache, so an observation arriving mid-frame can no longer
	// move the value (that mid-tick raise WAS the second half of the
	// drop->obs pair). Rule 2 lives below: an unconfirmed roll drop serves
	// the previous value instead of the lowered latch.
	// One served value per game frame (freeze) for ALL paths, not just
	// cutscene: a mid-tick observation can no longer move the value, so the
	// drop->obs pair becomes structurally impossible in gameplay too. The
	// unconfirmed-drop hold (rule 2) still gates on the cutscene flag.
	if(s_ambTickHeldValid && s_ambTickHeldTick == tick){
		++s_cutAmbFreezes;
		return s_ambTickHeld;
	}
	const char *src = s_ambChangeSrc;
	s_ambChangeSrc = "obs";
	RwRGBAReal served = s_gameAmb.frozen;
	if(s_gameAmb.accumValid){
		if(!s_gameAmb.frozenValid)
			served = s_gameAmb.accum;
		else if(s_gameAmb.frozenInterior != s_gameAmb.tickInterior)
			served = s_gameAmb.accum;	// new zone side: fresh game-owned value
		else
			RaiseAmbientTo(served, s_gameAmb.accum);	// carry max within tick
		// A game-owned observation in this tick confirms or supersedes any
		// roll-committed drop: from here the normal max logic decides.
		s_ambDropPending = false;
	}else if(s_ambDropPending){
		// Rule 2 - unconfirmed drop: the roll lowered `frozen` but no
		// game-owned observation has landed in this tick yet (our ped
		// override window skips the live read). Serve the previously
		// served value so early draws of the tick cannot see a dip that a
		// later observation would contradict; no receipt fires because the
		// value equals the previous serve.
		served = s_ambServedLast;
		++s_cutAmbHolds;
	}
	// Zone-transition ease: ramp the served value from the old side's last
	// value to the new side's target on an interior<->exterior flip.
	// legacyFaithful keeps the raw served value (ease state reset, no change).
	if(config && config->legacyFaithful){
		s_ambZoneInit = false;
		s_ambZoneBlend = 1.0f;
		s_ambZoneOutValid = false;
	}else{
		const bool sideNow = s_gameAmb.tickInterior;
		const unsigned long nowMs = GetTickCount();
		const RwRGBAReal rawServed = served;
		if(!s_ambZoneInit){
			s_ambZoneInit = true;
			s_ambZoneSide = sideNow;
			s_ambZoneLastMs = nowMs;
			s_ambZoneBlend = 1.0f;
			s_ambZoneLastStateLog = 1;
		}else{
			unsigned long dtMs = (nowMs >= s_ambZoneLastMs)
				? (unsigned long)(nowMs - s_ambZoneLastMs) : 0;
			if(dtMs > 100)
				dtMs = 100;	// clamp wall-clock jumps
			s_ambZoneLastMs = nowMs;
			if(sideNow != s_ambZoneSide){
				s_ambZoneSide = sideNow;
				s_ambZoneFrom = s_ambZoneOutValid ? s_ambZoneOut : s_ambServedLast;
				s_ambZoneBlend = 0.0f;
			}
			if(s_ambZoneBlend < 1.0f){
				const float dtSec = (float)dtMs * 0.001f;
				if(dtSec > 0.0f){
					const float k = 1.0f - expf(-kAmbZoneEaseRate * dtSec);
					s_ambZoneBlend += (1.0f - s_ambZoneBlend) * k;
				}else{
					s_ambZoneBlend = 1.0f;	// no clock: fail-safe discrete
				}
				if(s_ambZoneBlend > 0.999f)
					s_ambZoneBlend = 1.0f;
			}
			if(s_ambZoneBlend < 1.0f){
				const float b = s_ambZoneBlend;
				served.red   = s_ambZoneFrom.red   + (served.red   - s_ambZoneFrom.red)   * b;
				served.green = s_ambZoneFrom.green + (served.green - s_ambZoneFrom.green) * b;
				served.blue  = s_ambZoneFrom.blue  + (served.blue  - s_ambZoneFrom.blue)  * b;
				served.alpha = rawServed.alpha;
			}
		}
		// Low-pass the eased value toward the game latch (flicker fix §11):
		// runs only on the first serve of the tick (later serves hit the
		// tick freeze above), so one slew update per game frame.
		served = GameAmbientSlew(served, nowMs);
		s_ambZoneOut = served;
		s_ambZoneOutValid = true;
		const int stateI = (s_ambZoneBlend >= 1.0f) ? 1 : 0;
		if(stateI != s_ambZoneLastStateLog && s_ambZoneLogCount < 32){
			s_ambZoneLogCount++;
			s_ambZoneLastStateLog = stateI;
			dbglog("[AmbEase] side=%s blend=%.3f from=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f)",
				s_ambZoneSide ? "interior" : "exterior",
				s_ambZoneBlend,
				s_ambZoneFrom.red, s_ambZoneFrom.green, s_ambZoneFrom.blue,
				rawServed.red, rawServed.green, rawServed.blue,
				served.red, served.green, served.blue);
		}
	}
	if(!s_ambServedValid || GameAmbientDiffers(served, s_ambServedLast)){
		if(s_ambFrozenLogCount < kAmbFrozenLogCap){
			RwRGBAReal prev = s_ambServedLast;
			if(!s_ambServedValid){
				prev.red = 0.0f; prev.green = 0.0f; prev.blue = 0.0f;
			}
			dbglog("[AmbFrozen] tick=%u prev=(%.3f,%.3f,%.3f) new=(%.3f,%.3f,%.3f) src=%s",
				tick,
				prev.red, prev.green, prev.blue,
				served.red, served.green, served.blue,
				src);
			++s_ambFrozenLogCount;
		}
		s_ambServedLast = served;
		s_ambServedValid = true;
	}
	// Publish the tick freeze for ALL paths so the first serve of the tick
	// computes and every later serve returns the cache (served clamping).
	s_ambTickHeld = served;
	s_ambTickHeldTick = tick;
	s_ambTickHeldValid = true;
	if(s_cutAmbGate)
		AmbCutReceiptMaybe(tick, served, src);
	return served;
}

static RwRGBAReal GameAmbientThisFrame(void)
{
	const unsigned int tick = GameFrameTick();
	GameAmbientRollFrame(tick);
	// Observe the live pAmbient only while it is game-owned (never our own
	// ped override), so a read inside an override window cannot poison the
	// frame max.
	if(pAmbient && !chars_PedAmbientOverrideWritten())
		GameAmbientAccumulate(pAmbient->color);
	return GameAmbientServe(tick);
}

// Report a game-owned pAmbient value (chars_PedAmbientEnter's pre-override
// save) into this game frame's maximum. Never pass our own override here.
// Needed because the ped timecycle cache can serve a hit without calling
// GameAmbientThisFrame, and the game's per-entity value only exists during
// the span.
void PipelineAmbientObserveGameAmbient(const RwRGBAReal &gameOwned)
{
	GameAmbientRollFrame(GameFrameTick());
	GameAmbientAccumulate(gameOwned);
}

// The ONE game-frame-frozen game ambient (the same reference VanillaGuard
// uses). Other ambient owners (chars_ambient.cpp) raise against this value,
// not the per-entity live pAmbient, so every span in a frame agrees.
RwRGBAReal PipelineAmbientFrozenGameAmbient(void)
{
	return GameAmbientThisFrame();
}

// ============================================================
// [AmbChain] receipt - postfxDumpDebug dumps ONE frame of the whole
// chain, stage by stage, so a numeric regression is read off the log
// instead of being inferred from the final value (the [PBR-Ambient]
// lines only show the source and the tail). Armed by the PBR entry -
// the entry every world/vehicle/ped ambient upload goes through - and
// filled by the stages below. Plain statics: the render is
// single-threaded (same assumption as s_gameAmb above).
// ============================================================
struct AmbChainTrace
{
	float tc[3];		// stage-1 input: raw timecycle ambient
	float mult;		// CCoronas__LightsMult as used by stage 1
	float interior;		// interior exemption active (0/1)
	float skyL;		// SkyLuminance() seen by the ceiling
	float s1[3];		// 1  TimecycleRead
	float s2[3];		// 2  ZeroGuard
	float s3[3];		// 3  NightCeiling
	float s4[3];		// 4  BaseFloor
	float s4b[3];		// 4b VanillaGuard
	float s5ceil[3];	// 5  re-asserted NightCeiling
	float s5van[3];		// 5  re-asserted VanillaGuard
	float final[3];		// 5  PbrFloor (true last stage)
	float gIn[2][3];	// VanillaGuard input     [0]=4b [1]=5
	float gRef[2][3];	// VanillaGuard reference (GameAmbientThisFrame)
	float gOut[2][3];	// VanillaGuard output
};
static AmbChainTrace s_ambTrace;
static bool s_ambTraceArmed = false;	// stages record while true
static bool s_ambTraceDone = false;	// one receipt per session

static void
AmbTraceCopy(float dst[3], const RwRGBAReal &c)
{
	if(!s_ambTraceArmed)
		return;
	dst[0] = c.red;
	dst[1] = c.green;
	dst[2] = c.blue;
}

// VanillaGuard application with the [AmbChain] receipt: record the input,
// the vanilla reference and the output so a dawn frame proves the raise
// (in 0.202 -> van 0.306 -> out 0.306). slot 0 = stage 4b, 1 = stage 5.
static void
ApplyVanillaGuard(RwRGBAReal &c, int slot)
{
	AmbTraceCopy(s_ambTrace.gIn[slot], c);
	AmbTraceCopy(s_ambTrace.gRef[slot], GameAmbientThisFrame());
	RaiseAmbientToVanilla(c);
	AmbTraceCopy(s_ambTrace.gOut[slot], c);
}

static int
AmbTraceRaised(const float in[3], const float out[3])
{
	return (out[0] > in[0] || out[1] > in[1] || out[2] > in[2]) ? 1 : 0;
}

// ZeroGuard trigger: a timecycle ambient whose luminance is below this
// fraction of the game's ambient this frame is treated as "not a real
// ambient" (interior/cutscene black set, or a dim-but-nonzero night value)
// and the game ambient is used as the base instead. The old absolute 0.004
// gate missed the NB10 night sample: tc luma 0.018 with ambientObj 0.753 /
// pAmbient 0.42 is dim only RELATIVE to the light the game actually applies.
static const float kZeroGuardGameAmbientFraction = 0.1f;

// Final output gate: any non-finite channel after the chain (overflowing
// timecycle/multiplier, corrupt config floor, sky-ratio NaN) falls back to
// the frame-frozen, already-sanitized game ambient so nothing downstream gets
// NaN (NaN propagates as black / undefined arithmetic on the SM3.0 constant
// path). Bounded one-shot receipt; sane frames return untouched.
static void
AmbientSanitizeFinal(RwRGBAReal &c, const char *stage)
{
	if(AmbientChannelFinite(c.red) && AmbientChannelFinite(c.green) && AmbientChannelFinite(c.blue))
		return;
	const RwRGBAReal game = GameAmbientThisFrame();
	c.red   = AmbientChannelFinite(game.red)   ? game.red   : 0.0f;
	c.green = AmbientChannelFinite(game.green) ? game.green : 0.0f;
	c.blue  = AmbientChannelFinite(game.blue)  ? game.blue  : 0.0f;
	if(dbglog_first("ambient_nan_fix"))
		dbglog("[AmbFix] non-finite ambient after %s -> game ambient (%.3f,%.3f,%.3f)",
			stage, c.red, c.green, c.blue);
}

// Live stage-1 timecycle read of the current frame, captured once per call so
// the [PBR-Ambient] receipt prints the real source instead of the retired
// s_tcAmbient static (always {0,0,0}).
static float s_lastTcRaw[3] = { 0.0f, 0.0f, 0.0f };

RwRGBAReal GetTimecycleAmbient(void)
{
	// Stages 1-4b of the ambient pipeline (see the overview at the top of this
	// section). Reads the game's timecycle functions directly, not the
	// s_tcAmbient/s_lightsMult statics: UpdateTimecycleLighting() is
	// deliberately never called (hard rule), so those stay {0,0,0}/1.0.
	// Weather_Update() populates m_CurrentColours, so CTimeCycle_GetAmbient*()
	// is the real blended timecycle ambient.
	//
	// 1 - TimecycleRead. One read per channel, reused by the evidence trail.
	// Multiplier gate is finite-bounded: +Inf passes `> 0` and would poison
	// every channel (0*Inf = NaN). NaN / <= 0 / absurd -> neutral 1.0.
	const float mult = (CCoronas__LightsMult > 0.0f && CCoronas__LightsMult <= 1e6f)
		? CCoronas__LightsMult : 1.0f;
	const float tcR = (float)CTimeCycle_GetAmbientRed();
	const float tcG = (float)CTimeCycle_GetAmbientGreen();
	const float tcB = (float)CTimeCycle_GetAmbientBlue();
	s_lastTcRaw[0] = tcR; s_lastTcRaw[1] = tcG; s_lastTcRaw[2] = tcB;
	RwRGBAReal out;
	out.red   = tcR * mult * 0.85f;
	out.green = tcG * mult * 0.85f;
	out.blue  = tcB * mult * 0.85f;
	// Stage-1 finite gate: a non-finite timecycle read becomes 0 here, which
	// stage 2 (ZeroGuard) then raises to the game ambient; the ceiling below
	// would otherwise compute k = NaN and black out the frame.
	if(!AmbientChannelFinite(out.red) || !AmbientChannelFinite(out.green) || !AmbientChannelFinite(out.blue)){
		if(!AmbientChannelFinite(out.red))   out.red   = 0.0f;
		if(!AmbientChannelFinite(out.green)) out.green = 0.0f;
		if(!AmbientChannelFinite(out.blue))  out.blue  = 0.0f;
		if(dbglog_first("ambient_nan_stage1"))
			dbglog("[AmbFix] non-finite timecycle ambient (mult=%.3f) -> 0 (ZeroGuard raises to game ambient)", mult);
	}
	if(s_ambTraceArmed){
		s_ambTrace.tc[0] = tcR; s_ambTrace.tc[1] = tcG; s_ambTrace.tc[2] = tcB;
		s_ambTrace.mult = mult;
		s_ambTrace.interior = AmbientIsInterior() ? 1.0f : 0.0f;
		s_ambTrace.skyL = SkyLuminance();
		AmbTraceCopy(s_ambTrace.s1, out);
	}

	// 2 - ZeroGuard. Interior/cutscene colour sets can be exactly black
	// (log: amb=(0.000,0.000,0.000) while the room is lit). The PBR pipes use
	// this value as their ONLY ambient, whereas the vanilla pipeline still
	// has the game's ambient light (pAmbient) for the same frame. Never hand
	// PBR less ambient than vanilla would: a channel-max against pAmbient can
	// only RAISE a result, so anything at or above the trigger stays
	// bit-identical to before. GameAmbientThisFrame, not the live
	// global: overrides we wrote must never be re-ingested.
	//
	// Trigger is RELATIVE to the cached game ambient, not the old absolute
	// 0.004: a dim-but-nonzero timecycle ambient (NB10 night sample: tc luma
	// 0.018, ambientObj 0.753, pAmbient 0.42) bypassed the absolute gate even
	// though the game still lit the world. Below 0.1x of the game ambient the
	// timecycle value carries no usable light, so the game ambient becomes
	// the base. With a zero game ambient the raise is a no-op, so no absolute
	// floor is needed to cover the exactly-black case.
	{
		const RwRGBAReal gameAmb = GameAmbientThisFrame();
		if(AmbientLuminance(out) < kZeroGuardGameAmbientFraction * AmbientLuminance(gameAmb))
			RaiseAmbientTo(out, gameAmb);
	}
	AmbTraceCopy(s_ambTrace.s2, out);

	// 3 - NightCeiling: ambient can never exceed sky luminance.
	ClampAmbientToSky(out);
	AmbTraceCopy(s_ambTrace.s3, out);

	// 4 - BaseFloor (exterior only, same exemption as the ceiling): lift
	// ambient to at least ambientFloor luminance so geometry never goes
	// true-black at night. config NULL or value <= 0 is a no-op.
	if(!AmbientIsInterior())
		LiftAmbientToFloor(out, config ? config->ambientFloor : 0.0f);
	AmbTraceCopy(s_ambTrace.s4, out);

	// 4b - VanillaGuard: no stage above (the 0.85 attenuation, the sky
	// ceiling, the k floor) may leave the result below the game's own
	// ambient. Day or night: a raise-only max, so it is inert when already
	// above vanilla.
	ApplyVanillaGuard(out, 0);
	AmbTraceCopy(s_ambTrace.s4b, out);

	// Final finite gate for stages 1-4b (last stage of the non-PBR chain).
	AmbientSanitizeFinal(out, "4b");

	// Evidence trail: which source term is zero? The live pAmbient read only
	// happens when the line is actually emitted.
	if(dbglog_throttle("pbr_ambient_src")){
		const CColourSet &tcd = CTimeCycle__m_CurrentColours;
		RwRGBAReal pa = {0, 0, 0, 0};
		if(pAmbient)
			pa = pAmbient->color;
		dbglog("[PBR-Ambient] src world=(%.3f,%.3f,%.3f) obj=(%.3f,%.3f,%.3f) lightsMult=%.2f interior=%d pAmbient=(%.3f,%.3f,%.3f) -> (%.3f,%.3f,%.3f)",
			tcR, tcG, tcB,
			tcd.ambientObjR, tcd.ambientObjG, tcd.ambientObjB,
			mult, (int)AmbientIsInterior(),
			pa.red, pa.green, pa.blue,
			out.red, out.green, out.blue);
	}
	return out;
}

RwRGBAReal GetTimecycleAmbientPBR(void)
{
	// Stage 5 - PbrFloor (opt-in). Order is ceiling, vanilla guard, floor:
	// the ceiling is re-asserted because stage 3 ran before stage 4's lift,
	// the guard restores the never-below-vanilla law, and the floor is LAST
	// because a floor a later stage can cut is not a floor. The old order
	// (lift, ceiling, guard) made pbrAmbientFloor>0 return DARKER than
	// pbrAmbientFloor=0 whenever the ceiling cut more than the lift added:
	// night sample lum 0.871 -> floor lift 0.202 -> ceiling k=0.35 ->
	// 0.107 -> guard ~0.10, below both floors. The floor only raises, so it
	// cannot break the guard's law; it may exceed the night ceiling by
	// design (see the overview at the top of this section).
	//
	// The [AmbChain] receipt: one frame per session when postfxDumpDebug is
	// on, and only once the timecycle holds real data (an interior is exempt
	// from the sky test). Everything else is a no-op.
	const bool arm = !s_ambTraceDone && config && config->postfxDumpDebug &&
		(AmbientIsInterior() || SkyLuminance() > 0.003f);
	if(arm)
		s_ambTraceArmed = true;

	RwRGBAReal out = GetTimecycleAmbient();
	// Default every stage-5 slot to "unchanged" so the receipt stays readable
	// when the floor is off.
	AmbTraceCopy(s_ambTrace.s5ceil, out);
	AmbTraceCopy(s_ambTrace.s5van, out);
	AmbTraceCopy(s_ambTrace.final, out);

	if(config && config->pbrAmbientFloor > 0.0f){
		ClampAmbientToSky(out);
		AmbTraceCopy(s_ambTrace.s5ceil, out);
		ApplyVanillaGuard(out, 1);
		AmbTraceCopy(s_ambTrace.s5van, out);
		LiftAmbientToFloor(out, config->pbrAmbientFloor);
	}
	// A2: overcast-day ambient cap toward the sky - last stage, after the
	// pbr floor, so it is the final word for buildings (and still before the
	// finite gate, which can only repair, never re-raise).
	CapAmbientToOvercastSky(out);
	// Final finite gate for the PBR chain (stage 5 is the true last stage).
	AmbientSanitizeFinal(out, "5");
	AmbTraceCopy(s_ambTrace.final, out);

	if(arm){
		s_ambTraceDone = true;
		dbglog("[AmbChain] frame=%u interior=%d tc=(%.3f,%.3f,%.3f) mult=%.2f skyL=%.3f"
			" | 1=(%.3f,%.3f,%.3f) 2=(%.3f,%.3f,%.3f) 3=(%.3f,%.3f,%.3f) 4=(%.3f,%.3f,%.3f) 4b=(%.3f,%.3f,%.3f)"
			" | 5ceil=(%.3f,%.3f,%.3f) 5van=(%.3f,%.3f,%.3f) final=(%.3f,%.3f,%.3f)",
			(unsigned)RWSRCGLOBAL(renderFrame), (int)s_ambTrace.interior,
			s_ambTrace.tc[0], s_ambTrace.tc[1], s_ambTrace.tc[2],
			s_ambTrace.mult, s_ambTrace.skyL,
			s_ambTrace.s1[0], s_ambTrace.s1[1], s_ambTrace.s1[2],
			s_ambTrace.s2[0], s_ambTrace.s2[1], s_ambTrace.s2[2],
			s_ambTrace.s3[0], s_ambTrace.s3[1], s_ambTrace.s3[2],
			s_ambTrace.s4[0], s_ambTrace.s4[1], s_ambTrace.s4[2],
			s_ambTrace.s4b[0], s_ambTrace.s4b[1], s_ambTrace.s4b[2],
			s_ambTrace.s5ceil[0], s_ambTrace.s5ceil[1], s_ambTrace.s5ceil[2],
			s_ambTrace.s5van[0], s_ambTrace.s5van[1], s_ambTrace.s5van[2],
			s_ambTrace.final[0], s_ambTrace.final[1], s_ambTrace.final[2]);
		// VanillaGuard before/after plus the reference it maxed against, so a
		// dawn frame proves the raise numerically instead of by inference.
		dbglog("[AmbChain] vanillaGuard 4b in=(%.3f,%.3f,%.3f) van=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) raised=%d",
			s_ambTrace.gIn[0][0], s_ambTrace.gIn[0][1], s_ambTrace.gIn[0][2],
			s_ambTrace.gRef[0][0], s_ambTrace.gRef[0][1], s_ambTrace.gRef[0][2],
			s_ambTrace.gOut[0][0], s_ambTrace.gOut[0][1], s_ambTrace.gOut[0][2],
			AmbTraceRaised(s_ambTrace.gIn[0], s_ambTrace.gOut[0]));
		if(config && config->pbrAmbientFloor > 0.0f)
			dbglog("[AmbChain] vanillaGuard 5  in=(%.3f,%.3f,%.3f) van=(%.3f,%.3f,%.3f) out=(%.3f,%.3f,%.3f) raised=%d",
				s_ambTrace.gIn[1][0], s_ambTrace.gIn[1][1], s_ambTrace.gIn[1][2],
				s_ambTrace.gRef[1][0], s_ambTrace.gRef[1][1], s_ambTrace.gRef[1][2],
				s_ambTrace.gOut[1][0], s_ambTrace.gOut[1][1], s_ambTrace.gOut[1][2],
				AmbTraceRaised(s_ambTrace.gIn[1], s_ambTrace.gOut[1]));
	}
	s_ambTraceArmed = false;

	// [PBR-Ambient] receipt (row 14). The row-14 fix is already in code:
	// stage 4b ApplyVanillaGuard is an unconditional, raise-only channel max
	// against GameAmbientThisFrame() (day or night), stage 5 re-asserts it,
	// and there is no `skyL >= kNightSkyEnd` early-out returning a floor
	// value. Only the receipt was missing: it used to print `raw` from the
	// retired s_tcAmbient static (always 0) and never showed the game
	// reference. Bounded like vehReceiptGate (vehiclePipe.cpp): first 8
	// process receipts, then a tuple change only after >=5 s, else a 60 s
	// summary. The old rule was "changed OR >=1 s", but the raw tuple
	// jitters by >0.001 between adjacent updates (day/night alternation in
	// the 00:09 run: raw flip-flopped 0.047/0.043 every call), so `changed`
	// fired per call and the 1 s floor never bound anything — 1,386
	// [PBR-Ambient] lines in 285 s. Format and fields unchanged.
	{
		static DWORD s_lastMs = 0;
		static float s_last[9] = { 0 };
		static bool s_valid = false;
		static unsigned int s_logged = 0;	// receipts emitted (process lifetime)
		const RwRGBAReal game = GameAmbientThisFrame();
		const float vals[9] = {
			s_lastTcRaw[0], s_lastTcRaw[1], s_lastTcRaw[2],
			out.red, out.green, out.blue,
			game.red, game.green, game.blue
		};
		const DWORD now = GetTickCount();
		bool changed = !s_valid;
		for(int i = 0; i < 9; ++i){
			float d = vals[i] - s_last[i];
			if(d < 0.0f) d = -d;
			if(d > 0.001f)
				changed = true;
		}
		const DWORD gap = now - s_lastMs;	// unsigned: wrap-safe
		if(s_logged < 8u || (changed && gap >= 5000u) || gap >= 60000u){
			dbglog("[PBR-Ambient] raw=(%.3f,%.3f,%.3f) final=(%.3f,%.3f,%.3f) game=(%.3f,%.3f,%.3f) frozen=(%.3f,%.3f,%.3f) floor=%.3f",
				vals[0], vals[1], vals[2],
				vals[3], vals[4], vals[5],
				vals[6], vals[7], vals[8],
				vals[6], vals[7], vals[8],
				config ? config->pbrAmbientFloor : 0.0f);
			for(int i = 0; i < 9; ++i)
				s_last[i] = vals[i];
			s_lastMs = now;
			s_valid = true;
			if(s_logged < 0xFFFFFFFFu)
				s_logged++;
		}
	}
	return out;
}

RwRGBAReal GetTimecycleAmbientRaw(void)
{
	// RETIRED accessor (see the note above): pure timecycle ambient from the
	// never-updated static, i.e. {0,0,0} unless UpdateTimecycleLighting() runs.
	return s_tcAmbient;
}

float GetLightsMult(void)
{
	// RETIRED accessor (see the note above); mirrors CCoronas__LightsMult only
	// after UpdateTimecycleLighting() - stage 1 reads the live value directly.
	return s_lightsMult;
}

void UpdateTimecycleLighting(void)
{
#if 0 // RETIRED: zero callers (verified in src/). Kept for reference only;
      // stage 1 of GetTimecycleAmbient() reads the live timecycle instead.
	// Safety: only update if initialized
	if(CCoronas__LightsMult <= 0.0f) return;
	s_tcAmbient.red = CTimeCycle_GetAmbientRed();
	s_tcAmbient.green = CTimeCycle_GetAmbientGreen();
	s_tcAmbient.blue = CTimeCycle_GetAmbientBlue();
	s_lightsMult = CCoronas__LightsMult;
#endif
}
