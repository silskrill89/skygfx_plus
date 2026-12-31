// R08 race route-line renderer (world-space glowing route line for the active
// route). See race_route.h and docs/reports/race-R08-route.md.
//
// Hardening notes:
//  - fixed static POD state (.bss) + bounded static Im2D vertex/index arrays;
//    no heap, no C++ objects with destructors in SEH-fenced functions
//    (/Zc:threadSafeInit- safe), no new textures/shaders/COM refs
//  - disabled path (config NULL / raceEnable=0 / legacyFaithful=1 /
//    raceRouteLineEnable=0) returns before any checkpoint query or draw work
//    and emits at most one one-shot skip receipt per reason
//  - world-space -> screen projection is pure math on a caller-supplied view
//    snapshot (FillViewFromCamera reads Scene.camera under null/finite/SEH
//    guards); behind-camera, non-finite, far (>2000 m) and off-screen points
//    are culled; segments with a culled endpoint are skipped
//  - segment emission is cap-bounded (64 segs / 256 verts / 384 indices);
//    screen coords clamped to +/-8192
//  - draw path uses only in-tree helpers: CPostEffects::ImmediateModeRender
//    StatesStore/Set/ReStore + SaveRawGeomStates/RestoreRawGeomStates +
//    pipeEnterCullMode/pipeForceCullMode/pipeExitCullMode + guardedIm2DRender
//    (SEH choke-point); restore runs in __finally on success and fault alike
//  - no game-address hook is installed here; RenderScene is called by R10
//    from a verified render context

#include "race_route.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

// Existing in-tree wrapper/global (declared in main_scene.cpp / postfx_internal.h).
extern void _rwD3D9RenderStateFlushCache(void);
extern void *overrideIm2dPixelShader;

static RaceRouteState g_rr;

// Bounded static Im2D geometry buffers (no heap; single render thread).
static RwIm2DVertex    g_routeVerts[RACE_ROUTE_MAX_VERTS];
static RwImVertexIndex g_routeIdx[RACE_ROUTE_MAX_INDICES];
static int g_routeVCount = 0;
static int g_routeICount = 0;
static float g_routeNearZ = 0.0f;

static void R_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int R_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static int R_Finite3(float x, float y, float z)
{
	return R_FiniteF(x) && R_FiniteF(y) && R_FiniteF(z);
}

static void R_CopyStr(char* dst, size_t cap, const char* src)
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

static unsigned int R_NextGen(unsigned int prev)
{
	unsigned int g = prev + 1u;
	if(g == 0u) g = 1u;
	return g;
}

const char* RaceRoute_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_ROUTE_SKIP_NONE:                return "none";
	case RACE_ROUTE_SKIP_NO_CONFIG:           return "no_config";
	case RACE_ROUTE_SKIP_DISABLED:            return "disabled";
	case RACE_ROUTE_SKIP_ROUTE_LINE_DISABLED: return "route_line_disabled";
	case RACE_ROUTE_SKIP_INACTIVE:            return "inactive";
	case RACE_ROUTE_SKIP_FINISHED:            return "finished";
	case RACE_ROUTE_SKIP_ABORTED:             return "aborted";
	case RACE_ROUTE_SKIP_NO_ROUTE:            return "no_route";
	case RACE_ROUTE_SKIP_INVALID_POINT:       return "invalid_point";
	case RACE_ROUTE_SKIP_NO_VIEW:             return "no_view";
	case RACE_ROUTE_SKIP_BAD_VIEW:            return "bad_view";
	case RACE_ROUTE_SKIP_NO_CAMERA:           return "no_camera";
	case RACE_ROUTE_SKIP_NO_DEVICE:           return "no_device";
	default:                                  return "unknown";
	}
}

