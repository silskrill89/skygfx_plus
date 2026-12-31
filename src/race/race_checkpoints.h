#pragma once
#ifndef RACE_CHECKPOINTS_H
#define RACE_CHECKPOINTS_H

// R06 race checkpoint progression engine (volumes, ordering, laps, splits).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.3, §5.8, §8.1
// (race_checkpoints.cpp), §8.2 receipts, §9 P2 R06, §11 locks.
//
// Scope (bounded, self-contained):
//   - copies route checkpoints (<= RACE_MAX_CHECKPOINTS = 64) from the R01
//     RaceRoute into a fixed static POD state at Reset (route store may be
//     released afterwards; no dangling pointers)
//   - trigger volumes: circle + height band for ring/arrow/finish; gate line
//     (plane crossing perpendicular to optional heading) + height band for
//     kind=gate; swept-segment test from previous-update position to current
//     position (+ up to 2 m along velocity) so fast frames cannot skip gates
//   - ordering enforced: only the current checkpoint can trigger; entering a
//     later checkpoint out of order is counted (never advances)
//   - laps: after the last checkpoint, wrap to index 0 while lap+1 < lapCount,
//     else finish; per-checkpoint split ms + elapsed ms stored (<= 64)
//   - total elapsed ms accumulated from dtMs input (NaN/negative rejected,
//     per-update clamp, 24 h cap, overflow guarded)
//   - receipts (one per advance, bounded by route length x lap cap):
//       [Race] checkpoint i=<1-based> total=<ms> split_ms=<ms>
//       [Race] checkpoint lap=<1-based lap> i=<1-based> total=<ms> split_ms=<ms>
//       [Race] checkpoint finish cps=<n> laps=<n> total=<ms> split_ms=<ms>
//     plus bounded fault/abort lines (one-shot / event only, never per-frame)
//   - no heap, no per-frame allocation, no device/render/game-memory writes,
//     no engine calls; raceEnable/legacyFaithful gating stays with the caller
//   - SEH-fenced route copy + update core; null/NaN/zero-length guarded
//
// INTEGRATION: R06 is standalone (no edit to race_core.cpp / main_hooks.cpp).
// R10/R07/R09/R08 call Reset()/Update()/getters from the verified frame hook:
//   RaceCore_Tick(dt) advances session time; the caller then passes player
//   position + same dtMs to RaceCheckpoints_Update().

#include "race_data.h"

#define RACE_CP_MAX_POINTS        RACE_MAX_CHECKPOINTS   // 64
#define RACE_CP_TOTAL_CAP_MS      (24u * 60u * 60u * 1000u) // 24h cap
#define RACE_CP_UPDATE_DT_MAX_MS  60000u  // single-update dt clamp
#define RACE_CP_MAX_LAPS          64
#define RACE_CP_BAND_RING_M       10.0f   // height band, ring/arrow/finish
#define RACE_CP_BAND_GATE_M       12.0f   // height band, gate
#define RACE_CP_SWEEP_EXTRA_M     2.0f    // +2 m along velocity (MCLA anatomy)
#define RACE_CP_RADIUS_MAX_M      1000.0f
#define RACE_CP_RADIUS_MIN_M      0.5f

enum RaceCheckpointEvent {
	RACE_CP_EVENT_NONE    = 0,
	RACE_CP_EVENT_ADVANCE = 1,  // next checkpoint reached
	RACE_CP_EVENT_LAP     = 2,  // lap completed, wrapped to checkpoint 0
	RACE_CP_EVENT_FINISH  = 3   // last checkpoint of last lap completed
};

