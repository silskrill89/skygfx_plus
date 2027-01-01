#include "skygfx.h"
#include "postfx.h"	// GetScreenSize — trusted screen-size cache (transient-camRas fix)
#include "brdfLibrary.h"
// building_materials.h (W7-4 material/FX profile table) was dropped here: its
// only consumer was the per-draw PS c112-c116 upload, which no shader ever
// declared (main_building's last constant is clusterLightCol c80-c111), so the
// uploads were dead per-mesh work. The header stays in the tree for a future
// GPU consumer; re-include it together with that consumer.
#include "treeWind.h"	// W7-5a: TreeAlpha_* tree lighting/alpha (simple-PS paths)
#include "texalpha.h"	// UN4: the one texture-alpha classifier (TAC)
#include "depthPrepass.h"	// quarter-res depth prepass (SSAO depth source; no depth hook)
#include "sunShadow.h"	// M1 sun shadow map: caster pass (postfx.cpp composites)
#include "bld_shared.h"	// shared building-pipe contract (legacyFaithful, dedupe cache externs)
#include "bld_material.h"	// texture/sampler/material-colour helpers
#include "bld_variants.h"	// BldVariantId, caps, PS selectors
#include "bld_receipts.h"
#include "bld_shadow.h"	// [BldBlack]/[BldPS]/[BldStage0]/[Tree]/[BldEntity] receipts
//#include <fstream>

void *ps2BuildingVS;
void *ps2BuildingFxVS;
void *ps2BuildingWindVS;
void *gtaivBuildingVS;
void *gtaivBuildingPS;
void *simpleDetailStochasticPS;
void *simpleDetailPS;
void *xboxBuildingWindVS;
void *xboxBuildingVS;
void *xboxBuildingStochasticPS;
void *xboxBuildingPS;
void *sphereBuildingVS;
void *simpleFogPS;
void *buildingPBRVS;
void *buildingPBRPS;
// Terrain splat PS (main_terrainSplat, buildingPipePS.hlsl root entry). The
// CSO is embedded as IDR_TERRAINSPLATPS; makePS caches the handle here.
// Loaded lazily ONLY from the PBR building callback, and only while
// buildingPBRVS is the bound VS (it is the sole building VS that writes
// TEXCOORD1/2 = world normal / world position, which the splat PS reads).
extern void makePS(int res, void **sh);	// pipelinecommon.cpp
void *s_terrainSplatPS = NULL;
// One-shot load latch, file-scope so ReleaseBuildingPipeCaches can clear it
// together with the handle (a function-static could never retry after Reset).
bool s_terrainSplatTried = false;

RxPipeline *&CCustomBuildingPipeline__ObjPipeline = *(RxPipeline**)0xC02C68;
RxPipeline *&CCustomBuildingDNPipeline__ObjPipeline = *(RxPipeline**)0xC02C1C;

float &CWeather__WetRoads = *(float*)0xC81308;

extern CVector2D windPos;
extern void pipeEnsureIBLBuffer(void);	// pipelinecommon.cpp — shared once-per-frame IBL gate
extern void *ps2EnvSpecFxPS;	// vehiclePipe.cpp — PS2 env+spec dual-layer FX pass
// pipelinecommon.cpp — THE single rw->D3D conversion point for
// D3DRS_ALPHAFUNC. The rw and D3D compare enums are identical for 1..8 but
// rw 0 ("NA") has no D3D counterpart, so every raw ALPHAFUNC write in this
// file must go through it instead of pushing the rw value straight down.
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);
extern bool bldDiagHotCached(void);	// bld_receipts.cpp (perf #8 diag-hot gate)
// rw D3D9 driver cache flush (0x7FC200). No header in this tree declares it
// (same local-declaration idiom as mirrorPass.cpp:209 / postfx.cpp:4200).
// Commits every pending[] entry to the device; applied[]-gated, so it is a
// no-op when nothing changed.
void _rwD3D9RenderStateFlushCache(void);
// pipelinecommon.cpp - TreeAlpha PS handle. No header declares it yet
// (the loading side landed in pipelinecommon: GetTreeAlphaPS/makePS).
extern void *GetTreeAlphaPS(void);

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.3): vanilla SA
// building render callbacks forwarded to when the master switch is on and
// the Switch is somehow still reached (defence in depth - the primary gate
// skips the pipe-creator hooks entirely).
WRAPPER void bldVanillaDN_RenderCB(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags) { EAXJMP(0x5D6480); }
WRAPPER void bldVanillaCB_RenderCB(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags) { EAXJMP(0x5D77D0); }
// File-local one-shot gate for the building receipts. dbglog_first() hashes
// tags into a shared 64-slot table, and in the IV run the building one-shots
// collided with startup PresetOwn/IniOverride tags at the same index:
//   BldPS2cb / ivbld_missing (52) vs presetown_12_ps2ModulateGrass (fired)
//   IVBld (45)                   vs presetown_12_grainFilter (fired)
//   LegacyFaithful_bld (31)      vs presetown_12_neoWaterDrops (fired)
//   ivbld_nopair / BldNoMat_xbox (13) vs presetown_12_vcsTrails (fired)
// so [BldDraw] ps2_cb / [IVBld] / [IVFallback] never printed even though the
// IV pair was bound (gtaivBuildingVS/PS in every [BldBlack] line). Own fixed
// table: at most BLD_ONESHOT_SLOTS tags per process, linear compare, no
// allocation, no critical section (called from the building callbacks, render
// thread only, same single-thread use as the callbacks themselves). Once the
// slot table is full further tags are suppressed (bounded, never floods).
static bool
bldOneShot(const char *tag)
{
	enum { BLD_ONESHOT_SLOTS = 24, BLD_ONESHOT_LEN = 40 };
	static char s_seen[BLD_ONESHOT_SLOTS][BLD_ONESHOT_LEN];
	static int s_n = 0;
	if(!tag || !tag[0])
		return false;
	for(int i = 0; i < s_n; i++){
		int j = 0;
		while(tag[j] && s_seen[i][j] == tag[j] && j < BLD_ONESHOT_LEN - 1)
			j++;
		if(s_seen[i][j] == tag[j])
			return false;
	}
	if(s_n >= BLD_ONESHOT_SLOTS)
		return false;	// budget exhausted: never flood
	int i = 0;
	for(; tag[i] && i < BLD_ONESHOT_LEN - 1; i++)
		s_seen[s_n][i] = tag[i];
	s_seen[s_n][i] = '\0';
	s_n++;
	return true;
}

static void bldLegacyFaithfulLog(void)
{
	if(bldOneShot("LegacyFaithful_bld"))
		dbglog("[LegacyFaithful] building gates active");
}
//extern std::fstream lg;



// =============================================================================
// PERF3: per-callback set dedupe (shader / texture / small constant blocks)
// -----------------------------------------------------------------------------
// RW 3.6's D3D9 layer does not dedupe shader-constant uploads, and every
// RwD3D9Set* still costs a call into the driver wrapper. Inside ONE render
// callback the same values repeat across meshes: the per-atomic ambient
// block, colorScale, identity UV matrices, the same PS for a run of simple
// materials, the same texture on consecutive meshes. Track the last value per
// stage / register and skip the redundant set.
//
// Scope: the cache is reset at EVERY callback entry. Other pipes (vehicle,
// ped, game) write the same registers between building callbacks, so nothing
// is reused across callbacks. Raw writers inside a callback that bypass this
// cache invalidate the affected entries: bldInvalidatePS for the PipeChain
// classify PS/constants, bldInvalidateTexture(s) for draws and raw binds that
// change the bound textures (TagRenderCB, the reflection pass, classify).
// =============================================================================

BldDedupCache s_bldDedup;
unsigned int s_bldDedupBindSkips = 0;
unsigned int s_bldDedupConstSkips = 0;
unsigned int s_bldDedupTexSkips = 0;
// c22/c23 dedupe (pipeUploadPBR stays the only writer; identical blocks skip)
static float s_bldLastPBR[8];
static bool s_bldLastPBRValid = false;
// Last shader pair a building draw really bound (buildingPipe_bindVS/PS).
// The [BldBlack] interior probe used to report vs/ps as NULL by construction
// - it runs at Switch entry, before any callback binds - which triage read as
// "interior draws dispatch with no shaders". It now reports this pair AFTER
// the dispatch, so ps=0 means the draw ran with no pixel shader bound, not
// "the probe ran too early". Reset per callback (bldDedupReset).
void *s_bldDispatchVS = NULL;
void *s_bldDispatchPS = NULL;

static void
bldDedupReset(void)
{
	s_bldDedup.vs = NULL;
	s_bldDedup.ps = NULL;
	for(int i = 0; i < 3; i++){
		s_bldDedup.tex[i].tex = NULL;
		s_bldDedup.tex[i].ras = NULL;
		s_bldDedup.tex[i].d3d = NULL;
		s_bldDedup.tex[i].filterAddressing = 0;
	}
	for(int i = 0; i < 16; i++)
		s_bldDedup.con[i].reg = -1;
	s_bldDedup.conNext = 0;
	s_bldDedup.firstStage0 = true;
	s_bldLastPBRValid = false;
	s_bldDispatchVS = NULL;
	s_bldDispatchPS = NULL;
	// skip counters intentionally survive: they accumulate across callbacks
	// until the throttled report line below zeroes them.
}


// count is the D3D9 constant-COUNT argument, i.e. the number of 4-float
// vector registers the upload copies (RwD3D9SetVertexShaderConstant /
// RwD3D9SetPixelShaderConstant forward it straight to Set*ShaderConstantF).
// The cache must therefore compare/store count*4 floats: the old count*sizeof
// (float) only hashed the first component of a single-register block (ambient,
// surfProps, matCol, env block, ...) and the first row of the 4x4 texmat, so
// a register whose components after .x changed was skipped as a "hit" and the
// shader kept the previous mesh's values. Slot capacity v[16] == 4 registers.
static bool
bldConstHit(int stage, int reg, const void *values, int count)
{
	if(count <= 0 || count > 4)
		count = 4;
	for(int i = 0; i < 16; i++){
		BldConstSlot &s = s_bldDedup.con[i];
		if(s.reg == reg && s.stage == stage)
			return s.count == count &&
			       memcmp(s.v, values, (size_t)count * 4 * sizeof(float)) == 0;
	}
	return false;
}

static void
bldConstStore(int stage, int reg, const void *values, int count)
{
	if(count <= 0 || count > 4)
		count = 4;
	int slot = -1;
	for(int i = 0; i < 16; i++){
		BldConstSlot &s = s_bldDedup.con[i];
		if(s.reg == reg && s.stage == stage){ slot = i; break; }
		if(slot < 0 && s.reg < 0) slot = i;
	}
	if(slot < 0)
		slot = (int)(s_bldDedup.conNext++ % 16);
	BldConstSlot &s = s_bldDedup.con[slot];
	s.reg = (short)reg;
	s.stage = (short)stage;
	s.count = (short)count;
	memcpy(s.v, values, (size_t)count * 4 * sizeof(float));
}

void
bldConstInvalidate(int stage, int reg)
{
	for(int i = 0; i < 16; i++){
		BldConstSlot &s = s_bldDedup.con[i];
		if(s.reg == reg && s.stage == stage)
			s.reg = -1;
	}
}

void
bldSetVSConst(int reg, const void *values, int count)
{
	if(bldConstHit(0, reg, values, count)){
		s_bldDedupConstSkips++;
		return;
	}
	RwD3D9SetVertexShaderConstant(reg, (void*)values, count);
	bldConstStore(0, reg, values, count);
}

void
bldSetPSConst(int reg, const void *values, int count)
{
	if(bldConstHit(1, reg, values, count)){
		s_bldDedupConstSkips++;
		return;
	}
	RwD3D9SetPixelShaderConstant(reg, (void*)values, count);
	bldConstStore(1, reg, values, count);
}

// =============================================================================
// [DrawSort]: opt-in PBR bind bucket keyed on (PS, stage-0 texture, blend)
// -----------------------------------------------------------------------------
// The PERF3 dedupe above tracks every state slot SEPARATELY: VS, PS, each
// texture stage and each constant block. A run of meshes that repeats the
// WHOLE state vector still pays every individual slot check, and the blend
// state (buildingPipe_setVertexAlpha: L1 plus the L2/L3 ALPHABLENDENABLE
// mirror) has no dedupe at all - it is re-written for every mesh.
// This bucket keeps the complete vector of the last mesh the PBR loop drew
// with: the pixel shader it bound, the stage-0 texture identity (the same
// tex/raster/D3D-texture/filter tuple BldTexSlot keys on) and its blend value.
// The next mesh that produces the identical vector reuses the already-bound
// state: its blend set is skipped here, and its PS / stage-0 binds are skipped
// by the per-slot dedupe (this bucket is what proves the three stayed together
// and feeds the [DrawSort] receipt's hit/miss counters).
//
// NO DRAW IS EVER REORDERED. The bucket only elides sets whose value is
// already on the device from the immediately preceding mesh of the same
// callback, so blend order is untouched by construction (a sort-key batch that
// reordered draws would change it - out of scope by design).
//
// Invalidation: the bucket mirrors device state, so it is dropped wherever a
// raw writer inside the callback bypasses the dedupe (TagRenderCB, the
// PipeChain classify pass) and at every callback entry - the per-slot dedupe
// resets there too, since other pipes write the same registers between
// building callbacks. That makes it a per-frame bucket in intent (it never
// outlives the frame it was built in) and per-callback in practice.
//
// Opt-in: [Effects] DrawSort=1 in skygfx.ini. Default 0: every branch below is
// skipped and the PBR loop executes exactly the pre-[DrawSort] code.
// =============================================================================
struct BldDrawSortKey {
	void *ps;			// pixel shader the mesh draws with
	RwTexture *tex;			// stage-0 identity - the same fields
	RwRaster *ras;			//  BldTexSlot keys on (tex can be swapped
	IDirect3DTexture9 *d3d;		//  under a raster, the raster's D3D
	RwUInt32 filterAddressing;	//  texture can be recreated)
	int blend;			// VERTEXALPHAENABLE the draw runs with
};
static BldDrawSortKey s_drawSortLast;
static bool s_drawSortValid = false;
static unsigned int s_drawSortHits = 0;
static unsigned int s_drawSortMisses = 0;
static int s_drawSortOpt = -1;	// -1 = not read yet, else 0/1

// The key is read once from the module's skygfx.ini. It is read here instead of
// through Config because it is a self-contained opt-in for this file only (the
// Config struct is owned by main.cpp); named configs under configs/ are not
// consulted - only the active skygfxN.ini, the same file readIni loads.
static bool
bldDrawSortEnabled(void)
{
	if(s_drawSortOpt < 0){
		char ini[MAX_PATH];
		ini[0] = '\0';
		DWORD n = dllModule ? GetModuleFileNameA(dllModule, ini, MAX_PATH) : 0;
		// A truncated GetModuleFileNameA return (== MAX_PATH) is NOT
		// NUL-terminated; force termination before any string use.
		if(n >= MAX_PATH) n = MAX_PATH - 1;
		ini[n] = '\0';
		// .asi -> .ini, the same extension rewrite readIni does.
		if(n >= 4 && n + 1 <= MAX_PATH){
			ini[n-4] = '.'; ini[n-3] = 'i'; ini[n-2] = 'n'; ini[n-1] = 'i';
		}
		s_drawSortOpt = ini[0]
			? (GetPrivateProfileIntA("Effects", "DrawSort", 0, ini) ? 1 : 0)
			: 0;
	}
	return s_drawSortOpt != 0;
}

// The bucket is only meaningful while the dedupe it mirrors is: drop it.
static void
bldDrawSortReset(void)
{
	s_drawSortValid = false;
}

// Blend component: hasAlpha is the ONLY per-mesh blend input of the PBR loop
// (src/dst factors are canonicalised at Switch entry and only ever bracketed
// and restored inside the loop), so an unchanged value means the L1/L2/L3
// writes buildingPipe_setVertexAlpha would do are all no-ops.
static bool
bldDrawSortBlendHit(int blend)
{
	return bldDrawSortEnabled() && s_drawSortValid && s_drawSortLast.blend == blend;
}

// Record this mesh's full vector and count the hit when it equals the
// previous mesh's. A NULL stage-0 slot is the white fallback (or a failed
// bind), which bldSetTexture deliberately never dedupes -> never a key.
static void
bldDrawSortRecord(void *ps, int blend)
{
	if(!bldDrawSortEnabled())
		return;
	const BldTexSlot &s0 = s_bldDedup.tex[0];
	const bool match = s_drawSortValid && s0.tex != NULL &&
	                   s_drawSortLast.ps == ps &&
	                   s_drawSortLast.tex == s0.tex &&
	                   s_drawSortLast.ras == s0.ras &&
	                   s_drawSortLast.d3d == s0.d3d &&
	                   s_drawSortLast.filterAddressing == s0.filterAddressing &&
	                   s_drawSortLast.blend == blend;
	if(match)
		s_drawSortHits++;
	else
		s_drawSortMisses++;
	s_drawSortLast.ps = ps;
	s_drawSortLast.tex = s0.tex;
	s_drawSortLast.ras = s0.ras;
	s_drawSortLast.d3d = s0.d3d;
	s_drawSortLast.filterAddressing = s0.filterAddressing;
	s_drawSortLast.blend = blend;
	s_drawSortValid = true;
}

// Throttled [DrawSort] receipt: one line per 2 s window, counters reset so
// each line reports that window's reuse rate.
static void
bldDrawSortLog(void)
{
	if(!bldDrawSortEnabled())
		return;
	if(!dbglog_throttle("DrawSort"))
		return;
	const unsigned int total = s_drawSortHits + s_drawSortMisses;
	dbglog("[DrawSort] pbr bind_hits=%u misses=%u reuse=%.1f%%",
	       s_drawSortHits, s_drawSortMisses,
	       total ? (100.0f * (float)s_drawSortHits / (float)total) : 0.0f);
	s_drawSortHits = s_drawSortMisses = 0;
}

// =============================================================================
// [TexDbMiss] bounded runtime texdb-miss receipt (next-lanes row 34)
// -----------------------------------------------------------------------------
// The building/tree material path has two silent fallbacks:
//   - RwTextureGetTexDBInfo() returns the shared faketexinfo default when the
//     texture has no texdb entry/plugin slot (no surface/detail metadata);
//   - bldSetTexture(..., 0) substitutes the game's gpWhiteTexture when the
//     material texture is NULL, rasterless, or has no D3D9 texture (and the
//     caller skips the draw when even white is unsampleable).
// Neither substitution produced a runtime line, so texture misses (magenta /
// black foliage class G) could not be attributed in a game log. This receipt
// names the texture, where the miss was seen and the fallback substituted:
//   [TexDbMiss] site=<bld|tree> tex='<name>' ctx=<pipe>:<kind> -> fallback=<what>
// Diagnostic only: reads state and never changes a bind or a valid hit.
// Volume is bounded: the first 32 distinct (site, ctx, name) keys print once
// each; after that the cap notice prints once and further misses are limited
// to one line per 5 s. Fixed storage: no allocator work, no static destructor.
// =============================================================================
extern TexInfo faketexinfo;	// texdb.cpp default info (texdb_internal.h)

enum { BLD_TEXDBMISS_CAP = 32, BLD_TEXDBMISS_KEY_LEN = 96,
       BLD_TEXDBMISS_OVERFLOW_MS = 5000 };
static char s_texDbMissKeys[BLD_TEXDBMISS_CAP][BLD_TEXDBMISS_KEY_LEN];
static int s_texDbMissCount = 0;
static bool s_texDbMissCapLogged = false;
static DWORD s_texDbMissLastOverflow = 0;
// Damaged-yellow Phase 0 (final-fixes-approval §3c): the two kinds that PROVE
// a lost raster - no_texture / no_raster, the yellow/purple root - keep their
// own 32-key budget and their own 5 s overflow throttle, so a noisy
// no_d3dtex / no_texinfo stream can never eat the keys the discriminator
// needs. Same fixed storage, same receipt line, no behaviour change.
static char s_texDbMissRasterKeys[BLD_TEXDBMISS_CAP][BLD_TEXDBMISS_KEY_LEN];
static int s_texDbMissRasterCount = 0;
static bool s_texDbMissRasterCapLogged = false;
static DWORD s_texDbMissRasterLastOverflow = 0;

static void
bldTexDbMissReceipt(const char *where, RpAtomic *atomic,
                    const RpMaterial *material, const TexInfo *texinfo)
{
	RwTexture *tex = material ? material->texture : NULL;
	const char *kind;
	bool infoMiss = false;

	if(tex == NULL){
		kind = "no_texture";
	}else if(tex->raster == NULL){
		kind = "no_raster";
	}else if(TexAlpha_RasterToD3DTex(tex->raster) == NULL){
		kind = "no_d3dtex";
	}else if(texinfo != NULL && texinfo == &faketexinfo){
		kind = "no_texinfo";
		infoMiss = true;
	}else{
		return;	// valid hit: no receipt
	}

	// Raster-miss kinds (no_texture / no_raster) get the dedicated budget.
	const bool rasterMiss = (tex == NULL) || (tex->raster == NULL);

	const char *fallback = infoMiss
		? "faketexinfo"
		: (bldEffectiveTexture(NULL, NULL) ? "white" : "skip-draw");
	const char *site = TreeWind_IsTreeAtomic(atomic) ? "tree" : "bld";
	const char *name = tex ? (tex->name[0] ? tex->name : "(unnamed)") : "(null)";
	char ctx[48];
	_snprintf(ctx, sizeof(ctx), "%s:%s", where ? where : "?", kind);

	char key[BLD_TEXDBMISS_KEY_LEN];
	_snprintf(key, sizeof(key), "%s|%s|%s", site, ctx, name);
	char (*keys)[BLD_TEXDBMISS_KEY_LEN] = rasterMiss ? s_texDbMissRasterKeys : s_texDbMissKeys;
	int *count = rasterMiss ? &s_texDbMissRasterCount : &s_texDbMissCount;
	bool *capLogged = rasterMiss ? &s_texDbMissRasterCapLogged : &s_texDbMissCapLogged;
	DWORD *lastOverflow = rasterMiss ? &s_texDbMissRasterLastOverflow : &s_texDbMissLastOverflow;
	for(int i = 0; i < *count; i++){
		if(_stricmp(keys[i], key) == 0)
			return;
	}
	if(*count >= BLD_TEXDBMISS_CAP){
		if(!*capLogged){
			*capLogged = true;
			dbglog("[TexDbMiss] cap reached (%d distinct), further misses throttled to 1 per 5s",
			       BLD_TEXDBMISS_CAP);
		}
		DWORD now = GetTickCount();
		if(*lastOverflow != 0 &&
		   (DWORD)(now - *lastOverflow) < BLD_TEXDBMISS_OVERFLOW_MS)
			return;
		*lastOverflow = now;
	}else{
		strncpy(keys[*count], key, BLD_TEXDBMISS_KEY_LEN - 1);
		keys[*count][BLD_TEXDBMISS_KEY_LEN - 1] = '\0';
		(*count)++;
	}
	dbglog("[TexDbMiss] site=%s tex='%s' ctx=%s -> fallback=%s",
	       site, name, ctx, fallback);
}








float &CCoronas__LightsMult = *(float*)0x8D4B5C;
bool &CWeather__LightningFlash = *(bool*)0xC812CC;
WRAPPER bool CPostEffects__IsVisionFXActive(void) { EAXJMP(0x7034F0); }

RwRGBAReal buildingAmbient;

// =============================================================================
// [DoorWall] interior ambient compare (raise-only)
// -----------------------------------------------------------------------------
// Evidence (cutscene capture 1/3): the garage-door area / interior wall behind
// the cruiser is a near-black mass while the rest of the scene is lit.
//
// The ambient chain (pipeline_ambient.cpp) exempts interiors from the sky
// ceiling AND from the base floor (stage 4) - but deliberately NOT from the
// vanilla guard (stage 4b), which is raise-only. When every guard reference is
// itself dark (interior colour set: near-black timecycle and a dark pAmbient),
// the exempt chain hands the interior wall the raw timecycle (near 0) while
// exterior geometry of the SAME frame still gets the base floor.
//
// This compares the two and applies the floor raise-only: the exempt value is
// only ever raised, the ceiling exemption is untouched, and an interior the
// chain already lights (or a pbrAmbientFloor lift) is bit-identical. The lift
// mirrors LiftAmbientToFloor in pipeline_ambient.cpp (that TU is outside this
// lane's write scope - keep the two in lockstep): additive, per-channel
// clamped at 1, so a true zero can still be lifted.
// =============================================================================
static const float kDoorWallNearBlackLum = 0.01f;	// == bldBlackReason's "amb"
static RwRGBAReal s_doorWallAmbIn;	// chain value before the raise (receipt)
static RwRGBAReal s_doorWallAmbExt;	// exterior-equivalent value (receipt)
static bool s_doorWallAmbRaised;		// receipt: raise applied this frame

// NaN/Inf filter for values that are about to be uploaded to a shader
// constant: NaN fails the self-compare, +/-Inf fails the FLT_MAX bound (same
// idiom as pipeline_lights.cpp / fp_upload.cpp). Non-finite inputs fold to 0
// so a garbage game float cannot poison a whole shading term into black.
static inline float
bldFiniteOr0(float v)
{
	return (v == v && v <= 3.402823466e+38f && v >= -3.402823466e+38f) ? v : 0.0f;
}

static inline bool
bldFinite(float v)
{
	return v == v && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

static float
bldAmbientLuma(const RwRGBAReal &c)
{
	return 0.2126f*c.red + 0.7152f*c.green + 0.0722f*c.blue;
}

// Mirror of pipeline_ambient.cpp LiftAmbientToFloor (see the block above).
static void
bldLiftAmbientToFloor(RwRGBAReal &c, float floorLum)
{
	if(floorLum <= 0.0f)
		return;
	const float lum = bldAmbientLuma(c);
	if(lum >= floorLum)
		return;
	const float add = floorLum - lum;
	c.red   = min(c.red   + add, 1.0f);
	c.green = min(c.green + add, 1.0f);
	c.blue  = min(c.blue  + add, 1.0f);
}

void (*CustomBuildingPipeline__Update_orig)(void);
void
CustomBuildingPipeline__Update(void)
{
	CustomBuildingPipeline__Update_orig();

	// legacyFaithful (B10): skip our ambient chain (GetTimecycleAmbientPBR,
	// sanitise, interior raise, lightning override); vanilla ambient runs.
	if(bldLegacyFaithful())
		return;

	// NOTE: UpdateTimecycleLighting() is deliberately NOT called here.
	// When wired into any per-frame hook, GetTimecycleAmbient() returns
	// the game's raw ambient values which include timecycle ambient that
	// may be near-zero at certain hours or under certain weather/interior
	// conditions. The working build (1,807,872) had no call site for
	// UpdateTimecycleLighting() — s_tcAmbient stayed {0,0,0} and
	// buildingAmbient was set from GetTimecycleAmbient() (which was 0).
	// The building pipe's baked vertex lighting compensates, and the
	// vehicle/ped/vehicle PBR paths survived via IBL/env/headlights.
	// Calling UpdateTimecycleLighting() introduces live timecycle values
	// that break the existing tuned balance. If re-enabling in future,
	// validate against the "good" reference (white car visible at 01:28,
	// peds visible in daytime, no sepia veil) at each time of day.

	// Unified ambient: use the SAME helper as vehicles (uploadLights) and peds
	// (myDefaultCallback pAmbient override) so all three pipes receive the exact
	// same timecycle ambient in the same amount. GetTimecycleAmbientPBR() is a
	// pass-through of GetTimecycleAmbient() plus the opt-in pbrAmbientFloor, so
	// this is identical to the old call when the floor is off (default) but keeps
	// buildings consistent if the floor is ever enabled.
	buildingAmbient = bldSanitizeAmbient(GetTimecycleAmbientPBR());
	// bldSanitizeAmbient folds negatives/NaN to 0 but lets a +Inf channel
	// through; a non-finite channel reaches VS c4 / PS c24 in every building
	// callback and poisons the ambient term. Bound it here at the source.
	buildingAmbient.red   = bldFiniteOr0(buildingAmbient.red);
	buildingAmbient.green = bldFiniteOr0(buildingAmbient.green);
	buildingAmbient.blue  = bldFiniteOr0(buildingAmbient.blue);

	// [DoorWall] compare/raise (see the block above): the exterior of the same
	// frame additionally gets stage 4's base floor, which the interior
	// exemption skips. Raise-only, and only when the exempt chain is near
	// black - an interior the chain already lights keeps its exact value.
	s_doorWallAmbIn = buildingAmbient;
	s_doorWallAmbExt = buildingAmbient;
	s_doorWallAmbRaised = false;
	if(config && config->interiorAmbientFix &&
	   CGame__currArea && *CGame__currArea != 0){
		bldLiftAmbientToFloor(s_doorWallAmbExt, config->ambientFloor);
		if(bldAmbientLuma(buildingAmbient) < kDoorWallNearBlackLum &&
		   bldAmbientLuma(s_doorWallAmbExt) > bldAmbientLuma(buildingAmbient)){
			buildingAmbient = s_doorWallAmbExt;
			s_doorWallAmbRaised = true;
		}
	}

	if(config->lightningIlluminatesWorld && CWeather__LightningFlash && !CPostEffects__IsVisionFXActive())
		buildingAmbient = { 1.0, 1.0, 1.0, 0.0 };
}

// File-level cache statics for CustomBuildingEnvMapPipeline__SetupEnv
// (promoted from function-static so they can be nulled on device reset)
static RwMatrix s_setupEnv_lastmat;
static void *s_setupEnv_lastobject = NULL;
static RwFrame *s_setupEnv_lastfrm = NULL;
static RwUInt16 s_setupEnv_lastrenderframe = 0;

void
CustomBuildingEnvMapPipeline__SetupEnv(RpAtomic *atomic, RwFrame *envframe, RwMatrix *envmat)
{
	RwMatrix inv;
	RpClump *clump;
	RwFrame *frame;

	if(envmat == NULL)
		return;
	if(atomic == NULL){
		RwMatrixSetIdentity(envmat);
		return;
	}
	if(envframe == NULL){ RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera); if(cam) envframe = RwCameraGetFrame(cam); }
	// NULL curCamera faults our image at RVA 0x4D5A reading [NULL+4]

	clump = RpAtomicGetClump(atomic);

	if(s_setupEnv_lastobject != (clump ? (void*)clump : (void*)atomic) ||
	   s_setupEnv_lastfrm != envframe ||
	   s_setupEnv_lastrenderframe != RWSRCGLOBAL(renderFrame)){
		frame = clump ? RpClumpGetFrame(clump) : RpAtomicGetFrame(atomic);
		if(!frame || !envframe){
			RwMatrixSetIdentity(envmat);
			return;
		}
		if(RwMatrixInvert(&inv, RwFrameGetLTM(envframe)) == NULL){
			RwMatrixSetIdentity(&inv);
			if(dbglog_throttle("inv_setupenv"))
				dbglog("[BUILDING] SetupEnv: singular env frame LTM -> identity");
		}
		RwMatrixMultiply(&s_setupEnv_lastmat, RwFrameGetLTM(frame), &inv);
		if((rwMatrixGetFlags(&s_setupEnv_lastmat) & rwMATRIXTYPEMASK) != rwMATRIXTYPEORTHONORMAL)
			RwMatrixOrthoNormalize(&s_setupEnv_lastmat, &s_setupEnv_lastmat);
		// A degenerate/huge source LTM (zero-scale axis, overflow) can leave
		// NaN/Inf in the env matrix after multiply + orthonormalize; that
		// uploads to VS c38-c40 and poisons the whole env-mapped shading.
		// Identity is the defined no-transform fallback (same as the missing
		// frame / singular inverse paths above).
		{
			const float *m = (const float*)&s_setupEnv_lastmat;
			bool ok = true;
			for(int i = 0; i < 12; i++){
				if(!bldFinite(m[i])){ ok = false; break; }
			}
			if(!ok){
				RwMatrixSetIdentity(&s_setupEnv_lastmat);
				if(dbglog_throttle("inv_setupenv"))
					dbglog("[BUILDING] SetupEnv: non-finite env matrix -> identity");
			}
		}

		s_setupEnv_lastobject = (clump ? (void*)clump : (void*)atomic);
		s_setupEnv_lastfrm = envframe;
		s_setupEnv_lastrenderframe = RWSRCGLOBAL(renderFrame);
	}
	*envmat = s_setupEnv_lastmat;
}

// ---------------------------------------------------------------------------
// Residual yellow: DAY-prelight hue detector (docs/reports/
// yellow-bug-residual-fix.md).
//
// setDnParams' noExtraColors block below only reaches atoms whose pipeline
// pluginData == RSPIPE_PC_CustomBuilding_PipeID (the NON-DN class). The
// fan-palms / hedges / street-poles that still glow neon-yellow at 14:28 are
// DN-pipe atoms - the [Tree] receipt logs them as nSrc=1 (extra colours
// present AND the non-DN test false) on exactly the frames of the yellow
// screenshot - so at dn=0.00 the VS renders their raw DayColor
// (buildingPBRVS.hlsl:108) at full strength. For those assets the authored
// DAY set carries the same warm lamp-yellow bake as their night set, which is
// only correct while it is blended as night.
//
// Detection is per RpGeometry (vertex data is static), bounded to 64 strided
// samples, cached direct-mapped (O(1) lookup, geometry+vertex-count validated
// on hit) and FAIL-CLOSED: anything that is not unambiguously bright yellow
// keeps the normal day/night path bit-for-bit. Only the day set's hue is
// tested; the night set is never inspected or altered.
// ---------------------------------------------------------------------------
enum {
	BLD_YDAY_SLOTS   = 256,	// direct-mapped verdict cache (power of two)
	BLD_YDAY_SAMPLES = 64,	// strided vertex samples per scan
	// Raised 16 -> 64: the 16-line budget was consumed in the first second by
	// early non-yellow tree atomics, so the residue atomics scanned later were
	// never printed (docs/reports/color-residue-fix.md).
	BLD_YDAY_PRINTS  = 64
};
struct BldYDaySlot {
	RpGeometry *geo;
	int         nv;
	int         yellow;		// 1 = day set is a lamp-yellow bake
};
static BldYDaySlot s_bldYDay[BLD_YDAY_SLOTS];
static int s_bldYDayScans;
static int s_bldYDayFires;
static int s_bldYDayPrints;

// One vertex reads as lamp/vegetation yellow: bright-ish, red ~= green, blue
// clearly below both. Fail-closed: grayscale luminance (r==g==b) NEVER matches
// (b*2 == 2*mn >= mn), which is the DN day-prelight format for SA world
// geometry. Thresholds widened from (mn>=100, 3*B<mn, R~G within 25%) which
// missed the muted olive-yellow residue (pixel R-B +59, B ~ 0.33-0.45*min).
static bool
bldVertexIsLampYellow(unsigned r, unsigned g, unsigned b)
{
	const unsigned mn = (r < g) ? r : g;
	const unsigned mx = (r > g) ? r : g;
	if(mn < 80u)		return false;	// not bright enough for the residue
	if(b * 2u >= mn)	return false;	// blue must stay below 1/2 of R and G
	return mn * 5u >= mx * 3u;	// R and G within ~40% of each other
}

// Returns 1 when the geometry's DAY prelight set must be dropped in daylight.
static int
bldYellowDayVerdict(RpAtomic *atomic)
{
	RpGeometry *geo = atomic ? atomic->geometry : NULL;
	if(!geo || geo->numVertices < 8)
		return 0;
	const int nv = (int)geo->numVertices;
	const unsigned idx = (unsigned)(((uintptr_t)geo >> 4) ^ (unsigned)nv)
	                     & (unsigned)(BLD_YDAY_SLOTS - 1);
	BldYDaySlot &slot = s_bldYDay[idx];
	if(slot.geo == geo && slot.nv == nv)
		return slot.yellow;

	RwRGBA *day = GetInstVertexColors(geo);	// plugin day set, else preLitLum
	int yellow = 0;
	unsigned rMin = 255, rMax = 0, gMin = 255, gMax = 0, bMin = 255, bMax = 0;
	unsigned dayChroma = 0;		// max per-vertex (max-min) over the sampled day set
	if(day){
		const int step = (nv > BLD_YDAY_SAMPLES) ? (nv / BLD_YDAY_SAMPLES) : 1;
		int n = 0, hits = 0;
		for(int i = 0; i < nv; i += step){
			const unsigned r = day[i].red, g = day[i].green, b = day[i].blue;
			if(r < rMin) rMin = r;
			if(r > rMax) rMax = r;
			if(g < gMin) gMin = g;
			if(g > gMax) gMax = g;
			if(b < bMin) bMin = b;
			if(b > bMax) bMax = b;
			const unsigned lo = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
			const unsigned hi = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
			if(hi - lo > dayChroma) dayChroma = hi - lo;
			if(bldVertexIsLampYellow(r, g, b)) hits++;
			n++;
		}
		// Majority of the sampled set must be yellow: one yellow vertex in an
		// otherwise normal set (a lamp-glow vertex on a pole) never fires.
		yellow = (n >= 8 && hits * 2 >= n) ? 1 : 0;
	}
	// Night slot ranges: read-only evidence for the detail line (the DN night
	// set is never inspected for the verdict and never altered).
	unsigned nrMin = 0, nrMax = 0, ngMin = 0, ngMax = 0, nbMin = 0, nbMax = 0;
	unsigned nightChroma = 0;
	if(RwRGBA *night = GetInstExtraColors(geo)){
		const int step = (nv > BLD_YDAY_SAMPLES) ? (nv / BLD_YDAY_SAMPLES) : 1;
		nrMin = ngMin = nbMin = 255;
		for(int i = 0; i < nv; i += step){
			const unsigned r = night[i].red, g = night[i].green, b = night[i].blue;
			if(r < nrMin) nrMin = r;
			if(r > nrMax) nrMax = r;
			if(g < ngMin) ngMin = g;
			if(g > ngMax) ngMax = g;
			if(b < nbMin) nbMin = b;
			if(b > nbMax) nbMax = b;
			const unsigned lo = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
			const unsigned hi = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
			if(hi - lo > nightChroma) nightChroma = hi - lo;
		}
	}
	s_bldYDayScans++;
	if(yellow)
		s_bldYDayFires++;
	// Bounded [BldPrelight] detail: the first BLD_YDAY_PRINTS tree/wind
	// geometries scanned AND every yellow hit carry the day RGB range plus the
	// slot-chroma (0 == luminance-only slot) and the night slot range, so one
	// capture proves which slot can carry a hue (docs/reports/color-residue-fix.md).
	{
		const int isTree = TreeWind_IsTreeAtomic(atomic) ? 1 : 0;
		bool wantPrint = false;
		if(s_bldYDayPrints < BLD_YDAY_PRINTS && (yellow || isTree)){
			s_bldYDayPrints++;
			wantPrint = true;
		}else if(yellow){
			// Past the cap only yellow hits still report, at most once per
			// 2 s window (bounded volume).
			wantPrint = dbglog_throttle("BldPrelightY");
		}
		if(wantPrint)
			dbglog("[BldPrelight] scan=%d yellow=%d tree=%d nv=%d "
			       "day=(%u..%u,%u..%u,%u..%u) dchr=%u "
			       "night=(%u..%u,%u..%u,%u..%u) nchr=%u atomic=%p",
			       s_bldYDayScans, yellow, isTree, nv,
			       rMin, rMax, gMin, gMax, bMin, bMax, dayChroma,
			       nrMin, nrMax, ngMin, ngMax, nbMin, nbMax, nightChroma,
			       (void*)atomic);
	}
	slot.geo = geo;
	slot.nv = nv;
	slot.yellow = yellow;
	return yellow;
}

