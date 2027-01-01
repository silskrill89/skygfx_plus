// ===========================================================================
// spriteFlushShield.cpp - sprite-flush state shield (W1-P5 phases 1-3)
//
// DOCTRINE
// --------
// Backport of the flush-boundary shield subsystem from the sibling expIV
// checkout (read-only lineage), E:/dev/dave/skygfx_plus_expIV/src/core/
// rw_fixes.cpp:
//
//   :353-454  SpriteFlushState + spriteFlushShieldCapture - the eleven-state
//             snapshot across L1 rw cache / L2 RW D3D9 driver cache / L3 raw
//             device, pre-seeded with the world-canonical signature.
//   :456-493  spriteEnforceDepthContract - canonical depth contract
//             (ZTEST=1, ZFUNC=LESSEQUAL) with a two-read early-out.
//   :495-523  spriteRestoreZWrite - ZWRITE replay with the cross-layer
//             disagreement guard (caches agree -> heal the device leg to the
//             consensus; never re-publish a split, in either polarity).
//   :525-677  spriteFlushShieldClose - replay in source order, the captured
//             REPLACE -> canonical normal-alpha rewrite, and the receipt.
//   :921-1447 SpriteFlushIndexedDraw_hook - the 0x70CF20 caller: capture
//             BEFORE the force, close in __finally after the orig draw.
//   :1775-1926 PostFxFlush_701FE9_hook - the second capture/close caller.
//
// CONTRACT
// --------
//   1. Capture BEFORE the sprite flush force writes any state.
//   2. Close on EVERY exit path (the later hooks use __try/__finally).
//   3. No allocation, POD-only: file-scope POD storage, no C++ objects, no
//      dynamic initialisation - C2712/SEH safe inside __try.
//   4. Park-and-set on every cached layer: layers (1)/(2) only transition on
//      a value CHANGE, so the park value always differs from the target and
//      the target is never swallowed by a cache hit.
//   5. When captured layers disagree the CACHES are the single source; the
//      split is never re-published (source :585-600).
//   6. GetStreamSource/GetIndices AddRef once at capture; Close Releases
//      after replaying. The pair is balanced on every close path.
//
// PHASE 2 (this file, bottom): the two hook entries (0x70CF20 draw sites
// 0x70CF62/0x70CF9B and the post-fx draw 0x701FE9) bracketing the orig draw
// with Capture()/Close(), the window-close canonical re-sync, and the
// byte-verified SpriteFlushShield_InstallHooks(). The force itself
// (coronaDrawRawShield) and producer-family discrimination are other lanes.
// The API names are the Orchestrator's (SpriteFlushShield_*); the internal
// names follow the source.
// ===========================================================================

#include "../skygfx.h"
#include "spriteFlushShield.h"
#include "spriteWindow.h"	// SPRITE_WIN_FLUSH depth accounting
#include "zstate.h"	// single owner of ZENABLE/ZFUNC/ZWRITEENABLE writes
#include "statecontract.h"	// stateProfileValue(SP_AdditiveGlow, ...)
#include <excpt.h>
#include <intrin.h>	// _ReturnAddress / _AddressOfReturnAddress
#include "spriteflush_internal.h"

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.4, W8): skip the
// flush state capture/replay, consensus repair, entry depth contract and the
// canonical window-close resync. The flush draw itself and all window flag /
// depth bookkeeping stay live (§4).
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

// Not carried by a header in this tree (same local-declaration idiom as
// mirrorPass.cpp:194 / waterPipe.cpp:64). Commits L2 pending[] onto the device;
// it must run BEFORE an L3 pin or the next pre-draw flush overwrites the pin.
void _rwD3D9RenderStateFlushCache(void);

// Defined in spriteflush_state.cpp: marks the current flush capture as
// depth-repaired so Close persists canonical ZTEST/LESSEQUAL instead of
// replaying the leaked dead-depth pair the force just cured (see the replay).
void SpriteFlushShield_NoteDepthHealed(void);

// Defined in spriteflush_state.cpp: arms Close's dead-depth rewrite for a
// NON-EMPTY 0x70CF20 world bracket (P4). Always set immediately before
// Capture() by BOTH hooks - the 0x701FE9 screen-space site passes false, so
// a stale true can never survive into its bracket.
void SpriteFlushShield_SetWorldFlush(bool on);

// Defined in spriteflush_camera.cpp: quiet-window world-batch witness read by
// spriteFlushEntryDepthContract(). Set per 0x70CF20 hook entry BEFORE the
// contract runs, cleared for cloud sky-authored batches.
extern bool s_flushEntryWorldBatch;

// Close - one depth level. Only the outermost close replays; a nested hook can
// never disarm the outer snapshot.
void
SpriteFlushShield_Close(void)
{
	if(!SpriteWindow_IsOpen(SPRITE_WIN_FLUSH))
		return;
	const bool outermost = SpriteWindow_Depth(SPRITE_WIN_FLUSH) == 1;
	SpriteWindow_Close(SPRITE_WIN_FLUSH);
	if(!outermost)
		return;
	spriteFlushShieldReplay();
}

bool
SpriteFlushShield_IsOpen(void)
{
	return SpriteWindow_IsOpen(SPRITE_WIN_FLUSH);
}

// ===========================================================================
// Phase 2: flush-boundary hook entries
// ===========================================================================
// Source :921-1447 (SpriteFlushIndexedDraw_hook) and :1775-1926
// (PostFxFlush_701FE9_hook). Both entries bracket the orig draw with
// Capture()/Close(): the capture runs before the flush force writes any
// state, the close runs in __finally on EVERY exit path (normal and faulted),
// so the SEH latch can never survive a swallowed fault. The force and the
// producer-family discrimination belong to the coronaShield lane / a later
// phase; this module owns the bracket and the window-close hand-off.

// The shared draw primitive 0x734EA0: five cdecl args, returns void.
typedef void (__cdecl *SpriteFlushIndexedDraw_t)(int primType, void *verts,
                                                int nverts, void *indices,
                                                int nindices);
// The 0x70CF20 pair shares one orig pointer (both sites extract the same
// 0x734EA0 target - the two-site idiom, not a double wrap); 0x701FE9 has
// its own.
static SpriteFlushIndexedDraw_t SpriteFlushIndexedDraw_orig;
static SpriteFlushIndexedDraw_t PostFxFlush_701FE9_orig;

// Window flags owned by coronaShield.cpp (coronaShield.h exports them).
// Declared here instead of including that header: this TU's SEH latch is the
// SPRITE_WIN_FLUSH depth in spriteWindow.cpp, and a visible extern of a
// same-named global would be a silent name capture worth avoiding.
// coronaShield.h does not declare it; the latch is consumed through
// SpriteFlushShield_IsOpen() declared in the header above.
// g_inCoronasRender is the shared MIRROR of the SPRITE_WIN_CORONAS depth: the
// producer body in coronaShield.cpp opens it, the hand-off below closes one
// level and re-derives this bool - it is never hand-cleared here.
extern bool g_inCoronasRender;
extern bool g_coronaBodyDone;
extern bool g_inPointLightsRender;

