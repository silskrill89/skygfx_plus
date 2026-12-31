#pragma once
#ifndef RACE_HUD_H
#define RACE_HUD_H

// R09 race HUD layer: lightweight in-race overlay (CFont text + own-draw
// rects only), driven from the R06 RaceCheckpoints API and the R04 RaceState
// session snapshot.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.4, §8.1
// (race_hud.cpp), §8.2 (receipts), §9 P2 R09, §11 locks.
//
// Scope (bounded, self-contained; no game hook installed here):
//   - config gate: config != NULL && raceEnable != 0 && legacyFaithful == 0
//     && raceHudEnable != 0 (disabled path does zero checkpoint/RaceState
//     queries, zero draw work, zero allocations; at most one skip receipt
//     per reason)
//   - Prepare(seconds) snapshots the HUD model: timer (mm:ss.mmm from the R06
//     whole-ms total, RaceState elapsed fallback), lap `LAP n/N` only when
//     lapCount > 1, position `1st/2` (place from RaceState, 2-racer total
//     placeholder until R15 ranking), checkpoint `CP n/N`, speed + unit
//     label (km/h when raceUnits==0, mph when raceUnits==1; derived safely
//     from the R06 tracked position/time delta - no game-memory reads),
//     countdown/finished banner from the RaceState phase / R06 finish flag.
//   - layout is authored in the SA 640x448 HUD canvas and scaled at render
//     time (x * screenW/640, y * screenH/448) into the top-left / top-right
//     safe area, clear of the bottom-left SA radar.
//   - Render(view) draws own Im2D panels/rects through the in-tree choke-
//     point:
//       CPostEffects::ImmediateModeRenderStatesStore/Set/ReStore
//       + SaveRawGeomStates/RestoreRawGeomStates
//       + pipeEnterCullMode/pipeForceCullMode/pipeExitCullMode
//       + _rwD3D9RenderStateFlushCache
//       + guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ...) (SEH choke-point)
//     and text through the verified vanilla CFont entry points (cdecl):
//       CFont::SetFontStyle 0x719490, CFont::PrintString 0x71A700,
//       SetScale 0x719380, SetColor 0x719430, SetDropColor 0x719510,
//       SetEdge 0x719590, SetOrientation 0x719610, SetProportional 0x7195B0,
//       SetBackground 0x7195C0, SetWrapx 0x7194D0, SetRightJustifyWrap
//       0x7194F0, SetCentreSize 0x7194E0, RenderFontBuffer 0x719840,
//       with the CFont style block (0xC71A60..0xC71A9C, 0x3D bytes) saved
//       before and restored on every exit path. No new textures, shaders,
//       render targets, COM objects/AddRefs or heap.
//   - RenderScene() convenience: FillScreen() (RsGlobal, camera framebuffer
//     fallback) then Render(). Call only from the HUD pass while the scene
//     camera is begun (same render context as R07/R08); fails closed.
//   - never draws while the game front-end menu/pause screen is active
//     (CMenuManager::m_bMenuActive at 0xBA67A4, verified address).
//   - receipts (one-shot / change-only / bounded, never per-frame flood):
//       [Race] hud ready cps=<n> laps=<n> units=<km/h|mph> place=<n>/<n> flags=<n> route=<id>
//       [Race] hud render elements=<n>
//       [Race] hud skip reason=<no_config|disabled|hud_disabled|inactive|
//                                  aborted|paused|no_screen|no_view|bad_view|
//                                  no_device>
//       [Race] hud fault where=<prepare|build|rect|text|screen>
//   - legacyFaithful forces all HUD activity off; neutral SA-native copy only
//     (no mod branding).

#include "race_checkpoints.h"
#include "race_state.h"

#define RACE_HUD_API_VERSION          1
#define RACE_HUD_MAX_LINES            8
#define RACE_HUD_LINE_LEN             40
#define RACE_HUD_MAX_RECTS            8
#define RACE_HUD_MAX_VERTS            (RACE_HUD_MAX_RECTS * 4)  // 32
#define RACE_HUD_MAX_INDICES          (RACE_HUD_MAX_RECTS * 6)  // 48
#define RACE_HUD_BASE_W               640.0f
#define RACE_HUD_BASE_H               448.0f
#define RACE_HUD_READY_RECEIPTS_MAX   256
#define RACE_HUD_RENDER_RECEIPTS_MAX  128
#define RACE_HUD_TIME_WRAP_S          3600.0f
#define RACE_HUD_KMH_PER_MPS          3.6f
#define RACE_HUD_MPH_PER_MPS          2.23693629f
#define RACE_HUD_SPEED_MAX_MPS        150.0f  // display clamp (sanity)
#define RACE_HUD_SPEED_MAX_DISPLAY    999
#define RACE_HUD_PLACE_TOTAL          2       // 2-racer placeholder (R15 ranking)

// Verified SA v1.0 US addresses (native-settings-menu-plan.md §1.5,
// native-menu-art-direction.md §4, menu_native.cpp A16).
#define RACE_HUD_CFONT_STATE_ADDR     0xC71A60u
#define RACE_HUD_CFONT_STATE_SIZE     0x3Du
#define RACE_HUD_MENU_ACTIVE_ADDR     0xBA67A4u // CMenuManager::m_bMenuActive (+0x5C)

