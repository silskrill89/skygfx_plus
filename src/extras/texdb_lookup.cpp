#include "texdb_internal.h"

// Miss reporting: the same name is looked up on every TXD access, so each
// distinct miss is reported once instead of once per call. Fixed storage on
// purpose: no allocator work and no static destructor at DLL unload.
// Per-category slot budgets: a single shared table let the init-time affiliate
// misses (texdb_detail.cpp) fill every slot, silently dropping all runtime
// texture / sibling / detail receipts. Each category has its own bounded
// slice, so one category can never starve another. Total storage stays fixed
// (MISS_CATS * MISS_PER_CAT * MISS_KEY_LEN bytes), no allocator work and no
// static destructor at DLL unload.
enum { MISS_CATS = 6, MISS_PER_CAT = 32, MISS_KEY_LEN = 96,
       MISS_CAT_AFFILIATE = 0, MISS_CAT_PED = 1, MISS_CAT_TEXTURE = 2,
       MISS_CAT_SIBLING = 3, MISS_CAT_DETAIL = 4, MISS_CAT_OTHER = 5 };
static char missKeys[MISS_CATS][MISS_PER_CAT][MISS_KEY_LEN];
static int missCatCount[MISS_CATS];
static bool missCatFull[MISS_CATS];
static const char *const missCatNames[MISS_CATS] = {
	"affiliate", "ped", "texture", "sibling", "detail", "other"
};

static int
missKindCategory(const char *kind)
{
	if(kind == nil)
		return MISS_CAT_OTHER;
	// "affiliate", "affiliate cycle", "affiliate depth"
	if(strncmp(kind, "affiliate", 9) == 0)
		return MISS_CAT_AFFILIATE;
	// "texture"
	if(strcmp(kind, "texture") == 0)
		return MISS_CAT_TEXTURE;
	// "sibling"
	if(strcmp(kind, "sibling") == 0)
		return MISS_CAT_SIBLING;
	// "detail texture", "detail pool"
	if(strncmp(kind, "detail", 6) == 0)
		return MISS_CAT_DETAIL;
	// "txd find callback" and any future kind
	return MISS_CAT_OTHER;
}

void
logMissOnce(const char *kind, const char *name, const char *why)
{
	char key[MISS_KEY_LEN];
	int cat = missKindCategory(kind);
	int i;

	snprintf(key, sizeof(key), "%s:%s", kind ? kind : "?", name ? name : "?");
	for(i = 0; i < missCatCount[cat]; i++)
		if(strcmp(missKeys[cat][i], key) == 0)
			return;
	if(missCatCount[cat] >= MISS_PER_CAT){
		if(!missCatFull[cat]){
			missCatFull[cat] = true;
			dbglog("texdb: miss log full (cat=%s %d entries), further unique misses suppressed",
				missCatNames[cat], MISS_PER_CAT);
		}
		return;
	}
	strncpy(missKeys[cat][missCatCount[cat]], key, MISS_KEY_LEN-1);
	missKeys[cat][missCatCount[cat]][MISS_KEY_LEN-1] = '\0';
	missCatCount[cat]++;
	if(why)
		dbglog("texdb: %s '%s' missed (%s)", kind ? kind : "?", name ? name : "?", why);
	else
		dbglog("texdb: %s '%s' missed", kind ? kind : "?", name ? name : "?");
}

// Bounded lookup cache in front of the texdb map. Every TXD texture access
// runs FindTexInfo and the map key is a std::string (one allocation per
// call); a fixed direct-mapped array of {hash, epoch, TexInfo*} keeps the hot
// path allocation-free. Correctness rule: texdbBumpEpoch() runs after EVERY
// mutation of texdb (insert, replace, delete, clear) and an entry is only
// used while its epoch is the current one - so the cache can never return a
// TexInfo that was deleted or replaced, even though the map entry it came
// from is gone. Bounded fixed storage: no allocator work, no static
// destructor at DLL unload.
enum { TEXDB_CACHE_SIZE = 256, TEXDB_CACHE_NAME_LEN = 64 };
struct TexDbCacheEntry {
	uint32 hash;
	uint32 epoch;
	TexInfo *info;
	// Only consulted while info == nil (cached miss): the missed name, so a
	// cached miss can never answer for a different name that shares the hash
	// or the direct-mapped slot. Empty = miss not cacheable (long name).
	char missName[TEXDB_CACHE_NAME_LEN];
};
static TexDbCacheEntry texdbCache[TEXDB_CACHE_SIZE];
static uint32 texdbEpoch = 1;

