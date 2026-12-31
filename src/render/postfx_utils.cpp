// =============================================================================
// postfx_utils.cpp - shared postfx utilities: tracked-raster registry,
// screen-size cache, local fullscreen quad, quad UV helpers and the raw
// geometry render-state guard, split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from TrackRaster, UntrackRaster, ReleaseTexOwnedRaster,
// RasterEnsureSurfaceReady and CaptureScreenSize (declared in
// postfx_internal.h); SmaaGetTrustedScreenSize in postfx.cpp is de-static'd in
// the same step so CaptureScreenSize can call it.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"

// Track initialized CAMERATEXTURE rasters for RasterEnsureSurfaceReady.
// Max 8 tracked rasters — plenty for all our passes.
#define MAX_TRACKED_RASTERS 8
static RwRaster *s_trackedRasters[MAX_TRACKED_RASTERS] = {NULL};
static int s_trackedRasterCount = 0;

void TrackRaster(RwRaster *ras) {
	if(!ras) return;
	if(s_trackedRasterCount >= MAX_TRACKED_RASTERS){
		if(dbglog_first("track_full"))
			dbglog("[RasterInit] TrackRaster: table full (%d), %p NOT tracked - RasterEnsureSurfaceReady will reject it",
				MAX_TRACKED_RASTERS, ras);
		return;
	}
	for(int i = 0; i < s_trackedRasterCount; i++)
		if(s_trackedRasters[i] == ras) return;
	s_trackedRasters[s_trackedRasterCount++] = ras;
}

void UntrackRaster(RwRaster *ras) {
	if(!ras) return;
	for(int i = 0; i < s_trackedRasterCount; i++) {
		if(s_trackedRasters[i] == ras) {
			s_trackedRasters[i] = s_trackedRasters[--s_trackedRasterCount];
			s_trackedRasters[s_trackedRasterCount] = NULL;
			return;
		}
	}
}

// Teardown rule: a RwTexture exclusively owns its raster - RwTextureDestroy
// frees it - so when a texture wraps the raster, destroy the TEXTURE only and
// just clear the raster pointer: a following RwRasterDestroy hits freed memory
// (UAF / double free). A raster that has no texture is still destroyed
// directly, and the raster is always untracked so RasterEnsureSurfaceReady
// never sees a dangling entry.
void ReleaseTexOwnedRaster(RwTexture **tex, RwRaster **ras)
{
	if(*tex){
		RwTextureDestroy(*tex);
		*tex = NULL;
		if(*ras){ UntrackRaster(*ras); *ras = NULL; }
	}
	if(*ras){ UntrackRaster(*ras); RwRasterDestroy(*ras); *ras = NULL; }
}

// ============================================================
// RasterEnsureSurfaceReady — check if a CAMERATEXTURE raster
// has a valid D3D9 surface before binding as RT or texture.
// Returns true if the raster is safe to use.
// CAMERATEXTURE rasters created via RwRasterCreate do NOT have
// a D3D9 surface until RwCameraBeginUpdate runs on them.
// Binding one without surface = crash at RwD3D9SetRenderTarget.
// Non-CAMERATEXTURE rasters are always safe.
// ============================================================
bool RasterEnsureSurfaceReady(RwRaster *ras, const char *tag) {
	if(!tag) tag = "?";
	if(!ras) {
		dbglog("[RasterInit] %s: raster is NULL, skipping", tag);
		return false;
	}
	// Only CAMERATEXTURE rasters need the surface check
	if((ras->cType & rwRASTERTYPEMASK) != rwRASTERTYPECAMERATEXTURE)
		return true;
	// Check if tracked (initialized via camera path)
	for(int i = 0; i < s_trackedRasterCount; i++) {
		if(s_trackedRasters[i] == ras)
			return true;
	}
	// Not tracked — surface may not exist
	if(dbglog_throttle("ras_unsafe"))
		dbglog("[RasterInit] %s: CAMERATEXTURE raster %p not initialized yet, skipping", tag, ras);
	return false;
}