void
setDnParams(RpAtomic *atomic)
{
	// legacyFaithful (B9): skip the c30/c31 day-night upload; vanilla CPU lerp
	// (PreRenderUpdate) runs when the one-byte patch is not installed.
	if(bldLegacyFaithful())
		return;
	float balance;
	float dayparam[4], nightparam[4];

	balance = CCustomBuildingDNPipeline__m_fDNBalanceParam;
	// Ordered test doubles as the NaN guard: NaN would slip past both
	// comparisons and upload NaN into VS c30/c31 (day/night weights).
	if(!(balance >= 0.0f)) balance = 0.0f;
	if(balance > 1.0f) balance = 1.0f;
	// Wetness goes straight to c30.w / c31.w; fold NaN/Inf/out-of-range first.
	float wet = bldFiniteOr0(CWeather__WetRoads);
	if(wet < 0.0f) wet = 0.0f;
	if(wet > 1.0f) wet = 1.0f;
	dayparam[0] = dayparam[1] = dayparam[2] = 1.0f - balance;
	dayparam[3] = wet;
	nightparam[0] = nightparam[1] = nightparam[2] = balance;
	nightparam[3] = 1.0f - wet;

	int noExtraColors = atomic && atomic->pipeline &&
		atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID;

	// noExtraColors atoms only carry the night prelight colour (the instance
	// callback guarantees it). The old code forced that night prelight at full
	// strength at ALL hours (dayparam=0, nightparam=1) — in daylight the baked
	// yellow lamp/window prelights saturated into neon-yellow walls/palms.
	// Fade the night prelight with the day/night balance instead: full strength
	// at night (balance=1 -> byte-identical to the accepted night look), zero
	// in full daylight (ambient + dynamic lights carry the surface).
	if(noExtraColors){
		dayparam[0] = dayparam[1] = dayparam[2] = dayparam[3] = 0.0f;
		nightparam[0] = nightparam[1] = nightparam[2] = balance;
		nightparam[3] = 1.0f;
	}else if(bldYellowDayVerdict(atomic)){
		// RESIDUAL YELLOW (DN class). The noExtraColors block above never runs
		// for these atoms (runtime proof: the [Tree] receipt reports nSrc=1 for
		// vegaspalm01_128 / veg_bevtreebase / planta256 in the 00:02:38-00:02:46
		// window - the frames of the yellow screenshot - and for kb_ivy2_256 at
		// 00:03:25), so at balance=0 they rendered their
		// authored DAY set - which for this asset class is the same warm
		// lamp-yellow bake as the night set - at full strength on top of the
		// ambient term. Give them the same daylight treatment as the non-DN
		// class: no day prelight, night prelight scaled by the balance.
		//
		// Night byte-identity: at balance==1 the NORMAL path already uploads
		// dayparam.rgb = 1-balance = 0 and nightparam.rgb = balance = 1, so
		// this branch produces the exact same registers; the alpha path
		// (dayparam.w = wet, nightparam.w = 1-wet) is deliberately left on the
		// normal values so nothing about the accepted night frame changes.
		// Day: balance=0 -> prelight.rgb = 0 -> ambient*surfAmb + lights carry
		// the surface (normal vegetative/metallic colour, no neon yellow).
		// Dawn: linear balance fade, identical in shape to the verified
		// noExtraColors fix (verify-yellow-fix.md §1).
		dayparam[0] = dayparam[1] = dayparam[2] = 0.0f;
		nightparam[0] = nightparam[1] = nightparam[2] = balance;
		if(dbglog_throttle("BldPrelight"))
			dbglog("[BldPrelight] yellowDay atomic=%p balance=%.3f "
			       "dayW=%.3f nightW=%.3f dayW_a=%.3f nightW_a=%.3f fires=%d scans=%d",
			       (void*)atomic, balance,
			       dayparam[0], nightparam[0],
			       dayparam[3], nightparam[3],
			       s_bldYDayFires, s_bldYDayScans);
	}

	RwD3D9SetVertexShaderConstant(REG_dayparam, dayparam, 1);
	RwD3D9SetVertexShaderConstant(REG_nightparam, nightparam, 1);
}

// ---------------------------------------------------------------------------
// Residual yellow (part 2): day-only vertex-light cap, ALL building meshes
// (docs/reports/color-residue-fix.md; all-mesh gate from docs/reports/
// upstream-rootcause-veflect-yellow.md §4.2).
//
// Root cause of the "detector reads CLEAN while pixels stay yellow" miss:
//   SA world geometry's DN day slot (GetInstVertexColors() == the DayColors
//   copy of preLitLum, see gta-reversed CustomBuildingDNPipeline stream read)
//   is LUMINANCE-ONLY. The [BldPrelight] receipts prove it: the printed day
//   ranges are identical on all three channels, e.g. day=(0..167,0..167,0..167)
//   and dchr=0, so bldVertexIsLampYellow (needs B < 1/2 * min(R,G)) can never
//   match the slot and bldYellowDayVerdict always returns 0. The residue's hue
//   is not in the vertex colour at all: it is the material albedo shown at
//   FULL-WHITE vertex lighting. The old buildingPBRVS hard sum
//       OUT.Color = saturate(prelight * surfDiff + ambient * surfAmb
//                            + sum l * directCol * surfLightScale) * matCol
//   (now a headroom-weighted blend in buildingPBRVS.hlsl that cannot clip)
//   clipped every over-lit face: for foliage materials (surfDiff == 1,
//   surfAmb == 1, diffuse == 1) the daylight ambient (~0.82) added to the
//   grayscale prelight (0..167/255) and one live light saturated the vertex
//   colour to white, so the sunny leaf cards lost their baked shading and the
//   warm grade turned them neon olive-yellow while shaded cards stayed green.
//
// Fix: scale the additive ambient and live-light terms of surfProps
// (VS c20.x/.y) down with the DN day weight for EVERY building-pipe mesh.
// The original gate (TreeWind_IsTreeAtomic || treePS) was a model-flag
// whitelist: it missed the lime-flashing poles/lampposts/LOD+modded palms
// (flags not TREE/PALM) and wrongly dimmed non-foliage doors/roads, so the
// cap has no class test - one law for all meshes (foliage class that
// originally showed yellow: planta256 / kb_ivy2_256 / newtreeleaves128 /
// vegaspalm01_128 / trunk5 / veg_bevtreebase).
//
// VANILLA-PARITY DEFAULT (docs/reports/shadow-shading-parity.md H4): the CPU
// half of fix B has NO Rockstar counterpart - RW keeps surfProps.ambient /
// .diffuse as material constants and vanilla simply evaluates
// saturate(prelight*surfDiff + ambient*surfAmb + sum l*directCol*surfDiff)
// (the headroom blend in buildingPBRVS.hlsl already reproduces that fit regime
// bit-identically and hard-bounds the clipping regime below 1.0, so it - not
// this cap - is what stops the neon plate). Shipped as 0.85/1.00 the cap left
// the ambient term at 15 % and the 7-light sum (sun included) at 0 % of the
// material value on EVERY mesh at full day: with the shipped
// pbrAmbientFloor=0.135 that is an effective ambient term of ~0.02 against
// vanilla's ~0.04-0.55, i.e. crushed surfaces in shade and no direct term in
// sun. Defaults are therefore pinned to 0.0 (vanilla: terms untouched); the
// anti-clip shrink stays available by re-arming the two cuts below with
// 0.85f / 1.00f (fixB-yellow-dayclip.md 2.2). Day and night now run the same
// law, which is exactly the "byte-identical accepted night frame" already
// shipped for balance=1.
//   balance=0 (day)   : cuts 0 -> ambient x1.0, lights x1.0 (vanilla ratios)
//   balance=1 (night) : the override is SKIPPED entirely -> the normal
//                       buildingPipe_uploadSurfProps upload stays on the
//                       device -> byte-identical accepted night frame.
//   0<balance<1       : linear fade (monotone, no step).
// legacyFaithful is untouched (guard below + legacy skip of the upload).
// ---------------------------------------------------------------------------
// Day-cap shrink cuts (1.0 = full shrink at full day, 0.0 = vanilla).
// Vanilla-equivalent defaults: 0.0 / 0.0. Re-arm fix B with 0.85f / 1.00f.
static const float kBldDayCapAmbCut   = 0.0f;	// was 0.85 -> ambScale 0.15
static const float kBldDayCapLightCut = 0.0f;	// was 1.00 -> lightScale 0.00
static float
bldDnBalanceClamped(void)
{
	float b = CCustomBuildingDNPipeline__m_fDNBalanceParam;
	if(!(b >= 0.0f)) b = 0.0f;	// NaN guard, same as setDnParams
	if(b > 1.0f) b = 1.0f;
	return b;
}

void
setWindParams(RpAtomic *atomic, RwFrame *frame)
{
	// legacyFaithful (B11): skip the wind constant upload.
	if(bldLegacyFaithful())
		return;
	CVector2D globalWindPos;

	if(!frame) return;
	RwMatrix *fltm = RwFrameGetLTM(frame);
	if(!fltm) return;
	RwV3d objPos = fltm->pos;

	globalWindPos.x = windPos.x + objPos.x;
	globalWindPos.y = windPos.y + objPos.y;
	float windIntensity = 2.0f + (1.5f * CWeather__Wind);
	// Both constants are uploaded as whole float4 registers (the old
	// CVector2D / scalar uploads read 8/12 bytes past the stack object and
	// could hand NaN/garbage to the wind shader). Build defined registers and
	// fold non-finite game values to 0.
	float windPosP[4] = { bldFiniteOr0(globalWindPos.x), bldFiniteOr0(globalWindPos.y), 0.0f, 0.0f };
	float windIntP[4] = { bldFiniteOr0(windIntensity), 0.0f, 0.0f, 0.0f };

	RwD3D9SetVertexShaderConstant(REG_windPos, windPosP, 1);
	RwD3D9SetVertexShaderConstant(REG_windIntensity, windIntP, 1);
}

WRAPPER CBaseModelInfo *CVisibilityPlugins__GetModelInfo(RpAtomic*) { EAXJMP(0x732260); }

void
TagRenderCB(RpAtomic *atomic, RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData)
{
	// legacyFaithful (B13): skip our tag callback replacement.
	if(bldLegacyFaithful())
		return;
	int alpha, alpharef, src, dst;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&alpharef);
	// Save the blend pair instead of handing back a hardcoded canonical
	// value (same class as the Switch zwrite restore): the PS2 branch below
	// overwrites it and the caller's value is what must survive.
	RwRenderStateGet(rwRENDERSTATESRCBLEND, (void*)&src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, (void*)&dst);
	if(config->buildingPipe == BUILDING_PS2){
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
	}

	alpha = CVisibilityPlugins::GetUserValue(atomic);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)(255 - (int)(240.0f*alpha/255.0f)));
	// Stage 0 through the SAME resolution rule as the building callbacks.
	// This is the one draw in the file that does not go through bldSetTexture:
	// the game's tag pipeline instance callback binds the raw material texture
	// (RwD3D9SetTexture resolves tex->raster, so a rasterless texture binds
	// NULL), and TagRenderCB itself only draws. Re-resolve here - the caller's
	// bind is a dedupe hit when it was already effective - and drop the draw
	// when nothing sampleable can be put on the stage (the callbacks' own
	// "never draw with an unknown stage 0" rule).
	RpMaterial *tagMat = instanceData->material;
	const bool tagStage0Ok = bldSetTexture(tagMat ? tagMat->texture : NULL, 0);
	if(tagStage0Ok)
		D3D9Render(resEntryHeader, instanceData);
	else
		bldLogStage0Skip("tag", tagMat);

	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)src);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)dst);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)alpharef);
}

// =============================================================================
// Shared building render helpers
// =============================================================================

void
buildingPipe_setupResEntry(RwResEntry *repEntry, RxD3D9ResEntryHeader **outHeader, RxD3D9InstanceData **outData)
{
	// Hardening: null res entry would be dereferenced at (repEntry + 1). Report
	// "no header" so the callers can return instead of faulting.
	if(!outHeader || !outData)
		return;
	if(!repEntry){
		*outHeader = NULL;
		*outData = NULL;
		return;
	}
	*outHeader = (RxD3D9ResEntryHeader*)(repEntry + 1);
	*outData = (RxD3D9InstanceData*)(*outHeader + 1);
	if((*outHeader)->indexBuffer)
		RwD3D9SetIndices((*outHeader)->indexBuffer);
	_rwD3D9SetStreams((*outHeader)->vertexStream, (*outHeader)->useOffsets);
	RwD3D9SetVertexDeclaration((*outHeader)->vertexDeclaration);
}

void
buildingPipe_setUVTransform(RpMaterial *material, RwMatrix *ident)
{
	RwMatrix *m1, *m2;
	int effect = RpMatFXMaterialGetEffects(material);
	if(effect == rpMATFXEFFECTUVTRANSFORM){
		RpMatFXMaterialGetUVTransformMatrices(material, &m1, &m2);
		if(m1)
			bldSetVSConst(REG_texmat, m1, 4);
		else
			bldSetVSConst(REG_texmat, ident, 4);
	}else
		bldSetVSConst(REG_texmat, ident, 4);
}

void
buildingPipe_cleanup()
{
	bldInvalidateTexture(1);	// raw NULL bind below bypasses the dedupe
	RwD3D9SetTexture(NULL, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	RwD3D9SetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	// Shader handoff: every building cb binds its own VS/PS per mesh and the
	// last pair would otherwise stay bound past the callback. NULL is the
	// FFP-safe handoff the vehicle cleanup (vehiclePipe.cpp:630) and the PBR
	// exit already use.
	RwD3D9SetVertexShader(NULL);
	RwD3D9SetPixelShader(NULL);
}

// NULL-shader bind guards. makePS/makeVS leave the handle NULL when the
// resource load or shader creation fails (pipelinecommon.cpp); binding NULL
// silently drops the mesh to fixed function while the callbacks keep
// uploading vertex-shader constants -> flat/white output. Every shader bind
// in this file goes through these: a present handle binds exactly as before;
// a missing PS falls back to the generic simple shader; a missing VS reports
// false so the caller can skip the draw that needs it. Throttled per tag.
static bool
buildingPipe_bindVS(void *vs, const char *tag)
{
	if(vs){
		if(s_bldDedup.vs == vs){
			s_bldDedupBindSkips++;
			s_bldDispatchVS = vs;
			return true;
		}
		RwD3D9SetVertexShader(vs);
		s_bldDedup.vs = vs;
		s_bldDispatchVS = vs;
		return true;
	}
	if(dbglog_throttle(tag))
		dbglog("[BUILDING] %s: vertex shader NULL -> draw skipped", tag);
	return false;
}

static void *
buildingPipe_bindPS(void *ps, const char *tag)
{
	void *bind = ps;
	if(!bind){
		bind = simplePS;
		if(dbglog_throttle(tag))
			dbglog("[BUILDING] %s: pixel shader NULL -> %s", tag,
			       bind ? "simplePS fallback" : "no bind");
	}
	if(bind){
		if(s_bldDedup.ps == bind){
			s_bldDedupBindSkips++;
		}else{
			RwD3D9SetPixelShader(bind);
			s_bldDedup.ps = bind;
		}
		s_bldDispatchPS = bind;
	}
	return bind;
}

// Draw gate for a mesh whose PS bind produced nothing: the previous behaviour
// dispatched anyway with whatever PS was left on the device (possibly NULL
// after a cleanup), i.e. an unlit fixed-function draw that still consumed the
// VS constants uploaded for a shader that is not bound. Skip the draw and say
// so once per callback family.
static bool
bldDrawPSOk(void *ps, const char *where)
{
	if(ps)
		return true;
	char tag[48];
	_snprintf(tag, sizeof(tag), "BldNoPS_%s", where);
	if(bldOneShot(tag))
		dbglog("[BldNoPS] %s SKIP draw: no pixel shader could be bound "
		       "(simplePS=%p)", where, simplePS);
	return false;
}

RwV3d
buildingPipe_getEyePos()
{
	RwV3d eye = {0, 0, 0};
	RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera);
	if(cam){
		RwFrame *camFrame = RwCameraGetFrame(cam);
		if(camFrame){
			RwMatrix *camLTM = RwFrameGetLTM(camFrame);
			if(camLTM) eye = camLTM->pos;
		}
	}
	// Eye goes to VS c34/c36 and PS c2; a non-finite camera matrix would
	// poison view-dependent terms (NaN renders black in SM3.0).
	eye.x = bldFiniteOr0(eye.x);
	eye.y = bldFiniteOr0(eye.y);
	eye.z = bldFiniteOr0(eye.z);
	return eye;
}

struct BuildingRenderState {
	int alphafunc, alpharef;
	int src, dst;
	int fog;
	int zwrite;
	// TEXTUREADDRESS leak plug (audit item 2, building twin): the env/FX
	// branches push rwTEXTUREADDRESSWRAP through the rw cache only and
	// nothing ever restores it — the WRAP survived past the callback into
	// every later pass. L1 = rw cache; there is NO D3DRS counterpart for
	// addressing (L2 not applicable), so the device layer is the per-stage
	// sampler addressing (L3), snapshotted here and restored on exit.
	int textureaddress;
	DWORD sampU[3], sampV[3];
};

void
buildingPipe_saveRenderState(BuildingRenderState *state)
{
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &state->alpharef);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &state->alphafunc);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &state->src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &state->dst);
	RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &state->fog);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &state->zwrite);
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &state->textureaddress);
	// Pre-seed: a failed Get must not make the restore write garbage.
	state->sampU[0] = state->sampU[1] = state->sampU[2] = D3DTADDRESS_WRAP;
	state->sampV[0] = state->sampV[1] = state->sampV[2] = D3DTADDRESS_WRAP;
	if(d3d9device){
		for(int i = 0; i < 3; i++){
			d3d9device->GetSamplerState(i, D3DSAMP_ADDRESSU, &state->sampU[i]);
			d3d9device->GetSamplerState(i, D3DSAMP_ADDRESSV, &state->sampV[i]);
		}
	}
}

void
buildingPipe_restoreRenderState(const BuildingRenderState *state)
{
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)state->alpharef);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)state->alphafunc);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)state->src);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)state->dst);
	RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)state->fog);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)state->zwrite);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)state->textureaddress);
	if(d3d9device){
		for(int i = 0; i < 3; i++){
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSU, state->sampU[i]);
			d3d9device->SetSamplerState(i, D3DSAMP_ADDRESSV, state->sampV[i]);
		}
	}
}

// rw RwBlendFunction -> D3D D3DBLEND. Mirrors the file-static
// pipelinecommon.cpp pipeBlendToD3D and the vehicle twin
// vehiclePipe_blendToD3D (vehiclePipe.cpp:112): the enums are 1:1 for
// valid values (rwBLENDZERO=1 == D3DBLEND_ZERO ... rwBLENDSRCALPHASAT=11),
// 0 is the rw "NA" placeholder and is not a valid D3D value, so fall back.
static DWORD buildingPipe_blendToD3D(int rwBlend, DWORD fallback)
{
	if(rwBlend == rwBLENDNABLEND || rwBlend > rwBLENDSRCALPHASAT)
		return fallback;
	return (DWORD)rwBlend;
}

// Per-mesh vertex-alpha push: rw cache (L1) AND the RW driver cache (L2).
// D3D9RenderDual's dual-pass gate reads D3DRS_ALPHABLENDENABLE back through
// RwD3D9GetRenderState (main.cpp:200) BEFORE the draw, so an L1-only set that
// no-ops against an unchanged cache leaves the gate reading the previous
// mesh's value (the exact desync vehiclePipe_setupMaterial documents). The
// driver cache write is harmless when the values already agree.
static void
buildingPipe_setVertexAlpha(RwBool hasAlpha)
{
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)hasAlpha);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);
	// Layer-3 pin (class G residual): the L1/L2 pair above is applied[]-gated
	// by the RW driver cache. Raw writers inside a building callback
	// (RenderIBLBuffer's Im2D pass, the reflection/env brackets, TreeAlpha,
	// SunShadow, D3D9RenderDual) can leave the DEVICE's ALPHABLENDENABLE on
	// while the cache already holds FALSE, so the L2 set no-ops and an opaque
	// TAC_OPAQUE mesh (hasAlpha=0) is drawn BLENDED — [WallDepth] proves this
	// state on the shot frames: `NODEPTH ... hasAlpha=0 ... blend(dev=1 ...
	// | rw vtx=0 ...)` for block2_high/gen_chrome/ws_oldpaintedyello/
	// cos_hiwaymid_256/sandnew_law/ws_carparknew2a. A blended opaque draw
	// applies the PS output alpha (saturate(diff.a * IN.color.a)) and lets
	// the destination (or a cutout texture's under-alpha RGB) bleed through
	// as speckle. Pin the device to the same value the caches hold: pending[]
	// was just written to this value, so any later flush re-writes the same
	// value (never a stale one) and the L3 pin cannot be undone.
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, hasAlpha ? TRUE : FALSE);
}

// =============================================================================
// [WallDepth] bounded draw receipt (first 5 draws per frame)
// -----------------------------------------------------------------------------
// Halo-over-wall symptom: a halo drawn AFTER a wall passes the depth test only
// when the wall left no depth behind. Three wall-side ways to leave none:
//   * ZWRITE off at the draw,
//   * the depth TEST off - D3D9 performs no depth write while D3DRS_ZENABLE is
//     FALSE, whatever ZWRITE says,
//   * a blended draw whose dual-pass leg 2 (D3D9RenderDual) writes no depth by
//     design, incl. the opaque mesh that runs blended for no reason.
// The Switch forces ZWRITE TRUE on entry, so a wall draw with it off is a leak
// from inside the callback; this line is the at-draw proof of which case a
// frame hit. Read-only by design (a receipt must never cost a state set).
//   zw/zen/zf  - DEVICE (the authority) with rw/drv next to it: a layer
//                desync shows as differing numbers in one line.
//   atest      - the per-material alpha-test block the draw runs with
//                (device, plus the rw func/ref the material logic reads).
//   blend      - device ALPHABLENDENABLE/SRC/DST against the rw tuple, plus
//                matA/hasAlpha: blend on for a mesh with no alpha at all is
//                the opaque-wall-runs-blended case.
// Bounded: 5 probe lines per frame; a no-depth draw is logged even past the
// probe budget (own 5-per-frame cap, entered only when the cheap rw tuple
// already looks wrong) so the pathological draw is never hidden by the budget.
// Device readbacks therefore stay at <=10 per frame, never per wall draw.
// =============================================================================
static void
bldWallDepthReceipt(const char *where, RpMaterial *material, int hasAlpha, void *ps)
{
	static unsigned int s_wdFrame = 0xFFFFFFFFu;
	static unsigned int s_wdProbe = 0;	// probe lines this frame (cap 5)
	static unsigned int s_wdChecks = 0;	// extra suspect checks (cap 5)
	static unsigned int s_wdBad = 0;		// logged no-depth lines (cap 5)

	// Dedupe: the same-state probe that used to print on every draw now prints
	// only the first 8 lines per process plus one line per distinct descriptor
	// tuple (bounded seen-set, 64 entries) and on a NODEPTH<->ok transition.
	// A 5 s [WallDepthSum] keeps call/line/NODEPTH totals live. Logging only:
	// the state/readback path and its budgets are unchanged.
	struct BldWallDepthKey {
		const char *where;
		const void *tex;
		const void *ps;
		unsigned matA;
		int hasAlpha, noDepth;
		unsigned rwZw, drvZw, zw;
		unsigned rwZen, drvZen, zen;
		unsigned drvZf, zf;
		unsigned aTest, aFn, aRef, rwFn, rwRef;
		unsigned blend, src, dst, rwVtx, rwSrc, rwDst;
	};
	static BldWallDepthKey s_seen[64];
	static int s_seenCount = 0;
	static unsigned int s_linesTotal = 0;	// [WallDepth] lines printed, whole process
	static unsigned int s_seenHits = 0;		// repeated states suppressed, per window
	static int s_lastNoDepth = -1;			// previous examined draw (transition)
	static DWORD s_sumTick = 0;
	static unsigned int s_sumN = 0, s_sumLogged = 0, s_sumNodepth = 0;
	static unsigned int s_sumProbeLines = 0, s_sumBadLines = 0;
	// Q20: after the first 8 process lines, new-tuple/transition [WallDepth]
	// lines are gated to a 5 s window (max 8 lines/window) so a streamed run
	// cannot emit thousands of lines; the [WallDepthSum] below stays the
	// bounded aggregate and reports the suppressed count too.
	static const unsigned int s_wdWinMax = 8;
	static DWORD s_wdWinTick = 0;
	static unsigned int s_wdWinLines = 0;
	static unsigned int s_winSuppressed = 0;

	// Periodic aggregate: keeps the suppressed volume visible (5 s window).
	const DWORD now = GetTickCount();
	if(s_sumTick == 0){
		s_sumTick = now;
		s_wdWinTick = now;
	}
	if((DWORD)(now - s_sumTick) >= 5000 && s_sumN > 0){
		const unsigned ms = (unsigned)(now - s_sumTick);
		s_sumTick = now;
		s_wdWinTick = now;
		s_wdWinLines = 0;
		dbglog("[WallDepthSum] n=%u logged=%u nodepth=%u unique=%d seen=%u "
		       "probe_lines=%u bad_lines=%u win_suppressed=%u ms=%u",
		       s_sumN, s_sumLogged, s_sumNodepth, s_seenCount, s_seenHits,
		       s_sumProbeLines, s_sumBadLines, s_winSuppressed, ms);
		s_sumN = s_sumLogged = s_sumNodepth = 0;
		s_sumProbeLines = s_sumBadLines = 0;
		s_seenHits = 0;
		s_winSuppressed = 0;
	}
	s_sumN++;

	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_wdFrame){
		s_wdFrame = frame;
		s_wdProbe = 0;
		s_wdChecks = 0;
		s_wdBad = 0;
	}

	// Cheap rw-cache read FIRST: the budget decision must not cost a device
	// readback per wall draw. The rw tuple is what the material logic drives,
	// so it is the right pre-filter for the suspect path; a DEVICE-only
	// desync is caught by the unconditional probe lines instead.
	RwUInt32 rwZw = TRUE, rwZen = TRUE, rwVtx = FALSE;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZw);
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &rwZen);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);
	const bool rwSuspect = rwZw == FALSE || rwZen == FALSE || (rwVtx != FALSE && !hasAlpha);
	const bool probe = s_wdProbe < 5;
	if(!probe){
		if(!rwSuspect || s_wdChecks >= 5)
			return;
		s_wdChecks++;
	}
	if(probe)
		s_wdProbe++;

	DWORD zw = TRUE, zen = (DWORD)D3DZB_TRUE, zf = (DWORD)D3DCMP_LESSEQUAL;
	DWORD aTest = TRUE, aFn = (DWORD)D3DCMP_GREATEREQUAL, aRef = 1;
	DWORD blend = FALSE, src = (DWORD)D3DBLEND_SRCALPHA, dst = (DWORD)D3DBLEND_INVSRCALPHA;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
		d3d9device->GetRenderState(D3DRS_ZENABLE, &zen);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &zf);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &aTest);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &aFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &aRef);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &src);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &dst);
	}
	// noDepth: this draw cannot leave depth for a later sprite.
	const bool noDepth = zw == FALSE || zen == (DWORD)D3DZB_FALSE ||
	                     (blend != FALSE && !hasAlpha);
	if(!probe){
		// Suspect pre-filter said bad; the device decides whether it is.
		if(!noDepth || s_wdBad >= 5)
			return;
		s_wdBad++;
	}

	RwUInt32 rwFn = 0, rwRef = 0, rwSrc = 0, rwDst = 0;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &rwFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &rwRef);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	RwUInt32 drvZw = TRUE, drvZen = TRUE, drvZf = (RwUInt32)D3DCMP_LESSEQUAL;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &drvZw);
	RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZen);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZf);

	// Full descriptor tuple (every printed field that identifies the state).
	BldWallDepthKey k;
	k.where = where;
	k.tex = material ? (const void*)material->texture : NULL;
	k.ps = ps;
	k.matA = material ? (unsigned)material->color.alpha : 0u;
	k.hasAlpha = hasAlpha;
	k.noDepth = noDepth ? 1 : 0;
	k.rwZw = (unsigned)rwZw; k.drvZw = (unsigned)drvZw; k.zw = (unsigned)zw;
	k.rwZen = (unsigned)rwZen; k.drvZen = (unsigned)drvZen; k.zen = (unsigned)zen;
	k.drvZf = (unsigned)drvZf; k.zf = (unsigned)zf;
	k.aTest = (unsigned)aTest; k.aFn = (unsigned)aFn; k.aRef = (unsigned)aRef;
	k.rwFn = (unsigned)rwFn; k.rwRef = (unsigned)rwRef;
	k.blend = (unsigned)blend; k.src = (unsigned)src; k.dst = (unsigned)dst;
	k.rwVtx = (unsigned)rwVtx; k.rwSrc = (unsigned)rwSrc; k.rwDst = (unsigned)rwDst;
	const auto keyEq = [](const BldWallDepthKey &a, const BldWallDepthKey &b) -> bool {
		return a.where == b.where && a.tex == b.tex && a.ps == b.ps
		    && a.matA == b.matA && a.hasAlpha == b.hasAlpha && a.noDepth == b.noDepth
		    && a.rwZw == b.rwZw && a.drvZw == b.drvZw && a.zw == b.zw
		    && a.rwZen == b.rwZen && a.drvZen == b.drvZen && a.zen == b.zen
		    && a.drvZf == b.drvZf && a.zf == b.zf
		    && a.aTest == b.aTest && a.aFn == b.aFn && a.aRef == b.aRef
		    && a.rwFn == b.rwFn && a.rwRef == b.rwRef
		    && a.blend == b.blend && a.src == b.src && a.dst == b.dst
		    && a.rwVtx == b.rwVtx && a.rwSrc == b.rwSrc && a.rwDst == b.rwDst;
	};
	bool known = false;
	for(int i = 0; i < s_seenCount; i++){
		if(keyEq(s_seen[i], k)){
			known = true;
			break;
		}
	}
	const bool transition = (s_lastNoDepth >= 0 && s_lastNoDepth != k.noDepth);
	s_lastNoDepth = k.noDepth;
	// First 8 lines per process unconditional; after that a new distinct tuple
	// or a NODEPTH<->ok status transition (even when the seen-set is full).
	const bool candidate = !known && (s_seenCount < 64 || transition);
	bool emit = false;
	if(s_linesTotal < 8)
		emit = true;
	else if(candidate && s_wdWinLines < s_wdWinMax)
		emit = true;
	if(!emit){
		s_seenHits++;
		if(candidate)
			s_winSuppressed++;
		return;
	}
	// Commit the seen-set entry only when the line is really emitted, so a
	// tuple suppressed by the window budget stays eligible for the next window.
	if(!known && s_seenCount < 64)
		s_seen[s_seenCount++] = k;
	if(s_linesTotal >= 8)
		s_wdWinLines++;
	s_linesTotal++;
	s_sumLogged++;
	if(noDepth)
		s_sumNodepth++;
	if(probe)
		s_sumProbeLines++;
	else
		s_sumBadLines++;

	dbglog("[WallDepth] %s%s tex='%s' ps=%p matA=%u hasAlpha=%d "
	       "zw(rw=%u drv=%u dev=%u) zen(rw=%u drv=%u dev=%u) zf(drv=%u dev=%u) "
	       "atest(dev=%u fn=%u ref=%u | rw fn=%u ref=%u) "
	       "blend(dev=%u src=%u dst=%u | rw vtx=%u src=%u dst=%u)",
	       where, noDepth ? " NODEPTH" : "",
	       (material && material->texture && material->texture->name) ? material->texture->name : "",
	       ps, material ? (unsigned)material->color.alpha : 0u, hasAlpha,
	       (unsigned)rwZw, (unsigned)drvZw, (unsigned)zw,
	       (unsigned)rwZen, (unsigned)drvZen, (unsigned)zen,
	       (unsigned)drvZf, (unsigned)zf,
	       (unsigned)aTest, (unsigned)aFn, (unsigned)aRef,
	       (unsigned)rwFn, (unsigned)rwRef,
	       (unsigned)blend, (unsigned)src, (unsigned)dst,
	       (unsigned)rwVtx, (unsigned)rwSrc, (unsigned)rwDst);
}

// =============================================================================
// [DoorWall] bounded interior black-wall receipt (PBR mesh loop)
// -----------------------------------------------------------------------------
// Evidence (cutscene capture 1/3): the garage-door area / interior wall behind
// the cruiser is a near-black mass while the rest of the scene is lit. The
// [BldBlack] interior probe already ties ONE line to an interior frame, but it
// runs at the Switch for the FIRST mesh only and its c24 field is "-" for every
// pipe but PBR. This is the focused per-mesh sibling for the DoorWall class:
//   tex/ras/d3d  stage-0 identity the draw binds (effective, white fallback
//                included - the exact rule bldSetTexture binds by)
//   matCol       effective material colour (white when the branch substitutes)
//   surfA/surfD  effective surface props (the c20 inputs)
//   c4/c24       the ambient block the VS and PS really receive
//   tcAmb        raw timecycle source (pre-guard)
//   ext4/raised  exterior-equivalent ambient of the same frame and whether
//                the raise in CustomBuildingPipeline__Update applied it (the
//                interior-exemption comparison; see the block there)
//   ps           the pixel shader bound for this mesh
//   blend/zw     device draw state (the authority)
// Bounded: BLD_DOORWALL_PROBES unconditional lines per process (liveness, like
// the session [BldBlack] probe), then at most BLD_DOORWALL_RISK_PER_FRAME
// verdict lines per frame behind the 2 s throttle. The VS colour scan runs
// only for a draw that already failed the cheap lower-bound pre-filter.
// =============================================================================
static const int BLD_DOORWALL_PROBES = 8;	// unconditional lines, whole process
static const int BLD_DOORWALL_RISK_PER_FRAME = 2;
static int s_dwProbes = 0;
static unsigned int s_dwFrame = 0xFFFFFFFFu;
static int s_dwRisk = 0;

