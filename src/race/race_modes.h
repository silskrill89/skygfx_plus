#pragma once
#ifndef RACE_MODES_H
#define RACE_MODES_H

// R10 race mode dispatch (sprint / circuit laps / time trial / point-to-point)
// over the existing R01 RaceDef, R04 RaceState/RaceCore and R06 checkpoints.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.3, §8.1
// (race_modes.cpp), §8.2 receipts, §9 P2 R10, §11 locks.
//
// Scope (bounded, self-contained):
//   - mode resolution from RaceDef: sprint, circuit (multi-lap via def->laps,
//     clamped 1..RACE_CP_MAX_LAPS), timetrial, pointtopoint; unknown /
//     tournament / pinkslip / club (and any other value) fall back to a
//     sprint-like single-pass dispatch (mode=sprint, laps=1)
//   - BeginRace(id): config gate (config != NULL && raceEnable != 0 &&
//     legacyFaithful == 0), data/loaded check, mode + route validation, then
//     RaceCore_StartRace(def->id) + RaceCheckpoints_ResetById(routeId, laps)
//   - Tick(dtSeconds, playerPos): RaceCore_Tick(dt) + whole-ms carry into
//     RaceCheckpoints_Update(px,py,pz,dtMs); on RACE_CP_EVENT_FINISH ->
//     RaceModes_OnCheckpointFinish(place) -> RaceCore_FinishRace(place).
//     LAP receipts are owned by R06 (no duplicate lap receipt here).
//   - OnCheckpointFinish(place), Abort(), Reset() and null-safe status getters
//   - bounded one-shot/change receipts only (never per-frame):
//       [Race] mode dispatch id=<id> mode=<mode> laps=<n> ok=<0|1>
//       [Race] mode skip id=<id> reason=<no_config|disabled|no_id|
//                                            data_unavailable|no_race|no_route|
//                                            busy|start_failed|checkpoint_failed|
//                                            fault|not_active|already_finished|
//                                            gate_closed|no_player_pos>
//       [Race] mode fault where=<begin|tick|finish|abort>
//   - no heap, no per-frame allocation, no game-memory writes, no engine
//     pointers read/written; SEH-fenced lookups/tick/finish/abort
//   - disabled path (default raceEnable=0 / legacyFaithful=1) does zero work

#include "race_checkpoints.h"

#define RACE_MODES_API_VERSION              1
#define RACE_MODES_MAX_LAPS                 RACE_CP_MAX_LAPS   // 64
#define RACE_MODES_DEFAULT_PLACE            1
#define RACE_MODES_PLACE_MAX                999
#define RACE_MODES_DISPATCH_RECEIPTS_MAX    128
#define RACE_MODES_COUNT_CAP                0x3FFFFFFF

// Player/sample position passed to RaceModes_Tick (pure POD).
struct RaceVec3 {
	float x;
	float y;
	float z;
};

enum RaceModesSkipReason {
	RACE_MODES_SKIP_NONE              = 0,
	RACE_MODES_SKIP_NO_CONFIG         = 1,
	RACE_MODES_SKIP_DISABLED          = 2,
	RACE_MODES_SKIP_NO_ID             = 3,
	RACE_MODES_SKIP_DATA_UNAVAILABLE  = 4,
	RACE_MODES_SKIP_NO_RACE           = 5,
	RACE_MODES_SKIP_NO_ROUTE          = 6,
	RACE_MODES_SKIP_BUSY              = 7,
	RACE_MODES_SKIP_START_FAILED      = 8,
	RACE_MODES_SKIP_CHECKPOINT_FAILED = 9,
	RACE_MODES_SKIP_FAULT             = 10,
	RACE_MODES_SKIP_NOT_ACTIVE        = 11,
	RACE_MODES_SKIP_ALREADY_FINISHED  = 12,
	RACE_MODES_SKIP_GATE_CLOSED       = 13,
	RACE_MODES_SKIP_NO_PLAYER_POS     = 14,
	RACE_MODES_SKIP_COUNT             = 15
};

enum RaceModesFaultSite {
	RACE_MODES_FAULT_BEGIN  = 0,
	RACE_MODES_FAULT_TICK   = 1,
	RACE_MODES_FAULT_FINISH = 2,
	RACE_MODES_FAULT_ABORT  = 3,
	RACE_MODES_FAULT_COUNT  = 4
};

