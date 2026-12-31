// pipeline_transform.cpp - RW/D3D9 transform globals, D3DX thunks and
// the composed WVP path (view/proj transpose cache + driver-desync guard).
// Split from pipelinecommon.cpp (pure move); declarations in skygfx.h.
#include "pipeline_transform.h"
#include "diagnostics.h"
#include <DirectXMath.h>
#include <intrin.h>	// _ReturnAddress

typedef D3DMATRIX D3DXMATRIX;

D3DMATRIX &_RwD3D9D3D9ViewTransform = *(D3DMATRIX*)0xC9BC80;
D3DMATRIX &_RwD3D9D3D9ProjTransform = *(D3DMATRIX*)0x8E2458;
D3DMATRIX &D3D9ViewProjTransform = *(D3DMATRIX*)0xC94C30;
D3DMATRIX &D3D9Transform = *(D3DMATRIX*)0x8D7390;
D3DMATRIX *&_RwD3D9ActiveViewProjTransform = *(D3DMATRIX**)0xC97C64;
RwMatrix *&D3D9ActiveTransform = *(RwMatrix**)0xC94C70;
D3DMATRIX D3D9WorldViewTransform;	/* not in RW */

// Verified in gta_sa.exe: each 0x76xxxx address is a live `jmp [IAT]` thunk
// to the statically imported D3DX math (0x7672E1->[0x8D749C],
// 0x7676C7->[0x8D74A0], 0x7675EE->[0x8D7524]); not RW wrappers.
WRAPPER D3DXMATRIX *__stdcall D3DXMatrixMultiply(D3DXMATRIX*, const D3DXMATRIX*, const D3DXMATRIX*) { EAXJMP(0x7672E1); }
WRAPPER D3DXMATRIX *__stdcall D3DXMatrixMultiplyTranspose(D3DXMATRIX*, const D3DXMATRIX*, const D3DXMATRIX*) { EAXJMP(0x7676C7); }
WRAPPER D3DXMATRIX *__stdcall D3DXMatrixTranspose(D3DXMATRIX*, const D3DXMATRIX*) { EAXJMP(0x7675EE); }

// REMOVED (address audit): this slot used to declare
//   D3DXCompileShaderFromFileA(...) { EAXJMP(0x7FAC60); }
// but 0x7FAC60 is RwD3D9CreateVertexShader (2 args, implemented in
// src/rw/gta.cpp; verified in gta_sa.exe: reads d3d9device and calls
// IDirect3DDevice9::CreateVertexShader via vtable+0x16C). The 9-arg
// D3DX compile wrapper was dead/unreferenced (its only caller,
// makeVSfromFile, was already removed in pipeline_shaders.cpp), so it is
// dropped rather than kept as a mismatched pointer. If shader-from-file
// compilation is ever needed again, bind it to the d3dx9 import, not here.

/* Fixed RW function */
void
_rwD3D9VSGetComposedTransformMatrix(void *transformMatrix)
{
	/* Probably not that useful anymore */
	if(!transformMatrix)
		return;
	if(_RwD3D9ActiveViewProjTransform == NULL){
		D3DXMatrixMultiply(&D3D9ViewProjTransform, &_RwD3D9D3D9ViewTransform, &_RwD3D9D3D9ProjTransform);
		_RwD3D9ActiveViewProjTransform = &D3D9ViewProjTransform;
	}

	if(D3D9ActiveTransform != NULL){
		/* W * (V * P) is bad. we want (W * V) * P */
		//D3DXMatrixMultiplyTranspose((D3DMATRIX*)transformMatrix, &D3D9Transform, _RwD3D9ActiveViewProjTransform);
		D3DXMatrixMultiply(&D3D9WorldViewTransform, &D3D9Transform, &_RwD3D9D3D9ViewTransform);
		D3DXMatrixMultiplyTranspose((D3DMATRIX*)transformMatrix, &D3D9WorldViewTransform, &_RwD3D9D3D9ProjTransform);
	}else
		D3DXMatrixTranspose((D3DMATRIX*)transformMatrix, _RwD3D9ActiveViewProjTransform);
}

void
RwToD3DMatrix(void *d3d, RwMatrix *rw)
{
	if(!d3d) return;
	if(!rw){ memset(d3d, 0, 64); return; }
	D3DMATRIX *m = (D3DMATRIX*)d3d;
	m->m[0][0] = rw->right.x;
	m->m[0][1] = rw->up.x;
	m->m[0][2] = rw->at.x;
	m->m[0][3] = rw->pos.x;
	m->m[1][0] = rw->right.y;
	m->m[1][1] = rw->up.y;
	m->m[1][2] = rw->at.y;
	m->m[1][3] = rw->pos.y;
	m->m[2][0] = rw->right.z;
	m->m[2][1] = rw->up.z;
	m->m[2][2] = rw->at.z;
	m->m[2][3] = rw->pos.z;
	m->m[3][0] = 0.0f;
	m->m[3][1] = 0.0f;
	m->m[3][2] = 0.0f;
	m->m[3][3] = 1.0f;
}


