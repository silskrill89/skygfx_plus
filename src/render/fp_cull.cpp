// fp_cull.cpp - Forward+ tile/slab culling: 16x16 screen-space tiles, view-
// space light transform once per frame, sphere-AABB tests, per-frame stats.
// Split from forwardplus.cpp (pure move); internal contract in fp_internal.h.
#include "../skygfx.h"
#include "../core/diagnostics.h"
#include "forwardplus.h"
#include "fp_internal.h"
#include <math.h>
#include <string.h>


// Cull lights into 16×16 screen-space tiles (O3DE Atom-style)
void CullLightsToTiles(int screenW, int screenH,
                               const D3DMATRIX &viewMat, const D3DMATRIX &projMat)
{
	// Clear tile data
	memset(g_fpTileData, 0, sizeof(g_fpTileData));
	memset(g_fpTilesOver, 0, sizeof(g_fpTilesOver));
	// Per-frame culling statistics (read by the debug menu / overlay log).
	for(int si = 0; si < 6; si++) g_fpStats[si] = 0;

	if(screenW < 1 || screenH < 1) return;

	int tilesX = (screenW + FP_TILE_SIZE - 1) / FP_TILE_SIZE;
	int tilesY = (screenH + FP_TILE_SIZE - 1) / FP_TILE_SIZE;
	if(tilesX > FP_GRID_W) tilesX = FP_GRID_W;
	if(tilesY > FP_GRID_H) tilesY = FP_GRID_H;
	if(tilesX < 1 || tilesY < 1) return;

	// Clamp to the stack-array capacity: g_fpNumLights is cross-TU state, and
	// the per-light scratch arrays below are sized FP_MAX_LIGHTS.
	int nLights = g_fpNumLights;
	if(nLights > FP_MAX_LIGHTS) nLights = FP_MAX_LIGHTS;
	if(nLights <= 0){
		// Nothing to cull: the atlas is already all-zero and c45.w will be 0,
		// so the shader takes its 7-light path and never samples it. Skip the
		// whole tile sweep (it used to run 100k+ empty iterations).
		return;
	}

	// Camera near/far for the tile frustum's depth extent, recovered from the
	// projection matrix depth terms instead of the old hardcoded 0.5 / 500
	// (0.5 clipped near lights, 500 dropped every light past the draw distance
	// from all tiles even when it was on screen). Standard D3D encoding:
	//   perspective:  _33 = f/(f-n), _43 = n*f/(n-f)
	//   orthographic: _33 = 1/(f-n), _43 = n/(n-f)
	// Falls back to the old pair when the matrix is degenerate.
	float camNear = 0.5f, camFar = 500.0f;
	{
		const float pA = projMat.m[2][2];
		const float pB = projMat.m[3][2];
		float n = 0.0f, f = 0.0f;
		if(pA > 0.5f){          // perspective
			f = pB / (1.0f - pA);
			n = f * (pA - 1.0f) / pA;
		}else if(pA > 1e-9f){   // orthographic
			n = -pB / pA;
			f = n + 1.0f / pA;
		}
		if(n > 0.0f && f > n && n < 1e9f && f < 1e9f) { camNear = n; camFar = f; }
	}

	// Projection terms are constant for every tile: hoist them out of the
	// tile loop (they were re-read and re-tested per tile before).
	// For standard D3D perspective: proj[0][0] = 2*near/(right-left) ≈ 1/(aspect*tan(fov/2))
	const float proj00 = projMat.m[0][0];
	const float proj11 = projMat.m[1][1];
	// Positive predicates so a NaN projection entry is rejected too (NaN < eps
	// is false and would otherwise pass the guard and poison every tile).
	if(!(proj00 >= 1e-7f) || !(proj00 < 1e9f) ||
	   !(proj11 >= 1e-7f) || !(proj11 < 1e9f)){
		if(dbglog_throttle("fp_cull_proj"))
			dbglog("[FpCull] kept=0 culled=%d (degenerate proj %.6g/%.6g)", nLights, proj00, proj11);
		return;
	}
	const float invProj00 = 1.0f / proj00;
	const float invProj11 = 1.0f / proj11;

	// Transform every light to view space ONCE per frame. It used to be
	// recomputed per tile per light (tiles × lights × 9 mul-adds); the tile
	// loop now only does the AABB distance test. Radius² is precomputed too.
	float lvx[FP_MAX_LIGHTS], lvy[FP_MAX_LIGHTS], lvz[FP_MAX_LIGHTS], lr2[FP_MAX_LIGHTS];
	unsigned char lightKept[FP_MAX_LIGHTS];
	memset(lightKept, 0, sizeof(lightKept));
	for(int li = 0; li < nLights; li++){
		const ClusterLight &light = g_fpLights[li];
		lvx[li] = viewMat.m[0][0]*light.x + viewMat.m[1][0]*light.y + viewMat.m[2][0]*light.z + viewMat.m[3][0];
		lvy[li] = viewMat.m[0][1]*light.x + viewMat.m[1][1]*light.y + viewMat.m[2][1]*light.z + viewMat.m[3][1];
		lvz[li] = viewMat.m[0][2]*light.x + viewMat.m[1][2]*light.y + viewMat.m[2][2]*light.z + viewMat.m[3][2];
		lr2[li] = light.radius * light.radius;
		// Reject non-finite / non-positive light data: NaN fails both clamp
		// compares in the sphere-AABB test below and silently reports
		// distance 0, which would light every tile. A negative radius² can
		// never pass the "<= lr2" test, so invalidate by setting it to -1.
		if(!(lvx[li] == lvx[li]) || !(lvy[li] == lvy[li]) || !(lvz[li] == lvz[li]) ||
		   !(lr2[li] > 0.0f) || !(lr2[li] < 1e30f))
			lr2[li] = -1.0f;
	}

	// Tile statistics are accumulated in locals and written once at the end:
	// the old loop did a read-modify-write on g_fpStats for every tile×light
	// instance, the hottest memory traffic in the function.
	int statLit = 0, statFull = 0, statInst = 0, statOver = 0;

	// For each tile, build a frustum slab in view space and test lights
	for(int ty = 0; ty < tilesY; ty++){
		for(int tx = 0; tx < tilesX; tx++){
			int tileIdx = (ty * FP_GRID_W + tx) * 4;
			
			// Tile screen bounds (normalized [0,1])
			float u0 = (float)(tx * FP_TILE_SIZE) / (float)screenW;
			float v0 = (float)(ty * FP_TILE_SIZE) / (float)screenH;
			float u1 = (float)((tx + 1) * FP_TILE_SIZE) / (float)screenW;
			float v1 = (float)((ty + 1) * FP_TILE_SIZE) / (float)screenH;
			
			// Tile view-space frustum corners at near plane
			// Unproject tile corners to view space using inverse projection
			// For a perspective projection: viewX = (2*u-1) * near/right, etc.
			// Simplified: compute tile AABB in view space from UV bounds
			float ndcX0 = u0 * 2.0f - 1.0f;
			float ndcX1 = u1 * 2.0f - 1.0f;
			float ndcY0 = 1.0f - v1 * 2.0f; // flip Y
			float ndcY1 = 1.0f - v0 * 2.0f;
			
			// View-space tile bounds at near and far planes
			float viewXNear0 = ndcX0 * camNear * invProj00;
			float viewXNear1 = ndcX1 * camNear * invProj00;
			float viewYNear0 = ndcY0 * camNear * invProj11;
			float viewYNear1 = ndcY1 * camNear * invProj11;
			
			float viewXFar0 = ndcX0 * camFar * invProj00;
			float viewXFar1 = ndcX1 * camFar * invProj00;
			float viewYFar0 = ndcY0 * camFar * invProj11;
			float viewYFar1 = ndcY1 * camFar * invProj11;
			
			// Tile AABB in view space (union of near and far corners)
			// Note: view space has -Z forward in D3D
			float tileMinX = fminf(fminf(viewXNear0, viewXNear1), fminf(viewXFar0, viewXFar1));
			float tileMaxX = fmaxf(fmaxf(viewXNear0, viewXNear1), fmaxf(viewXFar0, viewXFar1));
			float tileMinY = fminf(fminf(viewYNear0, viewYNear1), fminf(viewYFar0, viewYFar1));
			float tileMaxY = fmaxf(fmaxf(viewYNear0, viewYNear1), fmaxf(viewYFar0, viewYFar1));
			const float tileMinZ = -camFar;  // D3D view space: -Z is forward
			const float tileMaxZ = -camNear;
			
			// Test each light against this tile's AABB (inlined sphere-AABB:
			// clamp the light centre to the box, compare squared distance to
			// the precomputed radius²). The loop no longer short-circuits at
			// the slot cap: placement still stops, but the remaining tests are
			// only counted (over), so the stats readout shows how many matches
			// the cap actually evicted.
			// Nearest-N selection (vehicle-lamp-lighting): the old loop kept
			// the FIRST four matches in collect order, so once a tile held
			// four lights (many cars + lamps + emitters at night) a nearer
			// lamp/signal was dropped for whatever happened to be collected
			// first -> "some lights feel brighter/others don't hit at all".
			// Keep the four lights whose view-space sphere is nearest to the
			// tile box instead: deterministic and distance-ranked.
			int lightCount = 0;
			int over = 0;
			int bestIdx[FP_LIGHTS_PER_TILE];
			float bestD2[FP_LIGHTS_PER_TILE];
			for(int k = 0; k < FP_LIGHTS_PER_TILE; k++){ bestIdx[k] = 0; bestD2[k] = 1e30f; }
			for(int li = 0; li < nLights; li++){
				float cx = lvx[li], cy = lvy[li], cz = lvz[li];
				float dx = (cx < tileMinX) ? (tileMinX - cx) : ((cx > tileMaxX) ? (cx - tileMaxX) : 0.0f);
				float dy = (cy < tileMinY) ? (tileMinY - cy) : ((cy > tileMaxY) ? (cy - tileMaxY) : 0.0f);
				float dz = (cz < tileMinZ) ? (tileMinZ - cz) : ((cz > tileMaxZ) ? (cz - tileMaxZ) : 0.0f);
				const float d2 = dx*dx + dy*dy + dz*dz;
				if(d2 <= lr2[li]){
					if(lightCount < FP_LIGHTS_PER_TILE){
						bestIdx[lightCount] = li;
						bestD2[lightCount] = d2;
						lightCount++;
					}else{
						// full: replace the farthest of the four when closer
						int worst = 0;
						for(int k = 1; k < FP_LIGHTS_PER_TILE; k++)
							if(bestD2[k] > bestD2[worst]) worst = k;
						over++;
						if(d2 < bestD2[worst]){
							bestIdx[worst] = li;
							bestD2[worst] = d2;
						}
					}
				}
			}
			for(int k = 0; k < lightCount; k++){
				// 1-indexed (0 = no light). MAX_GAME_LIGHTS (32)
				// bounds li, so the byte never wraps to 0 and the
				// shader's 32-entry constant array always covers it.
				g_fpTileData[tileIdx + k] = (unsigned char)(bestIdx[k] + 1);
				lightKept[bestIdx[k]] = 1;
			}
			statInst += nLights;
			// Only touch the per-tile bookkeeping when the tile is non-empty:
			// empty tiles (the vast majority at night) write nothing.
			if(lightCount > 0){
				statLit++;
				if(lightCount >= FP_LIGHTS_PER_TILE) statFull++;
			}
			if(over > 0){
				statOver += over;
				g_fpTilesOver[ty * FP_GRID_W + tx] = 1;
			}
		}
	}
	g_fpStats[FP_STAT_TILES_LIT]  = statLit;
	g_fpStats[FP_STAT_TILES_FULL] = statFull;
	g_fpStats[FP_STAT_INSTANCES]  = statInst;
	g_fpStats[FP_STAT_INST_OVER]  = statOver;

	int kept = 0;
	for(int li = 0; li < nLights; li++) kept += lightKept[li] ? 1 : 0;
	if(dbglog_throttle("fp_cull_sum"))
		dbglog("[FpCull] kept=%d culled=%d", kept, nLights - kept);
}
