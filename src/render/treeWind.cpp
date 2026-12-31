// =============================================================================
// treeWind.cpp - FF tree lighting/alpha (TreeAlpha)
//
// Backport (W7-5a) of the reference checkout's TreeAlpha half. The wind sway
// math + animation live in the motion_fx family (motion_fx.cpp), not here; the
// public TreeWind_* API is declared in treeWind.h and defined there.
//
// What lives here:
//   FusionFix's OverrideTreeAlpha / TreeFxText profiles + the [N5] one-shot
//   lighting-input receipt (the receipt never splits from its function).
//
// REGISTER CONTRACT (authoritative for TreeAlpha.hlsl - which reads ONLY the
// fields below; mirrored in treeWind.h):
//   PS c0.x  colorScale = 1.0 (or 255/128 when ps2ModulateBuilding) - owned
//                         by the calling building pipe, NOT uploaded here.
//   PS c0.y  night weight = CCustomBuildingDNPipeline__m_fDNBalanceParam
//                         (0 = day .. 1 = night), written by TreeAlpha_Upload
//                         together with a read-back of c0 so .x survives
//                         (NIGHT DISTANCE DIM, tree-night-brightness.md).
//                         0 = off -> TreeAlpha.hlsl leaves vcol untouched.
//   PS c1    treeAlpha  = { alphamul, alphaRef, profile, mipTexelScale }
//              .x alphamul  FF OverrideTreeAlpha / TreeFxText multiplier
//              .y alphaRef  ORIGINAL FFP ref as 0..1 (s_alphaBaseRef / 255)
//              .z profile   TreeAlpha_profile (0=Off/PC, 1=PC+, 2=Console).
//                           TreeAlpha.hlsl reads it: >= 1.5 selects the
//                           console lighting/back-light/ambient-floor branch,
//                           < 1.5 selects the auto soft-cutout branch (simple
//                           lighting contract, ref-relative coverage dither).
//              .w mipBoost  texel scale (Q28, config key treeAlphaMipBoost):
//                           0 = off (default upload -> today byte-identical);
//                           >0 = first material texture's texel size in px.
//                           Read ONLY by the AUTO branch's mip-level cutout
//                           ref compensation (TreeAlpha.hlsl MIP BOOST).
//                           Uploaded only when the key is on, profile < 2
//                           and the PBR TAC_FADED foliage gate opened (the
//                           only place the auto branch binds), so Console /
//                           OPAQUE / CUTOUT / non-foliage / PS2 / Xbox and
//                           legacyFaithful keep c1.w = 0 and old behavior.
//   PS c24   ambient    = floored buildingAmbient { r, g, b, 0 }:
//                         bldSanitizeAmbient (>=0, NaN -> 0) then additive
//                         0.02 Rec.709-luma floor via treeAlpha_ambient
//                         (mirror of buildingPipe.cpp bldFloorAmbient).
//   s0       diffuse (s1/s2 untouched)
//   PS c22/c23 stay owned by pipeUploadPBR (PS constant space - no overlap).
// The bind gate is TreeAlpha_Active(): profile >= 2 binds for every tree
// atomic (Console); profile < 2 auto-binds only in the PBR building pipe for
// TAC_FADED foliage textures (soft cutout). c1.w is the Q28 mip texel scale
// (0 = off default; see the c1 contract above).
// =============================================================================
#include "skygfx.h"
#include "treeWind.h"
#include "texalpha.h"	// UN4: shared raster/texel alpha readers
#include "bld_material.h"	// bldClassifyTextureAlphaMemo (same TAC as buildingPipe)

// ---------------------------------------------------------------------------
// Cross-TU externs
// ---------------------------------------------------------------------------
extern RwRGBAReal buildingAmbient;	// buildingPipe.cpp - ambient for PS c24,
					// set per frame from GetTimecycleAmbientPBR()

// Not carried by a header in this tree (same local-declaration idiom
// as mirrorPass.cpp:209).
void _rwD3D9RenderStateFlushCache(void);

// ---------------------------------------------------------------------------
// Ambient guard for PS c24
// ---------------------------------------------------------------------------
// The tree PS must light with the SAME ambient the rest of the world gets.
// buildingAmbient is CustomBuildingPipeline__Update's per-frame
// bldSanitizeAmbient(GetTimecycleAmbientPBR()). The PBR building path then
// applies bldFloorAmbient() before uploading VS c4 / PS c24 (buildingPipe.cpp),
// so a tree fed the raw global would be the ONLY surface in the PBR world with
// an unfloored ambient - the "canopy darker than the scene" mismatch.
//
// bldSanitizeAmbient / bldFloorAmbient are file-static in buildingPipe.cpp, so
// the shape and the constant are mirrored here. KEEP IN SYNC with
// buildingPipe.cpp (bldSanitizeAmbient, BLD_AMBIENT_FLOOR, bldFloorAmbient).
static const float TREE_AMBIENT_FLOOR = 0.02f;	// = BLD_AMBIENT_FLOOR
// H3 yellow-warm-ambient chroma guard (mirror of buildingPipe.cpp
// kBldAmbYellowBlueFrac / bldUploadAmbientGuarded - KEEP IN SYNC): the PBR cb
// re-asserts its guarded ambient on PS c24 right after the tree bind
// (buildingPipe.cpp bldMeshTreeBind), but the PS2/Xbox Console-profile binds
// and the [TreeAlphaCfg] receipt read THIS value, so the tree copy must carry
// the same blue floor. Yellow sector only (blue below 75% of both warm
// channels); deep-blue night, neutral grey and cyan ambients pass unchanged,
// legacyFaithful passes raw.
static const float TREE_AMB_YELLOW_BLUE_FRAC = 0.75f;

static RwRGBAReal
treeAlpha_ambient(void)
{
	RwRGBAReal out;
	// Same NaN/negative filter as bldSanitizeAmbient: the ordered >= test is
	// false for NaN, so it doubles as the NaN guard (no isfinite needed).
	out.red   = (buildingAmbient.red   >= 0.0f) ? buildingAmbient.red   : 0.0f;
	out.green = (buildingAmbient.green >= 0.0f) ? buildingAmbient.green : 0.0f;
	out.blue  = (buildingAmbient.blue  >= 0.0f) ? buildingAmbient.blue  : 0.0f;
	out.alpha = 0.0f;
	// legacyFaithful (B10 contract): bldUploadAmbient() returns the raw chain
	// (no 0.02 floor, no chroma guard); mirror it exactly so the tree copy
	// and the building upload agree in the legacy path too.
	if(config && config->legacyFaithful)
		return out;
	// Additive luminance floor (never scaling): a true zero can still lift.
	// Applied BEFORE the chroma guard to match the building chain order
	// (bldUploadAmbient -> bldFloorAmbient, then bldUploadAmbientGuarded's
	// blue floor) so the two values are identical for every input.
	float lum = 0.2126f*out.red + 0.7152f*out.green + 0.0722f*out.blue;
	if(lum < TREE_AMBIENT_FLOOR){
		float add = TREE_AMBIENT_FLOOR - lum;
		out.red   = min(out.red   + add, 1.0f);
		out.green = min(out.green + add, 1.0f);
		out.blue  = min(out.blue  + add, 1.0f);
	}
	// H3 blue floor (buildingPipe.cpp bldUploadAmbientGuarded, same constant):
	// raise-only, yellow sector only.
	const float warm = min(out.red, out.green);
	const float blueFloor = TREE_AMB_YELLOW_BLUE_FRAC * warm;
	if(out.blue < blueFloor)
		out.blue = blueFloor;
	return out;
}

// ---------------------------------------------------------------------------
// Handles / knobs
// ---------------------------------------------------------------------------
// Loaded ONLY by the deferred CreateShaders line (pipelinecommon.cpp + the
// resource ID). NULL until then, which makes every TreeAlpha_Active() consumer
// fall through to today's behaviour.
void *treeAlphaPS;

