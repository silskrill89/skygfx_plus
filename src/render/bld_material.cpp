#include "bld_material.h"
#include "bld_receipts.h"

// D3DSAMP_MIPMAPLODBIAS is a float bit pattern carried in a DWORD state.
static float
bldBiasFloat(DWORD bits)
{
	float f;
	memcpy(&f, &bits, sizeof(f));
	if(!(f == f))
		return 0.0f;	// NaN -> 0, never poison a receipt
	return f;
}

// Sampleable-texture test, shared by the bind path and the stage-0 probe.
// RwD3D9SetTexture resolves tex->raster, so a texture WITHOUT a raster binds
// NULL - the shader then samples an unbound stage and the mesh renders black
// (the D4/D5 black billboard/sign class; vehicle twin vehMaterialTexMissing,
// ped twin chars_PedStage0Resync). gpWhiteTexture is a game global that can
// itself be NULL or rasterless (texdb.cpp documents both), so the fallback
// needs the same test before it is trusted.
bool
bldTextureMissing(const RwTexture *tex)
{
	return tex == NULL || tex->raster == NULL;
}

RwTexture *
bldWhiteTexture(void)
{
	return bldTextureMissing(gpWhiteTexture) ? NULL : gpWhiteTexture;
}
// Effective texture a bind really puts on the stage. A texture is only usable
// when BOTH its rw raster and that raster's D3D9 texture resolve:
// RwD3D9SetTexture resolves tex->raster, so a texture with a raster but no
// device texture binds NULL exactly like a rasterless one - the old test only
// looked at tex->raster and judged this class "healthy". The white fallback
// must pass the SAME test (gpWhiteTexture can be rasterless - texdb.cpp) or it
// is no fallback at all: NULL is then the honest answer and a stage-0 caller
// must skip the draw instead of sampling an unknown stage.
RwTexture *
bldEffectiveTexture(RwTexture *tex, IDirect3DTexture9 **d3dOut)
{
	IDirect3DTexture9 *d3d = (tex && tex->raster) ? TexAlpha_RasterToD3DTex(tex->raster) : NULL;
	if(d3d == NULL){
		tex = bldWhiteTexture();
		d3d = (tex && tex->raster) ? TexAlpha_RasterToD3DTex(tex->raster) : NULL;
		if(d3d == NULL)
			tex = NULL;
	}
	if(d3dOut)
		*d3dOut = d3d;
	return tex;
}
// Would stage 0 end up with NO texture bound for this material? Mirrors
// bldSetTexture: the material texture only when it fully resolves, the white
// fallback under the same test, otherwise nothing. An unbound stage samples
// black in every building shader.
bool
bldTexBindsNull(RwTexture *tex)
{
	return bldEffectiveTexture(tex, NULL) == NULL;
}

// =============================================================================
// Low-res sampler guard (block-grid overlay)
// -----------------------------------------------------------------------------
// s3 carries the IBL capture: a tiny probe (~480x270) stretched across the
// whole screen. s1 (env map) and s2 (reflection mask / detail) can be small
// rasters too. Sampled with POINT filtering, every screen pixel snaps to one
// texel of the source - the hard block grid whose cell size equals the probe
// texel size - and WRAP folds the probe edges. D3D9's default sampler state is
// POINT/POINT/POINT + WRAP, and MIPFILTER is the member no site in this file
// ever set: MIN/MAG alone do NOT smooth a mipmapped probe (the mip level is
// still picked with POINT and changes in whole-texel steps).
//
// The device is the authority (same doctrine as the texture dedupe): every
// guard reads the live sampler tuple first, writes only what differs, and
// prints ONE '[BldIblSamp]' receipt per distinct observed tuple. The receipt
// dedupe is the throttle - bounded by the number of distinct tuples, not by
// frame count - so a single run proves what each stage actually sampled.
// =============================================================================

// Per-callback sampler generation cache (perf #3). Bumped when raw
// bind/writer paths invalidate texture/sampler identity so guards can skip
// redundant GetSamplerState/SetSamplerState work while the same callback
// owns the stage. Behavior-preserving: cache only confirms an already-
// canonical tuple or a previously-guarded s0 d3d; invalidation forces a
// real device read on the next check.
static unsigned int s_bldSamplerGen = 1;
static unsigned int s_bldS3CanonGen = 0;
static bool s_bldS3Canon = false;
static const void *s_bldS0MipD3d = NULL;
static unsigned int s_bldS0MipGen = 0;
static bool s_bldS0MipOk = false;

void
bldSamplerGet(int stage, BldSamplerState *s)
{
	// D3D9 defaults, pre-seeded so a failed Get never makes the caller log or
	// hand back garbage (same idiom as buildingPipe_saveRenderState).
	s->min = s->mag = s->mip = D3DTEXF_POINT;
	s->addrU = s->addrV = D3DTADDRESS_WRAP;
	s->bias = 0;
	s->valid = false;
	if(!d3d9device)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	s->valid =
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MINFILTER, &s->min)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MAGFILTER, &s->mag)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MIPFILTER, &s->mip)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, &s->bias)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_ADDRESSU, &s->addrU)) &&
		SUCCEEDED(dev->GetSamplerState(stage, D3DSAMP_ADDRESSV, &s->addrV));
}

