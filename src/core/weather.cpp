// weather.cpp — Timecycle bridge on top of the game's CTimeCycle
//
// SINGLE timecyc source: the engine's CTimeCycle::CalcColoursForPoint writes
// CTimeCycle__m_CurrentColours from whatever data\timecyc.dat sits in the
// game dir (vanilla or installed mod) and already applies the vanilla smog
// altitude blend (weathers 2/3 -> clean twin 2->0, 3->1 over camZ 20..220 m).
// We NEVER overwrite m_CurrentColours from a mod-side re-parse. This file:
//   1. restores ONLY the timecyc "Dir" column into Weather__Dir* (the column
//      has no CColourSet slot - Weather_ApplyDirColumn),
//   2. runs the gated A1 overcast-day sky lift (Weather_OvercastSkyLift),
//   3. emits the [WxHour] correlation receipt.
// The exp-19 alt-timecyc test machinery (weathers2.dat set-2 overwrite,
// hash/set selection, blend state, alt branches) was removed - see
// docs/reports/atmosphere-unification.md.

#include "skygfx.h"
#include "weather.h"
#include <stdio.h>
#include <string.h>
#include "weather_internal.h"

static bool g_baseLoaded = false;
static bool g_weatherInitialized = false;

// ============================================================
// Init — parses the game dir data\timecyc.dat (Dir-column restore only)
// ============================================================

void Weather_Init(const char *gameDir){
	if(g_weatherInitialized) return;
	if(!gameDir || !gameDir[0]){
		dbglog("Weather_Init: null/empty gameDir - skipped");
		return;
	}
	g_weatherInitialized = true;

	char path[MAX_PATH];

	// Single timecyc source: whatever data\timecyc.dat is in the game dir
	// (vanilla or modded). The engine already loaded the same file into
	// m_CurrentColours; our copy exists ONLY for the Dir column, which the
	// game parses but does not store into CColourSet.
	snprintf(path, sizeof(path), "%s\\data\\timecyc.dat", gameDir);
	g_baseLoaded = ParseTimecycFile(path, g_baseTimecyc);
	dbglog("Weather_Init: timecyc=%s (engine m_CurrentColours is SoT; Dir-column restore only, weathers2.dat not read)",
	       g_baseLoaded ? "OK" : "FAIL");
}


// ============================================================
// Update — called each frame after CTimeCycle::Update()
// m_CurrentColours is read-only here: Dir-column restore + A1 lift
// ============================================================


// [WxHour] receipt: one throttled line per 2 s tying together every hour
// source of the frame - the CClock globals the HUD prints, the timecyc slot
// this file selects, the interpolation weights, and the ambient/Dir lighting
// that comes out. CHud::DrawClock (Hud.cpp:1475) and
// CTimeCycle::CalcColoursForPoint both read these same CClock globals, so a
// disagreement here means an external clock writer (SET_TIME_OF_DAY, save
// load, freeze/debug cheat) or a slot-table skew, not a second clock inside
// the render path.
void Weather_LogHour(const char *path, float time, int curSlot, int nextSlot,
                            float timeInterp, int oldW, int newW, float wInterp, float blend){
	if(!dbglog_throttle("wx_hour")) return;
	extern CColourSet &CTimeCycle__m_CurrentColours;
	const CColourSet &tc = CTimeCycle__m_CurrentColours;
	dbglog("[WxHour] %s h=%d:%02d:%02d t=%.4f slot=%d->%d ti=%.3f w=%d->%d wi=%.3f blend=%.2f | tcAmb=(%.3f,%.3f,%.3f) tcSkyTop=(%d,%d,%d) tcSkyBot=(%d,%d,%d) dir=(%.3f,%.3f,%.3f)",
	       path,
	       (int)CClock__ms_nGameClockHours, (int)CClock__ms_nGameClockMinutes,
	       (int)(uint16)CClock__ms_nGameClockSeconds, time, curSlot, nextSlot, timeInterp,
	       oldW, newW, wInterp, blend,
	       tc.ambientR, tc.ambientG, tc.ambientB,
	       (int)tc.skyTopR, (int)tc.skyTopG, (int)tc.skyTopB,
	       (int)tc.skyBotR, (int)tc.skyBotG, (int)tc.skyBotB,
	       Weather__DirRed, Weather__DirGreen, Weather__DirBlue);
}

