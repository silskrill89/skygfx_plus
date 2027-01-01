# Race R19 — Rewards ledger

> **Provenance:** this report is a **reconstruction written 2026-12-31** by the docs-correlation
> lane (lane B) to close the dead citation `docs/reports/race-R19-rewards.md` in
> `src/race/race_rewards.cpp:2` / `race_rewards.h:6`. It describes the code as it stands in the
> tree; it is not the original landing report (that file was never written; `docs/MASTER-TODO.md`
> itself said "no R19 report on disk").

## Scope

Report-only reward ledger for finished races. **No game-money / stat / garage memory is read or
written** — the ledger and a callback seam only.

| Item | Value | Source |
|---|---|---|
| Files | `src/race/race_rewards.h`, `race_rewards.cpp` (451 LOC) | — |
| Build wiring | `build/skygfx.vcxproj:198-200` (headers), `:336-338` (TUs) | with R17/R20 |
| Config gate | `config && raceEnable && !legacyFaithful` (fail-closed) | `race_rewards.cpp:117` `RaceRewards_GateOpen` |
| Ledger | static POD, `RACE_REWARDS_MAX_ENTRIES = 64`, upsert by `raceId`, full ⇒ `reason=ledger_full` | `race_rewards.h:23` |
| Version | `RACE_REWARDS_VERSION = 1` | `race_rewards.h:24` |
| Memory | no heap, no per-frame work, SEH-fenced | header contract |

## API

```c
int  RaceRewards_OnRaceFinished(const char* raceId, int place, unsigned int elapsedMs);
int  RaceRewards_OnRaceFinishedEx(const char* raceId, int place, unsigned int elapsedMs,
                                  RaceRewardReceipt* outReceipt);
int  RaceRewards_GetVersion(void);
int  RaceRewards_IsEnabled(void);
void RaceRewards_SetProgressHook(RaceRewardsProgressHook hook);
const RaceRewardsLedger* RaceRewards_GetLedger(void);
const RaceRewardsEntry*  RaceRewards_Find(const char* raceId);
int  RaceRewards_GetLedgerCount(void);
unsigned int RaceRewards_GetTotalCash(void);
const RaceRewardReceipt* RaceRewards_GetLastReceipt(void);
const char* RaceRewards_StatusName(int status);
```

Caller: `RaceCore_FinishRace` (`src/race/race_core.cpp:41-64`) — finished race → ledger entry +
progress record/save (R17).

## Rules

- Inputs from `RaceDef` (`reward_cash` / `reward_car` / `series`), resolved via `RaceData_FindRace`.
- Cash = `reward_cash` × placement percent (`RaceRewards_PlacePercent`) × class percent
  (`RaceRewards_ClassPercent`), clamped: `CASH_BASE_CAP 10,000,000` pre-multiply,
  `CASH_CAP 1,000,000` post-multiply.
- Car unlock flag when `place <= RACE_REWARDS_CAR_PLACE_MAX (3)`.
- Series points 10/6/4/2 for places 1..4, else 0 (`RACE_REWARDS_SERIES_PLACE_MAX 4`).
- Elapsed ms clamped to `RACE_REWARDS_ELAPSED_CAP_MS` (24 h); `place` clamped to
  `RACE_REWARDS_PLACE_MAX (999)`; bad id/place ⇒ skip status, never partial write.
- Status enum: `OK, SKIP_DISABLED, SKIP_NO_ID, SKIP_BAD_PLACE, SKIP_NO_DATA, SKIP_NO_REWARD,
  SKIP_LEDGER, SKIP_FAULT` (`race_rewards.h:43-52`).

## Receipts

```
[Race] reward skip reason=<reason>                       (one-shot per reason)
[Race] reward id=<id> place=<p> cash=<c> car=<car> ok=<0|1>
[Race] reward fault where=finish id=<id> reason=seh      (emitted by race_core.cpp:64)
```

## Open items

- `RaceRewards_SetProgressHook` seam is never installed by R17 in-tree (`race_progress` is not
  linked through it) — rewards do not yet feed series progress except via the point table.
- `race_rewards.h:15` comment claims `race_progress.h` "is NOT in the vcxproj yet" — stale, both
  TUs are in `build/skygfx.vcxproj:336-338`.
- Related: `docs/reports/race-R17-R20-wiring.md` (lifecycle), `docs/reports/race-R17-progress.md`.

Footer: `Fix type: dead doc citation closed (reconstructed report) | Files: docs/reports/race-R19-rewards.md`