void
MakeProjectionMatrix(void *d3d, RwCamera *cam, float nbias, float fbias)
{
	if(!d3d || !cam) return;
	float f = cam->farPlane + fbias;
	float n = cam->nearPlane + nbias;
	// Degenerate depth range (near == far, or NaN) would divide by zero and
	// bake a NaN/Inf projection (black/exploded geometry). Keep the valid path
	// bit-identical (same f-n in the same order); only replace a bad range.
	float range = f - n;
	if(!(range > 1e-6f)){
		n = 0.1f;
		f = 100.0f;
		range = f - n;
	}
	// View-window reciprocal: non-finite or zero (degenerate viewWindow)
	// would bake a NaN/collapsed x/y scale; fall back to 1.0 for that axis
	// only (the valid path stays bit-identical).
	float rwx = cam->recipViewWindow.x;
	float rwy = cam->recipViewWindow.y;
	if(!(rwx <= 1e30f && rwx >= -1e30f) || rwx == 0.0f) rwx = 1.0f;
	if(!(rwy <= 1e30f && rwy >= -1e30f) || rwy == 0.0f) rwy = 1.0f;
	D3DMATRIX *m = (D3DMATRIX*)d3d;
	m->m[0][0] = rwx;
	m->m[0][1] = 0.0f;
	m->m[0][2] = 0.0f;
	m->m[0][3] = 0.0f;
	m->m[1][0] = 0.0f;
	m->m[1][1] = rwy;
	m->m[1][2] = 0.0f;
	m->m[1][3] = 0.0f;
	m->m[2][0] = 0.0f;
	m->m[2][1] = 0.0f;
	m->m[2][2] = f/range;
	m->m[2][3] = -n*m->m[2][2];
	m->m[3][0] = 0.0f;
	m->m[3][1] = 0.0f;
	m->m[3][2] = 1.0f;
	m->m[3][3] = 0.0f;
}

enum {
	LOC_combined = 0,
	LOC_world = 1,
};
// File-local: no other TU references transpose (checked across src/ and
// skygfx.h), so it lives only in this translation unit.
static void
transpose(void *dst, void *src)
{
	float (*m1)[4] = (float(*)[4])dst;
	float (*m2)[4] = (float(*)[4])src;
	m1[0][0] = m2[0][0];
	m1[0][1] = m2[1][0];
	m1[0][2] = m2[2][0];
	m1[0][3] = m2[3][0];
	m1[1][0] = m2[0][1];
	m1[1][1] = m2[1][1];
	m1[1][2] = m2[2][1];
	m1[1][3] = m2[3][1];
	m1[2][0] = m2[0][2];
	m1[2][1] = m2[1][2];
	m1[2][2] = m2[2][2];
	m1[2][3] = m2[3][2];
	m1[3][0] = m2[0][3];
	m1[3][1] = m2[1][3];
	m1[3][2] = m2[2][3];
	m1[3][3] = m2[3][3];
}

// ---- [PipeXf] transform sanity helpers -----------------------------------
// Ordered comparisons are false for NaN, so `v <= 1e30f && v >= -1e30f` doubles
// as the NaN/Inf guard (same idiom as treeWind.cpp) without a CRT call.
static bool
pipeXfFinite(const float *m, int n)
{
	for(int i = 0; i < n; ++i)
		if(!(m[i] <= 1e30f && m[i] >= -1e30f)) return false;
	return true;
}

static float
pipeXfMaxAbs(const float *m, int n)
{
	float mx = 0.0f;
	for(int i = 0; i < n; ++i){
		float a = fabsf(m[i]);
		if(a > mx) mx = a;
	}
	return mx;
}

// Degenerate-matrix fallback: identity (same fallback the leeds pitch-kill
// path already used on a failed RwMatrixInvert).
static void
pipeXfSetIdentity(float *m)
{
	memset(m, 0, 64);
	m[0] = 1.0f; m[5] = 1.0f; m[10] = 1.0f; m[15] = 1.0f;
}

// ---- Log-flood residual pass: bounded change-only receipt gate ------------
// The transform receipts below ([WVP] ortho/desync/atomic sample, [WVPCache])
// used to repeat every dbglog_throttle window even when nothing about the
// reported condition had changed (a constant "driver wider - kept" printed
// every window for a whole run). This gate is LOGGING ONLY:
//   * first PIPE_XF_LOG_FIRST receipts of a gate always print (unchanged
//     line format and fields), so startup/cutscene states are captured;
//   * after that a receipt prints only when the caller's POD signature
//     (memcmp, bitwise) changed or PIPE_XF_HEARTBEAT_MS elapsed;
//   * callers keep calling dbglog_throttle() first, so diagLevel still
//     silences the receipt and the throttle cadence is unchanged.
// All state is zero-initialised POD statics (render thread only; no heap,
// no dynamic initialisation, no pointers dereferenced after the call).
enum {
	PIPE_XF_LOG_FIRST = 4,
	PIPE_XF_HEARTBEAT_MS = 60000,
	PIPE_XF_SIG_MAX = 64
};
struct PipeXfLogGate {
	bool valid;
	unsigned int calls;
	double lastMs;
	unsigned char sig[PIPE_XF_SIG_MAX];
};
static bool
pipeXfLogWant(PipeXfLogGate &g, const void *sig, size_t len)
{
	if(!sig || len > PIPE_XF_SIG_MAX) return false;	// caller build bug: stay silent
	g.calls++;
	const double now = perfNow();
	const bool same = g.valid && memcmp(g.sig, sig, len) == 0;
	bool want = (g.calls <= (unsigned int)PIPE_XF_LOG_FIRST) || !same ||
		(now - g.lastMs) >= (double)PIPE_XF_HEARTBEAT_MS;
	if(want){
		memcpy(g.sig, sig, len);
		g.valid = true;
		g.lastMs = now;
	}
	return want;
}

// Determinant and max-abs entry of the upper-left 3x3 linear block. The block
// is the same 9 slots in either memory convention (transpose keeps det).
static float
pipeXfDet3(const float *m, float *outScale)
{
	static const int idx[9] = { 0, 1, 2, 4, 5, 6, 8, 9, 10 };
	float mx = 0.0f;
	for(int k = 0; k < 9; ++k){
		float a = fabsf(m[idx[k]]);
		if(a > mx) mx = a;
	}
	if(outScale) *outScale = mx;
	float a = m[0], b = m[1], c = m[2];
	float d = m[4], e = m[5], f = m[6];
	float g = m[8], h = m[9], i = m[10];
	return a*(e*i - f*h) - b*(d*i - f*g) + c*(d*h - e*g);
}

