// veh_shaders.cpp
// Single shader data bridge — all vehicle→shader data goes through here.
// vehiclePipe.cpp calls these functions, which query vehicles.cpp for classification.
//
// Hierarchy: vehiclePipe.cpp → veh_shaders.cpp → vehicles.cpp (data files)
//
// This file owns: paint types, paint weights, light tints, glass tints, tire props,
// mesh detection, and PBR property computation.
// Uses unified BRDF library for consistent materials across all asset types.

#include "skygfx.h"
#include "brdfLibrary.h"
#include <string.h>
#include <cmath>

// ============================================================
// External API from vehicles.cpp (vehicle registry)
// ============================================================

extern int GetVehicleGroup(int modelID);
extern int GetVehicleEraByID(int modelID);
extern int GetVehicleDrive(int modelID);
extern bool IsVehicleCopByID(int modelID);
extern bool IsVehicleTaxiByID(int modelID);
extern bool IsVehicleFWDByID(int modelID);

extern void Vehicles_Init(const char *gameDir);

// ============================================================
// Paint types — 5 types (including Grid-style clearcoat)
// ============================================================

// CryEngine-style paint properties (NOT Unreal metallic/roughness)
struct PaintProps {
    float specular;        // 0.02-0.05 dielectric, 0.5-1.0 metal
    float glossiness;      // 0=rough, 1=smooth
    float specularTintR;   // Specular color tint (for metals)
    float specularTintG;
    float specularTintB;
    float noiseScale;
    float edgeBlend;
};

static const PaintProps paintTable[5] = {
    // Index 0 = Gloss:       clear coat, mirror-smooth
    { 0.06f, 0.90f, 1.0f, 1.0f, 1.0f, 0.20f, 1.0f },
    // Index 1 = Metallic:    metallic flake, shiny (slight tint for sparkle)
    { 0.70f, 0.88f, 0.9f, 0.9f, 0.9f, 0.25f, 1.2f },
    // Index 2 = Matte:       flat, no reflection
    { 0.04f, 0.30f, 1.0f, 1.0f, 1.0f, 0.05f, 0.3f },
    // Index 3 = Satin:       semi-gloss
    { 0.05f, 0.60f, 1.0f, 1.0f, 1.0f, 0.15f, 0.8f },
    // Index 4 = Clearcoat:   Grid-style (very smooth, strong Fresnel, deep color)
    { 0.06f, 0.95f, 1.0f, 1.0f, 1.0f, 0.15f, 1.5f },
};

// Paint probability weights per vehicle group [group][paintType]
// Indexed by VGROUP_* from vehicles.cpp
// Fancy types (Metallic, Clearcoat) get higher spawn rates
static const float paintWeights[][5] = {
    //                          Gloss  Metal  Matte  Satin  Clearcoat
    /* VGROUP_STANDARD  */  {  0.35f, 0.30f, 0.10f, 0.10f, 0.15f },
    /* VGROUP_SPORT     */  {  0.15f, 0.25f, 0.05f, 0.05f, 0.50f },
    /* VGROUP_MUSCLE    */  {  0.25f, 0.35f, 0.10f, 0.10f, 0.20f },
    /* VGROUP_CLASSIC   */  {  0.40f, 0.25f, 0.10f, 0.10f, 0.15f },
    /* VGROUP_LOWRIDER  */  {  0.15f, 0.40f, 0.05f, 0.15f, 0.25f },
    /* VGROUP_LUXURY    */  {  0.15f, 0.35f, 0.02f, 0.05f, 0.43f },
    /* VGROUP_TRUCK     */  {  0.35f, 0.20f, 0.20f, 0.10f, 0.15f },
    /* VGROUP_VAN       */  {  0.40f, 0.15f, 0.20f, 0.10f, 0.15f },
    /* VGROUP_UTILITY   */  {  0.40f, 0.10f, 0.30f, 0.10f, 0.10f },
    /* VGROUP_EMERGENCY */  {  0.50f, 0.15f, 0.10f, 0.10f, 0.15f },
    /* VGROUP_MILITARY  */  {  0.25f, 0.10f, 0.45f, 0.10f, 0.10f },
    /* VGROUP_BIKE      */  {  0.25f, 0.30f, 0.10f, 0.10f, 0.25f },
    /* VGROUP_BOAT      */  {  0.35f, 0.20f, 0.15f, 0.10f, 0.20f },
    /* VGROUP_AIRCRAFT  */  {  0.30f, 0.20f, 0.25f, 0.10f, 0.15f },
};

// ============================================================
// Light tints — indexed by VehicleEra from vehicles.cpp
// ============================================================

struct LightTint { float r, g, b; };

// [era][0=headlight, 1=taillight]
static const LightTint lightTints[][2] = {
    // VERA_PRE80: yellow sealed beam, orangey taillight
    { { 1.00f, 0.82f, 0.45f }, { 1.00f, 0.35f, 0.10f } },
    // VERA_80S: warm halogen, standard red
    { { 1.00f, 0.90f, 0.65f }, { 1.00f, 0.22f, 0.10f } },
    // VERA_90S: clear white, deep red
    { { 1.00f, 0.97f, 0.92f }, { 0.90f, 0.05f, 0.04f } },
    // VERA_UTILITY: amber, utilitarian red
    { { 1.00f, 0.85f, 0.55f }, { 1.00f, 0.30f, 0.12f } },
};

// ============================================================
// Glass tints — per vehicle class
// ============================================================

struct GlassTint { float r, g, b, strength; };

static const GlassTint glassDefaults = { 0.18f, 0.19f, 0.22f, 0.15f };
static const GlassTint glassCop      = { 0.06f, 0.07f, 0.10f, 0.50f };
static const GlassTint glassTaxi     = { 0.35f, 0.28f, 0.15f, 0.30f };
static const GlassTint glassFWD      = { 0.10f, 0.22f, 0.30f, 0.25f };

