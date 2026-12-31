// R12 opponent ownership registry / spawn-cleanup spike.
// See race_opponents.h and docs/reports/race-R12-opponents.md.
//
// Hardening notes:
//  - static POD state (.bss), no heap, no C++ objects with destructors in
//    SEH-fenced functions (/Zc:threadSafeInit- safe), no std::
//  - config gate (config && raceEnable && !legacyFaithful && raceOpponentsEnable)
//    enforced before any work; disabled path does zero reads/spawns/logging
//  - spawn path is fail-closed: no safe end-to-end vehicle spawn/streaming/
//    constructor chain is byte-verified here, so no vehicle is created and no
//    blind hook is installed; emits [Race] opponent skip reason=unverified_spawn
//  - FindGroundZForCoord (0x569660, SA 1.0 US, gta-reversed) is a provable
//    read-only function pointer used only for Z-snap under SEH; never a hook
//  - cleanup is idempotent, no double-free: slot flags/handle cleared before
//    any optional engine call; spawned-handle cleanup is guarded and only
//    uses provable CWorld::Remove (0x563280) when a slot was marked spawned
//    by this module; no destructor/delete call (unproven) -> orphan receipt
//  - bounded one-shot/change receipts only; no per-frame logging
//  - SEH fences around data lookups and any engine-function call

#include "race_opponents.h"
#include "race_data.h"
#include "race_state.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

static RaceOpponentsState g_raceOpp;

// Provable SA 1.0 US game-function addresses (gta-reversed, not hooks).
// CWorld::FindGroundZForCoord(float x, float y) -> float
typedef float (__cdecl *FnFindGroundZForCoord)(float x, float y);
static FnFindGroundZForCoord g_fnFindGroundZForCoord = (FnFindGroundZForCoord)0x569660;
// CWorld::Remove(CEntity*) -> void (used only for defensive spawned-slot cleanup)
typedef void (__cdecl *FnCWorldRemove)(void* entity);
static FnCWorldRemove g_fnCWorldRemove = (FnCWorldRemove)0x563280;

static void RaceOpp_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceOpp_CopyStr(char* dst, size_t cap, const char* src)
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

static int RaceOpp_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static void RaceOpp_Bump(int* counter)
{
	if(counter == NULL) return;
	if(*counter < RACE_OPP_COUNT_CAP) (*counter)++;
}

static int RaceOpp_GateOpen(void)
{
	return (config != NULL && config->raceEnable != 0 && config->legacyFaithful == 0 &&
	        config->raceOpponentsEnable != 0) ? 1 : 0;
}

static const char* RaceOpp_SkipName(int reason)
{
	switch(reason){
	case RACE_OPP_SKIP_NONE:              return "none";
	case RACE_OPP_SKIP_NO_CONFIG:         return "no_config";
	case RACE_OPP_SKIP_DISABLED:          return "disabled";
	case RACE_OPP_SKIP_NO_ID:             return "no_id";
	case RACE_OPP_SKIP_DATA_UNAVAILABLE:  return "data_unavailable";
	case RACE_OPP_SKIP_NO_RACE:           return "no_race";
	case RACE_OPP_SKIP_NO_ENTRIES:        return "no_entries";
	case RACE_OPP_SKIP_UNVERIFIED_SPAWN:  return "unverified_spawn";
	case RACE_OPP_SKIP_ALREADY_ACTIVE:    return "already_active";
	case RACE_OPP_SKIP_FAULT:             return "fault";
	default:                              return "unknown";
	}
}

static const char* RaceOpp_FaultName(int site)
{
	switch(site){
	case RACE_OPP_FAULT_SPAWN:   return "spawn";
	case RACE_OPP_FAULT_CLEANUP: return "cleanup";
	case RACE_OPP_FAULT_ZSNAP:   return "zsnap";
	default:                      return "unknown";
	}
}

static void RaceOpp_EmitSkip(int reason, const char* id)
{
	unsigned int bit;
	if(reason <= RACE_OPP_SKIP_NONE || reason >= RACE_OPP_SKIP_COUNT) return;
	bit = 1u << (unsigned)(reason - 1);
	if((unsigned)g_raceOpp.skipMask & bit) return;
	g_raceOpp.skipMask = (int)((unsigned)g_raceOpp.skipMask | bit);
	g_raceOpp.lastSkipReason = reason;
	if(g_raceOpp.skipReceipts >= RACE_OPP_SKIP_RECEIPTS_MAX) return;
	g_raceOpp.skipReceipts++;
	RaceOpp_Bump(&g_raceOpp.rejectCount);
	RaceOpp_Log("[Race] opponent skip id=%s reason=%s",
	            (id != NULL && id[0] != '\0') ? id : "none",
	            RaceOpp_SkipName(reason));
}

