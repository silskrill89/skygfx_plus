// R19 race rewards ledger (report-only; no game-money memory writes).
// See race_rewards.h and docs/reports/race-R19-rewards.md.
//
// Hardening notes:
//  - static POD state (.bss); no heap, no C++ objects with destructors in
//    SEH-fenced functions, no std::
//  - config gate (config && raceEnable && !legacyFaithful) evaluated live;
//    disabled path does zero lookups and emits one bounded skip receipt
//  - deterministic cash: base rewardCash * place% * class% (integer math),
//    clamped; car unlock only when place <= RACE_REWARDS_CAR_PLACE_MAX;
//    series points 10/6/4/2 for places 1..4 (matches R17 point table)
//  - ledger bounded to 64 entries (upsert by case-insensitive raceId, else
//    append; full => fail-closed reason=ledger_full)
//  - SEH-fenced RaceData lookup + compute + hook invocation; faults fail closed
//  - integer ms input (no NaN possible); elapsed clamped to 24 h
//  - receipts: skip one-shot per reason; success event receipt per finish
//  - NO game memory writes, no SA cash/stat/garage hooks (future seam only)

#include "race_rewards.h"
#include "race_data.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define RACE_REWARDS_MAGIC 0x57455252u /* 'RREW' little-endian */

static RaceRewardsLedger  g_rewardsLedger;
static RaceRewardReceipt  g_rewardsLast;
static RaceRewardsProgressHook g_rewardsHook = NULL;
static unsigned int       g_rewardsSkipMask = 0;
static int                g_rewardsInited = 0;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static void RaceRewards_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceRewards_CopyStr(char* dst, size_t cap, const char* src)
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

