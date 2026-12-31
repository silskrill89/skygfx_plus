// R04 race core loop entry + dev start/finish helpers.
// R15: place-aware finish stores results snapshot; cleanup on abort/reset.
// See race_core.h and docs/reports/race-R04-core-hooks.md / race-R15-ranking.md.
//
// Hardening notes: fixed static POD state, no heap, no per-frame logging,
// no heap per frame, dt sanitised (NaN/negative rejected, hitch clamped),
// timer carried as whole ms across frames (no per-frame truncation loss).

#include "race_core.h"
#include "race_state.h"
#include "race_results.h"
#include "race_gate.h"
#include "race_progress.h"
#include "race_rewards.h"
#include "../skygfx.h"

#include <stdio.h>
#include <string.h>

static RaceCoreStats g_raceCoreStats;
static double g_raceCoreCarryMs;

static void RaceCore_CopyId(char* dst, size_t cap, const char* src)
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

static int RaceCore_LiveGateOpen(void)
{
	return (config != NULL && config->raceEnable != 0 && config->legacyFaithful == 0) ? 1 : 0;
}

// R17/R19 finish callback: report-only reward ledger + progress record/save.
// All paths are gated on config && raceEnable && !legacyFaithful (disabled =
// zero I/O); each call is SEH-fenced so a fault fails closed and is receipted
// once without aborting the R04/R15 finish transition.
static void RaceCore_OnRaceFinished(const char* raceId, int place, unsigned int elapsedMs)
{
	char id[RACE_ID_LEN];
	RaceProgressResult pr;
	int rewardFault = 0;
	int progressFault = 0;

	if(!RaceCore_LiveGateOpen()) return;
	if(raceId == NULL || raceId[0] == '\0') return;
	RaceCore_CopyId(id, sizeof(id), raceId);
	if(id[0] == '\0') return;

	// R19: report-only reward ledger (no game-money reads/writes).
	__try {
		(void)RaceRewards_OnRaceFinished(id, place, elapsedMs);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		rewardFault = 1;
	}
	if(rewardFault && dbglog_first("RaceRewardFinishFault"))
		dbglog("[Race] reward fault where=finish id=%s reason=seh", id);

	// R17: record race result (best time/place, points, completions) + save
	// changed progress (atomic/checksummed; Save is a no-op when unchanged).
	memset(&pr, 0, sizeof(pr));
	pr.slot = -1;
	__try {
		pr = RaceProgress_RecordRaceResult(id, place, elapsedMs, -1);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		progressFault = 1;
		memset(&pr, 0, sizeof(pr));
		pr.slot = -1;
	}
	if(progressFault){
		if(dbglog_first("RaceProgressRecordFault"))
			dbglog("[Race] progress fault where=record id=%s reason=seh", id);
		return;
	}
	if(pr.slot < 0){
		if(dbglog_first("RaceProgressRecordSkip"))
			dbglog("[Race] progress skip id=%s reason=unavailable", id);
		return;
	}
	dbglog("[Race] progress record id=%s place=%d updated=%d best_ms=%u best_place=%u points=%u",
	       id, place, pr.updated ? 1 : 0, pr.bestTimeMs, pr.bestPlace, pr.points);
	if(RaceProgress_IsEnabled()){
		__try {
			(void)RaceProgress_Save();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			if(dbglog_first("RaceProgressSaveFault"))
				dbglog("[Race] progress fault where=save id=%s reason=seh", id);
		}
	}
}

int RaceCore_StartRace(const char* raceId)
{
	const RaceSessionState* st;
	char id[RACE_ID_LEN];

	if(!RaceState_IsEnabled() || !RaceState_IsLoaded()){
		RaceCore_CopyId(id, sizeof(id), raceId);
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceStartSkipNoData"))
			dbglog("[Race] start skip id=%s reason=data_unavailable", id[0] ? id : "none");
		return 0;
	}
	RaceCore_CopyId(id, sizeof(id), raceId);
	if(id[0] == '\0'){
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceStartSkipNoId"))
			dbglog("[Race] start skip id=none reason=no_id");
		return 0;
	}
	// R17/R19/R20 live config gate (fail-closed; direct callers included).
	if(!RaceCore_LiveGateOpen()){
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceStartSkipGateClosed"))
			dbglog("[Race] start skip id=%s reason=gate_closed", id);
		return 0;
	}
	// R20: unlock gate (story mode 0 is fail-closed locked until a provable
	// LS-done latch exists; mode 1 = always unlocked dev override). Keeping
	// locked races from starting also gates R07/R08/R09 marker visibility,
	// which is driven by an active R10 session.
	if(!RaceGate_IsUnlocked()){
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceStartSkipGateLocked"))
			dbglog("[Race] gate blocked id=%s reason=gate_locked", id);
		return 0;
	}
	/* Fresh result snapshot for a new session (cleanup previous stale result). */
	RaceResults_Reset();
	if(!RaceState_Arm(id) || !RaceState_BeginCountdown() || !RaceState_BeginRunning()){
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceStartSkipState"))
			dbglog("[Race] start skip id=%s reason=invalid_or_busy", id);
		return 0;
	}
	g_raceCoreCarryMs = 0.0;
	g_raceCoreStats.starts++;
	st = RaceState_GetState();
	// cls is the selected class slot; class roster/dispatch lands in R10/R12,
	// so the dev start receipt reports cls=0 (unresolved) for now.
	dbglog("[Race] start id=%s mode=%s cls=0",
	       st ? st->raceId : id,
	       st ? st->modeName : "unknown");
	return 1;
}

