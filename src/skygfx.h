#pragma once
#define _CRT_SECURE_NO_WARNINGS
#pragma warning(disable: 4244)	// int to float
#pragma warning(disable: 4800)	// int to bool
#pragma warning(disable: 4838)  // narrowing conversion
#pragma warning(disable: 4996)  // strcmpi

#define _USE_MATH_DEFINES

#include <windows.h>
#include <rwcore.h>
#include <rwplcore.h>
#include <rpworld.h>
#include <rpmatfx.h>
#include <d3d9.h>
#include <d3d9types.h>
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include "resource.h"
#include "MemoryMgr.h"
#include "Pools.h"
#include "LinkList.h"
#include "waterPipe.h"	// WaterProfile / WaterOverrides (water-modes unification)

// d3d9types.h only defines the four D3DCOLORWRITEENABLE_* channel bits —
// there is no "ALL" macro in the SDK. Colour-write repair (pipeEnterAlphaMode
// / pipeForceAlphaBlock) needs the mask that enables every channel.
#ifndef D3DCOLORWRITEENABLE_ALL
#define D3DCOLORWRITEENABLE_ALL \
	(D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN| \
	 D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_ALPHA)
#endif

typedef uint8_t uint8, uchar;
typedef uint16_t uint16, ushort;
typedef uint32_t uint32, uint;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef bool bool8;

// Fix for _mm_loadu_si64 intrinsic - x64 only, map to x86 equivalent
#ifdef _M_X86
#define _mm_loadu_si64 _mm_loadu_si32
#endif

extern HMODULE dllModule;
void dbglog(const char *fmt, ...);

enum LogLevel { LOG_TRACE = -1, LOG_INFO = 0, LOG_WARN = 1, LOG_ERROR = 2, LOG_FATAL = 3 };
void dbglog_loc(LogLevel level, const char *file, int line, const char *func, const char *fmt, ...);

#define dbglog_warn(...) dbglog_loc(LOG_WARN, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)
#define dbglog_err(...) dbglog_loc(LOG_ERROR, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)

// ---- Performance timing ----
extern LARGE_INTEGER perfFreq;
extern double perfFreqInv;
// perfFreq/perfFreqInv are filled lazily on first use and read by every thread
// that times anything (render, main, VEH). /Zc:threadSafeInit- means a
// function-local static with a constructor is NOT initialized atomically, so the
// cache stays plain zero-initialized POD (the two globals above) published
// behind an interlocked gate: 0 = uninitialized, 1 = initializing, 2 = ready.
// The winner queries QPF once and publishes; losers wait for state 2. Volatile
// reads have acquire semantics on x86 (/volatile:ms) and InterlockedExchange is
// a full barrier, so a thread that leaves the spin sees the published values.
inline void perfInit(){
	static volatile LONG state = 0; // zero-init POD: no guard, no dynamic init
	if(state == 2) return;
	if(InterlockedCompareExchange(&state, 1, 0) == 0){
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		perfFreq = f;
		perfFreqInv = 1.0 / (double)f.QuadPart;
		InterlockedExchange(&state, 2);
	}else{
		while(state != 2) Sleep(0);
	}
}
inline double perfNow(){
	perfInit();
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return (double)t.QuadPart * perfFreqInv * 1000.0;
}
struct PerfTimer {
	const char *name;
	double startMs;
	PerfTimer(const char *n) : name(n), startMs(perfNow()) {}
	~PerfTimer(){ dbglog("PERF [%s] %.2f ms", name, perfNow() - startMs); }
};
#define PERF_SCOPE(name) PerfTimer _perf##__LINE__(name)

// Rate-limited logging: logs at most once per interval (ms)
#define DBGLOG_THROTTLE_MS 2000

// Lock for the throttle stamp ring. The 64-slot array is shared by every
// thread that logs (render, main, VEH/crash), so check-then-stamp must be
// atomic as a pair: otherwise two threads can read the same stale stamp and
// both emit, breaking the "at most once per interval" contract. The section
// is process-lifetime (never deleted) and recursive, so a VEH firing on a
// thread that is already inside it cannot deadlock.
//
// The build disables thread-safe local-static init (/Zc:threadSafeInit-), so a
// function-local static with a constructor is NOT initialized atomically on
// first use. This storage is zero-initialized POD instead (constant init, no
// dynamic init, no guard), and the section is created exactly once behind an
// interlocked gate: the winner initializes it, losers wait for state 2.
struct DbglogThrottleLock {
	CRITICAL_SECTION cs;
	volatile LONG state; // 0 = uninitialized, 1 = initializing, 2 = ready
};

inline DbglogThrottleLock *dbglog_throttleLock() {
	static DbglogThrottleLock lock; // zero-init only: no thread-safe-init needed
	if(lock.state != 2){
		if(InterlockedCompareExchange(&lock.state, 1, 0) == 0){
			InitializeCriticalSection(&lock.cs);
			InterlockedExchange(&lock.state, 2);
		}else{
			while(lock.state != 2) Sleep(0);
		}
	}
	return &lock;
}

// Returns true if the log should be emitted this call
inline bool dbglog_throttle(const char *tag) {
	static double lastTime[64] = {};
	int idx = 0;
	for(const char *p = tag; *p; p++) idx = idx * 31 + (unsigned char)*p;
	idx = (idx & 0x7FFFFFFF) % 64;
	double now = perfNow();
	DbglogThrottleLock *lock = dbglog_throttleLock();
	EnterCriticalSection(&lock->cs);
	bool allow = (now - lastTime[idx]) >= DBGLOG_THROTTLE_MS;
	if(allow) lastTime[idx] = now;
	LeaveCriticalSection(&lock->cs);
	return allow;
}

// ---- First-run-only guard: logs exactly once per tag ----
inline bool dbglog_first(const char *tag) {
	static bool fired[64] = {};
	int idx = 0;
	for(const char *p = tag; *p; p++) idx = idx * 31 + (unsigned char)*p;
	idx = (idx & 0x7FFFFFFF) % 64;
	DbglogThrottleLock *lock = dbglog_throttleLock();
	EnterCriticalSection(&lock->cs);
	bool first = !fired[idx];
	fired[idx] = true;
	LeaveCriticalSection(&lock->cs);
	return first;
}

// ---- Scope tag registry: maps address→name for crash backtrace hints ----
#define SCOPE_TAG_MAX 64
struct ScopeTag {
	const char *name;
	void *addr;
};
extern ScopeTag g_scopeTags[SCOPE_TAG_MAX];
extern int g_scopeTagCount;
extern int g_scopeTagLock; // simple volatile int used as spinlock from single thread

void diag_registerScope(const char *name, void *addr);
void diag_lookupScope(void *addr, char *outName, int outSize, int *outOffset);

// Logger ring buffer for crash dump
void diag_ringPut(const char *msg);
void diag_ringDump(void);

// First-run-only guard macros for pass lifecycle
#define DBGLOG_ENTER(name) do { \
	static bool _entered = false; \
	if(!_entered) { _entered = true; dbglog("%s enter", name); } \
} while(0)

#define DBGLOG_EXIT_OK(name) do { \
	static bool _exited = false; \
	if(!_exited) { _exited = true; dbglog("%s exit ok", name); } \
} while(0)

#define DBGLOG_BAIL(name, reason) do { \
	static bool _bailed = false; \
	if(!_bailed) { _bailed = true; dbglog("%s exit BAIL: %s", name, reason); } \
} while(0)

#define nil NULL
#define VERSION 0x370

#include "gta.h"


enum CarPipeline
{
	CAR_PS2,
	CAR_PC,
	CAR_XBOX,
	CAR_SPEC,
	CAR_MOBILE,
	CAR_NEO,
	CAR_LCS,
	CAR_VCS,
	CAR_ENV,
	CAR_GTAIV,
	CAR_MODERN, // PBR with glass, 4 color channels, GGX specular

	NUMCARPIPES
};

enum BuildingPipeline
{
	BUILDING_PS2,
	BUILDING_XBOX,
	BUILDING_GTAIV,
	BUILDING_PBR,

	NUMBUILDINGPIPES
};

// Unified Pipeline - single setting controls all asset types
enum Pipeline
{
	PIPELINE_PBR,      // Unified PBR for all assets (buildings, vehicles, peds, terrain, vegetation, water)
	PIPELINE_PS2,      // PS2-style rendering (locked preset)
	PIPELINE_XBOX,     // Xbox-style rendering (locked preset)
	PIPELINE_MOBILE,   // Mobile-style rendering (locked preset)
	PIPELINE_GTAIV,    // GTA IV-style rendering (locked preset)
	PIPELINE_GTA5,     // GTA V-style rendering (dedicated RAGE lane; PBR base pipes)

	NUMPIPELINES
};

enum DefinedVertexShader
{
	DEFAULT,
	WIND,

	NUMSHADERS
};

// Game presets - emulates specific game/platform combinations
enum GamePreset
{
	PRESET_CUSTOM = -1,    // Manual settings (legacy behavior)

	// GTA III presets
	PRESET_III_PS2,
	PRESET_III_XBOX,
	PRESET_III_PC,

	// GTA Vice City presets
	PRESET_VC_PS2,
	PRESET_VC_XBOX,
	PRESET_VC_PC,

	// GTA San Andreas presets
	PRESET_SA_PS2,
	PRESET_SA_XBOX,
	PRESET_SA_PC,

	// GTA Liberty City Stories
	PRESET_LCS_PS2,

	// GTA Vice City Stories
	PRESET_VCS_PS2,

	// GTA IV presets
	PRESET_IV_XBOX360,
	PRESET_IV_PC,

	// Best-of-all default (PC pipe with best settings from all versions)
	PRESET_BEST_PC,

	// Maximum (Default) — maxed modern components (PBR building + Modern PBR vehicle
	// + Modern colour filter + IV grade) applied as the default on fresh/absent gamePreset.
	// Enum identifier kept stable for compatibility; display name lives in presets_table.cpp.
	PRESET_SKYGFXPLUSULTRAMAXDELUXE,

	// Basically-vanilla graphics: every visual feature OFF/at its vanilla
	// value, pipes on their vanilla-equivalent legacy values.
	PRESET_VANILLA,
	// Vanilla + PC quality-of-life fixes (sun/cutscene glare, corona z-test;
	// HUD/widescreen have no Config fields in this tree) with every graphics
	// enhancement still off.
	PRESET_VANILLA_QOL,

	NUM_PRESETS
};

// Preset configuration - defines what each preset sets
struct PresetConfig
{
	const char *name;
	int buildingPipe;
	int vehiclePipe;
	int colorFilter;
	int ps2ModulateGlobal;
	int dualPassGlobal;
	int radiosity;
	int doRadiosity;
	int vcsTrails;
	int pedShadows;
	int stencilShadows;
	int grainFilter;
	int infraredVision;
	int nightVision;
	int ssaoEnable;
	int smaaEnable;			// >=0 = assign, -1 = leave the live Config value unchanged
	int smaaPreset;
	int ivGradeEnable;
	// Ordinary columns appended after ivGradeEnable (never reorder existing fields).
	// -1 = leave the live Config value unchanged; set only when >= 0.
	int detailMaps;
	int stochastic;
	int doglare;
	int neoWaterDrops;
	int envMapSize;
	float envMapFarClipMult;	// >= 0.0f = assign, < 0.0f = leave unchanged
};

extern const PresetConfig presetConfigs[NUM_PRESETS];
extern const char *presetNames[NUM_PRESETS + 1];

struct Config {
	// these are at fixed offsets
	int version;			// for other modules
	int preset;				// GamePreset enum (-1 = custom/manual)
	RwBool fixGrassPlacement;	// offset +8, pinned: fixSeed asm reads [ecx+8] in main.cpp
	RwBool doglare;			// offset +12, pinned: doglare asm reads [ecx+12] in main.cpp;
							// canonical INI key is `sunGlare` (main_config.cpp reads/writes
							// sunGlare <-> doglare); preset column is PresetConfig::doglare

	// Unified Pipeline - single setting controls all asset types
	int pipeline;			// Pipeline enum (PBR, PS2, Xbox, Mobile, GTAIV)

	int buildingPipe;		// Internal: mapped from pipeline
	int tagsBuildingPipe;
	RwBool ps2ModulateBuilding;
	RwBool dualPassBuilding;

