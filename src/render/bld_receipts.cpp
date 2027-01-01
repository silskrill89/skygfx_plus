#include "bld_receipts.h"
#include "bld_material.h"

// Cached diag-hot flag (perf #8): refreshed once per render frame.
// Hot when full diagnostics are active (diagLevel <= 0) or postfx debug dump
// is enabled. Default false (no config / missing context) so per-mesh
// receipt helpers can be skipped on the hot path; first-seen/error receipts
// that must survive are preserved by their own guards.
static bool s_bldDiagHot = false;
static unsigned int s_bldDiagHotFrame = 0xFFFFFFFFu;

bool
bldDiagHotCached(void)
{
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame == s_bldDiagHotFrame)
		return s_bldDiagHot;
	s_bldDiagHotFrame = frame;
	const bool dump = (config && config->postfxDumpDebug) ? true : false;
	const bool diagFull = (config && config->diagLevel <= 0);
	s_bldDiagHot = dump || diagFull;
	return s_bldDiagHot;
}

// Throttled report line: at most one line per 5 s (GetTickCount, wrap-safe
// unsigned delta), and SILENT unless at least one skip counter moved since the
// previous report. Counters are still zeroed on every emitted line, so the
// field values are the skips accumulated in that window (first window emits on
// the first skip rather than after a blind delay).
enum { BLD_DEDUP_WINDOW_MS = 5000 };
static bool s_bldDedupWinInit = false;
static DWORD s_bldDedupWinTick = 0;

void
bldDedupLog(void)
{
	const unsigned int bind = s_bldDedupBindSkips;
	const unsigned int cnst = s_bldDedupConstSkips;
	const unsigned int tex = s_bldDedupTexSkips;
	if(bind == 0 && cnst == 0 && tex == 0)
		return;	// nothing skipped since the last report
	const DWORD now = GetTickCount();
	if(s_bldDedupWinInit &&
	   (DWORD)(now - s_bldDedupWinTick) < (DWORD)BLD_DEDUP_WINDOW_MS)
		return;
	s_bldDedupWinInit = true;
	s_bldDedupWinTick = now;
	dbglog("[BldDedup] bind_skips=%u const_skips=%u tex_skips=%u",
	       bind, cnst, tex);
	s_bldDedupBindSkips = s_bldDedupConstSkips = s_bldDedupTexSkips = 0;
}
// One-shot receipt for a mesh dropped because stage 0 could not be given a
// sampleable texture: neither the material texture nor the white fallback
// resolves to a D3D9 texture. Per-callback tag so each pipe reports once.
// Own seen table instead of dbglog_first: the shared 64-slot tag hash
// collides with startup tags (BldStage0Null_pbr hashes to the same slot as
// presetown_12_ps2ModulateGrass, which fires on every IV preset load), which
// would silently drop the skip receipt for that pipe.
static bool
bldStage0SkipFirst(const char *where)
{
	enum { BLD_STAGE0_SKIP_SLOTS = 8, BLD_STAGE0_SKIP_LEN = 16 };
	static char s_seen[BLD_STAGE0_SKIP_SLOTS][BLD_STAGE0_SKIP_LEN];
	static int s_n = 0;
	if(!where)
		return false;
	for(int i = 0; i < s_n; i++){
		int j = 0;
		while(where[j] && s_seen[i][j] == where[j] && j < BLD_STAGE0_SKIP_LEN - 1)
			j++;
		if(s_seen[i][j] == where[j])
			return false;
	}
	if(s_n >= BLD_STAGE0_SKIP_SLOTS)
		return false;	// budget exhausted: never flood
	int i = 0;
	for(; where[i] && i < BLD_STAGE0_SKIP_LEN - 1; i++)
		s_seen[s_n][i] = where[i];
	s_seen[s_n][i] = '\0';
	s_n++;
	return true;
}

void
bldLogStage0Skip(const char *where, const RpMaterial *material)
{
	if(!bldStage0SkipFirst(where))
		return;
	RwTexture *white = bldWhiteTexture();
	dbglog("[BldStage0] %s SKIP draw: stage 0 unsampleable (tex=%p white='%s' "
	       "whiteRas=%p whiteD3d=%p)",
	       where, (void*)(material ? material->texture : NULL),
	       (white && white->name[0]) ? white->name : "(none)",
	       white ? (void*)white->raster : NULL,
	       white ? (void*)TexAlpha_RasterToD3DTex(white->raster) : NULL);
}
// ---------------------------------------------------------------------------
// Stage-0 diffuse probe (D4/D5 black billboard/sign class) - throttled, one
// line per 2 s, and SILENT unless the draw is suspect: the DEVICE stage 0 does
// not hold the texture this mesh's bind should have put there (the effective
// one - material texture when it fully resolves, else the white fallback,
// else nothing; see bldEffectiveTexture). Probing against the RAW material
// texture reported every correctly white-filled draw as suspect (tex='(none)'
// with white really bound), so the fallback is now part of the expectation.
// The device readback runs only inside a throttle window, so a healthy scene
// pays one pointer test per mesh. matCol/surfProps ride along because a black
// material colour on an untextured mesh multiplies the surface to black as
// well (vehicle twin vehUploadMatCol) - one run separates a missing texture
// from a black upload.
// ---------------------------------------------------------------------------
void
bldProbeStage0(const char *where, RpAtomic *atomic, RpMaterial *material)
{
	RwTexture *tex = material ? material->texture : NULL;
	// Throttle before any work (the file's doctrine): the effective-bind
	// resolution below costs a couple of pointer reads, not one per frame.
	if(!dbglog_throttle("BldStage0"))
		return;
	IDirect3DTexture9 *want = NULL;
	RwTexture *eff = bldEffectiveTexture(tex, &want);
	IDirect3DTexture9 *have = NULL;
	if(d3d9device){
		IDirect3DBaseTexture9 *bound = NULL;
		if(SUCCEEDED(d3d9device->GetTexture(0, &bound)))
			have = (IDirect3DTexture9*)bound;
	}
	if(have == NULL || have != want){
		unsigned cr = 0, cg = 0, cb = 0, ca = 0;
		float surfA = 0.0f, surfD = 0.0f;
		if(material){
			cr = material->color.red;
			cg = material->color.green;
			cb = material->color.blue;
			ca = material->color.alpha;
			surfA = material->surfaceProps.ambient;
			surfD = material->surfaceProps.diffuse;
		}
		dbglog("[BldStage0] %s tex='%s' ras=%p d3dWant=%p d3dDev=%p "
		       "matCol=%u,%u,%u,%u surfA=%.3f surfD=%.3f atomic=%p fallback=%d",
		       where,
		       (tex && tex->name[0]) ? tex->name : "(none)",
		       tex ? (void*)tex->raster : NULL, (void*)want, (void*)have,
		       cr, cg, cb, ca, surfA, surfD, (void*)atomic,
		       (eff != NULL && eff != tex) ? 1 : 0);
	}
	if(have)
		have->Release();
}
// ---------------------------------------------------------------------------
// Vegetation (WIND) state probe - throttled, one line per 2 s.
//
// Trees are the WIND atomics of the building pipe. Their foliage cutout
// depends on the alpha test (func/ref) and, for the soft edges, on the blend
// block - both are states this file and pipelinecommon.cpp repair. The probe
// reads ALL THREE layers (rw cache / RW driver cache / raw device) plus the
// stage-0 texture ops the FFP fallback would use, so one live session can tell
// a real leak (layers disagree and stay disagreeing) from the normal one-draw
// device lag (device behind pending, repaired by the next flush).
// ---------------------------------------------------------------------------
// Defined far below (instance builder / texture classifier); declared here so
// the [Tree] receipt can read the prelight source and print the TAC verdict.
RwRGBA *GetInstVertexColors(RpGeometry *geometry);
RwRGBA *GetInstExtraColors(RpGeometry *geometry);
static void bldTreeTacReceipt(RwTexture *tex, int tacClass, void *ps,
                             RwUInt32 rwFn, RwUInt32 rwRef,
                             char *out, size_t outSize);