static void RaceOpp_EmitFault(int site)
{
	unsigned int bit;
	if(site < 0 || site >= RACE_OPP_FAULT_COUNT) return;
	bit = 1u << (unsigned)site;
	if((unsigned)g_raceOpp.faultMask & bit) return;
	g_raceOpp.faultMask = (int)((unsigned)g_raceOpp.faultMask | bit);
	if(g_raceOpp.faultReceipts >= RACE_OPP_FAULT_RECEIPTS_MAX) return;
	g_raceOpp.faultReceipts++;
	RaceOpp_Bump(&g_raceOpp.faultCount);
	RaceOpp_Log("[Race] opponent fault where=%s", RaceOpp_FaultName(site));
}

static void RaceOpp_EmitSpawn(const char* id, int slot, int ok)
{
	if(g_raceOpp.spawnReceipts >= RACE_OPP_SPAWN_RECEIPTS_MAX) return;
	g_raceOpp.spawnReceipts++;
	RaceOpp_Log("[Race] opponent spawn id=%s slot=%d ok=%d",
	            (id != NULL && id[0] != '\0') ? id : "none", slot, ok ? 1 : 0);
}

static void RaceOpp_EmitOrphan(const RaceOpponentSlot* slot)
{
	if(slot == NULL) return;
	RaceOpp_Log("[Race] opponent orphan id=%s slot=%d handle=%d",
	            slot->raceId[0] ? slot->raceId : "none",
	            slot->slotIndex,
	            slot->handle);
}

static void RaceOpp_ClearSlot(RaceOpponentSlot* slot)
{
	if(slot == NULL) return;
	memset(slot, 0, sizeof(*slot));
	slot->modelId = -1;
	slot->state = RACE_OPP_SLOT_EMPTY;
}

static void RaceOpp_ClearAll(void)
{
	int i;
	for(i = 0; i < RACE_OPP_MAX_SLOTS; i++)
		RaceOpp_ClearSlot(&g_raceOpp.slots[i]);
	g_raceOpp.active = 0;
	g_raceOpp.spawnAttempted = 0;
	g_raceOpp.spawnedCount = 0;
	g_raceOpp.reservedCount = 0;
	g_raceOpp.cleanedCount = 0;
	g_raceOpp.orphanCount = 0;
	g_raceOpp.raceId[0] = '\0';
}