	// ---- PBR building env / reflection (ported from the GTA IV building path)
	// Consumed by main_building() in VehiclePBR_Modern.hlsl through PS c47 and
	// uploaded per mesh by the PBR cb (buildingPipe.cpp); full contract in the
	// env block at the end of main_building.
	//
	// bldEnvReflect (default 1): restores the env-mapped-material reflection
	//   that the IV/PS2/Xbox building cbs all run (branch on
	//   `*(int*)&surfaceProps.specular & 1`, additive
	//   Envcolor = 192/128 * shininess pass — buildingPipe PS2 :683,
	//   Xbox :809) and the PBR cb had NO branch for. Those materials rendered
	//   flat under Building=PBR. 0 = off.
	RwBool bldEnvReflect;
	// bldSkyReflect (0.0-1.0, default 0.15, 0 = off): the superset term IV does
	//   NOT have — a Fresnel-weighted reflection of the already-bound IBL sky
	//   capture for materials without their own env map. Energy-consistent
	//   (F*env + (1-F)*body, weight forced to 0 when the capture is empty) so
	//   it can never darken a wall.
	float bldSkyReflect;

	RwBool usePCTimecyc;
	RwBool ps2ModulateGrass;
	RwBool grassAddAmbient;
	RwBool backfaceCull;
	RwBool dualPassDefault, dualPassGrass, dualPassVehicle, dualPassPed;
	int vehiclePipe;
	float neoShininessMult, neoSpecularityMult;
	int colorFilter;
	int infraredVision, nightVision, grainFilter;
	RwBool doRadiosity;
	int radiosityFilterPasses, radiosityRenderPasses;
	int radiosityIntensity;
	int offLeft, offRight, offTop, offBottom;
	RwBool vcsTrails;
	int trailsLimit, trailsIntensity, trailsResolution;
	int pedShadows, stencilShadows;
	int lightningIlluminatesWorld;
	RwBool neoWaterDrops;
	RwBool neoBloodDrops;

	RwBool ps2ModulateGlobal, dualPassGlobal;

	int keys[2];

	bool bYCbCrFilter;
	float lumaScale, lumaOffset;
	float cbScale, cbOffset;
	float crScale, crOffset;
	float rgb1Mult, rgb2Mult;
	int zwriteThreshold;
	int zwriteThresholdGrass;
	int zwriteThresholdPed;

	float leedsShininessMult;
	RwBool detailMaps;
	// Legacy detail/stochastic toggle: INI key `stochasticTexturing` (saved
	// under that name). Distinct from `noiseDetail` below (canonical key
	// `noiseDetail`, which falls back to stochasticTexturing then stochastic).
	RwBool stochastic;
	RwBool envMapUseLODs;
	int envMapSize;
	float envMapFarClipMult;

	int radiosity;
	int coronaZtest;

	// Sun flare control (PS2→PC conversion fix)
	// On PS2, GS modulation (A×B)/128 ≈ D3D MODULATE2X made sun corona look correct.
	// On PC, D3D9 (A×B)/255 is dimmer, but R* kept the same timecycle values.
	// The PBR tonemap amplifies these values further, causing massive flare blowout.
	float sunCoronaIntensity;	// 0.0-2.0, scales sunCoronaR/G/B (default 0.4)
	float sunCoreIntensity;		// 0.0-2.0, scales sunCoreR/G/B (default 0.6)
	float sunStreakIntensity;	// 0.0-2.0, scales spriteBrightness (default 0.5) — controls lens flare streak brightness
	float sunStreakSize;		// 0.0-2.0, scales spriteSize (default 0.6) — controls lens flare streak size

	float envShininessMult;
	float envSpecularityMult;
	float envPower;
	float envFresnel;

	// Normal mapping
	RwBool normalMapEnable;
	float normalMapIntensity;
	RwBool normalMapPlayerOnly;

	// Subsurface Scattering
	RwBool sssEnable;
	float sssIntensity;		// global intensity multiplier (0..1)
	float sssVegIntensity;	// vegetation-specific override
	float sssSkinIntensity;	// skin-specific override
	float sssClothIntensity;	// cloth-specific override

	// SSAO
	RwBool ssaoEnable;
	float ssaoRadius;
	float ssaoPower;
	float ssaoKernelSize;
	int ssaoSampleCount;

	// SSAO overhaul (quarter-res temporal)
	RwBool ssaoTemporalEnable;     // default 1
	float  ssaoTemporalBlend;      // default 0.1 (90% history)
	int    ssaoBlurPasses;         // default 2
	float  ssaoBlurRadius;         // default 3.0
	float  ssaoDepthThreshold;     // default 0.01
	// Quarter-res depth prepass (SSAO depth source after the INTZ depth hook
	// removal). Writes PBR building geometry into our own quarter-res depth
	// RT; default 0 until verified on hardware.
	RwBool depthPrepassEnable;

	// SMAA — single toggle, preset/temporal are internal constants
	RwBool smaaEnable;
	int _reserved_smaaPreset;      // padding — was smaaPreset, now internal constant
	RwBool _reserved_smaaPredication; // padding — was smaaPredication
	RwBool _reserved_smaaTemporal;    // padding — was smaaTemporal, now internal constant

	// Motion Blur (Burnout Paradise style)
	RwBool motionBlurEnable;
	float motionBlurStrength;		// 0.0-1.0, overall intensity
	float motionBlurRadial;			// 0.0-1.0, radial component from screen center
	float motionBlurSpeedFactor;		// 0.0-1.0, how much camera velocity affects blur
	RwBool motionBlurCameraAware;	// reduce blur when camera is moving fast

	// SSS Post-Process Blur (for skin translucency)
	// NOTE: This is a screen-space effect, not per-material. It blurs the entire
	// scene and preserves edges using depth. Best used with low strength values.
	// Does NOT conflict with the per-material SSS fields above.
	RwBool sssPostProcessEnable;
	float sssPostProcessStrength;	// 0.0-1.0, how much SSS blur to apply
	float sssPostProcessRadius;	// blur radius in pixels (higher = softer skin)
	float sssPostProcessThreshold;	// RETIRED: accepted but ignored - no render path reads it
					// (kept for Config layout: append-only struct)
	float sssAmbientBoost;		// 0.0-1.0 (default 1.0): scales the timecycle
					// ambient the SSS blur adds to character pixels
					// (shader c21). 0 = pure blur, no glow.

	// Skin Enhancement - wrap lighting for SSS approximation
	// NOTE: Works ON TOP of existing Rpskin rendering. Does NOT replace it.
	// Adds warm tint to shadow areas and improves specular highlights.
	RwBool skinEnhanceEnable;
	float skinWrapFactor;		// 0.0-1.0, how much light wraps around surface
	float skinSpecularPower;	// specular highlight sharpness
	float skinSpecularStrength;	// specular highlight intensity
	float skinSSSStrength;		// 0.0-1.0, SSS effect strength

	// Hair Enhancement - anisotropic highlights
	// NOTE: Works ON TOP of existing hair rendering. Uses depth derivatives
	// to estimate tangent direction for Kajiya-Kay anisotropic highlights.
	RwBool hairEnhanceEnable;
	float hairAnisotropicPower;		// highlight sharpness
	float hairAnisotropicStrength;	// highlight intensity
	float hairSSSStrength;			// 0.0-1.0, hair SSS strength

	// Vegetation Enhancement - improved grass/plant rendering
	// NOTE: Works ON TOP of existing grass rendering. Adds SSS-like translucency
	// and improved ambient lighting to vegetation.
	RwBool vegetationEnhanceEnable;
	float vegetationSSSStrength;	// 0.0-1.0, translucency strength
	float vegetationAmbientBoost;	// ambient light multiplier

	// GTA IV grade
	RwBool ivGradeEnable;
	float ivDesaturation;
	float ivGamma;
	float ivSaturation;
	float ivCurves;
	float ivVignetteIntensity;
	float ivVignetteRadius;
	float ivVignetteContrast;
	float ivBloomIntensity;
	float ivExposure;

	// Expanded Weather / Timecycle (GTA V style)
	// Sky colors
	float skyZenithR, skyZenithG, skyZenithB, skyZenithInten;
	float skyZenithTransR, skyZenithTransG, skyZenithTransB, skyZenithTransInten;
	float skyAzimuthEastR, skyAzimuthEastG, skyAzimuthEastB, skyAzimuthEastInten;
	float skyAzimuthTransR, skyAzimuthTransG, skyAzimuthTransB, skyAzimuthTransInten;
	float skyAzimuthWestR, skyAzimuthWestG, skyAzimuthWestB, skyAzimuthWestInten;
	float skyPlaneR, skyPlaneG, skyPlaneB, skyPlaneInten;
	
	// Sun
	float sunR, sunG, sunB;
	float sunDiscR, sunDiscG, sunDiscB;
	float sunDiscSize;
	float sunMiePhase, sunMieScatter, sunMieIntenMult;
	float sunInfluenceRadius, sunScatterInten;
	
	// Moon/Stars
	float moonR, moonG, moonB;
	float moonDiscSize;
	float moonInten, starsInten;
	float moonInfluenceRadius, moonScatterInten;

	// Light
	float lightDirR, lightDirG, lightDirB, lightDirMult;
	float lightDirAmbR, lightDirAmbG, lightDirAmbB, lightDirAmbInten, lightDirAmbIntenMult, lightDirAmbBounce;
	float lightAmbDownWrap;
	float lightNatAmbDownR, lightNatAmbDownG, lightNatAmbDownB, lightNatAmbDownInten;
	float lightNatAmbBaseR, lightNatAmbBaseG, lightNatAmbBaseB, lightNatAmbBaseInten, lightNatAmbBaseIntenMult;
	float lightArtifIntAmbDownR, lightArtifIntAmbDownG, lightArtifIntAmbDownB, lightArtifIntAmbDownInten;
	float lightArtifIntAmbBaseR, lightArtifIntAmbBaseG, lightArtifIntAmbBaseB, lightArtifIntAmbBaseInten;
	float lightArtifExtAmbDownR, lightArtifExtAmbDownG, lightArtifExtAmbDownB, lightArtifExtAmbDownInten;
	float lightArtifExtAmbBaseR, lightArtifExtAmbBaseG, lightArtifExtAmbBaseB, lightArtifExtAmbBaseInten;
	float pedLightR, pedLightG, pedLightB, pedLightMult;
	float pedLightDirX, pedLightDirY, pedLightDirZ;
	
	// PostFX
	float postfxExposure, postfxExposureMin, postfxExposureMax;
	float postfxBrightPassThreshWidth, postfxBrightPassThresh;
	float postfxIntensityBloom;
	float postfxCorrectR, postfxCorrectG, postfxCorrectB, postfxCorrectCutoff;
	float postfxShiftR, postfxShiftG, postfxShiftB, postfxShiftCutoff;
	float postfxDesaturation;
	float postfxNoise, postfxNoiseSize;
	
	// Vignette
	float vignetteIntensity, vignetteRadius, vignetteContrast;
	float vignetteR, vignetteG, vignetteB;
	
	// Color grading
	float gradTopR, gradTopG, gradTopB;
	float gradMidR, gradMidG, gradMidB;
	float gradBotR, gradBotG, gradBotB;
	float gradMidpoint, gradTopMidMidpoint, gradMidBotMidpoint;
	
	// Lens
	float lensDistortionCoeff, lensDistortionCubeCoeff;
	float lensChromaticAberrationCoeff, lensChromaticAberrationCubeCoeff;
	float lensArtefactsInten, lensArtefactsIntenMinExp, lensArtefactsIntenMaxExp;
	
	// Water
	float waterReflectionFarClip;
	RwBool waterParallaxEnable;
	float waterParallaxScale;
	float waterNormalStrength;
	float waterFresnelPower;
	float waterSpecularPower;
	float waterSpecularIntensity;
	float waterUnderwaterFog;
	float waterFoamThreshold;
	float waterFoamSoftness;
	float waterShallowR, waterShallowG, waterShallowB;
	float waterDeepR, waterDeepG, waterDeepB;
	// Water rewrite knobs (Xbox/IV-style water)
	float waterTileScale;          // detail normal UV frequency (higher = finer tiles)
	float waterShoreFade;          // metres of depth ramp for soft shore blending
	float waterTranslucency;       // master translucency/opacity scale
	float waterReflectionStrength; // reflection reflectivity cap (< 1, anti-chrome)
	int   waterUseTimecycle;       // 1 = water colour/alpha from timecyc, 0 = INI overrides
	int   waterStyle;              // 0 = Xbox (default), 1 = GTA IV, 2 = GTA V
	int   waterQuality;            // 0-3 (Low/Med/High/Ultra) cost tiers
	// Gerstner wave displacement (Water_VS c11). height is OPT-IN: 0 (default)
	// keeps the water plane flat so it can never intersect coast/land.
	float waterWaveHeight;         // metres of vertex displacement (0 = off)
	float waterWaveScale;          // wavelength/frequency multiplier
	float waterWaveSpeed;          // wave animation speed multiplier
	float waterWaveLength;         // primary wavelength in metres (default 34, second = /2)
	float waterWaveRate;           // angular-rate multiplier for both waves (default 1)
	// Water-modes unification: per-field overrides on top of the waterStyle
	// profile (waterPipe.h). The mask records which WaterProfile tunables an
	// INI key pins; waterPipe.cpp merges it into the c19-c22 upload and the
	// debug menu Water tab edits it. POD, zero-init like the rest of Config.
	WaterOverrides waterOverrides;
	
