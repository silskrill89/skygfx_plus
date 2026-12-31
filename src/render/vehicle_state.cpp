// vehicle_state.cpp - vehicle render-state shield, bind/constant
// dedupe, receipts and the shared register map. Split from
// vehiclePipe.cpp (pure move); role contract in vehicle_state.h.
#include "vehicle_state.h"
#include "vehicle_glass.h"
#include "diagnostics.h"
#include "pipeline_state.h"	// pipeAlphaFuncToD3D
#include "zstate.h"
// ---- moved body (verbatim from vehiclePipe.cpp) ----
// rw RwBlendFunction -> D3D D3DBLEND. Mirrors the (file-static)
// pipelinecommon.cpp pipeBlendToD3D: the enums are 1:1 for valid values
// (rwBLENDZERO=1 == D3DBLEND_ZERO ... rwBLENDSRCALPHASAT=11), 0 is the rw
// "NA" placeholder and is not a valid D3D value, so fall back.
DWORD vehiclePipe_blendToD3D(int rwBlend, DWORD fallback)
{
	if(rwBlend == rwBLENDNABLEND || rwBlend > rwBLENDSRCALPHASAT)
		return fallback;
	return (DWORD)rwBlend;
}
// ===========================================================================
// Per-texture alpha classification (vehicle parity delta #2)
// ===========================================================================
// UN4: the classifier, the DXT decoders and the cache now live in
// texalpha.cpp (one implementation for the building, vehicle and tree
// paths). This wrapper only keeps the [TACveh] receipts.
const char *vehAlphaClassName(int cls)
{
	return TexAlpha_ClassName(cls);
}

// [TACveh] log budget v2: bounded + change-only + one 5 s summary line.
// v1 reset its budget every renderFrame (6 classification / 2 collision
// lines per frame), so a thrashing cache re-printed the same textures for
// the whole run: 26,943 lines in 9 minutes. v2 is RUN-bounded (logging
// only - classification, the cache and every guard are untouched):
//   * classification: the first TACVEH_PER_TEX lines per distinct texture
//     name, plus the first TACVEH_PER_VERDICT lines per distinct verdict
//     (OPAQUE/CUTOUT/FADED/UNKNOWN), plus a reprint when that texture's
//     verdict CHANGES - hard-capped at TACVEH_PER_TEX_MAX per texture;
//   * collision: the first TACVEH_COLL_FIRST lines per process;
//   * the v1 per-frame caps stay as a burst backstop (the per-frame
//     "suppressed" receipt is gone - its counts feed the summary);
//   * everything not printed is counted and reported by ONE [TACveh]
//     summary line per ~5 s (same cadence as [TACvehSum]).
// The printed line formats are byte-identical to v1, so every field other
// tools grep (tex=, fmt=, samples=, zero=, partial=, ->, cache collision
// slot=, evict tex=, d3d=) keeps working.
enum {
	TACVEH_LOG_PER_FRAME = 6,	// burst backstop per renderFrame
	TACVEH_COLLISION_LOG_PER_FRAME = 2,
	TACVEH_PER_TEX = 3,		// first lines per distinct texture name
	TACVEH_PER_VERDICT = 2,		// first lines per distinct verdict
	TACVEH_PER_TEX_MAX = 6,		// hard cap incl. verdict-change reprints
	TACVEH_NAME_CAP = 256,		// distinct texture names tracked
	TACVEH_COLL_FIRST = 16,		// collision lines per process
	TACVEH_SUMMARY_MS = 5000	// summary cadence (pairs with [TACvehSum])
};
struct TacVehNameLog {
	unsigned int hash;
	int cls;	// last PRINTED verdict for this name (-1 = none yet)
	int n;		// lines printed for this name
};
static TacVehNameLog s_tacVehNames[TACVEH_NAME_CAP];
static int s_tacVehNameCount = 0;
static int s_tacVehVerdictN[4] = { 0, 0, 0, 0 };
static int s_tacVehCollPrinted = 0;
// Per-frame burst backstop (v1 counters, minus the per-frame receipt).
static unsigned int s_tacVehLogFrame = 0xFFFFFFFFu;
static int s_tacVehClassLogs = 0;
static int s_tacVehCollLogs = 0;
// 5 s summary window.
static unsigned int s_tacWinClassLog = 0, s_tacWinClassSup = 0;
static unsigned int s_tacWinCollLog = 0, s_tacWinCollSup = 0;
static double s_tacWinStartMs = 0.0;

// Reset the per-frame burst counters (v1 semantics) on a new renderFrame.
static void tacVehFrameTick(void)
{
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_tacVehLogFrame){
		s_tacVehLogFrame = frame;
		s_tacVehClassLogs = 0;
		s_tacVehCollLogs = 0;
	}
}

// May a classification line print? First few per texture and per verdict,
// then only on a verdict CHANGE; consumes the per-name/per-verdict budget
// only when the answer is yes.
static bool tacVehClassWant(unsigned int hash, int cls)
{
	const bool verdictFresh = (cls >= 0 && cls < 4 &&
		s_tacVehVerdictN[cls] < TACVEH_PER_VERDICT);
	int idx = -1;
	for(int i = 0; i < s_tacVehNameCount; i++)
		if(s_tacVehNames[i].hash == hash){ idx = i; break; }
	TacVehNameLog *e = NULL;
	if(idx >= 0)
		e = &s_tacVehNames[idx];
	else if(s_tacVehNameCount < TACVEH_NAME_CAP){
		e = &s_tacVehNames[s_tacVehNameCount++];
		e->hash = hash;
		e->cls = -1;
		e->n = 0;
	}
	bool want;
	if(e){
		want = verdictFresh ||
			(e->n < TACVEH_PER_TEX) ||
			(e->cls != cls && e->n < TACVEH_PER_TEX_MAX);
		if(want){
			e->n++;
			e->cls = cls;
		}
	}else
		want = verdictFresh;	// name table full: verdict guarantee only
	if(want && cls >= 0 && cls < 4)
		s_tacVehVerdictN[cls]++;
	return want;
}