// ---------------------------------------------------------------------------
// Window-close canonical re-sync - source :1366-1419.
// The park-and-set shield can leave every layer holding the corona additive
// block (blend ON, ONE/ONE, ZWRITE OFF). A later consumer whose entry
// contract EQUALS that cached value would no-op and inherit it, and any raw
// writer in between re-creates the cache<->device split. Push the canonical
// world signature - normal-alpha blending (blend ON, SRCALPHA/INVSRCALPHA,
// BLENDOP ADD), ZWRITE TRUE, depth contract complete - through L1+L2+L3 so
// every later consumer starts cache-consistent and its own differing sets
// TRANSITION instead of no-op'ing.
// ---------------------------------------------------------------------------
static void
spriteWindowCloseResync(bool batchDrawn)
{
	if(!g_coronaBodyDone)
		return;
	// ORDERING CONTRACT: the hand-off is consumed ONLY by a flush that
	// actually rasterises a non-empty buffered batch (batchDrawn == the
	// 0xC6A158 count read at hook entry, before 0x70CF76 drains it). The
	// second draw site (0x70CF9B, after the drain) and any empty flush used
	// to consume g_coronaBodyDone, close the CORONA level and push the
	// canonical normal-alpha signature BEFORE the deferred batch arrived; the
	// real batch then flushed in a quiet window with blend=1 src=5 dst=6 (the
	// class-C block grid). An empty flush leaves every flag and level alone so
	// the CORONA window stays open until the batch flush consumes it.
	if(!batchDrawn)
		return;
	g_coronaBodyDone = false;
	// CCoronas window, depth-counted (SPRITE_WIN_CORONAS): the hand-off means
	// the producer body that armed it has finished, so consume exactly ONE
	// level - the opener is the producer body (coronaShield.cpp, and the
	// CCoronas entry once it migrates). The close is GUARDED: a body that
	// armed body-done without a tracked open must not underflow (the manager
	// receipts one underflow and keeps depth 0), and a level still open after
	// this close (a second, unflushed body) is force-released by the frame
	// net, never silently forgotten.
	// The shared mirror is RE-DERIVED from the depth instead of hand-cleared:
	// it stays TRUE while a nested level is still open, which the old
	// unconditional clear could not express - and it can never claim a
	// closed window while a level leaks.
	if(SpriteWindow_IsOpen(SPRITE_WIN_CORONAS))
		SpriteWindow_Close(SPRITE_WIN_CORONAS);
	g_inCoronasRender = SpriteWindow_IsOpen(SPRITE_WIN_CORONAS);
	// W8: legacyFaithful keeps the flag/level clears above and skips the
	// canonical state push (vanilla flush leaves state as it drew it).
	if(lf_win())
		return;
	// BAKED (corona-shield refactor): the old `spriteFlushShield` fix-node
	// early-out is gone - the canonical push below always runs (default-1
	// behaviour); the INI key is accepted-and-ignored (INI-slimming lane shim).
	if(!d3d9device)
		return;
	// The canonical state push belongs to whichever consumer runs NEXT. When
	// the CClouds producer window is still open, that consumer is a LIVE
	// cloud body: pushing the normal-alpha world signature into the middle of
	// it makes every later cloud flush of that body rasterise cloud1's black
	// RGB surround opaquely (CClouds' authored contract is ONE/ONE, ZWRITE
	// off, ZTEST off), and CClouds has no per-draw shield inside its body to
	// undo it - only the flush-boundary re-assert does. The flag/level clears
	// above have already run, so the hand-off bookkeeping is complete; the
	// state push is deferred to the frame-boundary close (CoronaWindow_Close),
	// which runs with every producer window already force-closed by the frame
	// net.
	if(SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS)){
		if(dbglog_throttle("flushshield_cloud_skip"))
			dbglog("[FlushShield] window closed - canonical push SKIPPED "
			       "(SPRITE_WIN_CLOUDS open: the live cloud body owns the "
			       "state; frame-boundary close pushes the world signature)");
		return;
	}
	// MirrorRestoreState3L order: park->target on L1 and L2 for EVERY state,
	// ONE flush of the RW driver cache, then the raw L3 pins. The flush commits
	// pending[] before any pin, so a later pre-draw flush can never re-publish
	// a pending L2 value over the device.
	// Pre-resync device TFACTOR for the receipt below: the sprite writers leak
	// a per-puff TEXTUREFACTOR and never restore it ([FlushDraw] tf=D7FFFFFF /
	// 28323027 / 0010100D prove the drift). White 0xFFFFFFFF is the D3D9
	// default and what the canonical textured-diffuse stage-0 chain expects
	// for any later TFACTOR consumer.
	DWORD preTf = 0xFFFFFFFFu;
	bool preTfOk = SUCCEEDED(d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, &preTf));
	// ALPHABLENDENABLE / VERTEXALPHAENABLE, SRCBLEND, DESTBLEND, BLENDOP
	// (no rw twin), ZWRITEENABLE - each parked on the opposite canonical value.
	pipeRwParkSet(rwRENDERSTATEVERTEXALPHAENABLE, (RwUInt32)FALSE, (RwUInt32)TRUE);
	pipeRwParkSet(rwRENDERSTATESRCBLEND,
	              (RwUInt32)rwBLENDINVSRCALPHA, (RwUInt32)rwBLENDSRCALPHA);
	pipeRwParkSet(rwRENDERSTATEDESTBLEND,
	              (RwUInt32)rwBLENDSRCALPHA, (RwUInt32)rwBLENDINVSRCALPHA);
	pipeRwParkSet(rwRENDERSTATEZWRITEENABLE, (RwUInt32)FALSE, (RwUInt32)TRUE);
	pipeL2ParkSet(D3DRS_ALPHABLENDENABLE, (RwUInt32)FALSE, (RwUInt32)TRUE);
	pipeL2ParkSet(D3DRS_SRCBLEND,
	              (RwUInt32)D3DBLEND_INVSRCALPHA, (RwUInt32)D3DBLEND_SRCALPHA);
	pipeL2ParkSet(D3DRS_DESTBLEND,
	              (RwUInt32)D3DBLEND_SRCALPHA, (RwUInt32)D3DBLEND_INVSRCALPHA);
	pipeL2ParkSet(D3DRS_BLENDOP,
	              (RwUInt32)D3DBLENDOP_REVSUBTRACT, (RwUInt32)D3DBLENDOP_ADD);
	pipeL2ParkSet(D3DRS_ZWRITEENABLE, (RwUInt32)FALSE, (RwUInt32)TRUE);
	// TEXTUREFACTOR: no rw twin (L2 park->target + L3 pin only), canonical
	// D3D9 default white. Park 0 differs from the target so a cache hit on the
	// leaked value cannot swallow the reset.
	pipeL2ParkSet(D3DRS_TEXTUREFACTOR, (RwUInt32)0x00000000,
	              (RwUInt32)0xFFFFFFFF);
	_rwD3D9RenderStateFlushCache();
	// L3 pin == the L2 targets just committed.
	pipeL3Set(D3DRS_ALPHABLENDENABLE, (DWORD)TRUE);
	pipeL3Set(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	pipeL3Set(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	pipeL3Set(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	pipeL3Set(D3DRS_ZWRITEENABLE, (DWORD)TRUE);
	pipeL3Set(D3DRS_TEXTUREFACTOR, (DWORD)0xFFFFFFFF);
	// Complete the depth contract (ZENABLE/ZFUNC; ZTEST has the rw twin).
	// Cheap early-out when the device already holds it.
	SpriteEnforceDepthContract();
	if(dbglog_throttle("flushshield_resync"))
		dbglog("[FlushShield] window closed - canonical world signature "
		       "pushed L1+L2+L3 (blend=1 src=SRCALPHA dst=INVSRCALPHA "
		       "op=ADD zwrite=1 ztest=1 tf=%08X->%08X ok=%d)",
		       (unsigned)preTf, 0xFFFFFFFFu, preTfOk ? 1 : 0);
}

// ===========================================================================
// [SpriteQuad] flush receipt (class-E diagnostic: giant flat saturated
// triangles/rectangles and flat squares where radial coronas should be).
//
// Both flush hooks intercept the 5-arg cdecl RwIm2DRenderIndexedPrimitive
// call (0x734EA0), so `verts` is the caller's RwIm2DVertex array (x,y are
// screen pixels, RwD3D9Vertex x/y at offset 0/4). For each 6-index quad
// group we measure its screen-space bounding box and report half of the
// larger extent as the quad half-size in pixels; a missing index list falls
// back to consecutive 4-vertex groups. The scan is bounded (<= 512 quads,
// <= 2048 verts) and wrapped in SEH because the pointer comes from the game.
//
// Vanilla has NO provable maximum quad size (no cap in CSprite::FlushSprite-
// Buffer 0x70CF20 or 0x70E780; the point-light entries are uncapped too,
// docs/reports/ground-light-pool.md), so NOTHING is clamped here - the
// receipt value is saturated at 1,000,000 px only for bounded logging.
//
// One bounded line per ~5 s per tag slot:
//   [SpriteQuad] tag=<tag> count=<quads> maxSize=<n>px s0Bound=<0|1>
//                texSize=<w>x<h> col=(r,g,b,a)
// count = quads submitted in the interval; s0Bound/texSize = raw device
// stage-0 texture at the flush (authoritative at the draw boundary);
// col = vertex colour (RwIm2DVertexGet*) of the largest quad seen. If a
// flush runs with s0 unbound, a separate bounded line
//   [SpriteQuad] s0=NULL tag=<tag>
// is emitted (~once per 5 s). No bind is forced: the intended texture lives
// in the producer's RW cache and is not provably missing from the flush, so
// a guessed bind could only invent a wrong texture.
// ===========================================================================
// texFmt: D3DFORMAT of the bound level-0 surface (0 = none). Added because
// the RwRaster header alone cannot settle the "opaque alpha" question: the
// point-light/cloud raster reads cFormat=6 (rwRASTERFORMAT888, 24-bit, no
// alpha channel per RwRasterGetFormatMacro) while depth reads 32, and only
// the D3D surface format says which one the sampler actually sees
// (21=A8R8G8B8 has alpha, 22=X8R8G8B8 / 23=R8G8B8 sample alpha as 1 -> a
// SRCALPHA/INVSRCALPHA draw paints the black RGB surround opaquely).
static void
spriteQuadStage0(int *s0Bound, int *texW, int *texH, unsigned *texFmt)
{
	*s0Bound = 0;
	*texW = 0;
	*texH = 0;
	*texFmt = 0;
	if(!d3d9device)
		return;
	IDirect3DBaseTexture9 *base = NULL;
	__try{
		if(SUCCEEDED(d3d9device->GetTexture(0, &base)) && base){
			D3DSURFACE_DESC sd;
			if(SUCCEEDED(((IDirect3DTexture9*)base)->GetLevelDesc(0, &sd))){
				*texW = (int)sd.Width;
				*texH = (int)sd.Height;
				*texFmt = (unsigned)sd.Format;
			}
			*s0Bound = 1;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*s0Bound = 0;
		*texW = 0;
		*texH = 0;
		*texFmt = 0;
	}
	if(base)
		base->Release();	// GetTexture AddRef'd once
}

static void
spriteQuadFlushMeasure(const void *verts, int nverts, const void *indices,
                       int nindices, unsigned *outMaxHalfPx, unsigned *outQuads,
                       RwUInt8 *outR, RwUInt8 *outG, RwUInt8 *outB, RwUInt8 *outA)
{
	unsigned maxHalf = 0, quads = 0;
	RwUInt8 cr = 0, cg = 0, cb = 0, ca = 0;
	__try{
		if(verts && nverts > 0){
			const RwIm2DVertex *v = (const RwIm2DVertex*)verts;
			int nv = nverts;
			if(nv > 2048) nv = 2048;
			const RwImVertexIndex *idx = (indices && nindices >= 6)
				? (const RwImVertexIndex*)indices : NULL;
			int groups, stride;
			if(idx){
				groups = nindices / 6;
				stride = 6;
			}else{
				groups = (nv + 3) / 4;
				stride = 0;	// vertex-indexed groups of 4
			}
			if(groups > 512) groups = 512;
			for(int g = 0; g < groups; g++){
				float minx = 0.0f, maxx = 0.0f, miny = 0.0f, maxy = 0.0f;
				int n = 0;
				const int count = stride ? stride : 4;
				for(int k = 0; k < count; k++){
					const int vi = stride ? (int)idx[g * stride + k]
					                      : (g * 4 + k);
					if(vi < 0 || vi >= nv)
						continue;
					const float x = v[vi].x, y = v[vi].y;
					if(!(x == x) || !(y == y))
						continue;	// NaN never contributes
					if(n == 0){
						minx = maxx = x;
						miny = maxy = y;
					}else{
						if(x < minx) minx = x;
						if(x > maxx) maxx = x;
						if(y < miny) miny = y;
						if(y > maxy) maxy = y;
					}
					n++;
				}
				if(n < 2)
					continue;
				quads++;
				const float mw = maxx - minx, mh = maxy - miny;
				float m = mw > mh ? mw : mh;
				if(!(m < 2000000.0f))
					m = 2000000.0f;	// receipt-only saturation
				const unsigned half = (unsigned)(m * 0.5f);
				if(half >= maxHalf){
					maxHalf = half;
					const int vi = stride ? (int)idx[g * stride] : (g * 4);
					if(vi >= 0 && vi < nv){
						cr = (RwUInt8)RwIm2DVertexGetRed(&v[vi]);
						cg = (RwUInt8)RwIm2DVertexGetGreen(&v[vi]);
						cb = (RwUInt8)RwIm2DVertexGetBlue(&v[vi]);
						ca = (RwUInt8)RwIm2DVertexGetAlpha(&v[vi]);
					}
				}
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		maxHalf = 0;
		quads = 0;
		cr = cg = cb = ca = 0;
	}
	*outMaxHalfPx = maxHalf;
	*outQuads = quads;
	*outR = cr;
	*outG = cg;
	*outB = cb;
	*outA = ca;
}

static double s_quadFlushLastEmitMs[2];
static double s_quadFlushLastS0NullMs[2];
static unsigned s_quadFlushCount[2];
static unsigned s_quadFlushMaxHalfPx[2];
static RwUInt8 s_quadFlushCol[2][4];
// Producer attribution (task: "identify the producer of those huge
// flush70CF20 batches"). Every flush is bucketed by the producer window that
// is open at its entry - the manager depth is the witness a flush never
// clears, so the bucket cannot be flipped mid-flush. Four buckets:
//   0 cloud (SPRITE_WIN_CLOUDS, CClouds::Render: exe flush sites 0x714019 /
//     0x71422A / 0x714387 / 0x719B26 -> 0x70CF20; note 0x715EFB is NOT one of
//     them: it is CClouds::RenderBottomFromHeight 0x7154B0, a quiet-window
//     alpha-blended sprites flush - see night-glow-band-analysis.md)
//   1 corona (SPRITE_WIN_CORONAS, CCoronas::Render tail 0x6FB621 + the
//     RenderReflections flush 0x6FB9C2)
//   2 pointlight (SPRITE_WIN_POINTLIGHTS, CPointLights tail 0x700BCD)
//   3 quiet (none open - the deferred / world-side flushes)
// One 5 s line carries the whole split, so the interval budget is unchanged.
enum { QUAD_WIN_CLOUD = 0, QUAD_WIN_CORONA = 1, QUAD_WIN_PL = 2,
       QUAD_WIN_QUIET = 3, QUAD_WIN_N = 4 };
static const char *kQuadWinName[QUAD_WIN_N] =
	{ "cloud", "corona", "pl", "quiet" };
static unsigned s_quadFlushWinQuads[2][QUAD_WIN_N];
static unsigned s_quadFlushWinMaxHalf[2][QUAD_WIN_N];
static unsigned s_quadFlushN[2];		// flush calls in the interval
static unsigned s_quadFlushBatchMax[2];	// largest *(int*)0xC6A158 seen
static unsigned s_quadFlushMaxWin[2];	// bucket that owns maxSize
static unsigned s_quadFlushMaxFvf[2];	// device FVF at that flush
static float    s_quadFlushMaxDiv[2];	// size-math global at that flush

// Per-caller buckets (bounded): key = normalized exe flush call site (see
// spriteFlushMapCaller) or the raw stack return address when unmapped.
// Fixed 12 slots + one overflow counter; emitted compactly inside the same
// 5 s [SpriteQuad] line, then reset with the other interval counters.
enum { QUAD_CALLER_N = 12, QUAD_CALLER_SHOW = 8 };
static unsigned s_quadCallerKey[2][QUAD_CALLER_N];
static unsigned s_quadCallerQuads[2][QUAD_CALLER_N];
static unsigned s_quadCallerFlushes[2][QUAD_CALLER_N];
static unsigned s_quadCallerOverflow[2];
// Unattributed flushes (the stack scan found no plausible exe caller, so
// callerVal == 0): previously dropped from the caller list, which made the
// per-caller quads/flushes sum disagree with count/flushes (log 04:37:54:
// callers summed 4000/500 vs count=279693/flushes=1250). Now tallied in
// their own bounded "unmapped" bucket so the sums always reconcile.
static unsigned s_quadCallerUnmappedQuads[2];
static unsigned s_quadCallerUnmappedFlushes[2];

static unsigned
spriteQuadFlushWinClass(void)
{
	if(SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS))
		return QUAD_WIN_CLOUD;
	if(SpriteWindow_IsOpen(SPRITE_WIN_CORONAS))
		return QUAD_WIN_CORONA;
	if(SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS))
		return QUAD_WIN_PL;
	return QUAD_WIN_QUIET;
}

// Normalize a captured stack return address to an exe flush call site.
// Direct call sites: ret-5 is E8 rel32 -> 0x70CF20, so return ret-5. The two
// tail-jmp producers (0x6FB621 CCoronas::Render end, 0x700BCD CPointLights
// end) leave no return address of their own; the stack return is the
// producer's caller - map the three known RenderEffects call sites.
// Everything else (the seven buffer-full writer tail jmps 0x70E48C/0x70E76F/
// 0x70EA9F/0x70EDD1/0x70F409/0x70F531/0x70F756, or another module's deferred
// caller) is returned raw so the caller buckets still name it.
static unsigned
spriteFlushMapCaller(unsigned ret)
{
	if(!ret)
		return 0;
	__try{
		if(*(const BYTE *)(ret - 5) == 0xE8){
			const DWORD tgt = *(const DWORD *)(ret - 4) + (ret - 5) + 5;
			if(tgt == 0x70CF20u)
				return (ret - 5) & 0xFFFFFFu;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
	}
	if(ret == 0x53E193u)
		return 0x6FB621u;	// call CCoronas::Render (0x53E18E)
	if(ret == 0x53DE70u || ret == 0x53E222u)
		return 0x700BCDu;	// call CPointLights::Render (0x53DE6B/0x53E21D)
	return ret & 0xFFFFFFu;
}

// Call-site shape test for a candidate return address: E8 rel32, FF /2 r/m32,
// FF /2 [reg+disp8] or FF /2 [mem/reg+disp32]. SEH-guarded (v may point into a
// non-readable region if the stack slot held data).
static bool
spriteFlushLooksCall(DWORD v)
{
	bool looksCall = false;
	__try{
		const BYTE *p = (const BYTE *)(DWORD_PTR)v;
		if(p[-5] == 0xE8)
			looksCall = true;	// call rel32
		else if(p[-2] == 0xFF && (p[-1] & 0x38) == 0x10)
			looksCall = true;	// call r/m32
		else if(p[-3] == 0xFF && (p[-2] & 0x38) == 0x10)
			looksCall = true;	// call [reg+disp8]
		else if(p[-6] == 0xFF && (p[-5] & 0x38) == 0x10)
			looksCall = true;	// call [mem] / call [reg+disp32]
	}__except(EXCEPTION_EXECUTE_HANDLER){
		looksCall = false;
	}
	return looksCall;
}

// Bounded 64-dword upward stack walk from the hook's return-address slot for
// the first plausible exe .text return address (0x401000..0x856000), skipping
// 0x70CF20 itself and requiring a call-pattern byte before the candidate so a
// heap/data value that happens to land in .text is rejected.
//
// 0x70CF20 is a 5-argument cdecl callee with no prologue: the immediate return
// address into its caller is 5 arguments above the hook's own return slot
// (sp[6]). When that value is outside the exe .text range it belongs to an
// external module (SALodLights.asi resolves 0x70CF20 and flushes from its own
// image at 0x1000xxxx) - return 0 (unmapped) instead of walking deeper frames
// and attributing a stale exe address (previously logged 6FB482/529350
// mid-instruction stack noise). Callers must pass the addresses obtained
// directly in the hook frame.
static unsigned
spriteFlushScanCaller(void *retSlot)
{
	unsigned ret = 0;
	__try{
		const DWORD *sp = (const DWORD *)retSlot;
		const DWORD imm = sp[6];
		// External-module caller: unmapped by design, do not walk deeper.
		if(imm == 0 || (imm >= 0x401000u && imm < 0x856000u)){
			for(int i = 6; i < 64; i++){
				const DWORD v = sp[i];
				if(v < 0x401000u || v >= 0x856000u)
					continue;
				if(v >= 0x70CF00u && v < 0x70D000u)
					continue;
				if(!spriteFlushLooksCall(v))
					continue;
				ret = v;
				break;
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		ret = 0;
	}
	return spriteFlushMapCaller(ret);
}

static void
spriteQuadFlushReceipt(int slot, const char *tag, const void *verts, int nverts,
                       const void *indices, int nindices, int batch,
                       unsigned callerVal)
{
	if(slot < 0 || slot > 1 || !d3d9device)
		return;
	// Producer bucket + batch size, read BEFORE the draw (reads only).
	const unsigned win = spriteQuadFlushWinClass();
	if(slot < 2){
		if(s_quadFlushN[slot] < 0xFFFFFFFFu)
			s_quadFlushN[slot]++;
		if(batch > 0 && (unsigned)batch > s_quadFlushBatchMax[slot])
			s_quadFlushBatchMax[slot] = (unsigned)batch;
	}
	int s0Bound = 0, tw = 0, th = 0;
	unsigned tfmt = 0;
	spriteQuadStage0(&s0Bound, &tw, &th, &tfmt);
	const double now = perfNow();
	// s0 unbound at the draw boundary: receipt only (no guessed bind).
	if(!s0Bound &&
	   (s_quadFlushLastS0NullMs[slot] == 0.0 ||
	    now - s_quadFlushLastS0NullMs[slot] >= 5000.0)){
		s_quadFlushLastS0NullMs[slot] = now;
		dbglog("[SpriteQuad] s0=NULL tag=%s", tag);
	}
	unsigned halfPx = 0, quads = 0;
	RwUInt8 cr = 0, cg = 0, cb = 0, ca = 0;
	spriteQuadFlushMeasure(verts, nverts, indices, nindices,
	                       &halfPx, &quads, &cr, &cg, &cb, &ca);
	if(quads > 0 && s_quadFlushCount[slot] < 0x7FFFFFFFu - quads)
		s_quadFlushCount[slot] += quads;
	if(slot < 2){
		if(win < QUAD_WIN_N){
			s_quadFlushWinQuads[slot][win] += quads;
			if(halfPx >= s_quadFlushWinMaxHalf[slot][win])
				s_quadFlushWinMaxHalf[slot][win] = halfPx;
		}
		// Per-caller bucket (0x70CF20 slot only): bounded fixed table.
		if(callerVal){
			int at = -1, freeSlot = -1;
			for(int i = 0; i < QUAD_CALLER_N; i++){
				if(s_quadCallerKey[slot][i] == callerVal){ at = i; break; }
				if(freeSlot < 0 && s_quadCallerKey[slot][i] == 0)
					freeSlot = i;
			}
			if(at < 0)
				at = freeSlot;
			if(at >= 0){
				if(s_quadCallerKey[slot][at] == 0)
					s_quadCallerKey[slot][at] = callerVal;
				if(s_quadCallerQuads[slot][at] < 0x7FFFFFFFu - quads)
					s_quadCallerQuads[slot][at] += quads;
				if(s_quadCallerFlushes[slot][at] < 0x7FFFFFFFu)
					s_quadCallerFlushes[slot][at]++;
			}else{
				if(s_quadCallerOverflow[slot] < 0x7FFFFFFFu)
					s_quadCallerOverflow[slot]++;
			}
		}else{
			// Stack scan failed (callerVal == 0): attribute to "unmapped"
			// instead of dropping, so quads/flushes sums reconcile.
			if(s_quadCallerUnmappedQuads[slot] < 0x7FFFFFFFu - quads)
				s_quadCallerUnmappedQuads[slot] += quads;
			if(s_quadCallerUnmappedFlushes[slot] < 0x7FFFFFFFu)
				s_quadCallerUnmappedFlushes[slot]++;
		}
	}
	if(halfPx >= s_quadFlushMaxHalfPx[slot]){
		s_quadFlushMaxHalfPx[slot] = halfPx;
		s_quadFlushCol[slot][0] = cr;
		s_quadFlushCol[slot][1] = cg;
		s_quadFlushCol[slot][2] = cb;
		s_quadFlushCol[slot][3] = ca;
		if(slot < 2){
			s_quadFlushMaxWin[slot] = win;
			DWORD fvf = 0;
			if(SUCCEEDED(d3d9device->GetFVF(&fvf)))
				s_quadFlushMaxFvf[slot] = fvf;
			// Size-math global at the flush that owns maxSize: the exe's
			// CalcScreenCoors (0x70CE30) copies [0xC3EF9C] into its
			// transform block, and the buffered-sprite writers plus
			// CClouds::Render divide their screen size by the same global
			// (xrefs 0x70E67A / 0x70E9C4 / 0x713B46 ...), so a ~0 / NaN /
			// inf here is exactly the "sprite size derived from a garbage
			// scale" hypothesis behind maxSize=2338px. One SEH-guarded
			// float read, and only when a real quad owns the max (never
			// per flush, never on an empty flush).
			float div = -1.0f;
			if(halfPx > 0){
				__try{
					div = *(const float *)0xC3EF9C;
				}__except(EXCEPTION_EXECUTE_HANDLER){
					div = -1.0f;
				}
			}else{
				div = s_quadFlushMaxDiv[slot];
			}
			s_quadFlushMaxDiv[slot] = div;
		}
	}
	if(s_quadFlushLastEmitMs[slot] != 0.0 &&
	   now - s_quadFlushLastEmitMs[slot] < 5000.0)
		return;
	// Compact bounded per-caller list: up to QUAD_CALLER_SHOW buckets
	// "key=quads/flushes", then a hidden/overflow count.
	char callerBuf[192];
	{
		int pos = 0;
		unsigned shown = 0, hidden = 0;
		callerBuf[0] = 0;
		for(int i = 0; i < QUAD_CALLER_N && slot < 2; i++){
			if(s_quadCallerKey[slot][i] == 0)
				continue;
			if(shown >= QUAD_CALLER_SHOW){
				hidden++;
				continue;
			}
			const int n = snprintf(callerBuf + pos, sizeof(callerBuf) - (size_t)pos,
			                       "%s%06X=%u/%u", shown ? "," : "",
			                       s_quadCallerKey[slot][i],
			                       s_quadCallerQuads[slot][i],
			                       s_quadCallerFlushes[slot][i]);
			if(n > 0 && (size_t)(pos + n) < sizeof(callerBuf)){
				pos += n;
				shown++;
			}else{
				break;
			}
		}
		if(slot < 2 &&
		   (s_quadCallerUnmappedQuads[slot] ||
		    s_quadCallerUnmappedFlushes[slot])){
			const int n = snprintf(callerBuf + pos, sizeof(callerBuf) - (size_t)pos,
			                       "%sunmapped=%u/%u", pos ? "," : "",
			                       s_quadCallerUnmappedQuads[slot],
			                       s_quadCallerUnmappedFlushes[slot]);
			if(n > 0 && (size_t)(pos + n) < sizeof(callerBuf))
				pos += n;
		}
		if(slot < 2 && (hidden || s_quadCallerOverflow[slot])){
			snprintf(callerBuf + pos, sizeof(callerBuf) - (size_t)pos,
			         "%s+%u", pos ? "," : "",
			         hidden + s_quadCallerOverflow[slot]);
		}
		if(callerBuf[0] == 0)
			snprintf(callerBuf, sizeof(callerBuf), "none");
	}
	dbglog("[SpriteQuad] tag=%s count=%u maxSize=%upx s0Bound=%d "
	       "texSize=%dx%d col=(%u,%u,%u,%u) "
	       "flushes=%u batchMax=%u win(quads c=%u o=%u p=%u q=%u) "
	       "winMax(c=%u o=%u p=%u q=%u) maxWin=%s fvf=0x%X s0fmt=%u "
	       "g39c=%.6g callers(%s)",
	       tag, s_quadFlushCount[slot], s_quadFlushMaxHalfPx[slot],
	       s0Bound, tw, th,
	       (unsigned)s_quadFlushCol[slot][0],
	       (unsigned)s_quadFlushCol[slot][1],
	       (unsigned)s_quadFlushCol[slot][2],
	       (unsigned)s_quadFlushCol[slot][3],
	       s_quadFlushN[slot], s_quadFlushBatchMax[slot],
	       s_quadFlushWinQuads[slot][QUAD_WIN_CLOUD],
	       s_quadFlushWinQuads[slot][QUAD_WIN_CORONA],
	       s_quadFlushWinQuads[slot][QUAD_WIN_PL],
	       s_quadFlushWinQuads[slot][QUAD_WIN_QUIET],
	       s_quadFlushWinMaxHalf[slot][QUAD_WIN_CLOUD],
	       s_quadFlushWinMaxHalf[slot][QUAD_WIN_CORONA],
	       s_quadFlushWinMaxHalf[slot][QUAD_WIN_PL],
	       s_quadFlushWinMaxHalf[slot][QUAD_WIN_QUIET],
	       (s_quadFlushMaxWin[slot] < QUAD_WIN_N)
	           ? kQuadWinName[s_quadFlushMaxWin[slot]] : "?",
	       (unsigned)s_quadFlushMaxFvf[slot], tfmt,
	       (double)s_quadFlushMaxDiv[slot], callerBuf);
	s_quadFlushCount[slot] = 0;
	s_quadFlushMaxHalfPx[slot] = 0;
	s_quadFlushN[slot] = 0;
	s_quadFlushBatchMax[slot] = 0;
	s_quadFlushMaxFvf[slot] = 0;
	s_quadFlushMaxDiv[slot] = -1.0f;
	for(int i = 0; i < QUAD_WIN_N; i++){
		s_quadFlushWinQuads[slot][i] = 0;
		s_quadFlushWinMaxHalf[slot][i] = 0;
	}
	if(slot < 2){
		for(int i = 0; i < QUAD_CALLER_N; i++){
			s_quadCallerKey[slot][i] = 0;
			s_quadCallerQuads[slot][i] = 0;
			s_quadCallerFlushes[slot][i] = 0;
		}
		s_quadCallerOverflow[slot] = 0;
		s_quadCallerUnmappedQuads[slot] = 0;
		s_quadCallerUnmappedFlushes[slot] = 0;
	}
	s_quadFlushLastEmitMs[slot] = now;
}

// ===========================================================================
// [SfFlushAdd] flush-boundary additive re-assert (deferred-tail batch)
// ===========================================================================
// Residual Mechanism 2 (docs/reports/light-cone-black-analysis.md §3.2): the
// point-light / corona tail flush (0x700BCD / 0x6FB621 -> 0x70CF20) can land
// AFTER the producer body's exit replay restored the pre-body state (logs:
// blend=0 src=5 dst=6). The batch then rasterises with REPLACE / normal alpha:
// cloud1's black RGB surround paints the class-F black cone. The window-close
// resync below runs AFTER the draw and pushes canonical normal-alpha for the
// NEXT consumer - it does NOT touch the batch that is about to draw.
//
// The same holds for the THIRD producer that queues into 0x70CF20 - CClouds
// (CClouds::Render 0x713950 flush sites in the exe, whole-body window
// SPRITE_WIN_CLOUDS). Its batch is drained inside its own body, so the only
// shield that can reach it is this one; see the predicate below. The fourth
// quiet-window caller 0x715EFB is CClouds::RenderBottomFromHeight (0x7154B0),
// which authors SRCALPHA/INVSRCALPHA + cloudmasked (NOT additive) and gets
// SP_Faded instead of SP_AdditiveGlow (docs/reports/night-glow-band-analysis.md).
//
// At flush entry, before the accumulated quads are drawn, re-assert the
// SP_AdditiveGlow block ONLY while a point-light/corona/cloud producer window
// is open (SpriteWindow_IsOpen: the manager depth is the witness a flush never
// clears, unlike the shared g_in* mirrors), or SP_Faded for the quiet-window
// alpha cloud caller. The force runs AFTER the consensus
// re-apply (so a cache consensus cannot undo it) and AFTER
// SpriteFlushShield_Capture() (so Close's __finally replay hands the
// pre-force state back afterwards - every forced state is in the snapshot).
//
// Receipt: bounded to the first SF_FLUSH_ADD_PER_CLASS forced flushes of the
// run PER producer class; the raw device is read before and after the force,
// so the line proves the state the flush actually rasterises with
// (want b=1 src=2 dst=2 op=1 zw=0, or b=1 src=5 dst=6 for the cloudalpha
// class).
// ---------------------------------------------------------------------------
// Receipt budget: first N per PRODUCER CLASS (point-light / corona / cloud /
// deferred / cloudalpha), so extending the force to another producer can never
// burn the other classes' evidence in the first second of a run (the single
// global 16-line budget was exhausted 80 s into the 2026-12-24 capture by one
// class alone). Total bound = 5 x 8 lines per run; still first-N only.
enum { SF_FLUSH_ADD_CLASS_PL = 0, SF_FLUSH_ADD_CLASS_CORONA = 1,
       SF_FLUSH_ADD_CLASS_CLOUD = 2, SF_FLUSH_ADD_CLASS_DEFERRED = 3,
       SF_FLUSH_ADD_CLASS_CLOUDALPHA = 4,
       SF_FLUSH_ADD_CLASSES = 5, SF_FLUSH_ADD_PER_CLASS = 8,
       SF_FLUSH_ADD_SUM_MS = 5000, SF_FLUSH_ADD_SAMPLE_MAX = 8,
       SF_FLUSH_ADD_SAMPLE_CALLERS = 8,
       SF_FLUSH_ADD_SAMPLE_PER_CALLER = 2 };
static int s_sfFlushAddLogCount[SF_FLUSH_ADD_CLASSES];
static const char *kSfFlushAddClsName[SF_FLUSH_ADD_CLASSES] =
	{ "pl", "corona", "cloud", "deferred", "cloudalpha" };
// Bounded per-class outcome tally (replaces first-N-only blindness): pending
// counts for the current 5 s window; forced = additive block written, already
// = quiet-window batch already additive (no-op), fail = incomplete read or
// post-force read-back mismatch. Emitted as one [SfFlushAddSum] line per
// active class per 5 s window (<=4 lines/5 s) so the next run proves the
// deferred force still executes after the first-8 receipt budget is spent.
static unsigned s_sfFlushAddSumForced[SF_FLUSH_ADD_CLASSES];
static unsigned s_sfFlushAddSumAlready[SF_FLUSH_ADD_CLASSES];
static unsigned s_sfFlushAddSumFail[SF_FLUSH_ADD_CLASSES];
static unsigned s_sfFlushAddSumCaller[SF_FLUSH_ADD_CLASSES];
static double   s_sfFlushAddSumLastMs[SF_FLUSH_ADD_CLASSES];
static int      s_sfFlushAddSampleCount = 0;
// Per-caller sampling table: first SF_FLUSH_ADD_SAMPLE_PER_CALLER flushes
// per distinct caller, up to SF_FLUSH_ADD_SAMPLE_CALLERS distinct callers,
// total lines still capped at SF_FLUSH_ADD_SAMPLE_MAX. caller==0 (unattributed
// startup flushes) never consumes a slot.
static unsigned s_sfFlushAddSampleKey[SF_FLUSH_ADD_SAMPLE_CALLERS];
static unsigned s_sfFlushAddSampleUsed[SF_FLUSH_ADD_SAMPLE_CALLERS];
static int      s_sfFlushAddSampleCallers = 0;

static void
spriteFlushAddTally(int cls, int kind, unsigned callerSite)
{
	// kind: 0 = forced, 1 = already additive (no-op), 2 = fail
	if(cls < 0 || cls >= SF_FLUSH_ADD_CLASSES)
		return;
	if(kind == 0)
		s_sfFlushAddSumForced[cls]++;
	else if(kind == 1)
		s_sfFlushAddSumAlready[cls]++;
	else
		s_sfFlushAddSumFail[cls]++;
	s_sfFlushAddSumCaller[cls] = callerSite;
	const double now = perfNow();
	if(s_sfFlushAddSumLastMs[cls] == 0.0){
		s_sfFlushAddSumLastMs[cls] = now;
		return;
	}
	if(now - s_sfFlushAddSumLastMs[cls] < (double)SF_FLUSH_ADD_SUM_MS)
		return;
	if(s_sfFlushAddSumForced[cls] || s_sfFlushAddSumAlready[cls] ||
	   s_sfFlushAddSumFail[cls]){
		dbglog("[SfFlushAddSum] cls=%s forced=%u already=%u fail=%u "
		       "lastCaller=%08X",
		       kSfFlushAddClsName[cls],
		       s_sfFlushAddSumForced[cls],
		       s_sfFlushAddSumAlready[cls],
		       s_sfFlushAddSumFail[cls],
		       s_sfFlushAddSumCaller[cls]);
	}
	s_sfFlushAddSumForced[cls] = 0;
	s_sfFlushAddSumAlready[cls] = 0;
	s_sfFlushAddSumFail[cls] = 0;
	s_sfFlushAddSumLastMs[cls] = now;
}

static void
spriteFlushAddReceipt(const char *where, int cls, int plWin, int corWin,
                      int cloudWin, int bodyDone, unsigned callerSite,
                      DWORD wantB, DWORD wantSrc, DWORD wantDst, DWORD wantOp,
                      DWORD wantZw, DWORD wantZen, DWORD wantZf,
                      DWORD preB, DWORD preSrc, DWORD preDst, DWORD preOp,
                      DWORD preZw, DWORD preZen, DWORD preZf, bool preOk,
                      DWORD postB, DWORD postSrc, DWORD postDst, DWORD postOp,
                      DWORD postZw, DWORD postZen, DWORD postZf, bool postOk)
{
	if(cls < 0 || cls >= SF_FLUSH_ADD_CLASSES)
		return;
	if(s_sfFlushAddLogCount[cls] >= SF_FLUSH_ADD_PER_CLASS)
		return;
	const int n = ++s_sfFlushAddLogCount[cls];
	const bool ok = preOk && postOk &&
		postB   == wantB &&
		postSrc == wantSrc &&
		postDst == wantDst &&
		postOp  == wantOp &&
		postZw  == wantZw &&
		postZen == wantZen &&
		postZf  == wantZf;
	dbglog("[SfFlushAdd] n=%d/%d site=%s caller=%08X "
	       "win(pl=%d corona=%d clouds=%d body=%d) "
	       "pre(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) "
	       "post(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) ok=%d "
	       "(want b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u)",
	       n, (int)SF_FLUSH_ADD_PER_CLASS, where ? where : "?", callerSite,
	       plWin, corWin, cloudWin, bodyDone,
	       (unsigned)preB, (unsigned)preSrc, (unsigned)preDst,
	       (unsigned)preOp, (unsigned)preZw,
	       (unsigned)preZen, (unsigned)preZf, preOk ? 1 : 0,
	       (unsigned)postB, (unsigned)postSrc, (unsigned)postDst,
	       (unsigned)postOp, (unsigned)postZw,
	       (unsigned)postZen, (unsigned)postZf, postOk ? 1 : 0,
	       ok ? 1 : 0,
	       (unsigned)wantB, (unsigned)wantSrc, (unsigned)wantDst,
	       (unsigned)wantOp, (unsigned)wantZw,
	       (unsigned)wantZen, (unsigned)wantZf);
}

// Bounded sampling receipt for the first flushes that ran the forced block
// (plus the first 2 flushes of the quiet alpha cloud caller 0x715EFB even when
// its authored state needed no repair). Per-caller slots: caller==0 startup
// flushes never consume a slot; up to SF_FLUSH_ADD_SAMPLE_CALLERS distinct
// callers, SF_FLUSH_ADD_SAMPLE_PER_CALLER lines each, total capped at
// SF_FLUSH_ADD_SAMPLE_MAX lines per run (the 04:55 run burned all 8 slots on
// caller=00000000 128x128 startup flushes before 0x715EFB ever sampled).
// Names what the batch rasterises with and what the geometry carries:
//   s0 device level-0 desc (dims + D3DFORMAT) and the rw-cache raster
//   pointer/name (cloud1 / cloudmasked / other / null) + its RwRaster header,
//   the alpha-test triple (atest/afunc/aref) and stage-0 alpha combine
//   (aop/aa1/aa2) BEFORE the draw, and the first 4 vertex colours.
// Reads only, SEH-guarded, POD-only; capped at 8 lines per run.
static void
spriteFlushAddSampleReceipt(const char *where, int primType,
                            const void *verts, int nverts,
                            const void *indices, int nindices,
                            unsigned callerSite)
{
	if(s_sfFlushAddSampleCount >= SF_FLUSH_ADD_SAMPLE_MAX)
		return;
	if(callerSite == 0u)
		return;	// unattributed startup flush: never consume a slot
	if(callerSite == 0x715EFBu && nverts < 4)
		return;	// empty/native startup-style draw: not a cloud batch
	// Per-caller slot: allocate up to SF_FLUSH_ADD_SAMPLE_CALLERS distinct
	// callers, 2 lines each; oldest callers are never displaced.
	int slot = -1;
	for(int i = 0; i < s_sfFlushAddSampleCallers; i++){
		if(s_sfFlushAddSampleKey[i] == callerSite){
			slot = i;
			break;
		}
	}
	if(slot < 0){
		if(s_sfFlushAddSampleCallers >= SF_FLUSH_ADD_SAMPLE_CALLERS)
			return;	// caller table full: bounded
		slot = s_sfFlushAddSampleCallers++;
		s_sfFlushAddSampleKey[slot] = callerSite;
		s_sfFlushAddSampleUsed[slot] = 0u;
	}else if(s_sfFlushAddSampleUsed[slot] >=
	         (unsigned)SF_FLUSH_ADD_SAMPLE_PER_CALLER){
		return;	// already sampled this caller
	}
	s_sfFlushAddSampleUsed[slot]++;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	const int n = ++s_sfFlushAddSampleCount;
	const char *texName = "?";
	int s0w = 0, s0h = 0;
	unsigned s0fmt = 0;
	long rwW = -1, rwH = -1, rwD = -1, rwF = -1;
	unsigned texRas = 0;
	DWORD atest = 0xFFFFFFFFu, aref = 0xFFFFFFFFu, afunc = 0xFFFFFFFFu;
	DWORD aop = 0xFFFFFFFFu, aa1 = 0xFFFFFFFFu, aa2 = 0xFFFFFFFFu;
	DWORD cop = 0xFFFFFFFFu, ca1 = 0xFFFFFFFFu, ca2 = 0xFFFFFFFFu;
	unsigned vcol[16];
	for(int i = 0; i < 16; i++)
		vcol[i] = 0u;
	int vn = 0;
	// Declared OUTSIDE the SEH fence: GetTexture AddRef'd once and a fault in
	// GetLevelDesc (SEH handler below) must still balance the reference.
	IDirect3DBaseTexture9 *base = NULL;
	__try{
		if(SUCCEEDED(dev->GetTexture(0, &base)) && base){
			D3DSURFACE_DESC sd;
			if(SUCCEEDED(((IDirect3DTexture9*)base)->GetLevelDesc(0, &sd))){
				s0w = (int)sd.Width;
				s0h = (int)sd.Height;
				s0fmt = (unsigned)sd.Format;
			}
		}
		dev->GetRenderState(D3DRS_ALPHATESTENABLE, &atest);
		dev->GetRenderState(D3DRS_ALPHAREF, &aref);
		dev->GetRenderState(D3DRS_ALPHAFUNC, &afunc);
		dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &aop);
		dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
		dev->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
		dev->GetTextureStageState(0, D3DTSS_COLOROP, &cop);
		dev->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
		dev->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
		RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
		const RwRaster *ras = (const RwRaster*)(DWORD_PTR)texRas;
		if(ras){
			rwW = (long)ras->width;
			rwH = (long)ras->height;
			rwD = (long)ras->depth;
			rwF = (long)ras->cFormat;
		}
		const RwTexture *cloud1 = *(const RwTexture *const *)0xC6AA78;
		const RwTexture *cloudMasked = *(const RwTexture *const *)0xC6AA7C;
		if(!texRas)
			texName = "null";
		else if(cloud1 && cloud1->raster == ras)
			texName = "cloud1";
		else if(cloudMasked && cloudMasked->raster == ras)
			texName = "cloudmasked";
		else
			texName = "other";
		if(verts && nverts > 0){
			const RwIm2DVertex *v = (const RwIm2DVertex*)verts;
			int lim = nverts < 4 ? nverts : 4;
			for(int i = 0; i < lim; i++){
				vcol[i * 4 + 0] = (unsigned)RwIm2DVertexGetRed(&v[i]);
				vcol[i * 4 + 1] = (unsigned)RwIm2DVertexGetGreen(&v[i]);
				vcol[i * 4 + 2] = (unsigned)RwIm2DVertexGetBlue(&v[i]);
				vcol[i * 4 + 3] = (unsigned)RwIm2DVertexGetAlpha(&v[i]);
			}
			vn = lim;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// bounded containment: never propagate a bad game pointer.
	}
	if(base)
		base->Release();	// GetTexture AddRef'd once (API + SEH-fault path)
	dbglog("[SfFlushAddSample] n=%d/%d site=%s caller=%08X prim=%d nv=%d ni=%d "
	       "s0(%dx%d fmt=%u) rwTex(%ldx%ld d=%ld f=%ld ras=%p tex=%s) "
	       "atest=%u afunc=%u aref=%u "
	       "s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
	       "vcol=[%u,%u,%u,%u|%u,%u,%u,%u|%u,%u,%u,%u|%u,%u,%u,%u] vn=%d",
	       n, (int)SF_FLUSH_ADD_SAMPLE_MAX, where ? where : "?", callerSite,
	       primType, nverts, nindices,
	       s0w, s0h, s0fmt, rwW, rwH, rwD, rwF, (void*)texRas, texName,
	       (unsigned)atest, (unsigned)afunc, (unsigned)aref,
	       (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
	       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
	       vcol[0], vcol[1], vcol[2], vcol[3],
	       vcol[4], vcol[5], vcol[6], vcol[7],
	       vcol[8], vcol[9], vcol[10], vcol[11],
	       vcol[12], vcol[13], vcol[14], vcol[15], vn);
}

// ===========================================================================
// [SfFlushCorona] quiet-window corona-atlas discriminator (residual sparkle
// dots, docs/reports/sparkle-dots-residual-fix.md).
// ===========================================================================
// The residual "black square with a coloured centre dot" is a glow/corona
// atlas sprite drawn WITHOUT additive blending: the game's corona textures
// (CCoronas::Init fills the 10-slot RwTexture* array at 0xC3E000 with
// coronastar/coronamoon/coronareflect/coronaheadlightline/coronaringb) are
// X8R8G8B8 (no alpha channel -> the sampler returns alpha 1), black RGB
// surround + bright centre. Under ONE/ONE only the dot adds; under REPLACE
// (blend off) or SRCALPHA/INVSRCALPHA the black surround writes opaquely.
//
// The batches that reach 0x70CF20 in a QUIET window are the SilentPatch-
// deferred CCoronas tail batch and the SALodLights LOD-corona batches (the
// SALodLights.asi module resolves CSprite::RenderBufferedOneXLUSprite_
// Rotate_Aspect 0x70E780 + CSprite::FlushSpriteBuffer 0x70CF20 + 0xC3E000
// itself and flushes from its own module code, so the stack-scan caller
// attribution is unmapped/0). The device state at those flushes alternates
// between the exit-restore normal-alpha shape (1/5/6 -> forced) and a
// blend-off shape (blend=0 src=5 dst=6 -> the old shape gate skipped it and
// the corona atlas rasterised opaquely = the residual dots).
//
// Discriminator: the bound stage-0 texture (rw cache L1, what the draw will
// commit) is one of the game's corona RwTextures. That is precisely the
// additive-glow producer family; every other quiet-window sprite texture
// (cloudmasked at 0x715EFB, cloud1, world/car/ped textures) fails the match
// and keeps the existing shape gate. Reads only, SEH-guarded; returns the
// matching array slot (0..9) or -1.
static int
spriteFlushCoronaAtlasSlot(void)
{
	RwUInt32 texRas = 0;
	if(!RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas) || texRas == 0u)
		return -1;
	int slot = -1;
	__try{
		// CCoronas::Init (0x6FAA70-0x6FAAC5): 10 RwTexture* at 0xC3E000
		// (stride 4); RwTexture::raster is the first member.
		for(int i = 0; i < 10; i++){
			const RwTexture *t = *(const RwTexture *const *)
				(0xC3E000u + (unsigned)i * 4u);
			if(t && (RwUInt32)(DWORD_PTR)t->raster == texRas){
				slot = i;
				break;
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		slot = -1;
	}
	return slot;
}

// Bounded receipt: first SF_FLUSH_CORONA_LOG_MAX quiet-window flushes whose
// bound texture matched a corona atlas (forced / already / prefail). Proves
// the discriminator and the force outcome in the next run; POD static, no
// allocation, <= 8 lines per run.
enum { SF_FLUSH_CORONA_LOG_MAX = 8 };
static int s_sfFlushCoronaLogCount = 0;

static void
spriteFlushCoronaAtlasReceipt(const char *where, int slot,
                              unsigned callerSite, const char *action,
                              DWORD preB, DWORD preSrc, DWORD preDst,
                              DWORD preOp, DWORD preZw,
                              DWORD preZen, DWORD preZf, bool preOk,
                              DWORD postB, DWORD postSrc, DWORD postDst,
                              DWORD postOp, DWORD postZw,
                              DWORD postZen, DWORD postZf, bool postOk)
{
	if(s_sfFlushCoronaLogCount >= SF_FLUSH_CORONA_LOG_MAX)
		return;
	const int n = ++s_sfFlushCoronaLogCount;
	dbglog("[SfFlushCorona] n=%d/%d site=%s caller=%08X atlasSlot=%d "
	       "action=%s pre(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) "
	       "post(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) "
	       "(want b=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4)",
	       n, (int)SF_FLUSH_CORONA_LOG_MAX, where ? where : "?", callerSite,
	       slot, action ? action : "?",
	       (unsigned)preB, (unsigned)preSrc, (unsigned)preDst,
	       (unsigned)preOp, (unsigned)preZw,
	       (unsigned)preZen, (unsigned)preZf, preOk ? 1 : 0,
	       (unsigned)postB, (unsigned)postSrc, (unsigned)postDst,
	       (unsigned)postOp, (unsigned)postZw,
	       (unsigned)postZen, (unsigned)postZf, postOk ? 1 : 0);
}

// ---------------------------------------------------------------------------
// Bounded failure escalation (P4, render-state plan §P4.1): when the forced
// block does not read back as the target, the old path only incremented the
// [SfFlushAddSum] fail tally and continued - a silently broken draw. Now the
// fail ALSO (a) re-pins the target through pipeL3Set directly (bypassing the
// pipeDeviceStateSet redundant-state filter, which is the one sanctioned
// path whose shadow can claim "already live" while the device holds a foreign
// value - pipeL3Set re-reads the device and writes on a real mismatch, with
// the raw-write epoch bump) plus ZState for the zstate-owned ZWRITE, and
// (b) emits ONE [SfFlushFail] line. Capped at SF_FLUSH_FAIL_MAX per run and
// NOT time-throttled: first-N only, so slot contention in dbglog_throttle's
// 64-slot hash can never starve the evidence (live log L-6).
// ---------------------------------------------------------------------------
enum { SF_FLUSH_FAIL_MAX = 8 };
static int s_sfFlushFailLog = 0;

static void
spriteFlushAddFailFallback(IDirect3DDevice9 *dev, const char *where, int cls,
                           unsigned callerSite,
                           DWORD wantB, DWORD wantSrc, DWORD wantDst,
                           DWORD wantOp, DWORD wantZw,
                           DWORD wantZen, DWORD wantZf,
                           DWORD preB, DWORD preSrc, DWORD preDst,
                           DWORD preOp, DWORD preZw,
                           DWORD preZen, DWORD preZf, bool preOk,
                           DWORD postB, DWORD postSrc, DWORD postDst,
                           DWORD postOp, DWORD postZw,
                           DWORD postZen, DWORD postZf, bool postOk)
{
	if(!dev)
		return;
	// Safe fallback: re-verify + re-pin every leg through the raw layer.
	// pipeL3Set reads the live device first and only writes on a real
	// mismatch (epoch-bumped), so this is idempotent when the state is
	// already right and effective when a shadow lied.
	pipeL3Set(D3DRS_ALPHABLENDENABLE, wantB);
	pipeL3Set(D3DRS_SRCBLEND, wantSrc);
	pipeL3Set(D3DRS_DESTBLEND, wantDst);
	pipeL3Set(D3DRS_BLENDOP, wantOp);
	pipeL3Set(D3DRS_ZENABLE, wantZen);
	pipeL3Set(D3DRS_ZFUNC, wantZf);
	// ZWRITE is zstate-owned (zstate.h): re-force through the module, never
	// a raw device set.
	ZState_ForceZWrite((BOOL)wantZw, "SfFlushFail");
	if(s_sfFlushFailLog >= SF_FLUSH_FAIL_MAX)
		return;
	++s_sfFlushFailLog;
	dbglog("[SfFlushFail] n=%d/%d cls=%s site=%s caller=%08X cutscene=%d "
	       "pre(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) "
	       "post(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u ok=%d) "
	       "want(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u) refit=1",
	       s_sfFlushFailLog, (int)SF_FLUSH_FAIL_MAX,
	       (cls >= 0 && cls < SF_FLUSH_ADD_CLASSES)
	           ? kSfFlushAddClsName[cls] : "?",
	       where ? where : "?", callerSite,
	       CCutsceneMgr__ms_running ? 1 : 0,
	       (unsigned)preB, (unsigned)preSrc, (unsigned)preDst,
	       (unsigned)preOp, (unsigned)preZw,
	       (unsigned)preZen, (unsigned)preZf, preOk ? 1 : 0,
	       (unsigned)postB, (unsigned)postSrc, (unsigned)postDst,
	       (unsigned)postOp, (unsigned)postZw,
	       (unsigned)postZen, (unsigned)postZf, postOk ? 1 : 0,
	       (unsigned)wantB, (unsigned)wantSrc, (unsigned)wantDst,
	       (unsigned)wantOp, (unsigned)wantZw,
	       (unsigned)wantZen, (unsigned)wantZf);
}

static bool
spriteFlushAdditiveReassert(const char *where, bool hasBatch,
                            unsigned callerSite)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || lf_win())
		return false;	// W8: no flush-boundary additive re-assert under legacyFaithful
	__try{
		// Producer-window predicate: the manager depths for the THREE kinds
		// that queue into 0x70CF20 (POINTLIGHTS during the body, CORONAS kept
		// open for a deferred tail flush, CLOUDS for the whole cloud body).
		// CClouds::Render (0x713950) runs under SPRITE_WIN_CLOUDS and its
		// additive flush sites (0x714019/0x71422A/0x714387/0x719B26 ->
		// 0x70CF20) are ONE/ONE; a cloud batch that inherited
		// SRCALPHA/INVSRCALPHA there rasterises cloud1's black RGB surround
		// opaquely: the block-grid black square. CClouds::Render's own entry
		// contract is ONE/ONE (main.cpp CClouds::Render hygiene block,
		// main_scene.cpp "CClouds draws with ... SRC/DEST=ONE/ONE"). The
		// quiet-window caller 0x715EFB (CClouds::RenderBottomFromHeight
		// 0x7154B0, cloudmasked, SRCALPHA/INVSRCALPHA) is a different
		// function and is handled as an alpha producer below.
		const bool plWin = SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS);
		const bool corWin = SpriteWindow_IsOpen(SPRITE_WIN_CORONAS);
		const bool cloudWin = SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS);
		const bool anyWin = plWin || corWin || cloudWin;
		// QUIET-WINDOW ALPHA PRODUCER EXCEPTION (2026-12-24, docs/reports/
		// night-glow-band-analysis.md): caller 0x715EFB is the
		// CSprite::FlushSpriteBuffer tail of CClouds::RenderBottomFromHeight
		// (exe 0x7154B0-0x715F3D), NOT one of CClouds::Render's additive
		// ONE/ONE sites. Its authored state block (0x7155EE-0x715640) binds
		// cloudmasked (*0xC6AA7C) and sets blend=TRUE SRCBLEND=5 DESTBLEND=6
		// ZWRITE=0, and it is still live at the flush (log [FlushDraw]
		// 04:56:44.278: blend=1 src=5 dst=6). Forcing ONE/ONE here adds the
		// cloudmasked RGB of every alpha-passing texel regardless of alpha:
		// the dusk/night yellow-orange glow band with square outlines. So
		// this caller gets SP_Faded (its own authored alpha block) instead,
		// and a state that already matches is left untouched (no write).
		const unsigned kCloudBottomCaller = 0x715EFBu;
		// Quiet-window corona-atlas class ([SfFlushCorona]): the bound
		// stage-0 texture is one of the game's corona RwTextures (0xC3E000
		// array). Covers the deferred CCoronas tail batch and the SALodLights
		// LOD-corona flushes regardless of whether the device arrives on the
		// exit-restore 5/6 shape or on a blend-off (0/5/6) shape. 0x715EFB
		// binds cloudmasked (not a corona texture) so it stays the SP_Faded
		// quiet alpha class below.
		// P4: the scan now ALSO runs while a cloud window is open
		// (hasBatch && !plWin && !corWin, i.e. anyWin may be the cloud leg).
		// A deferred corona-atlas batch that lands inside the CClouds body
		// was previously bucketed "cloud" and never receipted, and - worse -
		// its forced depth repair was NOT persisted across Close (the
		// cloudWin exclusion in the NoteDepthHealed call below), so Close
		// replayed the captured leak straight back. Cloud SKY batches bind
		// cloud1/cloudmasked, never a 0xC3E000 corona texture, so they keep
		// the cloud class and their authored depth replay untouched.
		const int coronaSlot = (hasBatch && !plWin && !corWin)
			? spriteFlushCoronaAtlasSlot() : -1;
		const bool coronaAtlas = (coronaSlot >= 0);
		const bool quietAlpha = (!anyWin && hasBatch && !coronaAtlas &&
		                         callerSite == kCloudBottomCaller);
		const int cls = quietAlpha ? SF_FLUSH_ADD_CLASS_CLOUDALPHA
		               : (coronaAtlas && cloudWin) ? SF_FLUSH_ADD_CLASS_CORONA
		               : cloudWin  ? SF_FLUSH_ADD_CLASS_CLOUD
		               : corWin    ? SF_FLUSH_ADD_CLASS_CORONA
		               : plWin     ? SF_FLUSH_ADD_CLASS_PL
		               :             SF_FLUSH_ADD_CLASS_DEFERRED;
		// DEFERRED-WINDOW PATH (class-C block grid): a producer body that
		// armed its batch and returned (SilentPatch defers the CCoronas tail
		// flush past the body return) can leave the batch to flush in a QUIET
		// window: all producer windows already closed, exit-restore having put
		// the device on blend=1 src=5 dst=6. The v1.0US exe producer contract
		// for the additive 0x70CF20 callers that draw glow sprites (CCoronas
		// 0x6FB621 / RenderReflections 0x6FB9C2, CPointLights 0x700BCD, the
		// CClouds::Render sites 0x714019/0x71422A/0x714387/0x719B26) is
		// additive ONE/ONE; the seven buffer-full writer tail jmps
		// (0x70E48C..0x70F756) flush batches written by the same additive
		// writers. So when a non-empty buffered batch (hasBatch == the
		// 0xC6A158 count at hook entry) is about to draw with NO producer
		// window open AND the live device state is non-additive (blend off,
		// or src/dst/op off ONE/ONE/ADD), re-assert SP_AdditiveGlow too. The
		// quiet alpha producer 0x715EFB is excluded above. If the state is
		// already the target nothing is written (no-op path).
		// The 0x701FE9 HUD/PostFx draw site NEVER calls this function.
		if(!anyWin && !hasBatch)
			return false;
		// Target block from the single state profile: SP_Faded (blend TRUE,
		// SRCALPHA/INVSRCALPHA, ADD, ZWRITE FALSE) for the quiet alpha cloud
		// producer, SP_AdditiveGlow (blend TRUE, ONE/ONE, ADD, ZWRITE FALSE)
		// for every additive producer. A quiet-window unknown batch whose device
		// state is broken (blend off / no depth test, e.g. the 356-quad quiet
		// SALodLights flush with blend=0 zen=0 zf=ALWAYS) falls back to SP_Faded
		// below instead of being skipped: skipping left it rasterising opaque
		// through-wall planes (the flickering 2D light planes).
		StateProfile prof = quietAlpha ? SP_Faded : SP_AdditiveGlow;
		DWORD wantB   = stateProfileValue(prof, SC_BlendEnable);
		DWORD wantSrc = stateProfileValue(prof, SC_SrcBlend);
		DWORD wantDst = stateProfileValue(prof, SC_DestBlend);
		DWORD wantOp  = stateProfileValue(prof, SC_BlendOp);
		DWORD wantZw  = stateProfileValue(prof, SC_ZWrite);
		// Depth contract for forced world-sprite batches: coronas/pointlights/
		// cloud additive (and the 0x715EFB cloudbottom alpha) are depth-tested
		// sprites and must not render through buildings. The quiet-window
		// deferred corona-atlas path is the known failure: entry depth contract
		// does not run outside a corona/point-light window, so a leaked zen=0
		// zf=ALWAYS survives and the additive force (blend only) made it visible
		// through geometry. Force the canonical depth-test pair on every forced
		// path; "already" also requires depth to match to avoid per-frame
		// flip-flop when blend is right but depth was lost.
		DWORD wantZen = (DWORD)TRUE;
		DWORD wantZf  = (DWORD)D3DCMP_LESSEQUAL; // 4
		// Pre-force device read (what the batch would rasterise with). Seed
		// 0xFFFFFFFF so a failed read never logs a fake legal value.
		DWORD preB = 0xFFFFFFFFu, preSrc = 0xFFFFFFFFu, preDst = 0xFFFFFFFFu;
		DWORD preOp = 0xFFFFFFFFu, preZw = 0xFFFFFFFFu;
		DWORD preZen = 0xFFFFFFFFu, preZf = 0xFFFFFFFFu;
		bool preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &preB));
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &preSrc)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &preDst)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_BLENDOP, &preOp)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &preZw)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZENABLE, &preZen)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &preZf)) && preOk;
		if(!anyWin){
			// Incomplete evidence is never a reason to force; a device that
			// already holds the target block is the authored contract.
			if(!preOk){
				if(coronaAtlas)
					spriteFlushCoronaAtlasReceipt(where, coronaSlot,
						callerSite, "prefail",
						preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk,
						0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
						0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, false);
				spriteFlushAddTally(cls, 2, callerSite);
				return false;
			}
			const bool nonTarget =
				(preB   != wantB ||
				 preSrc != wantSrc ||
				 preDst != wantDst ||
				 preOp  != wantOp ||
				 preZw  != wantZw ||
				 preZen != wantZen ||
				 preZf  != wantZf);
			if(!nonTarget){
				if(coronaAtlas)
					spriteFlushCoronaAtlasReceipt(where, coronaSlot,
						callerSite, "already",
						preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk,
						preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk);
				spriteFlushAddTally(cls, 1, callerSite);
				return false;
			}
			const bool normalAlphaShape = (preB == TRUE &&
				preSrc == (DWORD)D3DBLEND_SRCALPHA &&
				preDst == (DWORD)D3DBLEND_INVSRCALPHA &&
				preOp == (DWORD)D3DBLENDOP_ADD);
			// Known deferred additive producers that can legitimately arrive in a
			// quiet window with the exit-restore normal-alpha shape and still need
			// ONE/ONE: mapped CCoronas tail (0x6FB621) and CPointLights tail
			// (0x700BCD). Corona-atlas textures are already handled by the
			// coronaAtlas class above. Any other normal-alpha quiet-window batch
			// (e.g. FxSystem jetpack/fire particles, generic sprites) must keep its
			// authored normal-alpha blend - forcing ONE/ONE makes magenta-keyed
			// texels (X8R8G8B8, alpha=255) render as additive opaque rectangles.
			const bool knownDeferredAddCaller =
				(callerSite == 0x6FB621u || callerSite == 0x700BCDu);
			if(normalAlphaShape && !quietAlpha && !coronaAtlas && !knownDeferredAddCaller){
				if(dbglog_throttle("flush_skip_normalalpha"))
					dbglog("[SfFlushAdd] skip normal-alpha quiet batch "
					       "(keep authored blend) caller=%08X cls=%s "
					       "pre(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u)",
					       callerSite,
					       (cls >= 0 && cls < SF_FLUSH_ADD_CLASSES)
					           ? kSfFlushAddClsName[cls] : "?",
					       (unsigned)preB, (unsigned)preSrc, (unsigned)preDst,
					       (unsigned)preOp, (unsigned)preZw,
					       (unsigned)preZen, (unsigned)preZf);
				spriteFlushAddTally(cls, 1, callerSite);
				return false;
			}
			// Narrow deferred-window ADDITIVE force to the documented
			// exit-restore normal-alpha shape (blend ON, SRCALPHA/INVSRCALPHA,
			// ADD). SilentPatch-deferred corona/cloud batches arrive here after
			// the producer exit-restore pushes that normal-alpha block while the
			// batch is still queued (class-C block grid). The normal-alpha shape
			// gets SP_AdditiveGlow; corona-atlas and 0x715EFB keep their own
			// classes above. Any OTHER quiet-window non-empty batch (e.g. the
			// 356-quad SALodLights flush arriving with blend=0 src=5 dst=6 zen=0
			// zf=ALWAYS, caller=00000000, cop=SELECTARG2) is a broken-state
			// world sprite batch: forcing additive turned it into sparkle dots,
			// but skipping it let it rasterise opaque, untextured and through
			// walls (the flickering 2D light planes). Repair it with the
			// normal-alpha depth-tested profile SP_Faded (blend TRUE, 5/6, ADD,
			// ZWRITE FALSE, ZENABLE TRUE, ZFUNC LESSEQUAL) instead.
			if(!quietAlpha && !coronaAtlas && !normalAlphaShape){
				prof = SP_Faded;
				wantB   = stateProfileValue(prof, SC_BlendEnable);
				wantSrc = stateProfileValue(prof, SC_SrcBlend);
				wantDst = stateProfileValue(prof, SC_DestBlend);
				wantOp  = stateProfileValue(prof, SC_BlendOp);
				wantZw  = stateProfileValue(prof, SC_ZWrite);
				wantZen = (DWORD)TRUE;
				wantZf  = (DWORD)D3DCMP_LESSEQUAL;
			}
		}
		// Target block through the cache-coherent chokepoint (L1+L2+L3, L3
		// read-back verified).
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, wantB);
		pipeDeviceStateSet(D3DRS_SRCBLEND, wantSrc);
		pipeDeviceStateSet(D3DRS_DESTBLEND, wantDst);
		pipeDeviceStateSet(D3DRS_BLENDOP, wantOp);
		// ZWRITE is module-owned (zstate.h): pin through ZState, never a raw
		// device set.
		ZState_ForceZWrite((BOOL)wantZw, "SfFlushAdd");
		// Depth-test pair: world sprites must respect the depth buffer. Set all
		// 3 layers (ZENABLE has rw twin, ZFUNC L2+L3 only) via the same
		// cache-coherent chokepoint used by SpriteEnforceDepthContract.
		pipeDeviceStateSet(D3DRS_ZENABLE, wantZen);
		pipeDeviceStateSet(D3DRS_ZFUNC, wantZf);
		// Persist the depth repair across Close for non-cloud producers: the
		// captured pre-state here is the leaked dead-depth pair on the quiet
		// corona-atlas path, and replaying it verbatim on Close would re-poison
		// the next consumer (CClouds entry / 0x701FE9 / next frame). CClouds'
		// sky-authored ZTEST=off stays verbatim on replay (cloudWin excluded)
		// UNLESS the batch is a corona-atlas batch inside the cloud window:
		// that batch took the corona additive/depth policy above, so its
		// forced depth must persist too (P4 - the old !cloudWin-only guard
		// left the deferred-corona-in-cloud-window case replaying the leak).
		if((!cloudWin || coronaAtlas) && (preZen != wantZen || preZf != wantZf))
			SpriteFlushShield_NoteDepthHealed();
		// Post-force device read-back: proves what the flush runs with.
		DWORD postB = 0xFFFFFFFFu, postSrc = 0xFFFFFFFFu, postDst = 0xFFFFFFFFu;
		DWORD postOp = 0xFFFFFFFFu, postZw = 0xFFFFFFFFu;
		DWORD postZen = 0xFFFFFFFFu, postZf = 0xFFFFFFFFu;
		bool postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &postB));
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &postSrc)) && postOk;
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &postDst)) && postOk;
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_BLENDOP, &postOp)) && postOk;
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &postZw)) && postOk;
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZENABLE, &postZen)) && postOk;
		postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &postZf)) && postOk;
		if(coronaAtlas)
			spriteFlushCoronaAtlasReceipt(where, coronaSlot, callerSite,
				"forced",
				preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk,
				postB, postSrc, postDst, postOp, postZw, postZen, postZf, postOk);
		spriteFlushAddReceipt(where, cls, plWin ? 1 : 0, corWin ? 1 : 0,
			cloudWin ? 1 : 0,
			g_coronaBodyDone ? 1 : 0, callerSite,
			wantB, wantSrc, wantDst, wantOp, wantZw, wantZen, wantZf,
			preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk,
			postB, postSrc, postDst, postOp, postZw, postZen, postZf, postOk);
		const bool ok = preOk && postOk &&
			postB   == wantB &&
			postSrc == wantSrc &&
			postDst == wantDst &&
			postOp  == wantOp &&
			postZw  == wantZw &&
			postZen == wantZen &&
			postZf  == wantZf;
		spriteFlushAddTally(cls, ok ? 0 : 2, callerSite);
		if(!ok)
			// Fail escalation: re-pin the target block (the sanctioned
			// write-on-diff path may have no-op'd against a lying shadow)
			// + ONE bounded unthrottled receipt naming the class/site/
			// caller/cutscene and the full pre/post/want tuples.
			spriteFlushAddFailFallback(dev, where, cls, callerSite,
				wantB, wantSrc, wantDst, wantOp, wantZw, wantZen, wantZf,
				preB, preSrc, preDst, preOp, preZw, preZen, preZf, preOk,
				postB, postSrc, postDst, postOp, postZw, postZen, postZf,
				postOk);
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// flush-path containment: never propagate a device fault.
		return false;
	}
}