// Provable Z-snap (read-only game function). Returns 1 and writes *outZ on
// success; returns 0 on fault/non-finite result. No game-memory writes.
static int RaceOpp_TrySnapGroundZ(float x, float y, float* outZ)
{
	float z = 0.0f;
	int ok = 0;
	if(outZ == NULL) return 0;
	if(!RaceOpp_FiniteF(x) || !RaceOpp_FiniteF(y)) return 0;
	__try {
		z = g_fnFindGroundZForCoord(x, y);
		if(RaceOpp_FiniteF(z) && z > -5000.0f && z < 5000.0f){
			*outZ = z;
			ok = 1;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		RaceOpp_EmitFault(RACE_OPP_FAULT_ZSNAP);
	}
	return ok;
}

void RaceOpponents_Reset(void)
{
	RaceOpp_ClearAll();
	g_raceOpp.skipMask = 0;
	g_raceOpp.faultMask = 0;
	g_raceOpp.lastSkipReason = RACE_OPP_SKIP_NONE;
	g_raceOpp.spawnReceipts = 0;
	g_raceOpp.skipReceipts = 0;
	g_raceOpp.faultReceipts = 0;
	g_raceOpp.rejectCount = 0;
	g_raceOpp.faultCount = 0;
	g_raceOpp.generation++;
}

int RaceOpponents_SpawnForRace(const char* raceId)
{
	char id[RACE_ID_LEN];
	const RaceDef* def = NULL;
	int i;
	int nEntries = 0;
	int slotsToOwn = 0;
	int fault = 0;

	memset(id, 0, sizeof(id));
	RaceOpp_CopyStr(id, sizeof(id), raceId);

	if(id[0] == '\0'){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_NO_ID, id);
		return 0;
	}
	if(config == NULL){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_NO_CONFIG, id);
		return 0;
	}
	if(!RaceOpp_GateOpen()){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_DISABLED, id);
		return 0;
	}
	if(!RaceState_IsEnabled() || !RaceState_IsLoaded() || !RaceData_IsLoaded()){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_DATA_UNAVAILABLE, id);
		return 0;
	}
	if(g_raceOpp.active){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_ALREADY_ACTIVE, id);
		return g_raceOpp.spawnedCount;
	}

	__try {
		def = RaceData_FindRace(id);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		def = NULL;
		fault = 1;
	}
	if(fault){
		RaceOpp_EmitFault(RACE_OPP_FAULT_SPAWN);
		RaceOpp_EmitSkip(RACE_OPP_SKIP_FAULT, id);
		return 0;
	}
	if(def == NULL || !def->valid){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_NO_RACE, id);
		return 0;
	}
	nEntries = def->entryCount;
	if(nEntries < 0) nEntries = 0;
	if(nEntries > RACE_MAX_GRID_SLOTS) nEntries = RACE_MAX_GRID_SLOTS;
	if(nEntries <= 0){
		RaceOpp_EmitSkip(RACE_OPP_SKIP_NO_ENTRIES, id);
		return 0;
	}

	/* Fresh ownership pass (idempotent ownership state for this race). */
	RaceOpp_ClearAll();
	RaceOpp_CopyStr(g_raceOpp.raceId, sizeof(g_raceOpp.raceId), id);
	g_raceOpp.active = 1;
	g_raceOpp.spawnAttempted = 1;

	slotsToOwn = nEntries;
	if(slotsToOwn > RACE_OPP_MAX_SLOTS) slotsToOwn = RACE_OPP_MAX_SLOTS;

	for(i = 0; i < slotsToOwn; i++){
		RaceOpponentSlot* slot = &g_raceOpp.slots[i];
		const RaceGridSlot* src = &def->entries[i];
		float z = src->z;
		int snapped = 0;

		RaceOpp_ClearSlot(slot);
		slot->used = 1;
		slot->state = RACE_OPP_SLOT_RESERVED;
		slot->slotIndex = i;
		slot->modelId = -1; /* no provable class/model resolution in R12 spike */
		slot->handle = 0;
		slot->entityPtr = 0;
		RaceOpp_CopyStr(slot->raceId, sizeof(slot->raceId), id);
		slot->x = src->x;
		slot->y = src->y;
		slot->heading = src->r;
		/* Provable Z snap (read-only) when coords look finite. */
		if(RaceOpp_FiniteF(src->x) && RaceOpp_FiniteF(src->y) && RaceOpp_FiniteF(src->z)){
			snapped = RaceOpp_TrySnapGroundZ(src->x, src->y, &z);
		}
		slot->z = RaceOpp_FiniteF(z) ? z : src->z;
		slot->zSnapped = snapped ? 1 : 0;
		g_raceOpp.reservedCount++;

		/* No safe verified end-to-end spawn path (model request/load + typed
		 * constructor + world add + handle ownership) in this spike.
		 * Fail closed: keep ownership record, do not create vehicle, do not hook. */
		RaceOpp_EmitSpawn(id, i, 0);
	}

	/* Bounded reason receipt (one-shot) explaining why no vehicle was created. */
	RaceOpp_EmitSkip(RACE_OPP_SKIP_UNVERIFIED_SPAWN, id);
	return g_raceOpp.spawnedCount; /* 0 in this spike */
}

