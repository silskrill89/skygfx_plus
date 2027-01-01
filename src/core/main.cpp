#include "main_internal.h"

// normalmap_init() and normalmap_shutdown() are now in normalmap.cpp

// Performance timing globals
LARGE_INTEGER perfFreq = {0};
double perfFreqInv = 0.0;

HMODULE dllModule;
DebugMenuAPI gDebugMenuAPI;
char asipath[MAX_PATH];
volatile int g_allowCrashPassThrough = 0;


// Only-once settings
//bool ps2grassFiles;
bool disableClouds;
bool disableGamma;
bool fixPcCarLight;
int explicitBuildingPipe;
int transparentLockon;
int fixShadows;
// Shadow-fix sub-levers (startup-only, like fixShadows). -1 = follow
// fixShadows (old INI semantics), 0/1 = explicit. fixShadowDecalBias also
// accepts 2 = dynamic slope-scaled z-offset (see ShadowBegin_hook).
int fixShadowDecalBias = -1;
int fixShadowNearPlane = -1;
bool iCanHasNeoDrops = true;
bool iCanHasbuildingPipe = true;
bool iCanHasvehiclePipe = true;
bool iCanHasSunGlare = true;
bool gHasExternalNormalMapPlugin = false;
bool g_hasMoonLoader = false;  // Detected at startup for deferred hook installation



bool privateHooks;
bool forceWindShader;

int fixingSAMP;
HMODULE UG_mod;
void (*UG_RegisterEventCallback)(const char *type, UG_EventHook hook);

int numConfigs;
int currentConfig = 0;
Config configs[10];
Config *config = &configs[0];
int original_bRadiosity = 0;
void *simplePS;
void *gpCurrentPixelShaderForDefaultCallbacks;
void *gpCurrentVertexShaderForDefaultCallbacks;
bool gRenderingSpheremap;
CVector reflectionCamPos;

int defaultColourLeftUOffset;
int defaultColourRightUOffset;
int defaultColourTopVOffset;
int defaultColourBottomVOffset;

DWORD& TempBufferVerticesStored = *reinterpret_cast<DWORD*>(0xC4B950);
DWORD& TempBufferIndicesStored = *reinterpret_cast<DWORD*>(0xC4B954);
RwImVertexIndex* TempBufferRenderIndexList = reinterpret_cast<RwImVertexIndex*>(0xC4B958);
RwIm3DVertex* TempVertexBuffer = reinterpret_cast<RwIm3DVertex*>(0xC4D958);

CVector2D windPos;

extern "C" {
__declspec(dllexport) Config*
GetConfig(void)
{
	return config;
}
}

// ---- dual-pass leg-state two-layer helper ----
// The dual legs below used RwRenderStateSet only (layer 1: the rw cache). A
// device that had drifted behind an unchanged rw cache (postfx raw writes,
// DepthHook raw ZENABLE, the fullscreen Im2D passes) then ran the SAME alpha
// test for both legs, so the below-threshold geometry leg 2 is meant to paint
// rendered solid instead — the black jagged rotor triangles (rotors draw as
// vehicle geometry through this dual pass). Push every leg state through all
// three layers (rw cache -> RW driver cache -> raw device) so the two legs
// really differ on the device. rw func 1..8 maps identity to D3DCMP_* (the
// alpha LUT is 1..8 identity), so pipeAlphaFuncToD3D is safe here.
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);

// buildingPipe.cpp — three-layer alpha/blend repair (block comment there).
// Forward-declared for the PED pipe-group entry contract below: the ped
// half needs the SAME layer-3 repair the building Switch gets, and the
// declaration near the skidmark draw (line ~1240) sits after this use.
extern void pipeForceAlphaBlock(void);

float
clamp(float f, float max)
{
	return f > max ? max : f;
}

// For Mobile-style lights
//static RwRGBAReal savedAmb;
//static RwRGBAReal savedDir;
//void
//BrightenLights(void)
//{
//	savedAmb = pAmbient->color;
//	pAmbient->color.red = clamp(pAmbient->color.red*1.5f, 1.0f);
//	pAmbient->color.green = clamp(pAmbient->color.green*1.5f, 1.0f);
//	pAmbient->color.blue = clamp(pAmbient->color.blue*1.5f, 1.0f);
//	savedDir = pDirect->color;
//	pDirect->color.red = clamp(pDirect->color.red*1.5f, 1.0f);
//	pDirect->color.green = clamp(pDirect->color.green*1.5f, 1.0f);
//	pDirect->color.blue = clamp(pDirect->color.blue*1.5f, 1.0f);
//}
//
//void
//RestoreLights(void)
//{
//	pAmbient->color = savedAmb;
//	pDirect->color = savedDir;
//}

// no longer needed as we're using our own render functions now
//RxNodeDefinition *nodeD3D9SkinAtomicAllInOneCSL = (RxNodeDefinition*)0x8DED08;
//RxNodeBodyFn __rwSkinD3D9AtomicAllInOneNode_orig;
//RwBool __rwSkinD3D9AtomicAllInOneNode_hook(RxPipelineNode *self, const RxPipelineNodeParam *params)
//{
//	// Don't render peds when we're rendering reflections
//	if(gRenderingSpheremap)
//		return 1;
////	BrightenLights();
//	RwBool ret = __rwSkinD3D9AtomicAllInOneNode_orig(self, params);
////	RestoreLights();
//	return ret;
//}

RwRGBAReal &AmbientLightColourForFrame_PedsCarsAndObjects = *(RwRGBAReal*)0xC886C4;
RwRGBAReal &DirectionalLightColourForFrame = *(RwRGBAReal*)0xC886B4;
float ps2randnormalize = 1.0f/0x80000000;