// FF profiles. Defaults are the exact no-op state: alphamul 1.0 leaves ALPHAREF
// untouched and profile 0 leaves the PS output alone, so the feature is inert
// even after the CSO load lands.
float TreeAlpha_alphamul = 1.0f;	// OverrideTreeAlpha / TreeFxText multiplier
int   TreeAlpha_profile  = 0;		// 0=Off/PC(auto), 1=PC+, 2=Console
bool  TreeAlpha_enable   = true;	// master switch (INI wiring)

// Q28 treeAlphaMipBoost: first material texture's texel size in px, captured
// once per tree atomic in TreeAlpha_ApplyAlphaRef (the callback's atomic is
// the same one TreeAlpha_Upload / buildingPipe_bindTreeAlpha uploads for).
// 0 = unknown -> c1.w stays 0 (boost off, today's path).
static float s_treeAlphaTexSize = 0.0f;
static const float TREEALPHA_MIP_BOOST     = 0.5f;	// KEEP IN SYNC TreeAlpha.hlsl kMipBoost
static const float TREEALPHA_MIP_BOOST_MAX = 4.0f;	// KEEP IN SYNC TreeAlpha.hlsl kMipBoostMax

// ---------------------------------------------------------------------------
// Tree alpha - FF OverrideTreeAlpha / TreeFxText profiles
// ---------------------------------------------------------------------------
// Effective multiplier: the knob is user-writable, so it may be <= 0 (or NaN).
static float
treeAlpha_mul(void)
{
	return TreeAlpha_alphamul > 0.0f ? TreeAlpha_alphamul : 1.0f;
}

// ALPHAREF is a byte; ref==0 with GREATEREQUAL would accept EVERY texel.
static int
treeAlpha_clampRef(int ref)
{
	if(ref < 1) return 1;
	if(ref > 255) return 255;
	return ref;
}

// L1 (rw cache) -> L2 (driver cache) -> L3 (raw device).
// The L2 flush is applied[]-gated, so a device sitting behind an unchanged
// cache would keep the old ref without the raw write. The raw write is safe
// ONLY because every Apply is paired with a Restore.
static void
treeAlpha_pushRef(int ref)
{
	ref = treeAlpha_clampRef(ref);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)ref);
	RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)ref);
	// Commit L2 pending[] BEFORE the L3 pin (stateTxnEnd order): without
	// this, a later pre-draw flush can push the pending ref OVER the pin.
	_rwD3D9RenderStateFlushCache();
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_ALPHAREF, (DWORD)ref);
}

static bool
treeAlpha_isAlphaActive(RpAtomic *atomic)
{
	if(!TreeAlpha_enable) return false;
	if(atomic == NULL) return false;
	return TreeWind_IsTreeAtomic(atomic);
}

// First material's diffuse texture of the atomic. The tree receipts and the
// building TAC classifier both key on materials[0], and the PBR tree bind
// only receives the atomic (buildingPipe.cpp bldMeshTreeBind), so this is the
// texture whose TAC class decides the auto soft-cutout bind.
static RwTexture *
treeAlpha_firstTexture(RpAtomic *atomic)
{
	RpGeometry *g = atomic ? atomic->geometry : NULL;
	if(!g || g->matList.numMaterials <= 0) return NULL;
	RpMaterial *m = g->matList.materials[0];
	return m ? m->texture : NULL;
}

// Q28: is the mip-level cutout-ref compensation enabled? Default 0 = off.
// legacyFaithful always wins (the vanilla path never sees this boost).
static bool
treeAlpha_mipOn(void)
{
	if(!config || config->treeAlphaMipBoost == 0) return false;
	if(bldLegacyFaithful()) return false;
	return true;
}

// Texel size (px) of a texture (square-ish leaf cards: use the larger
// dimension). 0 = no raster / unusable -> no boost.
static float
treeAlpha_mipTexSizeTex(RwTexture *tex)
{
	RwRaster *ras = (tex && tex->raster) ? tex->raster : NULL;
	if(!ras) return 0.0f;
	int w = ras->width, h = ras->height;
	int sz = w > h ? w : h;
	if(sz <= 0) return 0.0f;
	if(sz > 4096) return 4096.0f;
	return (float)sz;
}

static float
treeAlpha_mipTexSize(RpAtomic *atomic)
{
	return treeAlpha_mipTexSizeTex(treeAlpha_firstTexture(atomic));
}

// Texture of the material actually being drawn. An atomic can carry several
// materials (bark + leaves): the AUTO soft-cutout gate must follow the drawn
// material's texture, not materials[0]. NULL-safe; falls back to the atomic's
// first material texture when material is NULL.
static RwTexture *
treeAlpha_materialTexture(RpAtomic *atomic, RpMaterial *material)
{
	RwTexture *tex = (material && material->texture && material->texture->raster)
		? material->texture : NULL;
	return tex ? tex : treeAlpha_firstTexture(atomic);
}

// Same classifier call the PBR building mesh loop uses (bldMeshTACClassify),
// so the gate and the draw's texAlphaClass always agree. Memoised in
// texalpha.cpp, so the per-mesh gate call is a cache hit.
static int
treeAlpha_tacClassTex(RwTexture *tex)
{
	if(!config || !config->texAlphaClassify) return TAC_UNKNOWN;
	if(!tex || !tex->raster) return TAC_UNKNOWN;
	return bldClassifyTextureAlphaMemo(tex);
}

static int
treeAlpha_tacClass(RpAtomic *atomic)
{
	return treeAlpha_tacClassTex(treeAlpha_firstTexture(atomic));
}

// Auto soft-cutout selector (profile < 2): the soft-cutout TreeAlpha PS is
// bound ONLY where the edge-speckle defect lives:
//   * PBR building pipe (config->buildingPipe == BUILDING_PBR) - the PS2/Xbox
//     callbacks keep their existing simple selectPS path untouched;
//   * TAC_FADED (alpha-soft) foliage textures - the fixed FFP ref erodes
//     mip-averaged alpha on these. TAC_OPAQUE / TAC_CUTOUT textures keep the
//     classic cutout path (not bound => value-identical to before);
//   * legacyFaithful keeps its bypass; texAlphaClassify must be enabled
//     (the TAC class is only meaningful then, mirroring buildingPipe).
static bool
treeAlpha_autoSoftCutoutTex(RwTexture *tex)
{
	if(!config) return false;
	if(bldLegacyFaithful()) return false;
	if(config->buildingPipe != BUILDING_PBR) return false;
	if(!config->texAlphaClassify) return false;
	return treeAlpha_tacClassTex(tex) == TAC_FADED;
}

static bool
treeAlpha_autoSoftCutout(RpAtomic *atomic)
{
	return treeAlpha_autoSoftCutoutTex(treeAlpha_firstTexture(atomic));
}

bool
TreeAlpha_ActiveMaterial(RpAtomic *atomic, RpMaterial *material)
{
	// bind gate: CSO loaded + enabled tree atomic PLUS either
	//   * profile >= 2 (Console): pre-existing lighting profile, every pipe;
	//   * profile < 2: AUTO soft-cutout, PBR + TAC_FADED foliage only. The
	//     CPU alphamul scaling still runs alone for PC/PC+ in every pipe; the
	//     PS adds the ref-relative soft cutout band that mip-averaged alpha
	//     needs. OPAQUE/CUTOUT/non-foliage stays unbound (classic cutout).
	// Per-MATERIAL: the TAC class and the Q28 texel scale (c1.w) come from
	// the material being drawn (material NULL = atomic's first material, the
	// pre-existing behaviour), so a multi-material tree atomic cannot gate
	// its leaf mesh on its bark's OPAQUE class (or vice versa).
	if(!treeAlphaPS) return false;
	if(!treeAlpha_isAlphaActive(atomic)) return false;
	RwTexture *tex = treeAlpha_materialTexture(atomic, material);
	bool active;
	if(TreeAlpha_profile >= 2)
		active = true;
	else
		active = treeAlpha_autoSoftCutoutTex(tex);
	if(active)
		s_treeAlphaTexSize = treeAlpha_mipTexSizeTex(tex);
	return active;
}

