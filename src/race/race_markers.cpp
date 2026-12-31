// R07 race markers module (world-space checkpoint markers for the active route).
// See race_markers.h and docs/reports/race-R07-markers.md.
//
// Hardening notes:
//  - fixed static POD state (.bss) + bounded static Im2D vertex/index arrays;
//    no heap, no C++ objects with destructors in SEH-fenced functions
//    (/Zc:threadSafeInit- safe), no new textures/shaders/COM refs
//  - disabled path (config NULL / raceEnable=0 / legacyFaithful=1 /
//    raceHudEnable=0) returns before any checkpoint query or draw work and
//    emits at most one one-shot skip receipt per reason
//  - world-space -> screen projection is pure math on a caller-supplied view
//    snapshot (FillViewFromCamera reads Scene.camera under null/finite/SEH
//    guards); behind-camera, non-finite, far and off-screen markers are culled
//  - radius is clamped; degenerate/zero/non-finite radius falls back to a
//    fixed pixel radius; vertex/index emission is cap-bounded per quad
//  - draw path uses only in-tree helpers: CPostEffects::ImmediateModeRender
//    StatesStore/Set/ReStore + SaveRawGeomStates/RestoreRawGeomStates +
//    pipeEnterCullMode/pipeForceCullMode/pipeExitCullMode + guardedIm2DRender
//    (SEH choke-point); restore runs in __finally on success and fault alike
//  - no game-address hook is installed here; RenderScene is called by R10
//    from a verified render context

#include "race_markers.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

// Existing in-tree wrapper/global (declared in main_scene.cpp / postfx_internal.h).
extern void _rwD3D9RenderStateFlushCache(void);
extern void *overrideIm2dPixelShader;

static RaceMarkersState g_rm;

// Bounded static Im2D geometry buffers (no heap; single render thread).
static RwIm2DVertex   g_markerVerts[RACE_MARKER_MAX_VERTS];
static RwImVertexIndex g_markerIdx[RACE_MARKER_MAX_INDICES];
static int g_markerVCount = 0;
static int g_markerICount = 0;
static float g_markerNearZ = 0.0f;

static const float kDirX[16] = {
	1.0000000f, 0.9238795f, 0.7071068f, 0.3826834f,
	0.0000000f, -0.3826834f, -0.7071068f, -0.9238795f,
	-1.0000000f, -0.9238795f, -0.7071068f, -0.3826834f,
	0.0000000f, 0.3826834f, 0.7071068f, 0.9238795f
};
static const float kDirY[16] = {
	0.0000000f, 0.3826834f, 0.7071068f, 0.9238795f,
	1.0000000f, 0.9238795f, 0.7071068f, 0.3826834f,
	0.0000000f, -0.3826834f, -0.7071068f, -0.9238795f,
	-1.0000000f, -0.9238795f, -0.7071068f, -0.3826834f
};

static void M_Log(const char* fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int M_FiniteF(float v)
{
	return (v == v) && (v > -1e30f) && (v < 1e30f);
}

static int M_Finite3(float x, float y, float z)
{
	return M_FiniteF(x) && M_FiniteF(y) && M_FiniteF(z);
}

static void M_CopyStr(char* dst, size_t cap, const char* src)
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

static unsigned int M_NextGen(unsigned int prev)
{
	unsigned int g = prev + 1u;
	if(g == 0u) g = 1u;
	return g;
}

const char* RaceMarkers_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_MARKER_SKIP_NONE:          return "none";
	case RACE_MARKER_SKIP_NO_CONFIG:     return "no_config";
	case RACE_MARKER_SKIP_DISABLED:      return "disabled";
	case RACE_MARKER_SKIP_HUD_DISABLED:  return "hud_disabled";
	case RACE_MARKER_SKIP_INACTIVE:      return "inactive";
	case RACE_MARKER_SKIP_FINISHED:      return "finished";
	case RACE_MARKER_SKIP_ABORTED:       return "aborted";
	case RACE_MARKER_SKIP_NO_ROUTE:      return "no_route";
	case RACE_MARKER_SKIP_NO_TARGET:     return "no_target";
	case RACE_MARKER_SKIP_INVALID_POINT: return "invalid_point";
	case RACE_MARKER_SKIP_NO_VIEW:       return "no_view";
	case RACE_MARKER_SKIP_BAD_VIEW:      return "bad_view";
	case RACE_MARKER_SKIP_NO_CAMERA:     return "no_camera";
	case RACE_MARKER_SKIP_NO_DEVICE:     return "no_device";
	default:                             return "unknown";
	}
}

