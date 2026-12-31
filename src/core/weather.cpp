// weather.cpp — Multi-timecyc weather system
// Sits on top of game's CTimeCycle, overrides m_CurrentColours
// Pattern: hash-based deterministic set selection (same as veh_shaders paint/tire)
// RW-style: reads game's CColourSet arrays, blends between two timecyc sets

#include "skygfx.h"
#include "weather.h"
#include <stdio.h>
#include <string.h>
#include "weather_internal.h"

static bool g_altLoaded = false;
static bool g_baseLoaded = false;
static bool g_weatherInitialized = false;

// Current blend state (smooth transition)
static float g_currentBlend = 0.0f;
static float g_targetBlend = 0.0f;

// ============================================================
// Hash-based randomizer (same pattern as veh_shaders)
// ============================================================

// Select which weather set to use for a given type+slot
// ALWAYS returns WEATHER_SET_2 (weathers2.dat) so the custom timecyc drives
// lighting every frame. Previously hash-based (~30% alternate), which meant the
// custom low-ambient/Dir=255 values only applied intermittently — garages were
// not consistently black and reflections were unreliable. User confirmed
// always-apply is the desired behavior.
int Weather_SelectSet(int weatherType, int timeSlot){
	(void)weatherType; (void)timeSlot;
	return WEATHER_SET_2;
}

// Get blend factor (smooth transition)
float Weather_GetBlendFactor(int weatherType, int timeSlot){
	int set = Weather_SelectSet(weatherType, timeSlot);
	return (set == WEATHER_SET_2) ? 1.0f : 0.0f;
}

// ============================================================
// Init — loads alternate timecyc
// ============================================================

void Weather_Init(const char *gameDir){
	if(g_weatherInitialized) return;
	if(!gameDir || !gameDir[0]){
		dbglog("Weather_Init: null/empty gameDir - skipped");
		return;
	}
	g_weatherInitialized = true;

	char path[MAX_PATH];

	// Load alternate timecyc (weathers2.dat)
	snprintf(path, sizeof(path), "%s\\data\\weathers2.dat", gameDir);
	g_altLoaded = ParseTimecycFile(path, g_altTimecyc);
	dbglog("Weather_Init: weathers2=%s", g_altLoaded ? "OK" : "FAIL");

	// Load the vanilla timecyc too (altTimecycEnable=0 path: Dir-column
	// restore only, see Weather_ApplyDirColumn).
	snprintf(path, sizeof(path), "%s\\data\\timecyc.dat", gameDir);
	g_baseLoaded = ParseTimecycFile(path, g_baseTimecyc);
	dbglog("Weather_Init: timecyc=%s", g_baseLoaded ? "OK" : "FAIL");
}


