// pipeline_state.cpp - the three-layer render-state doctrine: L1 rw
// cache / L2 RW D3D9 driver cache / L3 raw device, the raw-write epoch,
// cull and alpha pins, the world baseline and the read-only shadow probe.
// Split from pipelinecommon.cpp (pure move); declarations in skygfx.h.
#include "pipeline_state.h"
#include "diagnostics.h"
#include <string.h>
#include <stdio.h>

// ============================================================
// L1/L2/L3 write primitives — one choke point per doctrine layer,
// and THE canonical park order for the whole tree:
//
//     PARK-THEN-TARGET PER LAYER
//       L1:  park -> target   (pipeRwParkSet)
//       L2:  park -> target   (pipeL2ParkSet)
//       L3:  target only      (pipeL3Set, unconditional raw pin)
//
// A state's L1 pair completes BEFORE its L2 pair starts; the raw L3
// pin comes last. That is the order pipeForceCullMode and
// pipeEnterAlphaMode compose, and the order pipeApplyWorldBaseline
// uses.
//
// Park values are ALWAYS chosen different from the target on every
// layer they are written through, so no cache can no-op them: layers
// (1) and (2) only transition on a value CHANGE and the driver-cache
// flush is applied[]-gated. No draw can occur between the writes, so
// the transient park never reaches the device.
//
//   (1) pipeRwParkSet — rw cache park -> target. Two RwRenderStateSet
//       calls: the park is what makes the following target a real
//       transition even when the cache already holds it.
//   (2) pipeL2ParkSet — RW D3D9 driver cache park -> target, same rule.
//   (3) pipeL3Set     — unconditional raw device write (null-guarded).
//       It is the only layer an applied[]-gated flush cannot repair.
//
// Callers still own the flush and the layer interleaving; each helper
// is exactly the sequence previously inlined at the call site.
// ============================================================
void
pipeRwParkSet(RwRenderState state, RwUInt32 park, RwUInt32 target)
{
	RwRenderStateSet(state, (void*)park);
	RwRenderStateSet(state, (void*)target);
}

void
pipeL2ParkSet(D3DRENDERSTATETYPE state, RwUInt32 park, RwUInt32 target)
{
	RwD3D9SetRenderState((RwUInt32)state, park);
	RwD3D9SetRenderState((RwUInt32)state, target);
}

// ---------------------------------------------------------------
// Raw-write epoch.
//
// The renderer is single-threaded (one D3D9 device, one render
// thread), so a plain static counter is enough - no interlocked.
//
// Bumped by EVERY raw layer-(3) write in this file, without exception:
// pipeL3Set is the only writer, and pipeDeviceStateSet plus every repair
// path (alpha pin, alpha restore, cull force) go through it. A bump
// means the device may no longer be provably equal to what the RW caches
// hold, so anything that remembers "the device still equals the caches"
// (the alpha pin in pipeEnterAlphaMode, pipeForceAlphaBlock in
// buildingPipe.cpp) must re-validate. Over-approximating is deliberate:
// a missed bump is an unsound pin, an extra bump only costs a re-pin.
//
// pipeL3Set VERIFIES before it writes. On the slow path it reads the live
// device back (ONE GetRenderState) and re-issues the write only when the
// device really differs from the target - the RW caches are never part of
// that decision, because a raw writer can leave both caches agreeing while
// the device holds something else (the [FlushDraw3L] blend/zwrite
// signature: caches 2/2 + Z-write off, device 5/6 + Z-write on). A
// verified no-op does NOT bump (the device did not move); every real
// device write does. A foreign raw writer that moves the device MUST bump
// for the pin proofs to hold - that is the doctrine, and it is why the
// fast path may trust an unchanged epoch.
//
// Paired writers (pipeForceCullMode, pipeEnter/ExitAlphaMode) mirror the
// caches first and then write the device to the same value, so their
// bump is conservative, never unsound. The cull guard's own 3-slot
// shadow fast path returns BEFORE its raw write when all three layers
// already agree, so a repeated cull force does not bump and the alpha
// pin survives unchanged stretches - only a real cull transition (or a
// detected drift) invalidates it.
// ---------------------------------------------------------------
static unsigned s_pipeRawEpoch = 0;

// Exposed to buildingPipe.cpp (pipeForceAlphaBlock) so both alpha-block
// pins share ONE epoch - declared extern there, not in skygfx.h, to keep
// the API surface local to the two files that use it.
unsigned
pipeRawEpoch(void)
{
	return s_pipeRawEpoch;
}

// Defined after every epoch-keyed proof (shadow slots, block cache, alpha pin,
// cull shadow) so a 32-bit epoch wrap can clear them before the wrapped value
// is ever compared, and so a recreated device drops proofs bound to the old
// device object.
static void PipeEpochWrapReset(void);
static void PipeStateSyncDevice(IDirect3DDevice9 *dev);

static void
pipeRawEpochBump(void)
{
	++s_pipeRawEpoch;
	if(s_pipeRawEpoch == 0)
		PipeEpochWrapReset();
}

// ---------------------------------------------------------------
// [PipeRW] flush-required-site wrapper + bounded receipts.
//
// RW 3.6 commits L2 (desired[] + the dirty list) ONLY inside
// _rwD3D9RenderStateFlushCache (0x7FC200, applied[]-gated: it pushes
// desired[state] to the device only while applied[] differs). Every site
// in this file that (a) reads the device to VERIFY a value while an L2
// write may still be pending, or (b) pins the device RAW while a later
// pre-draw flush could push a different desired[] straight back over the
// pin, must flush first - the L1 -> L2 -> flush -> L3 stateTxnEnd order
// (statecontract.cpp). PipeRWFlushAt is that flush:
//   * it ALWAYS commits (byte-identical to the bare call it replaces at
//     the two pre-existing sites, so default behavior is unchanged);
//   * on the first 8 occurrences overall it probes the site's state
//     before/after the commit, so a live session can prove what the
//     flush actually moved; after that it is one flush call, no probe,
//     no log (steady-state cost = the flush RW itself would run at the
//     next draw anyway, since no draw can occur in between).
// Receipts are also throttled on the global 2 s interval, so a burst
// cannot spend the 8-line budget in one frame.
// ---------------------------------------------------------------
void _rwD3D9RenderStateFlushCache(void);

static unsigned s_pipeRWReceiptN = 0;

// True when a [PipeRW] line may be emitted: bounded to the first 8 lines
// across every [PipeRW] site in this file, throttled like the other
// state receipts.
static bool
PipeRWReceipt(void)
{
	if(s_pipeRWReceiptN >= 8 || !dbglog_throttle("piperw"))
		return false;
	++s_pipeRWReceiptN;
	return true;
}

static void
PipeRWFlushAt(const char *site, D3DRENDERSTATETYPE probe)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(dev && PipeRWReceipt()){
		DWORD before = 0xFFFFFFFFu, after = 0xFFFFFFFFu;
		dev->GetRenderState(probe, &before);
		_rwD3D9RenderStateFlushCache();
		dev->GetRenderState(probe, &after);
		dbglog("[PipeRW] flush site=%s state=%u before=0x%X after=0x%X epoch=%u",
		       site, (unsigned)probe, (unsigned)before, (unsigned)after,
		       s_pipeRawEpoch);
	}else{
		_rwD3D9RenderStateFlushCache();
	}
}

// Stage-0 texture-alpha latch (gta_sa 1.0 US, capstone ground truth):
// while [0xC9A4EC] != 0 the VERTEXALPHAENABLE handler 0x7FE0A0 still
// updates the L1 cache dword but SUPPRESSES the desired[]/dirty-list
// queue, so an L1-only write would be lost to the flush and the exe's
// later cache-hit RwRenderStateSet would early-out against a value the
// device never received. The dword sits in gta_sa.exe's .data (image base
// 0x400000, no ASLR) and is mapped for the whole process lifetime, so a
// plain read cannot fault - same raw-slot idiom as shadowContract.cpp's
// kRsAlphaLatch.
static const DWORD kPipeAlphaLatchAddr = 0xC9A4ECu;

static DWORD
PipeRWReadAlphaLatch(void)
{
	return *(const volatile DWORD *)kPipeAlphaLatchAddr;
}

// Verified layer-(3) shadow: what a readback (or our own write) proved the
// device holds, and at which epoch. A slot is a proof only while
// s_pipeRawEpoch still equals its epoch - any raw write bumps and
// invalidates every slot, which is exactly the fast-path check.
// Direct-indexed by D3DRENDERSTATETYPE (all ids used here are <= 209; the
// guard below sends anything larger down the slow path, never OOB).
// A device Reset moves every state at once: the Reset path is a raw writer
// of all of them and must bump the epoch (or the shadow would vouch for
// pre-Reset values at an unchanged epoch).
struct PipeL3Slot {
	DWORD    value;
	unsigned epoch;
	bool     valid;
};
enum { PIPE_L3_SLOTS = 256 };
static PipeL3Slot s_l3Shadow[PIPE_L3_SLOTS];

// A device Reset (and the frame-boundary baseline that re-pins after one)
// moves every device state at once. The shadow is only sound while the epoch
// still identifies the device generation, so both drops MUST bump the epoch
// and clear every slot (comment at the shadow declaration above: a Reset that
// leaves the epoch unchanged lets the shadow vouch for pre-Reset values and
// lets the alpha pin's epoch proof survive Reset). Bounded receipt: only when
// something was actually valid, throttled like the other state receipts.
static void
PipeL3ShadowInvalidate(const char *why)
{
	bool any = false;
	for(int i = 0; i < PIPE_L3_SLOTS; i++){
		if(s_l3Shadow[i].valid){
			any = true;
			s_l3Shadow[i].valid = false;
		}
	}
	pipeRawEpochBump();
	if(any && dbglog_throttle("statecoh_reset"))
		dbglog("[StateCoh] l3 shadow invalidated (%s) epoch=%u",
		       why ? why : "(none)", s_pipeRawEpoch);
}

// ---------------------------------------------------------------
// Redundant-state filtering (Atom Tier-1 adoption, atom-08-perf.md:
// CommandListStates "already applied" bits + PipelineStateCache keying).
//
// The callbacks, guards and baseline re-write the same small set of
// render states over and over - once per mesh, once per atomic. The L3
// pin is deliberately unconditional (it repairs a writer that broke the
// doctrine), but when nothing moved it is a device write for a value
// the device already holds.
//
// StateBlockKey is that small set (blend family, z family, cull, alpha
// test), hashed with FNV-1a. A 64-entry direct-mapped cache remembers
// the last applied key with its sequence id and the raw-write epoch it
// was applied at. pipeDeviceStateSet consults it BEFORE its legs:
//
//     cached <=> entry.key   == the prospective block
//             && entry.seq   == s_blockSeq      (no tracked write since)
//             && entry.epoch == s_pipeRawEpoch  (no real device write since)
//     skip   <=> cached && StateBlockLive(block)
//
// StateBlockLive is the existing L3 proof reused verbatim (every tracked
// shadow slot valid at the current epoch and holding the value) - the
// cache is never trusted alone, and NO driver call is made to decide a
// hit. A miss falls through to the normal legs, whose pipeL3Set slow
// path is the only place a readback happens. On a skip the L1/L2 legs
// still run (cheap cache writes that keep the driver cache coherent);
// only the raw L3 pin is dropped.
//
// Invalidation is the epoch itself: every real device write bumps it,
// so any foreign raw writer invalidates the whole cache without
// touching it. A device Reset lands here through the frame-boundary
// pipeApplyWorldBaseline (explicit drop) and its re-pin. Entries are
// also bound to the device pointer, so a recreated device starts cold.
// ---------------------------------------------------------------
static const D3DRENDERSTATETYPE s_blockStates[] = {
	D3DRS_ALPHABLENDENABLE,
	D3DRS_SRCBLEND,
	D3DRS_DESTBLEND,
	D3DRS_BLENDOP,
	D3DRS_ZENABLE,
	D3DRS_ZFUNC,
	D3DRS_ZWRITEENABLE,
	D3DRS_CULLMODE,
	D3DRS_ALPHATESTENABLE,
	D3DRS_ALPHAFUNC,
	D3DRS_ALPHAREF,
};
enum { PIPE_BLOCK_STATES = (int)(sizeof(s_blockStates)/sizeof(s_blockStates[0])) };

struct StateBlockKey {
	DWORD values[PIPE_BLOCK_STATES];
};

enum { PIPE_BLOCK_CACHE = 64 };	// power of two, direct-mapped

struct StateBlockEntry {
	StateBlockKey key;
	unsigned      seq;	// sequence id of the last applied block
	unsigned      epoch;	// raw-write epoch at record time
	bool          valid;
};
static StateBlockEntry s_blockCache[PIPE_BLOCK_CACHE];
static unsigned s_blockSeq = 0;			// bumps on every tracked L3 write
// Device pointer the proofs were recorded against (block cache, L3 shadow,
// alpha pin, cull shadow). A change clears all of them (PipeStateSyncDevice).
static IDirect3DDevice9 *s_stateDevice = NULL;

// Receipt counters: hit = key matched, skip = verified live and skipped,
// miss = no key match. Emitted throttled and then reset.
static unsigned s_blockHit = 0, s_blockMiss = 0, s_blockSkip = 0;

static void
StateBlockReceipt(void)
{
	if(dbglog_throttle("state_block")){
		dbglog("[StateBlock] hit=%u miss=%u skip=%u",
		       s_blockHit, s_blockMiss, s_blockSkip);
		s_blockHit = s_blockMiss = s_blockSkip = 0;
	}
}