// ============================================================
// Lens policy - per-model lens/glass tint class
// ============================================================
// Keyed by GTA SA model id (data/vehicles.ide).
//
//   LENS_CLEAR   classic cruisers: low colour cast, high transmission.
//                Windshield and front lenses read as clear glass.
//   LENS_BLACKED stealth/FBI/SWAT: the historical blacked-out cop look.
//
// Any model not listed is LENS_CLEAR (the normal, non-blackout look).
// "police" in the report maps to the three stock cruisers 596-598
// (copcarla / copcarsf / copcarvg in this install's vehicles.ide) plus
// copcarru 599 (Ranger). FBI references: 490 (fbiranch) and 528
// (fbitruck); 601 (swatvan) stands in for the stealth/SWAT blackout.
//
// tint  = lens colour target, 0 = blacked out, 1 = clear/white.
// alpha = transmission, 1 = fully see-through, 0 = fully opaque.
enum LensClass { LENS_CLEAR = 0, LENS_BLACKED };

struct LensPolicy {
    int modelID;
    LensClass lensClass;
    float tint;
    float alpha;
    const char *name;
};

static const LensPolicy lensPolicyTable[] = {
    // Classic police cruisers - clear front lenses / windshield.
    { 596, LENS_CLEAR,   0.95f, 0.90f, "copcarla" },
    { 597, LENS_CLEAR,   0.95f, 0.90f, "copcarsf" },
    { 598, LENS_CLEAR,   0.95f, 0.90f, "copcarvg" },
    { 599, LENS_CLEAR,   0.95f, 0.90f, "copcarru" },
    // Stealth / FBI / SWAT - keep the blacked-out look.
    { 490, LENS_BLACKED, 0.10f, 0.15f, "fbiranch" },
    { 528, LENS_BLACKED, 0.10f, 0.15f, "fbitruck" },
    { 601, LENS_BLACKED, 0.10f, 0.15f, "swatvan"  },
};

// Unlisted models: CLEAR (no blackout).
static const LensPolicy lensPolicyDefault = { -1, LENS_CLEAR, 0.95f, 0.90f, "default" };

// Explicit entry for a model, or NULL when the default applies.
static const LensPolicy *
lensPolicyFind(int modelID)
{
    const int n = (int)(sizeof(lensPolicyTable) / sizeof(lensPolicyTable[0]));
    for(int i = 0; i < n; i++)
        if(lensPolicyTable[i].modelID == modelID)
            return &lensPolicyTable[i];
    return NULL;
}

static const LensPolicy *
lensPolicyFor(int modelID)
{
    const LensPolicy *p = lensPolicyFind(modelID);
    return p ? p : &lensPolicyDefault;
}

// Public policy query - this table is the ONE owner of the per-model
// lens/glass policy. Render-side code that needs the class or the label asks
// here instead of keeping a second table - a second copy re-applies the policy
// on top of the getters below, double-darkening a cruiser and lifting the FBI
// blackout. 0 = clear, 1 = blacked out.
int VehShaders_GetLensPolicy(int modelID){
    return lensPolicyFor(modelID)->lensClass == LENS_BLACKED ? 1 : 0;
}

const char *VehShaders_GetLensPolicyName(int modelID){
    return lensPolicyFor(modelID)->name;
}

// One bounded [LensPolicy] receipt: one line per explicit model (7 rows)
// plus one line for the default policy - at most 8 lines per run.
static void
lensPolicyReceipt(const LensPolicy *p, int modelID)
{
    static unsigned char reported[400];   // model id 400..799
    static bool defaultReported = false;
    if(p == &lensPolicyDefault){
        if(defaultReported) return;
        defaultReported = true;
    }else{
        if(modelID < 400 || modelID >= 800) return;
        if(reported[modelID - 400]) return;
        reported[modelID - 400] = 1;
    }
    dbglog("[LensPolicy] model=%d name=%s class=%s tint=%.2f alpha=%.2f",
           modelID, p->name,
           p->lensClass == LENS_BLACKED ? "BLACKED" : "CLEAR",
           p->tint, p->alpha);
}

// ============================================================
// Tire props — per era (CryEngine-style: specular/glossiness)
// ============================================================

struct TireProps { float specular, glossiness, tintR, tintG, tintB; };

// Tire properties per vehicle era
// Tint values control rubber color: lower = greyer/worn, higher = darker/newer
// PRE80/UTILITY: old, weathered tires — grey/brown rubber
// 80S: standard mid-age — medium grey
// 90S: newer cars — dark black rubber
static const TireProps tireTable[] = {
    { 0.04f, 0.08f, 0.55f, 0.50f, 0.45f },  // VERA_PRE80 — old grey rubber, worn brown tint
    { 0.04f, 0.10f, 0.40f, 0.38f, 0.35f },  // VERA_80S — standard grey rubber
    { 0.04f, 0.12f, 0.20f, 0.20f, 0.22f },  // VERA_90S — dark black, newer rubber
    { 0.04f, 0.06f, 0.50f, 0.45f, 0.40f },  // VERA_UTILITY — off-road, dusty grey-brown
};

// ============================================================
// Init — called once from vehiclePipe init
// ============================================================

static bool shadersInitialized = false;

void VehShaders_Init(const char *gameDir){
    if(shadersInitialized) return;
    // Do not latch on an empty game dir: the caller may retry once the path
    // is known; latching here would leave the vehicle DB permanently empty.
    if(!gameDir || !*gameDir){
        dbglog("VehShaders_Init: empty gameDir, deferring");
        return;
    }
    shadersInitialized = true;
    Vehicles_Init(gameDir);
    dbglog("VehShaders_Init: bridge initialized");
}

// ============================================================
// Paint type selection (deterministic per model via hash)
// ============================================================