static const char* M_KindSummary(int kindMask)
{
	int bits = 0, last = -1;
	int k;
	for(k = 0; k <= RACE_CP_KIND_MAX; k++){
		if(kindMask & (1 << k)){ bits++; last = k; }
	}
	if(bits == 1 && last >= 0) return RaceCheckpoints_GetKindName(last);
	if(bits == 0) return "none";
	return "mixed";
}

// One-shot skip receipt per reason (bounded: <= RACE_MARKER_SKIP_COUNT lines).
static void M_EmitSkip(int reason)
{
	unsigned int bit;
	if(reason <= RACE_MARKER_SKIP_NONE || reason >= RACE_MARKER_SKIP_COUNT) return;
	g_rm.lastSkipReason = reason;
	bit = 1u << (unsigned)reason;
	if(g_rm.skipMask & bit) return;
	g_rm.skipMask |= bit;
	M_Log("[Race] marker skip reason=%s", RaceMarkers_SkipReasonName(reason));
}

static void M_EmitFault(const char* tag, const char* where)
{
	if(dbglog_first(tag))
		M_Log("[Race] markers fault where=%s", where);
}

static void M_ClearPrepared(void)
{
	RaceMarkersState* st = &g_rm;
	if(st->prepared == 0 && st->count == 0 && st->currentIndex == -1 && st->nextIndex == -1)
		return;
	st->prepared = 0;
	st->count = 0;
	st->routeCount = 0;
	st->currentIndex = -1;
	st->nextIndex = -1;
	st->lap = 0;
	st->lapCount = 0;
	st->routeId[0] = '\0';
	memset(st->markers, 0, sizeof(st->markers));
	st->lastReadyCurrent = -2; // force a fresh ready receipt on next activation
	st->lastReadyNext = -2;
	st->lastReadyCount = -1;
	st->lastReadyKind = -1;
}

static int M_ConfigGate(int* outSkip)
{
	Config* cfg = config;
	if(cfg == NULL){ if(outSkip) *outSkip = RACE_MARKER_SKIP_NO_CONFIG; return 0; }
	if(cfg->raceEnable == 0 || cfg->legacyFaithful != 0){
		if(outSkip) *outSkip = RACE_MARKER_SKIP_DISABLED;
		return 0;
	}
	if(cfg->raceHudEnable == 0){
		if(outSkip) *outSkip = RACE_MARKER_SKIP_HUD_DISABLED;
		return 0;
	}
	if(outSkip) *outSkip = RACE_MARKER_SKIP_NONE;
	return 1;
}

// ===========================================================================
// Prepare: snapshot current (+ next preview) checkpoint from R06 API
// ===========================================================================

static void M_LogReadyChange(void)
{
	RaceMarkersState* st = &g_rm;
	int curKind;
	if(st->count <= 0) return;
	curKind = st->markers[0].kind;
	if(st->currentIndex == st->lastReadyCurrent &&
	   st->nextIndex == st->lastReadyNext &&
	   st->routeCount == st->lastReadyCount &&
	   curKind == st->lastReadyKind &&
	   st->readyReceipts > 0)
		return;
	if(st->readyReceipts >= RACE_MARKER_READY_RECEIPTS_MAX) return;
	st->lastReadyCurrent = st->currentIndex;
	st->lastReadyNext = st->nextIndex;
	st->lastReadyCount = st->routeCount;
	st->lastReadyKind = curKind;
	st->readyReceipts++;
	M_Log("[Race] markers ready count=%d current=%d total=%d next=%d kind=%s route=%s",
	      st->count, st->currentIndex + 1, st->routeCount,
	      (st->nextIndex >= 0) ? (st->nextIndex + 1) : 0,
	      RaceCheckpoints_GetKindName(curKind), st->routeId);
}

static int M_FillMarkerEntry(RaceMarkerEntry* dst, int index, int isCurrent)
{
	const RaceCheckpoint* cp;
	if(dst == NULL) return 0;
	cp = RaceCheckpoints_GetPoint(index);
	if(cp == NULL) return 0;
	if(!M_Finite3(cp->x, cp->y, cp->z)) return 0;
	if(!M_FiniteF(cp->radius) || !(cp->radius > 0.0f)) return 0;
	dst->index = index;
	dst->kind = (cp->kind >= 0 && cp->kind <= RACE_CP_KIND_MAX) ? cp->kind : RACE_CP_RING;
	dst->x = cp->x;
	dst->y = cp->y;
	dst->z = cp->z;
	dst->radius = cp->radius;
	dst->isCurrent = isCurrent ? 1 : 0;
	return 1;
}