// One [TACveh] summary per ~5 s, only while there was traffic. perfNow() is
// the QPC clock in ms (skygfx.h).
static void tacVehSummaryTick(void)
{
	const double now = perfNow();
	if(s_tacWinStartMs == 0.0){
		s_tacWinStartMs = now;
		return;
	}
	if(now - s_tacWinStartMs < (double)TACVEH_SUMMARY_MS)
		return;
	s_tacWinStartMs = now;
	if((s_tacWinClassLog | s_tacWinClassSup | s_tacWinCollLog | s_tacWinCollSup) == 0)
		return;
	dbglog("[TACveh] summary class_logged=%u class_suppressed=%u coll_logged=%u coll_suppressed=%u window=%ums",
	       s_tacWinClassLog, s_tacWinClassSup, s_tacWinCollLog, s_tacWinCollSup,
	       (unsigned)TACVEH_SUMMARY_MS);
	s_tacWinClassLog = s_tacWinClassSup = 0;
	s_tacWinCollLog = s_tacWinCollSup = 0;
}

int vehClassifyTextureAlpha(RwTexture *tex)
{
	if(!tex || !tex->raster)
		return TAC_UNKNOWN;
	TexAlphaResult r;
	const int cls = TexAlpha_ClassifyEx(tex, &r);
	tacVehFrameTick();

	// [TACveh] classification receipt: the line to read when a car body
	// flips blend/alpha - name, format, size and the raw sample counts
	// behind the verdict. Printed for the first few samples per distinct
	// texture/verdict and on verdict changes only; everything else is
	// counted into the 5 s summary (format unchanged, field names intact).
	if(!r.cacheHit){
		if(s_tacVehClassLogs < TACVEH_LOG_PER_FRAME &&
		   tacVehClassWant(TexAlpha_NameHash(tex), cls)){
			s_tacVehClassLogs++;
			s_tacWinClassLog++;
			if(cls == TAC_UNKNOWN)
				dbglog("[TACveh] tex='%s' fmt=%d %dx%d -> UNKNOWN (%s)",
					tex->name, (int)r.fmt, r.w, r.h, r.unknownWhy);
			else
				dbglog("[TACveh] tex='%s' fmt=%d %dx%d samples=%d zero=%d partial=%d -> %s",
					tex->name, (int)r.fmt, r.w, r.h,
					r.st.samples, r.st.zero, r.st.partial, vehAlphaClassName(cls));
		}else
			s_tacWinClassSup++;
	}

	// [TACveh] collision: this slot belonged to another texture (or the
	// same texture under a recreated D3D texture). Only stored fields and
	// the new texture are read - the evicted RwTexture may already be
	// freed, so it is logged by pointer, never dereferenced. First
	// TACVEH_COLL_FIRST per process; the rest feed the 5 s summary.
	if(r.cacheable && r.evicted){
		if(s_tacVehCollPrinted < TACVEH_COLL_FIRST &&
		   s_tacVehCollLogs < TACVEH_COLLISION_LOG_PER_FRAME){
			s_tacVehCollPrinted++;
			s_tacVehCollLogs++;
			s_tacWinCollLog++;
			dbglog("[TACveh] cache collision slot=%d: evict tex=%p d3d=%p %dx%d fmt=%d %s -> tex='%s' d3d=%p %dx%d fmt=%d",
				r.slot, r.evTex, r.evD3d, r.evW, r.evH, (int)r.evFmt, vehAlphaClassName(r.evCls),
				tex->name, r.d3dTex, r.w, r.h, (int)r.fmt);
		}else
			s_tacWinCollSup++;
	}
	tacVehSummaryTick();
	return cls;
}


// ResEntry setup: extracts header, instanced data, sets indices/streams/declaration
// Returns numMeshes via pointer
void vehiclePipe_setupResEntry(RwResEntry *repEntry,
	RxD3D9ResEntryHeader **outHeader, RxD3D9InstanceData **outData, RwInt32 *outMeshes)
{
	*outHeader = (RxD3D9ResEntryHeader *)(repEntry + 1);
	*outData = (RxD3D9InstanceData *)(*outHeader + 1);
	if((*outHeader)->indexBuffer != NULL)
		RwD3D9SetIndices((*outHeader)->indexBuffer);
	_rwD3D9SetStreams((*outHeader)->vertexStream, (*outHeader)->useOffsets);
	RwD3D9SetVertexDeclaration((*outHeader)->vertexDeclaration);
	*outMeshes = (*outHeader)->numMeshes;
}

// Missing-device receipt: one 2 s-throttled line per call site, so a NULL
// d3d9device is reported instead of crashing (or silently skipping) on the
// raw-device state reads/writes these helpers perform.
static void vehNoDevice(const char *tag)
{
	if(dbglog_throttle(tag))
		dbglog("[VehState] %s: d3d9device NULL -> device layer skipped", tag);
}

// Render state save bundle
void vehiclePipe_saveRenderState(VehicleRenderState *state)
{
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &state->alphafunc);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &state->src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &state->dst);
	RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &state->fog);
	// Pre-seed: a failed Get (or no device) must not make the restore write
	// garbage. White (0xFFFFFFFF) is the D3D9 default for TEXTUREFACTOR.
	state->texturefactor = 0xFFFFFFFFu;
	if(d3d9device)
		d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, &state->texturefactor);
	else
		vehNoDevice("VehSave");
	// TEXTUREADDRESS (audit item 2): the FX branches push
	// rwTEXTUREADDRESSWRAP through the rw cache only (":929/:944 — is this
	// needed?") and NOTHING ever restored it — the WRAP survived past the
	// callback into every later pass. There is NO D3DRS counterpart for
	// addressing (L2 not applicable), so the three layers here are the rw
	// cache (L1) plus the per-stage device sampler addressing (L3),
	// snapshotted here and restored by vehiclePipe_fxAdditiveBlend.
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &state->textureaddress);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &state->zwrite);
	// Pre-seed: a failed Get must not make the restore write garbage.
	// Snapshot ALPHATESTENABLE from the RW driver cache (layer 2), NOT the raw
	// device: the device lags one draw behind pending[], so a raw read can
	// hand back a stale FALSE which the FX restore below would then write
	// into layer 2 as well - permanently poisoning the alpha test for every
	// later draw. Layer 2 is the value the next flush would have applied.
	state->alphatestenable = TRUE;
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &state->alphatestenable);
	// Pre-seed sampler addressing: a failed Get must not make the restore
	// write garbage.
	state->sampU[0] = state->sampU[1] = state->sampU[2] = D3DTADDRESS_WRAP;
	state->sampV[0] = state->sampV[1] = state->sampV[2] = D3DTADDRESS_WRAP;
	if(d3d9device){
		for(int i = 0; i < 3; i++){
			d3d9device->GetSamplerState(i, D3DSAMP_ADDRESSU, &state->sampU[i]);
			d3d9device->GetSamplerState(i, D3DSAMP_ADDRESSV, &state->sampV[i]);
		}
	}
	// [VehState] entry receipt (2 s throttle, diff-gated, one line): the
	// cb-entry snapshot is what the FX additive pass hands back. Emitted only
	// when the entry carries an ALPHATESTENABLE=FALSE - the exact entry value
	// the FX pass used to overwrite with a hard-coded TRUE - with the rest of
	// the snapshot alongside, so the exact hand-back is provable from one log.
	if(state->alphatestenable != TRUE && dbglog_throttle("VehStateEntry"))
		dbglog("[VehState] entry frame=%u at=%u src=%d dst=%d fn=%d zwrite=%d fog=%d addr=%d tf=%lu",
		       (unsigned)RWSRCGLOBAL(renderFrame), (unsigned)state->alphatestenable,
		       state->src, state->dst, state->alphafunc, state->zwrite,
		       state->fog, state->textureaddress, (unsigned long)state->texturefactor);
}

