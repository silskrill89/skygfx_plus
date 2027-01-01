// ===========================================================================
// spriteflush_consensus.cpp - 3-layer divergence re-apply and its receipts
// (split of spriteFlushShield.cpp; whole functions verbatim).
// ===========================================================================
#include "../skygfx.h"
#include "spriteFlushShield.h"
#include "spriteflush_internal.h"
#include <string.h>	// strcmp/memcmp/memcpy/strlen for the receipt window

// Producer hand-off flag (coronaShield.cpp) and the shared buffered-sprite
// count (0xC6A158): used by the deferred-batch downgrade guard below.
extern bool g_coronaBodyDone;

// ===========================================================================
// DEFERRED-BATCH DOWNGRADE GUARD (task: audit dev-authority downgrade)
// ===========================================================================
// A producer body (CCoronas exit restore / CPointLights exit replay) writes
// the canonical normal-alpha pair (blend=1 src=SRCALPHA dst=INVSRCALPHA) into
// L2+L3 when it returns, while the SilentPatch-deferred batch is still queued
// in the 0x70CF20 buffer. The raw device then holds 5/6 at the deferred flush;
// if the RW cache still holds the additive ONE/ONE block, the consensus below
// would copy 5/6 into the cache legs ("devdrv consensus" / "dev authority"),
// locking the batch's layers to the non-additive value the producer's
// exit-restore put there. Rule: while a deferred sprite batch is pending
// (g_coronaBodyDone armed) OR the current 0x70CF20 flush carries a non-empty
// batch (0xC6A158 > 0, still live at hook entry), NEVER downgrade blend /
// src / dst to a non-additive target. The repair is recorded as an
// unresolved skip receipt (why=deferred-additive-hold) so the hold is
// visible; the flush-boundary additive re-assert owns the actual draw state.
// One-shot hold ledger (docs/reports/angel-sparkle-dots.md §5.2): the hold is
// bounded to ONE pending batch. The first flush that observes the pending
// batch may take the hold; it is consumed at the end of that flush's
// consensus pass, so later flushes of the same batch repair normally instead
// of re-firing the skip on every flush (was 167x per src/dst leg). The ledger
// re-arms when 0xC6A158 drains to 0 (next pending batch). The blend leg is
// NEVER held (see predicate): holding it left the device ALPHABLENDENABLE=0
// while the caches said TRUE, and RW's change-gated cache then never
// re-issued the blend-enable for the next sprite producer (colored dots).
static bool s_spriteHoldConsumed = false;
static bool s_spriteHoldFired = false;

static bool
spriteConsensusHoldAdditive(D3DRENDERSTATETYPE state, unsigned target)
{
	if(state == D3DRS_ALPHABLENDENABLE)
		return false;	// blend OFF is never the sprite contract
	if(state != D3DRS_SRCBLEND && state != D3DRS_DESTBLEND)
		return false;	// hold only the additive src/dst legs
	if(target == (unsigned)D3DBLEND_ONE)
		return false;	// already additive target
	if(!g_coronaBodyDone){
		int batch = 0;
		__try{
			batch = *(const int *)0xC6A158;
		}__except(EXCEPTION_EXECUTE_HANDLER){
			batch = 0;
		}
		if(batch <= 0){
			s_spriteHoldConsumed = false;	// drained: re-arm
			return false;
		}
	}
	if(s_spriteHoldConsumed)
		return false;	// hold already spent on this pending batch
	s_spriteHoldFired = true;
	return true;
}

