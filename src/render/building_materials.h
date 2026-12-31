#pragma once
// ARCHIVED (UN4): superseded by MaterialRecord (src/skygfx.h, produced in
// src/extras/texdb.cpp). No include anywhere in the tree - buildingPipe.cpp
// dropped it (see the comment at its top). Kept only for its BM_* profile
// data; re-include it only together with a GPU consumer.
//
// Building material / FX profile table (W7-4, backported from the expIV
// lineage). Embedded defaults + optional skygfx_materials.ini override read
// from the directory that holds skygfx.ini (the ASI's own directory).
// Header-only so the project file list stays unchanged.
//
// CPU cost per draw is a cached per-texture lookup (pointer-keyed front cache
// -> name-hash cache); all tiling/noise/bump/wet/FX shading is GPU-side and
// consumes the profile via PS constants c112-c116 (see the upload block in
// buildingPipe.cpp CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR). The
// lineage used c53-c57; this project's VehiclePBR_Modern.hlsl declares
// clusterLightPos[32] at c48 (c48-c79), so the material block was relocated
// to the first free registers above clusterLightCol[32] (c80-c111).

#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

// Defined in main.cpp; skygfx.h declares it too (duplicate extern is legal).
// Needed here to locate skygfx_materials.ini beside skygfx.ini.
extern HMODULE dllModule;

enum BuildingMaterialClass {
	BM_OTHER = 0,
	BM_ROAD,
	BM_GROUND,
	BM_WALL,
	BM_METAL_BARE,
	BM_METAL_PAINTED,
	BM_GLASS,
	BM_WOOD,
	BM_FX_SKID,
	BM_FX_WHEELMARK,
	BM_FX_OIL,
	BM_FX_DIRT,
	BM_FX_ROADPAINT,
	BM_FX_SHADOW,
	BM_FX_TRACK,
	BM_CONCRETE,
	BM_WINDOWGLOW,
	BM_CLASS_COUNT
};

struct BuildingMaterialProfile {
	const char *name;
	int cls;
	float bumpStrength;
	float bumpScale;
	float noiseScale;
	float roughnessMin;
	float roughnessMax;
	float wetnessMult;
	float specScale;
	float metalness;
	float envReflectStrength;
	float clearcoat;
	float variationStrength;
	float overlayMode;      // 0=solid, 1=modifier/overlay
	float wetnessAdd;
	float roughnessShift;
	float bumpAdd;
	float reflectionScale;
	float darken;
};

static BuildingMaterialProfile g_bmProfiles[BM_CLASS_COUNT];
static int g_bmInited = 0;
static int g_bmOverrideCount = 0;

struct BmTexOverride {
	char tex[64];
	int cls;
};
static BmTexOverride g_bmTexOverrides[64];

struct BmCacheEnt {
	unsigned hash;
	char name[64];
	const BuildingMaterialProfile *p;
};
static BmCacheEnt g_bmCache[256];

