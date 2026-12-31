// texalpha.cpp - the one texture-alpha classifier (TAC). See texalpha.h.
//
// Algorithm (unchanged from the three former copies - the best of them, which
// were already identical): lock the top mip of the raster's D3D9 texture
// READ-ONLY, sample a bounded grid (<=64x64 texels uncompressed, <=16x16
// blocks compressed), decode DXT1/3/5 alpha by hand, then classify:
//   CUTOUT  - holes plus opaque, no significant intermediates (0/255 mask
//             with at most a 2% fringe), on any format
//   OPAQUE  - ~100% zero (alpha channel unused) or a truly opaque texture
//   FADED   - real intermediate alpha (soft-alpha textures, including
//             alpha-carrying formats that also have zero-alpha holes: SA
//             foliage; see texAlphaVerdict - the Q26 "any zero on an
//             alpha-carrying format -> CUTOUT" arm was removed because it
//             killed TAC_FADED for all soft foliage and with it the
//             TreeAlpha AUTO soft-cutout / treeAlphaMipBoost path)
//   UNKNOWN - unsupported format / lock failure / no data (legacy decision)
#include "texalpha.h"
#include <stdio.h>
#include <string.h>

// The one cache. Cleared by TexAlpha_InvalidateCache (device reset), which is
// also what the old per-module tables did.
TexAlphaCacheEntry s_vehAlphaCache[TAC_CACHE_ENTRIES];
// Per-set eviction hint (1 bit used): which way to replace next when both
// ways of a set are occupied. Purely a hit-rate hint - a lookup never trusts
// it for identity.
static unsigned char s_vehAlphaSetClock[TAC_CACHE_SETS];

// [TACvehSum] bounded summary: one line per ~5 s window (only when traffic
// happened), never per draw/classification:
//   [TACvehSum] draws=<n> hits=<n> miss=<n> evict=<n> unique=<n>
// The [TACveh] class/collision lines are emitted by the caller
// (vehicle_state.cpp vehClassifyTextureAlpha) on a cache miss and are run-
// bounded there: first few samples per distinct texture/verdict, change-only
// after that, plus one 5 s [TACveh] summary of what was suppressed. This
// module's own receipts ([TacClass] 64-cap, this summary) are unchanged.
enum {
	TAC_SUM_INTERVAL_MS = 5000,
	TAC_SUM_UNIQUE_CAP = 256
};
static unsigned int s_tacSumDraws = 0;
static unsigned int s_tacSumHits = 0;
static unsigned int s_tacSumMiss = 0;
static unsigned int s_tacSumEvict = 0;
static bool s_tacSumWindowActive = false;
static double s_tacSumWindowStartMs = 0.0;
static unsigned int s_tacSumUniqueHashes[TAC_SUM_UNIQUE_CAP];
static int s_tacSumUniqueCount = 0;

// Mix the RwTexture pointer into a set index. The old `(ptr >> 4) & 511`
// only used the low bits: RwTexture allocations are stride ~0x30, so
// consecutive objects stepped the index by 3 and ~1/3 of a real texture set
// collided in the 512-slot table (the ~30% thrash). Any mix is safe - the
// entry key is still compared in full.
static unsigned int texAlphaSetIndex(const RwTexture *tex)
{
	unsigned int h = (unsigned int)((uintptr_t)tex >> 4);
	h ^= h >> 16;
	h *= 0x7feb352du;
	h ^= h >> 15;
	h *= 0x846ca68bu;
	h ^= h >> 16;
	return h & (TAC_CACHE_SETS - 1);
}

