// water_body.cpp - water.dat body classification: poly table, spatial
// grid, per-vertex classify (split from waterPipe.cpp).
#include "water_shared.h"


// ============================================================
// Water body classification (waterBodyClassify)
//
// CPU per-vertex classify at water-quad flush: the Im3D TempBuffer verts are
// point-tested against a table built once from SA's water.dat tables, and the
// resulting (bodyType, blend, aspect) triple is written into the RwIm3DVertex
// NORMAL channel — Water_VS declared NORMAL but never read it, so the channel
// is free. Water_VS forwards it to the PS as TEXCOORD5:
//
//   TEXCOORD5 = (bodyType code, bodyBlend, signed aspect, 0)
//     bodyType : 0=OCEAN 1=SHALLOW 2=INTERIOR 3=RIVER 4=POND 5=LAKE
//     bodyBlend: 0..1; ramps to 0 within 5 m of an edge that borders a
//                DIFFERENT-type plane so type boundaries cross-fade, while
//                same-type quad seams stay at 1.0 (no checkerboard dips)
//     signed aspect: sign = plane long axis (+ = X, - = Y), |z| = extent
//                ratio >= 1 (capped 64) — SPARE for the PS today
//
//   PS c14 = (bodyType, edgeBlend, foamScale, shoreScale)
//     .x/.y draw-level FALLBACKS for TEXCOORD5.x/.y; uploaded (0, 2e-4) here
//     .z/.w optional GLOBAL fine-tunes (0 = unset = 1.0) — left 0
//   PS c15 = (normScale, opacityScale, glitterScale, spare) — all 0 (unset)
//   VS c10 = (classifyGate, 0, 0, 0) — .x == 1 => TEXCOORD5 carries live
//     codes, 0 => the VS zeroes the channel. OFF = TEXCOORD5 0 + c14/c15 0 =>
//     every scale pinned to exactly 1.0 (pre-classify algebra).
//
// >>> STRUCT LAYOUTS — VERIFIED by disassembly of gta_sa.exe v1.0 US: <<<
//   AddWaterLevelVertex 0x6E5A40: sizeof(CWaterVertex) == 20 (0x14):
//     +0 int16 x, +2 int16 y, +4 float z, +8 bigWaves, +12 smallWaves,
//     +16 int8 flowX, +17 int8 flowY, +18 pad
//   AddWaterLevelQuad 0x6E815B: stride 0xA: +0 uint16 verts[4], +8 flags:
//     bit0 bToBeRendered, bit1 bInvisible, bit2 bLimitedDepth
//   AddWaterLevelTriangle 0x6E7E75: stride 8, flags byte at +6.
//   Counts: NumWaterTriangles 0xC22884 / NumWaterQuads 0xC22888 /
//           NumWaterVertices 0xC2288C (gta-reversed WaterLevel.h:98-103).
//
// Runs ONLY from waterPipe_setRenderState at the point of no return: the
// main.cpp gate hands the buffer to the vanilla draw whenever we bail, and
// the vanilla draw must see pristine normals.
// ============================================================

// water.dat: 301 quads + 6 triangles max (gta-reversed VALIDATE_SIZE).
#define WATER_MAX_POLYS  307
// Blend ramp in metres.
static const float WBODY_RAMP_M = 5.0f;
// World is +-3000 (AddWaterLevelVertex clamps to 0xBB8) — read sanity band.
static const int   WBODY_XY_MAX = 3100;

// Fixed SA water.dat tables (verified addresses above).
static const DWORD ADDR_NUMTRIS     = 0xC22884;
static const DWORD ADDR_NUMQUADS    = 0xC22888;
static const DWORD ADDR_NUMVERTS    = 0xC2288C;
static const DWORD ADDR_TRIANGLES   = 0xC22854;
static const DWORD ADDR_QUADS       = 0xC21C90;
static const DWORD ADDR_VERTS       = 0xC22910;
static const int   WATER_VTX_STRIDE = 20;   // sizeof(CWaterVertex), disassembled

enum WaterBodyCode {
    WBODY_OCEAN    = 0,
    WBODY_SHALLOW  = 1,
    WBODY_INTERIOR = 2,
    WBODY_RIVER    = 3,
    WBODY_POND     = 4,
    WBODY_LAKE     = 5
};