// Values are the lineage defaults verbatim (BuildingMaterials_Init table in
// the expIV reference) - do not retune here; skygfx_materials.ini is the
// tuning surface.
static const BuildingMaterialProfile g_bmDefaults[BM_CLASS_COUNT] = {
	// name, cls, bumpStr, bumpScale, noiseScale, roughMin, roughMax, wetMult, specScale, metal, envRefl, clearcoat, variation, overlay, wetAdd, roughShift, bumpAdd, reflScale, darken
	{ "Other",        BM_OTHER,        0.00f, 20.0f, 1.0f, 0.55f, 0.85f, 0.00f, 1.00f, 0.00f, 0.00f, 0.00f, 0.10f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.00f },
	{ "Road",         BM_ROAD,         1.00f, 42.0f, 1.6f, 0.08f, 0.30f, 1.00f, 1.00f, 0.00f, 0.35f, 0.00f, 0.28f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.00f },
	{ "Ground",       BM_GROUND,       0.70f, 30.0f, 1.3f, 0.22f, 0.55f, 0.70f, 0.75f, 0.00f, 0.15f, 0.00f, 0.22f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.00f },
	{ "Wall",         BM_WALL,         0.00f, 20.0f, 1.0f, 0.55f, 0.85f, 0.00f, 1.00f, 0.00f, 0.00f, 0.00f, 0.10f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.00f },
	{ "MetalBare",    BM_METAL_BARE,   0.18f, 24.0f, 1.0f, 0.08f, 0.24f, 0.20f, 1.20f, 1.00f, 1.00f, 0.00f, 0.10f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.00f },
	{ "MetalPainted", BM_METAL_PAINTED,0.15f, 24.0f, 1.0f, 0.10f, 0.22f, 0.80f, 1.25f, 0.35f, 1.00f, 1.00f, 0.10f, 0.0f,  0.00f,  0.00f, 0.00f, 1.25f, 0.00f },
	{ "Glass",        BM_GLASS,        0.00f, 20.0f, 1.0f, 0.02f, 0.08f, 1.00f, 1.10f, 0.00f, 1.20f, 0.80f, 0.05f, 0.0f,  0.00f,  0.00f, 0.00f, 1.50f, 0.00f },
	{ "Wood",         BM_WOOD,         0.55f, 34.0f, 1.8f, 0.68f, 0.92f, 0.18f, 0.12f, 0.00f, 0.00f, 0.00f, 0.28f, 0.0f,  0.00f,  0.00f, 0.00f, 0.00f, 0.16f },
	{ "FxSkid",       BM_FX_SKID,      0.85f, 48.0f, 2.0f, 0.45f, 0.90f, 0.15f, 0.35f, 0.00f, 0.00f, 0.00f, 0.15f, 1.0f, -0.70f,  0.35f, 0.60f, 0.20f, 0.45f },
	{ "FxWheelMark",  BM_FX_WHEELMARK, 0.80f, 44.0f, 1.9f, 0.40f, 0.85f, 0.30f, 0.50f, 0.00f, 0.00f, 0.00f, 0.20f, 1.0f, -0.45f,  0.25f, 0.75f, 0.30f, 0.25f },
	{ "FxOil",        BM_FX_OIL,       0.15f, 26.0f, 1.2f, 0.08f, 0.30f, 1.00f, 1.35f, 0.00f, 0.60f, 0.00f, 0.12f, 1.0f,  0.20f, -0.20f, 0.10f, 1.25f, 0.50f },
	{ "FxDirt",       BM_FX_DIRT,      0.45f, 32.0f, 1.7f, 0.60f, 0.95f, 0.10f, 0.30f, 0.00f, 0.00f, 0.00f, 0.25f, 1.0f, -0.60f,  0.40f, 0.35f, 0.20f, 0.12f },
	{ "FxRoadPaint",  BM_FX_ROADPAINT, 0.20f, 28.0f, 1.1f, 0.18f, 0.42f, 0.80f, 1.10f, 0.00f, 0.15f, 0.00f, 0.15f, 1.0f,  0.00f, -0.05f, -0.10f, 1.00f, 0.00f },
	{ "FxShadowSoft", BM_FX_SHADOW,    0.00f, 20.0f, 1.0f, 0.55f, 0.85f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.05f, 1.0f, -1.00f,  0.20f, 0.00f, 0.00f, 0.85f },
	{ "FxTrack",      BM_FX_TRACK,     0.65f, 38.0f, 1.6f, 0.45f, 0.90f, 0.25f, 0.50f, 0.00f, 0.00f, 0.00f, 0.20f, 1.0f, -0.45f,  0.30f, 0.55f, 0.30f, 0.22f },
	{ "Concrete",     BM_CONCRETE,     0.45f, 30.0f, 1.2f, 0.72f, 0.90f, 0.45f, 0.22f, 0.00f, 0.00f, 0.00f, 0.20f, 0.0f,  0.00f,  0.00f, 0.00f, 1.00f, 0.10f },
	{ "WindowGlow",   BM_WINDOWGLOW,   0.10f, 20.0f, 1.0f, 0.08f, 0.22f, 0.60f, 1.00f, 0.00f, 0.80f, 0.40f, 0.10f, 0.0f,  0.00f,  0.00f, 0.00f, 2.20f, 0.00f },
};

static const char *g_bmClassNames[BM_CLASS_COUNT] = {
	"Other", "Road", "Ground", "Wall", "MetalBare", "MetalPainted", "Glass", "Wood",
	"FxSkid", "FxWheelMark", "FxOil", "FxDirt", "FxRoadPaint", "FxShadowSoft", "FxTrack", "Concrete", "WindowGlow"
};

static char g_bmIniPath[MAX_PATH];