static void
bldDoorWallReceipt(RpAtomic *atomic, RpMaterial *material,
                   const RwRGBA &effCol, float effAmb, float effDiff,
                   const RwRGBAReal &c4, const float *c24, void *ps)
{
	if(CGame__currArea == NULL || *CGame__currArea == 0)
		return;	// interior frames only (same test as AmbientIsInterior)
	if(material == NULL)
		return;
	const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
	if(frame != s_dwFrame){
		s_dwFrame = frame;
		s_dwRisk = 0;
	}
	const bool probe = s_dwProbes < BLD_DOORWALL_PROBES;
	if(probe)
		s_dwProbes++;
	// Cheap lower bound first: the VS colour is saturate(prelight*surfD +
	// ambient*surfA + lights)*matCol and every term is >= 0, so a bright bound
	// proves the draw cannot be black without reading a single vertex.
	const bool suspect = bldVSFloorNeeded(c4, effAmb, effCol) ||
	                     bldBlackReason(buildingAmbient, material, effCol) != NULL;
	if(!probe){
		if(!suspect || s_dwRisk >= BLD_DOORWALL_RISK_PER_FRAME ||
		   !dbglog_throttle("DoorWall"))
			return;
		s_dwRisk++;
	}
	BldVSColor vc = {};
	if(suspect)
		vc = bldVSColorFloor(atomic, c4, effAmb, effDiff, effCol);
	RwUInt32 rwZ = 0;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
	DWORD devZ = 0, devBlend = 0, devSrc = 0, devDst = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
	}
	IDirect3DTexture9 *effD3d = NULL;
	RwTexture *effTex = bldEffectiveTexture(material->texture, &effD3d);
	const char *why = bldReceiptWhy(buildingAmbient, material, effCol,
	                               effAmb, effDiff, vc);
	// Real verdict fallback (never the literal "probe"): DoorWall has no
	// TAC classifier, so black-tex cannot fire here; the provable buckets
	// (material-zero / no-texture / ambient-zero) still apply.
	const int dwVerdict = bldBlackVerdict(c4, material, effCol, effAmb, effDiff,
	                                       TAC_UNKNOWN, effTex, effD3d != NULL, vc);
	dbglog("[DoorWall] why=%s probe=%d tex='%s' ras=%p d3d=%p matCol=%u,%u,%u,%u surfA=%.3f surfD=%.3f "
	       "c4=(%.4f,%.4f,%.4f) c24=(%.4f,%.4f,%.4f) tcAmb=(%.3f,%.3f,%.3f) "
	       "in4=(%.4f,%.4f,%.4f) ext4=(%.4f,%.4f,%.4f) raised=%d ps=%p "
	       "vsLum=%.4f..%.4f n=%d zw(rw=%u dev=%u) blend(dev=%u src=%u dst=%u) atomic=%p",
	       why ? why : bldBlackVerdictName(dwVerdict), probe ? 1 : 0,
	       (effTex && effTex->name[0]) ? effTex->name : (effTex ? "(white)" : "(none)"),
	       (void*)(effTex ? effTex->raster : NULL), (void*)effD3d,
	       (unsigned)effCol.red, (unsigned)effCol.green,
	       (unsigned)effCol.blue, (unsigned)effCol.alpha,
	       effAmb, effDiff,
	       c4.red, c4.green, c4.blue,
	       c24[0], c24[1], c24[2],
	       (float)CTimeCycle_GetAmbientRed(),
	       (float)CTimeCycle_GetAmbientGreen(),
	       (float)CTimeCycle_GetAmbientBlue(),
	       s_doorWallAmbIn.red, s_doorWallAmbIn.green, s_doorWallAmbIn.blue,
	       s_doorWallAmbExt.red, s_doorWallAmbExt.green, s_doorWallAmbExt.blue,
	       s_doorWallAmbRaised ? 1 : 0, ps,
	       vc.minLum, vc.maxLum, vc.sampled,
	       (unsigned)rwZ, (unsigned)devZ,
	       (unsigned)devBlend, (unsigned)devSrc, (unsigned)devDst,
	       (void*)atomic);
}

// Per-callback VERTEXALPHAENABLE bracket: L1 save, all-layer hand-back.
// Every building cb pushes VERTEXALPHAENABLE per mesh through
// buildingPipe_setVertexAlpha (L1 + the L2/L3 ALPHABLENDENABLE mirror) and
// none of them handed it back, so the last mesh's value survived into every
// later pass. The restore re-pushes all three layers: an L1-only set can
// no-op against an unchanged cache while the device still holds the mesh
// value (the desync vehiclePipe_setupMaterial documents).
static RwUInt32
buildingPipe_saveVertexAlpha(void)
{
	RwUInt32 saved = FALSE;
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &saved);
	return saved;
}

static void
buildingPipe_restoreVertexAlpha(RwUInt32 saved)
{
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)saved);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, saved ? TRUE : FALSE);
	// L1/L2 -> ONE flush -> L3 (stateTxnEnd order, statecontract.cpp:457):
	// the flush is applied[]-gated and commits pending[] together, so no
	// later pre-draw flush can still hold a stale entry for this state; the
	// raw pin below is then the LAST word on the device.
	_rwD3D9RenderStateFlushCache();
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, saved ? TRUE : FALSE);
}

// Per-mesh alpha decision shared by the PS2/Xbox/PBR/Sphere cbs. WIND meshes
// pack wind data in the vertex-alpha lane, so for them only the material
// alpha counts; every other mesh blends its vertex alpha in.
bool
buildingPipe_meshHasAlpha(RxD3D9InstanceData *inst, bool vertexAlphaIsAlpha)
{
	if(vertexAlphaIsAlpha)
		return inst->vertexAlpha || inst->material->color.alpha != 255;
	return inst->material->color.alpha != 255;
}

// Cutout alpha-test policy shared by the [Tree] receipt and the PBR forced
// test block: does the ENTRY alpha test already implement a binary-mask
// cutout? TAC_CUTOUT only proves the mask is 0/255, so every test that
// discards alpha 0 without hiding opaque texels separates the same leaves:
// GREATER for any ref < 255 (at 255 it keeps nothing) and GREATEREQUAL for
// any ref >= 1 (at 0 it keeps the holes). Anything else (ALWAYS keeps the
// holes, LESS hides the leaves, NEVER hides everything, EQUAL is arbitrary)
// is not a cutout and the fixed GREATER@0x60 fallback stays justified there.
bool
buildingPipe_cutoutEntryTestKeepsMask(RwUInt32 func, RwUInt32 ref)
{
	if(func == rwALPHATESTFUNCTIONGREATER)
		return ref < 255;
	if(func == rwALPHATESTFUNCTIONGREATEREQUAL)
		return ref >= 1;
	return false;
}

// Tree alpha (W7-5a) bind for one mesh: FF's tree cutout/lighting PS, drop-in
// compatible with the simple-PS interface (s0 diffuse, c0 colorScale,
// c1 treeAlpha, c24 ambient, COLOR0). The c1/c24 upload runs on EVERY tree
// mesh bind: c1 is also written per mesh by other consumers (the detail
// branch of buildingPipe_selectPS, PipeChain_ClassifyBegin), so a
// once-per-atomic cache could hand the tree PS another mesh's constants
// (wrong alphamul / alphaRef -> wrong cutout). The upload is two constant
// sets, only for tree atomics, and only while the Console profile binds the
// PS at all - the default Off profile never reaches it. Returns the bound PS
// handle, or NULL when no tree PS was bound, so a caller tracking this
// mesh's PS can update it.
static void *
buildingPipe_bindTreeAlpha(RpAtomic *atomic, RpMaterial *material)
{
	// legacyFaithful (B6): skip the TreeAlpha PS bind (mod-only shader).
	if(bldLegacyFaithful())
		return NULL;
	// Per-material gate (foliage-chroma lane): the AUTO soft-cutout bind and
	// its Q28 texel scale follow the material being drawn, not materials[0]
	// of the atomic. material == NULL falls back to the atomic's first
	// material (same decision as before).
	if(!TreeAlpha_ActiveMaterial(atomic, material))
		return NULL;
	TreeAlpha_Upload();	// PS c1 (treeAlpha) + c24 (buildingAmbient)
	void *treePS = GetTreeAlphaPS();
	if(treePS)
		buildingPipe_bindPS(treePS, "treealpha_ps");
	return treePS;
}



// =============================================================================
// Three-layer alpha/blend repair — the alpha/blend half of pipeForceCullMode
// (pipelinecommon.cpp:883 documents the layer model):
//   (1) the rw cache behind RwRenderStateSet/Get,
//   (2) the D3D9 driver cache behind RwD3D9SetRenderState (pending[]+dirty
//       list, flushed by _rwD3D9RenderStateFlushCache before every draw and
//       ONLY where pending[] differs from applied[]),
//   (3) the raw IDirect3DDevice9 state.
//
// A state only ever moves layer (3) when its layer-(2) value CHANGES (the
// flush is applied[]-gated, so it can never repair a device that drifted
// behind an unchanged cache). pipeEnterAlphaMode canonicalises (1) and (2)
// at pipe entry but reaches (2) only through RwD3D9SetRenderState — when the
// cache already holds the canonical value (TRUE / ref / SRCALPHA / ADD) the
// set is a no-op and the stale device value survives the whole atomic.
// Raw (3) writers that create that divergence: postfx Save/RestoreRawGeomStates
// raw-restores D3DRS_ALPHABLENDENABLE/SRCBLEND/DESTBLEND/BLENDOP from a
// snapshot that can already disagree with the caches, DepthHook writes raw
// ZENABLE, and the PBR cb's RenderIBLBuffer does raw D3DRS writes of its own.
//
// Observed evidence — skygfx_dbg.log throttled "[PipeAlpha] entry resync"
// lines at building entry (146 samples, one run):
//   dev src=5 dst=6 vtx=0 op=1 test=0 rw ref=0/1 fn=5   25 samples — device
//       alpha TEST off while a live alpha mesh is about to draw
//   dev ... op=4294967295                                1 sample — garbage
//       BLENDOP
//   rw ref=0                                             114 samples — the
//       degenerate GREATEREQUAL@0 "accept everything" ref pipeEnterAlphaMode
//       has to repair cache-side
// An alpha-cutout road decal mesh is drawn with VERTEXALPHAENABLE=FALSE
// (material alpha 255, no vertex alpha) and relies ONLY on the alpha test to
// discard its transparent texels. With the device test off (or ref stuck at
// 0 under GREATEREQUAL) every texel is accepted and, blending being off by
// design, the cutout region's RGB=0 lands unmodulated: a solid black pool
// that follows the decal texture's splatter shape — the road-decal artifact,
// in EVERY building pipe (PS2/GTAIV/Xbox/PBR all route through the Switch).
//
// Fix: re-push (1) into (2), then raw-force (2) -> (3). Same deterministic-
// entry contract as pipeForceCullMode / pipeEnterAlphaMode; unconditional
// device write, so a no-op at either cache still repairs layer (3).
//
// Two gaps this revision closes (both reachable from the standalone
// CSkidmarks__Render call site, which has no pipeEnterAlphaMode in front):
//   * ref==0 was passed through untouched — GREATEREQUAL@0 accepts every
//     texel, so the helper raw-pushed the very degenerate it exists to kill;
//   * D3DRS_SEPARATEALPHABLENDENABLE (+SRCBLENDALPHA/DESTBLENDALPHA/
//     BLENDOPALPHA) and D3DRS_COLORWRITEENABLE have no rw render state at
//     all, so nothing else in the codebase could ever repair them at layer
//     (3): a leaked separate-alpha mask rewrites DESTINATION ALPHA for every
//     later draw, a leaked colour-write mask drops RGB entirely and leaves
//     the frame's cleared (black) content — the "huge black floor".
//     (STENCILENABLE and D3DRS_TEXTUREFACTOR are deliberately NOT forced
//     here: stencil is owned by the game's own shadow passes and TFACTOR is
//     not part of the alpha block. D3DTSS_* stage ops are also left alone —
//     they are ignored whenever a pixel shader is bound, which every building
//     cb does, and stage 0 is re-authored per material by RW's
//     D3D9SetRenderMaterialProperties; stages 1-3 are already DISABLEd by
//     buildingPipe_cleanup on every cb exit.)
// =============================================================================
// Raw-write epoch (pipelinecommon.cpp) - shared so this pin and
// pipeEnterAlphaMode's see the same raw device writes.
extern unsigned pipeRawEpoch(void);
// L2 check for the raw-only alpha block (pipelinecommon.cpp): an L2-only
// writer (setMoonAlphaBlendStates) is invisible to both the rw tuple and
// the epoch, so the pin validates that block explicitly.
extern bool pipeAlphaRawBlockClean(void);

// Last full canonical pin of this helper: the epoch at completion plus
// the rw tuple it left in the cache. Re-entering is skipped only when the
// epoch is unchanged (no un-mirrored device write since) AND the tuple
// matches, i.e. every write below would rewrite the value already there.
struct PipeAlphaBlockPin {
	unsigned epoch;
	int fn, ref, src, dst, vtx;
	bool valid;
};
static PipeAlphaBlockPin s_alphaBlockPin = { 0, 0, 0, 0, 0, 0, false };

// =============================================================================
// [BldAlphaProbe] at-draw alpha/blend device probe (window black-fade lane,
// docs/reports/window-black-fade.md - DEFERRED ROOT CAUSE, read-only probe).
// -----------------------------------------------------------------------------
// The evidence frame (20:25) had no surviving log, so the lane shipped NO
// speculative fix. This receipt is the closure instrument: it captures the
// LIVE D3D9 device alpha/blend tuple at the actual building draw of every
// alpha-blended (window/glass, hasAlpha=1) mesh, where a leaked state reads
// black: an alpha window drawn with blending off (opaque dark glass) or with
// a non-canonical blend pair (SRCBLEND/DESTBLEND other than
// SRCALPHA/INVSRCALPHA) renders its transparent texels as solid black.
//
// Unlike [BldBlack]/[WallDepth] (bldDiagHot-gated) this is NOT gated on diag
// hot: it must fire in the stock-INI repro run. Cost is bounded four ways:
//   * only hasAlpha=1 draws read the device (opaque walls pay nothing);
//   * at most BLD_ALPHA_PROBE_PER_FRAME (=8) probed draws per frame
//     (6 device GetRenderState each, worst case 48/frame - same order as
//     [WallDepth]'s documented <=10/frame readback budget);
//   * change-triggered: a draw is only reported when the live tuple differs
//     from the last reported one (no per-frame spam);
//   * first BLD_ALPHA_PROBE_UNTHROTTLED (=8) changes print unconditionally,
//     everything after runs through the global 2 s dbglog_throttle window.
//
// Entry snapshot (s_alphaEntrySnap, filled by bldAlphaEntryCapture in the
// Switch right after pipeEnterAlphaMode()/pipeForceAlphaBlock()) records the
// fast/slow proxy: pipeEnterAlphaMode's fast path (pipeline_state.cpp:1311,
// PipeAlphaPinHolds :1264-1275) is file-static there and NOT reachable from
// this file (pipeline_state.cpp is outside this lane's write scope). What IS
// reachable: pipeRawEpoch() (bumped by every sanctioned L3 write) and
// pipeAlphaRawBlockClean() (L2 raw-only block vs canonical table). The entry
// snapshot therefore carries: epoch before -> after the enter call (a change
// means the slow path re-wrote L3), rawClean after entry, and the live device
// tuple right after the entry repairs - any non-canonical value there
// (src!=5 || dst!=6 || op!=ADD || atest!=TRUE) while rawClean=1 is the
// fast-path-skipped-a-device-drift signature this lane named
// (buildingPipe.cpp:1673-1678).
// =============================================================================
struct BldAlphaEntrySnap {
	bool     valid;
	unsigned epochPre;
	unsigned epochPost;
	int      rawClean;
	DWORD    dev[6];	// atest, afunc, aref, src, dst, op (live device, post-entry)
};
static BldAlphaEntrySnap s_alphaEntrySnap = {};

// Live device alpha/blend tuple (order: ATEST, AFUNC, AREF, SRC, DST, OP).
static void
bldAlphaProbeDevice(DWORD out[6])
{
	for(int i = 0; i < 6; i++)
		out[i] = 0xFFFFFFFFu;
	if(!d3d9device)
		return;
	d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &out[0]);
	d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &out[1]);
	d3d9device->GetRenderState(D3DRS_ALPHAREF, &out[2]);
	d3d9device->GetRenderState(D3DRS_SRCBLEND, &out[3]);
	d3d9device->GetRenderState(D3DRS_DESTBLEND, &out[4]);
	d3d9device->GetRenderState(D3DRS_BLENDOP, &out[5]);
}

// Switch-side entry snapshot: call AFTER pipeForceAlphaBlock() (all entry
// repairs done) with the pipeRawEpoch() value read BEFORE pipeEnterAlphaMode().
static void
bldAlphaEntryCapture(unsigned epochPre)
{
	BldAlphaEntrySnap &e = s_alphaEntrySnap;
	e.valid = true;
	e.epochPre = epochPre;
	e.epochPost = pipeRawEpoch();
	e.rawClean = pipeAlphaRawBlockClean() ? 1 : 0;
	bldAlphaProbeDevice(e.dev);
}

// At-draw probe: one call per building mesh draw immediately before the
// D3D9RenderDual/D3D9Render call, in all four callbacks. Read-only (device
// GetRenderState + rw cache reads + one log line on a state change).
static void
bldAlphaDrawProbe(const char *pipe, const RpMaterial *material, int hasAlpha)
{
	if(!hasAlpha || !d3d9device)
		return;
	enum {
		BLD_ALPHA_PROBE_PER_FRAME = 8,
		BLD_ALPHA_PROBE_UNTHROTTLED = 8
	};
	static unsigned s_frame = 0xFFFFFFFFu;
	static unsigned s_frameReads = 0;
	static bool s_lastValid = false;
	static DWORD s_last[6] = { 0, 0, 0, 0, 0, 0 };
	static unsigned s_changes = 0;
	static unsigned s_emitted = 0;

	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(frame != s_frame){
		s_frame = frame;
		s_frameReads = 0;
	}
	if(s_frameReads >= (unsigned)BLD_ALPHA_PROBE_PER_FRAME)
		return;
	s_frameReads++;

	DWORD dev[6];
	bldAlphaProbeDevice(dev);
	bool changed = !s_lastValid;
	if(!changed){
		for(int i = 0; i < 6; i++){
			if(dev[i] != s_last[i]){ changed = true; break; }
		}
	}
	if(!changed)
		return;	// change-triggered only: identical state never spends a line
	for(int i = 0; i < 6; i++)
		s_last[i] = dev[i];
	s_lastValid = true;
	s_changes++;
	bool emit;
	if(s_changes <= (unsigned)BLD_ALPHA_PROBE_UNTHROTTLED)
		emit = true;
	else
		emit = dbglog_throttle("BldAlphaProbe");
	if(!emit)
		return;
	s_emitted++;

	DWORD rwSrc = 0, rwDst = 0, rwVtx = 0;
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &rwSrc);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &rwDst);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &rwVtx);

	const BldAlphaEntrySnap &e = s_alphaEntrySnap;
	dbglog("[BldAlphaProbe] pipe=%s tex='%s' hasAlpha=%d "
	       "dev(atest=%u afunc=%u aref=%u src=%u dst=%u op=%u) "
	       "rw(src=%u dst=%u vtx=%u) "
	       "entry(valid=%d epoch=%u->%u rawClean=%d "
	       "dev atest=%u afunc=%u aref=%u src=%u dst=%u op=%u) "
	       "change=%u emitted=%u frame=%u",
	       pipe ? pipe : "?",
	       (material && material->texture && material->texture->name[0])
	           ? material->texture->name : "",
	       hasAlpha,
	       (unsigned)dev[0], (unsigned)dev[1], (unsigned)dev[2],
	       (unsigned)dev[3], (unsigned)dev[4], (unsigned)dev[5],
	       (unsigned)rwSrc, (unsigned)rwDst, (unsigned)rwVtx,
	       e.valid ? 1 : 0, e.epochPre, e.epochPost, e.rawClean,
	       (unsigned)e.dev[0], (unsigned)e.dev[1], (unsigned)e.dev[2],
	       (unsigned)e.dev[3], (unsigned)e.dev[4], (unsigned)e.dev[5],
	       s_changes, s_emitted, frame);
}

void
pipeForceAlphaBlock(void)
{
	// legacyFaithful (B5): skip the alpha-block pin entirely.
	if(bldLegacyFaithful())
		return;
	// ---- (1) rw cache is the authority for the states that have one ----
	// Pre-seeded: a failed RwRenderStateGet leaves the out-param untouched.
	int fnRaw  = rwALPHATESTFUNCTIONGREATEREQUAL;
	int refRaw = 1;
	int srcRaw = rwBLENDSRCALPHA;
	int dstRaw = rwBLENDINVSRCALPHA;
	int vtxRaw = 0;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &fnRaw);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &refRaw);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcRaw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dstRaw);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vtxRaw);

	// rw NA(0) / out-of-range never reaches the device (see
	// pipelinecommon pipeAlphaFuncToD3D / pipeBlendToD3D) — and pushing a
	// validated value into layer (2) while layer (1) keeps the raw one would
	// re-create the very cache/cache divergence this helper exists to kill,
	// so a repaired value is written back rw-side too.
	int fn  = (fnRaw  < rwALPHATESTFUNCTIONNEVER || fnRaw > rwALPHATESTFUNCTIONALWAYS)
	          ? rwALPHATESTFUNCTIONGREATEREQUAL : fnRaw;
	int ref = refRaw < 0 ? 0 : (refRaw > 255 ? 255 : refRaw);
	// ref==0 under GREATEREQUAL (and every other non-NEVER func) ACCEPTS EVERY
	// TEXEL — the exact degenerate pipeEnterAlphaMode repairs with its
	// effRef bump. This helper must repair it too: its standalone callers
	// (CSkidmarks__Render in main.cpp) go through it with NO
	// pipeEnterAlphaMode in front, so a rw-cached ref of 0 used to be
	// raw-pushed straight to the device as GREATEREQUAL@0. The rw side is
	// written back as well (line below) so layers (1)/(2)/(3) all agree;
	// pipeExitAlphaMode still restores the caller's own saved ref afterwards.
	if(ref == 0 && fn != rwALPHATESTFUNCTIONNEVER)
		ref = 1;
	int src = (srcRaw <= rwBLENDNABLEND || srcRaw > rwBLENDSRCALPHASAT)
	          ? rwBLENDSRCALPHA : srcRaw;
	int dst = (dstRaw <= rwBLENDNABLEND || dstRaw > rwBLENDSRCALPHASAT)
	          ? rwBLENDINVSRCALPHA : dstRaw;
	int vtx = vtxRaw ? 1 : 0;

	// Fast path: nothing raw-written the device behind the caches since
	// the last full pin and the rw tuple still holds the repaired values,
	// so every rw/L2 write and every raw pin below is a no-op. The stored
	// tuple is the POST-repair one and the repairs are idempotent, so
	// raw == stored means repair(raw) == raw.
	if(d3d9device && s_alphaBlockPin.valid &&
	   s_alphaBlockPin.epoch == pipeRawEpoch() &&
	   s_alphaBlockPin.fn  == fnRaw && s_alphaBlockPin.ref == refRaw &&
	   s_alphaBlockPin.src == srcRaw && s_alphaBlockPin.dst == dstRaw &&
	   s_alphaBlockPin.vtx == vtxRaw &&
	   pipeAlphaRawBlockClean())
		return;

	if(fn  != fnRaw)  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)fn);
	if(ref != refRaw) RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)ref);
	if(src != srcRaw) RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)src);
	if(dst != dstRaw) RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)dst);
	if(vtx != vtxRaw) RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)vtx);

	// ---- (1) -> (2): RwD3D9SetRenderState writes the driver cache even when
	// an rw-only set would no-op against an unchanged rw cache ----
	// D3DRS_* are the D3D domain, `fn` is the rw domain — convert, never
	// pass the rw value straight down (see pipeAlphaFuncToD3D).
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D((RwUInt32)fn));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)ref);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, (RwUInt32)src);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, (RwUInt32)dst);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, vtx ? TRUE : FALSE);
	// These two have NO rw render state — only the driver cache can carry
	// them, so they must be forced the way pipeEnterAlphaMode forces them
	// (alpha test ON, blend op ADD) or nothing else ever repairs them.
	RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	// Raw-only members of the same block (they have no rw render state either):
	//   SEPARATEALPHABLENDENABLE + its three alpha factors — setMoonAlphaBlendStates
	//     (main.cpp) pushes separate-alpha ON with DESTBLENDALPHA=ZERO and its
	//     restore only clears the enable bit through the driver cache; a device
	//     stuck ON recomposites DESTINATION ALPHA for every draw afterwards and
	//     the postfx chain reads that channel back.
	//   COLORWRITEENABLE — a leaked channel mask drops RGB writes entirely, so
	//     the frame keeps whatever the clear left (a black floor).
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_SRCALPHA);
	RwD3D9SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
	RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALL);

	// ---- (2) -> (3): read the driver cache back (exactly the value the
	// flush would push) and raw-write it. The flush is applied[]-gated, so
	// this unconditional write is the only thing that repairs layer (3). ----
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;

	static const D3DRENDERSTATETYPE ids[12] = {
		D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF, D3DRS_ALPHAFUNC,
		D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP,
		D3DRS_ALPHABLENDENABLE,
		D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SRCBLENDALPHA,
		D3DRS_DESTBLENDALPHA, D3DRS_BLENDOPALPHA,
		D3DRS_COLORWRITEENABLE,
	};
	static const RwUInt32 fallback[12] = {
		TRUE, 1, (RwUInt32)D3DCMP_GREATEREQUAL, (RwUInt32)D3DBLEND_SRCALPHA,
		(RwUInt32)D3DBLEND_INVSRCALPHA, (RwUInt32)D3DBLENDOP_ADD, FALSE,
		FALSE, (RwUInt32)D3DBLEND_SRCALPHA, (RwUInt32)D3DBLEND_INVSRCALPHA,
		(RwUInt32)D3DBLENDOP_ADD, D3DCOLORWRITEENABLE_ALL,
	};

	// Device readback only for the throttled evidence trail (a raw
	// GetRenderState per atomic would cost more than the repair itself).
	unsigned drifted = 0;
	bool check = dbglog_throttle("bld_alpha");
	// Both alpha-func DOMAINS in the same line so one live session proves the
	// conversion end-to-end: `fn` is the rw-cache value (RW domain),
	// `wantFn` is what pipeAlphaFuncToD3D maps it to and what the loop below
	// pushes, `devFn` is what the device was actually comparing against
	// BEFORE the repair (D3D domain). Pre-seeded to wantFn so a failed Get
	// can never fabricate a mismatch.
	RwUInt32 wantFn = pipeAlphaFuncToD3D((RwUInt32)fn);
	RwUInt32 devFn = wantFn;
	if(check){
		DWORD have = (DWORD)wantFn;
		dev->GetRenderState(D3DRS_ALPHAFUNC, &have);
		devFn = (RwUInt32)have;
	}
	for(int i = 0; i < 12; i++){
		RwUInt32 want = fallback[i];
		RwD3D9GetRenderState(ids[i], &want);
		if(check){
			DWORD have = (DWORD)want;
			dev->GetRenderState(ids[i], &have);
			if((RwUInt32)have != want)
				drifted |= 1u << i;
		}
		dev->SetRenderState(ids[i], want);
	}

	// Record the completed pin: until the next raw-only write the device
	// and the rw cache hold exactly these values.
	s_alphaBlockPin.epoch = pipeRawEpoch();
	s_alphaBlockPin.fn    = fn;
	s_alphaBlockPin.ref   = ref;
	s_alphaBlockPin.src   = src;
	s_alphaBlockPin.dst   = dst;
	s_alphaBlockPin.vtx   = vtx;
	s_alphaBlockPin.valid = true;

	if(drifted || (check && devFn != wantFn))
		dbglog("[BUILDING] alpha/blend layer-3 drift repaired (mask=0x%03X: "
		       "test|ref|func|src|dst|op|blend|sepA|srcA|dstA|opA|cwr) "
		       "rw fn=%d -> d3d want=%u dev d3d=%u (rw ref=%d)",
		       drifted, fn, wantFn, devFn, ref);
}






// =============================================================================
// UN6 M3: shared callback envelope (bldEnvelopeEnter / bldEnvelopeExit)
// -----------------------------------------------------------------------------
// The four building callbacks bracket their variant-specific bodies with the
// same state envelope: the BuildingRenderState snapshot, the stage-0 sampler
// entry (matS0Entry), the per-mesh VERTEXALPHAENABLE value and the TreeAlpha
// alpha-ref push - handed back in exact reverse order at the exit, followed by
// the variant's shader/sampler handoff. The SAVE POSITION is deliberately NOT
// part of the helper: each callback calls bldEnvelopeEnter at its own site and
// the variant id only selects the ordering that site has always had, so
// per-variant ordering is preserved by construction
// (docs/reports/building-variants-unified.md §5, §7.3/§7.4):
//   PS2/IV - enter after the setup constants (DN/env/eye/lights); the
//            TreeAlpha push sits BEFORE the vertex-alpha save here (this
//            callback's own historical order), restore after the mesh loop.
//   Xbox   - enter BEFORE the !frame check so the early return restores too;
//            the TreeAlpha push is deferred until after that check (the
//            asymmetry §7.4 says the envelope must not "fix").
//   Sphere - enter at callback entry.
//   PBR    - enter AFTER the IBL re-assert block, so the restored tuple is the
//            repaired canonical baseline, not the Im2D leftovers (§7.3).
// =============================================================================
struct BldEnvelope {
	BuildingRenderState rs;
	BldSamplerState matS0Entry;
	RwUInt32 savedVtxAlpha;
};

static void
bldEnvelopeEnter(BldVariantId id, BldEnvelope *e, RpAtomic *atomic)
{
	buildingPipe_saveRenderState(&e->rs);
	// Stage-0 sampler entry (mip guard inside bldSetTexture): handed back at
	// cb exit so the material walk's MIPFILTER write never leaks.
	e->matS0Entry.valid = false;
	if(id == BLD_V_PS2 || id == BLD_V_IV){
		// PS2/IV order: ref push, then the vertex-alpha snapshot.
		// legacyFaithful (B6): TreeAlpha ref bracket skipped.
		if(!bldLegacyFaithful())
			TreeAlpha_ApplyAlphaRef(atomic, e->rs.alpharef);
		e->savedVtxAlpha = buildingPipe_saveVertexAlpha();
		return;
	}
	// The per-mesh VERTEXALPHAENABLE set in the loop is not covered by
	// BuildingRenderState: the last mesh's value used to survive past the cb
	// into every later pass. Hand it back through L1 + the L2/L3
	// ALPHABLENDENABLE mirror (same pattern as the Xbox cb).
	e->savedVtxAlpha = buildingPipe_saveVertexAlpha();
	if(id != BLD_V_XBOX){
		// Xbox pushes after its !frame early return (the caller site); every
		// other callback pushes here, right after the snapshot.
		// legacyFaithful (B6): TreeAlpha ref bracket skipped.
		if(!bldLegacyFaithful())
			TreeAlpha_ApplyAlphaRef(atomic, e->rs.alpharef);
	}
}