/////
///// Authoritative screen-size cache.
/////
///// RwCameraGetRaster(Scene.camera) is NOT a stable screen-size source
///// outside the postfx entry points: other passes (envmap/reflection and
///// friends) temporarily point the main camera at a NON-screen raster, and
///// every geometry-phase reader observes that transient. Measured in
///// skygfx_dbg.log (PBR pipeline + COLORFILTER_MODERN session, m0169):
/////
/////   [PipeChain] classify RT created 2048x1024   <- transient camRas read
/////   [PipeChain] classify RT created 1920x1080   <- same frame, restored
/////   GetIBLTexture: OK 512x256                   <- camRas/4 == 2048x1024/4
/////
///// i.e. the live read reported 2048x1024 while the actual screen is
///// 1920x1080, TWICE per frame for the whole PBR + Modern-filter window.
///// Anything SIZED during that window inherits the wrong dimensions: the
///// pipe-chain classify pack RT was destroyed+recreated twice per frame
///// (every recreate CLEARS the pack PipeChain pass 3 consumes), the IBL
///// capture was allocated 2:1 instead of 16:9 (its per-frame viewport never
///// matched the texture), and any UV remap derived from the read composites
///// at the wrong scale/coords.
/////
///// Contract: capture ONLY from on-screen postfx entry points
///// (ColourFilter_switch / DrawPipeChain — both verified 1920x1080 every
///// frame in the same log); geometry-phase and mid-frame readers use the
///// cache instead of the live read. The cache self-corrects on resolution
///// changes at the next postfx entry (worst case one frame of stale size —
///// the same failure mode as today, but bounded to one frame instead of
///// every frame).
/////
static int g_screenSizeW = 0;
static int g_screenSizeH = 0;

void CaptureScreenSize(RwRaster *camRas)
{
	if(!camRas || camRas->width <= 0 || camRas->height <= 0)
		return;
	// Validate against the engine's authoritative screen size (RsGlobal, same
	// authority as SmaaGetTrustedScreenSize) before updating the cache: the
	// live camera raster can transiently report a pipeline-swap size
	// (2048x1024 while the screen is 1920x1080) and that transient is exactly
	// what would poison every mid-frame reader of this cache. On a mismatch
	// keep the last trusted value. When RsGlobal is not initialized yet there
	// is nothing to compare against, so accept (pre-init behavior unchanged).
	int trustedW = 0, trustedH = 0;
	if(SmaaGetTrustedScreenSize(&trustedW, &trustedH) &&
	   (camRas->width != trustedW || camRas->height != trustedH)){
		if(dbglog_throttle("screensize_reject"))
			dbglog("[PostFX] CaptureScreenSize: rejecting %dx%d (RsGlobal %dx%d)",
				camRas->width, camRas->height, trustedW, trustedH);
		return;
	}
	g_screenSizeW = camRas->width;
	g_screenSizeH = camRas->height;
}

// Returns true when a trusted screen size has been captured at least once.
bool GetScreenSize(int *w, int *h)
{
	if(!w || !h)
		return false;
	if(g_screenSizeW > 0 && g_screenSizeH > 0){
		*w = g_screenSizeW;
		*h = g_screenSizeH;
		return true;
	}
	return false;
}

/////
///// Local fullscreen quad — SSAO composites and the IV grade draw with this
///// instead of the game's colorfilterVerts. colorfilterVerts carry
///// emissiveColor=0x00000000 (they are only coloured by the game's own
///// colour-filter paths, which COLORFILTER_MODERN never runs), so any
///// fixed-function draw using them modulates texture x 0 = black; they are
///// also a hardcoded 2048x2048 quad whose UVs misalign on smaller camera
///// rasters. White + RT-sized = correct multiply/replace and UV 0..1.
/////
RwIm2DVertex s_ffQuad[4];
RwImVertexIndex s_ffQuadIdx[6] = { 0, 1, 2, 0, 2, 3 };