struct WaterBodyPoly {
    float minx, miny, maxx, maxy;   // axis-aligned bbox (== the rect for quads)
    float zref;                     // vertex-0 z — game's own IsInInterior test (>950)
    float aspect;                   // long/short extent ratio, >= 1
    float vx[4], vy[4];             // raw verts (exact test for the 6 triangles)
    unsigned char nverts;           // 4 = rect (bbox test), 3 = triangle (exact)
    unsigned char type;             // WBODY_*
    unsigned char edgeMask;         // bit0..3 = minx/maxx/miny/maxy edge borders a DIFFERENT type
};

static WaterBodyPoly s_wbPolys[WATER_MAX_POLYS];
static int   s_wbPolyCount   = 0;
static bool  s_wbReady       = false;
static bool  s_wbAttempted   = false;
static DWORD s_wbSeenQuads   = 0xFFFFFFFF;
static DWORD s_wbSeenTris    = 0xFFFFFFFF;
static DWORD s_wbSeenVerts   = 0xFFFFFFFF;

// ---- Uniform spatial grid over the poly table ----
// The per-vertex classify was O(verts x 307): ~2.5M bbox tests/frame at
// 2044-vert flushes. A flush-AABB pre-filter degenerates on ocean flushes, so
// the acceleration is a per-vertex CELL lookup instead: 250 m cells over the
// +-3100 world band, each poly registered in EVERY cell its bbox touches
// (CSR layout, table order preserved within a cell -> identical first-hit
// semantics to the linear scan). Fail-open: if the registration total ever
// exceeds the index array, the grid is marked unready and the classify falls
// back to the linear scan (correctness over speed).
static const float WGRID_CELL  = 250.0f;
static const int   WGRID_N     = 25;                    // ceil(6200 / 250)
static const int   WGRID_CELLS = WGRID_N * WGRID_N;     // 625
static bool  s_gridReady = false;
static unsigned short s_gridStart[WGRID_CELLS + 1];     // CSR cell offsets
static unsigned short s_gridPoly[WATER_MAX_POLYS * 64]; // poly idx per cell

// Clamp in float BEFORE the int cast: float->int of NaN/inf/out-of-range is
// UB in C++, and !(f >= 0) catches NaN (NaN fails every comparison).
static inline int WbGridCellCoord(float py)
{
    float f = (py + 3100.0f) * (1.0f / WGRID_CELL);
    if(!(f >= 0.0f)) f = 0.0f;
    if(f >= (float)WGRID_N) f = (float)(WGRID_N - 1);
    return (int)f;
}
static inline int WbGridCellX(float px)
{
    return WbGridCellCoord(px);
}
static inline int WbGridCellY(float py)
{
    return WbGridCellCoord(py);
}

static void WbBuildGrid(void)
{
    s_gridReady = false;
    if(s_wbPolyCount <= 0) return;
    int cnt[WGRID_CELLS];
    for(int c = 0; c < WGRID_CELLS; c++) cnt[c] = 0;
    int total = 0;
    for(int i = 0; i < s_wbPolyCount; i++){
        int x0 = WbGridCellX(s_wbPolys[i].minx);
        int x1 = WbGridCellX(s_wbPolys[i].maxx);
        int y0 = WbGridCellY(s_wbPolys[i].miny);
        int y1 = WbGridCellY(s_wbPolys[i].maxy);
        for(int cy = y0; cy <= y1; cy++)
            for(int cx = x0; cx <= x1; cx++){
                cnt[cy * WGRID_N + cx]++;
                total++;
            }
    }
    if(total > WATER_MAX_POLYS * 64){
        if(dbglog_throttle("water_bodytbl"))
            dbglog("[water] body grid: %d registrations overflow -> linear scan",
                   total);
        return;
    }
    int acc = 0;
    for(int c = 0; c < WGRID_CELLS; c++){
        s_gridStart[c] = (unsigned short)acc;
        acc += cnt[c];
    }
    s_gridStart[WGRID_CELLS] = (unsigned short)acc;
    int cur[WGRID_CELLS];
    for(int c = 0; c < WGRID_CELLS; c++) cur[c] = s_gridStart[c];
    for(int i = 0; i < s_wbPolyCount; i++){
        int x0 = WbGridCellX(s_wbPolys[i].minx);
        int x1 = WbGridCellX(s_wbPolys[i].maxx);
        int y0 = WbGridCellY(s_wbPolys[i].miny);
        int y1 = WbGridCellY(s_wbPolys[i].maxy);
        for(int cy = y0; cy <= y1; cy++)
            for(int cx = x0; cx <= x1; cx++)
                s_gridPoly[cur[cy * WGRID_N + cx]++] = (unsigned short)i;
    }
    s_gridReady = true;
    if(dbglog_throttle("water_bodytbl"))
        dbglog("[water] body grid: %d cells, %d registrations (avg %.2f/cell)",
               WGRID_CELLS, total, (float)total / (float)WGRID_CELLS);
}

