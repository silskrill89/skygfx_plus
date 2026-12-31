#pragma once
#ifndef RACE_STATE_H
#define RACE_STATE_H

// R04 race session state machine + config-gated data load/release.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8.1 (race_state),
// §8.2 (data location/receipts), §9 P2 R04, §11 locks.
//
// Scope (bounded, foundation):
//   - config gate: config->raceEnable != 0 AND config->legacyFaithful == 0
//     (default off; disabled path reads no files and does no gameplay work)
//   - loads the R01 data store via RaceData_LoadAll(gameDir, raceDataDir)
//     with raceDataDir resolved safely (bounded copy + traversal guard)
//   - static POD session state: idle / armed / countdown / running /
//     finished / aborted; load phase none / disabled / ok / failed
//   - getters + bounded transition helpers for R06+ lanes
//   - no heap, no per-frame allocation, no engine/game-memory writes,
//     SEH-fenced load, idempotent reload/release, null-safe queries.

#include "race_data.h"

#define RACE_SESSION_ELAPSED_CAP_MS  (24u * 60u * 60u * 1000u) // 24h cap
#define RACE_SESSION_RACE_ID_LEN      RACE_ID_LEN

enum RaceSessionPhase {
	RACE_PHASE_IDLE      = 0,
	RACE_PHASE_ARMED     = 1,
	RACE_PHASE_COUNTDOWN = 2,
	RACE_PHASE_RUNNING   = 3,
	RACE_PHASE_FINISHED  = 4,
	RACE_PHASE_ABORTED   = 5,
	RACE_PHASE_COUNT     = 6
};

enum RaceLoadPhase {
	RACE_LOAD_NONE     = 0,
	RACE_LOAD_DISABLED = 1,
	RACE_LOAD_OK       = 2,
	RACE_LOAD_FAILED   = 3
};

// Session state (POD/fixed; zero-initialised .bss; no constructors).
struct RaceSessionState {
	int  enabled;                          // config gate open + loader attempted
	int  loaded;                           // RaceData store has a completed load pass
	int  loadPhase;                        // RaceLoadPhase
	int  phase;                            // RaceSessionPhase
	int  raceIndex;                        // active index in RaceData store (-1 none)
	char raceId[RACE_SESSION_RACE_ID_LEN];
	char modeName[RACE_MODE_LEN];
	int  mode;                             // RaceMode
	int  lap;                              // 0-based current lap
	int  lapCount;
	int  checkpointIndex;
	int  checkpointCount;
	unsigned int elapsedMs;                // whole ms carried across frames
	unsigned int lapStartMs;
	unsigned int lastSplitMs;
	int  place;
	int  startCount;
	int  finishCount;
	int  abortCount;
};

struct Config;

// ---- load / lifecycle ----

// Config-gated entry (called once from Race_InstallHooks). Reads raceEnable,
// legacyFaithful (forces off) and raceDataDir from *cfg. NULL cfg, disabled
// or legacyFaithful -> store released/reset, zero file reads, one-shot skip
// receipt, returns 0. Otherwise loads via RaceData_LoadAll and returns the
// valid race count (>=0) or -1 on fatal arg/path/SEH fault (fail-closed).
// Idempotent: re-invocation resets the store and reloads deterministically.
int RaceState_LoadFromConfig(const struct Config* cfg, const char* gameDir);

// Deterministic reload of the config-gated path (same as LoadFromConfig).
int RaceState_Reload(const struct Config* cfg, const char* gameDir);

// Forced-enabled loader (no Config gate; test/tooling API). Resets store,
// loads via RaceData_LoadAll. Returns valid race count (>=0) or -1.
int RaceState_LoadData(const char* gameDir, const char* raceDataDir);

// Releases the R01 store and zeroes the session state. Idempotent; safe
// repeated. Emits one bounded [Race] state unload receipt when it released
// live state.
void RaceState_Release(void);

// Zeroes session phase/timers/counters only (keeps loaded data + enabled).
void RaceState_ResetSession(void);

// ---- queries (null-safe, no allocation) ----

int  RaceState_IsEnabled(void);
int  RaceState_IsLoaded(void);
int  RaceState_GetLoadPhase(void);
const RaceSessionState* RaceState_GetState(void);

int  RaceState_GetPhase(void);
int  RaceState_GetRaceIndex(void);
int  RaceState_GetMode(void);
int  RaceState_GetElapsedMs(void);
int  RaceState_GetCheckpointCount(void);
int  RaceState_GetLap(void);
int  RaceState_GetLapCount(void);
const char* RaceState_GetRaceId(void);
const char* RaceState_CurrentRaceTitle(void);

// ---- transitions (fail-closed; return 1 on success, 0 rejected) ----

int  RaceState_Arm(const char* raceId);
int  RaceState_BeginCountdown(void);
int  RaceState_BeginRunning(void);
int  RaceState_Finish(int place);
int  RaceState_Abort(void);
int  RaceState_AddElapsedMs(unsigned int ms);

// Names: "idle|armed|countdown|running|finished|aborted|unknown",
// "none|disabled|ok|failed|unknown".
const char* RaceState_PhaseName(int phase);
const char* RaceState_LoadPhaseName(int loadPhase);

#endif // RACE_STATE_H