// One-shot skip receipt per reason (bounded: <= RACE_ROUTE_SKIP_COUNT lines).
static void R_EmitSkip(int reason)
{
	unsigned int bit;
	if(reason <= RACE_ROUTE_SKIP_NONE || reason >= RACE_ROUTE_SKIP_COUNT) return;
	g_rr.lastSkipReason = reason;
	bit = 1u << (unsigned)reason;
	if(g_rr.skipMask & bit) return;
	g_rr.skipMask |= bit;
	R_Log("[Race] route skip reason=%s", RaceRoute_SkipReasonName(reason));
}

static void R_EmitFault(const char* tag, const char* where)
{
	if(dbglog_first(tag))
		R_Log("[Race] route fault where=%s", where);
}

static void R_ClearPrepared(void)
{
	RaceRouteState* st = &g_rr;
	if(st->prepared == 0 && st->pointCount == 0 && st->segCount == 0 &&
	   st->currentIndex == -1 && st->currentSeg == -1)
		return;
	st->prepared = 0;
	st->pointCount = 0;
	st->segCount = 0;
	st->currentIndex = -1;
	st->currentSeg = -1;
	st->lap = 0;
	st->lapCount = 0;
	st->isLoop = 0;
	st->routeId[0] = '\0';
	memset(st->points, 0, sizeof(st->points));
	st->lastReadySegs = -1; // force a fresh ready receipt on next activation
}

static int R_ConfigGate(int* outSkip)
{
	Config* cfg = config;
	if(cfg == NULL){ if(outSkip) *outSkip = RACE_ROUTE_SKIP_NO_CONFIG; return 0; }
	if(cfg->raceEnable == 0 || cfg->legacyFaithful != 0){
		if(outSkip) *outSkip = RACE_ROUTE_SKIP_DISABLED;
		return 0;
	}
	if(cfg->raceRouteLineEnable == 0){
		if(outSkip) *outSkip = RACE_ROUTE_SKIP_ROUTE_LINE_DISABLED;
		return 0;
	}
	if(outSkip) *outSkip = RACE_ROUTE_SKIP_NONE;
	return 1;
}

// ===========================================================================
// Prepare: snapshot active route from R06 API
// ===========================================================================

static void R_LogReadyChange(void)
{
	RaceRouteState* st = &g_rr;
	if(st->segCount <= 0) return;
	if(st->segCount == st->lastReadySegs && st->readyReceipts > 0) return;
	if(st->readyReceipts >= RACE_ROUTE_READY_RECEIPTS_MAX) return;
	st->lastReadySegs = st->segCount;
	st->readyReceipts++;
	R_Log("[Race] route ready segs=%d", st->segCount);
}

