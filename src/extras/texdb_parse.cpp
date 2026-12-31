#include "texdb_internal.h"

// Cross-TU lifecycle helper added by the leak audit (texdb_detail.cpp).
void forgetStochasticView(TexInfo *stale);


// Classification receipt: surfaceType is derived once per name at load, and
// materialType comes from its own token. Report the first classification of
// each name exactly once so the split is observable in the log. Same
// fixed-storage rationale as the miss log above: no allocator work, no static
// destructor at DLL unload.
enum { MAX_CLASSIFY_REPORTS = 256, CLASSIFY_KEY_LEN = 64 };
static char classifyKeys[MAX_CLASSIFY_REPORTS][CLASSIFY_KEY_LEN];
static int classifyKeyCount;
static bool classifyLogFull;

// Returns true when a receipt was actually emitted, so the [MatRec] receipt
// can be paired with it (same name, same skip rule, same budget rationale).
static bool
logClassifyOnce(const char *name, int surfaceType, int materialType)
{
	int i;
	const char *matName;

	if(name == nil)
		name = "?";
	// Both classes unset: there is no split to observe for this name, and
	// spending the bounded receipt budget on it would hide the interesting
	// ones (most shipped texdb names classify as Default).
	if(surfaceType == SURFACE_DEFAULT && materialType == MATTYPE_NONE)
		return false;
	for(i = 0; i < classifyKeyCount; i++)
		if(strcmp(classifyKeys[i], name) == 0)
			return false;
	if(classifyKeyCount >= MAX_CLASSIFY_REPORTS){
		if(!classifyLogFull){
			classifyLogFull = true;
			dbglog("texdb: classify log full (%d entries), further receipts suppressed", MAX_CLASSIFY_REPORTS);
		}
		return false;
	}
	strncpy(classifyKeys[classifyKeyCount], name, CLASSIFY_KEY_LEN-1);
	classifyKeys[classifyKeyCount][CLASSIFY_KEY_LEN-1] = '\0';
	classifyKeyCount++;
	switch(materialType){
	case MATTYPE_SKIN: matName = "skin"; break;
	case MATTYPE_CLOTH: matName = "cloth"; break;
	case MATTYPE_VEGETATION: matName = "vegetation"; break;
	default: matName = materialType ? "?" : "none"; break;
	}
	// GetBRDF bounds-checks, so a corrupt cached value still prints a class.
	dbglog("texdb: classify '%s' surfaceType=%d (%s) materialType=%d (%s)",
	       name, surfaceType, GetBRDF(surfaceType)->name, materialType, matName);
	return true;
}

