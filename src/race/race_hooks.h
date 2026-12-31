#pragma once
#ifndef RACE_HOOKS_H
#define RACE_HOOKS_H

// R04 race hook install entry (single call from src/core/main_hooks.cpp).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8.1 (race_hooks),
// §8.2 (install), §9 P2 R04, §11 locks.
//
// Race_InstallHooks():
//   - idempotent (one-shot latch; repeated calls return the cached result)
//   - config gate: config != NULL && config->raceEnable != 0 &&
//     config->legacyFaithful == 0; disabled path performs no file reads,
//     installs nothing, fails closed with a bounded receipt
//   - enabled path loads the R01 race data pack via RaceState_LoadFromConfig
//     (one-shot [Race] data load receipt) and logs the bounded
//     [Race] hooks installed ok=<n> skipped=<n> receipt
//   - R17/R19/R20 wiring (same gate): unlock gate init (RaceGate_InitFromConfig,
//     fail-closed story default, byte-verify probe only, no detour), reward
//     ledger reset, and progress load (RaceProgress_InitFromConfig ->
//     <gameDir><raceDataDir>\progress.dat). Shutdown saves changed progress
//     (while gated), releases progress, resets ledger and shuts the gate down.
//     Disabled path does zero I/O (release/reset/shutdown only).
//   - R04 installs no game-address hook: no site is byte-verified/locked for
//     the race frame entry yet (R06+ own verified hook sites). The skipped
//     site is logged once with reason=unverified.
//   - no writes to game memory, no per-frame work, no heap.

// Returns installed hook count (0 in R04). Idempotent.
int  Race_InstallHooks(void);
int  Race_HooksInstalled(void);
// Saves changed progress (if gated/enabled), releases race session/data +
// R17/R19/R20 state and clears the install latch (safe repeat).
void Race_Shutdown(void);

#endif // RACE_HOOKS_H