void
buildingPipe_logTreeState(const char *where, RpAtomic *atomic, RpMaterial *material,
                          int hasAlpha, int vertexAlpha, void *ps,
                          int tacClass, const float *c24)
{
	if(!dbglog_throttle("tree_state"))
		return;

	RwUInt32 rwZ = 0, rwVtx = 0, rwSrc = 0, rwDst = 0, rwFn = 0, rwRef = 0;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwRef);

	RwUInt32 drvZ = 0, drvVtx = 0, drvSrc = 0, drvDst = 0, drvFn = 0, drvRef = 0, drvOp = 0;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZ);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvVtx);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &drvFn);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &drvRef);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &drvOp);

	DWORD devZ = 0, devVtx = 0, devSrc = 0, devDst = 0, devFn = 0, devRef = 0, devOp = 0;
	DWORD s0c = 0, s0a = 0, s0ca1 = 0, s0aa1 = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devVtx);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &devRef);
		d3d9device->GetRenderState(D3DRS_BLENDOP, &devOp);
		d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &s0c);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &s0ca1);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &s0a);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &s0aa1);
	}

	// Prelight source of the VS colour. buildingPBRVS builds
	//   prelight = COLOR1*dayparam + COLOR0*nightparam
	// and the instance path writes the day set into COLOR1, the night set
	// into COLOR0 (falling back to day when no extra set exists, so the VS
	// gets the day values twice). Luma ranges over a bounded 64-vertex stride
	// separate "the colour source is black" from "the cutout ate the leaves":
	// prelight ~0 with a healthy matCol/c24 points at the VS input, not the
	// alpha test. Absent sources print 255 (the instance path whites them).
	unsigned dayMin = 255, dayMax = 255, nightMin = 255, nightMax = 255;
	int nightSrc = 0;
	RpGeometry *geo = atomic ? atomic->geometry : NULL;
	const int nv = geo ? (int)geo->numVertices : 0;
	const int vstep = nv > 64 ? nv / 64 : 1;
	RwRGBA *dayCol = geo ? GetInstVertexColors(geo) : NULL;
	if(dayCol){
		dayMin = 255; dayMax = 0;
		for(int i = 0; i < nv; i += vstep){
			const unsigned l = (54u * dayCol[i].red + 183u * dayCol[i].green
			                    + 19u * dayCol[i].blue) >> 8;
			if(l < dayMin) dayMin = l;
			if(l > dayMax) dayMax = l;
		}
	}
	nightMin = dayMin;
	nightMax = dayMax;
	// The instance path only feeds the extra set to COLOR0 on the DN pipe
	// (RSPIPE_PC_CustomBuilding_PipeID is forced for tags / non-DN: day is
	// written twice) - mirror setDnParams' noExtraColors test so nSrc
	// describes what the VS really receives, not what the geometry holds.
	const bool noExtraColors = atomic && atomic->pipeline
		&& atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID;
	RwRGBA *nightCol = (geo && !noExtraColors) ? GetInstExtraColors(geo) : NULL;
	if(nightCol){
		nightSrc = 1;
		nightMin = 255; nightMax = 0;
		for(int i = 0; i < nv; i += vstep){
			const unsigned l = (54u * nightCol[i].red + 183u * nightCol[i].green
			                    + 19u * nightCol[i].blue) >> 8;
			if(l < nightMin) nightMin = l;
			if(l > nightMax) nightMax = l;
		}
	}
	// PS c24 as the draw gets it ('-' when the callback never uploads it).
	char c24s[48] = "-";
	if(c24)
		snprintf(c24s, sizeof(c24s), "%.3f,%.3f,%.3f", c24[0], c24[1], c24[2]);
	// TAC class + the ref decision it implies, once per distinct texture.
	char tacBuf[96] = "-";
	bldTreeTacReceipt(material ? material->texture : NULL, tacClass, ps,
	                  rwFn, rwRef, tacBuf, sizeof(tacBuf));

	dbglog("[Tree] %s tex='%s' matA=%u vtxA=%d hasAlpha=%d ps=%p | "
	       "rw(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u) "
	       "drv(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u) "
	       "dev(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u) "
	       "s0(colorop=%u carg1=%u alphaop=%u aarg1=%u) "
	       "matCol=%u,%u,%u,%u surfA=%.3f surfD=%.3f "
	       "prelight(day=%u..%u night=%u..%u nSrc=%d) c24=%s tac=%s",
	       where,
	       (material && material->texture && material->texture->name) ? material->texture->name : "",
	       material ? (unsigned)material->color.alpha : 0u, vertexAlpha, hasAlpha, ps,
	       (unsigned)rwZ, (unsigned)rwVtx, (unsigned)rwSrc, (unsigned)rwDst,
	       (unsigned)rwFn, (unsigned)rwRef,
	       (unsigned)drvZ, (unsigned)drvVtx, (unsigned)drvSrc, (unsigned)drvDst,
	       (unsigned)drvFn, (unsigned)drvRef, (unsigned)drvOp,
	       (unsigned)devZ, (unsigned)devVtx, (unsigned)devSrc, (unsigned)devDst,
	       (unsigned)devFn, (unsigned)devRef, (unsigned)devOp,
	       (unsigned)s0c, (unsigned)s0ca1, (unsigned)s0a, (unsigned)s0aa1,
	       material ? (unsigned)material->color.red : 0u,
	       material ? (unsigned)material->color.green : 0u,
	       material ? (unsigned)material->color.blue : 0u,
	       material ? (unsigned)material->color.alpha : 0u,
	       material ? material->surfaceProps.ambient : 0.0f,
	       material ? material->surfaceProps.diffuse : 0.0f,
	       dayMin, dayMax, nightMin, nightMax, nightSrc,
	       c24s, tacBuf);
}
// ---------------------------------------------------------------------------
// Entity cull/zwrite probe - throttled, one line per 2 s.
//
// The IDE DISABLE_BACKFACE_CULLING flag (0x200000) makes CRenderer::
// RenderOneNonRoad (gta-reversed Renderer.cpp:143-145) set CULLNONE right
// before the atomic renders and restore CULLBACK after it; NO_ZBUFFER_WRITE
// (0x40) makes CVisibilityPlugins::RenderEntity (VisibilityPlugins.cpp:586-617)
// hand us ZWRITE=FALSE and ALPHAREF=0. Both are per-ENTITY decisions, not
// leaks, so the probe prints the model flag bits next to the three state
// layers: one run separates "the game asked for this" from "a previous pass
// leaked it". Every wire/cable model carries 0x200000 (telwire_01_LAe2,
// des_powercable_*, snpedtee*, the alphbrk* breakable wires add 0x40), so
// this fires on exactly the reported class and nothing else.
//
// CBaseModelInfo::m_flags bits (gta-reversed BaseModelInfo.h:98-110):
//   bit3 = bDontWriteZBuffer, bit6 = bIsBackfaceCulled.
// ---------------------------------------------------------------------------
void
buildingPipe_logEntityState(const char *where, RpAtomic *atomic,
                            RpMaterial *material, void *ps,
                            int hasAlpha, int vertexAlpha)
{
	if(!atomic)
		return;
	CBaseModelInfo *mi = CVisibilityPlugins__GetModelInfo(atomic);
	if(!mi)
		return;
	const bool bCulled = (mi->m_flags & (1 << 6)) != 0;
	const bool noZWrite = (mi->m_flags & (1 << 3)) != 0;
	if(bCulled && !noZWrite)
		return;	// ordinary opaque world geometry - not this probe's class
	if(!dbglog_throttle("bld_entity"))
		return;

	RwUInt32 rwCull = 0, rwZ = 0, rwFn = 0, rwRef = 0, rwVtx = 0, rwSrc = 0, rwDst = 0;
	RwRenderStateGet(rwRENDERSTATECULLMODE, &rwCull);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwRef);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);

	RwUInt32 drvCull = 0, drvZ = 0, drvFn = 0, drvRef = 0, drvTest = 0, drvBlend = 0, drvSrc = 0, drvDst = 0;
	RwD3D9GetRenderState(D3DRS_CULLMODE, &drvCull);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZ);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &drvFn);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &drvRef);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &drvTest);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvBlend);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);

	DWORD devCull = 0, devZ = 0, devFn = 0, devRef = 0, devTest = 0, devBlend = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_CULLMODE, &devCull);
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &devRef);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &devTest);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
	}

	dbglog("[BldEntity] %s tex='%s' ps=%p flags=0x%04X(culled=%d noZWrite=%d) matA=%u hasAlpha=%d vtxA=%d dn=%.2f wet=%.2f | "
	       "cull(rw=%u drv=%u dev=%u) zwrite(rw=%u drv=%u dev=%u) "
	       "alpha(rw fn=%u ref=%u vtx=%u | drv fn=%u ref=%u test=%u blend=%u src=%u dst=%u | dev fn=%u ref=%u test=%u blend=%u)",
	       where,
	       (material && material->texture && material->texture->name) ? material->texture->name : "",
	       ps, (unsigned)mi->m_flags, bCulled ? 1 : 0, noZWrite ? 1 : 0,
	       material ? (unsigned)material->color.alpha : 0u, hasAlpha, vertexAlpha,
	       CCustomBuildingDNPipeline__m_fDNBalanceParam, CWeather__WetRoads,
	       (unsigned)rwCull, (unsigned)drvCull, (unsigned)devCull,
	       (unsigned)rwZ, (unsigned)drvZ, (unsigned)devZ,
	       (unsigned)rwFn, (unsigned)rwRef, (unsigned)rwVtx,
	       (unsigned)drvFn, (unsigned)drvRef, (unsigned)drvTest,
	       (unsigned)drvBlend, (unsigned)drvSrc, (unsigned)drvDst,
	       (unsigned)devFn, (unsigned)devRef, (unsigned)devTest,
	       (unsigned)devBlend);
}
// =============================================================================

void bldLegacyReceipt(const BldReceiptArgs &a);
// =============================================================================
// [BldPS] PS-output readback probe (postfxDumpDebug only)
// -----------------------------------------------------------------------------
// What: after a real building draw, read ONE pixel back from the current
// render target - the pixel the mesh's bounding-sphere centre projects to -
// and print it with the constants/state that draw ran with:
//   [BldPS] px=(r,g,b,a) c4=(..) c24=(..) tcAmb=(..) ibl=N dedupe(bind=..
//           const=.. tex=..) ps=%p pipe=.. probe=i/6 at=(x,y) rtStage=..
//           hr=0x.. blend(dev=.. src=.. dst=..) zw=.. atomic=%p
// Why: the [BldBlack] receipt proves the INPUTS (matCol, c4, VS colour floor,
// stage-0 texture) are healthy while the world masses still render (2,2,2),
// and nothing ever read back what the PS actually wrote. px separates
//   (a) PS output black    -> a zeroing multiply inside the shader, and
//   (b) PS output non-black -> the blackness happens AFTER the draw
//       (blend / state / a later overwrite), whose state values are on the
//       same line.
// Bounded: BLD_PS_READBACK_MAX (6) readbacks per session and at most ONE per
// frame (N = 1 frame): GetRenderTargetData is a full pipeline stall.
// The 1x1 read is a StretchRect of the 1x1 region into a 1x1 DEFAULT-pool RT
// texture, then GetRenderTargetData into a 1x1 SYSTEMMEM surface - the
// full-size idiom (postfx.cpp / mirrorPass.cpp) would stall on the whole
// backbuffer. SEH-guarded in a POD-only helper (C2712: the callers have C++
// objects in scope) and every surface is released on every path.
// Only the main camera is probed: reflection / spheremap passes draw into
// their own RT, where the pixel says nothing about the visible world.
// =============================================================================
static const int BLD_PS_READBACK_MAX = 6;	// per session
static int s_bldPSReadbacks = 0;
static unsigned int s_bldPSReadbackFrame = 0xFFFFFFFFu;

struct BldPSReadback {
	int ok;		// 1 = rgba decoded
	int stage;	// 0 ok; 1 GetRenderTarget; 2 GetDesc; 3 CreateTexture;
			// 4 GetSurfaceLevel; 5 StretchRect; 6 CreateOffscreenPlain;
			// 7 GetRenderTargetData; 8 LockRect; 9 SEH fault
	int hr;		// HRESULT of the failing D3D call (0 when none)
	int x, y;	// sampled pixel (clamped to the RT)
	unsigned rgba[4];
};

// IEEE half -> float. Zero / subnormal / Inf / NaN all report 0: this only
// feeds a log line, and a NaN would poison it.
static float
bldHalfToFloat(unsigned short h)
{
	const unsigned s = (h >> 15) & 1u;
	const unsigned e = (h >> 10) & 0x1Fu;
	const unsigned m = h & 0x3FFu;
	if(e == 0 || e == 31)
		return 0.0f;
	const unsigned bits = (s << 31) | ((e - 15u + 127u) << 23) | (m << 13);
	float f;
	memcpy(&f, &bits, sizeof(f));
	return f;
}

static unsigned
bldFloatToByte(float v)
{
	if(!(v > 0.0f))
		return 0;	// also catches NaN
	if(v >= 1.0f)
		return 255;
	return (unsigned)(v * 255.0f + 0.5f);
}

// Decode one locked texel to 0..255 RGBA. `avail` is the number of bytes that
// were really copied out of the lock (the row pitch can be smaller than 16).
static void
bldDecodePixel(D3DFORMAT fmt, const unsigned char *src, int avail, unsigned rgba[4])
{
	rgba[0] = rgba[1] = rgba[2] = rgba[3] = 0;
	switch(fmt){
	case D3DFMT_X8R8G8B8:
	case D3DFMT_A8R8G8B8:
		if(avail >= 4){
			unsigned d;
			memcpy(&d, src, 4);
			rgba[0] = (d >> 16) & 0xFFu;
			rgba[1] = (d >> 8) & 0xFFu;
			rgba[2] = d & 0xFFu;
			rgba[3] = (fmt == D3DFMT_A8R8G8B8) ? ((d >> 24) & 0xFFu) : 255u;
		}
		break;
	case D3DFMT_A2R10G10B10:
		if(avail >= 4){
			unsigned d;
			memcpy(&d, src, 4);
			rgba[0] = (((d >> 20) & 0x3FFu) * 255u) / 1023u;
			rgba[1] = (((d >> 10) & 0x3FFu) * 255u) / 1023u;
			rgba[2] = ((d & 0x3FFu) * 255u) / 1023u;
			rgba[3] = (((d >> 30) & 0x3u) * 255u) / 3u;
		}
		break;
	case D3DFMT_R5G6B5:
		if(avail >= 2){
			unsigned short d;
			memcpy(&d, src, 2);
			rgba[0] = (((d >> 11) & 0x1Fu) * 255u) / 31u;
			rgba[1] = (((d >> 5) & 0x3Fu) * 255u) / 63u;
			rgba[2] = ((d & 0x1Fu) * 255u) / 31u;
			rgba[3] = 255u;
		}
		break;
	case D3DFMT_X1R5G5B5:
	case D3DFMT_A1R5G5B5:
		if(avail >= 2){
			unsigned short d;
			memcpy(&d, src, 2);
			rgba[0] = (((d >> 10) & 0x1Fu) * 255u) / 31u;
			rgba[1] = (((d >> 5) & 0x1Fu) * 255u) / 31u;
			rgba[2] = ((d & 0x1Fu) * 255u) / 31u;
			rgba[3] = (fmt == D3DFMT_A1R5G5B5) ? (((d >> 15) & 0x1u) ? 255u : 0u) : 255u;
		}
		break;
	case D3DFMT_A16B16G16R16F:
		if(avail >= 8){
			unsigned short h[4];
			memcpy(h, src, 8);
			rgba[0] = bldFloatToByte(bldHalfToFloat(h[0]));
			rgba[1] = bldFloatToByte(bldHalfToFloat(h[1]));
			rgba[2] = bldFloatToByte(bldHalfToFloat(h[2]));
			rgba[3] = bldFloatToByte(bldHalfToFloat(h[3]));
		}
		break;
	case D3DFMT_A32B32G32R32F:
		if(avail >= 16){
			float f[4];
			memcpy(f, src, 16);
			rgba[0] = bldFloatToByte(f[0]);
			rgba[1] = bldFloatToByte(f[1]);
			rgba[2] = bldFloatToByte(f[2]);
			rgba[3] = bldFloatToByte(f[3]);
		}
		break;
	default:
		break;	// unknown format: px stays (0,0,0,0) and fmt is reported
	}
}

