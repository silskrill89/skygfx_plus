#include "skygfx.h"
#include "chars.h"
#include "chars_shared.h"
#include "chars_texture.h"
#include "diagnostics.h"

// ---------------------------------------------------------------------------
// Stage-0 texture-raster resync (pedTexResync lever, expIV
// SkinStage0Resync): the skin pipeline's per-material bind must be a real
// cache<->device transition. The rw cache is never trusted on its own: the
// atomic's first textured material is resolved on every call and compared
// with the live device stage-0 bind, and any disagreement is repaired with
// the park-and-set idiom + raw device pin to the material raster.
//
// White latch: when the bind that would be installed is the white fallback
// (or rasterless), or the device already holds white, one throttled
// [PedWhite] receipt is logged and the change guard is reset so the next
// draw retries instead of caching a white bind.
// ---------------------------------------------------------------------------
static IDirect3DTexture9 *chars_rasterToD3DTex(RwRaster *ras)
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

// Device stage-0 probe with failure hardening. GetTexture AddRefs on success
// (every caller Releases the returned reference). On FAILURE the out pointer
// is not guaranteed to stay NULL, so a non-NULL handle it may have written is
// Released instead of being dropped on the floor (same failed-out-pointer rule
// as the water RT hardening).
static IDirect3DBaseTexture9 *chars_devGetStage0(IDirect3DDevice9 *dev)
{
	if(!dev)
		return NULL;
	IDirect3DBaseTexture9 *t = NULL;
	if(FAILED(dev->GetTexture(0, &t))){
		if(t)
			t->Release();
		return NULL;
	}
	return t;
}

// Bounded per-material receipt: emitted once per distinct RpMaterial pointer
// (cap 64, never throttled - the cap bounds the output). Emitted AFTER the
// stage-0 repair so postDev/stage0 are the post-bind truth: comparing postDev
// against matD3D answers whether the texture the device actually holds equals
// the raster the material expected; gpWRas names the white fallback raster.
static RpMaterial *s_pedMatSeen[64];
static int s_pedMatSeenCount = 0;

// Marks m as seen. Returns true only for the first sighting and only while
// the table has room; a full table stops the receipt (no further marking).
static bool chars_noteMaterialSeen(RpMaterial *m)
{
	if(!m)
		return false;
	for(int i = 0; i < s_pedMatSeenCount; i++)
		if(s_pedMatSeen[i] == m)
			return false;
	if(s_pedMatSeenCount >= 64)
		return false;
	s_pedMatSeen[s_pedMatSeenCount++] = m;
	return true;
}

static void chars_pedMatReceipt(IDirect3DDevice9 *dev, RpAtomic *atomic,
                                int numMats, RpMaterial *m, RwTexture *tex,
                                RwRaster *ras, RwRaster *gpWRas,
                                IDirect3DTexture9 *gpWD3D,
                                IDirect3DTexture9 *matD3D)
{
	IDirect3DBaseTexture9 *postDev = chars_devGetStage0(dev);
	void *stage0Raw = NULL;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &stage0Raw);
	if(stage0Raw == (void*)0xFFFFFFFF)
		stage0Raw = NULL;	// failed Get sentinel
	dbglog("[PedWhite] atomic=%p mats=%d mat=%p matD3D=%p gpWRas=%p gpWD3D=%p "
	       "postDev=%p stage0=%p tex=%p ras=%p name='%s'",
		(void*)atomic, numMats, (void*)m, (void*)matD3D,
		(void*)gpWRas, (void*)gpWD3D, (void*)postDev, stage0Raw,
		(void*)tex, (void*)ras,
		tex && tex->name[0] ? tex->name : "(none)");
	if(postDev)
		postDev->Release();
}

