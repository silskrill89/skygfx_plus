#pragma once
#ifndef RACE_MARKERS_H
#define RACE_MARKERS_H

// R07 race markers module: world-space checkpoint markers for the active
// route, driven from the R06 RaceCheckpoints API.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.3, §8.1
// (race_markers.cpp), §8.2 (receipts), §9 P2 R07, §11 locks.
//
// Scope (bounded, self-contained; no game hook installed here):
//   - query current/next checkpoint + route state through race_checkpoints.h
//     (index, x/y/z, radius, kind 0 ring / 1 arrow / 2 gate / 3 finish)
//   - config gate: config != NULL && raceEnable != 0 && legacyFaithful == 0
//     && raceHudEnable != 0 (markers are an in-race visual overlay; disabled
//     path does zero checkpoint queries / zero draw work / zero allocations)
//   - Prepare(seconds) snapshots up to two markers (current + next preview)
//     into a static POD list; sanitised/bounded animation time input
//   - Render(view) builds a bounded screen-space triangle list from the
//     snapshot (world -> view projection from Caller-supplied camera view)
//     and draws through the in-tree Im2D path:
//       CPostEffects::ImmediateModeRenderStatesStore/Set/ReStore
//       + SaveRawGeomStates/RestoreRawGeomStates
//       + pipeEnterCullMode/pipeForceCullMode/pipeExitCullMode
//       + guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ...) (SEH choke-point)
//     no textures, no shaders, no COM objects created or AddRef'd, no heap
//   - RenderScene() convenience: FillViewFromCamera() (reads Scene.camera
//     view matrix / view window / screen size, null+finite guarded) then
//     Render(). Call only from a verified render context where the main
//     scene camera is begun (see report for the R10 hook site).
//   - distinct neutral visuals per kind: ring = amber ring, arrow = cyan
//     chevron, gate = pale-blue pillars+bar, finish = checkered ring;
//     current = bright pulsing, next = dimmed/smaller; optional bounded bob
//   - receipts (one-shot / change-only / bounded, never per-frame flood):
//       [Race] markers ready count=<n> current=<1-based> total=<n> next=<1-based|0> kind=<k> route=<id>
//       [Race] markers render count=<n> kind=<ring|arrow|gate|finish|mixed>
//       [Race] marker skip reason=<no_config|disabled|hud_disabled|inactive|
//                                  finished|aborted|no_route|no_target|
//                                  invalid_point|no_view|bad_view|no_camera|no_device>
//       [Race] markers fault where=<prepare|build|view|render|draw>
//   - legacyFaithful forces all marker activity off; no drawn text/branding.

#include "race_checkpoints.h"

#define RACE_MARKERS_API_VERSION     1
#define RACE_MARKER_MAX_MARKERS      2   // current target + next preview
#define RACE_MARKER_MAX_VERTS        256 // bounded static Im2D vertex budget
#define RACE_MARKER_MAX_INDICES      384 // bounded static Im2D index budget
#define RACE_MARKER_MAX_QUADS        64
#define RACE_MARKER_MIN_PX           12.0f
#define RACE_MARKER_MAX_PX           200.0f
#define RACE_MARKER_GATE_MAX_HALF_PX 360.0f
#define RACE_MARKER_FALLBACK_PX      24.0f
#define RACE_MARKER_MAX_DIST_M       2000.0f
#define RACE_MARKER_READY_RECEIPTS_MAX  256
#define RACE_MARKER_RENDER_RECEIPTS_MAX 128
#define RACE_MARKER_TIME_WRAP_S      3600.0f

enum RaceMarkerSkipReason {
	RACE_MARKER_SKIP_NONE          = 0,
	RACE_MARKER_SKIP_NO_CONFIG     = 1,
	RACE_MARKER_SKIP_DISABLED      = 2,
	RACE_MARKER_SKIP_HUD_DISABLED  = 3,
	RACE_MARKER_SKIP_INACTIVE      = 4,
	RACE_MARKER_SKIP_FINISHED      = 5,
	RACE_MARKER_SKIP_ABORTED       = 6,
	RACE_MARKER_SKIP_NO_ROUTE      = 7,
	RACE_MARKER_SKIP_NO_TARGET     = 8,
	RACE_MARKER_SKIP_INVALID_POINT = 9,
	RACE_MARKER_SKIP_NO_VIEW       = 10,
	RACE_MARKER_SKIP_BAD_VIEW      = 11,
	RACE_MARKER_SKIP_NO_CAMERA     = 12,
	RACE_MARKER_SKIP_NO_DEVICE     = 13,
	RACE_MARKER_SKIP_COUNT         = 14
};