// True when the linear block is degenerate (zero determinant relative to its
// own scale) or has no usable scale. Also reports det/scale to the caller.
static bool
pipeXfSingular(const float *m, float *outDet, float *outScale)
{
	float sc = 0.0f;
	float det = pipeXfDet3(m, &sc);
	if(outDet) *outDet = det;
	if(outScale) *outScale = sc;
	if(!(sc > 1e-7f)) return true;          // zero collapse (or NaN)
	float s3 = sc * sc * sc;
	if(!(s3 <= 1e30f)) return false;        // overflow; finite/max checks cover it
	return !(fabsf(det) > 1e-6f * s3);       // ordered test rejects NaN det
}

static DirectX::XMMATRIX pipeWorldMat, pipeViewMat, pipeProjMat;

// View/proj transpose cache. The RW driver view/proj globals change per
// camera, not per mesh, so transposing them for every atomic is redundant.
// The source matrices are compared bitwise (conservative: any change, even
// 0.0 -> -0.0 or a NaN payload, re-transposes) and the previous transposed
// result is reused otherwise. Output stays bit-identical because a cache hit
// only happens when the source bits are unchanged.
static D3DMATRIX s_viewSrcCache, s_projSrcCache;
static bool s_viewCacheValid = false, s_projCacheValid = false;
static unsigned int s_tcacheHits = 0, s_tcacheMisses = 0;

static bool
sameMatrixBits(const D3DMATRIX &a, const D3DMATRIX &b)
{
	return memcmp(&a, &b, sizeof(D3DMATRIX)) == 0;
}