// ---------------------------------------------------------------------------
// Divergence re-apply (NB10 #6) - runs on EVERY flush, not just the throttled
// probe above. When one leg of a 3-layer read disagrees with the others, the
// draw keeps rasterising the stale value for the rest of the frame. The
// DEVICE is the authority (the only layer that rasterises; the RW caches are
// hints, same doctrine as shadowContract's legacy sync and bldSetTexture):
// a raw device writer (sunShadow / depthPrepass / buildingPipe raw brackets,
// the exe shadow pass) moves L3 while L1/L2 stay behind, so overwriting the
// device from a cache consensus fights that writer and corrupts the pass
// (the [FlushShieldReapply] blend/src/dst/zen dev 0->1 / 5->2 / 6->2 /
// 0->1 wiring every flush while [CMP2] still reads the shadow-pass values):
//
//   rw != drv, dev == drv  -> target = drv; heal the RW CACHE leg (rw drifted)
//   rw != drv, dev == rw   -> target = rw;  heal the DRIVER leg (drv drifted)
//   rw == drv, dev != rw   -> target = dev; heal BOTH CACHE legs to the
//                             device value; the device leg is never written
//   all three differ      -> no consensus; left to the park-and-set close
//                            replay (the probe still logs the split).
//
// Each repair goes through the drifted layer's OWN setter - rw cache:
// RwRenderStateSet (park->target so a cache hit cannot swallow the target),
// driver: RwD3D9SetRenderState (pending[] only; the next applied[]-gated
// pre-draw flush commits it - this file never flushes the driver cache, the
// epoch doctrine owns that), device: pipeL3Set (raw pin, bumps the epoch).
// This is the SpriteRestoreZWrite discipline generalised to the five shared
// states. Blend factors are only re-issued inside the fixed-function / rw
// domain 1..11 (rwBLENDZERO..rwBLENDSRCALPHA SAT == D3DBLEND_ZERO..SRCALPHASAT).
//
// READ VALIDITY (leak guard): a failed Get leaves its out-param untouched.
// The boolean legs used to be seeded 0, which is a LEGAL value (FALSE): a
// failed L2/L3 read could therefore pair with the other zeroed leg to form a
// FALSE consensus and demote the last valid leg - blend/zwrite/ztest OFF,
// the solid-square/black sprite signature - and the rw-cache repair would
// make that demotion survive the device reset. Every read is now checked,
// out-params are seeded 0xFFFFFFFF (never a legal value), and a state whose
// three legs were not all read is recorded as an unresolved mismatch and
// never repaired. A three-way split or an out-of-domain target is likewise
// an unresolved mismatch (leak candidate): both kinds are handed to the
// bounded 5 s receipt window below - one [SfConsensusSum] total per window
// (lines suppressed + counts by state/reason) and at most 8 [SfConsensus]
// sample lines per window, none while the state tuple is unchanged - so a
// persistent unhealed split stays visible in the log without a per-flush
// flood.
// ---------------------------------------------------------------------------
// 16: five states x two cache legs (the rw==drv!=dev device-authority heal
// records both legs), so one flush's complete repair set fits while the
// receipt stays bounded.
enum { SPRITE_REAPPLY_MAX = 16 };
struct SpriteReapplyLog
{
	int count;
	const char *state[SPRITE_REAPPLY_MAX];
	const char *layer[SPRITE_REAPPLY_MAX];
	const char *why[SPRITE_REAPPLY_MAX];
	unsigned oldv[SPRITE_REAPPLY_MAX];
	unsigned newv[SPRITE_REAPPLY_MAX];
	// Unresolved mismatches (leak candidates) - same bound.
	int skipCount;
	const char *skipState[SPRITE_REAPPLY_MAX];
	const char *skipWhy[SPRITE_REAPPLY_MAX];
	unsigned skipMask[SPRITE_REAPPLY_MAX];
	unsigned skipRw[SPRITE_REAPPLY_MAX];
	unsigned skipDrv[SPRITE_REAPPLY_MAX];
	unsigned skipDev[SPRITE_REAPPLY_MAX];
};

static void
spriteReapplyRecord(SpriteReapplyLog *log, const char *state, const char *layer,
                    const char *why, unsigned oldv, unsigned newv)
{
	if(log->count >= SPRITE_REAPPLY_MAX)
		return;
	const int i = log->count++;
	log->state[i] = state;
	log->layer[i] = layer;
	log->why[i] = why;
	log->oldv[i] = oldv;
	log->newv[i] = newv;
}

static void
spriteReapplySkip(SpriteReapplyLog *log, const char *state, const char *why,
                  unsigned mask, unsigned rwV, unsigned drvV, unsigned devV)
{
	if(log->skipCount >= SPRITE_REAPPLY_MAX)
		return;
	const int i = log->skipCount++;
	log->skipState[i] = state;
	log->skipWhy[i] = why;
	log->skipMask[i] = mask;
	log->skipRw[i] = rwV;
	log->skipDrv[i] = drvV;
	log->skipDev[i] = devV;
}

