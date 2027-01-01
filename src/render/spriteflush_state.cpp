// ===========================================================================
// spriteflush_state.cpp - sprite-flush snapshot: capture, replay, blend and
// ZWRITE restore (split of spriteFlushShield.cpp; whole functions verbatim).
// ===========================================================================
#include "../skygfx.h"
#include "spriteFlushShield.h"
#include "spriteWindow.h"
#include "spriteflush_internal.h"
#include <excpt.h>

// Same local-declaration idiom as mirrorPass.cpp:194 / waterPipe.cpp:64:
// commits L2 pending[] onto the device; must run BEFORE an L3 pin.
void _rwD3D9RenderStateFlushCache(void);

// ---------------------------------------------------------------------------
// File-scope POD (render thread only). The flush window's depth latch now
// lives in the unified sprite-window manager (spriteWindow.h): Capture opens
// SPRITE_WIN_FLUSH, Close releases one level, IsOpen reports depth > 0. It is
// depth-counted like the chars.cpp contract, so a nested hook can never close
// the outer snapshot early.
// ---------------------------------------------------------------------------
static SpriteFlushState s_spriteFlushState;

// Set by the flush-boundary additive re-assert (spriteFlushShield.cpp) when
// that flush forced the canonical depth-test pair on a batch whose captured
// pre-state was the leaked screen-space pair (zen=0 / zf=ALWAYS). The force
// fixes the draw; without this flag Close would replay the captured leak and
// immediately re-install it for the next consumer (the recurring
// [CloudShield] captured zen=0 zf=8 evidence). Cleared at the outermost
// Capture and on every Close path; POD, render thread only.
static bool s_spriteFlushDepthHealed = false;

void
SpriteFlushShield_NoteDepthHealed(void)
{
	s_spriteFlushDepthHealed = true;
}

// ---------------------------------------------------------------------------
// World-close depth heal (P4, docs/reports/intro-flash-render-state-plan.md
// §P4.2). s_spriteFlushDepthHealed only covers a depth pair the flush-boundary
// re-assert forced DURING this bracket; it cannot cover a capture that was
// never forced (empty-batch hand-off, a failed pre-read, a force that faulted)
// yet still recorded the incoming leaked pair. Left alone, Close replays that
// pair and re-installs zen=0 / zf=ALWAYS for the next consumer - the
// "close restores 0/8 so the next flush sees it again" loop
// (2d-light-plane-inventory.md:153), the residual behind
// [CloudShield] captured dev zfunc=8 zen=0.
//
// The hook arms it per invocation through SpriteFlushShield_SetWorldFlush():
// TRUE only for a NON-EMPTY 0x70CF20 world batch with no cloud window open
// (cloud sky cards keep their authored ZTEST=off replay; the 0x701FE9
// screen-space site always passes FALSE). Armed value is copied into the
// active flag at the outermost Capture and cleared with the depth-healed
// flag on every Close/leak path. POD, render thread only.
// ---------------------------------------------------------------------------
static bool s_spriteFlushWorldPending = false;
static bool s_spriteFlushWorldHeal = false;

void
SpriteFlushShield_SetWorldFlush(bool on)
{
	s_spriteFlushWorldPending = on;
}

// Bounded receipt for a world-close depth rewrite (first N per run, no time
// throttle so slot contention can never starve it).
enum { SF_WORLD_HEAL_MAX = 8 };
static int s_sfWorldHealLog = 0;

// Balance the geometry AddRef pairs (capture owns one reference each).
static void
spriteFlushReleaseGeometry(SpriteFlushState *s)
{
	if(s->geom.stream0){
		s->geom.stream0->Release();
		s->geom.stream0 = NULL;
	}
	if(s->geom.indices){
		s->geom.indices->Release();
		s->geom.indices = NULL;
	}
}

// ---------------------------------------------------------------------------
// Frame-boundary leak release. A SPRITE_WIN_FLUSH level still open when the
// frame boundary runs has no owner left: both hook pairs close synchronously
// in __finally, so a live capture can never span the boundary. Left alone its
// geometry AddRef pair is unreachable (no outer close will arrive) and every
// later Capture/Close pair balances AROUND the leaked level, so the latch
// stays open forever. Release the snapshot's geometry refs and drop the
// flush-boundary camera snapshot; the frame net in CoronaWindow_Close then
// zeroes the counters. SEH-guarded: the COM Release runs outside the replay's
// own __try here, and a torn-down device must not fault the frame boundary.
// ---------------------------------------------------------------------------
void
SpriteFlushShield_ReleaseLeakedCapture(void)
{
	__try{
		spriteFlushReleaseGeometry(&s_spriteFlushState);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// A faulting Release still severs the snapshot pointers so the next
		// outermost capture cannot reuse a dead reference.
		s_spriteFlushState.geom.stream0 = NULL;
		s_spriteFlushState.geom.indices = NULL;
	}
	s_spriteFlushDepthHealed = false;
	s_spriteFlushWorldHeal = false;
	s_flushCapCurCam = NULL;
	s_flushCapSceneCam = NULL;
}