static int M_PrepareInner(float timeSeconds)
{
	RaceMarkersState* st = &g_rm;
	int count, index, lap, lapCount, nextIndex = -1;
	int mcount = 0;
	float t;

	if(!RaceCheckpoints_IsActive()){
		if(RaceCheckpoints_IsFinished()){
			M_EmitSkip(RACE_MARKER_SKIP_FINISHED);
		} else if(RaceCheckpoints_IsAborted()){
			M_EmitSkip(RACE_MARKER_SKIP_ABORTED);
		} else {
			M_EmitSkip(RACE_MARKER_SKIP_INACTIVE);
		}
		M_ClearPrepared();
		return 0;
	}
	if(RaceCheckpoints_IsFinished()){
		M_EmitSkip(RACE_MARKER_SKIP_FINISHED);
		M_ClearPrepared();
		return 0;
	}
	if(RaceCheckpoints_IsAborted()){
		M_EmitSkip(RACE_MARKER_SKIP_ABORTED);
		M_ClearPrepared();
		return 0;
	}

	count = RaceCheckpoints_GetCount();
	if(count <= 0 || count > RACE_CP_MAX_POINTS){
		M_EmitSkip(RACE_MARKER_SKIP_NO_ROUTE);
		M_ClearPrepared();
		return 0;
	}
	index = RaceCheckpoints_GetIndex();
	if(index < 0 || index >= count){
		M_EmitSkip(RACE_MARKER_SKIP_NO_TARGET);
		M_ClearPrepared();
		return 0;
	}
	lap = RaceCheckpoints_GetLap();
	lapCount = RaceCheckpoints_GetLapCount();

	if(index + 1 < count){
		nextIndex = index + 1;
	} else if(lapCount > 1 && lap + 1 < lapCount){
		nextIndex = 0; // circuit wrap preview
	}
	if(nextIndex == index) nextIndex = -1;

	t = timeSeconds;
	if(!M_FiniteF(t) || t < 0.0f) t = 0.0f;
	if(t > 1e9f) t = 0.0f;
	t = fmodf(t, RACE_MARKER_TIME_WRAP_S);
	if(!M_FiniteF(t) || t < 0.0f) t = 0.0f;

	memset(st->markers, 0, sizeof(st->markers));
	if(!M_FillMarkerEntry(&st->markers[0], index, 1)){
		M_EmitSkip(RACE_MARKER_SKIP_INVALID_POINT);
		M_ClearPrepared();
		return 0;
	}
	mcount = 1;
	if(nextIndex >= 0 && nextIndex != index){
		if(M_FillMarkerEntry(&st->markers[1], nextIndex, 0))
			mcount = 2;
	}

	st->generation = M_NextGen(st->generation);
	st->prepared = 1;
	st->count = mcount;
	st->routeCount = count;
	st->currentIndex = index;
	st->nextIndex = (mcount >= 2) ? nextIndex : -1;
	st->lap = lap;
	st->lapCount = lapCount;
	M_CopyStr(st->routeId, sizeof(st->routeId), RaceCheckpoints_GetRouteId());
	st->timeSec = t;

	M_LogReadyChange();
	return mcount;
}

int RaceMarkers_Prepare(float timeSeconds)
{
	int skip = RACE_MARKER_SKIP_NONE;
	int rc = 0;
	if(!M_ConfigGate(&skip)){
		M_EmitSkip(skip);
		M_ClearPrepared();
		return 0;
	}
	__try {
		rc = M_PrepareInner(timeSeconds);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_rm.faultCount++;
		if(g_rm.faultCount < 0) g_rm.faultCount = 0;
		g_rm.prepared = 0;
		g_rm.count = 0;
		M_EmitFault("RaceMarkersFaultPrepare", "prepare");
		rc = 0;
	}
	return rc;
}

// ===========================================================================
// Camera view snapshot (Scene.camera; read-only, null/finite/SEH guarded)
// ===========================================================================