// Compare one state's three legs, re-issue the drifted leg to the consensus.
// boolDomain: enable/boolean states (TRUE/FALSE in both domains); otherwise a
// blend factor (rw and D3D share 1..11).
// validMask: bit0 = L1 rw read succeeded, bit1 = L2 driver read succeeded,
// bit2 = L3 device read succeeded. Any missing leg skips the state (a failed
// read is not evidence) and records it as an unresolved mismatch.
static void
spriteReapplyConsensus(SpriteReapplyLog *log, const char *name,
                       D3DRENDERSTATETYPE state, RwRenderState rwState,
                       bool boolDomain, unsigned validMask,
                       unsigned rwV, unsigned drvV, unsigned devV)
{
	int layer;	// 1 = rw cache, 2 = driver cache, 4 = device
	unsigned target, oldv;
	const char *why;
	if((validMask & 7u) != 7u){
		spriteReapplySkip(log, name, "read", validMask, rwV, drvV, devV);
		return;	// incomplete evidence: never repair from it
	}
	if(rwV == drvV){
		// Both caches agree but differ from the device: under device
		// authority the caches are the stale legs (a raw L3 writer moved the
		// device without touching L1/L2). NEVER overwrite the device from
		// here - that fights the raw writer and corrupts the pass it is
		// bracketing (shadow pass blend=0/src=5/dst=6/zen=0). Heal BOTH cache
		// legs to the device value through their own setters; pending L2 is
		// committed by the next applied[]-gated pre-draw flush (and equals
		// the device value, so the device cannot move).
		target = devV;
		if(target == rwV)
			return;
		if(!boolDomain && (target < 1u || target > 11u)){
			spriteReapplySkip(log, name, "domain", validMask, rwV, drvV, devV);
			return;	// outside the fixed-function / rw domain: not re-issuable
		}
		if(spriteConsensusHoldAdditive(state, target)){
			spriteReapplySkip(log, name, "deferred-additive-hold",
			                  validMask, rwV, drvV, devV);
			return;	// deferred sprite batch pending: keep caches additive
		}
		const RwUInt32 d = (RwUInt32)target;
		const RwUInt32 parkRw = boolDomain
			? (d ? (RwUInt32)FALSE : (RwUInt32)TRUE)
			: ((d == (RwUInt32)rwBLENDSRCALPHA) ? (RwUInt32)rwBLENDINVSRCALPHA
			                                    : (RwUInt32)rwBLENDSRCALPHA);
		RwRenderStateSet(rwState, (void*)parkRw);
		RwRenderStateSet(rwState, (void*)d);
		const RwUInt32 parkDrv = boolDomain
			? (d ? (RwUInt32)FALSE : (RwUInt32)TRUE)
			: ((d == (RwUInt32)D3DBLEND_SRCALPHA) ? (RwUInt32)D3DBLEND_INVSRCALPHA
			                                      : (RwUInt32)D3DBLEND_SRCALPHA);
		RwD3D9SetRenderState((RwUInt32)state, parkDrv);
		RwD3D9SetRenderState((RwUInt32)state, d);
		spriteReapplyRecord(log, name, "rw", "dev authority", rwV, target);
		spriteReapplyRecord(log, name, "drv", "dev authority", drvV, target);
		return;
	}else if(devV == drvV){
		target = drvV; layer = 1; oldv = rwV; why = "devdrv consensus";
	}else if(devV == rwV){
		target = rwV; layer = 2; oldv = drvV; why = "devrw consensus";
	}else{
		spriteReapplySkip(log, name, "split", validMask, rwV, drvV, devV);
		return;	// no consensus
	}
	if(!boolDomain && (target < 1u || target > 11u)){
		spriteReapplySkip(log, name, "domain", validMask, rwV, drvV, devV);
		return;	// outside the fixed-function / rw domain: not re-issuable
	}
	if(spriteConsensusHoldAdditive(state, target)){
		spriteReapplySkip(log, name, "deferred-additive-hold",
		                  validMask, rwV, drvV, devV);
		return;	// deferred sprite batch pending: keep caches additive
	}
	const RwUInt32 t = (RwUInt32)target;
	if(layer == 1){
		const RwUInt32 park = boolDomain
			? (t ? (RwUInt32)FALSE : (RwUInt32)TRUE)
			: ((t == (RwUInt32)rwBLENDSRCALPHA) ? (RwUInt32)rwBLENDINVSRCALPHA
			                                   : (RwUInt32)rwBLENDSRCALPHA);
		RwRenderStateSet(rwState, (void*)park);
		RwRenderStateSet(rwState, (void*)t);
	}else if(layer == 2){
		const RwUInt32 park = boolDomain
			? (t ? (RwUInt32)FALSE : (RwUInt32)TRUE)
			: ((t == (RwUInt32)D3DBLEND_SRCALPHA) ? (RwUInt32)D3DBLEND_INVSRCALPHA
			                                     : (RwUInt32)D3DBLEND_SRCALPHA);
		RwD3D9SetRenderState((RwUInt32)state, park);
		RwD3D9SetRenderState((RwUInt32)state, t);
	}else{
		pipeL3Set(state, (DWORD)target);
	}
	spriteReapplyRecord(log, name,
	                    layer == 1 ? "rw" : layer == 2 ? "drv" : "dev",
	                    why, oldv, target);
}