// [Log-flood residual pass] bounded change-only receipt gates for the
// vehicle-state drumbeat receipts ([VehExit], [VehSamp]). Logging only:
// zero-initialised POD statics (render thread only), no heap, no dynamic
// init, no retained game pointers, and every printed line keeps its exact
// format/fields. First VEH_LOG_FIRST emissions of a gate always print; after
// that a receipt prints only when its tuple changed or a 60 s heartbeat
// elapsed. Callers still call dbglog_throttle() first, so diagLevel silences
// the receipt and the throttle cadence is untouched.
enum {
	VEH_LOG_FIRST = 4,
	VEH_LOG_HEARTBEAT_MS = 60000,
	VEH_LOG_EXIT_SLOTS = 8,
	VEH_LOG_EXIT_FIELDS = 30
};
struct VehExitLogGate {
	unsigned int tagHash;
	bool used;
	unsigned int calls;
	double lastMs;
	unsigned int sig[VEH_LOG_EXIT_FIELDS];
};
struct VehSampLogGate {
	unsigned int tagHash;
	bool used;
	unsigned int calls;
	double lastMs;
	unsigned int sig[9];
};
static unsigned int
vehLogStrHash(const char *s)
{
	unsigned int h = 2166136261u;	// FNV-1a
	if(!s) return h;
	for(; *s; ++s){
		h ^= (unsigned char)*s;
		h *= 16777619u;
	}
	return h;
}
static bool
vehLogSigChanged(const unsigned int *prev, const unsigned int *cur, int n)
{
	return memcmp(prev, cur, (size_t)n * sizeof(unsigned int)) != 0;
}

// Exit receipt for the pass that runs right after the vehicle draw: the
// stored shadow decals (CShadows::RenderStoredShadows) read exactly these
// states, so report the blend pair, zwrite, zfunc and the alpha test as EACH
// layer holds them. A persisting rw/driver/device split is the leak the
// applied[]-gated flush cannot repair (the device keeps the wrong value); a
// uniform wrong value is a leftover the next pass has to reset itself.
// One receipt per tag per 2 s, bounded change-only (see VEH_LOG_* above).
void
vehiclePipe_logExitState(const char *tag)
{
	if(!dbglog_throttle(tag))
		return;
	RwUInt32 rwZ = 0, rwVtx = 0, rwSrc = 0, rwDst = 0, rwFn = 0, rwRef = 0;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwRef);
	RwUInt32 drvZ = 0, drvVtx = 0, drvSrc = 0, drvDst = 0, drvFn = 0, drvRef = 0, drvOp = 0, drvZf = 0, drvAt = 0;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZ);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &drvVtx);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &drvDst);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &drvFn);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &drvRef);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &drvOp);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZf);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &drvAt);
	DWORD devZ = 0, devVtx = 0, devSrc = 0, devDst = 0, devFn = 0, devRef = 0, devOp = 0, devZf = 0, devAt = 0;
	DWORD s0c = 0, s0ca1 = 0, s0ca2 = 0, s0a = 0, s0aa1 = 0, s0aa2 = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devVtx);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &devRef);
		d3d9device->GetRenderState(D3DRS_BLENDOP, &devOp);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &devZf);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &devAt);
		// Stage 0 is the only stage the stored-shadow decal uses, and the
		// pass authors NO stage state itself (gta-reversed Shadows.cpp:770-777
		// sets render states only) - it inherits the colour/alpha ops of the
		// last draw. Reading them here is the one column the old receipt
		// could not see.
		d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &s0c);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &s0ca1);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG2, &s0ca2);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &s0a);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &s0aa1);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG2, &s0aa2);
	}
	// Change-only gate: an identical exit tuple (the common idle/steady state)
	// no longer reprints every throttle window; a tuple change, the first 4
	// receipts per tag and the 60 s heartbeat still print the same two lines.
	{
		static VehExitLogGate s_exitGates[VEH_LOG_EXIT_SLOTS];
		const unsigned int h = vehLogStrHash(tag);
		VehExitLogGate *g = NULL;
		for(int i = 0; i < VEH_LOG_EXIT_SLOTS; i++){
			if(s_exitGates[i].used && s_exitGates[i].tagHash == h){ g = &s_exitGates[i]; break; }
		}
		if(!g){
			for(int i = 0; i < VEH_LOG_EXIT_SLOTS; i++){
				if(!s_exitGates[i].used){
					g = &s_exitGates[i];
					g->used = true;
					g->tagHash = h;
					g->calls = 0;
					g->lastMs = 0.0;
					memset(g->sig, 0, sizeof(g->sig));
					break;
				}
			}
		}
		if(!g)
			return;	// gate table full (only 3 call sites exist) - stay silent
		const unsigned int cur[VEH_LOG_EXIT_FIELDS] = {
			(unsigned)rwZ, (unsigned)rwVtx, (unsigned)rwSrc, (unsigned)rwDst,
			(unsigned)rwFn, (unsigned)rwRef,
			(unsigned)drvZ, (unsigned)drvVtx, (unsigned)drvSrc, (unsigned)drvDst,
			(unsigned)drvFn, (unsigned)drvRef, (unsigned)drvOp, (unsigned)drvZf, (unsigned)drvAt,
			(unsigned)devZ, (unsigned)devVtx, (unsigned)devSrc, (unsigned)devDst,
			(unsigned)devFn, (unsigned)devRef, (unsigned)devOp, (unsigned)devZf, (unsigned)devAt,
			(unsigned)s0c, (unsigned)s0ca1, (unsigned)s0ca2,
			(unsigned)s0a, (unsigned)s0aa1, (unsigned)s0aa2
		};
		g->calls++;
		const double now = perfNow();
		const bool changed = g->calls > (unsigned)VEH_LOG_FIRST &&
			vehLogSigChanged(g->sig, cur, VEH_LOG_EXIT_FIELDS);
		const bool want = (g->calls <= (unsigned)VEH_LOG_FIRST) || changed ||
			(g->lastMs == 0.0) ||
			(now - g->lastMs) >= (double)VEH_LOG_HEARTBEAT_MS;
		if(!want)
			return;
		memcpy(g->sig, cur, sizeof(g->sig));
		g->lastMs = now;
	}
	dbglog("[VehExit] %s | rw(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u) | "
	       "drv(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u zf=%u at=%u) | "
	       "dev(z=%u vtx=%u src=%u dst=%u fn=%u ref=%u op=%u zf=%u at=%u)",
	       tag,
	       (unsigned)rwZ, (unsigned)rwVtx, (unsigned)rwSrc, (unsigned)rwDst,
	       (unsigned)rwFn, (unsigned)rwRef,
	       (unsigned)drvZ, (unsigned)drvVtx, (unsigned)drvSrc, (unsigned)drvDst,
	       (unsigned)drvFn, (unsigned)drvRef, (unsigned)drvOp, (unsigned)drvZf, (unsigned)drvAt,
	       (unsigned)devZ, (unsigned)devVtx, (unsigned)devSrc, (unsigned)devDst,
	       (unsigned)devFn, (unsigned)devRef, (unsigned)devOp, (unsigned)devZf, (unsigned)devAt);
	dbglog("[VehExit] %s | s0(colorop=%lu carg1=%lu carg2=%lu alphaop=%lu aarg1=%lu aarg2=%lu)",
	       tag, (unsigned long)s0c, (unsigned long)s0ca1, (unsigned long)s0ca2,
	       (unsigned long)s0a, (unsigned long)s0aa1, (unsigned long)s0aa2);
}

