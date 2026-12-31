// R20 race unlock gate (story side-story unlock after LS stretch).
// See race_gate.h and docs/plans/mcla-sa-definitive-edition-plan.md §6 / P3 R20.
//
// Hardening:
//  - fixed static POD state (.bss), no heap, no C++ dtors in SEH scopes
//  - fail-closed default: locked; mode 0 stays locked unless a provable
//    detection latches ls_done (none installed here; mapping OPEN)
//  - runtime byte-verify probe before any hook install; no detour installed
//    because LS-done mapping is unverified (no blind hook / no game-memory write)
//  - SEH around probe byte read
//  - bounded one-shot/throttled receipts, [Race] prefix only

#include "race_gate.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

enum RaceGateMode {
	RACE_GATE_MODE_STORY  = 0,
	RACE_GATE_MODE_ALWAYS = 1,
	RACE_GATE_MODE_NEVER  = 2
};

static int  g_gateInit = 0;
static int  g_gateMode = RACE_GATE_MODE_STORY;
static int  g_gateUnlocked = 0;
static int  g_gateLsDone = 0;
static int  g_gateDebug = 0;
static int  g_gateProbeVerified = 0;   // 1 = candidate B site bytes matched local exe
static int  g_gateProbeAttempted = 0;
static DWORD g_gateLastReceiptTick = 0;
static int  g_gateLastUnlocked = -1;
static int  g_gateLastMode = -1;
static int  g_gateLastLsDone = -1;
static const char* g_gateLastReason = "";

// Candidate B (spike): CStats::RegisterMissionPassed(uint8 missionId)
// gta-reversed: source/game_sa/Stats.h RegisterMissionPassed @ 0x558EA0
// (RH_ScopedInstall RegisterMissionPassed, 0x558EA0).
// Local US-1.0 exe bytes read 2026-12-25 (file offset 0x1582A0) for probe:
//   0F B6 44 24 04 C7 04 85 C8 8C B7 00 FF FF FF FF
// Meaning (partial): movzx eax,byte ptr [esp+4]; mov dword ptr [eax*4+0xB78CC8],-1
// This is a mission-pass site, NOT an "LS chapter done" signal by itself; the
// LS-final-mission-id mapping is OPEN/unverified, so no detour is installed.
static const DWORD kMissionPassedSite = 0x558EA0u;
static const BYTE  kMissionPassedBytes[] = {
	0x0F, 0xB6, 0x44, 0x24, 0x04,             // movzx eax, byte ptr [esp+4]
	0xC7, 0x04, 0x85, 0xC8, 0x8C, 0xB7, 0x00, // mov dword ptr [eax*4+0x00B78CC8], ...
	0xFF, 0xFF, 0xFF, 0xFF
};