static int R_PrepareInner(float timeSeconds)
{
	RaceRouteState* st = &g_rr;
	int count, index, lap, lapCount, i;
	int segCount, isLoop, currentSeg = -1;
	float t;

	if(!RaceCheckpoints_IsActive()){
		if(RaceCheckpoints_IsFinished()){
			R_EmitSkip(RACE_ROUTE_SKIP_FINISHED);
		} else if(RaceCheckpoints_IsAborted()){
			R_EmitSkip(RACE_ROUTE_SKIP_ABORTED);
		} else {
			R_EmitSkip(RACE_ROUTE_SKIP_INACTIVE);
		}
		R_ClearPrepared();
		return 0;
	}
	if(RaceCheckpoints_IsFinished()){
		R_EmitSkip(RACE_ROUTE_SKIP_FINISHED);
		R_ClearPrepared();
		return 0;
	}
	if(RaceCheckpoints_IsAborted()){
		R_EmitSkip(RACE_ROUTE_SKIP_ABORTED);
		R_ClearPrepared();
		return 0;
	}

	count = RaceCheckpoints_GetCount();
	if(count < 2 || count > RACE_ROUTE_MAX_POINTS){
		R_EmitSkip(RACE_ROUTE_SKIP_NO_ROUTE);
		R_ClearPrepared();
		return 0;
	}
	index = RaceCheckpoints_GetIndex();
	lap = RaceCheckpoints_GetLap();
	lapCount = RaceCheckpoints_GetLapCount();

	memset(st->points, 0, sizeof(st->points));
	for(i = 0; i < count; i++){
		const RaceCheckpoint* cp = RaceCheckpoints_GetPoint(i);
		if(cp == NULL || !R_Finite3(cp->x, cp->y, cp->z)){
			R_EmitSkip(RACE_ROUTE_SKIP_INVALID_POINT);
			R_ClearPrepared();
			return 0;
		}
		st->points[i].x = cp->x;
		st->points[i].y = cp->y;
		st->points[i].z = cp->z;
		st->points[i].kind = (cp->kind >= 0 && cp->kind <= RACE_CP_KIND_MAX) ? cp->kind : RACE_CP_RING;
	}

	isLoop = (lapCount > 1) ? 1 : 0;
	segCount = count - 1 + isLoop;
	if(segCount < 1) segCount = 1;
	if(segCount > RACE_ROUTE_MAX_SEGMENTS) segCount = RACE_ROUTE_MAX_SEGMENTS;

	// Current leg = segment ending at the current target. index 0 wraps from
	// the last point only on a circuit; otherwise there is no current leg.
	if(index > 0 && index < count){
		currentSeg = index - 1;
	} else if(index == 0 && isLoop){
		currentSeg = segCount - 1;
	} else {
		currentSeg = -1;
	}

	t = timeSeconds;
	if(!R_FiniteF(t) || t < 0.0f) t = 0.0f;
	if(t > 1e9f) t = 0.0f;
	t = fmodf(t, RACE_ROUTE_TIME_WRAP_S);
	if(!R_FiniteF(t) || t < 0.0f) t = 0.0f;

	st->generation = R_NextGen(st->generation);
	st->prepared = 1;
	st->pointCount = count;
	st->segCount = segCount;
	st->currentIndex = (index >= 0 && index < count) ? index : -1;
	st->currentSeg = currentSeg;
	st->lap = lap;
	st->lapCount = lapCount;
	st->isLoop = isLoop;
	R_CopyStr(st->routeId, sizeof(st->routeId), RaceCheckpoints_GetRouteId());
	st->timeSec = t;

	R_LogReadyChange();
	return segCount;
}

int RaceRoute_Prepare(float timeSeconds)
{
	int skip = RACE_ROUTE_SKIP_NONE;
	int rc = 0;
	if(!R_ConfigGate(&skip)){
		R_EmitSkip(skip);
		R_ClearPrepared();
		return 0;
	}
	__try {
		rc = R_PrepareInner(timeSeconds);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_rr.faultCount++;
		if(g_rr.faultCount < 0) g_rr.faultCount = 0;
		g_rr.prepared = 0;
		g_rr.pointCount = 0;
		g_rr.segCount = 0;
		R_EmitFault("RaceRouteFaultPrepare", "prepare");
		rc = 0;
	}
	return rc;
}

// ===========================================================================
// Camera view snapshot (Scene.camera; read-only, null/finite/SEH guarded)
// ===========================================================================