// Cleanup: unbind shaders, textures, disable TSS
void vehiclePipe_cleanup()
{
	RwD3D9SetVertexShader(NULL);
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTexture(NULL, 2);
	// Unbind sampler 3 too (IBL/env bind) — the sampler-state resets below
	// only touch addressing/filtering, they do not release the texture.
	RwD3D9SetTexture(NULL, 3);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	// Reset sampler 3 states (IBL sampler)
	if(d3d9device){
		d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	}else
		vehNoDevice("VehCleanup");
	// Unbind sampler 4 (normal buffer), 5 (forward+ index), 6 (BP env cube).
	if(d3d9device)
		d3d9device->SetTexture(6, NULL);
	RwD3D9SetTexture(NULL, 4);
	RwD3D9SetTexture(NULL, 5);
	if(d3d9device){
		d3d9device->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(5, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(5, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
		d3d9device->SetSamplerState(5, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(5, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(6, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(6, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(6, D3DSAMP_ADDRESSW, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(6, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(6, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(6, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
	}
}

// NULL-shader bind guards (same pattern as buildingPipe). makePS/makeVS leave
// the handle NULL when the resource load or shader creation fails; binding
// NULL silently drops the mesh to fixed function while this file keeps
// uploading shader constants -> flat/white output. Every shader bind in this
// file goes through these: a present handle binds exactly as before; a
// missing PS falls back to the generic simple shader; a missing VS reports
// false so the caller can skip the draw that needs it. Throttled per tag.
bool
vehBindVS(void *vs, const char *tag)
{
	if(vs){
		RwD3D9SetVertexShader(vs);
		return true;
	}
	if(dbglog_throttle(tag))
		dbglog("[VEHICLE] %s: vertex shader NULL -> draw skipped", tag);
	return false;
}

void *
vehBindPS(void *ps, const char *tag)
{
	if(ps){
		RwD3D9SetPixelShader(ps);
		return ps;
	}
	if(simplePS)
		RwD3D9SetPixelShader(simplePS);
	if(dbglog_throttle(tag))
		dbglog("[VEHICLE] %s: pixel shader NULL -> %s", tag,
		       simplePS ? "simplePS fallback" : "no bind");
	return simplePS;
}

// ===========================================================================
// PERF2: per-callback bind/constant dedupe
// ---------------------------------------------------------------------------
// A vehicle atomic is a batch of meshes that share most of their D3D9 state:
// consecutive material groups usually bind the same VS/PS pair, the same
// stage-0/1/2 textures and upload the same c22/c23 pair through pipeUploadPBR.
// Re-issuing an identical handle/value is pure driver overhead, so callbacks
// track the LAST value they themselves set and skip exact repeats.
//
// The tracker is LOCAL to one callback invocation: it starts empty, so the
// registers/handles a previous callback (or another pipeline) left behind can
// never be mistaken for ours. Every writer of a tracked slot inside the
// callback must go through these helpers (or the invalidate call) - otherwise
// a skip could keep a stale value. State shields/restores are untouched: this
// only drops writes that are byte-identical to the previous ones.
// ===========================================================================

void vehDedupeInit(VehBindDedupe *d)
{
	memset(d, 0, sizeof(*d));
}

// ===========================================================================
// [VehSamp] paint-path sampler guard
// ---------------------------------------------------------------------------
// RW's SetTexture only pushes the RASTER; the per-stage sampler tuple
// (MIN/MAG/MIP filter + ADDRESS U/V) is device-global and inherited from
// whatever pass ran last: Im2D/HUD sprites force POINT, the postfx passes
// force POINT/NONE on the stages they sample, the legacy env FX branches push
// WRAP through the rw cache. A POINT member magnifies a small vehicle
// texture into visible blocks; WRAP folds the reflection capture at its edges
// (the golden block patches on the body follow exactly these two).
//
// Policy per stage:
//   s0 diffuse - force LINEAR filters only. The addressing stays the asset's:
//                material UVs may tile legitimately, so WRAP can be correct.
//   s1 env     - force LINEAR filters + CLAMP. reflectionTex itself is a CLAMP
//   s2 mask      asset and the mask UVs are saturated, so WRAP is never right
//                on the reflection chain.
// The IBL stage (s3) is not routed through here - its raw binds in the Env cb
// already force CLAMP/LINEAR via vehForceEnvSampler.
//
// Read back first, write only the members that differ, and print one [VehSamp]
// receipt (2 s throttle) with the tuple that was there. Verified at most once
// per stage per frame: sampler state is a per-PASS property and the paint path
// re-binds its stages for every mesh, so a per-mesh read-back would cost five
// COM calls per stage per mesh to re-check a value the previous mesh verified.
// ===========================================================================
bool vehPaintSamplerGuard(int stage, const char *texName)
{
	if(!d3d9device || stage < 0 || stage > 2)
		return false;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	static unsigned int s_guardFrame[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
	if(s_guardFrame[stage] == frame)
		return false;
	s_guardFrame[stage] = frame;
	VehSamplerState was;
	vehSamplerGet(stage, &was);
	if(!was.valid)
		return false;
	const DWORD wantU = (stage == 0) ? was.addrU : (DWORD)D3DTADDRESS_CLAMP;
	const DWORD wantV = (stage == 0) ? was.addrV : (DWORD)D3DTADDRESS_CLAMP;
	IDirect3DDevice9 *dev = d3d9device;
	bool wrote = false;
	if(was.min != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.mag != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.mip != D3DTEXF_LINEAR){ dev->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); wrote = true; }
	if(was.addrU != wantU){ dev->SetSamplerState(stage, D3DSAMP_ADDRESSU, wantU); wrote = true; }
	if(was.addrV != wantV){ dev->SetSamplerState(stage, D3DSAMP_ADDRESSV, wantV); wrote = true; }
	if(wrote && dbglog_throttle("VehSamp")){
		// Change-only gate: the same sampler repair tuple repeats every
		// throttle window (the tuple is re-leaked by other passes each frame);
		// first 4 receipts, tuple/name changes and a 60 s heartbeat print the
		// unchanged line. Name is compared by hash (no pointer copied).
		static VehSampLogGate s_sampGate;
		const unsigned int cur[9] = {
			(unsigned)stage,
			(unsigned)was.min, (unsigned)was.mag, (unsigned)was.mip,
			(unsigned)was.addrU, (unsigned)was.addrV,
			(unsigned)wantU, (unsigned)wantV,
			vehLogStrHash(texName)
		};
		s_sampGate.calls++;
		const double now = perfNow();
		const bool changed = s_sampGate.calls > (unsigned)VEH_LOG_FIRST &&
			vehLogSigChanged(s_sampGate.sig, cur, 9);
		const bool want = (s_sampGate.calls <= (unsigned)VEH_LOG_FIRST) || changed ||
			(s_sampGate.lastMs == 0.0) ||
			(now - s_sampGate.lastMs) >= (double)VEH_LOG_HEARTBEAT_MS;
		if(want){
			memcpy(s_sampGate.sig, cur, sizeof(s_sampGate.sig));
			s_sampGate.lastMs = now;
			dbglog("[VehSamp] s%d tex='%s' was min=%d mag=%d mip=%d addr=%d/%d -> min=%d mag=%d mip=%d addr=%d/%d",
				stage, texName ? texName : "",
				(int)was.min, (int)was.mag, (int)was.mip, (int)was.addrU, (int)was.addrV,
				(int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR,
				(int)wantU, (int)wantV);
		}
	}
	return wrote;
}

// Same normalization as pipeSetTexture(): NULL binds the white texture.
// A texture without a raster is as unsampleable as NULL - bind white rather
// than leave the previous mesh's stage binding in place.
void vehDedupeTexture(VehBindDedupe *d, RwTexture *t, int stage)
{
	if(stage < 0 || stage >= 3)
		return;	// VehBindDedupe::tex tracks stages 0-2 only
	if(t && !t->raster)
		t = NULL;
	// gpWhiteTexture is a game global that can itself be NULL or rasterless
	// (texdb.cpp): a rasterless texture binds NULL in RwD3D9SetTexture exactly
	// like NULL, so it is only a usable fallback when its raster is resolved.
	// When neither is sampleable, bind is NULL (honest unbind) and the name
	// in the sampler receipt is empty.
	RwTexture *bind = t ? t
		: ((gpWhiteTexture && gpWhiteTexture->raster) ? gpWhiteTexture : NULL);
	// Guard runs even on a dedupe skip: the sampler tuple is per STAGE, not
	// per texture - another pass can move it while this stage keeps its bind.
	vehPaintSamplerGuard(stage, bind ? bind->name : "");
	if(d->tex[stage] == bind){ d->texSkip++; return; }
	RwD3D9SetTexture(bind, stage);
	d->tex[stage] = bind;
}

bool vehDedupeVS(VehBindDedupe *d, void *vs, const char *tag)
{
	if(vs && d->vs == vs){ d->vsSkip++; return true; }
	bool ok = vehBindVS(vs, tag);
	if(ok)
		d->vs = vs;
	return ok;
}

void *vehDedupePS(VehBindDedupe *d, void *ps, const char *tag)
{
	if(ps && d->ps == ps){ d->psSkip++; return ps; }
	void *bound = vehBindPS(ps, tag);
	d->ps = bound;
	return bound;
}

// Re-sync after code outside this tracker swapped the PS (PipeChain classify
// forces its own shader and the caller restores ours right after the draw).
void vehDedupeForcePS(VehBindDedupe *d, void *ps)
{
	RwD3D9SetPixelShader(ps);
	d->ps = ps;
}

// c22/c23 dedupe: identical argument tuples upload identical bytes.
void vehDedupePBR(VehBindDedupe *d, float glossiness, float specular,
                         float c22_3, float c22_4, float c23_1, float c23_2, float c23_3)
{
	float v[7] = { glossiness, specular, c22_3, c22_4, c23_1, c23_2, c23_3 };
	if(d->pbrValid && memcmp(d->pbr, v, sizeof(v)) == 0){ d->pbrSkip++; return; }
	pipeUploadPBR(glossiness, specular, c22_3, c22_4, c23_1, c23_2, c23_3);
	memcpy(d->pbr, v, sizeof(v));
	d->pbrValid = true;
}

// Throttled summary (2 s dbglog interval): skips accumulated across callbacks.
// The frame gate keeps the throttle lock (dbglog_throttle takes a critical
// section) to at most one attempt per frame, and the zero check skips it
// entirely while nothing has been deduped since the last summary.
void vehDedupeLog(const VehBindDedupe *d, const char *tag)
{
	static unsigned int accVS, accPS, accTex, accPBR;
	static unsigned int lastFrame = ~0u;
	accVS += d->vsSkip;
	accPS += d->psSkip;
	accTex += d->texSkip;
	accPBR += d->pbrSkip;
	if((accVS | accPS | accTex | accPBR) == 0)
		return;
	unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(frame == lastFrame)
		return;
	lastFrame = frame;
	if(!dbglog_throttle("veh_dedupe"))
		return;
	dbglog("[VehPerf] %s dedupe skips: vs=%u ps=%u tex=%u pbr=%u", tag, accVS, accPS, accTex, accPBR);
	accVS = accPS = accTex = accPBR = 0;
}

// FX additive blend pass: sets states, renders, restores.
// Three-layer doctrine (rw cache L1 + RwD3D9SetRenderState L2 + device L3):
// this pass used to poke ONLY the rw cache, so an applied[]-gated no-op could
// leave the DEVICE on the previous mesh's blend/alpha while the cache claimed
// ONE/ONE, and it left rwRENDERSTATEVERTEXALPHAENABLE=TRUE behind for every
// later mesh on the same atomic. Every state is forced through all three
// layers, and the per-mesh VERTEXALPHA value is snapshotted and restored.
void vehiclePipe_fxAdditiveBlend(RxD3D9ResEntryHeader *header,
	RxD3D9InstanceData *data, const VehicleRenderState *state)
{
	// setupMaterial (called immediately before this per mesh) set the rw-side
	// VERTEXALPHA state; capture it so the additive pass can hand it back.
	RwUInt32 savedVtxAlpha = FALSE;
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha);

	// Z depth state is zstate.h's: capture the entry triple before forcing
	// ZWRITE off, and restore it in the __finally fence below. The
	// rwRENDERSTATEZWRITEENABLE write stays - that is layer 1 (rw cache) and
	// the module has no rw-cache API.
	ZState zEntry;
	ZState_Save(&zEntry);

	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	ZState_ForceZWrite(FALSE, "veh_fxAdd");
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, (RwUInt32)D3DBLEND_ONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, (RwUInt32)D3DBLEND_ONE);
	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)0);
	RwD3D9SetRenderState(D3DRS_FOGCOLOR, 0);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
		d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
		d3d9device->SetRenderState(D3DRS_FOGCOLOR, 0);
	}

	// Fenced draw: the Z hand-back below runs on the normal return AND on a
	// fault (the exception keeps unwinding afterwards).
	__try {
		D3D9Render(header, data);
	} __finally {
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)state->zwrite);
		ZState_Restore(&zEntry, "veh_fxAdd");
	}

	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)state->fog);
	RwD3D9SetRenderState(D3DRS_FOGCOLOR, (RwUInt32)state->fog);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)state->src);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(state->src, D3DBLEND_SRCALPHA));
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)state->dst);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(state->dst, D3DBLEND_INVSRCALPHA));
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)state->alphafunc);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)state->alphafunc));
	// ALPHATESTENABLE was raw-forced TRUE above; hand back the EXACT cb-entry
	// value (layer 2 snapshot taken in vehiclePipe_saveRenderState, pre-seeded
	// TRUE so a failed Get still restores the canonical value). The alpha-test
	// FUNCTION restored above is the authority, but the enable is still read by
	// the next pass (glass/lens blends and cutout tests), so an entry state of
	// "alpha test disabled" must be restored, not replaced by TRUE. The default
	// path (entry TRUE) is byte-identical to the old hard-coded TRUE hand-back.
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, (RwUInt32)state->alphatestenable);
	// Close the VERTEXALPHA=TRUE leak through all three layers (L1 read back
	// per mesh; L2 is what D3D9RenderDual's gate reads).
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)savedVtxAlpha);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, savedVtxAlpha ? TRUE : FALSE);
	// TEXTUREADDRESS: the env branches (PS2 cb :929/:944, spec cb :1081/
	// :1092) pushed rwTEXTUREADDRESSWRAP through the rw cache before this
	// pass and nothing else ever restored it — the WRAP leaked past the
	// callback into every later pass. No D3DRS counterpart exists (L2 N/A),
	// so restore L1 (cache) and L3 (device sampler addressing, stages 0-2:
	// 0 diffuse, 1 env, 2 spec) to the cb-entry snapshot. Idempotent for
	// callers that never set WRAP (restores what was already there).
	// legacyFaithful (V15): skip the sampler-addressing restore (the
	// PS2-ref never restored rwTEXTUREADDRESSWRAP). V4 is already exact in
	// this tree: ALPHATESTENABLE is handed back as the cb-entry value
	// (state->alphatestenable, restored above/on the device below) - no
	// hard-coded TRUE hand-back remains here.
	if(!vehLegacyFaithful())
		vehiclePipe_restoreTextureAddress(state);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_SRCBLEND, vehiclePipe_blendToD3D(state->src, D3DBLEND_SRCALPHA));
		d3d9device->SetRenderState(D3DRS_DESTBLEND, vehiclePipe_blendToD3D(state->dst, D3DBLEND_INVSRCALPHA));
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)state->alphafunc));
		d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, state->alphatestenable);
		d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, savedVtxAlpha ? TRUE : FALSE);
		d3d9device->SetRenderState(D3DRS_TEXTUREFACTOR, state->texturefactor);
		// D3DRS_FOGCOLOR was forced to 0 on this layer (L3) above, not only
		// through the rw cache; the restore wrote L1+L2 only, so the raw device
		// kept fogcolor=0 until the next applied[] flush. Hand the entry value
		// back to the device too (same as the building twin, 1868).
		d3d9device->SetRenderState(D3DRS_FOGCOLOR, (DWORD)state->fog);
	}
	// [VehState] hand-back receipt (2 s throttle, diff-gated, one line): the FX
	// pass forces {at=TRUE, vtxalpha=TRUE, zwrite=FALSE, blend=ONE/ONE, fog=0}
	// and restores the cb-entry snapshot. Emitted only when the handed-back
	// ALPHATESTENABLE / VERTEXALPHA / ZWRITE differ from the forced tuple, with
	// the entry value next to the forced one - one line names which state
	// changed hands and what the next mesh/pass inherits.
	if((state->alphatestenable != TRUE || savedVtxAlpha == FALSE || state->zwrite == 0)
	   && dbglog_throttle("VehStateFxAdd"))
		dbglog("[VehState] handback frame=%u at=%u(forced 1) vtx=%u(forced 1) zwrite=%u(forced 0) "
		       "src=%d dst=%d fn=%d fog=%d",
		       (unsigned)RWSRCGLOBAL(renderFrame), (unsigned)state->alphatestenable,
		       (unsigned)savedVtxAlpha, state->zwrite,
		       state->src, state->dst, state->alphafunc, state->fog);
}