static void texAlphaSumCount(bool hit, bool evicted, unsigned int nameHash)
{
	s_tacSumDraws++;
	if(hit)
		s_tacSumHits++;
	else
		s_tacSumMiss++;
	if(evicted)
		s_tacSumEvict++;
	if(!hit && nameHash != 0 && s_tacSumUniqueCount < TAC_SUM_UNIQUE_CAP){
		bool seen = false;
		for(int i = 0; i < s_tacSumUniqueCount; i++)
			if(s_tacSumUniqueHashes[i] == nameHash){ seen = true; break; }
		if(!seen)
			s_tacSumUniqueHashes[s_tacSumUniqueCount++] = nameHash;
	}
	const double now = perfNow();
	if(!s_tacSumWindowActive){
		s_tacSumWindowActive = true;
		s_tacSumWindowStartMs = now;
		return;
	}
	if(now - s_tacSumWindowStartMs < (double)TAC_SUM_INTERVAL_MS)
		return;
	if(s_tacSumDraws == 0)
		return;
	dbglog("[TACvehSum] draws=%u hits=%u miss=%u evict=%u unique=%d",
	       s_tacSumDraws, s_tacSumHits, s_tacSumMiss, s_tacSumEvict,
	       s_tacSumUniqueCount);
	s_tacSumDraws = 0;
	s_tacSumHits = 0;
	s_tacSumMiss = 0;
	s_tacSumEvict = 0;
	s_tacSumWindowStartMs = now;
}

// [TacClass] bounded receipt: ONE line per distinct texture name (cap 64
// distinct names per run), emitted only when a fresh verdict was computed
// (never on a cache hit). Readable as:
//   [TacClass] name=<tex> class=<TAC_*> dxtA=<0|1> bin=<0|1>
// dxtA = the decoded format carries alpha data (A8R8G8B8/A8B8G8R8/A1R5G5B5/
//        A4R4G4B4/A8/A8L8/DXT2-5, or DXT1 with at least one transparent
//        texel); 0 = no alpha channel / opaque DXT1.
// bin  = sampled alpha is binary (0/255 only, partial == 0); 0 = intermediate
//        alpha present or no samples.
enum { TAC_CLASS_LOG_CAP = 64 };
static unsigned int s_tacClassSeen[TAC_CLASS_LOG_CAP];
static int s_tacClassSeenCount = 0;

static int texAlphaFormatCarriesAlpha(D3DFORMAT fmt)
{
	switch(fmt){
	case D3DFMT_A8R8G8B8:
	case D3DFMT_A8B8G8R8:
	case D3DFMT_A1R5G5B5:
	case D3DFMT_A4R4G4B4:
	case D3DFMT_A8:
	case D3DFMT_A8L8:
	case D3DFMT_DXT2:
	case D3DFMT_DXT3:
	case D3DFMT_DXT4:
	case D3DFMT_DXT5:
		return 1;
	default:
		return 0;
	}
}

static void texAlphaReceipt(const RwTexture *tex, const TexAlphaResult &r,
                            unsigned int nameHash)
{
	if(!tex || s_tacClassSeenCount >= TAC_CLASS_LOG_CAP)
		return;
	for(int i = 0; i < s_tacClassSeenCount; i++)
		if(s_tacClassSeen[i] == nameHash)
			return;
	s_tacClassSeen[s_tacClassSeenCount++] = nameHash;

	int dxtA = texAlphaFormatCarriesAlpha(r.fmt);
	if(r.fmt == D3DFMT_DXT1 && r.st.samples > 0 && r.st.zero > 0)
		dxtA = 1;
	const int bin = (r.st.samples > 0 && r.st.partial == 0) ? 1 : 0;
	dbglog("[TacClass] name=%s class=%d dxtA=%d bin=%d",
	       tex->name, r.cls, dxtA, bin);
}

// Raster -> its D3D9 texture (same extension-offset idiom as chars.cpp).
IDirect3DTexture9 *TexAlpha_RasterToD3DTex(RwRaster *ras)
{
	if(!ras)
		return NULL;
	DWORD extOff = *(DWORD*)0xB4E9E0;
	if(extOff == 0 || extOff >= 0x100000)
		return NULL;
	IDirect3DTexture9 *cand = *(IDirect3DTexture9**)((uint8*)ras + extOff);
	if(!cand || (uintptr_t)cand < 0x10000u || ((uintptr_t)cand & 3u))
		return NULL;
	return cand;
}

