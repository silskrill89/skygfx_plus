#ifndef SKYGFX_SHADOWS_H
#define SKYGFX_SHADOWS_H

// ---------------------------------------------------------------------------
// shadows.h - shadow subsystem facade (M1 skeleton, M2 legacy ownership,
// M4 receipt/config cleanup)
//
// The facade and policy owner for the shadow lane: it names the mode, the
// pass policy, the feature levers, the stored-decal opacity policy and the
// receipt vocabulary. It is NOT a new renderer. The module consumes
// statecontract (state primitive), depthPrepass
// (receiver depth, shared), postfx (composite pass) and interiorShadows (sun
// override) through their existing headers; it never redefines their types.
//
// Design: docs/reports/shadows-module-design.md (§3 mode model, §4 API, §8
// M0-M5 migration). With the default configuration the resolved mode is
// SHADOW_MODE_LEGACY, which is exactly today's behaviour
// (shadowContractEnable=0 plus the legacy patches), so no caller and no INI
// key changes behaviour.
//
// M4 (receipt/config cleanup) lives in this module's own surface: one receipt
// path (Shadows_Receiptf below, used by Shadows_Emit and the legacy-tagged
// lines), ShadowStats fed from the pass hooks, and ShadowField get/set as the
// facade's debug-menu bridge (no menu row calls it yet; the menu edits the
// Config keys directly). Legacy INI keys stay aliases: main_config.cpp folds
// them into Config and the facade never treats an old key as a second source
// of truth.
//
// Real wiring in the current tree (re-grepped 2026-12-24):
//   Shadows_Init() / Shadows_ConfigureFromIni() - afterStreamIni() in
//                                                main_config.cpp, right after
//                                                the INI is read.
//   Shadows_InstallLegacyFixes()                - InjectDelayedPatches() startup
//                                                path in main_hooks.cpp (legacy
//                                                patch sites).
//   Shadows_ContractActive() / Shadows_ConfigContractEnable() /
//   Shadows_DecalOpacity() / Shadows_Receiptf() / Shadows_Note*() - shadowContract.cpp:
//                                                ShadowContract_InstallHooks() is
//                                                called from installDeferredHooks()
//                                                in main_hooks.cpp, and the contract
//                                                composite consumes the decal-opacity
//                                                policy.
//   Shadows_InteriorSunActive()                 - main_scene.cpp interior-sun
//                                                bracket gate.
//   Shadows_Shutdown()                          - DLL_PROCESS_DETACH in main.cpp.
//
// POD only, render thread only: no STL, no references, no owning pointers
// across the boundary. const char * fields are static-storage strings.
//
// Lifecycle (render thread unless noted):
//   Shadows_Init()             - one-time state reset. Idempotent.
//   Shadows_ConfigureFromIni() - INI -> ShadowConfig bridge; called right
//                                after Init.
//   Shadows_InstallHooks()     - reserved M2/M3 seam: no caller today; latches
//                                only.
//   Shadows_FrameBegin()       - reserved M3 bracket seam: no caller today.
//   Shadows_FrameEnd()         - reserved M3 bracket seam: no caller today
//                                (self-healing if unbalanced).
//   Shadows_Shutdown()         - releases module state; hooks stay latched.
// ---------------------------------------------------------------------------

#include "statecontract.h" // StateProfile: the single definition (POD enum)

// ---- enums ----------------------------------------------------------------

// Ordered from "do nothing" to "full shadow map". These are cumulative
// capabilities, not an orthogonal matrix (§3.2): Map implies Contract implies
// Legacy. Off is the bisect floor, not the default.
enum ShadowMode
{
	SHADOW_MODE_OFF = 0,   // module inert: no hooks, no profiles, no legacy patches
	SHADOW_MODE_LEGACY,    // today's default: legacy patches + game passes untouched
	SHADOW_MODE_CONTRACT,  // Legacy + three-layer state contract on shadow passes
	SHADOW_MODE_MAP,       // M5: Contract + single-cascade sun shadow map (sunShadow.cpp)
	SHADOW_MODE_COUNT
};

// The shadow passes the policy table knows about. The two decal passes are the
// CShadows call sites; the volume pass is the stencil pass at 0x7113B0. The sun
// passes are reserved for the Map mode (M5).
enum ShadowPass
{
	SHADOW_PASS_STATIC_DECAL = 0,
	SHADOW_PASS_STORED_DECAL,
	SHADOW_PASS_STENCIL_VOLUME,
	SHADOW_PASS_SUN_CAST,       // reserved (Map, M5)
	SHADOW_PASS_SUN_COMPOSITE,  // reserved (Map, M5)
	SHADOW_PASS_COUNT
};