enum RaceHudSkipReason {
	RACE_HUD_SKIP_NONE         = 0,
	RACE_HUD_SKIP_NO_CONFIG    = 1,
	RACE_HUD_SKIP_DISABLED     = 2,
	RACE_HUD_SKIP_HUD_DISABLED = 3,
	RACE_HUD_SKIP_INACTIVE     = 4,
	RACE_HUD_SKIP_ABORTED      = 5,
	RACE_HUD_SKIP_PAUSED       = 6,
	RACE_HUD_SKIP_NO_SCREEN    = 7,
	RACE_HUD_SKIP_NO_VIEW      = 8,
	RACE_HUD_SKIP_BAD_VIEW     = 9,
	RACE_HUD_SKIP_NO_DEVICE    = 10,
	RACE_HUD_SKIP_COUNT        = 11
};

// Screen snapshot consumed by RaceHud_Render (pure POD; caller may fill it
// via RaceHud_FillScreen or supply a synthetic size for tests).
struct RaceHudView {
	float screenW;  // screen width in pixels (>0)
	float screenH;  // screen height in pixels (>0)
};

// One prepared HUD text line (base 640x448 canvas coordinates/scales).
struct RaceHudLine {
	int   used;
	int   align;   // eFontAlignment: 0 center, 1 left, 2 right
	float x, y;    // base canvas anchor
	float scaleX;  // base canvas font scale (stretched like SCREEN_STRETCH)
	float scaleY;
	unsigned char r, g, b, a;
	char  text[RACE_HUD_LINE_LEN];
};

// One prepared HUD rectangle (base 640x448 canvas coordinates).
struct RaceHudRect {
	float x0, y0, x1, y1;
	unsigned char r, g, b, a;
};

// Fixed POD state (zero-initialised .bss; no constructors; no heap).
struct RaceHudState {
	unsigned int generation;
	int   prepared;              // 1 = HUD model valid for render
	int   phase;                 // RaceSessionPhase snapshot
	int   finished;              // 1 = finished banner
	int   countdown;             // 1 = countdown banner
	int   lap;                   // 0-based lap
	int   lapCount;
	int   cpIndex;               // 1-based current checkpoint (0 none)
	int   cpCount;               // checkpoints on route (0 none)
	int   place;                 // 1-based position
	int   placeTotal;            // placeholder total (RACE_HUD_PLACE_TOTAL)
	int   units;                 // 0 km/h, 1 mph
	unsigned int timerMs;        // whole-ms timer snapshot
	int   speedDisplay;          // rounded display value (km/h or mph)
	float speedMps;              // smoothed speed (m/s)
	int   speedValid;
	char  routeId[RACE_ID_LEN];
	float timeSec;               // sanitised animation time (wrapped)

	int   lineCount;
	RaceHudLine lines[RACE_HUD_MAX_LINES];
	int   rectCount;
	RaceHudRect rects[RACE_HUD_MAX_RECTS];

	// receipts / counters
	int   lastSkipReason;        // RaceHudSkipReason
	unsigned int skipMask;       // one-shot skip receipt latch per reason
	int   readyReceipts;
	int   readySigValid;
	int   lastReadyCpCount;
	int   lastReadyLapCount;
	int   lastReadyUnits;
	int   lastReadyFlags;
	int   lastReadyPlace;
	int   lastReadyRouteHash;
	unsigned int lastReadyCpGen;
	int   renderReceipts;
	int   renderElements;        // last rendered element count
	int   lastRenderElements;
	int   renderFrames;          // total successful draws (bounded counter)
	int   faultCount;

	// speed tracking anchors (R06 tracked position + totalMs delta)
	int   trackValid;
	unsigned int lastPosMs;
	float lastPosX, lastPosY, lastPosZ;
	unsigned int lastCpGen;
};

// ---- lifecycle / per-frame preparation ----

// Config-gated snapshot of the HUD model. timeSeconds is clamped/wrapped
// (NaN/negative -> 0). Returns element (line) count prepared (0 when
// gated/inactive/paused/fault).
int RaceHud_Prepare(float timeSeconds);

// ---- rendering ----

// Fill *out from RsGlobal screen size (Scene.camera framebuffer fallback),
// null/finite/SEH guarded. Returns 1 on success.
int RaceHud_FillScreen(RaceHudView* out);

// Build the prepared panels/rects + draw text via the in-tree Im2D guard and
// the verified vanilla CFont entry points with full state save/restore + SEH
// fence. Returns number of elements drawn (0 if gated/empty/invalid/fault).
// No heap, no new textures, no shader creation, no COM refs.
int RaceHud_Render(const RaceHudView* view);

// Convenience for the (future, R10) verified HUD pass: FillScreen + Render.
// No hook is installed by this TU.
int RaceHud_RenderScene(void);

// ---- queries (null-safe) ----

const RaceHudState* RaceHud_GetState(void);
int RaceHud_IsPrepared(void);
int RaceHud_GetVersion(void);
const char* RaceHud_SkipReasonName(int reason);

#endif // RACE_HUD_H