void
SetupFullscreenQuad(float w, float h)
{
	// Corner order matches colorfilterVerts: TL, BL, BR, TR
	static const float px[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	static const float py[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
	static const float uu[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	static const float vv[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
	for(int i = 0; i < 4; i++){
		RwIm2DVertex *v = &s_ffQuad[i];
		v->x = px[i] * w;
		v->y = py[i] * h;
		v->z = 0.0f;
		v->rhw = 1.0f;
		v->u = uu[i];
		v->v = vv[i];
		RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
	}
}

/* quad format:
 * 0--3
 * |\ |
 * | \|
 * 1--2 */
void
quadSetXY(RwIm2DVertex *verts, float x0, float y0, float x1, float y1)
{
	RwIm2DVertexSetScreenX(&verts[0], x0);
	RwIm2DVertexSetScreenY(&verts[0], y0);
	RwIm2DVertexSetScreenX(&verts[1], x0);
	RwIm2DVertexSetScreenY(&verts[1], y1);
	RwIm2DVertexSetScreenX(&verts[2], x1);
	RwIm2DVertexSetScreenY(&verts[2], y1);
	RwIm2DVertexSetScreenX(&verts[3], x1);
	RwIm2DVertexSetScreenY(&verts[3], y0);
}

void
quadSetUV(RwIm2DVertex *verts, float u0, float v0, float u1, float v1)
{
	RwIm2DVertexSetU(&verts[0], u0, 1.0f);
	RwIm2DVertexSetV(&verts[0], v0, 1.0f);
	RwIm2DVertexSetU(&verts[1], u0, 1.0f);
	RwIm2DVertexSetV(&verts[1], v1, 1.0f);
	RwIm2DVertexSetU(&verts[2], u1, 1.0f);
	RwIm2DVertexSetV(&verts[2], v1, 1.0f);
	RwIm2DVertexSetU(&verts[3], u1, 1.0f);
	RwIm2DVertexSetV(&verts[3], v0, 1.0f);
}

void
CPostEffects::DrawQuadSetUVs(float utl, float vtl, float utr, float vtr, float ubr, float vbr, float ubl, float vbl)
{
	RwIm2DVertexSetU(&ms_imf.quad_verts[0], utl, ms_imf.recipZ);
	RwIm2DVertexSetV(&ms_imf.quad_verts[0], vtl, ms_imf.recipZ);
	RwIm2DVertexSetU(&ms_imf.quad_verts[1], utr, ms_imf.recipZ);
	RwIm2DVertexSetV(&ms_imf.quad_verts[1], vtr, ms_imf.recipZ);
	RwIm2DVertexSetU(&ms_imf.quad_verts[2], ubl, ms_imf.recipZ);
	RwIm2DVertexSetV(&ms_imf.quad_verts[2], vbl, ms_imf.recipZ);
	RwIm2DVertexSetU(&ms_imf.quad_verts[3], ubr, ms_imf.recipZ);
	RwIm2DVertexSetV(&ms_imf.quad_verts[3], vbr, ms_imf.recipZ);
}

void
CPostEffects::DrawQuadSetDefaultUVs(void)
{
	DrawQuadSetUVs(0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
}

// ============================================================
// Raw geometry render-state guard.
// ImmediateModeRenderStates{Store,Set,ReStore} only round-trip the 10 RW-
// cached state IDs; every postfx pass ALSO writes raw D3D9 states
// (ALPHATEST/CULL/Z*/blend factors) that bypass that cache. A pass that
// exits without re-asserting them — or faults mid-way — leaks the values
// into the NEXT frame's geometry (evidenced: vegetation drawing over
// buildings after the SSAO multiply left ALPHABLEND/SRCBLEND/DESTBLEND
// wrong). Save/restore the raw states around every pass that writes them.
// Save BEFORE DepthHook_Suspend (it writes raw ZENABLE itself); restore
// AFTER ReStore so these values win on any overlap.
//
// Z split: ZENABLE/ZWRITEENABLE are captured in this snapshot but restored
// through the unified depth-state module (zstate.h, see
// RestoreRawGeomStates) - faithfully, not forced on. ZFUNC has no slot in
// this 9-state ABI (shared with chars_render.cpp, mirror_state/neo_state and
// postfx_temporal) and is never written by this pair; FxDepthState owns it.
// ============================================================
#if __has_include("zstate.h")
#include "zstate.h"	// same optional-include idiom as the FxDepthState block below
#endif
static const D3DRENDERSTATETYPE s_rawGeomStateIds[9] = {
	D3DRS_ALPHATESTENABLE,
	D3DRS_CULLMODE,
	D3DRS_ZENABLE,
	D3DRS_ZWRITEENABLE,
	D3DRS_ALPHABLENDENABLE,
	D3DRS_SRCBLEND,
	D3DRS_DESTBLEND,
	D3DRS_BLENDOP,      // raw-written by Radiosity_VCS/Blur_VCS — NOT in the
	D3DRS_BLENDFACTOR   // game ReStore's 10-state list, leaks past ReStore
};

bool
SaveRawGeomStates(DWORD *out)
{
	if(!out)
		return false;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return false;
	// Pre-seed with the canonical D3D9/RW values before the reads: a failed
	// GetRenderState leaves the slot untouched, and every caller saves into an
	// uninitialised stack buffer then replays it through RestoreRawGeomStates.
	// An unread slot used to restore arbitrary stack garbage to the device.
	for(int i = 0; i < RAW_GEOM_STATE_COUNT; i++){
		DWORD def = 0;
		switch(s_rawGeomStateIds[i]){
		case D3DRS_ALPHATESTENABLE: def = FALSE; break;
		case D3DRS_CULLMODE:        def = D3DCULL_CCW; break;
		case D3DRS_ZENABLE:         def = D3DZB_TRUE; break;
		case D3DRS_ZWRITEENABLE:    def = TRUE; break;
		case D3DRS_ALPHABLENDENABLE:def = FALSE; break;
		case D3DRS_SRCBLEND:        def = D3DBLEND_SRCALPHA; break;
		case D3DRS_DESTBLEND:       def = D3DBLEND_INVSRCALPHA; break;
		case D3DRS_BLENDOP:         def = D3DBLENDOP_ADD; break;
		case D3DRS_BLENDFACTOR:     def = 0xFFFFFFFFu; break;
		default:                    def = 0; break;
		}
		out[i] = def;
		dev->GetRenderState(s_rawGeomStateIds[i], &out[i]);
	}
	return true;
}

// D3D-domain blend factors span D3DBLEND_ZERO(1)..D3DBLEND_INVSRCCOLOR2(17);
// 0, the RW driver's 0xFFFFFFFF "never applied" sentinel and anything else
// out of range are not valid D3DBLEND values (same rule as neoCarpipe.cpp
// carBlendClampDev). The raw snapshot can carry them because the pass wrote
// those slots raw, so restoring them verbatim would re-poison the device.
static DWORD
rawGeomBlendOrFallback(DWORD v, DWORD fallback)
{
	if(v < (DWORD)D3DBLEND_ZERO || v > (DWORD)D3DBLEND_INVSRCCOLOR2)
		return fallback;
	return v;
}

// rw-cache value for a blend state, used as the fallback when the raw
// snapshot is invalid: it is what the rest of RenderWare believes is
// current. rw NA(0) / failed Get -> the caller's canonical pair.
static DWORD
rawGeomRwBlendOrFallback(RwRenderState rwState, DWORD fallback)
{
	RwUInt32 rw = (RwUInt32)fallback;
	RwRenderStateGet(rwState, &rw);
	if(rw < (RwUInt32)D3DBLEND_ZERO || rw > (RwUInt32)D3DBLEND_INVSRCCOLOR2)
		return fallback;
	return (DWORD)rw;
}

void
RestoreRawGeomStates(const DWORD *in)
{
	if(!in)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	// Layer (2) driver cache first (pending[]+dirty, flushed before every
	// draw): a raw layer-(3)-only restore leaves pending==applied at the
	// leaked value, so the next RwD3D9SetRenderState to THAT value would
	// no-op against an already-matching pending and could never push it
	// down — and worse, a pending!=applied pair left behind by the pass
	// would flush OVER our raw restore and put the leak straight back.
	// D3D9 domain, no rw conversion needed.
	//
	// BLENDOP is the one member with NO rw render state: the RW driver
	// leaves un-set D3D slots at the 0xFFFFFFFF sentinel and a raw snapshot
	// can carry it. That is not a valid D3DBLENDOP, and re-committing it
	// (layer 2 + device) is exactly what the [FxAlpha] corona lines report
	// as op=4294967295. Sanitize on restore - same rule pipeEnterAlphaMode
	// applies on the pipe side.
	//
	// SRCBLEND/DESTBLEND have the same exposure: the snapshot is a raw
	// device read, so a lagging/sentinel slot would be re-committed to both
	// layers verbatim. Sanitize them to the rw-cache value (or the
	// canonical pair if even that is invalid).
	//
	// Sanitize the snapshot ONCE, before either layer is written, so layer
	// (2) and layer (3) can never disagree.
	DWORD s[RAW_GEOM_STATE_COUNT];
	// Z half of the snapshot, captured while copying so no slot index is
	// hard-coded (the table above is the only order). Defaults are the D3D9
	// defaults, same as zstate.h documents for a failed readback.
	DWORD zEnable = (DWORD)D3DZB_TRUE;
	DWORD zWrite = (DWORD)TRUE;
	for(int i = 0; i < RAW_GEOM_STATE_COUNT; i++){
		s[i] = in[i];
		switch(s_rawGeomStateIds[i]){
		case D3DRS_ZENABLE:
			zEnable = s[i];
			break;
		case D3DRS_ZWRITEENABLE:
			zWrite = s[i];
			break;
		case D3DRS_BLENDOP:
			if(s[i] < (DWORD)D3DBLENDOP_ADD || s[i] > (DWORD)D3DBLENDOP_MAX)
				s[i] = (DWORD)D3DBLENDOP_ADD;
			break;
		case D3DRS_SRCBLEND:
			s[i] = rawGeomBlendOrFallback(s[i],
				rawGeomRwBlendOrFallback(rwRENDERSTATESRCBLEND, D3DBLEND_SRCALPHA));
			break;
		case D3DRS_DESTBLEND:
			s[i] = rawGeomBlendOrFallback(s[i],
				rawGeomRwBlendOrFallback(rwRENDERSTATEDESTBLEND, D3DBLEND_INVSRCALPHA));
			break;
		default:
			break;
		}
	}
	// Non-Z states replay through pipeDeviceStateSet (the L1+L2+L3
	// chokepoint): it updates the rw cache twin (where one exists), the RW
	// driver cache and the raw device, so the snapshot restore can never
	// leave L1 stale behind a raw L2/L3 write. The Z pair is excluded: it is
	// restored by the ZState block below through pipeL3Set, the sanctioned L3
	// writer, so the raw-write epoch stays honest.
	for(int i = 0; i < RAW_GEOM_STATE_COUNT; i++){
		const D3DRENDERSTATETYPE id = s_rawGeomStateIds[i];
		if(id == D3DRS_ZENABLE || id == D3DRS_ZWRITEENABLE)
			continue;
		pipeDeviceStateSet(id, s[i]);
	}
	// ---- Z pair: faithful restore, NO canonical override -----------------
	// ZENABLE/ZWRITEENABLE go back to the SAVED values. The previous policy
	// replayed the snapshot and then forced Z on at the end ("canonical
	// on-state LAST"), which silently discarded a legitimate entry state of
	// Z off (font/HUD, corona window, a screen-space pass) and made the
	// documented save/restore contract false for Z.
	//
	// L1 (rw cache) and L2 (driver pending[]) are re-synced to the same
	// values FIRST through pipeDeviceStateSet: RwRenderStateSet alone is a
	// no-op when L1 already holds the saved value (a pass that raw-wrote
	// ZENABLE/ZWRITE leaves L2/device moved while L1 never changed), so the
	// driver cache would stay at the pass value. pipeDeviceStateSet updates
	// the rw twin, the driver cache and the device (via pipeL3Set). ZFUNC is
	// not part of this snapshot - ZState_Save reads it live and
	// ZState_Restore re-pins it to itself (a verified no-op); FxDepthState
	// remains its owner.
	pipeDeviceStateSet(D3DRS_ZENABLE, zEnable);
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, zWrite);
#if __has_include("zstate.h")
	ZState z;
	ZState_Save(&z);	// live ZFUNC (live zen/zwrite replaced below)
	z.zen = zEnable;
	z.zwrite = zWrite;
	ZState_Restore(&z, "rawGeom");
#else
	// Fallback without the depth-state module: same sanctioned L3 pin the
	// module would use (pipeL3Set, declared in skygfx.h).
	pipeL3Set(D3DRS_ZENABLE, zEnable);
	pipeL3Set(D3DRS_ZWRITEENABLE, zWrite);
#endif

	// Canonical on-state LAST for the NON-Z states, forced on ALL THREE
	// layers. These passes dirty the rw cache to FALSE with rw-only restores
	// that no-op when the cache never changed back, and a stale saved FALSE
	// would otherwise re-create the every-frame "[BUILDING] ZWRITE
	// off/desynced (rw=1 dev=0)" the pipe entries log: the rw sets re-sync
	// the cache (FALSE->TRUE transition re-pushes to the device too), the
	// RwD3D9 sets re-sync pending[] (otherwise a pending TRUE!=applied FALSE
	// flush would undo the raw TRUE below on the NEXT draw), and the raw
	// writes guarantee the device value. Vertex alpha is forced the same
	// way: SSS/postfx rw-set it FALSE, and a cache stuck FALSE would turn
	// every later alpha-blended draw opaque.
	//
	// Z is deliberately NOT in this list: it is restored above, and every
	// pipe entry re-asserts its own depth state anyway.
	// Same chokepoint for the canonical on-state block so FOGENABLE and the
	// vertex-alpha twin are updated together with L2/L3 (no raw-only drift).
	pipeDeviceStateSet(D3DRS_FOGENABLE, TRUE);
	pipeDeviceStateSet(D3DRS_ALPHATESTENABLE, TRUE);
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, TRUE);
}