// What a pass is allowed to do in the resolved mode.
enum ShadowPassAction
{
	SHADOW_ACTION_SKIP = 0,     // leave the pass to the game
	SHADOW_ACTION_CAPTURE_ONLY, // capture/restore state, do not apply a profile
	SHADOW_ACTION_PROFILE     // capture, apply a profile, restore
};

// Receipt vocabulary. Existing tag strings (runbook greps) are not renamed by
// this module (§7).
enum ShadowReceiptKind
{
	SHADOW_RCPT_INSTALL = 0,
	SHADOW_RCPT_INSTALL_SKIP,
	SHADOW_RCPT_FAULT,
	SHADOW_RCPT_APPLY,
	SHADOW_RCPT_CAPTURE,
	SHADOW_RCPT_RESTORE,
	SHADOW_RCPT_RELEASE,
	SHADOW_RCPT_PROBE,
	SHADOW_RCPT_SUMMARY,
	SHADOW_RCPT_COUNT
};

// OR-ed into ShadowReceipt::faults / ShadowStats::faults.
enum ShadowFault
{
	SHADOW_FAULT_NONE             = 0,
	SHADOW_FAULT_CAPTURE          = 1u << 0,
	SHADOW_FAULT_RESTORE          = 1u << 1,
	SHADOW_FAULT_STENCIL_CAPTURE  = 1u << 2,
	SHADOW_FAULT_STENCIL_RESTORE  = 1u << 3,
	SHADOW_FAULT_INSTALL_PARTIAL  = 1u << 4,
	SHADOW_FAULT_MAP              = 1u << 5
};

// Config fields addressable by value (debug menu / round-trip in M4).
enum ShadowField
{
	SHADOW_FIELD_MODE = 0,
	SHADOW_FIELD_CONTRACT_ENABLE,
	SHADOW_FIELD_VOLUME_PROFILED,
	SHADOW_FIELD_DECAL_BIAS_MODE,
	SHADOW_FIELD_NEAR_PLANE_MODE,
	SHADOW_FIELD_PED_SHADOWS,
	SHADOW_FIELD_STENCIL_SHADOWS,
	SHADOW_FIELD_INTERIOR_SUN,
	SHADOW_FIELD_MAP_ENABLE,
	SHADOW_FIELD_MAP_RESOLUTION,
	SHADOW_FIELD_MAP_BOX_HALF_EXTENT,
	SHADOW_FIELD_COUNT
};

// Sentinel for "this pass has no profile". StateProfile has no such member and
// must not grow one (statecontract.h is the single definition).
#define SHADOW_PROFILE_NONE ((StateProfile)-1)

// ---- POD structs ----------------------------------------------------------

// One-to-one with the INI surface (§6). -1 means "absent/follow", matching the
// existing tri-state convention (e.g. pedShadows -1 = follow the game).
struct ShadowConfig
{
	int mode;              // ShadowMode, -1 = auto from contractEnable
	int contractEnable;    // legacy alias of mode: -1 = key absent (auto),
	                       // 0/1 = explicit. Consulted only when mode < 0;
	                       // GetField reports the mode-derived value.
	int volumeProfiled;    // 0/1 (old key: shadowStencilVolumes)
	int decalBiasMode;     // -1 follow fixShadows, 0/1/2
	int nearPlaneMode;     // -1 follow fixShadows, 0/1
	int pedShadows;        // -1/0/1 (old key: pedShadows/ShadowPed)
	int stencilShadows;    // -1/0/1 (old key: stencilShadows/shadowVehicle)
	int interiorSun;       // 0/1
	int mapEnable;         // 0/1  (Map only)
	int mapResolution;     // 1024/2048 (Map only)
	int mapBoxHalfExtent;  // metres (Map only)
	int biasModel;         // 0 = off (legacy exact), 1 = runtime bias model
	float biasLift;        // decal lift multiplier, 0.5..2.0 (default 1.0)
	float biasSlope;       // hardware slope-bias multiplier, 0..4 (default 1.0)
};

// Inputs + outputs of the runtime bias model (docs/reports/shadow-bias-model.md
// §3.3). Plain POD, filled live at pass entry from the sun vector, the bound
// depth-stencil format and the active camera near/far; no stored state.
struct ShadowBiasValues
{
	int   enabled;
	int   model;
	float slope;
	float prec;
	int   d16;
	float lift;          // 0.06 * slope * prec * biasLift (g_shadowZOffset)
	float nearMult;      // 2.0 * prec (0x8CD4F0)
	float depthBiasLSB;  // 2.0 * slope * prec * biasLift (D3DRS_DEPTHBIAS)
	float slopeBias;     // 1.0 * slope * biasSlope (D3DRS_SLOPESCALEDEPTHBIAS)
	float nearPlane;     // active camera near (receipt only)
	float farPlane;      // active camera far (receipt only)
};

