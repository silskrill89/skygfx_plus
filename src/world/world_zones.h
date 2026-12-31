#pragma once
#ifndef WORLD_ZONES_H
#define WORLD_ZONES_H

// W10 world zone / territory label registry (MCLA-SA definitive edition, P2).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §8 (world layer), §9 P2 W10,
// §11 lock. Data schema: docs/reports/world-W07-district-extensions.md,
// asset_packs/base/world/README.md + route_anchors.ini.
//
// Scope (bounded, data-only, M0/M1):
//   - read <gameDir>\<worldDataDir>\<pack>\world\*.ini (bounded INI-like)
//   - parse [zone.<id>] and [anchor.<id>] sections only; other sections ignored
//   - fixed/POD tables only, no heap, no per-frame work
//   - SEH-fenced file I/O, handles closed on every path
//   - passive lookup API (count/entries/by-id/by-position)
//   - config-gated: worldZoneEnable=0 (default) or legacyFaithful=1 -> no reads,
//     zero work, store disabled.
//   - NO engine hooks (no CStreaming/CIplStore/CTheZones), NO world geometry
//     replacement, NO gameplay/story/save mutation, draws nothing.
//
// Receipts ([World] only, bounded):
//   [World] zone load pack=<name> count=<zones+anchors> ok=<0|1>
//   [World] zone skip pack=<name> reason=<disabled|absent|path_traversal|...>
//   [World] zone skip pack=<name> file=<file> reason=<...>
//   [World] zone unload

#include <stdint.h>

// ---- compile-time bounds (W07 limits aligned) ----
#define WORLD_ZONE_MAX_PACKS          8
#define WORLD_ZONE_MAX_FILES_PER_PACK 8
#define WORLD_ZONE_MAX_ZONES          16
#define WORLD_ZONE_MAX_ANCHORS        32
#define WORLD_ZONE_MAX_NAME           48
#define WORLD_ZONE_MAX_TITLE          64
#define WORLD_ZONE_MAX_TOKEN          32
#define WORLD_ZONE_MAX_STATUS         16
#define WORLD_ZONE_MAX_PATH           260
#define WORLD_ZONE_MAX_REL_DIR        128
#define WORLD_ZONE_MAX_FILE_BYTES     (64 * 1024)
#define WORLD_ZONE_LINE_MAX           1024
#define WORLD_ZONE_MAX_LINES          2048

// W07 reserved project model-ID band (see W07 report §4 / README).
#define WORLD_ZONE_ID_BAND_MIN        19900
#define WORLD_ZONE_ID_BAND_MAX        19999

enum WorldZoneAnchorKind {
	WORLD_ZONE_ANCHOR_ENTRY    = 0,
	WORLD_ZONE_ANCHOR_EXIT     = 1,
	WORLD_ZONE_ANCHOR_WAYPOINT = 2
};

// Zone record (POD, fixed). Zero-initialised by Release/Load.
struct WorldZone {
	char  id[WORLD_ZONE_MAX_NAME];
	char  title[WORLD_ZONE_MAX_TITLE];
	char  district[WORLD_ZONE_MAX_TOKEN];
	char  kind[WORLD_ZONE_MAX_TOKEN];
	int   idMin;                     // parsed id_band lo (inclusive)
	int   idMax;                     // parsed id_band hi (inclusive)
	float anchorX;
	float anchorY;
	float anchorZ;
	float anchorYaw;
	float anchorScale;
	char  connectsTo[WORLD_ZONE_MAX_NAME];
	int   statusUnverified;          // 1 = status=unverified (only accepted value)
	int   packIndex;                 // ordering ordinal of source pack (0..)
	int   anchorFirst;               // index into anchor table (-1 when none)
	int   anchorCount;
	int   valid;
};

// Route anchor record (POD, fixed).
struct WorldZoneAnchor {
	char  id[WORLD_ZONE_MAX_NAME];
	char  zoneId[WORLD_ZONE_MAX_NAME]; // zone this anchor belongs to
	int   zoneIndex;                 // resolved index in zone table (-1 unresolved)
	int   kind;                      // WorldZoneAnchorKind
	float x;
	float y;
	float z;
	float heading;
	float radius;
	char  connectsTo[WORLD_ZONE_MAX_NAME];
	int   statusUnverified;
	int   packIndex;
	int   valid;
};

struct WorldZoneStats {
	int packsFound;
	int packsLoaded;
	int packsSkipped;
	int filesRead;
	int filesOk;
	int filesSkipped;
	int zones;
	int anchors;
	int enabled;
	int loaded;
};

// Global fixed store (no heap). Queries return pointers into this store.
struct WorldZoneStore {
	WorldZone       zones[WORLD_ZONE_MAX_ZONES];
	int             zoneCount;
	WorldZoneAnchor anchors[WORLD_ZONE_MAX_ANCHORS];
	int             anchorCount;
	WorldZoneStats  stats;
	int             enabled;
	int             loaded;
	char            root[WORLD_ZONE_MAX_PATH];
};

struct Config;

// ---- load / control ----

// Config-gated entry (main_hooks install path). Reads worldZoneEnable,
// legacyFaithful (forces off), worldDataDir. NULL cfg or disabled/legacy ->
// store reset, no file reads, one-shot skip receipt, returns 0.
// Returns total entries loaded (zones+anchors, >=0) or -1 on path/io fault.
int WorldZones_LoadFromConfig(const struct Config* cfg, const char* gameDir);

// Forced-enabled loader (same loader without config gate; test/tooling API).
// worldDataDir NULL/empty defaults to "asset_packs". Resets store first.
// Returns total entries loaded (>=0) or -1 on unsafe path / SEH fault.
int WorldZones_Load(const char* gameDir, const char* worldDataDir);

// Clears store (all outputs zeroed). Emits [World] zone unload once when a
// loaded+enabled store held state. Safe to call repeatedly.
void WorldZones_Release(void);

int WorldZones_IsEnabled(void);
int WorldZones_IsLoaded(void);

// ---- query API (passive, null-safe, no allocation) ----

int WorldZones_GetZoneCount(void);
const WorldZone* WorldZones_GetZone(int index);            // NULL out of range
const WorldZone* WorldZones_FindZone(const char* id);      // case-insensitive; NULL if absent/disabled
const WorldZoneStore* WorldZones_GetStore(void);
const WorldZoneStats* WorldZones_GetStats(void);

int WorldZones_GetAnchorCount(void);
const WorldZoneAnchor* WorldZones_GetAnchor(int index);    // NULL out of range
const WorldZoneAnchor* WorldZones_FindAnchor(const char* id);

// Position lookup: nearest valid anchor whose 3D radius contains (x,y,z).
// Non-finite input or disabled/unloaded store -> NULL.
const WorldZoneAnchor* WorldZones_FindAnchorAt(float x, float y, float z);

// Position lookup: nearest zone whose anchor point is within `radius`
// (3D distance; radius clamped 0 < r <= 10000). NULL if none/disabled.
const WorldZone* WorldZones_FindZoneAt(float x, float y, float z, float radius);

// "entry" | "exit" | "waypoint" | "unknown".
const char* WorldZones_AnchorKindName(int kind);

#endif // WORLD_ZONES_H