// ---------------------------------------------------------------------------
// 0x70CF20 buffered-sprite flush - draw sites 0x70CF62 / 0x70CF9B.
// ---------------------------------------------------------------------------
static void __cdecl
SpriteFlushIndexedDraw_hook(int primType, void *verts, int nverts,
                            void *indices, int nindices)
{
	// Producer-ownership gate input, read at hook entry: the shared
	// TempBuffer population (0xC6A158) is still live here - the flush drains
	// it at 0x70CF76 BETWEEN the two hooked call sites. spriteBatch > 0 ==
	// this draw carries an undrained batch; the flush's second draw site
	// (after the reset) and empty flushes add ZERO state ops.
	const int spriteBatch = *(const int *)0xC6A158;
	// BAKED (corona-shield refactor): the old `spriteFlushShield` fix-node
	// leg is gone - a non-empty batch with a device always takes the shield.
	const bool shield = (spriteBatch > 0 && d3d9device);
	// Caller attribution (task: name the producer/exe flush caller of every
	// 0x70CF20 batch). _ReturnAddress() is the hook's own return into 0x70CF20
	// (0x70CF67 / 0x70CFA0); the upward stack scan finds the exe caller
	// return and spriteFlushMapCaller normalizes it to one of the 15 exe
	// call/jmp sites (or a known tail-jmp producer caller) when possible.
	unsigned callerVal = 0;
	__try{
		const unsigned hookRet = (unsigned)(DWORD_PTR)_ReturnAddress();
		void *retSlot = _AddressOfReturnAddress();
		if(hookRet >= 0x70CF00u && hookRet < 0x70D000u)
			callerVal = spriteFlushScanCaller(retSlot);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		callerVal = 0;
	}
	// ---- flush_draw probe (diagnostics; throttled 2 s) --------------------
	// The cone and the glow dot share ONE buffered batch, so this flush is the
	// only place the rasteriser's state is conclusive. Per flush it prints the
	// vertex diffuse-alpha range over the batch, stage-0 colour/alpha ops and
	// args, and the three blend/depth layers (rw cache / RW driver cache / raw
	// device) as read at capture time. Reads only - no state is written, and
	// it is gated on neither `shield` nor the INI so a bisect run still logs.
	if(dbglog_throttle("flush_draw") && d3d9device){
		IDirect3DDevice9 *dv = d3d9device;
		DWORD b = 0, src = 0, dst = 0, op = 0, zw = 0, zen = 0, zf = 0;
		DWORD atest = 0, aref = 0, tf = 0;
		DWORD cop = 0, aop = 0, ca1 = 0, aa1 = 0, ca2 = 0, aa2 = 0;
		dv->GetRenderState(D3DRS_ALPHABLENDENABLE, &b);
		dv->GetRenderState(D3DRS_SRCBLEND, &src);
		dv->GetRenderState(D3DRS_DESTBLEND, &dst);
		dv->GetRenderState(D3DRS_BLENDOP, &op);
		dv->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
		dv->GetRenderState(D3DRS_ZENABLE, &zen);
		dv->GetRenderState(D3DRS_ZFUNC, &zf);
		dv->GetRenderState(D3DRS_ALPHATESTENABLE, &atest);
		dv->GetRenderState(D3DRS_ALPHAREF, &aref);
		dv->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
		dv->GetTextureStageState(0, D3DTSS_COLOROP, &cop);
		dv->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
		dv->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
		dv->GetTextureStageState(0, D3DTSS_ALPHAOP, &aop);
		dv->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
		dv->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
		// L1 rw cache / L2 RW driver cache (L3 is the device block above).
		RwUInt32 rwB = 0, rwSrc = 0, rwDst = 0, rwZw = 0, rwZen = 0;
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwB);
		RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
		RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZw);
		RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZen);
		RwUInt32 drvB = 0, drvSrc = 0, drvDst = 0, drvZw = 0, drvZen = 0;
		RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvB);
		RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
		RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);
		RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZw);
		RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZen);
		// Vertex diffuse-alpha range (the "0 vs 255" question). The bound
		// stream-0 buffer is read, never the caller's verts pointer, so a
		// non-system-memory pointer is never dereferenced; the walk is clamped
		// against the buffer DESC and the GetStreamSource ref is released on
		// every path.
		unsigned aMin = 255, aMax = 0, aN = 0;
		DWORD fvf = 0;
		UINT stride = 0, streamOff = 0;
		IDirect3DVertexBuffer9 *vb = NULL;
		dv->GetFVF(&fvf);
		dv->GetStreamSource(0, &vb, &streamOff, &stride);
		if(vb){
			const DWORD posMask = fvf & D3DFVF_POSITION_MASK;
			const UINT diffOff = (posMask == D3DFVF_XYZRHW) ? 16u
			                   : (posMask == D3DFVF_XYZ)    ? 12u : 0xFFFFFFFFu;
			if((fvf & D3DFVF_DIFFUSE) && diffOff != 0xFFFFFFFFu &&
			   stride > 0 && verts && nverts > 0){
				D3DVERTEXBUFFER_DESC desc;
				BYTE *base = NULL;
				if(SUCCEEDED(vb->GetDesc(&desc)) &&
				   SUCCEEDED(vb->Lock(0, 0, (void**)&base, D3DLOCK_READONLY))){
					for(int i = 0; i < nverts; i++){
						const size_t at = (size_t)streamOff
						                  + (size_t)i * stride + diffOff + 3;
						if(at >= desc.Size)
							break;
						const BYTE a = base[at];
						if(a < aMin) aMin = a;
						if(a > aMax) aMax = a;
						aN++;
					}
					vb->Unlock();
				}
			}
			vb->Release();	// GetStreamSource AddRef'd once
		}
		dbglog("[FlushDraw] prim=%d nv=%d ni=%d batch=%d shield=%d "
		       "caller=%08X "
		       "win(corona=%d pl=%d clouds=%d body=%d flush=%d) "
		       "blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u atest=%u aref=%u "
		       "tf=%08X "
		       "s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
		       "fvf=0x%X stride=%u diffA=[%u..%u] n=%u",
		       primType, nverts, nindices, spriteBatch, shield ? 1 : 0,
		       callerVal,
		       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
		       SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS) ? 1 : 0,
		       g_coronaBodyDone ? 1 : 0, SpriteFlushShield_IsOpen() ? 1 : 0,
		       (unsigned)b, (unsigned)src, (unsigned)dst, (unsigned)op,
		       (unsigned)zw, (unsigned)zen, (unsigned)zf, (unsigned)atest,
		       (unsigned)aref, (unsigned)tf,
		       (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
		       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
		       (unsigned)fvf, (unsigned)stride, aMin, aMax, aN);
		dbglog("[FlushDraw3L] blend(rw=%u drv=%u dev=%u) "
		       "src(rw=%u drv=%u dev=%u) dst(rw=%u drv=%u dev=%u) "
		       "zw(rw=%u drv=%u dev=%u) zen(rw=%u drv=%u dev=%u)",
		       (unsigned)rwB, (unsigned)drvB, (unsigned)b,
		       (unsigned)rwSrc, (unsigned)drvSrc, (unsigned)src,
		       (unsigned)rwDst, (unsigned)drvDst, (unsigned)dst,
		       (unsigned)rwZw, (unsigned)drvZw, (unsigned)zw,
		       (unsigned)rwZen, (unsigned)drvZen, (unsigned)zen);
		// The divergence re-apply lives OUTSIDE this 2 s-throttled probe (see
		// spriteFlushReapplyConsensus above the hook): a repair coupled to the
		// receipt cadence only heals once per throttle window, so the drift
		// survived the rest of the frame (NB10 #6).
	}
	// [SpriteQuad] receipt (bounded ~5 s): largest quad half-size in px,
	// stage-0 binding at the flush boundary, s0=NULL warning, and the
	// producer-window split (cloud/corona/pl/quiet) that owns the count and
	// the maxSize. Reads only.
	spriteQuadFlushReceipt(0, "flush70CF20", verts, nverts, indices, nindices,
	                       spriteBatch, callerVal);
	// Divergence re-apply runs on EVERY flush (the probe above is 2 s
	// throttled, this is not): a drifted leg left in place rasterises the
	// stale value for the rest of the frame. Repairs go through each layer's
	// own setter; no driver-cache flush here (the epoch doctrine owns it).
	// Covers the five shared states (rw==drv authoritative -> L3 re-pinned,
	// receipted why=rwdrv consensus; incomplete reads never repair) AND the
	// stage-0 combine (bound-texture-ignoring drift -> canonical sprite chain,
	// receipted why=bound-texture-ignored - the class-E flat square).
	// P4 quiet-window world-batch witness for the flush-entry depth contract
	// (spriteflush_camera.cpp). shield already gates on a NON-EMPTY batch +
	// device + the spriteFlushShield INI lever; cloud sky-authored batches
	// keep their authored ZTEST=off contract (flag cleared). Set fresh on
	// EVERY entry so a stale true can never leak into a later flush.
	s_flushEntryWorldBatch = shield &&
		!SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS);
	if(!lf_win()){
		spriteFlushReapplyConsensus();
		// Window depth contract: inside a corona / point-light window - or on
		// a quiet-window world batch (flag above) - the depth pair the flush
		// will rasterise with is enforced here (canonical TRUE/LESSEQUAL
		// through zstate.h). It runs BEFORE Capture, so the canonical pair it
		// pins is what the snapshot records and Close persists; outside those
		// windows this is a no-op.
		spriteFlushEntryDepthContract();
	}
	const bool flushShield = shield && !lf_win();	// W8: no capture/replay
	SpriteFlushIndexedDraw_t orig = SpriteFlushIndexedDraw_orig;
	bool addForceRan = false;
	// P4 fault containment: the inner __try/__finally keeps Close paired on
	// EVERY path (contract 2, unchanged); the outer __except additionally
	// contains a device/com fault so it can no longer unwind into the game's
	// flush caller - the same doctrine the CCoronas/CPointLights body hooks
	// already use. On a fault the window-close hand-off below is skipped
	// (g_coronaBodyDone stays armed for the next flush: a faulted draw may
	// never have rasterised the batch, so the hand-off must not be spent).
	__try{
		__try{
			// Capture BEFORE the force writes any state (the force itself is a
			// later phase in this module's lineage). The world-close heal
			// witness is armed first: TRUE only for a non-empty world batch
			// with no cloud window open, so Close rewrites a captured
			// dead-depth pair to canonical instead of re-installing the leak
			// (spriteflush_state.cpp); cloud sky-authored and 0x701FE9
			// screen-space brackets never take it.
			if(flushShield){
				SpriteFlushShield_SetWorldFlush(
					spriteBatch > 0 &&
					!SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS));
				SpriteFlushShield_Capture();
			}
			// [SfFlushAdd] flush-boundary additive re-assert: AFTER the consensus
			// re-apply (so the cache consensus cannot undo it) and AFTER Capture
			// (so Close's __finally replay restores the pre-force state after
			// the draw). Only inside an open point-light/corona producer window.
			if(flushShield)
				addForceRan = spriteFlushAdditiveReassert(
					"flush70CF20", spriteBatch > 0, callerVal);
			// [SfFlushAddSample] bounded sampling receipt on the first flushes
			// that received the forced block, plus the first 2 flushes of the
			// quiet alpha cloud caller 0x715EFB even when its authored state
			// needed no repair (s0 desc + rw texture name, alpha-test triple,
			// stage-0 alpha combine, first 4 vertex colours), BEFORE the draw.
			// Per-caller slots: caller==0 startup noise never consumes a slot.
			if(flushShield && (addForceRan ||
			   (spriteBatch > 0 && callerVal == 0x715EFBu)))
				spriteFlushAddSampleReceipt("flush70CF20", primType, verts,
				                            nverts, indices, nindices, callerVal);
			if(orig)
				orig(primType, verts, nverts, indices, nindices);
		}__finally{
			// EVERY exit path that ran Capture() replays it - including a fault
			// the outer handler swallows, so the latch can never stay set.
			if(flushShield)
				SpriteFlushShield_Close();
		}
		// Window-close hand-off: the producer body armed g_coronaBodyDone; the
		// flush that rasterises its batch consumes it here. An empty flush or the
		// post-drain second draw site (spriteBatch == 0) does NOT consume it, so
		// the CORONA level stays open for the deferred batch. POD writes only.
		// Inside the outer fence: a fault here is contained too (it is the last
		// statement of the hook, so nothing is lost by skipping it on a fault).
		spriteWindowCloseResync(spriteBatch > 0);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("flush_fault"))
			dbglog("[FlushShield] flush FAULT code=0x%08X site=flush70CF20 "
			       "batch=%d shield=%d - bracket closed by __finally, "
			       "window hand-off skipped (stays armed for the next flush)",
			       GetExceptionCode(), spriteBatch, flushShield ? 1 : 0);
	}
}

