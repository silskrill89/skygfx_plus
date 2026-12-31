// R10 race mode dispatch: sprint / circuit laps / time trial / point-to-point.
// See race_modes.h and docs/reports/race-R10-modes.md.
//
// Hardening notes:
//  - fixed static POD state (.bss); no heap, no C++ objects with destructors in
//    SEH-fenced functions (/Zc:threadSafeInit- safe), no std::
//  - config gate (config && raceEnable && !legacyFaithful) enforced at Begin,
//    Tick, Finish and gated in main_scene.cpp call sites; disabled path does
//    zero work (no lookups, no logs per frame)
//  - mode validated/resolved at Begin; unknown/tournament/pinkslip/club fall
//    back to sprint-like (mode=sprint, laps=1); circuit laps from def->laps
//    clamped 1..RACE_CP_MAX_LAPS (64); other modes single-pass (laps=1)
//  - balanced state: failed checkpoint reset after a started race aborts the
//    core; abort/finish are idempotent; Reset clears R06 + mode state
//  - bounded one-shot/change receipts only; no per-frame logging
//  - SEH-fenced RaceData lookups, Tick core, Finish and Abort; faults fail
//    closed (one-shot [Race] mode fault where=...)

#include "race_modes.h"
#include "race_state.h"
#include "race_core.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static RaceModesState g_raceModes;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

static void RaceModes_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceModes_CopyStr(char* dst, size_t cap, const char* src)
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

static int RaceModes_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static int RaceModes_Finite3(float x, float y, float z)
{
	return RaceModes_FiniteF(x) && RaceModes_FiniteF(y) && RaceModes_FiniteF(z);
}

static int RaceModes_GateOpen(void)
{
	return (config != NULL && config->raceEnable != 0 && config->legacyFaithful == 0) ? 1 : 0;
}

static void RaceModes_Bump(int* counter)
{
	if(counter == NULL) return;
	if(*counter < RACE_MODES_COUNT_CAP) (*counter)++;
}

// ---------------------------------------------------------------------------
// Receipts (bounded: one-shot skip/fault per reason/site, change-only dispatch)
// ---------------------------------------------------------------------------

static void RaceModes_EmitSkip(int reason, const char* id)
{
	unsigned int bit;
	if(reason <= RACE_MODES_SKIP_NONE || reason >= RACE_MODES_SKIP_COUNT) return;
	bit = 1u << (unsigned)(reason - 1);
	if((unsigned)g_raceModes.skipMask & bit) return;
	g_raceModes.skipMask = (int)((unsigned)g_raceModes.skipMask | bit);
	g_raceModes.lastSkipReason = reason;
	RaceModes_Bump(&g_raceModes.skipCount);
	RaceModes_Log("[Race] mode skip id=%s reason=%s",
	              (id != NULL && id[0] != '\0') ? id : "none",
	              RaceModes_SkipReasonName(reason));
}

static void RaceModes_EmitFault(int site)
{
	unsigned int bit;
	static const char* const kNames[RACE_MODES_FAULT_COUNT] = {
		"begin", "tick", "finish", "abort"
	};
	if(site < 0 || site >= RACE_MODES_FAULT_COUNT) return;
	bit = 1u << (unsigned)site;
	if((unsigned)g_raceModes.faultMask & bit) return;
	g_raceModes.faultMask = (int)((unsigned)g_raceModes.faultMask | bit);
	RaceModes_Bump(&g_raceModes.faultCount);
	RaceModes_Log("[Race] mode fault where=%s", kNames[site]);
}