// Driver-projection desync guard.
// _RwD3D9D3D9ProjTransform (0x8E2458) is a driver global rewritten by every
// RwCameraBeginUpdate. A camera swap that is never re-begun (sphere env
// capture, IBL, SMAA, mirror) can leave another camera's projection live for
// the main-scene draws, which then compose every PBR WVP with it (geometry
// collapses to flat sheets at the wrong depth). The live camera is the
// authority; the driver copy is trusted only while it agrees with it.
//
// Only the depth terms are compared/repaired for a perspective driver:
// A = m[2][2] = f/(f-n) and B32 = m[3][2] = -n*A (verified against the driver
// in the [WVP] log across f = 60 / 1600 / 1800). The x/y scale is deliberately
// left alone there - the driver legitimately folds aspect/raster adjustments
// into it. When the values agree (within float round-off) the matrix is not
// touched at all, so the composed output stays bit-identical.
//
// A parallel/ortho driver (2D pass, cutscene letterbox) uses the same slots
// with a different encoding, handled below: A = 1/(zf-zn),
// B32 = -zn*A, B23 = m[2][3] = 0 and m[3][3] = 1. An ortho driver is never
// consistent with a perspective camera (the w encoding differs), so it is
// always repaired - including its x/y scale, which for an ortho matrix is in
// 2D units, not a perspective aspect fold.
static void
pipeSyncDriverProjection(D3DMATRIX &proj)
{
	// [CamInfo] cutscene receipt (throttled, 2 s nominal). During a cutscene
	// the game drives the scene camera from CCutsceneMgr / TheCamera.m_aCams,
	// so its zn/zf change per shot (observed 0.1/60 interior, 0.1/1086 and
	// 0.1/1221.7 exterior) while the 2D/sprite pass begins its own parallel
	// camera on top of it. One line per tick records BOTH cameras and the RAW
	// driver, so a misclassification can be told from a legitimate 2D span
	// without a debugger: pointers, projection types, zn/zf, aspect
	// (viewWindow.x/viewWindow.y), the x/y scale (recipViewWindow - the value
	// the ortho repair question hinges on) and sceneCam equality.
	if(CCutsceneMgr__ms_running && dbglog_throttle("caminfo")){
		RwCamera *sceneCam = Scene.camera;
		RwCamera *curCam = (RwCamera*)RWSRCGLOBAL(curCamera);
		float A = proj.m[2][2], B32 = proj.m[3][2];
		float B23 = proj.m[2][3], B33 = proj.m[3][3];
		bool dOrtho = (A > 1e-6f) && (A < 1.0f) && (fabsf(B23) <= 1e-6f);
		float dNear = -1.0f, dFar = -1.0f;
		if(dOrtho){
			dNear = -B32 / A;
			dFar = dNear + 1.0f / A;
		}else if(A > 1e-6f && fabsf(A - 1.0f) > 1e-6f){
			dNear = -B32 / A;
			dFar = dNear / (1.0f - 1.0f / A);
		}
		dbglog("[CamInfo] scene=%p cur=%p same=%d | scene(type=%d n=%.4f f=%.4f asp=%.4f vw=(%.2f,%.2f) rvw=(%.5f,%.5f)) | cur(type=%d n=%.4f f=%.4f asp=%.4f vw=(%.2f,%.2f)) | driver(A=%.6f B32=%.6f B23=%.4f B33=%.4f enc=%s zn=%.4f zf=%.4f)",
			(void*)sceneCam, (void*)curCam, (int)(sceneCam == curCam),
			sceneCam ? (int)sceneCam->projectionType : -1,
			sceneCam ? sceneCam->nearPlane : -1.0f,
			sceneCam ? sceneCam->farPlane : -1.0f,
			(sceneCam && sceneCam->viewWindow.y > 1e-6f) ? sceneCam->viewWindow.x / sceneCam->viewWindow.y : -1.0f,
			sceneCam ? sceneCam->viewWindow.x : -1.0f,
			sceneCam ? sceneCam->viewWindow.y : -1.0f,
			sceneCam ? sceneCam->recipViewWindow.x : -1.0f,
			sceneCam ? sceneCam->recipViewWindow.y : -1.0f,
			curCam ? (int)curCam->projectionType : -1,
			curCam ? curCam->nearPlane : -1.0f,
			curCam ? curCam->farPlane : -1.0f,
			(curCam && curCam->viewWindow.y > 1e-6f) ? curCam->viewWindow.x / curCam->viewWindow.y : -1.0f,
			curCam ? curCam->viewWindow.x : -1.0f,
			curCam ? curCam->viewWindow.y : -1.0f,
			A, B32, B23, B33, dOrtho ? "ortho" : "persp", dNear, dFar);
	}

	RwCamera *cam = Scene.camera;
	if(!cam || cam->projectionType != rwPERSPECTIVE) return;
	float n = cam->nearPlane, f = cam->farPlane;
	if(!(n > 0.0f) || !(f > n)) return;

	float expA = f / (f - n);
	float expB = -n * expA;
	float A = proj.m[2][2];
	float B = proj.m[3][2];
	float B23 = proj.m[2][3];

	// Parallel/ortho driver. Same depth slots, parallel encoding:
	//   A   = m[2][2] = 1/(zf-zn)
	//   B32 = m[3][2] = -zn*A          (z' = A*z + B32*w)
	//   B23 = m[2][3] = 0, m[3][3] = 1 (w' = w, no z in w)
	// => zn = -B32/A, zf = zn + 1/A.
	// A perspective driver always has B23 = 1 and A = f/(f-n) > 1 for any
	// n < f, so B23 == 0 with 0 < A < 1 cannot be a perspective matrix
	// (it also excludes the identity, where 1/A = 1 is not a far plane).
	bool orthoDriver = (A > 1e-6f) && (A < 1.0f) && (fabsf(B23) <= 1e-6f);
	if(orthoDriver){
		float drvNear = -B / A;
		float drvFar = drvNear + 1.0f / A;
		// A zn/zf match with the camera is NOT agreement: an ortho driver can
		// never be the projection of a perspective camera, because the w
		// encoding differs by construction (ortho: B23 = 0, B33 = 1;
		// perspective: B23 = 1, B33 = 0). The old tolerance test returned
		// here on a zn/zf match, so a 2D pass camera that happened to cover
		// the scene camera's depth range was accepted as "in sync" and a 3D
		// draw kept the 2D projection. Kept only for the receipt below.
		float tolN = 1e-4f * (n > 1.0f ? n : 1.0f);
		float tolF = 1e-4f * (f > 1.0f ? f : 1.0f);
		bool rangeMatched = fabsf(drvNear - n) <= tolN && fabsf(drvFar - f) <= tolF;

		// The live camera is the authority for a parallel driver too: keeping
		// it silently clips every fragment past its own zf (observed 2D pass:
		// zn ~ 0.003, zf ~ 6.33 against the main camera's f = 1090.97).
		// Unlike the perspective case below, the w row is part of the repair:
		// an ortho driver carries w = 1 (B23 = 0, m[3][3] = 1), so rewriting
		// only A/B32 would leave the perspective divide broken (z/w would run
		// past 1 at z > 1 m and clip the whole scene).
		// The x/y scale is repaired too. The "driver folds aspect into x/y"
		// rule above holds only for a PERSPECTIVE driver: an ortho x/y is the
		// 2D camera's units (pixels/ortho world), never a perspective scale,
		// so a z/w-only repair produced a hybrid matrix (perspective depth,
		// 2D x/y). The live camera's recipViewWindow is the perspective scale
		// MakeProjectionMatrix uses for every other draw.
		if(dbglog_throttle("wvp_proj_ortho")){
			// Bounded change-only receipt: same fields/format; first 4 per
			// process, then only when the repaired tuple changes or on the
			// 60 s heartbeat (ortho driver repeats every window in a 2D pass).
			struct OrthoSig {
				float drvNear, drvFar, A, B, B23, B33, m00, m11;
				float n, f, expA, expB, camM00, camM11;
				int rangeMatched;
			} sig;
			memset(&sig, 0, sizeof(sig));
			sig.drvNear = drvNear; sig.drvFar = drvFar;
			sig.A = A; sig.B = B; sig.B23 = B23; sig.B33 = proj.m[3][3];
			sig.m00 = proj.m[0][0]; sig.m11 = proj.m[1][1];
			sig.n = n; sig.f = f; sig.expA = expA; sig.expB = expB;
			sig.camM00 = cam->recipViewWindow.x;
			sig.camM11 = cam->recipViewWindow.y;
			sig.rangeMatched = rangeMatched ? 1 : 0;
			static PipeXfLogGate s_orthoGate;
			if(pipeXfLogWant(s_orthoGate, &sig, sizeof(sig)))
				dbglog("[WVP] ortho projection repaired (zn/zf rangeMatched=%d - not an encoding match): driver(zn=%.4f zf=%.4f A=%.6f B32=%.6f B23=%.4f B33=%.4f m00=%.5f m11=%.5f) -> camera(n=%.3f f=%.3f A=%.6f B32=%.6f m00=%.5f m11=%.5f)",
					(int)rangeMatched, drvNear, drvFar, A, B, B23, proj.m[3][3],
					proj.m[0][0], proj.m[1][1], n, f, expA, expB,
					cam->recipViewWindow.x, cam->recipViewWindow.y);
		}
		proj.m[0][0] = cam->recipViewWindow.x;
		proj.m[1][1] = cam->recipViewWindow.y;
		proj.m[2][2] = expA;
		proj.m[3][2] = expB;
		proj.m[2][3] = 1.0f;
		proj.m[3][3] = 0.0f;
		return;
	}

	float tolA = 1e-4f * (expA > 1.0f ? expA : 1.0f);
	float tolB = 1e-4f * (expB < -1.0f ? -expB : 1.0f);
	if(fabsf(A - expA) <= tolA && fabsf(B - expB) <= tolB)
		return;

	// Only the dangerous direction is repaired: a driver far plane SHORTER
	// than the live camera's (the stale 60 m capture window) collapses the
	// scene. A driver far plane LONGER than the camera's only costs depth
	// precision and may be a deliberate wider pass, so it is logged and kept.
	float drvFar = (A > 1e-6f && fabsf(A - 1.0f) > 1e-6f) ? (-B/A)/(1.0f - 1.0f/A) : 0.0f;
	bool staleCapture = (drvFar > 0.0f) && (drvFar < f * 0.999f);
	if(dbglog_throttle("wvp_proj_desync")){
		// Bounded change-only receipt: the common case ("driver wider -
		// kept") is a stable state that used to print every throttle window.
		// Same fields/format; first 4 per process, then only on a tuple change
		// or the 60 s heartbeat.
		struct DesyncSig {
			float A, B, B23, drvFar, n, f, expA, expB;
			const void *cam;
			const void *curCam;
			int spheremap;
			int staleCapture;
		} sig;
		memset(&sig, 0, sizeof(sig));
		sig.A = A; sig.B = B; sig.B23 = proj.m[2][3]; sig.drvFar = drvFar;
		sig.n = n; sig.f = f; sig.expA = expA; sig.expB = expB;
		sig.cam = (const void*)cam;
		sig.curCam = (const void*)RWSRCGLOBAL(curCamera);
		sig.spheremap = (int)gRenderingSpheremap;
		sig.staleCapture = staleCapture ? 1 : 0;
		static PipeXfLogGate s_desyncGate;
		if(pipeXfLogWant(s_desyncGate, &sig, sizeof(sig)))
			dbglog("[WVP] driver projection desync%s: driver(A=%.6f B32=%.6f B23=%.4f -> far=%.2f) camera(n=%.3f f=%.3f A=%.6f B32=%.6f) cam=%p curCam=%p spheremap=%d",
				staleCapture ? " (stale near window - repaired)" : " (driver wider - kept)",
				A, B, proj.m[2][3], drvFar, n, f, expA, expB,
				(void*)cam, (void*)RWSRCGLOBAL(curCamera), (int)gRenderingSpheremap);
	}
	if(!staleCapture) return;
	proj.m[2][2] = expA;
	proj.m[3][2] = expB;
}