	// Weather cycle control
	int currentWeatherType;
	float weatherTransition;
	RwBool weatherCycleEnabled;
	int timecycleOverrideHour;
	RwBool timecycleOverrideEnabled;

	// Debug menu
	RwBool debugMenuOpen;

	// Unified Pipeline
	bool unifiedEnable;
	int unifiedVersion;
	float unifiedSatBoost, unifiedIblTintStrength;
	float unifiedSsaoNoiseScale;
	float unifiedVertexAOBoost, unifiedDayReduction, unifiedPointLightOverride;
	float unifiedSmaaThreshold, unifiedSmaaCornerRounding, unifiedSmaaMaxSearchSteps;
	bool unifiedShowMenu, unifiedShowOverlay, unifiedDebugOcclusion;
	bool unifiedEnablePrePass, unifiedEnableEdgeDetect, unifiedEnableOcclusion;
	bool unifiedEnableTimeOfDay, unifiedEnableVertexAO, unifiedEnablePointLightOverride;
	bool unifiedEnablePostPass, unifiedEnableIBL, unifiedEnableIBLTint;
	bool unifiedEnableSurfaceWeights, unifiedEnableGrading, unifiedEnableGamma;

	// Faux Normal Buffer (stereo disparity)
	RwBool normalBufferEnable;

	// 4-Pipe Chain
	RwBool pipeChainEnable;
	float pipeChainIntensity;

	// Debug toggles — individual effect enable/disable for isolation testing
	// Set to 0 in INI to bypass specific effects (helps find black screen cause)
	RwBool colorFilterEnable;		// 0=bypass colour filter entirely
	RwBool radiosityEnable;		// 0=disable radiosity postfx
	int radiosityAO;			// 1 = modulate radiosity by the SSAO buffer (AO-gated indirect)
	float radiosityAOStrength;	// AO blend strength 0..1 (0 = exact old output)
	RwBool grainEnable;			// 0=disable film grain
	int pipelineOverride;		// -1=use normal pipeline, 0-4=force specific pipeline

	// Debug dump — when 1, saves BMP checkpoints of key surfaces on first 5 frames
	RwBool postfxDumpDebug;		// 0=off, 1=on (default 0)

	// Atmospheric: Height Fog (Crytek exponential)
	RwBool heightFogEnable;		// 0=disable height fog
	float heightFogDensity;		// fog density (default 0.002)
	float heightFogHeightFalloff;	// height falloff factor (default 0.8)
	float heightFogStartHeight;	// fog start height in world units (default 0.0)
	float heightFogR, heightFogG, heightFogB; // fog color (from timecycle)
	float heightFogTimecycleScale;	// timecycle fog influence (0-5, default 1.0)

	// Atmospheric: God Rays (screen-space radial blur)
	RwBool godRaysEnable;		// 0=disable god rays
	float godRaysExposure;		// brightness per sample (default 0.0034)
	float godRaysDecay;		// falloff per sample (default 1.0)
	float godRaysDensity;		// ray density (default 0.84)
	float godRaysWeight;		// ray weight (default 1.0)
	int godRaysNumSamples;		// number of samples (default 20)

	// Velocity Buffer (per-pixel motion vectors via depth reconstruction)
	RwBool velocityBufferEnable;		// 0=disable velocity buffer

	// Forward+ Tiled Lighting (O3DE Atom-inspired 16×16 screen tiles)
	RwBool forwardPlusEnable;		// 0=disable forward+ lighting

	// PBR ambient floor — minimum ambient luminance for ped/vehicle PBR paths.
	// Keeps peds/vehicles visible at night without a gray veil (0.0-1.0; INI
	// read default 0.0 = off, opt-in)
	float pbrAmbientFloor;
	// Tonemap black-level lift — preserves deep shadow detail (sRGB domain).
	// Small value only affects near-black (0.0-0.05; INI read default 0.0 = off)
	float tonemapBlackLift;

	// PBR vehicle layer toggles — bitmask for modular layer isolation/tuning.
	// bit0=base diffuse, bit1=env reflection, bit2=sun/light specular,
	// bit3=rim light, bit4=IBL blend, bit5=sky tint, bit6=clearcoat spec,
	// bit7=normal buffer. Default 255 = all layers on.
	int vehPBRLayers;

	// Non-prelit prelight fallback for the PBR/Modern vehicle VS
	// (main_vehiclePBR, VS c28.x). SA vehicle geometry ships WITHOUT
	// rpGEOMETRYPRELIT (1793/1793 meshes in skygfx_dbg.log), so the VS
	// prelight term (IN.Color * surfProps.w) is identically 0 and the only
	// shade-side light left is timecycle ambient * material ambient
	// (0.03*0.5 ≈ 0.02) -> black silhouette boxes. When the geometry has no
	// baked prelight the VS floors its lit colour at this value BEFORE the
	// material-colour multiply. Because the floor is a max(), prelit
	// geometry and sun-lit faces (already >= floor) are bit-identical.
	// 0.0-1.0, default 0.15; 0 = off (exact legacy behaviour).
	float vehPrelightFallback;

	// ---- Modern/Env vehicle REFLECTION MODEL terms -------------------------
	// One knob per term, all consumed by VehiclePBR_Modern.hlsl main() and
	// uploaded once per Env-cb invocation (PS c20.y/z/w + c44.z/w — see the
	// "reflection register contract" comment at the upload sites). Each
	// restores a term Modern was missing relative to the other car pipes
	// (Mobile / PS2 / Specular / Neo-xbox); 0 = legacy Modern behaviour.

	// Env-source VALIDITY FALLBACK (default on). When reflectionTex comes back
	// empty (sphere render skipped/failed) the old code did
	// layer2 = lerp(body, envTerm≈0, kr) — i.e. it REPLACED up to kr of the
	// paint with black and darkened the car. Now: env -> ibl -> sky source
	// chain, and kr is forced to 0 when none of them carry content, so an
	// empty environment can never darken the body.
	RwBool vehEnvFallback;

	// Energy-consistent strength model (default on). vehEnvIntensity used to
	// scale the env CONTENT while kr still removed kr of the body, so lowering
	// the strength slider DARKENED the paint by kr instead of weakening the
	// reflection. Mode 1 puts the intensity on the Fresnel COVERAGE
	// (kr *= intensity, content full) — at intensity 1.0 it is bit-identical
	// to the legacy path, at low intensity the body stays intact.
	RwBool vehEnvStrengthMode;

	// Apply CarReflectionMask at the env UV (default on). The PS2/Specular
	// shaders and CarPipe::RenderEnvTex (NEO) all modulate the reflection by
	// this mask (RenderEnvTex multiplies it into reflectionTex with
	// SRCBLEND=ZERO/DESTBLEND=SRCCOLOR over a 0..1 screen quad); the
	// RenderSphereReflections path Modern/Mobile use does NOT bake it, and
	// Modern bound the texture on s2 without ever sampling it.
	RwBool vehEnvMask;

	// Wet-road reflection boost (default on). Ported from main_building's
	// wet block: WetRoads raises env coverage, raises glossiness and
	// darkens the base slightly. Folded into PS c20.z on the CPU (0 when
	// this toggle is off).
	RwBool vehWetEnv;

	// Standalone Mobile-style sun glint strength, 0.0-1.0, default 0 (off).
	// Mobile adds pow(dot(reflectV, sunDir), 10) * strength * 2 * sunColor on
	// top of its env lerp — texture-INDEPENDENT, so it survives with no env
	// map at all. Modern's envGlint is multiplied by the env source, so this
	// is the always-available version. Also gated by LF(2) (sun/spec layer).
	float vehEnvGlint;

	// PBR vehicle env-reflection strength multiplier (0=off, 1=default).
	// Scales the env reflection term in VehiclePBR_Modern.hlsl main().
	float vehEnvIntensity;

	// Optional chrome promotion by MatFX env-map strength. Stock SA assigns an
	// env map to ALL car paint, so name-only classification misses untextured
	// chrome trim; when > 0, body materials whose env-map shininess is >= this
	// value are promoted to SURFACE_CAR_CHROME (metal reflection path).
	// 0 = disabled (default), try 1.5-3.0. Compares the RAW env-map shininess
	// (captured BEFORE the ×8×mult shaping) — raw semantics, per this comment.
	float vehChromeEnvThreshold;
	// Auto-chrome by part/frame name (default 1): RpAtomic frame-name keyword
	// walk (chrome/bumper/trim/...) OR material specular float bit 3 marks the
	// atomic's materials SURFACE_CAR_CHROME. Toggle off = never frame-chrome
	// even if bits were pre-set.
	RwBool vehAutoChrome;
	// Chrome material breakdown (Part B) — defaults match the Car Chrome BRDF
	// row (brdfLibrary.h). Folded into c22/c3/chromeParams instead of hardcoded.
	float chromeF0;         // chrome specular/F0 (c22.y), default 0.56, [0..1]
	float chromeGloss;      // chrome glossiness (c22.x), default 0.90, [0..1]
	float chromeMetallic;   // chrome metallicness (c22.w), default 1.0, [0..1]
	float chromeEnvBoost;   // chrome env-reflection mult folded into c3.x, default 1.0, [0..4]
	float chromeClearcoat;  // chrome clearcoat strength (PS c44.x), default 0.6, [0..1]

	// Unified tonemap (CryEngine-style): timecyc supplies COLOUR, the rendered
	// frame supplies BRIGHTNESS via a GPU luminance measure + temporal eye
	// adaptation. 1 = frame-adaptive exposure on, 0 = timecyc-only exposure.
	int tonemapAutoExposure;
	// Eye-adaptation speed (0.01-1.0, default 0.12) — how fast exposure follows
	// frame luminance changes. Lower = slower/more cinematic.
	float tonemapAdaptSpeed;
	// Key strength (0-1, default 1.0) — blend between timecyc exposure and the
	// frame-derived auto exposure. 0 = timecyc only, 1 = full auto.
	float tonemapKeyStrength;
	// Auto-exposure clamp bounds (min [-0.5..0.5] default 0.5,
	// max [-0.5..1.0] default 1.0). Negative bounds are
	// allowed for deliberate darkening; Min <= Max is enforced by pinning
	// min = max in clampTonemapExposureRanges (load/reload/save/menu).
	float tonemapMinExposure;
	float tonemapMaxExposure;
	// User pivot curve applied at the OUTPUT of TonemapPass (identity —
	// bit-exact passthrough — when both intensities are 0.0, defaults):
	// region below mid driven by lows, region above mid by highs, midpoint
	// anchors at gain 1.0 for continuity. Negative lows darkens shadows /
	// pulls highlights down, positive lifts them (per-channel gain ramp).
	float tonemapCurveLows;		// [-1..1], default 0.0
	float tonemapCurveHighs;	// [-1..1], default 0.0
	float tonemapCurveMid;		// pivot [0..1], default 0.5

	// Universal dynamic-sky hemisphere ambient weight (0=off, 0.5 default, 1=full).
	// Samples the per-frame DynamicSky capture by surface normal and adds the
	// ZERO-CENTERED deviation from the flat timecycle ambient (already baked into
	// vertex color) so buildings/vehicles share one ambient PBR timeline with no
	// double-ambient or global brightening. Set 0 to reproduce the previous look.
	float pbrIblAmbientWeight;
	// New global behaviour gates (legacy/vanilla INI parity)
	int ambientNightClamp;	// 1 = clamp night ambient to sky luminance, 0 = legacy
	int legacyCompat;		// 1 = loaded legacy/vanilla SkyGFX INI (legacy defaults + relaxed clamps)

