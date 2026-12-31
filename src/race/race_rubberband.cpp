// R14 two-sided race rubberband (catch-up + hold-back), bounded.
// See race_rubberband.h for contract; docs/reports/race-R14-rubberband.md for evidence.
//
// Hardening:
//  - static POD state (.bss), no heap, no COM, no per-frame logs/allocs
//  - gate: config && raceEnable && !legacyFaithful && raceRubberbandEnable && raceOpponentsEnable
//  - NaN/Inf rejection, dt clamp, bounds checks, finite checks
//  - SEH around update body; fail-closed (outputs neutral)
//  - deterministic math, change-only receipts
//  - no game-memory reads/writes, no engine calls, no blind hooks

#include "race_rubberband.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

static RaceRubberbandState g_rb;

/* Clean-room static tune table (11 profiles). Not copied from MCLA/LARecomp. */
static const RaceRubberbandProfile kProfiles[RACE_RB_PROFILE_COUNT] = {
	/* 0  */ { 1.00f, 1.00f, 1.00f, 0.00f },
	/* 1  */ { 1.02f, 1.02f, 1.01f, 0.15f },
	/* 2  */ { 1.04f, 1.03f, 1.02f, 0.25f },
	/* 3  */ { 1.06f, 1.05f, 1.03f, 0.35f },
	/* 4  */ { 1.08f, 1.06f, 1.05f, 0.45f },
	/* 5  */ { 1.10f, 1.08f, 1.06f, 0.55f },
	/* 6  */ { 1.12f, 1.10f, 1.08f, 0.65f },
	/* 7  */ { 1.14f, 1.12f, 1.10f, 0.75f },
	/* 8  */ { 1.16f, 1.14f, 1.12f, 0.85f },
	/* 9  */ { 1.18f, 1.16f, 1.14f, 0.92f },
	/* 10 */ { 1.20f, 1.18f, 1.16f, 1.00f }
};

