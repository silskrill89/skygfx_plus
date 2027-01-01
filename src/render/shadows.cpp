// ---------------------------------------------------------------------------
// shadows.cpp - shadow subsystem facade (M1 skeleton, M2 legacy ownership,
// M4 receipt/config)
//
// Facade and policy owner, not a renderer. The API surface is
// docs/reports/shadows-module-design.md §4 with behaviour-neutral defaults:
// the resolved mode is SHADOW_MODE_LEGACY and every getter returns today's
// value. Wiring: the facade's pure-state entry points are called from
// main_config.cpp (Shadows_Init/ConfigureFromIni), main.cpp (Shadows_Shutdown)
// and main_scene.cpp (Shadows_InteriorSunActive); the only code that touches
// the executable is Shadows_InstallLegacyFixes() (patch sites + two
// InterceptCall hooks) and Shadows_ComputeBias() (read-only depth-stencil
// query) in this TU.
//
// M2 (legacy ownership, partial and self-contained): owns the legacy decal
// z-offset / near-plane patch move (13 z-offset sites, the two shadow-begin
// intercepts and 0x8CD4F0) behind Shadows_InstallLegacyFixes(), called from
// main_hooks.cpp InjectDelayedPatches() at the old inline position, plus the
// executable's composite alpha formula (Shadows_AlphaForDraw, exercised by the
// [ShadowAlpha] boot probe). The stored-decal opacity policy
// (Shadows_DecalOpacity/Shadows_DecalDrawAlpha) is consumed by the contract
// composite (ShadowContract_CompositeDecalColor in shadowContract.cpp); the
// interior-sun bracket gate is Shadows_InteriorSunActive() (main_scene.cpp),
// and the ped/stencil quality queries are exported with no caller yet.
//
// M4 (receipt/config cleanup) keeps the log text byte-identical while making
// the ownership single: Shadows_Receiptf is the one receipt writer, ShadowStats
// is fed by the pass hooks (Shadows_NoteSpan/NoteDrift), ShadowField get/set is
// the facade's debug-menu bridge (no menu row calls it yet) and the legacy INI
// keys are aliases of the canonical ShadowConfig fields, never a second source
// of truth.
//
// Static state is plain POD on purpose: the build uses /Zc:threadSafeInit-, so
// a function-local static with a constructor would not be initialized
// atomically; zero/constant-initialized file statics have no such guard.
// Render thread only - no locking.
// ---------------------------------------------------------------------------

#include "../skygfx.h"
#include "shadows.h"
#include "sunShadow.h"		// M5: the sun-map scaffold (Map mode's map half)
#include "shadow_system.h"	// M5: ONE style resolver (shadow_system.cpp)
#include "forwardplus.h"	// M5: cluster-light shadow tier forward

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

// Hook-site helpers defined once in core/main_hooks.cpp (declared in
// main_internal.h for the core TUs); shared here for the legacy fix move.
bool SafeReadableSpan(DWORD addr, size_t size);
bool VerifySiteBytes(DWORD site, const BYTE *expect, size_t count, const char *tag);

// Startup-only shadow levers (defined in core/main.cpp, declared in
// core/main_exports.h / main_internal.h).
extern int fixShadows;
extern int fixShadowDecalBias;
extern int fixShadowNearPlane;

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

// Map mode is implemented as the M5 scaffold (2026-12-31, shadow overhaul
// lane): Map = Contract + the single-cascade sun map in sunShadow.cpp (lazy,
// fail-closed targets; buildings cast, quarter-res prepass depth receives;
// per-object coverage plan in docs/reports/shadow-system-mcla-rage.md section
// 5). SHADOW_MAP_IMPLEMENTED=1 makes Map transitions live (the map resources
// are created on demand by SunShadow_Begin, released by
// SunShadow_ReleaseResources on reset - no facade-owned resources).
enum { SHADOW_MAP_IMPLEMENTED = 1 };

// Config defaults = "no new INI keys" (§6): auto mode, auto contract, legacy
// patches follow their existing masters, interior bracket on, Map off.
static ShadowConfig s_cfg =
{
	-1,    // mode
	-1,    // contractEnable
	0,     // volumeProfiled
	-1,    // decalBiasMode
	-1,    // nearPlaneMode
	-1,    // pedShadows
	-1,    // stencilShadows
	1,     // interiorSun
	0,     // mapEnable
	1024,  // mapResolution
	60,    // mapBoxHalfExtent
	0,     // biasModel (0 = off, legacy exact)
	1.0f,  // biasLift
	1.0f   // biasSlope
};

// Resolved mode. Legacy is the default: even if a caller appears, the default
// does the same thing the game already does.
static ShadowMode s_mode = SHADOW_MODE_LEGACY;

// Init latch (Shadows_Init ran and was not followed by Shutdown).
static int s_inited = 0;

// Hook-install latch: hooks stay installed once latched, matching the
// convention of the other shadow modules (shadowContract.h).
static int s_hooksInstalled = 0;

// Frame bracket latch: 1 between FrameBegin and FrameEnd.
static int s_frameActive = 0;

// shadowContractEnable absent from the INI: the depth-stencil probe may
// decide the mode (§3.1). Armed by resolveMode(), consumed in M3.
static int s_autoProbeArmed = 1;

// One-shot receipt for "Map requested" (M5: the scaffold note, not a clamp).
static int s_mapClampLogged = 0;

// 1 when the last Shadows_SetMode() was refused because it needs a restart.
// Informational only: main.cpp owns the actual restart decision.
static int s_restartPending = 0;

// One-shot receipt for "the INI asked for a restart-only mode".
static int s_restartLogged = 0;

// Receipt storage. POD copies only.
static int s_hasReceipt = 0;
static ShadowReceipt s_lastReceipt;
static ShadowStats s_stats;

// Fault bits already logged once this session (§7: one shot per kind).
static unsigned int s_faultLogged = 0;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