static int M_FillViewInner(RaceMarkerView* out)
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

	if(!M_Finite3(ltm->right.x, ltm->right.y, ltm->right.z)) return 0;
	if(!M_Finite3(ltm->up.x, ltm->up.y, ltm->up.z)) return 0;
	if(!M_Finite3(ltm->at.x, ltm->at.y, ltm->at.z)) return 0;
	if(!M_Finite3(ltm->pos.x, ltm->pos.y, ltm->pos.z)) return 0;

	vwX = cam->viewWindow.x;
	vwY = cam->viewWindow.y;
	if(!M_FiniteF(vwX) || !M_FiniteF(vwY) || !(vwX > 1e-6f) || !(vwY > 1e-6f))
		return 0;

	nearZ = cam->nearPlane;
	if(!M_FiniteF(nearZ) || !(nearZ > 1e-6f)) nearZ = 0.5f;

	sw = 0.0f; sh = 0.0f;
	if(cam->frameBuffer != NULL){
		sw = (float)cam->frameBuffer->width;
		sh = (float)cam->frameBuffer->height;
	}
	if(!M_FiniteF(sw) || !M_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)){
		if(RsGlobal != NULL){
			sw = (float)RsGlobal->MaximumWidth;
			sh = (float)RsGlobal->MaximumHeight;
		}
	}
	if(!M_FiniteF(sw) || !M_FiniteF(sh) || !(sw >= 1.0f) || !(sh >= 1.0f)) return 0;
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

int RaceMarkers_FillViewFromCamera(RaceMarkerView* out)
{
	int ok = 0;
	if(out == NULL) return 0;
	__try {
		ok = M_FillViewInner(out);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		M_EmitFault("RaceMarkersFaultView", "view");
	}
	if(!ok) memset(out, 0, sizeof(*out));
	return ok;
}

// ===========================================================================
// Projection + bounded geometry emission (pure math, no engine calls)
// ===========================================================================

static int M_ViewValid(const RaceMarkerView* v)
{
	if(v == NULL) return 0;
	if(!M_Finite3(v->right[0], v->right[1], v->right[2])) return 0;
	if(!M_Finite3(v->up[0], v->up[1], v->up[2])) return 0;
	if(!M_Finite3(v->at[0], v->at[1], v->at[2])) return 0;
	if(!M_Finite3(v->pos[0], v->pos[1], v->pos[2])) return 0;
	if(!M_FiniteF(v->viewWinX) || !(v->viewWinX > 1e-6f)) return 0;
	if(!M_FiniteF(v->viewWinY) || !(v->viewWinY > 1e-6f)) return 0;
	if(!M_FiniteF(v->nearZ) || !(v->nearZ > 1e-6f)) return 0;
	if(!M_FiniteF(v->screenW) || !(v->screenW >= 1.0f) || v->screenW > 16384.0f) return 0;
	if(!M_FiniteF(v->screenH) || !(v->screenH >= 1.0f) || v->screenH > 16384.0f) return 0;
	return 1;
}

static int M_Project(const RaceMarkerView* v, float wx, float wy, float wz,
                     float* outSx, float* outSy, float* outDepth, float* outPxPerM)
{
	float dx, dy, dz, vx, vy, vz, ndcX, ndcY, sx, sy, scaleX, scaleY, depth, scale;

	if(!M_Finite3(wx, wy, wz)) return 0;
	dx = wx - v->pos[0];
	dy = wy - v->pos[1];
	dz = wz - v->pos[2];
	vx = dx * v->right[0] + dy * v->right[1] + dz * v->right[2];
	vy = dx * v->up[0] + dy * v->up[1] + dz * v->up[2];
	vz = dx * v->at[0] + dy * v->at[1] + dz * v->at[2];
	if(!M_Finite3(vx, vy, vz)) return 0;

	if(v->parallel){
		ndcX = vx / v->viewWinX;
		ndcY = vy / v->viewWinY;
		depth = 1.0f;
		scaleX = (v->screenW * 0.5f) / v->viewWinX;
		scaleY = (v->screenH * 0.5f) / v->viewWinY;
	} else {
		float denomX, denomY;
		if(!(vz > 1e-4f)) return 0; // behind / on the camera plane
		if(vz > RACE_MARKER_MAX_DIST_M) return 0;
		depth = vz;
		denomX = vz * v->viewWinX;
		denomY = vz * v->viewWinY;
		if(!M_FiniteF(denomX) || !M_FiniteF(denomY) || !(denomX > 1e-6f) || !(denomY > 1e-6f)) return 0;
		ndcX = vx / denomX;
		ndcY = vy / denomY;
		scaleX = (v->screenW * 0.5f) / denomX;
		scaleY = (v->screenH * 0.5f) / denomY;
	}
	if(!M_FiniteF(ndcX) || !M_FiniteF(ndcY)) return 0;
	sx = (ndcX * 0.5f + 0.5f) * v->screenW;
	sy = (0.5f - ndcY * 0.5f) * v->screenH;
	scale = (scaleX < scaleY) ? scaleX : scaleY;
	if(!M_FiniteF(sx) || !M_FiniteF(sy) || !M_FiniteF(scale)) return 0;
	if(outSx) *outSx = sx;
	if(outSy) *outSy = sy;
	if(outDepth) *outDepth = depth;
	if(outPxPerM) *outPxPerM = scale;
	return 1;
}