// ---------------------------------------------------------------------------
// Stage-0 fixed-function combine enforcement (PedStage0Combine).
// The ped skin path draws fixed-function (vertex-shader skinning, no pixel
// shader), so stage 0's COLOROP/ALPHAOP + args decide whether the bound
// material texture is sampled at all. Vanilla Im2D / shadow-composite and
// untextured default-pipeline draws legitimately leave stage 0 on
// SELECTARG2(DIFFUSE) (live evidence: [CMP2-POST] cop=3 ca1=2 ca2=0 aop=3
// aa1=2 aa2=0; [SfStage0] why=bound-texture-ignored pre(cop=3...)). The
// texture-bind repair below cannot see that: the texture IS bound and the
// device agrees, the combine simply discards it, so every ped rasterises as
// flat diffuse (gray/white mannequin while world/cars use shaders).
// Enforce the canonical textured-diffuse chain both ops with the same
// write-on-diff park->target L2 + raw L3 pin idiom as the sprite stage-0
// consensus. Gated by the caller's legacyFaithful / pedTexResync levers.
// ---------------------------------------------------------------------------
enum { CHARS_PED_S0_RECEIPT_MAX = 8 };
static const D3DTEXTURESTAGESTATETYPE kCharsPedS0Type[6] = {
	D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
	D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2
};
static const DWORD kCharsPedS0Want[6] = {
	(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE,
	(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE
};
static int s_pedS0ReceiptCount = 0;

static void chars_pedStage0ForceCombine(IDirect3DDevice9 *dev)
{
	if(!dev)
		return;
	DWORD got[6];
	bool ok[6];
	bool anyDiff = false;
	for(int i = 0; i < 6; i++){
		got[i] = 0xFFFFFFFFu;	// failed-read sentinel: never canonical
		ok[i] = SUCCEEDED(dev->GetTextureStageState(0, kCharsPedS0Type[i], &got[i]));
		// A failed read is repaired too (fail-closed to the canonical chain).
		if(!ok[i] || got[i] != kCharsPedS0Want[i])
			anyDiff = true;
	}
	if(!anyDiff)
		return;
	for(int i = 0; i < 6; i++){
		if(ok[i] && got[i] == kCharsPedS0Want[i])
			continue;
		DWORD park;
		if(kCharsPedS0Type[i] == D3DTSS_COLOROP ||
		   kCharsPedS0Type[i] == D3DTSS_ALPHAOP)
			park = (kCharsPedS0Want[i] == (DWORD)D3DTOP_DISABLE)
			     ? (DWORD)D3DTOP_MODULATE : (DWORD)D3DTOP_DISABLE;
		else
			park = ((kCharsPedS0Want[i] & (DWORD)D3DTA_SELECTMASK) == (DWORD)D3DTA_TEXTURE)
			     ? (DWORD)D3DTA_DIFFUSE : (DWORD)D3DTA_TEXTURE;
		RwD3D9SetTextureStageState(0, (RwUInt32)kCharsPedS0Type[i], park);
		RwD3D9SetTextureStageState(0, (RwUInt32)kCharsPedS0Type[i], kCharsPedS0Want[i]);
		dev->SetTextureStageState(0, kCharsPedS0Type[i], kCharsPedS0Want[i]);
	}
	if(s_pedS0ReceiptCount < CHARS_PED_S0_RECEIPT_MAX){
		++s_pedS0ReceiptCount;
		DWORD post[6];
		bool postOk = true;
		for(int i = 0; i < 6; i++){
			post[i] = 0xFFFFFFFFu;
			if(FAILED(dev->GetTextureStageState(0, kCharsPedS0Type[i], &post[i])))
				postOk = false;
		}
		dbglog("[PedStage0] combine pre(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
		       "post(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) ok=%d "
		       "(want cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)",
		       (unsigned)(ok[0] ? got[0] : 0xFFFFFFFFu),
		       (unsigned)(ok[1] ? got[1] : 0xFFFFFFFFu),
		       (unsigned)(ok[2] ? got[2] : 0xFFFFFFFFu),
		       (unsigned)(ok[3] ? got[3] : 0xFFFFFFFFu),
		       (unsigned)(ok[4] ? got[4] : 0xFFFFFFFFu),
		       (unsigned)(ok[5] ? got[5] : 0xFFFFFFFFu),
		       (unsigned)post[0], (unsigned)post[1], (unsigned)post[2],
		       (unsigned)post[3], (unsigned)post[4], (unsigned)post[5],
		       postOk ? 1 : 0);
	}
}

// Last stage-0 pair this function synced: (rw-cache raster, raw device texture).
// The park/set idiom below costs three REAL device texture writes every call
// (park != target, then target, then the raw pin). When neither layer moved
// since the last sync there is nothing to repair, so the call collapses to the
// already-read device probe: dual-pass draws hit this on the second pass, and
// atomics sharing a texture hit it across atoms and frames. Any writer that
// changes stage 0 through the rw cache invalidates by raster mismatch; a raw
// device-only write is caught by the probe. A white bind never populates this
// pair (retry latch), so it is re-attempted on the next draw.

void chars_PedStage0Resync(RpAtomic *atomic)
{
	if(chars_lf())
		return;	// P6: no pre-draw stage-0 resync under legacyFaithful
	if(config && !config->pedTexResync)
		return;	// bisect lever; no config = run (expIV parity)
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	// Stage-0 combine repair: the texture-bind resync below only fixes WHICH
	// raster is bound; a leaked SELECTARG1/SELECTARG2 combine makes the
	// fixed-function ped draw ignore it (gray/white mannequin). Enforce the
	// canonical chain before any early return so every path leaves stage 0
	// sampleable.
	chars_pedStage0ForceCombine(dev);

	void *rasRaw = NULL;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &rasRaw);
	RwRaster *cur = (RwRaster*)rasRaw;
	if(cur == (RwRaster*)0xFFFFFFFF)
		cur = NULL;	// failed Get sentinel
	RwRaster *cacheRas = cur;

	// P1: normalise the white fallback by ->raster before it is ever used; a
	// rasterless gpWhiteTexture is not a fallback (whiteTex may still be NULL
	// when the raster has no D3D texture).
	RwTexture *whiteTexObj = (gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : NULL;
	RwRaster *whiteRas = whiteTexObj ? whiteTexObj->raster : NULL;
	IDirect3DTexture9 *whiteTex = chars_rasterToD3DTex(whiteRas);

	// Material walk runs for EVERY ped mesh, not only the NULL-cache branch:
	// a non-NULL cache can still hold the previous mesh's raster, and trusting
	// it re-pins the wrong texture. P2: the first SAMPLABLE material texture
	// wins (raster present AND resolves to a D3D texture); a rasterless
	// texture is kept only for the receipt, never selected.
	RwTexture *matTex = NULL, *firstRasterless = NULL;
	// Multi-material receipt state: the first three material textures in
	// material order, the distinct rasters (saturating at 4 entries) and how
	// many materials carry a texture at all. The walk no longer stops at the
	// first sampleable material - it only keeps walking to fill this - while
	// matTex still receives the FIRST sampleable one, so the target choice
	// below is unchanged.
	RwTexture *recTex[3] = { NULL, NULL, NULL };
	RwRaster  *uniqRas[4] = { NULL, NULL, NULL, NULL };
	int nUniq = 0, nTextured = 0;
	// Bounded per-material latches: every distinct material this call (each
	// material pointer is noted once per run, cap 64 in chars_noteMaterialSeen)
	// with its own texture/raster/D3D, so (a) each distinct material gets a
	// [PedWhite] receipt naming its matD3D and (b) a repair run can give every
	// material with its own texture a real cache<->device transition.
	struct CharsPedMatBind {
		RpMaterial *m;
		RwTexture *tex;
		RwRaster *ras;
		IDirect3DTexture9 *d3d;
		bool isNew;
		bool logged;
	};
	enum { CHARS_PED_MAT_BINDS = 64 };
	CharsPedMatBind matBinds[CHARS_PED_MAT_BINDS];
	int nMatBinds = 0;
	RpGeometry *geom = atomic ? atomic->geometry : NULL;
	if(geom && geom->matList.materials){
		for(RwInt32 i = 0; i < geom->matList.numMaterials; i++){
			RpMaterial *m = geom->matList.materials[i];
			if(!m)
				continue;
			// Receipt bookkeeping runs for every material (textured or not) so
			// a distinct material pointer is logged exactly once.
			if(chars_noteMaterialSeen(m) && nMatBinds < CHARS_PED_MAT_BINDS){
				CharsPedMatBind &b = matBinds[nMatBinds++];
				b.m = m;
				b.tex = m->texture;
				b.ras = m->texture ? m->texture->raster : NULL;
				b.d3d = chars_rasterToD3DTex(b.ras);
				b.isNew = true;
				b.logged = false;
			}
			if(!m->texture)
				continue;
			RwTexture *t = m->texture;
			RwRaster *r = t->raster;
			IDirect3DTexture9 *tD3D = chars_rasterToD3DTex(r);
			nTextured++;
			for(int k = 0; k < 3; k++)
				if(!recTex[k]){ recTex[k] = t; break; }
			if(r){
				bool dup = false;
				for(int u = 0; u < nUniq; u++)
					if(uniqRas[u] == r) dup = true;
				if(!dup && nUniq < 4) uniqRas[nUniq++] = r;
			}
			if(!matTex && tD3D)
				matTex = t;
			if(!matTex && !firstRasterless && !tD3D)
				firstRasterless = t;
		}
	}
	RwRaster *matRas = matTex ? matTex->raster : NULL;
	IDirect3DTexture9 *matTexD3D = chars_rasterToD3DTex(matRas);
	const int numMats = geom ? (int)geom->matList.numMaterials : 0;

	// Multi-texture receipt: when the mesh binds more than one distinct
	// raster, the single stage-0 pick below can only make the ENTRY state
	// coherent - the skin pipeline rebinds stage 0 per material inside
	// RxPipelineExecute, and that bind is not reachable from this TU. One
	// throttled line names the first textures so an in-game run can confirm
	// which atomics still draw multi-texture (and whether the first pick is
	// even one of them).
	if(numMats > 1 && nUniq > 1 && dbglog_throttle("ped_multimat")){
		dbglog("[PedMultiMat] atomic=%p mats=%d textured=%d uniq=%d t0='%s' ras=%p d3d=%p t1='%s' ras=%p d3d=%p t2='%s' ras=%p d3d=%p",
			(void*)atomic, numMats, nTextured, nUniq,
			recTex[0] && recTex[0]->name[0] ? recTex[0]->name : "(none)",
			(void*)(recTex[0] ? recTex[0]->raster : NULL),
			(void*)chars_rasterToD3DTex(recTex[0] ? recTex[0]->raster : NULL),
			recTex[1] && recTex[1]->name[0] ? recTex[1]->name : "(none)",
			(void*)(recTex[1] ? recTex[1]->raster : NULL),
			(void*)chars_rasterToD3DTex(recTex[1] ? recTex[1]->raster : NULL),
			recTex[2] && recTex[2]->name[0] ? recTex[2]->name : "(none)",
			(void*)(recTex[2] ? recTex[2]->raster : NULL),
			(void*)chars_rasterToD3DTex(recTex[2] ? recTex[2]->raster : NULL));
	}

	if(cacheRas == NULL){
		// NULL-cache recovery receipt (one-shot, unchanged shape).
		static bool recoverLogged = false;
		if(!recoverLogged){
			recoverLogged = true;
			dbglog("[PedTex] stage0 NULL-cache recovered %s (atomic=%p)",
				matTex && matTex->name[0] ? matTex->name : "(white)",
				(void*)atomic);
		}
	}

	// Live device stage 0, read on EVERY call: the rw cache is only a hint,
	// the device layer is the authority on what is actually bound.
	IDirect3DBaseTexture9 *devTex = chars_devGetStage0(dev);

	// P3: decide ONE sampleable target (material -> white -> explicit NULL)
	// instead of adopting a stale cache entry. A target is only valid when its
	// raster resolves to a D3D texture; otherwise it is not a fallback.
	RwRaster *want = (matTex && matRas && matTexD3D) ? matRas
	               : (whiteRas && whiteTex)          ? whiteRas
	               : NULL;

	// White-detection latch: the target is the white fallback / rasterless,
	// or the device already holds the white texture (the classic white-ped
	// bind). A white bind is never remembered as the last-synced pair, so the
	// park-and-set is retried on the next draw.
	bool whiteBind = (want == NULL) || (want == whiteRas) ||
	                 (matTex && matTex == gpWhiteTexture) ||
	                 (whiteTex && devTex == (IDirect3DBaseTexture9*)whiteTex);
	bool whiteLogReq = false;
	if(whiteBind){
		whiteLogReq = dbglog_throttle("ped_white");
		s_resyncLastRaster = NULL;
		s_resyncLastTex = NULL;
	}

	// Validate BOTH layers against the decided target. A disagreement means
	// the cached/live bind belongs to another mesh: retarget to `want` and
	// clear the last-synced pair so the change guard below cannot
	// short-circuit the repair. When nothing is sampleable both layers must
	// read NULL -- a stale cache or device bind is still a mismatch.
	bool mismatch = false;
	if(want){
		if(cacheRas != want)
			mismatch = true;
		if(devTex != (IDirect3DBaseTexture9*)chars_rasterToD3DTex(want))
			mismatch = true;
	}else{
		mismatch = (cacheRas != NULL) || (devTex != NULL);
	}
	if(mismatch){
		// Throttled receipt for the mismatch itself: stage 0 is an RwRaster
		// (it has no name of its own), so it is identified by pointer and the
		// two known aliases, while the atomic side is named from the material
		// texture.
		if(dbglog_throttle("ped_tex_stage0")){
			dbglog("[PedTex] stage0 mismatch cache=%p%s dev=%p -> mat='%s' ras=%p (atomic=%p mats=%d)",
				(void*)cacheRas,
				(cacheRas == NULL) ? "(null)" : (cacheRas == whiteRas ? "(white)" : ""),
				(void*)devTex,
				matTex && matTex->name[0] ? matTex->name : "(none)",
				(void*)want, (void*)atomic, numMats);
		}
		cur = want;
		s_resyncLastRaster = NULL;
		s_resyncLastTex = NULL;
	}

	// Per-material latch (U9): only when the atomic-level state was actually
	// wrong (mismatch or a white target), give every distinct sampleable
	// material raster a real cache<->device transition (park-and-set + raw
	// pin), so a material with its own texture is not skipped on a stale
	// cache when the skin pipeline walks its material list. Healthy atomics
	// skip this loop entirely, so default behaviour is unchanged.
	if(mismatch || whiteBind){
		for(int bi = 0; bi < nMatBinds; bi++){
			CharsPedMatBind &b = matBinds[bi];
			if(!b.ras || !b.d3d || b.ras == want)
				continue;
			bool dup = false;
			for(int bj = 0; bj < bi; bj++)
				if(matBinds[bj].ras == b.ras){ dup = true; break; }
			if(dup)
				continue;
			RwRaster *mPark = (b.ras == whiteRas) ? (RwRaster*)NULL : whiteRas;
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)mPark);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)b.ras);
			dev->SetTexture(0, b.d3d);
			// Emit the per-material receipt right after this material's own
			// bind so postDev names this material's device texture.
			if(b.isNew && !b.logged){
				b.logged = true;
				chars_pedMatReceipt(dev, atomic, numMats, b.m, b.tex,
				                    b.ras, whiteRas, whiteTex, b.d3d);
			}
		}
	}

	// Change guard: cache still holds the raster we last synced and the device
	// stage still holds its paired texture -> nothing changed, nothing to do.
	// The white latch above already emptied the pair, so a white bind is
	// retried every draw.
	if(cur == s_resyncLastRaster && s_resyncLastTex &&
	   devTex == (IDirect3DBaseTexture9*)s_resyncLastTex){
		for(int bi = 0; bi < nMatBinds; bi++){
			CharsPedMatBind &b = matBinds[bi];
			if(b.isNew && !b.logged){
				b.logged = true;
				chars_pedMatReceipt(dev, atomic, numMats, b.m, b.tex,
				                    b.ras, whiteRas, whiteTex, b.d3d);
			}
		}
		if(devTex)
			devTex->Release();
		return;
	}

	// P4: park with a value guaranteed != target so both caches transition,
	// then bind what was decided -- never a raster that does not resolve to a
	// D3D texture. When nothing is sampleable the device unbind is explicit:
	// a NULL set through the rw cache does not repair a stale device bind.
	RwRaster *bindRas = (cur && chars_rasterToD3DTex(cur)) ? cur : (whiteTex ? whiteRas : NULL);
	IDirect3DTexture9 *bindTex = chars_rasterToD3DTex(bindRas);
	RwRaster *park = (bindRas == whiteRas) ? (RwRaster*)NULL : whiteRas;
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)park);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)bindRas);
	dev->SetTexture(0, bindTex);	// NULL is a deliberate unbind, not a cache artifact
	if(whiteBind){
		// Retry latch: never cache a white bind.
		s_resyncLastRaster = NULL;
		s_resyncLastTex = NULL;
	}else{
		s_resyncLastRaster = bindRas;
		s_resyncLastTex = bindTex;	// NULL pin -> guard never hits, retry next draw
	}
	for(int bi = 0; bi < nMatBinds; bi++){
		CharsPedMatBind &b = matBinds[bi];
		if(b.isNew && !b.logged){
			b.logged = true;
			chars_pedMatReceipt(dev, atomic, numMats, b.m, b.tex,
			                    b.ras, whiteRas, whiteTex, b.d3d);
		}
	}
	if(whiteLogReq){
		// P2: when no material is sampleable, name the first rasterless one
		// so the receipt still identifies what the mesh offered. Emitted
		// after the repair with postDev = device stage-0 truth.
		IDirect3DBaseTexture9 *postDev = chars_devGetStage0(dev);
		RwTexture *recTex = matTex ? matTex : firstRasterless;
		dbglog("[PedWhite] atomic=%p mats=%d cache=%p dev=%p mat=%p matD3D=%p "
		       "gpWRas=%p gpWD3D=%p postDev=%p name='%s'",
			(void*)atomic, numMats, (void*)cacheRas, (void*)devTex,
			(void*)matRas, (void*)matTexD3D, (void*)whiteRas,
			(void*)whiteTex, (void*)postDev,
			recTex && recTex->name[0] ? recTex->name : "(none)");
		if(postDev)
			postDev->Release();
	}
	if(devTex)
		devTex->Release();
}

