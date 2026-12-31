// zstate.cpp - single owner for ZENABLE/ZFUNC/ZWRITEENABLE device state.
// Contract, field sources and Reset tolerance: zstate.h.
//
// Every write is a pipeL3Set (pipeline_state.cpp): the verified raw pin that
// reads the device back, writes only on a real mismatch and bumps the
// raw-write epoch on every real write. No direct SetRenderState here.
#include "zstate.h"
#include "skygfx.h"

// W13 (docs/reports/legacy-faithful-plan.md §2.4): legacyFaithful turns every
// ZState_* writer into a no-op - no device-only Z pin/restore is left to
// create the L1/L2 vs L3 split. Callers are already gated under W2/W4/W5/W8;
// this is belt-and-braces. legacyFaithful=0 keeps the current body verbatim.
static inline bool
ZState_LegacyFaithful(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

// D3D9 defaults, used when there is no device yet or a readback fails.
static const DWORD kZStateZenDefault = (DWORD)D3DZB_TRUE;
static const DWORD kZStateZFuncDefault = (DWORD)D3DCMP_LESSEQUAL;
static const DWORD kZStateZWriteDefault = (DWORD)TRUE;

// Live device read. Returns false when there is no device or the readback
// failed; *out is untouched in that case.
static bool
ZState_Read(IDirect3DDevice9 *dev, D3DRENDERSTATETYPE state, DWORD *out)
{
	if(!dev || !out)
		return false;
	DWORD value = 0;
	if(FAILED(dev->GetRenderState(state, &value)))
		return false;
	*out = value;
	return true;
}

static const char *
ZState_Why(const char *why)
{
	return why ? why : "?";
}

void
ZState_Save(ZState *s)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only Z state capture under legacyFaithful
	if(!s)
		return;

	IDirect3DDevice9 *dev = d3d9device;
	DWORD value = 0;

	const bool okZen = ZState_Read(dev, D3DRS_ZENABLE, &value);
	s->zen = okZen ? value : kZStateZenDefault;
	const bool okFunc = ZState_Read(dev, D3DRS_ZFUNC, &value);
	s->zfunc = okFunc ? value : kZStateZFuncDefault;
	const bool okWrite = ZState_Read(dev, D3DRS_ZWRITEENABLE, &value);
	s->zwrite = okWrite ? value : kZStateZWriteDefault;

	// [ZStateAudit] bounded throttled save receipt. Fires only when a
	// readback failed on a live device: the capture then holds the D3D
	// default for that field, not a proven live value. One re-read of the
	// live device and a log ONLY on a real mismatch (the default replaced a
	// live value, or the device is unreadable - 0xFFFFFFFF sentinel), so the
	// "default TRUE" capture that would later replay as a TRUE override is
	// visible in the log instead of silent.
	if(dev && (!okZen || !okFunc || !okWrite) &&
	   dbglog_throttle("zstate_audit_save")){
		DWORD liveFunc = 0xFFFFFFFFu, liveWrite = 0xFFFFFFFFu;
		ZState_Read(dev, D3DRS_ZFUNC, &liveFunc);
		ZState_Read(dev, D3DRS_ZWRITEENABLE, &liveWrite);
		if(liveFunc != s->zfunc || liveWrite != s->zwrite)
			dbglog("[ZStateAudit] save mismatch zen/zf/zw=%u/%u/%u live zf/zw=%u/%u",
				(unsigned)s->zen, (unsigned)s->zfunc, (unsigned)s->zwrite,
				(unsigned)liveFunc, (unsigned)liveWrite);
	}
}

void
ZState_Force(ZState *s, DWORD zen, DWORD zfunc, const char *why)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only Z pin under legacyFaithful
	IDirect3DDevice9 *dev = d3d9device;
	DWORD wasZen = kZStateZenDefault;
	DWORD wasFunc = kZStateZFuncDefault;
	DWORD wasWrite = kZStateZWriteDefault;
	const bool okZen = ZState_Read(dev, D3DRS_ZENABLE, &wasZen);
	const bool okFunc = ZState_Read(dev, D3DRS_ZFUNC, &wasFunc);
	const bool okWrite = ZState_Read(dev, D3DRS_ZWRITEENABLE, &wasWrite);

	// Pre-force capture for the caller's later ZState_Restore.
	if(s){
		s->zen = wasZen;
		s->zfunc = wasFunc;
		s->zwrite = wasWrite;
	}

	bool pinned = false;
	// A failed readback is treated as "unknown": let pipeL3Set re-read and
	// decide, never skip a pin because the fallback happened to match.
	if(!okZen || wasZen != zen){
		pipeL3Set(D3DRS_ZENABLE, zen);
		pinned = true;
	}
	if(!okFunc || wasFunc != zfunc){
		pipeL3Set(D3DRS_ZFUNC, zfunc);
		pinned = true;
	}

	if(dev && pinned && dbglog_throttle("zstate_force"))
		dbglog("[ZState] force why=%s zen=%u zfunc=%u (was %u/%u)",
			ZState_Why(why), (unsigned)zen, (unsigned)zfunc,
			(unsigned)wasZen, (unsigned)wasFunc);
}

