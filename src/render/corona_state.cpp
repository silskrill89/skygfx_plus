#include "coronaShield.h"
#include "corona_internal.h"
#include "spriteFlushShield.h"
#include "statecontract.h"


// ===========================================================================
// Device read with a canonical fallback
// ===========================================================================
// A failed IDirect3DDevice9::GetRenderState must never seed a capture with 0:
// 0 replays as FALSE, so a failed ALPHABLENDENABLE / ALPHATESTENABLE / ZWRITE
// read would install "blend off" at the corona exit and at the frame-boundary
// close. The fallback is the canonical value the restore contract wants when
// the device cannot be asked; only a SUCCEEDED read overrides it.
DWORD
coronaGetRS(D3DRENDERSTATETYPE state, DWORD fallback)
{
	if(!d3d9device)
		return fallback;
	DWORD v = 0;
	if(SUCCEEDED(d3d9device->GetRenderState(state, &v)))
		return v;
	return fallback;
}

// Depth read-back: the rasteriser's pair, straight from the device. A force is
// only a request - pipeL3Set is write-on-diff against its own shadow, so a
// stale shadow (device Reset, a raw game write) could swallow the pin and the
// draw would rasterise with dead depth testing while the code "held" it. This
// read is the proof; a failed read is reported as not held, never as held.
bool
coronaDepthHeld(DWORD *zenOut, DWORD *zfOut)
{
	DWORD zen = 0, zf = 0;
	if(!d3d9device)
		return false;
	if(FAILED(d3d9device->GetRenderState(D3DRS_ZENABLE, &zen)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_ZFUNC, &zf)))
		return false;
	if(zenOut) *zenOut = zen;
	if(zfOut) *zfOut = zf;
	return zen != 0 && zf == (DWORD)D3DCMP_LESSEQUAL;
}

// ===========================================================================
// One-frame ZFUNC/ZENABLE timeline (bounded instrumentation)
// ===========================================================================
// Armed at the first CCoronas entry and disarmed at the frame boundary
// (CoronaWindow_Close), so exactly ONE frame is recorded. `force` checkpoints
// always print (entry/exit anchors); the rest print only on a transition, so
// the line that flips the pair names the phase that observed it. The flush
// phase itself lives in spriteFlushShield.cpp (outside this lane's write
// scope); its effect is visible at the next checkpoint (flush=%d included).
bool  s_zTimelineArmed = false;
bool  s_zTimelineDone  = false;
static DWORD s_zTimelineLastZen = 0xFFFFFFFF;
static DWORD s_zTimelineLastZf  = 0xFFFFFFFF;

void
coronaZTimelineArm(void)
{
	if(s_zTimelineDone || s_zTimelineArmed)
		return;
	s_zTimelineArmed = true;
	s_zTimelineLastZen = 0xFFFFFFFF;
	s_zTimelineLastZf  = 0xFFFFFFFF;
}

void
coronaZTimeline(const char *phase, bool force)
{
	if(!s_zTimelineArmed || !d3d9device)
		return;
	DWORD zen = 0, zf = 0;
	if(FAILED(d3d9device->GetRenderState(D3DRS_ZENABLE, &zen)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_ZFUNC, &zf)))
		return;
	if(!force && zen == s_zTimelineLastZen && zf == s_zTimelineLastZf)
		return;
	s_zTimelineLastZen = zen;
	s_zTimelineLastZf = zf;
	dbglog("[ZTimeline] %s zen=%u zf=%u flush=%d",
	       phase ? phase : "?", (unsigned)zen, (unsigned)zf,
	       SpriteFlushShield_IsOpen() ? 1 : 0);
}

// ===========================================================================
// State profiles: OWNED BY statecontract.h - no local copy
// ===========================================================================
// This module used to carry a private StateProfile/ScState subset plus its own
// kScProfile table (same names, different numbering - a TU including both
// headers could not compile, and the copies drift by construction). Every use
// was re-pointed by VALUE: the statecontract row was compared cell by cell
// (all 14 ScState columns) with the local row it replaces, and all matched -
// SP_Opaque->SP_Opaque(0), SP_Faded->SP_Faded(2),
// SP_AdditiveGlow->SP_AdditiveGlow(3), SC_* identity. The StateProfile ordinals
// differ (statecontract inserts SP_Cutout), but an ordinal is never uploaded to
// D3D9 - only kScProfile[profile][state] is - and those values are
// byte-identical. No local alias remains; every profile/state used here exists
// in the shared table (stateProfileValue, statecontract.cpp).

// ===========================================================================
// Per-draw raw shield
// ===========================================================================
RwUInt32
coronaRwBlendFromD3D(DWORD d3db)
{
	switch(d3db){
	case D3DBLEND_ZERO:        return rwBLENDZERO;
	case D3DBLEND_ONE:         return rwBLENDONE;
	case D3DBLEND_INVSRCALPHA: return rwBLENDINVSRCALPHA;
	case D3DBLEND_SRCALPHA:
	default:                   return rwBLENDSRCALPHA;
	}
}