	// ============================================================
	// BACKPORTED CONFIG SURFACE (debug-menu port from the sibling
	// skygfx_plus_expIV checkout). APPEND-ONLY: every field is added at
	// the end of the struct, so all pre-existing offsets are unchanged.
	// Types/comments/defaults mirror the sibling src/skygfx.h. Only the
	// debug menu consumes these in this tree unless a renderer lane
	// exists here (grep the field name).
	// ============================================================

	// DEPRECATED / no consumer. Former exp-19 alt-timecyc test toggle
	// (weathers2.dat set-2 overwrite of m_CurrentColours) - the entire code
	// path was removed (docs/reports/atmosphere-unification.md). Kept only
	// until the deferred main_config.cpp read/save + menu row patches land;
	// always 0.
	int altTimecycEnable;

	// Absolute ambient floor (ClampAmbientToSky tail) - INI: ambientFloor,
	// read default 0.10, clamped [0..0.2]; 0 disables.
	float ambientFloor;
	// Ambient clamp toggle (night ceiling): default 0 = disabled, 1 = enable.
	int ambientClampEnable;

	// Global ambient multiplier at upload (1.0 = vanilla-equivalent).
	// 0.0-2.0, default 1.0.
	float ambientMult;

	// Tiled-texture noise-detail jitter (former "stochastic texturing" lane).
	// Canonical INI key: noiseDetail. Read-only legacy fallbacks (in order):
	// stochasticTexturing, stochastic.
	RwBool noiseDetail;

	// Ped / effects lane levers.
	int transparencyEnable;
	int pedOpaqueContract;	// 1 = force the ped opaque state contract
	int pedCullMode;		// -1 = keep game cull, 1 = CULLNONE, 2 = CULLBACK, 3 = CULLFRONT
	int pedAlphaTestEnable;	// 1 = canonical alpha test, 0 = force test off
	int pedTexResync;		// 1 = ped stage-0 texture-raster resync
	int moonMaskAlpha;		// 1 = moon-mask bracket forces SEPARATEALPHA / ALPHAFUNC
	int skidmarkAlphaFix;	// 1 = CSkidmarks::Render alpha-test force

	// Debug / diagnostics.
	int diagLevel;			// 0=full diagnostics (default), 1=throttle x5, 2=receipts silenced

	// State-integrity lane toggles (all default 1 = previous always-on).
	int texAlphaClassify;
	int stateBaselineEnable;
	int defaultCbShaderHygiene;
	int spriteStateShield;
	int coronaBlendShield;
	int spriteFlushShield;
	int effectsAlphaBlock;
	int camRasterRepair;
	int shadowContractEnable;	// 1 = three-layer shadow render-state contract (default 0)

	// (cloudNoiseFix/cloudFilterFix/cloudAlphaFix/cloudFogFix/cloudStage0Fix/cloudZFix
	// removed 2026-12-31, cloud-system.md §9: fix-nodes baked in, no consumers.)

	// Cloud system master + style (2026-12-31 unification, cloud-system.md).
	// cloudsEnable = the ONLY on/off for the whole SkyGFX cloud system
	// (hygiene block + CloudsPS noise field); all former fix nodes are the
	// unconditional code path. cloudStyle selects how the vanilla cloud
	// sprite batch is drawn: 0=vanilla (no CloudsPS), 1=skygfx (full noise
	// drive, default = shipped look), 2=blend (drive scaled by cloudBlend).
	int cloudsEnable;	// default 1
	int cloudStyle;	// 0=vanilla, 1=skygfx, 2=blend (INI also accepts the names)
	float cloudBlend;	// 0..1, default 0.5; only used when cloudStyle==2

	// Building PBR wet/procedural GGX + material/FX table (default 1).
	RwBool buildingPBRWetGGX;

	// 4-pipe chain reflection pre-pass.
	int pipeChainReflEnable;

	// Env-map reflection supersampling: 0=off, 2/4/8 = scale. Snapped at parse.
	int reflectionMsaaLevel;
	// CMirrors composite distortion fix (default 0 = game's fixed-UV blit).
	RwBool mirrorDistortionFix;

	// Fork/expIV ABI filler: kept so the sibling menu's field list resolves.
	// No consumer in this tree.
	int rwFixesEnable;
	RwBool gpuParticlesEnable;

	// Grass instancing master switch (W8-3, default 0).
	RwBool grassInstancing;

	// Water rewrite toggles.
	float waterReflectionMix;	// reflection/colour mix (0 = colour only, 1 = full mirror)
	RwBool waterShoreFoam;		// W7-A smooth shorelines / foam gate (default 1)
	RwBool waterBodyClassify;	// W7-B body classification gate (default 1)
	RwBool waterRefractionValid;	// M4 depth-validated wave refraction (default 1)
	RwBool waterCaustics;		// M5 caustics upgrade (default 1)
	RwBool waterSss;			// M7 SSS + sun-pierce crest polish (default 1)
	RwBool waterVolume;			// M8 water-volume vs surface split (default 1)

	// W8-2 tree lane.
	RwBool treeWind;		// 1 = install wind port; 0 = stock routine
	int    treeFx;			// 0=Off 1=PC 2=PC+ 3=Console (TreeAlpha_SetProfile)
	int    treeAlphaMipBoost;	// Q28: 1=default mip-level cutout ref compensation
					// for TAC_FADED PBR foliage (TreeAlpha.hlsl c1.w);
					// 0=off (restores pre-Q28). legacyFaithful forces 0
	int    bldSplatTerrainOnly;	// Q24: 0=off (default, today) 1=terrain-class
					// surfaceType required for the PBR terrain splat PS
					// (bld_variants.cpp; legacyFaithful forces 0)
	int    bldTacOpaqueAlphaGuard;	// Q30: 1=guard TAC_OPAQUE ALWAYS bypass on
					// alpha-carrying texture formats (default 1 = proven
					// F2 gate), 0=off (bypass unchanged)
					// (consumer in buildingPipe.cpp; legacyFaithful forces 0)
	int    ededWindEnable;		// Q43: 0=off (default, today) 1=enable EDED
					// WIND vs branch (consumer in main_hooks.cpp;
					// legacyFaithful forces 0)

	// Forward+ debug overlay: 0=off 1=tile overlay 2=tiles+legend.
	RwBool forwardPlusDebug;

	// Profiler (pass/frame). Defaults: enable 1, gpu timers 0.
	int profilerEnable;
	int profilerGpuTimers;

	// New post-effects (Fx* passes).
	int   dofEnable;		// 0=off (default), 1=on
	float dofFocusDistance;	// metres to focal plane (default 20.0, >= 0)
	float dofFocusRange;	// depth window kept sharp (default 15.0, >= 0)
	float dofBokehRadius;	// bokeh disc scale (default 4.0, >= 0)
	float dofMaxBlur;		// max blur/CoC mix 0..1 (default 0.5)
	int   tonemapOperator;	// 0=filmic (default), 1=ACES1.3, 2=ACES2.0, 3=AgX, 4=Frostbite, 5=GT7, 6=ACEScc (loader clamp 0..6, main_config.cpp:2752)
	int   bloomEnable;		// 0=off (default), 1=on
	int   bloomQuality;		// 0-3 = 2..6 mips (default 2)
	float bloomThreshold;	// bright-pass threshold (default 1.0, >= 0)
	float bloomIntensity;	// additive strength (default 0.8, >= 0)
	int   sunShaftsEnable;	// 0=off (default), 1=on
	float sunShaftsDensity;	// ray density 0..1 (default 0.84)
	float sunShaftsDecay;	// per-sample falloff 0..1 (default 1.0)
	int   fxaaEnable;		// 0=off (default), 1=on
	float grainIntensity;	// film grain strength 0..1 (default 0)
	float caIntensity;		// chromatic aberration strength 0..1 (default 0)

	// GTA V dedicated pipeline mode (RAGE-9 lane). 0 = off, 1 = on; INI key
	// `gta5Mode`. Set when PIPELINE_GTA5 is selected (readIniFile / menu) and
	// queried through GTA5_IsActive() (gta5_mode.cpp). APPENDED at the end of
	// the struct so every pre-existing offset is unchanged.
	int gta5Mode;

	// PC quality-of-life fix toggles (PARITY-5 audit). 0 = vanilla PC
	// behaviour, 1 = the fix. APPENDED after gta5Mode so every pre-existing
	// offset is unchanged.
	RwBool pointLightSpriteFix;	// 0x700B6B CSprite wrapper (point-light fog/colour)
	RwBool interiorAmbientFix;	// pipelinecommon.cpp AmbientIsInterior() exemption
	RwBool cutsceneGlareFix;	// doglare() skips the glare inside cutscenes

	// [Effects] stack config surface (M1). INERT: nothing consumes these yet
	// - no render path reads them, and every default is off, so an old INI
	// renders identically. APPENDED after the PARITY-5 block so every
	// pre-existing offset is unchanged.
	RwBool effectsEnable;	// master gate for the whole [Effects] stack
	RwBool fireFxEnable;	// fire family gate
	RwBool smokeFxEnable;	// smoke family gate
	RwBool emberFxEnable;	// ember family gate
	int    fireFxTier;		// 0 off, 1 billboard, 2 flipbook, 3 raymarch (clamp 0..3)
	int    fireFxMaxPuffs;	// puff budget (clamp 16..1024, default 96)
	RwBool fireFxHalfRes;	// half-resolution accumulation (default on)

	// ============================================================
	// [Shadows] settings surface (SD-F2). APPEND-ONLY: added at the end
	// of the struct so every pre-existing offset is unchanged.
	// INERT BY DESIGN: no render path consumes these fields in this
	// tree yet - they are parsed, clamped and round-tripped (INI + Save
	// INI) so the settings surface can land before the render lane.
	// Every default reproduces today's behaviour, so an old INI renders
	// identically.
	// ============================================================
	int shadowMode;			// 0=Off, 1=Legacy (today's default), 2=Contract, 3=Map
	int shadowFilterQuality;	// 0..2 (0 = today's raw/no PCF)
	int shadowDarkness;		// 0..100 (50 = today's decal alpha as-is)
	int shadowBlendMode;		// 0=auto, 1=force multiply, 2=force source-alpha
	RwBool shadowStencilVolumes;	// 1 = today (stencil shadow volumes)
	RwBool shadowDecalPass;		// 1 = today (decal shadow pass)
	RwBool shadowPed;		// -1 = follow pedShadows, 0/1 = force
	RwBool shadowVehicle;		// -1 = follow stencilShadows, 0/1 = force
	RwBool shadowStatic;		// -1 = follow game, 0/1 = force

	// Live copy of the [SkyGfx] qualityPreset value readIniFile consumes (the
	// Forward+ tier gate in SkygfxQualityTier reads it instead of re-reading
	// the INI). APPENDED at the end of the struct so every pre-existing
	// offset is unchanged.
	int qualityPresetLive;

	// ---- [GTAIV] legacy override keys (load-time aliases / dead storage) ----
	// ivBuilding / ivVehicle / ivColorFilter / ivTone are legacy [GTAIV] keys
	// migrated at INI load onto the pipe/filter/grade fields, then normalised
	// to -1 in memory (consumed, never deleted from the user's INI).
	// ivWater / ivShadows / ivPeds / ivWeather are dead storage: stored,
	// saved and logged as [IVDeadKey] at parse, no render consumer.
	// APPENDED at the end of the struct so every pre-existing offset is
	// unchanged; all -1 = unset (no override).
	int ivBuilding;
	int ivVehicle;
	int ivColorFilter;
	int ivWater;
	int ivTone;
	int ivShadows;
	int ivPeds;
	int ivWeather;
	// IV grade stage bitmask (postfx.cpp DrawIVGrade): bit0 exposure,
	// bit1 desaturation, bit2 gamma, bit3 vignette (intensity+radius+
	// contrast), bit4 bloom; bits 5-6 reserved (ivSaturation/ivCurves have
	// no shader consumer). The resolved mask is `raw & IVG_ALL`
	// (postfx_ivgrade_draw.cpp ResolveIvGradeMask) and every nonzero bit is
	// tested individually; 0x7F = all stages on (today's look), 0 = no IV
	// grade at all (the pass bails out before any device work).
	// APPENDED at the end of the struct so every pre-existing offset is
	// unchanged.
	int ivGradeMask;