// ---------------------------------------------------------------------------
// 0x701FE9 post-fx TempBuffer draw site (writer function 0x701780).
// ---------------------------------------------------------------------------
// Vertex diffuse-alpha range of a 0x701FE9 batch (the caller's RwIm2DVertex
// array, the same array spriteQuadFlushMeasure reads). Bounded to 2048 verts,
// SEH-guarded, reads only. Seeded aMin=255/aMax=0/aN=0 on failure.
static void
postFx701FE9AlphaRange(const void *verts, int nverts, unsigned *outMin,
                       unsigned *outMax, unsigned *outN)
{
	unsigned aMin = 255, aMax = 0, aN = 0;
	__try{
		if(verts && nverts > 0){
			const RwIm2DVertex *v = (const RwIm2DVertex*)verts;
			int nv = nverts;
			if(nv > 2048) nv = 2048;
			for(int i = 0; i < nv; i++){
				const unsigned a = (unsigned)RwIm2DVertexGetAlpha(&v[i]);
				if(a < aMin) aMin = a;
				if(a > aMax) aMax = a;
				aN++;
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		aMin = 255; aMax = 0; aN = 0;
	}
	*outMin = aMin;
	*outMax = aMax;
	*outN = aN;
}

// [FlushDraw] snapshot for the 0x701FE9 site (docs/reports/angel-sparkle-dots.md
// §2/§5.3): the 43k-61k quads/5 s quiet-window family used to be invisible to
// the [FlushDraw] receipt (only [SpriteQuad] existed). Same schema as the
// 0x70CF20 probe, own 2 s throttle tag, separate bounded family receipt.
// Reads only, no state is written.
static void
postFx701FE9FlushDrawProbe(int primType, const void *verts, int nverts,
                           const void *indices, int nindices, int batch,
                           int shield)
{
	if(!dbglog_throttle("flush_draw_701fe9") || !d3d9device)
		return;
	IDirect3DDevice9 *dv = d3d9device;
	DWORD b = 0xFFFFFFFFu, src = 0xFFFFFFFFu, dst = 0xFFFFFFFFu;
	DWORD op = 0xFFFFFFFFu, zw = 0xFFFFFFFFu, zen = 0xFFFFFFFFu;
	DWORD zf = 0xFFFFFFFFu, atest = 0xFFFFFFFFu, aref = 0xFFFFFFFFu;
	DWORD tf = 0xFFFFFFFFu;
	DWORD cop = 0xFFFFFFFFu, aop = 0xFFFFFFFFu, ca1 = 0xFFFFFFFFu;
	DWORD aa1 = 0xFFFFFFFFu, ca2 = 0xFFFFFFFFu, aa2 = 0xFFFFFFFFu;
	DWORD fvf = 0xFFFFFFFFu;
	__try{
		dv->GetRenderState(D3DRS_ALPHABLENDENABLE, &b);
		dv->GetRenderState(D3DRS_SRCBLEND, &src);
		dv->GetRenderState(D3DRS_DESTBLEND, &dst);
		dv->GetRenderState(D3DRS_BLENDOP, &op);
		dv->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
		dv->GetRenderState(D3DRS_ZENABLE, &zen);
		dv->GetRenderState(D3DRS_ZFUNC, &zf);
		dv->GetRenderState(D3DRS_ALPHATESTENABLE, &atest);
		dv->GetRenderState(D3DRS_ALPHAREF, &aref);
		dv->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
		dv->GetTextureStageState(0, D3DTSS_COLOROP, &cop);
		dv->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
		dv->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
		dv->GetTextureStageState(0, D3DTSS_ALPHAOP, &aop);
		dv->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
		dv->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
		dv->GetFVF(&fvf);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// bounded containment: never propagate a device fault.
	}
	unsigned aMin = 255, aMax = 0, aN = 0;
	postFx701FE9AlphaRange(verts, nverts, &aMin, &aMax, &aN);
	int s0Bound = 0, tw = 0, th = 0;
	unsigned tfmt = 0;
	spriteQuadStage0(&s0Bound, &tw, &th, &tfmt);
	dbglog("[FlushDraw] prim=%d nv=%d ni=%d batch=%d shield=%d "
	       "caller=00000000 site=flush701FE9 "
	       "win(corona=%d pl=%d clouds=%d body=%d flush=%d) "
	       "blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u atest=%u aref=%u "
	       "tf=%08X "
	       "s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
	       "fvf=0x%X diffA=[%u..%u] n=%u s0Bound=%d texSize=%dx%d s0fmt=%u",
	       primType, nverts, nindices, batch, shield ? 1 : 0,
	       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
	       SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS) ? 1 : 0,
	       g_coronaBodyDone ? 1 : 0, SpriteFlushShield_IsOpen() ? 1 : 0,
	       (unsigned)b, (unsigned)src, (unsigned)dst, (unsigned)op,
	       (unsigned)zw, (unsigned)zen, (unsigned)zf, (unsigned)atest,
	       (unsigned)aref, (unsigned)tf,
	       (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
	       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
	       (unsigned)fvf, aMin, aMax, aN, s0Bound, tw, th, tfmt);
}

// SP_Faded repair for the 0x701FE9 family (docs/reports/angel-sparkle-dots.md
// §5.3): the batch's vertex colours are alpha 0 (col=(255,255,255,0)), but the
// device can hold blend OFF or ONE/ONE (the deferred-additive-hold desync /
// the additive cloud force). Either way the alpha-0 texels paint as opaque RGB
// or additive sparkle dots. When the device is blend-off or ONE/ONE and the
// batch has vertex alpha < 255, re-assert the authored SP_Faded block (blend
// TRUE, SRCALPHA/INVSRCALPHA, ADD, ZWRITE FALSE) through the cache-coherent
// chokepoint BEFORE the draw. Runs AFTER Capture() so Close's __finally
// replay restores the pre-force state. Bounded receipt (first 8 per run).
enum { POSTFX701FE9_REPAIR_LOG_MAX = 8 };
static int s_postFx701FE9RepairLog = 0;

static bool
postFx701FE9FadedRepair(const void *verts, int nverts, int nindices, int batch)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return false;
	__try{
		unsigned aMin = 255, aMax = 0, aN = 0;
		postFx701FE9AlphaRange(verts, nverts, &aMin, &aMax, &aN);
		if(aN == 0 || aMin >= 255)
			return false;	// no sub-opaque vertex alpha: nothing to repair
		DWORD preB = 0xFFFFFFFFu, preSrc = 0xFFFFFFFFu, preDst = 0xFFFFFFFFu;
		DWORD preOp = 0xFFFFFFFFu, preZw = 0xFFFFFFFFu;
		bool preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &preB));
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &preSrc)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &preDst)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_BLENDOP, &preOp)) && preOk;
		preOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &preZw)) && preOk;
		if(!preOk)
			return false;	// incomplete evidence: never repair
		const bool blendOff = (preB != TRUE);
		const bool oneOne = (preB == TRUE &&
		                     preSrc == (DWORD)D3DBLEND_ONE &&
		                     preDst == (DWORD)D3DBLEND_ONE);
		if(!blendOff && !oneOne)
			return false;	// not the dot-producing shape
		const StateProfile prof = SP_Faded;
		const DWORD wantB   = stateProfileValue(prof, SC_BlendEnable);
		const DWORD wantSrc = stateProfileValue(prof, SC_SrcBlend);
		const DWORD wantDst = stateProfileValue(prof, SC_DestBlend);
		const DWORD wantOp  = stateProfileValue(prof, SC_BlendOp);
		const DWORD wantZw  = stateProfileValue(prof, SC_ZWrite);
		if(preB == wantB && preSrc == wantSrc && preDst == wantDst &&
		   preOp == wantOp && preZw == wantZw)
			return false;	// already the target block
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, wantB);
		pipeDeviceStateSet(D3DRS_SRCBLEND, wantSrc);
		pipeDeviceStateSet(D3DRS_DESTBLEND, wantDst);
		pipeDeviceStateSet(D3DRS_BLENDOP, wantOp);
		// ZWRITE is module-owned (zstate.h): pin through ZState.
		ZState_ForceZWrite((BOOL)wantZw, "Flush701FE9");
		if(s_postFx701FE9RepairLog < POSTFX701FE9_REPAIR_LOG_MAX){
			DWORD postB = 0xFFFFFFFFu, postSrc = 0xFFFFFFFFu;
			DWORD postDst = 0xFFFFFFFFu, postOp = 0xFFFFFFFFu;
			DWORD postZw = 0xFFFFFFFFu;
			bool postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &postB));
			postOk = SUCCEEDED(dev->GetRenderState(D3DRS_SRCBLEND, &postSrc)) && postOk;
			postOk = SUCCEEDED(dev->GetRenderState(D3DRS_DESTBLEND, &postDst)) && postOk;
			postOk = SUCCEEDED(dev->GetRenderState(D3DRS_BLENDOP, &postOp)) && postOk;
			postOk = SUCCEEDED(dev->GetRenderState(D3DRS_ZWRITEENABLE, &postZw)) && postOk;
			++s_postFx701FE9RepairLog;
			const bool ok = postOk &&
				postB == wantB && postSrc == wantSrc && postDst == wantDst &&
				postOp == wantOp && postZw == wantZw;
			dbglog("[Flush701FE9] repair n=%d/%d batch=%d nv=%d ni=%d "
			       "a=[%u..%u] n=%u "
			       "pre(b=%u src=%u dst=%u op=%u zw=%u) "
			       "post(b=%u src=%u dst=%u op=%u zw=%u) ok=%d "
			       "(want b=%u src=%u dst=%u op=%u zw=%u)",
			       s_postFx701FE9RepairLog, (int)POSTFX701FE9_REPAIR_LOG_MAX,
			       batch, nverts, nindices, aMin, aMax, aN,
			       (unsigned)preB, (unsigned)preSrc, (unsigned)preDst,
			       (unsigned)preOp, (unsigned)preZw,
			       (unsigned)postB, (unsigned)postSrc, (unsigned)postDst,
			       (unsigned)postOp, (unsigned)postZw, ok ? 1 : 0,
			       (unsigned)wantB, (unsigned)wantSrc, (unsigned)wantDst,
			       (unsigned)wantOp, (unsigned)wantZw);
		}
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// flush-path containment: never propagate a device fault.
		return false;
	}
}