// ===========================================================================
// [VehIV] / [VehIVstate] / [VehIVpost] / [FrameTail] receipts
// (postfxDumpDebug only, bounded)
// ---------------------------------------------------------------------------
// Every silent-vanish run ended with exactly ONE [VehIV] line - the last log
// entry before D3D9RenderDual in the CAR_GTAIV path. The receipt used to be
// dbglog_throttle'd (2 s), so it could only ever appear once and said nothing
// about the draw that died. These receipts are indexed instead: the first 60
// IV draws (and callbacks) log, then every 60th, so a run records the draw
// sequence around the death without unbounded growth.
//   [VehIVstate] raw device state bound at the receipt (VS/PS, s0-s3, blend/
//                z, stage-0 ops) - the state the draw dies with.
//   [VehIV]      the existing constant/material readback (fields unchanged).
//   [VehIVpost]  emitted only if D3D9RenderDual RETURNED, with QPC ticks.
//   [FrameTail]  last statement of the callback, with QPC ticks since entry.
// ===========================================================================
unsigned int s_vehIvDrawNo = 0;	// IV draws seen (receipt index)
static unsigned int s_vehIvCbNo = 0;	// PS2 callback entries (tail index)
bool vehIvReceiptWant(unsigned int n)
{
	return n < 60u || (n % 60u) == 0u;
}