// Exit: the four hand-backs in today's order (vtx alpha -> tree ref ->
// render state -> stage-0 sampler), then the variant's handoff. bldDedupLog
// stays with the caller so the [BldDedup] line keeps its position after the
// handoff. The Xbox !frame early return does NOT call this: it restores only
// the vtx-alpha value and the render state (no tree push happened yet, no
// sampler was captured) - the asymmetry §7.4 requires preserving.
static void
bldEnvelopeExit(BldVariantId id, BldEnvelope *e, const BldSamplerState *iblS3Entry = NULL)
{
	buildingPipe_restoreVertexAlpha(e->savedVtxAlpha);
	// Undo the tree-alpha ref push (L1/L2/L3) before the cb-entry snapshot is
	// handed back - paired with bldEnvelopeEnter above on every path.
	// legacyFaithful (B6): no ref push means no restore.
	if(!bldLegacyFaithful())
		TreeAlpha_RestoreAlphaRef();
	buildingPipe_restoreRenderState(&e->rs);
	if(e->matS0Entry.valid)
		bldSamplerSet(0, &e->matS0Entry);
	switch(id){
	case BLD_V_PS2:
	case BLD_V_IV:
	case BLD_V_XBOX:
		buildingPipe_cleanup();
		break;
	case BLD_V_SPHERE:
		// Shader handoff (same as buildingPipe_cleanup; the Sphere cb does not
		// call it): do not leave sphereBuildingVS/simpleFogPS bound.
		RwD3D9SetVertexShader(NULL);
		RwD3D9SetPixelShader(NULL);
		break;
	case BLD_V_PBR:
		// PBR cb never called buildingPipe_cleanup alone (the PS2/Xbox cbs
		// do) and additionally raw-binds s3 (g_iblTex), s4 (normal buffer)
		// and s5 (forward+ tile). Leave a clean handoff: vehicles rebind what
		// they need, but FFP/HUD/particle draws between the building and
		// vehicle passes must not keep sampling the PBR samplers or a stage1
		// colour op the env/Xbox passes may have left enabled from an earlier
		// pipe.
		buildingPipe_cleanup();          // s1 unbind + stage1 COLOROP/ALPHAOP DISABLE
		bldInvalidateTexture(2);         // raw NULL bind below bypasses the dedupe
		RwD3D9SetTexture(NULL, 2);
		RwD3D9SetTexture(NULL, 3);
		RwD3D9SetTexture(NULL, 4);
		RwD3D9SetTexture(NULL, 5);
		// s3/s4/s5 were bound RAW above (dev->SetTexture — g_iblTex, the
		// normal buffer, the forward+ tile), so RW's per-stage texture cache
		// for them can still be NULL while the DEVICE still holds the
		// texture: the RwD3D9SetTexture(NULL, n) calls above then no-op
		// (cache already NULL) and the handoff leaves the IBL cubemap /
		// half-res normal buffer bound on stages the next pass may rebind as
		// render targets (feedback lock / black read). rw-set first keeps the
		// cache NULL, the raw call then guarantees the device side
		// regardless of what the cache thought.
		if(d3d9device){
			d3d9device->SetTexture(3, NULL);
			d3d9device->SetTexture(4, NULL);
			d3d9device->SetTexture(5, NULL);
			// HIGH-5: these raw SetSamplerState calls were OUTSIDE the guard
			// (null-deref on a lost device). Reset s3-s5 addressing the
			// vehicle cleanup also resets (CLAMP/POINT left behind would
			// stick on the next consumer of those stages).
			d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(3, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(4, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
			d3d9device->SetSamplerState(5, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(5, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
			d3d9device->SetSamplerState(5, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			d3d9device->SetSamplerState(5, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		}
		// Stage-3 sampler hand-back: this is the pair of the IBL force at the
		// bind (same bracket as vehiclePipe.cpp's EnvPBR exit). The canonical
		// reset in the guarded block still normalizes s4/s5 - and s3 when no
		// IBL was bound - while a bound IBL hands back exactly the entry
		// tuple, including a POINT entry that the [BldIblSamp] receipt
		// reports.
		if(iblS3Entry && iblS3Entry->valid)
			bldSamplerSet(3, iblS3Entry);
		// Stage2 ops: PBR never enables them, but an inherited MULTIPLYADD
		// from a prior pipeline would blend against an undefined texel.
		RwD3D9SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(3, D3DTSS_COLOROP, D3DTOP_DISABLE);
		RwD3D9SetTextureStageState(3, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

		RwD3D9SetVertexShader(NULL);
		RwD3D9SetPixelShader(NULL);
		break;
	}
}


// UN6 M4: role helper defined with the other extracted PBR blocks below; the
// PS2 callback (earlier in the file) shares the cluster-upload call site.
static void bldClusterUpload(void);

// File-level frame counters (promoted from function-static so they can be zeroed on device reset)
static int ps2FrameCount = 0;
static int xboxFrameCount = 0;
static int pbrFrameCount = 0;


// ---------------------------------------------------------------------------
// H3 chroma guard - yellow ambient window (yellow-decals-teals-recon.md §2 H3:
// timecycle ambient c4=(0.8432,0.8170,0.5232) B/R=0.62, (0.8773,0.8495,0.5782)
// B/R=0.66, (0.8790,0.8549,0.6321) B/R=0.72 vs neutral (0.5216,0.5216,0.5216)).
//
// bldUploadAmbient (bld_material.cpp:836) hands the building callbacks the
// raw timecycle chain; a warm colourSet/weather blend can collapse the BLUE
// channel under BOTH warm channels for a few frames, and ambient*surfAmb then
// warms EVERY building-pipe mesh synchronously through VS c4 / PS c24 - the
// synchronised all-mesh yellow flash co-factor H3. The guard floors blue at
// kBldAmbYellowBlueFrac * min(R,G) (0.75), i.e. it engages ONLY when blue sits
// below 75% of BOTH warm channels (the yellow hue sector), so:
//   * blue-dominant night ambient (B = max channel) passes byte-identical -
//     the deep-blue night look is untouched;
//   * neutral grey (R = G = B) and the mild warm window (0.8235,0.7490,0.6863)
//     pass byte-identical (0.6863 >= 0.75*0.7490 = 0.5618);
//   * red-dominant (G low, e.g. 0.9,0.1,0.1 -> floor 0.075 <= B) and cyan
//     (R low) ambients pass byte-identical - only the yellow direction is
//     guarded, nothing is re-graded;
//   * the three logged yellow windows get B floored to >=0.75*min(R,G)
//     (0.5232->0.613, 0.5782->0.637, 0.6321->0.641): B/R rises from
//     0.62/0.66/0.72 to ~0.73/0.73/0.73 and the cast reads neutral-warm.
// Raising only (never darkening) matches pipeline_ambient.cpp's VanillaGuard
// law; a single max(), no state, no per-frame slew - a static bound makes the
// one-frame excursion impossible outright, where a slew would only DELAY the
// same yellow landing. legacyFaithful bypasses (byte-identical raw chain, and
// those callers skip the constant upload anyway). The cutscene ambient pin /
// latch upstream (pipeline_ambient.cpp) is untouched: it feeds this value and
// only ever gets its B raised in the yellow sector.
// Receipt: [BldAmbGuard], throttled (dbglog_throttle "BldAmbGuard"), fields
// raw -> guarded + B/R before/after; [BldBlack] c24= reports the guarded value
// while rawAmb=/tcAmb= keep the pre-guard chain, so a trip is visible as
// c24.blue > floored rawAmb.blue. bldInteriorReceipt (bld_receipts.cpp:1395)
// still logs bldUploadAmbient() directly = PRE-guard (out of this file's
// write scope); its field is diagnostic-only and the guard never lowers a
// channel, so its black-mass verdicts are unaffected.
// ---------------------------------------------------------------------------
#define kBldAmbYellowBlueFrac	0.75f

static RwRGBAReal
bldUploadAmbientGuarded(void)
{
	RwRGBAReal amb = bldUploadAmbient();
	if(bldLegacyFaithful())
		return amb;	// byte-identical raw passthrough (B10 contract)
	float warm = min(amb.red, amb.green);
	float blueFloor = kBldAmbYellowBlueFrac * warm;
	// NaN/negative blue fails the ordered compare and passes through unchanged
	// (bldUploadAmbient already sanitised the chain at the source).
	if(amb.blue < blueFloor){
		float rawB = amb.blue;
		amb.blue = blueFloor;
		if(dbglog_throttle("BldAmbGuard"))
			dbglog("[BldAmbGuard] yellow-window raw=(%.4f,%.4f,%.4f) -> blue floor %.4f "
			       "guarded=(%.4f,%.4f,%.4f) B/R %.2f->%.2f",
			       amb.red, amb.green, rawB, blueFloor,
			       amb.red, amb.green, amb.blue,
			       rawB / max(amb.red, 1e-6f), amb.blue / max(amb.red, 1e-6f));
	}
	return amb;
}


void
CCustomBuildingDNPipeline__CustomPipeRenderCB_PS2(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	bldDedupReset();	// PERF3: per-callback set cache (see bldDedupReset)
	if(++ps2FrameCount % 300 == 1)
		dbglog("PS2Building: frame %d object=%p type=%d flags=0x%X", ps2FrameCount, object, type, flags);

	RpAtomic *atomic;
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpMaterial *material;
	RwInt32	numMeshes;
	CustomEnvMapPipeMaterialData *envData;
	RwBool hasAlpha;
	float colorScale;
	float fxParams[4];	// {shininess, lightmult, 0, 0} - whole register
	RwV4d envXform;
	RwMatrix envmat;
	RwV3d eye;
	float transform[16];
	RwMatrix ident;

	atomic = (RpAtomic*)object;
	RwMatrixSetIdentity(&ident);

	RwFrame* frame = (RwFrame*)atomic->object.object.parent;
	if(!frame) return;

	if (RWSRCGLOBAL(curCamera)) { _rwD3D9EnableClippingIfNeeded(object, type); }
	// NULL curCamera → 0x7FAD4D fault

	// IV shader swap decision for this callback: pipe selection + loaded
	// handles only, so it is constant across the mesh loop (the loop block
	// below documents the swap itself). Hoisted because the WIND tilt right
	// below needs to know whether the IV pair - which has no wind math - will
	// be bound.
	// GTA IV is an ordinary building pipe: buildingPipe == BUILDING_GTAIV.
	// legacyFaithful (B15): skip the IV shader swap entirely.
	bool wantIVBuilding = config && config->buildingPipe == BUILDING_GTAIV && !bldLegacyFaithful();
	bool ivBound = wantIVBuilding && gtaivBuildingVS && gtaivBuildingPS;
	// M2: the row selectPS resolves caps against. The IV pair has no selectPS
	// call site (its PS is fixed) - the iv row is set so [BldCaps] reports
	// what actually runs.
	bldSetActiveVariant(ivBound ? BLD_V_IV : BLD_V_PS2);

	pipeGetComposedTransformMatrix(atomic, transform);
	// W7-5a wind parity (treeWind.h): the IV shader pair has no wind math, so
	// a WIND atomic loses its sway in the IV branches while PS2/Xbox keep
	// their wind VS. The CPU object-space tilt is the documented substitute
	// (TreeWind_ApplyToTransform) and is a no-op for every other atomic.
	// Gated on config->treeWind so the default profile keeps the exact
	// current frame.
	// legacyFaithful (B11): CPU wind tilt skipped.
	if(config->treeWind && ivBound && !bldLegacyFaithful())
		TreeWind_ApplyToTransform(atomic, transform);
	RwD3D9SetVertexShaderConstant(REG_transform, transform, 4);

	buildingPipe_setupResEntry(repEntry, &resEntryHeader, &instancedData);
	if(!resEntryHeader)
		return;	// hardening: null res entry (PS2 envelope not entered yet)

	// [BldDraw] one-shot callback-entry receipt (bounded: dbglog_first). The
	// per-mesh [BldBlack] lines below are throttled after the probe budget, so
	// this line proves the callback ran and what it was handed even in a run
	// whose later lines are all silent.
	if(bldOneShot("BldPS2cb"))
		dbglog("[BldDraw] ps2_cb iv=%d meshes=%d amb=(%.3f,%.3f,%.3f) atomic=%p",
		       ivBound ? 1 : 0,
		       resEntryHeader ? (int)resEntryHeader->numMeshes : -1,
		       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
		       (void*)atomic);

	setDnParams(atomic);

	CustomBuildingEnvMapPipeline__SetupEnv(atomic, NULL, &envmat);
	RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);

	//for gloss - with null checks
	eye = buildingPipe_getEyePos();
	// float4 on purpose: RwD3D9Set*ShaderConstant copies whole registers, so
	// handing it the 3-float RwV3d reads 4 bytes past it (garbage/NaN in .w).
	float eyeP[4] = { eye.x, eye.y, eye.z, 0.0f };
	RwD3D9SetVertexShaderConstant(34, eyeP, 1);
	RwD3D9SetPixelShaderConstant(2, eyeP, 1);

	// ForcePS variants (rationale at vehiclePipe.cpp:2826, the _EnvPBR
	// sibling): the plain variants zero c5/c12 when the sun lacks
	// rpLIGHTLIGHTATOMICS -> missing sun spec / wrong L vector.
	// legacyFaithful (B8): skip direct-light uploads (VS/PS c5-c18).
	if(!bldLegacyFaithful()){
		pipeUploadLightColorForcePS(pDirect, REG_directCol);
		pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
	}

	// Forward+ clustered lights: upload c45/c48-c111 and bind the tile index
	// texture (s5) — same call/position as the PBR building cb.
	// pipeline=4 (BUILDING_GTAIV) dispatches HERE (switch below: GTAIV = PS2
	// cb + IV shader swap), and this cb never called SetConstants, so the
	// per-frame cull collected lights that never reached the GPU
	// ("collected N lights, gpu=0"). Guarded by the config flag; the callee
	// self-guards too (forwardplus.cpp:414) and clears stale c45/s5 when off.
	// NOTE (verified via fxc /dumpbin): the currently bound
	// GTAIVBuilding_ps.cso / GTAIVVehicle_ps.cso are 7-slot blends that do NOT
	// read c45 yet (the prebuilt GTAIVForwardPlus_*.cso in shaders/ are
	// unwired), so this fixes the upload path, not today's IV pixels.
	// legacyFaithful (B18): skip Forward+ clustered lights.
	if(config->forwardPlusEnable && bldVariantCap(BLD_CAP_FORWARD_PLUS) && !bldLegacyFaithful())
		bldClusterUpload();

	// UN6 M3: the shared state envelope. PS2's save position is HERE - after
	// the setup constants above (report §5: moving it changes the restored
	// tuple). The TreeAlpha ref push and the vertex-alpha save are ordered
	// inside the helper exactly as this callback always had them.
	BldEnvelope env;
	bldEnvelopeEnter(BLD_V_PS2, &env, atomic);
	int alphafunc = env.rs.alphafunc;
	int src = env.rs.src, dst = env.rs.dst;
	int fog = env.rs.fog, zwrite = env.rs.zwrite;

	void *meshPS = NULL;   // bound PS of this mesh, for the WIND probe
	bool mainVsOk = true;  // false when the mesh VS is missing -> skip the draw
	for(numMeshes = resEntryHeader->numMeshes; numMeshes--; instancedData++){
		material = instancedData->material;
		// A mesh without a material cannot be textured/coloured; every
		// consumer below (meshHasAlpha, matCol, surfProps, texture) would
		// deref it. Skip the mesh instead of faulting.
		if(!material){
			if(bldOneShot("BldNoMat_ps2"))
				dbglog("[BUILDING] ps2: mesh has NULL material -> skipped");
			continue;
		}
		// [BldBlack] dedupe baseline: the receipt reports the skips this mesh
		// accumulated (the counters themselves are cumulative).
		const unsigned bldSkipBind0 = s_bldDedupBindSkips;
		const unsigned bldSkipConst0 = s_bldDedupConstSkips;
		const unsigned bldSkipTex0 = s_bldDedupTexSkips;
		colorScale = 1.0f;
		if(material->texture)
			colorScale = config->ps2ModulateBuilding ? 255.0f/128.0f : 1.0f;
		// Resolves the white fallback and reports whether stage 0 ended on a
		// sampleable texture; the draws below are skipped when it did not
		// (never draw against an unknown s0).
		const bool stage0Ok = bldSetTexture(material->texture, 0, &env.matS0Entry);
		if(!stage0Ok)
			bldLogStage0Skip("ps2", material);
		float colorScaleP[4] = { colorScale, 0.0f, 0.0f, 0.0f };
		bldSetPSConst(0, colorScaleP, 1);
		bldSetVSConst(REG_shaderParams, colorScaleP, 1);

		buildingPipe_setUVTransform(material, &ident);


		// Q43: EDED WIND consumer default-off; ededWindEnable=0 keeps the
		// pre-attach DEFAULT behaviour (no WIND VS swap / no WIND alpha lane).
		DefinedVertexShader definedVertexShader =
			(config && config->ededWindEnable != 0)
				? (DefinedVertexShader)GetDefinedShader(atomic)
				: DefinedVertexShader::DEFAULT;

		hasAlpha = buildingPipe_meshHasAlpha(instancedData,
			definedVertexShader != DefinedVertexShader::WIND);

		buildingPipe_setVertexAlpha(hasAlpha);

		// legacyFaithful (B7): skip the matCol shader upload.
		if(!bldLegacyFaithful())
			pipeUploadMatCol(flags, material, REG_matCol);

		// legacyFaithful (B10): skip the ambient constant upload.
		RwRGBAReal amb = bldUploadAmbientGuarded();
		if(!bldLegacyFaithful())
			bldSetVSConst(REG_ambient, &amb, 1);
		buildingPipe_uploadSurfProps(material, REG_surfProps);

		TexInfo *texinfo = RwTextureGetTexDBInfo(material->texture);
		bldTexDbMissReceipt("ps2", atomic, material, texinfo);

		// IV building shader swap — plain pipe selection: the Switch maps
		// BUILDING_GTAIV to this PS2 callback, and the IV swap runs when
		// config->buildingPipe == BUILDING_GTAIV (wantIVBuilding, hoisted
		// above; legacyFaithful vetoes it). Same shape as the vehicle side
		// (`vehiclePipe == CAR_GTAIV`).
		//
		// Swap ONLY when both handles were actually created. Commit e21b697 dropped the
		// IDR_GTAIVBUILDINGVS/PS lines from resources/Resource.rc AND the
		// makeVS/makePS calls from CreateShaders, so the handles stay NULL
		// forever; binding NULL drops every building onto the fixed-function
		// path while this cb only uploads WVP to VS constants c0-c3 (which
		// FFP ignores) and never sets FFP texture-stage/transform state —
		// that is the IV-only "floating white squares" artifact. Fall back
		// to the proven PS2 shader path; the swap resumes automatically once
		// the loading side (pipelinecommon/Resource.rc — other lane) is
		// repaired.
		// IV bind policy: a missing IV handle never reaches D3D9. One
		// [IVFallback] line per pipe, then the PS2 pair (the branch chain
		// below) renders instead; if that pair is missing too the draw gate
		// (mainVsOk/meshPS) skips the mesh and the second line says so.
		if(wantIVBuilding && !ivBound && bldOneShot("ivbld_missing"))
			dbglog("[IVFallback] %s missing - using PS2 pair "
			       "(ivGradeEnable=%d buildingPipe=%d; VS=%p PS=%p)",
			       "gtaivBuildingVS/PS", config->ivGradeEnable, config->buildingPipe,
			       gtaivBuildingVS, gtaivBuildingPS);

		mainVsOk = true;	// per-mesh: IV branch below does not reassign it
		if(ivBound){
			mainVsOk = buildingPipe_bindVS(gtaivBuildingVS, "ivbld_vs");
			// The receipt must report what really bound: bindPS substitutes
			// simplePS when the requested handle failed to load.
			meshPS = buildingPipe_bindPS(gtaivBuildingPS, "ivbld_ps");
			// GTAIVBuilding_ps computes its env UV as `uv = v1*c0.x + c0.x`
			// (shader-local `def c0, 0.5, 0, 0, 0` — maps [-1,1] -> [0,1]).
			// The per-mesh loop pushed colorScale (1.0, or 255/128 with
			// ps2ModulateBuilding) into PS c0 a few lines above, which warps
			// that remap; re-assert the shader's own constant AFTER the bind.
			float ivPsC0[4] = { 0.5f, 0.0f, 0.0f, 0.0f };
			bldSetPSConst(0, ivPsC0, 1);
			// GTAIVBuilding_ps samples s1 unconditionally (its env lerp).
			// s1 is only ever bound for env-mapped materials further down, so
			// for everything else the read hit a NULL stage. The lerp weight
			// is 0 for non-env materials, but bind anyway so the sampled texel
			// is defined (NaN-safe: NaN*0 is still NaN and renders black).
			// NOT gated on material->texture: the textureless case is exactly
			// the one that used to leave the previous mesh's s1 bound -
			// bldSetTexture fills the white fallback.
			bldSetTexture(material->texture, 1);
			// One-shot [IVBld] contract receipt, derived from the embedded
			// bytecode (D3DDisassemble: IDR_GTAIVBUILDINGPS=234, VS=233):
			//   PS (frozen GTAIVBuilding_ps.cso): dcl_texcoord v0.xy (s0 =
			//   diffuse UV), dcl_texcoord1 v1.xy (env UV = v1*0.5+0.5, s1),
			//   dcl_color v2 (COLOR0), dcl_color1 v3.w (env lerp weight),
			//   samplers s0+s1; its only constant is shader-local def c0=0.5
			//   (D3D9 def is non-overridable, so the PS c0 upload is inert).
			//   VS (GTAIVBuilding_vs.cso, rebuilt from the HLSL source since
			//   the pre-rebuild frozen VS referenced c5-c18 lights / c37
			//   envXform / c30 fxParams and had no texcoord input): reads
			//   c0-c3, c4, c19, c20, c30, c31, c32-c35, c38-c40; writes
			//   o1 TEXCOORD0 (texmat*uv), o2 TEXCOORD1 (envmat*n), o3
			//   TEXCOORD2, o4 COLOR0, o5 COLOR1.
			// Every constant/texture that pair reads is uploaded or bound on
			// this path (above), so no mismatch remains; the receipt names
			// the two contract items this branch actively repairs/maintains
			// (PS c0 re-assert, defined s1 bind) and asserts the live pair.
			if(bldOneShot("IVBld"))
				dbglog("[IVBld] vs=%p ps=%p contract=ok "
				       "consts=vs-c0_3,c4,c19,c20,c30,c31,c32_35,c38_40,ps-def-c0 "
				       "tex=s0:diffuse,s1:defined(white-fallback) "
				       "ps_in=v0/o1,v1/o2,v2/o4,v3.w/o5 "
				       "repaired=ps-c0-reassert,s1-defined-bind",
				       gtaivBuildingVS, gtaivBuildingPS);
		}else if (definedVertexShader == DefinedVertexShader::WIND && instancedData->vertexAlpha && !bldLegacyFaithful()) {
			// legacyFaithful (B11): wind VS branch skipped; plain PS2 VS binds.
			setWindParams(atomic, frame);
			mainVsOk = buildingPipe_bindVS(ps2BuildingWindVS, "ps2bld_wind_vs");
			meshPS = buildingPipe_bindPS(buildingPipe_selectPS(texinfo, false), "ps2bld_wind_ps");
		}
		else {
			mainVsOk = buildingPipe_bindVS(ps2BuildingVS, "ps2bld_vs");
			meshPS = buildingPipe_bindPS(buildingPipe_selectPS(texinfo, false), "ps2bld_ps");
		}

		// Tree alpha (W7-5a): FF's tree cutout/lighting PS for tree atomics.
		// NOT bound on the IV swap above - the IV shader owns its own c0
		// contract and TreeAlpha is documented as simple-only (TreeAlpha.hlsl
		// header).
		if(!ivBound){
			void *treePS = buildingPipe_bindTreeAlpha(atomic, material);
			if(treePS)
				meshPS = treePS;
		}

		// IV requested but neither pair produced a usable shader set: the
		// draw gate below would dispatch shaderless, so it skips instead.
		// One line per pipe (same [IVFallback] family as the pair-missing line).
		if(wantIVBuilding && !ivBound && (!mainVsOk || !meshPS) &&
		   bldOneShot("ivbld_nopair"))
			dbglog("[IVFallback] %s also missing - draw skipped (vsOk=%d ps=%p)",
			       "PS2 pair", mainVsOk ? 1 : 0, meshPS);

		// Vegetation probe - WIND is the foliage marker (see helper).
		if(definedVertexShader == DefinedVertexShader::WIND)
			buildingPipe_logTreeState("ps2", atomic, material, hasAlpha ? 1 : 0,
			                          instancedData->vertexAlpha ? 1 : 0, meshPS,
			                          -1, NULL);

		// [BldBlack] receipt (see bldLegacyReceipt): this callback IS the live
		// pipe for buildingPipe=GTAIV/PS2, where the PBR-only receipt never ran
		// - zero lines while the masses were black.
		{
			BldReceiptArgs ra = { BLD_RCPT_PS2, ivBound, atomic, material, amb,
			                      true,
			                      (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0,
			                      hasAlpha != 0, -1,
			                      s_bldDedup.vs, meshPS,
			                      s_bldDedupBindSkips - bldSkipBind0,
			                      s_bldDedupConstSkips - bldSkipConst0,
			                      s_bldDedupTexSkips - bldSkipTex0 };
			bldLegacyReceipt(ra);
		}

		// legacyFaithful (B13): skip our tag branch.
		if(material->pipeline == (RxPipeline*)TagRenderCB && !bldLegacyFaithful()){
			TagRenderCB(atomic, resEntryHeader, instancedData);
			// TagRenderCB draws through the game's own pipeline, which
			// binds textures directly: nothing in the dedupe cache is
			// authoritative after it.
			bldInvalidateTextures();
			continue;
		}

		if(mainVsOk && stage0Ok && bldDrawPSOk(meshPS, "ps2")){
			// [WallDepth] at-draw receipt (bounded, read-only): proves the
			// opaque wall draw leaves depth for later sprites.
			if(bldDiagHotCached())
				bldWallDepthReceipt("ps2", material, hasAlpha ? 1 : 0, meshPS);
			// [BldAlphaProbe] at-draw live-device alpha/blend tuple (window
			// black-fade lane, docs/reports/window-black-fade.md).
			bldAlphaDrawProbe(ivBound ? "iv" : "ps2", material, hasAlpha ? 1 : 0);
			// legacyFaithful (B12): skip building dual pass.
			D3D9RenderDual(bldLegacyFaithful() ? 0 : config->dualPassBuilding, resEntryHeader, instancedData, texinfo);
		}
		// [BldPS] post-draw readback probe (postfxDumpDebug only, bounded:
		// BLD_PS_READBACK_MAX per session, one stall per frame - see
		// bldPSProbe). IV only: this is the GTAIV shader swap draw the black
		// masses were reported under. Runs AFTER the real draw, so px is what
		// this mesh's PS wrote (plus the blend the line reports).
		if(ivBound && mainVsOk && stage0Ok && meshPS && bldDiagHotCached()){
			BldPSProbeArgs pa = {};
			pa.pipe = "iv";
			pa.atomic = atomic;
			pa.wvp = transform;
			pa.c4 = &amb.red;
			pa.c24 = NULL;		// this cb never uploads PS c24 (parity table)
			pa.iblBound = 0;	// no IBL bind in this cb
			pa.dBind = s_bldDedupBindSkips - bldSkipBind0;
			pa.dConst = s_bldDedupConstSkips - bldSkipConst0;
			pa.dTex = s_bldDedupTexSkips - bldSkipTex0;
			pa.ps = meshPS;
			bldPSProbe(pa);
		}

		// Reflection
		// envData guard: an envmap-flagged material whose plugin slot was
		// never allocated (NULL) used to be dereferenced unconditionally here
		// (the PBR cb documents the same class at its env branch). Require a
		// real texture with a raster as well: a rasterless env texture binds
		// as the white fallback and adds a bogus reflection. Otherwise skip
		// the additive pass (no env reflection for this mesh).
		envData = (*(int*)&material->surfaceProps.specular & 1)
			? *RWPLUGINOFFSET(CustomEnvMapPipeMaterialData*, material, CCustomCarEnvMapPipeline__ms_envMapPluginOffset)
			: NULL;
		// legacyFaithful (B4): skip the extra additive env-reflection re-draw;
		// vanilla single-draw stage-1 MULTIPLYADD runs.
		if(envData && envData->texture && envData->texture->raster && !bldLegacyFaithful()){
			// Three-layer mirror of vehiclePipe_fxAdditiveBlend
			// (vehiclePipe.cpp:640-695). This branch used to push AND restore
			// blend/alpha/zwrite/fogcolor through the rw cache (L1) ONLY: an
			// applied[]-gated no-op could leave the DEVICE on the previous
			// mesh's blend while the cache claimed ONE/ONE, and the
			// VERTEXALPHA=TRUE push was never restored at all — the exact
			// failure class the vehicle twin documents. Every state below now
			// writes L1 (RwRenderStateSet) + L2 (RwD3D9SetRenderState driver
			// cache) + L3 (raw device), and the per-mesh VERTEXALPHA value is
			// snapshotted and handed back.
			RwUInt32 savedMeshVtxAlpha = buildingPipe_saveVertexAlpha();
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
			bldSetTexture(envData->texture, 1);
			fxParams[0] = envData->GetShininess();
			fxParams[1] = 1.0f;
			fxParams[2] = 0.0f;
			fxParams[3] = 0.0f;
			envXform.x = 0.0;
			envXform.y = 0.0;
			envXform.z = envData->GetScaleX();
			envXform.w = envData->GetScaleY();
			bldSetVSConst(REG_envXform, &envXform, 1);
			bldSetVSConst(REG_fxParams, fxParams, 1);

			bool fxVsOk = buildingPipe_bindVS(ps2BuildingFxVS, "ps2bld_fx_vs");
			// ps2EnvSpecFxPS samples envMapTex(s1) * envcolor + maskTex(s2) *
			// speccolor (backup_original/buildingPipe.cpp:341 used it here);
			// the env bind above already occupies s1. simplePS samples s0
			// (diffuse) at env UVs — wrong texture. NULL-guard: resource-load
			// failure keeps the previous stable behaviour over a NULL PS.
			void *fxPS = buildingPipe_bindPS(ps2EnvSpecFxPS, "ps2bld_fx_ps");

			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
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
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_FOGCOLOR, 0);
			}
			if(fxVsOk && stage0Ok && bldDrawPSOk(fxPS, "ps2fx"))
				D3D9Render(resEntryHeader, instancedData);
			// The reflection draw bound textures through the game pipeline,
			// behind this cache: the per-stage entries are stale now.
			bldInvalidateTextures();
			// Restore: SAME values as the cb-entry snapshot (rs) - note the
			// vehicle twin hard-codes ZWRITE=TRUE here; the building branch
			// keeps its snapshot semantics - now pushed through all three
			// layers. The rw->D3D conversions are computed once and reused by
			// the L2 and L3 writes below.
			const DWORD d3dSrc = buildingPipe_blendToD3D(src, D3DBLEND_SRCALPHA);
			const DWORD d3dDst = buildingPipe_blendToD3D(dst, D3DBLEND_INVSRCALPHA);
			const DWORD d3dAfn = (DWORD)pipeAlphaFuncToD3D((RwUInt32)alphafunc);
			RwRenderStateSet(rwRENDERSTATEFOGCOLOR, (void*)fog);
			RwD3D9SetRenderState(D3DRS_FOGCOLOR, (RwUInt32)fog);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)zwrite);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, (RwUInt32)zwrite);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)src);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, d3dSrc);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)dst);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, d3dDst);
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)alphafunc);
			RwD3D9SetRenderState(D3DRS_ALPHAFUNC, d3dAfn);
			// ALPHATESTENABLE was raw-forced TRUE above. Hand back the
			// CANONICAL value, not the entry snapshot: RW has no separate
			// enable (the func restored above is the authority and D3D
			// ignores the enable under D3DCMP_ALWAYS), so FALSE is only ever
			// a raw leftover. Re-committing it would break the alpha cutout
			// of the NEXT mesh in this cb (tree foliage drawn solid).
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			// TEXTUREADDRESS: no D3DRS counterpart (L2 N/A) — restore the L1
			// cache here (before the flush) and the L3 device sampler
			// addressing for the stages this pass samples (0 diffuse, 1 env)
			// to the cb-entry snapshot in the raw block below.
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)env.rs.textureaddress);
			// Close the VERTEXALPHA=TRUE leak through all three layers (L1 read
			// back per mesh; L2 is what D3D9RenderDual's gate reads).
			buildingPipe_restoreVertexAlpha(savedMeshVtxAlpha);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, (DWORD)zwrite);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, d3dSrc);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, d3dDst);
				d3d9device->SetRenderState(D3DRS_ALPHAFUNC, d3dAfn);
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_FOGCOLOR, (DWORD)fog);
				d3d9device->SetSamplerState(0, D3DSAMP_ADDRESSU, env.rs.sampU[0]);
				d3d9device->SetSamplerState(0, D3DSAMP_ADDRESSV, env.rs.sampV[0]);
				d3d9device->SetSamplerState(1, D3DSAMP_ADDRESSU, env.rs.sampU[1]);
				d3d9device->SetSamplerState(1, D3DSAMP_ADDRESSV, env.rs.sampV[1]);
			}
		}
	}
	bldEnvelopeExit(BLD_V_PS2, &env);
	bldDedupLog();	// PERF3: throttled skip counters
}