// P7: stage-0 hand-back at span close. The skin pipeline binds every material
// of the atomic (including NULL for untextured ones), so the span can close on
// whatever the last material left behind. Normalise it with the same rule as
// the resync bind (P4): keep a raster that resolves to the live D3D texture,
// else bind the sampleable white fallback, else unbind explicitly - never hand
// the next consumer a rasterless/white artifact or a stale device bind. The
// receipt keeps the [PedWhite] field format of the resync line, with the span
// key in the atomic slot and '(span-exit)' as the texture name.
void chars_PedStage0HandBack(void)
{
	if(chars_lf())
		return;	// P6: no stage-0 hand-back under legacyFaithful
	// Fix: the pedTexResync bisect lever must gate the hand-back itself, not
	// only its caller (chars_contract.cpp). The resync already self-guards, so
	// pedTexResync=0 previously left stage 0 untouched at draw but still
	// rewrote it at span exit - a lever that did not actually isolate stage 0.
	if(config && !config->pedTexResync){
		if(dbglog_first("PedTexFix_handback_lever"))
			dbglog("[PedTexFix] handback gated by pedTexResync=0 (stage 0 left untouched)");
		return;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	void *rasRaw = NULL;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &rasRaw);
	RwRaster *cur = (RwRaster*)rasRaw;
	if(cur == (RwRaster*)0xFFFFFFFF)
		cur = NULL;	// failed Get sentinel
	IDirect3DTexture9 *curD3D = chars_rasterToD3DTex(cur);

	IDirect3DBaseTexture9 *devTex = chars_devGetStage0(dev);

	RwTexture *whiteTexObj = (gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : NULL;
	RwRaster *whiteRas = whiteTexObj ? whiteTexObj->raster : NULL;
	IDirect3DTexture9 *whiteTex = chars_rasterToD3DTex(whiteRas);

	bool sampleable = cur && curD3D && devTex == (IDirect3DBaseTexture9*)curD3D;
	if(!sampleable){
		RwRaster *bindRas = whiteTex ? whiteRas : NULL;
		IDirect3DTexture9 *bindTex = whiteTex;
		RwRaster *park = (bindRas == whiteRas) ? (RwRaster*)NULL : whiteRas;
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)park);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)bindRas);
		dev->SetTexture(0, bindTex);	// NULL is a deliberate unbind
		if(dbglog_throttle("ped_white_exit")){
			IDirect3DBaseTexture9 *postDev = chars_devGetStage0(dev);
			dbglog("[PedWhite] atomic=%p mats=%d cache=%p dev=%p mat=%p matD3D=%p "
			       "gpWRas=%p gpWD3D=%p postDev=%p name='%s'",
				(void*)s_pedSpan.key, 0, (void*)cur, (void*)devTex,
				(void*)bindRas, (void*)bindTex, (void*)whiteRas,
				(void*)whiteTex, (void*)postDev, "(span-exit)");
			if(postDev)
				postDev->Release();
		}
		// The bind above was decided from device truth (cache vs live device),
		// not from the remembered pair: whichever pair is cached no longer
		// describes stage 0, so drop it and let the next resync re-derive.
		s_resyncLastRaster = NULL;
		s_resyncLastTex = NULL;
	}
	if(devTex)
		devTex->Release();
}