// One shadow event. Trivially copyable; producer is static storage.
struct ShadowReceipt
{
	ShadowReceiptKind kind;
	ShadowPass        pass;
	ShadowMode        mode;
	StateProfile      profile;    // SHADOW_PROFILE_NONE when none
	const char       *producer;   // static storage duration
	int               applied;
	int               divergence;
	unsigned int      driftMask;
	unsigned int      frame;
	unsigned int      faults;     // OR of ShadowFault bits
};

// Per-session counters. spans[] is indexed by ShadowPass.
struct ShadowStats
{
	unsigned int frames;
	unsigned int spans[SHADOW_PASS_COUNT];
	unsigned int faults;
	unsigned int lastDriftMask;
	ShadowMode   mode;
};

// ---- lifecycle ------------------------------------------------------------

void Shadows_Init(void);          // from afterStreamIni(); no device assumed
void Shadows_Shutdown(void);      // from DLL_PROCESS_DETACH; idempotent; hooks stay latched
// Reserved M2/M3 seam: latches only and has no caller today (the M3 TODO(hook)
// lives in the body). The live wiring is ShadowContract_InstallHooks()
// (contract decal/composite hooks, called from installDeferredHooks() in
// main_hooks.cpp) and Shadows_InstallLegacyFixes() below (legacy patch sites,
// called from the InjectDelayedPatches() startup path in main_hooks.cpp).
void Shadows_InstallHooks(void);

// Legacy ownership (M2, moved from main_hooks.cpp InjectDelayedPatches):
// installs the legacy shadow fixes - the 13 byte-verified decal z-offset sites
// (0x709B2D.. operand redirected to this module's dynamic offset float), the
// two CShadows shadow-begin intercepts (0x53DDD6 mirror / 0x53E0BE main) and
// the 0x8CD4F0 z-hack near-plane multiplier. Mode-gated on
// Shadows_LegacyActive() (Legacy default applies them exactly as before);
// idempotent (latched). Called once from InjectDelayedPatches() (main_hooks.cpp)
// at the position of the old inline block.
void Shadows_InstallLegacyFixes(void);

// ---- frame bracket (policy + receipts only; no D3D calls) -----------------

void Shadows_FrameBegin(void);
void Shadows_FrameEnd(void);

// ---- mode -----------------------------------------------------------------

ShadowMode Shadows_Mode(void);
ShadowMode Shadows_SetMode(ShadowMode mode);   // returns the resolved mode
// Retained from the SD-F1 skeleton; equivalent to Shadows_Mode().
ShadowMode Shadows_GetMode(void);
// "off"/"legacy"/"contract"/"map" for receipts.
const char *Shadows_ModeName(ShadowMode mode);

// Restart policy for a mode change (design §3.3). Only Legacy <-> Contract is
// live: both share the installed hooks and merely gate them. Any transition
// touching Off re-installs or un-gates the legacy patches. Map is live too
// (M5): the sun-map scaffold (sunShadow.cpp) creates its resources on demand,
// so a Map edge only flips policy and the enable switch. Shadows_SetMode()
// refuses a restart-only change and records that it was requested in
// Shadows_RestartPending(); the actual
// restart decision/flag belongs to main.cpp, which owns startup. Hooks are
// never uninstalled by a mode change.
int Shadows_TransitionNeedsRestart(ShadowMode from, ShadowMode to);
int Shadows_RestartPending(void);   // 1 if the last SetMode was refused

// ---- capability queries (mode -> behaviour) --------------------------------
//
//   mode      ContractActive  LegacyActive  InteriorSunActive
//   Off       0               0             0
//   Legacy    0               1             1
//   Contract  1               1             1
//   Map       1               1             1
//
// ContractActive: the three-layer state contract owns the shadow passes.
// LegacyActive:   the legacy decal z-offset / near-plane patches are applied
//                 (cumulative: Contract and Map include Legacy's patches).
// InteriorSunActive: the interior sun-vector bracket may override the sun.
// shadowContract.cpp consumes these through its ShadowContract_SessionEnabled()
// gate (Shadows_ContractActive()/Shadows_ConfigContractEnable()); the debug
// menu still writes config->shadowContractEnable directly (menu_settings.cpp).
int Shadows_ContractActive(void);
int Shadows_LegacyActive(void);
int Shadows_InteriorSunActive(void);