// buildingPipe.cpp — three-layer (rw cache / driver cache / raw device)
// alpha+blend block repair; the alpha half of pipeForceCullMode. Exported
// here because the alpha-forced skidmark draw below needs the SAME contract
// the building cbs get (pipelinecommon.cpp's pipeEnterAlphaMode is not
// exported for ad-hoc use outside a pipe entry/exit pair).
extern void pipeForceAlphaBlock(void);

// ---------------------------------------------------------------
// PA6 #10: driver-cache pre-check in front of the alpha re-pin.
//
// pipeForceAlphaBlock (buildingPipe.cpp) is the canonical three-layer
// alpha/blend repair and the effects phase runs it ~8-10 times a frame
// (RenderEffects enter/exit, CPostEffects exit, both corona hooks,
// CClouds, both skidmark legs). Its own fast path can only prove the
// DEVICE still mirrors the caches from the raw-write epoch plus the rw
// tuple: an L2-only writer (a RwD3D9SetRenderState inside a postfx pass)
// moves the RW driver cache without bumping the epoch, and the fast
// path's raw-block validation (pipeAlphaRawBlockClean) only covers the 7
// states that have no rw twin. The remaining 5 (ALPHAFUNC / ALPHAREF /
// SRCBLEND / DESTBLEND / ALPHABLENDENABLE) could stay stale in L2 while
// the fast path skips the repair.
//
// So before paying the pin, compare the driver cache (layer 2) against
// the exact canonical block it would force, derived from the rw cache
// with the same normalisation the pin applies. Skip only when every
// write the pin would issue is already a no-op:
//   * rw tuple == repaired tuple  (the L1 writes are no-ops),
//   * the raw-only block is clean (pipeAlphaRawBlockClean),
//   * the five rw-twin L2 slots match the canonical values,
//   * no raw device write happened since the last verified pin (epoch
//     unchanged -> L3 still mirrors L2; a changed epoch skips this check
//     entirely and runs the pin, the only way to re-establish it).
// ---------------------------------------------------------------
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);	// pipelinecommon.cpp
extern unsigned pipeRawEpoch(void);			// pipelinecommon.cpp
extern bool pipeAlphaRawBlockClean(void);		// pipelinecommon.cpp

void (*CSkidmarks__Render_orig)(void);

void RenderReflectionMap_leeds(void);
void RenderReflectionScene(void);
// DrawDebugEnvMap removed — CLASS 6: dead code, empty body

// camRasterRepair adoption cache (see the scene-entry probe below): the
// screen-sized camera raster the scene is MEANT to render into, adopted the
// first time the camera is seen on it and restored when a later swap leaves
// the camera elsewhere. Invalidated when the depth hook's INTZ generation
// moves: device Reset releases INTZ (OnDeviceReset ->
// ReleaseDefaultPoolResources -> DepthHook_ReleaseResources) and recreates
// every raster, so a cached pointer would dangle. main.cpp has no Reset hook
// of its own and postfx.cpp is outside this lane's write scope.
extern unsigned DepthHook_IntzGeneration(void);

float cloudAnimTimer = 0.0f;

// ============================================================
// Effects-phase three-layer alpha/Im2D resync
// (coronas, particles, glows — every alpha/additive sprite that draws
//  OUTSIDE the building/vehicle/ped pipes)
// ============================================================
// ROOT CAUSE of the black corona/particle quads: CCoronas::Render /
// CClouds::Render / g_fx.Render draw their glow sprites ADDITIVELY —
// gta-reversed Coronas.cpp:195-196, 382-383, 536-537 and Clouds.cpp:706-707
// all do
//     RwRenderStateSet(rwRENDERSTATESRCBLEND,  rwBLENDONE);
//     RwRenderStateSet(rwRENDERSTATEDESTBLEND, rwBLENDONE);
//     RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
// and those writes only reach LAYER (1) — the rw cache — first (three-layer
// model: pipelinecommon.cpp:883: rw cache / RW driver cache pending[] /
// raw device). The mod's canonical alpha block writes layers (2)/(3) from
// its own snapshots (pipeEnterAlphaMode, pipeForceAlphaBlock, postfx
// Save/RestoreRawGeomStates, the RwD3D9-only sets inside postfx passes), so
// layer (1) can keep reading ONE/ONE (or VERTEXALPHA=TRUE) while the device
// sits on SRCALPHA/INVSRCALPHA or blend OFF. The game's RwRenderStateSet is
// then a no-op against an unchanged rw cache, the device never moves, and
// the additive sprite's RGB=0 background lands unmodulated:
//   * sun corona      -> large black square, bright flare core still visible
//   * traffic-light / pickup-marker / headlight-line coronas -> black quads
//     (jagged where a high inherited ALPHAREF cuts the soft falloff)
//   * particles / glass / weapon FX -> same family
// Every pipe entry repairs this via pipeForceAlphaBlock; the effects phase
// had NO repair point at all — this is it. Same deterministic-entry
// contract as CSkidmarks__Render (main.cpp ~:1354) and the ped Switch
// (main.cpp ~:747).
//
// The same sweep clears a STUCK Im2D override: the manual
// `overrideIm2dPixelShader = ps; draw; = nil;` users in postfx.cpp skip
// their `= nil` when the draw faults into their __except (the class
// chars.cpp/SSS fixed with guardedIm2DRender), and Im2dSetPixelShader_hook
// re-applies that stale PS to EVERY later Im2D dispatch — i.e. straight
// onto the corona/particle draws below.
// ============================================================
extern void pipeForceAlphaBlock(void);	// buildingPipe.cpp
extern void *overrideIm2dPixelShader;	// postfx.cpp
extern int overrideColorMod;		// postfx.cpp
extern int overrideAlphaMod;		// postfx.cpp

// ---- RenderEffects (app_game.cpp, 0x53E170; only call site 0x53EAD3) ----
// Runs CCoronas::Render, g_fx.Render (particles), CGlass, CWeaponEffects,
// CSpecialFX, search lights and fog effects, then CPostEffects::Render —
// i.e. the whole effects phase plus the frame's postfx in one call.
void (*RenderEffects_orig)(void);