// ---------------------------------------------------------------------------
// Capture - source :378-454. Every field is pre-seeded with the world-
// canonical signature first, so a failed Get can never replay garbage.
// ---------------------------------------------------------------------------
void
SpriteFlushShield_Capture(void)
{
	// Arm BEFORE the reads: if a Get faults mid-capture, the caller's
	// __finally still runs Close and must pair this level. The window open is
	// the single arm point - a nested force only bumps the SPRITE_WIN_FLUSH
	// depth and keeps the outermost snapshot as the undo. The pre-seed below
	// gives every field a valid world-canonical value, so a partially-read
	// snapshot replays pre-seeded values for the fields it never reached -
	// never garbage.
	const bool outermost = !SpriteWindow_IsOpen(SPRITE_WIN_FLUSH);
	SpriteWindow_Open(SPRITE_WIN_FLUSH);
	if(!outermost)
		return;
	s_spriteFlushDepthHealed = false;
	// P4 world-close heal: copy the hook's per-invocation witness (set
	// immediately before this Capture) into the active flag for the bracket.
	s_spriteFlushWorldHeal = s_spriteFlushWorldPending;
	SpriteFlushState &s = s_spriteFlushState;

	// Camera snapshot BEFORE the flush's Im2D work: the pair is the undo for a
	// 2D/ortho span that begins a camera inside this boundary and never ends
	// it. curCamera can be NULL here (a faulted caller), so the restore treats
	// NULL as "no camera was current" and falls back to Scene.camera.
	s_flushCapSceneCam = Scene.camera;
	s_flushCapCurCam = (RwCamera*)RWSRCGLOBAL(curCamera);

	// World-canonical pre-seed: blend ON, SRCALPHA/INVSRCALPHA, ZWRITE TRUE,
	// ALPHAFUNC GREATEREQUAL, ALPHAREF 2, CWR 0xF, sepA FALSE, BLENDOP ADD.
	s.blendEn = TRUE;
	s.srcBlend = (DWORD)D3DBLEND_SRCALPHA;
	s.dstBlend = (DWORD)D3DBLEND_INVSRCALPHA;
	s.zwrite = TRUE;
	s.alphaFunc = (DWORD)D3DCMP_GREATEREQUAL;
	s.alphaRef = 2;
	s.colorWrite = 0xF;
	s.sepAlpha = FALSE;
	s.blendOp = (DWORD)D3DBLENDOP_ADD;
	s.zenable = TRUE;
	s.zfunc = (DWORD)D3DCMP_LESSEQUAL;
	s.alphaTest = TRUE;
	s.drvBlendEn = s.blendEn;
	s.drvSrcBlend = s.srcBlend;
	s.drvDstBlend = s.dstBlend;
	s.drvZwrite = s.zwrite;
	s.drvAlphaFunc = s.alphaFunc;
	s.drvAlphaRef = s.alphaRef;
	s.drvColorWrite = s.colorWrite;
	s.drvSepAlpha = s.sepAlpha;
	s.drvBlendOp = s.blendOp;
	s.drvZenable = s.zenable;
	s.drvZfunc = s.zfunc;
	s.drvAlphaTest = s.alphaTest;
	s.rwBlendEn = (RwUInt32)TRUE;
	s.rwSrcBlend = (RwUInt32)rwBLENDSRCALPHA;
	s.rwDstBlend = (RwUInt32)rwBLENDINVSRCALPHA;
	s.rwZwrite = (RwUInt32)TRUE;
	s.rwAlphaFunc = (RwUInt32)rwALPHATESTFUNCTIONGREATEREQUAL;
	s.rwAlphaRef = (RwUInt32)2;
	s.rwZtest = (RwUInt32)TRUE;
	s.rwStage0Raster = NULL;
	// Stage pre-seed: stage 0 authored default, 1..7 disabled.
	for(int st = 0; st < SPRITE_FLUSH_TEXTURE_STAGES; st++){
		SpriteFlushStageState &t = s.stage[st];
		t.colorOp = (st == 0) ? (DWORD)D3DTOP_MODULATE : (DWORD)D3DTOP_DISABLE;
		t.colorArg1 = (DWORD)D3DTA_TEXTURE;
		t.colorArg2 = (DWORD)D3DTA_DIFFUSE;
		t.alphaOp = (st == 0) ? (DWORD)D3DTOP_MODULATE : (DWORD)D3DTOP_DISABLE;
		t.alphaArg1 = (DWORD)D3DTA_TEXTURE;
		t.alphaArg2 = (DWORD)D3DTA_DIFFUSE;
	}
	// Defensive: a previous capture that faulted outside its __finally could
	// have left geometry AddRefs here; release them before re-seeding so the
	// next outermost capture never drops the old references.
	spriteFlushReleaseGeometry(&s);
	s.geom.fvf = 0;
	s.geom.stream0 = NULL;
	s.geom.stream0Offset = 0;
	s.geom.stream0Stride = 0;
	s.geom.indices = NULL;

	// ---- L1 (rw cache) - only the states that have an rw twin. COLORWRITE-
	// ENABLE, SEPARATEALPHABLENDENABLE, BLENDOP and ALPHATESTENABLE have none.
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s.rwBlendEn);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s.rwSrcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s.rwDstBlend);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s.rwZwrite);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &s.rwAlphaFunc);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &s.rwAlphaRef);
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &s.rwZtest);
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &s.rwStage0Raster);
	if(s.rwStage0Raster == (RwRaster*)0xFFFFFFFF)
		s.rwStage0Raster = NULL;	// failed-Get sentinel (chars.cpp convention)

	// ---- L2 (RW D3D9 driver cache). A state the driver cannot report keeps
	// the pre-seeded canonical value (the Get is a no-op or device fallback).
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s.drvBlendEn);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s.drvSrcBlend);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s.drvDstBlend);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s.drvZwrite);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &s.drvAlphaFunc);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &s.drvAlphaRef);
	RwD3D9GetRenderState(D3DRS_COLORWRITEENABLE, &s.drvColorWrite);
	RwD3D9GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &s.drvSepAlpha);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &s.drvBlendOp);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &s.drvAlphaTest);
	// Depth pair: captured verbatim. The canonical contract is a DRAW-window
	// force, never baked into the snapshot - a font/Im2D span legitimately
	// runs Z-off and Close must hand that pair back unchanged.
	RwD3D9GetRenderState(D3DRS_ZENABLE, &s.drvZenable);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &s.drvZfunc);

	// ---- L3 raw device - the value the rasteriser actually used ----
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s.blendEn);
		dev->GetRenderState(D3DRS_SRCBLEND, &s.srcBlend);
		dev->GetRenderState(D3DRS_DESTBLEND, &s.dstBlend);
		dev->GetRenderState(D3DRS_ZWRITEENABLE, &s.zwrite);
		dev->GetRenderState(D3DRS_ALPHAFUNC, &s.alphaFunc);
		dev->GetRenderState(D3DRS_ALPHAREF, &s.alphaRef);
		dev->GetRenderState(D3DRS_COLORWRITEENABLE, &s.colorWrite);
		dev->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &s.sepAlpha);
		dev->GetRenderState(D3DRS_BLENDOP, &s.blendOp);
		dev->GetRenderState(D3DRS_ALPHATESTENABLE, &s.alphaTest);
		// Depth pair captured verbatim (see the L2 note above).
		dev->GetRenderState(D3DRS_ZENABLE, &s.zenable);
		dev->GetRenderState(D3DRS_ZFUNC, &s.zfunc);
		// Texture stages: capture ALL stages s0..s7 verbatim. (The wave-1 perf
		// slim captured only s0+s1 and left stages 2-7 pre-seeded; a dirty
		// upper-stage combine survived capture/replay and corrupted cloud
		// sprite batches into black wedges / ghost overlays. Full capture is
		// required for replay to restore the real device state.)
		for(int st = 0; st < SPRITE_FLUSH_TEXTURE_STAGES; st++){
			SpriteFlushStageState &t = s.stage[st];
			dev->GetTextureStageState(st, D3DTSS_COLOROP, &t.colorOp);
			dev->GetTextureStageState(st, D3DTSS_COLORARG1, &t.colorArg1);
			dev->GetTextureStageState(st, D3DTSS_COLORARG2, &t.colorArg2);
			dev->GetTextureStageState(st, D3DTSS_ALPHAOP, &t.alphaOp);
			dev->GetTextureStageState(st, D3DTSS_ALPHAARG1, &t.alphaArg1);
			dev->GetTextureStageState(st, D3DTSS_ALPHAARG2, &t.alphaArg2);
		}
		// Geometry: one AddRef each (released by Close).
		dev->GetFVF(&s.geom.fvf);
		dev->GetStreamSource(0, &s.geom.stream0, &s.geom.stream0Offset,
		                    &s.geom.stream0Stride);
		dev->GetIndices(&s.geom.indices);
	}
	if(dbglog_first("flushshield_capture"))
		dbglog("[FlushShield] capture rw(b=%u src=%u dst=%u zw=%u) "
		       "drv(b=%u src=%u dst=%u zw=%u) dev(b=%u src=%u dst=%u zw=%u) "
		       "- close replays every layer",
		       (unsigned)s.rwBlendEn, (unsigned)s.rwSrcBlend,
		       (unsigned)s.rwDstBlend, (unsigned)s.rwZwrite,
		       (unsigned)s.drvBlendEn, (unsigned)s.drvSrcBlend,
		       (unsigned)s.drvDstBlend, (unsigned)s.drvZwrite,
		       (unsigned)s.blendEn, (unsigned)s.srcBlend,
		       (unsigned)s.dstBlend, (unsigned)s.zwrite);
}