// Post-draw stage-0 re-check (U9): the per-material bind loop inside
// RxPipelineExecute is not reachable from this tree, so after the execute the
// device stage 0 is probed. Only an actual bad bind (white fallback or NULL)
// on an atomic that has at least one sampleable non-white material re-runs
// chars_PedStage0Resync (which logs the throttled [PedWhite] receipt and
// repairs). Healthy draws pay one GetTexture and return, state untouched.
void chars_PedPostDrawCheck(RpAtomic *atomic)
{
	if(chars_lf())
		return;	// P6: no stage-0 work under legacyFaithful
	if(config && !config->pedTexResync)
		return;	// bisect lever
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	RwTexture *whiteTexObj = (gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : NULL;
	RwRaster *whiteRas = whiteTexObj ? whiteTexObj->raster : NULL;
	IDirect3DTexture9 *whiteTex = chars_rasterToD3DTex(whiteRas);

	RpGeometry *geom = atomic ? atomic->geometry : NULL;
	bool hasSampleable = false;
	if(geom && geom->matList.materials){
		for(RwInt32 i = 0; i < geom->matList.numMaterials; i++){
			RpMaterial *m = geom->matList.materials[i];
			if(!m || !m->texture)
				continue;
			IDirect3DTexture9 *d3d = chars_rasterToD3DTex(m->texture->raster);
			if(d3d && d3d != whiteTex){
				hasSampleable = true;
				break;
			}
		}
	}
	if(!hasSampleable)
		return;

	IDirect3DBaseTexture9 *devTex = chars_devGetStage0(dev);
	bool bad = (devTex == NULL) ||
	           (whiteTex && devTex == (IDirect3DBaseTexture9*)whiteTex);
	if(devTex)
		devTex->Release();
	if(bad)
		chars_PedStage0Resync(atomic);
}
