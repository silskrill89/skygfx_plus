#include "bld_shadow.h"

// =============================================================================
// Extended shadow receipt (bld_shadow_in / bld_shadow_out)
// -----------------------------------------------------------------------------
// pipeProbeShadowState (pipelinecommon.cpp, still used by main.cpp) logs the
// inherited stencil/depth block from L2+L3 with a layer-drift mask. It is
// stateless, and in this Switch it sat INSIDE the shield AFTER the ZWRITE
// force - so it could never show what the callback was actually handed, the
// decal blend / alpha-test block, or whether the exit handed the same state
// back. This local twin keeps the same two tags (same throttle cadence) and
// closes those gaps:
//   * entry snapshot BEFORE any shield write -> the inherited block,
//     including the ZWRITE triple the force repairs,
//   * exit snapshot after every hand-back,
//   * DELTA entry->exit, field by field: an empty delta proves the shield is
//     balanced; every printed field is state that changed across the block
//     (the documented canonicalisations - alpha test enable TRUE, cull to
//     NONE/BACK, ref repairs - show up here too, by name).
// It also logs the L1 rw-cache tuple, which neither the probe nor the raw
// device shows. Read-only; the throttle check runs before any Get.
// =============================================================================

// Receipt data, external linkage on purpose: shadows.cpp is the extraction
// target for the formatting and can consume these without the render code
// changing again. A header can hoist the declarations later.
extern const D3DRENDERSTATETYPE g_bldShadowIds[BLDSH_COUNT] = {
	D3DRS_STENCILENABLE, D3DRS_STENCILFUNC, D3DRS_STENCILREF,
	D3DRS_STENCILMASK, D3DRS_STENCILWRITEMASK,
	D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS,
	D3DRS_ZENABLE, D3DRS_ZFUNC, D3DRS_ZWRITEENABLE,
	D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP,
	D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SRCBLENDALPHA, D3DRS_DESTBLENDALPHA,
	D3DRS_BLENDOPALPHA, D3DRS_COLORWRITEENABLE,
	D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF, D3DRS_ALPHAFUNC,
};

extern const char *const g_bldShadowNames[BLDSH_COUNT] = {
	"stEn", "stFn", "stRef", "stMask", "stWMask", "stFail", "stZFail", "stPass",
	"zEn", "zFn", "zWr", "blEn", "src", "dst", "op", "sepA", "srcA", "dstA",
	"opA", "cwr", "atEn", "atRef", "atFn",
};

// Table length of g_bldShadowIds/g_bldShadowNames, for consumers in other TUs
// that cannot see the BLDSH_* enum.
extern const int g_bldShadowCount = BLDSH_COUNT;



// L2 vs L3 disagreement as a bit mask over the state table.
unsigned
bldShadowDriftMask(const BldShadowSnapshot *s)
{
	unsigned drift = 0;
	for(int i = 0; i < BLDSH_COUNT; i++)
		if(s->drv[i] != s->dev[i])
			drift |= 1u << i;
	return drift;
}

static void bldShadowReceiptDefault(const BldShadowSnapshot *s,
                                   const BldShadowSnapshot *prev,
                                   const char *tag);

// Default keeps the current log text byte for byte; replacing it changes only
// the formatting, never the capture.
BldShadowReceiptFn g_bldShadowReceiptFn = bldShadowReceiptDefault;

void
bldShadowCapture(BldShadowSnapshot *s)
{
	for(int i = 0; i < BLDSH_COUNT; i++){
		// Pre-seeded 0xFFFFFFFF: a failed Get leaves the out-param untouched
		// and no D3D render state ever holds that value.
		s->dev[i] = 0xFFFFFFFF;
		s->drv[i] = 0xFFFFFFFF;
		if(d3d9device)
			d3d9device->GetRenderState(g_bldShadowIds[i], &s->dev[i]);
		RwD3D9GetRenderState(g_bldShadowIds[i], &s->drv[i]);
	}
	s->rwZWrite     = 0xFFFFFFFF; RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s->rwZWrite);
	s->rwCull       = 0xFFFFFFFF; RwRenderStateGet(rwRENDERSTATECULLMODE, &s->rwCull);
	s->rwVtxAlpha   = 0xFFFFFFFF; RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s->rwVtxAlpha);
	s->rwAlphaFunc  = 0xFFFFFFFF; RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &s->rwAlphaFunc);
	s->rwAlphaRef   = 0xFFFFFFFF; RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &s->rwAlphaRef);
	s->valid = true;
}