int TexAlpha_FormatBpp(D3DFORMAT fmt)
{
	switch(fmt){
	case D3DFMT_A8R8G8B8:
	case D3DFMT_X8R8G8B8:
	case D3DFMT_A8B8G8R8:	return 4;
	case D3DFMT_R8G8B8:	return 3;
	case D3DFMT_A1R5G5B5:
	case D3DFMT_X1R5G5B5:
	case D3DFMT_R5G6B5:
	case D3DFMT_A4R4G4B4:
	case D3DFMT_A8L8:	return 2;
	case D3DFMT_A8:
	case D3DFMT_L8:		return 1;
	default:		return 0;
	}
}

int TexAlpha_TexelAlpha(D3DFORMAT fmt, const unsigned char *p)
{
	switch(fmt){
	case D3DFMT_A8R8G8B8:
	case D3DFMT_A8B8G8R8:	return p[3];
	case D3DFMT_X8R8G8B8:
	case D3DFMT_R8G8B8:
	case D3DFMT_R5G6B5:
	case D3DFMT_X1R5G5B5:
	case D3DFMT_L8:		return 255;
	case D3DFMT_A1R5G5B5:	return (p[1] & 0x80) ? 255 : 0;	// bit 15
	case D3DFMT_A4R4G4B4:	return ((p[1] >> 4) & 0x0F) * 17;	// bits 12-15
	case D3DFMT_A8:		return p[0];
	case D3DFMT_A8L8:	return p[1];	// luminance low byte, alpha high byte
	default:		return -1;
	}
}

// FNV-1a over the RwTexture name. Part of the cache key: a streamed-out
// texture can be unloaded and a different one allocated at the same
// RwTexture/RwRaster/D3D texture addresses with the same format and size
// (cache clears are wired to device reset, not to texture unload), and a
// pointer-only key would then serve the old verdict. The name is immutable
// for the lifetime of an RwTexture, so this never causes a false miss on a
// live texture.
unsigned int TexAlpha_NameHash(const RwTexture *tex)
{
	if(!tex)
		return 0;
	unsigned int h = 2166136261u;
	for(int i = 0; i < 32 && tex->name[i]; i++){
		h ^= (unsigned char)tex->name[i];
		h *= 16777619u;
	}
	return h;
}

static inline void texAlphaAdd(TexAlphaStats &st, int a)
{
	st.samples++;
	if(a <= 0)
		st.zero++;
	else if(a < 255)
		st.partial++;
}

// DXT1: 8-byte block, 1-bit alpha. Index 3 is transparent ONLY in the
// 3-colour mode (color0 <= color1); otherwise every texel is opaque.
static void texAlphaDxt1Block(const unsigned char *p, TexAlphaStats &st)
{
	const unsigned short c0 = (unsigned short)(p[0] | (p[1] << 8));
	const unsigned short c1 = (unsigned short)(p[2] | (p[3] << 8));
	unsigned int idx = p[4] | (p[5] << 8) | (p[6] << 16) | ((unsigned int)p[7] << 24);
	const bool transparentMode = (c0 <= c1);
	for(int i = 0; i < 16; i++)
		texAlphaAdd(st, (transparentMode && ((idx >> (2 * i)) & 3) == 3) ? 0 : 255);
}

// DXT2/DXT3: first 8 bytes are 16 explicit 4-bit alpha values, row-major.
static void texAlphaDxt3Block(const unsigned char *p, TexAlphaStats &st)
{
	for(int i = 0; i < 16; i++)
		texAlphaAdd(st, (((p[i >> 1] >> ((i & 1) * 4)) & 0x0F) * 17));
}

