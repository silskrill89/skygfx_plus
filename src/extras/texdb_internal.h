#pragma once
#include "skygfx.h"
#include "brdfLibrary.h"
#include <stddef.h>
#include <string>
#include <map>

// texdb_internal.h - role contract: cross-TU contract for the texdb.cpp
// split (pure move: whole functions, linkage-only edits).
//
// Owner map:
//   texdb.cpp        core: plugin offset, TexInfo lifetime flags, init/
//                    shutdown, TXD name tracking + hooks, public API.
//   texdb_parse.cpp  readTxt (token walk, duplicate merge), classify and
//                    material receipts, clampU8/strtolower.
//   texdb_lookup.cpp FindTexInfo cache + epoch, TexDbFindCB, cached surface
//                    and material record getters, ped-TXD miss receipts.
//   texdb_detail.cpp detail pool and detailTxd, resolveDetail/
//                    findDetailTexture, affiliate chain, stochastic views,
//                    pool teardown.
//
// Everything below is declared here once and defined in exactly ONE .cpp.
// Static helpers stay file-local in their owner; only symbols that cross a
// TU boundary are listed.

// ---- detail pool size (shared by parse/detail/core) ----
enum { NUM_DETAIL_TEXTURES = 100 };

// ---- exported by texdb.cpp (core) ----
extern std::map<std::string, TexInfo*> texdb;
extern int32 texdbOffset;
extern TexInfo faketexinfo;
extern bool texdbAlive;
extern char currentTxdName[32];

// ---- exported by texdb_lookup.cpp ----
void logMissOnce(const char *kind, const char *name, const char *why);
uint32 texdbNameHash(const char *name);
void texdbBumpEpoch(void);
void loadPedTxdNames(void);
void installTexDbFindCB(void);

// ---- exported by texdb_parse.cpp ----
void strtolower(std::string &s);
void readTxt(void);

// ---- exported by texdb_detail.cpp ----
extern RwTexture *detailTextures[NUM_DETAIL_TEXTURES];
extern RwTexDictionary *detailTxd;
extern int stochasticViewCount;
extern bool stochasticViewLogFull;
RwTexture *findDetailTexture(const char *name);
void resolveAffiliateChain(TexInfo *info);
void forgetAffiliateRefs(TexInfo *stale);
void resolveDetail(TexInfo *info);
TexInfo *stochasticViewFor(TexInfo *base);
TexInfo *stochasticViewRefresh(TexInfo *info);
void releaseDetailResources(void);