// Fixed POD state (zero-initialised .bss; no constructors; no heap).
struct RaceCheckpointState {
	int           active;          // route armed for progression
	int           aborted;         // Abort() called while active
	int           finished;        // final checkpoint completed
	int           routeIndex;      // store index when resolved by id (-1 n/a)
	char          routeId[RACE_ID_LEN];
	unsigned int  generation;      // increments on each reset (stale check)
	int           count;           // copied checkpoint count (1..64)
	int           index;           // current target checkpoint (0..count; count=done)
	int           prevIndex;       // last triggered checkpoint (-1 none)
	int           lap;             // 0-based current lap
	int           lapCount;        // 1..RACE_CP_MAX_LAPS
	unsigned int  totalMs;         // accumulated elapsed ms
	unsigned int  lastSplitMs;     // split of last trigger (ms)
	unsigned int  lapStartMs;      // elapsed ms at start of current lap
	unsigned int  prevSplitMs;     // elapsed ms at previous trigger
	unsigned int  splitMs[RACE_CP_MAX_POINTS];     // last split per checkpoint
	unsigned int  elapsedAtMs[RACE_CP_MAX_POINTS]; // last elapsed per checkpoint
	int           triggerCount;    // total checkpoint triggers
	int           outOfOrderCount; // future-checkpoint entries (skip detection)
	int           faultCount;      // SEH faults caught (update/reset)
	float         prevX, prevY, prevZ;
	int           hasPrev;         // previous-update position valid
	int           oooLatch;        // out-of-order latch index (-1 none)
	RaceCheckpoint points[RACE_CP_MAX_POINTS]; // copied route checkpoints
};

// ---- lifecycle ----

// Copy + arm a route directly from an R01 RaceRoute (SEH-fenced read).
// lapCount <= 0 -> 1, clamped to RACE_CP_MAX_LAPS. Rejects NULL, route->valid
// == 0, count outside 1..RACE_CP_MAX_POINTS, non-finite coords/radius.
// Returns 1 on success, 0 rejected (state cleared on rejection).
int RaceCheckpoints_ResetRoute(const RaceRoute* route, int lapCount);

// Resolve routeId in the R01 store (RaceData_FindRoute) and arm it.
// Returns 1 on success, 0 if not found/invalid/fault.
int RaceCheckpoints_Reset(const char* routeId, int lapCount);

// Alias of Reset() by id (explicit name for callers holding a route id).
int RaceCheckpoints_ResetById(const char* routeId, int lapCount);

// Clears all state (no route active). Safe repeated.
void RaceCheckpoints_ResetSelf(void);

// Aborts an active progression (keeps copied route for renderer queries,
// index frozen). Returns 1 if it was active, 0 otherwise. Event receipt once.
int RaceCheckpoints_Abort(void);

// ---- per-frame update ----

// Sanitise dt (clamped), accumulate totalMs (overflow guarded), and run the
// swept-segment trigger test for the current checkpoint only.
// Returns a RaceCheckpointEvent (NONE/ADVANCE/LAP/FINISH). No-op unless active
// and not finished. Non-finite position rejected. No heap, no engine calls.
int RaceCheckpoints_Update(float px, float py, float pz, unsigned int dtMs);

// Resync the previous-update position (spawn/teleport/respawn) without
// running a trigger test. Returns 1 on success, 0 on invalid input/state.
int RaceCheckpoints_SetPosition(float px, float py, float pz);

// ---- queries (null-safe, no allocation) ----

int  RaceCheckpoints_IsActive(void);
int  RaceCheckpoints_IsFinished(void);
int  RaceCheckpoints_IsAborted(void);
int  RaceCheckpoints_GetCount(void);
const RaceCheckpoint* RaceCheckpoints_GetPoint(int index); // NULL if OOB/inactive
int  RaceCheckpoints_GetIndex(void);     // current target (== count when done)
int  RaceCheckpoints_GetPrevIndex(void); // last triggered (-1 none)
int  RaceCheckpoints_GetLap(void);       // 0-based
int  RaceCheckpoints_GetLapCount(void);
float RaceCheckpoints_GetProgress(void); // 0.0..1.0 of whole race
unsigned int RaceCheckpoints_GetTotalMs(void);
unsigned int RaceCheckpoints_GetSplit(int index); // split ms for checkpoint index (0 if unreached)
unsigned int RaceCheckpoints_GetElapsedAt(int index);
unsigned int RaceCheckpoints_GetLastSplitMs(void);
const char* RaceCheckpoints_GetRouteId(void);
const RaceCheckpointState* RaceCheckpoints_GetState(void);
int  RaceCheckpoints_GetTriggerCount(void);
int  RaceCheckpoints_GetOutOfOrderCount(void);
const char* RaceCheckpoints_GetKindName(int kind); // ring|arrow|gate|finish|unknown

#endif // RACE_CHECKPOINTS_H