// One prepared marker (POD).
struct RaceMarkerEntry {
	int   index;      // route checkpoint index (0-based)
	int   kind;       // RACE_CP_RING/ARROW/GATE/FINISH
	float x, y, z;    // world coordinates
	float radius;     // metres (sanitised by R06)
	int   isCurrent;  // 1 = current target, 0 = next preview
};

// Camera view snapshot consumed by RaceMarkers_Render (pure POD; caller may
// fill it from Scene.camera via RaceMarkers_FillViewFromCamera or supply a
// synthetic view for tests).
struct RaceMarkerView {
	int   parallel;        // 1 = parallel/ortho, 0 = perspective
	float right[3];        // camera right axis (world)
	float up[3];           // camera up axis (world)
	float at[3];           // camera forward axis (world)
	float pos[3];          // camera world position
	float viewWinX;        // half view extent at unit distance (>0)
	float viewWinY;        // half view extent at unit distance (>0)
	float nearZ;           // near clip plane (m, >0)
	float screenW;         // target screen width in pixels (>0)
	float screenH;         // target screen height in pixels (>0)
};

// Fixed POD state (zero-initialised .bss; no constructors; no heap).
struct RaceMarkersState {
	unsigned int generation;
	int   prepared;                // 1 = marker list valid for render
	int   count;                   // prepared marker count (0..RACE_MARKER_MAX_MARKERS)
	int   routeCount;              // checkpoints on active route
	int   currentIndex;            // 0-based current target (-1 none)
	int   nextIndex;               // 0-based next preview (-1 none)
	int   lap;                     // 0-based lap
	int   lapCount;
	char  routeId[RACE_ID_LEN];
	float timeSec;                 // sanitised animation time (wrapped)
	RaceMarkerEntry markers[RACE_MARKER_MAX_MARKERS];
	int   lastSkipReason;          // RaceMarkerSkipReason
	unsigned int skipMask;         // one-shot skip receipt latch per reason
	int   lastReadyCurrent;        // change-only ready receipt signature
	int   lastReadyNext;
	int   lastReadyCount;
	int   lastReadyKind;
	int   readyReceipts;
	int   renderCount;             // last rendered marker count
	int   lastRenderCount;         // change-only render receipt signature
	int   lastRenderKindMask;      // bitmask of kinds drawn
	int   renderReceipts;
	int   renderFrames;            // total successful draws (bounded counter)
	int   faultCount;
};

// ---- lifecycle / per-frame preparation ----

// Config-gated snapshot of the current (+ next) checkpoint from the R06
// API. timeSeconds is clamped/wrapped (NaN/negative -> 0). Returns marker
// count (0..2) on success, 0 when gated/inactive/invalid/fault.
int RaceMarkers_Prepare(float timeSeconds);

// ---- rendering ----

// Fill *out from Scene.camera (view matrix axes, view window, near plane,
// camera frame-buffer size). Null/finite/SEH guarded. Returns 1 on success.
int RaceMarkers_FillViewFromCamera(RaceMarkerView* out);

// Build screen-space geometry for the prepared markers and draw it via the
// in-tree Im2D path with full 3-layer state save/restore + SEH fence.
// Returns number of markers drawn (0 if gated/empty/invalid/fault).
// No heap, no textures, no shader creation, no COM refs.
int RaceMarkers_Render(const RaceMarkerView* view);

// Convenience for the (future, R10) verified render hook: FillViewFromCamera
// + Render. No hook is installed by this TU.
int RaceMarkers_RenderScene(void);

// ---- queries (null-safe) ----

const RaceMarkersState* RaceMarkers_GetState(void);
int RaceMarkers_IsPrepared(void);
int RaceMarkers_GetVersion(void);
const char* RaceMarkers_SkipReasonName(int reason);

#endif // RACE_MARKERS_H