// Tracked-state slot, or -1. Bounded linear scan over the one table.
static int
StateBlockIndex(D3DRENDERSTATETYPE state)
{
	for(int i = 0; i < PIPE_BLOCK_STATES; i++)
		if(s_blockStates[i] == state)
			return i;
	return -1;
}

// ---------------------------------------------------------------------------
// RW 3.6 deferred-state raw slots (same idiom as shadowContract.cpp:1861-1879).
// desired[state] at kPipeRsDesiredBase + state*8, applied[state] at
// kPipeRsAppliedBase + state*4. SEH-guarded so a receipt or a live check can
// never take the pass down; both are read-only here (the block filter never
// writes RW's queue).
// ---------------------------------------------------------------------------
static const DWORD kPipeRsDesiredBase = 0xC991D0u;
static const DWORD kPipeRsAppliedBase = 0xC98E88u;
// RW's desired[] (stride 8) and applied[] (stride 4) arrays cover D3D states
// 0..209 (D3DRS_BLENDOPALPHA = 209): applied base 0xC98E88 to desired base
// 0xC991D0 is exactly 210 * 4 bytes. A larger index would read past the
// applied[] array (into desired[] / foreign data), never a valid slot - the
// same 210-state bound state_txn.cpp uses (kScRsStatesMax).
enum { PIPE_RS_STATES_MAX = 210 };

static bool
PipeStateRawRead(DWORD addr, DWORD *out)
{
	if(!out)
		return false;
	__try{
		*out = *(const volatile DWORD *)addr;
		return true;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		*out = 0xFFFFFFFFu;
		return false;
	}
}

static bool
PipeStateDesiredRead(D3DRENDERSTATETYPE state, DWORD *out)
{
	if(!out)
		return false;
	const unsigned idx = (unsigned)state;
	if(idx >= (unsigned)PIPE_RS_STATES_MAX){
		*out = 0xFFFFFFFFu;
		return false;
	}
	return PipeStateRawRead(kPipeRsDesiredBase + idx * 8u, out);
}

static bool
PipeStateAppliedRead(D3DRENDERSTATETYPE state, DWORD *out)
{
	if(!out)
		return false;
	const unsigned idx = (unsigned)state;
	if(idx >= (unsigned)PIPE_RS_STATES_MAX){
		*out = 0xFFFFFFFFu;
		return false;
	}
	return PipeStateRawRead(kPipeRsAppliedBase + idx * 4u, out);
}

static const char *
StateBlockStateName(D3DRENDERSTATETYPE state)
{
	switch(state){
	case D3DRS_ALPHABLENDENABLE: return "ALPHABLENDENABLE";
	case D3DRS_SRCBLEND:         return "SRCBLEND";
	case D3DRS_DESTBLEND:        return "DESTBLEND";
	case D3DRS_BLENDOP:          return "BLENDOP";
	case D3DRS_ZENABLE:          return "ZENABLE";
	case D3DRS_ZFUNC:            return "ZFUNC";
	case D3DRS_ZWRITEENABLE:     return "ZWRITEENABLE";
	case D3DRS_CULLMODE:         return "CULLMODE";
	case D3DRS_ALPHATESTENABLE:  return "ALPHATESTENABLE";
	case D3DRS_ALPHAFUNC:        return "ALPHAFUNC";
	case D3DRS_ALPHAREF:         return "ALPHAREF";
	default:                     return "UNKNOWN";
	}
}

// Bounded receipt: first 8 lines, then the global 2 s throttle. Names the
// tracked key and prints what the block expected against RW's desired[] (and
// the applied[] shadow, diagnostic only).
static unsigned s_blockDesiredReceiptN = 0;
static void
StateBlockDesiredReceipt(D3DRENDERSTATETYPE state, DWORD expected,
	DWORD desired, DWORD applied)
{
	if(s_blockDesiredReceiptN < 8)
		++s_blockDesiredReceiptN;
	else if(!dbglog_throttle("state_block_desired"))
		return;
	dbglog("[StateBlockDesired] key=%s state=%u expected=0x%X desired=0x%X applied=0x%X",
	       StateBlockStateName(state), (unsigned)state,
	       (unsigned)expected, (unsigned)desired, (unsigned)applied);
}

// FNV-1a (32-bit), byte-wise so the hash is endianness-independent.
static unsigned
StateBlockHash(const StateBlockKey &k)
{
	unsigned h = 2166136261u;
	for(int i = 0; i < PIPE_BLOCK_STATES; i++){
		DWORD v = k.values[i];
		for(int b = 0; b < 4; b++){
			h ^= (unsigned)((v >> (b * 8)) & 0xFFu);
			h *= 16777619u;
		}
	}
	return h;
}

// The key the L3 shadow currently proves, optionally overriding one slot
// (the state pipeDeviceStateSet is about to write).
static void
StateBlockKeyFromShadow(StateBlockKey *k, int slot, DWORD overrideValue)
{
	for(int i = 0; i < PIPE_BLOCK_STATES; i++){
		const unsigned idx = (unsigned)s_blockStates[i];
		k->values[i] = (idx < (unsigned)PIPE_L3_SLOTS && s_l3Shadow[idx].valid &&
		                s_l3Shadow[idx].epoch == s_pipeRawEpoch)
			? s_l3Shadow[idx].value
			: 0xFFFFFFFFu;	// never a real value: forces a miss
	}
	if(slot >= 0)
		k->values[slot] = overrideValue;
}

// Existing L3 proof, reused: every tracked state is valid at the current
// epoch and still holds the block value. No driver call. Also validates RW's
// deferred desired[] slot: a foreign L2 write can change desired[state] while
// the L3 shadow still proves the block value, and the next pre-draw flush
// (applied[]-gated) then pushes desired[] over the device with no epoch bump.
// Any desired[] mismatch (or unreadable slot) fails the block toward
// re-capture/re-apply, never toward trusting a stale value.
static bool
StateBlockLive(const StateBlockKey &k)
{
	for(int i = 0; i < PIPE_BLOCK_STATES; i++){
		const unsigned idx = (unsigned)s_blockStates[i];
		if(idx >= (unsigned)PIPE_L3_SLOTS)
			return false;
		if(!s_l3Shadow[idx].valid ||
		   s_l3Shadow[idx].epoch != s_pipeRawEpoch ||
		   s_l3Shadow[idx].value != k.values[i])
			return false;
		DWORD desired = 0xFFFFFFFFu, applied = 0xFFFFFFFFu;
		const bool ok = PipeStateDesiredRead((D3DRENDERSTATETYPE)idx, &desired);
		if(!ok || desired != k.values[i]){
			PipeStateAppliedRead((D3DRENDERSTATETYPE)idx, &applied);
			StateBlockDesiredReceipt((D3DRENDERSTATETYPE)idx,
				k.values[i], desired, applied);
			return false;
		}
	}
	return true;
}

static void
StateBlockRecord(const StateBlockKey &k)
{
	StateBlockEntry &e = s_blockCache[StateBlockHash(k) & (PIPE_BLOCK_CACHE - 1)];
	e.key   = k;
	e.seq   = s_blockSeq;
	e.epoch = s_pipeRawEpoch;
	e.valid = true;
}

// Called from pipeL3Set after every write. `moved` is true when the value
// the device provably holds actually changed (a real write, or a shadow
// correction); a no-op pin leaves the block untouched and does NOT bump,
// or every redundant L3 write would evict a still-valid entry. Only a
// fully live block is recorded, so a hit can never vouch for a
// half-applied one.
static void
StateBlockNoteL3(D3DRENDERSTATETYPE state, bool moved)
{
	if(StateBlockIndex(state) < 0)
		return;
	if(moved)
		++s_blockSeq;
	StateBlockKey k;
	StateBlockKeyFromShadow(&k, -1, 0);
	if(StateBlockLive(k))
		StateBlockRecord(k);
}

// Consulted by pipeDeviceStateSet before its legs. True = the block is
// already applied and still live: skip the raw L3 pin.
static bool
StateBlockConsult(D3DRENDERSTATETYPE state, DWORD value)
{
	const int slot = StateBlockIndex(state);
	if(slot < 0)
		return false;
	if(d3d9device)
		PipeStateSyncDevice(d3d9device);
	StateBlockKey want;
	StateBlockKeyFromShadow(&want, slot, value);
	const StateBlockEntry &e = s_blockCache[StateBlockHash(want) & (PIPE_BLOCK_CACHE - 1)];
	const bool cached = e.valid &&
	                    e.epoch == s_pipeRawEpoch &&
	                    e.seq == s_blockSeq &&
	                    memcmp(&e.key, &want, sizeof(want)) == 0;
	const bool live = cached && StateBlockLive(want);
	if(cached)
		++s_blockHit;
	else
		++s_blockMiss;
	if(live)
		++s_blockSkip;
	StateBlockReceipt();
	return live;
}

// Explicit drop at the frame-boundary baseline (the Reset-tolerant
// re-pin): any block cached before it describes device state that the
// baseline is about to overwrite.
static void
StateBlockInvalidate(void)
{
	memset(s_blockCache, 0, sizeof(s_blockCache));
	++s_blockSeq;
}

// Exported drop for the device-Reset path (postfx Reset hook). Same clear as
// StateBlockInvalidate, plus one receipt line when there was something to
// drop: Reset runs rarely, so the log is unthrottled like the [RESET] lines.
// The device pointer check in StateBlockConsult cannot catch a Reset - the
// IDirect3DDevice9 object survives it - so this explicit drop is what keeps
// pre-Reset blocks from surviving into the re-created state.
void
PipelineState_DropStateBlockCache(const char *why)
{
	if(d3d9device)
		PipeStateSyncDevice(d3d9device);
	bool any = false;
	for(int i = 0; i < PIPE_BLOCK_CACHE; i++){
		if(s_blockCache[i].valid){
			any = true;
			break;
		}
	}
	StateBlockInvalidate();
	// Same drop for the L3 proof: a Reset recreates every device state, so
	// the shadow slots and the alpha pin's epoch proof (both keyed on the
	// raw-write epoch) are stale too, not only the block cache.
	PipeL3ShadowInvalidate(why);
	if(any)
		dbglog("[StateBlock] cache dropped (%s)", why ? why : "(none)");
}

void
pipeL3Set(D3DRENDERSTATETYPE state, DWORD value)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	PipeStateSyncDevice(dev);

	// Flush-required site (PipeRWFlushAt): commit every pending L2 write
	// BEFORE the readback below and BEFORE the raw pin.
	//   verify: while desired[] is still unflushed, the GetRenderState
	//     below reads a device the next pre-draw flush is about to move,
	//     so a "device already holds value" verdict can record a shadow
	//     the flush then breaks with NO epoch bump - the readback is only
	//     sound against a settled device (the [FlushDraw3L] class: the
	//     flush, not a raw writer, was the mover).
	//   pin: a pin issued while applied[] != desired[] is pushed over by
	//     the next pre-draw flush (applied[]-gated push of desired[]),
	//     which is how a device-only pin (zstate/corona-style callers
	//     that never touch L2) dies under a dirty list someone else
	//     left behind. After this flush applied[] equals desired[], so
	//     the gate stays shut until the next L2 write and the pin is
	//     the last word on the device - the stateTxnEnd guarantee, now
	//     held for every pipeL3Set caller in the tree.
	PipeRWFlushAt("l3set", state);

	const unsigned idx = (unsigned)state;
	const bool indexed = idx < (unsigned)PIPE_L3_SLOTS;

	// Fast path: this state was already proved to hold `value` at the
	// current epoch and nothing raw-written since. Cheap - no driver call.
	// The raw pin itself is kept: it is the one write the flush can never
	// repair, so it also repairs a writer that violated the doctrine. No
	// bump: the device is put back on the value the epoch proof already
	// covers, so every proof recorded at this epoch stays valid.
	if(indexed && s_l3Shadow[idx].valid &&
	   s_l3Shadow[idx].epoch == s_pipeRawEpoch &&
	   s_l3Shadow[idx].value == value){
		dev->SetRenderState(state, value);
		StateBlockNoteL3(state, false);	// value unchanged
		return;
	}

	// Slow path: ONE readback. The device is the authority - the RW caches
	// may claim the target is already there while a raw writer moved the
	// device away from it, and the applied[]-gated flush can never repair
	// that. Re-issue only on a real mismatch.
	DWORD live = 0;
	if(dev->GetRenderState(state, &live) == D3D_OK && live == value){
		// The device already holds `value`. The block key only moves when
		// the shadow did not know that yet.
		const bool moved = !indexed || !s_l3Shadow[idx].valid ||
		                   s_l3Shadow[idx].value != value;
		if(indexed){
			s_l3Shadow[idx].value = value;
			s_l3Shadow[idx].epoch = s_pipeRawEpoch;
			s_l3Shadow[idx].valid = true;
		}
		StateBlockNoteL3(state, moved);
		return;
	}

	// Mismatch (or a failed readback - writing is always safe): the
	// re-issue is unconditional here, whatever L1/L2 claim.
	dev->SetRenderState(state, value);
	pipeRawEpochBump();
	if(indexed){
		s_l3Shadow[idx].value = value;
		s_l3Shadow[idx].epoch = s_pipeRawEpoch;	// after the bump
		s_l3Shadow[idx].valid = true;
	}
	StateBlockNoteL3(state, true);	// real device write
	// Bounded drift receipt: the device was NOT at `value` despite what the
	// caches hold - the raw-writer divergence this pin exists to repair.
	if(dbglog_throttle("pipestate_l3drift"))
		dbglog("[PipeState] L3 drift: state=%u want=0x%X live=0x%X epoch=%u",
		       (unsigned)state, (unsigned)value, (unsigned)live, s_pipeRawEpoch);
}