// Raw lookup miss receipt. FindTexInfo also runs for affiliate/sibling names
// and direct callers, not only for TexDbFindCB's texture lookups, so those
// misses get their own bounded receipt: each distinct name is reported once,
// fixed storage, no allocator work, no destructor at DLL unload.
enum { MAX_LOOKUP_MISS_REPORTS = 64, LOOKUP_MISS_KEY_LEN = 64 };
static char lookupMissKeys[MAX_LOOKUP_MISS_REPORTS][LOOKUP_MISS_KEY_LEN];
static int lookupMissCount;
static bool lookupMissLogFull;

static void
logLookupMissOnce(const char *name)
{
	char key[LOOKUP_MISS_KEY_LEN];
	int i;

	if(name == nil || name[0] == '\0')
		return;
	strncpy(key, name, sizeof(key)-1);
	key[sizeof(key)-1] = '\0';
	for(i = 0; i < lookupMissCount; i++)
		if(_stricmp(lookupMissKeys[i], key) == 0)
			return;
	if(lookupMissCount >= MAX_LOOKUP_MISS_REPORTS){
		if(!lookupMissLogFull){
			lookupMissLogFull = true;
			dbglog("texdb: lookup miss receipt full (%d entries), further receipts suppressed", MAX_LOOKUP_MISS_REPORTS);
		}
		return;
	}
	strncpy(lookupMissKeys[lookupMissCount], key, LOOKUP_MISS_KEY_LEN-1);
	lookupMissKeys[lookupMissCount][LOOKUP_MISS_KEY_LEN-1] = '\0';
	lookupMissCount++;
	dbglog("[TexLookup] miss name=%s", key);
}

uint32
texdbNameHash(const char *name)
{
	// The record's identity hash IS the classifier's (brdfLibrary.h): one
	// definition for the writer (fillMaterialRecord) and the reader
	// (MaterialRecordNameValid), so a record can never be rejected or
	// accepted because two copies of the hash drifted apart.
	return MaterialNameHash(name);
}

void
texdbBumpEpoch(void)
{
	texdbEpoch++;
	if(texdbEpoch == 0){
		// 2^32 mutations: restart from a clean cache instead of aliasing
		// epoch 0 with ancient entries.
		memset(texdbCache, 0, sizeof(texdbCache));
		texdbEpoch = 1;
	}
}

TexInfo*
FindTexInfo(char *name)
{
	TexDbCacheEntry *e;
	uint32 h;

	if(name == nil)
		return nil;
	h = texdbNameHash(name);
	e = &texdbCache[h % TEXDB_CACHE_SIZE];
	// Same epoch = no texdb mutation since this entry was filled, so its
	// TexInfo is still owned by the map. The name compare rejects hash
	// collisions; a nil name (roadsign) never matches a real query.
	if(e->epoch == texdbEpoch && e->hash == h){
		if(e->info == nil){
			// A cached miss only answers for the exact name that missed: a
			// different name sharing the hash/slot must still reach the map.
			if(e->missName[0] && _stricmp(e->missName, name) == 0)
				return nil;
		}else if(e->info->name && _stricmp(e->info->name, name) == 0){
			return e->info;
		}
	}
	std::string s = name;
	strtolower(s);
	auto info = texdb.find(s);
	TexInfo *found = info != texdb.end() ? info->second : nil;
	e->hash = h;
	e->epoch = texdbEpoch;
	e->info = found;
	e->missName[0] = '\0';
	if(found == nil){
		size_t len = strlen(name);
		if(len > 0 && len < sizeof(e->missName))
			memcpy(e->missName, name, len + 1);
		logLookupMissOnce(name);
	}
	return found;
}

