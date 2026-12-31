// R04 race hook install entry (single call from src/core/main_hooks.cpp).
// R17/R19/R20 wiring: lifecycle init/shutdown of progress, rewards ledger and
// unlock gate alongside the R04/R10 session state.
// See race_hooks.h and docs/reports/race-R04-core-hooks.md /
// docs/reports/race-R17-R20-wiring.md.
//
// Hardening notes: static latch (idempotent), fail-closed on NULL config /
// raceEnable=0 / legacyFaithful=1, bounded one-shot receipts, no game-memory
// writes, no heap, no per-frame work. R17/R19/R20 extras are gated on
// config && raceEnable && !legacyFaithful; the disabled path does zero I/O
// (progress released, gate shut down, ledger reset; no file/device work).

#include "race_hooks.h"
#include "race_state.h"
#include "race_core.h"
#include "race_modes.h"
#include "race_progress.h"
#include "race_rewards.h"
#include "race_gate.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>

extern char asipath[MAX_PATH];

static int g_raceHooksLatch = 0;    // install attempted (one-shot)
static int g_raceHooksOk = 0;       // installed hook count
static int g_raceHooksSkipped = 0;  // skipped hook sites

static int RaceHooks_GateOpen(const struct Config* cfg)
{
	return (cfg != NULL && cfg->raceEnable != 0 && cfg->legacyFaithful == 0) ? 1 : 0;
}

// R20: unlock gate init. Fail-closed default (story mode locked; probe is
// byte-verify only, no detour installed). SEH-fenced; a fault shuts the gate
// down (IsUnlocked -> 0).
static void RaceHooks_InitGate(const struct Config* cfg)
{
	int fault = 0;

	__try {
		RaceGate_InitFromConfig(cfg);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
		RaceGate_Shutdown();
	}
	if(fault && dbglog_first("RaceGateInitFault"))
		dbglog("[Race] gate fault where=init reason=seh");
}

// R19: clear the report-only reward ledger/skip latches for a fresh init.
static void RaceHooks_InitRewards(void)
{
	__try {
		RaceRewards_Reset();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_first("RaceRewardsInitFault"))
			dbglog("[Race] reward fault where=init reason=seh");
	}
}

// R17: load the versioned/checksummed progress file (config-gated, zero I/O
// when disabled). SEH-fenced; a fault releases progress state (fail-closed).
static void RaceHooks_InitProgress(const struct Config* cfg)
{
	int fault = 0;

	__try {
		RaceProgress_InitFromConfig(cfg, asipath);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		fault = 1;
		RaceProgress_Release();
	}
	if(fault && dbglog_first("RaceProgressInitFault"))
		dbglog("[Race] progress fault where=init reason=seh");
}

int Race_InstallHooks(void)
{
	if(g_raceHooksLatch){
		return g_raceHooksOk;
	}
	g_raceHooksLatch = 1;
	g_raceHooksOk = 0;
	g_raceHooksSkipped = 0;

	// R10: fresh mode/session state on (re)init (idempotent; clears R06 route
	// state + mode latches; does not read files or touch game memory).
	RaceModes_Reset();

	if(!RaceHooks_GateOpen(config)){
		// Fail closed: zero file reads, no hooks, extras disabled/released
		// with zero I/O, state disabled/zeroed.
		RaceState_LoadFromConfig(config, asipath);
		RaceRewards_Reset();
		RaceGate_Shutdown();
		RaceProgress_Release();
		if(dbglog_first("RaceHooksDisabled"))
			dbglog("[Race] hooks installed ok=0 skipped=0");
		if(dbglog_first("RaceHooksDisabledReason"))
			dbglog("[Race] hook skip site=all reason=disabled");
		return 0;
	}

	// Race init: config-gated load of the R01 data pack. Emits the canonical
	// bounded receipt from RaceData_LoadAll:
	//   [Race] data load races=<n> routes=<n> ok=<n> bad=<n>
	RaceState_LoadFromConfig(config, asipath);

	// R17/R19/R20 wiring (all gated on config && raceEnable && !legacyFaithful):
	//  - R20 unlock gate init (fail-closed story default; byte-verify probe)
	//  - R19 report-only rewards ledger reset
	//  - R17 progress load (<gameDir><raceDataDir>\progress.dat)
	RaceHooks_InitGate(config);
	RaceHooks_InitRewards();
	RaceHooks_InitProgress(config);

	// R04 hook table: the plan specifies the single install entry but locks no
	// byte-verified game-address site for the race frame entry/loop yet
	// (R06+ markers/checkpoints, R20 unlock gate own their verified sites).
	// Fail closed: install nothing, report the skipped site once.
	g_raceHooksSkipped = 1;
	if(dbglog_first("RaceHooksInstalled"))
		dbglog("[Race] hooks installed ok=%d skipped=%d", g_raceHooksOk, g_raceHooksSkipped);
	if(dbglog_first("RaceHookSkipFrameTick"))
		dbglog("[Race] hook skip site=frame_tick reason=unverified");
	return g_raceHooksOk;
}

int Race_HooksInstalled(void)
{
	return g_raceHooksOk;
}

void Race_Shutdown(void)
{
	if(!g_raceHooksLatch && !RaceState_IsEnabled() && !RaceState_IsLoaded() &&
	   !RaceModes_IsActive() && !RaceProgress_IsEnabled())
		return;
	// R17: persist changed progress on shutdown while the config gate is open
	// (bounded: Save skips unchanged). SEH-fenced; release is unconditional.
	if(RaceHooks_GateOpen(config) && RaceProgress_IsEnabled()){
		__try {
			RaceProgress_Save();
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			if(dbglog_first("RaceProgressShutdownFault"))
				dbglog("[Race] progress fault where=shutdown reason=seh");
		}
	}
	g_raceHooksLatch = 0;
	g_raceHooksOk = 0;
	g_raceHooksSkipped = 0;
	// R10: release the mode session + R06 route state before the R04 core/store
	// teardown; fail-closed and idempotent on repeated calls.
	RaceModes_Reset();
	RaceCore_Reset();
	// R17/R19/R20 teardown (no I/O, no heap, idempotent).
	RaceProgress_Release();
	RaceRewards_Reset();
	RaceGate_Shutdown();
	RaceState_Release();
}