static void __cdecl
PostFxFlush_701FE9_hook(int primType, void *verts, int nverts,
                        void *indices, int nindices)
{
	// The writer's own vertex count (0xC4B950), read at hook entry BEFORE the
	// caller's post-call reset at 0x701FF9 - the same producer-ownership test
	// the 0x70CF20 gate uses (the counter is not the shared 0xC6A158).
	const int batch = *(const int *)0xC4B950;
	// BAKED (corona-shield refactor): was gated on spriteFlushShield (default 1).
	const bool shield = (batch > 0 && d3d9device);
	// [FlushDraw] snapshot for this family (throttled 2 s, reads only).
	postFx701FE9FlushDrawProbe(primType, verts, nverts, indices, nindices,
	                           batch, shield ? 1 : 0);
	// [SpriteQuad] receipt (bounded ~5 s): same schema as the 0x70CF20 site,
	// its own tag slot, producer split included. Reads only.
	spriteQuadFlushReceipt(1, "flush701FE9", verts, nverts, indices, nindices,
	                       batch, 0);
	const bool flushShield = shield && !lf_win();	// W8: no capture/replay
	SpriteFlushIndexedDraw_t orig = PostFxFlush_701FE9_orig;
	// P4 fault containment (same doctrine as the 0x70CF20 hook): the inner
	// __try/__finally keeps Close paired on every path; the outer __except
	// contains a device/com fault so it cannot unwind into the game's draw
	// caller. This site has no window-close hand-off (only 0x70CF20 has one).
	__try{
		__try{
			if(flushShield){
				// Screen-space / postfx-HUD site: NEVER arm the world-close
				// depth heal - its own draw is intentionally depth-off (the
				// 0x701FE9 HeatHaze/screen-space contract), so Close must
				// replay the captured pair verbatim here.
				SpriteFlushShield_SetWorldFlush(false);
				SpriteFlushShield_Capture();
			}
			// SP_Faded repair AFTER Capture (Close's __finally replay hands the
			// pre-force state back) and BEFORE the draw.
			if(flushShield)
				postFx701FE9FadedRepair(verts, nverts, nindices, batch);
			if(orig)
				orig(primType, verts, nverts, indices, nindices);
		}__finally{
			if(flushShield)
				SpriteFlushShield_Close();
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("flush_fault"))
			dbglog("[FlushShield] flush FAULT code=0x%08X site=flush701FE9 "
			       "batch=%d shield=%d - bracket closed by __finally",
			       GetExceptionCode(), batch, flushShield ? 1 : 0);
	}
}