// skygfx_materials.ini lives beside skygfx.ini (the ASI's directory, from
// dllModule). Falls back to the CWD-relative name - the lineage behaviour -
// when the module path is unavailable.
static const char *BuildingMaterials_IniPath(void)
{
	if(!g_bmIniPath[0]){
		char mod[MAX_PATH];
		DWORD len = dllModule ? GetModuleFileNameA(dllModule, mod, MAX_PATH) : 0;
		char *slash = (len > 0 && len < MAX_PATH) ? strrchr(mod, '\\') : NULL;
		if(slash){
			slash[1] = '\0';
			snprintf(g_bmIniPath, sizeof(g_bmIniPath), "%sskygfx_materials.ini", mod);
		}else{
			strncpy(g_bmIniPath, "skygfx_materials.ini", sizeof(g_bmIniPath) - 1);
		}
		g_bmIniPath[sizeof(g_bmIniPath) - 1] = '\0';
	}
	return g_bmIniPath;
}

static int BmClassByName(const char *s)
{
	if(!s) return -1;
	for(int i = 0; i < BM_CLASS_COUNT; i++)
		if(_stricmp(s, g_bmClassNames[i]) == 0) return i;
	return -1;
}

static float BmIniFloat(const char *sec, const char *key, float def, const char *path)
{
	char buf[64];
	GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), path);
	if(!buf[0]) return def;
	char *end = NULL;
	float v = (float)strtod(buf, &end);
	if(end == buf) return def;
	return v;
}

static void BmApplyOverrides(const char *path)
{
	char secs[4096];
	DWORD n = GetPrivateProfileSectionNamesA(secs, sizeof(secs), path);
	if(n == 0) return;
	for(char *sec = secs; *sec; sec += strlen(sec) + 1){
		if(_stricmp(sec, "Textures") == 0){
			char buf[8192];
			DWORD m = GetPrivateProfileSectionA(sec, buf, sizeof(buf), path);
			(void)m;
			for(char *line = buf; *line; line += strlen(line) + 1){
				char *eq = strchr(line, '=');
				if(!eq) continue;
				*eq = '\0';
				int cls = BmClassByName(eq + 1);
				if(cls >= 0 && line[0] && g_bmOverrideCount < 64){
					// Case-folded on store: BmClassifyName matches the
					// lower-cased texture name with strstr, so an
					// uppercase key in the INI would otherwise never
					// substring-match.
					int ti = 0;
					for(; ti < 63 && line[ti]; ti++)
						g_bmTexOverrides[g_bmOverrideCount].tex[ti] =
							(char)tolower((unsigned char)line[ti]);
					g_bmTexOverrides[g_bmOverrideCount].tex[ti] = '\0';
					g_bmTexOverrides[g_bmOverrideCount].cls = cls;
					g_bmOverrideCount++;
				}
			}
			continue;
		}
		int cls = BmClassByName(sec);
		if(cls < 0) continue;
		BuildingMaterialProfile &p = g_bmProfiles[cls];
		p.bumpStrength       = BmIniFloat(sec, "bumpStrength", p.bumpStrength, path);
		p.bumpScale          = BmIniFloat(sec, "bumpScale", p.bumpScale, path);
		p.noiseScale         = BmIniFloat(sec, "noiseScale", p.noiseScale, path);
		p.roughnessMin       = BmIniFloat(sec, "roughnessMin", p.roughnessMin, path);
		p.roughnessMax       = BmIniFloat(sec, "roughnessMax", p.roughnessMax, path);
		p.wetnessMult        = BmIniFloat(sec, "wetnessMult", p.wetnessMult, path);
		p.specScale          = BmIniFloat(sec, "specScale", p.specScale, path);
		p.metalness          = BmIniFloat(sec, "metalness", p.metalness, path);
		p.envReflectStrength = BmIniFloat(sec, "envReflectStrength", p.envReflectStrength, path);
		p.clearcoat          = BmIniFloat(sec, "clearcoat", p.clearcoat, path);
		p.variationStrength  = BmIniFloat(sec, "variationStrength", p.variationStrength, path);
		p.wetnessAdd         = BmIniFloat(sec, "wetnessAdd", p.wetnessAdd, path);
		p.roughnessShift     = BmIniFloat(sec, "roughnessShift", p.roughnessShift, path);
		p.bumpAdd            = BmIniFloat(sec, "bumpAdd", p.bumpAdd, path);
		p.reflectionScale    = BmIniFloat(sec, "reflectionScale", p.reflectionScale, path);
		p.darken             = BmIniFloat(sec, "darken", p.darken, path);
	}
}