// SEH-contained single-handle cleanup for the readback paths (POD-only, so a
// fault inside a torn-down device's Release cannot crash the render thread,
// and one faulting Release never skips the remaining handles).
static void
bldReleaseSafe(IUnknown *p)
{
	if(p == NULL)
		return;
	__try {
		p->Release();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

static void
bldUnlockSafe(IDirect3DSurface9 *s)
{
	if(s == NULL)
		return;
	__try {
		s->UnlockRect();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// 1x1 readback of the CURRENT render target at (x,y). POD-only body: the
// __try/__except containment lives here so the callers (which have C++
// objects in scope) never need a __try themselves.
static BldPSReadback
bldPSReadback1x1(int x, int y)
{
	BldPSReadback out;
	memset(&out, 0, sizeof(out));
	out.x = x;
	out.y = y;
	out.stage = -1;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL)
		return out;
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *smallRT = NULL;
	IDirect3DSurface9 *sys = NULL;
	IDirect3DTexture9 *smallTex = NULL;
	D3DSURFACE_DESC desc;
	D3DLOCKED_RECT lr;
	RECT srcRect;
	unsigned char raw[16];
	int rawBytes = 0;
	int locked = 0;
	D3DFORMAT fmt = D3DFMT_UNKNOWN;
	memset(&desc, 0, sizeof(desc));
	memset(&lr, 0, sizeof(lr));
	memset(raw, 0, sizeof(raw));
	srcRect.left = srcRect.top = srcRect.right = srcRect.bottom = 0;
	__try {
		out.stage = 1;
		if(FAILED(dev->GetRenderTarget(0, &rt)) || rt == NULL)
			__leave;
		out.stage = 2;
		if(FAILED(rt->GetDesc(&desc)))
			__leave;
		if(x < 0) x = 0;
		if(y < 0) y = 0;
		if(x >= (int)desc.Width) x = (int)desc.Width - 1;
		if(y >= (int)desc.Height) y = (int)desc.Height - 1;
		out.x = x;
		out.y = y;
		out.stage = 3;
		if(FAILED(dev->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET, desc.Format,
		                            D3DPOOL_DEFAULT, &smallTex, NULL)) || smallTex == NULL)
			__leave;
		out.stage = 4;
		if(FAILED(smallTex->GetSurfaceLevel(0, &smallRT)) || smallRT == NULL)
			__leave;
		srcRect.left = x; srcRect.top = y; srcRect.right = x + 1; srcRect.bottom = y + 1;
		out.stage = 5;
		out.hr = (int)dev->StretchRect(rt, &srcRect, smallRT, NULL, D3DTEXF_POINT);
		if(FAILED((HRESULT)out.hr))
			__leave;
		out.stage = 6;
		if(FAILED(dev->CreateOffscreenPlainSurface(1, 1, desc.Format, D3DPOOL_SYSTEMMEM,
		                                          &sys, NULL)) || sys == NULL)
			__leave;
		out.stage = 7;
		out.hr = (int)dev->GetRenderTargetData(smallRT, sys);
		if(FAILED((HRESULT)out.hr))
			__leave;
		out.stage = 8;
		if(FAILED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY)) || lr.pBits == NULL)
			__leave;
		locked = 1;
		fmt = desc.Format;
		rawBytes = (int)lr.Pitch;
		if(rawBytes > (int)sizeof(raw)) rawBytes = (int)sizeof(raw);
		if(rawBytes > 0)
			memcpy(raw, lr.pBits, (size_t)rawBytes);
		sys->UnlockRect();
		locked = 0;
		lr.pBits = NULL;
		out.hr = 0;
		out.stage = 0;
		out.ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		out.ok = 0;
		out.stage = 9;
	}
	// Fault-path cleanup: a lock still held is released before the surface,
	// and every Release is SEH-contained (torn-down device).
	if(locked)
		bldUnlockSafe(sys);
	bldReleaseSafe(sys);
	bldReleaseSafe(smallRT);
	bldReleaseSafe(smallTex);
	bldReleaseSafe(rt);
	if(out.ok)
		bldDecodePixel(fmt, raw, rawBytes, out.rgba);
	return out;
}


void
bldPSProbe(const BldPSProbeArgs &a)
{
	if(!config || !config->postfxDumpDebug)
		return;
	if(s_bldPSReadbacks >= BLD_PS_READBACK_MAX)
		return;
	// At most ONE stall per frame (N = 1): GetRenderTargetData flushes the
	// whole pipeline, so a multi-mesh frame must not read back per mesh.
	const unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(s_bldPSReadbackFrame == frame)
		return;
	// Main camera only (same gate as the depth prepass): a reflection or
	// spheremap pass draws into its own RT and its pixel is irrelevant.
	if(gRenderingSpheremap || Scene.camera == NULL ||
	   (RwCamera*)RWSRCGLOBAL(curCamera) != Scene.camera)
		return;
	if(a.atomic == NULL || a.wvp == NULL)
		return;

	D3DVIEWPORT9 vp;
	int vx = 0, vy = 0, vw = 0, vh = 0;
	if(d3d9device && SUCCEEDED(d3d9device->GetViewport(&vp))){
		vx = (int)vp.X;
		vy = (int)vp.Y;
		vw = (int)vp.Width;
		vh = (int)vp.Height;
	}
	int px = vx + vw / 2;
	int py = vy + vh / 2;
	// Project the bounding-sphere centre with the SAME WVP the draw used.
	// Row-vector convention (see BldPSProbeArgs::wvp): clip.x = x*M[0] +
	// y*M[4] + z*M[8] + M[12]. A centre behind the camera (w <= 0) or outside
	// the frustum keeps the viewport centre.
	const RwV3d &c = a.atomic->boundingSphere.center;
	const float *m = a.wvp;
	const float clipW = c.x*m[3] + c.y*m[7] + c.z*m[11] + m[15];
	if(clipW > 1e-6f){
		const float clipX = c.x*m[0] + c.y*m[4] + c.z*m[8] + m[12];
		const float clipY = c.x*m[1] + c.y*m[5] + c.z*m[9] + m[13];
		const float nx = clipX / clipW;
		const float ny = clipY / clipW;
		if(nx > -1.5f && nx < 1.5f && ny > -1.5f && ny < 1.5f){
			px = vx + (int)((nx * 0.5f + 0.5f) * (float)vw);
			py = vy + (int)((0.5f - ny * 0.5f) * (float)vh);
		}
	}
	if(px < vx) px = vx;
	if(py < vy) py = vy;
	if(vw > 0 && px >= vx + vw) px = vx + vw - 1;
	if(vh > 0 && py >= vy + vh) py = vy + vh - 1;

	const BldPSReadback rb = bldPSReadback1x1(px, py);
	s_bldPSReadbacks++;
	s_bldPSReadbackFrame = frame;

	// Draw state, read from the DEVICE (the authority, same as [BldBlack]).
	DWORD devBlend = 0, devSrc = 0, devDst = 0, devZw = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZw);
	}
	char c4s[48], c24s[48];
	if(a.c4 != NULL)
		snprintf(c4s, sizeof(c4s), "(%.3f,%.3f,%.3f)", a.c4[0], a.c4[1], a.c4[2]);
	else
		strncpy(c4s, "n/a", sizeof(c4s));
	c4s[sizeof(c4s) - 1] = '\0';
	if(a.c24 != NULL)
		snprintf(c24s, sizeof(c24s), "(%.3f,%.3f,%.3f)", a.c24[0], a.c24[1], a.c24[2]);
	else
		strncpy(c24s, "n/a", sizeof(c24s));
	c24s[sizeof(c24s) - 1] = '\0';

	dbglog("[BldPS] px=(%u,%u,%u,%u) c4=%s c24=%s tcAmb=(%.3f,%.3f,%.3f) ibl=%d "
	       "dedupe(bind=%u const=%u tex=%u) ps=%p pipe=%s probe=%d/%d at=(%d,%d) "
	       "rtStage=%d hr=0x%08X blend(dev=%u src=%u dst=%u) zw=%u atomic=%p",
	       rb.rgba[0], rb.rgba[1], rb.rgba[2], rb.rgba[3],
	       c4s, c24s,
	       (float)CTimeCycle_GetAmbientRed(),
	       (float)CTimeCycle_GetAmbientGreen(),
	       (float)CTimeCycle_GetAmbientBlue(),
	       a.iblBound,
	       a.dBind, a.dConst, a.dTex, a.ps, a.pipe,
	       s_bldPSReadbacks, BLD_PS_READBACK_MAX,
	       rb.x, rb.y, rb.stage, (unsigned)rb.hr,
	       (unsigned)devBlend, (unsigned)devSrc, (unsigned)devDst,
	       (unsigned)devZw, (void*)a.atomic);
}

// ---------------------------------------------------------------------------
// [BldPS] sphere-pipe one-shot probe (Q31).
// -----------------------------------------------------------------------------
// Row 91: "[BldBlack] pipe=sphere verdict=unknown" - the sphere route has no
// texture-alpha classifier (tac=-1), so black-tex is structurally unreachable
// and its verdict can only ever be unknown even with healthy inputs. The only
// output proof was the [BldPS] readback above, which is gated on
// postfxDumpDebug and is never called by the sphere callback. This probe
// closes that gap WITHOUT postfxDumpDebug:
//   * first 3 sphere-pipe draws per session (own budget, separate from the
//     postfxDumpDebug probe's BLD_PS_READBACK_MAX=6 cap, which stays intact),
//   * at most one readback per frame (GetRenderTargetData is a full stall),
//   * requires a live device and camera; viewport-centre pixel (the sphere VS
//     c0-c3 is a world matrix, not a WVP, so no bounding-sphere projection),
//   * same 1x1 StretchRect + SEH-contained readback helper as [BldPS].
// px proves whether the sphere shader wrote non-black into the spheremap RT.
// ---------------------------------------------------------------------------
static const int BLD_PS_SPHERE_MAX = 3;
static int s_bldPSSphereProbes = 0;
static unsigned int s_bldPSSphereFrame = 0xFFFFFFFFu;

