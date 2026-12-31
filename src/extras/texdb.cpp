#include "texdb_internal.h"

// Cross-TU lifecycle helpers added by the leak audit (declared locally so
// the shared texdb_internal.h contract stays untouched).
void forgetStochasticView(TexInfo *stale);
void releaseTexDbLookupResources(void);
void releaseTexDbParseResources(void);


// TexInfo::surfaceType is a uint8 (skygfx.h): every SurfaceType value cached
// there must fit. The enum currently stays well under 256. materialType is a
// separate uint8 that keeps its character/PARTTYPE meaning for SSS.
static_assert(NUM_SURFACE_TYPES <= 256, "TexInfo::surfaceType cannot hold a SurfaceType");

// Append-only contract (UN4 step 0): consumers pin the existing TexInfo
// layout, so the unified record must stay at the end and keep its size
// (win32 build; offsets in the report).
static_assert(sizeof(MaterialRecord) == 16, "MaterialRecord must stay 16 bytes");
static_assert(offsetof(TexInfo, surfaceType) == 26, "TexInfo layout changed before the material record");
static_assert(offsetof(TexInfo, material) == 28, "MaterialRecord must stay appended to TexInfo");



TexInfo faketexinfo;

std::map<std::string, TexInfo*> texdb;

int32 texdbOffset;


// TexInfo entries live in texdb until shutdownTexDB. The plugin slots inside
// the game's RwTextures store raw TexInfo* and those textures can outlive
// this DLL's teardown, so once the map is released the accessors must stop
// dereferencing the slots (see shutdownTexDB).
bool texdbAlive = true;

void
initTexDB(void)
{
	// Hot-reload / reinit guard: a second call would overwrite detailTxd
	// (leaking the first dictionary), rebuild detailTextures[] and re-run the
	// map merge without releasing stale entries. The DB is single-init; after
	// shutdownTexDB it must never be repopulated (texdbAlive == false).
	static bool texdbInitialized = false;
	if(texdbInitialized || !texdbAlive){
		dbglog("texdb: initTexDB skipped (already initialised=%d, alive=%d)",
		       (int)texdbInitialized, (int)texdbAlive);
		return;
	}
	// Ped TXD names for the miss receipt: from the game's own data/peds.ide,
	// independent of whether the detail TXD below loads.
	loadPedTxdNames();
	// Default info handed to textures without an attached TexInfo. Zero it
	// first so detailnum is always 0 (it indexes detailTextures[]; a garbage
	// index would bind the wrong map or a NULL one, sampled as black) and so
	// the dualPass default holds even when the TXD below is missing.
	memset(&faketexinfo, 0, sizeof(TexInfo));
	faketexinfo.dualPass = 1;
	faketexinfo.detailnum = 0;
	faketexinfo.detail = nil;

	char *path = getpath("models\\Mobile_details.txd");
	if(path == nil)
		return;
	RwStream *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, path);
	if(stream == nil){
		// HARD-KILL: missing Mobile_details.txd terminates the game (exit(0)).
		// Flagged, not changed: behavior kept as-is pending approval.
		MessageBox(nil, "Couldn't open 'models\\Mobile_details.txd'", "Error", MB_ICONERROR | MB_OK);
		exit(0);
	}
	if(RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil))
		detailTxd = RwTexDictionaryStreamRead(stream);
	RwStreamClose(stream, nil);
	if(detailTxd == nil){
		// HARD-KILL: also terminates the game (exit(0)) - flagged, not changed.
		MessageBox(nil, "Couldn't find Tex Dictionary inside 'models\\Mobile_details.txd'", "Error", MB_ICONERROR | MB_OK);
		exit(0);
	}
	// detailTxd is deliberately NOT made the current dictionary: readTxt looks
	// the detail textures up in it directly, so the global current-TXD state is
	// left untouched (it used to stay set to detailTxd for the whole game).

	readTxt();

	// for roadsign texture
	// SAFETY: raw new — ownership held by global texdb map; needs RAII refactor
	TexInfo* info = new TexInfo;
	memset(info, 0, sizeof(TexInfo));
	info->dualPass = 1;
	info->zwriteThreshold = 100;
	// texdb.txt may already define "roadsign": release that entry instead of
	// leaking it (and clear references to it) before overwriting.
	auto rs = texdb.find("roadsign");
	if(rs != texdb.end() && rs->second){
		TexInfo *old = rs->second;
		forgetAffiliateRefs(old);
		forgetStochasticView(old);
		free(old->name);
		free(old->affiliate);
		delete old;
	}
	texdb["roadsign"] = info;
	texdbBumpEpoch();
	texdbInitialized = true;
}

static void*
texdbCtor(void *object, RwInt32 offsetInObject, RwInt32)
{
	*RWPLUGINOFFSET(TexInfo*, object, offsetInObject) = nil;
	return object;
}

WRAPPER RwInt32 RwTextureRegisterPlugin(RwInt32, RwUInt32, RwPluginObjectConstructor, RwPluginObjectDestructor, RwPluginObjectCopy) { EAXJMP(0x7F3BB0); }

void installTexDbFindCB(void);