// The PC callback cannot be salvaged. Just do it Xbox-style instead
void
CCustomBuildingDNPipeline__CustomPipeRenderCB_Xbox(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	if(++xboxFrameCount % 300 == 1)
		dbglog("XboxBuilding: frame %d object=%p type=%d flags=0x%X", xboxFrameCount, object, type, flags);

	RpAtomic *atomic;
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpMaterial *material;
	RwInt32	numMeshes;
	CustomEnvMapPipeMaterialData *envData;
	RwBool hasAlpha;
	float colorScale;
	float fxParams[4];	// {shininess, lightmult, 0, 0} - whole register
	RwV4d envXform;
	RwMatrix envmat;
	float transform[16];
	RwMatrix ident;

	atomic = (RpAtomic*)object;
	RwMatrixSetIdentity(&ident);
	bldDedupReset();	// PERF3: per-callback set cache (see bldDedupReset)
	bldSetActiveVariant(BLD_V_XBOX);	// M2: active row for selectPS caps

	// TEXTUREADDRESS/sampler/vertex-alpha bundle — mirror of the PS2/GTAIV cb
	// (the PS2/GTAIV cb) and the building twin of the vehicle
	// three-layer doctrine. The Xbox env branch (:952) pushes
	// rwTEXTUREADDRESSWRAP through the rw cache (L1) ONLY and this cb never
	// saved/restored anything — the WRAP and the last mesh's
	// VERTEXALPHAENABLE (:932) leaked into every later draw.
	// BuildingRenderState covers all three TEXTUREADDRESS layers: L1 (rw
	// cache), L2 (N/A — addressing has no D3DRS counterpart), L3 (per-stage
	// device sampler addressing, stages 0-2 = the stages this cb samples:
	// s0 diffuse, s1 env, s2 detail via buildingPipe_selectPS). Saved BEFORE
	// the frame check so the early return below also restores — save/restore
	// stay paired on every path. UN6 M3: this is the shared envelope; Xbox's
	// save position stays HERE, before the frame check, and the TreeAlpha push
	// stays deferred past it (report §7.4 asymmetry, preserved).
	BldEnvelope env;
	bldEnvelopeEnter(BLD_V_XBOX, &env, atomic);

	RwFrame* frame = (RwFrame*)atomic->object.object.parent;
	if(!frame){
		// Partial hand-back, NOT bldEnvelopeExit: the tree push never happened
		// and no sampler was captured, and the exit's cleanup must not run on
		// this path (report §7.4 - the asymmetry is observable).
		buildingPipe_restoreVertexAlpha(env.savedVtxAlpha);
		buildingPipe_restoreRenderState(&env.rs);
		return;
	}

	// Tree alpha (W7-5a): same bracket as the PS2/GTAIV and PBR cbs -
	// the CPU half is applied AFTER the cb-entry
	// snapshot and restored right before buildingPipe_restoreRenderState, so
	// the ref push is always undone (even when the loop draws nothing). Placed
	// after the !frame early return so that path needs no restore. Exact no-op
	// on the default profile.
	// legacyFaithful (B6): TreeAlpha ref bracket skipped.
	if(!bldLegacyFaithful())
		TreeAlpha_ApplyAlphaRef(atomic, env.rs.alpharef);

	if (RWSRCGLOBAL(curCamera)) { _rwD3D9EnableClippingIfNeeded(object, type); }
	// NULL curCamera → 0x7FAD4D fault

	colorScale = 1.0f;
	{
		float colorScaleP[4] = { colorScale, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(0, colorScaleP, 1);
	}

	pipeGetComposedTransformMatrix(atomic, transform);
	RwD3D9SetVertexShaderConstant(REG_transform, transform, 4);

	buildingPipe_setupResEntry(repEntry, &resEntryHeader, &instancedData);
	if(!resEntryHeader){
		// Envelope entered before the frame check: hand back the partial save.
		buildingPipe_restoreVertexAlpha(env.savedVtxAlpha);
		buildingPipe_restoreRenderState(&env.rs);
		return;
	}

	// [BldDraw] one-shot callback-entry receipt (bounded: dbglog_first) -
	// sibling of the PS2 line; proves this cb ran even when no verdict fires.
	if(bldOneShot("BldXboxcb"))
		dbglog("[BldDraw] xbox_cb meshes=%d amb=(%.3f,%.3f,%.3f) atomic=%p",
		       resEntryHeader ? (int)resEntryHeader->numMeshes : -1,
		       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
		       (void*)atomic);

	// Q43: EDED WIND consumer default-off (see PS2 callback note).
	DefinedVertexShader definedVertexShader =
		(config && config->ededWindEnable != 0)
			? (DefinedVertexShader)GetDefinedShader(atomic)
			: DefinedVertexShader::DEFAULT;

	setDnParams(atomic);

	CustomBuildingEnvMapPipeline__SetupEnv(atomic, NULL, &envmat);
	RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);

	// Direct-light block for the TreeAlpha PS (PS c5/c12). Xbox binds
	// TreeAlpha per mesh (BLD_CAP_TREE_PS) and that PS reads c5.rgb (sun
	// colour) + c12.xyz (sun direction) for its V4-01 back-light term, but
	// this callback never uploaded them - the registers held whatever the
	// previous pass left there (another pipe's local-space light or NaN).
	// Same upload/position as the PS2 callback; legacyFaithful (B8) skips it.
	if(!bldLegacyFaithful()){
		pipeUploadLightColorForcePS(pDirect, REG_directCol);
		pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
	}

	bool vertexAlphaIsAlpha = true;
	bool xboxVsOk = true;
	// legacyFaithful (B11): skip the wind VS; plain Xbox VS binds.
	if (definedVertexShader == DefinedVertexShader::WIND && !bldLegacyFaithful()) {
		vertexAlphaIsAlpha = false;
		setWindParams(atomic, frame);
		xboxVsOk = buildingPipe_bindVS(xboxBuildingWindVS, "xboxbld_wind_vs");
	}
	else {
		xboxVsOk = buildingPipe_bindVS(xboxBuildingVS, "xboxbld_vs");
	}

	for(numMeshes = resEntryHeader->numMeshes; numMeshes--; instancedData++){
		material = instancedData->material;
		if(!material){
			if(bldOneShot("BldNoMat_xbox"))
				dbglog("[BUILDING] xbox: mesh has NULL material -> skipped");
			continue;
		}
		// [BldBlack] dedupe baseline: the receipt reports the skips this mesh
		// accumulated (the counters themselves are cumulative).
		const unsigned bldSkipBind0 = s_bldDedupBindSkips;
		const unsigned bldSkipConst0 = s_bldDedupConstSkips;
		const unsigned bldSkipTex0 = s_bldDedupTexSkips;
		void *boundPS = NULL;	// PS this mesh really left bound (receipt)

		const bool stage0Ok = bldSetTexture(material->texture, 0, &env.matS0Entry);
		if(!stage0Ok)
			bldLogStage0Skip("xbox", material);

		buildingPipe_setUVTransform(material, &ident);

		hasAlpha = buildingPipe_meshHasAlpha(instancedData, vertexAlphaIsAlpha);
		buildingPipe_setVertexAlpha(hasAlpha);

		// legacyFaithful (B10): skip the ambient constant upload.
		RwRGBAReal amb = bldUploadAmbientGuarded();
		if(!bldLegacyFaithful())
			bldSetVSConst(REG_ambient, &amb, 1);
		
		// legacyFaithful (B7): skip the matCol/surfProps shader uploads.
		if(!bldLegacyFaithful()){
			if(flags & rpGEOMETRYLIGHT){
				pipeUploadMatCol(flags, material, REG_matCol);
				buildingPipe_uploadSurfProps(material, REG_surfProps);
			}else{
				static float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
				// float4 with defined .w — a raw RwSurfaceProperties{3 floats}
				// upload would read 4 bytes past the struct (same class as the
				// c20 surfProps contract above).
				float surf[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
				RwD3D9SetVertexShaderConstant(REG_matCol, white, 1);
				bldSetVSConst(REG_surfProps, surf, 1);
			}
		}

		TexInfo *texinfo = RwTextureGetTexDBInfo(material->texture);
		bldTexDbMissReceipt("xbox", atomic, material, texinfo);
		// envData null/validity guard (same as the PS2 reflection branch and
		// the PBR env branch): an unallocated plugin slot used to be
		// dereferenced unchecked; a rasterless env texture binds as white.
		envData = (*(int*)&material->surfaceProps.specular & 1)
			? *RWPLUGINOFFSET(CustomEnvMapPipeMaterialData*, material, CCustomCarEnvMapPipeline__ms_envMapPluginOffset)
			: NULL;
		// legacyFaithful (B4): skip the Xbox PS env-reflection branch.
		if(envData && envData->texture && envData->texture->raster && !bldLegacyFaithful()){
			RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
			bldSetTexture(envData->texture, 1);
			fxParams[0] = envData->GetShininess();
			fxParams[1] = 1.0f;
			fxParams[2] = 0.0f;
			fxParams[3] = 0.0f;
			envXform.x = 0.0f;
			envXform.y = 0.0f;
			envXform.z = envData->GetScaleX();
			envXform.w = envData->GetScaleY();
			bldSetVSConst(REG_envXform, &envXform, 1);
			bldSetVSConst(REG_fxParams, fxParams, 1);
			boundPS = buildingPipe_bindPS(buildingPipe_selectPS(texinfo, true), "xboxbld_env_ps");
		}else{
			boundPS = buildingPipe_bindPS(buildingPipe_selectPS(texinfo, false), "xboxbld_ps");
		}

		// Tree alpha (W7-5a): same per-mesh rebind as the PS2/GTAIV and PBR
		// cbs. This cb has no IV shader swap, so the only gate is
		// TreeAlpha_Active (inside the helper).
		{
			void *treePS = buildingPipe_bindTreeAlpha(atomic, material);
			if(treePS)
				boundPS = treePS;
		}

		// [BldBlack] receipt (see bldLegacyReceipt) - sibling of the PS2 line.
		{
			BldReceiptArgs ra = { BLD_RCPT_XBOX, false, atomic, material, amb,
			                      (flags & rpGEOMETRYLIGHT) != 0,
			                      (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0 &&
			                      (flags & rpGEOMETRYLIGHT) != 0,
			                      hasAlpha != 0, -1,
			                      s_bldDedup.vs, boundPS,
			                      s_bldDedupBindSkips - bldSkipBind0,
			                      s_bldDedupConstSkips - bldSkipConst0,
			                      s_bldDedupTexSkips - bldSkipTex0 };
			bldLegacyReceipt(ra);
		}

		// legacyFaithful (B13): skip our tag branch.
		if(material->pipeline == (RxPipeline*)TagRenderCB && !bldLegacyFaithful()){
			TagRenderCB(atomic, resEntryHeader, instancedData);
			// TagRenderCB draws through the game's own pipeline, which
			// binds textures directly: nothing in the dedupe cache is
			// authoritative after it.
			bldInvalidateTextures();
			continue;
		}

		if(xboxVsOk && stage0Ok && bldDrawPSOk(boundPS, "xbox")){
			// [WallDepth] at-draw receipt (bounded, read-only): same contract
			// as the PS2 call site.
			if(bldDiagHotCached())
				bldWallDepthReceipt("xbox", material, hasAlpha ? 1 : 0, boundPS);
			// [BldAlphaProbe] at-draw live-device alpha/blend tuple.
			bldAlphaDrawProbe("xbox", material, hasAlpha ? 1 : 0);
			// legacyFaithful (B12): skip building dual pass.
			D3D9RenderDual(bldLegacyFaithful() ? 0 : config->dualPassBuilding, resEntryHeader, instancedData, texinfo);
		}
	}
	// Close the cb-level leaks. The per-mesh VERTEXALPHAENABLE sets and
	// the env branch's TEXTUREADDRESS=WRAP otherwise survive past this
	// cb into every later pass. Vertex alpha restored through L1 + its L2/L3
	// mirror (D3DRS_ALPHABLENDENABLE) — same savedVtxAlpha pattern as the
	// PS2/GTAIV reflection branch. TEXTUREADDRESS (L1 + L3
	// sampler addressing for stages 0-2, L2 N/A) and the alpha/blend/fog/zwrite
	// bundle come back through buildingPipe_restoreRenderState. TagRenderCB's
	// `continue` skips a draw, not the function — it lands here
	// like every other mesh. Same ordering as the PS2 cb exit.
	bldEnvelopeExit(BLD_V_XBOX, &env);
	bldDedupLog();	// PERF3: throttled skip counters
}

// =============================================================================
// [BldPbrProbe] bounded one-shot receipt: the DEVICE state at the first black
// verdict
// -----------------------------------------------------------------------------
// [BldBlack] proves the INPUTS (matCol, ambient, VS colour floor, texture
// identity) and names the factor that COULD make the draw black; it cannot say
// which PS/VS pair the device was really running, which rasters sat on s0/s1/s3
// (and in which D3D format/size), or whether a constant the bound shader reads
// still held the value this callback uploaded. This line captures exactly that.
//
// WHEN IT FIRES (one line per (route, VS, PS) tuple, never per draw):
//   * at the tuple's first BLACK-CLASS verdict (material-zero / no-texture /
//     ambient-zero / black-tex), else
//   * at the tuple's first [BldBlack] line when the route has NO texture-alpha
//     classifier at all (tac == -1 - the sphere/PS2/Xbox/interior rows):
//     black-tex is structurally unreachable there, so waiting for a black
//     verdict would never fire. The sphere row is the lead this receipt exists
//     for, and its verdict line always reads "unknown" with healthy inputs.
// Hard cap BLD_PBRPROBE_MAX lines per process; the bounded key table stops a
// churning (route, pair) set from expanding past BLD_PBRPROBE_KEYS.
//
// COST: device queries only - GetTexture + GetLevelDesc (identity/format/size,
// released immediately) and Get*ShaderConstantF. No render-target readback, no
// GPU stall, no lock, no per-draw work: the whole body runs on the already
// throttled [BldBlack] path.
// =============================================================================
#define BLD_PBRPROBE_MAX 6
#define BLD_PBRPROBE_KEYS 8

static const char *
bldPbrProbeVSName(void *vs)
{
	if(!vs) return "none";
	if(vs == sphereBuildingVS)	return "sphereBuildingVS";
	if(vs == buildingPBRVS)		return "buildingPBRVS";
	if(vs == ps2BuildingVS)		return "ps2BuildingVS";
	if(vs == ps2BuildingWindVS)	return "ps2BuildingWindVS";
	if(vs == ps2BuildingFxVS)	return "ps2BuildingFxVS";
	if(vs == gtaivBuildingVS)	return "gtaivBuildingVS";
	if(vs == xboxBuildingVS)	return "xboxBuildingVS";
	if(vs == xboxBuildingWindVS)	return "xboxBuildingWindVS";
	return "?";
}

static const char *
bldPbrProbePSName(void *ps)
{
	if(!ps) return "none";
	if(ps == simpleFogPS)			return "simpleFogPS";
	if(ps == buildingPBRPS)			return "buildingPBRPS";
	if(ps == simplePS)			return "simplePS";
	if(ps == simpleDetailPS)		return "simpleDetailPS";
	if(ps == simpleDetailStochasticPS)	return "simpleDetailStochasticPS";
	if(ps == xboxBuildingPS)		return "xboxBuildingPS";
	if(ps == xboxBuildingStochasticPS)	return "xboxBuildingStochasticPS";
	if(ps == gtaivBuildingPS)		return "gtaivBuildingPS";
	if(ps == s_terrainSplatPS)		return "terrainSplatPS";
	if(ps == GetTreeAlphaPS())		return "treeAlphaPS";
	return "?";
}

// SEH-contained handle cleanup for the probe/readback helpers (POD-only; a
// faulted Release must not crash the render thread or skip later handles).
static void
bldReleaseSafe(IUnknown *p)
{
	if(p == NULL)
		return;
	__try {
		p->Release();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

static void
bldUnlockSafe(IDirect3DSurface9 *s)
{
	if(s == NULL)
		return;
	__try {
		s->UnlockRect();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// One sampler stage as the DEVICE holds it: pointer identity + D3D type,
// format and size of level 0. GetTexture AddRefs, so the string is built
// BEFORE the Release; the returned pointer is IDENTITY ONLY (already released,
// never dereferenced by the caller).
static IDirect3DBaseTexture9 *
bldPbrProbeStage(int stage, char *out, int outSize)
{
	IDirect3DBaseTexture9 *base = NULL;
	unsigned type = 0, fmt = 0, w = 0, h = 0;
	if(d3d9device && SUCCEEDED(d3d9device->GetTexture(stage, &base)) && base){
		type = (unsigned)base->GetType();
		if(type == D3DRTYPE_TEXTURE){
			D3DSURFACE_DESC sd;
			memset(&sd, 0, sizeof(sd));
			if(SUCCEEDED(((IDirect3DTexture9*)base)->GetLevelDesc(0, &sd))){
				fmt = (unsigned)sd.Format;
				w = sd.Width;
				h = sd.Height;
			}
		}
		_snprintf(out, outSize, "%p t=%u fmt=%u %ux%u",
		          (void*)base, type, fmt, w, h);
		out[outSize - 1] = '\0';
		bldReleaseSafe(base);
	}else{
		_snprintf(out, outSize, "NULL t=0 fmt=0 0x0");
		out[outSize - 1] = '\0';
	}
	return base;
}

// Bounded append for the register dump: keeps the ONE dbglog call below free
// of the ~70 positional float args a hand-written format would need (and of
// the silent arg/specifier mismatch that comes with them).
#define BLD_PBRPROBE_ADD(...) do {						\
		int n = _snprintf(buf + off, sizeof(buf) - off, __VA_ARGS__);	\
		if(n < 0) n = (int)sizeof(buf) - off - 1;				\
		off += n;								\
		if(off > (int)sizeof(buf) - 1) off = (int)sizeof(buf) - 1;	\
		buf[off] = '\0';							\
	} while(0)

// One constant block read back from the device (whole float4 registers, as
// Set*ShaderConstantF wrote them). Zero-filled first so a failed read reports
// 0 rather than uninitialised stack.
static void
bldPbrProbeVS(int reg, int count, float *out)
{
	memset(out, 0, (size_t)count * 4 * sizeof(float));
	if(d3d9device)
		d3d9device->GetVertexShaderConstantF(reg, out, count);
}

static void
bldPbrProbePS(int reg, int count, float *out)
{
	memset(out, 0, (size_t)count * 4 * sizeof(float));
	if(d3d9device)
		d3d9device->GetPixelShaderConstantF(reg, out, count);
}

static void
bldPbrProbe(const char *pipe, int verdict, int tac, void *vs, void *ps)
{
	// Only a provable black verdict, or a route with no classifier at all
	// (see the block comment): a healthy line must never spend this budget.
	const bool blackClass = (verdict != BLD_BLACK_UNKNOWN);
	const bool noClassifier = (tac < 0);
	if(!blackClass && !noClassifier)
		return;

	static const char *s_keyPipe[BLD_PBRPROBE_KEYS];
	static void *s_keyVS[BLD_PBRPROBE_KEYS];
	static void *s_keyPS[BLD_PBRPROBE_KEYS];
	static int s_keyN = 0;
	static int s_lines = 0;
	if(s_lines >= BLD_PBRPROBE_MAX)
		return;
	for(int i = 0; i < s_keyN; i++)
		if(s_keyPipe[i] == pipe && s_keyVS[i] == vs && s_keyPS[i] == ps)
			return;			// this tuple already reported
	if(s_keyN >= BLD_PBRPROBE_KEYS)
		return;				// bounded key table full: stop expanding
	s_keyPipe[s_keyN] = pipe;
	s_keyVS[s_keyN] = vs;
	s_keyPS[s_keyN] = ps;
	s_keyN++;
	s_lines++;

	char s0[64], s1[64], s3[64];
	IDirect3DBaseTexture9 *s3Base =
		bldPbrProbeStage(3, s3, sizeof(s3));
	bldPbrProbeStage(1, s1, sizeof(s1));
	bldPbrProbeStage(0, s0, sizeof(s0));
	extern IDirect3DTexture9 *g_iblTex;
	const int iblBound = (s3Base != NULL &&
	                      (void*)s3Base == (void*)g_iblTex) ? 1 : 0;

	// Key constants of the bound pair, read back exactly once. VS c0-c3 is the
	// WVP (legacy rows) / world matrix (sphereBuildingVS: "'combined' is world
	// matrix"), c4 ambient, c19 matCol, c20 surfProps, c29 colorScale,
	// c30/c31 day-night, c32-c35 texmat, c44 campos (sphere). PS c0-c4 are the
	// fog/eye/ibl pair of the legacy rows against the colourScale/eye slot of
	// main_building, c19 matCol, c22/c23 the pipeUploadPBR block, c24 the PBR
	// ambient base, c47 the PBR env block.
	float v0[16], v4[4], v19[4], v20[4], v29[4], v30[8], v32[16], v44[4];
	float p0[4], p1[4], p2[4], p3[4], p4[4];
	float p19[4], p22[4], p23[4], p24[4], p47[4];
	bldPbrProbeVS(0, 4, v0);
	bldPbrProbeVS(4, 1, v4);
	bldPbrProbeVS(19, 1, v19);
	bldPbrProbeVS(20, 1, v20);
	bldPbrProbeVS(29, 1, v29);
	bldPbrProbeVS(30, 2, v30);
	bldPbrProbeVS(32, 4, v32);
	bldPbrProbeVS(44, 1, v44);
	bldPbrProbePS(0, 1, p0);
	bldPbrProbePS(1, 1, p1);
	bldPbrProbePS(2, 1, p2);
	bldPbrProbePS(3, 1, p3);
	bldPbrProbePS(4, 1, p4);
	bldPbrProbePS(19, 1, p19);
	bldPbrProbePS(22, 1, p22);
	bldPbrProbePS(23, 1, p23);
	bldPbrProbePS(24, 1, p24);
	bldPbrProbePS(47, 1, p47);

	char buf[2048];
	int off = 0;
	buf[0] = '\0';
	BLD_PBRPROBE_ADD("vsC0..3=(%.3f,%.3f,%.3f,%.3f) ", v0[0], v0[1], v0[2], v0[3]);
	BLD_PBRPROBE_ADD("vsC4=(%.3f,%.3f,%.3f,%.3f) ", v4[0], v4[1], v4[2], v4[3]);
	BLD_PBRPROBE_ADD("vsC19=(%.3f,%.3f,%.3f,%.3f) ", v19[0], v19[1], v19[2], v19[3]);
	BLD_PBRPROBE_ADD("vsC20=(%.3f,%.3f,%.3f,%.3f) ", v20[0], v20[1], v20[2], v20[3]);
	BLD_PBRPROBE_ADD("vsC29=(%.3f,%.3f,%.3f,%.3f) ", v29[0], v29[1], v29[2], v29[3]);
	BLD_PBRPROBE_ADD("vsC30..31=(%.3f,%.3f,%.3f,%.3f)/(%.3f,%.3f,%.3f,%.3f) ",
	                 v30[0], v30[1], v30[2], v30[3],
	                 v30[4], v30[5], v30[6], v30[7]);
	BLD_PBRPROBE_ADD("vsC32..35=(%.3f,%.3f,%.3f,%.3f) ", v32[0], v32[1], v32[2], v32[3]);
	BLD_PBRPROBE_ADD("vsC44=(%.3f,%.3f,%.3f,%.3f) ", v44[0], v44[1], v44[2], v44[3]);
	BLD_PBRPROBE_ADD("psC0=(%.3f,%.3f,%.3f,%.3f) ", p0[0], p0[1], p0[2], p0[3]);
	BLD_PBRPROBE_ADD("psC1=(%.3f,%.3f,%.3f,%.3f) ", p1[0], p1[1], p1[2], p1[3]);
	BLD_PBRPROBE_ADD("psC2=(%.3f,%.3f,%.3f,%.3f) ", p2[0], p2[1], p2[2], p2[3]);
	BLD_PBRPROBE_ADD("psC3=(%.3f,%.3f,%.3f,%.3f) ", p3[0], p3[1], p3[2], p3[3]);
	BLD_PBRPROBE_ADD("psC4=(%.3f,%.3f,%.3f,%.3f) ", p4[0], p4[1], p4[2], p4[3]);
	BLD_PBRPROBE_ADD("psC19=(%.3f,%.3f,%.3f,%.3f) ", p19[0], p19[1], p19[2], p19[3]);
	BLD_PBRPROBE_ADD("psC22=(%.3f,%.3f,%.3f,%.3f) ", p22[0], p22[1], p22[2], p22[3]);
	BLD_PBRPROBE_ADD("psC23=(%.3f,%.3f,%.3f,%.3f) ", p23[0], p23[1], p23[2], p23[3]);
	BLD_PBRPROBE_ADD("psC24=(%.3f,%.3f,%.3f,%.3f) ", p24[0], p24[1], p24[2], p24[3]);
	BLD_PBRPROBE_ADD("psC47=(%.3f,%.3f,%.3f,%.3f)", p47[0], p47[1], p47[2], p47[3]);

	dbglog("[BldPbrProbe] pipe=%s verdict=%s tac=%d vs=%p(%s) ps=%p(%s) "
	       "s0=%s rwRas=%p s1=%s rwRas=%p s3=%s ibl=%d %s",
	       pipe, bldBlackVerdictName(verdict), tac,
	       vs, bldPbrProbeVSName(vs), ps, bldPbrProbePSName(ps),
	       s0, (void*)s_bldDedup.tex[0].ras,
	       s1, (void*)s_bldDedup.tex[1].ras,
	       s3, iblBound, buf);
}

extern RwRGBAReal spheremapfog;
void
CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	RpAtomic *atomic;
	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	RpMaterial *material;
	RwInt32	numMeshes;
	RwBool hasAlpha;
	float transform[16];
	RwMatrix ident;

	atomic = (RpAtomic*)object;
	RwMatrixSetIdentity(&ident);
	bldDedupReset();	// PERF3: per-callback set cache (see bldDedupReset)
	bldSetActiveVariant(BLD_V_SPHERE);	// M2: receipt only - sphere never calls selectPS

	// UN6 M3: shared envelope at callback entry (report §5 - the sphere row
	// has no early return between the save and the TreeAlpha push).
	// Tree alpha (W7-5a): CPU half only. The ref scaling is the same
	// inequality every other building cb applies, but the PS half cannot bind
	// here: simpleFogPS owns PS c0 (fog colour) and c1 (camera position),
	// while TreeAlpha's simple-PS contract reads them as colorScale/treeAlpha
	// (TreeAlpha.hlsl header). Exact no-op on the default Off profile
	// (alphamul 1.0 -> no ref push, and TreeAlpha_Active is false).
	BldEnvelope env;
	bldEnvelopeEnter(BLD_V_SPHERE, &env, atomic);

	if (RWSRCGLOBAL(curCamera)) { _rwD3D9EnableClippingIfNeeded(object, type); }
	// NULL curCamera → 0x7FAD4D fault

	RwD3D9SetPixelShaderConstant(0, &spheremapfog, 1);

	pipeGetComposedTransformMatrix(atomic, transform);
	RwD3D9SetVertexShaderConstant(REG_transform, transform, 4);


	// float4 register upload: the old float[2] fog upload read 8 bytes past
	// the stack array into PS c2. Non-finite camera near/far (e.g. +Inf far
	// plane) folds to the neutral fallback instead of poisoning the fog term.
	{
		float farClip = 1000.0f, fogDist = 0.0f;
		if(RWSRCGLOBAL(curCamera)){
			RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera);
			farClip = RwCameraGetFarClipPlane(cam);
			fogDist = RwCameraGetFogDistance(cam);
		}
		// NULL curCamera → 0x7FAD4D fault when camera not begun
		float fog[4] = { 1000.0f, 1000.0f, 0.0f, 0.0f };
		if(bldFinite(farClip) && bldFinite(fogDist)){
			fog[0] = farClip;
			fog[1] = farClip - fogDist;
			if(!bldFinite(fog[1])){
				fog[0] = 1000.0f;
				fog[1] = 1000.0f;
			}
		}
		RwD3D9SetPixelShaderConstant(2, fog, 1);
	}

	buildingPipe_setupResEntry(repEntry, &resEntryHeader, &instancedData);
	if(!resEntryHeader){
		bldEnvelopeExit(BLD_V_SPHERE, &env);
		bldDedupLog();
		return;
	}

	setDnParams(atomic);

	// float4 register upload: the 3-float RwV3d read 4 bytes past itself.
	{
		float camPosP[4] = { bldFiniteOr0(reflectionCamPos.x),
		                     bldFiniteOr0(reflectionCamPos.y),
		                     bldFiniteOr0(reflectionCamPos.z), 0.0f };
		RwD3D9SetVertexShaderConstant(44, camPosP, 1);
		RwD3D9SetPixelShaderConstant(1, camPosP, 1);
	}
	float worldmat[16];
	RwFrame *atomicFrame = RpAtomicGetFrame(atomic);
	if(atomicFrame){
		RwMatrix *atomicLTM = RwFrameGetLTM(atomicFrame);
		if(atomicLTM){
			RwToD3DMatrix(worldmat, atomicLTM);
			// Non-finite object matrix -> zero fallback (defined, no NaN).
			for(int i = 0; i < 16; i++){
				if(!bldFinite(worldmat[i])){
					memset(worldmat, 0, sizeof(worldmat));
					break;
				}
			}
		}else
			memset(worldmat, 0, sizeof(worldmat));
	}else
		memset(worldmat, 0, sizeof(worldmat));
	RwD3D9SetVertexShaderConstant(REG_transform, worldmat, 4);
	bool sphereVsOk = buildingPipe_bindVS(sphereBuildingVS, "spherebld_vs");
	void *spherePS = buildingPipe_bindPS(simpleFogPS, "spherebld_ps");
	bool spherePsOk = spherePS != NULL;

	numMeshes = resEntryHeader->numMeshes;
	while(numMeshes--){
		material = instancedData->material;
		if(!material){
			if(bldOneShot("BldNoMat_sphere"))
				dbglog("[BUILDING] sphere: mesh has NULL material -> skipped");
			instancedData++;
			continue;
		}
		// [BldBlack] dedupe baseline for this mesh (counters are cumulative).
		const unsigned bldSkipBind0 = s_bldDedupBindSkips;
		const unsigned bldSkipConst0 = s_bldDedupConstSkips;
		const unsigned bldSkipTex0 = s_bldDedupTexSkips;

		const bool stage0Ok = bldSetTexture(material->texture, 0, &env.matS0Entry);
		if(!stage0Ok)
			bldLogStage0Skip("sphere", material);
		// Pass the real texdb info like the PS2/Xbox/PBR callbacks: a NULL
		// here skipped the faketexinfo ("no_texinfo") miss receipt entirely
		// for the sphere pass.
		TexInfo *texinfo = RwTextureGetTexDBInfo(material->texture);
		bldTexDbMissReceipt("sphere", atomic, material, texinfo);

		buildingPipe_setUVTransform(material, &ident);

		hasAlpha = buildingPipe_meshHasAlpha(instancedData, true);
		buildingPipe_setVertexAlpha(hasAlpha);

		// legacyFaithful (B7): skip the matCol shader upload.
		if(!bldLegacyFaithful())
			pipeUploadMatCol(flags, material, REG_matCol);

		// legacyFaithful (B10): skip the ambient constant upload.
		RwRGBAReal amb = bldUploadAmbientGuarded();
		if(!bldLegacyFaithful())
			bldSetVSConst(REG_ambient, &amb, 1);
		// By-name c20 build (sphereBuildingVS reads only surfAmb=.x, but the
		// raw 3-float RwSurfaceProperties struct would overread .w).
		buildingPipe_uploadSurfProps(material, REG_surfProps);

		// [BldBlack] receipt (see bldLegacyReceipt) - the spheremap pass is a
		// third sibling of the PS2/Xbox lines.
		{
			BldReceiptArgs ra = { BLD_RCPT_SPHERE, false, atomic, material, amb,
			                      true,
			                      (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0,
			                      hasAlpha != 0, -1,
			                      s_bldDedup.vs, spherePsOk ? spherePS : NULL,
			                      s_bldDedupBindSkips - bldSkipBind0,
			                      s_bldDedupConstSkips - bldSkipConst0,
			                      s_bldDedupTexSkips - bldSkipTex0 };
			bldLegacyReceipt(ra);
		}

		// [BldPbrProbe] (see bldPbrProbe): the sphere row carries tac = -1 (no
		// texture-alpha classifier), so black-tex is structurally unreachable
		// and its [BldBlack] verdict can only ever be "unknown" with healthy
		// inputs. The verdict below is the reachable set recomputed here (no
		// vertex scan, no readback), which is what lets the probe fire on this
		// route's first line instead of waiting for a verdict that cannot come.
		{
			IDirect3DTexture9 *probeD3d = NULL;
			RwTexture *probeTex = bldEffectiveTexture(material->texture, &probeD3d);
			RwRGBA probeCol = (flags & rpGEOMETRYMODULATEMATERIALCOLOR)
				? material->color
				: RwRGBA{ 255, 255, 255, 255 };
			BldVSColor probeVC = {};
			const int probeVerdict = bldBlackVerdict(amb, material, probeCol,
			                                         material->surfaceProps.ambient,
			                                         material->surfaceProps.diffuse,
			                                         -1, probeTex,
			                                         probeD3d != NULL, probeVC);
			bldPbrProbe("sphere", probeVerdict, -1, s_bldDedup.vs,
			            spherePsOk ? spherePS : NULL);
		}

		if(sphereVsOk && stage0Ok && bldDrawPSOk(spherePS, "sphere")){
			// [BldAlphaProbe] at-draw live-device alpha/blend tuple.
			bldAlphaDrawProbe("sphere", material, hasAlpha ? 1 : 0);
			D3D9Render(resEntryHeader, instancedData);
			// [BldPS] one-shot sphere output probe (Q31): proves what the
			// sphere shader wrote into the spheremap RT. Bounded first-3
			// draws/session, independent of postfxDumpDebug (see
			// bldPSProbeSphere). wvp=NULL: the sphere VS c0-c3 is a world
			// matrix, so the readback samples the viewport centre.
			if(bldDiagHotCached()){
				BldPSProbeArgs pa = {};
				pa.pipe = "sphere";
				pa.atomic = atomic;
				pa.wvp = NULL;
				pa.c4 = &amb.red;
				pa.c24 = NULL;
				pa.iblBound = 0;
				pa.dBind = s_bldDedupBindSkips - bldSkipBind0;
				pa.dConst = s_bldDedupConstSkips - bldSkipConst0;
				pa.dTex = s_bldDedupTexSkips - bldSkipTex0;
				pa.ps = spherePsOk ? spherePS : NULL;
				bldPSProbeSphere(pa);
			}
		}

		instancedData++;
	}
	bldEnvelopeExit(BLD_V_SPHERE, &env);
	bldDedupLog();	// PERF3: throttled skip counters
}

// ===========================================================================
// Frame-constant PBR upload cache (lag fix)
// ---------------------------------------------------------------------------
// The PBR building cb runs once per ATOMIC and re-sent constants that only
// change per frame or per camera: the directional-light block (VS/PS c5-c18)
// and the eye position (VS c36). A cached block is reused ONLY when frame
// counter, object and the full source-value bytes match; material/texture-
// derived constants are never cached. PS c2 (eye) is not cached: fog/water
// callbacks write the same register. Device reset drops the cache
// (ReleaseBuildingPipeCaches).
enum {
	BLDC_EYE_VS = 0,	// VS c36 = camera eye
	BLDC_LIGHTS,		// VS/PS c5-c18 = sun + zeroed extra directionals
	BLDC_COUNT
};

struct BldConstCacheEntry {
	bool valid;
	unsigned int frame;
	const void *object;
	int aux;
	int count;
	float values[16];
};

static BldConstCacheEntry s_bldConstCache[BLDC_COUNT];
static unsigned int s_bldConstUploads = 0;
static unsigned int s_bldConstReused = 0;

// true => identical block already uploaded this frame, caller skips upload.
static bool bldConstReuse(int id, unsigned int frame, const void *object, int aux,
                          const float *values, int count)
{
	BldConstCacheEntry &e = s_bldConstCache[id];
	if(e.valid && e.frame == frame && e.object == object && e.aux == aux &&
	   e.count == count && (count == 0 || memcmp(e.values, values, count * sizeof(float)) == 0)){
		s_bldConstReused++;
		return true;
	}
	e.valid = true;
	e.frame = frame;
	e.object = object;
	e.aux = aux;
	e.count = count;
	if(count > 0)
		memcpy(e.values, values, count * sizeof(float));
	s_bldConstUploads++;
	return false;
}

// Fingerprint of everything the light block uploads: sun colour + world
// direction. Extra directionals are always zeroed here, so their count is
// part of the key too.
static int bldLightFingerprint(float *v)
{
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

// Q20: [PBRConst] moved from a 1/600 call counter (18k lines per run, cadence
// tied to callback count) to a 5 s wall-clock window. Cycle counters are the
// same and still reset on every emitted line; the call count rides along so
// one line proves the cadence.
static void bldConstLog(void)
{
	static unsigned int s_calls = 0;
	static DWORD s_lastTick = 0;
	s_calls++;
	const DWORD now = GetTickCount();
	if(s_lastTick == 0){
		s_lastTick = now;
		return;
	}
	if((DWORD)(now - s_lastTick) < 5000)
		return;
	s_lastTick = now;
	dbglog("[PBRConst] BldPBR frame=%u blocks_uploaded=%u blocks_reused=%u calls=%u",
	       RWSRCGLOBAL(renderFrame), s_bldConstUploads, s_bldConstReused, s_calls);
	s_bldConstUploads = s_bldConstReused = 0;
	s_calls = 0;
}




// Bounded [BldDraw] probe budget (see the receipt in the PBR callback): the
// FIRST N mesh draws of the session get one unconditional receipt line each,
// whether or not the black verdict fires. Static on purpose - one budget per
// process (the "session" is the loaded DLL), never re-armed by a device reset,
// so the lines always describe the earliest buildings the game drew.
static const int BLD_RECEIPT_DRAWS = 32;
static int s_bldReceiptDraws = 0;


// =============================================================================
// [BldBisect] INI-independent self-bisect harness (opt-in, measures only)
// -----------------------------------------------------------------------------
// Why: the black-mass receipts prove the INPUTS are healthy while the masses
// still draw black, and every lever so far needed a manual INI flip + relaunch.
// This harness bisects the PBR building draw from INSIDE the pipe, one variant
// at a time, under stock INIs.
//
// Activation: kBlackMassBisect below (default OFF - set it to true and
// rebuild). It is deliberately not an INI key: no config is read, written or
// mutated, the variants override local decisions only, and variant 0 is the
// untouched code path.
//
// Each variant runs kBlackMassBisectFrames PBR frames, then the next starts;
// after variant 4 the cycle wraps and ONE verdict line per variant is logged:
//   [BldBisect] variant=%d frames=%d pxLuma=%.3f blackFrac=%.2f
// Reading it: pxLuma is the mean Rec.709 luma (0..1) of the sampled backbuffer
// pixel at the atomic's projected bounding-sphere centre (the same pixel the
// [BldPS] probe reads), blackFrac the share of samples below
// kBlackMassBisectBlackLuma. A variant that lifts pxLuma / drops blackFrac
// versus variant 0 (baseline) names the cause class:
//   0 baseline  - no intervention
//   1 ps2       - the legacy PS2 callback renders it: the PBR shader/constant
//                 chain is the zeroing side
//   2 noEnv     - config->bldEnvReflect treated as 0: the env tint is the term
//   3 iblWhite  - a 1x1 white texel on s3 instead of the IBL capture: the IBL
//                 CONTENT is black (the sample path itself works)
//   4 blendOn   - alpha blend forced ON at the draw: the draw is fine but the
//                 blend/state around it erases it
//
// Sampling: the same 1x1 GetRenderTargetData idiom as the [BldPS] probe
// (bld_receipts.cpp:305) - StretchRect the one pixel into a 1x1 DEFAULT-pool
// RT texture, GetRenderTargetData into a 1x1 SYSTEMMEM surface, lock/copy.
// It is duplicated here because that readback is file-static in
// bld_receipts.cpp and its probe is postfxDumpDebug-gated (this harness must
// run with stock INIs) and returns no value. At most ONE stall per frame,
// every kBlackMassBisectSampleEvery frames, capped at
// kBlackMassBisectSamplesMax samples per variant. Main camera only, exactly
// like [BldPS]: reflection/spheremap passes draw into their own RT.
// =============================================================================
static const bool kBlackMassBisect = false;	// master switch (rebuild to enable)
static const int kBlackMassBisectFrames = 120;	// PBR frames per variant
static const int kBlackMassBisectSampleEvery = 4;	// sample 1 frame in N
static const int kBlackMassBisectSamplesMax = 32;	// per variant
static const float kBlackMassBisectBlackLuma = 0.02f;	// <= ~5/255 reads black
static const int kBlackMassBisectVariants = 5;	// 0..4, see the table above

struct BldBisectSlot {
	int frames;	// PBR frames this variant ran
	int samples;	// readbacks accumulated
	float lumaSum;	// sum of sampled luma (0..1)
	int blackCount;	// samples below kBlackMassBisectBlackLuma
};
static BldBisectSlot s_bldBisectSlots[kBlackMassBisectVariants];
static int s_bldBisectVariant = 0;
static int s_bldBisectFramesInVariant = 0;
static unsigned int s_bldBisectLastFrame = 0xFFFFFFFFu;
static unsigned int s_bldBisectSampleFrame = 0xFFFFFFFFu;
static IDirect3DTexture9 *s_bldBisectWhiteTex = NULL;
static IDirect3DDevice9 *s_bldBisectWhiteDev = NULL;	// device the white tex belongs to

// One verdict line per variant, then the cycle accumulators restart.
static void
bldBisectEmitVerdicts(void)
{
	for(int v = 0; v < kBlackMassBisectVariants; v++){
		const BldBisectSlot &s = s_bldBisectSlots[v];
		const float luma = s.samples > 0 ? s.lumaSum / (float)s.samples : 0.0f;
		const float blackFrac = s.samples > 0 ? (float)s.blackCount / (float)s.samples : 0.0f;
		dbglog("[BldBisect] variant=%d frames=%d pxLuma=%.3f blackFrac=%.2f",
		       v, s.frames, luma, blackFrac);
	}
	memset(s_bldBisectSlots, 0, sizeof(s_bldBisectSlots));
}

// Per-frame tick: advances the variant after its bounded run and returns the
// variant THIS callback must execute (-1 while the harness is off).
static int
bldBisectTick(void)
{
	if(!kBlackMassBisect)
		return -1;
	if(bldOneShot("BldBisectActive"))
		dbglog("[BldBisect] active: %d frames/variant, sample 1/%d frames (max %d), %d variants",
		       kBlackMassBisectFrames, kBlackMassBisectSampleEvery,
		       kBlackMassBisectSamplesMax, kBlackMassBisectVariants);
	const unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(frame != s_bldBisectLastFrame){
		s_bldBisectLastFrame = frame;
		if(s_bldBisectFramesInVariant >= kBlackMassBisectFrames){
			s_bldBisectFramesInVariant = 0;
			if(++s_bldBisectVariant >= kBlackMassBisectVariants){
				bldBisectEmitVerdicts();
				s_bldBisectVariant = 0;
			}
		}
		s_bldBisectFramesInVariant++;
		s_bldBisectSlots[s_bldBisectVariant].frames++;
	}
	return s_bldBisectVariant;
}

// Sample budget: true at most once per frame, on the sampling cadence, while
// the variant still has samples left.
static bool
bldBisectSampleDue(void)
{
	if(!kBlackMassBisect)
		return false;
	const unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(s_bldBisectSampleFrame == frame)
		return false;	// one pipeline stall per frame at most
	if(s_bldBisectFramesInVariant % kBlackMassBisectSampleEvery != 0)
		return false;
	if(s_bldBisectSlots[s_bldBisectVariant].samples >= kBlackMassBisectSamplesMax)
		return false;
	s_bldBisectSampleFrame = frame;
	return true;
}

// 1x1 white texture for variant 3 (A8R8G8B8, managed: survives device reset).
// Created lazily; NULL on any failure so the variant falls back to the real
// IBL bind instead of sampling an unbound stage.
static IDirect3DTexture9 *
bldBisectWhiteTexture(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL)
		return NULL;
	// Hardening: a cached texture belongs to the device that created it. A
	// replaced device object drops the old texture first (managed textures
	// survive a reset on the SAME device, so only a pointer change drops it).
	if(s_bldBisectWhiteTex != NULL && s_bldBisectWhiteDev != dev){
		bldReleaseSafe(s_bldBisectWhiteTex);
		s_bldBisectWhiteTex = NULL;
		s_bldBisectWhiteDev = NULL;
	}
	if(s_bldBisectWhiteTex != NULL)
		return s_bldBisectWhiteTex;
	IDirect3DTexture9 *tex = NULL;
	if(FAILED(dev->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, NULL)) || tex == NULL)
		return NULL;
	D3DLOCKED_RECT lr;
	if(FAILED(tex->LockRect(0, &lr, NULL, 0)) || lr.pBits == NULL){
		bldReleaseSafe(tex);
		return NULL;
	}
	*(unsigned int*)lr.pBits = 0xFFFFFFFFu;	// A8R8G8B8 white
	tex->UnlockRect(0);
	s_bldBisectWhiteTex = tex;
	s_bldBisectWhiteDev = dev;
	return s_bldBisectWhiteTex;
}

// Raw texel of the CURRENT render target at (x,y). Same stage numbering as the
// [BldPS] readback (0 ok, 1 GetRenderTarget ... 9 SEH fault). POD-only body: the
// __try/__except containment lives here so the C++ callers never need one
// (C2712), and every surface is released on every path.
struct BldBisectPixel {
	int ok;		// 1 = raw texel copied
	int stage;	// 0 ok, else the failing step
	int hr;		// HRESULT of the failing D3D call (0 when none)
	int x, y;	// sampled pixel (clamped to the RT)
	D3DFORMAT fmt;	// RT format
	unsigned char raw[16];
	int rawBytes;	// bytes really copied out of the lock
};

static BldBisectPixel
bldBisectReadback1x1(int x, int y)
{
	BldBisectPixel out;
	memset(&out, 0, sizeof(out));
	out.x = x;
	out.y = y;
	out.stage = -1;
	out.fmt = D3DFMT_UNKNOWN;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL)
		return out;
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *smallRT = NULL;
	IDirect3DSurface9 *sys = NULL;
	IDirect3DTexture9 *smallTex = NULL;
	D3DSURFACE_DESC desc;
	D3DLOCKED_RECT lr;
	RECT srcRect;
	int locked = 0;
	memset(&desc, 0, sizeof(desc));
	memset(&lr, 0, sizeof(lr));
	srcRect.left = srcRect.top = srcRect.right = srcRect.bottom = 0;
	__try {
		out.stage = 1;
		if(FAILED(dev->GetRenderTarget(0, &rt)) || rt == NULL)
			__leave;
		out.stage = 2;
		if(FAILED(rt->GetDesc(&desc)))
			__leave;
		if(x < 0) x = 0;
		if(y < 0) y = 0;
		if(x >= (int)desc.Width) x = (int)desc.Width - 1;
		if(y >= (int)desc.Height) y = (int)desc.Height - 1;
		out.x = x;
		out.y = y;
		out.fmt = desc.Format;
		out.stage = 3;
		if(FAILED(dev->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET, desc.Format,
		                            D3DPOOL_DEFAULT, &smallTex, NULL)) || smallTex == NULL)
			__leave;
		out.stage = 4;
		if(FAILED(smallTex->GetSurfaceLevel(0, &smallRT)) || smallRT == NULL)
			__leave;
		srcRect.left = x; srcRect.top = y; srcRect.right = x + 1; srcRect.bottom = y + 1;
		out.stage = 5;
		out.hr = (int)dev->StretchRect(rt, &srcRect, smallRT, NULL, D3DTEXF_POINT);
		if(FAILED((HRESULT)out.hr))
			__leave;
		out.stage = 6;
		if(FAILED(dev->CreateOffscreenPlainSurface(1, 1, desc.Format, D3DPOOL_SYSTEMMEM,
		                                          &sys, NULL)) || sys == NULL)
			__leave;
		out.stage = 7;
		out.hr = (int)dev->GetRenderTargetData(smallRT, sys);
		if(FAILED((HRESULT)out.hr))
			__leave;
		out.stage = 8;
		if(FAILED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY)) || lr.pBits == NULL)
			__leave;
		locked = 1;
		out.rawBytes = (int)lr.Pitch;
		if(out.rawBytes > (int)sizeof(out.raw)) out.rawBytes = (int)sizeof(out.raw);
		if(out.rawBytes > 0)
			memcpy(out.raw, lr.pBits, (size_t)out.rawBytes);
		sys->UnlockRect();
		locked = 0;
		lr.pBits = NULL;
		out.hr = 0;
		out.stage = 0;
		out.ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		out.ok = 0;
		out.stage = 9;
	}
	if(locked)
		bldUnlockSafe(sys);
	bldReleaseSafe(sys);
	bldReleaseSafe(smallRT);
	bldReleaseSafe(smallTex);
	bldReleaseSafe(rt);
	return out;
}