void
bldPSProbeSphere(const BldPSProbeArgs &a)
{
	if(s_bldPSSphereProbes >= BLD_PS_SPHERE_MAX)
		return;
	if(d3d9device == NULL || RWSRCGLOBAL(curCamera) == NULL)
		return;
	if(config == NULL)
		return;
	// Gated on the same diagnostics level as every other receipt: at
	// diagLevel>=1 (throttled/silenced) the one-shot proof is not spent.
	if(config->diagLevel > 0)
		return;
	const unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(s_bldPSSphereFrame == frame)
		return;	// one stall per frame at most

	D3DVIEWPORT9 vp;
	int vx = 0, vy = 0, vw = 0, vh = 0;
	if(SUCCEEDED(d3d9device->GetViewport(&vp))){
		vx = (int)vp.X;
		vy = (int)vp.Y;
		vw = (int)vp.Width;
		vh = (int)vp.Height;
	}
	int px = vx + vw / 2;
	int py = vy + vh / 2;
	if(px < vx) px = vx;
	if(py < vy) py = vy;

	const BldPSReadback rb = bldPSReadback1x1(px, py);
	s_bldPSSphereProbes++;
	s_bldPSSphereFrame = frame;

	DWORD devBlend = 0, devSrc = 0, devDst = 0, devZw = 0;
	d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
	d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
	d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
	d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZw);
	char c4s[48], c24s[48];
	if(a.c4 != NULL)
		snprintf(c4s, sizeof(c4s), "(%.3f,%.3f,%.3f)", a.c4[0], a.c4[1], a.c4[2]);
	else
		strncpy(c4s, "n/a", sizeof(c4s));
	c4s[sizeof(c4s) - 1] = '\0';
	if(a.c24 != NULL)
		snprintf(c24s, sizeof(c24s), "(%.3f,%.3f,%.3f)", a.c24[0], a.c24[1], a.c24[2]);
	else
		strncpy(c24s, "n/a", sizeof(c24s));
	c24s[sizeof(c24s) - 1] = '\0';

	dbglog("[BldPS] px=(%u,%u,%u,%u) c4=%s c24=%s tcAmb=(%.3f,%.3f,%.3f) ibl=%d "
	       "dedupe(bind=%u const=%u tex=%u) ps=%p pipe=sphere probe=%d/%d at=(%d,%d) "
	       "rtStage=%d hr=0x%08X blend(dev=%u src=%u dst=%u) zw=%u atomic=%p",
	       rb.rgba[0], rb.rgba[1], rb.rgba[2], rb.rgba[3],
	       c4s, c24s,
	       (float)CTimeCycle_GetAmbientRed(),
	       (float)CTimeCycle_GetAmbientGreen(),
	       (float)CTimeCycle_GetAmbientBlue(),
	       a.iblBound,
	       a.dBind, a.dConst, a.dTex, a.ps,
	       s_bldPSSphereProbes, BLD_PS_SPHERE_MAX,
	       rb.x, rb.y, rb.stage, (unsigned)rb.hr,
	       (unsigned)devBlend, (unsigned)devSrc, (unsigned)devDst,
	       (unsigned)devZw, (void*)a.atomic);
}
// [Tree] TAC field: the classifier verdict and the alpha-test decision this
// draw will take from it, printed ONCE per distinct texture (the receipt is
// already throttled, but repeated foliage would re-print the same verdict
// every window and bury the change). Direct-mapped 8-slot memo keyed on the
// texture pointer, same idea as the classifier cache above. refDec:
//   entry   - TAC_CUTOUT and the entry func/ref already implements the mask
//             (the material's own threshold is kept: this is the fix)
//   force96 - TAC_CUTOUT and the entry test cannot be a cutout, so the
//             GREATER@0x60 fallback is forced
//   always  - TAC_OPAQUE: the test is bypassed (alpha behaves as 1)
//   treePS  - the TreeAlpha PS is bound and owns the clip via its c1 contract
//   blend   - TAC_FADED: the entry test/blend is left alone
//   legacy  - TAC_UNKNOWN: unclassified, the legacy decision stands
static void
bldTreeTacReceipt(RwTexture *tex, int tacClass, void *ps,
                  RwUInt32 rwFn, RwUInt32 rwRef, char *out, size_t outSize)
{
	static RwTexture *s_treeTacTex[8];
	static RwRaster *s_treeTacRas[8];
	if(!tex || tacClass < 0){
		snprintf(out, outSize, "-");
		return;
	}
	const int slot = (int)(((uintptr_t)tex >> 4) & 7);
	// Same identity as the classifier (texture AND raster): a texture whose
	// raster was swapped reclassifies and must re-print.
	if(s_treeTacTex[slot] == tex && s_treeTacRas[slot] == tex->raster){
		snprintf(out, outSize, "-");	// verdict already printed for this texture
		return;
	}
	s_treeTacTex[slot] = tex;
	s_treeTacRas[slot] = tex->raster;
	const bool treePS = (ps == GetTreeAlphaPS());
	const char *dec;
	switch(tacClass){
	case TAC_CUTOUT:
		dec = treePS ? "treePS"
		    : buildingPipe_cutoutEntryTestKeepsMask(rwFn, rwRef) ? "entry"
		    : "force96";
		break;
	case TAC_OPAQUE:	dec = treePS ? "treePS" : "always";	break;
	case TAC_FADED:		dec = "blend";				break;
	default:		dec = "legacy";				break;
	}
	snprintf(out, outSize, "%d refDec=%s(rwFn=%u rwRef=%u)", tacClass, dec,
	         (unsigned)rwFn, (unsigned)rwRef);
}
// ---------------------------------------------------------------------------
// "Effectively black" draw test for the [BldBlack] receipt - one throttled
// line per window, SILENT unless the draw can only come out black:
//   * stage 0 has no sampleable texture (binds NULL/white), or
//   * the material colour the shader receives is black (multiplies the whole
//     surface to 0), or
//   * the RAW ambient chain (before bldFloorAmbient) collapsed - the
//     screenshot class: giant uniform (2,2,2) masses in daylight, where the
//     ambient term is the only one left for baked-prelight assets.
// matCol is the EFFECTIVE colour (the caller passes white when the upload
// branch substitutes it, e.g. rpGEOMETRYMODULATEMATERIALCOLOR clear) - judging
// the raw material there reported draws that cannot be black.
// SA ships diffuse==0 with the lighting baked into vertex colours, so
// surfaceProps.diffuse is NOT part of the test (the c20 helper boosts the
// prelight scale for it); the VS colour floor in bldReceiptWhy covers it.
// Returns the tag of the test that fired (NULL = healthy) so the receipt can
// say WHICH black it is instead of only that one fired.
// ---------------------------------------------------------------------------
const char *
bldBlackReason(const RwRGBAReal &rawAmb, const RpMaterial *material, const RwRGBA &matCol)
{
	if(material == NULL)
		return "nomat";
	// Stage 0 binds NULL when neither the texture nor the white fallback can
	// resolve to a D3D9 texture (bldTexBindsNull mirrors bldSetTexture).
	if(bldTexBindsNull(material->texture))
		return "notex";
	const float matLum = (0.2126f*matCol.red + 0.7152f*matCol.green +
	                      0.0722f*matCol.blue) * (1.0f/255.0f);
	if(matLum < 1e-3f)
		return "mat";
	if(0.2126f*rawAmb.red + 0.7152f*rawAmb.green + 0.0722f*rawAmb.blue < 0.01f)
		return "amb";
	return NULL;
}
// ---------------------------------------------------------------------------
// [BldBlack] discriminator: the VS colour floor of ONE mesh.
//
// main_building's base is baseColor = diffuseTex * IN.color, and IN.color is
// already saturated in the vertex shader, so a mesh whose interpolated colour
// is ~0 renders black no matter how healthy the texture or the ambient upload
// is. buildingPBRVS.hlsl builds it (fix B headroom + F-Y1 0.90 ceiling) as
//   saturate(min(prelight*surfDiff, 0.90)
//            + min(ambient*surfAmb + sum(l*directCol*surfLightScale),
//                  head*head/max(add, 1e-7))) * matCol      (head = 1 - pre)
// and the model below mirrors BOTH new terms with the live-light sum dropped:
//   * the0.90 ceiling keeps vsLum honest - the old plain sum reported a flat
//     vsLum max of 1.0000 for every full-prelight mesh the shader now renders
//     at <= ~0.95 (the degenerate pre=1.0 plates F-Y1 exists to fix);
//   * the harmonic min() with lights dropped stays exact for every near-black
//     verdict (the ONLY thing this floor's maxLum < 1e-3 test asks): while
//     add fits head the law returns the plain sum, and that is the whole
//     sub-1e-3 regime - so black detection is unchanged while the bright end
//     stops over-reporting. (The light sum can no longer be called a strict
//     lower bound once compression engages at add > head; it is an estimate
//     of the draw's real colour with the unfavourable-to-black term dropped,
//     which is all the verdict consumes.)
// Dropping the live-light sum therefore still answers the question "can this
// draw be black even with a sampleable texture and a non-black ambient?". The
// day/night weights mirror setDnParams (same clamps, same no-extra-colours
// force) so the estimate describes the constants the draw really used.
// Bounded: at most 64 vertices, strided, and only from the throttled receipt
// path - never per mesh.
// ---------------------------------------------------------------------------
RwRGBA *GetInstVertexColors(RpGeometry *geometry);	// defined below
RwRGBA *GetInstExtraColors(RpGeometry *geometry);	// defined below


BldVSColor
bldVSColorFloor(RpAtomic *atomic, const RwRGBAReal &amb, float surfAmb,
                float surfDiff, const RwRGBA &matCol)
{
	BldVSColor out;
	out.minLum = 1.0f;
	out.maxLum = 0.0f;
	out.sampled = 0;
	float balance = CCustomBuildingDNPipeline__m_fDNBalanceParam;
	if(balance < 0.0f) balance = 0.0f;
	if(balance > 1.0f) balance = 1.0f;
	out.dayW = 1.0f - balance;
	out.nightW = balance;
	if(atomic && atomic->pipeline && atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID){
		out.dayW = 0.0f;
		out.nightW = 1.0f;
	}
	RpGeometry *geo = atomic ? atomic->geometry : NULL;
	if(!geo)
		return out;
	RwRGBA *day = GetInstVertexColors(geo);
	if(!day)
		return out;	// no prelight source: unknown, never claim black
	RwRGBA *night = GetInstExtraColors(geo);
	if(night == NULL)
		night = day;	// DNInstance_PS2 uploads the day colours twice
	const float mR = matCol.red   * (1.0f/255.0f);
	const float mG = matCol.green * (1.0f/255.0f);
	const float mB = matCol.blue  * (1.0f/255.0f);
	// Mirror buildingPipe_uploadSurfProps EXACTLY: c20.z is NOT the raw
	// diffuse - the uploader forces it to 1.0 for the SA baked-lighting
	// convention (diffuse==0, lighting in the vertex prelight). Using the raw
	// value here multiplied the prelight term by 0 and reported a false black
	// for exactly the assets this floor is meant to judge. c20.y (the dynamic
	// light scale) keeps the raw diffuse and is dropped with the light sum.
	const float prelightScale = surfDiff < 1e-4f ? 1.0f : surfDiff;
	const int nv = (int)geo->numVertices;
	const int step = nv > 64 ? nv / 64 : 1;
	for(int i = 0; i < nv; i += step){
		const float pr = (day[i].red   * out.dayW + night[i].red   * out.nightW) * (1.0f/255.0f);
		const float pg = (day[i].green * out.dayW + night[i].green * out.nightW) * (1.0f/255.0f);
		const float pb = (day[i].blue  * out.dayW + night[i].blue  * out.nightW) * (1.0f/255.0f);
		// F-Y1 + fix-B mirror of buildingPBRVS:130-146 (lights dropped, as
		// always): pre = min(saturate(prelight*prelightScale), 0.90) so the
		// headroom head = 1 - pre is always >= 0.10, then the same harmonic
		// min(add, head*head/max(add, 1e-7)) the shader applies. Plumbs the
		// 0.90 ceiling into vsLum so [BldBlack] cannot over-report the old
		// flat 1.0000 max for full-prelight meshes the shader now renders at
		// <= ~0.95 (sub-ceiling prelight + fitting ambient = the exact old
		// value; near-black inputs = the exact old value, verdict unchanged).
		const float preR = min(max(0.0f, pr*prelightScale), 0.90f);
		const float addR = amb.red  * surfAmb;
		const float headR = 1.0f - preR;
		const float r = min(1.0f, max(0.0f, preR + min(addR, headR * headR / max(addR, 1e-7f)))) * mR;
		const float preG = min(max(0.0f, pg*prelightScale), 0.90f);
		const float addG = amb.green* surfAmb;
		const float headG = 1.0f - preG;
		const float g = min(1.0f, max(0.0f, preG + min(addG, headG * headG / max(addG, 1e-7f)))) * mG;
		const float preB = min(max(0.0f, pb*prelightScale), 0.90f);
		const float addB = amb.blue * surfAmb;
		const float headB = 1.0f - preB;
		const float b = min(1.0f, max(0.0f, preB + min(addB, headB * headB / max(addB, 1e-7f)))) * mB;
		const float lum = 0.2126f*r + 0.7152f*g + 0.0722f*b;
		if(out.sampled == 0 || lum < out.minLum) out.minLum = lum;
		if(lum > out.maxLum) out.maxLum = lum;
		out.sampled++;
	}
	return out;
}

// Cheap "cannot be black" pre-filter for the VS colour floor scan: the VS
// colour is saturate(min(prelight*prelightScale, 0.90) + harmonic(ambient*
// surfAmb + lights))*matCol (F-Y1 + fix B) and while the additive fits its
// headroom - which is the entire sub-1e-3 regime this filter cares about -
// the law returns the plain sum, so min(1, ambient*surfAmb)*matCol is still
// a per-channel LOWER bound for EVERY vertex. A bright bound proves the scan
// cannot find a black vertex without reading a single colour.
bool
bldVSFloorNeeded(const RwRGBAReal &amb, float surfAmb, const RwRGBA &matCol)
{
	const float r = min(1.0f, amb.red   * surfAmb) * (matCol.red   * (1.0f/255.0f));
	const float g = min(1.0f, amb.green * surfAmb) * (matCol.green * (1.0f/255.0f));
	const float b = min(1.0f, amb.blue  * surfAmb) * (matCol.blue  * (1.0f/255.0f));
	return 0.2126f*r + 0.7152f*g + 0.0722f*b < 1e-3f;
}

