#pragma once
// =============================================================================
// atmos_system.h - ONE atmosphere system: single-source weather-class /
// altitude / timecycle resolver shared by every atmospheric consumer.
//
// Rule for all atmospheric effects (fog, smog, IBL boost, colourcycle grade,
// A1 sky lift / A2 ambient cap, cloud coverage): NO consumer re-reads
// CWeather::Old/New/Interpolation, CWeather::Foggyness, the camera altitude or
// its own weather-id table. Everything derives from Atmos_Resolve(), which
// reads:
//   (a) the engine's CTimeCycle__m_CurrentColours - the vanilla SoT, already
//       computed from whatever data\timecyc.dat is in the game dir and already
//       carrying the vanilla smog altitude blend (CalcColoursForPoint),
//   (b) the live weather blend globals (Old/New/Interpolation/Foggyness/
//       CloudCoverage),
//   (c) the camera world Z (LLM altitude gate),
//   (d) the A1 overcast lift gate globals (weather.cpp).
// Same frame inputs => identical output for every consumer. One bounded,
// change-gated [Atmos] correlation receipt is emitted by the resolver
// (definition in postfx_atmos.cpp).
// =============================================================================

#include "skygfx.h"

struct AtmosFrame {
	// --- raw weather blend (validated, NaN-folded) ---------------------------
	int   oldW, newW;        // 0..22, or -1 when the game value is out of range
	float wInterp;           // old -> new 0..1
	bool  wxValid;           // both weather ids in range

	// --- weather classes: THE one classification table -----------------------
	float wFog;              // 9 FOGGY_SF
	float wRain;             // 8 RAINY_SF + 16 RAINY_COUNTRYSIDE
	float wSand;             // 19 SANDSTORM_DESERT
	float wSmog;             // 2 EXTRASUNNY_SMOG_LA + 3 SUNNY_SMOG_LA (un-gated)
	float wCloudy;           // 4 CLOUDY_LA
	float foggy;             // CWeather::Foggyness 0..1
	float cloudCoverage;     // CWeather::CloudCoverage 0..1 (DynamicSky input)

	// --- altitude gate (vanilla CalcColoursForPoint TimeCycle.cpp:308) ------
	float camZ;              // camera world z (m, clamped for receipt)
	float altF;              // vanilla f: 0 at <=20 m (smog row) .. 1 at >=220 m (clean row)
	float smogAlt;           // 1 - altF

	// --- smog: THE smog amount every consumer reads ---------------------------
	float smogAmt;           // wSmog * smogAlt (0..1)
	float iblSmogBoost;      // == smogAmt (postfx_ibl c8.w / DynamicSky)

	// --- sky / day-night (the "sky the player sees" signal) -----------------
	float skyLuma;           // Rec.709 mean of skyTop/skyBot 0..1
	float night;             // 0 day .. 1 night ramp

	// --- overcast A1 gate (weather.cpp) - ambient cap / CF tint correlation --
	float skyLiftGate;       // g_bldSkyGate 0..1
	float skyRefL;           // g_bldSkyRefL pre-lift sky luminance

	// --- fog density multiplier (range/colour resolved by DrawHeightFog) -----
	float fogDensityMult;    // wxMult 1..1.80

	// --- colourcycle smog blend ----------------------------------------------
	float ccSmogCleanW;      // weight of the clean twin row = altF (0 smog row .. 1 clean row)
	bool  ccSmogActive;      // true when old or new is a smog weather (2/3)

	// --- timecycle snapshot (the SoT values this frame resolved from) --------
	short tcSkyTop[3], tcSkyBot[3];
	float tcFogStart, tcFarClip;
};

// Resolve the frame's atmosphere. Pure read of live game state + config;
// idempotent within a frame, safe to call from any postfx pass. Also emits
// the single bounded [Atmos] correlation receipt (change-gated, capped).
void Atmos_Resolve(AtmosFrame &out);

// The ONE weather-id classification table (vanilla eWeatherType.h ids 0..22).
bool Atmos_IsSmogWeather(int id);    // 2 EXTRASUNNY_SMOG_LA, 3 SUNNY_SMOG_LA
bool Atmos_IsFogWeather(int id);     // 9 FOGGY_SF
bool Atmos_IsRainWeather(int id);    // 8 RAINY_SF, 16 RAINY_COUNTRYSIDE
bool Atmos_IsSandWeather(int id);    // 19 SANDSTORM_DESERT
bool Atmos_IsCloudyWeather(int id);  // 4 CLOUDY_LA
int  Atmos_SmogCleanTwin(int id);    // 2 -> 0, 3 -> 1, else -1 (vanilla TimeCycle.cpp:319-329)