static void RaceModes_EmitDispatch(const char* id, int mode, int laps, int ok)
{
	const char* nameId = (id != NULL && id[0] != '\0') ? id : "none";
	int okv = ok ? 1 : 0;

	// Change-only signature: repeated identical dispatch outcomes do not flood.
	if(g_raceModes.dispatchSigValid &&
	   g_raceModes.lastDispatchOk == okv &&
	   g_raceModes.lastDispatchMode == mode &&
	   g_raceModes.lastDispatchLaps == laps &&
	   strncmp(g_raceModes.lastDispatchId, nameId, RACE_ID_LEN - 1) == 0)
		return;
	if(g_raceModes.dispatchReceipts >= RACE_MODES_DISPATCH_RECEIPTS_MAX)
		return;

	g_raceModes.dispatchSigValid = 1;
	g_raceModes.lastDispatchOk = okv;
	g_raceModes.lastDispatchMode = mode;
	g_raceModes.lastDispatchLaps = laps;
	RaceModes_CopyStr(g_raceModes.lastDispatchId, sizeof(g_raceModes.lastDispatchId), nameId);
	g_raceModes.dispatchReceipts++;

	RaceModes_Log("[Race] mode dispatch id=%s mode=%s laps=%d ok=%d",
	              nameId, RaceModes_ModeName(mode), laps, okv);
}

// ---------------------------------------------------------------------------
// Mode resolution
// ---------------------------------------------------------------------------

int RaceModes_ResolveMode(int rawMode, int rawLaps, int* outMode, int* outLaps)
{
	int mode = RACE_MODE_SPRINT;
	int laps = 1;

	if(outMode == NULL || outLaps == NULL) return 0;

	switch(rawMode){
	case RACE_MODE_CIRCUIT:
		mode = RACE_MODE_CIRCUIT;
		laps = rawLaps;
		if(laps < 1) laps = 1;
		if(laps > RACE_MODES_MAX_LAPS) laps = RACE_MODES_MAX_LAPS;
		break;
	case RACE_MODE_SPRINT:
	case RACE_MODE_TIMETRIAL:
	case RACE_MODE_POINTTOPOINT:
		mode = rawMode;
		laps = 1;
		break;
	case RACE_MODE_UNKNOWN:
	case RACE_MODE_TOURNAMENT:
	case RACE_MODE_PINKSLIP:
	case RACE_MODE_CLUB:
	default:
		// Unsupported / unknown modes dispatch sprint-like (single pass).
		mode = RACE_MODE_SPRINT;
		laps = 1;
		break;
	}
	*outMode = mode;
	*outLaps = laps;
	return 1;
}

const char* RaceModes_ModeName(int mode)
{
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

const char* RaceModes_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_MODES_SKIP_NONE:              return "none";
	case RACE_MODES_SKIP_NO_CONFIG:         return "no_config";
	case RACE_MODES_SKIP_DISABLED:          return "disabled";
	case RACE_MODES_SKIP_NO_ID:             return "no_id";
	case RACE_MODES_SKIP_DATA_UNAVAILABLE:  return "data_unavailable";
	case RACE_MODES_SKIP_NO_RACE:           return "no_race";
	case RACE_MODES_SKIP_NO_ROUTE:          return "no_route";
	case RACE_MODES_SKIP_BUSY:              return "busy";
	case RACE_MODES_SKIP_START_FAILED:      return "start_failed";
	case RACE_MODES_SKIP_CHECKPOINT_FAILED: return "checkpoint_failed";
	case RACE_MODES_SKIP_FAULT:             return "fault";
	case RACE_MODES_SKIP_NOT_ACTIVE:        return "not_active";
	case RACE_MODES_SKIP_ALREADY_FINISHED:  return "already_finished";
	case RACE_MODES_SKIP_GATE_CLOSED:       return "gate_closed";
	case RACE_MODES_SKIP_NO_PLAYER_POS:     return "no_player_pos";
	default:                                return "unknown";
	}
}

// ---------------------------------------------------------------------------
// Session field clear (keeps counters / receipt latches)
// ---------------------------------------------------------------------------