void
ZState_Restore(const ZState *s, const char *why)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only Z restore under legacyFaithful
	if(!s)
		return;

	IDirect3DDevice9 *dev = d3d9device;
	DWORD wasZen = kZStateZenDefault;
	DWORD wasFunc = kZStateZFuncDefault;
	DWORD wasWrite = kZStateZWriteDefault;
	const bool okZen = ZState_Read(dev, D3DRS_ZENABLE, &wasZen);
	const bool okFunc = ZState_Read(dev, D3DRS_ZFUNC, &wasFunc);
	const bool okWrite = ZState_Read(dev, D3DRS_ZWRITEENABLE, &wasWrite);

	// Restore ALL captured fields. pipeL3Set is null-guarded and verifies
	// against the live device, so after a Reset (shadow invalidated) this
	// re-reads instead of trusting a stale cache.
	pipeL3Set(D3DRS_ZENABLE, s->zen);
	pipeL3Set(D3DRS_ZFUNC, s->zfunc);
	pipeL3Set(D3DRS_ZWRITEENABLE, s->zwrite);

	// Receipt compares the pre-restore live device with the capture, so it
	// only fires when something was actually out of line.
	const bool differed = !okZen || !okFunc || !okWrite ||
		wasZen != s->zen || wasFunc != s->zfunc || wasWrite != s->zwrite;
	if(dev && differed && dbglog_throttle("zstate_restore"))
		dbglog("[ZState] restore why=%s zen=%u zfunc=%u zwrite=%u (was %u/%u/%u)",
			ZState_Why(why), (unsigned)s->zen, (unsigned)s->zfunc,
			(unsigned)s->zwrite, (unsigned)wasZen, (unsigned)wasFunc,
			(unsigned)wasWrite);

	// [ZStateAudit] bounded throttled restore receipt. Gated on `differed`:
	// when the pre-read already matched the capture, pipeL3Set either writes
	// the same value or proves the device already holds it, so the post-state
	// equals the capture and there is nothing to audit. Otherwise re-read
	// zfunc/zwrite and log ONLY a real mismatch - the pin did not take
	// (lost/unreadable device, 0xFFFFFFFF sentinel) or the device moved
	// between the pin and this read. Live device vs saved, as captured.
	if(dev && differed && dbglog_throttle("zstate_audit_restore")){
		DWORD liveFunc = 0xFFFFFFFFu, liveWrite = 0xFFFFFFFFu;
		ZState_Read(dev, D3DRS_ZFUNC, &liveFunc);
		ZState_Read(dev, D3DRS_ZWRITEENABLE, &liveWrite);
		if(liveFunc != s->zfunc || liveWrite != s->zwrite)
			dbglog("[ZStateAudit] restore mismatch why=%s saved zf/zw=%u/%u live zf/zw=%u/%u",
				ZState_Why(why), (unsigned)s->zfunc, (unsigned)s->zwrite,
				(unsigned)liveFunc, (unsigned)liveWrite);
	}
}

void
ZState_ForceDepthTest(const char *why)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only depth-test pin under legacyFaithful
	ZState_Force(NULL, (DWORD)D3DZB_TRUE, (DWORD)D3DCMP_LESSEQUAL, why);
}

void
ZState_DisableDepth(const char *why)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only depth-disable pin under legacyFaithful
	ZState_Force(NULL, (DWORD)D3DZB_FALSE, (DWORD)D3DCMP_ALWAYS, why);
}

void
ZState_ForceZWrite(BOOL on, const char *why)
{
	if(ZState_LegacyFaithful())
		return;	// W13: no device-only ZWRITE pin under legacyFaithful
	IDirect3DDevice9 *dev = d3d9device;
	const DWORD want = on ? (DWORD)TRUE : (DWORD)FALSE;
	DWORD was = kZStateZWriteDefault;
	const bool ok = ZState_Read(dev, D3DRS_ZWRITEENABLE, &was);

	if(ok && was == want)
		return;

	pipeL3Set(D3DRS_ZWRITEENABLE, want);

	if(dev && dbglog_throttle("zstate_zwrite"))
		dbglog("[ZState] zwrite why=%s on=%u (was %u)",
			ZState_Why(why), (unsigned)want, (unsigned)was);
}