// ============================================================
// Update — called each frame after CTimeCycle::Update()
// Blends game's m_CurrentColours with alternate timecyc values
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
// and never runs at night, on blue weather 0, inside a cutscene, under
// legacyFaithful or in altTimecycEnable=1 mode.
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
	// (missing timecyc, special colour states, out-of-range weather id) and
	// a stale gate would keep A2 (building ambient cap) / A4 (CF tint)
	// engaged through the next night, interior or cutscene frame. The
	// vanilla branch below re-computes it from the live sky each frame.
	g_bldSkyGate = 0.0f;
	g_bldSkyRefL = 0.0f;

	if(!g_altLoaded && !g_baseLoaded){
		static bool s_loggedNoTimecyc = false;
		if(!s_loggedNoTimecyc){
			s_loggedNoTimecyc = true;
			dbglog("[wx_skip] no timecyc loaded (weathers2=FAIL timecyc=FAIL) - override inactive");
		}
		return;
	}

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

	// altTimecycEnable=0 (default): vanilla behavior. The weathers2.dat
	// set-2 overwrite below forces g_currentBlend=1.0 and replaces the
	// game's CColourSet ambient (near-black daytime) — skip the entire
	// overwrite block so the game's own ambient/sky/water values flow
	// through. EXCEPTION: directional. The game NEVER carries the timecyc
	// Dir column into m_CurrentColours, so restore ONLY that colour from
	// data\timecyc.dat (see Weather_ApplyDirColumn -> Weather__Dir*), or the
	// Rockstar illumination scalar under WX_SUNLIGHT_SOURCE_ILLUMINATION.
	if(!config || !config->altTimecycEnable){
		static bool s_loggedDisabled = false;
		if(!s_loggedDisabled){
			s_loggedDisabled = true;
			dbglog("[wx_amb] alt timecyc DISABLED (altTimecycEnable=0) - vanilla ambient in use");
		}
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
		return;
	}
	if(!g_altLoaded){
		static bool s_loggedNoAlt = false;
		if(!s_loggedNoAlt){
			s_loggedNoAlt = true;
			dbglog("[wx_skip] altTimecycEnable=1 but weathers2.dat failed to load - weather override inactive");
		}
		return;
	}

	// Get blend target from hash-based selector
	// Use old weather type for selection (the "current" weather)
	g_targetBlend = Weather_GetBlendFactor(oldW, curSlot);

	// Always apply weathers2.dat (set 2) immediately. Weather_SelectSet now
	// always returns WEATHER_SET_2, so g_targetBlend is always 1.0. The old
	// slow lerp (* 0.01f) ramped g_currentBlend 0→1 over ~7.6s, leaving a
	// startup transient where garages weren't yet black. Set directly instead.
	g_currentBlend = g_targetBlend;

	// If blend is negligible, skip override
	if(fabs(g_currentBlend) < 0.01f && fabs(g_targetBlend) < 0.01f){
		if(dbglog_throttle("wx_noblend"))
			dbglog("[wx_skip] blend negligible (current=%.3f target=%.3f) - override skipped",
			       g_currentBlend, g_targetBlend);
		return;
	}

	// Read game's current interpolated colour set
	extern CColourSet &CTimeCycle__m_CurrentColours;
	CColourSet &tc = CTimeCycle__m_CurrentColours;

	// Cache the game's original values for this frame. Blending in place from
	// tc would, at t<1, blend from last frame's already-blended output and
	// decay geometrically; always start from the original copy.
	CColourSet orig = tc;

	// Hour-interpolated alternate values for old and new weather
	TimecycF altOld, altNew;
	InterpTimecycEntry(oldW, curSlot, nextSlot, timeInterp, altOld);
	InterpTimecycEntry(newW, curSlot, nextSlot, timeInterp, altNew);

	// Blend game values with alternate values
	float t = g_currentBlend;
	float altR, altG, altB;

	// Sky top
	altR = altOld.skyTopR * (1.0f - wInterp) + altNew.skyTopR * wInterp;
	altG = altOld.skyTopG * (1.0f - wInterp) + altNew.skyTopG * wInterp;
	altB = altOld.skyTopB * (1.0f - wInterp) + altNew.skyTopB * wInterp;
	tc.skyTopR = (short)(orig.skyTopR * (1.0f - t) + altR * t);
	tc.skyTopG = (short)(orig.skyTopG * (1.0f - t) + altG * t);
	tc.skyTopB = (short)(orig.skyTopB * (1.0f - t) + altB * t);

	// Sky bottom
	altR = altOld.skyBotR * (1.0f - wInterp) + altNew.skyBotR * wInterp;
	altG = altOld.skyBotG * (1.0f - wInterp) + altNew.skyBotG * wInterp;
	altB = altOld.skyBotB * (1.0f - wInterp) + altNew.skyBotB * wInterp;
	tc.skyBotR = (short)(orig.skyBotR * (1.0f - t) + altR * t);
	tc.skyBotG = (short)(orig.skyBotG * (1.0f - t) + altG * t);
	tc.skyBotB = (short)(orig.skyBotB * (1.0f - t) + altB * t);
	// Clamp to valid range (0-255)
	if(tc.skyBotR < 0) tc.skyBotR = 0; if(tc.skyBotR > 255) tc.skyBotR = 255;
	if(tc.skyBotG < 0) tc.skyBotG = 0; if(tc.skyBotG > 255) tc.skyBotG = 255;
	if(tc.skyBotB < 0) tc.skyBotB = 0; if(tc.skyBotB > 255) tc.skyBotB = 255;

	// Also clamp sky top
	if(tc.skyTopR < 0) tc.skyTopR = 0; if(tc.skyTopR > 255) tc.skyTopR = 255;
	if(tc.skyTopG < 0) tc.skyTopG = 0; if(tc.skyTopG > 255) tc.skyTopG = 255;
	if(tc.skyTopB < 0) tc.skyTopB = 0; if(tc.skyTopB > 255) tc.skyTopB = 255;

	// Ambient
	altR = altOld.ambR * (1.0f - wInterp) + altNew.ambR * wInterp;
	altG = altOld.ambG * (1.0f - wInterp) + altNew.ambG * wInterp;
	altB = altOld.ambB * (1.0f - wInterp) + altNew.ambB * wInterp;
	tc.ambientR = orig.ambientR * (1.0f - t) + (altR / 255.0f) * t;
	tc.ambientG = orig.ambientG * (1.0f - t) + (altG / 255.0f) * t;
	tc.ambientB = orig.ambientB * (1.0f - t) + (altB / 255.0f) * t;
	// Clamp ambient (float, 0.0-1.0 range typically)
	if(tc.ambientR < 0.0f) tc.ambientR = 0.0f; if(tc.ambientR > 1.0f) tc.ambientR = 1.0f;
	if(tc.ambientG < 0.0f) tc.ambientG = 0.0f; if(tc.ambientG > 1.0f) tc.ambientG = 1.0f;
	if(tc.ambientB < 0.0f) tc.ambientB = 0.0f; if(tc.ambientB > 1.0f) tc.ambientB = 1.0f;

	// Directional: the timecyc Dir column has no CColourSet slot (+0x18 is
	// ambient-before-brightness), so it is carried in Weather__Dir* instead.
	if(WX_SUNLIGHT_SOURCE == WX_SUNLIGHT_SOURCE_ILLUMINATION){
		// Rockstar source: one grey scalar for all three channels, no Dir
		// column and no blend from the previous value (see WX_SUNLIGHT_SOURCE).
		Weather_ApplyRockstarSunScalar();
	}else{
		// Invariant: the Dir column blends only from its own previous value,
		// never from ambient-before-brightness (that belongs to the Amb
		// column); at the forced t=1.0 the base drops out, so the result is
		// the pure alternate Dir.
		const float dirBaseR = Weather__DirRed;
		const float dirBaseG = Weather__DirGreen;
		const float dirBaseB = Weather__DirBlue;
		altR = altOld.dirR * (1.0f - wInterp) + altNew.dirR * wInterp;
		altG = altOld.dirG * (1.0f - wInterp) + altNew.dirG * wInterp;
		altB = altOld.dirB * (1.0f - wInterp) + altNew.dirB * wInterp;

		// Sanity floor: Weather_SelectSet always picks set 2, so a zero/garbage
		// Dir column (unparsed entry, bad data) in weathers2.dat would black out
		// the sun light. Fall back to the previous good value (seeded from
		// pDirect) and warn once. This never reads ambient: the Dir column
		// blends only from its own previous value (L63/M2 contract).
		if(!(altR > 0.0f) && !(altG > 0.0f) && !(altB > 0.0f)){
			static bool s_loggedBadDir = false;
			if(!s_loggedBadDir){
				s_loggedBadDir = true;
				dbglog("[wx_dir] bad Dir column (%.1f,%.1f,%.1f) w=%d/%d slot=%d - falling back",
				       altR, altG, altB, oldW, newW, curSlot);
			}
			if(Weather__DirRed > 0.0f || Weather__DirGreen > 0.0f || Weather__DirBlue > 0.0f){
				altR = Weather__DirRed   * 255.0f;
				altG = Weather__DirGreen * 255.0f;
				altB = Weather__DirBlue  * 255.0f;
			}else if(pDirect){
				altR = pDirect->color.red   * 255.0f;
				altG = pDirect->color.green * 255.0f;
				altB = pDirect->color.blue  * 255.0f;
			}
		}

		Weather__DirRed   = dirBaseR * (1.0f - t) + (altR / 255.0f) * t;
		Weather__DirGreen = dirBaseG * (1.0f - t) + (altG / 255.0f) * t;
		Weather__DirBlue  = dirBaseB * (1.0f - t) + (altB / 255.0f) * t;
		// Clamp directional
		if(Weather__DirRed < 0.0f) Weather__DirRed = 0.0f; if(Weather__DirRed > 1.0f) Weather__DirRed = 1.0f;
		if(Weather__DirGreen < 0.0f) Weather__DirGreen = 0.0f; if(Weather__DirGreen > 1.0f) Weather__DirGreen = 1.0f;
		if(Weather__DirBlue < 0.0f) Weather__DirBlue = 0.0f; if(Weather__DirBlue > 1.0f) Weather__DirBlue = 1.0f;
	}
	// The RpLight consumer needs the colour pushed explicitly.
	Weather_SyncDirectionalLight();

	// Sun core
	altR = altOld.sunCoreR * (1.0f - wInterp) + altNew.sunCoreR * wInterp;
	altG = altOld.sunCoreG * (1.0f - wInterp) + altNew.sunCoreG * wInterp;
	altB = altOld.sunCoreB * (1.0f - wInterp) + altNew.sunCoreB * wInterp;
	tc.sunCoreR = (short)(orig.sunCoreR * (1.0f - t) + altR * t);
	tc.sunCoreG = (short)(orig.sunCoreG * (1.0f - t) + altG * t);
	tc.sunCoreB = (short)(orig.sunCoreB * (1.0f - t) + altB * t);
	if(tc.sunCoreR < 0) tc.sunCoreR = 0; if(tc.sunCoreR > 255) tc.sunCoreR = 255;
	if(tc.sunCoreG < 0) tc.sunCoreG = 0; if(tc.sunCoreG > 255) tc.sunCoreG = 255;
	if(tc.sunCoreB < 0) tc.sunCoreB = 0; if(tc.sunCoreB > 255) tc.sunCoreB = 255;

	// Sun corona
	altR = altOld.sunCoronaR * (1.0f - wInterp) + altNew.sunCoronaR * wInterp;
	altG = altOld.sunCoronaG * (1.0f - wInterp) + altNew.sunCoronaG * wInterp;
	altB = altOld.sunCoronaB * (1.0f - wInterp) + altNew.sunCoronaB * wInterp;
	tc.sunCoronaR = (short)(orig.sunCoronaR * (1.0f - t) + altR * t);
	tc.sunCoronaG = (short)(orig.sunCoronaG * (1.0f - t) + altG * t);
	tc.sunCoronaB = (short)(orig.sunCoronaB * (1.0f - t) + altB * t);
	if(tc.sunCoronaR < 0) tc.sunCoronaR = 0; if(tc.sunCoronaR > 255) tc.sunCoronaR = 255;
	if(tc.sunCoronaG < 0) tc.sunCoronaG = 0; if(tc.sunCoronaG > 255) tc.sunCoronaG = 255;
	if(tc.sunCoronaB < 0) tc.sunCoronaB = 0; if(tc.sunCoronaB > 255) tc.sunCoronaB = 255;

	// NOTE: sun corona/core/streak config multipliers are applied once, in
	// Weather_ApplySunConfig(). Do not scale them here or the effect doubles.

	// Fog — clamp fogStart to valid range
	float altFog = altOld.fogSt * (1.0f - wInterp) + altNew.fogSt * wInterp;
	tc.fogStart = orig.fogStart * (1.0f - t) + altFog * t;
	if(tc.fogStart < 0.0f) tc.fogStart = 0.0f;

	// Low clouds
	altR = altOld.lowCloudsR * (1.0f - wInterp) + altNew.lowCloudsR * wInterp;
	altG = altOld.lowCloudsG * (1.0f - wInterp) + altNew.lowCloudsG * wInterp;
	altB = altOld.lowCloudsB * (1.0f - wInterp) + altNew.lowCloudsB * wInterp;
	tc.lowCloudsR = (short)(orig.lowCloudsR * (1.0f - t) + altR * t);
	tc.lowCloudsG = (short)(orig.lowCloudsG * (1.0f - t) + altG * t);
	tc.lowCloudsB = (short)(orig.lowCloudsB * (1.0f - t) + altB * t);
	if(tc.lowCloudsR < 0) tc.lowCloudsR = 0; if(tc.lowCloudsR > 255) tc.lowCloudsR = 255;
	if(tc.lowCloudsG < 0) tc.lowCloudsG = 0; if(tc.lowCloudsG > 255) tc.lowCloudsG = 255;
	if(tc.lowCloudsB < 0) tc.lowCloudsB = 0; if(tc.lowCloudsB > 255) tc.lowCloudsB = 255;

	Weather_LogHour("alt", time, curSlot, nextSlot, timeInterp, oldW, newW, wInterp, t);
}

// W5 backport: altTimecycEnable gate + Dir-column restore.
// RAGE-8 #3: selectable sun-light source (Dir column vs Rockstar illumination
// scalar) - WX_SUNLIGHT_SOURCE at the top of this file.