bool
TreeAlpha_Active(RpAtomic *atomic)
{
	return TreeAlpha_ActiveMaterial(atomic, NULL);
}

// INI/profile setter. fx: 0=Off 1=PC 2=PC+ 3=Console. Values mirror FusionFix's
// TreeFxText: PC alphamul 0.625, PC+ 1.0, Console 4.0. Off/defaults keep
// {1.0, 0} = no CPU ref scaling; the AUTO soft-cutout gate in TreeAlpha_Active
// still binds the PS for TAC_FADED foliage in the PBR pipe (OPAQUE/non-foliage
// value-identical: not bound).
void
TreeAlpha_SetProfile(int fx)
{
	switch(fx){
	case 1:	// PC - stricter cutout (FF ePC)
		TreeAlpha_profile  = 0;
		TreeAlpha_alphamul = 0.625f;
		break;
	case 2:	// PC+ - today's threshold (FF ePCPlus)
		TreeAlpha_profile  = 1;
		TreeAlpha_alphamul = 1.0f;
		break;
	case 3:	// Console - dense canopy, flat/bright lighting (FF eConsole)
		TreeAlpha_profile  = 2;
		TreeAlpha_alphamul = 4.0f;
		break;
	default:// Off (and anything unknown)
		TreeAlpha_profile  = 0;
		TreeAlpha_alphamul = 1.0f;
		break;
	}
}

// [TreeAlphaGate] one-shot reason receipt (first tree atomic of the session).
// Proves WHY the soft-cutout bind did/did not engage on the next run:
//   ps        = treeAlphaPS handle present (load/resource failure => 0)
//   active    = TreeAlpha_Active() final bind decision
//   autoSoft  = autoSoftCutout gate (PBR + TAC_FADED + texAlphaClassify + !legacy)
//   tac/profile/pipe/legacy/texAlphaClassify = the gate inputs
// Read-only, one-shot, bounded. Diagnostic only (no state change).
static void
treeAlpha_gateReceipt(RpAtomic *atomic)
{
	static bool done = false;
	if(done) return;
	if(!treeAlpha_isAlphaActive(atomic)) return;
	done = true;
	const int ps = treeAlphaPS ? 1 : 0;
	const int legacy = bldLegacyFaithful() ? 1 : 0;
	const int pipe = config ? config->buildingPipe : -1;
	const int classify = config ? config->texAlphaClassify : -1;
	const int tac = treeAlpha_tacClass(atomic);
	const int active = TreeAlpha_Active(atomic) ? 1 : 0;
	const int autoSoft = treeAlpha_autoSoftCutout(atomic) ? 1 : 0;
	dbglog("[TreeAlphaGate] ps=%d active=%d autoSoft=%d profile=%d mul=%.3f legacy=%d pipe=%d texAlphaClassify=%d tac=%d",
	       ps, active, autoSoft, TreeAlpha_profile, treeAlpha_mul(), legacy, pipe, classify, tac);
}

// [N5] one-shot lighting-input receipt (first tree atomic of the session).
// This is the ONE tree entry point that runs per tree atomic in EVERY
// building cb (PBR included), so it is the cheapest place to discriminate
// the three near-black-foliage candidates AT THE DRAW SITE instead of
// inferring them from postfx proxies:
//   (a) missing/black prelight  -> prelit=0, or pre0 rgb == 0
//   (b) dark material colour    -> mat rgb small + mod=1
//   (c) crushed ambient/surface -> amb from buildingAmbient and surf.x
// Read-only, one-shot (symptom is persistent), so the hot path pays a
// single predictable branch after the first tree.
static void
treeAlpha_receiptLightingInputs(RpAtomic *atomic)
{
	static bool done = false;
	if(done) return;
	done = true;
	RpGeometry *g = atomic->geometry;
	const RwRGBA *pre = (g && (g->flags & rpGEOMETRYPRELIT))
		? RpGeometryGetPreLightColors(g) : NULL;
	RpMaterial *m = (g && g->matList.numMaterials > 0)
		? g->matList.materials[0] : NULL;
	RwRGBAReal amb = treeAlpha_ambient();
	dbglog("[N5] tree lighting inputs: geom=%p prelit=%d pre0=(%u,%u,%u) "
	       "mat=(%u,%u,%u,%u) mod=%d light=%d surf=(%.2f,%.2f,%.2f) "
	       "amb=(%.3f,%.3f,%.3f) c24=(%.3f,%.3f,%.3f)",
		(void*)g, pre ? 1 : 0,
		pre ? pre[0].red : 0u, pre ? pre[0].green : 0u, pre ? pre[0].blue : 0u,
		m ? m->color.red : 0u, m ? m->color.green : 0u,
		m ? m->color.blue : 0u, m ? m->color.alpha : 0u,
		(g && (g->flags & rpGEOMETRYMODULATEMATERIALCOLOR)) ? 1 : 0,
		(g && (g->flags & rpGEOMETRYLIGHT)) ? 1 : 0,
		m ? m->surfaceProps.ambient : 0.0f,
		m ? m->surfaceProps.specular : 0.0f,
		m ? m->surfaceProps.diffuse : 0.0f,
		buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
		amb.red, amb.green, amb.blue);
}

// ---------------------------------------------------------------------------
// Alpha-ref latch
// ---------------------------------------------------------------------------
// Apply/Restore nest (a cb can render atomics of another cb - mirrors,
// sub-renders), so the latch is a stack: one frame per live Apply. A frame
// remembers this level's base ref and whether THIS level moved the ref, so
// Restore undoes exactly one level and the enclosing level still restores its
// own threshold.
struct TreeAlphaRefFrame {
	int  baseRef;	// caller's snapshot at this level (also PS c1.y)
	bool pushed;	// this level actually moved ALPHAREF
};
static const int  TREEALPHA_MAX_DEPTH = 8;
static TreeAlphaRefFrame s_alphaFrames[TREEALPHA_MAX_DEPTH];
static int  s_alphaDepth   = 0;	// live Apply levels
static int  s_alphaBaseRef = 1;	// base ref of the innermost level -> PS c1.y

// ---------------------------------------------------------------------------
// [TreeAlpha] bounded per-draw receipt
// ---------------------------------------------------------------------------
// Read-only, TREEALPHA_RECEIPT_DRAWS lines per session - the tree-side sibling
// of [BldBlack], so a black canopy can be attributed from the log alone:
//   ambRaw/c24 - buildingAmbient as stored, and the floored value the PS reads
//                from c24 (treeAlpha_ambient). TreeAlpha.hlsl rebuilds the
//                same floor, so a real mismatch here means the draw got a
//                different register than this upload (the PBR cb re-asserts
//                its own ambient after the bind - same value by construction).
//   texA       - min/avg/max alpha of the diffuse texture over a bounded 64x64
//                grid of the top mip, locked through D3D exactly like
//                buildingPipe.cpp's texture-alpha classifier. Compressed or
//                unsupported formats report the format and skip (the
//                [TACstat] line already covers those).
//   preA       - min/avg/max prelight alpha (the COLOR0.a source).
//   vcol~      - CPU mirror of the PS lighting (KEEP IN SYNC with
//                TreeAlpha.hlsl kConsoleFlat/kConsoleLift/kLuma) from the
//                average prelight rgb after the ambient floor.
//   final~     - vcol~ * average texture rgb when the texture decoded, vcol~
//                alone otherwise (flagged in the line).
#define TREEALPHA_RECEIPT_DRAWS 8