// Full black verdict of the receipt: the material-side tests (bldBlackReason)
// plus the two draw-side ones the old material-only verdict never checked -
// surfAmb AND surfDiff both ~0 ("starved") and the bounded VS colour floor
// ("vs": prelight ~0 with ambient*surfAmb ~0 draws black with a sampleable
// texture, a white matCol and a healthy ambient). Returns the fired tag or
// NULL; effAmb/effDiff/effCol are the values the shader really receives.
const char *
bldReceiptWhy(const RwRGBAReal &rawAmb, const RpMaterial *material, const RwRGBA &effCol,
              float effAmb, float effDiff, const BldVSColor &vc)
{
	const char *why = bldBlackReason(rawAmb, material, effCol);
	if(why)
		return why;
	if(effAmb <= 1e-4f && effDiff <= 1e-4f)
		return "starved";
	if(vc.sampled > 0 && vc.maxLum < 1e-3f)
		return "vs";
	return NULL;
}
// ---------------------------------------------------------------------------
// [BldBlack] classification verdict (row 41): the probe/sample lines used to
// print why=probe when no existing test fired, which is not a classification.
// This maps the values the receipt ALREADY holds into a bounded taxonomy -
// no readback, no device query, no extra per-draw work outside the throttled
// receipt path:
//   material-zero - provable zero material output: the effective matCol rgb
//                   luminance is ~0 (multiplies the whole VS colour), or the
//                   diffuse scale is 0 AND the VS colour floor is ~0 (surfD==0
//                   alone is the SA baked-lighting convention - the c20 upload
//                   forces the prelight scale to 1.0 for it - so it is only
//                   material-zero when the prelight floor is proven zero too),
//                   or the surface props are starved AND the floor is ~0.
//   no-texture    - stage 0 cannot be given a sampleable texture (effective
//                   tex NULL / rasterless / no D3D9 texture), so the sample is
//                   black in every building shader.
//   ambient-zero  - the FINAL ambient uploaded to the draw (after the floor)
//                   is ~0; written as !(lum >= 0.01) so NaN is caught too (NaN
//                   propagates as black in SM3.0).
//   black-tex     - ONLY when the texture-alpha classifier PROVED the texture
//                   fully opaque (TAC_OPAQUE: the surface is covered, so a
//                   black silhouette is the texel rgb) AND the diffuse path is
//                   proven healthy (nonzero diffuse, or the diffuse==0
//                   convention with a healthy prelight floor). Without both,
//                   the texel content is not provable and the line stays
//                   unknown.
//   unknown       - no provable factor: exactly the class-A signature (clean
//                   inputs), which means overlay/volume/PS output - not a
//                   material zero.
// Precedence follows bldReceiptWhy (no-texture, material-zero, ambient-zero)
// so a line's why= fired test and verdict= never contradict each other.
// ---------------------------------------------------------------------------
const char *
bldBlackVerdictName(int verdict)
{
	switch(verdict){
	case BLD_BLACK_MATERIAL_ZERO:	return "material-zero";
	case BLD_BLACK_NO_TEXTURE:	return "no-texture";
	case BLD_BLACK_AMBIENT_ZERO:	return "ambient-zero";
	case BLD_BLACK_BLACK_TEX:	return "black-tex";
	default:			return "unknown";
	}
}

int
bldBlackVerdict(const RwRGBAReal &finalAmb, const RpMaterial *material,
                const RwRGBA &effCol, float effAmb, float effDiff, int tac,
                RwTexture *effTex, bool effD3dValid, const BldVSColor &vc)
{
	if(material == NULL)
		return BLD_BLACK_UNKNOWN;
	// no-texture: effective tex is NULL when neither the material texture nor
	// the white fallback resolves to a sampleable D3D9 texture (the same test
	// bldBlackReason's "notex" fires on).
	if(effTex == NULL || effTex->raster == NULL || !effD3dValid)
		return BLD_BLACK_NO_TEXTURE;
	// material-zero: matCol rgb ~0 multiplies the whole VS colour to zero.
	const float matLum = (0.2126f*effCol.red + 0.7152f*effCol.green +
	                      0.0722f*effCol.blue) * (1.0f/255.0f);
	if(matLum < 1e-3f)
		return BLD_BLACK_MATERIAL_ZERO;
	// surfD==0 (or surfA==surfD==0) is material-zero only with a proven-zero
	// VS colour floor (prelight ~0): diff==0 alone is the baked-lighting
	// convention, not a black surface.
	if((effDiff <= 1e-4f || effAmb <= 1e-4f) && vc.sampled > 0 && vc.maxLum < 1e-3f)
		return BLD_BLACK_MATERIAL_ZERO;
	// ambient-zero: the final ambient the draw uploads is ~0.
	const float ambLum = 0.2126f*finalAmb.red + 0.7152f*finalAmb.green +
	                     0.0722f*finalAmb.blue;
	if(!(ambLum >= 0.01f))
		return BLD_BLACK_AMBIENT_ZERO;
	// black-tex: texture proven fully opaque by the alpha classifier AND a
	// healthy diffuse path (nonzero diffuse, or self-consistent prelight
	// floor). Otherwise the texel rgb is not provable -> unknown.
	const bool diffProved = effDiff > 1e-4f || (vc.sampled > 0 && vc.maxLum >= 1e-3f);
	if(tac == TAC_OPAQUE && diffProved)
		return BLD_BLACK_BLACK_TEX;
	return BLD_BLACK_UNKNOWN;
}

// ---------------------------------------------------------------------------
// [BldBlackSum] bounded per-pipe verdict counters (row 41). Every logged
// [BldBlack] line bumps exactly one counter (only on the already-throttled
// receipt path - zero per-draw cost). One summary block per throttle window
// (the same g_diagLevel-aware 2 s throttle as every other receipt), one line
// per pipe that has classified at least one draw; counts are cumulative for
// the process. Worst case: 6 lines per window, never per draw.
// ---------------------------------------------------------------------------
enum {
	BLD_BLACK_PIPE_PS2 = 0, BLD_BLACK_PIPE_IV, BLD_BLACK_PIPE_XBOX,
	BLD_BLACK_PIPE_SPHERE, BLD_BLACK_PIPE_INTERIOR, BLD_BLACK_PIPE_PBR,
	BLD_BLACK_PIPE_COUNT
};
static const char *const s_bldBlackSumName[BLD_BLACK_PIPE_COUNT] = {
	"ps2", "iv", "xbox", "sphere", "interior", "pbr"
};
static unsigned int s_bldBlackSum[BLD_BLACK_PIPE_COUNT][BLD_BLACK_VERDICT_COUNT];

void
bldBlackSumCount(const char *pipe, int verdict)
{
	if(pipe == NULL || verdict < 0 || verdict >= BLD_BLACK_VERDICT_COUNT)
		return;
	for(int p = 0; p < BLD_BLACK_PIPE_COUNT; p++){
		if(_stricmp(s_bldBlackSumName[p], pipe) == 0){
			s_bldBlackSum[p][verdict]++;
			return;
		}
	}
}

// Own 2 s window instead of dbglog_throttle("BldBlackSum"): the shared
// 64-slot throttle hash maps "BldBlackSum" onto the same slot as the vehicle
// pipe's "VehIV" receipt, which fires every window while the IV vehicle pipe
// is active and starved this summary after the first two blocks in the
// 2026-12-24 09:55 IV run ([BldBlack] 156 lines vs [BldBlackSum] 3 blocks).
// Bounded exactly as before: one summary block per pipe per 2 s window,
// fixed storage, no device work.
enum { BLD_BLACK_SUM_WIN_MS = 2000 };
static DWORD s_bldBlackSumTick = 0;

void
bldBlackSumLog(void)
{
	const DWORD now = GetTickCount();
	if(s_bldBlackSumTick != 0 &&
	   (DWORD)(now - s_bldBlackSumTick) < BLD_BLACK_SUM_WIN_MS)
		return;
	s_bldBlackSumTick = now;
	for(int p = 0; p < BLD_BLACK_PIPE_COUNT; p++){
		unsigned int n = 0;
		for(int v = 0; v < BLD_BLACK_VERDICT_COUNT; v++)
			n += s_bldBlackSum[p][v];
		if(n == 0)
			continue;
		dbglog("[BldBlackSum] pipe=%s n=%u material-zero=%u no-texture=%u "
		       "ambient-zero=%u black-tex=%u unknown=%u",
		       s_bldBlackSumName[p], n,
		       s_bldBlackSum[p][BLD_BLACK_MATERIAL_ZERO],
		       s_bldBlackSum[p][BLD_BLACK_NO_TEXTURE],
		       s_bldBlackSum[p][BLD_BLACK_AMBIENT_ZERO],
		       s_bldBlackSum[p][BLD_BLACK_BLACK_TEX],
		       s_bldBlackSum[p][BLD_BLACK_UNKNOWN]);
	}
}
// ---------------------------------------------------------------------------
// [BldBlack] receipt for the legacy building callbacks (PS2/GTAIV, Xbox,
// Sphere) - same fields as the PBR receipt at the bottom of the file.
//
// Why: the PBR-only receipt emitted ZERO lines in the GTAIV/PS2 sessions where
// 84-95% of frames were black - the Switch dispatched the PS2 callback, so the
// one receipt that existed never ran. These callbacks log a bounded,
// unconditional probe (liveness for the callback), then throttled verdict
// lines.
//
// Probe cadence (Dec 23 logs): the probe used to spend BLD_LEGACY_RECEIPT_DRAWS
// (8) lines PER PIPE PER FRAME, so ordinary healthy textures (ws_garagedoor2_
// green, wall1, ...) produced 79.5k-134k "[BldBlack] why=probe probe=1" lines
// per run and flooded the log (and FPS). The probe is now:
//   * BLD_LEGACY_RECEIPT_PROBES unconditional lines per pipe per PROCESS -
//     enough to prove each callback runs, independent of frame timing, and
//     never re-armed per frame (PBR/DoorWall session-budget doctrine), then
//   * at most ONE probe line per pipe per throttle window (2 s, g_diagLevel-
//     aware via dbglog_throttle) - ~2 lines/s across all four pipes.
// Every logged line still carries the SAME why=/probe= fields. In addition,
// each distinct effective texture name prints ONE definitive [BldTex] receipt
// (name fmt matCol c4 d3d), so the per-texture identity survives the sparser
// probe cadence without repeating itself.
//
// PS c24: none of these callbacks uploads it ('-' in the line; the PBR cb and
// TreeAlpha_Upload do). VS c4 carries the ambient (floored - the same value
// every building pipe uploads). `ps=` shows the bound PS, so a line with the
// TreeAlpha PS is the only case where c24 matters here.
// ---------------------------------------------------------------------------
static const int BLD_LEGACY_RECEIPT_PROBES = 4;	// per pipe, whole process
static const char *const s_bldRcptName[BLD_RCPT_COUNT] = { "ps2", "xbox", "sphere", "interior" };
static const char *const s_bldRcptProbeTag[BLD_RCPT_COUNT] = {
	"BldBlackProbePs2", "BldBlackProbeXbox", "BldBlackProbeSphere", "BldBlackProbeInterior"
};
static int s_bldRcptProbes[BLD_RCPT_COUNT] = { 0, 0, 0, 0 };

static bool
bldLegacyReceiptProbe(int pipeId)
{
	if(pipeId < 0 || pipeId >= BLD_RCPT_COUNT)
		return false;
	if(s_bldRcptProbes[pipeId] < BLD_LEGACY_RECEIPT_PROBES){
		s_bldRcptProbes[pipeId]++;
		return true;
	}
	// Per-pipe tag: each active pipe keeps its liveness probe, and the
	// throttle respects g_diagLevel (>=1 10 s, >=2 silent).
	return dbglog_throttle(s_bldRcptProbeTag[pipeId]);
}