	// Rounded hard-edge normals for the PBR building PS (main_building).
	// edgeSmoothEnable gates the effect; edgeSmoothStrength (0..4) is the
	// face-normal blend weight (0 = exact identity). Uploaded as PS c112.x.
	// APPENDED at the end of the struct so every pre-existing offset is
	// unchanged.
	int edgeSmoothEnable;
	float edgeSmoothStrength;

	// Sun shadow map M1 (sunShadow.cpp/.h): 0=off (default, no device work),
	// 1=caster pass in the PBR building callback + 4-tap PCF composite before
	// the colour filter/tonemap. INI key `sunShadowEnable`. APPENDED at the
	// end of the struct so every pre-existing offset is unchanged.
	int sunShadowEnable;

	// Master parity switch (docs/reports/legacy-faithful-plan.md): 1 = the
	// single gate `legacy_faithful()` is true and the vanilla SA path runs;
	// 0 (default) = today's behaviour. INI key `legacyFaithful`. APPENDED at
	// the end of the struct so every pre-existing offset is unchanged.
	int legacyFaithful;

	// Runtime shadow bias model (docs/reports/shadow-bias-model.md §3).
	// shadowBiasModel: 0 (default) = today's exact legacy bias path, no new
	// device state writes; 1 = elevation/precision-scaled model. shadowBiasLift
	// scales the decal vertex lift (clamp 0.5..2.0, default 1.0); shadowBiasSlope
	// scales the hardware slope bias (clamp 0..4, default 1.0). APPENDED at the
	// end of the struct so every pre-existing offset is unchanged.
	int   shadowBiasModel;
	float shadowBiasLift;
	float shadowBiasSlope;

	// UI skin/layer switch (IV-layer baseline / menu_native.cpp): customSkinning
	// gates visibility of the UI look/skin option (0=off default, 1=on). uiPreset
	// names the selected look preset: "SA" (San Andreas, default/today) or "V"
	// (GTA V look). INI keys: customSkinning, ui_preset (quoted or bare).
	// APPENDED at the end of the struct so every pre-existing offset is unchanged.
	int  customSkinning;
	char uiPreset[16];

	// ---- [Race] / [World] (MCLA-SA definitive edition, R03 config) ----
	// Race side-story keys (12). Appended at end; every pre-existing offset
	// unchanged. Defaults match plan §8.2/§5.4/§6: all off/safe until the
	// feature lanes land. legacyFaithful forces the enable gates to 0.
	int   raceEnable;             // 0=off (default), 1=on
	int   raceUnlockMode;         // 0=story gate (default), 1=always unlocked, 2=never
	int   raceHudEnable;          // 0/1, default 1
	int   raceRouteLineEnable;    // 0/1, default 1
	int   raceUnits;              // 0=km/h (default, plan §5.4), 1=mph
	int   raceDifficulty;         // 0=easy, 1=normal (default), 2=hard
	int   raceOpponentsEnable;    // 0/1, default 1
	int   raceRubberbandEnable;   // 0/1, default 1
	float raceRubberbandStrength; // 0..1, default 1.0 (full configured strength)
	char  raceDataDir[64];        // bounded, default "race" (sanitised, no .. / abs / ':')
	int   raceProgress;           // progress/version int, default 0
	int   raceGateDebug;          // 0/1, default 0
	// World / asset-pack keys (4).
	int   worldAssetPackEnable;   // 0=off (default), 1=on
	int   worldZoneEnable;        // 0=off (default), 1=on
	int   betaRestoreEnable;      // 0=off (default), 1=on
	char  worldDataDir[64];       // bounded, default "asset_packs" (sanitised)

	// ---- UI radar/map accommodations (P3 / V HUD) ----
	// -1 = auto (derive from ui_preset / square state), 0 = off, 1 = on.
	// uiRadarSquare: auto -> square when ui_preset=="V" && !legacyFaithful.
	// uiRadarOverlay: oval/ring + plane ring overlay; auto -> off when square, on when vanilla.
	// uiRadarCompass: N compass sprite; auto -> follow overlay.
	// Appended at end so every pre-existing offset is unchanged.
	int uiRadarSquare;
	int uiRadarOverlay;
	int uiRadarCompass;

	// ---- Texture pattern breakup / de-tiling (tileable-repeat fade) ----
	// Appended at END of Config: every pre-existing offset is unchanged
	// (the three pinned offsets below stay valid). Not preset-owned: the
	// live INI value must be able to toggle it on any pipeline/preset.
	int textureDetile;			// 0 = off, 1 = on (default 1)
	float textureDetileStrength;	// 0..1, default 0.65

	// ---- Detail-map intensity multiplier (detail blend gain) ----
	// Appended at END of Config: every pre-existing offset is unchanged.
	// Multiplies the detail-map modulation strength on every detail path
	// (main_terrainSplat detailGain base 0.45, simpleDetail* base 0.55).
	// 1.0 = pre-multiplier baseline; default 1.15 ("just a lil bit" stronger).
	// Not preset-owned: a live INI value applies on any pipeline/preset.
	float detailMapIntensity;	// 0..3, default 1.15

	// ---- Anisotropic filtering (AF) level ----
	// Appended at END of Config: every pre-existing offset is unchanged.
	// Consumed by SkyAnisoLevel() below and enforced device-wide by the
	// SetSamplerState rewrite in pipeline_state.cpp (AnisoFilter block):
	// every D3DTEXF_LINEAR min/mag/mip filter write becomes
	// D3DTEXF_ANISOTROPIC with D3DSAMP_MAXANISOTROPY=level; deliberate
	// POINT/NONE stages (depth prepass, shadow, postfx point passes) are
	// never touched. 0 = off (RW trilinear/bilinear), 1..16, default 16.
	// Not preset-owned; legacyFaithful forces 0. INI key `anisoLevel`.
	int anisoLevel;

	// ---- SSAO lighting-aware integration (separate SSAO menu, 2026-12-31) ----
	// Appended at END of Config: every pre-existing offset is unchanged.
	// Consumed by DrawSSAO_Overhaul (postfx_ssao_overhaul.cpp c5/c6) and
	// SSAO_Temporal.hlsl (SSAO_ApplyLightGate). AO only darkens areas NOT
	// directly lit by the game's directional light (N.L against pDirect).
	float ssaoIntensity;	// 0..1 overall AO strength (0 = off, 1 = full); default 0.60
	float ssaoBias;		// 0..0.5 view-Z occluder bias in metres; default 0.03
	float ssaoLightGate;	// 0..1 direct-sun AO suppression (0 = legacy always-on); default 0.85
	float ssaoFadeStart;	// view-Z metres: AO full below this; default 50.0
	float ssaoFadeEnd;	// view-Z metres: AO faded to none at/after this; default 85.0
	int   ssaoDebugView;	// 0 = apply to scene, 1 = AO(+gate) buffer only, 2 = bypass; default 0

	// ---- UNIFIED VEHICLE SYSTEM (docs/reports/vehicle-unification.md) ----
	// Appended at END of Config: every pre-existing offset is unchanged.
	// ONE resolver (src/render/vehicle_system.h: Veh_ResolveParams) turns the
	// style preset + these sliders into the per-draw VehParams that the
	// Env/Modern vehicle callback consumes. Config is zero-initialised and
	// main_config.cpp does not parse these keys yet (deferred patch in the
	// report §"Deferred"), so 0 on a slider means "inherit the style preset
	// default" and an INI without these keys resolves to the `modern`
	// identity row == today's shipped vehicle look (bit-identical).
	// vehicleStyle: 0=auto (follow vehiclePipe: PS2->ps2, PC/SPEC/ENV->
	// sa_classic, XBOX/MOBILE->xbox, VCS->vc, GTAIV/NEO/MODERN->modern),
	// 1=ps2, 2=xbox, 3=vc, 4=sa_classic, 5=modern. INI key `vehicleStyle`.
	int   vehicleStyle;
	// Glass opacity multiplier on Glass_Vehicle c22.w (0 = preset default;
	// modern 1.0 = material alpha/255, ps2 0.80, vc 0.90).
	float vehGlassOpacity;
	// Glass reflection strength multiplier on Glass_Vehicle c23.z (0 = preset
	// default; modern 1.0, ps2 0.30, xbox 0.60, vc 0.85, sa_classic 0.45).
	float vehGlassFresnel;
	// Cabin tint-lift threshold: a cabin material colour whose max channel is
	// below this is lifted to neutral white so the cabin texture owns the
	// colour (0 = preset default 0.05). Range 0.01..0.25.
	float vehCabinLight;
	// Unpainted-trim demotion colour floor 0..255 (0 = preset default 224):
	// a SURFACE_CAR_BODY material with no carcols paint marker whose min
	// colour channel is >= this is texture-coloured trim, not painted body.
	float vehMatteThreshold;
	// Wheel alpha-clip reference 0..1 (0 = preset default 0.376 = 96 = 0x60):
	// the D3D9 ALPHAREF the rubber/wheel cutout draw uses (and the PS wheel
	// clip constant, c46/paintNoise path stays the 96.5 literal).
	float vehWheelClipAlpha;
	// Rim highlight gain (0 = preset default 1.0; 0.0 = off via layers bit3):
	// PS c43.z, multiplies the sun Fresnel rim term.
	float vehRimLight;
	// Paint/clearcoat lobe gain (0 = preset default 1.0): PS c44.x multiplier.
	float vehPaintClearcoat;
	// Chrome texture detail 0..1: the diffuse texel drives the metal hue and
	// reflection coverage (0 = preset default for modern = 1.0). NEGATIVE
	// forces 0 = legacy flat-mirror chrome; 0 = inherit the preset.
	float vehChromeTexDetail;
	// Chrome roughness multiplier (0 = preset default 1.0): scales the chrome
	// BRDF roughness (1 - chromeGloss) before the texel detail modulation.
	float vehChromeRoughness;

	// ---- SHADOW SYSTEM STYLE / PRESET (docs/reports/shadow-system-mcla-rage.md) ----
	// FEATURE keys (never fix-flags; the INI-slimming lane purges FIX/DEAD keys).
	// Appended at END of Config: every pre-existing offset is unchanged.
	// Consumed ONLY by the shadow resolver (src/render/shadow_system.cpp),
	// applied inside Shadows_ConfigureFromIni (shadows.cpp). The main_config.cpp
	// read/save hunks are DEFERRED (report section "Deferred"), so until they
	// land these read 0 = auto/off and an INI without them behaves exactly as
	// today (zero behavior change by default).
	// shadowStyle: 0=auto (report-only: mirror the existing levers shadowMode/
	// sunShadowEnable/shadowContractEnable exactly as today), 1=legacy
	// (byte-identical legacy floor; legacyFaithful also forces this floor),
	// 2=modern (best-of stack: contract + single-cascade sun map + runtime bias
	// model + V-model decal fade), 3=mcla, 4=gtaiv, 5=gtav (past-title variants
	// of the modern stack — preset table in the report section 3). An explicit
	// style >= 2 is an umbrella ABOVE shadowMode: it resolves Map (contract +
	// sun-map scaffold) and turns the new levers on. INI key `shadowStyle`.
	int   shadowStyle;
	// Cluster/forward-plus per-light shadow tier (report section 4):
	// 0=off (shipped default), 1=projected/stencil per cluster spot,
	// 2=per-light small maps (documented stub under SM3.0 — cost). Forwarded to
	// ForwardPlus_SetShadowTier(); tier>=1 has no consumer until the stencil
	// drive lands. INI key `clusterShadowTier`.
	int   clusterShadowTier;

	// ---- CHROMA / CONTRAST (docs/reports/saturation-parity.md §6) ----
	// Appended at END of Config. 1.0 = neutral/no-op.
	float chromaSaturation = 1.0f;
	float chromaContrast   = 1.0f;
};
static_assert(offsetof(Config, version) == 0, "pinned: asm reads in main.cpp");
static_assert(offsetof(Config, fixGrassPlacement) == 8, "pinned: fixSeed asm in main.cpp");
static_assert(offsetof(Config, doglare) == 12, "pinned: doglare asm in main.cpp");

// Single truth for the texture pattern-breakup strength, shared by the CPU
// and shader wiring lanes (and by any receipt): 0 when the config is NULL,
// the gate is off, or legacyFaithful is on (byte-identical legacy path);
// otherwise the strength clamped to 0..1. NaN reads as 0 (off).
inline float
SkyDetileStrength(const Config *c)
{
	if(!c || !c->textureDetile || c->legacyFaithful)
		return 0.0f;
	float s = c->textureDetileStrength;
	if(!(s == s))		// NaN -> off
		return 0.0f;
	if(s < 0.0f)
		return 0.0f;
	if(s > 1.0f)
		return 1.0f;
	return s;
}