// ---- config bridge --------------------------------------------------------

// Forward declaration only: skygfx.h owns the definition of Config.
struct Config;

// Map the [Shadows] INI surface (skygfx.h Config) onto ShadowConfig and apply
// it via Shadows_Configure(). shadowMode is clamped to 0..3; a restart-only
// mode change is logged once and still applied (at startup there is no
// installed state to restart).
void Shadows_ConfigureFromIni(const Config *c);

// Read-only view of the existing INI-derived key (skygfx.h Config):
//   -1  no Config is available (early init)
//   else config->shadowContractEnable (0/1)
// ShadowContract_SessionEnabled() compares it with Shadows_ContractActive() so
// an explicit shadowContractEnable=1 still enters when the resolved mode stays
// Legacy (shadowContract.cpp).
int Shadows_ConfigContractEnable(void);

// ---- pass policy ----------------------------------------------------------

StateProfile     Shadows_ProfileFor(ShadowPass pass);  // NONE or a profile
ShadowPassAction Shadows_ActionFor(ShadowPass pass);    // skip/capture/profile
const char      *Shadows_PassName(ShadowPass pass);

// ---- stored-decal quality policy ------------------------------------------
//
// Pure math (no D3D, no caller state): the stored/static decal pass
// (CShadows::RenderStoredShadows / RenderStaticShadows, the two CShadows call
// sites the contract already hooks) asks these instead of drawing a constant
// alpha. The V model is documented in
// docs/reports/rage-source-shadows.md §1.5 and ranked #5 in
// docs/reports/shad-A2-bestof.md.
//
//   fadeStart    = 0.5 * shadowDistance
//   distFade(d)  = 1                                   d <= fadeStart
//                = (shadowDistance - d)/(0.5*shadowDistance)   fadeStart < d < shadowDistance
//                = 0                                   d >= shadowDistance
//   edgeFade(n)  = saturate(max(|nx|,|ny|)*15 - 0.42*15)   irregular last-cascade fade
//                                                        (cascadeshadows_receiving.fxh:615-642)
//
// Opacity is "how much of the scene stays visible through the decal"
// (1 = decal invisible, 0 = fully black): the inverse of the source alpha of a
// black SRCALPHA/INVSRCALPHA decal. The composed formula is
//
//   opacity = 1 - sourceAlpha
//   opacity = 1 - (1 - opacity) * distFade
//   opacity = opacity + (1 - opacity) * edgeFade      // added back toward lit
//   opacity = clamp(opacity, 1 - shadowDarkness/100, 1)   // darkness clamp
//
// shadowDarkness is the existing [Shadows] key (0..100, default 50): the
// clamp caps how much darkening a decal may remove, so 0 = decals never
// darken, 100 = the source alpha is unbounded (fully black possible), 50 =
// at most half. Store the returned record with the decal instead of a
// constant; Shadows_DecalDrawAlpha converts opacity to the D3D source alpha.
//
// Ambient stays unshadowed in the RAGE model: the shadow factor multiplies
// only the directional term (docs/reports/rage-shadow-model.md, "ambient is
// not shadowed"). The SA stored decal is a screen-space black-alpha composite,
// so it attenuates the final colour including ambient and cannot split the
// terms; that needs a direct-only target or a composite inside the lighting
// pass, and this tree has neither (no readable game depth/G-buffer,
// depthhook.h). The darkness clamp above is what bounds that error until then.
struct ShadowDecalOpacity
{
	float opacity;    // [1 - shadowDarkness/100, 1]
	float distance;   // camera distance it was evaluated at, metres
	float nx, ny;     // normalised decal position for the irregular fade
};

int   Shadows_ShadowDarkness(void);  // config->shadowDarkness (0..100), else 50
float Shadows_DecalDistanceFade(float distance, float shadowDistance);
float Shadows_DecalEdgeFade(float nx, float ny);
float Shadows_DecalOpacity(float sourceAlpha, float distance,
                           float shadowDistance, float nx, float ny);
float Shadows_DecalDrawAlpha(float opacity);   // D3D source alpha for a black decal
ShadowDecalOpacity Shadows_MakeDecalOpacity(float sourceAlpha, float distance,
                                            float shadowDistance, float nx, float ny);

