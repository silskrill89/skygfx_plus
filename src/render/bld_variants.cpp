#include "bld_variants.h"
#include "bld_material.h"
#include "bld_receipts.h"
#include "brdfLibrary.h"	// SurfaceType enum / TexInfo surfaceType helpers
#include "treeWind.h"		// TreeAlpha_ActiveMaterial / TreeWind_IsTreeAtomic

// Q24: terrain-class surfaceType set (SA ground / grass / procedural vegetation
// / sand / dirt-mud / rock, brdfLibrary.h SurfaceType order). Building walls,
// interiors, wood, metal, glass, plastic and vehicle classes are NOT terrain.
static bool
bldSplatSurfaceIsTerrain(int st)
{
	return st >= (int)SURFACE_TARMAC && st <= (int)SURFACE_P_DESERTROCKS;
}

// Q24: resolve the cached TexInfo surfaceType with null/invalid guards, then
// fall back to the existing texdb cache helper and the world name classifier.
static int
bldSplatResolveSurfaceType(const TexInfo *texinfo, RwTexture *diffuse)
{
	if(!texinfo)
		return 0;
	int st = (int)texinfo->surfaceType;
	if(st > 0 && st < NUM_SURFACE_TYPES)
		return st;
	const char *name = NULL;
	if(diffuse && diffuse->name[0])
		name = diffuse->name;
	else if(texinfo->name && texinfo->name[0])
		name = texinfo->name;
	if(!name)
		return 0;
	int cached = TexDbGetCachedSurfaceType(diffuse, name);
	if(cached > 0 && cached < NUM_SURFACE_TYPES)
		return cached;
	int byName = ClassifySurfaceTypeByName(name);
	if(byName > 0 && byName < NUM_SURFACE_TYPES)
		return byName;
	return 0;
}