static void RaceModes_ClearSession(void)
{
	g_raceModes.active = 0;
	g_raceModes.finished = 0;
	g_raceModes.aborted = 0;
	g_raceModes.rawMode = RACE_MODE_UNKNOWN;
	g_raceModes.mode = RACE_MODE_UNKNOWN;
	g_raceModes.lapCount = 0;
	g_raceModes.place = RACE_MODES_DEFAULT_PLACE;
	g_raceModes.raceId[0] = '\0';
	g_raceModes.routeId[0] = '\0';
	g_raceModes.carryMs = 0.0;
	g_raceModes.lastLap = 0;
}

// ---------------------------------------------------------------------------
// BeginRace
// ---------------------------------------------------------------------------

int RaceModes_BeginRace(const char* raceId)
{
	char id[RACE_ID_LEN];
	char routeId[RACE_ID_LEN];
	int rawMode = RACE_MODE_UNKNOWN;
	int rawLaps = 0;
	int mode = RACE_MODE_UNKNOWN;
	int laps = 0;
	int skipReason = RACE_MODES_SKIP_NONE;
	int haveDef = 0;
	int routeOk = 0;
	int fault = 0;
	int started = 0;
	int cpOk = 0;

	memset(id, 0, sizeof(id));
	memset(routeId, 0, sizeof(routeId));
	RaceModes_CopyStr(id, sizeof(id), raceId);

	if(id[0] == '\0'){
		skipReason = RACE_MODES_SKIP_NO_ID;
	}else if(!RaceModes_GateOpen()){
		skipReason = (config == NULL) ? RACE_MODES_SKIP_NO_CONFIG : RACE_MODES_SKIP_DISABLED;
	}else if(!RaceState_IsEnabled() || !RaceState_IsLoaded()){
		skipReason = RACE_MODES_SKIP_DATA_UNAVAILABLE;
	}else if(g_raceModes.active && !g_raceModes.finished && !g_raceModes.aborted){
		skipReason = RACE_MODES_SKIP_BUSY;
	}else{
		// Bounded lookup + validation of the RaceDef and its route (SEH).
		__try {
			const RaceDef* def = RaceData_FindRace(id);
			if(def != NULL && def->valid){
				RaceModes_CopyStr(routeId, sizeof(routeId), def->routeId);
				rawMode = def->mode;
				rawLaps = def->laps;
				haveDef = 1;
				if(routeId[0] != '\0'){
					const RaceRoute* route = RaceData_FindRoute(routeId);
					if(route != NULL && route->valid &&
					   route->checkpointCount >= 1 &&
					   route->checkpointCount <= RACE_CP_MAX_POINTS)
						routeOk = 1;
				}
			}
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			fault = 1;
			haveDef = 0;
			routeOk = 0;
			routeId[0] = '\0';
		}
		if(fault){
			skipReason = RACE_MODES_SKIP_FAULT;
		}else if(!haveDef || routeId[0] == '\0'){
			skipReason = RACE_MODES_SKIP_NO_RACE;
		}else{
			// Validate + resolve the mode at Begin.
			RaceModes_ResolveMode(rawMode, rawLaps, &mode, &laps);
			if(!routeOk)
				skipReason = RACE_MODES_SKIP_NO_ROUTE;
		}
	}

	if(skipReason == RACE_MODES_SKIP_NONE){
		started = RaceCore_StartRace(id);
		if(!started)
			skipReason = RACE_MODES_SKIP_START_FAILED;
	}

	if(skipReason == RACE_MODES_SKIP_NONE){
		cpOk = RaceCheckpoints_ResetById(routeId, laps);
		if(!cpOk){
			// Balance: the R04 session is running but no route armed.
			RaceCore_AbortRace();
			skipReason = RACE_MODES_SKIP_CHECKPOINT_FAILED;
		}
	}

	if(skipReason != RACE_MODES_SKIP_NONE){
		RaceModes_Bump(&g_raceModes.rejectCount);
		if(skipReason == RACE_MODES_SKIP_FAULT)
			RaceModes_EmitFault(RACE_MODES_FAULT_BEGIN);
		RaceModes_EmitSkip(skipReason, id);
		RaceModes_EmitDispatch(id, mode, laps, 0);
		return 0;
	}

	// Success: fresh session fields, keep counters/latches.
	RaceModes_ClearSession();
	g_raceModes.active = 1;
	g_raceModes.rawMode = rawMode;
	g_raceModes.mode = mode;
	g_raceModes.lapCount = laps;
	g_raceModes.place = RACE_MODES_DEFAULT_PLACE;
	RaceModes_CopyStr(g_raceModes.raceId, sizeof(g_raceModes.raceId), id);
	RaceModes_CopyStr(g_raceModes.routeId, sizeof(g_raceModes.routeId), routeId);
	g_raceModes.generation++;
	RaceModes_Bump(&g_raceModes.startCount);
	RaceModes_EmitDispatch(id, mode, laps, 1);
	return 1;
}

