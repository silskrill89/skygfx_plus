// R06 race checkpoint progression engine.
// See race_checkpoints.h and docs/reports/race-R06-checkpoints.md.
//
// Hardening notes:
//  - fixed static POD state (.bss); no heap, no C++ objects with destructors in
//    SEH-fenced functions (/Zc:threadSafeInit- safe), no engine/device calls
//  - route checkpoints are copied at Reset and sanitised; the R01 store may be
//    released afterwards (no dangling pointers)
//  - swept-segment test from previous-update position to current position
//    (+ up to 2 m along velocity) over the current checkpoint only; order is
//    enforced, out-of-order future-checkpoint entries are counted not advanced
//  - NaN/Inf position/z rejected, zero-length segment guarded, timers clamped
//    and overflow guarded, bounded loops (<= 64 checkpoints)
//  - SEH fences around the route copy and the update core; faults fail closed
//  - no writes to game memory, no heap per frame, no per-frame logging

#include "race_checkpoints.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

static RaceCheckpointState g_raceCp;

static void Cp_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int Cp_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static float Cp_AbsF(float v)
{
	return (v < 0.0f) ? -v : v;
}

static void Cp_CopyStr(char* dst, size_t cap, const char* src)
{
	size_t i = 0;
	if(dst == NULL || cap == 0) return;
	if(src != NULL){
		while(i + 1 < cap && src[i] != '\0'){
			dst[i] = src[i];
			i++;
		}
	}
	dst[i] = '\0';
}

static unsigned int Cp_NextGen(unsigned int prev)
{
	unsigned int g = prev + 1u;
	if(g == 0u) g = 1u;
	return g;
}

static void Cp_ClearState(void)
{
	unsigned int gen = Cp_NextGen(g_raceCp.generation);
	memset(&g_raceCp, 0, sizeof(g_raceCp));
	g_raceCp.generation = gen;
	g_raceCp.routeIndex = -1;
	g_raceCp.prevIndex = -1;
	g_raceCp.oooLatch = -1;
}

// Circle + height band against a segment (or point when a == b).
static int Cp_CircleSegmentHit(float ax, float ay, float az,
                               float bx, float by, float bz,
                               float cx, float cy, float cz,
                               float radius, float band)
{
	float dx, dy, len2, t, px, py, pz, ddx, ddy, d2, dz, r2;

	if(!Cp_FiniteF(ax) || !Cp_FiniteF(ay) || !Cp_FiniteF(az)) return 0;
	if(!Cp_FiniteF(bx) || !Cp_FiniteF(by) || !Cp_FiniteF(bz)) return 0;
	if(!Cp_FiniteF(cx) || !Cp_FiniteF(cy) || !Cp_FiniteF(cz)) return 0;
	if(!Cp_FiniteF(radius) || !(radius > 0.0f) || radius > RACE_CP_RADIUS_MAX_M) return 0;
	if(!Cp_FiniteF(band) || band <= 0.0f) return 0;

	dx = bx - ax;
	dy = by - ay;
	len2 = dx * dx + dy * dy;
	if(len2 > 1e-8f && len2 < 1e20f){
		t = ((cx - ax) * dx + (cy - ay) * dy) / len2;
		if(t < 0.0f) t = 0.0f;
		else if(t > 1.0f) t = 1.0f;
	} else {
		t = 0.0f;
	}
	px = ax + dx * t;
	py = ay + dy * t;
	pz = az + (bz - az) * t;
	if(!Cp_FiniteF(px) || !Cp_FiniteF(py) || !Cp_FiniteF(pz)) return 0;

	ddx = px - cx;
	ddy = py - cy;
	d2 = ddx * ddx + ddy * ddy;
	r2 = radius * radius;
	if(!Cp_FiniteF(d2) || !Cp_FiniteF(r2)) return 0;
	if(d2 > r2) return 0;

	dz = Cp_AbsF(pz - cz);
	if(!Cp_FiniteF(dz)) return 0;
	return (dz <= band) ? 1 : 0;
}