// Ped-relevant miss receipt. "Ped-relevant" is decided from the TXD being
// looked up, not from the shape of the texture name: data/peds.ide is the
// game's own table of ped models and their TXDs, and every player.img TXD is
// named "player*". The name list and the receipt log are fixed storage, so a
// miss storm costs neither allocator work nor unbounded memory; each texture
// name is reported at most once.
enum { MAX_PED_TXDS = 512, PED_TXD_LEN = 32,
       MAX_PED_MISS_REPORTS = 64, PED_MISS_KEY_LEN = 64 };
static char pedTxds[MAX_PED_TXDS][PED_TXD_LEN];
static int pedTxdCount;
static bool pedTxdListLoaded;
static char pedMissKeys[MAX_PED_MISS_REPORTS][PED_MISS_KEY_LEN];
static int pedMissCount;
static bool pedMissLogFull;

void
loadPedTxdNames(void)
{
	char buf[256];
	FILE *f;
	char *path;
	bool inPeds = false;

	if(pedTxdListLoaded)
		return;
	pedTxdListLoaded = true;
	path = getpath("data\\peds.ide");
	if(path == nil)
		return;
	f = fopen(path, "r");
	if(f == nil)
		return;
	while(fgets(buf, sizeof(buf), f) && pedTxdCount < MAX_PED_TXDS){
		char *p = buf, *txd, *end;
		int len, i;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == '\0' || *p == '\n' || *p == '\r' || *p == '#' || *p == ';')
			continue;
		if(strncmp(p, "peds", 4) == 0){
			inPeds = true;
			continue;
		}
		if(strncmp(p, "end", 3) == 0){
			inPeds = false;
			continue;
		}
		if(!inPeds || *p < '0' || *p > '9')
			continue;
		// "id, model, txd, ..." - the TXD is the third field.
		txd = strchr(p, ',');
		if(txd == nil)
			continue;
		txd = strchr(txd+1, ',');
		if(txd == nil)
			continue;
		txd++;
		while(*txd == ' ' || *txd == '\t')
			txd++;
		end = txd;
		while(*end && *end != ',' && *end != ' ' && *end != '\t' && *end != '\r' && *end != '\n')
			end++;
		len = end - txd;
		if(len <= 0 || len >= PED_TXD_LEN)
			continue;
		for(i = 0; i < len; i++)
			pedTxds[pedTxdCount][i] = tolower((unsigned char)txd[i]);
		pedTxds[pedTxdCount][len] = '\0';
		pedTxdCount++;
	}
	fclose(f);
	dbglog("texdb: ped TXD list: %d names from peds.ide", pedTxdCount);
}

static bool
isPedRelevantTxd(const char *txd)
{
	if(txd == nil || txd[0] == '\0')
		return false;
	// player.img dictionaries: player, player_torso, player_face, ...
	if(_strnicmp(txd, "player", 6) == 0)
		return true;
	for(int i = 0; i < pedTxdCount; i++)
		if(_stricmp(pedTxds[i], txd) == 0)
			return true;
	return false;
}

static void
logPedTexMissOnce(const char *txd, const char *name)
{
	int i;

	if(name == nil)
		name = "?";
	for(i = 0; i < pedMissCount; i++)
		if(strcmp(pedMissKeys[i], name) == 0)
			return;
	if(pedMissCount >= MAX_PED_MISS_REPORTS){
		if(!pedMissLogFull){
			pedMissLogFull = true;
			dbglog("texdb: ped miss log full (%d entries), further receipts suppressed", MAX_PED_MISS_REPORTS);
		}
		return;
	}
	strncpy(pedMissKeys[pedMissCount], name, PED_MISS_KEY_LEN-1);
	pedMissKeys[pedMissCount][PED_MISS_KEY_LEN-1] = '\0';
	pedMissCount++;
	dbglog("texdb: ped texture '%s' from TXD '%s' has no TexInfo entry (default info)", name, txd ? txd : "?");
}