// Fixed POD state (zero-initialised .bss; no constructors; no heap).
struct RaceModesState {
	unsigned int generation;
	int  active;          // session begun (stays 1 after finish until abort/reset)
	int  finished;        // OnCheckpointFinish completed
	int  aborted;         // Abort() completed
	int  rawMode;         // RaceDef mode as authored (RaceMode)
	int  mode;            // resolved dispatch mode (sprint/circuit/timetrial/pointtopoint)
	int  lapCount;        // resolved lap count (1..RACE_MODES_MAX_LAPS)
	int  place;           // finish/default place (1-based)
	char raceId[RACE_ID_LEN];
	char routeId[RACE_ID_LEN];
	double carryMs;       // whole-ms carry for checkpoint dt (bounded <1000)
	unsigned int lastLap; // last 0-based lap seen from an R06 LAP event
	int  startCount;
	int  finishCount;
	int  abortCount;
	int  rejectCount;
	int  tickCount;
	int  advanceEvents;
	int  lapEvents;
	int  finishEvents;
	int  lastSkipReason;  // RaceModesSkipReason
	int  skipMask;        // one-shot skip receipt latch per reason
	int  skipCount;
	int  faultCount;
	int  faultMask;       // one-shot fault receipt latch per site
	int  dispatchReceipts;
	int  dispatchSigValid;
	int  lastDispatchOk;
	int  lastDispatchMode;
	int  lastDispatchLaps;
	char lastDispatchId[RACE_ID_LEN];
};

// ---- lifecycle / dispatch ----

// Resolve a RaceDef mode/laps into the dispatch mode + lap count. Unknown /
// tournament / pinkslip / club fall back to sprint-like (sprint, laps=1).
// Returns 1 on success (out params written), 0 on NULL out params.
int  RaceModes_ResolveMode(int rawMode, int rawLaps, int* outMode, int* outLaps);

// Surface + begin a race by id. Enforces config gate, validates the mode +
// route, calls RaceCore_StartRace + RaceCheckpoints_ResetById. Returns 1 on
// success, 0 rejected (bounded receipt + one-shot skip reason).
int  RaceModes_BeginRace(const char* raceId);

// Per-frame tick: dtSeconds from the game frame timer, playerPos world
// position (NULL/non-finite rejected). Advances RaceCore_Tick + R06 checkpoints
// and finishes the race (RaceCore_FinishRace) on an R06 FINISH event.
// Returns the RaceCheckpointEvent (0 when inactive/rejected/no event).
int  RaceModes_Tick(float dtSeconds, const struct RaceVec3* playerPos);

// Finish transition (called by Tick on R06 FINISH, also directly callable):
// place clamped 1..999, calls RaceCore_FinishRace(place), marks finished.
// Returns 1 on success, 0 rejected.
int  RaceModes_OnCheckpointFinish(int place);

// Abort an active race (R06 Abort + RaceCore_AbortRace). Idempotent; also
// works when the config gate has been rolled back. Returns 1 if aborted.
int  RaceModes_Abort(void);

// Full module reset: clears R06 checkpoint state + all mode state/latches.
// Idempotent; used by race_hooks init/shutdown. Does not release RaceData.
void RaceModes_Reset(void);

// ---- queries (null-safe) ----

const struct RaceModesState* RaceModes_GetState(void);
int  RaceModes_GetVersion(void);
int  RaceModes_IsActive(void);   // begun, not aborted/reset (includes finished)
int  RaceModes_IsRunning(void);  // active && !finished && !aborted
int  RaceModes_IsFinished(void);
int  RaceModes_IsAborted(void);
int  RaceModes_GetMode(void);      // resolved dispatch mode
int  RaceModes_GetRawMode(void);   // authored RaceDef mode
int  RaceModes_GetLapCount(void);  // resolved lap count
int  RaceModes_GetLap(void);       // current 0-based lap (R06 -> lastLap)
int  RaceModes_GetPlace(void);
const char* RaceModes_GetRaceId(void);
const char* RaceModes_GetRouteId(void);
const char* RaceModes_ModeName(int mode);
const char* RaceModes_SkipReasonName(int reason);

#endif // RACE_MODES_H