void
bldSamplerSet(int stage, const BldSamplerState *s)
{
	if(!d3d9device || !s->valid)
		return;
	d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSU, s->addrU);
	d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSV, s->addrV);
	d3d9device->SetSamplerState(stage, D3DSAMP_MINFILTER, s->min);
	d3d9device->SetSamplerState(stage, D3DSAMP_MAGFILTER, s->mag);
	d3d9device->SetSamplerState(stage, D3DSAMP_MIPFILTER, s->mip);
	d3d9device->SetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, s->bias);
}

// Force LINEAR on all three filters (and CLAMP addressing when clampAddr) for
// one stage, log one receipt per distinct pre-state, and optionally report the
// pre-state to the caller so a callback-boundary bracket can restore it.
//
// Receipt volume is bounded three ways:
//  - the dedupe is a seen-SET over the full sampler+texture descriptor
//    (device texture pointer, level count, MIN/MAG/MIP filter, ADDRESSU/V),
//    not a last-only slot: the WRAP/CLAMP alternation that used to relog every
//    draw now hits the seen-set after its first appearance (bounded by the
//    descriptor space, not the frame count);
//  - the first 8 receipts per stage always print, and a descriptor that
//    really needs a write (real change) still prints once;
//  - one throttled sample line (5 s) keeps a live proof of the tuple in the
//    log even when the seen-set is full.
void
bldSamplerForceLinear(int stage, bool clampAddr, const char *tag, BldSamplerState *prevOut)
{
	BldSamplerState was;
	bldSamplerGet(stage, &was);
	if(prevOut)
		*prevOut = was;
	const DWORD wantU = clampAddr ? D3DTADDRESS_CLAMP : was.addrU;
	const DWORD wantV = clampAddr ? D3DTADDRESS_CLAMP : was.addrV;
	const bool need = was.min != D3DTEXF_LINEAR || was.mag != D3DTEXF_LINEAR
	               || was.mip != D3DTEXF_LINEAR
	               || was.addrU != wantU || was.addrV != wantV;
	if(need && d3d9device){
		d3d9device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
		if(clampAddr){
			d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			d3d9device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		}
	}
	if(!was.valid || stage < 0 || stage >= 6)
		return;
	// Full descriptor: what is on the device right now (texture identity,
	// its mip count, and the sampler tuple the guard observed).
	const void *boundTex = NULL;
	int levels = 0;
	if(d3d9device){
		IDirect3DBaseTexture9 *bt = NULL;
		if(SUCCEEDED(d3d9device->GetTexture(stage, &bt)) && bt){
			boundTex = (const void*)bt;
			levels = (int)bt->GetLevelCount();
			bt->Release();	// pointer identity kept, only the count read
		}
	}
	struct BldIblSampDesc {
		int stage;
		const void *tex;
		int levels;
		DWORD min, mag, mip, addrU, addrV;
	};
	static BldIblSampDesc s_seen[64];
	static int s_seenCount = 0;
	static unsigned s_stageLogged[6] = { 0, 0, 0, 0, 0, 0 };
	static DWORD s_lastSampleTick = 0;
	bool known = false;
	for(int i = 0; i < s_seenCount; i++){
		const BldIblSampDesc &k = s_seen[i];
		if(k.stage == stage && k.tex == boundTex && k.levels == levels
		   && k.min == was.min && k.mag == was.mag && k.mip == was.mip
		   && k.addrU == was.addrU && k.addrV == was.addrV){
			known = true;
			break;
		}
	}
	bool added = false;
	if(!known && s_seenCount < 64){
		BldIblSampDesc &k = s_seen[s_seenCount++];
		k.stage = stage; k.tex = boundTex; k.levels = levels;
		k.min = was.min; k.mag = was.mag; k.mip = was.mip;
		k.addrU = was.addrU; k.addrV = was.addrV;
		added = true;
	}
	const DWORD now = GetTickCount();
	const bool firstEight = s_stageLogged[stage] < 8;
	const bool periodic = s_lastSampleTick != 0
	                   && (DWORD)(now - s_lastSampleTick) >= 5000;
	// Emit: a new descriptor while the per-stage budget lasts, a descriptor
	// that really needed a write (real change), or the throttled sample.
	const bool emit = (added && (firstEight || need)) || periodic;
	if(!emit)
		return;
	if(added && firstEight)
		s_stageLogged[stage]++;
	if(periodic)
		s_lastSampleTick = now;
	else if(s_lastSampleTick == 0)
		s_lastSampleTick = now;
	dbglog("[BldIblSamp] %s s%d tex=%p levels=%d was min=%d mag=%d mip=%d addr=%d/%d -> "
	       "min=%d mag=%d mip=%d addr=%d/%d wrote=%d",
	       tag, stage, boundTex, levels, (int)was.min, (int)was.mag, (int)was.mip,
	       (int)was.addrU, (int)was.addrV,
	       (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR,
	       (int)wantU, (int)wantV, need ? 1 : 0);
}

// Stage-0 material sampler guard (dissection P7 D2: road/sidewalk foreground
// flat, ~6x flatter than the far road). The material walk binds the diffuse on
// s0 and MIPFILTER is the member no site ever set there either - D3D9's
// default is POINT - so a mipmapped diffuse jumps between mip levels in
// whole-texel steps even when MIN/MAG are LINEAR. The far road averages many
// texels per pixel, the foreground few: a POINT mip pick is exactly what
// flattens the near surface while the distance still looks filtered.
// Conservative by construction: the live tuple is read first and MIPFILTER is
// forced to LINEAR ONLY when the bound texture really has more than one mip
// level AND MIN and MAG are already LINEAR - an asset that asks for POINT
// keeps its look, and addressing is never touched. MIN/MAG are never written.
// One '[BldMatSamp]' receipt per distinct pre-state (dedupe = throttle, bounded
// by the tuple space, not by frame count) with wrote=0/1; the envelope's
// cb-entry tuple is handed to the caller once so the callback boundary can
// restore it (same discipline as the s3 BldSamplerState bracket).
void
bldSamplerGuardStage0Mip(IDirect3DTexture9 *d3d, const char *tag, const char *texName, BldSamplerState *entry)
{
	if(!entry)
		return;
	// Perf #3: skip redundant GetSamplerState when same d3d was already
	// guarded in this sampler generation and the entry tuple is already
	// captured. Miss path / texture change still takes the real read.
	if(d3d && s_bldS0MipD3d == (const void*)d3d && s_bldS0MipGen == s_bldSamplerGen
	   && s_bldS0MipOk && entry->valid)
		return;
	BldSamplerState was;
	bldSamplerGet(0, &was);
	// Only the FIRST stage-0 bind of the callback may capture the entry tuple:
	// after the guard has written, the live state is no longer the entry.
	if(!entry->valid)
		*entry = was;
	if(!was.valid)
		return;
	const int levels = d3d ? (int)d3d->GetLevelCount() : 0;
	const bool wrote = levels > 1
	                && was.min == D3DTEXF_LINEAR && was.mag == D3DTEXF_LINEAR
	                && was.mip != D3DTEXF_LINEAR;
	if(wrote && d3d9device)
		d3d9device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
	// Cache: this d3d's mip state is now compatible (linear or no-op case).
	s_bldS0MipD3d = (const void*)d3d;
	s_bldS0MipGen = s_bldSamplerGen;
	s_bldS0MipOk = true;
	// One receipt per distinct pre-state. The level count is part of the key:
	// the same sampler tuple means something different on a 1-level texture
	// (mip filter irrelevant) than on a mipmapped one (the D2 case).
	struct BldMatSampKey {
		DWORD min, mag, mip, bias, addrU, addrV;
		int levels;
	};
	static BldMatSampKey s_logged[32];
	static int s_loggedCount = 0;
	for(int i = 0; i < s_loggedCount; i++){
		const BldMatSampKey &k = s_logged[i];
		if(k.min == was.min && k.mag == was.mag && k.mip == was.mip
		   && k.bias == was.bias
		   && k.addrU == was.addrU && k.addrV == was.addrV
		   && k.levels == levels)
			return;
	}
	if(s_loggedCount < 32){
		BldMatSampKey &k = s_logged[s_loggedCount++];
		k.min = was.min; k.mag = was.mag; k.mip = was.mip;
		k.bias = was.bias;
		k.addrU = was.addrU; k.addrV = was.addrV; k.levels = levels;
	}
	dbglog("[BldMatSamp] %s s0 tex='%s' levels=%d was min=%d mag=%d mip=%d "
	       "bias=%.2f addr=%d/%d -> mip=%d wrote=%d",
	       tag, texName ? texName : "(none)", levels,
	       (int)was.min, (int)was.mag, (int)was.mip, bldBiasFloat(was.bias),
	       (int)was.addrU, (int)was.addrV,
	       (int)(wrote ? D3DTEXF_LINEAR : was.mip), wrote ? 1 : 0);
	// No [BldPbrTex] here: this guard runs on EVERY building variant (PS2/IV,
	// Xbox, Sphere, PBR) and has no PS/TAC/alpha/s1 context - the old call
	// passed the sampler tag ("mat0") in the ps field with invented
	// tac=-1/alphaDec=keep/s1=-, so an IV-preset run (buildingPipe=GTAIV, no
	// PBR callback at all) printed 16 "[BldPbrTex] ... ps=mat0" lines that
	// misattributed the legacy draws to the PBR route. The authoritative
	// [BldPbrTex] tuple is emitted by the PBR callback (buildingPipe.cpp,
	// bldLogPbrTex with the real mesh PS/TAC/alphaDec/s1); the stage-0
	// sampler pre-state already has its own [BldMatSamp] receipt above and the
	// legacy routes keep their [BldTex] per-texture receipt. The [BldMatSamp]
	// line above is what this guard reports.
	(void)d3d;
	(void)texName;
	(void)levels;
}

// =============================================================================
// Per-mesh s3 (IBL capture) sampler re-assert (Q27).
// -----------------------------------------------------------------------------
// The callback-level IBL bind (buildingPipe.cpp PBR cb) forces LINEAR/CLAMP on
// s3 ONCE per callback, but the observed tuple kept resetting to the D3D9
// defaults (min/mag/mip=POINT, addr=WRAP) ~40x per run (class-g-chroma-noise
// analysis §5 R5: "[BldIblSamp] ... was mip=0 addr=1/1"), i.e. some writer
// between the bind and a later mesh clobbered s3 again. Same doctrine as
// bldSamplerForceLinear / bldSamplerGuardStage0Mip: the device is the
// authority, the live tuple is read first, every member is written ONLY when
// it differs, and the receipt is bounded to the distinct pre-state space
// (seen-set 16, first 8 lines unconditional, one 5 s sample) so a per-mesh
// call cannot flood the log.
// =============================================================================
void
bldSamplerGuardS3(const char *tag, BldSamplerState *entry)
{
	// Perf #3: per-callback sampler-generation cache. If we already
	// confirmed s3 is canonical (LINEAR/LINEAR/LINEAR/CLAMP/CLAMP) for the
	// current sampler generation, skip 6 GetSamplerState + receipt work.
	// Invalidation (bldInvalidateTexture(s)/bldInvalidateTextures) bumps the
	// generation so the next call re-reads the device.
	if(s_bldS3Canon && s_bldS3CanonGen == s_bldSamplerGen){
		if(entry && !entry->valid){
			entry->min = entry->mag = entry->mip = D3DTEXF_LINEAR;
			entry->addrU = entry->addrV = D3DTADDRESS_CLAMP;
			entry->bias = 0;
			entry->valid = true;
		}
		return;
	}
	BldSamplerState was;
	bldSamplerGet(3, &was);
	if(entry && !entry->valid)
		*entry = was;
	if(!was.valid || !d3d9device)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	const bool needMin = was.min != D3DTEXF_LINEAR;
	const bool needMag = was.mag != D3DTEXF_LINEAR;
	const bool needMip = was.mip != D3DTEXF_LINEAR;
	const bool needU = was.addrU != D3DTADDRESS_CLAMP;
	const bool needV = was.addrV != D3DTADDRESS_CLAMP;
	const bool wrote = needMin || needMag || needMip || needU || needV;
	if(needMin) dev->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	if(needMag) dev->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	if(needMip) dev->SetSamplerState(3, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
	if(needU) dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	if(needV) dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	// After read/write the stage is canonical for this generation.
	s_bldS3Canon = true;
	s_bldS3CanonGen = s_bldSamplerGen;

	struct BldS3Key {
		DWORD min, mag, mip, bias, addrU, addrV;
	};
	static BldS3Key s_seen[16];
	static int s_seenCount = 0;
	static unsigned int s_lines = 0;
	static DWORD s_lastTick = 0;
	bool known = false;
	for(int i = 0; i < s_seenCount; i++){
		const BldS3Key &k = s_seen[i];
		if(k.min == was.min && k.mag == was.mag && k.mip == was.mip
		   && k.bias == was.bias && k.addrU == was.addrU && k.addrV == was.addrV){
			known = true;
			break;
		}
	}
	bool added = false;
	if(!known && s_seenCount < 16){
		BldS3Key &k = s_seen[s_seenCount++];
		k.min = was.min; k.mag = was.mag; k.mip = was.mip; k.bias = was.bias;
		k.addrU = was.addrU; k.addrV = was.addrV;
		added = true;
	}
	const DWORD now = GetTickCount();
	const bool periodic = s_lastTick != 0 && (DWORD)(now - s_lastTick) >= 5000;
	const bool emit = added || periodic;
	if(!emit)
		return;
	if(periodic)
		s_lastTick = now;
	else if(s_lastTick == 0)
		s_lastTick = now;
	if(added && s_lines < 8)
		s_lines++;
	dbglog("[BldIblSamp] %s s3 was min=%d mag=%d mip=%d bias=%.2f addr=%d/%d -> "
	       "min=%d mag=%d mip=%d addr=%d/%d wrote=%d",
	       tag ? tag : "pbr", (int)was.min, (int)was.mag, (int)was.mip,
	       bldBiasFloat(was.bias), (int)was.addrU, (int)was.addrV,
	       (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR, (int)D3DTEXF_LINEAR,
	       (int)D3DTADDRESS_CLAMP, (int)D3DTADDRESS_CLAMP, wrote ? 1 : 0);
}

// Memoised level-0 desc (fmt/w/h/levels) of a texture's D3D9 object. Direct
// mapped 32-slot, keyed on the full texture/raster/d3d identity so a streamed
// raster swap or a recreated device texture re-reads. Bounded device work: one
// GetLevelDesc + GetLevelCount per distinct identity.
void
bldTexDesc(RwTexture *tex, int *fmt, int *w, int *h, int *levels)
{
	if(fmt) *fmt = 0;
	if(w) *w = 0;
	if(h) *h = 0;
	if(levels) *levels = 0;
	if(!tex || !tex->raster)
		return;
	RwRaster *ras = tex->raster;
	IDirect3DTexture9 *d3d = TexAlpha_RasterToD3DTex(ras);
	if(!d3d)
		return;
	struct BldTexDescEntry {
		const RwTexture *tex;
		const RwRaster *ras;
		const IDirect3DTexture9 *d3d;
		int fmt, w, h, levels;
	};
	static BldTexDescEntry s_desc[32];
	const unsigned int slot =
		(unsigned int)(((uintptr_t)tex >> 4) ^ ((uintptr_t)ras >> 5)) & 31u;
	BldTexDescEntry &e = s_desc[slot];
	if(e.tex != tex || e.ras != ras || e.d3d != d3d){
		int f = 0, ww = 0, hh = 0;
		D3DSURFACE_DESC sd;
		memset(&sd, 0, sizeof(sd));
		if(SUCCEEDED(d3d->GetLevelDesc(0, &sd))){
			f = (int)sd.Format;
			ww = (int)sd.Width;
			hh = (int)sd.Height;
		}
		int lv = (int)d3d->GetLevelCount();
		if(lv <= 0) lv = 1;
		e.tex = tex; e.ras = ras; e.d3d = d3d;
		e.fmt = f; e.w = ww; e.h = hh; e.levels = lv;
	}
	if(fmt) *fmt = e.fmt;
	if(w) *w = e.w;
	if(h) *h = e.h;
	if(levels) *levels = e.levels;
}

// Binds the effective texture for one stage and reports whether a sampleable
// texture is on the stage afterwards. Stage 0 is the only stage whose result
// gates the draw: every building shader samples s0 and an unbound stage
// samples black, so a caller must skip the draw when this returns false for
// stage 0 ("never draw with an unknown stage 0"). Stages 1/2 always return
// true; their reads are per-shader and already guarded.
bool
bldSetTexture(RwTexture *tex, int stage, BldSamplerState *s0Entry)
{
	// A NULL texture binds as white, but the mesh draw itself can leave NULL
	// on the stage; deduping the next white bind would then leave the shader
	// sampling a NULL stage (black). Never dedupe the white fallback.
	//
	// A texture whose raster is NULL is the SAME case one level deeper:
	// RwD3D9SetTexture resolves tex->raster and binds NULL. The old test
	// (tex != NULL) treated it as a real bind, cached it, and let the dedupe
	// lock the unbound stage in. The fallback itself may also be unavailable
	// (gpWhiteTexture is a game global - see bldWhiteTexture), and a texture
	// with a raster but NO D3D9 texture is the same NULL bind one level deeper
	// again: bldEffectiveTexture applies the full test to both.
	IDirect3DTexture9 *d3d = NULL;
	RwTexture *eff = bldEffectiveTexture(tex, &d3d);
	const bool real = tex != NULL && eff == tex;
	tex = eff;
	bool pinStage0 = false;
	if(stage >= 0 && stage < 3){
		BldTexSlot &slot = s_bldDedup.tex[stage];
		if(!real){
			// The fallback is shared state, not this stage's identity: leave
			// no entry that a later real bind of the white texture could hit
			// (the fallback bind below must always reach the device).
			slot.tex = NULL;
			slot.ras = NULL;
			slot.d3d = NULL;
			slot.filterAddressing = 0;
		}else{
			RwRaster *ras = tex->raster;
			d3d = TexAlpha_RasterToD3DTex(ras);
			RwUInt32 fa = tex->filterAddressing;
			if(slot.tex == tex && slot.ras == ras && slot.d3d == d3d
			   && slot.filterAddressing == fa){
				// REAL GUARD (this used to be a log-only probe): a skip is
				// valid only while the DEVICE stage still holds the texture
				// the key records. A raster swap under the RwTexture, a raw
				// writer that bypassed this cache, or an RW-cache no-op can
				// leave another texture bound - the shader then samples it,
				// the black untextured building mass. The live device value
				// is read on every hit (same doctrine as the ped stage-0
				// resync: the cache is a hint, the device is the authority)
				// and a mismatch forces the bind instead of skipping.
				if(d3d && d3d9device){
					IDirect3DBaseTexture9 *bound = NULL;
					if(SUCCEEDED(d3d9device->GetTexture(stage, &bound))){
						const bool match = (bound == (IDirect3DBaseTexture9*)d3d);
						if(!match){
							static bool logged = false;
							if(!logged){
								logged = true;
								dbglog("[BldTexKey] stale dedupe hit stage=%d tex='%s' cached=%p device=%p -> forced bind",
								       stage, tex->name[0] ? tex->name : "(white)",
								       (void*)d3d, (void*)bound);
							}
							// RwD3D9SetTexture can no-op against RW's own
							// per-stage cache while the device holds the other
							// texture (the firstStage0 pin documents the same
							// divergence): rw-set, then raw-pin the device.
							RwD3D9SetTexture(tex, stage);
							d3d9device->SetTexture(stage, d3d);
						}
						if(bound)
							bound->Release();
						if(!match)
							return true;	// forced bind above: stage holds d3d
					}else{
						// GetTexture failed: cannot trust the dedupe entry —
						// the device may hold a stale texture. Force the bind
						// so the shader never samples a wrong stage (the
						// black untextured building-mass class).
						RwD3D9SetTexture(tex, stage);
						d3d9device->SetTexture(stage, d3d);
						return true;
					}
				}
				s_bldDedupTexSkips++;
				return true;
			}
			slot.tex = tex;
			slot.ras = ras;
			slot.d3d = d3d;
			slot.filterAddressing = fa;
		}
		if(stage == 0 && s_bldDedup.firstStage0){
			// First stage-0 bind of this callback. RwD3D9SetTexture is gated
			// by RW's own per-stage texture cache, which can ALREADY hold
			// this raster while the DEVICE holds another texture (the IBL
			// Im2D pass at cb entry parks stage 0 at NULL, tag draws bind
			// directly, postfx leaves raw state behind). The set below then
			// no-ops and the draw samples the stale texture - the same
			// divergence chars_PedStage0Resync repairs for peds. Pin the
			// device to what the cache layer holds after the set, so the
			// dedupe below tracks a device that really matches.
			s_bldDedup.firstStage0 = false;
			pinStage0 = true;
		}
	}
	RwD3D9SetTexture(tex, stage);
	if(pinStage0 && d3d9device)
		d3d9device->SetTexture(0, d3d);
	// Stage 1 (env map) / 2 (reflection mask, detail) can hold small rasters.
	// RwD3D9SetTexture just pushed the RASTER's filter/addressing - POINT
	// whenever the asset raster asks for NEAREST - and nobody ever sets
	// MIPFILTER, so a low-res s1/s2 tiles as hard blocks exactly like the IBL
	// probe. Force LINEAR (addressing stays the asset's: WRAP is correct for
	// env UVs); receipts dedupe per distinct state in bldSamplerForceLinear.
	if(stage == 1 || stage == 2)
		bldSamplerForceLinear(stage, false,
			(tex && tex->name[0]) ? tex->name : (tex ? "(white)" : "(none)"), NULL);
	// Stage 0 (material diffuse): mip-filter-only guard, bracketed by the
	// caller's BldSamplerState entry (see bldSamplerGuardStage0Mip). The s1/s2
	// force above and s5's POINT are untouched. d3d is the texture this bind
	// really put on the stage (fallback included).
	if(stage == 0 && s0Entry){
		bldSamplerGuardStage0Mip(d3d, "mat0",
			(tex && tex->name[0]) ? tex->name : (tex ? "(white)" : "(none)"), s0Entry);
	}
	// Stage 0 gates the draw: false = nothing sampleable could be bound.
	return stage != 0 || d3d != NULL;
}
// A raw texture bind happened outside bldSetTexture (game pipeline draw,
// reflection pass, tag callback): the per-stage cache no longer describes
// the device. Drop the stages the raw writer can have touched.
void
bldInvalidateTexture(int stage)
{
	if(stage >= 0 && stage < 3){
		BldTexSlot &slot = s_bldDedup.tex[stage];
		slot.tex = NULL;
		slot.ras = NULL;
		slot.d3d = NULL;
		slot.filterAddressing = 0;
	}
	if(stage == 0){
		s_bldS0MipD3d = NULL;
		s_bldS0MipGen = 0;
		s_bldS0MipOk = false;
	}
	// Raw writer may have touched samplers; force next guard to re-read.
	s_bldSamplerGen++;
	s_bldS3Canon = false;
}

void
bldInvalidateTextures(void)
{
	for(int i = 0; i < 3; i++){
		BldTexSlot &slot = s_bldDedup.tex[i];
		slot.tex = NULL;
		slot.ras = NULL;
		slot.d3d = NULL;
		slot.filterAddressing = 0;
	}
	s_bldS0MipD3d = NULL;
	s_bldS0MipGen = 0;
	s_bldS0MipOk = false;
	// Raw writer may have touched samplers; force next guard to re-read.
	s_bldSamplerGen++;
	s_bldS3Canon = false;
}

// A raw PS bind/write happened outside the cache (PipeChain classify):
// forget the bound PS and the constants it overwrote.
void
bldInvalidatePS(void)
{
	s_bldDedup.ps = NULL;
	bldConstInvalidate(1, 0);
	bldConstInvalidate(1, 1);
}
// ============================================================
// c20 "surfProps" packing for the building vertex shaders.
//
// EVERY building VS in this project reads the register as a PACKED float4:
//     #define surfAmb  (surfProps.x)
//     #define surfDiff (surfProps.z)   <- xboxBuildingVS / buildingPBRVS /
//                                         GTAIVBuilding_vs / vehicleVS alike
// (buildingPBRVS additionally reads .y as surfLightScale — the dynamic-light
//  scale; none of the other building VS reads .y.)
//
// RwSurfaceProperties' MEMORY layout is { ambient, specular, diffuse }
// (external/d3d9/rwplcore.h:1492-1497 — NOT the "ambient, diffuse, specular"
// the doxygen prose above it suggests, which this comment previously repeated).
// Uploading the raw 3-float struct to a 4-component constant therefore maps
// .y=specular, .z=diffuse AND reads 4 bytes past the struct for .w. The envmap
// flag SA keeps in surfaceProps.specular (`*(int*)&surfaceProps.specular & 1`,
// the envmap detect (surfaceProps.specular & 1), bits 0-2 are stock SA's) lands in .y,
// not .z.
//
// SA assets additionally ship diffuse=0 with the lighting baked into the
// vertex prelight (documented in the PBR cb below), so the by-contract
// surfDiff (.z) is 0 for ordinary materials and `prelight * surfDiff`
// collapses to 0, leaving the ambient term alone: that is the "huge black
// floor" in the Xbox building pipe and the near-black scene in the GTAIV
// pipe. The PBR cb has packed this BY NAME all along (buildingPipe.cpp
// surfUpload); this helper gives the PS2/GTAIV and Xbox cbs the same layout
// and the same diffuse==0 prelight fallback, without the raw-struct overread.
// ============================================================
static bool
bldContainsCI(const char *s, const char *needle)
{
	if(!s || !needle)
		return false;
	for(; *s; s++){
		const char *a = s, *b = needle;
		while(*a && *b){
			char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
			char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
			if(ca != cb)
				break;
			a++; b++;
		}
		if(!*b)
			return true;
	}
	return false;
}

// [BldMat] per-draw material receipt (diagnostic only, no state written).
// The device is the authority: c4/c24/matCol are read back from the shader
// constant banks and the stage-0 texture from GetTexture, so the line proves
// what the draw really receives (not what a caller intended to upload).
// Volume is bounded: textures whose name contains 'door' (on state change or
// at most once per second) plus the first non-door texture (once per second).
static void
bldMatReceipt(RpMaterial *material, const float surf[4])
{
	if(!config || config->diagLevel > 0)
		return;
	const RwTexture *tex = material ? material->texture : NULL;
	const char *name = (tex && tex->name[0]) ? tex->name : "(none)";
	const bool isDoor = bldContainsCI(name, "door");
	static char s_firstName[36];
	static DWORD s_lastNonDoorTick = 0;
	static DWORD s_lastDoorTick = 0;
	static char s_lastDoorName[36];
	static unsigned int s_lastDoorMc = 0;
	const DWORD now = GetTickCount();
	if(isDoor){
		const unsigned int mcNow = material
			? ((unsigned)material->color.red | ((unsigned)material->color.green << 8)
			   | ((unsigned)material->color.blue << 16) | ((unsigned)material->color.alpha << 24))
			: 0;
		const bool changed = strcmp(s_lastDoorName, name) != 0 || s_lastDoorMc != mcNow;
		const bool due = changed || (DWORD)(now - s_lastDoorTick) >= 1000;
		if(!due)
			return;
		s_lastDoorTick = now;
		s_lastDoorMc = mcNow;
		for(int i = 0; i < 35 && name[i]; i++) s_lastDoorName[i] = name[i];
		s_lastDoorName[35] = 0;
	}else{
		// First non-door texture only, once per second.
		if(!s_firstName[0] && tex){
			for(int i = 0; i < 35 && name[i]; i++) s_firstName[i] = name[i];
			s_firstName[35] = 0;
		}
		if(!s_firstName[0] || strcmp(s_firstName, name) != 0)
			return;
		if(s_lastNonDoorTick && (DWORD)(now - s_lastNonDoorTick) < 1000)
			return;
		s_lastNonDoorTick = now;
	}
	float c4[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float c24[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	DWORD fmt = 0;
	IDirect3DTexture9 *bound = NULL;
	if(d3d9device){
		d3d9device->GetVertexShaderConstantF(REG_ambient, c4, 1);
		d3d9device->GetPixelShaderConstantF(24, c24, 1);
		IDirect3DBaseTexture9 *bt = NULL;
		if(SUCCEEDED(d3d9device->GetTexture(0, &bt)) && bt){
			bound = (IDirect3DTexture9*)bt;
			D3DSURFACE_DESC sd;
			if(SUCCEEDED(bound->GetLevelDesc(0, &sd)))
				fmt = (DWORD)sd.Format;
			bound->Release();	// GetTexture AddRef'd it; pointer identity kept
		}
	}
	const unsigned int mc = material
		? ((unsigned)material->color.red | ((unsigned)material->color.green << 8)
		   | ((unsigned)material->color.blue << 16) | ((unsigned)material->color.alpha << 24))
		: 0;
	dbglog("[BldMat] tex='%s' fmt=%u matCol=%08x c4=(%.3f,%.3f,%.3f) "
	       "c24=(%.3f,%.3f,%.3f) d3d=%p surf=(%.3f,%.3f,%.3f,%.3f)",
	       name, (unsigned)fmt, mc, c4[0], c4[1], c4[2], c24[0], c24[1], c24[2],
	       (void*)bound, surf[0], surf[1], surf[2], surf[3]);
}

void
buildingPipe_uploadSurfProps(RpMaterial *material, int loc)
{
	// legacyFaithful (B7): skip the packed surfProps -> VS c20 upload; vanilla
	// RwD3D9SetSurfaceProperties is the authority.
	if(bldLegacyFaithful())
		return;
	RwSurfaceProperties const &sp = material->surfaceProps;
	float v[4] = { sp.ambient, sp.diffuse, sp.diffuse, 0.0f };
	// diffuse==0 is the SA baked-lighting convention: prelight must pass at
	// full strength (identical fallback to the PBR cb's surfUpload).
	if(v[2] < 1e-4f)
		v[2] = 1.0f;
	bldSetVSConst(loc, v, 1);
	bldMatReceipt(material, v);
}
// ---------------------------------------------------------------
// Ambient guards for the building paths.
//
// buildingAmbient comes from GetTimecycleAmbientPBR() (pipelinecommon: a
// chain of timecycle reads, multipliers, max()/clamp() passes). Every
// callback here uploads it as VS c4 (REG_ambient), and PBR additionally as
// PS c24, and the building shaders have no other ambient source: a NaN or a
// negative channel poisons the whole term (NaN propagates as black in
// SM3.0), and an exactly-black value renders the mass black even though the
// vanilla pipeline would still have the game's ambient light for the same
// frame.
//
// Sanitise per channel at the source (CustomBuildingPipeline__Update) so
// every pipe reading the global gets a usable value, then floor EVERY
// callback's upload through bldUploadAmbient - an exactly-black ambient
// renders the mass black in all of them, not only PBR.
//
// The CANONICAL floor lives in pipelinecommon (config->pbrAmbientFloor in
// GetTimecycleAmbientPBR, config->ambientFloor in GetTimecycleAmbient) -
// this pipe-local floor is a last-resort guard, not a tuning knob.
RwRGBAReal
bldSanitizeAmbient(const RwRGBAReal &in)
{
	RwRGBAReal out;
	// !(v >= 0) is true for NaN and for negatives: NaN compares false
	// against everything, so the ordered test doubles as the NaN filter.
	out.red   = (in.red   >= 0.0f) ? in.red   : 0.0f;
	out.green = (in.green >= 0.0f) ? in.green : 0.0f;
	out.blue  = (in.blue  >= 0.0f) ? in.blue  : 0.0f;
	out.alpha = 0.0f;
	return out;
}

// Smallest ambient luminance the building paths upload. 0.02 sits far
// below any timecycle night sky, so ClampAmbientToSky's night law still wins
// whenever it has real sky data - this only matters on the frames where the
// ambient chain collapsed to ~0. Additive lift (same shape as
// GetTimecycleAmbientPBR's floor): scaling can never lift a true zero.
static const float BLD_AMBIENT_FLOOR = 0.02f;

static RwRGBAReal
bldFloorAmbient(const RwRGBAReal &in)
{
	RwRGBAReal out = in;
	float lum = 0.2126f*out.red + 0.7152f*out.green + 0.0722f*out.blue;
	if(lum < BLD_AMBIENT_FLOOR){
		float add = BLD_AMBIENT_FLOOR - lum;
		out.red   = min(out.red   + add, 1.0f);
		out.green = min(out.green + add, 1.0f);
		out.blue  = min(out.blue  + add, 1.0f);
	}
	return out;
}

// Ambient every building callback uploads (VS c4; PS c24 as well on PBR).
// The floor used to feed ONLY the PBR upload, but an exactly-black ambient
// renders the mass black in every pipe - the black-mass screenshots span the
// PS2/GTAIV and PBR paths - so all five callbacks upload the floored value
// now. bldFloorAmbient is additive and idempotent: applying it twice (PBR's
// c4/c24 pair) is the same as once.
RwRGBAReal
bldUploadAmbient(void)
{
	// legacyFaithful (B10): skip the 0.02-luminance ambient floor; the vanilla
	// ambient value passes through untouched.
	if(bldLegacyFaithful())
		return buildingAmbient;
	return bldFloorAmbient(buildingAmbient);
}

// Would bldFloorAmbient change the value? Mirrors its luminance test exactly,
// so the [BldBlack] receipt can report the floor without re-deriving it.
bool
bldAmbientBelowFloor(const RwRGBAReal &in)
{
	if(bldLegacyFaithful())
		return false;
	return 0.2126f*in.red + 0.7152f*in.green + 0.0722f*in.blue < BLD_AMBIENT_FLOOR;
}
// ===========================================================================
// Texture-alpha classifier (W1 texAlpha backport)
// ===========================================================================
// UN4: the classifier, the DXT decoders and the cache now live in
// texalpha.cpp (one implementation for the building, vehicle and tree
// paths). This wrapper only keeps the [TACstat] receipt and the caller's
// TAC_UNKNOWN fallback.
int bldClassifyTextureAlphaMemo(RwTexture *tex)
{
	if(!tex || !tex->raster)
		return TAC_UNKNOWN;
	TexAlphaResult r;
	const int cls = TexAlpha_ClassifyEx(tex, &r);
	// One-line receipt per miss (diagLevel 0 = full diagnostics), throttled
	// like every other per-frame diagnostic here. Only a real lock + decode
	// prints, exactly like the old inline classifier.
	if(!r.cacheHit && r.locked && config && config->diagLevel <= 0
	   && dbglog_throttle("TACstat"))
		dbglog("[TACstat] tex=%s fmt=%d %dx%d samples=%d zero=%d partial=%d -> cls=%d",
		       tex->name, (int)r.fmt, r.w, r.h,
		       r.st.samples, r.st.zero, r.st.partial, cls);
	return cls;
}