// IEEE half -> float. Zero/subnormal/Inf/NaN all report 0: this only feeds a
// luma average and a NaN would poison it.
static float
bldBisectHalfToFloat(unsigned short h)
{
	const unsigned s = (h >> 15) & 1u;
	const unsigned e = (h >> 10) & 0x1Fu;
	const unsigned m = h & 0x3FFu;
	if(e == 0 || e == 31)
		return 0.0f;
	const unsigned bits = (s << 31) | ((e - 15u + 127u) << 23) | (m << 13);
	float f;
	memcpy(&f, &bits, sizeof(f));
	return f;
}

// Rec.709 luma of one decoded texel, 0..1; negative = unreadable (unknown
// format / short lock) so the caller counts NO sample instead of a fake black.
static float
bldBisectLuma(D3DFORMAT fmt, const unsigned char *src, int avail)
{
	float r = 0.0f, g = 0.0f, b = 0.0f;
	switch(fmt){
	case D3DFMT_X8R8G8B8:
	case D3DFMT_A8R8G8B8: {
		if(avail < 4) return -1.0f;
		unsigned d;
		memcpy(&d, src, 4);
		r = (float)((d >> 16) & 0xFFu) / 255.0f;
		g = (float)((d >> 8) & 0xFFu) / 255.0f;
		b = (float)(d & 0xFFu) / 255.0f;
		break;
	}
	case D3DFMT_A2R10G10B10: {
		if(avail < 4) return -1.0f;
		unsigned d;
		memcpy(&d, src, 4);
		r = (float)((d >> 20) & 0x3FFu) / 1023.0f;
		g = (float)((d >> 10) & 0x3FFu) / 1023.0f;
		b = (float)(d & 0x3FFu) / 1023.0f;
		break;
	}
	case D3DFMT_R5G6B5: {
		if(avail < 2) return -1.0f;
		unsigned short d;
		memcpy(&d, src, 2);
		r = (float)((d >> 11) & 0x1Fu) / 31.0f;
		g = (float)((d >> 5) & 0x3Fu) / 63.0f;
		b = (float)(d & 0x1Fu) / 31.0f;
		break;
	}
	case D3DFMT_X1R5G5B5:
	case D3DFMT_A1R5G5B5: {
		if(avail < 2) return -1.0f;
		unsigned short d;
		memcpy(&d, src, 2);
		r = (float)((d >> 10) & 0x1Fu) / 31.0f;
		g = (float)((d >> 5) & 0x1Fu) / 31.0f;
		b = (float)(d & 0x1Fu) / 31.0f;
		break;
	}
	case D3DFMT_A16B16G16R16F: {
		if(avail < 8) return -1.0f;
		unsigned short h[4];
		memcpy(h, src, 8);
		r = bldBisectHalfToFloat(h[0]);
		g = bldBisectHalfToFloat(h[1]);
		b = bldBisectHalfToFloat(h[2]);
		break;
	}
	case D3DFMT_A32B32G32R32F: {
		if(avail < 16) return -1.0f;
		float f[4];
		memcpy(f, src, 16);
		r = f[0]; g = f[1]; b = f[2];
		break;
	}
	default:
		return -1.0f;
	}
	if(!(r == r)) r = 0.0f;	// NaN -> 0
	if(!(g == g)) g = 0.0f;
	if(!(b == b)) b = 0.0f;
	if(r < 0.0f) r = 0.0f;
	if(r > 1.0f) r = 1.0f;
	if(g < 0.0f) g = 0.0f;
	if(g > 1.0f) g = 1.0f;
	if(b < 0.0f) b = 0.0f;
	if(b > 1.0f) b = 1.0f;
	return 0.2126f*r + 0.7152f*g + 0.0722f*b;
}

// Sample the pixel the atomic's bounding-sphere centre projects to (the
// [BldPS] rule: row-vector WVP, viewport centre when behind/outside) and fold
// it into the running variant. wvpOpt may be NULL (variant 1 has no PBR
// transform in scope) - the composed WVP is then recomputed.
static void
bldBisectProbe(RpAtomic *atomic, const float *wvpOpt)
{
	if(!bldBisectSampleDue())
		return;
	// Main camera only (same gate as [BldPS]): a reflection or spheremap pass
	// draws into its own RT and its pixel says nothing about the visible world.
	if(gRenderingSpheremap || Scene.camera == NULL ||
	   (RwCamera*)RWSRCGLOBAL(curCamera) != Scene.camera)
		return;
	if(atomic == NULL)
		return;
	float wvpLocal[16];
	const float *m = wvpOpt;
	if(m == NULL){
		pipeGetComposedTransformMatrix(atomic, wvpLocal);
		m = wvpLocal;
	}
	D3DVIEWPORT9 vp;
	int vx = 0, vy = 0, vw = 0, vh = 0;
	if(d3d9device && SUCCEEDED(d3d9device->GetViewport(&vp))){
		vx = (int)vp.X;
		vy = (int)vp.Y;
		vw = (int)vp.Width;
		vh = (int)vp.Height;
	}
	int px = vx + vw / 2;
	int py = vy + vh / 2;
	const RwV3d &c = atomic->boundingSphere.center;
	const float clipW = c.x*m[3] + c.y*m[7] + c.z*m[11] + m[15];
	if(clipW > 1e-6f){
		const float clipX = c.x*m[0] + c.y*m[4] + c.z*m[8] + m[12];
		const float clipY = c.x*m[1] + c.y*m[5] + c.z*m[9] + m[13];
		const float nx = clipX / clipW;
		const float ny = clipY / clipW;
		if(nx > -1.5f && nx < 1.5f && ny > -1.5f && ny < 1.5f){
			px = vx + (int)((nx * 0.5f + 0.5f) * (float)vw);
			py = vy + (int)((0.5f - ny * 0.5f) * (float)vh);
		}
	}
	if(px < vx) px = vx;
	if(py < vy) py = vy;
	if(vw > 0 && px >= vx + vw) px = vx + vw - 1;
	if(vh > 0 && py >= vy + vh) py = vy + vh - 1;

	const BldBisectPixel rb = bldBisectReadback1x1(px, py);
	const float luma = rb.ok ? bldBisectLuma(rb.fmt, rb.raw, rb.rawBytes) : -1.0f;
	if(luma < 0.0f)
		return;	// unreadable pixel / unknown format: no sample
	BldBisectSlot &slot = s_bldBisectSlots[s_bldBisectVariant];
	slot.lumaSum += luma;
	slot.samples++;
	if(luma < kBlackMassBisectBlackLuma)
		slot.blackCount++;
}

// =============================================================================
// UN6 M4: cap-gated per-mesh blocks of the PBR body
// -----------------------------------------------------------------------------
// Each block below was cut out of CCustomBuildingDNPipeline__CustomPipeRenderCB_
// PBR verbatim (guards, comments and receipts kept) and is entered from the
// same position through `if(bldVariantCap(BLD_CAP_X)) bldX(...)`: a plain
// runtime branch on the active descriptor row's mask, no #if. The pbr row sets
// all four caps, so the PBR call sequence is unchanged; a row without a cap
// simply never runs the block (docs/reports/building-variants-unified.md §4.1,
// §6 M4/M5).
// =============================================================================

// IBL state re-assert after the RenderIBLBuffer Im2D pass (BLD_CAP_IBL).
// Same body as the inline block: alpha/blend/zwrite repair, then the cull and
// full alpha-block pins with the entity's own cull mode.
static void
bldIblReassertState(RwUInt32 bldCull)
{
	// RenderIBLBuffer draws a fullscreen Im2D pass (ImmediateMode
	// Store/Set/ReStore + raw D3DRS writes). Only re-asserting cull left
	// D3DRS_ALPHATESTENABLE / ALPHAREF / blend on the DEVICE free to drift
	// from the rw cache Switch already canonicalised — alpha-cutout road
	// decals then accept their fully-transparent black texels and paint
	// ink blots across the road (PS2/Xbox never call RenderIBLBuffer, so
	// only Building=PBR shows this). Re-force the same dual-layer entry
	// states pipeEnterAlphaMode sets, WITHOUT a nested save/exit (the
	// Switch owns the save). Per-mesh VERTEXALPHAENABLE sets after this
	// still reach the device because the baseline is cache/device aligned.
	{
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);

		int aref = 0, afn = 0;
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &aref);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &afn);
		// ref=0 + GREATEREQUAL accepts every texel (same degenerate the
		// pipelinecommon entry repairs) — force ref>=1 and ON.
		if(aref == 0){
			aref = 1;
			RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)aref);
		}
		// rw -> D3D conversion is pipeAlphaFuncToD3D's job (pipelinecommon);
		// its LUT pins rw NA/garbage to D3DCMP_GREATEREQUAL and is the
		// identity for 1..8 (both enums verified against the headers).
		// `afn` stays untouched in the RW cache on purpose — the
		// pipeForceAlphaBlock() call a few lines below normalises it
		// rw-side as well, so layers (1)/(2)/(3) converge there.
		DWORD d3dfn = (DWORD)pipeAlphaFuncToD3D((RwUInt32)afn);
		RwD3D9SetRenderState(D3DRS_ALPHAREF, (DWORD)aref);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, d3dfn);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

		// Switch forced zwrite TRUE on all three layers; the IBL pass can
		// leave the raw device side off again. The L1/L2 sets above are
		// applied[]-gated: when the driver cache already holds TRUE they
		// no-op and never reach the device - the unconditional raw write is
		// the only thing that repairs layer (3) (same argument as the
		// Switch's entry/exit triple).
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	}
	// Re-assert the pipe cull (Im2D fullscreen pass may leave CULLNONE):
	// rw-only was not enough — when the rw cache already said BACK the
	// set no-opped while the device kept the pass's leftover value
	// (double no-op, see pipelinecommon pipeForceCullMode block comment).
	// bldCull (not a literal CULLBACK): the entity's own CULLNONE must
	// survive the IBL pass too.
	pipeForceCullMode(bldCull);
	// RenderIBLBuffer's Im2D pass also raw-writes the alpha/blend block, and
	// the Switch's repair above ran BEFORE it: re-run it so the IBL pass's
	// leftovers (device alpha test/blend left off, ref left at 0) cannot
	// reach this cb's decal sublayers. PBR never re-asserts alpha itself
	// inside the mesh loop, so this is the last repair point before the
	// draws.
	pipeForceAlphaBlock();
}

// Forward+ cluster constant upload (BLD_CAP_FORWARD_PLUS): c45/c48-c111 and
// the s5 tile-index bind. The callee keeps its own config self-guard.
static void
bldClusterUpload(void)
{
	ForwardPlus_SetConstants();
}

// Texture-alpha classifier block of the mesh body (BLD_CAP_TAC). Verbatim
// inline body: same config guard, same TAC switch, same hasAlpha updates.
static int
bldMeshTACClassify(RpMaterial *material, bool vertexAlpha, bool vertexAlphaIsAlpha, bool *hasAlpha)
{
	int texAlphaClass = TAC_UNKNOWN;
	if(config && config->texAlphaClassify && material->texture)
		texAlphaClass = bldClassifyTextureAlphaMemo(material->texture);
	switch(texAlphaClass){
	case TAC_OPAQUE:
	case TAC_CUTOUT:
		// A classified texture owns the blend decision, but real
		// vertex alpha still needs its blend: force it off only when
		// the mesh carries none (vehiclePipe reconcile).
		if(!vertexAlpha)
			*hasAlpha = false;	// blend off
		break;
	case TAC_FADED:
		// Real intermediate alpha blends - but only where vertex alpha
		// actually IS alpha: WIND meshes pack wind data in that lane
		// (vertexAlphaIsAlpha == false, see above), so their material
		// decision stands instead of being overridden to blend.
		*hasAlpha = *hasAlpha || vertexAlphaIsAlpha;	// blend on
		break;
	case TAC_UNKNOWN:
	default:
		break;			// legacy decision
	}
	return texAlphaClass;
}

// TreeAlpha PS bind for one mesh (BLD_CAP_TREE_PS). Returns the bound PS (NULL
// when none) so the caller's alpha-test policy can keep its `!treePS` gate;
// *meshPS is updated exactly as the inline block did.
static void *
bldMeshTreeBind(RpAtomic *atomic, RpMaterial *material, void **meshPS, const float *ambientPS)
{
	void *treePS = buildingPipe_bindTreeAlpha(atomic, material);
	if(treePS){
		*meshPS = treePS;
		// TreeAlpha_Upload raw-wrote PS c1 and c24 behind the dedupe:
		// forget the cached c1 so the next cached writer cannot skip on a
		// stale hit, and put this callback's ambient back on c24 (it is
		// uploaded once above the mesh loop, so the tree's copy would
		// otherwise shade every later mesh of the atomic).
		bldConstInvalidate(1, 1);
		RwD3D9SetPixelShaderConstant(24, ambientPS, 1);
	}
	return treePS;
}


