#pragma once
#ifndef RACE_CORE_H
#define RACE_CORE_H

// R04 race core loop entry + dev start/finish helpers.
// R15 extends: place-aware finish stores results snapshot; cleanup on abort/reset.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8.1 (race_core),
// §8.2 (receipts), §9 P2 R04 / R15, §11 locks.
//
// Scope (bounded, foundation):
//   - RaceCore_Tick(dt): per-frame time carry for an active session
//     (whole-ms carried across frames, clamped dt; no-op when idle/disabled;
//     no heap, no engine calls, no per-frame logging, no game-memory writes)
//   - RaceCore_StartRace/FinishRace/AbortRace: bounded dev transitions with
//     one-shot/event receipts ([Race] start / finish / abort / result)
//   - R06+ lanes own checkpoint/lap/lap-split rules, R15 owns ranking snapshot.

struct RaceResultsSnapshot;

struct RaceCoreStats {
	int ticks;      // Tick() calls that advanced a running session
	int starts;
	int finishes;
	int aborts;
	int rejected;
};

int  RaceCore_StartRace(const char* raceId);
int  RaceCore_FinishRace(int place);
int  RaceCore_AbortRace(void);
void RaceCore_Tick(float dtSeconds);
void RaceCore_Reset(void);
const RaceCoreStats* RaceCore_GetStats(void);

// R15 results/ranking getters (null-safe, no allocation).
const RaceResultsSnapshot* RaceCore_GetResults(void);
int  RaceCore_GetPlace(void);
unsigned int RaceCore_GetBestLapMs(void);
const char* RaceCore_GetResultId(void);

#endif // RACE_CORE_H