// ---------------------------------------------------------------------------
// D3D <-> rw twin map - ONE table for every state that has an rw twin.
//
// pipeDeviceStateSet's L1 leg, the cull guard and pipeApplyWorldBaseline all
// read it, so a mapping can only be changed in one place. statecontract.cpp
// still carries its own copy (scRwTwinValue, :480-516) on top of its kScL1
// column table; it can call pipeRwTwinValue() once skygfx.h declares it.
// ---------------------------------------------------------------------------

// Cull domain map, rw {NA=0, NONE=1, BACK=2, FRONT=3} vs D3D
// {NONE=1, CW=2, CCW=3}. Back faces are clockwise on screen (RW User Guide
// 7.2.4: visible = anti-clockwise), so rw BACK lands on D3DCULL_CW and rw
// FRONT on D3DCULL_CCW. Index-identical for 1..3 - spelled out anyway,
// because the direction is exactly what a hand-written copy gets backwards.
struct PipeCullPair {
	RwUInt32 rw;
	DWORD    d3d;
};
static const PipeCullPair s_cullMap[] = {
	{ (RwUInt32)rwCULLMODECULLNONE,  (DWORD)D3DCULL_NONE },
	{ (RwUInt32)rwCULLMODECULLBACK,  (DWORD)D3DCULL_CW   },
	{ (RwUInt32)rwCULLMODECULLFRONT, (DWORD)D3DCULL_CCW  },
};
static const int s_cullMapCount = (int)(sizeof(s_cullMap)/sizeof(s_cullMap[0]));

// D3D cull -> rw cull. Only 1..3 are ever pushed; anything else is BACK.
static RwUInt32
pipeCullToRw(DWORD d3d)
{
	for(int i = 0; i < s_cullMapCount; i++)
		if(s_cullMap[i].d3d == d3d)
			return s_cullMap[i].rw;
	return (RwUInt32)rwCULLMODECULLBACK;
}

// rw cull -> D3D cull: the same table read backwards.
static DWORD
pipeCullToD3D(RwUInt32 rw)
{
	for(int i = 0; i < s_cullMapCount; i++)
		if(s_cullMap[i].rw == rw)
			return s_cullMap[i].d3d;
	return (DWORD)D3DCULL_CW;
}

// Clamp a cull value to the two canonical ones: only NONE survives, BACK is
// the world default and the safe restore for FRONT / garbage.
static RwUInt32
pipeCullCanonical(RwUInt32 rwCull)
{
	return rwCull == rwCULLMODECULLNONE ? (RwUInt32)rwCULLMODECULLNONE
	                                   : (RwUInt32)rwCULLMODECULLBACK;
}

// How a twin's value is normalised into the rw domain.
enum PipeRwTwinKind {
	PIPE_TWIN_BOOL,      // rw TRUE/FALSE
	PIPE_TWIN_BLEND,     // rwBlend 1..11 == D3DBLEND 1..11
	PIPE_TWIN_ALPHAFUNC, // rw func 1..8 == D3DCMPFUNC 1..8 (identity)
	PIPE_TWIN_CULL,      // s_cullMap
	PIPE_TWIN_IDENTITY   // value passes through unchanged
};

struct PipeRwTwin {
	D3DRENDERSTATETYPE d3d;
	RwRenderState      rw;
	PipeRwTwinKind     kind;
};

// Exactly the states pipeDeviceStateSet has always mirrored. States with no
// rw representation (BLENDOP, ALPHATESTENABLE, ZFUNC, LIGHTING, ...) are
// deliberately absent: their only layers are L2 + L3.
static const PipeRwTwin s_rwTwins[] = {
	{ D3DRS_ALPHABLENDENABLE, rwRENDERSTATEVERTEXALPHAENABLE,    PIPE_TWIN_BOOL      },
	{ D3DRS_SRCBLEND,         rwRENDERSTATESRCBLEND,             PIPE_TWIN_BLEND     },
	{ D3DRS_DESTBLEND,        rwRENDERSTATEDESTBLEND,            PIPE_TWIN_BLEND     },
	{ D3DRS_ZWRITEENABLE,     rwRENDERSTATEZWRITEENABLE,         PIPE_TWIN_BOOL      },
	{ D3DRS_ZENABLE,          rwRENDERSTATEZTESTENABLE,          PIPE_TWIN_BOOL      },
	{ D3DRS_CULLMODE,         rwRENDERSTATECULLMODE,             PIPE_TWIN_CULL      },
	{ D3DRS_FOGENABLE,        rwRENDERSTATEFOGENABLE,            PIPE_TWIN_BOOL      },
	{ D3DRS_STENCILENABLE,    rwRENDERSTATESTENCILENABLE,        PIPE_TWIN_BOOL      },
	{ D3DRS_ALPHAREF,         rwRENDERSTATEALPHATESTFUNCTIONREF, PIPE_TWIN_IDENTITY  },
	{ D3DRS_ALPHAFUNC,        rwRENDERSTATEALPHATESTFUNCTION,    PIPE_TWIN_ALPHAFUNC },
};
static const int s_rwTwinCount = (int)(sizeof(s_rwTwins)/sizeof(s_rwTwins[0]));

// Look `d3d` up in s_rwTwins and normalise `value` into the rw domain.
// Returns false when the state has no twin or the value is outside the rw
// domain (raw-only D3DBLEND extras, D3DCMPFUNC outside 1..8): the rw cache
// has no representation then, so L2/L3 carry the value verbatim.
bool
pipeRwTwinValue(D3DRENDERSTATETYPE d3d, DWORD value,
	RwRenderState *rwState, RwUInt32 *rwValue)
{
	if(!rwState || !rwValue)
		return false;
	for(int i = 0; i < s_rwTwinCount; i++){
		if(s_rwTwins[i].d3d != d3d)
			continue;
		RwUInt32 v = (RwUInt32)value;
		switch(s_rwTwins[i].kind){
		case PIPE_TWIN_BOOL:
			v = value ? TRUE : FALSE;
			break;
		case PIPE_TWIN_BLEND:
			if(value < 1 || value > 11)
				return false;
			break;
		case PIPE_TWIN_ALPHAFUNC:
			if(value < 1 || value > 8)
				return false;
			break;
		case PIPE_TWIN_CULL:
			v = pipeCullToRw(value);
			break;
		case PIPE_TWIN_IDENTITY:
			break;
		}
		*rwState = s_rwTwins[i].rw;
		*rwValue = v;
		return true;
	}
	return false;
}

// ============================================================
// pipeDeviceStateSet — cache-coherent device write (N1 master-fault
// kill, 2026-11-08). THE single chokepoint every foreign raw
// dev->SetRenderState(...) in the effects/postfx/sprite phase must
// route through, so a phase write can never leave the three layers
// disagreeing:
//   L1 rw cache        (RwRenderStateSet  — the rw twin, if one exists)
//   L2 RW driver cache (RwD3D9SetRenderState — pending[], flushed
//                       pre-draw, applied[]-gated)
//   L3 raw device      (d3d9device->SetRenderState — unconditional)
//
// Why: a raw L3-only write moves the device while L1/L2 keep their old
// values. The pre-draw flush is applied[]-gated, so it value-compares
// pending[] against a cache that already holds the world baseline and
// skips the device write — the wrong device value survives the whole
// scene (the [zfix2] scene_start DIVERGE signature: ALPHABLEND=1,
// ZWRITE=0, ZTEST=0, ZFUNC=ALWAYS while both caches claim the world
// values). Routing every write through all three layers keeps them
// coherent on every transition, so "wrong value" (which the existing
// pipeEnterAlphaMode / pipeEnforceDepthContract canonicalise at the
// next pipe entry) can never become "layers disagree" (which those
// repairs cannot catch because the flush skips).
//
// No park-and-set is needed here (unlike pipeRwParkSet/pipeL2ParkSet):
// the unconditional L3 pin below is what re-syncs the device, so the
// cache legs only need to be TOLD the truth, not transitioned. A
// cache-hit skip on L1/L2 is therefore harmless (that layer already
// agrees), not the divergence the park idiom guards against.
//
// States with no rw twin (BLENDOP, ALPHATESTENABLE, ZFUNC, LIGHTING,
// SPECULARENABLE, ...) skip the L1 leg and go L2+L3. Blend/compare
// values outside the rw domain (raw-only D3DBLEND extras like
// BLENDFACTOR=14; D3DCMPFUNC outside 1..8) also skip L1 — the rw cache
// has no representation, so the value is restored L2/L3 verbatim.
// ============================================================
void
pipeDeviceStateSet(D3DRENDERSTATETYPE state, DWORD value)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	// Anisotropic filtering (anisoLevel): idempotent device-vtable arm —
	// one pointer compare once hooked (see the AnisoFilter block at the
	// bottom of this file). Runs here because this is the mod's single
	// render-state chokepoint and therefore ticks every rendered frame
	// with a live device.
	AnisoFilter_Arm();

	// Redundant-state filter (StateBlockKey above): when this block is
	// already applied and the L3 shadow still proves every tracked value
	// live, the raw pin below would rewrite what the device already holds.
	// L1/L2 still run - they are cheap and keep the driver cache coherent -
	// only the device write is skipped.
	const bool blockLive = StateBlockConsult(state, value);

	// L1 leg: map the D3D state to its rw twin and normalize the value
	// into the rw domain (s_rwTwins is the ONE table). No twin or an
	// out-of-domain value skips the leg: the rw cache has no
	// representation, so L2/L3 carry the value verbatim.
	RwRenderState rwState = (RwRenderState)0;
	RwUInt32      rwValue = 0;
	const bool alphaTwin = pipeRwTwinValue(state, value, &rwState, &rwValue);
	// ---- the two exe-side effects of a VERTEXALPHAENABLE L1 write ----
	// (0x7FE0A0, capstone; both fire only on a real L1 cache TRANSITION
	// and only while the stage-0 alpha latch [0xC9A4EC] is 0):
	//   (a) queue suppression: under the latch the L1 cache moves but
	//       the desired[]/dirty-list push is suppressed - the L2 write
	//       below is then the ONLY layer carrying the value, and it must
	//       keep doing so, or the exe's later RwRenderStateSet of the
	//       same value early-outs on the cache hit and the queue never
	//       happens at all (device stuck, L1 "coherent" with a lie);
	//   (b) alpha-test coupling: the handler ALSO rewrites and queues
	//       desired[D3DRS_ALPHATESTENABLE] (disable queues 0, enable
	//       queues the cached-func flag). This call owns only
	//       ALPHABLENDENABLE - pipeEnterAlphaMode owns the alpha-test
	//       block - so desired[ALPHATESTENABLE] is snapshotted around
	//       the L1 write and put back when (b) moved it: net L2 state
	//       identical to entry, the cache transition untouched.
	const bool alphaCoupled = alphaTwin && rwState == rwRENDERSTATEVERTEXALPHAENABLE;
	RwUInt32 atBefore = 0xFFFFFFFFu;
	DWORD    alphaLatch = 0;
	if(alphaCoupled){
		alphaLatch = PipeRWReadAlphaLatch();
		RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &atBefore);
	}
	if(alphaTwin)
		RwRenderStateSet(rwState, (void*)rwValue);
	if(atBefore != 0xFFFFFFFFu){
		RwUInt32 atAfter = 0xFFFFFFFFu;
		RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &atAfter);
		if(atAfter != atBefore){
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, atBefore);
			if(PipeRWReceipt())
				dbglog("[PipeRW] site=devset atcoupling: state=%u before=0x%X after=0x%X restored",
				       (unsigned)D3DRS_ALPHATESTENABLE,
				       (unsigned)atBefore, (unsigned)atAfter);
		}
	}

	// L2 RW driver cache (pending[] = value; committed by the next
	// pre-draw flush, which can only push value over value here).
	RwD3D9SetRenderState((RwUInt32)state, value);

	// Latch receipt: prove the L2 leg above carried the value the
	// suppressed L1 queue could not (desired[] read back after L2).
	if(alphaCoupled && alphaLatch != 0 && PipeRWReceipt()){
		RwUInt32 vbAfter = 0xFFFFFFFFu;
		RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &vbAfter);
		dbglog("[PipeRW] site=devset latch=%u: L1 queue suppressed, L2 carried desired27=0x%X want=0x%X",
		       (unsigned)alphaLatch, (unsigned)vbAfter, (unsigned)value);
	}

	// L3 raw device - the layer the flush can never repair. pipeL3Set
	// read-backs the live device on its slow path and re-issues the write
	// when the device differs, even though L1/L2 now both hold `value`:
	// that is the [FlushDraw3L] case (caches agree, device drifted).
	// The block filter proved this value live at the current epoch, so the
	// pin has nothing to repair and is dropped for this call.
	if(!blockLive)
		pipeL3Set(state, value);
}