static int RaceRewards_StrEqI(const char* a, const char* b)
{
	if(a == NULL || b == NULL) return 0;
	while(*a != '\0' && *b != '\0'){
		char ca = *a;
		char cb = *b;
		if(ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
		if(cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
		if(ca != cb) return 0;
		a++;
		b++;
	}
	return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int RaceRewards_IdValid(const char* id)
{
	size_t i = 0;
	size_t len = 0;
	if(id == NULL) return 0;
	while(id[len] != '\0'){
		if(len + 1 >= RACE_ID_LEN) return 0;
		len++;
	}
	if(len == 0) return 0;
	/* same charset contract as R01/R17 race ids */
	for(i = 0; i < len; i++){
		char c = id[i];
		int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		         (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
		if(!ok) return 0;
		if(c == '.' && id[i + 1] == '.') return 0;
	}
	return 1;
}

static void RaceRewards_InitLedger(void)
{
	if(g_rewardsInited){
		if(g_rewardsLedger.magic != RACE_REWARDS_MAGIC ||
		   g_rewardsLedger.version != (unsigned int)RACE_REWARDS_VERSION){
			memset(&g_rewardsLedger, 0, sizeof(g_rewardsLedger));
			g_rewardsLedger.magic = RACE_REWARDS_MAGIC;
			g_rewardsLedger.version = (unsigned int)RACE_REWARDS_VERSION;
		}
		return;
	}
	memset(&g_rewardsLedger, 0, sizeof(g_rewardsLedger));
	g_rewardsLedger.magic = RACE_REWARDS_MAGIC;
	g_rewardsLedger.version = (unsigned int)RACE_REWARDS_VERSION;
	g_rewardsInited = 1;
}

static int RaceRewards_GateOpen(void)
{
	return (config != NULL && config->raceEnable != 0 && config->legacyFaithful == 0) ? 1 : 0;
}

static const char* RaceRewards_ReasonForStatus(int status)
{
	switch(status){
	case RACE_REWARDS_SKIP_DISABLED:  return "disabled";
	case RACE_REWARDS_SKIP_NO_ID:     return "no_id";
	case RACE_REWARDS_SKIP_BAD_PLACE: return "bad_place";
	case RACE_REWARDS_SKIP_NO_DATA:   return "no_data";
	case RACE_REWARDS_SKIP_NO_REWARD: return "no_reward";
	case RACE_REWARDS_SKIP_LEDGER:    return "ledger_full";
	case RACE_REWARDS_SKIP_FAULT:     return "fault";
	default:                          return "ok";
	}
}

const char* RaceRewards_StatusName(int status)
{
	return RaceRewards_ReasonForStatus(status);
}

static void RaceRewards_EmitSkip(int status)
{
	unsigned int bit = 0;
	const char* reason = RaceRewards_ReasonForStatus(status);
	if(status >= 0 && status < 32) bit = 1u << (unsigned int)status;
	if(bit != 0){
		if((g_rewardsSkipMask & bit) != 0) return;
		g_rewardsSkipMask |= bit;
	}
	RaceRewards_Log("[Race] reward skip reason=%s", reason);
}

static unsigned int RaceRewards_PlacePercent(int place)
{
	switch(place){
	case 1: return 100u;
	case 2: return 60u;
	case 3: return 40u;
	case 4: return 25u;
	default: return 0u;
	}
}

static unsigned int RaceRewards_PlacePoints(int place)
{
	switch(place){
	case 1: return 10u;
	case 2: return 6u;
	case 3: return 4u;
	case 4: return 2u;
	default: return 0u;
	}
}

/* Highest admissible class letter in the race mask (D<C<B<A<S). */
static unsigned int RaceRewards_ClassPercent(const char* mask)
{
	/* index 0 = none, 1 = D, 2 = C, 3 = B, 4 = A, 5 = S */
	static const unsigned int pct[6] = { 100u, 100u, 120u, 150u, 200u, 300u };
	int best = 0;
	const char* p = mask;
	if(mask == NULL) return pct[0];
	while(*p != '\0'){
		char c = *p;
		int rank = 0;
		if(c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
		if(c == 'D') rank = 1;
		else if(c == 'C') rank = 2;
		else if(c == 'B') rank = 3;
		else if(c == 'A') rank = 4;
		else if(c == 'S') rank = 5;
		if(rank > best) best = rank;
		p++;
	}
	return pct[best];
}

static unsigned int RaceRewards_ComputeCash(int baseCash, int place, const char* classMask)
{
	unsigned int placePct;
	unsigned int classPct;
	__int64 base;
	__int64 val;

	placePct = RaceRewards_PlacePercent(place);
	if(placePct == 0u) return 0u;
	classPct = RaceRewards_ClassPercent(classMask);
	base = (__int64)baseCash;
	if(base < 0) base = 0;
	if(base > (__int64)RACE_REWARDS_CASH_BASE_CAP) base = (__int64)RACE_REWARDS_CASH_BASE_CAP;
	val = (base * (__int64)placePct * (__int64)classPct) / 10000;
	if(val < 0) val = 0;
	if(val > (__int64)RACE_REWARDS_CASH_CAP) val = (__int64)RACE_REWARDS_CASH_CAP;
	return (unsigned int)val;
}

static RaceRewardsEntry* RaceRewards_FindSlot(const char* raceId)
{
	unsigned int i;
	unsigned int n = g_rewardsLedger.count;
	if(n > RACE_REWARDS_MAX_ENTRIES) n = RACE_REWARDS_MAX_ENTRIES;
	for(i = 0; i < n; i++){
		if(RaceRewards_StrEqI(g_rewardsLedger.entries[i].raceId, raceId))
			return &g_rewardsLedger.entries[i];
	}
	return NULL;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

int RaceRewards_GetVersion(void)
{
	return RACE_REWARDS_VERSION;
}

int RaceRewards_IsEnabled(void)
{
	return RaceRewards_GateOpen();
}

void RaceRewards_SetProgressHook(RaceRewardsProgressHook hook)
{
	g_rewardsHook = hook;
}

const RaceRewardsLedger* RaceRewards_GetLedger(void)
{
	RaceRewards_InitLedger();
	return &g_rewardsLedger;
}

const RaceRewardReceipt* RaceRewards_GetLastReceipt(void)
{
	return &g_rewardsLast;
}

int RaceRewards_GetLedgerCount(void)
{
	RaceRewards_InitLedger();
	if(g_rewardsLedger.count > RACE_REWARDS_MAX_ENTRIES) return -1;
	return (int)g_rewardsLedger.count;
}

unsigned int RaceRewards_GetTotalCash(void)
{
	RaceRewards_InitLedger();
	return g_rewardsLedger.totalCash;
}

const RaceRewardsEntry* RaceRewards_Find(const char* raceId)
{
	if(!RaceRewards_IdValid(raceId)) return NULL;
	RaceRewards_InitLedger();
	return RaceRewards_FindSlot(raceId);
}

void RaceRewards_Reset(void)
{
	memset(&g_rewardsLedger, 0, sizeof(g_rewardsLedger));
	memset(&g_rewardsLast, 0, sizeof(g_rewardsLast));
	g_rewardsLedger.magic = RACE_REWARDS_MAGIC;
	g_rewardsLedger.version = (unsigned int)RACE_REWARDS_VERSION;
	g_rewardsSkipMask = 0;
	g_rewardsInited = 1;
}

int RaceRewards_OnRaceFinished(const char* raceId, int place, unsigned int elapsedMs)
{
	return RaceRewards_OnRaceFinishedEx(raceId, place, elapsedMs, NULL);
}

int RaceRewards_OnRaceFinishedEx(const char* raceId, int place, unsigned int elapsedMs,
                                 RaceRewardReceipt* outReceipt)
{
	RaceRewardReceipt rc;
	const RaceDef* def = NULL;
	RaceRewardsEntry* slot = NULL;
	int fault = 0;
	int status = RACE_REWARDS_OK;
	unsigned int cash = 0;
	unsigned int elapsed = elapsedMs;
	unsigned int flags = 0;
	int carUnlocked = 0;
	int seriesRecorded = 0;
	int seriesPoints = 0;
	int hookCalled = 0;

	memset(&rc, 0, sizeof(rc));
	RaceRewards_InitLedger();

	if(!RaceRewards_GateOpen()){
		status = RACE_REWARDS_SKIP_DISABLED;
		goto done;
	}
	if(!RaceRewards_IdValid(raceId)){
		status = RACE_REWARDS_SKIP_NO_ID;
		goto done;
	}
	if(place < 1 || place > RACE_REWARDS_PLACE_MAX){
		status = RACE_REWARDS_SKIP_BAD_PLACE;
		goto done;
	}
	if(elapsed > RACE_REWARDS_ELAPSED_CAP_MS) elapsed = RACE_REWARDS_ELAPSED_CAP_MS;

	RaceRewards_CopyStr(rc.raceId, sizeof(rc.raceId), raceId);
	rc.place = place;
	rc.elapsedMs = elapsed;

	__try {
		def = RaceData_FindRace(rc.raceId);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		def = NULL;
		fault = 1;
	}
	if(fault || def == NULL || !def->valid){
		status = fault ? RACE_REWARDS_SKIP_FAULT : RACE_REWARDS_SKIP_NO_DATA;
		goto done;
	}

	__try {
		cash = RaceRewards_ComputeCash(def->rewardCash, place, def->classMask);
		if(def->rewardCar[0] != '\0' && place <= RACE_REWARDS_CAR_PLACE_MAX){
			carUnlocked = 1;
			RaceRewards_CopyStr(rc.car, sizeof(rc.car), def->rewardCar);
			flags |= RACE_REWARDS_FLAG_CAR_UNLOCK;
		}
		if(def->series[0] != '\0'){
			seriesRecorded = 1;
			RaceRewards_CopyStr(rc.series, sizeof(rc.series), def->series);
			flags |= RACE_REWARDS_FLAG_SERIES;
			if(place <= RACE_REWARDS_SERIES_PLACE_MAX)
				seriesPoints = (int)RaceRewards_PlacePoints(place);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
	}

	if(fault){
		status = RACE_REWARDS_SKIP_FAULT;
		goto done;
	}
	if(cash == 0u && !carUnlocked && !seriesRecorded){
		status = RACE_REWARDS_SKIP_NO_REWARD;
		goto done;
	}

	/* Ledger store (bounded, upsert by raceId). */
	slot = RaceRewards_FindSlot(rc.raceId);
	if(slot == NULL){
		if(g_rewardsLedger.count >= RACE_REWARDS_MAX_ENTRIES){
			status = RACE_REWARDS_SKIP_LEDGER;
			goto done;
		}
		slot = &g_rewardsLedger.entries[g_rewardsLedger.count];
		g_rewardsLedger.count++;
	}
	g_rewardsLedger.nextSeq++;
	slot->seq = g_rewardsLedger.nextSeq;
	RaceRewards_CopyStr(slot->raceId, sizeof(slot->raceId), rc.raceId);
	slot->place = place;
	slot->elapsedMs = elapsed;
	slot->cash = cash;
	RaceRewards_CopyStr(slot->car, sizeof(slot->car), rc.car);
	RaceRewards_CopyStr(slot->series, sizeof(slot->series), rc.series);
	slot->seriesPoints = seriesPoints;
	slot->flags = flags;

	if(g_rewardsLedger.totalCash + cash < g_rewardsLedger.totalCash)
		g_rewardsLedger.totalCash = 0xFFFFFFFFu; /* saturate */
	else
		g_rewardsLedger.totalCash += cash;
	if(carUnlocked && g_rewardsLedger.totalCarUnlocks < 0xFFFFFFFFu)
		g_rewardsLedger.totalCarUnlocks++;
	if(seriesRecorded && g_rewardsLedger.totalSeriesAwards < 0xFFFFFFFFu)
		g_rewardsLedger.totalSeriesAwards++;

	rc.cash = cash;
	rc.carUnlocked = carUnlocked;
	rc.seriesRecorded = seriesRecorded;
	rc.seriesPoints = seriesPoints;
	rc.flags = flags;
	rc.ok = 1;
	rc.status = RACE_REWARDS_OK;

	/* Optional R17 progress seam (weak). Fault inside callback is contained. */
	if(g_rewardsHook != NULL){
		__try {
			g_rewardsHook(&rc);
			hookCalled = 1;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			hookCalled = 0;
		}
		if(hookCalled){
			rc.flags |= RACE_REWARDS_FLAG_HOOK_CALLED;
			if(slot != NULL) slot->flags |= RACE_REWARDS_FLAG_HOOK_CALLED;
		}
	}

	RaceRewards_Log("[Race] reward id=%s place=%d cash=%u car=%s ok=%d",
		rc.raceId, rc.place, rc.cash, (rc.car[0] != '\0') ? rc.car : "-", rc.ok);

done:
	if(status != RACE_REWARDS_OK){
		rc.ok = 0;
		rc.status = status;
		RaceRewards_EmitSkip(status);
	}
	g_rewardsLast = rc;
	if(outReceipt != NULL) *outReceipt = rc;
	return (status == RACE_REWARDS_OK) ? (int)rc.cash : 0;
}

// ---------------------------------------------------------------------------
// Link anchor: keeps the rewards entry point + bounded receipts in the ASI
// until race finish wiring (R04/R10/R17 follow-up) references it directly
// (otherwise /OPT:REF dead-strips unreferenced entry points). Never called.
// ---------------------------------------------------------------------------

typedef int (*RaceRewardsFinishFn)(const char*, int, unsigned int);
static RaceRewardsFinishFn volatile g_raceRewardsAnchorFinish = RaceRewards_OnRaceFinished;

extern "C" int RaceRewards_LinkAnchor(void);
#pragma comment(linker, "/INCLUDE:_RaceRewards_LinkAnchor")
extern "C" int RaceRewards_LinkAnchor(void)
{
	if(g_raceRewardsAnchorFinish != NULL)
		return RaceRewards_GetVersion() + 1;
	return RaceRewards_GetVersion();
}