// Idempotent. Returns the number of [Textures] overrides loaded (0 when the
// optional INI is absent - the embedded defaults then apply unchanged).
static int BuildingMaterials_Init(void)
{
	if(g_bmInited) return g_bmOverrideCount;
	g_bmInited = 1;
	for(int i = 0; i < BM_CLASS_COUNT; i++)
		g_bmProfiles[i] = g_bmDefaults[i];
	g_bmOverrideCount = 0;
	memset(g_bmCache, 0, sizeof(g_bmCache));
	BmApplyOverrides(BuildingMaterials_IniPath());
	return g_bmOverrideCount;
}

static void BmLowerCopy(char *dst, int n, const char *src)
{
	int i = 0;
	if(src){
		for(; i < n - 1 && src[i]; i++)
			dst[i] = (char)tolower((unsigned char)src[i]);
	}
	dst[i] = '\0';
}

static int BmNameHas(const char *lower, const char *needle)
{
	return lower && needle && strstr(lower, needle) != NULL;
}

static int BmClassifyName(const char *name)
{
	char low[96];
	BmLowerCopy(low, sizeof(low), name ? name : "");
	for(int i = 0; i < g_bmOverrideCount; i++){
		if(_stricmp(low, g_bmTexOverrides[i].tex) == 0 ||
		   (g_bmTexOverrides[i].tex[0] && strstr(low, g_bmTexOverrides[i].tex)))
			return g_bmTexOverrides[i].cls;
	}
	// FX / overlay decals first
	if(BmNameHas(low, "skid")) return BM_FX_SKID;
	if(BmNameHas(low, "wheelmark") || BmNameHas(low, "wheeltrack") || BmNameHas(low, "tiremark") || BmNameHas(low, "tyremark")) return BM_FX_WHEELMARK;
	if(BmNameHas(low, "oilspill") || BmNameHas(low, "oil_") || BmNameHas(low, "fuel")) return BM_FX_OIL;
	if(BmNameHas(low, "roadline") || BmNameHas(low, "roadmark") || BmNameHas(low, "roadpaint") || BmNameHas(low, "arrow") || BmNameHas(low, "crosswalk")) return BM_FX_ROADPAINT;
	if(BmNameHas(low, "track")) return BM_FX_TRACK;
	if(BmNameHas(low, "shadow") || BmNameHas(low, "decal")) return BM_FX_SHADOW;
	if(BmNameHas(low, "grunge") || BmNameHas(low, "dirt") || BmNameHas(low, "moss") || BmNameHas(low, "grime")) return BM_FX_DIRT;
	// Lit window / neon / bulb textures: glass-like profile + night emissive
	// (the glow term feeds the existing bloom halo). Dark window glass remains
	// Glass; this class keys on names that denote lit apertures.
	if(BmNameHas(low, "window") || BmNameHas(low, "windo") || BmNameHas(low, "neon") ||
	   BmNameHas(low, "bulb")) return BM_WINDOWGLOW;
	// Glass / windows
	if(BmNameHas(low, "glass") || BmNameHas(low, "windscr")) return BM_GLASS;
	// Concrete surfaces / concrete lamp posts. lampost_16clr is the pale
	// concrete post texture seen around Grove Street; it must NOT use the
	// metallic env-reflection profile (which turned it blue under sky IBL).
	if(BmNameHas(low, "concrete") || BmNameHas(low, "cement") || BmNameHas(low, "conc") ||
	   BmNameHas(low, "lampost_16clr") || BmNameHas(low, "lampost") ||
	   BmNameHas(low, "lamppost") || BmNameHas(low, "cj_lamppost")) return BM_CONCRETE;
	// Garage parts: the door is painted metal (bright, clearcoat), the
	// surrounding garage structure is neutral wall.
	if(BmNameHas(low, "garage") && BmNameHas(low, "door")) return BM_METAL_PAINTED;
	if(BmNameHas(low, "garage")) return BM_WALL;
	// Doors: CJ's house door (door_pan*) is painted wood; glass inserts stay
	// glass and metal doors take the painted-metal profile.
	if(BmNameHas(low, "door")){
		if(BmNameHas(low, "glass") || BmNameHas(low, "wind")) return BM_GLASS;
		if(BmNameHas(low, "metal") || BmNameHas(low, "steel") || BmNameHas(low, "iron")) return BM_METAL_PAINTED;
		return BM_WOOD;
	}
	// Painted metal props (hydrants etc.) before bare metal
	if(BmNameHas(low, "hydrant") || BmNameHas(low, "firetap") || BmNameHas(low, "mailbox")) return BM_METAL_PAINTED;
	// Wood BEFORE bare metal: Grove Street pale wooden fences are commonly
	// named *fence*/plank/board; classifying them as MetalBare gave them
	// metallic env/spec and blew them out. Wood-like names always win; a bare
	// "fence" is Wood unless explicitly metal/iron/steel/wire/mesh/chain.
	if(BmNameHas(low, "wood") || BmNameHas(low, "plank") || BmNameHas(low, "timber") ||
	   BmNameHas(low, "board") || BmNameHas(low, "bark") ||
	   (BmNameHas(low, "fence") && !BmNameHas(low, "metal") && !BmNameHas(low, "iron") &&
	    !BmNameHas(low, "steel") && !BmNameHas(low, "wire") && !BmNameHas(low, "mesh") &&
	    !BmNameHas(low, "chain"))) return BM_WOOD;
	// Bare metal props / fixtures
	if(BmNameHas(low, "steel") || BmNameHas(low, "metal") ||
	   BmNameHas(low, "iron") || BmNameHas(low, "alum") || BmNameHas(low, "brass") ||
	   BmNameHas(low, "rail") || BmNameHas(low, "fence") || BmNameHas(low, "gate") ||
	   BmNameHas(low, "post") || BmNameHas(low, "truss") || BmNameHas(low, "tower")) return BM_METAL_BARE;
	// Roads / ground
	if(BmNameHas(low, "road") || BmNameHas(low, "asphalt") || BmNameHas(low, "tarmac") ||
	   BmNameHas(low, "pave") || BmNameHas(low, "street") || BmNameHas(low, "lane") ||
	   BmNameHas(low, "highway") || BmNameHas(low, "kerb") || BmNameHas(low, "curb")) return BM_ROAD;
	if(BmNameHas(low, "ground") || BmNameHas(low, "concrete") || BmNameHas(low, "gravel") ||
	   BmNameHas(low, "sand") || BmNameHas(low, "soil") || BmNameHas(low, "terrain") ||
	   BmNameHas(low, "sidewalk") || BmNameHas(low, "sidew") || BmNameHas(low, "grass") ||
	   BmNameHas(low, "lawn") || BmNameHas(low, "sjmloda") || BmNameHas(low, "sjmhood")) return BM_GROUND;
	return BM_WALL;
}