int VehShaders_SelectPaintType(int modelID, unsigned int hash){
    int group = GetVehicleGroup(modelID);
    if(group < 0 || group >= 14) group = 0;
    float r = (float)(hash & 0xFFFF) / 65535.0f;
    const float *w = paintWeights[group];
    float cum = w[0];
    if(r > cum){ cum += w[1]; if(r <= cum) return 1; }
    if(r > cum){ cum += w[2]; if(r <= cum) return 2; }
    if(r > cum){ cum += w[3]; if(r <= cum) return 3; }
    if(r > cum) return 4;
    return 0;
}

// ============================================================
// PBR property queries (CryEngine-style: specular/glossiness)
// ============================================================

void VehShaders_GetPaintPBR(int paintType, float *specular, float *glossiness,
                             float *specularTintR, float *specularTintG, float *specularTintB,
                             float *noiseScale, float *edgeBlend){
    if(!specular || !glossiness || !specularTintR || !specularTintG ||
       !specularTintB || !noiseScale || !edgeBlend)
        return;
    // paintTable has 5 rows (0=Gloss .. 4=Clearcoat) and
    // VehShaders_SelectPaintType() can return 4, so the valid range is 0..4.
    // The old `> 3` clamp was an off-by-one that made Clearcoat unreachable.
    const int paintCount = (int)(sizeof(paintTable) / sizeof(paintTable[0]));
    if(paintType < 0 || paintType >= paintCount) paintType = 0;
    const PaintProps *p = &paintTable[paintType];
    *specular = p->specular;
    *glossiness = p->glossiness;
    *specularTintR = p->specularTintR;
    *specularTintG = p->specularTintG;
    *specularTintB = p->specularTintB;
    *noiseScale = p->noiseScale;
    *edgeBlend = p->edgeBlend;
}

// ============================================================
// Paint markers - material colour -> paint slot
// ============================================================
// A paint panel's DFF material colour is a sentinel, not a colour: the
// renderer replaces it with a carcols colour. The packing the game reads is
// r | g<<8 | b<<16 (src/rw/defaultFuncs.cpp:512), so RwRGBA(0x3C,0xFF,0x00)
// prints as 0x00FF3C.
//
// Only 0x00FF3C (primary, carcols index 0) and 0xAF00FF (secondary, index 1)
// are established paint slots (docs/reports/cop-vs-taxi.md:43-44 - the
// cruiser carries the secondary marker on 27 materials, the taxi none).
// The four lens markers and the remaining two sentinels are recognised as
// markers but have no proven carcols index, so they are NOT paint slots.
// An unknown colour is NONE, never body paint: defaulting a marker to the
// body would paint a panel with the wrong car colour.
enum {
    PAINTMARK_NONE = 0,   // not a paint marker
    PAINTMARK_BODY,       // body paint; idx = carcols index (0 primary, 1 secondary)
    PAINTMARK_LIGHT,      // lens marker; no carcols index established
    PAINTMARK_OTHER,      // marker family, slot not established
};

struct PaintMarkInfo {
    unsigned int rgb;     // r | g<<8 | b<<16
    int type;             // PAINTMARK_*
    int idx;              // carcols index for PAINTMARK_BODY, else -1
};

static const PaintMarkInfo paintMarkTable[] = {
    { 0x00FF3C, PAINTMARK_BODY,  0 },   // primary car colour
    { 0xAF00FF, PAINTMARK_BODY,  1 },   // secondary car colour
    { 0x00AFFF, PAINTMARK_LIGHT, -1 },
    { 0x00FFB9, PAINTMARK_LIGHT, -1 },
    { 0xC8FF00, PAINTMARK_LIGHT, -1 },
    { 0x003CFF, PAINTMARK_LIGHT, -1 },
    { 0xFF00FF, PAINTMARK_OTHER, -1 },
    { 0xFFFF00, PAINTMARK_OTHER, -1 },
};

// Classify a packed material colour. *outIdx receives the carcols index for
// PAINTMARK_BODY and -1 otherwise (outIdx may be NULL).
int VehShaders_ClassifyPaintMarker(unsigned int rgb, int *outIdx){
    const int n = (int)(sizeof(paintMarkTable) / sizeof(paintMarkTable[0]));
    for(int i = 0; i < n; i++){
        if(paintMarkTable[i].rgb != rgb)
            continue;
        if(outIdx) *outIdx = paintMarkTable[i].idx;
        return paintMarkTable[i].type;
    }
    if(outIdx) *outIdx = -1;
    return PAINTMARK_NONE;
}

// Bounded receipt: at most 10 distinct markers per session, one line each,
// keyed on the packed colour. The table IS the bound, so a modded DFF with
// thousands of marker materials cannot flood the log.
enum { PAINTMARK_RECEIPT_MAX = 10 };

static unsigned int paintMarkLogged[PAINTMARK_RECEIPT_MAX];
static int paintMarkLoggedCount = 0;

static bool
paintMarkAlreadyLogged(unsigned int rgb)
{
    for(int i = 0; i < paintMarkLoggedCount; i++)
        if(paintMarkLogged[i] == rgb)
            return true;
    return false;
}

// carcols1/2 are the vehicle's carcols indices when the caller knows them,
// -1 otherwise: the pair lives on the CVehicle instance at runtime, and this
// bridge has no carcols source (vehicles.cpp parses none).
static void
paintMarkReceipt(const RpMaterial *mat, unsigned int rgb, int type, int idx,
                 int carcols1, int carcols2)
{
    if(!mat || paintMarkLoggedCount >= PAINTMARK_RECEIPT_MAX || paintMarkAlreadyLogged(rgb))
        return;
    paintMarkLogged[paintMarkLoggedCount++] = rgb;
    dbglog("[PaintMark] mat=%p col=0x%08X -> type=%d idx=%d carcols=(%d,%d)",
           (const void*)mat, rgb, type, idx, carcols1, carcols2);
}

