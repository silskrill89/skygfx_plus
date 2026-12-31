#pragma once
#ifndef RACE_DATA_H
#define RACE_DATA_H

// R01 race data loader/validator (text INI-like). See docs/plans/mcla-sa-definitive-edition-plan.md §5.
// Loads from <gameDir>\<raceDataDir>\race_packs\base\{races,routes,classes.ini,series.ini}.
// Fixed arrays, bounded parsing, SEH-fenced file I/O, no heap. Deterministic validation.

#include "race_internal.h"

// Resets store then loads+validates base pack. Returns number of valid races loaded (>=0),
// or -1 on fatal argument/path error. Emits bounded receipt:
//   [Race] data load races=<n> routes=<n> ok=<n> bad=<n>
int RaceData_LoadAll(const char* gameDir, const char* raceDataDir);

// Clears store and stats. Safe to call multiple times.
void RaceData_Release(void);

// Lookups (NULL if not found / out of range). IDs are case-insensitive.
const RaceDef*    RaceData_FindRace(const char* id);
const RaceRoute*  RaceData_FindRoute(const char* id);
const RaceClassDef*  RaceData_FindClass(const char* id);
const RaceSeriesDef* RaceData_FindSeries(const char* id);

// Indexed access (NULL if out of range).
const RaceDef*    RaceData_GetRace(int index);
const RaceRoute*  RaceData_GetRoute(int index);
const RaceClassDef* RaceData_GetClass(int index);
const RaceSeriesDef* RaceData_GetSeries(int index);

int RaceData_GetRaceCount(void);
int RaceData_GetRouteCount(void);
int RaceData_GetClassCount(void);
int RaceData_GetSeriesCount(void);
const RaceDataStats* RaceData_GetStats(void);

// Returns 1 if store has a successful load pass (even if some files were rejected), else 0.
int RaceData_IsLoaded(void);

#endif // RACE_DATA_H