static bool WbReadVertex(int idx, float *x, float *y, float *z)
{
    const unsigned char *p =
        (const unsigned char*)ADDR_VERTS + (size_t)idx * WATER_VTX_STRIDE;
    short sx = *(const short*)(p + 0);
    short sy = *(const short*)(p + 2);
    float sz = *(const float*)(p + 4);
    // Wrong stride / corrupted table lands outside the world band; the NaN
    // guard covers a float read of non-float bytes.
    if(sx < -WBODY_XY_MAX || sx > WBODY_XY_MAX) return false;
    if(sy < -WBODY_XY_MAX || sy > WBODY_XY_MAX) return false;
    if(!(sz > -2000.0f && sz < 3000.0f)) return false;
    *x = (float)sx;
    *y = (float)sy;
    *z = sz;
    return true;
}

// Inclusive point-in-triangle (degenerate polys are rejected at build time).
static bool WbTriContains(const WaterBodyPoly &p, float px, float py)
{
    // NaN point: all three cross products are NaN, neg/pos both false, so the
    // naive !(neg && pos) would report a hit. Reject explicitly.
    if(!(px == px) || !(py == py)) return false;
    float d1 = (px - p.vx[1]) * (p.vy[0] - p.vy[1]) - (p.vx[0] - p.vx[1]) * (py - p.vy[1]);
    float d2 = (px - p.vx[2]) * (p.vy[1] - p.vy[2]) - (p.vx[1] - p.vx[2]) * (py - p.vy[2]);
    float d3 = (px - p.vx[0]) * (p.vy[2] - p.vy[0]) - (p.vx[2] - p.vx[0]) * (py - p.vy[0]);
    bool neg = (d1 < 0.0f) || (d2 < 0.0f) || (d3 < 0.0f);
    bool pos = (d1 > 0.0f) || (d2 > 0.0f) || (d3 > 0.0f);
    return !(neg && pos);
}

// Mark every bbox edge that another, DIFFERENT-typed plane borders across.
// Only those edges get the blend ramp — same-type quad seams stay at
// blend = 1.0 (otherwise every ocean quad would show a 5 m foam dip grid).
static void WbBuildEdgeMasks(void)
{
    const float EPS = 1.0f;
    for(int i = 0; i < s_wbPolyCount; i++){
        WaterBodyPoly &a = s_wbPolys[i];
        unsigned char mask = 0;
        for(int j = 0; j < s_wbPolyCount && mask != 0x0F; j++){
            if(j == i) continue;
            const WaterBodyPoly &b = s_wbPolys[j];
            if(b.type == a.type) continue;
            // b's edge coincides with a's edge (within 1 m) AND the spans
            // overlap by more than a single corner point.
            if(fabsf(b.maxx - a.minx) <= EPS && b.maxy > a.miny && b.miny < a.maxy) mask |= 1;
            if(fabsf(b.minx - a.maxx) <= EPS && b.maxy > a.miny && b.miny < a.maxy) mask |= 2;
            if(fabsf(b.maxy - a.miny) <= EPS && b.maxx > a.minx && b.minx < a.maxx) mask |= 4;
            if(fabsf(b.miny - a.maxy) <= EPS && b.maxx > a.minx && b.minx < a.maxx) mask |= 8;
        }
        a.edgeMask = mask;
    }
}