// Boolean leg for the consensus arguments: 0/1 when the read succeeded,
// 0xFFFFFFFF (never a legal value, and visibly not a boolean) when it failed.
static unsigned
spriteBoolLeg(RwUInt32 raw, bool ok)
{
	return ok ? (raw ? 1u : 0u) : 0xFFFFFFFFu;
}

// ---------------------------------------------------------------------------
// Stage-0 combine consensus (class-E flat square: [FlushDraw] s0(cop=3 ca2=0)
// = SELECTARG2(DIFFUSE), radial texture ignored).
//
// Texture-stage 0 has no L1/L2 twin in this tree (no RwD3D9GetTextureStageState
// getter, and the rw cache carries only the raster), so the three-layer
// consensus above cannot cover it. The provable drift test that remains is the
// bound-texture one: when a stage-0 texture is ACTUALLY bound on the raw device
// (what the rasteriser samples), a combine op that references the texture in
// neither operand - SELECTARG2(DIFFUSE/TFACTOR), DISABLE, ... - discards it and
// the quad rasterises as flat vertex colour. Untextured batches (no s0 bind)
// are never touched: SELECTARG2(DIFFUSE) is their legitimate path.
//
// A failed GetTextureStageState / GetTexture is incomplete evidence: the state
// is never repaired from it (same rule as the five shared states) and ONE
// bounded [SfStage0] receipt names the pre cop/op pair so the next run proves
// which side failed. Repair is write-on-diff (only legs that differ from the
// canonical textured-diffuse sprite chain), L2 park->target then raw L3 pin -
// the exact writers of coronaStage0WriteL2L3 / spriteReplayTextureStage.
// Gated on the existing spriteStateShield lever (default 1 = ON).
// ---------------------------------------------------------------------------
enum { SF_STAGE0_RECEIPT_MAX = 8 };
static int s_sfStage0ReceiptCount = 0;