// ---- CPostEffects::Render (0x7046E0) exit sweep ----
// RenderEffects tail-jumps here (0x53E227), so the RenderEffects.exit sweep
// normally covers it — but CPostEffects::Render is the frame's LAST state
// writer and the only place a postfx pass can leak a stuck Im2D override
// pixel shader (overrideIm2dPixelShader) that Im2dSetPixelShader_hook then
// re-applies to every later Im2D dispatch, i.e. straight onto the next
// frame's corona/particle quads. Hook the function itself so the stale-Im2D
// sweep + three-layer alpha repair run on postfx exit no matter which caller
// reached it (the tail jmp is the only reference in the exe).
void (*CPostEffects__Render_orig)(void);

// ============================================================
// effectsForceAlphaBlock coverage audit (item 7)
// ============================================================
// Game-side effect draw entries and where they are repaired:
//   * RenderEffects (0x53E170) — CCoronas::Render, g_fx.Render (particles),
//     CGlass, CWeaponEffects, CSpecialFX, search lights, fog: enter+exit
//     sweeps via RenderEffects_hook.
//   * CClouds::Render (both call sites) — sun/moon/streaks/lens flare:
//     CClouds__Render_hygiene.
//   * CCoronas::RenderReflections (2 sites) + CCoronas::RenderSunReflection:
//     dedicated hooks.
//   * CSkidmarks::Render: dedicated hook.
//   * CPostEffects::Render exit: CPostEffects__Render_hook (above).
// Rotors are NOT an effects-phase entry: they draw as vehicle geometry
// through the vehicle pipe's dual pass (D3D9RenderDual / D3D9RenderDefault_
// DUAL / D3D9RenderBlack_DUAL), so they are covered by the two-layer leg
// states (setAlphaTestTwoLayer / setZWriteTwoLayer), not by this sweep.
// Residual: any effect entry reached outside RenderEffects/CClouds (e.g. a
// cutscene-only sprite pass) would still need its own hook.
// ============================================================

// ---- debug raster-signature probe (postfxDumpDebug=1; reader in postfx.cpp) ----
// Called right after each candidate pre-world pass: reads back an 8x8 luma
// grid of the current camera raster and logs tag + min/max/mean. The first
// tag whose signature jumps is the pass that writes the block-grid overlay.
// seq != NULL alternates a _0/_1 suffix for passes hooked at two call sites
// (both sites share one hook function; per-frame call order is stable, so
// the suffix maps to a site). No-op unless postfxDumpDebug is on.
extern void PostFX_ProbeCameraRaster(const char *tag);

// ---- CCoronas::RenderReflections (wet-ground glows) ----
void (*CCoronas__RenderReflections_orig)(void);

// ---- CCoronas::RenderSunReflection (sun on water) ----
void (*CCoronas__RenderSunReflection_orig)(void);

// ============================================================
// CClouds::Render render-state hygiene (INI SkyGfx/cloudRenderFix, default 1)
// ============================================================
// CClouds::Render (0x713950..0x714640, called from 0x53DCA2 and 0x53DFA0 —
// both intercepted below) sets EXACTLY five render states on entry:
//   ZWRITE=FALSE, ZTEST=FALSE, VERTEXALPHA=TRUE, SRCBLEND=ONE, DESTBLEND=ONE
// and nothing else — no texture filter, no alpha-test function, no fog. It is
// the first thing drawn in the scene pass (RenderScene: CClouds::Render then
// the world), so it inherits whatever the previous frame's passes left, and
// this mod moves all three of those states around every frame:
//
//   * TEXTUREFILTER — several postfx passes raw-write stage-0
//     D3DSAMP_MAG/MINFILTER = D3DTEXF_POINT straight on the device (they
//     bypass the rw cache, so RwRenderStateSet can never repair them). Cloud
//     sprites are point-sampled then: a cloud near the camera is magnified
//     and its alpha edges stair-step into hard blocky cuts.
//
//   * ALPHATEST — the dual-pass / alpha-forced world draws push
//     GREATEREQUAL @ config->zwriteThreshold through the rw cache, and the
//     cache/device can disagree (raw D3DRS_ALPHATESTENABLE writes). An
//     alpha-cut cloud loses its soft fringe, which BOTH hardens the edge AND
//     shrinks coverage: a small cloud (i.e. seen from ground level, where
//     each cloud is far and tiny) keeps only its dense core and reads as
//     nearly invisible — while the very same cloud fills the view once you
//     are up at its altitude and it covers hundreds of pixels.
//
//   * FOGENABLE — a leaked scene fog dissolves the FAR cloud layer into the
//     horizon haze. From the ground every cloud is far away (fogged out);
//     from high up you are inside the layer (short range, barely any fog).
//
// All three are forced through BOTH layers (rw cache + raw device) because a
// plain RwRenderStateSet is a no-op when the cache already holds the value —
// exactly what a foreign raw write leaves behind (see pipeEnterAlphaMode).
// No brightness/alpha is touched, so clouds cannot over-blow when high up.
// States are saved (pre-seeded, a failed Get never reaches the device) and
// restored on exit.
// ============================================================
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);
extern void pipeDeviceStateSet(D3DRENDERSTATETYPE state, DWORD value);

void (*CClouds__Render_orig)(void);

int (*PipelinePluginAttach)(void);

void (*InitialiseGame)(void);