// ---- Pattern-breakup (de-tile) natural-ground allowance ---------------
// De-tiling is only for tileable natural ground (grass / dirt / sand / mud /
// woodland): roads, tarmac, pavement, concrete, fences/wood, rock, brick,
// walls and roofs have recognisable structure that UV-warp/zone-blend would
// smear. Deny by name first, then require an allowed SurfaceType range;
// unknown is fail-closed (0 -> shader identity early-out).
static bool bldDetileNameHas(const char *hay, const char *needle)
{
    if(!hay || !needle || !*needle) return false;
    for(const char *p = hay; *p; ++p){
        const char *a = p, *b = needle;
        while(*a && *b){
            char ca = *a, cb = *b;
            if(ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if(cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
            if(ca != cb) break;
            ++a; ++b;
        }
        if(!*b) return true;
    }
    return false;
}

static bool bldDetileSurfaceAllowed(const TexInfo *texinfo, RwTexture *diffuse)
{
    if(!texinfo) return false;
    const char *n1 = texinfo->name[0] ? texinfo->name : NULL;
    const char *n2 = (texinfo->detail && texinfo->detail->name[0]) ? texinfo->detail->name : NULL;
    const char *n3 = (diffuse && diffuse->name[0]) ? diffuse->name : NULL;
    static const char *const deny[] = {
        "road", "tarmac", "asphalt", "pavement", "concrete", "sidewalk", "kerb", "curb",
        "fence", "wood", "bark", "brick", "stone", "rock", "tile", "wall", "roof",
        "stair", "metal", "rail", "grate", "manhole", "plank", "log"
    };
    for(size_t i = 0; i < sizeof(deny)/sizeof(deny[0]); i++){
        if(bldDetileNameHas(n1, deny[i]) || bldDetileNameHas(n2, deny[i]) || bldDetileNameHas(n3, deny[i]))
            return false;
    }
    const int st = bldSplatResolveSurfaceType(texinfo, diffuse);
    if(st > 0 && st < NUM_SURFACE_TYPES){
        if(st >= (int)SURFACE_GRASS_SHORT_LUSH && st <= (int)SURFACE_CORNFIELD) return true;
        if(st >= (int)SURFACE_P_GRASS_SHORT && st <= (int)SURFACE_P_CORNFIELD) return true;
        if(st >= (int)SURFACE_SAND_DEEP && st <= (int)SURFACE_P_SANDBEACH && st != (int)SURFACE_CONCRETE_BEACH) return true;
        if(st >= (int)SURFACE_DIRT && st <= (int)SURFACE_P_DIRTROCKY) return true;
        if(st == (int)SURFACE_P_RUBBLE || st == (int)SURFACE_P_WASTEGROUND) return true;
        return false;
    }
    static const char *const allow[] = {
        "grass", "lawn", "dirt", "sand", "soil", "mud", "meadow", "woodland", "forest", "rubble", "field", "earth"
    };
    for(size_t i = 0; i < sizeof(allow)/sizeof(allow[0]); i++){
        if(bldDetileNameHas(n1, allow[i]) || bldDetileNameHas(n2, allow[i]) || bldDetileNameHas(n3, allow[i]))
            return true;
    }
    return false;
}

// Foliage/veg/bark/cards must never take the terrain detail splat: they
// either belong to the tree-alpha path or should render as regular PBR.
// Name/surface guards catch leaves whose TreeAlpha_ActiveMaterial() is false
// (profile < 2, TAC not FADED, etc.) so Detail_Grass/detail multiply cannot
// tint them yellow. Ground grass/sand/dirt/rock remain eligible.
static bool
bldSplatRejectFoliageVeg(const TexInfo *texinfo, RwTexture *diffuse, RpAtomic *atomic, RpMaterial *material)
{
	if(atomic && material && TreeAlpha_ActiveMaterial(atomic, material))
		return true;
	if(atomic && TreeWind_IsTreeAtomic(atomic))
		return true;

	const char *n1 = texinfo && texinfo->name[0] ? texinfo->name : NULL;
	const char *n2 = (texinfo && texinfo->detail && texinfo->detail->name[0]) ? texinfo->detail->name : NULL;
	const char *n3 = (diffuse && diffuse->name[0]) ? diffuse->name : NULL;
	static const char *const deny[] = {
		"leaf", "leaves", "tree", "palm", "fern", "ivy", "bush", "shrub",
		"hedge", "bark", "trunk", "twig", "branch", "veg", "plant", "flower",
		"petal", "reed", "cane", "kelp", "seaweed", "foliage", "pine", "cedar",
		"redwood", "willow", "maple", "oak", "fir", "conifer", "spruce",
		"grasslod", "newtree", "kbtree", "sm_des_bush", "agave"
	};
	for(size_t i = 0; i < sizeof(deny)/sizeof(deny[0]); i++){
		if(bldDetileNameHas(n1, deny[i]) || bldDetileNameHas(n2, deny[i]) || bldDetileNameHas(n3, deny[i]))
			return true;
	}

	const int st = bldSplatResolveSurfaceType(texinfo, diffuse);
	if(st == (int)SURFACE_HEDGE)
		return true;
	// Procedural vegetation/bush/woodland/forest/cactus/flower/corn/roadside.
	// Ground grass (P_GRASS_SHORT..P_GRASSROCKY) stays before this range.
	if(st >= (int)SURFACE_P_GRASSSMALLTREES && st <= (int)SURFACE_P_ROADSIDEDES)
		return true;
	return false;
}

// Q24 [BldSplat] bounded receipt: one line per distinct (name, detail, tile,
// reason) tuple, cap 32 per process; further tuples are counted and summarised
// by at most ONE [BldSplatOvf] line per 5 s window. Fixed storage, bounded
// copies, no allocation. reason=noSurfaceGate when the key is 0 (today) and
// reason=terrainOnly when the terrain surfaceType gate accepted the mesh.
enum {
	BLD_SPLAT_TERR_CAP = 32,
	BLD_SPLAT_TERR_SLOTS = 32,
	BLD_SPLAT_TERR_WIN_MS = 5000,
	BLD_SPLAT_TERR_NAME = 32
};
struct BldSplatTerrSeen {
	char name[BLD_SPLAT_TERR_NAME];
	char detail[BLD_SPLAT_TERR_NAME];
	int tile;
	int terrainOnly;
};
static BldSplatTerrSeen s_splatTerrSeen[BLD_SPLAT_TERR_SLOTS];
static int s_splatTerrPrinted = 0;
static unsigned s_splatTerrDropped = 0;
static DWORD s_splatTerrOvfTick = 0;

static void
bldSplatTerrainReceipt(const char *texName, const char *detailName, int detailTile,
                       int terrainOnly)
{
	const char *name = (texName && texName[0]) ? texName : "(none)";
	const char *detail = (detailName && detailName[0]) ? detailName : "(none)";
	const char *reason = terrainOnly ? "terrainOnly" : "noSurfaceGate";
	for(int i = 0; i < s_splatTerrPrinted; i++){
		const BldSplatTerrSeen &e = s_splatTerrSeen[i];
		if(e.tile == detailTile && e.terrainOnly == terrainOnly &&
		   _stricmp(e.name, name) == 0 && _stricmp(e.detail, detail) == 0)
			return;
	}
	if(s_splatTerrPrinted >= BLD_SPLAT_TERR_CAP){
		s_splatTerrDropped++;
		const DWORD now = GetTickCount();
		if(s_splatTerrOvfTick == 0 ||
		   (DWORD)(now - s_splatTerrOvfTick) >= BLD_SPLAT_TERR_WIN_MS){
			dbglog("[BldSplatOvf] window_ms=%d suppressed=%u",
			       BLD_SPLAT_TERR_WIN_MS, s_splatTerrDropped);
			s_splatTerrDropped = 0;
			s_splatTerrOvfTick = now;
		}
		return;
	}
	BldSplatTerrSeen &e = s_splatTerrSeen[s_splatTerrPrinted++];
	_snprintf(e.name, sizeof(e.name), "%s", name);
	e.name[sizeof(e.name) - 1] = '\0';
	_snprintf(e.detail, sizeof(e.detail), "%s", detail);
	e.detail[sizeof(e.detail) - 1] = '\0';
	e.tile = detailTile;
	e.terrainOnly = terrainOnly;
	dbglog("[BldSplat] name='%s' detail='%s' tile=%d reason=%s",
	       e.name, e.detail, e.tile, reason);
}

// M2: caps-driven selectPS decisions. The active variant row is set by each
// building callback once its shader family is decided (bldSetActiveVariant,
// defined with the descriptor table below); declared here because selectPS
// precedes the table.
static bool bldSelectPSEnvAllowed(void);
void*
buildingPipe_selectPS(TexInfo *texinfo, bool hasEnvMap)
{
	// Contract guards: callers hand out fakeTexInfo() when the texture or
	// texdb is unavailable, but this selector is a cross-module entry point
	// (TexInfo* NULL + pre-init config must not deref).
	if(!config || !texinfo)
		return simplePS;
	if(hasEnvMap){
		// M2: the env PS family is a variant CAPABILITY (BLD_CAP_PS_ENV on the
		// active descriptor row), not a property of the hasEnvMap argument
		// alone. Every pre-M2 caller keeps its outcome: xbox (and the PBR
		// fallback pair, which runs under the xbox row because it binds the
		// Xbox shader family) is the only caller that passes true, and its
		// row carries the cap; ps2 passes false; iv/sphere never call this.
		if(!bldSelectPSEnvAllowed())
			return simplePS;
		if(texinfo->stochastic && config->stochastic){
			// detileParams c3: {strength, spatialScale, 0, 0} (natural ground only)
			const bool detileOn = bldDetileSurfaceAllowed(texinfo, NULL);
			float dp[4] = { detileOn ? SkyDetileStrength(config) : 0.0f, 1.0f, 0.0f, 0.0f };
			bldSetPSConst(3, dp, 1);
			return xboxBuildingStochasticPS;
		}
		else
			return xboxBuildingPS;
	}
	if(config->detailMaps && texinfo->detail){
		float tile = texinfo->detailtile/10.0f;
		// Raw c1 write: drop any dedupe entry for (PS c1) first so a later
		// bldSetPSConst(1, ...) or this selector's next mesh cannot hit a
		// stale cache value (the write below bypasses the cache; see the
		// raw-writer invalidation rule in buildingPipe.cpp:117-119).
		bldConstInvalidate(1, 1);
		RwD3D9SetPixelShaderConstant(1, &tile, 1);
		// s2 changes owner (was mask/detail of another shader): drop the
		// stale entry, the bind below repopulates it.
		bldInvalidateTexture(2);
		bldSetTexture(texinfo->detail, 2);
		// detileParams c3: {strength, spatialScale, detailIntensity, 0}.
		// .z carries the detailMapIntensity multiplier (default 1.15) to
		// simpleDetailPS / simpleDetailStochasticPS (0 -> shader reads 1.0).
		const bool detileOn = bldDetileSurfaceAllowed(texinfo, NULL);
		float dp[4] = { detileOn ? SkyDetileStrength(config) : 0.0f, 1.0f,
		                SkyDetailMapIntensity(config), 0.0f };
		bldSetPSConst(3, dp, 1);
		if(texinfo->stochastic && config->stochastic)
			return simpleDetailStochasticPS;
		else
			return simpleDetailPS;
	}
	// No terrain-splat branch here. main_terrainSplat (buildingPipePS.hlsl)
	// reads TEXCOORD1/2 as world normal/position, but every VS this selector
	// runs under (ps2BuildingVS, xboxBuildingVS, xboxBuildingWindVS,
	// ps2BuildingWindVS) writes TEXCOORD0 only (xboxBuildingVS adds TEXCOORD1
	// = env UV, which would be fed to the shader as a "normal"). Its consumer
	// is the PBR building callback instead, where buildingPBRVS is bound and
	// buildingPipe_terrainSplatPS() selects it (CSO: IDR_TERRAINSPLATPS).
	return simplePS;
}
// Terrain splat PS (main_terrainSplat, buildingPipePS.hlsl). Returns NULL
// unless the feature is usable this mesh: detail maps on, a real detail
// texture for the pool, and the CSO loaded. Caller must be on the
// buildingPBRVS path - the splat reads TEXCOORD1/2 as world normal/position
// and COLOR0 as prelight, which only that VS writes.
//
// Stage contract (shader header, buildingPipePS.hlsl:181-191):
//   s0 = diffuse (already bound by the caller), s1 = detail layer,
//   s2 = blend mask (diffuse .a is the cutout mask), c0 = colorScale
//   (already bound), c1 = splat params, c2 = slope/elevation params.
void *
buildingPipe_terrainSplatPS(TexInfo *texinfo, RwTexture *diffuse, RpAtomic *atomic, RpMaterial *material)
{
	// legacyFaithful (B19): skip terrain splat PS.
	if(bldLegacyFaithful())
		return NULL;
	// main_terrainSplat reads TEXCOORD1/2 as world normal/position — only
	// buildingPBRVS writes those interpolators. On the fallback VS path
	// (xboxBuildingVS/WindVS) they are undefined -> NaN/black shading. The
	// call site already guarantees !fallbackSelected, but self-guard here
	// so the function can never bind the splat PS under the wrong VS.
	if(!buildingPBRVS)
		return NULL;
	if(!config || !config->detailMaps || !texinfo || bldTextureMissing(texinfo->detail))
		return NULL;
	// Foliage/veg/trees/bark/cards must not get terrain detail splat (causes
	// yellow tint / harsh detail on leaves). Always enforced, even when
	// bldSplatTerrainOnly=0 (legacy "all detail" mode).
	if(bldSplatRejectFoliageVeg(texinfo, diffuse, atomic, material))
		return NULL;
	// Q24 bldSplatTerrainOnly: 0 = today's return (every PBR mesh with detail);
	// 1 = only terrain-class surfaceTypes may take the splat multiply (walls
	// drop out fail-closed). Null/invalid surfaceType resolves to 0 = reject.
	const int terrainOnly = config->bldSplatTerrainOnly ? 1 : 0;
	if(terrainOnly){
		int st = bldSplatResolveSurfaceType(texinfo, diffuse);
		if(!bldSplatSurfaceIsTerrain(st))
			return NULL;
	}
	if(!s_terrainSplatPS){
		// Lazy one-shot load (same idiom as waterPipe's GTA5 entry): makePS
		// logs the failure and caches in the handle, so a missing CSO costs
		// one FindResource, not one per mesh. Latched in a file-scope flag so
		// a device Reset (ReleaseBuildingPipeCaches) can re-arm it.
		if(!s_terrainSplatTried){
			s_terrainSplatTried = true;
			makePS(IDR_TERRAINSPLATPS, &s_terrainSplatPS);
		}
		if(!s_terrainSplatPS)
			return NULL;
	}
	// c1 = { tileMacro, tileMicro, maskGain, detailGain-multiplier }. Tiling
	// uses the same detailtile/10 scale as the legacy detail selector; macro
	// keeps the texel silhouette, micro (4x) breaks the tiling repetition.
	// .w is the detailMapIntensity multiplier (default 1.15; 1.0 = legacy
	// tamed baseline 0.45 in main_terrainSplat).
	float tile = texinfo->detailtile / 10.0f;
	float splatParams[4] = { tile, tile * 4.0f, 1.0f, SkyDetailMapIntensity(config) };
	// c2 = { slopeBias, slopeRange, heightScale, heightBias }: flat ground
	// (N.z == 1) keeps full detail, cliffs lose it; the elevation band spans
	// the first 64 world units (SA terrain heights).
	float slopeParams[4] = { 0.0f, 1.0f, 1.0f / 64.0f, 0.0f };
	bldSetPSConst(1, splatParams, 1);
	bldSetPSConst(2, slopeParams, 1);
	// detileParams c3: {strength, spatialScale, 0, 0} (natural ground only)
	const bool detileOn = bldDetileSurfaceAllowed(texinfo, diffuse);
	float detileParams[4] = { detileOn ? SkyDetileStrength(config) : 0.0f, 1.0f, 0.0f, 0.0f };
	// (detail intensity multiplier for the splat rides in c1.w above.)
	bldSetPSConst(3, detileParams, 1);
	// s1 changes owner from the env map / diffuse (drop the stale dedupe
	// entry); s2 is the free mask stage on non-env world draws.
	bldInvalidateTexture(1);
	bldInvalidateTexture(2);
	bldSetTexture(texinfo->detail, 1);
	bldSetTexture(diffuse, 2);
	// [BldSplat] bounded receipt: names the mesh texture/detail pair that took
	// the splat multiply (proves/refutes R1 per material). Diagnostic only.
	bldSplatReceipt((diffuse && diffuse->name[0]) ? diffuse->name : "(none)",
	                (texinfo->detail && texinfo->detail->name[0]) ? texinfo->detail->name : "(none)",
	                (int)texinfo->detailtile);
	// Q24 [BldSplat] name=/detail=/tile= receipt (cap 32 + 1/5 s overflow).
	bldSplatTerrainReceipt((diffuse && diffuse->name[0]) ? diffuse->name : "(none)",
	                       (texinfo->detail && texinfo->detail->name[0]) ? texinfo->detail->name : "(none)",
	                       (int)texinfo->detailtile, terrainOnly);
	return s_terrainSplatPS;
}
// =============================================================================
// PIPE PARITY CONTRACT - what each building callback honors
// -----------------------------------------------------------------------------
// All five callbacks run behind CCustomBuildingDNPipeline__CustomPipeRenderCB_
// Switch, which owns the shared shield: pipeEnterCullMode / pipeEnterAlphaMode /
// pipeForceAlphaBlock on entry, ZWRITE forced TRUE, pipeExit* hand-back,
// fixSAMP. The per-cb rows below are the differences that remain; every row is
// a DELIBERATE contract (justified at its site), not a leak.
//
//   PS2    = ..._PS2   (also dispatched for BUILDING_GTAIV; IV shader swap
//                       happens inside)
//   Xbox   = ..._Xbox  (also Mobile - the pipeline map sends it here)
//   Sphere = ..._Sphere (gRenderingSpheremap pass; runs for ANY configured
//                        pipe instead of the configured cb)
//   PBR    = ..._PBR
//
// Contract                      PS2/GTAIV          Xbox               Sphere            PBR
// VS c4 ambient source          floor(bldAmb)      floor(bldAmb)      floor(bldAmb)     floor(buildingAmbient)
// PS c24 ambient base           -                  -                  -                 bldAmb
// meshHasAlpha WIND-aware       yes                yes                no (always a)     yes
// VERTEXALPHAENABLE bracket     yes                yes                yes               yes
// BuildingRenderState bracket  yes (post-frame)   yes (pre-frame)    yes               yes
// TreeAlpha ref bracket (CPU)   yes                yes                yes               yes
// TreeAlpha PS bind            yes (not IV)       yes                no (fog owns c0/c1) yes
// TAC (texAlphaClassify)        no                 no                 no                yes
// ps2ModulateBuilding          yes (PS c0, VS c29) no (PS c0 once=1)  no (PS c0 = fog)   yes (PS c0; VS c29 unused)
// detailMaps via selectPS      yes (not IV)       yes                no                fallback VS only
// dualPassBuilding             yes                yes                no                yes
// TagRenderCB                  yes                yes                no                yes
// Forward+                     gated by config    no                 no                call (self-guards)
// IV shader swap               yes                no                 no                no
// WIND sway                    wind VS (per mesh) wind VS (per atomic) -                CPU tilt (treeWind-gated)
// env reflection               additive pass      env PS             -                 PS c47, capped
//
// Why the exceptions:
//  * Sphere draws into the spheremap with its own VS/PS pair (sphereBuildingVS
//    + simpleFogPS): PS c0/c1 are fog colour/camera position, not colorScale/
//    treeAlpha, so the TreeAlpha PS cannot bind there (its CPU ref half does).
//    The pass also has no dual-pass / classify / tag / env semantics.
//  * TAC is PBR-only by contract (debugmenu "tex alpha classification" help
//    names exactly the PBR building cb and CAR_MODERN). texAlphaClassify
//    defaults ON, so extending it to the legacy cbs would change their
//    default output.
//  * ps2ModulateBuilding is the PS2 GS modulation pair: ps2BuildingVS divides
//    matCol by colorScale and the PS multiplies it back. Xbox/Sphere have no
//    divide (their c29 is unused / their c0 is fog), so applying the factor
//    there would brighten instead of match. PBR's c29 upload is dead too
//    (buildingPBRVS has no c29), only its PS c0 consumers (fallback PS family,
//    TreeAlpha) see it.
//  * Every building callback uploads the floored ambient through
//    bldUploadAmbient (bld_material.cpp:547-552): the floor used to feed only
//    the PBR upload, so the descriptor rows all carry BLD_CAP_FLOOR_AMBIENT.
//    Only PBR's PS c24 additionally carries it to the pixel stage.
//  * WIND sway: PS2/Xbox have dedicated wind VSs, the IV swap and the PBR VS
//    have none - they use the CPU object-space tilt (treeWind.h).
// =============================================================================
// Building variant descriptor skeleton (UN6 migration step M1)
// -----------------------------------------------------------------------------
// Static description of the dispatch rows documented in
// docs/reports/building-variants-unified.md (§1 inventory, §4.1 masks). This
// step is ADDITIVE: the four callbacks and the Switch below stay
// authoritative and nothing dispatches off this table - it is filled and read
// only by the [BldVariant] receipt (bldVariantReceipt, once per session).
//
// vs/ps are runtime state (CreateShaders runs long after static init) and the
// IV pair can legitimately stay NULL - the report's reason for not making IV a
// static row (§4.1). The rows therefore carry NULL handles until the receipt
// snapshots the live globals into them; `iv` is kept as a row only because the
// M1 spec asks for it, and it is receipt-only.
// =============================================================================

// Constant groups a variant uploads beyond the common block (c0-c3, c4, c19,
// c20, c30/c31, c32-c35).
enum BldConstGroup : unsigned {
	BLD_CG_EYE           = 1u << 0,
	BLD_CG_LIGHTS_VS     = 1u << 1,
	BLD_CG_LIGHTS_PS     = 1u << 2,
	BLD_CG_ENVMAT        = 1u << 3,
	BLD_CG_DN            = 1u << 4,
	BLD_CG_TEXMAT        = 1u << 5,
	BLD_CG_SHADER_PARAMS = 1u << 6,
	BLD_CG_AMBIENT_PS    = 1u << 7,
	BLD_CG_IBL_S3        = 1u << 8,
	BLD_CG_SCREEN_C29    = 1u << 9,
	BLD_CG_SPHERE_FOG    = 1u << 10,
	BLD_CG_WORLD_MAT     = 1u << 11,
	BLD_CG_FX_PARAMS     = 1u << 12,
};

struct BuildingVariantDesc {
	int id;			// BldVariantId
	const char *name;	// receipt name
	void *vsHandle;		// primary VS handle (runtime snapshot, see above)
	void *psHandle;		// fixed PS handle; NULL when selectPS owns the PS
	int caps;		// BldVariantCaps mask
	int extraConstants;	// BldConstGroup mask
};

static BuildingVariantDesc s_bldVariants[BLD_V_COUNT] = {
	// id          name      vsHandle psHandle  caps
	//                                          extraConstants
	// ps2 - documented row (§4.1). The PS2/IV callback uploads the 7-light
	// group through pipeUpload*ForcePS -> PS c5-c18 (pixel constants, not VS)
	// and the env-reflection fxParams/envXform -> VS c36/c37.
	{ BLD_V_PS2,   "ps2",    NULL,    NULL,
	  BLD_CAP_SELECT_PS|BLD_CAP_IV_SWAP|BLD_CAP_PS2_MODULATE|BLD_CAP_ENV_ADDITIVE|BLD_CAP_WIND_VS_MESH|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FORWARD_PLUS|BLD_CAP_BLDPS_PROBE|BLD_CAP_MATCOL_ALWAYS|BLD_CAP_SURF_BY_NAME|BLD_CAP_FLOOR_AMBIENT,
	  BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_EYE|BLD_CG_LIGHTS_PS|BLD_CG_SHADER_PARAMS|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS },
	// iv - the IV-bound sub-state of the PS2 callback (fixed IV pair, no
	// selectPS, no ps2Modulate divide, CPU wind tilt, TreeAlpha PS not bound -
	// parity contract rows + report §2.2/§2.3). Constants: same as ps2 (§2.2).
	{ BLD_V_IV,    "iv",     NULL,    NULL,
	  BLD_CAP_IV_SWAP|BLD_CAP_ENV_ADDITIVE|BLD_CAP_WIND_CPU_TILT|BLD_CAP_TREE_CPU_ONLY|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FORWARD_PLUS|BLD_CAP_BLDPS_PROBE|BLD_CAP_MATCOL_ALWAYS|BLD_CAP_SURF_BY_NAME|BLD_CAP_FLOOR_AMBIENT,
	  BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_EYE|BLD_CG_LIGHTS_PS|BLD_CG_SHADER_PARAMS|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS },
	// xbox - documented row (§4.1).
	{ BLD_V_XBOX,  "xbox",   NULL,    NULL,
	  BLD_CAP_SELECT_PS|BLD_CAP_PS_ENV|BLD_CAP_WIND_VS_ATOMIC|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FLOOR_AMBIENT,
	  BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS },
	// sphere - documented row (§4.1). matCol/surfProps policy is unconditional
	// (pipeUploadMatCol + buildingPipe_uploadSurfProps), same as ps2/iv.
	{ BLD_V_SPHERE,"sphere", NULL,    NULL,
	  BLD_CAP_SPHERE_PASS|BLD_CAP_TREE_CPU_ONLY|BLD_CAP_NULL_HANDOFF|BLD_CAP_MATCOL_ALWAYS|BLD_CAP_SURF_BY_NAME|BLD_CAP_FLOOR_AMBIENT,
	  BLD_CG_DN|BLD_CG_TEXMAT|BLD_CG_SPHERE_FOG },
	// pbr - documented row (§4.1). ps2ModulateBuilding is honoured on PS c0
	// (255/128 when a material texture is present), so the row carries it.
	{ BLD_V_PBR,   "pbr",    NULL,    NULL,
	  BLD_CAP_SELECT_PS|BLD_CAP_PS2_MODULATE|BLD_CAP_TAC|BLD_CAP_ALPHA_POLICY|BLD_CAP_IBL|BLD_CAP_DEPTH_PREPASS|BLD_CAP_PIPECHAIN|BLD_CAP_ENV_C47|BLD_CAP_TERRAIN_SPLAT|BLD_CAP_WIND_CPU_TILT|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FORWARD_PLUS|BLD_CAP_BLDPS_PROBE|BLD_CAP_FLOOR_AMBIENT|BLD_CAP_AMBIENT_C24,
	  BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_EYE|BLD_CG_LIGHTS_VS|BLD_CG_LIGHTS_PS|BLD_CG_WORLD_MAT|BLD_CG_AMBIENT_PS|BLD_CG_IBL_S3|BLD_CG_SCREEN_C29|BLD_CG_SHADER_PARAMS|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS },
};

// docs/reports/building-variants-unified.md §1: 5 dispatch rows
// (ps2, iv, xbox, sphere, pbr). Update the report and the table together.
static_assert(BLD_V_COUNT == 5,
              "s_bldVariants must cover the 5 documented dispatch rows");
static_assert(sizeof(s_bldVariants) / sizeof(s_bldVariants[0]) == BLD_V_COUNT,
              "s_bldVariants row count must match BLD_V_COUNT");

// M2: the variant row currently executing. Each building callback sets it once
// its shader family is decided (PS2: IV or PS2; PBR: the Xbox fallback pair or
// PBR; Xbox/Sphere: themselves), and selectPS reads its caps instead of
// per-caller ad-hoc conditions. Render thread only; building callbacks never
// nest and the helpers (TagRenderCB, tree/terrain binds) do not change it, so
// one pointer is enough - no stack. Defaults to the PS2 row, the Switch's
// default arm, so a selectPS outside any callback would still resolve a
// documented row.
static const BuildingVariantDesc *s_bldActiveVariant = &s_bldVariants[BLD_V_PS2];
static const BuildingVariantDesc *
bldCurrentVariant(void)
{
	return s_bldActiveVariant;
}

// UN6 M4: cap test for the active row. Every extracted per-mesh block is
// entered through this - a plain runtime branch on the descriptor mask, never
// a compile-time variant switch.
bool
bldVariantCap(unsigned capMask)
{
	return (s_bldActiveVariant->caps & (int)capMask) != 0;
}

// selectPS env branch (M2): the env PS family is only drawable for a row with
// BLD_CAP_PS_ENV.
static bool
bldSelectPSEnvAllowed(void)
{
	return (bldCurrentVariant()->caps & BLD_CAP_PS_ENV) != 0;
}

// [BldCaps] once-per-variant receipt: the caps-driven decisions of one row.
// env= env PS family (BLD_CAP_PS_ENV, read by selectPS), detail= selectPS
// reachable at all (BLD_CAP_SELECT_PS - the detail branch itself is common to
// every caller and has no cap of its own), ps2mod/dual/tag = the matching
// caps. Additive line - no existing receipt text changes.
static void
bldCapsReceipt(const BuildingVariantDesc *v)
{
	char tag[32];
	_snprintf(tag, sizeof(tag), "BldCaps_%s", v->name);
	if(!dbglog_first(tag))
		return;
	dbglog("[BldCaps] variant=%d name=%s env=%d detail=%d ps2mod=%d dual=%d tag=%d",
	       v->id, v->name,
	       (v->caps & BLD_CAP_PS_ENV) ? 1 : 0,
	       (v->caps & BLD_CAP_SELECT_PS) ? 1 : 0,
	       (v->caps & BLD_CAP_PS2_MODULATE) ? 1 : 0,
	       (v->caps & BLD_CAP_DUAL_PASS) ? 1 : 0,
	       (v->caps & BLD_CAP_TAG) ? 1 : 0);
}

// [BldVar] bounded receipt: one line per (active variant, configured building
// pipe) pair actually reached (5 rows x (NUMBUILDINGPIPES + 1 out-of-range
// slot) <= 25 lines per session). Own seen table instead of dbglog_first: the
// global 64-slot tag hash collides across (variant,pipe) pairs and with other
// tags, which would silently drop lines. Proves the callback selection against
// the configured buildingPipe in one run.
static void
bldVariantPipeReceipt(BldVariantId id)
{
	const int pipe = config ? config->buildingPipe : -1;
	const int slot = (pipe >= 0 && pipe < NUMBUILDINGPIPES) ? pipe : NUMBUILDINGPIPES;
	static bool seen[BLD_V_COUNT][NUMBUILDINGPIPES + 1];
	if(seen[id][slot])
		return;
	seen[id][slot] = true;
	dbglog("[BldVar] variant=%d pipe=%d", (int)id, pipe);
}

void
bldSetActiveVariant(BldVariantId id)
{
	// Guard the table index: a bad enum value would otherwise read a row past
	// the 5-entry table and make every bldVariantCap read garbage caps.
	if((unsigned)id >= (unsigned)BLD_V_COUNT)
		id = BLD_V_PS2;
	s_bldActiveVariant = &s_bldVariants[id];
	bldCapsReceipt(s_bldActiveVariant);
	bldVariantPipeReceipt(id);
}

// [BldVariant] once-per-session receipt: the ONLY reader of the table in M1.
// Additive line - no existing receipt text changes. Handles are snapshotted
// here because they are runtime state (see the block comment above).
void
bldVariantReceipt(void)
{
	if(!dbglog_first("BldVariant"))
		return;
	s_bldVariants[BLD_V_PS2].vsHandle = ps2BuildingVS;
	s_bldVariants[BLD_V_PS2].psHandle = NULL;	// buildingPipe_selectPS owns the PS
	s_bldVariants[BLD_V_IV].vsHandle = gtaivBuildingVS;
	s_bldVariants[BLD_V_IV].psHandle = gtaivBuildingPS;
	s_bldVariants[BLD_V_XBOX].vsHandle = xboxBuildingVS;
	s_bldVariants[BLD_V_XBOX].psHandle = NULL;	// buildingPipe_selectPS owns the PS
	s_bldVariants[BLD_V_SPHERE].vsHandle = sphereBuildingVS;
	s_bldVariants[BLD_V_SPHERE].psHandle = simpleFogPS;
	s_bldVariants[BLD_V_PBR].vsHandle = buildingPBRVS;
	s_bldVariants[BLD_V_PBR].psHandle = buildingPBRPS;
	for(int i = 0; i < BLD_V_COUNT; i++){
		const BuildingVariantDesc &v = s_bldVariants[i];
		dbglog("[BldVariant] id=%d name=%s vs=%p ps=%p caps=0x%08X extraConstants=0x%04X",
		       v.id, v.name, v.vsHandle, v.psHandle,
		       (unsigned)v.caps, (unsigned)v.extraConstants);
	}
}