// Walk one atomic's materials and receipt each distinct marker. Called from
// VehShaders_GetModelIndex(): the only bridge entry that receives the atomic
// (and with it the materials) on every vehicle draw. The single-slot memo is
// enough because one atomic's meshes are drawn consecutively; once the
// 10-marker budget is spent, scan and memo are skipped entirely.
static RpAtomic *paintMarkLastAtomic;
static RpGeometry *paintMarkLastGeometry;

static void
paintMarkScanAtomic(RpAtomic *atomic, int carcols1, int carcols2)
{
    if(paintMarkLoggedCount >= PAINTMARK_RECEIPT_MAX)
        return;
    if(!atomic)
        return;
    RpGeometry *geo = atomic->geometry;
    // Same atomic slot recycled with a new geometry must be rescanned; the
    // old pointer-only memo skipped its receipts.
    if(atomic == paintMarkLastAtomic && geo == paintMarkLastGeometry)
        return;
    paintMarkLastAtomic = atomic;
    paintMarkLastGeometry = geo;
    if(!geo)
        return;
    const int n = RpGeometryGetNumMaterials(geo);
    for(int i = 0; i < n && paintMarkLoggedCount < PAINTMARK_RECEIPT_MAX; i++){
        RpMaterial *mat = RpGeometryGetMaterial(geo, i);
        if(!mat)
            continue;
        const unsigned int rgb = (unsigned int)mat->color.red |
                                 ((unsigned int)mat->color.green << 8) |
                                 ((unsigned int)mat->color.blue << 16);
        int idx = -1;
        const int type = VehShaders_ClassifyPaintMarker(rgb, &idx);
        if(type == PAINTMARK_NONE)
            continue;
        paintMarkReceipt(mat, rgb, type, idx, carcols1, carcols2);
    }
}

// ============================================================
// Light tint queries
// ============================================================
// The table above is the raw era palette; the getters tone it to the
// reference lens look (ref vehiclePipe.cpp:3749-3757) so the consumer
// (vehiclePipe.cpp:2711-2727) receives final, de-yellowed values and does
// not need a second copy of the formula:
//   headlight: pull 70% toward neutral white   c += (1-c)*0.70
//   taillight: force red, clamp green/blue     r=1, g<=0.16, b<=0.10
//
// Headlight before -> after:
//   PRE80   (1.00,0.82,0.45) -> (1.00,0.946,0.835)   yellow sealed beam
//   80S     (1.00,0.90,0.65) -> (1.00,0.970,0.895)   warm halogen
//   90S     (1.00,0.97,0.92) -> (1.00,0.991,0.976)   clear white (nearly unchanged)
//   UTILITY (1.00,0.85,0.55) -> (1.00,0.955,0.865)   amber
// Taillight before -> after:
//   PRE80   (1.00,0.35,0.10) -> (1.00,0.16,0.10)
//   80S     (1.00,0.22,0.10) -> (1.00,0.16,0.10)
//   90S     (0.90,0.05,0.04) -> (1.00,0.05,0.04)     red lifted, still deep
//   UTILITY (1.00,0.30,0.12) -> (1.00,0.16,0.10)

void VehShaders_GetHeadlightTint(int modelID, float *r, float *g, float *b){
    if(!r || !g || !b) return;
    int era = GetVehicleEraByID(modelID);
    if(era < 0 || era > 3) era = 1;
    *r = lightTints[era][0].r + (1.00f - lightTints[era][0].r) * 0.70f;
    *g = lightTints[era][0].g + (1.00f - lightTints[era][0].g) * 0.70f;
    *b = lightTints[era][0].b + (1.00f - lightTints[era][0].b) * 0.70f;

    // Lens policy: CLEAR barely touches the era tint (low cast, high
    // transmission); BLACKED pulls it toward the dark lens colour.
    const LensPolicy *p = lensPolicyFor(modelID);
    lensPolicyReceipt(p, modelID);
    float w = 1.0f - p->alpha;   // how much the policy colour replaces the era tint
    *r = *r * (1.0f - w) + p->tint * w;
    *g = *g * (1.0f - w) + p->tint * w;
    *b = *b * (1.0f - w) + p->tint * w;
}

void VehShaders_GetTaillightTint(int modelID, float *r, float *g, float *b){
    if(!r || !g || !b) return;
    // UNIFORM TAIL TINT (docs/reports/final-fixes-approval.md §3a): the clamp
    // was era-dependent (min(lightTints[era][1], 0.16/0.10)), so two cars in
    // the same traffic shot could resolve to different rear-lens hues — the
    // "some lights normal, some broken" uniformity row. The clamp ceiling is
    // now the value for EVERY era: red-dominant (r=1.0) with a fixed, day-
    // neutral g=0.16 / b=0.10. Every rear moves together; the LensPolicy
    // interpolation below is unchanged, so the blackout models still dim.
    *r = 1.00f;
    *g = 0.16f;
    *b = 0.10f;

    // Same policy, but the tail lens stays red-dominant: only its
    // brightness follows tint/alpha.
    const LensPolicy *p = lensPolicyFor(modelID);
    lensPolicyReceipt(p, modelID);
    float w = 1.0f - p->alpha;
    *r = *r * (1.0f - w) + (0.35f + 0.65f * p->tint) * w;
    *g = *g * (1.0f - w) + (p->tint * 0.16f) * w;
    *b = *b * (1.0f - w) + (p->tint * 0.10f) * w;
}

// ============================================================
// Glass tint query
// ============================================================