// Single truth for the detail-map intensity multiplier, shared by the CPU
// upload sites and receipts: NULL config, NaN, or legacyFaithful reads as the
// neutral 1.0 baseline (byte-identical legacy constants); otherwise the
// multiplier clamped to 0..3.
inline float
SkyDetailMapIntensity(const Config *c)
{
	if(!c || c->legacyFaithful)
		return 1.0f;
	float s = c->detailMapIntensity;
	if(!(s == s))		// NaN -> neutral baseline
		return 1.0f;
	if(s < 0.0f)
		return 0.0f;
	if(s > 3.0f)
		return 3.0f;
	return s;
}

// Single truth for the anisotropic-filtering level, shared by the device
// sampler rewrite (pipeline_state.cpp), the menu slider and receipts:
// NULL config or legacyFaithful (byte-identical legacy sampling) reads as 0
// (off); otherwise the level clamped to 0..16. The device hook additionally
// clamps to D3DCAPS9::MaxAnisotropy at arm time.
inline int
SkyAnisoLevel(const Config *c)
{
	if(!c || c->legacyFaithful)
		return 0;
	int lvl = c->anisoLevel;
	if(lvl < 0)
		return 0;
	if(lvl > 16)
		return 16;
	return lvl;
}
extern int numConfigs;
extern int currentConfig;
extern Config *config, configs[10];
void readIni(int n);
void findInis(void);
void readInis(void);
void resetValues(void);
void refreshIni(void);
void refreshMenu(void);
void reloadAllInis(void);
void saveConfig(void);
bool saveConfigTo(const char *path);	// Save as New Config: writes live config to an explicit path
bool loadConfigFile(const char *path);	// Config selector: reads a config file into the live config (false = file missing/unreadable)
void installMenu(void);
void setConfig(void);
void ApplyPreset(Config *c, int preset);

struct Hooks
{
};

extern bool iCanHasbuildingPipe;
extern bool iCanHasvehiclePipe;
extern bool iCanHasSunGlare;
extern bool iCanHasNeoDrops;
extern int explicitBuildingPipe;
extern bool gHasExternalNormalMapPlugin;

/* Normal map */
struct RxPipeline;
extern RxPipeline *gNormalMapAtomicPipelines[2];
void normalmap_init(void);
void normalmap_tryAttach(void);
void normalmap_shutdown(void);

/* Env map */
extern RwCamera *reflectionCam;
extern RwRaster *envFB, *envZB;
extern RwTexture *reflectionTex;
void MakeEnvmapRasters(void);
void MakeEnvmapCam(void);
void ShutdownEnvMap(void);

/* Utility Noise Texture (docs/plans/effects-menu-overhaul.md §2)
 * One runtime-generated RGBA noise tile, channel-packed per pixel as
 * (a<<24)|(r<<16)|(g<<8)|b (D3DFMT_A8R8G8B8): R = tileable Perlin fBm,
 * G = tileable Worley F1, B = white noise, A = Bayer 8x8 dither. */
extern RwTexture *g_pUtilityNoise;	// the noise tile (NULL until generated)
extern int g_CurrentNoiseSize;		// its resolution in px (0 = not generated)
void GenerateUtilityTexture(int res);	// res clamped 32..1024; destroys+frees old texture

extern struct IDirect3DTexture9 *g_normalBufferTex;

enum {
	COLORFILTER_NONE   = 0,
	COLORFILTER_PS2    = 1,
	COLORFILTER_PC     = 2,
	COLORFILTER_MOBILE = 3,
	COLORFILTER_III    = 4,
	COLORFILTER_VC     = 5,
	COLORFILTER_VCS    = 6,
	COLORFILTER_GTAIV  = 7,
	COLORFILTER_MODERN = 8,
};

struct CPostEffects
{
	// effects:
	//          III ColourFilter/Blur
	//          VC  ColourFilter/Blur
	//          SA  ColourFilter/Blur
	//          SA  Radiosity
	//          VCS Radiosity
	//          VCS Blur
	static void Radiosity_VCS_init(void);
	static void Radiosity_VCS(int limit, int intensity);
	static void Blur_VCS(void);

	static void Radiosity(int intensityLimit, int filterPasses, int renderPasses, int intensity);
	static void Radiosity_shader(int intensityLimit, int filterPasses, int renderPasses, int intensity);
	static void DarknessFilter(uint8 alpha);
	static void DarknessFilter_fix(uint8 alpha);
	static void InfraredVision(RwRGBA c1, RwRGBA c2);
	static void InfraredVision_PS2(RwRGBA c1, RwRGBA c2);
	static void NightVision(RwRGBA color);
	static void NightVision_PS2(RwRGBA color);
	static void Grain(int strength, bool generate);
	static void Grain_PS2(int strength, bool generate);
	static void ColourFilter(RwRGBA rgb1, RwRGBA rgb2);
	static void ColourFilter_Mobile(RwRGBA rgb1, RwRGBA rgb2);
	static void ColourFilter_Modern(RwRGBA rgb1, RwRGBA rgb2);
	static void ColourFilter_PS2(RwRGBA rgb1, RwRGBA rgb2);
	static void ColourFilter_Generic(RwRGBA rgb1, RwRGBA rgb2, void *ps);
	static void ColourFilter_switch(RwRGBA rgb1, RwRGBA rgb2);
	static void SetFilterMainColour_PS2(RwRaster *raster, RwRGBA color);
	static void (*Initialise_orig)(void);
	static void Initialise(void);
	static bool Initialise_skygfx(void*);
	static void ImmediateModeRenderStatesStore(void);
	static void ImmediateModeRenderStatesSet(void);
	static void ImmediateModeRenderStatesReStore(void);
	static void SetFilterMainColour(RwRaster *raster, RwRGBA color);
	static void DrawQuad(float x1, float y1, float x2, float y2, uchar r, uchar g, uchar b, uchar alpha, RwRaster *ras);
	static void DrawQuadSetUVs(float utl, float vtl, float utr, float vtr, float ubr, float vbr, float ubl, float vbl);
	static void DrawQuadSetDefaultUVs(void);
	static void SpeedFX(float);
	static void DrawFinalEffects(void);
	static void DrawSSAO(void);
	static void DrawSMAA(void);
	static void DrawMotionBlur(void);

	static Imf &ms_imf;

	static RwRaster *&pRasterFrontBuffer;
	static float &m_fInfraredVisionFilterRadius;;
	static RwRaster *&m_pGrainRaster;
	static int &m_InfraredVisionGrainStrength;
	static int &m_NightVisionGrainStrength;
	static float &m_fNightVisionSwitchOnFXCount;
	static bool &m_bInfraredVision;

	static bool &m_bDisableAllPostEffect;

	static bool &m_bColorEnable;
	static int &m_colourLeftUOffset;
	static int &m_colourRightUOffset;
	static int &m_colourTopVOffset;
	static int &m_colourBottomVOffset;
	static float &m_colour1Multiplier;
	static float &m_colour2Multiplier;
	static float &SCREEN_EXTRA_MULT_CHANGE_RATE;
	static float &SCREEN_EXTRA_MULT_BASE_CAP;
	static float &SCREEN_EXTRA_MULT_BASE_MULT;

	static bool &m_bRadiosity;
	static bool &m_bRadiosityDebug;
	static int &m_RadiosityFilterPasses;
	static int &m_RadiosityRenderPasses;
	static int &m_RadiosityIntensityLimit;
	static int &m_RadiosityIntensity;
	static bool &m_bRadiosityBypassTimeCycleIntensityLimit;
	static int &m_RadiosityFilterUCorrection;
	static int &m_RadiosityFilterVCorrection;

	static bool &m_bDarknessFilter;
	static int &m_DarknessFilterAlpha;
	static int &m_DarknessFilterAlphaDefault;
	static int &m_DarknessFilterRadiosityIntensityLimit;

	static bool &m_bCCTV;
	static bool &m_bFog;
	static bool &m_bNightVision;
	static bool &m_bHeatHazeFX;
	static bool &m_bHeatHazeMaskModeTest;
	static bool &m_bGrainEnable;
	static bool &m_waterEnable;

	static bool &m_bSpeedFX;
	static bool &m_bSpeedFXTestMode;
	static uint8 &m_SpeedFXAlpha;

	/* My own */
	static bool m_bBlurColourFilter;
	// YCbCr color filter
	static bool m_bYCbCrFilter;
	static float m_lumaScale, m_lumaOffset;
	static float m_cbScale, m_cbOffset;
	static float m_crScale, m_crOffset;

	static void UpdateFrontBuffer(void);
};

// D3DPOOL_DEFAULT resource cleanup (call on DLL_PROCESS_DETACH and device lost)
void ReleaseDefaultPoolResources(void);
void ReleaseSSAOOverhaulResources(void);
// SMAA resource cleanup (called internally by ReleaseDefaultPoolResources)
void ReleaseSMAAStaticResources(void);

// Forward+ tiled lighting (O3DE Atom-inspired)
void ForwardPlus_CullAndUpload(void);
void ForwardPlus_ReleaseResources(void);
void ForwardPlus_SetConstants(void);
// vehicle-lamp-lighting (docs/reports/vehicle-lamp-lighting.md):
//   - SetConstantsGain(gain): vehicle paths publish the cluster light block in
//     the vehicle encoding (col = rgb*gain), building/road keeps gain 1
//     (legacy rgb*(r+g+b)) -> buildings bit-identical.
//   - SubmitVehicleLight: vehicle headlight emitter, appended to the cluster
//     list next frame (vehicle-domain only: intensity 0 -> building drops it).
#define VEH_CLUSTER_LAMP_GAIN 8.0f
void ForwardPlus_SetConstantsGain(float gain);
void ForwardPlus_SubmitVehicleLight(const void *key, float x, float y, float z,
                                    float dx, float dy, float dz,
                                    float radius, float r, float g, float b);

char *getpath(char *path);


// Material type IDs for SSS (matches SubsurfaceScattering.hlsl defines)
enum MaterialType
{
	MATTYPE_NONE = 0,
	MATTYPE_SKIN = 1,
	MATTYPE_CLOTH = 2,
	MATTYPE_VEGETATION = 3,
};

// ============================================================
// Unified material record (UN4 migration step 0)
// ------------------------------------------------------------
// One fixed-size POD record per texture, appended to TexInfo (see the
// member below). The vocabularies are the existing enums:
//   materialClass : SurfaceType (visual/BRDF class, indexes g_brdfTable)
//   surfaceType   : SurfaceType (SA gameplay class: the projection of
//                   materialClass or an explicit override)
//   alphaClass    : TAC_* (measured top-mip alpha; 0 = unknown)
//   partClass     : MaterialType (none/skin/cloth/vegetation)
// Everything is a fixed-width integer so TexInfo keeps its memset/copy
// semantics (including the stochastic view copy in texdb.cpp), and the
// record is APPENDED to TexInfo so every existing field offset is
// unchanged. Design: docs/reports/material-classification-unified.md §3.1.
// ============================================================
enum RecordSource {			// MaterialRecord::source bits
	RS_NAME_BRDF    = 1 << 0,	// shared ordered name table
	RS_NAME_CONTEXT = 1 << 1,	// vehicle/building context rule
	RS_TEXDB_TXT    = 1 << 2,	// texdb.txt metadata (alphamode=, materialType=, affiliate=)
	RS_ALPHA_SAMPLE = 1 << 3,	// TAC pixel sampling
	RS_INI_OVERRIDE = 1 << 4,	// skygfx.ini / skygfx_materials.ini override
	RS_AFFILIATE    = 1 << 5,	// inherited through affiliate/sibling resolution
	RS_PED_TXD      = 1 << 6,	// ped/player TXD dictionary
	RS_FRAME_NAME   = 1 << 7,	// frame-node name (vehAutoChrome)
};

// 2 bits per record field, packed as class | surface<<2 | alpha<<4 | part<<6.
// M prefix: windows.h (wingdi.h) already defines the RC_* resource flags.
enum RecordConfidence {
	MCONF_NONE = 0, MCONF_GUESS = 1, MCONF_STRONG = 2, MCONF_EXACT = 3
};