// ---------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------

int RaceModes_Tick(float dtSeconds, const struct RaceVec3* playerPos)
{
	int ev = RACE_CP_EVENT_NONE;
	int fault = 0;
	int phase;
	float px, py, pz;
	double ms;
	unsigned int whole;

	if(!g_raceModes.active || g_raceModes.aborted) return RACE_CP_EVENT_NONE;
	if(g_raceModes.finished) return RACE_CP_EVENT_NONE;

	if(!RaceModes_GateOpen()){
		// Config rollback / legacyFaithful flip: stop the session fail-closed.
		RaceModes_EmitSkip(RACE_MODES_SKIP_GATE_CLOSED, g_raceModes.raceId);
		RaceModes_Abort();
		return RACE_CP_EVENT_NONE;
	}

	// dt sanitised (NaN / <=0 rejected, hitch clamped to 0.25 s).
	if(!(dtSeconds > 0.0f)) return RACE_CP_EVENT_NONE;
	if(dtSeconds > 0.25f) dtSeconds = 0.25f;
	ms = (double)dtSeconds * 1000.0;
	if(ms > 250.0) ms = 250.0;
	if(ms <= 0.0) return RACE_CP_EVENT_NONE;

	// Sync with the R04 session phase (external abort/finish).
	phase = RaceState_GetPhase();
	if(phase == RACE_PHASE_FINISHED){
		g_raceModes.finished = 1;
		g_raceModes.carryMs = 0.0;
		return RACE_CP_EVENT_NONE;
	}
	if(phase == RACE_PHASE_ABORTED || phase == RACE_PHASE_IDLE){
		g_raceModes.active = 0;
		g_raceModes.aborted = 1;
		g_raceModes.carryMs = 0.0;
		return RACE_CP_EVENT_NONE;
	}
	if(phase != RACE_PHASE_RUNNING)
		return RACE_CP_EVENT_NONE;

	// Sync with the R06 checkpoint state (external abort/finish).
	if(RaceCheckpoints_IsAborted()){
		RaceModes_Abort();
		return RACE_CP_EVENT_NONE;
	}
	if(RaceCheckpoints_IsFinished())
		return RaceModes_OnCheckpointFinish(g_raceModes.place) ? RACE_CP_EVENT_FINISH : RACE_CP_EVENT_NONE;
	if(!RaceCheckpoints_IsActive()){
		// No route armed while the session claims to be running: fail closed.
		RaceModes_Abort();
		return RACE_CP_EVENT_NONE;
	}

	// Position must be finite; otherwise do not advance timers (keeps R04/R06
	// timers in sync) and log one bounded skip.
	if(playerPos == NULL){
		RaceModes_EmitSkip(RACE_MODES_SKIP_NO_PLAYER_POS, g_raceModes.raceId);
		return RACE_CP_EVENT_NONE;
	}
	px = playerPos->x;
	py = playerPos->y;
	pz = playerPos->z;
	if(!RaceModes_Finite3(px, py, pz)){
		RaceModes_EmitSkip(RACE_MODES_SKIP_NO_PLAYER_POS, g_raceModes.raceId);
		return RACE_CP_EVENT_NONE;
	}

	// Whole-ms carry (same rule as R04 RaceCore_Tick; no per-frame loss).
	g_raceModes.carryMs += ms;
	if(!(g_raceModes.carryMs >= 0.0) || g_raceModes.carryMs > 1000.0)
		g_raceModes.carryMs = 0.0;
	whole = (unsigned int)g_raceModes.carryMs;
	if(whole > 0u){
		g_raceModes.carryMs -= (double)whole;
		if(g_raceModes.carryMs < 0.0) g_raceModes.carryMs = 0.0;
	}

	__try {
		RaceCore_Tick(dtSeconds);
		ev = RaceCheckpoints_Update(px, py, pz, whole);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
		ev = RACE_CP_EVENT_NONE;
	}
	if(fault){
		RaceModes_EmitFault(RACE_MODES_FAULT_TICK);
		return RACE_CP_EVENT_NONE;
	}

	RaceModes_Bump(&g_raceModes.tickCount);
	if(ev == RACE_CP_EVENT_ADVANCE){
		RaceModes_Bump(&g_raceModes.advanceEvents);
	}else if(ev == RACE_CP_EVENT_LAP){
		int lap = RaceCheckpoints_GetLap();
		RaceModes_Bump(&g_raceModes.lapEvents);
		g_raceModes.lastLap = (lap > 0) ? (unsigned int)lap : 0u;
		// LAP receipts are emitted by R06 (no duplicate here).
	}else if(ev == RACE_CP_EVENT_FINISH){
		RaceModes_Bump(&g_raceModes.finishEvents);
		RaceModes_OnCheckpointFinish(g_raceModes.place);
	}
	return ev;
}