static float
treeAlpha_lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

// Raster -> D3D9 texture, format bpp and texel alpha are the shared readers in
// texalpha.cpp (UN4: this file used to carry its own copies).

// ---------------------------------------------------------------------------
// [TreeRoll] rolling 5 s window receipt for tree/foliage draws.
// ---------------------------------------------------------------------------
// The [TreeAlpha] per-draw lines above are a session cap of 8 and were all
// spent in one startup burst (04:34:26.906), so no tree/foliage material was
// named near the 04:35:13 magenta capture. This rolling window keeps the
// distinct texture names seen in the current 5 s window (fixed 8-slot ring,
// newest replaces oldest) and prints ONE compact line per window on the next
// tree draw. Bounded: <= 1 line / 5 s, <= 8 names, fixed storage. Diagnostic
// only.
//
// Foliage-edge speckle probe (tree-edge-speckle-analysis): each NEW entry also
// snapshots (once per distinct name+matA in a window, read-only) the state the
// cutout is judged by so the next run can tell a fixed-ref/mip erosion apart
// from a sampler or blend defect without guessing:
//   fmt/lv          D3D9 format + mip count of the material texture (level 0)
//   at=fn@ref       rw ALPHATESTFUNCTION / REF captured inside the TreeAlpha
//                   ref bracket (== the draw's test for TAC_FADED foliage)
//   bl=on/src/dst   rw VERTEXALPHAENABLE + SRCBLEND/DESTBLEND pair
//   zw              rw ZWRITEENABLE
//   smp=min/mag/mip/bias  device stage-0 sampler tuple at callback entry
//                   (min/mag/mip D3DTEXF_*, bias MIPMAPLODBIAS as float) -
//                   the tuple bldSetTexture's mip guard starts from.
enum {
	TREE_ROLL_SLOTS = 8,
	TREE_ROLL_WINDOW_MS = 5000,
	TREE_ROLL_NAME = 40
};
struct TreeRollEnt {
	char name[TREE_ROLL_NAME];
	unsigned int matA;
	int activePS;
	int fmt;		// D3DFORMAT level 0, 0 = unknown
	int levels;		// mip levels, 0 = unknown
	int rwFn;		// rw ALPHATESTFUNCTION
	int rwRef;		// rw ALPHATESTFUNCTIONREF
	int blendOn;		// rw VERTEXALPHAENABLE (blend enable)
	int srcBlend;		// rw SRCBLEND
	int dstBlend;		// rw DESTBLEND
	int zwrite;		// rw ZWRITEENABLE
	int sampMin;		// device stage-0 MINFILTER (-1 = unread)
	int sampMag;		// device stage-0 MAGFILTER
	int sampMip;		// device stage-0 MIPFILTER
	float mipBias;		// device stage-0 MIPMAPLODBIAS (float)
};
static TreeRollEnt s_treeRoll[TREE_ROLL_SLOTS];
static unsigned int s_treeRollNext = 0;
static unsigned int s_treeRollCount = 0;
static DWORD s_treeRollTick = 0;

static void
treeAlpha_rollFlush(void)
{
	if(s_treeRollCount == 0) return;
	char line[1280];
	size_t off = 0;
	line[0] = '\0';
	{
		int w = _snprintf(line, sizeof(line),
		                  "[TreeRoll] win_ms=%d n=%u profile=%d mul=%.3f ref=%.3f",
		                  TREE_ROLL_WINDOW_MS, s_treeRollCount, TreeAlpha_profile,
		                  treeAlpha_mul(), (float)s_alphaBaseRef * (1.0f/255.0f));
		if(w > 0) off = (size_t)w;
		if(off >= sizeof(line)) off = sizeof(line) - 1;
	}
	for(unsigned int i = 0; i < TREE_ROLL_SLOTS && off < sizeof(line); i++){
		const TreeRollEnt &e = s_treeRoll[i];
		if(!e.name[0]) continue;
		int w = _snprintf(line + off, sizeof(line) - off,
		                  " | tex='%s' matA=%u psBind=%d fmt=%d lv=%d "
		                  "at=%d@%d bl=%d:%d/%d zw=%d smp=%d/%d/%d/%.2f",
		                  e.name, e.matA, e.activePS, e.fmt, e.levels,
		                  e.rwFn, e.rwRef, e.blendOn, e.srcBlend, e.dstBlend,
		                  e.zwrite, e.sampMin, e.sampMag, e.sampMip, e.mipBias);
		if(w < 0) break;
		off += (size_t)w;
		if(off >= sizeof(line)){ off = sizeof(line) - 1; break; }
	}
	dbglog("%s", line);
	for(unsigned int i = 0; i < TREE_ROLL_SLOTS; i++)
		s_treeRoll[i].name[0] = '\0';
	s_treeRollNext = 0;
	s_treeRollCount = 0;
}

static void
treeAlpha_rollAdd(RpAtomic *atomic, RwTexture *tex, unsigned int matA)
{
	const DWORD now = GetTickCount();
	if(s_treeRollTick == 0){
		s_treeRollTick = now;
	}else if((DWORD)(now - s_treeRollTick) >= TREE_ROLL_WINDOW_MS){
		treeAlpha_rollFlush();
		s_treeRollTick = now;
	}
	const char *name = (tex && tex->name[0]) ? tex->name : (tex ? "(white)" : "(none)");
	for(unsigned int i = 0; i < TREE_ROLL_SLOTS; i++){
		const TreeRollEnt &e = s_treeRoll[i];
		if(e.name[0] && _stricmp(e.name, name) == 0 && e.matA == matA)
			return;
	}
	TreeRollEnt &e = s_treeRoll[s_treeRollNext];
	_snprintf(e.name, sizeof(e.name), "%s", name);
	e.name[sizeof(e.name) - 1] = '\0';
	e.matA = matA;
	e.activePS = TreeAlpha_Active(atomic) ? 1 : 0;

	// ---- one-shot draw-state snapshot for this distinct (name, matA) ----
	// Read-only and bounded to new entries only (<= 8 per 5 s window).
	// Texture format/mip count from level 0. Raster-type guard mirrors
	// treeAlpha_receiptDraw: non-texture rasters report 0/0.
	e.fmt = 0;
	e.levels = 0;
	RwRaster *ras = (tex && tex->raster) ? tex->raster : NULL;
	IDirect3DTexture9 *d3d = (ras && RwRasterGetType(ras) == rwRASTERTYPETEXTURE)
		? TexAlpha_RasterToD3DTex(ras) : NULL;
	if(d3d){
		D3DSURFACE_DESC desc = {};
		if(d3d->GetLevelDesc(0, &desc) == D3D_OK)
			e.fmt = (int)desc.Format;
		e.levels = (int)d3d->GetLevelCount();
	}
	// L1 rw state (pre-seeded so a failed Get never logs garbage). For the
	// TAC_FADED foliage draws the TAC policy leaves this test in place, so
	// fn/ref here are what the FFP alpha test runs with.
	int fn = -1, ref = -1, vtx = -1, src = -1, dst = -1, zw = -1;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &fn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &ref);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vtx);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dst);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zw);
	e.rwFn = fn; e.rwRef = ref; e.blendOn = vtx;
	e.srcBlend = src; e.dstBlend = dst; e.zwrite = zw;
	// L3 device stage-0 sampler tuple (the state bldSetTexture's mip guard
	// starts from, including any MIPMAPLODBIAS another pass left behind).
	e.sampMin = e.sampMag = e.sampMip = -1;
	e.mipBias = 0.0f;
	if(d3d9device){
		DWORD v = 0;
		if(SUCCEEDED(d3d9device->GetSamplerState(0, D3DSAMP_MINFILTER, &v)))
			e.sampMin = (int)v;
		if(SUCCEEDED(d3d9device->GetSamplerState(0, D3DSAMP_MAGFILTER, &v)))
			e.sampMag = (int)v;
		if(SUCCEEDED(d3d9device->GetSamplerState(0, D3DSAMP_MIPFILTER, &v)))
			e.sampMip = (int)v;
		if(SUCCEEDED(d3d9device->GetSamplerState(0, D3DSAMP_MIPMAPLODBIAS, &v))){
			union { DWORD u; float f; } bias;
			bias.u = v;
			e.mipBias = bias.f;
		}
	}

	s_treeRollNext = (s_treeRollNext + 1) % TREE_ROLL_SLOTS;
	if(s_treeRollCount < TREE_ROLL_SLOTS)
		s_treeRollCount++;
}

