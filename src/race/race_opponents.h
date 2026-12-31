#pragma once
#ifndef RACE_OPPONENTS_H
#define RACE_OPPONENTS_H

// R12 opponent ownership registry / spawn-cleanup spike.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8.1 (race_opponents),
// §9 P3 R12, §11 locks.
//
// Scope (bounded, fail-closed spike):
//   - static POD ownership registry (max RACE_OPP_MAX_SLOTS == 7), no heap,
//     no per-frame allocation/logging
//   - spawn entry: resolves race grid entries from RaceData and records bounded
//     ownership slots; uses provable SA game function
//     CWorld::FindGroundZForCoord (0x569660, gta-reversed) for Z-snap only when
//     gated+SEH-fenced. No safe end-to-end vehicle spawn path is wired in this
//     spike (model/streaming/constructor chain not byte-verified here), so
//     spawn is fail-closed with bounded receipt:
//       [Race] opponent skip reason=unverified_spawn
//     No blind hooks. No game-memory writes.
//   - cleanup: abort/death/finish/reset/quit entry points (idempotent). If a
//     slot were ever marked spawned with a live entity handle, cleanup is
//     guarded (SEH, null/handle checks) and uses only provable paths; in this
//     spike no slot is spawned, so cleanup clears ownership records and emits
//     orphan-check/cleanup receipts. No double-free.
//   - receipts (bounded, change-only / event-only):
//       [Race] opponent spawn id=%s slot=%d ok=%d
//       [Race] opponent skip reason=%s
//       [Race] opponent cleanup count=%d
//       [Race] opponent orphan id=%s slot=%d handle=%d
//       [Race] opponent fault where=%s
//   - config gate: config && raceEnable && !legacyFaithful && raceOpponentsEnable
//     (disabled/default path does zero work)

#include "race_internal.h"

#define RACE_OPP_API_VERSION          1
#define RACE_OPP_MAX_SLOTS            7
#define RACE_OPP_SPAWN_RECEIPTS_MAX   32
#define RACE_OPP_SKIP_RECEIPTS_MAX    16
#define RACE_OPP_FAULT_RECEIPTS_MAX   8
#define RACE_OPP_COUNT_CAP            0x3FFFFFFF

// Skip/fault reason codes (bounded, one-shot latch per reason).
enum RaceOppSkipReason {
	RACE_OPP_SKIP_NONE            = 0,
	RACE_OPP_SKIP_NO_CONFIG       = 1,
	RACE_OPP_SKIP_DISABLED        = 2,
	RACE_OPP_SKIP_NO_ID           = 3,
	RACE_OPP_SKIP_DATA_UNAVAILABLE = 4,
	RACE_OPP_SKIP_NO_RACE         = 5,
	RACE_OPP_SKIP_NO_ENTRIES      = 6,
	RACE_OPP_SKIP_UNVERIFIED_SPAWN = 7,
	RACE_OPP_SKIP_ALREADY_ACTIVE  = 8,
	RACE_OPP_SKIP_FAULT           = 9,
	RACE_OPP_SKIP_COUNT           = 10
};

enum RaceOppFaultSite {
	RACE_OPP_FAULT_SPAWN   = 0,
	RACE_OPP_FAULT_CLEANUP = 1,
	RACE_OPP_FAULT_ZSNAP   = 2,
	RACE_OPP_FAULT_COUNT   = 3
};

enum RaceOppSlotState {
	RACE_OPP_SLOT_EMPTY     = 0,
	RACE_OPP_SLOT_RESERVED  = 1, // ownership recorded, no live vehicle spawned
	RACE_OPP_SLOT_SPAWNED   = 2, // live vehicle handle owned (not used by this spike)
	RACE_OPP_SLOT_CLEANED   = 3,
	RACE_OPP_SLOT_ORPHAN    = 4  // tracked but could not be proven deleted
};

// Fixed POD slot (zero-initialised .bss; no constructors/heap/pointers).
struct RaceOpponentSlot {
	int  used;            // 1 when slot holds ownership record
	int  state;           // RaceOppSlotState
	int  slotIndex;       // source grid/entry index in RaceDef
	int  modelId;         // requested model id (-1 unknown/unresolved)
	int  handle;          // SA vehicle handle/ref (0 none)
	unsigned int entityPtr; // raw entity pointer value for diagnostics only (0 none), never dereferenced
	char raceId[RACE_ID_LEN];
	float x;
	float y;
	float z;
	float heading;
	int  zSnapped;        // 1 if FindGroundZForCoord result applied
};

// Fixed POD module state.
struct RaceOpponentsState {
	unsigned int generation;
	int active;           // ownership registry active for a race
	int spawnAttempted;   // SpawnForRace attempted (success or fail-closed)
	int spawnedCount;     // live spawned vehicles (0 in this spike)
	int reservedCount;    // reserved/owned slots not spawned
	int cleanedCount;     // slots cleaned in last cleanup pass
	int orphanCount;      // slots left as orphan/unproven-delete
	int rejectCount;
	int faultCount;
	int spawnReceipts;
	int skipReceipts;
	int faultReceipts;
	int lastSkipReason;
	int skipMask;         // one-shot per reason
	int faultMask;        // one-shot per fault site
	char raceId[RACE_ID_LEN];
	RaceOpponentSlot slots[RACE_OPP_MAX_SLOTS];
};

// ---- lifecycle ----

// Full reset: clears ownership registry (no engine calls). Idempotent.
void RaceOpponents_Reset(void);

// Spawn/own opponents for raceId from RaceDef grid entries. Fail-closed:
// validates gates + data + race + entries; records ownership slots but does
// not create vehicles (unverified spawn path). Returns spawned vehicle count
// (0 in this spike). Emits bounded receipts.
int  RaceOpponents_SpawnForRace(const char* raceId);

// Cleanup tracked opponents/slots. Safe on abort/death/finish/reset/quit.
// Idempotent; no double-free. Returns number of slots cleaned/cleared.
// Emits [Race] opponent cleanup count=%d and orphan receipts when needed.
int  RaceOpponents_Cleanup(const char* reason);

// ---- queries (null-safe) ----

const RaceOpponentsState* RaceOpponents_GetState(void);
int  RaceOpponents_GetVersion(void);
int  RaceOpponents_IsActive(void);
int  RaceOpponents_GetSpawnedCount(void);
int  RaceOpponents_GetReservedCount(void);
int  RaceOpponents_GetSlotCount(void);
const RaceOpponentSlot* RaceOpponents_GetSlot(int index);
const char* RaceOpponents_SkipReasonName(int reason);

#endif // RACE_OPPONENTS_H
