#pragma once
#ifndef RACE_INTERNAL_H
#define RACE_INTERNAL_H

// R01 race data loader — internal shared types/constants.
// Bounds are compile-time constants so the loader can reject oversize files
// before reading them (plan §5.8 / §8.1). Fixed arrays only; no per-frame heap.

#include <stddef.h>

#define RACE_MAX_RACES           64
#define RACE_MAX_ROUTES          64
#define RACE_MAX_CHECKPOINTS     64
#define RACE_MAX_CONTROL_POINTS  64   // reserved (route spline control points; R01 stores checkpoints)
#define RACE_MAX_GRID_SLOTS      16
#define RACE_MAX_CLASSES         8
#define RACE_MAX_CLASS_MODELS    32
#define RACE_MAX_SERIES          16
#define RACE_MAX_SERIES_EVENTS   16

#define RACE_ID_LEN              48
#define RACE_TITLE_LEN           64
#define RACE_PATH_LEN            128
#define RACE_TERRITORY_LEN       32
#define RACE_MODE_LEN            16
#define RACE_NAME_LEN            48
#define RACE_LINE_MAX            512
#define RACE_ERR_MAX             8    // capped per-file error receipts

// Checkpoint kinds (route row). Matches plan §5.8: 0=ring,1=arrow,2=gate,3=finish.
enum RaceCheckpointKind {
	RACE_CP_RING   = 0,
	RACE_CP_ARROW  = 1,
	RACE_CP_GATE   = 2,
	RACE_CP_FINISH = 3,
	RACE_CP_KIND_MAX = 3
};

enum RaceMode {
	RACE_MODE_UNKNOWN    = 0,
	RACE_MODE_SPRINT     = 1,
	RACE_MODE_CIRCUIT    = 2,
	RACE_MODE_TIMETRIAL  = 3,
	RACE_MODE_POINTTOPOINT = 4,
	RACE_MODE_TOURNAMENT = 5,
	RACE_MODE_PINKSLIP   = 6,
	RACE_MODE_CLUB       = 7
};

struct RaceCheckpoint {
	float x;
	float y;
	float z;
	float radius;
	int   kind;
	float heading;    // degrees, optional; 0 if absent
	int   hasHeading;
};

struct RaceRoute {
	char          id[RACE_ID_LEN];      // basename without extension
	char          source[RACE_PATH_LEN];
	int           checkpointCount;
	RaceCheckpoint checkpoints[RACE_MAX_CHECKPOINTS];
	int           valid;
};

struct RaceGridSlot {
	float x;
	float y;
	float z;
	float r;          // trigger radius / heading slot radius per plan entry field
};

struct RaceDef {
	char  id[RACE_ID_LEN];
	char  title[RACE_TITLE_LEN];
	char  modeName[RACE_MODE_LEN];
	int   mode;                          // RaceMode
	char  territory[RACE_TERRITORY_LEN];
	char  classMask[RACE_NAME_LEN];      // raw mask like "D|C" (validated chars)
	int   laps;
	char  routeRef[RACE_PATH_LEN];       // as declared (relative)
	char  routeId[RACE_ID_LEN];          // resolved basename
	int   entryCount;
	RaceGridSlot entries[RACE_MAX_GRID_SLOTS];
	int   rewardCash;
	char  rewardCar[RACE_NAME_LEN];
	char  series[RACE_NAME_LEN];
	char  unlock[RACE_NAME_LEN];
	char  source[RACE_PATH_LEN];
	int   valid;
};

struct RaceClassDef {
	char  id[8];                         // D/C/B/A/S
	char  name[RACE_NAME_LEN];
	int   modelCount;
	char  models[RACE_MAX_CLASS_MODELS][RACE_NAME_LEN]; // optional model names; may be empty
	int   valid;
};

struct RaceSeriesDef {
	char  id[RACE_NAME_LEN];
	char  title[RACE_TITLE_LEN];
	char  requires[RACE_NAME_LEN];
	int   eventCount;
	char  events[RACE_MAX_SERIES_EVENTS][RACE_ID_LEN];
	char  boss[RACE_ID_LEN];
	char  points[RACE_NAME_LEN];         // raw "10,6,4,2" stored
	char  nextTier[RACE_NAME_LEN];
	int   valid;
};

struct RaceDataStats {
	int racesLoaded;
	int routesLoaded;
	int classesLoaded;
	int seriesLoaded;
	int filesOk;
	int filesBad;
	int racesRejected;
	int routesRejected;
};

// Global fixed store (R01). No heap; reset by RaceData_Release().
struct RaceDataStore {
	RaceDef        races[RACE_MAX_RACES];
	int            raceCount;
	RaceRoute      routes[RACE_MAX_ROUTES];
	int            routeCount;
	RaceClassDef   classes[RACE_MAX_CLASSES];
	int            classCount;
	RaceSeriesDef  series[RACE_MAX_SERIES];
	int            seriesCount;
	RaceDataStats  stats;
	int            loaded;
	char           baseDir[RACE_PATH_LEN]; // resolved load root
};

RaceDataStore& RaceData_GetStore(void);

// Internal helpers exposed for the single TU / future TUs in this module.
void RaceData_Trim(char* s);
void RaceData_StripComment(char* s);
int  RaceData_StrEqI(const char* a, const char* b);
int  RaceData_IsSafeRelPath(const char* p);
void RaceData_PathBasenameNoExt(const char* path, char* out, size_t outSize);
void RaceData_JoinPath(char* out, size_t outSize, const char* a, const char* b);
int  RaceData_ParseInt(const char* s, int* out);
int  RaceData_ParseFloat(const char* s, float* out);
int  RaceData_ParseMode(const char* s);
const char* RaceData_ModeName(int mode);

#endif // RACE_INTERNAL_H