// ---------------------------------------------------------------------------
// [BldTex] definitive per-distinct-texture receipt.
// One line per distinct effective texture NAME per process:
//   [BldTex] name='...' fmt=N matCol=r,g,b,a c4=(r,g,b) d3d=ptr
// Direct-mapped table (POD, zero-init - no thread-safe local static init in
// this build). Keyed on the name text, not the RwTexture pointer, so a
// streamed reload of the same texture does not reprint. Only called from the
// already-gated receipt path, so it cannot flood: even a hash collision can
// only print once per gated [BldBlack] line.
// ---------------------------------------------------------------------------
static const int BLD_TEX_RCPT_SLOTS = 256;
struct BldTexRcptSlot {
	RwTexture *tex;
	RwRaster *ras;
	char name[28];
};
static BldTexRcptSlot s_bldTexRcpt[BLD_TEX_RCPT_SLOTS];

static bool
bldTexReceiptFirst(RwTexture *tex)
{
	const char *name = (tex && tex->name[0]) ? tex->name : (tex ? "(white)" : "(none)");
	unsigned h = 2166136261u;
	for(const unsigned char *p = (const unsigned char*)name; *p; p++){
		h ^= *p;
		h *= 16777619u;
	}
	BldTexRcptSlot &slot = s_bldTexRcpt[h % (unsigned)BLD_TEX_RCPT_SLOTS];
	if(slot.name[0] && _stricmp(slot.name, name) == 0)
		return false;	// verdict already printed for this name
	slot.tex = tex;
	slot.ras = tex ? tex->raster : NULL;
	_snprintf(slot.name, sizeof(slot.name), "%s", name);
	slot.name[sizeof(slot.name) - 1] = '\0';
	return true;
}

static void
bldLogTexReceipt(RwTexture *effTex, IDirect3DTexture9 *effD3d,
                 const RwRGBA &effCol, const RwRGBAReal &upAmb)
{
	if(!bldTexReceiptFirst(effTex))
		return;
	int fmt = 0;
	if(effD3d){
		D3DSURFACE_DESC desc;
		memset(&desc, 0, sizeof(desc));
		if(SUCCEEDED(effD3d->GetLevelDesc(0, &desc)))
			fmt = (int)desc.Format;
	}
	const char *name = (effTex && effTex->name[0]) ? effTex->name : (effTex ? "(white)" : "(none)");
	dbglog("[BldTex] name='%s' fmt=%d matCol=%u,%u,%u,%u c4=(%.4f,%.4f,%.4f) d3d=%p",
	       name, fmt,
	       (unsigned)effCol.red, (unsigned)effCol.green,
	       (unsigned)effCol.blue, (unsigned)effCol.alpha,
	       upAmb.red, upAmb.green, upAmb.blue,
	       (void*)effD3d);
}

void
bldLegacyReceipt(const BldReceiptArgs &a)
{
	if(a.material == NULL)
		return;
	// Hardening: the pipe id indexes s_bldRcptName[] below; an out-of-range
	// value would read past the table. Refuse it instead.
	if(a.pipeId < 0 || a.pipeId >= BLD_RCPT_COUNT)
		return;
	const RwRGBA effCol = a.colFromMaterial ? a.material->color : RwRGBA{ 255, 255, 255, 255 };
	const float effAmb = a.surfFromMaterial ? a.material->surfaceProps.ambient : 1.0f;
	const float effDiff = a.surfFromMaterial ? a.material->surfaceProps.diffuse : 1.0f;
	const RwRGBAReal rawAmb = buildingAmbient;
	const bool floored = bldAmbientBelowFloor(rawAmb);
	const bool probe = bldLegacyReceiptProbe(a.pipeId);
	bool logLine = probe;
	if(!logLine && (bldBlackReason(rawAmb, a.material, effCol) != NULL ||
	                (effAmb <= 1e-4f && effDiff <= 1e-4f)))
		logLine = dbglog_throttle("BldBlack");
	BldVSColor vc = {};
	// vsLum plumbing (F-Y1): bldVSColorFloor now mirrors the 0.90 prelight
	// ceiling + harmonic headroom of buildingPBRVS, so both call sites below
	// report the colour the shader can really produce - a full-prelight mesh
	// reads vsLum max <= ~0.95 instead of the old over-reported flat 1.0000.
	// The black test (maxLum < 1e-3) is unchanged: the mirror is exact for
	// every near-black input (see bldVSColorFloor header).
	if(!logLine && bldVSFloorNeeded(a.upAmb, effAmb, effCol)
	   && dbglog_throttle("BldBlackVS")){
		vc = bldVSColorFloor(a.atomic, a.upAmb, effAmb, effDiff, effCol);
		logLine = vc.sampled > 0 && vc.maxLum < 1e-3f;
	}
	if(!logLine)
		return;
	if(vc.sampled == 0)
		vc = bldVSColorFloor(a.atomic, a.upAmb, effAmb, effDiff, effCol);
	const char *why = bldReceiptWhy(rawAmb, a.material, effCol, effAmb, effDiff, vc);

	RwUInt32 rwZ = 0;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	DWORD devZ = 0, devBlend = 0, devSrc = 0, devDst = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
	}
	RpGeometry *geo = a.atomic ? a.atomic->geometry : NULL;
	const int geomV = geo ? (int)geo->numVertices : 0;
	const int geomT = geo ? (int)geo->numTriangles : 0;
	const float geomR = a.atomic ? a.atomic->boundingSphere.radius : 0.0f;
	// PS c24: none of these callbacks uploads it. The TreeAlpha PS does its
	// own c24 upload (consumer of buildingAmbient, printed as rawAmb above),
	// so a tree-bound line is the only case where c24 is live - mark it.
	const char *c24Field = (a.ps != NULL && a.ps == GetTreeAlphaPS()) ? "tree" : "-";
	// Stage 0 as the draw really gets it: bldEffectiveTexture is the exact
	// rule bldSetTexture binds by (material texture when it fully resolves,
	// else the white fallback, else nothing). Printing the RAW material
	// texture reported every correctly white-filled draw as tex='(none)'
	// ras=00000000 d3d=00000000 - the "draws with no texture raster" triage
	// class. After this line tex='(none)' with d3d=00000000 means stage 0
	// could not be made sampleable (and the callbacks skip that draw).
	IDirect3DTexture9 *effD3d = NULL;
	RwTexture *effTex = bldEffectiveTexture(a.material->texture, &effD3d);

	// One definitive receipt per distinct texture name (bounded, see above).
	bldLogTexReceipt(effTex, effD3d, effCol, a.upAmb);

	// Real classification (row 41): why= is the fired test or, when none
	// fired, the provable verdict (never the literal "probe"); verdict= always
	// carries the taxonomy bucket and bumps the bounded per-pipe counter.
	const char *bldPipe = (a.pipeId == BLD_RCPT_PS2 && a.iv) ? "iv" : s_bldRcptName[a.pipeId];
	const int bldVerdict = bldBlackVerdict(a.upAmb, a.material, effCol, effAmb, effDiff,
	                                       a.tac, effTex, effD3d != NULL, vc);
	if(why == NULL)
		why = bldBlackVerdictName(bldVerdict);
	bldBlackSumCount(bldPipe, bldVerdict);

	dbglog("[BldBlack] pipe=%s why=%s probe=%d verdict=%s tex='%s' ras=%p d3d=%p matCol=%u,%u,%u,%u surfA=%.3f surfD=%.3f "
	       "c4=(%.4f,%.4f,%.4f) c24=%s rawAmb=(%.4f,%.4f,%.4f) tcAmb=(%.3f,%.3f,%.3f) floored=%d "
	       "vsLum=%.4f..%.4f n=%d dn=(%.2f,%.2f) tac=%d vs=%p ps=%p geom=%d/%d r=%.1f "
	       "dedupe(bind=%u const=%u tex=%u) hasAlpha=%d "
	       "zw(rw=%u dev=%u) blend(dev=%u src=%u dst=%u) atomic=%p",
	       bldPipe,
	       why, probe ? 1 : 0, bldBlackVerdictName(bldVerdict),
	       (effTex && effTex->name[0]) ? effTex->name : (effTex ? "(white)" : "(none)"),
	       (void*)(effTex ? effTex->raster : NULL),
	       (void*)effD3d,
	       (unsigned)effCol.red, (unsigned)effCol.green,
	       (unsigned)effCol.blue, (unsigned)effCol.alpha,
	       effAmb, effDiff,
	       a.upAmb.red, a.upAmb.green, a.upAmb.blue,
	       c24Field,
	       rawAmb.red, rawAmb.green, rawAmb.blue,
	       // Pre-guard timecycle source: the guards can lift the chain above
	       // the 0.01 the "amb" verdict tests, so show the source too.
	       (float)CTimeCycle_GetAmbientRed(),
	       (float)CTimeCycle_GetAmbientGreen(),
	       (float)CTimeCycle_GetAmbientBlue(),
	       floored ? 1 : 0,
	       vc.minLum, vc.maxLum, vc.sampled, vc.dayW, vc.nightW, a.tac,
	       a.vs, a.ps,
	       geomV, geomT, geomR,
	       a.skipBind, a.skipConst, a.skipTex,
	       a.hasAlpha ? 1 : 0,
	       (unsigned)rwZ, (unsigned)devZ,
	       (unsigned)devBlend, (unsigned)devSrc, (unsigned)devDst,
	       (void*)a.atomic);
	bldBlackSumLog();
}
// ---------------------------------------------------------------------------
// [BldBlack] interior probe (pipe=interior).
//
// Why: the airport-interior black masses had no [BldBlack] line that could be
// tied to an interior frame, so an unlit material could not be separated from
// an opaque dark polygon. The Switch is the ONE entry every building draw
// takes (interior or not) and the only draw path in this file that is NOT one
// of the four per-pipe callback receipts (PS2/GTAIV, Xbox, Sphere, PBR), so
// the probe is called here with its own pipe id and the SAME receipt, budget
// (BLD_LEGACY_RECEIPT_PROBES per pipe per process, then one probe per
// throttle window) and throttle as the callbacks.
// Gated on CGame::currArea, the project's interior test (pipeline_ambient's
// AmbientIsInterior reads the same pointer): outdoors this line would only
// duplicate the callback's own receipt.
//
// Context: called AFTER the Switch dispatched the callback, so `object` is the
// atomic and the FIRST mesh of repEntry's instance data supplies the
// material/alpha (the same first mesh every callback starts with). vs/ps are
// the shader pair the dispatch really bound (s_bldDispatchVS/PS, recorded by
// buildingPipe_bindVS/PS and reset per callback): a line with ps=00000000 now
// means "the draw ran with no pixel shader bound", not "the probe ran before
// the bind" - the old pre-dispatch probe reported NULL by construction and
// every interior line read as a shaderless draw. The ambient is
// bldUploadAmbient(), the value the callbacks upload to VS c4 (pure: no
// state is written). The dedupe skips are 0: the pair covers the whole
// callback, the counters are the callback's own.
// ---------------------------------------------------------------------------
void
bldInteriorReceipt(RwResEntry *repEntry, void *object, RwUInt32 flags)
{
	if(CGame__currArea == NULL || *CGame__currArea == 0)
		return;
	if(repEntry == NULL)
		return;	// hardening: null res entry must not be dereferenced
	RxD3D9ResEntryHeader *hdr = (RxD3D9ResEntryHeader*)(repEntry + 1);
	if(hdr->numMeshes == 0)
		return;
	RxD3D9InstanceData *inst = (RxD3D9InstanceData*)(hdr + 1);
	if(inst->material == NULL)
		return;	// bldLegacyReceipt has nothing to judge without a material
	BldReceiptArgs ra = { BLD_RCPT_INTERIOR, false, (RpAtomic*)object, inst->material,
	                      bldUploadAmbient(), true,
	                      (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0,
	                      buildingPipe_meshHasAlpha(inst, true), -1,
	                      s_bldDispatchVS, s_bldDispatchPS, 0, 0, 0 };
	bldLegacyReceipt(ra);
}
// ===========================================================================
// Class G probes: [BldPbrTex] / [BldSplat] / [BldTAC]
// ---------------------------------------------------------------------------
// The PBR building callback never emitted [BldTex] (legacy-only), so a run
// could not name the fascia/sign texture, the PS it drew with, or which
// meshes took the terrain-splat detail multiply / the TAC ALPHAFUNC override.
// These three receipts close that gap. All are diagnostic-only (read state,
// never change a bind/state), bounded by distinct texture name and a hard cap,
// fixed storage (no allocator work, no destructor):
//   [BldPbrTex] tex='<name>' fmt= matA= hasAlpha= tac= detail= detailMaps= ps=<name>
//   [BldSplat]  tex='<name>' reason=<why> detail= detailtile=
//   [BldTAC]    tex='<name>' tac= matA= alphaCarrying= forceALWAYS=<0|1>
// ===========================================================================
static unsigned int
bldProbeNameHash(const char *s)
{
	unsigned int h = 2166136261u;
	if(!s) s = "";
	for(const unsigned char *p = (const unsigned char*)s; *p; p++){
		h ^= *p;
		h *= 16777619u;
	}
	return h;
}

static const char *
bldProbeTexName(RwTexture *tex)
{
	return (tex && tex->name[0]) ? tex->name : (tex ? "(white)" : "(none)");
}

int
bldTexFormatCarriesAlpha(RwTexture *tex)
{
	static RwTexture *s_fmtTex[64];
	static RwRaster *s_fmtRas[64];
	static IDirect3DTexture9 *s_fmtD3d[64];
	static int s_fmtVal[64];
	if(!tex || !tex->raster)
		return -1;
	RwRaster *ras = tex->raster;
	IDirect3DTexture9 *d3d = TexAlpha_RasterToD3DTex(ras);
	const unsigned int slot =
		(unsigned int)(((uintptr_t)tex >> 4) ^ ((uintptr_t)ras >> 5)) & 63u;
	if(s_fmtTex[slot] == tex && s_fmtRas[slot] == ras && s_fmtD3d[slot] == d3d)
		return s_fmtVal[slot];
	int val = -1;
	if(d3d){
		D3DSURFACE_DESC desc;
		memset(&desc, 0, sizeof(desc));
		if(SUCCEEDED(d3d->GetLevelDesc(0, &desc))){
			switch(desc.Format){
			case D3DFMT_A8R8G8B8:
			case D3DFMT_A8B8G8R8:
			case D3DFMT_A1R5G5B5:
			case D3DFMT_A4R4G4B4:
			case D3DFMT_A8:
			case D3DFMT_A8L8:
			case D3DFMT_DXT1:
			case D3DFMT_DXT2:
			case D3DFMT_DXT3:
			case D3DFMT_DXT4:
			case D3DFMT_DXT5:
				val = 1; break;
			default:
				val = 0; break;
			}
		}
	}
	s_fmtTex[slot] = tex;
	s_fmtRas[slot] = ras;
	s_fmtD3d[slot] = d3d;
	s_fmtVal[slot] = val;
	return val;
}

static int
bldProbeTexFmt(RwTexture *tex)
{
	int fmt = 0;
	if(tex && tex->raster){
		IDirect3DTexture9 *d3d = TexAlpha_RasterToD3DTex(tex->raster);
		if(d3d){
			D3DSURFACE_DESC desc;
			memset(&desc, 0, sizeof(desc));
			if(SUCCEEDED(d3d->GetLevelDesc(0, &desc)))
				fmt = (int)desc.Format;
		}
	}
	return fmt;
}

enum { BLD_PBRTEX_CAP = 32, BLD_PBRTEX_SLOTS = 64 };
static char s_bldPbrTexSeen[BLD_PBRTEX_SLOTS][32];
static int s_bldPbrTexPrinted = 0;

// ---------------------------------------------------------------------------
// Rolling 5 s window samplers for the class-G receipts.
// ---------------------------------------------------------------------------
// The one-shot per-name tables above (cap 32/16/16) are exhausted by startup
// streaming, so a late-run draw (the 04:35:13 magenta frame) left no receipt
// of any kind. Each receipt therefore ALSO feeds a rolling window: the
// distinct tuples seen in the current 5 s window are kept in a fixed 8-slot
// ring (a new tuple replaces the oldest) and ONE compact summary line per
// category is printed on the first call after the window expires. Bounded:
// at most 1 line / 5 s / category, at most 8 tuples per line, fixed static
// storage, no allocation, and no device work beyond what the one-shot path
// already did (fmt is read only when a tuple is first added to the window).
// The one-shot lines above are unchanged.
enum {
	BLD_ROLL_SLOTS = 8,
	BLD_ROLL_WINDOW_MS = 5000,
	BLD_ROLL_NAME = 40,
	BLD_ROLL_PS = 24
};
struct BldRollPbr {
	char tex[BLD_ROLL_NAME];
	char detail[BLD_ROLL_NAME];
	char ps[BLD_ROLL_PS];
	int fmt;
	unsigned int matA;
	int hasAlpha;
	int tac;
};
struct BldRollSplat {
	char tex[BLD_ROLL_NAME];
	char detail[BLD_ROLL_NAME];
	int detailTile;
};
struct BldRollTac {
	char tex[BLD_ROLL_NAME];
	int tac;
	unsigned int matA;
	int alphaCarrying;
	int forceAlways;
};
struct BldRollState {
	unsigned int next;
	unsigned int count;
	DWORD lastTick;
};

static BldRollPbr s_rollPbr[BLD_ROLL_SLOTS];
static BldRollState s_rollPbrSt = { 0, 0, 0 };
static BldRollSplat s_rollSplat[BLD_ROLL_SLOTS];
static BldRollState s_rollSplatSt = { 0, 0, 0 };
static BldRollTac s_rollTac[BLD_ROLL_SLOTS];
static BldRollState s_rollTacSt = { 0, 0, 0 };

static void
bldRollPbrFlush(void)
{
	if(s_rollPbrSt.count == 0)
		return;
	char line[1536];
	size_t off = 0;
	line[0] = '\0';
	{
		int w = _snprintf(line, sizeof(line), "[BldPbrTexRoll] win_ms=%d n=%u",
		                  BLD_ROLL_WINDOW_MS, s_rollPbrSt.count);
		if(w > 0) off = (size_t)w;
		if(off >= sizeof(line)) off = sizeof(line) - 1;
	}
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS && off < sizeof(line); i++){
		const BldRollPbr &e = s_rollPbr[i];
		if(!e.tex[0])
			continue;
		int w = _snprintf(line + off, sizeof(line) - off,
		                  " | tex='%s' fmt=%d matA=%u tac=%d ha=%d detail='%s' ps=%s",
		                  e.tex, e.fmt, e.matA, e.tac, e.hasAlpha, e.detail, e.ps);
		if(w < 0){
			line[sizeof(line) - 1] = '\0';
			break;
		}
		off += (size_t)w;
	}
	line[sizeof(line) - 1] = '\0';
	dbglog("%s", line);
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++)
		s_rollPbr[i].tex[0] = '\0';
	s_rollPbrSt.next = 0;
	s_rollPbrSt.count = 0;
}