// DXT4/DXT5: alpha0/alpha1 endpoints + sixteen 3-bit indices (48 bits LE).
static void texAlphaDxt5Block(const unsigned char *p, TexAlphaStats &st)
{
	const int a0 = p[0], a1 = p[1];
	unsigned long long bits = 0;
	for(int i = 0; i < 6; i++)
		bits |= (unsigned long long)p[2 + i] << (8 * i);
	int table[8];
	table[0] = a0;
	table[1] = a1;
	if(a0 > a1){
		for(int i = 1; i <= 6; i++)
			table[i + 1] = ((7 - i) * a0 + i * a1) / 7;
	}else{
		for(int i = 1; i <= 4; i++)
			table[i + 1] = ((5 - i) * a0 + i * a1) / 5;
		table[6] = 0;
		table[7] = 255;
	}
	for(int i = 0; i < 16; i++)
		texAlphaAdd(st, table[(bits >> (3 * i)) & 7]);
}

static int texAlphaVerdict(const TexAlphaStats &st, D3DFORMAT fmt)
{
	const bool allZero = (st.zero == st.samples);
	const bool noPartial = (st.partial * 100 <= st.samples * 2);
	// 0/255 mask FIRST: holes plus opaque, no significant intermediates
	// (<= 2% fringe). Format-agnostic: a mask with fringe is a cutout mask on
	// every format. Old 85%-zero rule classified a 90%-zero mask OPAQUE.
	if(st.zero > 0 && !allZero && noPartial)
		return TAC_CUTOUT;
	// Q26 arm REMOVED for genuinely soft-alpha textures (foliage-chroma lane).
	// It used to return CUTOUT for ANY alpha-carrying format (DXT5/A8R8G8B8/
	// DXT3/A4R4G4B4/...) with any zero-alpha texel, even when a real
	// partial-alpha population existed (> 2% of samples). SA foliage is
	// exactly that: 16-level soft alpha, ~30% partial texels + holes
	// (newtreeleaves128 4757 zero / 4783 partial, kb_ivy2_256 7010/3042).
	// Consequences proven in the 23:24 and 23:47 runs:
	//   * every foliage texture classified CUTOUT (tac=2) -> TAC_FADED (3)
	//     became unreachable for foliage -> TreeAlpha_Active()'s AUTO
	//     soft-cutout gate (profile<2 + PBR + TAC_FADED) NEVER opened:
	//     [TreeAlphaGate] ps=1 active=0 autoSoft=0 tac=1 and every
	//     [TreeAlphaBind] psBind=0 (planta256/kb_ivy2_256/
	//     newtreeleaves128 tac=2); treeAlphaMipBoost never uploaded
	//     ([TreeAlphaMip] = 0 lines, [TreeAlphaCfg] = 0 lines).
	//   * the TAC_CUTOUT policy forced a hard alpha test / blend off
	//     ([BldPbrTexRoll] foliage ha=0, [Tree] tac=2 refDec=entry) on soft
	//     leaf cards -> distant canopy speckle and ref-dependent erosion
	//     (GREATER@1 vs GREATER@100 on the same texture).
	// The class-G "OPAQUE -> ALWAYS exposes hidden RGB" defect is closed on
	// the POLICY side (bldTacOpaqueAlphaGuard: alpha-carrying formats keep the
	// entry test), not by promoting soft alpha to CUTOUT. FADED blends with
	// the texture alpha, so alpha==0 texels stay invisible while soft edges
	// survive. all-zero stays OPAQUE (empty DXT3/DXT5 blocks).
	(void)fmt;	// format no longer overrides the soft-alpha verdict
	// OPAQUE needs ~100% zero (alpha channel unused, e.g. empty DXT3/DXT5
	// blocks) or a truly opaque texture.
	if(st.zero * 100 >= st.samples * 99 || (st.zero == 0 && noPartial))
		return TAC_OPAQUE;
	return TAC_FADED;	// real intermediate alpha (includes soft-alpha + holes)
}

static void texAlphaResultInit(TexAlphaResult &r)
{
	memset(&r, 0, sizeof(r));
	r.cls = TAC_UNKNOWN;
	r.unknownWhy = "no samples";
	r.fmt = D3DFMT_UNKNOWN;
}