// ============================================================
// Cull-mode guard for pipe render callbacks.
//
// THREE layers must agree or back-face culling goes wrong:
//   (1) the rw cache RwRenderStateSet/Get read+write,
//   (2) the D3D9 driver cache behind RwD3D9SetRenderState
//       (gta_sa 0x7FC2D0: pending[state] + dirty list; flushed by
//       _rwD3D9RenderStateFlushCache 0x7FC200 before every draw and
//       ONLY when its applied[] shadow differs from pending[]),
//   (3) the raw IDirect3DDevice9 state.
// Layers (1) and (2) both skip work when they already hold the
// requested value, so anything that moves only one layer — raw
// dev->SetRenderState in postfx Save/RestoreRawGeomStates, a direct
// RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE) that layer (1)
// never sees, or a D3D9 device reset restoring D3D's own default
// CULLMODE — leaves (3) desynced from (1)/(2) PERMANENTLY: every
// later RwRenderStateSet(rwCULLMODECULLBACK) is a double no-op
// (layer 1 already says BACK, layer 2 already says BACK) and the
// device keeps the stale value. Stuck at D3DCULL_NONE -> backfaces
// show (double-sided); stuck at the opposite winding -> front faces
// culled. That is the "cull reversed on PBR vehicles/buildings"
// report: the pipes only ever touched layer (1).
//
// Fix: pipeForceCullMode() parks layer (1) on the other canonical
// value first (guarantees a real cache transition even when the
// cache already holds the target), re-requests the target through
// the rw layer, reads layer (2) back for the exact device-domain
// value RW itself will flush (s_cullMap is the only hand-written
// mapping, and this path does not depend on it), then writes that
// value to the raw device (layer 3). Device==cache on every
// enter/exit.
//
// 3-slot shadow: the last force records what it left on
// {rw, drv, dev}. A repeated identical force whose three layers
// still READ those values back is provably a no-op and returns
// before the park pair. Every slot is read live, never trusted from
// memory: a foreign writer that moved one layer - the exact drift
// this guard exists for - fails the compare and takes the slow path.
//
// Saved-value contract unchanged: RwRenderStateGet can fail leaving
// the out-param untouched (garbage), so saved stays pre-seeded and
// is clamped to NONE/BACK only (pipeCullCanonical) — a foreign/garbage
// value can never leak out of a pipe callback. Enter re-asserts the
// ENTRY value (NONE survives: it is the game's per-entity decision for
// DISABLE_BACKFACE_CULLING models, see pipeEnterCullMode; anything
// else is canonicalised to CULLBACK).
// ============================================================

// What the last pipeForceCullMode left on each layer.
struct PipeCullShadow {
	RwUInt32 rw;	// L1
	RwUInt32 drv;	// L2, device domain
	DWORD    dev;	// L3
	bool     valid;
};
static PipeCullShadow s_cullShadow = { 0, 0, 0, false };

void
pipeForceCullMode(RwUInt32 rwCull)
{
	// Defensive: only the two canonical values are ever pushed.
	rwCull = pipeCullCanonical(rwCull);

	// A recreated device drops every recorded proof before the fast path
	// below can consult the cull shadow.
	if(d3d9device)
		PipeStateSyncDevice(d3d9device);

	// 3-slot fast path (see above). Out-params are pre-seeded with
	// 0xFFFFFFFF: a failed Get leaves them untouched and no layer ever
	// holds that value, so a failed read can never fake a hit.
	if(d3d9device && s_cullShadow.valid && s_cullShadow.rw == rwCull){
		RwUInt32 rwNow  = 0xFFFFFFFFu;
		RwUInt32 drvNow = 0xFFFFFFFFu;
		DWORD    devNow = 0xFFFFFFFFu;
		RwRenderStateGet(rwRENDERSTATECULLMODE, &rwNow);
		RwD3D9GetRenderState(D3DRS_CULLMODE, &drvNow);
		d3d9device->GetRenderState(D3DRS_CULLMODE, &devNow);
		if(rwNow == s_cullShadow.rw && drvNow == s_cullShadow.drv &&
		   devNow == s_cullShadow.dev)
			return;
	}

	// (1) Force an rw-cache TRANSITION first: if layer (1) already
	// holds rwCull a plain RwRenderStateSet below would no-op and
	// could never repair layers (2)/(3). Park on the other value
	// (no draw can happen between the two sets, so the transient
	// never reaches the device), then request the real target.
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)
		(rwCull == rwCULLMODECULLBACK ? rwCULLMODECULLNONE : rwCULLMODECULLBACK));
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCull);

	// (2) Read the driver cache: exactly the device-domain value
	// _rwD3D9RenderStateFlushCache will push for D3DRS_CULLMODE.
	// Pre-seeded so a failed read still yields the canonical value.
	RwUInt32 dev = (RwUInt32)pipeCullToD3D(rwCull);
	RwD3D9GetRenderState(D3DRS_CULLMODE, &dev);

	// (3) Raw device write. The flush is applied[]-gated, so it can
	// never repair a device that drifted behind an unchanged cache —
	// this unconditional write is what actually re-syncs layer (3).
	if(d3d9device){
		pipeL3Set(D3DRS_CULLMODE, dev);
		// Record what this force left on all three layers. Only with a
		// live device: without one L3 was never written.
		s_cullShadow.rw  = rwCull;
		s_cullShadow.drv = dev;
		s_cullShadow.dev = dev;
		s_cullShadow.valid = true;
	}else{
		s_cullShadow.valid = false;
	}
}

RwUInt32
pipeEnterCullMode(void)
{
	// Pre-seeded so a failed Get leaves a known-good value.
	RwUInt32 saved = (RwUInt32)rwCULLMODECULLBACK;
	RwRenderStateGet(rwRENDERSTATECULLMODE, &saved);

	// Allow only NONE or BACK to survive (never FRONT / garbage:
	// restoring BACK is always safe for world geometry).
	saved = pipeCullCanonical(saved);

	// CULLNONE is a per-ENTITY DECISION, not a leak: CRenderer::
	// RenderOneNonRoad (gta-reversed Renderer.cpp:143-145) explicitly sets
	// it for every model flagged DISABLE_BACKFACE_CULLING (IDE 0x200000 -
	// 1300+ map objects: telwire_01_LAe2, des_powercable_*, snpedtee*,
	// fences, wire/alpha meshes) right before the atomic renders, and
	// restores CULLBACK after it. Forcing CULLBACK here (the old
	// enter-always-forces contract) culled the back half of that
	// deliberately double-sided geometry for the whole callback - thin
	// wire quads vanish depending on view side. Honouring the entry value
	// keeps the repair the enter exists for (FRONT / garbage -> BACK) and
	// still hands the value back at exit (pipeExitCullMode).
	// Only the entity's own NONE survives; everything else is canonicalised
	// to BACK, which is also the safe default when a previous pass leaked
	// NONE (double-sided is a perf cost, never a visual break).
	pipeForceCullMode(saved);
	return saved;
}

void
pipeExitCullMode(RwUInt32 saved)
{
	// Defensive re-clamp in case a caller passes something else.
	pipeForceCullMode(pipeCullCanonical(saved));
}

// ============================================================
// Alpha/blend-mode guard — see skygfx.h for the contract.
//
// The building callbacks set only rwRENDERSTATEVERTEXALPHAENABLE
// per mesh and round-trip their other D3D states through the rw
// cache (buildingPipe_saveRenderState). But RwRenderStateGet/Set
// only ever see values that went through RwRenderStateSet — foreign
// raw RwD3D9SetRenderState(D3DRS_*) writes bypass that cache
// entirely:
//   - postfx.cpp:814     D3DRS_BLENDOP = REVSUBTRACT (no rw state
//                        exists for BLENDOP — unfixable rw-side)
//   - postfx.cpp:800+    D3DRS_ALPHATESTENABLE = FALSE (~a dozen
//                        sites; restore balance unverified)
//   - chars.cpp:445-447  SRCBLEND = BLENDFACTOR / DESTBLEND = ONE
//                        (SSS blend-back; rw-set restore of these
//                        no-ops against an unchanged cache)
// so the cache happily reports "canonical" while the device still
// holds the leftover — washed-out/wrongly translucent geometry when
// blend factors disagree, solid-black cutouts when the alpha test
// is off at the device. This pair forces parity at pipe entry and
// closes it at exit, mirroring pipeEnterCullMode's deterministic-
// entry style.
// ============================================================

// RwBlendFunction matches D3DBLEND 1:1 for valid values
// (rwBLENDZERO=1 == D3DBLEND_ZERO=1 ... rwBLENDSRCALPHASAT=11);
// 0 is the RW "NA" placeholder and is not a valid D3D value.
static RwUInt32
pipeBlendToD3D(RwUInt32 rwBlend, RwUInt32 fallback)
{
	if(rwBlend == rwBLENDNABLEND || rwBlend > rwBLENDSRCALPHASAT)
		return fallback;
	return rwBlend;
}

// ---------------------------------------------------------------------------
// rw RwAlphaTestFunction  ->  D3D D3DCMPFUNC   (RW-domain in, D3D-domain out)
//
// VERIFIED against both headers this project compiles against:
//   external/d3d9/rwplcore.h:5426-5446  enum RwAlphaTestFunction:
//       0 = NA, 1 = NEVER, 2 = LESS, 3 = EQUAL, 4 = LESSEQUAL,
//       5 = GREATER, 6 = NOTEQUAL, 7 = GREATEREQUAL, 8 = ALWAYS
//   DirectX SDK d3d9types.h:263-273     typedef enum _D3DCMPFUNC:
//       1 = NEVER, 2 = LESS, 3 = EQUAL, 4 = LESSEQUAL, 5 = GREATER,
//       6 = NOTEQUAL, 7 = GREATEREQUAL, 8 = ALWAYS
// The two enums are index-for-index IDENTICAL for 1..8 — RW picked its
// ordering to match D3D exactly, the same trick its RwBlendFunction uses
// (see pipeBlendToD3D). So the mapping really is the identity there, and
// any hand-written "correction" that permutes 4..7 (e.g. rw GREATER(5) ->
// D3D LESSEQUAL(4)) would INVERT the test: with the ref==0->1 bump,
// D3D LESS/LESSEQUAL accepts alpha==0, i.e. it draws precisely the
// transparent texels this pipeline exists to discard — the solid-black
// cutout pools. The ONLY non-identity entry is rw 0 = "NA", which has no
// D3D counterpart (D3DRS_ALPHAFUNC must hold 1..8).
//
// The table is spelled out rather than `return rwFunc` for that reason: it
// is the single auditable conversion point every raw D3DRS_ALPHAFUNC writer
// must go through, and it pins the NA fallback to D3DCMP_GREATEREQUAL —
// paired with the ref==0->1 bump that becomes GREATEREQUAL@1, which rejects
// alpha==0. D3DCMP_ALWAYS would reproduce the original accept-everything
// bug; D3DCMP_NEVER would hide the geometry entirely.
//
// Callers pass the value they read from the RW cache (RwRenderStateGet).
// Do NOT feed this a raw D3DCMP_*: those equal the rw value for 1..8 only by
// coincidence of the table above — normalize at the source instead.
// ---------------------------------------------------------------------------
static const RwUInt32 s_alphaFuncLut[9] = {
	/* 0 rw NA            */ (RwUInt32)D3DCMP_GREATEREQUAL,
	/* 1 rw NEVER         */ (RwUInt32)D3DCMP_NEVER,
	/* 2 rw LESS          */ (RwUInt32)D3DCMP_LESS,
	/* 3 rw EQUAL         */ (RwUInt32)D3DCMP_EQUAL,
	/* 4 rw LESSEQUAL     */ (RwUInt32)D3DCMP_LESSEQUAL,
	/* 5 rw GREATER       */ (RwUInt32)D3DCMP_GREATER,
	/* 6 rw NOTEQUAL      */ (RwUInt32)D3DCMP_NOTEQUAL,
	/* 7 rw GREATEREQUAL  */ (RwUInt32)D3DCMP_GREATEREQUAL,
	/* 8 rw ALWAYS        */ (RwUInt32)D3DCMP_ALWAYS,
};

RwUInt32
pipeAlphaFuncToD3D(RwUInt32 rwFunc)
{
	// Index 0 is the NA slot; rwFunc > 8 is garbage and lands on it too.
	if(rwFunc > rwALPHATESTFUNCTIONALWAYS)
		return s_alphaFuncLut[0];
	return s_alphaFuncLut[rwFunc];
}

// Canonical check for the raw-only half of the alpha block on the RW
// driver cache (layer 2). These states have no rw render state, so the rw
// tuple a pin records cannot see an L2-only writer - setMoonAlphaBlendStates
// (main.cpp) leaves DESTBLENDALPHA=ZERO in L2 - and such a writer does not
// bump the raw epoch either. Both alpha fast paths therefore validate this
// block explicitly before skipping their repair. L2 is the right layer:
// the applied[]-gated flush pushes any difference from it to the device.
// Canonical raw-only alpha block: the values pipeEnterAlphaMode pins into the
// RW driver cache (and, for `pin` entries, the raw device). ONE definition:
// the enter pin reads this table, snapshots what L2 actually holds afterwards
// (s_alphaPin.raw) and the enter fast path validates against that snapshot;
// pipeAlphaRawBlockClean() (exported for buildingPipe.cpp's own pin) keeps
// validating against the table itself. BLENDOP / ALPHATESTENABLE are `pin=false`
// because the entry sequence writes them next to the test func/ref repair they
// belong to; they are still validated here and handed back at exit.
struct PipeAlphaCanonical {
	D3DRENDERSTATETYPE id;
	RwUInt32           want;
	bool               pin;
};
static const PipeAlphaCanonical s_alphaCanonical[] = {
	{ D3DRS_BLENDOP,                 (RwUInt32)D3DBLENDOP_ADD,           false },
	{ D3DRS_ALPHATESTENABLE,          (RwUInt32)TRUE,                    false },
	{ D3DRS_SEPARATEALPHABLENDENABLE, (RwUInt32)FALSE,                   true  },
	{ D3DRS_SRCBLENDALPHA,            (RwUInt32)D3DBLEND_SRCALPHA,        true  },
	{ D3DRS_DESTBLENDALPHA,           (RwUInt32)D3DBLEND_INVSRCALPHA,     true  },
	{ D3DRS_BLENDOPALPHA,             (RwUInt32)D3DBLENDOP_ADD,           true  },
	{ D3DRS_COLORWRITEENABLE,         (RwUInt32)D3DCOLORWRITEENABLE_ALL,  true  },
};
static const int s_alphaCanonicalCount =
	(int)(sizeof(s_alphaCanonical)/sizeof(s_alphaCanonical[0]));