static TexInfo*
fakeTexInfo(void)
{
	// Shared default for textures without an attached TexInfo. detailnum must
	// never leak a garbage index into the detail path: it is the key into
	// detailTextures[] and a stale value would bind the wrong map (or a NULL
	// one, sampled as black). Nothing writes these fields today; zero them on
	// every hand-out so a future writer cannot poison the default.
	faketexinfo.detailnum = 0;
	faketexinfo.detail = nil;
	return &faketexinfo;
}

TexInfo*
RwTextureGetTexDBInfo(RwTexture *tex)
{
	// texdbOffset <= 0 means the texture plugin is not attached (yet, or it
	// failed): RWPLUGINOFFSET(..., 0) would read the RwTexture header. After
	// shutdownTexDB the slot may point at a deleted TexInfo: hand out the
	// default instead of dereferencing it.
	if(tex == nil || texdbOffset <= 0 || !texdbAlive)
		return fakeTexInfo();
	TexInfo **plg = RWPLUGINOFFSET(TexInfo*, tex, texdbOffset);
	if(*plg)
		return stochasticViewRefresh(*plg);
	else
		return fakeTexInfo();
}

// Cross-module lookup used by brdfLibrary.h: the surface class cached in
// TexInfo::surfaceType at load time, or 0 when there is nothing trustworthy
// to reuse. 0 means "run the name chain" and is also SURFACE_DEFAULT, so the
// caller's chain still produces the right answer for uncached textures.
int
TexDbGetCachedSurfaceType(RwTexture *tex, const char *texName)
{
	if(tex == nil || texName == nil || texdbOffset <= 0 || !texdbAlive)
		return 0;
	TexInfo *info = *RWPLUGINOFFSET(TexInfo*, tex, texdbOffset);
	if(info == nil || info->surfaceType == 0)
		return 0;
	// Cached from the classifier, but the field is a raw uint8: reject an
	// out-of-range value and let the caller's name chain classify normally.
	if(info->surfaceType >= NUM_SURFACE_TYPES)
		return 0;
	// The cache was filled from the TexInfo's own filename. Affiliate and
	// sibling resolution can bind a texture to a different entry's TexInfo,
	// so only trust the cache when the names agree; otherwise the caller's
	// name chain classifies the texture exactly as it did before.
	if(info->name == nil || _stricmp(info->name, texName) != 0)
		return 0;
	return info->surfaceType;
}