// Resolve a code address to "module+0xRVA" for the [CamSwap] receipt. The
// module comes from the address itself (GetModuleHandleEx FROM_ADDRESS), so a
// caller in the game exe reads gta_sa.exe+0x... and one of our hooks reads
// skygfx.asi+0x... . Truncation-safe: _snprintf may leave the buffer
// unterminated, so the last byte is forced to NUL.
static void
formatModuleRva(const void *addr, char *out, size_t outLen)
{
	if(!out || outLen == 0) return;
	out[0] = 0;
	HMODULE mod = NULL;
	if(addr && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
			GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)addr, &mod) && mod){
		char full[MAX_PATH] = "";
		if(GetModuleFileNameA(mod, full, sizeof(full))){
			const char *name = full;
			for(const char *p = full; *p; ++p)
				if(*p == '\\' || *p == '/') name = p + 1;
			_snprintf(out, outLen, "%s+0x%X", name,
				(unsigned)((uintptr_t)addr - (uintptr_t)mod));
		}else{
			_snprintf(out, outLen, "?+0x%X", (unsigned)((uintptr_t)addr - (uintptr_t)mod));
		}
	}else{
		_snprintf(out, outLen, "%p", addr);
	}
	out[outLen - 1] = 0;
}

// ===========================================================================
// CamSwapLogGate — bounded change-only gate for the [CamSwap] receipt below
// (LOGGING ONLY; the transition detector itself still runs every swap).
// ---------------------------------------------------------------------------
// The receipt was deliberately "one unthrottled line per curCamera
// TRANSITION", but the spheremap/reflection pass swaps the camera back and
// forth every frame, so the 00:09 run logged 14,247 [CamSwap] lines in 285 s
// (two sites x ~25 Hz each, mostly `sceneCam <-> spheremap` pairs repeating
// identically). Same contract as vehReceiptGate in vehiclePipe.cpp, kept
// local because that struct is another TU's file-scope type: first 8 process
// receipts, then a tuple change (caller site, both camera pointers, n/f/type,
// sceneCam) only after >=5 s, else a 60 s heartbeat. POD, constant
// initializer, no pointers held, GetTickCount wrap-safe — no dynamic init or
// guard, per the /Zc:threadSafeInit- rule in skygfx.h.
// ===========================================================================
struct CamSwapLogGate {
	enum { FIRST = 8, MIN_GAP_MS = 5000, SUM_GAP_MS = 60000 };
	unsigned int logged;	// receipts emitted so far (process lifetime)
	DWORD last;		// GetTickCount of the last emitted receipt

	// true = emit this receipt now (caller refreshes its tuple after)
	bool armed(bool changed){
		const DWORD now = GetTickCount();
		if(logged < (unsigned int)FIRST){
			logged++;
			last = now;
			return true;
		}
		const DWORD gap = now - last;	// unsigned: wrap-safe
		if(gap >= (DWORD)SUM_GAP_MS || (changed && gap >= (DWORD)MIN_GAP_MS)){
			logged++;
			last = now;
			return true;
		}
		return false;
	}
};