// THE park-and-set helper of this module: canonical tree order from
// pipelinecommon.cpp - L1 park->target (pipeRwParkSet), L2 park->target
// (pipeL2ParkSet), then the unconditional raw L3 pin (pipeL3Set). park MUST
// differ from target on every layer so a cache that already holds the target
// still sees a transition. No draw happens between the writes, so the
// transient never reaches a rasteriser.
void
coronaParkSet(D3DRENDERSTATETYPE d3d, RwRenderState rw,
              RwUInt32 rwPark, RwUInt32 rwTarget,
              DWORD d3dPark, DWORD d3dTarget)
{
	pipeRwParkSet(rw, rwPark, rwTarget);
	pipeL2ParkSet(d3d, d3dPark, d3dTarget);
	pipeL3Set(d3d, d3dTarget);
}

// Force the canonical ZTEST block through all three layers at the draw
// boundary: ZENABLE=TRUE with the game's default compare ZFUNC=LESSEQUAL.
// CE parity: additive particles Z-TEST, so the cone is occluded by geometry
// it sits behind instead of painting over it (the "solid cone/square" symptom
// is ztest off, not the blend pair). gta_sa.exe: CPointLights::Render calls
// the sprite primitive 0x70E780 DIRECTLY at 0x700817 (type==1 branch, the fog
// cone) and at 0x700B6B (types 0/3/4, the glow dots); only 0x700B6B is
// wrapped by the CSprite shield, so the cone gets its OWN per-site policy
// (coronaPoolDepthPolicy, documented in the 0x700817 section below) and this
// force covers the glow site and the point-light body entry. ZENABLE has the
// rw twin rwRENDERSTATEZTESTENABLE -> L1+L2
// park-and-set, raw L3 pin. ZFUNC has no rw twin -> L2 park-and-set + raw L3.
// ZWRITE is NOT touched here (owned by the additive block: forced FALSE).
// The exit/close restore is the canonical depth contract
// (spriteEnforceDepthContract), so ZTEST is put back exactly like the BLEND
// family is canonical-pinned at the CCoronas exit.
//
// coronaZtest interaction: the PS2/PC z-test lever (0x6FB17C) governs
// CCoronas' own sprite z-test, not this CPointLights cone path; it is left
// untouched. If a capture ever proves this wrapper also serves CCoronas
// draws, gate the ZENABLE enable bit on `config->coronaZtest != 0`.
void
coronaForceDepthTest(const char *where)
{
	// W6/W13 (docs/reports/legacy-faithful-plan.md §2.4): legacyFaithful
	// skips the added canonical depth-contract repair (and the ZState write
	// behind it); vanilla inherits the depth pair.
	if(config != NULL && config->legacyFaithful != 0)
		return;
	if(!d3d9device)
		return;
	// Read back all three layers BEFORE writing (per-draw contract: only
	// write on a diff). The device decides whether the rasteriser is right
	// NOW; the rw cache and the RW driver cache decide whether a later flush
	// would undo a device-only repair (the pending[] ALWAYS a fullscreen pass
	// queued is exactly how the pair came back mid-body). A failed read keeps
	// its canonical seed.
	DWORD devZen = 0, devZf = 0;
	const bool devOk = SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &devZen)) &&
	                   SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &devZf));
	RwUInt32 rwZen = (RwUInt32)TRUE;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZen);
	RwUInt32 drvZf = (RwUInt32)D3DCMP_LESSEQUAL;
	RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZf);
	const bool zenHeld = devOk && devZen != 0 && rwZen != 0;
	const bool zfHeld  = devOk && devZf == (DWORD)D3DCMP_LESSEQUAL &&
	                    drvZf == (RwUInt32)D3DCMP_LESSEQUAL;
	if(zenHeld && zfHeld)
		return;
	// ONE throttled receipt shared by every caller (per-draw shield, cone
	// intercept, point-light body entry) - the tag caps the volume.
	if(dbglog_throttle("corona_depth"))
		dbglog("[CoronaDepth] repaired was zen=%u zf=%u at %s",
		       (unsigned)devZen, (unsigned)devZf, where ? where : "?");
#if CORONA_HAS_ZSTATE
	// The module owns the pair: it re-reads all three layers and writes only
	// on a diff (the same contract as the block below), so the gate and the
	// receipt above stay the only local logic.
	ZState_ForceDepthTest(where);
#else
	if(!zenHeld)
		coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
			FALSE, TRUE, D3DZB_FALSE, D3DZB_TRUE);
	if(!zfHeld){
		pipeL2ParkSet(D3DRS_ZFUNC, D3DCMP_ALWAYS, D3DCMP_LESSEQUAL);
		pipeL3Set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	}
