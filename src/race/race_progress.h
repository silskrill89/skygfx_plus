#pragma once
#ifndef RACE_PROGRESS_H
#define RACE_PROGRESS_H

// R17 race progress persistence (atomic, versioned, checksummed).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §6 (gate/progress),
// §8.1 (race_progress), §9 P3 R17, §11 locks.
//
// Scope (bounded, foundation):
//   - fixed POD on-disk format with magic/version/size/checksum (FNV-1a32 over
//     payload) + per-race best/points/completion records (64 slots, 27 now +
//     future 64) and ownership/series/tier/car bitmasks
//   - atomic write: temp file + FlushFileBuffers + MoveFileExA(REPLACE_EXISTING|
//     WRITE_THROUGH); corrupt/mismatch/missing -> clean defaults + one-shot
//     bounded receipt (fail-closed, never crashes caller)
//   - config gate: raceEnable != 0 && legacyFaithful == 0 (disabled = zero I/O)
//   - idempotent init/load/save/reset/release; SEH-fenced file I/O; no heap;
//     bounded path buffers; raceDataDir traversal guard
//   - receipts: [Race] progress load ok=<0|1> version=<n> races=<n> points=<n>
//     reason=<...> (bounded/one-shot per load attempt); write receipt bounded
//     once/change only
//
// Path (default): <gameDir>\<raceDataDir>\progress.dat
//   (raceDataDir defaults to "race" => <gameDir>\race\progress.dat, matching
//    plan §8.2 and RaceData base-dir convention).

#include "race_internal.h"

#define RACE_PROGRESS_MAGIC            0x47505252u /* 'RPRG' little-endian */
#define RACE_PROGRESS_VERSION          1u
#define RACE_PROGRESS_MAX_RACES        RACE_MAX_RACES  /* 64 */
#define RACE_PROGRESS_MAX_SERIES       RACE_MAX_SERIES /* 16 */
#define RACE_PROGRESS_ID_LEN           RACE_ID_LEN      /* 48 */

#define RACE_PROGRESS_FLAG_COMPLETED   0x00000001u
#define RACE_PROGRESS_FLAG_UNLOCKED    0x00000002u

// Global flags (RaceProgressFile::flags)
#define RACE_PROGRESS_GFLAG_LS_UNLOCKED     0x00000001u
#define RACE_PROGRESS_GFLAG_CHAMP_DONE      0x00000002u

struct Config;

struct RaceProgressRaceRec {
	char          id[RACE_PROGRESS_ID_LEN];
	unsigned int  flags;
	unsigned int  bestTimeMs;    /* 0 = none */
	unsigned int  bestPlace;     /* 0 = none, 1..N */
	unsigned int  points;
	unsigned int  completions;
	unsigned int  lastClass;     /* class index/id hash-free slot; 0 = unset */
	unsigned int  lastPlace;
	unsigned int  lastTimeMs;
	unsigned int  reserved[2];
};

struct RaceProgressFile {
	unsigned int magic;
	unsigned int version;
	unsigned int size;           /* sizeof(RaceProgressFile) */
	unsigned int checksum;       /* FNV-1a32 over payload (flags .. end), 0 when computing */
	/* payload */
	unsigned int flags;          /* global flags */
	unsigned int totalPoints;
	unsigned int racesCompleted; /* number of race slots with COMPLETED flag */
	unsigned int raceCount;      /* number of used race slots */
	unsigned int carOwnershipLo; /* cars 0..31 */
	unsigned int carOwnershipHi; /* cars 32..63 */
	unsigned int seriesDoneMask; /* series 0..31 */
	unsigned int seriesPoints[RACE_PROGRESS_MAX_SERIES];
	unsigned int tierDoneMask;   /* territory/tier completion bits */
	unsigned int reserved[8];
	RaceProgressRaceRec races[RACE_PROGRESS_MAX_RACES];
};

struct RaceProgressResult {
	int          found;          /* 1 if race slot existed/matched */
	int          slot;           /* slot index or -1 */
	int          updated;        /* 1 if record changed */
	unsigned int bestTimeMs;
	unsigned int bestPlace;
	unsigned int points;         /* record points */
	unsigned int totalPoints;    /* global total points */
	unsigned int completions;
};

// Lifecycle / config gate (idempotent).
int  RaceProgress_InitFromConfig(const struct Config* cfg, const char* gameDir);
int  RaceProgress_Load(void);
int  RaceProgress_Save(void);
void RaceProgress_Reset(void);
void RaceProgress_Release(void);

int  RaceProgress_IsLoaded(void);
int  RaceProgress_IsEnabled(void);

// Race result / lookup. RecordRaceResult creates slot if missing (bounded).
// Returns result snapshot (best/points after update). No-op (updated=0) when
// disabled/unloaded/invalid args.
RaceProgressResult RaceProgress_RecordRaceResult(const char* raceId, int place, unsigned int timeMs, int classId);
const RaceProgressRaceRec* RaceProgress_Get(const char* raceId);
int  RaceProgress_Set(const RaceProgressRaceRec* rec); /* upsert by rec->id; 1 ok */

// Ownership / progression helpers (plan §6).
unsigned int RaceProgress_GetTotalPoints(void);
void RaceProgress_AddTotalPoints(unsigned int delta);

int  RaceProgress_GetSeriesPoints(int seriesIndex);
void RaceProgress_SetSeriesPoints(int seriesIndex, unsigned int points);
void RaceProgress_AddSeriesPoints(int seriesIndex, unsigned int delta);

unsigned int RaceProgress_GetSeriesDoneMask(void);
int  RaceProgress_IsSeriesDone(int seriesIndex);
void RaceProgress_SetSeriesDone(int seriesIndex, int done);

unsigned int RaceProgress_GetTierDoneMask(void);
int  RaceProgress_IsTierDone(int tierIndex);
void RaceProgress_SetTierDone(int tierIndex, int done);

int  RaceProgress_IsCarOwned(int carIndex);
void RaceProgress_SetCarOwned(int carIndex, int owned);
unsigned int RaceProgress_GetCarOwnershipLo(void);
unsigned int RaceProgress_GetCarOwnershipHi(void);

int  RaceProgress_IsLsUnlocked(void);
void RaceProgress_SetLsUnlocked(int unlocked);

int  RaceProgress_IsChampionshipDone(void);
void RaceProgress_SetChampionshipDone(int done);

// Diagnostics (bounded; no heap).
const RaceProgressFile* RaceProgress_GetFile(void);
const char* RaceProgress_GetPath(void);

#endif // RACE_PROGRESS_H
