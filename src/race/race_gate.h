#pragma once
#ifndef RACE_GATE_H
#define RACE_GATE_H

// R20 race unlock gate (story side-story unlock after LS stretch).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §6 / P3 R20.
//
// API (bounded, fail-closed, no heap):
//   - RaceGate_InitFromConfig(cfg): reads raceUnlockMode/raceGateDebug, resets
//     state, performs a byte-verify probe for the story-gate detection path.
//     Never installs a game-memory hook when the LS-done mapping is unverified.
//   - RaceGate_IsUnlocked(): returns 1 only when the gate is unlocked.
//   - RaceGate_Refresh(): change-only/throttled receipt refresh; re-evaluates
//     unlock state for the active mode (mode 0 stays fail-closed locked unless
//     a provable detection latches ls_done; no such mapping is installed here).
//   - RaceGate_Shutdown(): clears state/latches (idempotent).
//
// Modes (raceUnlockMode): 0=story gate (default, fail-closed), 1=always
// unlocked (dev/test), 2=never unlocked. legacyFaithful/raceEnable do not
// force-unlock; callers gate race entry separately.
//
// Detection (R20 spike):
//   A) mission/script global read for "LS chapter done" — NOT PROVABLE from
//      gta-reversed/exe evidence in this lane (address/mapping OPEN); not read.
//   B) mission-pass hook (CStats::RegisterMissionPassed, gta-reversed address
//      0x558EA0, US 1.0 exe) — byte-verified at runtime before any install.
//      The LS-final-mission-id mapping is unverified, so no detour is
//      installed and the gate stays locked (fail-closed) with a one-shot
//      [Race] gate skipped reason=unverified receipt.
//
// Receipts (bounded, [Race] prefix only):
//   [Race] unlock gate mode=<story|always|never> unlocked=<0|1> ls_done=<0|1> reason=<...>
//   [Race] gate skipped reason=<...>
//   (raceGateDebug may emit extra [Race] gate probe ... receipts)

struct Config;

void RaceGate_InitFromConfig(const struct Config* cfg);
int  RaceGate_IsUnlocked(void);
void RaceGate_Refresh(void);
void RaceGate_Shutdown(void);

#endif // RACE_GATE_H