// Gate: plane crossing perpendicular to heading (when available) within
// lateral half-width = radius and height band; otherwise circle+band.
static int Cp_GateHit(float ax, float ay, float az,
                      float bx, float by, float bz,
                      const RaceCheckpoint* cp, float band)
{
	float rad, dirX, dirY, sa, sb, cx, cy, cz, radius, len;

	if(cp == NULL) return 0;
	cx = cp->x; cy = cp->y; cz = cp->z; radius = cp->radius;
	if(!cp->hasHeading)
		return Cp_CircleSegmentHit(ax, ay, az, bx, by, bz, cx, cy, cz, radius, band);
	if(!Cp_FiniteF(cp->heading))
		return Cp_CircleSegmentHit(ax, ay, az, bx, by, bz, cx, cy, cz, radius, band);

	rad = cp->heading * (3.14159265358979f / 180.0f);
	dirX = sinf(rad);
	dirY = cosf(rad);
	len = dirX * dirX + dirY * dirY;
	if(!Cp_FiniteF(dirX) || !Cp_FiniteF(dirY) || !(len > 0.5f))
		return Cp_CircleSegmentHit(ax, ay, az, bx, by, bz, cx, cy, cz, radius, band);

	sa = (ax - cx) * dirX + (ay - cy) * dirY;
	sb = (bx - cx) * dirX + (by - cy) * dirY;
	if(!Cp_FiniteF(sa) || !Cp_FiniteF(sb))
		return Cp_CircleSegmentHit(ax, ay, az, bx, by, bz, cx, cy, cz, radius, band);

	if((sa <= 0.0f && sb >= 0.0f) || (sa >= 0.0f && sb <= 0.0f)){
		float denom = sa - sb;
		if(Cp_AbsF(denom) > 1e-6f){
			float t = sa / denom;
			if(t >= 0.0f && t <= 1.0f){
				float ix = ax + (bx - ax) * t;
				float iy = ay + (by - ay) * t;
				float iz = az + (bz - az) * t;
				float lat = (ix - cx) * (-dirY) + (iy - cy) * dirX;
				if(Cp_FiniteF(lat) && Cp_FiniteF(iz) &&
				   Cp_AbsF(lat) <= radius && Cp_AbsF(iz - cz) <= band)
					return 1;
			}
		}
		// Segment crosses (or starts/ends on) the gate plane outside the
		// gate opening: do not fall through to the circle test.
		if((sa < 0.0f && sb > 0.0f) || (sa > 0.0f && sb < 0.0f) ||
		   Cp_AbsF(sa) > 1e-5f || Cp_AbsF(sb) > 1e-5f)
			return 0;
	}
	// Not crossing the plane: still allow being inside the gate volume.
	return Cp_CircleSegmentHit(ax, ay, az, bx, by, bz, cx, cy, cz, radius, band);
}