void
pipeGetComposedTransformMatrix(RpAtomic *atomic, float *out)
{
	if(!out) return;
	if(!atomic){ memset(out, 0, 64); return; }
	RwFrame *frame = RpAtomicGetFrame(atomic);
	if(!frame){ memset(out, 0, 64); return; }
	RwMatrix *world = RwFrameGetLTM(frame);
	if(!world){ memset(out, 0, 64); return; }

	RwToD3DMatrix(&pipeWorldMat, world);
	// Corrupt game transform (NaN/Inf LTM): an identity world keeps the draw
	// finite instead of propagating NaN through the whole WVP (black/missing
	// geometry); receipt fires once.
	if(!pipeXfFinite((const float *)&pipeWorldMat, 16)){
		pipeXfSetIdentity((float *)&pipeWorldMat);
		if(dbglog_first("pipexf_world_bad"))
			dbglog("[PipeXf] world LTM non-finite -> identity (atomic=%p frame=%p)", (void*)atomic, (void*)frame);
	}

	// Camera-swap receipt: bounded change-only line per curCamera TRANSITION.
	// The [WVP] lines are throttled, so the switch that leaked a foreign
	// camera (capture/2D pass that never re-begins the main camera) can fall
	// between two receipts and be invisible. n/f/type identify the camera;
	// sceneCam says whether it is the authority or a leftover. from= is the
	// return address into this function's caller at the first draw after the
	// swap, resolved to module+0xRVA: it names the pass that observed the new
	// camera (gta_sa.exe+0x... for an exe pass, skygfx.asi+0x... for one of
	// our hooks), which is the closest static handle on the setter we have.
	// Gated by CamSwapLogGate (first 8, tuple change after >=5 s, 60 s
	// heartbeat): the spheremap pass's per-frame push/pop repeated the same
	// two tuples ~50x/s (14,247 lines/285 s in the 00:09 run). s_lastCurCam
	// still advances on EVERY transition — it is the transition detector —
	// only the PRINT is gated, and formatModuleRva (two module queries) runs
	// only when a line is actually emitted. The stored tuple values are
	// compare/print tokens: never dereferenced after this branch (curCamNow
	// below is the live camera).
	{
		static RwCamera *s_lastCurCam = NULL;
		RwCamera *curCamNow = (RwCamera*)RWSRCGLOBAL(curCamera);
		if(curCamNow != s_lastCurCam){
			RwCamera *prevCam = s_lastCurCam;
			const void *fromAddr = _ReturnAddress();
			const float nNow = curCamNow ? curCamNow->nearPlane : -1.0f;
			const float fNow = curCamNow ? curCamNow->farPlane : -1.0f;
			const int tyNow = curCamNow ? (int)curCamNow->projectionType : -1;
			void *sceneNow = (void*)Scene.camera;
			static CamSwapLogGate s_camGate = { 0, 0 };
			static const void *s_logFrom = NULL, *s_logTo = NULL;
			static const void *s_logPrev = NULL, *s_logScene = NULL;
			static float s_logN = 0.0f, s_logF = 0.0f;
			static int s_logTy = 0;
			const bool camChanged = (fromAddr != s_logFrom || curCamNow != s_logTo
				|| prevCam != s_logPrev || sceneNow != s_logScene
				|| nNow != s_logN || fNow != s_logF || tyNow != s_logTy);
			s_lastCurCam = curCamNow;
			if(s_camGate.armed(camChanged)){
				s_logFrom = fromAddr;
				s_logTo = curCamNow;
				s_logPrev = prevCam;
				s_logScene = sceneNow;
				s_logN = nNow;
				s_logF = fNow;
				s_logTy = tyNow;
				char from[128];
				formatModuleRva(fromAddr, from, sizeof(from));
				dbglog("[CamSwap] %p -> %p (n=%.4f f=%.4f type=%d sceneCam=%p) from=%s",
					(void*)prevCam, (void*)curCamNow,
					nNow, fNow, tyNow, sceneNow, from);
			}
		}
	}

	if(s_viewCacheValid && sameMatrixBits(s_viewSrcCache, _RwD3D9D3D9ViewTransform)){
		s_tcacheHits++;
	}else{
		// Non-finite view (corrupt camera global) -> identity rather than
		// transposing NaN into every WVP; cached on the raw bits so the
		// bad-source frame does not re-transpose per atomic.
		if(pipeXfFinite((const float *)&_RwD3D9D3D9ViewTransform, 16))
			transpose(&pipeViewMat, &_RwD3D9D3D9ViewTransform);
		else{
			pipeXfSetIdentity((float *)&pipeViewMat);
			if(dbglog_first("pipexf_view_bad"))
				dbglog("[PipeXf] driver view matrix non-finite -> identity");
		}
		s_viewSrcCache = _RwD3D9D3D9ViewTransform;
		s_viewCacheValid = true;
		s_tcacheMisses++;
	}
	// Copy first so the desync guard can repair the depth terms without
	// mutating RW's driver global; the cache still keys on the exact bits of
	// the matrix actually used, so a hit remains bit-identical.
	D3DMATRIX projSrc = _RwD3D9D3D9ProjTransform;
	pipeSyncDriverProjection(projSrc);
	if(s_projCacheValid && sameMatrixBits(s_projSrcCache, projSrc)){
		s_tcacheHits++;
	}else{
		if(pipeXfFinite((const float *)&projSrc, 16))
			transpose(&pipeProjMat, &projSrc);
		else{
			pipeXfSetIdentity((float *)&pipeProjMat);
			if(dbglog_first("pipexf_proj_bad"))
				dbglog("[PipeXf] driver projection matrix non-finite -> identity");
		}
		s_projSrcCache = projSrc;
		s_projCacheValid = true;
		s_tcacheMisses++;
	}
	if(dbglog_throttle("wvp_tcache")){
		// Time-windowed summary: accumulate the per-throttle-tick counters and
		// print one [WVPCache] line per ~60 s instead of every throttle window.
		// Counters keep their exact semantics (hits/misses since last emit) and
		// the printed field names are unchanged; diagLevel still gates the tick.
		static unsigned int s_tcacheAccHits = 0, s_tcacheAccMisses = 0;
		static double s_tcacheEmitMs = 0.0;
		s_tcacheAccHits += s_tcacheHits;
		s_tcacheAccMisses += s_tcacheMisses;
		s_tcacheHits = 0;
		s_tcacheMisses = 0;
		const double nowMs = perfNow();
		if(s_tcacheEmitMs == 0.0 || (nowMs - s_tcacheEmitMs) >= (double)PIPE_XF_HEARTBEAT_MS){
			dbglog("[WVPCache] hits=%u misses=%u (60s)", s_tcacheAccHits, s_tcacheAccMisses);
			s_tcacheEmitMs = nowMs;
			s_tcacheAccHits = 0;
			s_tcacheAccMisses = 0;
		}
	}

	DirectX::XMMATRIX combined = DirectX::XMMatrixMultiply(pipeProjMat, DirectX::XMMatrixMultiply(pipeViewMat, pipeWorldMat));
	// Final output gate: the three inputs are individually finite-gated above,
	// but a product can still overflow to Inf on extreme scales. Never hand a
	// non-finite WVP to the device: repeat the last finite one (or identity
	// before the first good one). Bounded one-shot receipt.
	{
		static float s_lastGoodWvp[16];
		static bool s_lastGoodWvpValid = false;
		if(pipeXfFinite((const float *)&combined, 16)){
			memcpy(out, &combined, 64);
			memcpy(s_lastGoodWvp, &combined, 64);
			s_lastGoodWvpValid = true;
		}else{
			if(s_lastGoodWvpValid)
				memcpy(out, s_lastGoodWvp, 64);
			else
				pipeXfSetIdentity(out);
			if(dbglog_first("pipexf_wvp_fallback"))
				dbglog("[PipeXf] composed WVP non-finite -> %s (atomic=%p)",
					s_lastGoodWvpValid ? "last good" : "identity", (void*)atomic);
		}
	}

	// [PipeXf] WVP sanity receipt (bounded, throttled): NaN/Inf, a collapsed
	// (zero-determinant) linear block, or a huge scale is the signature of the
	// giant-triangle / black-geometry defect. Fires only on a bad transform,
	// at most once per dbglog_throttle interval; default path is untouched.
	{
		const float *w = (const float *)&combined;
		float wdet, wsc;
		bool fin = pipeXfFinite(w, 16);
		bool sing = pipeXfSingular(w, &wdet, &wsc);
		bool huge = !(wsc <= 1e6f) || !(pipeXfMaxAbs(w, 16) <= 1e8f);
		if(!fin || sing || huge){
			float wldet, wlsc;
			pipeXfSingular((const float *)&pipeWorldMat, &wldet, &wlsc);
			if(dbglog_throttle("pipexf_wvp"))
				dbglog("[PipeXf] WVP bad: finite=%d det=%.4g scale=%.4g world(det=%.4g scale=%.4g) atomic=%p cam=%p wrow=(%.4g,%.4g,%.4g,%.4g)",
					(int)fin, wdet, wsc, wldet, wlsc, (void*)atomic, (void*)Scene.camera,
					w[3], w[7], w[11], w[15]);
		}
	}

	// ---- Lane L1 instrumentation: transform-block audit -------------------
	// The composed WVP above is built from the D3D9 driver's view/proj globals
	// (0xC9BC80 / 0x8E2458). A mid-frame camera swap (sphere env capture, IBL,
	// SMAA init) overwrites them; a missed restore leaves every PBR draw
	// composed with the swapped camera's projection -> geometry collapses to
	// flat sheets at the wrong depth ("only immediate area visible"). Compare
	// the driver projection with the live camera's near/far and dump the WVP
	// w-row (a zero w turns every vertex into a clipped/degenerate point).
	// Throttled by dbglog_throttle's global interval.
	if(dbglog_throttle("wvp_transform")){
		RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera);
		float A  = _RwD3D9D3D9ProjTransform.m[2][2];  // row-vector D3D: z' = z*A + B32
		float B32 = _RwD3D9D3D9ProjTransform.m[3][2];
		float B23 = _RwD3D9D3D9ProjTransform.m[2][3];
		float pn = (A > 1e-6f) ? -B32/A : -1.0f;
		// The old gate `A < 1.0f` printed f=-1 for every standard D3D
		// perspective projection (A = f/(f-n) is slightly ABOVE 1), which made
		// healthy lines look like a far-plane desync. The inverse is valid for
		// any A != 1; only A == 1 (infinite far) has no finite far plane.
		float pf = (A > 1e-6f && fabsf(A - 1.0f) > 1e-6f) ? pn/(1.0f - 1.0f/A) : -1.0f;
		// Bounded sample receipt: the per-call atomic/wpos sample is taken on
		// the first 4 lines and then only when the structural state (camera,
		// driver projection, pipe ids, spheremap) changes or per 60 s
		// heartbeat, instead of every throttle window. Fields/format untouched.
		struct WvpSampleSig {
			float camN, camF, drvN, drvF, A, B32, B23;
			const void *cam;
			int bp, vp, spheremap;
		} sig;
		memset(&sig, 0, sizeof(sig));
		sig.camN = cam ? cam->nearPlane : -1.0f;
		sig.camF = cam ? cam->farPlane : -1.0f;
		sig.drvN = pn; sig.drvF = pf;
		sig.A = A; sig.B32 = B32; sig.B23 = B23;
		sig.cam = (const void*)cam;
		sig.bp = config ? (int)config->buildingPipe : -1;
		sig.vp = config ? (int)config->vehiclePipe : -1;
		sig.spheremap = (int)gRenderingSpheremap;
		static PipeXfLogGate s_wvpSampleGate;
		if(pipeXfLogWant(s_wvpSampleGate, &sig, sizeof(sig)))
			dbglog("[WVP] atomic=%p bp=%d vp=%d spheremap=%d cam=%p cam(n=%.2f f=%.2f) driver(n=%.2f f=%.2f A=%.4f B32=%.4f B23=%.4f) wvp w-row=(%.2f,%.2f,%.2f,%.2f) z2=%.3f wpos=(%.1f,%.1f,%.1f)",
				atomic, config ? (int)config->buildingPipe : -1, config ? (int)config->vehiclePipe : -1,
				(int)gRenderingSpheremap, cam,
				cam ? cam->nearPlane : -1.0f, cam ? cam->farPlane : -1.0f,
				pn, pf, A, B32, B23,
				out[3], out[7], out[11], out[15], out[10],
				world->pos.x, world->pos.y, world->pos.z);
	}
}