static const D3DTEXTURESTAGESTATETYPE kSfS0Type[6] = {
	D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
	D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2
};
static const DWORD kSfS0Want[6] = {
	(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE,
	(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE
};

// True when the combine op never reads TEXTURE (with the source modifier bits
// masked off: D3DTA_COMPLEMENT/ALPHAREPLICATE leave the SELECTMASK base).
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

static void
spriteStage0ConsensusWrite(D3DTEXTURESTAGESTATETYPE type, DWORD target)
{
	DWORD park;
	if(type == D3DTSS_COLOROP || type == D3DTSS_ALPHAOP)
		park = (target == (DWORD)D3DTOP_DISABLE) ? (DWORD)D3DTOP_MODULATE
		                                        : (DWORD)D3DTOP_DISABLE;
	else
		park = ((target & (DWORD)D3DTA_SELECTMASK) == (DWORD)D3DTA_TEXTURE)
			? (DWORD)D3DTA_DIFFUSE : (DWORD)D3DTA_TEXTURE;
	RwD3D9SetTextureStageState(0, (RwUInt32)type, park);
	RwD3D9SetTextureStageState(0, (RwUInt32)type, target);
	if(d3d9device)
		d3d9device->SetTextureStageState(0, type, target);
}

static void
spriteFlushConsensusStage0(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	// BAKED (corona-shield refactor): the old spriteStateShield bisect lever
	// is gone - the stage-0 consensus repair always runs (default-1 behaviour).
	DWORD got[6];
	bool ok[6];
	bool allOk = true;
	for(int i = 0; i < 6; i++){
		got[i] = 0xFFFFFFFFu;	// failed-read sentinel: never canonical
		ok[i] = SUCCEEDED(dev->GetTextureStageState(0, kSfS0Type[i], &got[i]));
		if(!ok[i])
			allOk = false;
	}
	IDirect3DBaseTexture9 *base = NULL;
	const HRESULT texR = dev->GetTexture(0, &base);
	const bool texOk = SUCCEEDED(texR);
	bool bound = texOk && base != NULL;
	if(base)
		base->Release();	// GetTexture AddRef'd once
	// The raw device texture can lag behind the producer's bind: the sprite
	// flush hook runs at the call to 0x734EA0, BEFORE RW's pre-draw cache
	// flush commits the L2 texture raster, so GetTexture(0) may still return
	// the previous pass's (or no) texture while the rw cache L1 already holds
	// the texture the draw will sample. The L1 raster is the RW authority for
	// what the batch rasterises with, so an unbound device read falls back to
	// it (a producer that cleared the raster leaves L1 NULL -> untextured
	// batch, never touched). The stage-0 repair then covers quiet-window
	// corona-atlas flushes (0xC3E000 family) whose inherited combine was
	// SELECTARG2(DIFFUSE) instead of MODULATE(TEXTURE, DIFFUSE).
	if(!bound){
		RwUInt32 rwRaster = 0;
		if(RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &rwRaster) &&
		   rwRaster != 0u)
			bound = true;
	}
	if(!texOk || !allOk){
		// Incomplete evidence: never repair; one bounded receipt names the
		// cop/op pair that WAS read so the next run can attribute the miss.
		if(s_sfStage0ReceiptCount < SF_STAGE0_RECEIPT_MAX){
			++s_sfStage0ReceiptCount;
			dbglog("[SfStage0] why=read s0=%s cop=%u ca1=%u ca2=%u "
			       "aop=%u aa1=%u aa2=%u -> no repair",
			       !texOk ? "texfail" : "stsfail",
			       ok[0] ? (unsigned)got[0] : 0xFFFFFFFFu,
			       ok[1] ? (unsigned)got[1] : 0xFFFFFFFFu,
			       ok[2] ? (unsigned)got[2] : 0xFFFFFFFFu,
			       ok[3] ? (unsigned)got[3] : 0xFFFFFFFFu,
			       ok[4] ? (unsigned)got[4] : 0xFFFFFFFFu,
			       ok[5] ? (unsigned)got[5] : 0xFFFFFFFFu);
		}
		return;
	}
	if(!bound)
		return;	// untextured batch: combine is the producer's authored state
	const bool ignores =
		spriteStage0OpIgnoresTexture(got[0], got[1], got[2]) ||
		spriteStage0OpIgnoresTexture(got[3], got[4], got[5]);
	if(!ignores)
		return;	// texture is sampled: not a drift
	bool anyDiff = false;
	for(int i = 0; i < 6; i++)
		if(got[i] != kSfS0Want[i])
			anyDiff = true;
	if(!anyDiff)
		return;
	for(int i = 0; i < 6; i++)
		if(got[i] != kSfS0Want[i])
			spriteStage0ConsensusWrite(kSfS0Type[i], kSfS0Want[i]);
	DWORD post[6];
	bool postOk = true;
	for(int i = 0; i < 6; i++){
		post[i] = 0xFFFFFFFFu;
		if(FAILED(dev->GetTextureStageState(0, kSfS0Type[i], &post[i])))
			postOk = false;
	}
	if(s_sfStage0ReceiptCount < SF_STAGE0_RECEIPT_MAX){
		++s_sfStage0ReceiptCount;
		dbglog("[SfStage0] why=bound-texture-ignored "
		       "pre(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
		       "post(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) ok=%d "
		       "(want cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)",
		       (unsigned)got[0], (unsigned)got[1], (unsigned)got[2],
		       (unsigned)got[3], (unsigned)got[4], (unsigned)got[5],
		       (unsigned)post[0], (unsigned)post[1], (unsigned)post[2],
		       (unsigned)post[3], (unsigned)post[4], (unsigned)post[5],
		       postOk ? 1 : 0);
	}
}

// ===========================================================================
// Bounded [SfConsensus] receipt window (LOG/RECEIPTS ONLY: the repair,
// hold-additive, device-authority and layer-target logic above is untouched).
// ===========================================================================
// The leak receipts used to print from inside the per-flush loop under the
// shared 2 s throttle tag, so a persistent split produced hundreds of
// [SfConsensus] lines per run. They are now bounded three ways:
//
//   1. state tuple - the flush's whole skip set (state/why/mask/rw/drv/dev)
//      is compared with the previous flush's; while it is UNCHANGED no
//      per-flush line is emitted at all (each held-back line is counted);
//   2. sample budget - a changed tuple prints at most
//      SF_CONSENSUS_SAMPLE_MAX (8) [SfConsensus] sample lines per
//      SF_CONSENSUS_WINDOW_MS (5 s) window, in the original format;
//   3. window total - the window closes with one [SfConsensusSum] line:
//      flushes / lines / samples / suppressed totals plus the per
//      (state, reason) event counts, so a fully suppressed split still
//      shows up in aggregate.
//
// The window only rolls when spriteFlushReapplyConsensus() runs, so an idle
// game emits nothing (no timer thread, no idle receipts). Every existing
// guard is kept: the legacyFaithful bypass at the call site (lf_win() in
// spriteFlushShield.cpp), the spriteStateShield lever, the failed-read
// mask, SPRITE_REAPPLY_MAX, the stage-0 receipt cap and the
// flushshield_reapply throttle on the repair lines.
// ===========================================================================
enum {
	SF_CONSENSUS_WINDOW_MS = 5000,	// per-window summary cadence
	SF_CONSENSUS_SAMPLE_MAX = 8,	// [SfConsensus] sample lines per window
	SF_CONSENSUS_BUCKET_MAX = 32,	// 5 states x 4 reasons = 20 counted
	SF_CONSENSUS_TUPLE_MAX = 1280	// worst case: 16 skips x ~72 chars
};

struct SpriteConsensusWin {
	int armed;
	double startMs;
	int flushes;	// flushes that carried at least one leak line
	int events;	// leak lines seen (state/reason entries)
	int samples;	// leak lines actually emitted
	int suppressed;	// leak lines held back (tuple unchanged or budget)
	int buckets;
	const char *bState[SF_CONSENSUS_BUCKET_MAX];
	const char *bWhy[SF_CONSENSUS_BUCKET_MAX];
	int bCount[SF_CONSENSUS_BUCKET_MAX];
	char tuple[SF_CONSENSUS_TUPLE_MAX];	// previous flush's skip set
	int tupleLen;
};
// POD, zero-initialized: no dynamic init, no guard, no lock (the caller is
// the render thread, same as s_sfStage0ReceiptCount below).
static SpriteConsensusWin s_sfConsensusWin;

// Canonical one-line form of a flush's whole skip set, so two flushes with
// the same (state, why, mask, rw, drv, dev) entries compare equal.
static void
spriteConsensusTuple(const SpriteReapplyLog *log, char *out, int cap,
                     int *lenOut)
{
	int n = 0;
	out[0] = 0;
	for(int i = 0; i < log->skipCount; i++){
		const int w = snprintf(out + n, cap - n, "%s/%s/%u/%u/%u/%u;",
		                       log->skipState[i], log->skipWhy[i],
		                       log->skipMask[i], log->skipRw[i],
		                       log->skipDrv[i], log->skipDev[i]);
		if(w <= 0 || w >= cap - n){	// truncated or failed: keep what we have
			out[cap - 1] = 0;
			n = (int)strlen(out);
			break;
		}
		n += w;
	}
	*lenOut = n;
}

// Per (state, reason) event counter for the window summary.
static void
spriteConsensusBucket(SpriteConsensusWin *w, const char *state,
                      const char *why)
{
	for(int i = 0; i < w->buckets; i++)
		if(strcmp(w->bState[i], state) == 0 && strcmp(w->bWhy[i], why) == 0){
			++w->bCount[i];
			return;
		}
	if(w->buckets >= SF_CONSENSUS_BUCKET_MAX)
		return;	// cannot happen (20 combos) - totals above still carry it
	const int i = w->buckets++;
	w->bState[i] = state;
	w->bWhy[i] = why;
	w->bCount[i] = 1;
}

// One [SfConsensusSum] total per closed window (no-op on an idle window).
static void
spriteConsensusSum(const SpriteConsensusWin *w)
{
	if(w->events <= 0)
		return;
	char counts[1400];
	int n = 0;
	counts[0] = 0;
	for(int i = 0; i < w->buckets; i++){
		const int k = snprintf(counts + n, sizeof(counts) - n, "%s%s/%s=%d",
		                       i ? " " : "", w->bState[i], w->bWhy[i],
		                       w->bCount[i]);
		if(k <= 0 || k >= (int)sizeof(counts) - n)
			break;
		n += k;
	}
	dbglog("[SfConsensusSum] window=%dms flushes=%d lines=%d samples=%d/%d "
	       "suppressed=%d counts=%s",
	       SF_CONSENSUS_WINDOW_MS, w->flushes, w->events, w->samples,
	       SF_CONSENSUS_SAMPLE_MAX, w->suppressed, counts);
}

// Bounded sink for one flush's unresolved mismatches: tuple dedupe, then the
// per-window sample budget, with every held-back line counted for the
// [SfConsensusSum] total. Only logging; nothing here repairs or reads state.
static void
spriteConsensusReceipts(const SpriteReapplyLog *log)
{
	SpriteConsensusWin *w = &s_sfConsensusWin;
	const double now = perfNow();
	if(!w->armed){
		w->armed = 1;
		w->startMs = now;
	}else if(now - w->startMs >= (double)SF_CONSENSUS_WINDOW_MS){
		spriteConsensusSum(w);	// close the previous window
		w->startMs = now;
		w->flushes = 0;
		w->events = 0;
		w->samples = 0;
		w->suppressed = 0;
		w->buckets = 0;
		// The tuple is deliberately NOT reset: "unchanged state tuple" spans
		// windows, so a split that persists for minutes still prints no
		// per-flush line - only the window totals move.
	}
	char tuple[SF_CONSENSUS_TUPLE_MAX];
	int tupleLen = 0;
	spriteConsensusTuple(log, tuple, sizeof(tuple), &tupleLen);
	const bool same = (tupleLen == w->tupleLen) &&
	                  memcmp(tuple, w->tuple, tupleLen) == 0;
	memcpy(w->tuple, tuple, tupleLen + 1);
	w->tupleLen = tupleLen;

	++w->flushes;
	for(int i = 0; i < log->skipCount; i++){
		++w->events;
		spriteConsensusBucket(w, log->skipState[i], log->skipWhy[i]);
		if(same){
			// State tuple unchanged since the previous flush: no per-flush
			// line at all, only the running total.
			++w->suppressed;
			continue;
		}
		if(w->samples < SF_CONSENSUS_SAMPLE_MAX){
			++w->samples;
			dbglog("[SfConsensus] leak state=%s why=%s mask=%u "
			       "rw=%u drv=%u dev=%u",
			       log->skipState[i], log->skipWhy[i], log->skipMask[i],
			       log->skipRw[i], log->skipDrv[i], log->skipDev[i]);
		}else{
			++w->suppressed;	// per-window sample budget exhausted
		}
	}
}

// Read the five shared states on all three layers and re-apply every drift.
// One throttled receipt (tag flushshield_reapply) per repair event; the
// unresolved mismatches leave the loop and go through the bounded 5 s
// [SfConsensusSum] window above instead of sharing that gate.
// Stage-0 combine/args run after the five states (see above).
void
spriteFlushReapplyConsensus(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	// Out-params pre-seeded 0xFFFFFFFF: a failed Get leaves the out-param
	// untouched, and it can never be mistaken for a legal boolean FALSE.
	RwUInt32 rwB = 0xFFFFFFFFu, rwSrc = 0xFFFFFFFFu, rwDst = 0xFFFFFFFFu;
	RwUInt32 rwZw = 0xFFFFFFFFu, rwZen = 0xFFFFFFFFu;
	const RwBool rwBok   = RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwB);
	const RwBool rwSrcOk = RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	const RwBool rwDstOk = RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	const RwBool rwZwOk  = RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZw);
	const RwBool rwZenOk = RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZen);
	RwUInt32 drvB = 0xFFFFFFFFu, drvSrc = 0xFFFFFFFFu, drvDst = 0xFFFFFFFFu;
	RwUInt32 drvZw = 0xFFFFFFFFu, drvZen = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvB);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZw);
	RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZen);
	DWORD devB = 0xFFFFFFFFu, devSrc = 0xFFFFFFFFu, devDst = 0xFFFFFFFFu;
	DWORD devZw = 0xFFFFFFFFu, devZen = 0xFFFFFFFFu;
	const HRESULT devBrR   = dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &devB);
	const HRESULT devSrcR  = dev->GetRenderState(D3DRS_SRCBLEND, &devSrc);
	const HRESULT devDstR  = dev->GetRenderState(D3DRS_DESTBLEND, &devDst);
	const HRESULT devZwR   = dev->GetRenderState(D3DRS_ZWRITEENABLE, &devZw);
	const HRESULT devZenR  = dev->GetRenderState(D3DRS_ZENABLE, &devZen);

	// A failed rw or device read is missing evidence, not a value: that leg's
	// validity bit is cleared and the state is left alone (recorded as an
	// unresolved mismatch). The L2 driver Get is a pending[] read (void) and
	// cannot fail.
	const bool rwOk = (rwBok != FALSE) && (rwSrcOk != FALSE) &&
	                  (rwDstOk != FALSE) && (rwZwOk != FALSE) &&
	                  (rwZenOk != FALSE);
	const bool devOk = SUCCEEDED(devBrR) && SUCCEEDED(devSrcR) &&
	                   SUCCEEDED(devDstR) && SUCCEEDED(devZwR) &&
	                   SUCCEEDED(devZenR);
	const unsigned mask = (rwOk ? 1u : 0u) | 2u | (devOk ? 4u : 0u);

	SpriteReapplyLog log;
	log.count = 0;
	log.skipCount = 0;
	// Booleans collapse to 0/1 (D3DZB_USEW -> enabled); blend factors stay in
	// the shared 1..11 domain. A failed read carries 0xFFFFFFFF through to
	// the mask-guarded call and the skip receipt.
	spriteReapplyConsensus(&log, "blend", D3DRS_ALPHABLENDENABLE,
	                       rwRENDERSTATEVERTEXALPHAENABLE, true, mask,
	                       spriteBoolLeg(rwB, rwOk), drvB ? 1u : 0u,
	                       devOk ? (devB ? 1u : 0u) : 0xFFFFFFFFu);
	spriteReapplyConsensus(&log, "src", D3DRS_SRCBLEND, rwRENDERSTATESRCBLEND,
	                       false, mask, rwOk ? rwSrc : 0xFFFFFFFFu,
	                       drvSrc, devOk ? devSrc : 0xFFFFFFFFu);
	spriteReapplyConsensus(&log, "dst", D3DRS_DESTBLEND, rwRENDERSTATEDESTBLEND,
	                       false, mask, rwOk ? rwDst : 0xFFFFFFFFu,
	                       drvDst, devOk ? devDst : 0xFFFFFFFFu);
	spriteReapplyConsensus(&log, "zw", D3DRS_ZWRITEENABLE,
	                       rwRENDERSTATEZWRITEENABLE, true, mask,
	                       spriteBoolLeg(rwZw, rwOk), drvZw ? 1u : 0u,
	                       devOk ? (devZw ? 1u : 0u) : 0xFFFFFFFFu);
	spriteReapplyConsensus(&log, "zen", D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
	                       true, mask, spriteBoolLeg(rwZen, rwOk),
	                       drvZen ? 1u : 0u,
	                       devOk ? (devZen ? 1u : 0u) : 0xFFFFFFFFu);
	if(s_spriteHoldFired){
		s_spriteHoldConsumed = true;	// one-shot: spent on this pending batch
		s_spriteHoldFired = false;
	}
	if((log.count > 0 || log.skipCount > 0) &&
	   dbglog_throttle("flushshield_reapply")){
		for(int i = 0; i < log.count; i++)
			dbglog("[FlushShieldReapply] state=%s layer=%s %u->%u why=%s",
			       log.state[i], log.layer[i], log.oldv[i], log.newv[i],
			       log.why[i]);
	}
	// [SfConsensus] leak receipts are no longer printed from this loop: they
	// go through the bounded 5 s window above (tuple dedupe, <=8 samples per
	// window, one [SfConsensusSum] total). Log/receipts only.
	if(log.skipCount > 0)
		spriteConsensusReceipts(&log);
	// Stage-0 combine/args (no L1/L2 twin): bound-texture-ignoring drift only.
	spriteFlushConsensusStage0();
}

