// R15 ranking/results/cleanup snapshot.
// See race_results.h and docs/reports/race-R15-ranking.md.

#include "race_results.h"
#include "race_state.h"
#include "race_checkpoints.h"
#include "race_ai.h"
#include "race_opponents.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static RaceResultsState g_raceResults;

static const char* RaceResults_ModeNameLocal(int mode);

static void RaceResults_Log(const char* fmt, ...)
{
	char buf[320];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceResults_CopyStr(char* dst, size_t cap, const char* src)
{
	size_t i = 0;
	if(dst == NULL || cap == 0) return;
	if(src != NULL){
		while(i + 1 < cap && src[i] != '\0'){
			dst[i] = src[i];
			i++;
		}
	}
	dst[i] = '\0';
}

static int RaceResults_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static float RaceResults_Clamp01(float v)
{
	if(!RaceResults_FiniteF(v)) return 0.0f;
	if(v < 0.0f) return 0.0f;
	if(v > 1.0f) return 1.0f;
	return v;
}

static unsigned int RaceResults_NextGen(unsigned int prev)
{
	unsigned int g = prev + 1u;
	if(g == 0u) g = 1u;
	return g;
}

static void RaceResults_ClearSnapshot(RaceResultsSnapshot* s)
{
	if(s == NULL) return;
	memset(s, 0, sizeof(*s));
}

static void RaceResults_BumpFault(void)
{
	if(g_raceResults.faults < 0x3FFFFFFF) g_raceResults.faults++;
}

static void RaceResults_SetId(RaceResultSlot* slot, const char* prefix, int index)
{
	char buf[RACE_ID_LEN];
	if(slot == NULL) return;
	if(prefix == NULL) prefix = "slot";
	_snprintf(buf, sizeof(buf), "%s_%d", prefix, index);
	buf[sizeof(buf) - 1] = '\0';
	RaceResults_CopyStr(slot->id, sizeof(slot->id), buf);
}

static void RaceResults_ComputePlaces(RaceResultsSnapshot* snap)
{
	int order[RACE_RESULTS_MAX_SLOTS];
	int i, j, n;

	if(snap == NULL) return;
	n = snap->participantCount;
	if(n < 0) n = 0;
	if(n > RACE_RESULTS_MAX_SLOTS) n = RACE_RESULTS_MAX_SLOTS;
	for(i = 0; i < n; i++) order[i] = i;

	/* Deterministic ranking: finished first (lower totalMs), then unfinished
	 * by progress desc, then stable index. */
	for(i = 0; i < n; i++){
		for(j = i + 1; j < n; j++){
			const RaceResultSlot* a = &snap->slots[order[i]];
			const RaceResultSlot* b = &snap->slots[order[j]];
			int swap = 0;
			if(a->finished != b->finished){
				if(!a->finished && b->finished) swap = 1;
			}else if(a->finished && b->finished){
				if(a->totalMs > b->totalMs) swap = 1;
				else if(a->totalMs == b->totalMs && order[i] > order[j]) swap = 1;
			}else{
				if(a->progress01 < b->progress01) swap = 1;
				else if(a->progress01 == b->progress01 && order[i] > order[j]) swap = 1;
			}
			if(swap){
				int tmp = order[i];
				order[i] = order[j];
				order[j] = tmp;
			}
		}
	}

	snap->finisherCount = 0;
	for(i = 0; i < n; i++){
		RaceResultSlot* s = &snap->slots[order[i]];
		s->place = i + 1;
		if(s->finished) snap->finisherCount++;
	}
}

static void RaceResults_FillLapSplits(RaceResultsSnapshot* snap)
{
	int i, count;
	unsigned int best = 0;
	if(snap == NULL) return;
	snap->lapSplitCount = 0;

	count = RaceCheckpoints_GetCount();
	if(count < 0) count = 0;
	if(count > RACE_CP_MAX_POINTS) count = RACE_CP_MAX_POINTS;

	/* Store per-checkpoint splits as bounded split evidence (capped). */
	for(i = 0; i < count && snap->lapSplitCount < RACE_RESULTS_MAX_LAP_SPLITS; i++){
		unsigned int split = RaceCheckpoints_GetSplit(i);
		unsigned int at = RaceCheckpoints_GetElapsedAt(i);
		if(split == 0 && at == 0) continue;
		snap->lapSplits[snap->lapSplitCount].splitMs = split;
		snap->lapSplits[snap->lapSplitCount].totalMs = at;
		if(split > 0 && (best == 0 || split < best)) best = split;
		snap->lapSplitCount++;
	}

	/* Best lap/split heuristic: prefer smallest positive recorded split;
	 * fall back to last split, then total for single-pass races. */
	if(best > 0) snap->bestLapMs = best;
	else if(snap->lastSplitMs > 0) snap->bestLapMs = snap->lastSplitMs;
	else if(snap->lapCount <= 1) snap->bestLapMs = snap->totalMs;
	else snap->bestLapMs = 0;
}

static void RaceResults_BuildSnapshot(RaceResultsSnapshot* out, int status,
                                      const char* raceId, int mode, const char* modeName,
                                      int lapCount, int playerPlace, unsigned int totalMs)
{
	RaceResultsSnapshot snap;
	const RaceSessionState* rs = NULL;
	const RaceAiState* ai = NULL;
	const RaceOpponentsState* opp = NULL;
	int i, nAi, nOpp;
	float playerProgress = 0.0f;

	if(out == NULL) return;
	RaceResults_ClearSnapshot(&snap);
	snap.generation = RaceResults_NextGen(g_raceResults.generation);
	snap.status = status;
	snap.valid = 1;
	snap.place = (playerPlace > 0) ? playerPlace : 0;
	if(snap.place > 999999999) snap.place = 999999999;
	snap.totalMs = totalMs;
	snap.lapCount = (lapCount > 0) ? lapCount : 1;
	snap.mode = mode;
	RaceResults_CopyStr(snap.modeName, sizeof(snap.modeName), (modeName != NULL && modeName[0]) ? modeName : RaceResults_ModeNameLocal(mode));
	RaceResults_CopyStr(snap.raceId, sizeof(snap.raceId), (raceId != NULL) ? raceId : "");

	__try {
		rs = RaceState_GetState();
		if(rs != NULL){
			if(snap.raceId[0] == '\0') RaceResults_CopyStr(snap.raceId, sizeof(snap.raceId), rs->raceId);
			if(snap.mode == RACE_MODE_UNKNOWN) snap.mode = rs->mode;
			if(snap.modeName[0] == '\0' || strcmp(snap.modeName, "unknown") == 0)
				RaceResults_CopyStr(snap.modeName, sizeof(snap.modeName), rs->modeName[0] ? rs->modeName : RaceResults_ModeNameLocal(snap.mode));
			if(snap.lapCount <= 1 && rs->lapCount > 0) snap.lapCount = rs->lapCount;
			snap.checkpointCount = rs->checkpointCount;
			snap.lapsCompleted = rs->lap;
			if(snap.totalMs == 0) snap.totalMs = rs->elapsedMs;
			if(snap.place <= 0 && rs->place > 0) snap.place = rs->place;
		}

		/* Checkpoint-derived info (read-only). */
		if(RaceCheckpoints_GetCount() > 0)
			snap.checkpointCount = RaceCheckpoints_GetCount();
		snap.lastSplitMs = RaceCheckpoints_GetLastSplitMs();
		snap.checkpointsPassed = RaceCheckpoints_GetTriggerCount();
		if(snap.lapsCompleted <= 0) snap.lapsCompleted = RaceCheckpoints_GetLap();
		playerProgress = RaceCheckpoints_GetProgress();
		playerProgress = RaceResults_Clamp01(playerProgress);
		if(status == RACE_RESULT_FINISHED) playerProgress = 1.0f;

		RaceResults_FillLapSplits(&snap);

		/* Player slot (always slot 0 when we have a race context). */
		snap.slots[0].used = 1;
		snap.slots[0].isPlayer = 1;
		snap.slots[0].finished = (status == RACE_RESULT_FINISHED) ? 1 : 0;
		snap.slots[0].totalMs = (status == RACE_RESULT_FINISHED) ? snap.totalMs : 0;
		snap.slots[0].progress01 = playerProgress;
		snap.slots[0].checkpointIndex = RaceCheckpoints_GetIndex();
		snap.slots[0].lap = RaceCheckpoints_GetLap();
		RaceResults_CopyStr(snap.slots[0].id, sizeof(snap.slots[0].id), "player");
		snap.participantCount = 1;

		/* Opponents: prefer R13 AI progress (live/known), fall back to R12 count. */
		ai = RaceAi_GetState();
		nAi = 0;
		if(ai != NULL && ai->active && ai->agentCount > 0){
			nAi = ai->agentCount;
			if(nAi > RACE_AI_MAX_AGENTS) nAi = RACE_AI_MAX_AGENTS;
		}
		opp = RaceOpponents_GetState();
		nOpp = 0;
		if(opp != NULL && opp->active){
			if(opp->reservedCount > nOpp) nOpp = opp->reservedCount;
			if(opp->spawnedCount > nOpp) nOpp = opp->spawnedCount;
		}
		if(nOpp > RACE_OPP_MAX_SLOTS) nOpp = RACE_OPP_MAX_SLOTS;

		if(nAi > 0){
			int slot = 1;
			for(i = 0; i < nAi && slot < RACE_RESULTS_MAX_SLOTS; i++){
				const RaceAiAgent* a = RaceAi_GetAgent(i);
				RaceResultSlot* s = &snap.slots[slot];
				s->used = 1;
				s->isPlayer = 0;
				s->finished = 0;
				s->totalMs = 0;
				s->progress01 = (a != NULL) ? RaceResults_Clamp01(a->progress01) : 0.0f;
				s->checkpointIndex = (a != NULL) ? a->targetIndex : -1;
				s->lap = 0;
				RaceResults_SetId(s, "ai", i + 1);
				slot++;
			}
			snap.participantCount = slot;
			snap.opponentCount = slot - 1;
		} else if(nOpp > 0){
			int slot = 1;
			for(i = 0; i < nOpp && slot < RACE_RESULTS_MAX_SLOTS; i++){
				RaceResultSlot* s = &snap.slots[slot];
				/* Elapsed-based deterministic placeholder: no progress evidence,
				 * keep stable ordering behind player unless player not finished. */
				s->used = 1;
				s->isPlayer = 0;
				s->finished = 0;
				s->totalMs = 0;
				s->progress01 = 0.0f;
				s->checkpointIndex = -1;
				s->lap = 0;
				RaceResults_SetId(s, "opp", i + 1);
				slot++;
			}
			snap.participantCount = slot;
			snap.opponentCount = slot - 1;
		}

		RaceResults_ComputePlaces(&snap);

		/* Respect explicit place for player when provided; otherwise use computed. */
		if(playerPlace > 0)
			snap.place = playerPlace;
		else if(snap.slots[0].used && snap.slots[0].place > 0)
			snap.place = snap.slots[0].place;
		else if(snap.place <= 0)
			snap.place = 1;
		/* Keep player slot place consistent when explicit place was supplied. */
		if(snap.slots[0].used && playerPlace > 0)
			snap.slots[0].place = playerPlace;

		if(snap.place < 0) snap.place = 0;
		if(snap.place > 999) snap.place = 999;

	} __except(EXCEPTION_EXECUTE_HANDLER) {
		/* Fail closed: keep minimal snapshot. */
		RaceResults_BumpFault();
		snap.valid = 1;
		snap.status = status;
		snap.place = (playerPlace > 0) ? playerPlace : 0;
		snap.totalMs = totalMs;
		snap.participantCount = 1;
		snap.slots[0].used = 1;
		snap.slots[0].isPlayer = 1;
		snap.slots[0].finished = (status == RACE_RESULT_FINISHED) ? 1 : 0;
		snap.slots[0].totalMs = (status == RACE_RESULT_FINISHED) ? totalMs : 0;
		snap.slots[0].progress01 = (status == RACE_RESULT_FINISHED) ? 1.0f : 0.0f;
		snap.slots[0].place = (snap.place > 0) ? snap.place : 1;
		RaceResults_CopyStr(snap.slots[0].id, sizeof(snap.slots[0].id), "player");
		RaceResults_CopyStr(snap.raceId, sizeof(snap.raceId), (raceId != NULL) ? raceId : "");
		RaceResults_CopyStr(snap.modeName, sizeof(snap.modeName), (modeName != NULL && modeName[0]) ? modeName : RaceResults_ModeNameLocal(mode));
		if(dbglog_first("RaceResultFault"))
			RaceResults_Log("[Race] result fault where=build");
	}

	*out = snap;
}

static const char* RaceResults_ModeNameLocal(int mode)
{
	/* Mirror RaceMode names (race_internal.h / RaceMode). */
	switch(mode){
	case RACE_MODE_SPRINT:       return "sprint";
	case RACE_MODE_CIRCUIT:      return "circuit";
	case RACE_MODE_TIMETRIAL:    return "timetrial";
	case RACE_MODE_POINTTOPOINT: return "pointtopoint";
	case RACE_MODE_TOURNAMENT:   return "tournament";
	case RACE_MODE_PINKSLIP:     return "pinkslip";
	case RACE_MODE_CLUB:         return "club";
	default:                     return "unknown";
	}
}

void RaceResults_Reset(void)
{
	unsigned int gen = RaceResults_NextGen(g_raceResults.generation);
	int builds = g_raceResults.builds;
	int faults = g_raceResults.faults;
	memset(&g_raceResults, 0, sizeof(g_raceResults));
	g_raceResults.generation = gen;
	g_raceResults.builds = builds;
	g_raceResults.faults = faults;
	g_raceResults.lastStatus = RACE_RESULT_NONE;
	g_raceResults.snapshot.generation = gen;
}

int RaceResults_CaptureFinish(const char* raceId, int mode, const char* modeName,
                               int lapCount, int playerPlace, unsigned int totalMs)
{
	RaceResultsSnapshot snap;
	RaceResults_ClearSnapshot(&snap);
	RaceResults_BuildSnapshot(&snap, RACE_RESULT_FINISHED,
	                          raceId, mode, (modeName != NULL && modeName[0]) ? modeName : RaceResults_ModeNameLocal(mode),
	                          lapCount, playerPlace, totalMs);
	g_raceResults.snapshot = snap;
	g_raceResults.generation = snap.generation;
	g_raceResults.lastStatus = RACE_RESULT_FINISHED;
	if(g_raceResults.builds < 0x3FFFFFFF) g_raceResults.builds++;

	RaceResults_Log("[Race] result id=%s place=%d time=%.2f best_lap=%.2f laps=%d cps=%d",
	                g_raceResults.snapshot.raceId[0] ? g_raceResults.snapshot.raceId : "none",
	                g_raceResults.snapshot.place,
	                (double)g_raceResults.snapshot.totalMs / 1000.0,
	                (double)g_raceResults.snapshot.bestLapMs / 1000.0,
	                g_raceResults.snapshot.lapsCompleted,
	                g_raceResults.snapshot.checkpointCount);
	return 1;
}

int RaceResults_CaptureAbort(const char* raceId, int mode, const char* modeName,
                              int lapCount, unsigned int totalMs)
{
	RaceResultsSnapshot snap;
	RaceResults_ClearSnapshot(&snap);
	RaceResults_BuildSnapshot(&snap, RACE_RESULT_ABORTED,
	                          raceId, mode, (modeName != NULL && modeName[0]) ? modeName : RaceResults_ModeNameLocal(mode),
	                          lapCount, 0, totalMs);
	g_raceResults.snapshot = snap;
	g_raceResults.generation = snap.generation;
	g_raceResults.lastStatus = RACE_RESULT_ABORTED;
	if(g_raceResults.builds < 0x3FFFFFFF) g_raceResults.builds++;

	RaceResults_Log("[Race] result id=%s place=0 time=%.2f best_lap=%.2f laps=%d cps=%d",
	                g_raceResults.snapshot.raceId[0] ? g_raceResults.snapshot.raceId : "none",
	                (double)g_raceResults.snapshot.totalMs / 1000.0,
	                (double)g_raceResults.snapshot.bestLapMs / 1000.0,
	                g_raceResults.snapshot.lapsCompleted,
	                g_raceResults.snapshot.checkpointCount);
	return 1;
}

const RaceResultsSnapshot* RaceResults_GetSnapshot(void)
{
	return &g_raceResults.snapshot;
}

const RaceResultsState* RaceResults_GetState(void)
{
	return &g_raceResults;
}

int RaceResults_GetVersion(void)
{
	return RACE_RESULTS_API_VERSION;
}

int RaceResults_GetPlace(void)
{
	return g_raceResults.snapshot.place;
}

unsigned int RaceResults_GetTotalMs(void)
{
	return g_raceResults.snapshot.totalMs;
}

unsigned int RaceResults_GetBestLapMs(void)
{
	return g_raceResults.snapshot.bestLapMs;
}

const char* RaceResults_GetRaceId(void)
{
	if(g_raceResults.snapshot.raceId[0] == '\0') return "";
	return g_raceResults.snapshot.raceId;
}
