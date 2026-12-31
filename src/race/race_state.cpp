// R04 race session state machine + config-gated data load/release.
// See race_state.h for the API contract and docs/reports/race-R04-core-hooks.md.
//
// Hardening notes:
//  - fixed static POD state (.bss); no heap, no C++ objects with destructors in
//    SEH-fenced functions (/Zc:threadSafeInit- safe)
//  - disabled/legacyFaithful path performs zero file reads and zero gameplay
//    work (store cleared, state zeroed, one-shot skip receipt)
//  - RaceData_LoadAll is wrapped in an outer SEH fence (it also fences its own
//    I/O); a fault fails closed and clears any partial state
//  - bounded copies everywhere; no writes to game memory; no engine pointers.

#include "race_state.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

// Global session state (POD, zero-init .bss; no constructors).
static RaceSessionState g_raceState;

static void RaceState_Log(const char* fmt, ...)
{
	char buf[384];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceState_CopyStr(char* dst, size_t cap, const char* src)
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

static void RaceState_ZeroAll(void)
{
	memset(&g_raceState, 0, sizeof(g_raceState));
	g_raceState.raceIndex = -1;
	g_raceState.phase = RACE_PHASE_IDLE;
	g_raceState.loadPhase = RACE_LOAD_NONE;
	g_raceState.mode = RACE_MODE_UNKNOWN;
}

static void RaceState_ResetSessionInner(void)
{
	int enabled = g_raceState.enabled;
	int loaded = g_raceState.loaded;
	int loadPhase = g_raceState.loadPhase;
	memset(&g_raceState, 0, sizeof(g_raceState));
	g_raceState.enabled = enabled;
	g_raceState.loaded = loaded;
	g_raceState.loadPhase = loadPhase;
	g_raceState.raceIndex = -1;
	g_raceState.phase = RACE_PHASE_IDLE;
	g_raceState.mode = RACE_MODE_UNKNOWN;
}

static int RaceState_FindRaceIndex(const char* id)
{
	int n, i;
	if(id == NULL || id[0] == '\0') return -1;
	n = RaceData_GetRaceCount();
	if(n < 0) return -1;
	if(n > RACE_MAX_RACES) n = RACE_MAX_RACES;
	for(i = 0; i < n; i++){
		const RaceDef* d = RaceData_GetRace(i);
		if(d != NULL && d->valid && RaceData_StrEqI(d->id, id))
			return i;
	}
	return -1;
}

int RaceState_LoadData(const char* gameDir, const char* raceDataDir)
{
	int rc = -1;
	char dir[64];

	RaceData_Release();
	RaceState_ZeroAll();
	g_raceState.enabled = 1;

	// Resolve raceDataDir safely: bounded copy, default "race", never trust
	// caller length/termination. RaceData_LoadAll re-validates the component
	// (relative only, no "..", no ":", no control chars/wildcards).
	RaceState_CopyStr(dir, sizeof(dir), (raceDataDir != NULL && raceDataDir[0] != '\0') ? raceDataDir : "race");

	__try {
		rc = RaceData_LoadAll(gameDir, dir);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		RaceData_Release();
		g_raceState.enabled = 1;
		g_raceState.loaded = 0;
		g_raceState.loadPhase = RACE_LOAD_FAILED;
		g_raceState.phase = RACE_PHASE_IDLE;
		g_raceState.raceIndex = -1;
		g_raceState.mode = RACE_MODE_UNKNOWN;
		if(dbglog_first("RaceStateLoadFault"))
			RaceState_Log("[Race] data skip file=<root> reason=seh_fault");
		return -1;
	}

	if(rc < 0){
		// Fatal argument/path error: fail closed, keep no partial state.
		RaceData_Release();
		g_raceState.enabled = 1;
		g_raceState.loaded = 0;
		g_raceState.loadPhase = RACE_LOAD_FAILED;
		g_raceState.phase = RACE_PHASE_IDLE;
		g_raceState.raceIndex = -1;
		g_raceState.mode = RACE_MODE_UNKNOWN;
		return -1;
	}

	g_raceState.loaded = RaceData_IsLoaded() ? 1 : 0;
	g_raceState.loadPhase = g_raceState.loaded ? RACE_LOAD_OK : RACE_LOAD_FAILED;
	g_raceState.phase = RACE_PHASE_IDLE;
	g_raceState.raceIndex = -1;
	g_raceState.mode = RACE_MODE_UNKNOWN;
	return rc;
}

int RaceState_LoadFromConfig(const struct Config* cfg, const char* gameDir)
{
	char dir[64];

	if(cfg == NULL){
		RaceData_Release();
		RaceState_ZeroAll();
		g_raceState.loadPhase = RACE_LOAD_DISABLED;
		if(dbglog_first("RaceDataDisabled"))
			RaceState_Log("[Race] data skip file=<root> reason=disabled");
		return 0;
	}
	if(cfg->raceEnable == 0 || cfg->legacyFaithful != 0){
		// Disabled (default) or legacyFaithful: no file I/O, no work.
		RaceData_Release();
		RaceState_ZeroAll();
		g_raceState.loadPhase = RACE_LOAD_DISABLED;
		if(dbglog_first("RaceDataDisabled"))
			RaceState_Log("[Race] data skip file=<root> reason=disabled");
		return 0;
	}

	// Bounded copy even if the Config field were somehow not terminated.
	RaceState_CopyStr(dir, sizeof(dir), cfg->raceDataDir);
	if(dir[0] == '\0')
		RaceState_CopyStr(dir, sizeof(dir), "race");
	return RaceState_LoadData(gameDir, dir);
}

int RaceState_Reload(const struct Config* cfg, const char* gameDir)
{
	return RaceState_LoadFromConfig(cfg, gameDir);
}

void RaceState_Release(void)
{
	if(g_raceState.enabled || g_raceState.loaded){
		if(dbglog_first("RaceStateUnload"))
			RaceState_Log("[Race] state unload");
	}
	RaceData_Release();
	RaceState_ZeroAll();
}

void RaceState_ResetSession(void)
{
	RaceState_ResetSessionInner();
}

int RaceState_IsEnabled(void)
{
	return g_raceState.enabled ? 1 : 0;
}

int RaceState_IsLoaded(void)
{
	return g_raceState.loaded ? 1 : 0;
}

int RaceState_GetLoadPhase(void)
{
	return g_raceState.loadPhase;
}

const RaceSessionState* RaceState_GetState(void)
{
	return &g_raceState;
}

int RaceState_GetPhase(void)
{
	return g_raceState.phase;
}

int RaceState_GetRaceIndex(void)
{
	if(!g_raceState.enabled || g_raceState.raceIndex < 0) return -1;
	return g_raceState.raceIndex;
}

int RaceState_GetMode(void)
{
	return g_raceState.mode;
}

int RaceState_GetElapsedMs(void)
{
	return (int)g_raceState.elapsedMs;
}

int RaceState_GetCheckpointCount(void)
{
	return g_raceState.checkpointCount;
}

int RaceState_GetLap(void)
{
	return g_raceState.lap;
}

int RaceState_GetLapCount(void)
{
	return g_raceState.lapCount;
}

const char* RaceState_GetRaceId(void)
{
	if(g_raceState.raceId[0] == '\0') return "";
	return g_raceState.raceId;
}

const char* RaceState_CurrentRaceTitle(void)
{
	const RaceDef* def;
	if(!g_raceState.enabled || !g_raceState.loaded) return NULL;
	if(g_raceState.raceIndex < 0) return NULL;
	def = RaceData_GetRace(g_raceState.raceIndex);
	if(def == NULL || !def->valid) return NULL;
	return def->title;
}

int RaceState_Arm(const char* raceId)
{
	const RaceDef* def;
	const RaceRoute* route;
	int idx;

	if(!g_raceState.enabled || !g_raceState.loaded) return 0;
	if(g_raceState.phase == RACE_PHASE_ARMED ||
	   g_raceState.phase == RACE_PHASE_COUNTDOWN ||
	   g_raceState.phase == RACE_PHASE_RUNNING)
		return 0;
	idx = RaceState_FindRaceIndex(raceId);
	if(idx < 0) return 0;
	def = RaceData_GetRace(idx);
	if(def == NULL || !def->valid) return 0;

	RaceState_ResetSessionInner();
	g_raceState.raceIndex = idx;
	RaceState_CopyStr(g_raceState.raceId, sizeof(g_raceState.raceId), def->id);
	RaceState_CopyStr(g_raceState.modeName, sizeof(g_raceState.modeName), def->modeName);
	g_raceState.mode = def->mode;
	g_raceState.lapCount = (def->laps > 0) ? def->laps : 1;
	g_raceState.lap = 0;
	route = RaceData_FindRoute(def->routeId);
	g_raceState.checkpointCount = (route != NULL && route->valid) ? route->checkpointCount : 0;
	g_raceState.checkpointIndex = 0;
	g_raceState.phase = RACE_PHASE_ARMED;
	return 1;
}

int RaceState_BeginCountdown(void)
{
	if(g_raceState.phase != RACE_PHASE_ARMED) return 0;
	g_raceState.phase = RACE_PHASE_COUNTDOWN;
	return 1;
}

int RaceState_BeginRunning(void)
{
	if(g_raceState.phase != RACE_PHASE_COUNTDOWN) return 0;
	g_raceState.phase = RACE_PHASE_RUNNING;
	g_raceState.startCount++;
	g_raceState.elapsedMs = 0;
	g_raceState.lapStartMs = 0;
	g_raceState.lastSplitMs = 0;
	return 1;
}

int RaceState_Finish(int place)
{
	if(g_raceState.phase != RACE_PHASE_RUNNING) return 0;
	if(place < 0) place = 0;
	if(place > 999) place = 999;
	g_raceState.place = place;
	g_raceState.phase = RACE_PHASE_FINISHED;
	g_raceState.finishCount++;
	return 1;
}

int RaceState_Abort(void)
{
	if(g_raceState.phase != RACE_PHASE_ARMED &&
	   g_raceState.phase != RACE_PHASE_COUNTDOWN &&
	   g_raceState.phase != RACE_PHASE_RUNNING)
		return 0;
	g_raceState.phase = RACE_PHASE_ABORTED;
	g_raceState.abortCount++;
	return 1;
}

int RaceState_AddElapsedMs(unsigned int ms)
{
	if(g_raceState.phase != RACE_PHASE_RUNNING) return 0;
	if(ms > 60000u) ms = 60000u;
	if(g_raceState.elapsedMs >= RACE_SESSION_ELAPSED_CAP_MS - ms)
		g_raceState.elapsedMs = RACE_SESSION_ELAPSED_CAP_MS;
	else
		g_raceState.elapsedMs += ms;
	return 1;
}

const char* RaceState_PhaseName(int phase)
{
	switch(phase){
	case RACE_PHASE_IDLE:      return "idle";
	case RACE_PHASE_ARMED:     return "armed";
	case RACE_PHASE_COUNTDOWN: return "countdown";
	case RACE_PHASE_RUNNING:   return "running";
	case RACE_PHASE_FINISHED:  return "finished";
	case RACE_PHASE_ABORTED:   return "aborted";
	default:                   return "unknown";
	}
}

const char* RaceState_LoadPhaseName(int loadPhase)
{
	switch(loadPhase){
	case RACE_LOAD_NONE:     return "none";
	case RACE_LOAD_DISABLED: return "disabled";
	case RACE_LOAD_OK:       return "ok";
	case RACE_LOAD_FAILED:   return "failed";
	default:                 return "unknown";
	}
}