// ============================================================
// A1 - overcast-day sky lift + chroma (plan A1,
// docs/reports/building-sky-code-fix.md).
//
// SKY IS THE REFERENCE: this only RAISES the game's own grey overcast-day
// sky colours toward a brighter blue-grey gradient. It never dims the sky
// (every delta is positive), never touches exposure/timecycle ambient/Dir,
// and never runs at night, on blue weather 0, inside a cutscene or under
// legacyFaithful.
//
// Gate inputs are the GAME's own m_CurrentColours (rewritten every frame by
// CTimeCycle::CalcColoursForPoint before RenderScene_before calls us), so
// the lift is always re-derived from the fresh vanilla sky - never from
// last frame's lifted copy. Belt and braces: if a frame ever did see the
// lifted copy, its chroma (>=95) is past kOvercastChromaNone and the gate
// switches itself off instead of compounding.
//
// g_bldSkyGate / g_bldSkyRefL are the shared A1/A2/A4 contract: they carry
// the PRE-lift strength and sky luminance, so the building-side fixes
// (pipeline_ambient.cpp cap, postfx_colourfilter_modern.cpp tint) still
// measure the vanilla sky they are tuned against even though
// m_CurrentColours already holds the lifted values this frame. Declared
// extern in those two TUs (write scope = these files only).
// ============================================================
float g_bldSkyGate = 0.0f;	// 0..1 overcast-day strength (0 = untouched)
float g_bldSkyRefL = 0.0f;	// pre-lift sky luminance, Rec.709 0..1

static const float kOvercastSkyLMin    = 0.25f;	// daylight-sky floor (night gate)
static const float kOvercastChromaFull = 24.0f;	// report "~24": full strength
static const float kOvercastChromaNone = 48.0f;	// fade-out end (weather-0 blue = 108)

// Project cutscene gate (main_lights.cpp): raw CCutsceneMgr plus the sticky
// subscene hold, folded to false under legacyFaithful. Keeping A1 off across
// cutscenes makes the intro's pinned frames bit-identical.
extern bool CutsceneLight_GateActive(void);

static float
Weather_SkyLuma(float r, float g, float b)
{
	return (0.2126f*r + 0.7152f*g + 0.0722f*b) / 255.0f;
}

// max-min of one colour set (0 = neutral grey).
static float
Weather_SetChroma(float r, float g, float b)
{
	float mx = r, mn = r;
	if(g > mx) mx = g;
	if(g < mn) mn = g;
	if(b > mx) mx = b;
	if(b < mn) mn = b;
	return mx - mn;
}