static unsigned char M_AlphaByte(float a)
{
	if(!M_FiniteF(a) || a <= 0.0f) return 0;
	if(a >= 255.0f) return 255;
	return (unsigned char)(a + 0.5f);
}

static float M_ClampCoord(float v)
{
	if(!M_FiniteF(v)) return 0.0f;
	if(v < -8192.0f) return -8192.0f;
	if(v > 8192.0f) return 8192.0f;
	return v;
}

// Emit one quad (2 triangles, 4 verts, 6 indices) into the static buffers.
// Returns 1 when emitted, 0 when skipped (non-finite or budget exhausted).
static int M_AddQuad(float x0, float y0, float x1, float y1,
                     float x2, float y2, float x3, float y3,
                     unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	int base;
	RwIm2DVertex* v;
	float xs[4], ys[4];
	int i;

	if(!M_Finite3(x0, y0, 1.0f) || !M_Finite3(x1, y1, 1.0f) ||
	   !M_Finite3(x2, y2, 1.0f) || !M_Finite3(x3, y3, 1.0f))
		return 0;
	if(g_markerVCount + 4 > RACE_MARKER_MAX_VERTS) return 0;
	if(g_markerICount + 6 > RACE_MARKER_MAX_INDICES) return 0;
	if(g_markerVCount + 4 > 65535) return 0;

	xs[0] = M_ClampCoord(x0); ys[0] = M_ClampCoord(y0);
	xs[1] = M_ClampCoord(x1); ys[1] = M_ClampCoord(y1);
	xs[2] = M_ClampCoord(x2); ys[2] = M_ClampCoord(y2);
	xs[3] = M_ClampCoord(x3); ys[3] = M_ClampCoord(y3);

	base = g_markerVCount;
	for(i = 0; i < 4; i++){
		v = &g_markerVerts[base + i];
		RwIm2DVertexSetScreenX(v, xs[i]);
		RwIm2DVertexSetScreenY(v, ys[i]);
		RwIm2DVertexSetScreenZ(v, g_markerNearZ);
		RwIm2DVertexSetRecipCameraZ(v, 1.0f);
		RwIm2DVertexSetU(v, 0.0f, 1.0f);
		RwIm2DVertexSetV(v, 0.0f, 1.0f);
		RwIm2DVertexSetIntRGBA(v, (RwUInt32)r, (RwUInt32)g, (RwUInt32)b, (RwUInt32)a);
	}
	g_markerIdx[g_markerICount + 0] = (RwImVertexIndex)(base + 0);
	g_markerIdx[g_markerICount + 1] = (RwImVertexIndex)(base + 1);
	g_markerIdx[g_markerICount + 2] = (RwImVertexIndex)(base + 2);
	g_markerIdx[g_markerICount + 3] = (RwImVertexIndex)(base + 0);
	g_markerIdx[g_markerICount + 4] = (RwImVertexIndex)(base + 2);
	g_markerIdx[g_markerICount + 5] = (RwImVertexIndex)(base + 3);
	g_markerVCount += 4;
	g_markerICount += 6;
	return 1;
}