// ---------------------------------------------------------------------------
// [TreeAlphaBind] bounded distinct-texture receipt (first-N + on-change)
// ---------------------------------------------------------------------------
// One line per distinct foliage texture for the first N distinct tuples seen:
//   [TreeAlphaBind] tex=<name> tac=<n> profile=<n> psBind=<n> ref=<n> fmt=<f>
// tac = TAC class (texalpha.h), profile = TreeAlpha_profile, psBind =
// TreeAlpha_Active(atomic) (the bind the following draw takes), ref = raw
// base FFP ALPHAREF (integer, s_alphaBaseRef), fmt = D3DFORMAT of the
// material texture level 0 (0 = unknown).
//
// Why this is not a pure tuple-change log: the same foliage texture can
// legitimately alternate between two refs (1 <-> 100) or bind states within
// one frame (nested/mirrored cbs call ApplyAlphaRef per pass), and a tiny
// pure change-only cache then re-emits on every draw (4.5k lines/10 min for
// 22 textures in the 05:58 run). Each texture therefore keeps a small
// history of distinct tuples (TREEALPHA_BIND_TUPLES) keyed by name: the
// first sight of each tuple emits once, repeats (including A<->B
// oscillation) are silent. Beyond the history, further tuples collapse into
// a suppressed counter, reported in a <=1/10 s summary line so a late
// anomaly (psBind/tac/profile change) is still visible and bounded:
//   [TreeAlphaBind] summary win_ms=10000 emitted=<n> suppressed=<n>
//                    distinct=<n> last=tac/profile/psBind/ref
// Worst case per 10 min: 32 textures * 3 tuples = 96 + 60 summaries.
enum {
	TREEALPHA_BIND_SLOTS  = 32,
	TREEALPHA_BIND_NAME   = 40,
	TREEALPHA_BIND_TUPLES = 3,
	TREEALPHA_BIND_SUM_MS = 10000
};
struct TreeAlphaBindTup {
	int tac;
	int profile;
	int psBind;
	int ref;
};
struct TreeAlphaBindEnt {
	char name[TREEALPHA_BIND_NAME];
	int  fmt;
	TreeAlphaBindTup tup[TREEALPHA_BIND_TUPLES];
	int  ntup;
	unsigned int emitted;
	unsigned int suppressed;
	bool used;
};
static TreeAlphaBindEnt s_treeAlphaBind[TREEALPHA_BIND_SLOTS];
static unsigned int s_treeAlphaBindNext = 0;
static DWORD s_treeAlphaBindSumTick = 0;
static unsigned int s_treeAlphaBindSumSup = 0;
static unsigned int s_treeAlphaBindTotal = 0;
static int s_treeAlphaBindLastSup[4] = { 0, 0, 0, 0 };

static int
treeAlpha_bindFmt(RwTexture *tex)
{
	RwRaster *ras = (tex && tex->raster) ? tex->raster : NULL;
	IDirect3DTexture9 *d3d = (ras && RwRasterGetType(ras) == rwRASTERTYPETEXTURE)
		? TexAlpha_RasterToD3DTex(ras) : NULL;
	D3DSURFACE_DESC desc = {};
	if(d3d && d3d->GetLevelDesc(0, &desc) == D3D_OK)
		return (int)desc.Format;
	return 0;
}

static void
treeAlpha_bindSummary(DWORD now)
{
	if(s_treeAlphaBindSumTick == 0){
		s_treeAlphaBindSumTick = now;
		return;
	}
	if((DWORD)(now - s_treeAlphaBindSumTick) < TREEALPHA_BIND_SUM_MS)
		return;
	s_treeAlphaBindSumTick = now;
	if(s_treeAlphaBindSumSup == 0) return;
	unsigned int distinct = 0;
	for(unsigned int i = 0; i < TREEALPHA_BIND_SLOTS; i++)
		if(s_treeAlphaBind[i].used) distinct++;
	dbglog("[TreeAlphaBind] summary win_ms=%d emitted=%u suppressed=%u "
	       "distinct=%u last=tac%d/profile%d/psBind%d/ref%d",
	       TREEALPHA_BIND_SUM_MS, s_treeAlphaBindTotal, s_treeAlphaBindSumSup,
	       distinct, s_treeAlphaBindLastSup[0], s_treeAlphaBindLastSup[1],
	       s_treeAlphaBindLastSup[2], s_treeAlphaBindLastSup[3]);
	s_treeAlphaBindSumSup = 0;
}

static void
treeAlpha_bindReceipt(RpAtomic *atomic, int baseRef)
{
	RwTexture *tex = treeAlpha_firstTexture(atomic);
	const char *name = (tex && tex->name[0]) ? tex->name
		: (tex ? "(white)" : "(none)");
	const int tac = treeAlpha_tacClass(atomic);
	const int profile = TreeAlpha_profile;
	const int psBind = TreeAlpha_Active(atomic) ? 1 : 0;
	const int ref = baseRef;

	treeAlpha_bindSummary((DWORD)GetTickCount());

	TreeAlphaBindEnt *found = NULL;
	for(unsigned int i = 0; i < TREEALPHA_BIND_SLOTS; i++){
		TreeAlphaBindEnt &e = s_treeAlphaBind[i];
		if(e.used && _stricmp(e.name, name) == 0){ found = &e; break; }
	}
	if(found == NULL){
		found = &s_treeAlphaBind[s_treeAlphaBindNext];
		s_treeAlphaBindNext = (s_treeAlphaBindNext + 1) % TREEALPHA_BIND_SLOTS;
		if(found->used)
			s_treeAlphaBindSumSup += found->suppressed;
		_snprintf(found->name, sizeof(found->name), "%s", name);
		found->name[sizeof(found->name) - 1] = '\0';
		found->fmt = treeAlpha_bindFmt(tex);
		found->ntup = 0;
		found->emitted = 0;
		found->suppressed = 0;
		found->used = true;
	}
	TreeAlphaBindEnt &e = *found;
	for(int i = 0; i < e.ntup; i++){
		const TreeAlphaBindTup &t = e.tup[i];
		if(t.tac == tac && t.profile == profile && t.psBind == psBind
		   && t.ref == ref)
			return;	// already reported this distinct tuple: silent
	}
	if(e.ntup < TREEALPHA_BIND_TUPLES){
		TreeAlphaBindTup &t = e.tup[e.ntup++];
		t.tac = tac; t.profile = profile; t.psBind = psBind; t.ref = ref;
		e.emitted++;
		s_treeAlphaBindTotal++;
		if(e.suppressed > 0){
			dbglog("[TreeAlphaBind] tex=%s tac=%d profile=%d psBind=%d "
			       "ref=%d fmt=%d sup=%u",
			       e.name, tac, profile, psBind, ref, e.fmt, e.suppressed);
			e.suppressed = 0;
		}else{
			dbglog("[TreeAlphaBind] tex=%s tac=%d profile=%d psBind=%d "
			       "ref=%d fmt=%d",
			       e.name, tac, profile, psBind, ref, e.fmt);
		}
		return;
	}
	// Tuple history full: count, keep last tuple for the next summary.
	e.suppressed++;
	s_treeAlphaBindSumSup++;
	s_treeAlphaBindLastSup[0] = tac;
	s_treeAlphaBindLastSup[1] = profile;
	s_treeAlphaBindLastSup[2] = psBind;
	s_treeAlphaBindLastSup[3] = ref;
}