// Cross-module record lookup used by brdfLibrary.h (UN4 step 3): the unified
// record is the primary cache behind the classifier APIs. Same trust rules as
// TexDbGetCachedSurfaceType above, plus the record's own guards:
//   - same texdb lifetime guards (no slot dereference after shutdown),
//   - the entry must belong to the queried name (affiliate/sibling
//     resolution can bind a texture to another entry's TexInfo),
//   - the caller re-checks RF_NAME_VALID + nameHash (MaterialRecordNameValid)
//     before using any field.
// Returns NULL on every miss; the caller then runs the name chain.
const MaterialRecord *
TexDbGetMaterialRecord(RwTexture *tex, const char *texName)
{
	if(tex == nil || texName == nil || texdbOffset <= 0 || !texdbAlive)
		return nil;
	TexInfo *info = *RWPLUGINOFFSET(TexInfo*, tex, texdbOffset);
	if(info == nil || info->name == nil)
		return nil;
	if(_stricmp(info->name, texName) != 0)
		return nil;
	return &info->material;
}
static RwTexture *(*TxdStoreFindCB)(char *name);
static RwTexture*
TexDbFindCB(char *name)
{
	RwTexture *tex;

	if(TxdStoreFindCB == nil){
		// hooktexdb installed the hook without a readable original callback:
		// there is nothing to chain to. Pass the miss through as NULL.
		logMissOnce("txd find callback", name, "original callback missing");
		return nil;
	}
	tex = TxdStoreFindCB(name);
	if(tex == nil){
		// Explicit miss: the TXD store owns the texture and did not find it.
		// Keep NULL - the game's texture loader treats it as "not in any TXD"
		// (and may stream it in later); substituting gpWhiteTexture here
		// would claim every missing texture exists.
		logMissOnce("texture", name, "not in any loaded TXD");
		return nil;
	}
	// Only write the plugin slot once the texture plugin is attached: with
	// texdbOffset == 0 the write would land on the RwTexture header, and with
	// -1 (registration failed) it would land before the allocation. After
	// shutdownTexDB the slots point at deleted TexInfo: leave them alone.
	if(texdbOffset > 0 && texdbAlive){
		TexInfo *info = FindTexInfo(name);
		if(info){
			TexInfo *source = info;
			bool sourceStochastic = source->stochastic;
			// Resolve lazily: entries can be added to texdb after the link
			// pass (roadsign), so affiliateTex may still be NULL here.
			resolveAffiliateChain(info);
			if(info->affiliateTex)
				info = info->affiliateTex;
			if(info->hassibling){
				static char sibling[200];
				snprintf(sibling, sizeof(sibling), "%s_%s", name, currentTxdName);
				TexInfo *sib = FindTexInfo(sibling);
				if(sib){
					resolveAffiliateChain(sib);
					info = sib;
				}else{
					// Explicit miss: keep the base entry. The plugin slot is
					// never handed a NULL TexInfo.
					logMissOnce("sibling", sibling, "no texdb entry; using base entry");
				}
			}
			if(info->affiliateTex)
				info = info->affiliateTex;
			// Retry the detail resolution: gpWhiteTexture (the fallback) may
			// only exist after the link pass.
			resolveDetail(info);
			// The flag is the source entry's, but `info` now points at a
			// shared affiliate/sibling entry: apply the flag to this draw
			// through a private view instead of writing it into the shared
			// entry (which would leak it onto every other texture resolving
			// there).
			if(sourceStochastic && info != source && !info->stochastic){
				TexInfo *view = stochasticViewFor(info);
				if(view)
					info = view;
			}
			*RWPLUGINOFFSET(TexInfo*, tex, texdbOffset) = info;
		}else if(isPedRelevantTxd(currentTxdName)){
			// One bounded receipt per ped texture without a TexInfo: the
			// ped path then gets faketexinfo (the default), which is the
			// silent state this receipt makes observable.
			logPedTexMissOnce(currentTxdName, name);
		}
	}
	return tex;
}


// Pure-CPU drop of the fixed caches/receipts at shutdown: the lookup cache
// holds raw TexInfo* into the texdb map that shutdownTexDB deletes, and the
// miss receipts must not suppress a fresh run's misses if the DB is ever
// reinitialised. Fixed storage: no allocator work, safe inside the detach
// __try in main.cpp.
void
releaseTexDbLookupResources(void)
{
	memset(texdbCache, 0, sizeof(texdbCache));
	memset(missKeys, 0, sizeof(missKeys));
	memset(missCatCount, 0, sizeof(missCatCount));
	memset(missCatFull, 0, sizeof(missCatFull));
	memset(lookupMissKeys, 0, sizeof(lookupMissKeys));
	lookupMissCount = 0;
	lookupMissLogFull = false;
	memset(pedMissKeys, 0, sizeof(pedMissKeys));
	pedMissCount = 0;
	pedMissLogFull = false;
}

static bool texdbFindCBPatched;

void
installTexDbFindCB(void)
{
	if(texdbFindCBPatched || texdbOffset <= 0)
		return;
	TxdStoreFindCB = *(RwTexture*(**)(char*))(0x731FD5+1);
	if(TxdStoreFindCB == nil){
		// hooktexdb: patching would route every lookup through NULL. Leave
		// the original code alone and report once instead.
		logMissOnce("txd find callback", "0x731FD5", "original callback is NULL, hook skipped");
		return;
	}
	Patch(0x731FD5+1, TexDbFindCB);
	texdbFindCBPatched = true;
}