bool
pipeAlphaRawBlockClean(void)
{
	for(int i = 0; i < s_alphaCanonicalCount; i++){
		RwUInt32 v = s_alphaCanonical[i].want;
		RwD3D9GetRenderState(s_alphaCanonical[i].id, &v);
		if(v != s_alphaCanonical[i].want)
			return false;
	}
	return true;
}

// ============================================================
// Alpha-block extras live in PipeAlphaState (skygfx.h)
// ============================================================
// BLENDOP and ALPHATESTENABLE have no rw render state, so only the device
// can carry them. They are snapshotted at enter into the returned
// PipeAlphaState and handed back at exit (ALPHATESTENABLE canonicalised
// TRUE). The struct is passed by value, so nesting needs no shared stack.

// Last full canonical alpha pin (pipeEnterAlphaMode). The fast path
// re-enters only when the raw-write epoch is unchanged (no un-mirrored
// device write since the pin), the five rw-cache values still hold
// exactly what the pin left there, AND the L2 raw-only block still
// holds the pin's recorded snapshot. Under those conditions every
// repair write in pipeEnterAlphaMode would rewrite the value already
// present, so skipping it is byte-identical by construction. The
// three-layer shadow is {rw tuple, raw[] (drv), epoch (dev)}: L3 is
// proven by the epoch because every write that moves it bumps, and a
// device readback per atomic would cost more than the repair it
// guards. `valid` stays false until the first repair completes.
struct PipeAlphaPin {
	unsigned epoch;		// L3 proof
	RwUInt32 vtxAlpha;	// L1 tuple the pin left
	RwUInt32 srcBlend;
	RwUInt32 dstBlend;
	RwUInt32 alphaFunc;
	RwUInt32 alphaRef;
	RwUInt32 raw[sizeof(s_alphaCanonical)/sizeof(s_alphaCanonical[0])];
				// L2 raw-only block as the pin ACTUALLY left it
				// (read back, so literal writes outside the
				// table loop are covered too)
	bool     valid;
};
static PipeAlphaPin s_alphaPin = {};

// A raw write that wraps the 32-bit epoch would let a stale shadow slot,
// block entry or pin epoch collide with the new counter value. Clear every
// epoch-keyed proof and re-base at 1 so no pre-wrap epoch is reused.
static void
PipeEpochWrapReset(void)
{
	for(int i = 0; i < PIPE_L3_SLOTS; i++)
		s_l3Shadow[i].valid = false;
	StateBlockInvalidate();
	s_alphaPin.valid = false;
	s_cullShadow.valid = false;
	s_pipeRawEpoch = 1;
	if(dbglog_throttle("statecoh_epochwrap"))
		dbglog("[StateCoh] raw epoch wrapped: all proofs cleared epoch=%u",
		       s_pipeRawEpoch);
}

// A recreated device object starts with every D3D state at its default, so
// nothing proved against the old device (L3 shadow slots, block cache, alpha
// pin epoch proof, cull shadow) holds. First adoption of a non-null device
// only records the pointer; every later change clears and bumps the epoch.
static void
PipeStateSyncDevice(IDirect3DDevice9 *dev)
{
	if(!dev || dev == s_stateDevice)
		return;
	if(s_stateDevice != NULL){
		for(int i = 0; i < PIPE_L3_SLOTS; i++)
			s_l3Shadow[i].valid = false;
		StateBlockInvalidate();
		s_alphaPin.valid = false;
		s_cullShadow.valid = false;
		pipeRawEpochBump();
		if(dbglog_throttle("statecoh_devswap"))
			dbglog("[StateCoh] device changed %p -> %p: proofs cleared epoch=%u",
			       (void*)s_stateDevice, (void*)dev, s_pipeRawEpoch);
	}
	s_stateDevice = dev;
}

// The device still equals what the pin left there (no un-mirrored raw write).
static bool
PipeAlphaEpochUnchanged(void)
{
	return s_alphaPin.valid && s_alphaPin.epoch == pipeRawEpoch();
}

// The L2 raw-only block still holds exactly what the pin left there.
// 7 driver-cache array reads. Pre-seeded with 0xFFFFFFFF so a failed Get
// can never match a recorded value.
static bool
PipeAlphaPinRawHolds(void)
{
	for(int i = 0; i < s_alphaCanonicalCount; i++){
		RwUInt32 v = 0xFFFFFFFFu;
		RwD3D9GetRenderState(s_alphaCanonical[i].id, &v);
		if(v != s_alphaPin.raw[i])
			return false;
	}
	return true;
}

// The full fast-path predicate: epoch unchanged AND the rw tuple read at entry
// matches the pin AND the raw-only block still holds the pin's snapshot. Then
// every repair write in pipeEnterAlphaMode would rewrite the value already
// present.
static bool
PipeAlphaPinHolds(const PipeAlphaState &s)
{
	if(!d3d9device || !PipeAlphaEpochUnchanged())
		return false;
	return s_alphaPin.vtxAlpha == s.vtxAlpha &&
	       s_alphaPin.srcBlend == s.srcBlend &&
	       s_alphaPin.dstBlend == s.dstBlend &&
	       s_alphaPin.alphaFunc == s.alphaFunc &&
	       s_alphaPin.alphaRef == s.alphaRef &&
	       PipeAlphaPinRawHolds();
}

PipeAlphaState
pipeEnterAlphaMode(void)
{
	PipeAlphaState s;

	if(d3d9device)
		PipeStateSyncDevice(d3d9device);

	// Pre-seeded: a failed Get leaves the out-param untouched, so
	// garbage must never reach the device or a later restore.
	s.vtxAlpha  = FALSE;
	s.srcBlend  = rwBLENDSRCALPHA;
	s.dstBlend  = rwBLENDINVSRCALPHA;
	s.alphaFunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	s.alphaRef  = 0;
	s.blendOp         = D3DBLENDOP_ADD;
	s.alphaTestEnable = TRUE;
	// Pre-seeded too: the fast path below returns before the device
	// snapshot, and these are the canonical values the pin leaves there.
	s.sepAlphaBlend   = FALSE;
	s.colorWrite      = D3DCOLORWRITEENABLE_ALL;

	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s.vtxAlpha);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s.srcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s.dstBlend);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &s.alphaFunc);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &s.alphaRef);

	// Fast path (see s_alphaPin): the device has not been raw-written
	// behind the caches since the last full pin and the rw tuple is
	// unchanged, so the repair half below would be a pure no-op. The
	// struct is already pre-seeded with the canonical raw-only members
	// (ADD / TRUE / FALSE / ALL) that the pin left on the device, so
	// handing it back is exactly what the slow path would snapshot.
	if(PipeAlphaPinHolds(s))
		return s;

	// Device-side snapshot before repair. Feeds the throttled leak report
	// below (5 gets per atomic; cheap vs a draw) AND the BLENDOP/
	// ALPHATESTENABLE fields of the returned PipeAlphaState. Pre-seeded like
	// every other saved value: a failed Get must never hand BLENDOP=0
	// (invalid) or an alpha-test FALSE to the restore.
	RwUInt32 dSrc = 0, dDst = 0, dVtx = 0;
	RwUInt32 dOp = D3DBLENDOP_ADD, dTest = TRUE;
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &dSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &dDst);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &dVtx);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &dOp);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &dTest);
	// The RW D3D9 driver initialises every D3D pending slot to 0xFFFFFFFF
	// ("never applied") and BLENDOP has no rw render state that would ever
	// overwrite it on its own. That sentinel is not a valid D3DBLENDOP; carried
	// in PipeAlphaState it lands back on the device raw at exit (the
	// op=4294967295 samples in the [PipeAlpha] / [FxAlpha] drift lines).
	// Sanitize on the way IN so neither the restore nor a later read can see it.
	if(dOp < (RwUInt32)D3DBLENDOP_ADD || dOp > (RwUInt32)D3DBLENDOP_MAX)
		dOp = (RwUInt32)D3DBLENDOP_ADD;

	// Carry both to the matching exit in the returned struct (by value, so
	// nesting cannot corrupt an outer frame). ALPHATESTENABLE is recorded for
	// evidence only: the exit canonicalises it TRUE.
	s.blendOp         = dOp;
	s.alphaTestEnable = dTest;

	// ---- deterministic entry: rw-set (cache) + raw force (device) ----
	// RwRenderStateSet is a no-op when the cache already holds the
	// target — exactly what a foreign raw write leaves behind — so
	// every state is written through both layers.

	// Blend factors -> world-canonical pair (what TagRenderCB,
	// envmap corona restore and the plant renderer all assume).
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);

	// Blend op has NO rw render state — nobody can restore it
	// rw-side; postfx radiosity leaves REVSUBTRACT behind.
	RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);

	// Vertex-alpha baseline OFF: all four building callbacks set
	// rwRENDERSTATEVERTEXALPHAENABLE per mesh before drawing, so
	// this is only the cache/device alignment those per-mesh sets
	// need to actually reach the device (a stale device
	// ALPHABLENDENABLE=TRUE under an already-false cache is
	// invisible to RwRenderStateSet).
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);

	// Alpha test: keep the caller's rw func/ref semantics (grass
	// dual pass 2 legitimately runs LESS@zwriteThresholdGrass;
	// exterior renderer sets ref=140) but force the DEVICE back in
	// line with the rw cache — postfx raw-sets
	// D3DRS_ALPHATESTENABLE=FALSE in a dozen places — and repair
	// the degenerate ref==0 that CPlantMgr::Render restores
	// (PC_PlantsMgr.cpp:610) while envmap.cpp:280 only re-fixes it
	// outdoors (CGame__currArea==0): GREATEREQUAL@0 accepts every
	// texel, so an alpha-cutout drawn with blending off shows its
	// fully-transparent black texels — the solid-black potted
	//     plant. ref=1 rejects exactly those invisible texels and
	//     nothing a player can see.
	//
	// REF==0 -> 1 BUMP: KEPT. Re-evaluated 2026-09-30 once
	// pipeAlphaFuncToD3D was pinned to the real header values (the rw and
	// D3D enums are identical for 1..8, so the funcs below are the true
	// rw-domain comparison the device ends up running). alpha is 0..255:
	//   GREATEREQUAL(7): >=0 accepts EVERY texEL — the degenerate this bump
	//                    exists for; >=1 rejects alpha==0.  [REQUIRED]
	//   GREATER(5)     : >0 already rejects alpha==0. This is the fn the
	//                    game parks the cache at (every "[PipeAlpha] entry
	//                    resync" sample reports rw fn=5), so for the real
	//                    world path the bump is a no-op safety net that
	//                    additionally drops the invisible alpha==1 texel.
	//   NOTEQUAL(6)    : same shape as GREATER — no-op safety net.
	//   NEVER(1)/ALWAYS(8): ref does not affect the outcome.
	//   LESS/EQUAL/LESSEQUAL(2,3,4): ref=0 is degenerate as well, but no
	//                    ref value turns them into a correct cutout and
	//                    nothing in this codebase selects them for one —
	//                    the bump neither helps nor hurts them.
	// Net: required for GREATEREQUAL, harmless everywhere else; dropping it
	// would regress the solid-black-potted-plant fix above.
	// pipeForceAlphaBlock (buildingPipe.cpp:406) mirrors the same rule for
	// its standalone callers (CSkidmarks__Render) that have no enter here.
	RwUInt32 effRef = (s.alphaRef == 0) ? 1u : s.alphaRef;
	if(effRef != s.alphaRef)
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)effRef);
	RwD3D9SetRenderState(D3DRS_ALPHAREF, effRef);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(s.alphaFunc));
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

	// ---- raw-only members of the alpha block (see skygfx.h PipeAlphaState) ----
	// Already pre-seeded above, so a failed device Get still restores sane
	// values.
	if(d3d9device){
		DWORD v = s.sepAlphaBlend;
		d3d9device->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &v); s.sepAlphaBlend = v;
		v = s.colorWrite;
		d3d9device->GetRenderState(D3DRS_COLORWRITEENABLE, &v);         s.colorWrite    = v;
	}
	// Canonical on BOTH cache layers (same pattern as the states above), so the
	// restore at exit is a real cache transition instead of a double no-op.
	// Table-driven from s_alphaCanonical - the same definition the fast-path
	// check validates, so pin and check cannot drift apart.
	for(int i = 0; i < s_alphaCanonicalCount; i++){
		if(!s_alphaCanonical[i].pin)
			continue;
		RwD3D9SetRenderState(s_alphaCanonical[i].id, s_alphaCanonical[i].want);
		pipeL3Set(s_alphaCanonical[i].id, s_alphaCanonical[i].want);
	}

	// ---- raw pin of the other seven of the twelve alpha states ----
	// The five rw-twin states (ALPHABLENDENABLE/SRCBLEND/DESTBLEND/
	// ALPHAREF/ALPHAFUNC) and the two literal raw-only states (BLENDOP/
	// ALPHATESTENABLE) were pushed into L1/L2 above. L2 is authoritative
	// for what the next flush would send, so read it back and pin the
	// device with exactly that - the same readback-then-raw-write contract
	// buildingPipe's 12-state pin uses (buildingPipe.cpp:1256-1266).
	// Without this half a foreign raw value survives under an unchanged
	// cache: the pin proved the raw-only block only, while the five rw
	// twins - the states the fast-path tuple is read from L1 for - stayed
	// at whatever the device happened to hold.
	if(d3d9device){
		static const D3DRENDERSTATETYPE ids[7] = {
			D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND,
			D3DRS_ALPHAREF, D3DRS_ALPHAFUNC, D3DRS_BLENDOP,
			D3DRS_ALPHATESTENABLE,
		};
		const RwUInt32 fallback[7] = {
			(RwUInt32)FALSE,
			(RwUInt32)D3DBLEND_SRCALPHA,
			(RwUInt32)D3DBLEND_INVSRCALPHA,
			effRef,
			pipeAlphaFuncToD3D(s.alphaFunc),
			(RwUInt32)D3DBLENDOP_ADD,
			(RwUInt32)TRUE,
		};
		for(int i = 0; i < 7; i++){
			RwUInt32 want = fallback[i];
			RwD3D9GetRenderState(ids[i], &want);
			pipeL3Set(ids[i], want);
		}
	}

	// Record the completed pin: from here until the next raw-only write
	// the device and the rw cache hold exactly these values. Guarded on a
	// live device: without one the raw half did not run, so the pin would
	// describe a device state we never forced.
	if(d3d9device){
		s_alphaPin.epoch     = pipeRawEpoch();
		s_alphaPin.vtxAlpha  = FALSE;
		s_alphaPin.srcBlend  = rwBLENDSRCALPHA;
		s_alphaPin.dstBlend  = rwBLENDINVSRCALPHA;
		s_alphaPin.alphaFunc = s.alphaFunc;
		s_alphaPin.alphaRef  = effRef;
		// Snapshot the L2 raw-only block as it actually stands. Read
		// back instead of copying s_alphaCanonical: BLENDOP and
		// ALPHATESTENABLE are written by the literals above, outside
		// the table loop, so the table alone could not notice if those
		// ever drifted from what the pin really leaves behind.
		for(int i = 0; i < s_alphaCanonicalCount; i++){
			s_alphaPin.raw[i] = s_alphaCanonical[i].want;	// pre-seed
			RwD3D9GetRenderState(s_alphaCanonical[i].id, &s_alphaPin.raw[i]);
		}
		s_alphaPin.valid = true;
	}

	// Throttled evidence trail: only logs when the device was
	// actually out of line (or the ref=0 leak was live). The last two terms
	// cover the raw-only members (read straight from the device BEFORE the
	// force above) — they are the only signal those states ever give.
	if(dbglog_throttle("pipe_alpha") && (
	   dSrc != (RwUInt32)D3DBLEND_SRCALPHA ||
	   dDst != (RwUInt32)D3DBLEND_INVSRCALPHA ||
	   dVtx != 0u || dOp != (RwUInt32)D3DBLENDOP_ADD ||
	   dTest != 1u || s.alphaRef == 0 ||
	   s.sepAlphaBlend != (RwUInt32)FALSE ||
	   s.colorWrite != (RwUInt32)D3DCOLORWRITEENABLE_ALL))
		dbglog("[PipeAlpha] entry resync: dev src=%u dst=%u vtx=%u op=%u test=%u rw ref=%u fn=%u sepA=%u cwr=0x%X",
		       dSrc, dDst, dVtx, dOp, dTest, s.alphaRef, s.alphaFunc,
		       s.sepAlphaBlend, s.colorWrite);

	return s;
}

