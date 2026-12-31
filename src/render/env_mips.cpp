// env_mips.cpp - env probe mip generation and the sampler mip-filter authority.
// Split from envmap.cpp (pure move); role contract in env_shared.h.
#include "env_shared.h"

// ---- Env-map supersampling (W7-2) ----
// reflectionMsaaLevel is NOT real MSAA: RW 3.6 rasters have no multisample
// API, so the level scales the env MAP raster resolution instead (a
// SUPERSAMPLE: the capture renders larger and is sampled as a reflection).
// The level is clamped to 1-2 here to bound memory: level 2 already makes the
// colour + Z pair 4x the vanilla footprint, and the reference's 4/8 tiers
// would multiply the per-frame sphere capture cost for a reflection that is
// never read at full resolution.
int
EnvMapRasterSize(void)
{
	int base = config ? config->envMapSize : 256;	// NULL-config floor
	int level = config ? config->reflectionMsaaLevel : 0;
	if(level < 1) level = 1;
	if(level > 2) level = 2;
	return base * level;
}

// ---- Env probe mip chain (RF1) ----
// envFB used to be single-level, so the gloss-driven tex2Dlod env samples
// (VehiclePBR_Modern main(): envLod = (1-gloss)*MAX_ENV_LOD) all clamped to
// level 0 and glossy paint read as mirror chrome. The raster is now created
// with rwRASTERFORMATMIPMAP and the chain is refilled from level 0 after every
// capture.
//
// Generation method: level n is a linear downsample of level n-1 done by
// IDirect3DDevice9::StretchRect (the device API already used in this tree:
// waterPipe.cpp's scene copy, postfx_temporal.cpp's history copy). The probe
// is a D3DPOOL_DEFAULT render target, so the two textbook alternatives do not
// apply here:
//   * IDirect3DTexture9::GenerateMipSubLevels (waterPipe.cpp precedent) only
//     works on textures created with D3DUSAGE_AUTOGENMIPMAP, and that usage
//     flag is fixed at creation time by RW's D3D9 driver (RwRasterCreate takes
//     RW raster flags, not D3D usage bits) - it would return
//     D3DERR_INVALIDCALL;
//   * D3DXFilterTexture locks its destination levels, which a DEFAULT-pool
//     render target refuses.
// StretchRect RT->RT is a supported GPU blit (same format on both levels of
// one texture, different sizes), leaves every render state untouched and
// writes only levels 1..n - never level 0, which may still be bound as RT0
// right after the capture's EndUpdate.
//
// The sampler's mip filter is keyed on the RESULT of the generation
// (EnvMipFilterApply), not on the creation-time level count alone: a chain
// that exists but fails to generate must not stay mip-sampled.
//
// Raster -> its D3D9 texture: same extension-offset idiom as
// buildingPipe.cpp bldRasterToD3DTex / mirrorPass.cpp MirrorRasterToD3DTex
// (the RW D3D9 driver keeps the native texture in a raster extension at a
// runtime offset, global 0xB4E9E0), validated before the cast.
static IDirect3DTexture9 *
EnvRasterToD3DTex(RwRaster *ras)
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

// The probe raster's D3D texture, validated against the raster it claims to
// belong to (a stale extension offset must yield NULL, never a wild pointer).
static IDirect3DTexture9 *
EnvProbeTexture(RwRaster *ras)
{
	IDirect3DTexture9 *tex = EnvRasterToD3DTex(ras);
	if(!tex)
		return NULL;
	D3DSURFACE_DESC desc;
	if(FAILED(tex->GetLevelDesc(0, &desc)))
		return NULL;
	if((int)desc.Width != ras->width || (int)desc.Height != ras->height)
		return NULL;
	return tex;
}

// Mip levels of a probe raster (1 = single level, the legacy behaviour).
UINT
EnvProbeMipLevels(RwRaster *ras)
{
	IDirect3DTexture9 *tex = EnvProbeTexture(ras);
	if(!tex)
		return 1;
	UINT levels = tex->GetLevelCount();
	return levels ? levels : 1;
}

// Bounded failure receipt (2 s throttle): the level that could not be
// written, its dimensions/format straight from the texture (never from a
// surface that may not have been acquired) and the failing HRESULT. The
// legacy [EnvMap] line is kept so existing log greps still match.
static void
EnvMipLogFail(IDirect3DTexture9 *tex, UINT level, UINT levels, HRESULT hr)
{
	if(!dbglog_throttle("envmip_fail"))
		return;
	D3DSURFACE_DESC fd;
	if(tex && SUCCEEDED(tex->GetLevelDesc(level, &fd)))
		dbglog("[EnvMips] level=%u %ux%u fmt=%u hr=%08x",
			level, (unsigned)fd.Width, (unsigned)fd.Height,
			(unsigned)fd.Format, (unsigned)hr);
	dbglog("[EnvMap] mip generation failed at level %u/%u hr=0x%08X", level, levels, hr);
}