static bool WbBuildTable(DWORD nq, DWORD nt, DWORD nv)
{
    s_wbPolyCount = 0;
    int tried = 0, accepted = 0, skipped = 0, nInvisible = 0, nLimDepth = 0;
    int hist[6] = {0, 0, 0, 0, 0, 0};

    for(int kind = 0; kind < 2; kind++){
        DWORD n       = (kind == 0) ? nq : nt;
        DWORD base    = (kind == 0) ? ADDR_QUADS : ADDR_TRIANGLES;
        int   stride  = (kind == 0) ? 10 : 8;
        int   nverts  = (kind == 0) ? 4  : 3;
        int   flagOff = (kind == 0) ? 8  : 6;

        for(DWORD i = 0; i < n; i++){
            const unsigned char *p = (const unsigned char*)base + i * (DWORD)stride;
            unsigned char flags = p[flagOff];
            tried++;
            if(flags & 2){ nInvisible++; continue; }   // bInvisible -> never drawn
            if(flags & 4) nLimDepth++;                 // bLimitedDepth -> shallow candidate

            WaterBodyPoly poly = {0};
            poly.nverts = (unsigned char)nverts;
            bool ok = true;
            float zv = 0.0f;
            for(int v = 0; v < nverts; v++){
                unsigned short vi = *(const unsigned short*)(p + v * 2);
                if(vi >= nv){ ok = false; break; }
                if(!WbReadVertex(vi, &poly.vx[v], &poly.vy[v], &zv)){ ok = false; break; }
                if(v == 0) poly.zref = zv;   // game's IsInInterior reads v0
            }
            if(!ok){ skipped++; continue; }

            poly.minx = poly.maxx = poly.vx[0];
            poly.miny = poly.maxy = poly.vy[0];
            for(int v = 1; v < nverts; v++){
                if(poly.vx[v] < poly.minx) poly.minx = poly.vx[v];
                if(poly.vx[v] > poly.maxx) poly.maxx = poly.vx[v];
                if(poly.vy[v] < poly.miny) poly.miny = poly.vy[v];
                if(poly.vy[v] > poly.maxy) poly.maxy = poly.vy[v];
            }
            float dx = poly.maxx - poly.minx;
            float dy = poly.maxy - poly.miny;
            // Triangle cross product *2 (needed for area either way).
            float area2 = (poly.vx[1] - poly.vx[0]) * (poly.vy[2] - poly.vy[0]) -
                          (poly.vx[2] - poly.vx[0]) * (poly.vy[1] - poly.vy[0]);

            // Structural validation — a wrong stride/table breaks these.
            if(kind == 0){
                // Quad must be an axis-aligned rect: every corner on the bbox.
                if(!(dx > 0.0f && dy > 0.0f)) ok = false;
                for(int v = 0; v < 4 && ok; v++){
                    bool cx = (poly.vx[v] == poly.minx || poly.vx[v] == poly.maxx);
                    bool cy = (poly.vy[v] == poly.miny || poly.vy[v] == poly.maxy);
                    if(!(cx && cy)) ok = false;
                }
            }else if(area2 == 0.0f){
                ok = false;
            }
            if(!ok){ skipped++; continue; }

            float area = (kind == 0) ? dx * dy : fabsf(area2) * 0.5f;
            float maxAbs = fabsf(poly.minx);
            if(fabsf(poly.maxx) > maxAbs) maxAbs = fabsf(poly.maxx);
            if(fabsf(poly.miny) > maxAbs) maxAbs = fabsf(poly.miny);
            if(fabsf(poly.maxy) > maxAbs) maxAbs = fabsf(poly.maxy);
            float aspect = (dx >= dy)
                ? dx / (dy > 1e-3f ? dy : 1e-3f)
                : dy / (dx > 1e-3f ? dx : 1e-3f);
            if(aspect < 1.0f) aspect = 1.0f;
            poly.aspect = aspect;

            // Evaluation order == water-refs.md:197-200 enum order:
            // OCEAN -> SHALLOW -> INTERIOR -> RIVER -> POND -> LAKE.
            if(maxAbs >= 2990.0f || area > 150000.0f)
                poly.type = WBODY_OCEAN;
            else if(flags & 4)
                poly.type = WBODY_SHALLOW;
            else if(poly.zref > 950.0f)
                poly.type = WBODY_INTERIOR;
            else if(aspect >= 6.0f)
                poly.type = WBODY_RIVER;
            else if(area <= 4000.0f)
                poly.type = WBODY_POND;
            else
                poly.type = WBODY_LAKE;

            if(s_wbPolyCount >= WATER_MAX_POLYS){ skipped++; continue; }
            s_wbPolys[s_wbPolyCount++] = poly;
            accepted++;
            hist[poly.type]++;
        }
    }

    // Stride/layout sanity: an unreadable table (wrong game version,
    // corrupted data) leaves almost nothing accepted — refuse it rather than
    // misclassify. ~2 of 307 planes are legitimately invisible.
    if(accepted == 0 || accepted * 2 < tried){
        if(dbglog_throttle("water_bodytbl"))
            dbglog("[water] body table: only %d/%d planes readable -> bodyType disabled",
                   accepted, tried);
        s_wbPolyCount = 0;
        return false;
    }

    WbBuildEdgeMasks();
    WbBuildGrid();
    if(dbglog_throttle("water_bodytbl"))
        dbglog("[water] body table: %d planes (ocean %d shallow %d interior %d "
               "river %d pond %d lake %d) invisible %d limitedDepth %d skipped %d",
               accepted, hist[0], hist[1], hist[2], hist[3], hist[4], hist[5],
               nInvisible, nLimDepth, skipped);
    return true;
}