int RaceCore_FinishRace(int place)
{
	const RaceSessionState* st = RaceState_GetState();
	const RaceResultsSnapshot* snap = NULL;
	char id[RACE_ID_LEN];
	char modeName[RACE_MODE_LEN];
	unsigned int elapsed;
	int p = place;
	int mode = RACE_MODE_UNKNOWN;
	int lapCount = 1;

	if(st == NULL || st->phase != RACE_PHASE_RUNNING){
		g_raceCoreStats.rejected++;
		if(dbglog_first("RaceFinishSkipNotRunning"))
			dbglog("[Race] finish skip reason=not_running");
		return 0;
	}
	if(p < 0) p = 0;
	if(p > 999) p = 999;
	RaceCore_CopyId(id, sizeof(id), st->raceId);
	RaceCore_CopyId(modeName, sizeof(modeName), st->modeName);
	mode = st->mode;
	lapCount = st->lapCount;
	if(lapCount < 1) lapCount = 1;
	elapsed = st->elapsedMs;

	/* R15: capture result snapshot before/with finish. If place is not wired,
	 * snapshot computes a deterministic heuristic (R13 AI progress / R12 count). */
	RaceResults_CaptureFinish(id, mode, modeName, lapCount, p, elapsed);
	snap = RaceResults_GetSnapshot();
	if(snap != NULL && snap->valid){
		if(p <= 0 && snap->place > 0) p = snap->place;
		if(p <= 0) p = 1;
	}

	if(!RaceState_Finish(p)){
		g_raceCoreStats.rejected++;
		return 0;
	}
	g_raceCoreCarryMs = 0.0;
	g_raceCoreStats.finishes++;
	RaceCore_OnRaceFinished(id, p, elapsed);
	dbglog("[Race] finish place=%d time=%.2f", p, (double)elapsed / 1000.0);
	return 1;
}

int RaceCore_AbortRace(void)
{
	const RaceSessionState* st = RaceState_GetState();
	char id[RACE_ID_LEN];
	char modeName[RACE_MODE_LEN];
	unsigned int elapsed = 0;
	int mode = RACE_MODE_UNKNOWN;
	int lapCount = 1;

	if(st == NULL){
		g_raceCoreStats.rejected++;
		return 0;
	}
	RaceCore_CopyId(id, sizeof(id), st->raceId);
	RaceCore_CopyId(modeName, sizeof(modeName), st->modeName);
	mode = st->mode;
	lapCount = st->lapCount;
	if(lapCount < 1) lapCount = 1;
	elapsed = st->elapsedMs;

	if(!RaceState_Abort()){
		g_raceCoreStats.rejected++;
		return 0;
	}
	/* R15: cleanup/result snapshot on abort (bounded, no engine writes). */
	RaceResults_CaptureAbort(id, mode, modeName, lapCount, elapsed);
	g_raceCoreCarryMs = 0.0;
	g_raceCoreStats.aborts++;
	dbglog("[Race] abort id=%s", id[0] ? id : "none");
	dbglog("[Race] abort cleanup id=%s", id[0] ? id : "none");
	return 1;
}

void RaceCore_Tick(float dtSeconds)
{
	double ms;
	unsigned int whole;

	if(!RaceState_IsEnabled() || !RaceState_IsLoaded()) return;
	if(RaceState_GetPhase() != RACE_PHASE_RUNNING) return;
	if(!(dtSeconds > 0.0f)) return;          // rejects NaN / <= 0
	if(dtSeconds > 0.25f) dtSeconds = 0.25f; // clamp hitches / suspended frames
	ms = (double)dtSeconds * 1000.0;
	if(ms > 250.0) ms = 250.0;
	if(ms <= 0.0) return;

	g_raceCoreCarryMs += ms;
	if(g_raceCoreCarryMs < 0.0) g_raceCoreCarryMs = 0.0;
	if(g_raceCoreCarryMs > 1000.0) g_raceCoreCarryMs = 0.0; // bounded carry
	whole = (unsigned int)g_raceCoreCarryMs;
	if(whole > 0u){
		g_raceCoreCarryMs -= (double)whole;
		if(g_raceCoreCarryMs < 0.0) g_raceCoreCarryMs = 0.0;
		if(RaceState_AddElapsedMs(whole))
			g_raceCoreStats.ticks++;
	}
}

void RaceCore_Reset(void)
{
	g_raceCoreCarryMs = 0.0;
	memset(&g_raceCoreStats, 0, sizeof(g_raceCoreStats));
	RaceState_ResetSession();
	RaceResults_Reset();
}

const RaceCoreStats* RaceCore_GetStats(void)
{
	return &g_raceCoreStats;
}

const RaceResultsSnapshot* RaceCore_GetResults(void)
{
	return RaceResults_GetSnapshot();
}

int RaceCore_GetPlace(void)
{
	return RaceResults_GetPlace();
}

unsigned int RaceCore_GetBestLapMs(void)
{
	return RaceResults_GetBestLapMs();
}

const char* RaceCore_GetResultId(void)
{
	return RaceResults_GetRaceId();
}