static int R_FillViewInner(RaceRouteView* out)
{
	RwCamera* cam = Scene.camera;
	RwFrame* frame;
	RwMatrix* ltm;
	float vwX, vwY, nearZ, sw, sh;

	if(cam == NULL) return 0;
	frame = RwCameraGetFrame(cam);
	if(frame == NULL) return 0;
	ltm = RwFrameGetLTM(frame);
	if(ltm == NULL) return 0;

	if(!R_Finite3(ltm->right.x, ltm->right.y, ltm->right.z)) return 0;
	if(!R_Finite3(ltm->up.x, ltm->up.y, ltm->up.z)) return 0;
	if(!R_Finite3(ltm->at.x, ltm->at.y, ltm->at.z)) return 0;
	if(!R_Finite3(ltm->pos.x, ltm->pos.y, ltm->pos.z)) return 0;

	vwX = cam->viewWindow.x;
	vwY = cam->viewWindow.y;
	if(!R_FiniteF(vwX) || !R_FiniteF(vwY) || !(vwX > 1e-6f) || !(vwY > 1e-6f))
		return 0;

	nearZ = cam->nearPlane;
	if(!R_FiniteF(nearZ) || !(nearZ > 1e-6f)) nearZ = 0.5f;

	sw = 0.0f; sh = 0.0f;
	if(cam->frameBuffer != NULL){
		sw = (float)cam->frameBuffer->width;
		sh = (float)cam->frameBuffer->height;
	}
	if(!R_FiniteF(sw) || !R_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)){
		if(RsGlobal != NULL){
			sw = (float)RsGlobal->MaximumWidth;
			sh = (float)RsGlobal->MaximumHeight;
		}
	}
	if(!R_FiniteF(sw) || !R_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)) return 0;
	if(sw > 16384.0f) sw = 16384.0f;
	if(sh > 16384.0f) sh = 16384.0f;

	out->parallel = (cam->projectionType == rwPARALLEL) ? 1 : 0;
	out->right[0] = ltm->right.x; out->right[1] = ltm->right.y; out->right[2] = ltm->right.z;
	out->up[0] = ltm->up.x; out->up[1] = ltm->up.y; out->up[2] = ltm->up.z;
	out->at[0] = ltm->at.x; out->at[1] = ltm->at.y; out->at[2] = ltm->at.z;
	out->pos[0] = ltm->pos.x; out->pos[1] = ltm->pos.y; out->pos[2] = ltm->pos.z;
	out->viewWinX = vwX;
	out->viewWinY = vwY;
	out->nearZ = nearZ;
	out->screenW = sw;
	out->screenH = sh;
	return 1;
}

int RaceRoute_FillViewFromCamera(RaceRouteView* out)
{
	int ok = 0;
	if(out == NULL) return 0;
	__try {
		ok = R_FillViewInner(out);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		R_EmitFault("RaceRouteFaultView", "view");
	}
	if(!ok) memset(out, 0, sizeof(*out));
	return ok;
}

// ===========================================================================
// Projection + bounded geometry emission (pure math, no engine calls)
// ===========================================================================

static int R_ViewValid(const RaceRouteView* v)
{
	if(v == NULL) return 0;
	if(!R_Finite3(v->right[0], v->right[1], v->right[2])) return 0;
	if(!R_Finite3(v->up[0], v->up[1], v->up[2])) return 0;
	if(!R_Finite3(v->at[0], v->at[1], v->at[2])) return 0;
	if(!R_Finite3(v->pos[0], v->pos[1], v->pos[2])) return 0;
	if(!R_FiniteF(v->viewWinX) || !(v->viewWinX > 1e-6f)) return 0;
	if(!R_FiniteF(v->viewWinY) || !(v->viewWinY > 1e-6f)) return 0;
	if(!R_FiniteF(v->nearZ) || !(v->nearZ > 1e-6f)) return 0;
	if(!R_FiniteF(v->screenW) || !(v->screenW >= 1.0f) || v->screenW > 16384.0f) return 0;
	if(!R_FiniteF(v->screenH) || !(v->screenH >= 1.0f) || v->screenH > 16384.0f) return 0;
	return 1;
}