void
CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	// [BldBisect] harness tick (no-op unless kBlackMassBisect). Variant 1
	// re-routes this atomic through the legacy PS2 callback selection and
	// returns: the pixel sample then tells whether the PS2 chain renders the
	// same mass non-black.
	const int bisectVariant = bldBisectTick();
	if(bisectVariant == 1){
		CCustomBuildingDNPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		bldBisectProbe((RpAtomic*)object, NULL);
		return;
	}
	bldDedupReset();	// PERF3: per-callback set cache (see bldDedupReset)
	// [DrawSort] bucket is per callback too: it mirrors the dedupe above.
	bldDrawSortReset();
	// UN6 M4: this callback's body caps are the pbr row's for the whole
	// call. The shader-family sub-states (the Xbox fallback pair below)
	// switch the active row only around their selectPS call - the one
	// reader of the row's PS caps (bld_variants.cpp).
	bldSetActiveVariant(BLD_V_PBR);
	// Render IBL cubemap once per frame (sky capture for vehicle environment
	// reflections). Buildings render before vehicles, so this is usually the
	// right time. The frame stamp + camera gate now live in
	// pipeEnsureIBLBuffer (pipelinecommon.cpp) and are SHARED with the
	// vehicle Env cb — the only other g_iblTex consumer — so combos with
	// buildingPipe != PBR (e.g. BUILDING_GTAIV buildings + CAR_MODERN
	// vehicles) still get a rendered IBL, and neither pipe can render it
	// twice in one frame.
	// Cull snapshot BEFORE the IBL pass: the Switch established the
	// entity's own cull mode (CULLNONE survives for DISABLE_BACKFACE_
	// CULLING models - wires, cables, fences - see pipeEnterCullMode).
	// RenderIBLBuffer's Im2D pass may leave CULLNONE behind, so cull is
	// re-forced after it - with the value the entity actually asked for.
	// The old hardcoded CULLBACK re-culled that double-sided geometry for
	// the whole PBR callback even after the Switch started honouring it.
	RwUInt32 bldCull = rwCULLMODECULLBACK;
	RwRenderStateGet(rwRENDERSTATECULLMODE, &bldCull);
	if(bldCull != rwCULLMODECULLNONE && bldCull != rwCULLMODECULLBACK)
		bldCull = rwCULLMODECULLBACK;
	// legacyFaithful (B16): skip the IBL capture/bind/sampler bracket.
	if(!bldLegacyFaithful())
		pipeEnsureIBLBuffer();

	// UN6 M4: the IBL re-assert is a pbr-row capability (BLD_CAP_IBL).
	// Plain runtime branch on the descriptor mask - no #if.
	if(bldVariantCap(BLD_CAP_IBL) && !bldLegacyFaithful())
		bldIblReassertState(bldCull);

	// (Building material / FX profile table: removed. The per-mesh PS
	// c112-c116 uploads were dead - no shader declares those registers
	// (main_building ends at clusterLightCol c80-c111) - so the GPU path and
	// its CPU table init are gone. See the include-site note at the top.)

	// Wall-clock gate: pbrFrameCount increments per building atomic draw
	// (hundreds/frame), so the old `% 300` fired ~35 lines/s (47% of the
	// entire log in the 03:26 run: 42,704 lines / 3.9 MB). Emit the first
	// call, then one heartbeat per 60 s (wrap-safe GetTickCount).
	pbrFrameCount++;
	{
		static DWORD s_pbrBldNextTick = 0;
		const DWORD nowTick = GetTickCount();
		if(s_pbrBldNextTick == 0 || (LONG)(nowTick - s_pbrBldNextTick) >= 0){
			s_pbrBldNextTick = nowTick + 60000u;
			dbglog("PBRBuilding: frame %d object=%p type=%d flags=0x%X", pbrFrameCount, object, type, flags);
		}
	}

	RpAtomic *atomic = (RpAtomic*)object;

	RwMatrix ident;
	RwMatrixSetIdentity(&ident);

	RwFrame* frame = (RwFrame*)atomic->object.object.parent;
	if(!frame) return;
	if (RWSRCGLOBAL(curCamera)) { _rwD3D9EnableClippingIfNeeded(object, type); }
	// NULL curCamera before first BeginUpdate or during scene teardown causes 0x7FAD4D fault;
	// clipping is meaningless without a camera

	// Transform (WVP + world matrix for PBR)
	float transform[16];
	pipeGetComposedTransformMatrix(atomic, transform);
	// W7-5a wind parity (treeWind.h): buildingPBRVS has no wind VS, so a WIND
	// atomic loses its sway in this pipe while PS2/Xbox keep theirs. The CPU
	// object-space tilt is the documented substitute (TreeWind_ApplyToTransform)
	// and is a no-op for every other atomic. Only on the PBR-VS path: the
	// fallback binds xboxBuildingWindVS for WIND, which already sways (and the
	// helper must never stack on it). Gated on config->treeWind so the default
	// profile keeps the exact current frame.
	// legacyFaithful (B11): CPU wind tilt skipped.
	if(config->treeWind && buildingPBRVS && !bldLegacyFaithful())
		TreeWind_ApplyToTransform(atomic, transform);
	RwD3D9SetVertexShaderConstant(REG_transform, transform, 4);

	// World matrix at c24-c27 for buildingPBRVS (world-space normals, positions, view dir)
	float worldMat[16];
	pipeGetWorldMatrix(worldMat);
	RwD3D9SetVertexShaderConstant(24, worldMat, 4);

	RxD3D9ResEntryHeader *resEntryHeader;
	RxD3D9InstanceData *instancedData;
	buildingPipe_setupResEntry(repEntry, &resEntryHeader, &instancedData);
	if(!resEntryHeader)
		return;	// hardening: null res entry (PBR envelope not entered yet)

	setDnParams(atomic);

	// Frame-constant cache key: camera-dependent blocks below (eye) are keyed
	// on the live camera, light blocks on their sources.
	unsigned int bldFrame = RWSRCGLOBAL(renderFrame);
	const void *bldCamera = (const void*)RWSRCGLOBAL(curCamera);

	// buildingPBRVS is optional: without it this cb falls back to
	// xboxBuildingVS/xboxBuildingWindVS, which read VS c36 as fxParams
	// {shininess, lightmult} and c37 as envXform {-, -, scaleX, scaleY}
	// (shaders/vs/xboxBuildingVS.hlsl:10-11,16-17,42,47) instead of the PBR
	// VS's eye (c36) / envmat (c38). Decided once here so the c36 upload
	// below and the shader bind further down branch on the same bool.
	bool fallbackSelected = (buildingPBRVS == NULL);
	// M2/M4: the fallback pair is the Xbox shader family (xboxBuildingVS/
	// WindVS bound above, Xbox PS family selected per mesh below), so
	// selectPS caps resolve against the xbox row THERE - the same sub-state
	// pattern as `iv` inside the PS2 callback. The row is switched around
	// that one selectPS call and restored; the PBR body caps (TAC, IBL,
	// tree, cluster) stay the pbr row's for the whole callback.

	// Eye position (PBR addition) - with null checks like vehicle pipe
	RwV3d eyePos = buildingPipe_getEyePos();
	// float4 on purpose: RwD3D9Set*ShaderConstant copies whole registers, so
	// handing it the 3-float RwV3d reads 4 bytes past it (garbage/NaN in .w).
	float eyeV[4] = { eyePos.x, eyePos.y, eyePos.z, 0.0f };
	if(!fallbackSelected){
		// The cache fingerprint stays 3 floats (the eye has no .w).
		if(!bldConstReuse(BLDC_EYE_VS, bldFrame, bldCamera, 0, eyeV, 3))
			RwD3D9SetVertexShaderConstant(36, eyeV, 1);
	}else{
		// c36 holds fxParams on this path, not the eye: drop any cached eye
		// block so a later PBR-VS callback cannot skip its upload on a hit.
		s_bldConstCache[BLDC_EYE_VS].valid = false;
	}
	// PS c2 is NOT cached: fog/water callbacks write the same register.
	RwD3D9SetPixelShaderConstant(2, eyeV, 1);

	// Lights — Force variants bypass rpLIGHTLIGHTATOMICS flag gate.
	// VS block stays per atomic: the vehicle cb writes LOCAL-space light
	// directions into the same VS registers, so a cached VS block could be
	// stale after a vehicle pass.
	// legacyFaithful (B8): skip direct-light uploads (VS/PS c5-c18).
	static float zero4[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	if(!bldLegacyFaithful()){
		pipeUploadLightColorForce(pDirect, REG_directCol);
		pipeUploadLightDirectionForce(pDirect, REG_directDir);
		// Clear extra light arrays — D3D9 constants persist across draw calls.
		// Stale values from vehicle pipe or game rendering would be treated as
		// phantom extra lights by the PBR multi-light loop, creating a bright
		// halo that follows the camera.
		for(int i = 0; i < 6; i++){
			RwD3D9SetVertexShaderConstant(REG_directCol + 1 + i, zero4, 1);   // VS c6-c11
			RwD3D9SetVertexShaderConstant(REG_directDir + 1 + i, zero4, 1);   // VS c13-c18
		}
	}

	// PS light block (c5-c18): frame-constant and identical from every PBR
	// writer (global sun direction; extras zeroed). Cached per frame, only
	// when no extra directionals: with extras the vehicle cb fills c6-c18
	// while this cb zeroes them, so a hit after the vehicle pass could keep
	// the wrong set. Bypassing also invalidates the entry.
	{
		float fp[16];
		int fn = bldLightFingerprint(fp);
		bool reuse = false;
		if(NumExtraDirLightsInWorld == 0)
			reuse = bldConstReuse(BLDC_LIGHTS, bldFrame, pDirect, NumExtraDirLightsInWorld, fp, fn);
		else
			s_bldConstCache[BLDC_LIGHTS].valid = false;
		if(!reuse && !bldLegacyFaithful()){	// legacyFaithful (B8)
			pipeUploadLightColorForcePS(pDirect, REG_directCol);
			pipeUploadLightDirectionForcePS(pDirect, REG_directDir);
			for(int i = 0; i < 6; i++){
				RwD3D9SetPixelShaderConstant(REG_directCol + 1 + i, zero4, 1);    // PS c6-c11
				RwD3D9SetPixelShaderConstant(REG_directDir + 1 + i, zero4, 1);    // PS c13-c18
			}
		}
	}
	bldConstLog();

	// Env map setup (from Xbox building pipeline)
	RwMatrix envmat;
	CustomBuildingEnvMapPipeline__SetupEnv(atomic, NULL, &envmat);
	RwD3D9SetVertexShaderConstant(REG_envmat, &envmat, 3);

	// Q43: EDED WIND consumer default-off (see PS2 callback note).
	DefinedVertexShader definedVertexShader =
		(config && config->ededWindEnable != 0)
			? (DefinedVertexShader)GetDefinedShader(atomic)
			: DefinedVertexShader::DEFAULT;

	// Set PBR building shaders
	bool vertexAlphaIsAlpha = true;
	bool pbrVsOk = true;
	// Effective PS of the pre-loop PBR bind. buildingPipe_bindPS substitutes
	// simplePS when buildingPBRPS failed to load, so the requested handle is
	// not necessarily the bound one - the per-mesh receipt must report (and
	// the prepass/classify restores must re-bind) what really ran.
	void *boundPBRPS = NULL;
	// legacyFaithful (B11): skip wind params/VS selection.
	if (!fallbackSelected) {
		if (definedVertexShader == DefinedVertexShader::WIND && !bldLegacyFaithful()) {
			vertexAlphaIsAlpha = false;
			setWindParams(atomic, frame);
		}
		buildingPipe_bindVS(buildingPBRVS, "pbrbld_vs");
	} else {
		if (definedVertexShader == DefinedVertexShader::WIND && !bldLegacyFaithful()) {
			vertexAlphaIsAlpha = false;
			setWindParams(atomic, frame);
			pbrVsOk = buildingPipe_bindVS(xboxBuildingWindVS, "pbrbld_wind_vs");
		} else {
			pbrVsOk = buildingPipe_bindVS(xboxBuildingVS, "pbrbld_xbox_vs");
		}
	}
	// Pixel shader is part of the fallback selection. buildingPBRPS
	// (main_building) reads TEXCOORD1-5 as world normal/pos/view/sun/cam-normal;
	// xboxBuildingVS/WindVS write only TEXCOORD0/1 (TEXCOORD1 = env-map UV) +
	// COLOR0/1, so pairing them leaves those interpolators undefined ->
	// NaN/black shading. On the fallback VS path the matching Xbox PS family
	// is selected per mesh in the loop below instead.
	if(!fallbackSelected)
		boundPBRPS = buildingPipe_bindPS(buildingPBRPS, "pbrbld_ps");

	// Upload ambient color to PS c24 for PBR ambient term (matches vehicle pipe).
	// bldAmb is the sanitised + floored value THROUGH the H3 yellow-chroma guard
	// (bldUploadAmbientGuarded above); the SAME value feeds VS c4 per mesh below,
	// so c4 and c24 can never disagree. bldAmbFloored records whether the floor
	// changed the raw chain (for the [BldBlack] receipt).
	RwRGBAReal bldAmb = bldUploadAmbientGuarded();
	const bool bldAmbFloored = bldAmbientBelowFloor(buildingAmbient);
	float ambientPS[4] = { bldAmb.red, bldAmb.green, bldAmb.blue, 0.0f };
	// legacyFaithful (B10): skip the ambient constant upload.
	if(!bldLegacyFaithful())
		RwD3D9SetPixelShaderConstant(24, ambientPS, 1);

	// [BldDraw] one-shot callback-entry receipt (bounded: dbglog_first). The
	// per-mesh verdict line below is SILENT when no black test fires, so a run
	// with ZERO [BldBlack] lines cannot tell "the callback never runs" from
	// "the conditions never match" (the NB2 run). This line proves the
	// callback ran and what it was handed; the bounded probe in the loop then
	// dumps what the first draws actually contain.
	if(bldOneShot("BldPBRcb"))
		dbglog("[BldDraw] pbr_cb meshes=%d fallback=%d vsOk=%d ps=%p "
		       "amb=(%.3f,%.3f,%.3f) floored=%d atomic=%p",
		       resEntryHeader ? (int)resEntryHeader->numMeshes : -1,
		       fallbackSelected ? 1 : 0, pbrVsOk ? 1 : 0, boundPBRPS,
		       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
		       bldAmbFloored ? 1 : 0, (void*)atomic);

	// Universal dynamic-sky ambient weight (PS c20) — shared with the vehicle path.
	float iblAmbient[4] = { config->pbrIblAmbientWeight, 0.0f, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(20, iblAmbient, 1);

	// Edge-smoothing strength (PS c112, main_building): the runtime
	// replacement for the old compile-time SFX_EDGE_SMOOTH gate. x = 0 is an
	// exact identity in the shader. Only the PBR building PS declares c112;
	// the fallback Xbox PS family never reads it, so skip the upload there.
	if(!fallbackSelected){
		float edgeP[4] = { config->edgeSmoothEnable ? config->edgeSmoothStrength : 0.0f,
		                   0.0f, 0.0f, 0.0f };
		bldSetPSConst(112, edgeP, 1);
	}

	// Bind the dynamic-sky IBL capture to stage 3 (raw D3D9, same as the proven
	// vehicle path). Without this, main_building's iblTex sample reads stale/black
	// state. Stage 0 stays RW-cached, so no rwRENDERSTATETEXTURERASTER resync needed.
	// iblBound feeds the per-mesh bldEnv upload: the sky-reflect term must be
	// 0 whenever s3 is unbound (an unbound sampler reads undefined).
	bool iblBound = false;
	// Stage-3 sampler tuple at the bind, handed back at cb exit (pair of the
	// force below - same bracket as vehiclePipe.cpp's EnvPBR s3 save/restore).
	BldSamplerState iblS3Entry;
	iblS3Entry.valid = false;
	// legacyFaithful (B16): skip IBL raw s3 bind + sampler bracket.
	if(!bldLegacyFaithful()){
		extern IDirect3DTexture9 *g_iblTex;
		IDirect3DDevice9 *dev = d3d9device;
		// [BldBisect] variant 3: bind a 1x1 WHITE texel on s3 instead of the
		// IBL capture - separates "the IBL content is black" from "the IBL
		// sample path is broken". Same sampler tuple and iblBound contract as
		// the real bind; falls back to g_iblTex if the white texture failed.
		IDirect3DTexture9 *iblTexToBind = g_iblTex;
		if(bisectVariant == 3){
			IDirect3DTexture9 *white = bldBisectWhiteTexture();
			if(white != NULL)
				iblTexToBind = white;
		}
		if(dev && iblTexToBind){
			dev->SetTexture(3, iblTexToBind);
			// CLAMP/LINEAR on ALL THREE filters: the probe is ~480x270 and
			// covers the whole screen, so a POINT filter (MIN, MAG or the
			// never-set MIP) snaps every screen pixel to one probe texel -
			// the hard block grid - and WRAP folds its edges. Reads back the
			// live state, writes only what differs, and logs one
			// [BldIblSamp] receipt per distinct tuple.
			bldSamplerForceLinear(3, true, "ibl", &iblS3Entry);
			iblBound = true;
		}
	}

	// Native-first: the half-res normal buffer is no longer bound on s4 for
	// PBR - its blend into world-space N was removed (view-space,
	// depth-reconstructed buffer tilts shading at silhouettes). SSAO and
	// PipeChain keep their own consumers. c24.w therefore stays 0.
	// The c29 screen-size basis below still serves any remaining consumers.
	// TRANSIENT-camRas FIX (wavy floor): the live RwCameraGetRaster read can
	// return a NON-SCREEN raster while the scene pass runs (log evidence:
	// "[FxAlpha] Coronas.Reflections camRas=... 2048x1024 != screen 1920x1080"
	// ×23 — a reflection-class RT left live as the camera raster). c29
	// (screenSize) built from the 2048x1024 raster scales VPOS by
	// 1/2048,1/1024 instead of 1/1920,1/1080 and poisoned every downstream
	// consumer of that basis.
	// Fix: derive the screen size from the trusted postfx cache (captured at
	// ColourFilter_switch with the camera provably on the screen — the same
	// source the pipe-chain classify RT and IBL capture use), fall back to the
	// live read only before the first capture.
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL; // NULL camera → 0x7FAD4D-class fault
	int scrW = 0, scrH = 0;
	bool screenKnown = GetScreenSize(&scrW, &scrH);
	{
		if(screenKnown){
			float sw = (float)scrW, sh = (float)scrH;
			float screenP[4] = { sw, sh, 1.0f/max(sw, 1e-7f), 1.0f/max(sh, 1e-7f) };
			RwD3D9SetPixelShaderConstant(29, screenP, 1);
		}else if(camRas){
			// First-frame fallback only (cache not yet captured).
			float sw = (float)camRas->width, sh = (float)camRas->height;
			float screenP[4] = { sw, sh, 1.0f/max(sw, 1e-7f), 1.0f/max(sh, 1e-7f) };
			RwD3D9SetPixelShaderConstant(29, screenP, 1);
		}
	}

	// Forward+ clustered point lights: bind the tile index texture (s5).
	// UN6 M4: cap-gated block (BLD_CAP_FORWARD_PLUS), same position.
	// legacyFaithful (B18): skip Forward+ clustered lights.
	if(bldVariantCap(BLD_CAP_FORWARD_PLUS) && !bldLegacyFaithful())
		bldClusterUpload();

	// Snapshot AFTER the IBL re-assert above on purpose: this restore must hand
	// back the repaired canonical baseline the draws below run under, not the
	// Im2D leftovers; the outer Switch's exit restores the true cb entry.
	// UN6 M3: shared envelope. PBR's save position is HERE - post-IBL - so
	// per-variant ordering is preserved by construction (report §5/§7.3).
	BldEnvelope env;
	bldEnvelopeEnter(BLD_V_PBR, &env, atomic);
	// Alpha-test function the classifier's OPAQUE override restores after each
	// draw (canonical here: pipeForceAlphaBlock ran above). Read-only capture:
	// the envelope's tree push moves ALPHAREF, never ALPHATESTFUNCTION.
	RwUInt32 savedAlphaFunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &savedAlphaFunc);

	// Quarter-res depth prepass: one bracket per atomic (plan #2).
	// Batched before the main mesh loop so RT/DS/VP/state/PS save-restore
	// happens once per atomic instead of per mesh. Depth-only (VPOS.z)
	// needs PBR VS + WVP (c0-c3, per-atomic) and mesh geometry; no material/
	// texture/PS constants. Eligibility matches former per-mesh gate:
	// PBR VS (not fallback), main camera, not spheremap.
	// Alpha-cutout: enabled for the whole bracket; DepthPrepass.hlsl clips
	// texels with alpha < 0.5 so telewires/fences/foliage do NOT write solid
	// depth (quarter-res SSAO blocky grey halo around power lines). Opaque
	// textures (alpha==255) pass the clip harmlessly.
	if(!fallbackSelected && buildingPBRVS && !gRenderingSpheremap
	   && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera){
		void *depthPS = QuarterDepth_GetPS();
		QuarterDepth_SetAlphaClip(1, 0.5f); // latch BEFORE Begin (Begin saves sampler0 + uploads c223)
		if(depthPS && QuarterDepth_Begin()){
			buildingPipe_bindVS(buildingPBRVS, "pbrbld_vs_depthprepass");
			buildingPipe_bindPS(depthPS, "depthprepass_ps");
			RxD3D9InstanceData *di = (RxD3D9InstanceData *)(resEntryHeader + 1);
			int dpMeshes = 0;
			for(int n = resEntryHeader->numMeshes; n--; di++){
				if(!di->material) continue;
				// Skip meshes the main loop would skip (no sampleable stage0)
				// to avoid false occlusion depth for undrawn geometry.
				IDirect3DTexture9 *d3dEff = NULL;
				RwTexture *eff = bldEffectiveTexture(di->material->texture, &d3dEff);
				if(eff == NULL) continue;
				// Bind diffuse so DepthPrepass.hlsl can sample s0 alpha for clip.
				RwD3D9SetTexture(eff, 0);
				D3D9Render(resEntryHeader, di);
				dpMeshes++;
			}
			QuarterDepth_End();
			// Restore VS/PS expected by the main mesh loop (pre-loop bound them).
			buildingPipe_bindVS(buildingPBRVS, "pbrbld_vs");
			buildingPipe_bindPS(boundPBRPS ? boundPBRPS : buildingPBRPS, "pbrbld_ps_after_depthprepass");
			if(dbglog_throttle("DepthBatchBld"))
				dbglog("[DepthBatch] bld atomic prepass: meshes=%d drawn=%d (batched)", (int)resEntryHeader->numMeshes, dpMeshes);
		}else{
			// Begin failed (config off / device state / no PS): ensure no
			// half-bracket lingers (End is idempotent).
			QuarterDepth_End();
		}
		// Reset the alpha-clip latch so later brackets (vehicle prepass /
		// next atomic) default to the solid depth-only path.
		QuarterDepth_SetAlphaClip(0, 0.5f);
	}

	const bool bldDiagHot = bldDiagHotCached();
	for(int numMeshes = resEntryHeader->numMeshes; numMeshes--; instancedData++){
		RpMaterial *material = instancedData->material;
		if(!material){
			if(bldOneShot("BldNoMat_pbr"))
				dbglog("[BUILDING] pbr: mesh has NULL material -> skipped");
			continue;
		}
		// Per-mesh dedupe baseline: the [BldBlack] receipt reports the skips
		// this mesh accumulated (the counters themselves are cumulative).
		const unsigned bldSkipBind0 = s_bldDedupBindSkips;
		const unsigned bldSkipConst0 = s_bldDedupConstSkips;
		const unsigned bldSkipTex0 = s_bldDedupTexSkips;
		float colorScale = 1.0f;
		if(material->texture)
			colorScale = config->ps2ModulateBuilding ? 255.0f/128.0f : 1.0f;
		// Q27: re-assert the s3 (IBL) sampler tuple before each PBR material
		// bind. The callback-level force runs once per callback, but per-mesh
		// raw writers inside the loop can reset s3 to the D3D9 defaults
		// (class-g-chroma-noise-analysis §5 R5: was mip=0 addr=1/1). Same
		// read-first/write-diff guard as bldSamplerGuardStage0Mip; bounded
		// receipt (distinct pre-state space).
		if(iblBound)
			bldSamplerGuardS3("pbr_mesh", NULL);
		// Resolves the white fallback and reports whether stage 0 ended on a
		// sampleable texture; the draws below are skipped when it did not
		// (never draw against an unknown s0).
		const bool stage0Ok = bldSetTexture(material->texture, 0, &env.matS0Entry);
		if(!stage0Ok)
			bldLogStage0Skip("pbr", material);
		// D4/D5 probe: silent unless stage 0 is unbound/mismatched (see
		// bldProbeStage0). Runs before the tag branch so tag meshes - which
		// draw with the PBR shaders still bound - are covered too.
		if(bldDiagHot)
			bldProbeStage0("pbr_mesh", atomic, material);
		{
			float colorScaleP[4] = { colorScale, 0.0f, 0.0f, 0.0f };
			bldSetPSConst(0, colorScaleP, 1);
			bldSetVSConst(REG_shaderParams, colorScaleP, 1);
		}

		// UV transform support
		buildingPipe_setUVTransform(material, &ident);

		// Vertex alpha handling
		bool hasAlpha;
		hasAlpha = buildingPipe_meshHasAlpha(instancedData, vertexAlphaIsAlpha);
		// ---- texture-alpha classifier (W1 texAlpha backport) --------------
		// Same heuristic as the vehicle body path (vehiclePipe.cpp
		// vehClassifyTextureAlpha + its blend decision in
		// CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR): a texture
		// whose alpha channel is unused must neither blend a solid wall away
		// nor alpha-test it away. OPAQUE -> blend off and the alpha test is
		// bypassed for this draw (alpha behaves as 1), CUTOUT -> blend off
		// but the texture alpha still drives the test, FADED -> blend on
		// with the texture alpha. UNKNOWN (classifier off / unsupported
		// format / lock failure) keeps the legacy decision untouched.
		// UN6 M4: the classifier body is bldMeshTACClassify, entered through
		// the pbr row's BLD_CAP_TAC (plain runtime cap branch, no #if).
		// legacyFaithful (B6): skip the per-mesh texture-alpha classification.
		int texAlphaClass = TAC_UNKNOWN;
		if(bldVariantCap(BLD_CAP_TAC) && !bldLegacyFaithful())
			texAlphaClass = bldMeshTACClassify(material, instancedData->vertexAlpha != 0,
			                                   vertexAlphaIsAlpha, &hasAlpha);
		// [DrawSort] blend component: skip the L1 + L2/L3 writes when the
		// preceding mesh already left this exact value on the device (see
		// the bucket block at the top of the file).
		if(!bldDrawSortBlendHit(hasAlpha ? 1 : 0))
			buildingPipe_setVertexAlpha(hasAlpha);

		// legacyFaithful (B10): skip the ambient constant upload.
		if(!bldLegacyFaithful())
			bldSetVSConst(REG_ambient, &bldAmb, 1);

		// Material color and surface properties
		// legacyFaithful (B7): skip the matCol/surfProps shader uploads.
		if((flags & rpGEOMETRYLIGHT) && !bldLegacyFaithful()){
			pipeUploadMatCol(flags, material, REG_matCol);
			// c20 layout for buildingPBRVS: x=ambient scale, y=dynamic-light
			// scale, z=prelight scale. Shared helper (same by-name float4 build
			// and diffuse==0 prelight fallback as the PS2/Xbox/Sphere cbs) - a
			// raw RwSurfaceProperties{3 floats} upload would read 4 bytes past
			// the struct.
			//
			// SA assets commonly ship diffuse=0 (lighting baked into vertex
			// colours; ps2BuildingVS never uses surfDiff) → surfDiff=0 zeroes
			// the prelight term → black silhouette trees/palms/decals. The old
			// blanket fallback (diffuse → 1.0) boosted the prelight AND the
			// 7-direct-light sum to full, stacking live sun ON TOP of the
			// baked prelight lighting → ~2x energy → white blown-out
			// roads/terrain. The helper boosts the PRELIGHT scale only and
			// keeps the dynamic-light scale at the material's original diffuse
			// (~0 for baked-lighting assets) → prelight + ambient, no double
			// sun. Materials with a real diffuse value are a complete no-op.
			buildingPipe_uploadSurfProps(material, REG_surfProps);
		}else if(!bldLegacyFaithful()){
			static float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			static float surfW[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
			RwD3D9SetVertexShaderConstant(REG_matCol, white, 1);
			bldSetVSConst(REG_surfProps, surfW, 1);
		}

		// ---- ENVIRONMENT REFLECTION (ported from the IV / PS2 / Xbox cbs) ----
		// The PS2 and Xbox cbs both branch on the envmap material flag and
		// run an additive Envcolor = 192/128 * shininess pass; the GTA IV path
		// inherits that branch (it is the PS2 cb with an IV shader swap), so
		// IV/PS2/Xbox all reflect and the PBR cb — which had NO branch here —
		// rendered those materials flat. Bind the material env map on s1 and
		// hand the shader the exact Envcolor weight those paths use.
		// Non-env materials still get a DEFINED s1 sample (the IV callback's
		// own trick — GTAIVBuilding binds the diffuse on s1 — so a
		// speculatively-hoisted tex2D can never read an unbound stage; the
		// shader additionally rejects empty samples). s1 is released by
		// buildingPipe_cleanup() on cb exit.
		// Env VS constants for the xbox fallback (see fallbackSelected):
		// xboxBuildingVS/WindVS read c36 as fxParams and c37 as envXform.
		// Same values the PS2 and Xbox cbs upload;
		// a material without a usable env map gets the neutral set (zero
		// env brightness like vehiclePipe.cpp:1276, identity UV scale).
		float envShine = 0.0f, envScaleX = 1.0f, envScaleY = 1.0f;
		float envWeight = 0.0f;
		// [BldBisect] variant 2: bldEnvReflect treated as 0 for this run (the
		// env tint is skipped at all three decision points below). Local
		// override only - config is never touched.
		// legacyFaithful (B4): skip the PBR c47 env-reflection term.
		const int bldEnvReflectEff = (bisectVariant == 2 || bldLegacyFaithful()) ? 0 : config->bldEnvReflect;
		if(bldEnvReflectEff && (*(int*)&material->surfaceProps.specular & 1)){
			CustomEnvMapPipeMaterialData *envMat =
				*RWPLUGINOFFSET(CustomEnvMapPipeMaterialData*, material,
				                CCustomCarEnvMapPipeline__ms_envMapPluginOffset);
			// NULL-guard + REAL-texture guard: the PS2/Xbox cbs dereference this
			// unchecked — an envmap-flagged material whose plugin was never
			// allocated, or whose texture slot holds a raster-less entry (an
			// uninitialised plugin slot), must NOT be bound and sampled. A
			// garbage s1 texel added at Envcolor weight renders the mesh flat.
			// Require a real texture WITH a valid raster; otherwise fall through
			// to the non-env path below (envWeight stays 0 -> no env sample).
			if(envMat && envMat->texture && envMat->texture->raster){
				// RASTER-CLASSIFICATION GUARD (wavy floor, defence-in-depth):
				// s1 must ONLY ever hold a STATIC env texture from the asset
				// (rwRASTERTYPENORMAL / rwRASTERTYPETEXTURE rasters). A
				// CAMERATEXTURE/ZBUFFER/CAMERA raster here is a render-target
				// (envFB sphere-capture, Coronas reflection RT, pipe-chain pack
				// buffer — anything the envmap/water lanes swap through the
				// plugin slot): sampling it binds ANIMATED screen-space content
				// into the building reflection → the floor "waves like water".
				// Never bind an RT-class raster on s1; fall through to the
				// non-env path (envWeight stays 0, s1 gets the diffuse).
				RwUInt32 envRasType = envMat->texture->raster->cType & rwRASTERTYPEMASK;
				if(envRasType == rwRASTERTYPENORMAL || envRasType == rwRASTERTYPETEXTURE){
				bldSetTexture(envMat->texture, 1);
				// Envcolor weight. PS2/Xbox add `192/128*shininess` (=1.5*) to a
				// FLAT `prelight*surfDiff + ambient*surfAmb` pass (ps2BuildingFxVS:31)
				// where the additive IS the only bright term. The PBR base is
				// ALREADY fully lit (ambient + prelight + live sun + GGX specular
				// + IBL), so the same full additive double-counts the reflection
				// energy and saturates env-mapped materials to white — the "all
				// buildings blank/white" regression. Keep the PS2 formula shape
				// (scaled by shininess) but cap it to a Fresnel-average broad-
				// reflection level that sits on the lit base without pushing it
				// to 1.0: low-shininess materials keep near-PS2 strength, only
				// the high-shininess ones that drove `base + 0.75*envSample > 1`
				// are reined in. The sharp reflection already lives in the base's
				// GGX specular; this term is only the broad env wash.
				envShine = envMat->GetShininess();	// 0..1 (shininess/255)
				envScaleX = envMat->GetScaleX();
				envScaleY = envMat->GetScaleY();
				envWeight = 1.5f * envShine;	// PS2/Xbox Envcolor scale (192/128 == 1.5)
				if(envWeight > 0.20f) envWeight = 0.20f;
				} // end raster-classification guard
			}
		}
		if(envWeight <= 0.0f)
			bldSetTexture(material->texture, 1);
		// Sky term only for materials WITHOUT their own env map, and only when
		// s3 really holds the IBL capture (the PS's validity gate is the second
		// line of defence against a dead sample).
		float skyRefl = (bldEnvReflectEff && envWeight <= 0.0f && iblBound)
		                ? config->bldSkyReflect : 0.0f;
		float bldEnvP[4] = { bldEnvReflectEff ? 1.0f : 0.0f, envWeight, skyRefl, 0.0f };
		// legacyFaithful (B4): skip the PBR c47 env upload.
		if(!bldLegacyFaithful())
			bldSetPSConst(47, bldEnvP, 1);

		// Fallback VS c36/c37: buildingPBRVS takes the EYE at c36 and never
		// reads c37; xboxBuildingVS/WindVS take fxParams at c36 and envXform
		// at c37 (see fallbackSelected above). One upload block, values from
		// this mesh's env data (neutral when absent).
		if(fallbackSelected){
			float fxParams[4] = { envShine, 1.0f, 0.0f, 0.0f };	// x=shininess, y=lightmult
			float envXform[4] = { 0.0f, 0.0f, envScaleX, envScaleY };	// z/w = env UV scale
			bldSetVSConst(REG_fxParams, fxParams, 1);
			bldSetVSConst(REG_envXform, envXform, 1);
		}

		// PBR material params (c22/c23). pipeUploadPBR stays the ONLY
		// writer; an identical block (same BRDF for the whole run of meshes
		// of one surface type) is skipped - nothing else in this callback
		// writes c22/c23 (classify touches c0/c1 only).
		int surfaceType = GetSurfaceTypeFromMaterial(material);
		const BRDFMaterial *brdf = GetBRDF(surfaceType);
		// legacyFaithful (B17): skip the c22/c23 PBR upload.
		if(!bldLegacyFaithful()){
			float pbrV[7] = { brdf->glossiness, brdf->specular, brdf->clearcoat,
			                  brdf->subsurface, brdf->specularTintR,
			                  brdf->specularTintG, brdf->specularTintB };
			if(s_bldLastPBRValid && memcmp(s_bldLastPBR, pbrV, sizeof(pbrV)) == 0){
				s_bldDedupConstSkips += 2;	// c22 + c23 elided
			}else{
				pipeUploadPBR(brdf->glossiness, brdf->specular, brdf->clearcoat, brdf->subsurface,
				              brdf->specularTintR, brdf->specularTintG, brdf->specularTintB);
				memcpy(s_bldLastPBR, pbrV, sizeof(pbrV));
				s_bldLastPBRValid = true;
			}
		}

		// Tag rendering support
		// legacyFaithful (B13): skip our tag branch.
		if(material->pipeline == (RxPipeline*)TagRenderCB && !bldLegacyFaithful()){
			TagRenderCB(atomic, resEntryHeader, instancedData);
			// TagRenderCB draws through the game's own pipeline, which
			// binds textures directly: nothing in the dedupe cache is
			// authoritative after it.
			bldInvalidateTextures();
			bldDrawSortReset();
			continue;
		}

		// Dual-pass parity with PS2/Xbox (dualPassBuilding=1 in skygfx.ini):
		// hasAlpha+zwrite road decals need the zwriteThreshold cutout pair —
		// plain D3D9Render was the only building pipe without it, so PBR
		// alone showed black alpha-blend artifacts on road sublayers.
		// texinfo: per-texture dualPass opt-outs (dualPass=0) and
		// zwriteThreshold from texdb.txt — both PS2 and Xbox
		// already pass it; NULL-safe (falls back to faketexinfo, dualPass=1).
		TexInfo *texinfo = RwTextureGetTexDBInfo(material->texture);
		bldTexDbMissReceipt("pbr", atomic, material, texinfo);
		// Fallback pair: the Xbox PS family reads exactly what
		// xboxBuildingVS/WindVS writes (TEXCOORD0/1 + COLOR0/1), so it is the
		// only pixel shader that can be drawn with the fallback VS. Same
		// selector the Xbox callback uses; envWeight>0 means the env texture
		// really sits on s1 (the env branch above binds it there).
		void *meshPS = boundPBRPS;
		if(fallbackSelected){
			// The fallback PS family is the Xbox row's for this selection
			// only (BLD_CAP_PS_ENV); the PBR body caps resume immediately
			// after it so every later cap-gated block keeps its old path.
			bldSetActiveVariant(BLD_V_XBOX);
			meshPS = buildingPipe_bindPS(buildingPipe_selectPS(texinfo, envWeight > 0.0f),
			                             "pbrbld_fallback_ps");
			bldSetActiveVariant(BLD_V_PBR);
		}else if(!TreeAlpha_ActiveMaterial(atomic, material)){
			// Terrain splat: ONLY on the buildingPBRVS path (see the helper),
			// and never under the TreeAlpha PS - that PS owns c1 and the
			// splat would leave a stale c1 in the dedupe cache behind it.
			// Per-material TreeAlpha gate: a FADED leaf mesh inside a mixed
			// atomic takes the soft-cutout PS instead of the grass detail
			// multiply.
			// legacyFaithful (B19): skip terrain splat PS.
			// Pass atomic+material so foliage/veg/bark/cards are rejected
			// (name/surface/TreeAlpha/tree-atomic guards inside the helper).
			void *splatPS = bldLegacyFaithful() ? NULL : buildingPipe_terrainSplatPS(texinfo, material->texture, atomic, material);
			if(splatPS)
				meshPS = buildingPipe_bindPS(splatPS, "pbrbld_terrain_ps");
			else if(boundPBRPS){
				// A previous mesh of this atomic may have bound the splat PS
				// (per-texture detail). Without this rebind the device kept
				// the splat shader while meshPS claimed the PBR PS: the draw
				// ran with the wrong pixel shader. Dedupe makes the repeated
				// PBR bind a no-op on runs of non-splat meshes.
				meshPS = buildingPipe_bindPS(boundPBRPS, "pbrbld_ps");
			}
		}
		// Tree alpha (W7-5a): same per-mesh rebind as the PS2/GTAIV cb.
		// treePS stays in scope for the alpha-classifier below: when the tree
		// PS is bound, the c1 clip it was uploaded with is the cutout
		// authority and the classifier must not overwrite the ref under it.
		// UN6 M4: the bind body is bldMeshTreeBind, entered through the pbr
		// row's BLD_CAP_TREE_PS (plain runtime cap branch, no #if).
		void *treePS = NULL;
		if(bldVariantCap(BLD_CAP_TREE_PS))
			treePS = bldMeshTreeBind(atomic, material, &meshPS, ambientPS);
		// ---- RESIDUAL YELLOW (part 2): day-only vertex-light cap, ALL meshes --
		// Re-assert VS c20 after the per-mesh surfProps upload: scale the
		// additive ambient/light terms down with the DN day weight so the
		// grayscale day prelight keeps shading the albedo instead of clipping
		// to white (see bldDnBalanceClamped comment).
		// ALL-MESH coverage (root cause B, upstream-rootcause-veflect-yellow
		// §4.2): the old gate (TreeWind_IsTreeAtomic || treePS) was a model-flag
		// whitelist - it missed exactly the meshes that flashed lime (lamppost,
		// trafficlight_64, telegraph/traffic poles, LOD + modded palms, whose
		// flags are not TREE/PALM) and wrongly dimmed NON-foliage atomics
		// (alleydoor9b, Bow_Loadingbay_Door, cunte_roadwideside...). One law for
		// every building-pipe mesh now; the VS headroom blend
		// (buildingPBRVS.hlsl) is the ground guarantee, this cap keeps the
		// additive terms small so the receipt floor stays under 1.0 at day.
		// Skipped at full night (balance==1) -> the normal surfaceProps upload
		// stays untouched, byte-identical; legacyFaithful is also skipped.
		// bldDayAmbScale = the ambient multiplier this cap actually applied to
		// c20.x (1.0 when the cap did not fire): the [BldBlack]/[DoorWall]
		// VS-colour-floor receipts below read it so vsLum mirrors the c20 the
		// draw really used instead of the raw material prop.
		float bldDayAmbScale = 1.0f;
		if(!bldLegacyFaithful()){
			const float fb = bldDnBalanceClamped();
			if(fb < 1.0f){
				const float dayW = 1.0f - fb;			// 1 = full day, 0 = night
				// Vanilla-equivalent defaults (0.0/0.0): the material terms are
				// passed through untouched, so the day frame matches vanilla's
				// saturate(prelight + ambient*surfAmb + lights) up to the VS
				// headroom blend's < 1.0 bound. See kBldDayCapAmbCut above.
				const float ambScale   = 1.0f - kBldDayCapAmbCut   * dayW;	// 1.0 (vanilla)
				const float lightScale = 1.0f - kBldDayCapLightCut * dayW;	// 1.0 (vanilla)
				const bool lit = (flags & rpGEOMETRYLIGHT) != 0;
				const float baseA = lit ? material->surfaceProps.ambient : 1.0f;
				const float baseD = lit ? material->surfaceProps.diffuse : 1.0f;
				const float baseZ = lit
					? ((material->surfaceProps.diffuse < 1e-4f) ? 1.0f
					   : material->surfaceProps.diffuse)
					: 1.0f;
				float fv[4] = { baseA * ambScale, baseD * lightScale, baseZ, 0.0f };
				bldSetVSConst(REG_surfProps, fv, 1);
				bldDayAmbScale = ambScale;	// effective c20.x / baseA
				if(dbglog_throttle("BldPrelight"))
					dbglog("[BldPrelight] foliageDim tex='%s' atomic=%p "
					       "balance=%.3f dayW=%.3f ambScale=%.3f lightScale=%.3f "
					       "c20=(%.3f,%.3f,%.3f)",
					       (material->texture && material->texture->name)
					           ? material->texture->name : "",
					       (void*)atomic, fb, dayW, ambScale, lightScale,
					       fv[0], fv[1], fv[2]);
			}
			// [ShadeParity] throttled ambient-ratio + direct-pin proof
			// (docs/reports/shadow-shading-parity.md H1/H3/H4). One line per
			// 2 s window while a building mesh is drawn:
			//   ambCut/lightCut  the pinned day-cap cuts (0.0 = vanilla)
			//   ambScale/lightScale  the ratios this draw actually uploaded
			//   amb              the PS/VS ambient base (buildingAmbient)
			//   van              the frame-frozen GAME ambient (vanilla ref)
			//   ratio            amb / van: 1.000 = vanilla-equivalent ambient
			//   pin              Lights_DirPinMode(): 0 none, 1 cutscene, 2 gameplay
			//                    (pDirect = 0.5 x DirectionalLightColourForFrame,
			//                     the vanilla map-object class, light-fmult-pin)
			if(dbglog_throttle("ShadeParity")){
				extern int Lights_DirPinMode(void);
				extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
				const RwRGBAReal van = PipelineAmbientFrozenGameAmbient();
				const float ambL = buildingAmbient.red * 0.2126f
				                 + buildingAmbient.green * 0.7152f
				                 + buildingAmbient.blue * 0.0722f;
				const float vanL = van.red * 0.2126f + van.green * 0.7152f
				                 + van.blue * 0.0722f;
				const float ambCut = kBldDayCapAmbCut, lightCut = kBldDayCapLightCut;
				float ambScale = 1.0f, lightScale = 1.0f;
				const float fb2 = bldDnBalanceClamped();
				if(fb2 < 1.0f){
					const float dayW2 = 1.0f - fb2;
					ambScale   = 1.0f - ambCut * dayW2;
					lightScale = 1.0f - lightCut * dayW2;
				}
				dbglog("[ShadeParity] ambCut=%.2f lightCut=%.2f dayW=%.3f "
				       "ambScale=%.3f lightScale=%.3f amb=(%.3f,%.3f,%.3f) "
				       "van=(%.3f,%.3f,%.3f) ratio=%.3f pin=%d",
				       ambCut, lightCut, 1.0f - fb2, ambScale, lightScale,
				       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
				       van.red, van.green, van.blue,
				       (vanL > 1e-6f) ? (ambL / vanL) : 0.0f,
				       Lights_DirPinMode());
			}
		}
		// [BldPbrTex] bounded per-distinct-texture receipt (class G probe):
		// names the PBR texture, its format/TAC class/detail and the PS the
		// draw really runs with (placed after every PS selection). Diagnostic
		// only, cap 32 distinct names. Skipped when diag not hot (perf #8).
		if(bldDiagHot){
			bldPbrTexReceipt(material->texture, material->color.alpha,
			                 hasAlpha ? 1 : 0, texAlphaClass, texinfo,
			                 config ? (config->detailMaps ? 1 : 0) : 0,
			                 bldPbrProbePSName(meshPS));
			// [BldPbrTex] shared tuple receipt (Q25): name, D3D fmt/WxH/levels,
			// bound PS, TAC class, alpha-test decision and s1 owner, bounded per
			// distinct tuple (cap 64 + 1/5 s overflow). Memoised tex desc: no
			// per-draw GetLevelDesc.
			{
				int ptxFmt = 0, ptxW = 0, ptxH = 0, ptxLevels = 0;
				bldTexDesc(material->texture, &ptxFmt, &ptxW, &ptxH, &ptxLevels);
				const char *ptxS1 = (envWeight > 0.0f) ? "env"
				                  : (iblBound ? "sky/diffuse" : "diffuse");
				const char *ptxAlphaDec = treePS ? "treePS"
				    : (bldLegacyFaithful() ? "legacy"
				       : (texAlphaClass == TAC_OPAQUE ? "opaque"
				          : (texAlphaClass == TAC_CUTOUT ? "cutout"
				             : (texAlphaClass == TAC_FADED ? "faded" : "keep"))));
				bldLogPbrTex(material->texture ? material->texture->name : NULL,
				             ptxFmt, ptxW, ptxH, ptxLevels,
				             bldPbrProbePSName(meshPS), texAlphaClass,
				             ptxAlphaDec, ptxS1);
			}
		}
		// [DrawSort] full vector for this mesh (PS + stage-0 identity +
		// blend), counted for the receipt - see the bucket block at the top
		// of the file. Placed after every PS selection so the key holds the
		// PS the draw really runs with.
		if(bldDiagHot)
			bldDrawSortRecord(meshPS, hasAlpha ? 1 : 0);
		// Vegetation probe - WIND is one foliage marker (see helper); PALM /
		// TREE atomics (model flags 0x1800, TreeWind_IsTreeAtomic) also take
		// the tree path (TreeAlpha_ApplyAlphaRef) without having the WIND
		// defined-shader bit, so the old WIND-only test left [Tree] at 0 lines
		// in the 04:34 run even though palms were drawn. Cover both.
		if(definedVertexShader == DefinedVertexShader::WIND || TreeWind_IsTreeAtomic(atomic))
			buildingPipe_logTreeState("pbr", atomic, material, hasAlpha ? 1 : 0,
			                          instancedData->vertexAlpha ? 1 : 0, (void*)meshPS,
			                          texAlphaClass, ambientPS);
		// Wire/cable/NO_ZBUFFER_WRITE probe at the actual draw (throttled,
		// read-only): texture + bound PS + every alpha/blend/zwrite/cull
		// layer, filtered to the IDE-flagged class in the helper.
		buildingPipe_logEntityState("pbr_mesh", atomic, material, meshPS,
		                            hasAlpha ? 1 : 0, instancedData->vertexAlpha ? 1 : 0);
		// [BldBlack] receipt (replaces the old [BldAmb] line): ONE throttled
		// line per window when this mesh can only draw black (see
		// bldReceiptWhy) or when it is ambient/light starved, right before
		// the draw. It carries every field the screenshot dissections needed
		// to separate the suspects in one run:
		//   why                   - which black test fired (mat/amb/notex/
		//                           starved: no surfAmb AND no light scale/
		//                           vs: the bounded vertex-colour floor is ~0),
		//   tex/matCol/surfA/surfD - the black factors the shader receives
		//                           (effective matCol/surf props, not the raw
		//                           material: see below),
		//   c24                   - what the PS ambient base actually got,
		//   rawAmb/floored        - the chain BEFORE the floor and whether
		//                           bldFloorAmbient changed it (a floored=1
		//                           line is an ambient collapse),
		//   vsLum/n/dn            - the VS colour floor from bldVSColorFloor:
		//                           a vsLum max of ~0 proves the interpolated
		//                           IN.color is black whatever the texture,
		//                           c24 or ambient say; dn are the day/night
		//                           weights it was computed with,
		//   tac                   - texture alpha class (OPAQUE/CUTOUT/FADED/
		//                           UNKNOWN) that drove the alpha-test policy,
		//   vs/ps/ibl/env         - the bound shaders, IBL availability and
		//                           the c47 env block ({enable, matEnv, sky}),
		//   geom/r                - vertex/triangle count and the object-space
		//                           bounding radius: a giant mass from a
		//                           4-vertex slab quad looks nothing like a
		//                           real building mesh,
		//   dedupe                - bind/const/tex skips accumulated by THIS
		//                           mesh (a large tex count = the dedupe
		//                           decided most of its binds),
		//   ps/hasAlpha/blend/zw  - the draw state (blend and zwrite read
		//                           from the device, the authority).
		// The material fields the shader REALLY receives: pipeUploadMatCol is
		// gated on rpGEOMETRYMODULATEMATERIALCOLOR (NOT rpGEOMETRYLIGHT - the
		// old receipt keyed both on rpGEOMETRYLIGHT, so it could report a black
		// matCol that was never uploaded and miss one that was), and the
		// surf-props branch above is gated on rpGEOMETRYLIGHT.
		const bool bldSurfFromMat = (flags & rpGEOMETRYLIGHT) != 0;
		const bool bldColFromMat = bldSurfFromMat &&
		                           (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0;
		const RwRGBA bldEffCol = bldColFromMat ? material->color : RwRGBA{ 255, 255, 255, 255 };
		// Effective c20.x the VS really receives: the all-mesh day cap above
		// re-uploads baseA*ambScale, so the [BldBlack]/[DoorWall] VS-colour
		// floors must mirror the scaled value (vsLum then reports the day
		// headroom truthfully: max < 1.0000 on poles/lampposts). When the cap
		// did not fire (night balance==1, legacyFaithful) bldDayAmbScale is
		// 1.0 and this stays byte-identical to the raw material prop.
		const float bldEffAmb = (bldSurfFromMat ? material->surfaceProps.ambient : 1.0f)
		                        * bldDayAmbScale;
		const float bldEffDiff = bldSurfFromMat ? material->surfaceProps.diffuse : 1.0f;
		// Cheap, scan-free suspects: a material-side black factor or no ambient
		// scale AND no dynamic-light scale (the whole VS colour then rides on
		// the prelight term).
		const bool bldBlackCheap = bldBlackReason(buildingAmbient, material, bldEffCol) != NULL ||
		                           (bldEffAmb <= 1e-4f && bldEffDiff <= 1e-4f);
		// Bounded unconditional probe (first BLD_RECEIPT_DRAWS mesh draws of the
		// session, no throttle): the verdict below is SILENT for a black mass
		// whose texture is sampleable, whose material colour is white and whose
		// ambient is healthy - exactly the NB2 run, which emitted ZERO
		// [BldBlack] lines while the black masses were visible. Logging the
		// first draws regardless of the verdict separates "the conditions never
		// match" from "the PBR callback never runs", and prints the fields a
		// black-mass draw actually carries.
		const bool bldReceiptProbe = s_bldReceiptDraws < BLD_RECEIPT_DRAWS;
		if(bldReceiptProbe)
			s_bldReceiptDraws++;
		bool bldReceiptLog = bldReceiptProbe;
		// The throttle is only consulted for verdict lines: a probe line must
		// never spend the 2 s window (otherwise the first 32 draws - all inside
		// one frame - would leave the verdict silent for the rest of the run).
		if(!bldReceiptLog && bldBlackCheap)
			bldReceiptLog = dbglog_throttle("BldBlack");
		BldVSColor vc = {};
		// The VS colour floor is part of the VERDICT now, not only the probe
		// label: a black interpolated colour (prelight ~0, ambient*surfAmb ~0)
		// draws black with a sampleable texture, a white matCol and a healthy
		// ambient - the old verdict never reported it. Bounded: the cheap
		// lower-bound pre-filter (bldVSFloorNeeded) skips the 64-vertex scan
		// whenever the ambient term alone already lights the mesh, and the scan
		// is throttled.
		if(!bldReceiptLog && bldVSFloorNeeded(bldAmb, bldEffAmb, bldEffCol)
		   && dbglog_throttle("BldBlackVS")){
			vc = bldVSColorFloor(atomic, bldAmb, bldEffAmb, bldEffDiff, bldEffCol);
			bldReceiptLog = vc.sampled > 0 && vc.maxLum < 1e-3f;
		}
		if(bldReceiptLog){
			if(vc.sampled == 0)
				vc = bldVSColorFloor(atomic, bldAmb, bldEffAmb, bldEffDiff, bldEffCol);
			const char *bldBlackWhy = bldReceiptWhy(buildingAmbient, material, bldEffCol,
			                                       bldEffAmb, bldEffDiff, vc);
			RwUInt32 rwZ = 0;
			RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &rwZ);
			DWORD devZ = 0, devBlend = 0, devSrc = 0, devDst = 0;
			if(d3d9device){
				d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &devZ);
				d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
				d3d9device->GetRenderState(D3DRS_SRCBLEND, &devSrc);
				d3d9device->GetRenderState(D3DRS_DESTBLEND, &devDst);
			}
			RpGeometry *geo = atomic->geometry;
			const int geomV = geo ? (int)geo->numVertices : 0;
			const int geomT = geo ? (int)geo->numTriangles : 0;
			// Object-space bounding radius: a giant mass from a 4-vertex slab
			// quad or a huge LOD shell looks nothing like a street building.
			const float geomR = atomic->boundingSphere.radius;
			// Which black is it? bldReceiptWhy folds in the VS colour floor
			// and the starved pair; when no test fired, why= carries the
			// provable verdict instead of the old literal "probe".
			// Stage 0 as the draw really gets it (same rule as the legacy
			// receipt, see there): the raw material texture reported
			// tex='(none)' ras=0 for draws that correctly bound the white
			// fallback. Effective texture = what bldSetTexture bound.
			IDirect3DTexture9 *effD3d = NULL;
			RwTexture *effTex = bldEffectiveTexture(material->texture, &effD3d);
			// Real classification (row 41): no readback, no device work - the
			// bounded taxonomy on the values this line already prints.
			const int bldVerdict = bldBlackVerdict(bldAmb, material, bldEffCol,
			                                       bldEffAmb, bldEffDiff, texAlphaClass,
			                                       effTex, effD3d != NULL, vc);
			const char *bldWhyTag = bldBlackWhy ? bldBlackWhy : bldBlackVerdictName(bldVerdict);
			bldBlackSumCount("pbr", bldVerdict);
			dbglog("[BldBlack] pipe=pbr why=%s probe=%d verdict=%s tex='%s' ras=%p d3d=%p matCol=%u,%u,%u,%u surfA=%.3f surfD=%.3f "
			       "c24=(%.4f,%.4f,%.4f) rawAmb=(%.4f,%.4f,%.4f) tcAmb=(%.3f,%.3f,%.3f) floored=%d "
			       "vsLum=%.4f..%.4f n=%d dn=(%.2f,%.2f) tac=%d "
			       "vs=%p ps=%p ibl=%d env=(%.2f,%.3f,%.3f) geom=%d/%d r=%.1f "
			       "dedupe(bind=%u const=%u tex=%u) hasAlpha=%d "
			       "zw(rw=%u dev=%u) blend(dev=%u src=%u dst=%u) atomic=%p",
			       bldWhyTag, bldReceiptProbe ? 1 : 0,
			       bldBlackVerdictName(bldVerdict),
			       (effTex && effTex->name[0]) ? effTex->name : (effTex ? "(white)" : "(none)"),
			       (void*)(effTex ? effTex->raster : NULL),
			       (void*)effD3d,
			       (unsigned)bldEffCol.red, (unsigned)bldEffCol.green,
			       (unsigned)bldEffCol.blue, (unsigned)bldEffCol.alpha,
			       bldEffAmb, bldEffDiff,
			       bldAmb.red, bldAmb.green, bldAmb.blue,
			       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
			       // Pre-guard timecycle source: GetTimecycleAmbient's ZeroGuard/
			       // BaseFloor/VanillaGuard can lift the chain above the 0.01 the
			       // "amb" verdict tests, so the receipt must show the source too
			       // (a collapsed tcAmb with healthy rawAmb = the guards hid it).
			       (float)CTimeCycle_GetAmbientRed(),
			       (float)CTimeCycle_GetAmbientGreen(),
			       (float)CTimeCycle_GetAmbientBlue(),
			       bldAmbFloored ? 1 : 0,
			       vc.minLum, vc.maxLum, vc.sampled, vc.dayW, vc.nightW, texAlphaClass,
			       s_bldDedup.vs, (void*)meshPS, iblBound ? 1 : 0,
			       bldEnvP[0], bldEnvP[1], bldEnvP[2],
			       geomV, geomT, geomR,
			       s_bldDedupBindSkips - bldSkipBind0,
			       s_bldDedupConstSkips - bldSkipConst0,
			       s_bldDedupTexSkips - bldSkipTex0,
			       hasAlpha ? 1 : 0,
			       (unsigned)rwZ, (unsigned)devZ,
			       (unsigned)devBlend, (unsigned)devSrc, (unsigned)devDst,
			       (void*)atomic);
			bldBlackSumLog();
			// [BldPbrProbe] (see bldPbrProbe): fires at this tuple's first
			// BLACK-CLASS verdict - i.e. right where the line above proved
			// one - and captures the bound pair, s0/s1/s3 and the key
			// constants the bound shaders were really reading.
			bldPbrProbe("pbr", bldVerdict, texAlphaClass,
			            s_bldDedup.vs, meshPS);
		}
		// [DoorWall] bounded interior black-wall receipt (see the helper):
		// same effective inputs the uploads above used, plus the c4/c24
		// ambient pair and the exterior-equivalent of this frame.
		if(bldDiagHot)
			bldDoorWallReceipt(atomic, material, bldEffCol, bldEffAmb, bldEffDiff,
			                   bldAmb, ambientPS, meshPS);
		// Quarter-res depth prepass batched per-atomic before the main mesh
		// loop (plan #2): one Begin/End bracket per atomic, not per mesh.
		if(pbrVsOk && stage0Ok && bldDrawPSOk(meshPS, "pbr")){
			// Alpha-test policy for the classified draw (vehicle twin).
			// TAC_OPAQUE "alpha 1": the reference pays this as the
			// building shader's c48.w alpha override; main_building in this
			// tree has no such register (it always outputs diff.a *
			// IN.color.a), so the same contract is expressed with the alpha
			// test forced ALWAYS for this draw. TAC_CUTOUT is a binary 0/255
			// mask: the test must discard its holes instead of inheriting the
			// caller's state (LESS@128 hides the mesh, ALWAYS loses the holes).
			// FADED/UNKNOWN keep the entry test. Written through all three
			// layers and restored right after the draw.
			// ...but NOT while the TreeAlpha PS is bound: its c1 contract
			// already clips at the profile-scaled ref, and both forced values
			// break that contract (GREATER@0x60 can be stricter than a low
			// profile ref and discards texels the PS keeps; ALWAYS drops the
			// FFP half of the cutout entirely). The tree ref bracket pushed
			// the ref for exactly this draw and restores it at cb exit.
			int savedAlphaRef = 0;
			DWORD savedAlphaTestEnable = TRUE;
			bool alphaTestForced = false;
			// legacyFaithful (B6): skip the per-mesh alpha-test override.
			if(!bldLegacyFaithful() && (texAlphaClass == TAC_OPAQUE || texAlphaClass == TAC_CUTOUT) && !treePS){
				// F2: does the texture's D3D format carry alpha data? Proven
				// from the level desc (memoised); -1 = not provable.
				const int tacAlphaCarrying = bldTexFormatCarriesAlpha(material->texture);
				const char *tacTexName = (material->texture && material->texture->name[0])
					? material->texture->name : "(none)";
				RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedAlphaRef);
				RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &savedAlphaTestEnable);
				alphaTestForced = true;
				if(texAlphaClass == TAC_CUTOUT){
					// GREATER@0x60 is the FALLBACK, not the policy: the
					// material's own test is the cutout authority. The
					// classifier only proves the mask is binary, so any entry
					// test that discards alpha 0 without hiding opaque texels
					// separates the same leaves (see
					// buildingPipe_cutoutEntryTestKeepsMask). The game's ref is
					// tuned to the texture's partial fringe - the 2% the
					// classifier tolerates - and overwriting it with 0x60 is
					// how the receipt's game ref (2) became 96 (48x) and
					// trimmed the canopy to its fully-opaque core. Force only
					// when the entry test cannot be a cutout (ALWAYS keeps the
					// holes, LESS hides the leaves, GREATER@255 keeps nothing,
					// GREATEREQUAL@0 keeps the holes, ...).
					if(buildingPipe_cutoutEntryTestKeepsMask(savedAlphaFunc, (RwUInt32)savedAlphaRef)){
						// Keep the entry func/ref, pushed through all three
						// layers (an L1-only set can no-op while the device
						// holds a previous mesh's value), and only guarantee
						// the test runs - enable is saved above and handed
						// back after the draw.
						const RwUInt32 d3dKeepFunc = pipeAlphaFuncToD3D(savedAlphaFunc);
						RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)savedAlphaFunc);
						RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)savedAlphaRef);
						RwD3D9SetRenderState(D3DRS_ALPHAFUNC, d3dKeepFunc);
						RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)savedAlphaRef);
						RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
						if(d3d9device){
							d3d9device->SetRenderState(D3DRS_ALPHAFUNC, d3dKeepFunc);
							d3d9device->SetRenderState(D3DRS_ALPHAREF, (DWORD)savedAlphaRef);
							d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
						}
					}else{
						RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATER);
						RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)0x60);
						RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
						RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_GREATER);
						RwD3D9SetRenderState(D3DRS_ALPHAREF, 0x60);
						if(d3d9device){
							d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
							d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
							d3d9device->SetRenderState(D3DRS_ALPHAREF, 0x60);
						}
					}
					bldTacReceipt(tacTexName, texAlphaClass, material->color.alpha,
					              tacAlphaCarrying, 0);
				}else{
					// F2 (class G R2): TAC_OPAQUE on an alpha-carrying format
					// (DXT5/A8R8G8B8/...) can mean "alpha unused (~all zero)",
					// and forcing ALWAYS then exposes the hidden RGB. Gate the
					// ALWAYS bypass: only a proven non-alpha format (or an
					// unprovable one, -1) keeps the old default; a proven
					// alpha-carrying format keeps the entry alpha test.
					// Q30: the gate is behind bldTacOpaqueAlphaGuard (1=gate
					// active, default = proven F2 gate; 0=off = bypass
					// unchanged). NULL config treated as 0 (off).
					const bool tacOpaqueGuard = config && config->bldTacOpaqueAlphaGuard != 0;
					const bool forceAlways = !tacOpaqueGuard || (tacAlphaCarrying != 1);
					bldTacReceipt(tacTexName, texAlphaClass, material->color.alpha,
					              tacAlphaCarrying, forceAlways ? 1 : 0);
					if(forceAlways){
						RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
						RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (RwUInt32)D3DCMP_ALWAYS);
						if(d3d9device)
							d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
					}else{
						alphaTestForced = false;	// entry test untouched
					}
				}
			}
			// [BldBisect] variant 4: alpha blend forced ON across the draw
			// (all three layers, the reflection branch's bracket), handed
			// back right after. No-op unless the harness runs that variant.
			bool bisectBlendForced = false;
			RwUInt32 bisectSavedVtxAlpha = 0;
			if(bisectVariant == 4){
				RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &bisectSavedVtxAlpha);
				RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
				RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				if(d3d9device)
					d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				bisectBlendForced = true;
			}
			// [WallDepth] at-draw receipt (bounded, read-only): after the
			// alpha-test policy and the bisect override above, so it reports
			// the exact state the draw runs with.
			if(bldDiagHot)
				bldWallDepthReceipt("pbr", material, hasAlpha ? 1 : 0, meshPS);
			// [BldAlphaProbe] at-draw live-device alpha/blend tuple (after the
			// alpha-test policy block above, so it reports the exact state the
			// draw runs with).
			bldAlphaDrawProbe("pbr", material, hasAlpha ? 1 : 0);
			// legacyFaithful (B12): skip building dual pass.
			D3D9RenderDual(bldLegacyFaithful() ? 0 : config->dualPassBuilding, resEntryHeader, instancedData, texinfo);
			// [BldBisect] post-draw sample of the same pixel [BldPS] reads
			// (bounded: one stall per frame - see bldBisectProbe).
			bldBisectProbe(atomic, transform);
			if(bisectBlendForced){
				RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)bisectSavedVtxAlpha);
				RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, bisectSavedVtxAlpha);
				if(d3d9device)
					d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, bisectSavedVtxAlpha);
			}
			// [BldPS] post-draw readback probe (postfxDumpDebug only, bounded:
			// BLD_PS_READBACK_MAX per session, one stall per frame - see
			// bldPSProbe). px is the pixel the mesh's bounding-sphere centre
			// projects to, AFTER the real draw: black px with healthy inputs =
			// a zeroing multiply inside main_building; non-black px = the
			// blackness happens after the draw (blend/state/later overwrite).
			{
				BldPSProbeArgs pa = {};
				pa.pipe = "pbr";
				pa.atomic = atomic;
				pa.wvp = transform;
				pa.c4 = &bldAmb.red;
				pa.c24 = ambientPS;
				pa.iblBound = iblBound ? 1 : 0;
				pa.dBind = s_bldDedupBindSkips - bldSkipBind0;
				pa.dConst = s_bldDedupConstSkips - bldSkipConst0;
				pa.dTex = s_bldDedupTexSkips - bldSkipTex0;
				pa.ps = meshPS;
				if(bldDiagHot)
					bldPSProbe(pa);
			}
			if(alphaTestForced){
				// rw->D3D conversion once for the L2 and L3 writes (the
				// reflection branch above uses the same pattern).
				const RwUInt32 d3dSavedFunc = pipeAlphaFuncToD3D(savedAlphaFunc);
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)savedAlphaFunc);
				RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)savedAlphaRef);
				RwD3D9SetRenderState(D3DRS_ALPHAFUNC, d3dSavedFunc);
				RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)savedAlphaRef);
				RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, savedAlphaTestEnable);
				// L1/L2 -> ONE flush -> L3 (stateTxnEnd order): commit the
				// driver cache before the raw pin, or a later pre-draw flush
				// could still push a stale pending[] entry over the pin.
				_rwD3D9RenderStateFlushCache();
				if(d3d9device){
					d3d9device->SetRenderState(D3DRS_ALPHAFUNC, d3dSavedFunc);
					d3d9device->SetRenderState(D3DRS_ALPHAREF, (DWORD)savedAlphaRef);
					d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, savedAlphaTestEnable);
				}
			}
		}

		// M1 sun shadow caster (sunShadow.h): depth-only draw of this mesh
		// from the sun into the module's own R32F map. Same geometry/camera
		// gate as the quarter-res depth prepass above (PBR VS bound, stage 0
		// bound, not the fallback VS, not a spheremap/reflection camera);
		// SunShadow_Enabled() is the master switch so off is a no-op with no
		// device work. Begin swaps VS c0-c3 to the light WVP and saves
		// RT/DS/viewport/render states/PS c210-c214; End restores all of it
		// (including the main-camera WVP in c0-c3 for the classify draw
		// below). The module comment specifies the sequence:
		// GetCasterPS -> Begin -> bindPS -> D3D9Render -> bindPS(meshPS) -> End.
		if(SunShadow_Enabled() && pbrVsOk && stage0Ok && !fallbackSelected
		   && !gRenderingSpheremap
		   && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera){
			void *shadowPS = SunShadow_GetCasterPS();
			if(shadowPS && SunShadow_Begin(transform, worldMat,
			                               texAlphaClass == TAC_CUTOUT ? 1 : 0)){
				buildingPipe_bindPS(shadowPS, "sunshadow_caster_ps");
				D3D9Render(resEntryHeader, instancedData);
				buildingPipe_bindPS(meshPS, "pbrbld_ps_after_sunshadow");
				SunShadow_End();
			}
		}
		// PipeChain classify: second draw of this mesh into the full-res pack
		// buffer (PipeChainShader forced, c0.x=9 pack mode). Runs AFTER the
		// main draw so ZTEST sees the real depth (same Z, LESSEQUAL passes);
		// Begin keeps ZWRITE off, so the depth buffer is untouched. Values
		// are the same brdfLibrary ones pipeUploadPBR sent in c22/c23.
		if(pbrVsOk && stage0Ok){
			extern bool PipeChain_ConsumerReady(void);
			extern bool PipeChain_ClassifyBegin(float, float, float, float);
			extern void PipeChain_ClassifyEnd(void);
			if(PipeChain_ConsumerReady()
			   && PipeChain_ClassifyBegin((float)surfaceType, brdf->glossiness, brdf->specular, 0.0f)){
				D3D9Render(resEntryHeader, instancedData);
				PipeChain_ClassifyEnd();
				// Begin forced PipeChainShader and wrote PS c0/c1 behind the
				// cache: drop those entries before re-binding this mesh's PS.
				bldInvalidatePS();
				// ... and the classify draw bound its own textures too.
				bldInvalidateTextures();
				bldDrawSortReset();
				buildingPipe_bindPS(meshPS, "pbrbld_ps_restore"); // Begin forced PipeChainShader
			}
		}
	}

	bldEnvelopeExit(BLD_V_PBR, &env, &iblS3Entry);
	bldDedupLog();	// PERF3: throttled skip counters
	bldDrawSortLog();	// [DrawSort] throttled hit/miss counters
}