// ---------------------------------------------------------------------------
// ZWRITE restore - source :501-523. The three captured legs can disagree when
// the device was already drifted at capture time (rw zwrite=1 drv zwrite=1
// dev zwrite=0). Replaying the device leg verbatim re-publishes the split under
// pending[]==applied[], which the applied[]-gated pre-draw flush can never
// repair. Whenever the CACHES AGREE they are the single source and the device
// leg is healed to their consensus - in BOTH polarities. The ON-only form left
// the observed polarity (caches OFF, device ON: 22 of 39 flushes in the capture
// log, the ON-only case 0 of 39) unhealed, so a device ZWRITE stuck ON kept
// z-writing every translucent sprite. The caches disagree -> replay verbatim.
// ---------------------------------------------------------------------------
void
SpriteRestoreZWrite(DWORD devZw, DWORD drvZw, RwUInt32 rwZw)
{
	if(!d3d9device)
		return;
	const DWORD rwLeg = rwZw ? TRUE : FALSE;
	const DWORD drvLeg = drvZw ? TRUE : FALSE;
	if(rwLeg == drvLeg && (devZw ? TRUE : FALSE) != rwLeg)
		devZw = rwLeg;
	// Park the boolean inverse on L1/L2 -> captured target, flush the L2
	// pending[] (MirrorRestoreState3L order), then pin L3. Without the flush
	// the next pre-draw flush would push pending L2 over this pin.
	pipeRwParkSet(rwRENDERSTATEZWRITEENABLE,
	              rwZw ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              rwZw ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	pipeL2ParkSet(D3DRS_ZWRITEENABLE,
	              drvZw ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              drvZw ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ZWRITEENABLE, devZw ? TRUE : FALSE);
}

// ---------------------------------------------------------------------------
// Texture-stage replay (phase-1 extra): park-and-set on L2, raw pin on L3.
// No L2 getter exists, so the captured raw value is written into L2 as the
// target - after the park the cache can never no-op it.
// ---------------------------------------------------------------------------
static void
spriteReplayTextureStage(RwUInt32 stage, D3DTEXTURESTAGESTATETYPE type, DWORD target)
{
	DWORD park;
	if(type == D3DTSS_COLOROP || type == D3DTSS_ALPHAOP)
		park = (target == (DWORD)D3DTOP_DISABLE) ? (DWORD)D3DTOP_MODULATE
		                                        : (DWORD)D3DTOP_DISABLE;
	else
		park = ((target & D3DTA_SELECTMASK) == D3DTA_TEXTURE) ? (DWORD)D3DTA_DIFFUSE
		                                                     : (DWORD)D3DTA_TEXTURE;
	RwD3D9SetTextureStageState(stage, (RwUInt32)type, park);
	RwD3D9SetTextureStageState(stage, (RwUInt32)type, target);
	IDirect3DDevice9 *dev = d3d9device;
	if(dev)
		dev->SetTextureStageState(stage, type, target);
}

// ---------------------------------------------------------------------------
// Blend/alpha contract - the source's :1041 / :1390 / :1815 call sites.
// Every blend FACTOR is sanitised into the fixed-function legal range
// 1..11 (rwBLENDZERO..rwBLENDSRCALPHASAT / D3DBLEND_ZERO..D3DBLEND_SRCALPHASAT)
// before the replay: a 0 from a failed Get, or the "both" factors 12..15
// which this fixed-function pipeline cannot express, are an API error /
// opaque-black-quad signature, so each leg falls back to the module's
// canonical normal-alpha pair (SRCALPHA / INVSRCALPHA). The block is then
// replayed in the source's order: blend enable, src, dst, zwrite, alphafunc,
// alpharef, colour write, separate-alpha blend, blend op.
// ---------------------------------------------------------------------------
static DWORD
spriteSanitizeBlend(DWORD v, DWORD fallback)
{
	return (v >= (DWORD)D3DBLEND_ZERO && v <= (DWORD)D3DBLEND_SRCALPHASAT)
		? v : fallback;
}

static RwUInt32
spriteSanitizeRwBlend(RwUInt32 v, RwUInt32 fallback)
{
	return (v >= (RwUInt32)rwBLENDZERO && v <= (RwUInt32)rwBLENDSRCALPHASAT)
		? v : fallback;
}

void
SpriteBlendContract(void)
{
	SpriteFlushState &s = s_spriteFlushState;
	// Sanitise in place first: the park choice below is derived from the
	// target, so it must see the value that will actually be replayed.
	s.srcBlend = spriteSanitizeBlend(s.srcBlend, (DWORD)D3DBLEND_SRCALPHA);
	s.dstBlend = spriteSanitizeBlend(s.dstBlend, (DWORD)D3DBLEND_INVSRCALPHA);
	s.drvSrcBlend = spriteSanitizeBlend(s.drvSrcBlend, (DWORD)D3DBLEND_SRCALPHA);
	s.drvDstBlend = spriteSanitizeBlend(s.drvDstBlend, (DWORD)D3DBLEND_INVSRCALPHA);
	s.rwSrcBlend = spriteSanitizeRwBlend(s.rwSrcBlend, (RwUInt32)rwBLENDSRCALPHA);
	s.rwDstBlend = spriteSanitizeRwBlend(s.rwDstBlend, (RwUInt32)rwBLENDINVSRCALPHA);
	// Every state below follows MirrorRestoreState3L's order: L1 park->target,
	// L2 park->target, FLUSH, L3 pin. The flush commits L2 pending[] before the
	// raw pin, so the next pre-draw flush (applied[]-gated, now clean) cannot
	// push pending L2 over the pin.
	// ALPHABLENDENABLE: park the boolean inverse -> captured target.
	pipeRwParkSet(rwRENDERSTATEVERTEXALPHAENABLE,
	              s.rwBlendEn ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              s.rwBlendEn ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	pipeL2ParkSet(D3DRS_ALPHABLENDENABLE,
	              s.drvBlendEn ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              s.drvBlendEn ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ALPHABLENDENABLE, s.blendEn);
	// SRCBLEND: park a guaranteed-different rw / D3D value -> target.
	RwUInt32 parkRwSrc = (s.rwSrcBlend == (RwUInt32)rwBLENDSRCALPHA)
		? (RwUInt32)rwBLENDINVSRCALPHA : (RwUInt32)rwBLENDSRCALPHA;
	DWORD parkSrc = (s.drvSrcBlend == (DWORD)D3DBLEND_ZERO)
		? (DWORD)D3DBLEND_ONE : (DWORD)D3DBLEND_ZERO;
	pipeRwParkSet(rwRENDERSTATESRCBLEND, parkRwSrc, s.rwSrcBlend);
	pipeL2ParkSet(D3DRS_SRCBLEND, parkSrc, s.drvSrcBlend);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_SRCBLEND, s.srcBlend);
	// DESTBLEND: same park-and-set pair.
	RwUInt32 parkRwDst = (s.rwDstBlend == (RwUInt32)rwBLENDONE)
		? (RwUInt32)rwBLENDZERO : (RwUInt32)rwBLENDONE;
	DWORD parkDst = (s.drvDstBlend == (DWORD)D3DBLEND_ZERO)
		? (DWORD)D3DBLEND_ONE : (DWORD)D3DBLEND_ZERO;
	pipeRwParkSet(rwRENDERSTATEDESTBLEND, parkRwDst, s.rwDstBlend);
	pipeL2ParkSet(D3DRS_DESTBLEND, parkDst, s.drvDstBlend);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_DESTBLEND, s.dstBlend);
	// ZWRITEENABLE: cross-layer guard lives in SpriteRestoreZWrite (own
	// flush before its L3 pin).
	SpriteRestoreZWrite(s.zwrite, s.drvZwrite, s.rwZwrite);
	// ALPHAFUNC: park GREATEREQUAL<->ALWAYS (always a transition).
	RwUInt32 parkRwFn = (s.rwAlphaFunc == (RwUInt32)rwALPHATESTFUNCTIONALWAYS)
		? (RwUInt32)rwALPHATESTFUNCTIONGREATEREQUAL
		: (RwUInt32)rwALPHATESTFUNCTIONALWAYS;
	DWORD parkFn = (s.drvAlphaFunc == (DWORD)D3DCMP_ALWAYS)
		? (DWORD)D3DCMP_GREATEREQUAL : (DWORD)D3DCMP_ALWAYS;
	pipeRwParkSet(rwRENDERSTATEALPHATESTFUNCTION, parkRwFn, s.rwAlphaFunc);
	pipeL2ParkSet(D3DRS_ALPHAFUNC, parkFn, s.drvAlphaFunc);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ALPHAFUNC, s.alphaFunc);
	// ALPHAREF: park per layer - the L2 park must differ from the L2 TARGET,
	// so it is derived from the driver value, not from the rw one (a shared
	// park equal to drvAlphaRef would be swallowed by the driver cache's
	// value compare and the target would never transition - contract 4).
	RwUInt32 parkRef = (s.rwAlphaRef == (RwUInt32)2) ? (RwUInt32)3 : (RwUInt32)2;
	DWORD parkDrvRef = (s.drvAlphaRef == (DWORD)2) ? (DWORD)3 : (DWORD)2;
	pipeRwParkSet(rwRENDERSTATEALPHATESTFUNCTIONREF, parkRef, s.rwAlphaRef);
	pipeL2ParkSet(D3DRS_ALPHAREF, parkDrvRef, s.drvAlphaRef);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ALPHAREF, s.alphaRef);
	// ALPHATESTENABLE (raw-only extra): no rw twin - L2+L3, park the inverse.
	pipeL2ParkSet(D3DRS_ALPHATESTENABLE,
	              s.drvAlphaTest ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              s.drvAlphaTest ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_ALPHATESTENABLE, s.alphaTest);
	// COLORWRITEENABLE: raw-only twin pair - park the bitwise inverse.
	DWORD parkCwr = s.drvColorWrite ^ 0xF;
	pipeL2ParkSet(D3DRS_COLORWRITEENABLE, parkCwr, s.drvColorWrite);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_COLORWRITEENABLE, s.colorWrite);
	// SEPARATEALPHABLENDENABLE: raw-only twin pair - park the inverse.
	pipeL2ParkSet(D3DRS_SEPARATEALPHABLENDENABLE,
	              s.drvSepAlpha ? (RwUInt32)FALSE : (RwUInt32)TRUE,
	              s.drvSepAlpha ? (RwUInt32)TRUE : (RwUInt32)FALSE);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, s.sepAlpha);
	// BLENDOP: no rw twin - L2+L3 only; park ADD<->REVSUBTRACT.
	DWORD parkOp = (s.drvBlendOp == (DWORD)D3DBLENDOP_ADD)
		? (DWORD)D3DBLENDOP_REVSUBTRACT : (DWORD)D3DBLENDOP_ADD;
	pipeL2ParkSet(D3DRS_BLENDOP, parkOp, s.drvBlendOp);
	_rwD3D9RenderStateFlushCache();
	pipeL3Set(D3DRS_BLENDOP, s.blendOp);
}