static void
Weather_OvercastSkyLift(void)
{
	// Function-scope so the change-only receipt below can read the same set.
	extern CColourSet &CTimeCycle__m_CurrentColours;
	extern uint8 &CClock__ms_nGameClockHours;

	float gate = 0.0f;
	float refL = 0.0f;
	float chroma = 0.0f;

	// Single-exit block: every bail-out leaves gate=0, i.e. bit-identical
	// to the pre-A1 path, and the shared globals below are updated once.
	do{
		// Identity gates: no config, legacyFaithful (byte-identical legacy
		// path) or a live/sticky cutscene -> untouched.
		if(!config || config->legacyFaithful)
			break;
		if(CutsceneLight_GateActive())
			break;
		// Daylight only: clock 08:00-17:59 (report A1 "clock 08-17").
		// Night, dawn and dusk keep the vanilla sky untouched.
		const unsigned hours = (unsigned)CClock__ms_nGameClockHours;
		if(hours < 8u || hours > 17u)
			break;

		CColourSet &tc = CTimeCycle__m_CurrentColours;

		// Measured (report section 1): weather-16 Midday grey
		// (80,80,80)/(70,70,70) luma 0.275/0.314 chroma 0; the 14:50-15:11
		// mixed window chroma 21/25/14/32; weather-0 blue chroma 108+.
		const float topL = Weather_SkyLuma((float)tc.skyTopR, (float)tc.skyTopG, (float)tc.skyTopB);
		const float botL = Weather_SkyLuma((float)tc.skyBotR, (float)tc.skyBotG, (float)tc.skyBotB);
		refL = 0.5f * (topL + botL);
		// Night/interior sky (or timecycle not populated yet): untouched.
		if(!(refL > kOvercastSkyLMin))
			break;

		chroma = Weather_SetChroma((float)tc.skyTopR, (float)tc.skyTopG, (float)tc.skyTopB);
		const float botChroma = Weather_SetChroma((float)tc.skyBotR, (float)tc.skyBotG, (float)tc.skyBotB);
		if(botChroma > chroma)
			chroma = botChroma;

		// Low-chroma ramp: full strength at/below the report's ~24, zero by
		// 48, so the weather-16 -> weather-0 blend fades the lift out instead
		// of popping it off (15:45 blue is already at 108 -> gate exactly 0).
		gate = (kOvercastChromaNone - chroma) / (kOvercastChromaNone - kOvercastChromaFull);
		if(!(gate > 0.0f))
			break;
		if(gate > 1.0f)
			gate = 1.0f;

		// Per-channel lift scaled by the gate. Positive deltas only: the sky
		// can only get brighter/richer, never dimmer. Reference transform:
		// weather-16 Midday (80,80,80)/(70,70,70) -> (90,130,185)/(105,125,145)
		// (~+55% luma, B-R +95 instead of 0), per report A1.
		static const float kTopDelta[3] = { 10.0f, 50.0f, 105.0f };
		static const float kBotDelta[3] = { 35.0f, 55.0f,  75.0f };
		float v;
		v = (float)tc.skyTopR + kTopDelta[0]*gate; tc.skyTopR = (short)(v > 255.0f ? 255.0f : v);
		v = (float)tc.skyTopG + kTopDelta[1]*gate; tc.skyTopG = (short)(v > 255.0f ? 255.0f : v);
		v = (float)tc.skyTopB + kTopDelta[2]*gate; tc.skyTopB = (short)(v > 255.0f ? 255.0f : v);
		v = (float)tc.skyBotR + kBotDelta[0]*gate; tc.skyBotR = (short)(v > 255.0f ? 255.0f : v);
		v = (float)tc.skyBotG + kBotDelta[1]*gate; tc.skyBotG = (short)(v > 255.0f ? 255.0f : v);
		v = (float)tc.skyBotB + kBotDelta[2]*gate; tc.skyBotB = (short)(v > 255.0f ? 255.0f : v);
	}while(0);

	g_bldSkyGate = gate;
	g_bldSkyRefL = (gate > 0.0f) ? refL : 0.0f;

	// Change-only receipt bucketed by 0.1 of the gate: a slow weather blend
	// emits a handful of transition lines, never a per-frame flood. Off-state
	// (bucket 0) logs exactly once when the lift disengages.
	static int s_ovBucket = -1;
	const int bucket = (int)(gate * 10.0f + 0.5f);
	if(bucket != s_ovBucket){
		s_ovBucket = bucket;
		const CColourSet &tc = CTimeCycle__m_CurrentColours;
		dbglog("[Overcast] A1 sky lift gate=%.2f refL=%.3f chroma=%.0f -> tcSkyTop=(%d,%d,%d) tcSkyBot=(%d,%d,%d)",
		       gate, refL, chroma,
		       (int)tc.skyTopR, (int)tc.skyTopG, (int)tc.skyTopB,
		       (int)tc.skyBotR, (int)tc.skyBotG, (int)tc.skyBotB);
	}
}