static int R_Project(const RaceRouteView* v, float wx, float wy, float wz,
                     float* outSx, float* outSy)
{
	float dx, dy, dz, vx, vy, vz, ndcX, ndcY, sx, sy;

	if(!R_Finite3(wx, wy, wz)) return 0;
	dx = wx - v->pos[0];
	dy = wy - v->pos[1];
	dz = wz - v->pos[2];
	vx = dx * v->right[0] + dy * v->right[1] + dz * v->right[2];
	vy = dx * v->up[0] + dy * v->up[1] + dz * v->up[2];
	vz = dx * v->at[0] + dy * v->at[1] + dz * v->at[2];
	if(!R_Finite3(vx, vy, vz)) return 0;

	if(v->parallel){
		ndcX = vx / v->viewWinX;
		ndcY = vy / v->viewWinY;
	} else {
		float denomX, denomY;
		if(!(vz > 1e-4f)) return 0; // behind / on the camera plane
		if(vz > RACE_ROUTE_MAX_DIST_M) return 0;
		denomX = vz * v->viewWinX;
		denomY = vz * v->viewWinY;
		if(!R_FiniteF(denomX) || !R_FiniteF(denomY) || !(denomX > 1e-6f) || !(denomY > 1e-6f)) return 0;
		ndcX = vx / denomX;
		ndcY = vy / denomY;
	}
	if(!R_FiniteF(ndcX) || !R_FiniteF(ndcY)) return 0;
	sx = (ndcX * 0.5f + 0.5f) * v->screenW;
	sy = (0.5f - ndcY * 0.5f) * v->screenH;
	if(!R_FiniteF(sx) || !R_FiniteF(sy)) return 0;
	if(outSx) *outSx = sx;
	if(outSy) *outSy = sy;
	return 1;
}

static unsigned char R_AlphaByte(float a)
{
	if(!R_FiniteF(a) || a <= 0.0f) return 0;
	if(a >= 255.0f) return 255;
	return (unsigned char)(a + 0.5f);
}

static float R_ClampCoord(float v)
{
	if(!R_FiniteF(v)) return 0.0f;
	if(v < -8192.0f) return -8192.0f;
	if(v > 8192.0f) return 8192.0f;
	return v;
}

// Emit one quad (2 triangles, 4 verts, 6 indices) into the static buffers.
// Returns 1 when emitted, 0 when skipped (non-finite or budget exhausted).
static int R_AddQuad(float x0, float y0, float x1, float y1,
                     float x2, float y2, float x3, float y3,
                     unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	int base;
	RwIm2DVertex* v;
	float xs[4], ys[4];
	int i;

	if(!R_Finite3(x0, y0, 1.0f) || !R_Finite3(x1, y1, 1.0f) ||
	   !R_Finite3(x2, y2, 1.0f) || !R_Finite3(x3, y3, 1.0f))
		return 0;
	if(g_routeVCount + 4 > RACE_ROUTE_MAX_VERTS) return 0;
	if(g_routeICount + 6 > RACE_ROUTE_MAX_INDICES) return 0;
	if(g_routeVCount + 4 > 65535) return 0;

	xs[0] = R_ClampCoord(x0); ys[0] = R_ClampCoord(y0);
	xs[1] = R_ClampCoord(x1); ys[1] = R_ClampCoord(y1);
	xs[2] = R_ClampCoord(x2); ys[2] = R_ClampCoord(y2);
	xs[3] = R_ClampCoord(x3); ys[3] = R_ClampCoord(y3);

	base = g_routeVCount;
	for(i = 0; i < 4; i++){
		v = &g_routeVerts[base + i];
		RwIm2DVertexSetScreenX(v, xs[i]);
		RwIm2DVertexSetScreenY(v, ys[i]);
		RwIm2DVertexSetScreenZ(v, g_routeNearZ);
		RwIm2DVertexSetRecipCameraZ(v, 1.0f);
		RwIm2DVertexSetU(v, 0.0f, 1.0f);
		RwIm2DVertexSetV(v, 0.0f, 1.0f);
		RwIm2DVertexSetIntRGBA(v, (RwUInt32)r, (RwUInt32)g, (RwUInt32)b, (RwUInt32)a);
	}
	g_routeIdx[g_routeICount + 0] = (RwImVertexIndex)(base + 0);
	g_routeIdx[g_routeICount + 1] = (RwImVertexIndex)(base + 1);
	g_routeIdx[g_routeICount + 2] = (RwImVertexIndex)(base + 2);
	g_routeIdx[g_routeICount + 3] = (RwImVertexIndex)(base + 0);
	g_routeIdx[g_routeICount + 4] = (RwImVertexIndex)(base + 2);
	g_routeIdx[g_routeICount + 5] = (RwImVertexIndex)(base + 3);
	g_routeVCount += 4;
	g_routeICount += 6;
	return 1;
}

