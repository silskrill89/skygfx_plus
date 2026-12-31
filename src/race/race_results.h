#pragma once
#ifndef RACE_RESULTS_H
#define RACE_RESULTS_H

// R15 ranking/results/cleanup snapshot (bounded, POD, no heap).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8.1 (race_core/results),
// §9 R15. Consumes R04/R06/R10/R12/R13 read-only state via getters.
//
// Scope:
//   - fixed snapshot of last finish/abort: player place/time/best lap/lap splits,
//     checkpoint/lap/mode/raceId, opponent slots with deterministic ranking
//   - heuristic: if R13 AI agents active use their progress01; else if R12
//     opponents reserved use elapsed-based deterministic placeholder progress;
//     else player-only. Finished participants rank before unfinished; unfinished
//     rank by progress desc, tie by stable slot index.
//   - no heap, no per-frame logging, no engine/game-memory writes
//   - SEH-fenced snapshot build; NaN/Inf guards; bounds clamped

#include "race_internal.h"

#define RACE_RESULTS_API_VERSION      1
#define RACE_RESULTS_MAX_SLOTS        16
#define RACE_RESULTS_MAX_LAP_SPLITS   16

enum RaceResultStatus {
	RACE_RESULT_NONE     = 0,
	RACE_RESULT_FINISHED = 1,
	RACE_RESULT_ABORTED  = 2
};

struct RaceResultSlot {
	int  used;            // 1 when slot is populated
	int  isPlayer;
	int  finished;        // 1 finished, 0 still running/DNF-at-snapshot
	int  place;           // 1-based final place (0 unknown)
	unsigned int totalMs; // finish time when finished, else 0
	float progress01;     // 0..1
	int  checkpointIndex; // last/current checkpoint index
	int  lap;             // 0-based lap
	char id[RACE_ID_LEN]; // raceId/slot label (bounded)
};

struct RaceResultLapSplit {
	unsigned int totalMs; // cumulative elapsed at lap end
	unsigned int splitMs; // lap split
};

struct RaceResultsSnapshot {
	unsigned int generation;
	int status;           // RaceResultStatus
	int valid;            // 1 when snapshot contains a completed build
	int place;            // player place (1-based, 0 unknown)
	unsigned int totalMs;
	unsigned int bestLapMs;
	unsigned int lastSplitMs;
	int checkpointCount;
	int checkpointsPassed; // player checkpoint triggers/progress count
	int lapCount;
	int lapsCompleted;
	int mode;             // RaceMode
	char modeName[RACE_MODE_LEN];
	char raceId[RACE_ID_LEN];
	int participantCount; // player + opponents included
	int finisherCount;
	int opponentCount;
	RaceResultSlot slots[RACE_RESULTS_MAX_SLOTS];
	int lapSplitCount;
	RaceResultLapSplit lapSplits[RACE_RESULTS_MAX_LAP_SPLITS];
};

struct RaceResultsState {
	unsigned int generation;
	int builds;
	int faults;
	int lastStatus;
	RaceResultsSnapshot snapshot;
};

// ---- lifecycle ----
void RaceResults_Reset(void);

// Build/store a finish snapshot. playerPlace <= 0 means compute heuristically.
// checkpoint/lap timing copied from R06/R04 getters (read-only).
int  RaceResults_CaptureFinish(const char* raceId, int mode, const char* modeName,
                               int lapCount, int playerPlace, unsigned int totalMs);

// Build/store an abort snapshot (no winner; preserves partial progress).
int  RaceResults_CaptureAbort(const char* raceId, int mode, const char* modeName,
                              int lapCount, unsigned int totalMs);

// ---- queries (null-safe) ----
const RaceResultsSnapshot* RaceResults_GetSnapshot(void);
const RaceResultsState* RaceResults_GetState(void);
int  RaceResults_GetVersion(void);
int  RaceResults_GetPlace(void);
unsigned int RaceResults_GetTotalMs(void);
unsigned int RaceResults_GetBestLapMs(void);
const char* RaceResults_GetRaceId(void);

#endif // RACE_RESULTS_H