void VehShaders_GetGlassTint(int modelID, float *r, float *g, float *b, float *strength){
    if(!r || !g || !b || !strength) return;
    const LensPolicy *p = lensPolicyFor(modelID);
    lensPolicyReceipt(p, modelID);

    // Cop glass (cruisers, FBI, SWAT) is policy-driven: interpolate
    // between the clear default and the historical dark cop glass by
    // transmission. Non-cop models keep their class tints.
    if(IsVehicleCopByID(modelID) || lensPolicyFind(modelID) != NULL){
        float dark = 1.0f - p->alpha;   // 0 = clear, 1 = blacked out
        *r = (glassDefaults.r * (1.0f - dark) + glassCop.r * dark) * p->tint;
        *g = (glassDefaults.g * (1.0f - dark) + glassCop.g * dark) * p->tint;
        *b = (glassDefaults.b * (1.0f - dark) + glassCop.b * dark) * p->tint;
        *strength = glassDefaults.strength * (1.0f - dark) + glassCop.strength * dark;
        return;
    }

    const GlassTint *gt;
    if(IsVehicleTaxiByID(modelID))     gt = &glassTaxi;
    else if(IsVehicleFWDByID(modelID))  gt = &glassFWD;
    else                               gt = &glassDefaults;
    *r = gt->r; *g = gt->g; *b = gt->b; *strength = gt->strength;
}

// ============================================================
// Tire prop query
// ============================================================

void VehShaders_GetTireProps(int modelID, float *specular, float *glossiness,
                              float *tintR, float *tintG, float *tintB){
    if(!specular || !glossiness || !tintR || !tintG || !tintB) return;
    int era = GetVehicleEraByID(modelID);
    if(era < 0 || era > 3) era = 1;
    const TireProps *t = &tireTable[era];
    *specular = t->specular;
    *glossiness = t->glossiness;
    *tintR = t->tintR;
    *tintG = t->tintG;
    *tintB = t->tintB;
}

// ============================================================
// Texture name detection (mesh type identification)
// All detection delegates to VehShaders_GetSurfaceType() —
// single source of truth using vehicles.txd texture names.
// ============================================================

bool VehShaders_IsTireTexture(const char *texName){
    return texName && VehShaders_GetSurfaceType(texName) == SURFACE_CAR_TIRE;
}

bool VehShaders_IsHeadlightTexture(const char *texName){
    return texName && VehShaders_GetSurfaceType(texName) == SURFACE_CAR_HEADLIGHT;
}

bool VehShaders_IsTaillightTexture(const char *texName){
    return texName && VehShaders_GetSurfaceType(texName) == SURFACE_CAR_TAILLIGHT;
}

// Hardware (trim/chrome/arch/pillar/molding) nouns. A name carrying one of
// these is body hardware, never glazing - but the shared ordered name table is
// first-match-wins: "window_trim" is claimed by the "window" row before the
// "trim" row is ever consulted (brdfLibrary.h:691 vs :693), and the "trim" row
// itself is unreachable because "rim" (CAR_WHEEL) sits above it (:674). The
// alpha fallback below then also claims any sub-200-alpha hardware texture.
// Veto the hardware families here, at the vehicle boundary, so they reach the
// opaque path where frame-name chrome promotion (VehShaders_FrameNameIsChrome)
// can classify them; the ordered table keeps its documented order.
static bool
vehNameIsHardware(const char *name)
{
    static const char *hardware[] = {
        "trim", "chrome", "arch", "molding", "moulding", "pillar",
    };
    for(size_t i = 0; i < sizeof(hardware)/sizeof(hardware[0]); i++)
        if(strstri(name, hardware[i]))
            return true;
    return false;
}

// SA car-paint textures: the DFF source name "remap<car>92body*" arrives at
// runtime as "#emap<car>92body*" (the engine's #emap swap), and paintjob
// bodies "<car>92body256a/b/c" carry the same "92body" token. A paint body
// is NEVER glass, whatever the material alpha says - the alpha fallback in
// VehShaders_IsGlassTexture used to claim these (runtime car-colour alpha
// 32/48/64 < 200) and route them to Glass_Vehicle: flat panels with no
// clearcoat/env, i.e. "some cars have no reflections"
// (docs/reports/upstream-rootcause-veflect-yellow.md §4.1).
// Case-insensitive; "#emap"/"remap" match at position 0 only, "92body"
// anywhere. Shared with vehicle_glass.cpp's ghost guard (extern'd there),
// so both veto sites use ONE predicate. Real glass names (windscreen*,
// *glass*, *window*, vehicleshatter128, ...) match none of the three rules.
bool vehNameIsPaintTexture(const char *n){
    if(!n || !n[0]) return false;
    if(strstri(n, "92body")) return true;
    if(_strnicmp(n, "#emap", 5) == 0) return true;
    if(_strnicmp(n, "remap", 5) == 0) return true;
    return false;
}

bool VehShaders_IsGlassTexture(const char *texName, bool hasAlpha, unsigned char alpha){
    // Hardware never takes the glass path, whatever the name table or the
    // alpha fallback below says (see vehNameIsHardware).
    if(texName && vehNameIsHardware(texName))
        return false;
    // Paint veto (report §4-A): a car-paint body is NEVER glass, at any
    // alpha - it sits BEFORE the positive name match too, so paint wins
    // over every rule. Without it the alpha fallback below claimed
    // #emap/92body paint bodies and sent them down Glass_Vehicle.
    if(vehNameIsPaintTexture(texName))
        return false;
    // Positive match: known glass texture names from vehicles.txd
    if(texName && VehShaders_GetSurfaceType(texName) == SURFACE_CAR_GLASS)
        return true;
    // Fallback: alpha-based elimination for modded vehicles with unknown names
    if(!hasAlpha || alpha >= 200) return false;
    if(VehShaders_IsHeadlightTexture(texName)) return false;
    if(VehShaders_IsTaillightTexture(texName)) return false;
    // The fallback is for names the table does NOT know. A name it already
    // classified as another vehicle material (wheel, chrome, plastic, rubber,
    // dirt, ...) is not glass evidence just because the material alpha is
    // <200. BODY keeps its historical fallback - the ghost guard in
    // vehClassifyMesh owns that demotion - and GLASS is the positive match
    // above.
    int st = texName ? VehShaders_GetSurfaceType(texName) : SURFACE_DEFAULT;
    if(st != SURFACE_DEFAULT && st != SURFACE_CAR_BODY && st != SURFACE_CAR_GLASS)
        return false;
    return true;
}