// Thick line segment as a quad in screen space.
static int R_AddStroke(float x0, float y0, float x1, float y1, float thick,
                       unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	float dx, dy, len2, inv, nx, ny;
	if(!R_Finite3(x0, y0, 1.0f) || !R_Finite3(x1, y1, 1.0f)) return 0;
	if(!R_FiniteF(thick) || !(thick > 0.0f)) return 0;
	dx = x1 - x0;
	dy = y1 - y0;
	len2 = dx * dx + dy * dy;
	if(!R_FiniteF(len2) || !(len2 > 1e-6f)) return 0;
	inv = 1.0f / sqrtf(len2);
	if(!R_FiniteF(inv)) return 0;
	nx = -dy * inv * (thick * 0.5f);
	ny = dx * inv * (thick * 0.5f);
	if(!R_FiniteF(nx) || !R_FiniteF(ny)) return 0;
	return R_AddQuad(x0 + nx, y0 + ny, x1 + nx, y1 + ny,
	                 x1 - nx, y1 - ny, x0 - nx, y0 - ny, r, g, b, a);
}

static int R_BuildList(const RaceRouteView* view, int* outVerts, int* outIdx, int* outSegs)
{
	RaceRouteState* st = &g_rr;
	float sx[RACE_ROUTE_MAX_POINTS];
	float sy[RACE_ROUTE_MAX_POINTS];
	unsigned char pv[RACE_ROUTE_MAX_POINTS];
	int count, segs, i, pass;
	int drawn = 0;
	float timeSec, pulse, marginX, marginY;

	g_routeVCount = 0;
	g_routeICount = 0;
	g_routeNearZ = 0.0f;
	__try {
		g_routeNearZ = RwIm2DGetNearScreenZ();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_routeNearZ = 0.0f;
	}
	if(!R_FiniteF(g_routeNearZ)) g_routeNearZ = 0.0f;

	timeSec = st->timeSec;
	if(!R_FiniteF(timeSec) || timeSec < 0.0f) timeSec = 0.0f;
	pulse = 0.5f + 0.5f * sinf(timeSec * 4.0f);
	if(!R_FiniteF(pulse)) pulse = 0.5f;
	if(pulse < 0.0f) pulse = 0.0f;
	if(pulse > 1.0f) pulse = 1.0f;

	count = st->pointCount;
	if(count > RACE_ROUTE_MAX_POINTS) count = RACE_ROUTE_MAX_POINTS;
	segs = st->segCount;
	if(segs > RACE_ROUTE_MAX_SEGMENTS) segs = RACE_ROUTE_MAX_SEGMENTS;

	// Project all points once (ground/checkpoint height + small lift).
	for(i = 0; i < RACE_ROUTE_MAX_POINTS; i++){ sx[i] = 0.0f; sy[i] = 0.0f; pv[i] = 0; }
	for(i = 0; i < count; i++){
		const RaceRoutePoint* p = &st->points[i];
		float fx, fy;
		if(!R_Finite3(p->x, p->y, p->z)) continue;
		if(!R_Project(view, p->x, p->y, p->z + RACE_ROUTE_LIFT_M, &fx, &fy)) continue;
		sx[i] = fx; sy[i] = fy; pv[i] = 1;
	}

	marginX = RACE_ROUTE_SCREEN_MARGIN_PX;
	marginY = RACE_ROUTE_SCREEN_MARGIN_PX;

	// Two passes: current leg first (so budget never crowds out the highlight),
	// then the remaining trail/ahead legs in order.
	for(pass = 0; pass < 2; pass++){
		for(i = 0; i < segs; i++){
			int a, b, isCurrent, isWrap, ahead, beforeV;
			float x0, y0, x1, y1, minX, maxX, minY, maxY;
			unsigned char r, g, blue, alpha;

			isCurrent = (i == st->currentSeg) ? 1 : 0;
			if(pass == 0 && !isCurrent) continue;
			if(pass == 1 && isCurrent) continue;

			isWrap = (st->isLoop && i == count - 1) ? 1 : 0;
			if(isWrap){
				a = count - 1; b = 0;
			} else {
				a = i; b = i + 1;
			}
			if(a < 0 || a >= count || b < 0 || b >= count) continue;
			if(!pv[a] || !pv[b]) continue;

			x0 = sx[a]; y0 = sy[a]; x1 = sx[b]; y1 = sy[b];
			if(!R_Finite3(x0, y0, 1.0f) || !R_Finite3(x1, y1, 1.0f)) continue;
			minX = (x0 < x1) ? x0 : x1; maxX = (x0 > x1) ? x0 : x1;
			minY = (y0 < y1) ? y0 : y1; maxY = (y0 > y1) ? y0 : y1;
			if(maxX < -marginX || minX > view->screenW + marginX ||
			   maxY < -marginY || minY > view->screenH + marginY)
				continue;

			beforeV = g_routeVCount;
			if(isCurrent){
				float aOuter = 45.0f + 45.0f * pulse;
				float aInner = 165.0f + 90.0f * pulse;
				// Glow halo then bright core.
				R_AddStroke(x0, y0, x1, y1, 12.0f, 90, 200, 255, R_AlphaByte(aOuter));
				R_AddStroke(x0, y0, x1, y1, 5.0f, 210, 245, 255, R_AlphaByte(aInner));
			} else {
				if(isWrap) ahead = 1;
				else if(st->currentIndex < 0) ahead = 0;
				else ahead = (b > st->currentIndex) ? 1 : 0;
				if(ahead){
					r = 110; g = 220; blue = 255; alpha = 130;
					R_AddStroke(x0, y0, x1, y1, 3.0f, r, g, blue, alpha);
				} else {
					r = 255; g = 180; blue = 70; alpha = 70;
					R_AddStroke(x0, y0, x1, y1, 2.2f, r, g, blue, alpha);
				}
			}
			if(g_routeVCount > beforeV) drawn++;
		}
	}

	if(outVerts) *outVerts = g_routeVCount;
	if(outIdx) *outIdx = g_routeICount;
	if(outSegs) *outSegs = drawn;
	return drawn;
}