int TexAlpha_ClassifyEx(RwTexture *tex, TexAlphaResult *out)
{
	TexAlphaResult r;
	texAlphaResultInit(r);

	if(!tex || !tex->raster){
		r.unknownWhy = "no texture";
		if(out) *out = r;
		return r.cls;
	}
	RwRaster *ras = tex->raster;
	const unsigned int nameHash = TexAlpha_NameHash(tex);

	// Describe the raster's D3D9 texture BEFORE the cache lookup: its
	// pointer, format and size are part of the key. Only plain texture
	// rasters are ever locked (never a camera/render-target raster).
	IDirect3DTexture9 *d3d = NULL;
	D3DSURFACE_DESC desc = {};
	bool haveDesc = false;
	if((ras->cType & rwRASTERTYPEMASK) == rwRASTERTYPETEXTURE){
		d3d = TexAlpha_RasterToD3DTex(ras);
		if(d3d && d3d->GetLevelDesc(0, &desc) == D3D_OK
		   && desc.Width > 0 && desc.Height > 0)
			haveDesc = true;
	}
	const int keyW = haveDesc ? (int)desc.Width : 0;
	const int keyH = haveDesc ? (int)desc.Height : 0;
	const D3DFORMAT keyFmt = haveDesc ? desc.Format : D3DFMT_UNKNOWN;
	r.fmt = keyFmt;
	r.w = keyW;
	r.h = keyH;
	r.d3dTex = d3d;
	const unsigned int setIdx = texAlphaSetIndex(tex);
	TexAlphaCacheEntry *ents = &s_vehAlphaCache[setIdx * TAC_CACHE_WAYS];

	// 2-way lookup: a hit needs a FULL key match in either way. A partial
	// match is never trusted.
	TexAlphaCacheEntry *hitEnt = NULL;
	int emptyWay = -1;
	for(int way = 0; way < TAC_CACHE_WAYS; way++){
		TexAlphaCacheEntry &c = ents[way];
		if(c.tex == tex && c.ras == ras && c.d3dTex == d3d
		   && c.w == keyW && c.h == keyH && c.fmt == keyFmt
		   && c.nameHash == nameHash){
			hitEnt = &c;
			break;
		}
		if(emptyWay < 0 && c.tex == NULL)
			emptyWay = way;
	}
	if(hitEnt){
		r.cacheHit = true;
		r.cls = hitEnt->cls;
		r.slot = (int)(setIdx * TAC_CACHE_WAYS + (unsigned int)(hitEnt - ents));
		texAlphaSumCount(true, false, nameHash);
		if(out) *out = r;
		return r.cls;
	}

	// Miss: pick the victim - an empty way if there is one, else the way
	// the per-set clock points at (and flip the clock).
	int victimWay;
	if(emptyWay >= 0)
		victimWay = emptyWay;
	else{
		victimWay = s_vehAlphaSetClock[setIdx] & 1;
		if(victimWay >= TAC_CACHE_WAYS)
			victimWay = 0;
		s_vehAlphaSetClock[setIdx] = (unsigned char)(1 - victimWay);
	}
	TexAlphaCacheEntry &e = ents[victimWay];
	r.slot = (int)(setIdx * TAC_CACHE_WAYS + (unsigned int)victimWay);

	// Snapshot what this classification is about to evict (stored fields
	// only; the evicted RwTexture may already be freed).
	r.evicted = (e.tex != NULL)
		&& (e.tex != tex || e.ras != ras || e.d3dTex != d3d
		    || e.w != keyW || e.h != keyH || e.fmt != keyFmt
		    || e.nameHash != nameHash);
	if(r.evicted){
		r.evTex = e.tex;
		r.evD3d = e.d3dTex;
		r.evW = e.w;
		r.evH = e.h;
		r.evFmt = e.fmt;
		r.evCls = e.cls;
	}

	int cls = TAC_UNKNOWN;
	bool cacheable = true;
	TexAlphaStats st = { 0, 0, 0 };
	if(!haveDesc){
		r.unknownWhy = d3d ? "level desc failed" : "no d3d texture";
	}else{
		D3DLOCKED_RECT lr;
		if(d3d->LockRect(0, &lr, NULL, D3DLOCK_READONLY) != D3D_OK || !lr.pBits){
			// Transient (device state, texture in use): do NOT cache an
			// UNKNOWN verdict, or this texture is stuck on the legacy
			// path until the next device reset.
			r.unknownWhy = "lock failed";
			cacheable = false;
		}else{
			r.locked = true;
			const unsigned char *base = (const unsigned char*)lr.pBits;
			const int pitch = (int)lr.Pitch;
			const int bpp = TexAlpha_FormatBpp(desc.Format);

			if(bpp){
				// Uncompressed: at most 64x64 texels of the top mip.
				const int stepX = desc.Width  > 64 ? (int)desc.Width  / 64 : 1;
				const int stepY = desc.Height > 64 ? (int)desc.Height / 64 : 1;
				bool supported = true;
				for(int y = 0; y < (int)desc.Height && supported; y += stepY)
					for(int x = 0; x < (int)desc.Width; x += stepX){
						int a = TexAlpha_TexelAlpha(desc.Format, base + (size_t)y * pitch + (size_t)x * bpp);
						if(a < 0){ supported = false; break; }
						texAlphaAdd(st, a);
					}
				if(!supported){
					st.samples = 0;	// unknown format -> TAC_UNKNOWN
					r.unknownWhy = "unsupported format";
				}
			}else{
				// Compressed: at most 16x16 blocks, each block fully decoded.
				int blockBytes = 0;
				void (*decode)(const unsigned char*, TexAlphaStats&) = NULL;
				switch(desc.Format){
				case D3DFMT_DXT1:				blockBytes = 8;  decode = texAlphaDxt1Block; break;
				case D3DFMT_DXT2: case D3DFMT_DXT3:	blockBytes = 16; decode = texAlphaDxt3Block; break;
				case D3DFMT_DXT4: case D3DFMT_DXT5:	blockBytes = 16; decode = texAlphaDxt5Block; break;
				default: break;
				}
				if(decode){
					const int bw = ((int)desc.Width + 3) / 4;
					const int bh = ((int)desc.Height + 3) / 4;
					const int stepX = bw > 16 ? bw / 16 : 1;
					const int stepY = bh > 16 ? bh / 16 : 1;
					for(int by = 0; by < bh; by += stepY)
						for(int bx = 0; bx < bw; bx += stepX)
							decode(base + (size_t)by * pitch + (size_t)bx * blockBytes, st);
				}else{
					r.unknownWhy = "unsupported format";
				}
			}
			d3d->UnlockRect(0);

			if(st.samples > 0)
				cls = texAlphaVerdict(st, desc.Format);
		}
	}

	r.cls = cls;
	r.st = st;
	r.cacheable = cacheable;
	texAlphaReceipt(tex, r, nameHash);
	texAlphaSumCount(false, r.evicted, nameHash);
	if(cacheable){
		e.tex = tex;
		e.ras = ras;
		e.d3dTex = d3d;
		e.w = keyW;
		e.h = keyH;
		e.fmt = keyFmt;
		e.cls = cls;
		e.nameHash = nameHash;
	}
	if(out) *out = r;
	return cls;
}

int TexAlpha_Classify(RwTexture *tex)
{
	return TexAlpha_ClassifyEx(tex, NULL);
}

const char *TexAlpha_ClassName(int cls)
{
	switch(cls){
	case TAC_OPAQUE:	return "OPAQUE";
	case TAC_CUTOUT:	return "CUTOUT";
	case TAC_FADED:		return "FADED";
	case TAC_UNKNOWN:
	default:		return "UNKNOWN";
	}
}

void TexAlpha_InvalidateCache(void)
{
	memset(s_vehAlphaCache, 0, sizeof(s_vehAlphaCache));
	memset(s_vehAlphaSetClock, 0, sizeof(s_vehAlphaSetClock));
}