void Weather_Update(void){
	// A1 shared-gate reset FIRST: this function has several early returns
	// (special colour states, out-of-range weather id) and a stale gate
	// would keep A2 (building ambient cap) / A4 (CF tint) engaged through
	// the next night, interior or cutscene frame. The tail below re-computes
	// it from the live sky each frame.
	g_bldSkyGate = 0.0f;
	g_bldSkyRefL = 0.0f;

	// Respect the game's special colour states: underwater (uses weather 20),
	// tunnels and extra-colour interiors each replace the colour set with their
	// own values. Overriding on top of them would fight the game, so skip while
	// any is active (mirrors Colorcycle::Update in postfx.cpp).
	static float &CWeather__InTunnelness = *(float*)0xC81334;
	static float &CTimeCycle__m_ExtraColourInter = *(float*)0xB79E3C;
	if(CWeather__UnderWaterness > 0.0f || CWeather__InTunnelness > 0.0f || CTimeCycle__m_ExtraColourInter > 0.0f){
		if(dbglog_throttle("wx_special"))
			dbglog("[wx_skip] special colour state active uw=%.2f tun=%.2f extra=%.2f - weather override skipped",
			       CWeather__UnderWaterness, CWeather__InTunnelness, CTimeCycle__m_ExtraColourInter);
		return;
	}

	// Get current weather state from game
	extern int16 &CWeather__OldWeatherType;
	extern int16 &CWeather__NewWeatherType;
	extern float &CWeather__InterpolationValue;

	int oldW = CWeather__OldWeatherType;
	int newW = CWeather__NewWeatherType;
	float wInterp = CWeather__InterpolationValue;
	// `!(v >= 0)` also folds NaN so a bad game value can never poison the blend
	if(!(wInterp >= 0.0f)) wInterp = 0.0f;
	if(wInterp > 1.0f) wInterp = 1.0f;

	// 23 weathers × 8 slots, indexed as: weatherType * 8 + timeSlot.
	// Validate before any path (vanilla Dir restore or alt index) consumes them.
	if(oldW < 0 || oldW >= 23 || newW < 0 || newW >= 23){
		if(dbglog_throttle("wx_badw"))
			dbglog("[wx_skip] weather type out of range (old=%d new=%d, expected 0..22) - override skipped",
			       oldW, newW);
		return;
	}

	// Current time of day, matching CTimeCycle::CalcColoursForPoint
	// (CClock::GetHoursToday, Clock.h:52) and Colorcycle::Update
	// (postfx.cpp:10312-10322): hours + minutes/60 + seconds/3600.
	// Game uses 8 slots: 0=0h, 1=5h, 2=6h, 3=7h, 4=12h, 5=19h, 6=20h, 7=22h
	// (CTimeCycle's TimeSamples at 0x8CDECC is the same table).
	static int timecycleHours[] = { 0, 5, 6, 7, 12, 19, 20, 22, 24 };
	extern uint8 &CClock__ms_nGameClockHours;
	extern uint8 &CClock__ms_nGameClockMinutes;

	// gta.h:291 declares ms_nGameClockSeconds as int16, but the game field is
	// uint16 (gta-reversed Clock.h:19) and CClock::Update leaves it
	// un-normalised. After a long stall/pause the counter can pass 32767, and a
	// signed read would pull `time` back across an hour boundary while the HUD
	// (hours:minutes only, Hud.cpp:1475) still shows the later hour - a genuine
	// HUD-vs-timecyc disagreement. Reinterpret the same bits as unsigned, which
	// is exactly what CClock::GetHoursToday does.
	const unsigned clockSeconds = (uint16)CClock__ms_nGameClockSeconds;
	float time = CClock__ms_nGameClockMinutes / 60.0f
	           + clockSeconds / 3600.0f
	           + CClock__ms_nGameClockHours;
	if(time >= 23.999f) time = 23.999f;

	// Find current/next slot and the fraction between them, exactly like the
	// game does. Selecting a single slot made the override snap to one entry's
	// values at every boundary (hard pops at 0/5/6/7/12/19/20/22h).
	int curSlot = 0;
	while(curSlot < 7 && time >= (float)timecycleHours[curSlot+1])
		curSlot++;
	int nextSlot = (curSlot + 1) % 8;
	float curHour = (float)timecycleHours[curSlot];
	float nextHour = (float)timecycleHours[curSlot+1];
	float timeInterp = (time - curHour) / (nextHour - curHour);

	// m_CurrentColours is the engine's own result for this frame
	// (CTimeCycle::CalcColoursForPoint, run inside CTimeCycle::Update):
	// timecyc.dat from the game dir wherever it sits, vanilla smog altitude
	// blend included. We only restore the one column the game drops:
	// directional. The game never carries the timecyc Dir column into
	// m_CurrentColours, so restore ONLY that colour from data\timecyc.dat
	// (see Weather_ApplyDirColumn -> Weather__Dir*), or the Rockstar
	// illumination scalar under WX_SUNLIGHT_SOURCE_ILLUMINATION.
	if(g_baseLoaded){
		Weather_ApplyDirColumn(g_baseTimecyc, oldW, newW, curSlot, nextSlot, timeInterp, wInterp);
	}else{
		static bool s_loggedNoBase = false;
		if(!s_loggedNoBase){
			s_loggedNoBase = true;
			dbglog("[wx_skip] timecyc.dat unavailable - vanilla Dir-column restore skipped");
		}
	}
	// A1: gated overcast-day sky lift (brighter/richer grey daytime sky;
	// no-op gate = bit-identical). Runs before the receipt so [WxHour]
	// and [SysDump] print the lifted values.
	Weather_OvercastSkyLift();
	Weather_LogHour("vanilla", time, curSlot, nextSlot, timeInterp, oldW, newW, wInterp, 0.0f);
}

// Dir-column restore lives in weather_dir.cpp; the exp-19 alt-timecyc
// overwrite (weathers2.dat set-2 blend into m_CurrentColours) was removed
// (docs/reports/atmosphere-unification.md). RAGE-8 #3: selectable sun-light
// source (Dir column vs Rockstar illumination scalar) - WX_SUNLIGHT_SOURCE
// at the top of weather_internal.h.