// ===========================================================================
// Install - byte-verified per site, skip on mismatch.
// ===========================================================================
// InterceptCall is SILENT on a bad site (PATCH_NOTHING only rewrites the
// rel32 of whatever instruction sits there), so each site is verified as an
// E8 call with the expected extracted target 0x734EA0 BEFORE its intercept.
// A mismatch skips only that site: a non-1.0 exe keeps its vanilla path
// instead of getting unrelated code corrupted.
void
SpriteFlushShield_InstallHooks(void)
{
	static bool s_installed = false;
	if(s_installed)
		return;
	s_installed = true;
	if(!config || !config->rwFixesEnable){
		if(dbglog_first("flushshield_install_off"))
			dbglog("[FlushShield] install SKIPPED (rwFixesEnable=0)");
		return;
	}

	// ---- (1) 0x70CF20's two draw call sites -> 0x734EA0 ----
	//   0x70CF62: E8 xx xx xx xx
	//   0x70CF9B: E8 xx xx xx xx
	{
		static const DWORD sites[2] = { 0x70CF62, 0x70CF9B };
		bool okFirst = false, okSecond = false;
		for(int i = 0; i < 2; i++){
			const DWORD site = sites[i];
			const BYTE op = *(const BYTE *)site;
			DWORD target = 0;
			if(op == 0xE8)
				target = *(const DWORD *)(site + 1) + site + 5;
			const bool ok = (op == 0xE8 && target == 0x734EA0);
			if(i == 0)
				okFirst = ok;
			else
				okSecond = ok;
			dbglog("[flushshield_install] 0x%08X op=%02X orig=%08X%s "
			       "(expect op=E8 orig=734EA0; MISMATCH = intercept SKIPPED, "
			       "vanilla flush path kept)",
			       (unsigned)site, (unsigned)op, (unsigned)target,
			       ok ? "OK" : "MISMATCH");
		}
		if(okFirst && okSecond){
			InterceptCall(&SpriteFlushIndexedDraw_orig,
			              SpriteFlushIndexedDraw_hook, 0x70CF62);
			InterceptCall(&SpriteFlushIndexedDraw_orig,
			              SpriteFlushIndexedDraw_hook, 0x70CF9B);
		}else{
			dbglog("[flushshield_install] site verify FAILED - both "
			       "0x70CF20 intercepts SKIPPED, vanilla flush path kept");
		}
	}

	// ---- (2) 0x701FE9 post-fx TempBuffer draw site -> 0x734EA0 ----
	// Same 5-arg cdecl primitive as the shared flush, different counter.
	{
		const DWORD site = 0x701FE9;
		const BYTE op = *(const BYTE *)site;
		DWORD target = 0;
		if(op == 0xE8)
			target = *(const DWORD *)(site + 1) + site + 5;
		const bool ok = (op == 0xE8 && target == 0x734EA0);
		dbglog("[flushshield_install] 0x%08X op=%02X orig=%08X%s "
		       "(expect op=E8 orig=734EA0; MISMATCH = intercept SKIPPED, "
		       "vanilla path kept)",
		       (unsigned)site, (unsigned)op, (unsigned)target,
		       ok ? "OK" : "MISMATCH");
		if(ok)
			InterceptCall(&PostFxFlush_701FE9_orig,
			              PostFxFlush_701FE9_hook, 0x701FE9);
	}
}