// ============================================================
// Surface-type memo (AN3 #3 / PA2 #3)
//
// VehShaders_GetSurfaceType runs 30-60 strstri() probes (each
// O(len*pattern)) and is queried up to 5x per mesh (glass, ghost
// guard, tail, head, tire, paint). The texName handed in is
// RwTexture::name (vehiclePipe.cpp:2819) - a string owned by the
// texture - so its pointer is a stable key while the texture
// lives. 128-slot direct-mapped memo; the stored hash + length
// re-check guards against a recycled pointer whose contents changed.
// The generation stamp is reserved for a future texture/pipe release
// path to drop every entry at once; today it stays 1.
// ============================================================

enum { SURFACE_MEMO_SLOTS = 128 };

struct SurfaceMemoEntry {
    const char *name;    // RwTexture-owned name pointer
    unsigned int hash;   // FNV-1a of name at store time
    unsigned int len;    // name length at store time
    unsigned int stamp;  // surfaceMemoGeneration when stored
    int result;          // SURFACE_* verdict
};

static SurfaceMemoEntry surfaceMemo[SURFACE_MEMO_SLOTS];
static unsigned int surfaceMemoGeneration = 1;

// FNV-1a over the name; also returns its length.
static unsigned int
surfaceNameHash(const char *s, unsigned int *lenOut)
{
    unsigned int h = 2166136261u;
    unsigned int n = 0;
    while(s[n]){
        h ^= (unsigned char)s[n];
        h *= 16777619u;
        n++;
    }
    if(lenOut) *lenOut = n;
    return h;
}

// Unmemoized classification - a thin adapter over the shared ordered name
// table (brdfLibrary.h). The vehicle-scoped rows reproduce the old vehicle
// table's priority order (tail/rear/brake lenses before the headlight rows,
// wheel_rubber before wheel, ...) and the shared Default becomes the vehicle
// body default at this boundary. World-only rows never apply here, so the
// verdict for every name the old table recognized is unchanged.
static int
surfaceTypeClassify(const char *texName)
{
    return ClassifyVehicleSurface(texName);
}

// Get unified surface type from vehicle texture name
// Returns SURFACE_CAR_* for vehicle-specific materials
int VehShaders_GetSurfaceType(const char *texName){
    if(!texName || !texName[0]) return SURFACE_DEFAULT;

    unsigned int len;
    unsigned int hash = surfaceNameHash(texName, &len);
    SurfaceMemoEntry *e = &surfaceMemo[(hash ^ (unsigned int)((size_t)texName >> 4)) & (SURFACE_MEMO_SLOTS - 1)];
    if(e->stamp == surfaceMemoGeneration && e->name == texName &&
       e->hash == hash && e->len == len)
        return e->result;

    int result = surfaceTypeClassify(texName);
    e->name = texName;
    e->hash = hash;
    e->len = len;
    e->stamp = surfaceMemoGeneration;
    e->result = result;
    return result;
}

// ============================================================
// Dirt level from CVehicle (offset 0x4B0, 0.0=clean, 15.0=max dirt)
// ============================================================

// Get dirt level from a CVehicle pointer
// Returns normalized dirt level 0.0 (clean) to 1.0 (max dirt)
float VehShaders_GetDirtLevel(void *vehicle){
    if(!vehicle) return 0.0f;
    // CVehicle::m_fDirtLevel at offset 0x4B0
    float dirtLevel = *(float*)((char*)vehicle + 0x4B0);
    if(!std::isfinite(dirtLevel)) return 0.0f;
    // Normalize from 0-15 to 0-1
    return max(0.0f, min(dirtLevel / 15.0f, 1.0f));
}

// Apply dirt modification to PBR properties (CryEngine-style)
// Dirt increases roughness (reduces glossiness), reduces specular
void VehShaders_ApplyDirtToPBR(float dirtLevel, float *specular, float *glossiness, float *specularTintR, float *specularTintG, float *specularTintB){
    if(!specular || !glossiness || !specularTintR || !specularTintG || !specularTintB) return;
    if(!std::isfinite(dirtLevel)) dirtLevel = 0.0f;
    else if(dirtLevel < 0.0f) dirtLevel = 0.0f;
    else if(dirtLevel > 1.0f) dirtLevel = 1.0f;
    // Dirt makes surfaces rougher (lower glossiness) and less reflective (lower specular)
    *glossiness = max(*glossiness * (1.0f - dirtLevel * 0.60f), 0.05f);
    *specular = max(*specular * (1.0f - dirtLevel * 0.40f), 0.02f);
    // Dirt tint (brownish-grey)
    *specularTintR = *specularTintR * (1.0f - dirtLevel * 0.3f) + dirtLevel * 0.15f;
    *specularTintG = *specularTintG * (1.0f - dirtLevel * 0.3f) + dirtLevel * 0.10f;
    *specularTintB = *specularTintB * (1.0f - dirtLevel * 0.3f) + dirtLevel * 0.05f;
}

