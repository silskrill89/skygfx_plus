#pragma once
#ifndef WORLD_ASSETS_H
#define WORLD_ASSETS_H

// W04 world asset-pack loader (MCLA-SA definitive edition, P1).
// Spec: docs/reports/world-W01-asset-spec.md (pack layout, pack.ini schema,
// precedence, integrity limits, receipts). Plan: docs/plans/mcla-sa-definitive-edition-plan.md
// §7.4-7.5, §9 P1 W04, §11 lock.
//
// Scope (bounded):
//   - scan <gameDir>\<worldDataDir>\ for pack directories
//   - parse/validate <pack>\pack.ini (bounded INI parser, fail-closed)
//   - enumerate/validate allowlisted override files under overrides\<type>\
//     (path confinement, extension allowlist, size/count caps)
//   - deterministic load order (priority asc, name asc) + last-writer-wins
//     layer table keyed by asset name (case-insensitive)
//   - emit one [World] pack load receipt per pack (bounded/no flood)
//   - metadata only: no asset binary loading, no engine hooks, no streaming.
//
// Fixed/POD tables only; no heap; SEH-fenced file I/O; zero-initialised store.

#include <stdint.h>

// ---- compile-time bounds (W01 §5 / W01-F1 concrete values) ----
#define WORLD_MAX_PACKS              8
#define WORLD_MAX_OVERRIDES          512
#define WORLD_MAX_FILES_PER_PACK     512
#define WORLD_MAX_PACK_NAME          33
#define WORLD_MAX_PACK_VERSION       32
#define WORLD_MAX_PACK_AUTHOR        48
#define WORLD_MAX_PACK_LICENSE       32
#define WORLD_MAX_PACK_KIND          24
#define WORLD_MAX_PACK_TARGETS       128
#define WORLD_MAX_PACK_REQUIRES      8
#define WORLD_MAX_PATH               260
#define WORLD_MAX_REL_PATH           128
#define WORLD_MAX_ASSET_NAME         48
#define WORLD_MAX_FILE_NAME          96
#define WORLD_MAX_FILE_BYTES         (32u * 1024u * 1024u)   // per-file cap (W01 §5 default 32 MB)
#define WORLD_MAX_PACK_TOTAL_MB      256                     // clamp for manifest max_total_mb
#define WORLD_MAX_TOTAL_BYTES        (256ull * 1024ull * 1024ull) // global cap across loaded packs
#define WORLD_MAX_MANIFEST_BYTES     32768
#define WORLD_MANIFEST_LINE_MAX      256
#define WORLD_MANIFEST_MAX_LINES     512

// Override classes allowed in v1 (W01 §3.2). Directory name under overrides\.
enum WorldAssetType {
	WORLD_ASSET_TEXTURES = 0,   // overrides/textures/*.dds|*.png|*.txd
	WORLD_ASSET_MODELS   = 1,   // overrides/models/*.dff
	WORLD_ASSET_IDE      = 2,   // overrides/ide/*.ide|*.txt
	WORLD_ASSET_IPL      = 3,   // overrides/ipl/*.ipl|*.txt
	WORLD_ASSET_TIMECYC  = 4,   // overrides/timecyc/*.ini|*.txt
	WORLD_ASSET_DATA     = 5,   // overrides/data/*.ini|*.txt
	WORLD_ASSET_TYPE_COUNT = 6
};

// Loaded pack record (POD, fixed). Zero-initialised by Release/Load.
struct WorldAssetPack {
	char name[WORLD_MAX_PACK_NAME];          // manifest pack id (lowercase, == folder name)
	char version[WORLD_MAX_PACK_VERSION];
	char author[WORLD_MAX_PACK_AUTHOR];
	char license[WORLD_MAX_PACK_LICENSE];
	char kind[WORLD_MAX_PACK_KIND];          // "" if absent
	char targets[WORLD_MAX_PACK_TARGETS];
	char root[WORLD_MAX_PATH];               // full pack dir path
	int  schema;
	int  priority;
	int  maxFiles;
	int  maxTotalMb;
	int  contentMask;                        // [content] flags (informational)
	int  order;                              // deterministic load order (0 = first/earliest)
	int  filesDeclared;
	int  filesLoaded;
	int  filesSkipped;
	int  ok;                                 // 1 = loaded
};