// Ring band of 16 segments. alternation: 0 = single colour, 1 = alternate
// colour 0/1 per segment (checkered finish ring).
static void M_AddRing(float cx, float cy, float rOuter, float rInner,
                      unsigned char r0, unsigned char g0, unsigned char b0, unsigned char a0,
                      unsigned char r1, unsigned char g1, unsigned char b1, unsigned char a1,
                      int alternating)
{
	int i;
	if(!M_FiniteF(cx) || !M_FiniteF(cy)) return;
	if(!M_FiniteF(rOuter) || !M_FiniteF(rInner)) return;
	if(!(rOuter > 0.0f) || !(rInner > 0.0f)) return;
	if(rInner >= rOuter) rInner = rOuter * 0.5f;

	for(i = 0; i < 16; i++){
		int k = i & 15;
		int n = (i + 1) & 15;
		float ox0 = cx + kDirX[k] * rOuter, oy0 = cy + kDirY[k] * rOuter;
		float ox1 = cx + kDirX[n] * rOuter, oy1 = cy + kDirY[n] * rOuter;
		float ix1 = cx + kDirX[n] * rInner, iy1 = cy + kDirY[n] * rInner;
		float ix0 = cx + kDirX[k] * rInner, iy0 = cy + kDirY[k] * rInner;
		if(alternating && (i & 1)){
			if(!M_AddQuad(ox0, oy0, ox1, oy1, ix1, iy1, ix0, iy0, r1, g1, b1, a1))
				return;
		} else {
			if(!M_AddQuad(ox0, oy0, ox1, oy1, ix1, iy1, ix0, iy0, r0, g0, b0, a0))
				return;
		}
	}
}

// Thick line segment as a quad (used for the arrow chevron strokes).
static void M_AddStroke(float x0, float y0, float x1, float y1, float thick,
                        unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
	float dx, dy, len2, inv, nx, ny;
	if(!M_Finite3(x0, y0, 1.0f) || !M_Finite3(x1, y1, 1.0f)) return;
	if(!M_FiniteF(thick) || !(thick > 0.0f)) return;
	dx = x1 - x0;
	dy = y1 - y0;
	len2 = dx * dx + dy * dy;
	if(!M_FiniteF(len2) || !(len2 > 1e-6f)) return;
	inv = 1.0f / sqrtf(len2);
	if(!M_FiniteF(inv)) return;
	nx = -dy * inv * (thick * 0.5f);
	ny = dx * inv * (thick * 0.5f);
	if(!M_FiniteF(nx) || !M_FiniteF(ny)) return;
	M_AddQuad(x0 + nx, y0 + ny, x1 + nx, y1 + ny,
	          x1 - nx, y1 - ny, x0 - nx, y0 - ny, r, g, b, a);
}