static void
bldRollSplatFlush(void)
{
	if(s_rollSplatSt.count == 0)
		return;
	char line[1024];
	size_t off = 0;
	line[0] = '\0';
	{
		int w = _snprintf(line, sizeof(line), "[BldSplatRoll] win_ms=%d n=%u",
		                  BLD_ROLL_WINDOW_MS, s_rollSplatSt.count);
		if(w > 0) off = (size_t)w;
		if(off >= sizeof(line)) off = sizeof(line) - 1;
	}
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS && off < sizeof(line); i++){
		const BldRollSplat &e = s_rollSplat[i];
		if(!e.tex[0])
			continue;
		int w = _snprintf(line + off, sizeof(line) - off,
		                  " | tex='%s' detail='%s' tile=%d",
		                  e.tex, e.detail, e.detailTile);
		if(w < 0){
			line[sizeof(line) - 1] = '\0';
			break;
		}
		off += (size_t)w;
	}
	line[sizeof(line) - 1] = '\0';
	dbglog("%s", line);
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++)
		s_rollSplat[i].tex[0] = '\0';
	s_rollSplatSt.next = 0;
	s_rollSplatSt.count = 0;
}

static void
bldRollTacFlush(void)
{
	if(s_rollTacSt.count == 0)
		return;
	char line[1024];
	size_t off = 0;
	line[0] = '\0';
	{
		int w = _snprintf(line, sizeof(line), "[BldTACRoll] win_ms=%d n=%u",
		                  BLD_ROLL_WINDOW_MS, s_rollTacSt.count);
		if(w > 0) off = (size_t)w;
		if(off >= sizeof(line)) off = sizeof(line) - 1;
	}
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS && off < sizeof(line); i++){
		const BldRollTac &e = s_rollTac[i];
		if(!e.tex[0])
			continue;
		int w = _snprintf(line + off, sizeof(line) - off,
		                  " | tex='%s' tac=%d matA=%u alphaCarrying=%d forceALWAYS=%d",
		                  e.tex, e.tac, e.matA, e.alphaCarrying, e.forceAlways);
		if(w < 0){
			line[sizeof(line) - 1] = '\0';
			break;
		}
		off += (size_t)w;
	}
	line[sizeof(line) - 1] = '\0';
	dbglog("%s", line);
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++)
		s_rollTac[i].tex[0] = '\0';
	s_rollTacSt.next = 0;
	s_rollTacSt.count = 0;
}

static void
bldRollWindow(BldRollState &st, void (*flush)(void))
{
	const DWORD now = GetTickCount();
	if(st.lastTick == 0){
		st.lastTick = now;
		return;
	}
	if((DWORD)(now - st.lastTick) >= BLD_ROLL_WINDOW_MS){
		flush();
		st.lastTick = now;
	}
}

static void
bldRollPbrAdd(const char *name, const char *detail, const char *ps,
              int fmt, unsigned int matA, int hasAlpha, int tac)
{
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++){
		const BldRollPbr &e = s_rollPbr[i];
		if(e.tex[0] && _stricmp(e.tex, name) == 0 && _stricmp(e.detail, detail) == 0
		   && _stricmp(e.ps, ps) == 0 && e.matA == matA
		   && e.hasAlpha == hasAlpha && e.tac == tac)
			return;
	}
	BldRollPbr &e = s_rollPbr[s_rollPbrSt.next];
	_snprintf(e.tex, sizeof(e.tex), "%s", name);
	e.tex[sizeof(e.tex) - 1] = '\0';
	_snprintf(e.detail, sizeof(e.detail), "%s", detail);
	e.detail[sizeof(e.detail) - 1] = '\0';
	_snprintf(e.ps, sizeof(e.ps), "%s", ps);
	e.ps[sizeof(e.ps) - 1] = '\0';
	e.fmt = fmt;
	e.matA = matA;
	e.hasAlpha = hasAlpha;
	e.tac = tac;
	s_rollPbrSt.next = (s_rollPbrSt.next + 1) % BLD_ROLL_SLOTS;
	if(s_rollPbrSt.count < BLD_ROLL_SLOTS)
		s_rollPbrSt.count++;
}

static void
bldRollSplatAdd(const char *name, const char *detail, int detailTile)
{
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++){
		const BldRollSplat &e = s_rollSplat[i];
		if(e.tex[0] && _stricmp(e.tex, name) == 0
		   && _stricmp(e.detail, detail) == 0 && e.detailTile == detailTile)
			return;
	}
	BldRollSplat &e = s_rollSplat[s_rollSplatSt.next];
	_snprintf(e.tex, sizeof(e.tex), "%s", name);
	e.tex[sizeof(e.tex) - 1] = '\0';
	_snprintf(e.detail, sizeof(e.detail), "%s", detail);
	e.detail[sizeof(e.detail) - 1] = '\0';
	e.detailTile = detailTile;
	s_rollSplatSt.next = (s_rollSplatSt.next + 1) % BLD_ROLL_SLOTS;
	if(s_rollSplatSt.count < BLD_ROLL_SLOTS)
		s_rollSplatSt.count++;
}