static void
treeAlpha_receiptDraw(RpAtomic *atomic)
{
	RpGeometry *g = atomic ? atomic->geometry : NULL;
	const RwRGBA *pre = (g && (g->flags & rpGEOMETRYPRELIT))
		? RpGeometryGetPreLightColors(g) : NULL;
	RpMaterial *m = (g && g->matList.numMaterials > 0)
		? g->matList.materials[0] : NULL;
	RwTexture *tex = m ? m->texture : NULL;
	RwRaster *ras = (tex && tex->raster) ? tex->raster : NULL;
	// Rolling window runs for every tree draw, independent of the 8-line cap.
	treeAlpha_rollAdd(atomic, tex, m ? (unsigned)m->color.alpha : 0u);
	static int drawn = 0;
	if(drawn >= TREEALPHA_RECEIPT_DRAWS) return;
	drawn++;

	// Prelight stats (COLOR0 source in every VS bound with this PS).
	int preN = 0, preAmin = 255, preAmax = 0;
	float preAsum = 0.0f, preR = 0.0f, preG = 0.0f, preB = 0.0f;
	if(pre && g){
		for(int i = 0; i < g->numVertices; i++){
			const RwRGBA &c = pre[i];
			if(c.alpha < preAmin) preAmin = c.alpha;
			if(c.alpha > preAmax) preAmax = c.alpha;
			preAsum += (float)c.alpha;
			preR += (float)c.red; preG += (float)c.green; preB += (float)c.blue;
			preN++;
		}
	}

	// Diffuse texture stats (bounded grid of the top mip).
	int texN = 0, texAmin = 255, texAmax = 0, texW = 0, texH = 0;
	float texAsum = 0.0f, texR = 0.0f, texG = 0.0f, texB = 0.0f;
	D3DFORMAT texFmt = D3DFMT_UNKNOWN;
	const char *texDec = ras ? "no-d3d" : "no-tex";
	IDirect3DTexture9 *d3d = (ras && RwRasterGetType(ras) == rwRASTERTYPETEXTURE)
		? TexAlpha_RasterToD3DTex(ras) : NULL;
	D3DSURFACE_DESC desc = {};
	if(d3d && d3d->GetLevelDesc(0, &desc) == D3D_OK
	   && desc.Width > 0 && desc.Height > 0){
		texW = (int)desc.Width; texH = (int)desc.Height; texFmt = desc.Format;
		const int bpp = TexAlpha_FormatBpp(desc.Format);
		texDec = bpp ? "lock-fail" : "skip-fmt";
		D3DLOCKED_RECT lr;
		if(bpp && d3d->LockRect(0, &lr, NULL, D3DLOCK_READONLY) == D3D_OK && lr.pBits){
			texDec = "ok";
			const unsigned char *base = (const unsigned char*)lr.pBits;
			const int pitch = (int)lr.Pitch;
			const int stepX = texW > 64 ? texW / 64 : 1;
			const int stepY = texH > 64 ? texH / 64 : 1;
			const bool rgb32 = (desc.Format == D3DFMT_A8R8G8B8 ||
			                    desc.Format == D3DFMT_X8R8G8B8);
			for(int y = 0; y < texH; y += stepY)
				for(int x = 0; x < texW; x += stepX){
					const unsigned char *p = base + (size_t)y * pitch + (size_t)x * bpp;
					const int a = TexAlpha_TexelAlpha(desc.Format, p);
					if(a < texAmin) texAmin = a;
					if(a > texAmax) texAmax = a;
					texAsum += (float)a;
					if(rgb32){ texB += p[0]; texG += p[1]; texR += p[2]; }
					texN++;
				}
			d3d->UnlockRect(0);
		}
	}

	// CPU mirror of the PS lighting (see KEEP IN SYNC above).
	RwRGBAReal amb = treeAlpha_ambient();
	float vcR = 0.0f, vcG = 0.0f, vcB = 0.0f;
	if(preN > 0){
		const float inv = 1.0f / (255.0f * (float)preN);
		float r = preR * inv, gr = preG * inv, b = preB * inv;
		const float lum = 0.299f*r + 0.587f*gr + 0.114f*b;	// kLuma (Rec.601)
		r  = treeAlpha_lerp(r,  lum, 0.50f);	// kConsoleFlat
		gr = treeAlpha_lerp(gr, lum, 0.50f);
		b  = treeAlpha_lerp(b,  lum, 0.50f);
		r  = treeAlpha_lerp(r,  1.0f, 0.15f);	// kConsoleLift
		gr = treeAlpha_lerp(gr, 1.0f, 0.15f);
		b  = treeAlpha_lerp(b,  1.0f, 0.15f);
		vcR = max(min(r,  1.0f), amb.red);	// saturate(max(., c24))
		vcG = max(min(gr, 1.0f), amb.green);
		vcB = max(min(b,  1.0f), amb.blue);
	}
	float fR = vcR, fG = vcG, fB = vcB;
	const bool texRgb = texN > 0 && (texR + texG + texB) > 0.0f;
	if(texRgb){
		const float inv = 1.0f / (255.0f * (float)texN);
		fR = vcR * texR * inv;
		fG = vcG * texG * inv;
		fB = vcB * texB * inv;
	}

	dbglog("[TreeAlpha] draw=%d/%d psBind=%d profile=%d mul=%.3f ref=%.3f "
	       "ambRaw=(%.3f,%.3f,%.3f) c24=(%.3f,%.3f,%.3f) "
	       "tex='%s' ras=%p %dx%d fmt=%d dec=%s texA=%d/%.1f/%d "
	       "preA=%d/%.1f/%d matA=%u preAvg=(%.1f,%.1f,%.1f) "
	       "vcol~=(%.3f,%.3f,%.3f) final~=(%.3f,%.3f,%.3f)%s",
	       drawn, TREEALPHA_RECEIPT_DRAWS,
	       TreeAlpha_Active(atomic) ? 1 : 0, TreeAlpha_profile,
	       treeAlpha_mul(), (float)s_alphaBaseRef * (1.0f/255.0f),
	       buildingAmbient.red, buildingAmbient.green, buildingAmbient.blue,
	       amb.red, amb.green, amb.blue,
	       (tex && tex->name[0]) ? tex->name : "(none)", (void*)ras,
	       texW, texH, (int)texFmt, texDec,
	       texN ? texAmin : -1, texN ? texAsum / (float)texN : 0.0f,
	       texN ? texAmax : -1,
	       preN ? preAmin : -1, preN ? preAsum / (float)preN : 0.0f,
	       preN ? preAmax : -1,
	       m ? (unsigned)m->color.alpha : 0u,
	       preN ? preR / (float)preN : 0.0f,
	       preN ? preG / (float)preN : 0.0f,
	       preN ? preB / (float)preN : 0.0f,
	       vcR, vcG, vcB, fR, fG, fB,
	       texRgb ? "" : " (final=vcol: tex rgb not decoded)");
}