static void RaceRb_Log(const char* fmt, ...)
{
	char buf[384];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int RaceRb_Finite(float v)
{
	return (v == v) && (v <= 3.4e38f) && (v >= -3.4e38f);
}

static float RaceRb_Clamp(float v, float lo, float hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static int RaceRb_ClampInt(int v, int lo, int hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static int RaceRb_GateOpen(void)
{
	/* Fail-closed: config && raceEnable && !legacyFaithful && raceRubberbandEnable && raceOpponentsEnable. */
	if(config == NULL) return 0;
	if(config->raceEnable == 0) return 0;
	if(config->legacyFaithful != 0) return 0;
	if(config->raceRubberbandEnable == 0) return 0;
	if(config->raceOpponentsEnable == 0) return 0;
	return 1;
}

static float RaceRb_ConfigStrength(void)
{
	float s = 1.0f;
	if(config == NULL) return 0.0f;
	s = config->raceRubberbandStrength;
	if(!RaceRb_Finite(s)) s = 1.0f;
	return RaceRb_Clamp(s, RACE_RB_STRENGTH_MIN, RACE_RB_STRENGTH_MAX);
}

static const char* RaceRb_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_RB_SKIP_NONE: return "none";
	case RACE_RB_SKIP_NO_CONFIG: return "no_config";
	case RACE_RB_SKIP_DISABLED: return "disabled";
	case RACE_RB_SKIP_NO_OPPONENTS: return "no_opponents";
	case RACE_RB_SKIP_FAULT: return "fault";
	default: return "unknown";
	}
}

static void RaceRb_Skip(int reason)
{
	if(reason <= RACE_RB_SKIP_NONE || reason >= RACE_RB_SKIP_COUNT) reason = RACE_RB_SKIP_FAULT;
	g_rb.lastSkipReason = reason;
	g_rb.active = 0;
	g_rb.lastOk = 0;
	if((g_rb.skipMask & (1 << reason)) == 0 && g_rb.skipReceipts < RACE_RB_SKIP_RECEIPTS_MAX){
		g_rb.skipMask |= (1 << reason);
		g_rb.skipReceipts++;
		RaceRb_Log("[Race] rubberband skip reason=%s", RaceRb_SkipReasonName(reason));
	}
}

static void RaceRb_Fault(int site)
{
	const char* where = "update";
	if(site < 0 || site >= RACE_RB_FAULT_COUNT) site = RACE_RB_FAULT_UPDATE;
	if(site == RACE_RB_FAULT_RESET) where = "reset";
	g_rb.faultCount++;
	g_rb.active = 0;
	g_rb.lastOk = 0;
	if((g_rb.faultMask & (1 << site)) == 0 && g_rb.faultReceipts < RACE_RB_FAULT_RECEIPTS_MAX){
		g_rb.faultMask |= (1 << site);
		g_rb.faultReceipts++;
		RaceRb_Log("[Race] rubberband fault where=%s", where);
	}
}

static int RaceRb_DefaultProfileForDifficulty(int difficulty)
{
	/* Deterministic mapping (easy/normal/hard). */
	if(difficulty <= 0) return 3;
	if(difficulty == 1) return 5;
	return 7;
}

static int RaceRb_QuantizeScale(float v)
{
	/* 0.001 buckets for change-only receipt stability. */
	int q = (int)floorf((v * 1000.0f) + 0.5f);
	if(q < 0) q = 0;
	if(q > 10000) q = 10000;
	return q;
}

static int RaceRb_QuantizeStrength(float v)
{
	int q = (int)floorf((v * 100.0f) + 0.5f); /* 0..100 */
	if(q < 0) q = 0;
	if(q > 100) q = 100;
	return q;
}

static void RaceRb_EmitChange(const RaceRubberbandProfile* p, float strengthCfg, float scale, int ok)
{
	int sq = RaceRb_QuantizeScale(scale);
	int st = RaceRb_QuantizeStrength(strengthCfg);
	static int s_lastProfile = -999;
	static int s_lastStrengthQ = -999;
	static int s_lastScaleQ = -999;
	static int s_lastOk = -999;
	static unsigned int s_lastGen = 0;
	int profile = g_rb.profileIndex;

	(void)p;
	if(s_lastGen != g_rb.generation){
		s_lastProfile = -999;
		s_lastStrengthQ = -999;
		s_lastScaleQ = -999;
		s_lastOk = -999;
		s_lastGen = g_rb.generation;
	}
	if(profile == s_lastProfile && st == s_lastStrengthQ && sq == s_lastScaleQ && ok == s_lastOk)
		return;
	s_lastProfile = profile;
	s_lastStrengthQ = st;
	s_lastScaleQ = sq;
	s_lastOk = ok;
	if(g_rb.changeReceipts >= RACE_RB_CHANGE_RECEIPTS_MAX) return;
	g_rb.changeReceipts++;
	RaceRb_Log("[Race] rubberband profile=%d strength=%d scale=%d ok=%d", profile, st, sq, ok);
}

void RaceRubberband_Reset(void)
{
	memset(&g_rb, 0, sizeof(g_rb));
	g_rb.generation++;
	g_rb.profileIndex = RaceRb_DefaultProfileForDifficulty(1);
	g_rb.difficulty = 1;
	g_rb.lastSpeedScale = 1.0f;
	g_rb.lastAccelScale = 1.0f;
	g_rb.lastOk = 0;
}

void RaceRubberband_SetProfile(int profileIndex)
{
	g_rb.profileIndex = RaceRb_ClampInt(profileIndex, 0, RACE_RB_PROFILE_COUNT - 1);
}

void RaceRubberband_SetDifficulty(int difficulty)
{
	g_rb.difficulty = RaceRb_ClampInt(difficulty, 0, 2);
	g_rb.profileIndex = RaceRb_DefaultProfileForDifficulty(g_rb.difficulty);
}

static int RaceRubberband_UpdateCore(unsigned int dtMs,
	float playerProgress, float opponentProgress,
	int opponentCount, float playerSpeedKmh, float leaderDistance,
	float* outSpeedScale, float* outAccelScale)
{
	const RaceRubberbandProfile* p;
	float strengthCfg;
	float gap;
	float absGap;
	float speedScale = 1.0f;
	float accelScale = 1.0f;
	float catchup;
	float holdback;
	float distFactor;
	float speedFactor;
	int ok = 1;

	if(outSpeedScale) *outSpeedScale = 1.0f;
	if(outAccelScale) *outAccelScale = 1.0f;

	if(!RaceRb_GateOpen()){
		if(config == NULL) RaceRb_Skip(RACE_RB_SKIP_NO_CONFIG);
		else RaceRb_Skip(RACE_RB_SKIP_DISABLED);
		return 0;
	}
	if(opponentCount <= 0){
		RaceRb_Skip(RACE_RB_SKIP_NO_OPPONENTS);
		return 0;
	}

	/* dt is accepted for API compatibility/future smoothing; clamp for safety. */
	if(dtMs > RACE_RB_DT_MAX_MS) dtMs = RACE_RB_DT_MAX_MS;
	(void)dtMs;

	if(!RaceRb_Finite(playerProgress) || !RaceRb_Finite(opponentProgress) ||
	   !RaceRb_Finite(playerSpeedKmh) || !RaceRb_Finite(leaderDistance)){
		g_rb.rejectCount++;
		g_rb.active = 0;
		g_rb.lastOk = 0;
		return 0;
	}

	opponentCount = RaceRb_ClampInt(opponentCount, 1, RACE_RB_MAX_OPPONENTS);
	playerProgress = RaceRb_Clamp(playerProgress, RACE_RB_PROGRESS_MIN, RACE_RB_PROGRESS_MAX);
	opponentProgress = RaceRb_Clamp(opponentProgress, RACE_RB_PROGRESS_MIN, RACE_RB_PROGRESS_MAX);
	if(playerSpeedKmh < 0.0f) playerSpeedKmh = 0.0f;
	if(playerSpeedKmh > 500.0f) playerSpeedKmh = 500.0f;
	if(leaderDistance < 0.0f) leaderDistance = 0.0f;
	if(leaderDistance > 5000.0f) leaderDistance = 5000.0f;

	g_rb.profileIndex = RaceRb_ClampInt(g_rb.profileIndex, 0, RACE_RB_PROFILE_COUNT - 1);
	p = &kProfiles[g_rb.profileIndex];
	strengthCfg = RaceRb_ConfigStrength();
	g_rb.strengthCfg = strengthCfg;

	/* gap > 0 means opponent ahead => hold-back; gap < 0 means opponent behind => catch-up. */
	gap = opponentProgress - playerProgress;
	gap = RaceRb_Clamp(gap, -1.0f, 1.0f);
	absGap = gap < 0.0f ? -gap : gap;
	g_rb.lastGap = gap;

	/* Distance factor: more distance gives slightly more effect, bounded. */
	distFactor = RaceRb_Clamp(leaderDistance / 120.0f, 0.0f, 1.0f);
	/* Speed factor: avoid boosting stationary/very slow situations aggressively. */
	speedFactor = RaceRb_Clamp(playerSpeedKmh / 40.0f, 0.25f, 1.0f);

	if(absGap <= 0.0025f){
		speedScale = 1.0f;
		accelScale = 1.0f;
	} else if(gap < 0.0f){
		/* Opponent behind: catch-up. */
		catchup = RaceRb_Clamp(absGap * 2.5f, 0.0f, 1.0f);
		catchup *= (0.60f + 0.40f * distFactor);
		catchup *= speedFactor;
		catchup *= p->strength * strengthCfg;
		speedScale = 1.0f + (catchup * (p->speedFactor - 1.0f) * 1.25f);
		accelScale = 1.0f + (catchup * (p->accelFactor - 1.0f) * 1.50f);
		if(p->strength > 0.0f && strengthCfg > 0.0f && speedScale < 1.0f + 0.01f * catchup)
			speedScale = 1.0f + 0.01f * catchup;
	} else {
		/* Opponent ahead: hold-back. */
		holdback = RaceRb_Clamp(absGap * 2.5f, 0.0f, 1.0f);
		holdback *= (0.60f + 0.40f * distFactor);
		holdback *= speedFactor;
		holdback *= p->strength * strengthCfg;
		speedScale = 1.0f - (holdback * (p->brakeFactor - 1.0f) * 1.50f);
		accelScale = 1.0f - (holdback * (p->accelFactor - 1.0f) * 0.75f);
		if(p->strength > 0.0f && strengthCfg > 0.0f && speedScale > 1.0f - 0.01f * holdback)
			speedScale = 1.0f - 0.01f * holdback;
	}

	speedScale = RaceRb_Clamp(speedScale, RACE_RB_SCALE_MIN, RACE_RB_SCALE_MAX);
	accelScale = RaceRb_Clamp(accelScale, RACE_RB_SCALE_MIN, RACE_RB_SCALE_MAX);

	g_rb.active = 1;
	g_rb.lastOk = 1;
	g_rb.updates++;
	g_rb.lastSpeedScale = speedScale;
	g_rb.lastAccelScale = accelScale;

	if(outSpeedScale) *outSpeedScale = speedScale;
	if(outAccelScale) *outAccelScale = accelScale;

	RaceRb_EmitChange(p, strengthCfg, speedScale, ok);
	return 1;
}

int RaceRubberband_Update(unsigned int dtMs,
	float playerProgress, float opponentProgress,
	int opponentCount, float playerSpeedKmh, float leaderDistance,
	float* outSpeedScale, float* outAccelScale)
{
	__try {
		return RaceRubberband_UpdateCore(dtMs, playerProgress, opponentProgress,
			opponentCount, playerSpeedKmh, leaderDistance, outSpeedScale, outAccelScale);
	}
	__except(EXCEPTION_EXECUTE_HANDLER) {
		if(outSpeedScale) *outSpeedScale = 1.0f;
		if(outAccelScale) *outAccelScale = 1.0f;
		RaceRb_Fault(RACE_RB_FAULT_UPDATE);
		return 0;
	}
}

const RaceRubberbandState* RaceRubberband_GetState(void)
{
	return &g_rb;
}

int RaceRubberband_GetProfileCount(void)
{
	return RACE_RB_PROFILE_COUNT;
}

const RaceRubberbandProfile* RaceRubberband_GetProfile(int index)
{
	if(index < 0 || index >= RACE_RB_PROFILE_COUNT) return NULL;
	return &kProfiles[index];
}

const char* RaceRubberband_GetSkipReasonName(int reason)
{
	return RaceRb_SkipReasonName(reason);
}

/* Internal link anchor: ensures receipt strings + key symbols survive /OPT:REF
 * until R16 wiring calls RaceRubberband_Update from a real tick path.
 * Never called by game code. */
extern "C" void* RaceRubberband_LinkAnchor(void)
{
	volatile void* p = (void*)&RaceRubberband_Update;
	p = (void*)&RaceRubberband_Reset;
	p = (void*)&RaceRubberband_SetProfile;
	p = (void*)&RaceRubberband_SetDifficulty;
	p = (void*)&RaceRubberband_GetState;
	(void)p;
	return (void*)&RaceRubberband_Update;
}

#ifdef _MSC_VER
#pragma comment(linker, "/INCLUDE:_RaceRubberband_LinkAnchor")
#endif