// Not carried by a header in this tree (same local-declaration idiom
// as mirrorPass.cpp:209). Commits the L2 pending[] writes above BEFORE
// the L3 pins below, so no later pre-draw flush can push a stale L2
// value over a pinned device state.
void _rwD3D9RenderStateFlushCache(void);

void
pipeExitAlphaMode(PipeAlphaState saved)
{
	if(d3d9device)
		PipeStateSyncDevice(d3d9device);

	// Repair-half gate: with the raw-write epoch unchanged since the last
	// full pin the device still holds exactly what L2 holds, so the
	// pending[] writes below are enough - the flush is applied[]-gated and
	// pushes every value that actually CHANGED, while an unchanged value is
	// already on the device. The unconditional raw writes only exist for the
	// drifted case (cache unchanged, device moved behind it), which is
	// exactly what a bumped epoch marks.
	// True = the epoch still proves the device holds the ENTER PIN values.
	// It does NOT prove the device holds the restored `saved` values: the
	// enter pin wrote the device raw (pipeL3Set) without updating RW's
	// applied[] shadow, so the applied[]-gated flush below skips any restore
	// whose value already equals applied[] and the device keeps the enter
	// pin (the [StateCoh] blend/src/dst signature: L1/L2 restored, device
	// still at the pin, next RwRenderStateSet no-ops against L1).
	const bool deviceAtPin = PipeAlphaEpochUnchanged();

	// rw-first (so nested/consumer Gets see the restore), then
	// raw-force: if the cache already reads `saved` the rw call
	// is a no-op — we may have raw-forced only the device away
	// from it, and the raw force is what closes that gap. This
	// is the restore direction cache-only save/restore cannot do.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)saved.vtxAlpha);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)saved.srcBlend);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)saved.dstBlend);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)saved.alphaFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)saved.alphaRef);

	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, saved.vtxAlpha ? TRUE : FALSE);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, pipeBlendToD3D(saved.srcBlend, D3DBLEND_SRCALPHA));
	RwD3D9SetRenderState(D3DRS_DESTBLEND, pipeBlendToD3D(saved.dstBlend, D3DBLEND_INVSRCALPHA));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, saved.alphaRef);   // faithful, incl. 0
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(saved.alphaFunc));

	// BLENDOP: hand back the entry value (sanitized at enter to a valid
	// D3DBLENDOP), carried in `saved` exactly like sepAlphaBlend/colorWrite.
	// It has no rw state at all, so both layers get the write.
	RwD3D9SetRenderState(D3DRS_BLENDOP, saved.blendOp);
	// ALPHATESTENABLE is NOT handed back literally. RW has no separate
	// enable: the alpha-test FUNCTION restored just above is the authority,
	// and D3D treats the enable as a no-op under D3DCMP_ALWAYS. A FALSE
	// entry value can therefore only be a raw-write leftover, and restoring
	// it would poison layer (2) for every later draw until the next pipe
	// force (observed: persistent test=0 in [PipeAlpha] and alpha-cutout
	// geometry - tree foliage, decals - drawing solid). TRUE is always
	// visually safe.
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	// L1/L2 restore -> ONE flush -> L3 pins (stateTxnEnd order): the flush
	// is applied[]-gated and commits pending[] together, so the pins below
	// are the LAST word on the device and no later pre-draw flush can
	// still hold a stale L2 entry for these states. The pending[] drain is
	// PROVEN below (raw desired[]/applied[] slots read after this flush and
	// before the first pin) - see the kExitRs block.
	PipeRWFlushAt("alphaexit", D3DRS_SRCBLEND);
	// Values the enter pin left on the device (L2 readback -> pipeL3Set raw).
	// Only meaningful while deviceAtPin is true.
	const DWORD pVtx  = (DWORD)FALSE;
	const DWORD pSrc  = (DWORD)D3DBLEND_SRCALPHA;
	const DWORD pDst  = (DWORD)D3DBLEND_INVSRCALPHA;
	const DWORD pRef  = (DWORD)s_alphaPin.alphaRef;
	const DWORD pFunc = (DWORD)pipeAlphaFuncToD3D(s_alphaPin.alphaFunc);
	const DWORD pOp   = (DWORD)D3DBLENDOP_ADD;
	if(d3d9device){
		// Raw pin is required when the epoch proof is gone (device may hold
		// anything) OR when a restored value differs from the value the
		// enter pin left on the device: the flush is applied[]-gated and
		// cannot repair a state whose restored value already equals
		// applied[] while the device still holds the raw enter pin.
		const bool pinAll   = !deviceAtPin;
		const DWORD dVtx    = saved.vtxAlpha ? TRUE : FALSE;
		const DWORD dSrc    = pipeBlendToD3D(saved.srcBlend, D3DBLEND_SRCALPHA);
		const DWORD dDst    = pipeBlendToD3D(saved.dstBlend, D3DBLEND_INVSRCALPHA);
		const DWORD dFunc   = pipeAlphaFuncToD3D(saved.alphaFunc);
		const bool diffVtx  = pinAll || dVtx != pVtx;
		const bool diffSrc  = pinAll || dSrc != pSrc;
		const bool diffDst  = pinAll || dDst != pDst;
		const bool diffRef  = pinAll || (DWORD)saved.alphaRef != pRef;
		const bool diffFunc = pinAll || dFunc != pFunc;
		const bool diffOp   = pinAll || (DWORD)saved.blendOp != pOp;

		// Pending-leg proof for the exit state set (RW 3.6 deferred model):
		// the raw slots desired[] at kPipeRsDesiredBase (0xC991D0, state*8)
		// and applied[] at kPipeRsAppliedBase (0xC98E88, state*4) are read
		// RIGHT AFTER the alphaexit flush and BEFORE the first L3 pin.
		//   drained  : desired[state] == applied[state] for every exit state
		//              - the applied[]-gated commit moved the device to the
		//              restore target, so the raw pin below is the LAST word
		//              and the next pre-draw flush cannot push over it.
		//   UNDRAINED: a readable pair still differs after the flush - the
		//              pending leg was not committed; re-commit once BEFORE
		//              the pins so a stale desired[] cannot overwrite them.
		// SEH-guarded read-only, same helpers as the StateBlock desired check.
		static const D3DRENDERSTATETYPE kExitRs[7] = {
			D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND,
			D3DRS_ALPHAREF, D3DRS_ALPHAFUNC, D3DRS_BLENDOP,
			D3DRS_ALPHATESTENABLE,
		};
		DWORD exDes[7], exApp[7];
		bool  exDok[7], exAok[7];
		bool  exAllOk = true, exDrained = true;
		for(int i = 0; i < 7; i++){
			exDok[i] = PipeStateDesiredRead(kExitRs[i], &exDes[i]);
			exAok[i] = PipeStateAppliedRead(kExitRs[i], &exApp[i]);
			if(!exDok[i] || !exAok[i])
				exAllOk = false;
			else if(exDes[i] != exApp[i])
				exDrained = false;
		}
		if(!exDrained){
			_rwD3D9RenderStateFlushCache();
			exAllOk = true;
			exDrained = true;
			for(int i = 0; i < 7; i++){
				exDok[i] = PipeStateDesiredRead(kExitRs[i], &exDes[i]);
				exAok[i] = PipeStateAppliedRead(kExitRs[i], &exApp[i]);
				if(!exDok[i] || !exAok[i]){
					exAllOk = false;
					exDrained = false;
				}else if(exDes[i] != exApp[i])
					exDrained = false;
			}
		}
		if(diffVtx)  pipeL3Set(D3DRS_ALPHABLENDENABLE, dVtx);
		if(diffSrc)  pipeL3Set(D3DRS_SRCBLEND, dSrc);
		if(diffDst)  pipeL3Set(D3DRS_DESTBLEND, dDst);
		if(diffRef)  pipeL3Set(D3DRS_ALPHAREF, saved.alphaRef);
		if(diffFunc) pipeL3Set(D3DRS_ALPHAFUNC, dFunc);
		if(diffOp)   pipeL3Set(D3DRS_BLENDOP, saved.blendOp);
		// ALPHATESTENABLE is canonicalised TRUE at both ends, so only the
		// lost epoch proof can make the device disagree.
		if(pinAll)   pipeL3Set(D3DRS_ALPHATESTENABLE, TRUE);
		// Receipt explains the restore leg instead of calling it drift:
		// `restore!=pin` is the normal hand-back direction whenever the
		// caller saved a value different from the canonical enter pin (e.g.
		// saved.vtxAlpha=TRUE vs pin FALSE, or saved ref 0 vs the effRef=1
		// pin). The post-flush desired[]/applied[] slots prove whether the
		// pending leg was drained (desired==applied==restore target); only
		// an UNDRAINED/unproven pair leaves the pin exposed, and the pins
		// above already run after the flush (second commit when needed).
		if(deviceAtPin && (diffVtx || diffSrc || diffDst || diffRef ||
		                   diffFunc || diffOp) &&
		   dbglog_throttle("statecoh_alphaexit")){
			static const char *kExitNm[7] = {
				"vtx", "src", "dst", "ref", "fn", "op", "test",
			};
			char desTxt[128], appTxt[128];
			int dl = 0, al = 0;
			desTxt[0] = appTxt[0] = 0;
			for(int i = 0; i < 7; i++){
				if(dl >= 0 && dl < (int)sizeof(desTxt) - 1)
					dl += snprintf(desTxt + dl, sizeof(desTxt) - (size_t)dl,
					               "%s%s=0x%X", i ? "," : "", kExitNm[i],
					               (unsigned)exDes[i]);
				if(al >= 0 && al < (int)sizeof(appTxt) - 1)
					al += snprintf(appTxt + al, sizeof(appTxt) - (size_t)al,
					               "%s%s=0x%X", i ? "," : "", kExitNm[i],
					               (unsigned)exApp[i]);
			}
			dbglog("[StateCoh] alpha-exit restore!=pin (expected restore dir; "
			       "post-flush pending=%s, raw pin = applied[]-gate insurance): "
			       "vtx=%u/%u src=%u/%u dst=%u/%u ref=%u/%u fn=%u/%u op=%u/%u "
			       "epoch=%u des[%s] app[%s]",
			       !exAllOk ? "unproven"
			                : (exDrained ? "drained" : "UNDRAINED"),
			       (unsigned)dVtx, (unsigned)pVtx,
			       (unsigned)dSrc, (unsigned)pSrc,
			       (unsigned)dDst, (unsigned)pDst,
			       (unsigned)saved.alphaRef, (unsigned)pRef,
			       (unsigned)dFunc, (unsigned)pFunc,
			       (unsigned)saved.blendOp, (unsigned)pOp,
			       s_pipeRawEpoch, desTxt, appTxt);
		}
		if(!deviceAtPin && dbglog_throttle("pipestate_alphaexit"))
			dbglog("[PipeState] alpha exit drifted pin: vtx=%u src=%u dst=%u ref=%u fn=%u op=%u epoch=%u",
			       (unsigned)dVtx, (unsigned)dSrc, (unsigned)dDst,
			       (unsigned)saved.alphaRef, (unsigned)dFunc,
			       (unsigned)saved.blendOp, s_pipeRawEpoch);
	}

	// Raw-only members: cache first (so a later raw read agrees), then raw —
	// the raw write is what closes the gap when the cache already held the
	// saved value (same argument as the block above: the enter pin left
	// FALSE/ALL on the device, so a restored non-canonical value needs the
	// pin even while the epoch is unchanged).
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, saved.sepAlphaBlend);
	RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE, saved.colorWrite);
	if(d3d9device && (!deviceAtPin ||
	   (DWORD)saved.sepAlphaBlend != (DWORD)FALSE ||
	   (DWORD)saved.colorWrite != (DWORD)D3DCOLORWRITEENABLE_ALL)){
		pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, saved.sepAlphaBlend);
		pipeL3Set(D3DRS_COLORWRITEENABLE, saved.colorWrite);
	}

	// The enter fast path assumes the raw-only block still holds the pin's
	// canonical values. Handing back anything else means the next enter must
	// run the full pin, so retire the pin here. (The rw-tuple half of the
	// condition is covered by the cache gets at the next enter.)
	if(saved.blendOp != (RwUInt32)D3DBLENDOP_ADD ||
	   saved.sepAlphaBlend != (RwUInt32)FALSE ||
	   saved.colorWrite != (RwUInt32)D3DCOLORWRITEENABLE_ALL)
		pipeRawEpochBump();
}