static void RaceGate_Log(const char* fmt, ...)
{
	char buf[384];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static const char* RaceGate_ModeName(int mode)
{
	switch(mode){
	case RACE_GATE_MODE_STORY:  return "story";
	case RACE_GATE_MODE_ALWAYS: return "always";
	case RACE_GATE_MODE_NEVER:  return "never";
	default: return "story";
	}
}

static int RaceGate_SafeReadable(DWORD addr, DWORD len)
{
	__try {
		volatile BYTE* p = (volatile BYTE*)addr;
		DWORD i;
		for(i = 0; i < len; i++){
			BYTE b = p[i];
			(void)b;
		}
		return 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

static int RaceGate_VerifyBytes(DWORD site, const BYTE* expect, size_t count)
{
	if(expect == NULL || count == 0) return 0;
	if(!RaceGate_SafeReadable(site, (DWORD)count)) return 0;
	__try {
		return memcmp((const void*)site, expect, count) == 0 ? 1 : 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

static int RaceGate_ComputeUnlocked(int mode, int lsDone)
{
	if(mode == RACE_GATE_MODE_ALWAYS) return 1;
	if(mode == RACE_GATE_MODE_NEVER)  return 0;
	/* story: fail-closed; unlock only from a proven ls_done latch */
	return (lsDone != 0) ? 1 : 0;
}

static const char* RaceGate_Reason(int mode, int lsDone, int probeVerified, int probeAttempted)
{
	if(mode == RACE_GATE_MODE_ALWAYS) return "forced_on";
	if(mode == RACE_GATE_MODE_NEVER)  return "forced_off";
	if(lsDone != 0) return "ls_done";
	/* story mode, locked: explain why detection did not unlock */
	if(probeAttempted && probeVerified) return "ls_mapping_unverified";
	if(probeAttempted && !probeVerified) return "unverified";
	return "unverified";
}

static void RaceGate_EmitReceipt(const char* reason, int force)
{
	DWORD now = GetTickCount();
	int mode = g_gateMode;
	int unlocked = g_gateUnlocked;
	int lsDone = g_gateLsDone;
	const char* r = (reason != NULL && reason[0] != '\0') ? reason : "unknown";

	/* change-only + throttle (2s) unless forced */
	if(!force){
		if(unlocked == g_gateLastUnlocked && mode == g_gateLastMode &&
		   lsDone == g_gateLastLsDone && g_gateLastReason == r){
			return;
		}
		if(g_gateLastMode != -1 && (now - g_gateLastReceiptTick) < 2000u &&
		   unlocked == g_gateLastUnlocked && mode == g_gateLastMode &&
		   lsDone == g_gateLastLsDone){
			return;
		}
	}

	g_gateLastUnlocked = unlocked;
	g_gateLastMode = mode;
	g_gateLastLsDone = lsDone;
	g_gateLastReason = r;
	g_gateLastReceiptTick = now;
	RaceGate_Log("[Race] unlock gate mode=%s unlocked=%d ls_done=%d reason=%s",
		RaceGate_ModeName(mode), unlocked, lsDone, r);
}

static void RaceGate_ProbeStoryDetection(void)
{
	g_gateProbeAttempted = 0;
	g_gateProbeVerified = 0;

	/* Candidate A: mission/script global read for LS chapter done.
	 * NOT PROVABLE from gta-reversed/exe evidence here (plan §6 marks exact
	 * global/address OPEN). No guessed address is read. */
	if(g_gateDebug && dbglog_first("RaceGateProbeA"))
		RaceGate_Log("[Race] gate probe a=script_global status=unproven reason=no_verified_address");

	/* Candidate B: mission-pass hook spike (byte-verify only).
	 * Verify CStats::RegisterMissionPassed site bytes; if they match the local
	 * exe we have a provable mission-pass site, but the LS-final-mission-id
	 * mapping is not provable here, so we DO NOT install a detour and DO NOT
	 * latch ls_done. Fail-closed: keep locked. */
	g_gateProbeAttempted = 1;
	g_gateProbeVerified = RaceGate_VerifyBytes(kMissionPassedSite, kMissionPassedBytes,
		sizeof(kMissionPassedBytes));

	if(g_gateDebug){
		if(dbglog_first("RaceGateProbeB"))
			RaceGate_Log("[Race] gate probe b=mission_pass site=0x%X verified=%d mapping=unverified action=skip_install",
				(unsigned)kMissionPassedSite, g_gateProbeVerified);
	}

	if(!g_gateProbeVerified){
		if(dbglog_first("RaceGateSkipUnverified"))
			RaceGate_Log("[Race] gate skipped reason=unverified");
		return;
	}

	/* Bytes verified (provable mission-pass site) but LS mapping is not
	 * provable: no hook installed, no ls_done latch. Keep locked. */
	if(dbglog_first("RaceGateSkipMapping"))
		RaceGate_Log("[Race] gate skipped reason=ls_mapping_unverified");
}

void RaceGate_InitFromConfig(const struct Config* cfg)
{
	int mode = RACE_GATE_MODE_STORY;
	int debug = 0;

	g_gateInit = 1;
	g_gateLsDone = 0;
	g_gateProbeAttempted = 0;
	g_gateProbeVerified = 0;
	g_gateLastReceiptTick = 0;
	g_gateLastUnlocked = -1;
	g_gateLastMode = -1;
	g_gateLastLsDone = -1;
	g_gateLastReason = "";

	if(cfg != NULL){
		mode = cfg->raceUnlockMode;
		debug = (cfg->raceGateDebug != 0) ? 1 : 0;
	}
	if(mode < RACE_GATE_MODE_STORY || mode > RACE_GATE_MODE_NEVER)
		mode = RACE_GATE_MODE_STORY; /* fail-closed */

	g_gateMode = mode;
	g_gateDebug = debug;
	g_gateUnlocked = 0;

	/* Mode 1/2 resolve immediately (no probe, no hook). Mode 0 probes but
	 * remains fail-closed locked unless a proven latch exists. */
	if(g_gateMode == RACE_GATE_MODE_STORY){
		RaceGate_ProbeStoryDetection();
	}

	g_gateUnlocked = RaceGate_ComputeUnlocked(g_gateMode, g_gateLsDone);
	RaceGate_EmitReceipt(RaceGate_Reason(g_gateMode, g_gateLsDone,
		g_gateProbeVerified, g_gateProbeAttempted), 1);
}

int RaceGate_IsUnlocked(void)
{
	if(!g_gateInit)
		return 0; /* fail-closed default */
	return g_gateUnlocked != 0 ? 1 : 0;
}

void RaceGate_Refresh(void)
{
	int newUnlocked;
	const char* reason;

	if(!g_gateInit){
		/* Not initialized -> fail-closed; no spam. */
		return;
	}

	/* Re-evaluate (future: a proven detection may set g_gateLsDone). */
	newUnlocked = RaceGate_ComputeUnlocked(g_gateMode, g_gateLsDone);
	if(newUnlocked != g_gateUnlocked){
		g_gateUnlocked = newUnlocked;
		reason = RaceGate_Reason(g_gateMode, g_gateLsDone, g_gateProbeVerified, g_gateProbeAttempted);
		RaceGate_EmitReceipt(reason, 1);
		return;
	}

	/* Change-only/throttled heartbeat (no-op if unchanged). */
	reason = RaceGate_Reason(g_gateMode, g_gateLsDone, g_gateProbeVerified, g_gateProbeAttempted);
	RaceGate_EmitReceipt(reason, 0);
}

void RaceGate_Shutdown(void)
{
	g_gateInit = 0;
	g_gateMode = RACE_GATE_MODE_STORY;
	g_gateUnlocked = 0;
	g_gateLsDone = 0;
	g_gateDebug = 0;
	g_gateProbeVerified = 0;
	g_gateProbeAttempted = 0;
	g_gateLastReceiptTick = 0;
	g_gateLastUnlocked = -1;
	g_gateLastMode = -1;
	g_gateLastLsDone = -1;
	g_gateLastReason = "";
}
