// weather_internal.h - shared contract between the weather translation units.
// Split out of weather.cpp: entry/float views of a timecyc entry plus the
// helpers now called across files. No state is owned here.

#pragma once

// ============================================================
// Game's timecyc data (184 entries = 23 weathers × 8 time slots)
// These are the static arrays that CTimeCycle::Initialise() fills
// ============================================================

// We store our own copy of the alternate timecyc data
// Format matches CTimeCycle static arrays exactly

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
// space, altTimecycEnable picks the timecyc file), so it is a documented
// constant. To make it INI-selectable:
//   skygfx.h : int sunLightFromDirColumn;   // in struct Config
//   main.cpp : c->sunLightFromDirColumn = readint(cfg.get("SkyGfx",
//              "sunLightFromDirColumn", ""), 0);
// then use that field instead of WX_SUNLIGHT_SOURCE below.
#define WX_SUNLIGHT_SOURCE_DIR_COLUMN   0
#define WX_SUNLIGHT_SOURCE_ILLUMINATION 1
static const int WX_SUNLIGHT_SOURCE = WX_SUNLIGHT_SOURCE_DIR_COLUMN;

// Float view of the TimecycEntry fields consumed by Weather_Update. The
// alternate timecyc is interpolated between the current and next hour slot,
// so the values can no longer stay in the entry's integer types.
struct TimecycF {
	float ambR, ambG, ambB;
	float dirR, dirG, dirB;
	float skyTopR, skyTopG, skyTopB;
	float skyBotR, skyBotG, skyBotB;
	float sunCoreR, sunCoreG, sunCoreB;
	float sunCoronaR, sunCoronaG, sunCoronaB;
	float fogSt;
	float lowCloudsR, lowCloudsG, lowCloudsB;
};
// Timecyc data: set 2 = weathers2.dat, set 1 = data\timecyc.dat (vanilla).
extern TimecycEntry g_altTimecyc[184];
extern TimecycEntry g_baseTimecyc[184];

// weather_timecyc.cpp
bool ParseTimecycFile(const char *path, TimecycEntry *dst);
void InterpTimecycEntry(int weather, int curSlot, int nextSlot, float timeInterp, TimecycF &out);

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