static void
bldRollTacAdd(const char *name, int tac, unsigned int matA, int alphaCarrying, int forceAlways)
{
	for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++){
		const BldRollTac &e = s_rollTac[i];
		if(e.tex[0] && _stricmp(e.tex, name) == 0 && e.tac == tac
		   && e.matA == matA && e.alphaCarrying == alphaCarrying
		   && e.forceAlways == forceAlways)
			return;
	}
	BldRollTac &e = s_rollTac[s_rollTacSt.next];
	_snprintf(e.tex, sizeof(e.tex), "%s", name);
	e.tex[sizeof(e.tex) - 1] = '\0';
	e.tac = tac;
	e.matA = matA;
	e.alphaCarrying = alphaCarrying;
	e.forceAlways = forceAlways;
	s_rollTacSt.next = (s_rollTacSt.next + 1) % BLD_ROLL_SLOTS;
	if(s_rollTacSt.count < BLD_ROLL_SLOTS)
		s_rollTacSt.count++;
}

// ---------------------------------------------------------------------------
// Q25 shared [BldPbrTex] tuple receipt: bldLogPbrTex(name, fmt, w, h, levels,
// ps, tac, alphaDec, s1Owner).
// One line per distinct tuple, cap 64 per process (full tuple compared, hash
// checked first so the per-bind hot path is a handful of integer compares).
// Once the cap is reached, new tuples go into a 4-slot overflow ring flushed
// by at most ONE [BldPbrTexOvf] line per 5 s window. Fixed storage, bounded
// copies, null strings normalised - no allocation, no device work.
// ---------------------------------------------------------------------------
enum {
	BLD_LOGPBRTEX_CAP = 64,
	BLD_LOGPBRTEX_OVF = 4,
	BLD_LOGPBRTEX_WIN_MS = 5000
};
struct BldLogPbrTexKey {
	unsigned int hash;
	char name[40];
	char ps[24];
	char alphaDec[20];
	char s1[12];
	int fmt, w, h, levels, tac;
};
static BldLogPbrTexKey s_logPbrTex[BLD_LOGPBRTEX_CAP];
static int s_logPbrTexN = 0;
static BldLogPbrTexKey s_logPbrTexOvf[BLD_LOGPBRTEX_OVF];
static int s_logPbrTexOvfN = 0;
static DWORD s_logPbrTexOvfTick = 0;

static void
bldLogPbrTexKeyFill(BldLogPbrTexKey &k, const char *name, int fmt, int w, int h,
                    int levels, const char *ps, int tac, const char *alphaDec,
                    const char *s1Owner)
{
	memset(&k, 0, sizeof(k));
	_snprintf(k.name, sizeof(k.name), "%s", (name && name[0]) ? name : "(none)");
	_snprintf(k.ps, sizeof(k.ps), "%s", ps ? ps : "?");
	_snprintf(k.alphaDec, sizeof(k.alphaDec), "%s", alphaDec ? alphaDec : "-");
	_snprintf(k.s1, sizeof(k.s1), "%s", s1Owner ? s1Owner : "-");
	k.name[sizeof(k.name) - 1] = '\0';
	k.ps[sizeof(k.ps) - 1] = '\0';
	k.alphaDec[sizeof(k.alphaDec) - 1] = '\0';
	k.s1[sizeof(k.s1) - 1] = '\0';
	k.fmt = fmt; k.w = w; k.h = h; k.levels = levels; k.tac = tac;
	unsigned int hh = 2166136261u;
	const char *strs[4] = { k.name, k.ps, k.alphaDec, k.s1 };
	for(int s = 0; s < 4; s++)
		for(const unsigned char *p = (const unsigned char*)strs[s]; *p; p++){
			hh ^= *p;
			hh *= 16777619u;
		}
	const int ints[5] = { fmt, w, h, levels, tac };
	for(int i = 0; i < 5; i++){
		hh ^= (unsigned int)ints[i];
		hh *= 16777619u;
	}
	k.hash = hh;
}

static bool
bldLogPbrTexKeyEq(const BldLogPbrTexKey &a, const BldLogPbrTexKey &b)
{
	if(a.hash != b.hash || a.fmt != b.fmt || a.w != b.w || a.h != b.h
	   || a.levels != b.levels || a.tac != b.tac)
		return false;
	return strcmp(a.name, b.name) == 0 && strcmp(a.ps, b.ps) == 0
	    && strcmp(a.alphaDec, b.alphaDec) == 0 && strcmp(a.s1, b.s1) == 0;
}

void
bldLogPbrTex(const char *name, int fmt, int w, int h, int levels,
             const char *ps, int tac, const char *alphaDec, const char *s1Owner)
{
	BldLogPbrTexKey k;
	bldLogPbrTexKeyFill(k, name, fmt, w, h, levels, ps, tac, alphaDec, s1Owner);
	for(int i = 0; i < s_logPbrTexN; i++)
		if(bldLogPbrTexKeyEq(s_logPbrTex[i], k))
			return;
	if(s_logPbrTexN >= BLD_LOGPBRTEX_CAP){
		bool ovfSeen = false;
		for(int i = 0; i < s_logPbrTexOvfN; i++)
			if(bldLogPbrTexKeyEq(s_logPbrTexOvf[i], k)){
				ovfSeen = true;
				break;
			}
		if(!ovfSeen){
			if(s_logPbrTexOvfN < BLD_LOGPBRTEX_OVF)
				s_logPbrTexOvf[s_logPbrTexOvfN++] = k;
			else
				s_logPbrTexOvf[BLD_LOGPBRTEX_OVF - 1] = k;
		}
		const DWORD now = GetTickCount();
		if(s_logPbrTexOvfTick == 0){
			s_logPbrTexOvfTick = now;
			return;
		}
		if((DWORD)(now - s_logPbrTexOvfTick) < BLD_LOGPBRTEX_WIN_MS)
			return;
		s_logPbrTexOvfTick = now;
		char line[768];
		size_t off = 0;
		int wn = _snprintf(line, sizeof(line), "[BldPbrTexOvf] win_ms=%d n=%d",
		                   BLD_LOGPBRTEX_WIN_MS, s_logPbrTexOvfN);
		if(wn > 0) off = (size_t)wn;
		if(off >= sizeof(line)) off = sizeof(line) - 1;
		for(int i = 0; i < s_logPbrTexOvfN && off < sizeof(line); i++){
			const BldLogPbrTexKey &e = s_logPbrTexOvf[i];
			int ww = _snprintf(line + off, sizeof(line) - off,
			                   " | name='%s' fmt=%d w=%d h=%d levels=%d ps=%s tac=%d alphaDec=%s s1=%s",
			                   e.name, e.fmt, e.w, e.h, e.levels, e.ps, e.tac,
			                   e.alphaDec, e.s1);
			if(ww < 0){
				line[sizeof(line) - 1] = '\0';
				break;
			}
			off += (size_t)ww;
		}
		line[sizeof(line) - 1] = '\0';
		dbglog("%s", line);
		s_logPbrTexOvfN = 0;
		return;
	}
	s_logPbrTex[s_logPbrTexN++] = k;
	dbglog("[BldPbrTex] name='%s' fmt=%d w=%d h=%d levels=%d ps=%s tac=%d alphaDec=%s s1=%s",
	       k.name, fmt, w, h, levels, k.ps, tac, k.alphaDec, k.s1);
}

void
bldPbrTexReceipt(RwTexture *tex, unsigned matA, int hasAlpha, int tac,
                 const TexInfo *texinfo, int detailMaps, const char *psName)
{
	const char *name = bldProbeTexName(tex);
	const char *detail = (texinfo && texinfo->detail) ? bldProbeTexName(texinfo->detail) : "-";
	const char *ps = psName ? psName : "?";
	// Rolling window sample: always active (not cap-limited).
	bldRollWindow(s_rollPbrSt, bldRollPbrFlush);
	{
		// fmt only read when the tuple is new in the window (see bldRollPbrAdd
		// dedupe) so the hot path pays one compare, not a GetLevelDesc.
		int fmt = 0;
		bool seen = false;
		for(unsigned int i = 0; i < BLD_ROLL_SLOTS; i++){
			const BldRollPbr &e = s_rollPbr[i];
			if(e.tex[0] && _stricmp(e.tex, name) == 0 && _stricmp(e.detail, detail) == 0
			   && _stricmp(e.ps, ps) == 0 && e.matA == matA
			   && e.hasAlpha == (hasAlpha ? 1 : 0) && e.tac == tac){
				seen = true;
				break;
			}
		}
		if(!seen)
			fmt = bldProbeTexFmt(tex);
		bldRollPbrAdd(name, detail, ps, fmt, matA, hasAlpha ? 1 : 0, tac);
	}
	if(s_bldPbrTexPrinted >= BLD_PBRTEX_CAP)
		return;
	const unsigned int slot = bldProbeNameHash(name) % (unsigned int)BLD_PBRTEX_SLOTS;
	if(s_bldPbrTexSeen[slot][0] && _stricmp(s_bldPbrTexSeen[slot], name) == 0)
		return;
	_snprintf(s_bldPbrTexSeen[slot], sizeof(s_bldPbrTexSeen[slot]), "%s", name);
	s_bldPbrTexSeen[slot][sizeof(s_bldPbrTexSeen[slot]) - 1] = '\0';
	s_bldPbrTexPrinted++;
	int fmt = bldProbeTexFmt(tex);
	dbglog("[BldPbrTex] tex='%s' fmt=%d matA=%u hasAlpha=%d tac=%d detail='%s' detailMaps=%d ps=%s",
	       name, fmt, matA, hasAlpha ? 1 : 0, tac, detail,
	       detailMaps ? 1 : 0, ps);
}

enum { BLD_SPLAT_CAP = 16, BLD_SPLAT_SLOTS = 32 };
static char s_bldSplatSeen[BLD_SPLAT_SLOTS][32];
static int s_bldSplatPrinted = 0;

void
bldSplatReceipt(const char *texName, const char *detailName, int detailTile)
{
	const char *name = (texName && texName[0]) ? texName : "(none)";
	const char *detail = (detailName && detailName[0]) ? detailName : "(none)";
	// Rolling window sample: always active (not cap-limited).
	bldRollWindow(s_rollSplatSt, bldRollSplatFlush);
	bldRollSplatAdd(name, detail, detailTile);
	if(s_bldSplatPrinted >= BLD_SPLAT_CAP)
		return;
	const unsigned int slot = bldProbeNameHash(name) % (unsigned int)BLD_SPLAT_SLOTS;
	if(s_bldSplatSeen[slot][0] && _stricmp(s_bldSplatSeen[slot], name) == 0)
		return;
	_snprintf(s_bldSplatSeen[slot], sizeof(s_bldSplatSeen[slot]), "%s", name);
	s_bldSplatSeen[slot][sizeof(s_bldSplatSeen[slot]) - 1] = '\0';
	s_bldSplatPrinted++;
	dbglog("[BldSplat] tex='%s' reason=detailMaps+detail(noSurfaceGate) detail='%s' detailtile=%d",
	       name, detail, detailTile);
}

enum { BLD_TAC_CAP = 16, BLD_TAC_SLOTS = 32 };
static char s_bldTacSeen[BLD_TAC_SLOTS][32];
static int s_bldTacPrinted = 0;

void
bldTacReceipt(const char *texName, int tac, unsigned matA, int alphaCarrying, int forceAlways)
{
	const char *name = (texName && texName[0]) ? texName : "(none)";
	// Rolling window sample: always active (not cap-limited).
	bldRollWindow(s_rollTacSt, bldRollTacFlush);
	bldRollTacAdd(name, tac, matA, alphaCarrying, forceAlways ? 1 : 0);
	if(s_bldTacPrinted >= BLD_TAC_CAP)
		return;
	const unsigned int slot = bldProbeNameHash(name) % (unsigned int)BLD_TAC_SLOTS;
	if(s_bldTacSeen[slot][0] && _stricmp(s_bldTacSeen[slot], name) == 0)
		return;
	_snprintf(s_bldTacSeen[slot], sizeof(s_bldTacSeen[slot]), "%s", name);
	s_bldTacSeen[slot][sizeof(s_bldTacSeen[slot]) - 1] = '\0';
	s_bldTacPrinted++;
	dbglog("[BldTAC] tex='%s' tac=%d matA=%u alphaCarrying=%d forceALWAYS=%d",
	       name, tac, matA, alphaCarrying, forceAlways ? 1 : 0);
}
