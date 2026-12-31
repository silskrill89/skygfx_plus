#pragma once
#ifndef RACE_ROUTE_H
#define RACE_ROUTE_H

// R08 race route-line renderer: world-space glowing route line for the active
// route, driven from the R06 RaceCheckpoints API.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.3, §8.1
// (race_route.cpp), §8.2 (receipts), §9 P2 R08, §11 locks.
//
// Scope (bounded, self-contained; no game hook installed here):
//   - Prepare(seconds) snapshots the active route from race_checkpoints.h
//     (route id, <=64 points, current target index, lap/lapCount); segments
//     connect successive checkpoints (plus the last->first lap loop when
//     lapCount > 1); SEH-fenced copy, no heap
//   - config gate: config != NULL && raceEnable != 0 && legacyFaithful == 0
//     && raceRouteLineEnable != 0 (disabled path does zero checkpoint
//     queries / zero draw work / zero allocations, at most one skip receipt
//     per reason)
//   - Render(view) projects the prepared polyline at checkpoint height + a
//     small lift, builds a bounded screen-space triangle list (<=64 segments
//     / 256 verts / 384 indices) and draws through the in-tree Im2D path:
//       CPostEffects::ImmediateModeRenderStatesStore/Set/ReStore
//       + SaveRawGeomStates/RestoreRawGeomStates
//       + pipeEnterCullMode/pipeForceCullMode/pipeExitCullMode
//       + guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ...) (SEH choke-point)
//     no textures, no shaders, no COM objects created or AddRef'd, no heap;
//     restore runs in __finally on success and fault alike
//   - current leg (segment ending at the current target) = bright pulsing
//     highlight with glow; legs ahead = medium cyan; trail behind = dim amber
//   - RenderScene() convenience: FillViewFromCamera() (reads Scene.camera,
//     null/finite/SEH guarded) then Render(). Call only from a verified render
//     context where the main scene camera is begun (see report for R10 site).
//   - receipts (one-shot / change-only / bounded, never per-frame flood):
//       [Race] route ready segs=<n>
//       [Race] route render segs=<n>
//       [Race] route skip reason=<no_config|disabled|route_line_disabled|
//                                  inactive|finished|aborted|no_route|
//                                  invalid_point|no_view|bad_view|no_camera|
//                                  no_device>
//       [Race] route fault where=<prepare|view|build|draw>
//   - legacyFaithful forces all route-line activity off; no drawn text/branding.

#include "race_checkpoints.h"

#define RACE_ROUTE_API_VERSION        1
#define RACE_ROUTE_MAX_POINTS         RACE_CP_MAX_POINTS // 64
#define RACE_ROUTE_MAX_SEGMENTS       64
#define RACE_ROUTE_MAX_VERTS          256
#define RACE_ROUTE_MAX_INDICES        384
#define RACE_ROUTE_LIFT_M             0.60f  // lift above checkpoint height (m)
#define RACE_ROUTE_MAX_DIST_M         2000.0f
#define RACE_ROUTE_SCREEN_MARGIN_PX   380.0f
#define RACE_ROUTE_TIME_WRAP_S        3600.0f
#define RACE_ROUTE_READY_RECEIPTS_MAX  256
#define RACE_ROUTE_RENDER_RECEIPTS_MAX 128

enum RaceRouteSkipReason {
	RACE_ROUTE_SKIP_NONE                = 0,
	RACE_ROUTE_SKIP_NO_CONFIG           = 1,
	RACE_ROUTE_SKIP_DISABLED            = 2,
	RACE_ROUTE_SKIP_ROUTE_LINE_DISABLED = 3,
	RACE_ROUTE_SKIP_INACTIVE            = 4,
	RACE_ROUTE_SKIP_FINISHED            = 5,
	RACE_ROUTE_SKIP_ABORTED             = 6,
	RACE_ROUTE_SKIP_NO_ROUTE            = 7,
	RACE_ROUTE_SKIP_INVALID_POINT       = 8,
	RACE_ROUTE_SKIP_NO_VIEW             = 9,
	RACE_ROUTE_SKIP_BAD_VIEW            = 10,
	RACE_ROUTE_SKIP_NO_CAMERA           = 11,
	RACE_ROUTE_SKIP_NO_DEVICE           = 12,
	RACE_ROUTE_SKIP_COUNT               = 13
};

// One copied route point (POD).
struct RaceRoutePoint {
	float x, y, z;
	int   kind;
};

// Camera view snapshot consumed by RaceRoute_Render (pure POD; caller may
// fill it from Scene.camera via RaceRoute_FillViewFromCamera or supply a
// synthetic view for tests).
struct RaceRouteView {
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
struct RaceRouteState {
	unsigned int generation;
	int   prepared;              // 1 = route snapshot valid for render
	int   pointCount;            // copied points (0..64)
	int   segCount;              // prepared segments (0..64)
	int   currentIndex;          // 0-based current target (-1 none)
	int   currentSeg;            // segment index highlighted (-1 none)
	int   lap;                   // 0-based lap
	int   lapCount;
	int   isLoop;                // 1 = lap loop segment appended
	char  routeId[RACE_ID_LEN];
	float timeSec;               // sanitised animation time (wrapped)
	RaceRoutePoint points[RACE_ROUTE_MAX_POINTS];
	int   lastSkipReason;        // RaceRouteSkipReason
	unsigned int skipMask;       // one-shot skip receipt latch per reason
	int   lastReadySegs;         // change-only ready receipt signature
	int   readyReceipts;
	int   renderSegs;            // last rendered segment count
	int   lastRenderSegs;        // change-only render receipt signature
	int   renderReceipts;
	int   renderFrames;          // total successful draws (bounded counter)
	int   faultCount;
};

// ---- lifecycle / per-frame preparation ----

// Config-gated snapshot of the active route from the R06 API. timeSeconds is
// clamped/wrapped (NaN/negative -> 0). Returns segment count (0..64) on
// success, 0 when gated/inactive/invalid/fault.
int RaceRoute_Prepare(float timeSeconds);

// ---- rendering ----

// Fill *out from Scene.camera (view matrix axes, view window, near plane,
// camera frame-buffer size). Null/finite/SEH guarded. Returns 1 on success.
int RaceRoute_FillViewFromCamera(RaceRouteView* out);

// Build screen-space geometry for the prepared route line and draw it via
// the in-tree Im2D path with full 3-layer state save/restore + SEH fence.
// Returns number of segments drawn (0 if gated/empty/invalid/fault).
// No heap, no textures, no shader creation, no COM refs.
int RaceRoute_Render(const RaceRouteView* view);

// Convenience for the (future, R10) verified render hook: FillViewFromCamera
// + Render. No hook is installed by this TU.
int RaceRoute_RenderScene(void);

// ---- queries (null-safe) ----

const RaceRouteState* RaceRoute_GetState(void);
int RaceRoute_IsPrepared(void);
int RaceRoute_GetVersion(void);
const char* RaceRoute_SkipReasonName(int reason);

#endif // RACE_ROUTE_H