int RaceCheckpoints_ResetRoute(const RaceRoute* route, int lapCount)
{
	int ok = 1;
	int i, count;
	unsigned int gen;

	if(route == NULL){
		Cp_ClearState();
		return 0;
	}

	gen = Cp_NextGen(g_raceCp.generation);
	memset(&g_raceCp, 0, sizeof(g_raceCp));
	g_raceCp.generation = gen;
	g_raceCp.routeIndex = -1;
	g_raceCp.prevIndex = -1;
	g_raceCp.oooLatch = -1;

	__try {
		if(!route->valid){
			ok = 0;
		} else {
			count = route->checkpointCount;
			if(count < 1 || count > RACE_CP_MAX_POINTS){
				ok = 0;
			} else {
				Cp_CopyStr(g_raceCp.routeId, sizeof(g_raceCp.routeId), route->id);
				g_raceCp.count = count;
				for(i = 0; i < count; i++){
					const RaceCheckpoint* s = &route->checkpoints[i];
					RaceCheckpoint* d = &g_raceCp.points[i];
					float r = s->radius;
					if(!Cp_FiniteF(s->x) || !Cp_FiniteF(s->y) || !Cp_FiniteF(s->z) ||
					   !Cp_FiniteF(r) || !(r > 0.0f) ||
					   s->kind < 0 || s->kind > RACE_CP_KIND_MAX){
						ok = 0;
						break;
					}
					if(r < RACE_CP_RADIUS_MIN_M) r = RACE_CP_RADIUS_MIN_M;
					if(r > RACE_CP_RADIUS_MAX_M) r = RACE_CP_RADIUS_MAX_M;
					d->x = s->x;
					d->y = s->y;
					d->z = s->z;
					d->radius = r;
					d->kind = s->kind;
					if(s->hasHeading && Cp_FiniteF(s->heading)){
						d->heading = s->heading;
						d->hasHeading = 1;
					} else {
						d->heading = 0.0f;
						d->hasHeading = 0;
					}
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
	}

	if(!ok){
		Cp_ClearState();
		if(dbglog_first("RaceCpResetFault"))
			Cp_Log("[Race] checkpoint skip reason=invalid_or_fault");
		return 0;
	}

	if(lapCount <= 0) lapCount = 1;
	if(lapCount > RACE_CP_MAX_LAPS) lapCount = RACE_CP_MAX_LAPS;
	g_raceCp.lapCount = lapCount;
	g_raceCp.lap = 0;
	g_raceCp.index = 0;
	g_raceCp.active = 1;
	g_raceCp.finished = 0;
	g_raceCp.aborted = 0;
	g_raceCp.totalMs = 0;
	g_raceCp.lastSplitMs = 0;
	g_raceCp.lapStartMs = 0;
	g_raceCp.prevSplitMs = 0;
	g_raceCp.hasPrev = 0;
	return 1;
}

int RaceCheckpoints_Reset(const char* routeId, int lapCount)
{
	const RaceRoute* route = NULL;
	int idx = -1;
	int i, n;
	int rc;

	if(routeId == NULL || routeId[0] == '\0'){
		Cp_ClearState();
		return 0;
	}
	__try {
		n = RaceData_GetRouteCount();
		if(n > RACE_MAX_ROUTES) n = RACE_MAX_ROUTES;
		if(n > 0){
			for(i = 0; i < n; i++){
				const RaceRoute* r = RaceData_GetRoute(i);
				if(r != NULL && r->valid && RaceData_StrEqI(r->id, routeId)){
					route = r;
					idx = i;
					break;
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		route = NULL;
		idx = -1;
	}
	if(route == NULL){
		Cp_ClearState();
		return 0;
	}
	rc = RaceCheckpoints_ResetRoute(route, lapCount);
	if(rc) g_raceCp.routeIndex = idx;
	return rc;
}

int RaceCheckpoints_ResetById(const char* routeId, int lapCount)
{
	return RaceCheckpoints_Reset(routeId, lapCount);
}

void RaceCheckpoints_ResetSelf(void)
{
	Cp_ClearState();
}

int RaceCheckpoints_Abort(void)
{
	if(!g_raceCp.active) return 0;
	g_raceCp.active = 0;
	g_raceCp.aborted = 1;
	if(dbglog_first("RaceCpAbort"))
		Cp_Log("[Race] checkpoint abort i=%d total=%u",
		       g_raceCp.index, g_raceCp.totalMs);
	return 1;
}

int RaceCheckpoints_SetPosition(float px, float py, float pz)
{
	if(!g_raceCp.active) return 0;
	if(!Cp_FiniteF(px) || !Cp_FiniteF(py) || !Cp_FiniteF(pz)) return 0;
	g_raceCp.prevX = px;
	g_raceCp.prevY = py;
	g_raceCp.prevZ = pz;
	g_raceCp.hasPrev = 1;
	return 1;
}

static int Cp_UpdateInner(float px, float py, float pz)
{
	const RaceCheckpoint* cp;
	int cur, ev = RACE_CP_EVENT_NONE;
	float sx, sy, sz, ex, ey, ez;
	float band, dx, dy, dz, len2, len;
	int sweep = 1;

	cur = g_raceCp.index;
	if(cur < 0 || cur >= g_raceCp.count) return RACE_CP_EVENT_NONE;
	cp = &g_raceCp.points[cur];

	sx = px; sy = py; sz = pz;
	if(g_raceCp.hasPrev){
		sx = g_raceCp.prevX;
		sy = g_raceCp.prevY;
		sz = g_raceCp.prevZ;
	}
	ex = px; ey = py; ez = pz;

	if(g_raceCp.hasPrev){
		dx = px - sx; dy = py - sy; dz = pz - sz;
		len2 = dx * dx + dy * dy + dz * dz;
		if(Cp_FiniteF(len2)){
			if(len2 > 2.5e7f){
				// Absurd displacement (> 5 km): point test only.
				sweep = 0;
				sx = px; sy = py; sz = pz;
			} else if(len2 > 1e-6f){
				len = sqrtf(len2);
				if(Cp_FiniteF(len) && len > 0.01f){
					float inv = 1.0f / len;
					ex += dx * inv * RACE_CP_SWEEP_EXTRA_M;
					ey += dy * inv * RACE_CP_SWEEP_EXTRA_M;
					ez += dz * inv * RACE_CP_SWEEP_EXTRA_M;
				}
			}
		}
	}
	if(!sweep){
		sx = px; sy = py; sz = pz;
		ex = px; ey = py; ez = pz;
	}

	band = (cp->kind == RACE_CP_GATE) ? RACE_CP_BAND_GATE_M : RACE_CP_BAND_RING_M;
	if(cp->kind == RACE_CP_GATE)
		ev = Cp_GateHit(sx, sy, sz, ex, ey, ez, cp, band) ? 1 : 0;
	else
		ev = Cp_CircleSegmentHit(sx, sy, sz, ex, ey, ez,
		                         cp->x, cp->y, cp->z, cp->radius, band) ? 1 : 0;

	if(ev){
		unsigned int split = g_raceCp.totalMs - g_raceCp.prevSplitMs;
		g_raceCp.prevIndex = cur;
		g_raceCp.lastSplitMs = split;
		g_raceCp.splitMs[cur] = split;
		g_raceCp.elapsedAtMs[cur] = g_raceCp.totalMs;
		g_raceCp.triggerCount++;
		if(g_raceCp.triggerCount < 0) g_raceCp.triggerCount = 0;
		g_raceCp.oooLatch = -1;
		g_raceCp.index = cur + 1;
		if(g_raceCp.index >= g_raceCp.count){
			if(g_raceCp.lap + 1 < g_raceCp.lapCount){
				g_raceCp.lap++;
				g_raceCp.index = 0;
				g_raceCp.lapStartMs = g_raceCp.totalMs;
				g_raceCp.prevSplitMs = g_raceCp.totalMs;
				ev = RACE_CP_EVENT_LAP;
			} else {
				g_raceCp.finished = 1;
				g_raceCp.index = g_raceCp.count;
				ev = RACE_CP_EVENT_FINISH;
			}
		} else {
			g_raceCp.prevSplitMs = g_raceCp.totalMs;
			ev = RACE_CP_EVENT_ADVANCE;
		}
	} else if(cur + 1 < g_raceCp.count){
		// Skip detection: entering a future checkpoint out of order is
		// counted (latched on entry) but never advances progression.
		int j, found = -1;
		for(j = cur + 1; j < g_raceCp.count; j++){
			const RaceCheckpoint* fp = &g_raceCp.points[j];
			float fband = (fp->kind == RACE_CP_GATE) ? RACE_CP_BAND_GATE_M : RACE_CP_BAND_RING_M;
			if(Cp_CircleSegmentHit(px, py, pz, px, py, pz,
			                       fp->x, fp->y, fp->z, fp->radius, fband)){
				found = j;
				break;
			}
		}
		if(found >= 0){
			if(g_raceCp.oooLatch != found){
				g_raceCp.oooLatch = found;
				if(g_raceCp.outOfOrderCount < 1000000) g_raceCp.outOfOrderCount++;
			}
		} else {
			g_raceCp.oooLatch = -1;
		}
	}

	g_raceCp.prevX = px;
	g_raceCp.prevY = py;
	g_raceCp.prevZ = pz;
	g_raceCp.hasPrev = 1;
	return ev;
}

int RaceCheckpoints_Update(float px, float py, float pz, unsigned int dtMs)
{
	int ev = RACE_CP_EVENT_NONE;

	if(!g_raceCp.active || g_raceCp.finished || g_raceCp.aborted) return RACE_CP_EVENT_NONE;
	if(!Cp_FiniteF(px) || !Cp_FiniteF(py) || !Cp_FiniteF(pz)) return RACE_CP_EVENT_NONE;

	if(dtMs > RACE_CP_UPDATE_DT_MAX_MS) dtMs = RACE_CP_UPDATE_DT_MAX_MS;
	if(dtMs > 0u){
		if(g_raceCp.totalMs >= RACE_CP_TOTAL_CAP_MS - dtMs)
			g_raceCp.totalMs = RACE_CP_TOTAL_CAP_MS;
		else
			g_raceCp.totalMs += dtMs;
	}

	__try {
		ev = Cp_UpdateInner(px, py, pz);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_raceCp.hasPrev = 0;
		g_raceCp.faultCount++;
		if(g_raceCp.faultCount < 0) g_raceCp.faultCount = 0;
		ev = RACE_CP_EVENT_NONE;
		if(dbglog_first("RaceCpUpdateFault"))
			Cp_Log("[Race] checkpoint fault where=update");
	}

	if(ev == RACE_CP_EVENT_ADVANCE){
		Cp_Log("[Race] checkpoint i=%d total=%u split_ms=%u",
		       g_raceCp.prevIndex + 1, g_raceCp.totalMs, g_raceCp.lastSplitMs);
	} else if(ev == RACE_CP_EVENT_LAP){
		Cp_Log("[Race] checkpoint i=%d total=%u split_ms=%u",
		       g_raceCp.prevIndex + 1, g_raceCp.totalMs, g_raceCp.lastSplitMs);
		Cp_Log("[Race] checkpoint lap=%d i=%d total=%u split_ms=%u",
		       g_raceCp.lap + 1, g_raceCp.prevIndex + 1,
		       g_raceCp.totalMs, g_raceCp.lastSplitMs);
	} else if(ev == RACE_CP_EVENT_FINISH){
		Cp_Log("[Race] checkpoint i=%d total=%u split_ms=%u",
		       g_raceCp.prevIndex + 1, g_raceCp.totalMs, g_raceCp.lastSplitMs);
		Cp_Log("[Race] checkpoint finish cps=%d laps=%d total=%u split_ms=%u",
		       g_raceCp.count, g_raceCp.lapCount,
		       g_raceCp.totalMs, g_raceCp.lastSplitMs);
	}
	return ev;
}

int RaceCheckpoints_IsActive(void)
{
	return g_raceCp.active ? 1 : 0;
}

int RaceCheckpoints_IsFinished(void)
{
	return g_raceCp.finished ? 1 : 0;
}

int RaceCheckpoints_IsAborted(void)
{
	return g_raceCp.aborted ? 1 : 0;
}

int RaceCheckpoints_GetCount(void)
{
	if(!g_raceCp.active && g_raceCp.count <= 0) return 0;
	return g_raceCp.count;
}

const RaceCheckpoint* RaceCheckpoints_GetPoint(int index)
{
	if(!g_raceCp.active) return NULL;
	if(index < 0 || index >= g_raceCp.count) return NULL;
	return &g_raceCp.points[index];
}

int RaceCheckpoints_GetIndex(void)
{
	if(!g_raceCp.active) return -1;
	return g_raceCp.index;
}

int RaceCheckpoints_GetPrevIndex(void)
{
	if(!g_raceCp.active || g_raceCp.prevIndex < 0) return -1;
	return g_raceCp.prevIndex;
}

int RaceCheckpoints_GetLap(void)
{
	if(!g_raceCp.active) return 0;
	return g_raceCp.lap;
}

int RaceCheckpoints_GetLapCount(void)
{
	if(!g_raceCp.active) return 0;
	return g_raceCp.lapCount;
}

float RaceCheckpoints_GetProgress(void)
{
	int total, completed;
	if(!g_raceCp.active || g_raceCp.count <= 0 || g_raceCp.lapCount <= 0) return 0.0f;
	total = g_raceCp.count * g_raceCp.lapCount;
	if(total <= 0) return 0.0f;
	completed = g_raceCp.lap * g_raceCp.count + (g_raceCp.finished ? g_raceCp.count : g_raceCp.index);
	if(completed < 0) completed = 0;
	if(completed > total) completed = total;
	return (float)completed / (float)total;
}

unsigned int RaceCheckpoints_GetTotalMs(void)
{
	return g_raceCp.totalMs;
}

unsigned int RaceCheckpoints_GetSplit(int index)
{
	if(index < 0 || index >= g_raceCp.count) return 0u;
	return g_raceCp.splitMs[index];
}

unsigned int RaceCheckpoints_GetElapsedAt(int index)
{
	if(index < 0 || index >= g_raceCp.count) return 0u;
	return g_raceCp.elapsedAtMs[index];
}

unsigned int RaceCheckpoints_GetLastSplitMs(void)
{
	return g_raceCp.lastSplitMs;
}

const char* RaceCheckpoints_GetRouteId(void)
{
	if(g_raceCp.routeId[0] == '\0') return "";
	return g_raceCp.routeId;
}

const RaceCheckpointState* RaceCheckpoints_GetState(void)
{
	return &g_raceCp;
}

int RaceCheckpoints_GetTriggerCount(void)
{
	return g_raceCp.triggerCount;
}

int RaceCheckpoints_GetOutOfOrderCount(void)
{
	return g_raceCp.outOfOrderCount;
}

const char* RaceCheckpoints_GetKindName(int kind)
{
	switch(kind){
	case RACE_CP_RING:   return "ring";
	case RACE_CP_ARROW:  return "arrow";
	case RACE_CP_GATE:   return "gate";
	case RACE_CP_FINISH: return "finish";
	default:             return "unknown";
	}
}

// Link anchor: keeps the checkpoint engine + its bounded receipts linked in the
// ASI until R07-R10 reference the API from the verified frame hook (the linker
// otherwise /OPT:REF dead-strips an unreferenced TU). Never called at runtime.
extern "C" int RaceCheckpoints_LinkAnchor(void);
#pragma comment(linker, "/INCLUDE:_RaceCheckpoints_LinkAnchor")
extern "C" int RaceCheckpoints_LinkAnchor(void)
{
	return RaceCheckpoints_Update(0.0f, 0.0f, 0.0f, 0u);
}