static int
clampInt(int v, int lo, int hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static float
clampf(float v, float lo, float hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static const char *
modeName(ShadowMode mode)
{
	switch(mode){
	case SHADOW_MODE_OFF:      return "off";
	case SHADOW_MODE_LEGACY:   return "legacy";
	case SHADOW_MODE_CONTRACT: return "contract";
	case SHADOW_MODE_MAP:      return "map";
	default:                  return "?";
	}
}

static const char *
actionName(ShadowPassAction action)
{
	switch(action){
	case SHADOW_ACTION_SKIP:         return "skip";
	case SHADOW_ACTION_CAPTURE_ONLY: return "capture";
	case SHADOW_ACTION_PROFILE:      return "profile";
	default:                        return "?";
	}
}

static const char *
receiptKindName(ShadowReceiptKind kind)
{
	switch(kind){
	case SHADOW_RCPT_INSTALL:      return "install";
	case SHADOW_RCPT_INSTALL_SKIP: return "install_skip";
	case SHADOW_RCPT_FAULT:        return "fault";
	case SHADOW_RCPT_APPLY:        return "apply";
	case SHADOW_RCPT_CAPTURE:      return "capture";
	case SHADOW_RCPT_RESTORE:      return "restore";
	case SHADOW_RCPT_RELEASE:      return "release";
	case SHADOW_RCPT_PROBE:        return "probe";
	case SHADOW_RCPT_SUMMARY:      return "summary";
	default:                      return "?";
	}
}

static int
contractActive(void)
{
	return s_mode == SHADOW_MODE_CONTRACT || s_mode == SHADOW_MODE_MAP;
}

// Defined with the composite-alpha policy below; one-shot boot probe.
static void shadowAlphaProbe(void);

// §3.1 resolution. Called by Configure and by the auto re-resolve path.
static ShadowMode
resolveMode(void)
{
	int m;

	s_autoProbeArmed = 0;

	if(s_cfg.mode >= 0){
		m = clampInt(s_cfg.mode, SHADOW_MODE_OFF, SHADOW_MODE_MAP);
	}else if(s_cfg.contractEnable >= 0){
		m = s_cfg.contractEnable ? SHADOW_MODE_CONTRACT : SHADOW_MODE_LEGACY;
	}else{
		// Preserves today's auto-enable semantics: the key is tri-state in
		// practice and a first-use probe decides.
		m = SHADOW_MODE_LEGACY;
		s_autoProbeArmed = 1;
		// TODO(hook) M3: arm ShadowContract_SetAutoEnable(true); the probe and
		// its session latch stay in the contract implementation until M3.
	}

	if(m == SHADOW_MODE_MAP){
		// M5: the sun-map scaffold exists (sunShadow.cpp). Map is no longer
		// clamped down; the map half is gated on mapEnable (INI
		// sunShadowEnable), so Map with the switch off is contract-only.
		if(!s_mapClampLogged){
			s_mapClampLogged = 1;
			Shadows_Receiptf(NULL,
				"[Shadow] mode 3 requested: Map = contract + sun-map scaffold (M5, mapEnable=%d)",
				s_cfg.mapEnable);
		}
	}
	return (ShadowMode)m;
}

// M5 Map policy: push the composed map switch into the sun-map module.
// mapEnable (INI sunShadowEnable, folded by the shadowStyle umbrella in
// Shadows_ConfigureFromIni) is THE master switch - refreshIni()'s own
// SunShadow_SetEnabled wiring reads the same Config field, so both writers
// agree after the fold. Never force-off here (that writer owns the off case
// for non-Map modes; today's independent-key semantics are preserved).
static void
shadowsApplyMapPolicy(void)
{
	SunShadow_SetEnabled(s_cfg.mapEnable != 0);
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void
Shadows_Init(void)
{
	if(s_inited)
		return;
	s_inited = 1;
	s_frameActive = 0;
	s_restartPending = 0;
	s_stats.mode = s_mode;
	// One-shot [ShadowAlpha] unit probe (exe formula evidence, see
	// shadowAlphaProbe above).
	shadowAlphaProbe();
	// M5: no facade-owned map resources - the sun-map targets live in
	// sunShadow.cpp (created lazily by SunShadow_Begin, released on device
	// reset by SunShadow_ReleaseResources); the map switch is applied by
	// shadowsApplyMapPolicy() from Configure/SetMode.
	Shadows_Log("init", "shadow module initialized, mode=%s(%d)", modeName(s_mode), (int)s_mode);
}

void
Shadows_Shutdown(void)
{
	ShadowConfig def =
	{
		-1, -1, 0, -1, -1, -1, -1, 1, 0, 1024, 60,
		0, 1.0f, 1.0f
	};

	if(!s_inited)
		return;
	s_frameActive = 0;
	s_cfg = def;
	s_mode = SHADOW_MODE_LEGACY;
	s_autoProbeArmed = 1;
	s_restartPending = 0;
	s_stats.mode = s_mode;
	s_inited = 0;
	// Hooks stay latched by design (§4): Shutdown never unpatches.
	// M5: release the composed map switch (targets are owned by sunShadow.cpp
	// and released on device reset; this only disarms the enable flag). The
	// default ShadowConfig above already carries mapEnable=0, so the policy
	// below writes SunShadow_SetEnabled(false) on the way out.
	shadowsApplyMapPolicy();
	Shadows_Log("shutdown", "shadow module shut down (hooks stay latched)");
}

void
Shadows_InstallHooks(void)
{
	if(s_hooksInstalled)
		return;
	s_hooksInstalled = 1;
	// Reserved M2/M3 seam; no caller today. The legacy decal/near-plane patches
	// are installed by Shadows_InstallLegacyFixes() (mode-gated on
	// Shadows_LegacyActive()) and the contract decal hooks / stencil trampoline
	// by ShadowContract_InstallHooks() (mode/key-gated, called from
	// installDeferredHooks() in main_hooks.cpp).
	// TODO(hook) M3: fold the contract hook install into this entry point so the
	// facade owns the whole install; each site must be byte-verified before
	// patching (shadowContract.h doctrine).
	Shadows_Log("hooks", "InstallHooks latched (reserved M2/M3 seam; no sites installed)");
}

// ---------------------------------------------------------------------------
// Frame bracket - policy and receipts only, no D3D calls
// ---------------------------------------------------------------------------

void
Shadows_FrameBegin(void)
{
	if(s_frameActive)
		return;	// self-healing: a second Begin without End is ignored
	s_frameActive = 1;
	s_stats.mode = s_mode;
	// TODO(hook) M3: latch the frame's pass policy (ProfileFor/ActionFor) here.
	// M5: no facade work for the sun map here - sunShadow.cpp caches its light
	// matrix per renderFrame internally (SunShadow_UpdateLightMatrix).
}

void
Shadows_FrameEnd(void)
{
	ShadowReceipt rcpt;

	if(!s_frameActive)
		return;	// self-healing: an unmatched End is a no-op
	s_frameActive = 0;
	s_stats.frames++;
	// TODO(hook) M3: release/restore per-frame shadow state here.
	// M5: the sun map is cleared on first bind per frame (SunShadow_Begin);
	// there is no per-frame teardown for the facade to do here.

	// Summary receipt is throttled by Shadows_Emit. It is suppressed in the
	// default Legacy mode so a default run adds no new receipt lines (M1
	// acceptance: A/B identical). Faults still surface below.
	if(s_mode == SHADOW_MODE_LEGACY && s_stats.faults == 0)
		return;

	memset(&rcpt, 0, sizeof(rcpt));
	rcpt.kind = SHADOW_RCPT_SUMMARY;
	rcpt.pass = SHADOW_PASS_COUNT;
	rcpt.mode = s_mode;
	rcpt.profile = SHADOW_PROFILE_NONE;
	rcpt.producer = "frame";
	rcpt.frame = s_stats.frames;
	rcpt.driftMask = s_stats.lastDriftMask;
	rcpt.faults = s_stats.faults;
	Shadows_Emit(&rcpt);
}

// ---------------------------------------------------------------------------
// Mode
// ---------------------------------------------------------------------------

ShadowMode
Shadows_Mode(void)
{
	return s_mode;
}

ShadowMode
Shadows_GetMode(void)
{
	return Shadows_Mode();
}

const char *
Shadows_ModeName(ShadowMode mode)
{
	return modeName(mode);
}

// Restart policy table (design §3.3):
//   - Off is the bisect floor: entering or leaving it re-installs or un-gates
//     the legacy patches, so it needs a restart.
//   - Map is live (M5): its resources are created on demand by the sun-map
//     scaffold (sunShadow.cpp), so no restart is needed for a Map edge.
//   - Legacy <-> Contract share the same installed hooks and only gate them,
//     so they are live.
int
Shadows_TransitionNeedsRestart(ShadowMode from, ShadowMode to)
{
	int f = (int)from;
	int t = (int)to;

	if(f == t)
		return 0;
	if(f < (int)SHADOW_MODE_OFF || f > (int)SHADOW_MODE_MAP ||
	   t < (int)SHADOW_MODE_OFF || t > (int)SHADOW_MODE_MAP)
		return 1;	// unknown mode: never claim it is live
	if(from == SHADOW_MODE_OFF || to == SHADOW_MODE_OFF)
		return 1;
	if(from == SHADOW_MODE_MAP || to == SHADOW_MODE_MAP)
		return !SHADOW_MAP_IMPLEMENTED;
	return 0;	// Legacy <-> Contract
}

int
Shadows_RestartPending(void)
{
	return s_restartPending;
}

// §3.3: modes are cumulative. Off <-> anything needs a restart; Legacy <->
// Contract is live. Map is live too (M5): the sun-map scaffold creates its
// resources on demand (sunShadow.cpp), so a Map edge only flips policy +
// enable flags. Hooks are never uninstalled here.
ShadowMode
Shadows_SetMode(ShadowMode mode)
{
	ShadowMode current = s_mode;
	ShadowMode target = mode;

	// §3.1 clamp: saturate the end that is exceeded.
	if((int)target < (int)SHADOW_MODE_OFF)
		target = SHADOW_MODE_OFF;
	else if((int)target >= (int)SHADOW_MODE_COUNT)
		target = SHADOW_MODE_MAP;

	if(target == current){
		s_restartPending = 0;
		return s_mode;
	}

	if(Shadows_TransitionNeedsRestart(current, target)){
		// The restart decision itself must live in main.cpp: this module has
		// no way to restart the game or re-run install. Report and stay put.
		s_restartPending = 1;
		Shadows_Receiptf(NULL, "[Shadow] mode %d -> %d requires restart; staying at %d",
			(int)current, (int)target, (int)current);
		return s_mode;
	}

	s_restartPending = 0;
	s_cfg.mode = (int)target;
	s_mode = target;
	// M5: a Map edge re-applies the composed map switch (sun map on/off).
	shadowsApplyMapPolicy();
	Shadows_Receiptf(NULL, "[Shadow] mode %d -> %d resolved=%d",
		(int)current, (int)target, (int)s_mode);
	return s_mode;
}

// ---------------------------------------------------------------------------
// Capability queries (mode -> behaviour; mapping documented in shadows.h)
// ---------------------------------------------------------------------------

int
Shadows_ContractActive(void)
{
	return contractActive();
}

int
Shadows_LegacyActive(void)
{
	return s_mode != SHADOW_MODE_OFF;
}

int
Shadows_InteriorSunActive(void)
{
	return s_mode != SHADOW_MODE_OFF;
}

// ---------------------------------------------------------------------------
// Config bridge (read-only view of the legacy key; see shadows.h)
// ---------------------------------------------------------------------------

int
Shadows_ConfigContractEnable(void)
{
	if(!config)
		return -1;
	return config->shadowContractEnable ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Pass policy
// ---------------------------------------------------------------------------

// The pass -> profile mapping the hooks consume. Profile rows stay owned by
// statecontract.cpp; this module only maps a pass to an existing row.
StateProfile
Shadows_ProfileFor(ShadowPass pass)
{
	if((int)pass < 0 || pass >= SHADOW_PASS_COUNT)
		return SHADOW_PROFILE_NONE;

	switch(pass){
	case SHADOW_PASS_STATIC_DECAL:
	case SHADOW_PASS_STORED_DECAL:
		if(contractActive())
			return SP_ShadowDecal;
		break;

	case SHADOW_PASS_STENCIL_VOLUME:
		if(contractActive() && s_cfg.volumeProfiled)
			return SP_ShadowVolume;
		break;

	case SHADOW_PASS_SUN_CAST:
	case SHADOW_PASS_SUN_COMPOSITE:
		// M5: no StateProfile row for the sun passes yet (statecontract.cpp
		// owns the rows); the sun-map scaffold keeps its own raw save/restore
		// (sunShadow.cpp), so the policy reports NONE on purpose.
		break;
	}
	return SHADOW_PROFILE_NONE;
}

ShadowPassAction
Shadows_ActionFor(ShadowPass pass)
{
	if((int)pass < 0 || pass >= SHADOW_PASS_COUNT)
		return SHADOW_ACTION_SKIP;

	switch(pass){
	case SHADOW_PASS_STATIC_DECAL:
	case SHADOW_PASS_STORED_DECAL:
		return contractActive() ? SHADOW_ACTION_PROFILE : SHADOW_ACTION_SKIP;

	case SHADOW_PASS_STENCIL_VOLUME:
		if(!contractActive())
			return SHADOW_ACTION_SKIP;
		// Capture/restore is always allowed under Contract; the profile is an
		// explicit separate lever (§9.2).
		return s_cfg.volumeProfiled ? SHADOW_ACTION_PROFILE : SHADOW_ACTION_CAPTURE_ONLY;

	case SHADOW_PASS_SUN_CAST:
	case SHADOW_PASS_SUN_COMPOSITE:
		// M5: the sun passes are policy-visible in Map mode with the map
		// switch on (receipts/spans only - the scaffold gates itself on
		// SunShadow_Enabled() and has no contract profile row).
		if(s_mode == SHADOW_MODE_MAP && s_cfg.mapEnable)
			return SHADOW_ACTION_PROFILE;
		break;
	}
	return SHADOW_ACTION_SKIP;
}

const char *
Shadows_PassName(ShadowPass pass)
{
	switch(pass){
	case SHADOW_PASS_STATIC_DECAL:   return "static_decal";
	case SHADOW_PASS_STORED_DECAL:   return "stored_decal";
	case SHADOW_PASS_STENCIL_VOLUME: return "stencil_volume";
	case SHADOW_PASS_SUN_CAST:       return "sun_cast";
	case SHADOW_PASS_SUN_COMPOSITE:  return "sun_composite";
	default:                        return "?";
	}
}

// ---------------------------------------------------------------------------
// Stored-decal quality policy (V-model opacity)
// ---------------------------------------------------------------------------
// Pure math: no device, no caller state, no receipts. The formula and its
// sources are documented in shadows.h; the constants below are GTA V's own
// (cascadeshadows_receiving.fxh:615-642 via docs/reports/rage-source-shadows.md
// §1.5). The contract composite (ShadowContract_CompositeDecalColor in
// shadowContract.cpp) is the live consumer; this module only owns the policy.

#define SHADOW_DECAL_DEFAULT_DARKNESS 50	// shadowDarkness default (0..100)
#define SHADOW_DECAL_EDGE_SCALE       15.0f
#define SHADOW_DECAL_EDGE_BIAS        0.42f

// The existing [Shadows] shadowDarkness key, or the game's 50 default when
// Config is not available yet. This is the one place the policy reads it.
int
Shadows_ShadowDarkness(void)
{
	if(!config)
		return SHADOW_DECAL_DEFAULT_DARKNESS;
	return clampInt(config->shadowDarkness, 0, 100);
}

// V fade over [0.5*range, range]: 1 near, 0 at the far edge. A non-positive
// (or NaN) window has nothing to fade against, so the decal keeps full
// strength instead of dividing by zero.
float
Shadows_DecalDistanceFade(float distance, float shadowDistance)
{
	float fadeStart;

	if(!(shadowDistance > 0.0f))
		return 1.0f;
	fadeStart = 0.5f * shadowDistance;
	if(!(distance > fadeStart))
		return 1.0f;	// also catches NaN: no usable distance
	if(distance >= shadowDistance)
		return 0.0f;
	return (shadowDistance - distance) / (shadowDistance - fadeStart);
}

// V's irregular last-cascade fade, normalised position in the [-0.5,0.5]
// cascade box: 0 in the interior (full shadow), 1 at the rim (fully lit).
float
Shadows_DecalEdgeFade(float nx, float ny)
{
	float ax = nx < 0.0f ? -nx : nx;
	float ay = ny < 0.0f ? -ny : ny;
	float m = ax > ay ? ax : ay;

	return clampf(m * SHADOW_DECAL_EDGE_SCALE -
	              SHADOW_DECAL_EDGE_BIAS * SHADOW_DECAL_EDGE_SCALE,
	              0.0f, 1.0f);
}

// Composed per-decal opacity (1 = invisible, 0 = fully black). The distance
// fade drives it toward 1 (lit), the irregular fade adds back toward lit at
// the rim, and the darkness clamp keeps it inside [1 - shadowDarkness/100, 1].
float
Shadows_DecalOpacity(float sourceAlpha, float distance, float shadowDistance,
                     float nx, float ny)
{
	float opacity = 1.0f - clampf(sourceAlpha, 0.0f, 1.0f);
	float fade = Shadows_DecalDistanceFade(distance, shadowDistance);
	float edge = Shadows_DecalEdgeFade(nx, ny);
	float floorOpacity = 1.0f - (float)Shadows_ShadowDarkness() / 100.0f;

	opacity = 1.0f - (1.0f - opacity) * fade;
	opacity = opacity + (1.0f - opacity) * edge;
	return clampf(opacity, floorOpacity, 1.0f);
}

// The composite draws a black source with SRCALPHA/INVSRCALPHA, so the D3D
// source alpha is the darkening amount: 1 - opacity.
float
Shadows_DecalDrawAlpha(float opacity)
{
	return 1.0f - clampf(opacity, 0.0f, 1.0f);
}

// Per-decal record: store this with the decal instead of a constant alpha.
ShadowDecalOpacity
Shadows_MakeDecalOpacity(float sourceAlpha, float distance, float shadowDistance,
                         float nx, float ny)
{
	ShadowDecalOpacity rec;

	rec.opacity = Shadows_DecalOpacity(sourceAlpha, distance, shadowDistance, nx, ny);
	rec.distance = distance;
	rec.nx = nx;
	rec.ny = ny;
	return rec;
}

// ---------------------------------------------------------------------------
// Executable-matching composite alpha (M2 legacy ownership)
// ---------------------------------------------------------------------------
// Mirror of the game's composite alpha at 0x711642-0x71165B:
//   movzx edx, byte [esp+3]        ; crgba alpha (0x32 = 50 at 0x71162B)
//   mov ecx, dword [0xB7C4E8]      ; CTimeCycle shadow strength
//   imul ecx, edx
//   sar ecx, 8
//   mov byte [esp+3], cl           ; a = (crgba * strength) >> 8
// Reading the dword (not a word) matches the exe instruction; the result byte
// is (product >> 8) & 0xFF, which the imul/sar pair computes mod 2^32.
// 0xB7C4E8 is the game's CTimeCycle::m_CurrentColours.m_nShadowStrength
// (gta.h CColourSet::shadowStrength); no caller or D3D state is involved.
static unsigned int
shadowStrengthRaw(void)
{
	return *(const unsigned int*)0xB7C4E8;
}

static unsigned char
alphaForDrawScaled(unsigned char crgba, unsigned int strength)
{
	return (unsigned char)(((unsigned int)crgba * strength) >> 8);
}

unsigned char
Shadows_AlphaForDraw(unsigned char crgba)
{
	return alphaForDrawScaled(crgba, shadowStrengthRaw());
}

// One-shot boot receipt for the alpha formula. Inputs 0x32, 0xFF, 0x00 are
// probed against the live strength and against strength 0x100 (identity), so
// the unit results 0x32, 0xFF, 0x00 prove the scaling even when the timecycle
// strength is still zero at boot.
static void
shadowAlphaProbe(void)
{
	const unsigned int strength = shadowStrengthRaw();

	Shadows_Receiptf(NULL,
		"[ShadowAlpha] formula=(crgba*strength[0xB7C4E8])>>8 strength=0x%X "
		"live: 0x32->0x%02X 0xFF->0x%02X 0x00->0x%02X | "
		"unit(str=0x100): 0x32->0x%02X 0xFF->0x%02X 0x00->0x%02X",
		strength,
		Shadows_AlphaForDraw(0x32), Shadows_AlphaForDraw(0xFF), Shadows_AlphaForDraw(0x00),
		alphaForDrawScaled(0x32, 0x100), alphaForDrawScaled(0xFF, 0x100),
		alphaForDrawScaled(0x00, 0x100));
}

// ---------------------------------------------------------------------------
// Config and feature setters
// ---------------------------------------------------------------------------

void
Shadows_Configure(const ShadowConfig *cfg)
{
	ShadowMode before;

	if(!cfg)
		return;

	s_cfg.mode = clampInt(cfg->mode, -1, SHADOW_MODE_MAP);
	s_cfg.contractEnable = clampInt(cfg->contractEnable, -1, 1);
	s_cfg.volumeProfiled = cfg->volumeProfiled ? 1 : 0;
	s_cfg.decalBiasMode = clampInt(cfg->decalBiasMode, -1, 2);
	s_cfg.nearPlaneMode = clampInt(cfg->nearPlaneMode, -1, 1);
	s_cfg.pedShadows = clampInt(cfg->pedShadows, -1, 1);
	s_cfg.stencilShadows = clampInt(cfg->stencilShadows, -1, 1);
	s_cfg.interiorSun = cfg->interiorSun ? 1 : 0;
	s_cfg.mapEnable = cfg->mapEnable ? 1 : 0;
	s_cfg.mapResolution = (cfg->mapResolution >= 1536) ? 2048 : 1024;
	s_cfg.mapBoxHalfExtent = (cfg->mapBoxHalfExtent > 0) ? cfg->mapBoxHalfExtent : 60;
	s_cfg.biasModel = clampInt(cfg->biasModel, 0, 1);
	s_cfg.biasLift = (cfg->biasLift != cfg->biasLift) ? 1.0f : clampf(cfg->biasLift, 0.5f, 2.0f);
	s_cfg.biasSlope = (cfg->biasSlope != cfg->biasSlope) ? 1.0f : clampf(cfg->biasSlope, 0.0f, 4.0f);

	before = s_mode;
	s_mode = resolveMode();
	// M5: push the composed map switch (mapEnable) into the sun-map module so
	// a mid-session re-configure cannot leave the scaffold on a stale switch.
	shadowsApplyMapPolicy();
	// The legacy contractEnable key is an alias of the resolved mode (M4):
	// with an explicit mode it can no longer disagree with it. mode == -1
	// keeps the raw tri-state (-1 absent, 0/1 explicit) because that is the
	// resolver's input.
	if(s_cfg.mode >= 0)
		s_cfg.contractEnable = contractActive() ? 1 : 0;
	s_restartPending = 0;
	s_stats.mode = s_mode;
	if(s_mode != before){
		// Startup applies the INI mode directly: there is no installed state
		// to restart yet. A transition the live policy table calls restart-only
		// is still worth one receipt so a mid-session reload is not silent.
		if(Shadows_TransitionNeedsRestart(before, s_mode) && !s_restartLogged){
			s_restartLogged = 1;
			Shadows_Log("mode", "mode %d -> %d is restart-only; applied at startup anyway",
				(int)before, (int)s_mode);
		}
		Shadows_Receiptf(NULL, "[Shadow] mode %d -> %d resolved=%d",
			(int)before, (int)s_mode, (int)s_mode);
	}
	// The INI parse/persist and the debug-menu rows stay in main_config.cpp /
	// menu_settings.cpp: they edit Config directly, main_config.cpp folds the
	// old INI keys into Config before this function sees it, and
	// Shadows_GetField/SetField remain the facade bridge (no menu row calls
	// them yet).
}

// INI -> ShadowConfig bridge. Only the fields ShadowConfig models are copied;
// the render levers with no facade field yet (filter quality, darkness, blend
// mode, decal pass, static toggle) stay owned by their existing consumers.
void
Shadows_ConfigureFromIni(const Config *c)
{
	ShadowConfig sc;

	if(!c){
		Shadows_Log("ini", "no Config available; keeping mode=%d (%s)",
			(int)s_mode, modeName(s_mode));
		return;
	}

	// §3.1 clamp: shadowMode is 0..3 (Off/Legacy/Contract/Map); Map is the M5
	// scaffold (contract + sun map, gated on mapEnable below).
	sc.mode             = clampInt(c->shadowMode, SHADOW_MODE_OFF, SHADOW_MODE_MAP);
	sc.contractEnable   = c->shadowContractEnable ? 1 : 0;
	sc.volumeProfiled   = c->shadowStencilVolumes ? 1 : 0;
	sc.decalBiasMode    = -1;	// follow fixShadows
	sc.nearPlaneMode    = -1;	// follow fixShadows
	sc.pedShadows       = clampInt(c->shadowPed, -1, 1);
	sc.stencilShadows   = clampInt(c->shadowVehicle, -1, 1);
	sc.interiorSun      = 1;
	// M5: sunShadowEnable IS the Map master switch (was hard 0 while the map
	// was a stub). refreshIni() pushes the same field into SunShadow_SetEnabled,
	// so both writers agree after the fold below.
	sc.mapEnable        = c->sunShadowEnable ? 1 : 0;
	sc.mapResolution    = 1024;
	sc.mapBoxHalfExtent = 60;
	sc.biasModel        = c->shadowBiasModel ? 1 : 0;
	sc.biasLift         = c->shadowBiasLift;
	sc.biasSlope        = c->shadowBiasSlope;

	// ---- shadowStyle umbrella fold (docs/reports/shadow-system-mcla-rage.md §3) ----
	// An EXPLICIT modern-class style composes into the existing levers BEFORE
	// the mapping above re-reads them, so every existing consumer (this
	// mapping, refreshIni's SunShadow wiring, the menu display, the INI save)
	// sees one consistent value. Rules:
	//   * legacyFaithful floor (st.legacy) never lets the modern fold fire;
	//   * shadowStyle=0 (auto) is report-only and never folds anything;
	//   * shadowStyle=1 forces the legacy levers (explicit opt-out);
	//   * shadowStyle>=2 (modern/mcla/gtaiv/gtav) resolves Map + map on +
	//     bias model on (the best-of stack; preset table in the report §3).
	{
		ShadowStack st;
		ShadowSys_Resolve(&st, c);
		if(st.explicitStyle && !st.legacy && st.style >= SHADOW_STYLE_MODERN
		   && config){
			config->shadowMode    = SHADOW_MODE_MAP;
			config->sunShadowEnable = 1;
			config->shadowBiasModel = 1;
			sc.mode      = SHADOW_MODE_MAP;
			sc.mapEnable = 1;
			sc.biasModel = 1;
		}else if(c->shadowStyle == SHADOW_STYLE_LEGACY && config){
			config->shadowMode      = SHADOW_MODE_LEGACY;
			config->sunShadowEnable = 0;
			sc.mode      = SHADOW_MODE_LEGACY;
			sc.mapEnable = 0;
		}
		// Technique forwards (pure setters, no device work while off):
		// PCF quality tier -> sun-map composite; cluster tier -> forwardplus.
		SunShadow_SetQuality(st.pcfQuality);
		ForwardPlus_SetShadowTier(st.clusterShadowTier);
		ShadowSys_Receipt(&st, "ini");
		// Vanilla-parity proof (shadow-shading-parity.md): pinned shadow
		// alpha + exe composite-alpha clamp state + bias/pin state, one
		// throttled line. Runs for EVERY style including auto/legacy so the
		// default profile is provable without a style key.
		ShadowSys_ParityReceipt(&st, "ini");
	}

	Shadows_Configure(&sc);
}

int
Shadows_GetField(ShadowField field)
{
	switch(field){
	case SHADOW_FIELD_MODE:                return (int)s_mode;
	// Legacy alias: the effective value of the resolved mode, not the raw key
	// copy. With mode explicit the two cannot disagree (M4).
	case SHADOW_FIELD_CONTRACT_ENABLE:     return contractActive() ? 1 : 0;
	case SHADOW_FIELD_VOLUME_PROFILED:     return s_cfg.volumeProfiled;
	case SHADOW_FIELD_DECAL_BIAS_MODE:     return s_cfg.decalBiasMode;
	case SHADOW_FIELD_NEAR_PLANE_MODE:     return s_cfg.nearPlaneMode;
	case SHADOW_FIELD_PED_SHADOWS:         return s_cfg.pedShadows;
	case SHADOW_FIELD_STENCIL_SHADOWS:     return s_cfg.stencilShadows;
	case SHADOW_FIELD_INTERIOR_SUN:        return s_cfg.interiorSun;
	case SHADOW_FIELD_MAP_ENABLE:          return s_cfg.mapEnable;
	case SHADOW_FIELD_MAP_RESOLUTION:      return s_cfg.mapResolution;
	case SHADOW_FIELD_MAP_BOX_HALF_EXTENT: return s_cfg.mapBoxHalfExtent;
	default:                              return 0;
	}
}

int
Shadows_SetField(ShadowField field, int value)
{
	switch(field){
	case SHADOW_FIELD_MODE:
		if(value < 0){
			// Re-resolve from contractEnable, but keep Off's restart rule:
			// SetMode refuses a restart-only change and records it.
			ShadowMode want;
			const int prevMode = s_cfg.mode;
			s_cfg.mode = -1;
			want = resolveMode();
			if(want == s_mode){
				// Resolved to where we already are: stay auto.
				return (int)s_mode;
			}
			if(Shadows_SetMode(want) == want){
				s_cfg.mode = -1;	// applied from auto: stay auto
			}else{
				// Refused (restart-only): keep the previous request so the
				// stored config still describes the mode in effect.
				s_cfg.mode = prevMode;
			}
			return (int)s_mode;
		}
		return (int)Shadows_SetMode((ShadowMode)value);

	case SHADOW_FIELD_CONTRACT_ENABLE:
		if(value < 0){
			// -1 = back to auto: drop the explicit mode so the legacy key
			// tri-state resolves again (the probe may then decide).
			s_cfg.contractEnable = -1;
			s_cfg.mode = -1;
			return (int)Shadows_SetMode(resolveMode());
		}
		Shadows_SetContractEnabled(value);
		return contractActive() ? 1 : 0;

	case SHADOW_FIELD_VOLUME_PROFILED:
		s_cfg.volumeProfiled = value ? 1 : 0;
		break;
	case SHADOW_FIELD_DECAL_BIAS_MODE:
		s_cfg.decalBiasMode = clampInt(value, -1, 2);
		break;
	case SHADOW_FIELD_NEAR_PLANE_MODE:
		s_cfg.nearPlaneMode = clampInt(value, -1, 1);
		break;
	case SHADOW_FIELD_PED_SHADOWS:
		s_cfg.pedShadows = clampInt(value, -1, 1);
		break;
	case SHADOW_FIELD_STENCIL_SHADOWS:
		s_cfg.stencilShadows = clampInt(value, -1, 1);
		break;
	case SHADOW_FIELD_INTERIOR_SUN:
		s_cfg.interiorSun = value ? 1 : 0;
		break;
	case SHADOW_FIELD_MAP_ENABLE:
		s_cfg.mapEnable = value ? 1 : 0;
		// M5: the map targets are created lazily by sunShadow.cpp; this just
		// re-applies the composed switch.
		shadowsApplyMapPolicy();
		break;
	case SHADOW_FIELD_MAP_RESOLUTION:
		s_cfg.mapResolution = (value >= 1536) ? 2048 : 1024;
		break;
	case SHADOW_FIELD_MAP_BOX_HALF_EXTENT:
		s_cfg.mapBoxHalfExtent = (value > 0) ? value : 60;
		break;
	default:
		return 0;
	}
	return Shadows_GetField(field);
}

void
Shadows_SetContractEnabled(int on)
{
	ShadowMode want;

	on = on ? 1 : 0;
	want = on ? SHADOW_MODE_CONTRACT : SHADOW_MODE_LEGACY;
	// Runtime toggle maps to the Legacy <-> Contract edge (§3.3). If the
	// current mode is Off the transition needs a restart and is refused.
	if(Shadows_SetMode(want) == want)
		s_cfg.contractEnable = on;
}

void
Shadows_SetVolumeProfiled(int on)
{
	s_cfg.volumeProfiled = on ? 1 : 0;
}

void
Shadows_SetDecalBiasMode(int mode)
{
	s_cfg.decalBiasMode = clampInt(mode, -1, 2);
}

void
Shadows_SetNearPlaneMode(int mode)
{
	s_cfg.nearPlaneMode = clampInt(mode, -1, 1);
}

void
Shadows_SetPedShadows(int mode)
{
	s_cfg.pedShadows = clampInt(mode, -1, 1);
}

void
Shadows_SetStencilShadows(int mode)
{
	s_cfg.stencilShadows = clampInt(mode, -1, 1);
}

void
Shadows_SetInteriorSun(int on)
{
	s_cfg.interiorSun = on ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Queries for main.cpp game callbacks
// ---------------------------------------------------------------------------

int
Shadows_PedQuality(void)
{
	return s_cfg.pedShadows;
}

int
Shadows_StencilQuality(void)
{
	return s_cfg.stencilShadows;
}

// ---------------------------------------------------------------------------
// Receipts
// ---------------------------------------------------------------------------

// The one receipt writer of the shadow lane (M4, design §7). The text is the
// caller's: this is a funnel, not a reformat, so every existing tag string
// ([Shadow], [ShadowContract], [SV-*], [HookChain], [Shadows/<tag>]) keeps
// matching the runbook greps. Throttling is opt-in per tag; a caller with its
// own one-shot/bounded gate passes NULL and does not double-gate.
void
Shadows_Receiptf(const char *throttleTag, const char *fmt, ...)
{
	char buf[1024];
	va_list args;

	if(!fmt)
		return;
	if(throttleTag && !dbglog_throttle(throttleTag))
		return;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	buf[sizeof(buf) - 1] = '\0';

	dbglog("%s", buf);
}

void
Shadows_Emit(const ShadowReceipt *rcpt)
{
	char tag[32];
	const char *profileName;

	if(!rcpt)
		return;

	s_lastReceipt = *rcpt;
	s_hasReceipt = 1;
	s_stats.faults |= rcpt->faults;
	s_stats.lastDriftMask = rcpt->driftMask;
	s_stats.mode = s_mode;
	// spans[] is fed by the pass hooks (Shadows_NoteSpan), not here: a receipt
	// may cover several spans and is throttled.

	snprintf(tag, sizeof(tag), "shadow_rcpt_%d", (int)rcpt->kind);
	tag[sizeof(tag) - 1] = '\0';

	if(rcpt->profile == SHADOW_PROFILE_NONE ||
	   (int)rcpt->profile < 0 || rcpt->profile >= SP_COUNT)
		profileName = "none";
	else
		profileName = stateProfileName(rcpt->profile);

	if(rcpt->kind == SHADOW_RCPT_SUMMARY){
		Shadows_Receiptf(tag, "[Shadow] stats frames=%u mode=%s resolved=%d faults=0x%x drift=0x%x",
			s_stats.frames, modeName(rcpt->mode), (int)s_mode,
			s_stats.faults, s_stats.lastDriftMask);
		return;
	}

	Shadows_Receiptf(tag, "[Shadow] %s pass=%s action=%s mode=%s profile=%s producer=%s applied=%d drift=0x%x frame=%u faults=0x%x",
		receiptKindName(rcpt->kind),
		Shadows_PassName(rcpt->pass),
		actionName(Shadows_ActionFor(rcpt->pass)),
		modeName(rcpt->mode),
		profileName,
		rcpt->producer ? rcpt->producer : "-",
		rcpt->applied,
		rcpt->driftMask,
		rcpt->frame,
		rcpt->faults);
}

int
Shadows_LastReceipt(ShadowReceipt *out)
{
	if(!out || !s_hasReceipt)
		return 0;
	*out = s_lastReceipt;
	return 1;
}

void
Shadows_GetStats(ShadowStats *out)
{
	if(!out)
		return;
	*out = s_stats;
	out->mode = s_mode;
}

void
Shadows_NoteSpan(ShadowPass pass)
{
	if((int)pass < 0 || pass >= SHADOW_PASS_COUNT)
		return;
	s_stats.spans[pass]++;
	s_stats.mode = s_mode;
}

void
Shadows_NoteDrift(unsigned int driftMask)
{
	s_stats.lastDriftMask = driftMask;
	s_stats.mode = s_mode;
}

void
Shadows_NoteFault(int fault)
{
	s_stats.faults |= (unsigned int)fault;
}

void
Shadows_Fault(int fault, const char *where)
{
	unsigned int bits = (unsigned int)fault;
	unsigned int fresh;

	if(bits == 0)
		return;

	s_stats.faults |= bits;
	fresh = bits & ~s_faultLogged;
	if(fresh == 0)
		return;	// one shot per kind (§7)
	s_faultLogged |= fresh;
	Shadows_Receiptf(NULL, "[Shadow] fault new=0x%x total=0x%x where=%s",
		fresh, s_stats.faults, where ? where : "-");
}

// Retained from the SD-F1 skeleton: one free-form line through the receipt path.
void
Shadows_Log(const char *tag, const char *fmt, ...)
{
	char buf[512];
	va_list args;

	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	buf[sizeof(buf) - 1] = '\0';

	Shadows_Receiptf(NULL, "[Shadows/%s] %s", tag ? tag : "?", buf);
}

// ---------------------------------------------------------------------------
// Runtime bias model (docs/reports/shadow-bias-model.md §3)
// ---------------------------------------------------------------------------
// Default-off gate: when shadowBiasModel=0 these helpers report enabled=0 and
// no caller writes anything. When on, one scalar set feeds both the legacy
// 13-site float (g_shadowZOffset) and the contract spans' hardware bias
// (D3DRS_DEPTHBIAS / D3DRS_SLOPESCALEDEPTHBIAS):
//   z         = clamp(|sun.z| / |sun|, 1e-3, 1)       (len2 < 1e-8: z=0.7071)
//   slope     = clamp(sqrt(1 - z*z) / z, 0.5, 4.0)
//   prec      = (D16 depth-stencil) ? 256.0 : 1.0
//   lift      = 0.06 * slope * prec * shadowBiasLift   -> g_shadowZOffset
//   nearMult  = 2.0 * prec                               -> 0x8CD4F0
//   depthBiasLSB = 2.0 * slope * prec * shadowBiasLift   -> D3DRS_DEPTHBIAS
//   slopeBias    = 1.0 * slope * shadowBiasSlope         -> D3DRS_SLOPESCALEDEPTHBIAS
int
Shadows_BiasModelEnabled(void)
{
	return s_cfg.biasModel ? 1 : 0;
}

void
Shadows_ComputeBias(ShadowBiasValues *out)
{
	float sx = 0.0f, sy = 0.0f, sz = 0.0f;
	float len2;
	float z;
	float slope;
	float prec = 1.0f;
	int d16 = 0;
	float nearPlane = 0.0f, farPlane = 0.0f;
	IDirect3DDevice9 *dev;

	if(!out)
		return;
	memset(out, 0, sizeof(*out));
	out->enabled = s_cfg.biasModel ? 1 : 0;
	out->model = out->enabled;

	// Elevation term (same math as the legacy mode-2 path, including the
	// interior kVerticalSun override that clamps slope to 0.5).
	GetSunDirection(sx, sy, sz);
	len2 = sx*sx + sy*sy + sz*sz;
	if(!(len2 >= 1e-8f)){
		z = 0.7071f;	// guard len2 < 1e-8 (and NaN)
	}else{
		z = fabsf(sz) / sqrtf(len2);
		if(z > 1.0f) z = 1.0f;
		if(z < 1e-3f) z = 1e-3f;
	}
	slope = sqrtf(1.0f - z*z) / z;
	if(!(slope >= 0.5f)) slope = 0.5f;
	if(slope > 4.0f) slope = 4.0f;
	out->slope = slope;

	// Depth precision: D16 is 256x coarser than the D24S8 LSB (2^-24).
	dev = d3d9device;
	if(dev){
		IDirect3DSurface9 *ds = NULL;
		if(SUCCEEDED(dev->GetDepthStencilSurface(&ds)) && ds){
			D3DSURFACE_DESC desc;
			if(SUCCEEDED(ds->GetDesc(&desc))){
				if(desc.Format == D3DFMT_D16 || desc.Format == D3DFMT_D16_LOCKABLE
				   || desc.Format == D3DFMT_D15S1){
					prec = 256.0f;
					d16 = 1;
				}
			}
			ds->Release();
		}
	}
	out->prec = prec;
	out->d16 = d16;

	// Active camera near/far at 0xC1703C (near [cam+0x80], far [cam+0x84]);
	// receipt only, so both stay 0 when the pointer is not readable.
	if(SafeReadableSpan(0xC1703C, 4)){
		const DWORD cam = *(const DWORD*)0xC1703C;
		if(cam && SafeReadableSpan(cam + 0x80, 8)){
			nearPlane = *(const float*)(cam + 0x80);
			farPlane = *(const float*)(cam + 0x84);
		}
	}
	out->nearPlane = nearPlane;
	out->farPlane = farPlane;

	out->lift = 0.06f * slope * prec * s_cfg.biasLift;
	out->nearMult = 2.0f * prec;
	out->depthBiasLSB = 2.0f * slope * prec * s_cfg.biasLift;
	out->slopeBias = 1.0f * slope * s_cfg.biasSlope;
}

// Bounded receipt: first 8 distinct value sets (on-change), shared by every
// span so the legacy and contract paths cannot flood the log.
static int s_biasReceiptCount = 0;
static char s_biasReceiptLast[128] = "";
static int s_biasAppliedInit = 0;
static char s_biasAppliedLast[128] = "";

static void
biasReceiptKey(char *buf, size_t n, const char *span, const ShadowBiasValues *v)
{
	snprintf(buf, n, "%s|%d|%.5f|%.4f|%.4f|%.4f|%.4f|%.4f|%.4f",
		span ? span : "-", v->model, v->slope, v->prec, v->lift,
		v->nearMult, v->depthBiasLSB, v->slopeBias, v->nearPlane);
}

void
Shadows_BiasReceipt(const char *span, const ShadowBiasValues *v)
{
	char key[128];

	if(!v || !v->enabled)
		return;
	biasReceiptKey(key, sizeof(key), span, v);
	if(s_biasReceiptCount >= 8)
		return;
	if(strcmp(key, s_biasReceiptLast) == 0)
		return;
	strncpy(s_biasReceiptLast, key, sizeof(s_biasReceiptLast) - 1);
	s_biasReceiptLast[sizeof(s_biasReceiptLast) - 1] = '\0';
	s_biasReceiptCount++;
	Shadows_Receiptf(NULL,
		"[ShadowBias] span=%s model=%d lift=%.4f slope=%.3f prec=%.1f "
		"zoff=%.4f nearmult=%.1f hwbias=%.4f slopescale=%.4f near=%.2f far=%.1f",
		span ? span : "-", v->model, v->lift, v->slope, v->prec,
		v->lift, v->nearMult, v->depthBiasLSB, v->slopeBias,
		v->nearPlane, v->farPlane);
}

void
Shadows_BiasAppliedReceipt(const char *span, const ShadowBiasValues *v)
{
	char key[128];

	if(!v || !v->enabled)
		return;
	biasReceiptKey(key, sizeof(key), span, v);
	if(s_biasAppliedInit && strcmp(key, s_biasAppliedLast) == 0)
		return;
	strncpy(s_biasAppliedLast, key, sizeof(s_biasAppliedLast) - 1);
	s_biasAppliedLast[sizeof(s_biasAppliedLast) - 1] = '\0';
	s_biasAppliedInit = 1;
	Shadows_Receiptf("shadowbias_applied",
		"[ShadowBias] applied span=%s model=%d lift=%.4f zoff=%.4f nearmult=%.1f "
		"hwbias=%.4f slopescale=%.4f",
		span ? span : "-", v->model, v->lift, v->lift, v->nearMult,
		v->depthBiasLSB, v->slopeBias);
}

// ---------------------------------------------------------------------------
// Legacy ownership (M2): decal z-offset / near-plane fixes moved from
// main_hooks.cpp (InjectDelayedPatches). Every patched address, operand and
// byte-verify is unchanged; the call site in main_hooks.cpp stays at the old
// inline position.
// ---------------------------------------------------------------------------

// ---- Shadow decal z-offset (dynamic mode) ----
// The 13 patched sites are `fadd dword ptr [0x859934]` inside the per-vertex
// loops of CShadows::RenderStaticShadows (0x708300) and
// CShadows::RenderStoredShadows (0x70A960). Verified in gta_sa.exe v1.0 US:
// 0x709BF4 is followed by `jl 0x709ADE` and 0x709C91 by `jne 0x709C50`, i.e.
// the operand is re-read for every vertex. Redirecting the operand (disp32)
// to this float therefore makes the bias writable at runtime.
static float g_shadowZOffset = 0.06f;

// 0x707F40 (no args, no meaningful return) runs immediately before both
// render calls in each shadow pass; it is called from 0x53DDD6 (mirror pass)
// and 0x53E0BE (main pass). Intercepting both call sites refreshes the bias
// once per pass, before any of the 13 sites execute.
static void (*s_origShadowBeginA)();	// 0x53DDD6 (mirror pass) - per-site continuation
static void (*s_origShadowBeginB)();	// 0x53E0BE (main pass) - a shared pointer would be overwritten by the 2nd InterceptCall
static void UpdateDynamicShadowBias(void)
{
	// Model gate first: shadowBiasModel=0 returns to the exact legacy paths
	// below (no new computation, no new writes, no new receipts).
	if(s_cfg.biasModel){
		ShadowBiasValues v;
		Shadows_ComputeBias(&v);
		g_shadowZOffset = v.lift;
		Shadows_BiasReceipt("decal", &v);
		Shadows_BiasAppliedReceipt("decal", &v);
		return;
	}
	// Slope-scaled bias. With the sun at zenith angle theta the projected
	// decal stretches by tan(theta), and so does the depth error the z-offset
	// compensates. cos(theta) is the vertical component of the (unit) vector
	// to the sun, so slope = sqrt(1-cos^2)/cos. 0.06 is the PC constant and a
	// 45-degree sun (slope 1) reproduces it exactly; clamped so overhead
	// shadows keep a minimum offset and grazing ones cannot detach.
	float sx, sy, sz;
	GetSunDirection(sx, sy, sz);
	float len2 = sx*sx + sy*sy + sz*sz;
	if(len2 < 1e-8f){
		g_shadowZOffset = 0.06f;
		return;
	}
	float z = fabsf(sz) / sqrtf(len2);
	if(z > 1.0f) z = 1.0f;
	if(z < 1e-3f) z = 1e-3f;
	float slope = sqrtf(1.0f - z*z) / z;
	if(slope < 0.5f) slope = 0.5f;
	if(slope > 4.0f) slope = 4.0f;
	g_shadowZOffset = 0.06f * slope;
}
static void ShadowBeginA_hook(void)
{
	if(s_origShadowBeginA)
		s_origShadowBeginA();
	else if(dbglog_first("shadowBeginA_orig_null"))
		dbglog("[ShadowFix] ShadowBeginA_hook: orig pointer NULL - skipped");
	UpdateDynamicShadowBias();
}
static void ShadowBeginB_hook(void)
{
	if(s_origShadowBeginB)
		s_origShadowBeginB();
	else if(dbglog_first("shadowBeginB_orig_null"))
		dbglog("[ShadowFix] ShadowBeginB_hook: orig pointer NULL - skipped");
	UpdateDynamicShadowBias();
}

void
Shadows_InstallLegacyFixes(void)
{
	static int s_legacyFixesInstalled = 0;
	if(s_legacyFixesInstalled)
		return;
	s_legacyFixesInstalled = 1;
	if(!Shadows_LegacyActive())
		return;

	// ---- Shadow constants: two independently controllable halves ----
	// fixShadows used to drive both. -1 follows it, so an old INI reproduces
	// the pre-split behaviour exactly; 0/1 are explicit. Decal mode 2 is the
	// dynamic slope-scaled offset (see UpdateDynamicShadowBias above).
	const int shadowDecalMode = fixShadowDecalBias < 0 ? (fixShadows ? 1 : 0) : fixShadowDecalBias;
	const int shadowNearMode  = fixShadowNearPlane  < 0 ? (fixShadows ? 1 : 0) : fixShadowNearPlane;
	// Model precedence (§3.4): shadowBiasModel=1 selects the runtime model for
	// the decal lift even when fixShadowDecalBias=1; shadowBiasModel=0 keeps the
	// existing levers byte-for-byte unchanged.
	const int biasModelOn = s_cfg.biasModel ? 1 : 0;

	if(biasModelOn || shadowDecalMode != 0){
		// PS2 shadow constants. Verified against gta_sa.exe (v1.0 US):
		// every one of the 13 sites is `fadd dword ptr [0x859934]`
		// (0x859934 = 0.06f), so redirecting the operand removes the
		// PC-only 0.06 z-offset from the shadow vertices. Mode 1 writes a
		// static 0.0f; mode 2 lets the per-pass slope scale drive the value.
		if(biasModelOn){
			ShadowBiasValues v;
			Shadows_ComputeBias(&v);
			g_shadowZOffset = v.lift;
			Shadows_BiasReceipt("decal", &v);
		}else if(shadowDecalMode == 2){
			g_shadowZOffset = 0.06f;
			UpdateDynamicShadowBias();
		}else{
			g_shadowZOffset = 0.0f;
		}
		// Every site is byte-verified against the vanilla instruction before
		// its disp32 operand is redirected; drift skips that site and is
		// counted in the bounded per-run receipt below.
		static const BYTE kShadowZOffsetInstr[6] = { 0xD8, 0x05, 0x34, 0x99, 0x85, 0x00 };	// fadd dword ptr [0x859934]
		static const DWORD kShadowDecalSites[13] = {
			0x709B2D, 0x709B8C, 0x709BC5, 0x709BF4, 0x709C91, 0x709E9C, 0x709EBA,
			0x709ED5, 0x70B21F, 0x70B371, 0x70B4CF, 0x70B633, 0x7085A7
		};
		static const char *kShadowDecalTags[13] = {
			"site_shadowDecal_709B2D", "site_shadowDecal_709B8C", "site_shadowDecal_709BC5",
			"site_shadowDecal_709BF4", "site_shadowDecal_709C91", "site_shadowDecal_709E9C",
			"site_shadowDecal_709EBA", "site_shadowDecal_709ED5", "site_shadowDecal_70B21F",
			"site_shadowDecal_70B371", "site_shadowDecal_70B4CF", "site_shadowDecal_70B633",
			"site_shadowDecal_7085A7"
		};
		int decalPatched = 0, decalSkipped = 0;
		DWORD firstSkippedSite = 0;
		for(int i = 0; i < 13; i++){
			if(VerifySiteBytes(kShadowDecalSites[i], kShadowZOffsetInstr, sizeof(kShadowZOffsetInstr), kShadowDecalTags[i])){
				Patch(kShadowDecalSites[i] + 2, &g_shadowZOffset);
				decalPatched++;
			}else{
				if(decalSkipped == 0)
					firstSkippedSite = kShadowDecalSites[i];
				decalSkipped++;
			}
		}
		if(decalSkipped){
			dbglog("[ShadowFix] decal sites patched=%d/13 skipped=%d (first 0x%08X)",
				decalPatched, decalSkipped, (unsigned)firstSkippedSite);
		}else{
			dbglog("[ShadowFix] decal sites patched=%d/13 skipped=0", decalPatched);
		}
		if(biasModelOn || shadowDecalMode == 2){
			// One continuation per site: InterceptCall stores the CURRENT target,
			// so a shared pointer would make the second call overwrite the first
			// (Renewed120 hooks both of these sites - the chains must stay separate).
			InterceptCall(&s_origShadowBeginA, ShadowBeginA_hook, 0x53DDD6);
			InterceptCall(&s_origShadowBeginB, ShadowBeginB_hook, 0x53E0BE);
		}
	}
	float oldNearMult = SafeReadableSpan(0x8CD4F0, sizeof(float)) ? *(float*)0x8CD4F0 : 0.0f;
	if(shadowNearMode != 0){
		// 0x8CD4F0 is the z-hack near-plane multiplier read in the decal
		// near-clip block (0x53E02B-0x53E0AD, x 0x8CD4EC): 2.0 -> 256.0.
		*(float*)0x8CD4F0 = 256.0f;
	}else if(biasModelOn){
		// Model near-plane nudge: nearMult = 2.0 * prec (identical to the exe
		// 2.0 on D24S8, 256x on D16). 0x8CD4F0 is consumed before the
		// 0x53E0BE hook runs, so it is written once here from the then-current
		// depth-stencil format (§3.4).
		ShadowBiasValues v;
		Shadows_ComputeBias(&v);
		*(float*)0x8CD4F0 = v.nearMult;
	}
	// When a half is off it keeps the PC constants: +0.06 z-offset on the
	// shadow vertices and the 2.0 z-hack near-plane multiplier. The z-hack
	// raises the near clip only around the decal passes (0x53E02B-0x53E0AD);
	// the exe restores the saved near clip at 0x53E0D8-0x53E0E9 before
	// jmp 0x7113B0 (0x53E159), so the stencil volume pass never sees it
	// (docs/reports/shadow-bias-model.md §1 #9).
	{
		float sunConst = SafeReadableSpan(0x859934, sizeof(float)) ? *(float*)0x859934 : 0.0f;
		float curNearMult = SafeReadableSpan(0x8CD4F0, sizeof(float)) ? *(float*)0x8CD4F0 : 0.0f;
		const float shownZ = (biasModelOn || shadowDecalMode != 0) ? g_shadowZOffset : sunConst;
		if(biasModelOn){
			ShadowBiasValues v;
			Shadows_ComputeBias(&v);
			dbglog("[ShadowFix] fixShadows=%d decal=model near=%d: z-offset %.3f (sunConst %.3f), z-hack mult %.1f (was %.1f) | bias model=%d lift=%.4f slope=%.3f prec=%.1f nearMult=%.1f",
			       fixShadows, shadowNearMode, shownZ, sunConst, curNearMult, oldNearMult,
			       v.model, v.lift, v.slope, v.prec, v.nearMult);
		}else{
			dbglog("[ShadowFix] fixShadows=%d decal=%d near=%d: z-offset %.3f (sunConst %.3f), z-hack mult %.1f (was %.1f)",
			       fixShadows, shadowDecalMode, shadowNearMode, shownZ,
			       sunConst, curNearMult, oldNearMult);
		}
	}
	// One-shot move receipt (M2).
	Shadows_Receiptf(NULL, "[ShadowM2] moved=1 sites=13 intercepts=2");
}