// ---------------------------------------------------------------------------
// Stage-0 snapshot guard (class-E flat square, cop=3 SELECTARG2(DIFFUSE)).
// The snapshot replays the device-captured texture-stage combine verbatim.
// When the pre-draw consensus could not repair (no bound texture read, failed
// read, shield off) the captured stage 0 can still be the texture-ignoring
// combine; replaying it would re-publish the drift for the next consumer.
//   snapshot canonical  -> existing park->target replay pins L2+L3 canonical.
//   snapshot ignores texture WITH a bound L1 raster -> rewrite the replayed
//                         stage 0 to the canonical textured-diffuse chain
//                         (same discipline as the captured-REPLACE rewrite).
//   anything else       -> replay verbatim + ONE bounded receipt naming the
//                         captured cop/op pair so the next run proves it.
// ---------------------------------------------------------------------------
enum { SF_STAGE0_REPLAY_RECEIPT_MAX = 8 };
static int s_sfStage0ReplayReceipts = 0;

static bool
spriteStage0Canonical(const SpriteFlushStageState &t)
{
	return t.colorOp == (DWORD)D3DTOP_MODULATE &&
	       t.colorArg1 == (DWORD)D3DTA_TEXTURE &&
	       t.colorArg2 == (DWORD)D3DTA_DIFFUSE &&
	       t.alphaOp == (DWORD)D3DTOP_MODULATE &&
	       t.alphaArg1 == (DWORD)D3DTA_TEXTURE &&
	       t.alphaArg2 == (DWORD)D3DTA_DIFFUSE;
}