static int M_BuildList(const RaceMarkerView* view, int* outVerts, int* outIdx, int* outKindMask)
{
	int i;
	int drawn = 0;
	int kindMask = 0;
	float timeSec;
	float pulse;

	g_markerVCount = 0;
	g_markerICount = 0;
	g_markerNearZ = 0.0f;
	__try {
		g_markerNearZ = RwIm2DGetNearScreenZ();
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_markerNearZ = 0.0f;
	}
	if(!M_FiniteF(g_markerNearZ)) g_markerNearZ = 0.0f;

	timeSec = g_rm.timeSec;
	if(!M_FiniteF(timeSec) || timeSec < 0.0f) timeSec = 0.0f;
	pulse = 0.5f + 0.5f * sinf(timeSec * 4.0f);
	if(!M_FiniteF(pulse)) pulse = 0.5f;
	if(pulse < 0.0f) pulse = 0.0f;
	if(pulse > 1.0f) pulse = 1.0f;

	for(i = 0; i < g_rm.count && i < RACE_MARKER_MAX_MARKERS; i++){
		const RaceMarkerEntry* m = &g_rm.markers[i];
		int current, kind, beforeV;
		float sx, sy, depth, ppm, rpx, alphaScale, bob, thick;
		unsigned char a;

		if(!M_Finite3(m->x, m->y, m->z)) continue;
		if(!M_FiniteF(m->radius) || !(m->radius > 0.0f)) continue;
		if(!M_Project(view, m->x, m->y, m->z, &sx, &sy, &depth, &ppm)) continue;
		if(!M_FiniteF(ppm) || !(ppm > 0.0f)) continue;

		current = (m->isCurrent != 0);
		rpx = m->radius * ppm;
		if(!M_FiniteF(rpx) || !(rpx > 0.0001f)){
			// degenerate/zero/overflow radius fallback
			rpx = RACE_MARKER_FALLBACK_PX;
		}
		if(rpx < RACE_MARKER_MIN_PX) rpx = RACE_MARKER_MIN_PX;
		if(rpx > RACE_MARKER_MAX_PX) rpx = RACE_MARKER_MAX_PX;
		if(!current){
			rpx *= 0.62f;
			if(rpx < 6.0f) rpx = 6.0f;
		}

		alphaScale = current ? (0.70f + 0.30f * pulse) : 0.45f;
		if(!M_FiniteF(alphaScale) || alphaScale < 0.2f) alphaScale = 0.2f;
		if(alphaScale > 1.0f) alphaScale = 1.0f;
		a = M_AlphaByte(255.0f * alphaScale);

		// Bounded bob (current arrow only, +/-2 px).
		bob = 0.0f;
		if(current && m->kind == RACE_CP_ARROW){
			bob = sinf(timeSec * 3.2f) * 2.0f;
			if(!M_FiniteF(bob)) bob = 0.0f;
		}
		sy += bob;

		if(sx < -380.0f || sx > view->screenW + 380.0f ||
		   sy < -380.0f || sy > view->screenH + 380.0f)
			continue;

		kind = m->kind;
		if(kind < 0 || kind > RACE_CP_KIND_MAX) kind = RACE_CP_RING;
		beforeV = g_markerVCount;

		switch(kind){
		case RACE_CP_RING: {
			float rOuter, rInner;
			thick = rpx * 0.12f;
			if(thick < 2.0f) thick = 2.0f;
			if(thick > 8.0f) thick = 8.0f;
			rOuter = rpx + thick * 0.5f;
			rInner = rpx - thick * 0.5f;
			if(rInner < 1.0f) rInner = 1.0f;
			M_AddRing(sx, sy, rOuter, rInner, 255, 196, 64, a, 0, 0, 0, 0, 0);
		} break;
		case RACE_CP_ARROW: {
			float w = rpx * 1.10f;
			float h = rpx * 0.95f;
			thick = rpx * 0.16f;
			if(thick < 2.0f) thick = 2.0f;
			if(thick > 9.0f) thick = 9.0f;
			M_AddStroke(sx - w, sy - h * 0.5f, sx, sy + h * 0.5f, thick, 96, 214, 255, a);
			M_AddStroke(sx + w, sy - h * 0.5f, sx, sy + h * 0.5f, thick, 96, 214, 255, a);
		} break;
		case RACE_CP_GATE: {
			float halfW = rpx;
			float gh, topY, t;
			if(halfW < 18.0f) halfW = 18.0f;
			if(halfW > RACE_MARKER_GATE_MAX_HALF_PX) halfW = RACE_MARKER_GATE_MAX_HALF_PX;
			gh = halfW * 0.55f;
			if(gh < 20.0f) gh = 20.0f;
			if(gh > 140.0f) gh = 140.0f;
			t = halfW * 0.06f;
			if(t < 2.5f) t = 2.5f;
			if(t > 8.0f) t = 8.0f;
			topY = sy - gh;
			M_AddQuad(sx - halfW, topY, sx - halfW + t, topY,
			          sx - halfW + t, sy, sx - halfW, sy, 140, 210, 255, a);
			M_AddQuad(sx + halfW - t, topY, sx + halfW, topY,
			          sx + halfW, sy, sx + halfW - t, sy, 140, 210, 255, a);
			M_AddQuad(sx - halfW, topY, sx + halfW, topY,
			          sx + halfW, topY + t, sx - halfW, topY + t, 140, 210, 255, a);
		} break;
		case RACE_CP_FINISH: {
			float rOuter, rInner;
			thick = rpx * 0.18f;
			if(thick < 2.5f) thick = 2.5f;
			if(thick > 10.0f) thick = 10.0f;
			rOuter = rpx + thick * 0.5f;
			rInner = rpx - thick * 0.5f;
			if(rInner < 1.0f) rInner = 1.0f;
			M_AddRing(sx, sy, rOuter, rInner,
			          255, 255, 255, a, 24, 24, 24, a, 1);
		} break;
		default:
			break;
		}

		if(g_markerVCount > beforeV){
			drawn++;
			kindMask |= (1 << kind);
		}
	}

	if(outVerts) *outVerts = g_markerVCount;
	if(outIdx) *outIdx = g_markerICount;
	if(outKindMask) *outKindMask = kindMask;
	return drawn;
}

// ===========================================================================
// Draw: existing in-tree 3-layer state guard + Im2D choke-point
// ===========================================================================