void
CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch(RwResEntry *repEntry, void *object, RwUInt8 type, RwUInt32 flags)
{
	// legacyFaithful (B1/B2/B5/B14): forward to the vanilla CB for this pipe
	// and return - no dispatch on gRenderingSpheremap/buildingPipe, no shield.
	if(bldLegacyFaithful()){
		bldLegacyFaithfulLog();
		RpAtomic *lfAtomic = (RpAtomic*)object;
		uint32 lfPid = (lfAtomic && lfAtomic->pipeline) ? lfAtomic->pipeline->pluginData : 0;
		if(lfPid == RSPIPE_PC_CustomBuilding_PipeID)
			bldVanillaCB_RenderCB(repEntry, object, type, flags);
		else
			bldVanillaDN_RenderCB(repEntry, object, type, flags);
		return;
	}
	// Descriptor skeleton receipt (UN6 M1): once per session, the table's only
	// reader. The dispatch below is unchanged.
	bldVariantReceipt();
	// State shield for EVERY pipe (mirror of the vehicle Switch,
	// vehiclePipe.cpp:2920): postfx hands over raw D3D9 state that can
	// disagree with the rw cache, and the legacy callbacks (PS2/Xbox/GTAIV/
	// Sphere) do not repair that themselves. Gating this block to
	// BUILDING_PBR left them unshielded (ghost-shell class).
	RwUInt32 savedCull = 0;
	PipeAlphaState savedAlpha;
	// Function scope: the exit below must hand back the ENTRY value on all
	// three zwrite layers. Declared inside the shield block it was out of
	// scope at the restore and the rw layer was hardcoded back to TRUE
	// (same bug the vehicle Switch never had — vehiclePipe.cpp:2902/2974).
	RwBool savedZWriteRw = TRUE;
	DWORD savedZWriteDrv = TRUE;
	DWORD savedZWriteDev = TRUE;
	// Extended shadow receipt (see bldShadowLog): entry snapshot BEFORE the
	// shield repairs anything - the ZWRITE force below can only hide a
	// desynced entry from a probe placed after it. Captured only when the
	// tag is due; the 23-state readback must never run per atomic.
	bool shadowLogIn = dbglog_throttle("bld_shadow_in");
	BldShadowSnapshot shadowIn;
	shadowIn.valid = false;
	if(shadowLogIn){
		bldShadowCapture(&shadowIn);
		bldShadowLog("bld_shadow_in", &shadowIn, NULL);
	}
	// Wire/cable/NO_ZBUFFER_WRITE class probe (throttled): logs the entry
	// cull/zwrite/alpha layers against the model's own IDE flag bits
	// BEFORE the shield repairs anything - see buildingPipe_logEntityState.
	buildingPipe_logEntityState("switch_in", (RpAtomic*)object, NULL, NULL, -1, -1);
	{
		savedCull = pipeEnterCullMode();
		const unsigned alphaEpochPre = pipeRawEpoch();
		savedAlpha = pipeEnterAlphaMode();
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &savedZWriteRw);
		RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteDrv);
		if(d3d9device)
			d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteDev);
		if(!savedZWriteRw || !savedZWriteDrv || !savedZWriteDev){
			if(dbglog_throttle("BuildingZWrite"))
				dbglog("[BUILDING] ZWRITE off/desynced on entry (rw=%d drv=%d dev=%d) - forcing TRUE for cb",
					(int)savedZWriteRw, (int)savedZWriteDrv, (int)savedZWriteDev);
		}
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		if(dbglog_throttle("bld_camras")){
			RwRaster *cbRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
			if(cbRas && RsGlobal && cbRas->width > 0 &&
			   (cbRas->width != (int)RsGlobal->MaximumWidth ||
			    cbRas->height != (int)RsGlobal->MaximumHeight))
				dbglog("[BUILDING] cb camRas=%p %dx%d != screen %dx%d - non-screen raster LIVE during building cb",
				       (void*)cbRas, cbRas->width, cbRas->height,
				       (int)RsGlobal->MaximumWidth, (int)RsGlobal->MaximumHeight);
		}
		pipeForceAlphaBlock();
		// [BldAlphaProbe] entry snapshot: live device tuple + fast/slow proxy
		// (epoch before -> after the enter, raw-only L2 block clean) taken
		// after every entry repair, before the callback runs.
		bldAlphaEntryCapture(alphaEpochPre);
	}
	if(gRenderingSpheremap && !bldLegacyFaithful())
		CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere(repEntry, object, type, flags);
	else switch(config->buildingPipe){
	default:
	case BUILDING_PS2:
	case BUILDING_GTAIV:
		CCustomBuildingDNPipeline__CustomPipeRenderCB_PS2(repEntry, object, type, flags);
		break;
	case BUILDING_XBOX:
		CCustomBuildingDNPipeline__CustomPipeRenderCB_Xbox(repEntry, object, type, flags);
		break;
	case BUILDING_PBR:
		CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR(repEntry, object, type, flags);
		break;
	}
	// [BldBlack] interior probe (see bldInteriorReceipt): the Switch is the one
	// building draw entry that is not one of the four callback receipts, and an
	// interior frame otherwise has no line tying it to the airport-interior
	// class. No-op outdoors; bounded and throttled exactly like the callbacks.
	// AFTER the dispatch: the probe reports the shader pair the callback really
	// bound (vs/ps from s_bldDispatchVS/PS), so ps=0 is a shaderless draw.
	bldInteriorReceipt(repEntry, object, flags);
	{
		pipeExitAlphaMode(savedAlpha);
		// ZWRITE hand-back: the rw cache value is the authority and it is
		// pushed to ALL three layers so they agree on exit. The old literal
		// restore wrote the raw DEVICE snapshot back after the cb had been
		// repaired: a device that merely lagged one draw behind (rw=1 drv=1
		// dev=0 at entry - every "[BUILDING] ZWRITE off/desynced" line) was
		// re-committed while pending==applied==TRUE, so the applied[]-gated
		// flush could never repair it and the "desync" became permanent.
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)savedZWriteRw);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, savedZWriteRw ? TRUE : FALSE);
		// L1/L2 -> ONE flush -> L3 (stateTxnEnd order): this flush also commits
		// whatever pending[] pipeExitAlphaMode left above, before the raw pins.
		_rwD3D9RenderStateFlushCache();
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, savedZWriteRw ? TRUE : FALSE);
		pipeExitCullMode(savedCull);
		// Extended shadow receipt: exit snapshot after every hand-back and,
		// when the entry also logged this call, the field-by-field delta. An
		// empty delta proves the shield handed back exactly what it took;
		// any field printed is state that changed across the block.
		if(dbglog_throttle("bld_shadow_out")){
			BldShadowSnapshot shadowOut;
			bldShadowCapture(&shadowOut);
			bldShadowLog("bld_shadow_out", &shadowOut, shadowLogIn ? &shadowIn : NULL);
		}
	}
	fixSAMP();
}

static RwBool
reinstance(void *object, RwResEntry *resEntry, RxD3D9AllInOneInstanceCallBack instanceCallback)
{
	return (instanceCallback == NULL ||
	        instanceCallback(object, (RxD3D9ResEntryHeader*)(resEntry + 1), true) != 0);
}

bool
isNightColorZero(RwRGBA *rgbac, int nv)
{
	RwUInt32 *c = (RwUInt32*)rgbac;
	while(nv--)
		if(*c++)
			return false;
	return true;
}

RwRGBA*
GetVertColourPtr(RpGeometry *geometry)
{
	if(geometry == NULL)
		return NULL;
	return *RWPLUGINOFFSET(RwRGBA*, geometry, CCustomBuildingDNPipeline__ms_extraVertColourPluginOffset+4);
}

RwRGBA*
GetExtraVertColourPtr(RpGeometry *geometry)
{
	if(geometry == NULL)
		return NULL;
	return *RWPLUGINOFFSET(RwRGBA*, geometry, CCustomBuildingDNPipeline__ms_extraVertColourPluginOffset);
}

RwRGBA*
GetInstVertexColors(RpGeometry *geometry)
{
	if(geometry == NULL)
		return NULL;
	RwRGBA *day = GetVertColourPtr(geometry);
	if(day == NULL)
		return geometry->preLitLum;
	return day;
}

RwRGBA*
GetInstExtraColors(RpGeometry *geometry)
{
	RwRGBA *night = GetExtraVertColourPtr(geometry);
	if(night && isNightColorZero(night, geometry->numVertices))
		return NULL;
	return night;
}

void
instWhite(RwUInt8 *mem, RwInt32 numVerts, RwUInt32 stride)
{
	while(numVerts--){
		*(D3DCOLOR*)mem = 0xFFFFFFFF;
		mem += stride;
	}
}

// Fill an always-declared attribute that the geometry has no source for, so
// the VS never reads uninitialised vertex-buffer bytes (undefined inputs).
static void
instFill2f(RwUInt8 *mem, RwInt32 numVerts, RwUInt32 stride, float x, float y)
{
	while(numVerts--){
		((float*)mem)[0] = x;
		((float*)mem)[1] = y;
		mem += stride;
	}
}

static void
instFill3f(RwUInt8 *mem, RwInt32 numVerts, RwUInt32 stride, float x, float y, float z)
{
	while(numVerts--){
		((float*)mem)[0] = x;
		((float*)mem)[1] = y;
		((float*)mem)[2] = z;
		mem += stride;
	}
}

// ---- Managed geometry VB pool accounting (docs/reports/memory-budget.md) ----
// The interleaved building geometry vertex buffer is the one allocation this
// file makes whose total is not bounded by an engine constant: one MANAGED VB
// per resEntry, at a stride wider than RW's own 28-36 B layouts. The counters
// below measure it (created/destroyed/live/live bytes) so the budget report can
// stop estimating. Only the render thread touches them, so plain ints suffice.
// Caveat: "destroyed" counts the releases done in this file; a resEntry torn
// down by RW's own node destructor (exe code, not observable here) is not
// counted, so "live" is an upper bound, never an understatement.
static int      s_vbLive;
static int      s_vbCreated;
static int      s_vbDestroyed;
static unsigned s_vbLiveBytes;

static void vbPoolLogReceipt()
{
	// One receipt shared by both call sites: the same tag means at most one
	// line per 2 s (DBGLOG_THROTTLE_MS), never a per-atomic log.
	if(dbglog_throttle("VBPool"))
		dbglog("[VBPool] live=%d bytes=%uK created=%d destroyed=%d",
		       s_vbLive, s_vbLiveBytes >> 10, s_vbCreated, s_vbDestroyed);
}

static void vbPoolCreated(unsigned bytes)
{
	++s_vbCreated;
	++s_vbLive;
	s_vbLiveBytes += bytes;
	vbPoolLogReceipt();
}

static void vbPoolDestroyed(unsigned bytes)
{
	++s_vbDestroyed;
	if(s_vbLive > 0)
		--s_vbLive;
	// Clamp instead of wrapping: if a teardown was missed the counter
	// under-reports rather than printing a garbage multi-GiB total.
	s_vbLiveBytes = (s_vbLiveBytes >= bytes) ? s_vbLiveBytes - bytes : 0;
	vbPoolLogReceipt();
}

RwBool
DNInstance_PS2(void *object, RxD3D9ResEntryHeader *resEntryHeader, RwBool reinstance)
{
	RpAtomic *atomic;
	RpGeometry *geometry;
	RpMorphTarget *morphTarget;
	RwBool isTextured, isPrelit, hasNormals;
	D3DVERTEXELEMENT9 dcl[6];
	void *vertexBuffer;
	RwUInt16 stride;
	RxD3D9InstanceData *instData;
	IDirect3DVertexBuffer9 *vertBuffer;
	int i, j;
	int numMeshes;
	void *vertexData = NULL;
	int lastLocked;
	uint32 pipeID;
	RwRGBA *day, *night;

	atomic = (RpAtomic*)object;
	if(!atomic || !resEntryHeader)
		return 0;
	pipeID = GetPipelineID(atomic);
	geometry = atomic->geometry;
	if(!geometry)
		return 0;
	isTextured = (geometry->flags & (rpGEOMETRYTEXTURED|rpGEOMETRYTEXTURED2)) != 0;
	morphTarget = geometry->morphTarget;
	isPrelit = geometry->flags & rpGEOMETRYPRELIT;
	hasNormals = geometry->flags & rpGEOMETRYNORMALS;
	day = GetInstVertexColors(geometry);
	/* If the non-DN pipe was forced (as we do with tags),
	 * ignore extra colours that might be there */
	if(pipeID == RSPIPE_PC_CustomBuildingDN_PipeID)
		night = GetInstExtraColors(geometry);
	else
		night = nil;
	if(reinstance){
		IDirect3DVertexDeclaration9 *vertDecl = (IDirect3DVertexDeclaration9*)resEntryHeader->vertexDeclaration;
		if(!vertDecl)
			return 0;
		i = 6; // capacity of dcl[]; GetDeclaration treats it as [in,out]
		vertDecl->GetDeclaration(dcl, (UINT*)&i);
	}else{
		resEntryHeader->totalNumVertex = geometry->numVertices;
		vertexBuffer = resEntryHeader->vertexStream[0].vertexBuffer;
		if(vertexBuffer){
			RwUInt32 vbBytes = (RwUInt32)geometry->numVertices * resEntryHeader->vertexStream[0].stride;
			RwD3D9DestroyVertexBuffer(resEntryHeader->vertexStream[0].stride,
			                          vbBytes,
			                          vertexBuffer,
			                          resEntryHeader->vertexStream[0].offset);
			vbPoolDestroyed(vbBytes);
			resEntryHeader->vertexStream[0].vertexBuffer = NULL;
		}
		resEntryHeader->vertexStream[0].offset = 0;
		resEntryHeader->vertexStream[0].managed = 0;
		resEntryHeader->vertexStream[0].dynamicLock = 0;
		dcl[0] = {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0};
		i = 1;
		stride = 12;
		resEntryHeader->vertexStream[0].geometryFlags = rpGEOMETRYLOCKVERTICES;
		// ALWAYS declare every attribute the building VS reads. An attribute
		// the geometry does not supply used to be omitted, leaving the VS input
		// undefined (garbage normals/colours -> corrupt shading). Missing
		// sources are filled with safe defaults in the lock block below
		// (TEXCOORD0 = 0, NORMAL = (0,0,1), COLOR0/COLOR1 = white).
		// Built once per geometry (non-reinstance path only). Fully-featured
		// buildings keep the exact same layout and stride as before; only a
		// geometry missing an attribute grows by that attribute's size.
		dcl[i++] = {0, stride, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0};
		stride += 8;
		dcl[i++] = {0, stride, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0};
		stride += 12;
		dcl[i++] = {0, stride, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0};
		stride += 4;
		dcl[i++] = {0, stride, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 1};
		stride += 4;
		resEntryHeader->vertexStream[0].stride = stride;
		// geometryFlags records which attributes have a real source so the
		// reinstance path re-uploads only those; defaults persist in the buffer.
		if(isTextured)
			resEntryHeader->vertexStream[0].geometryFlags |= rpGEOMETRYLOCKTEXCOORDS;
		if(hasNormals)
			resEntryHeader->vertexStream[0].geometryFlags |= rpGEOMETRYLOCKNORMALS;
		resEntryHeader->vertexStream[0].geometryFlags |= rpGEOMETRYLOCKPRELIGHT;
		dcl[i] = D3DDECL_END();

		if(!RwD3D9CreateVertexDeclaration(dcl, &resEntryHeader->vertexDeclaration))
			return 0;
		resEntryHeader->vertexStream[0].managed = 1;
		// Cap decision (memory-budget.md §2.3): NO destroy/reuse cap is added
		// here. A managed VB is owned by its resEntry and is referenced by
		// that resEntry's draw calls until RW's node destructor frees it; this
		// instance callback runs while the frame is being built, before the
		// draws are submitted, so at create time the code cannot prove any
		// older VB is not referenced by a pending draw - reusing one would
		// corrupt another atomic's geometry. The per-atomic size is already
		// bounded (one VB per resEntry; the previous one is destroyed above
		// before a new create) and RW's managed pool recycles freed blocks, so
		// only the number of live resEntries is unbounded. That is measured by
		// the [VBPool] receipt instead of capped blindly.
		if(!RwD3D9CreateVertexBuffer(resEntryHeader->vertexStream[0].stride,
		                             resEntryHeader->vertexStream[0].stride * resEntryHeader->totalNumVertex,
		                             (void**)resEntryHeader->vertexStream,
		                             &resEntryHeader->vertexStream[0].offset))
			return 0;
		vbPoolCreated(resEntryHeader->vertexStream[0].stride * resEntryHeader->totalNumVertex);

		numMeshes = resEntryHeader->numMeshes;
		instData = (RxD3D9InstanceData*)(resEntryHeader+1);
		while(numMeshes--){
			instData->baseIndex += instData->minVert + resEntryHeader->vertexStream[0].offset/resEntryHeader->vertexStream[0].stride;
			instData++;
		}
	}

	vertBuffer = (IDirect3DVertexBuffer9*)resEntryHeader->vertexStream[0].vertexBuffer;
	lastLocked = reinstance ? geometry->lockedSinceLastInst : rpGEOMETRYLOCKALL;
	if(vertBuffer && (lastLocked == rpGEOMETRYLOCKALL || resEntryHeader->vertexStream[0].geometryFlags & lastLocked)){
		// Lock failure leaves vertexData untouched; it is pre-seeded NULL and
		// the HRESULT gates both the fill and the Unlock below.
		HRESULT lockHr = vertBuffer->Lock(resEntryHeader->vertexStream[0].offset,
		                                  resEntryHeader->totalNumVertex * resEntryHeader->vertexStream[0].stride,
		                                  &vertexData, D3DLOCK_NOSYSLOCK);
		if(SUCCEEDED(lockHr) && vertexData){
			if(lastLocked & rpGEOMETRYLOCKVERTICES){
				for(i = 0; dcl[i].Usage != D3DDECLUSAGE_POSITION || dcl[i].UsageIndex != 0; ++i)
					;
				if(morphTarget && morphTarget->verts)
					_rpD3D9VertexDeclarationInstV3d(dcl[i].Type, (RwUInt8*)vertexData + dcl[i].Offset,
						morphTarget->verts,
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride);
				else
					instFill3f((RwUInt8*)vertexData + dcl[i].Offset,
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride,
						0.0f, 0.0f, 0.0f);
			}
			if(lastLocked & rpGEOMETRYLOCKTEXCOORDS){
				// TEXCOORD0 is always declared; with no texcoords, zero it
				for(i = 0; dcl[i].Usage != D3DDECLUSAGE_TEXCOORD || dcl[i].UsageIndex != 0; ++i)
					;
				if(isTextured && geometry->texCoords[0])
					_rpD3D9VertexDeclarationInstV2d(dcl[i].Type, (RwUInt8*)vertexData + dcl[i].Offset,
						(RwV2d*)geometry->texCoords[0],
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride);
				else
					instFill2f((RwUInt8*)vertexData + dcl[i].Offset,
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride,
						0.0f, 0.0f);
			}
			if(lastLocked & rpGEOMETRYLOCKNORMALS){
				// NORMAL is always declared; with no normals, use a safe default
				for(i = 0; dcl[i].Usage != D3DDECLUSAGE_NORMAL || dcl[i].UsageIndex != 0; ++i)
					;
				if(hasNormals && morphTarget && morphTarget->normals)
					_rpD3D9VertexDeclarationInstV3d(dcl[i].Type, (RwUInt8*)vertexData + dcl[i].Offset,
						morphTarget->normals,
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride);
				else
					instFill3f((RwUInt8*)vertexData + dcl[i].Offset,
						resEntryHeader->totalNumVertex,
						resEntryHeader->vertexStream[dcl[i].Stream].stride,
						0.0f, 0.0f, 1.0f);
			}
			if(isPrelit && day && (lastLocked & rpGEOMETRYLOCKPRELIGHT)){
				for(i = 0; dcl[i].Usage != D3DDECLUSAGE_COLOR || dcl[i].UsageIndex != 0; ++i)
					;
				// Scan for COLOR1 with bounds check (D3DDECL_END has Stream==0xFF)
				int color1Idx = -1;
				for(j = 0; dcl[j].Stream != 0xFF; ++j){
					if(dcl[j].Usage == D3DDECLUSAGE_COLOR && dcl[j].UsageIndex == 1){
						color1Idx = j;
						break;
					}
				}
				// If no extra colors, use regular colors
				if(night == NULL)
					night = day;
				numMeshes = resEntryHeader->numMeshes;
				instData = (RxD3D9InstanceData*)(resEntryHeader+1);
				while(numMeshes--){
					instData->vertexAlpha = _rpD3D9VertexDeclarationInstColor(
					          (RwUInt8*)vertexData + dcl[i].Offset + resEntryHeader->vertexStream[dcl[i].Stream].stride*instData->minVert,
					          night + instData->minVert,
					          instData->numVertices,
					          resEntryHeader->vertexStream[dcl[i].Stream].stride);
					if(color1Idx >= 0){
						instData->vertexAlpha |= _rpD3D9VertexDeclarationInstColor(
						          (RwUInt8*)vertexData + dcl[color1Idx].Offset + resEntryHeader->vertexStream[dcl[color1Idx].Stream].stride*instData->minVert,
						          day + instData->minVert,
						          instData->numVertices,
						          resEntryHeader->vertexStream[dcl[color1Idx].Stream].stride);
					}
					instData++;
				}
			}else if(lastLocked & rpGEOMETRYLOCKPRELIGHT){
				for(i = 0; dcl[i].Usage != D3DDECLUSAGE_COLOR || dcl[i].UsageIndex != 0; ++i)
					;
				// COLOR1 is always declared; with no extra colours, white it too
				int color1Idx = -1;
				for(j = 0; dcl[j].Stream != 0xFF; ++j){
					if(dcl[j].Usage == D3DDECLUSAGE_COLOR && dcl[j].UsageIndex == 1){
						color1Idx = j;
						break;
					}
				}
				numMeshes = resEntryHeader->numMeshes;
				instData = (RxD3D9InstanceData*)(resEntryHeader+1);
				while(numMeshes--){
					instData->vertexAlpha = 0;
					instWhite((RwUInt8*)vertexData + dcl[i].Offset + resEntryHeader->vertexStream[dcl[i].Stream].stride*instData->minVert,
					          instData->numVertices,
					          resEntryHeader->vertexStream[dcl[i].Stream].stride);
					if(color1Idx >= 0)
						instWhite((RwUInt8*)vertexData + dcl[color1Idx].Offset + resEntryHeader->vertexStream[dcl[color1Idx].Stream].stride*instData->minVert,
						          instData->numVertices,
						          resEntryHeader->vertexStream[dcl[color1Idx].Stream].stride);
					instData++;
				}
			}
		}
		if(SUCCEEDED(lockHr))
			vertBuffer->Unlock();
	}
	return 1;
}

// Shared body of the two custom building pipeline creators below: the only
// difference between them is the plugin id they stamp (CustomBuilding vs
// CustomBuildingDN). Both stay separate exported entry points - they are
// InjectHook targets (hookBuildingPipe) - but build the pipeline here once.
static RxPipeline*
buildingPipe_createCustomObjPipeline(uint32 pluginID)
{
	RxPipeline *pipeline;
	RxLockedPipe *lockedpipe;
	RxPipelineNode *node;
	RxNodeDefinition *instanceNode;

	pipeline = RxPipelineCreate();
	instanceNode = RxNodeDefinitionGetD3D9AtomicAllInOne();
	if(pipeline == NULL)
		return NULL;
	lockedpipe = RxPipelineLock(pipeline);
	if(lockedpipe == NULL ||
	   RxLockedPipeAddFragment(lockedpipe, NULL, instanceNode, NULL) == NULL ||
	   RxLockedPipeUnlock(lockedpipe) == NULL){
		RxPipelineDestroy(pipeline);
		return NULL;
	}
	node = RxPipelineFindNodeByName(pipeline, instanceNode->name, NULL, NULL);
	RxD3D9AllInOneSetInstanceCallBack(node, DNInstance_PS2);
	RxD3D9AllInOneSetReinstanceCallBack(node, reinstance);
	RxD3D9AllInOneSetRenderCallBack(node, CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch);

	CreateShaders();

	pipeline->pluginId = pluginID;
	pipeline->pluginData = pluginID;
	return pipeline;
}

RxPipeline*
CCustomBuildingPipeline__CreateCustomObjPipe_PS2(void)
{
	return buildingPipe_createCustomObjPipeline(RSPIPE_PC_CustomBuilding_PipeID);
}

RxPipeline*
CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2(void)
{
	return buildingPipe_createCustomObjPipeline(RSPIPE_PC_CustomBuildingDN_PipeID);
}

RwBool
CCustomBuildingRenderer__IsCBPCPipelineAttached(RpAtomic *atomic)
{
	if(atomic == NULL)
		return FALSE;
	uint32 pipeID = GetPipelineID(atomic);
	RpGeometry *geo = RpAtomicGetGeometry(atomic);
	RxPipeline *pipe;
	RpAtomicGetPipeline(atomic, &pipe);

	if(pipeID == RSPIPE_PC_CustomBuilding_PipeID || pipeID == RSPIPE_PC_CustomBuildingDN_PipeID)
		return TRUE;

	if(explicitBuildingPipe > 0)
		return FALSE;

	return pipe == nil && geo != NULL && GetExtraVertColourPtr(geo) && RpGeometryGetPreLightColors(geo);
}

void
hookBuildingPipe(void)
{
	// legacyFaithful (B1-B19 primary gate): skip every building inject -
	// pipe creators (0x5D7100/0x5D7D90), the Switch/DNInstance registration and
	// the 0x5D7200 PreRenderUpdate byte patch. The game's own pipes, stock
	// instance CB (0x5D6750/0x5D7AA0) and render CBs (0x5D6480/0x5D77D0),
	// MATFX material setup and CPU day/night lerp run unmodified.
	if(bldLegacyFaithful()){
		bldLegacyFaithfulLog();
		return;
	}
	InterceptCall(&CustomBuildingPipeline__Update_orig, CustomBuildingPipeline__Update, 0x53C15E);
	InjectHook(0x5D7100, CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2);
	InjectHook(0x5D7D90, CCustomBuildingPipeline__CreateCustomObjPipe_PS2);
	Patch<uint8>(0x5D7200, 0xC3);	// disable interpolation

	if(explicitBuildingPipe >= 0)
		InjectHook(0x5D7F40, CCustomBuildingRenderer__IsCBPCPipelineAttached, PATCH_JUMP);


//	Patch<BYTE>(0x732B40, 0xC3);	// disable fading entities
//	Patch<BYTE>(0x732610, 0xC3);	// disable fading atomic
}

// Release building pipe caches on device reset
void ReleaseBuildingPipeCaches(void)
{
	s_setupEnv_lastobject = NULL;
	s_setupEnv_lastfrm = NULL;
	s_setupEnv_lastrenderframe = 0;
	// RwMatrix doesn't need explicit destroy, just zero it
	memset(&s_setupEnv_lastmat, 0, sizeof(RwMatrix));

	// Frame counters
	ps2FrameCount = 0;
	xboxFrameCount = 0;
	pbrFrameCount = 0;

	// Device reset wipes every shader constant -> drop the frame-constant
	// upload cache so the next PBR callback re-sends its blocks.
	for(int i = 0; i < BLDC_COUNT; i++)
		s_bldConstCache[i].valid = false;
	s_bldConstUploads = 0;
	s_bldConstReused = 0;

	// PERF3 dedupe + classify caches: same reset contract - the device lost
	// every constant and recreated the textures.
	bldDedupReset();
	s_bldLastPBRValid = false;
	// ... and the shared 512-entry TAC table: the reset recreated the D3D9
	// textures, so every stored key (d3d pointer/format/size) is stale.
	TexAlpha_InvalidateCache();

	// Terrain splat PS: a device-lifetime COM object that survives Reset plus
	// a one-shot load latch. Release the handle (NULLing alone would leak it,
	// same contract as FxResetShaderLatches in postfx.cpp) and re-arm the
	// latch so the next eligible PBR mesh recreates it.
	if(s_terrainSplatPS){
		((IDirect3DPixelShader9*)s_terrainSplatPS)->Release();
		s_terrainSplatPS = NULL;
	}
	s_terrainSplatTried = false;
}
