#pragma once
#include "skygfx.h"

// texalpha.h - the ONE texture-alpha classifier (TAC).
//
// Replaces the three hand-copied texel-alpha readers that used to live in
// buildingPipe.cpp, vehicle_state.cpp and treeWind.cpp (UN4 migration step 1,
// docs/reports/material-classification-unified.md phase 1):
//   * the DXT1/3/5 block alpha decoders and the uncompressed texel readers,
//   * the bounded top-mip sampling grid and the OPAQUE/CUTOUT/FADED thresholds,
//   * one 2-way set-associative cache (2048 sets x 2 ways = 4096 entries,
//     flat array) keyed on the FULL raster identity
//     (RwTexture, RwRaster, IDirect3DTexture9, w, h, format) plus the
//     FNV-1a name hash, so a recycled pointer from the streaming allocator can
//     never serve another texture's verdict. The layout only affects the hit
//     rate: a lookup always compares the complete key, so a collision can
//     never return another texture's verdict - it just reclassifies.
//
// The callers keep their own log tags and their own fallback decisions; this
// module only returns the verdict (TAC_UNKNOWN means "no data", the caller
// then keeps its legacy decision).

enum {
	TAC_UNKNOWN = 0,	// no data / unsupported -> legacy decision
	TAC_OPAQUE  = 1,	// alpha unused (no channel or ~all zero) -> output alpha 1
	TAC_CUTOUT  = 2,	// binary 0/255 mask -> alpha test, no blending
	TAC_FADED   = 3		// real intermediate alpha -> blend with texture alpha
};

// Aggregate of the sampled texels. samples==0 means nothing was decoded.
struct TexAlphaStats {
	int samples;	// texels examined
	int zero;	// alpha == 0
	int partial;	// 0 < alpha < 255 (everything else is 255)
};

// One classification pass, for callers that keep their own receipts.
struct TexAlphaResult {
	int cls;
	bool cacheHit;	// verdict came from the cache (no receipt needed)
	bool cacheable;	// false: transient failure, NOT stored (lock failure)
	bool locked;	// the top mip was locked and decoded
	const char *unknownWhy;	// "no texture"/"no d3d texture"/"level desc failed"/
				// "lock failed"/"unsupported format"/"no samples"
	D3DFORMAT fmt;
	int w, h;
	IDirect3DTexture9 *d3dTex;	// the D3D texture this verdict was measured on
	TexAlphaStats st;
	// Eviction receipt: the entry this classification replaced, if any.
	// Stored fields only - the evicted RwTexture may already be freed and is
	// never dereferenced by the caller.
	int slot;
	bool evicted;
	RwTexture *evTex;
	IDirect3DTexture9 *evD3d;
	int evW, evH;
	D3DFORMAT evFmt;
	int evCls;
};

struct TexAlphaCacheEntry {
	RwTexture *tex;
	RwRaster *ras;
	IDirect3DTexture9 *d3dTex;
	int w, h;
	D3DFORMAT fmt;
	int cls;
	unsigned int nameHash;
};

// The one cache (kept under its historical name: vehicle_env.cpp and the
// building release path clear it on device reset). 2-way set-associative:
// entry index = (set * TAC_CACHE_WAYS) + way, so it stays a flat array that
// vehicle_env.cpp's memset can wipe exactly.
enum {
	TAC_CACHE_SETS    = 2048,
	TAC_CACHE_WAYS    = 2,
	TAC_CACHE_ENTRIES = TAC_CACHE_SETS * TAC_CACHE_WAYS
};
extern TexAlphaCacheEntry s_vehAlphaCache[TAC_CACHE_ENTRIES];

// Raster -> its D3D9 texture (extension-offset idiom shared by every caller).
IDirect3DTexture9 *TexAlpha_RasterToD3DTex(RwRaster *ras);
// Bytes per texel of the uncompressed formats understood here, 0 = not
// uncompressed/unknown.
int TexAlpha_FormatBpp(D3DFORMAT fmt);
// Alpha byte of one uncompressed texel, or -1 when the format is not
// understood (formats without an alpha channel return 255).
int TexAlpha_TexelAlpha(D3DFORMAT fmt, const unsigned char *p);
// FNV-1a over the RwTexture name (first 32 chars), part of the cache key.
unsigned int TexAlpha_NameHash(const RwTexture *tex);

// Classify tex. ClassifyEx also reports the raw counts and the cache outcome;
// Classify is the plain verdict. Unsupported formats and lock failures are
// TAC_UNKNOWN; a lock failure is never cached.
// A fresh (non-cache-hit) verdict also emits one bounded [TacClass] receipt per
// distinct texture name (cap 64 distinct names):
//   [TacClass] name=<tex> class=<TAC_*> dxtA=<0|1> bin=<0|1>
// dxtA: decoded format carries alpha data (A* formats and DXT2-5, or DXT1 with
//       at least one transparent texel). bin: sampled alpha is binary (0/255
//       only, partial == 0).
// Verdict: a 0/255 mask with at most a 2% fringe classifies CUTOUT on any
// format; all-zero stays OPAQUE. The Q26 "alpha-carrying format with ANY
// zero-alpha texel -> CUTOUT" rule was REMOVED: a real partial-alpha
// population (> 2% of samples) is soft alpha (SA foliage) and must stay FADED
// so TAC_FADED blends with texture alpha and the TreeAlpha AUTO soft-cutout
// gate (PBR + TAC_FADED) can bind. The class-G OPAQUE->ALWAYS hidden-RGB
// exposure is guarded on the policy side (bldTacOpaqueAlphaGuard), not here.
// Cache traffic is summarised at most once per ~5 s (and only when counts
// changed), never per classification:
//   [TACvehSum] draws=<n> hits=<n> miss=<n> evict=<n> unique=<n>
// draws/hits/miss/evict are per-window counts; unique is the cumulative count
// of distinct texture names classified (saturating at 256).
int TexAlpha_ClassifyEx(RwTexture *tex, TexAlphaResult *out);
int TexAlpha_Classify(RwTexture *tex);
const char *TexAlpha_ClassName(int cls);
// Drop every cached verdict (device reset / texture recreation).
void TexAlpha_InvalidateCache(void);