static int M_DrawVertices(int nVerts, int nIdx)
{
	DWORD rawGeom[RAW_GEOM_STATE_COUNT];
	int rawSaved = 0;
	int imStored = 0;
	int cullSaved = 0;
	int drawn = 0;
	int faulted = 0;
	RwUInt32 cullMode = rwCULLMODECULLNONE;

	if(nVerts <= 0 || nIdx <= 0) return 0;
	if(nVerts > RACE_MARKER_MAX_VERTS || nIdx > RACE_MARKER_MAX_INDICES) return 0;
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
			                         g_markerVerts, nVerts,
			                         g_markerIdx, nIdx, "race_markers") ? 1 : 0;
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
		M_EmitFault("RaceMarkersFaultDraw", "draw");
		return 0;
	}
	return drawn;
}

static void M_LogRenderChange(int count, int kindMask)
{
	RaceMarkersState* st = &g_rm;
	if(count <= 0) return;
	if(st->renderReceipts > 0 &&
	   count == st->lastRenderCount &&
	   kindMask == st->lastRenderKindMask)
		return;
	if(st->renderReceipts >= RACE_MARKER_RENDER_RECEIPTS_MAX) return;
	st->lastRenderCount = count;
	st->lastRenderKindMask = kindMask;
	st->renderReceipts++;
	M_Log("[Race] markers render count=%d kind=%s", count, M_KindSummary(kindMask));
}

int RaceMarkers_Render(const RaceMarkerView* view)
{
	RaceMarkersState* st = &g_rm;
	int skip = RACE_MARKER_SKIP_NONE;
	int nVerts = 0, nIdx = 0, kindMask = 0, nMarkers = 0, drawn;

	if(!M_ConfigGate(&skip)){
		M_EmitSkip(skip);
		return 0;
	}
	if(st->prepared == 0 || st->count <= 0) return 0;
	if(d3d9device == NULL){
		M_EmitSkip(RACE_MARKER_SKIP_NO_DEVICE);
		return 0;
	}
	if(view == NULL){
		M_EmitSkip(RACE_MARKER_SKIP_NO_VIEW);
		return 0;
	}
	if(!M_ViewValid(view)){
		M_EmitSkip(RACE_MARKER_SKIP_BAD_VIEW);
		return 0;
	}
	if(!RaceCheckpoints_IsActive() || RaceCheckpoints_IsFinished() ||
	   RaceCheckpoints_IsAborted()){
		// Stale snapshot between Prepare and Render: drop it quietly.
		M_ClearPrepared();
		return 0;
	}

	__try {
		nMarkers = M_BuildList(view, &nVerts, &nIdx, &kindMask);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		st->faultCount++;
		if(st->faultCount < 0) st->faultCount = 0;
		M_EmitFault("RaceMarkersFaultBuild", "build");
		return 0;
	}
	if(nMarkers <= 0 || nVerts <= 0 || nIdx <= 0) return 0;

	drawn = M_DrawVertices(nVerts, nIdx);
	if(!drawn) return 0;

	st->renderCount = nMarkers;
	if(st->renderFrames < 1000000000) st->renderFrames++;
	M_LogRenderChange(nMarkers, kindMask);
	return nMarkers;
}

int RaceMarkers_RenderScene(void)
{
	RaceMarkerView view;
	int skip = RACE_MARKER_SKIP_NONE;
	if(!M_ConfigGate(&skip)){
		M_EmitSkip(skip);
		return 0;
	}
	memset(&view, 0, sizeof(view));
	if(!RaceMarkers_FillViewFromCamera(&view)){
		M_EmitSkip(RACE_MARKER_SKIP_NO_CAMERA);
		return 0;
	}
	return RaceMarkers_Render(&view);
}

// ===========================================================================
// Queries
// ===========================================================================

const RaceMarkersState* RaceMarkers_GetState(void)
{
	return &g_rm;
}

int RaceMarkers_IsPrepared(void)
{
	return g_rm.prepared ? 1 : 0;
}

int RaceMarkers_GetVersion(void)
{
	return RACE_MARKERS_API_VERSION;
}

// R07 link anchor removed by R10: RaceMarkers_Prepare and
// RaceMarkers_RenderScene are now referenced from the verified per-frame /
// RenderEffects call sites in src/core/main_scene.cpp, so /OPT:REF retains
// this TU and its bounded receipt templates.