static int
bldShadowAppendDelta(char *buf, int cap, int len, const char *name, DWORD a, DWORD b)
{
	if(a == b || len < 0 || len >= cap)
		return len;
	int n = _snprintf(buf + len, cap - len, "%s%s %u->%u",
	                  len ? "; " : "", name, (unsigned)a, (unsigned)b);
	if(n < 0 || n >= cap - len){
		// MSVC _snprintf returns -1 AND leaves the buffer unterminated when
		// it truncates, so the caller's later %s would read past delta[].
		// Force the NUL at the last byte and report the buffer full (cap)
		// so every further append is a no-op.
		buf[cap - 1] = 0;
		return cap;
	}
	return len + n;
}

// Default receipt formatter: exactly the log lines buildingPipe emitted before
// the hook existed. shadows.cpp replaces g_bldShadowReceiptFn to own this.
static void
bldShadowReceiptDefault(const BldShadowSnapshot *s, const BldShadowSnapshot *prev, const char *tag)
{
	if(!s || !s->valid)
		return;
	const DWORD *v = s->dev;
	unsigned drift = bldShadowDriftMask(s);
	// Core line: same stencil/z shape as pipeProbeShadowState so existing
	// greps keep working; drift mask now covers the whole 23-field table.
	dbglog("[ShadowState] %s | dev stencil(en=%u func=%u ref=%u mask=0x%X wmask=0x%X fail=%u zfail=%u pass=%u) z(en=%u func=%u write=%u) | "
	       "drv stencil(en=%u func=%u ref=%u mask=0x%X wmask=0x%X fail=%u zfail=%u pass=%u) z(en=%u func=%u write=%u) drift=0x%06X",
	       tag,
	       (unsigned)v[BLDSH_STEN], (unsigned)v[BLDSH_STFUNC], (unsigned)v[BLDSH_STREF],
	       (unsigned)v[BLDSH_STMASK], (unsigned)v[BLDSH_STWMASK],
	       (unsigned)v[BLDSH_STFAIL], (unsigned)v[BLDSH_STZFAIL], (unsigned)v[BLDSH_STPASS],
	       (unsigned)v[BLDSH_ZEN], (unsigned)v[BLDSH_ZFUNC], (unsigned)v[BLDSH_ZWRITE],
	       (unsigned)s->drv[BLDSH_STEN], (unsigned)s->drv[BLDSH_STFUNC], (unsigned)s->drv[BLDSH_STREF],
	       (unsigned)s->drv[BLDSH_STMASK], (unsigned)s->drv[BLDSH_STWMASK],
	       (unsigned)s->drv[BLDSH_STFAIL], (unsigned)s->drv[BLDSH_STZFAIL], (unsigned)s->drv[BLDSH_STPASS],
	       (unsigned)s->drv[BLDSH_ZEN], (unsigned)s->drv[BLDSH_ZFUNC], (unsigned)s->drv[BLDSH_ZWRITE],
	       drift);
	// Decal blend / alpha-test block (the shadow-volume stencil test does not
	// read it, the shadow DECAL draw does: wrong blend factors = "not blending
	// properly / too dark") plus the L1 tuple.
	char delta[768];
	int dlen = 0;
	delta[0] = 0;
	if(prev && prev->valid){
		for(int i = 0; i < BLDSH_COUNT; i++)
			dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen,
			                            g_bldShadowNames[i], prev->dev[i], s->dev[i]);
		dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen, "rwZw", prev->rwZWrite, s->rwZWrite);
		dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen, "rwCull", prev->rwCull, s->rwCull);
		dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen, "rwVtxA", prev->rwVtxAlpha, s->rwVtxAlpha);
		dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen, "rwAFn", prev->rwAlphaFunc, s->rwAlphaFunc);
		dlen = bldShadowAppendDelta(delta, (int)sizeof(delta), dlen, "rwARef", prev->rwAlphaRef, s->rwAlphaRef);
	}
	dbglog("[ShadowState] %s | blend dev(en=%u src=%u dst=%u op=%u sepA=%u srcA=%u dstA=%u opA=%u cwr=0x%X) atest dev(en=%u ref=%u func=%u) | "
	       "rw(cull=%u zwrite=%u vtxA=%u afunc=%u aref=%u)%s%s",
	       tag,
	       (unsigned)v[BLDSH_BLEN], (unsigned)v[BLDSH_SRC], (unsigned)v[BLDSH_DST], (unsigned)v[BLDSH_BOP],
	       (unsigned)v[BLDSH_SEPA], (unsigned)v[BLDSH_SRCA], (unsigned)v[BLDSH_DSTA], (unsigned)v[BLDSH_BOPA],
	       (unsigned)v[BLDSH_CWR],
	       (unsigned)v[BLDSH_ATEN], (unsigned)v[BLDSH_ATREF], (unsigned)v[BLDSH_ATFUNC],
	       (unsigned)s->rwCull, (unsigned)s->rwZWrite, (unsigned)s->rwVtxAlpha,
	       (unsigned)s->rwAlphaFunc, (unsigned)s->rwAlphaRef,
	       (prev && prev->valid) ? " | delta in->out: " : "",
	       (prev && prev->valid) ? (dlen ? delta : "(none)") : "");
}