// ===========================================================================
// Draw: existing in-tree 3-layer state guard + Im2D choke-point
// ===========================================================================

static int R_DrawVertices(int nVerts, int nIdx)
{
	DWORD rawGeom[RAW_GEOM_STATE_COUNT];
	int rawSaved = 0;
	int imStored = 0;
	int cullSaved = 0;
	int drawn = 0;
	int faulted = 0;
	RwUInt32 cullMode = rwCULLMODECULLNONE;

	if(nVerts <= 0 || nIdx <= 0) return 0;
	if(nVerts > RACE_ROUTE_MAX_VERTS || nIdx > RACE_ROUTE_MAX_INDICES) return 0;
	if(d3d9device == NULL) return 0;
	memset(rawGeom, 0, sizeof(rawGeom));

	__try {
		__try {
			rawSaved = SaveRawGeomStates(rawGeom) ? 1 : 0;
			cullMode = pipeEnterCullMode();
			cullSaved = 1;
			pipeForceCullMode(rwCULLMODECULLNONE);

			CPostEffects::ImmediateModeRenderStatesStore();
			imStored = 1;
			CPostEffects::ImmediateModeRenderStatesSet();

			// Vertex-coloured, untextured, unlit alpha-blended 2D overlay.
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
			_rwD3D9RenderStateFlushCache();
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetTexture(0, NULL);
			}

			// In-tree SEH choke-point: checks verts/idx, Scene.camera and the
			// begun-camera gate (0xC9BCC0), clears overrideIm2dPixelShader.
			drawn = guardedIm2DRender(NULL, rwPRIMTYPETRILIST,
			                          g_routeVerts, nVerts,
			                          g_routeIdx, nIdx, "race_route") ? 1 : 0;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			faulted = 1;
		}
	} __finally {
		if(imStored){
			CPostEffects::ImmediateModeRenderStatesReStore();
			imStored = 0;
		}
		if(cullSaved){
			pipeExitCullMode(cullMode);
			cullSaved = 0;
		}
		if(rawSaved){
			RestoreRawGeomStates(rawGeom);
			rawSaved = 0;
		}
	}

	if(faulted){
		R_EmitFault("RaceRouteFaultDraw", "draw");
		return 0;
	}
	return drawn;
}