// ============================================================
// Shadow-pass stencil/depth state probe
// ============================================================
// The game's stencil-shadow passes own the stencil buffer. They run from the
// effects phase (0x53E0BE/C3/C8 -> 0x707F40 / 0x708300 / 0x70A960; see
// FX::GetFxQuality_stencil, main.cpp) and depend on a depth buffer whose
// state matches what the shadow volume was built for: the z-fail technique
// counts back faces that FAIL the depth test, so a wrong
// ZENABLE/ZFUNC/ZWRITEENABLE - or a wrong depth-stencil surface - silently
// clips the volume (the "shadow stops at the ground" artifact).
//
// Nothing in this codebase writes D3DRS_STENCIL*, the two-sided stencil
// states or D3DRS_ZFUNC (grep-verifiable), so the stencil block itself can
// only be the game's own. What our callbacks CAN hand over broken is the
// depth state and the DS binding. This probe logs the block from layer (2)
// (RW driver cache) and layer (3) (raw device) plus the layer-disagreement
// mask, so one live session separates:
//   * the pass's real stencil func/ref/ops (what the shadow is tracing),
//   * a depth state that disagrees between driver cache and device,
//   * an inherited block that is already broken before our code runs.
// Read-only; the throttle check runs before any Get.
void
pipeProbeShadowState(const char *tag)
{
	if(!d3d9device || !dbglog_throttle(tag))
		return;

	RwUInt32 drv[11] = {0};
	DWORD dev[11] = {0};
	static const D3DRENDERSTATETYPE ids[11] = {
		D3DRS_STENCILENABLE, D3DRS_STENCILFUNC, D3DRS_STENCILREF,
		D3DRS_STENCILMASK, D3DRS_STENCILWRITEMASK,
		D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS,
		D3DRS_ZENABLE, D3DRS_ZFUNC, D3DRS_ZWRITEENABLE,
	};
	for(int i = 0; i < 11; i++){
		RwD3D9GetRenderState(ids[i], &drv[i]);
		d3d9device->GetRenderState(ids[i], &dev[i]);
	}
	unsigned drift = 0;
	for(int i = 0; i < 11; i++)
		if((DWORD)drv[i] != dev[i])
			drift |= 1u << i;

	dbglog("[ShadowState] %s | dev stencil(en=%u func=%u ref=%u mask=0x%X wmask=0x%X fail=%u zfail=%u pass=%u) z(en=%u func=%u write=%u) | "
	       "drv stencil(en=%u func=%u ref=%u mask=0x%X wmask=0x%X fail=%u zfail=%u pass=%u) z(en=%u func=%u write=%u) drift=0x%03X",
	       tag,
	       (unsigned)dev[0], (unsigned)dev[1], (unsigned)dev[2], (unsigned)dev[3],
	       (unsigned)dev[4], (unsigned)dev[5], (unsigned)dev[6], (unsigned)dev[7],
	       (unsigned)dev[8], (unsigned)dev[9], (unsigned)dev[10],
	       (unsigned)drv[0], (unsigned)drv[1], (unsigned)drv[2], (unsigned)drv[3],
	       (unsigned)drv[4], (unsigned)drv[5], (unsigned)drv[6], (unsigned)drv[7],
	       (unsigned)drv[8], (unsigned)drv[9], (unsigned)drv[10],
	       drift);
}

// ============================================================
// pipeApplyWorldBaseline — canonical frame-boundary state.
//
// Runs ONCE per frame boundary (never per draw), so the whole world
// span starts from a known baseline on all three layers:
//   (1) rw cache (RwRenderStateSet),
//   (2) RW D3D9 driver cache (RwD3D9SetRenderState), committed by
//       _rwD3D9RenderStateFlushCache,
//   (3) raw IDirect3DDevice9::SetRenderState.
// Layers (1) and (2) skip work when they already hold the requested
// value, so a device that a foreign RAW write (or a Reset) moved
// away from the cache survives a plain cache set — the same
// cache-hit-skip mechanism pipeForceCullMode documents above. The
// park-and-set idiom therefore writes a guaranteed-DIFFERENT value
// first (no draw can happen between the two sets, so the transient
// never reaches the device), then the target, then the flush, then
// pins the device raw with the same target values.
//
// DELIBERATELY ABSENT: the alpha-test comparison function and its
// reference value. A global GREATEREQUAL@1 here can reintroduce cutout
// holes in passes that rely on the caller's own func/ref —
// pipeEnterAlphaMode owns that block. Alpha blending itself is only
// ever DISABLED by the baseline, never enabled.
// ============================================================
extern void _rwD3D9RenderStateFlushCache(void);