// Build once; rebuild only when the water.dat counts change (water1.dat /
// m_nWaterConfiguration swap). A failed build is not retried until then.
static bool WbEnsureTable(void)
{
    DWORD nq = *(const DWORD*)ADDR_NUMQUADS;
    DWORD nt = *(const DWORD*)ADDR_NUMTRIS;
    DWORD nv = *(const DWORD*)ADDR_NUMVERTS;
    if(s_wbAttempted && nq == s_wbSeenQuads && nt == s_wbSeenTris && nv == s_wbSeenVerts)
        return s_wbReady;
    s_wbAttempted = true;
    s_wbSeenQuads = nq;
    s_wbSeenTris  = nt;
    s_wbSeenVerts = nv;
    s_wbReady = false;
    if(nq > 301 || nt > 6 || nv > 1021 || nv == 0){
        if(dbglog_throttle("water_bodytbl"))
            dbglog("[water] body table: implausible counts q=%u t=%u v=%u -> disabled",
                   nq, nt, nv);
        s_wbPolyCount = 0;
        return false;
    }
    s_wbReady = WbBuildTable(nq, nt, nv);
    if(!s_wbReady) s_wbPolyCount = 0;
    return s_wbReady;
}

static void WbClassifyPoint(float px, float py, float pz,
                            float *oCode, float *oBlend, float *oAspect,
                            int *oPolyIdx)
{
    const WaterBodyPoly *hit = NULL;
    int hitIdx = -1;
    // Non-finite xy: every bbox compare is false, so the quad path
    // (p.nverts == 4 || ...) would claim a bogus hit. Skip the lookup and
    // fall into the neutral fallback below.
    bool finite = (px == px) && (py == py) &&
                  px > -1e30f && px < 1e30f && py > -1e30f && py < 1e30f;
    if(!finite){
        // fall through to fallback
    }else if(s_gridReady){
        // Spatial grid: only the polys registered in this vert's cell can
        // contain it (each poly registers in every cell its bbox touches),
        // and the per-cell lists preserve table order -> the first hit here
        // is bit-identical to the linear scan's first hit.
        int cell = WbGridCellY(py) * WGRID_N + WbGridCellX(px);
        for(int k = s_gridStart[cell]; k < s_gridStart[cell + 1]; k++){
            int i = s_gridPoly[k];
            const WaterBodyPoly &p = s_wbPolys[i];
            if(px < p.minx || px > p.maxx || py < p.miny || py > p.maxy) continue;
            if(p.nverts == 4 || WbTriContains(p, px, py)){ hit = &p; hitIdx = i; break; }
        }
    }else{
        for(int i = 0; i < s_wbPolyCount; i++){
            const WaterBodyPoly &p = s_wbPolys[i];
            if(px < p.minx || px > p.maxx || py < p.miny || py > p.maxy) continue;
            if(p.nverts == 4 || WbTriContains(p, px, py)){ hit = &p; hitIdx = i; break; }
        }
    }
    if(oPolyIdx) *oPolyIdx = hitIdx;

    if(!hit){
        // No table hit (outside-world ocean sheet / point in a gap):
        // analytic fallback so ocean foam still works past +-2990.
        if(pz > 950.0f){
            *oCode = (float)WBODY_INTERIOR;
            *oBlend = 1.0f;
            *oAspect = 1.0f;
        }else if(fabsf(px) >= 2990.0f || fabsf(py) >= 2990.0f){
            *oCode = (float)WBODY_OCEAN;
            *oBlend = 1.0f;
            *oAspect = 1.0f;
        }else{
            // Unknown point: neutral body, blend 0 => PS body effects off.
            *oCode = (float)WBODY_LAKE;
            *oBlend = 0.0f;
            *oAspect = 0.0f;
        }
        return;
    }

    float blend = 1.0f;
    unsigned char m = hit->edgeMask;
    if(m){
        float d = 1e30f;
        float t;
        if(m & 1){ t = px - hit->minx; if(t < d) d = t; }
        if(m & 2){ t = hit->maxx - px; if(t < d) d = t; }
        if(m & 4){ t = py - hit->miny; if(t < d) d = t; }
        if(m & 8){ t = hit->maxy - py; if(t < d) d = t; }
        blend = d / WBODY_RAMP_M;
        if(blend < 0.0f) blend = 0.0f;
        if(blend > 1.0f) blend = 1.0f;
    }

    // Signed aspect: sign = long axis (scroll direction), |.| = extent ratio.
    float a = hit->aspect;
    if(a > 64.0f) a = 64.0f;
    float dx = hit->maxx - hit->minx;
    float dy = hit->maxy - hit->miny;

    *oCode = (float)hit->type;
    *oBlend = blend;
    *oAspect = (dx >= dy) ? a : -a;
}