void vehIvFrameTail(const void *atomic, LONGLONG qpc0)
{
	LARGE_INTEGER q1;
	QueryPerformanceCounter(&q1);
	unsigned int idx = s_vehIvCbNo++;
	if(vehIvReceiptWant(idx))
		dbglog("[FrameTail] n=%u frame=%u atomic=%p ticks=%lld",
		       idx, RWSRCGLOBAL(renderFrame), atomic,
		       (long long)(q1.QuadPart - qpc0));
}

// ===========================================================================
// Frame-constant PBR upload cache (lag fix)
// ---------------------------------------------------------------------------
// EnvPBR runs once per vehicle ATOMIC and re-sent constants that only change
// per frame or per camera: the PS directional-light block (c5-c18), the eye
// position (VS c34) and the view rotation (PS c25-c27). D3D9 constants are
// device-global and every atomic in the same frame wants the same values, so
// one upload per frame is enough.
//
// A cached block is reused ONLY when frame counter, camera/light object and
// the full source-value bytes match. Material/texture-derived constants are
// never cached here. PS c2 (eye) is deliberately NOT cached: the same register
// is also used for fog/water values by other callbacks. Device reset drops the
// cache (ReleaseVehiclePipeCaches).


PbrConstCacheEntry s_pbrConstCache[PBRC_COUNT];
unsigned int s_pbrConstUploads = 0;
unsigned int s_pbrConstReused = 0;