// --- [BldShadow] bounded building-draw state-change receipt ------------------
// Plain zero-initialised POD statics (no dynamic init: /Zc:threadSafeInit-);
// render thread only. s_bldShadowNoteInit latches the baseline so the first
// observation logs with in==out rather than comparing against zeroed state.
static int      s_bldShadowNoteInit = 0;
static int      s_bldShadowNoteCount = 0;
static int      s_bldShadowNoteIn = 0;      // stencil enable at previous line
static int      s_bldShadowNoteMode = 0;    // shadow mode at previous line
static void    *s_bldShadowNoteTex = 0;     // stage-0 texture at previous line
static DWORD    s_bldShadowNoteDev[BLDSH_COUNT]; // device states at previous line

void
bldShadowNoteState(const BldShadowSnapshot *s)
{
	if(!s || !s->valid || s_bldShadowNoteCount >= BLDSH_TOGGLE_CAP)
		return;
	// GetTexture returns IDirect3DBaseTexture9* and ADDREFS it (D3D9
	// contract - the old "does not AddRef" note here was wrong). The pointer
	// is only used for identity in the receipt, so the reference is released
	// immediately and only the address value is kept.
	void *tex = NULL;
	if(d3d9device){
		IDirect3DBaseTexture9 *baseTex = NULL;
		d3d9device->GetTexture(0, &baseTex);
		if(baseTex){
			tex = (void *)baseTex;
			baseTex->Release();
		}
	}
	const int mode = config ? config->shadowMode : -1;
	const DWORD rawEn = s->dev[BLDSH_STEN];
	const int outEn = rawEn == 0xFFFFFFFF ? -1 : (rawEn ? 1 : 0);
	int changed = !s_bldShadowNoteInit ||
	              mode != s_bldShadowNoteMode ||
	              (void*)tex != s_bldShadowNoteTex;
	for(int i = 0; !changed && i < BLDSH_COUNT; i++)
		if(s->dev[i] != s_bldShadowNoteDev[i])
			changed = 1;
	if(!changed)
		return;
	const int inEn = s_bldShadowNoteInit ? s_bldShadowNoteIn : outEn;
	const unsigned mask = bldShadowDriftMask(s);
	dbglog("[BldShadow] in=%d out=%d mode=%d mask=%08x tex=%p",
	       inEn, outEn, mode, mask, (void*)tex);
	for(int i = 0; i < BLDSH_COUNT; i++)
		s_bldShadowNoteDev[i] = s->dev[i];
	s_bldShadowNoteInit = 1;
	s_bldShadowNoteIn = outEn;
	s_bldShadowNoteMode = mode;
	s_bldShadowNoteTex = (void*)tex;
	s_bldShadowNoteCount++;
}

// Render-side entry point: capture stays here, formatting is the hook's job.
void
bldShadowLog(const char *tag, const BldShadowSnapshot *s, const BldShadowSnapshot *prev)
{
	if(!s || !s->valid)
		return;
	bldShadowNoteState(s);
	if(!g_bldShadowReceiptFn)
		return;
	g_bldShadowReceiptFn(s, prev, tag);
}