// Have to call the above before!
void
pipeGetCameraTransformMatrix(float *out)
{
	if(!out) return;
	DirectX::XMMATRIX combined = DirectX::XMMatrixMultiply(pipeViewMat, pipeWorldMat);
	memcpy(out, &combined, 64);
}

// Have to call the above before!
void
pipeGetWorldMatrix(float *out)
{
	if(!out) return;
	memcpy(out, &pipeWorldMat, 64);
}

void
pipeGetLeedsEnvMapMatrix(RpAtomic *atomic, float *out)
{
	DirectX::XMMATRIX tmp;

	if(!out) return;
	if(!atomic){ memset(out, 0, 64); return; }
	RwFrame *frame = RpAtomicGetFrame(atomic);
	if(!frame){ memset(out, 0, 64); return; }
	RwMatrix *world = RwFrameGetLTM(frame);
	if(!world){ memset(out, 0, 64); return; }
	RwCamera *cam = (RwCamera*)RWSRCGLOBAL(curCamera);

	// The camera-only part (pitch-killed view, inverted + transposed) is the
	// same for every atomic drawn with the same camera transform, so cache it
	// keyed on the camera pointer AND its LTM contents (the camera moves every
	// frame, so the pointer alone would go stale). Only the per-atomic world
	// multiply below stays outside the cache.
	static RwCamera *cachedCam = NULL;
	static RwMatrix cachedCamLTM;
	static bool cachedHadLTM = false;
	static bool cachedValid = false;
	static float cachedView[16];

	RwFrame *camFrame = cam ? RwCameraGetFrame(cam) : NULL;
	RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	// RwMatrix starts with right/up/at/pos (48 bytes); compare only those to
	// avoid padding false-misses on the trailing flags word.
	bool sameCam = cachedValid && cam == cachedCam && cachedHadLTM == (camLTM != NULL) &&
		(!camLTM || memcmp(&cachedCamLTM, camLTM, 48) == 0);

	bool invFailed = false;
	if(!sameCam){
		float view[16];
		memset(view, 0, sizeof(view));
		// Kill pitch in camera matrix
		RwMatrix mat;
		memset(&mat, 0, sizeof(mat));
		if(camLTM)
			mat = *camLTM;
		mat.pos.x = 0.0f;
		mat.pos.y = 0.0f;
		mat.pos.z = 0.0f;
		mat.at.z = 0.0f;
		if(RwV3dNormalize(&mat.at, &mat.at) == 0.0f){
			// Looking straight up/down: the pitch-killed forward has no
			// horizontal component. Synthesise one; the old at.z = 1 left
			// right = (0,0,0) (and up parallel to at), a singular basis that
			// made RwMatrixInvert fail and leaked stack garbage into view[].
			mat.at.x = 0.0f;
			mat.at.y = 1.0f;
			mat.at.z = 0.0f;
		}
		mat.up.x = 0.0f;
		mat.up.y = 0.0f;
		mat.up.z = 1.0f;
		mat.right.x = -mat.at.y;
		mat.right.y = mat.at.x;
		mat.right.z = 0;
		mat.flags = rwMATRIXTYPEORTHONORMAL;

		// this can be simplified, invert is just transpose as well
		if(RwMatrixInvert((RwMatrix*)view, &mat) == NULL){
			RwMatrixSetIdentity((RwMatrix*)view);
			invFailed = true;
		}
		view[0] = -view[0];
		view[3] = 0.0f;
		view[4] = -view[4];
		view[7] = 0.0f;
		view[8] = -view[8];
		view[11] = 0.0f;
		view[12] = -view[12];
		view[15] = 1.0f;
		transpose(cachedView, view);
		// Corrupt camera LTM (NaN/Inf at/up): the invert above still succeeds
		// on a NaN basis, so gate the cached view too and fall back to
		// identity (same repair as an invert failure).
		if(!pipeXfFinite(cachedView, 16)){
			pipeXfSetIdentity(cachedView);
			invFailed = true;
		}

		cachedCam = cam;
		cachedHadLTM = (camLTM != NULL);
		if(camLTM)
			cachedCamLTM = *camLTM;
		else
			memset(&cachedCamLTM, 0, sizeof(cachedCamLTM));
		cachedValid = true;
	}

	memcpy(&tmp, cachedView, 64);
	tmp = DirectX::XMMatrixMultiply(tmp, pipeWorldMat);
	memcpy(out, &tmp, 64);

	// [PipeXf] leeds env-map sanity receipt (bounded, throttled): NaN/Inf,
	// collapsed (zero-determinant) or huge matrix, or a singular pitch-killed
	// camera basis that had to fall back to identity. Fires only when bad,
	// at most once per dbglog_throttle interval; default path untouched.
	{
		const float *m = (const float *)&tmp;
		float det, sc;
		bool fin = pipeXfFinite(m, 16);
		bool sing = pipeXfSingular(m, &det, &sc);
		bool huge = !(sc <= 1e6f) || !(pipeXfMaxAbs(m, 16) <= 1e8f);
		if(invFailed || !fin || sing || huge){
			float vdet, vsc;
			pipeXfSingular(cachedView, &vdet, &vsc);
			if(dbglog_throttle("pipexf_leeds"))
				dbglog("[PipeXf] leeds env bad: invFail=%d finite=%d det=%.4g scale=%.4g view(det=%.4g scale=%.4g) atomic=%p cam=%p",
					(int)invFailed, (int)fin, det, sc, vdet, vsc, (void*)atomic, (void*)cam);
		}
	}
}