static bool
spriteStage0OpIgnoresTexture(DWORD op, DWORD a1, DWORD a2)
{
	const DWORD s1 = a1 & (DWORD)D3DTA_SELECTMASK;
	const DWORD s2 = a2 & (DWORD)D3DTA_SELECTMASK;
	if(op == (DWORD)D3DTOP_DISABLE)
		return true;
	if(op == (DWORD)D3DTOP_SELECTARG1)
		return s1 != (DWORD)D3DTA_TEXTURE;
	if(op == (DWORD)D3DTOP_SELECTARG2)
		return s2 != (DWORD)D3DTA_TEXTURE;
	return s1 != (DWORD)D3DTA_TEXTURE && s2 != (DWORD)D3DTA_TEXTURE;
}

static bool
spriteStage0IgnoresTexture(const SpriteFlushStageState &t)
{
	return spriteStage0OpIgnoresTexture(t.colorOp, t.colorArg1, t.colorArg2) ||
	       spriteStage0OpIgnoresTexture(t.alphaOp, t.alphaArg1, t.alphaArg2);
}

// ---------------------------------------------------------------------------
// Replay - source :535-677. POD-only body with its own SEH: C2702 forbids an
// __except directly in the caller's __finally, and Close DOES run from one, so
// the guard lives here instead (the MirrorPass_CompositeRestore idiom). A
// fault during unwind (device lost) would otherwise terminate the process.
// ---------------------------------------------------------------------------
void
spriteFlushShieldReplay(void)
{
	SpriteFlushState &s = s_spriteFlushState;
	// The ENTIRE body - the no-device release path included - sits in the
	// guard. Close runs from the caller's __finally, so a fault here during
	// unwind (device lost, torn-down COM) would terminate the process; the
	// handler keeps the geometry AddRef pairs balanced and returns.
	__try{
		IDirect3DDevice9 *dev = d3d9device;
		if(!dev){
			// Device lost between capture and close: nothing can be
			// replayed, but the geometry AddRef pairs must be balanced.
			spriteFlushReleaseGeometry(&s);
			s_spriteFlushDepthHealed = false;
			s_spriteFlushWorldHeal = false;
			// The camera snapshot is dropped un-consumed: re-beginning a
			// camera without a device is not safe, and the next outermost
			// Capture overwrites it (depth is back to 0).
			s_flushCapCurCam = NULL;
			s_flushCapSceneCam = NULL;
			return;
		}
		// A captured REPLACE (blend OFF) is the black-quad signature a
		// deferred batch can leave behind - never replay it verbatim; rewrite
		// the snapshot to the canonical world normal-alpha block (:544-557).
		// ZWRITE keeps its captured value.
		bool capturedReplace = (s.blendEn == FALSE);
		if(capturedReplace){
			s.blendEn = s.drvBlendEn = (DWORD)TRUE;
			s.rwBlendEn = (RwUInt32)TRUE;
			s.srcBlend = s.drvSrcBlend = (DWORD)D3DBLEND_SRCALPHA;
			s.rwSrcBlend = (RwUInt32)rwBLENDSRCALPHA;
			s.dstBlend = s.drvDstBlend = (DWORD)D3DBLEND_INVSRCALPHA;
			s.rwDstBlend = (RwUInt32)rwBLENDINVSRCALPHA;
			s.blendOp = s.drvBlendOp = (DWORD)D3DBLENDOP_ADD;
		}
		// Forced-depth leak persistence: when the flush-boundary re-assert
		// forced canonical ZTEST/LESSEQUAL on a batch that arrived with the
		// leaked dead-depth pair (zen=0 / zf=ALWAYS|NEVER), do not replay that
		// captured pair on Close - it would immediately re-install the leak
		// the force just cured. Font/Im2D Z-off spans never take the force, so
		// their verbatim replay is unchanged.
		//
		// P4 world-close heal: the same rewrite now runs for a captured
		// dead-depth pair on a WORLD 0x70CF20 bracket even when no force ran
		// (s_spriteFlushWorldHeal, armed by the hook at Capture - cloud
		// sky-authored and 0x701FE9 screen-space brackets never arm it).
		// Close is the last writer of this bracket; replaying the leaked pair
		// here is what re-poisoned the next consumer regardless of every
		// per-draw repair in front of it.
		if(s_spriteFlushDepthHealed || s_spriteFlushWorldHeal){
			const bool deadDepth =
				(s.zenable == FALSE) ||
				(s.zfunc == (DWORD)D3DCMP_ALWAYS) ||
				(s.zfunc == (DWORD)D3DCMP_NEVER) ||
				(s.drvZenable == 0) ||
				(s.drvZfunc == (DWORD)D3DCMP_ALWAYS) ||
				(s.drvZfunc == (DWORD)D3DCMP_NEVER) ||
				(s.rwZtest == 0);
			if(deadDepth){
				if(s_sfWorldHealLog < SF_WORLD_HEAL_MAX &&
				   s_spriteFlushWorldHeal && !s_spriteFlushDepthHealed){
					++s_sfWorldHealLog;
					dbglog("[SfDepthHeal] n=%d/%d where=close world=1 "
					       "captured(dev zen=%u zf=%u drv zen=%u zf=%u "
					       "rw ztest=%u) -> canonical TRUE/LESSEQUAL "
					       "(replay no longer re-installs the leak)",
					       s_sfWorldHealLog, (int)SF_WORLD_HEAL_MAX,
					       (unsigned)s.zenable, (unsigned)s.zfunc,
					       (unsigned)s.drvZenable, (unsigned)s.drvZfunc,
					       (unsigned)s.rwZtest);
				}
				s.zenable = s.drvZenable = (DWORD)TRUE;
				s.rwZtest = (RwUInt32)TRUE;
				s.zfunc = s.drvZfunc = (DWORD)D3DCMP_LESSEQUAL;
			}
		}
		// Blend/alpha block in source order with sanitised blend factors.
		SpriteBlendContract();
		// ZENABLE: restore every captured layer verbatim (L1 rw twin, L2
		// driver cache, L3 raw device). No canonical force here - a font/Im2D
		// span legitimately runs Z-off and must be handed back unchanged; the
		// canonical contract belongs to the draw window only.
		pipeRwParkSet(rwRENDERSTATEZTESTENABLE,
		              s.rwZtest ? (RwUInt32)FALSE : (RwUInt32)TRUE,
		              s.rwZtest ? (RwUInt32)TRUE : (RwUInt32)FALSE);
		pipeL2ParkSet(D3DRS_ZENABLE,
		              s.drvZenable ? (RwUInt32)FALSE : (RwUInt32)TRUE,
		              s.drvZenable ? (RwUInt32)TRUE : (RwUInt32)FALSE);
		_rwD3D9RenderStateFlushCache();
		pipeL3Set(D3DRS_ZENABLE, s.zenable ? TRUE : FALSE);
		// ZFUNC: no rw twin - L2+L3 only; park LESSEQUAL<->ALWAYS.
		DWORD parkZFunc = (s.drvZfunc == (DWORD)D3DCMP_LESSEQUAL)
			? (DWORD)D3DCMP_ALWAYS : (DWORD)D3DCMP_LESSEQUAL;
		pipeL2ParkSet(D3DRS_ZFUNC, parkZFunc, s.drvZfunc);
		_rwD3D9RenderStateFlushCache();
		pipeL3Set(D3DRS_ZFUNC, s.zfunc);

		// ---- phase-1 extras (no source twin) ----
		// Appended AFTER the source's eleven-state block so that order stays
		// contiguous; none of these touches depth.
		//
		// Stage-0 raster: L1 park-and-set only. There is no L2 texture getter
		// in this tree and the raw device texture cannot be mapped back to an
		// RwTexture without dereferencing the raster extension, so the rw
		// cache is the single source (same rule as the ZWRITE guard) and the
		// next pre-draw flush publishes it. The park raster is guaranteed
		// different from the target so the L1 set is never a cache-hit no-op.
		{
			RwRaster *white = (gpWhiteTexture && gpWhiteTexture->raster)
				? gpWhiteTexture->raster : NULL;
			RwRaster *target = s.rwStage0Raster;
			RwRaster *park = (target == white) ? NULL : white;
			pipeRwParkSet(rwRENDERSTATETEXTURERASTER,
			              (RwUInt32)park, (RwUInt32)target);
			// Degenerate NULL/NULL pair: white unavailable AND the captured
			// stage-0 was NULL. park == target, so the L1 set is a cache-hit
			// no-op and a stale raw device texture survives (a NULL
			// RwD3D9SetTexture only repairs a non-NULL cache slot). The rw
			// cache already holds the NULL target, so pin the raw device
			// explicitly to restore the coherent NULL unbind.
			if(park == target && dev)
				dev->SetTexture(0, NULL);
		}
		// Stage-0 snapshot guard: rewrite a texture-ignoring captured combine
		// when a texture is actually bound; otherwise bounded receipt naming
		// cop/op. Canonical snapshot -> verbatim canonical.
		SpriteFlushStageState s0Replay = s.stage[0];
		bool s0Rewrite = false;
		if(!spriteStage0Canonical(s0Replay)){
			// Bound-texture witness: the L1 raster OR a raw device bind.
			// The two layers lag each other in both directions - the flush
			// hook runs BEFORE RW's pre-draw flush commits the L2 texture
			// (device behind L1), and a producer can park the raster in the
			// cache while the device still holds the previous pass's bind
			// (L1 behind device). Either witness proves the batch samples a
			// texture, so a texture-ignoring combine on the snapshot is a
			// drift in both cases. The device Get only runs on the
			// non-canonical branch (the hot path never pays it).
			bool bound = (s.rwStage0Raster != NULL);
			if(!bound){
				IDirect3DBaseTexture9 *tex = NULL;
				if(SUCCEEDED(dev->GetTexture(0, &tex)) && tex)
					bound = true;
				if(tex)
					tex->Release();	// GetTexture AddRef'd once
			}
			// BAKED (corona-shield refactor): the old spriteStateShield
			// bisect lever is gone - the bound-texture rewrite always runs.
			if(spriteStage0IgnoresTexture(s0Replay) && bound){
				s0Rewrite = true;
				s0Replay.colorOp = (DWORD)D3DTOP_MODULATE;
				s0Replay.colorArg1 = (DWORD)D3DTA_TEXTURE;
				s0Replay.colorArg2 = (DWORD)D3DTA_DIFFUSE;
				s0Replay.alphaOp = (DWORD)D3DTOP_MODULATE;
				s0Replay.alphaArg1 = (DWORD)D3DTA_TEXTURE;
				s0Replay.alphaArg2 = (DWORD)D3DTA_DIFFUSE;
			}
			if(s_sfStage0ReplayReceipts < SF_STAGE0_REPLAY_RECEIPT_MAX){
				++s_sfStage0ReplayReceipts;
				dbglog("[SfStage0] where=replay why=%s cop=%u ca1=%u ca2=%u "
				       "aop=%u aa1=%u aa2=%u",
				       s0Rewrite ? "bound-texture-ignored"
				                 : "snapshot-noncanonical",
				       (unsigned)s.stage[0].colorOp,
				       (unsigned)s.stage[0].colorArg1,
				       (unsigned)s.stage[0].colorArg2,
				       (unsigned)s.stage[0].alphaOp,
				       (unsigned)s.stage[0].alphaArg1,
				       (unsigned)s.stage[0].alphaArg2);
			}
		}
		// Replay all captured texture stages s0..s7 (see capture note: the
		// wave-1 s0+s1-only slim let dirty upper stages leak across flushes).
		for(int st = 0; st < SPRITE_FLUSH_TEXTURE_STAGES; st++){
			const SpriteFlushStageState &t = (st == 0 && s0Rewrite)
				? s0Replay : s.stage[st];
			spriteReplayTextureStage(st, D3DTSS_COLOROP, t.colorOp);
			spriteReplayTextureStage(st, D3DTSS_COLORARG1, t.colorArg1);
			spriteReplayTextureStage(st, D3DTSS_COLORARG2, t.colorArg2);
			spriteReplayTextureStage(st, D3DTSS_ALPHAOP, t.alphaOp);
			spriteReplayTextureStage(st, D3DTSS_ALPHAARG1, t.alphaArg1);
			spriteReplayTextureStage(st, D3DTSS_ALPHAARG2, t.alphaArg2);
		}
		// FVF / stream 0 / indices: replay L2+L3, then release the capture refs.
		RwD3D9SetStreamSource(0, s.geom.stream0, s.geom.stream0Offset,
		                      s.geom.stream0Stride);
		dev->SetStreamSource(0, s.geom.stream0, s.geom.stream0Offset,
		                     s.geom.stream0Stride);
		// fvf == 0 means a vertex shader/declaration was in charge at capture
		// time: replaying 0 would invalidate the RW driver's declaration
		// shadow for no gain, so leave the (FVF-free) pipeline alone.
		if(s.geom.fvf){
			RwD3D9SetFVF(s.geom.fvf);
			dev->SetFVF(s.geom.fvf);
		}
		_rwD3D9SetIndices(s.geom.indices);
		dev->SetIndices(s.geom.indices);
		spriteFlushReleaseGeometry(&s);
		s_spriteFlushDepthHealed = false;
		s_spriteFlushWorldHeal = false;
		// Camera last: BeginUpdate leaves the camera's own projection/view
		// driver state authoritative, so it must not be undone by anything
		// above. It only ever restores the 3D scene camera (see the helper).
		spriteFlushCameraRestore();

		if(dbglog_first("flushshield_restore"))
			dbglog("[FlushShield] restore blend=%d src=%d dst=%d zw=%d ref=%d%s",
			       (int)s.blendEn, (int)s.srcBlend, (int)s.dstBlend,
			       (int)s.zwrite, (int)s.alphaRef,
			       capturedReplace
			           ? " (captured REPLACE -> canonical normal-alpha)"
			           : "");
	}__except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_first("flushshield_close_fault"))
			dbglog("[FlushShield] close FAULT code=0x%08X - geometry "
			       "released, snapshot disarmed", GetExceptionCode());
		spriteFlushReleaseGeometry(&s);
		s_spriteFlushDepthHealed = false;
		s_spriteFlushWorldHeal = false;
		// Same cleanup as the no-device path: the camera snapshot is dropped
		// un-consumed so a faulted close cannot leave it armed.
		s_flushCapCurCam = NULL;
		s_flushCapSceneCam = NULL;
	}
}