// debugmenu_ui.cpp: subclass the game window and drop the vanilla
// WM_ACTIVATEAPP message while the movie states (gGameState 2/4) dereference a
// NULL VideoPlayer media control. Idempotent; no-op until d3d9device exists.
void UI_InstallWndProcGuard(IDirect3DDevice9 *device);
// debugmenu_ui.cpp: earliest install - patches the WNDCLASS.lpfnWndProc
// immediate at 0x7486C1 so the guard is live from CreateWindowEx onward.
// Called from DllMain; needs neither the window nor the D3D device.
void UI_InstallWndProcGuardEarly(void);
// main_guards.cpp: one unconditionally-installed entry point for the G1 NULL
// family (0xC920D8 / 0xC17054) + the [G1Guard] install receipt.
void InstallG1Guards(void);

void (*CWaterLevel__RenderAndEmptyRenderBuffer)(void);

int explicitBuildingPipe_tmp;

#define MENUSETTINGS \
	X(ps2ModulateGlobal)		\
	X(ps2ModulateBuilding)		\
	X(ps2ModulateGrass)			\
	X(dualPassGlobal)				\
	X(dualPassDefault)				\
	X(dualPassBuilding)			\
	X(dualPassVehicle)			\
	X(dualPassPed)			\
	X(dualPassGrass)				\
	X(buildingPipe)				\
	X(tagsBuildingPipe)				\
	X(detailMaps)				\
	X(stochastic)				\
	X(vehiclePipe)				\
	X(leedsShininessMult)				\
	X(neoShininessMult)				\
	X(neoSpecularityMult)			\
	X(envShininessMult)				\
	X(envSpecularityMult)			\
	X(envPower)			\
	X(envFresnel)			\
	X(doglare)						\
	X(fixGrassPlacement)			\
	X(grassAddAmbient)			\
	X(backfaceCull)			\
	X(pedShadows)					\
	X(stencilShadows)				\
	X(colorFilter)					\
	X(doRadiosity)					\
	X(radiosity)					\
	X(lightningIlluminatesWorld)		\
	X(neoWaterDrops)			\
	X(neoBloodDrops)			\
	X(infraredVision)				\
	X(nightVision)					\
	X(grainFilter)					\
	X(offLeft)					\
	X(offRight)				\
	X(offTop)					\
	X(offBottom)				\
	X(radiosityFilterPasses)		\
	X(radiosityRenderPasses)		\
	X(radiosityIntensity)			\
	X(zwriteThreshold)			\
	X(zwriteThresholdGrass)			\
	X(zwriteThresholdPed)			\
	X(coronaZtest)				\
	X(bYCbCrFilter)				\
	X(lumaScale)				\
	X(lumaOffset)				\
	X(cbScale)				\
	X(cbOffset)				\
	X(crScale)				\
	X(crOffset)				\
	X(rgb1Mult)				\
	X(rgb2Mult)				\
	X(envMapSize)			\
	X(envMapUseLODs)			\
	X(envMapFarClipMult)		\
	X(ssaoEnable)			\
	X(ssaoRadius)			\
	X(ssaoPower)			\
	X(ssaoKernelSize)			\
	X(ssaoSampleCount)			\
	X(depthPrepassEnable)			\
	X(smaaEnable)			\
	X(ivGradeEnable)			\
	X(ivDesaturation)			\
	X(ivGamma)				\
	X(ivVignetteIntensity)		\
	X(ivVignetteRadius)			\
	X(ivVignetteContrast)		\
	X(ivBloomIntensity)			\
	X(ivExposure)

// Debug menu functions are in debugmenu_ui.cpp (installMenu, refreshMenu, etc.)

// ============================================================
// [LoadTime] startup phase receipts
// ============================================================
// One line per phase, once per process:
//   [LoadTime] phase=<name> ms=<n>
// Bounded: the latch is a plain static bool per site (constant init; the
// build runs /Zc:threadSafeInit-, so no guarded dynamic init) and every site
// runs on one thread. perfNow() is the QPC clock in ms (skygfx.h). This is
// the PerfTimer RAII shape with the [LoadTime] format instead of PERF.
struct LoadTimePhase
{
	const char *name;
	bool emit;
	double startMs;
	LoadTimePhase(const char *n, bool &once)
		: name(n), emit(once), startMs(once ? perfNow() : 0.0)
	{
		once = false;
	}
	~LoadTimePhase(){
		if(emit)
			dbglog("[LoadTime] phase=%s ms=%.1f", name, perfNow() - startMs);
	}
};

// ---- [LoadTime] pass-through wrappers ----
// These sit at boundaries main.cpp owns: the 0x5BCF14 afterStreamIni hook, the
// 0x53D903 plugin-attach interception, and the CGame::Initialise (0x748CFB) /
// RenderScene (0x53EABF) call sites. The 0x748CFB / 0x53EABF timers are
// installed after InjectDelayedPatches() has let their owning subsystems
// InterceptCall the same sites: InterceptCall extracts the CURRENT target, so
// these timers end up at the head of each chain and everything else keeps
// calling through them. Pure pass-through - no behaviour change; each body is
// timed once per process.
static void (*InitialiseGame_LoadTimeOrig)(void);
static void
InitialiseGame_LoadTime(void)
{
	static bool once = true;
	LoadTimePhase lt("initialise_game", once);
	InitialiseGame_LoadTimeOrig();
}

static void (*RenderScene_LoadTimeOrig)(void);
static void
RenderScene_LoadTime(void)
{
	static bool once = true;
	LoadTimePhase lt("first_render_scene", once);
	RenderScene_LoadTimeOrig();
}

static void
afterStreamIni_LoadTime(void)
{
	static bool once = true;
	LoadTimePhase lt("after_stream_ini", once);
	afterStreamIni();
}

static int
myPluginAttach_LoadTime(void)
{
	static bool once = true;
	LoadTimePhase lt("plugin_attach", once);
	return myPluginAttach();
}

// ============================================================
// HOOKS — inline, matching backup_original DllMain pattern
// ============================================================

void hooktexdb(void);
void installMenu(void);
// postfx.cpp: arms the release-only Reset vtable hook before the startup
// device Reset (timer-polls d3d9device, kills itself once armed).
void PostFX_ArmDeviceResetHookEarly(void);
extern "C" bool RpNormMapPluginAttach(void);

