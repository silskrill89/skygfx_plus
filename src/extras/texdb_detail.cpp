#include "texdb_internal.h"

RwTexture *detailTextures[NUM_DETAIL_TEXTURES];
RwTexDictionary *detailTxd;

// detailTxd owns every texture in detailTextures[] (and therefore every
// TexInfo::detail). After it is destroyed at shutdown the pool must not hand
// out its textures any more: a stale RwTexture* would be a use-after-free in
// the shader bind path. findDetailTexture/resolveDetail check this flag.
static bool detailPoolAlive = true;

// RW 3.6 functions baked into the game exe (GTA SA 1.0 US). rwcore.h declares
// these with C++ linkage, so call them through explicit function pointers.
// NOTE: RwTexDictionaryDestroy (0x7F36A0) is deliberately NOT called anywhere
// in skygfx: the only place detailTxd was ever destroyed is the detach path,
// where the game has already torn down RenderWare (see releaseDetailResources).
typedef RwTexture *(__cdecl *RwTexDictionaryFindNamedTexture_t)(RwTexDictionary *, const char *);

// Sampleable-white helper. gpWhiteTexture is a game-owned global: it can be
// NULL during early init and can be rasterless (its raster destroyed by a TXD
// reload or device reset) later. A rasterless white resolves to a NULL D3D
// texture, so handing it out as a "neutral map" makes consumers believe they
// have a detail texture while the bind path gets NULL (sampled as black).
// Callers that can take NULL guard it; everything else gets nil.
static RwTexture*
sampleableWhite(void)
{
	return (gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : nil;
}

// The detail textures are owned by detailTxd, so they are looked up in it
// directly instead of through RwTextureRead (which needs detailTxd to be the
// current dictionary and would leave it current afterwards).
RwTexture*
findDetailTexture(const char *name)
{
	RwTexture *tex = nil;

	if(name == nil || !detailPoolAlive)
		return nil;
	if(detailTxd)
		tex = ((RwTexDictionaryFindNamedTexture_t)0x7F39F0)(detailTxd, name);
	if(tex)
		return tex;
	// Explicit miss: the detail shaders sample the detail map, so a NULL here
	// reads as black. Hand back the neutral white map instead (white leaves
	// the diffuse unchanged). gpWhiteTexture is a game global that may not
	// exist yet during early init: keep NULL then, and the consumers
	// (buildingPipe_selectPS / buildingPipe_terrainSplatPS) guard it.
	logMissOnce("detail texture", name, detailTxd ? "not in Mobile_details.txd" : "detailTxd not loaded");
	return sampleableWhite();
}

// Affiliates are resolved lazily: texdb keeps growing after the initial link
// pass (the roadsign entry is added later by initTexDB), so a one-shot
// resolution leaves affiliateTex NULL forever when the target was not known at
// that point. The depth bound keeps a cyclic affiliate chain from looping.
void
resolveAffiliateChain(TexInfo *info)
{
	int depth = 0;
	while(info && info->affiliate && depth < 8){
		if(info->affiliateTex == nil){
			TexInfo *target = FindTexInfo(info->affiliate);
			if(target == nil){
				// Explicit miss: the chain stops here. affiliateTex stays
				// NULL - there is no neutral TexInfo to substitute - and
				// every consumer guards it (TexDbFindCB checks affiliateTex
				// before following it, so the base entry is kept).
				logMissOnce("affiliate", info->affiliate, "no texdb entry; chain stops");
				break;
			}
			if(target == info){
				logMissOnce("affiliate cycle", info->affiliate, "target is the entry itself; chain stops");
				break;
			}
			info->affiliateTex = target;
		}
		info = info->affiliateTex;
		depth++;
	}
	if(info && info->affiliate && depth >= 8)
		logMissOnce("affiliate depth", info->affiliate, "chain longer than 8 or cyclic; chain stops");
}

// Drop references to a TexInfo that is about to be freed, so the lazy
// affiliate resolution never follows a dangling pointer.
void
forgetAffiliateRefs(TexInfo *stale)
{
	if(stale == nil)
		return;
	for(auto &e : texdb)
		if(e.second && e.second->affiliateTex == stale)
			e.second->affiliateTex = nil;
}

// Resolve TexInfo::detail from the isdetail pool. Called from the link pass
// and again lazily from TexDbFindCB because gpWhiteTexture (the fallback) can
// appear after the link pass. A NULL detail map is sampled as black by the
// detail shaders, so the miss is made explicit and neutralised.
// A detail pointer is only handed out while the texture it names is still in
// the pool. A pointer from an older pool state (an isdetail line replaced the
// map for this index) or from a destroyed dictionary is re-resolved, never
// returned.
static bool
detailTextureLive(RwTexture *tex)
{
	if(tex == nil)
		return true;	// NULL is guarded by consumers
	if(tex == gpWhiteTexture)
		return gpWhiteTexture->raster != nil;	// rasterless white is not a detail
	if(!detailPoolAlive)
		return false;
	for(int i = 0; i < NUM_DETAIL_TEXTURES; i++)
		if(detailTextures[i] == tex)
			return true;
	return false;
}

void
resolveDetail(TexInfo *info)
{
	if(info == nil || info->detailnum == 0)
		return;
	if(!detailPoolAlive){
		// detailTxd was destroyed at shutdown: never hand out its textures.
		info->detail = nil;
		return;
	}
	if(info->detail != nil && detailTextureLive(info->detail))
		return;
	if(info->detailnum >= NUM_DETAIL_TEXTURES){
		dbglog("texdb: detailnum=%d out of bounds (1-%d) for '%s', ignoring",
		       info->detailnum, NUM_DETAIL_TEXTURES-1, info->name ? info->name : "?");
		info->detailnum = 0;
		// detailnum is now 0: drop any stale pointer from an older pool state
		// instead of leaving it in place for consumers to bind.
		info->detail = nil;
		return;
	}
	info->detail = detailTextures[info->detailnum];
	if(info->detail == nil || !detailTextureLive(info->detail)){
		// hasdetail=N without an isdetail=N line, gpWhiteTexture did not
		// exist yet when the pool was built, or the white fallback lost its
		// raster: none of these is a usable detail map.
		logMissOnce("detail pool", info->name, "no detail texture for detailnum");
		info->detail = sampleableWhite();
	}
}

// Per-texture stochastic flag without cross-contamination. TexDbFindCB may
// resolve a texture to an affiliate/sibling entry, and that entry is shared by
// every texture resolving there. The stochastic flag belongs to the texture
// that was looked up (the source entry), so it must never be written into the
// shared entry: that would leak it onto all the others. The plugin slot is the
// only per-texture storage, so it points at a private copy of the resolved
// entry with the flag applied. The copy is refreshed on every read, so a later
// lazy detail resolution is never seen stale. Fixed storage on purpose: one
// copy per distinct resolved entry, no allocator work, no static destructor.
enum { MAX_STOCHASTIC_VIEWS = 64 };
struct StochasticView {
	TexInfo *base;
	TexInfo copy;
};
static StochasticView stochasticViews[MAX_STOCHASTIC_VIEWS];
int stochasticViewCount;
bool stochasticViewLogFull;

// The stochastic view table holds a raw base pointer into texdb. A duplicate
// entry replacement (readTxt merge) or the roadsign overwrite in initTexDB
// frees that TexInfo, so any view anchored on it must stop dereferencing it
// and must not keep copies of its soon-to-be-freed name/affiliate strings.
// The static copy itself is kept (some game textures may still hold a slot
// pointing at it): base is cleared and the borrowed pointers are nil'd so the
// copy stays a valid, self-contained placeholder.
void
forgetStochasticView(TexInfo *stale)
{
	if(stale == nil)
		return;
	for(int i = 0; i < stochasticViewCount; i++){
		if(stochasticViews[i].base == stale){
			stochasticViews[i].base = nil;
			stochasticViews[i].copy.name = nil;
			stochasticViews[i].copy.affiliate = nil;
			stochasticViews[i].copy.affiliateTex = nil;
			stochasticViews[i].copy.detail = nil;
		}
	}
}

TexInfo*
stochasticViewFor(TexInfo *base)
{
	int i;
	if(base == nil)
		return nil;
	for(i = 0; i < stochasticViewCount; i++)
		if(stochasticViews[i].base == base){
			// Refresh the existing copy so a changed base (lazy detail
			// resolution, reset cache drop) is never handed out stale.
			stochasticViews[i].copy = *base;
			stochasticViews[i].copy.stochastic = true;
			return &stochasticViews[i].copy;
		}
	if(stochasticViewCount >= MAX_STOCHASTIC_VIEWS){
		if(!stochasticViewLogFull){
			stochasticViewLogFull = true;
			dbglog("texdb: stochastic view table full (%d), flag not applied to '%s'",
			       MAX_STOCHASTIC_VIEWS, base->name ? base->name : "?");
		}
		return nil;
	}
	stochasticViews[stochasticViewCount].base = base;
	stochasticViews[stochasticViewCount].copy = *base;
	stochasticViews[stochasticViewCount].copy.stochastic = true;
	stochasticViewCount++;
	return &stochasticViews[stochasticViewCount-1].copy;
}

// Hand out the draw-time view: a private copy of the resolved entry with the
// per-texture stochastic flag applied. Anything this table does not own is
// returned unchanged.
TexInfo*
stochasticViewRefresh(TexInfo *info)
{
	int i;
	uintptr_t p = (uintptr_t)info;
	if(p < (uintptr_t)stochasticViews || p >= (uintptr_t)(stochasticViews + stochasticViewCount))
		return info;	// hot path: not one of our copies, no scan
	for(i = 0; i < stochasticViewCount; i++){
		if(&stochasticViews[i].copy == info){
			// Base entry was freed by a duplicate/roadsign replacement: the
			// copy's borrowed pointers were cleared by forgetStochasticView,
			// so hand back the static copy itself instead of dereferencing a
			// dangling base.
			if(stochasticViews[i].base == nil)
				return &stochasticViews[i].copy;
			stochasticViews[i].copy = *stochasticViews[i].base;
			stochasticViews[i].copy.stochastic = true;
			return &stochasticViews[i].copy;
		}
	}
	return info;
}

void
releaseDetailResources(void)
{
	// Runs ONLY at DLL_PROCESS_DETACH (shutdownTexDB <- DllMain), where the
	// game has already torn down RenderWare: a game-exe Rw* call here is an
	// access violation (RwTexDictionaryDestroy(detailTxd) faulted at 0x7F36C2,
	// see docs/reports/shutdown-av-7f36c2.md). Policy is therefore the same
	// as the other detach paths: no RW/D3D9 calls, pure-CPU state drop, and
	// detailTxd is intentionally leaked to the OS (process is exiting).
	if(detailTxd)
		dbglog("[TexdbDetail] shutdown skip destroy (RW torn down) detailTxd=%p", detailTxd);
	__try {
		// Mark the pool dead BEFORE dropping the pointers: from here on
		// resolveDetail/findDetailTexture refuse to hand out a detail texture.
		detailPoolAlive = false;
		for(int i = 0; i < NUM_DETAIL_TEXTURES; i++)
			detailTextures[i] = nil;
		detailTxd = nil;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("texdb: releasing detail resources crashed during shutdown");
	}
}