// Counts no SA water flush can produce. Checked BEFORE any shader/render
// state is touched so main.cpp's hook can hand the buffer to the vanilla
// draw. SA water primitives are non-shared quads (4v/6i) or triangles
// (3v/3i), but the OCEAN GRID is a SHARED-VERTEX mesh (live sample
// 621v/3432i = 5.53 idx/vert): rows share vertices so up to ~6 indices per
// vertex are legitimate. Still checked: non-empty, <=4096 verts, verts <=
// indices, indices/vertex <= 6, triangle-aligned.
static bool WbBufferCountsSane(DWORD nVerts, DWORD nIdx)
{
    // nIdx <= 4096: the Im3D index list physically spans 0xC4B958..0xC4D958
    // (4096 uint16 entries), so any stored count above 4096 is already a
    // game-side overflow; drawing it would read indices out of the list into
    // the vertex bytes.
    return nVerts > 0 && nVerts <= 4096 && nVerts <= nIdx &&
           nIdx <= 4096 && nIdx <= nVerts * 6 && (nIdx % 3) == 0;
}

// Per-vertex classify of the CURRENT flush. Returns true when TEXCOORD5
// carries valid codes for the draw that follows. Called ONLY at the point of
// no return inside waterPipe_setRenderState — never for a vanilla fall-through.
bool WbClassifyFlush(void)
{
    // F25 (legacyFaithful, docs/reports/legacy-faithful-plan.md §2.2): skip
    // the classification entirely; the game's vertex NORMAL lane is never
    // rewritten. Returns false (no body contract codes written).
    if(config && config->legacyFaithful != 0) return false;

    DWORD nVerts = TempBufferVerticesStored;
    DWORD nIdx   = TempBufferIndicesStored;
    if(!WbBufferCountsSane(nVerts, nIdx) || TempVertexBuffer == NULL){
        if(dbglog_throttle("water_badbuf"))
            dbglog("[water] bad buffer v=%u i=%u ptr=%p -> classify disabled",
                   nVerts, nIdx, (void*)TempVertexBuffer);
        return false;
    }
    if(!WbEnsureTable()) return false;

    for(DWORD i = 0; i < nVerts; i++){
        RwIm3DVertex &v = TempVertexBuffer[i];
        float code, blend, aspect;
        WbClassifyPoint(v.objVertex.x, v.objVertex.y, v.objVertex.z,
                        &code, &blend, &aspect, NULL);
        v.objNormal.x = code;
        v.objNormal.y = blend;
        v.objNormal.z = aspect;
    }
    // One-shot receipt (bounded: once per process) — this TU touches only the
    // vertex NORMAL channel; constants (VS c10 gate, PS c14/c15) and sampler
    // binds are owned by water_upload.cpp / water_resources.cpp.
    static bool s_wbReceiptDone = false;
    if(!s_wbReceiptDone){
        s_wbReceiptDone = true;
        dbglog("[WaterBody] classify live: v=%u i=%u polys=%d grid=%s "
               "(NORMAL<-code/blend/aspect; no c14/c15/sampler binds here)",
               nVerts, nIdx, s_wbPolyCount, s_gridReady ? "on" : "off");
    }
    return true;
}