static void R_LogRenderChange(int segs)
{
	RaceRouteState* st = &g_rr;
	if(segs <= 0) return;
	if(st->renderReceipts > 0 && segs == st->lastRenderSegs) return;
	if(st->renderReceipts >= RACE_ROUTE_RENDER_RECEIPTS_MAX) return;
	st->lastRenderSegs = segs;
	st->renderReceipts++;
	R_Log("[Race] route render segs=%d", segs);
}

int RaceRoute_Render(const RaceRouteView* view)
{
	RaceRouteState* st = &g_rr;
	int skip = RACE_ROUTE_SKIP_NONE;
	int nVerts = 0, nIdx = 0, drawn = 0;

	if(!R_ConfigGate(&skip)){
		R_EmitSkip(skip);
		return 0;
	}
	if(st->prepared == 0 || st->segCount <= 0 || st->pointCount < 2) return 0;
	if(d3d9device == NULL){
		R_EmitSkip(RACE_ROUTE_SKIP_NO_DEVICE);
		return 0;
	}
	if(view == NULL){
		R_EmitSkip(RACE_ROUTE_SKIP_NO_VIEW);
		return 0;
	}
	if(!R_ViewValid(view)){
		R_EmitSkip(RACE_ROUTE_SKIP_BAD_VIEW);
		return 0;
	}
	if(!RaceCheckpoints_IsActive() || RaceCheckpoints_IsFinished() ||
	   RaceCheckpoints_IsAborted()){
		// Stale snapshot between Prepare and Render: drop it quietly.
		R_ClearPrepared();
		return 0;
	}

	__try {
		R_BuildList(view, &nVerts, &nIdx, &drawn);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		st->faultCount++;
		if(st->faultCount < 0) st->faultCount = 0;
		R_EmitFault("RaceRouteFaultBuild", "build");
		return 0;
	}
	if(drawn <= 0 || nVerts <= 0 || nIdx <= 0) return 0;
	{
		int nBuilt = drawn;
		if(!R_DrawVertices(nVerts, nIdx)) return 0;
		st->renderSegs = nBuilt;
		if(st->renderFrames < 1000000000) st->renderFrames++;
		R_LogRenderChange(nBuilt);
		return nBuilt;
	}
}

int RaceRoute_RenderScene(void)
{
	RaceRouteView view;
	int skip = RACE_ROUTE_SKIP_NONE;
	if(!R_ConfigGate(&skip)){
		R_EmitSkip(skip);
		return 0;
	}
	memset(&view, 0, sizeof(view));
	if(!RaceRoute_FillViewFromCamera(&view)){
		R_EmitSkip(RACE_ROUTE_SKIP_NO_CAMERA);
		return 0;
	}
	return RaceRoute_Render(&view);
}

// ===========================================================================
// Queries
// ===========================================================================

const RaceRouteState* RaceRoute_GetState(void)
{
	return &g_rr;
}

int RaceRoute_IsPrepared(void)
{
	return g_rr.prepared ? 1 : 0;
}

int RaceRoute_GetVersion(void)
{
	return RACE_ROUTE_API_VERSION;
}

// R08 link anchor removed by R10: RaceRoute_Prepare and
// RaceRoute_RenderScene are now referenced from the verified per-frame /
// RenderEffects call sites in src/core/main_scene.cpp, so /OPT:REF retains
// this TU and its bounded receipt templates.