// Packed confidence for the load-time, name-derived fields: materialClass
// and surfaceType are STRONG (shared name table, no context rule), alphaClass
// and partClass are NONE (not measured at load / no producer data).
enum { MATREC_CONF_NAME_STRONG = MCONF_STRONG | (MCONF_STRONG << 2) };

enum RecordFlags {			// MaterialRecord::flags bits
	RF_NAME_VALID       = 1 << 0,	// class fields computed from nameHash
	RF_ALPHA_VALID      = 1 << 1,	// alphaClass measured on alphaStamp identity
	RF_EXPLICIT_OVERRIDE = 1 << 2,	// an INI/context rule overrode the name table
};

struct MaterialRecord
{
	uint8 materialClass;	// SurfaceType: visual/BRDF class
	uint8 surfaceType;	// SurfaceType: SA gameplay class
	uint8 alphaClass;	// TAC_*: measured top-mip alpha class (0 = unknown)
	// MaterialType: skin/cloth/vegetation/none. UN4: grep finds no producer
	// and no consumer in this tree (only this field, the MATTYPE_NONE write
	// in texdb.cpp fillMaterialRecord, and the design report), so it stays 0
	// until a producer/consumer exists.
	uint8 partClass;
	uint16 source;		// RecordSource bits that contributed
	uint8 confidence;	// RecordConfidence, 2 bits per field
	uint8 flags;		// RecordFlags bits
	uint32 nameHash;	// FNV-1a(case-folded name) the record was computed from
	uint32 alphaStamp;	// hash(raster, d3d texture, w, h, fmt) alpha was measured on
};

// Tex DB
struct TexInfo
{
	char *name;	// not strictly needed
	char *affiliate;
	TexInfo *affiliateTex;
	uint8 detailnum;
	RwTexture *detail;
	uint8 detailtile;
	bool hassibling;
	bool stochastic;
	bool dualPass;
	uint8 zwriteThreshold;
	uint8 materialType;	// MaterialType enum: 0=none, 1=skin, 2=cloth, 3=vegetation
	uint8 surfaceType;	// SurfaceType enum from texdb classification: 0=unset/default
	// Unified material record (UN4 step 0): name-derived fields filled at
	// load in texdb.cpp. Appended last on purpose: existing offsets untouched.
	MaterialRecord material;
};
TexInfo *RwTextureGetTexDBInfo(RwTexture *tex);
int TexDBPluginAttach(void);
void initTexDB(void);
void shutdownTexDB(void);

extern bool gRenderingSpheremap;
extern CVector reflectionCamPos;

extern RxPipeline *&CCustomBuildingDNPipeline__ObjPipeline;
extern RxPipeline *&CCustomBuildingPipeline__ObjPipeline;
void TagRenderCB(RpAtomic *atomic, RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData);
RxPipeline *CCustomBuildingPipeline__CreateCustomObjPipe_PS2(void);
RxPipeline *CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2(void);
int PDSPipePluginAttach(void);
int EDEDPluginAttach(void);
// ============================================================
// Vehicle shader bridge (veh_shaders.cpp → vehicles.cpp)
// ============================================================
extern void VehShaders_Init(const char *gameDir);
extern int  VehShaders_SelectPaintType(int modelID, unsigned int hash);
extern void VehShaders_GetPaintPBR(int paintType, float *specular, float *glossiness,
                                   float *specularTintR, float *specularTintG, float *specularTintB,
                                   float *noiseScale, float *edgeBlend);
extern void VehShaders_GetHeadlightTint(int modelID, float *r, float *g, float *b);
extern void VehShaders_GetTaillightTint(int modelID, float *r, float *g, float *b);
extern void VehShaders_GetGlassTint(int modelID, float *r, float *g, float *b, float *strength);
extern void VehShaders_GetTireProps(int modelID, float *specular, float *glossiness,
                                    float *tintR, float *tintG, float *tintB);
extern bool VehShaders_IsTireTexture(const char *texName);
extern bool VehShaders_IsHeadlightTexture(const char *texName);
extern bool VehShaders_IsTaillightTexture(const char *texName);
extern bool VehShaders_IsGlassTexture(const char *texName, bool hasAlpha, unsigned char alpha);
// Shared paint-body predicate (veh_shaders.cpp): #emap*/remap*/92body* paint
// textures are never glass at any alpha. One home for the declaration - the
// glass classifier, the ghost guard (vehicle_glass.cpp) and VehShaders_IsGlassTexture
// all call the SAME function.
extern bool vehNameIsPaintTexture(const char *texName);
extern int  VehShaders_GetModelIndex(void *atomic);
	extern int  VehShaders_GetSurfaceType(const char *texName);
	// Part C: chrome by atomic frame-name keyword walk (+ material specular bit 3
	// marker + 64-slot direct-mapped cache). Checks config->vehAutoChrome first.
	extern bool VehShaders_FrameNameIsChrome(RpAtomic *atomic);
extern float VehShaders_GetDirtLevel(void *vehicle);
extern void VehShaders_ApplyDirtToPBR(float dirtLevel, float *specular, float *glossiness, float *specularTintR, float *specularTintG, float *specularTintB);

// Area-based color saturation system
extern bool VehShaders_CheckColorSaturation(float r, float g, float b, int area);
extern void VehShaders_GenerateColor(unsigned int hash, int area,
                                     float *outR, float *outG, float *outB);
extern int  VehShaders_GetColorArea(float posX, float posY);
extern float VehShaders_GetMinSaturation(float posX, float posY);

void hookVehiclePipe(void);
void hookBuildingPipe(void);
void D3D9Render(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData);
void D3D9RenderDual(int dual, RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instancedData, TexInfo *textInfo = nullptr);
TexInfo* FindTexInfo(char* name);

void CMessages__AddMessageJumpQWithNumber(char* text, unsigned int time, unsigned short flag, int n1, int n2, int n3, int n4, int n5, int n6, bool bPreviousBrief);

void fixSAMP(void);
extern HMODULE UG_mod;

extern RwInt32 pdsOffset;

//////// Pipelines
///// Shaders
// misc
extern void *simplePS;
// postfx
extern void *vcTrailsPS;
extern void *modernColorFilterPS;
extern void *gradingPS, *contrastPS, *tonemapPassPS;
extern void *luminanceReducePS, *luminanceAdaptPS;
extern void *blurPS, *radiosityPS;
extern void *SMAA;
extern void *SMAA_Edge;
extern void *SMAA_EdgeNormal;
extern void *SMAA_EdgeDepth;
extern void *SMAA_EdgeCombined;
extern void *SMAA_EdgeMotionDepth;
extern void *SMAA_BlendWeight;
extern void *SMAA_BlendNeighbor;
extern void *SMAA_Temporal;
extern void *SSAO;
extern void *SSAO_VertexDepth;
extern void *SSAO_Temporal;
extern void *SSAO_BilateralBlur;
extern void *SSAO_Upsample;
extern void *MotionBlur_Burnout;
extern void *ColorFilter_CrossMix;
extern void *VehiclePaint_GTAIV;
extern void *Water_Parallax;
extern void *Water_IV;
extern void *Water_V;
extern void *Water_VS;
extern void *VehiclePBR_Modern;
extern void *Glass_Vehicle;
extern void *Rubber_Vehicle;
extern void *CarPaint_Reflections;
extern void *ClampShader;
extern void *DynamicSky;
extern void *SkinPBR;
extern void *HeightFog;
extern void *GodRays;
extern void *VelocityReconstruct;

// INTZ Direct-Binding Depth Hook (DXVK compatibility)
extern struct IDirect3DTexture9 *g_intzTex;
extern struct IDirect3DSurface9 *g_intzSurf;
void DepthHook_Install(struct IDirect3DDevice9 *device);
void DepthHook_Suspend(void);
void DepthHook_Restore(void);
void DepthHook_ReleaseResources(void);

// Vehicle legacy
extern void *vehiclePipeVS;
extern void *envCarVS, *envCarPS;
extern void *vehiclePBRVS;
extern void *ps2CarFxVS;
extern void *specCarFxVS, *specCarFxPS;
extern void *xboxCarVS;

// Wheel extender
extern void *leedsCarFxVS;
extern void *mobileVehiclePipeVS, *mobileVehiclePipePS;

// GTAIV vehicle (ivGradeEnable path)
extern void *gtaivVehicleVS, *gtaivVehiclePS;

// Vehicle reflection model (R6): quality/style preset + per-field override
// mask, resolved once per draw in vehiclePipe.cpp (ResolveReflectionProfile).
// INI keys: reflectionMode=<Off|Specular|Balanced|Full> (default Full) and the
// hidden reflectionOverrides=<hex> mask. Mode values: 0=Off 1=Specular
// 2=Balanced 3=Full. main.cpp parses/saves them; the state is owned here.
void vehiclePipe_setReflectionMode(int mode);
int vehiclePipe_getReflectionMode(void);
void vehiclePipe_setReflectionOverrideMask(uint32_t mask);
uint32_t vehiclePipe_getReflectionOverrideMask(void);

// Building legacy
extern void *ps2BuildingVS, *ps2BuildingFxVS, *ps2BuildingWindVS;
extern void *xboxBuildingVS, *xboxBuildingPS, *xboxBuildingStochasticPS, *xboxBuildingWindVS;
extern void *buildingPBRVS, *buildingPBRPS;
extern void *sphereBuildingVS;
extern void *simpleDetailPS, *simpleDetailStochasticPS, *simpleFogPS;

void DrawUnifiedDebugMenu(IDirect3DDevice9 *device);
void DebugOverlayDraw(IDirect3DDevice9 *device);   // F9/FPS correlation readout
// DEAD-KEEP (dead-source-inventory.md §5 / §10 #15): 0 callers; definition
// (src/core/debugmenu_ui.cpp:365) is `return;`-guarded for the never-integrated
// JuniorDjjr unified pipeline. Decl kept until the def is removed with its TU
// (Q57 write scope = skygfx.h only).
void UploadUnifiedConstants(IDirect3DDevice9 *device);
void UpdateVehicleRing();
void RenderIBLBuffer(void);

void CreateShaders(void);
extern void *cloudsPS;
void *GetCloudsPS(void);
void *GetTreeAlphaPS(void);	// pipelinecommon.cpp - TreeAlpha PS (treeWind.cpp owns the handle)
// driveScale (cloud-system.md clash switch): scales the erosion knobs the
// CloudsPS sprite path reads (c49.w / c51.w); 0 = exact vanilla pass-through.
void pipeBindNoise(int samplerStage, float driveScale = 1.0f);
void RwToD3DMatrix(void *d3d, RwMatrix *rw);
void MakeProjectionMatrix(void *d3d, RwCamera *cam, float nbias = 0.0f, float fbias = 0.0f);
void pipeGetComposedTransformMatrix(RpAtomic *atomic, float *out);
void pipeGetWorldMatrix(float *out);
void pipeGetCameraTransformMatrix(float *out);
void pipeGetLeedsEnvMapMatrix(RpAtomic *atomic, float *out);
void pipeUploadMatCol(int flags, RpMaterial *m, int loc);
void pipeUploadZero(int loc);
void pipeUploadZeroPS(int loc);
void pipeUploadLightColor(RpLight *light, int loc);
void pipeUploadLightColorForce(RpLight *light, int loc);
void pipeUploadLightColorPS(RpLight *light, int loc);
void pipeUploadLightColorForcePS(RpLight *light, int loc);
void pipeUploadLightDirection(RpLight *light, int loc);
void pipeUploadLightDirectionForce(RpLight *light, int loc);
void pipeUploadLightDirectionPS(RpLight *light, int loc);
void pipeUploadLightDirectionForcePS(RpLight *light, int loc);
void pipeUploadLightDirectionLocal(RpLight *light, RwMatrix *m, int loc);
void pipeUploadLightDirectionInv(RpLight *light, int loc);
inline void pipeSetTexture(RwTexture *t, int n) { RwD3D9SetTexture(t ? t : gpWhiteTexture, n); };


extern int &dword_C02C20, &dword_C9BC60;
extern RxPipeline *&skinPipe, *&CCustomCarEnvMapPipeline__ObjPipeline;

// reversed
void D3D9RenderNotLit(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData);
void D3D9RenderPreLit(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData, RwUInt8 flags, RwTexture *texture);
RwBool DNInstance_default(void *object, RxD3D9ResEntryHeader *resEntryHeader, RwBool reinstance);
void CCustomCarEnvMapPipeline__CustomPipeRenderCB(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags);