#endif
	// Read-back verification AT THE DRAW: the force above only proves the
	// intent. If the device still does not hold ZENABLE=TRUE/ZFUNC=LESSEQUAL
	// (a stale L3 shadow after a Reset, or a raw game write between the force
	// and this read), retry once through the module and report the failure.
	// Silence here means the pin landed; a [CoronaDepth] STILL DRIFT line is
	// the one signature that says the depth contract is not enforceable.
	DWORD zenNow = 0, zfNow = 0;
	if(coronaDepthHeld(&zenNow, &zfNow))
		return;
#if CORONA_HAS_ZSTATE
	ZState_Force(NULL, (DWORD)D3DZB_TRUE, (DWORD)D3DCMP_LESSEQUAL, where);
#else
	if(zenNow == 0)
		coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
			FALSE, TRUE, D3DZB_FALSE, D3DZB_TRUE);
	if(zfNow != (DWORD)D3DCMP_LESSEQUAL){
		pipeL2ParkSet(D3DRS_ZFUNC, D3DCMP_ALWAYS, D3DCMP_LESSEQUAL);
		pipeL3Set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	}
#endif
	if(!coronaDepthHeld(&zenNow, &zfNow) && dbglog_throttle("corona_depth_fail"))
		dbglog("[CoronaDepth] STILL DRIFT at %s zen=%u zf=%u after retry "
		       "(want zen=1 zf=4)",
		       where ? where : "?", (unsigned)zenNow, (unsigned)zfNow);
}

// ===========================================================================
// Canonical depth-contract helpers
// ===========================================================================
// Enforce the canonical depth contract (ZTEST=1, ZFUNC=LESSEQUAL) through the
// shared cache-coherent 3-layer chokepoint. ZWRITE is deliberately NOT
// touched (per-situation - the caller owns the ZWRITE restore). Cheap
// early-out: two device-layer reads.
void
spriteEnforceDepthContract(const char *path)
{
	if(!d3d9device)
		return;
	DWORD devZen = 0, devZFunc = 0;
	if(SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &devZen)) &&
	   SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &devZFunc)) &&
	   devZen != 0 && devZFunc == D3DCMP_LESSEQUAL)
		return;
	if(dbglog_throttle("sprite_depthfix"))
		dbglog("[SpriteDepthFix] %s depth drift (dev zen=%u zfunc=%u) - "
		       "enforcing ZTEST=1 ZFUNC=LESSEQUAL (3L, no rw zfunc twin); "
		       "victims if leaked: dead depth testing",
		       path ? path : "?", (unsigned)devZen, (unsigned)devZFunc);
#if CORONA_HAS_ZSTATE
	// Canonical contract (ZTEST=1, ZFUNC=LESSEQUAL) through the module.
	ZState_ForceDepthTest(path);
#else
	pipeDeviceStateSet(D3DRS_ZENABLE, stateProfileValue(SP_Opaque, SC_ZEnable));
	pipeDeviceStateSet(D3DRS_ZFUNC, stateProfileValue(SP_Opaque, SC_ZFunc));
#endif
}

// Replay a captured ZWRITEENABLE through L1 + L2 + raw L3. The rw/driver
// caches may already hold the target (a value-compare no-op), so the
// unconditional raw L3 leg is what repairs the device state the Im2D glyph
// draw parks OFF in between. The captured entry value is replayed - the font
// contract is "ZWRITE OFF while the glyphs rasterise, the entry value after",
// never a forced TRUE. Exception: when the two caches agree, their consensus
// wins over the device leg (see the guard below), so the replay follows the
// caches, never a value they disagree with.
void
spriteRestoreZWrite(DWORD devZw, DWORD drvZw, RwUInt32 rwZw)
{
	if(!d3d9device)
		return;
	// Cross-layer disagreement guard: whenever BOTH caches agree they are the
	// single source and the device leg is the drifted one. Replaying the
	// device leg verbatim would publish the split under pending[]==applied[],
	// the one split RW's applied[]-gated pre-draw flush can NEVER repair.
	// Healed in BOTH polarities: the ON-only form (caches ON + device OFF) left
	// the polarity the capture log actually shows (caches OFF + device ON, the
	// pre-draw device still holding the previous window's ZWRITE) unhealed, so
	// a device ZWRITE stuck ON kept z-writing translucent sprites. Caches
	// disagree -> replay the device leg verbatim.
	{
		const DWORD rwLeg = rwZw ? TRUE : FALSE;
		const DWORD drvLeg = drvZw ? TRUE : FALSE;
		if(rwLeg == drvLeg && (devZw ? TRUE : FALSE) != rwLeg)
			devZw = rwLeg;
	}
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)rwZw);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, drvZw ? TRUE : FALSE);
	pipeL3Set(D3DRS_ZWRITEENABLE, devZw ? TRUE : FALSE);
}