// main.cpp grassRenderCallback convention: pre-seeded snapshot, sanitised
// range, restored on exit. The caller has already snapshotted `baseRef` through
// buildingPipe_saveRenderState, so the restore path here only has to undo what
// THIS function pushed.
//
// Scaling direction: FF gates on `saturate(tex.a * alphamul) >= ref`. The PS
// emits the unscaled alpha (so the FFP blend path keeps today's translucency)
// and the CPU moves the fixed-function ref instead - same inequality, one
// threshold, both halves agreeing (see TreeAlpha.hlsl).
void
TreeAlpha_ApplyAlphaRef(RpAtomic *atomic, int baseRef)
{
	// Record the level BEFORE any early-out: TreeAlpha_Upload reads
	// s_alphaBaseRef even when nothing was pushed.
	s_alphaBaseRef = baseRef;
	int level = s_alphaDepth++;
	TreeAlphaRefFrame *frame = level < TREEALPHA_MAX_DEPTH
		? &s_alphaFrames[level] : NULL;
	if(frame){
		frame->baseRef = baseRef;
		frame->pushed  = false;
	}
	if(!treeAlpha_isAlphaActive(atomic)) return;

	// Q28: texel size for the mip boost register (c1.w), read before the
	// receipts so the first [TreeAlphaMip] line carries the upload value.
	s_treeAlphaTexSize = treeAlpha_mipTexSize(atomic);

	treeAlpha_gateReceipt(atomic);
	treeAlpha_bindReceipt(atomic, baseRef);
	treeAlpha_receiptLightingInputs(atomic);
	treeAlpha_receiptDraw(atomic);

	float mul = treeAlpha_mul();
	if(mul == 1.0f) return;		// exact no-op: nothing to push, nothing to undo

	int ref = treeAlpha_clampRef((int)((float)baseRef / mul + 0.5f));
	if(ref == baseRef) return;	// rounded back to the base: nothing to push

	if(frame == NULL) return;	// depth overflow: never push what Restore can't undo
	frame->pushed = true;
	treeAlpha_pushRef(ref);
}

void
TreeAlpha_RestoreAlphaRef(void)
{
	if(s_alphaDepth <= 0) return;
	int level = --s_alphaDepth;
	if(level >= TREEALPHA_MAX_DEPTH) return;	// overflow level: nothing was pushed
	TreeAlphaRefFrame &frame = s_alphaFrames[level];
	if(frame.pushed) treeAlpha_pushRef(frame.baseRef);
	s_alphaBaseRef = level > 0 ? s_alphaFrames[level-1].baseRef : frame.baseRef;
}