// Executable-matching composite alpha (M2, legacy ownership).
//
// The game builds the stencil-shadow composite CRGBA with a constant alpha
// 0x32 (50) and scales it by the live shadow strength at 0xB7C4E8
// (CTimeCycle::m_CurrentColours.m_nShadowStrength):
//
//   0x71162B  push 0x32              ; CRGBA alpha = 50
//   0x711642  movzx edx, byte [esp+3]; alpha byte
//   0x711647  mov ecx, dword [0xB7C4E8]
//   0x71164D  imul ecx, edx
//   0x711650  sar ecx, 8
//   0x71165B  mov byte [esp+3], cl   ; alpha = (crgba * strength) >> 8
//
// Shadows_AlphaForDraw() is that exact arithmetic (u32 strength read, >> 8,
// low byte), with no caller state and no D3D. Input 0x32, 0xFF, 0x00 at
// strength 0x100 yields 0x32, 0xFF, 0x00; Shadows_Init() logs this as the
// [ShadowAlpha] boot probe.
unsigned char Shadows_AlphaForDraw(unsigned char crgba);

// ---- config and feature setters -------------------------------------------

void Shadows_Configure(const ShadowConfig *cfg);  // copies POD, clamps
int  Shadows_GetField(ShadowField field);
int  Shadows_SetField(ShadowField field, int value);  // returns resolved value
void Shadows_SetContractEnabled(int on);   // maps to Legacy<->Contract
void Shadows_SetVolumeProfiled(int on);
void Shadows_SetDecalBiasMode(int mode);
void Shadows_SetNearPlaneMode(int mode);
void Shadows_SetPedShadows(int mode);
void Shadows_SetStencilShadows(int mode);
void Shadows_SetInteriorSun(int on);

// ---- queries for main.cpp game callbacks -----------------------------------

int Shadows_PedQuality(void);      // -1/0/1; caller maps to 0/3
int Shadows_StencilQuality(void);

// ---- receipts -------------------------------------------------------------

// The single receipt path (M4, design §7): every shadow line - structured
// ShadowReceipt lines, free-form [Shadows/<tag>] notes and the legacy
// [ShadowContract]/[SV-*] aliases the contract TU emits - is written here, so
// throttling and the session stats have exactly one writer. throttleTag NULL =
// no time throttle (the caller's own cadence or one-shot gate applies). The
// format text belongs to the caller and is never rewritten, which is what keeps
// the runbook greps matching.
void Shadows_Receiptf(const char *throttleTag, const char *fmt, ...);

void Shadows_Emit(const ShadowReceipt *rcpt);   // throttled, formats to dbglog
int  Shadows_LastReceipt(ShadowReceipt *out);    // POD copy; 1 if any
void Shadows_GetStats(ShadowStats *out);
// Fed by the pass hooks (M4): counts one entered contract span per pass and
// records the last probe drift mask. Receipts are too coarse for this (they are
// throttled and may cover a whole frame), so the hooks report directly.
void Shadows_NoteSpan(ShadowPass pass);
void Shadows_NoteDrift(unsigned int driftMask);
// ORs ShadowFault bits into ShadowStats without a receipt: the no-log half of
// Shadows_Fault, for a producer that already prints its own legacy fault line.
void Shadows_NoteFault(int fault);
void Shadows_Fault(int fault, const char *where); // ORs ShadowFault, logs once
// Retained from the SD-F1 skeleton: one free-form line through the receipt path.
void Shadows_Log(const char *tag, const char *fmt, ...);

// ---- runtime bias model (docs/reports/shadow-bias-model.md §3) -------------
// Q53: the contract consumes these through the statecontract runtime-owned
// columns SC_DepthBias (30) / SC_SlopeBias (31). shadowContract.cpp applies
// them per shadow span with stateProfileApplyOverride(SP_ShadowDecal |
// SP_ShadowVolume, ...) and saves/restores them with its masked extended
// block; with shadowBiasModel=0 no override is applied ([state_override]
// absent) and no bias column is captured, written or restored.

// 1 when shadowBiasModel=1 (after Shadows_Configure clamping), else 0.
int Shadows_BiasModelEnabled(void);
// Fills `out` from the live inputs and the configured multipliers. Reports the
// enabled=0 flag and the legacy-equivalent reference values when the model is
// off (callers gate on enabled before writing anything).
void Shadows_ComputeBias(ShadowBiasValues *out);
// Bounded [ShadowBias] receipt: first 8 distinct value sets (on-change), plus
// the span tag. NULL/disabled values are ignored.
void Shadows_BiasReceipt(const char *span, const ShadowBiasValues *v);
// Throttled [ShadowBias] applied line, emitted only when the model changes the
// uploaded values for `span`.
void Shadows_BiasAppliedReceipt(const char *span, const ShadowBiasValues *v);

#endif