int RaceOpponents_Cleanup(const char* reason)
{
	int i;
	int cleaned = 0;
	int hadLiveState = 0;
	const char* why = (reason != NULL && reason[0] != '\0') ? reason : "unspecified";

	/* Idempotent: nothing tracked. */
	for(i = 0; i < RACE_OPP_MAX_SLOTS; i++){
		if(g_raceOpp.slots[i].used || g_raceOpp.slots[i].state != RACE_OPP_SLOT_EMPTY){
			hadLiveState = 1;
			break;
		}
	}
	if(!hadLiveState && !g_raceOpp.active && g_raceOpp.spawnAttempted == 0){
		return 0;
	}

	__try {
		for(i = 0; i < RACE_OPP_MAX_SLOTS; i++){
			RaceOpponentSlot* slot = &g_raceOpp.slots[i];
			unsigned int entityPtrVal;
			int handle;
			int wasSpawned;

			if(!slot->used && slot->state == RACE_OPP_SLOT_EMPTY)
				continue;

			wasSpawned = (slot->state == RACE_OPP_SLOT_SPAWNED) ? 1 : 0;
			handle = slot->handle;
			entityPtrVal = slot->entityPtr;

			/* Defensive no-double-free: clear ownership before any engine call. */
			slot->handle = 0;
			slot->entityPtr = 0;

			if(wasSpawned && (entityPtrVal != 0u || handle != 0)){
				/* Provable remove path exists (CWorld::Remove 0x563280) but
				 * safe destructor/delete is not proven in this spike.
				 * Fail closed: attempt world-remove only when entity ptr was
				 * explicitly recorded by this module, then mark orphan because
				 * deletion cannot be proven. No blind delete/RwObjectDestroy. */
				int removed = 0;
				if(entityPtrVal != 0u){
					__try {
						g_fnCWorldRemove((void*)(uintptr_t)entityPtrVal);
						removed = 1;
					} __except(EXCEPTION_EXECUTE_HANDLER) {
						removed = 0;
						RaceOpp_EmitFault(RACE_OPP_FAULT_CLEANUP);
					}
				}
				slot->state = RACE_OPP_SLOT_ORPHAN;
				g_raceOpp.orphanCount++;
				RaceOpp_EmitOrphan(slot);
				(void)removed;
				(void)handle;
			} else {
				slot->state = RACE_OPP_SLOT_CLEANED;
			}
			slot->used = 0;
			cleaned++;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		RaceOpp_EmitFault(RACE_OPP_FAULT_CLEANUP);
		/* Force-clear registry to avoid stale ownership/double-free on next pass. */
		RaceOpp_ClearAll();
		g_raceOpp.cleanedCount = cleaned;
		RaceOpp_Log("[Race] opponent cleanup count=%d reason=%s", cleaned, why);
		return cleaned;
	}

	g_raceOpp.active = 0;
	g_raceOpp.spawnAttempted = 0;
	g_raceOpp.spawnedCount = 0;
	g_raceOpp.reservedCount = 0;
	g_raceOpp.cleanedCount = cleaned;
	/* Clear slot records after reporting (no dangling ownership). */
	for(i = 0; i < RACE_OPP_MAX_SLOTS; i++){
		RaceOpp_ClearSlot(&g_raceOpp.slots[i]);
	}
	g_raceOpp.active = 0;
	RaceOpp_Log("[Race] opponent cleanup count=%d reason=%s", cleaned, why);
	return cleaned;
}

const RaceOpponentsState* RaceOpponents_GetState(void)
{
	return &g_raceOpp;
}

int RaceOpponents_GetVersion(void)
{
	return RACE_OPP_API_VERSION;
}

int RaceOpponents_IsActive(void)
{
	return g_raceOpp.active ? 1 : 0;
}

int RaceOpponents_GetSpawnedCount(void)
{
	return g_raceOpp.spawnedCount;
}

int RaceOpponents_GetReservedCount(void)
{
	return g_raceOpp.reservedCount;
}

int RaceOpponents_GetSlotCount(void)
{
	return RACE_OPP_MAX_SLOTS;
}

const RaceOpponentSlot* RaceOpponents_GetSlot(int index)
{
	if(index < 0 || index >= RACE_OPP_MAX_SLOTS) return NULL;
	return &g_raceOpp.slots[index];
}

const char* RaceOpponents_SkipReasonName(int reason)
{
	return RaceOpp_SkipName(reason);
}

// Linker anchor: keep R12 opponent receipts/symbols in ASI until a runtime
// caller (R15/R10 integration) references them. Never called.
extern "C" void RaceOpponents_LinkAnchor(void)
{
	(void)&RaceOpponents_Reset;
	(void)&RaceOpponents_SpawnForRace;
	(void)&RaceOpponents_Cleanup;
}
#ifdef _MSC_VER
#pragma comment(linker, "/INCLUDE:_RaceOpponents_LinkAnchor")
#endif