// ============================================================
// DIAGNOSTICS — inline from diagnostics.cpp
// ============================================================

// Normal map plugin hook — captures normal map textures on vehicle atomics
extern "C" {
	extern bool RpNormMapAtomicIsInitialized(const RpAtomic *atomic);
	extern RpMaterial* RpNormMapMaterialSetNormMapTexture(RpMaterial* material, RwTexture* normalmap);
	extern RwTexture* RpNormMapMaterialGetNormMapTexture(const RpMaterial* material);
	}

	// NOTE: 0x5DA610 (CustomPipeAtomicSetup) is hooked by normalmap_init()
	// via InjectHook when the RW rwnormal plugin is active. No passthrough needed
	// here — the RW SDK plugin handles normal map pipeline setup natively.

BOOL WINAPI
DllMain(HINSTANCE hInst, DWORD reason, LPVOID lpReserved)
{
	if(reason == DLL_PROCESS_ATTACH){
		// QPC pair instead of an RAII object: DllMain holds __try in the
		// detach branch and MSVC rejects (C2712) any object that requires
		// unwinding in such a function. Attach runs once per process, so
		// the receipt needs no once latch here.
		const double ltDllMainStart = perfNow();
		dllModule = hInst;

		// Construct log path from DLL path (matching backup_original pattern).
		// Zero-init + length check: GetModuleFileNameA leaves the buffer
		// undefined on failure and may leave it unterminated on truncation.
		char logPath[MAX_PATH];
		logPath[0] = '\0';
		DWORD modPathLen = GetModuleFileNameA(dllModule, logPath, MAX_PATH);
		if(modPathLen == 0){
			strncpy(logPath, "skygfx_dbg.log", sizeof(logPath) - 1);
			logPath[sizeof(logPath) - 1] = '\0';
		}else{
			if(modPathLen >= MAX_PATH)
				logPath[MAX_PATH - 1] = '\0';
			// Look for the extension in the file name only: a dot in a
			// directory component must not be rewritten.
			char *base = strrchr(logPath, '\\');
			base = base ? base + 1 : logPath;
			char *p = strrchr(base, '.');
			if(p){
				snprintf(p, sizeof(logPath) - (size_t)(p - logPath), "_dbg.log");
			}else{
				size_t used = strlen(logPath);
				if(used + 1 < sizeof(logPath))
					strncat(logPath, "_dbg.log", sizeof(logPath) - used - 1);
			}
		}

		diag_init(logPath);
		diag_installVEH();
		// diag_startWatchdog() removed — heartbeat() is never called, causes false freeze dialog
		dbglog("VEH handler + watchdog installed");
		dbglog("skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)");

		dbglog("=== skygfx loading ===");
		dbglog("dllModule=%p, logPath=%s", dllModule, diag_getLogPath());
		dbglog("DynBaseAddr=%p", GetModuleHandle(nullptr));

		DWORD v1 = 0, v2 = 0;
		DWORD verAddr1 = (DWORD)DynBaseAddress(0x82457C);
		DWORD verAddr2 = (DWORD)DynBaseAddress(0x8245BC);
		bool v1Readable = SafeReadableSpan(verAddr1, sizeof(DWORD));
		bool v2Readable = SafeReadableSpan(verAddr2, sizeof(DWORD));
		if(v1Readable) v1 = *(const DWORD*)verAddr1;
		if(v2Readable) v2 = *(const DWORD*)verAddr2;
		dbglog("ver check: 0x82457C=%08X, 0x8245BC=%08X (expect 0x94BF)", v1, v2);

		if(!v1Readable || !v2Readable){
			dbglog("version check WARNING - sentinel unreadable (0x82457C=%s, 0x8245BC=%s), continuing anyway",
				v1Readable ? "ok" : "UNREADABLE", v2Readable ? "ok" : "UNREADABLE");
		}else if(v1 != 0x94BF || v2 != 0x94BF){
			dbglog("version check WARNING - sentinel mismatch (0x82457C=0x%08X, 0x8245BC=0x%08X, expect 0x94BF), continuing anyway", v1, v2);
		}else{
			dbglog("version check OK");
		}

		if(GetAsyncKeyState(VK_F8) & 0x8000){
			AllocConsole();
			freopen("CONIN$", "r", stdin);
			freopen("CONOUT$", "w", stdout);
			freopen("CONOUT$", "w", stderr);
		}

		for(int i = 0; i < 10; i++)
			configs[i].version = VERSION;

		dbglog("applying hooks...");

		// WndProc guard FIRST, before every other hook: the vanilla
		// WM_ACTIVATEAPP media-control race (gta_sa.exe+0x3480DB) fires in the
		// logo/intro movie states, which WinMain runs before CGame::Initialise
		// creates the D3D device - device-based install sites are all too late.
		// Patching the window-class lpfnWndProc here covers the window from
		// CreateWindowEx onward.
		UI_InstallWndProcGuardEarly();
		// G1: NULL window/media globals (0xC920D8 pvMediaControl, 0xC17054
		// window struct). UNCONDITIONAL on the normal PROCESS_ATTACH path:
		// no config/device/window/state gate, because these sites run in
		// WinMain before CGame::Initialise creates the D3D device. InstallG1Guards
		// patches 0x7480D6 (WM_ACTIVATEAPP media control), 0x746924 (already-
		// running focus), seeds 0xC17054, and guards 0x746960 / 0x748E87, then
		// logs "[G1Guard] install ok ..." once.
		InstallG1Guards();

		/* Fix order of multiplication */
		extern void _rwD3D9VSGetComposedTransformMatrix(void *transformMatrix);
		InjectHook(0x7646E0, _rwD3D9VSGetComposedTransformMatrix, PATCH_JUMP);

		defaultColourLeftUOffset = CPostEffects::m_colourLeftUOffset;
		defaultColourRightUOffset = CPostEffects::m_colourRightUOffset;
		defaultColourTopVOffset = CPostEffects::m_colourTopVOffset;
		defaultColourBottomVOffset = CPostEffects::m_colourBottomVOffset;

		// Apply delayed patches directly from DllMain instead of hooking 0x74872D (IsAlreadyRunning).
		// This avoids clashing with SilentPatch which hooks the exact same address.
		// All delayed patches are just hook installations and memory patches — safe to apply here.
		dbglog("  applying delayed patches directly...");
		const double ltDelayedStart = perfNow();
		InjectDelayedPatches();
		dbglog("[LoadTime] phase=dllmain_delayed_patches ms=%.1f", perfNow() - ltDelayedStart);
		dbglog("  delayed patches OK");

		// [LoadTime] chain receipts installed AFTER InjectDelayedPatches: the
		// owning subsystems have just InterceptCall'd these sites, and
		// InterceptCall extracts the CURRENT target, so these pass-through
		// timers sit at the head of each chain and everything keeps calling
		// through them. Under MoonLoader the sites still hold the vanilla
		// targets and the same wrappers time those directly. Pure
		// pass-through - no behaviour change; each body is timed once.
		InterceptCall(&InitialiseGame_LoadTimeOrig, InitialiseGame_LoadTime, 0x748CFB);
		InterceptCall(&RenderScene_LoadTimeOrig, RenderScene_LoadTime, 0x53EABF);

		InjectHook(0x5BCF14, afterStreamIni_LoadTime, PATCH_JUMP);
		// P1 (docs/reports/legacy-faithful-plan.md §2.0): legacyFaithful leaves
		// the game's AtomicDefaultRenderCallBack at 0x7491C0 untouched; no base
		// ped callback, no chars chaining (chars_init's installs skip too).
		if(!(config && config->legacyFaithful))
			InjectHook(0x7491C0, myDefaultCallback, PATCH_JUMP);
		// Ped span contract: chain chars' wrapper onto the callback installed
		// right above (chars_InstallPedContract re-validates the live hook byte,
		// so it must run AFTER this InjectHook; idempotent, and chars_drawSSSBlur
		// retries it every frame after a device reset / pipeline re-init).
		const double ltCharsStart = perfNow();
		chars_init();
		dbglog("[LoadTime] phase=dllmain_chars_init ms=%.1f", perfNow() - ltCharsStart);
		InjectHook(0x5BF8EA, CPlantMgr_Initialise);
		InjectHook(0x756DFE, rxD3D9DefaultRenderCallback_Hook, PATCH_JUMP);
		InjectHook(0x7FAD30, FrustumTestSphere_Guard, PATCH_JUMP);
		InjectHook(0x7FAD90, FrustumTestBox_Guard,     PATCH_JUMP);
		InjectHook(0x7618B0, PSSetCameraConstantD_Guard, PATCH_JUMP);
		// SI8 #5: 0x5DADB7 / 0x5DAE61 / 0x5DAEC8 are applied in
		// InjectDelayedPatches BEFORE normalmap_init() can replace 0x5DA610 -
		// see the 0x5DA610 coordination block there.

		// NOTE: RpNormMapPluginAttach is called by normalmap_init() during game init.
		// Do NOT call it here — it would succeed, then normalmap_init would fail,
		// leaving gHasExternalNormalMapPlugin=false and normalmap hooks never installed.

		// add dual pass for PC pipeline
		InjectHook(0x5D9EEB, D3D9RenderDefault_DUAL);
		InjectHook(0x5D9EFB, D3D9RenderBlack_DUAL);

		// give vehicle pipe to upgrade parts
		InjectHook(0x4C88F0, 0x5DA610, PATCH_JUMP);

		// jump over code that sets alpha ref to 140 (not on PS2)
		InjectHook(0x553AD1, 0x553AE5, PATCH_JUMP);
		InterceptCall(&CSkidmarks__Render_orig, CSkidmarks__Render, 0x53E175);

		// ---- effects-phase three-layer alpha/Im2D resync (coronas,
		// particles, glows — see effectsForceAlphaBlock) ----
		// 0x53EAD3  call RenderEffects (0x53E170) — CCoronas::Render,
		//           g_fx.Render (particles), glass, weapon/special FX
		// 0x53DCAC / 0x53DFD8  call CCoronas::RenderReflections (0x6FB630)
		// 0x53E12B  call CCoronas::RenderSunReflection (0x6FBAA0)
		// (CClouds::Render itself is already intercepted at 0x53DCA2 /
		//  0x53DFA0 and forces the same block in its hygiene hook.)
		// Vanilla-fallback doctrine: corona/state-repair intercepts are
		// unconditional now (corona-shield refactor baked the old
		// coronaBlendShield install gate); the frame-boundary owner below
		// always runs so CoronaWindow_Close executes regardless.
		// Producer window (coronaShield lane, wired below): CoronaWindow_
		// InstallHooks arms g_inCoronasRender around CCoronas/CPointLights,
		// the CClouds hygiene above brackets g_inCloudsRender around its
		// render body, and CoronaWindow_Close expires any leftover window at
		// the RenderEffects exit - so effectsForceAlphaBlock defers to a live
		// producer but never stays suppressed across frames.
		InterceptCall(&RenderEffects_orig, RenderEffects_hook, 0x53EAD3);
		// BAKED (corona-shield refactor, hook glue): the reflection/sun-
		// reflection intercepts were gated on coronaBlendShield (default 1);
		// they now install unconditionally EXCEPT under legacyFaithful, which
		// zeroed that key to keep stock CCoronas::Render (the parity mode's
		// contract is unchanged). The hook bodies (main_scene.cpp) carry no
		// lever of their own; their effectsForceAlphaBlock sweep stays gated
		// on effectsAlphaBlock.
		if(!(config && config->legacyFaithful)){
			InterceptCall(&CCoronas__RenderReflections_orig, CCoronas__RenderReflections_hook, 0x53DCAC);
			InterceptCall(&CCoronas__RenderReflections_orig, CCoronas__RenderReflections_hook, 0x53DFD8);
			InterceptCall(&CCoronas__RenderSunReflection_orig, CCoronas__RenderSunReflection_hook, 0x53E12B);
		}
		// 0x53E227  tail jmp RenderEffects -> CPostEffects::Render (0x7046E0):
		//           stale-Im2D sweep + alpha repair on postfx exit.
		InterceptCall(&CPostEffects__Render_orig, CPostEffects__Render_hook, 0x53E227);

		/* Don't change tag material */
		InterceptCall(&CTagManager__RenderTagForPC, CTagManager__RenderTag, 0x534335);
		InterceptCall(&CTagManager__SetupAtomic_orig, CTagManager__SetupAtomic, 0x4C4412);
		// B13 (docs/reports/legacy-faithful-plan.md §2.0): legacyFaithful keeps
		// the game's own tag pipeline (global 0xA9AD78) instead of our CB.
		if(!(config && config->legacyFaithful))
			*(void**)0xA9AD78 = (void*)TagRenderCB;

		// postfx
		// Arm the release-only Reset hook now: the startup device Reset can
		// happen before the first frame, i.e. before ColourFilter_switch runs
		// (postfx.cpp timer-polls d3d9device and kills the timer once armed).
		PostFX_ArmDeviceResetHookEarly();
		InjectHook(0x704D1E, CPostEffects::ColourFilter_switch);
		InjectHook(0x704D5D, CPostEffects::Radiosity);
		InjectHook(0x704FB3, CPostEffects::Radiosity);
		InjectHook(0x704D48, CPostEffects::DarknessFilter_fix);

		// infrared vision
		InjectHook(0x704F4B, CPostEffects::InfraredVision_PS2);
		InjectHook(0x704F59, CPostEffects::Grain_PS2);
		// night vision
		InjectHook(0x704EDA, CPostEffects::NightVision_PS2);
		InjectHook(0x704EE8, CPostEffects::Grain_PS2);
		// rain
		InjectHook(0x705078, CPostEffects::Grain_PS2);
		// unused
		InjectHook(0x705091, CPostEffects::Grain_PS2);

		InjectHook(0x53EBE9, CPostEffects::DrawFinalEffects);

		// fix pointlight fog (PARITY-5: switchable, default on). When off the
		// 0x700B6B site keeps the game's own sprite call; CoronaWindow_-
		// InstallHooks then sees a target mismatch and skips its extension.
		if(config && config->pointLightSpriteFix)
			InjectHook(0x700B6B, CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect);
		else
			dbglog("[hooksite] pointLightSpriteFix=0 - 0x700B6B CSprite wrapper SKIPPED (vanilla sprite path)");

		// SI8 #8: 0x44E82E / 0x44ECEE are also hooked by SilentPatch. Only
		// retarget the call while it still points into gta_sa.exe; if another
		// module owns the site, keep theirs and log once instead of blindly
		// overwriting it (InjectHook would).
		{
			static const DWORD ps2randSites[] = { 0x44E82E, 0x44ECEE };
			static const char *const ps2randTags[] = { "site_44E82E_ps2rand", "site_44ECEE_ps2rand" };
			for(size_t i = 0; i < sizeof(ps2randSites)/sizeof(ps2randSites[0]); i++){
				DWORD target = 0;
				if(CallSiteOwnedByGameExe(ps2randSites[i], &target)){
					InjectHook(ps2randSites[i], ps2rand);
				}else if(dbglog_first(ps2randTags[i])){
					dbglog("[hooksite] %s: 0x%08X op=%02X target=%08X not owned by gta_sa.exe - ps2rand SKIPPED (another module owns it)",
					       ps2randTags[i], (unsigned)ps2randSites[i],
					       (unsigned)*(const BYTE*)ps2randSites[i], (unsigned)target);
				}
			}
		}
		InjectHook(0x42453B, ps2rand);
		InjectHook(0x42454D, ps2rand);

		// [LoadTime] plugin_attach receipt: myPluginAttach_LoadTime times the
		// game's attach call (texdb/pipeline plugin registration boundary).
		InterceptCall(&PipelinePluginAttach, myPluginAttach_LoadTime, 0x53D903);

		// procobj placement
		InjectHook(0x5A3C7D, ps2srand);
		InjectHook(0x5A3DFB, ps2srand);
		InjectHook(0x5A3C75, ps2rand);
		InjectHook(0x5A3CB9, ps2rand);
		InjectHook(0x5A3CDB, ps2rand);
		InjectHook(0x5A3CF2, ps2rand);
		Patch(0x5A3CC8, &ps2randnormalize);
		Patch(0x5A3CEA, &ps2randnormalize);
		Patch(0x5A3D05, &ps2randnormalize);
		InjectHook(0x5A3476, ps2rand);
		InjectHook(0x5A34AB, ps2rand);
		InjectHook(0x5A34E0, ps2rand);
		InjectHook(0x5A3515, ps2rand);
		Patch(0x5A348D + 2, &ps2randnormalize);
		Patch(0x5A34C2 + 2, &ps2randnormalize);
		Patch(0x5A34FB + 2, &ps2randnormalize);
		Patch(0x5A352F + 2, &ps2randnormalize);

		// increase multipass distance
		static float multipassMultiplier = 1000.0f;
		Patch<float*>(0x73290A+2, &multipassMultiplier);

		// Get rid of the annoying dotproduct check in visibility renderCBs
		Nop(0x733313, 2);
		Nop(0x73405A, 2);
		Nop(0x733403, 2);
		Nop(0x73431A, 2);
		Nop(0x73444A, 2);

		// change grass close far to ps2 values
		Patch<float>(0x5DDB3D+1, 78.0f);

		// High detail water color multiplier
		Nop(0x6E716B, 6);
		Nop(0x6E7176, 6);

		// Camera planes in CRenderer::RenderEverythingBarRoads
		static float zoffset = 0.0f;
		Patch(0x553C7D + 2, &zoffset);
		Nop(0x553C78, 5);
		Nop(0x553C9A, 5);
		Nop(0x553CD1, 5);
		Nop(0x553CEC, 5);

		// Fix mirrors
		Patch(0x726516 + 6, 216.1f);
		Patch(0x726534 + 6, 216.1f);
		Patch(0x726552 + 6, 216.1f);
		Patch(0x726570 + 6, 216.1f);

		const double ltTexdbStart = perfNow();
		hooktexdb();
		dbglog("[LoadTime] phase=dllmain_texdb_hooks ms=%.1f", perfNow() - ltTexdbStart);

		// Corona/point-light/sprite window shield (byte-verified, skips on
		// mismatch). Must run AFTER the 0x700B6B CSprite wrapper installed
		// above: it extends that wrapper and verifies the live call target,
		// so installing it earlier made the check always fail.
		{
			const double ltCoronaStart = perfNow();
			CoronaWindow_InstallHooks();
			dbglog("[LoadTime] phase=dllmain_corona_hooks ms=%.1f", perfNow() - ltCoronaStart);
		}

		dbglog("[LoadTime] phase=dllmain ms=%.1f", perfNow() - ltDllMainStart);
		dbglog("=== DllMain complete, all hooks applied ===");
	}

	if(reason == DLL_PROCESS_DETACH){
		// Single cleanup pass per load (FreeLibrary followed by a later
		// process detach must not re-run the teardown a second time).
		static bool s_detachDone = false;
		if(s_detachDone)
			return TRUE;
		s_detachDone = true;

		// lpReserved != NULL -> process terminating (ExitProcess /
		// TerminateProcess), RW/D3D9 engine already torn down; lpReserved ==
		// NULL -> FreeLibrary while the engine may still be live.
		const bool processTerminating = (lpReserved != NULL);

		// NOTE: At DLL_PROCESS_DETACH, the game's RW/D3D9 engine may already
		// be torn down. RwRasterDestroy calls into RW internals (game-exe code)
		// that may be invalid → crash. Wrap all cleanup in __try/__except and
		// skip ReleaseDefaultPoolResources entirely (OS reclaims all memory).
		// DepthHook_ReleaseResources is also skipped — the device is gone.
		// Detach policy: no RW/D3D9 calls at all. shutdownTexDB is pure-CPU
		// (frees strdup'd strings and TexInfo entries); its detail teardown
		// deliberately skips RwTexDictionaryDestroy and leaks detailTxd to
		// the OS (see releaseDetailResources / shutdown-av-7f36c2.md).
		__try {
			shutdownTexDB();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("DLL_DETACH: shutdownTexDB crashed, continuing");
		}
		dbglog("texdb shutdown complete");

		// Env map resources: RwTextureCreate/RwCameraCreate/RwRasterCreate
		// call into RW internals that may already be torn down at DLL_PROCESS_DETACH.
		__try {
			ShutdownEnvMap();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("DLL_DETACH: ShutdownEnvMap crashed, continuing");
		}
		dbglog("envmap shutdown complete");

		// chars_shutdown (uninstalls ped contract hooks, then destroys the SSS
		// blur rasters via RwRasterDestroy) and normalmap_shutdown (RpLight/
		// RwFrame destroy for the directional light) both call into RW game-exe
		// code. On process termination RW is already gone: skip them entirely
		// (no RW destroy after RW teardown; OS reclaims). They still run on a
		// FreeLibrary detach where the engine may be live.
		if(processTerminating){
			dbglog("DLL_DETACH: chars_shutdown/normalmap_shutdown SKIPPED (process terminating, no RW calls)");
		}else{
			// chars_shutdown: idempotent; raster pointers nulled, hook latch
			// reset.
			__try {
				chars_shutdown();
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				dbglog("DLL_DETACH: chars_shutdown crashed, continuing");
			}
			// normalmap_shutdown: idempotent; latched on normalmapInitialized
			// and nulls gDirectionalLight.
			__try {
				normalmap_shutdown();
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				dbglog("DLL_DETACH: normalmap_shutdown crashed, continuing");
			}
		}

		// Water pipe refraction RT is D3DPOOL_DEFAULT — device may already be
		// gone at DLL_PROCESS_DETACH; guard the Release.
		__try {
			waterPipe_shutdown();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("DLL_DETACH: waterPipe_shutdown crashed, continuing");
		}

		// Forward+ resources are raw D3D9 textures — the device may be gone.
		// Skip to avoid Release on invalid device.
		if(d3d9device) {
			__try {
				ForwardPlus_ReleaseResources();
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				dbglog("DLL_DETACH: ForwardPlus_ReleaseResources crashed, continuing");
			}
		}

		// Shadow facade: pure-CPU state reset (no D3D/RW calls). Idempotent;
		// hooks stay latched by design.
		__try {
			Shadows_Shutdown();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			dbglog("DLL_DETACH: Shadows_Shutdown crashed, continuing");
		}

		dbglog("DLL_DETACH complete");

		// Last action: flush the ring and close the persistent log handle
		// (diag_shutdown is the only closer; without it the handle leaked and
		// buffered [LogVol]/[SEQ] tail receipts were lost). Nothing may log
		// after this point. Best-effort: never let teardown throw into the OS.
		__try {
			diag_shutdown();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
		}
	}

	return TRUE;
}

// W5 backport markers: cloud sub-fixes + timecyc gate (see skygfx.h Config).