void CCustomCarEnvMapPipeline__Env1Xform_PC(RpAtomic *atomic,
	CustomEnvMapPipeMaterialData *envData, float *envXform);
void CCustomCarEnvMapPipeline__Env2Xform_PC(RpAtomic *atomic,
	CustomEnvMapPipeMaterialData *envData, CustomEnvMapPipeAtomicData *atmEnvData, float *envXform);

// from the exe
RwBool DNInstance(void *object, RxD3D9ResEntryHeader *resEntryHeader, RwBool reinstance);
RwBool D3D9SetRenderMaterialProperties(RwSurfaceProperties*, RwRGBA *color, RwUInt32 flags, RwReal specularLighting, RwReal specularPower);
RwBool D3D9RestoreSurfaceProperties(void);
RwUInt16 CVisibilityPlugins__GetAtomicId(RpAtomic *atomic);
RpAtomic *CCustomCarEnvMapPipeline__CustomPipeAtomicSetup(RpAtomic *atomic);
char *GetFrameNodeName(RwFrame *frame);
int gtaGetPipelineID(RpAtomic* atomic);
RpAtomic *AtomicDefaultRenderCallBack(RpAtomic*);
void CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags);
void GTAfree(void *data);

// ============================================================
// Unified PBR constant upload — single source of truth for c22/c23 layout.
// Both vehicle and building pipes MUST call this to avoid param-order bugs.
//
// c22 = {glossiness, specular, pipeParam3, pipeParam4}
// c23 = {pipeParam5, pipeParam6, pipeParam7, 0}
//
// Vehicle: c22 = {glossiness, specular, specTint, metallicness}
//          c23 = {wheelFlag, noiseScale, edgeBlend, 0}
// Building: c22 = {glossiness, specular, clearcoat, subsurface}
//           c23 = {tintR, tintG, tintB, 0}
// ============================================================
void pipeUploadPBR(float glossiness, float specular, float c22_3, float c22_4,
                   float c23_1, float c23_2, float c23_3);

// ============================================================
// Canonical park-and-set primitives — pipelinecommon.cpp.
//
// ONE park order for the whole tree: PARK-THEN-TARGET PER LAYER.
//   L1: park -> target (pipeRwParkSet)
//   L2: park -> target (pipeL2ParkSet)
//   L3: target only    (pipeL3Set, unconditional raw pin)
// A state's L1 pair completes before its L2 pair; the raw pin is last.
// Park values must always differ from the target on every layer they
// are written through (layers 1/2 skip cache-hits; the flush is
// applied[]-gated). No draw may occur between the writes — callers own
// the flush and the layer interleaving. See the pipelinecommon.cpp
// block comment for the full doctrine.
// ============================================================
void pipeRwParkSet(RwRenderState state, RwUInt32 park, RwUInt32 target);
void pipeL2ParkSet(D3DRENDERSTATETYPE state, RwUInt32 park, RwUInt32 target);
void pipeL3Set(D3DRENDERSTATETYPE state, DWORD value);

// ============================================================
// Cache-coherent device write — pipelinecommon.cpp. Routes a raw
// D3D state write through all three layers (rw cache / RW driver
// cache / raw device) so a phase write can never leave them
// disagreeing. See the pipelinecommon.cpp block comment.
// ============================================================
void pipeDeviceStateSet(D3DRENDERSTATETYPE state, DWORD value);

// ============================================================
// Anisotropic filtering — pipeline_state.cpp (AnisoFilter block).
// Idempotent, cheap (one pointer compare once armed): byte-verified
// patch of IDirect3DDevice9 vtable slot 69 (SetSamplerState; slot 16
// = Reset cross-checked against the June-2010 d3d9.h order) so every
// filter write — RW deferred flush, RwD3D9SetTexture, mod passes —
// is rewritten to D3DTEXF_ANISOTROPIC per SkyAnisoLevel(config).
// Called from the top of pipeDeviceStateSet; re-arms after a device
// re-creation. No-op until the device exists; caps-guarded.
// ============================================================
void AnisoFilter_Arm(void);

// ============================================================
// Cull-mode guard for pipe render callbacks — pipelinecommon.cpp.
// Saves rwRENDERSTATECULLMODE (clamped: only NONE/BACK survive),
// forces rwCULLMODECULLBACK (SA world default), and on exit restores
// the clamped saved value. Prevents a stale/foreign cull value
// (e.g. a failed Get leaving garbage) from leaking into pipe draws
// and hiding one-sided geometry. Safe to nest.
// Every set goes through pipeForceCullMode(), which syncs ALL THREE
// cull layers (rw cache / D3D9 driver cache / raw device): a plain
// RwRenderStateSet is a no-op when the rw cache already holds the
// value, so a raw device drift (postfx Save/RestoreRawGeomStates,
// device reset) could otherwise never be repaired — see the
// pipelinecommon.cpp block comment for the disassembly-backed
// details. pipeForceCullMode is also the re-assert to call after
// any fullscreen Im2D pass (buildingPipe:731, vehicle Env cb).
// ============================================================
RwUInt32 pipeEnterCullMode(void);
void pipeExitCullMode(RwUInt32 saved);
void pipeForceCullMode(RwUInt32 rwCull);

// ============================================================
// Alpha/blend-mode guard for pipe render callbacks — sibling of
// pipeEnterCullMode (pipelinecommon.cpp). pipeEnterAlphaMode
// snapshots the caller's alpha block and returns it in this
// struct (all fields pre-seeded so a failed Get is a known-good
// value), then forces a deterministic entry through BOTH layers
// (rw-set + raw device):
//   - rw-cached states (RwRenderStateGet): vertex alpha, src/dst
//     blend, alpha-test func + ref;
//   - device-only states (RwD3D9GetRenderState / IDirect3DDevice9):
//     BLENDOP, ALPHATESTENABLE, SEPARATEALPHABLENDENABLE and
//     COLORWRITEENABLE, which have no rw render state at all, plus
//     the same blend/enable values for the evidence log.
// Entry forces blend factors to SRCALPHA/INVSRCALPHA, BLENDOP=ADD,
// vertex alpha OFF (per-mesh baseline), the alpha-test func to the
// rw-cached value with ref==0 repaired to 1 (enable TRUE), and the
// raw-only members to canonical values. Exit restores the rw-cached
// states and raw-only members through both layers and hands BLENDOP
// back from this struct; ALPHATESTENABLE is canonicalised TRUE
// instead of restored (rw has no separate enable — the func is the
// authority, ALWAYS == off). The struct is returned by value and
// passed back to the exit, so nesting is inherently safe.
// Needed because RwRenderStateSet/Get are no-ops when the rw cache
// already holds the value — foreign raw
// RwD3D9SetRenderState(D3DRS_*) writes (postfx, SSS, radiosity,
// moon helpers) bypass that cache and leave the device disagreeing
// with it.
// ============================================================
struct PipeAlphaState {
	RwUInt32 vtxAlpha;   // rwRENDERSTATEVERTEXALPHAENABLE
	RwUInt32 srcBlend;   // rwRENDERSTATESRCBLEND
	RwUInt32 dstBlend;   // rwRENDERSTATEDESTBLEND
	RwUInt32 alphaFunc;  // rwRENDERSTATEALPHATESTFUNCTION
	RwUInt32 alphaRef;   // rwRENDERSTATEALPHATESTFUNCTIONREF
	// Raw-only states — no rw render state exists for these, so layers (1)/(2)
	// can never carry them and a foreign raw write is invisible to every
	// RwRenderStateGet. They are therefore snapshotted from the DEVICE (layer 3,
	// the only layer that ever sees them) at enter and restored raw at exit:
	//   sepAlphaBlend — D3DRS_SEPARATEALPHABLENDENABLE. setMoonAlphaBlendStates
	//     (main.cpp) pushes it ON with DESTBLENDALPHA=ZERO and only restores the
	//     enable bit; if that leaks, every later draw's DESTINATION ALPHA is
	//     recomputed separately, which the postfx chain reads back.
	//   colorWrite    — D3DRS_COLORWRITEENABLE. A leaked channel mask silently
	//     drops RGB writes so the frame keeps its cleared (black) content.
	RwUInt32 sepAlphaBlend;
	RwUInt32 colorWrite;
	// Device-only blend-op / alpha-test-enable snapshot taken BEFORE the
	// entry forces (no rw render state exists for either, so no layer but
	// the device can carry them):
	//   blendOp         — D3DRS_BLENDOP, sanitized at enter to a valid
	//     D3DBLENDOP (the driver's 0xFFFFFFFF "never applied" sentinel and
	//     any out-of-range value become ADD). Handed back raw at exit.
	//   alphaTestEnable — D3DRS_ALPHATESTENABLE, recorded for evidence only.
	//     RW has no separate enable (the func is the authority, ALWAYS ==
	//     off), so a FALSE entry value can only be a raw leftover; exit
	//     canonicalises TRUE rather than re-poisoning layer (2).
	RwUInt32 blendOp;
	RwUInt32 alphaTestEnable;
};
PipeAlphaState pipeEnterAlphaMode(void);
void pipeExitAlphaMode(PipeAlphaState saved);

// ============================================================
// Frame-boundary world baseline — implemented in pipelinecommon.cpp.
// Re-pushes the canonical world signature (blend pair, depth block,
// vertex-alpha OFF, additive BLENDOP, colour write mask) through the rw
// cache + RW driver cache (park-and-set) + raw device. Runs ONCE per
// frame boundary, never per draw; `tag` labels the throttled receipt
// log. Declared for the later lanes that wire it at the frame
// boundaries.
// ============================================================
void pipeApplyWorldBaseline(const char *tag);

// ============================================================
// Class-proof SEH choke-points — implemented in pipelinecommon.cpp.
// The __try bodies live in these POD-only helpers so callers with C++
// objects in scope (error C2712) still get SEH containment.
//
// guardedSetRT:      bind a raster as RT0. NULL raster -> false; fault ->
//                    dbglog(phase + code) and false. Callers fail open.
// guardedIm2DRender: fullscreen Im2D draw with an override pixel shader.
//                    Pre-checks verts/idx, Scene.camera and the begun-camera
//                    gate (*(void**)0xC9BCC0); fault -> dbglog(phase + code)
//                    and false.
//
// Both save/restore g_inGuardedIm2DPass (hoisted-draw pattern from postfx)
// and bump g_guardDepth so the VEH can report nesting depth on GUARD-FAULT.
// ============================================================
extern volatile LONG g_guardDepth;
bool guardedSetRT(RwRaster *ras, const char *phase);
bool guardedIm2DRender(void *ps, RwInt32 primType, RwIm2DVertex *verts, RwInt32 numVerts,
                       RwImVertexIndex *indices, RwInt32 numIndices, const char *phase);

// ============================================================
// Raw geometry render-state guard — postfx.cpp (shared with
// chars.cpp, whose SSS blur pass raw-writes ALPHATEST/Z*/blend
// states that ImmediateModeRenderStatesReStore never round-trips).
// Save the 9-state device snapshot (s_rawGeomStateIds) BEFORE
// ImmediateModeRenderStatesStore, restore AFTER ReStore so the
// restore wins on any overlap. Snapshot type is D3DRENDERSTATETYPE
// values as unsigned long (DWORD), RAW_GEOM_STATE_COUNT entries.
// ============================================================
#define RAW_GEOM_STATE_COUNT 9
bool SaveRawGeomStates(DWORD *out);
void RestoreRawGeomStates(const DWORD *in);

// ============================================================
// Shared timecycle lighting — single source of truth for all pipelines
// ============================================================
RwRGBAReal GetTimecycleAmbient(void);       // ambient WITH lightsMult applied
RwRGBAReal GetTimecycleAmbientRaw(void);    // pure timecycle ambient (no multiplier)
RwRGBAReal GetTimecycleAmbientPBR(void);    // ambient WITH lightsMult + PBR floor (ped/vehicle)
float GetLightsMult(void);                  // CCoronas__LightsMult
void UpdateTimecycleLighting(void);         // call once per frame from buildingPipe

// (Dead rendering-mode interfaces PS2Mode_*/XboxMode_*/MobileMode_*/
// PCPatchedMode_*/CustomMode_* removed by Q57: their TUs were deleted by Q56,
// zero callers anywhere — see docs/reports/dead-source-inventory.md §10 #10.
// PresetConfig lives at the top of this header (NUM_PRESETS block).)