// Clamp a parsed value to the range of the uint8 TexInfo field it is stored in.
static int
clampU8(int v)
{
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

void
strtolower(std::string &s)
{
	int i, len;
	len = s.size();
	for(i = 0; i < len; i++)
		s[i] = tolower((unsigned char)s[i]);
}

// ============================================================
// Persisted classification cache
// ------------------------------------------------------------
// The name -> class verdict is pure string work over the ordered rule table
// (brdfLibrary.h): deterministic for a given rule set, and the shipped
// texdb.txt does not change between launches. The classification pass at
// load is a large part of the launch delay, so persist the verdicts in a
// small side file next to skygfx.ini and replay them on the next launch.
//
// Correctness (a cache may never change a verdict):
//   - The file header carries TEXDB_CLASSIFY_VERSION. Any mismatch (rules
//     changed) discards the WHOLE file: no verdict survives a rule change.
//   - Entries are keyed by the EXACT lowercased name (not a hash), so a hash
//     collision can never hand one name another name's class. A hit replays
//     exactly what the classifier produced for that name.
//   - Both stored classes are range-checked against NUM_SURFACE_TYPES on
//     load; a corrupt or truncated file is discarded as a whole.
// Bump TEXDB_CLASSIFY_VERSION whenever g_brdfNameRules or
// GameplayClassFromVisual changes.
// ============================================================
enum {
	TEXDB_CLASSIFY_VERSION = 1,
	TEXDB_CACHE_MAGIC = 0x42445854,	// 'TXDB'
	TEXDB_CACHE_NAME_LEN = 200,	// same bound as readTxt's line buffer
	TEXDB_CACHE_MAX_ENTRIES = 1 << 20,
};

struct TexdbCacheHeader {
	uint32 magic;
	uint32 version;
	uint32 count;
};

struct TexdbClassCache {
	std::map<std::string, uint16> classes;	// name -> visual | gameplay<<8
	int hits;
	int misses;
};
static TexdbClassCache classCache;

static void
classifyCachePath(char *buf, size_t size)
{
	extern char asipath[MAX_PATH];
	snprintf(buf, size, "%sskygfx_texdb_cache.bin", asipath);
}

// Read the cache file into classCache. Any error leaves it empty: a partial
// cache is never mixed with freshly classified entries.
static void
loadClassCache(void)
{
	char path[MAX_PATH];
	TexdbCacheHeader hdr;
	FILE *f;
	uint32 i;

	// Never mix entries from an earlier call with the file being loaded:
	// any error below must leave the cache empty.
	classCache.classes.clear();
	classCache.hits = classCache.misses = 0;
	classifyCachePath(path, sizeof(path));
	f = fopen(path, "rb");
	if(f == nil)
		return;
	if(fread(&hdr, sizeof(hdr), 1, f) != 1 ||
	   hdr.magic != TEXDB_CACHE_MAGIC ||
	   hdr.version != TEXDB_CLASSIFY_VERSION ||
	   hdr.count > TEXDB_CACHE_MAX_ENTRIES){
		fclose(f);
		return;
	}
	for(i = 0; i < hdr.count; i++){
		uint16 len;
		char name[TEXDB_CACHE_NAME_LEN+1];
		uint8 visual, gameplay;

		if(fread(&len, sizeof(len), 1, f) != 1 ||
		   len == 0 || len > TEXDB_CACHE_NAME_LEN ||
		   fread(name, 1, len, f) != len ||
		   fread(&visual, 1, 1, f) != 1 ||
		   fread(&gameplay, 1, 1, f) != 1 ||
		   visual >= NUM_SURFACE_TYPES || gameplay >= NUM_SURFACE_TYPES)
			break;
		name[len] = '\0';
		classCache.classes[name] = (uint16)(visual | (gameplay << 8));
	}
	// A short read or trailing garbage means the file is not the one we
	// wrote: discard it entirely rather than trust a prefix.
	if(i != hdr.count || fgetc(f) != EOF)
		classCache.classes.clear();
	fclose(f);
}

// Rewrite the cache from the final texdb entries (post merge, post link):
// what lands on disk is exactly what the current classifier produced for the
// names this install uses, so stale names age out too. Atomic: the payload
// goes to <file>.tmp and is renamed over the old file only after a clean
// close.
static void
saveClassCache(void)
{
	char path[MAX_PATH], tmp[MAX_PATH];
	TexdbCacheHeader hdr;
	FILE *f;
	bool ok = true;

	classifyCachePath(path, sizeof(path));
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	f = fopen(tmp, "wb");
	if(f == nil)
		return;
	hdr.magic = TEXDB_CACHE_MAGIC;
	hdr.version = TEXDB_CLASSIFY_VERSION;
	hdr.count = (uint32)texdb.size();
	ok = fwrite(&hdr, sizeof(hdr), 1, f) == 1;
	for(auto const &e : texdb){
		uint16 len;
		uint8 visual, gameplay;
		size_t nameLen;

		if(!ok)
			break;
		if(e.second == nil){
			ok = false;
			break;
		}
		nameLen = e.first.size();
		// Check the size_t before the uint16 cast: a cast first could wrap
		// a >65535 name into a short length and write a truncated key.
		if(nameLen == 0 || nameLen > TEXDB_CACHE_NAME_LEN){
			ok = false;
			break;
		}
		len = (uint16)nameLen;
		visual = e.second->material.materialClass;
		gameplay = e.second->material.surfaceType;
		if(fwrite(&len, sizeof(len), 1, f) != 1 ||
		   fwrite(e.first.c_str(), 1, len, f) != len ||
		   fwrite(&visual, 1, 1, f) != 1 ||
		   fwrite(&gameplay, 1, 1, f) != 1)
			ok = false;
	}
	if(fclose(f) != 0)
		ok = false;
	if(!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
		DeleteFileA(tmp);
}

// Both name-derived classes in one call: a hit replays the stored verdict, a
// miss runs the ordered table once and derives gameplay from it
// (ClassifyGameplaySurface IS GameplayClassFromVisual(ClassifyVisualSurface)).
// Misses are stored in memory too, so a duplicate name later in the file hits.
static void
classifyName(const char *name, int *visual, int *gameplay)
{
	std::string key = name ? name : "";
	strtolower(key);
	auto it = classCache.classes.find(key);
	if(it != classCache.classes.end()){
		classCache.hits++;
		*visual = it->second & 0xFF;
		*gameplay = it->second >> 8;
		return;
	}
	classCache.misses++;
	// Classify the same non-null key that is stored, so a NULL name still
	// gets a defined verdict and cannot diverge from the cached key.
	*visual = ClassifyVisualSurface(key.c_str());
	*gameplay = GameplayClassFromVisual(*visual);
	classCache.classes[key] = (uint16)(*visual | (*gameplay << 8));
}

static int
classifyVisual(const char *name)
{
	int visual, gameplay;
	classifyName(name, &visual, &gameplay);
	return visual;
}

// ============================================================
// Unified material record (UN4 migration step 0)
// ------------------------------------------------------------
// Fill the name-derived fields of TexInfo::material once per final entry,
// after the duplicate merge in readTxt. Pure string work: no RwTexture /
// raster exists at this point, so no texture is locked and the measured
// fields stay empty:
//   alphaClass = 0 (TAC_UNKNOWN), alphaStamp = 0
//   partClass  = 0 (MATTYPE_NONE: no producer data yet)
// and the bookkeeping says exactly that:
//   source     = RS_NAME_BRDF      (the shared ordered name table)
//   confidence = MATREC_CONF_NAME_STRONG (class+surface STRONG,
//                alpha+part NONE - 2 bits per field, see skygfx.h)
//   flags      = RF_NAME_VALID
// ============================================================
static void
fillMaterialRecord(TexInfo *info)
{
	MaterialRecord *rec;
	int visual, gameplay;

	if(info == nil || info->name == nil)
		return;
	rec = &info->material;
	classifyName(info->name, &visual, &gameplay);
	rec->materialClass = (uint8)visual;
	rec->surfaceType = (uint8)gameplay;
	rec->alphaClass = 0;	// TAC_UNKNOWN: no raster lock at load
	rec->partClass = 0;	// MATTYPE_NONE: no producer data
	rec->source = RS_NAME_BRDF;
	rec->confidence = (uint8)MATREC_CONF_NAME_STRONG;
	rec->flags = RF_NAME_VALID;
	rec->nameHash = texdbNameHash(info->name);
	rec->alphaStamp = 0;
}

// [MatRec] receipt: throttled to the first MAX_MATREC_REPORTS emitted lines
// (fixed counter, no allocator work, no static destructor). It is called only
// when the classify receipt above emitted for the same name, so old and new
// verdicts can be diffed line by line from one log.
enum { MAX_MATREC_REPORTS = 8 };
static int matRecReportCount;

// Pure-CPU drop of the heap-held classification cache and the classify
// receipts at shutdown: classCache.classes otherwise stays allocated until
// CRT static destruction after detach (and would keep stale verdicts for a
// fresh initTexDB). Receipt caps stay as-is while the DB is live.
void
releaseTexDbParseResources(void)
{
	classCache.classes.clear();
	classCache.hits = classCache.misses = 0;
	memset(classifyKeys, 0, sizeof(classifyKeys));
	classifyKeyCount = 0;
	classifyLogFull = false;
	matRecReportCount = 0;
}

static void
logMaterialRecordOnce(const char *name, const MaterialRecord &rec)
{
	if(matRecReportCount >= MAX_MATREC_REPORTS)
		return;
	matRecReportCount++;
	// GetBRDF bounds-checks, so a corrupt value still prints a class.
	dbglog("[MatRec] '%s' class=%d (%s) surface=%d (%s) alpha=%d src=0x%02x conf=0x%02x",
	       name ? name : "?", rec.materialClass, GetBRDF(rec.materialClass)->name,
	       rec.surfaceType, GetBRDF(rec.surfaceType)->name,
	       rec.alphaClass, rec.source, rec.confidence);
}

void
readTxt(void)
{
	char buf[200], *start, *end, *p;
	TexInfo *info;
	double parseStart = perfNow();	// QPC ms: whole readTxt
	double classifyStart, classifyMs;

	char *path = getpath("models\\texdb.txt");
	if(path == nil)
		return;
	FILE *f = fopen(path, "r");
	if(f == nil){
		dbglog("texdb: couldn't open '%s'", path);
		return;
	}

	// Replay last launch's verdicts before the token walk classifies anything.
	loadClassCache();

	while(fgets(buf, sizeof(buf), f)){
		size_t linelen;
		char *lineStart;
		int c;
		char *filename = nil;
		char *affiliate = nil;
		int isdetail = 0;
		int hasdetail = 0;
		int detailtile = 80;
		int hassibling = 0;
		int stochastic = 0;
		int dualPass = 1;
		int dualPassSet = 0;
		int zwriteThreshold = 0;
		int materialType = 0;

		// fgets truncates lines longer than the buffer: drain the rest of the
		// line and skip it instead of parsing a partial line. A line that
		// filled the buffer exactly is complete when the next read is EOF (no
		// trailing newline) or the newline terminator itself.
		if(strchr(buf, '\n') == nil){
			bool overflow = false;
			c = fgetc(f);
			if(c != EOF && c != '\n'){
				overflow = true;
				while((c = fgetc(f)) != EOF && c != '\n')
					;
			}
			if(overflow){
				static bool warnedLongLine = false;
				if(!warnedLongLine){
					dbglog("texdb: line longer than %d chars, skipping", (int)sizeof(buf)-1);
					warnedLongLine = true;
				}
				continue;
			}
		}
		// Strip trailing newline / CR so the last token is not polluted.
		linelen = strlen(buf);
		while(linelen > 0 && (buf[linelen-1] == '\n' || buf[linelen-1] == '\r'))
			buf[--linelen] = '\0';
		// Comments.
		lineStart = buf;
		while(*lineStart == ' ' || *lineStart == '\t')
			lineStart++;
		if(*lineStart == '#' || *lineStart == ';')
			continue;

		// Token walk. start advances in the for-update, so the empty-token
		// skip below and the normal path share one advance rule.
		for(start = end = buf; end; start = end ? end+1 : nil){
			if(start[0] == '"'){
				end = strchr(++start, '\"');
				if(end == nil){
					dbglog("texdb: malformed line (unclosed quote), skipping");
					goto nextline;
				}
				p = end;
				end = strchr(end, ' ');
				*p = '\0';
			}else
				end = strchr(start, ' ');
			if(end)
				*end = '\0';

			// Skip empty tokens (double spaces, empty quotes) and never let a
			// later token overwrite the filename.
			if(start[0] == '\0')
				continue;

			if(strchr(start, '=') == nil){
				if(filename == nil)
					filename = start;
			}
			else if(strncmp(start, "cat=", 4) == 0)
				goto nextline;
			else if(strncmp(start, "isdetail=", 9) == 0)
				isdetail = atoi(start+9);
			else if(strncmp(start, "hasdetail=", 10) == 0){
				hasdetail = atoi(start+10);
				if(hasdetail < 0 || hasdetail >= NUM_DETAIL_TEXTURES){
					static bool warnedHasdetail = false;
					if(!warnedHasdetail){
						dbglog("texdb: hasdetail=%d out of bounds (1-%d), ignoring", hasdetail, NUM_DETAIL_TEXTURES-1);
						warnedHasdetail = true;
					}
					hasdetail = 0;
				}
			}
			else if(strncmp(start, "detailtile=", 11) == 0)
				detailtile = clampU8(atoi(start+11));
			else if(strncmp(start, "hassibling=", 11) == 0)
				hassibling = atoi(start+11) != 0;
			else if(strncmp(start, "affiliate=", 10) == 0)
				affiliate = start+10;
			else if(strncmp(start, "stochastic=", 11) == 0)
				stochastic = atoi(start+11);
			else if(strncmp(start, "dualPass=", 9) == 0){
				dualPass = atoi(start+9);
				dualPassSet = 1;
			}
			else if (strncmp(start, "zwriteThreshold=", 16) == 0)
				zwriteThreshold = clampU8(atoi(start + 16));
			// MaterialType is the character/SSS class (MATTYPE_*), read by
			// chars.cpp. It is NOT the BRDF surface class: that one lives in
			// surfaceType and is derived from the name chain below. This
			// parser is the only producer materialType ever had; losing it
			// left chars with a permanently zero field.
			else if (strncmp(start, "materialType=", 13) == 0){
				if(strncmp(start+13, "vegetation", 10) == 0)
					materialType = MATTYPE_VEGETATION;
				else if(strncmp(start+13, "skin", 4) == 0)
					materialType = MATTYPE_SKIN;
				else if(strncmp(start+13, "cloth", 5) == 0)
					materialType = MATTYPE_CLOTH;
				else
					materialType = clampU8(atoi(start+13));
			}
		}
		if(filename){
			if(isdetail > 0 && isdetail < NUM_DETAIL_TEXTURES){
				// detailTxd owns the detail textures: never destroy one here.
				// Destroying it left a dangling entry in the dictionary and a
				// double free when detailTxd was destroyed at shutdown.
				// Misses are reported (once per name) inside findDetailTexture,
				// which also returns the neutral white fallback.
				detailTextures[isdetail] = findDetailTexture(filename);
			}else if(isdetail != 0){
				dbglog("texdb: isdetail=%d out of bounds (1-%d), skipping detail", isdetail, NUM_DETAIL_TEXTURES-1);
			}
			// isdetail lines may still carry metadata: only the detail write is
			// skipped, the TexInfo below is kept.
			// dualPass=/zwriteThreshold= alone are metadata too: without this
			// the line was dropped and the texture kept the defaults.
			// materialType= alone is metadata too, and every entry created
			// here gets a surfaceType from the name chain, so a line that
			// carries either class keeps its entry.
			if(hasdetail || hassibling || affiliate || stochastic || dualPassSet || zwriteThreshold > 0 || materialType){
				std::string s = filename;
				strtolower(s);
				// Classify once at load and cache the enum (not a string) in
				// TexInfo::surfaceType: this is the same chain
				// GetSurfaceTypeFromMaterial would run for every material of
				// every mesh. 0 (SURFACE_DEFAULT) stays "unset" so the draw-time
				// path falls back to the name chain and yields the same result.
				// classifyVisual consults the persisted cache first.
				int surfaceType = classifyVisual(filename);
				// SAFETY: raw new — ownership held by global texdb map; needs RAII refactor
				info = new TexInfo;
				memset(info, 0, sizeof(TexInfo));

				info->name = strdup(filename);
				info->surfaceType = (uint8)surfaceType;
				if(materialType)
					info->materialType = (uint8)materialType;
				if(affiliate)
					info->affiliate = strdup(affiliate);
				if(hasdetail){
					info->detailnum = hasdetail;
					info->detailtile = detailtile;
				}
				if(hassibling)
					info->hassibling = 1;
				if (stochastic)
					info->stochastic = 1;
				if (dualPass)
					info->dualPass = dualPass;
				if (zwriteThreshold > 0)
					info->zwriteThreshold = zwriteThreshold;

				// A later line for the same name must not drop metadata set by
				// an earlier one (the shipped texdb has hundreds of duplicate
				// names), and the old entry must be freed instead of leaked.
				auto dup = texdb.find(s);
				if(dup != texdb.end() && dup->second){
					TexInfo *old = dup->second;
					if(info->detailnum == 0){
						info->detailnum = old->detailnum;
						info->detailtile = old->detailtile;
					}
					if(!info->hassibling)
						info->hassibling = old->hassibling;
					if(!info->stochastic)
						info->stochastic = old->stochastic;
					if(!dualPassSet)
						info->dualPass = old->dualPass;
					if(info->zwriteThreshold == 0)
						info->zwriteThreshold = old->zwriteThreshold;
					if(info->surfaceType == 0)
						info->surfaceType = old->surfaceType;
					if(info->materialType == 0)
						info->materialType = old->materialType;
					if(info->affiliate == nil && old->affiliate)
						info->affiliate = strdup(old->affiliate);
					// Drop any lazy affiliate references before the entry
					// leaves the map, so no affiliateTex can dangle, and
					// clear any stochastic view anchored on it.
					forgetAffiliateRefs(old);
					forgetStochasticView(old);
					free(old->name);
					free(old->affiliate);
					delete old;
				}
				texdb[s] = info;
				texdbBumpEpoch();
			}
		}
	nextline:;
	}

	// Link up stuff
	classifyStart = perfNow();	// QPC ms: classification + link pass
	for(auto const &e : texdb){
		info = e.second;
		if(info == nil)
			continue;
		resolveAffiliateChain(info);
		resolveDetail(info);
		// UN4 step 0: fill the unified record from the final entry (after
		// the duplicate merge) and pair its receipt with the classify one.
		fillMaterialRecord(info);
		// After the duplicate merge, so the receipt shows the effective
		// surfaceType AND materialType for the name, not just the last line's.
		if(logClassifyOnce(e.first.c_str(), info->surfaceType, info->materialType))
			logMaterialRecordOnce(e.first.c_str(), info->material);
	}
	classifyMs = perfNow() - classifyStart;

	// Persist before the receipt so parse_ms covers the whole pass, I/O too.
	saveClassCache();
	dbglog("[TexdbTime] entries=%d classify_ms=%.1f parse_ms=%.1f",
	       (int)texdb.size(), classifyMs, perfNow() - parseStart);
	dbglog("texdb: classify cache: %d entries, %d hits, %d misses",
	       (int)classCache.classes.size(), classCache.hits, classCache.misses);

	fclose(f);
}