// Active override layer entry (metadata only; no asset bytes loaded).
struct WorldOverride {
	int  type;                               // WorldAssetType
	int  packIndex;                          // winning pack index in WorldAssets_GetPack
	int  valid;
	int  conflicts;                          // times overwritten by a later pack
	uint64_t sizeBytes;
	char asset[WORLD_MAX_ASSET_NAME];        // lowercase key: basename without extension
	char relPath[WORLD_MAX_REL_PATH];        // e.g. overrides\textures\asphalt.dds
	char fullPath[WORLD_MAX_PATH];           // resolved path under pack root
};

struct WorldAssetStats {
	int packsFound;
	int packsLoaded;
	int packsSkipped;
	int packsFailed;
	int filesDeclared;
	int filesLoaded;
	int filesSkipped;
	int conflicts;
	int warnings;
	int enabled;
	int loaded;
	uint64_t totalBytes;
};

// Global fixed store (no heap). Queries return pointers into this store.
struct WorldAssetStore {
	WorldAssetPack  packs[WORLD_MAX_PACKS];
	int             packCount;
	WorldOverride   overrides[WORLD_MAX_OVERRIDES];
	int             overrideCount;
	WorldAssetStats stats;
	int             enabled;
	int             loaded;
	char            root[WORLD_MAX_PATH];
};

struct Config;

// ---- load / control ----

// Scans <gameDir>\<worldDataDir>\ and loads every valid pack (beta restore pack
// allowed; equivalent to betaRestoreEnable=1). worldDataDir NULL/empty defaults
// to "asset_packs". Resets the store first. Returns loaded pack count (>=0) or
// -1 on unsafe path/argument error. Null-safe: NULL/empty gameDir behaves as
// absent root (0 packs, receipt reason=absent). Emits receipts:
//   [World] pack load pack=... ver=... schema=... files=<loaded>/<declared> skipped=... ok=<0|1> reason=<...>
//   [World] pack skip pack=... reason=...
//   [World] pack conflict pack=<winner> overrides=<loser> asset=<name>
//   [World] pack warn pack=... field=... reason=unknown_key
int WorldAssets_Load(const char* gameDir, const char* worldDataDir);

// Same as WorldAssets_Load, with betaRestoreEnable gate: when 0, packs named
// "beta" or declaring kind=beta-restore are skipped (reason=beta_restore_disabled).
int WorldAssets_LoadEx(const char* gameDir, const char* worldDataDir, int betaRestoreEnable);

// Config-gated entry: reads worldAssetPackEnable, legacyFaithful (forces off),
// worldDataDir and betaRestoreEnable from *cfg. NULL cfg or disabled/legacy ->
// store reset, one-shot disabled receipt (pack=none ... reason=absent), returns 0.
// No manifests are read when disabled.
int WorldAssets_LoadFromConfig(const struct Config* cfg, const char* gameDir);

// Clears the store (all outputs zeroed). Safe to call repeatedly.
void WorldAssets_Release(void);

// Returns 1 if the last pass had packs enabled (config enabled / Load called), else 0.
int WorldAssets_IsEnabled(void);
// Returns 1 if a load pass completed (even if absent/zero packs), else 0.
int WorldAssets_IsLoaded(void);

// ---- query API (metadata only, null-safe) ----

int WorldAssets_GetPackCount(void);
const WorldAssetPack* WorldAssets_GetPack(int index);          // NULL out of range
const WorldAssetStore* WorldAssets_GetStore(void);
const WorldAssetStats* WorldAssets_GetStats(void);

int WorldAssets_GetOverrideCount(void);
const WorldOverride* WorldAssets_GetOverride(int index);       // NULL out of range

// Case-insensitive lookup by (type, asset name). Returns NULL if not found,
// store disabled/unloaded, type out of range, or name NULL/empty.
const WorldOverride* WorldAssets_FindOverride(int type, const char* name);

// Active override path (full path) for (type,name), or NULL. Metadata only.
const char* WorldAssets_GetOverridePath(int type, const char* name);

// Type helpers: directory name under overrides\ and reverse parse (-1 unknown).
const char* WorldAssets_TypeDirName(int type);
int WorldAssets_ParseTypeName(const char* name);

#endif // WORLD_ASSETS_H