// ============================================================
// Model index extraction (atomic -> clump -> owning entity)
// ============================================================
// CVisibilityPlugins__GetAtomicId (game 0x732370) returns the ATOMIC's
// visibility id (the flag/part bits the noFx tests read at
// vehiclePipe.cpp:612 etc.), NOT the vehicle model index: on vehicle
// atomics it reads 0 (or an unrelated part id), so every per-model
// consumer - era lens/tire tints, LensPolicy, cop/taxi detection, paint
// type selection - was fed model 0 and always took the default row
// (docs/reports/upstream-rootcause-veflect-yellow.md §1.2).
//
// The authoritative model id lives on the CEntity that owns the clump
// (CEntity::m_nModelIndex, src/rw/gta.h:109). The render cb only hands
// us the atomic, so resolve:
//   atomic -> RpAtomicGetClump -> scan the game renderer's visible and
//   visible-LOD entity lists for the owner (e->m_pRWObject == clump).
// The list/count addresses are the same instruction operands and globals
// envmap.cpp:423-426 already recovers; both lists are scanned because
// distance-LOD vehicles render out of ms_aVisibleLodPtrs.
//
// Bounded: one memo slot keyed (clump, renderFrame), so each atomic pays
// at most ONE O(visible) scan per frame and a streamed-out/clump-reused
// model can never survive into the next frame. Miss (entity not in either
// list this frame) falls back to the visibility id below - the pre-fix
// value, i.e. the default policy row, never a wrong row. Entity reads are
// SEH-fenced (a stale/mid-build list must not take the draw down).
static int vehModelIndexFromEntity(RpClump *clump)
{
    static RpClump *s_clump = NULL;
    static unsigned int s_frame = 0;
    static int s_model = 0;
    if(!clump) return 0;
    const unsigned int frame = (unsigned int)RWSRCGLOBAL(renderFrame);
    if(clump == s_clump && frame == s_frame)
        return s_model;

    int model = 0;
    __try {
        // Operand idiom copied from envmap.cpp:423-424 (q.v. for why the
        // array base is read out of the instruction stream); counts are the
        // plain globals of envmap.cpp:425-426. Both lists are [1000].
        CEntity **lists[2] = {
            *(CEntity***)(0x553526 + 3),
            *(CEntity***)(0x5534F2 + 3),
        };
        const int counts[2] = { *(int*)0xB76844, *(int*)0xB76840 };
        for(int li = 0; li < 2 && model == 0; li++){
            CEntity **list = lists[li];
            int n = counts[li];
            if(!list || n <= 0)
                continue;
            if(n > 1000) n = 1000;
            for(int i = 0; i < n; i++){
                CEntity *e = list[i];
                if(!e) continue;
                if(e->m_pRWObject != (RwObject*)clump) continue;
                model = (int)e->m_nModelIndex;
                break;
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER){
        model = 0;   // stale list / transient fault -> fall back below
    }
    s_clump = clump;
    s_frame = frame;
    s_model = model;
    return model;
}

int VehShaders_GetModelIndex(void *atomic){
    // Paint-marker receipt rides this per-atomic entry (see paintMarkScanAtomic).
    if(!atomic) return 0;
    paintMarkScanAtomic((RpAtomic*)atomic, -1, -1);
    // Preferred: the real model index from the entity that owns the clump.
    RpClump *clump = RpAtomicGetClump((RpAtomic*)atomic);
    if(clump){
        const int model = vehModelIndexFromEntity(clump);
        if(model > 0)
            return model;
    }
    // Fallback: the visibility id, exactly the pre-fix value, so an
    // unresolvable atomic keeps its old receipt/policy behaviour.
    unsigned short atomId = CVisibilityPlugins__GetAtomicId((RpAtomic*)atomic);
    return atomId & 0x7FF;
}

// ============================================================
// Part C — chrome by atomic FRAME name (chassis node names like
// "bumper_f", "trim_side", "exhaust", "grille", ...).
//
// Precedent: chars.cpp:189-194 walks ped clumps with GetFrameNodeName
// (game fn 0x72FB30). Walk the atomic frame + RwFrameGetParent chain,
// case-insensitive keyword match. Marker: OR bit 3 (value 8) into the
// material's surfaceProps.specular float LSBs — bits 0-2 are stock SA
// MatFX flags (env1/env2/spec), bit 3 is free (float perturbed by ~4
// ULP, same precedent as stock's own flag packing).
//
// Cache: 64-slot direct-mapped on (full atomic id, atomic pointer) —
// GetModelIndex (&0x7FF) is model-level, useless per-atomic; the pointer
// disambiguates. Miss = one frame-name walk (cheap), then bit 3 sticks.
// ============================================================

static const char *chromeFrameKeywords[] = {
    "chrome", "bumper", "trim", "exhaust", "grille", "muffler", "wing", "spoiler",
};

// Set bit 3 on every material of the atomic's geometry (one-shot marker).
static void
markAtomicMaterialsChrome(RpAtomic *atomic)
{
    if(!atomic || !atomic->geometry)
        return;
    RpGeometry *geom = atomic->geometry;
    int n = RpGeometryGetNumMaterials(geom);
    for(int i = 0; i < n; i++){
        RpMaterial *mat = RpGeometryGetMaterial(geom, i);
        if(!mat) continue;
        RwUInt32 flags = *(RwUInt32*)&mat->surfaceProps.specular;
        if(!(flags & 8))
            *(RwUInt32*)&mat->surfaceProps.specular = flags | 8;
    }
}

bool VehShaders_FrameNameIsChrome(RpAtomic *atomic){
    // Toggle OFF = never chrome by frame name, even if bits were pre-set.
    if(!config || !config->vehAutoChrome || !atomic)
        return false;

    // Fast path: bit 3 already marked (previous frame's walk, or a mod).
    {
        RwUInt32 flags = 0;
        if(atomic->geometry && RpGeometryGetNumMaterials(atomic->geometry) > 0){
            RpMaterial *mat = RpGeometryGetMaterial(atomic->geometry, 0);
            if(mat)
                flags = *(RwUInt32*)&mat->surfaceProps.specular;
        }
        if(flags & 8)
            return true;
    }

    // Direct-mapped cache: key on (full atomic id, pointer). Stores the VERDICT
    // (chrome or not) — a bare pointer hit must NOT re-mark a non-chrome atomic.
    static struct { unsigned short id; RpAtomic *ptr; bool chrome; } cache[64];
    unsigned short atomId = CVisibilityPlugins__GetAtomicId(atomic);
    int slot = (atomId ^ (unsigned short)((size_t)atomic >> 4)) & 63;
    if(cache[slot].ptr == atomic && cache[slot].id == atomId){
        if(cache[slot].chrome){
            // Hit chrome but bit 3 clear — geometry materials were swapped/
            // re-created after the mark; re-mark and report chrome.
            markAtomicMaterialsChrome(atomic);
            return true;
        }
        return false; // known non-chrome atomic — skip the frame walk
    }

    // Miss: walk the frame chain.
    RwFrame *frame = RpAtomicGetFrame(atomic);
    bool match = false;
    for(int depth = 0; frame && depth < 16; depth++, frame = RwFrameGetParent(frame)){
        char *name = GetFrameNodeName(frame);
        if(!name || !name[0])
            continue;
        for(size_t k = 0; k < sizeof(chromeFrameKeywords)/sizeof(chromeFrameKeywords[0]); k++)
            if(strstri(name, chromeFrameKeywords[k])){ match = true; break; }
        if(match) break;
    }

    if(match)
        markAtomicMaterialsChrome(atomic);

    cache[slot].id = atomId;
    cache[slot].ptr = atomic;
    cache[slot].chrome = match;
    return match;
}


// ============================================================
// Area-based color saturation system
// GTA SA zones: Richman, Rodeo, Hollywood/Beverly Hills, Vinewood
// ============================================================

enum VehColorArea {
    COLORAREA_DEFAULT = 0,      // Standard LA — moderate saturation
    COLORAREA_RICHMAN,          // Rich hills — high saturation, any color
    COLORAREA_RODEO,            // Beverly Hills — very high saturation
    COLORAREA_HOLLYWOOD,        // Hollywood/Vinewood — craziest colors only
    COLORAREA_INDUSTRIAL,       // Industrial — lower saturation
    COLORAREA_COUNT
};

// Minimum saturation thresholds per area
// 0.0 = any color allowed, 1.0 = only fully saturated colors
static const float minSaturation[] = {
    0.15f,  // DEFAULT — moderate minimum
    0.30f,  // RICHMAN — rejects boring colors
    0.40f,  // RODEO — high saturation minimum
    0.55f,  // HOLLYWOOD — only craziest colors pass
    0.05f,  // INDUSTRIAL — almost anything allowed
};

// Maximum brightness cap per area (prevents washed-out colors)
static const float maxBrightness[] = {
    0.85f,  // DEFAULT
    0.95f,  // RICHMAN
    1.00f,  // RODEO
    1.00f,  // HOLLYWOOD
    0.80f,  // INDUSTRIAL
};

// Random color with saturation filtering
// Returns true if color passes area filter, false if rejected (should re-roll)
bool VehShaders_CheckColorSaturation(float r, float g, float b, int area){
    if(!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return false;
    if(area < 0 || area >= COLORAREA_COUNT) area = COLORAREA_DEFAULT;

    // Calculate HSL saturation from RGB
    float maxC = max(max(r, g), b);
    float minC = min(min(r, g), b);
    float luma = (maxC + minC) * 0.5f;
    float sat = 0.0f;
    if(maxC > 0.001f){
        float delta = maxC - minC;
        sat = delta / maxC;  // HSV saturation (simpler than HSL for filtering)
    }

    // Reject if below minimum saturation for this area
    if(sat < minSaturation[area])
        return false;

    // Reject if too bright/washed out
    if(luma > maxBrightness[area])
        return false;

    return true;
}

// Generate a random color for a vehicle in a given area
// Uses hash for deterministic per-vehicle randomness
// Applies saturation filtering — rejects boring colors
void VehShaders_GenerateColor(unsigned int hash, int area,
    float *outR, float *outG, float *outB)
{
    if(!outR || !outG || !outB) return;
    if(area < 0 || area >= COLORAREA_COUNT) area = COLORAREA_DEFAULT;

    float minSat = minSaturation[area];
    float maxBri = maxBrightness[area];

    // Generate base color from hash (HSV space for better control)
    float h = (float)(hash & 0xFF) / 255.0f;  // hue [0,1]
    float s = (float)((hash >> 8) & 0xFF) / 255.0f;  // saturation [0,1]
    float v = (float)((hash >> 16) & 0xFF) / 255.0f;  // value [0,1]

    // Scale saturation: minimum from area, maximum always 1.0
    s = minSat + s * (1.0f - minSat);

    // Scale brightness: cap from area
    v = v * maxBri;

    // HSV to RGB conversion
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h * 6.0f, 2.0f) - 1.0f));
    float m = v - c;

    float r, g, b;
    if(h < 1.0f/6.0f)      { r = c; g = x; b = 0; }
    else if(h < 2.0f/6.0f) { r = x; g = c; b = 0; }
    else if(h < 3.0f/6.0f) { r = 0; g = c; b = x; }
    else if(h < 4.0f/6.0f) { r = 0; g = x; b = c; }
    else if(h < 5.0f/6.0f) { r = x; g = 0; b = c; }
    else                    { r = c; g = 0; b = x; }

    *outR = r + m;
    *outG = g + m;
    *outB = b + m;
}

// Determine color area from vehicle position (X,Y world coords)
// GTA SA map zones: Richman = northwest hills, Rodeo = west coast,
// Hollywood = north-central, Industrial = east/south
int VehShaders_GetColorArea(float posX, float posY){
    // Richman (northwest hills — richest area)
    if(posX < -1000.0f && posY > 1000.0f)
        return COLORAREA_RICHMAN;

    // Rodeo (west coast — Beverly Hills equivalent)
    if(posX < -500.0f && posY > 0.0f && posY < 1500.0f)
        return COLORAREA_RODEO;

    // Hollywood/Vinewood (north-central — craziest colors)
    if(posX > -500.0f && posX < 500.0f && posY > 1500.0f)
        return COLORAREA_HOLLYWOOD;

    // Industrial (east/south — muted colors)
    if(posX > 1000.0f || posY < -1000.0f)
        return COLORAREA_INDUSTRIAL;

    return COLORAREA_DEFAULT;
}

// Get minimum saturation for a world position
float VehShaders_GetMinSaturation(float posX, float posY){
    return minSaturation[VehShaders_GetColorArea(posX, posY)];
}
