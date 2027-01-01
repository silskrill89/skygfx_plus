// weather_internal.h - shared contract between the weather translation units.
// Split out of weather.cpp: entry views of a timecyc entry plus the helpers
// called across files. No state is owned here.

#pragma once

// ============================================================
// Game's timecyc data (184 entries = 23 weathers × 8 time slots)
// These are the static arrays that CTimeCycle::Initialise() fills
// ============================================================

// Mod-side copy of the game dir data\timecyc.dat (the SAME file the engine
// loads - vanilla or whatever timecyc is installed). Kept ONLY because the
// timecyc "Dir" column has no CColourSet slot: CTimeCycle drops it, so
// Weather_ApplyDirColumn restores it from this parse. Every other timecycle
// value is read from the engine's CTimeCycle__m_CurrentColours (source of
// truth; the engine already applies the vanilla smog altitude blend).
// The exp-19 weathers2.dat set-2 copy (g_altTimecyc) was removed.

struct TimecycEntry {
	unsigned char ambR, ambG, ambB;
	unsigned char ambObjR, ambObjG, ambObjB;
	unsigned char dirR, dirG, dirB;
	unsigned char skyTopR, skyTopG, skyTopB;
	unsigned char skyBotR, skyBotG, skyBotB;
	unsigned char sunCoreR, sunCoreG, sunCoreB;
	unsigned char sunCoronaR, sunCoronaG, sunCoronaB;
	signed char sunSz, sprSz, sprBght;
	unsigned char shdw, lightShd, poleShd;
	signed short farClp, fogSt;
	unsigned char lightOnGround;
	unsigned char lowCloudsR, lowCloudsG, lowCloudsB;
	unsigned char fluffyCloudR, fluffyCloudG, fluffyCloudB;
	unsigned char waterR, waterG, waterB, waterA;
	unsigned char postFx1R, postFx1G, postFx1B, postFx1A;
	unsigned char postFx2R, postFx2G, postFx2B, postFx2A;
	unsigned char cloudAlpha;
	unsigned int highLightMinIntensity;
	unsigned short waterFogAlpha;
	float illumination;
};

// Sun-light colour source (RAGE-8 #3). Weather__Dir* stays the single carrier
// of the sun light colour in both modes; only where its value comes from
// changes:
//   DIR_COLUMN   : the timecyc "Dir" RGB column (current/default behaviour).
//   ILLUMINATION : Rockstar's grey scalar for all three channels,
//                  m_fIllumination * 255/256 * CCoronas::LightsMult
//                  (CTimeCycle::SetLightsWithTimeOfDayColour).
// No existing Config value expresses this (usePCTimecyc is the PS2->PC colour
// space, unrelated), so it is a documented constant. To make it INI-selectable:
//   skygfx.h : int sunLightFromDirColumn;   // in struct Config
//   main.cpp : c->sunLightFromDirColumn = readint(cfg.get("SkyGfx",
//              "sunLightFromDirColumn", ""), 0);
// then use that field instead of WX_SUNLIGHT_SOURCE below.
#define WX_SUNLIGHT_SOURCE_DIR_COLUMN   0
#define WX_SUNLIGHT_SOURCE_ILLUMINATION 1
static const int WX_SUNLIGHT_SOURCE = WX_SUNLIGHT_SOURCE_DIR_COLUMN;

// Timecyc data: the game dir data\timecyc.dat (vanilla or installed mod).
extern TimecycEntry g_baseTimecyc[184];

// weather_timecyc.cpp
bool ParseTimecycFile(const char *path, TimecycEntry *dst);

// weather_dir.cpp
extern bool g_dirAppliedOnce;
bool Weather_SyncDirectionalLight(void);
void Weather_ApplyDirColumn(const TimecycEntry *set, int oldW, int newW,
                            int curSlot, int nextSlot, float timeInterp, float wInterp);

// weather_sun.cpp
bool Weather_ApplyRockstarSunScalar(void);

// weather.cpp
void Weather_LogHour(const char *path, float time, int curSlot, int nextSlot,
                     float timeInterp, int oldW, int newW, float wInterp, float blend);