// [TreeAlphaCfg] bounded distinct-tuple receipt: proves the PS sees the same
// c0.x/c1/c24 tuple the CPU intended. c0.x is owned by the calling building
// pipe, so it is read back from the device ONLY when a line is emitted (the
// GetPixelShaderConstantF call never runs steady-state).
//
// Why not pure once-on-change: `ref` alternates between two values per frame
// (nested/mirrored cbs) and c24 amb drifts every frame with the timecycle, so
// exact float equality logged every draw (8.2k lines/10 min in the 05:58 run).
// Quantised (mul 1e-2, ref 1e-3, amb 1/16) tuples are matched against a small
// emitted history, then rate-limited (TREEALPHA_CFG_MIN_MS) and capped
// (TREEALPHA_CFG_MAX_EMIT); anything not emitted is counted and reported in a
// <=1/10 s summary carrying the last suppressed tuple (so a bind=0 anomaly is
// never invisible). Worst case per 10 min: 32 emitted + 60 summaries.
// bind = PS handle present (bind gate's first condition); anom flags bind=0
// or an unset/zero c0.x (the expected predicted-color scales are 1.0 or
// 255/128).
enum {
	TREEALPHA_CFG_HIST     = 4,
	TREEALPHA_CFG_MAX_EMIT = 32,
	TREEALPHA_CFG_MIN_MS   = 300,
	TREEALPHA_CFG_SUM_MS   = 10000
};
struct TreeAlphaCfgTup {
	int qmul, qref, qR, qG, qB;
	int bind, pipe, mod;
};
static int
treeAlpha_cfgQ(float v, float scale)
{
	return (int)(v * scale + (v >= 0.0f ? 0.5f : -0.5f));
}
static void
treeAlpha_cfgReceipt(float mul, float ref, float ambR, float ambG, float ambB,
                     int bind)
{
	static bool  have = false;
	static TreeAlphaCfgTup hist[TREEALPHA_CFG_HIST];
	static int   histNext = 0, histCount = 0;
	static unsigned int emitted = 0, sumSup = 0;
	static DWORD lastEmit = 0, sumTick = 0;
	static float lastSup[6];
	const int pipe = config ? config->buildingPipe : -1;
	const int mod  = config ? (int)config->ps2ModulateBuilding : -1;
	const DWORD now = (DWORD)GetTickCount();

	TreeAlphaCfgTup cur;
	cur.qmul = treeAlpha_cfgQ(mul, 100.0f);
	cur.qref = treeAlpha_cfgQ(ref, 1000.0f);
	cur.qR = treeAlpha_cfgQ(ambR, 16.0f);
	cur.qG = treeAlpha_cfgQ(ambG, 16.0f);
	cur.qB = treeAlpha_cfgQ(ambB, 16.0f);
	cur.bind = bind; cur.pipe = pipe; cur.mod = mod;

	for(int i = 0; i < histCount; i++){
		const TreeAlphaCfgTup &h = hist[i];
		if(h.qmul == cur.qmul && h.qref == cur.qref && h.qR == cur.qR
		   && h.qG == cur.qG && h.qB == cur.qB && h.bind == cur.bind
		   && h.pipe == cur.pipe && h.mod == cur.mod)
			return;	// already reported (incl. A<->B oscillation)
	}
	if(sumTick == 0) sumTick = now;
	if((DWORD)(now - sumTick) >= TREEALPHA_CFG_SUM_MS){
		sumTick = now;
		if(sumSup > 0){
			dbglog("[TreeAlphaCfg] summary win_ms=%d emitted=%u suppressed=%u "
			       "last=c1(%.3f,%.3f) c24=(%.3f,%.3f,%.3f) bind=%d",
			       TREEALPHA_CFG_SUM_MS, emitted, sumSup,
			       lastSup[0], lastSup[1], lastSup[2], lastSup[3],
			       lastSup[4], (int)lastSup[5]);
			sumSup = 0;
		}
	}

	const bool canEmit = emitted < TREEALPHA_CFG_MAX_EMIT
		&& (!have || (DWORD)(now - lastEmit) >= TREEALPHA_CFG_MIN_MS);
	if(!canEmit){
		// Suppressed: do NOT add to history so it can still be reported once
		// the window/cap allows; counted for the summary instead.
		sumSup++;
		lastSup[0] = mul; lastSup[1] = ref;
		lastSup[2] = ambR; lastSup[3] = ambG; lastSup[4] = ambB;
		lastSup[5] = (float)bind;
		return;
	}
	have = true;
	lastEmit = now;
	hist[histNext] = cur;
	histNext = (histNext + 1) % TREEALPHA_CFG_HIST;
	if(histCount < TREEALPHA_CFG_HIST) histCount++;
	emitted++;

	float c0x = 0.0f;
	if(d3d9device){
		float c0[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		if(SUCCEEDED(d3d9device->GetPixelShaderConstantF(0, c0, 1)))
			c0x = c0[0];
	}
	const int anom = (bind == 0 || c0x <= 0.0f) ? 1 : 0;
	if(sumSup > 0){
		dbglog("[TreeAlphaCfg] c0.x=%.3f c1=(%.3f,%.3f) c24=(%.3f,%.3f,%.3f) "
		       "bind=%d anom=%d sup=%u",
		       c0x, mul, ref, ambR, ambG, ambB, bind, anom, sumSup);
		sumSup = 0;
	}else{
		dbglog("[TreeAlphaCfg] c0.x=%.3f c1=(%.3f,%.3f) c24=(%.3f,%.3f,%.3f) "
		       "bind=%d anom=%d",
		       c0x, mul, ref, ambR, ambG, ambB, bind, anom);
	}
}

// [TreeAlphaMip] bounded distinct-tuple receipt (Q28, on change).
// One line per distinct (key, c1.w, profile, pipe, legacy) tuple, max
// TREEALPHA_MIP_MAX_EMIT lines per session; further tuples collapse into a
// <=1/10 s summary line so a flip/oscillation is still visible and bounded.
// Records what the PS is actually fed: c1.w = texel scale (0 = boost off) and
// the CPU mirrors of TreeAlpha.hlsl kMipBoost/kMipBoostMax.
enum {
	TREEALPHA_MIP_HIST     = 4,
	TREEALPHA_MIP_MAX_EMIT = 32,
	TREEALPHA_MIP_SUM_MS   = 10000
};
struct TreeAlphaMipTup {
	int key, qc1w, profile, pipe, legacy;
};
static void
treeAlpha_mipReceipt(int key, float c1w)
{
	static TreeAlphaMipTup hist[TREEALPHA_MIP_HIST];
	static int   histNext = 0, histCount = 0;
	static unsigned int emitted = 0, sumSup = 0;
	static DWORD sumTick = 0;
	static TreeAlphaMipTup lastSup = { 0, 0, 0, 0, 0 };
	const int profile = TreeAlpha_profile;
	const int pipe = config ? config->buildingPipe : -1;
	const int legacy = (config && config->legacyFaithful) ? 1 : 0;
	const DWORD now = (DWORD)GetTickCount();

	TreeAlphaMipTup cur;
	cur.key = key;
	cur.qc1w = treeAlpha_cfgQ(c1w, 1.0f);
	cur.profile = profile; cur.pipe = pipe; cur.legacy = legacy;

	for(int i = 0; i < histCount; i++){
		const TreeAlphaMipTup &h = hist[i];
		if(h.key == cur.key && h.qc1w == cur.qc1w
		   && h.profile == cur.profile && h.pipe == cur.pipe
		   && h.legacy == cur.legacy)
			return;	// already reported (incl. A<->B oscillation)
	}
	if(sumTick == 0) sumTick = now;
	if((DWORD)(now - sumTick) >= TREEALPHA_MIP_SUM_MS){
		sumTick = now;
		if(sumSup > 0){
			dbglog("[TreeAlphaMip] summary win_ms=%d emitted=%u "
			       "suppressed=%u last=key%d/c1w%d/profile%d/pipe%d/legacy%d",
			       TREEALPHA_MIP_SUM_MS, emitted, sumSup,
			       lastSup.key, lastSup.qc1w, lastSup.profile,
			       lastSup.pipe, lastSup.legacy);
			sumSup = 0;
		}
	}
	if(emitted >= TREEALPHA_MIP_MAX_EMIT){
		sumSup++;
		lastSup = cur;
		return;
	}
	hist[histNext] = cur;
	histNext = (histNext + 1) % TREEALPHA_MIP_HIST;
	if(histCount < TREEALPHA_MIP_HIST) histCount++;
	emitted++;
	const int on = (key && !legacy && c1w > 0.0f && profile < 2) ? 1 : 0;
	dbglog("[TreeAlphaMip] key=%d on=%d legacy=%d pipe=%d profile=%d "
	       "texSize=%.0f c1.w=%.0f boost=%.2f/max%.2f",
	       key, on, legacy, pipe, profile, s_treeAlphaTexSize, c1w,
	       TREEALPHA_MIP_BOOST, TREEALPHA_MIP_BOOST_MAX);
}

void
TreeAlpha_Upload(void)
{
	const float mul = treeAlpha_mul();
	// The PS clip gate uses the ORIGINAL ref: it scales the alpha, the CPU
	// scaled the FFP ref, both must compare against the same threshold.
	const float ref = (float)s_alphaBaseRef * (1.0f/255.0f);

	// Same ambient the PBR building path uploads (see treeAlpha_ambient):
	// GetTimecycleAmbientPBR via buildingAmbient, guarded exactly like
	// bldFloorAmbient so the canopy can never be the darkest surface in the
	// frame just because it took an unfloored copy of the global.
	const RwRGBAReal amb = treeAlpha_ambient();

	// Q28 treeAlphaMipBoost: c1.w = material texture texel size (px) only when
	// the boost is on AND the AUTO branch can consumer it (profile < 2; the
	// AUTO branch is the only one that reads c1.w). Everything else - default
	// key 0, legacyFaithful, Console (which binds OPAQUE/CUTOUT/non-foliage
	// trees in every pipe), PS2/Xbox (auto branch never binds there) - keeps
	// c1.w = 0.0f, byte-identical to the pre-Q28 upload.
	const int mipKey = config ? config->treeAlphaMipBoost : 0;
	float c1w = 0.0f;
	if(treeAlpha_mipOn() && TreeAlpha_profile < 2 && s_treeAlphaTexSize > 0.0f)
		c1w = s_treeAlphaTexSize;
	treeAlpha_mipReceipt(mipKey, c1w);

	treeAlpha_cfgReceipt(mul, ref, amb.red, amb.green, amb.blue,
	                     treeAlphaPS ? 1 : 0);
	if(!treeAlphaPS) return;

	float c1[4];
	c1[0] = mul;
	c1[1] = ref;
	c1[2] = (float)TreeAlpha_profile;	// PS lighting branch select:
						// >=1.5 Console, <1.5 auto soft-cutout
	c1[3] = c1w;	// Q28 mip texel scale: 0 = boost off (default).
	RwD3D9SetPixelShaderConstant(1, c1, 1);

	// NIGHT DISTANCE DIM (docs/reports/tree-night-brightness.md): c0.y carries
	// the day/night weight (CCustomBuildingDNPipeline__m_fDNBalanceParam, 0 =
	// day .. 1 = night). TreeAlpha.hlsl multiplies the minified-card lighting
	// by lerp(1, kNightFarDim, saturate(mipLod) * saturate(c0.y)): day and
	// near cards stay byte-identical (c0.y == 0 / mipLod == 0 -> no op).
	// c0.x is the calling pipe's colorScale (NOT ours): read the register
	// back and preserve it. A failed read skips the write, so c0.y stays 0
	// and the dim is simply off - never a wrong colorScale. The building
	// dedupe cache (bldSetPSConst) then holds {cs,0,0,0} while the device has
	// {cs,b,0,0}; every PS that can be bound here reads c0.x only (the
	// simple/PS2/Xbox contract; main_building reads no c0 at all), and the
	// next tree bind re-uploads b, so the stale .y is inert.
	{
		float c0[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		if(d3d9device &&
		   SUCCEEDED(d3d9device->GetPixelShaderConstantF(0, c0, 1))){
			float b = CCustomBuildingDNPipeline__m_fDNBalanceParam;
			if(!(b >= 0.0f)) b = 0.0f;	// NaN guard (same as setDnParams)
			if(b > 1.0f) b = 1.0f;
			c0[1] = b;	// .y = night weight; .x = colorScale preserved
			c0[2] = 0.0f;
			c0[3] = 0.0f;
			RwD3D9SetPixelShaderConstant(0, c0, 1);
		}
	}

	// c24=0 audit: this is the ONLY c24 writer for the tree PS and it runs
	// immediately before every bind (buildingPipe_bindTreeAlpha), so no
	// config binds with c24=0 - even before CustomBuildingPipeline__Update
	// ever ran (buildingAmbient = {0,0,0}) the floor lifts it to 0.02 luma.
	// The PBR cb re-asserts its own c24 right after the bind
	// (buildingPipe.cpp, ambientPS) with the SAME floored value, and
	// TreeAlpha.hlsl rebuilds the floor in the PS as well, so a stale or
	// zeroed register can no longer black out the canopy.
	float c24[4] = { amb.red, amb.green, amb.blue, 0.0f };
	RwD3D9SetPixelShaderConstant(24, c24, 1);
}
