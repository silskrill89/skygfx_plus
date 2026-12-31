#pragma once
#ifndef RACE_REWARDS_H
#define RACE_REWARDS_H

// R19 race rewards ledger (report-only; no game-money memory writes).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.6, §8.1, §9 P3 R19.
//
// Scope (bounded foundation):
//  - parses reward_cash / reward_car / series from RaceDef via RaceData_FindRace
//  - RaceRewards_OnRaceFinished(raceId, place, elapsedMs) computes deterministic
//    bounded rewards: cash by placement x class, car unlock flag when
//    place <= RACE_REWARDS_CAR_PLACE_MAX, series progress hook (optional)
//  - static POD ledger, <= 64 entries (upsert by raceId, else append; full =>
//    fail-closed reason=ledger_full)
//  - config gate: config && raceEnable && !legacyFaithful (zero work when off)
//  - R17 integration is optional/weak: a progress callback seam
//    (RaceRewards_SetProgressHook) + a POD receipt; race_progress.h is NOT
//    linked here (it is not in the vcxproj yet) and is not edited
//  - receipts: "[Race] reward skip reason=<...>" (one-shot per reason),
//    "[Race] reward id=<id> place=<p> cash=<c> car=<car> ok=<0|1>"
//  - no heap, no per-frame logging, SEH-fenced, integer ms (no NaN inputs)
//  - NO writes to SA cash/stat/garage memory; ledger + cb seam only

#include "race_internal.h"

#define RACE_REWARDS_MAX_ENTRIES      64
#define RACE_REWARDS_VERSION          1
#define RACE_REWARDS_CAR_PLACE_MAX    3          /* podium unlocks reward_car */
#define RACE_REWARDS_PLACE_MAX        999
#define RACE_REWARDS_ELAPSED_CAP_MS   86400000u  /* 24 h clamp */
#define RACE_REWARDS_CASH_BASE_CAP    10000000   /* pre-multiply clamp */
#define RACE_REWARDS_CASH_CAP         1000000u   /* post-multiply clamp */
#define RACE_REWARDS_SERIES_PLACE_MAX 4          /* points-eligible places */

#define RACE_REWARDS_FLAG_CAR_UNLOCK  0x00000001u
#define RACE_REWARDS_FLAG_SERIES      0x00000002u
#define RACE_REWARDS_FLAG_HOOK_CALLED 0x00000004u

struct Config;

enum RaceRewardsStatus {
	RACE_REWARDS_OK             = 0,
	RACE_REWARDS_SKIP_DISABLED  = 1,
	RACE_REWARDS_SKIP_NO_ID     = 2,
	RACE_REWARDS_SKIP_BAD_PLACE = 3,
	RACE_REWARDS_SKIP_NO_DATA   = 4,
	RACE_REWARDS_SKIP_NO_REWARD = 5,
	RACE_REWARDS_SKIP_LEDGER    = 6,
	RACE_REWARDS_SKIP_FAULT     = 7
};

struct RaceRewardReceipt {
	char          raceId[RACE_ID_LEN];
	int           place;
	unsigned int  elapsedMs;
	unsigned int  cash;
	char          car[RACE_NAME_LEN];
	char          series[RACE_NAME_LEN];
	int           carUnlocked;
	int           seriesRecorded;
	int           seriesPoints;   /* 10/6/4/2 for place 1..4, else 0 */
	int           ok;
	int           status;         /* RaceRewardsStatus */
	unsigned int  flags;
};

struct RaceRewardsEntry {
	unsigned int  seq;
	char          raceId[RACE_ID_LEN];
	int           place;
	unsigned int  elapsedMs;
	unsigned int  cash;
	char          car[RACE_NAME_LEN];
	char          series[RACE_NAME_LEN];
	int           seriesPoints;
	unsigned int  flags;
};

struct RaceRewardsLedger {
	unsigned int        magic;
	unsigned int        version;
	unsigned int        count;
	unsigned int        nextSeq;
	unsigned int        totalCash;
	unsigned int        totalCarUnlocks;
	unsigned int        totalSeriesAwards;
	unsigned int        reserved;
	RaceRewardsEntry    entries[RACE_REWARDS_MAX_ENTRIES];
};

/* Optional weak progress seam (future R17/R20 wiring). Called after the
 * ledger entry is stored; receipt is valid for the duration of the call. */
typedef void (*RaceRewardsProgressHook)(const RaceRewardReceipt* receipt);

/* Main API: award + ledger + receipts. Returns cash awarded (0 on skip). */
int  RaceRewards_OnRaceFinished(const char* raceId, int place, unsigned int elapsedMs);

/* Same, plus a receipt snapshot copy (may be NULL). */
int  RaceRewards_OnRaceFinishedEx(const char* raceId, int place, unsigned int elapsedMs,
                                  RaceRewardReceipt* outReceipt);

int  RaceRewards_GetVersion(void);
int  RaceRewards_IsEnabled(void);           /* live config gate */
void RaceRewards_SetProgressHook(RaceRewardsProgressHook hook);
const RaceRewardsLedger* RaceRewards_GetLedger(void);
const RaceRewardsEntry*  RaceRewards_Find(const char* raceId);
int  RaceRewards_GetLedgerCount(void);
unsigned int RaceRewards_GetTotalCash(void);
const RaceRewardReceipt* RaceRewards_GetLastReceipt(void);
const char* RaceRewards_StatusName(int status);
void RaceRewards_Reset(void);               /* clears ledger/receipt/one-shots */

#endif /* RACE_REWARDS_H */