void
pipeApplyWorldBaseline(const char *tag)
{
	// Null-device safe: nothing to pin when the device is gone
	// (Reset teardown / failed init reach this through the same path).
	if(!d3d9device)
		return;
	PipeStateSyncDevice(d3d9device);

	// Frame boundary, first in the frame: drop the redundant-state cache.
	// A device Reset is a raw writer of every state and happens between
	// frames (Present); this baseline runs before the next frame's draws,
	// so no block cached before a Reset can survive into it. The L3 shadow
	// and the epoch proofs keyed on it (alpha pin) were equally stale, so
	// drop them too; the raw pins below then re-establish the L3 shadow at
	// the new (post-Reset) values through the verified slow path.
	StateBlockInvalidate();
	PipeL3ShadowInvalidate("world baseline");

	// Instrumentation (throttled): one receipt per interval, never
	// one line per call.
	if(dbglog_throttle("state_baseline"))
		dbglog("[Pipeline] pipeApplyWorldBaseline: %s", tag ? tag : "(none)");
	// One-shot unthrottled diagnostic: cull is pinned BACK below.
	if(dbglog_first("cull_baseline"))
		dbglog("[Cull] baseline BACK");

	// ---- (1) L1 rw cache: park-and-set ----
	// Blend pair: park on the opposite canonical value, then target.
	pipeRwParkSet(rwRENDERSTATESRCBLEND, rwBLENDINVSRCALPHA, rwBLENDSRCALPHA);
	pipeRwParkSet(rwRENDERSTATEDESTBLEND, rwBLENDSRCALPHA, rwBLENDINVSRCALPHA);
	// Depth block: park FALSE, then TRUE.
	pipeRwParkSet(rwRENDERSTATEZWRITEENABLE, FALSE, TRUE);
	pipeRwParkSet(rwRENDERSTATEZTESTENABLE, FALSE, TRUE);
	// Vertex alpha OFF. No park: parking on TRUE would request alpha
	// blending, which this baseline never enables.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	// Cull block: park FRONT, then BACK (SA world default).
	pipeRwParkSet(rwRENDERSTATECULLMODE, rwCULLMODECULLFRONT, rwCULLMODECULLBACK);

	// ---- (2) L2 RW driver cache: park-and-set, same targets ----
	pipeL2ParkSet(D3DRS_SRCBLEND, D3DBLEND_INVSRCALPHA, D3DBLEND_SRCALPHA);
	pipeL2ParkSet(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA);
	pipeL2ParkSet(D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT, D3DBLENDOP_ADD);
	pipeL2ParkSet(D3DRS_ZWRITEENABLE, FALSE, TRUE);
	pipeL2ParkSet(D3DRS_ZENABLE, D3DZB_FALSE, D3DZB_TRUE);
	pipeL2ParkSet(D3DRS_ZFUNC, D3DCMP_ALWAYS, D3DCMP_LESSEQUAL);
	// Separate alpha blend OFF (target only: the flush below commits
	// pending[] and layer (3) pins the device).
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
	pipeL2ParkSet(D3DRS_COLORWRITEENABLE, 0, 0xF);
	pipeL2ParkSet(D3DRS_ALPHATESTENABLE, FALSE, TRUE);
	// Alpha blending OFF: target only, never parked on TRUE.
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	// Cull: park FRONT, then BACK (SA world default), device domain
	// from the one s_cullMap (never a hand-copied pair).
	pipeL2ParkSet(D3DRS_CULLMODE, pipeCullToD3D(rwCULLMODECULLFRONT), pipeCullToD3D(rwCULLMODECULLBACK));

	// ---- (2) -> (3): commit pending[] while it holds our targets ----
	PipeRWFlushAt("baseline", D3DRS_SRCBLEND);

	// ---- (3) raw device: pin device == cache with the same targets ----
	pipeL3Set(D3DRS_ALPHABLENDENABLE, FALSE);
	pipeL3Set(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pipeL3Set(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pipeL3Set(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	pipeL3Set(D3DRS_ZWRITEENABLE, TRUE);
	pipeL3Set(D3DRS_ZENABLE, D3DZB_TRUE);
	pipeL3Set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	pipeL3Set(D3DRS_CULLMODE, pipeCullToD3D(rwCULLMODECULLBACK));
	pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
	pipeL3Set(D3DRS_COLORWRITEENABLE, 0xF);
	pipeL3Set(D3DRS_ALPHATESTENABLE, TRUE);
}

// ============================================================
// SKYGFX_QUALITY tier mirror (shaders/include/quality.hlsli).
//
// quality.hlsli owns the compile-time tier vocabulary and derives feature
// macros from it:
//     SKYGFX_QUALITY_LOW 0 / MEDIUM 1 / HIGH 2 (default) / ULTRA 3
//     SFX_CLUSTER_LIGHTS  (SKYGFX_QUALITY >= SKYGFX_QUALITY_HIGH)
// The CPU side never sees those macros (they are baked into the .cso), so
// this function reconstructs the same tier from the runtime knob.
//
// Mapping table (qualityPreset semantics from main.cpp readIniFile):
//
//   qualityPreset   meaning (main.cpp)         SKYGFX_QUALITY tier
//   -------------   ------------------------   ------------------
//   0               LOW     - PS2 classic      LOW    (0)
//   1               MEDIUM  - PC classic       MEDIUM (1)
//   2               HIGH    - Enhanced         HIGH   (2)
//   3               ULTRA   - Full PBR         ULTRA  (3)
//   absent / other  (no preset)                HIGH   (2)
//
// The absent-key default is HIGH, exactly the HLSL default
// (quality.hlsli: #define SKYGFX_QUALITY SKYGFX_QUALITY_HIGH). main.cpp's
// own runtime default for a modern INI is ULTRA (3); this mirror
// deliberately does not follow that - the shader half only has the
// compiled-in tier, and an unset key must map to the tier the HLSL build
// defaults to.
//
// qualityPreset is mirrored into the live Config field qualityPresetLive by
// readIniFile(), so a loaded config is the primary source. The INI read
// remains as the fallback for calls before a config exists (config == NULL);
// since that value cannot change at runtime the INI result is cached after
// the first successful read. Same ini-path idiom as forwardplus.cpp's
// FpReadDebugViewOnce.
// ============================================================
int
SkygfxQualityTier(void)
{
	// Live field first: it round-trips the resolved preset and can change at
	// runtime (menu / INI reload), so this path is deliberately NOT cached.
	if(config){
		int tier = 2;	// HIGH: out-of-range falls back here (documented mapping)
		switch(config->qualityPresetLive){
		case 0: tier = 0; break;	// LOW
		case 1: tier = 1; break;	// MEDIUM
		case 2: tier = 2; break;	// HIGH
		case 3: tier = 3; break;	// ULTRA
		default: break;
		}
		return tier;
	}

	static int s_cached = -1;
	if(s_cached >= 0)
		return s_cached;

	if(!dllModule)
		return 2;	// HIGH; not cached - a later call can still read the ini

	char iniPath[MAX_PATH];
	DWORD n = GetModuleFileNameA(dllModule, iniPath, MAX_PATH);
	if(n < 5 || n >= MAX_PATH)
		return 2;	// HIGH; not cached, same reason
	memcpy(iniPath + (n - 3), "ini", 3);	// skygfx.asi -> skygfx.ini

	const int preset = GetPrivateProfileIntA("SkyGfx", "qualityPreset", -1, iniPath);
	int tier = 2;	// HIGH: absent key (-1) or out-of-range falls back here
	switch(preset){
	case 0: tier = 0; break;	// LOW
	case 1: tier = 1; break;	// MEDIUM
	case 2: tier = 2; break;	// HIGH
	case 3: tier = 3; break;	// ULTRA
	default: break;
	}
	s_cached = tier;
	return s_cached;
}

// ============================================================
// Anisotropic filtering (INI key `anisoLevel`, 0..16, default 16)
// — device-wide SetSamplerState rewrite.
//
// PROBLEM: RW 3.6's texture pipeline only ever writes trilinear /
// bilinear filters: the deferred rwRENDERSTATETEXTUREFILTER flush
// (0x7FC2D0 pending[] -> 0x7FC200 commit) and RwD3D9SetTexture
// (0x7FDE70, pushes the raster's filter on every bind) both land on
// IDirect3DDevice9::SetSamplerState, and the game never sets
// D3DSAMP_MAXANISOTROPY — so a one-shot SetSamplerState at init (or
// at any single interception point) is stomped on the next texture
// bind / state flush.
//
// DESIGN: rewrite at the ONE device chokepoint every writer must go
// through — the SetSamplerState vtable slot (index 69; verified
// against the June-2010 d3d9.h method order, slot 16 = Reset
// cross-check, the same discipline as EnsureDeviceResetHook in
// postfx_reset.cpp):
//
//   * level > 0: any D3DTEXF_LINEAR min/mag/mip filter write is
//     upgraded to D3DTEXF_ANISOTROPIC and the stage's
//     D3DSAMP_MAXANISOTROPY is pinned to the effective level
//     (SkyAnisoLevel clamped to D3DCAPS9::MaxAnisotropy) just before
//     it. D3DTEXF_POINT / D3DTEXF_NONE pass through untouched, so
//     point-sampled passes (depth prepass, sun shadow, fp_upload
//     stage 5, IBL) keep their exact-texel semantics.
//   * level == 0 (off / legacyFaithful): a D3DTEXF_ANISOTROPIC
//     filter write is downgraded to D3DTEXF_LINEAR — nothing in RW
//     or this tree ever sets ANISOTROPIC deliberately, so this
//     restores stock sampling even over a stale save/restore
//     (depthPrepass keeps samp0 filters across its pass).
//   * a one-shot reconciliation on every effective-level change
//     converts the stages already holding the old mode (both
//     directions), so the ImGui slider applies on the next device
//     call instead of waiting for RW to rewrite that filter.
//
// Because the rewrite sits between EVERY writer and the device, RW's
// per-draw state resets cannot stomp it: they are rewritten on the
// way through. The mod's own GetSamplerState-based "force LINEAR"
// helpers (bld_material, vehicle_state) still observe ANISOTROPIC,
// re-set LINEAR, and get rewritten back — a stable exchange, not a
// ping-pong (no RW cache is involved on the device side).
//
// Arm: AnisoFilter_Arm() from pipeDeviceStateSet (every state write,
// every frame) — cheap idempotent early-out, re-arms on device
// re-creation. Caps-guarded (MaxAnisotropy >= 1) and byte-verified
// before patching; any refusal leaves stock filtering with one
// throttled receipt. Receipts: `[AF] level=... caps=...` at arm,
// `[AF] level a -> b` throttled on change.
// ============================================================
typedef HRESULT (STDMETHODCALLTYPE *AFSetSamplerStateFn)(IDirect3DDevice9*, UINT, D3DSAMPLERSTATETYPE, DWORD);
static AFSetSamplerStateFn s_origSetSamplerState = NULL;
static IDirect3DDevice9 *s_afHookedDev = NULL;
static IDirect3DDevice9 *s_afArmRefusedDev = NULL;	// per-device failure latch
static bool s_afCapsOk = false;
static DWORD s_afCapsMaxAniso = 0;
static int s_afLastLevel = -1;			// -1 = never reconciled
// Reentrancy guard: the reconcile/orig calls below go straight to the
// saved original (never through the hook), and D3D9 device calls in
// this game are render-thread-only, so a plain flag suffices.
static bool s_afInHook = false;

// Effective level: config (NULL/legacyFaithful/out-of-range -> 0 via
// SkyAnisoLevel) further clamped to what the device reported at arm.
static int
Aniso_EffectiveLevel(void)
{
	if(!s_afCapsOk)
		return 0;
	int lvl = SkyAnisoLevel(config);
	if(lvl < 1)
		return 0;
	if((DWORD)lvl > s_afCapsMaxAniso)
		lvl = (int)s_afCapsMaxAniso;
	return lvl;
}

// One-shot per level change: flip the stages already holding the old
// mode so the slider bites immediately. Deliberate POINT/NONE stages
// are never converted (only exact-ANISOTROPIC / exact-LINEAR values
// are rewritten, same rules as the detour below). 8 stages = the
// fixed-function maximum RW and this tree use (stages 0..7).
static void
Aniso_Reconcile(IDirect3DDevice9 *dev, int prev, int lvl)
{
	for(UINT s = 0; s < 8; s++){
		DWORD f = 0;
		if(FAILED(dev->GetSamplerState(s, D3DSAMP_MINFILTER, &f)))
			continue;	// stage not supported / invalid
		if(lvl < 1){
			// turning OFF: our ANISOTROPIC writes go back to LINEAR
			if(f == D3DTEXF_ANISOTROPIC)
				s_origSetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
			if(SUCCEEDED(dev->GetSamplerState(s, D3DSAMP_MAGFILTER, &f)) &&
			   f == D3DTEXF_ANISOTROPIC)
				s_origSetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			if(SUCCEEDED(dev->GetSamplerState(s, D3DSAMP_MIPFILTER, &f)) &&
			   f == D3DTEXF_ANISOTROPIC)
				s_origSetSamplerState(dev, s, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
		}else{
			// turning ON / level change: pin the new maxaniso, then
			// upgrade any LINEAR this stage currently holds
			s_origSetSamplerState(dev, s, D3DSAMP_MAXANISOTROPY, (DWORD)lvl);
			if(f == D3DTEXF_LINEAR)
				s_origSetSamplerState(dev, s, D3DSAMP_MINFILTER, D3DTEXF_ANISOTROPIC);
			if(SUCCEEDED(dev->GetSamplerState(s, D3DSAMP_MAGFILTER, &f)) &&
			   f == D3DTEXF_LINEAR)
				s_origSetSamplerState(dev, s, D3DSAMP_MAGFILTER, D3DTEXF_ANISOTROPIC);
			if(SUCCEEDED(dev->GetSamplerState(s, D3DSAMP_MIPFILTER, &f)) &&
			   f == D3DTEXF_LINEAR)
				s_origSetSamplerState(dev, s, D3DSAMP_MIPFILTER, D3DTEXF_ANISOTROPIC);
		}
	}
	if(dbglog_throttle("af_level"))
		dbglog("[AF] level %d -> %d (caps=%u)", prev, lvl, (unsigned)s_afCapsMaxAniso);
}

// The rewrite itself. Runs for EVERY SetSamplerState on the device —
// RW's deferred flush, RwD3D9SetTexture, mod passes, ImGui alike.
static HRESULT STDMETHODCALLTYPE
Aniso_SetSamplerState(IDirect3DDevice9 *dev, UINT stage, D3DSAMPLERSTATETYPE type, DWORD value)
{
	if(s_afInHook || !s_origSetSamplerState)
		return s_origSetSamplerState ? s_origSetSamplerState(dev, stage, type, value)
		                             : D3DERR_INVALIDCALL;
	s_afInHook = true;

	const int lvl = Aniso_EffectiveLevel();
	if(lvl != s_afLastLevel){
		const int prev = s_afLastLevel;
		s_afLastLevel = lvl;
		if(prev >= 0 && dev)
			Aniso_Reconcile(dev, prev, lvl);
	}

	if(type == D3DSAMP_MINFILTER || type == D3DSAMP_MAGFILTER ||
	   type == D3DSAMP_MIPFILTER){
		if(lvl > 0 && value == D3DTEXF_LINEAR){
			// maxaniso first: an aniso filter with a stale/absent level
			// degrades to bilinear, so pin it before the filter lands
			s_origSetSamplerState(dev, stage, D3DSAMP_MAXANISOTROPY, (DWORD)lvl);
			value = D3DTEXF_ANISOTROPIC;
		}else if(lvl < 1 && value == D3DTEXF_ANISOTROPIC){
			value = D3DTEXF_LINEAR;
		}
	}else if(type == D3DSAMP_MAXANISOTROPY && lvl > 0){
		value = (DWORD)lvl;	// our level stays authoritative
	}

	HRESULT hr = s_origSetSamplerState(dev, stage, type, value);
	s_afInHook = false;
	return hr;
}

// Idempotent arm; called from the top of pipeDeviceStateSet. Early-outs
// on one pointer compare once hooked. Mirrors EnsureDeviceResetHook
// (postfx_reset.cpp): SEH vtable read, executable-slot check,
// VirtualProtect slot swap, re-arm when the game hands back a new
// device object (possibly a fresh vtable).
void
AnisoFilter_Arm(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || dev == s_afHookedDev || dev == s_afArmRefusedDev)
		return;

	// Vtable check: slot 69 = SetSamplerState in the IDirect3DDevice9
	// vtable (June-2010 d3d9.h method order; slot 16 = Reset, which
	// postfx_reset.cpp already patches at the same index space).
	void **vt = NULL;
	void *slot = NULL;
	__try {
		vt = *(void***)dev;
		if(vt) slot = vt[69];
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		vt = NULL;
		slot = NULL;
	}
	bool slotExecutable = false;
	if(slot){
		MEMORY_BASIC_INFORMATION mbi;
		if(VirtualQuery(slot, &mbi, sizeof(mbi)) == sizeof(mbi))
			slotExecutable = (mbi.State == MEM_COMMIT) &&
				(mbi.Protect & (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)) != 0;
	}
	if(!vt || !slot || !slotExecutable){
		s_afArmRefusedDev = dev;
		if(dbglog_throttle("af_arm_vtable_bad"))
			dbglog("[AF] arm SKIPPED: vtable check failed (dev=%p vt=%p slot=%p exec=%d)",
				(void*)dev, vt, slot, (int)slotExecutable);
		return;
	}
	if(slot == (void*)Aniso_SetSamplerState){
		// shared COM vtable already patched (new device object, same
		// d3d9.dll vtable): just re-latch — never overwrite the orig
		// pointer with our own hook.
		s_afHookedDev = dev;
		return;
	}

	// Caps guard: AF only when the driver reports a usable anisotropy.
	D3DCAPS9 caps;
	memset(&caps, 0, sizeof(caps));
	if(FAILED(dev->GetDeviceCaps(&caps)) || caps.MaxAnisotropy < 1){
		s_afArmRefusedDev = dev;
		if(dbglog_throttle("af_arm_caps"))
			dbglog("[AF] arm SKIPPED: GetDeviceCaps failed or MaxAnisotropy=0 (dev=%p)",
				(void*)dev);
		return;
	}

	DWORD oldProtect = 0;
	if(!VirtualProtect(&vt[69], sizeof(void*), PAGE_READWRITE, &oldProtect)){
		s_afArmRefusedDev = dev;
		if(dbglog_throttle("af_arm_vp"))
			dbglog("[AF] arm SKIPPED: VirtualProtect failed (err=%lu)", GetLastError());
		return;
	}
	s_origSetSamplerState = (AFSetSamplerStateFn)slot;
	vt[69] = (void*)Aniso_SetSamplerState;
	DWORD restored = 0;
	VirtualProtect(&vt[69], sizeof(void*), oldProtect, &restored);

	s_afCapsOk = true;
	s_afCapsMaxAniso = caps.MaxAnisotropy;
	s_afLastLevel = -1;	// fresh device: reconcile lazily on first call
	s_afHookedDev = dev;
	dbglog("[AF] level=%d caps=%u hooked dev=%p orig=%p",
		SkyAnisoLevel(config), (unsigned)caps.MaxAnisotropy,
		(void*)dev, slot);
}