// true => identical block already uploaded this frame, caller skips upload.
bool pbrConstReuse(int id, unsigned int frame, const void *object, int aux,
                          const float *values, int count)
{
	PbrConstCacheEntry &e = s_pbrConstCache[id];
	if(e.valid && e.frame == frame && e.object == object && e.aux == aux &&
	   e.count == count && (count == 0 || memcmp(e.values, values, count * sizeof(float)) == 0)){
		s_pbrConstReused++;
		return true;
	}
	e.valid = true;
	e.frame = frame;
	e.object = object;
	e.aux = aux;
	e.count = count;
	if(count > 0)
		memcpy(e.values, values, count * sizeof(float));
	s_pbrConstUploads++;
	return false;
}

// Fingerprint of everything the PS light block uploads: sun colour + world
// direction + extra directional light count. Light values change per frame
// (timecycle), which the frame counter already covers; the values themselves
// catch a mid-frame change or a different pDirect object.
int pbrLightFingerprint(float *v)
{
	extern RpLight *&pDirect;
	int n = 0;
	if(pDirect){
		v[n++] = pDirect->color.red;
		v[n++] = pDirect->color.green;
		v[n++] = pDirect->color.blue;
		RwFrame *f = RpLightGetFrame(pDirect);
		RwV3d at = { 0.0f, 0.0f, 0.0f };
		if(f && RwFrameGetLTM(f))
			at = RwFrameGetLTM(f)->at;
		v[n++] = at.x;
		v[n++] = at.y;
		v[n++] = at.z;
	}else{
		for(int i = 0; i < 6; i++)
			v[n++] = -1.0f;
	}
	v[n++] = (float)NumExtraDirLightsInWorld;
	return n;
}

// [PBRConst] receipt: one line per ~10 s window per tag (was: one line per
// 600 calls - that ran at ~4.2k VehEnvPBR lines in a 9-minute session).
// blocks_uploaded/blocks_reused are the WINDOW totals; the field names
// (frame=, blocks_uploaded=, blocks_reused=) are unchanged for grep parity.
// Logging only: the counters are still accumulated by pbrConstReuse() and
// reset here exactly as before, just on the time window instead of the call
// count.
void pbrConstLog(const char *tag)
{
	static double s_lastMs = 0.0;
	const double now = perfNow();
	if(s_lastMs != 0.0 && now - s_lastMs < 10000.0)
		return;
	s_lastMs = now;
	if(s_pbrConstUploads == 0 && s_pbrConstReused == 0)
		return;
	dbglog("[PBRConst] %s frame=%u blocks_uploaded=%u blocks_reused=%u", tag,
	       RWSRCGLOBAL(renderFrame), s_pbrConstUploads, s_pbrConstReused);
	s_pbrConstUploads = s_pbrConstReused = 0;
}