int
TexDBPluginAttach(void)
{
	// Attach is idempotent: a second registration would return a new offset
	// and leave every existing texture's plugin slot at the old offset.
	if(texdbOffset > 0)
		return 1;
	texdbOffset = RwTextureRegisterPlugin(sizeof(TexInfo*), 0xbadeaffe, texdbCtor, nil, nil);
	if(texdbOffset <= 0){
		dbglog("texdb: RwTextureRegisterPlugin failed (offset %d), texdb disabled", texdbOffset);
		texdbOffset = 0;
		return 0;
	}
	// Attach succeeded: it is now safe to install the texture lookup callback.
	installTexDbFindCB();
	return 1;
}

/* For the sibling mechanism we need the name of the current TXD.
 * Since CTxdStore doesn't know about the names (only their hashes)
 * we have to hook it and set the name together with the TXD */

enum { TXDNAME_MAX = 65500 };
static int txdslot;
char *txdnames[TXDNAME_MAX];	//[5000]; UG needs a lot
char currentTxdName[32];

static int
storeTxdName(int ret/*return address on stack*/, char *txdname)
{
	if(txdslot < 0 || txdslot >= TXDNAME_MAX){
		dbglog("texdb: txd slot %d out of bounds (0-%d), skipping name store", txdslot, TXDNAME_MAX-1);
		return txdslot;
	}
	// CLASS 4: Free existing entry before overwriting (prevents memory leak)
	if(txdnames[txdslot]) {
		free(txdnames[txdslot]);
		txdnames[txdslot] = NULL;
	}
	txdnames[txdslot] = strdup(txdname ? txdname : "");
	return txdslot;
}

static void
setCurrentTxdName(void)
{
	if(txdslot < 0 || txdslot >= TXDNAME_MAX || txdnames[txdslot] == nil){
		currentTxdName[0] = '\0';
		return;
	}
	strncpy(currentTxdName, txdnames[txdslot], sizeof(currentTxdName) - 1);
	currentTxdName[sizeof(currentTxdName) - 1] = '\0';
}

static void __declspec(naked)
addTxdSlot_hook(void)
{
	_asm{
		mov	txdslot,eax
		call	storeTxdName
		retn
	}
}

static void __declspec(naked)
setCurrentTxd_hook(void)
{
	_asm{
		mov	ecx,[esp+4]
		mov	txdslot,ecx
		mov	[esp+4],edx
		push	eax	// return value, is it even used?
		call	setCurrentTxdName
		pop	eax	// we overwrote the original code but there's another jump closeby
		push	0x7319DB
		retn
	}
}

void
hooktexdb(void)
{
	InjectHook(0x731CCB, addTxdSlot_hook, PATCH_JUMP);
	InjectHook(0x7319EB, setCurrentTxd_hook, PATCH_JUMP);

	// The texture plugin attaches later (intercepted call at 0x53D903), so
	// this is a no-op unless it is already attached; TexDBPluginAttach
	// installs the find callback once attach succeeds.
	installTexDbFindCB();
}

// Device-reset path (postfx ReleaseDefaultPoolResources ->
// chars_ReleaseDefaultPoolResources, forwarded here because texdb has no reset
// hook of its own). A Reset destroys the DEFAULT-pool D3D textures behind the
// detail rasters while the RwTexture/RwRaster headers persist, so every cached
// TexInfo::detail may name a dead resource. Drop the caches; resolveDetail
// re-resolves them from detailTextures[] on the next use.
//
// detailTextures[] itself is deliberately NOT cleared: detailTxd owns those
// textures and the array is the only detailnum -> texture index (readTxt runs
// once at init). Clearing it would lose the mapping for the rest of the
// session instead of forcing a revalidation.
void
texdb_ReleaseDefaultPoolResources(void)
{
	if(!texdbAlive)
		return;	// shutdown already released the pool and the entries
	for(auto &e : texdb)
		if(e.second)
			e.second->detail = nil;
	faketexinfo.detail = nil;
}

void
shutdownTexDB(void)
{
	// From here on the plugin slots must not be dereferenced: the TexInfo
	// they point to is deleted below and the game's textures can outlive
	// this DLL. Bumping the epoch also drops every cached lookup.
	texdbAlive = false;
	texdbBumpEpoch();
	// The stochastic views hold pointers into texdb: drop them before the
	// entries are deleted. Slots may still point at the static copies, but
	// every accessor refuses to dereference slots once texdbAlive is false.
	stochasticViewCount = 0;
	stochasticViewLogFull = false;
	// Fixed caches/receipts and the heap class-cache map: pure CPU, drop them
	// now instead of retaining stale TexInfo* / map nodes past detach.
	releaseTexDbLookupResources();
	releaseTexDbParseResources();
	// CLASS 4: Free all txdnames entries
	for(int i = 0; i < TXDNAME_MAX; i++) {
		if(txdnames[i]) {
			free(txdnames[i]);
			txdnames[i] = NULL;
		}
	}

	for (auto &entry : texdb)
	{
		if (entry.second)
		{
			if (entry.second->name)
				free(entry.second->name);
			if (entry.second->affiliate)
				free(entry.second->affiliate);
			delete entry.second;
		}
	}
	texdb.clear();

	releaseDetailResources();
}