// One mip level blit (level l-1 -> l), SEH-fenced with the
// GetSurfaceLevel/Release pair INSIDE the same function so a driver fault in
// a query or in StretchRect can never strand the two AddRef'd level surfaces:
// the releases below run on every exit (success, HRESULT failure, swallowed
// fault). POD-only body (C2712-safe: no destructible locals).
// Returns true only when the level was actually written; *outHr carries the
// failing HRESULT for the caller's bounded receipt.
static bool
EnvMipBlitLevel(IDirect3DDevice9 *dev, IDirect3DTexture9 *tex, UINT l, HRESULT *outHr)
{
	IDirect3DSurface9 *src = NULL, *dst = NULL;
	HRESULT hr = E_FAIL;
	bool ok = false;
	DWORD faultCode = 0;
	__try {
		hr = tex->GetSurfaceLevel(l - 1, &src);
		if(SUCCEEDED(hr) && src){
			hr = tex->GetSurfaceLevel(l, &dst);
			if(SUCCEEDED(hr) && dst){
				// Unfiltered retry: POINT is the copy filter every D3D9
				// driver accepts for a same-format surface blit (the other
				// in-tree StretchRect sites - waterPipe's scene copy,
				// postfx_temporal's history copy - use POINT/NONE). A
				// blockier level beats a level that was never written: the
				// tex2Dlod consumer selects levels by gloss and cannot tell
				// an unwritten one apart.
				hr = dev->StretchRect(src, NULL, dst, NULL, D3DTEXF_LINEAR);
				if(FAILED(hr))
					hr = dev->StretchRect(src, NULL, dst, NULL, D3DTEXF_POINT);
				if(SUCCEEDED(hr))
					ok = true;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		faultCode = GetExceptionCode();
		hr = E_FAIL;
		ok = false;
	}
	// Outside the fence: both AddRef'd surfaces released on every path.
	if(dst) dst->Release();
	if(src) src->Release();
	if(faultCode && dbglog_throttle("envmip_blit_fault"))
		dbglog("[EnvMap] mip StretchRect FAULT code=0x%08X level=%u", faultCode, l);
	if(outHr)
		*outHr = hr;
	return ok;
}

// Generates levels 1..n from level 0. Returns true only when EVERY level was
// actually written - the caller keys the sampler's mip filter on this result.
// levels <= 1 (the single-level fallback) returns false: there is no chain to
// sample above level 0.
static bool
EnvGenerateMipsImpl(void)
{
	if(!d3d9device)
		return false;
	IDirect3DTexture9 *tex = EnvProbeTexture(envFB);
	if(!tex)
		return false;
	UINT levels = tex->GetLevelCount();
	if(levels <= 1)
		return false;
	bool complete = true;
	for(UINT l = 1; l < levels; l++){
		HRESULT hr = E_FAIL;
		if(!EnvMipBlitLevel(d3d9device, tex, l, &hr)){
			complete = false;
			EnvMipLogFail(tex, l, levels, hr);
			break;
		}
	}
	// Bounded success receipt: one line per chain configuration (level count +
	// level-1 dimensions/format), so a steady-state capture is silent. Level 1
	// is the first generated level; `complete` above proves every level down
	// to the tail was written.
	if(complete){
		static UINT loggedLevels = 0;
		static unsigned loggedW = 0, loggedH = 0, loggedFmt = 0;
		D3DSURFACE_DESC d1;
		if(SUCCEEDED(tex->GetLevelDesc(1, &d1))){
			if(levels != loggedLevels || (unsigned)d1.Width != loggedW ||
			   (unsigned)d1.Height != loggedH || (unsigned)d1.Format != loggedFmt){
				loggedLevels = levels;
				loggedW = (unsigned)d1.Width;
				loggedH = (unsigned)d1.Height;
				loggedFmt = (unsigned)d1.Format;
				dbglog("[EnvMips] level=%u %ux%u fmt=%u hr=%08x",
					1u, loggedW, loggedH, loggedFmt, 0u);
			}
		}
	}
	return complete;
}

// Mip-aware sampler policy, applied from the generation RESULT (not from the
// one-shot creation-time level count in MakeEnvmapRasters). tex2Dlod then has
// two defined outcomes only:
//   * chain complete  -> rwFILTERLINEARMIPLINEAR: the gloss-driven LOD selects
//                        and blends the generated levels (trilinear);
//   * chain unusable  -> rwFILTERLINEAR: D3D9 treats a texture as single-level
//                        when MIPFILTER is NONE, so every tex2Dlod clamps to
//                        level 0 - the legacy sharp reflection, never an
//                        unwritten or stale level.
// Same fallback the creation path picks when the driver refuses MIPMAP; this
// makes it hold for a chain that exists but fails to generate. Written only
// when the mode differs: the driver applies it at the next texture bind.
static void
EnvMipFilterApply(bool chainComplete)
{
	if(!reflectionTex)
		return;
	RwTextureFilterMode want = chainComplete ? rwFILTERLINEARMIPLINEAR : rwFILTERLINEAR;
	if(RwTextureGetFilterMode(reflectionTex) != want)
		RwTextureSetFilterMode(reflectionTex, want);
}

// SEH-fenced entry (called from the capture fence tails): a fault here must
// never abort the restores that follow. POD-only body (C2712-safe).
void
EnvGenerateMips(void)
{
	bool complete = false;
	__try {
		complete = EnvGenerateMipsImpl();
	} __except(EXCEPTION_EXECUTE_HANDLER){
		complete = false;
		if(dbglog_throttle("envmip_fault"))
			dbglog("[EnvMap] mip generation FAULT code=0x%08X", GetExceptionCode());
	}
	// Outside the fence on purpose: the sampler policy follows the RESULT, so a
	// faulted (or partial) generation also lands in the mip-NONE fallback.
	EnvMipFilterApply(complete);
}