// [VehPaint] bounded receipt: the first 8 opaque-PBR paint draws of a frame
// print every colour source the tan/blue/blocky report can come from, so one
// capture splits the causes by evidence instead of by guess:
//   matCol - the carcols/paint colour the PS receives: linear (post pow 2.2,
//            the value F0/reflTint are built from) AND the raw source bytes.
//            A warm "white" here is the one term that can land exactly on
//            (0.8,0.7,0.5) after the gamma upload;
//   env    - coverage intensity (c3.x), carcols shine (c1.w), mask gate
//            (c20.w) and the reflTint the PS builds from matCol;
//   ibl    - IBL ambient weight (c20.x) and whether s3 was bound (c46.y);
//   sky    - c28 (skyTop rgb + skyReflect strength) - the blue source;
//   amb    - timecycle ambient (PS c24) the VS bakes into IN.color - the
//            warm source;
//   s0..s3 - the bound texture dimensions and the LIVE sampler tuple at draw
//            time: a POINT member is a blocky source whatever the texture
//            resolution is. s0 diffuse / s1 env / s2 mask (or spec map in the
//            legacy spec cb) / s3 IBL - dims are read from the DEVICE, so an
//            unbound stage reports 0x0 instead of the owning global's size.
// Bounded twice: at most 8 lines per frame, and the budget re-arms only when
// the "VehPaint" 2 s throttle fires on a new frame.
// Dims of the texture actually bound on a sampler stage (0 when unbound).
// Read from the DEVICE, not from the owning RwTexture/IDirect3DTexture9 global:
// a stage can be unbound while the global still exists (indoors s3), and the
// receipt must report what the shader would sample, not what could be bound.
static void vehBoundTextureSize(int stage, int *w, int *h)
{
	*w = *h = 0;
	if(!d3d9device)
		return;
	IDirect3DBaseTexture9 *base = NULL;
	__try {
		if(SUCCEEDED(d3d9device->GetTexture(stage, &base)) && base){
			// GetType() is on the base interface and is the exact test
			// QueryInterface(IID_IDirect3DTexture9) performed, so a plain
			// texture (not a cube/volume texture) is the only case that reads
			// a level desc. The downcast is safe: IDirect3DTexture9 derives
			// from IDirect3DBaseTexture9 and the runtime type is verified.
			if(base->GetType() == D3DRTYPE_TEXTURE){
				IDirect3DTexture9 *tex = static_cast<IDirect3DTexture9*>(base);
				D3DSURFACE_DESC desc;
				if(SUCCEEDED(tex->GetLevelDesc(0, &desc))){
					*w = (int)desc.Width;
					*h = (int)desc.Height;
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// receipt probe only - swallow device fault, still release ref below
	}
	if(base)
		base->Release();
}

void vehPaintReceipt(const char *texName, const RwRGBAReal &matCol,
                            const RwRGBA &matColSrc, float envEff, float shine,
                            int maskOn, float iblWeight, int iblBound,
                            const float *sky, const float *amb,
                            float metallicness)
{
	static unsigned int s_frame = 0xFFFFFFFFu;
	static int s_draw = 0;
	static bool s_arm = false;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_frame){
		s_frame = frame;
		s_draw = 0;
		s_arm = dbglog_throttle("VehPaint");
	}
	if(!s_arm || s_draw >= 8)
		return;
	const int draw = s_draw++;

	VehSamplerState ss[4];
	int tw[4], th[4];
	for(int i = 0; i < 4; i++){
		vehSamplerGet(i, &ss[i]);
		vehBoundTextureSize(i, &tw[i], &th[i]);
	}
	// reflTint the PS builds for the env sample: lerp(white, matCol,
	// 0.5*(1-metallicness)) - repeated so the receipt shows the tint that
	// actually multiplies the env, not just its inputs.
	const float tintMix = 0.5f * (1.0f - metallicness);
	const float tintR = 1.0f + (matCol.red   - 1.0f) * tintMix;
	const float tintG = 1.0f + (matCol.green - 1.0f) * tintMix;
	const float tintB = 1.0f + (matCol.blue  - 1.0f) * tintMix;

	dbglog("[VehPaint] frame=%u draw=%d tex='%s' matCol=(%.3f,%.3f,%.3f) src=(%u,%u,%u,%u) "
	       "env=(tint=%.2f,%.2f,%.2f eff=%.2f shine=%.2f mask=%d) ibl=(w=%.2f bound=%d) "
	       "sky=(%.2f,%.2f,%.2f str=%.2f) amb=(%.2f,%.2f,%.2f) "
	       "s0=%dx%d[f=%lu/%lu/%lu a=%lu/%lu] s1=%dx%d[f=%lu/%lu/%lu a=%lu/%lu] "
	       "s2=%dx%d[f=%lu/%lu/%lu a=%lu/%lu] s3=%dx%d[f=%lu/%lu/%lu a=%lu/%lu]",
	       frame, draw, texName ? texName : "",
	       matCol.red, matCol.green, matCol.blue,
	       (unsigned)matColSrc.red, (unsigned)matColSrc.green,
	       (unsigned)matColSrc.blue, (unsigned)matColSrc.alpha,
	       tintR, tintG, tintB, envEff, shine, maskOn,
	       iblWeight, iblBound,
	       sky[0], sky[1], sky[2], sky[3],
	       amb[0], amb[1], amb[2],
	       tw[0], th[0], (unsigned long)ss[0].min, (unsigned long)ss[0].mag, (unsigned long)ss[0].mip,
	       (unsigned long)ss[0].addrU, (unsigned long)ss[0].addrV,
	       tw[1], th[1], (unsigned long)ss[1].min, (unsigned long)ss[1].mag, (unsigned long)ss[1].mip,
	       (unsigned long)ss[1].addrU, (unsigned long)ss[1].addrV,
	       tw[2], th[2], (unsigned long)ss[2].min, (unsigned long)ss[2].mag, (unsigned long)ss[2].mip,
	       (unsigned long)ss[2].addrU, (unsigned long)ss[2].addrV,
	       tw[3], th[3], (unsigned long)ss[3].min, (unsigned long)ss[3].mag, (unsigned long)ss[3].mip,
	       (unsigned long)ss[3].addrU, (unsigned long)ss[3].addrV);
}