// ---------------------------------------------------------------------------
// Finish
// ---------------------------------------------------------------------------

int RaceModes_OnCheckpointFinish(int place)
{
	int ok = 0;
	int fault = 0;

	if(!g_raceModes.active || g_raceModes.aborted) return 0;
	if(g_raceModes.finished){
		RaceModes_EmitSkip(RACE_MODES_SKIP_ALREADY_FINISHED, g_raceModes.raceId);
		return 0;
	}
	if(!RaceModes_GateOpen()){
		RaceModes_EmitSkip(RACE_MODES_SKIP_GATE_CLOSED, g_raceModes.raceId);
		return 0;
	}

	if(place < 1) place = 1;
	if(place > RACE_MODES_PLACE_MAX) place = RACE_MODES_PLACE_MAX;

	__try {
		ok = RaceCore_FinishRace(place);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
		ok = 0;
	}
	if(fault){
		RaceModes_EmitFault(RACE_MODES_FAULT_FINISH);
		return 0;
	}
	if(!ok){
		RaceModes_EmitSkip(RACE_MODES_SKIP_NOT_ACTIVE, g_raceModes.raceId);
		return 0;
	}

	g_raceModes.finished = 1;
	g_raceModes.place = place;
	g_raceModes.carryMs = 0.0;
	g_raceModes.generation++;
	RaceModes_Bump(&g_raceModes.finishCount);
	return 1;
}

// ---------------------------------------------------------------------------
// Abort
// ---------------------------------------------------------------------------