static unsigned BmHashName(const char *s)
{
	unsigned h = 2166136261u;
	if(s){
		while(*s){ h ^= (unsigned char)*s++; h *= 16777619u; }
	}
	return h;
}

static const BuildingMaterialProfile *BuildingMaterials_Resolve(const char *texName)
{
	if(!g_bmInited) BuildingMaterials_Init();
	const char *name = (texName && texName[0]) ? texName : "";
	unsigned h = BmHashName(name);
	int slot = (int)(h & 255u);
	BmCacheEnt &ce = g_bmCache[slot];
	if(ce.hash == h && strncmp(ce.name, name, sizeof(ce.name) - 1) == 0 && ce.p)
		return ce.p;
	int cls = BmClassifyName(name);
	const BuildingMaterialProfile *p = &g_bmProfiles[cls];
	ce.hash = h;
	strncpy(ce.name, name, sizeof(ce.name) - 1);
	ce.name[sizeof(ce.name) - 1] = '\0';
	ce.p = p;
	return p;
}

// Pointer-keyed front cache: per-mesh hot path resolves by texture pointer
// instead of re-hashing the name; misses fall through to the name cache.
static const BuildingMaterialProfile *BuildingMaterials_ResolvePtr(const void *texPtr, const char *texName)
{
	struct PtrEnt { const void *ptr; const BuildingMaterialProfile *p; };
	static PtrEnt s_ptrCache[256];
	unsigned slot = texPtr ? (((unsigned)(ULONG_PTR)texPtr >> 4) & 255u) : 0u;
	if(texPtr && s_ptrCache[slot].ptr == texPtr && s_ptrCache[slot].p)
		return s_ptrCache[slot].p;
	const BuildingMaterialProfile *p = BuildingMaterials_Resolve(texName);
	if(texPtr){
		s_ptrCache[slot].ptr = texPtr;
		s_ptrCache[slot].p = p;
	}
	return p;
}