int RaceModes_Abort(void)
{
	int cpAborted = 0;
	int coreAborted = 0;
	int fault = 0;

	if(!g_raceModes.active || g_raceModes.aborted) return 0;
	if(g_raceModes.finished){
		RaceModes_EmitSkip(RACE_MODES_SKIP_ALREADY_FINISHED, g_raceModes.raceId);
		return 0;
	}

	__try {
		cpAborted = RaceCheckpoints_Abort();
		coreAborted = RaceCore_AbortRace();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
	}
	if(fault){
		// Fail closed: clear the checkpoint engine and close the session.
		RaceCheckpoints_ResetSelf();
		g_raceModes.active = 0;
		g_raceModes.aborted = 1;
		g_raceModes.carryMs = 0.0;
		g_raceModes.generation++;
		RaceModes_EmitFault(RACE_MODES_FAULT_ABORT);
		return 0;
	}

	g_raceModes.active = 0;
	g_raceModes.aborted = 1;
	g_raceModes.carryMs = 0.0;
	g_raceModes.generation++;
	if(cpAborted || coreAborted){
		RaceModes_Bump(&g_raceModes.abortCount);
		return 1;
	}
	// Neither subsystem had an active state (already torn down externally):
	// clear the checkpoint engine anyway so no stale route remains armed.
	RaceCheckpoints_ResetSelf();
	return 0;
}

// ---------------------------------------------------------------------------
// Reset (init/shutdown)
// ---------------------------------------------------------------------------

void RaceModes_Reset(void)
{
	// Clear the R06 route state; then drop all mode state + receipt latches.
	RaceCheckpoints_ResetSelf();
	memset(&g_raceModes, 0, sizeof(g_raceModes));
	g_raceModes.rawMode = RACE_MODE_UNKNOWN;
	g_raceModes.mode = RACE_MODE_UNKNOWN;
	g_raceModes.place = RACE_MODES_DEFAULT_PLACE;
	g_raceModes.lastSkipReason = RACE_MODES_SKIP_NONE;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

const RaceModesState* RaceModes_GetState(void)
{
	return &g_raceModes;
}

int RaceModes_GetVersion(void)
{
	return RACE_MODES_API_VERSION;
}

int RaceModes_IsActive(void)
{
	return g_raceModes.active ? 1 : 0;
}

int RaceModes_IsRunning(void)
{
	return (g_raceModes.active && !g_raceModes.finished && !g_raceModes.aborted) ? 1 : 0;
}

int RaceModes_IsFinished(void)
{
	return g_raceModes.finished ? 1 : 0;
}

int RaceModes_IsAborted(void)
{
	return g_raceModes.aborted ? 1 : 0;
}

int RaceModes_GetMode(void)
{
	return g_raceModes.mode;
}

int RaceModes_GetRawMode(void)
{
	return g_raceModes.rawMode;
}

int RaceModes_GetLapCount(void)
{
	return g_raceModes.lapCount;
}

int RaceModes_GetLap(void)
{
	int lap = RaceCheckpoints_GetLap();
	if(lap < 0) lap = 0;
	return lap;
}

int RaceModes_GetPlace(void)
{
	return g_raceModes.place;
}

const char* RaceModes_GetRaceId(void)
{
	if(g_raceModes.raceId[0] == '\0') return "";
	return g_raceModes.raceId;
}

const char* RaceModes_GetRouteId(void)
{
	if(g_raceModes.routeId[0] == '\0') return "";
	return g_raceModes.routeId;
}

// ---------------------------------------------------------------------------
// Link anchor: keeps RaceModes_BeginRace + its bounded dispatch receipt in the
// ASI until the in-game entry trigger (R07/R20) references BeginRace directly
// (otherwise /OPT:REF dead-strips an unreferenced entry point, as R04-R09
// observed). Never called at runtime.
// ---------------------------------------------------------------------------

typedef int (*RaceModesBeginFn)(const char*);
static RaceModesBeginFn volatile g_raceModesAnchorBegin = RaceModes_BeginRace;

extern "C" int RaceModes_LinkAnchor(void);
#pragma comment(linker, "/INCLUDE:_RaceModes_LinkAnchor")
extern "C" int RaceModes_LinkAnchor(void)
{
	if(g_raceModesAnchorBegin != NULL)
		return RaceModes_GetVersion() + 1;
	return RaceModes_GetVersion();
}
